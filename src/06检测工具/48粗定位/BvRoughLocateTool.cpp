// 20261005 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（粗定位 / BvRoughLocate），对位 P1-5a 改写为 BV 粗定位节点。
// 规格：docs/reference/bettervision/06-搜索工具.md §1、§2.3（BaseRoughSearchTool.cpp 区域训练 :1608-1751、区域搜索 :2198-2350、
// 固定点 :1753-1789 / :2352-2443、错误文本 :3464-3547）；10-复刻规格与缺陷清单.md §3.15。偏离 BV 之处逐条见差异登记表 D-061 起。
//
// 一次 run 的流水（= BV Search 的运行态全链，页签索引 −1）：
//   清输出 → 急停 / 节拍检查 → 选中的候补是否训好（否：−2 / −12 / −22）→ 取输入图 → 彩色转灰（失败：−1 / −11 / −21）
//   → 按方式匹配（区域 NCC / 几何形状模型 / 固定点）→ [可选] 坐标排序 → 前 min(N,50) 个候选：[可选] 清晰度复核、第二参考点随动
//   → 结果为空即「定位失败」（−1 / −11），否则写主点、角度、分数、第二点、列表、基准
// 20261006 ZJH P1-5b：③–⑨ 搬进 searchSlot（一个模板找一遍），run 在外面套候补循环——candStart ≥ 0 时按区间与启用表逐个试、
// 首个成功即停（04 §4.3），全失败按最后一次尝试报、候补号写区间起点（04 §4.4）；转灰之前先做软件 Gamma；candStart = −2 待命不搜
// 20261006 ZJH P1-7 按品种切模板（D-102）：product ≥ 0 且有品种模板时，候补循环作用于该品种的模板集，每个模板第一次用到时就地训练（计入单帧上限）、
// 之后命中缓存；该品种不在品种模板里 = 没有模板 → 未训练 −12
// 20261007 ZJH P2-4a 粗定位 + 卡尺精定位（102 / 103 / 104 / 105 / 302）：⑨ 的候选循环里，101 照旧随动第二点，其余每个候选跑一段精定位
// （BvFineStage，失败即整次失败，S-TL-12）、105 再跑检查模板；输出多了 aux1..aux3、auxMask、toolType
// 20261007 ZJH P2-4b 位置的取图变换（BV 每位置的 vcDisplayModule，R-117 的顺序）：④' 由 applySoftGamma 扩成整条管线
// Gamma → Bayer → 旋转 → 镜像 → 形态学，候补循环在变换后的图上找；结果坐标、base 都是变换后图像上的（BV 的标定就在这个坐标系），
// 新输出 imageWidth / imageHeight = 变换后的图幅（对位库的图像尺寸）；叠加按 abi 契约回映到相机原图坐标再写出
#include "BvRoughLocateTool.h"
#include "BaseTransform.h"     // 20261005 ZJH abi::homToTuple（逐结果位姿）
#include "BvRoughImage.h"      // 20261005 ZJH 彩色转灰、清晰度量（06检测工具/00公共）
#include "BvImageTransfer.h"   // 20261007 ZJH P2-4b 位置的取图变换（Gamma → Bayer → 旋转镜像 → 形态学）与叠加回映
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"        // 20261005 ZJH abi::resolveRecipePath：训练图 / 掩模的相对路径按配方目录解
#include "ToolHelpers.h"       // 20261005 ZJH field / listField / rectOverlay / halconErrorText / kErrOperatorTimeout
#include <QCoreApplication>    // 20261005 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <QElapsedTimer>       // 20261006 ZJH P1-5b 候补循环共用一个单帧上限
#include <QMetaType>
#include <QVariantList>
#include <algorithm>           // 20261005 ZJH std::min / std::max
#include <cmath>               // 20261005 ZJH std::floor / std::isfinite
#include <limits>              // 20261005 ZJH quiet_NaN

