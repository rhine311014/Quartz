// 20261012 ZJH Q5 easyTouch 式取样与一键调优（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §1）
#include "TouchSample.h"
#include "RoiBase.h"   // 20261026 ZJH P2-d1：圆 / 转框的换算（编辑器画框同一套）
#include "TouchInternal.h"     // 20261021 ZJH Q16b：斑点 / 匹配 / 读码 / OCR 的实现入口（TouchObjects.cpp / TouchReaders.cpp）
#include "BaseTransform.h"     // 20261012 ZJH Q5 评审 A-5：ROI 参考系换算（与工具运行时同一套像素口径）
#include "FramePick.h"         // 20261026 ZJH P2-c1：abi::frameOfCamera（与图像源算子同一个挑法）
#include <QCoreApplication>   // QCoreApplication::translate
#include <utility>             // 20261012 ZJH Q5 评审 A-10：std::pair
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <initializer_list>    // 20261021 ZJH Q16b：照抄键表
#include <vector>

namespace quartz::vision::touch {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261012 ZJH π
// 20261012 ZJH 噪声口径：低于最强幅值这个比例的候选才算噪声（框里另一条真边不能当噪声，否则阈值被抬到量不到边）
constexpr double kNoiseFrac = 0.25;

// 20261012 ZJH 参数键（照插件 CaliperParams / FindCircleParams / FitLineParams；一致性由合同用例钉住）
const QString kKeyMeasureRoi = QStringLiteral("measureRoi");   // 卡尺的量测矩形（rect2）
const QString kKeyThreshold = QStringLiteral("threshold");     // 边幅值阈值 [1, 255]
const QString kKeyTransition = QStringLiteral("transition");   // 边极性
const QString kKeySigma = QStringLiteral("sigma");             // 平滑 σ
const QString kKeyMode = QStringLiteral("mode");               // 卡尺模式 pairs / pos

// 20261012 ZJH 写失败原因的统一出口
TouchProposal failed(TouchTool eTool, const QString& strWhy) {
    TouchProposal p;  // 20261031 ZJH bOk 缺省为假
    p.eTool = eTool;  // 20261031 ZJH 哪类工具
    p.strWhy = strWhy;  // 20261031 ZJH 失败原因
    return p;           // 20261031 ZJH 返回失败建议
}

// 20261012 ZJH Q5 评审 A-9：量测、求导、提边认 byte / uint2 / real；别的类型（int1 / int2 / int4 …）只在用到的那一块上转 real，不整幅转
bool nativeType(const HalconCpp::HImage& img) {
    const QString strType = QString::fromUtf8(img.GetImageType().S().Text());   // 20261012 ZJH 像素类型
    return strType == QStringLiteral("byte") || strType == QStringLiteral("uint2") || strType == QStringLiteral("real");  // 20261031 ZJH 这三种是量测算子直接认的类型
}
// 20261012 ZJH 一块图转成能量测的类型（已经是就原样，不拷像素）
HalconCpp::HImage asNative(const HalconCpp::HImage& img) { return nativeType(img) ? img : img.ConvertImageType("real"); }

// 20261012 ZJH 工作图：多通道取第一通道（工具也只读第一通道）。Q5 评审 A-4：宿主交来的应是工具真读的那张——
// 图像源转过灰度的已是单通道，彩图只有图像源没开转灰度时才会到这里。类型转换不在这里整幅做（见 asNative）
HalconCpp::HImage workImage(const HalconCpp::HImage& hoImage) {
    return hoImage.CountChannels().L() > 1 ? hoImage.AccessChannel(1) : hoImage;  // 20261031 ZJH 多通道取第一通道（HALCON 通道号 1 起）
}

// 20261012 ZJH 局部窗口：光标为中心、半宽 dHalf，夹到图内；crop_part 出小图（坐标原点 dRow0 / dCol0）
struct Window {
    HalconCpp::HImage img;   // 小图
    double dRow0 = 0.0;      // 小图原点在原图里的行
    double dCol0 = 0.0;      // 列
    Hlong nW = 0;            // 小图宽
    Hlong nH = 0;            // 小图高
};
// 20261031 ZJH 光标周围裁一块小图，夹到图内，记下原点与尺寸
bool cropWindow(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, double dHalf, Window* pOut) {
    const Hlong nR0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dRow - dHalf)));            // 20261012 ZJH 上
    const Hlong nC0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dCol - dHalf)));            // 20261012 ZJH 左
    const Hlong nR1 = std::min<Hlong>(nImgH - 1, static_cast<Hlong>(std::ceil(dRow + dHalf)));     // 20261012 ZJH 下
    const Hlong nC1 = std::min<Hlong>(nImgW - 1, static_cast<Hlong>(std::ceil(dCol + dHalf)));     // 20261012 ZJH 右
    if (nR1 - nR0 < 4 || nC1 - nC0 < 4) return false;   // 20261012 ZJH 窗口太小（光标贴着图边外）
    pOut->img = asNative(img.CropPart(nR0, nC0, nC1 - nC0 + 1, nR1 - nR0 + 1));   // 20261012 ZJH Q5 评审 A-9：裁下来再转类型
    pOut->dRow0 = static_cast<double>(nR0);             // 20261031 ZJH 小图原点行
    pOut->dCol0 = static_cast<double>(nC0);             // 20261031 ZJH 小图原点列
    pOut->nW = nC1 - nC0 + 1;  // 20261031 ZJH 小图宽
    pOut->nH = nR1 - nR0 + 1;  // 20261031 ZJH 小图高
    return true;               // 20261031 ZJH 裁成
}

// 20261012 ZJH 一条量测边（原图坐标）。dPos = 沿量测方向相对量测框中心的有符号位置
struct EdgePt {
    double dRow = 0.0;   // 行
    double dCol = 0.0;   // 列
    double dAmp = 0.0;   // 幅值（带符号：正 = 沿量测方向暗到亮）
    double dPos = 0.0;   // 有符号位置
};

// 20261012 ZJH 沿 rect2（中心、φ、半长、半宽）量全部边（阈值 1、极性 all）。量测方向 = rect2 主轴 (−sinφ, cosφ)（行、列），
// 位置投影同 CaliperTool：Δcol·cosφ − Δrow·sinφ。Q5 评审 A-9：非原生类型只裁量测框外接的那一块转 real 再量（坐标加回原点）
std::vector<EdgePt> measureAll(const HalconCpp::HImage& img, Hlong nW, Hlong nH, double dRow, double dCol, double dPhi, double dLen1, double dLen2,
                               double dSigma) {
    std::vector<EdgePt> vec;   // 20261012 ZJH 结果
    HalconCpp::HImage hoM = img;     // 20261012 ZJH 实际量的那张
    double dR0 = 0.0, dC0 = 0.0;     // 20261012 ZJH 它在原图里的原点
    Hlong nMW = nW, nMH = nH;        // 20261012 ZJH 它的尺寸
    if (!nativeType(img)) {          // 20261031 ZJH 非原生类型：只裁量测框外接那一块再转
        Window w;                    // 20261031 ZJH 量测框外接的小图
        // 20261031 ZJH 小图半宽取量测框半对角线加平滑核余量，裁不出就返回空表
        if (!cropWindow(img, nW, nH, dRow, dCol, std::hypot(dLen1, dLen2) + 3.0 * dSigma + 3.0, &w)) return vec;   // 20261012 ZJH 框整个在图外：量不到
        hoM = w.img;                 // 20261031 ZJH 改量这块小图
        dR0 = w.dRow0;               // 20261031 ZJH 记下原点行
        dC0 = w.dCol0;               // 20261031 ZJH 记下原点列
        nMW = w.nW;                  // 20261031 ZJH 记下小图宽
        nMH = w.nH;                  // 20261031 ZJH 记下小图高
    }
    // 20261031 ZJH 量测句柄：框中心换到小图坐标，双线性插值
    const HalconCpp::HMeasure m(dRow - dR0, dCol - dC0, dPhi, dLen1, dLen2, nMW, nMH, "bilinear");
    HalconCpp::HTuple htR, htC, htA, htD;   // 20261012 ZJH 行、列、幅值、相邻距离
    // 20261031 ZJH 阈值 1、极性全部，量出全部候选边
    m.MeasurePos(hoM, dSigma, 1.0, "all", "all", &htR, &htC, &htA, &htD);
    for (Hlong i = 0; i < htA.Length(); ++i) {  // 20261031 ZJH 逐条候选转成边点
        EdgePt e;  // 20261031 ZJH 一条边
        e.dRow = htR[i].D() + dR0;              // 20261031 ZJH 行坐标加回原点
        e.dCol = htC[i].D() + dC0;              // 20261031 ZJH 列坐标加回原点
        e.dAmp = htA[i].D();                    // 20261031 ZJH 带号幅值
        // 20261031 ZJH 沿量测方向相对框中心的有符号位置
        e.dPos = (e.dCol - dCol) * std::cos(dPhi) - (e.dRow - dRow) * std::sin(dPhi);
        vec.push_back(e);                       // 20261031 ZJH 收下
    }
    return vec;  // 20261031 ZJH 返回全部边点
}

// 20261012 ZJH 一组非负数的 q 分位（0–1；空 → dEmpty）
double quantile(std::vector<double> vec, double dQ, double dEmpty) {
    if (vec.empty()) return dEmpty;  // 20261031 ZJH 空表给缺省
    std::sort(vec.begin(), vec.end());  // 20261031 ZJH 升序排列
    // 20261031 ZJH 第 q 分位的下标，四舍五入
    const std::size_t k = static_cast<std::size_t>(std::clamp(dQ, 0.0, 1.0) * static_cast<double>(vec.size() - 1) + 0.5);
    return vec[std::min(k, vec.size() - 1)];  // 20261031 ZJH 返回分位值，下标防越界
}

// 20261012 ZJH 角度归一到 (−π, π]
double wrapPi(double d) {
    while (d > kPi) d -= 2.0 * kPi;  // 20261031 ZJH 大于 π 就减一圈
    while (d <= -kPi) d += 2.0 * kPi;  // 20261031 ZJH 不大于 −π 就加一圈
    return d;                        // 20261031 ZJH 返回归一后的角度
}

// 20261012 ZJH 阈值：0.5 × 目标幅值、不低于噪声 × 3，夹到 [1, 255] 取整（工具参数的上下限）。
// Q5 评审 A-1：封顶在 0.8 × 目标幅值——阈值高过目标，工具就量不到它（宁可放进少量噪声）。噪声 × 3 超过 255（16 位图、噪声大）时
// 阈值压不住噪声；取整之后不低于目标（目标幅值 ≤ 1）时量不到：都返回假，pWhy 写原因
bool thresholdFor(double dTarget, double dNoise, double* pThr, QString* pWhy) {
    const double dT = std::fabs(dTarget);   // 20261012 ZJH 目标幅值
    if (3.0 * dNoise > 255.0) {             // 20261012 ZJH 工具阈值上限 255：压不住
        // 20261031 ZJH 写明原因
        if (pWhy) *pWhy = QCoreApplication::translate("TouchSample", "阈值上限 255 压不住噪声（噪声 %1）：先把图降到 8 位或加平滑").arg(dNoise, 0, 'f', 0);
        return false;                       // 20261031 ZJH 返回定不下来
    }
    // 20261031 ZJH 半幅值与三倍噪声取大，再封顶在 0.8 倍目标，夹到 1 到 255 取整
    const double dThr = std::round(std::clamp(std::min(std::max(0.5 * dT, 3.0 * dNoise), 0.8 * dT), 1.0, 255.0));
    if (!(dThr < dT)) {                     // 20261012 ZJH 最低的 1 也不比目标低：量不到
        // 20261031 ZJH 写明原因
        if (pWhy) *pWhy = QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，阈值最低 1 也量不到").arg(dT, 0, 'f', 1);
        return false;                       // 20261031 ZJH 返回定不下来
    }
    *pThr = dThr;  // 20261031 ZJH 交出阈值
    return true;   // 20261031 ZJH 定下来了
}

// 20261012 ZJH Q5 评审 A-1：把阈值抬过一条会被工具先量到的边 dCompete（单边：按选边口径在目标前 / 后的同极性边；边对：两边之间与对边同号的弱边）。
// 抬到 1.2 × 它 + 1，封顶在它与目标的中点、且不超过 0.8 × 目标；封顶之后还压不过它就分不开（返回假，调用方说原因）。它本来就压得住时什么都不改
bool raiseAbove(double dCompete, double dTarget, double* pThr) {
    const double dC = std::fabs(dCompete), dT = std::fabs(dTarget);          // 20261031 ZJH 两者都取绝对值
    if (!(dC > 0.0) || *pThr > dC) return true;                              // 20261012 ZJH 没有，或本来就压得住
    const double dCap = std::min(0.5 * (dC + dT), 0.8 * dT);                 // 20261012 ZJH 封顶
    // 20261031 ZJH 抬到 1.2 倍竞争边加 1，不超过封顶，夹到 1 到 255 取整
    const double dThr = std::round(std::clamp(std::min(1.2 * dC + 1.0, dCap), 1.0, 255.0));
    if (!(dThr > dC && dThr < dT)) return false;                             // 20261012 ZJH 分不开
    *pThr = std::max(*pThr, dThr);  // 20261031 ZJH 只往上抬，不降低原阈值
    return true;                    // 20261031 ZJH 抬过去了
}

// 20261012 ZJH 竞争边只比目标弱百分之几（摘要用；不比目标弱写 0）
int weakerPercent(double dCompete, double dTarget) {
    // 20261031 ZJH 百分比取整，不小于 0，目标近零时防除零
    return std::max(0, static_cast<int>(std::lround(100.0 * (1.0 - std::fabs(dCompete) / std::max(1e-9, std::fabs(dTarget))))));
}

// 20261012 ZJH Q5 评审 A-10：edges_sub_pix 的单次上限（文档写明支持取消式超时）。set_operator_timeout 是本线程的持久状态，出作用域就清
// （同 06检测工具/00公共 的 ScopedOperatorTimeout；本模块不依赖检测工具的头文件，照写一份）
constexpr double kEdgesTimeoutS = 0.3;   // 20261012 ZJH 秒：悬停在界面线程上算，宁可说「太乱」也不卡住界面
constexpr Herror kErrTimeout = 9400;     // 20261012 ZJH H_ERR_TIMEOUT
// 20261031 ZJH 作用域守卫：构造时给提边算子设超时，析构时撤掉
class EdgesTimeout {
public:
    // 20261031 ZJH 构造：提边算子超时即取消
    EdgesTimeout() { HalconCpp::SetOperatorTimeout(HalconCpp::HTuple("edges_sub_pix"), HalconCpp::HTuple(kEdgesTimeoutS), HalconCpp::HTuple("cancel")); }
    ~EdgesTimeout() {  // 20261031 ZJH 析构：撤掉超时
        try {   // 20261012 ZJH 析构绝不抛：清不掉只是少一层保护
            // 20261031 ZJH 超时设回 off
            HalconCpp::SetOperatorTimeout(HalconCpp::HTuple("edges_sub_pix"), HalconCpp::HTuple("off"), HalconCpp::HTuple("cancel"));
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 清不掉就算了
        }
    }
    EdgesTimeout(const EdgesTimeout&) = delete;  // 20261031 ZJH 禁止拷贝
    EdgesTimeout& operator=(const EdgesTimeout&) = delete;  // 20261031 ZJH 禁止赋值
};

// 20261012 ZJH Q5 评审 A-11：一段轮廓够不够直——拟合直线后 90% 的点离线 ≤ max(1, 1.5% 长度)。
// lines_circles 分段时，两端带圆角的直边会被近似成大半径圆弧（cont_approx ≠ −1），只看 cont_approx 会把它当成弧拒掉
bool straightEnough(const HalconCpp::HXLDCont& hoSeg) {
    HalconCpp::HTuple htR, htC;           // 20261031 ZJH 轮廓点
    hoSeg.GetContourXld(&htR, &htC);      // 20261031 ZJH 取出轮廓点
    if (htR.Length() < 5) return false;   // 20261012 ZJH 太短：不下结论
    double dRb = 0.0, dCb = 0.0, dRe = 0.0, dCe = 0.0, dNr = 0.0, dNc = 0.0, dDist = 0.0;  // 20261031 ZJH 拟合直线的起止点、法向与距离
    // 20261031 ZJH 按 tukey 权重拟合直线
    hoSeg.FitLineContourXld("tukey", -1, 0, 5, 2.0, &dRb, &dCb, &dRe, &dCe, &dNr, &dNc, &dDist);
    std::vector<double> vecDev;   // 20261012 ZJH 各点到拟合直线的距离（直线式 Nr·r + Nc·c = Dist）
    // 20261031 ZJH 逐点算到拟合直线的距离
    for (Hlong k = 0; k < htR.Length(); ++k) vecDev.push_back(std::fabs(dNr * htR[k].D() + dNc * htC[k].D() - dDist));
    // 20261031 ZJH 九成点的偏离不超过 max(1, 1.5% 长度) 才算够直
    return quantile(vecDev, 0.9, 1e30) <= std::max(1.0, 0.015 * std::hypot(dRe - dRb, dCe - dCb));
}

