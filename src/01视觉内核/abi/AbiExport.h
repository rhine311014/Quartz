#pragma once
// 20260902 ZJH quartz_abi.dll 的导出宏（spec §17）。同样只标公开成员函数与自由函数
#if defined(QUARTZ_ABI_BUILD)
#  define QUARTZ_ABI_API __declspec(dllexport)  // 20261031 ZJH 编 quartz_abi.dll 本体时：把带标记的符号导出
#else  // 20261031 ZJH 其余模块（主程序、算子插件）引用这个头时
#  define QUARTZ_ABI_API __declspec(dllimport)  // 20261031 ZJH 从 quartz_abi.dll 导入这些符号
#endif