namespace quartz::tools {

namespace {

constexpr double kDegToRad = bv::kBvPi / 180.0;   // 20261005 ZJH 度 → 弧度
constexpr double kRadToDeg = 180.0 / bv::kBvPi;   // 20261005 ZJH 弧度 → 度
// 20261005 ZJH 重叠阈值：BV 从不调 SetOverlapThreshold，库内缺省闭源（09 §9.6.1 第 3 条）；取 HALCON 缺省 0.5（近似）
constexpr double kMaxOverlap = 0.5;
// 20261005 ZJH 形状匹配贪婪度：HALCON 缺省 0.9
constexpr double kGreediness = 0.9;
// 20261005 ZJH 几何模型按 BV 界面的缩放范围 [0.8, 1.2] 一次建好、按全角度建好，搜索时再下发 BV 的搜索角与缩放
// （BV 几何训练不设角度 / 尺度、每次搜索下发，06 §1.6(a) 第 7 条；HALCON 形状模型的角度 / 尺度范围要在建模时给）
constexpr double kGeoScaleMin = 0.8;
constexpr double kGeoScaleMax = 1.2;  // 20261031 ZJH 几何建模的缩放上限
// 20261005 ZJH 结果十字的半长（BV 结果十字 40×40，06 §1.14）
constexpr double kCrossHalf = 20.0;

// 20261005 ZJH 生效的单帧查找上限：参数规格已钳到 [100, 3000]，这里再兜一次底（急停 3 秒内停下的保证不能只靠界面）
Hlong effectiveTimeoutMs(int nTimeoutMs) {
    return static_cast<Hlong>(std::clamp(nTimeoutMs, 100, 3000));   // 20261005 ZJH 交回毫秒
}

// 20261007 ZJH P2-4a 「训练未成功」码：精定位工具的无粗定位版（方式 fixed）要几何、区域两个标志都真，不成报 −21「粗定位训练未成功」
//（102 BaseLineToolSearch 等）；其余同 101 的表（101 固定点 −22）
int untrainedCodeOf(int nToolType, bv::BvRoughMode mode) {
    if (bv::isFineToolType(nToolType) && mode == bv::BvRoughMode::Fixed) return bv::kErrFixLocate;   // 20261007 ZJH −21
    return bv::untrainedErrorOf(mode);                                                              // 20261007 ZJH −2 / −12 / −22
}

// 20261007 ZJH P2-4a 「定位失败」码：精定位工具的无粗定位版转灰失败记 −36（BV 借用找线未训练的码）；其余同 101 的表
int locateCodeOf(int nToolType, bv::BvRoughMode mode) {
    if (bv::isFineToolType(nToolType) && mode == bv::BvRoughMode::Fixed) return -36;   // 20261007 ZJH −36
    return bv::locateErrorOf(mode);                                                      // 20261007 ZJH −1 / −11 / −21
}

// 20261005 ZJH 一个点经「重心刚体 + 尺度」搬到当前图：x' = P_cog + s·R(θ)(x − cog)。θ 度、BV 正向
QPointF moveByCog(const QPointF& ptCogNow, double dThetaDeg, double dScale, const QPointF& ptCogRef, const QPointF& ptX) {
    const QPointF ptScaled(ptCogRef.x() + dScale * (ptX.x() - ptCogRef.x()), ptCogRef.y() + dScale * (ptX.y() - ptCogRef.y()));   // 20261005 ZJH 先绕重心缩放
    return bv::followPoint(ptCogNow, dThetaDeg, ptCogRef, ptScaled);   // 20261005 ZJH 再刚体搬运（followPoint 不乘尺度）
}

// 20261029 ZJH 全仓审核 P2d1 遗留核实（178° 实测）：HALCON 匹配报的 (row, col, φ[, s]) 是「vector_angle_to_rigid(参考重心, 0, 位姿)（再绕位姿缩放）」
// 这个**生成当前图的矩阵**的口径——它把参考重心按 point_2d 搬过去，而参考重心那个像素在当前图上的**物理位置**要按像素口径
// （affine_trans_pixel，即 abi::transformBasePoint）过同一个矩阵，两者差 (s·R(φ) − I)·(0.5, 0.5)：10° 内每轴不到 0.09 px，180° 约 1.41 px。
// 主点 / 第二点 / 匹配框都由重心位置经 followPoint 推出、base 也按「像素位置 +0.5」建矩阵，所以在源头换算一次，下游全部对上
// （换算后 base 恰好等于这个位姿矩阵本身——与 33灰度匹配 P2d1「直接用位姿、不 +0.5」殊途同归）。dPhiRad 是 HALCON 角（逆时针正）
// 20261029 ZJH 全仓审核 P3a：换算挪进 abi::poseOriginPixel，与形状匹配 / 灰度匹配共用一个函数。参考重心不再传——
// 位姿矩阵按「模型原点 (0,0) → 报的位置」建与按「参考重心 → 报的位置」建只差一个平移前置，同一个点的像素口径落点逐位相同
abi::BasePoint cogPixelOf(double dRow, double dCol, double dPhiRad, double dScale) {
    return abi::poseOriginPixel(dRow, dCol, dPhiRad, dScale);                            // 20261029 ZJH 重心那个像素的实际像素位置
}

// 20261005 ZJH 一组点的轴对齐外接框（BV 的 m_MatchRect = 匹配仿射框的外接框，清晰度复核在它上面算）
bv::BvRect boundingRectOf(const QVector<QPointF>& vecPts) {
    bv::BvRect r;                                                  // 20261005 ZJH 输出
    if (vecPts.isEmpty()) return r;                                // 20261005 ZJH 没有点：空框
    double dMinX = vecPts.first().x(), dMaxX = dMinX;              // 20261005 ZJH x 范围
    double dMinY = vecPts.first().y(), dMaxY = dMinY;              // 20261005 ZJH y 范围
    // 20261005 ZJH 逐点扩
    for (const QPointF& p : vecPts) {
        dMinX = std::min(dMinX, p.x()); dMaxX = std::max(dMaxX, p.x());   // 20261005 ZJH x
        dMinY = std::min(dMinY, p.y()); dMaxY = std::max(dMaxY, p.y());   // 20261005 ZJH y
    }
    r.dX = dMinX; r.dY = dMinY; r.dW = dMaxX - dMinX; r.dH = dMaxY - dMinY;   // 20261005 ZJH 左上 + 尺寸
    return r;                                                      // 20261005 ZJH 交回
}

// 20261005 ZJH 像素化框 → HALCON 区域（右下含边：gen_rectangle1(Top, Left, Bottom−1, Right−1)，09 §9 scRect 行）
HalconCpp::HRegion regionOf(const bv::BvPixelRect& p) {
    HalconCpp::HRegion h;                                          // 20261005 ZJH 输出
    // 20261031 ZJH 像素化框的右、下边是开边界，生成区域时各减 1
    h.GenRectangle1(static_cast<double>(p.nTop), static_cast<double>(p.nLeft),
                    static_cast<double>(p.nBottom - 1), static_cast<double>(p.nRight - 1));   // 20261005 ZJH double 重载（不经 Hlong 截断）
    return h;                                                      // 20261005 ZJH 交回
}

// 20261005 ZJH 训练域：框 ∩ 图 − 掩模（掩模 .hobj = 要忽略的像素）
HalconCpp::HRegion trainDomainOf(const HalconCpp::HRegion& hoBox, const HalconCpp::HImage& hoGray, const QString& strMask) {
    HalconCpp::HRegion hoDomain = hoBox.Intersection(hoGray.GetDomain());   // 20261005 ZJH 框与图求交
    // 20261005 ZJH 有掩模就扣掉
    if (!strMask.isEmpty()) {
        HalconCpp::HRegion hoMask;                                           // 20261005 ZJH 掩模区域
        hoMask.ReadRegion(abi::resolveRecipePath(strMask).toUtf8().constData());   // 20261005 ZJH 读盘（失败抛异常，由调用方转说明）
        hoDomain = hoDomain.Difference(hoMask);                              // 20261005 ZJH 扣除
    }
    return hoDomain;                                                         // 20261005 ZJH 交回
}

// 20261005 ZJH 十字叠加（两段折线）
void appendCross(QVector<abi::OverlayItem>* pOv, const QPointF& pt, abi::OverlayColor color) {
    abi::OverlayItem h;                                            // 20261005 ZJH 横
    h.kind = abi::OverlayKind::Polyline; h.color = color;          // 20261031 ZJH 折线，调用方给的配色
    // 20261031 ZJH 横线：中心左右各伸半长
    h.pts = {QPointF(pt.x() - kCrossHalf, pt.y()), QPointF(pt.x() + kCrossHalf, pt.y())};
    abi::OverlayItem v = h;                                        // 20261005 ZJH 竖
    // 20261031 ZJH 竖线：中心上下各伸半长
    v.pts = {QPointF(pt.x(), pt.y() - kCrossHalf), QPointF(pt.x(), pt.y() + kCrossHalf)};
    pOv->push_back(h);                                             // 20261005 ZJH 加横
    pOv->push_back(v);                                             // 20261005 ZJH 加竖
}

}   // namespace

// ============================================================================
// 20261005 ZJH 输出字段
// ============================================================================

QVector<abi::FieldDesc> BvRoughLocateTool::outputFields() const {
    // 20261031 ZJH 输出字段：主结果、辅助点、错误号与训练序号、全部结果的列表，以及基准、判定、检查项、叠加
    return {field("found", "找到", QMetaType::Bool),
            field("count", "个数", QMetaType::Int),
            field("x", "X（列）", QMetaType::Double, "px"),
            field("y", "Y（行）", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "°"),
            field("score", "分数", QMetaType::Double),
            field("aux0x", "辅助点 0 X", QMetaType::Double, "px"),        // 20261007 ZJH P2-4a 101 = 第二参考点；其余见各工具（06 §8）
            field("aux0y", "辅助点 0 Y", QMetaType::Double, "px"),   // 20261007 ZJH 辅助点 0 Y
            field("aux0angle", "辅助点 0 角度", QMetaType::Double, "°"),   // 20261007 ZJH 辅助点 0 角度（105 模式 0 区域版 = 粗定位角）
            field("aux1x", "辅助点 1 X", QMetaType::Double, "px"),        // 20261007 ZJH P2-4a 102 末点 / 103 线 1 中点 / 105 左下角 / 302 线 1 中点
            field("aux1y", "辅助点 1 Y", QMetaType::Double, "px"),   // 20261007 ZJH 辅助点 1 Y
            field("aux1angle", "辅助点 1 角度", QMetaType::Double, "°"),   // 20261007 ZJH 辅助点 1 角度（恒 0）
            field("aux2x", "辅助点 2 X", QMetaType::Double, "px"),        // 20261007 ZJH P2-4a 105 右下角 / 302 圆心
            field("aux2y", "辅助点 2 Y", QMetaType::Double, "px"),   // 20261007 ZJH 辅助点 2 Y
            field("aux2angle", "辅助点 2 角度", QMetaType::Double, "°"),   // 20261007 ZJH 辅助点 2 角度（恒 0）
            field("aux3x", "辅助点 3 X", QMetaType::Double, "px"),        // 20261007 ZJH P2-4a 105 右上角
            field("aux3y", "辅助点 3 Y", QMetaType::Double, "px"),   // 20261007 ZJH 辅助点 3 Y
            field("aux3angle", "辅助点 3 角度", QMetaType::Double, "°"),   // 20261007 ZJH 辅助点 3 角度（恒 0）
            field("auxMask", "辅助点掩码", QMetaType::Int),               // 20261007 ZJH P2-4a 这个结果实际带了哪几个辅助点（第 k 位 = aux k；对位端口按它拦）
            field("toolType", "工具类型", QMetaType::Int),                // 20261007 ZJH P2-4a 这一拍用的模板的 BV ToolType
            field("candidate", "候补号", QMetaType::Int),
            field("err", "错误号", QMetaType::Int),
            field("errText", "错误说明", QMetaType::QString),
            field("trainSeq", "训练序号", QMetaType::LongLong),
            field("product", "品种", QMetaType::Int),   // 20261006 ZJH P1-7 这一拍用的模板集：−1 = 顶层，0 起 = 该品种的（界面口径 +1）
            field("imageWidth", "定位图宽", QMetaType::Int, "px"),    // 20261007 ZJH P2-4b 取图变换之后的图宽（90° / 270° 与原图宽高互换；坐标都在这张图上）
            field("imageHeight", "定位图高", QMetaType::Int, "px"),   // 20261007 ZJH P2-4b 取图变换之后的图高
            // 20261005 ZJH 多结果（同序、第 i 个是同一个结果：同一个轴名 result；不是三个匹配的 instance 轴——本节点不当逐个检测的源）
            listField("xs", "全部 X", QMetaType::Double, "px", "result"),
            listField("ys", "全部 Y", QMetaType::Double, "px", "result"),
            listField("angles", "全部角度", QMetaType::Double, "°", "result"),
            listField("scores", "全部分数", QMetaType::Double, "", "result"),
            listField("aux0xs", "全部辅助点 0 X", QMetaType::Double, "px", "result"),
            listField("aux0ys", "全部辅助点 0 Y", QMetaType::Double, "px", "result"),
            listField("aux1xs", "全部辅助点 1 X", QMetaType::Double, "px", "result"),   // 20261007 ZJH P2-4a
            listField("aux1ys", "全部辅助点 1 Y", QMetaType::Double, "px", "result"),   // 20261007 ZJH P2-4a
            listField("aux2xs", "全部辅助点 2 X", QMetaType::Double, "px", "result"),   // 20261007 ZJH P2-4a
            listField("aux2ys", "全部辅助点 2 Y", QMetaType::Double, "px", "result"),
            listField("aux3xs", "全部辅助点 3 X", QMetaType::Double, "px", "result"),
            listField("aux3ys", "全部辅助点 3 Y", QMetaType::Double, "px", "result"),
            listField("bases", "全部位姿", QMetaType::QVariantList, "", "result"),
            field(abi::kFieldBase, "基准", QMetaType::UnknownType),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// ============================================================================
// 20261005 ZJH 训练
// ============================================================================

QString BvRoughLocateTool::digestOf(const bv::BvRoughTemplate& cfg) {
    // 20261005 ZJH 公共部分：方式、训练图路径、转灰通道（%.17g 保证 double 逐位可比）
    QString s = bv::modeText(cfg.mode) + QLatin1Char('|') + cfg.strRefImage + QLatin1Char('|') + bv::channelText(cfg.channel);
    auto num = [](double d) { return QString::number(d, 'g', 17); };   // 20261005 ZJH 浮点 → 逐位文本
    // 20261031 ZJH 按方式追加各自的训练输入
    switch (cfg.mode) {
    case bv::BvRoughMode::Region: {  // 20261031 ZJH 区域：像素化训练框、掩模、层数、训练角
        const bv::BvPixelRect p = bv::pixelize(cfg.patternRect);       // 20261005 ZJH 像素化后的训练框（像素一样就是同一个模板）
        s += QStringLiteral("|%1,%2,%3,%4|").arg(p.nLeft).arg(p.nTop).arg(p.nRight).arg(p.nBottom);      // 20261031 ZJH 训练框四边（左、上、右、下）
        // 20261031 ZJH 再拼掩模路径、金字塔层数，训练角按逐位文本拼
        s += cfg.strMaskFile + QLatin1Char('|') + QString::number(cfg.nCoarseScale)
           + QLatin1Char('|') + num(cfg.dTrainAngleLow) + QLatin1Char('|') + num(cfg.dTrainAngleHigh);   // 20261005 ZJH 掩模、层数、训练角
        break;
    }
    case bv::BvRoughMode::Geometry: {  // 20261031 ZJH 几何：仿射框、掩模与三个几何参数
        const bv::BvAffineRect& a = cfg.quickRect;                      // 20261005 ZJH 仿射框
        // 20261031 ZJH 仿射框的中心、长宽、旋转与斜切，逐位文本
        s += QLatin1Char('|') + num(a.dCenterX) + QLatin1Char(',') + num(a.dCenterY) + QLatin1Char(',') + num(a.dXLength)
           + QLatin1Char(',') + num(a.dYLength) + QLatin1Char(',') + num(a.dXRotation) + QLatin1Char(',') + num(a.dSkew);
        // 20261031 ZJH 再拼掩模路径、颗粒度、对比度阈值与最短轮廓长度
        s += QLatin1Char('|') + cfg.strMaskFile + QLatin1Char('|') + num(cfg.dGrau) + QLatin1Char('|')
           + QString::number(cfg.nNoiseThre) + QLatin1Char('|') + QString::number(cfg.nLengthThre);   // 20261005 ZJH 掩模与三个几何参数
        break;
    }
    case bv::BvRoughMode::Fixed:  // 20261031 ZJH 固定点：没有模型
        break;   // 20261005 ZJH 固定点没有模型：方式 + 训练图就够了
    }
    // 20261007 ZJH P2-4a 105 的检查模板也从这张训练图训：它的训练输入进摘要（摘要相同就共用模型，检查模型随之共用）
    if (cfg.nToolType == bv::kBvToolType105) {
        const bv::BvCheckTool& k = bv::fineOf(cfg).check;                    // 20261007 ZJH 检查工具
        if (k.bEnable && k.mode != bv::BvRoughMode::Fixed) s += QStringLiteral("|check:") + digestOf(bv::checkTemplateOf(cfg, k));   // 20261007 ZJH 递归一层（检查模板是 101）
    }
    return s;   // 20261005 ZJH 交回摘要
}

// 20261031 ZJH 训练框四角：区域取轴对齐框、几何取仿射框，固定点为空
QVector<QPointF> BvRoughLocateTool::trainBoxOf(const bv::BvRoughTemplate& cfg) {
    // 20261031 ZJH 按方式取框
    switch (cfg.mode) {
    case bv::BvRoughMode::Region: {  // 20261031 ZJH 区域：轴对齐训练框
        const bv::BvRect& r = cfg.patternRect;                          // 20261005 ZJH 轴对齐训练框
        return {QPointF(r.dX, r.dY), QPointF(r.dX + r.dW, r.dY), QPointF(r.dX + r.dW, r.dY + r.dH), QPointF(r.dX, r.dY + r.dH)};   // 20261005 ZJH 左上起顺时针
    }
    case bv::BvRoughMode::Geometry: {  // 20261031 ZJH 几何：仿射训练框
        const bv::BvAffineRect& a = cfg.quickRect;                      // 20261005 ZJH 仿射训练框（斜切按 0）
        const double dC = std::cos(a.dXRotation), dS = std::sin(a.dXRotation);   // 20261005 ZJH x 轴方向 (cos, sin)（BV 正向）
        const double dHx = a.dXLength * 0.5, dHy = a.dYLength * 0.5;   // 20261005 ZJH 半长
        // 20261005 ZJH 角点 = 中心 ± hx·ux ± hy·uy，ux = (c, s)、uy = (−s, c)
        auto corner = [&](double dU, double dV) { return QPointF(a.dCenterX + dU * dC - dV * dS, a.dCenterY + dU * dS + dV * dC); };
        return {corner(-dHx, -dHy), corner(dHx, -dHy), corner(dHx, dHy), corner(-dHx, dHy)};   // 20261005 ZJH 四角
    }
    case bv::BvRoughMode::Fixed:  // 20261031 ZJH 固定点：没有训练框
        break;   // 20261005 ZJH 固定点没有训练框
    }
    return {};   // 20261005 ZJH 空
}

// 20261031 ZJH 用训练图训练一个模板：转灰、按方式建 NCC 或形状模型并记下重心与清晰度，105 另训检查模型。成功才写 pOut
bool BvRoughLocateTool::trainSlot(const bv::BvRoughTemplate& cfg, BvSlotState* pOut, QString* pErr) const {
    BvSlotState s;                                                         // 20261005 ZJH 新状态（成功才交出）
    s.bConfigured = true;                                                  // 20261005 ZJH 能走到训练的都配置了
    s.mode = cfg.mode;                                                     // 20261005 ZJH 记下方式
    s.strDigest = digestOf(cfg);                                           // 20261005 ZJH 记下输入摘要
    try {  // 20261031 ZJH 读图与建模的 HALCON 异常在末尾统一接
        HalconCpp::HImage hoRef;                                           // 20261005 ZJH 训练图
        hoRef.ReadImage(abi::resolveRecipePath(cfg.strRefImage).toUtf8().constData());   // 20261005 ZJH 读盘（BV 的 Model.bmp）
        HalconCpp::HImage hoGray;                                          // 20261005 ZJH 转灰后的训练图
        QString strConv;                                                   // 20261005 ZJH 转灰失败原因
        // 20261005 ZJH 训练图与搜索图按同一通道转灰（06 §1.5 最后一句）
        if (!bv::toProcessImage(hoRef, cfg.channel, &hoGray, &strConv)) {
            // 20261031 ZJH 报训练图转灰失败
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateTool", "训练图转灰失败：%1").arg(strConv);
            return false;                                                  // 20261005 ZJH 失败
        }
        s.strGrayType = QString::fromUtf8(hoGray.GetImageType()[0].S().Text());   // 20261005 ZJH 记下像素类型（查找图要同型）
        // 20261031 ZJH 按方式训练
        switch (cfg.mode) {
        case bv::BvRoughMode::Fixed:  // 20261031 ZJH 固定点：不建模型
            break;   // 20261005 ZJH 固定点：训练只是确认有训练图（BV FixToolTrain 恒成功，搜索时主点按搜索图算）
        case bv::BvRoughMode::Region: {  // 20261031 ZJH 区域：建 NCC 模型
            const bv::BvPixelRect pr = bv::pixelize(cfg.patternRect);      // 20261005 ZJH 训练框取整到像素（scRect 规则）
            const HalconCpp::HRegion hoDomain = trainDomainOf(regionOf(pr), hoGray, cfg.strMaskFile);   // 20261005 ZJH 训练域
            // 20261005 ZJH 训练域重心 = HALCON NCC 模型的缺省原点；查找返回的就是它的位置，参考点由它推出（不改模型原点：模型可在候补间共享、改参考点不用重训）
            if (hoDomain.AreaCenter(&s.dCogRow, &s.dCogCol) <= 0) {
                // 20261031 ZJH 报区域训练框在图外或被掩模全部挡掉
                if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateTool", "区域训练框落在训练图外（或被掩模全部挡掉）");
                return false;                                              // 20261005 ZJH 失败
            }
            const HalconCpp::HImage hoTpl = hoGray.ReduceDomain(hoDomain);  // 20261005 ZJH 模板 = 训练域里的灰度
            // 20261005 ZJH create_ncc_model：金字塔层数 = CoarseScale（太大时 HALCON 自动减层，实测 7→6）；角度在训练时固化：
            // BV [lo, hi]（顺时针正）→ HALCON 起始 −hi、跨度 hi−lo（逆时针正）；lo == hi 时跨度 0 即单角度（= SetDofNominalRotate）。
            // 角度步长取 auto：实测比手给更细的步长插值更准（200×200 纹理模板 auto 0.007°，0.2° 步长反而 0.06°）
            s.hoNcc.CreateNccModel(hoTpl, HalconCpp::HTuple(static_cast<Hlong>(cfg.nCoarseScale)),
                                   -cfg.dTrainAngleHigh * kDegToRad, (cfg.dTrainAngleHigh - cfg.dTrainAngleLow) * kDegToRad,
                                   HalconCpp::HTuple("auto"), HalconCpp::HString("use_polarity"));
            double dSharp = 0.0;                                           // 20261005 ZJH 训练清晰度
            // 20261005 ZJH 清晰度在训练框上算（BaseRoughSearchTool.cpp:1713）；算不出或为 0 记 1（:1726）
            s.dTrainSharp = (bv::sharpnessOf(hoGray, pr, &dSharp) && dSharp > 0.0) ? dSharp : 1.0;
            break;
        }
        case bv::BvRoughMode::Geometry: {  // 20261031 ZJH 几何：建可缩放的形状模型
            const bv::BvAffineRect& a = cfg.quickRect;                     // 20261005 ZJH 几何训练框
            HalconCpp::HRegion hoBox;                                      // 20261005 ZJH 旋转矩形区域
            hoBox.GenRectangle2(a.dCenterY, a.dCenterX, -a.dXRotation, a.dXLength * 0.5, a.dYLength * 0.5);   // 20261005 ZJH BV 角取反 = HALCON phi；斜切按 0（D-064）
            const HalconCpp::HRegion hoDomain = trainDomainOf(hoBox, hoGray, cfg.strMaskFile);   // 20261005 ZJH 训练域
            // 20261005 ZJH 训练域为空
            if (hoDomain.AreaCenter(&s.dCogRow, &s.dCogCol) <= 0) {
                // 20261031 ZJH 报几何训练框在图外或被掩模全部挡掉
                if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateTool", "几何训练框落在训练图外（或被掩模全部挡掉）");
                return false;                                              // 20261005 ZJH 失败
            }
            const HalconCpp::HImage hoTpl = hoGray.ReduceDomain(hoDomain);  // 20261005 ZJH 模板
            // 20261005 ZJH 近似映射（D-063）：NoiseThre → Contrast 上下阈值、LengthThre → min_size；MinContrast 取一半（须 < Contrast）；
            // Grau 不映射（金字塔层数 auto）。角度全周、尺度 [0.8,1.2] 建模，搜索时按 BV 的搜索角 / 缩放下发
            const Hlong nNoise = static_cast<Hlong>(cfg.nNoiseThre);        // 20261005 ZJH 对比度
            const Hlong nMinSize = static_cast<Hlong>(std::max(1, cfg.nLengthThre));   // 20261005 ZJH 最短轮廓（HALCON 要 ≥ 1）
            const Hlong nMinContrast = std::max<Hlong>(0, std::min<Hlong>(nNoise - 1, nNoise / 2));   // 20261005 ZJH 最小对比度
            HalconCpp::HTuple htContrast;                                  // 20261005 ZJH [low, high, min_size]
            htContrast.Append(nNoise);                                     // 20261005 ZJH 下阈值
            htContrast.Append(nNoise);                                     // 20261005 ZJH 上阈值（单阈值）
            htContrast.Append(nMinSize);                                   // 20261005 ZJH 最短轮廓
            // 20261031 ZJH 全周角度、0.8 到 1.2 缩放建模，层数与步长自动，带极性，对比度按上面三项
            s.hoShape.CreateScaledShapeModel(hoTpl, HalconCpp::HTuple("auto"), -bv::kBvPi, 2.0 * bv::kBvPi, HalconCpp::HTuple("auto"),
                                             kGeoScaleMin, kGeoScaleMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"),
                                             HalconCpp::HString("use_polarity"), htContrast, HalconCpp::HTuple(nMinContrast));
            double dSharp = 0.0;                                           // 20261005 ZJH 训练清晰度
            const bv::BvPixelRect pb = bv::pixelize(boundingRectOf(trainBoxOf(cfg)));   // 20261005 ZJH 仿射框的外接框（BaseRoughSearchTool 几何训练同法）
            s.dTrainSharp = (bv::sharpnessOf(hoGray, pb, &dSharp) && dSharp > 0.0) ? dSharp : 1.0;   // 20261005 ZJH 算不出记 1
            break;
        }
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读图或建模出错
        if (pErr) *pErr = halconErrorText(e);                              // 20261005 ZJH 原文 + 出错算子
        return false;                                                      // 20261005 ZJH 失败
    }
    s.bTrained = true;                                                     // 20261005 ZJH 训好了
    // 20261007 ZJH P2-4a 105 检查工具开着：在同一张训练图上另训检查模型（BV QuickToolTrain1 / PatternToolTrain1，训的也是主训练图，没有 Model1.bmp）。
    // 训不成不挡主模板，留一个未训练的状态带原因、运行时报 −42 / −52（ConfigError）。20261007 ZJH 评审 A5：BV 加载时 Model1.* 读不成是整份模板加载失败
    //（导入时 loadModelDir 照此要求 Model1.* 在，D-181）；这里只剩画布上改出来的检查模板训不成的情形
    if (cfg.nToolType == bv::kBvToolType105) {
        const bv::BvCheckTool& k = bv::fineOf(cfg).check;                  // 20261007 ZJH 检查工具
        if (k.bEnable && k.mode != bv::BvRoughMode::Fixed) {   // 20261007 ZJH 开着且有方式才训
            const bv::BvRoughTemplate tc = bv::checkTemplateOf(cfg, k);    // 20261007 ZJH 检查模板（当 101 训）
            BvSlotState c;                                                 // 20261007 ZJH 检查模型
            QString strCheckErr;                                           // 20261007 ZJH 训练失败原因
            if (!trainSlot(tc, &c, &strCheckErr)) {   // 20261007 ZJH 训不成：留未训练状态（运行时报 −42 / −52）
                c = BvSlotState();                                         // 20261007 ZJH 未训练
                c.bConfigured = true;                                      // 20261007 ZJH 配置了
                c.mode = k.mode;                                           // 20261007 ZJH 方式（报 −42 / −52 用）
                c.strDigest = digestOf(tc);                                // 20261007 ZJH 摘要
                c.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "检查模板训练失败：%1").arg(strCheckErr);   // 20261007 ZJH 原因
            }
            s.pCheck = std::make_shared<const BvSlotState>(c);             // 20261007 ZJH 挂到主模板上
        }
    }
    *pOut = s;                                                             // 20261005 ZJH 交出
    return true;                                                           // 20261005 ZJH 成功
}

// ============================================================================
// 20261006 ZJH P1-7 品种模板的懒训练与缓存
// ============================================================================

const BvSlotState* BvRoughLocateTool::findTrained(const QString& strDigest) const {
    // 20261006 ZJH 先看顶层（导入时顶层 = 来源品种那一套，常与某个品种的同内容）
    for (const BvSlotState& s : m_arrSlots) {
        if (s.bTrained && s.strDigest == strDigest) return &s;            // 20261006 ZJH 找到
    }
    // 20261006 ZJH 再看各品种的缓存（BV「复制品种」后两个品种的模板常逐字相同）
    for (auto it = m_mapProductCache.cbegin(); it != m_mapProductCache.cend(); ++it) {
        // 20261031 ZJH 这个品种缓存里的五个模板逐个比
        for (const BvSlotState& s : it->arrSlots) {
            if (s.bTrained && s.strDigest == strDigest) return &s;        // 20261006 ZJH 找到
        }
    }
    return nullptr;                                                        // 20261006 ZJH 没有
}

// 20261031 ZJH 品种缓存淘汰到最多剩 nKeep 个，最久没用的先走
void BvRoughLocateTool::evictProducts(int nKeep) {
    // 20261006 ZJH 多出来就逐个淘汰最久没用的（品种数 ≤ 64，线性找最小即可）
    while (m_mapProductCache.size() > std::max(0, nKeep)) {
        auto itOld = m_mapProductCache.begin();                            // 20261006 ZJH 最久没用的
        // 20261031 ZJH 线性找最后使用时刻最早的那个
        for (auto it = m_mapProductCache.begin(); it != m_mapProductCache.end(); ++it) {
            if (it->nLastUse < itOld->nLastUse) itOld = it;                // 20261006 ZJH 更久
        }
        m_mapProductCache.erase(itOld);                                    // 20261006 ZJH 淘汰（模型句柄引用计数，别处共用着的不会被放掉）
    }
}

// 20261031 ZJH 新参数生效前清理品种缓存：品种没了整个丢，摘要变了的模板复位
void BvRoughLocateTool::pruneProductCache(const BvRoughLocateParams& next) {
    // 20261006 ZJH 逐个缓存着的品种看新参数
    for (auto it = m_mapProductCache.begin(); it != m_mapProductCache.end();) {
        const BvTemplateSet* pSet = next.productSet(it.key());             // 20261006 ZJH 新参数里这个品种的模板集
        // 20261006 ZJH 品种模板里没了：整个丢掉
        if (pSet == nullptr) {
            it = m_mapProductCache.erase(it);  // 20261031 ZJH 删掉并取到下一个
            continue;
        }
        // 20261006 ZJH 逐个模板：摘要变了的复位成「没算过」（只让变了的失效）
        for (int j = 0; j < bv::kBvCandidateCount; ++j) {
            BvSlotState& s = it->arrSlots[static_cast<size_t>(j)];        // 20261006 ZJH 缓存的状态
            if (s.strDigest.isEmpty()) continue;                           // 20261006 ZJH 还没算过：不用管
            // 20261031 ZJH 这个模板按新参数的摘要，没配置的记成未配置标记
            const QString strNew = pSet->arrConfigured[static_cast<size_t>(j)] ? digestOf(pSet->arrSlots[static_cast<size_t>(j)])
                                                                               : QStringLiteral("<unconfigured>");   // 20261006 ZJH 新摘要
            if (strNew != s.strDigest) s = BvSlotState();                  // 20261006 ZJH 变了：复位（放掉旧模型）
        }
        ++it;                                                              // 20261006 ZJH 下一个
    }
}

// 20261031 ZJH 点了训练时，只把编辑记账那一份没训成的缓存复位，下次用到时重试
void BvRoughLocateTool::retryFailedEditSlot(const BvRoughLocateParams& next) {
    // 20261007 ZJH P2-5a 复审 Minor 5：editSlot 形如 "品种下标/槽号"（界面的编辑缓冲记账，运行不看）；认不出 / 顶层（−1）就什么都不做
    const QStringList lst = next.editSlot().trimmed().split(QLatin1Char('/'));   // 20261007 ZJH 两段
    if (lst.size() != 2) return;                                           // 20261007 ZJH 没记账 / 格式不对
    bool bOk1 = false, bOk2 = false;                                       // 20261007 ZJH 是不是整数
    const int nProduct = lst.at(0).toInt(&bOk1);                           // 20261007 ZJH 品种下标
    const int j = lst.at(1).toInt(&bOk2);                                  // 20261007 ZJH 槽号
    if (!bOk1 || !bOk2 || nProduct < 0 || j < 0 || j >= bv::kBvCandidateCount) return;   // 20261007 ZJH 越界：不动
    const auto it = m_mapProductCache.find(nProduct);                     // 20261007 ZJH 这个品种的缓存
    if (it == m_mapProductCache.end()) return;                             // 20261007 ZJH 还没缓存过：下次用到本来就会训
    BvSlotState& s = it->arrSlots[static_cast<size_t>(j)];                // 20261007 ZJH 那一份的状态
    // 20261007 ZJH 只作废「算过而没训成」的（训练失败 / 没训练图 / 没配置）：训好的模型原样留着——输入没变，重训也是同一个模型
    if (!s.strDigest.isEmpty() && !s.bTrained) s = BvSlotState();         // 20261007 ZJH 复位成「没算过」：下次用到时按同一输入重试
}

// 20261031 ZJH 品种缓存里摘要与当前配置对得上的状态，只查不训，没有返回空
const BvSlotState* BvRoughLocateTool::cachedProductSlot(int nProduct, int j, const BvTemplateSet& set) const {
    const auto it = m_mapProductCache.constFind(nProduct);                // 20261006 ZJH 这个品种的缓存
    if (it == m_mapProductCache.cend() || j < 0 || j >= bv::kBvCandidateCount) return nullptr;   // 20261006 ZJH 没有
    const BvSlotState& cur = it->arrSlots[static_cast<size_t>(j)];        // 20261006 ZJH 缓存的状态
    // 20261031 ZJH 当前配置的摘要，没配置的记成未配置标记
    const QString strDigest = set.arrConfigured[static_cast<size_t>(j)] ? digestOf(set.arrSlots[static_cast<size_t>(j)])
                                                                        : QStringLiteral("<unconfigured>");   // 20261006 ZJH 当前配置的摘要
    return (!cur.strDigest.isEmpty() && cur.strDigest == strDigest) ? &cur : nullptr;   // 20261006 ZJH 对得上才算
}

// 20261031 ZJH 品种模板 j 的训练状态：命中缓存直接用，否则共用已训好的同摘要模型或就地训练，结果记进缓存
BvSlotState BvRoughLocateTool::productSlot(int nProduct, int j, const BvTemplateSet& set) {
    const size_t uj = static_cast<size_t>(std::clamp(j, 0, bv::kBvCandidateCount - 1));   // 20261006 ZJH 模板号（调用方已保证 0..4，再兜一次）
    auto it = m_mapProductCache.find(nProduct);                            // 20261006 ZJH 这个品种的缓存
    // 20261006 ZJH 新品种：先按上限腾出一个位置（淘汰最久没用的）再建
    if (it == m_mapProductCache.end()) {
        evictProducts(m_params.productCacheMax() - 1);                     // 20261006 ZJH 腾位置
        it = m_mapProductCache.insert(nProduct, BvProductCache());         // 20261006 ZJH 建
    }
    it->nLastUse = ++m_nUseTick;                                           // 20261006 ZJH 记一次使用（LRU）
    BvSlotState& cur = it->arrSlots[uj];                                   // 20261006 ZJH 缓存的状态
    const bool bConf = set.arrConfigured[uj];                              // 20261006 ZJH 配置了没有
    const bv::BvRoughTemplate& cfg = set.arrSlots[uj];                     // 20261006 ZJH 它的配置
    const QString strDigest = bConf ? digestOf(cfg) : QStringLiteral("<unconfigured>");   // 20261006 ZJH 训练输入摘要
    // 20261006 ZJH 命中：同一份输入算过（训成、训失败、没配置、没训练图都算——同一份输入不反复重试）
    if (!cur.strDigest.isEmpty() && cur.strDigest == strDigest) return cur;
    BvSlotState s;                                                         // 20261006 ZJH 新状态
    s.bConfigured = bConf;                                                 // 20261006 ZJH 配置与否
    s.strDigest = strDigest;                                               // 20261006 ZJH 摘要
    s.mode = cfg.mode;                                                     // 20261006 ZJH 方式（未训练时错误号按它取）
    // 20261006 ZJH 没配置的候补：空槽（选中它时报 −12）
    if (!bConf) {
        // 20261031 ZJH 原因：这个品种的这个候补没配置（品种号按 1 起）
        s.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "品种 %1 的候补 %2 没有配置").arg(nProduct + 1).arg(j);
        cur = s;                                                           // 20261006 ZJH 记下
        return cur;                                                        // 20261006 ZJH 交回
    }
    // 20261006 ZJH 没有训练图：未训练
    if (cfg.strRefImage.isEmpty()) {
        // 20261031 ZJH 原因：这个品种的这个模板没有训练图
        s.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "品种 %1 的模板 %2 没有训练图（refImage 为空）").arg(nProduct + 1).arg(j);
        cur = s;                                                           // 20261006 ZJH 记下
        return cur;                                                        // 20261006 ZJH 交回
    }
    // 20261006 ZJH 已有同一份输入训好的模型（顶层或别的品种）：共用，不另训（句柄引用计数）
    if (const BvSlotState* pShared = findTrained(strDigest)) {
        cur = *pShared;                                                    // 20261006 ZJH 共用（训练序号也同一个：是同一份模型）
        return cur;                                                        // 20261006 ZJH 交回
    }
    QString strErr;                                                        // 20261006 ZJH 训练失败原因
    // 20261006 ZJH 就地训练（调用方把耗时计入这一帧的单帧上限）
    if (!trainSlot(cfg, &s, &strErr)) {
        BvSlotState f;                                                     // 20261006 ZJH 失败槽
        f.bConfigured = true;                                              // 20261006 ZJH 配置了
        f.strDigest = strDigest;                                           // 20261006 ZJH 同一份输入不反复重试（点「训练」或改参数才重来）
        f.mode = cfg.mode;                                                 // 20261006 ZJH 方式
        // 20261031 ZJH 原因：训练失败，带品种、模板号与原文
        f.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "品种 %1 的模板 %2 训练失败：%3").arg(nProduct + 1).arg(j).arg(strErr);
        QZ_LOGW("BvRoughLocate", f.strNoModelReason);                      // 20261006 ZJH 记一笔（帧循环里只在第一次失败时记：之后命中缓存）
        cur = f;                                                           // 20261006 ZJH 记下
        return cur;                                                        // 20261006 ZJH 交回
    }
    s.nTrainSeq = ++m_nTrainSerial;                                        // 20261006 ZJH 分配训练序号
    cur = s;                                                               // 20261006 ZJH 记下
    return cur;                                                            // 20261006 ZJH 交回
}

