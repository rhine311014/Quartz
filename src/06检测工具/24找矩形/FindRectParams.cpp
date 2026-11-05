#include "FindRectParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 找矩形的参数规格表：界面按它渲染属性面板，宿主按它校验与钳位
const QVector<abi::ParamSpec>& FindRectParams::specs() {
    // 20261031 ZJH 函数内静态表：首次调用时由下面的 lambda 建好一次，之后一直复用
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名，让下面的表写得短些
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收各项规格
        // 20261031 ZJH 矩形区域：期望矩形的位置与大小，缺省中心 (200, 200)、半边长 80 / 50
        abi::ParamSpec roi = spec("rectRoi", "矩形区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 80.0}, {"len2", 50.0}});
        roi.lstEnumText = {QStringLiteral("rect2")};  // 20261031 ZJH ROI 形状定为旋转矩形
        // 20261031 ZJH 悬停提示：框的含义，以及框的角度兼作角度判定的参考角
        roi.strTip = QStringLiteral("相对基准坐标系的期望矩形：phi 为弧度，len1 = 沿 phi 的半边长、len2 = 垂直方向半边长。"
                                    "**这个框的角度同时也是角度判定的参考角**——示教时摆正它就够了");
        v.push_back(roi);  // 20261031 ZJH 收进矩形区域
        // 20261031 ZJH 量测半长：每个扇区垂直于边的搜索半长，缺省 20 px
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0);
        l1.varMin = 2.0; l1.varMax = 500.0;  // 20261031 ZJH 量程 2–500 px（与边长的跨键约束在 fromSet 里拦）
        // 20261031 ZJH 提示：要罩得住偏差，又不能大到扫进别的边（上限是短边长的一半）
        l1.strTip = QStringLiteral("每个扇区垂直于边的搜索半长：期望矩形与真实边可能差多少，这个数就要罩得住；"
                                   "但别大到把相邻那条边也扫进来（上限是短边长的一半）");
        v.push_back(l1);                     // 20261031 ZJH 收进量测半长
        // 20261031 ZJH 量测半宽：扇区沿边方向的半宽，缺省 5 px
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0);
        l2.varMin = 1.0; l2.varMax = 100.0;  // 20261031 ZJH 量程 1–100 px
        // 20261031 ZJH 提示：直边没有弧弦效应，半宽可以给大些抗噪
        l2.strTip = QStringLiteral("扇区沿边方向的半宽。矩形的边是直的，没有找圆那种弧弦效应，这个数可以放心给大一点抗噪");
        v.push_back(l2);                     // 20261031 ZJH 收进量测半宽
        // 20261031 ZJH 量测点数：四条边合计的扇区数，缺省 30
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;      // 20261031 ZJH 量程 5–360 个
        // 20261031 ZJH 提示：HALCON 按边长比例把扇区分到四条边
        nm.strTip = QStringLiteral("四条边**合计**的扇区数，HALCON 按边长比例分配；缺省 30 相当于每条边 7–8 个");
        v.push_back(nm);                     // 20261031 ZJH 收进量测点数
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
        // 20261031 ZJH 拟合分数下限：低于它就当没找到矩形，缺省 0.5
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);  // 20261031 ZJH 量程 0–1，收进分数下限
        // 20261031 ZJH 输入图键（专家级）：读哪个上游节点的哪张图，缺省图像源的原图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        // 20261031 ZJH 平滑 σ（专家级）：提边前沿剖面高斯平滑的尺度，缺省 1.0
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;  // 20261031 ZJH 量程 0.4–20，界面显示一位小数
        // 20261031 ZJH 提示 σ 与量测半长的约束，然后收进平滑 σ
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×量测半长，否则一条边都量不到"); v.push_back(sg);
        // 20261031 ZJH RANSAC 距离阈值（专家级）：边点离拟合矩形多远以内算内点，缺省 3.5 px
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

        // 20261031 ZJH 判定上下限的构造糖：判定档、双精度、单位 px
        auto judge = [](const char* szKey, const char* szLabel, double dDef) {
            // 20261031 ZJH 建一条判定组的双精度规格，缺省值由调用方给
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            // 20261031 ZJH 量程放开到 ±1e9（缺省取哨兵即不限），三位小数，单位 px
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QStringLiteral("px");
            return s;  // 20261031 ZJH 返回填好的判定规格
        };
        abi::ParamSpec wmin = judge("widthMin", "边长1下限", -1e9);  // 20261031 ZJH 边长1下限，缺省不限
        // 20261031 ZJH 提示：边长1 绑在 ROI 角度方向上，不是较长的那条
        wmin.strTip = QStringLiteral("「边长1」是**沿 ROI 角度方向**的那条边（= 2×len1），不是「较长的那条」——"
                                     "谁长谁短由零件决定，绑在方向上才能在零件转过来时仍然对应同一条边");
        v.push_back(wmin);  // 20261031 ZJH 收进边长1下限
        v.push_back(judge("widthMax", "边长1上限", 1e9));  // 20261031 ZJH 边长1上限，缺省不限
        v.push_back(judge("heightMin", "边长2下限", -1e9));  // 20261031 ZJH 边长2下限，缺省不限
        v.push_back(judge("heightMax", "边长2上限", 1e9));   // 20261031 ZJH 边长2上限，缺省不限
        // 20260913 ZJH 角度只给容差、不给上下限：角度是循环量，线性窗口在 ±90° 环绕点必然留盲区，
        // 裁定见 ToolHelpers.h 的 angularDiffDeg 注释。参考角就是 ROI 自身的角度，不另设参数
        abi::ParamSpec at = spec("angleTol", "角度容差", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程 ±1e9、三位小数、单位度
        at.varMin = -1e9; at.varMax = 1e9; at.nDecimals = 3; at.strSuffix = QStringLiteral("°");
        // 20261031 ZJH 提示：容差的含义与为什么不给上下限
        at.strTip = QStringLiteral("量到的角度相对 ROI 角度允许偏多少度，1e9 = 不判。"
                                   "只给容差不给上下限是有意的：角度是循环量，上下限窗口在 ±90° 处必然留盲区");
        v.push_back(at);  // 20261031 ZJH 收进角度容差
        return v;         // 20261031 ZJH 建好的规格表交给静态变量
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回同一份静态表
}

