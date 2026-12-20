package local.pocket.link;

import java.io.*;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import static java.nio.charset.StandardCharsets.UTF_8;

final class SavedPair {
    static byte[] seal(SecretKey key,String endpoint,String first,String second)throws Exception{
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.ENCRYPT_MODE,key);
        cipher.updateAAD(endpoint.getBytes(UTF_8));
        ByteArrayOutputStream buf=new ByteArrayOutputStream();
        DataOutputStream out=new DataOutputStream(buf);
        out.writeUTF(first);out.writeUTF(second);
        byte[] plain=buf.toByteArray();
        try{
            byte[] iv=cipher.getIV();
            if(iv.length!=12)throw new IOException("Unexpected nonce size");
            byte[] body=cipher.doFinal(plain);
            byte[] result=Arrays.copyOf(iv,iv.length+body.length);
            System.arraycopy(body,0,result,iv.length,body.length);
            return result;
        }finally{Arrays.fill(plain,(byte)0);}
    }
    static String[] open(SecretKey key,String endpoint,byte[] data)throws Exception{
        if(data.length<32)throw new IOException("Incomplete record");
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE,key,new GCMParameterSpec(128,data,0,12));
        cipher.updateAAD(endpoint.getBytes(UTF_8));
        byte[] plain=cipher.doFinal(data,12,data.length-12);
        try(DataInputStream in=new DataInputStream(new ByteArrayInputStream(plain))){
            return new String[]{in.readUTF(),in.readUTF()};
        }finally{Arrays.fill(plain,(byte)0);}
    }
}
