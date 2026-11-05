#include "SurfaceTextureParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：属性表按它渲染，校验按它钳位、填缺省
const QVector<abi::ParamSpec>& SurfaceTextureParams::specs() {
    // 20261031 ZJH 静态局部表，首次调用时建一次
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个枚举的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 规格列表
        // ---- ① 增强档位 ----
        abi::ParamSpec mode = spec("mode", "增强方式", T::Field, "增强", P::Enum, QStringLiteral("fftLowpass"));
        // 20261031 ZJH 七档存盘值
        mode.lstEnumValue = {QStringLiteral("off"), QStringLiteral("fftLowpass"), QStringLiteral("fftDoG"), QStringLiteral("fftSin"),
                             QStringLiteral("laws"), QStringLiteral("tophat"), QStringLiteral("bothat")};
        // 20261031 ZJH 七档显示文字，与存盘值一一对应
        mode.lstEnumText = {QStringLiteral("关（只量特征）"), QStringLiteral("频域高斯低通"), QStringLiteral("频域高斯差分带通"),
                            QStringLiteral("频域正弦带通"), QStringLiteral("Laws 纹理滤波"), QStringLiteral("灰度顶帽"), QStringLiteral("灰度底帽")};
        // 20261031 ZJH 提示：每档各治一种背景
        mode.strTip = QStringLiteral("都是为了把背景压掉、让缺陷凸出来，各治一种背景：\n"
                                     "**高斯低通**——压细噪点，留划痕/破洞这类大一点的突变（书 16.2/16.3）；\n"
                                     "**高斯差分带通**——同时压掉细噪点**和**渐变照明，只留中间那一段尺度（书 16.5 污染区域）；\n"
                                     "**正弦带通**——专治**周期纹理**（网纹布、点阵、丝网），把那一个频率抠掉（书 16.4）；\n"
                                     "**Laws**——按方向找纹理异常（折痕、跳线）（书 7.4）；\n"
                                     "**顶帽**——只留比结构元**小**的亮东西（毛刺、亮点），**底帽**留暗的（书 8.3）");
        v.push_back(mode);  // 20261031 ZJH 登记增强方式
        abi::ParamSpec fs = spec("fftSigma", "低通 σ", T::Field, "增强", P::Double, 3.0);  // 20261031 ZJH 低通 σ，缺省 3
        fs.varMin = 0.5; fs.varMax = 100.0; fs.nDecimals = 1; fs.strSuffix = QStringLiteral("px");  // 20261031 ZJH 0.5 到 100 px
        // 20261031 ZJH 只在低通、差分带通两档显示
        fs.strDependKey = QStringLiteral("mode"); fs.lstShowWhen = {QStringLiteral("fftLowpass"), QStringLiteral("fftDoG")};
        // 20261031 ZJH 提示：空域尺度，差分带通里它是窄的那个高斯
        fs.strTip = QStringLiteral("空域尺度：比它小的细节被压掉。差分带通里它是**窄**的那个高斯（书 16.5 用 3）");
        v.push_back(fs);  // 20261031 ZJH 登记低通 σ
        abi::ParamSpec fsh = spec("fftSigmaHigh", "带通 σ 大", T::Field, "增强", P::Double, 30.0);  // 20261031 ZJH 带通宽高斯 σ，缺省 30
        // 20261031 ZJH 1 到 500 px
        fsh.varMin = 1.0; fsh.varMax = 500.0; fsh.nDecimals = 1; fsh.strSuffix = QStringLiteral("px");
        fsh.strDependKey = QStringLiteral("mode"); fsh.lstShowWhen = {QStringLiteral("fftDoG")};  // 20261031 ZJH 只在差分带通档显示
        // 20261031 ZJH 提示：必须大于低通 σ
        fsh.strTip = QStringLiteral("差分带通里**宽**的那个高斯（书 16.5 用 30）：比它大的东西（渐变照明、整体明暗）被压掉。"
                                    "**必须大于低通 σ**，否则带通是空的");
        v.push_back(fsh);  // 20261031 ZJH 登记带通宽高斯 σ
        abi::ParamSpec sf = spec("sinFrequency", "正弦带通频率", T::Field, "增强", P::Double, 0.2);  // 20261031 ZJH 正弦带通频率，缺省 0.2
        sf.varMin = 0.01; sf.varMax = 1.0; sf.nDecimals = 3;  // 20261031 ZJH 0.01 到 1，三位小数
        sf.strDependKey = QStringLiteral("mode"); sf.lstShowWhen = {QStringLiteral("fftSin")};  // 20261031 ZJH 只在正弦带通档显示
        // 20261031 ZJH 提示：把频率对准缺陷的尺度
        sf.strTip = QStringLiteral("带通峰值的位置，0–1 之间（1 = 奈奎斯特）。**留下的是这一档尺度的东西**：把它对准**缺陷**的尺度，"
                                   "比缺陷细得多的周期纹理（网纹、点阵）就被压掉了，比缺陷大得多的照明渐变也一并压掉。"
                                   "书 16.4 用 0.2。调时看输出图：纹理消失而缺陷还在就对了");
        v.push_back(sf);  // 20261031 ZJH 登记正弦带通频率
        // 20261031 ZJH Laws 滤波器，缺省 el
        abi::ParamSpec lf = spec("lawsFilter", "Laws 滤波器", T::Field, "增强", P::Enum, QStringLiteral("el"));
        // 20261031 ZJH 行方向 × 列方向的 16 种组合
        lf.lstEnumValue = {QStringLiteral("ll"), QStringLiteral("le"), QStringLiteral("ls"), QStringLiteral("lr"),
                           QStringLiteral("el"), QStringLiteral("ee"), QStringLiteral("es"), QStringLiteral("er"),
                           QStringLiteral("sl"), QStringLiteral("se"), QStringLiteral("ss"), QStringLiteral("sr"),
                           QStringLiteral("rl"), QStringLiteral("re"), QStringLiteral("rs"), QStringLiteral("rr")};
        // 20261031 ZJH 显示文字与存盘值相同，都是两个字母的滤波器名
        lf.lstEnumText = lf.lstEnumValue.isEmpty() ? QStringList{} : QStringList{
            QStringLiteral("ll"), QStringLiteral("le"), QStringLiteral("ls"), QStringLiteral("lr"),  // 20261031 ZJH 16 个组合，按 l、e、s、r 排
            QStringLiteral("el"), QStringLiteral("ee"), QStringLiteral("es"), QStringLiteral("er"),
            QStringLiteral("sl"), QStringLiteral("se"), QStringLiteral("ss"), QStringLiteral("sr"),
            QStringLiteral("rl"), QStringLiteral("re"), QStringLiteral("rs"), QStringLiteral("rr")};
        lf.strDependKey = QStringLiteral("mode"); lf.lstShowWhen = {QStringLiteral("laws")};  // 20261031 ZJH 只在 Laws 档显示
        // 20261031 ZJH 提示：两个字母的含义与书里的用法
        lf.strTip = QStringLiteral("两个字母 = 行方向 × 列方向的核：l 平滑(level)、e 边缘(edge)、s 斑点(spot)、r 波纹(ripple)。"
                                   "书 7.4.2 用 **ls**（行平滑、列找斑）抓竖直方向的折痕，16.4 用 **el**。找横向缺陷就把两个字母换过来");
        v.push_back(lf);  // 20261031 ZJH 登记 Laws 滤波器
        abi::ParamSpec lsh = spec("lawsShift", "Laws 位移", T::Expert, "增强", P::Int, 2);  // 20261031 ZJH Laws 位移（专家档），缺省 2
        lsh.varMin = 0; lsh.varMax = 10;  // 20261031 ZJH 0 到 10 位
        lsh.strDependKey = QStringLiteral("mode"); lsh.lstShowWhen = {QStringLiteral("laws")};  // 20261031 ZJH 只在 Laws 档显示
        // 20261031 ZJH 提示：右移几位防止响应溢出 byte
        lsh.strTip = QStringLiteral("输出右移的位数（除以 2^n），防止响应溢出 byte。核越大位移要越大");
        v.push_back(lsh);                 // 20261031 ZJH 登记 Laws 位移
        abi::ParamSpec lsz = spec("lawsSize", "Laws 核尺寸", T::Expert, "增强", P::Enum, 5);         // 20261031 ZJH Laws 核尺寸（专家档），缺省 5
        // 20261031 ZJH 三档：3、5、7
        lsz.lstEnumValue = {3, 5, 7}; lsz.lstEnumText = {QStringLiteral("3"), QStringLiteral("5"), QStringLiteral("7")};
        lsz.strDependKey = QStringLiteral("mode"); lsz.lstShowWhen = {QStringLiteral("laws")};  // 20261031 ZJH 只在 Laws 档显示
        v.push_back(lsz);  // 20261031 ZJH 登记 Laws 核尺寸
        abi::ParamSpec se = spec("seSize", "结构元直径", T::Field, "增强", P::Int, 15);                // 20261031 ZJH 结构元直径，缺省 15
        se.varMin = 3; se.varMax = 201; se.bOddOnly = true; se.strSuffix = QStringLiteral("px");  // 20261031 ZJH 3 到 201 px，只取奇数
        // 20261031 ZJH 只在顶帽、底帽两档显示
        se.strDependKey = QStringLiteral("mode"); se.lstShowWhen = {QStringLiteral("tophat"), QStringLiteral("bothat")};
        // 20261031 ZJH 提示：比结构元小的细节被留下
        se.strTip = QStringLiteral("圆盘结构元。**比它小的**亮（顶帽）/暗（底帽）细节被留下，比它大的被当背景去掉——"
                                   "取「要找的缺陷最大尺寸」再放大一点");
        v.push_back(se);  // 20261031 ZJH 登记结构元直径
        abi::ParamSpec ps = spec("postScale", "输出拉满量程", T::Field, "增强", P::Bool, true);  // 20261031 ZJH 输出拉满量程，缺省开
        // 20261031 ZJH 提示：开与关两种压回 byte 的方式
        ps.strTip = QStringLiteral("频域滤波与 Laws 的原始输出是有正有负的实数，得压回 0–255 才能给下游。"
                                   "**开**：按本帧极值拉满（对比最强，但阈值随帧漂）；"
                                   "**关**：带通类以 128 为零点、低通/顶帽保持原灰度（阈值稳定，对比弱）。下游用固定阈值时关");
        v.push_back(ps);  // 20261031 ZJH 登记输出拉满量程
        // ---- ② 纹理特征的 ROI ----
        abi::ParamSpec shape = spec("shape", "特征区域形状", T::Field, "纹理特征", P::Enum, QStringLiteral("rect1"));
        // 20261031 ZJH 三档的显示文字
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        // 20261031 ZJH 三档的存盘值
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        // 20261031 ZJH 提示：特征在增强后的图上算
        shape.strTip = QStringLiteral("共生矩阵四特征在这个区域里算（算的是**增强后**的图，mode 关时就是原图）");
        v.push_back(shape);  // 20261031 ZJH 登记特征区域形状
        // 20261031 ZJH 矩形区域，缺省左上 (60, 60) 右下 (140, 140)
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        // 20261031 ZJH 形状 rect1，只在选矩形时显示，并登记
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        // 20261031 ZJH 旋转矩形区域，缺省中心 (100, 100)、两个半长 40
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        // 20261031 ZJH 形状 rect2，只在选旋转矩形时显示，并登记
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        // 20261031 ZJH 圆区域，缺省中心 (100, 100)、半径 40
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        // 20261031 ZJH 形状 circle，只在选圆时显示，并登记
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
        abi::ParamSpec ld = spec("coocLdGray", "灰度级数", T::Expert, "纹理特征", P::Int, 6);  // 20261031 ZJH 灰度级数（专家档），缺省 6
        ld.varMin = 1; ld.varMax = 8;  // 20261031 ZJH 1 到 8
        // 20261031 ZJH 提示：灰度先量化成 2 的 n 次方级再统计
        ld.strTip = QStringLiteral("共生矩阵把 256 级灰度量化成 2^n 级再统计（书 9.3.2：缺省 6）。级数越多越细也越慢");
        v.push_back(ld);               // 20261031 ZJH 登记灰度级数
        // 20261031 ZJH 邻接方向（专家档），缺省四向平均
        abi::ParamSpec cd = spec("coocDirection", "邻接方向", T::Expert, "纹理特征", P::Enum, QStringLiteral("mean"));
        // 20261031 ZJH 五档存盘值
        cd.lstEnumValue = {QStringLiteral("mean"), QStringLiteral("0"), QStringLiteral("45"), QStringLiteral("90"), QStringLiteral("135")};
        // 20261031 ZJH 五档显示文字
        cd.lstEnumText = {QStringLiteral("四向平均"), QStringLiteral("0°"), QStringLiteral("45°"), QStringLiteral("90°"), QStringLiteral("135°")};
        // 20261031 ZJH 提示：相邻像素对取哪个方向，方向性纹理可单看一向
        cd.strTip = QStringLiteral("相邻像素对取哪个方向。缺省四向平均，方向性纹理（拉丝、织物）可指定一个方向看差异");
        v.push_back(cd);  // 20261031 ZJH 登记邻接方向
        // 20261031 ZJH 输入图键（专家档），缺省接图像源
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // ---- ③ 判定：四个特征各一条，哨兵纪律（缺省 ∓1e9 且 varMin/varMax 等于哨兵） ----
        auto judge = [](const char* szKey, const char* szLabel, double dDef, const char* szTip) {
            // 20261031 ZJH 判定档、判定组、双精度，缺省由调用方给
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 4; s.strTip = QString::fromUtf8(szTip);  // 20261031 ZJH 量程取哨兵，四位小数，提示按 UTF-8 转
            return s;  // 20261031 ZJH 返回这条判定规格
        };
        // 20261031 ZJH 能量下限
        v.push_back(judge("energyMin", "能量下限", -1e9, "越平的表面能量越高（书表 9.1：平区 0.184，花区 0.013）。判「表面必须均匀」用它"));
        // 20261031 ZJH 相关性下限
        v.push_back(judge("correlationMin", "相关性下限", -1e9, "行/列方向纹理的相似程度。周期纹理断了、有折痕时会掉"));
        v.push_back(judge("homogeneityMin", "均匀性下限", -1e9, "局部变化越小越高"));  // 20261031 ZJH 均匀性下限
        // 20261031 ZJH 对比度上限
        v.push_back(judge("contrastMax", "对比度上限", 1e9, "灰度反差；花、有刮伤、有颗粒时会升（书表 9.1：花区 11.06，平区 0.59）"));
        return v;  // 20261031 ZJH 交出整张表
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回静态表
}

