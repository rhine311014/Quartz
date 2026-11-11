#include "RectifyParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 参数规格表：方式、插值，以及圆环展开与裁剪缩放各自的参数。只在第一次调用时建一次
const QVector<abi::ParamSpec>& RectifyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 函数内静态量，首次调用时由下面的 lambda 建好
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收集各参数规格

        // 20261031 ZJH 校正方式（现场档），缺省摆正
        abi::ParamSpec md = spec("mode", "校正方式", T::Field, "方式", P::Enum, QStringLiteral("align"));
        // 20261031 ZJH 四种方式的显示文字
        md.lstEnumText = {QStringLiteral("摆正（按基准）"), QStringLiteral("圆环展开"), QStringLiteral("裁剪缩放"), QStringLiteral("按标定校正")};
        // 20261031 ZJH 取值，与显示文字一一对应
        md.lstEnumValue = {QStringLiteral("align"), QStringLiteral("polar"), QStringLiteral("crop"), QStringLiteral("calib")};
        // 20261031 ZJH 提示：四种方式各做什么，按标定校正后怎么换算 mm
        md.strTip = QStringLiteral("摆正=用上游基准的逆把零件搬回参考位姿，之后下游 ROI **不必再接基准**（读码/OCR 尤其受益）；"
                                   "圆环展开=把一段圆环拉成矩形，沿圆周量退化成沿直线量；"
                                   "裁剪缩放=从大画幅切出一块，下游耗时按面积比例下降；"
                                   "按标定校正=用工位的标定板标定（内参 + 位姿）去畸变、去倾斜，出正视的校正图与像素尺寸 pixelSize（mm/px）——"
                                   "校正图上量出的像素长度在「18计算」里乘 pixelSize 换成 mm（例：{卡尺1.distance} * {几何校正.pixelSize}），"
                                   "世界坐标 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize；也可以直接接「像素转物理」（它发现输入经过本节点会按 pixelSize / 原点换算，不会二次校正）；"
                                   "其余三种方式输出的图坐标不是原图坐标，其后量的像素不要接「像素转物理」"
                                   "（MERLIC Rectify Image）");   // 20261021 ZJH Q16c；评审 B-1：mm 换算改指 18计算
        v.push_back(md);  // 20261031 ZJH 校正方式入表
        // 20261031 ZJH 插值（专家档），缺省双线性
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "方式", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};  // 20261031 ZJH 显示文字：最近邻 / 双线性 / 双三次
        // 20261031 ZJH 取值是 HALCON 的插值名，与显示文字一一对应
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20260913 ZJH 缺省双线性，与卡尺/找圆/拟合直线 A2-T3 定下的口径一致：几何变换的取样点几乎
        // 都落在像素之间，最近邻会把亚像素信息抹平（A2 实测旋转 ROI 下最近邻偏差是双线性的约 23 倍）
        ip.strTip = QStringLiteral("重采样的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性，与卡尺等测量算子同一口径");
        ip.strDependKey = QStringLiteral("mode");   // 20261021 ZJH Q16c 评审 A-11 / B-6：按标定校正的映射由标定侧按双线性算好并缓存，这一档不看插值
        // 20261031 ZJH 摆正、圆环展开、裁剪缩放三档显示，按标定校正时藏起来
        ip.lstShowWhen = {QStringLiteral("align"), QStringLiteral("polar"), QStringLiteral("crop")};
        v.push_back(ip);  // 20261031 ZJH 插值入表

        // ---- 圆环展开 ----
        auto polarKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("mode"); s.lstShowWhen = {QStringLiteral("polar")}; return s; };
        // 20261031 ZJH 圆心行（现场档），缺省 256
        abi::ParamSpec cr = spec("centerRow", "圆心行", T::Field, "圆环展开", P::Double, 256.0);
        cr.varMin = -1e6; cr.varMax = 1e6; cr.nDecimals = 2; cr.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，两位小数
        // 20261031 ZJH 提示：圆心跟随基准
        cr.strTip = QStringLiteral("相对基准坐标系：接在轮廓匹配后面，圆心会跟着零件走");   // 20261103 ZJH 位置修正已删，只说匹配
        v.push_back(polarKey(cr));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 圆心列（现场档），缺省 256
        abi::ParamSpec cc = spec("centerCol", "圆心列", T::Field, "圆环展开", P::Double, 256.0);
        cc.varMin = -1e6; cc.varMax = 1e6; cc.nDecimals = 2; cc.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，两位小数
        v.push_back(polarKey(cc));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 内半径（现场档），缺省 40 px
        abi::ParamSpec r0 = spec("radiusStart", "内半径", T::Field, "圆环展开", P::Double, 40.0);
        r0.varMin = 0.0; r0.varMax = 1e5; r0.nDecimals = 2; r0.strSuffix = QStringLiteral("px");   // 20261031 ZJH 量程 0–1e5 px，两位小数
        r0.strTip = QStringLiteral("展开带的内边界。输出图的**第一行**对应它");  // 20261031 ZJH 提示：对应输出图第一行
        v.push_back(polarKey(r0));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 外半径（现场档），缺省 100 px
        abi::ParamSpec r1 = spec("radiusEnd", "外半径", T::Field, "圆环展开", P::Double, 100.0);
        r1.varMin = 0.0; r1.varMax = 1e5; r1.nDecimals = 2; r1.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 0–1e5 px，两位小数
        // 20261031 ZJH 提示：对应输出图最后一行，要留余量
        r1.strTip = QStringLiteral("展开带的外边界。输出图的**最后一行**对应它；要留出余量把目标整个罩住");
        v.push_back(polarKey(r1));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 起始角（现场档），缺省 0 度
        abi::ParamSpec a0 = spec("angleStart", "起始角", T::Field, "圆环展开", P::Double, 0.0);
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");  // 20261031 ZJH 量程 ±360 度，两位小数
        v.push_back(polarKey(a0));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 终止角（现场档），缺省 360 度
        abi::ParamSpec a1 = spec("angleEnd", "终止角", T::Field, "圆环展开", P::Double, 360.0);
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");  // 20261031 ZJH 量程 ±360 度，两位小数
        // 20261031 ZJH 提示：整圈填 360，起止角相等会被拒
        a1.strTip = QStringLiteral("整圈填 360。起止角相等会得到一张零宽的图，参数层会拒绝");
        v.push_back(polarKey(a1));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 输出图宽（现场档），缺省 720 px
        abi::ParamSpec ow = spec("outWidth", "输出图宽", T::Field, "圆环展开", P::Int, 720);
        ow.varMin = 8; ow.varMax = 20000; ow.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 8–20000 px
        // 20261031 ZJH 提示：横轴是角度，宽度定角分辨率
        ow.strTip = QStringLiteral("横轴是角度。整圈 360° 配 720 就是每 0.5° 一列——要量圆周方向的尺寸时，这个比例决定了角分辨率");
        v.push_back(polarKey(ow));  // 20261031 ZJH 只在圆环展开时显示，入表
        // 20261031 ZJH 输出图高（现场档），缺省 120 px
        abi::ParamSpec oh = spec("outHeight", "输出图高", T::Field, "圆环展开", P::Int, 120);
        oh.varMin = 8; oh.varMax = 20000; oh.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 8–20000 px
        // 20261031 ZJH 提示：纵轴是半径，高度定径向放大倍数
        oh.strTip = QStringLiteral("纵轴是半径。高 / (外半径−内半径) 就是径向放大倍数——量壁厚时读数要按它换算回像素");
        v.push_back(polarKey(oh));  // 20261031 ZJH 只在圆环展开时显示，入表

        // ---- 裁剪缩放 ----
        auto cropKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("mode"); s.lstShowWhen = {QStringLiteral("crop")}; return s; };
        // 20261031 ZJH 裁剪区域（现场档，轴对齐矩形），缺省 (0,0)–(200,200)
        abi::ParamSpec roi = spec("cropRoi", "裁剪区域", T::Field, "裁剪缩放", P::Roi,
                                  QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 200.0}, {"c2", 200.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH 形状写在第一个枚举文本里：轴对齐矩形
        // 20261031 ZJH 提示：跟随基准，裁剪图自带新原点
        roi.strTip = QStringLiteral("相对基准坐标系的轴对齐矩形。注意裁剪出来的图**自带新原点**：下游坐标是裁剪图里的坐标，不是原图的");
        v.push_back(cropKey(roi));                    // 20261031 ZJH 只在裁剪缩放时显示，入表
        // 20261031 ZJH 缩放输出宽（专家档），缺省 0 = 不缩放
        abi::ParamSpec cw = spec("cropOutWidth", "输出图宽", T::Expert, "裁剪缩放", P::Int, 0);
        cw.varMin = 0; cw.varMax = 20000; cw.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 0–20000 px
        // 20261031 ZJH 提示：0 的含义，宽高要一起填
        cw.strTip = QStringLiteral("0 = 不缩放，保持裁出来的原尺寸。填了就缩放到这个尺寸（宽高要一起填）");
        v.push_back(cropKey(cw));  // 20261031 ZJH 只在裁剪缩放时显示，入表
        // 20261031 ZJH 缩放输出高（专家档），缺省 0 = 不缩放
        abi::ParamSpec ch = spec("cropOutHeight", "输出图高", T::Expert, "裁剪缩放", P::Int, 0);
        ch.varMin = 0; ch.varMax = 20000; ch.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 0–20000 px
        v.push_back(cropKey(ch));  // 20261031 ZJH 只在裁剪缩放时显示，入表

        // 20261031 ZJH 输入图键（专家档），缺省读图像源节点的图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;                  // 20261031 ZJH 交回建好的规格表
    }();
    return s_vecSpecs;             // 20261031 ZJH 交回静态规格表
}

