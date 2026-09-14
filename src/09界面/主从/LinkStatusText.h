#pragma once
// 20260914 ZJH 跨线协调（架构线 → 界面线，docs/跨线协调-主从上屏.md）：主从状态上屏的**纯文案层**。
// 四档链路状态 → 显示成什么字、什么颜色；件号错位 / 漏件 → 显示成什么话。
//
// 抽成纯函数的理由与全项目一致：这些判据一旦写进部件就只能靠看截图验，而它们恰恰是最该钉死的——
// 尤其是 `Connecting`。架构线在文档 §2③ 特意提醒过：**它不是错误态**，是「正在按退避重试」
// （100 ms 起一路翻倍到 5 s 封顶），可能持续很久而链路其实一直在正常工作。
// 把它写成「失败」会让现场去重启机器、拔网线，而正确的处置是**等**——文案写错的代价是真实的停机时间。
//
// 本文件不含 QWidget，只依赖 QtCore + QColor + 05主从 的枚举。
#include "LinkSession.h"
#include "PartAggregator.h"   // 20260914 ZJH 全线判定（PartVerdict）的文案
#include "ThemeTokens.h"

#include <QColor>
#include <QString>

namespace quartz::ui {

// 20260914 ZJH 一条链路在屏上的样子：一句话 + 一个颜色 + 要不要闪。
// 打包成一个结构而不是三个函数，是为了让"这一档到底长什么样"只有一处定义——
// 三个函数各自 switch 一遍，早晚会有人只改其中两个
struct LinkStatusStyle {
    QString strText;          // chip 上的字
    QColor  color;            // 文字/圆点颜色
    bool    bBlink = false;   // 要不要闪（只有 Connecting 闪：它是"正在动"而不是"停住了"）
    QString strTip;           // tooltip：这一档到底在发生什么、该不该管
};

// 20260914 ZJH 四档 → 样子。配色按架构线的建议：Online 绿 / Handshaking 黄 / Connecting 黄闪 / Offline 红
LinkStatusStyle linkStatusStyle(link::SessionState state, const ThemeTokens& tokens);

// 20260914 ZJH 一条链路的完整 chip 文案（链路名 + 状态）。链路名可能很长（从机主机名），
// 由调用方决定截不截；本函数只管拼
QString linkChipText(const QString& strLink, link::SessionState state);

// 20260914 ZJH 件号错位那一句。**这是整套里最要紧的一句话**——架构线文档 §2① 的原话：
// 件号一旦错位，每条记录看着都正常、汇总照样"凑齐"，只是凑的是别的件的数据，
// 没有任何别的现象能让人发现它。所以这句话必须说清三件事：哪一站、为什么不可信、该做什么。
// strWhy 是架构线回调原样给的（里面带两个件号），本函数把它包进一句有处置指引的话
QString partMisalignedText(const QString& strStation, const QString& strWhy);

// 20260914 ZJH 漏件数那一句（架构文档 §7 的明文要求：漏触发计数必须在屏上可见）。
// nMissed 为 0 时返回空串——调用方据此不占地方；非 0 时它是**累计值**，不会自己降回去
QString missedPartsText(quint64 nMissed);

// 20260914 ZJH 全线判定（架构线文档 §3 Q2）那一格的字。两句：chip 上一句短的，tooltip 里一句全的。
// **「未到」与「不合格」绝不能显示成同一个红**——那是文档 Q2 的原话：lstMissing 是没到的（多半是
// 从机掉线或慢了一拍），lstNotOk 是判了不合格的（真有坏件）。现场处置完全不同：前者去查网络，后者去查工艺。
// 所以两张名单各自成句、各用各的词，而且超时凑出来的判定要明说「超时」——它不是"全部到齐后判 NG"，
// 是"等不到就按缺席判"，两者对操作员的意义差得远
struct LineVerdictText {
    QString strChip;   // 「全线 OK · 件 4211」或「全线 NG · 件 4211（超时）」
    QString strTip;    // 到了几个/该到几个、未到的是谁、不合格的是谁、跨度
    bool    bOk = false;
};
LineVerdictText lineVerdictText(const link::PartVerdict& verdict);

}
