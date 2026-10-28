// 20261007 ZJH BetterVision 对位复刻 P2-5b：对位界面其余 P2 条目的纯逻辑用例（不含 QWidget，测试进程里直接跑）。
//
//   · 就地手动选点队列（AlignManualPickQueue）：先到先摆、确认要先点、放弃、引擎撤销不回答、**倒计时到期出队并回答放弃**（不留悬空的提示条，
//     排在后面的也在走表）、全部放弃；
//   · 虚拟对象示教页的前置校验（AlignTeachFlow，BV CDlgCalcuVirtualObject 的几道闸）；
//   · FCPI 切显示工位（AlignDisplaySwitch，UI-14：0 = 全部、k = 第 k 个 BV 工位、同值不重复、越界不切）；
//   · μm 显示（AlignFieldSpec，07 §8.4 / R-39 / UI-17 与 Q9 三个缺陷的修正口径）与新加的结构字段。
#include <doctest/doctest.h>

#include "AlignDisplaySwitch.h"   // 被测：FCPI 切显示
#include "AlignFieldSpec.h"       // 被测：μm 显示换算、字段表
#include "AlignManualPick.h"      // 被测：就地手动选点队列
#include "AlignTeachFlow.h"       // 被测：虚拟对象示教前置校验

#include <QJsonArray>      // 构造 align 段
#include <QJsonDocument>   // 字面量 JSON
#include <string>          // INFO 打印

using namespace quartz::ui;

namespace {

// 20261007 ZJH 一次手动选点请求（工位 WS0、位置 nPos、上限 nTimeoutMs）
AlignManualPickPrompt prompt(quint64 nId, int nPos, int nTimeoutMs) {
    AlignManualPickPrompt p;                       // 20261007 ZJH 请求
    p.nId = nId;                                   // 20261007 ZJH 界面号
    p.strWorkstation = QStringLiteral("WS0");      // 20261007 ZJH BV 工位
    p.nPosition = nPos;                            // 20261007 ZJH 位置
    p.strStation = QStringLiteral("WS0-位置%1").arg(nPos + 1);   // 20261007 ZJH 位置工位  // i18n: skip
    p.nProduct = 1;                                // 20261007 ZJH 品种 2
    p.nTimeoutMs = nTimeoutMs;                     // 20261007 ZJH 上限
    return p;                                      // 20261007 ZJH 交回
}

// 20261007 ZJH 不分离 2 位置、引擎在跑、品种开了虚拟对象、两个位置都映射了对象与虚拟对象节点（各道闸都过的基线）
AlignTeachContext teachBase() {
    AlignTeachContext c;                    // 20261007 ZJH 上下文
    c.bEngineRunning = true;                // 20261007 ZJH 引擎在跑
    c.nPositionNum = 2;                     // 20261007 ZJH 2 位置
    c.bProductKnown = true;                 // 20261007 ZJH 品种已知
    c.bProductVirtual = true;               // 20261007 ZJH 开了虚拟对象
    c.vecObjectNode = {true, true};         // 20261007 ZJH 对象节点
    c.vecVirtualNode = {true, true};        // 20261007 ZJH 虚拟对象节点
    c.vecObjectOk = {true, true};           // 20261007 ZJH 对象都搜到
    c.vecVirtualOk = {true, true};          // 20261007 ZJH 虚拟对象都搜到
    return c;                               // 20261007 ZJH 交回
}

// 20261007 ZJH 三个 BV 工位的 align 段（WS0：位置 1、2 → A1、A2；WS1：位置 2 → B2、位置 1 → B1（乱序）；WS2：没映射工位）
QJsonObject alignThree() {
    return QJsonDocument::fromJson(R"({
        "workstations": [
            { "name": "WS0", "displayName": "预对位", "positions": [ { "index": 0, "station": "A1" }, { "index": 1, "station": "A2" } ] },
            { "name": "WS1", "positions": [ { "index": 1, "station": "B2" }, { "index": 0, "station": "B1" } ] },
            { "name": "WS2", "positions": [ { "index": 0 } ] }
        ] })").object();
}

}  // namespace

// ============================================================================
// 20261007 ZJH 就地手动选点
// ============================================================================

