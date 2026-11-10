#include "NccMatchTool.h"
#include "BaseTransform.h"
#include "CavityAssign.h"   // 20260928 ZJH ⑤b P5b：固定穴位（三个匹配共用）
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"    // abi::resolveRecipePath
#include "ToolHelpers.h"
#include "AssetLock.h"     // 20260929 ZJH 规范审查 P2-a：assetLockFor（四个训练型算子共用）
#include <QDir>
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率，度与弧度互换用
// 20260928 ZJH HALCON 优化段 2：单帧查找上限。0 = 自动时按 10 s 兜底（与形状匹配 kAutoTimeoutMs 同值）；
// 超时 HALCON 抛 H_ERR_TIMEOUT = 9400（HErrorDef.h，形状匹配 kErrTimeout 同一出处），按「未找到」处理
constexpr Hlong  kAutoTimeoutMs = 10000;
// 20260929 ZJH 规范审查 P2-a：超时错误码改用 ToolHelpers.h 的 kErrOperatorTimeout（同一个 9400，原来三处各定义一份）
// 与差分比对同一套：按资产基名互斥，不同节点/产品的模型互不相干
// 20260929 ZJH 规范审查 P2-a：assetLockFor 挪到 06检测工具/00公共/AssetLock.h，四个训练型算子共用一份。原来这里照抄的那份
// 没有把键规范化（形状匹配那份有：反斜杠 / 大小写 / a/./x 算同一个文件），同一份资产换种写法会拿到两把锁；合并后一并补上

// 20261029 ZJH 全仓审核 P3a：find_ncc_model 报的 (row, col, angle) 是位姿口径（建 base 用，不 +0.5，P2d1 已核），
// 不是参考点（训练域重心）此刻的实际像素位置——带旋转时差 (R − I)·(0.5, 0.5)，180° 约 1.41 px。
// 发布的 row/col/rows/cols、穴位归位与叠加一律用这里换算出的实际像素位置（与形状匹配、粗定位同一个 abi::poseOriginPixel）
QVector<abi::BasePoint> pixelPositionsOf(const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol, const HalconCpp::HTuple& htAngle) {
    QVector<abi::BasePoint> vecPx;                                                       // 20261029 ZJH 输出：逐实例实际像素位置
    vecPx.reserve(static_cast<qsizetype>(htRow.Length()));                               // 20261029 ZJH 预留
    // 20261029 ZJH 逐个实例换算
    for (Hlong i = 0; i < htRow.Length(); ++i) {
        vecPx.push_back(abi::poseOriginPixel(htRow[i].D(), htCol[i].D(), htAngle[i].D()));   // 20261029 ZJH 位姿 → 实际像素位置
    }
    return vecPx;                                                                        // 20261029 ZJH 与 htRow 同序等长
}
}   // namespace

