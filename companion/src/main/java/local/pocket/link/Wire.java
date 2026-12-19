package local.pocket.link;
import java.net.*;
import java.security.*;
import javax.crypto.*;
import javax.crypto.spec.*;
import static java.nio.charset.StandardCharsets.UTF_8;
final class Wire {
    static URL endpoint(String input) throws Exception {
        if(input.matches("100\\.[0-9]{1,3}\\.[0-9]{1,3}\\.[0-9]{1,3}")){
            String[] octets=input.split("\\.");
            for(String s:octets)if(!Integer.toString(Integer.parseInt(s)).equals(s)||Integer.parseInt(s)>255)throw new IllegalArgumentException();
            int n=Integer.parseInt(octets[1]);
            if(n>=64 && n<=127)return new URL("http://"+input+":8123/api/template");
        }
        URI base=new URI(input);
        if(!"https".equals(base.getScheme())||base.getHost()==null||base.getUserInfo()!=null||
           base.getQuery()!=null||base.getFragment()!=null||!base.getPath().matches("/?"))throw new IllegalArgumentException();
        return base.resolve("/api/template").toURL();
    }
    static byte[] open(String token,byte[] challenge,byte[] frame)throws Exception {
        if(challenge.length!=16||frame.length<45||frame.length>160)throw new IllegalArgumentException();
        byte[] key=MessageDigest.getInstance("SHA-256").digest(("PocketLink-v2:"+token).getBytes(UTF_8));
        Cipher aes=Cipher.getInstance("AES/GCM/NoPadding");
        aes.init(Cipher.DECRYPT_MODE,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,frame,0,12));
        aes.updateAAD(challenge);
        return aes.doFinal(frame,12,frame.length-12);
    }
    static String service(String id){
        if(id.equals("all"))return "/api/services/light/turn_off";
        if(!id.matches("(light|switch)\\.[a-z0-9_]{1,64}")||id.endsWith(".all"))throw new IllegalArgumentException();
        return "/api/services/"+id.split("\\.")[0]+"/toggle";
    }
    static byte[] seal(String token,byte[] challenge,byte[] body)throws Exception {
        if(challenge.length!=16||body.length>1508)throw new IllegalArgumentException();
        byte[] key=MessageDigest.getInstance("SHA-256").digest(("PocketLink-v2:"+token).getBytes(UTF_8));
        byte[] frame=new byte[28+body.length],iv=new byte[12];
        new SecureRandom().nextBytes(iv);
        System.arraycopy(iv,0,frame,0,12);
        Cipher aes=Cipher.getInstance("AES/GCM/NoPadding");
        aes.init(Cipher.ENCRYPT_MODE,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,iv));
        aes.updateAAD(challenge);
        aes.doFinal(body,0,body.length,frame,12);
        return frame;
    }
}