TEST_CASE("P2-5b S-HSK-12 UI-36 就地手动选点队列：先到先摆；没点不能确认；点了确认交出原图坐标与帧图幅并出队；放弃交出「没选」；引擎撤销不回答") {
    AlignManualPickQueue q;
    q.push(prompt(7, 0, 60000), 1000);          // 20261007 ZJH 先到
    q.push(prompt(8, 1, 60000), 1500);          // 20261007 ZJH 后到
    q.push(prompt(7, 0, 60000), 1600);          // 20261007 ZJH 同号重复：忽略
    REQUIRE(q.hasCurrent());
    CHECK(q.size() == 2);
    CHECK(q.current()->nId == 7);               // 20261007 ZJH 先到先摆
    AlignManualPickAnswer a;
    CHECK_FALSE(q.confirm(&a));                 // 20261007 ZJH 没点：确认不了
    REQUIRE(q.setPoint(321.5, 654.25, 2448, 2048));
    CHECK(q.hasPoint());
    REQUIRE(q.setPoint(300.0, 600.0, 2448, 2048));   // 20261007 ZJH 可再点改
    REQUIRE(q.confirm(&a));
    CHECK(a.nId == 7);
    CHECK(a.bPicked);
    CHECK(a.dX == 300.0);
    CHECK(a.dY == 600.0);
    CHECK(a.nFrameWidth == 2448);
    CHECK(a.nFrameHeight == 2048);
    REQUIRE(q.hasCurrent());
    CHECK(q.current()->nId == 8);               // 20261007 ZJH 下一个顶上
    CHECK_FALSE(q.hasPoint());                  // 20261007 ZJH 新的队头没点过
    REQUIRE(q.abandon(&a));
    CHECK(a.nId == 8);
    CHECK_FALSE(a.bPicked);
    CHECK_FALSE(q.hasCurrent());
    // 20261007 ZJH 引擎撤销：不在队头的撤了报假、队头报真；都不回答
    q.push(prompt(9, 0, 60000), 0);
    q.push(prompt(10, 1, 60000), 0);
    CHECK_FALSE(q.withdraw(10));
    CHECK(q.withdraw(9));
    CHECK_FALSE(q.hasCurrent());
    CHECK_FALSE(q.withdraw(99));                // 20261007 ZJH 不在队里
}

TEST_CASE("P2-5b QU-10 就地手动选点倒计时：从到达算起、排在后面的也在走表；到期的全部出队并交回「放弃」——不留悬空的提示条") {
    AlignManualPickQueue q;
    q.push(prompt(1, 0, 60000), 0);             // 20261007 ZJH 0 ms 到、上限 60 s
    q.push(prompt(2, 1, 20000), 10000);         // 20261007 ZJH 10 s 到、上限 20 s（30 s 到期）
    CHECK(q.remainingMs(1000) == 59000);
    CHECK(alignManualPickRemainText(59000) == QStringLiteral("剩 59 s"));
    CHECK(alignManualPickRemainText(200) == QStringLiteral("剩 1 s"));    // 20261007 ZJH 向上取整：还有 0.2 s 显示 1 s
    CHECK(alignManualPickRemainText(-5) == QStringLiteral("剩 0 s"));     // 20261007 ZJH 不显示负数
    CHECK(q.expire(29999).isEmpty());           // 20261007 ZJH 都没到期
    // 20261007 ZJH 30 s：排在后面的 2 号先到期（队头 1 号还没到）——出队并回答放弃，队头不变
    const QVector<AlignManualPickAnswer> v30 = q.expire(30000);
    REQUIRE(v30.size() == 1);
    CHECK(v30[0].nId == 2);
    CHECK_FALSE(v30[0].bPicked);
    REQUIRE(q.hasCurrent());
    CHECK(q.current()->nId == 1);
    // 20261007 ZJH 60 s：队头到期，点过也一样按放弃（没确认就是没选）
    REQUIRE(q.setPoint(1, 2, 10, 10));
    const QVector<AlignManualPickAnswer> v60 = q.expire(60000);
    REQUIRE(v60.size() == 1);
    CHECK(v60[0].nId == 1);
    CHECK_FALSE(v60[0].bPicked);
    CHECK_FALSE(q.hasCurrent());                // 20261007 ZJH 队空：提示条收起
    CHECK(q.remainingMs(70000) == 0);
    // 20261007 ZJH 关窗：全部放弃
    q.push(prompt(3, 0, 60000), 0);
    q.push(prompt(4, 1, 60000), 0);
    const QVector<AlignManualPickAnswer> vAll = q.abandonAll();
    REQUIRE(vAll.size() == 2);
    CHECK_FALSE(vAll[0].bPicked);
    CHECK_FALSE(q.hasCurrent());
}

