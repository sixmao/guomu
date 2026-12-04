package com.payment.song.capturedebug;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodReplacement;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * 抓包模块 Xposed 入口。
 *
 * <p>SSL 解钉全部在 native 侧 {@code libdycapture.so}（{@code cpp/dy_capture_ssl.cpp}）完成：
 * LSPosed 经 {@code assets/native_init} 注入抖音进程、调 {@code native_init}，默认即装 hook 恒解钉。
 * 开关靠 LSPosed 勾选/取消作用域控制。
 *
 * <p>另在模块自身进程做激活自检：当 {@code handleLoadPackage} 以模块包名触发时，把
 * {@link ModuleStatus#isModuleActive()} 替换为返回 {@code true}，供 {@link MainActivity} 判断模块
 * 是否已被 LSPosed 激活（未激活时该方法保持返回 {@code false}）。
 */
public class CaptureHookMain implements IXposedHookLoadPackage {

    private static final String AWEME = "com.ss.android.ugc.aweme";
    private static final String SELF = "com.payment.song.capturedebug";
    private static final String STATUS_CLASS = "com.payment.song.capturedebug.ModuleStatus";

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        // 模块自身进程：self-hook 把 ModuleStatus.isModuleActive 改成返回 true，作为「已激活」标志。
        if (SELF.equals(lpparam.packageName)) {
            XposedHelpers.findAndHookMethod(
                    STATUS_CLASS, lpparam.classLoader,
                    "isModuleActive", XC_MethodReplacement.returnConstant(true));
            return;
        }
        if (!AWEME.equals(lpparam.packageName)) return;
        System.loadLibrary("dycapture");
        CaptureLog.i("loaded (native ssl bypass enabled by default)");
        CaptureLog.i(ModuleStatus.PROMO);
    }
}
