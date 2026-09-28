// 20260925 ZJH A6：节点设置窗口「本节点」胶囊与流程清单底部合计的措辞与口径。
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

TEST_CASE("A6 本节点胶囊: 整条 / 到此 / 单跑三种写法，状态与耗时出自同一条记录") {
    const QVector<vision::NodeBrief> vecNodes = {
        brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true, 17300),
        brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12400),
        brief(QStringLiteral("判定"), abi::ToolStatus::Ok, false, 100),
    };
    SUBCASE("整条试跑：「｜ 整条 总耗时」") {
        const NodePill p = nodeRunPill(okRun(vecNodes, 38100, false), QStringLiteral("卡尺"), QString(), true);
        CHECK(p.strText == QStringLiteral("本节点 OK · 12.4 ms ｜ 整条 38.1 ms"));
        CHECK(p.tone == ResultTone::Ok);   // 本节点自己合格；整条 NG 是判定节点的事，不染本节点
    }
    SUBCASE("运行到此：「｜ 到此 总耗时」") {
        const NodePill p = nodeRunPill(okRun(vecNodes, 29700, true), QStringLiteral("卡尺"), QStringLiteral("卡尺"), true);
        CHECK(p.strText == QStringLiteral("本节点 OK · 12.4 ms ｜ 到此 29.7 ms"));
    }
    SUBCASE("改参后的自动单跑：总耗时≈本节点耗时，不能写「到此」") {
        const QVector<vision::NodeBrief> vecSingle = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Skipped, true, 0),
            brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12400),
        };
        const NodePill p = nodeRunPill(okRun(vecSingle, 12600, true, QStringLiteral("卡尺")), QStringLiteral("卡尺"),
                                       QStringLiteral("卡尺"), true);
        CHECK(p.strText == QStringLiteral("本节点 OK · 12.4 ms（上游沿用上轮）"));
        CHECK_FALSE(p.strText.contains(QStringLiteral("到此")));
    }
    SUBCASE("本节点判 NG：红档，悬停提示带本节点自己的原因") {
        const QVector<vision::NodeBrief> vecNg = {
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::NotFound, false, 5000, QStringLiteral("上游的原因")),
            brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, false, 3000, QStringLiteral("距离超上限")),
        };
        const NodePill p = nodeRunPill(okRun(vecNg, 9000, false), QStringLiteral("卡尺"), QString(), true);
        CHECK(p.strText.startsWith(QStringLiteral("本节点 NG · 3.0 ms")));
        CHECK(p.tone == ResultTone::Ng);
        CHECK(p.strTip.contains(QStringLiteral("距离超上限")));
        CHECK_FALSE(p.strTip.contains(QStringLiteral("上游的原因")));   // 不用 firstAbnormalText：那会指到上游
    }
}

