#include "PixelToPhysicalTool.h"
#include "CheckItem.h"
#include "ICalibView.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <HalconCpp.h>
#include <QStringList>   // 20260929 ZJH ③ 修复（P4-1）：锚点兜底扫结果表的键
#include <algorithm>     // 20260929 ZJH ③ 修复（P4-1）：std::sort（键排序后取第一个，结果稳定）
#include <cmath>
#include <limits>
#include <memory>   // 20261111 ZJH P4：校正图换算的 unique_ptr
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

constexpr double kPi = 3.14159265358979323846;   // MSVC 默认不给 M_PI
constexpr double kDegToRad = kPi / 180.0;        // 20261031 ZJH 度转弧度的系数
const double kNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到 / 不可用」的数值占位

// ============================================================================
// 20260913 ZJH 精确档与近似档 —— 本文件最要紧的分野。
//
// 非线性标定（标定板解出的畸变 + 位姿）下，「1 px 等于多少 mm」**在画面不同位置、不同方向上并不相等**。
// 于是一个像素读数换算成物理量有两种做法：
//
//   精确：把这段量测的**端点各自**映到世界坐标，再在世界里算距离。
//         畸变把物理上的直边在图上弯了，但两个端点的世界坐标仍然是那条边的两端，
//         弦长就是真长度。代价只是多一次点映射，却是无近似的。
//   近似：在一个锚点处取局部比例（雅可比），乘上像素读数。
//         跨越大畸变区时会有偏差——因为这一段上各处的比例并不相同。
//
// 能走精确就绝不走近似。只有当上游给出的**本来就是一个标量**（卡尺的 value、斑点的 area，
// 端点信息已经在上游被丢掉了）才没有别的办法。
//
// 圆直径特意做成精确档：找圆是测量类最常用的一个，「半径 × 比例」在畸变下会明显偏。
// 做法是取圆周上互相垂直的两对对径点，各自映到世界求弦长再平均——四个点、两条弦，
// 既避开了「只取一个方向」的方向偏差，也避开了「按半径折算」的位置偏差。
// ============================================================================

// 20260928 ZJH ⑤a：读上游数值字段的 readNumber 挪进 ToolHelpers.h（与位置修正、几何运算三份合一），多了「多值」一档——
// 原先三份都取 lst[0]，一图多件时静默只用第一个件的值。三档口径见那里的注释

// 20260913 ZJH 两个像素点之间的**真实**距离（mm）。精确档的核心：两端各自映到世界再算
bool exactDistanceMm(const abi::ICalibView& calib, double dR1, double dC1, double dR2, double dC2,
                     double* pMm) {
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;  // 20261031 ZJH 两端点的世界坐标（mm）
    if (!calib.pixelToWorldMm(dR1, dC1, &dX1, &dY1)) return false;  // 20261031 ZJH 第一个点映不到世界平面：失败
    if (!calib.pixelToWorldMm(dR2, dC2, &dX2, &dY2)) return false;  // 20261031 ZJH 第二个点同样
    *pMm = std::hypot(dX2 - dX1, dY2 - dY1);                        // 20261031 ZJH 世界平面里的欧氏距离就是真长度
    return true;  // 20261031 ZJH 换算成功
}


// 20260929 ZJH ③ 修复（P4-1）：一对位置字段——两个都读到且都是有限数才算；任一个多值 → 接线错误（pMulti 置真、pErr 写原因）
bool readPair(const abi::ResultTable& table, const QString& strNode, const QString& strA, const QString& strB,
              double* pA, double* pB, bool* pMulti, QString* pErr) {
    QString strE;  // 20261031 ZJH 读字段时的出错原因（中转）
    const UpstreamRead ra = readUpstreamNumber(table, strNode, strA, pA, &strE);  // 20261031 ZJH 读第一个字段
    if (ra == UpstreamRead::Multi) { *pMulti = true; if (pErr) *pErr = strE; return false; }  // 20261031 ZJH 多值：接线错误，记下原因返回假
    const UpstreamRead rb = readUpstreamNumber(table, strNode, strB, pB, &strE);              // 20261031 ZJH 读第二个字段
    if (rb == UpstreamRead::Multi) { *pMulti = true; if (pErr) *pErr = strE; return false; }  // 20261031 ZJH 第二个字段多值同样算接线错误
    // 20261031 ZJH 两个都读到且都是有限数，才算有这对位置
    return ra == UpstreamRead::Ok && rb == UpstreamRead::Ok && std::isfinite(*pA) && std::isfinite(*pB);
}

