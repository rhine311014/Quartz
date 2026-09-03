#include "ShapeMatchTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include <QDir>
#include <QFile>
#include <QMetaType>
#include <cmath>
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀，界面画得动
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;
    const Hlong nObj = cont.CountObj();
    for (Hlong i = 1; i <= nObj; ++i) {
        HalconCpp::HTuple rows, cols;
        cont.SelectObj(i).GetContourXld(&rows, &cols);
        const Hlong n = rows.Length();
        if (n < 2) continue;
        const Hlong nStep = n > 500 ? n / 500 : 1;
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));
        vec.push_back(item);
    }
    return vec;
}
}
QVector<abi::FieldDesc> ShapeMatchTool::outputFields() const {
    return {field("base", "基准坐标系", QMetaType::UnknownType), field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "°"), field("score", "分数", QMetaType::Double), field("found", "找到", QMetaType::Bool),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
QString ShapeMatchTool::modelPath() const {
    if (!m_params.modelFile().isEmpty()) return abi::resolveRecipePath(m_params.modelFile());
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) return QString();
    const int nDot = strRef.lastIndexOf(QLatin1Char('.'));
    return (nDot > 0 ? strRef.left(nDot) : strRef) + QStringLiteral(".shm");
}
bool ShapeMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("refImage 为空，无法训练"); return false; }
    try {
        HalconCpp::HImage ref;
        ref.ReadImage(strRef.toStdString().c_str());
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();
        // 20260903 ZJH 偏差：ShapeMatchParams.h 里 Rect1 是命名空间级结构体（quartz::tools::Rect1），不是嵌套在
        // ShapeMatchParams 里的成员类型，写成 ShapeMatchParams::Rect1 编译不过（C2039）；同一命名空间下直接用 Rect1
        const Rect1 r = m_params.modelRoi();
        HalconCpp::HRegion region;
        region.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);
        HalconCpp::HImage tmpl = ref.ReduceDomain(region);
        const HalconCpp::HTuple htLevels = m_params.numLevels() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.numLevels())) : HalconCpp::HTuple("auto");
        const HalconCpp::HTuple htContrast = m_params.contrast() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.contrast())) : HalconCpp::HTuple("auto");
        // 20260903 ZJH 角度范围与查找一致；AngleStep/Optimization/MinContrast 全 auto——现场调的是分数与角度，不是这些
        m_model.CreateShapeModel(tmpl, htLevels, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0, "auto", "auto", "use_polarity", htContrast, "auto");
        m_contours = m_model.GetShapeModelContours(1);
        const QString strModel = modelPath();
        if (!strModel.isEmpty()) {
            const int nSlash = strModel.lastIndexOf(QLatin1Char('/'));
            if (nSlash > 0) QDir().mkpath(strModel.left(nSlash));
            m_model.WriteShapeModel(strModel.toStdString().c_str());
        }
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("训练失败（%1）：%2").arg(strRef, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::loadModel(QString* pErr) {
    const QString strModel = modelPath();
    if (strModel.isEmpty() || !QFile::exists(strModel)) return false;
    try {
        m_model.ReadShapeModel(strModel.toStdString().c_str());
        m_contours = m_model.GetShapeModelContours(1);
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("读模型失败（%1）：%2").arg(strModel, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    ShapeMatchParams next;
    if (!next.fromSet(params, pErr)) return false;
    // 20260903 ZJH 重建条件：训练计数变了（界面点了「训练」）或首次拿到参数。建模是 applyParams 唯一允许的重活（设计 §3.2），
    // 一次点击一次；其它键（分数、角度范围）变化不重建。首次：有 .shm 就读，没有但有参考图就训练，都没有就等 run 报「未训练」
    const bool bTrainRequested = m_bParamsEverSet && next.trainRequest() != m_params.trainRequest();
    const bool bModelInputsChanged = m_bParamsEverSet && next.modelInputsDiffer(m_params);
    m_params = next;
    m_bParamsEverSet = true;
    QString strErr;
    if (bTrainRequested) {
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
        return true;
    }
    if (!m_bHasModel || bModelInputsChanged) {
        m_bHasModel = false;
        if (loadModel(&strErr)) return true;
        if (!m_params.refImage().isEmpty()) { if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; } }
    }
    return true;
}
abi::ToolStatus ShapeMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});
    if (!m_bHasModel) { ctx.strError = QStringLiteral("未训练：没有模型文件也没有参考图"); return abi::ToolStatus::ConfigError; }
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        HalconCpp::HTuple htRow, htCol, htAngle, htScore;
        m_model.FindShapeModel(img, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0, m_params.minScore(), 1, m_params.maxOverlap(),
                               m_params.subpixel().toStdString().c_str(), 0, m_params.greediness(), &htRow, &htCol, &htAngle, &htScore);
        if (htScore.Length() == 0) {
            table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});
            ctx.strError = QStringLiteral("未找到（minScore=%1）").arg(m_params.minScore());
            return abi::ToolStatus::Ok;   // 20260903 ZJH 找不到是业务结果：ok=false、found=false，下游看见缺值自己判
        }
        const double dRow = htRow[0].D(), dCol = htCol[0].D(), dAngle = htAngle[0].D(), dScore = htScore[0].D();
        // 20260903 ZJH base：参考图坐标 → 当前图坐标。模型原点 = ROI 几何中心（HALCON 把原点放在模型区域重心）
        // 20260903 ZJH HALCON 偏差（HHomMat2D.h 确认）：VectorAngleToRigid 是 void 成员函数，原地改写调用它的对象，不返回值；
        // 不能写 base = base.VectorAngleToRigid(...)（把 void 赋给 HHomMat2D 编译不过），直接调用即可，base 已被改写
        const Rect1 r = m_params.modelRoi();   // 20260903 ZJH 同上：Rect1 是 quartz::tools 命名空间级类型，不带 ShapeMatchParams:: 前缀
        HalconCpp::HHomMat2D base;
        base.VectorAngleToRigid(r.centerRow(), r.centerCol(), 0.0, dRow, dCol, dAngle);
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngle * 180.0 / kPi});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore});
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});
        const bool bOk = abi::CheckItem::inRange(dScore, m_params.scoreMin(), 1e9);
        abi::CheckItem item;
        item.strName = QStringLiteral("分数"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));
        item.dValue = dScore; item.dMin = m_params.scoreMin(); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        // 20260903 ZJH 叠加：模型轮廓（模型坐标系）经找到的位姿变到当前图；同上，VectorAngleToRigid 就地改写 pose
        HalconCpp::HHomMat2D pose;
        pose.VectorAngleToRigid(0.0, 0.0, 0.0, dRow, dCol, dAngle);
        const HalconCpp::HXLDCont placed = m_contours.AffineTransContourXld(pose);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(contoursToOverlay(placed, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng)));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