// 20261031 ZJH 顶层模板 j 的训练状态：分品种节点的顶层懒训练，待训练的此时才训
BvSlotState BvRoughLocateTool::topSlot(int j) {
    BvSlotState& cur = m_arrSlots[static_cast<size_t>(std::clamp(j, 0, bv::kBvCandidateCount - 1))];   // 20261007 ZJH 顶层的这个槽（下标兜底）
    // 20261007 ZJH 算过（训成 / 训失败 / 没配置 / 没训练图都记了摘要）或根本没配置：原样交回
    if (!cur.strDigest.isEmpty() || !cur.bConfigured) return cur;
    const bv::BvRoughTemplate& cfg = m_params.slot(j);                     // 20261007 ZJH 它的配置
    const QString strDigest = digestOf(cfg);                               // 20261007 ZJH 训练输入摘要
    // 20261007 ZJH 已有同一份输入训好的模型（某个品种的缓存，导入时顶层常与某个品种同内容）：共用，不另训
    if (const BvSlotState* pShared = findTrained(strDigest)) {
        cur = *pShared;                                                    // 20261007 ZJH 共用（训练序号也同一个）
        return cur;                                                        // 20261007 ZJH 交回
    }
    BvSlotState s;                                                         // 20261007 ZJH 新状态
    QString strErr;                                                        // 20261007 ZJH 训练失败原因
    // 20261007 ZJH 就地训练（调用方把耗时计入这一帧的单帧上限，同品种的懒训练）
    if (!trainSlot(cfg, &s, &strErr)) {
        BvSlotState f;                                                     // 20261007 ZJH 失败槽
        f.bConfigured = true;                                              // 20261007 ZJH 配置了
        f.strDigest = strDigest;                                           // 20261007 ZJH 同一份输入不反复重试（改参数才重来）
        f.mode = cfg.mode;                                                 // 20261007 ZJH 方式
        f.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "模板 %1 训练失败：%2").arg(j).arg(strErr);   // 20261007 ZJH 原因
        QZ_LOGW("BvRoughLocate", f.strNoModelReason);                      // 20261007 ZJH 记一笔（之后命中摘要不再记）
        cur = f;                                                           // 20261007 ZJH 记下
        return cur;                                                        // 20261007 ZJH 交回
    }
    s.nTrainSeq = ++m_nTrainSerial;                                        // 20261007 ZJH 分配训练序号
    cur = s;                                                               // 20261007 ZJH 记下
    return cur;                                                            // 20261007 ZJH 交回
}

