// LSPosed Native Hook API 头文件（自带，无外部依赖）
// 定义见 LSPosed wiki: https://github.com/LSPosed/LSPosed/wiki/Native-Hook
#ifndef DY_XPOSED_NATIVE_API_H
#define DY_XPOSED_NATIVE_API_H

#include <cstdint>

// 对 func 安装 inline hook：replace 为替换函数，backup 回填原函数跳板。返回 0 成功。
typedef int (*HookFunType)(void *func, void *replace, void **backup);
// 卸载 func 上的 hook。
typedef int (*UnhookFunType)(void *func);
// 目标进程每次 dlopen 一个库时回调：name 为库路径，handle 可用于 dlsym。
typedef void (*NativeOnModuleLoaded)(const char *name, void *handle);

typedef struct {
    uint32_t version;
    HookFunType hook_func;
    UnhookFunType unhook_func;
} NativeAPIEntries;

// 模块 so 需导出的入口：LSPosed 加载该 so 后调用，返回库加载回调。
typedef NativeOnModuleLoaded (*NativeInit)(const NativeAPIEntries *entries);

#endif // DY_XPOSED_NATIVE_API_H
