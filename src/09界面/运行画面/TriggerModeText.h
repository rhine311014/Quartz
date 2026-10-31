#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 1）：触发模式中文映射，从 RunWindow.cpp 里原 triggerModeCn() 抽成
// 两窗口（运行画面 RunWindow 的 TopBar 工位 chip、U1-b 流程编辑器 EditorToolBar 的工位 chip）共用的头文件——
// U1-a 修复波（T5 终审 m1）加进 RunWindow.cpp 时只有一个调用点，是文件内 static 函数；U1-b 编辑器同样要把
// vision::TriggerMode 转成中文显示，不能两处各写一份措辞，以后要调文案或加第五种触发模式时也只用改这一处
#include "Station.h"
#include <QString>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260907 ZJH 原 triggerModeCn() 的入参从"已经转换过的 const char*"改成直接收 vision::TriggerMode 本身——
// 调用方不用再自己先调一次 triggerModeName() 拼一道，两步合成一步。四种已知模式对应中文；未知值（理论上只有
// 强转出来的非法枚举值，如 static_cast<TriggerMode>(99)，triggerModeName() 本身只产出下面四种字符串之一）
// 回退成英文名——triggerModeName() 对未知值返回 "?"（Station.cpp 里它末尾的兜底分支），不是空字符串，兜底显示
// 不会开天窗。**不改** src/01视觉内核/Station.h/.cpp 里的英文名——那是方案 JSON 的持久化字面量
// （trigger.mode 字段，StationDef::fromJson/toJson 直接拿它转到/来自枚举，即 Station.cpp 的 triggerModeName / triggerModeFromName），改了英文名
// 等于改了文件格式，旧方案文件会读不回来
inline QString triggerModeText(vision::TriggerMode mode) {
    if (mode == vision::TriggerMode::Continuous) return QCoreApplication::translate("quartz::ui::TriggerModeText", "连续");  // 20261031 ZJH 连续采集
    if (mode == vision::TriggerMode::Hardware)   return QCoreApplication::translate("quartz::ui::TriggerModeText", "硬触发");     // 20261031 ZJH 外部硬件信号触发
    if (mode == vision::TriggerMode::Software)   return QCoreApplication::translate("quartz::ui::TriggerModeText", "软触发");     // 20261031 ZJH 软件命令触发
    if (mode == vision::TriggerMode::Comm)       return QCoreApplication::translate("quartz::ui::TriggerModeText", "通信");      // 20261031 ZJH 通讯报文触发
    if (mode == vision::TriggerMode::Io)         return QCoreApplication::translate("quartz::ui::TriggerModeText", "IO 触发");   // 20260929 ZJH M9 C6b
    if (mode == vision::TriggerMode::HwSync)     return QCoreApplication::translate("quartz::ui::TriggerModeText", "硬触发同步");   // 20261013 ZJH Q10a-T4
    return QString::fromLatin1(vision::triggerModeName(mode));   // 未知：原样回退英文，不猜一个可能更误导人的中文词
}

}
