#pragma once
// 20260925 ZJH A8（阿丘状态栏 ztl.png；规格「7x24 健康读数上屏」「停用节点在生产态常驻提示」）：
// 底栏新增几格的文字。为什么要有：
//   · 已运行 / 内存 —— 7x24 产线最该一眼看到的两个健康读数。HC1 早就采了进程内存（RuntimeStats.memory），
//     至今没上过屏；内存一路涨就是泄漏，等到进程被系统杀掉才发现就晚了；
//   · 时钟 —— 全屏模式盖住了任务栏，现场看不到时间；它每秒走一格，顺带证明界面线程没卡死；
//   · 停用 N —— 调机时勾掉的节点在生产中**不检查**，界面上原先没有任何常驻的地方说这件事。
// 纯函数，TestFooterText.cpp 在测试进程里直接跑
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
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

// 20260925 ZJH B3（阿丘设备状态栏 sbztl.png）：**通信链路常驻底栏**。
// 原先通道有 state() 与重连次数，界面上没有任何地方读它。主站断了表现为整线连续 NG，会被当成产品问题去查；
// **从站断了完全没有迹象**：写寄存器映像照样成功、屏上判 OK，PLC 一个字都没拿到。
struct CommLinkInfo {
    QString strName;    // 通道名（方案里 comm.channels 的 name）
    int     nState = 0;  // 0 离线 / 1 连接中 / 2 已连接（与 comm::LinkState 同序，界面层不依赖 04通信）
    int     nRetry = 0;  // 已重连次数（主站通道才有；从站为 0）
};
struct CommChip {
    QString strText;    // 空 = 这一格藏起来（方案里没有通道）
    int     nTone = 0;  // 0 不显示 / 1 全部正常（次要色）/ 2 有断开（红）
    QString strTip;     // 每条通道一行
};
// mapDownSinceMs：通道名 → 界面**第一次看到**它不在「已连接」的时刻（epoch ms）；nNowMs = 此刻
CommChip commChipOf(const QVector<CommLinkInfo>& vecLinks, const QHash<QString, qint64>& mapDownSinceMs, qint64 nNowMs);
// 20260925 ZJH P3 复查 R9：工位没在跑（停线、或开机没自动启动）时的通信那一格：「通信 已停」、次要色，
// 悬停列出有哪几路。那时通道本来就没开，按「断开」记账会红字、10 秒后还报一条通信错误——误报
CommChip commChipIdle(const QVector<CommLinkInfo>& vecLinks);
// 20260925 ZJH 断开多久：「03:12」「1:02:03」
QString downDurationText(qint64 nMs);

// 20260925 ZJH B3：通信断开的**记账**，每秒调一次，返回这一秒该报警的通道名。
//   pDownSince —— 通道名 → 第一次看到它不在「已连接」的时刻；通上了就删（计时清零）
//   pAlarmed   —— 这一次断开已经报过的；通上了就删（下次再断再报——那条报警本身留在台账里等人确认，与相机同一口径）
// 换方案之后已经不在的通道，两张表里都删掉（否则同名通道以后再断就报不出来，或者永远挂着一个不存在的断开）。
// 断开满 nAlarmAfterMs 且这次还没报过的，返回它并记进 pAlarmed——**每次断开只报一次**
QStringList trackCommLinks(const QVector<CommLinkInfo>& vecLinks, qint64 nNowMs, qint64 nAlarmAfterMs,
                           QHash<QString, qint64>* pDownSince, QSet<QString>* pAlarmed);

}
