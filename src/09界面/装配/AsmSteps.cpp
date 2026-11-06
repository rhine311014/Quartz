// 20261103 ZJH P5 对位工位调机六步的纯逻辑层（见头文件）
#include "AsmSteps.h"

#include "AsmTrunk.h"   // assembly::trunk：主干卡背后的节点名

#include <QCoreApplication>   // translate：本层不是 QObject，文字照 AsmWizardModel 的做法走 translate

namespace quartz::ui {

namespace {

// 20261103 ZJH ① 拍照位置：表里有位置；拍图看得到时每个位置都拍到过才算做完
AsmStepState shotsState(const AsmStepFacts& f) {
    if (f.nShots <= 0) return AsmStepState::Todo;                  // 20261103 ZJH 一个位置都没有：没做
    if (f.nGrabbed < 0) return AsmStepState::Done;                 // 20261103 ZJH 看不到拍没拍过：只按表判（位置配齐了就算）
    if (f.nGrabbed >= f.nShots) return AsmStepState::Done;         // 20261103 ZJH 每个位置都拍到过图
    return f.nGrabbed > 0 ? AsmStepState::Warn : AsmStepState::Todo;   // 20261103 ZJH 拍了一部分黄、一张没拍灰
}

// 20261103 ZJH ② 标定：能标的行都标完才算做完
AsmStepState calibState(const AsmStepFacts& f) {
    if (f.nCalibCan > 0 && f.nCalibDone >= f.nCalibCan) return AsmStepState::Done;   // 20261103 ZJH 都标完了
    return f.nCalibDone > 0 ? AsmStepState::Warn : AsmStepState::Todo;                // 20261103 ZJH 标了一部分黄、都没标灰
}

// 20261103 ZJH ③ 产品 Mark：要训的都训过、目标+对象都设了基准
AsmStepState markState(const AsmStepFacts& f) {
    if (f.nMarksTrained < 0) return AsmStepState::Todo;   // 20261103 ZJH 看不到训没训：不敢打勾
    const bool bTrained = f.nMarksTrained >= f.nMarks;    // 20261103 ZJH 都训过（一个都不用训也算）
    // 20261104 ZJH 评审 2：基准看不到（产线没装配上）同训没训看不到——不打勾
    if (bTrained && f.lstRefMissing.isEmpty() && !f.bRefUnknown) return AsmStepState::Done;   // 20261103 ZJH 训完、基准也都设了
    // 20261103 ZJH 训了一部分，或者训完了只差基准：黄；一个都没训：灰
    return (f.nMarksTrained > 0 || bTrained) ? AsmStepState::Warn : AsmStepState::Todo;
}

// 20261103 ZJH ④ 闭环试对：这一回成功算过一次（20261106 ZJH 现场简化 P4：试跑撤了——PLC 发的「计算」/「全流程」/「拾取」成了就算）
AsmStepState loopState(const AsmStepFacts& f) {
    return f.bAlignOkSeen ? AsmStepState::Done : AsmStepState::Todo;   // 20261104 ZJH 看这一回有没有成功算过
}

// 20261103 ZJH ⑤ PLC 指令：触发不是手动、运动输出不是仿真才算接上了产线
AsmStepState plcState(const AsmStepFacts& f) {
    const bool bTrig = !f.strTriggerId.isEmpty() && f.strTriggerId != QLatin1String("manual");   // 20261103 ZJH 触发接了真来源
    const bool bMot = !f.strMotionId.isEmpty() && f.strMotionId != QLatin1String("sim");         // 20261103 ZJH 运动输出接了真设备
    if (bTrig && bMot) return AsmStepState::Done;                 // 20261103 ZJH 两样都接上了
    return (bTrig || bMot) ? AsmStepState::Warn : AsmStepState::Todo;   // 20261103 ZJH 接了一样黄、都没接灰
}

}  // namespace

// 20261103 ZJH 按步分派；没有对位工位时一律 Todo
AsmStepState asmStepState(AsmStep eStep, const AsmStepFacts& f) {
    if (!f.bAttached) return AsmStepState::Todo;   // 20261103 ZJH 没有工位：什么都没做
    switch (eStep) {                               // 20261103 ZJH 按步取判据
    case AsmStep::Shots: return shotsState(f);     // 20261103 ZJH ①
    case AsmStep::Calib: return calibState(f);     // 20261103 ZJH ②
    case AsmStep::Mark: return markState(f);       // 20261103 ZJH ③
    case AsmStep::Loop: return loopState(f);       // 20261103 ZJH ④
    case AsmStep::Plc: return plcState(f);         // 20261103 ZJH ⑤
    case AsmStep::Run: {                           // 20261103 ZJH ⑥ 前五步都做完
        for (int k = 0; k < static_cast<int>(AsmStep::Run); ++k) {   // 20261103 ZJH 逐步看前五步
            if (asmStepState(static_cast<AsmStep>(k), f) != AsmStepState::Done) return AsmStepState::Todo;   // 20261103 ZJH 有一步没做完：没就绪
        }
        return AsmStepState::Done;   // 20261103 ZJH 都做完了：能跑
    }
    case AsmStep::Count: break;      // 20261103 ZJH 哨兵不是一步
    }
    return AsmStepState::Todo;       // 20261103 ZJH 不认识的步号按没做
}

// 20261103 ZJH 每一步那句话
QString asmStepHint(AsmStep eStep, const AsmStepFacts& f) {
    if (!f.bAttached) return QCoreApplication::translate("AsmSteps", "先在左栏加一个对位工位");   // 20261103 ZJH 没有工位
    const AsmStepState e = asmStepState(eStep, f);          // 20261103 ZJH 此刻的状态
    switch (eStep) {                                        // 20261103 ZJH 按步写
    case AsmStep::Shots:                                    // 20261103 ZJH ① 拍照位置
        if (f.nShots <= 0) return QCoreApplication::translate("AsmSteps", "拍照位置表是空的：加位置");   // 20261103 ZJH 没有位置
        if (f.nGrabbed >= 0 && f.nGrabbed < f.nShots) {    // 20261103 ZJH 有没拍到过图的
            // 20261103 ZJH 说拍到几个、还差几个
            return QCoreApplication::translate("AsmSteps", "%1 个位置拍到了 %2 个：没拍到的检查相机与光源").arg(f.nShots).arg(f.nGrabbed);
        }
        // 20261103 ZJH 做完：几个位置、几个点、几台相机
        return QCoreApplication::translate("AsmSteps", "%1 个位置 · %2 个点 · %3 台相机").arg(f.nShots).arg(f.nPoints).arg(f.nCameras);
    case AsmStep::Calib:                                    // 20261103 ZJH ② 标定
        if (e == AsmStepState::Done) return QCoreApplication::translate("AsmSteps", "已标 %1 项").arg(f.nCalibDone);   // 20261103 ZJH 都标完了
        if (f.nCalibCan <= 0) return QCoreApplication::translate("AsmSteps", "还没有能标的相机：先给相机加标定点或对象位置");   // 20261103 ZJH 一台都标不了
        // 20261103 ZJH 标了几项、还差几项（20261106 ZJH 现场走查：「全部开始」P4 撤了，改说让 PLC 发标定）
        return QCoreApplication::translate("AsmSteps", "已标 %1 / %2：先训好标定模板，再让 PLC 发标定（命令字 6）").arg(f.nCalibDone).arg(f.nCalibCan);
    case AsmStep::Mark:                                     // 20261103 ZJH ③ 产品 Mark
        if (f.nMarksTrained < 0) return QCoreApplication::translate("AsmSteps", "训没训看不到（没接上）");   // 20261103 ZJH 钩子没接上
        if (f.nMarksTrained < f.nMarks) {                   // 20261103 ZJH 还有没训的
            return QCoreApplication::translate("AsmSteps", "Mark 训了 %1 / %2：点卡片框选、训练").arg(f.nMarksTrained).arg(f.nMarks);
        }
        if (f.bRefUnknown) {                                // 20261104 ZJH 训完了，基准设没设看不到
            return QCoreApplication::translate("AsmSteps", "Mark 都训好了；基准设没设要装配上才看得到：先按顶栏「启动」");
        }
        if (!f.lstRefMissing.isEmpty()) {                   // 20261103 ZJH 训完了只差基准
            return QCoreApplication::translate("AsmSteps", "「%1」还没设基准：摆正放一件点「设为基准」").arg(f.lstRefMissing.join(QCoreApplication::translate("AsmSteps", "、")));
        }
        // 20261103 ZJH 做完：一个都不用训时说清楚
        return f.nMarks > 0 ? QCoreApplication::translate("AsmSteps", "%1 个 Mark 都训好了").arg(f.nMarks) : QCoreApplication::translate("AsmSteps", "没有要训的 Mark");
    case AsmStep::Loop:                                     // 20261103 ZJH ④ 闭环试对
        if (f.bAlignOkSeen) return QCoreApplication::translate("AsmSteps", "这一回成功算过");   // 20261104 ZJH 这一回算成过一次
        // 20261106 ZJH 现场走查：PLC 发过、没算成——说最近那次的错误码与原因（原来照旧说「让 PLC 发一次」，像是 PLC 没发）
        if (!f.strAlignNg.isEmpty()) {
            return QCoreApplication::translate("AsmSteps", "PLC 发过了没成（%1）：看右栏「最近一次」哪一步红，改好再让 PLC 发").arg(f.strAlignNg);
        }
        // 20261103 ZJH 没做：按有没有核心段说怎么试（20261106 ZJH 现场简化 P4：试跑撤了，让 PLC 发）
        return f.bHasCore ? QCoreApplication::translate("AsmSteps", "还没试对：让 PLC 发一次「计算」（命令字 3）或「全流程」（5），算成了就打勾")
                          : QCoreApplication::translate("AsmSteps", "还没试拾取：先示教，再点「拾取」或让 PLC 发「拾取」（命令字 8）");
    case AsmStep::Plc:                                      // 20261103 ZJH ⑤ PLC 指令
        // 20261103 ZJH 两样都说出来，没接的指出来
        if (e == AsmStepState::Done) return QCoreApplication::translate("AsmSteps", "触发：%1 · 运动：%2").arg(f.strTriggerText, f.strMotionText);
        return QCoreApplication::translate("AsmSteps", "触发：%1 · 运动：%2——产线要接 PLC / 机器人 / I/O 触发与真运动输出")
            .arg(f.strTriggerText, f.strMotionText);
    case AsmStep::Run: {                                    // 20261103 ZJH ⑥ 运行：点名还差哪几步
        QStringList lstLeft;                                // 20261103 ZJH 没做完的步名
        for (int k = 0; k < static_cast<int>(AsmStep::Run); ++k) {   // 20261103 ZJH 逐步看前五步
            const AsmStep eK = static_cast<AsmStep>(k);     // 20261103 ZJH 第 k 步
            if (asmStepState(eK, f) != AsmStepState::Done) lstLeft << asmStepTitle(eK);   // 20261103 ZJH 没做完：记名
        }
        if (lstLeft.isEmpty()) return QCoreApplication::translate("AsmSteps", "全部就绪：已经能跑了");   // 20261103 ZJH 都做完
        return QCoreApplication::translate("AsmSteps", "还差：%1").arg(lstLeft.join(QCoreApplication::translate("AsmSteps", "、")));   // 20261103 ZJH 点名
    }
    case AsmStep::Count: break;   // 20261103 ZJH 哨兵
    }
    return QString();   // 20261103 ZJH 不认识的步号
}

// 20261106 ZJH 现场走查：② 就绪时等谁发标定（见头文件）
QString asmCalibWaitText(const assembly::AssemblyDef& def) {
    if (def.plc.bEnabled) return QCoreApplication::translate("AsmSteps", "等 PLC 发标定（命令字 6）");        // 20261106 ZJH PLC 命令字
    if (def.robotReq.bEnabled) return QCoreApplication::translate("AsmSteps", "等机器人请求发标定");          // 20261106 ZJH 机器人请求
    if (def.io.bEnabled) return QCoreApplication::translate("AsmSteps", "等数字 I/O 发标定");                 // 20261106 ZJH 数字 I/O
    // 20261106 ZJH 手动：命令字进不来——阶段板上点（接 PLC 后在 ⑤ 改触发来源）
    return QCoreApplication::translate("AsmSteps", "触发来源是手动——到「⑥ 运行」在阶段板上点「标定」（接 PLC 后在「⑤ PLC 指令」选 PLC，由 PLC 发命令字 6）");
}

// 20261106 ZJH 现场走查：有外部触发、运动却是仿真时的提醒（见头文件）
QString asmCalibSimMotionWarn(const assembly::AssemblyDef& def) {
    const bool bExternal = def.plc.bEnabled || def.robotReq.bEnabled || def.io.bEnabled;   // 20261106 ZJH 有外部触发
    const bool bSim = def.motion.eKind == assembly::AsmMotionKind::Sim || def.motion.eKind == assembly::AsmMotionKind::None;   // 20261106 ZJH 运动是仿真（「无」按仿真）
    if (!bExternal || !bSim) return QString();   // 20261106 ZJH 手动触发（演示）或接了真运动：不用提醒
    return QCoreApplication::translate("AsmSteps", "但运动输出是仿真：标定走位不会动真平台——真机先在「⑤ PLC 指令」选运动输出");
}

// 20261103 ZJH 步骤签上的字
QString asmStepTitle(AsmStep eStep) {
    switch (eStep) {   // 20261103 ZJH 照原型六步的叫法
    case AsmStep::Shots: return QCoreApplication::translate("AsmSteps", "① 拍照位置");   // 20261103 ZJH ①
    case AsmStep::Calib: return QCoreApplication::translate("AsmSteps", "② 标定");       // 20261103 ZJH ②
    case AsmStep::Mark: return QCoreApplication::translate("AsmSteps", "③ 产品 Mark");   // 20261103 ZJH ③
    case AsmStep::Loop: return QCoreApplication::translate("AsmSteps", "④ 闭环试对");    // 20261103 ZJH ④
    case AsmStep::Plc: return QCoreApplication::translate("AsmSteps", "⑤ PLC 指令");     // 20261103 ZJH ⑤
    case AsmStep::Run: return QCoreApplication::translate("AsmSteps", "⑥ 运行");         // 20261103 ZJH ⑥
    case AsmStep::Count: break;                     // 20261103 ZJH 哨兵
    }
    return QString();   // 20261103 ZJH 不认识的步号
}

// 20261103 ZJH 第一个没做完的一步
AsmStep asmNextStep(const AsmStepFacts& f) {
    for (int k = 0; k < static_cast<int>(AsmStep::Run); ++k) {    // 20261103 ZJH 前五步依次看
        const AsmStep eK = static_cast<AsmStep>(k);                // 20261103 ZJH 第 k 步
        if (asmStepState(eK, f) != AsmStepState::Done) return eK;  // 20261103 ZJH 第一个没做完的
    }
    return AsmStep::Run;   // 20261103 ZJH 都做完：停在运行
}

// 20261103 ZJH 主干卡
QVector<AsmTrunkCardRow> asmTrunkCards(const assembly::AssemblyDef& def, const AsmStepFacts& f) {
    namespace tk = assembly::trunk;   // 20261103 ZJH 主干节点名
    QVector<AsmTrunkCardRow> vec;     // 20261103 ZJH 结果
    // 20261103 ZJH 加一张卡：状态与摘要默认取它那一步的
    auto add = [&](AsmTrunkCard eCard, const QString& strTitle, AsmStep eStep, const QStringList& lstNodes) -> AsmTrunkCardRow& {
        AsmTrunkCardRow r;                     // 20261103 ZJH 这一张
        r.eCard = eCard;                       // 20261103 ZJH 哪一张
        r.strTitle = strTitle;                 // 20261103 ZJH 卡名
        r.eStep = eStep;                       // 20261103 ZJH 点它去的那一步
        r.eState = asmStepState(eStep, f);     // 20261103 ZJH 状态点跟那一步
        r.strSub = asmStepHint(eStep, f);      // 20261103 ZJH 摘要跟那一步
        r.lstNodes = lstNodes;                 // 20261103 ZJH 背后的节点
        vec << r;                              // 20261103 ZJH 收下
        return vec.last();                     // 20261103 ZJH 交回刚收的那张（个别卡再改摘要）
    };
    const bool bCore = def.hasCore();          // 20261103 ZJH 有拍目标 / 拍对象 / 计算段
    // 20261103 ZJH ① 拍照位置：拍目标、拍对象两段（只拾取没有，拍料算拾取卡）
    add(AsmTrunkCard::Shots, QCoreApplication::translate("AsmSteps", "拍照位置"), AsmStep::Shots,
        bCore ? QStringList{tk::kGateTarget, tk::kCapTarget, tk::kGateObject, tk::kCapObject} : QStringList());
    // 20261103 ZJH ② 标定段（动作 6）
    add(AsmTrunkCard::Calib, QCoreApplication::translate("AsmSteps", "标定"), AsmStep::Calib, {tk::kGateCalib, tk::kCalibWalk, tk::kCalibSolve, tk::kCalibSave});
    // 20261103 ZJH ③ 产品 Mark：在各位置工位里（形状匹配），这个工位的流程里没有对应节点
    add(AsmTrunkCard::Marks, QCoreApplication::translate("AsmSteps", "产品 Mark"), AsmStep::Mark, {});
    if (bCore) {   // 20261103 ZJH ④ 计算段 + 闭环段（贴装没有闭环：卡名不带「闭环」）
        QStringList lstSolve = {tk::kGateCompute, tk::kPixelToWorld, tk::kCompensate, tk::kAlignSolve, tk::kJudge, tk::kMotionOut};   // 20261103 ZJH 计算段五个工步
        if (def.hasLoop()) lstSolve << tk::kGateLoop << tk::kLoop;   // 20261103 ZJH 闭环段生成了才算进来
        add(AsmTrunkCard::Solve, def.hasLoop() ? QCoreApplication::translate("AsmSteps", "对位求解与闭环") : QCoreApplication::translate("AsmSteps", "对位求解"), AsmStep::Loop, lstSolve);
    }
    if (def.hasRecheck()) {   // 20261103 ZJH 复检段生成了才有这张卡
        AsmTrunkCardRow& r = add(AsmTrunkCard::Recheck, QCoreApplication::translate("AsmSteps", "复检"), AsmStep::Loop, {tk::kGateRecheck, tk::kRecheck});
        r.strSub = QCoreApplication::translate("AsmSteps", "贴完按拍照位置再拍一遍，超差判 NG");   // 20261103 ZJH 复检卡的摘要说它做什么（状态跟④）
    }
    if (def.hasPick()) {      // 20261103 ZJH 拾取段生成了才有这张卡
        AsmTrunkCardRow& r = add(AsmTrunkCard::Pick, QCoreApplication::translate("AsmSteps", "拾取"), AsmStep::Loop, {tk::kGatePick, tk::kCapPart, tk::kPickSolve});
        r.strSub = QCoreApplication::translate("AsmSteps", "拍料 → 按示教求抓取位姿");   // 20261103 ZJH 拾取卡的摘要
    }
    // 20261103 ZJH ⑤ PLC 指令：头节点「动作」（谁来触发）与运动输出（往哪写）
    add(AsmTrunkCard::Plc, QCoreApplication::translate("AsmSteps", "PLC 指令"), AsmStep::Plc, bCore ? QStringList{tk::kAction, tk::kMotionOut} : QStringList{tk::kAction});
    return vec;   // 20261103 ZJH 交回
}

}  // namespace quartz::ui
