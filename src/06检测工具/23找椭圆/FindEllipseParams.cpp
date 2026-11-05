#include "FindEllipseParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 找椭圆的参数规格表：界面按它渲染属性面板，宿主按它校验与钳位
const QVector<abi::ParamSpec>& FindEllipseParams::specs() {
    // 20261031 ZJH 函数内静态表：首次调用时由下面的 lambda 建好一次，之后一直复用
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名，让下面的表写得短些
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收各项规格
        // 20261031 ZJH 椭圆区域：期望椭圆的位置与大小，缺省中心 (200, 200)、长短半轴 80 / 50
        abi::ParamSpec roi = spec("ellipseRoi", "椭圆区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 80.0}, {"len2", 50.0}});
        // 形状只能是 rect1 / rect2 / circle 三选一（界面的 ROI 编辑只认这三种）。椭圆借 rect2：
        // 它的五个量与 HALCON 椭圆参数逐项同构，用户把框理解成「椭圆的外接矩形」即可
        roi.lstEnumText = {QStringLiteral("rect2")};
        // 20261031 ZJH 悬停提示：说明框与椭圆参数怎么对应
        roi.strTip = QStringLiteral("相对基准坐标系的期望椭圆，画出来是外接矩形：phi 为弧度，"
                                    "len1 = 沿 phi 的长半轴、len2 = 短半轴");
        v.push_back(roi);  // 20261031 ZJH 收进椭圆区域
        // 20261031 ZJH 量测半长：每个扇区沿法向的搜索半长，缺省 20 px
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0);
        l1.varMin = 2.0; l1.varMax = 500.0;  // 20261031 ZJH 量程 2–500 px
        // 20261031 ZJH 提示：这个数要罩得住期望椭圆与实际轮廓的偏差
        l1.strTip = QStringLiteral("每个量测扇区沿**法向**的搜索半长：期望椭圆与真实轮廓可能差多少，这个数就要罩得住");
        v.push_back(l1);                     // 20261031 ZJH 收进量测半长
        // 20261031 ZJH 量测半宽：扇区沿切向的半宽，缺省 5 px
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0);
        l2.varMin = 1.0; l2.varMax = 100.0;  // 20261031 ZJH 量程 1–100 px
        // 20261031 ZJH 提示：说明本节点为什么不做弧弦修正、半宽宜取小
        l2.strTip = QStringLiteral("扇区沿**切向**的半宽。与找圆一样，它平均的是弦而不是弧，会把轮廓往内拉；"
                                   "椭圆的曲率沿周长在变，没有单一的解析修正量，所以本节点**不做**弧弦修正——"
                                   "把这个数取小（缺省 5，噪声小的图可以更小）比事后补偿更干净");
        v.push_back(l2);  // 20261031 ZJH 收进量测半宽
        // 20261031 ZJH 量测点数：沿椭圆周布多少个扇区，缺省 30
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;  // 20261031 ZJH 量程 5–360 个
        // 20261031 ZJH 提示：椭圆自由度多，点数要比找圆给得足
        nm.strTip = QStringLiteral("椭圆有五个自由度（比圆多两个），点数要比找圆给得足；缺省 30 起步，长短轴差得多时往上加");
        v.push_back(nm);                 // 20261031 ZJH 收进量测点数
        // 20261031 ZJH 边幅值阈值：灰度跳变至少多大才算边，缺省 20
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);  // 20261031 ZJH 量程 1–255，收进阈值
        // 20261031 ZJH 边极性：只认暗到亮、只认亮到暗，或两种都认，缺省全部
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20261031 ZJH 下拉框显示的三个中文选项
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        // 20261031 ZJH 与上面逐项对应的 HALCON 取值
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        v.push_back(tr);  // 20261031 ZJH 收进边极性
        // 20261031 ZJH 拟合分数下限：低于它就当没找到椭圆，缺省 0.5
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);  // 20261031 ZJH 量程 0–1，收进分数下限
        // 20261031 ZJH 输入图键（专家级）：读哪个上游节点的哪张图，缺省图像源的原图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        // 20261031 ZJH 平滑 σ（专家级）：提边前沿剖面高斯平滑的尺度，缺省 1.0
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;  // 20261031 ZJH 量程 0.4–20，界面显示一位小数
        // 20261031 ZJH 提示：σ 与量测半长的约束（跨键校验在 fromSet 里）
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×量测半长，否则一条边都量不到");
        v.push_back(sg);  // 20261031 ZJH 收进平滑 σ
        // 20261031 ZJH RANSAC 距离阈值（专家级）：边点离拟合椭圆多远以内算内点，缺省 3.5 px
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5);
        dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1; v.push_back(dt);  // 20261031 ZJH 量程 0.1–100、一位小数，收进
        // 20261031 ZJH 随机种子（专家级）：RANSAC 取样用的种子，缺省 42
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42);
        rs.varMin = 0; rs.varMax = 1000000;  // 20261031 ZJH 量程 0–1000000，0 表示按当前时间做种
        // 20261031 ZJH 提示复现性，然后收进随机种子
        rs.strTip = QStringLiteral("固定后同参数复算结果逐位一致；填 0 用当前时间做种，结果不可复现"); v.push_back(rs);
        // 20261031 ZJH 插值（专家级）：扇区取样时的插值方式，缺省双线性
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉框的三个中文选项
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 逐项对应的 HALCON 插值名
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20261031 ZJH 提示：为什么缺省用双线性
        ip.strTip = QStringLiteral("扇区沿椭圆周排布，取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);  // 20261031 ZJH 收进插值

        // 20261031 ZJH 判定上下限的构造糖：判定档、双精度、量程放开到 ±1e9（缺省取哨兵即不限）
        auto judge = [](const char* szKey, const char* szLabel, double dDef, const char* szSuffix) {
            // 20261031 ZJH 建一条判定组的双精度规格，缺省值由调用方给
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szSuffix);   // 20260930 ZJH P6g 前置修复：按 UTF-8 转
            return s;  // 20261031 ZJH 返回填好的判定规格
        };
        v.push_back(judge("radius1Min", "长半轴下限", -1e9, "px"));  // 20261031 ZJH 长半轴下限，缺省 −1e9 即不限
        v.push_back(judge("radius1Max", "长半轴上限", 1e9, "px"));   // 20261031 ZJH 长半轴上限，缺省 1e9 即不限
        v.push_back(judge("radius2Min", "短半轴下限", -1e9, "px"));  // 20261031 ZJH 短半轴下限，缺省不限
        v.push_back(judge("radius2Max", "短半轴上限", 1e9, "px"));   // 20261031 ZJH 短半轴上限，缺省不限
        // 20260913 ZJH 圆度比 = 短半轴 / 长半轴，恒在 (0, 1]，正圆是 1。
        // **这一条才是椭圆节点的主判据**：尺寸还在公差里但零件不圆了（冲压回弹、注塑收缩、镜片装夹变形），
        // 只有这个比值照得出来。给下限 0.98 就是「允许 2% 的椭圆度」
        abi::ParamSpec rmin = judge("ratioMin", "圆度比下限", -1e9, "");
        // 20261031 ZJH 提示：圆度比的含义与下限怎么填
        rmin.strTip = QStringLiteral("短半轴 ÷ 长半轴，正圆为 1。尺寸合格但「不圆了」只有这一条判得出来——"
                                     "填 0.98 就是允许 2% 椭圆度");
        v.push_back(rmin);  // 20261031 ZJH 收进圆度比下限
        v.push_back(judge("ratioMax", "圆度比上限", 1e9, ""));  // 20261031 ZJH 圆度比上限，缺省不限（比值无单位）
        return v;           // 20261031 ZJH 建好的规格表交给静态变量
    }();
    return s_vecSpecs;      // 20261031 ZJH 返回同一份静态表
}