// 20261012 ZJH rect2 的四个角（原图坐标；x = 列、y = 行）——主轴 u = (−sinφ, cosφ)、副轴 v = (cosφ, sinφ)（行、列）
QVector<QPointF> rect2Corners(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);   // 20261012 ZJH 主轴（量测方向）
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);    // 20261012 ZJH 副轴
    QVector<QPointF> vec;  // 20261031 ZJH 四个角加闭合点
    static const int s_arrSign[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};   // 20261012 ZJH 四个角：主轴 ±、副轴 ±（顺着走一圈）
    for (const auto& s : s_arrSign) {  // 20261031 ZJH 逐个角
        // 20261031 ZJH 角点行：中心加主轴与副轴的分量
        const double dR = dRow + s[0] * dLen1 * dUr + s[1] * dLen2 * dVr;
        // 20261031 ZJH 角点列
        const double dC = dCol + s[0] * dLen1 * dUc + s[1] * dLen2 * dVc;
        vec.push_back(QPointF(dC, dR));  // 20261031 ZJH 按列、行顺序放点
    }
    vec.push_back(vec.first());   // 20261012 ZJH 闭合
    return vec;                   // 20261031 ZJH 返回四角折线
}

// 20261012 ZJH 一条折线图元
abi::OverlayItem polyline(const QVector<QPointF>& pts) {
    abi::OverlayItem it;  // 20261031 ZJH 折线图元
    it.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 图元种类：折线
    it.pts = pts;         // 20261031 ZJH 点列
    return it;            // 20261031 ZJH 返回图元
}

// 20261012 ZJH 过边点、沿副轴（边的切向）的一小段线：预览里标出量到的边
abi::OverlayItem edgeTick(const EdgePt& e, double dPhi, double dHalf) {
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);   // 20261012 ZJH 切向
    // 20261031 ZJH 以边点为中点、沿切向两侧各 dHalf 的线段
    return polyline({QPointF(e.dCol - dHalf * dVc, e.dRow - dHalf * dVr), QPointF(e.dCol + dHalf * dVc, e.dRow + dHalf * dVr)});
}

// 20261012 ZJH 光标处的边：局部窗口里高斯导数找幅值最大的像素，沿它的梯度方向（暗→亮）量出亚像素边点
struct CursorEdge {
    bool bOk = false;         // 20261031 ZJH 找到了
    EdgePt e;                 // 原图坐标的亚像素边点（幅值为正：量测方向就是暗到亮）
    double dPhi = 0.0;        // 量测方向（暗→亮）对应的 rect2 φ
    double dWinNoise = 0.0;   // 窗口里梯度幅值的中位数（平坦处的噪声水平）
    double dLen2 = 3.0;       // 沿边能延伸的半长（夹到 [2, 20]）
    double dGrad = 0.0;       // 20261012 ZJH Q5-T2 拾取像素的梯度幅值（找圆 / 找线的 canny 阈值按它定）
    QString strWhy;           // 20261031 ZJH 失败原因
};
// 20261031 ZJH 光标处的边：找梯度最大的像素，沿梯度方向量出亚像素边点并估沿边长度
CursorEdge cursorEdge(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    CursorEdge out;           // 20261031 ZJH 结果
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);           // 20261012 ZJH 求导平滑（同工具 σ 的取值范围）
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);     // 20261012 ZJH 拾取半径
    Window w;                 // 20261031 ZJH 局部窗口
    // 20261031 ZJH 窗口罩住拾取圆与求导核
    if (!cropWindow(img, nImgW, nImgH, dRow, dCol, dPick + 24.0 + 3.0 * dSigma, &w)) {
        // 20261031 ZJH 写原因
        out.strWhy = QCoreApplication::translate("TouchSample", "光标贴着图边，取不出一块局部窗口");
        return out;           // 20261031 ZJH 返回失败
    }
    const HalconCpp::HImage hoGx = w.img.DerivateGauss(dSigma, "x");   // 20261012 ZJH ∂/∂列（列增大方向变亮为正）
    const HalconCpp::HImage hoGy = w.img.DerivateGauss(dSigma, "y");   // 20261012 ZJH ∂/∂行（行增大方向变亮为正）
    // 20261012 ZJH ① 窗口噪声：每 4 像素取一点的梯度幅值中位数（边只占少数像素，中位数落在平坦处）
    HalconCpp::HTuple htGr, htGc;
    for (Hlong r = 0; r < w.nH; r += 4) {  // 20261031 ZJH 行方向每 4 像素一点
        for (Hlong c = 0; c < w.nW; c += 4) {  // 20261031 ZJH 列方向每 4 像素一点
            htGr.Append(r);                    // 20261031 ZJH 采样点行
            htGc.Append(c);                    // 20261031 ZJH 采样点列
        }
    }
    // 20261031 ZJH 采样点的列向、行向导数
    const HalconCpp::HTuple htSx = hoGx.GetGrayval(htGr, htGc), htSy = hoGy.GetGrayval(htGr, htGc);
    std::vector<double> vecAmp;  // 20261031 ZJH 各采样点的梯度幅值
    // 20261031 ZJH 由两向导数合成幅值
    for (Hlong i = 0; i < htSx.Length(); ++i) vecAmp.push_back(std::hypot(htSx[i].D(), htSy[i].D()));
    out.dWinNoise = quantile(vecAmp, 0.5, 0.0);                // 20261031 ZJH 窗口噪声取中位数
    // 20261012 ZJH ② 拾取圆里幅值最大的像素
    const double dCr = dRow - w.dRow0, dCc = dCol - w.dCol0;   // 20261012 ZJH 光标的窗口坐标
    HalconCpp::HTuple htPr, htPc;  // 20261031 ZJH 拾取圆内的像素坐标
    const int nRad = static_cast<int>(std::ceil(dPick));       // 20261031 ZJH 拾取圆外接方块的半边长
    for (int dr = -nRad; dr <= nRad; ++dr) {                   // 20261031 ZJH 逐行扫外接方块
        for (int dc = -nRad; dc <= nRad; ++dc) {               // 20261031 ZJH 逐列扫外接方块
            // 20261031 ZJH 这个像素的窗口坐标
            const Hlong r = static_cast<Hlong>(std::lround(dCr)) + dr, c = static_cast<Hlong>(std::lround(dCc)) + dc;
            if (r < 0 || c < 0 || r >= w.nH || c >= w.nW) continue;                                            // 20261012 ZJH 窗口外
            if (std::hypot(static_cast<double>(r) - dCr, static_cast<double>(c) - dCc) > dPick + 0.5) continue;   // 20261012 ZJH 圆外
            htPr.Append(r);  // 20261031 ZJH 收下行
            htPc.Append(c);  // 20261031 ZJH 收下列
        }
    }
    if (htPr.Length() == 0) {  // 20261031 ZJH 拾取圆里一个像素都没有
        out.strWhy = QCoreApplication::translate("TouchSample", "光标在图外");  // 20261031 ZJH 写原因
        return out;            // 20261031 ZJH 返回失败
    }
    // 20261031 ZJH 拾取圆内各像素的两向导数
    const HalconCpp::HTuple htPx = hoGx.GetGrayval(htPr, htPc), htPy = hoGy.GetGrayval(htPr, htPc);
    Hlong nBest = 0;           // 20261031 ZJH 最大幅值像素的下标
    double dBest = -1.0;       // 20261031 ZJH 最大幅值
    for (Hlong i = 0; i < htPx.Length(); ++i) {  // 20261031 ZJH 逐像素比
        const double dA = std::hypot(htPx[i].D(), htPy[i].D());  // 20261031 ZJH 这个像素的梯度幅值
        if (dA > dBest) { dBest = dA; nBest = i; }               // 20261031 ZJH 更大就换成它
    }
    // 20261012 ZJH 太弱：不到平坦处噪声的 3 倍、或绝对值不到 2（灰度 / 像素）——光标附近没有边
    if (!(dBest >= std::max(2.0, 3.0 * out.dWinNoise))) {
        // 20261031 ZJH 写原因
        out.strWhy = QCoreApplication::translate("TouchSample", "光标附近没有边（把鼠标移到明暗交界上）");
        return out;  // 20261031 ZJH 返回失败
    }
    // 20261012 ZJH ③ 梯度方向 = 暗→亮。rect2 主轴 (−sinφ, cosφ) 要与 (gy, gx)（行、列）同向：φ = atan2(−gy, gx)
    const double dGx = htPx[nBest].D(), dGy = htPy[nBest].D();
    const double dPhi = std::atan2(-dGy, dGx);  // 20261031 ZJH 量测方向角
    const double dPr = static_cast<double>(htPr[nBest].L()) + w.dRow0;   // 20261012 ZJH 拾取像素（原图坐标）
    const double dPc = static_cast<double>(htPc[nBest].L()) + w.dCol0;   // 20261031 ZJH 拾取像素列（原图坐标）
    // 20261012 ZJH ④ 沿梯度方向过拾取像素量一次，取离它最近的正向边（量测方向就是暗→亮）
    const double dLen1 = std::max(4.0, dPick + 3.0 * dSigma + 2.0);
    const std::vector<EdgePt> vecE = measureAll(img, nImgW, nImgH, dPr, dPc, dPhi, dLen1, 2.0, dSigma);  // 20261031 ZJH 沿梯度方向过拾取像素量出全部候选边
    // 20261031 ZJH 离拾取像素最近的暗到亮边的下标，−1 表示还没找到
    int nPick = -1;
    for (int i = 0; i < static_cast<int>(vecE.size()); ++i) {          // 20261031 ZJH 逐条候选看
        if (vecE[static_cast<std::size_t>(i)].dAmp <= 0.0) continue;   // 20261012 ZJH 只要暗→亮
        // 20261031 ZJH 离拾取像素更近就换成它
        if (nPick < 0 || std::fabs(vecE[static_cast<std::size_t>(i)].dPos) < std::fabs(vecE[static_cast<std::size_t>(nPick)].dPos)) nPick = i;
    }
    if (nPick < 0) {  // 20261031 ZJH 一条暗到亮的边都没有
        // 20261031 ZJH 写原因
        out.strWhy = QCoreApplication::translate("TouchSample", "光标附近的边量不出来（太模糊或太短）");
        return out;   // 20261031 ZJH 返回失败
    }
    out.e = vecE[static_cast<std::size_t>(nPick)];  // 20261031 ZJH 交出边点
    out.dPhi = dPhi;  // 20261031 ZJH 交出量测方向
    out.dGrad = dBest;  // 20261031 ZJH 交出拾取像素的梯度幅值
    // 20261012 ZJH ⑤ 沿边（切向）两侧各走到幅值掉到一半以下或方向偏出 25°，取两侧较短的那一半当量测框半宽
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);   // 20261012 ZJH 切向（行、列）
    const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);  // 20261012 ZJH 法向（暗→亮）
    int arrExt[2] = {0, 0};  // 20261031 ZJH 两侧各能延伸多少步
    for (int s = 0; s < 2; ++s) {  // 20261031 ZJH 正、反两侧
        const double dSign = s == 0 ? 1.0 : -1.0;              // 20261031 ZJH 这一侧的方向号
        for (int k = 1; k <= 20; ++k) {                        // 20261031 ZJH 每侧最多走 20 步
            const double dR = out.e.dRow + dSign * k * dVr - w.dRow0, dC = out.e.dCol + dSign * k * dVc - w.dCol0;   // 20261012 ZJH 窗口坐标
            const Hlong r = static_cast<Hlong>(std::lround(dR)), c = static_cast<Hlong>(std::lround(dC));            // 20261031 ZJH 取整到像素
            if (r < 0 || c < 0 || r >= w.nH || c >= w.nW) break;   // 20261012 ZJH 出窗口
            const double dX = hoGx.GetGrayval(r, c)[0].D(), dY = hoGy.GetGrayval(r, c)[0].D();                       // 20261031 ZJH 这一点的两向导数
            const double dA = std::hypot(dX, dY);                  // 20261031 ZJH 这一点的梯度幅值
            const double dCos = dA > 0.0 ? (dY * dUr + dX * dUc) / dA : 0.0;   // 20261012 ZJH 与法向夹角的余弦
            if (dA < 0.5 * dBest || dCos < std::cos(25.0 * kPi / 180.0)) break;  // 20261031 ZJH 幅值掉一半或方向偏出 25° 就停
            arrExt[s] = k;  // 20261031 ZJH 记下走到的步数
        }
    }
    // 20261031 ZJH 沿边半长取两侧较短的一侧，夹到 2 到 20
    out.dLen2 = std::clamp(static_cast<double>(std::min(arrExt[0], arrExt[1])), 2.0, 20.0);
    out.bOk = true;  // 20261031 ZJH 找到了
    return out;      // 20261031 ZJH 返回结果
}

