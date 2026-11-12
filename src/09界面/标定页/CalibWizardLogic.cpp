// 20260915 ZJH M5-T2：标定向导的非界面部分（见 CalibWizardLogic.h 头注）
#include "CalibWizardLogic.h"
#include "PathExpand.h"
#include "Solution.h"             // 20261107 ZJH calibGrabSources：读方案里的工位
#include "StationFrameSource.h"   // 20261107 ZJH calibGrabSources：读盘来源的工位不开相机（frameSourceOf）
#include "AssemblyDef.h"          // 20261107 ZJH calibGrabSources：对位工位的位置表（assemblyDefOf）
#include "AsmTrunk.h"             // 20261107 ZJH calibGrabSources：位置的位置工位名（positionStationOf）
#include "CalibPlateFiles.h"      // 20261108 ZJH T3：内置板描述文件（求解前查在不在、打开已有标定时还原写法）

#include <HalconCpp.h>
#include <QDir>                   // 20261107 ZJH nextCalibImageName：列标定图文件夹
#include <QFileInfo>
#include <QRegularExpression>     // 20261107 ZJH nextCalibImageName：认 calib_<序号>_ 开头的文件
#include <algorithm>              // 20261107 ZJH std::max / std::any_of
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 模式的中文名（只进日志，不翻译）
QString calibWizardModeName(CalibWizardMode mode) {
    switch (mode) {  // 20261031 ZJH 按模式挑名字
    case CalibWizardMode::Scale:  return QStringLiteral("比例");     // 20260930 ZJH P6f：只进日志（CalibWizard 的 QZ_LOGI），留中文（i18n: skip）
    case CalibWizardMode::NPoint: return QStringLiteral("九点");     // 只进日志（i18n: skip）
    case CalibWizardMode::Plate:  return QStringLiteral("标定板");   // 只进日志（i18n: skip）
    case CalibWizardMode::CodedBoard: return QStringLiteral("编码棋盘格");  // 20260929 ZJH 新增模式；只进日志（i18n: skip）
    case CalibWizardMode::GridBoard:  return QStringLiteral("无码规则板");  // 20261107 ZJH 棋盘格 / 圆点阵列；只进日志（i18n: skip）
    }
    return QString();  // 20261031 ZJH 枚举值不在上面几种时交回空串
}

// 20261107 ZJH 板型 → 向导模式
CalibWizardMode calibModeForBoard(CalibBoardChoice eChoice) {
    switch (eChoice) {   // 20261107 ZJH 按板型分派
    case CalibBoardChoice::HalconPlate:      return CalibWizardMode::Plate;        // 20261107 ZJH HALCON 标准板：板描述文件 + find_calib_object
    case CalibBoardChoice::DmChessboard:     return CalibWizardMode::CodedBoard;   // 20261107 ZJH DM 码棋盘格：编码板检测器
    case CalibBoardChoice::Chessboard:                                             // 20261107 ZJH 棋盘格
    case CalibBoardChoice::CircleSymmetric:                                        // 20261107 ZJH 对称圆点
    case CalibBoardChoice::CircleAsymmetric:                                       // 20261107 ZJH 非对称圆点
    case CalibBoardChoice::HalconCircle:     return CalibWizardMode::GridBoard;    // 20261107 ZJH T2 Halcon 风格圆点板：同一条路（求解器里先 find_calib_object、再圆点网格 + 定向三角）
    }
    return CalibWizardMode::Plate;   // 20261107 ZJH 枚举值越界：按 HALCON 标准板
}

// 20261107 ZJH 板型 → 无码规则板的板型
vision::CalibGridBoardType calibGridTypeForBoard(CalibBoardChoice eChoice) {
    if (eChoice == CalibBoardChoice::Chessboard) return vision::CalibGridBoardType::Chessboard;               // 20261107 ZJH 棋盘格
    if (eChoice == CalibBoardChoice::CircleAsymmetric) return vision::CalibGridBoardType::CircleAsymmetric;   // 20261107 ZJH 非对称圆点
    if (eChoice == CalibBoardChoice::HalconCircle) return vision::CalibGridBoardType::HalconCircle;           // 20261107 ZJH T2 Halcon 风格圆点板
    return vision::CalibGridBoardType::CircleSymmetric;   // 20261107 ZJH 对称圆点（其余板型用不到这个值）
}

namespace {
// 20260929 ZJH 标定板 / 编码棋盘格共用的读图：任何一张读不了就整体失败，并说清是哪张
bool readCalibImages(const QStringList& lstPaths, QVector<HalconCpp::HImage>* pOut, QString* pErr) {
    // 20260929 ZJH 逐张读（路径可带 ${环境变量}）
    for (const QString& strPath : lstPaths) {
        try {  // 20261031 ZJH 每张单独接 HALCON 异常，才说得清是哪张
            HalconCpp::HImage ho;  // 20261031 ZJH 这一张的图
            ho.ReadImage(abi::expandEnv(strPath).toUtf8().constData());  // 20261031 ZJH 读图（先展开路径里的环境变量）
            pOut->push_back(ho);   // 20261031 ZJH 读到了就收下
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图失败（文件不在、格式不认识等）
            // 20261031 ZJH 原因写明是哪个路径，并带上 HALCON 给的错误
            *pErr = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "读图失败：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;  // 读不了：交回是哪张
        }
    }
    return true;  // 全部读到
}
}   // namespace

namespace {
// 20261107 ZJH 工位名换写成文件名的主干：路径分隔符换成下划线（标定文件与标定图文件夹共用，两处同一套换写）
QString stationFileStem(const QString& strStation) {
    QString strName = strStation;  // 20261031 ZJH 从工位名起
    // 20261031 ZJH 正反两种斜杠都换成下划线，免得被当成子目录
    strName.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QLatin1Char('\\'), QLatin1Char('_'));
    return strName;   // 20261107 ZJH 交回换写后的工位名
}
}   // namespace

// 20261031 ZJH 标定文件名：工位名里的路径分隔符换成下划线，再加扩展名
QString calibFileFor(const QString& strStation) {
    return stationFileStem(strStation) + QStringLiteral(".calib.json");  // 20261031 ZJH 交回文件名（相对 recipes 目录）
}

// 20261111 ZJH P4：某台相机的标定文件名
QString calibFileFor(const QString& strStation, const QString& strCamera) {
    const QString strCam = strCamera.trimmed();   // 20261111 ZJH 去首尾空白
    if (strCam.isEmpty()) return calibFileFor(strStation);   // 20261111 ZJH 主相机：老文件名
    // 20261111 ZJH 评审 m4：相机名里 Windows 文件名不许的字符一律换成下划线（冒号在 NTFS 上会写进备用数据流）
    QString strCamStem = strCam;   // 20261111 ZJH 相机名换写后的主干
    for (const QChar ch : QStringLiteral("<>:\"/\\|?*")) strCamStem.replace(ch, QLatin1Char('_'));   // 20261111 ZJH 逐个非法字符换成下划线
    return stationFileStem(strStation) + QLatin1Char('.') + strCamStem + QStringLiteral(".calib.json");   // 20261111 ZJH <工位>.<相机>.calib.json
}