// 20261031 ZJH 装参数：校验后逐个模板比训练输入摘要，只重训变了的，点了训练则全部重训。改参引起的训练失败整份拒收，最后处理品种缓存并落地
bool BvRoughLocateTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    BvRoughLocateParams next;                                              // 20261005 ZJH 新参数
    // 20261005 ZJH 校验不过：什么都不变。20261006 ZJH P1-7 品种模板文本没变就沿用当前生效参数的解析结果（每拍临时参数一拍两次 applyParams）
    if (!next.fromSet(params, pErr, m_bParamsEverSet ? &m_params : nullptr)) return false;
    const bool bFirst = !m_bParamsEverSet;                                 // 20261005 ZJH 第一次（装配方）不算一次点击
    const bool bForce = !bFirst && next.trainRequest() != m_params.trainRequest();   // 20261005 ZJH 点了「训练」：全部重训
    // 20261005 ZJH 点了训练却没有训练图：明确拒绝（与灰度匹配同一口径）
    if (bForce && next.slot(0).strRefImage.isEmpty()) {
        // 20261031 ZJH 报点了训练却没有训练图
        if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateTool", "训练计数递增了但训练图为空，无法训练");
        return false;                                                      // 20261005 ZJH 拒绝
    }
    std::array<BvSlotState, bv::kBvCandidateCount> arrNew = m_arrSlots;   // 20261005 ZJH 在副本上训，全部成功才换上
    qint64 nSerial = m_nTrainSerial;                                       // 20261005 ZJH 训练序号计数（副本）
    // 20261007 ZJH P2-5a 评审 M1：分品种的节点（品种模板非空）顶层五个槽**懒训练**——顶层只是调机态画布的编辑缓冲（R-120），
    // 产线每拍按品种取模板（product ≥ 0）根本不用它；界面每改一个键就在工位线程里把顶层重训一遍，白白占着产线的两拍间隙。
    // 改成：这里只记「待训练」（摘要留空、配置与方式照记），只在画布试跑（product = −1）用到时才训（topSlot）。
    // 代价：顶层训练图坏了不再在 applyParams 当场拒收整份参数，改在试跑那一拍报未训练（品种的那一套本来就是这个口径）
    const bool bLazyTop = next.hasProductSets();                           // 20261007 ZJH 顶层懒训练
    // 20261005 ZJH 五个模板逐个看：输入没变就原样留着——这就是「候补全部预训、切换只改下标」：切 candidate 不进任何一个分支
    for (int j = 0; j < bv::kBvCandidateCount; ++j) {
        const bool bConf = next.slotConfigured(j);                         // 20261005 ZJH 这个候补配置了没有
        const bv::BvRoughTemplate& cfg = next.slot(j);                     // 20261005 ZJH 它的配置
        const QString strDigest = bConf ? digestOf(cfg) : QStringLiteral("<unconfigured>");   // 20261005 ZJH 输入摘要
        BvSlotState& cur = arrNew[static_cast<size_t>(j)];                // 20261005 ZJH 槽
        if (!bForce && strDigest == cur.strDigest) continue;               // 20261005 ZJH 输入没变：不重训
        // 20261007 ZJH P2-5a 评审 M1：懒训练的顶层——配置了、有训练图的槽只记「待训练」（摘要空 = 还没算过，topSlot 用到时再训）；
        // 没配置 / 没训练图的照下面原样记（不训练，代价为零）
        if (bLazyTop && bConf && !cfg.strRefImage.isEmpty()) {
            BvSlotState p;                                                 // 20261007 ZJH 待训练状态
            p.bConfigured = true;                                          // 20261007 ZJH 配置了（候补循环据此不跳过）
            p.mode = cfg.mode;                                             // 20261007 ZJH 方式（未训练时错误号按它取）
            cur = p;                                                       // 20261007 ZJH 换上（旧模型放掉；摘要空 = 待训练）
            continue;                                                      // 20261007 ZJH 下一个
        }
        BvSlotState s;                                                     // 20261005 ZJH 这个槽的新状态
        s.bConfigured = bConf;                                             // 20261005 ZJH 配置与否
        s.strDigest = strDigest;                                           // 20261005 ZJH 摘要
        s.mode = cfg.mode;                                                 // 20261005 ZJH 方式（未训练时错误号按它取）
        // 20261005 ZJH 没配置的候补：留一个「未配置」的空槽（选中它时报 −12）
        if (!bConf) {
            // 20261031 ZJH 原因：候补没有配置
            s.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "候补 %1 没有配置").arg(j);
            cur = s;                                                       // 20261005 ZJH 换上
            continue;                                                      // 20261005 ZJH 下一个
        }
        // 20261005 ZJH 没有训练图：未训练（不是错误——用户可能还没取图；run 时报 −2 / −12 / −22）
        if (cfg.strRefImage.isEmpty()) {
            // 20261031 ZJH 原因：没有训练图
            s.strNoModelReason = QCoreApplication::translate("BvRoughLocateTool", "没有训练图（refImage 为空）");
            cur = s;                                                       // 20261005 ZJH 换上
            continue;                                                      // 20261005 ZJH 下一个
        }
        QString strErr;                                                    // 20261005 ZJH 训练错误
        // 20261005 ZJH 训练
        if (!trainSlot(cfg, &s, &strErr)) {
            // 20261005 ZJH 用户改动触发的训练失败：拒绝整份参数，状态一个字不变（界面回显原因）
            if (!bFirst) {
                // 20261031 ZJH 报这个模板训练失败
                if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateTool", "模板 %1 训练失败：%2").arg(j).arg(strErr);
                return false;                                              // 20261005 ZJH 拒绝
            }
            // 20261005 ZJH 装配方时训不成：不挡整条流程装载，这个槽记为未训练（run 时报错号并附原因）
            BvSlotState f;                                                 // 20261005 ZJH 失败槽
            f.bConfigured = true;                                          // 20261005 ZJH 配置了
            f.strDigest = strDigest;                                       // 20261005 ZJH 同一份输入不反复重试（点「训练」才重来）
            f.mode = cfg.mode;                                             // 20261005 ZJH 方式
            f.strNoModelReason = strErr;                                   // 20261005 ZJH 原因
            cur = f;                                                       // 20261005 ZJH 换上
            continue;                                                      // 20261005 ZJH 下一个
        }
        s.nTrainSeq = ++nSerial;                                           // 20261005 ZJH 分配训练序号
        cur = s;                                                           // 20261005 ZJH 换上
    }
    // ---- 20261006 ZJH P1-7 品种缓存：点了「训练」全部作废（下次用到时重训）；品种模板改了只让变了的失效；上限调小立即淘汰 ----
    // 20261007 ZJH P2-5a 复审 Minor 5（D-210）：分品种的节点点「训练」（界面只在训练输入没变时才递增，评审 M1）——只把 editSlot 记的那一份
    // **没训成**的缓存作废重试；训好的模型、别的品种一概不动（原来全部品种作废、各自在产线帧里重训）
    if (bForce && next.hasProductSets()) {
        retryFailedEditSlot(next);                                         // 20261007 ZJH 只重试写回目标那一份
        if (next.productsText() != m_params.productsText()) pruneProductCache(next);   // 20261007 ZJH 同一批里品种模板也改了：照常只让变了的失效
    } else if (bForce) {  // 20261031 ZJH 点了训练且不分品种：品种缓存全部清掉
        m_mapProductCache.clear();                                         // 20261006 ZJH 全部重训（懒：用到时）
    } else if (next.productsText() != m_params.productsText()) {           // 20261031 ZJH 没点训练但品种模板改了
        pruneProductCache(next);                                           // 20261006 ZJH 只让变了的失效
    }
    evictProducts(next.productCacheMax());                                 // 20261006 ZJH 按新上限淘汰
    // 20261005 ZJH 全部完成：落地
    m_params = next;                                                       // 20261005 ZJH 参数
    m_arrSlots = arrNew;                                                   // 20261005 ZJH 模型
    m_nTrainSerial = nSerial;                                              // 20261005 ZJH 序号
    m_bParamsEverSet = true;                                               // 20261005 ZJH 以后的递增才算点击
    return true;                                                           // 20261005 ZJH 成功
}

// ============================================================================
// 20261005 ZJH 运行
// ============================================================================