// 20261012 ZJH 卡尺取样（单边 / 边对）
TouchProposal proposeCaliper(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);  // 20261031 ZJH 光标处的边点
    if (!ce.bOk) return failed(TouchTool::Caliper, ce.strWhy);             // 20261031 ZJH 光标处没有边
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);   // 20261012 ZJH 量测平滑
    TouchProposal p;  // 20261031 ZJH 建议
    p.eTool = TouchTool::Caliper;  // 20261031 ZJH 是卡尺建议
    p.strRoiKey = kKeyMeasureRoi;  // 20261031 ZJH 卡尺的 ROI 键
    QString strWhy;   // 20261012 ZJH Q5 评审：阈值定不下来的原因
    const bool bPos = opt.strCaliperMode == QStringLiteral("pos");   // 20261012 ZJH 单边找位（缺省边对）
    if (bPos) {       // 20261031 ZJH 单边模式
        // 20261012 ZJH 单边：量测框中心放在边点、方向取暗→亮（transition = positive，裁定 Q5-R4）。
        // Q5 评审 A-2：框长与拾取半径脱钩（拾取半径只管找边）——罩住边与平滑核就够，长了会把别的同极性边罩进来
        double dLen1 = std::max(8.0, 4.0 * dSigma + 4.0);
        // 20261031 ZJH 在光标边点上量全部候选
        const std::vector<EdgePt> vecE = measureAll(img, nImgW, nImgH, ce.e.dRow, ce.e.dCol, ce.dPhi, dLen1, ce.dLen2, dSigma);
        int nT = -1;   // 20261012 ZJH 目标：框中心（光标那条边）上的暗→亮边
        for (int i = 0; i < static_cast<int>(vecE.size()); ++i) {  // 20261031 ZJH 逐条候选看
            const EdgePt& e = vecE[static_cast<std::size_t>(i)];   // 20261031 ZJH 这条候选
            // 20261031 ZJH 暗到亮且离框中心最近的就是目标
            if (e.dAmp > 0.0 && (nT < 0 || std::fabs(e.dPos) < std::fabs(vecE[static_cast<std::size_t>(nT)].dPos))) nT = i;
        }
        const double dT = nT >= 0 ? vecE[static_cast<std::size_t>(nT)].dAmp : std::fabs(ce.e.dAmp);   // 20261012 ZJH 目标幅值
        const double dPosT = nT >= 0 ? vecE[static_cast<std::size_t>(nT)].dPos : 0.0;                   // 20261012 ZJH 目标在框里的位置
        std::vector<double> vecNoise;   // 20261012 ZJH 框里除目标以外、低于它 25% 的候选幅值（另一条真边不算噪声）
        for (int i = 0; i < static_cast<int>(vecE.size()); ++i) {  // 20261031 ZJH 收集噪声候选
            // 20261031 ZJH 低于目标 25% 的才算噪声
            if (i != nT && std::fabs(vecE[static_cast<std::size_t>(i)].dAmp) < kNoiseFrac * dT) vecNoise.push_back(std::fabs(vecE[static_cast<std::size_t>(i)].dAmp));
        }
        // 20261031 ZJH 噪声取 90 分位，没有候选时用窗口噪声
        const double dNoise = quantile(vecNoise, 0.9, std::max(1.0, ce.dWinNoise));
        double dThr = 0.0;   // 20261012 ZJH 阈值
        // 20261031 ZJH 按目标与噪声定阈值，定不下来就失败
        if (!thresholdFor(dT, dNoise, &dThr, &strWhy)) return failed(TouchTool::Caliper, strWhy);
        // 20261012 ZJH Q5 评审 A-2 / A-6：按工具的选边口径看框里会不会先量到别的同极性边——首条看前面、末条看后面、最强看比它强的
        const QString strSel = opt.strEdgeSelect.isEmpty() ? QStringLiteral("first") : opt.strEdgeSelect;
        double dCompete = 0.0, dNearest = 1e30;   // 20261012 ZJH 过得了阈值的竞争边里最强的幅值、离目标最近的距离
        // 20261031 ZJH 逐条候选找竞争边
        for (int i = 0; i < static_cast<int>(vecE.size()); ++i) {
            const EdgePt& e = vecE[static_cast<std::size_t>(i)];       // 20261031 ZJH 这条候选
            if (i == nT || e.dAmp <= 0.0 || e.dAmp < dThr) continue;   // 20261012 ZJH 目标自己、反极性、压不过阈值的：工具不会选
            const double dRel = e.dPos - dPosT;                        // 20261031 ZJH 相对目标的位置
            // 20261031 ZJH 首条看前面、末条看后面、最强看不比它弱的
            const bool bRelevant = strSel == QStringLiteral("last") ? dRel > 0.0 : (strSel == QStringLiteral("strongest") ? e.dAmp >= dT : dRel < 0.0);
            if (!bRelevant) continue;  // 20261031 ZJH 不相关：跳过
            dCompete = std::max(dCompete, e.dAmp);                     // 20261031 ZJH 记下最强的竞争边
            dNearest = std::min(dNearest, std::fabs(dRel));            // 20261031 ZJH 记下离目标最近的距离
        }
        if (dCompete > 0.0) {  // 20261031 ZJH 有竞争边
            // 20261012 ZJH 先把框收短，让竞争边落到框外（框中心就在目标上）；收不短再抬阈值（最强档抬不过：那条不比目标弱）
            const double dShrink = dNearest - (2.0 * dSigma + 1.0);
            if (dShrink >= 2.0 * dSigma + 3.0) {  // 20261031 ZJH 收短后仍罩得住目标与平滑核
                dLen1 = dShrink;                  // 20261031 ZJH 改用收短后的半长
            } else if (strSel == QStringLiteral("strongest") || !raiseAbove(dCompete, dT, &dThr)) {  // 20261031 ZJH 收不短：最强档或抬阈值也压不过
                // 20261031 ZJH 返回失败，写明竞争边弱多少
                return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "光标那条边旁边紧挨着一条同极性的边（只比它弱 %1%），框收不短、阈值也分不开")
                                                      .arg(weakerPercent(dCompete, dT)));
            }
        }
        // 20261031 ZJH 光标边点、量测方向与半长半宽组成量测矩形
        p.roi = QVariantMap{{QStringLiteral("row"), ce.e.dRow}, {QStringLiteral("col"), ce.e.dCol}, {QStringLiteral("phi"), ce.dPhi},
                            {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), ce.dLen2}};
        p.params.insert(kKeyTransition, QStringLiteral("positive"));  // 20261031 ZJH 单边固定取暗到亮
        p.params.insert(kKeyThreshold, dThr);  // 20261031 ZJH 量测阈值
        p.nPolarity = 1;                       // 20261031 ZJH 暗到亮
        p.dContrast = dT;                      // 20261031 ZJH 记下对比度
        // 20261031 ZJH 预览：量测矩形
        p.vecPreview.push_back(polyline(rect2Corners(ce.e.dRow, ce.e.dCol, ce.dPhi, dLen1, ce.dLen2)));
        // 20261031 ZJH 预览：边的刻线
        p.vecPreview.push_back(edgeTick(ce.e, ce.dPhi, ce.dLen2 + 2.0));
        // 20261031 ZJH 摘要：单边、极性与对比度
        p.strSummary = QCoreApplication::translate("TouchSample", "单边 · 暗→亮 · 对比度 %1").arg(p.dContrast, 0, 'f', 0);
        p.bOk = true;  // 20261031 ZJH 建议有效
        return p;      // 20261031 ZJH 返回建议
    }
    // 20261012 ZJH 边对（MERLIC 对边口径）：光标在边的哪一侧，就往哪一侧找极性相反的下一条边
    const double dUr = -std::sin(ce.dPhi), dUc = std::cos(ce.dPhi);   // 20261012 ZJH 暗→亮方向（行、列）
    const double dSide = (dRow - ce.e.dRow) * dUr + (dCol - ce.e.dCol) * dUc;   // 20261012 ZJH 光标在亮侧为正
    const bool bAlong = dSide >= 0.0;                                     // 20261012 ZJH 往亮侧（沿 u）找；否则往暗侧（沿 −u）
    const double dPhiW = bAlong ? ce.dPhi : wrapPi(ce.dPhi + kPi);        // 20261012 ZJH 找对边的量测方向
    const double dWr = -std::sin(dPhiW), dWc = std::cos(dPhiW);           // 20261031 ZJH 找对边方向的行、列分量
    const double dSearch = std::clamp(opt.dSearchHalfPx, 10.0, 2000.0);   // 20261012 ZJH 找多远（一侧）
    const double dLenS = 0.5 * (dSearch + 2.0);                            // 20261012 ZJH 量测框半长：从边点前 2 px 到 dSearch
    // 20261031 ZJH 量测框中心：从边点往找的方向挪半个框长
    const double dCenR = ce.e.dRow + (dLenS - 2.0) * dWr, dCenC = ce.e.dCol + (dLenS - 2.0) * dWc;
    // 20261031 ZJH 沿找的方向量全部候选边
    const std::vector<EdgePt> vecS = measureAll(img, nImgW, nImgH, dCenR, dCenC, dPhiW, dLenS, ce.dLen2, dSigma);
    const double dAmp1W = bAlong ? ce.e.dAmp : -ce.e.dAmp;   // 20261012 ZJH 第一条边沿找的方向的幅值（沿 u 为正，沿 −u 为负）
    int nPair = -1;  // 20261031 ZJH 配上的对边下标
    std::vector<double> vecNoise;                   // 20261031 ZJH 噪声候选的幅值
    for (int i = 0; i < static_cast<int>(vecS.size()); ++i) {  // 20261031 ZJH 沿找的方向逐条候选看
        const EdgePt& e = vecS[static_cast<std::size_t>(i)];   // 20261031 ZJH 这条候选
        const double dT = e.dPos + (dLenS - 2.0);   // 20261012 ZJH 离第一条边的距离（沿找的方向）
        if (dT <= 1.5) continue;                     // 20261012 ZJH 第一条边自己（或它前面）
        const bool bOpposite = (e.dAmp > 0.0) != (dAmp1W > 0.0);  // 20261031 ZJH 与第一条边异号
        // 20261031 ZJH 第一条够强的反号边就是对边
        if (nPair < 0 && bOpposite && std::fabs(e.dAmp) >= 0.4 * std::fabs(ce.e.dAmp)) {
            nPair = i;   // 20261012 ZJH 第一条够强的反号边
            continue;
        }
        if (std::fabs(e.dAmp) < kNoiseFrac * std::fabs(ce.e.dAmp)) vecNoise.push_back(std::fabs(e.dAmp));   // 20261012 ZJH 低于第一条 25% 的才算噪声
    }
    if (nPair < 0) {  // 20261031 ZJH 没找到对边
        // 20261031 ZJH 返回失败，提示挪光标或改单边
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "光标那一侧没有成对的边（要量另一侧，把光标挪到边的另一侧；只量一条边请把卡尺切成单边找位）"));
    }
    const EdgePt& e2 = vecS[static_cast<std::size_t>(nPair)];                     // 20261031 ZJH 对边
    const double dWidth = std::hypot(e2.dRow - ce.e.dRow, e2.dCol - ce.e.dCol);   // 20261012 ZJH 两边间距
    const double dMidR = 0.5 * (ce.e.dRow + e2.dRow), dMidC = 0.5 * (ce.e.dCol + e2.dCol);  // 20261031 ZJH 两边中点
    const double dLen1 = 0.5 * dWidth + std::max(3.0 * dSigma, 3.0) + 2.0;   // 20261012 ZJH 两边各留余量
    const double dNoise = quantile(vecNoise, 0.9, std::max(1.0, ce.dWinNoise));    // 20261031 ZJH 噪声取 90 分位，没有候选时用窗口噪声
    const bool bLightBetween = dAmp1W > 0.0;   // 20261012 ZJH 第一条边沿找的方向是暗→亮 = 两边之间亮
    const double dContrast = std::min(std::fabs(ce.e.dAmp), std::fabs(e2.dAmp));   // 20261012 ZJH 对比度：两条里弱的那条
    double dThr = 0.0;   // 20261012 ZJH 阈值
    if (!thresholdFor(dContrast, dNoise, &dThr, &strWhy)) return failed(TouchTool::Caliper, strWhy);  // 20261031 ZJH 按对比度与噪声定阈值，定不下来就失败
    // 20261012 ZJH Q5 评审 A-2：两边之间夹着的、与对边同号的候选（配对时跳过的弱边）——measure_pairs 拿第一条过阈值的去配，阈值要压过它们
    double dBetween = 0.0;
    for (int i = 0; i < nPair; ++i) {  // 20261031 ZJH 只看第一条与对边之间的候选
        const EdgePt& e = vecS[static_cast<std::size_t>(i)];  // 20261031 ZJH 这条候选
        if (e.dPos + (dLenS - 2.0) <= 1.5) continue;          // 20261012 ZJH 第一条边自己（或它前面）
        if ((e.dAmp > 0.0) == (dAmp1W > 0.0)) continue;        // 20261012 ZJH 与第一条同号：连续同号取第一条，不碍事
        dBetween = std::max(dBetween, std::fabs(e.dAmp));      // 20261031 ZJH 记下最强的一条
    }
    if (!raiseAbove(dBetween, dContrast, &dThr)) {             // 20261031 ZJH 阈值压不过夹在中间的弱边
        // 20261031 ZJH 返回失败，提示挪光标或改用最强边对
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "两条边之间夹着一条反号的弱边（对比度 %1），阈值分不开（把光标挪到另一侧，或改用「最强」边对）")
                                              .arg(dBetween, 0, 'f', 0));
    }
    // 20261031 ZJH 中点、找对边的方向与半长半宽组成量测矩形
    p.roi = QVariantMap{{QStringLiteral("row"), dMidR}, {QStringLiteral("col"), dMidC}, {QStringLiteral("phi"), dPhiW},
                        {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), ce.dLen2}};
    p.params.insert(kKeyTransition, bLightBetween ? QStringLiteral("positive") : QStringLiteral("negative"));   // 20261012 ZJH 第一条边的极性
    p.params.insert(kKeyThreshold, dThr);  // 20261031 ZJH 量测阈值
    p.nPolarity = bLightBetween ? 1 : -1;  // 20261031 ZJH 两边之间亮为正
    p.dContrast = dContrast;               // 20261031 ZJH 记下对比度
    // 20261031 ZJH 预览：量测矩形
    p.vecPreview.push_back(polyline(rect2Corners(dMidR, dMidC, dPhiW, dLen1, ce.dLen2)));
    // 20261031 ZJH 预览：第一条边的刻线
    p.vecPreview.push_back(edgeTick(ce.e, dPhiW, ce.dLen2 + 2.0));
    // 20261031 ZJH 预览：对边的刻线
    p.vecPreview.push_back(edgeTick(e2, dPhiW, ce.dLen2 + 2.0));
    // 20261031 ZJH 摘要：宽度、中间明暗与对比度
    p.strSummary = (bLightBetween ? QCoreApplication::translate("TouchSample", "边对 · 宽 %1 px · 中间亮 · 对比度 %2")
                                  : QCoreApplication::translate("TouchSample", "边对 · 宽 %1 px · 中间暗 · 对比度 %2"))
                       .arg(dWidth, 0, 'f', 2)
                       .arg(p.dContrast, 0, 'f', 0);
    p.bOk = true;  // 20261031 ZJH 建议有效
    return p;      // 20261031 ZJH 返回建议
}

// 20261012 ZJH metrology 量测方向的口径（Q5-T2 合同用例实测定号，见 TestTouchContract：建议的极性找得到、反过来的找不到）：
// 圆的量测框由圆心指向外；直线的量测方向 = 起点→终点方向的**右侧**（图像坐标行向下：(cosφ, sinφ)，即 rect2 的 φ − π/2）。
// 注意 FitLineTool 的幅值曲线按 φ + π/2（左侧）重建量测框——曲线上边的幅值符号与工具的 transition 口径相反（插件既有行为，Q5 不动，记裁定）
constexpr bool kCircleMeasureOutward = true;   // 20261012 ZJH 真 = 由内向外（实测）
constexpr bool kLineMeasureLeft = false;       // 20261012 ZJH 假 = 起点→终点的右侧（实测：左侧口径下建议的 positive 拟合不出线、negative 拟合得出）

// 20261012 ZJH 一组量测框的取样：每个框里最强的那条边（带符号幅值，框里没有边记 0）与其余候选的 |幅值|（噪声）
struct Samples {
    std::vector<double> vecStrong;   // 每个框最强那条边的带符号幅值
    std::vector<double> vecOthers;   // 其余候选的 |幅值|
};
struct Box {             // 20261031 ZJH 一个量测框的中心与方向
    double dRow = 0.0;   // 量测框中心行
    double dCol = 0.0;   // 列
    double dPhi = 0.0;   // rect2 φ（主轴 = 量测方向）
};
// 20261012 ZJH Q5 评审 A-3：nForceSign ≠ 0（工具指定了极性）时每个框只看那个号的边
Samples sampleBoxes(const HalconCpp::HImage& img, Hlong nW, Hlong nH, const std::vector<Box>& vecBoxes, double dLen1, double dLen2, double dSigma,
                    int nForceSign) {
    Samples s;  // 20261031 ZJH 取样结果
    for (const Box& b : vecBoxes) {       // 20261031 ZJH 逐个量测框
        // 20261031 ZJH 框中心在图外
        if (b.dRow < 0.0 || b.dCol < 0.0 || b.dRow > static_cast<double>(nH - 1) || b.dCol > static_cast<double>(nW - 1)) {
            s.vecStrong.push_back(0.0);   // 20261012 ZJH 中心在图外：这个框没有边
            continue;
        }
        // 20261031 ZJH 量这个框里的全部候选边
        const std::vector<EdgePt> vec = measureAll(img, nW, nH, b.dRow, b.dCol, b.dPhi, dLen1, dLen2, dSigma);
        int nBest = -1;  // 20261031 ZJH 本框最强那条的下标
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {                  // 20261031 ZJH 逐条候选看
            const double dA = vec[static_cast<std::size_t>(i)].dAmp;              // 20261031 ZJH 这条的幅值
            if (nForceSign != 0 && (dA > 0.0 ? 1 : -1) != nForceSign) continue;   // 20261012 ZJH 不是指定的号
            // 20261031 ZJH 更强就换成它
            if (nBest < 0 || std::fabs(dA) > std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) nBest = i;
        }
        // 20261031 ZJH 记下本框最强那条的带号幅值，没有记 0
        s.vecStrong.push_back(nBest >= 0 ? vec[static_cast<std::size_t>(nBest)].dAmp : 0.0);
        // 20261029 ZJH 全仓审核 A1-2：指定了极性而框里只有反号的边（nBest 停在 −1）——没有「本框最强」可比，跳过噪声统计
        //（修前照样进下面的循环读 vec[−1]：Debug 断言崩溃，Release 读越界内存、噪声分位随机偏）
        if (nBest < 0) {
            continue;   // 20261029 ZJH 下一个框
        }
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {   // 20261012 ZJH 低于本框最强 25% 的才算噪声
            // 20261031 ZJH 低于本框最强 25% 的候选算噪声
            if (i != nBest && std::fabs(vec[static_cast<std::size_t>(i)].dAmp) < kNoiseFrac * std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) {
                // 20261031 ZJH 收进噪声
                s.vecOthers.push_back(std::fabs(vec[static_cast<std::size_t>(i)].dAmp));
            }
        }
    }
    return s;  // 20261031 ZJH 返回取样结果
}

// 20261012 ZJH 取样的统计：极性（≥ 80% 同号取那个号，否则 0 = 不定）、对比度（同号最强幅值的中位数）、噪声（其余候选 90 分位）、
// 阈值、完整性（最强幅值 ≥ 阈值且极性对得上的框占比）、边太弱（对比度 < 2 × 噪声）
struct SampleStats {
    int nSign = 0;  // 20261031 ZJH 极性：正、负或 0 不定
    double dContrast = 0.0;  // 20261031 ZJH 对比度
    double dNoise = 0.0;     // 20261031 ZJH 噪声
    double dThreshold = 0.0;  // 20261031 ZJH 建议阈值
    double dCompleteness = 0.0;  // 20261031 ZJH 完整性（0 到 1）
    bool bWeak = true;     // 20261031 ZJH 边太弱，缺省为真
    bool bThrOk = false;   // 20261012 ZJH Q5 评审 A-1：阈值定得下来（压得住噪声、低于对比度）
    QString strWhy;        // 20261012 ZJH 定不下来的原因
};
// 20261012 ZJH Q5 评审 A-3：nForceSign ≠ 0 时极性就是它（只统计那个号）
SampleStats statsOf(const Samples& s, int nForceSign) {
    SampleStats st;           // 20261031 ZJH 统计结果
    int nPos = 0, nNeg = 0;   // 20261012 ZJH 有边的框里正 / 负的个数
    for (double d : s.vecStrong) {  // 20261031 ZJH 数各框最强边的正负
        if (d > 0.0) ++nPos;        // 20261031 ZJH 正号
        else if (d < 0.0) ++nNeg;   // 20261031 ZJH 负号
    }
    const int nHave = nPos + nNeg;  // 20261031 ZJH 有边的框数
    if (nHave == 0) return st;   // 20261012 ZJH 一条边都没有
    // 20261031 ZJH 极性：指定了照旧，否则同号占八成以上才定
    st.nSign = nForceSign != 0 ? nForceSign : (nPos >= 0.8 * nHave ? 1 : (nNeg >= 0.8 * nHave ? -1 : 0));
    std::vector<double> vecMag;   // 20261012 ZJH 参与对比度的幅值
    for (double d : s.vecStrong) {  // 20261031 ZJH 收集参与对比度的幅值
        if (d == 0.0) continue;     // 20261031 ZJH 没有边的框不算
        if (st.nSign != 0 && (d > 0.0) != (st.nSign > 0)) continue;  // 20261031 ZJH 号对不上的不算
        vecMag.push_back(std::fabs(d));  // 20261031 ZJH 收下幅值
    }
    st.dContrast = quantile(vecMag, 0.5, 0.0);                       // 20261031 ZJH 对比度取中位数
    st.dNoise = quantile(s.vecOthers, 0.9, 1.0);                     // 20261031 ZJH 噪声取其余候选的 90 分位
    st.bThrOk = st.dContrast > 0.0 && thresholdFor(st.dContrast, st.dNoise, &st.dThreshold, &st.strWhy);   // 20261012 ZJH Q5 评审 A-1：封顶在对比度以下
    int nGood = 0;  // 20261031 ZJH 过阈值且号对得上的框数
    for (double d : s.vecStrong) {  // 20261031 ZJH 逐个框看
        if (std::fabs(d) < st.dThreshold) continue;  // 20261031 ZJH 压不过阈值：不算
        if (st.nSign != 0 && (d > 0.0) != (st.nSign > 0)) continue;  // 20261031 ZJH 号对不上：不算
        ++nGood;                    // 20261031 ZJH 算一个
    }
    // 20261031 ZJH 完整性：合格框占全部框的比例
    st.dCompleteness = s.vecStrong.empty() ? 0.0 : static_cast<double>(nGood) / static_cast<double>(s.vecStrong.size());
    st.bWeak = st.dContrast < 2.0 * st.dNoise;  // 20261031 ZJH 对比度不到噪声两倍算边太弱
    return st;  // 20261031 ZJH 返回统计
}