// 20261031 ZJH 收一组参数：先按规格校验钳位，再做跨键校验，全过了才写进成员。返回假时 pErr 带原因、成员一个都没改
bool FindEllipseParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位修正
    if (!validateParams(specs(), c, pErr, "FindEllipse")) return false;  // 20261031 ZJH 按规格校验：越界钳位并落日志，枚举值不认就拒绝
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();   // 20261031 ZJH 平滑 σ，下面与量测半长一起校验
    // 20261031 ZJH σ 超过量测半长的一半：HALCON 一条边都量不到，直接拒绝
    if (dSigma > 0.5 * dLen1) {
        // 20261031 ZJH 文案带上当前 σ 与半长，方便现场改
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    const QVariantMap mapRoi = c.value(QStringLiteral("ellipseRoi")).toMap();  // 20261031 ZJH 椭圆区域的 JSON 对象（中心、角度、两个半轴）
    const double dR1 = mapRoi.value(QStringLiteral("len1")).toDouble();        // 20261031 ZJH 长半轴
    const double dR2 = mapRoi.value(QStringLiteral("len2")).toDouble();        // 20261031 ZJH 短半轴
    // 校验：两个半轴都要为正，否则 HALCON 直接抛异常、整个节点记 Failed（故障色），
    // 而这其实只是参数填错——在这里拦住，现场当场就能改回来
    if (!(dR1 > 0.0) || !(dR2 > 0.0)) {
        // 20261031 ZJH 文案报出当前两个半轴
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "椭圆半轴必须为正（当前 len1=%1、len2=%2）").arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    // 校验：HALCON 约定 Radius1 ≥ Radius2（长半轴在前）。填反了 HALCON 不报错，
    // 但拟合出来的 Phi 会相差 90°，下游拿角度做位置修正时会整整歪一个直角——比报错更难查
    if (dR2 > dR1) {
        // 20261031 ZJH 文案点名填反了拟合角度会差 90°
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "长半轴须不小于短半轴（当前 len1=%1 < len2=%2）：填反了拟合角度会差 90°")
                              .arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 全部校验通过，开始写成员：输入图键
    m_roi.dRow = mapRoi.value(QStringLiteral("row")).toDouble();       // 20261031 ZJH 椭圆中心行
    m_roi.dCol = mapRoi.value(QStringLiteral("col")).toDouble();       // 20261031 ZJH 椭圆中心列
    m_roi.dPhi = mapRoi.value(QStringLiteral("phi")).toDouble();       // 20261031 ZJH 长半轴方向角（弧度）
    m_roi.dRadius1 = dR1;  // 20261031 ZJH 长半轴（上面已校验）
    m_roi.dRadius2 = dR2;  // 20261031 ZJH 短半轴
    m_dLen1 = dLen1;       // 20261031 ZJH 量测半长
    m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();  // 20261031 ZJH 量测半宽
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();  // 20261031 ZJH 量测点数
    m_dSigma = dSigma;     // 20261031 ZJH 平滑 σ
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();   // 20261031 ZJH 边幅值阈值
    m_strTransition = c.value(QStringLiteral("transition")).toString();  // 20261031 ZJH 边极性
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();        // 20261031 ZJH 拟合分数下限
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();  // 20261031 ZJH RANSAC 距离阈值
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();                       // 20261031 ZJH 随机种子
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();        // 20261031 ZJH 插值方式
    m_dRadius1Min = c.value(QStringLiteral("radius1Min")).toDouble();                // 20261031 ZJH 长半轴下限
    m_dRadius1Max = c.value(QStringLiteral("radius1Max")).toDouble();                // 20261031 ZJH 长半轴上限
    m_dRadius2Min = c.value(QStringLiteral("radius2Min")).toDouble();                // 20261031 ZJH 短半轴下限
    m_dRadius2Max = c.value(QStringLiteral("radius2Max")).toDouble();                // 20261031 ZJH 短半轴上限
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();                    // 20261031 ZJH 圆度比下限
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();                    // 20261031 ZJH 圆度比上限
    return true;  // 20261031 ZJH 参数已全部生效
}

