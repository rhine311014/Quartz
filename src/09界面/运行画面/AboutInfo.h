#pragma once
// 20260915 ZJH M8-T4（缺口存档 U-08 版本上屏）：关于框与顶栏版本 chip 用的信息——软件版本、git 哈希、配置时间、Qt、
// HALCON、许可状态、根目录。现场报障时截一张关于框就能说清跑的是哪个版本、哪台机器的 HALCON。
// collectAboutInfo 从各处取一次；两个格式化函数是纯函数，用例钉住文案
#include <QString>

namespace quartz::ui {

// 20261031 ZJH 关于框与版本 chip 共用的一份信息快照，各字段都是显示用的文字
struct AboutInfo {
    QString strVersion;    // "0.1"（Foundation.h 的 kVersionMajor.kVersionMinor，与 CMake project VERSION 同步）
    QString strGitHash;    // 短哈希（configure 时取，见 BuildInfo.h.in）
    QString strBuildDate;  // configure 时间
    QString strQt;         // 运行时 Qt 版本
    QString strHalcon;     // HALCON 版本（取不到写「（未取到）」）
    // 20260929 ZJH 讲义精读 P3：HALCON 自己的授权与实际加载的库——与下面 Quartz 的「许可」是两回事。
    // 报障截图最常缺的就是这两条：授权哪天到期、跑的到底是哪个 halcon(xl).dll
    QString strHalconLicense;   // 类型 · 最高版本 · 到期（HalconEngine::licenseText）
    QString strHalconLibrary;   // library_fullname
    QString strLicense;    // 许可状态（M8-T5 许可未做：「未启用（开发版）」）
    QString strRoot;       // 程序根目录（配置 / 方案 / 日志都在它下面）
};

AboutInfo collectAboutInfo();                       // 20261031 ZJH 从版本常量、构建信息、Qt、HALCON 与根目录各取一次，拼成快照
QString   versionChipText(const AboutInfo& info);   // 「v0.1 · 13e8deb」
QString   aboutText(const AboutInfo& info);         // 多行正文（关于框显示与「复制」共用同一份）

}