// 20261031 ZJH 收一组参数：先按规格校验钳位，再做跨键校验，全过了才写进成员。返回假时 pErr 带原因、成员一个都没改
bool FindRectParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位修正
    if (!validateParams(specs(), c, pErr, "FindRect")) return false;  // 20261031 ZJH 按规格校验：越界钳位并落日志，枚举值不认就拒绝
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();  // 20261031 ZJH 平滑 σ，下面与量测半长一起校验
    // 20261031 ZJH σ 超过量测半长的一半：HALCON 一条边都量不到，直接拒绝
    if (dSigma > 0.5 * dLen1) {
        // 20261031 ZJH 文案带上当前 σ 与半长，方便现场改
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    const QVariantMap mapRoi = c.value(QStringLiteral("rectRoi")).toMap();  // 20261031 ZJH 矩形区域的 JSON 对象（中心、角度、两个半边长）
    const double dHalf1 = mapRoi.value(QStringLiteral("len1")).toDouble();  // 20261031 ZJH 沿 ROI 角度方向的半边长
    const double dHalf2 = mapRoi.value(QStringLiteral("len2")).toDouble();  // 20261031 ZJH 垂直方向的半边长
    // 20261031 ZJH 两个半边长都要为正，否则 HALCON 会直接抛异常
    if (!(dHalf1 > 0.0) || !(dHalf2 > 0.0)) {
        // 20261031 ZJH 文案报出当前两个半边长
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "矩形半边长必须为正（当前 len1=%1、len2=%2）").arg(dHalf1, 0, 'f', 2).arg(dHalf2, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    // 20260913 ZJH 搜索半长不得超过较短那条边的一半：超了每个扇区就会扫到**对面**那条边，
    // HALCON 不报错，只是把对边的点也当成本边的内点，拟合出来的矩形会莫名其妙地小一圈或歪掉。
    // 这是本节点最容易踩、又最难从结果上看出来的一个坑，在参数层直接拦住
    const double dHalfMin = std::min(dHalf1, dHalf2);
    // 20261031 ZJH 量测半长超过较短边的一半：拒绝
    if (dLen1 > dHalfMin) {
        // 20261031 ZJH 文案点名后果：扇区扫到对面的边，拟合会歪
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "量测半长 %1 超过较短边的一半（%2）：扇区会扫到对面那条边，拟合结果会莫名歪掉")
                              .arg(dLen1, 0, 'f', 2).arg(dHalfMin, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 全部校验通过，开始写成员：输入图键
    m_roi.dRow = mapRoi.value(QStringLiteral("row")).toDouble();       // 20261031 ZJH 矩形中心行
    m_roi.dCol = mapRoi.value(QStringLiteral("col")).toDouble();       // 20261031 ZJH 矩形中心列
    m_roi.dPhi = mapRoi.value(QStringLiteral("phi")).toDouble();       // 20261031 ZJH 矩形方向角（弧度），也是角度判定的参考角
    m_roi.dLen1 = dHalf1;  // 20261031 ZJH 沿方向角的半边长
    m_roi.dLen2 = dHalf2;  // 20261031 ZJH 垂直方向的半边长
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
    m_dWidthMin = c.value(QStringLiteral("widthMin")).toDouble();                    // 20261031 ZJH 边长1下限
    m_dWidthMax = c.value(QStringLiteral("widthMax")).toDouble();                    // 20261031 ZJH 边长1上限
    m_dHeightMin = c.value(QStringLiteral("heightMin")).toDouble();                  // 20261031 ZJH 边长2下限
    m_dHeightMax = c.value(QStringLiteral("heightMax")).toDouble();                  // 20261031 ZJH 边长2上限
    m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();                    // 20261031 ZJH 角度容差
    return true;  // 20261031 ZJH 参数已全部生效
}

// 20261031 ZJH 参数写进方案 JSON：键名与规格表一致，漏写一项则存盘再打开就退回缺省
void FindRectParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    QJsonObject roi;  // 20261031 ZJH 矩形区域单独成一个子对象
    roi.insert(QStringLiteral("row"), m_roi.dRow);          // 20261031 ZJH 中心行
    roi.insert(QStringLiteral("col"), m_roi.dCol);          // 20261031 ZJH 中心列
    roi.insert(QStringLiteral("phi"), m_roi.dPhi);          // 20261031 ZJH 方向角（弧度）
    roi.insert(QStringLiteral("len1"), m_roi.dLen1);        // 20261031 ZJH 沿方向角的半边长
    roi.insert(QStringLiteral("len2"), m_roi.dLen2);        // 20261031 ZJH 垂直方向的半边长
    o.insert(QStringLiteral("rectRoi"), roi);               // 20261031 ZJH 挂到矩形区域键下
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
    o.insert(QStringLiteral("widthMin"), m_dWidthMin);                    // 20261031 ZJH 边长1下限
    o.insert(QStringLiteral("widthMax"), m_dWidthMax);                    // 20261031 ZJH 边长1上限
    o.insert(QStringLiteral("heightMin"), m_dHeightMin);                  // 20261031 ZJH 边长2下限
    o.insert(QStringLiteral("heightMax"), m_dHeightMax);                  // 20261031 ZJH 边长2上限
    o.insert(QStringLiteral("angleTol"), m_dAngleTol);                    // 20261031 ZJH 角度容差
}

// 20261031 ZJH 读盘：JSON 转成参数集走同一套校验，校验不过就保持原值（原因丢弃）
void FindRectParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
