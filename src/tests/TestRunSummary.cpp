// 20260925 ZJH A6：流程清单底部合计（以及 20261111 ZJH S5 前的节点设置窗口「本节点」胶囊）的措辞与口径。
// 每条用例挡着一句假话：单跑写「到此」、停用写 OK、出错时悬停提示指到上游节点、整条之外写 OK/NG、节点数算上没跑的
#include <doctest/doctest.h>

#include "RunSummary.h"

using namespace quartz;
using namespace quartz::ui;

namespace {
vision::NodeBrief brief(const QString& strNode, abi::ToolStatus status, bool bOk, qint64 nUs, const QString& strError = QString()) {
    vision::NodeBrief b;
    b.strNode  = strNode;
    b.status   = status;
    b.bOk      = bOk;
    b.nUs      = nUs;
    b.strError = strError;
    return b;
}
// 20260925 ZJH 一次成功的本地运行：节点摘要 + 总耗时 + 工位判定 + 实际单跑了谁
LocalRunResult okRun(const QVector<vision::NodeBrief>& vecNodes, qint64 nTotalUs, bool bDisplayOk, const QString& strRanOnly = QString()) {
    LocalRunResult res;
    res.bOk = true;
    res.nTotalUs = nTotalUs;
    res.strRanOnly = strRanOnly;
    auto pPack = std::make_shared<vision::DisplayPack>();
    pPack->bOk = bDisplayOk;
    pPack->nodes = vecNodes;
    res.view.pDisplay = pPack;
    return res;
}
}   // namespace

// 20261111 ZJH S5 评审 S1：原来这里有两条「本节点胶囊」用例（整条 / 到此 / 单跑三种写法；停用 / 出错 / 未运行），钉的是 nodeRunPill——胶囊随节点设置窗口删除，
// 两条随之消失（(c)）；下面清单底部合计那条仍钉着同一套用词与口径。

TEST_CASE("A6 清单底部合计: 整条才写 OK/NG，节点数只数真跑了的") {
    const QVector<vision::NodeBrief> vecNodes = {
        brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true, 17300),
        brief(QStringLiteral("粗基准"), abi::ToolStatus::Skipped, true, 0),   // 停用
        brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12400),
    };
    SUBCASE("整条") {
        const FlowFooter f = flowRunFooter(okRun(vecNodes, 38200, true), QString());
        CHECK(f.strText == QStringLiteral("本地试跑 OK · 2 个节点 · 38.2 ms"));
        CHECK(f.tone == ResultTone::Ok);
        CHECK(flowRunFooter(okRun(vecNodes, 38200, false), QString()).tone == ResultTone::Ng);
    }
    SUBCASE("运行到此：判定节点可能没跑到，不写 OK/NG") {
        const FlowFooter f = flowRunFooter(okRun(vecNodes, 29700, true), QStringLiteral("卡尺"));
        CHECK(f.strText == QStringLiteral("本地试跑到「卡尺」· 2 个节点 · 29.7 ms"));
        CHECK_FALSE(f.strText.contains(QStringLiteral("OK")));
        CHECK(f.tone == ResultTone::Dim);
    }
    SUBCASE("单跑") {
        const FlowFooter f = flowRunFooter(okRun(vecNodes, 12600, true, QStringLiteral("卡尺")), QStringLiteral("卡尺"));
        CHECK(f.strText == QStringLiteral("本地只跑了「卡尺」· 12.6 ms（上游沿用上轮）"));
    }
    SUBCASE("没跑成：不写") {
        LocalRunResult res;
        res.bOk = false;
        CHECK(flowRunFooter(res, QString()).strText.isEmpty());
    }
    SUBCASE("③ P3：常驻这一行带上通信小结（提示区 5 秒就清，这里是唯一常驻的「这一轮拦下 / 发出了几条」）") {
        LocalRunResult res = okRun(vecNodes, 38200, true);
        TrialOutput w;   // 拦下的写
        w.kind = TrialOutput::Kind::WriteWords;
        TrialOutput s;   // 真发的发
        s.kind = TrialOutput::Kind::SendBytes;
        s.bLive = true;
        res.outputs << w << s;
        CHECK(flowRunFooter(res, QString()).strText
              == QStringLiteral("本地试跑 OK · 2 个节点 · 38.2 ms · 拦下 1 条输出（未发送）、已发出 1 条（真发）"));
        CHECK(flowRunFooter(res, QStringLiteral("卡尺")).strText.endsWith(QStringLiteral(" · 拦下 1 条输出（未发送）、已发出 1 条（真发）")));
    }
}