// 20261031 ZJH 校验参数并写进成员：圆环展开与裁剪缩放各做跨键校验，任一处不过就拒绝且一个字都不改
bool RectifyParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，validate 会就地钳位与补缺省
    if (!validateParams(specs(), c, pErr, "Rectify")) return false;  // 20261031 ZJH 单键校验不过就拒绝（原因已写进 pErr）
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const QString strMode = c.value(QStringLiteral("mode")).toString();
    // 20261031 ZJH 圆环展开：展开带要有厚度、有角度范围
    if (strMode == QStringLiteral("polar")) {
        const double dR0 = c.value(QStringLiteral("radiusStart")).toDouble();  // 20261031 ZJH 内半径
        const double dR1 = c.value(QStringLiteral("radiusEnd")).toDouble();    // 20261031 ZJH 外半径
        // 内外半径相等 ⇒ 展开带没有厚度，HALCON 会出一张全黑图而不报错——那是最难查的一种「没报错但结果不对」
        if (std::abs(dR1 - dR0) < 1e-6) {
            // 20261031 ZJH 拒绝原因：点名半径
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "内外半径相等（都是 %1）：展开带没有厚度，得到的会是一张空图").arg(dR0, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员一个字都没改
        }
        const double dA0 = c.value(QStringLiteral("angleStart")).toDouble();  // 20261031 ZJH 起始角
        const double dA1 = c.value(QStringLiteral("angleEnd")).toDouble();    // 20261031 ZJH 终止角
        // 20261031 ZJH 起止角相等：拒绝
        if (std::abs(dA1 - dA0) < 1e-6) {
            // 20261031 ZJH 拒绝原因：点名角度，说清整圈怎么填
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "起始角与终止角相等（都是 %1°）：展开不出任何角度范围；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员一个字都没改
        }
    }
    // 20261031 ZJH 裁剪缩放：裁剪框不能太小，缩放宽高要一起填
    if (strMode == QStringLiteral("crop")) {
        const QVariantMap r = c.value(QStringLiteral("cropRoi")).toMap();  // 20261031 ZJH 裁剪框（r1 c1 r2 c2）
        // 20261031 ZJH 左上角
        const double dR1 = r.value(QStringLiteral("r1")).toDouble(), dC1 = r.value(QStringLiteral("c1")).toDouble();
        // 20261031 ZJH 右下角
        const double dR2 = r.value(QStringLiteral("r2")).toDouble(), dC2 = r.value(QStringLiteral("c2")).toDouble();
        // 20261031 ZJH 宽或高不足 1 px：拒绝
        if (std::abs(dR2 - dR1) < 1.0 || std::abs(dC2 - dC1) < 1.0) {
            // 20261031 ZJH 拒绝原因：点名宽高
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "裁剪区域太小（%1×%2 px）：至少要 1×1")
                                  .arg(std::abs(dC2 - dC1), 0, 'f', 1).arg(std::abs(dR2 - dR1), 0, 'f', 1);
            return false;  // 20261031 ZJH 拒绝，成员一个字都没改
        }
        // 20260913 ZJH 缩放宽高必须一起给或一起不给：只填一个是「用户以为设了其实没生效」的典型，
        // 与其按 0 悄悄跳过，不如当场说清楚
        const int nW = c.value(QStringLiteral("cropOutWidth")).toInt();
        const int nH = c.value(QStringLiteral("cropOutHeight")).toInt();  // 20261031 ZJH 缩放输出高
        // 20261031 ZJH 宽高只填了一个：拒绝
        if ((nW > 0) != (nH > 0)) {
            // 20261031 ZJH 拒绝原因：点名两个数
            if (pErr) *pErr = QCoreApplication::translate("RectifyParams", "缩放输出的宽（%1）与高（%2）必须一起填或一起留 0").arg(nW).arg(nH);
            return false;  // 20261031 ZJH 拒绝，成员一个字都没改
        }
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 校验都过了，开始写成员：输入图键
    m_strMode = strMode;  // 20261031 ZJH 校正方式
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();  // 20261031 ZJH 插值方式
    m_dCenterRow = c.value(QStringLiteral("centerRow")).toDouble();            // 20261031 ZJH 圆心行
    m_dCenterCol = c.value(QStringLiteral("centerCol")).toDouble();            // 20261031 ZJH 圆心列
    m_dRadiusStart = c.value(QStringLiteral("radiusStart")).toDouble();        // 20261031 ZJH 内半径
    m_dRadiusEnd = c.value(QStringLiteral("radiusEnd")).toDouble();            // 20261031 ZJH 外半径
    m_dAngleStartDeg = c.value(QStringLiteral("angleStart")).toDouble();       // 20261031 ZJH 起始角（度）
    m_dAngleEndDeg = c.value(QStringLiteral("angleEnd")).toDouble();           // 20261031 ZJH 终止角（度）
    m_nOutWidth = c.value(QStringLiteral("outWidth")).toInt();                 // 20261031 ZJH 展开图宽
    m_nOutHeight = c.value(QStringLiteral("outHeight")).toInt();               // 20261031 ZJH 展开图高
    const QVariantMap r = c.value(QStringLiteral("cropRoi")).toMap();          // 20261031 ZJH 裁剪框（r1 c1 r2 c2）
    // 20261031 ZJH 裁剪框左上角
    m_dCropR1 = r.value(QStringLiteral("r1")).toDouble(); m_dCropC1 = r.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 裁剪框右下角
    m_dCropR2 = r.value(QStringLiteral("r2")).toDouble(); m_dCropC2 = r.value(QStringLiteral("c2")).toDouble();
    m_nCropOutWidth = c.value(QStringLiteral("cropOutWidth")).toInt();         // 20261031 ZJH 缩放输出宽
    m_nCropOutHeight = c.value(QStringLiteral("cropOutHeight")).toInt();       // 20261031 ZJH 缩放输出高
    return true;  // 20261031 ZJH 全部写进成员，接受
}

