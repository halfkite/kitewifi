package com.halfkite.kwifi;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.app.Application;
import android.content.Intent;
import android.content.pm.*;
import android.os.Looper;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.TextView;
import com.halfkite.kwifi.ui.ThemePalette;
import org.json.JSONObject;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.Shadows;
import org.robolectric.annotation.Config;
import org.robolectric.shadows.ShadowAlertDialog;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(sdk=34, application=Application.class, manifest=Config.NONE)
public class AppsPageTest {
    @Test public void limitsAndBlockSurviveToggleWithoutStartingVpn() throws Exception {
        Activity a=Robolectric.buildActivity(Activity.class).setup().get();
        PackageManager pm=a.getPackageManager();
        PackageInfo pkg=new PackageInfo();
        pkg.packageName="com.example.download";
        pkg.applicationInfo=new ApplicationInfo();
        pkg.applicationInfo.packageName=pkg.packageName;
        pkg.applicationInfo.uid=19033;
        pkg.applicationInfo.enabled=true;
        pkg.applicationInfo.nonLocalizedLabel="下载";
        pkg.requestedPermissions=new String[]{Manifest.permission.INTERNET};
        pkg.requestedPermissionsFlags=new int[]{PackageInfo.REQUESTED_PERMISSION_GRANTED};
        Shadows.shadowOf(pm).installPackage(pkg);
        ResolveInfo match=new ResolveInfo();
        match.activityInfo=new ActivityInfo();
        match.activityInfo.packageName=pkg.packageName;
        match.activityInfo.name="Download";
        match.activityInfo.applicationInfo=pkg.applicationInfo;
        Shadows.shadowOf(pm).addResolveInfoForIntent(
            new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER),match);
        assertTrue(AppVpn.eligible(a,pkg.applicationInfo));
        AppsPage page=new AppsPage(a,ThemePalette.resolve(a,"light"),Runnable::run);
        a.setContentView(page);
        page.show();
        Shadows.shadowOf(Looper.getMainLooper()).idle();
        ListView list=(ListView)page.getChildAt(3);
        assertEquals(1,list.getCount());
        ViewGroup row=(ViewGroup)list.getAdapter().getView(0,null,list);
        row.getChildAt(3).performClick();
        assertTrue(a.getSharedPreferences("application_profiles",0).getBoolean("star:"+pkg.packageName,false));
        assertFalse(AppVpn.rules(a).contains("pkg:"+pkg.packageName));
        row.performClick();
        AlertDialog dlg=ShadowAlertDialog.getLatestAlertDialog();
        EditText down=firstInput(dlg.getWindow().getDecorView());
        assertNotNull(down);
        ViewGroup form=(ViewGroup)down.getParent();
        ((EditText)form.getChildAt(form.getChildCount()-1)).setText("常用工具");
        dlg.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        assertFalse(AppVpn.rules(a).contains("pkg:"+pkg.packageName));
        ViewGroup tabs=(ViewGroup)((ViewGroup)page.getChildAt(2)).getChildAt(0);
        ViewGroup tools=(ViewGroup)page.getChildAt(1);
        tabs.getChildAt(1).performClick();
        EditText search=(EditText)tools.getChildAt(0);
        search.setText("不匹配");
        assertEquals(0,list.getCount());
        search.setText("常用工具");
        assertEquals(1,list.getCount());
        search.setText("");
        row.performClick();
        dlg=ShadowAlertDialog.getLatestAlertDialog();
        down=firstInput(dlg.getWindow().getDecorView());
        down.setText("1.25");
        dlg.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        for (boolean blocked:new boolean[]{true,false}) {
            row=(ViewGroup)list.getAdapter().getView(0,row,list);
            ((TextView)row.getChildAt(2)).performClick();
            JSONObject saved=new JSONObject(AppVpn.rules(a).getString("pkg:"+pkg.packageName,""));
            assertEquals(blocked,saved.getBoolean("block"));
            assertEquals(1.25,saved.getDouble("down"),0);
            assertEquals(3,saved.getInt("priority"));
            assertFalse(AppVpn.running());
        }
        row=(ViewGroup)list.getAdapter().getView(0,row,list);
        row.getChildAt(2).performClick();
        tabs.getChildAt(2).performClick();
        assertEquals(1,list.getCount());
        assertEquals(View.VISIBLE,tools.getChildAt(1).getVisibility());
        tools.getChildAt(1).performClick();
        ShadowAlertDialog.getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        // AlertDialog dispatches Builder listeners through the main looper.
        Shadows.shadowOf(Looper.getMainLooper()).idle();
        assertEquals(0,list.getCount());
        JSONObject saved=new JSONObject(AppVpn.rules(a).getString("pkg:"+pkg.packageName,""));
        assertFalse(saved.getBoolean("block"));
        assertEquals(1.25,saved.getDouble("down"),0);
        tabs.getChildAt(1).performClick();
        list.getAdapter().getView(0,row,list).performClick();
        ShadowAlertDialog.getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        Shadows.shadowOf(Looper.getMainLooper()).idle();
        assertFalse(AppVpn.rules(a).contains("pkg:"+pkg.packageName));
        search.setText("常用工具");
        assertEquals(1,list.getCount());
        page.hide();
    }
    private EditText firstInput(View v){
        if(v instanceof EditText) return (EditText)v;
        if(v instanceof ViewGroup g) for (int i=0;i<g.getChildCount();i++){
            EditText found=firstInput(g.getChildAt(i));
            if(found!=null) return found;
        }
        return null;
    }
}