TEST_CASE("P2-5b UI-36 就地手动选点提示条标题：工位、位置（1 起）、目标 / 对象、品种（1 起）") {
    AlignManualPickPrompt p = prompt(1, 0, 60000);
    CHECK(alignManualPickTitle(p) == QStringLiteral("手动选点 · WS0 位置 1 目标（品种 2）"));
    p.nMarkType = 1;
    p.nProduct = -1;
    CHECK(alignManualPickTitle(p) == QStringLiteral("手动选点 · WS0 位置 1 对象"));
}

// ============================================================================
// 20261007 ZJH 虚拟对象示教
// ============================================================================

TEST_CASE("P2-5b 08 §4.4.2 UI-34 虚拟对象示教前置校验（BV CDlgCalcuVirtualObject）：引擎没跑 / 品种没开虚拟对象一律拒；搜索要映射节点；"
          "计算要对象与（在线模式下）虚拟对象都搜到；手动输入只不分离 2 位置、手动时不搜虚拟对象；保存要先算") {
    const AlignTeachContext base = teachBase();
    // 20261007 ZJH 基线：五步都放行
    CHECK(alignTeachBlockReason(base, AlignTeachStep::SnapObject, 0, false).isEmpty());
    CHECK(alignTeachBlockReason(base, AlignTeachStep::SnapVirtual, 1, false).isEmpty());
    CHECK(alignTeachBlockReason(base, AlignTeachStep::Compute, 0, false).isEmpty());
    CHECK(alignTeachBlockReason(base, AlignTeachStep::ComputeManual, 0, true).isEmpty());
    {
        AlignTeachContext c = base;
        c.bHasOffsets = true;                   // 20261007 ZJH 算过
        CHECK(alignTeachBlockReason(c, AlignTeachStep::Save, 0, false).isEmpty());
    }
    CHECK(alignTeachBlockReason(base, AlignTeachStep::Save, 0, false).contains(QStringLiteral("先计算")));   // 20261007 ZJH 没算不能存
    {
        AlignTeachContext c = base;
        c.bEngineRunning = false;               // 20261007 ZJH 引擎没跑
        CHECK(alignTeachBlockReason(c, AlignTeachStep::SnapObject, 0, false).contains(QStringLiteral("没在运行")));
    }
    {
        AlignTeachContext c = base;
        c.bProductVirtual = false;              // 20261007 ZJH 品种没开（BV 运行页不显示按钮）
        const QString s = alignTeachBlockReason(c, AlignTeachStep::Compute, 0, false);
        CHECK(s.contains(QStringLiteral("没有开启虚拟对象")));
    }
    {
        AlignTeachContext c = base;
        c.vecVirtualNode = {true, false};       // 20261007 ZJH 位置 2 没映射虚拟对象节点
        CHECK(alignTeachBlockReason(c, AlignTeachStep::SnapVirtual, 1, false).contains(QStringLiteral("位置 2")));
        CHECK(alignTeachBlockReason(c, AlignTeachStep::SnapVirtual, 0, false).isEmpty());
        c.vecObjectNode = {false, true};        // 20261007 ZJH 位置 1 没映射对象节点
        CHECK(alignTeachBlockReason(c, AlignTeachStep::SnapObject, 0, false).contains(QStringLiteral("对象 Mark")));
    }
    {
        AlignTeachContext c = base;
        c.vecObjectOk = {true, false};          // 20261007 ZJH 对象位置 2 没搜到
        CHECK(alignTeachBlockReason(c, AlignTeachStep::Compute, 0, false).contains(QStringLiteral("对象位置 2")));
        CHECK(alignTeachBlockReason(c, AlignTeachStep::ComputeManual, 0, true).contains(QStringLiteral("对象位置 2")));   // 20261007 ZJH 手动也要对象
        c.vecObjectOk = {true, true};
        c.vecVirtualOk = {false, true};         // 20261007 ZJH 虚拟对象位置 1 没搜到
        CHECK(alignTeachBlockReason(c, AlignTeachStep::Compute, 0, false).contains(QStringLiteral("虚拟对象位置 1")));
        CHECK(alignTeachBlockReason(c, AlignTeachStep::ComputeManual, 0, true).isEmpty());   // 20261007 ZJH 手动不看虚拟对象
    }
    // 20261007 ZJH 手动输入：只不分离 2 位置；手动模式下不搜虚拟对象（BV 两个按钮禁用）
    CHECK(alignTeachBlockReason(base, AlignTeachStep::SnapVirtual, 0, true).contains(QStringLiteral("手动")));
    {
        AlignTeachContext c = base;
        c.nPositionNum = 4;                     // 20261007 ZJH 分离 4 位置
        c.bSeparate = true;
        CHECK(alignTeachBlockReason(c, AlignTeachStep::ComputeManual, 0, true).contains(QStringLiteral("2 位置")));
    }
    CHECK(alignTeachPositionCount(4, true) == 2);    // 20261007 ZJH 分离只用对象侧
    CHECK(alignTeachPositionCount(2, false) == 2);
    CHECK(alignTeachManualAllowed(2, false));
    CHECK_FALSE(alignTeachManualAllowed(4, true));
    CHECK(alignTeachStepText(AlignTeachStep::SnapVirtual, 1) == QStringLiteral("搜虚拟对象位置 2"));
}

