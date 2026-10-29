#include "DeformableMatchTool.h"
#include "BaseTransform.h"
#include "CavityAssign.h"   // 20260928 ZJH ⑤b P5b：固定穴位（三个匹配共用）
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"    // abi::resolveRecipePath
#include "ToolHelpers.h"
#include "AssetLock.h"     // 20260929 ZJH 规范审查 P2-a：assetLockFor（四个训练型算子共用）
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
// 与差分比对/NCC 同一套：按资产基名互斥，不同节点/产品的模型互不相干
// 20260929 ZJH 规范审查 P2-a：assetLockFor 挪到 06检测工具/00公共/AssetLock.h，四个训练型算子共用一份。原来这里照抄的那份
// 没有把键规范化（形状匹配那份有：反斜杠 / 大小写 / a/./x 算同一个文件），同一份资产换种写法会拿到两把锁；合并后一并补上
// 单应把模型坐标系里的点（原点 = 参考点）映到当前图：返回 (row, col)
QPointF modelToImage(const HalconCpp::HHomMat2D& hom, double dRelRow, double dRelCol) {
    double dQy = 0.0, dQw = 1.0;
    const double dQx = hom.ProjectiveTransPoint2d(dRelRow, dRelCol, 1.0, &dQy, &dQw);
    if (std::abs(dQw) < 1e-12) return QPointF(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN());
    return QPointF(dQx / dQw, dQy / dQw);   // x 存 row、y 存 col，只在本文件内部这么用
}
// 20261029 ZJH 全仓审核 P3a：透视档单应把模型原点 (0,0) 按 point_2d 映过去的是位姿口径（与形状匹配同源），带旋转时与参考点此刻的
// 实际像素位置差 (A − I)·(0.5, 0.5)，180° 实测 1.46 px；像素口径（projective_trans_pixel 同义）= 映 (0.5, 0.5) 再减 0.5。
// 描述符档不用它：它的单应由兴趣点（像素中心口径）对应解出，映 (0,0) 本身就是实际像素位置（实测 180° 偏 0.07 px）
QPointF modelOriginPixel(const HalconCpp::HHomMat2D& hom) {
    const QPointF pt = modelToImage(hom, 0.5, 0.5);                    // 20261029 ZJH 原点像素的左上角口径坐标（w≈0 时 NaN 顺传）
    return QPointF(pt.x() - 0.5, pt.y() - 0.5);                        // 20261029 ZJH 挪回像素中心口径：x = 行、y = 列
}
// 20261029 ZJH 审核 P3b1：同一换算推广到模型坐标系里任一点（透视档的四角框也要按实际像素位置画，原先按位姿口径画、180° 偏约 1.4 px）
QPointF modelPointPixel(const HalconCpp::HHomMat2D& hom, double dRelRow, double dRelCol) {
    const QPointF pt = modelToImage(hom, dRelRow + 0.5, dRelCol + 0.5);   // 20261029 ZJH 这个点所在像素的左上角口径坐标（w≈0 时 NaN 顺传）
    return QPointF(pt.x() - 0.5, pt.y() - 0.5);                           // 20261029 ZJH 挪回像素中心口径：x = 行、y = 列
}
}   // namespace

QString DeformableMatchTool::modelExt() const { return isDescriptor() ? QStringLiteral(".dsm") : QStringLiteral(".dfm"); }

