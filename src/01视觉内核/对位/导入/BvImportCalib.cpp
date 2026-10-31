// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：导入标定级数据（07 §7）——JobCalibs/JobCalibs.xml（标定总表）、
// JobCalibs/NNN/JobCalib.xml（标定参数 CalibParam<k> 与结果 CalibedResult<c>）、CalibMoveImagePos.xml（图像尺寸）、标定模板目录。
// 读取规则按 BV LoadCalibDataInfo（VBA:19422-20444）：
//   · 必需（goto LoadFailed）：四个顶层键、CalibParam<k>（k < N）、CalibedResult<c>（c < N ×（1 + 扩展数））、Valid、PlatTM、PlatTMH、
//     MarkPlatCoord、MarkImgCoord、PlatAxisPos、Anlge（原拼写）、CamTM、CamPlatAxisPos/CamPlatType（必须与平台表一致，S-CFG-15）；
//   · 段内 A00..A11、h0..h8、p0..p14、RMS 是「找了不查」：缺了 BV 读当前元素，值未定义 → 假缺省。h / p 是每槽重新清零的
//     局部数组（h[j]=0.0 后读进 dValue 再赋回），A / RMS 读进函数级临时变量 dValue（初值 0）：都**不**沿用上一槽，
//     假缺省一律取 0.0 并提示对照 BV 核对（QF-07）；
//   · 标定参数对象、结果对象**跨位置 / 跨槽复用**（X-97【兼】）：「if (FindElem) 读」形式的可选键缺失时沿用上一位置 / 上一槽的值，
//     这里逐位复现；但 BV 显式给缺省的键不沿用——PlatRefineOffset / H1 / H2 缺失（段缺或段内 X / Y 缺）置 0
//     （VBA:19863-19868、19915、19949），CalibParam<k> 的 CalibMarkPatternMode 缺失置 0 = 传统模板标定（VBA:19662-19670）。
#include "BvImportInternal.h"
#include "AlignHomography.h"    // sanitizeHomographyDof：H 自由度配置值清洗（S-CAL-01）
#include <QCoreApplication>     // QCoreApplication::translate：报错与报告在产生处翻译
#include <QJsonArray>           // 模板记录数组
#include <algorithm>            // std::max
#include <climits>              // INT_MIN / INT_MAX

