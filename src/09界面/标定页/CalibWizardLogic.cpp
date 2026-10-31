// 20260915 ZJH M5-T2：标定向导的非界面部分（见 CalibWizardLogic.h 头注）
#include "CalibWizardLogic.h"
#include "PathExpand.h"

#include <HalconCpp.h>
#include <QFileInfo>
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
    }
    return QString();  // 20261031 ZJH 枚举值不在上面四种时交回空串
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

// 20261031 ZJH 标定文件名：工位名里的路径分隔符换成下划线，再加扩展名
QString calibFileFor(const QString& strStation) {
    QString strName = strStation;  // 20261031 ZJH 从工位名起
    // 20261031 ZJH 正反两种斜杠都换成下划线，免得被当成子目录
    strName.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QLatin1Char('\\'), QLatin1Char('_'));
    return strName + QStringLiteral(".calib.json");  // 20261031 ZJH 交回文件名（相对 recipes 目录）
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
    if (table.hasScale()) {  // 20261031 ZJH 有比例才写比例这一行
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

// 20261031 ZJH 按模式校验输入并求解：标定表写进 pOut，结果与摘要放进交回值
CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut) {
    CalibWizardOutcome out;  // 20261031 ZJH 交回的结果
    // 20261031 ZJH 没给输出表：直接失败
    if (!pOut) { out.strError = QCoreApplication::translate("quartz::ui::CalibWizardLogic", "没有输出表"); return out; }
    QString strErr;          // 20261031 ZJH 求解器写回的失败原因
    switch (input.mode) {    // 20261031 ZJH 按模式分派
    case CalibWizardMode::Scale:  // 20261031 ZJH 比例模式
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
        const QString strDescr = abi::expandEnv(input.strPlateDescr);  // 20261031 ZJH 展开环境变量后的板描述文件路径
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
    }
    // 20260929 ZJH 两种板都带求解报告；比例 / 九点没有
    const bool bBoard = (input.mode == CalibWizardMode::Plate || input.mode == CalibWizardMode::CodedBoard);
    out.lstSummary = calibSummaryLines(*pOut, bBoard ? &out.report : nullptr);  // 20261031 ZJH 生成摘要：板模式带上求解报告
    // 20260929 ZJH 有损格式只有这里查得了（求解器只见像素、不见文件名）
    if (bBoard) {
        const QString strLossy = vision::calibLossyImageAdvice(input.lstImagePaths);  // 20261031 ZJH 图集里有 JPG 之类的有损格式就给一条建议
        // 20261031 ZJH 有建议就追加进摘要
        if (!strLossy.isEmpty()) out.lstSummary << QCoreApplication::translate("quartz::ui::CalibWizardLogic", "  建议：%1").arg(strLossy);
    }
    return out;  // 20261031 ZJH 交回结果与摘要（各模式的失败分支已在上面提前交回）
}

}