QString DeformableMatchTool::assetStem() const {
    const QString strBase = abi::resolveRecipePath(m_params.modelFile());
    if (strBase.isEmpty()) return QString();
    const qsizetype nSlash = std::max(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strBase.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return (nDot > nSlash) ? strBase.left(nDot) : strBase;
}

bool DeformableMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "refImage 为空，无法训练"); return false; }
    try {
        HalconCpp::HImage ref;
        ref.ReadImage(strRef.toUtf8().constData());
        const DefRect1 r = m_params.modelRoi();
        HalconCpp::HRegion hoRoi; hoRoi.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);
        const HalconCpp::HImage tmpl = ref.ReduceDomain(hoRoi);
        // 20261029 ZJH 全仓审核 A5 第 6 条同款（P2d1 相邻项）：模型原点 = 训练域（模型框离散成像素区域、再与图像域求交）的重心——
        // 三种模型的缺省原点都在这里，查找报的位置也是它。原先取框的端点中点：整数框两者相同，界面拖出来的小数框差到零点几像素，
        // base 整体平移。先算进局部量，建模成功后再一起写成员（失败时模型状态不变）。与灰度匹配 P2d1 的修法逐条相同
        double dCogRow = 0.0, dCogCol = 0.0;                                   // 20261029 ZJH 训练域重心（行、列）
        tmpl.GetDomain().AreaCenter(&dCogRow, &dCogCol);                       // 20261029 ZJH 与 HALCON 定模型原点同一个区域
        if (isDescriptor()) {
            // 描述符模型：角点检测器 + 缺省描述符参数；Seed 固定，训练结果可复现
            HalconCpp::HDescriptorModel model;
            model.CreateUncalibDescriptorModel(tmpl, HalconCpp::HString(m_params.detector().toUtf8().constData()),
                                               HalconCpp::HTuple(), HalconCpp::HTuple(), HalconCpp::HTuple(), HalconCpp::HTuple(), 42);
            m_descModel = model;
        } else {
            // 形变模型（局部/透视同一个建模入口，找的时候分家）：'auto' 走 HTuple 字符串，数值走 HTuple 数
            const HalconCpp::HTuple htLevels = m_params.numLevels() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.numLevels())) : HalconCpp::HTuple("auto");
            const HalconCpp::HTuple htStep = m_params.angleStepDeg() > 0.0 ? HalconCpp::HTuple(m_params.angleStepDeg() * kPi / 180.0) : HalconCpp::HTuple("auto");
            const HalconCpp::HTuple htContrast = m_params.contrast() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.contrast())) : HalconCpp::HTuple("auto");
            const HalconCpp::HTuple htMinContrast = m_params.minContrast() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.minContrast())) : HalconCpp::HTuple("auto");
            HalconCpp::HDeformableModel model;
            if (m_params.mode() == QLatin1String("planar")) {
                // 20260922 ZJH 列向缩放改用自己的键（ScaleCMin/ScaleCMax），不再跟行向共用一对值。
                // 注：HALCON 文档写明 create 期的 AngleStart/AngleExtent/ScaleRMax/ScaleCMax「This parameter is not used」，
                // 这里照样传是为了保持与算子签名一一对应、便于对读文档；真正生效的范围在 find_* 那侧
                model.CreatePlanarUncalibDeformableModel(tmpl, htLevels, HalconCpp::HTuple(m_params.angleStartDeg() * kPi / 180.0),
                    HalconCpp::HTuple(m_params.angleExtentDeg() * kPi / 180.0), htStep, m_params.scaleMin(), HalconCpp::HTuple(m_params.scaleMax()),
                    HalconCpp::HTuple("auto"), m_params.scaleColMin(), HalconCpp::HTuple(m_params.scaleColMax()), HalconCpp::HTuple("auto"),
                    HalconCpp::HTuple("auto"), HalconCpp::HString("use_polarity"), htContrast, htMinContrast, HalconCpp::HTuple(), HalconCpp::HTuple());
            } else {
                model.CreateLocalDeformableModel(tmpl, htLevels, HalconCpp::HTuple(m_params.angleStartDeg() * kPi / 180.0),
                    HalconCpp::HTuple(m_params.angleExtentDeg() * kPi / 180.0), htStep, m_params.scaleMin(), HalconCpp::HTuple(m_params.scaleMax()),
                    HalconCpp::HTuple("auto"), m_params.scaleColMin(), HalconCpp::HTuple(m_params.scaleColMax()), HalconCpp::HTuple("auto"),
                    HalconCpp::HTuple("auto"), HalconCpp::HString("use_polarity"), htContrast, htMinContrast, HalconCpp::HTuple(), HalconCpp::HTuple());
            }
            m_defModel = model;
        }
        // 20261029 ZJH 参考点（发 base 用）= 训练域重心，见上（原注释「矩形域即中心」只对整数框成立）
        m_dRefRow = dCogRow; m_dRefCol = dCogCol;                              // 20261029 ZJH 模型原点 = 训练域重心
        // 20261029 ZJH 框的端点中点另存一份：写进 .model.json 的 refRow/refCol（模板窗格按「中点 ± 半宽半高」画模型框，语义不变）
        m_dRoiMidRow = (r.dR1 + r.dR2) * 0.5; m_dRoiMidCol = (r.dC1 + r.dC2) * 0.5;   // 20261029 ZJH 框中点
        m_dRefLen1 = (r.dC2 - r.dC1) * 0.5; m_dRefLen2 = (r.dR2 - r.dR1) * 0.5;
        m_strModelMode = m_params.mode();
        m_bHasModel = true;
        m_strNoModelReason.clear();
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "训练失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    return saveAssets(pErr);
}

bool DeformableMatchTool::saveAssets(QString* pErr) const {
    const QString strStem = assetStem();
    if (strStem.isEmpty()) return true;   // 没给路径 = 只在内存里，不是错误
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);
    std::lock_guard<std::mutex> guard(*pLock);
    const QString strModel = strStem + modelExt(), strJson = strStem + QStringLiteral(".model.json");
    const QString strTmpModel = strStem + QStringLiteral(".tmp") + modelExt(), strTmpJson = strStem + QStringLiteral(".tmp.model.json");
    QDir().mkpath(QFileInfo(strModel).absolutePath());
    auto cleanupTmp = [&] { QFile::remove(strTmpModel); QFile::remove(strTmpJson); };
    try {
        if (isDescriptor()) m_descModel.WriteDescriptorModel(strTmpModel.toUtf8().constData());
        else                m_defModel.WriteDeformableModel(strTmpModel.toUtf8().constData());
    } catch (HalconCpp::HException& e) {
        cleanupTmp();
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "写模型文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    QJsonObject o;
    o.insert(QStringLiteral("mode"), m_strModelMode);
    // 20261029 ZJH refRow/refCol 仍写框的端点中点（模板窗格 TemplateArtifacts 按它 ± refLen 画模型框，老读者语义不变）
    o.insert(QStringLiteral("refRow"), m_dRoiMidRow); o.insert(QStringLiteral("refCol"), m_dRoiMidCol);   // 20261029 ZJH 框中点
    o.insert(QStringLiteral("refLen1"), m_dRefLen1); o.insert(QStringLiteral("refLen2"), m_dRefLen2);
    // 20261029 ZJH 全仓审核 A5 第 6 条同款：新键 = 模型原点（训练域重心），装载时有它就用它发 base
    o.insert(QStringLiteral("cogRow"), m_dRefRow); o.insert(QStringLiteral("cogCol"), m_dRefCol);   // 20261029 ZJH 训练域重心
    o.insert(QStringLiteral("refImage"), m_params.refImage());
    QFile f(strTmpJson);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(QJsonDocument(o).toJson()) < 0) {
        cleanupTmp();
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "写模型元数据失败：%1").arg(strTmpJson);
        return false;
    }
    f.close();
    QFile::remove(strModel); QFile::remove(strJson);
    if (!QFile::rename(strTmpModel, strModel) || !QFile::rename(strTmpJson, strJson)) {
        cleanupTmp();
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "提交模型文件失败：%1").arg(strModel);
        return false;
    }
    return true;
}

