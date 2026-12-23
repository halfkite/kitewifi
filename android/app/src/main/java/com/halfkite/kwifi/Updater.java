package com.halfkite.kwifi;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Build;
import android.os.SystemClock;
import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import javax.net.ssl.HttpsURLConnection;
import org.json.*;

final class Updater {
    static final String API="https://api.github.com/repos/halfkite/kitewifi/releases/latest";
    static final String BASE="https://github.com/halfkite/kitewifi/releases/download/";
    static final String[] PREFIXES={"","https://gh-proxy.com/","https://gh-proxy.org/"};
    static final String[] LABELS={"自动切换（GitHub 优先）","GitHub 官方","gh-proxy.com","gh-proxy.org","自定义 HTTPS 镜像"};
    private static final Pattern VERSION=Pattern.compile("(0|[1-9][0-9]{0,5})\\.(0|[1-9][0-9]{0,5})\\.(0|[1-9][0-9]{0,5})(?:-r(0|[1-9][0-9]?))?");
    private static final int MANIFEST_LIMIT=1024*1024;
    static int[] version(String s) {
        Matcher m=VERSION.matcher(s);
        if(!m.matches()) throw new IllegalArgumentException("无法识别版本号");
        int[] result={0,0,0,99};
        for(int i=0;i<4;i++) if(m.group(i+1)!=null) result[i]=Integer.parseInt(m.group(i+1));
        if(m.group(4)!=null && result[3]>=99) throw new IllegalArgumentException("无效修订号");
        return result;
    }
    static boolean newer(String candidate,String current) {
        int[] a=version(candidate),b=version(current);
        for(int i=0;i<a.length;i++) if(a[i]!=b[i]) return a[i]>b[i];
        return false;
    }

    static final class Release {
        final String version,name,url,digest,notes;
        final long size;
        Release(String raw) throws JSONException {
            JSONObject json=new JSONObject(raw);
            String tag=json.getString("tag_name");
            if(!tag.startsWith("v") || json.getBoolean("draft") || json.getBoolean("prerelease"))
                throw new JSONException("不是正式发行版");
            version=tag.substring(1);
            version(version);
            name="kitewifi-"+version+".apk";
            url=BASE+tag+"/"+name;
            notes=json.optString("body","");
            JSONArray list=json.getJSONArray("assets");
            for(int i=0;i<list.length();i++){
                JSONObject file=list.getJSONObject(i);
                if(!name.equals(file.optString("name")) || !"uploaded".equals(file.optString("state"))
                    || !url.equals(file.optString("browser_download_url"))) continue;
                String hash=file.optString("digest","");
                long length=file.optLong("size",-1);
                if(!hash.matches("sha256:[0-9a-f]{64}") || length<=0 || length>256L*1024*1024) break;
                digest=hash.substring(7);
                size=length;
                return;
            }
            throw new JSONException("未找到带 SHA-256 校验值的正式 APK");
        }
    }

    enum Phase { IDLE, CHECKING, CHECKED, DOWNLOADING, READY, ERROR, CANCELED }
    private static Updater instance;
    static synchronized Updater get(Context context) {
        if(instance==null) instance=new Updater(context.getApplicationContext());
        return instance;
    }
    private final Context context;
    final SharedPreferences prefs;
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    volatile Phase phase=Phase.IDLE;
    volatile Release release;
    volatile String message="",source="";
    volatile boolean cached;
    volatile boolean promptInstall;
    volatile long bytes,started;
    private volatile boolean canceled;
    private Updater(Context c) {
        context=c;
        prefs=c.getSharedPreferences("update_preferences",Context.MODE_PRIVATE);
    }
    boolean busy(){return phase==Phase.CHECKING || phase==Phase.DOWNLOADING;}
    boolean available(){return release!=null && newer(release.version,BuildConfig.VERSION_NAME);}
    boolean ignored(){return release!=null && release.version.equals(prefs.getString("ignored",""));}
    boolean auto(){return prefs.getBoolean("auto",true);}
    boolean autoDownload(){return prefs.getBoolean("autoDownload",false);}
    boolean shouldDownload(){return autoDownload() && !cached && available() && !ignored() && !canceled;}
    void startup(){
        if(phase==Phase.IDLE && auto() && System.currentTimeMillis()-prefs.getLong("last",0)>86400000L) check();
    }
    void cancel(){if(busy()) canceled=true;}

