#include "RectifyParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& RectifyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        abi::ParamSpec md = spec("mode", "校正方式", T::Field, "方式", P::Enum, QStringLiteral("align"));
        md.lstEnumText = {QStringLiteral("摆正（按基准）"), QStringLiteral("圆环展开"), QStringLiteral("裁剪缩放"), QStringLiteral("按标定校正")};
        md.lstEnumValue = {QStringLiteral("align"), QStringLiteral("polar"), QStringLiteral("crop"), QStringLiteral("calib")};
        md.strTip = QStringLiteral("摆正=用上游基准的逆把零件搬回参考位姿，之后下游 ROI **不必再接基准**（读码/OCR 尤其受益）；"
                                   "圆环展开=把一段圆环拉成矩形，沿圆周量退化成沿直线量；"
                                   "裁剪缩放=从大画幅切出一块，下游耗时按面积比例下降；"
                                   "按标定校正=用工位的标定板标定（内参 + 位姿）去畸变、去倾斜，出正视的校正图与像素尺寸 pixelSize（mm/px）——"
                                   "校正图上量出的像素长度在「18计算」里乘 pixelSize 换成 mm（例：{卡尺1.distance} * {几何校正.pixelSize}），"
                                   "世界坐标 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize；别接「像素转物理」（它按工位标定再换一遍，会二次校正）"
                                   "（MERLIC Rectify Image）");   // 20261021 ZJH Q16c；评审 B-1：mm 换算改指 18计算
        v.push_back(md);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "方式", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20260913 ZJH 缺省双线性，与卡尺/找圆/拟合直线 A2-T3 定下的口径一致：几何变换的取样点几乎
        // 都落在像素之间，最近邻会把亚像素信息抹平（A2 实测旋转 ROI 下最近邻偏差是双线性的约 23 倍）
        ip.strTip = QStringLiteral("重采样的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性，与卡尺等测量算子同一口径");
        ip.strDependKey = QStringLiteral("mode");   // 20261021 ZJH Q16c 评审 A-11 / B-6：按标定校正的映射由标定侧按双线性算好并缓存，这一档不看插值
        ip.lstShowWhen = {QStringLiteral("align"), QStringLiteral("polar"), QStringLiteral("crop")};
        v.push_back(ip);

        // ---- 圆环展开 ----
        auto polarKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("mode"); s.lstShowWhen = {QStringLiteral("polar")}; return s; };
        abi::ParamSpec cr = spec("centerRow", "圆心行", T::Field, "圆环展开", P::Double, 256.0);
        cr.varMin = -1e6; cr.varMax = 1e6; cr.nDecimals = 2; cr.strSuffix = QStringLiteral("px");
        cr.strTip = QStringLiteral("相对基准坐标系：接了位置修正或形状匹配之后，圆心会跟着零件走");
        v.push_back(polarKey(cr));
        abi::ParamSpec cc = spec("centerCol", "圆心列", T::Field, "圆环展开", P::Double, 256.0);
        cc.varMin = -1e6; cc.varMax = 1e6; cc.nDecimals = 2; cc.strSuffix = QStringLiteral("px");
        v.push_back(polarKey(cc));
        abi::ParamSpec r0 = spec("radiusStart", "内半径", T::Field, "圆环展开", P::Double, 40.0);
        r0.varMin = 0.0; r0.varMax = 1e5; r0.nDecimals = 2; r0.strSuffix = QStringLiteral("px");
        r0.strTip = QStringLiteral("展开带的内边界。输出图的**第一行**对应它");
        v.push_back(polarKey(r0));
        abi::ParamSpec r1 = spec("radiusEnd", "外半径", T::Field, "圆环展开", P::Double, 100.0);
        r1.varMin = 0.0; r1.varMax = 1e5; r1.nDecimals = 2; r1.strSuffix = QStringLiteral("px");
        r1.strTip = QStringLiteral("展开带的外边界。输出图的**最后一行**对应它；要留出余量把目标整个罩住");
        v.push_back(polarKey(r1));
        abi::ParamSpec a0 = spec("angleStart", "起始角", T::Field, "圆环展开", P::Double, 0.0);
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");
        v.push_back(polarKey(a0));
        abi::ParamSpec a1 = spec("angleEnd", "终止角", T::Field, "圆环展开", P::Double, 360.0);
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");
        a1.strTip = QStringLiteral("整圈填 360。起止角相等会得到一张零宽的图，参数层会拒绝");
        v.push_back(polarKey(a1));
        abi::ParamSpec ow = spec("outWidth", "输出图宽", T::Field, "圆环展开", P::Int, 720);
        ow.varMin = 8; ow.varMax = 20000; ow.strSuffix = QStringLiteral("px");
        ow.strTip = QStringLiteral("横轴是角度。整圈 360° 配 720 就是每 0.5° 一列——要量圆周方向的尺寸时，这个比例决定了角分辨率");
        v.push_back(polarKey(ow));
        abi::ParamSpec oh = spec("outHeight", "输出图高", T::Field, "圆环展开", P::Int, 120);
        oh.varMin = 8; oh.varMax = 20000; oh.strSuffix = QStringLiteral("px");
        oh.strTip = QStringLiteral("纵轴是半径。高 / (外半径−内半径) 就是径向放大倍数——量壁厚时读数要按它换算回像素");
        v.push_back(polarKey(oh));

        // ---- 裁剪缩放 ----
        auto cropKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("mode"); s.lstShowWhen = {QStringLiteral("crop")}; return s; };
        abi::ParamSpec roi = spec("cropRoi", "裁剪区域", T::Field, "裁剪缩放", P::Roi,
                                  QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 200.0}, {"c2", 200.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        roi.strTip = QStringLiteral("相对基准坐标系的轴对齐矩形。注意裁剪出来的图**自带新原点**：下游坐标是裁剪图里的坐标，不是原图的");
        v.push_back(cropKey(roi));
        abi::ParamSpec cw = spec("cropOutWidth", "输出图宽", T::Expert, "裁剪缩放", P::Int, 0);
        cw.varMin = 0; cw.varMax = 20000; cw.strSuffix = QStringLiteral("px");
        cw.strTip = QStringLiteral("0 = 不缩放，保持裁出来的原尺寸。填了就缩放到这个尺寸（宽高要一起填）");
        v.push_back(cropKey(cw));
        abi::ParamSpec ch = spec("cropOutHeight", "输出图高", T::Expert, "裁剪缩放", P::Int, 0);
        ch.varMin = 0; ch.varMax = 20000; ch.strSuffix = QStringLiteral("px");
        v.push_back(cropKey(ch));

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;
    }();
    return s_vecSpecs;
}