// 20260929 ZJH ③ 修复（P4-1）：近似档的锚点，不依赖本轮的帧（见调用处）。取不到返回假、pErr 写给人看的原因
bool anchorOf(const abi::ResultTable& table, const QString& strNode, const abi::ToolContext& ctx, double* pRow, double* pCol, QString* pErr) {
    bool bMulti = false;  // 20261031 ZJH 是否遇到多值字段
    // ① 上游自己的位置（斑点、找圆、匹配……）
    if (readPair(table, strNode, QStringLiteral("row"), QStringLiteral("col"), pRow, pCol, &bMulti, pErr)) return true;
    if (bMulti) return false;  // 20261031 ZJH 位置字段是多值：接线错误，不再往下找
    // ② 两端点中点（拟合直线、几何运算给的 row1/col1/row2/col2）
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
    // 20261031 ZJH 两对端点都读到才取中点
    if (readPair(table, strNode, QStringLiteral("row1"), QStringLiteral("col1"), &dR1, &dC1, &bMulti, pErr)
        && readPair(table, strNode, QStringLiteral("row2"), QStringLiteral("col2"), &dR2, &dC2, &bMulti, pErr)) {
        *pRow = 0.5 * (dR1 + dR2);  // 20261031 ZJH 锚点行 = 两端点行的中点
        *pCol = 0.5 * (dC1 + dC2);  // 20261031 ZJH 锚点列 = 两端点列的中点
        return true;                // 20261031 ZJH 找到锚点
    }
    if (bMulti) return false;       // 20261031 ZJH 多值：接线错误，不再往下找
    // ③ 两条边中点（卡尺没有 row/col，只有 edge1 / edge2）
    if (readPair(table, strNode, QStringLiteral("edge1Row"), QStringLiteral("edge1Col"), &dR1, &dC1, &bMulti, pErr)
        && readPair(table, strNode, QStringLiteral("edge2Row"), QStringLiteral("edge2Col"), &dR2, &dC2, &bMulti, pErr)) {
        *pRow = 0.5 * (dR1 + dR2);  // 20261031 ZJH 锚点行 = 两条边行的中点
        *pCol = 0.5 * (dC1 + dC2);  // 20261031 ZJH 锚点列 = 两条边列的中点
        return true;                // 20261031 ZJH 找到锚点
    }
    if (bMulti) return false;       // 20261031 ZJH 多值：接线错误，不再往下找
    // ④ 结果表里图像源的图幅中心（全仓只有图像源出 width / height；键排序后取第一个两样都有的，结果稳定）
    QStringList lstKeys = table.scalarKeys();
    std::sort(lstKeys.begin(), lstKeys.end());                     // 20261031 ZJH 按键名排序，取第一个结果才稳定
    // 20261031 ZJH 逐个标量键找「节点名.width」
    for (const QString& strKey : lstKeys) {
        if (!strKey.endsWith(QStringLiteral(".width"))) continue;  // 20261031 ZJH 不是宽度键：跳过
        const QString strOwner = strKey.left(strKey.size() - 6);   // 去掉「.width」
        double dW = 0.0, dH = 0.0;  // 20261031 ZJH 图幅宽高
        QString strE;               // 20261031 ZJH 读字段的出错原因（这里不用）
        // 20261031 ZJH 宽或高读不到：换下一个键
        if (readUpstreamNumber(table, strOwner, QStringLiteral("width"), &dW, &strE) != UpstreamRead::Ok
            || readUpstreamNumber(table, strOwner, QStringLiteral("height"), &dH, &strE) != UpstreamRead::Ok) continue;
        if (!(dW > 0.0) || !(dH > 0.0)) continue;  // 20261031 ZJH 宽高不是正数：换下一个键
        *pRow = 0.5 * dH;  // 20261031 ZJH 锚点行 = 图高的一半
        *pCol = 0.5 * dW;  // 20261031 ZJH 锚点列 = 图宽的一半
        return true;       // 20261031 ZJH 找到锚点
    }
    // ⑤ 本轮的图（先判有没有图：产线文件来源的节拍帧有壳没图，原来这里 Height() 抛异常、每件 Failed）
    const abi::Frame* pFrame = ctx.frame();
    try {  // 20261031 ZJH 问图幅要碰 HALCON，异常时当作没有图
        // 20261031 ZJH 帧在且带着图
        if (pFrame && pFrame->hoImage.IsInitialized()) {
            *pRow = 0.5 * pFrame->hoImage.Height();  // 20261031 ZJH 锚点行 = 本轮图高的一半
            *pCol = 0.5 * pFrame->hoImage.Width();   // 20261031 ZJH 锚点列 = 本轮图宽的一半
            return true;  // 20261031 ZJH 找到锚点
        }
    } catch (HalconCpp::HException&) {               // 20261031 ZJH 取图幅出错：当作没有图
        // 落到下面：说清要一个位置
    }
    // 20261031 ZJH 全找不到：原因点名上游节点，说清要一个位置
    if (pErr) *pErr = QCoreApplication::translate("PixelToPhysicalTool", "近似换算要一个位置：上游 %1 没有 row/col（也没有两端点、两条边），结果表里也没有图像源的图幅").arg(strNode);
    return false;  // 20261031 ZJH 取不到锚点
}

