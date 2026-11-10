#pragma once
// ============================================================================
// 20261109 ZJH R1（用户 11-09 截图：对位③产品 Mark 模板页，斜着的字符，「这个矩形不能旋转」；拍板：轮廓 / 灰度 / 形变三种匹配的
// 「模型框」都能转，搜索框照旧轴向）。模型框的两种存法与几何口径只此一份——三个匹配算子、模板页、取样、体检都从这里读。
// header-only、全部 inline，不进导出表，kAbiVersion 不动（同 BaseTransform.h）。
//
// 存法（参数 modelRoi 的值；多模板 templates 里每一份的 modelRoi 同构）：
//   · 老四键 {r1, c1, r2, c2}：轴向框。老配方、取样、BV 迁移、评测写的都是它——读进来等价转角 0，四个数**原样**交给 gen_rectangle1，
//     训练出的模型与改前逐像素相同（一个数都不换算：换成「中心 ± 半长」再换回来会差最后一位，碰上恰好 .5 的取整就差一行像素）；
//   · rect2 五键 {row, col, phi, len1, len2}：HALCON gen_rectangle2 口径（phi 弧度、逆时针为正；len1 半长沿 phi、len2 半宽垂直于它），
//     与全仓旋转矩形（卡尺 measureRoi、斑点 roiRect2、ToolHelpers::rectOverlay）同一约定。模板页画框 / 拖手柄写的是它。
// 判法：五键齐全按旋转框读，否则按四键读（缺的键读成 0——与改前「缺键得 0」逐字同一口径，老配方怎么读还怎么读）。
// 转角恰为 0 的五键框 = 轴向框（四角 = 中心 ∓ 半长）：训练走 gen_rectangle1 那条老路——同一个正框现在画与改前画，训出的模型一样。
// ============================================================================
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <algorithm>   // 20261109 ZJH std::min / std::max（外接框）
#include <cmath>