// ============================================================================
// 20261007 ZJH FCPI 切显示工位
// ============================================================================

TEST_CASE("P2-5b UI-14 S-CMD-17 FCPI 切显示：0 = 全部、k = 第 k 个 BV 工位的位置工位（按位置号）；同值不重复切；越界与没有位置工位的不切；「显示全部」回 0") {
    const QJsonObject align = alignThree();
    AlignDisplaySwitch sw;
    QStringList lst;
    QString strTitle;
    CHECK_FALSE(sw.decide(align, 0, &lst, &strTitle));          // 20261007 ZJH 起来就是全部：0 不重复切
    REQUIRE(sw.decide(align, 2, &lst, &strTitle));              // 20261007 ZJH 第 2 个 BV 工位
    CHECK(lst == QStringList{QStringLiteral("B1"), QStringLiteral("B2")});   // 20261007 ZJH 按位置号排
    CHECK(strTitle == QStringLiteral("WS1"));
    CHECK(sw.last() == 2);
    CHECK_FALSE(sw.decide(align, 2, &lst, &strTitle));          // 20261007 ZJH 同值不重复切
    REQUIRE(sw.decide(align, 1, &lst, &strTitle));
    CHECK(lst == QStringList{QStringLiteral("A1"), QStringLiteral("A2")});
    CHECK(strTitle == QStringLiteral("WS0 预对位"));
    CHECK_FALSE(sw.decide(align, 4, &lst, &strTitle));          // 20261007 ZJH 越界（只有 3 个工位）：不切、索引不变
    CHECK(sw.last() == 1);
    CHECK_FALSE(sw.decide(align, 3, &lst, &strTitle));          // 20261007 ZJH WS2 没有位置工位：切过去一片空，不切
    CHECK(sw.last() == 1);
    REQUIRE(sw.decide(align, 0, &lst, &strTitle));              // 20261007 ZJH 回全部
    CHECK(lst.isEmpty());
    CHECK(sw.last() == 0);
    REQUIRE(sw.decide(align, 1, &lst, &strTitle));
    sw.noteShowAll();                                           // 20261007 ZJH 用户点了「显示全部」
    CHECK_FALSE(sw.decide(align, 0, &lst, &strTitle));          // 20261007 ZJH PLC 再发 0：已经是全部
    CHECK(sw.decide(align, 1, &lst, &strTitle));                // 20261007 ZJH 发 1 照切
}