    // Whole jobs share one executor and never retain a window or Activity.
    synchronized void check(){
        if(busy())return;
        promptInstall=false;
        prefs.edit().putLong("last",System.currentTimeMillis()).apply();
        canceled=false;cached=false;release=null;message="正在查询 GitHub…";phase=Phase.CHECKING;
        worker.execute(()->{
            try {
                String json;
                try(InputStream input=open(API,false);ByteArrayOutputStream buf=new ByteArrayOutputStream()){
                    byte[] block=new byte[8192];
                    for(int n;(n=input.read(block))!=-1;){
                        if(canceled)throw new InterruptedIOException();
                        if(buf.size()+n>MANIFEST_LIMIT)throw new IOException("发行信息过大");
                        buf.write(block,0,n);
                    }
                    json=buf.toString(StandardCharsets.UTF_8.name());
                }
                Release result=new Release(json);
                if(canceled)throw new InterruptedIOException();
                prefs.edit().putString("manifest",json).apply();
                release=result;
                checked();
            }catch(IOException|JSONException|RuntimeException e){
                if(canceled){failed("已取消");return;}
                String raw=prefs.getString("manifest","");
                try{
                    release=new Release(raw);
                    cached=true;
                    checked();
                }catch(JSONException|IllegalArgumentException badCache){failed("检查失败 · "+e.getMessage());}
            }
        });
    }
    private synchronized void checked(){
        if(canceled){failed("已取消");return;}
        message=(cached?"网络检查失败，使用上次验证的信息\n":"")+
            (available()?"发现新版本":release.version.equals(BuildConfig.VERSION_NAME)?"已是最新版本":"本机版本高于已发布的正式版");
        phase=Phase.CHECKED;
        if(shouldDownload()){
            try{download(prefs.getInt("source",0),prefs.getString("mirror",""),true);}
            catch(IllegalArgumentException e){failed(e.getMessage());}
        }
    }
    private void failed(String error){
        message=canceled?"操作已取消":error;
        phase=canceled?Phase.CANCELED:Phase.ERROR;
    }