// 20261012 ZJH 沿圆的 n 个径向量测框（由内向外：中心 = 圆周上的点，φ = 该点的方位角，主轴 (−sinφ, cosφ) 即外法向）
// 20261031 ZJH 沿圆摆 n 个径向量测框
std::vector<Box> circleBoxes(double dRow, double dCol, double dRadius, int nCount) {
    std::vector<Box> vec;  // 20261031 ZJH 量测框表
    for (int k = 0; k < nCount; ++k) {              // 20261031 ZJH 圆周上均匀取 n 个点
        const double dT = 2.0 * kPi * k / nCount;   // 20261012 ZJH 方位角（逆时针，行向下时看起来是逆时针）
        Box b;             // 20261031 ZJH 一个量测框
        b.dRow = dRow - dRadius * std::sin(dT);     // 20261031 ZJH 框中心行
        b.dCol = dCol + dRadius * std::cos(dT);     // 20261031 ZJH 框中心列
        b.dPhi = kCircleMeasureOutward ? dT : wrapPi(dT + kPi);  // 20261031 ZJH 方向：由内向外，或反过来
        vec.push_back(b);  // 20261031 ZJH 收下
    }
    return vec;            // 20261031 ZJH 返回量测框表
}

// 20261012 ZJH 沿线段的 n 个垂直量测框（中心均布、首末各内缩一个切向半宽，同 FitLineTool 幅值曲线的摆法；方向见 kLineMeasureLeft）
// 20261031 ZJH 沿线段摆 n 个垂直量测框
std::vector<Box> lineBoxes(double dRow, double dCol, double dPhi, double dLen1, double dHalfWidth, int nCount) {
    std::vector<Box> vec;  // 20261031 ZJH 量测框表
    const double dDr = -std::sin(dPhi), dDc = std::cos(dPhi);   // 20261012 ZJH 沿线方向（起点→终点）
    const double dInset = std::min(dHalfWidth, 0.45 * dLen1);   // 20261012 ZJH 段太短时少缩，别让首末中心越过彼此
    const double dSpan = 2.0 * (dLen1 - dInset);                // 20261031 ZJH 首末中心之间的跨度
    for (int k = 0; k < nCount; ++k) {  // 20261031 ZJH 沿线均布 n 个
        // 20261031 ZJH 第 k 个框沿线到中点的偏移
        const double dT = -(dLen1 - dInset) + (nCount > 1 ? dSpan * k / (nCount - 1) : 0.0);
        Box b;  // 20261031 ZJH 一个量测框
        b.dRow = dRow + dT * dDr;       // 20261031 ZJH 框中心行
        b.dCol = dCol + dT * dDc;       // 20261031 ZJH 框中心列
        // 20261031 ZJH 方向：垂直于线，取右侧或左侧
        b.dPhi = wrapPi(dPhi + (kLineMeasureLeft ? 0.5 * kPi : -0.5 * kPi));
        vec.push_back(b);               // 20261031 ZJH 收下
    }
    return vec;  // 20261031 ZJH 返回量测框表
}

// 20261012 ZJH 光标附近的亚像素边（窗口坐标；canny，阈值按光标处的梯度定）→ 分段（lines_circles），取离光标边点最近的一段
struct NearSeg {
    bool bOk = false;             // 20261031 ZJH 找到了
    HalconCpp::HXLDCont hoAll;    // 20261012 ZJH 全部分段
    HalconCpp::HXLDCont hoSeg;    // 20261012 ZJH 最近的那一段
    int nApprox = -1;             // 20261012 ZJH cont_approx：−1 直线、0 椭圆弧、1 圆弧
    Window w;                     // 20261012 ZJH 窗口
    QString strWhy;               // 20261031 ZJH 失败原因
};
// 20261031 ZJH 光标附近开窗提亚像素边并分段，取离光标边点最近的一段
NearSeg nearSegment(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, const CursorEdge& ce, double dHalf, double dSigma, double dPick,
                    const char* szMode) {
    NearSeg ns;  // 20261031 ZJH 结果
    // 20261031 ZJH 窗口建不起来：光标贴着图边
    if (!cropWindow(img, nImgW, nImgH, ce.e.dRow, ce.e.dCol, dHalf, &ns.w)) {
        // 20261031 ZJH 写原因
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标贴着图边，取不出一块局部窗口");
        return ns;  // 20261031 ZJH 返回失败
    }
    const double dHigh = std::max({0.5 * ce.dGrad, 3.0 * ce.dWinNoise, 2.0});   // 20261012 ZJH 滞后高阈：光标处梯度的一半
    const double dLow = 0.5 * dHigh;                                           // 20261012 ZJH 低阈
    HalconCpp::HXLDCont hoEdges;    // 20261031 ZJH 亚像素边
    {
        const EdgesTimeout guard;   // 20261012 ZJH Q5 评审 A-10：单次上限（纹理图上 canny 可能很慢；超时抛 #9400，取样说「太乱」）
        hoEdges = ns.w.img.EdgesSubPix(HalconCpp::HString("canny"), dSigma, HalconCpp::HTuple(dLow), HalconCpp::HTuple(dHigh));   // 20261012 ZJH 阈值包 HTuple（Hlong 重载会截断小数）
    }
    if (hoEdges.CountObj() == 0) {  // 20261031 ZJH 窗里一条边都没有
        // 20261031 ZJH 写原因
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标附近没有边（把鼠标移到明暗交界上）");
        return ns;                  // 20261031 ZJH 返回失败
    }
    // 20261031 ZJH 边分成直线段与圆弧段
    ns.hoAll = hoEdges.SegmentContoursXld(szMode, 5, 4.0, 2.0);
    const double dEr = ce.e.dRow - ns.w.dRow0, dEc = ce.e.dCol - ns.w.dCol0;   // 20261012 ZJH 光标边点（窗口坐标）
    double dBest = 1e30;  // 20261031 ZJH 最近距离
    Hlong nBest = 0;      // 20261031 ZJH 最近那段的下标
    const Hlong nCount = ns.hoAll.CountObj();  // 20261031 ZJH 分段条数
    for (Hlong i = 1; i <= nCount; ++i) {      // 20261031 ZJH 逐段比到光标的距离
        double dMin = 0.0, dMax = 0.0;         // 20261031 ZJH 到光标的最小、最大距离
        ns.hoAll.SelectObj(i).DistancePc(dEr, dEc, &dMin, &dMax);  // 20261031 ZJH 量这一段到光标的距离
        if (dMin < dBest) { dBest = dMin; nBest = i; }             // 20261031 ZJH 更近就换成它
    }
    if (nBest == 0 || dBest > dPick + 2.0) {                       // 20261031 ZJH 最近的也离光标太远
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标处没有连成线的边");  // 20261031 ZJH 写原因
        return ns;  // 20261031 ZJH 返回失败
    }
    ns.hoSeg = ns.hoAll.SelectObj(nBest);  // 20261031 ZJH 取出最近的那段
    // 20261031 ZJH 读它被近似成直线还是圆弧
    ns.nApprox = static_cast<int>(ns.hoSeg.GetContourGlobalAttribXld("cont_approx")[0].D());
    ns.bOk = true;  // 20261031 ZJH 找到了
    return ns;      // 20261031 ZJH 返回结果
}

// 20261012 ZJH 找圆取样
TouchProposal proposeCircle(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    // 20261031 ZJH 光标处的边点
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);
    if (!ce.bOk) return failed(TouchTool::Circle, ce.strWhy);  // 20261031 ZJH 光标处没有边
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);   // 20261031 ZJH 平滑 σ 夹到合理范围
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);  // 20261031 ZJH 拾取半径夹到合理范围
    // 20261012 ZJH ① 第一遍：光标附近一块窗口，最近的那段要是圆弧
    const NearSeg ns = nearSegment(img, nImgW, nImgH, ce, std::clamp(0.5 * opt.dSearchHalfPx, 40.0, 200.0), dSigma, dPick, "lines_circles");
    if (!ns.bOk) return failed(TouchTool::Circle, ns.strWhy);       // 20261031 ZJH 找不到边段
    // 20261031 ZJH 最近的段是直线：不像圆
    if (ns.nApprox == -1) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的边不像圆弧（直线边请用拟合直线）"));
    HalconCpp::HTuple htR, htC;  // 20261031 ZJH 这段的点
    ns.hoSeg.GetContourXld(&htR, &htC);  // 20261031 ZJH 取出这段的点
    // 20261031 ZJH 点太少：定不出圆
    if (htR.Length() < 12) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的圆弧太短，定不出圆"));
    double dCr = 0.0, dCc = 0.0, dRad = 0.0, dSp = 0.0, dEp = 0.0;  // 20261031 ZJH 拟合出的圆心、半径与起止角
    HalconCpp::HString hsOrder;          // 20261031 ZJH 点序（不用）
    // 20261031 ZJH 代数法初估圆
    ns.hoSeg.FitCircleContourXld("algebraic", -1, 0.0, 0, 3, 2.0, &dCr, &dCc, &dRad, &dSp, &dEp, &hsOrder);
    dCr += ns.w.dRow0;                   // 20261031 ZJH 圆心行换回原图
    dCc += ns.w.dCol0;                   // 20261031 ZJH 圆心列换回原图
    // 20261031 ZJH 半径不合理或圆心非有限
    if (!(dRad > 3.0 && dRad < 20000.0) || !std::isfinite(dCr) || !std::isfinite(dCc)) {
        // 20261031 ZJH 返回失败
        return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的圆弧拟合不出合理的圆"));
    }
    // 20261012 ZJH ② 第二遍：整个圆的外接框（外扩 15%）里提边，收半径容差内的弧段，合起来精估（大圆缩到 1024 见方再找）
    const double dMargin = std::max(10.0, 0.15 * dRad);  // 20261031 ZJH 外扩余量
    Window w2;  // 20261031 ZJH 整圆窗口
    // 20261031 ZJH 圆不在图里
    if (!cropWindow(img, nImgW, nImgH, dCr, dCc, dRad + dMargin, &w2)) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "圆不在图里"));
    const double dScale = std::min(1.0, 1024.0 / static_cast<double>(std::max(w2.nW, w2.nH)));   // 20261012 ZJH 缩放比例
    // 20261031 ZJH 窗口大时缩小再提边
    const HalconCpp::HImage hoW2 = dScale < 1.0 ? w2.img.ZoomImageFactor(dScale, dScale, "constant") : w2.img;
    // 20261012 ZJH Q5 评审 A-8：按缩后的实际尺寸分行、列两个方向回算（窗口被图边截短时宽高不等，输出尺寸取整让两向倍率略有不同）
    Hlong nZW = w2.nW, nZH = w2.nH;  // 20261031 ZJH 缩后宽高
    hoW2.GetImageSize(&nZW, &nZH);   // 20261031 ZJH 取缩后的实际宽高
    const double dSc = static_cast<double>(nZW) / static_cast<double>(w2.nW);   // 20261012 ZJH 列向实际倍率
    const double dSr = static_cast<double>(nZH) / static_cast<double>(w2.nH);   // 20261012 ZJH 行向实际倍率
    // 20261031 ZJH 滞后高阈：光标处梯度的一半，不低于窗口噪声三倍
    const double dHigh = std::max({0.5 * ce.dGrad, 3.0 * ce.dWinNoise, 2.0});
    HalconCpp::HXLDCont hoEdges2;   // 20261031 ZJH 整圆窗口里的亚像素边
    {
        const EdgesTimeout guard;   // 20261012 ZJH Q5 评审 A-10
        // 20261031 ZJH 滞后阈值提边，低阈取高阈一半
        hoEdges2 = hoW2.EdgesSubPix(HalconCpp::HString("canny"), dSigma, HalconCpp::HTuple(0.5 * dHigh), HalconCpp::HTuple(dHigh));
    }
    // 20261031 ZJH 有边才分段
    const HalconCpp::HXLDCont hoSegs2 = hoEdges2.CountObj() > 0 ? hoEdges2.SegmentContoursXld("lines_circles", 5, 4.0, 2.0) : hoEdges2;
    const double dTol = std::max(3.0, 0.05 * dRad);   // 20261012 ZJH 半径容差（同 MERLIC「半径容差」的意思）
    HalconCpp::HTuple htAllR, htAllC;                 // 20261012 ZJH 收下的点（原图坐标）
    QVector<abi::OverlayItem> vecArcs;                // 20261012 ZJH 收下的弧段（预览）
    // 20261031 ZJH 分段条数，没有边记 0
    const Hlong nSegs = hoEdges2.CountObj() > 0 ? hoSegs2.CountObj() : 0;
    for (Hlong i = 1; i <= nSegs; ++i) {              // 20261031 ZJH 逐段看是不是这个圆上的弧
        HalconCpp::HTuple htSr, htSc;                 // 20261031 ZJH 这一段的点（缩后坐标）
        hoSegs2.SelectObj(i).GetContourXld(&htSr, &htSc);  // 20261031 ZJH 取出这一段的点
        if (htSr.Length() < 5) continue;   // 20261012 ZJH 碎点不收
        std::vector<double> vecRes;        // 20261031 ZJH 各点到圆周的距离
        QVector<QPointF> vecPts;           // 20261031 ZJH 预览用的点
        for (Hlong k = 0; k < htSr.Length(); ++k) {  // 20261031 ZJH 逐点换回原图坐标
            const double dR = (htSr[k].D() + 0.5) / dSr - 0.5 + w2.dRow0;   // 20261012 ZJH 缩放前的像素中心口径（行向倍率）
            const double dC = (htSc[k].D() + 0.5) / dSc - 0.5 + w2.dCol0;   // 20261012 ZJH 列向倍率
            // 20261031 ZJH 点到初估圆周的距离
            vecRes.push_back(std::fabs(std::hypot(dR - dCr, dC - dCc) - dRad));
            if (k % 3 == 0) vecPts.push_back(QPointF(dC, dR));              // 20261031 ZJH 每三个点取一个做预览
        }
        if (quantile(vecRes, 0.5, 1e30) > dTol) continue;   // 20261012 ZJH 不在这个圆上
        for (Hlong k = 0; k < htSr.Length(); ++k) {         // 20261031 ZJH 收下这段全部点（换回原图坐标）
            // 20261031 ZJH 行坐标
            htAllR.Append((htSr[k].D() + 0.5) / dSr - 0.5 + w2.dRow0);
            // 20261031 ZJH 列坐标
            htAllC.Append((htSc[k].D() + 0.5) / dSc - 0.5 + w2.dCol0);
        }
        vecArcs.push_back(polyline(vecPts));  // 20261031 ZJH 预览：这一段弧
    }
    if (htAllR.Length() >= 12) {   // 20261012 ZJH 收到的点够：全部一起精估（geotukey 抗离群）
        double dR2 = 0.0, dC2 = 0.0, dRad2 = 0.0;  // 20261031 ZJH 精估的圆心与半径
        // 20261031 ZJH 收下的点一起用 geotukey 精估
        HalconCpp::HXLDCont(htAllR, htAllC).FitCircleContourXld("geotukey", -1, 0.0, 0, 3, 2.0, &dR2, &dC2, &dRad2, &dSp, &dEp, &hsOrder);
        if (dRad2 > 3.0 && std::isfinite(dR2) && std::isfinite(dC2)) {  // 20261031 ZJH 精估结果合理才用
            dCr = dR2;  // 20261031 ZJH 换成精估的圆心行
            dCc = dC2;  // 20261031 ZJH 换成精估的圆心列
            dRad = dRad2;  // 20261031 ZJH 换成精估的半径
        }
    }
    // 20261012 ZJH ③ 沿圆 36 个径向量测框取样：极性、对比度、阈值、完整性（有边的框占比，与工具 min_score 同口径）
    const double dMl1 = std::clamp(std::round(std::max(8.0, 0.1 * dRad)), 5.0, 60.0);   // 20261012 ZJH 径向搜索半长
    // 20261031 ZJH 沿圆摆 36 个径向量测框取样
    const SampleStats st = statsOf(sampleBoxes(img, nImgW, nImgH, circleBoxes(dCr, dCc, dRad, 36), dMl1, 2.0, std::min(dSigma, 0.5 * dMl1), 0), 0);
    // 20261031 ZJH 沿圆量不到边
    if (st.dContrast <= 0.0) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "沿这个圆量不到边"));
    if (!st.bThrOk) return failed(TouchTool::Circle, st.strWhy);   // 20261012 ZJH Q5 评审 A-1
    TouchProposal p;  // 20261031 ZJH 建议
    p.eTool = TouchTool::Circle;  // 20261031 ZJH 是找圆建议
    p.strRoiKey = QStringLiteral("circleRoi");                     // 20261031 ZJH 找圆的 ROI 键
    // 20261031 ZJH 圆心与半径组成 circleRoi
    p.roi = QVariantMap{{QStringLiteral("row"), dCr}, {QStringLiteral("col"), dCc}, {QStringLiteral("radius"), dRad}};
    p.params.insert(QStringLiteral("measureLength1"), dMl1);       // 20261031 ZJH 径向搜索半长
    p.params.insert(kKeyThreshold, st.dThreshold);                 // 20261031 ZJH 量测阈值
    // 20261012 ZJH 沿外法向的极性：正 = 由内向外暗→亮（暗盘）
    const QString strTr = st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative"));
    p.params.insert(kKeyTransition, strTr);                        // 20261031 ZJH 写进边极性
    p.dCompleteness = st.dCompleteness;   // 20261012 ZJH 量测框口径
    // 20261031 ZJH 最小分数：0.7 倍完整性夹到 0.2 到 0.9，保留两位小数
    p.params.insert(QStringLiteral("minScore"), std::round(std::clamp(0.7 * p.dCompleteness, 0.2, 0.9) * 100.0) / 100.0);
    if (opt.dSigma > 0.5 * dMl1) p.params.insert(kKeySigma, 0.5 * dMl1);   // 20261012 ZJH 跨键约束：σ ≤ 0.5 × 径向半长
    p.nPolarity = st.nSign > 0 ? -1 : (st.nSign < 0 ? 1 : 0);   // 20261012 ZJH 圆里的明暗：由内向外变亮 = 暗盘（−1）
    p.dContrast = st.dContrast;  // 20261031 ZJH 记下对比度，供摘要与比对
    abi::OverlayItem circle;     // 20261031 ZJH 预览：拟合出的圆
    circle.kind = abi::OverlayKind::Circle;                     // 20261031 ZJH 图元种类：圆
    circle.dRow = dCr;           // 20261031 ZJH 圆心行
    circle.dCol = dCc;           // 20261031 ZJH 圆心列
    circle.dRadius = dRad;       // 20261031 ZJH 半径
    p.vecPreview.push_back(circle);  // 20261031 ZJH 加进预览
    for (const abi::OverlayItem& a : vecArcs) p.vecPreview.push_back(a);  // 20261031 ZJH 预览：量到的各段弧
    // 20261031 ZJH 摘要：半径、明暗盘、对比度与完整性
    p.strSummary = QCoreApplication::translate("TouchSample", "圆 R = %1 px · %2 · 对比度 %3 · 完整性 %4%")
                       .arg(dRad, 0, 'f', 2)
                       .arg(p.nPolarity < 0 ? QCoreApplication::translate("TouchSample", "暗盘") : QCoreApplication::translate("TouchSample", "亮盘"))
                       .arg(st.dContrast, 0, 'f', 0)
                       .arg(static_cast<int>(std::round(p.dCompleteness * 100.0)));
    p.bOk = true;  // 20261031 ZJH 建议有效
    return p;      // 20261031 ZJH 返回建议
}