// 20261111 ZJH P4：这台相机的底图
abi::FramePtr calibFrameOfCamera(const abi::FramePtr& pFrame, const QString& strCamera, bool* pbFallback) {
    if (pbFallback) *pbFallback = false;   // 20261111 ZJH 先当找到了
    if (!pFrame || strCamera.isEmpty()) return pFrame;   // 20261111 ZJH 没帧 / 没指定相机：原样
    if (pFrame->strCamera == strCamera) return pFrame;   // 20261111 ZJH 主帧就是它
    for (const abi::FramePtr& pPeer : pFrame->vecPeers) {   // 20261111 ZJH 同组里找
        if (pPeer && pPeer->strCamera == strCamera) return pPeer;
    }
    // 20261111 ZJH 评审 I4：来源不明的单帧（盘上的图）与「这一轮没有它的图」一样——退回原帧并置回退标志，调用方在向导里明说（不拦，但要让人看见：
    // 在别的相机的图上点出来的比例 / 九点，不能当这台相机的标定）
    if (pbFallback) *pbFallback = true;
    return pFrame;
}

// 20261111 ZJH 向导底图的取法（见头文件）
abi::FramePtr calibBaseFrame(const abi::FramePtr& pCameraSetupFrame, const abi::FramePtr& pStationFrame, const QString& strCamera, bool* pbFallback) {
    if (pbFallback) *pbFallback = false;                  // 20261111 ZJH 先当找到了
    if (strCamera.isEmpty()) return pStationFrame;        // 20261111 ZJH 没指定相机（单相机工位）：站里的帧原样，不看编辑器给的那一帧
    if (pCameraSetupFrame) return pCameraSetupFrame;      // 20261111 ZJH 编辑器给了这台相机所在那一路钉住的帧：就是它，不提示
    return calibFrameOfCamera(pStationFrame, strCamera, pbFallback);   // 20261111 ZJH 那一路没钉到图：老办法（同组里挑它；挑不到 / 来源不明置回退标志）
}

// 20261031 ZJH 两个像素点之间的欧氏距离
double pixelDistance(double dRow1, double dCol1, double dRow2, double dCol2) {
    return std::sqrt((dRow2 - dRow1) * (dRow2 - dRow1) + (dCol2 - dCol1) * (dCol2 - dCol1));  // 20261031 ZJH 行差与列差的平方和开方
}

// 20261031 ZJH 摘要文案：模式、比例、残差，有报告时再加板的检出、失败图、质量结论与建议
QStringList calibSummaryLines(const vision::CalibTable& table, const vision::CalibSolveReport* pReport) {
    QStringList lst;  // 20261031 ZJH 交回的几行
    // 20261031 ZJH 第一行写模式
    lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "模式：%1").arg(vision::calibModeToString(table.mode()));
    // 20261111 ZJH P1：比例标定 X ≠ Y（手填像素当量）：把 X、Y 两个数分别写出来（X = Y 仍走下面那一行，文案不变）
    if (table.mode() == vision::CalibMode::Scale && table.scaleX() != table.scaleY()) {
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "比例：X %1 mm/px（%2 µm/px）/ Y %3 mm/px（%4 µm/px）")
                   .arg(QString::number(table.scaleX(), 'g', 6), QString::number(table.scaleX() * 1000.0, 'g', 5),
                        QString::number(table.scaleY(), 'g', 6), QString::number(table.scaleY() * 1000.0, 'g', 5));
    } else if (table.hasScale()) {  // 20261031 ZJH 有比例才写比例这一行
        const double dMmPerPx = table.mmPerPixel();  // 20261031 ZJH 每像素多少毫米
        // 20261031 ZJH 同时写 mm/px 与 µm/px，含畸变校正时注一句
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "比例：%1 mm/px（%2 µm/px）%3")
                   .arg(QString::number(dMmPerPx, 'g', 6), QString::number(dMmPerPx * 1000.0, 'g', 5),
                        table.nonlinear() ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，含畸变校正") : QString());
    }
    const vision::CalibResidual& r = table.residual();  // 20261031 ZJH 标定表的残差
    if (r.valid()) {  // 20261031 ZJH 残差有效才写
        // 20261031 ZJH RMS 与最大残差，像素和毫米各一组
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "残差（%1 点）：RMS %2 px / 最大 %3 px；RMS %4 mm / 最大 %5 mm")
                   .arg(r.nCount).arg(QString::number(r.dRmsPx, 'g', 4), QString::number(r.dMaxPx, 'g', 4),
                                       QString::number(r.dRmsMm, 'g', 4), QString::number(r.dMaxMm, 'g', 4));
    } else {  // 20261031 ZJH 没有残差（比例标定）
        // 20261031 ZJH 说明比例标定为什么没有残差
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "残差：无（比例标定只有一个数，没有可比对的点）");
    }
    if (pReport) {  // 20261031 ZJH 有求解报告（两种板）才写板相关的几行
        // 20261031 ZJH 检出几张板、HALCON 重投影误差
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "检出标定板：%1 张；HALCON 重投影误差 %2 px（经验值：离 0.1 px 越远越不可信）")
                   .arg(pReport->nUsedPoses).arg(QString::number(pReport->dHalconErrorPx, 'g', 4));
        if (!pReport->vecFailedImages.isEmpty()) {  // 20261031 ZJH 有没检出板的图才写
            QStringList lstIdx;                     // 20261031 ZJH 没检出的图的张号（从 1 数）
            for (int i : pReport->vecFailedImages) lstIdx << QString::number(i + 1);  // 20261031 ZJH 下标换成从 1 数的张号
            // 20261031 ZJH 列出没检出的是第几张
            lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "没检出标定板的图（第几张）：%1").arg(lstIdx.join(QCoreApplication::translate("quartz::ui::CalibWizardLogic", "、")));
            // 20260929 ZJH 逐张带上原因（求解器记下的中文原因 + HALCON 原码），现场照着改，不用再猜
            for (const QString& s : pReport->lstFailedReasons) lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "  原因：%1").arg(s);
        }
        // 20260929 ZJH 放宽平滑才找到板的图：能用但偏噪 / 偏暗
        for (const QString& s : pReport->lstRetriedNotes) lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "  勉强检出：%1").arg(s);
        if (pReport->quality.bValid) {  // 20261031 ZJH 质量评估有效才写
            // 20261031 ZJH 质量结论：可用或不建议使用，后接说明
            lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "质量：%1%2").arg(pReport->quality.bUsable ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "可用。") : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "不建议使用。"), pReport->quality.strVerdict);
            // 20261031 ZJH 逐条写改进建议
            for (const QString& s : pReport->quality.lstAdvice) lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "  建议：%1").arg(s);
        }
    }
    return lst;  // 20261031 ZJH 交回摘要
}

