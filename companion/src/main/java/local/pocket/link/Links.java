package local.pocket.link;

import java.util.HashMap;
import java.util.Map;

// The scanner, retry timer and GATT callbacks are serialized on the main thread.
// HTTP workers check ownership again before sending a service request.
final class Links<T> {
    static final int COUNT=2;
    private final String[] saved=new String[COUNT], pending=new String[COUNT];
    private final Object[] owners=new Object[COUNT];
    private final boolean[] paused=new boolean[COUNT];
    private final Map<String,Long> retry=new HashMap<>();

    Links(String first,String second) {
        saved[0]=first;
        saved[1]=first!=null && first.equals(second) ? null : second;
    }
    synchronized int slotFor(String address,long now) {
        if(address==null || now<retry.getOrDefault(address,0L))return -1;
        int free=-1;
        for(int i=0;i<COUNT;i++){
            if(address.equals(pending[i]))return -1;
            if(address.equals(saved[i]))return paused[i]||owners[i]!=null ? -1 : i;
            if(!paused[i] && saved[i]==null && owners[i]==null && free<0)free=i;
        }
        return free;
    }
    synchronized void claim(int slot,String address,T owner,long now){
        if(slot<0 || slotFor(address,now)!=slot || owner==null)throw new IllegalStateException();
        owners[slot]=owner;
        pending[slot]=address;
    }
    synchronized boolean owns(int slot,T owner){return owner!=null && owners[slot]==owner;}
    synchronized boolean learning(){
        for(int i=0;i<COUNT;i++)if(saved[i]==null && owners[i]!=null)return true;
        return false;
    }
    synchronized boolean move(int from,T owner){
        int to=1-from;
        if(!owns(from,owner)||saved[from]!=null||saved[to]!=null||owners[to]!=null||paused[to])return false;
        owners[to]=owner;pending[to]=pending[from];pending[from]=null;owners[from]=null;
        return true;
    }
    synchronized String confirm(int slot,T owner){
        if(!owns(slot,owner))throw new IllegalStateException();
        saved[slot]=pending[slot];
        retry.remove(saved[slot]);
        return saved[slot];
    }
    synchronized boolean release(int slot,T owner,long until){
        if(!owns(slot,owner))return false;
        retry.put(pending[slot],until);
        owners[slot]=null;
        pending[slot]=null;
        return true;
    }
    synchronized void pause(int slot,boolean state){paused[slot]=state;}
    synchronized boolean needsScan(){
        for(int i=0;i<COUNT;i++)if(!paused[i] && owners[i]==null)return true;
        return false;
    }
    synchronized boolean accepts(int slot,T owner){return !paused[slot] && owns(slot,owner);}
    static final class ReadGate {
        private boolean waiting;
        void expect(){waiting=true;}
        boolean take(){
            boolean result=waiting;
            waiting=false;
            return result;
        }
    }
}