// ============================================================================
// 20261007 ZJH μm 显示
// ============================================================================

TEST_CASE("P2-5b UI-17 R-39 μm 显示：精度 / 基础补偿 / 补偿 1..25 的 X / Y = mm × 1000（2 位小数），θ 不换算（4 位小数），下料 / 目标固定补偿不换算；"
          "mm 模式一律原样；Q9 修正口径：存储始终 mm，所以上限判定在 mm 上（显示 500 μm 存 0.5 mm）") {
    // 20261007 ZJH 换算的路径
    CHECK(alignUmScaledPath(QStringLiteral("precision[0]")));
    CHECK(alignUmScaledPath(QStringLiteral("precision[1]")));
    CHECK(alignUmScaledPath(alignBaseOffsetPath(0)));
    CHECK(alignUmScaledPath(alignOffsetPath(AlignOffsetTable::Offset, 24, 1)));
    // 20261007 ZJH 不换算的路径（Q9 第 3 条：角度一律不 × 1000）
    CHECK_FALSE(alignUmScaledPath(QStringLiteral("precision[2]")));
    CHECK_FALSE(alignUmScaledPath(alignBaseOffsetPath(2)));
    CHECK_FALSE(alignUmScaledPath(alignOffsetPath(AlignOffsetTable::Offset, 3, 2)));
    CHECK_FALSE(alignUmScaledPath(alignOffsetPath(AlignOffsetTable::Bench, 3, 0)));
    CHECK_FALSE(alignUmScaledPath(alignOffsetPath(AlignOffsetTable::TargetFix, 3, 1)));
    CHECK_FALSE(alignUmScaledPath(QStringLiteral("targetOffset[0]")));
    // 20261007 ZJH 往返
    const QString strX = alignOffsetPath(AlignOffsetTable::Offset, 3, 0);
    CHECK(alignToDisplay(strX, 0.0125, true) == doctest::Approx(12.5));
    CHECK(alignFromDisplay(strX, 500.0, true) == doctest::Approx(0.5));     // 20261007 ZJH 显示 500 μm → 存 0.5 mm（BV 拿 500 比 1.0 mm 上限会拒，Q9 第 2 条）
    CHECK(alignToDisplay(strX, 0.0125, false) == doctest::Approx(0.0125));  // 20261007 ZJH mm 模式原样
    const QString strD = alignOffsetPath(AlignOffsetTable::Offset, 3, 2);
    CHECK(alignToDisplay(strD, 0.25, true) == doctest::Approx(0.25));       // 20261007 ZJH θ 不换算
    // 20261026 ZJH P2-c4：品种级相机表的曝光显示 µs（不看 μm 开关）、写回 ms、一位小数；别的相机列（增益）不换
    CHECK(alignShutterPath(QStringLiteral("cameras[2].shutter")));
    CHECK_FALSE(alignShutterPath(QStringLiteral("cameras[2].gain")));
    CHECK(alignToDisplay(QStringLiteral("cameras[0].shutter"), 0.5, false) == doctest::Approx(500.0));
    CHECK(alignToDisplay(QStringLiteral("cameras[0].shutter"), 0.5, true) == doctest::Approx(500.0));
    CHECK(alignFromDisplay(QStringLiteral("cameras[0].shutter"), 12.5, false) == doctest::Approx(0.0125));
    CHECK(alignDisplayDecimals(QStringLiteral("cameras[0].shutter"), false, 6) == 1);
    CHECK(alignToDisplay(QStringLiteral("cameras[0].gain"), 2.0, true) == doctest::Approx(2.0));          // 20261026 ZJH 增益不换
    CHECK(alignShutterPath(QStringLiteral("cameras[12].shutter")));                                        // 20261026 ZJH 多位下标
    CHECK_FALSE(alignShutterPath(QStringLiteral("cameras[2].shutterX")));                                  // 20261026 ZJH 两头锚定
    CHECK_FALSE(alignShutterPath(QStringLiteral("xcameras[2].shutter")));
    CHECK(alignFromDisplay(QStringLiteral("cameras[0].shutter"), 750.0, true) == doctest::Approx(0.75));   // 20261026 ZJH μm 开着也照 µs → ms
    CHECK(alignDisplayDecimals(QStringLiteral("cameras[0].shutter"), true, 6) == 1);                        // 20261026 ZJH μm 开着也是 1 位
    CHECK(alignFromDisplay(strD, 0.25, true) == doctest::Approx(0.25));
    // 20261007 ZJH 小数位
    CHECK(alignDisplayDecimals(strX, true, 6) == 2);
    CHECK(alignDisplayDecimals(strD, true, 6) == 4);
    CHECK(alignDisplayDecimals(QStringLiteral("precision[2]"), true, 6) == 4);
    CHECK(alignDisplayDecimals(strX, false, 6) == 6);                       // 20261007 ZJH mm 模式按原来的
    CHECK(alignDisplayDecimals(alignOffsetPath(AlignOffsetTable::Bench, 0, 0), true, 6) == 6);   // 20261007 ZJH 下料补偿不换
    // 20261007 ZJH 字段表：精度 X 在 μm 模式下范围 × 1000、2 位、单位 μm；精度 θ 4 位、单位不变
    AlignFieldSpec specX;
    AlignFieldSpec specD;
    for (const AlignFieldSpec& s : alignProductFieldSpecs()) {
        if (s.strPath == QStringLiteral("precision[0]")) specX = s;
        if (s.strPath == QStringLiteral("precision[2]")) specD = s;
    }
    REQUIRE(specX.strPath == QStringLiteral("precision[0]"));
    const AlignFieldSpec umX = alignFieldForDisplay(specX, true);
    CHECK(umX.nDecimals == 2);
    CHECK(umX.dMax == doctest::Approx(specX.dMax * 1000.0));
    CHECK(umX.strUnit == QStringLiteral("μm"));
    const AlignFieldSpec umD = alignFieldForDisplay(specD, true);
    CHECK(umD.nDecimals == 4);
    CHECK(umD.strUnit == specD.strUnit);
    const AlignFieldSpec mmX = alignFieldForDisplay(specX, false);
    CHECK(mmX.nDecimals == specX.nDecimals);
    CHECK(mmX.strUnit == specX.strUnit);
}

