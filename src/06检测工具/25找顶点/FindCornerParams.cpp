#include "FindCornerParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260913 ZJH 两个 ROI 的规格逐字相同，只差键名与缺省——写成一个小工厂，
// 免得改了一个忘了另一个（那种错在界面上看不出来，只在现场调第二条边时才发作）
abi::ParamSpec cornerRoiSpec(const char* szKey, const char* szLabel, const QVariantMap& mapDefault) {
    // 20261031 ZJH 现场档、量测组的 ROI 规格，缺省值由调用方给
    abi::ParamSpec roi = spec(szKey, szLabel, abi::ParamTier::Field, "量测", abi::ParamType::Roi, mapDefault);
    roi.lstEnumText = {QStringLiteral("rect2")};  // 20261031 ZJH ROI 形状定为旋转矩形
    // 20261031 ZJH 悬停提示：长短轴的含义，以及框不能跨过顶点
    roi.strTip = QStringLiteral("相对基准坐标系：长轴（len1）沿这条边、短轴（len2）是垂直搜索半宽。"
                                "**框要摆在顶点的一侧、不要跨过顶点**——跨过去的话拟合会把另一条边的点也吃进来");
    return roi;  // 20261031 ZJH 返回填好的 ROI 规格
}
}   // namespace

// 20261031 ZJH 找顶点的参数规格表：界面按它渲染属性面板，宿主按它校验与钳位
const QVector<abi::ParamSpec>& FindCornerParams::specs() {
    // 20261031 ZJH 函数内静态表：首次调用时由下面的 lambda 建好一次，之后一直复用
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名，让下面的表写得短些
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收各项规格
        // 20261031 ZJH 边1区域：缺省沿列方向（phi = 0），中心 (100, 160)
        v.push_back(cornerRoiSpec("roiA", "边1区域",
                                  QVariantMap{{"row", 100.0}, {"col", 160.0}, {"phi", 0.0}, {"len1", 50.0}, {"len2", 20.0}}));
        // 20261031 ZJH 边2区域：缺省沿行方向（phi = π/2），中心 (160, 100)，与边1 摆成直角
        v.push_back(cornerRoiSpec("roiB", "边2区域",
                                  QVariantMap{{"row", 160.0}, {"col", 100.0}, {"phi", 1.5707963267948966}, {"len1", 50.0}, {"len2", 20.0}}));
        // 20261031 ZJH 量测切向半宽：扇区沿边方向的半宽，缺省 5 px
        abi::ParamSpec mw = spec("measureWidth", "量测切向半宽", T::Field, "量测", P::Double, 5.0);
        mw.varMin = 1.0; mw.varMax = 100.0;  // 20261031 ZJH 量程 1–100 px
        // 20261031 ZJH 提示：垂直方向的搜索半长取 ROI 的短轴
        mw.strTip = QStringLiteral("每个扇区沿边方向的半宽，与拟合直线同义。垂直方向的搜索半长取的是 ROI 的短轴 len2");
        v.push_back(mw);                     // 20261031 ZJH 收进切向半宽
        // 20261031 ZJH 量测点数：每条边各自的扇区数，缺省 30
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;      // 20261031 ZJH 量程 5–360 个
        // 20261031 ZJH 提示两条边各用这个数，然后收进
        nm.strTip = QStringLiteral("**每条边**的扇区数（两条边各用这个数，不是两条合计）"); v.push_back(nm);
        // 20261031 ZJH 边幅值阈值：灰度跳变至少多大才算边，缺省 20
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);  // 20261031 ZJH 量程 1–255，收进阈值
        // 20261031 ZJH 边极性：只认暗到亮、只认亮到暗，或两种都认，缺省全部
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20261031 ZJH 下拉框显示的三个中文选项
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        // 20261031 ZJH 与上面逐项对应的 HALCON 取值
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        // 20261031 ZJH 提示：两条边共用一个极性，一明一暗的场合换节点组合
        tr.strTip = QStringLiteral("两条边共用一个极性。一明一暗的场合（比如顶点在明暗交界处）请用两个拟合直线节点 + 几何运算求交");
        v.push_back(tr);  // 20261031 ZJH 收进边极性
        // 20261031 ZJH 拟合分数下限：低于它就当这条边没拟合出来，缺省 0.5
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);  // 20261031 ZJH 量程 0–1，收进分数下限
        // 20261031 ZJH 输入图键（专家级）：读哪个上游节点的哪张图，缺省图像源的原图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        // 20261031 ZJH 平滑 σ（专家级）：提边前沿剖面高斯平滑的尺度，缺省 1.0
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;  // 20261031 ZJH 量程 0.4–20，界面显示一位小数
        // 20261031 ZJH 提示：σ 受 ROI 短轴约束（跨键校验在 fromSet 里）
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×**ROI 短轴**（垂直搜索半长），否则一条边都量不到");
        v.push_back(sg);  // 20261031 ZJH 收进平滑 σ
        // 20261031 ZJH RANSAC 距离阈值（专家级）：边点离拟合直线多远以内算内点，缺省 3.5 px
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5);
        dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1; v.push_back(dt);  // 20261031 ZJH 量程 0.1–100、一位小数，收进
        // 20261031 ZJH 随机种子（专家级）：RANSAC 取样用的种子，缺省 42
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42);
        rs.varMin = 0; rs.varMax = 1000000; v.push_back(rs);                    // 20261031 ZJH 量程 0–1000000，收进随机种子
        // 20261031 ZJH 插值（专家级）：扇区取样时的插值方式，缺省双线性
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉框的三个中文选项
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 逐项对应的 HALCON 插值名
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        v.push_back(ip);  // 20261031 ZJH 收进插值

        // 20261027 ZJH A2-a2a 边缘来源：低对比、反光、毛刺边时卡尺的梯度不可靠，换 HALCON 自带的边缘模型（免训练）出边点
        abi::ParamSpec es = spec("edgeSource", "边缘来源", T::Field, "边提取", P::Enum, QStringLiteral("caliper"));
        es.lstEnumValue = {QStringLiteral("caliper"), QStringLiteral("ai")};  // 20261031 ZJH 两个取值：卡尺、AI 边缘
        es.lstEnumText = {QStringLiteral("卡尺"), QStringLiteral("AI 边缘")};     // 20261031 ZJH 下拉框显示的中文
        // 20261031 ZJH 提示：两种来源各自的做法与适用场合
        es.strTip = QStringLiteral("卡尺：沿框垂直方向找灰度跳变（快、明暗清楚时最准）。AI 边缘：HALCON 自带的边缘模型在两个框罩住的区域出边，"
                                   "框里取置信的边点拟直线——低对比、反光、毛刺边时用它（CPU 上每帧慢几十到几百毫秒）");
        v.push_back(es);  // 20261031 ZJH 收进边缘来源
        // 20261027 ZJH A2 评审重要 4：模型是二分类，判成边的像素置信度恒 ≥ 0.5——下限 0.5 以下等于不滤；缺省取官方例程的 0.8
        abi::ParamSpec ec = spec("edgeConfidence", "AI 边缘置信度", T::Field, "边提取", P::Double, 0.8);
        ec.varMin = 0.5; ec.varMax = 1.0; ec.nDecimals = 2;  // 20261031 ZJH 量程 0.5–1，两位小数
        // 20261031 ZJH 提示：置信度下限怎么调
        ec.strTip = QStringLiteral("AI 边缘：边像素的置信度下限（0.5–1；0.5 = 不滤）。假边多就调高，边断了就调低");
        v.push_back(ec);  // 20261031 ZJH 收进置信度
        // 20261031 ZJH AI 推理设备（专家级）：自动 / CPU / GPU，缺省自动
        abi::ParamSpec dv = spec("device", "AI 推理设备", T::Expert, "边提取", P::Enum, QStringLiteral("auto"));
        // 20261031 ZJH 三个取值
        dv.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu")};
        // 20261031 ZJH 下拉框显示的中文
        dv.lstEnumText = {QStringLiteral("自动"), QStringLiteral("CPU"), QStringLiteral("GPU")};
        dv.strTip = QStringLiteral("自动：有可用的 GPU 用 GPU，没有或用不了用 CPU");  // 20261031 ZJH 提示：自动档怎么选设备
        v.push_back(dv);  // 20261031 ZJH 收进推理设备
        // 20261027 ZJH A2 评审严重 1：基准只在开了时发——老方案「找顶点 → 后面的工具」后面照旧跟前面的基准（自己发了 base 会覆盖继承）
        abi::ParamSpec eb = spec("emitBase", "输出基准", T::Field, "输出", P::Bool, false);
        // 20261031 ZJH 提示：开与关各自的效果
        eb.strTip = QStringLiteral("开：发以顶点为原点、边 1 朝向为转角的基准（参考 = 两个框摆的位置），挂在后面的工具跟着走。"
                                   "关（缺省）：不发，后面的工具照旧跟前面的基准。装配拍照位置的找顶点节点自动打开");
        v.push_back(eb);  // 20261031 ZJH 收进输出基准

        // 20261031 ZJH 夹角参考（判定）：顶点应当是多少度，缺省 90
        abi::ParamSpec ar = spec("angleRef", "夹角参考", T::Judge, "判定", P::Double, 90.0);
        // 20261031 ZJH 量程 0–180、三位小数、单位度
        ar.varMin = 0.0; ar.varMax = 180.0; ar.nDecimals = 3; ar.strSuffix = QStringLiteral("°");
        // 20261031 ZJH 提示：这里的夹角是有向的 0–180 度
        ar.strTip = QStringLiteral("顶点应当是多少度。这里的夹角是**有向**的 0–180°：90 是直角、180 是一条直线、"
                                   "小于 90 是锐角——与「两条无向直线的夹角」不同，后者分不出 120° 和 60°");
        v.push_back(ar);  // 20261031 ZJH 收进夹角参考
        // 20261031 ZJH 夹角容差（判定）：允许偏离参考角多少度，缺省 1e9 即不判
        abi::ParamSpec at = spec("angleTol", "夹角容差", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程 ±1e9、三位小数、单位度
        at.varMin = -1e9; at.varMax = 1e9; at.nDecimals = 3; at.strSuffix = QStringLiteral("°");
        at.strTip = QStringLiteral("允许偏离参考角多少度，1e9 = 不判");  // 20261031 ZJH 提示：容差的含义
        v.push_back(at);  // 20261031 ZJH 收进夹角容差
        return v;         // 20261031 ZJH 建好的规格表交给静态变量
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回同一份静态表
}

