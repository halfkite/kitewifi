package com.halfkite.kwifi;

import android.app.Activity;
import android.app.Dialog;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.net.Uri;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import com.halfkite.kwifi.core.Models.HotspotConfig;
import com.halfkite.kwifi.core.Models.StatusSnapshot;
import com.halfkite.kwifi.core.WifiQr;
import com.halfkite.kwifi.ui.ThemePalette;
import com.halfkite.kwifi.ui.UiFactory;
import io.nayuki.qrcodegen.QrCode;
import java.io.IOException;
import java.io.OutputStream;
import java.util.Objects;
import java.util.concurrent.Executor;

final class HotspotShare {
    static final int SAVE_PNG = 4131;
    private final Activity host;
    private final Dialog dialog;
    private final TextView name, hint, save, zoom;
    private final ImageView image;
    private Bitmap displayed, pending;
    private String lastPayload;
    private boolean enlarged;

    HotspotShare(Activity host, ThemePalette theme) {
        this.host = host;
        dialog = new Dialog(host);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        ScrollView scroll = new ScrollView(host);
        LinearLayout card = UiFactory.card(host, theme);
        card.setGravity(Gravity.CENTER_HORIZONTAL);
        scroll.addView(card);
        card.addView(UiFactory.muted(host, "kitewifi   /   扫码连接", theme, 13));
        name = UiFactory.title(host, "", theme, 20);
        name.setGravity(Gravity.CENTER);
        name.setPadding(0, dp(6), 0, dp(8));
        card.addView(name);
        image = new ImageView(host);
        image.setContentDescription("热点连接二维码");
        image.setScaleType(ImageView.ScaleType.FIT_CENTER);
        card.addView(image, dp(224), dp(224));
        hint = UiFactory.muted(host, "", theme, 13);
        hint.setGravity(Gravity.CENTER);
        hint.setPadding(0, dp(8), 0, dp(14));
        card.addView(hint);
        LinearLayout row = new LinearLayout(host);
        zoom = UiFactory.button(host, "放大", theme.panel, theme.stroke, theme.text, theme);
        save = UiFactory.button(host, "保存图片", theme.primary, 0, theme.primaryInk, theme);
        TextView close = UiFactory.button(host, "关闭", theme.panel, theme.stroke, theme.text, theme);
        for (TextView button : new TextView[]{zoom, save, close}) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT,
                    button == save ? 1.5f : 1f);
            lp.setMargins(dp(2), 0, dp(2), 0);
            row.addView(button, lp);
        }
        card.addView(row);
        dialog.setContentView(scroll);
        close.setOnClickListener(v -> dialog.dismiss());
        zoom.setOnClickListener(v -> resize(!enlarged));
        image.setOnClickListener(v -> resize(!enlarged));
        save.setOnClickListener(v -> requestSave());
        dialog.setOnDismissListener(d -> {
            image.setImageDrawable(null);
            name.setText("");
            lastPayload = null;
            displayed = null;
        });
    }

    private int dp(int n) {
        return Math.round(host.getResources().getDisplayMetrics().density * n);
    }

    private void resize(boolean large) {
        enlarged = large;
        int available = host.getResources().getDisplayMetrics().widthPixels - dp(24);
        int width = Math.min(available, dp(large ? 560 : 360));
        int size = Math.min(width - dp(40), dp(large ? 480 : 216));
        image.setLayoutParams(new LinearLayout.LayoutParams(size, size));
        zoom.setText(large ? "缩小" : "放大");
        dialog.getWindow().setLayout(width, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    void show(StatusSnapshot state, HotspotConfig cfg) {
        dialog.show();
        resize(false);
        refresh(state, cfg);
    }

    void hide() {
        if (dialog.isShowing()) dialog.dismiss();
    }

    void refresh(StatusSnapshot state, HotspotConfig cfg) {
        if (!dialog.isShowing()) return;
        name.setText(cfg.ssid);
        try {
            if (state.active && !state.ssid.isEmpty() && !state.ssid.equals(cfg.ssid))
                throw new IllegalArgumentException("系统热点名称与保存的配置不同，请先核对热点设置。");
            String payload = WifiQr.payload(cfg.ssid, cfg.password);
            if (!Objects.equals(lastPayload, payload)) {
                displayed = draw(WifiQr.encode(cfg.ssid, cfg.password));
                image.setImageBitmap(displayed);
                lastPayload = payload;
            }
            hint.setText((state.active ? "用另一台设备的相机扫码连接。" : "热点已关闭，开启后即可扫码连接。")
                    + (cfg.password.isEmpty() ? "\n按开放网络生成，请确认系统热点无密码。" :
                    "\n使用已保存的密码，请确认与系统设置一致。\n二维码包含密码，仅向可信的人展示。"));
        } catch (IllegalArgumentException e) {
            hint.setText(e.getMessage());
            displayed = null;
            lastPayload = null;
            image.setImageDrawable(null);
        }
        image.setVisibility(displayed == null ? View.GONE : View.VISIBLE);
        save.setEnabled(displayed != null && pending == null);
        zoom.setEnabled(displayed != null);
    }

    // Integer modules, four-module white border even in dark mode.
    private static Bitmap draw(QrCode qr) {
        int scale = 1024 / (qr.size + 8);
        int size = (qr.size + 8) * scale;
        Bitmap out = Bitmap.createBitmap(size, size, Bitmap.Config.RGB_565);
        out.eraseColor(Color.WHITE);
        android.graphics.Canvas canvas = new android.graphics.Canvas(out);
        android.graphics.Paint ink = new android.graphics.Paint();
        ink.setColor(Color.BLACK);
        for (int y = 0; y < qr.size; y++) {
            for (int x = 0; x < qr.size; x++) {
                if (qr.getModule(x, y)) canvas.drawRect((x+4)*scale, (y+4)*scale, (x+5)*scale, (y+5)*scale, ink);
            }
        }
        return out;
    }

    private void requestSave() {
        if (displayed == null || pending != null) return;
        Intent create = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("image/png").putExtra(Intent.EXTRA_TITLE, "kitewifi.png");
        pending = displayed;
        try {
            host.startActivityForResult(create, SAVE_PNG);
        } catch (android.content.ActivityNotFoundException e) {
            pending = null;
            Toast.makeText(host, "未找到系统文件选择器", Toast.LENGTH_SHORT).show();
        }
    }

    void saveResult(Uri uri, Executor executor) {
        Bitmap bitmap = pending;
        pending = null;
        if (uri == null) return;
        if (bitmap == null) {
            Toast.makeText(host, "分享已中断，请重新保存", Toast.LENGTH_SHORT).show();
            return;
        }
        executor.execute(() -> {
            try (OutputStream out = host.getContentResolver().openOutputStream(uri, "wt")) {
                if (out == null || !bitmap.compress(Bitmap.CompressFormat.PNG, 100, out))
                    throw new IOException("PNG export failed");
            } catch (IOException | SecurityException | IllegalArgumentException e) {
                host.runOnUiThread(() -> Toast.makeText(host, "保存失败，请检查文件位置", Toast.LENGTH_SHORT).show());
                return;
            }
            host.runOnUiThread(() -> Toast.makeText(host, "二维码已保存", Toast.LENGTH_SHORT).show());
        });
    }
}
