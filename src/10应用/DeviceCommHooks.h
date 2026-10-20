#pragma once
// 20261020 ZJH Q15b-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R1 / R2 / R5 / R6 / R9 / R10 / R11，取舍 B-d / B-g / B-h）：
// 设备窗口「通讯」页的钩子——把通讯插件宿主（CommPluginHost）的插件、参数声明、实例、校验转成界面侧类型（ui::Comm*），
// 写类（增 / 改 / 删 / 起 / 停）调宿主后存盘（config/comm_plugins.json）并记审计（中文；密码类参数打码）。
//   · 添加：编号自动、名字「插件 编号」、参数取声明的缺省（按声明收拾空对象）、访问等级缺省监视（插件只会控制才给控制）、不起。
//   · 改：名字 / 访问等级 / 日志级别 / 参数；加载了的插件存「按声明收拾过的」参数，没加载的原样保留（不让改参数）；运行中的宿主停 → 改 → 再起。
//   · 启动 = 起 + 记开机启动；停止 = 停 + 记开机不起（取舍 B-d）。
//   · 内置条目：产线控制块、IO 控制线（组合根给的 LineControlInfo 函数 + 两个配置文件位置）。
// 从组合根（main.cpp）抽出来，好在用例里接真宿主与假通讯插件测。这些钩子都在界面线程上调
#include "DeviceWindow.h"     // 20261020 ZJH ui::DeviceHooks / ui::CommHooks / ui::Comm*
#include "LineStateView.h"    // 20261020 ZJH ui::LineControlInfo（内置条目的来源）

#include <QString>
#include <functional>

namespace quartz::app {

class CommPluginHost;

// 20261020 ZJH 往 pHooks 里装全部通讯钩子。pHost 要比钩子活得久（组合根里同一个栈帧、先建后死）；
// fnLineInfo 给内置条目（可空 = 不列内置条目）；strPluginDir = 「刷新」时再扫的插件目录（空 = 不扫）
void installCommHooks(ui::CommHooks* pHooks, CommPluginHost* pHost, std::function<ui::LineControlInfo()> fnLineInfo, const QString& strPluginDir);

}   // namespace quartz::app
