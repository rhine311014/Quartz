// 20260925 ZJH A5b：**停用的节点不是故障**（阿丘对照时挖出、已核代码坐实）。
//
// 事故原貌：引擎给停用节点记 Skipped，并写一句 strErr「已停用（未运行）」（FlowEngine::run 的停用分支）；
// nodeErrorsOf 只看 strError 非空，于是检查项表（CheckItemRows.cpp 的 nodeErrorRows）把它画成**红底「失败」行**。
// 用户的方案常年停着 7 个节点 ⇒ 生产屏上**每一帧挂 7 行红色失败**，而同一时刻判定块是绿色 OK。
// 操作员会被训练成无视红行——那比没有报警更危险：真出故障的那一行混在里面没人看。
//
// 这是同一个病的第三处：09-23 修过 HeadlessRunner 把 Skipped 算进 notOk，09-23 又碰到 FlowEngine 的 `!= Ok`
// 一刀切。项目的既定口径在 buildDisplayPack（DisplayPack.cpp）——`Ok || Skipped` 算通过。这一组把界面这一侧钉在同一口径上
#include <doctest/doctest.h>

#include "DisabledNodes.h"
#include "NodeErrors.h"
#include "RailBar.h"
#include "Solution.h"

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
// 20260927 ZJH ④：加跳过原因参数。跳过的节点照真实打包口径给 bOk=true（DisplayPack.cpp：Ok || Skipped 算通过，
// 只有引擎写了 ok=false 的才是假）——原先这里对跳过节点一律给缺省 false，而 ④ 起「跳过且不合格」有了意义（J1 / J3 出行）
NodeBrief brief(const QString& strNode, abi::ToolStatus st, const QString& strErr, qint64 nUs = 0, bool bOk = false,
                SkipReason reason = SkipReason::None) {
    NodeBrief nb;
    nb.strNode = strNode;
    nb.status = st;
    nb.strError = strErr;
    nb.nUs = nUs;
    nb.bOk = bOk;
    nb.skipReason = reason;
    return nb;
}
}   // namespace

TEST_CASE("A5b 失败表: 停用与「本轮只跑别的」都不是失败，真故障照报") {
    DisplayPack pack;
    pack.nodes = {
        brief(QStringLiteral("上边"), abi::ToolStatus::Skipped, QStringLiteral("已停用（未运行）"), 0, true, SkipReason::Disabled),           // 事故那一行
        brief(QStringLiteral("左边"), abi::ToolStatus::Skipped, QStringLiteral("本轮只跑「角点」，未运行"), 0, true, SkipReason::OnlyOther),  // 单节点运行
        brief(QStringLiteral("找圆"), abi::ToolStatus::BadInput, QStringLiteral("没有输入图")),
        brief(QStringLiteral("卡尺"), abi::ToolStatus::Failed, QStringLiteral("HALCON 异常")),
        brief(QStringLiteral("判定"), abi::ToolStatus::Timeout, QStringLiteral("截止已过")),
        brief(QStringLiteral("匹配"), abi::ToolStatus::Ok, QString(), 1200, true),
    };
    const QVector<NodeError> vecErr = nodeErrorsOf(&pack);
    QStringList lstNames;
    for (const NodeError& e : vecErr) lstNames << e.strNode;
    CHECK_FALSE(lstNames.contains(QStringLiteral("上边")));   // 停用：用户的处置，不是故障
    CHECK_FALSE(lstNames.contains(QStringLiteral("左边")));   // 没跑到它是因为这轮只跑别的
    CHECK(lstNames.contains(QStringLiteral("找圆")));
    CHECK(lstNames.contains(QStringLiteral("卡尺")));
    CHECK(lstNames.contains(QStringLiteral("判定")));          // 超时是真问题（截止已过），照报
    CHECK_FALSE(lstNames.contains(QStringLiteral("匹配")));
    CHECK(vecErr.size() == 3);
    for (const NodeError& e : vecErr) CHECK_FALSE(e.bNotJudged);   // 这三行都是真失败，判定列写「失败」
}