bool DeformableMatchTool::loadAssets(QString* pErr) {
    const QString strStem = assetStem();
    if (strStem.isEmpty()) return false;
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);
    std::lock_guard<std::mutex> guard(*pLock);
    const QString strModel = strStem + modelExt(), strJson = strStem + QStringLiteral(".model.json");
    if (!QFile::exists(strModel) || !QFile::exists(strJson)) {
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "模型文件不存在：%1").arg(strModel);
        return false;
    }
    QFile f(strJson);
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "读不了元数据：%1").arg(strJson); return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString strMode = o.value(QStringLiteral("mode")).toString();
    if (strMode != m_params.mode()) {
        // 局部与透视共用 .dfm 后缀，靠元数据区分：拿透视模型去跑局部查找 HALCON 会直接抛错，这里先拦成一句人话
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "模型文件是按「%1」模式训的，当前模式是「%2」，请重训").arg(strMode, m_params.mode());
        return false;
    }
    try {
        if (isDescriptor()) { HalconCpp::HDescriptorModel m; m.ReadDescriptorModel(strModel.toUtf8().constData()); m_descModel = m; }
        else                { HalconCpp::HDeformableModel m; m.ReadDeformableModel(strModel.toUtf8().constData()); m_defModel = m; }
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "读模型失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    m_dRoiMidRow = o.value(QStringLiteral("refRow")).toDouble(); m_dRoiMidCol = o.value(QStringLiteral("refCol")).toDouble();   // 20261029 ZJH 框中点（新老格式都有）
    m_dRefLen1 = o.value(QStringLiteral("refLen1")).toDouble(); m_dRefLen2 = o.value(QStringLiteral("refLen2")).toDouble();
    // 20261029 ZJH 全仓审核 A5 第 6 条同款：参考点优先取训练域重心 cogRow/cogCol（20261029 起训的模型才有）。
    // **兼容**：老 .model.json 没有这两个键时照旧用框的端点中点——那批模型现场已按中点示教过下游 ROI，
    // 升级后若改用重心，整份配方的 ROI 会静默整体平移零点几像素；重训一次就自动换成重心口径
    const bool bHasCog = o.contains(QStringLiteral("cogRow")) && o.contains(QStringLiteral("cogCol"));   // 20261029 ZJH 新格式？
    if (bHasCog) {
        // 20261029 ZJH 新格式：参考点 = 训练域重心
        m_dRefRow = o.value(QStringLiteral("cogRow")).toDouble(); m_dRefCol = o.value(QStringLiteral("cogCol")).toDouble();
    } else {
        // 20261029 ZJH 老格式：参考点 = 框的端点中点（修前口径，逐字不变）
        m_dRefRow = m_dRoiMidRow; m_dRefCol = m_dRoiMidCol;
    }
    m_strModelMode = strMode;
    m_bHasModel = true;
    m_strNoModelReason.clear();
    return true;
}

bool DeformableMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    DeformableMatchParams next;
    if (!next.fromSet(params, pErr)) return false;
    // 20260916 ZJH 与 NCC 同一套：第一次 applyParams 不算点击；建模输入（含模式）改了旧模型作废
    const bool bFirst = !m_bParamsEverSet;
    const bool bTrainRequested = !bFirst && next.trainRequest() != m_params.trainRequest();
    const bool bInputsChanged = !bFirst && next.modelBuildInputsDiffer(m_params);
    const bool bSourceChanged = bFirst || next.modelFile() != m_params.modelFile() || next.refImage() != m_params.refImage();
    m_params = next;
    m_bParamsEverSet = true;
    QString strErr;
    if (bTrainRequested) {
        if (m_params.refImage().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("DeformableMatchTool", "trainRequest 递增了但 refImage 为空，无法训练"); return false; }
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
        return true;
    }
    if (bInputsChanged) {
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        m_bHasModel = false;
        m_strNoModelReason = QCoreApplication::translate("DeformableMatchTool", "未训练：模式/模型区域/建模参数已改而没有参考图可重训——请填 refImage 或递增 trainRequest 重训");
        return true;
    }
    if (!m_bHasModel || bSourceChanged) {
        if (!m_params.modelFile().isEmpty() && loadAssets(&strErr)) return true;
        // 源（参考图/模型文件路径）改了但既装不了也没得训：内存里的模型仍对应当前建模输入，留着——
        // 只是把参考图清空不该让一个训好的模型消失（用例照的就是这一条）
        if (m_bHasModel) return true;
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        m_bHasModel = false;
        m_strNoModelReason = m_params.modelFile().isEmpty() ? QString() : strErr;
    }
    return true;
}

