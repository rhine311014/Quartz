#pragma once
// 20260925 ZJH A8（阿丘状态栏 ztl.png；规格「7x24 健康读数上屏」「停用节点在生产态常驻提示」）：
// 底栏新增几格的文字。为什么要有：
//   · 已运行 / 内存 —— 7x24 产线最该一眼看到的两个健康读数。HC1 早就采了进程内存（RuntimeStats.memory），
//     至今没上过屏；内存一路涨就是泄漏，等到进程被系统杀掉才发现就晚了；
//   · 时钟 —— 全屏模式盖住了任务栏，现场看不到时间；它每秒走一格，顺带证明界面线程没卡死；
//   · 停用 N —— 调机时勾掉的节点在生产中**不检查**，界面上原先没有任何常驻的地方说这件事。
// 纯函数，TestFooterText.cpp 在测试进程里直接跑
#include <QMap>
#include <QString>
#include <QtGlobal>

namespace quartz::ui {

// 20260925 ZJH 「已运行 45秒」「已运行 12分」「已运行 2时05分」「已运行 3天04时」——越久越粗，宽度始终有限
QString uptimeText(qint64 nSecs);
// 20260925 ZJH 「内存 850 MB」「内存 1.24 GB」；取不到（0）写「内存 —」。按 1024 进位，与任务管理器同口径
QString memoryText(quint64 nBytes);
// 20260925 ZJH 「停用 7」；没有停用的返回空串（调用方据此把这一格藏起来——常年显示「停用 0」只会教人无视它）
QString disabledChipText(int nDisabled);

// 20260925 ZJH A8：**顶栏相机 chip 按全部相机汇总**（与底栏同属常驻状态读数，文字也放在这里）。
// 原先它只反映「最近一次变化的那台」：A 离线、接着 B 恢复，chip 被刷成绿色「相机 B 已恢复」，而 A 仍离线；
// 切工位时相机来源的工位还会把它写成「相机 —」——离线就这样从顶栏上消失了。
// 规则：有任何一台离线，就是红的、说离线的那几台；一台都不离线，才轮到 strIdleText（刚恢复的那句 / 文件回放 / 空）
struct CameraChip {
    QString strText;     // 空串 = 「相机 —」占位（TopBar 的既有语义）
    bool    bOk = true;  // 假 = 告警红
};
// mapOffline：相机名 → 它最近一次的离线描述（「相机 A 离线（重连中，第 3 次）」）
CameraChip cameraChipOf(const QMap<QString, QString>& mapOffline, const QString& strIdleText);

}