TEST_CASE("A6 本节点胶囊: 停用不写 OK、没跑成写出错、没有本节点记录写未运行") {
    SUBCASE("停用：简报是 Skipped 且 bOk 为真，只看 bOk 会显示成绿色 OK") {
        const QVector<vision::NodeBrief> vecNodes = {brief(QStringLiteral("卡尺"), abi::ToolStatus::Skipped, true, 0)};
        const NodePill p = nodeRunPill(okRun(vecNodes, 20000, true), QStringLiteral("卡尺"), QString(), false);
        CHECK(p.strText == QStringLiteral("本节点 已停用"));
        CHECK(p.tone == ResultTone::Dim);
        CHECK_FALSE(p.strText.contains(QStringLiteral("ms")));   // 一次都没跑，不写「0.0 ms」
    }
    SUBCASE("整次没跑成：写「出错」，原因取 result.strError（此时没有任何节点摘要）") {
        LocalRunResult res;
        res.bOk = false;
        res.strError = QStringLiteral("形状匹配：未训练");
        const NodePill p = nodeRunPill(res, QStringLiteral("卡尺"), QString(), true);
        CHECK(p.strText == QStringLiteral("本节点 出错"));
        CHECK(p.strTip == QStringLiteral("形状匹配：未训练"));
        CHECK(p.tone == ResultTone::Ng);
    }
    SUBCASE("这一轮没有本节点的记录") {
        const NodePill p = nodeRunPill(okRun({}, 1000, true), QStringLiteral("卡尺"), QString(), true);
        CHECK(p.strText == QStringLiteral("本节点 未运行"));
    }
}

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
TEST_CASE("⑤b P4 胶囊与底栏: 逐个的带个数与 #k；单跑区内目标「区内上游按个重跑」；只跑第 k 个「只跑了 #k」") {
    vision::NodeBrief bSrc = brief(QStringLiteral("形状匹配"), abi::ToolStatus::Skipped, true, 0);
    vision::NodeBrief bCal = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, false, 72000);
    bCal.nInstances = 6;
    bCal.nFirstNg = 2;
    SUBCASE("整条：「NG（#3） · 6 个 · 72.0 ms ｜ 整条」") {
        vision::NodeBrief bSrcRan = brief(QStringLiteral("形状匹配"), abi::ToolStatus::Ok, true, 8000);
        const NodePill p = nodeRunPill(okRun({bSrcRan, bCal}, 80000, false), QStringLiteral("卡尺"), QString(), true);
        CHECK(p.strText == QStringLiteral("本节点 NG（#3） · 6 个 · 72.0 ms ｜ 整条 80.0 ms"));
        CHECK(p.tone == ResultTone::Ng);
    }
    SUBCASE("单跑区内目标：区内上游按个重跑") {
        const LocalRunResult res = okRun({bSrc, bCal}, 72500, false, QStringLiteral("卡尺"));
        const NodePill p = nodeRunPill(res, QStringLiteral("卡尺"), QStringLiteral("卡尺"), true);
        CHECK(p.strText == QStringLiteral("本节点 NG（#3） · 6 个 · 72.0 ms（区内上游按个重跑）"));
        CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」· 72.5 ms（区内上游按个重跑）"));
    }
    SUBCASE("只跑了第 3 个：「只跑了 #3」，不带个数与序号") {
        vision::NodeBrief bOne = bCal;
        bOne.nInstances = 1;
        bOne.nUs = 12000;
        LocalRunResult res = okRun({bSrc, bOne}, 12500, false, QStringLiteral("卡尺"));
        res.report.nOnlyInstance = 2;
        const NodePill p = nodeRunPill(res, QStringLiteral("卡尺"), QStringLiteral("卡尺"), true);
        CHECK(p.strText == QStringLiteral("本节点 NG · 12.0 ms（只跑了 #3）"));
        CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」的 #3 · 12.5 ms"));
    }
    SUBCASE("不在区里的单跑：照旧「上游沿用上轮」") {
        vision::NodeBrief bPlain = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12400);
        const LocalRunResult res = okRun({bSrc, bPlain}, 12600, true, QStringLiteral("卡尺"));
        CHECK(nodeRunPill(res, QStringLiteral("卡尺"), QStringLiteral("卡尺"), true).strText == QStringLiteral("本节点 OK · 12.4 ms（上游沿用上轮）"));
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
TEST_CASE("⑤b P5a 胶囊与看第几个: 穴位模式写「k 号穴」、空穴标「空」、缺省跳过空穴") {
    vision::NodeBrief bSrc = brief(QStringLiteral("形状匹配"), abi::ToolStatus::Skipped, true, 0);
    vision::NodeBrief bOne = brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true, 12000);
    bOne.nInstances = 1;
    bOne.bCavity = true;
    LocalRunResult res = okRun({bSrc, bOne}, 12500, true, QStringLiteral("卡尺"));
    res.report.nOnlyInstance = 2;
    CHECK(nodeRunPill(res, QStringLiteral("卡尺"), QStringLiteral("卡尺"), true).strText == QStringLiteral("本节点 OK · 12.0 ms（只跑了 3 号穴）"));
    CHECK(flowRunFooter(res, QString()).strText == QStringLiteral("本地只跑了「卡尺」的 3 号穴 · 12.5 ms"));
    const QVariantList lstFilled = {false, true, true, true};   // 1 号穴空
    const QVariantList lstOks = {QVariant(), true, false, true};
    CHECK(instanceChoiceLabels(4, lstOks, true, lstFilled) == QStringList{QStringLiteral("看 1 号穴 · 空"), QStringLiteral("看 2 号穴"),
                                                                          QStringLiteral("看 3 号穴 · NG"), QStringLiteral("看 4 号穴")});
    CHECK(instanceChoiceDefault(4, lstOks, -1, lstFilled) == 2);                          // 第一个不合格的
    CHECK(instanceChoiceDefault(4, {QVariant(), true, true, true}, -1, lstFilled) == 1);  // 都合格：第一个有料的，不落在空的 1 号穴
}
