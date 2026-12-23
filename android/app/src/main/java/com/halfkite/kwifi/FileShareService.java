package com.halfkite.kwifi;

import android.app.*;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.os.*;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.*;
import java.nio.charset.StandardCharsets;
import org.json.*;

public final class FileShareService extends Service {
    private static final String INBOX="kitewifi 收件箱";
    private static volatile ContentResolver resolver;
    static volatile String error="";
    private final Handler handler=new Handler(Looper.getMainLooper());
    private final Runnable checkExpiry=new Runnable(){
        @Override public void run(){
            long deadline=status().optLong("ExpiresAt");
            if(deadline==0){stopSelf();return;}
            handler.postDelayed(this,Math.max(100,Math.min(30000,deadline-System.currentTimeMillis())));
        }
    };
    private static native byte[] command(byte[] data);

    static JSONObject run(JSONObject msg){
        try{
            System.loadLibrary("kwtraffic");
            return new JSONObject(new String(command(msg.toString().getBytes(StandardCharsets.UTF_8)),StandardCharsets.UTF_8));
        }catch(JSONException|LinkageError ex){throw new IllegalStateException("分享组件不可用",ex);}
    }
    static JSONObject status(){return resolver==null?new JSONObject():run(new JSONObject());}

    @Override public IBinder onBind(Intent i){return null;}
    @Override public int onStartCommand(Intent i,int flags,int startId){
        if(i==null || "stop".equals(i.getAction())){stopSelf();return START_NOT_STICKY;}
        NotificationManager nm=getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("files","局域网文件分享",NotificationManager.IMPORTANCE_LOW));
        PendingIntent stop=PendingIntent.getService(this,0,new Intent(this,FileShareService.class).setAction("stop"),PendingIntent.FLAG_IMMUTABLE);
        PendingIntent open=PendingIntent.getActivity(this,0,new Intent(this,MainActivity.class),PendingIntent.FLAG_IMMUTABLE);
        startForeground(1004,new Notification.Builder(this,"files").setSmallIcon(R.drawable.ic_stat_kwifi)
            .setContentTitle("局域网文件分享中").setContentText("点击进入 kitewifi 管理分享").setContentIntent(open)
            .addAction(new Notification.Action.Builder(null,"停止分享",stop).build()).setOngoing(true).build());
        resolver=getContentResolver();
        try{
            JSONObject config=new JSONObject(i.getStringExtra("config"));
            JSONObject result=run(config);
            error=result.optString("error","");
            handler.removeCallbacks(checkExpiry);
            if(result.optLong("ExpiresAt")>0)handler.post(checkExpiry);
            if(!result.has("URL"))stopSelf();
            else remember(config);
        }catch(JSONException|IllegalStateException ex){error="启动分享失败，请检查组件和文件夹权限";stopSelf();}
        return START_NOT_STICKY;
    }
    private void remember(JSONObject config){
        SharedPreferences prefs=getSharedPreferences("file-share",MODE_PRIVATE);
        String old=prefs.getString("Uri","");
        Uri tree=Uri.parse(config.optString("Uri"));
        int flags=config.optInt("GrantFlags")&(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        if(flags!=0){
            try{resolver.takePersistableUriPermission(tree,flags);}
            catch(SecurityException e){android.util.Log.w("kitewifi","Folder permission is temporary",e);}
        }
        if(!old.isEmpty()&&!old.equals(tree.toString())){
            for(UriPermission grant:resolver.getPersistedUriPermissions()){
                if(!old.equals(grant.getUri().toString()))continue;
                int previous=(grant.isReadPermission()?Intent.FLAG_GRANT_READ_URI_PERMISSION:0)
                    |(grant.isWritePermission()?Intent.FLAG_GRANT_WRITE_URI_PERMISSION:0);
                try{resolver.releasePersistableUriPermission(grant.getUri(),previous);}
                catch(SecurityException e){android.util.Log.w("kitewifi","Previous grant already revoked",e);}
            }
        }
        prefs.edit().putString("Uri",tree.toString()).putString("Address",config.optString("Address"))
            .putBoolean("Generated",config.optBoolean("Generated")).putBoolean("Upload",config.optBoolean("Upload"))
            .putBoolean("IncludePassword",config.optBoolean("IncludePassword"))
            .putBoolean("ManualPassword",!config.optBoolean("Generated")&&!config.optString("Password").isEmpty())
            .putInt("DurationSeconds",config.optInt("DurationSeconds")).putBoolean("Custom",config.optBoolean("Custom")).apply();
    }
    @Override public void onDestroy(){
        handler.removeCallbacks(checkExpiry);
        if(resolver!=null)try{run(new JSONObject().put("Action","stop"));}
        catch(JSONException|IllegalStateException ex){android.util.Log.e("kitewifi","Stop sharing",ex);}
        resolver=null;
        super.onDestroy();
    }
    private static Uri doc(Uri tree,String id){
        return DocumentsContract.buildDocumentUriUsingTree(tree,id);
    }
    private static Cursor children(ContentResolver cr,Uri tree,String id)throws IOException{
        Cursor c=cr.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree,id),
            new String[]{Document.COLUMN_DOCUMENT_ID,Document.COLUMN_DISPLAY_NAME,Document.COLUMN_MIME_TYPE,Document.COLUMN_SIZE,Document.COLUMN_LAST_MODIFIED},null,null,null);
        if(c==null)throw new IOException("Directory unavailable");
        return c;
    }
    private static synchronized Uri create(ContentResolver cr,Uri tree,String name)throws IOException{
        String root=DocumentsContract.getTreeDocumentId(tree);
        Uri inbox=null;
        try(Cursor c=children(cr,tree,root)){
            while(c.moveToNext())if(INBOX.equalsIgnoreCase(c.getString(1))){
                if(!Document.MIME_TYPE_DIR.equals(c.getString(2)))throw new IOException("Inbox conflict");
                inbox=doc(tree,c.getString(0));break;
            }
        }
        if(inbox==null)inbox=DocumentsContract.createDocument(cr,doc(tree,root),Document.MIME_TYPE_DIR,INBOX);
        if(inbox==null)throw new IOException("Cannot create inbox");
        try(Cursor c=children(cr,tree,DocumentsContract.getDocumentId(inbox))){
            while(c.moveToNext())if(name.equalsIgnoreCase(c.getString(1)))throw new IOException("Duplicate");
        }
        Uri result=DocumentsContract.createDocument(cr,inbox,"application/octet-stream",name);
        if(result==null)throw new IOException("Cannot create file");
        return result;
    }
    // Only native storage callbacks can supply document IDs. Visitor IDs are random lookup keys.
    static byte[] storage(byte[] input){
        return storage(resolver,input);
    }
    static byte[] storage(ContentResolver cr,byte[] input){
        if(cr==null)return null;
        try{
            JSONArray args=new JSONArray(new String(input,StandardCharsets.UTF_8));
            String op=args.getString(0),id=args.getString(2);
            Uri tree=Uri.parse(args.getString(1));
            JSONObject res=new JSONObject().put("OK",true);
            if(op.equals("list")){
                JSONArray rows=new JSONArray();
                try(Cursor c=children(cr,tree,id.isEmpty()?DocumentsContract.getTreeDocumentId(tree):id)){
                    while(c.moveToNext()){
                        String name=c.getString(1);
                        if(name==null||name.startsWith(".")||name.equalsIgnoreCase(INBOX))continue;
                        if(rows.length()>=10000)throw new IOException("Directory too large");
                        rows.put(new JSONObject().put("Name",name).put("ID",c.getString(0))
                            .put("Modified",c.getLong(4)).put("Dir",Document.MIME_TYPE_DIR.equals(c.getString(2))).put("Size",c.isNull(3)?-1:c.getLong(3)));
                    }
                }
                res.put("Files",rows);
            }else if(op.equals("open")||op.equals("create")){
                boolean write=op.equals("create");
                Uri uri=write?create(cr,tree,id):doc(tree,id);
                try(ParcelFileDescriptor fd=cr.openFileDescriptor(uri,write?"w":"r")){
                    if(fd==null)throw new IOException("File unavailable");
                    res.put("Uri",uri.toString()).put("FD",fd.detachFd());
                }catch(IOException|RuntimeException ex){
                    if(write)DocumentsContract.deleteDocument(cr,uri);
                    throw ex;
                }
            }else if(op.equals("remove")){
                if(!DocumentsContract.deleteDocument(cr,Uri.parse(id)))return null;
            }else return null;
            return res.toString().getBytes(StandardCharsets.UTF_8);
        }catch(IOException|JSONException|RuntimeException ex){
            android.util.Log.w("kitewifi","Document operation failed",ex);return null;
        }
    }
}
