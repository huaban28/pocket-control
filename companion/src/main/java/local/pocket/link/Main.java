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
    EditText host,token,second;
    android.content.SharedPreferences prefs;
    TextView[] names=new TextView[2],states=new TextView[2];
    Button[] actions=new Button[2];
    Button start;
    final Runnable refresh=new Runnable(){ public void run(){
        status.setText(Relay.message);start.setText(Relay.active?"Stop all links":"Connect Passports");
        host.setEnabled(!Relay.active);token.setVisibility(Relay.active?View.GONE:View.VISIBLE);
        second.setVisibility(Relay.active?View.GONE:View.VISIBLE);
        for(int i=0;i<2;i++){
            String id=prefs.getString("id"+i,"");
            names[i].setText(name(i));
            states[i].setText((id.length()>=5?id.substring(id.length()-5)+"   ":"")+
                (Relay.active?Relay.states[i]:id.isEmpty()?"Available":"Remembered"));
            actions[i].setVisibility(Relay.active||!id.isEmpty()?View.VISIBLE:View.GONE);
            actions[i].setText(!Relay.active?"Forget":Relay.paused[i]?"Resume":"Pause");
        }
        ui.postDelayed(this,700);
    }};
    int dp(int n){return Math.round(getResources().getDisplayMetrics().density*n);}
    TextView label(LinearLayout box,String text,int size){
        TextView v=new TextView(this);
        v.setText(text); v.setTextSize(size); v.setTextColor(0xff17344a);
        v.setPadding(0,dp(5),0,dp(5)); box.addView(v); return v;
    }
    String name(int slot){return prefs.getString("name"+slot,"Passport "+(slot+1));}
    void rename(int slot){
        EditText field=new EditText(this);
        field.setSingleLine();field.setText(name(slot));field.selectAll();
        field.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(24)});
        new android.app.AlertDialog.Builder(this).setTitle("Name this Passport").setView(field)
          .setPositiveButton("Save",(d,w)->{
              String v=field.getText().toString().trim();
              if(!v.isEmpty())prefs.edit().putString("name"+slot,v).apply();
          }).setNegativeButton("Cancel",null).show();
    }
    void manage(int slot){
        if(Relay.active){
            startService(new android.content.Intent(this,Relay.class).putExtra("toggle",slot));return;
        }
        new android.app.AlertDialog.Builder(this).setTitle("Forget "+name(slot)+"?")
          .setMessage("This frees the slot on this phone. The Passport keeps its settings.")
          .setPositiveButton("Forget",(d,w)->{
              if(!Relay.active)prefs.edit().remove("id"+slot).remove("name"+slot).apply();
          }).setNegativeButton("Cancel",null).show();
    }
    Button button(LinearLayout box,String title){
        Button b=new Button(this);b.setText(title);b.setAllCaps(false);
        b.setTextColor(0xff006b67);b.setBackgroundColor(0x00000000);box.addView(b);return b;
    }
    void card(LinearLayout parent,int slot){
        LinearLayout box=new LinearLayout(this);box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16),dp(6),dp(16),0);
        android.graphics.drawable.GradientDrawable bg=new android.graphics.drawable.GradientDrawable();
        bg.setColor(0xffffffff);bg.setCornerRadius(dp(16));bg.setStroke(dp(1),0xffd4e5eb);box.setBackground(bg);
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);lp.topMargin=dp(12);
        parent.addView(box,lp);
        names[slot]=label(box,name(slot),20);
        states[slot]=label(box,"",15);states[slot].setTextColor(0xff226264);
        LinearLayout row=new LinearLayout(this);box.addView(row);
        button(row,"Rename").setOnClickListener(v->rename(slot));
        actions[slot]=button(row,"Pause");actions[slot].setOnClickListener(v->manage(slot));
    }
    protected void onCreate(Bundle state){
        super.onCreate(state);prefs=getSharedPreferences("passports",MODE_PRIVATE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        ScrollView scroll=new ScrollView(this);
        LinearLayout box=new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(24),dp(44),dp(24),dp(32));
        scroll.setBackgroundColor(0xfff2f7fa);scroll.addView(box);setContentView(scroll);
        label(box,"POCKET CONTROL   /   BLUETOOTH",13);
        label(box,"My Passports",30);
        label(box,"Rooms and controls over Bluetooth.\nKeep Tailscale connected. The link runs in the background.",16);
        host=new EditText(this);host.setHint("100.x.x.x or HTTPS address");host.setSingleLine();host.setText(prefs.getString("host",""));box.addView(host);
        token=new EditText(this);token.setHint("Passport 1 HA token"); token.setSingleLine();
        token.setInputType(129);token.setSaveEnabled(false);token.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);box.addView(token);
        second=new EditText(this);second.setHint("Passport 2 token (optional)");second.setSingleLine();
        second.setInputType(129);second.setSaveEnabled(false);
        second.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);box.addView(second);
        label(box,"Use each device's HA token. Leave the second blank to reuse the first. Tokens stay in memory only.",14);
        start=new Button(this);start.setText("Connect Passport");box.addView(start);
        start.setAllCaps(false);start.setBackgroundColor(0xff0c405c);start.setTextColor(0xffffffff);
        status=label(box,"Ready",15);
        card(box,0);card(box,1);
        label(box,"To add a Passport, hold OK on card four. If sharing a token, connect one at a time for initial naming.",14);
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
                String extra=second.getText().toString().trim();
                if(!extra.isEmpty() && extra.length()<32){Relay.message="Check the second token.";return;}
                String address=host.getText().toString().trim();
                URL url=Wire.endpoint(address);
                android.content.Intent intent=new android.content.Intent(this,Relay.class);
                intent.putExtra("url",url.toString());intent.putExtra("key",key);
                intent.putExtra("second",extra);
                startForegroundService(intent);token.setText("");second.setText("");
                prefs.edit().putString("host",address).apply();

            }catch(Exception e){Relay.message=("Check the Tailscale IP or HTTPS address.");}
        });
    }
    protected void onStart(){super.onStart();ui.post(refresh);}
    protected void onStop(){ui.removeCallbacks(refresh);token.setText("");second.setText("");super.onStop();}
}