TEST_CASE("P2-5b 字段表新项：系统级 change2um（μm 显示）；工位平台选项里手动选点三项与上限（QU-10，界面可改）、D-149 修正开关 applyVirtualParamsNow（专家级）") {
    const auto fnFind = [](const QVector<AlignFieldSpec>& vec, const QString& strPath, AlignFieldSpec* pOut) {
        for (const AlignFieldSpec& s : vec) {
            if (s.strPath == strPath) {
                *pOut = s;
                return true;
            }
        }
        return false;
    };
    AlignFieldSpec s;
    CHECK(fnFind(alignSystemFieldSpecs(), QStringLiteral("change2um"), &s));
    CHECK(s.eKind == AlignFieldKind::Bool);
    const QVector<AlignFieldSpec> vecWs = alignWorkstationFieldSpecs();
    CHECK(fnFind(vecWs, QStringLiteral("options.manualAfTarSearchFail"), &s));
    CHECK(fnFind(vecWs, QStringLiteral("options.manualAfObjSearchFail"), &s));
    CHECK(fnFind(vecWs, QStringLiteral("options.setVisionManualSearchToPlc"), &s));
    REQUIRE(fnFind(vecWs, QStringLiteral("options.manualPickTimeoutMs"), &s));
    CHECK(s.eKind == AlignFieldKind::Int);
    CHECK(s.dMin == 1000.0);                     // 20261007 ZJH 与 AlignConfig 的读取范围一致（1 s .. 10 min）
    CHECK(s.dMax == 600000.0);
    REQUIRE(fnFind(vecWs, QStringLiteral("options.applyVirtualParamsNow"), &s));
    CHECK(s.eKind == AlignFieldKind::Bool);
    CHECK(s.bExpert);                            // 20261007 ZJH 专家级（缺省不摆，勾「显示专家项」才出来）
    REQUIRE(fnFind(vecWs, QStringLiteral("options.manualPickTimeoutMs"), &s));
    CHECK_FALSE(s.bExpert);
}