// 20261031 ZJH 资产基名：模型文件路径按配方目录解析后去掉扩展名
QString NccMatchTool::assetStem() const {
    const QString strBase = abi::resolveRecipePath(m_params.modelFile());  // 20261031 ZJH 相对路径按配方目录解
    if (strBase.isEmpty()) return QString();                        // 20261031 ZJH 没填路径：没有基名
    const qsizetype nSlash = std::max(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strBase.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return (nDot > nSlash) ? strBase.left(nDot) : strBase;          // 20261031 ZJH 点在最后一个分隔符之后才是扩展名
}

// 20261031 ZJH 用参考图训练：读图、转灰度、裁模板、建 NCC 模型，成功后存盘
bool NccMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());  // 20261031 ZJH 参考图的绝对路径
    // 20261031 ZJH 没给参考图：无法训练
    if (strRef.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "refImage 为空，无法训练"); return false; }
    try {  // 20261031 ZJH HALCON 异常就地接住，模型状态不变
        HalconCpp::HImage ref;  // 20261031 ZJH 参考图
        ref.ReadImage(strRef.toUtf8().constData());  // 20261031 ZJH 读参考图
        // 20260928 ZJH HALCON 优化段 1：create_ncc_model 只收单通道图（文档 singlechannelimage），彩色参考图此前直接报
        // #3359「Wrong number of image channels」。与形状匹配训练（ShapeMatchTool::train）同一口径：多通道先转灰度
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();
        const abi::ModelBox r = m_params.modelRoi();  // 20261031 ZJH 模型区域（20261109 ZJH R1：能转）
        // 模板 = 参考图上模型区域这一块。NCC 用的是整块灰度（不是边缘），所以裁的是图不是轮廓
        // 20261109 ZJH R1：转了 gen_rectangle2，没转 gen_rectangle1(四角原样)——老配方逐像素是改前那块
        const HalconCpp::HRegion hoRoi = abi::modelBoxRegion(r);
        const HalconCpp::HImage tmpl = ref.ReduceDomain(hoRoi);  // 20261031 ZJH 模板 = 参考图缩到模型区域
        // 20261029 ZJH 全仓审核 A5 第 6 条：模型原点 = 训练域（模型框离散成像素区域、再与图像域求交）的重心——
        // HALCON NCC 模型的缺省原点就在这里，find_ncc_model 报的位置也是它。原先取框的端点中点：整数框两者相同，
        // 界面拖出来的小数框差到零点几像素，base 整体平移。先算进局部量，建模成功后再一起写成员（失败时模型状态不变）
        double dCogRow = 0.0, dCogCol = 0.0;                                   // 20261029 ZJH 训练域重心（行、列）
        tmpl.GetDomain().AreaCenter(&dCogRow, &dCogCol);                       // 20261029 ZJH 与 HALCON 定模型原点同一个区域
        // create_ncc_model：NumLevels/AngleStep 用 'auto'（HTuple 字符串）或数值；角度是弧度
        const HalconCpp::HTuple htLevels = m_params.numLevels() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.numLevels())) : HalconCpp::HTuple("auto");
        // 20261031 ZJH 角度步长：给了就换成弧度，0 用自动
        const HalconCpp::HTuple htStep = m_params.angleStepDeg() > 0.0 ? HalconCpp::HTuple(m_params.angleStepDeg() * kPi / 180.0) : HalconCpp::HTuple("auto");
        HalconCpp::HNCCModel model;  // 20261031 ZJH 新模型先建在局部变量里
        // 20261031 ZJH 建模：层数、起始角与范围（弧度）、步长、极性
        model.CreateNccModel(tmpl, htLevels, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0,
                             htStep, HalconCpp::HString(m_params.metric().toUtf8().constData()));
        // 20261109 ZJH R1：转了的框把模型原点钉在**框中心**（同轮廓匹配：旋转框离散成像素后重心与框中心差零点几像素，现场看见的是框）。
        // set_ncc_model_origin 的原点相对训练域重心给（HALCON 文档），写进 .ncm、读回照旧；find_ncc_model 报的就是框中心的位姿。
        // 没转的框不碰原点（老口径：原点 = 训练域重心，逐位不变）
        if (r.rotated()) model.SetNccModelOrigin(r.dRow - dCogRow, r.dCol - dCogCol);
        m_model = model;             // 20261031 ZJH 建模成功才换上新模型
        // 20261029 ZJH 参考点（发 base 用）= 训练域重心，见上（20261109 ZJH R1：转了的框 = 框中心，与上面下发的原点同一点）
        m_dRefRow = r.rotated() ? r.dRow : dCogRow; m_dRefCol = r.rotated() ? r.dCol : dCogCol;   // 20261029 ZJH 模型原点 = 训练域重心
        // 20261029 ZJH 框的端点中点另存一份：写进 .model.json 的 refRow/refCol（模板窗格按「中点 ± 半宽半高」画模型框，语义不变）
        m_dRoiMidRow = r.rotated() ? r.dRow : (r.dR1 + r.dR2) * 0.5; m_dRoiMidCol = r.rotated() ? r.dCol : (r.dC1 + r.dC2) * 0.5;   // 20261029 ZJH 框中点（20261109 ZJH R1：转框取五键原样）
        // 20261031 ZJH 模型框半宽、半高，画叠加框用（20261109 ZJH R1：转框取五键原样 len1 / len2）
        m_dRefLen1 = r.rotated() ? r.dLen1 : (r.dC2 - r.dC1) * 0.5; m_dRefLen2 = r.rotated() ? r.dLen2 : (r.dR2 - r.dR1) * 0.5;
        m_dRefPhi = r.rotated() ? r.dPhi : 0.0;   // 20261109 ZJH R1：框的转角（叠加框 = 找到的角 + 它）
        m_bHasModel = true;  // 20261031 ZJH 有模型了
        m_strNoModelReason.clear();  // 20261031 ZJH 清掉没有模型的原因
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建模抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "训练失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                // 20261031 ZJH 训练失败，模型状态不变
    }
    return saveAssets(pErr);         // 20261031 ZJH 存盘，存盘失败也报失败（内存里已换上新模型）
}

// 20261031 ZJH 落盘：写 .ncm 与 .model.json，先写临时文件再整体改名
bool NccMatchTool::saveAssets(QString* pErr) const {
    const QString strStem = assetStem();  // 20261031 ZJH 资产基名
    if (strStem.isEmpty()) return true;   // 没给路径 = 只在内存里，不是错误
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);  // 20261031 ZJH 同一基名共用一把锁
    std::lock_guard<std::mutex> guard(*pLock);                        // 20261031 ZJH 整个落盘过程持锁
    // 20261031 ZJH 正式模型文件与元数据
    const QString strNcm = strStem + QStringLiteral(".ncm"), strJson = strStem + QStringLiteral(".model.json");
    // 20261031 ZJH 临时模型文件与元数据
    const QString strTmpNcm = strStem + QStringLiteral(".tmp.ncm"), strTmpJson = strStem + QStringLiteral(".tmp.model.json");
    QDir().mkpath(QFileInfo(strNcm).absolutePath());                  // 20261031 ZJH 目录不存在就建
    auto cleanupTmp = [&] { QFile::remove(strTmpNcm); QFile::remove(strTmpJson); };  // 20261031 ZJH 出错时删掉两个临时文件
    try {  // 20261031 ZJH 写模型的 HALCON 异常就地接住
        m_model.WriteNccModel(strTmpNcm.toUtf8().constData());                       // 20261031 ZJH 先写临时模型
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 写模型失败
        cleanupTmp();  // 20261031 ZJH 删掉写了一半的临时文件
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "写模型文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 落盘失败
    }
    QJsonObject o;     // 20261031 ZJH 元数据
    // 20261029 ZJH refRow/refCol 仍写框的端点中点（模板窗格 TemplateArtifacts 按它 ± refLen 画模型框，老读者语义不变）
    o.insert(QStringLiteral("refRow"), m_dRoiMidRow); o.insert(QStringLiteral("refCol"), m_dRoiMidCol);   // 20261029 ZJH 框中点
    // 20261031 ZJH 模型框半宽、半高
    o.insert(QStringLiteral("refLen1"), m_dRefLen1); o.insert(QStringLiteral("refLen2"), m_dRefLen2);
    // 20261029 ZJH 全仓审核 A5 第 6 条：新键 = 模型原点（训练域重心），装载时有它就用它发 base
    // 20261109 ZJH R1：转框时这里是框中心（.ncm 里的原点已钉在框中心，两边同一点）；键名不改，读侧口径「参考点」不变
    o.insert(QStringLiteral("cogRow"), m_dRefRow); o.insert(QStringLiteral("cogCol"), m_dRefCol);   // 20261029 ZJH 训练域重心
    // 20261109 ZJH R1：转框才写转角（没转不写：老摘要逐字不变）；模板窗格按「refRow/Col ± refLen」再转 refPhi 画框
    if (m_dRefPhi != 0.0) o.insert(QStringLiteral("refPhi"), m_dRefPhi);
    o.insert(QStringLiteral("refImage"), m_params.refImage());  // 20261031 ZJH 参考图路径，随模型一起存
    QFile f(strTmpJson);  // 20261031 ZJH 临时元数据文件
    // 20261031 ZJH 打不开或写失败
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(QJsonDocument(o).toJson()) < 0) {
        cleanupTmp();     // 20261031 ZJH 删掉临时文件
        // 20261031 ZJH 报出临时元数据路径
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "写模型元数据失败：%1").arg(strTmpJson);
        return false;     // 20261031 ZJH 落盘失败
    }
    f.close();            // 20261031 ZJH 关闭临时元数据
    QFile::remove(strNcm); QFile::remove(strJson);  // 20261031 ZJH 先删旧的正式文件，改名才不会撞名
    if (!QFile::rename(strTmpNcm, strNcm) || !QFile::rename(strTmpJson, strJson)) {  // 20261031 ZJH 两份临时文件改成正式名
        cleanupTmp();     // 20261031 ZJH 删掉残留的临时文件
        // 20261031 ZJH 报出正式模型路径
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "提交模型文件失败：%1").arg(strNcm);
        return false;     // 20261031 ZJH 落盘失败
    }
    return true;          // 20261031 ZJH 落盘成功
}