// 20260927 ZJH ④ J1：停用的判定被引擎判了不合格（写 ok=false，打包成 bOk=false）——它就是本件 NG 的原因，必须出行，
// 而且判定列写「未判」不写「失败」；同一个跳过节点要是 bOk=true（普通停用）照旧不出行
TEST_CASE("④ 失败表: 停用的判定出一行「未判」，普通停用照旧不出行") {
    DisplayPack pack;
    pack.nodes = {
        brief(QStringLiteral("判定"), abi::ToolStatus::Skipped, QStringLiteral("判定已停用——停用判定时工位每件判不合格"), 0, false,
              SkipReason::Disabled),
        brief(QStringLiteral("上边"), abi::ToolStatus::Skipped, QStringLiteral("已停用（未运行）"), 0, true, SkipReason::Disabled),
        brief(QStringLiteral("静默"), abi::ToolStatus::Skipped, QString(), 0, false, SkipReason::Disabled),   // 没原因串：不出空行
    };
    const QVector<NodeError> vecErr = nodeErrorsOf(&pack);
    REQUIRE(vecErr.size() == 1);
    CHECK(vecErr[0].strNode == QStringLiteral("判定"));
    CHECK(vecErr[0].bNotJudged);
    const QVector<CheckItemRow> rows = nodeErrorRows(vecErr, QString(), 1);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strVerdict == QStringLiteral("未判"));
    CHECK(rows[0].strName.contains(QStringLiteral("判定已停用")));
    // 窄栏：停用的判定着红（它是 NG 的原因），普通停用照旧中性
    CHECK(railNodeText(pack.nodes[0]).contains(QStringLiteral("已停用")));
}

// 20260927 ZJH ④ 落空：条件节点跑成了（状态 Ok）却被引擎补了「落空」原因与 ok=false——判定列写「未判」；
// 条件自己跑出错（配置错）照旧写「失败」
TEST_CASE("④ 失败表: 条件落空出一行「未判」；条件跑出错照旧「失败」") {
    DisplayPack pack;
    NodeBrief fall = brief(QStringLiteral("正面门"), abi::ToolStatus::Ok, QStringLiteral("落空：「源.text」读到「侧面」，没有对应的分支"));
    fall.nGate = 2;
    NodeBrief broken = brief(QStringLiteral("反面门"), abi::ToolStatus::ConfigError, QStringLiteral("没选条件源"));
    broken.nGate = 0;   // 出错的条件没写出 branch
    pack.nodes = {fall, broken};
    const QVector<NodeError> vecErr = nodeErrorsOf(&pack);
    REQUIRE(vecErr.size() == 2);
    CHECK(vecErr[0].bNotJudged);
    CHECK_FALSE(vecErr[1].bNotJudged);
}

TEST_CASE("A5b 工位节点栏: 停用的节点写「已停用」，不写一个假的 0.0 ms") {
    // 20260925 ZJH 原先停用与「跑了 0.0 ms」在生产态长得一模一样，看不出这个节点其实没在检查
    // 20260927 ZJH ④：判据改用跳过原因（不再认错误串前缀），用例照真实打包带上原因
    const QString strOff = railNodeText(brief(QStringLiteral("上边"), abi::ToolStatus::Skipped, QStringLiteral("已停用（未运行）"), 0, true,
                                              SkipReason::Disabled));
    CHECK(strOff.contains(QStringLiteral("上边")));
    CHECK(strOff.contains(QStringLiteral("已停用")));
    CHECK_FALSE(strOff.contains(QStringLiteral("ms")));
    // 20260927 ZJH ④ J1：停用的判定原因串换成了「判定已停用——…」，按原因判照样写「已停用」（按前缀判会落成「未运行」）
    const QString strJudgeOff = railNodeText(brief(QStringLiteral("判定"), abi::ToolStatus::Skipped,
                                                   QStringLiteral("判定已停用——停用判定时工位每件判不合格"), 0, false, SkipReason::Disabled));
    CHECK(strJudgeOff.contains(QStringLiteral("已停用")));

    // 「本轮只跑别的」：写「沿用上次」（④ 起与画布、清单同一份映射；原「未运行」），同样没有耗时可言
    const QString strOther = railNodeText(brief(QStringLiteral("左边"), abi::ToolStatus::Skipped, QStringLiteral("本轮只跑「角点」，未运行"), 0, true,
                                                SkipReason::OnlyOther));
    CHECK(strOther.contains(QStringLiteral("沿用上次")));
    CHECK_FALSE(strOther.contains(QStringLiteral("ms")));
    // 20260927 ZJH ④：条件没放行的那一支写「不适用」；没带原因的老简报照旧「未运行」
    CHECK(railNodeText(brief(QStringLiteral("乙"), abi::ToolStatus::Skipped, QStringLiteral("不适用：条件「反面门」没放行"), 0, true,
                             SkipReason::Branch)).contains(QStringLiteral("不适用")));
    CHECK(railNodeText(brief(QStringLiteral("老"), abi::ToolStatus::Skipped, QString(), 0, true)).contains(QStringLiteral("未运行")));
    // 20260927 ZJH ④：条件节点写结论不写耗时（中性色，落空才红）
    NodeBrief gate = brief(QStringLiteral("是反面"), abi::ToolStatus::Ok, QString(), 800, true);
    gate.nGate = 2;
    gate.strGateValue = QStringLiteral("正面");
    CHECK(railNodeText(gate) == QStringLiteral("是反面  不放行 · 正面"));

    // 正常跑完：照旧「名字  12.3 ms」
    const QString strRun = railNodeText(brief(QStringLiteral("匹配"), abi::ToolStatus::Ok, QString(), 12300, true));
    CHECK(strRun == QStringLiteral("匹配  12.3 ms"));
}

