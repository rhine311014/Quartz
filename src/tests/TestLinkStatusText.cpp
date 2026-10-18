// 20260914 ZJH 跨线协调（架构线 → 界面线）：主从状态上屏的纯文案层。
//
// 这一层为什么值得单测：两条判据的代价是**真实的停机时间**与**流出不良品**，而它们都只是几句话。
//
// ① `Connecting` 绝不能写成「失败」或「断开」。架构线文档 §2③ 特意提醒：它是"正在按退避重试"
//    （100 ms 起翻倍到 5 s 封顶），可能持续很久而链路一直在正常工作。写成「失败」会让现场去重启
//    机器、拔网线——而正确的处置是**等**。
// ② 件号错位那句话必须自带处置指引。架构线**故意不自动重连对齐**（自动修会把故障悄悄抹平），
//    不点一次「复位对齐」失准状态永远清不掉；这句话若只说"错位了"，操作员无从知道要做什么。
#include <doctest/doctest.h>

#include "LineTypes.h"   // 20261018 ZJH Q13f-T5：状态位
#include "LinkStatusText.h"

#include <QSet>   // 20260914 ZJH 「四档文案两两不同」那条用例要它去重

using namespace quartz::ui;
using namespace quartz::link;

TEST_CASE("LinkStatusText: Connecting 是「重试中」，绝不能出现「失败/断开/错误」字样") {
    const ThemeTokens t = darkTokens();
    const LinkStatusStyle style = linkStatusStyle(SessionState::Connecting, t);
    CHECK(style.strText == QStringLiteral("重试中"));
    // 20260914 ZJH 本文件最要紧的一条。这三个词任意一个出现在这一档上，现场就会去动机器——
    // 而机器其实正在自己恢复。用逐词断言而不是只比等号：将来有人"顺手把文案改得更醒目一点"时，
    // 等号那条会被一起改掉，而这三条会拦住他
    for (const QString& strBad : {QStringLiteral("失败"), QStringLiteral("断开"), QStringLiteral("错误")}) {
        CAPTURE(strBad.toStdString());
        CHECK_FALSE(style.strText.contains(strBad));
        CHECK_FALSE(style.strTip.contains(strBad));
    }
    // 20260914 ZJH 黄而不是红：它没出错。闪：它在动（"正在重试"这个意思要靠"黄 + 闪"两者合起来才完整）
    CHECK(style.color == t.colorWarnText);
    CHECK(style.bBlink);
    // tooltip 要明说不用人管，否则操作员看到黄的还是会去喊人
    CHECK(style.strTip.contains(QStringLiteral("不需要人工")));
}

TEST_CASE("LinkStatusText: 只有 Offline 是红的——它意味着没有任何人在努力恢复") {
    const ThemeTokens t = darkTokens();
    CHECK(linkStatusStyle(SessionState::Offline, t).color == t.colorNgText);
    // 20260914 ZJH 另外三档都不是红：握手中与重试中都在"正在努力"，把它们画成红会让红失去意义——
    // 一个天天亮红的指示灯等于没有指示灯
    CHECK(linkStatusStyle(SessionState::Online, t).color != t.colorNgText);
    CHECK(linkStatusStyle(SessionState::Handshaking, t).color != t.colorNgText);
    CHECK(linkStatusStyle(SessionState::Connecting, t).color != t.colorNgText);
}

TEST_CASE("LinkStatusText: 只有 Online 是绿的，且只有 Connecting 闪") {
    const ThemeTokens t = darkTokens();
    CHECK(linkStatusStyle(SessionState::Online, t).color == t.colorOkText);
    CHECK(linkStatusStyle(SessionState::Handshaking, t).color != t.colorOkText);
    // 20260914 ZJH 握手中不给绿：它连上了但**还不许发业务消息**（LinkSession.h 明文）。
    // 给绿等于告诉操作员"通了"，而此刻一条业务消息都过不去
    CHECK(linkStatusStyle(SessionState::Handshaking, t).strText == QStringLiteral("握手中"));
    // 只有"正在重试"要闪，其余三档都是稳定态，闪只会让人以为界面坏了
    CHECK_FALSE(linkStatusStyle(SessionState::Online, t).bBlink);
    CHECK_FALSE(linkStatusStyle(SessionState::Handshaking, t).bBlink);
    CHECK_FALSE(linkStatusStyle(SessionState::Offline, t).bBlink);
}

TEST_CASE("LinkStatusText: 四档的文案两两不同") {
    const ThemeTokens t = darkTokens();
    // 20260914 ZJH 复制粘贴写串了的话，屏幕上会出现两档显示同一个词，而不报任何错——
    // 那时"链路到底在哪一档"就永远看不出来了
    QSet<QString> setTexts;
    for (SessionState s : {SessionState::Offline, SessionState::Connecting,
                           SessionState::Handshaking, SessionState::Online}) {
        setTexts.insert(linkStatusStyle(s, t).strText);
    }
    CHECK(setTexts.size() == 4);
}