BvRoughLocateTool::Attempt BvRoughLocateTool::searchSlot(int j, const bv::BvRoughTemplate& cfg, const BvSlotState& slot, const HalconCpp::HImage& hoInput,
                                                         abi::ToolContext& ctx, int nBudgetMs) const {
    QElapsedTimer tmSlot;                                                  // 20261007 ZJH P2-4a 这一次尝试已用的时间（105 检查模板用剩下的预算）
    tmSlot.start();                                                        // 20261007 ZJH 开始计时
    Attempt at;                                                            // 20261006 ZJH 这一次尝试的结局
    at.nSlot = j;                                                          // 20261006 ZJH 记下模板号
    // 20261005 ZJH 没配置的候补按区域方式报（缺省方式），配置了按它自己的方式（20261006 ZJH P1-7 配置与状态由调用方按所选模板集给）
    const bv::BvRoughMode mode = slot.bConfigured ? cfg.mode : bv::BvRoughMode::Region;
    at.nToolType = slot.bConfigured ? cfg.nToolType : bv::kBvToolType101;  // 20261007 ZJH P2-4a 工具类型（没配置的按 101 报）
    const bool bFine = bv::isFineToolType(at.nToolType);                   // 20261007 ZJH P2-4a 有精定位段
    const bool bNoRough = bFine && mode == bv::BvRoughMode::Fixed;         // 20261007 ZJH P2-4a 精定位工具的「无粗定位」（BV 索引 2）
    const int nErrLocate = locateCodeOf(at.nToolType, mode);               // 20261005 ZJH 本方式的「定位失败」码（20261007 ZJH 无粗定位 −36）
    // 20261006 ZJH 统一的失败出口：填好结局交回（输出由 run 按最后一次尝试写）
    auto fail = [&at](int nErr, const QString& strWhy, abi::ToolStatus status) {
        at.bOk = false;          // 20261006 ZJH 没找到
        at.nErr = nErr;          // 20261006 ZJH BV 错误号
        at.strWhy = strWhy;      // 20261006 ZJH 原因
        at.status = status;      // 20261006 ZJH 节点状态
        return at;               // 20261006 ZJH 交回一份拷贝
    };
    // ---- 20261005 ZJH ③ 未训练：几何 −2、区域 −12、固定点 −22（BaseRoughSearchTool.cpp:2021-2025 / :2200-2204 / :2354-2358）----
    // 20261007 ZJH P2-4a 精定位工具的无粗定位版要几何、区域两个标志都真，不成 −21
    if (!slot.bConfigured || !slot.bTrained) return fail(untrainedCodeOf(at.nToolType, mode), slot.strNoModelReason, abi::ToolStatus::ConfigError);
    HalconCpp::HImage hoGray;                                              // 20261005 ZJH 转灰后的搜索图
    QString strConv;                                                       // 20261005 ZJH 转灰失败原因
    // ---- 20261005 ZJH ⑤ 彩色转灰：失败记本方式的「定位失败」码（06 §1.5 最后一句）；通道按本模板的设置 ----
    if (!bv::toProcessImage(hoInput, cfg.channel, &hoGray, &strConv)) return fail(nErrLocate, strConv, abi::ToolStatus::BadInput);
    const QPointF ptModel = bv::modelPointOf(cfg);                         // 20261005 ZJH 参考点 O（训练图坐标）
    const QPointF ptCogRef(slot.dCogCol, slot.dCogRow);                    // 20261005 ZJH 训练域重心（x = 列、y = 行）
    const QVector<QPointF> vecBoxRef = trainBoxOf(cfg);                    // 20261005 ZJH 训练框四角（训练图坐标）
    QVector<Hit> vecRaw;                                                   // 20261005 ZJH 匹配出来的候选（排序前）
    bool bTimedOut = false;                                                // 20261005 ZJH 单帧上限到了
    // 20261006 ZJH 这一次给 HALCON 的上限：这一帧剩下的时间（run 已保证 > 0），再钳到 3000 ms 以内
    const Hlong nTimeout = static_cast<Hlong>(std::clamp(nBudgetMs, 1, 3000));
    // ---- 20261005 ZJH ⑥ 按方式找 ----
    try {
        Hlong nW = 0, nH = 0;                                              // 20261005 ZJH 搜索图宽高
        hoGray.GetImageSize(&nW, &nH);                                     // 20261005 ZJH 取尺寸
        // 20261005 ZJH 匹配两种方式共用：搜索域（整幅或框内）与像素类型检查
        HalconCpp::HImage hoSearch = hoGray;                               // 20261005 ZJH 搜索用的图（domain = 搜索范围）
        bool bEmptySearch = false;                                         // 20261005 ZJH 搜索框与图不相交
        // 20261031 ZJH 匹配方式才要核像素类型与搜索框
        if (mode != bv::BvRoughMode::Fixed) {
            const QString strType = QString::fromUtf8(hoGray.GetImageType()[0].S().Text());   // 20261005 ZJH 搜索图类型
            // 20261005 ZJH 训练图与搜索图位深不同：HALCON 会抛「类型不对」，提前说清
            if (strType != slot.strGrayType)
                return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "输入图像素类型 %1 与训练图 %2 不同").arg(strType, slot.strGrayType),
                            abi::ToolStatus::BadInput);
            // 20261005 ZJH 指定搜索框：domain = 像素化框 ∩ 图（BV 的 SearchRect；HALCON 的判据是模型原点 = 训练域重心落在框内，BV 闭源，D-061）
            if (!cfg.bSearchFull) {
                const bv::BvPixelRect ps = bv::pixelize(cfg.searchRect);   // 20261005 ZJH 取整
                const HalconCpp::HRegion hoDom = regionOf(ps).Intersection(hoGray.GetDomain());   // 20261005 ZJH 与图求交
                double dR = 0.0, dC = 0.0;                                 // 20261005 ZJH 面积中心（不用）
                bEmptySearch = hoDom.AreaCenter(&dR, &dC) <= 0;            // 20261005 ZJH 空 = 框在图外
                if (!bEmptySearch) hoSearch = hoGray.ReduceDomain(hoDom);  // 20261005 ZJH 限域
                // 20261031 ZJH 搜索框叠加：中心取框中点、角度 0、半宽半高取框的一半
                at.ovSearch.push_back(rectOverlay((ps.nTop + ps.nBottom) * 0.5, (ps.nLeft + ps.nRight) * 0.5, 0.0,
                                                  ps.width() * 0.5, ps.height() * 0.5));   // 20261005 ZJH 搜索框叠加（Info 色）
            }
        }
        const Hlong nCap = static_cast<Hlong>(bv::effectiveResultCap(cfg));   // 20261005 ZJH min(N, 50)
        // 20261031 ZJH 按方式找候选
        switch (mode) {
        case bv::BvRoughMode::Fixed: {  // 20261031 ZJH 固定点：不匹配，直接给一个结果
            // 20261005 ZJH 固定点（BaseRoughSearchTool.cpp:2379-2424）：主点 = 搜索图中心 (⌊W/2⌋, ⌊H/2⌋) 或参考点；角 0、分 1；恒 1 个
            // 20261007 ZJH P2-4a 精定位工具的「无粗定位」：不做匹配，子工具在训练时画的位置（P = O、θ = 0 即恒等），角度 / 分数由精定位段按工具给
            Hit h;                                                         // 20261005 ZJH 唯一结果
            const QPointF ptCenter(static_cast<double>(nW / 2), static_cast<double>(nH / 2));   // 20261005 ZJH 整数除法 = 向下取整
            const QPointF ptMain = (!bNoRough && cfg.fixedPosMode == bv::BvFixedPosMode::ImageCenter) ? ptCenter : ptModel;   // 20261005 ZJH 主点
            h.dX = ptMain.x(); h.dY = ptMain.y();                          // 20261005 ZJH 写主点
            h.dAngle = 0.0; h.dScore = 1.0;                                // 20261005 ZJH 角 0、分 1
            h.dCogX = h.dX; h.dCogY = h.dY;                                // 20261005 ZJH 无匹配：基准取单位阵（见 run 的写结果）
            // 20261005 ZJH 第二点：开关开时按 FixedPosMode2 取图像中心或第二点（开关关时保持 0，同 BV 缺省）；20261007 ZJH 只有 101 有
            if (cfg.bSecondVisible && !bFine) {
                const QPointF ptAux = cfg.fixedPosMode2 == bv::BvFixedPosMode::ImageCenter ? ptCenter : bv::secondPointOf(cfg);   // 20261005 ZJH 第二点
                h.arrAux[0] = ptAux;                                       // 20261005 ZJH 写第二点
            }
            vecRaw.push_back(h);                                           // 20261005 ZJH 恒 1 个结果
            break;
        }
        case bv::BvRoughMode::Region: {  // 20261031 ZJH 区域：NCC 匹配
            if (bEmptySearch) break;                                       // 20261005 ZJH 框在图外：0 个候选
            // 20261005 ZJH 单帧上限每帧下发（模型句柄里一个整数，微秒级；急停后最迟一个上限内返回）
            slot.hoNcc.SetNccModelParam(HalconCpp::HTuple("timeout"), HalconCpp::HTuple(nTimeout));
            HalconCpp::HTuple htRow, htCol, htAng, htScore;                // 20261005 ZJH 输出
            // 20261005 ZJH 角度用训练时的范围（区域方式搜索不下发角度，S-TL-06）；最低分 = 0.9·AcceptScore；
            // 精度 1/2 → 亚像素、4 → 整像素（近似映射，D-061）；层数 0 = 用模型的
            const char* szSub = cfg.nAccuracy == 4 ? "false" : "true";     // 20261005 ZJH 亚像素开关
            // 20261031 ZJH 起始角与跨度同训练时，最低分、个数上限、重叠阈值、亚像素开关，层数 0 用模型的
            slot.hoNcc.FindNccModel(hoSearch, -cfg.dTrainAngleHigh * kDegToRad, (cfg.dTrainAngleHigh - cfg.dTrainAngleLow) * kDegToRad,
                                    bv::effectiveMinScore(cfg), nCap, kMaxOverlap, HalconCpp::HString(szSub), HalconCpp::HTuple(static_cast<Hlong>(0)),
                                    &htRow, &htCol, &htAng, &htScore);
            const Hlong nFound = htScore.Length();                         // 20261005 ZJH 找到几个
            // 20261005 ZJH 逐个换成 BV 口径
            for (Hlong i = 0; i < nFound; ++i) {
                Hit h;                                                     // 20261005 ZJH 一个候选
                double dTheta = -htAng[i].D() * kRadToDeg;                 // 20261005 ZJH θ_BV = −φ_HALCON（度，S-NUM-04）
                // 20261005 ZJH 旋转对称周期 n>1：折叠到训练角中点 ±180/n（HALCON 无对应项，近似，D-073）
                if (cfg.nCycleNumber > 1) {
                    const double dPeriod = 360.0 / cfg.nCycleNumber;       // 20261005 ZJH 周期
                    const double dMid = (cfg.dTrainAngleLow + cfg.dTrainAngleHigh) * 0.5;   // 20261005 ZJH 中点
                    dTheta -= dPeriod * std::floor((dTheta - dMid + dPeriod * 0.5) / dPeriod);   // 20261005 ZJH 折进 [mid−p/2, mid+p/2)
                }
                // 20261005 ZJH 训练域重心在当前图的位置。20261029 ZJH 换成像素口径的物理位置（HALCON 报的是矩阵口径，见 cogPixelOf）
                const abi::BasePoint ptCogPx = cogPixelOf(htRow[i].D(), htCol[i].D(), htAng[i].D(), 1.0);   // 20261029 ZJH P3a：共用 abi::poseOriginPixel
                h.dCogX = ptCogPx.dCol; h.dCogY = ptCogPx.dRow;            // 20261029 ZJH x = 列、y = 行
                const QPointF ptCogNow(h.dCogX, h.dCogY);                  // 20261005 ZJH 同上
                const QPointF ptMain = bv::followPoint(ptCogNow, dTheta, ptCogRef, ptModel);   // 20261005 ZJH 参考点 P = P_cog + R(θ)(O − cog)
                h.dX = ptMain.x(); h.dY = ptMain.y();                      // 20261005 ZJH 主点
                h.dAngle = dTheta;                                         // 20261005 ZJH 角度
                h.dRoughAngle = dTheta;                                    // 20261007 ZJH P2-4a 粗定位角（建 base 与精定位随动用）
                h.dScore = htScore[i].D();                                 // 20261005 ZJH 分数（HALCON 的 r；BV 是 r 还是 r² 待 QF-07）
                // 20261005 ZJH 匹配框四角（叠加、清晰度复核）
                for (const QPointF& c : vecBoxRef) h.vecBox.push_back(bv::followPoint(ptCogNow, dTheta, ptCogRef, c));
                vecRaw.push_back(h);                                       // 20261005 ZJH 收下
            }
            break;
        }
        case bv::BvRoughMode::Geometry: {  // 20261031 ZJH 几何：形状模型匹配
            if (bEmptySearch) break;                                       // 20261005 ZJH 框在图外：0 个候选
            slot.hoShape.SetShapeModelParam(HalconCpp::HTuple("timeout"), HalconCpp::HTuple(nTimeout));   // 20261005 ZJH 单帧上限
            const double dScaleLo = std::clamp(cfg.dSizeLow, kGeoScaleMin, kGeoScaleMax);    // 20261005 ZJH 缩放下限（参数已钳，再兜一次）
            const double dScaleHi = std::clamp(cfg.dSizeHigh, kGeoScaleMin, kGeoScaleMax);   // 20261005 ZJH 缩放上限
            HalconCpp::HTuple htRow, htCol, htAng, htScale, htScore;       // 20261005 ZJH 输出
            // 20261005 ZJH 几何方式每次下发搜索角 [lo, hi]（BV → HALCON 取反）与缩放；最低分 = AcceptScore；
            // 亚像素取 least_squares_high（合成图实测逐轴最大误差 0.094 → 0.087 px，与轮廓匹配节点的缺省同档）
            slot.hoShape.FindScaledShapeModel(hoSearch, -cfg.dSearchAngleHigh * kDegToRad, (cfg.dSearchAngleHigh - cfg.dSearchAngleLow) * kDegToRad,
                                              dScaleLo, dScaleHi, HalconCpp::HTuple(bv::effectiveMinScore(cfg)), nCap, kMaxOverlap,
                                              HalconCpp::HTuple("least_squares_high"), HalconCpp::HTuple(static_cast<Hlong>(0)), kGreediness,
                                              &htRow, &htCol, &htAng, &htScale, &htScore);
            const Hlong nFound = htScore.Length();                         // 20261005 ZJH 找到几个
            // 20261005 ZJH 逐个换成 BV 口径
            for (Hlong i = 0; i < nFound; ++i) {
                Hit h;                                                     // 20261005 ZJH 一个候选
                const double dTheta = -htAng[i].D() * kRadToDeg;           // 20261005 ZJH θ_BV = −φ_HALCON
                h.dScale = htScale[i].D();                                 // 20261005 ZJH 缩放
                // 20261005 ZJH 重心位置。20261029 ZJH 换成像素口径的物理位置（含尺度，见 cogPixelOf）
                const abi::BasePoint ptCogPx = cogPixelOf(htRow[i].D(), htCol[i].D(), htAng[i].D(), h.dScale);   // 20261029 ZJH P3a：共用 abi::poseOriginPixel
                h.dCogX = ptCogPx.dCol; h.dCogY = ptCogPx.dRow;            // 20261029 ZJH x = 列、y = 行
                const QPointF ptCogNow(h.dCogX, h.dCogY);                  // 20261005 ZJH 同上
                const QPointF ptMain = moveByCog(ptCogNow, dTheta, h.dScale, ptCogRef, ptModel);   // 20261005 ZJH 参考点随模型一起缩放
                h.dX = ptMain.x(); h.dY = ptMain.y();                      // 20261005 ZJH 主点
                h.dAngle = dTheta;                                         // 20261005 ZJH 角度
                h.dRoughAngle = dTheta;                                    // 20261007 ZJH P2-4a 粗定位角
                h.dScore = htScore[i].D();                                 // 20261005 ZJH 分数
                for (const QPointF& c : vecBoxRef) h.vecBox.push_back(moveByCog(ptCogNow, dTheta, h.dScale, ptCogRef, c));   // 20261005 ZJH 匹配框
                vecRaw.push_back(h);                                       // 20261005 ZJH 收下
            }
            break;
        }
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 匹配出错或超时
        // 20261005 ZJH 单帧上限到了：按「定位失败」（BV 没有超时，这是 Quartz 的急停保证，D-069）；其余 HALCON 错误 = 运行失败
        if (e.ErrorCode() == kErrOperatorTimeout) bTimedOut = true;
        else return fail(nErrLocate, halconErrorText(e), abi::ToolStatus::Failed);  // 20261031 ZJH 其余 HALCON 错误按运行失败返回
    }
    // ---- 20261005 ZJH ⑦ 匹配期间来了急停：结果作废 ----
    if (ctx.stopRequested()) return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "已急停"), abi::ToolStatus::Aborted);
    // 20261005 ZJH 超时：定位失败（业务结果，Ok 状态）
    if (bTimedOut)
        return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "超时（%1 ms）").arg(nTimeout), abi::ToolStatus::Ok);
    // 20261005 ZJH 0 个候选：定位失败（BaseRoughSearchTool.cpp:2257-2262）
    if (vecRaw.isEmpty()) return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "没找到"), abi::ToolStatus::Ok);
    // ---- 20261005 ZJH ⑧ [可选] 坐标排序（匹配方式才有；固定点恒 1 个）----
    QVector<int> vecOrder(vecRaw.size());                                  // 20261005 ZJH 处理顺序
    for (int i = 0; i < vecOrder.size(); ++i) vecOrder[i] = i;             // 20261005 ZJH 原序 = 分数降序
    // 20261031 ZJH 开了坐标排序且是匹配方式
    if (cfg.bSortEnable && mode != bv::BvRoughMode::Fixed) {
        QVector<QPointF> vecPts;                                           // 20261005 ZJH 主点
        for (const Hit& h : vecRaw) vecPts.push_back(QPointF(h.dX, h.dY));  // 20261005 ZJH 按主点排（BV 排的是 GetPosition）
        vecOrder = bv::sortByCoord(vecPts, cfg.sortMethod, cfg.sortOrderX, cfg.sortOrderY, cfg.dSortGap);   // 20261005 ZJH 排序
    }
    // ---- 20261005 ZJH ⑨ 前 min(N,50) 个：清晰度复核、第二点随动（BaseRoughSearchTool.cpp:2269-2339）----
    // 20261007 ZJH P2-4a 精定位工具：每个候选再跑精定位段，任一失败整次失败（S-TL-12）；103 开了灰度检测只取第 1 个候选（06 §1.11）
    const bv::BvFineConfig& fine = bv::fineOf(cfg);                       // 20261007 ZJH 精定位配置（101 为空）
    const int nCandCap = (at.nToolType == bv::kBvToolType103 && fine.gray.bEnable) ? 1 : bv::kBvMaxResults;   // 20261007 ZJH 候选上限
    BvFineCompat compat;                                                   // 20261007 ZJH 照抄怪行为的修正开关
    compat.bFix302Aux2 = m_params.fix302Aux2();                            // 20261007 ZJH X-72
    compat.bFix105AuxAngle = m_params.fix105AuxAngle();                    // 20261007 ZJH X-73
    compat.bShowCalipers = m_params.showCalipers();                        // 20261007 ZJH P2-5a 卡尺随动预览
    HalconCpp::HImage hoWork = hoGray;                                     // 20261007 ZJH 精定位的工作图（103 预处理就地改写，各候选串行叠加，同 BV）
    int nSharpDropped = 0;                                                 // 20261005 ZJH 被清晰度复核丢掉的个数
    for (int k = 0; k < vecOrder.size() && k < nCandCap; ++k) {   // 20261007 ZJH 逐个候选（103 灰度检测开着只取第 1 个）
        Hit h = vecRaw[vecOrder[k]];                                       // 20261005 ZJH 第 k 个
        // 20261005 ZJH 清晰度复核：计算成功且 比值 < 阈值 才丢（算不出不过滤，06 §1.7）
        if (cfg.bSharpEnable && mode != bv::BvRoughMode::Fixed) {
            double dSharp = 0.0;                                           // 20261005 ZJH 候选清晰度
            const bv::BvPixelRect pm = bv::pixelize(boundingRectOf(h.vecBox));   // 20261005 ZJH 匹配框的外接框
            // 20261031 ZJH 算得出清晰度，且与训练时的比值低于阈值
            if (bv::sharpnessOf(hoGray, pm, &dSharp) && dSharp / slot.dTrainSharp < cfg.dSharpThre) {
                ++nSharpDropped;                                           // 20261005 ZJH 记一笔
                continue;                                                  // 20261005 ZJH 跳过这个候选
            }
        }
        if (!bFine) {   // 20261007 ZJH 101：第二参考点
            // 20261005 ZJH 第二参考点（匹配方式）：A' = P + R(θ)(A − O)，仅开关开时写，角度恒 0（06 §2.3 第 2 步）
            if (cfg.bSecondVisible && mode != bv::BvRoughMode::Fixed) {
                h.arrAux[0] = bv::followPoint(QPointF(h.dX, h.dY), h.dAngle, ptModel, bv::secondPointOf(cfg));   // 20261005 ZJH 随动、写第二点
            }
            // 20261007 ZJH P2-4a 评审 m5（R-111）：这一拍实际写没写 aux0 按第二参考点开关给——关着不报写了（端口据此拒，不拿 (0,0) 去用）；
            // 装配期仍按 D-058「声明了 aux0」（auxCapabilityOf 101 恒 0x1）
            h.nAuxMask = cfg.bSecondVisible ? 0x1 : 0x0;                   // 20261007 ZJH 开着写了 aux0、关着什么都没写
        } else {  // 20261031 ZJH 精定位工具：粗定位之后再跑精定位段
            // ---- 20261007 ZJH P2-4a 精定位段（06 §1.9–§1.11、§3.1–§3.5）----
            if (ctx.stopRequested()) return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "已急停"), abi::ToolStatus::Aborted);
            BvRoughPose pose;                                              // 20261007 ZJH 这个候选的粗定位位姿
            pose.ptP = QPointF(h.dX, h.dY);                                // 20261007 ZJH P = 参考点在当前图的位置
            pose.dThetaDeg = h.dRoughAngle;                                // 20261007 ZJH θ
            pose.ptO = ptModel;                                            // 20261007 ZJH O = 训练参考点
            pose.dScore = h.dScore;                                        // 20261007 ZJH 粗定位分数
            pose.bNoRough = bNoRough;                                      // 20261007 ZJH 无粗定位
            pose.mode = mode;                                              // 20261007 ZJH 粗定位方式
            BvFineOut fo = runFineStage(at.nToolType, fine, pose, compat, &hoWork);   // 20261007 ZJH 跑精定位段
            // 20261007 ZJH 任一候选失败：整次失败，前面已成的候选不要（BV 残留在数组里但返回 false，上层不用，E3 允许清空）
            if (!fo.bOk) {
                at.ovFail = fo.ov;                                         // 20261007 ZJH 失败时的叠加（拟合点等）
                return fail(fo.nErr, fo.strWhy, abi::ToolStatus::Ok);      // 20261007 ZJH 业务失败
            }
            // 20261007 ZJH 105 检查工具（开着才跑；无粗定位版 BV 传 (0,0)、(0,0)、0：窗口 = 训练框 ×1.5 原位）
            if (at.nToolType == bv::kBvToolType105 && fine.check.bEnable) {
                BvRoughPose poseChk = pose;                                // 20261007 ZJH 检查用的位姿
                // 20261007 ZJH 无粗定位：P、O 都按原点、θ 按 0
                if (bNoRough) {
                    poseChk.ptP = QPointF();                               // 20261007 ZJH (0,0)
                    poseChk.ptO = QPointF();                               // 20261007 ZJH (0,0)
                    poseChk.dThetaDeg = 0.0;                               // 20261007 ZJH 0
                }
                int nChkErr = 0;                                           // 20261007 ZJH 检查失败码
                QString strChkWhy;                                         // 20261007 ZJH 检查失败原因
                abi::ToolStatus stChk = abi::ToolStatus::Ok;               // 20261007 ZJH 检查失败时的状态
                const int nLeftMs = std::max(1, nBudgetMs - static_cast<int>(tmSlot.elapsed()));   // 20261007 ZJH 这一帧剩下的预算
                if (!runCheck105(cfg, slot, poseChk, hoInput, ctx, nLeftMs, &fo.ov, &nChkErr, &strChkWhy, &stChk)) {   // 20261007 ZJH 检查失败 = 整次失败
                    at.ovFail = fo.ov;                                     // 20261007 ZJH 失败时的叠加（含检查窗口）
                    return fail(nChkErr, strChkWhy, stChk);                // 20261007 ZJH 检查失败 = 整次失败
                }
            }
            h.dX = fo.dX; h.dY = fo.dY;                                    // 20261007 ZJH 主点换成精定位的
            h.dAngle = fo.dAngle;                                          // 20261007 ZJH 角度
            h.dScore = fo.dScore;                                          // 20261007 ZJH 分数
            h.arrAux = fo.arrAux;                                          // 20261007 ZJH 辅助点
            h.arrAuxAngle = fo.arrAuxAngle;                                // 20261007 ZJH 辅助角
            h.nAuxMask = fo.nAuxMask;                                      // 20261007 ZJH 实际写了哪几个
            h.ovFine = fo.ov;                                              // 20261007 ZJH 叠加
        }
        at.vecHits.push_back(h);                                           // 20261005 ZJH 保留
    }
    // 20261005 ZJH 全部被清晰度丢掉：BV 返回 false 但错误号 0（X-76）；Quartz 给定位失败码、成败不变（D-067）
    if (at.vecHits.isEmpty())
        return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "候选全部被清晰度复核剔除（%1 个）").arg(nSharpDropped), abi::ToolStatus::Ok);
    at.bOk = true;   // 20261006 ZJH 找到了
    return at;       // 20261006 ZJH 交回成功的结局
}