// 20261031 ZJH 装载：读回模型与元数据，参考点新格式用重心、老格式用框中点
bool NccMatchTool::loadAssets(QString* pErr) {
    const QString strStem = assetStem();  // 20261031 ZJH 资产基名
    if (strStem.isEmpty()) return false;  // 20261031 ZJH 没填路径：无从装载
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);  // 20261031 ZJH 同一基名共用一把锁
    std::lock_guard<std::mutex> guard(*pLock);                        // 20261031 ZJH 装载期间持锁
    // 20261031 ZJH 模型文件与元数据文件
    const QString strNcm = strStem + QStringLiteral(".ncm"), strJson = strStem + QStringLiteral(".model.json");
    if (!QFile::exists(strNcm) || !QFile::exists(strJson)) {          // 20261031 ZJH 两个文件缺一个
        // 20261031 ZJH 报出模型路径
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "模型文件不存在：%1").arg(strNcm);
        return false;  // 20261031 ZJH 装载失败
    }
    QFile f(strJson);  // 20261031 ZJH 元数据文件
    // 20261031 ZJH 打不开就报出路径并失败
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "读不了元数据：%1").arg(strJson); return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();  // 20261031 ZJH 解析元数据
    try {              // 20261031 ZJH 读模型的 HALCON 异常就地接住
        HalconCpp::HNCCModel model;  // 20261031 ZJH 新模型先读进局部变量
        model.ReadNccModel(strNcm.toUtf8().constData());                  // 20261031 ZJH 读回 NCC 模型
        m_model = model;             // 20261031 ZJH 读成功才换上
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读模型失败
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "读模型失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                // 20261031 ZJH 装载失败
    }
    m_dRoiMidRow = o.value(QStringLiteral("refRow")).toDouble(); m_dRoiMidCol = o.value(QStringLiteral("refCol")).toDouble();   // 20261029 ZJH 框中点（新老格式都有）
    // 20261031 ZJH 模型框半宽、半高
    m_dRefLen1 = o.value(QStringLiteral("refLen1")).toDouble(); m_dRefLen2 = o.value(QStringLiteral("refLen2")).toDouble();
    m_dRefPhi = o.value(QStringLiteral("refPhi")).toDouble(0.0);   // 20261109 ZJH R1：框的转角（老摘要没有 = 轴向框）
    // 20261029 ZJH 全仓审核 A5 第 6 条：参考点优先取训练域重心 cogRow/cogCol（20261029 起训的模型才有）。
    // **兼容**：老 .model.json 没有这两个键时照旧用框的端点中点——那批模型现场已按中点示教过下游 ROI，
    // 升级后若改用重心，整份配方的 ROI 会静默整体平移零点几像素；重训一次就自动换成重心口径
    const bool bHasCog = o.contains(QStringLiteral("cogRow")) && o.contains(QStringLiteral("cogCol"));   // 20261029 ZJH 新格式？
    if (bHasCog) {  // 20261031 ZJH 有重心：新格式
        // 20261029 ZJH 新格式：参考点 = 训练域重心
        m_dRefRow = o.value(QStringLiteral("cogRow")).toDouble(); m_dRefCol = o.value(QStringLiteral("cogCol")).toDouble();
    } else {        // 20261031 ZJH 没有重心：老格式
        // 20261029 ZJH 老格式：参考点 = 框的端点中点（修前口径，逐字不变）
        m_dRefRow = m_dRoiMidRow; m_dRefCol = m_dRoiMidCol;
    }
    m_bHasModel = true;  // 20261031 ZJH 有模型了
    m_strNoModelReason.clear();  // 20261031 ZJH 清掉没有模型的原因
    return true;                 // 20261031 ZJH 装载成功
}