TEST_CASE("LinkStatusText: 件号错位那句话自带处置指引，且带得动原因里那两个数") {
    const QString strWhy = QStringLiteral("从机报第 128 件，主机在第 125 件（从机跑在前面，相机多打了一下）");
    const QString strText = partMisalignedText(QStringLiteral("工位2"), strWhy);
    CHECK(strText.contains(QStringLiteral("工位2")));          // ① 哪一站
    CHECK(strText.contains(QStringLiteral("128")));            // ② 为什么不可信——两个数要原样带到
    CHECK(strText.contains(QStringLiteral("125")));
    CHECK(strText.contains(QStringLiteral("不可信")));
    // 20260914 ZJH ③ 该做什么。这一件最不能省：架构线**故意不自动重连对齐**（自动修会把故障悄悄抹平），
    // 不点一次「复位对齐」失准状态永远清不掉。只说"错位了"的话，操作员会盯着它发愣
    CHECK(strText.contains(QStringLiteral("复位对齐")));

    // 20260914 ZJH 原因为空也不能崩、也不能少了处置指引（回调理论上总会带原因，但界面不赌上游）
    const QString strBare = partMisalignedText(QStringLiteral("工位3"), QString());
    CHECK(strBare.contains(QStringLiteral("工位3")));
    CHECK(strBare.contains(QStringLiteral("复位对齐")));
}

TEST_CASE("LinkStatusText: 漏件为 0 不占地方，非 0 时说清是「一次都没检」") {
    // 20260914 ZJH 正常产线上它恒为 0。天天摆一个"漏件 0"只会让人对它失去敏感，
    // 真出现非 0 时反而看不见
    CHECK(missedPartsText(0).isEmpty());
    const QString strText = missedPartsText(2);
    CHECK(strText.contains(QStringLiteral("2")));
    // 20260914 ZJH 说"一次都没检"而不是"漏了 2 件"：后者容易被读成"检了但结果丢了"，
    // 而真实情况是这些件**从头到尾没被本线看过一眼**（件号从 42 跳到 45 ⇒ 中间两件没进过流程）。
    // 这两种情况的现场处置完全不同——前者去查数据落盘，后者去查触发线路
    CHECK(strText.contains(QStringLiteral("一次都没检")));
}

TEST_CASE("LinkStatusText: 全线判定——「未到」与「不合格」各自成句，绝不混成同一个红") {
    // 20260914 ZJH 架构线文档 §3 Q2 的原话。lstMissing 是没到的（多半是从机掉线或慢了一拍），
    // lstNotOk 是判了不合格的（真有坏件）；现场处置完全不同——前者去查网络，后者去查工艺
    PartVerdict v;
    v.nPartKey = 4211; v.bOk = false; v.bTimedOut = true;
    v.lstMissing = {QStringLiteral("工位3")};
    v.lstNotOk = {QStringLiteral("工位1")};
    v.nReported = 2; v.nExpected = 3; v.nSpanUs = 18500;
    const LineVerdictText t = lineVerdictText(v);
    CHECK_FALSE(t.bOk);
    CHECK(t.strChip.contains(QStringLiteral("NG")));
    CHECK(t.strChip.contains(QStringLiteral("4211")));
    // 20260914 ZJH 「超时」必须上 chip：超时判 NG 与齐了判 NG 是两回事，前者八成是某一站慢了或掉了
    CHECK(t.strChip.contains(QStringLiteral("超时")));
    // 两个工位名都在，且各自跟着自己的词
    CHECK(t.strTip.contains(QStringLiteral("未到：工位3")));
    CHECK(t.strTip.contains(QStringLiteral("不合格：工位1")));
    CHECK(t.strTip.contains(QStringLiteral("2 / 该到 3")));
    CHECK(t.strTip.contains(QStringLiteral("18.5")));
    // 20260914 ZJH 反向：工位3 绝不能出现在「不合格」那一句里，工位1 绝不能出现在「未到」那一句里
    for (const QString& strLine : t.strTip.split(QLatin1Char('\n'))) {
        if (strLine.startsWith(QStringLiteral("未到"))) CHECK_FALSE(strLine.contains(QStringLiteral("工位1")));
        if (strLine.startsWith(QStringLiteral("不合格"))) CHECK_FALSE(strLine.contains(QStringLiteral("工位3")));
    }
}

TEST_CASE("LinkStatusText: 全线 OK 时不出现「超时」「未到」「不合格」任何一个词") {
    PartVerdict v;
    v.nPartKey = 7; v.bOk = true; v.nReported = 3; v.nExpected = 3; v.nSpanUs = 4000;
    const LineVerdictText t = lineVerdictText(v);
    CHECK(t.bOk);
    CHECK(t.strChip.contains(QStringLiteral("OK")));
    for (const QString& strBad : {QStringLiteral("超时"), QStringLiteral("未到"), QStringLiteral("不合格")}) {
        CAPTURE(strBad.toStdString());
        CHECK_FALSE(t.strChip.contains(strBad));
        CHECK_FALSE(t.strTip.contains(strBad));
    }
}