// 20261031 ZJH 参数写进方案 JSON：键名与规格表一致，漏写一项则存盘再打开就退回缺省
void FindEllipseParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    QJsonObject roi;  // 20261031 ZJH 椭圆区域单独成一个子对象
    roi.insert(QStringLiteral("row"), m_roi.dRow);          // 20261031 ZJH 中心行
    roi.insert(QStringLiteral("col"), m_roi.dCol);          // 20261031 ZJH 中心列
    roi.insert(QStringLiteral("phi"), m_roi.dPhi);          // 20261031 ZJH 方向角（弧度）
    roi.insert(QStringLiteral("len1"), m_roi.dRadius1);     // 20261031 ZJH 长半轴存成 len1，与 ROI 编辑器同名
    roi.insert(QStringLiteral("len2"), m_roi.dRadius2);     // 20261031 ZJH 短半轴存成 len2
    o.insert(QStringLiteral("ellipseRoi"), roi);            // 20261031 ZJH 挂到椭圆区域键下
    o.insert(QStringLiteral("measureLength1"), m_dLen1);    // 20261031 ZJH 量测半长
    o.insert(QStringLiteral("measureLength2"), m_dLen2);    // 20261031 ZJH 量测半宽
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures);  // 20261031 ZJH 量测点数
    o.insert(QStringLiteral("sigma"), m_dSigma);              // 20261031 ZJH 平滑 σ
    o.insert(QStringLiteral("threshold"), m_dThreshold);      // 20261031 ZJH 边幅值阈值
    o.insert(QStringLiteral("transition"), m_strTransition);  // 20261031 ZJH 边极性
    o.insert(QStringLiteral("minScore"), m_dMinScore);        // 20261031 ZJH 拟合分数下限
    o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold);  // 20261031 ZJH RANSAC 距离阈值
    o.insert(QStringLiteral("randSeed"), m_nRandSeed);                    // 20261031 ZJH 随机种子
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);        // 20261031 ZJH 插值方式
    o.insert(QStringLiteral("radius1Min"), m_dRadius1Min);                // 20261031 ZJH 长半轴下限
    o.insert(QStringLiteral("radius1Max"), m_dRadius1Max);                // 20261031 ZJH 长半轴上限
    o.insert(QStringLiteral("radius2Min"), m_dRadius2Min);                // 20261031 ZJH 短半轴下限
    o.insert(QStringLiteral("radius2Max"), m_dRadius2Max);                // 20261031 ZJH 短半轴上限
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);                    // 20261031 ZJH 圆度比下限
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);                    // 20261031 ZJH 圆度比上限
}

// 20261031 ZJH 读盘：JSON 转成参数集走同一套校验，校验不过就保持原值（原因丢弃）
void FindEllipseParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