// 20261111 ZJH P4（防重复校正）：上游量测是在几何校正后的图上做的时，像素坐标是校正图坐标——**不能**再按原图去畸变、套映射，
// 直接按校正节点输出的 pixelSize / originRow / originCol 换算（世界 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize，
// 校正图的像素是正方形，长度 = 像素长度 × pixelSize，面积 = 像素面积 × pixelSize²）。用 ICalibView 的形状包起来，下面的换算代码一行不用分叉
class RectifiedCalib final : public abi::ICalibView {
public:
    RectifiedCalib(double dPixelMm, double dOriginRow, double dOriginCol) : m_dPx(dPixelMm), m_dOr(dOriginRow), m_dOc(dOriginCol) {}   // 20261111 ZJH 校正图的像素尺寸与世界原点位置
    bool   hasScale() const override { return true; }                  // 20261111 ZJH 有换算
    double mmPerPixel() const override { return m_dPx; }               // 20261111 ZJH 校正图每像素多少毫米（行列相同）
    HalconCpp::HHomMat2D worldFromPixel() const override {            // 20261111 ZJH 像素 (row, col) → 世界 (X, Y)：X = ps·col − ps·oc，Y = ps·row − ps·or
        const double arr[6] = {0.0, m_dPx, -m_dPx * m_dOc, m_dPx, 0.0, -m_dPx * m_dOr};
        return HalconCpp::HHomMat2D(HalconCpp::HTuple(arr, 6));
    }
    bool   nonlinear() const override { return false; }                // 20261111 ZJH 正方形像素的仿射，没有非线性
    bool   pixelToWorldMm(double dRow, double dCol, double* pX, double* pY) const override {
        if (pX) *pX = m_dPx * (dCol - m_dOc);   // 20261111 ZJH X 跟列
        if (pY) *pY = m_dPx * (dRow - m_dOr);   // 20261111 ZJH Y 跟行
        return std::isfinite(m_dPx * (dCol - m_dOc)) && std::isfinite(m_dPx * (dRow - m_dOr));
    }
    bool   worldMmToPixel(double dX, double dY, double* pRow, double* pCol) const override {
        if (pRow) *pRow = dY / m_dPx + m_dOr;   // 20261111 ZJH 行 = Y / ps + or
        if (pCol) *pCol = dX / m_dPx + m_dOc;   // 20261111 ZJH 列 = X / ps + oc
        return true;
    }
    double lengthMmAt(double, double, double dLenPx, double) const override { return std::fabs(dLenPx) * m_dPx; }   // 20261111 ZJH 正方形像素：与方向无关
    double areaMm2At(double, double, double dAreaPx2) const override { return dAreaPx2 * m_dPx * m_dPx; }            // 20261111 ZJH 像素面积 × ps²
private:
    double m_dPx = 0.0;   // 20261111 ZJH 校正图每像素多少毫米
    double m_dOr = 0.0;   // 20261111 ZJH 世界原点在校正图里的行
    double m_dOc = 0.0;   // 20261111 ZJH 世界原点在校正图里的列
};

}   // namespace

