package local.pocket.link;

import android.app.Activity;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import android.content.pm.PackageManager;
import android.net.*;
import java.io.*;
import java.net.*;
import java.util.*;
import java.util.concurrent.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;

import android.app.*;
import android.content.Intent;
public class Relay extends Service {
    static final UUID SERVICE=UUID.fromString("89fcf800-93b5-402b-9092-4fabd230a17a");
    static final UUID DATA=UUID.fromString("89fcf801-93b5-402b-9092-4fabd230a17a");
    final Handler ui=new Handler(Looper.getMainLooper());
    final ExecutorService worker=Executors.newFixedThreadPool(2);
    static volatile String message="Ready";
    static volatile boolean active;
    static final String[] states={"Ready","Ready"};
    static final boolean[] paused=new boolean[Links.COUNT];
    private final Session[] sessions=new Session[Links.COUNT];
    private Links<Session> links;
    private BluetoothLeScanner scanner;
    private ScanCallback scanning;
    private long nextScan;
    private URL endpoint;
    private final String[] tokens=new String[2];
    private boolean running;
    private android.content.SharedPreferences prefs;

    // Pass credentials in-process only. The service intent carries no tokens.
    private static String[] pending;
    static synchronized void prepare(String url,String first,String second){
        cancelPending();
        pending=new String[]{url,first,second};
    }
    static synchronized void cancelPending(){
        if(pending!=null)Arrays.fill(pending,null);
        pending=null;
    }
    private static synchronized String[] consume(){
        String[] pair=pending;
        pending=null;
        return pair;
    }
    public IBinder onBind(Intent i){return null;}
    public int onStartCommand(Intent i,int flags,int id){
        if(active){
            cancelPending();
            int slot=i.getIntExtra("toggle",-1);
            if(slot>=0 && slot<Links.COUNT){
                paused[slot]=!paused[slot];
                links.pause(slot,paused[slot]);
                if(paused[slot] && sessions[slot]!=null)sessions[slot].close(0);
                states[slot]=paused[slot]?"Paused":"Looking for Passport...";
                updateScan();
            }
            return START_NOT_STICKY;
        }
        String[] credentials=consume();
        if(credentials==null){stopSelf();return START_NOT_STICKY;}
        NotificationManager nm=getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("link","Passport link",NotificationManager.IMPORTANCE_LOW));
        PendingIntent open=PendingIntent.getActivity(this,0,new Intent(this,Main.class),PendingIntent.FLAG_IMMUTABLE);
        startForeground(1,new Notification.Builder(this,"link").setSmallIcon(R.drawable.ic_link_status)
            .setContentTitle("Pocket Link").setContentText("Managing Passports. Tap to view or pause a link.")
            .setContentIntent(open).setOngoing(true).build());
        try{
            endpoint=new URL(credentials[0]);
            tokens[0]=credentials[1];
            tokens[1]=credentials[2];
            Arrays.fill(credentials,null);
            if(tokens[1]==null || tokens[1].isEmpty())tokens[1]=tokens[0];
            prefs=getSharedPreferences("passports",MODE_PRIVATE);
            links=new Links<>(prefs.getString("id0",null),prefs.getString("id1",null));
            Arrays.fill(paused,false);
            Arrays.fill(states,"Looking for Passport...");
            running=active=true;
            message="Background link active";
            updateScan();
        }catch(Exception e){message="Check Bluetooth permissions";stopSelf();}
        return START_NOT_STICKY;
    }
    public void onDestroy(){
        running=active=false;
        stopScan();
        ui.removeCallbacksAndMessages(null);
        for(Session s:sessions)if(s!=null)s.close(0);
        Arrays.fill(tokens,null);
        Arrays.fill(states,"Stopped");
        Arrays.fill(paused,false);
        message="Stopped";
        worker.shutdownNow();super.onDestroy();
    }
    private void stopScan(){
        ScanCallback old=scanning;
        scanning=null;
        try{if(old!=null && scanner!=null)scanner.stopScan(old);}catch(Exception ignored){}
        scanner=null;
    }
    private final Runnable check=this::updateScan;
    private void scanIssue(String msg){
        stopScan();
        for(int i=0;i<Links.COUNT;i++)if(!paused[i] && sessions[i]==null)states[i]=msg;
        nextScan=SystemClock.elapsedRealtime()+8000;
    }
    private void updateScan(){
        ui.removeCallbacks(check);
        if(!running)return;
        if(!links.needsScan()){stopScan();return;}
        ui.postDelayed(check,2500);
        try{
            BluetoothAdapter adapter=getSystemService(BluetoothManager.class).getAdapter();
            if(adapter==null || !adapter.isEnabled()){scanIssue("Turn Bluetooth on");return;}
            long now=SystemClock.elapsedRealtime();
            if(scanning!=null || now<nextScan)return;
            nextScan=now+7500;
            scanner=adapter.getBluetoothLeScanner();
            if(scanner==null){scanIssue("Waiting for Bluetooth");return;}
            scanning=new ScanCallback(){
                public void onScanFailed(int code){
                    ui.post(()->{if(scanning==this)scanIssue("Scan failed. Retrying...");});
                }
                public void onScanResult(int type,ScanResult result){
                    ui.post(()->{if(scanning==this && running)found(result.getDevice());});
                }
            };
            scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
                    new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_BALANCED).build(),scanning);
        }catch(Exception ex){scanIssue("Check Nearby devices permission");}
    }
    private void found(BluetoothDevice device){
        long now=SystemClock.elapsedRealtime();
        String address=device.getAddress();
        int slot=links.slotFor(address,now);
        if(slot<0 || links.learning())return;
        Session s=new Session(slot,endpoint,tokens[slot]);
        links.claim(slot,address,s,now);
        sessions[slot]=s;
        s.waitFor("Connecting...");
        try{
            s.g=device.connectGatt(this,false,s,BluetoothDevice.TRANSPORT_LE);
            if(s.g==null)s.end("Bluetooth unavailable.");
        }catch(Exception ex){s.end("Bluetooth unavailable.");}
        updateScan();
    }
    class Session extends BluetoothGattCallback {
        final URL url;String key;
        int slot;
        final Links.ReadGate reads=new Links.ReadGate();
        boolean confirmed;
        BluetoothGatt g;
        BluetoothGattCharacteristic data;
        byte[] frame; int offset;
        final Runnable timeout=()->end("No response.");
        Session(int slot,URL url,String key){this.slot=slot;this.url=url;this.key=key;}
        boolean valid(){return links.accepts(slot,this);}
        void report(String msg){
            if(!msg.equals(states[slot]))android.util.Log.i("PocketStage","Link "+(slot+1)+" "+msg);
            states[slot]=msg;
        }
        void close(long delay){
            if(!links.release(slot,this,SystemClock.elapsedRealtime()+delay))return;
            sessions[slot]=null;
            ui.removeCallbacks(timeout);
            try{if(g!=null)g.close();}catch(Exception ignored){}
        }
        void end(String msg){
            if(!valid())return;
            close(5000);
            report(msg+" Retrying...");
            updateScan();
        }
        void fail(String msg){
            if(!valid())return;
            close(30000);
            report(msg+" Retrying in 30s.");
            updateScan();
        }
        void waitFor(String msg){
            if(!msg.isEmpty())report(msg);
            ui.removeCallbacks(timeout);ui.postDelayed(timeout,14000);
        }
        public void onConnectionStateChange(BluetoothGatt b,int result,int state){ui.post(()->{
            if(!valid())return;
            if(result!=0||state!=BluetoothProfile.STATE_CONNECTED||!b.discoverServices())end("Passport disconnected");
        });}
        public void onServicesDiscovered(BluetoothGatt b,int result){ui.post(()->{
            if(!valid())return;
            BluetoothGattService svc=b.getService(SERVICE);
            if(result!=0||svc==null||(data=svc.getCharacteristic(DATA))==null){end("Missing phone service");return;}
            if(challenge==null && !b.requestMtu(247))refresh();
        });}
        final java.security.SecureRandom rng=new java.security.SecureRandom();
        byte[] challenge;
        boolean handshake;
        long sent;
        public void onMtuChanged(BluetoothGatt b,int mtu,int result){
            ui.post(()->{if(valid() && data!=null && challenge==null)refresh();});
        }
        void refresh(){
            if(!valid())return;
            waitFor("");
            challenge=new byte[16];rng.nextBytes(challenge);
            byte[] packet=new byte[17];packet[0]=(byte)255;
            System.arraycopy(challenge,0,packet,1,16);
            handshake=true;sent=SystemClock.elapsedRealtime();
            if(g.writeCharacteristic(data,packet,2)!=0)end("Bluetooth busy.");
        }
        public void onCharacteristicRead(BluetoothGatt b,BluetoothGattCharacteristic c,byte[] value,int result){
            ui.post(()->{
                if(!valid())return;
                if(!reads.take())return;
                if(result!=0){end("Passport read failed.");return;}
                byte[] plain;
                try{plain=Wire.open(key,challenge,value);}
                catch(Exception ex){
                    // An unrecognized Passport may be the second device arriving first.
                    // Verify its proof locally before selecting a token for HTTP.
                    if(confirmed || tokens[0].equals(tokens[1])){fail("Check this Passport token.");return;}
                    try{plain=Wire.open(tokens[1-slot],challenge,value);}
                    catch(Exception mismatch){fail("Check the Passport tokens.");return;}
                    if(!links.move(slot,this)){fail("Check token order or resume the other slot.");return;}
                    sessions[slot]=null;
                    states[slot]="Looking for Passport...";
                    slot=1-slot;
                    key=tokens[slot];
                    sessions[slot]=this;
                }
                if(!confirmed){
                    String address=links.confirm(slot,this);
                    prefs.edit().putString("id"+slot,address).apply();
                    confirmed=true;
                    report("Connected");
                }
                String cmd=new String(plain,16,plain.length-16,UTF_8);
                if(cmd.equals("I")){
                    ui.removeCallbacks(timeout);
                    ui.postDelayed(this::refresh,1000);return;
                }
                byte[] nonce=Arrays.copyOf(plain,16);
                long started=sent;
                worker.execute(()->fetch(nonce,cmd,started));
            });
        }
        String asset(String file)throws IOException{
            try(InputStream in=getAssets().open(file)){return new String(in.readAllBytes(),UTF_8);}
        }
        String post(String path,String payload,long deadline)throws Exception{
            if(!valid())throw new IOException();
            if(url.getProtocol().equals("http")){
                ConnectivityManager cm=getSystemService(ConnectivityManager.class);
                NetworkCapabilities caps=cm.getNetworkCapabilities(cm.getActiveNetwork());
                if(caps==null||!caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN))throw new SecurityException();
            }
            HttpURLConnection h=(HttpURLConnection)new URL(url,path).openConnection(java.net.Proxy.NO_PROXY);
            try{
                h.setConnectTimeout(2500);h.setReadTimeout(3500);h.setInstanceFollowRedirects(false);
                h.setRequestMethod("POST");h.setDoOutput(true);
                h.setRequestProperty("Authorization","Bearer "+key);
                h.setRequestProperty("Content-Type","application/json");
                byte[] buf=payload.getBytes(UTF_8);
                // Fixed-length streaming prevents automatic replays of service calls.
                h.setFixedLengthStreamingMode(buf.length);
                try(OutputStream out=h.getOutputStream()){
                    if(!valid() || SystemClock.elapsedRealtime()>deadline)throw new IOException();
                    out.write(buf);
                }
                int code=h.getResponseCode();
                if(code==401||code==403)throw new IllegalAccessException();
                if(code<200||code>=300)throw new IOException();
                if(!path.equals("/api/template"))return "";
                try(InputStream in=h.getInputStream()){return new String(in.readNBytes(1509),UTF_8).trim();}
            }finally{h.disconnect();}
        }
        void fetch(byte[] nonce,String cmd,long started){
            boolean room=cmd.startsWith("R ");
            String answer="ERR:request";
            try{
                String id="",query;
                if(room){
                    String[] parts=cmd.split(" ",-1);
                    if(parts.length!=4)throw new IOException();
                    int index=Integer.parseInt(parts[1]),offset=Integer.parseInt(parts[2]);
                    if(offset<0||offset>100000||offset%4!=0)throw new IOException();
                    query=new JSONArray(asset("rooms.json")).getString(index).replace("OFFSET",""+offset);
                    id=parts[3];
                    if(id.equals("all"))throw new IOException();
                }else{
                    if(!cmd.equals("A")&&!cmd.equals("D"))throw new IOException();
                    if(cmd.equals("A"))id="all";
                    query=asset("overview.jinja");
                }
                if(!id.isEmpty()){
                    post(Wire.service(id),new JSONObject().put("entity_id",id).toString(),started+2000);
                    Thread.sleep(400);
                }
                String result=post("/api/template",new JSONObject().put("template",query).toString(),started+8500);
                if(result.startsWith(room?"PC1:":"PC2:") && result.getBytes(UTF_8).length<=1508)answer=result;
            }catch(IllegalAccessException ex){ui.post(()->fail("HA denied access. Check the token."));return;}
            catch(SecurityException ex){ui.post(()->end("Connect Tailscale."));return;}
            catch(Exception ex){android.util.Log.i("PocketStage","Request incomplete "+ex.getClass().getSimpleName());}
            try{
                byte[] packet=Wire.seal(key,nonce,answer.getBytes(UTF_8));
                boolean success=!answer.startsWith("ERR");
                ui.post(()->{
                    if(!valid())return;
                    delivered=success?(room?"Room delivered":"Dashboard delivered"):"Check HA connection and refresh";
                    frame=packet;offset=0;send();
                });
            }catch(Exception ex){ui.post(()->end("Transfer failed."));}
        }
        String delivered;
        void send(){
            int n=Math.min(18,frame.length-offset);
            byte[] part=new byte[n+2];part[0]=(byte)(offset/18);part[1]=(byte)(offset+n==frame.length?1:0);
            System.arraycopy(frame,offset,part,2,n);offset+=n;
            if(g.writeCharacteristic(data,part,2)!=0)end("Bluetooth busy.");
        }
        public void onCharacteristicWrite(BluetoothGatt b,BluetoothGattCharacteristic c,int result){ui.post(()->{
            if(!valid())return;
            if(result!=0){end("Bluetooth write failed.");return;}
            if(handshake){
                handshake=false;
                reads.expect();
                if(!g.readCharacteristic(data))end("Bluetooth read failed.");
                return;
            }
            if(frame==null)return;
            if(offset<frame.length){send();return;}
            frame=null;
            ui.removeCallbacks(timeout);report(delivered);ui.postDelayed(this::refresh,650);
        });}
    }
}