// 20261031 ZJH 收参数：点了训练就重训，改了建模输入就重训或作废旧模型，没有模型或换了来源就先装载、装不上再训
bool NccMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    NccMatchParams next;  // 20261031 ZJH 先校验到临时对象
    if (!next.fromSet(params, pErr)) return false;  // 20261031 ZJH 被拒：原参数与模型都不动
    // 20260916 ZJH 与差分比对/形状匹配同一套：**第一次 applyParams 不算一次点击**——装载配方时 trainRequest 可能已经是 5，
    // 那不该在开机时触发训练
    const bool bFirst = !m_bParamsEverSet;
    const bool bTrainRequested = !bFirst && next.trainRequest() != m_params.trainRequest();  // 20261031 ZJH 训练计数变了 = 点了训练（第一次不算）
    const bool bInputsChanged = !bFirst && next.modelBuildInputsDiffer(m_params);            // 20261031 ZJH 模型区域或建模参数变了（第一次不算）
    // 20261031 ZJH 第一次，或模型文件、参考图路径变了
    const bool bSourceChanged = bFirst || next.modelFile() != m_params.modelFile() || next.refImage() != m_params.refImage();
    m_params = next;  // 20261031 ZJH 换上新参数
    m_bParamsEverSet = true;  // 20261031 ZJH 此后的计数器变化才算点击
    QString strErr;           // 20261031 ZJH 训练或装载失败的原因
    if (bTrainRequested) {    // 20261031 ZJH 点了训练
        // 点了训练：必须有参考图。训失败是配置错，回给调用方；模型状态不变
        if (m_params.refImage().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("NccMatchTool", "trainRequest 递增了但 refImage 为空，无法训练"); return false; }
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 训练失败：原因回给调用方
        return true;  // 20261031 ZJH 训练成功
    }
    if (bInputsChanged) {  // 20261031 ZJH 建模输入变了
        // 20260916 ZJH 与形状匹配终审 C1 同一条裁定：建模输入改了，旧模型一律作废——有参考图当场重训，没有就报 ConfigError，
        // 「旧模型 + 新原点」的静默平移一条也不许留
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 有参考图就当场重训，失败回报原因
            return true;  // 20261031 ZJH 重训成功
        }
        m_bHasModel = false;  // 20261031 ZJH 没参考图：旧模型作废
        // 20261031 ZJH 记下原因，run 据此报 ConfigError
        m_strNoModelReason = QCoreApplication::translate("NccMatchTool", "未训练：模型区域/建模参数已改而没有参考图可重训——请填 refImage 或递增 trainRequest 重训");
        return true;          // 20261031 ZJH 参数照收，不算失败
    }
    if (!m_bHasModel || bSourceChanged) {  // 20261031 ZJH 还没有模型，或模型来源变了
        // 没有点击：盘上有模型就直接装（开机装配方、trainRequest 已经是 5 也不该重训）；装不上再看有没有参考图可训；
        // 两样都没有不算 applyParams 失败（可能文件还没训出来），run() 报 ConfigError
        if (!m_params.modelFile().isEmpty() && loadAssets(&strErr)) return true;
        // 源（参考图/模型文件路径）改了但既装不了也没得训：内存里的模型仍对应当前建模输入，留着——
        // 只是把参考图清空不该让一个训好的模型消失
        if (m_bHasModel) return true;
        if (!m_params.refImage().isEmpty()) {  // 20261031 ZJH 有参考图就训
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 训练失败：原因回给调用方
            return true;                       // 20261031 ZJH 训练成功
        }
        m_strNoModelReason = m_params.modelFile().isEmpty() ? QString() : strErr;  // 20261031 ZJH 填了模型文件就留下装载失败的原因，否则留空让 run 用通用文案
    }
    return true;  // 20261031 ZJH 接受
}

