// 20260915 ZJH M5-T2：标定向导的非界面部分（见 CalibWizardLogic.h 头注）
#include "CalibWizardLogic.h"
#include "PathExpand.h"

#include <HalconCpp.h>
#include <QFileInfo>
#include <cmath>

namespace quartz::ui {

QString calibWizardModeName(CalibWizardMode mode) {
    switch (mode) {
    case CalibWizardMode::Scale:  return QStringLiteral("比例");
    case CalibWizardMode::NPoint: return QStringLiteral("九点");
    case CalibWizardMode::Plate:  return QStringLiteral("标定板");
    case CalibWizardMode::CodedBoard: return QStringLiteral("编码棋盘格");  // 20260929 ZJH 新增模式
    }
    return QString();
}

namespace {
// 20260929 ZJH 标定板 / 编码棋盘格共用的读图：任何一张读不了就整体失败，并说清是哪张
bool readCalibImages(const QStringList& lstPaths, QVector<HalconCpp::HImage>* pOut, QString* pErr) {
    // 20260929 ZJH 逐张读（路径可带 ${环境变量}）
    for (const QString& strPath : lstPaths) {
        try {
            HalconCpp::HImage ho;
            ho.ReadImage(abi::expandEnv(strPath).toUtf8().constData());
            pOut->push_back(ho);
        } catch (HalconCpp::HException& e) {
            *pErr = QStringLiteral("读图失败：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;  // 读不了：交回是哪张
        }
    }
    return true;  // 全部读到
}
}   // namespace

QString calibFileFor(const QString& strStation) {
    QString strName = strStation;
    strName.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QLatin1Char('\\'), QLatin1Char('_'));
    return strName + QStringLiteral(".calib.json");
}

double pixelDistance(double dRow1, double dCol1, double dRow2, double dCol2) {
    return std::sqrt((dRow2 - dRow1) * (dRow2 - dRow1) + (dCol2 - dCol1) * (dCol2 - dCol1));
}

QStringList calibSummaryLines(const vision::CalibTable& table, const vision::CalibSolveReport* pReport) {
    QStringList lst;
    lst << QStringLiteral("模式：%1").arg(vision::calibModeToString(table.mode()));
    if (table.hasScale()) {
        const double dMmPerPx = table.mmPerPixel();
        lst << QStringLiteral("比例：%1 mm/px（%2 µm/px）%3")
                   .arg(QString::number(dMmPerPx, 'g', 6), QString::number(dMmPerPx * 1000.0, 'g', 5),
                        table.nonlinear() ? QStringLiteral("，含畸变校正") : QString());
    }
    const vision::CalibResidual& r = table.residual();
    if (r.valid()) {
        lst << QStringLiteral("残差（%1 点）：RMS %2 px / 最大 %3 px；RMS %4 mm / 最大 %5 mm")
                   .arg(r.nCount).arg(QString::number(r.dRmsPx, 'g', 4), QString::number(r.dMaxPx, 'g', 4),
                                       QString::number(r.dRmsMm, 'g', 4), QString::number(r.dMaxMm, 'g', 4));
    } else {
        lst << QStringLiteral("残差：无（比例标定只有一个数，没有可比对的点）");
    }
    if (pReport) {
        lst << QStringLiteral("检出标定板：%1 张；HALCON 重投影误差 %2 px（经验值：离 0.1 px 越远越不可信）")
                   .arg(pReport->nUsedPoses).arg(QString::number(pReport->dHalconErrorPx, 'g', 4));
        if (!pReport->vecFailedImages.isEmpty()) {
            QStringList lstIdx;
            for (int i : pReport->vecFailedImages) lstIdx << QString::number(i + 1);
            lst << QStringLiteral("没检出标定板的图（第几张）：%1").arg(lstIdx.join(QStringLiteral("、")));
            // 20260929 ZJH 逐张带上原因（求解器记下的中文原因 + HALCON 原码），现场照着改，不用再猜
            for (const QString& s : pReport->lstFailedReasons) lst << QStringLiteral("  原因：%1").arg(s);
        }
        // 20260929 ZJH 放宽平滑才找到板的图：能用但偏噪 / 偏暗
        for (const QString& s : pReport->lstRetriedNotes) lst << QStringLiteral("  勉强检出：%1").arg(s);
        if (pReport->quality.bValid) {
            lst << QStringLiteral("质量：%1%2").arg(pReport->quality.bUsable ? QStringLiteral("可用。") : QStringLiteral("不建议使用。"), pReport->quality.strVerdict);
            for (const QString& s : pReport->quality.lstAdvice) lst << QStringLiteral("  建议：%1").arg(s);
        }
    }
    return lst;
}

CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut) {
    CalibWizardOutcome out;
    if (!pOut) { out.strError = QStringLiteral("没有输出表"); return out; }
    QString strErr;
    switch (input.mode) {
    case CalibWizardMode::Scale:
        if (!(input.dKnownLengthMm > 0.0)) { out.strError = QStringLiteral("已知长度要大于 0 mm"); return out; }
        if (!(input.dPixelLength > 0.0)) { out.strError = QStringLiteral("像素长度要大于 0（在图上点两点，或直接填）"); return out; }
        if (!vision::CalibSolver::solveScale(input.dKnownLengthMm, input.dPixelLength, pOut, &strErr)) { out.strError = strErr; return out; }
        out.bOk = true;
        break;
    case CalibWizardMode::NPoint:
        if (input.vecPoints.size() < (input.bProjective ? 4 : 3)) {
            out.strError = QStringLiteral("%1至少要 %2 对点（现在 %3 对）")
                               .arg(input.bProjective ? QStringLiteral("投影模式") : QStringLiteral("仿射模式")).arg(input.bProjective ? 4 : 3).arg(input.vecPoints.size());
            return out;
        }
        if (!vision::CalibSolver::solveNPoint(input.vecPoints, input.bProjective, pOut, &strErr)) { out.strError = strErr; return out; }
        out.bOk = true;
        break;
    case CalibWizardMode::Plate: {
        if (input.lstImagePaths.size() < 3) { out.strError = QStringLiteral("标定板至少要 3 张不同姿态的图（现在 %1 张）").arg(input.lstImagePaths.size()); return out; }
        if (input.strPlateDescr.trimmed().isEmpty()) { out.strError = QStringLiteral("没选板描述文件（.descr / .cpd）"); return out; }
        const QString strDescr = abi::expandEnv(input.strPlateDescr);
        if (!QFileInfo::exists(strDescr)) { out.strError = QStringLiteral("板描述文件不存在：%1").arg(strDescr); return out; }
        vision::CalibPlateInput in;
        in.strPlateDescr = input.strPlateDescr;
        in.setup = input.setup;
        in.nRefPoseIndex = input.nRefPose;
        in.dOriginDxMm = input.dOriginDxMm;
        in.dOriginDyMm = input.dOriginDyMm;
        in.dPlateThicknessMm = input.dPlateThicknessMm;  // 20260929 ZJH 测量面高度补偿原样交给求解器
        in.dPartHeightMm = input.dPartHeightMm;
        if (!readCalibImages(input.lstImagePaths, &in.vecImages, &out.strError)) return out;
        out.report = vision::CalibSolver::solvePlate(in, pOut);
        if (!out.report.bOk) { out.strError = out.report.strError.isEmpty() ? QStringLiteral("标定板求解失败") : out.report.strError; return out; }
        out.bOk = true;
        break;
    }
    case CalibWizardMode::CodedBoard: {
        // 20260929 ZJH 编码棋盘格：不要板描述文件，板上每个码自带格坐标；要格距把格子换成毫米
        if (input.lstImagePaths.size() < 3) { out.strError = QStringLiteral("编码棋盘格至少要 3 张不同姿态的图（现在 %1 张）").arg(input.lstImagePaths.size()); return out; }
        if (!(input.dCellPitchMm > 0.0)) { out.strError = QStringLiteral("格距要大于 0 mm（看板上的标称，如 1 mm）"); return out; }
        vision::CalibCodedBoardInput in;
        in.board.dCellPitchMm = input.dCellPitchMm;
        in.setup = input.setup;
        in.nRefPoseIndex = input.nRefPose;
        in.dOriginDxMm = input.dOriginDxMm;
        in.dOriginDyMm = input.dOriginDyMm;
        in.dPlateThicknessMm = input.dPlateThicknessMm;
        in.dPartHeightMm = input.dPartHeightMm;
        if (!readCalibImages(input.lstImagePaths, &in.vecImages, &out.strError)) return out;
        out.report = vision::CalibSolver::solveCodedBoard(in, pOut);
        if (!out.report.bOk) { out.strError = out.report.strError.isEmpty() ? QStringLiteral("编码棋盘格求解失败") : out.report.strError; return out; }
        out.bOk = true;
        break;
    }
    }
    // 20260929 ZJH 两种板都带求解报告；比例 / 九点没有
    const bool bBoard = (input.mode == CalibWizardMode::Plate || input.mode == CalibWizardMode::CodedBoard);
    out.lstSummary = calibSummaryLines(*pOut, bBoard ? &out.report : nullptr);
    // 20260929 ZJH 有损格式只有这里查得了（求解器只见像素、不见文件名）
    if (bBoard) {
        const QString strLossy = vision::calibLossyImageAdvice(input.lstImagePaths);
        if (!strLossy.isEmpty()) out.lstSummary << QStringLiteral("  建议：%1").arg(strLossy);
    }
    return out;
}

}