TEST_CASE("A5b 本次调机新停用: 只提醒这次新勾掉的，长期停用的不每次都响") {
    // 20260925 ZJH 用户方案常年停着 7 个节点。要是每次回生产态都把 7 个念一遍，第三次起就没人看了——
    // 真正要防的是"调机时顺手勾掉一个、忘了勾回来就开线"，所以只看**增量**
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    auto add = [&](const QString& strName, bool bEnabled) {
        FlowNode n;
        n.strName = strName;
        n.strType = QStringLiteral("Caliper");
        n.bEnabled = bEnabled;
        pDef->flow.nodes.push_back(n);
    };
    add(QStringLiteral("长期停用"), false);
    add(QStringLiteral("上边"), true);

    const QStringList lstBefore = disabledNodesOf(s);   // 进调机态那一刻
    CHECK(lstBefore.size() == 1);
    CHECK(lstBefore.first().contains(QStringLiteral("长期停用")));
    CHECK(lstBefore.first().contains(QStringLiteral("工位1")));   // 多工位时要分得清是哪个工位的

    // 调机中把「上边」勾掉
    for (FlowNode& n : pDef->flow.nodes) if (n.strName == QStringLiteral("上边")) n.bEnabled = false;
    const QStringList lstNew = newlyDisabled(lstBefore, disabledNodesOf(s));
    REQUIRE(lstNew.size() == 1);
    CHECK(lstNew.first().contains(QStringLiteral("上边")));

    // 什么都没新停：一句都不说
    CHECK(newlyDisabled(lstBefore, lstBefore).isEmpty());
    // 调机中反而**启用**了一个：也不说（那是好事，不是要防的事）
    CHECK(newlyDisabled(lstBefore, QStringList{}).isEmpty());
}

// 20260925 ZJH P1 复查 R5：底栏名单封顶——停一大片时底栏一行字不能被撑到比屏宽
TEST_CASE("R5 底栏名单: 不超过两个全念，超过念前两个再报总数") {
    CHECK(briefNames({}) == QString());
    CHECK(briefNames({QStringLiteral("工位1 · 卡尺")}) == QStringLiteral("工位1 · 卡尺"));
    CHECK(briefNames({QStringLiteral("甲"), QStringLiteral("乙")}) == QStringLiteral("甲、乙"));
    CHECK(briefNames({QStringLiteral("甲"), QStringLiteral("乙"), QStringLiteral("丙"), QStringLiteral("丁")})
          == QStringLiteral("甲、乙 等 4 个"));
    CHECK(briefNames({QStringLiteral("甲"), QStringLiteral("乙"), QStringLiteral("丙")}, 1) == QStringLiteral("甲 等 3 个"));
}

// 20260929 ZJH 一个根因一行红（先红后绿）：检查项表要分「跑成了（原因是解释）」与「真失败」、要按节点结论分「NG / 说明」——
// nodeErrorsOf 必须把节点状态与结论原样带过去；原先只带名字与原因，表里只能一律画成红底「失败」
TEST_CASE("一个根因一行红: nodeErrorsOf 带上节点状态与结论") {
    DisplayPack pack;
    pack.nodes = {
        brief(QStringLiteral("找件"), abi::ToolStatus::Ok, QStringLiteral("未找到（minScore=0.5）"), 900, false),                   // 跑成了、判不合格
        brief(QStringLiteral("匹配"), abi::ToolStatus::Ok, QStringLiteral("穴位容差 150 大于相邻穴间距的一半，按 120 算"), 900, true),   // 跑成了、合格只带提示
        brief(QStringLiteral("卡尺"), abi::ToolStatus::NotFound, QStringLiteral("量不到边对（threshold=20）"), 300, false),
        brief(QStringLiteral("找圆"), abi::ToolStatus::BadInput, QStringLiteral("没有输入图")),
    };
    const QVector<NodeError> vecErr = nodeErrorsOf(&pack);
    REQUIRE(vecErr.size() == 4);
    CHECK(vecErr[0].status == abi::ToolStatus::Ok);
    CHECK_FALSE(vecErr[0].bNodeOk);
    CHECK(vecErr[1].status == abi::ToolStatus::Ok);
    CHECK(vecErr[1].bNodeOk);
    CHECK(vecErr[2].status == abi::ToolStatus::NotFound);
    CHECK(vecErr[3].status == abi::ToolStatus::BadInput);
}
