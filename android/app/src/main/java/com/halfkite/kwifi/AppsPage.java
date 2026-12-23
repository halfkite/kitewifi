package com.halfkite.kwifi;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.net.VpnService;
import android.os.Build;
import android.os.SystemClock;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import com.halfkite.kwifi.ui.ThemePalette;
import com.halfkite.kwifi.ui.UiFactory;
import java.util.*;
import java.util.concurrent.Executor;
import org.json.*;

final class AppsPage extends LinearLayout {
    static final int REQUEST_VPN = 4112;
    private final Activity a;
    private final ThemePalette p;
    private final SharedPreferences prefs, profiles;
    private final Executor executor;
    private final List<Item> all = new ArrayList<>(), shown = new ArrayList<>();
    private final Rows adapter = new Rows();
    private final TextView status, toggle, pool, restore, sort;
    private final EditText search;
    private boolean visible, bySpeed;
    private int mode;
    private JSONObject last;
    private long previous;
    private static final String[] modes = {"全部", "收藏", "已禁用", "已设规则", "正在传输"};
    private final TextView[] tabs = new TextView[modes.length];

    private static final class Item {
        ApplicationInfo app;
        String name, key;
        String note;
        boolean favorite;
        boolean blocked() {return rule!=null && rule.optBoolean("block");}
        JSONObject rule;
        long tx, rx, up, down;
    }
    private int dp(int v) { return ThemePalette.dp(a, v); }
    private TextView button(String name) {
        return UiFactory.button(a, name, p.card, p.stroke, p.text, p);
    }
    private LinearLayout line() {
        LinearLayout l = new LinearLayout(a);
        l.setGravity(Gravity.CENTER_VERTICAL);
        l.setPadding(0, dp(4), 0, dp(4));
        return l;
    }
    private LayoutParams fill() {return new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1);}
    private void message(String s) {Toast.makeText(a, s, Toast.LENGTH_LONG).show();}

    AppsPage(Activity activity, ThemePalette palette, Executor worker) {
        super(activity);
        a = activity; p = palette; executor = worker;
        prefs = AppVpn.rules(a);
        profiles = a.getSharedPreferences("application_profiles", Activity.MODE_PRIVATE);
        setOrientation(VERTICAL);
        setPadding(dp(12), dp(10), dp(12), 0);
        LinearLayout head = UiFactory.card(a, p);
        LinearLayout bar = line();
        bar.addView(UiFactory.title(a, "本机应用", p, 16), fill());
        toggle = button("启用管理");
        toggle.setOnClickListener(v -> toggleVpn());
        bar.addView(toggle);
        head.addView(bar);
        status = UiFactory.muted(a, "", p, 12);
        head.addView(status);
        pool = button("共享带宽");
        pool.setOnClickListener(v -> edit(null));
        head.addView(pool);
        head.addView(UiFactory.muted(a, "仅接管已设规则的应用。启用会占用 VPN 通道，修改规则会重连。", p, 11));
        addView(head);
        LinearLayout tools = line();
        search = new EditText(a);
        search.setSingleLine(); search.setHint("搜索应用或备注"); search.setTextSize(13);
        search.setTextColor(p.text); search.setHintTextColor(p.muted);
        search.addTextChangedListener(new TextWatcher() {
            public void onTextChanged(CharSequence text, int start, int before, int count) { filterRows(); }
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            public void afterTextChanged(Editable text) {}
        });
        tools.addView(search,fill());
        restore=button("全部恢复");
        restore.setVisibility(GONE);
        restore.setTextColor(p.okInk);
        restore.setOnClickListener(v->restoreAll());
        tools.addView(restore);
        sort = button("名称");
        sort.setOnClickListener(v -> { bySpeed=!bySpeed; sort.setText(bySpeed?"网速":"名称"); filterRows(); });
        tools.addView(sort);
        addView(tools);
        HorizontalScrollView scroller=new HorizontalScrollView(a);
        LinearLayout categories=line();
        for(int index=0;index<tabs.length;index++) {
            final int selected=index;
            TextView tab=button(modes[index]+" 0");
            tab.setTextSize(12);
            tab.setPadding(dp(10),dp(8),dp(10),dp(8));
            tab.setOnClickListener(v->{ mode=selected; filterRows(); });
            tabs[index]=tab;
            categories.addView(tab);
        }
        scroller.addView(categories);
        scroller.setHorizontalScrollBarEnabled(false);
        addView(scroller);
        ListView list = new ListView(a);
        list.setAdapter(adapter);
        list.setDividerHeight(dp(6));
        list.setOnItemClickListener((parent, view, pos, id) -> edit(shown.get(pos)));
        addView(list, new LayoutParams(LayoutParams.MATCH_PARENT,0,1));
        TextView empty = UiFactory.muted(a, "暂无匹配应用 · 仅列出可启动、独立 UID 且有联网权限的应用", p, 13);
        addView(empty);
        list.setEmptyView(empty);
        if (Build.VERSION.SDK_INT<29) {
            status.setText("应用管理需要 Android 10 或更高版本");
            toggle.setEnabled(false); pool.setEnabled(false);
        }
    }

    void show() {
        if (visible || Build.VERSION.SDK_INT < 29) return;
        visible = true;
        executor.execute(() -> {
            PackageManager pm = a.getPackageManager();
            Map<String,Item> found = new HashMap<>();
            Intent query = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
            for (ResolveInfo r : pm.queryIntentActivities(query,0)) {
                ApplicationInfo info = r.activityInfo.applicationInfo;
                if (found.containsKey(info.packageName) || !AppVpn.eligible(a,info)) continue;
                Item item = new Item();
                item.app = info;
                item.key = "pkg:" + info.packageName;
                item.name = info.loadLabel(pm).toString();
                found.put(info.packageName,item);
            }
            post(() -> {
                if (!visible) return;
                all.clear(); all.addAll(found.values());
                reloadRules();
                last = null;
            });
        });
        post(refresh);
    }
    void hide() {visible=false; removeCallbacks(refresh);}

    private void reloadRules() {
        for (Item item : all) {
            item.note=profiles.getString("note:"+item.app.packageName,"");
            item.favorite=profiles.getBoolean("star:"+item.app.packageName,false);
            item.rule = null;
            if (!prefs.contains(item.key)) continue;
            try {
                JSONObject r = new JSONObject(prefs.getString(item.key,""));
                if (r.getInt("uid") == item.app.uid) item.rule = r;
                else prefs.edit().remove(item.key).apply();
            } catch (JSONException e) {message("规则损坏，请重新设置 " + item.name);}
        }
        pool.setText("共享带宽   ↓ " + limit(prefs.getFloat("down",0)) + "   ↑ " + limit(prefs.getFloat("up",0)));
        filterRows();
    }

    private void toggleVpn() {
        if (AppVpn.running()) {
            a.stopService(new Intent(a,AppVpn.class));
            return;
        }
        if (all.stream().noneMatch(i -> i.rule!=null)) {message("请先点选应用并保存规则");return;}
        Intent request = VpnService.prepare(a);
        if (request == null) AppVpn.apply(a);
        else a.startActivityForResult(request, REQUEST_VPN);
    }

    private final Runnable refresh = new Runnable() {
        @Override public void run() {
            if (!visible) return;
            toggle.setText(AppVpn.running()?"停止管理":"启用管理");
            JSONObject sample = AppVpn.sample;
            status.setText(AppVpn.state + (sample==null?"":" · 未识别拒绝 "+sample.optLong("unknown")
                +" · 连接失败 "+sample.optLong("failed")));
            if (sample != last) {
                long now = SystemClock.elapsedRealtime(), elapsed = Math.max(1,now-previous);
                JSONObject rows = sample==null?null:sample.optJSONObject("rows");
                for (Item i:all) {
                    JSONArray data = rows==null?null:rows.optJSONArray(String.valueOf(i.app.uid));
                    long up=data==null?0:data.optLong(0),down=data==null?0:data.optLong(1);
                    i.tx=last==null?0:Math.max(0,up-i.up)*1000/elapsed;
                    i.rx=last==null?0:Math.max(0,down-i.down)*1000/elapsed;
                    i.up=up; i.down=down;
                }
                previous=now; last=sample; filterRows();
            }
            postDelayed(this,1000);
        }
    };
    private void restoreAll() {
        int count=(int)all.stream().filter(Item::blocked).count();
        if(count==0) return;
        new AlertDialog.Builder(a).setTitle("全部恢复联网")
            .setMessage("恢复 "+count+" 个已禁用应用的联网权限？将保留限速和优先级。")
            .setNegativeButton("取消",null).setPositiveButton("恢复联网",(dialog,which)->{
                SharedPreferences.Editor batch=prefs.edit();
                try {
                    for(Item i:all) if(i.blocked()) {
                        JSONObject rule=new JSONObject(i.rule.toString()).put("block",false);
                        batch.putString(i.key,rule.toString());
                    }
                } catch(JSONException e){message("规则读取失败，未执行恢复");return;}
                batch.apply();
                changed();
            }).show();
    }
    private void filterRows() {
        String q=search.getText().toString().trim().toLowerCase(Locale.ROOT);
        int[] counts=new int[modes.length];
        shown.clear();
        for (Item i:all) {
            if (!(i.name+" "+i.app.packageName+" "+i.note).toLowerCase(Locale.ROOT).contains(q)) continue;
            boolean[] matches={true,i.favorite,i.blocked(),i.rule!=null,i.rx+i.tx>0};
            for(int j=0;j<matches.length;j++) if(matches[j]) counts[j]++;
            if(matches[mode]) shown.add(i);
        }
        for(int j=0;j<tabs.length;j++){
            tabs[j].setText(modes[j]+" "+counts[j]);
            tabs[j].setTextColor(j==mode?p.primaryInk:p.text2);
            tabs[j].setBackground(p.clickableRoundRect(a,j==mode?p.primary:p.bg,0,9));
        }
        restore.setVisibility(mode==2 && counts[2]>0 && q.isEmpty()?VISIBLE:GONE);
        shown.sort((l,r) -> {
            int c=bySpeed?Long.compare(r.rx+r.tx,l.rx+l.tx):Boolean.compare(r.rule!=null,l.rule!=null);
            return c!=0?c:l.name.compareToIgnoreCase(r.name);
        });
        adapter.notifyDataSetChanged();
    }
    private static String limit(double n) {return n==0?"不限":Float.toString((float)n)+" Mbps";}
    private static String bytes(long n) {
        if(n<1024) return n+" B";
        if(n<1048576) return String.format(Locale.ROOT,"%.1f KB",n/1024.);
        return String.format(Locale.ROOT,"%.1f MB",n/1048576.);
    }
    private final class Rows extends BaseAdapter {
        public int getCount(){return shown.size();}
        public Item getItem(int position){return shown.get(position);}
        public long getItemId(int position){return getItem(position).app.uid;}
        public View getView(int position,View recycled,ViewGroup parent) {
            Item i=getItem(position);
            LinearLayout row = (LinearLayout)recycled;
            if (row==null) {
                row=line();
                row.setBackground(p.roundRect(a,p.card,p.stroke,12));
                row.setPadding(dp(12),dp(10),dp(12),dp(10));
                row.addView(new ImageView(a),new LayoutParams(dp(34),dp(34)));
                LinearLayout desc=new LinearLayout(a);
                desc.setOrientation(VERTICAL); desc.setPadding(dp(10),0,dp(4),0);
                desc.addView(UiFactory.title(a,"",p,14));
                desc.addView(UiFactory.muted(a,"",p,11));
                desc.addView(UiFactory.muted(a,"",p,11));
                row.addView(desc,fill());
                TextView action=button("");
                action.setFocusable(false);
                row.addView(action);
                TextView star=new TextView(a);
                star.setTextSize(23); star.setGravity(Gravity.CENTER);
                row.addView(star,new LayoutParams(dp(42),dp(44)));
            }
            if (!i.key.equals(row.getTag())) {
                ((ImageView)row.getChildAt(0)).setImageDrawable(i.app.loadIcon(a.getPackageManager()));
                row.setTag(i.key);
            }
            LinearLayout desc=(LinearLayout)row.getChildAt(1);
            ((TextView)desc.getChildAt(0)).setText(i.note.isEmpty()?i.name:i.note+" · "+i.name);
            ((TextView)desc.getChildAt(1)).setText(i.rule==null?i.app.packageName:
                "↓ "+limit(i.rule.optDouble("down",0))+"  ↑ "+limit(i.rule.optDouble("up",0))+" · P"+i.rule.optInt("priority"));
            ((TextView)desc.getChildAt(2)).setText(i.rule==null?"轻触设置规则":
                "↓ "+bytes(i.rx)+"/s  ↑ "+bytes(i.tx)+"/s · "+bytes(i.down+i.up));
            TextView action=(TextView)row.getChildAt(2);
            boolean blocked=i.blocked();
            TextView star=(TextView)row.getChildAt(3);
            star.setText(i.favorite?"★":"☆");
            star.setContentDescription(i.favorite?"取消收藏":"添加收藏");
            star.setTextColor(i.favorite?p.warn:p.muted);
            star.setOnClickListener(v->{
                i.favorite=!i.favorite;
                profiles.edit().putBoolean("star:"+i.app.packageName,i.favorite).apply();
                filterRows();
            });
            action.setText(blocked?"恢复":"禁用");
            action.setTextColor(blocked?p.okInk:p.dangerInk);
            action.setOnClickListener(v -> save(i,i.rule==null?0:i.rule.optDouble("down",0),
                i.rule==null?0:i.rule.optDouble("up",0),i.rule==null?3:i.rule.optInt("priority"),!blocked));
            row.setOnClickListener(v -> edit(i));
            return row;
        }
    }
    private EditText speed(LinearLayout box,String label,double value) {
        EditText input=new EditText(a);
        input.setInputType(InputType.TYPE_CLASS_NUMBER|InputType.TYPE_NUMBER_FLAG_DECIMAL);
        input.setText(Float.toString((float)value)); input.setSelectAllOnFocus(true);
        TextView title = new TextView(a);
        title.setText(label+"（Mbps，0 不限）");
        box.addView(title);
        box.addView(input);
        return input;
    }
    private void edit(Item i) {
        LinearLayout box=new LinearLayout(a);box.setOrientation(VERTICAL);
        box.setPadding(dp(20),dp(8),dp(20),0);
        JSONObject r=i==null||i.rule==null?new JSONObject():i.rule;
        EditText down=speed(box,"下载",i==null?prefs.getFloat("down",0):r.optDouble("down",0));
        EditText up=speed(box,"上传",i==null?prefs.getFloat("up",0):r.optDouble("up",0));
        Spinner prio=new Spinner(a);
        prio.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,
            new String[]{"P1 · 最高","P2 · 较高","P3 · 正常","P4 · 较低","P5 · 最低"}));
        prio.setSelection(r.optInt("priority",3)-1);
        EditText memo=new EditText(a);
        if(i!=null) {
            box.addView(prio);
            memo.setHint("应用备注（支持搜索）"); memo.setSingleLine();
            memo.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(120)});
            memo.setText(i.note); box.addView(memo);
        }
        ScrollView scroll=new ScrollView(a);
        scroll.addView(box);
        AlertDialog.Builder builder=new AlertDialog.Builder(a).setTitle(i==null?"应用共享带宽":i.name)
            .setMessage(i==null?"达到共享上限时优先分配给高优先级应用。":i.app.packageName)
            .setView(scroll).setNegativeButton("取消",null).setPositiveButton("保存",null);
        if(i!=null&&i.rule!=null) builder.setNeutralButton("删除规则",(dialog,which)->{
            prefs.edit().remove(i.key).apply();changed();
        });
        AlertDialog dialog=builder.show();
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            try {
                double d=parseSpeed(down),u=parseSpeed(up);
                int priority=prio.getSelectedItemPosition()+1;
                String note=memo.getText().toString().trim();
                boolean memoChanged=i!=null && !note.equals(i.note);
                if(memoChanged) {
                    profiles.edit().putString("note:"+i.app.packageName,note).apply();
                    i.note=note;
                }
                if (i!=null && (memoChanged || i.rule!=null) &&
                    (float)d==(float)r.optDouble("down",0) && (float)u==(float)r.optDouble("up",0) &&
                    priority==r.optInt("priority",3)) filterRows();
                else save(i,d,u,priority,r.optBoolean("block"));
                dialog.dismiss();
            } catch(NumberFormatException e) {message("请输入 0 或 0.001 至 100000 Mbps");}
        });
    }
    private double parseSpeed(EditText input) {
        double n=Double.parseDouble(input.getText().toString().replace(',','.'));
        if (n==0 || n>=0.001 && n<=100000) return n;
        throw new NumberFormatException();
    }
    private void save(Item i,double down,double up,int priority,boolean block) {
        if(i==null) prefs.edit().putFloat("down",(float)down).putFloat("up",(float)up).apply();
        else try {
            JSONObject r=new JSONObject().put("uid",i.app.uid).put("priority",priority)
                .put("block",block).put("down",down).put("up",up);
            prefs.edit().putString(i.key,r.toString()).apply();
        } catch(JSONException e) {message("保存规则失败");return;}
        changed();
    }
    private void changed(){
        reloadRules();
        if(AppVpn.running()) AppVpn.apply(a);
        else message("已保存 · 启用管理后生效");
    }
}
