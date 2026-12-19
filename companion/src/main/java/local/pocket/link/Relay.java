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
    final ExecutorService worker=Executors.newSingleThreadExecutor();
    static volatile String message="Ready";
    static volatile boolean active;
    volatile Session current;
    public IBinder onBind(Intent i){return null;}
    public int onStartCommand(Intent i,int flags,int id){
        if(active)return START_NOT_STICKY;
        NotificationManager nm=getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("link","Passport link",NotificationManager.IMPORTANCE_LOW));
        PendingIntent open=PendingIntent.getActivity(this,0,new Intent(this,Main.class),PendingIntent.FLAG_IMMUTABLE);
        startForeground(1,new Notification.Builder(this,"link").setSmallIcon(R.drawable.ic_link_status)
            .setContentTitle("Pocket Link").setContentText("Passport link active. Tap to manage or stop.")
            .setContentIntent(open).setOngoing(true).build());
        try{
            active=true;
            current=new Session(new URL(i.getStringExtra("url")),i.getStringExtra("key"));
            current.begin();
        }catch(Exception e){message="Check Bluetooth permissions";stopSelf();}
        return START_NOT_STICKY;
    }
    public void onDestroy(){
        active=false;ui.removeCallbacksAndMessages(null);
        if(current!=null){current.close();message="Stopped";}
        worker.shutdownNow();super.onDestroy();
    }
    void report(String msg){
        if(!msg.equals(message))android.util.Log.i("PocketStage",msg);
        message=msg;
    }

    class Session extends BluetoothGattCallback {
        final URL url;final String key;
        BluetoothLeScanner scanner;
        BluetoothGatt g;
        BluetoothGattCharacteristic data;
        byte[] frame; int offset;
        final Runnable timeout=()->end("No response. Check Bluetooth and Passport phone mode.");
        Session(URL url,String key){this.url=url;this.key=key;}
        void close(){
            current=null;ui.removeCallbacks(timeout);
            try{if(scanner!=null)scanner.stopScan(scan);}catch(Exception ignored){}
            try{if(g!=null)g.close();}catch(Exception ignored){}
        }
        void end(String msg){
            if(current!=this)return;
            close();
            report(msg+" Retrying...");
            ui.postDelayed(()->{
                if(!active||current!=null)return;
                current=new Session(url,key);
                try{current.begin();}catch(Exception ex){current.end("Check Bluetooth.");}
            },5000);
        }
        void fail(String msg){
            if(current!=this)return;
            close();report(msg);stopSelf();
        }
        void waitFor(String msg){
            if(!msg.isEmpty())report(msg);
            ui.removeCallbacks(timeout);ui.postDelayed(timeout,14000);
        }
        void begin(){
            scanner=getSystemService(BluetoothManager.class).getAdapter().getBluetoothLeScanner();
            if(scanner==null){end("Turn Bluetooth on.");return;}
            waitFor("Looking for Passport...");
            scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
                new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(),scan);
        }
        final ScanCallback scan=new ScanCallback(){
            public void onScanFailed(int code){ui.post(()->end("Bluetooth scan failed. Try again."));}
            public void onScanResult(int type,ScanResult r){ui.post(()->{
                if(current!=Session.this||g!=null)return;
                scanner.stopScan(scan);waitFor("Connecting...");
                g=r.getDevice().connectGatt(Relay.this,false,Session.this,BluetoothDevice.TRANSPORT_LE);
            });}
        };
        public void onConnectionStateChange(BluetoothGatt b,int result,int state){ui.post(()->{
            if(current!=this)return;
            if(result!=0||state!=BluetoothProfile.STATE_CONNECTED||!b.discoverServices())end("Passport disconnected");
        });}
        public void onServicesDiscovered(BluetoothGatt b,int result){ui.post(()->{
            if(current!=this)return;
            BluetoothGattService svc=b.getService(SERVICE);
            if(result!=0||svc==null||(data=svc.getCharacteristic(DATA))==null){end("Missing phone service");return;}
            if(challenge==null && !b.requestMtu(247))refresh();
        });}
        final java.security.SecureRandom rng=new java.security.SecureRandom();
        byte[] challenge;
        boolean handshake;
        long sent;
        public void onMtuChanged(BluetoothGatt b,int mtu,int result){
            ui.post(()->{if(current==this && data!=null && challenge==null)refresh();});
        }
        void refresh(){
            if(current!=this)return;
            waitFor("");
            challenge=new byte[16];rng.nextBytes(challenge);
            byte[] packet=new byte[17];packet[0]=(byte)255;
            System.arraycopy(challenge,0,packet,1,16);
            handshake=true;sent=SystemClock.elapsedRealtime();
            if(g.writeCharacteristic(data,packet,2)!=0)end("Bluetooth busy.");
        }
        public void onCharacteristicRead(BluetoothGatt b,BluetoothGattCharacteristic c,byte[] value,int result){
            ui.post(()->{
                if(current!=this)return;
                if(result!=0){end("Passport read failed.");return;}
                byte[] plain;
                try{plain=Wire.open(key,challenge,value);}
                catch(Exception ex){fail("Check the Passport token and firmware version.");return;}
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
            if(current!=this)throw new IOException();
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
                    if(current!=this || SystemClock.elapsedRealtime()>deadline)throw new IOException();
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
                    if(current!=this)return;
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
            if(current!=this)return;
            if(result!=0){end("Bluetooth write failed.");return;}
            if(handshake){
                handshake=false;
                if(!g.readCharacteristic(data))end("Bluetooth read failed.");
                return;
            }
            if(offset<frame.length){send();return;}
            ui.removeCallbacks(timeout);report(delivered);ui.postDelayed(this::refresh,650);
        });}
    }
}