// 20261018 ZJH Q13f-T5（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R9）：从机产线状态那一截
TEST_CASE("Q13f-T5 link status text: the slave line part shows only when online, says unknown before the first report, and alarms only on error") {
    namespace lb = quartz::vision::linebits;
    CHECK(slaveLineText(SessionState::Offline, true, lb::kRunning).isEmpty());      // 20261018 ZJH 不在线：链路状态已经说了
    CHECK(slaveLineText(SessionState::Connecting, true, lb::kRunning).isEmpty());
    CHECK(slaveLineText(SessionState::Online, false, 0) == QStringLiteral("状态未知"));
    CHECK(slaveLineText(SessionState::Online, true, lb::kRunning) == QStringLiteral("运行中"));
    CHECK(slaveLineText(SessionState::Online, true, lb::kReady) == QStringLiteral("就绪"));
    CHECK(slaveLineText(SessionState::Online, true, lb::kError | lb::kRunning) == QStringLiteral("出错"));       // 20261018 ZJH 出错压过运行
    CHECK(slaveLineText(SessionState::Online, true, lb::kTakenOver | lb::kRunning) == QStringLiteral("已接管"));  // 20261018 ZJH 接管压过运行
    CHECK(slaveLineText(SessionState::Online, true, lb::kHalted) == QStringLiteral("停机"));
    CHECK(slaveLineText(SessionState::Online, true, lb::kBusy | lb::kRunning) == QStringLiteral("忙"));
    // 20261019 ZJH Q13f 评审 B 变异 #60：未装配、启动中、状态未知的次序与字
    CHECK(slaveLineText(SessionState::Online, true, lb::kInitialized) == QStringLiteral("未装配"));
    CHECK(slaveLineText(SessionState::Online, true, lb::kPreop | lb::kBusy) == QStringLiteral("启动中"));        // 20261019 ZJH 启动中压过忙
    CHECK(slaveLineText(SessionState::Online, true, lb::kHalted | lb::kInitialized) == QStringLiteral("停机"));   // 20261019 ZJH 停机压过未装配
    CHECK(slaveLineText(SessionState::Online, true, 0) == QStringLiteral("状态未知"));                             // 20261019 ZJH 一位都没有
    CHECK(slaveLineAlarming(SessionState::Online, true, lb::kError));
    CHECK_FALSE(slaveLineAlarming(SessionState::Online, true, lb::kHalted));   // 20261019 ZJH Q13f 评审 A-M2：停机报不到主机（从机停机时链路随之拆掉），只按出错
    CHECK_FALSE(slaveLineAlarming(SessionState::Online, true, lb::kTakenOver));   // 20261018 ZJH 接管是有人在操作，不是故障
    CHECK_FALSE(slaveLineAlarming(SessionState::Online, false, lb::kError));      // 20261018 ZJH 不知道不报
    CHECK_FALSE(slaveLineAlarming(SessionState::Offline, true, lb::kError));      // 20261018 ZJH 不在线不报（那是链路的事）
}

// 20261019 ZJH Q13f 评审 B-I5：主机报警台账「从机出错」的去重（原来写在 main 的 lambda 里，没有用例）
TEST_CASE("Q13f review link status text: a slave error goes to the alarm list once on entry, not again after a reconnect, and again after a recovery") {
    namespace lb = quartz::vision::linebits;
    SlaveLineAlarms alarms;
    const QString strA = QStringLiteral("从机A");
    CHECK_FALSE(alarms.raiseOnChange(strA, true, lb::kReady));                  // 20261019 ZJH 就绪：不报
    CHECK(alarms.raiseOnChange(strA, true, lb::kError));                        // 20261019 ZJH 刚进出错态：报
    CHECK_FALSE(alarms.raiseOnChange(strA, true, lb::kError));                  // 20261019 ZJH 一直出错：不重报
    CHECK_FALSE(alarms.raiseOnChange(strA, false, 0));                          // 20261019 ZJH 断线（不知道）：不判、也不改记着的
    CHECK_FALSE(alarms.raiseOnChange(strA, true, lb::kError));                  // 20261019 ZJH 重连后同一个出错态：不重报
    CHECK(alarms.raiseOnChange(QStringLiteral("从机B"), true, lb::kError));     // 20261019 ZJH 按链路分开记
    CHECK_FALSE(alarms.raiseOnChange(strA, true, lb::kReady));                  // 20261019 ZJH 复位回就绪：不报（台账没有撤销）
    CHECK(alarms.raiseOnChange(strA, true, lb::kError | lb::kBusy));            // 20261019 ZJH 恢复之后再出错：再报
    CHECK_FALSE(alarms.raiseOnChange(QStringLiteral("从机C"), true, lb::kHalted));      // 20261019 ZJH 停机不报（报不到主机）
    CHECK_FALSE(alarms.raiseOnChange(QStringLiteral("从机C"), true, lb::kTakenOver));   // 20261019 ZJH 接管不是故障
}
