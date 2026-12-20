package local.pocket.link;

import java.util.Arrays;
import java.nio.charset.StandardCharsets;
import javax.crypto.AEADBadTagException;

public class LinksTest {
    static void check(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args)throws Exception {
        Links<Object> links=new Links<>(null,null);
        Object a=new Object(),b=new Object(),next=new Object();
        check(links.needsScan() && !links.learning());
        links.claim(0,"B",b,0);
        check(links.learning() && links.slotFor("B",0)==-1);
        check(links.move(0,b) && links.confirm(1,b).equals("B"));
        check(!links.learning() && links.slotFor("A",1)==0);
        links.claim(0,"A",a,1);
        check(links.confirm(0,a).equals("A") && !links.needsScan());
        check(!links.move(0,a) && !links.accepts(1,a) && !links.accepts(0,b));
        links.pause(1,true);
        check(!links.accepts(1,b) && links.accepts(0,a));
        check(links.release(1,b,5000) && !links.needsScan());
        links.pause(1,false);
        check(links.needsScan() && links.slotFor("B",4999)==-1 && links.slotFor("B",5000)==1);
        check(links.slotFor("third",5000)==-1);
        links.claim(1,"B",next,5000);
        check(!links.release(1,b,9000) && !links.accepts(1,b) && links.accepts(1,next));
        check(links.accepts(0,a) && links.slotFor("A",6000)==-1);
        Links<Object> saved=new Links<>("A","B");
        check(saved.slotFor("B",0)==1 && saved.slotFor("A",0)==0);
        Links.ReadGate g0=new Links.ReadGate(),g1=new Links.ReadGate();
        g0.expect();g1.expect();
        check(g0.take() && !g0.take() && g1.take() && !g1.take());
        byte[] request="0123456789abcdefR 1 0 light.test".getBytes(StandardCharsets.UTF_8);
        byte[] n0=new byte[16],n1=new byte[16];n1[0]=9;
        for(String second:new String[]{"first","different"}){
            byte[] reply=Wire.seal(second,n1,request);
            check(Arrays.equals(request,Wire.open(second,n1,reply)));
            try{Wire.open("first",n0,reply);throw new AssertionError();}catch(AEADBadTagException ok){}
            if(!second.equals("first")){
                try{Wire.open("first",n1,reply);throw new AssertionError();}catch(AEADBadTagException ok){}
            }
        }
        System.out.println("Two-device routing, separate or shared tokens, pause, retry, stale callbacks and duplicate reads passed");
    }
}
