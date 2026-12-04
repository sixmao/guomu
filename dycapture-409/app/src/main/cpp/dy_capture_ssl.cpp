// 抖音 native SSL 解钉（debug 专用）—— hook libttboringssl custom_verify setter，恒返回 ok。
//
// ===== 40.9.0 适配记录（相对 38 版的差异）=====
// ① 符号表：40.9.0 libttboringssl.so 导出 SSL_CTX_set_custom_verify(0x49dac)、
//    SSL_set_custom_verify(0x49db8)、SSL_get_verify_result(0x50834)、**SSL_get_SSL_CTX(0x4a638)**。
//    38 版注释称 SSL_get_SSL_CTX 不导出、getter 内联只能硬编码 0x68；40.9 起该符号重新导出，
//    所以本版改为「优先 dlsym SSL_get_SSL_CTX 反推偏移，失败再回落 0x68」，升级不炸。
// ② ssl->ctx 偏移实测仍为 0x68（SSL_get_SSL_CTX: ldr x0,[x0,#104]，104 = 0x68）→ 未变。
// ③ SSL_CTX_set_custom_verify 实测仍是 12 字节无 paciasp 小叶函数
//    (str w1,[x0,#304]; str x2,[x0,#200]; ret)，cb 在第 3 参 x2，语义与 38 版一致 → inline 安全。
// ④ SSL_set_custom_verify 40.9 为 20 字节 (ldr x8,[x0,#8]; cbz; strb w1,[x8,#232]; str x2,[x8,#48]; ret)，
//    路径是 ssl+8=config，cb->config+0x30。本版除 CTX 级外额外补 hook SSL 级 setter，
//    覆盖只走 SSL 级注册的组件（38 版 README 提过 cronet 走 CTX 级、SSL 级全 MISS）。
// ⑤ 抖音 40.9.0 只有 arm64-v8a（无 armeabi-v7a），ABI 收敛为 arm64。
//
// 历史坑（仍然成立，勿删）：
// ① libsscronet CertVerifyProc 是 paciasp 虚函数 wrapper，A15+ PAC/TBI 机 inline hook 必崩 → 不碰。
// ② 必须 per-CTX / per-SSL 配对调原 cb：cronet 与 odl(PCDN) cb 不同，单 cb 喂错对象 SIGSEGV。
// ③ 必须调原 cb：boringssl 检测状态不一致主动 brk SIGTRAP。
// ④ retry(2) 不能提前改 ok(0)，会推进未就绪的握手状态；同步失败(1) 才覆盖为 ok(0)。
#include <atomic>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <pthread.h>
#include <unistd.h>
#include <dlfcn.h>
#include <unordered_map>
#include <android/log.h>
#include <jni.h>
#include "shadowhook.h"
#include "xposed_native_api.h"

#define LOG_TAG "dy-capture-ssl"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

#define TARGET_SO "libttboringssl.so"