namespace {
// 20261111 ZJH 一层「做的时间」写成给人看的「2026-11-11 14:20」；没有记录（老文件）返回空
QString layerTimeText(const QString& strIso) {
    if (strIso.isEmpty()) return QString();                       // 20261111 ZJH 没有记录：不写
    const QDateTime dt = QDateTime::fromString(strIso, Qt::ISODate);   // 20261111 ZJH 解析 ISO 文本
    return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();   // 20261111 ZJH 解析不了也不写
}
}   // namespace

// 20261111 ZJH P2：已有标定每一层一行（内参层、映射层）
QStringList calibLayerLines(const vision::CalibTable& table) {
    QStringList lst;  // 20261111 ZJH 交回的两行
    // ---- 内参层 ----
    if (table.hasIntrinsics()) {   // 20261111 ZJH 有内参层：写镜头型号、姿态数、残差、做的时间
        QString strLine = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "内参层：标定板，镜头 %1，%2 张姿态")
                              .arg(table.plate().strCameraType).arg(table.plate().nPoseCount);
        if (table.intrinsicsResidual().valid()) {   // 20261111 ZJH 有重投影残差就带上
            strLine += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，重投影残差 RMS %1 px")
                           .arg(QString::number(table.intrinsicsResidual().dRmsPx, 'g', 4));
        }
        const QString strTime = layerTimeText(table.intrinsicsTime());   // 20261111 ZJH 做的时间
        if (!strTime.isEmpty()) strLine += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，%1 做的").arg(strTime);
        lst << strLine;  // 20261111 ZJH 收进内参层那一行
    } else {
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "内参层：无");   // 20261111 ZJH 没有内参层
    }
    // ---- 映射层 ----
    if (table.hasMapping()) {      // 20261111 ZJH 有映射层：写比例 / 九点、基于哪种像素、与内参叠用的情况、做的时间
        QString strLine;           // 20261111 ZJH 这一行
        if (table.mappingMode() == vision::CalibMode::Scale) {   // 20261111 ZJH 比例：X = Y 写一个数，X ≠ Y 写两个
            strLine = table.scaleX() == table.scaleY()
                          ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "映射层：比例 %1 mm/px").arg(QString::number(table.scaleX(), 'g', 6))
                          : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "映射层：比例 X %1 / Y %2 mm/px")
                                .arg(QString::number(table.scaleX(), 'g', 6), QString::number(table.scaleY(), 'g', 6));
        } else {                   // 20261111 ZJH 九点：几点、仿射还是投影
            strLine = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "映射层：%1 点标定（%2）")
                          .arg(table.points().size())
                          .arg(table.projective() ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "投影") : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "仿射"));
        }
        strLine += table.mappingBasis() == vision::CalibMapBasis::Undistorted
                       ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，基于去畸变像素")
                       : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，基于原始像素");   // 20261111 ZJH 基于哪种像素
        const QString strTime = layerTimeText(table.mapTime());   // 20261111 ZJH 做的时间
        if (!strTime.isEmpty()) strLine += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，%1 做的").arg(strTime);
        const QString strNote = table.layerNote();   // 20261111 ZJH 叠用情况（两层都有时才有话说）
        if (!strNote.isEmpty()) strLine += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "。%1").arg(strNote);
        lst << strLine;  // 20261111 ZJH 收进映射层那一行
    } else {
        lst << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "映射层：无");   // 20261111 ZJH 没有映射层
    }
    return lst;  // 20261111 ZJH 交回两行
}

// 20261111 ZJH P2：这次选的模式会替换哪一层、保留哪一层
QString calibPlanText(const vision::CalibTable& existing, CalibWizardMode mode) {
    const bool bBoard = (mode == CalibWizardMode::Plate || mode == CalibWizardMode::CodedBoard || mode == CalibWizardMode::GridBoard);   // 20261111 ZJH 几种板之一 = 做内参层
    if (!existing.hasIntrinsics() && !existing.hasMapping()) {   // 20261111 ZJH 什么都没有：新建
        return bBoard ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "这个工位还没有标定：这次新建内参层。")
                      : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "这个工位还没有标定：这次新建映射层。");
    }
    if (bBoard) {   // 20261111 ZJH 标定板：换内参层，映射层留着
        QString strText = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "这次选的是标定板：会替换内参层");
        if (existing.hasMapping()) {   // 20261111 ZJH 有映射层：保留，并提醒基于旧内参去畸变的映射要重做
            strText += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，保留映射层");
            if (existing.mappingBasis() == vision::CalibMapBasis::Undistorted) {
                strText += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "（这份映射是按旧内参去畸变后做的，内参一换它就要重做）");
            }
        }
        return strText + QCoreApplication::translate("quartz::ui::CalibWizardLogic", "。");   // 20261111 ZJH 句号
    }
    // 20261111 ZJH 比例 / 九点：换映射层，内参层留着
    QString strText = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "这次选的是%1：会替换映射层")
                          .arg(mode == CalibWizardMode::Scale ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "比例标定") : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "九点标定"));
    if (existing.hasIntrinsics()) {   // 20261111 ZJH 有内参层：保留，并说明新映射会叠用它
        strText += QCoreApplication::translate("quartz::ui::CalibWizardLogic", "，保留内参层（新映射在按内参去畸变后的像素上建立，运行时先去畸变再套映射）");
    }
    return strText + QCoreApplication::translate("quartz::ui::CalibWizardLogic", "。");   // 20261111 ZJH 句号
}

