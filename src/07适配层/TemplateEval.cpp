// 20261011 ZJH Q2c-T7：模板制作页的离线评估与回测作业。为什么另起专用执行器、回测按什么顺序跑见 TemplateEval.h
#include "TemplateEval.h"

#include "CrashGuard.h"      // 20261011 ZJH Q2c 评审 F5：作业线程装崩溃守卫
#include "ExceptionText.h"   // 20261011 ZJH Q2c 评审 F5：describeCurrentException

#include <cmath>   // std::isnan

#include "Clock.h"          // foundation::nowUs
#include "HalconEngine.h"   // vision::HalconEngine::setThreadNum（本线程的 HALCON 线程预算）
#include "Logger.h"         // QZ_LOGW

#include <QCoreApplication>   // 文字翻译
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <algorithm>   // std::max

namespace quartz::ui {

// 20261031 ZJH 生成评估用的流程拷贝：全部图像源改相机来源，目标节点启用并换上要试的参数
vision::Flow prepareEvalFlow(const vision::Flow& flow, const QString& strNode, const QVariantMap& overrides) {
    vision::Flow f = flow;   // 20261011 ZJH 拷贝上改，方案那份一个字不动
    for (vision::FlowNode& n : f.nodes) {  // 20261031 ZJH 逐个节点过一遍，直接改拷贝里的节点
        // 20261011 ZJH 图像源一律相机来源：文件 / 文件夹来源不读传进来的帧（ImageSourceTool），喂的样本图会被它换成盘上别的图
        if (n.strType == QLatin1String("ImageSource")) n.params.set(QStringLiteral("source"), QStringLiteral("camera"));
        if (n.strName != strNode) continue;  // 20261031 ZJH 不是目标节点：只改图像源，其余不动
        n.bEnabled = true;   // 20261011 ZJH 目标节点停用了也要跑（不跑就没有分数）
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) n.params.set(it.key(), it.value());   // 20261011 ZJH 换上要试的参数
    }
    return f;                // 20261031 ZJH 返回改好的拷贝
}