// 20261031 ZJH 每帧运行：定模板集与要试的候补，清输出，做取图变换，逐个候补找，首个成功写结果，全失败按最后一次报
abi::ToolStatus BvRoughLocateTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                                 // 20261005 ZJH 结果表
    const QString& strNode = ctx.strNode;                                  // 20261005 ZJH 本节点名
    const double dNaN = std::numeric_limits<double>::quiet_NaN();          // 20261005 ZJH 「没量到」
    const int nStart = m_params.candStart();                               // 20261006 ZJH 候补区间起点（−1 不走区间、−2 待命）
    const bool bIdle = nStart == bv::kBvCandIdle;                          // 20261006 ZJH 待命：这一拍不搜
    const bool bRange = nStart >= 0;                                       // 20261006 ZJH 走候补区间（对位引擎下发）
    // ---- 20261006 ZJH P1-7 这一拍用哪一套模板：product ≥ 0 且有品种模板 → 该品种的那一套（没有 = pSet 空，下面报未训练）；否则顶层 ----
    const int nProductReq = m_params.product();                            // 20261006 ZJH 请求的品种（−1 = 顶层）
    const bool bByProduct = nProductReq >= 0 && m_params.hasProductSets();  // 20261006 ZJH 按品种取模板
    const BvTemplateSet* pSet = bByProduct ? m_params.productSet(nProductReq) : nullptr;   // 20261006 ZJH 该品种的模板集
    const int nSetOut = bByProduct ? nProductReq : bv::kBvProductTop;      // 20261006 ZJH 输出 product（这一拍用的模板集）
    // 20261006 ZJH 模板 j 配置了没有（顶层看训练状态里的标记，与原来逐字相同；品种看它的模板集）
    const auto fnConfigured = [&](int j) {
        const size_t uj = static_cast<size_t>(std::clamp(j, 0, bv::kBvCandidateCount - 1));   // 20261006 ZJH 下标兜底
        // 20261031 ZJH 按品种看它的模板集，顶层看训练状态里的标记
        return bByProduct ? (pSet != nullptr && pSet->arrConfigured[uj]) : m_arrSlots[uj].bConfigured;
    };
    // 20261006 ZJH 模板 j 的配置（品种没有模板集时按顶层的给——只用来取报错的方式，不会拿去搜）
    const auto fnCfg = [&](int j) -> const bv::BvRoughTemplate& {
        const int jj = std::clamp(j, 0, bv::kBvCandidateCount - 1);       // 20261006 ZJH 下标兜底
        // 20261031 ZJH 品种有模板集时取它的，否则取顶层的
        return (bByProduct && pSet != nullptr) ? pSet->arrSlots[static_cast<size_t>(jj)] : m_params.slot(jj);
    };
    // ---- 20261006 ZJH P1-5b 这一拍要试的模板（按顺序；BV 04 §4.3 线程层：区间闭合、模板 0 恒参与、未启用或空槽的候补跳过）----
    QVector<int> vecTry;                                                   // 20261006 ZJH 模板号序列
    // 20261031 ZJH 走候补区间：逐个挑出启用且配置了的候补
    if (bRange) {
        const int nEnd = std::max(nStart, m_params.candEnd());            // 20261006 ZJH 终点小于起点按起点（只试一个）
        // 20261006 ZJH 区间内逐个看启用位（参数已钳到 0..4，再用 kBvCandidateCount 兜一次）
        for (int j = nStart; j <= nEnd && j < bv::kBvCandidateCount; ++j) {
            if (j > 0 && (m_params.candMask() & (1 << j)) == 0) continue;  // 20261006 ZJH 候补没启用：跳过（模板 0 不看这一位）
            if (j > 0 && !fnConfigured(j)) continue;                       // 20261006 ZJH 候补槽是空的：跳过（BV 候补循环同样跳过空槽，D-070；P1-7 按所选模板集）
            vecTry.push_back(j);                                           // 20261006 ZJH 要试
        }
    } else if (!bIdle) {  // 20261031 ZJH 不走区间：只试画布选的那一个
        vecTry.push_back(m_params.candidate());                            // 20261006 ZJH 不走区间：画布选的那一个（参数已钳到 0..4）
    }
    // 20261006 ZJH 失败时输出的候补号：区间模式 = 起点（BV 04 §4.4：失败的成功模板号 = Start）；单选 = 选中的那个；待命 = −1
    const int nCandOut = bRange ? nStart : (bIdle ? -1 : m_params.candidate());
    const int nFirst = std::clamp(vecTry.isEmpty() ? std::max(0, nStart) : vecTry.first(), 0, bv::kBvCandidateCount - 1);   // 20261006 ZJH 报错码按第一个要试的模板的方式取
    // 20261005 ZJH 没配置的候补按区域方式报（缺省方式），配置了按它自己的方式
    const bv::BvRoughMode modeFirst = fnConfigured(nFirst) ? fnCfg(nFirst).mode : bv::BvRoughMode::Region;
    const int nTypeFirst = fnConfigured(nFirst) ? fnCfg(nFirst).nToolType : bv::kBvToolType101;   // 20261007 ZJH P2-4a 第一个要试的模板的工具类型
    const int nErrLocate = locateCodeOf(nTypeFirst, modeFirst);            // 20261005 ZJH 本方式的「定位失败」码（20261007 ZJH 精定位无粗定位 −36）
    int nFailType = nTypeFirst;                                            // 20261007 ZJH P2-4a 报错文本按哪个工具类型的表（全失败时换成末模板的）
    // 20261006 ZJH 训练序号的初值：顶层取训练状态；品种取缓存里与当前配置对得上的（还没训过 = 0）
    // 20261007 ZJH P2-5a 复审 Minor 4：核过口径——分品种的节点里顶层是懒训练，待训练的槽（applyParams 只记了配置与方式，摘要空）
    // nTrainSeq 是缺省 0，与品种「还没训过 = 0」同一口径；这一拍真训了，成功时下面按训成的模型改写 trainSeq，失败 / 超时收场就留 0
    qint64 nSeqFirst = 0;                                                  // 20261006 ZJH 初值
    // 20261031 ZJH 顶层：取训练状态里的序号
    if (!bByProduct) {
        nSeqFirst = m_arrSlots[static_cast<size_t>(nFirst)].nTrainSeq;     // 20261006 ZJH 顶层（待训练 = 0）
    } else if (pSet != nullptr) {  // 20261031 ZJH 品种：取缓存里对得上的序号
        const BvSlotState* pCached = cachedProductSlot(nProductReq, nFirst, *pSet);   // 20261006 ZJH 品种（不训练）
        nSeqFirst = pCached != nullptr ? pCached->nTrainSeq : 0;                      // 20261031 ZJH 缓存里没有就是 0
    }
    // ---- 20261005 ZJH ① 每轮先把自己声明的输出清成缺省（检查清单第 12 条：失败路径不能留上一轮的值）----
    table.setScalar(strNode, QStringLiteral("found"), {false});
    table.setScalar(strNode, QStringLiteral("count"), {0});                // 20261031 ZJH 个数清零
    for (const char* szKey : {"x", "y", "angle", "score", "aux0x", "aux0y", "aux0angle", "aux1x", "aux1y", "aux1angle", "aux2x", "aux2y", "aux2angle",   // 20261007 ZJH 标量输出先清成 NaN
                              "aux3x", "aux3y", "aux3angle"}) table.setScalar(strNode, QLatin1String(szKey), {dNaN});
    table.setScalar(strNode, QStringLiteral("auxMask"), {0});              // 20261007 ZJH P2-4a 没有结果 = 没有辅助点
    table.setScalar(strNode, QStringLiteral("toolType"), {nTypeFirst});    // 20261007 ZJH P2-4a 工具类型
    table.setScalar(strNode, QStringLiteral("candidate"), {nCandOut});     // 20261031 ZJH 候补号先写失败时的口径
    table.setScalar(strNode, QStringLiteral("err"), {bv::kErrNone});       // 20261031 ZJH 错误号清成无错
    table.setScalar(strNode, QStringLiteral("errText"), {QString()});      // 20261031 ZJH 错误说明清空
    table.setScalar(strNode, QStringLiteral("trainSeq"), {static_cast<qlonglong>(nSeqFirst)});  // 20261031 ZJH 训练序号初值
    table.setScalar(strNode, QStringLiteral("product"), {nSetOut});        // 20261006 ZJH P1-7 这一拍用的模板集
    table.setScalar(strNode, QStringLiteral("imageWidth"), {0});           // 20261007 ZJH P2-4b 定位图图幅：没取到图前为 0
    table.setScalar(strNode, QStringLiteral("imageHeight"), {0});          // 20261007 ZJH P2-4b 同上
    for (const char* szKey : {"xs", "ys", "angles", "scores", "aux0xs", "aux0ys", "aux1xs", "aux1ys", "aux2xs", "aux2ys", "aux3xs", "aux3ys", "bases"})   // 20261007 ZJH 列表输出先清空
        table.setScalar(strNode, QLatin1String(szKey), {});   // 20261007 ZJH 清空
    table.setScalar(strNode, QLatin1String(abi::kFieldOk), {false});       // 20261031 ZJH 判定先写不合格
    table.setScalar(strNode, QLatin1String(abi::kFieldItems), {});         // 20261031 ZJH 检查项清空
    table.setScalar(strNode, QLatin1String(abi::kFieldOverlay), {});       // 20261031 ZJH 叠加清空
    // 20261005 ZJH 统一的失败出口：写 BV 错误号与「Err:%d」文本，ctx.strError = 文本 +（原因）
    auto fail = [&](int nErr, const QString& strWhy, abi::ToolStatus status) {
        const QString strInfo = bv::errorInfoOfTool(nFailType, nErr);     // 20261005 ZJH 「Err:-12区域工具训练未成功」（20261007 ZJH 按工具类型选表）
        table.setScalar(strNode, QStringLiteral("err"), {nErr});           // 20261005 ZJH 错误号
        table.setScalar(strNode, QStringLiteral("errText"), {strInfo});    // 20261005 ZJH 错误文本（BV 原样）
        ctx.strError = strWhy.isEmpty() ? strInfo : QCoreApplication::translate("BvRoughLocateTool", "%1（%2）").arg(strInfo, strWhy);   // 20261005 ZJH 附原因
        return status;                                                     // 20261005 ZJH 交回状态
    };
    // ---- 20261006 ZJH P1-5b 待命：对位请求的是同一位置工位里的另一个定位节点——不搜、判通过（不把这一拍的工位记录记成 NG / 故障）----
    if (bIdle) {
        table.setScalar(strNode, QLatin1String(abi::kFieldOk), {true});    // 20261006 ZJH 通过（没有结论可下，不拖累记录）
        return abi::ToolStatus::Ok;                                        // 20261006 ZJH 正常结束
    }
    // ---- 20261007 ZJH P2-4b 评审 M1：图幅先报——有输入图就按变换后的图幅写 imageWidth / imageHeight，再做急停 / 节拍预算 / 品种 / 候补检查。
    // BV 采集回调里交给对位库的图幅（SetImageSize）一律是变换后的，与工具有效与否、这一拍搜不搜无关（B:35183-35192）；原来在取图变换之前就收场的
    // 几条路（品种没有模板、候补区间没有可试的、急停、节拍预算用完）把 0 留在输出里，端口退回帧的原始宽高（90° / 270° 没互换）写进缓存 ----
    if (table.hasImage(m_params.imageFrom())) {
        try {  // 20261031 ZJH 读图幅可能抛 HALCON 异常
            Hlong nRawW = 0;                                               // 20261007 ZJH 相机原图宽
            Hlong nRawH = 0;                                               // 20261007 ZJH 相机原图高
            table.image(m_params.imageFrom()).GetImageSize(&nRawW, &nRawH);   // 20261007 ZJH 只读图幅（不碰像素）
            const QSize szEarly = bv::transferredSize(m_params.transfer(), static_cast<int>(nRawW), static_cast<int>(nRawH));   // 20261007 ZJH 变换后的图幅（图幅远小于 2^31，收窄安全）
            table.setScalar(strNode, QStringLiteral("imageWidth"), {szEarly.width()});     // 20261007 ZJH 定位图宽
            table.setScalar(strNode, QStringLiteral("imageHeight"), {szEarly.height()});   // 20261007 ZJH 定位图高
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出图幅就留 0
            // 20261007 ZJH 读不出图幅（没有像素的图）：留 0，后面的取图变换按输入不对（BadInput）报
        }
    }
    // ---- 20261005 ZJH ② 急停与节拍预算（匹配前先看一眼：停了就不开始）----
    if (ctx.stopRequested()) return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "已急停"), abi::ToolStatus::Aborted);
    // 20261031 ZJH 节拍预算已过：不开始找
    if (ctx.deadlinePassed()) return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "节拍预算已用完"), abi::ToolStatus::Timeout);
    // 20261006 ZJH P1-7 请求的品种在「品种模板」里没有：该品种在这个位置没有模板（BV 同样报模板无效）——按未训练报（区域方式 −12）
    // 20261006 ZJH 更正（核 BV 源码，差异登记表 D-103）：BV 此时工具是空的、搜索直接返回失败，不报模板无效；这里给 −12 是为了让引擎认出「没有模板」
    if (bByProduct && pSet == nullptr)
        return fail(bv::untrainedErrorOf(bv::BvRoughMode::Region),
                    QCoreApplication::translate("BvRoughLocateTool", "品种 %1 没有模板（「品种模板」里没有下标 %2）").arg(nProductReq + 1).arg(nProductReq),
                    abi::ToolStatus::ConfigError);
    // 20261006 ZJH 区间里一个可试的模板都没有（区间内的候补全没启用或没配置，且区间不含模板 0）：BV 的循环一次不跑、搜索失败
    if (vecTry.isEmpty())
        return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "候补区间 [%1, %2] 里没有可试的模板（候补没启用或没配置）").arg(nStart).arg(std::max(nStart, m_params.candEnd())),
                    abi::ToolStatus::Ok);
    // ---- 20261005 ZJH ④ 输入图 ----
    if (!table.hasImage(m_params.imageFrom()))
        return fail(nErrLocate, QCoreApplication::translate("BvRoughLocateTool", "没有输入图：%1").arg(m_params.imageFrom()), abi::ToolStatus::BadInput);
    const HalconCpp::HImage hoIn = table.image(m_params.imageFrom());     // 20261005 ZJH 输入图（相机原图）
    HalconCpp::HImage hoInput;                                             // 20261006 ZJH 做过取图变换的定位图（各候补共用）
    QString strTransferErr;                                                // 20261006 ZJH 变换失败原因
    QSize szSrc;                                                           // 20261007 ZJH P2-4b 相机原图图幅（叠加回映用）
    // ---- 20261006 ZJH P1-5b ④' 软件 Gamma（BV 取图变换里、在彩色转灰之前，S-RT-03）：失败按定位失败码 + BadInput ----
    // 20261007 ZJH P2-4b 扩成整条取图变换：Gamma → Bayer → 旋转 → 镜像 → 形态学（R-117）；Gamma 非 8 位 / Bayer 非 8 位 / 读不出图幅失败同上
    if (!bv::applyImageTransfer(hoIn, m_params.transfer(), m_params.gamma(), &hoInput, &szSrc, &strTransferErr))
        return fail(nErrLocate, strTransferErr, abi::ToolStatus::BadInput);
    const QSize szWork = bv::transferredSize(m_params.transfer(), szSrc.width(), szSrc.height());   // 20261007 ZJH 定位图图幅
    table.setScalar(strNode, QStringLiteral("imageWidth"), {szWork.width()});    // 20261007 ZJH P2-4b 定位图宽（对位库的图像尺寸）
    table.setScalar(strNode, QStringLiteral("imageHeight"), {szWork.height()});  // 20261007 ZJH P2-4b 定位图高
    // 20261007 ZJH P2-4b 叠加写出前回映到相机原图坐标（abi::OverlayItem 契约：原图像素坐标；运行画面把它画在相机原图上）
    const auto fnOverlayList = [&](QVector<abi::OverlayItem> vec) {
        bv::untransferOverlays(&vec, m_params.transfer(), szSrc.width(), szSrc.height());   // 20261007 ZJH 几何恒等时不动
        return abi::overlaysToList(vec);                                                     // 20261007 ZJH 交回列表
    };
    // ---- 20261006 ZJH P1-5b ⑤–⑨ 候补循环：逐个模板找，首个成功即停；整帧共用一个单帧上限 ----
    const int nLimitMs = static_cast<int>(effectiveTimeoutMs(m_params.timeoutMs()));   // 20261006 ZJH 这一帧的查找上限
    QElapsedTimer tmFrame;                                                 // 20261006 ZJH 这一帧已用的时间
    tmFrame.start();                                                       // 20261006 ZJH 开始计时
    Attempt last;                                                          // 20261006 ZJH 最后一次失败的尝试（全失败时按它报，BV「末模板」）
    QStringList lstTried;                                                  // 20261006 ZJH 每个试过的模板的失败说明（多个时拼进原因）
    // 20261006 ZJH 评审 m5：轮到模板 j 之前就收场（没真去找）：错误号用定位失败码、状态按收场的原因；**搜索框叠加留着最后一次真实尝试的**
    //（原来预算分支把 last 整个重置，找不到时画的搜索框就没了——框画偏是最常见的现场原因）
    const auto fnCut = [&](int nSlot, const QString& strWhy, abi::ToolStatus status) {
        Attempt cut;                                                       // 20261006 ZJH 收场的这一次
        cut.nSlot = nSlot;                                                 // 20261006 ZJH 没轮到的模板
        cut.nErr = nErrLocate;                                             // 20261006 ZJH 定位失败码
        cut.strWhy = strWhy;                                               // 20261006 ZJH 原因
        cut.status = status;                                               // 20261006 ZJH 节点状态
        cut.nToolType = nTypeFirst;                                        // 20261007 ZJH P2-4a 错误号按第一个模板取，文本同表
        cut.ovSearch = last.ovSearch;                                      // 20261006 ZJH 留着上一次真实尝试的搜索框
        lstTried << QCoreApplication::translate("BvRoughLocateTool", "模板 %1：%2").arg(nSlot).arg(strWhy);   // 20261006 ZJH 记一笔
        last = cut;                                                        // 20261006 ZJH 按它收场
    };
    // 20261031 ZJH 候补循环：按顺序逐个模板试，首个成功即返回
    for (int j : vecTry) {
        // 20261006 ZJH 评审 m5：两次尝试之间先看急停与节拍预算——searchSlot 只在匹配之后看急停、从不看节拍，
        // 原来模板 0 找完时就算已急停 / 预算已过，也照样把候补 1..4 各找一遍（第一个模板之前 ② 已看过，这里多看一次无妨）
        if (ctx.stopRequested()) {
            // 20261031 ZJH 按已急停收场
            fnCut(j, QCoreApplication::translate("BvRoughLocateTool", "已急停"), abi::ToolStatus::Aborted);
            break;                                                         // 20261006 ZJH 不再试
        }
        // 20261031 ZJH 节拍预算用完
        if (ctx.deadlinePassed()) {
            // 20261031 ZJH 按节拍预算用完收场
            fnCut(j, QCoreApplication::translate("BvRoughLocateTool", "节拍预算已用完"), abi::ToolStatus::Timeout);
            break;                                                         // 20261006 ZJH 不再试
        }
        int nLeftMs = nLimitMs - static_cast<int>(tmFrame.elapsed());     // 20261006 ZJH 剩下的时间
        // 20261006 ZJH 单帧上限已用完：后面的候补不再试，按超时的定位失败收场（业务结果，Ok 状态）
        if (nLeftMs <= 0) {
            // 20261031 ZJH 按超时收场（业务结果）
            fnCut(j, QCoreApplication::translate("BvRoughLocateTool", "超时（%1 ms）").arg(nLimitMs), abi::ToolStatus::Ok);
            break;                                                         // 20261006 ZJH 不再试
        }
        // 20261006 ZJH P1-7 这个模板的训练状态：顶层的装配时已训好；品种的按需训练（第一次用到时在这一帧里训，之后命中缓存）
        // 20261007 ZJH P2-5a 评审 M1：顶层在分品种的节点里也是懒训练（topSlot：待训练的这时才训）
        const BvSlotState stUse = bByProduct ? productSlot(nProductReq, j, *pSet) : topSlot(j);
        nLeftMs = nLimitMs - static_cast<int>(tmFrame.elapsed());          // 20261006 ZJH P1-7 训练耗时计入这一帧的单帧上限
        // 20261006 ZJH 训练把这一帧的时间用完了：按超时的定位失败收场（模型已留在缓存里，下一帧直接用）
        if (nLeftMs <= 0) {
            // 20261007 ZJH P2-5a 复审 Minor 4：顶层（画布试跑，product = −1 或节点不分品种）另说「训练顶层模板 j」——原来一律写「品种 nProductReq + 1」，
            // 顶层时成了「品种 0」，现场以为是哪个品种的模板出了问题
            const QString strWhat = bByProduct ? QCoreApplication::translate("BvRoughLocateTool", "训练品种 %1 的模板 %2").arg(nProductReq + 1).arg(j)
                                               : QCoreApplication::translate("BvRoughLocateTool", "训练顶层模板 %1").arg(j);   // 20261007 ZJH 训的是哪一份
            // 20261031 ZJH 按超时收场，说明是训练用完了这一帧的时间
            fnCut(j, QCoreApplication::translate("BvRoughLocateTool", "超时（%1 ms）：%2 用完了这一帧的时间，模型已缓存，下一帧直接用")
                         .arg(nLimitMs).arg(strWhat), abi::ToolStatus::Ok);
            break;                                                         // 20261006 ZJH 不再试
        }
        Attempt at = searchSlot(j, fnCfg(j), stUse, hoInput, ctx, nLeftMs);   // 20261006 ZJH 用模板 j 找一遍
        // 20261006 ZJH 找到了：写结果，后面的候补不再试（BV：第一个 Search 成功即停）
        if (at.bOk) {
            const bv::BvRoughTemplate& cfg = fnCfg(j);                     // 20261006 ZJH 成功模板的配置（P1-7 按所选模板集）
            const BvSlotState& slot = stUse;                               // 20261006 ZJH 成功模板的训练状态
            const bv::BvRoughMode mode = cfg.mode;                         // 20261006 ZJH 成功的一定配置过：按它自己的方式
            const QPointF ptCogRef(slot.dCogCol, slot.dCogRow);            // 20261005 ZJH 训练域重心（x = 列、y = 行）
            // ---- 20261005 ZJH ⑩ 写结果：标量 = 第 1 个；列表 = 全部；基准 = 第 1 个的刚体 ----
            const Hit& first = at.vecHits.first();                         // 20261005 ZJH 排第 1 的
            QVariantList lstX, lstY, lstA, lstS, lstBases;                 // 20261005 ZJH 列表
            std::array<QVariantList, 4> arrLstAx, arrLstAy;                // 20261007 ZJH P2-4a 辅助点 0..3 的列表
            QVector<abi::OverlayItem> ov;                                  // 20261005 ZJH 叠加
            HalconCpp::HHomMat2D hoBase0;                                  // 20261029 ZJH 第 1 个结果的位姿：逐个算完、一个没抛才发（见循环后）
            // 20261005 ZJH 逐个结果：列表、位姿、叠加
            for (int i = 0; i < at.vecHits.size(); ++i) {
                const Hit& h = at.vecHits[i];                              // 20261005 ZJH 第 i 个
                lstX << h.dX; lstY << h.dY; lstA << h.dAngle; lstS << h.dScore;   // 20261005 ZJH 列表各加一项
                // 20261007 ZJH P2-4a 辅助点 0..3（没写的是 0，同 BV）
                for (size_t k = 0; k < 4; ++k) {
                    arrLstAx[k] << h.arrAux[k].x();                        // 20261007 ZJH x
                    arrLstAy[k] << h.arrAux[k].y();                        // 20261007 ZJH y
                }
                HalconCpp::HHomMat2D hoInst;                               // 20261005 ZJH 这个结果的位姿
                // 20261005 ZJH 匹配方式：参考图 → 当前图的刚体（重心对重心、旋转 φ = −θ），坐标 +0.5 换到像素口径——下游经 transformBasePoint
                // （affine_trans_pixel）消费，这样参考图上的参考点 O 精确落到输出的 P（位置修正节点同一口径）。不含尺度（BV 子工具随动不乘尺度）。
                // 20261029 ZJH 全仓审核 P2d1 遗留核实：+0.5 的前提是 dCogX/Y 是重心像素的**物理位置**——searchSlot 已按 cogPixelOf 把 HALCON 报的
                // 矩阵口径位置换算过来（原先直接用 HALCON 值，主点与 base 在 178° 一起偏 1.42 px，TestBvRoughLocate「A5 核实」）
                // 固定点：子工具停在训练时画的绝对位置（06 §1.6(f)）= 单位阵
                // 20261029 ZJH 全仓审核 A5「违反模块规定」第 3 条：README「17位置修正」节要求算子里的 HALCON 调用一律
                // try/catch (HException&) 转 Failed；原先这里裸在 run() 里（run 整体没有 try），异常会直接冒出插件边界。
                // 有限输入下这两步不会抛（匹配结果都是有限数），补上是守规定；基准挪到循环后再发——中途某个结果抛了时
                // 不留下第 1 个结果已发出的 base（ResultTable 没有删键的接口）
                try {
                    if (mode == bv::BvRoughMode::Fixed) hoInst.HomMat2dIdentity();   // 20261029 ZJH 固定点：单位阵
                    // 20261007 ZJH P2-4a 角度取粗定位角（精定位会把 dAngle 换成线角等）
                    else hoInst.VectorAngleToRigid(ptCogRef.y() + 0.5, ptCogRef.x() + 0.5, 0.0, h.dCogY + 0.5, h.dCogX + 0.5, -h.dRoughAngle * kDegToRad);
                    lstBases << QVariant(abi::homToTuple(hoInst));        // 20261005 ZJH 位姿六元组
                } catch (HalconCpp::HException& e) {                       // 20261031 ZJH 建位姿矩阵出错
                    nFailType = cfg.nToolType;                             // 20261029 ZJH 报错文本按成功模板的工具类型取表
                    return fail(nErrLocate, halconErrorText(e), abi::ToolStatus::Failed);   // 20261029 ZJH HALCON 异常 = 运行失败，原文后补算子名
                }
                if (i == 0) hoBase0 = hoInst;                              // 20261029 ZJH 基准 = 第 1 个（循环后再发）
                // 20261005 ZJH 叠加：匹配框（闭合折线）、主点十字、第二点十字、标签（BV 格式 "%d X:%.1f;Y:%.1f;D:%.3f;S:%.2f"）
                if (!h.vecBox.isEmpty()) {
                    abi::OverlayItem box;                                  // 20261005 ZJH 匹配框
                    box.kind = abi::OverlayKind::Polyline; box.color = abi::OverlayColor::Ok;  // 20261031 ZJH 折线，合格配色
                    box.pts = h.vecBox; box.pts.push_back(h.vecBox.first());   // 20261005 ZJH 首尾相接
                    ov.push_back(box);                                     // 20261005 ZJH 加框
                }
                ov += h.ovFine;                                            // 20261007 ZJH P2-4a 精定位段的叠加（拟合线 / 圆、拟合点、灰度框、检查窗口）
                appendCross(&ov, QPointF(h.dX, h.dY), abi::OverlayColor::Ok);   // 20261005 ZJH 主点十字
                // 20261005 ZJH 第二点十字（101 开关开着时）；20261007 ZJH P2-4a 精定位工具按实际写了的辅助点画
                if (!bv::isFineToolType(cfg.nToolType)) {
                    if (cfg.bSecondVisible) appendCross(&ov, h.arrAux[0], abi::OverlayColor::Info);   // 20261007 ZJH 101：第二参考点十字
                } else {  // 20261031 ZJH 精定位工具
                    for (size_t k = 0; k < 4; ++k) {   // 20261007 ZJH 精定位工具：实际写了的辅助点逐个画
                        if ((h.nAuxMask & (1 << k)) != 0) appendCross(&ov, h.arrAux[k], abi::OverlayColor::Info);   // 20261007 ZJH 辅助点十字
                    }
                }
                abi::OverlayItem tag;                                      // 20261005 ZJH 标签
                tag.kind = abi::OverlayKind::Text; tag.color = abi::OverlayColor::Ok;   // 20261031 ZJH 文字，合格配色
                tag.pts = {QPointF(h.dX + kCrossHalf, h.dY + kCrossHalf)};    // 20261005 ZJH 十字右下
                // 20261031 ZJH 标签文字：序号、X、Y、角度、分数
                tag.strText = QStringLiteral("%1 X:%2;Y:%3;D:%4;S:%5").arg(i + 1).arg(h.dX, 0, 'f', 1).arg(h.dY, 0, 'f', 1)
                                  .arg(h.dAngle, 0, 'f', 3).arg(h.dScore, 0, 'f', 2);   // 20261005 ZJH BV 结果标签格式
                ov.push_back(tag);                                         // 20261005 ZJH 加标签
            }
            table.setFrameMat(strNode, QLatin1String(abi::kFieldBase), hoBase0);   // 20261029 ZJH 全部位姿都建成了：发第 1 个的基准
            table.setScalar(strNode, QStringLiteral("x"), {first.dX});          // 20261005 ZJH 主点 x
            table.setScalar(strNode, QStringLiteral("y"), {first.dY});          // 20261005 ZJH 主点 y
            table.setScalar(strNode, QStringLiteral("angle"), {first.dAngle});  // 20261005 ZJH 角度
            table.setScalar(strNode, QStringLiteral("score"), {first.dScore});  // 20261005 ZJH 分数
            // 20261007 ZJH P2-4a 辅助点 0..3 与辅助角（101：aux0 = 第二点、关着为 0，辅助角恒 0；其余按各工具，没写的为 0，同 BV 缺省）
            for (size_t k = 0; k < 4; ++k) {
                const QString strK = QString::number(k);                   // 20261007 ZJH 下标
                table.setScalar(strNode, QStringLiteral("aux%1x").arg(strK), {first.arrAux[k].x()});       // 20261007 ZJH x
                table.setScalar(strNode, QStringLiteral("aux%1y").arg(strK), {first.arrAux[k].y()});       // 20261007 ZJH y
                table.setScalar(strNode, QStringLiteral("aux%1angle").arg(strK), {first.arrAuxAngle[k]});  // 20261007 ZJH 角度
            }
            table.setScalar(strNode, QStringLiteral("auxMask"), {first.nAuxMask});   // 20261007 ZJH 实际写了哪几个
            table.setScalar(strNode, QStringLiteral("toolType"), {cfg.nToolType});   // 20261007 ZJH 成功模板的工具类型
            table.setScalar(strNode, QStringLiteral("count"), {static_cast<int>(at.vecHits.size())});   // 20261005 ZJH 个数
            table.setScalar(strNode, QStringLiteral("found"), {true});          // 20261005 ZJH 找到
            table.setScalar(strNode, QStringLiteral("candidate"), {j});         // 20261006 ZJH 成功的模板号（S-TL-13：回传成功模板号）
            table.setScalar(strNode, QStringLiteral("trainSeq"), {static_cast<qlonglong>(slot.nTrainSeq)});   // 20261006 ZJH 成功模板的训练序号
            table.setScalar(strNode, QStringLiteral("xs"), lstX);               // 20261005 ZJH 全部 x
            table.setScalar(strNode, QStringLiteral("ys"), lstY);               // 20261005 ZJH 全部 y
            table.setScalar(strNode, QStringLiteral("angles"), lstA);           // 20261005 ZJH 全部角度
            table.setScalar(strNode, QStringLiteral("scores"), lstS);           // 20261005 ZJH 全部分数
            // 20261007 ZJH P2-4a 全部结果的辅助点 0..3
            for (size_t k = 0; k < 4; ++k) {
                table.setScalar(strNode, QStringLiteral("aux%1xs").arg(k), arrLstAx[k]);   // 20261007 ZJH x 列表
                table.setScalar(strNode, QStringLiteral("aux%1ys").arg(k), arrLstAy[k]);   // 20261007 ZJH y 列表
            }
            table.setScalar(strNode, QStringLiteral("bases"), lstBases);        // 20261005 ZJH 全部位姿
            // 20261005 ZJH 检查项：分数对本方式的实际门槛（区域 0.9·s、几何 s、固定点 0）；找到即合格
            abi::CheckItem itScore;                                        // 20261005 ZJH 一条检查项
            itScore.strName = QStringLiteral("分数");                      // 20261005 ZJH 项名（数据，界面按 tools_en.ts 译）
            itScore.strSource = abi::ResultTable::keyOf(strNode, QStringLiteral("score"));   // 20261005 ZJH 来源字段
            itScore.dValue = first.dScore;                                 // 20261005 ZJH 实测
            itScore.dMin = bv::effectiveMinScore(cfg);                     // 20261005 ZJH 下限
            itScore.dMax = abi::kUnlimited;                                // 20261005 ZJH 上限不限
            itScore.bOk = true;                                            // 20261005 ZJH 找到的都过了门槛
            table.setScalar(strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore}));  // 20261031 ZJH 写出唯一的检查项
            ov += at.ovSearch;                                             // 20261005 ZJH 搜索框追加在最后
            table.setScalar(strNode, QLatin1String(abi::kFieldOverlay), fnOverlayList(ov));   // 20261007 ZJH P2-4b 回映到原图坐标
            table.setScalar(strNode, QLatin1String(abi::kFieldOk), {true});    // 20261005 ZJH 节点结论
            return abi::ToolStatus::Ok;                                    // 20261005 ZJH 成功
        }
        // 20261006 ZJH 没找到：记一笔，急停立即收场，其余情形试下一个候补
        lstTried << QCoreApplication::translate("BvRoughLocateTool", "模板 %1：%2").arg(j).arg(at.strWhy.isEmpty() ? bv::errorInfoOfTool(at.nToolType, at.nErr)
                                                                                                   : QCoreApplication::translate("BvRoughLocateTool", "%1（%2）").arg(bv::errorInfoOfTool(at.nToolType, at.nErr), at.strWhy));
        last = at;                                                         // 20261006 ZJH 最后一次失败
        if (at.status == abi::ToolStatus::Aborted) break;                  // 20261006 ZJH 急停：后面的候补不再试
    }
    // ---- 20261006 ZJH 全部失败：按最后一次尝试报（BV 04 §4.4 带末模板的状态），候补号已在 ① 写成区间起点 ----
    // 20261005 ZJH 搜索框叠加：找不到也画（框画偏是最常见的现场原因）；20261007 ZJH P2-4a 精定位失败时的拟合点 / 灰度框 / 检查窗口一并画
    const QVector<abi::OverlayItem> ovLast = last.ovFail + last.ovSearch;  // 20261007 ZJH 失败叠加
    if (!ovLast.isEmpty()) table.setScalar(strNode, QLatin1String(abi::kFieldOverlay), fnOverlayList(ovLast));   // 20261007 ZJH 有就画（P2-4b 回映到原图坐标）
    // 20261006 ZJH 原因：只试了一个就是它自己的原因（与单选同口径）；试了几个就逐个列出
    const QString strWhy = lstTried.size() <= 1 ? last.strWhy : lstTried.join(QCoreApplication::translate("BvRoughLocateTool", "；"));
    nFailType = last.nToolType;                                            // 20261007 ZJH P2-4a 报错文本按末模板的工具类型
    table.setScalar(strNode, QStringLiteral("toolType"), {last.nToolType});   // 20261007 ZJH P2-4a 末模板的工具类型
    return fail(last.nErr, strWhy, last.status);                           // 20261006 ZJH 交回最后一次的错误号与状态
}