// 20261031 ZJH 按模式校验输入并求解：标定表写进 pOut，结果与摘要放进交回值
CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut) {
    CalibWizardOutcome out;  // 20261031 ZJH 交回的结果
    // 20261031 ZJH 没给输出表：直接失败
    if (!pOut) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "没有输出表"); return out; }
    QString strErr;          // 20261031 ZJH 求解器写回的失败原因
    switch (input.mode) {    // 20261031 ZJH 按模式分派
    case CalibWizardMode::Scale:  // 20261031 ZJH 比例模式
        // 20261111 ZJH P1：直接填像素当量——X / Y 分开，不看已知长度与像素长度；校验（> 0、点名 X 或 Y）在求解器里
        if (input.bScaleDirect) {
            if (!vision::CalibSolver::solveScaleXY(input.dPixelEqXMm, input.dPixelEqYMm, pOut, &strErr)) { out.strError = strErr; return out; }
            out.bOk = true;  // 20261111 ZJH 求解成功
            break;
        }
        // 20261031 ZJH 已知长度必须为正
        if (!(input.dKnownLengthMm > 0.0)) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "已知长度要大于 0 mm"); return out; }
        // 20261031 ZJH 像素长度必须为正
        if (!(input.dPixelLength > 0.0)) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "像素长度要大于 0（在图上点两点，或直接填）"); return out; }
        // 20261031 ZJH 求解比例，失败照抄求解器的原因
        if (!vision::CalibSolver::solveScale(input.dKnownLengthMm, input.dPixelLength, pOut, &strErr)) { out.strError = strErr; return out; }
        out.bOk = true;  // 20261031 ZJH 求解成功
        break;
    case CalibWizardMode::NPoint:  // 20261031 ZJH 九点模式
        // 20261031 ZJH 点对数不够：投影至少 4 对，仿射至少 3 对
        if (input.vecPoints.size() < (input.bProjective ? 4 : 3)) {
            // 20261031 ZJH 说明哪种模式要几对、现在几对
            out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "%1至少要 %2 对点（现在 %3 对）")
                               .arg(input.bProjective ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "投影模式") : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "仿射模式")).arg(input.bProjective ? 4 : 3).arg(input.vecPoints.size());
            return out;  // 20261031 ZJH 点不够，失败
        }
        // 20261031 ZJH 求解 N 点，失败照抄求解器的原因
        if (!vision::CalibSolver::solveNPoint(input.vecPoints, input.bProjective, pOut, &strErr)) { out.strError = strErr; return out; }
        out.bOk = true;  // 20261031 ZJH 求解成功
        break;
    case CalibWizardMode::Plate: {  // 20261031 ZJH 标定板模式（块里有局部变量，单独成块）
        // 20261031 ZJH 图少于 3 张：不够求解
        if (input.lstImagePaths.size() < 3) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "标定板至少要 3 张不同姿态的图（现在 %1 张）").arg(input.lstImagePaths.size()); return out; }
        // 20261031 ZJH 没选板描述文件
        if (input.strPlateDescr.trimmed().isEmpty()) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "没选板描述文件（.descr / .cpd）"); return out; }
        const QString strDescr = vision::calibResolvePlateDescr(input.strPlateDescr);  // 20261031 ZJH 展开环境变量后的板描述文件路径（20261108 ZJH T3 含内置映射，同求解器）
        // 20261031 ZJH 板描述文件不存在
        if (!QFileInfo::exists(strDescr)) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "板描述文件不存在：%1").arg(strDescr); return out; }
        vision::CalibPlateInput in;  // 20261031 ZJH 交给求解器的标定板输入
        in.strPlateDescr = input.strPlateDescr;                        // 20261031 ZJH 板描述文件（原样交，求解器自己解析路径）
        in.setup = input.setup;      // 20261031 ZJH 相机起始参数
        in.nRefPoseIndex = input.nRefPose;               // 20261031 ZJH 参考姿态下标
        in.dOriginDxMm = input.dOriginDxMm;              // 20261031 ZJH 世界原点 X 平移
        in.dOriginDyMm = input.dOriginDyMm;              // 20261031 ZJH 世界原点 Y 平移
        in.dPlateThicknessMm = input.dPlateThicknessMm;  // 20260929 ZJH 测量面高度补偿原样交给求解器
        in.dPartHeightMm = input.dPartHeightMm;          // 20261031 ZJH 工件被测面高度
        if (!readCalibImages(input.lstImagePaths, &in.vecImages, &out.strError)) return out;  // 20261031 ZJH 读全部图，有一张读不了就失败（原因已写好）
        out.report = vision::CalibSolver::solvePlate(in, pOut);  // 20261031 ZJH 求解标定板，报告留着给摘要用
        // 20261031 ZJH 求解失败：用报告里的原因，没有就给一句通用的
        if (!out.report.bOk) { out.strError = out.report.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "标定板求解失败") : out.report.strError; return out; }
        out.bOk = true;  // 20261031 ZJH 求解成功
        break;
    }
    case CalibWizardMode::CodedBoard: {  // 20261031 ZJH 编码棋盘格模式（单独成块）
        // 20260929 ZJH 编码棋盘格：不要板描述文件，板上每个码自带格坐标；要格距把格子换成毫米
        if (input.lstImagePaths.size() < 3) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "编码棋盘格至少要 3 张不同姿态的图（现在 %1 张）").arg(input.lstImagePaths.size()); return out; }
        // 20261031 ZJH 格距必须为正
        if (!(input.dCellPitchMm > 0.0)) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "格距要大于 0 mm（看板上的标称，如 1 mm）"); return out; }
        vision::CalibCodedBoardInput in;  // 20261031 ZJH 交给求解器的编码棋盘格输入
        in.board.dCellPitchMm = input.dCellPitchMm;  // 20261031 ZJH 格距（mm），格坐标乘它换成毫米
        in.setup = input.setup;                      // 20261031 ZJH 相机起始参数
        in.nRefPoseIndex = input.nRefPose;           // 20261031 ZJH 参考姿态下标
        in.dOriginDxMm = input.dOriginDxMm;          // 20261031 ZJH 世界原点 X 平移
        in.dOriginDyMm = input.dOriginDyMm;          // 20261031 ZJH 世界原点 Y 平移
        in.dPlateThicknessMm = input.dPlateThicknessMm;  // 20261031 ZJH 板厚（测量面补偿）
        in.dPartHeightMm = input.dPartHeightMm;          // 20261031 ZJH 工件被测面高度
        if (!readCalibImages(input.lstImagePaths, &in.vecImages, &out.strError)) return out;  // 20261031 ZJH 读全部图，有一张读不了就失败
        out.report = vision::CalibSolver::solveCodedBoard(in, pOut);  // 20261031 ZJH 求解编码棋盘格，报告留着给摘要用
        // 20261031 ZJH 求解失败：用报告里的原因，没有就给一句通用的
        if (!out.report.bOk) { out.strError = out.report.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "编码棋盘格求解失败") : out.report.strError; return out; }
        out.bOk = true;  // 20261031 ZJH 求解成功
        break;
    }
    case CalibWizardMode::GridBoard: {  // 20261107 ZJH 无码规则板（棋盘格 / 对称圆点 / 非对称圆点，单独成块）
        // 20261107 ZJH 图少于 3 张：不够求解
        if (input.lstImagePaths.size() < 3) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "标定板至少要 3 张不同姿态的图（现在 %1 张）").arg(input.lstImagePaths.size()); return out; }
        const QString strSpec = vision::calibGridBoardSpecProblem(input.gridBoard);   // 20261107 ZJH 板规格（行列数、格距、直径比）
        if (!strSpec.isEmpty()) { out.strError = strSpec; return out; }               // 20261107 ZJH 不合法：说清
        vision::CalibGridBoardInput in;                  // 20261107 ZJH 交给求解器的无码规则板输入
        in.board = input.gridBoard;                      // 20261107 ZJH 板规格
        in.setup = input.setup;                          // 20261107 ZJH 相机起始参数
        in.nRefPoseIndex = input.nRefPose;               // 20261107 ZJH 参考姿态下标
        in.dOriginDxMm = input.dOriginDxMm;              // 20261107 ZJH 世界原点 X 平移（相对左上第一个特征点）
        in.dOriginDyMm = input.dOriginDyMm;              // 20261107 ZJH 世界原点 Y 平移
        in.dPlateThicknessMm = input.dPlateThicknessMm;  // 20261107 ZJH 板厚（测量面补偿）
        in.dPartHeightMm = input.dPartHeightMm;          // 20261107 ZJH 工件被测面高度
        if (!readCalibImages(input.lstImagePaths, &in.vecImages, &out.strError)) return out;  // 20261107 ZJH 读全部图，有一张读不了就失败
        out.report = vision::CalibSolver::solveGridBoard(in, pOut);   // 20261107 ZJH 求解，报告留着给摘要用
        // 20261107 ZJH 求解失败：用报告里的原因，没有就给一句通用的
        if (!out.report.bOk) { out.strError = out.report.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "标定板求解失败") : out.report.strError; return out; }
        out.bOk = true;  // 20261107 ZJH 求解成功
        break;
    }
    }
    // 20260929 ZJH 几种板都带求解报告；比例 / 九点没有
    const bool bBoard = (input.mode == CalibWizardMode::Plate || input.mode == CalibWizardMode::CodedBoard || input.mode == CalibWizardMode::GridBoard);
    // 20261111 ZJH P2：摘要说的是「这一次解出来的那一层」。板模式下 *pOut 里可能还留着原来的映射层（主层是它），所以单拎内参层出来写摘要；
    // 比例 / 九点的主层就是刚解的映射层，直接用 *pOut
    vision::CalibTable tblFocus;  // 20261111 ZJH 板模式下只含内参层的摘要用表
    if (bBoard) tblFocus.replaceLayerFrom(vision::CalibLayer::Intrinsics, *pOut, nullptr);
    out.lstSummary = calibSummaryLines(bBoard ? tblFocus : *pOut, bBoard ? &out.report : nullptr);  // 20261031 ZJH 生成摘要：板模式带上求解报告
    // 20261111 ZJH 两层都有时，摘要末尾补每层一行（含叠用情况、过期提醒）
    if (pOut->hasIntrinsics() && pOut->hasMapping()) {
        out.lstSummary << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "标定现状（两层共存）：");
        for (const QString& strLine : calibLayerLines(*pOut)) out.lstSummary << QStringLiteral("  ") + strLine;   // 20261111 ZJH 缩进两格（层说明已是译好的句子）
    }
    // 20260929 ZJH 有损格式只有这里查得了（求解器只见像素、不见文件名）
    if (bBoard) {
        const QString strLossy = vision::calibLossyImageAdvice(input.lstImagePaths);  // 20261031 ZJH 图集里有 JPG 之类的有损格式就给一条建议
        // 20261031 ZJH 有建议就追加进摘要
        if (!strLossy.isEmpty()) out.lstSummary << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "  建议：%1").arg(strLossy);
    }
    return out;  // 20261031 ZJH 交回结果与摘要（各模式的失败分支已在上面提前交回）
}

