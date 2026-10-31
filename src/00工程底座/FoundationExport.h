#pragma once
// 20260902 ZJH 进程唯一件（Logger、Watchdog、CrashGuard、WorkerHost）源码在本目录，但编进 quartz_abi.dll：
// 静态库里的单例会在每个插件 DLL 里各来一份（spec §3 回写）。编 abi 时导出，其余地方导入。
// 只标在公开成员函数上，不标在类上：类级导出会对 std::shared_ptr、std::thread 这类成员报 C4251
#if defined(QUARTZ_ABI_BUILD)
#  define QUARTZ_FOUNDATION_API __declspec(dllexport)  // 20261031 ZJH 正在编 quartz_abi.dll 本身：把这些符号导出
#else  // 20261031 ZJH 其余目标（exe、插件、测试）从 DLL 导入
#  define QUARTZ_FOUNDATION_API __declspec(dllimport)  // 20261031 ZJH 导入 quartz_abi.dll 里的实现
#endif
