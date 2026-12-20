package local.pocket.link;

import java.util.Arrays;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.AEADBadTagException;

public class SavedPairTest {
    public static void main(String[] args)throws Exception{
        KeyGenerator gen=KeyGenerator.getInstance("AES");
        gen.init(256);
        SecretKey key=gen.generateKey();
        String endpoint="https://example.org/api/template";
        for(String extra:new String[]{"","second-test-value"}){
            byte[] data=SavedPair.seal(key,endpoint,"first-test-value",extra);
            if(!Arrays.equals(SavedPair.open(key,endpoint,data),new String[]{"first-test-value",extra}))
                throw new AssertionError();
            try{SavedPair.open(key,"https://other.example.org/api/template",data);throw new AssertionError();}
            catch(AEADBadTagException expected){}
            try{SavedPair.open(gen.generateKey(),endpoint,data);throw new AssertionError();}
            catch(AEADBadTagException expected){}
        }
        System.out.println("Shared and separate tokens restored. Different server and missing original key rejected.");
    }
}
