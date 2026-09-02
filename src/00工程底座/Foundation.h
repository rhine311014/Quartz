#pragma once
// 20260902 ZJH 工程底座库的版本号，测试冒烟用；也是 S0-b 插件指纹里「软件版本」的来源
namespace quartz::foundation {
inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
const char* versionString();   // "0.1"
}