// 20261107 ZJH 标定图文件夹：与标定文件同一套工位名换写，后缀 .calibimages（相对 recipes/）
QString calibImageDirFor(const QString& strStation) {
    return stationFileStem(strStation) + QStringLiteral(".calibimages");   // 20261107 ZJH 交回文件夹名（相对 recipes 目录）
}

// 20261107 ZJH 下一个采图文件名：序号接着文件夹里最大的号往下排，带时刻。
// 序号取「最大号 + 1」，所以算出的名字不可能已在（在的话最大号就不止这个）——不覆盖靠的就是这一条，不另查文件在不在
QString nextCalibImageName(const QString& strAbsDir, const QDateTime& dtNow) {
    // 20261107 ZJH 认 calib_<数字>_ 开头的文件（不分大小写）：只有它们占序号，别的文件不算
    static const QRegularExpression s_reSeq(QStringLiteral("^calib_(\\d+)_"), QRegularExpression::CaseInsensitiveOption);
    const QDir dir(strAbsDir);   // 20261107 ZJH 标定图文件夹（还没建时 entryList 交回空）
    int nMax = 0;                // 20261107 ZJH 已用的最大序号
    // 20261107 ZJH 逐个文件看序号
    for (const QString& strName : dir.entryList(QDir::Files)) {
        const QRegularExpressionMatch m = s_reSeq.match(strName);       // 20261107 ZJH 是不是采图文件
        if (m.hasMatch()) nMax = std::max(nMax, m.captured(1).toInt());  // 20261107 ZJH 记下更大的号（数字过长转不了算 0）
    }
    const QString strStamp = dtNow.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));   // 20261107 ZJH 时刻到毫秒
    // 20261107 ZJH 最大号 + 1（删过的号不复用）、三位序号不够补 0；号过了 999 照样往上（只是不再等宽）
    return QStringLiteral("calib_%1_%2.png").arg(nMax + 1, 3, 10, QLatin1Char('0')).arg(strStamp);
}

// 20261107 ZJH 单张找板：按模式分派到求解器的两个单张入口
vision::CalibBoardFindResult calibFindBoardOne(const CalibWizardInput& input, const HalconCpp::HImage& hoImage) {
    // 20261107 ZJH 按模式分派
    switch (input.mode) {
    case CalibWizardMode::Plate:   // 20261107 ZJH 标定板：板描述文件 + 镜头起始参数（同 solveWizard 交给 solvePlate 的那两项）
        return vision::CalibSolver::findPlateOne(input.strPlateDescr, input.setup, hoImage);
    case CalibWizardMode::CodedBoard: {   // 20261107 ZJH 编码棋盘格：格距（同 solveWizard 交给 solveCodedBoard 的规格）
        vision::CalibCodedBoardSpec spec;          // 20261107 ZJH 板规格，其余用缺省
        spec.dCellPitchMm = input.dCellPitchMm;    // 20261107 ZJH 格距（mm）
        return vision::CalibSolver::findCodedBoardOne(spec, hoImage);   // 20261107 ZJH 交回检测结果
    }
    case CalibWizardMode::GridBoard:   // 20261107 ZJH 无码规则板：板规格 + 镜头起始参数（同 solveWizard 交给 solveGridBoard 的那两项；T2 Halcon 风格圆点板 find_calib_object 要用）
        return vision::CalibSolver::findGridBoardOne(input.gridBoard, hoImage, input.setup);
    case CalibWizardMode::Scale:    // 20261107 ZJH 比例：不用板
    case CalibWizardMode::NPoint:   // 20261107 ZJH 九点：不用板
        break;
    }
    vision::CalibBoardFindResult out;   // 20261107 ZJH 比例 / 九点：没找（bOk 假）
    out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "比例 / 九点标定不用标定板");   // 20261107 ZJH 说明为什么没找
    return out;   // 20261107 ZJH 交回
}