QVector<abi::FieldDesc> DeformableMatchTool::outputFields() const {
    return {field("found", "找到", QMetaType::Bool), field("count", "个数", QMetaType::Int),
            field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "°"), field("score", "分数", QMetaType::Double),
            listField("rows", "全部行", QMetaType::Double, "px", "instance"), listField("cols", "全部列", QMetaType::Double, "px", "instance"),
            listField("scores", "全部分数", QMetaType::Double, "", "instance"),
            // 20260928 ZJH ⑤b：逐实例角度——局部档 NaN（只回位置），透视 / 描述符档是每个实例四角仿射逼近的转角；逐个检测的视图要它
            listField("angles", "全部角度", QMetaType::Double, "", "instance"),
            listField("bases", "全部位姿", QMetaType::QVariantList, "", "instance"),   // 20260928 ZJH ⑤a P5：逐实例位姿（透视档是近似）
            // 20260928 ZJH ⑤b P5b 固定穴位（R9）：各穴有没有料（instance 轴，按穴对齐）、有料穴数、穴位外——示教了穴位才写
            listField("cavityFilled", "各穴有料", QMetaType::Bool, "", "instance"),
            field("filled", "有料穴数", QMetaType::Int), field("outside", "穴位外", QMetaType::Int),
            listField("hom", "单应矩阵", QMetaType::Double, "", ""),
            field(abi::kFieldBase, "基准", QMetaType::UnknownType),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus DeformableMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});
    for (const char* szKey : {"row", "col", "angle"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20260928 ZJH ⑤b P5b：穴位三项一并清（变长模式不写；单跑沿用上一轮的表时不留上一轮穴位模式的值）
    for (const char* szKey : {"rows", "cols", "scores", "hom", "bases", "angles", "cavityFilled", "filled", "outside"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!m_bHasModel) {
        ctx.strError = m_strNoModelReason.isEmpty() ? QCoreApplication::translate("DeformableMatchTool", "未训练：没有模型文件也没有参考图") : m_strNoModelReason;
        return abi::ToolStatus::ConfigError;
    }
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("DeformableMatchTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        // 20260922 ZJH 搜索区域（与形状匹配 ShapeMatchTool.cpp 那一版同一套折算，逐条对齐）：
        //   · 判据是**实例中心**落在 domain 内，轮廓可以探出框外——HALCON 既有语义，算子不替用户外扩；
        //   · rect1 先折成 rect2 再过基准系：基准带旋转时轴对齐框会变成旋转框，
        //     按 r1c1r2c2 直接生成方向是错的（列差配 Len1、行差配 Len2）。
        // 改之前这里是把**整帧**直接喂给 find_*：20 MP 图上找 600×600 的模板，
        // 每个角度 × 每个缩放档都把整幅扫一遍，而零件只占视野一小块
        HalconCpp::HImage imgSearch = img;
        QVector<abi::OverlayItem> ovPre;
        if (m_params.searchMode() == QStringLiteral("roi")) {
            const DefRect1 sr = m_params.searchRoi();
            const double dRow0 = (sr.dR1 + sr.dR2) * 0.5, dCol0 = (sr.dC1 + sr.dC2) * 0.5;
            double dLen1 = std::abs(sr.dC2 - sr.dC1) * 0.5;
            double dLen2 = std::abs(sr.dR2 - sr.dR1) * 0.5;
            const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(ctx.hoBase, 0.0);
            dLen1 *= scBase.dAlongLen1;
            dLen2 *= scBase.dAlongLen2;
            const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, dRow0, dCol0);
            const double dPhi = abi::rotationOfBase(ctx.hoBase);
            HalconCpp::HRegion regSearch;
            regSearch.GenRectangle2(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2);
            imgSearch = img.ReduceDomain(regSearch);
            // 搜索框照常画出来（Info 色）：现场一眼看得出"只在这块找"，也看得出框是不是画偏了
            abi::OverlayItem itSearch; itSearch.kind = abi::OverlayKind::Rect; itSearch.color = abi::OverlayColor::Info;
            const double dCos = std::cos(dPhi), dSin = std::sin(dPhi);
            const double dAx = dLen1 * dCos, dAy = -dLen1 * dSin, dBx = dLen2 * dSin, dBy = dLen2 * dCos;
            itSearch.pts = {QPointF(ptBase.dCol - dAx - dBx, ptBase.dRow - dAy - dBy), QPointF(ptBase.dCol + dAx - dBx, ptBase.dRow + dAy - dBy),
                            QPointF(ptBase.dCol + dAx + dBx, ptBase.dRow + dAy + dBy), QPointF(ptBase.dCol - dAx + dBx, ptBase.dRow - dAy + dBy)};
            ovPre.push_back(itSearch);
        }
        const double dAStart = m_params.angleStartDeg() * kPi / 180.0, dAExt = m_params.angleExtentDeg() * kPi / 180.0;
        const bool bLocal = m_params.mode() == QLatin1String("local");
        HalconCpp::HTuple htScore, htRow, htCol, htHom;
        HalconCpp::HXLDCont hoDeformed;
        if (bLocal) {
            HalconCpp::HImage hoVectorField;
            m_defModel.FindLocalDeformableModel(imgSearch, &hoVectorField, &hoDeformed, dAStart, dAExt, m_params.scaleMin(), m_params.scaleMax(),
                                                m_params.scaleColMin(), m_params.scaleColMax(), m_params.minScore(), static_cast<Hlong>(m_params.numMatches()),
                                                m_params.maxOverlap(), 0, m_params.greediness(), HalconCpp::HTuple("deformed_contours"),
                                                HalconCpp::HTuple(), HalconCpp::HTuple(), &htScore, &htRow, &htCol);
        } else if (isDescriptor()) {
            // 描述符查找：分数口径统一成内点比例 0..1；NumMatches 至少 1（这个算子不认 0 = 全部）
            HalconCpp::FindUncalibDescriptorModel(imgSearch, HalconCpp::HTuple(m_descModel), HalconCpp::HTuple(), HalconCpp::HTuple(),
                                                  HalconCpp::HTuple(), HalconCpp::HTuple(), HalconCpp::HTuple(m_params.minScore()),
                                                  HalconCpp::HTuple(static_cast<Hlong>(std::max(1, m_params.numMatches()))),
                                                  HalconCpp::HTuple("inlier_ratio"), &htHom, &htScore);
        } else {
            HalconCpp::FindPlanarUncalibDeformableModel(imgSearch, HalconCpp::HTuple(m_defModel), HalconCpp::HTuple(dAStart), HalconCpp::HTuple(dAExt),
                                                        HalconCpp::HTuple(m_params.scaleMin()), HalconCpp::HTuple(m_params.scaleMax()),
                                                        HalconCpp::HTuple(m_params.scaleColMin()), HalconCpp::HTuple(m_params.scaleColMax()),
                                                        HalconCpp::HTuple(m_params.minScore()), HalconCpp::HTuple(static_cast<Hlong>(m_params.numMatches())),
                                                        HalconCpp::HTuple(m_params.maxOverlap()), HalconCpp::HTuple(static_cast<Hlong>(0)),
                                                        HalconCpp::HTuple(m_params.greediness()), HalconCpp::HTuple(), HalconCpp::HTuple(), &htHom, &htScore);
        }
        const Hlong nCount = htScore.Length();
        // 20260928 ZJH ⑤b P5b（R9）：示教了穴位 = 固定穴位模式（一个都没找到也走它：各穴都算空，列表照样按穴对齐）
        const QVector<QPointF> vecCavRef = cavity::parseCavities(m_params.cavities());
        if (nCount <= 0) {
            if (!vecCavRef.isEmpty()) return runCavities(ctx, table, vecCavRef, {}, {}, {}, {}, {}, HalconCpp::HTuple(), bLocal, ovPre);
            // 20260922 ZJH 没找到时也照画搜索框（与形状匹配同一条约定）：
            // "框画偏了导致找不到"是最常见的现场情形，看不见框就只能猜
            if (!ovPre.isEmpty()) table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ovPre));
            ctx.strError = cavity::notFoundText(m_params.minScore());
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {m_params.countMin() <= 0});
            return abi::ToolStatus::Ok;   // 找不到是业务结果
        }
        QVariantList rows, cols, scores, homList;
        QVariantList angles;   // 20260928 ZJH ⑤b：逐实例角度（与 rows 同序等长）
        QVariantList bases;   // 20260928 ZJH ⑤a P5：逐实例位姿（局部档纯平移；透视 / 描述符档是四角仿射逼近，坏的写六个 NaN）
        // 20260922 ZJH 搜索框排在最前：后面的结果图元画在它上面
        QVector<abi::OverlayItem> ov = ovPre;
        HalconCpp::HHomMat2D base;
        double dRow0 = dNaN, dCol0 = dNaN, dAngle0 = dNaN;
        // 20261029 ZJH 全仓审核 A5 第 8 条：第 0 个实例的位姿是否可用（局部档纯平移恒可用；透视 / 描述符档看四角仿射逼近是否全有限）。
        // 不可用时不发 base、标量按「未找到」处理，节点不通过——不发 base 的那一帧必须让判定收走（与位置修正同一条约定）
        bool bPose0Ok = true;                                                  // 20261029 ZJH 缺省可用（局部档不改它）
        if (bLocal) {
            for (Hlong i = 0; i < nCount; ++i) {
                rows << htRow[i].D(); cols << htCol[i].D(); scores << htScore[i].D();
                angles << dNaN;   // 20260928 ZJH ⑤b：局部形变只回位置，角度与标量 angle 同为 NaN
                HalconCpp::HHomMat2D hoInst; hoInst.HomMat2dIdentity();
                bases << QVariant(abi::homToTuple(hoInst.HomMat2dTranslate(htRow[i].D() - m_dRefRow, htCol[i].D() - m_dRefCol)));
            }
            dRow0 = htRow[0].D(); dCol0 = htCol[0].D();
            // 局部形变只回位置：base 是纯平移，角度 NaN（下游要角度请换透视/描述符，或串一个形状匹配）
            HalconCpp::HHomMat2D t; t.HomMat2dIdentity();
            base = t.HomMat2dTranslate(dRow0 - m_dRefRow, dCol0 - m_dRefCol);
            // 叠加 = 变形后的模型轮廓（所有匹配的轮廓串在一起），长轮廓抽稀到 ~300 点
            const Hlong nCont = hoDeformed.CountObj();
            for (Hlong i = 1; i <= nCont; ++i) {
                HalconCpp::HTuple htR, htC;
                hoDeformed.SelectObj(i).GetContourXld(&htR, &htC);
                const Hlong nPts = htR.Length();
                if (nPts < 2) continue;
                const Hlong nStride = std::max<Hlong>(1, nPts / 300);
                abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline;
                for (Hlong k = 0; k < nPts; k += nStride) it.pts.push_back(QPointF(htC[k].D(), htR[k].D()));
                ov.push_back(it);
            }
        } else {
            // 透视/描述符：每个匹配 9 个数。位置 = 单应把模型原点 (0,0) 映到图上；角度与 base 取自单应在模型区域四角上的最小二乘仿射逼近
            const HalconCpp::HTuple htRelR = HalconCpp::HTuple(-m_dRefLen2).Append(-m_dRefLen2).Append(m_dRefLen2).Append(m_dRefLen2);
            const HalconCpp::HTuple htRelC = HalconCpp::HTuple(-m_dRefLen1).Append(m_dRefLen1).Append(m_dRefLen1).Append(-m_dRefLen1);
            for (Hlong i = 0; i < nCount; ++i) {
                const HalconCpp::HHomMat2D hom(htHom.TupleSelectRange(9 * i, 9 * i + 8));
                // 20261029 ZJH 全仓审核 P3a：透视档换成参考点的实际像素位置（见 modelOriginPixel）；描述符档原样（本来就是）
                const QPointF ptOrigin = isDescriptor() ? modelToImage(hom, 0.0, 0.0) : modelOriginPixel(hom);   // 20261029 ZJH x = 行、y = 列
                rows << ptOrigin.x(); cols << ptOrigin.y(); scores << htScore[i].D();
                HalconCpp::HTuple htImgR, htImgC;
                abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline;   // 20261029 ZJH 四角框（挪到循环前：角点算一个画一个）
                for (Hlong k = 0; k < 4; ++k) {
                    const QPointF pt = modelToImage(hom, htRelR[k].D(), htRelC[k].D());
                    htImgR.Append(pt.x()); htImgC.Append(pt.y());
                    // 20261029 ZJH 审核 P3b1：四角框画在角点的实际像素位置，与输出点同口径——透视档单应是位姿口径，按 modelPointPixel 换算
                    // （原先直接画上面这组拟合用的点，180° 偏约 1.4 px）；描述符档单应映出来本身就是实际像素位置，原样画
                    const QPointF ptDraw = isDescriptor() ? pt : modelPointPixel(hom, htRelR[k].D(), htRelC[k].D());   // 20261029 ZJH x = 行、y = 列
                    it.pts.push_back(QPointF(ptDraw.y(), ptDraw.x()));   // 20261029 ZJH 叠加点是 (列, 行)
                }
                it.pts.push_back(it.pts.front());   // 闭合
                ov.push_back(it);
                // 20260928 ZJH ⑤a P5：每个实例都做一遍四角仿射逼近（原先只对第 0 个）；原点投影 w≈0 时 NaN 进 VectorToHomMat2d 会抛——
                // 逐实例接住，坏的写六个 NaN（与 rows[i]=NaN 同位），不让一个坏实例把整个节点打成 Failed
                // 20260928 ZJH ⑤b：角度与位姿一起算、一起写——中途抛了两者都写 NaN，不会一条写了一条没写而错位
                double dAngleInst = dNaN;
                QVariant varBaseInst = QVariant(abi::nanHomTuple());
                try {
                    HalconCpp::HHomMat2D affInst;
                    affInst.VectorToHomMat2d(htRelR, htRelC, htImgR, htImgC);
                    double dSyI = 0, dPhiI = 0, dThetaI = 0, dTxI = 0, dTyI = 0;
                    affInst.HomMat2dToAffinePar(&dSyI, &dPhiI, &dThetaI, &dTxI, &dTyI);   // 这个实例的转角（与第 0 个的 angle 同一算法）
                    // 20261029 ZJH 审核 P3b1：描述符档的单应由兴趣点（像素中心口径）对应解出，上面逼近出的仿射 A 是「直接套矩阵」的 point_2d 口径；
                    // 下游消费 base 走像素口径 p' = B(p + h) − h（h = (0.5, 0.5)），直接拿 A 当 B 带旋转时偏 (A − I)·h（90° 1.02、180° 1.30 px）。
                    // 换成 B = T(h)·A·T(−h)，像素口径消费时恰好还原 A(p)；线性部分不变，角度不受影响。
                    // 透视档不换：它的单应本来就是位姿口径（与形状匹配 hom_mat_2d 同源），逼近出来直接按像素口径消费是对的（P3a 已核）
                    if (isDescriptor()) {
                        affInst = affInst.HomMat2dTranslateLocal(-0.5, -0.5).HomMat2dTranslate(0.5, 0.5);   // 20261029 ZJH 先 −h、套 A、再 +h
                    }
                    HalconCpp::HHomMat2D toModelInst; toModelInst.HomMat2dIdentity();
                    toModelInst = toModelInst.HomMat2dTranslate(-m_dRefRow, -m_dRefCol);
                    varBaseInst = QVariant(abi::homToTuple(affInst.HomMat2dCompose(toModelInst)));
                    dAngleInst = dPhiI * 180.0 / kPi;
                } catch (HalconCpp::HException&) {
                    dAngleInst = dNaN;
                    varBaseInst = QVariant(abi::nanHomTuple());
                }
                angles << dAngleInst;
                bases << varBaseInst;
                if (i == 0) {
                    // 20261029 ZJH 全仓审核 A5 第 8 条：第 0 个**直接复用**上面逐实例算出的位姿与角度。原先在 try 之外对同一组点
                    // 再调一遍 VectorToHomMat2d——逐实例那次被接住的退化（四角里有 NaN / 共点），在这里抛出来冒到外层 catch，
                    // 整节点 Failed、其余好实例的结果全丢；HALCON 不抛而给 NaN 矩阵时则会发一个含 NaN 的 base
                    const QVariantList lstPose0 = varBaseInst.toList();       // 20261029 ZJH 第 0 个的六元组（坏的是六个 NaN）
                    // 20261029 ZJH 六个数、角度、原点投影全有限才算可用（原点投影 w≈0 时 ptOrigin 是 NaN）
                    bPose0Ok = lstPose0.size() == 6
                               && std::all_of(lstPose0.cbegin(), lstPose0.cend(), [](const QVariant& v) { return std::isfinite(v.toDouble()); })
                               && std::isfinite(dAngleInst) && std::isfinite(ptOrigin.x()) && std::isfinite(ptOrigin.y());
                    if (bPose0Ok) {
                        // 20261029 ZJH 可用：标量与 base 都取它（参考图坐标 → 相对坐标 → 当前图，与 bases[0] 同一个变换）
                        dRow0 = ptOrigin.x(); dCol0 = ptOrigin.y();            // 20261029 ZJH 位置 = 单应把模型原点映到图上
                        dAngle0 = dAngleInst;                                  // 20261029 ZJH 角度 = 这个实例四角逼近的转角
                        for (Hlong k = 0; k < 9; ++k) homList << htHom[9 * i + k].D();   // 20261029 ZJH 单应载荷只给可用的第 0 个
                        base = abi::homFromTuple(lstPose0);                    // 20261029 ZJH 基准 = bases[0]，不再另算一遍
                    }
                    // 20261029 ZJH 不可用：dRow0 / dCol0 / dAngle0 留 NaN、homList 留空，下面不发 base
                }
            }
        }
        // 20260928 ZJH ⑤b P5b：按穴归位（标量、base、载荷改取第一个有料的穴）
        if (!vecCavRef.isEmpty()) return runCavities(ctx, table, vecCavRef, rows, cols, angles, scores, bases, htHom, bLocal, ov);
        const double dScore0 = htScore[0].D();
        // 20261029 ZJH 全仓审核 A5 第 8 条：第 0 个位姿可用才发 base 与它的标量；不可用 = 第 0 个按「未找到」处理——
        // 不发 base（ResultTable::frameMat 对缺键给单位阵，下游 ROI 停在参考位置），row/col/angle 留开头清好的 NaN、score 留 0、found 假
        if (bPose0Ok) {
            table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);   // 20261029 ZJH 基准 = 第 0 个的位姿
            table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow0});         // 20261029 ZJH 第 0 个的行
            table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol0});         // 20261029 ZJH 第 0 个的列
            table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngle0});     // 20261029 ZJH 第 0 个的角度（局部档 NaN）
            table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore0});     // 20261029 ZJH 第 0 个的分数
            table.setScalar(ctx.strNode, QStringLiteral("found"), {true});        // 20261029 ZJH 第 0 个可用 = 找到
        } else {
            // 20261029 ZJH 说清这一帧为什么没有基准（状态仍 Ok：查找本身成功了，是第 0 个的位姿逼近不出来）
            ctx.strError = QCoreApplication::translate("DeformableMatchTool", "第 1 个实例的位姿逼近失败（单应在模型区域四角上退化）：基准未发布，下游 ROI 停在参考位置");
        }
        table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nCount)});   // 20261029 ZJH 个数照实写 HALCON 找到的
        table.setScalar(ctx.strNode, QStringLiteral("rows"), rows); table.setScalar(ctx.strNode, QStringLiteral("cols"), cols);
        table.setScalar(ctx.strNode, QStringLiteral("scores"), scores); table.setScalar(ctx.strNode, QStringLiteral("hom"), homList);
        table.setScalar(ctx.strNode, QStringLiteral("bases"), bases);   // 20260928 ZJH ⑤a P5
        table.setScalar(ctx.strNode, QStringLiteral("angles"), angles);   // 20260928 ZJH ⑤b
        // 20260928 ZJH ⑤a P3：找多个时「分数」项看**全部**实例、取最低分（原先只判第 1 个）；只找一个时逐字不变
        const bool bMultiCfg = m_params.numMatches() != 1;
        double dMinScore = dScore0;
        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());
        const bool bScoreOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);
        const bool bCountOk = m_params.countMin() <= 0 || nCount >= m_params.countMin();
        // 20261029 ZJH 全仓审核 A5 第 8 条：第 0 个位姿不可用时没发 base，节点判不通过（否则下游停在参考位置量出来的数会被当真）
        const bool bOk = bScoreOk && bCountOk && bPose0Ok;
        for (abi::OverlayItem& it : ov) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        // 20260928 ZJH ⑤a P3：形变轮廓与实例不是一一对应（局部档按轮廓段画），整体仍按节点结论着色；找到不止一个时在每个实例原点标序号，
        // 序号按**自己的分数**着色——不合格的那一个在图上找得到
        // 20260928 ZJH ⑤b P3a：序号写「#k」（R1）；开了逐个检测只找到一个也标
        if (nCount > 1 || (nCount == 1 && m_params.perInstance())) {
            for (Hlong i = 0; i < nCount && i < rows.size(); ++i) {
                const double dTagRow = rows.at(i).toDouble(), dTagCol = cols.at(i).toDouble();
                if (std::isnan(dTagRow) || std::isnan(dTagCol)) continue;   // 透视档原点投影 w≈0 时是 NaN：不画
                abi::OverlayItem tag;
                tag.kind = abi::OverlayKind::Text;
                tag.color = abi::CheckItem::inRange(htScore[i].D(), m_params.scoreMin(), 1e9) ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                tag.pts = {QPointF(dTagCol, dTagRow)};
                tag.strText = QStringLiteral("#%1").arg(i + 1);
                ov.push_back(tag);
            }
        }
        abi::CheckItem itScore; itScore.strName = QStringLiteral("分数");
        itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, bMultiCfg ? QStringLiteral("scores") : QStringLiteral("score"));
        itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin(); itScore.dMax = 1e9; itScore.bOk = bScoreOk;
        abi::CheckItem itCount; itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        itCount.dValue = static_cast<double>(nCount); itCount.dMin = m_params.countMin(); itCount.dMax = 1e9; itCount.bOk = bCountOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore, itCount}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

