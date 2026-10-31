#pragma once
// 20261007 ZJH 对位 P2-4b：BetterVision 位置级取图变换（每位置一个 vcDisplayModule，m_vImageTransfer[pos]）的复刻——**图像部分**（HALCON）。
// 规格：docs/reference/bettervision/04 §3.3、10 章 S-RT-03（P2-4b 订正）、09 §9.10 J 类；差异登记表「P2-4b 取图变换」节与「P2-4b 评审修正」节。
//
// 管线顺序按 BV 源码（vsDisplayModule.cpp:162-266，灰度 / cpImage 通道，差异登记表 R-117 裁定）：
//   ① 软件 Gamma（BV 就地改写源图，:174-177）→ ② Bayer 去马赛克成 RGB24（只在相机像素格式是 Bayer 时，:179-194）
//   → ③ 旋转 + 镜像（sfRotateMirror2：先旋转、后在旋转后的尺寸上镜像，:196-205）→ ④ 形态学预处理（只对 8 位单通道，:208-264）。
// 原规格写的「旋转 → 镜像 → Bayer → Gamma → 预处理」与源码不符：Bayer 相位与旋转不可交换（转了再解 Bayer 相位就错了），
// Gamma 与形态学的顶帽 / 梯度不可交换——所以顺序必须照源码。
//
// 20261007 ZJH P2-4b 评审 Minor 6：参数、取值表与几何（点的正逆映射、图幅）拆到 BvImageTransferModel.h（只用 QtCore），本文件包含它。
// 包含本文件（带进 HalconCpp.h）的只有插件（06检测工具/48粗定位）、用例，以及组合根里唯一的例外 10应用/BvTemplateWiring.cpp
// （P2-5a 调机态的变换后工作图要跑同一条管线）；组合根别处只许包含 BvImageTransferModel.h（TestSourceRules 钉住）。HALCON 头不进任何公共头
#include "BvImageTransferModel.h"   // 20261007 ZJH 参数、取值表、D4 分解、点的正逆映射、图幅（只用 QtCore）
#include "BvRoughImage.h"           // 20261007 ZJH applySoftGamma（① 软件 Gamma）
#include "Overlay.h"                // 20261007 ZJH abi::OverlayItem（叠加回映到原图坐标）
#include <HalconCpp.h>
#include <QCoreApplication>         // 20261007 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <QPointF>
#include <QSize>
#include <QString>
#include <QVector>

