#pragma once
// 20261007 ZJH 对位 P2-4b：BetterVision 位置级取图变换（每位置一个 vcDisplayModule，m_vImageTransfer[pos]）的复刻。
// 规格：docs/reference/bettervision/04 §3.3、10 章 S-RT-03（P2-4b 订正）、09 §9.10 J 类；差异登记表「P2-4b 取图变换」节。
//
// 管线顺序按 BV 源码（vsDisplayModule.cpp:162-266，灰度 / cpImage 通道，差异登记表 R-117 裁定）：
//   ① 软件 Gamma（BV 就地改写源图，:174-177）→ ② Bayer 去马赛克成 RGB24（只在相机像素格式是 Bayer 时，:179-194）
//   → ③ 旋转 + 镜像（sfRotateMirror2：先旋转、后在旋转后的尺寸上镜像，:196-205）→ ④ 形态学预处理（只对 8 位单通道，:208-264）。
// 原规格写的「旋转 → 镜像 → Bayer → Gamma → 预处理」与源码不符：Bayer 相位与旋转不可交换（转了再解 Bayer 相位就错了），
// Gamma 与形态学的顶帽 / 梯度不可交换——所以顺序必须照源码。
//
// 几何约定（与 BvRoughModel.h 同一套）：x = HALCON 列、y = HALCON 行，像素中心在整数坐标上。
// BV 90° = 图像**逆时针**转 90°：旋转后像素 (X, Y) = 原图像素 (W−1−Y, X)（vsDisplayModule.cpp:477-489 / 581-594 手写版，
// sfRotateMirror2 闭源、方向与手写版一致）。于是原图上 (x, y) 的点落到：
//   0°：(x, y)，图幅 W×H；   90°：(y, W−1−x)，图幅 H×W；   180°：(W−1−x, H−1−y)，图幅 W×H；   270°：(H−1−y, x)，图幅 H×W；
// 然后镜像在**旋转后**的图幅 W′×H′ 上：水平 x → W′−1−x、垂直 y → H′−1−y、双向两者都做。
// （GetProcessPt 的 (y, W−x) 是像素边缘口径、且全工程无调用方——像素中心口径下等于上式，见 R-117。）
//
// 只被插件（06检测工具/48粗定位）与用例包含；HALCON 头不进任何公共头
#include "BvRoughImage.h"   // 20261007 ZJH applySoftGamma（① 软件 Gamma）
#include "Overlay.h"        // 20261007 ZJH abi::OverlayItem（叠加回映到原图坐标）
#include <HalconCpp.h>
#include <QCoreApplication>   // 20261007 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <QPointF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <utility>            // 20261007 ZJH std::swap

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
    switch (nR) {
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
inline const QStringList& mirrorParamValues() {
    static const QStringList s_lst{QStringLiteral("none"), QStringLiteral("h"), QStringLiteral("v"), QStringLiteral("hv")};   // 20261007 ZJH 镜像
    return s_lst;   // 20261007 ZJH 交回
}
inline const QStringList& bayerParamValues() {
    static const QStringList s_lst{QStringLiteral("none"), QStringLiteral("rg"), QStringLiteral("gb"), QStringLiteral("gr"), QStringLiteral("bg")};   // 20261007 ZJH Bayer
    return s_lst;   // 20261007 ZJH 交回
}
inline const QStringList& morphTypeParamValues() {
    static const QStringList s_lst{QStringLiteral("erode"), QStringLiteral("dilate"), QStringLiteral("open"), QStringLiteral("close"),
                                   QStringLiteral("whiteTophat"), QStringLiteral("blackTophat"), QStringLiteral("gradient"), QStringLiteral("median")};   // 20261007 ZJH 形态学类型
    return s_lst;   // 20261007 ZJH 交回
}
inline const QStringList& morphStructParamValues() {
    static const QStringList s_lst{QStringLiteral("hline"), QStringLiteral("vline"), QStringLiteral("diag45"), QStringLiteral("diag135"),
                                   QStringLiteral("diamond"), QStringLiteral("square"), QStringLiteral("custom")};   // 20261007 ZJH 结构元
    return s_lst;   // 20261007 ZJH 交回
}

// 20261007 ZJH 取值表里的下标（查不到按 0：参数已按规格校过，不会查不到）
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

// 20261007 ZJH 叠加图元（变换后图像坐标）就地回映到原图坐标——abi::OverlayItem 的契约是「坐标是原图像素坐标」，
// 运行画面把它们画在相机原图上；数值标签的文字不改（写的是交给对位的变换后坐标，与 BV 一致）
inline void untransferOverlays(QVector<abi::OverlayItem>* pVec, const BvImageTransfer& t, int nSrcWidth, int nSrcHeight) {
    if (pVec == nullptr || t.geometryIdentity()) return;   // 20261007 ZJH 没有图元或几何恒等：不动
    // 20261007 ZJH 逐个图元
    for (abi::OverlayItem& it : *pVec) {
        // 20261007 ZJH 折线 / 矩形四角 / 文字锚点：逐点回映
        for (QPointF& p : it.pts) p = untransferPoint(t, nSrcWidth, nSrcHeight, p);
        // 20261007 ZJH 圆：圆心回映（半径不变：D4 保距）
        if (it.kind == abi::OverlayKind::Circle) {
            const QPointF c = untransferPoint(t, nSrcWidth, nSrcHeight, QPointF(it.dCol, it.dRow));   // 20261007 ZJH 圆心（x = 列、y = 行）
            it.dCol = c.x();                                                                          // 20261007 ZJH 列
            it.dRow = c.y();                                                                          // 20261007 ZJH 行
        }
    }
}

// ============================================================================
// 20261007 ZJH 三、图像（HALCON）。失败一律返回假并写原因（HALCON 异常不外抛），调用方记「定位失败」码 + BadInput
// ============================================================================

// 20261007 ZJH ③ 旋转 + 镜像：纯像素重排（mirror_image 的 diagonal / row / column，无插值、灰度逐字节保持），
// 等价于 BV sfRotateMirror2（vpRotateMirror.h:19，闭源；方向按手写版逆时针）。多通道逐通道同样重排
inline bool applyRotateMirror(const HalconCpp::HImage& hoIn, BvRotation rotation, BvMirror mirror, HalconCpp::HImage* pOut, QString* pErr) {
    const BvD4 d = d4Of(rotation, mirror);   // 20261007 ZJH 分解
    // 20261007 ZJH 恒等：原样（不拷像素）
    if (!d.bTranspose && !d.bFlipRows && !d.bFlipCols) {
        *pOut = hoIn;                        // 20261007 ZJH 引用计数共享
        return true;                         // 20261007 ZJH 成功
    }
    try {
        HalconCpp::HImage ho = hoIn;                         // 20261007 ZJH 工作图（共享句柄，各步产生新图）
        if (d.bTranspose) ho = ho.MirrorImage("diagonal");   // 20261007 ZJH 转置：dst(r,c) = src(c,r)
        if (d.bFlipRows) ho = ho.MirrorImage("row");         // 20261007 ZJH 上下翻：dst(r,c) = src(H−1−r, c)
        if (d.bFlipCols) ho = ho.MirrorImage("column");      // 20261007 ZJH 左右翻：dst(r,c) = src(r, W−1−c)
        *pOut = ho;                                          // 20261007 ZJH 交出
        return true;                                         // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {
        // 20261007 ZJH HALCON 异常不外抛：转成说明
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "图像旋转 / 镜像失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                        // 20261007 ZJH 失败
    }
}

// 20261007 ZJH HALCON cfa_to_rgb 的排列名（= 首行前两个像素，与 BV epBayerType 同义）
inline const char* cfaTypeOf(BvBayer b) {
    switch (b) {
    case BvBayer::RG: return "bayer_rg";   // 20261007 ZJH 首行 R G
    case BvBayer::GB: return "bayer_gb";   // 20261007 ZJH 首行 G B
    case BvBayer::GR: return "bayer_gr";   // 20261007 ZJH 首行 G R
    case BvBayer::BG: return "bayer_bg";   // 20261007 ZJH 首行 B G
    case BvBayer::None: break;             // 20261007 ZJH 不解：没有排列名
    }
    return "";                             // 20261007 ZJH 空串
}

// 20261007 ZJH ② Bayer 去马赛克（BV cpBayerFilter::Bayer2RGB24，插值闭源；Quartz 用 cfa_to_rgb 双线性，【近似】）。规则：
//   · 排列「不解」→ 原样；
//   · 输入已是多通道（相机层 / HALCON 采集接口已经解过 Bayer）→ 原样（口径：Quartz 相机层不出带 Bayer 标记的帧，见 R-118）；
//   · 单通道但不是 8 位 → 失败（BV 只有 Bayer 8 位格式）；
//   · 单通道 8 位 → 按排列解成 3 通道 RGB。*pbApplied（可空）报告是否真的解了
inline bool applyBayer(const HalconCpp::HImage& hoIn, BvBayer bayer, HalconCpp::HImage* pOut, bool* pbApplied, QString* pErr) {
    if (pbApplied) *pbApplied = false;   // 20261007 ZJH 缺省：没解
    // 20261007 ZJH 不解：原样
    if (bayer == BvBayer::None) {
        *pOut = hoIn;                    // 20261007 ZJH 共享
        return true;                     // 20261007 ZJH 成功
    }
    try {
        const Hlong nChannels = hoIn.CountChannels()[0].L();   // 20261007 ZJH 通道数
        // 20261007 ZJH 已是彩色：上游解过了，原样
        if (nChannels != 1) {
            *pOut = hoIn;                                      // 20261007 ZJH 共享
            return true;                                       // 20261007 ZJH 成功
        }
        const QString strType = QString::fromUtf8(hoIn.GetImageType()[0].S().Text());   // 20261007 ZJH 像素类型
        // 20261007 ZJH 只收 8 位
        if (strType != QLatin1String("byte")) {
            if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "Bayer 去马赛克只收 8 位单通道图，这张是 %1").arg(strType);
            return false;                                      // 20261007 ZJH 失败
        }
        *pOut = hoIn.CfaToRgb(cfaTypeOf(bayer), "bilinear");   // 20261007 ZJH 双线性插值去马赛克
        if (pbApplied) *pbApplied = true;                      // 20261007 ZJH 解了
        return true;                                           // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {
        // 20261007 ZJH HALCON 异常不外抛
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "Bayer 去马赛克失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                          // 20261007 ZJH 失败
    }
}

