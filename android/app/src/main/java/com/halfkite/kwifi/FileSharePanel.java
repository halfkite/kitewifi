package com.halfkite.kwifi;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.view.*;
import android.widget.*;
import java.net.*;
import java.util.*;
import org.json.*;
import io.nayuki.qrcodegen.QrCode;

final class FileSharePanel {
    static final int PICK=5731;
    private final Activity a;
    private Uri tree;
    private AlertDialog dialog;
    private TextView folder;
    FileSharePanel(Activity a){this.a=a;}
    private int grantFlags;
    void selected(Uri uri,int flags){
        grantFlags=flags;
        tree=uri;
        if(folder!=null)folder.setText(DocumentsContract.getTreeDocumentId(uri));
    }
    void close(){if(dialog!=null)dialog.dismiss();}
    private void toast(String s){Toast.makeText(a,s,Toast.LENGTH_LONG).show();}
    private Button button(String text){Button b=new Button(a);b.setText(text);return b;}
    private static String newPassword(){
        String chars="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        java.security.SecureRandom random=new java.security.SecureRandom();
        StringBuilder pw=new StringBuilder();
        for(int n=0;n<8;n++)pw.append(chars.charAt(random.nextInt(chars.length())));
        return pw.toString();
    }
    private TextView label(String text){TextView l=new TextView(a);l.setText(text);l.setPadding(0,12,0,12);return l;}
    private Bitmap code(String url){
        QrCode q=QrCode.encodeText(url,QrCode.Ecc.MEDIUM);
        int side=(q.size+8)*8;
        Bitmap bitmap=Bitmap.createBitmap(side,side,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(bitmap);canvas.drawColor(Color.WHITE);
        Paint ink=new Paint();ink.setColor(Color.BLACK);
        for(int y=0;y<q.size;y++)for(int x=0;x<q.size;x++)if(q.getModule(x,y))
            canvas.drawRect((x+4)*8,(y+4)*8,(x+5)*8,(y+5)*8,ink);
        return bitmap;
    }
    void open(String hotspot){
        if(Build.VERSION.SDK_INT<29){toast("文件分享需要 Android 10 及以上");return;}
        if(dialog!=null&&dialog.isShowing())return;
        SharedPreferences prefs=a.getSharedPreferences("file-share",Context.MODE_PRIVATE);
        if(tree==null){
            for(UriPermission grant:a.getContentResolver().getPersistedUriPermissions()){
                if(grant.isReadPermission()&&grant.getUri().toString().equals(prefs.getString("Uri",""))){
                    tree=grant.getUri();break;
                }
            }
        }
        ScrollView scroll=new ScrollView(a);
        LinearLayout box=new LinearLayout(a);box.setOrientation(LinearLayout.VERTICAL);
        int pad=(int)(a.getResources().getDisplayMetrics().density*18);
        box.setPadding(pad,0,pad,0);scroll.addView(box);
        LinearLayout config=new LinearLayout(a);config.setOrientation(LinearLayout.VERTICAL);box.addView(config);
        Button choose=button("选择共享文件夹");
        choose.setOnClickListener(v->{
            try{a.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION),PICK);}
            catch(ActivityNotFoundException e){toast("系统没有可用的文件夹选择器");}
        });
        config.addView(choose);
        folder=label(tree==null?"尚未选择":DocumentsContract.getTreeDocumentId(tree));config.addView(folder);
        List<String> addresses=new ArrayList<>(),labels=new ArrayList<>();
        labels.add("仅本机 · 127.0.0.1");addresses.add("127.0.0.1/32");
        int preferred=0;
        try{
            for(NetworkInterface ni:Collections.list(NetworkInterface.getNetworkInterfaces())){
                if(!ni.isUp()||ni.isLoopback()||ni.getName().startsWith("tun"))continue;
                for(InterfaceAddress x:ni.getInterfaceAddresses()){
                    InetAddress ip=x.getAddress();
                    if(!(ip instanceof Inet4Address)||!ip.isSiteLocalAddress())continue;
                    boolean ap=ni.getName().equals(hotspot);
                    if(ap||(preferred==0 && ni.getName().startsWith("wlan")))preferred=addresses.size();
                    addresses.add(ip.getHostAddress()+"/"+x.getNetworkPrefixLength());
                    labels.add((ap?"热点 · ":ni.getName()+" · ")+ip.getHostAddress());
                }
            }
        }catch(SocketException|SecurityException e){toast("无法读取网卡地址");}
        Spinner net=new Spinner(a);net.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,labels));
        config.addView(label("本机地址  127.0.0.1\n同时允许以下局域网访问"));
        if(prefs.contains("Address"))preferred=Math.max(0,addresses.indexOf(prefs.getString("Address","")));
        net.setSelection(preferred);config.addView(net);
        CheckBox auto=new CheckBox(a);auto.setText("自动生成临时密码");config.addView(auto);
        EditText pass=new EditText(a);pass.setHint("访问密码（留空时凭链接访问）");
        pass.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD);
        pass.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(64)});
        config.addView(pass);
        Button regenerate=button("重新生成"),copyPass=button("复制密码");
        regenerate.setOnClickListener(v->pass.setText(newPassword()));config.addView(regenerate);
        CheckBox include=new CheckBox(a);include.setText("链接和二维码附带临时密码");config.addView(include);
        config.addView(label("仅适用于自动生成的密码。对方打开链接或扫码后会自动填入密码，点击「进入分享」即可访问。请勿转发给陌生人。"));
        auto.setOnCheckedChangeListener((v,on)->{
            pass.setFocusableInTouchMode(!on);pass.setFocusable(!on);
            pass.setText(on?newPassword():"");regenerate.setVisibility(on?View.VISIBLE:View.GONE);
            include.setEnabled(on);if(!on)include.setChecked(false);
        });
        auto.setChecked(true);
        CheckBox upload=new CheckBox(a);upload.setText("允许其他设备上传文件");config.addView(upload);
        config.addView(label("关闭时，对方只能浏览和下载。开启后，对方可把文件发到共享文件夹下的「kitewifi 收件箱」，不能覆盖或删除已有文件。"));
        CheckBox timed=new CheckBox(a);timed.setText("定时关闭分享");config.addView(timed);
        LinearLayout timing=new LinearLayout(a);timing.setOrientation(LinearLayout.VERTICAL);
        timing.setVisibility(View.GONE);config.addView(timing);
        timed.setOnCheckedChangeListener((v,on)->timing.setVisibility(on?View.VISIBLE:View.GONE));
        int[] minutes={10,30,60,120,360,0};
        Spinner duration=new Spinner(a);
        duration.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,
            new String[]{"10 分钟","30 分钟","1 小时","2 小时","6 小时","自定义"}));
        duration.setSelection(1);timing.addView(duration);
        EditText custom=new EditText(a);custom.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
        custom.setHint("输入 1 至 1440 分钟");custom.setVisibility(View.GONE);timing.addView(custom);
        duration.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
            public void onItemSelected(AdapterView<?> parent,View view,int pos,long id){custom.setVisibility(minutes[pos]==0?View.VISIBLE:View.GONE);}
            public void onNothingSelected(AdapterView<?> parent){}
        });
        timing.addView(label("到时链接失效，正在传输的文件也会中断。"));
        auto.setChecked(prefs.getBoolean("Generated",true));
        include.setChecked(auto.isChecked()&&prefs.getBoolean("IncludePassword",false));
        upload.setChecked(prefs.getBoolean("Upload",false));
        int savedMins=prefs.getInt("DurationSeconds",0)/60;
        if(savedMins>0){
            timed.setChecked(true);
            int index=minutes.length-1;
            if(!prefs.getBoolean("Custom",false)){
                for(int n=0;n<minutes.length;n++)if(minutes[n]==savedMins)index=n;
            }
            duration.setSelection(index);custom.setText(Integer.toString(savedMins));
        }
        config.addView(label("关闭面板后仍会继续分享，可在通知栏停止。文件和密码通过 HTTP 明文传输，请只在可信的 Wi-Fi 或热点下使用。"));
        TextView current=label("");box.addView(current);
        CheckBox reveal=new CheckBox(a);reveal.setText("显示密码");box.addView(reveal);box.addView(copyPass);
        reveal.setOnCheckedChangeListener((v,on)->{
            pass.setTransformationMethod(on?null:android.text.method.PasswordTransformationMethod.getInstance());
            current.setTransformationMethod(pass.getTransformationMethod());
        });
        current.setTransformationMethod(pass.getTransformationMethod());
        copyPass.setOnClickListener(v->{
            String value=(current.getVisibility()==View.VISIBLE?current:pass).getText().toString();
            if(value.isEmpty()){toast("没有可复制的密码");return;}
            a.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("kitewifi",value));toast("密码已复制");
        });
        TextView state=label("");box.addView(state);
        Button toggle=button("开启分享");box.addView(toggle);
        ImageView image=new ImageView(a);box.addView(image,new LinearLayout.LayoutParams(-1,pad*12));
        TextView link=label("");link.setTextIsSelectable(true);box.addView(link);
        Button copy=button("复制局域网链接");box.addView(copy);
        TextView local=label("");local.setTextIsSelectable(true);box.addView(local);
        Button localCopy=button("复制本机链接");box.addView(localCopy);
        localCopy.setOnClickListener(v->{a.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("kitewifi",local.getText()));toast("已复制本机链接");});
        copy.setOnClickListener(v->{a.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("kitewifi",link.getText()));toast("已复制");});
        TextView rows=label("");box.addView(rows);
        Runnable refresh=new Runnable(){
            public void run(){
                box.removeCallbacks(this);
                JSONObject s;
                try{s=FileShareService.status();}catch(IllegalStateException e){state.setText(e.getMessage());return;}
                String pw=s.optString("TemporaryPassword","");
                String suffix=s.optBoolean("IncludePassword")&&!pw.isEmpty()?"#pw="+Uri.encode(pw):"";
                String url=s.optString("URL","")+suffix;
                boolean running=!url.isEmpty();
                config.setVisibility(running?View.GONE:View.VISIBLE);
                String localUrl=s.optString("LocalURL","")+suffix;
                current.setVisibility(running&&!pw.isEmpty()?View.VISIBLE:View.GONE);
                for(View v:new View[]{reveal,copyPass})v.setVisibility(!running||!pw.isEmpty()?View.VISIBLE:View.GONE);
                local.setText(localUrl);
                for(View v:new View[]{local,localCopy,rows})v.setVisibility(running?View.VISIBLE:View.GONE);
                for(View v:new View[]{image,link,copy})v.setVisibility(running&&!url.equals(localUrl)?View.VISIBLE:View.GONE);
                if(!url.contentEquals(link.getText())){
                    image.setImageBitmap(running?code(url):null);link.setText(url);
                    current.setText(pw);reveal.setChecked(false);
                    pass.setText(!running&&auto.isChecked()?newPassword():"");
                }
                state.setText(running?(s.optBoolean("Upload")?"允许上传至 kitewifi 收件箱":"只读分享中")+" · 在线地址 "+s.optInt("Online")+"\n关闭面板后仍在分享，停止后链接失效。":FileShareService.error);
                if(running&&s.optLong("ExpiresAt")>0){
                    long left=Math.max(0,(s.optLong("ExpiresAt")-System.currentTimeMillis()+999)/1000);
                    state.append("\n将在 "+left/60+" 分 "+left%60+" 秒后自动停止分享");
                }
                String caption=running?"停止分享":"开启分享";
                if(!caption.contentEquals(toggle.getText()))toggle.setText(caption);
                if(!toggle.isEnabled())toggle.setEnabled(true);
                toggle.setOnClickListener(v->{
                    Intent intent=new Intent(a,FileShareService.class);
                    if(running){a.stopService(intent);}
                    else{
                        String address=addresses.get(net.getSelectedItemPosition());
                        if(tree==null||address.isEmpty()){toast("请先选择文件夹和网卡");return;}
                        if(!auto.isChecked()&&pass.length()==0&&prefs.getBoolean("ManualPassword",false)){
                            toast("上次使用了手动密码，请重新输入或勾选自动生成临时密码");return;
                        }
                        int mins=timed.isChecked()?minutes[duration.getSelectedItemPosition()]:0;
                        if(timed.isChecked()&&mins==0){
                            try{mins=Integer.parseInt(custom.getText().toString());}
                            catch(NumberFormatException e){mins=0;}
                            if(mins<1||mins>1440){toast("请输入 1 到 1440 之间的整数分钟数");return;}
                        }
                        try{
                            JSONObject cfg=new JSONObject().put("Action","start").put("Uri",tree.toString())
                                .put("GrantFlags",grantFlags).put("Custom",minutes[duration.getSelectedItemPosition()]==0)
                                .put("Generated",auto.isChecked()).put("IncludePassword",include.isChecked()).put("DurationSeconds",mins*60)
                                .put("Address",address).put("Password",pass.getText().toString()).put("Upload",upload.isChecked());
                            a.startForegroundService(intent.putExtra("config",cfg.toString()));
                        }catch(JSONException|RuntimeException e){toast("无法启动分享服务");return;}
                    }
                    toggle.setEnabled(false);box.removeCallbacks(this);box.postDelayed(this,400);
                });
                JSONArray list=s.optJSONArray("Transfers");
                StringBuilder text=new StringBuilder("本次传输");
                if(list!=null)for(int i=0;i<list.length();i++){
                    JSONObject t=list.optJSONObject(i);
                    long bytes=t.optLong("Bytes");
                    text.append("\n").append(t.optString("Name")).append(" · ").append(t.optString("Client"))
                        .append("\n").append(t.optString("State")).append(" · ").append(UpdatePanel.size(bytes));
                    if(t.optString("State").endsWith("中"))text.append(" · ").append(UpdatePanel.size(bytes*1000/Math.max(1,System.currentTimeMillis()-t.optLong("Started")))).append("/s");
                }
                rows.setText(text);box.postDelayed(this,1500);
            }
        };
        dialog=new AlertDialog.Builder(a).setTitle("局域网文件分享").setView(scroll).setNegativeButton("关闭面板",null).create();
        dialog.setOnDismissListener(d->box.removeCallbacks(refresh));
        dialog.show();refresh.run();
    }
}
