package local.pocket.link;

import android.content.Context;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.AtomicFile;
import java.io.*;
import java.security.KeyStore;
import java.util.Arrays;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;

// Only ciphertext is persisted. Never recreate a missing key while reading.
final class TokenStore {
    private static final String ALIAS="pocket.link.ha.v1";
    private final AtomicFile file;
    TokenStore(Context context){
        file=new AtomicFile(new File(context.getNoBackupFilesDir(),"ha-v1"));
    }
    boolean exists(){return file.getBaseFile().exists();}
    private static KeyStore store() throws Exception {
        KeyStore keys=KeyStore.getInstance("AndroidKeyStore");
        keys.load(null);
        return keys;
    }
    private static SecretKey key(boolean create)throws Exception{
        SecretKey key=(SecretKey)store().getKey(ALIAS,null);
        if(key!=null)return key;
        if(!create)throw new IOException("Key unavailable");
        KeyGenerator gen=KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES,"AndroidKeyStore");
        gen.init(new KeyGenParameterSpec.Builder(ALIAS,KeyProperties.PURPOSE_ENCRYPT|KeyProperties.PURPOSE_DECRYPT)
            .setKeySize(256).setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
        return gen.generateKey();
    }
    String[] load(String endpoint)throws Exception{
        return SavedPair.open(key(false),endpoint,file.readFully());
    }
    void save(String endpoint,String first,String second)throws Exception{
        byte[] data=SavedPair.seal(key(true),endpoint,first,second);
        FileOutputStream out=file.startWrite();
        try{out.write(data);file.finishWrite(out);}
        catch(IOException e){file.failWrite(out);throw e;}
        if(!Arrays.equals(data,file.readFully()))throw new IOException("Unable to persist");
    }
    void clear()throws Exception{
        file.delete();
        KeyStore keys=store();
        if(keys.containsAlias(ALIAS))keys.deleteEntry(ALIAS);
        if(exists())throw new IOException("Unable to remove saved tokens");
    }
}