// 20261007 ZJH 实际生效的结构元：BV 规则（vsDisplayModule.cpp:217-234）——自定义核（6）只对腐蚀 / 膨胀（类型 0 / 1）生效；
// 其余类型遇到 ≥6 一律退回横线。中值不看结构元（由调用方忽略）
inline BvMorphStruct effectiveMorphStruct(BvMorphType type, BvMorphStruct st) {
    if (st != BvMorphStruct::Custom) return st;                                         // 20261007 ZJH 非自定义：原样
    const bool bErodeDilate = type == BvMorphType::Erode || type == BvMorphType::Dilate;   // 20261007 ZJH 腐蚀 / 膨胀
    return bErodeDilate ? BvMorphStruct::Custom : BvMorphStruct::HLine;                 // 20261007 ZJH 其余退回横线
}

// 20261007 ZJH 平直结构元（灰度 0、形状 = 定义域）。HALCON 的原点在「宽高各取一半、偶数向左上取整」= (⌊(H−1)/2⌋, ⌊(W−1)/2⌋)，
// 腐蚀 = 窗口内最小、膨胀 = 窗口内最大（两者用同一组偏移，不取反射；对称结构元两种定义一样）。
// 对角线方向约定（BV 闭源，【近似】）：45° = 屏幕上的「/」（右上—左下），135° = 「\」（左上—右下）
inline HalconCpp::HImage structElementOf(BvMorphStruct st, int nCoreWidth, int nCoreHeight) {
    HalconCpp::HImage hoSe;                                  // 20261007 ZJH 结构元图
    switch (st) {
    case BvMorphStruct::HLine:
        hoSe.GenImageConst("byte", 3, 1);                    // 20261007 ZJH 1 行 3 列横线
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::VLine:
        hoSe.GenImageConst("byte", 1, 3);                    // 20261007 ZJH 3 行 1 列竖线
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Square:
        hoSe.GenImageConst("byte", 3, 3);                    // 20261007 ZJH 3×3 正方形
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Custom:
        hoSe.GenImageConst("byte", static_cast<Hlong>(nCoreWidth), static_cast<Hlong>(nCoreHeight));   // 20261007 ZJH 自定义 W×H 全集（BV 全 255 掩模）
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Diag45:
    case BvMorphStruct::Diag135:
    case BvMorphStruct::Diamond:
        break;                                               // 20261007 ZJH 这三种要在 3×3 上削定义域：往下做
    }
    hoSe.GenImageConst("byte", 3, 3);                        // 20261007 ZJH 3×3 底图（原点 (1,1)）
    static const Hlong s_anDiag45Rows[] = {0, 1, 2};         // 20261007 ZJH 「/」的行：(0,2) (1,1) (2,0)
    static const Hlong s_anDiag45Cols[] = {2, 1, 0};         // 20261007 ZJH 「/」的列
    static const Hlong s_anDiag135Rows[] = {0, 1, 2};        // 20261007 ZJH 「\」的行：(0,0) (1,1) (2,2)
    static const Hlong s_anDiag135Cols[] = {0, 1, 2};        // 20261007 ZJH 「\」的列
    static const Hlong s_anDiamondRows[] = {0, 1, 1, 1, 2};  // 20261007 ZJH 菱形（十字）的行：中心 + 4 邻
    static const Hlong s_anDiamondCols[] = {1, 0, 1, 2, 1};  // 20261007 ZJH 菱形的列
    HalconCpp::HRegion hoDom;                                // 20261007 ZJH 定义域
    if (st == BvMorphStruct::Diag45) {
        hoDom.GenRegionPoints(HalconCpp::HTuple(s_anDiag45Rows, 3), HalconCpp::HTuple(s_anDiag45Cols, 3));     // 20261007 ZJH 「/」
    } else if (st == BvMorphStruct::Diag135) {
        hoDom.GenRegionPoints(HalconCpp::HTuple(s_anDiag135Rows, 3), HalconCpp::HTuple(s_anDiag135Cols, 3));   // 20261007 ZJH 「\」
    } else {
        hoDom.GenRegionPoints(HalconCpp::HTuple(s_anDiamondRows, 5), HalconCpp::HTuple(s_anDiamondCols, 5));   // 20261007 ZJH 菱形
    }
    return hoSe.ReduceDomain(hoDom);                         // 20261007 ZJH 交回削过定义域的结构元
}