// 20260928 ZJH ⑤b P4（R14）：逐个的胶囊带个数与第一个不合格（与清单、卡片逐字一致）；单跑区内目标写「区内上游按个重跑」；
// 只跑了第 k 个写「只跑了 #k」、不再带「1 个」「NG（#k）」；底栏同一口径；照引擎真做的（report.nOnlyInstance）说
TEST_CASE("⑤b P4 底栏: 逐个的带个数与 #k；单跑区内目标「区内上游按个重跑」；只跑第 k 个「只跑了 #k」") {
    vision::NodeBrief bSrc = brief(QStringLiteral("形状匹配"), abi::ToolStatus::Skipped, true, 0);
    vision::NodeBrief bCal = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, false, 72000);
    bCal.nInstances = 6;
    bCal.nFirstNg = 2;
    SUBCASE("单跑区内目标：区内上游按个重跑") {
        const LocalRunResult res = okRun({bSrc, bCal}, 72500, false, QStringLiteral("卡尺"));
        CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」· 72.5 ms（区内上游按个重跑）"));
    }
    SUBCASE("只跑了第 3 个：「只跑了 #3」，不带个数与序号") {
        vision::NodeBrief bOne = bCal;
        bOne.nInstances = 1;
        bOne.nUs = 12000;
        LocalRunResult res = okRun({bSrc, bOne}, 12500, false, QStringLiteral("卡尺"));
        res.report.nOnlyInstance = 2;
        CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」的 #3 · 12.5 ms"));
    }
    SUBCASE("不在区里的单跑：照旧「上游沿用上轮」") {
        vision::NodeBrief bPlain = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12400);
        const LocalRunResult res = okRun({bSrc, bPlain}, 12600, true, QStringLiteral("卡尺"));
        CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」· 12.6 ms（上游沿用上轮）"));
    }
}

// 20260928 ZJH ⑤b P4（R14）：节点设置窗口「看第几个」——选项 1 起、不合格的标 NG（占位不算）；缺省看第一个不合格的，
// 用户亲手选过且还在范围里就照旧（整条跑回来不把人拽走），越界 / 没选过退回缺省
TEST_CASE("⑤b P4 看第几个: 选项 1 起、不合格标 NG；缺省第一个不合格的，亲手选的照旧") {
    const QVariantList lstOks = {true, QVariant(), false, false};   // #2 是占位（这一轮没跑），#3、#4 不合格
    CHECK(instanceChoiceLabels(4, lstOks) == QStringList{QStringLiteral("看 #1"), QStringLiteral("看 #2"), QStringLiteral("看 #3 · NG"),
                                                         QStringLiteral("看 #4 · NG")});
    CHECK(instanceChoiceLabels(2, {}) == QStringList{QStringLiteral("看 #1"), QStringLiteral("看 #2")});   // 不写 ok 的节点：没有结论
    CHECK(instanceChoiceLabels(0, lstOks).isEmpty());                                                        // 一个都没有：收起
    CHECK(instanceChoiceDefault(4, lstOks, -1) == 2);   // 第一个不合格的（占位不算）
    CHECK(instanceChoiceDefault(4, lstOks, 1) == 1);    // 亲手选的：照旧
    CHECK(instanceChoiceDefault(4, lstOks, 7) == 2);    // 亲手选的这回没有了：退回缺省
    CHECK(instanceChoiceDefault(3, {true, true, true}, -1) == 0);   // 都合格：#1
    CHECK(instanceChoiceDefault(0, lstOks, 1) == -1);   // 没有可选的
}

// 20260928 ZJH ⑤b P5a（R9）：固定穴位模式——胶囊与底栏写「3 号穴」；「看第几个」写「看 3 号穴」、空穴标「· 空」（优先于 NG），缺省不落在空穴上
TEST_CASE("⑤b P5a 底栏与看第几个: 穴位模式写「k 号穴」、空穴标「空」、缺省跳过空穴") {
    vision::NodeBrief bSrc = brief(QStringLiteral("形状匹配"), abi::ToolStatus::Skipped, true, 0);
    vision::NodeBrief bOne = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12000);
    bOne.nInstances = 1;
    bOne.bCavity = true;
    LocalRunResult res = okRun({bSrc, bOne}, 12500, true, QStringLiteral("卡尺"));
    res.report.nOnlyInstance = 2;
    CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」的 3 号穴 · 12.5 ms"));
    const QVariantList lstFilled = {false, true, true, true};   // 1 号穴空
    const QVariantList lstOks = {QVariant(), true, false, true};
    CHECK(instanceChoiceLabels(4, lstOks, true, lstFilled) == QStringList{QStringLiteral("看 1 号穴 · 空"), QStringLiteral("看 2 号穴"),
                                                                          QStringLiteral("看 3 号穴 · NG"), QStringLiteral("看 4 号穴")});
    CHECK(instanceChoiceDefault(4, lstOks, -1, lstFilled) == 2);                          // 第一个不合格的
    CHECK(instanceChoiceDefault(4, {QVariant(), true, true, true}, -1, lstFilled) == 1);  // 都合格：第一个有料的，不落在空的 1 号穴
}