// 20261112 ZJH P1b I1 / P1c R3：从多实例结果列里认分数最高的那个实例（见头文件）
EvalInstancePick pickEvalInstance(const QVariantList& lstScores, const QVariantList& lstRows, const QVariantList& lstCols, const QVariantList& lstAngles, double dMinScore) {
    EvalInstancePick pick;   // 20261112 ZJH 交回的结果，缺省什么都没认出
    double dBest = 0.0;      // 20261112 ZJH 目前见到的最高有效分数
    for (qsizetype i = 0; i < lstScores.size(); ++i) {   // 20261112 ZJH 逐个实例比分数
        bool bConv = false;   // 20261112 ZJH 转没转成数
        const double dVal = lstScores.at(i).isValid() ? lstScores.at(i).toDouble(&bConv) : 0.0;   // 20261112 ZJH 无效值（空穴）不参与
        if (!bConv || !std::isfinite(dVal)) continue;     // 20261112 ZJH 不是有限数（NaN 等）：跳过，不让它拖住后面的有效分数
        if (pick.nBest < 0 || dVal > dBest) {             // 20261112 ZJH 第一个有效的，或更高的才换（同分取靠前的）
            dBest = dVal;                                 // 20261112 ZJH 记下新的最高分
            pick.nBest = i;                               // 20261112 ZJH 记下它的下标
        }
    }
    if (pick.nBest >= 0) pick.dScore = dBest;   // 20261112 ZJH 认出来了：分数就是它的
    // 20261112 ZJH P1c R3（评审）：最大 |角| 只统计「分数有效且不低于判定门限」的实例——回测时查找门限被压低（max(0.2, 门限/2)），
    // 0.2 ~ 门限之间的弱匹配（近对称 Mark 上常是翻转 180° 的假匹配）也在列里，它们的角度不能撑大自动角度范围
    for (qsizetype i = 0; i < lstAngles.size() && i < lstScores.size(); ++i) {   // 20261112 ZJH 逐个实例看角度（分数列没有的下标不统计）
        bool bScoreConv = false;   // 20261112 ZJH 这个实例的分数转没转成数
        const double dScore = lstScores.at(i).isValid() ? lstScores.at(i).toDouble(&bScoreConv) : 0.0;   // 20261112 ZJH 无效值（空穴）不统计
        if (!bScoreConv || !std::isfinite(dScore) || dScore < dMinScore) continue;   // 20261112 ZJH 分数无效或不到判定门限：不统计它的角度
        bool bAngConv = false;   // 20261112 ZJH 角度转没转成数
        const double dAng = lstAngles.at(i).isValid() ? lstAngles.at(i).toDouble(&bAngConv) : 0.0;   // 20261112 ZJH 无效格不算
        if (!bAngConv || !std::isfinite(dAng)) continue;   // 20261112 ZJH 角度不是有限数：跳过
        // 20261112 ZJH 第一个有效角度直接取 |角|，之后取较大者
        pick.dMaxAbsAngleDeg = std::isfinite(pick.dMaxAbsAngleDeg) ? std::max(pick.dMaxAbsAngleDeg, std::abs(dAng)) : std::abs(dAng);
    }
    if (pick.nBest < 0) return pick;   // 20261112 ZJH 没认出最高分的实例：没有位置可取
    // 20261112 ZJH 遗留修 4：显示用的那一件 = 列里第一个分数有效且过判定门限的（产线下游取的就是它）；没有过门限的退回最高分那件
    pick.nShown = pick.nBest;          // 20261112 ZJH 先按退回的情形填
    pick.dShownScore = dBest;          // 20261112 ZJH 退回时的分数
    for (qsizetype i = 0; i < lstScores.size(); ++i) {   // 20261112 ZJH 按列的次序（= 产线的次序）找第一个过门限的
        bool bConv = false;   // 20261112 ZJH 转没转成数
        const double dVal = lstScores.at(i).isValid() ? lstScores.at(i).toDouble(&bConv) : 0.0;   // 20261112 ZJH 无效值（空穴）不参与
        if (!bConv || !std::isfinite(dVal) || dVal < dMinScore) continue;   // 20261112 ZJH 无效 / 不过门限：看下一个
        pick.nShown = i;          // 20261112 ZJH 就是它
        pick.dShownScore = dVal;  // 20261112 ZJH 它的分数
        break;                    // 20261112 ZJH 只要第一个
    }
    // 20261112 ZJH 三列在这个下标上都可用才一起取；只有一两列可用就都不取（位置与角度不能来自不同的件）
    const qsizetype n = pick.nShown;   // 20261112 ZJH 显示用那一件的下标（遗留修 4：原来是最高分那个）
    if (n < lstRows.size() && n < lstCols.size() && n < lstAngles.size()) {   // 20261112 ZJH 三列都够长（下标没越界）
        bool bRowOk = false, bColOk = false, bAngOk = false;   // 20261112 ZJH 三格各自转没转成有限数
        const double dRow = lstRows.at(n).isValid() ? lstRows.at(n).toDouble(&bRowOk) : 0.0;        // 20261112 ZJH 行（无效格不转）
        const double dCol = lstCols.at(n).isValid() ? lstCols.at(n).toDouble(&bColOk) : 0.0;        // 20261112 ZJH 列
        const double dAng = lstAngles.at(n).isValid() ? lstAngles.at(n).toDouble(&bAngOk) : 0.0;    // 20261112 ZJH 角度
        if (bRowOk && bColOk && bAngOk && std::isfinite(dRow) && std::isfinite(dCol) && std::isfinite(dAng)) {   // 20261112 ZJH 三格都是有限数
            pick.bPose = true;        // 20261112 ZJH 位置与角度可用
            pick.dRow = dRow;         // 20261112 ZJH 取它的行
            pick.dCol = dCol;         // 20261112 ZJH 取它的列
            pick.dAngleDeg = dAng;    // 20261112 ZJH 取它的角度
        }
    }
    return pick;   // 20261112 ZJH 交回
}

// 20261031 ZJH 构造：注册表交给专用执行器
LocalTemplateEvaluator::LocalTemplateEvaluator(const vision::ToolRegistry& registry) : m_runner(registry), m_registry(registry) {}