// 20261031 ZJH 输出字段声明：位置、角度、分数与逐实例列表、穴位三项、基准，加上通过、检查项、叠加
QVector<abi::FieldDesc> NccMatchTool::outputFields() const {
    // 20261031 ZJH 找到与个数，其后是第 1 个的行列、角度、分数，再是全部实例的列表
    return {field("found", "找到", QMetaType::Bool), field("count", "个数", QMetaType::Int),
            field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "°"), field("score", "分数", QMetaType::Double),
            listField("rows", "全部行", QMetaType::Double, "px", "instance"), listField("cols", "全部列", QMetaType::Double, "px", "instance"),
            listField("angles", "全部角度", QMetaType::Double, "°", "instance"), listField("scores", "全部分数", QMetaType::Double, "", "instance"),
            listField("bases", "全部位姿", QMetaType::QVariantList, "", "instance"),
            // 20260928 ZJH ⑤b P5b 固定穴位（R9）：各穴有没有料（instance 轴，按穴对齐）、有料穴数、穴位外——示教了穴位才写
            listField("cavityFilled", "各穴有料", QMetaType::Bool, "", "instance"),
            field("filled", "有料穴数", QMetaType::Int), field("outside", "穴位外", QMetaType::Int),
            field(abi::kFieldBase, "基准", QMetaType::UnknownType),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧执行：在搜索域里找 NCC 模型，发布位置、角度、分数与 base，判分数与个数
abi::ToolStatus NccMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「量不出来」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先写不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项先清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加先清空
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});       // 20261031 ZJH 先写没找到
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 个数先写 0
    table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});         // 20261031 ZJH 分数先写 0
    // 20261031 ZJH 位置与角度先写 NaN
    for (const char* szKey : {"row", "col", "angle"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20260928 ZJH ⑤b P5b：穴位三项一并清（变长模式不写；单跑沿用上一轮的表时不留上一轮穴位模式的值）
    for (const char* szKey : {"rows", "cols", "angles", "scores", "bases", "cavityFilled", "filled", "outside"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!m_bHasModel) {  // 20261031 ZJH 没有可用的模型
        // 20261031 ZJH 报出没有模型的原因
        ctx.strError = m_strNoModelReason.isEmpty() ? QCoreApplication::translate("NccMatchTool", "未训练：没有模型文件也没有参考图") : m_strNoModelReason;
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
    }
    // 20261031 ZJH 上游图不在表里：接线错误，按 BadInput 报
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("NccMatchTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    // 20260928 ZJH HALCON 优化段 2：搜索框叠加（Info 色）。声明在 try 外：超时走 catch 时也要画出来——
    // 「框画偏了 / 框太大导致超时」是最常见的现场情形，看不见框就只能猜（形状匹配 A3-T1 同一条约定）
    QVector<abi::OverlayItem> ovSearch;
    // 「未找到」的统一出口：找不到 / 搜索区为空 / 超时三种情形同一口径——Ok 状态（业务结果）、countMin<=0 时仍判通过、画出搜索框
    auto finishNotFound = [&](const QString& strWhy) {
        ctx.strError = strWhy;        // 20261031 ZJH 报出未找到的原因
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {m_params.countMin() <= 0});  // 20261031 ZJH 个数下限为 0 时找不到也算通过
        // 20261031 ZJH 有搜索框就画出来
        if (!ovSearch.isEmpty()) table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ovSearch));
        return abi::ToolStatus::Ok;   // 找不到是业务结果
    };
    try {  // 20261031 ZJH HALCON 异常统一在末尾接住（超时另判）
        HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游图
        // 20260928 ZJH HALCON 优化段 1：find_ncc_model 同样只收单通道图——彩色相机 / 图像源没开「转灰度」时此前每帧 Failed（#3359）。
        // 单通道原样引用，不拷贝像素；多通道转灰度与训练侧同一公式，模板与输入的灰度口径一致
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        // 20260928 ZJH HALCON 优化段 2：单帧查找上限**每帧下发**，不是只在建模 / 装载后下发一次——模型会被重训、重装、换文件，
        // 每条路径都记得补一次反而容易漏；set_ncc_model_param 只改模型句柄里的一个整数，开销是微秒级
        m_model.SetNccModelParam(HalconCpp::HTuple("timeout"),
                                 HalconCpp::HTuple(m_params.timeoutMs() > 0 ? static_cast<Hlong>(m_params.timeoutMs()) : kAutoTimeoutMs));
        // 20260928 ZJH HALCON 优化段 2：搜索区域（「超大图像形状匹配提速」一文第 2 把钥匙：ROI 裁剪；20 MP 上 3.2×，会话基准 B1）。
        // 两点契约与形状匹配 A3-T1 相同：① 判据是**模板中心**落在 domain 内，模板可以探出框外（find_ncc_model 文档原意），
        // 所以提示里要求留余量、算子不替用户外扩；② 区域过上游基准系（placeRect1Roi：rect1 折 rect2、像素口径、尺度跟随），
        // NCC 通常是基准的生产者、此时 hoBase 是单位阵，但接在别的定位后做二级精定位时就该跟随
        HalconCpp::HImage imgSearch = img;
        if (m_params.searchMode() == QStringLiteral("roi")) {                        // 20261031 ZJH 只在指定区域里找
            const PlacedRect pr = placeRect1Roi(m_params.searchRoi(), ctx.hoBase);   // 过基准系后的旋转矩形
            imgSearch = img.ReduceDomain(roiRegion(pr));                              // 新 domain = 原 domain ∩ 框，框出图部分自然裁掉
            ovSearch.push_back(rectOverlay(pr.dRow, pr.dCol, pr.dPhi, pr.dLen1, pr.dLen2));   // rectOverlay 缺省就是 Info 色
            double dDomRow = 0.0, dDomCol = 0.0;  // 20261031 ZJH 重心出参，用不上
            // 框整个落在图外（或宽高为 0）时 domain 为空：按「未找到」点名原因，不把空 domain 交给 HALCON 去报一句看不懂的错
            if (imgSearch.GetDomain().AreaCenter(&dDomRow, &dDomCol) <= 0)
                return finishNotFound(QCoreApplication::translate("NccMatchTool", "搜索区域在图外或为空：请检查「搜索区域」是否画在图上、上游基准是否把它推出了图"));
        }
        HalconCpp::HTuple htRow, htCol, htAngle, htScore;  // 20261031 ZJH 各实例的行、列、角度、分数
        // 20261031 ZJH 层数：给了就用，0 = 按模型建时的层数
        const HalconCpp::HTuple htLevels = m_params.numLevels() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.numLevels())) : HalconCpp::HTuple(static_cast<Hlong>(0));
        // find_ncc_model 的 SubPixel 是 'true'/'false' 字符串；NumLevels=0 = 用模型建时的层数
        m_model.FindNccModel(imgSearch, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0,
                             m_params.minScore(), static_cast<Hlong>(m_params.numMatches()), m_params.maxOverlap(),
                             HalconCpp::HString(m_params.subpixel().toUtf8().constData()), htLevels,
                             &htRow, &htCol, &htAngle, &htScore);
        const Hlong nCount = htScore.Length();  // 20261031 ZJH 找到的个数
        // 20260928 ZJH ⑤b P5b（R9）：示教了穴位 = 固定穴位模式，找到的个按穴归位（一个都没找到也走它：各穴都算空，列表照样按穴对齐）
        const QVector<QPointF> vecCavRef = cavity::parseCavities(m_params.cavities());
        // 20261031 ZJH 示教了穴位：转去固定穴位模式出结果
        if (!vecCavRef.isEmpty()) return runCavities(ctx, table, vecCavRef, htRow, htCol, htAngle, htScore);
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加列表，第 i 个框对应第 i 个实例
        if (nCount <= 0) return finishNotFound(cavity::notFoundText(m_params.minScore()));  // 20261031 ZJH 一个都没找到：走未找到出口
        const QVector<abi::BasePoint> vecPx = pixelPositionsOf(htRow, htCol, htAngle);   // 20261029 ZJH 全仓审核 P3a：各实例参考点的实际像素位置
        QVariantList rows, cols, angles, scores;  // 20261031 ZJH 逐实例列表
        for (Hlong i = 0; i < nCount; ++i) {      // 20261031 ZJH 逐实例收集
            // 20261029 ZJH 全仓审核 P3a：rows/cols 发实际像素位置（原来是 HALCON 位姿原值）
            rows << vecPx[static_cast<qsizetype>(i)].dRow; cols << vecPx[static_cast<qsizetype>(i)].dCol;   // 20261029 ZJH 实际像素位置
            angles << htAngle[i].D() * 180.0 / kPi; scores << htScore[i].D();                                 // 20261029 ZJH 角度与分数照旧
            // 叠加：模型框按找到的位姿画。20261029 ZJH 框心放在参考点的实际像素位置（与发布的 row/col 一致）
            const double dR = vecPx[static_cast<qsizetype>(i)].dRow, dC = vecPx[static_cast<qsizetype>(i)].dCol, dA = htAngle[i].D();   // 20261029 ZJH 框心与转角
            abi::OverlayItem it = rectOverlay(dR, dC, dA + m_dRefPhi, m_dRefLen1, m_dRefLen2);  // 20261031 ZJH 模型框按实例位置与转角画（20261109 ZJH R1：框自己的转角叠上去）
            it.color = abi::OverlayColor::Ok;  // 20261031 ZJH 先按合格着色，下面再按判定改
            ov.push_back(it);                  // 20261031 ZJH 加进叠加
        }
        // 20261031 ZJH 第 1 个实例（分数最高）的位姿原值与分数
        const double dRow = htRow[0].D(), dCol = htCol[0].D(), dAngle = htAngle[0].D(), dScore = htScore[0].D();
        // base：参考图坐标 → 当前图坐标的刚体变换。参考点是训练时训练域重心的快照（老模型是框中点，见 loadAssets）
        // 20261029 ZJH 全仓审核 A5 第 6 条核实：这里**不** +0.5。位置修正 / 找顶点喂的是几何量测点（point_2d 口径），要 +0.5 才对上
        // 下游的像素口径；find_ncc_model 报的 (row, col, angle) 本身就按「vector_angle_to_rigid(参考点, 0, 位姿) 再按像素口径变换」定义
        // （HALCON 文档的标准用法；形状匹配直接拿 hom_mat_2d 也不加）。180° 实测：不加偏差 0，加了偏 1.41 px（TestNccMatch「A5-6」①）
        HalconCpp::HHomMat2D base;
        base.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, dRow, dCol, dAngle);  // 20261031 ZJH 参考点按位姿原值转到当前图
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);    // 20261031 ZJH 发布基准坐标系
        // 20261029 ZJH 全仓审核 P3a：row/col 发第 1 个实例参考点的实际像素位置（base 上面仍按位姿原值建）
        table.setScalar(ctx.strNode, QStringLiteral("row"), {vecPx.front().dRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {vecPx.front().dCol});  // 20261031 ZJH 第 1 个实例的实际像素列
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngle * 180.0 / kPi});  // 20261031 ZJH 角度换成度
        table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore});                // 20261031 ZJH 分数
        table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nCount)});  // 20261031 ZJH 找到的个数
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});                      // 20261031 ZJH 找到了
        // 20261031 ZJH 全部行、全部列
        table.setScalar(ctx.strNode, QStringLiteral("rows"), rows); table.setScalar(ctx.strNode, QStringLiteral("cols"), cols);
        // 20261031 ZJH 全部角度、全部分数
        table.setScalar(ctx.strNode, QStringLiteral("angles"), angles); table.setScalar(ctx.strNode, QStringLiteral("scores"), scores);
        // 20260928 ZJH ⑤a P5：逐实例位姿（与 base 同一个刚体公式），bases[0] 与 base 相同
        QVariantList bases;
        for (Hlong i = 0; i < nCount; ++i) {  // 20261031 ZJH 逐实例建位姿
            HalconCpp::HHomMat2D hoInst;      // 20261031 ZJH 这一实例的位姿
            // 20261031 ZJH 与 base 同一个刚体公式
            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D());
            bases << QVariant(abi::homToTuple(hoInst));  // 20261031 ZJH 存成六元组
        }
        table.setScalar(ctx.strNode, QStringLiteral("bases"), bases);  // 20261031 ZJH 写全部位姿
        // 20260928 ZJH ⑤a P3：找多个时「分数」项看**全部**实例、取最低分（原先只判第 1 个 = 分数最高的那个）；只找一个时逐字不变
        const bool bMultiCfg = m_params.numMatches() != 1;
        double dMinScore = dScore;  // 20261031 ZJH 最低分先取第 1 个的
        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());  // 20261031 ZJH 全部实例里取最低分
        const bool bScoreOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);  // 20261031 ZJH 最低分判下限
        const bool bCountOk = m_params.countMin() <= 0 || nCount >= m_params.countMin();     // 20261031 ZJH 个数下限为 0 不判，否则找到的要够数
        const bool bOk = bScoreOk && bCountOk;  // 20261031 ZJH 两项都过才算通过
        // 20260928 ZJH ⑤a P3：ov 里第 i 个框就是第 i 个实例——找多个时每个框按自己的分数着色、标序号；只找一个时同原先（节点结论）
        for (int i = 0; i < ov.size(); ++i) {
            // 20261031 ZJH 找多个时每个按自己的分数判，只找一个时跟节点结论
            const bool bInstOk = bMultiCfg ? abi::CheckItem::inRange(htScore[i].D(), m_params.scoreMin(), 1e9) : bOk;
            ov[i].color = bInstOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 按结论着色
        }
        // 20260928 ZJH ⑤b P3a：序号写「#k」（R1）；开了逐个检测只找到一个也标
        if (nCount > 1 || (nCount == 1 && m_params.perInstance())) {
            for (Hlong i = 0; i < nCount; ++i) {  // 20261031 ZJH 每个实例标一个序号
                abi::OverlayItem tag;             // 20261031 ZJH 序号文字
                tag.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字叠加
                // 20261031 ZJH 按这一实例的分数着色
                tag.color = abi::CheckItem::inRange(htScore[i].D(), m_params.scoreMin(), 1e9) ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                tag.pts = {QPointF(vecPx[static_cast<qsizetype>(i)].dCol, vecPx[static_cast<qsizetype>(i)].dRow)};   // 20261029 ZJH P3a：锚在实际像素位置
                tag.strText = QStringLiteral("#%1").arg(i + 1);  // 20261031 ZJH 序号「#k」，从 1 起
                ov.push_back(tag);  // 20261031 ZJH 加进叠加
            }
        }
        abi::CheckItem itScore; itScore.strName = QStringLiteral("分数");  // 20261031 ZJH 分数检查项
        // 20261031 ZJH 找多个时来源指向全部分数
        itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, bMultiCfg ? QStringLiteral("scores") : QStringLiteral("score"));
        // 20261031 ZJH 读数是最低分，只判下限
        itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin(); itScore.dMax = 1e9; itScore.bOk = bScoreOk;
        // 20261031 ZJH 个数检查项，来源指向个数
        abi::CheckItem itCount; itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        // 20261031 ZJH 读数是找到的个数，只判下限
        itCount.dValue = static_cast<double>(nCount); itCount.dMin = m_params.countMin(); itCount.dMax = 1e9; itCount.bOk = bCountOk;
        // 20261031 ZJH 两条检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore, itCount}));
        // 20260928 ZJH HALCON 优化段 2：搜索框**追加在最后**——上面的着色循环约定「ov 里第 i 个框就是第 i 个实例」，插在前面会让颜色错位
        ov += ovSearch;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 最终判定
        return abi::ToolStatus::Ok;  // 20261031 ZJH 判完了（含 NG）都算正常运行
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 异常
        if (e.ErrorCode() == kErrOperatorTimeout) {  // 20261031 ZJH 查找超时：按未找到处理
            // 20260928 ZJH HALCON 优化段 2：超时是业务「未找到」，不是设备故障（与形状匹配裁定 R4 同一口径）。
            // 光说「超时」没用，按代价从大到小点名该动哪个钮：NCC 的查找代价主要是角度范围 × 位置数，层数少则位置多
            return finishNotFound(QCoreApplication::translate("NccMatchTool", "超时（%1 ms）——按代价排：角度范围过大（现 %2°），其次金字塔层数过少，再次搜索区过大")
                                      .arg(m_params.timeoutMs() > 0 ? m_params.timeoutMs() : static_cast<int>(kAutoTimeoutMs))
                                      .arg(m_params.angleExtentDeg(), 0, 'f', 1));
        }
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 其余异常按 Failed 报
    }
}

