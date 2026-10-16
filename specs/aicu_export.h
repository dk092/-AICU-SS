// specs/aicu_export.h — AICU-SS 动态库符号可见性 / 导出宏
//
// 所有 specs/*.h 和实现文件都应 include 本头以获得 AIC_EXPORT 宏。
// - Linux / macOS：__attribute__((visibility("default")))
// - Windows MSVC 构建动态库：__declspec(dllexport)
// - Windows MSVC 作为消费者 ：__declspec(dllimport)
// - 普通静态库 / 嵌入式裸机编译（_WIN32 + 未定义 AIC_BUILD_DLL 且不链接 dllimport）：宏为空
//
// 实现者在编译动态库时必须加 -DAIC_BUILD_DLL（Makefile / CMakeLists.txt 已处理）。

#ifndef AIC_EXPORT_H
#define AIC_EXPORT_H

#if defined(_WIN32)
#  ifdef AIC_BUILD_DLL
#    define AIC_EXPORT __declspec(dllexport)
#  else
#    define AIC_EXPORT __declspec(dllimport)
#  endif
#else
#  define AIC_EXPORT __attribute__((visibility("default")))
#endif

#endif // AIC_EXPORT_H