// 20261012 ZJH 拟合直线取样
// 20261031 ZJH 拟合直线取样：从光标处的边出发找共线的段，拟合成线并写 lineRoi
TouchProposal proposeLine(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);  // 20261031 ZJH 光标处的边点
    if (!ce.bOk) return failed(TouchTool::Line, ce.strWhy);                // 20261031 ZJH 光标处没有边
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);               // 20261031 ZJH 平滑 σ 夹到合理范围
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);     // 20261031 ZJH 拾取半径夹到合理范围
    const double dHalf = std::clamp(opt.dSearchHalfPx, 40.0, 400.0);   // 20261012 ZJH 找线的窗口半宽
    // 20261031 ZJH 光标附近找边段，按直线与圆弧近似
    const NearSeg ns = nearSegment(img, nImgW, nImgH, ce, dHalf, dSigma, dPick, "lines_circles");
    if (!ns.bOk) return failed(TouchTool::Line, ns.strWhy);            // 20261031 ZJH 找不到边段
    // 20261012 ZJH Q5 评审 A-11：两端带圆角的直边会被 lines_circles 近似成大半径圆弧——不只看 cont_approx，再核直不直
    if (ns.nApprox != -1 && !straightEnough(ns.hoSeg)) {
        // 20261031 ZJH 返回失败：是弧不是线
        return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处的边是弧，不像直线（圆请用找圆）"));
    }
    // 20261012 ZJH 只留够直的段，共线的接起来（间隙 ≤ 半个窗口、角度差 ≤ 3°），取含光标那一段的那一条。
    // Q5 评审 A-10：接之前按到光标的距离只留最近的 60 段（纹理图上段数成千，union 两两配对会很慢）
    const double dEr0 = ce.e.dRow - ns.w.dRow0, dEc0 = ce.e.dCol - ns.w.dCol0;   // 20261012 ZJH 光标边点（窗口坐标）
    std::vector<std::pair<double, Hlong>> vecNear;   // 20261012 ZJH (到光标的距离, 第几段)
    const Hlong nCount = ns.hoAll.CountObj();        // 20261031 ZJH 窗内边段条数
    for (Hlong i = 1; i <= nCount; ++i) {            // 20261031 ZJH 逐段筛（HALCON 下标 1 起）
        const HalconCpp::HXLDCont hoS = ns.hoAll.SelectObj(i);  // 20261031 ZJH 第 i 段
        // 20261031 ZJH 近似成直线，或虽被近似成弧但够直
        const bool bLine = static_cast<int>(hoS.GetContourGlobalAttribXld("cont_approx")[0].D()) == -1 || straightEnough(hoS);
        if (!bLine) continue;                        // 20261031 ZJH 不够直：跳过
        double dMin = 0.0, dMax = 0.0;               // 20261031 ZJH 到光标的最小、最大距离
        hoS.DistancePc(dEr0, dEc0, &dMin, &dMax);    // 20261031 ZJH 量这一段到光标的距离
        vecNear.push_back({dMin, i});                // 20261031 ZJH 记下距离与段号
    }
    // 20261031 ZJH 没有够直的段
    if (vecNear.empty()) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处没有连成线的边"));
    std::sort(vecNear.begin(), vecNear.end());       // 20261031 ZJH 按到光标的距离从近到远排
    if (vecNear.size() > 60) vecNear.resize(60);     // 20261031 ZJH 只留最近的 60 段
    HalconCpp::HXLDCont hoLines;                     // 20261031 ZJH 要合并的段
    hoLines.GenEmptyObj();  // 20261031 ZJH 先置成空对象
    // 20261031 ZJH 把留下的段逐个并进来
    for (const auto& pr : vecNear) hoLines = hoLines.ConcatObj(ns.hoAll.SelectObj(pr.second));
    // 20261031 ZJH 共线的段接起来：间隙不超过半个窗口、角度差不超过 3°
    const HalconCpp::HXLDCont hoUnion = hoLines.UnionCollinearContoursXld(0.5 * dHalf, 1.0, 2.0, 3.0 * kPi / 180.0, "attr_keep");
    const double dEr = ce.e.dRow - ns.w.dRow0, dEc = ce.e.dCol - ns.w.dCol0;  // 20261031 ZJH 光标边点（窗口坐标）
    double dBest = 1e30;  // 20261031 ZJH 最近距离
    Hlong nBest = 0;      // 20261031 ZJH 最近那条的下标
    for (Hlong i = 1; i <= hoUnion.CountObj(); ++i) {  // 20261031 ZJH 逐条比到光标的距离
        double dMin = 0.0, dMax = 0.0;                 // 20261031 ZJH 到光标的最小、最大距离
        hoUnion.SelectObj(i).DistancePc(dEr, dEc, &dMin, &dMax);  // 20261031 ZJH 量这一条到光标的距离
        if (dMin < dBest) { dBest = dMin; nBest = i; }            // 20261031 ZJH 更近就换成它
    }
    // 20261031 ZJH 最近的也离光标太远：没有线
    if (nBest == 0 || dBest > dPick + 2.0) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处没有连成线的边"));
    // 20261031 ZJH 拟合结果：起点、终点、法向与距离
    double dRb = 0.0, dCb = 0.0, dRe = 0.0, dCe = 0.0, dNr = 0.0, dNc = 0.0, dDist = 0.0;
    // 20261031 ZJH 按 tukey 权重拟合直线
    hoUnion.SelectObj(nBest).FitLineContourXld("tukey", -1, 0, 5, 2.0, &dRb, &dCb, &dRe, &dCe, &dNr, &dNc, &dDist);
    dRb += ns.w.dRow0; dRe += ns.w.dRow0;  // 20261031 ZJH 起止点行坐标换回原图
    dCb += ns.w.dCol0; dCe += ns.w.dCol0;  // 20261031 ZJH 起止点列坐标换回原图
    const double dLen = std::hypot(dRe - dRb, dCe - dCb);  // 20261031 ZJH 线段长度
    // 20261031 ZJH 线段太短：拟合不可信
    if (!(dLen >= 10.0)) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处的线段太短（不到 10 px）"));
    double dPhi = std::atan2(-(dRe - dRb), dCe - dCb);   // 20261012 ZJH 同 FitLineTool：行向下为正，行差取负号
    if (dPhi > 0.5 * kPi) dPhi -= kPi;                   // 20261012 ZJH 归到 (−90°, 90°]（线不分正反）
    if (dPhi <= -0.5 * kPi) dPhi += kPi;                 // 20261031 ZJH 下界同理
    const double dMidR = 0.5 * (dRb + dRe), dMidC = 0.5 * (dCb + dCe);  // 20261031 ZJH 线段中点
    const double dLen1 = 0.95 * 0.5 * dLen;                       // 20261012 ZJH 沿线半长（两端各留 5%）
    const double dLen2 = std::max(8.0, 4.0 * dSigma);             // 20261012 ZJH 垂直搜索半宽
    // 20261012 ZJH 沿线 20 个垂直量测框取样：极性、对比度、阈值、完整性
    // 20261031 ZJH 沿线摆 20 个垂直量测框取样
    const SampleStats st = statsOf(sampleBoxes(img, nImgW, nImgH, lineBoxes(dMidR, dMidC, dPhi, dLen1, 2.0, 20), dLen2, 2.0, std::min(dSigma, 0.5 * dLen2), 0), 0);
    // 20261031 ZJH 沿线量不到边
    if (st.dContrast <= 0.0) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "沿这条线量不到边"));
    if (!st.bThrOk) return failed(TouchTool::Line, st.strWhy);   // 20261012 ZJH Q5 评审 A-1
    TouchProposal p;  // 20261031 ZJH 建议
    p.eTool = TouchTool::Line;  // 20261031 ZJH 是拟合直线建议
    p.strRoiKey = QStringLiteral("lineRoi");                     // 20261031 ZJH 拟合直线的 ROI 键
    // 20261031 ZJH 中点、方向与半长半宽组成 lineRoi
    p.roi = QVariantMap{{QStringLiteral("row"), dMidR}, {QStringLiteral("col"), dMidC}, {QStringLiteral("phi"), dPhi},
                        {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), dLen2}};
    p.params.insert(kKeyThreshold, st.dThreshold);               // 20261031 ZJH 量测阈值
    // 20261031 ZJH 边极性：按量到的号定
    p.params.insert(kKeyTransition, st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative")));
    p.dCompleteness = st.dCompleteness;  // 20261031 ZJH 记下完整性
    // 20261031 ZJH 最小分数：0.7 倍完整性夹到 0.2 到 0.9
    p.params.insert(QStringLiteral("minScore"), std::round(std::clamp(0.7 * st.dCompleteness, 0.2, 0.9) * 100.0) / 100.0);
    if (opt.dSigma > 0.5 * dLen2) p.params.insert(kKeySigma, 0.5 * dLen2);   // 20261012 ZJH 跨键约束：σ ≤ 0.5 × 搜索半宽
    // 20261012 ZJH 量测方向是起点→终点的右侧 (cos φ, sin φ)（行、列），st.nSign 是沿它变亮为正。Q5 评审 A-7：明暗口径要与 φ 的归一无关——
    // 把量测方向投到固定参考方向 (sin 22.5°, cos 22.5°) 上定号：近竖直的线 φ 在 ±90° 两头跳时量测方向与 nSign 一起反、乘起来不变；
    // 切点落在 22.5° 那条斜线上（水平、竖直、对角线都避开了）
    constexpr double kRef = 22.5 * kPi / 180.0;
    const double dProj = std::cos(dPhi) * std::sin(kRef) + std::sin(dPhi) * std::cos(kRef);  // 20261031 ZJH 量测方向投到参考方向上
    p.nPolarity = st.nSign * (dProj >= 0.0 ? 1 : -1);  // 20261031 ZJH 明暗口径与 φ 的正负无关
    p.dContrast = st.dContrast;                        // 20261031 ZJH 记下对比度
    // 20261031 ZJH 预览：拟合出的线段
    p.vecPreview.push_back(polyline({QPointF(dCb, dRb), QPointF(dCe, dRe)}));
    // 20261031 ZJH 预览：lineRoi 的四角框
    p.vecPreview.push_back(polyline(rect2Corners(dMidR, dMidC, dPhi, dLen1, dLen2)));
    // 20261031 ZJH 摘要：长度、角度与对比度
    p.strSummary = QCoreApplication::translate("TouchSample", "直线 长 %1 px · 角度 %2° · 对比度 %3")
                       .arg(dLen, 0, 'f', 1)
                       .arg(dPhi * 180.0 / kPi, 0, 'f', 2)
                       .arg(st.dContrast, 0, 'f', 0);
    p.bOk = true;  // 20261031 ZJH 建议有效
    return p;      // 20261031 ZJH 返回建议
}

// 20261012 ZJH 一个 rect2 ROI 的尺寸（len1 / len2）是否为正有限（前置声明：一键调优在它前面用）
bool rect2Valid(const QVariantMap& roi, double* pdLen1);
// 20261012 ZJH 边极性的中文（摘要用）
// 20261012 ZJH Q5 评审 A-3：认全六档（*_strongest 后面补「（最强）」）
QString transitionText(const QString& strTr) {
    QString str;   // 20261012 ZJH 极性部分
    // 20261031 ZJH 以 positive 开头：暗到亮
    if (strTr.startsWith(QStringLiteral("positive"))) str = QCoreApplication::translate("TouchSample", "暗→亮");
    // 20261031 ZJH 以 negative 开头：亮到暗
    else if (strTr.startsWith(QStringLiteral("negative"))) str = QCoreApplication::translate("TouchSample", "亮→暗");
    else str = QCoreApplication::translate("TouchSample", "全部");  // 20261031 ZJH 其余：全部
    // 20261031 ZJH 最强档补后缀说明
    if (strTr.endsWith(QStringLiteral("_strongest"))) str += QCoreApplication::translate("TouchSample", "（最强）");
    return str;  // 20261031 ZJH 返回极性文字
}

// 20261012 ZJH 一键调优的公共收尾：只交回真变了的键，摘要按「键 旧 → 新」写
TouchProposal tuneResult(TouchTool eTool, const QVariantMap& curParams, double dThreshold, const QString& strTr, double dMinScore, bool bHasMinScore,
                         double dContrast, double dCompleteness) {
    TouchProposal p;  // 20261031 ZJH 建议
    p.eTool = eTool;  // 20261031 ZJH 是哪类工具
    p.dContrast = dContrast;  // 20261031 ZJH 记下对比度
    p.dCompleteness = dCompleteness;                // 20261031 ZJH 记下完整性
    QStringList lstLines;   // 20261012 ZJH 摘要各段
    const double dThrOld = curParams.value(kKeyThreshold, 20.0).toDouble();  // 20261031 ZJH 当前阈值，缺省 20
    if (std::fabs(dThrOld - dThreshold) >= 0.5) {   // 20261012 ZJH 阈值变了（取整后的差）
        p.params.insert(kKeyThreshold, dThreshold);  // 20261031 ZJH 写新阈值
        // 20261031 ZJH 摘要记一段阈值变化
        lstLines << QCoreApplication::translate("TouchSample", "阈值 %1 → %2").arg(dThrOld).arg(dThreshold);
    }
    const QString strTrOld = curParams.value(kKeyTransition, QStringLiteral("all")).toString();  // 20261031 ZJH 当前极性
    if (strTrOld != strTr) {   // 20261012 ZJH 极性变了
        p.params.insert(kKeyTransition, strTr);  // 20261031 ZJH 写新极性
        // 20261031 ZJH 摘要记一段极性变化
        lstLines << QCoreApplication::translate("TouchSample", "极性 %1 → %2").arg(transitionText(strTrOld), transitionText(strTr));
    }
    if (bHasMinScore) {  // 20261031 ZJH 有最小分数的工具才比
        const double dOld = curParams.value(QStringLiteral("minScore"), 0.5).toDouble();  // 20261031 ZJH 当前最小分数，缺省 0.5
        if (std::fabs(dOld - dMinScore) >= 0.01) {   // 20261012 ZJH 最小分数变了
            p.params.insert(QStringLiteral("minScore"), dMinScore);                       // 20261031 ZJH 写新最小分数
            // 20261031 ZJH 摘要记一段最小分数变化
            lstLines << QCoreApplication::translate("TouchSample", "最小分数 %1 → %2").arg(dOld).arg(dMinScore);
        }
    }
    // 20261031 ZJH 摘要：没有变化时报当前对比度，否则把各段连起来
    p.strSummary = lstLines.isEmpty() ? QCoreApplication::translate("TouchSample", "已是合适的值（对比度 %1）").arg(dContrast, 0, 'f', 0)
                                      : lstLines.join(QStringLiteral(" · "));
    p.bOk = true;  // 20261031 ZJH 建议有效
    return p;      // 20261031 ZJH 返回建议
}