// 20261031 ZJH 固定穴位模式：穴位跟基准走、找到的个归穴，按穴对齐写表并判分数、有料穴数、穴位外
abi::ToolStatus NccMatchTool::runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                          const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol, const HalconCpp::HTuple& htAngle,
                                          const HalconCpp::HTuple& htScore) {
    const Hlong nCount = htScore.Length();   // 找到的个数（穴位内外都算）
    // ① 穴位跟输入基准走（R9「有上游基准就跟」；没有上游基准时是单位阵，穴位就在示教的位置）。像素口径与卡尺 ROI 同一个助手
    QVector<QPointF> vecCav;   // 穴位在当前图的位置（x = 列、y = 行）
    for (const QPointF& p : vecCavRef) {     // 20261031 ZJH 逐个穴位过基准
        const abi::BasePoint pt = abi::transformBasePoint(ctx.hoBase, p.y(), p.x());  // 20261031 ZJH 参考系穴位按像素口径转到当前图
        vecCav << QPointF(pt.dCol, pt.dRow);  // 20261031 ZJH 存成列在前的点
    }
    bool bClamped = false;   // 用户给的容差大于半间距、被钳住了
    // 20261031 ZJH 归穴容差：用户值或自动，大于半间距时钳住
    const double dTol = cavity::toleranceOf(vecCavRef, m_params.cavityTol(), 2.0 * std::min(m_dRefLen1, m_dRefLen2), &bClamped);
    // ② 找到的个与逐个的值（按找到的顺序）；位姿与变长模式同一个刚体公式
    QVector<cavity::Hit> vecHits;
    QVariantList rows, cols, angles, scores, bases;  // 20261031 ZJH 逐实例的值，按找到的顺序
    const QVector<abi::BasePoint> vecPx = pixelPositionsOf(htRow, htCol, htAngle);   // 20261029 ZJH 全仓审核 P3a：各实例参考点的实际像素位置
    for (Hlong i = 0; i < nCount; ++i) {             // 20261031 ZJH 逐实例收集
        const abi::BasePoint& ptPx = vecPx[static_cast<qsizetype>(i)];               // 20261029 ZJH 这一实例的实际像素位置
        vecHits.push_back(cavity::Hit{ptPx.dRow, ptPx.dCol, htScore[i].D()});        // 20261029 ZJH 按实际像素位置归穴（穴位示教的是点）
        rows << ptPx.dRow;                                                           // 20261029 ZJH 发实际像素位置
        cols << ptPx.dCol;                                                           // 20261029 ZJH 同上
        angles << htAngle[i].D() * 180.0 / kPi;  // 20261031 ZJH 角度换成度
        scores << htScore[i].D();                // 20261031 ZJH 分数
        HalconCpp::HHomMat2D hoInst;             // 20261031 ZJH 这一实例的位姿
        // 20261031 ZJH 与变长模式同一个刚体公式
        hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D());
        bases << QVariant(abi::homToTuple(hoInst));  // 20261031 ZJH 存成六元组
    }
    // ③ 归位、按穴对齐写表（列表长度 = 穴位数，空穴无效值；另写 cavityFilled / filled / outside / count）
    const cavity::Assign a = cavity::assign(vecCav, vecHits, dTol);
    // 20261031 ZJH 逐实例列表按穴对齐写表，另写有料、穴位外与个数
    cavity::writeAligned(table, ctx.strNode, a,
                         {{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}, {QStringLiteral("angles"), angles},
                          {QStringLiteral("scores"), scores}, {QStringLiteral("bases"), bases}},
                         static_cast<int>(nCount));
    // ④ 标量与 base 取第一个有料的穴 k0（R9）；一个都没归上 = 照「没找到」（found 假、标量留 NaN、不发 base）
    const int nK0 = cavity::firstFilled(a);
    if (nK0 >= 0) {  // 20261031 ZJH 至少一穴有料
        const int h = a.vecHitOfCavity[nK0];  // 20261031 ZJH 第一个有料的穴归上的实例
        HalconCpp::HHomMat2D base;            // 20261031 ZJH 基准坐标系
        // 20261031 ZJH 参考点按这一实例的位姿原值转到当前图
        base.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[h].D(), htCol[h].D(), htAngle[h].D());
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);   // 20261031 ZJH 发布基准坐标系
        table.setScalar(ctx.strNode, QStringLiteral("row"), {vecPx[h].dRow});   // 20261029 ZJH P3a：实际像素位置（base 仍按位姿原值建）
        table.setScalar(ctx.strNode, QStringLiteral("col"), {vecPx[h].dCol});   // 20261029 ZJH 同上
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {htAngle[h].D() * 180.0 / kPi});  // 20261031 ZJH 角度换成度
        table.setScalar(ctx.strNode, QStringLiteral("score"), {htScore[h].D()});                // 20261031 ZJH 分数
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});          // 20261031 ZJH 找到了
    }
    // ⑤ 检查项（R9）：分数按归上穴的算最低分（一个都没归上 = NaN 判不合格）、有料穴数、穴位外；穴位模式不出「个数」
    double dMinScore = std::numeric_limits<double>::quiet_NaN();
    QVector<bool> vecCavOk;   // 各穴结论（有料且分数够）
    for (int h : a.vecHitOfCavity) {  // 20261031 ZJH 逐穴看归上的实例
        const bool bFilled = h >= 0;  // 20261031 ZJH 这一穴有没有料
        // 20261031 ZJH 有料就并进最低分
        if (bFilled) dMinScore = std::isnan(dMinScore) ? htScore[h].D() : std::min(dMinScore, htScore[h].D());
        vecCavOk << (bFilled && abi::CheckItem::inRange(htScore[h].D(), m_params.scoreMin(), 1e9));  // 20261031 ZJH 有料且分数够才算这一穴合格
    }
    abi::CheckItem itScore;  // 20261031 ZJH 分数检查项
    itScore.strName = QStringLiteral("分数");  // 20261031 ZJH 显示名
    itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("scores"));  // 20261031 ZJH 来源指向全部分数
    itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin(); itScore.dMax = 1e9;  // 20261031 ZJH 读数是最低分，只判下限
    itScore.bOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);         // 20261031 ZJH 最低分判下限（NaN 判不过）
    itScore.strNote = cavity::scoreNote(dMinScore, nCount <= 0, m_params.minScore());   // 20260929 ZJH 一个根因一行红：缺值时说清为什么
    // 20261031 ZJH 有料穴数检查项
    const abi::CheckItem itFilled = cavity::filledItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("filled")));
    // 20261031 ZJH 穴位外检查项
    const abi::CheckItem itOutside = cavity::outsideItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("outside")));
    const bool bOk = itScore.bOk && itFilled.bOk && itOutside.bOk;   // S 的 ok = 分数 ∧ 有料穴数 ∧ 穴位外
    // 20261031 ZJH 三条检查项写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore, itFilled, itOutside}));
    // ⑥ 叠加：找到的每一个画模型框（按自己的分数着色），再加穴位圈与号码、空穴「空」、穴位外「外」（Ruling ⑤b-ah）
    QVector<abi::OverlayItem> ov;
    for (Hlong i = 0; i < nCount; ++i) {  // 20261031 ZJH 每个实例画模型框
        // 20261029 ZJH P3a：框心放在实际像素位置（与发布的 row/col 一致）
        abi::OverlayItem it = rectOverlay(vecPx[static_cast<qsizetype>(i)].dRow, vecPx[static_cast<qsizetype>(i)].dCol, htAngle[i].D() + m_dRefPhi, m_dRefLen1, m_dRefLen2);   // 20261029 ZJH 模型框（20261109 ZJH R1：叠上框自己的转角）
        // 20261031 ZJH 按这一实例的分数着色
        it.color = abi::CheckItem::inRange(htScore[i].D(), m_params.scoreMin(), 1e9) ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        ov.push_back(it);  // 20261031 ZJH 加进叠加
    }
    QVariantList lstOverlay = abi::overlaysToList(ov);  // 20261031 ZJH 模型框转成表里的格式
    lstOverlay += cavity::overlays(vecCav, a, vecHits, dTol, vecCavOk);  // 20261031 ZJH 再接上穴位圈、号码与空穴、穴位外标记
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), lstOverlay);  // 20261031 ZJH 叠加写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});            // 20261031 ZJH 最终判定
    // ⑦ 提示（Ok 状态下的一句话）：一个都没找到；容差被钳住
    QStringList lstHint;
    if (nCount <= 0) lstHint << cavity::notFoundText(m_params.minScore());   // 20260929 ZJH 与分数缺值说明同一处取
    // 20261031 ZJH 容差被钳住时说明按多少算
    if (bClamped) lstHint << QCoreApplication::translate("NccMatchTool", "穴位容差 %1 大于相邻穴间距的一半，按 %2 算").arg(m_params.cavityTol()).arg(dTol, 0, 'f', 1);
    ctx.strError = lstHint.join(QCoreApplication::translate("NccMatchTool", "；"));  // 20261031 ZJH 多条提示用全角分号连成一句
    return abi::ToolStatus::Ok;   // 缺料 / 穴位外是业务结果，不是运行失败
}

}   // namespace quartz::tools