// 20261031 ZJH 把值集校验后写进成员，被拒时成员一个不动
bool SurfaceTextureParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会钳位、填缺省
    if (!validateParams(specs(), c, pErr, "SurfaceTexture")) return false;  // 20261031 ZJH 单键校验（越界钳位并落日志），被拒就原样返回
    // 20260916 ZJH 跨键校验在写成员之前（拒绝 = 一个字都没改）。只写跨键：单键越界已由 validate 钳位
    const double dSigma = c.value(QStringLiteral("fftSigma")).toDouble();
    const double dSigmaHigh = c.value(QStringLiteral("fftSigmaHigh")).toDouble();  // 20261031 ZJH 宽高斯 σ
    // 20261031 ZJH 差分带通档：宽 σ 不大于窄 σ 时通带为空
    if (c.value(QStringLiteral("mode")).toString() == QLatin1String("fftDoG") && dSigmaHigh <= dSigma) {
        // 20261031 ZJH 报出两个 σ
        if (pErr) *pErr = QCoreApplication::translate("SurfaceTextureParams", "高斯差分带通要求「带通 σ 大」(%1) 大于「低通 σ」(%2)，否则通带是空的，输出全零")
                              .arg(dSigmaHigh, 0, 'f', 1).arg(dSigma, 0, 'f', 1);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_strMode = c.value(QStringLiteral("mode")).toString();            // 20261031 ZJH 增强方式
    m_dFftSigma = dSigma;  // 20261031 ZJH 低通 σ（上面已取出）
    m_dFftSigmaHigh = dSigmaHigh;  // 20261031 ZJH 宽高斯 σ
    m_dSinFrequency = c.value(QStringLiteral("sinFrequency")).toDouble();  // 20261031 ZJH 正弦带通频率
    m_strLawsFilter = c.value(QStringLiteral("lawsFilter")).toString();    // 20261031 ZJH Laws 滤波器
    m_nLawsShift = c.value(QStringLiteral("lawsShift")).toInt();           // 20261031 ZJH Laws 位移
    m_nLawsSize = c.value(QStringLiteral("lawsSize")).toInt();             // 20261031 ZJH Laws 核尺寸
    m_nSeSize = c.value(QStringLiteral("seSize")).toInt();                 // 20261031 ZJH 结构元直径
    m_bPostScale = c.value(QStringLiteral("postScale")).toBool();          // 20261031 ZJH 输出拉满量程
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();          // 20261031 ZJH 特征区域形状
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();    // 20261031 ZJH 矩形区域：左上、右下两角共四个坐标
    // 20261031 ZJH 左上角
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();    // 20261031 ZJH 旋转矩形区域
    // 20261031 ZJH 中心
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();               // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 两个半长
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    // 三组 ROI 无条件全读（切形状不冲掉另一形状调好的框，BlobParams 同一裁定）
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    // 20261031 ZJH 圆心
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();  // 20261031 ZJH 半径
    m_nCoocLdGray = c.value(QStringLiteral("coocLdGray")).toInt();  // 20261031 ZJH 灰度级数
    m_strCoocDirection = c.value(QStringLiteral("coocDirection")).toString();  // 20261031 ZJH 邻接方向
    m_dEnergyMin = c.value(QStringLiteral("energyMin")).toDouble();            // 20261031 ZJH 能量下限
    m_dCorrelationMin = c.value(QStringLiteral("correlationMin")).toDouble();  // 20261031 ZJH 相关性下限
    m_dHomogeneityMin = c.value(QStringLiteral("homogeneityMin")).toDouble();  // 20261031 ZJH 均匀性下限
    m_dContrastMax = c.value(QStringLiteral("contrastMax")).toDouble();        // 20261031 ZJH 对比度上限
    return true;  // 20261031 ZJH 全部写入
}