// 20261007 ZJH ④ 形态学预处理（BV vsDisplayModule.cpp:208-264；sv 库 sfGray* / sfFilterMorph / sfMedian 闭源，【近似】）。规则照 BV：
//   · 没开 → 原样；
//   · 只对 8 位单通道（BV PixelSize()==1）；彩色（含 Bayer 解出来的）与非 8 位**跳过、不报错**（BV 直接 return）；
//   · 自定义核只对腐蚀 / 膨胀；其余类型 ≥6 退回横线；中值忽略结构元（3×3、边界镜像）。
//   边界：结构元伸出图外的部分按镜像取（HALCON 约定；BV 闭源）——对称结构元的最小 / 最大与「不看图外」相同。
// *pbApplied（可空）报告是否真的做了
inline bool applyMorph(const HalconCpp::HImage& hoIn, const BvImageTransfer& t, HalconCpp::HImage* pOut, bool* pbApplied, QString* pErr) {
    if (pbApplied) *pbApplied = false;   // 20261007 ZJH 缺省：没做
    // 20261007 ZJH 没开：原样
    if (!t.bPreProcess) {
        *pOut = hoIn;                    // 20261007 ZJH 共享
        return true;                     // 20261007 ZJH 成功
    }
    try {
        const Hlong nChannels = hoIn.CountChannels()[0].L();                              // 20261007 ZJH 通道数
        const QString strType = QString::fromUtf8(hoIn.GetImageType()[0].S().Text());     // 20261007 ZJH 像素类型
        // 20261007 ZJH 不是 8 位单通道：跳过（BV 同样不报错）
        if (nChannels != 1 || strType != QLatin1String("byte")) {
            *pOut = hoIn;                                                                  // 20261007 ZJH 原样
            return true;                                                                   // 20261007 ZJH 成功（跳过）
        }
        // 20261007 ZJH 中值：不看结构元
        if (t.morphType == BvMorphType::Median) {
            *pOut = hoIn.MedianImage("square", 1, "mirrored");                             // 20261007 ZJH 3×3 中值、边界镜像
            if (pbApplied) *pbApplied = true;                                              // 20261007 ZJH 做了
            return true;                                                                   // 20261007 ZJH 成功
        }
        const BvMorphStruct st = effectiveMorphStruct(t.morphType, t.morphStruct);       // 20261007 ZJH 实际结构元
        const HalconCpp::HImage hoSe = structElementOf(st, t.nCoreWidth, t.nCoreHeight);   // 20261007 ZJH 结构元图
        // 20261007 ZJH 组合运算一律由腐蚀 / 膨胀逐步搭（不用 gray_opening 等合成算子）：每一步各自按镜像取图外，语义可写清、可逐像素对拍——
        // HALCON 的合成算子在图边按另一种口径处理（对角线结构元的开 / 闭在边上与逐步搭的不同，实测），BV 闭源，两者都只是近似，取能写清的这一种。
        // 差值（顶帽、梯度）按 8 位截断到 [0, 255]：对角线结构元的开 / 闭在图边不保证 ≤ / ≥ 原图，负值截成 0（sub_image 的 byte 语义）
        switch (t.morphType) {
        case BvMorphType::Erode:                                                            // 20261007 ZJH 0 腐蚀 = 窗口最小
            *pOut = hoIn.GrayErosion(hoSe);
            break;
        case BvMorphType::Dilate:                                                           // 20261007 ZJH 1 膨胀 = 窗口最大
            *pOut = hoIn.GrayDilation(hoSe);
            break;
        case BvMorphType::Open:                                                             // 20261007 ZJH 2 开 = 先腐蚀后膨胀
            *pOut = hoIn.GrayErosion(hoSe).GrayDilation(hoSe);
            break;
        case BvMorphType::Close:                                                            // 20261007 ZJH 3 闭 = 先膨胀后腐蚀
            *pOut = hoIn.GrayDilation(hoSe).GrayErosion(hoSe);
            break;
        case BvMorphType::WhiteTophat:                                                      // 20261007 ZJH 4 白顶帽 = 原图 − 开（截到 ≥0）
            *pOut = hoIn.SubImage(hoIn.GrayErosion(hoSe).GrayDilation(hoSe), 1.0, 0.0);
            break;
        case BvMorphType::BlackTophat:                                                      // 20261007 ZJH 5 黑顶帽 = 闭 − 原图（截到 ≥0）
            *pOut = hoIn.GrayDilation(hoSe).GrayErosion(hoSe).SubImage(hoIn, 1.0, 0.0);
            break;
        case BvMorphType::Gradient:                                                         // 20261007 ZJH 6 形态梯度 = 膨胀 − 腐蚀（恒 ≥0）
            *pOut = hoIn.GrayDilation(hoSe).SubImage(hoIn.GrayErosion(hoSe), 1.0, 0.0);
            break;
        case BvMorphType::Median:                                                           // 20261007 ZJH 7 中值：上面已处理，这里不可达
            *pOut = hoIn;
            break;
        }
        if (pbApplied) *pbApplied = true;                                                  // 20261007 ZJH 做了
        return true;                                                                       // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {
        // 20261007 ZJH HALCON 异常不外抛
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "形态学预处理失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                                                      // 20261007 ZJH 失败
    }
}

