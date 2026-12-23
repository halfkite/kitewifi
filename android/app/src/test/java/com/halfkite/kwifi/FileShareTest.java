package com.halfkite.kwifi;

import android.app.Application;
import android.content.*;
import android.database.*;
import android.net.Uri;
import android.provider.DocumentsContract.Document;
import java.nio.charset.StandardCharsets;
import org.json.*;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.*;
import org.robolectric.annotation.Config;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(sdk=34,application=Application.class,manifest=Config.NONE)
public class FileShareTest {
    public static class Provider extends ContentProvider {
        public boolean onCreate(){return true;}
        public Cursor query(Uri uri,String[] cols,String selection,String[] args,String order){
            MatrixCursor c=new MatrixCursor(cols);
            if(uri.getPath().contains("/document/inbox/")){
                c.addRow(new Object[]{"a","已有.txt","text/plain",20,0});
            }else{
                c.addRow(new Object[]{"demo","照片.jpg","image/jpeg",23,1234L});
                c.addRow(new Object[]{"dir","目录",Document.MIME_TYPE_DIR,null,0});
                c.addRow(new Object[]{"hidden",".hidden","text/plain",12,0});
                c.addRow(new Object[]{"inbox","kitewifi 收件箱",Document.MIME_TYPE_DIR,null,0});
            }
            return c;
        }
        public Uri insert(Uri u,ContentValues v){throw new AssertionError();}
        public int delete(Uri u,String a,String[] b){throw new AssertionError();}
        public int update(Uri u,ContentValues v,String a,String[] b){throw new AssertionError();}
        public String getType(Uri u){return null;}
    }
    private byte[] call(String op,String id){
        JSONArray args=new JSONArray().put(op).put("content://test.docs/tree/root").put(id);
        return FileShareService.storage(RuntimeEnvironment.getApplication().getContentResolver(),
            args.toString().getBytes(StandardCharsets.UTF_8));
    }
    @Test public void treeHidesInboxAndRejectsDuplicates() throws Exception {
        Robolectric.setupContentProvider(Provider.class,"test.docs");
        JSONObject result=new JSONObject(new String(call("list",""),StandardCharsets.UTF_8));
        JSONArray rows=result.getJSONArray("Files");
        assertEquals(2,rows.length());
        assertEquals("照片.jpg",rows.getJSONObject(0).getString("Name"));
        assertTrue(rows.getJSONObject(1).getBoolean("Dir"));
        assertNull(call("create","已有.txt"));
        assertNull(call("delete","demo"));
    }
}