// 20261031 ZJH 评估一张图：包成一帧，在流程拷贝上同步跑到目标节点，再从标量表取分数、角度与个数
EvalOutcome LocalTemplateEvaluator::evaluate(const EvalTarget& target, const HalconCpp::HImage& hoImage) {
    // 20261011 ZJH 这条线程第一次跑：设 HALCON 线程预算（tsp_thread_num 是线程专属的；不设会与产线工位抢全部核）
    thread_local bool tl_bBudget = false;
    if (!tl_bBudget) {  // 20261031 ZJH 本线程还没设过预算
        QString strErr;  // 20261031 ZJH 设预算失败时的原因
        // 20261031 ZJH 与本地执行器工作线程同一个预算，给本线程设 HALCON 线程数
        if (!vision::HalconEngine::setThreadNum(LocalFlowRunner::kHalconThreadBudget, &strErr)) {
            // 20261031 ZJH 失败只记警告，评估照常进行
            QZ_LOGW("TemplateEval", QStringLiteral("回测线程设 HALCON 线程预算失败：%1").arg(strErr));
        }
        tl_bBudget = true;  // 20261031 ZJH 成败都记为已试过，本线程不再重设
    }
    auto pFrame = std::make_shared<abi::Frame>();   // 20261011 ZJH 这一张当一帧
    pFrame->hoImage = hoImage;                      // 20261031 ZJH 帧里放要评估的那张图
    pFrame->nTsUs = foundation::nowUs();          // 20261031 ZJH 时间戳取当前时刻
    pFrame->strCamera = QStringLiteral("模板制作");   // 20261011 ZJH 帧来源名（i18n: skip）
    pFrame->source = abi::TriggerSource::Software;  // 20261031 ZJH 触发来源记为软触发
    LocalRunRequest req;                 // 20261031 ZJH 交给执行器的一次试跑请求
    req.flow = prepareEvalFlow(target.flow, target.strNode, target.overrides);  // 20261031 ZJH 用改过的流程拷贝
    // 20261110 ZJH 用户 11-10「没有卡尺曲线图，检测工位是有的」：目标节点的规格里有「输出幅值曲线」开关（卡尺、拟合直线）就在这份拷贝里打开——
    // 同检测工位试跑（FlowEditController 试跑请求里那一段）：只改评估拷贝，方案不动、产线照旧关着
    if (vision::FlowNode* pTarget = req.flow.node(target.strNode)) {
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pTarget->strType)) {
            if (spec.strKey != QLatin1String("outputProfile")) continue;
            pTarget->params.set(QStringLiteral("outputProfile"), true);   // 有这个开关：打开
            break;
        }
    }
    req.strStation = target.strStation;  // 20261031 ZJH 工位名照抄
    req.strStopAfter = target.strNode;   // 20261011 ZJH 跑到目标节点为止
    req.pFrame = pFrame;                 // 20261031 ZJH 喂这一帧
    req.strCalibration = target.strCalibration;  // 20261031 ZJH 与产线同一份标定文件
    req.mapCameraCalibrations = target.mapCameraCalibrations;   // 20261111 ZJH P4：其余相机各自的标定
    req.strPrimaryCamera = target.strPrimaryCamera;             // 20261111 ZJH P4：主相机名
    req.nCameras = target.nCameras;                              // 20261111 ZJH P4：相机总数
    const LocalRunResult res = m_runner.runSync(req);  // 20261031 ZJH 在本线程（回测作业线程）上同步跑
    EvalOutcome o;    // 20261031 ZJH 本次评估结果，缺省是没跑成
    o.view = res.view;  // 20261031 ZJH 显示数据无论成败都带回
    if (!res.bOk) {   // 20261011 ZJH 流程没走完（实例化失败、训练失败……）
        // 20261031 ZJH 执行器没给原因就写「没跑成」
        o.strError = res.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::TemplateEval", "没跑成") : res.strError;
        return o;     // 20261031 ZJH 没跑成，直接返回
    }
    for (const vision::NodeReport& nr : res.report.nodes) {  // 20261031 ZJH 在节点报告里找目标节点
        if (nr.strName != target.strNode) continue;          // 20261031 ZJH 只看目标节点
        // 20261011 ZJH 目标节点自己报错（未训练、读不到参考图……）：没跑成；Ok / NotFound 都算跑成（找没找到看分数）
        if (nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::NotFound) {
            // 20261031 ZJH 原因优先用算子写的报错，没有就用状态名
            o.strError = nr.strErr.isEmpty() ? QString::fromLatin1(abi::toolStatusName(nr.status)) : nr.strErr;
            return o;  // 20261031 ZJH 目标节点报错，按没跑成返回
        }
    }
    o.bRan = true;     // 20261031 ZJH 走到这里说明目标节点跑成了
    {   // 20261110 ZJH 曲线数据：这一跑目标节点写了哪几项就带回哪几项
        const QVariantList lstWave = res.scalars.value(target.strNode + QStringLiteral(".wave"));
        if (!lstWave.isEmpty() && !lstWave.first().toMap().isEmpty()) o.mapChart.insert(QStringLiteral("wave"), lstWave.first());
        for (const char* pszKey : {"profile", "profileLen", "edgePos", "edgeAmp"}) {
            const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + QLatin1String(pszKey));
            if (!lst.isEmpty()) o.mapChart.insert(QLatin1String(pszKey), lst);
        }
    }
    {   // 20261111 ZJH S2 修：穴位结果（只收核对要读的两项；不是穴位模式这两项为空，不存）
        for (const char* pszKey : {"cavityFilled", "outside"}) {
            const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + QLatin1String(pszKey));
            if (!lst.isEmpty()) o.mapCavity.insert(QLatin1String(pszKey), lst);
        }
    }
    o.lstInputBase = res.report.inputBases.value(target.strNode);   // 20261110 ZJH Mark 工具链走查：目标节点看到的输入基准（执行器试跑时记）
    bool bStatusOk = false;   // 20261105 ZJH P6-2 目标节点状态是 Ok（几何定位判找到要它）
    for (const vision::NodeReport& nr : res.report.nodes) {  // 20261031 ZJH 再过一遍报告，取目标节点的耗时
        if (nr.strName != target.strNode) continue;
        o.nUs = nr.nUs;   // 20261026 ZJH P2-t2：目标节点的耗时（效果条的「查找 x ms」）
        bStatusOk = nr.status == abi::ToolStatus::Ok;
    }
    if (target.bLocator) {   // 20261105 ZJH P6-2 几何定位：按对位端口的口径判找到，读出位置与角度
        // 20261105 ZJH 取一个有限数（键空 / 没有 / 不是数 = 假）
        const auto fnNum = [&res, &target](const QString& strKey, double* pOut) {
            if (strKey.isEmpty()) return false;
            const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + strKey);
            if (lst.isEmpty()) return false;
            bool bConv = false;
            const double d = lst.first().toDouble(&bConv);
            if (!bConv || !std::isfinite(d)) return false;
            *pOut = d;
            return true;
        };
        double dX = 0.0, dY = 0.0, dFlag = 1.0, dOk = 1.0, dCount = 1.0, dAngle = 0.0;   // 20261105 ZJH 读到的数
        const bool bX = fnNum(target.strXKey, &dX);   // 20261105 ZJH 有 x
        const bool bY = fnNum(target.strYKey, &dY);   // 20261105 ZJH 有 y
        const bool bFoundFalse = fnNum(target.strFoundKey, &dFlag) && dFlag == 0.0;   // 20261105 ZJH 匹配类没找到
        const bool bOkFalse = fnNum(QStringLiteral("ok"), &dOk) && dOk == 0.0;      // 20261105 ZJH 节点自己判 NG（判定档超限等）
        const bool bCountZero = fnNum(target.strCountKey, &dCount) && dCount <= 0.0;  // 20261105 ZJH Blob 一个斑都没有
        o.bFound = bStatusOk && bX && bY && !bFoundFalse && !bOkFalse && !bCountZero;
        if (bX && bY) {   // 20261105 ZJH 位置（没找到也给：图上看得出差在哪）
            o.dX = dX;
            o.dY = dY;
        }
        o.dAngleDeg = fnNum(target.strAngleKey, &dAngle) ? (target.bNegateAngle ? -dAngle : dAngle) : std::numeric_limits<double>::quiet_NaN();
        o.nCount = !target.strCountKey.isEmpty() && fnNum(target.strCountKey, &dCount) ? static_cast<int>(dCount) : (o.bFound ? 1 : 0);
        o.dScore = o.bFound ? 1.0 : 0.0;    // 20261105 ZJH 没有分数：找到记 1
        o.dThreshold = target.dThreshold;
        return o;
    }
    {   // 20261026 ZJH P2-t2：角度（度）与个数——效果条的针与结论；字段同形状匹配 / 灰度 / 形变（没有就留缺省）
        // 20261031 ZJH 目标节点的角度标量（键为「节点.angle」）
        const QVariantList lstAngle = res.scalars.value(target.strNode + QStringLiteral(".angle"));
        if (!lstAngle.isEmpty()) o.dAngleDeg = lstAngle.first().toDouble();  // 20261031 ZJH 先取节点标量里的第一个（没有保持 NaN）；下面认出多实例里分数最高的那个后，三列都可用就换成它的
        // 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：找到的位置（定位点落在这张图的哪：x = 列、y = 行）——模板页据此把模型框挪到找到的地方；
        // 同样先取标量里的第一个，下面按分数最高那个实例改写（20261112 ZJH）
        const QVariantList lstRow = res.scalars.value(target.strNode + QStringLiteral(".row"));
        const QVariantList lstCol = res.scalars.value(target.strNode + QStringLiteral(".col"));
        if (!lstRow.isEmpty() && !lstCol.isEmpty()) {
            o.dY = lstRow.first().toDouble();
            o.dX = lstCol.first().toDouble();
        }
        // 20261031 ZJH 目标节点找到的个数（键为「节点.count」）
        const QVariantList lstCount = res.scalars.value(target.strNode + QStringLiteral(".count"));
        if (!lstCount.isEmpty()) o.nCount = lstCount.first().toInt();        // 20261031 ZJH 有就取，没有保持 0
    }
    double dScore = 0.0;   // 20261011 ZJH 多实例取最高；单实例取 score
    bool bHave = false;    // 20261031 ZJH 多实例分数里取到过值
    if (!target.strScoresKey.isEmpty()) {  // 20261031 ZJH 配了多实例分数字段
        // 20261031 ZJH 各实例的分数列表
        const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + target.strScoresKey);
        for (const QVariant& v : lst) {    // 20261031 ZJH 逐个实例比，留最高分
            dScore = bHave ? std::max(dScore, v.toDouble()) : v.toDouble();  // 20261031 ZJH 第一个直接取，之后取大
            bHave = true;                  // 20261031 ZJH 已取到至少一个
        }
        // 20261112 ZJH 用户走查现象 E + P1b I1：示教了穴位后节点把 row / col / angle 写成「第一个有料的穴」那一件，而分数取各穴最高——状态行的分数与角度来自不同的件
        //（红框平移用的位置也是）。按分数列认出最高分的那个实例，分数、位置、角度都取它（三列都可用才一起取，否则全保留上面按标量取的第一个）；
        // 第一个分数是 NaN 时以认出来的有效最高分为准（不让 NaN 一直压着）。节点按行 / 列排序（sortBy）时标量取的是排序后的第一个，这里取的是最高分那个——显示口径统一为最高分
        const QString strPre = target.strNode + QLatin1Char('.');   // 20261112 ZJH 结果表键前缀
        const EvalInstancePick pick = pickEvalInstance(lst, res.scalars.value(strPre + QStringLiteral("rows")), res.scalars.value(strPre + QStringLiteral("cols")),
                                                       res.scalars.value(strPre + QStringLiteral("angles")), target.dThreshold);
        // 20261112 ZJH 遗留修 4：分数也取显示用的那一件（产线下游取的）——它过门限当且仅当最高分过门限，「找没找到」的结论不变
        if (pick.nShown >= 0) dScore = pick.dShownScore;
        if (pick.bPose) {                            // 20261112 ZJH 三列都可用：位置与角度同取最高分那个实例
            o.dY = pick.dRow;
            o.dX = pick.dCol;
            o.dAngleDeg = pick.dAngleDeg;
        }
        o.dMaxAbsAngleDeg = pick.dMaxAbsAngleDeg;    // 20261112 ZJH 所有实例里最大的 |角|（回测写自动角度范围用；没有逐实例角度列 = NaN）
    }
    if (!bHave) {  // 20261031 ZJH 没有多实例分数：退回单实例分数字段
        // 20261031 ZJH 单实例分数（缺省键为「score」）
        const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + target.strScoreKey);
        if (!lst.isEmpty()) dScore = lst.first().toDouble();  // 20261031 ZJH 有就取第一个，没有按 0 分
    }
    o.dScore = dScore;                  // 20261031 ZJH 写回分数
    o.dThreshold = target.dThreshold;   // 20261026 ZJH P2-t2 评审 I4：效果条的判定线与这里同一个数
    o.bFound = dScore >= target.dThreshold;  // 20261031 ZJH 分数不低于门限才算找到
    // 20261106 ZJH 现场简化 P1b：要收集实例时，按 rows / cols / scores 三列逐个收（三列长短不一按最短的），再按分数从高到低、截到上限
    if (target.nCollectInstances > 0) {
        const QString strPre = target.strNode + QLatin1Char('.');                          // 20261106 ZJH 结果表键前缀
        const QVariantList lstRows = res.scalars.value(strPre + QStringLiteral("rows"));   // 20261106 ZJH 各实例的行
        const QVariantList lstCols = res.scalars.value(strPre + QStringLiteral("cols"));   // 20261106 ZJH 各实例的列
        const QVariantList lstScores = res.scalars.value(strPre + QStringLiteral("scores"));   // 20261106 ZJH 各实例的分数
        const qsizetype n = std::min({lstRows.size(), lstCols.size(), lstScores.size()});    // 20261106 ZJH 能配齐的个数
        for (qsizetype i = 0; i < n; ++i) {
            o.vecInstances.push_back(EvalOutcome::Instance{lstRows.at(i).toDouble(), lstCols.at(i).toDouble(), lstScores.at(i).toDouble()});
        }
        // 20261106 ZJH 分数从高到低（同分保持原顺序）
        std::stable_sort(o.vecInstances.begin(), o.vecInstances.end(), [](const EvalOutcome::Instance& a, const EvalOutcome::Instance& b) { return a.dScore > b.dScore; });
        if (o.vecInstances.size() > target.nCollectInstances) o.vecInstances.resize(target.nCollectInstances);   // 20261106 ZJH 截到上限
    }
    return o;  // 20261031 ZJH 返回跑成的评估结果
}

