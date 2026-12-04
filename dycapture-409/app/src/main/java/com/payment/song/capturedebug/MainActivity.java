package com.payment.song.capturedebug;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.widget.TextView;

/**
 * 模块说明界面：展示激活状态与引流文案。
 *
 * <p>激活状态取自 {@link ModuleStatus#isModuleActive()}——模块被 LSPosed 激活后，自身进程的
 * self-hook 会把它替换为返回 {@code true}；未激活则保持 {@code false}。
 */
public class MainActivity extends Activity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        // logcat 同步展示引流文案与免责声明
        CaptureLog.i(ModuleStatus.PROMO);
        CaptureLog.i(getString(R.string.disclaimer));

        boolean active = ModuleStatus.isModuleActive();
        CaptureLog.i("module active = " + active);

        TextView status = findViewById(R.id.status);
        if (active) {
            status.setText(R.string.status_active);
            status.setTextColor(Color.parseColor("#2E7D32"));
        } else {
            status.setText(R.string.status_inactive);
            status.setTextColor(Color.parseColor("#C62828"));
        }

        ((TextView) findViewById(R.id.promo)).setText(ModuleStatus.PROMO);
    }
}