// 20261107 ZJH 找板结果的一句话
QString calibFindNote(const vision::CalibBoardFindResult& r, CalibWizardMode mode, vision::CalibGridBoardType eGridType) {
    // 20261107 ZJH 没找到：带上原因（与求解报告同一句）
    if (!r.bOk) return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "没找到板：%1").arg(r.strError);
    // 20261107 ZJH T2：找到时求解器补的那一句（DM 码坐标口径 / Halcon 风格圆点板走了哪条路），接在点数后面
    const QString strTail = r.strNote.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::CalibWizardLogic", "；%1").arg(r.strNote);
    // 20261107 ZJH 编码板找的是角点
    if (mode == CalibWizardMode::CodedBoard) return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "找到 %1 个角点").arg(r.vecPoints.size()) + strTail;
    // 20261107 ZJH 无码规则板：整块认出来、行列排好了（棋盘格是内角点、圆点板是圆）
    if (mode == CalibWizardMode::GridBoard) {
        if (eGridType == vision::CalibGridBoardType::Chessboard) return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "找到 %1 个角点（行列已排好）").arg(r.vecPoints.size()) + strTail;   // 20261107 ZJH 棋盘格
        return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "找到 %1 个圆点（行列已排好）").arg(r.vecPoints.size()) + strTail;   // 20261107 ZJH 圆点板（含 Halcon 风格）
    }
    // 20261107 ZJH 圆点板：放宽平滑才找到的提示重拍（同求解摘要里的「勉强检出」）
    if (r.bRetried) return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "找到 %1 个标志点（放宽平滑才找到：偏噪或偏暗，建议重拍）").arg(r.vecPoints.size());
    return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "找到 %1 个标志点").arg(r.vecPoints.size());   // 20261107 ZJH 正常找到
}

// 20261107 ZJH 找板结果画在图上的图元
QVector<abi::OverlayItem> calibFindOverlays(const vision::CalibBoardFindResult& r, CalibWizardMode mode, int nImageWidth, vision::CalibGridBoardType eGridType) {
    QVector<abi::OverlayItem> vec;   // 20261107 ZJH 交回的图元
    abi::OverlayItem text;           // 20261107 ZJH 左上角那行字
    text.kind = abi::OverlayKind::Text;                                  // 20261107 ZJH 文字
    text.color = r.bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261107 ZJH 找到绿、没找到红
    text.pts << QPointF(12.0, 12.0);                                     // 20261107 ZJH 锚点：左上角往里一点（x = 列、y = 行）
    text.strText = calibFindNote(r, mode, eGridType);                    // 20261107 ZJH 写点数或原因
    const double dRadius = std::max(2.0, nImageWidth / 300.0);           // 20261107 ZJH 点的小圆半径随图幅放大（5 千万像素的图上 2 px 根本看不见）
    if (!r.bOk) {        // 20261107 ZJH 没找到：一行红字（20261109 ZJH T4 前面再用警示色画出找到的那片格，一眼看出缺在哪一角）
        vec.reserve(r.vecCluster.size() + 1);                // 20261109 ZJH 那片格的点、加一行字
        for (const QPointF& p : r.vecCluster) {              // 20261109 ZJH 逐点
            abi::OverlayItem dot;                            // 20261109 ZJH 一个小圆
            dot.kind = abi::OverlayKind::Circle;             // 20261109 ZJH 圆
            dot.color = abi::OverlayColor::Ng;               // 20261109 ZJH 警示色（语义色只有绿 / 红 / 青三种，红 = 不通过）
            dot.dRow = p.y();                                // 20261109 ZJH 圆心行
            dot.dCol = p.x();                                // 20261109 ZJH 圆心列
            dot.dRadius = dRadius;                           // 20261109 ZJH 半径
            vec << dot;                                      // 20261109 ZJH 收下
        }
        vec << text;     // 20261107 ZJH 字最后画（压在点上面）
        return vec;      // 20261107 ZJH 交回
    }
    vec.reserve(r.vecContours.size() + r.vecPoints.size() + 2 * r.vecMissing.size() + 1);   // 20261107 ZJH 轮廓或点、缺位红叉（两笔）、加一行字
    if (!r.vecContours.isEmpty()) {   // 20261107 ZJH 圆点板有标志点轮廓：画轮廓（看得出每个点是不是贴着标志点）
        for (const QVector<QPointF>& c : r.vecContours) {   // 20261107 ZJH 逐条轮廓
            abi::OverlayItem poly;                          // 20261107 ZJH 一条折线
            poly.kind = abi::OverlayKind::Polyline;         // 20261107 ZJH 折线
            poly.color = abi::OverlayColor::Ok;             // 20261107 ZJH 绿
            poly.pts = c;                                   // 20261107 ZJH 轮廓点（x = 列、y = 行）
            vec << poly;                                    // 20261107 ZJH 收下
        }
    } else {   // 20261107 ZJH 没有轮廓（编码板，或圆点板轮廓没取到）：每个点一个小圆（半径见上 dRadius）
        for (const QPointF& p : r.vecPoints) {              // 20261107 ZJH 逐点
            abi::OverlayItem dot;                           // 20261107 ZJH 一个小圆
            dot.kind = abi::OverlayKind::Circle;            // 20261107 ZJH 圆
            dot.color = abi::OverlayColor::Ok;              // 20261107 ZJH 绿
            dot.dRow = p.y();                               // 20261107 ZJH 圆心行
            dot.dCol = p.x();                               // 20261107 ZJH 圆心列
            dot.dRadius = dRadius;                          // 20261107 ZJH 半径
            vec << dot;                                     // 20261107 ZJH 收下
        }
    }
    // 20261109 ZJH T4 部分找到（Halcon 风格圆点板一角出了画面 / 被挡住）：缺的格位落在图内的画红叉（两笔斜线，交点在推算的圆心上）
    const double dArm = 1.5 * dRadius;                      // 20261109 ZJH 叉的半臂长（比点的小圆大一点，看得出是叉）
    for (const QPointF& p : r.vecMissing) {                 // 20261109 ZJH 逐个缺位
        for (int s = -1; s <= 1; s += 2) {                  // 20261109 ZJH 两笔：左上 → 右下、左下 → 右上
            abi::OverlayItem stroke;                        // 20261109 ZJH 一笔
            stroke.kind = abi::OverlayKind::Polyline;       // 20261109 ZJH 折线（两点）
            stroke.color = abi::OverlayColor::Ng;           // 20261109 ZJH 红
            stroke.pts << QPointF(p.x() - dArm, p.y() - s * dArm) << QPointF(p.x() + dArm, p.y() + s * dArm);   // 20261109 ZJH 关于缺位中心对称
            vec << stroke;                                  // 20261109 ZJH 收下
        }
    }
    vec << text;   // 20261107 ZJH 字最后画（压在轮廓上面）
    return vec;    // 20261107 ZJH 交回
}

// 20261108 ZJH T3 认板型：表单里的格距 / 直径比 / 镜头参数沿用（格距图上量不出；Halcon 风格圆点板先 find_calib_object 要镜头起始参数）
vision::CalibBoardRecognition calibRecognizeBoard(const CalibWizardInput& input, CalibBoardChoice eCurrent, const HalconCpp::HImage& hoImage) {
    return vision::CalibSolver::recognizeBoard(hoImage, eCurrent, input.gridBoard, input.dCellPitchMm, input.setup);   // 20261108 ZJH 交回求解器的结果
}