// 20261011 ZJH 作业线程上的干活对象：评估器只在这条线程上用
class TemplateBacktestWorker : public QObject {
    Q_OBJECT
public:
    // 20261031 ZJH 构造：接管评估器，与作业对象共用同一个停止标志
    TemplateBacktestWorker(std::unique_ptr<ITemplateEvaluator> pEval, std::shared_ptr<std::atomic_bool> pStop)
        : m_pEval(std::move(pEval)), m_pStop(std::move(pStop)) {}
    std::unique_ptr<ITemplateEvaluator> m_pEval;   // 评估器
    std::shared_ptr<std::atomic_bool>   m_pStop;   // 停止标志
};

namespace {
// 20261011 ZJH Q2c 评审 F5：评估器里的任何异常都接住、当这一张没跑成。插件训练（实例化 / applyParams）可能抛——候选参数与新图
// 正是最容易让它抛的输入；不接的话异常穿出作业线程的事件循环，MSVC 下 std::terminate 带走整个进程（产线也在这个进程里），
// 就算没走到那一步，结果也永远不发、页面卡在「训练中」。同 LocalFlowRunnerWorker::runAndReport 的兜底
// 20261011 ZJH Q2c 评审 F12：分数是 NaN（BV 找不到时就是 NaN）按 0 分、不过线——不然说明里写「最高只有 nan」
EvalOutcome safeEvaluate(ITemplateEvaluator* pEval, const EvalTarget& target, const HalconCpp::HImage& hoImage) {
    EvalOutcome o;  // 20261031 ZJH 评估结果，出异常时重置成空的
    try {           // 20261031 ZJH 接住评估器里的任何异常
        o = pEval->evaluate(target, hoImage);  // 20261031 ZJH 正常评估
    } catch (...) {          // 20261031 ZJH 任何异常都当这一张没跑成
        o = EvalOutcome();   // 20261011 ZJH 半截结果不要
        // 20261031 ZJH 原因写上异常的文字描述
        o.strError = QCoreApplication::translate("quartz::ui::TemplateEval", "评估出错：%1").arg(vision::describeCurrentException());
    }
    if (std::isnan(o.dScore)) {  // 20261031 ZJH 分数是 NaN（如 BV 没找到）
        o.dScore = 0.0;          // 20261031 ZJH 按 0 分记
        o.bFound = false;        // 20261031 ZJH 也不算找到
    }
    return o;                    // 20261031 ZJH 返回兜过底的结果
}
// 20261011 ZJH 读一张样本图；失败交回假并写原因
bool readSample(const QString& strPath, HalconCpp::HImage* pOut, QString* pErr) {
    try {  // 20261031 ZJH HALCON 读图失败会抛异常
        pOut->ReadImage(strPath.toStdString().c_str());  // 20261031 ZJH 按路径读进调用方给的图对象
        return true;  // 20261031 ZJH 读成功
    } catch (HalconCpp::HException& e) {                 // 20261031 ZJH 读图失败
        // 20261031 ZJH 调用方要原因才写：带上 HALCON 的报错文字
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateEval", "读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 读失败
    }
}
}   // namespace