// 20261012 ZJH 卡尺的一键调优：沿 ROI 量全部候选。单边：最强的那条定极性，阈值按工具的选边口径压过竞争边；
// 边对：最强的一对反号相邻边定极性（第一条的号）与对比度。Q5 评审 A-3：工具指定了极性（positive / negative，含 _strongest）就只在
// 那个极性里挑、不翻号；全部才由调优定（_strongest 后缀保留）
TouchProposal tuneCaliper(const HalconCpp::HImage& img, Hlong nW, Hlong nH, const QVariantMap& roi, const QVariantMap& curParams) {
    double dLen1 = 0.0;  // 20261031 ZJH 量测矩形的半长
    // 20261031 ZJH 量测矩形尺寸不合法
    if (!rect2Valid(roi, &dLen1)) return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "量测矩形的半长 / 半宽要是正数"));
    // 20261031 ZJH 平滑 σ 夹到 0.4 与半长一半之间
    const double dSigma = std::clamp(curParams.value(kKeySigma, 1.0).toDouble(), 0.4, std::max(0.4, 0.5 * dLen1));
    // 20261031 ZJH 沿 ROI 量全部候选边
    const std::vector<EdgePt> vec = measureAll(img, nW, nH, roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(),
                                               roi.value(QStringLiteral("phi")).toDouble(), dLen1, roi.value(QStringLiteral("len2")).toDouble(), dSigma);
    // 20261031 ZJH 一条边都量不到
    if (vec.empty()) return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "框里量不到边"));
    // 20261031 ZJH 卡尺模式是不是单边
    const bool bPos = curParams.value(kKeyMode, QStringLiteral("pairs")).toString() == QStringLiteral("pos");
    const QString strTrCur = curParams.value(kKeyTransition, QStringLiteral("all")).toString();   // 20261012 ZJH 工具当前的极性
    // 20261031 ZJH 工具指定的极性号：正 1、负 −1、全部 0
    const int nForce = strTrCur.startsWith(QStringLiteral("positive")) ? 1 : (strTrCur.startsWith(QStringLiteral("negative")) ? -1 : 0);
    auto signOf = [](double d) { return d > 0.0 ? 1 : -1; };   // 20261012 ZJH 幅值的号
    QString strWhy;   // 20261012 ZJH 阈值定不下来的原因
    if (bPos) {           // 20261031 ZJH 单边模式
        int nBest = -1;   // 20261012 ZJH 目标：允许的极性里最强的那条
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {  // 20261031 ZJH 逐条候选看
            const double dA = vec[static_cast<std::size_t>(i)].dAmp;  // 20261031 ZJH 这条的幅值
            if (nForce != 0 && signOf(dA) != nForce) continue;        // 20261031 ZJH 不是指定极性：跳过
            // 20261031 ZJH 更强就换成它
            if (nBest < 0 || std::fabs(dA) > std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) nBest = i;
        }
        if (nBest < 0) {  // 20261031 ZJH 指定极性里没有边
            // 20261031 ZJH 返回失败，写明极性
            return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "框里没有「%1」的边（极性不改）").arg(transitionText(strTrCur)));
        }
        const EdgePt& eT = vec[static_cast<std::size_t>(nBest)];  // 20261031 ZJH 目标边
        const double dContrast = std::fabs(eT.dAmp);              // 20261031 ZJH 目标边的对比度
        std::vector<double> vecOthers;   // 20261012 ZJH 低于目标 25% 的候选（噪声）
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {  // 20261031 ZJH 收集明显弱于目标的候选
            // 20261031 ZJH 低于目标 25% 的算噪声
            if (i != nBest && std::fabs(vec[static_cast<std::size_t>(i)].dAmp) < kNoiseFrac * dContrast) vecOthers.push_back(std::fabs(vec[static_cast<std::size_t>(i)].dAmp));
        }
        const double dNoise = quantile(vecOthers, 0.9, 1.0);      // 20261031 ZJH 噪声取这些候选的 90 分位
        if (dContrast < 2.0 * dNoise) {  // 20261031 ZJH 对比度不到噪声的两倍：边太弱
            // 20261031 ZJH 返回失败，带上对比度与噪声
            return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(dContrast, 0, 'f', 1).arg(dNoise, 0, 'f', 1));
        }
        double dThr = 0.0;               // 20261031 ZJH 建议阈值
        // 20261031 ZJH 按对比度与噪声定阈值，定不下来就失败
        if (!thresholdFor(dContrast, dNoise, &dThr, &strWhy)) return failed(TouchTool::Caliper, strWhy);
        // 20261012 ZJH Q5 评审 A-6：按工具的选边口径压竞争边——首条压前面的、末条压后面的同极性边；最强不用压（目标就是那个极性里最强的）
        // 20261031 ZJH 卡尺选边口径，缺省首条
        const QString strSel = curParams.value(QStringLiteral("edgeSelect"), QStringLiteral("first")).toString();
        double dCompete = 0.0;  // 20261031 ZJH 竞争边的最大幅值
        if (strSel != QStringLiteral("strongest")) {  // 20261031 ZJH 选最强时不用压
            for (int i = 0; i < static_cast<int>(vec.size()); ++i) {  // 20261031 ZJH 逐条候选看
                const EdgePt& e = vec[static_cast<std::size_t>(i)];   // 20261031 ZJH 这条候选
                if (i == nBest || signOf(e.dAmp) != signOf(eT.dAmp)) continue;  // 20261031 ZJH 目标本身或异号：不竞争
                const bool bBefore = e.dPos < eT.dPos;   // 20261012 ZJH 沿量测方向在目标前面
                if (strSel == QStringLiteral("last") ? bBefore : !bBefore) continue;  // 20261031 ZJH 首条只看前面的、末条只看后面的
                dCompete = std::max(dCompete, std::fabs(e.dAmp));                     // 20261031 ZJH 记下最强的竞争边
            }
        }
        if (!raiseAbove(dCompete, dContrast, &dThr)) {  // 20261031 ZJH 阈值压不过竞争边
            // 20261031 ZJH 返回失败，提示收短框或改选最强
            return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "框里有一条同极性的边只比目标弱 %1%，阈值分不开（把框收短，或卡尺改选「最强」边）")
                                                  .arg(weakerPercent(dCompete, dContrast)));
        }
        // 20261031 ZJH 极性：指定了照旧，否则按目标边的号定
        const QString strTr = nForce != 0 ? strTrCur : (eT.dAmp > 0.0 ? QStringLiteral("positive") : QStringLiteral("negative"));
        // 20261031 ZJH 组装调优建议，卡尺没有最小分数
        return tuneResult(TouchTool::Caliper, curParams, dThr, strTr, 0.0, false, dContrast, 1.0);
    }
    // 20261012 ZJH 边对：先按最强幅值的 25% 分出显著边（阈值 1 量出来的候选里夹着大量噪声边，直接在相邻候选里配对会配到噪声上），
    // 在显著边里取相邻两条反号的、min(|两条|) 最大的那一对；噪声 = 其余不显著候选的 90 分位
    double dMaxAmp = 0.0;            // 20261031 ZJH 最强幅值
    for (const EdgePt& e : vec) dMaxAmp = std::max(dMaxAmp, std::fabs(e.dAmp));  // 20261031 ZJH 求全部候选的最强幅值
    std::vector<EdgePt> vecSig;      // 20261012 ZJH 显著边（保持沿量测方向的顺序）
    std::vector<double> vecOthers;   // 20261012 ZJH 不显著的候选
    for (const EdgePt& e : vec) {    // 20261031 ZJH 按最强幅值的 25% 分成显著与不显著
        if (std::fabs(e.dAmp) >= kNoiseFrac * dMaxAmp) vecSig.push_back(e);  // 20261031 ZJH 显著边
        else vecOthers.push_back(std::fabs(e.dAmp));  // 20261031 ZJH 不显著的候选
    }
    int nPair = -1;  // 20261031 ZJH 选中边对的起头下标
    double dPairC = 0.0;  // 20261031 ZJH 选中边对的对比度
    for (std::size_t i = 0; i + 1 < vecSig.size(); ++i) {                // 20261031 ZJH 逐对相邻显著边看
        if (signOf(vecSig[i].dAmp) == signOf(vecSig[i + 1].dAmp)) continue;  // 20261031 ZJH 同号：不成对
        if (nForce != 0 && signOf(vecSig[i].dAmp) != nForce) continue;   // 20261012 ZJH Q5 评审 A-3：起头那条要是指定的极性
        // 20261031 ZJH 边对的对比度取两条中较弱的
        const double dC = std::min(std::fabs(vecSig[i].dAmp), std::fabs(vecSig[i + 1].dAmp));
        if (dC > dPairC) { dPairC = dC; nPair = static_cast<int>(i); }   // 20261031 ZJH 更强就换成这一对
    }
    if (nPair < 0) {  // 20261031 ZJH 没有可用的边对
        // 20261031 ZJH 按是否指定极性给出不同提示
        return failed(TouchTool::Caliper, nForce != 0 ? QCoreApplication::translate("TouchSample", "框里量不到以「%1」起头的边对（极性不改）").arg(transitionText(strTrCur))
                                                      : QCoreApplication::translate("TouchSample", "框里量不到成对的边"));
    }
    const double dNoise = quantile(vecOthers, 0.9, 1.0);  // 20261031 ZJH 噪声取不显著候选的 90 分位
    if (dPairC < 2.0 * dNoise) {  // 20261031 ZJH 对比度不到噪声的两倍：边太弱
        // 20261031 ZJH 返回失败，带上对比度与噪声
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(dPairC, 0, 'f', 1).arg(dNoise, 0, 'f', 1));
    }
    double dThr = 0.0;            // 20261031 ZJH 建议阈值
    // 20261031 ZJH 按对比度与噪声定阈值，定不下来就失败
    if (!thresholdFor(dPairC, dNoise, &dThr, &strWhy)) return failed(TouchTool::Caliper, strWhy);
    // 20261012 ZJH Q5 评审 A-2：两边之间与第二条同号的候选（不显著的也算——阈值压不过就会被 measure_pairs 拿去配对）
    const EdgePt& eA = vecSig[static_cast<std::size_t>(nPair)];
    const EdgePt& eB = vecSig[static_cast<std::size_t>(nPair) + 1];          // 20261031 ZJH 边对的第二条
    double dBetween = 0.0;  // 20261031 ZJH 两边之间反号弱边的最大幅值
    for (const EdgePt& e : vec) {  // 20261031 ZJH 逐条候选看
        if (!(e.dPos > eA.dPos + 1.5 && e.dPos < eB.dPos - 1.5)) continue;   // 20261012 ZJH 不在两边之间
        if (signOf(e.dAmp) != signOf(eB.dAmp)) continue;                    // 20261012 ZJH 与第一条同号：不碍事
        dBetween = std::max(dBetween, std::fabs(e.dAmp));                   // 20261031 ZJH 记下最强的一条
    }
    if (!raiseAbove(dBetween, dPairC, &dThr)) {  // 20261031 ZJH 阈值压不过夹在中间的弱边
        // 20261031 ZJH 返回失败，提示挪框或改用最强边对
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "两条边之间夹着一条反号的弱边（对比度 %1），阈值分不开（把框挪开它，或改用「最强」边对）")
                                              .arg(dBetween, 0, 'f', 0));
    }
    // 20261012 ZJH 极性：指定了原样（含 _strongest）；全部由第一条定，_strongest 后缀保留
    QString strTr = strTrCur;
    if (nForce == 0) {  // 20261031 ZJH 全部档才由调优定
        strTr = signOf(eA.dAmp) > 0 ? QStringLiteral("positive") : QStringLiteral("negative");  // 20261031 ZJH 按第一条的号定
        // 20261031 ZJH 原来是最强档就保留后缀
        if (strTrCur.endsWith(QStringLiteral("_strongest"))) strTr += QStringLiteral("_strongest");
    }
    // 20261031 ZJH 组装调优建议，卡尺没有最小分数
    return tuneResult(TouchTool::Caliper, curParams, dThr, strTr, 0.0, false, dPairC, 1.0);
}

// 20261012 ZJH 找圆 / 拟合直线的一键调优：照工具的量测摆法取样（圆：沿圆 numMeasures 个径向框；线：沿线 numMeasures 个垂直框）
TouchProposal tuneMetrology(const HalconCpp::HImage& img, Hlong nW, Hlong nH, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams) {
    const int nMeasures = std::clamp(curParams.value(QStringLiteral("numMeasures"), 30).toInt(), 5, 360);   // 20261012 ZJH 量测框个数（同工具）
    // 20261031 ZJH 平滑 σ 夹到 0.4 到 20
    const double dSigma = std::clamp(curParams.value(kKeySigma, 1.0).toDouble(), 0.4, 20.0);
    std::vector<Box> vecBoxes;               // 20261031 ZJH 各量测框
    double dBoxLen1 = 0.0, dBoxLen2 = 0.0;   // 20261012 ZJH 量测框的半长（垂直于边）与半宽（沿边）
    if (eTool == TouchTool::Circle) {        // 20261031 ZJH 找圆
        bool bOk = false;                    // 20261031 ZJH 半径读不读得出数
        const double dRad = roi.value(QStringLiteral("radius")).toDouble(&bOk);  // 20261031 ZJH 半径
        // 20261031 ZJH 半径不是正数
        if (!bOk || !(dRad > 0.0)) return failed(eTool, QCoreApplication::translate("TouchSample", "圆的半径要是正数"));
        // 20261031 ZJH 径向半长，同工具的取值范围
        dBoxLen1 = std::clamp(curParams.value(QStringLiteral("measureLength1"), 20.0).toDouble(), 2.0, 500.0);
        // 20261031 ZJH 切向半宽，同工具的取值范围
        dBoxLen2 = std::clamp(curParams.value(QStringLiteral("measureLength2"), 5.0).toDouble(), 1.0, 100.0);
        // 20261031 ZJH 沿圆摆径向量测框
        vecBoxes = circleBoxes(roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(), dRad, nMeasures);
    } else {  // 20261031 ZJH 拟合直线
        double dLen1 = 0.0;  // 20261031 ZJH 直线框半长
        // 20261031 ZJH 直线框尺寸不合法
        if (!rect2Valid(roi, &dLen1)) return failed(eTool, QCoreApplication::translate("TouchSample", "直线框的半长 / 半宽要是正数"));
        dBoxLen1 = roi.value(QStringLiteral("len2")).toDouble();   // 20261012 ZJH 垂直搜索半宽 = lineRoi.len2（同 FitLineTool 的 MeasureLength1）
        // 20261031 ZJH 沿边半宽，同工具的取值范围
        dBoxLen2 = std::clamp(curParams.value(QStringLiteral("measureWidth"), 5.0).toDouble(), 1.0, 100.0);
        // 20261031 ZJH 沿线摆垂直量测框
        vecBoxes = lineBoxes(roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(), roi.value(QStringLiteral("phi")).toDouble(),
                             dLen1, dBoxLen2, nMeasures);
    }
    // 20261012 ZJH Q5 评审 A-3：工具指定了极性就只看那个号的边、不翻号
    // 20261031 ZJH 工具当前的极性
    const QString strTrCur = curParams.value(kKeyTransition, QStringLiteral("all")).toString();
    // 20261031 ZJH 指定极性的号：正 1、负 −1、全部 0
    const int nForce = strTrCur == QStringLiteral("positive") ? 1 : (strTrCur == QStringLiteral("negative") ? -1 : 0);
    // 20261031 ZJH 各框取样后统计极性、对比度、阈值与完整性
    const SampleStats st = statsOf(sampleBoxes(img, nW, nH, vecBoxes, dBoxLen1, dBoxLen2, std::min(dSigma, 0.5 * dBoxLen1), nForce), nForce);
    if (st.dContrast <= 0.0) {  // 20261031 ZJH 量不到边
        // 20261031 ZJH 按是否指定极性给出不同提示
        return failed(eTool, nForce != 0 ? QCoreApplication::translate("TouchSample", "框里没有「%1」的边（极性不改）").arg(transitionText(strTrCur))
                                         : QCoreApplication::translate("TouchSample", "框里量不到边"));
    }
    if (st.bWeak) {  // 20261031 ZJH 边太弱：对比度贴着噪声
        // 20261031 ZJH 返回失败，带上对比度与噪声
        return failed(eTool, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(st.dContrast, 0, 'f', 1).arg(st.dNoise, 0, 'f', 1));
    }
    if (!st.bThrOk) return failed(eTool, st.strWhy);   // 20261012 ZJH Q5 评审 A-1
    // 20261031 ZJH 极性：工具指定了就照旧，否则按量到的边号定
    const QString strTr = nForce != 0 ? strTrCur : (st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative")));
    // 20261031 ZJH 最小分数：0.7 倍完整度夹到 0.2 到 0.9，保留两位小数
    const double dMinScore = std::round(std::clamp(0.7 * st.dCompleteness, 0.2, 0.9) * 100.0) / 100.0;
    // 20261031 ZJH 组装调优建议
    return tuneResult(eTool, curParams, st.dThreshold, strTr, dMinScore, true, st.dContrast, st.dCompleteness);
}

// 20261012 ZJH 一个 rect2 ROI 的尺寸（len1 / len2）是否为正有限
bool rect2Valid(const QVariantMap& roi, double* pdLen1) {
    bool bOk1 = false, bOk2 = false;  // 20261031 ZJH 两个尺寸读不读得出数
    const double dLen1 = roi.value(QStringLiteral("len1")).toDouble(&bOk1);  // 20261031 ZJH 半长
    const double dLen2 = roi.value(QStringLiteral("len2")).toDouble(&bOk2);  // 20261031 ZJH 半宽
    if (pdLen1) *pdLen1 = dLen1;      // 20261031 ZJH 调用方要半长就交出去
    // 20261031 ZJH 两个都是正的有限数才合法
    return bOk1 && bOk2 && std::isfinite(dLen1) && std::isfinite(dLen2) && dLen1 > 0.0 && dLen2 > 0.0;
}

}   // namespace