namespace quartz::align::bvimport {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxRefineTimes = 1000;   // 20261005 ZJH 求精次数上限（与 align 数据同口径）
constexpr int kMaxDelayMs = 600000;     // 20261005 ZJH 延时上限（ms）
constexpr int kMaxSlots = 64;           // 20261005 ZJH 结果槽数上限（16 位置 ×（1 + 3 扩展））

// 20261005 ZJH 「找了不查」元素的假缺省提示（不沿用上一槽：BV 每槽重新赋值，见文件头）
QString fakeZeroHint() {
    return QCoreApplication::translate("BvImport", "取 0.0、不沿用上一槽（BV 每槽先清零或读进临时变量），请按 QF-07 对照 BV 核对");   // 20261005 ZJH 返回提示
}

// 20261005 ZJH 读一个 3×3 矩阵（h<prefix>0..h<prefix>8，行主序）。键「找了不查」→ 假缺省：BV 的 h[] 是每槽清零的局部数组，取 0.0
bool readMatrix9(BvXmlIn& in, const QString& strPrefix, Homography* pOut, QString* pErr) {
    in.setDefaultHint(fakeZeroHint());   // 20261005 ZJH 换掉向下传来的「沿用上一槽」提示
    for (int j = 0; j < 9; ++j) {        // 20261005 ZJH 9 个元素，边界 = 9
        double& dElem = pOut->arrH[static_cast<std::size_t>(j)];   // 20261005 ZJH 简写
        dElem = 0.0;                                               // 20261005 ZJH BV 先赋的 h[j]=0.0（缺键时就是它，不是上一槽的值）
        // 20261031 ZJH 读第 j 个元素，键名为 h 加前缀加下标，读错即失败
        if (!in.readDouble(QStringLiteral("h%1%2").arg(strPrefix).arg(j), BvKeyRule::FakeDefault, &dElem, pErr)) return false;
    }
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读一个 2×2 矩阵（A00、A01、A10、A11，行主序）。同上是假缺省：BV 读进函数级临时变量 dValue（初值 0）再设进矩阵，取 0.0
bool readMatrix4(BvXmlIn& in, std::array<double, 4>* pOut, QString* pErr) {
    in.setDefaultHint(fakeZeroHint());                             // 20261005 ZJH 换掉向下传来的「沿用上一槽」提示
    const char* const aszKeys[4] = {"A00", "A01", "A10", "A11"};   // 20261005 ZJH 键名
    for (int j = 0; j < 4; ++j) {                                  // 20261005 ZJH 4 个元素
        double& dElem = (*pOut)[static_cast<std::size_t>(j)];      // 20261005 ZJH 简写
        dElem = 0.0;                                               // 20261005 ZJH 假缺省取 0.0（不沿用上一槽）
        // 20261031 ZJH 读第 j 个元素，缺键取 0，读错即失败
        if (!in.readDouble(QString::fromLatin1(aszKeys[j]), BvKeyRule::FakeDefault, &dElem, pErr)) return false;
    }
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读 {X, Y}（eRule 决定缺键处置）
bool readXY(BvXmlIn& in, BvKeyRule eRule, Vec2* pOut, QString* pErr) {
    if (!in.readDouble(QStringLiteral("X"), eRule, &pOut->dX, pErr)) return false;   // 20261005 ZJH X
    if (!in.readDouble(QStringLiteral("Y"), eRule, &pOut->dY, pErr)) return false;   // 20261005 ZJH Y
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读 12 个标定移动像点（X0..X11 / Y0..Y11，各自可选，缺了沿用）
bool readMovePoints(BvXmlIn& in, std::array<Vec2, kCalibMovePointCount>* pOut, QString* pErr) {
    for (int m = 0; m < kCalibMovePointCount; ++m) {   // 20261005 ZJH 12 点，边界 = CALIBMOVEPOSNUM
        Vec2& v = (*pOut)[static_cast<std::size_t>(m)];   // 20261005 ZJH 简写
        if (!in.readDouble(QStringLiteral("X%1").arg(m), BvKeyRule::Quiet, &v.dX, pErr)) return false;   // 20261005 ZJH X
        if (!in.readDouble(QStringLiteral("Y%1").arg(m), BvKeyRule::Quiet, &v.dY, pErr)) return false;   // 20261005 ZJH Y
    }
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读一个位置的标定参数 CalibParam<k>（各键可选；*pParam 进来时是上一位置的值 = BV 的复用对象）
bool readCalibParam(Ctx& ctx, BvXmlIn& in, int nPos, CalibParam* pParam, QStringList* pUnsupported, QString* pErr) {
    CalibParam p = *pParam;   // 20261005 ZJH 从上一位置的值起（位置 0 是构造缺省 ATP:130-147）
    {
        BvXmlIn inMove = in.sub(QStringLiteral("PlatMove"));   // 20261005 ZJH 平台走位步长
        if (!inMove.readDouble(QStringLiteral("DX"), BvKeyRule::Optional, &p.poseStep.dX, pErr)) return false;    // 20261005 ZJH Δx（mm）
        if (!inMove.readDouble(QStringLiteral("DY"), BvKeyRule::Optional, &p.poseStep.dY, pErr)) return false;    // 20261005 ZJH Δy（mm）
        if (!inMove.readDouble(QStringLiteral("DD"), BvKeyRule::Optional, &p.poseStep.dDeg, pErr)) return false;  // 20261005 ZJH Δθ（度）
    }
    {
        BvXmlIn inCam = in.sub(QStringLiteral("CamMove"));     // 20261005 ZJH 相机轴步长（死代码，只为往返）
        // 20261031 ZJH 相机轴 X 步长，缺键不提示
        if (!inCam.readDouble(QStringLiteral("DX"), BvKeyRule::Quiet, &p.vCameraStep.dX, pErr)) return false;
        // 20261031 ZJH 相机轴 Y 步长，缺键不提示
        if (!inCam.readDouble(QStringLiteral("DY"), BvKeyRule::Quiet, &p.vCameraStep.dY, pErr)) return false;
    }
    if (!in.readInt(QStringLiteral("PlatCalibRefineTime"), BvKeyRule::Optional, 0, kMaxRefineTimes, &p.nRefineTimes, pErr)) return false;   // 20261005 ZJH 求精次数
    if (!in.readDouble(QStringLiteral("PlatCalibRefineMoveD"), BvKeyRule::Optional, &p.dRefineMoveDeg, pErr)) return false;               // 20261005 ZJH 求精角（度）
    if (!in.readInt(QStringLiteral("SearchDelayTime"), BvKeyRule::Optional, 0, kMaxDelayMs, &p.nSearchDelayMs, pErr)) return false;        // 20261005 ZJH 到位后延时
    {
        BvXmlIn inDis = in.sub(QStringLiteral("DistorCorrParam"));   // 20261005 ZJH 畸变校正参数（P1 只往返）
        if (!inDis.readDouble(QStringLiteral("TileX"), BvKeyRule::Quiet, &p.dTileX, pErr)) return false;            // 20261005 ZJH 格 X
        if (!inDis.readDouble(QStringLiteral("TileY"), BvKeyRule::Quiet, &p.dTileY, pErr)) return false;            // 20261005 ZJH 格 Y
        if (!inDis.readBool(QStringLiteral("EnableOutPoints"), BvKeyRule::Quiet, &p.bOutPoints, pErr)) return false;  // 20261005 ZJH 外围点
        if (!inDis.readInt(QStringLiteral("Thre"), BvKeyRule::Quiet, -1000000, 1000000, &p.nThre, pErr)) return false;   // 20261005 ZJH 阈值
        if (!inDis.readInt(QStringLiteral("IsEnableDisCor"), BvKeyRule::Quiet, 0, 1, &p.nEnableDisCor, pErr)) return false;   // 20261005 ZJH 启用
        if (p.nEnableDisCor != 0) {   // 20261005 ZJH 畸变校正启用：P1 不支持（S-CAL-13、QZ-12）
            // 20261031 ZJH 记为不支持项，报告里写明是哪个位置
            flagUnsupported(ctx, inDis.where(QStringLiteral("IsEnableDisCor")), QStringLiteral("IsEnableDisCor"),
                            QCoreApplication::translate("BvImport", "位置 %1 启用了畸变校正，暂不支持（S-CAL-13，P6）").arg(nPos), pUnsupported);
        }
    }
    // 20261005 ZJH 标定方式：BV 缺键时走 else 分支显式置 eTraditionalCalib（VBA:19662-19670），**不**沿用上一位置
    int nMark = static_cast<int>(CalibMarkPatternMode::Traditional);   // 20261005 ZJH BV 显式缺省 0
    if (in.exists(QStringLiteral("CalibMarkPatternMode"))) {           // 20261005 ZJH 写了：照读
        if (!in.readInt(QStringLiteral("CalibMarkPatternMode"), BvKeyRule::Required, 0, 4, &nMark, pErr)) return false;   // 20261005 ZJH 0..4
    } else {                                                           // 20261005 ZJH 缺键：记一条（说明不是沿用）
        // 20261031 ZJH 报告记一条缺省说明
        ctx.pReport->add(BvImportItemKind::Defaulted, in.where(QStringLiteral("CalibMarkPatternMode")),
                         QCoreApplication::translate("BvImport", "缺失，BV 显式取 0（传统模板标定），不沿用上一位置"));
    }
    p.eMarkPattern = static_cast<CalibMarkPatternMode>(nMark);   // 20261005 ZJH 范围已核
    if (nMark != 0) {   // 20261005 ZJH 二维码 / 靶标 / 手动：P6
        // 20261031 ZJH 记为不支持项，写明位置与标定方式
        flagUnsupported(ctx, in.where(QStringLiteral("CalibMarkPatternMode")), QStringLiteral("CalibMarkPatternMode"),
                        QCoreApplication::translate("BvImport", "位置 %1 的标定方式 %2 不是模板标定，暂不支持（P6）").arg(nPos).arg(nMark), pUnsupported);
    }
    // 20261005 ZJH 重新标定时会被数学库拒绝的参数（不影响已有标定结果，只提示）：负步长、求精角不在 (0, 180)（D-003、QZ-04）
    const bool bBadStep = p.poseStep.dX < 0.0 || p.poseStep.dY < 0.0 || p.poseStep.dDeg < 0.0;   // 20261005 ZJH 步长为负
    const bool bBadRefine = p.nRefineTimes > 0 && !(p.dRefineMoveDeg > 0.0 && p.dRefineMoveDeg < 180.0);   // 20261005 ZJH 求精角不可用
    if (bBadStep || bBadRefine) {  // 20261031 ZJH 步长为负或求精角不可用
        // 20261031 ZJH 只记一条告警，不拒绝导入
        ctx.pReport->add(BvImportItemKind::Warning, in.whereSelf(),
                         QCoreApplication::translate("BvImport", "步长（%1, %2, %3）或求精角 %4 在重新标定时会被拒绝（D-003 / QZ-04）；已有标定结果照用")
                                 .arg(p.poseStep.dX).arg(p.poseStep.dY).arg(p.poseStep.dDeg).arg(p.dRefineMoveDeg));
    }
    *pParam = p;   // 20261005 ZJH 输出（也是下一位置的起点）
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读一个结果槽 CalibedResult<c>（*pInfo 进来时是上一槽的值 = BV 的复用对象）
bool readCalibSlot(BvXmlIn& in, int nCamPlatType, CalibInfo* pInfo, QJsonObject* pExtra, QString* pErr) {
    CalibInfo c = *pInfo;   // 20261005 ZJH 从上一槽的值起（槽 0 是构造缺省：H 单位阵、Valid=false）
    if (!in.readBool(QStringLiteral("Valid"), BvKeyRule::Required, &c.bValid, pErr)) return false;   // 20261005 ZJH 有效（必需）
    {
        BvXmlIn inTm(nullptr, in.file(), QString(), in.report());                      // 20261005 ZJH 旧 2×2（九点结果恒单位阵）
        if (!in.subRequired(QStringLiteral("PlatTM"), &inTm, pErr)) return false;      // 20261005 ZJH 必需
        if (!readMatrix4(inTm, &c.arrA, pErr)) return false;                           // 20261005 ZJH A00..A11
        BvXmlIn::keepRest(pExtra, QStringLiteral("PlatTM"), inTm);                     // 20261005 ZJH 未知键原样
    }
    {
        BvXmlIn inH(nullptr, in.file(), QString(), in.report());                       // 20261005 ZJH 像素偏移 → 平台偏移的单应 H
        if (!in.subRequired(QStringLiteral("PlatTMH"), &inH, pErr)) return false;      // 20261005 ZJH 必需
        if (!readMatrix9(inH, QString(), &c.h, pErr)) return false;                    // 20261005 ZJH h0..h8（按读到的 6 位小数原样，S-CFG-04）
        BvXmlIn::keepRest(pExtra, QStringLiteral("PlatTMH"), inH);                     // 20261031 ZJH 段里没认出的键原样留进 extra
    }
    {
        bool bFound = false;                                                           // 20261005 ZJH 段在不在
        BvXmlIn inH1 = in.sub(QStringLiteral("PlatTMH1"), &bFound);                    // 20261005 ZJH 全局靶标：图像 → 靶标（P6，往返）
        if (bFound && !readMatrix9(inH1, QStringLiteral("1"), &c.h1, pErr)) return false;   // 20261005 ZJH h10..h18
        BvXmlIn inH2 = in.sub(QStringLiteral("PlatTMH2"), &bFound);                    // 20261005 ZJH 靶标 → 平台
        if (bFound && !readMatrix9(inH2, QStringLiteral("2"), &c.h2, pErr)) return false;   // 20261005 ZJH h20..h28
        BvXmlIn inH3 = in.sub(QStringLiteral("PlatTMH3"), &bFound);                    // 20261005 ZJH 高低平面映射（死代码，往返）
        if (bFound && !readMatrix9(inH3, QStringLiteral("3"), &c.h3, pErr)) return false;   // 20261005 ZJH h30..h38
    }
    {
        bool bFound = false;                                                           // 20261005 ZJH 段在不在
        BvXmlIn inDis = in.sub(QStringLiteral("DistorCorrResult"), &bFound);           // 20261005 ZJH 畸变结果 p0..p14 + RMS（往返）
        if (bFound) {                                                                  // 20261005 ZJH 在才读（段内「找了不查」；段缺失则沿用上一槽，X-97）
            inDis.setDefaultHint(fakeZeroHint());                                      // 20261005 ZJH p[] 每槽清零、RMS 读进临时变量：不沿用上一槽
            for (int j = 0; j < kDistortionParamCount; ++j) {                          // 20261005 ZJH 15 个参数
                double& dElem = c.distortion.arrP[static_cast<std::size_t>(j)];        // 20261005 ZJH 简写
                dElem = 0.0;                                                           // 20261005 ZJH BV 先赋的 p[j]=0.0
                // 20261031 ZJH 读第 j 个畸变参数，缺键取 0
                if (!inDis.readDouble(QStringLiteral("p%1").arg(j), BvKeyRule::FakeDefault, &dElem, pErr)) return false;
            }
            c.distortion.dRms = 0.0;                                                   // 20261005 ZJH 假缺省取 0.0
            if (!inDis.readDouble(QStringLiteral("RMS"), BvKeyRule::FakeDefault, &c.distortion.dRms, pErr)) return false;   // 20261005 ZJH RMS
        }
    }
    {
        // 20261005 ZJH 求精增量 g 与全局靶标 H1 / H2 最大误差：BV 已注释掉必需检查，缺失时显式置 0（段缺两项都置 0、段在缺哪项置哪项），
        // **不**沿用上一槽（VBA:19863-19868、19915、19949）。vRefineOffset 进标定评价（求精行），沿用会让槽 1 起的评价误判
        const QString strZeroHint = QCoreApplication::translate("BvImport", "BV 缺键显式置 0，不沿用上一槽");   // 20261005 ZJH 报告提示
        BvXmlIn inRef = in.sub(QStringLiteral("PlatRefineOffset"));                    // 20261005 ZJH 求精增量 g
        inRef.setDefaultHint(strZeroHint);                                             // 20261005 ZJH 换掉「沿用上一槽」提示
        c.vRefineOffset = Vec2{};                                                      // 20261005 ZJH BV 显式缺省 (0, 0)
        if (!readXY(inRef, BvKeyRule::Optional, &c.vRefineOffset, pErr)) return false;  // 20261031 ZJH 读求精增量，读错即失败
        BvXmlIn inRef1 = in.sub(QStringLiteral("PlatRefineOffsetH1"));                // 20261005 ZJH 全局靶标 H1 最大误差（P6）
        c.vRefineOffsetH1 = Vec2{};                                                    // 20261005 ZJH BV 显式缺省 (0, 0)
        if (!readXY(inRef1, BvKeyRule::Quiet, &c.vRefineOffsetH1, pErr)) return false;  // 20261031 ZJH 读 H1 最大误差，缺键不提示
        BvXmlIn inRef2 = in.sub(QStringLiteral("PlatRefineOffsetH2"));                // 20261005 ZJH 全局靶标 H2 最大误差（P6）
        c.vRefineOffsetH2 = Vec2{};                                                    // 20261005 ZJH BV 显式缺省 (0, 0)
        if (!readXY(inRef2, BvKeyRule::Quiet, &c.vRefineOffsetH2, pErr)) return false;  // 20261031 ZJH 读 H2 最大误差，缺键不提示
    }
    {
        BvXmlIn inB(nullptr, in.file(), QString(), in.report());                       // 20261005 ZJH 基准 Mark 平台坐标 B
        if (!in.subRequired(QStringLiteral("MarkPlatCoord"), &inB, pErr)) return false;   // 20261005 ZJH 必需
        if (!readXY(inB, BvKeyRule::Required, &c.vBenchPlatform, pErr)) return false;  // 20261005 ZJH X / Y 必需
        BvXmlIn inM(nullptr, in.file(), QString(), in.report());                       // 20261005 ZJH 基准 Mark 像素 m
        if (!in.subRequired(QStringLiteral("MarkImgCoord"), &inM, pErr)) return false;    // 20261005 ZJH 必需
        if (!readXY(inM, BvKeyRule::Required, &c.vBenchImage, pErr)) return false;     // 20261005 ZJH X / Y 必需
    }
    {
        BvXmlIn inObj = in.sub(QStringLiteral("ObjectMarkImgCoord"));                  // 20261005 ZJH 12 个走位像点（评价 / 诊断用）
        if (!readMovePoints(inObj, &c.arrObjectImg, pErr)) return false;               // 20261031 ZJH 读对象侧 12 个像点
        BvXmlIn inTar = in.sub(QStringLiteral("TargetMarkImgCoord"));                  // 20261005 ZJH 目标平面像点（P6）
        if (!readMovePoints(inTar, &c.arrTargetImg, pErr)) return false;               // 20261031 ZJH 读目标侧 12 个像点
    }
    {
        BvXmlIn inQ(nullptr, in.file(), QString(), in.report());                       // 20261005 ZJH 标定基准轴位 Q
        if (!in.subRequired(QStringLiteral("PlatAxisPos"), &inQ, pErr)) return false;  // 20261005 ZJH 必需
        if (!inQ.readDouble(QStringLiteral("X"), BvKeyRule::Required, &c.axisBench.dX, pErr)) return false;   // 20261005 ZJH X
        if (!inQ.readDouble(QStringLiteral("Y"), BvKeyRule::Required, &c.axisBench.dY, pErr)) return false;   // 20261005 ZJH Y
        if (!inQ.readDouble(QStringLiteral("D"), BvKeyRule::Required, &c.axisBench.dD, pErr)) return false;   // 20261005 ZJH D
    }
    if (!in.readDouble(QStringLiteral("Anlge"), BvKeyRule::Required, &c.dImageToPlatformDeg, pErr)) return false;   // 20261005 ZJH φ（原拼写 Anlge，S-CFG-03）
    {
        BvXmlIn inCamTm(nullptr, in.file(), QString(), in.report());                   // 20261005 ZJH 相机轴 → 平台 2×2（P6）
        if (!in.subRequired(QStringLiteral("CamTM"), &inCamTm, pErr)) return false;    // 20261005 ZJH 必需
        if (!readMatrix4(inCamTm, &c.arrCamA, pErr)) return false;                     // 20261005 ZJH A00..A11
    }
    {
        BvXmlIn inCp(nullptr, in.file(), QString(), in.report());                      // 20261005 ZJH 相机平台轴位
        if (!in.subRequired(QStringLiteral("CamPlatAxisPos"), &inCp, pErr)) return false;   // 20261005 ZJH 必需
        int nType = 0;                                                                 // 20261005 ZJH 写入时的相机安装方式
        if (!inCp.readInt(QStringLiteral("CamPlatType"), BvKeyRule::Required, INT_MIN, INT_MAX, &nType, pErr)) return false;   // 20261005 ZJH 必需
        if (nType != nCamPlatType) {   // 20261005 ZJH 与平台表不一致：BV「存得进、读不出」（07 §7.2）
            // 20261031 ZJH 返回失败并写明两边的安装方式
            return fail(pErr, QCoreApplication::translate("BvImport", "%1 = %2 与平台表的相机安装方式 %3 不一致：BV 加载失败（S-CFG-15），不导入")
                                  .arg(inCp.where(QStringLiteral("CamPlatType"))).arg(nType).arg(nCamPlatType));
        }
        if (nType == 3) {              // 20261005 ZJH ShareX：BV 走 goto LoadFailed
            // 20261031 ZJH 返回失败，ShareX 不导入
            return fail(pErr, QCoreApplication::translate("BvImport", "%1 = 3（ShareX）：BV 加载失败，不导入").arg(inCp.where(QStringLiteral("CamPlatType"))));
        }
        if (nType == 1 || nType == 2) {   // 20261005 ZJH SepX / SepXY：X 必需、Y 可选（P6，往返）
            // 20261031 ZJH 相机随轴的 X 基准位，必需
            if (!inCp.readDouble(QStringLiteral("X"), BvKeyRule::Required, &c.vCamAxisBench.dX, pErr)) return false;
            // 20261031 ZJH 相机随轴的 Y 基准位，可缺
            if (!inCp.readDouble(QStringLiteral("Y"), BvKeyRule::Quiet, &c.vCamAxisBench.dY, pErr)) return false;
        }
        bool bFound = false;                                                           // 20261005 ZJH 段在不在
        BvXmlIn inCap = in.sub(QStringLiteral("CamAxisPlatformAxisPos"), &bFound);     // 20261005 ZJH 相机所在轴基准位（可选）
        if (bFound && (nType == 1 || nType == 2)) {                                    // 20261005 ZJH 只有相机随轴时有内容
            // 20261031 ZJH 相机所在轴的 X 基准位，必需
            if (!inCap.readDouble(QStringLiteral("X"), BvKeyRule::Required, &c.vCamAxisPlatformBench.dX, pErr)) return false;
            // 20261031 ZJH 相机所在轴的 Y 基准位，可缺
            if (!inCap.readDouble(QStringLiteral("Y"), BvKeyRule::Quiet, &c.vCamAxisPlatformBench.dY, pErr)) return false;
        }
    }
    const QJsonObject oRest = in.rest();                       // 20261005 ZJH 其余（CalibBoardMark*、CalibBoardSize 等全局靶标数据，P6）
    for (auto it = oRest.begin(); it != oRest.end(); ++it) {   // 20261005 ZJH 平铺进槽 extra
        pExtra->insert(it.key(), it.value());                  // 20261005 ZJH 原样
    }
    *pInfo = c;    // 20261005 ZJH 输出（也是下一槽的起点）
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读 CalibMoveImagePos.xml 的图像尺寸（可选文件：相机离线时显示标定结果用；坏了只告警）
void readImageSizes(Ctx& ctx, const QString& strRel, AlignCalibRecord* pRec) {
    BvXmlNode root;                                                   // 20261005 ZJH 元素树
    bool bExists = false;                                             // 20261005 ZJH 在不在
    QString strErr;                                                   // 20261005 ZJH 原因
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, &strErr)) {  // 20261005 ZJH 坏文件：只影响离线显示，告警
        // 20261031 ZJH 报告记一条告警，带上读不了的原因
        ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，图像尺寸按未知（%1）").arg(strErr));
        return;                                                       // 20261005 ZJH 不改
    }
    if (!bExists) {                                                   // 20261005 ZJH 没有文件：图像尺寸未知（评价表第 16 行不出）
        return;                                                       // 20261005 ZJH 不改
    }
    BvXmlIn in(&root, strRel, root.strTag, ctx.pReport);              // 20261005 ZJH 读取器
    for (int k = 0; k < pRec->vecPositions.size(); ++k) {             // 20261005 ZJH 逐位置，边界 = 位置数
        bool bFound = false;                                          // 20261005 ZJH 段在不在
        BvXmlIn inSize = in.sub(QStringLiteral("ImageSize_%1").arg(k), &bFound);   // 20261005 ZJH ImageSize_<k>
        if (!bFound) {                                                // 20261005 ZJH 没有：未知
            continue;                                                 // 20261005 ZJH 下一个
        }
        Vec2 v;                                                       // 20261005 ZJH 尺寸
        // 20261031 ZJH 宽高任一读坏就整条按未知
        if (!inSize.readDouble(QStringLiteral("SizeX"), BvKeyRule::Quiet, 0.0, 1.0e6, &v.dX, &strErr) ||
            !inSize.readDouble(QStringLiteral("SizeY"), BvKeyRule::Quiet, 0.0, 1.0e6, &v.dY, &strErr)) {   // 20261005 ZJH 值坏了：告警、按未知
            ctx.pReport->add(BvImportItemKind::Warning, strRel, strErr);  // 20261031 ZJH 报告记一条告警
            continue;                                                 // 20261005 ZJH 下一个
        }
        pRec->vecPositions[k].vImageSize = v;                         // 20261005 ZJH 写入
    }
    const QJsonObject oRest = in.rest();                              // 20261005 ZJH 移动点 Pos<i>{Count, MovePos<m>} 等原样
    if (!oRest.isEmpty()) {                                           // 20261005 ZJH 有才写
        pRec->extra.insert(QStringLiteral("bvCalibMoveImagePos"), oRest);   // 20261005 ZJH 原样
    }
}

}  // namespace

// 20261031 ZJH 读标定总表 JobCalibs.xml：方案数、当前方案、各方案名
bool readCalibTable(Ctx& ctx, const PlatformRow& row, CalibTableInfo* pOut, QString* pErr) {
    const QString strRel = row.wsDir() + QStringLiteral("/JobCalibs/JobCalibs.xml");   // 20261005 ZJH 标定总表
    BvXmlNode root;                                                                     // 20261005 ZJH 元素树
    bool bExists = false;                                                               // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;           // 20261005 ZJH 坏文件报错
    if (!bExists) {                                                                     // 20261005 ZJH 没有：BV 静默重建全部标定（X-15），不导入
        // 20261031 ZJH 没有总表就拒绝导入
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 不存在（BV 读不到标定总表会静默用缺省重建全部标定，X-15），不导入").arg(strRel));
    }
    if (root.strTag != QStringLiteral("JobCalibs")) {                                   // 20261005 ZJH 根元素不对
        // 20261031 ZJH 根元素不对就拒绝导入
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 JobCalibs").arg(strRel, root.strTag));
    }
    BvXmlIn in(&root, strRel, QStringLiteral("JobCalibs"), ctx.pReport);                // 20261005 ZJH 读取器
    CalibTableInfo t;                                                                   // 20261005 ZJH 结果
    int nPlatType = 0;                                                                  // 20261005 ZJH 平台类型
    if (!in.readInt(QStringLiteral("PlatType"), BvKeyRule::Required, INT_MIN, INT_MAX, &nPlatType, pErr)) return false;   // 20261005 ZJH 必需
    if (nPlatType != 0) {                                                               // 20261005 ZJH 必须是 XYD
        // 20261031 ZJH 平台类型不是 XYD 就拒绝导入
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 = %2 与逻辑平台 XYD（0）不符：BV 加载失败，不导入")
                              .arg(in.where(QStringLiteral("PlatType"))).arg(nPlatType));
    }
    if (!in.readInt(QStringLiteral("JobCalibNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &t.nCount, pErr)) return false;   // 20261005 ZJH 方案数
    if (!in.readInt(QStringLiteral("CurIndex"), BvKeyRule::Required, 0, std::max(0, t.nCount - 1), &t.nCurrent, pErr)) return false;   // 20261005 ZJH 当前方案
    if (in.find(QStringLiteral("JobCalibList")) == nullptr) {                           // 20261005 ZJH 必需（只查在）
        return in.requirePresent(QStringLiteral("JobCalibList"), pErr);                 // 20261005 ZJH 报错（必返回假）
    }
    for (int i = 0; i < t.nCount; ++i) {                                                // 20261005 ZJH 名字缺省「------」
        t.lstNames << alignDefaultProductName();                                        // 20261005 ZJH 缺省名
    }
    BvXmlIn inFa(nullptr, strRel, QString(), ctx.pReport);                              // 20261005 ZJH 大方案列表
    if (!in.subRequired(QStringLiteral("FaJobCalibList"), &inFa, pErr)) return false;   // 20261005 ZJH 必需
    int nFaNum = 0;                                                                     // 20261005 ZJH 大方案数
    if (!inFa.readInt(QStringLiteral("FaJobCalibNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &nFaNum, pErr)) return false;   // 20261005 ZJH 必需
    QVector<bool> vecNamed(t.nCount, false);                                            // 20261005 ZJH 已定名
    for (int i = 0; i < nFaNum; ++i) {                                                  // 20261005 ZJH 逐个大方案
        BvXmlIn inF(nullptr, strRel, QString(), ctx.pReport);                           // 20261005 ZJH 读取器
        if (!inFa.subRequired(QStringLiteral("FaJobCalib%1").arg(i + 1), &inF, pErr)) return false;   // 20261005 ZJH 必需
        int nChd = 0;                                                                   // 20261005 ZJH 小方案数
        if (!inF.readInt(QStringLiteral("ChdJobCalibNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &nChd, pErr)) return false;   // 20261005 ZJH 必需
        int nLast = 0;                                                                  // 20261005 ZJH 上次小方案
        if (!inF.readInt(QStringLiteral("CalibLastChdIndex"), BvKeyRule::Required, 0, std::max(0, nChd - 1), &nLast, pErr)) return false;   // 20261005 ZJH 必需
        BvXmlIn inC(nullptr, strRel, QString(), ctx.pReport);                           // 20261005 ZJH 小方案列表
        if (!inF.subRequired(QStringLiteral("ChdJobCalibList"), &inC, pErr)) return false;   // 20261005 ZJH 必需
        QString strFaName;                                                              // 20261005 ZJH 大方案名
        if (!inF.readString(QStringLiteral("FaJobCalibName"), BvKeyRule::Required, &strFaName, pErr)) return false;   // 20261005 ZJH 必需
        for (int j = 0; j < nChd; ++j) {                                                // 20261005 ZJH 逐个小方案
            const QString strIdxKey = QStringLiteral("ChdJobCalib%1").arg(j + 1);       // 20261005 ZJH 全局下标键
            if (!inC.exists(strIdxKey)) {                                               // 20261005 ZJH 缺：BV 值未定义
                // 20261031 ZJH 报告记一条假缺省，这一项不建映射
                ctx.pReport->add(BvImportItemKind::FakeDefault, inC.where(strIdxKey),
                                 QCoreApplication::translate("BvImport", "缺失：BV 不查找结果直接读当前元素，映射的品种未定义（X-96），这个小品种不建映射"));
                continue;                                                               // 20261005 ZJH 跳过
            }
            int nIdx = 0;                                                               // 20261005 ZJH 全局方案下标
            if (!inC.readInt(strIdxKey, BvKeyRule::Required, 0, std::max(0, t.nCount - 1), &nIdx, pErr)) return false;   // 20261005 ZJH 范围
            if (t.nCount == 0) {                                                        // 20261005 ZJH 空表却有映射
                // 20261031 ZJH 品种表为空却有映射：数据矛盾，拒绝导入
                return fail(pErr, QCoreApplication::translate("BvImport", "%1：品种表为空却有小品种映射").arg(inC.where(strIdxKey)));
            }
            QString strName = alignDefaultProductName();                                // 20261005 ZJH 名字（假缺省）
            // 20261031 ZJH 读小方案名，缺键取缺省名
            if (!inC.readString(QStringLiteral("ChdJobCalibName%1").arg(j + 1), BvKeyRule::FakeDefault, &strName, pErr)) return false;
            if (!vecNamed.at(nIdx)) {                                                   // 20261005 ZJH 第一次映射定名
                vecNamed[nIdx] = true;                                                  // 20261005 ZJH 记一下
                t.lstNames[nIdx] = strName;                                             // 20261005 ZJH 方案名
            }
        }
    }
    *pOut = t;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 读一个标定方案 JobCalib.xml：标定方式、各位置参数、各结果槽
bool readCalibRecord(Ctx& ctx, const PlatformRow& row, const AlignWorkstationConfig& ws, int nIndex, const QString& strName,
                     AlignCalibRecord* pOut, QVector<BvTemplateRef>* pTemplates, QString* pErr) {
    const QString strDir = row.wsDir() + QStringLiteral("/JobCalibs/") + alignProductFileStem(nIndex);   // 20261005 ZJH 方案目录
    const QString strRel = strDir + QStringLiteral("/JobCalib.xml");                                       // 20261005 ZJH 标定文件
    BvXmlNode root;                                                                                         // 20261005 ZJH 元素树
    bool bExists = false;                                                                                   // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;                               // 20261005 ZJH 坏文件报错（X-15）
    if (!bExists) {                                                                                         // 20261005 ZJH 总表列了、文件却没有
        // 20261031 ZJH 总表列了文件却没有就拒绝导入
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 不存在（JobCalibs.xml 列了这个方案；BV 会让整张标定表加载失败并静默重建，X-15），不导入").arg(strRel));
    }
    if (root.strTag != QStringLiteral("JobCalibConfig")) {                                                  // 20261005 ZJH 根元素不对
        // 20261031 ZJH 根元素不对就拒绝导入
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 JobCalibConfig").arg(strRel, root.strTag));
    }
    BvXmlIn in(&root, strRel, QStringLiteral("JobCalibConfig"), ctx.pReport);                               // 20261005 ZJH 读取器
    const AlignStoreShape shape = ws.storeShape();                                                          // 20261005 ZJH 形状
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(shape);                                            // 20261005 ZJH 从缺省起
    rec.strName = strName;                                                                                  // 20261005 ZJH 方案名（总表里的）
    QStringList lstUnsupported;                                                                             // 20261005 ZJH 不支持项
    int nMark = 0;                                                                                          // 20261005 ZJH 方案级标定方式
    if (!in.readInt(QStringLiteral("CalibMarkPatternMode"), BvKeyRule::Required, 0, 4, &nMark, pErr)) return false;   // 20261005 ZJH 必需 0..4
    rec.eMarkPattern = static_cast<CalibMarkPatternMode>(nMark);                                            // 20261005 ZJH 范围已核
    if (nMark != 0) {                                                                                       // 20261005 ZJH 二维码 / 靶标 / 手动：P6
        // 20261031 ZJH 记为不支持项
        flagUnsupported(ctx, in.where(QStringLiteral("CalibMarkPatternMode")), QStringLiteral("CalibMarkPatternMode"),
                        QCoreApplication::translate("BvImport", "标定方式 %1 不是模板标定，暂不支持（P6）").arg(nMark), &lstUnsupported);
    }
    int nDofRaw = 0;                                                                                        // 20261005 ZJH H 自由度原值
    if (!in.readInt(QStringLiteral("CalibHomographyDOF"), BvKeyRule::Required, INT_MIN, INT_MAX, &nDofRaw, pErr)) return false;   // 20261005 ZJH 必需
    bool bDofWrong = false;                                                                                 // 20261005 ZJH 是否被清洗成 Auto
    rec.eDof = sanitizeHomographyDof(nDofRaw, &bDofWrong);                                                  // 20261005 ZJH 0..3 原样、其余 Auto（BV 设值时同样改，S-CAL-01）
    if (bDofWrong) {                                                                                        // 20261005 ZJH 记一笔
        // 20261031 ZJH 报告记一条缺省说明，带上原值
        ctx.pReport->add(BvImportItemKind::Defaulted, in.where(QStringLiteral("CalibHomographyDOF")),
                         QCoreApplication::translate("BvImport", "值 %1 不是 0..3，按 BV 改成 Auto（S-CAL-01）").arg(nDofRaw));
    }
    if (!in.readInt(QStringLiteral("WholeCalibCacuPos"), BvKeyRule::Required, 0, kMaxSlots, &rec.nWholeCalibPos, pErr)) return false;   // 20261005 ZJH 必需
    if (!in.readBool(QStringLiteral("WholeCalibCacuPosEnable"), BvKeyRule::Required, &rec.bWholeCalibPosEnable, pErr)) return false;     // 20261005 ZJH 必需
    if (rec.bWholeCalibPosEnable) {                                                                         // 20261005 ZJH 全局靶标旋转中心（P6）
        // 20261031 ZJH 记为已标记项，原样保留不执行
        flagMarked(ctx, in.where(QStringLiteral("WholeCalibCacuPosEnable")), QStringLiteral("WholeCalibCacuPosEnable"),
                   QCoreApplication::translate("BvImport", "全局靶标旋转中心位置已启用：原样保留，暂不执行（P6）"));
    }
    // 20261005 ZJH 标定参数：每个位置一组（必需），参数对象跨位置复用（X-97）
    {
        BvXmlIn inParams(nullptr, strRel, QString(), ctx.pReport);                                          // 20261005 ZJH CalibParam 段
        if (!in.subRequired(QStringLiteral("CalibParam"), &inParams, pErr)) return false;                   // 20261005 ZJH 必需
        CalibParam carried;                                                                                 // 20261005 ZJH BV 的复用对象（位置 0 是构造缺省）
        for (int k = 0; k < shape.nPositionNum; ++k) {                                                      // 20261005 ZJH 逐位置，边界 = 位置数
            const QString strKey = QStringLiteral("CalibParam%1").arg(k);                                   // 20261005 ZJH 段名
            BvXmlIn inOne(nullptr, strRel, QString(), ctx.pReport);                                         // 20261005 ZJH 读取器
            if (!inParams.subRequired(strKey, &inOne, pErr)) return false;                                  // 20261005 ZJH 缺一组即失败
            if (k > 0) {                                                                                    // 20261005 ZJH 位置 1 起：缺键沿用上一位置（X-97）
                // 20261031 ZJH 换成「沿用上一位置」的提示
                inOne.setDefaultHint(QCoreApplication::translate("BvImport", "沿用上一位置的值（X-97：BV 读标定参数时对象跨位置复用）"));
            }
            if (!readCalibParam(ctx, inOne, k, &carried, &lstUnsupported, pErr)) return false;              // 20261005 ZJH 读（carried 被更新）
            AlignCalibPosition& pos = rec.vecPositions[k];                                                  // 20261005 ZJH 第 k 组（makeDefault 建满 N 组）
            pos.param = carried;                                                                            // 20261005 ZJH 写入
            pos.extra = inOne.rest();                                                                       // 20261005 ZJH 未知键原样
        }
        BvXmlIn::keepRest(&rec.extra, QStringLiteral("CalibParam"), inParams);                              // 20261005 ZJH 多出来的组原样
    }
    // 20261005 ZJH 标定结果：N ×（1 + 扩展数）个槽（必需），结果对象跨槽复用（X-97）
    {
        BvXmlIn inResults(nullptr, strRel, QString(), ctx.pReport);                                         // 20261005 ZJH CalibedResult 段
        if (!in.subRequired(QStringLiteral("CalibedResult"), &inResults, pErr)) return false;               // 20261005 ZJH 必需
        CalibInfo carried;                                                                                  // 20261005 ZJH BV 的复用对象（槽 0 是构造缺省）
        const int nSlots = shape.calibSlotCount();                                                          // 20261005 ZJH 槽数（S-CFG-15）
        for (int c = 0; c < nSlots; ++c) {                                                                  // 20261005 ZJH 逐槽
            const QString strKey = QStringLiteral("CalibedResult%1").arg(c);                                // 20261005 ZJH 段名
            BvXmlIn inOne(nullptr, strRel, QString(), ctx.pReport);                                         // 20261005 ZJH 读取器
            if (!inResults.subRequired(strKey, &inOne, pErr)) return false;                                 // 20261005 ZJH 缺一槽即失败
            if (c > 0) {                                                                                    // 20261005 ZJH 槽 1 起：缺键沿用上一槽（X-97）
                // 20261031 ZJH 换成「沿用上一槽」的提示
                inOne.setDefaultHint(QCoreApplication::translate("BvImport", "沿用上一槽的值（X-97：BV 读标定结果时对象跨槽复用）"));
            }
            AlignCalibSlot& slot = rec.vecSlots[c];                                                         // 20261005 ZJH 第 c 槽（makeDefault 建满）
            if (!readCalibSlot(inOne, row.nCamPlatType, &carried, &slot.extra, pErr)) return false;         // 20261005 ZJH 读（carried 被更新）
            slot.info = carried;                                                                            // 20261005 ZJH 写入（导入的没有评价表）
        }
        BvXmlIn::keepRest(&rec.extra, QStringLiteral("CalibedResult"), inResults);                          // 20261005 ZJH 多出来的槽原样
    }
    const QJsonObject oRest = in.rest();                                                                    // 20261005 ZJH 顶层其余
    if (!oRest.isEmpty()) {                                                                                 // 20261005 ZJH 有才写
        rec.extra.insert(QStringLiteral("bvJobCalib"), oRest);                                              // 20261005 ZJH 原样
    }
    readImageSizes(ctx, strDir + QStringLiteral("/CalibMoveImagePos.xml"), &rec);                           // 20261005 ZJH 图像尺寸（可选）
    const QVector<BvTemplateRef> vecTpl = scanTemplates(ctx, row, nIndex, strDir, {QStringLiteral("CalibModels"), QStringLiteral("Calib")}, pTemplates);   // 20261005 ZJH 标定模板
    QJsonArray arrTpl;                                                                                      // 20261005 ZJH 模板记录
    for (const BvTemplateRef& ref : vecTpl) {                                                               // 20261005 ZJH 逐个
        arrTpl.append(ref.toJson());                                                                        // 20261005 ZJH 追加
    }
    if (!arrTpl.isEmpty()) {                                                                                // 20261005 ZJH 有才写
        rec.extra.insert(QStringLiteral("bvTemplates"), arrTpl);                                            // 20261005 ZJH P1-5 据此重训标定模板
    }
    writeUnsupportedCodes(&rec.extra, lstUnsupported);                                                      // 20261005 ZJH 不支持项标识
    *pOut = rec;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

}  // namespace quartz::align::bvimport