// 20261031 ZJH 构造：注册跨线程信号的参数类型，起作业线程，把干活对象挪过去
TemplateBacktestJob::TemplateBacktestJob(std::unique_ptr<ITemplateEvaluator> pEvaluator, QObject* pParent)
    : QObject(pParent), m_pStop(std::make_shared<std::atomic_bool>(false)) {
    // 20261031 ZJH 注册信号参数类型，排队跨线程投递时才能拷贝
    qRegisterMetaType<quartz::ui::BacktestInputs>("quartz::ui::BacktestInputs");
    qRegisterMetaType<quartz::ui::EvalOutcome>("quartz::ui::EvalOutcome");  // 20261031 ZJH 单张评估结果的类型同样注册
    m_pThread = new QThread();   // 20261011 ZJH 不挂父对象：析构里先 wait 再删
    m_pThread->setObjectName(QStringLiteral("TemplateBacktest"));           // 20261031 ZJH 线程起名，调试与崩溃报告里认得出
    m_pWorker = new TemplateBacktestWorker(std::move(pEvaluator), m_pStop);  // 20261031 ZJH 干活对象接管评估器，共用停止标志
    m_pWorker->moveToThread(m_pThread);  // 20261031 ZJH 挪到作业线程，投给它的活都在那条线程上跑
    // 20261011 ZJH Q2c 评审 F5：这条线程跑真算子（离线训练），同 LocalFlowRunner 装崩溃守卫（MSVC 的 set_terminate 按线程生效）：
    // 出事时有 dump 与遗言。线程一起来（started，直连）就在它自己身上装
    connect(m_pThread, &QThread::started, m_pWorker, [] { foundation::CrashGuard::installForCurrentThread(); }, Qt::DirectConnection);
    m_pThread->start();  // 20261031 ZJH 起线程，进事件循环等活
}