// 20261007 ZJH 整条取图变换（顺序照 BV 源码：① Gamma → ② Bayer → ③ 旋转镜像 → ④ 形态学），输出就是定位用的图（变换后坐标系）。
// dGamma 是这一拍生效的软件 Gamma（节点参数 gamma，对位引擎按（位置, 候补）临时下发；1 / ≤0 不变换）。
// pSrcSize（可空）写原图图幅（叠加回映用）。失败返回假并写原因（Gamma 非 8 位、Bayer 非 8 位、HALCON 异常）
inline bool applyImageTransfer(const HalconCpp::HImage& hoIn, const BvImageTransfer& t, double dGamma, HalconCpp::HImage* pOut, QSize* pSrcSize,
                               QString* pErr) {
    try {
        Hlong nW = 0;                                           // 20261007 ZJH 原图宽
        Hlong nH = 0;                                           // 20261007 ZJH 原图高
        hoIn.GetImageSize(&nW, &nH);                            // 20261007 ZJH 读图幅（未初始化的图在这里抛）
        if (pSrcSize) *pSrcSize = QSize(static_cast<int>(nW), static_cast<int>(nH));   // 20261007 ZJH 图幅远小于 2^31，收窄安全
    } catch (HalconCpp::HException& e) {
        // 20261007 ZJH 没有像素的图
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "输入图读不出图幅：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                           // 20261007 ZJH 失败
    }
    HalconCpp::HImage hoGamma;                                  // 20261007 ZJH ① 之后
    if (!applySoftGamma(hoIn, dGamma, &hoGamma, pErr)) return false;                    // 20261007 ZJH ① 软件 Gamma（非 8 位且 γ≠1 失败）
    HalconCpp::HImage hoColor;                                  // 20261007 ZJH ② 之后
    if (!applyBayer(hoGamma, t.bayer, &hoColor, nullptr, pErr)) return false;           // 20261007 ZJH ② Bayer（相位在旋转之前）
    HalconCpp::HImage hoGeo;                                    // 20261007 ZJH ③ 之后
    if (!applyRotateMirror(hoColor, t.rotation, t.mirror, &hoGeo, pErr)) return false;  // 20261007 ZJH ③ 旋转 → 镜像
    return applyMorph(hoGeo, t, pOut, nullptr, pErr);           // 20261007 ZJH ④ 形态学（彩色 / 非 8 位跳过）；返回成败
}

}   // namespace quartz::tools::bv