// 20261108 ZJH T3 认出的板一句话
QString calibRecognizedBoardText(const vision::CalibBoardRecognition& rec) {
    const QString strName = vision::calibBoardTypeName(rec.eType);   // 20261108 ZJH 板型名（AlignSim 界面字）
    bool bGrid = false;                                              // 20261108 ZJH 是不是无码规则板四种之一（才有列 × 行）
    vision::calibGridTypeOf(rec.eType, &bGrid);                      // 20261108 ZJH 只问是不是
    if (!bGrid) return strName;                                      // 20261108 ZJH DM 码棋盘格 / 官方板：只有名字
    // 20261108 ZJH 「对称圆点 10×7」；反色的带一句（认板型连反色一起改）
    return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "%1 %2×%3%4").arg(strName).arg(rec.grid.nCols).arg(rec.grid.nRows)
        .arg(rec.grid.bInvert ? QCoreApplication::translate("quartz::ui::CalibWizardLogic", "（反色）") : QString());
}

// 20261108 ZJH T3 认板型之后提示行那句
QString calibRecognizeHint(CalibBoardChoice eOld, const vision::CalibBoardRecognition& rec, bool bApplied) {
    const QString strOld = vision::calibBoardTypeName(eOld);    // 20261108 ZJH 原板型名
    const QString strNew = calibRecognizedBoardText(rec);       // 20261108 ZJH 认出的板
    // 20261108 ZJH 前面已有按原板型找到的图：不改，问一句是不是换了板
    if (!bApplied) return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "按『%1』没找到；这张像是『%2』，跟前面几张不是同一块板？").arg(strOld, strNew);
    if (rec.eType == CalibBoardChoice::DmChessboard) {   // 20261108 ZJH DM 码棋盘格：没有列行数；码里有格距就填上了
        if (rec.dCodedPitchMm > 0.0) {                   // 20261108 ZJH 填了格距：说填成多少
            return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "按『%1』没找到；这张认出是『%2』，已改好板型，格距按码里写的填成 %3 mm")
                .arg(strOld, strNew, QString::number(rec.dCodedPitchMm, 'g', 6));
        }
        return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "按『%1』没找到；这张认出是『%2』，已改好板型——格距请照板上标称填").arg(strOld, strNew);   // 20261108 ZJH 没填格距
    }
    // 20261108 ZJH 无码规则板：板型、列数、行数（反色）都改了，格距图上量不出
    return QCoreApplication::translate("quartz::ui::CalibWizardLogic", "按『%1』没找到；这张认出是『%2』，已改好板型与列数行数——格距请照板上标称填").arg(strOld, strNew);
}

// 20261108 ZJH T3 打开已有标定：按标定文件还原模式与板型
namespace {
// 20261111 ZJH 按内参层记的那句板描述还原板型（v1 的 plate.plateDescr 与 v2 的 intrinsics.plateDescr 共用），认出来写进 out（含把 out.mode 细分成 Plate / CodedBoard / GridBoard）
void restoreBoardFromDescr(const QString& strDescr, CalibRecordedSetup* pOut);
}   // namespace

CalibRecordedSetup calibRecordedSetup(const QJsonObject& o) {
    CalibRecordedSetup out;   // 20261108 ZJH 交回值，缺省没读出
    // 20261111 ZJH P2：新格式（version 2）两层各一块：映射层存在时向导停在它的模式（比例 / 九点），内参层存在时板型照它记的还原（切到标定板模式时就是对的）
    if (o.value(QStringLiteral("version")).toInt(1) >= 2) {
        const bool bHasIntr = o.contains(QStringLiteral("intrinsics"));   // 20261111 ZJH 有内参层
        const bool bHasMap = o.contains(QStringLiteral("mapping"));       // 20261111 ZJH 有映射层
        if (!bHasIntr && !bHasMap) return out;                            // 20261111 ZJH 什么都没有：不还原
        out.bValid = true;                                                // 20261111 ZJH 读出了
        out.mode = CalibWizardMode::Plate;                                // 20261111 ZJH 只有内参层时：板模式
        if (bHasIntr) restoreBoardFromDescr(o.value(QStringLiteral("intrinsics")).toObject().value(QStringLiteral("plateDescr")).toString().trimmed(), &out);   // 20261111 ZJH 板型
        if (bHasMap) {                                                    // 20261111 ZJH 有映射层：模式停在它
            bool bMapOk = false;                                          // 20261111 ZJH 映射模式认不认得
            const vision::CalibMode eMap = vision::calibModeFromString(o.value(QStringLiteral("mapping")).toObject().value(QStringLiteral("mode")).toString(), &bMapOk);
            if (bMapOk && eMap == vision::CalibMode::Scale) out.mode = CalibWizardMode::Scale;        // 20261111 ZJH 比例
            else if (bMapOk && eMap == vision::CalibMode::NPoint) out.mode = CalibWizardMode::NPoint;  // 20261111 ZJH 九点
        }
        return out;   // 20261111 ZJH 交回
    }
    bool bOk = false;         // 20261108 ZJH 模式认不认得
    const vision::CalibMode eMode = vision::calibModeFromString(o.value(QStringLiteral("mode")).toString(), &bOk);   // 20261108 ZJH 文件里的模式
    if (!bOk || eMode == vision::CalibMode::None) return out;   // 20261108 ZJH 认不出 / 没有标定：不还原
    out.bValid = true;                                          // 20261108 ZJH 读出了模式
    if (eMode == vision::CalibMode::Scale) { out.mode = CalibWizardMode::Scale; return out; }     // 20261108 ZJH 比例
    if (eMode == vision::CalibMode::NPoint) { out.mode = CalibWizardMode::NPoint; return out; }   // 20261108 ZJH 九点
    out.mode = CalibWizardMode::Plate;   // 20261108 ZJH 板模式（板型认出来再细分）
    restoreBoardFromDescr(o.value(QStringLiteral("plate")).toObject().value(QStringLiteral("plateDescr")).toString().trimmed(), &out);   // 20261108 ZJH 记的那句
    return out;   // 20261108 ZJH 交回
}