// 20261031 ZJH 插件类型名换成取样工具类别，不支持的返回 None
TouchTool touchToolOf(const QString& strType) {
    if (strType == QStringLiteral("Caliper")) return TouchTool::Caliper;      // 20261012 ZJH 卡尺
    if (strType == QStringLiteral("FindCircle")) return TouchTool::Circle;    // 20261012 ZJH 找圆
    if (strType == QStringLiteral("FitLine")) return TouchTool::Line;         // 20261012 ZJH 拟合直线
    if (strType == QStringLiteral("Blob")) return TouchTool::Blob;            // 20261021 ZJH Q16b 斑点
    if (strType == QStringLiteral("ShapeMatch")) return TouchTool::ShapeMatch;          // 20261021 ZJH 形状匹配
    if (strType == QStringLiteral("NccMatch")) return TouchTool::NccMatch;              // 20261021 ZJH 灰度匹配
    if (strType == QStringLiteral("DeformableMatch")) return TouchTool::DeformMatch;    // 20261021 ZJH 形变匹配
    if (strType == QStringLiteral("BarCode")) return TouchTool::BarCode;      // 20261021 ZJH 一维码
    if (strType == QStringLiteral("DataCode")) return TouchTool::DataCode;    // 20261021 ZJH 二维码
    if (strType == QStringLiteral("Ocr")) return TouchTool::Ocr;              // 20261021 ZJH OCR
    if (strType == QStringLiteral("ColorRecognize")) return TouchTool::ColorClass;   // 20261021 ZJH Q16c 颜色识别（教颜色）
    return TouchTool::None;                                                   // 20261012 ZJH 别的工具不支持取样
}

// 20261031 ZJH 每类工具的取样特性：能不能调优、写不写 ROI、Ctrl 是追加还是放宽
TouchTraits touchTraits(TouchTool eTool) {
    TouchTraits t;   // 20261021 ZJH 缺省全假（None）
    switch (eTool) {  // 20261031 ZJH 按工具类别填特性
    case TouchTool::Caliper:   // 20261031 ZJH 卡尺
    case TouchTool::Circle:    // 20261031 ZJH 找圆
    case TouchTool::Line:      // 20261031 ZJH 拟合直线
        t.bTunable = true;     // 20261021 ZJH Q5 三类：有一键调优、建议含 ROI、Ctrl 追加
        t.bWritesRoi = true;   // 20261031 ZJH 建议里带 ROI
        break;
    case TouchTool::Blob:      // 20261031 ZJH 斑点
        t.bCtrlWidens = true;  // 20261021 ZJH 斑点：Ctrl 放宽本工具（Q16-R2）、不写区域（取舍 B-d）
        break;
    case TouchTool::ColorClass:  // 20261031 ZJH 教颜色
        t.bCtrlWidens = true;  // 20261021 ZJH Q16c 教颜色：Ctrl 并进同名类（放宽）、只写 classes
        break;
    case TouchTool::ShapeMatch:  // 20261031 ZJH 形状匹配
    case TouchTool::NccMatch:    // 20261031 ZJH 灰度匹配
    case TouchTool::DeformMatch:  // 20261031 ZJH 形变匹配
        t.bModelBox = true;    // 20261021 ZJH 三个匹配：模型框归模板制作页（取舍 B-b）
        t.bWritesRoi = true;   // 20261031 ZJH 建议里带模型框
        break;
    case TouchTool::BarCode:   // 20261031 ZJH 一维码
    case TouchTool::DataCode:  // 20261031 ZJH 二维码
    case TouchTool::Ocr:       // 20261031 ZJH OCR
        t.bWritesRoi = true;   // 20261021 ZJH 读码 / OCR：写框、Ctrl 追加（Q5-R2）
        break;
    case TouchTool::None: break;  // 20261031 ZJH 不支持取样：特性全假
    }
    return t;   // 20261021 ZJH 这一类的特性
}

// 20261031 ZJH 从工具当前参数补全取样选项
TouchOptions touchOptionsFrom(const QVariantMap& curParams, double dPickRadiusPx, double dSearchHalfPx) {
    TouchOptions opt;                                          // 20261012 ZJH 缺省：边对、σ 1
    opt.dPickRadiusPx = dPickRadiusPx;                         // 20261012 ZJH 宿主按缩放换算好的拾取半径
    opt.dSearchHalfPx = dSearchHalfPx;                         // 20261012 ZJH 宿主给的局部窗口半宽
    opt.strCaliperMode = curParams.value(kKeyMode).toString();  // 20261012 ZJH 卡尺模式（别的工具没有这个键：空串 = 缺省）
    bool bOk = false;                                          // 20261012 ZJH σ 读得出数
    const double dSigma = curParams.value(kKeySigma).toDouble(&bOk);         // 20261031 ZJH 读工具当前的 σ
    if (bOk && std::isfinite(dSigma) && dSigma > 0.0) opt.dSigma = dSigma;   // 20261012 ZJH 合法才用（量测时还会夹到工具的取值范围）
    opt.strEdgeSelect = curParams.value(QStringLiteral("edgeSelect")).toString();   // 20261012 ZJH Q5 评审 A-6：卡尺单边选哪条
    opt.mapCur = curParams;                                    // 20261021 ZJH Q16b：新几类按工具当前参数取样（分割方式、码制……）
    return opt;                                                // 20261012 ZJH 补全后的选项
}

// 20261031 ZJH 按画面缩放把屏幕上的拾取半径与窗口换成图像像素
TouchOptions touchOptionsAtZoom(const QVariantMap& curParams, double dLogicalZoom) {
    const double dZoom = std::max(1e-3, dLogicalZoom);   // 20261021 ZJH 逻辑像素 / 图像像素（防 0）
    // 20261021 ZJH 屏幕约 8 / 160 个逻辑像素换成图像像素，夹到合理范围（同 Q5 编辑器原来那份）
    return touchOptionsFrom(curParams, std::clamp(8.0 / dZoom, 2.0, 40.0), std::clamp(160.0 / dZoom, 80.0, 400.0));
}

// 20261031 ZJH Ctrl 追加新工具时，要从当前工具照抄过去的参数
QVariantMap touchCarryParams(TouchTool eTool, const QVariantMap& curParams) {
    QVariantMap map;                            // 20261012 ZJH 要照抄的键 → 值
    if (eTool == TouchTool::None) return map;   // 20261012 ZJH 不支持取样的工具：无可照抄
    // 20261021 ZJH Q16b 设计 §1.7：读码 / OCR 照抄建议是按它算的那几个键（码制、模块宽、档位、分割方式、字体）；斑点不追加、匹配在模板页，都不照抄
    auto fnCarry = [&map, &curParams](std::initializer_list<const char*> lstKeys) {
        for (const char* sz : lstKeys) {        // 20261031 ZJH 逐个键看
            const QString strKey = QString::fromLatin1(sz);  // 20261031 ZJH 键名转成字符串
            if (curParams.contains(strKey)) map.insert(strKey, curParams.value(strKey));  // 20261031 ZJH 当前工具有这个键才抄
        }
    };
    switch (eTool) {  // 20261031 ZJH 按工具类别决定抄哪些键
    // 20261031 ZJH 一维码抄码制与模块宽
    case TouchTool::BarCode: fnCarry({"codeType", "codeTypes", "elementSizeMin", "elementSizeMax"}); return map;
    case TouchTool::DataCode: fnCarry({"codeType", "codeTypes", "preset"}); return map;   // 20261021 ZJH Q16b 评审 A-2 / B-1：取样按清单逐个试，清单也要抄
    case TouchTool::Ocr: fnCarry({"segMode", "font", "closeWidth", "closeHeight", "charWidthMin", "charHeightMin"}); return map;   // 20261021 ZJH Q16b 评审 A-3 / B-2：按闭运算核切字、下限只降不升以当前值为准
    case TouchTool::ColorClass:   // 20261021 ZJH Q16c：教颜色不追加工具（Ctrl 是并进同名类）
    case TouchTool::Blob:         // 20261031 ZJH 斑点不照抄
    case TouchTool::ShapeMatch:   // 20261031 ZJH 形状匹配不照抄
    case TouchTool::NccMatch:     // 20261031 ZJH 灰度匹配不照抄
    case TouchTool::DeformMatch: return map;  // 20261031 ZJH 形变匹配不照抄，直接返回空表
    case TouchTool::Caliper:                  // 20261031 ZJH 卡尺
    case TouchTool::Circle:                   // 20261031 ZJH 找圆
    case TouchTool::Line:          // 20261031 ZJH 拟合直线
    case TouchTool::None: break;   // 20261021 ZJH Q5 三类走下面
    }
    if (curParams.contains(kKeySigma)) map.insert(kKeySigma, curParams.value(kKeySigma));   // 20261012 ZJH 三类都按 σ 量
    // 20261012 ZJH 卡尺另抄模式：单边 / 边对的建议长得不一样，模式不抄过去新卡尺会按缺省（边对）去量单边的框
    if (eTool == TouchTool::Caliper && curParams.contains(kKeyMode)) map.insert(kKeyMode, curParams.value(kKeyMode));
    // 20261012 ZJH Q5 评审 A-6：卡尺另抄选边口径（单边的建议按它压竞争边）
    // 20261103 ZJH 「指定位置」锁的是当前卡尺那一条边的点，抄过去不对（新卡尺量的是单击处）——换成离框中心最近
    if (eTool == TouchTool::Caliper && curParams.contains(QStringLiteral("edgeSelect"))) {
        const QString strSel = curParams.value(QStringLiteral("edgeSelect")).toString();   // 20261103 ZJH 当前卡尺的取边
        map.insert(QStringLiteral("edgeSelect"), strSel == QStringLiteral("position") ? QStringLiteral("center") : strSel);
    }
    // 20261103 ZJH 卡尺另抄找边方法与自动档两项：新建卡尺缺省是自动档，不抄的话从阈值档卡尺 Ctrl 追加出来的会变成自动档、写进去的阈值白写
    if (eTool == TouchTool::Caliper) fnCarry({"method", "minSnr", "channel"});
    return map;                                 // 20261012 ZJH 照抄清单
}

