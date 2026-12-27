package com.cnnx686.projectsts;

import android.system.ErrnoException;
import android.system.Os;
import android.view.MotionEvent;

import org.cocos2dx.lib.Cocos2dxActivity;
import org.cocos2dx.lib.Cocos2dxGLSurfaceView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

public final class GameActivity extends Cocos2dxActivity {
    private static final long HOLD_MS = 380;

    @Override
    public Cocos2dxGLSurfaceView onCreateView() {
        Cocos2dxGLSurfaceView surface = super.onCreateView();
        // 低帧率时，按下和松开可能在同一绘制帧派发。用系统时间兜底，
        // 将游戏画布上的单指长按作为取消收尾，避免误出牌或误入节点。
        surface.setOnTouchListener((view, event) -> {
            if (event.getActionMasked() != MotionEvent.ACTION_UP
                    || event.getEventTime() - event.getDownTime() < HOLD_MS) {
                return false;
            }
            MotionEvent cancel = MotionEvent.obtain(event);
            try {
                cancel.setAction(MotionEvent.ACTION_CANCEL);
                return surface.onTouchEvent(cancel);
            } finally {
                cancel.recycle();
            }
        });
        return surface;
    }

    // 先完整准备八份配置，再让原生加载器读取，避免升级后仍使用旧数据。
    @Override
    protected void onLoadNativeLibraries() {
        File dir = getDir("catalog", MODE_PRIVATE);
        try {
            for (String key : new String[]{"cards", "characters", "enemies", "relics"}) {
                copyCatalog(dir, key + ".json");
                copyCatalog(dir, key + ".schema.json");
            }
            Os.setenv("PROJECTSTS_CONTENT_DIR", dir.getAbsolutePath(), true);
        } catch (IOException | ErrnoException failure) {
            throw new IllegalStateException("无法准备游戏配置，请检查安装包和可用空间", failure);
        }
        super.onLoadNativeLibraries();
    }

    private void copyCatalog(File dir, String name) throws IOException, ErrnoException {
        File temp = new File(dir, name + ".tmp");
        try (InputStream in = getAssets().open(name);
             FileOutputStream out = new FileOutputStream(temp)) {
            byte[] buffer = new byte[8192];
            int length;
            while ((length = in.read(buffer)) != -1) {
                out.write(buffer, 0, length);
            }
        }
        Os.rename(temp.getAbsolutePath(), new File(dir, name).getAbsolutePath());
    }
}