// 20261031 ZJH 声明本节点写进结果表的全部输出字段：名字、显示名、类型与单位
QVector<abi::FieldDesc> PixelToPhysicalTool::outputFields() const {
    // 20260913 ZJH 单位栏写「mm/um」而不是某一个：本节点的单位由参数决定，字段描述是**静态**的
    //（paramSpecs 那套契约要求「不跑也能问」），这里没法知道运行时选了哪个。真正的单位在
    // 检查项的 strUnit 里逐条带着走，界面按那个显示
    return {field("value", "物理量", QMetaType::Double, "mm/um"),
            field("x", "世界 X", QMetaType::Double, "mm/um"),
            field("y", "世界 Y", QMetaType::Double, "mm/um"),
            field("mmPerPixel", "标称比例", QMetaType::Double, "mm/px"),
            field("nonlinear", "非线性标定", QMetaType::Bool),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20260913 ZJH 本工具不吃图，几乎不碰 HALCON——标定的 HALCON 调用都在 ICalibView 的实现里，
// 且那一侧的契约就是「绝不抛，失败返回 false / NaN」。全函数只有一处直接的 HALCON 调用
// （近似档取不到锚点时问图幅宽高），try/catch 就只包那一处，不把整个函数罩起来：
// 罩起来会让「纯数学分支里出了逻辑错」也被吞成一句 HALCON 错误
abi::ToolStatus PixelToPhysicalTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    // 20260913 ZJH S1 约定：每轮先清本节点的输出，失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 物理量、世界坐标与标称比例先记 NaN
    for (const char* szKey : {"value", "x", "y", "mmPerPixel"}) {
        table.setScalar(ctx.strNode, QLatin1String(szKey), {kNaN});       // 20261031 ZJH 这一轮还没算出来，先写 NaN
    }
    table.setScalar(ctx.strNode, QStringLiteral("nonlinear"), {false});   // 20261031 ZJH 先记不是非线性标定

    // ---- 标定 ----
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：宿主给了按节点问标定的口子就用它——本节点输入来自哪台相机就用那台的标定；
    // 输入跨相机 / 这一路没标定（多相机工位）/ 一路校正一路没有：ConfigError 并说人话原因，**不回退借用别的路**。没给口子（老宿主 / 用例）退回 pCalib
    abi::CalibBinding binding;   // 20261111 ZJH 本节点的绑定
    const abi::ICalibView* pCalib = ctx.pRun ? ctx.pRun->pCalib : nullptr;
    if (ctx.pRun && ctx.pRun->pCalibs) {
        binding = ctx.pRun->pCalibs->bindingOf(ctx.strNode);   // 20261111 ZJH 问宿主
        if (!binding.strWhy.isEmpty()) { ctx.strError = binding.strWhy; return abi::ToolStatus::ConfigError; }   // 20261111 ZJH 跨相机 / 这一路没标定 / 校正混接：原因原样交出
        pCalib = binding.pCalib;   // 20261111 ZJH 本节点那台相机的标定（单相机工位没标定为空，下面走老句子）
    }
    // 20261111 ZJH P4（防重复校正）：输入链上经过了几何校正，量到的是校正图上的坐标——按校正节点的 pixelSize / 原点直接换算，不再去畸变
    std::unique_ptr<RectifiedCalib> pRectCalib;   // 20261111 ZJH 校正图的换算（只在经过校正时建）
    if (!binding.strRectifyNode.isEmpty()) {
        const auto fnScalar = [&table, &binding](const char* szField) {   // 20261111 ZJH 读校正节点的一个标量
            const QVariantList lst = table.scalar(abi::ResultTable::keyOf(binding.strRectifyNode, QString::fromLatin1(szField)));
            return lst.isEmpty() ? kNaN : lst.first().toDouble();
        };
        const double dPx = fnScalar("pixelSize"), dOr = fnScalar("originRow"), dOc = fnScalar("originCol");   // 20261111 ZJH 校正图的像素尺寸与原点
        if (!(dPx > 0.0) || !std::isfinite(dPx) || !std::isfinite(dOr) || !std::isfinite(dOc)) {   // 20261111 ZJH 校正节点这一轮没出校正图
            ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "上游量测在几何校正「%1」的校正图上做，但它这一轮没有给出像素尺寸 / 原点（校正失败或没跑）").arg(binding.strRectifyNode);
            return abi::ToolStatus::ConfigError;   // 20261111 ZJH 配置 / 上游错
        }
        pRectCalib = std::make_unique<RectifiedCalib>(dPx, dOr, dOc);   // 20261111 ZJH 建校正图的换算
        pCalib = pRectCalib.get();                                       // 20261111 ZJH 下面的换算全按它走
    }
    // 20260913 ZJH 没有标定 → ConfigError，**绝不**退化成 1 mm/px。退化会给出一个量纲看着对、
    // 数值完全错的读数，而现场的判定上下限是按真实物理量填的，于是每一件都判 NG 或每一件都判 OK，
    // 却没有任何一条错误信息指向「这个工位没标定」
    if (!pCalib || !pCalib->hasScale()) {
        // 20261111 ZJH 两层共存：有标定却不可用（映射是按旧内参去畸变后做的、内参变了 / 没了）要说人话原因，不能笼统说「没有标定」——
        // 那样现场会去重做内参，而该重做的是映射
        const QString strWhy = pCalib ? pCalib->unusableReason() : QString();
        if (!strWhy.isEmpty()) {
            ctx.strError = strWhy;                // 20261111 ZJH 原因原样交出：「内参变了，映射要重做……」
            return abi::ToolStatus::ConfigError;  // 20261111 ZJH 配置错：标定要重做
        }
        // 20261031 ZJH 报错写明去哪里指标定，或先去标定页标一次
        ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "本工位没有标定：请在工位定义的 calibration 字段指一份 .calib.json，"
                                      "或先在标定页做一次标定");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错：工位没标定
    }
    const QString strUnit = m_params.unit();  // 20261031 ZJH 输出单位
    const bool bUm = (strUnit == QStringLiteral("um"));  // 20261031 ZJH 是否按微米输出
    // mm → 显示单位。µm 时乘 1000；标定内部一律 mm（设计规格 §0 ③）
    const double dUnitScale = bUm ? 1000.0 : 1.0;
    table.setScalar(ctx.strNode, QStringLiteral("mmPerPixel"), {pCalib->mmPerPixel()});  // 20261031 ZJH 标称比例写进结果表（供参考）
    table.setScalar(ctx.strNode, QStringLiteral("nonlinear"), {pCalib->nonlinear()});    // 20261031 ZJH 标定是否非线性写进结果表

    // ---- 按换算形状取上游、算物理量 ----
    const QString strKind = m_params.kind();
    const QString strNodeA = m_params.nodeA();  // 20261031 ZJH 上游节点名
    QString strErr;                  // 20261031 ZJH 读上游时的出错原因
    double dValueMm = kNaN;          // 待判定的那个量（长度/直径/面积），单位 mm 或 mm²
    double dWorldXMm = kNaN, dWorldYMm = kNaN;  // 20261031 ZJH 世界坐标（mm），点类换算才有
    QString strItemName;                        // 20261031 ZJH 检查项的显示名，按换算对象定
    QVector<abi::OverlayItem> vecOverlay;       // 20261031 ZJH 叠加：量测位置的标记
    // 20260913 ZJH 面积的单位后缀要跟着变（mm² / µm²），且它的换算系数是**长度系数的平方**
    // ——这一处写漏平方是面积换算最典型的错，且量纲看着还挺像，所以单列一个变量而不是就地乘
    const bool bArea = (strKind == QStringLiteral("area"));
    const double dValueScale = bArea ? dUnitScale * dUnitScale : dUnitScale;  // 20261031 ZJH 面积乘长度系数的平方

    // 20261031 ZJH 单点坐标档
    if (strKind == QStringLiteral("point")) {
        double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 上游点的行列
        // 20261031 ZJH 读上游的 row 与 col，任一读不到就是接线错误
        if (!readNumber(table, strNodeA, QStringLiteral("row"), &dRow, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("col"), &dCol, &strErr)) {
            ctx.strError = strErr;      // 20261031 ZJH 原因原样交出
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
        }
        // 20261031 ZJH 上游点是 NaN：只发一条 NaN 检查项
        if (std::isnan(dRow) || std::isnan(dCol)) {
            // 20260913 ZJH 上游这一帧没量到：业务 NG，不是设备故障。发一条 NaN 检查项让判定去收
            strItemName = QStringLiteral("世界坐标");
        } else if (pCalib->pixelToWorldMm(dRow, dCol, &dWorldXMm, &dWorldYMm)) {  // 20261031 ZJH 映到了世界坐标
            // 20260913 ZJH 单点没有「一个待判定的标量」，把到世界原点的距离当 value——
            // 现场用单点模式多半是要看「这个特征离基准原点多远」，判定项按这个量填上下限才有意义
            dValueMm = std::hypot(dWorldXMm, dWorldYMm);
            strItemName = QStringLiteral("离原点距离");  // 20261031 ZJH 检查项名
            abi::OverlayItem pt;                    // 20261031 ZJH 在点上画个小圆作标记
            pt.kind = abi::OverlayKind::Circle; pt.color = abi::OverlayColor::Info;  // 20261031 ZJH 圆形叠加，先用信息色
            pt.dRow = dRow; pt.dCol = dCol; pt.dRadius = 4.0;                        // 20261031 ZJH 圆心是这个点，半径 4 px
            vecOverlay.push_back(pt);               // 20261031 ZJH 加进叠加
        } else {  // 20261031 ZJH 映不到世界平面：换算失败
            // 20261031 ZJH 报错带上像素点坐标
            ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：像素点 (%1, %2) 映不到世界平面").arg(dRow).arg(dCol);
            return abi::ToolStatus::Failed;         // 20261031 ZJH 失败
        }
    } else if (strKind == QStringLiteral("twoPoints")) {  // 20261031 ZJH 两点距离档
        // 20260913 ZJH 第二个点两种来法：另一个节点的 row/col，或同一节点的 row2/col2。
        // 后者对应拟合直线与几何运算——它们输出的就是一条线段的两端，最常见的量距用法
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
        const bool bTwoNodes = !m_params.nodeB().trimmed().isEmpty();  // 20261031 ZJH 填了第二节点就从两个节点各取一个点
        // 20261031 ZJH 两种来法都按顺序读四个数，任一读不到就停
        const bool bGot = bTwoNodes
            ? (readNumber(table, strNodeA, QStringLiteral("row"), &dR1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col"), &dC1, &strErr)
               && readNumber(table, m_params.nodeB(), QStringLiteral("row"), &dR2, &strErr)
               && readNumber(table, m_params.nodeB(), QStringLiteral("col"), &dC2, &strErr))
            : (readNumber(table, strNodeA, QStringLiteral("row1"), &dR1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col1"), &dC1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("row2"), &dR2, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col2"), &dC2, &strErr));
        if (!bGot) { ctx.strError = strErr; return abi::ToolStatus::BadInput; }  // 20261031 ZJH 读不到：接线错误
        strItemName = QStringLiteral("两点距离");  // 20261031 ZJH 检查项名
        // 20261031 ZJH 四个数都不是 NaN 才换算，有 NaN 就只发 NaN 检查项
        if (!std::isnan(dR1) && !std::isnan(dC1) && !std::isnan(dR2) && !std::isnan(dC2)) {
            // 20261031 ZJH 精确档：两端各自映到世界再求距离，失败就报错
            if (!exactDistanceMm(*pCalib, dR1, dC1, dR2, dC2, &dValueMm)) {
                // 20261031 ZJH 报错：这两个点映不到世界平面
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：这两个点映不到世界平面");
                return abi::ToolStatus::Failed;  // 20261031 ZJH 失败
            }
            // 起点的世界坐标一并给出去，下游要引用位置时用得上
            pCalib->pixelToWorldMm(dR1, dC1, &dWorldXMm, &dWorldYMm);
            abi::OverlayItem seg;  // 20261031 ZJH 两点连线作叠加
            seg.kind = abi::OverlayKind::Polyline; seg.color = abi::OverlayColor::Info;  // 20261031 ZJH 折线叠加，先用信息色
            seg.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};   // 叠加坐标是 (col=x, row=y)
            vecOverlay.push_back(seg);  // 20261031 ZJH 加进叠加
        }
    } else if (strKind == QStringLiteral("circle")) {           // 20261031 ZJH 圆直径档
        double dRow = 0.0, dCol = 0.0, dRadius = 0.0;  // 20261031 ZJH 上游圆的圆心与半径
        // 20261031 ZJH 读上游的 row、col、radius，任一读不到就是接线错误
        if (!readNumber(table, strNodeA, QStringLiteral("row"), &dRow, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("col"), &dCol, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("radius"), &dRadius, &strErr)) {
            ctx.strError = strErr;  // 20261031 ZJH 原因原样交出
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
        }
        strItemName = QStringLiteral("直径");    // 20261031 ZJH 检查项名
        // 20261031 ZJH 三个数都不是 NaN 才换算
        if (!std::isnan(dRow) && !std::isnan(dCol) && !std::isnan(dRadius)) {
            // 20260913 ZJH 精确档：取圆周上互相垂直的两对对径点，各自映到世界求弦长再平均。
            // 不用「半径 × 标称比例」——那是近似档，在畸变下会明显偏；也不只取一个方向——
            // 各向异性（或斜视）下横直径与竖直径本来就不等，平均才是这个圆的代表直径
            double dHoriz = 0.0, dVert = 0.0;
            // 20261031 ZJH 水平方向的一对对径点：同一行、左右各一个半径
            const bool bH = exactDistanceMm(*pCalib, dRow, dCol - dRadius, dRow, dCol + dRadius, &dHoriz);
            // 20261031 ZJH 竖直方向的一对对径点：同一列、上下各一个半径
            const bool bV = exactDistanceMm(*pCalib, dRow - dRadius, dCol, dRow + dRadius, dCol, &dVert);
            if (!bH || !bV) {  // 20261031 ZJH 任一对映不到世界平面
                // 20261031 ZJH 报错：圆周上的点映不到世界平面
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：圆周上的点映不到世界平面");
                return abi::ToolStatus::Failed;  // 20261031 ZJH 失败
            }
            dValueMm = 0.5 * (dHoriz + dVert);   // 20261031 ZJH 两条弦长取平均作直径
            pCalib->pixelToWorldMm(dRow, dCol, &dWorldXMm, &dWorldYMm);  // 20261031 ZJH 圆心的世界坐标一并给出
            abi::OverlayItem circ;               // 20261031 ZJH 画出上游的圆作叠加
            circ.kind = abi::OverlayKind::Circle; circ.color = abi::OverlayColor::Info;  // 20261031 ZJH 圆形叠加，先用信息色
            circ.dRow = dRow; circ.dCol = dCol; circ.dRadius = dRadius;                  // 20261031 ZJH 圆心与半径照上游
            vecOverlay.push_back(circ);          // 20261031 ZJH 加进叠加
        }
    } else if (strKind == QStringLiteral("length") || bArea) {  // 20261031 ZJH 长度值或面积值档（近似）
        double dRaw = 0.0;                       // 20261031 ZJH 上游的像素读数
        // 20261031 ZJH 读上游填的标量字段，读不到就是接线错误
        if (!readNumber(table, strNodeA, m_params.valueField(), &dRaw, &strErr)) {
            ctx.strError = strErr;               // 20261031 ZJH 原因原样交出
            return abi::ToolStatus::BadInput;    // 20261031 ZJH 接线错误
        }
        strItemName = bArea ? QStringLiteral("面积") : QStringLiteral("长度");  // 20261031 ZJH 检查项名按长度或面积
        // 20260929 ZJH ③ 修复（P4-1）：这一件没量到（NaN）直接业务 NG——不去找锚点（没量到时上游的位置多半也是 NaN，
        // 原来会一路退到「本轮图的中心」，产线节拍帧没图就 Failed，把「这一件不合格」变成「设备出错」）
        if (!std::isnan(dRaw)) {
            // 20260913 ZJH 近似档的锚点：优先取上游那一处量测的位置。**位置很重要**——非线性标定下画面中心与边缘的比例能差百分之几。
            // 20260929 ZJH ③ 修复（P4-1）：不再依赖本轮的帧——依次取 row/col → 两端点中点（拟合直线、几何运算）→ 两条边中点（卡尺）
            // → 结果表里图像源的图幅中心 → 本轮的图（先判有没有图）；多值照报 BadInput（⑤a：一图多件的列表是接线错误）
            double dAnchorRow = 0.0, dAnchorCol = 0.0;
            // 20261031 ZJH 依次找锚点，找不到或遇到多值都按接线错误报
            if (!anchorOf(table, strNodeA, ctx, &dAnchorRow, &dAnchorCol, &strErr)) {
                ctx.strError = strErr;  // 20261031 ZJH 原因原样交出
                return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
            }
            // 20261031 ZJH 面积按锚点处的雅可比行列式折算，长度按锚点处、给定方向折算
            dValueMm = bArea ? pCalib->areaMm2At(dAnchorRow, dAnchorCol, dRaw)
                             : pCalib->lengthMmAt(dAnchorRow, dAnchorCol, dRaw, m_params.dirDeg() * kDegToRad);
            // 20261031 ZJH 算不出局部比例：换算失败
            if (std::isnan(dValueMm)) {
                // 20261031 ZJH 报错带上锚点坐标
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：锚点 (%1, %2) 处算不出局部比例")
                                   .arg(dAnchorRow).arg(dAnchorCol);
                return abi::ToolStatus::Failed;  // 20261031 ZJH 失败
            }
            pCalib->pixelToWorldMm(dAnchorRow, dAnchorCol, &dWorldXMm, &dWorldYMm);  // 20261031 ZJH 锚点的世界坐标一并给出
        }
    } else {  // 20261031 ZJH 未知的换算对象（防御）
        // 20260913 ZJH 参数校验已经把枚举挡在外面了，这里是防御：真走到说明 specs() 与本函数的分支不同步
        ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "未知的换算对象：%1").arg(strKind);
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错
    }

    // ---- 换单位、判定、发结果 ----
    const double dValueOut = std::isnan(dValueMm) ? kNaN : dValueMm * dValueScale;
    const double dXOut = std::isnan(dWorldXMm) ? kNaN : dWorldXMm * dUnitScale;  // 20261031 ZJH 世界 X 换成输出单位
    const double dYOut = std::isnan(dWorldYMm) ? kNaN : dWorldYMm * dUnitScale;  // 20261031 ZJH 世界 Y 换成输出单位
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValueOut});          // 20261031 ZJH 物理量写进结果表
    table.setScalar(ctx.strNode, QStringLiteral("x"), {dXOut});                  // 20261031 ZJH 世界 X 写进结果表
    table.setScalar(ctx.strNode, QStringLiteral("y"), {dYOut});                  // 20261031 ZJH 世界 Y 写进结果表

    abi::CheckItem item;  // 20261031 ZJH 唯一一条检查项
    item.strName = strItemName;  // 20261031 ZJH 显示名按换算对象
    item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));  // 20261031 ZJH 来源字段
    item.dValue = dValueOut;     // 20261031 ZJH 输出单位下的物理量
    item.dMin = m_params.valueMin();  // 20261031 ZJH 下限（物理单位）
    item.dMax = m_params.valueMax();  // 20261031 ZJH 上限（物理单位）
    // 20260913 ZJH 单位后缀带上平方：面积是 mm² / µm²。界面直接显示这个字符串，
    // 写成 mm 会让现场以为是长度
    item.strUnit = bArea ? (bUm ? QStringLiteral("um²") : QStringLiteral("mm²")) : strUnit;
    // 20260913 ZJH NaN 永远不在范围内（CheckItem::inRange 的契约）：上游没量到就是 NG，
    // 不是「没有限值所以通过」
    item.bOk = abi::CheckItem::inRange(item.dValue, item.dMin, item.dMax);
    // 20261031 ZJH 叠加按判定上色
    for (abi::OverlayItem& ov : vecOverlay) ov.color = item.bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;

    // 20261031 ZJH 检查项写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    // 20261031 ZJH 叠加写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(vecOverlay));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {item.bOk});  // 20261031 ZJH 本节点判定
    // 20260913 ZJH 判定不通过**不是**算子失败：算子成功地量到了一个不合格的值，返回 Ok，
    // 由判定节点去汇总 NG（全仓库一致的分工）
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
