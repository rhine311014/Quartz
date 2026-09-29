#pragma once
// 20260929 ZJH M9 C6a：设备插件（相机、IO / 光源）共用的 DLL 加载手法——原在 CameraPluginHost.cpp 的匿名命名空间里，
// IO 宿主要同一套：同名 .json 清单里的 runtimeDirs 取第一个存在的目录临时置进 DLL 搜索路径、LoadLibrary 包 SEH、
// 126 / 193 加一句清单提示；**加载成功的模块绝不卸载**（海康发现线程的教训，CLAUDE.md 海康陷阱 #1）。抽出来两个宿主一处实现
#include <QString>

namespace quartz::vision {

// 20260929 ZJH 加载一个设备插件 DLL。成功返回模块句柄（void*，免得头文件拖进 windows.h）；失败返回空并在 *pReason 说清原因。
// szLogTag：日志模块名（清单缺失 / 损坏的调试日志写在谁名下）
void* loadDevicePluginDll(const QString& strPath, const char* szLogTag, QString* pReason);

// 20260929 ZJH 取导出符号地址（GetProcAddress 的薄包装，同理不让头文件拖进 windows.h）；没有返回空
void* devicePluginSymbol(void* hModule, const char* szName);

}