namespace {
void restoreBoardFromDescr(const QString& strDescr, CalibRecordedSetup* pOutSetup) {
    CalibRecordedSetup& out = *pOutSetup;   // 20261111 ZJH 下面沿用原来的写法（out.xxx）
    // 20261108 ZJH 官方板：记的是板描述文件名（.descr / .cpd）
    if (strDescr.endsWith(QStringLiteral(".descr"), Qt::CaseInsensitive) || strDescr.endsWith(QStringLiteral(".cpd"), Qt::CaseInsensitive)) {
        out.bBoardKnown = true;                                     // 20261108 ZJH 认出
        out.eBoard = CalibBoardChoice::HalconPlate;                 // 20261108 ZJH 官方板
        out.strPlateRef = vision::calibNormalizePlateRef(strDescr); // 20261108 ZJH 内置的规整成 ${APPDIR}/calib/<名>
        return;                                                     // 20261108 ZJH 交回
    }
    static const QRegularExpression s_rePitch(QStringLiteral("([0-9]+(?:\\.[0-9]+)?)\\s*mm"));   // 20261108 ZJH 句末「1 mm」「2.5 mm」
    const QRegularExpressionMatch mPitch = s_rePitch.match(strDescr);                             // 20261108 ZJH 格距
    // 20261108 ZJH DM 码棋盘格：求解器记的「DataMatrix 编码棋盘格，格距 x mm」（这一句不翻译，开头的英文字固定）
    if (strDescr.startsWith(QStringLiteral("DataMatrix"))) {
        out.bBoardKnown = true;                                     // 20261108 ZJH 认出
        out.eBoard = CalibBoardChoice::DmChessboard;                // 20261108 ZJH DM 码棋盘格
        out.mode = CalibWizardMode::CodedBoard;                     // 20261108 ZJH 模式跟着细分
        if (mPitch.hasMatch()) out.dPitchMm = mPitch.captured(1).toDouble();   // 20261108 ZJH 格距
        return;                                                     // 20261108 ZJH 交回
    }
    // 20261108 ZJH 无码规则板：calibGridBoardDescription 那句以板型名开头（「对称圆点 10×7，圆心距 1 mm」）。
    // 板型名按中文原文与当前界面语言各认一次（记的时候是哪种语言就是哪种）；「名字 + 空格」比前缀，「对称圆点」不会误认「非对称圆点」
    for (vision::CalibGridBoardType e : {vision::CalibGridBoardType::Chessboard, vision::CalibGridBoardType::CircleSymmetric,
                                         vision::CalibGridBoardType::CircleAsymmetric, vision::CalibGridBoardType::HalconCircle}) {
        static const QStringList s_lstZh = {QStringLiteral("棋盘格"), QStringLiteral("对称圆点"), QStringLiteral("非对称圆点"), QStringLiteral("Halcon 风格圆点板")};   // 20261108 ZJH 与枚举同序的中文原文（与数据比对）  // i18n: skip
        const QString strZh = s_lstZh.value(static_cast<int>(e));            // 20261108 ZJH 中文原文
        const QString strCur = vision::calibGridBoardTypeName(e);            // 20261108 ZJH 当前界面语言的名字
        if (!strDescr.startsWith(strZh + QLatin1Char(' ')) && !strDescr.startsWith(strCur + QLatin1Char(' '))) continue;   // 20261108 ZJH 不是这种
        out.bBoardKnown = true;                                     // 20261108 ZJH 认出
        out.eBoard = vision::calibBoardTypeOf(e);                   // 20261108 ZJH 板型
        out.mode = CalibWizardMode::GridBoard;                      // 20261108 ZJH 模式跟着细分
        static const QRegularExpression s_reSize(QStringLiteral("(\\d+)×(\\d+)"));   // 20261108 ZJH 「10×7」
        const QRegularExpressionMatch mSize = s_reSize.match(strDescr);              // 20261108 ZJH 列 × 行
        if (mSize.hasMatch()) { out.nCols = mSize.captured(1).toInt(); out.nRows = mSize.captured(2).toInt(); }   // 20261108 ZJH 记下
        if (mPitch.hasMatch()) out.dPitchMm = mPitch.captured(1).toDouble();      // 20261108 ZJH 格距 / 圆心距
        // 20261108 ZJH 反色：句末「（反色）」（中文原文或当前界面语言）
        out.bInvert = strDescr.contains(QStringLiteral("（反色）")) || strDescr.contains(QCoreApplication::translate("CalibGridBoard", "（反色）"));   // i18n: skip
        return;                                                     // 20261108 ZJH 交回
    }
    return;   // 20261108 ZJH 板模式、板型认不出：板型照缺省
}
}   // namespace

// 20261107 ZJH 一个工位的标定向导能从哪几台相机采图
QVector<CalibGrabSource> calibGrabSources(const vision::Solution& sol, const QString& strStation) {
    QVector<CalibGrabSource> vec;                              // 20261107 ZJH 交回的候选
    const vision::StationDef* pDef = sol.station(strStation);  // 20261107 ZJH 方案里的这个工位
    if (!pDef) return vec;                                     // 20261107 ZJH 工位不在：空
    // 20261107 ZJH 读盘来源（图片文件 / 文件夹）：工位不开相机，宿主取不到相机帧
    auto fnDisk = [](const vision::StationDef& def) {
        const vision::FrameSourceKind e = vision::frameSourceOf(def).kind;   // 20261107 ZJH 图从哪来（唯一的判定处）
        return e == vision::FrameSourceKind::File || e == vision::FrameSourceKind::Folder;   // 20261107 ZJH 文件 / 文件夹 = 读盘
    };
    // 20261107 ZJH 这台相机收过没有（同一台只列一次）
    auto fnHas = [&vec](const QString& strCam) {
        return std::any_of(vec.cbegin(), vec.cend(), [&strCam](const CalibGrabSource& s) { return s.strCamera == strCam; });   // 20261107 ZJH 按相机名比
    };
    // 20261107 ZJH 普通工位：它自己的相机（去空、去重、保序）
    if (!vision::isAssemblyStation(*pDef)) {
        if (fnDisk(*pDef)) return vec;   // 20261107 ZJH 读盘来源：空
        // 20261107 ZJH 逐台看相机表
        for (const QString& strCam : pDef->lstCameras) {
            if (!strCam.isEmpty() && !fnHas(strCam)) vec.push_back(CalibGrabSource{strCam, strStation});   // 20261107 ZJH 收下（替它取图的就是自己）
        }
        return vec;   // 20261107 ZJH 交回
    }
    // 20261107 ZJH 对位（装配）工位：自己不取图，相机在它的位置工位上——读位置表
    assembly::AssemblyDef def;                                     // 20261107 ZJH 装配定义
    if (!assembly::assemblyDefOf(*pDef, &def, nullptr)) return vec;   // 20261107 ZJH 读不出：空
    // 20261107 ZJH 按表序逐个位置
    for (const assembly::AsmPosition& pos : def.vecPositions) {
        const QString strPosSt = assembly::positionStationOf(strStation, pos);   // 20261107 ZJH 它的位置工位名
        const vision::StationDef* pPos = sol.station(strPosSt);                  // 20261107 ZJH 位置工位
        if (!pPos || fnDisk(*pPos)) continue;   // 20261107 ZJH 位置工位不在 / 读盘来源：这个位置不算
        const QString strCam = !pos.strCamera.isEmpty() ? pos.strCamera : pPos->lstCameras.value(0);   // 20261107 ZJH 表里写的相机，没写取位置工位的
        if (strCam.isEmpty() || fnHas(strCam)) continue;   // 20261107 ZJH 没相机 / 这台已收：跳过
        vec.push_back(CalibGrabSource{strCam, strPosSt});  // 20261107 ZJH 收下（第一个用这台相机的位置工位替它取图）
    }
    return vec;   // 20261107 ZJH 交回
}

}