namespace quartz::abi {

// 20261109 ZJH 模型框：两套数同时备着，哪套是「原样」由 bRect2 说
struct ModelBox {
    bool   bRect2 = false;   // 20261109 ZJH 值是 rect2 五键（假 = 老四键）
    // 20261109 ZJH 轴向四角：老四键原样；五键时 = 框在自己方向上摆正后的范围（row ∓ len2、col ∓ len1）——宽高口径两种存法一致
    double dR1 = 0.0, dC1 = 0.0, dR2 = 100.0, dC2 = 100.0;
    // 20261109 ZJH 五键：rect2 原样；老四键时 = 中心、转角 0、半宽（列向）、半高（行向）
    double dRow = 50.0, dCol = 50.0, dPhi = 0.0, dLen1 = 50.0, dLen2 = 50.0;
    bool rotated() const { return bRect2 && dPhi != 0.0; }   // 20261109 ZJH 真转了（转角恰为 0 的五键按轴向框走老路）
};

// 20261109 ZJH 读一个模型框值。pComplete（可空）：两种存法有一种键是齐的才置真——界面判「框过没有」用；算子照读（缺键得 0，同改前）
inline ModelBox modelBoxOf(const QVariantMap& m, bool* pComplete = nullptr) {
    ModelBox b;   // 20261109 ZJH 输出
    // 20261109 ZJH 五键齐全：旋转框（新存法）
    const bool bRect2 = m.contains(QStringLiteral("row")) && m.contains(QStringLiteral("col")) && m.contains(QStringLiteral("phi"))
                        && m.contains(QStringLiteral("len1")) && m.contains(QStringLiteral("len2"));
    if (bRect2) {
        b.bRect2 = true;                                              // 20261109 ZJH 记下原样是五键
        b.dRow = m.value(QStringLiteral("row")).toDouble();           // 20261109 ZJH 中心行
        b.dCol = m.value(QStringLiteral("col")).toDouble();           // 20261109 ZJH 中心列
        b.dPhi = m.value(QStringLiteral("phi")).toDouble();           // 20261109 ZJH 转角（弧度）
        b.dLen1 = m.value(QStringLiteral("len1")).toDouble();         // 20261109 ZJH 半长（沿 phi）
        b.dLen2 = m.value(QStringLiteral("len2")).toDouble();         // 20261109 ZJH 半宽
        // 20261109 ZJH 摆正后的范围：phi = 0 时 len1 沿列、len2 沿行（同 roiFromDrag 的 rect2 与 placeShapeRoi 的 rect1 折算）
        b.dR1 = b.dRow - b.dLen2; b.dR2 = b.dRow + b.dLen2;
        b.dC1 = b.dCol - b.dLen1; b.dC2 = b.dCol + b.dLen1;           // 20261109 ZJH 列向两边
        if (pComplete) *pComplete = true;                             // 20261109 ZJH 齐
        return b;                                                     // 20261109 ZJH 交回旋转框
    }
    // 20261109 ZJH 老四键：原样（缺键得 0，与改前 value().toDouble() 同一口径）
    b.dR1 = m.value(QStringLiteral("r1")).toDouble(); b.dC1 = m.value(QStringLiteral("c1")).toDouble();   // 20261109 ZJH 左上
    b.dR2 = m.value(QStringLiteral("r2")).toDouble(); b.dC2 = m.value(QStringLiteral("c2")).toDouble();   // 20261109 ZJH 右下
    b.dRow = (b.dR1 + b.dR2) * 0.5; b.dCol = (b.dC1 + b.dC2) * 0.5;   // 20261109 ZJH 中心（只给显示 / 画框用，训练不用它）
    b.dPhi = 0.0;                                                     // 20261109 ZJH 轴向
    b.dLen1 = (b.dC2 - b.dC1) * 0.5; b.dLen2 = (b.dR2 - b.dR1) * 0.5;   // 20261109 ZJH 半宽（列向）、半高（行向）
    // 20261109 ZJH 四键齐才算框过
    if (pComplete) *pComplete = m.contains(QStringLiteral("r1")) && m.contains(QStringLiteral("c1")) && m.contains(QStringLiteral("r2")) && m.contains(QStringLiteral("c2"));
    return b;                                                         // 20261109 ZJH 交回轴向框
}

// 20261109 ZJH 按原样写回：老四键写四键、五键写五键（存盘往返逐位不变；老配方存一遍还是老样子）
inline QVariantMap modelBoxMap(const ModelBox& b) {
    if (b.bRect2) {   // 20261109 ZJH 五键
        return QVariantMap{{QStringLiteral("row"), b.dRow}, {QStringLiteral("col"), b.dCol}, {QStringLiteral("phi"), b.dPhi},
                           {QStringLiteral("len1"), b.dLen1}, {QStringLiteral("len2"), b.dLen2}};
    }
    // 20261109 ZJH 四键
    return QVariantMap{{QStringLiteral("r1"), b.dR1}, {QStringLiteral("c1"), b.dC1}, {QStringLiteral("r2"), b.dR2}, {QStringLiteral("c2"), b.dC2}};
}

// 20261109 ZJH 任一存法 → rect2 五键（给按 rect2 编辑的界面：挂手柄、数值框、画框）。老四键 = 同一个框、转角 0；
// 两种都读不出（键不齐）原样交回，让调用方按自己的「缺键」口径报
inline QVariantMap modelBoxAsRect2(const QVariantMap& m) {
    bool bComplete = false;                         // 20261109 ZJH 键齐没有
    const ModelBox b = modelBoxOf(m, &bComplete);   // 20261109 ZJH 读
    if (!bComplete || b.bRect2) return m;           // 20261109 ZJH 读不出 / 本来就是五键：原样
    ModelBox r = b;                                 // 20261109 ZJH 老四键：换成五键写法
    r.bRect2 = true;                                // 20261109 ZJH 写五键
    return modelBoxMap(r);                          // 20261109 ZJH 中心 / 半长在 modelBoxOf 里已算好
}

// 20261109 ZJH 四个角（参考图坐标），顺序左上 → 右上 → 右下 → 左下（框自己的方向上；同 ToolHelpers::rectOverlay 的几何：长轴半向量 (len1·cosφ, −len1·sinφ)（列, 行））
inline void modelBoxCorners(const ModelBox& b, double* pRows, double* pCols) {
    const double dCos = std::cos(b.dPhi), dSin = std::sin(b.dPhi);   // 20261109 ZJH 转角的余弦、正弦
    const double dS1[4] = {-1.0, 1.0, 1.0, -1.0};                     // 20261109 ZJH 沿长轴的符号
    const double dS2[4] = {-1.0, -1.0, 1.0, 1.0};                     // 20261109 ZJH 沿短轴的符号
    // 20261109 ZJH 逐角：中心 + s1·长轴半向量 + s2·短轴半向量（短轴半向量 (len2·sinφ, len2·cosφ)（列, 行））
    for (int k = 0; k < 4; ++k) {
        pRows[k] = b.dRow - dS1[k] * b.dLen1 * dSin + dS2[k] * b.dLen2 * dCos;   // 20261109 ZJH 行
        pCols[k] = b.dCol + dS1[k] * b.dLen1 * dCos + dS2[k] * b.dLen2 * dSin;   // 20261109 ZJH 列
    }
}

// 20261109 ZJH 外接轴向框（出图预检、按外接框量的地方用）。轴向框就是四角本身（原样，不经三角函数）
inline void modelBoxBounds(const ModelBox& b, double* pR1, double* pC1, double* pR2, double* pC2) {
    if (!b.rotated()) {   // 20261109 ZJH 轴向：四角原样
        *pR1 = b.dR1; *pC1 = b.dC1; *pR2 = b.dR2; *pC2 = b.dC2;
        return;
    }
    double dRows[4], dCols[4];             // 20261109 ZJH 四个角
    modelBoxCorners(b, dRows, dCols);      // 20261109 ZJH 算角
    *pR1 = *pR2 = dRows[0]; *pC1 = *pC2 = dCols[0];   // 20261109 ZJH 从第一个角起
    // 20261109 ZJH 其余三个角撑开
    for (int k = 1; k < 4; ++k) {
        *pR1 = std::min(*pR1, dRows[k]); *pR2 = std::max(*pR2, dRows[k]);   // 20261109 ZJH 行向
        *pC1 = std::min(*pC1, dCols[k]); *pC2 = std::max(*pC2, dCols[k]);   // 20261109 ZJH 列向
    }
}

// 20261109 ZJH 训练区域（参考图上的模型框）：转了 gen_rectangle2，否则 gen_rectangle1(四角原样)——老框逐像素是改前那个区域
inline HalconCpp::HRegion modelBoxRegion(const ModelBox& b) {
    HalconCpp::HRegion reg;   // 20261109 ZJH 输出（GenRectangle1/2 原地改写自身，见 ToolHelpers::roiRegion 的注）
    if (b.rotated()) reg.GenRectangle2(b.dRow, b.dCol, b.dPhi, b.dLen1, b.dLen2);   // 20261109 ZJH 旋转框
    else reg.GenRectangle1(b.dR1, b.dC1, b.dR2, b.dC2);                            // 20261109 ZJH 轴向框：老路
    return reg;               // 20261109 ZJH 交回
}

}   // namespace quartz::abi
