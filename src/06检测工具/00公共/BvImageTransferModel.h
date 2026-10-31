#pragma once
// 20261007 ZJH 对位 P2-4b 评审 Minor 6：BetterVision 位置级取图变换的**参数与几何**（只用 QtCore，不碰 HALCON）。
// 规格：docs/reference/bettervision/04 §3.3、10 章 S-RT-03（P2-4b 订正）、09 §9.10 J 类；差异登记表「P2-4b 取图变换」节与「P2-4b 评审修正」节。
//
// 从 BvImageTransfer.h 拆出来：组合根（10应用：AlignImport 把 CamDisp 写成节点参数、BvTemplateWiring 读节点参数）对 06检测工具/00公共
// 这条包含路径的约定是「header-only、只用 QtCore」——原来 AlignImport.cpp 包含 BvImageTransfer.h，把 HalconCpp.h 一并带进了组合根。
// 这里放：枚举与取值表、BV 原值 → 枚举、节点参数 ↔ 变换（transferToParams / transferFromParams）、D4 分解、图幅、点的正逆映射、
// 实际生效的结构元。HALCON 图像函数（旋转镜像、Bayer、形态学、整条管线）与叠加回映留在 BvImageTransfer.h（插件与用例包含它，它包含本文件）。
// 源码规则（TestSourceRules「组合根只包含 06/00公共 里不带 HALCON 的头」）钉住：组合根只许包含本文件，例外逐条列。
//
// 几何约定（与 BvRoughModel.h 同一套）：x = HALCON 列、y = HALCON 行，像素中心在整数坐标上。
// BV 90° = 图像**逆时针**转 90°：旋转后像素 (X, Y) = 原图像素 (W−1−Y, X)（vsDisplayModule.cpp:477-489 / 581-594 手写版，
// sfRotateMirror2 闭源、方向与手写版一致）。于是原图上 (x, y) 的点落到：
//   0°：(x, y)，图幅 W×H；   90°：(y, W−1−x)，图幅 H×W；   180°：(W−1−x, H−1−y)，图幅 W×H；   270°：(H−1−y, x)，图幅 H×W；
// 然后镜像在**旋转后**的图幅 W′×H′ 上：水平 x → W′−1−x、垂直 y → H′−1−y、双向两者都做。
// （GetProcessPt 的 (y, W−x) 是像素边缘口径、且全工程无调用方——像素中心口径下等于上式，见 R-117。）
#include <QPointF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <algorithm>   // 20261007 ZJH std::clamp（自定义核宽高钳进范围）
#include <utility>     // 20261007 ZJH std::swap

