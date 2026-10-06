// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：精度判定与迭代决策的规格用例（S-ITR-01…S-ITR-06）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.9.1–2.9.3、03 章 AC-27…AC-33、§1.5 决策表、
// 04 章 §5.3 与 10 章 §3.7
#include <doctest/doctest.h>
#include "AlignIterate.h"
#include <limits>   // std::numeric_limits
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261005 ZJH 一轮偏差：产品偏差给定，平台偏差取同值（XYD 只看产品偏差）
IterateRoundOffsets productRound(double dX, double dY, double dD) {
    IterateRoundOffsets round;                 // 20261005 ZJH 结果
    round.poseProduct = Pose{dX, dY, dD};      // 20261005 ZJH 产品偏差
    round.posePlatform = Pose{dX, dY, dD};     // 20261005 ZJH 平台偏差
    return round;                              // 20261005 ZJH 返回
}

// 20261005 ZJH XYD、精度 0.01、最大次数 nMax 的迭代配置
IterateConfig xydConfig(int nMax) {
    IterateConfig cfg;              // 20261005 ZJH 缺省：XYD、精度 0.01
    cfg.prec.nMaxTimes = nMax;      // 20261005 ZJH M
    return cfg;                     // 20261005 ZJH 返回
}

}  // namespace

TEST_CASE("S-ITR-01 IsAlignFinished：XYD 判产品 D/Y/X、XY/X/Y/XYPD 判平台 X/Y、XYPD∧bMul 判平台 D/Y/X；|v|≤ε 含等号；缺省精度 0.01、M=1") {
    const AlignPrecision prec;  // 20261005 ZJH 缺省
    CHECK(prec.dX == 0.01);
    CHECK(prec.dY == 0.01);
    CHECK(prec.dD == 0.01);
    CHECK(prec.nMaxTimes == 1);
    CHECK(prec.eType == PrecisionType::Product);
    // 20261005 ZJH XYD：产品偏差达标（含等号）→ n ≤ M 时结束且成功
    AlignFinishState st = isAlignFinished(1, false, PlatformType::XYD, Pose{0.01, -0.01, 0.01}, Pose{9, 9, 9}, prec);
    CHECK(st.bFinished);
    CHECK(st.bSuccess);
    // 20261005 ZJH XYD：平台偏差再大也不看；产品 Y 超差 → n ≤ M 未结束
    st = isAlignFinished(1, false, PlatformType::XYD, Pose{0.0, 0.0101, 0.0}, Pose{}, prec);
    CHECK_FALSE(st.bFinished);
    CHECK_FALSE(st.bSuccess);
    // 20261005 ZJH n > M：必结束，成功 = 是否达标
    st = isAlignFinished(2, false, PlatformType::XYD, Pose{0.0, 0.0101, 0.0}, Pose{}, prec);
    CHECK(st.bFinished);
    CHECK_FALSE(st.bSuccess);
    st = isAlignFinished(2, false, PlatformType::XYD, Pose{0.0, 0.0, -0.01}, Pose{}, prec);
    CHECK(st.bFinished);
    CHECK(st.bSuccess);
    // 20261005 ZJH XY 平台：只看平台 X、Y（不看角，也不看产品偏差）
    st = isAlignFinished(1, false, PlatformType::XY, Pose{5, 5, 5}, Pose{0.005, 0.005, 3.0}, prec);
    CHECK(st.bFinished);
    CHECK(st.bSuccess);
    // 20261005 ZJH XYPD 无 bMul：平台 X、Y；有 bMul：平台 D、Y、X
    st = isAlignFinished(1, false, PlatformType::XYPD, Pose{}, Pose{0.0, 0.0, 3.0}, prec);
    CHECK(st.bSuccess);
    st = isAlignFinished(1, true, PlatformType::XYPD, Pose{}, Pose{0.0, 0.0, 3.0}, prec);
    CHECK_FALSE(st.bFinished);
    CHECK_FALSE(st.bSuccess);
    // 20261005 ZJH bMul 对非 XYPD 不起作用
    st = isAlignFinished(1, true, PlatformType::XYD, Pose{0.0, 0.0, 0.0}, Pose{0.0, 0.0, 3.0}, prec);
    CHECK(st.bSuccess);
    // 20261005 ZJH NaN 一律不达标
    st = isAlignFinished(2, false, PlatformType::XYD, Pose{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, Pose{}, prec);
    CHECK(st.bFinished);
    CHECK_FALSE(st.bSuccess);
    CHECK(isAlignTimeFinished(2, 1));
    CHECK_FALSE(isAlignTimeFinished(1, 1));
}

TEST_CASE("S-ITR-02 02 §2.9.3：ε=0.01、M=3、XYD——第 3 次拍照达标 → 拍 3、动 2、回成功、次数记 2") {
    const IterateConfig cfg = xydConfig(3);  // 20261005 ZJH M=3
    const std::vector<IterateRoundOffsets> vecRounds = {
        productRound(0.5, 0.3, 0.2),          // 20261005 ZJH i=0：先动
        productRound(0.004, -0.012, 0.003),   // 20261005 ZJH i=1：|Y|>0.01，未结束，再动
        productRound(0.003, 0.006, -0.002),   // 20261005 ZJH i=2：结束且成功
    };
    IterateTrace trace;  // 20261005 ZJH 轨迹
    REQUIRE(simulateIterate(cfg, vecRounds, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 3);
    CHECK(trace.nMoves == 2);
    CHECK(trace.bSuccess);
    CHECK_FALSE(trace.bFailNumOver);
    CHECK(trace.nReportTimes == 2);
    REQUIRE(trace.vecActions.size() == 3u);
    CHECK(trace.vecActions[0] == IterateAction::MoveAndSnap);
    CHECK(trace.vecActions[1] == IterateAction::MoveAndSnap);
    CHECK(trace.vecActions[2] == IterateAction::ReplySuccess);
}

TEST_CASE("S-ITR-02 到 M 次仍不达标：拍 M+1、动 M、回失败 eMulAlignNumOver（i=3 时 IsAlignFinished(4)，4>3）") {
    const IterateConfig cfg = xydConfig(3);  // 20261005 ZJH M=3
    const std::vector<IterateRoundOffsets> vecRounds = {
        productRound(0.5, 0.3, 0.2), productRound(0.02, 0.02, 0.0), productRound(0.0, 0.011, 0.0),
        productRound(0.003, 0.011, 0.0),  // 20261005 ZJH i=3：仍 |Y|>0.01
    };
    IterateTrace trace;  // 20261005 ZJH 轨迹
    REQUIRE(simulateIterate(cfg, vecRounds, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 4);
    CHECK(trace.nMoves == 3);
    CHECK_FALSE(trace.bSuccess);
    CHECK(trace.bFailNumOver);
    CHECK(trace.nReportTimes == 3);
    REQUIRE(trace.vecActions.size() == 4u);
    CHECK(trace.vecActions[3] == IterateAction::ReplyFailNumOver);
}

TEST_CASE("S-ITR-02 第 0 轮无论偏差多小都先动一次：第 1 次拍照就达标仍拍 2、动 1；M=0 拍 1、动 1、不判精度回成功（X-49【兼】）") {
    // 20261005 ZJH M=3、首轮已在精度内
    const std::vector<IterateRoundOffsets> vecGood = {productRound(0.0, 0.0, 0.0), productRound(0.0, 0.0, 0.0)};
    IterateTrace trace;  // 20261005 ZJH 轨迹
    REQUIRE(simulateIterate(xydConfig(3), vecGood, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 2);
    CHECK(trace.nMoves == 1);
    CHECK(trace.bSuccess);
    CHECK(trace.nReportTimes == 1);
    // 20261005 ZJH M=0：偏差再大也回成功
    const std::vector<IterateRoundOffsets> vecBad = {productRound(3.0, 3.0, 3.0)};
    REQUIRE(simulateIterate(xydConfig(0), vecBad, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 1);
    CHECK(trace.nMoves == 1);
    CHECK(trace.bSuccess);
    // 20261005 ZJH 单轮决策：M=0 第 0 轮下发后不再拍、直接回成功
    IterateDecision dec;  // 20261005 ZJH 决策
    REQUIRE(decideIterateRound(xydConfig(0), 0, Pose{3, 3, 3}, Pose{3, 3, 3}, &dec) == AlignStatus::Ok);
    CHECK(dec.eAction == IterateAction::MoveAndSnap);
    CHECK(dec.bMove);
    CHECK_FALSE(dec.bSnapAfterMove);
    CHECK(dec.bReply);
    CHECK(dec.bReplySuccess);
    // 20261005 ZJH M=1：第 0 轮动后还要拍；第 1 轮（IsAlignFinished(2)，2>1）必结束
    REQUIRE(decideIterateRound(xydConfig(1), 0, Pose{}, Pose{}, &dec) == AlignStatus::Ok);
    CHECK(dec.bSnapAfterMove);
    CHECK_FALSE(dec.bReply);
    CHECK(dec.bCheckOverRun);                  // 20261005 ZJH 循环中下发前判超限（C，不含补偿）
    CHECK_FALSE(dec.bOverRunAddsTargetOffset);
    REQUIRE(decideIterateRound(xydConfig(1), 1, Pose{0.5, 0, 0}, Pose{}, &dec) == AlignStatus::Ok);
    CHECK(dec.eAction == IterateAction::ReplyFailNumOver);
    CHECK_FALSE(dec.bMove);
    // 20261005 ZJH 参数校验：M<0（BV 一轮不跑就回成功，【修】）、轮次越界、偏差序列不够
    CHECK(decideIterateRound(xydConfig(-1), 0, Pose{}, Pose{}, &dec) == AlignStatus::InvalidArgument);
    CHECK(decideIterateRound(xydConfig(2), 3, Pose{}, Pose{}, &dec) == AlignStatus::InvalidArgument);
    CHECK(decideIterateRound(xydConfig(2), 0, Pose{}, Pose{}, nullptr) == AlignStatus::InvalidArgument);
    CHECK(simulateIterate(xydConfig(-1), vecGood, &trace) == AlignStatus::InvalidArgument);
    CHECK(simulateIterate(xydConfig(3), std::vector<IterateRoundOffsets>{productRound(1, 1, 1)}, &trace) ==
          AlignStatus::NotEnoughPoints);
}

TEST_CASE("S-ITR-03 一次对位精度：类型 0 用产品偏差、1 用平台偏差、其它值恒假，不看次数") {
    AlignPrecision prec;                           // 20261005 ZJH 缺省 0.01、类型 0
    const Pose poseProductOk{0.005, 0.0, 0.0};     // 20261005 ZJH 产品偏差达标
    const Pose posePlatformBad{0.0, 0.0, 0.02};    // 20261005 ZJH 平台角超差
    CHECK(isAlignPrecisionFinished(poseProductOk, posePlatformBad, prec));
    prec.eType = PrecisionType::Platform;          // 20261005 ZJH 类型 1：看平台三轴（含角）
    CHECK_FALSE(isAlignPrecisionFinished(poseProductOk, posePlatformBad, prec));
    CHECK(isAlignPrecisionFinished(Pose{9, 9, 9}, Pose{0.01, 0.01, 0.01}, prec));
    prec.eType = static_cast<PrecisionType>(2);    // 20261005 ZJH 导入越界值
    CHECK_FALSE(isAlignPrecisionFinished(Pose{}, Pose{}, prec));
    // 20261005 ZJH 不看次数：nMaxTimes 无论多少结果不变
    prec.eType = PrecisionType::Product;
    prec.nMaxTimes = 0;
    CHECK(isAlignPrecisionFinished(Pose{}, Pose{}, prec));
}

TEST_CASE("S-ITR-04 一次对位模式：算 → 超限（C + 原始补偿）→ 取绝对位 → 驱动 → 回成功，不再拍、不判精度") {
    IterateConfig cfg = xydConfig(3);  // 20261005 ZJH M=3
    cfg.bAlignOneTime = true;          // 20261005 ZJH 一次对位
    const std::vector<IterateRoundOffsets> vecRounds = {productRound(2.0, 2.0, 2.0)};  // 20261005 ZJH 偏差很大
    IterateTrace trace;  // 20261005 ZJH 轨迹
    REQUIRE(simulateIterate(cfg, vecRounds, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 1);
    CHECK(trace.nMoves == 1);
    CHECK(trace.bSuccess);
    CHECK(trace.nReportTimes == 1);
    REQUIRE(trace.vecActions.size() == 1u);
    CHECK(trace.vecActions[0] == IterateAction::MoveAndReplySuccess);
    // 20261005 ZJH 目标补偿开、不发 PLC：超限判 C + 原始补偿，补偿叠进下发的 A，回复不带备份绝对位
    cfg.bTargetOffsetEnabled = true;
    IterateDecision dec;  // 20261005 ZJH 决策
    REQUIRE(decideIterateRound(cfg, 0, Pose{}, Pose{}, &dec) == AlignStatus::Ok);
    CHECK(dec.bCheckOverRun);
    CHECK(dec.bOverRunAddsTargetOffset);
    CHECK(dec.bMoveAddsTargetOffset);
    CHECK_FALSE(dec.bReplyWithBackupAbs);
    // 20261005 ZJH 发 PLC：不叠进运动量，补偿后绝对位随回复写 B+72
    cfg.bSendTargetOffsetToPlc = true;
    REQUIRE(decideIterateRound(cfg, 0, Pose{}, Pose{}, &dec) == AlignStatus::Ok);
    CHECK_FALSE(dec.bMoveAddsTargetOffset);
    CHECK(dec.bReplyWithBackupAbs);
}

TEST_CASE("S-ITR-05 目标补偿「不发 PLC」：精度达标后再走一步（残差 + 补偿）；「发 PLC」：不额外走，补偿后绝对位写 B+72") {
    const std::vector<IterateRoundOffsets> vecRounds = {productRound(0.5, 0.3, 0.2), productRound(0.001, 0.002, 0.003)};
    IterateConfig cfg = xydConfig(3);  // 20261005 ZJH M=3
    cfg.bTargetOffsetEnabled = true;   // 20261005 ZJH 补偿开
    // 20261005 ZJH 不发 PLC：第 1 轮达标后多走一次
    IterateTrace trace;  // 20261005 ZJH 轨迹
    REQUIRE(simulateIterate(cfg, vecRounds, &trace) == AlignStatus::Ok);
    CHECK(trace.nSnaps == 2);
    CHECK(trace.nMoves == 2);  // 20261005 ZJH 第 0 轮一次 + 末步补偿一次
    CHECK(trace.bSuccess);
    REQUIRE(trace.vecActions.size() == 2u);
    CHECK(trace.vecActions[1] == IterateAction::ExtraMoveAndReplySuccess);
    IterateDecision dec;  // 20261005 ZJH 第 1 轮的决策细节
    REQUIRE(decideIterateRound(cfg, 1, vecRounds[1].poseProduct, vecRounds[1].posePlatform, &dec) == AlignStatus::Ok);
    CHECK(dec.bCheckOverRun);
    CHECK(dec.bOverRunAddsTargetOffset);  // 20261005 ZJH 判 C + 原始补偿
    CHECK(dec.bMove);
    CHECK(dec.bMoveAddsTargetOffset);     // 20261005 ZJH 下发 A + 补偿
    CHECK_FALSE(dec.bReplyWithBackupAbs);
    // 20261005 ZJH 循环中（第 0 轮）的下发与超限都不带补偿
    REQUIRE(decideIterateRound(cfg, 0, vecRounds[0].poseProduct, vecRounds[0].posePlatform, &dec) == AlignStatus::Ok);
    CHECK_FALSE(dec.bOverRunAddsTargetOffset);
    CHECK_FALSE(dec.bMoveAddsTargetOffset);
    // 20261005 ZJH 发 PLC：不额外走；先判 C + 补偿超限，回复附带补偿后绝对位
    cfg.bSendTargetOffsetToPlc = true;
    REQUIRE(simulateIterate(cfg, vecRounds, &trace) == AlignStatus::Ok);
    CHECK(trace.nMoves == 1);
    CHECK(trace.bSuccess);
    REQUIRE(decideIterateRound(cfg, 1, vecRounds[1].poseProduct, vecRounds[1].posePlatform, &dec) == AlignStatus::Ok);
    CHECK(dec.eAction == IterateAction::ReplySuccess);
    CHECK_FALSE(dec.bMove);
    CHECK(dec.bCheckOverRun);
    CHECK(dec.bOverRunAddsTargetOffset);
    CHECK(dec.bReplyWithBackupAbs);
    // 20261005 ZJH 补偿关：结束即回成功，不判超限、不带备份
    cfg.bTargetOffsetEnabled = false;
    REQUIRE(decideIterateRound(cfg, 1, vecRounds[1].poseProduct, vecRounds[1].posePlatform, &dec) == AlignStatus::Ok);
    CHECK(dec.eAction == IterateAction::ReplySuccess);
    CHECK_FALSE(dec.bCheckOverRun);
    CHECK_FALSE(dec.bReplyWithBackupAbs);
    // 20261005 ZJH 次数用尽失败时不做补偿那一步
    cfg.bTargetOffsetEnabled = true;
    cfg.bSendTargetOffsetToPlc = false;
    cfg.prec.nMaxTimes = 1;
    REQUIRE(decideIterateRound(cfg, 1, Pose{0.5, 0, 0}, Pose{}, &dec) == AlignStatus::Ok);
    CHECK(dec.eAction == IterateAction::ReplyFailNumOver);
    CHECK_FALSE(dec.bMove);
}

TEST_CASE("S-ITR-06 第 2 轮起 AskStagePosEachMove=0：拍对象不读 PLC，用上轮 MMVA 下发的绝对位作当前位；=1（缺省）每轮读 B+14") {
    // 20261005 ZJH 结构缺省：AskStagePosEachMove = 1（S-CFG-12），无 ObjectPosSame、指令不带轴位
    const ObjectAxisSourceInput inDefault;  // 20261005 ZJH 缺省输入
    CHECK(inDefault.bAskStagePosEachMove);
    // 20261005 ZJH FAAL 循环 M=3：第 i 轮拍对象时 m_nAlignTime = i + 1（XVA:57984）
    for (int nRound = 0; nRound <= 3; ++nRound) {
        INFO("round=", nRound);
        ObjectAxisSourceInput in;          // 20261005 ZJH 自驱闭环
        in.bAutoAlign = true;
        in.nAlignTime = nRound + 1;
        // 20261005 ZJH =1（缺省）：每轮都通信读 B+14
        CHECK(selectObjectAxisSource(in) == ObjectAxisSource::ReadPlc);
        // 20261005 ZJH =0：首轮读 PLC，第 2 轮起直接用视觉记下的当前位（03-AC-33）
        in.bAskStagePosEachMove = false;
        CHECK(selectObjectAxisSource(in) == (nRound == 0 ? ObjectAxisSource::ReadPlc : ObjectAxisSource::LastMoveAbsolute));
    }
    // 20261005 ZJH 「当前位」= 上一轮下发并到位的绝对位 A：用 S-OUT-03 的例子 A = (100.560383, 49.995783, −2.296628)
    const Axis3 axisSent{100.560383, 49.995783, -2.296628};  // 20261005 ZJH 第 0 轮 MMVA 下发的绝对位
    const Axis3 axisSnap{100.0, 50.0, 0.0};                    // 20261005 ZJH 第 0 轮拍对象时的轴位 a0
    const Axis3 axisCur = currentAxisAfterMove(axisSent, axisSnap, PlatformType::XYD);  // 20261005 ZJH XYD：整组取 A
    CHECK(axisCur.dX == 100.560383);
    CHECK(axisCur.dY == 49.995783);
    CHECK(axisCur.dD == -2.296628);
    // 20261005 ZJH XYPD「D 角度不累加」：X、Y 取 A，D 保持对象拍照读数（P6 平台，纯规则一并给出）
    const Axis3 axisXypd = currentAxisAfterMove(axisSent, axisSnap, PlatformType::XYPD);
    CHECK(axisXypd.dX == 100.560383);
    CHECK(axisXypd.dD == 0.0);
    // 20261005 ZJH 非自驱（单条 FOBJ）：无论 Ask 取值都不走「当前位」
    ObjectAxisSourceInput inManual;      // 20261005 ZJH 非自驱
    inManual.bAskStagePosEachMove = false;
    inManual.nAlignTime = 5;
    CHECK(selectObjectAxisSource(inManual) == ObjectAxisSource::ReadPlc);
    // 20261005 ZJH FCNT 结束后 m_bAutoAlign 遗留为真（03 §7 Q3）：之后独立的 FOBJ 也会落到「当前位」分支，引擎须如实维护该状态
    ObjectAxisSourceInput inLeftover = inManual;  // 20261005 ZJH 遗留的自驱状态
    inLeftover.bAutoAlign = true;
    CHECK(selectObjectAxisSource(inLeftover) == ObjectAxisSource::LastMoveAbsolute);
    // 20261005 ZJH 对象共用拍照轴位（m_bObjectPosSame）：每次都问 ∧ 第 2 轮起 → 读 PLC；其余复制缓存
    ObjectAxisSourceInput inSame;        // 20261005 ZJH ObjectPosSame
    inSame.bObjectPosSame = true;
    CHECK(selectObjectAxisSource(inSame) == ObjectAxisSource::CachedObjectAxis);
    inSame.bAutoAlign = true;
    inSame.nAlignTime = 2;
    CHECK(selectObjectAxisSource(inSame) == ObjectAxisSource::ReadPlc);
    inSame.bAskStagePosEachMove = false;  // 20261005 ZJH ① 优先：不问 ∧ 第 2 轮起 → 当前位
    CHECK(selectObjectAxisSource(inSame) == ObjectAxisSource::LastMoveAbsolute);
    // 20261005 ZJH 指令自带轴位：首轮 / 非自驱用指令参数，第 2 轮起读 PLC
    ObjectAxisSourceInput inCmd;         // 20261005 ZJH 指令带轴位
    inCmd.bCmdParamAxisPosEnable = true;
    CHECK(selectObjectAxisSource(inCmd) == ObjectAxisSource::CommandParam);
    inCmd.bAutoAlign = true;
    inCmd.nAlignTime = 1;
    CHECK(selectObjectAxisSource(inCmd) == ObjectAxisSource::CommandParam);
    inCmd.nAlignTime = 2;
    CHECK(selectObjectAxisSource(inCmd) == ObjectAxisSource::ReadPlc);
    inCmd.bAskStagePosEachMove = false;  // 20261005 ZJH ① 优先于指令参数
    CHECK(selectObjectAxisSource(inCmd) == ObjectAxisSource::LastMoveAbsolute);
}