namespace {

using VerifyCb          = int (*)(void *ssl, uint8_t *out_alert);
using CtxSetVerifyFn    = void (*)(void *ctx, int mode, VerifyCb cb);
using SslSetVerifyFn    = void (*)(void *ssl, int mode, VerifyCb cb);
using GetVerifyResultFn = long (*)(void *ssl);
using GetSslCtxFn       = void *(*)(void *ssl);

// ssl->ctx 偏移。40.9 实测 0x68；运行时用 dlsym 到的 SSL_get_SSL_CTX 反推校正。
constexpr uintptr_t kSslCtxOffDefault = 0x68;
std::atomic<uintptr_t> g_ssl_ctx_off{kSslCtxOffDefault};

CtxSetVerifyFn     g_orig_ctx_set           = nullptr;
SslSetVerifyFn     g_orig_ssl_set           = nullptr;
GetVerifyResultFn  g_orig_get_verify_result = nullptr;

constexpr int kSslVerifyOk    = 0;
constexpr int kSslVerifyRetry = 2;

std::mutex g_mtx;
std::unordered_map<void *, VerifyCb> g_ctx_cb;  // SSL_CTX* -> 该 CTX 自己的原 cb
std::unordered_map<void *, VerifyCb> g_ssl_cb;  // SSL*     -> 该 SSL 自己的原 cb（SSL 级注册）

inline void *SslToCtx(void *ssl) {
    if (!ssl) return nullptr;
    return *reinterpret_cast<void *const *>(
        reinterpret_cast<const char *>(ssl) + g_ssl_ctx_off.load(std::memory_order_relaxed));
}

int MyVerifyCb(void *ssl, uint8_t *out_alert) {
    VerifyCb orig = nullptr;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        // 先查 SSL 级（更精确），再查 CTX 级
        auto is = g_ssl_cb.find(ssl);
        if (is != g_ssl_cb.end()) {
            orig = is->second;
        } else {
            void *ctx = SslToCtx(ssl);
            auto ic = g_ctx_cb.find(ctx);
            if (ic != g_ctx_cb.end()) orig = ic->second;
        }
    }
    int r = orig ? orig(ssl, out_alert) : kSslVerifyOk;

    static std::atomic<int> n{0};
    int i = n.fetch_add(1, std::memory_order_relaxed);
    if (i < 5 || r == kSslVerifyRetry || !orig || i % 100 == 0) {
        LOGI("verify #%d %s origret=%d -> %d", i, orig ? "cb" : "MISS", r,
             r == kSslVerifyRetry ? kSslVerifyRetry : kSslVerifyOk);
        if (!orig)
            LOGW("MISS: hook 晚于 CTX 创建（竞态）或 ssl->ctx 偏移变了（40.9 实测 0x68）");
    }
    return r == kSslVerifyRetry ? kSslVerifyRetry : kSslVerifyOk;
}

long GetVerifyResultDetour(void *ssl) {
    long r = g_orig_get_verify_result ? g_orig_get_verify_result(ssl) : 0;
    static std::atomic<int> n{0};
    int i = n.fetch_add(1, std::memory_order_relaxed);
    if (r != 0 || i < 5 || i % 100 == 0)
        LOGI("SSL_get_verify_result #%d orig=%ld -> 0", i, r);
    return 0;
}

void CtxSetVerifyDetour(void *ctx, int mode, VerifyCb cb) {
    if (cb && cb != MyVerifyCb) {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ctx_cb[ctx] = cb;
    }
    if (g_orig_ctx_set) g_orig_ctx_set(ctx, mode, MyVerifyCb);
}

void SslSetVerifyDetour(void *ssl, int mode, VerifyCb cb) {
    if (cb && cb != MyVerifyCb) {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_ssl_cb[ssl] = cb;
    }
    if (g_orig_ssl_set) g_orig_ssl_set(ssl, mode, MyVerifyCb);
}

// 用目标 so 内导出的 SSL_get_SSL_CTX 反推 ssl->ctx 偏移（读它首条 ldr 的立即数）。
// 拿不到就保持 0x68 默认值。
void CalibrateSslCtxOffset(void *handle) {
    if (!handle) return;
    auto fn = reinterpret_cast<GetSslCtxFn>(dlsym(handle, "SSL_get_SSL_CTX"));
    if (!fn) {
        LOGW("SSL_get_SSL_CTX 未导出，沿用偏移 0x%lx",
             static_cast<unsigned long>(kSslCtxOffDefault));
        return;
    }
    // 典型实现：ldr x0,[x0,#imm] ; ret —— imm 为无符号 scaled offset
    uint32_t insn = 0;
    memcpy(&insn, reinterpret_cast<const void *>(fn), sizeof(insn));
    // LDR (immediate, unsigned offset), 64-bit: 1111 1001 01 imm12 Rn Rt
    if ((insn & 0xFFC00000u) == 0xF9400000u) {
        uint32_t imm12 = (insn >> 10) & 0xFFFu;
        uintptr_t off = static_cast<uintptr_t>(imm12) * 8u;
        g_ssl_ctx_off.store(off, std::memory_order_relaxed);
        LOGI("calibrated ssl->ctx offset = 0x%lx (insn=0x%08x)",
             static_cast<unsigned long>(off), insn);
    } else {
        LOGW("SSL_get_SSL_CTX 非 ldr 首条指令 (0x%08x)，沿用偏移 0x%lx", insn,
             static_cast<unsigned long>(kSslCtxOffDefault));
    }
}