// 20261031 ZJH 参数写进方案 JSON：键与规格表一一对应，漏一个就会存盘再开退回缺省
void RectifyParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("mode"), m_strMode);            // 20261031 ZJH 校正方式
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);  // 20261031 ZJH 插值方式
    o.insert(QStringLiteral("centerRow"), m_dCenterRow);            // 20261031 ZJH 圆心行
    o.insert(QStringLiteral("centerCol"), m_dCenterCol);            // 20261031 ZJH 圆心列
    o.insert(QStringLiteral("radiusStart"), m_dRadiusStart);        // 20261031 ZJH 内半径
    o.insert(QStringLiteral("radiusEnd"), m_dRadiusEnd);            // 20261031 ZJH 外半径
    o.insert(QStringLiteral("angleStart"), m_dAngleStartDeg);       // 20261031 ZJH 起始角（度）
    o.insert(QStringLiteral("angleEnd"), m_dAngleEndDeg);           // 20261031 ZJH 终止角（度）
    o.insert(QStringLiteral("outWidth"), m_nOutWidth);              // 20261031 ZJH 展开图宽
    o.insert(QStringLiteral("outHeight"), m_nOutHeight);            // 20261031 ZJH 展开图高
    // 20261031 ZJH 裁剪框写成 r1 c1 r2 c2 子对象
    o.insert(QStringLiteral("cropRoi"), QJsonObject{{"r1", m_dCropR1}, {"c1", m_dCropC1}, {"r2", m_dCropR2}, {"c2", m_dCropC2}});
    o.insert(QStringLiteral("cropOutWidth"), m_nCropOutWidth);      // 20261031 ZJH 缩放输出宽
    o.insert(QStringLiteral("cropOutHeight"), m_nCropOutHeight);    // 20261031 ZJH 缩放输出高
}

// 20261031 ZJH 从方案 JSON 装回：转成参数集走 fromSet，被拒时成员保持原样（原因丢弃）
void RectifyParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