// 20261031 ZJH 把当前参数写回配方 JSON，三组区域都存
void SurfaceTextureParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("mode"), m_strMode);            // 20261031 ZJH 增强方式
    o.insert(QStringLiteral("fftSigma"), m_dFftSigma);      // 20261031 ZJH 低通 σ
    o.insert(QStringLiteral("fftSigmaHigh"), m_dFftSigmaHigh);  // 20261031 ZJH 宽高斯 σ
    o.insert(QStringLiteral("sinFrequency"), m_dSinFrequency);  // 20261031 ZJH 正弦带通频率
    o.insert(QStringLiteral("lawsFilter"), m_strLawsFilter);    // 20261031 ZJH Laws 滤波器
    o.insert(QStringLiteral("lawsShift"), m_nLawsShift);        // 20261031 ZJH Laws 位移
    o.insert(QStringLiteral("lawsSize"), m_nLawsSize);          // 20261031 ZJH Laws 核尺寸
    o.insert(QStringLiteral("seSize"), m_nSeSize);              // 20261031 ZJH 结构元直径
    o.insert(QStringLiteral("postScale"), m_bPostScale);        // 20261031 ZJH 输出拉满量程
    o.insert(QStringLiteral("shape"), m_roi.strShape);          // 20261031 ZJH 特征区域形状
    // 20261031 ZJH 矩形区域
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    // 20261031 ZJH 旋转矩形区域
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 圆区域
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("coocLdGray"), m_nCoocLdGray);  // 20261031 ZJH 灰度级数
    o.insert(QStringLiteral("coocDirection"), m_strCoocDirection);  // 20261031 ZJH 邻接方向
    o.insert(QStringLiteral("energyMin"), m_dEnergyMin);            // 20261031 ZJH 能量下限
    o.insert(QStringLiteral("correlationMin"), m_dCorrelationMin);  // 20261031 ZJH 相关性下限
    o.insert(QStringLiteral("homogeneityMin"), m_dHomogeneityMin);  // 20261031 ZJH 均匀性下限
    o.insert(QStringLiteral("contrastMax"), m_dContrastMax);        // 20261031 ZJH 对比度上限
}

// 20261031 ZJH 读盘：转成值集走 fromSet，被拒时成员保持原值，原因不外报
void SurfaceTextureParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