    static String[] sources(int index,String custom){
        if(index==0)return PREFIXES.clone();
        if(index>0 && index<=PREFIXES.length)return new String[]{PREFIXES[index-1]};
        if(index!=4 || custom.length()>512 || !custom.matches("https://[a-zA-Z0-9.-]+(?::[0-9]{1,5})?(?:/[a-zA-Z0-9._~/\\-]*)?"))
            throw new IllegalArgumentException("请输入有效的 HTTPS 镜像前缀");
        return new String[]{custom.endsWith("/")?custom:custom+"/"};
    }
    private InputStream open(String address,boolean follow) throws IOException {
        URL url=new URL(address);
        for(int i=0;i<6;i++){
            if(canceled)throw new InterruptedIOException();
            if(!"https".equals(url.getProtocol()) || url.getUserInfo()!=null)throw new IOException("仅允许 HTTPS");
            HttpsURLConnection conn=(HttpsURLConnection)url.openConnection();
            conn.setConnectTimeout(8000);conn.setReadTimeout(15000);
            conn.setInstanceFollowRedirects(false);conn.setUseCaches(false);
            conn.setRequestProperty("User-Agent","kitewifi/"+BuildConfig.VERSION_NAME);
            conn.setRequestProperty("Accept-Encoding","identity");
            boolean handedOff=false;
            try{
                int code=conn.getResponseCode();
                if(code==200){
                    InputStream stream=conn.getInputStream();
                    handedOff=true;
                    return new FilterInputStream(stream) {
                        @Override public void close() throws IOException {try{super.close();}finally{conn.disconnect();}}
                    };
                }
                if(follow && (code==301 || code==302 || code==303 || code==307 || code==308)){
                    String next=conn.getHeaderField("Location");
                    if(next==null) throw new IOException("重定向地址为空");
                    url=new URL(url,next);
                    continue;
                }
                throw new IOException("HTTP "+code);
            }finally{if(!handedOff)conn.disconnect();}
        }
        throw new IOException("重定向次数过多");
    }
    static File apk(Context c){return new File(c.getCacheDir(),"kitewifi-update.apk");}
    static String hex(byte[] bytes){
        StringBuilder s=new StringBuilder();
        for(byte b:bytes)s.append(String.format(Locale.ROOT,"%02x",b&255));
        return s.toString();
    }
    static void verify(long length,String sha,Release target) throws IOException {
        if(length!=target.size || !sha.equals(target.digest))throw new IOException("文件长度或 SHA-256 不匹配");
    }
    synchronized void download(int index,String custom,boolean automatic) {
        if(busy() || !available())return;
        String[] sources=sources(index,custom);
        SharedPreferences.Editor edit=prefs.edit().putInt("source",index);
        if(index==4) edit.putString("mirror",custom);
        edit.apply();
        Release target=release;
        bytes=0;source="";canceled=false;message="准备下载";phase=Phase.DOWNLOADING;
        worker.execute(()->{
            File part=new File(context.getCacheDir(),"kitewifi-update.part.apk");
            String error="";
            try {
                for(String prefix:sources){
                    if(canceled)break;
                    source=prefix.isEmpty()?"GitHub":prefix;
                    bytes=0; started=SystemClock.elapsedRealtime();
                    message=error.isEmpty()?"下载中":error+"，切换下载源";
                    try{
                        MessageDigest digest=MessageDigest.getInstance("SHA-256");
                        try(InputStream input=open(prefix+target.url,true); FileOutputStream out=new FileOutputStream(part)){
                            byte[] block=new byte[65536];
                            for(int n;(n=input.read(block))!=-1;){
                                if(canceled)throw new InterruptedIOException();
                                if(bytes+n>target.size)throw new IOException("数据超过预期大小");
                                out.write(block,0,n);digest.update(block,0,n);bytes+=n;
                            }
                        }
                        verify(bytes,hex(digest.digest()),target);
                    }catch(IOException ex){error="下载失败 · "+ex.getMessage();continue;}
                    if(canceled)break;
                    verifyIdentity(context,part,target.version);
                    if(canceled)break;
                    Files.move(part.toPath(),apk(context).toPath(),StandardCopyOption.REPLACE_EXISTING,StandardCopyOption.ATOMIC_MOVE);
                    message="下载完成 · SHA-256、包名和签名均已验证";
                    promptInstall=automatic;
                    phase=Phase.READY;
                    return;
                }
                failed(error);
            }catch(IOException|NoSuchAlgorithmException|PackageManager.NameNotFoundException|RuntimeException e){
                failed("更新包不可用 · "+e.getMessage());
            }finally{
                if(part.exists() && !part.delete()) android.util.Log.w("kitewifi","Cannot remove incomplete update");
            }
        });
    }
    private static Signature[] signers(PackageInfo pkg){
        if(Build.VERSION.SDK_INT>=28)return pkg.signingInfo==null?null:pkg.signingInfo.getApkContentsSigners();
        return pkg.signatures;
    }
    static void verifyIdentity(Context c,File file,String version) throws IOException,PackageManager.NameNotFoundException {
        PackageManager pm=c.getPackageManager();
        int flags=Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;
        PackageInfo update=pm.getPackageArchiveInfo(file.getAbsolutePath(),flags);
        PackageInfo current=pm.getPackageInfo(c.getPackageName(),flags);
        if(update==null || !current.packageName.equals(update.packageName) || !version.equals(update.versionName)
            || update.versionCode<=current.versionCode)throw new IOException("包名或版本不符");
        Signature[] expected=signers(current);
        if(expected==null || expected.length==0 || !Arrays.equals(expected,signers(update)))
            throw new IOException("与当前应用签名不一致，无法覆盖安装。请保留当前版本。");
    }
}