// 20261031 ZJH 析构：先请求停止，再退出并等线程，最后删干活对象与线程
TemplateBacktestJob::~TemplateBacktestJob() {
    m_pStop->store(true);   // 20261011 ZJH 让在跑的回测在下一张之前收手
    m_pThread->quit();      // 20261031 ZJH 让作业线程的事件循环在手头的活做完后退出
    m_pThread->wait();      // 20261011 ZJH 等线程收尾（在跑的那一张跑完）
    delete m_pWorker;       // 20261011 ZJH 线程已停：在本线程删干活对象安全
    delete m_pThread;       // 20261031 ZJH 线程对象没挂父对象，要自己删
}

void TemplateBacktestJob::stop() { m_pStop->store(true); }  // 20261031 ZJH 只置停止标志，两张之间才生效

// 20261031 ZJH 投一次单张评估到作业线程：忙则拒，结果经「evalFinished」带着 nToken 回到界面线程
bool TemplateBacktestJob::startEval(const EvalTarget& target, const HalconCpp::HImage& hoImage, int nToken) {
    if (m_bBusy.exchange(true)) return false;   // 20261011 ZJH 忙：拒
    m_pStop->store(false);                      // 20261031 ZJH 清掉上次留下的停止请求
    TemplateBacktestWorker* pWorker = m_pWorker;  // 20261031 ZJH 拷一份指针给作业线程上的 lambda 用
    QPointer<TemplateBacktestJob> pJob(this);     // 20261031 ZJH 弱引用：结果回来时作业对象可能已被删
    // 20261031 ZJH 排队投到干活对象所在的作业线程上执行
    QMetaObject::invokeMethod(
        m_pWorker,
        [pWorker, pJob, target, hoImage, nToken]() {
            const EvalOutcome o = safeEvaluate(pWorker->m_pEval.get(), target, hoImage);   // 20261011 ZJH 作业线程上跑（异常兜底，Q2c 评审 F5）
            // 20261011 ZJH 结果投回作业对象所在线程（界面线程），在那里清忙、发信号
            QMetaObject::invokeMethod(
                pJob.data(),
                [pJob, nToken, o]() {
                    if (!pJob) return;  // 20261031 ZJH 作业对象已删：结果丢弃
                    pJob->m_bBusy.store(false);  // 20261031 ZJH 先清忙，收信号的一方可以马上投下一次
                    emit pJob->evalFinished(nToken, o);  // 20261031 ZJH 带着原样的令牌发出结果
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
    return true;  // 20261031 ZJH 已投出
}

// 20261031 ZJH 投一次回测到作业线程：训练图、线上一批、候选一批依次跑，进度与结果经信号回界面线程
bool TemplateBacktestJob::startBacktest(const BacktestRequest& req) {
    if (m_bBusy.exchange(true)) return false;  // 20261031 ZJH 已有活在跑：拒
    m_pStop->store(false);                     // 20261031 ZJH 清掉上次留下的停止请求
    TemplateBacktestWorker* pWorker = m_pWorker;  // 20261031 ZJH 拷一份干活对象指针给 lambda
    QPointer<TemplateBacktestJob> pJob(this);     // 20261031 ZJH 弱引用：回报时作业对象可能已删
    // 20261031 ZJH 整个回测作为一个活排队投到作业线程
    QMetaObject::invokeMethod(
        m_pWorker,
        [pWorker, pJob, req]() {
            // 20261031 ZJH 停止标志（与作业对象共用），每张之前看一次
            const std::shared_ptr<std::atomic_bool> pStop = pWorker->m_pStop;
            // 20261031 ZJH 把进度排队投回界面线程，在那边发「progress」
            const auto postProgress = [pJob](int nDone, int nTotal) {
                QMetaObject::invokeMethod(  // 20261031 ZJH 投到作业对象所在线程，对象已删就不发
                    pJob.data(), [pJob, nDone, nTotal]() { if (pJob) emit pJob->progress(nDone, nTotal); }, Qt::QueuedConnection);
            };
            // 20261031 ZJH 收尾：把收集好的输入投回界面线程，清忙后发「backtestFinished」
            const auto finish = [pJob](const BacktestInputs& in) {
                QMetaObject::invokeMethod(  // 20261031 ZJH 排队投到作业对象所在线程
                    pJob.data(),
                    [pJob, in]() {
                        if (!pJob) return;  // 20261031 ZJH 作业对象已删：结果丢弃
                        pJob->m_bBusy.store(false);  // 20261031 ZJH 先清忙再发信号
                        emit pJob->backtestFinished(in);  // 20261031 ZJH 判据由收信号的一方跑
                    },
                    Qt::QueuedConnection);
            };
            BacktestInputs in;  // 20261031 ZJH 交给判据的输入，边跑边填
            in.bHasOnline = req.bHasOnline;  // 20261031 ZJH 以下照抄请求里判据要用的字段
            in.dThreshold = req.candidate.dThreshold;  // 20261031 ZJH 门限取候选的
            in.strTrainLabel = req.strTrainLabel;      // 20261031 ZJH 训练图来源，摘要里写
            in.roi = req.roi;                // 20261031 ZJH 候选模型框，解释训练图失败用
            in.bHasMask = req.bHasMask;      // 20261031 ZJH 候选有没有掩模
            in.hoMask = req.hoMask;          // 20261031 ZJH 候选掩模
            in.strWhat = req.strWhat;               // 20261031 ZJH 找的是什么，写进说明
            in.strSampleNote = req.strSampleNote;   // 20261011 ZJH Q2c 评审 F13
            const int nN = static_cast<int>(req.lstSamples.size());  // 20261031 ZJH 样本张数
            const int nTotal = 1 + (req.bHasOnline ? nN : 0) + nN;   // 20261011 ZJH 训练图一次 + 线上一批 + 候选一批
            int nDone = 0;  // 20261031 ZJH 已完成的评估次数，给进度用
            // 20261011 ZJH ① 候选跑训练图（候选在这一步训出模型、落在候选主干下）
            in.train = safeEvaluate(pWorker->m_pEval.get(), req.candidate, req.hoTrain);   // 20261011 ZJH Q2c 评审 F5
            postProgress(++nDone, nTotal);  // 20261031 ZJH 训练图这一次算一步
            if (pStop->load()) {            // 20261031 ZJH 训练图跑完时已被叫停
                in.bStopped = true;         // 20261031 ZJH 标记被停止
                finish(in);                 // 20261031 ZJH 带着已有结果收尾
                return;                     // 20261031 ZJH 不再跑样本
            }
            if (!in.train.bRan || !in.train.bFound) {   // 20261011 ZJH 训练图都不过：样本不用跑
                finish(in);                 // 20261031 ZJH 只带训练图结果收尾
                return;                     // 20261031 ZJH 样本一张都不跑
            }
            in.samples.resize(nN);          // 20261031 ZJH 每张样本一格，线上与候选的结果填在同一格
            for (int i = 0; i < nN; ++i) in.samples[i].strPath = req.lstSamples.at(i);  // 20261031 ZJH 先填好各格的样本路径
            // 20261011 ZJH ② 线上版本一批、③ 候选一批（同一批里不来回切参数；图按需读、用完即放，不一次占几张 20 MP 的内存）
            for (int nPass = req.bHasOnline ? 0 : 1; nPass < 2; ++nPass) {
                const EvalTarget& t = nPass == 0 ? req.online : req.candidate;          // 20261031 ZJH 第 0 遍跑线上版本，第 1 遍跑候选
                for (int i = 0; i < nN; ++i) {  // 20261031 ZJH 这一遍逐张跑全部样本
                    if (pStop->load()) {        // 20261031 ZJH 每张之前看停止标志
                        in.bStopped = true;     // 20261031 ZJH 标记被停止
                        finish(in);             // 20261031 ZJH 带着跑到一半的结果收尾
                        return;                 // 20261031 ZJH 剩下的不跑
                    }
                    BacktestSample& s = in.samples[i];  // 20261031 ZJH 这张样本的结果格
                    HalconCpp::HImage img;              // 20261031 ZJH 本张的图，出这一轮循环即放
                    QString strErr;                     // 20261031 ZJH 读图失败的原因
                    if (!readSample(s.strPath, &img, &strErr)) {  // 20261031 ZJH 按需现读这一张
                        s.strError = strErr;   // 20261011 ZJH 读不了：两边都记没跑成（判据里跳过）
                    } else {                   // 20261031 ZJH 读到了：用这一遍的版本评估
                        const EvalOutcome o = safeEvaluate(pWorker->m_pEval.get(), t, img);   // 20261011 ZJH Q2c 评审 F5
                        if (nPass == 0) {      // 20261031 ZJH 线上版本那一遍：填旧结果
                            s.bOldRan = o.bRan;  // 20261031 ZJH 线上版本跑成没有
                            s.bOldFound = o.bFound;  // 20261031 ZJH 线上版本找到没有
                            s.dOld = o.dScore;       // 20261031 ZJH 线上版本分数
                        } else {                     // 20261031 ZJH 候选那一遍：填新结果
                            s.bNewRan = o.bRan;      // 20261031 ZJH 候选跑成没有
                            s.bNewFound = o.bFound;  // 20261031 ZJH 候选找到没有
                            s.dNew = o.dScore;              // 20261031 ZJH 候选分数
                            s.dNewAngleDeg = o.autoAngleDeg();   // 20261026 ZJH P2-t3：实拍定角度范围用；20261112 ZJH P1b I1：取这张图上所有实例里最大的 |角|（不是显示用的那一个）
                        }
                        if (!o.bRan && s.strError.isEmpty()) s.strError = o.strError;  // 20261031 ZJH 没跑成就记原因，已有原因不覆盖
                    }
                    postProgress(++nDone, nTotal);  // 20261031 ZJH 每张算一步
                }
            }
            finish(in);  // 20261031 ZJH 两遍都跑完：收尾交回
        },
        Qt::QueuedConnection);
    return true;         // 20261031 ZJH 已投出
}

}   // namespace quartz::ui

#include "TemplateEval.moc"
