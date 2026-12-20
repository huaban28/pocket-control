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
    TokenStore vault;
    CheckBox remember,shared;
    Button remove;
    TextView tokenHint;
    boolean saved;
    void showStorage(){
        saved=vault.exists();
        token.setHint(saved?"Passport 1 - saved, type to change":"Passport 1 HA token");
        second.setHint(saved?"Passport 2 - blank keeps current":"Passport 2 token (optional)");
        tokenHint.setText(saved?"Saved on this phone. Blank fields keep existing tokens. Stop links before editing.":
            "Enter the matching HA tokens once. Leave the second blank to share the first.");
    }
    void deleteSaved(){
        new android.app.AlertDialog.Builder(this).setTitle("Delete saved tokens?")
            .setMessage("Remove both tokens from this phone. Your Passports and Home Assistant keep their settings.")
            .setNegativeButton("Cancel",null).setPositiveButton("Delete",(dialog,which)->{
                if(Relay.active)return;
                try{
                    prefs.edit().putBoolean("resume",false).apply();
                    vault.clear();
                    prefs.edit().putBoolean("remember",false).apply();
                    remember.setChecked(false);
                    token.setText("");second.setText("");shared.setChecked(false);
                    Relay.message="Saved tokens removed";
                }catch(Exception e){Relay.message="Could not remove tokens. Clear app storage.";}
                showStorage();
            }).show();
    }
    void connect(boolean auto){
        if(Relay.active)return;
        if(checkSelfPermission("android.permission.BLUETOOTH_SCAN")!=PackageManager.PERMISSION_GRANTED ||
           checkSelfPermission("android.permission.BLUETOOTH_CONNECT")!=PackageManager.PERMISSION_GRANTED){
            if(!auto)requestPermissions(new String[]{"android.permission.BLUETOOTH_SCAN","android.permission.BLUETOOTH_CONNECT"},1);
            Relay.message="Allow Nearby devices, then tap Connect again.";return;
        }
        String address=host.getText().toString().trim();
        String endpoint;
        try{endpoint=Wire.endpoint(address).toString();}
        catch(Exception e){Relay.message="Check the Tailscale IP or HTTPS address.";return;}
        String key=token.getText().toString().trim();
        String extra=second.getText().toString().trim();
        if(saved){
            try{
                String[] old=vault.load(endpoint);
                if(key.isEmpty())key=old[0];
                if(extra.isEmpty())extra=old[1];
                if(shared.isChecked())extra="";
            }catch(Exception e){
                Relay.message="Saved tokens unavailable for this address. Restore the original address or delete saved tokens.";return;
            }
        }
        if(key.length()<32 || (!extra.isEmpty() && extra.length()<32)){
            Relay.message="Check the HA token fields.";return;
        }
        boolean keep=remember.isChecked();
        try{
            if(keep && (!auto || !saved))vault.save(endpoint,key,extra);
            else if(!keep && saved)vault.clear();
        }catch(Exception e){
            Relay.message="Could not update secure storage. Check the device Keystore.";return;
        }
        try{
            prefs.edit().putString("host",address).putBoolean("remember",keep).putBoolean("resume",keep).apply();
            Relay.prepare(endpoint,key,extra);
            startForegroundService(new android.content.Intent(this,Relay.class).setAction("local.pocket.link.CONNECT"));
            token.setText("");second.setText("");shared.setChecked(false);
            showStorage();
        }catch(Exception e){
            Relay.cancelPending();
            prefs.edit().putBoolean("resume",false).apply();
            Relay.message="Could not start the link. Try again.";
        }
    }

    final Runnable refresh=new Runnable(){ public void run(){
        status.setText(Relay.message);start.setText(Relay.active?"Stop all links":"Connect Passports");
        host.setEnabled(!Relay.active);token.setVisibility(Relay.active?View.GONE:View.VISIBLE);
        second.setVisibility(Relay.active?View.GONE:View.VISIBLE);
        remember.setVisibility(Relay.active?View.GONE:View.VISIBLE);
        shared.setVisibility(saved&&!Relay.active?View.VISIBLE:View.GONE);
        remove.setVisibility(saved&&!Relay.active?View.VISIBLE:View.GONE);
        tokenHint.setVisibility(Relay.active?View.GONE:View.VISIBLE);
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
        vault=new TokenStore(this);
        remember=new CheckBox(this);remember.setText("Remember tokens on this phone");
        remember.setChecked(prefs.getBoolean("remember",true));box.addView(remember);
        shared=new CheckBox(this);shared.setText("Replace token 2 with token 1");box.addView(shared);
        shared.setOnCheckedChangeListener((v,checked)->second.setEnabled(!checked));
        tokenHint=label(box,"",14);
        remove=button(box,"Delete saved tokens");remove.setOnClickListener(v->deleteSaved());
        showStorage();
        start=new Button(this);start.setText("Connect Passport");box.addView(start);
        start.setAllCaps(false);start.setBackgroundColor(0xff0c405c);start.setTextColor(0xffffffff);
        status=label(box,"Ready",15);
        card(box,0);card(box,1);
        label(box,"To add a Passport, hold OK on card four. If sharing a token, connect one at a time for initial naming.",14);
        label(box,"Hold UP for rooms. Press OK to open or toggle. Hold UP to go back. On the fourth card hold OK for Wi-Fi.",15);
        if(checkSelfPermission("android.permission.POST_NOTIFICATIONS")!=PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"},2);
        start.setOnClickListener(v->{
            if(Relay.active){
                prefs.edit().putBoolean("resume",false).commit();
                stopService(new android.content.Intent(this,Relay.class));return;
            }
            connect(false);
        });
        if(saved && !Relay.active && prefs.getBoolean("resume",false))connect(true);
    }
    protected void onStart(){super.onStart();ui.post(refresh);}
    protected void onStop(){ui.removeCallbacks(refresh);token.setText("");second.setText("");super.onStop();}
}