// 20261031 ZJH 收一组参数：先按规格校验钳位，再做跨键校验，全过了才写进成员。返回假时 pErr 带原因、成员一个都没改
bool FindCornerParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位修正
    if (!validateParams(specs(), c, pErr, "FindCorner")) return false;  // 20261031 ZJH 按规格校验：越界钳位并落日志，枚举值不认就拒绝
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const QVariantMap mapA = c.value(QStringLiteral("roiA")).toMap();
    const QVariantMap mapB = c.value(QStringLiteral("roiB")).toMap();   // 20261031 ZJH 边2区域的 JSON 对象
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();  // 20261031 ZJH 平滑 σ，下面逐框校验
    // 20261031 ZJH 把一个 ROI 的 JSON 对象读成结构体
    auto readRoi = [](const QVariantMap& m) {
        CornerRoi r;  // 20261031 ZJH 新的 ROI 结构
        r.dRow = m.value(QStringLiteral("row")).toDouble();             // 20261031 ZJH 中心行
        r.dCol = m.value(QStringLiteral("col")).toDouble();             // 20261031 ZJH 中心列
        r.dPhi = m.value(QStringLiteral("phi")).toDouble();             // 20261031 ZJH 方向角（弧度），沿这条边
        r.dLen1 = m.value(QStringLiteral("len1")).toDouble();           // 20261031 ZJH 沿边的半长
        r.dLen2 = m.value(QStringLiteral("len2")).toDouble();           // 20261031 ZJH 垂直于边的搜索半长
        return r;  // 20261031 ZJH 返回读好的 ROI
    };
    const CornerRoi a = readRoi(mapA), b = readRoi(mapB);               // 20261031 ZJH 两个框都读成结构体
    // 校验 1：与拟合直线同一条 HALCON 硬约束——sigma ≤ 0.5×垂直搜索半长（= ROI 的短轴 len2）。
    // 注意是 len2 不是 len1：add_metrology_object_line_measure 的 MeasureLength1 是**垂直于**对象的
    // 搜索半长，对应 ROI 的短轴（官方文档原文见 FitLineTool.cpp 的同段注释）
    for (int i = 0; i < 2; ++i) {
        const CornerRoi& r = (i == 0) ? a : b;  // 20261031 ZJH 第 0 轮查边1、第 1 轮查边2
        // 20261031 ZJH σ 超过该框短轴的一半：这条边一个点都量不到，拒绝
        if (dSigma > 0.5 * r.dLen2) {
            // 20261031 ZJH 文案点名是哪条边、当前短轴多大
            if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "sigma=%1 对边%2 过大：须 ≤ 0.5×该框短轴（当前短轴 %3）")
                                  .arg(dSigma, 0, 'f', 2).arg(i + 1).arg(r.dLen2, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员不动
        }
        // 20261031 ZJH 两个半长都要为正，否则 HALCON 会直接抛异常
        if (!(r.dLen1 > 0.0) || !(r.dLen2 > 0.0)) {
            // 20261031 ZJH 文案报出是哪条边与当前两个半长
            if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "边%1 区域的半长必须为正（当前 len1=%2、len2=%3）")
                                  .arg(i + 1).arg(r.dLen1, 0, 'f', 2).arg(r.dLen2, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员不动
        }
    }
    // 校验 2：两个框的方向不能平行。平行的两条边**没有交点**，本节点每一帧都会给 NaN；
    // 这几乎必然是示教时把两个框摆在了同一条边上（最常见的误操作），在参数层直接说破，
    // 比让现场对着满屏 NaN 猜要好。判据用模 180 的角差（无向直线），容差 1°——
    // 真正的顶点不会做到 1° 以内还指望求出稳定的交点：夹角越小，交点对拟合噪声越敏感
    const double dDiffDeg = angularDiffDeg(a.dPhi * 180.0 / 3.14159265358979323846,
                                           b.dPhi * 180.0 / 3.14159265358979323846);
    // 20261031 ZJH 两框方向差不到 1 度：视为平行，拒绝
    if (dDiffDeg < 1.0) {
        // 20261031 ZJH 文案提示最常见的原因：两个框摆在了同一条边上
        if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "两个搜索框几乎平行（夹角 %1°）：平行的边没有交点，"
                                         "检查是不是把两个框摆在了同一条边上").arg(dDiffDeg, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 全部校验通过，开始写成员：输入图键
    m_roiA = a;  // 20261031 ZJH 边1区域
    m_roiB = b;  // 20261031 ZJH 边2区域
    m_dMeasureWidth = c.value(QStringLiteral("measureWidth")).toDouble();  // 20261031 ZJH 量测切向半宽
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();       // 20261031 ZJH 每条边的扇区数
    m_dSigma = dSigma;  // 20261031 ZJH 平滑 σ
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();        // 20261031 ZJH 边幅值阈值
    m_strTransition = c.value(QStringLiteral("transition")).toString();    // 20261031 ZJH 边极性
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();          // 20261031 ZJH 拟合分数下限
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();  // 20261031 ZJH RANSAC 距离阈值
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();                       // 20261031 ZJH 随机种子
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();        // 20261031 ZJH 插值方式
    m_dAngleRef = c.value(QStringLiteral("angleRef")).toDouble();                    // 20261031 ZJH 夹角参考
    m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();         // 20261031 ZJH 夹角容差
    m_strEdgeSource = c.value(QStringLiteral("edgeSource")).toString();   // 20261027 ZJH A2-a2a
    m_dEdgeConfidence = c.value(QStringLiteral("edgeConfidence")).toDouble();        // 20261031 ZJH AI 边缘置信度下限
    m_strDevice = c.value(QStringLiteral("device")).toString();   // 20261031 ZJH AI 推理设备
    m_bEmitBase = c.value(QStringLiteral("emitBase")).toBool();   // 20261027 ZJH A2 评审严重 1
    return true;  // 20261031 ZJH 参数已全部生效
}

