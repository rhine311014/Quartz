#pragma once
// 20260902 ZJH quartz_abi.dll 的导出宏（spec §17）。同样只标公开成员函数与自由函数
#if defined(QUARTZ_ABI_BUILD)
#  define QUARTZ_ABI_API __declspec(dllexport)
#else
#  define QUARTZ_ABI_API __declspec(dllimport)
#endif