// 20261031 ZJH 105 检查工具：在推算窗口里用检查模型找一遍，只看找没找到。失败时写错误号、原因与状态
bool BvRoughLocateTool::runCheck105(const bv::BvRoughTemplate& cfg, const BvSlotState& slot, const BvRoughPose& pose, const HalconCpp::HImage& hoInput,
                                    abi::ToolContext& ctx, int nBudgetMs, QVector<abi::OverlayItem>* pOv, int* pnErr, QString* pWhy,
                                    abi::ToolStatus* pStatus) const {
    const bv::BvCheckTool& k = bv::fineOf(cfg).check;                      // 20261007 ZJH 检查工具
    *pStatus = abi::ToolStatus::Ok;                                        // 20261007 ZJH 缺省：业务失败
    // 20261007 ZJH 检查方式不是几何 / 区域（构造缺省 2「无」）：BV 直接失败且码 0（ExeRoughToolCheck default 分支）
    if (k.mode == bv::BvRoughMode::Fixed) {
        *pnErr = 0;                                                        // 20261007 ZJH 码 0
        *pWhy = QCoreApplication::translate("BvRoughLocateTool", "检查工具开着但检查方式是「无」");   // 20261007 ZJH 原因
        return false;                                                      // 20261007 ZJH 失败
    }
    const bool bGeo = k.mode == bv::BvRoughMode::Geometry;                 // 20261007 ZJH 几何检查
    const int nErrUntrained = bGeo ? -42 : -52;                            // 20261007 ZJH 检查未训练码
    const int nErrLocate = bGeo ? -41 : -51;                               // 20261007 ZJH 检查定位失败码
    // 20261007 ZJH 推算窗口（X-70：缺省照 BV 实参颠倒，开关 fixCheckWindow 按意图），搜索框 = 窗口的外接框
    const bv::BvAffineRect w = bv::checkWindowOf(k, pose.ptP, pose.ptO, pose.dThetaDeg, m_params.fixCheckWindow());
    const std::array<QPointF, 4> wc = bv::affineCorners(w);                // 20261007 ZJH 窗口四角
    QVector<QPointF> vecWin(wc.cbegin(), wc.cend());                       // 20261007 ZJH 叠加用
    vecWin.push_back(wc[0]);                                               // 20261007 ZJH 闭合
    abi::OverlayItem itWin;                                                // 20261007 ZJH 窗口图元
    itWin.kind = abi::OverlayKind::Polyline;                               // 20261007 ZJH 折线
    itWin.pts = vecWin;                                                    // 20261007 ZJH 顶点
    // 20261007 ZJH 检查模型没训成（检查关着的旧状态、或训练失败）：−42 / −52
    if (!slot.pCheck || !slot.pCheck->bTrained) {
        itWin.color = abi::OverlayColor::Ng;                               // 20261007 ZJH NG 色
        pOv->push_back(itWin);                                             // 20261007 ZJH 画窗口
        *pnErr = nErrUntrained;                                            // 20261007 ZJH 未训练码
        *pWhy = slot.pCheck ? slot.pCheck->strNoModelReason : QCoreApplication::translate("BvRoughLocateTool", "检查模板没有训练");   // 20261007 ZJH 原因
        // 20261007 ZJH P2-4a 评审 m3：未训练按配置错报（同主模板未训练 searchSlot ③），不降成业务失败
        *pStatus = abi::ToolStatus::ConfigError;                           // 20261007 ZJH 配置错
        return false;                                                      // 20261007 ZJH 失败
    }
    bv::BvRoughTemplate tc = bv::checkTemplateOf(cfg, k);                  // 20261007 ZJH 检查模板（当 101 搜：只看第 1 个、不排序、没有第二点）
    tc.searchRect = bv::boundingBoxOf(wc);                                 // 20261007 ZJH 搜索框 = 窗口外接框
    tc.pFine.reset();                                                      // 20261007 ZJH 101 没有精定位段
    const Attempt a = searchSlot(-1, tc, *slot.pCheck, hoInput, ctx, nBudgetMs);   // 20261007 ZJH 在窗口里找一遍
    // 20261007 ZJH 没找到（含全部被清晰度剔除——BV 此时仍判成功，X-77，Quartz 按 QZ-06 判失败）：−41 / −51
    if (!a.bOk) {
        itWin.color = abi::OverlayColor::Ng;                               // 20261007 ZJH NG 色
        pOv->push_back(itWin);                                             // 20261007 ZJH 画期望窗口
        *pnErr = a.status == abi::ToolStatus::ConfigError ? nErrUntrained : nErrLocate;   // 20261007 ZJH 码
        *pWhy = QCoreApplication::translate("BvRoughLocateTool", "检查模板：%1").arg(a.strWhy.isEmpty() ? bv::errorInfoOf(a.nErr) : a.strWhy);   // 20261007 ZJH 原因
        // 20261007 ZJH P2-4a 评审 m3：节点状态原样透传——没找到 / 超时 / 清晰度全剔是业务失败（Ok），急停 Aborted、HALCON 抛错 Failed、
        // 未配置 ConfigError、输入不对 BadInput 都照传（修前只传急停，其余降成业务失败，工位记录看不出是故障）
        *pStatus = a.status;                                               // 20261007 ZJH 原样透传
        return false;                                                      // 20261007 ZJH 失败
    }
    itWin.color = abi::OverlayColor::Info;                                 // 20261007 ZJH 通过：窗口画信息色
    pOv->push_back(itWin);                                                 // 20261007 ZJH 画窗口
    const Hit& hc = a.vecHits.first();                                     // 20261007 ZJH 检查结果
    if (!hc.vecBox.isEmpty()) {   // 20261007 ZJH 检查结果的匹配框
        QVector<QPointF> vecBox = hc.vecBox;                               // 20261007 ZJH 匹配框
        vecBox.push_back(hc.vecBox.first());                               // 20261007 ZJH 闭合
        abi::OverlayItem itBox;                                            // 20261007 ZJH 匹配框图元
        itBox.kind = abi::OverlayKind::Polyline;                           // 20261007 ZJH 折线
        itBox.color = abi::OverlayColor::Ok;                               // 20261007 ZJH 通过色
        itBox.pts = vecBox;                                                // 20261007 ZJH 顶点
        pOv->push_back(itBox);                                             // 20261007 ZJH 画匹配框
    }
    return true;                                                           // 20261007 ZJH 检查通过
}

}   // namespace quartz::tools