namespace quartz::tools::bv {

// ============================================================================
// 20261007 ZJH 一、参数（枚举数值一律与 BV 原值相同，导入直接对应）
// ============================================================================

// 20261007 ZJH 旋转 = BV RotateType / CamDisp<k>.R：0/1/2/3 → 0°/90°/180°/270°（逆时针），其它值 BV 按 0°（B:29928-29956）
enum class BvRotation { R0 = 0, R90 = 1, R180 = 2, R270 = 3 };
// 20261007 ZJH 镜像 = BV MirrorType（svDef.h:253-259）：无 / 水平 / 垂直 / 水平垂直
enum class BvMirror { None = 0, H = 1, V = 2, HV = 3 };
// 20261007 ZJH Bayer 排列 = BV epBayerType（vpImage.h:19-25，1..4，0 = 不解）。名字 = 首行前两个像素（GenICam BayerRG8 = 首行 R G）
enum class BvBayer { None = 0, RG = 1, GB = 2, GR = 3, BG = 4 };
// 20261007 ZJH 形态学类型 = BV ImgPreProcessParam::m_eMorphType 的**代码**编号（vsDisplayModule.cpp:236-262：0 腐蚀、1 膨胀…7 中值；
// vsVisionAlignDef.h:631 的注释写反了，以代码为准，ui-search-04.md §4）
enum class BvMorphType { Erode = 0, Dilate = 1, Open = 2, Close = 3, WhiteTophat = 4, BlackTophat = 5, Gradient = 6, Median = 7 };
// 20261007 ZJH 结构元 = BV m_eMorphStructType（svDef.h:242-250）：0 1×3 横线、1 竖线、2 45° 对角线、3 135° 对角线、4 3×3 菱形、5 3×3 正方形、6 自定义 W×H
enum class BvMorphStruct { HLine = 0, VLine = 1, Diag45 = 2, Diag135 = 3, Diamond = 4, Square = 5, Custom = 6 };

inline constexpr int kBvCoreSizeMin = 1;     // 20261007 ZJH 自定义核宽高下限（BV 界面 :160 / :196）
inline constexpr int kBvCoreSizeMax = 999;   // 20261007 ZJH 自定义核宽高上限（BV 无上限；Quartz 给一个防误填的界，导入越界点名）

// 20261007 ZJH 一个位置的取图变换参数（= BV CamDisp<k> 的 R / MH / MV / UsePreProcessParam / MorphType / MorphStructType / CustomCore* + 相机的 Bayer）
struct BvImageTransfer {
    BvRotation    rotation = BvRotation::R0;           // 20261007 ZJH 旋转
    BvMirror      mirror = BvMirror::None;             // 20261007 ZJH 镜像
    BvBayer       bayer = BvBayer::None;               // 20261007 ZJH Bayer 排列（BV 按相机像素格式自动定；Quartz 由节点参数给）
    bool          bPreProcess = false;                 // 20261007 ZJH 形态学预处理开关（UsePreProcessParam）
    BvMorphType   morphType = BvMorphType::Erode;      // 20261007 ZJH 形态学类型（缺省 0 = 腐蚀，BV 结构缺省）
    BvMorphStruct morphStruct = BvMorphStruct::HLine;  // 20261007 ZJH 结构元（缺省 0 = 横线）
    int           nCoreWidth = 1;                      // 20261007 ZJH 自定义核宽（缺省 1）
    int           nCoreHeight = 1;                     // 20261007 ZJH 自定义核高（缺省 1）
    // 20261007 ZJH 几何部分是不是恒等（不旋转、不镜像）：叠加回映与坐标换算可整段跳过
    bool geometryIdentity() const { return rotation == BvRotation::R0 && mirror == BvMirror::None; }
};

// 20261007 ZJH BV CamDisp<k>.R（整数）→ 旋转：0..3 原样，其它值按 0°（B:29928-29956 的 switch default，照抄、不算差异）
inline BvRotation rotationFromBv(int nR) {
    switch (nR) {                      // 20261031 ZJH 按 BV 的整数旋转码分派
    case 1: return BvRotation::R90;    // 20261007 ZJH 90°
    case 2: return BvRotation::R180;   // 20261007 ZJH 180°
    case 3: return BvRotation::R270;   // 20261007 ZJH 270°
    default: break;                    // 20261007 ZJH 0 与其它值：往下按 0°
    }
    return BvRotation::R0;             // 20261007 ZJH 0°
}

// 20261007 ZJH BV CamDisp<k>.MH / MV（BOOL，非 0 即真）→ 镜像：两个都开 = 双向；只开垂直 = 垂直；只开水平 = 水平；都关 = 不镜像（B:29963-29983）。
// 两个布尔只能组合出 0..3，BV 的「非法镜像值」在生产路径上走不到（构造缺省 −1 在初始化循环开头就被 SetMirrorType() 改成 0，R-117）
inline BvMirror mirrorFromBv(bool bHoriz, bool bVert) {
    if (bHoriz && bVert) return BvMirror::HV;   // 20261007 ZJH 双向
    if (bVert) return BvMirror::V;              // 20261007 ZJH 只垂直
    if (bHoriz) return BvMirror::H;             // 20261007 ZJH 只水平
    return BvMirror::None;                      // 20261007 ZJH 不镜像
}

// 20261007 ZJH 节点参数（BV 粗定位节点的节点级键）的取值表：下标 = 上面各枚举的数值。参数规格、参数解析、导入三处共用这一份，不会各写各的
inline const QStringList& rotationParamValues() {
    static const QStringList s_lst{QStringLiteral("0"), QStringLiteral("90"), QStringLiteral("180"), QStringLiteral("270")};   // 20261007 ZJH 旋转
    return s_lst;   // 20261007 ZJH 交回
}
// 20261031 ZJH 镜像参数的取值表，下标对应 BvMirror 的数值
inline const QStringList& mirrorParamValues() {
    static const QStringList s_lst{QStringLiteral("none"), QStringLiteral("h"), QStringLiteral("v"), QStringLiteral("hv")};   // 20261007 ZJH 镜像
    return s_lst;   // 20261007 ZJH 交回
}
// 20261031 ZJH Bayer 参数的取值表，下标对应 BvBayer 的数值
inline const QStringList& bayerParamValues() {
    static const QStringList s_lst{QStringLiteral("none"), QStringLiteral("rg"), QStringLiteral("gb"), QStringLiteral("gr"), QStringLiteral("bg")};   // 20261007 ZJH Bayer
    return s_lst;   // 20261007 ZJH 交回
}
// 20261031 ZJH 形态学类型的取值表，下标对应 BvMorphType 的数值
inline const QStringList& morphTypeParamValues() {
    // 20261031 ZJH 八种类型的键名，次序与枚举 0..7 一一对应
    static const QStringList s_lst{QStringLiteral("erode"), QStringLiteral("dilate"), QStringLiteral("open"), QStringLiteral("close"),
                                   QStringLiteral("whiteTophat"), QStringLiteral("blackTophat"), QStringLiteral("gradient"), QStringLiteral("median")};   // 20261007 ZJH 形态学类型
    return s_lst;   // 20261007 ZJH 交回
}
// 20261031 ZJH 结构元的取值表，下标对应 BvMorphStruct 的数值
inline const QStringList& morphStructParamValues() {
    // 20261031 ZJH 七种结构元的键名，次序与枚举 0..6 一一对应
    static const QStringList s_lst{QStringLiteral("hline"), QStringLiteral("vline"), QStringLiteral("diag45"), QStringLiteral("diag135"),
                                   QStringLiteral("diamond"), QStringLiteral("square"), QStringLiteral("custom")};   // 20261007 ZJH 结构元
    return s_lst;   // 20261007 ZJH 交回
}

// 20261007 ZJH 取值表里的下标（查不到按 0：参数已按规格校过，不会查不到；没校过的按表首项 = 不变换）
inline int paramIndexOf(const QStringList& lstValues, const QString& strValue) {
    const qsizetype n = lstValues.indexOf(strValue);   // 20261007 ZJH 下标
    return n < 0 ? 0 : static_cast<int>(n);             // 20261007 ZJH 交回（表很短，收窄安全）
}

// 20261007 ZJH 变换 → 节点级参数（8 个键；导入写进位置工位里每个定位节点）
inline QVariantMap transferToParams(const BvImageTransfer& t) {
    QVariantMap m;                                                                                           // 20261007 ZJH 输出
    m.insert(QStringLiteral("rotation"), rotationParamValues().at(static_cast<int>(t.rotation)));            // 20261007 ZJH 旋转
    m.insert(QStringLiteral("mirror"), mirrorParamValues().at(static_cast<int>(t.mirror)));                  // 20261007 ZJH 镜像
    m.insert(QStringLiteral("bayer"), bayerParamValues().at(static_cast<int>(t.bayer)));                     // 20261007 ZJH Bayer
    m.insert(QStringLiteral("preProcess"), t.bPreProcess);                                                   // 20261007 ZJH 预处理开关
    m.insert(QStringLiteral("morphType"), morphTypeParamValues().at(static_cast<int>(t.morphType)));         // 20261007 ZJH 形态学类型
    m.insert(QStringLiteral("morphStruct"), morphStructParamValues().at(static_cast<int>(t.morphStruct)));   // 20261007 ZJH 结构元
    m.insert(QStringLiteral("customCoreWidth"), t.nCoreWidth);                                               // 20261007 ZJH 自定义核宽
    m.insert(QStringLiteral("customCoreHeight"), t.nCoreHeight);                                             // 20261007 ZJH 自定义核高
    return m;                                                                                                // 20261007 ZJH 交回
}

// 20261007 ZJH 节点级参数 → 变换（transferToParams 的逆）。插件（校验过的参数）与组合根（P2-5a 读节点参数做调机态的工作图）共用这一份：
// 缺键 / 认不出的取值按表首项（= 不变换）；核宽高缺键按 1、钳进 [1, 999]（校验过的参数本来就在范围里，钳一下不改值）
inline BvImageTransfer transferFromParams(const QVariantMap& p) {
    BvImageTransfer t;                                                                     // 20261007 ZJH 输出（缺省不变换）
    t.rotation = static_cast<BvRotation>(paramIndexOf(rotationParamValues(), p.value(QStringLiteral("rotation")).toString()));            // 20261007 ZJH 0..3
    t.mirror = static_cast<BvMirror>(paramIndexOf(mirrorParamValues(), p.value(QStringLiteral("mirror")).toString()));                    // 20261007 ZJH 0..3
    t.bayer = static_cast<BvBayer>(paramIndexOf(bayerParamValues(), p.value(QStringLiteral("bayer")).toString()));                        // 20261007 ZJH 0..4
    t.bPreProcess = p.value(QStringLiteral("preProcess")).toBool();                                                                       // 20261007 ZJH 预处理开关
    t.morphType = static_cast<BvMorphType>(paramIndexOf(morphTypeParamValues(), p.value(QStringLiteral("morphType")).toString()));        // 20261007 ZJH 0..7
    t.morphStruct = static_cast<BvMorphStruct>(paramIndexOf(morphStructParamValues(), p.value(QStringLiteral("morphStruct")).toString()));   // 20261007 ZJH 0..6
    t.nCoreWidth = std::clamp(p.value(QStringLiteral("customCoreWidth"), 1).toInt(), kBvCoreSizeMin, kBvCoreSizeMax);     // 20261007 ZJH 自定义核宽
    t.nCoreHeight = std::clamp(p.value(QStringLiteral("customCoreHeight"), 1).toInt(), kBvCoreSizeMin, kBvCoreSizeMax);   // 20261007 ZJH 自定义核高
    return t;                                                                              // 20261007 ZJH 交回
}

// 20261007 ZJH 实际生效的结构元：BV 规则（vsDisplayModule.cpp:217-234）——自定义核（6）只对腐蚀 / 膨胀（类型 0 / 1）生效；
// 其余类型遇到 ≥6 一律退回横线。中值不看结构元（由调用方忽略）
inline BvMorphStruct effectiveMorphStruct(BvMorphType type, BvMorphStruct st) {
    if (st != BvMorphStruct::Custom) return st;                                         // 20261007 ZJH 非自定义：原样
    const bool bErodeDilate = type == BvMorphType::Erode || type == BvMorphType::Dilate;   // 20261007 ZJH 腐蚀 / 膨胀
    return bErodeDilate ? BvMorphStruct::Custom : BvMorphStruct::HLine;                 // 20261007 ZJH 其余退回横线
}

// ============================================================================
// 20261007 ZJH 二、几何：旋转 + 镜像 = 二面体群 D4 的一个元素，拆成「可选转置 → 可选上下翻 → 可选左右翻」
// ============================================================================

// 20261007 ZJH D4 分解：先转置（行列互换），再上下翻（行倒序），再左右翻（列倒序）。两种翻转可交换
struct BvD4 {
    bool bTranspose = false;   // 20261007 ZJH 转置
    bool bFlipRows = false;    // 20261007 ZJH 上下翻（y → H′−1−y）
    bool bFlipCols = false;    // 20261007 ZJH 左右翻（x → W′−1−x）
};

// 20261007 ZJH 旋转 + 镜像的分解：90° = 转置 + 上下翻；180° = 上下翻 + 左右翻；270° = 转置 + 左右翻；
// 镜像在旋转后的图上：水平镜像再切换一次左右翻、垂直镜像再切换一次上下翻
inline BvD4 d4Of(BvRotation rotation, BvMirror mirror) {
    BvD4 d;                                                                                   // 20261007 ZJH 输出
    d.bTranspose = rotation == BvRotation::R90 || rotation == BvRotation::R270;               // 20261007 ZJH 90 / 270 要转置
    d.bFlipRows = rotation == BvRotation::R90 || rotation == BvRotation::R180;                // 20261007 ZJH 90 / 180 上下翻
    d.bFlipCols = rotation == BvRotation::R180 || rotation == BvRotation::R270;               // 20261007 ZJH 180 / 270 左右翻
    if (mirror == BvMirror::V || mirror == BvMirror::HV) d.bFlipRows = !d.bFlipRows;          // 20261007 ZJH 垂直镜像：再上下翻一次
    if (mirror == BvMirror::H || mirror == BvMirror::HV) d.bFlipCols = !d.bFlipCols;          // 20261007 ZJH 水平镜像：再左右翻一次
    return d;                                                                                 // 20261007 ZJH 交回
}

// 20261007 ZJH 变换后的图幅：90 / 270 宽高互换
inline QSize transferredSize(const BvImageTransfer& t, int nSrcWidth, int nSrcHeight) {
    const bool bSwap = d4Of(t.rotation, t.mirror).bTranspose;                                 // 20261007 ZJH 要不要互换
    return bSwap ? QSize(nSrcHeight, nSrcWidth) : QSize(nSrcWidth, nSrcHeight);               // 20261007 ZJH 交回
}

// 20261007 ZJH 原图（W×H）上的点 → 变换后图像上的点（像素中心口径，见文件头的公式）
inline QPointF transferPoint(const BvImageTransfer& t, int nSrcWidth, int nSrcHeight, const QPointF& pt) {
    const BvD4 d = d4Of(t.rotation, t.mirror);   // 20261007 ZJH 分解
    double dX = pt.x();                          // 20261007 ZJH 工作坐标 x
    double dY = pt.y();                          // 20261007 ZJH 工作坐标 y
    int nW = nSrcWidth;                          // 20261007 ZJH 当前图幅宽
    int nH = nSrcHeight;                         // 20261007 ZJH 当前图幅高
    // 20261007 ZJH 转置：坐标与图幅都互换
    if (d.bTranspose) {
        std::swap(dX, dY);                       // 20261007 ZJH (x, y) → (y, x)
        std::swap(nW, nH);                       // 20261007 ZJH 图幅互换
    }
    if (d.bFlipRows) dY = static_cast<double>(nH - 1) - dY;   // 20261007 ZJH 上下翻
    if (d.bFlipCols) dX = static_cast<double>(nW - 1) - dX;   // 20261007 ZJH 左右翻
    return QPointF(dX, dY);                      // 20261007 ZJH 交回
}

// 20261007 ZJH 变换后图像上的点 → 原图（W×H 是**原图**图幅）上的点：transferPoint 的逆（叠加回映、P2-5 的界面框选换算用）
inline QPointF untransferPoint(const BvImageTransfer& t, int nSrcWidth, int nSrcHeight, const QPointF& pt) {
    const BvD4 d = d4Of(t.rotation, t.mirror);                    // 20261007 ZJH 分解
    const QSize sz = transferredSize(t, nSrcWidth, nSrcHeight);   // 20261007 ZJH 变换后的图幅
    double dX = pt.x();                                           // 20261007 ZJH 工作坐标 x
    double dY = pt.y();                                           // 20261007 ZJH 工作坐标 y
    // 20261007 ZJH 倒着撤：先撤左右翻、上下翻（在变换后的图幅上），再撤转置
    if (d.bFlipCols) dX = static_cast<double>(sz.width() - 1) - dX;    // 20261007 ZJH 撤左右翻
    if (d.bFlipRows) dY = static_cast<double>(sz.height() - 1) - dY;   // 20261007 ZJH 撤上下翻
    if (d.bTranspose) std::swap(dX, dY);                               // 20261007 ZJH 撤转置
    return QPointF(dX, dY);                                            // 20261007 ZJH 交回
}

}   // namespace quartz::tools::bv
