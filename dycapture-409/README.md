# debug/ssl-capture — 抖音抓包试验模块

独立 Xposed/LSPosed 试验工程，专做**抖音 HTTPS 抓包**。包名 `com.payment.song.capturedebug`，与 `debug/order-debug/` 等其它 debug 子项目平级、互不干扰，**不回迁主工程**。

## 路线（2026-06-25 实机定稿）

抖音自研 cronet，证书校验在 native boringssl 层（hook Java SSL / 系统 BoringSSL 无效）。
**主路径：ShadowHook inline hook `libttboringssl` 两个导出 setter**（实证均为无 `paciasp` 的小叶函数 → inline 安全）：
`SSL_set_custom_verify @0x49db8`（ssl+8=config，cb→config+0x30）、`SSL_CTX_set_custom_verify @0x49dac`（cb→ctx+0xc8），
cb 都在第 3 参 x2。detour 把 cb 换成自管的 `MyVerifyCb`：它调**这个 ssl 自己的**原 cb 拿真实结果、
开关开时强制返回 `ssl_verify_ok(0)` 放行，外部代理（装 CA）即可解密全量 HTTPS 明文。

**三个坑（均实机踩过，详见 cpp 顶部注释）**：
1. **别 hook libsscronet CertVerifyProc(`base+0x23BAD8`)**：它 `paciasp` 开头、是 C++ 虚函数 wrapper，
   ShadowHook inline 在 PAC+TBI 的 A15 机破坏 PAC 指针上下文 → 下游 `autia` 失败 SIGSEGV（纯观测也崩）。
2. **必须 per-SSL/CTX 配对调原 cb**：cronet 与 odl(PCDN) 用各自不同的 custom_verify cb，全局单一 cb 会
   喂错 SSL 对象 → `SSL_do_handshake` SIGSEGV。故 `g_ssl_cb[ssl]` / `g_ctx_cb[ctx]` 各记各的。
3. **必须调原 cb**：cronet 走 CTX 级（SSL 级全 MISS），MyVerifyCb 经 `ssl->ctx@+0x68`
   （实证 `SSL_get_SSL_CTX: ldr x0,[x0,#0x68]`，不依赖 dlsym）反查真 cb；只 return 0 不调原 → boringssl 主动 brk SIGTRAP。

self-hook：`native_init` 返回 `nullptr`（不注册 LSPosed 库加载回调，避免 patch linker 触发 cronet 崩溃），
后台线程轮询开关文件，开启后 ShadowHook `hook_sym_name` 重试至成功。

## 结构

```
app/src/main/
├── assets/xposed_init       → com.payment.song.capturedebug.CaptureHookMain
├── assets/native_init       → libdycapture.so（LSPosed native hook 入口）
├── cpp/
│   ├── dy_capture_ssl.cpp   解钉核心（hook libttboringssl custom_verify setter + per-SSL/CTX 配对，默认开）
│   ├── CMakeLists.txt       产出 libdycapture.so
│   └── xposed_native_api.h  LSPosed Native Hook API（自带）
└── java/com/payment/song/capturedebug/
    ├── CaptureHookMain       Xposed 入口（极简）：仅打日志确认加载，无业务逻辑
    └── CaptureLog            logcat tag = dy-capture
```

解钉全在 native 侧（`native_init` 默认即装 hook），无悬浮窗、无开关文件；开关靠 LSPosed 勾选/取消作用域。

## 构建

```bash
cd debug/ssl-capture && ./gradlew assembleRelease
# 产物：app/build/outputs/apk/release/app-release.apk
```

依赖：NDK r28（`app/build.gradle.kts` 的 `ndkVersion`，换机改）、ShadowHook 2.0.0（prefab，自动拉取）。

## 使用

1. 安装 APK，在 LSPosed 勾选模块、作用域选抖音，重启抖音 —— **即默认解钉**（无需任何开关）。
2. 设备配置外部代理（Charles / mitmproxy）并安装其 CA，即可抓全量 HTTPS 明文。
3. 不想抓时在 LSPosed 取消勾选抖音作用域即可关闭。

日志：`adb logcat -s dy-capture dy-capture-ssl`

## 注意

- **默认开**：勾选作用域后一装即恒解钉。不开代理时 `MyVerifyCb` 放行真实证书、无副作用；只有
  开了中间人代理 + 装 CA 才会被解密。
- 仅 debug 试验，不写磁盘缓存、不回迁 `com.payment.song` 主工程。
