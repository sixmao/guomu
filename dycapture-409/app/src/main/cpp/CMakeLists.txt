cmake_minimum_required(VERSION 3.22.1)
project(dycapture)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 输出 libdycapture.so —— 名字须与 assets/native_init 一致。
add_library(dycapture SHARED dy_capture_ssl.cpp)

# ShadowHook(prefab)：提供 shadowhook.h + libshadowhook.so（链接后成为 DT_NEEDED 自动带载）。
find_package(shadowhook REQUIRED CONFIG)

find_library(log-lib log)
target_link_libraries(dycapture ${log-lib} shadowhook::shadowhook)

# 只导出 native_init（其余符号 hidden），减小体积、避免符号污染。
target_compile_options(dycapture PRIVATE -Wall -fvisibility=hidden -fvisibility-inlines-hidden)