// 20261031 ZJH 取样用的图：按图像源参数从这一帧挑出那一帧并按需转灰度
HalconCpp::HImage touchSourceImage(const HalconCpp::HImage& hoFrame, int nGroupFrames, const QVariantMap& sourceParams, QString* pWhy) {
    auto bad = [pWhy](const QString& s) {   // 20261012 ZJH 写原因、交回空图
        if (pWhy) *pWhy = s;                // 20261031 ZJH 调用方要原因才写
        return HalconCpp::HImage();         // 20261031 ZJH 返回空图
    };
    // 20261031 ZJH 空帧：取不了样
    if (!hoFrame.IsInitialized()) return bad(QCoreApplication::translate("TouchSample", "没有图"));
    // 20261012 ZJH 文件 / 文件夹来源：像素从盘上来，这一帧只是节拍
    // 20261031 ZJH 图像源的来源，缺省相机
    const QString strSource = sourceParams.value(QStringLiteral("source"), QStringLiteral("camera")).toString();
    if (!strSource.isEmpty() && strSource != QStringLiteral("camera")) {              // 20261031 ZJH 来源不是相机：像素不在这一帧里
        // 20261031 ZJH 返回失败，提示先试跑
        return bad(QCoreApplication::translate("TouchSample", "图像源从文件 / 文件夹读图，像素不在这一帧里：先试跑一次再取样"));
    }
    const int nIndex = sourceParams.value(QStringLiteral("frameIndex"), 0).toInt();   // 20261012 ZJH 帧序号（0 起，−1 = 整组）
    const bool bToGray = sourceParams.value(QStringLiteral("toGray"), true).toBool();   // 20261012 ZJH 转灰度（插件缺省开）
    try {                      // 20261031 ZJH HALCON 取通道出错统一在下面接住
        HalconCpp::HImage img;  // 20261031 ZJH 挑出来的图
        bool bWhole = false;   // 20261012 ZJH 整组交下去（多通道不是 RGB，不转灰度）
        if (nGroupFrames > 1) {  // 20261031 ZJH 多帧采集工位：这一帧是一组
            // 20261031 ZJH 帧序号超出组内帧数
            if (nIndex >= nGroupFrames) return bad(QCoreApplication::translate("TouchSample", "帧序号 %1 超出这一组的 %2 帧（0 起）").arg(nIndex).arg(nGroupFrames));
            bWhole = nIndex < 0;  // 20261031 ZJH 帧序号为负表示整组
            img = bWhole ? hoFrame : hoFrame.AccessChannel(nIndex + 1);   // 20261012 ZJH HALCON 通道 1 起
        } else {                  // 20261031 ZJH 单帧工位
            // 20261031 ZJH 单帧时只认帧序号 0
            if (nIndex > 0) return bad(QCoreApplication::translate("TouchSample", "帧序号 %1 只对多帧采集工位有意义：这一帧是单帧").arg(nIndex));
            img = hoFrame;  // 20261031 ZJH 单帧就用这一帧
        }
        if (bToGray && !bWhole && img.CountChannels().L() > 1) img = img.Rgb1ToGray();   // 20261012 ZJH 同插件：三通道转灰度
        return img;         // 20261031 ZJH 返回挑好的图
    } catch (const HalconCpp::HException& ex) {  // 20261031 ZJH HALCON 报错：转成原因文字
        // 20261031 ZJH 返回失败，带上 HALCON 的出错信息
        return bad(QCoreApplication::translate("TouchSample", "取不出图像源的图：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
    }
}

// 20261031 ZJH 取样用的图：多相机工位先按图像源读的相机挑帧，再交给上面那个函数
HalconCpp::HImage touchSourceImageOf(const abi::Frame* pFrame, const HalconCpp::HImage& hoBase, const QVariantMap& sourceParams, QString* pWhy) {
    if (!pFrame) return touchSourceImage(hoBase, 1, sourceParams, pWhy);   // 20261026 ZJH 静态图：没有帧可挑
    const QString strCam = sourceParams.value(QStringLiteral("camera")).toString().trimmed();   // 20261026 ZJH 图像源读哪台（空 = 主帧）
    const abi::Frame* pPick = abi::frameOfCamera(pFrame, strCam);   // 20261026 ZJH 同图像源算子的挑法
    if (!pPick) {   // 20261026 ZJH 这一帧里没有那台的
        // 20261031 ZJH 写明是哪台相机
        if (pWhy) *pWhy = QCoreApplication::translate("TouchSample", "图像源读相机 %1 的图，画面上这一帧里没有它：先试跑一次再取样").arg(strCam);
        return HalconCpp::HImage();   // 20261026 ZJH 空图
    }
    // 20261026 ZJH 主帧就是它：用画面底图（与原来一致）；同组的另一台：用它自己的像素与帧组
    if (pPick == pFrame) return touchSourceImage(hoBase, pFrame->nGroupFrames, sourceParams, pWhy);
    return touchSourceImage(pPick->hoImage, pPick->nGroupFrames, sourceParams, pWhy);  // 20261031 ZJH 同组另一台：用它自己的像素与帧组
}

// 20261031 ZJH 参考系里的 ROI 换到这一帧，按工具类别选换算方式
QVariantMap touchRoiFromBase(TouchTool eTool, const QVariantMap& roiRef, const HalconCpp::HHomMat2D& hoBase) {
    // 20261021 ZJH Q16b：读码 / OCR 是 rect1（取舍 B-g）；斑点不写区域、匹配的模型框在参考图坐标里——原样
    if (eTool == TouchTool::BarCode || eTool == TouchTool::DataCode || eTool == TouchTool::Ocr) return detail::rect1FromBase(roiRef, hoBase);
    if (!touchTraits(eTool).bTunable) return roiRef;  // 20261031 ZJH 斑点与匹配：原样
    // 20261026 ZJH P2-d1：圆 / 转框的换算收进 roiFromBase（编辑器画框与这里同一套几何）
    return roiFromBase(eTool == TouchTool::Circle ? QStringLiteral("circle") : QStringLiteral("rect2"), roiRef, hoBase).roi;
}

// 20261031 ZJH 这一帧的 ROI 换回参考系，按工具类别选换算方式
QVariantMap touchRoiToBase(TouchTool eTool, const QVariantMap& roiImg, const HalconCpp::HHomMat2D& hoBase) {
    // 20261021 ZJH Q16b：读码 / OCR 的 rect1 取旋转系外接（取舍 B-g）；斑点 / 匹配原样（同 FromBase）
    if (eTool == TouchTool::BarCode || eTool == TouchTool::DataCode || eTool == TouchTool::Ocr) return detail::rect1ToBase(roiImg, hoBase);
    if (!touchTraits(eTool).bTunable) return roiImg;  // 20261031 ZJH 斑点与匹配：原样
    // 20261026 ZJH P2-d1：圆 / 转框的逆换算收进 roiToBase（像素口径的逆、按参考系方向算缩放：与原来逐位一致）
    const QString strShape = eTool == TouchTool::Circle ? QStringLiteral("circle") : QStringLiteral("rect2");   // 20261026 ZJH 这把工具的形状
    return roiToBase(strShape, RoiShown{strShape, roiImg}, hoBase, nullptr);  // 20261031 ZJH 按图上形状逆换算，不需要外接框标志
}

// 20261031 ZJH 工具写 ROI 的参数键名，不写 ROI 的返回空串
QString touchRoiKey(TouchTool eTool) {
    switch (eTool) {  // 20261031 ZJH 按工具类别给键名
    case TouchTool::Caliper: return kKeyMeasureRoi;                 // 20261012 ZJH 卡尺的量测矩形
    case TouchTool::Circle: return QStringLiteral("circleRoi");      // 20261012 ZJH 找圆
    case TouchTool::Line: return QStringLiteral("lineRoi");          // 20261012 ZJH 拟合直线
    case TouchTool::ShapeMatch:  // 20261031 ZJH 形状匹配
    case TouchTool::NccMatch:    // 20261031 ZJH 灰度匹配
    case TouchTool::DeformMatch: return QStringLiteral("modelRoi");  // 20261021 ZJH 三个匹配的模型框（rect1）
    case TouchTool::BarCode:     // 20261031 ZJH 一维码
    case TouchTool::DataCode:    // 20261031 ZJH 二维码
    case TouchTool::Ocr: return QStringLiteral("roi");               // 20261021 ZJH 读码 / 识别框（rect1）
    case TouchTool::Blob:                                            // 20261021 ZJH 斑点不写区域（取舍 B-d）
    case TouchTool::ColorClass:                                      // 20261021 ZJH Q16c 教颜色只写 classes
    case TouchTool::None: break;  // 20261031 ZJH 不支持取样：没有 ROI 键
    }
    return QString();   // 20261012 ZJH 不支持 / 不写 ROI
}

// 20261031 ZJH 取样工具类别换回插件类型名
QString touchToolType(TouchTool eTool) {
    switch (eTool) {  // 20261031 ZJH 按工具类别给类型名
    case TouchTool::Caliper: return QStringLiteral("Caliper");                 // 20261031 ZJH 卡尺
    case TouchTool::Circle: return QStringLiteral("FindCircle");               // 20261031 ZJH 找圆
    case TouchTool::Line: return QStringLiteral("FitLine");                    // 20261031 ZJH 拟合直线
    case TouchTool::Blob: return QStringLiteral("Blob");                       // 20261021 ZJH Q16b
    case TouchTool::ShapeMatch: return QStringLiteral("ShapeMatch");           // 20261031 ZJH 形状匹配
    case TouchTool::NccMatch: return QStringLiteral("NccMatch");               // 20261031 ZJH 灰度匹配
    case TouchTool::DeformMatch: return QStringLiteral("DeformableMatch");     // 20261031 ZJH 形变匹配
    case TouchTool::BarCode: return QStringLiteral("BarCode");                 // 20261031 ZJH 一维码
    case TouchTool::DataCode: return QStringLiteral("DataCode");               // 20261031 ZJH 二维码
    case TouchTool::Ocr: return QStringLiteral("Ocr");                     // 20261031 ZJH OCR
    case TouchTool::ColorClass: return QStringLiteral("ColorRecognize");   // 20261021 ZJH Q16c
    case TouchTool::None: break;  // 20261031 ZJH 不支持取样
    }
    return QString();   // 20261012 ZJH 不支持
}

// 20261031 ZJH 单击取样的入口：核光标与图，按工具类别分派到各类的取样
TouchProposal touchPropose(const HalconCpp::HImage& hoImage, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt) {
    // 20261031 ZJH 不支持取样的工具
    if (eTool == TouchTool::None) return failed(eTool, QCoreApplication::translate("TouchSample", "这个工具不支持取样"));
    if (!hoImage.IsInitialized()) return failed(eTool, QCoreApplication::translate("TouchSample", "没有图"));  // 20261031 ZJH 没有图
    // 20261031 ZJH 光标坐标不是有限数
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) return failed(eTool, QCoreApplication::translate("TouchSample", "光标在图外"));
    try {  // 20261031 ZJH HALCON 出错统一在下面接住
        const HalconCpp::HImage img = workImage(hoImage);   // 20261012 ZJH 第一通道
        Hlong nW = 0, nH = 0;  // 20261031 ZJH 图宽、图高
        img.GetImageSize(&nW, &nH);  // 20261031 ZJH 取图宽高，判光标在不在图内
        // 20261031 ZJH 光标超出图像半个像素以外
        if (dRow < -0.5 || dCol < -0.5 || dRow > static_cast<double>(nH) - 0.5 || dCol > static_cast<double>(nW) - 0.5) {
            // 20261031 ZJH 返回失败：光标在图外
            return failed(eTool, QCoreApplication::translate("TouchSample", "光标在图外"));
        }
        // 20261021 ZJH Q16c：教颜色要整张彩图（不取第一通道）
        if (eTool == TouchTool::ColorClass) return detail::proposeColor(hoImage, dRow, dCol, opt);
        switch (eTool) {  // 20261031 ZJH 其余类别按第一通道分派
        case TouchTool::Caliper: return proposeCaliper(img, nW, nH, dRow, dCol, opt);  // 20261031 ZJH 卡尺
        case TouchTool::Circle: return proposeCircle(img, nW, nH, dRow, dCol, opt);   // 20261012 ZJH Q5-T2
        case TouchTool::Line: return proposeLine(img, nW, nH, dRow, dCol, opt);       // 20261012 ZJH Q5-T2
        case TouchTool::Blob: return detail::proposeBlob(img, dRow, dCol, opt);       // 20261021 ZJH Q16b 斑点
        case TouchTool::ShapeMatch:  // 20261031 ZJH 形状匹配
        case TouchTool::NccMatch:    // 20261031 ZJH 灰度匹配
        case TouchTool::DeformMatch: return detail::proposeMatch(img, eTool, dRow, dCol, opt);   // 20261021 ZJH 三个匹配
        case TouchTool::BarCode: return detail::proposeBarCode(img, dRow, dCol, opt);  // 20261021 ZJH 一维码
        case TouchTool::DataCode: return detail::proposeDataCode(img, dRow, dCol, opt);   // 20261021 ZJH 二维码
        case TouchTool::Ocr: return detail::proposeOcr(img, dRow, dCol, opt);         // 20261021 ZJH OCR
        case TouchTool::ColorClass:                                                   // 20261021 ZJH Q16c 上面已按整张彩图分派
        case TouchTool::None: break;  // 20261031 ZJH 不支持取样
        }
    } catch (const HalconCpp::HException& ex) {  // 20261031 ZJH HALCON 报错
        // 20261012 ZJH Q5 评审 A-10：提边超时（纹理太密）——说人话
        if (ex.ErrorCode() == kErrTimeout) return failed(eTool, QCoreApplication::translate("TouchSample", "这里的边太多太乱，放大一点再取"));
        // 20261031 ZJH 其它错误：带上 HALCON 的出错信息
        return failed(eTool, QCoreApplication::translate("TouchSample", "取样算不成：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
    }
    return failed(eTool, QString());   // 20261012 ZJH 不该到这里
}

// 20261031 ZJH 一键调优的入口：只给卡尺、找圆、拟合直线
TouchProposal touchTune(const HalconCpp::HImage& hoImage, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams) {
    // 20261021 ZJH Q16b 取舍 B-c：一键调优只给卡尺 / 找圆 / 拟合直线；新几类取样本身就是定参
    if (!touchTraits(eTool).bTunable) return failed(eTool, QCoreApplication::translate("TouchSample", "这个工具没有一键调优（只给卡尺、找圆、拟合直线）：用「取样」单击定参"));
    if (!hoImage.IsInitialized()) return failed(eTool, QCoreApplication::translate("TouchSample", "没有图"));  // 20261031 ZJH 没有图
    // 20261012 ZJH 没给 ROI 就用工具当前的
    // 20261031 ZJH 按工具类别取 ROI 的键名
    const QString strRoiKey = eTool == TouchTool::Caliper ? kKeyMeasureRoi : (eTool == TouchTool::Circle ? QStringLiteral("circleRoi") : QStringLiteral("lineRoi"));
    const QVariantMap r = roi.isEmpty() ? curParams.value(strRoiKey).toMap() : roi;  // 20261031 ZJH 没给 ROI 就用当前参数里的
    try {  // 20261031 ZJH HALCON 出错统一在下面接住
        const HalconCpp::HImage img = workImage(hoImage);  // 20261031 ZJH 第一通道
        Hlong nW = 0, nH = 0;  // 20261031 ZJH 图宽、图高
        img.GetImageSize(&nW, &nH);                        // 20261031 ZJH 取图宽高
        switch (eTool) {       // 20261031 ZJH 按工具类别分派
        case TouchTool::Caliper: return tuneCaliper(img, nW, nH, r, curParams);  // 20261031 ZJH 卡尺调优
        case TouchTool::Circle:  // 20261031 ZJH 找圆
        case TouchTool::Line: return tuneMetrology(img, nW, nH, eTool, r, curParams);  // 20261031 ZJH 找圆与拟合直线共用量测调优
        default: break;   // 20261021 ZJH 新几类上面已挡掉
        }
    } catch (const HalconCpp::HException& ex) {  // 20261031 ZJH HALCON 报错
        // 20261031 ZJH 返回失败，带上 HALCON 的出错信息
        return failed(eTool, QCoreApplication::translate("TouchSample", "一键调优算不成：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
    }
    return failed(eTool, QString());   // 20261012 ZJH 不该到这里
}

// 20261031 ZJH 预检：建议叠到当前参数上核一遍，不过时写原因
bool touchValidate(TouchTool eTool, const QVariantMap& roi, const QVariantMap& params, const QVariantMap& curParams, QString* pWhy) {
    auto bad = [pWhy](const QString& s) {  // 20261031 ZJH 写原因、返回假
        if (pWhy) *pWhy = s;               // 20261031 ZJH 调用方要原因才写
        return false;                      // 20261031 ZJH 返回假
    };
    QVariantMap merged = curParams;   // 20261012 ZJH 建议叠在当前参数上
    for (auto it = params.cbegin(); it != params.cend(); ++it) merged.insert(it.key(), it.value());  // 20261031 ZJH 建议里的键逐个盖上去
    // 20261021 ZJH Q16b：新几类各有各的约束（OCR 的分割阈值可以是 0，不走下面卡尺那条 [1, 255]）
    switch (eTool) {                  // 20261031 ZJH 按工具类别分派
    case TouchTool::Blob:             // 20261031 ZJH 斑点
    case TouchTool::ShapeMatch:       // 20261031 ZJH 形状匹配
    case TouchTool::NccMatch:         // 20261031 ZJH 灰度匹配
    case TouchTool::DeformMatch: return detail::validateObjects(eTool, roi, merged, pWhy);  // 20261031 ZJH 形变匹配：都走对象类预检
    case TouchTool::BarCode:          // 20261031 ZJH 一维码
    case TouchTool::DataCode:         // 20261031 ZJH 二维码
    case TouchTool::Ocr: return detail::validateReaders(eTool, roi, merged, pWhy);          // 20261031 ZJH OCR：都走读码类预检
    case TouchTool::ColorClass: return detail::validateColor(merged, pWhy);   // 20261021 ZJH Q16c
    default: break;   // 20261021 ZJH Q5 三类与 None 走下面
    }
    // 20261012 ZJH 阈值 [1, 255]（三类工具同）
    if (merged.contains(kKeyThreshold)) {  // 20261031 ZJH 有阈值才核
        bool bOk = false;                  // 20261031 ZJH 读不读得出数
        const double d = merged.value(kKeyThreshold).toDouble(&bOk);  // 20261031 ZJH 阈值
        // 20261031 ZJH 不在 1 到 255：不通过
        if (!bOk || !(d >= 1.0 && d <= 255.0)) return bad(QCoreApplication::translate("TouchSample", "阈值 %1 不在 1–255 之间").arg(merged.value(kKeyThreshold).toString()));
    }
    switch (eTool) {  // 20261031 ZJH 按工具类别核 ROI 与跨键约束
    case TouchTool::Caliper: {  // 20261031 ZJH 卡尺
        const QVariantMap r = roi.isEmpty() ? merged.value(kKeyMeasureRoi).toMap() : roi;   // 20261012 ZJH 没给新 ROI 就核当前的
        double dLen1 = 0.0;     // 20261031 ZJH 量测矩形的半长
        // 20261031 ZJH 量测矩形尺寸不合法
        if (!rect2Valid(r, &dLen1)) return bad(QCoreApplication::translate("TouchSample", "量测矩形的半长 / 半宽要是正数"));
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();                      // 20261031 ZJH 平滑 σ
        if (dSigma > 0.5 * dLen1 + 1e-9) {   // 20261012 ZJH 同插件的跨键约束：滤波核不能比量测框还长
            // 20261031 ZJH 返回不通过，写明 σ 与半长
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过量测半长 %2 的一半，量不到边").arg(dSigma).arg(dLen1));
        }
        const QString strTr = merged.value(kKeyTransition, QStringLiteral("all")).toString();  // 20261031 ZJH 边极性
        // 20261031 ZJH 卡尺认得的六种边极性
        const QStringList lstOk{QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"),
                                QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        // 20261031 ZJH 不认得的边极性
        if (!lstOk.contains(strTr)) return bad(QCoreApplication::translate("TouchSample", "边极性「%1」不认识").arg(strTr));
        // 20261031 ZJH 单边找位不认「最强」档
        if (merged.value(kKeyMode).toString() == QStringLiteral("pos") && strTr.endsWith(QStringLiteral("_strongest"))) {
            // 20261031 ZJH 返回不通过
            return bad(QCoreApplication::translate("TouchSample", "单边找位不认「最强」档的边极性"));
        }
        return true;            // 20261031 ZJH 卡尺各项都过
    }
    case TouchTool::Circle: {   // 20261012 ZJH Q5-T2 找圆：半径为正、σ ≤ 0.5 × 径向半长、minScore [0, 1]、边极性三档
        const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("circleRoi")).toMap() : roi;  // 20261031 ZJH 没给新 ROI 就核当前的
        bool bOk = false;       // 20261031 ZJH 半径读不读得出数
        const double dRad = r.value(QStringLiteral("radius")).toDouble(&bOk);  // 20261031 ZJH 半径
        // 20261031 ZJH 半径不是正的有限数
        if (!bOk || !std::isfinite(dRad) || dRad <= 0.0) return bad(QCoreApplication::translate("TouchSample", "圆的半径要是正数"));
        const double dMl1 = merged.value(QStringLiteral("measureLength1"), 20.0).toDouble();  // 20261031 ZJH 径向搜索半长
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();                        // 20261031 ZJH 平滑 σ
        if (dSigma > 0.5 * dMl1 + 1e-9) {  // 20261031 ZJH 滤波核比径向半长的一半还长
            // 20261031 ZJH 返回不通过，写明 σ 与半长
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过径向搜索半长 %2 的一半，量不到边").arg(dSigma).arg(dMl1));
        }
        break;                  // 20261031 ZJH 往下核共用项
    }
    case TouchTool::Line: {     // 20261012 ZJH Q5-T2 拟合直线：ROI 尺寸为正、σ ≤ 0.5 × 搜索半宽（lineRoi.len2）
        const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("lineRoi")).toMap() : roi;  // 20261031 ZJH 没给新 ROI 就核当前的
        // 20261031 ZJH 直线框尺寸不合法
        if (!rect2Valid(r, nullptr)) return bad(QCoreApplication::translate("TouchSample", "直线框的半长 / 半宽要是正数"));
        const double dLen2 = r.value(QStringLiteral("len2")).toDouble();  // 20261031 ZJH 垂直搜索半宽
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();    // 20261031 ZJH 平滑 σ
        if (dSigma > 0.5 * dLen2 + 1e-9) {  // 20261031 ZJH 滤波核比搜索半宽的一半还长
            // 20261031 ZJH 返回不通过，写明 σ 与半宽
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过垂直搜索半宽 %2 的一半，量不到边").arg(dSigma).arg(dLen2));
        }
        break;        // 20261031 ZJH 往下核共用项
    }
    default: break;   // 20261021 ZJH None（新几类上面已分派走）
    }
    // 20261031 ZJH 不支持取样的工具
    if (eTool == TouchTool::None) return bad(QCoreApplication::translate("TouchSample", "这个工具不支持取样"));
    // 20261012 ZJH 找圆 / 拟合直线共用：minScore [0, 1]、边极性只认 all / positive / negative
    if (merged.contains(QStringLiteral("minScore"))) {  // 20261031 ZJH 有最小分数才核
        const double d = merged.value(QStringLiteral("minScore")).toDouble();  // 20261031 ZJH 最小分数
        // 20261031 ZJH 不在 0 到 1：不通过
        if (!(d >= 0.0 && d <= 1.0)) return bad(QCoreApplication::translate("TouchSample", "最小分数 %1 不在 0–1 之间").arg(d));
    }
    const QString strTr = merged.value(kKeyTransition, QStringLiteral("all")).toString();  // 20261031 ZJH 边极性
    // 20261031 ZJH 找圆与拟合直线只认三档
    if (strTr != QStringLiteral("all") && strTr != QStringLiteral("positive") && strTr != QStringLiteral("negative")) {
        // 20261031 ZJH 返回不通过
        return bad(QCoreApplication::translate("TouchSample", "边极性「%1」不认识").arg(strTr));
    }
    return true;  // 20261031 ZJH 各项都过
}

// 20261031 ZJH Ctrl 单击放宽：斑点与教颜色各走各的，其余原样
TouchProposal touchWiden(const TouchProposal& p, const QVariantMap& curParams) {
    // 20261021 ZJH Q16b：只有斑点放宽（Q16-R2）；别的类别原样交回（界面按 touchTraits 决定走不走这里）
    if (p.eTool == TouchTool::ColorClass) return detail::widenColor(p, curParams);   // 20261021 ZJH Q16c：并进同名颜色类
    // 20261031 ZJH 斑点走斑点放宽，别的原样交回
    return p.eTool == TouchTool::Blob ? detail::widenBlob(p, curParams) : p;
}

}   // namespace quartz::vision::touch