namespace quartz::tools::bv {

// ============================================================================
// 20261007 ZJH 一、叠加回映（参数与几何在 BvImageTransferModel.h）
// ============================================================================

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
// 20261007 ZJH 二、图像（HALCON）。失败一律返回假并写原因（HALCON 异常不外抛），调用方记「定位失败」码 + BadInput
// ============================================================================

// 20261007 ZJH 评审 Minor 5：自定义满矩形核走 gray_erosion_rect / gray_dilation_rect 的宽高上限（含）。实测 20 MP 上到 101 都比通用算子快，
// 255 起不再快（见 applyMorph 里的数字与差异登记表 R-128）
inline constexpr int kBvRectCoreMax = 101;

// 20261007 ZJH ③ 旋转 + 镜像：纯像素重排（无插值、灰度逐字节保持），等价于 BV sfRotateMirror2（vpRotateMirror.h:19，闭源；方向按手写版逆时针）。
// 多通道逐通道同样重排。20261007 ZJH 评审 Minor 5：D4 的 8 个元素各用一遍到两遍整图——rotate_image 转 90 / 180 / 270 度不插值
// （HALCON 文档：90 的倍数忽略插值参数、宽高互换），实测 20 MP 8 位图 rotate_image 90 约 4.4 ms，而 mirror_image 'diagonal' 约 9.8 ms、
// 原来「转置 → 上下翻 → 左右翻」最多三遍约 13.5 ms（差异登记表 P2-4b 评审修正节有整表）：
//   (T, F_r, F_c) = (否, 否, 否) 原样；(否, 是, 否) 上下翻；(否, 否, 是) 左右翻；(否, 是, 是) 转 180；
//   (是, 否, 否) 转 90 再上下翻（= 转置，比 diagonal 快）；(是, 是, 否) 转 90；(是, 否, 是) 转 270；(是, 是, 是) 转 90 再左右翻。
// 结果与逐项照 D4 分解做的三遍逐像素相同（用例「16 种组合：图像是纯像素置换」按 BV 公式逐像素核）
inline bool applyRotateMirror(const HalconCpp::HImage& hoIn, BvRotation rotation, BvMirror mirror, HalconCpp::HImage* pOut, QString* pErr) {
    const BvD4 d = d4Of(rotation, mirror);   // 20261007 ZJH 分解
    // 20261007 ZJH 恒等：原样（不拷像素）
    if (!d.bTranspose && !d.bFlipRows && !d.bFlipCols) {
        *pOut = hoIn;                        // 20261007 ZJH 引用计数共享
        return true;                         // 20261007 ZJH 成功
    }
    try {  // 20261031 ZJH 旋转 / 镜像算子可能抛 HALCON 异常，统一在下面接住
        // 20261007 ZJH 不转置：只有翻转（两种都翻 = 转 180）
        if (!d.bTranspose) {
            if (d.bFlipRows && d.bFlipCols) *pOut = hoIn.RotateImage(180.0, "constant");   // 20261007 ZJH 上下 + 左右 = 转 180（一遍）
            else if (d.bFlipRows) *pOut = hoIn.MirrorImage("row");                        // 20261007 ZJH 上下翻：dst(r,c) = src(H−1−r, c)
            else *pOut = hoIn.MirrorImage("column");                                      // 20261007 ZJH 左右翻：dst(r,c) = src(r, W−1−c)
            return true;                                                                  // 20261007 ZJH 成功
        }
        // 20261007 ZJH 转置之后上下翻 = 逆时针转 90（BV 90°）；转置之后左右翻 = 转 270
        if (d.bFlipRows && !d.bFlipCols) {
            *pOut = hoIn.RotateImage(90.0, "constant");                                   // 20261007 ZJH 转 90（一遍）
        } else if (!d.bFlipRows && d.bFlipCols) {  // 20261031 ZJH 转置后只左右翻 = 转 270
            *pOut = hoIn.RotateImage(270.0, "constant");                                  // 20261007 ZJH 转 270（一遍）
        } else if (d.bFlipRows && d.bFlipCols) {  // 20261031 ZJH 转置后上下、左右都翻 = 反转置
            *pOut = hoIn.RotateImage(90.0, "constant").MirrorImage("column");             // 20261007 ZJH 反转置 = 转 90 再左右翻（两遍）
        } else {  // 20261031 ZJH 只转置、不翻
            *pOut = hoIn.RotateImage(90.0, "constant").MirrorImage("row");                // 20261007 ZJH 纯转置 = 转 90 再上下翻（两遍，比 diagonal 快）
        }
        return true;                                                                      // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {                     // 20261031 ZJH 旋转或镜像算子抛了异常
        // 20261007 ZJH HALCON 异常不外抛：转成说明
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "图像旋转 / 镜像失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                        // 20261007 ZJH 失败
    }
}

// 20261007 ZJH HALCON cfa_to_rgb 的排列名（= 首行前两个像素，与 BV epBayerType 同义）
inline const char* cfaTypeOf(BvBayer b) {
    switch (b) {  // 20261031 ZJH 按排列枚举换成 HALCON 的排列名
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
    try {  // 20261031 ZJH 读通道数、像素类型与去马赛克都可能抛 HALCON 异常
        const Hlong nChannels = hoIn.CountChannels()[0].L();   // 20261007 ZJH 通道数
        // 20261007 ZJH 已是彩色：上游解过了，原样
        if (nChannels != 1) {
            *pOut = hoIn;                                      // 20261007 ZJH 共享
            return true;                                       // 20261007 ZJH 成功
        }
        const QString strType = QString::fromUtf8(hoIn.GetImageType()[0].S().Text());   // 20261007 ZJH 像素类型
        // 20261007 ZJH 只收 8 位
        if (strType != QLatin1String("byte")) {
            // 20261031 ZJH 报出这张图的实际像素类型，便于现场核对相机像素格式
            if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "Bayer 去马赛克只收 8 位单通道图，这张是 %1").arg(strType);
            return false;                                      // 20261007 ZJH 失败
        }
        *pOut = hoIn.CfaToRgb(cfaTypeOf(bayer), "bilinear");   // 20261007 ZJH 双线性插值去马赛克
        if (pbApplied) *pbApplied = true;                      // 20261007 ZJH 解了
        return true;                                           // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {                       // 20261031 ZJH 读图属性或去马赛克抛了异常
        // 20261007 ZJH HALCON 异常不外抛
        if (pErr) *pErr = QCoreApplication::translate("BvImageTransfer", "Bayer 去马赛克失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                          // 20261007 ZJH 失败
    }
}

// 20261007 ZJH 平直结构元（灰度 0、形状 = 定义域）。HALCON 的原点在「宽高各取一半、偶数向左上取整」= (⌊(H−1)/2⌋, ⌊(W−1)/2⌋)，
// 腐蚀 = 窗口内最小、膨胀 = 窗口内最大（两者用同一组偏移，不取反射；对称结构元两种定义一样）。
// 对角线方向约定（BV 闭源，【近似】）：45° = 屏幕上的「/」（右上—左下），135° = 「\」（左上—右下）
inline HalconCpp::HImage structElementOf(BvMorphStruct st, int nCoreWidth, int nCoreHeight) {
    HalconCpp::HImage hoSe;                                  // 20261007 ZJH 结构元图
    switch (st) {  // 20261031 ZJH 按结构元种类生成，前四种直接交回
    case BvMorphStruct::HLine:  // 20261031 ZJH 横线结构元
        hoSe.GenImageConst("byte", 3, 1);                    // 20261007 ZJH 1 行 3 列横线
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::VLine:  // 20261031 ZJH 竖线结构元
        hoSe.GenImageConst("byte", 1, 3);                    // 20261007 ZJH 3 行 1 列竖线
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Square:  // 20261031 ZJH 3×3 方形结构元
        hoSe.GenImageConst("byte", 3, 3);                    // 20261007 ZJH 3×3 正方形
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Custom:  // 20261031 ZJH 自定义宽高的满矩形结构元
        hoSe.GenImageConst("byte", static_cast<Hlong>(nCoreWidth), static_cast<Hlong>(nCoreHeight));   // 20261007 ZJH 自定义 W×H 全集（BV 全 255 掩模）
        return hoSe;                                         // 20261007 ZJH 交回
    case BvMorphStruct::Diag45:  // 20261031 ZJH 45 度对角线（右上到左下）
    case BvMorphStruct::Diag135:  // 20261031 ZJH 135 度对角线（左上到右下）
    case BvMorphStruct::Diamond:  // 20261031 ZJH 菱形（中心加上下左右四邻）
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
    if (st == BvMorphStruct::Diag45) {                       // 20261031 ZJH 45 度对角线：只留「/」上的三个点
        hoDom.GenRegionPoints(HalconCpp::HTuple(s_anDiag45Rows, 3), HalconCpp::HTuple(s_anDiag45Cols, 3));     // 20261007 ZJH 「/」
    } else if (st == BvMorphStruct::Diag135) {               // 20261031 ZJH 135 度对角线：只留主对角线上的三个点
        hoDom.GenRegionPoints(HalconCpp::HTuple(s_anDiag135Rows, 3), HalconCpp::HTuple(s_anDiag135Cols, 3));   // 20261007 ZJH 「\」
    } else {  // 20261031 ZJH 余下只有菱形：中心加四邻五个点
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
    try {  // 20261031 ZJH 读图属性与形态学算子都可能抛 HALCON 异常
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
        // 20261007 ZJH 评审 Minor 5：自定义核（只对腐蚀 / 膨胀生效）是满矩形——宽高都是 3..101 的奇数、且小于图幅的两倍（HALCON 的限制）时
        // 用 gray_erosion_rect / gray_dilation_rect：原点在中心、图边镜像，与通用 gray_erosion / gray_dilation 逐像素相同（用例「8 类型 x 7 结构元」
        // 按暴算核各种宽高；20 MP 上实测 3..511 的方核两者逐像素相同）。只到 101：20 MP 实测 3..101 快 1.1–2.5 倍（101：9.8 ms 对 13.9 ms），
        // 255 两者持平（39 / 36 ms）、511 反而慢一倍多（139 / 62 ms），见差异登记表 R-128。偶数（HALCON 会改成下一个奇数，原点就不同了）、1、超过 101 走通用算子
        if (st == BvMorphStruct::Custom) {
            Hlong nImgW = 0;                                                               // 20261007 ZJH 图宽
            Hlong nImgH = 0;                                                               // 20261007 ZJH 图高
            hoIn.GetImageSize(&nImgW, &nImgH);                                             // 20261007 ZJH 读图幅（rect 算子要求核小于图幅两倍）
            // 20261007 ZJH 一条边能不能用 rect 算子：3..101 的奇数、小于图幅两倍
            const auto fnRectOk = [](int nCore, Hlong nImg) { return nCore >= 3 && nCore <= kBvRectCoreMax && (nCore % 2) == 1 && static_cast<Hlong>(nCore) < 2 * nImg; };
            // 20261007 ZJH 两条边都行：走快速矩形算子（腐蚀 / 膨胀是这里唯二可能的类型）
            if (fnRectOk(t.nCoreWidth, nImgW) && fnRectOk(t.nCoreHeight, nImgH)) {
                const Hlong nMaskH = static_cast<Hlong>(t.nCoreHeight);                    // 20261007 ZJH 核高（行数）
                const Hlong nMaskW = static_cast<Hlong>(t.nCoreWidth);                     // 20261007 ZJH 核宽（列数）
                *pOut = t.morphType == BvMorphType::Erode ? hoIn.GrayErosionRect(nMaskH, nMaskW) : hoIn.GrayDilationRect(nMaskH, nMaskW);   // 20261007 ZJH 最小 / 最大
                if (pbApplied) *pbApplied = true;                                          // 20261007 ZJH 做了
                return true;                                                               // 20261007 ZJH 成功
            }
        }
        const HalconCpp::HImage hoSe = structElementOf(st, t.nCoreWidth, t.nCoreHeight);   // 20261007 ZJH 结构元图
        // 20261007 ZJH 组合运算一律由腐蚀 / 膨胀逐步搭（不用 gray_opening 等合成算子）：每一步各自按镜像取图外，语义可写清、可逐像素对拍——
        // HALCON 的合成算子在图边按另一种口径处理（对角线结构元的开 / 闭在边上与逐步搭的不同，实测），BV 闭源，两者都只是近似，取能写清的这一种。
        // 差值（顶帽、梯度）按 8 位截断到 [0, 255]：对角线结构元的开 / 闭在图边不保证 ≤ / ≥ 原图，负值截成 0（sub_image 的 byte 语义）
        switch (t.morphType) {
        case BvMorphType::Erode:                                                            // 20261007 ZJH 0 腐蚀 = 窗口最小
            *pOut = hoIn.GrayErosion(hoSe);  // 20261031 ZJH 按结构元做灰度腐蚀
            break;
        case BvMorphType::Dilate:                                                           // 20261007 ZJH 1 膨胀 = 窗口最大
            *pOut = hoIn.GrayDilation(hoSe);  // 20261031 ZJH 按结构元做灰度膨胀
            break;
        case BvMorphType::Open:                                                             // 20261007 ZJH 2 开 = 先腐蚀后膨胀
            *pOut = hoIn.GrayErosion(hoSe).GrayDilation(hoSe);  // 20261031 ZJH 先腐蚀再膨胀，逐步搭出开运算
            break;
        case BvMorphType::Close:                                                            // 20261007 ZJH 3 闭 = 先膨胀后腐蚀
            *pOut = hoIn.GrayDilation(hoSe).GrayErosion(hoSe);  // 20261031 ZJH 先膨胀再腐蚀，逐步搭出闭运算
            break;
        case BvMorphType::WhiteTophat:                                                      // 20261007 ZJH 4 白顶帽 = 原图 − 开（截到 ≥0）
            *pOut = hoIn.SubImage(hoIn.GrayErosion(hoSe).GrayDilation(hoSe), 1.0, 0.0);     // 20261031 ZJH 原图减开运算结果，比例 1、偏移 0
            break;
        case BvMorphType::BlackTophat:                                                      // 20261007 ZJH 5 黑顶帽 = 闭 − 原图（截到 ≥0）
            *pOut = hoIn.GrayDilation(hoSe).GrayErosion(hoSe).SubImage(hoIn, 1.0, 0.0);     // 20261031 ZJH 闭运算结果减原图，比例 1、偏移 0
            break;
        case BvMorphType::Gradient:                                                         // 20261007 ZJH 6 形态梯度 = 膨胀 − 腐蚀（恒 ≥0）
            *pOut = hoIn.GrayDilation(hoSe).SubImage(hoIn.GrayErosion(hoSe), 1.0, 0.0);     // 20261031 ZJH 膨胀图减腐蚀图，比例 1、偏移 0
            break;
        case BvMorphType::Median:                                                           // 20261007 ZJH 7 中值：上面已处理，这里不可达
            *pOut = hoIn;  // 20261031 ZJH 防御性兜底：原样交回
            break;
        }
        if (pbApplied) *pbApplied = true;                                                  // 20261007 ZJH 做了
        return true;                                                                       // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 形态学算子或读图属性抛了异常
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
    try {  // 20261031 ZJH 只包住读图幅：未初始化的图会在这里抛
        Hlong nW = 0;                                           // 20261007 ZJH 原图宽
        Hlong nH = 0;                                           // 20261007 ZJH 原图高
        hoIn.GetImageSize(&nW, &nH);                            // 20261007 ZJH 读图幅（未初始化的图在这里抛）
        if (pSrcSize) *pSrcSize = QSize(static_cast<int>(nW), static_cast<int>(nH));   // 20261007 ZJH 图幅远小于 2^31，收窄安全
    } catch (HalconCpp::HException& e) {                        // 20261031 ZJH 读图幅失败：这张图没有像素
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
