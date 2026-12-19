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

public class Main extends Activity {
    final Handler ui=new Handler(Looper.getMainLooper());
    TextView status;
    EditText host,token;
    Button start;
    final Runnable refresh=new Runnable(){ public void run(){
        status.setText(Relay.message);start.setText(Relay.active?"Stop link":"Connect Passport");
        host.setEnabled(!Relay.active);token.setEnabled(!Relay.active);ui.postDelayed(this,500);
    }};
    int dp(int n){return Math.round(getResources().getDisplayMetrics().density*n);}
    TextView label(LinearLayout box,String text,int size){
        TextView v=new TextView(this);
        v.setText(text); v.setTextSize(size); v.setTextColor(0xff17344a);
        v.setPadding(0,dp(10),0,dp(10)); box.addView(v); return v;
    }
    protected void onCreate(Bundle state){
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        ScrollView scroll=new ScrollView(this);
        LinearLayout box=new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(24),dp(44),dp(24),dp(32));
        scroll.addView(box);setContentView(scroll);
        label(box,"POCKET CONTROL   /   BLUETOOTH",13);
        label(box,"Phone link",32);
        label(box,"Rooms and controls over Bluetooth.\nKeep Tailscale connected. The link runs in the background.",16);
        host=new EditText(this);host.setHint("100.x.x.x or HTTPS address");host.setSingleLine();box.addView(host);
        token=new EditText(this);token.setHint("Same HA token as Passport"); token.setSingleLine();
        token.setInputType(129);token.setSaveEnabled(false);token.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);box.addView(token);
        label(box,"Use your NAS Tailscale IP for port 8123. The token stays in memory for this session.",14);
        start=new Button(this);start.setText("Connect Passport");box.addView(start);
        status=label(box,"Ready",18);
        label(box,"Hold UP for rooms. Press OK to open or toggle. Hold UP to go back. On the fourth card hold OK for Wi-Fi.",15);
        if(checkSelfPermission("android.permission.POST_NOTIFICATIONS")!=PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"},2);
        start.setOnClickListener(v->{
            if(Relay.active){stopService(new android.content.Intent(this,Relay.class));return;}
            if(checkSelfPermission("android.permission.BLUETOOTH_SCAN")!=PackageManager.PERMISSION_GRANTED ||
               checkSelfPermission("android.permission.BLUETOOTH_CONNECT")!=PackageManager.PERMISSION_GRANTED){
                requestPermissions(new String[]{"android.permission.BLUETOOTH_SCAN","android.permission.BLUETOOTH_CONNECT"},1);
                Relay.message=("Allow Nearby devices, then tap Connect again.");return;
            }
            try{
                String key=token.getText().toString().trim();
                if(key.length()<32){Relay.message=("Enter the Passport HA token.");return;}
                URL url=Wire.endpoint(host.getText().toString().trim());
                android.content.Intent intent=new android.content.Intent(this,Relay.class);
                intent.putExtra("url",url.toString());intent.putExtra("key",key);
                startForegroundService(intent);token.setText("");

            }catch(Exception e){Relay.message=("Check the Tailscale IP or HTTPS address.");}
        });
    }
    protected void onStart(){super.onStart();ui.post(refresh);}
    protected void onStop(){ui.removeCallbacks(refresh);token.setText("");super.onStop();}
}
