package com.halfkite.kwifi;

import android.app.Application;
import android.content.Context;
import android.net.Uri;
import java.io.IOException;
import java.security.MessageDigest;
import org.json.*;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(sdk=34, application=Application.class, manifest=Config.NONE)
public class UpdaterTest {
    @Test public void numericVersionsAndFinalReleaseOrder() {
        assertTrue(Updater.newer("1.10.0","1.9.9"));
        assertFalse(Updater.newer("1.4.0","1.6.0"));
        assertFalse(Updater.newer("1.6.0","1.6.0"));
        assertTrue(Updater.newer("1.6.0","1.6.0-r2"));
        assertThrows(IllegalArgumentException.class,()->Updater.version("1.0/../evil"));
    }
    @Test public void officialAssetAndIntegrity() throws Exception {
        String hash=Updater.hex(MessageDigest.getInstance("SHA-256").digest(new byte[]{1,2,3}));
        String name="kitewifi-1.10.0.apk";
        JSONObject asset=new JSONObject().put("name",name).put("size",3).put("digest","sha256:"+hash)
            .put("state","uploaded").put("browser_download_url",Updater.BASE+"v1.10.0/"+name);
        JSONObject release=new JSONObject().put("tag_name","v1.10.0").put("prerelease",false)
            .put("draft",false).put("assets",new JSONArray().put(asset));
        Updater.Release r=new Updater.Release(release.toString());
        Updater u=Updater.get(RuntimeEnvironment.getApplication());
        u.release=r;
        assertFalse(u.shouldDownload());
        u.prefs.edit().putBoolean("autoDownload",true).apply();
        assertTrue(u.shouldDownload());
        u.cached=true;
        assertFalse(u.shouldDownload());
        u.cached=false;
        u.prefs.edit().putString("ignored",r.version).apply();
        assertFalse(u.shouldDownload());
        u.prefs.edit().clear().apply();
        u.release=null;
        Updater.verify(3,hash,r);
        assertThrows(IOException.class,()->Updater.verify(2,hash,r));
        assertThrows(IOException.class,()->Updater.verify(3,"wrong",r));
        release.put("prerelease",true);
        assertThrows(JSONException.class,()->new Updater.Release(release.toString()));
        release.put("prerelease",false);
        asset.put("browser_download_url","https://example.org/bad.apk");
        assertThrows(JSONException.class,()->new Updater.Release(release.toString()));
    }
    @Test public void mirrorsAndReadOnlyProvider() {
        assertEquals(3,Updater.sources(0,"").length);
        assertEquals("https://example.org/proxy/",Updater.sources(4,"https://example.org/proxy")[0]);
        for(String url:new String[]{"http://example.org","https://user:pw@example.org","https://example.org/?x"})
            assertThrows(IllegalArgumentException.class,()->Updater.sources(4,url));
        Context c=RuntimeEnvironment.getApplication();
        UpdateProvider provider=new UpdateProvider();
        provider.attachInfo(c,null);
        Uri apk=UpdateProvider.uri(c);
        assertNull(provider.getType(Uri.withAppendedPath(apk,"else")));
        assertThrows(IOException.class,()->provider.openFile(apk,"rw"));
    }
}