bool TryHookBoringssl() {
    static void *stub_ctx = nullptr;
    static void *stub_ssl = nullptr;
    static void *stub_vr  = nullptr;

    if (!stub_ctx)
        stub_ctx = shadowhook_hook_sym_name(TARGET_SO, "SSL_CTX_set_custom_verify",
                       reinterpret_cast<void *>(CtxSetVerifyDetour),
                       reinterpret_cast<void **>(&g_orig_ctx_set));
    if (!stub_ssl)
        stub_ssl = shadowhook_hook_sym_name(TARGET_SO, "SSL_set_custom_verify",
                       reinterpret_cast<void *>(SslSetVerifyDetour),
                       reinterpret_cast<void **>(&g_orig_ssl_set));
    if (!stub_vr)
        stub_vr = shadowhook_hook_sym_name(TARGET_SO, "SSL_get_verify_result",
                       reinterpret_cast<void *>(GetVerifyResultDetour),
                       reinterpret_cast<void **>(&g_orig_get_verify_result));

    // CTX 级 setter 是主路径，必须成功；SSL 级 / verify_result 属增强层，失败不阻断。
    if (stub_ctx) {
        void *h = dlopen(TARGET_SO, RTLD_NOW | RTLD_NOLOAD);
        CalibrateSslCtxOffset(h);
        if (h) dlclose(h);
        LOGI("hook ok: ctx=%p ssl=%p verify_result=%p off=0x%lx", stub_ctx, stub_ssl, stub_vr,
             static_cast<unsigned long>(g_ssl_ctx_off.load()));
        return true;
    }
    return false;
}

void *PollThread(void *) {
    for (;;) {
        if (TryHookBoringssl()) return nullptr;
        usleep(100 * 1000);  // 100ms
    }
}

std::once_flag g_init_once;
void RunInit() {
    std::call_once(g_init_once, [] {
        LOGI("init worker start (target " TARGET_SO " / douyin 40.9.0)");
        int rc = shadowhook_init(SHADOWHOOK_MODE_UNIQUE, false);
        // SHADOWHOOK_ERRNO_INIT_REPEAT(1) = 已初始化，非真正错误，hook 仍有效
        if (rc != 0 && shadowhook_get_errno() != 1)
            LOGW("shadowhook_init failed errno=%d", shadowhook_get_errno());
        if (!TryHookBoringssl()) {
            pthread_t t;
            if (pthread_create(&t, nullptr, PollThread, nullptr) == 0) pthread_detach(t);
        }
    });
}

void *InitThread(void *) {
    RunInit();
    return nullptr;
}

void StartInitAsync() {
    pthread_t t;
    if (pthread_create(&t, nullptr, InitThread, nullptr) == 0) {
        pthread_detach(t);
    } else {
        LOGW("init worker create failed");
    }
}

}  // namespace

extern "C" [[gnu::visibility("default")]] [[gnu::used]]
jint JNI_OnLoad(JavaVM *, void *) {
    LOGI("JNI_OnLoad");
    StartInitAsync();
    return JNI_VERSION_1_6;
}

extern "C" [[gnu::visibility("default")]] [[gnu::used]]
NativeOnModuleLoaded native_init(const NativeAPIEntries *) {
    LOGI("native_init");
    StartInitAsync();
    return nullptr;
}