// 20261031 ZJH 参数写进方案 JSON：键名与规格表一致，漏写一项则存盘再打开就退回缺省
void FindCornerParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 把一个 ROI 结构写成 JSON 子对象（键名与 ROI 编辑器一致）
    auto roiJson = [](const CornerRoi& r) {
        QJsonObject j;  // 20261031 ZJH ROI 子对象
        j.insert(QStringLiteral("row"), r.dRow);            // 20261031 ZJH 中心行
        j.insert(QStringLiteral("col"), r.dCol);            // 20261031 ZJH 中心列
        j.insert(QStringLiteral("phi"), r.dPhi);            // 20261031 ZJH 方向角（弧度）
        j.insert(QStringLiteral("len1"), r.dLen1);          // 20261031 ZJH 沿边的半长
        j.insert(QStringLiteral("len2"), r.dLen2);          // 20261031 ZJH 垂直搜索半长
        return j;  // 20261031 ZJH 返回写好的子对象
    };
    o.insert(QStringLiteral("roiA"), roiJson(m_roiA));      // 20261031 ZJH 边1区域
    o.insert(QStringLiteral("roiB"), roiJson(m_roiB));      // 20261031 ZJH 边2区域
    o.insert(QStringLiteral("measureWidth"), m_dMeasureWidth);  // 20261031 ZJH 量测切向半宽
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures);    // 20261031 ZJH 每条边的扇区数
    o.insert(QStringLiteral("sigma"), m_dSigma);                // 20261031 ZJH 平滑 σ
    o.insert(QStringLiteral("threshold"), m_dThreshold);        // 20261031 ZJH 边幅值阈值
    o.insert(QStringLiteral("transition"), m_strTransition);    // 20261031 ZJH 边极性
    o.insert(QStringLiteral("minScore"), m_dMinScore);          // 20261031 ZJH 拟合分数下限
    o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold);  // 20261031 ZJH RANSAC 距离阈值
    o.insert(QStringLiteral("randSeed"), m_nRandSeed);                    // 20261031 ZJH 随机种子
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);        // 20261031 ZJH 插值方式
    o.insert(QStringLiteral("angleRef"), m_dAngleRef);                    // 20261031 ZJH 夹角参考
    o.insert(QStringLiteral("angleTol"), m_dAngleTol);               // 20261031 ZJH 夹角容差
    o.insert(QStringLiteral("edgeSource"), m_strEdgeSource);         // 20261027 ZJH A2-a2a
    o.insert(QStringLiteral("edgeConfidence"), m_dEdgeConfidence);   // 20261031 ZJH AI 边缘置信度下限
    o.insert(QStringLiteral("device"), m_strDevice);                 // 20261031 ZJH AI 推理设备
    o.insert(QStringLiteral("emitBase"), m_bEmitBase);               // 20261031 ZJH 输出基准开关
}

// 20261031 ZJH 读盘：JSON 转成参数集走同一套校验，校验不过就保持原值（原因丢弃）
void FindCornerParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
