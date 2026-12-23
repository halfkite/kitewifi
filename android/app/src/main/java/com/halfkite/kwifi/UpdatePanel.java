package com.halfkite.kwifi;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.SystemClock;
import android.provider.Settings;
import android.view.View;
import android.widget.*;
import com.halfkite.kwifi.ui.ThemePalette;
import java.util.Locale;

final class UpdatePanel {
    private final Activity a;
    private final Updater u;
    private final TextView badge;
    private AlertDialog dialog;
    private AlertDialog prompt;
    private final Runnable notifyVersion = new Runnable(){
        @Override public void run(){
            boolean notify=u.available() && !u.ignored();
            badge.setText(BuildConfig.VERSION_NAME+(notify?" ↑":""));
            if(u.busy() && badge.isAttachedToWindow())badge.postDelayed(this,800);
            if(u.phase==Updater.Phase.READY && u.promptInstall && (a.hasWindowFocus() ||
                (dialog!=null && dialog.isShowing() && dialog.getWindow().getDecorView().hasWindowFocus()))
                && !a.isFinishing() && !a.isDestroyed()){
                u.promptInstall=false;
                prompt=new AlertDialog.Builder(a).setTitle("更新已就绪")
                    .setMessage("v"+u.release.version+" 已通过校验，现在打开系统安装界面？")
                    .setNegativeButton("稍后安装",null)
                    .setPositiveButton("立即安装",(d,w)->install()).show();
            }
        }
    };
    UpdatePanel(Activity a,TextView badge){
        this.a=a;this.badge=badge;u=Updater.get(a);
        badge.setContentDescription("软件更新");
        badge.setOnClickListener(v->open());
        u.startup();
        badge.post(notifyVersion);
    }
    void close(){
        if(prompt!=null)prompt.dismiss();
        if(dialog!=null)dialog.dismiss();
        badge.removeCallbacks(notifyVersion);
    }
    static String size(long bytes){
        return String.format(Locale.ROOT,"%.1f %s",bytes>=1048576?bytes/1048576.:bytes/1024.,bytes>=1048576?"MB":"KB");
    }
    private void install(){
        if(u.phase!=Updater.Phase.READY || !Updater.apk(a).isFile()){
            Toast.makeText(a,"更新包已失效，请重新下载",Toast.LENGTH_LONG).show();
            u.check();
            return;
        }
        try{
            if(!a.getPackageManager().canRequestPackageInstalls()){
                Toast.makeText(a,"请允许此来源安装应用，返回后再点安装",Toast.LENGTH_LONG).show();
                a.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,Uri.parse("package:"+a.getPackageName())));
                return;
            }
            a.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(UpdateProvider.uri(a),UpdateProvider.MIME)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
        }catch(ActivityNotFoundException|SecurityException e){
            Toast.makeText(a,"系统无法打开安装界面",Toast.LENGTH_LONG).show();
        }
    }
    void onFocus(){
        badge.removeCallbacks(notifyVersion);
        badge.post(notifyVersion);
    }
    void manualCheck(){
        if(!u.busy() && u.phase!=Updater.Phase.READY)u.check();
        open();
    }
    void open(){
        if(dialog!=null && dialog.isShowing())return;
        LinearLayout box=new LinearLayout(a);box.setOrientation(LinearLayout.VERTICAL);
        int pad=ThemePalette.dp(a,20);box.setPadding(pad,pad/2,pad,0);
        ScrollView scroll=new ScrollView(a);scroll.addView(box);
        TextView version=new TextView(a),status=new TextView(a),notes=new TextView(a),progress=new TextView(a);
        version.setTextSize(16);status.setPadding(0,pad/2,0,pad/2);
        box.addView(version);box.addView(status);
        ProgressBar bar=new ProgressBar(a,null,android.R.attr.progressBarStyleHorizontal);
        box.addView(bar);box.addView(progress);
        Spinner sources=new Spinner(a);
        sources.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,Updater.LABELS));
        sources.setSelection(u.prefs.getInt("source",0));
        box.addView(sources);
        EditText mirror=new EditText(a);
        mirror.setHint("https://镜像域名/");mirror.setSingleLine();
        mirror.setText(u.prefs.getString("mirror",""));
        box.addView(mirror);
        Button download=new Button(a),ignore=new Button(a),check=new Button(a);
        check.setText("检查更新");
        box.addView(download);box.addView(check);box.addView(ignore);
        CheckBox auto=new CheckBox(a);
        auto.setText("启动时自动检查（每天最多一次）");
        auto.setChecked(u.auto());
        auto.setOnCheckedChangeListener((v,checked)->u.prefs.edit().putBoolean("auto",checked).apply());
        box.addView(auto);
        CheckBox automatic=new CheckBox(a);
        automatic.setText("自动下载更新并提示安装（可能使用移动数据）");
        automatic.setChecked(u.autoDownload());
        automatic.setOnCheckedChangeListener((v,checked)->{
            u.prefs.edit().putBoolean("autoDownload",checked).apply();
            if(checked)auto.setChecked(true);
        });
        box.addView(automatic);box.addView(notes);
        dialog=new AlertDialog.Builder(a).setTitle("软件更新").setView(scroll).setNegativeButton("关闭",null).create();
        Runnable render=new Runnable(){
            @Override public void run(){
                box.removeCallbacks(this);
                Updater.Release r=u.release;
                boolean busy=u.busy(),available=r!=null && u.available(),ready=u.phase==Updater.Phase.READY;
                boolean downloading=u.phase==Updater.Phase.DOWNLOADING;
                version.setText("当前 v"+BuildConfig.VERSION_NAME+(r==null?"":"  ·  正式版 v"+r.version));
                status.setText((u.cached?"使用上次验证的版本信息\n":"")+u.message);
                notes.setVisibility(available?View.VISIBLE:View.GONE);
                String text=available?"\n"+r.name+" · "+size(r.size)+"\n\n"+r.notes:"";
                if(!notes.getText().toString().equals(text))notes.setText(text);
                bar.setVisibility(busy?View.VISIBLE:View.GONE);
                bar.setIndeterminate(!downloading);
                progress.setVisibility(downloading?View.VISIBLE:View.GONE);
                if(downloading && r!=null){
                    long bytes=u.bytes,speed=bytes*1000/Math.max(1,SystemClock.elapsedRealtime()-u.started);
                    bar.setProgress((int)(100*bytes/r.size));
                    progress.setText(u.source+"\n"+size(bytes)+" / "+size(r.size)+" · "+size(speed)+"/s"+
                        (speed>0?" · 约剩 "+(long)Math.ceil((r.size-bytes)/(double)speed)+" 秒":""));
                }
                sources.setVisibility(available&&!ready?View.VISIBLE:View.GONE);
                sources.setEnabled(!busy);
                mirror.setVisibility(available&&!ready&&sources.getSelectedItemPosition()==4?View.VISIBLE:View.GONE);
                mirror.setEnabled(!busy);
                download.setVisibility(available&&!busy?View.VISIBLE:View.GONE);
                download.setText(ready?"安装已验证的更新":u.phase==Updater.Phase.ERROR?"重试下载":"下载更新");
                check.setText(busy?"取消":"检查更新");
                ignore.setVisibility(available&&!busy?View.VISIBLE:View.GONE);
                ignore.setText(u.ignored()?"恢复提醒":"忽略此版本");
                badge.removeCallbacks(notifyVersion);
                notifyVersion.run();
                if(busy)box.postDelayed(this,350);
            }
        };
        sources.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
            public void onItemSelected(AdapterView<?> parent,View view,int position,long id){render.run();}
            public void onNothingSelected(AdapterView<?> parent){}
        });
        check.setOnClickListener(v->{if(u.busy())u.cancel();else u.check();render.run();});
        ignore.setOnClickListener(v->{
            if(u.release!=null)u.prefs.edit().putString("ignored",u.ignored()?"":u.release.version).apply();
            render.run();
        });
        download.setOnClickListener(v->{
            try{
                if(u.phase==Updater.Phase.READY)install();
                else u.download(sources.getSelectedItemPosition(),mirror.getText().toString().trim(),false);
                render.run();
            }catch(IllegalArgumentException err){mirror.setError(err.getMessage());}
        });
        dialog.setOnDismissListener(d->{box.removeCallbacks(render);if(dialog==d)dialog=null;});
        dialog.show();
        if(u.phase==Updater.Phase.IDLE || u.phase==Updater.Phase.CANCELED)u.check();
        render.run();
    }
}