abi::ToolStatus DeformableMatchTool::runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                                 const QVariantList& rows, const QVariantList& cols, const QVariantList& angles, const QVariantList& scores,
                                                 const QVariantList& bases, const HalconCpp::HTuple& htHom, bool bLocal, QVector<abi::OverlayItem> ov) const {
    // ① 穴位跟输入基准走（R9「有上游基准就跟」；没有上游基准时是单位阵，穴位就在示教的位置）
    QVector<QPointF> vecCav;   // 穴位在当前图的位置（x = 列、y = 行）
    for (const QPointF& p : vecCavRef) {
        const abi::BasePoint pt = abi::transformBasePoint(ctx.hoBase, p.y(), p.x());
        vecCav << QPointF(pt.dCol, pt.dRow);
    }
    bool bClamped = false;   // 用户给的容差大于半间距、被钳住了
    const double dTol = cavity::toleranceOf(vecCavRef, m_params.cavityTol(), 2.0 * std::min(m_dRefLen1, m_dRefLen2), &bClamped);
    // ② 找到的个（位置 NaN 的——透视档原点投影 w≈0——归不上任何穴，算穴位外）
    QVector<cavity::Hit> vecHits;
    for (int i = 0; i < rows.size(); ++i) vecHits.push_back(cavity::Hit{rows.at(i).toDouble(), cols.at(i).toDouble(), scores.value(i).toDouble()});
    // ③ 归位、按穴对齐写表
    const cavity::Assign a = cavity::assign(vecCav, vecHits, dTol);
    cavity::writeAligned(table, ctx.strNode, a,
                         {{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}, {QStringLiteral("scores"), scores},
                          {QStringLiteral("angles"), angles}, {QStringLiteral("bases"), bases}},
                         static_cast<int>(rows.size()));
    // ④ 标量、base、单应载荷取第一个有料的穴 k0（R9）；一个都没归上 = 照「没找到」
    const int nK0 = cavity::firstFilled(a);
    if (nK0 >= 0) {
        const int h = a.vecHitOfCavity[nK0];
        table.setScalar(ctx.strNode, QStringLiteral("row"), {rows.at(h)});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {cols.at(h)});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {angles.value(h, std::numeric_limits<double>::quiet_NaN())});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {scores.at(h)});
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});
        // base = 这一个的位姿（局部档纯平移、透视档四角仿射逼近——与 bases[h] 同一份）；逼近失败的六个 NaN 不发（下游按没有基准处理）
        const QVariantList lstPose = bases.value(h).toList();
        const bool bPoseOk = lstPose.size() == 6 && std::all_of(lstPose.cbegin(), lstPose.cend(), [](const QVariant& v) { return std::isfinite(v.toDouble()); });
        if (bPoseOk) table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), abi::homFromTuple(lstPose));
        if (!bLocal && htHom.Length() >= 9 * (h + 1)) {   // 透视 / 描述符：单应载荷是这一个的 9 个数
            QVariantList lstHom;
            for (Hlong k = 0; k < 9; ++k) lstHom << htHom[9 * h + k].D();
            table.setScalar(ctx.strNode, QStringLiteral("hom"), lstHom);
        }
    }
    // ⑤ 检查项（R9）：分数按归上穴的算最低分、有料穴数、穴位外；穴位模式不出「个数」
    double dMinScore = std::numeric_limits<double>::quiet_NaN();
    QVector<bool> vecCavOk;   // 各穴结论（有料且分数够）
    for (int h : a.vecHitOfCavity) {
        const bool bFilled = h >= 0;
        const double dScore = bFilled ? scores.at(h).toDouble() : std::numeric_limits<double>::quiet_NaN();
        if (bFilled) dMinScore = std::isnan(dMinScore) ? dScore : std::min(dMinScore, dScore);
        vecCavOk << (bFilled && abi::CheckItem::inRange(dScore, m_params.scoreMin(), 1e9));
    }
    abi::CheckItem itScore;
    itScore.strName = QStringLiteral("分数");
    itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("scores"));
    itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin(); itScore.dMax = 1e9;
    itScore.bOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);
    itScore.strNote = cavity::scoreNote(dMinScore, rows.isEmpty(), m_params.minScore());   // 20260929 ZJH 一个根因一行红：缺值时说清为什么
    const abi::CheckItem itFilled = cavity::filledItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("filled")));
    const abi::CheckItem itOutside = cavity::outsideItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("outside")));
    const bool bOk = itScore.bOk && itFilled.bOk && itOutside.bOk;   // S 的 ok = 分数 ∧ 有料穴数 ∧ 穴位外
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore, itFilled, itOutside}));
    // ⑥ 叠加：轮廓 / 四角框与实例不是一一对应（局部档按轮廓段画），整体仍按节点结论着色（搜索框保持 Info）；再加穴位圈与号码、「空」「外」
    for (abi::OverlayItem& it : ov) {
        if (it.color != abi::OverlayColor::Info) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
    }
    QVariantList lstOverlay = abi::overlaysToList(ov);
    lstOverlay += cavity::overlays(vecCav, a, vecHits, dTol, vecCavOk);
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), lstOverlay);
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    // ⑦ 提示（Ok 状态下的一句话）：一个都没找到；容差被钳住
    QStringList lstHint;
    if (rows.isEmpty()) lstHint << cavity::notFoundText(m_params.minScore());   // 20260929 ZJH 与分数缺值说明同一处取
    if (bClamped) lstHint << QCoreApplication::translate("DeformableMatchTool", "穴位容差 %1 大于相邻穴间距的一半，按 %2 算").arg(m_params.cavityTol()).arg(dTol, 0, 'f', 1);
    ctx.strError = lstHint.join(QCoreApplication::translate("DeformableMatchTool", "；"));
    return abi::ToolStatus::Ok;   // 缺料 / 穴位外是业务结果，不是运行失败
}

}   // namespace quartz::tools
