package com.payment.song.capturedebug;

/**
 * 不依赖 Xposed 框架的纯状态类——可被 {@link MainActivity} 在任意进程安全加载。
 *
 * <p>{@link #isModuleActive()} 默认返回 {@code false}；模块被 LSPosed 激活后，自身进程的 self-hook
 * （见 {@link CaptureHookMain}）会把它替换为返回 {@code true}。把它和实现 Xposed 接口的
 * {@code CaptureHookMain} 分开，是为了让 Activity 不通过 Xposed-only 的类去取状态，避免
 * 未注入进程里 {@code NoClassDefFoundError}。
 */
public final class ModuleStatus {

    /** 引流文案：logcat 与 {@link MainActivity} 界面统一展示。 */
    public static final String PROMO = "插件使用说明和技术分享，关注微信公众号：R逆向";

    private ModuleStatus() {}

    /** 默认 false；被 LSPosed 激活后由 self-hook 替换为返回 true。 */
    public static boolean isModuleActive() {
        return false;
    }
}