bool RectifyParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Rectify")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const QString strMode = c.value(QStringLiteral("mode")).toString();
    if (strMode == QStringLiteral("polar")) {
        const double dR0 = c.value(QStringLiteral("radiusStart")).toDouble();
        const double dR1 = c.value(QStringLiteral("radiusEnd")).toDouble();
        // 内外半径相等 ⇒ 展开带没有厚度，HALCON 会出一张全黑图而不报错——那是最难查的一种「没报错但结果不对」
        if (std::abs(dR1 - dR0) < 1e-6) {
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "内外半径相等（都是 %1）：展开带没有厚度，得到的会是一张空图").arg(dR0, 0, 'f', 2);
            return false;
        }
        const double dA0 = c.value(QStringLiteral("angleStart")).toDouble();
        const double dA1 = c.value(QStringLiteral("angleEnd")).toDouble();
        if (std::abs(dA1 - dA0) < 1e-6) {
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "起始角与终止角相等（都是 %1°）：展开不出任何角度范围；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;
        }
    }
    if (strMode == QStringLiteral("crop")) {
        const QVariantMap r = c.value(QStringLiteral("cropRoi")).toMap();
        const double dR1 = r.value(QStringLiteral("r1")).toDouble(), dC1 = r.value(QStringLiteral("c1")).toDouble();
        const double dR2 = r.value(QStringLiteral("r2")).toDouble(), dC2 = r.value(QStringLiteral("c2")).toDouble();
        if (std::abs(dR2 - dR1) < 1.0 || std::abs(dC2 - dC1) < 1.0) {
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "裁剪区域太小（%1×%2 px）：至少要 1×1")
                                  .arg(std::abs(dC2 - dC1), 0, 'f', 1).arg(std::abs(dR2 - dR1), 0, 'f', 1);
            return false;
        }
        // 20260913 ZJH 缩放宽高必须一起给或一起不给：只填一个是「用户以为设了其实没生效」的典型，
        // 与其按 0 悄悄跳过，不如当场说清楚
        const int nW = c.value(QStringLiteral("cropOutWidth")).toInt();
        const int nH = c.value(QStringLiteral("cropOutHeight")).toInt();
        if ((nW > 0) != (nH > 0)) {
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "缩放输出的宽（%1）与高（%2）必须一起填或一起留 0").arg(nW).arg(nH);
            return false;
        }
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strMode = strMode;
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_dCenterRow = c.value(QStringLiteral("centerRow")).toDouble();
    m_dCenterCol = c.value(QStringLiteral("centerCol")).toDouble();
    m_dRadiusStart = c.value(QStringLiteral("radiusStart")).toDouble();
    m_dRadiusEnd = c.value(QStringLiteral("radiusEnd")).toDouble();
    m_dAngleStartDeg = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleEndDeg = c.value(QStringLiteral("angleEnd")).toDouble();
    m_nOutWidth = c.value(QStringLiteral("outWidth")).toInt();
    m_nOutHeight = c.value(QStringLiteral("outHeight")).toInt();
    const QVariantMap r = c.value(QStringLiteral("cropRoi")).toMap();
    m_dCropR1 = r.value(QStringLiteral("r1")).toDouble(); m_dCropC1 = r.value(QStringLiteral("c1")).toDouble();
    m_dCropR2 = r.value(QStringLiteral("r2")).toDouble(); m_dCropC2 = r.value(QStringLiteral("c2")).toDouble();
    m_nCropOutWidth = c.value(QStringLiteral("cropOutWidth")).toInt();
    m_nCropOutHeight = c.value(QStringLiteral("cropOutHeight")).toInt();
    return true;
}

void RectifyParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("mode"), m_strMode);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("centerRow"), m_dCenterRow);
    o.insert(QStringLiteral("centerCol"), m_dCenterCol);
    o.insert(QStringLiteral("radiusStart"), m_dRadiusStart);
    o.insert(QStringLiteral("radiusEnd"), m_dRadiusEnd);
    o.insert(QStringLiteral("angleStart"), m_dAngleStartDeg);
    o.insert(QStringLiteral("angleEnd"), m_dAngleEndDeg);
    o.insert(QStringLiteral("outWidth"), m_nOutWidth);
    o.insert(QStringLiteral("outHeight"), m_nOutHeight);
    o.insert(QStringLiteral("cropRoi"), QJsonObject{{"r1", m_dCropR1}, {"c1", m_dCropC1}, {"r2", m_dCropR2}, {"c2", m_dCropC2}});
    o.insert(QStringLiteral("cropOutWidth"), m_nCropOutWidth);
    o.insert(QStringLiteral("cropOutHeight"), m_nCropOutHeight);
}

void RectifyParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
