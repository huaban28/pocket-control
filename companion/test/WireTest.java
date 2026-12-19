package local.pocket.link;
public class WireTest {
 public static void main(String[] args)throws Exception {
    for(String bad:new String[]{"100.63.0.1","100.128.0.1","192.168.1.1","100.64.00.1","http://example.com","https://user@example.org","https://example.org/foo"}){
        try{Wire.endpoint(bad);throw new AssertionError();}catch(IllegalArgumentException expected){}
    }
    if(!Wire.endpoint("100.64.0.1").toString().equals("http://100.64.0.1:8123/api/template"))throw new AssertionError();
    if(!Wire.endpoint("https://server.example").toString().equals("https://server.example/api/template"))throw new AssertionError();
    byte[] frame=Wire.seal("test-only",new byte[16],"PC2:[]".getBytes());
    for(String bad:new String[]{"lock.front","switch.all","light.all","script.test","light.front,light.back","light."}){
        try{Wire.service(bad);throw new AssertionError();}catch(IllegalArgumentException expected){}
    }
    if(!Wire.service("all").equals("/api/services/light/turn_off") ||
       !Wire.service("light.desk").equals("/api/services/light/toggle") ||
       !Wire.service("switch.desk").equals("/api/services/switch/toggle"))throw new AssertionError();
    byte[] msg="0123456789abcdefR 5 0 ".getBytes();
    byte[] request=Wire.seal("test-only",new byte[16],msg);
    if(!java.util.Arrays.equals(Wire.open("test-only",new byte[16],request),msg))throw new AssertionError();
    byte[] next=new byte[16];next[0]=1;
    try{Wire.open("test-only",next,request);throw new AssertionError();}catch(javax.crypto.AEADBadTagException expected){}
    System.out.println("Service, endpoint, authenticated request and fresh challenge checks passed");
 }
}
