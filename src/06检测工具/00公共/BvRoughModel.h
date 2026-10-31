#pragma once
// 20261005 ZJH 对位 P1-5a：BetterVision「101 基础粗定位工具」（CBaseRoughSearchTool）的模板数据模型。
// 规格（唯一权威）：docs/reference/bettervision/06-搜索工具.md §1、§2.3、§10；10-复刻规格与缺陷清单.md §3.15。
//
// 本头文件只做四件**纯数据**的事（只用 QtCore，不碰 HALCON），给两类调用方共用：
//   · 「BV 粗定位」节点插件（06检测工具/48粗定位）——参数 ↔ 模板互转、坐标排序、刚体跟随、矩形像素化；
//   · 组合根里的 BV 配置导入（P1-5b，10应用）——读 BV 的 Model.xml，换成节点参数，再由节点用 Model.bmp 重训。
// 分层（TestSourceRules 的 mapAllow）：插件只能含 00、01abi、06/00公共 的头；01视觉内核 不能含 06 的头，
// 所以 BV 导入器（01视觉内核/对位/导入）不直接调这里，而由组合根 10应用 调用——这正是把它放在 06/00公共 的原因。
//
// 坐标约定（06 §0 记号约定、09 §9.x scRect 行）：BV 的 x = HALCON 的列、y = HALCON 的行，像素中心在整数坐标上，
// 两套坐标数值上直接相等，不差半个像素；角度 θ 为度、屏幕顺时针为正（θ_BV = −φ_HALCON，S-NUM-04）。
#include "BvProductTable.h"   // 20261007 ZJH P2 收口 m4：「品种模板」外层的解析 / 写出与下标上限（abi 唯一实现）
#include <QByteArray>
#include <QCoreApplication>   // 20261005 ZJH 报错文字走 QCoreApplication::translate（06 是 ERROR_DIRS）
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>        // 20261006 ZJH P1-7 品种下标 → 模板集
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <QXmlStreamReader>
#include <algorithm>   // 20261005 ZJH std::stable_sort
#include <memory>      // 20261007 ZJH P2-4a 精定位配置的解析结果随模板共享（std::shared_ptr）
#include <cmath>       // 20261005 ZJH std::floor / std::cos / std::sin
#include <numeric>     // 20261005 ZJH std::iota

namespace quartz::tools::bv {

// ============================================================================
// 20261005 ZJH 一、枚举与常量（数值一律与 BV 原值相同，导入时直接对应）
// ============================================================================

// 20261005 ZJH 粗定位方式 = BV 训练参数 BaseRoughSearchToolIndex：0 几何、1 区域、2 无粗定位（101 里叫「固定点」）
enum class BvRoughMode { Geometry = 0, Region = 1, Fixed = 2 };
// 20261005 ZJH 彩色转灰通道 = BV ImageChannel：0 灰度公式、1 取 R、2 取 G、3 取 B（06 §1.5）
enum class BvImageChannel { Gray = 0, Red = 1, Green = 2, Blue = 3 };
// 20261005 ZJH 固定点模式 = BV FixedPosMode / FixedPosMode2：0 图像中心、1 任意点（BaseSearchTool.h:57-62）
enum class BvFixedPosMode { ImageCenter = 0, AnyPoint = 1 };
// 20261005 ZJH 坐标排序方法 = BV CoordSortMethod：0 仅 X、1 仅 Y、2 先 X 后 Y、3 先 Y 后 X（Include/svDef.h:136-149）
enum class BvSortMethod { XOnly = 0, YOnly = 1, XThenY = 2, YThenX = 3 };
// 20261005 ZJH 排序方向 = BV CoordSortOrderX/Y：0 降序、1 升序（06 §9 裁定 6）
enum class BvSortOrder { Descending = 0, Ascending = 1 };

inline constexpr int    kBvToolType101     = 101;   // 20261005 ZJH 本工具在 Model.xml 里的 ToolType
inline constexpr int    kBvToolType107     = 107;   // 20261005 ZJH 二次粗定位（死代码，QZ-05：拒绝加载）
// 20261007 ZJH P2-4a 粗定位 + 卡尺精定位的五种工具（06 §3.1–3.5）：同一个 BV 粗定位节点按模板的工具类型多走一段精定位
inline constexpr int    kBvToolType102     = 102;   // 20261007 ZJH 基础线定位工具（1 条找线）
inline constexpr int    kBvToolType103     = 103;   // 20261007 ZJH 基础角定位工具（2 条找线求交）
inline constexpr int    kBvToolType104     = 104;   // 20261007 ZJH 基础圆定位工具（1 个找圆）
inline constexpr int    kBvToolType105     = 105;   // 20261007 ZJH 基础矩形定位工具（4 条找线 + 可选检查模板）
inline constexpr int    kBvToolType302     = 302;   // 20261007 ZJH 基础角圆组合定位工具（2 条找线 + 1 个找圆）
inline constexpr int    kBvMaxResults      = 50;    // 20261005 ZJH BV MAXRESNUM：每个工具最多 50 个结果（BaseSearchTool.h:45）
inline constexpr int    kBvCandidateCount  = 5;     // 20261005 ZJH 候补模板 0..4（0 = 基准，1..4 = 候补）
inline constexpr double kBvPi              = 3.14159265358979323846;   // 20261005 ZJH 圆周率
inline constexpr double kBvRegionAcceptK   = 0.9;   // 20261005 ZJH 区域定位：库内接受阈值 = 0.9 × AcceptScore（svPatternSearchRot.h:102）
// 20261006 ZJH P1-5b 候补区间参数 candStart 的两个哨兵值。与组合根位置端口的约定（端口按键名下发，值的含义写死在这里与端口两处，
// 用例 TestBvRoughLocate / TestAlignImport 钉住）：−1 = 不走区间（画布手动按 candidate 选一个模板），−2 = 待命（这一拍对位请求的是
// 同一位置工位里的另一个定位节点，本节点不搜、判通过，免得一拍跑三遍匹配、把工位记录记成 NG）
inline constexpr int    kBvCandRangeOff    = -1;
inline constexpr int    kBvCandIdle        = -2;    // 20261031 ZJH 哨兵：待命，这一拍本节点不搜、判通过
inline constexpr int    kBvCandMaskAll     = 31;    // 20261006 ZJH 候补启用位图「全启用」（位 0..4）
// 20261006 ZJH P1-7 按品种切模板（用户 10-06 裁定，差异登记表 D-102）：节点参数 product 的取值。
// −1 = 用顶层模板（画布手动编辑的那一套）；0..kBvMaxProductIndex = 用「品种模板」（参数 products）里这个品种的模板集
inline constexpr int    kBvProductTop      = -1;
// 20261006 ZJH 品种下标上限 = 对位品种表的品种数上限 9999 − 1（插件不能含对位模块的头；用例 TestAlignImport 钉住）。
// 20261007 ZJH P2 收口 m4：收成一处定义——取 abi 里「品种模板」契约的那一个（界面、插件、导入共用）
inline constexpr int    kBvMaxProductIndex = abi::bvproducts::kMaxProductIndex;
// 20261006 ZJH 已训练品种的缓存上限（参数 productCacheMax）的缺省与界：缺省 16 = BV 样例最多品种数 10 之上留余量，
// 现场来回切的品种全在缓存里、切换不重训；上界 64 防止配错把几百个品种的模型都留在内存里（依据见差异登记表 D-102）
// 20261006 ZJH P1-7 复核：缺省改 8。上面的估算只算了一个节点——一个位置工位最多三个本节点（目标 / 对象 / 标定），N 个位置合计 3N 份缓存，
// 4 位置、每品种模板 0 + 一个候补、每个模型 3–5 MB 时，上限 16 最坏约 1.5 GB，8 约减半；淘汰的品种再用到时重训一次（BV 样例尺寸 ≤10 ms，
// 计入单帧上限），代价小。现场常切的品种超过 8 个时在画布上调大（差异登记表 R-036）
inline constexpr int    kBvProductCacheDefault = 8;
inline constexpr int    kBvProductCacheMax     = 64;  // 20261031 ZJH 参数「productCacheMax」（已训练品种上限）允许填的最大值

// 20261005 ZJH 错误号（BaseRoughSearchTool.cpp:3464-3547），数值原样复刻
inline constexpr int kErrNone            = 0;     // 20261005 ZJH 无错
inline constexpr int kErrGeoLocate       = -1;    // 20261005 ZJH 几何工具定位失败
inline constexpr int kErrGeoUntrained    = -2;    // 20261005 ZJH 几何工具训练未成功
inline constexpr int kErrRegionLocate    = -11;   // 20261005 ZJH 区域工具定位失败
inline constexpr int kErrRegionUntrained = -12;   // 20261005 ZJH 区域工具训练未成功
inline constexpr int kErrFixLocate       = -21;   // 20261005 ZJH 固定位置工具定位失败
inline constexpr int kErrFixUntrained    = -22;   // 20261005 ZJH 固定位置工具训练未成功

// 20261005 ZJH 「定位失败」错误号：按粗定位方式取（转灰失败、执行失败、0 结果都记它）
inline int locateErrorOf(BvRoughMode mode) {
    switch (mode) {  // 20261031 ZJH 三种方式各有自己的定位失败码
    case BvRoughMode::Geometry: return kErrGeoLocate;      // 20261005 ZJH 几何 −1
    case BvRoughMode::Region:   return kErrRegionLocate;   // 20261005 ZJH 区域 −11
    case BvRoughMode::Fixed:    return kErrFixLocate;      // 20261005 ZJH 固定点 −21
    }
    return kErrRegionLocate;   // 20261005 ZJH 枚举外的值（不可达）按区域算
}

// 20261005 ZJH 「训练未成功」错误号：按粗定位方式取
inline int untrainedErrorOf(BvRoughMode mode) {
    switch (mode) {  // 20261031 ZJH 三种方式各有自己的训练未成功码
    case BvRoughMode::Geometry: return kErrGeoUntrained;      // 20261005 ZJH 几何 −2
    case BvRoughMode::Region:   return kErrRegionUntrained;   // 20261005 ZJH 区域 −12
    case BvRoughMode::Fixed:    return kErrFixUntrained;      // 20261005 ZJH 固定点 −22
    }
    return kErrRegionUntrained;   // 20261005 ZJH 枚举外的值（不可达）按区域算
}

// 20261005 ZJH 错误号的说明文字（BV 语言 1 的中文原文；英文界面经 resources/i18n/quartz_en.ts 给 BV 语言 0 的英文原文）。
// 未知码拼一个空格（与 BV default 分支一致）
inline QString errorTextOf(int nErr) {
    switch (nErr) {  // 20261031 ZJH 六个已知错误号各配一句说明
    case kErrGeoLocate:       return QCoreApplication::translate("BvRoughModel", "几何工具定位失败");         // 20261005 ZJH −1
    case kErrGeoUntrained:    return QCoreApplication::translate("BvRoughModel", "几何工具训练未成功");       // 20261005 ZJH −2
    case kErrRegionLocate:    return QCoreApplication::translate("BvRoughModel", "区域工具定位失败");         // 20261005 ZJH −11
    case kErrRegionUntrained: return QCoreApplication::translate("BvRoughModel", "区域工具训练未成功");       // 20261005 ZJH −12
    case kErrFixLocate:       return QCoreApplication::translate("BvRoughModel", "固定位置工具定位失败");     // 20261005 ZJH −21
    case kErrFixUntrained:    return QCoreApplication::translate("BvRoughModel", "固定位置工具训练未成功");   // 20261005 ZJH −22
    default: break;   // 20261005 ZJH 整数开关（非枚举）：其余码走下面的空格
    }
    return QStringLiteral(" ");   // 20261005 ZJH 未知码（含 0）拼空格，与 BV 相同
}

// 20261005 ZJH BV 的 GetResultErrInfo()：「Err:%d」直接拼说明文字，中间无分隔符（06 §1.12），如「Err:-12区域工具训练未成功」
inline QString errorInfoOf(int nErr) {
    return QStringLiteral("Err:%1").arg(nErr) + errorTextOf(nErr);   // 20261005 ZJH 前缀 + 说明
}

// 20261007 ZJH P2-4a 这个工具类型要不要精定位段（102 / 103 / 104 / 105 / 302）
inline bool isFineToolType(int nToolType) {
    return nToolType == kBvToolType102 || nToolType == kBvToolType103 || nToolType == kBvToolType104   // 20261007 ZJH 五种之一
        || nToolType == kBvToolType105 || nToolType == kBvToolType302;   // 20261007 ZJH 五种之一
}
// 20261007 ZJH P2-4a BV 粗定位节点能复刻的工具类型：101 + 上面五种（301 / 106 / 201 / 202 / 401 / 501 / 502 属 P3 以后）
inline bool isSupportedToolType(int nToolType) {
    return nToolType == kBvToolType101 || isFineToolType(nToolType);   // 20261007 ZJH 101 或精定位五种
}
// 20261007 ZJH P2-4a 工具类型 ↔ 节点参数 toolType 的字符串值（枚举参数用字符串最稳，同 modeText 的理由）
inline QString toolTypeText(int nToolType) { return QString::number(nToolType); }
// 20261007 ZJH 字符串 → 工具类型；不是支持的类型返回假
inline bool toolTypeFromText(const QString& s, int* pOut) {
    bool bNum = false;                                                     // 20261007 ZJH 是不是整数
    const int n = s.trimmed().toInt(&bNum);                                // 20261007 ZJH 解析
    if (!bNum || !isSupportedToolType(n)) return false;                    // 20261007 ZJH 认不出
    *pOut = n;                                                             // 20261007 ZJH 交出
    return true;                                                           // 20261007 ZJH 成功
}

// ============================================================================
// 20261005 ZJH 二、几何小件：彩色转灰公式、scRect 像素化、刚体跟随
// ============================================================================

// 20261005 ZJH S-NUM-08 彩色转灰的整数公式 ⌊(R+2G+B)/4⌋（06 §9 裁定 3）；输入 0..255，非负整数除法即向下取整
inline int grayOf(int nR, int nG, int nB) {
    return (nR + 2 * nG + nB) / 4;   // 20261005 ZJH 例：(10,20,31)→81/4=20；(255,0,1)→256/4=64
}

// 20261005 ZJH BV 轴对齐矩形 scRect：左上角 (x,y) + 尺寸 (w,h)，像素（XML 键 OriginX/OriginY/SizeX/SizeY）
struct BvRect {
    double dX = 0.0;   // 20261005 ZJH 左上角 x（= 列）
    double dY = 0.0;   // 20261005 ZJH 左上角 y（= 行）
    double dW = 0.0;   // 20261005 ZJH 宽
    double dH = 0.0;   // 20261005 ZJH 高
};

// 20261005 ZJH BV 仿射矩形 scAffineRect（几何训练框，XML 键 CenterX/CenterY/XLength/YLength/XRotation/Skew）。
// XRotation / Skew 是弧度、BV 正向（屏幕顺时针为正）；XLength / YLength 是全长
struct BvAffineRect {
    double dCenterX = 50.0;    // 20261005 ZJH 中心 x
    double dCenterY = 50.0;    // 20261005 ZJH 中心 y
    double dXLength = 100.0;   // 20261005 ZJH x 向全长
    double dYLength = 100.0;   // 20261005 ZJH y 向全长
    double dXRotation = 0.0;   // 20261005 ZJH x 轴旋转（弧度，屏幕顺时针为正）
    double dSkew = 0.0;        // 20261005 ZJH 斜切（弧度；P1 按 0 近似，见差异登记表 D-064）
};

// 20261005 ZJH scRect 像素化后的整数边界（09 §9 scRect 行、S-NUM-09）：覆盖的像素列 = [nLeft, nRight)、行 = [nTop, nBottom)
struct BvPixelRect {
    long long nLeft = 0;     // 20261005 ZJH ⌊x+0.5⌋
    long long nTop = 0;      // 20261005 ZJH ⌊y+0.5⌋
    long long nRight = 0;    // 20261005 ZJH ⌊x+w+0.5⌋（不含）
    long long nBottom = 0;   // 20261005 ZJH ⌊y+h+0.5⌋（不含）
    long long width() const { return nRight - nLeft; }    // 20261005 ZJH 像素宽 = 两端各自取整后相减（不是 round(w)）
    long long height() const { return nBottom - nTop; }   // 20261005 ZJH 像素高
};

// 20261005 ZJH S-NUM-09 scRect 像素化（Include/svRect.h:61-77）。用例：x=10.5、w=3.2 → Left 11、Right 14、宽 3。
// HALCON 等价：gen_rectangle1(Top, Left, Bottom−1, Right−1)
inline BvPixelRect pixelize(const BvRect& r) {
    BvPixelRect p;                                                          // 20261005 ZJH 输出
    p.nLeft = static_cast<long long>(std::floor(r.dX + 0.5));               // 20261005 ZJH 左
    p.nTop = static_cast<long long>(std::floor(r.dY + 0.5));                // 20261005 ZJH 上
    p.nRight = static_cast<long long>(std::floor(r.dX + r.dW + 0.5));       // 20261005 ZJH 右（不含）
    p.nBottom = static_cast<long long>(std::floor(r.dY + r.dH + 0.5));      // 20261005 ZJH 下（不含）
    return p;                                                               // 20261005 ZJH 交回整数边界
}

// 20261005 ZJH S-TL-11 / 06 §1.9 刚体跟随：x' = P + R(θ)(x − O)。θ 为度、BV 正向；R(θ)=[[cos,−sin],[sin,cos]] 作用于 (x,y)，
// 在 y 向下的图像里 θ>0 是屏幕顺时针。**不乘尺度**（06 §1.9 末句）。第二参考点 A' 就是它（BaseRoughSearchTool.cpp:2150-2154）。
// 用例：O=(100,100)、x=(150,100)、P=(300,200)、θ=90° → (300,250)
inline QPointF followPoint(const QPointF& ptP, double dThetaDeg, const QPointF& ptO, const QPointF& ptX) {
    const double dRad = dThetaDeg * kBvPi / 180.0;   // 20261005 ZJH 度 → 弧度
    const double dCos = std::cos(dRad);              // 20261005 ZJH cosθ
    const double dSin = std::sin(dRad);              // 20261005 ZJH sinθ
    const double dDx = ptX.x() - ptO.x();            // 20261005 ZJH 相对模板原点的 x 偏移
    const double dDy = ptX.y() - ptO.y();            // 20261005 ZJH 相对模板原点的 y 偏移
    return QPointF(ptP.x() + dCos * dDx - dSin * dDy, ptP.y() + dSin * dDx + dCos * dDy);   // 20261005 ZJH 旋转后加候选位置
}

// ============================================================================
// 20261005 ZJH 三、一个模板（= BV 一个候补的一个 101 工具）的全部配置
// ============================================================================

// 20261007 ZJH P2-4a 精定位段的配置（找线 / 找圆 / 各工具的输出与检测参数），定义在 BvFineModel.h（本头文件末尾包含它）
struct BvFineConfig;

// 20261005 ZJH 缺省值 = BV「经界面新建 + 搜索等级 1」的事实缺省（06 §9 裁定 7、S-TL-09）：Grau 4、CoarseScale 5、Accuracy 2、
// 训练角 ±5、AcceptScore 0.8、排序 关/X/降/降/64、FixedPosMode 1/1。唯一例外：缺省方式取「区域」而不是 BV 的「几何」
// （Quartz 的几何是 HShapeModel 近似实现，区域才是与现场 16 份模板同法的那一种；差异登记表 D-062）
struct BvRoughTemplate {
    // ---- 20261005 ZJH 训练数据（BV TrainDataParam）----
    BvImageChannel channel = BvImageChannel::Gray;   // 20261005 ZJH 彩色转灰通道
    BvRoughMode    mode = BvRoughMode::Region;       // 20261005 ZJH 粗定位方式
    int            nCoarseScale = 5;                 // 20261005 ZJH 区域最粗金字塔层（枚举 1..6 = 1、1/2…1/32，存枚举值）
    int            nAccuracy = 2;                    // 20261005 ZJH 区域精度：1 VeryFine / 2 Fine / 4 Coarse
    double         dTrainAngleLow = -5.0;            // 20261005 ZJH 区域训练角下限（度，训练时固化）
    double         dTrainAngleHigh = 5.0;            // 20261005 ZJH 区域训练角上限（度）
    int            nCycleNumber = 1;                 // 20261005 ZJH 区域旋转对称周期（1 = 不对称）
    double         dGrau = 4.0;                      // 20261005 ZJH 几何颗粒度
    int            nNoiseThre = 10;                  // 20261005 ZJH 几何噪声（对比度）阈值，灰度级
    int            nLengthThre = 20;                 // 20261005 ZJH 几何最短特征链长度，像素
    // ---- 20261005 ZJH 训练图元（BV TrainGuiParam）+ Quartz 的资产路径 ----
    QString        strRefImage;                      // 20261005 ZJH 训练图路径（BV 的 Model.bmp：整幅训练图）
    QString        strMaskFile;                      // 20261005 ZJH 掩模区域文件（.hobj，要忽略的像素；Quartz 侧，BV 的 Mask.bmp 暂不导入）
    BvRect         patternRect{0.0, 0.0, 100.0, 100.0};   // 20261005 ZJH 区域训练框（轴对齐）
    BvAffineRect   quickRect;                        // 20261005 ZJH 几何训练框（仿射）
    bool           bSearchFull = true;               // 20261005 ZJH 真 = 整幅图搜索；假 = 只在 searchRect 内
    BvRect         searchRect{0.0, 0.0, 100.0, 100.0};    // 20261005 ZJH 搜索框（轴对齐）
    bool           bModelPointCustom = false;        // 20261005 ZJH 参考点：假 = 训练框中心；真 = 下面的 (dModelX, dModelY)
    double         dModelX = 0.0;                    // 20261005 ZJH 参考点 x（训练图绝对坐标）
    double         dModelY = 0.0;                    // 20261005 ZJH 参考点 y
    bool           bSecondVisible = false;           // 20261005 ZJH 第二参考点开关（m_bAux0ModelPointVisible）
    double         dSecondX = 0.0;                   // 20261005 ZJH 第二参考点 x（训练图绝对坐标）
    double         dSecondY = 0.0;                   // 20261005 ZJH 第二参考点 y
    BvFixedPosMode fixedPosMode = BvFixedPosMode::AnyPoint;    // 20261005 ZJH 固定点：主点取图像中心还是参考点
    BvFixedPosMode fixedPosMode2 = BvFixedPosMode::AnyPoint;   // 20261005 ZJH 固定点：第二点取图像中心还是第二参考点
    // ---- 20261005 ZJH 搜索参数（BV SearchDataParam）----
    int            nSearchNum = 1;                   // 20261005 ZJH 个数（结果最多 min(N,50)）
    double         dAcceptScore = 0.8;               // 20261005 ZJH 相似度（接受分数）
    double         dSearchAngleLow = -5.0;           // 20261005 ZJH 几何搜索角下限（度；区域不用）
    double         dSearchAngleHigh = 5.0;           // 20261005 ZJH 几何搜索角上限（度）
    double         dSizeLow = 1.0;                   // 20261005 ZJH 几何缩放下限
    double         dSizeHigh = 1.0;                  // 20261005 ZJH 几何缩放上限
    bool           bSharpEnable = false;             // 20261005 ZJH 清晰度复核开关
    double         dSharpThre = 0.5;                 // 20261005 ZJH 清晰度比值阈值
    bool           bSortEnable = false;              // 20261005 ZJH 坐标排序开关
    BvSortMethod   sortMethod = BvSortMethod::XOnly;           // 20261005 ZJH 排序方法
    BvSortOrder    sortOrderX = BvSortOrder::Descending;       // 20261005 ZJH X 序
    BvSortOrder    sortOrderY = BvSortOrder::Descending;       // 20261005 ZJH Y 序
    double         dSortGap = 64.0;                  // 20261005 ZJH 同行 / 同列容差（像素）
    // ---- 20261007 ZJH P2-4a 工具类型与精定位段（101 没有精定位段）----
    int            nToolType = kBvToolType101;       // 20261007 ZJH BV ToolType：101 / 102 / 103 / 104 / 105 / 302
    QString        strFine;                          // 20261007 ZJH 精定位配置的 JSON 文本（节点参数 fine 原文；空 = 该工具类型的新建缺省）
    std::shared_ptr<const BvFineConfig> pFine;       // 20261007 ZJH 解析校验过的精定位配置（101 为空；用 fineOf() 取，空时给缺省）
};

// 20261007 ZJH P2-4a 精定位配置文本 → 解析校验过的配置（101 给空指针、忽略文本；空文本 = 该工具类型的新建缺省）。
// 定义在 BvFineModel.h：本头文件末尾包含它，凡包含本头文件的编译单元都看得到定义（inline 函数先声明后定义，ODR 安全）
inline bool parseFineText(int nToolType, const QString& strText, std::shared_ptr<const BvFineConfig>* pOut, QString* pErr);

// 20261005 ZJH 生效的参考点（= BV 的 ModelPoint / 训练结果 ModelX、ModelY）：指定了就用指定点，否则取训练框中心——
// 几何方式取仿射框中心，区域与固定点取轴对齐框中心
inline QPointF modelPointOf(const BvRoughTemplate& t) {
    if (t.bModelPointCustom) return QPointF(t.dModelX, t.dModelY);   // 20261005 ZJH 指定点
    if (t.mode == BvRoughMode::Geometry) return QPointF(t.quickRect.dCenterX, t.quickRect.dCenterY);   // 20261005 ZJH 几何：仿射框中心
    return QPointF(t.patternRect.dX + t.patternRect.dW * 0.5, t.patternRect.dY + t.patternRect.dH * 0.5);   // 20261005 ZJH 区域 / 固定点：框中心
}

// 20261005 ZJH 生效的第二参考点（训练图绝对坐标）
inline QPointF secondPointOf(const BvRoughTemplate& t) {
    return QPointF(t.dSecondX, t.dSecondY);   // 20261005 ZJH 直接取存的点
}

// 20261005 ZJH 生效的最低分（交给 HALCON 的 MinScore）：区域 = 0.9 × AcceptScore（库内混淆阈值 = s、接受阈值 = 0.9·s），
// 几何 = AcceptScore（S-TL-06、06 §9 裁定 4）；固定点没有匹配，恒 0
inline double effectiveMinScore(const BvRoughTemplate& t) {
    if (t.mode == BvRoughMode::Region) return kBvRegionAcceptK * t.dAcceptScore;   // 20261005 ZJH 区域 0.9·s
    if (t.mode == BvRoughMode::Geometry) return t.dAcceptScore;                    // 20261005 ZJH 几何 s
    return 0.0;                                                                     // 20261005 ZJH 固定点不判分
}

// 20261005 ZJH 有效的结果上限：min(SearchNum, 50)，SearchNum<1 按 1（BV 界面钳位）
inline int effectiveResultCap(const BvRoughTemplate& t) {
    const int nWant = t.nSearchNum < 1 ? 1 : t.nSearchNum;          // 20261005 ZJH 至少 1 个
    return nWant > kBvMaxResults ? kBvMaxResults : nWant;            // 20261005 ZJH 最多 50 个
}

// ============================================================================
// 20261005 ZJH 四、坐标排序 SortByCoordXY（S-TL-18 属 P2；101 的「可选坐标排序」在 P1-5a 一并做了）
// ============================================================================

// 20261005 ZJH 返回排序后的下标序列（pts 不动）。精确聚类规则闭源（06 §11-7），这里按 06 §1.8 的【推断】：
//   · 仅 X / 仅 Y：按该轴坐标稳定排序（升 / 降按各自的 order）；
//   · 先 X 后 Y：先按 x 稳定排序，再从头扫：与本组**首元素** |Δx| < gap 的归同一列，组内按 y 稳定排序；
//   · 先 Y 后 X：对称（按 y 聚行，行内按 x）。
// 同值保持原序（stable）：原序即 HALCON 的分数降序
inline QVector<int> sortByCoord(const QVector<QPointF>& vecPts, BvSortMethod method, BvSortOrder orderX, BvSortOrder orderY,
                                double dGap) {
    QVector<int> vecIdx(vecPts.size());                     // 20261005 ZJH 下标序列
    std::iota(vecIdx.begin(), vecIdx.end(), 0);             // 20261005 ZJH 0,1,2,…（原序）
    // 20261005 ZJH 按某一轴、某一方向比较两个下标：bX 真比 x、假比 y；升序 a<b，降序 a>b
    auto lessOn = [&vecPts](bool bX, BvSortOrder order) {
        // 20261031 ZJH 交回比较器：按选定的轴与方向比两个下标所指的点
        return [&vecPts, bX, order](int a, int b) {
            const double dA = bX ? vecPts[a].x() : vecPts[a].y();   // 20261005 ZJH a 的坐标
            const double dB = bX ? vecPts[b].x() : vecPts[b].y();   // 20261005 ZJH b 的坐标
            return order == BvSortOrder::Ascending ? dA < dB : dA > dB;   // 20261005 ZJH 升 / 降
        };
    };
    // 20261005 ZJH 先主轴排序、再按主轴聚组、组内按次轴排序
    auto twoLevel = [&](bool bPrimaryX, BvSortOrder orderPrimary, BvSortOrder orderSecondary) {
        std::stable_sort(vecIdx.begin(), vecIdx.end(), lessOn(bPrimaryX, orderPrimary));   // 20261005 ZJH 主轴排序
        int nStart = 0;                                                                      // 20261005 ZJH 当前组首元素位置
        // 20261005 ZJH 逐组扫：组 = 与首元素主轴坐标差 < gap 的连续一段
        while (nStart < vecIdx.size()) {
            const QPointF& ptHead = vecPts[vecIdx[nStart]];                                  // 20261005 ZJH 组首
            const double dHead = bPrimaryX ? ptHead.x() : ptHead.y();                        // 20261005 ZJH 组首主轴坐标
            int nEnd = nStart + 1;                                                           // 20261005 ZJH 组尾（不含）
            // 20261005 ZJH 向后吞：主轴差小于 gap 的都算同一组
            while (nEnd < vecIdx.size()) {
                const QPointF& pt = vecPts[vecIdx[nEnd]];                                    // 20261005 ZJH 候选
                const double dV = bPrimaryX ? pt.x() : pt.y();                               // 20261005 ZJH 主轴坐标
                if (std::abs(dV - dHead) >= dGap) break;                                     // 20261005 ZJH 出组
                ++nEnd;                                                                      // 20261005 ZJH 入组
            }
            std::stable_sort(vecIdx.begin() + nStart, vecIdx.begin() + nEnd, lessOn(!bPrimaryX, orderSecondary));   // 20261005 ZJH 组内次轴排序
            nStart = nEnd;                                                                   // 20261005 ZJH 下一组
        }
    };
    switch (method) {  // 20261031 ZJH 按排序方法分派
    case BvSortMethod::XOnly:  std::stable_sort(vecIdx.begin(), vecIdx.end(), lessOn(true, orderX)); break;    // 20261005 ZJH 仅 X
    case BvSortMethod::YOnly:  std::stable_sort(vecIdx.begin(), vecIdx.end(), lessOn(false, orderY)); break;   // 20261005 ZJH 仅 Y
    case BvSortMethod::XThenY: twoLevel(true, orderX, orderY); break;                                           // 20261005 ZJH 先 X 后 Y
    case BvSortMethod::YThenX: twoLevel(false, orderY, orderX); break;                                          // 20261005 ZJH 先 Y 后 X
    }
    return vecIdx;   // 20261005 ZJH 排序后的下标
}

// ============================================================================
// 20261005 ZJH 五、节点参数 ↔ 模板（键名与 48粗定位/BvRoughLocateParams.cpp 的规格逐字一致）
// ============================================================================

// 20261005 ZJH 枚举 ↔ 参数里的字符串值。用字符串而不是 BV 的整数：方案 JSON 往返后整数会变成 double，
// 枚举校验按 QVariant 相等比，字符串最稳（ParamSet::validate 的 Enum 分支）
inline QString modeText(BvRoughMode m) {
    switch (m) {  // 20261031 ZJH 枚举换成参数里的字符串
    case BvRoughMode::Geometry: return QStringLiteral("geometry");   // 20261005 ZJH 几何
    case BvRoughMode::Region:   return QStringLiteral("region");     // 20261005 ZJH 区域
    case BvRoughMode::Fixed:    return QStringLiteral("fixed");      // 20261005 ZJH 固定点
    }
    return QStringLiteral("region");   // 20261005 ZJH 不可达
}
// 20261005 ZJH 字符串 → 粗定位方式；认不出返回假
inline bool modeFromText(const QString& s, BvRoughMode* pOut) {
    if (s == QLatin1String("geometry")) { *pOut = BvRoughMode::Geometry; return true; }   // 20261005 ZJH 几何
    if (s == QLatin1String("region"))   { *pOut = BvRoughMode::Region; return true; }     // 20261005 ZJH 区域
    if (s == QLatin1String("fixed"))    { *pOut = BvRoughMode::Fixed; return true; }      // 20261005 ZJH 固定点
    return false;                                                                         // 20261005 ZJH 认不出
}
// 20261005 ZJH 通道 → 字符串
inline QString channelText(BvImageChannel c) {
    switch (c) {  // 20261031 ZJH 枚举换成参数里的字符串
    case BvImageChannel::Gray:  return QStringLiteral("gray");   // 20261005 ZJH 灰度公式
    case BvImageChannel::Red:   return QStringLiteral("r");      // 20261005 ZJH R
    case BvImageChannel::Green: return QStringLiteral("g");      // 20261005 ZJH G
    case BvImageChannel::Blue:  return QStringLiteral("b");      // 20261005 ZJH B
    }
    return QStringLiteral("gray");   // 20261005 ZJH 不可达
}
// 20261005 ZJH 字符串 → 通道；认不出返回假
inline bool channelFromText(const QString& s, BvImageChannel* pOut) {
    if (s == QLatin1String("gray")) { *pOut = BvImageChannel::Gray; return true; }    // 20261005 ZJH 灰度
    if (s == QLatin1String("r"))    { *pOut = BvImageChannel::Red; return true; }     // 20261005 ZJH R
    if (s == QLatin1String("g"))    { *pOut = BvImageChannel::Green; return true; }   // 20261005 ZJH G
    if (s == QLatin1String("b"))    { *pOut = BvImageChannel::Blue; return true; }    // 20261005 ZJH B
    return false;                                                                     // 20261005 ZJH 认不出
}
// 20261005 ZJH 精度 1/2/4 ↔ 字符串
inline QString accuracyText(int nAccuracy) {
    if (nAccuracy == 1) return QStringLiteral("veryFine");   // 20261005 ZJH 精细
    if (nAccuracy == 4) return QStringLiteral("coarse");     // 20261005 ZJH 粗略
    return QStringLiteral("fine");                           // 20261005 ZJH 标准（2）
}
// 20261005 ZJH 字符串 → 精度；认不出返回 0
inline int accuracyFromText(const QString& s) {
    if (s == QLatin1String("veryFine")) return 1;   // 20261005 ZJH 精细
    if (s == QLatin1String("fine")) return 2;       // 20261005 ZJH 标准
    if (s == QLatin1String("coarse")) return 4;     // 20261005 ZJH 粗略
    return 0;                                       // 20261005 ZJH 认不出
}
// 20261005 ZJH 固定点模式 ↔ 字符串
inline QString fixedText(BvFixedPosMode m) { return m == BvFixedPosMode::ImageCenter ? QStringLiteral("center") : QStringLiteral("point"); }
// 20261005 ZJH 排序方法 ↔ 字符串
inline QString sortMethodText(BvSortMethod m) {
    switch (m) {  // 20261031 ZJH 枚举换成参数里的字符串
    case BvSortMethod::XOnly:  return QStringLiteral("x");    // 20261005 ZJH 仅 X
    case BvSortMethod::YOnly:  return QStringLiteral("y");    // 20261005 ZJH 仅 Y
    case BvSortMethod::XThenY: return QStringLiteral("xy");   // 20261005 ZJH 先 X 后 Y
    case BvSortMethod::YThenX: return QStringLiteral("yx");   // 20261005 ZJH 先 Y 后 X
    }
    return QStringLiteral("x");   // 20261005 ZJH 不可达
}
// 20261005 ZJH 排序方向 ↔ 字符串
inline QString sortOrderText(BvSortOrder o) { return o == BvSortOrder::Ascending ? QStringLiteral("asc") : QStringLiteral("desc"); }

// 20261005 ZJH 轴对齐框 ↔ 参数里的 rect1 {r1,c1,r2,c2}（与形状 / 灰度匹配同一种 ROI 写法，界面的框选编辑器认它）
inline QVariantMap rectToRoi(const BvRect& r) {
    // 20261031 ZJH 交回参数里的 rect1 写法：行对应 y、列对应 x
    return QVariantMap{{QStringLiteral("r1"), r.dY}, {QStringLiteral("c1"), r.dX},
                       {QStringLiteral("r2"), r.dY + r.dH}, {QStringLiteral("c2"), r.dX + r.dW}};   // 20261005 ZJH 左上 + 右下
}
// 20261005 ZJH rect1 → 轴对齐框：x=c1、y=r1、w=c2−c1、h=r2−r1
inline BvRect rectFromRoi(const QVariantMap& m) {
    BvRect r;                                                               // 20261005 ZJH 输出
    r.dX = m.value(QStringLiteral("c1")).toDouble();                        // 20261005 ZJH 左
    r.dY = m.value(QStringLiteral("r1")).toDouble();                        // 20261005 ZJH 上
    r.dW = m.value(QStringLiteral("c2")).toDouble() - r.dX;                 // 20261005 ZJH 宽
    r.dH = m.value(QStringLiteral("r2")).toDouble() - r.dY;                 // 20261005 ZJH 高
    return r;                                                               // 20261005 ZJH 交回
}
// 20261005 ZJH 仿射框 ↔ 参数里的 rect2 {row,col,phi,len1,len2}：phi = −XRotation（HALCON 逆时针为正）、半长 = 全长 / 2；斜切另存
inline QVariantMap affineToRoi(const BvAffineRect& a) {
    // 20261031 ZJH 交回参数里的 rect2 写法：BV 的 XRotation 取反成 HALCON 角、全长折成半长
    return QVariantMap{{QStringLiteral("row"), a.dCenterY}, {QStringLiteral("col"), a.dCenterX},
                       {QStringLiteral("phi"), -a.dXRotation},
                       {QStringLiteral("len1"), a.dXLength * 0.5}, {QStringLiteral("len2"), a.dYLength * 0.5}};   // 20261005 ZJH 中心、角、半长
}
// 20261005 ZJH rect2 → 仿射框（斜切由调用方另填）
inline BvAffineRect affineFromRoi(const QVariantMap& m, double dSkew) {
    BvAffineRect a;                                                         // 20261005 ZJH 输出
    a.dCenterY = m.value(QStringLiteral("row")).toDouble();                 // 20261005 ZJH 中心行
    a.dCenterX = m.value(QStringLiteral("col")).toDouble();                 // 20261005 ZJH 中心列
    a.dXRotation = -m.value(QStringLiteral("phi")).toDouble();              // 20261005 ZJH HALCON 角取反回 BV 正向
    a.dXLength = m.value(QStringLiteral("len1")).toDouble() * 2.0;          // 20261005 ZJH 全长
    a.dYLength = m.value(QStringLiteral("len2")).toDouble() * 2.0;          // 20261005 ZJH 全长
    a.dSkew = dSkew;                                                        // 20261005 ZJH 斜切
    return a;                                                               // 20261005 ZJH 交回
}

// 20261005 ZJH 模板 → 节点参数（模板级的键；节点级的 imageFrom / candidate / candidates / trainRequest / timeoutMs 不在这里）
inline QVariantMap templateToParams(const BvRoughTemplate& t) {
    QVariantMap m;                                                                              // 20261005 ZJH 输出
    m.insert(QStringLiteral("mode"), modeText(t.mode));                                         // 20261005 ZJH 粗定位方式
    m.insert(QStringLiteral("imageChannel"), channelText(t.channel));                           // 20261005 ZJH 通道
    m.insert(QStringLiteral("refImage"), t.strRefImage);                                        // 20261005 ZJH 训练图
    m.insert(QStringLiteral("maskFile"), t.strMaskFile);                                        // 20261005 ZJH 掩模
    m.insert(QStringLiteral("modelRoi"), rectToRoi(t.patternRect));                             // 20261005 ZJH 区域训练框
    m.insert(QStringLiteral("geoRoi"), affineToRoi(t.quickRect));                              // 20261005 ZJH 几何训练框
    m.insert(QStringLiteral("geoSkew"), t.quickRect.dSkew);                                     // 20261005 ZJH 几何框斜切
    m.insert(QStringLiteral("modelPointMode"), t.bModelPointCustom ? QStringLiteral("custom") : QStringLiteral("center"));   // 20261005 ZJH 参考点来源
    m.insert(QStringLiteral("modelPointX"), t.dModelX);                                         // 20261005 ZJH 参考点 x
    m.insert(QStringLiteral("modelPointY"), t.dModelY);                                         // 20261005 ZJH 参考点 y
    m.insert(QStringLiteral("secondPoint"), t.bSecondVisible);                                  // 20261005 ZJH 第二参考点开关
    m.insert(QStringLiteral("secondPointX"), t.dSecondX);                                       // 20261005 ZJH 第二点 x
    m.insert(QStringLiteral("secondPointY"), t.dSecondY);                                       // 20261005 ZJH 第二点 y
    m.insert(QStringLiteral("fixedPosMode"), fixedText(t.fixedPosMode));                        // 20261005 ZJH 固定点主点模式
    m.insert(QStringLiteral("fixedPosMode2"), fixedText(t.fixedPosMode2));                      // 20261005 ZJH 固定点第二点模式
    m.insert(QStringLiteral("coarseScale"), t.nCoarseScale);                                    // 20261005 ZJH 最粗层
    m.insert(QStringLiteral("accuracy"), accuracyText(t.nAccuracy));                            // 20261005 ZJH 精度
    m.insert(QStringLiteral("trainAngleLow"), t.dTrainAngleLow);                                // 20261005 ZJH 训练角下限
    m.insert(QStringLiteral("trainAngleHigh"), t.dTrainAngleHigh);                              // 20261005 ZJH 训练角上限
    m.insert(QStringLiteral("cycleNumber"), t.nCycleNumber);                                    // 20261005 ZJH 对称周期
    m.insert(QStringLiteral("grau"), t.dGrau);                                                  // 20261005 ZJH 颗粒度
    m.insert(QStringLiteral("noiseThre"), t.nNoiseThre);                                        // 20261005 ZJH 噪声阈值
    m.insert(QStringLiteral("lengthThre"), t.nLengthThre);                                      // 20261005 ZJH 链长阈值
    m.insert(QStringLiteral("searchMode"), t.bSearchFull ? QStringLiteral("full") : QStringLiteral("roi"));   // 20261005 ZJH 搜索范围
    m.insert(QStringLiteral("searchRoi"), rectToRoi(t.searchRect));                             // 20261005 ZJH 搜索框
    m.insert(QStringLiteral("searchNum"), t.nSearchNum);                                        // 20261005 ZJH 个数
    m.insert(QStringLiteral("acceptScore"), t.dAcceptScore);                                    // 20261005 ZJH 相似度
    m.insert(QStringLiteral("searchAngleLow"), t.dSearchAngleLow);                              // 20261005 ZJH 几何搜索角下限
    m.insert(QStringLiteral("searchAngleHigh"), t.dSearchAngleHigh);                            // 20261005 ZJH 几何搜索角上限
    m.insert(QStringLiteral("sizeLow"), t.dSizeLow);                                            // 20261005 ZJH 缩放下限
    m.insert(QStringLiteral("sizeHigh"), t.dSizeHigh);                                          // 20261005 ZJH 缩放上限
    m.insert(QStringLiteral("sharpEnable"), t.bSharpEnable);                                    // 20261005 ZJH 清晰度开关
    m.insert(QStringLiteral("sharpThre"), t.dSharpThre);                                        // 20261005 ZJH 清晰度阈值
    m.insert(QStringLiteral("sortEnable"), t.bSortEnable);                                      // 20261005 ZJH 排序开关
    m.insert(QStringLiteral("sortMethod"), sortMethodText(t.sortMethod));                       // 20261005 ZJH 排序方法
    m.insert(QStringLiteral("sortOrderX"), sortOrderText(t.sortOrderX));                        // 20261005 ZJH X 序
    m.insert(QStringLiteral("sortOrderY"), sortOrderText(t.sortOrderY));                        // 20261005 ZJH Y 序
    m.insert(QStringLiteral("sortGap"), t.dSortGap);                                            // 20261005 ZJH 容差
    m.insert(QStringLiteral("toolType"), toolTypeText(t.nToolType));                            // 20261007 ZJH P2-4a 工具类型
    m.insert(QStringLiteral("fine"), t.strFine);                                                // 20261007 ZJH P2-4a 精定位配置（JSON 文本）
    return m;                                                                                   // 20261005 ZJH 交回
}

// 20261005 ZJH 节点参数（已经过 ParamSet::validate 钳位、缺键已填缺省）→ 模板，并做跨键校验。
// 失败返回假并在 pErr 点名键（参数一个字都不落地：调用方据此拒绝 applyParams）
inline bool templateFromParams(const QVariantMap& m, BvRoughTemplate* pOut, QString* pErr) {
    BvRoughTemplate t;                                                                          // 20261005 ZJH 先填在局部，全部通过才交出
    // 20261005 ZJH 枚举键：值不在表内时 validate 已拒绝，这里认不出只可能是规格与本函数不同步——照样拒绝并点名
    if (!modeFromText(m.value(QStringLiteral("mode")).toString(), &t.mode)) {
        // 20261031 ZJH 点名认不出的方式原文，调用方据此拒绝这次参数
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "粗定位方式认不出：%1").arg(m.value(QStringLiteral("mode")).toString());
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    // 20261031 ZJH 通道键同理：认不出就拒绝并点名
    if (!channelFromText(m.value(QStringLiteral("imageChannel")).toString(), &t.channel)) {
        // 20261031 ZJH 点名认不出的通道原文
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "彩色转灰通道认不出：%1").arg(m.value(QStringLiteral("imageChannel")).toString());
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    t.strRefImage = m.value(QStringLiteral("refImage")).toString();                             // 20261005 ZJH 训练图
    t.strMaskFile = m.value(QStringLiteral("maskFile")).toString();                             // 20261005 ZJH 掩模
    t.patternRect = rectFromRoi(m.value(QStringLiteral("modelRoi")).toMap());                   // 20261005 ZJH 区域训练框
    t.quickRect = affineFromRoi(m.value(QStringLiteral("geoRoi")).toMap(), m.value(QStringLiteral("geoSkew")).toDouble());   // 20261005 ZJH 几何训练框
    t.bModelPointCustom = m.value(QStringLiteral("modelPointMode")).toString() == QLatin1String("custom");   // 20261005 ZJH 参考点来源
    t.dModelX = m.value(QStringLiteral("modelPointX")).toDouble();                              // 20261005 ZJH 参考点 x
    t.dModelY = m.value(QStringLiteral("modelPointY")).toDouble();                              // 20261005 ZJH 参考点 y
    t.bSecondVisible = m.value(QStringLiteral("secondPoint")).toBool();                         // 20261005 ZJH 第二点开关
    t.dSecondX = m.value(QStringLiteral("secondPointX")).toDouble();                            // 20261005 ZJH 第二点 x
    t.dSecondY = m.value(QStringLiteral("secondPointY")).toDouble();                            // 20261005 ZJH 第二点 y
    // 20261005 ZJH 固定点两种模式：center = 图像中心，其余（point）= 任意点
    t.fixedPosMode = m.value(QStringLiteral("fixedPosMode")).toString() == QLatin1String("center") ? BvFixedPosMode::ImageCenter : BvFixedPosMode::AnyPoint;
    // 20261031 ZJH 固定点第二点的模式，取值规则与上一行相同
    t.fixedPosMode2 = m.value(QStringLiteral("fixedPosMode2")).toString() == QLatin1String("center") ? BvFixedPosMode::ImageCenter : BvFixedPosMode::AnyPoint;
    t.nCoarseScale = m.value(QStringLiteral("coarseScale")).toInt();                            // 20261005 ZJH 最粗层
    t.nAccuracy = accuracyFromText(m.value(QStringLiteral("accuracy")).toString());             // 20261005 ZJH 精度
    // 20261005 ZJH 精度只认 1/2/4
    if (t.nAccuracy == 0) {
        // 20261031 ZJH 点名认不出的精度原文
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "区域精度认不出：%1").arg(m.value(QStringLiteral("accuracy")).toString());
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    t.dTrainAngleLow = m.value(QStringLiteral("trainAngleLow")).toDouble();                     // 20261005 ZJH 训练角下限
    t.dTrainAngleHigh = m.value(QStringLiteral("trainAngleHigh")).toDouble();                   // 20261005 ZJH 训练角上限
    t.nCycleNumber = m.value(QStringLiteral("cycleNumber")).toInt();                            // 20261005 ZJH 对称周期
    t.dGrau = m.value(QStringLiteral("grau")).toDouble();                                       // 20261005 ZJH 颗粒度
    t.nNoiseThre = m.value(QStringLiteral("noiseThre")).toInt();                                // 20261005 ZJH 噪声阈值
    t.nLengthThre = m.value(QStringLiteral("lengthThre")).toInt();                              // 20261005 ZJH 链长阈值
    t.bSearchFull = m.value(QStringLiteral("searchMode")).toString() != QLatin1String("roi");   // 20261005 ZJH 搜索范围
    t.searchRect = rectFromRoi(m.value(QStringLiteral("searchRoi")).toMap());                   // 20261005 ZJH 搜索框
    t.nSearchNum = m.value(QStringLiteral("searchNum")).toInt();                                // 20261005 ZJH 个数
    t.dAcceptScore = m.value(QStringLiteral("acceptScore")).toDouble();                         // 20261005 ZJH 相似度
    t.dSearchAngleLow = m.value(QStringLiteral("searchAngleLow")).toDouble();                   // 20261005 ZJH 几何搜索角下限
    t.dSearchAngleHigh = m.value(QStringLiteral("searchAngleHigh")).toDouble();                 // 20261005 ZJH 几何搜索角上限
    t.dSizeLow = m.value(QStringLiteral("sizeLow")).toDouble();                                 // 20261005 ZJH 缩放下限
    t.dSizeHigh = m.value(QStringLiteral("sizeHigh")).toDouble();                               // 20261005 ZJH 缩放上限
    t.bSharpEnable = m.value(QStringLiteral("sharpEnable")).toBool();                           // 20261005 ZJH 清晰度开关
    t.dSharpThre = m.value(QStringLiteral("sharpThre")).toDouble();                             // 20261005 ZJH 清晰度阈值
    t.bSortEnable = m.value(QStringLiteral("sortEnable")).toBool();                             // 20261005 ZJH 排序开关
    const QString strMethod = m.value(QStringLiteral("sortMethod")).toString();                 // 20261005 ZJH 排序方法原文
    // 20261005 ZJH 方法四选一（认不出按仅 X）
    t.sortMethod = strMethod == QLatin1String("y") ? BvSortMethod::YOnly
                 : strMethod == QLatin1String("xy") ? BvSortMethod::XThenY
                 : strMethod == QLatin1String("yx") ? BvSortMethod::YThenX : BvSortMethod::XOnly;
    t.sortOrderX = m.value(QStringLiteral("sortOrderX")).toString() == QLatin1String("asc") ? BvSortOrder::Ascending : BvSortOrder::Descending;   // 20261005 ZJH X 序
    t.sortOrderY = m.value(QStringLiteral("sortOrderY")).toString() == QLatin1String("asc") ? BvSortOrder::Ascending : BvSortOrder::Descending;   // 20261005 ZJH Y 序
    t.dSortGap = m.value(QStringLiteral("sortGap")).toDouble();                                 // 20261005 ZJH 容差
    // ---- 20261007 ZJH P2-4a 工具类型与精定位配置：缺键（P2-4a 之前的参数）按 101；精定位文本逐项校验，坏了点名拒绝 ----
    const QString strTool = m.value(QStringLiteral("toolType")).toString().trimmed();           // 20261007 ZJH 工具类型原文
    if (!strTool.isEmpty() && !toolTypeFromText(strTool, &t.nToolType)) {   // 20261007 ZJH 写了但认不出
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "工具类型认不出：%1（只收 101 / 102 / 103 / 104 / 105 / 302）").arg(strTool);   // 20261007 ZJH 点名
        return false;                                                                           // 20261007 ZJH 拒绝
    }
    t.strFine = m.value(QStringLiteral("fine")).toString().trimmed();                           // 20261007 ZJH 精定位配置原文
    // 20261007 ZJH 解析并校验（101 不看文本，给空指针）
    if (!parseFineText(t.nToolType, t.strFine, &t.pFine, pErr)) return false;
    // ---- 20261005 ZJH 跨键校验（单键范围交给规格的 varMin/varMax 钳位；这里只拦组合不合法的）----
    // 20261005 ZJH 训练角：BV 界面「low>high → ±5」；Quartz 不静默改，直接拒绝并点名（F4：导入越界旧值要提示）
    if (t.dTrainAngleLow > t.dTrainAngleHigh) {
        // 20261031 ZJH 写出两个角的原值，便于对照导入的旧配置
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "训练角下限 %1° 大于上限 %2°").arg(t.dTrainAngleLow).arg(t.dTrainAngleHigh);
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    // 20261005 ZJH 几何搜索角同理
    if (t.dSearchAngleLow > t.dSearchAngleHigh) {
        // 20261031 ZJH 写出搜索角上下限的原值
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "搜索角下限 %1° 大于上限 %2°").arg(t.dSearchAngleLow).arg(t.dSearchAngleHigh);
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    // 20261005 ZJH 缩放下限不能大于上限
    if (t.dSizeLow > t.dSizeHigh) {
        // 20261031 ZJH 写出缩放上下限的原值
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "缩放下限 %1 大于上限 %2").arg(t.dSizeLow).arg(t.dSizeHigh);
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    // 20261005 ZJH 区域方式的训练框至少 4×4 像素（再小 HALCON 建不起相关模板，提前说清）
    if (t.mode == BvRoughMode::Region && (pixelize(t.patternRect).width() < 4 || pixelize(t.patternRect).height() < 4)) {
        // 20261031 ZJH 写出像素化之后的宽高，即 HALCON 实际建模用的框
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "区域训练框太小（%1×%2）：至少 4×4 像素")
                              .arg(pixelize(t.patternRect).width()).arg(pixelize(t.patternRect).height());
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    // 20261005 ZJH 几何方式的仿射框两个全长都要 ≥ 4
    if (t.mode == BvRoughMode::Geometry && (t.quickRect.dXLength < 4.0 || t.quickRect.dYLength < 4.0)) {
        // 20261031 ZJH 写出两个全长，保留一位小数
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "几何训练框太小（%1×%2）：至少 4×4 像素")
                              .arg(t.quickRect.dXLength, 0, 'f', 1).arg(t.quickRect.dYLength, 0, 'f', 1);
        return false;                                                                           // 20261005 ZJH 拒绝
    }
    *pOut = t;                                                                                  // 20261005 ZJH 全部通过才交出
    return true;                                                                                // 20261005 ZJH 成功
}

// 20261006 ZJH P1-7 候补 1..4 → JSON 数组（第 k 项是候补 k+1：有就是整份模板参数对象，没有是 null——位置即候补号，不能挤掉空位）。
// 顶层的 candidates 参数（文本）与「品种模板」里每个品种的 candidates（数组）共用这一份写法
inline QJsonArray candidatesToJson(const QVector<BvRoughTemplate>& vecTemplates, const QVector<bool>& vecPresent) {
    QJsonArray arr;                                                                             // 20261005 ZJH 候补 1..4
    // 20261005 ZJH 逐个候补：有就写对象，没有写 null
    for (int j = 1; j < kBvCandidateCount; ++j) {
        const bool bHave = j < vecTemplates.size() && j < vecPresent.size() && vecPresent[j];   // 20261005 ZJH 这个槽有没有模板
        if (bHave) arr.append(QJsonObject::fromVariantMap(templateToParams(vecTemplates[j])));   // 20261005 ZJH 有：整份参数
        else arr.append(QJsonValue());                                                          // 20261005 ZJH 没有：null 占位
    }
    return arr;                                                                                 // 20261006 ZJH 交回
}

// 20261006 ZJH P1-7 一个品种的模板集（0..4，缺的槽给空）→「品种模板」（参数 products）里的一项：
// 模板 0 的模板级键铺平 + "candidates"（JSON 数组，同 candidatesToJson）。模板 0 恒写（没有的槽按缺省模板、没有训练图 = 运行时报未训练）
inline QJsonObject templateSetToJson(const QVector<BvRoughTemplate>& vecTemplates, const QVector<bool>& vecPresent) {
    const bool bHave0 = !vecTemplates.isEmpty() && !vecPresent.isEmpty() && vecPresent.first();   // 20261006 ZJH 模板 0 有没有
    QJsonObject o = QJsonObject::fromVariantMap(templateToParams(bHave0 ? vecTemplates.first() : BvRoughTemplate()));   // 20261006 ZJH 模板 0 铺平
    o.insert(QStringLiteral("candidates"), candidatesToJson(vecTemplates, vecPresent));      // 20261006 ZJH 候补 1..4
    return o;                                                                                   // 20261006 ZJH 交回
}

// 20261006 ZJH P1-7 品种下标 → 模板集（templateSetToJson 的结果）的整份「品种模板」参数文本（紧凑 JSON 对象，键 = 品种下标的十进制）。
// 20261007 ZJH P2 收口 m4：转给 abi 的唯一实现（界面写回、插件解析同一份；空表写空串 = 不分品种）
inline QString productsToParamText(const QMap<int, QJsonObject>& mapSets) {
    return abi::bvproducts::toText(mapSets);                                                    // 20261007 ZJH 唯一实现
}

// 20261005 ZJH 一组模板（0..4，缺的槽给空）→ 完整的节点参数：模板 0 铺在顶层，候补 1..4 写进 candidates（JSON 数组，缺的为 null）。
// BV 导入（P1-5b）与用例都走它；nCandidate 是运行时选第几个（缺省 0）
inline QVariantMap templatesToNodeParams(const QVector<BvRoughTemplate>& vecTemplates, const QVector<bool>& vecPresent, int nCandidate = 0) {
    QVariantMap m = vecTemplates.isEmpty() ? templateToParams(BvRoughTemplate()) : templateToParams(vecTemplates.first());   // 20261005 ZJH 模板 0 铺顶层
    const QJsonArray arr = candidatesToJson(vecTemplates, vecPresent);                        // 20261006 ZJH 候补 1..4（与品种模板同一写法）
    m.insert(QStringLiteral("candidates"), QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));   // 20261005 ZJH 紧凑 JSON 文本
    m.insert(QStringLiteral("candidate"), nCandidate);                                          // 20261005 ZJH 运行时选的下标
    return m;                                                                                   // 20261005 ZJH 交回
}

// ============================================================================
// 20261005 ZJH 六、读 BV 的 Model.xml（S-TL-03：按名查找、与顺序无关；BV 认为必需的键缺失即报加载失败并点名）
// ============================================================================

// 20261005 ZJH 极简 XML 树：只要元素名、文本、子元素（Model.xml 没有属性、没有混排文本）
struct BvXmlNode {
    QString            strName;   // 20261005 ZJH 元素名
    QString            strText;   // 20261005 ZJH 去首尾空白的文本
    QVector<BvXmlNode> vecKids;   // 20261005 ZJH 子元素（文档顺序）
    // 20261005 ZJH 按名找第一个子元素（C-01：按名查找、与顺序无关；同名兄弟取第一个，BV 闭源行为见 QF-07）
    const BvXmlNode* child(const QString& strChild) const {
        for (const BvXmlNode& k : vecKids) {                  // 20261005 ZJH 逐个子元素
            if (k.strName == strChild) return &k;             // 20261005 ZJH 找到
        }
        return nullptr;                                       // 20261005 ZJH 没有
    }
};

// 20261005 ZJH 解析整份 XML 成树；失败返回假（XML 语法错、没有根元素）
inline bool parseXmlTree(const QByteArray& baXml, BvXmlNode* pRoot, QString* pErr) {
    QXmlStreamReader xml(baXml);              // 20261005 ZJH 流式读（UTF-8 声明 / 无声明 / CRLF 都认）
    QVector<BvXmlNode> vecStack;              // 20261005 ZJH 打开中的元素栈
    bool bHaveRoot = false;                   // 20261005 ZJH 根元素是否已收齐
    // 20261005 ZJH 逐个记号读到底。用 if 链不用 switch：TokenType 枚举项多，switch 漏项会触发 /w44062
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType tok = xml.readNext();   // 20261005 ZJH 下一个记号
        if (tok == QXmlStreamReader::StartElement) {               // 20261031 ZJH 开始标签：新建一个元素压栈
            BvXmlNode n;                                           // 20261005 ZJH 新元素
            n.strName = xml.name().toString();                     // 20261005 ZJH 元素名
            vecStack.push_back(n);                                 // 20261005 ZJH 入栈
        } else if (tok == QXmlStreamReader::Characters) {          // 20261031 ZJH 文本记号：累加到当前打开的元素
            if (!vecStack.isEmpty()) vecStack.last().strText += xml.text().toString();   // 20261005 ZJH 文本累加到栈顶元素
        } else if (tok == QXmlStreamReader::EndElement) {          // 20261031 ZJH 结束标签：出栈，作根或挂到父元素下
            if (vecStack.isEmpty()) break;                         // 20261005 ZJH 不配对（语法错会在下面报）
            BvXmlNode n = vecStack.takeLast();                     // 20261005 ZJH 出栈
            n.strText = n.strText.trimmed();                       // 20261005 ZJH 去首尾空白
            // 20261005 ZJH 栈空 = 这是根；否则挂到父元素下
            if (vecStack.isEmpty()) {
                *pRoot = n;                                        // 20261005 ZJH 根
                bHaveRoot = true;                                  // 20261005 ZJH 收齐
            } else {  // 20261031 ZJH 栈里还有父元素
                vecStack.last().vecKids.push_back(n);              // 20261005 ZJH 挂到父元素
            }
        }
    }
    // 20261005 ZJH XML 语法错：带行号报出来
    if (xml.hasError()) {
        // 20261031 ZJH 带行号与解析器给的原因报出语法错
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "Model.xml 语法错（第 %1 行）：%2").arg(xml.lineNumber()).arg(xml.errorString());
        return false;                                              // 20261005 ZJH 失败
    }
    // 20261005 ZJH 没有任何元素
    if (!bHaveRoot) {
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "Model.xml 没有根元素");  // 20261031 ZJH 空文档同样按失败报出
        return false;                                              // 20261005 ZJH 失败
    }
    return true;                                                   // 20261005 ZJH 成功
}

// 20261005 ZJH 读 Model.xml 时一并带出的、不进节点参数的信息（导入报告用）
struct BvModelXmlInfo {
    int    nToolType = 0;        // 20261005 ZJH 工具类型
    int    nCamWidth = 0;        // 20261005 ZJH CamParam 宽
    int    nCamHeight = 0;       // 20261005 ZJH CamParam 高
    double dBvSharpness = 0.0;   // 20261005 ZJH BV 训练清晰度（scImageSharpness 口径，Quartz 自写清晰度不能直接比，只存档）
};

// 20261005 ZJH 逐键读取器：缺键 / 非数值 / 越界一律记一条（带 Config/… 路径），读完一次性报全——
// 不在第一处就停：现场一份坏模板往往不止一处问题，一次列全省得来回改
class BvXmlReader {
public:
    QStringList lstErr;   // 20261005 ZJH 攒下的错误
    // 20261005 ZJH 必需子元素；缺了记「缺键」
    const BvXmlNode* need(const BvXmlNode* pParent, const char* szName, const QString& strPath) {
        if (!pParent) return nullptr;                                          // 20261005 ZJH 父元素已缺（上一级已经记过）
        const BvXmlNode* p = pParent->child(QLatin1String(szName));            // 20261005 ZJH 按名找
        if (!p) lstErr << QCoreApplication::translate("BvRoughModel", "缺键 %1/%2").arg(strPath, QLatin1String(szName));   // 20261005 ZJH 点名
        return p;                                                              // 20261005 ZJH 可能为空
    }
    // 20261005 ZJH 必需的浮点键（BV 用 _tcstod；Quartz 严格：非数值即报错，不静默得 0）
    double real(const BvXmlNode* pParent, const char* szName, const QString& strPath) {
        const BvXmlNode* p = need(pParent, szName, strPath);                   // 20261005 ZJH 找元素
        if (!p) return 0.0;                                                    // 20261005 ZJH 缺键已记
        bool bOk = false;                                                      // 20261005 ZJH 解析成功标志
        const double d = p->strText.toDouble(&bOk);                            // 20261005 ZJH 解析
        // 20261005 ZJH 不是数，或是 NaN / Inf：都不收
        if (!bOk || !std::isfinite(d)) {
            // 20261031 ZJH 点名键路径与原文，攒进错误表、不在第一处就停
            lstErr << QCoreApplication::translate("BvRoughModel", "%1/%2 不是有限数值：「%3」").arg(strPath, QLatin1String(szName), p->strText);
            return 0.0;                                                        // 20261005 ZJH 记过错
        }
        return d;                                                              // 20261005 ZJH 交回数值
    }
    // 20261005 ZJH 必需的整数键（BV 用 _ttoi / _ttol：「1.0」读成 1；这里先按整数读，不行再按浮点截断）
    int integer(const BvXmlNode* pParent, const char* szName, const QString& strPath) {
        const BvXmlNode* p = need(pParent, szName, strPath);                   // 20261005 ZJH 找元素
        if (!p) return 0;                                                      // 20261005 ZJH 缺键已记
        bool bOk = false;                                                      // 20261005 ZJH 解析成功标志
        const int n = p->strText.toInt(&bOk);                                  // 20261005 ZJH 按整数读
        if (bOk) return n;                                                     // 20261005 ZJH 是整数
        const double d = p->strText.toDouble(&bOk);                            // 20261005 ZJH 再按浮点读
        // 20261005 ZJH 浮点也不是、或超出 int：报错
        if (!bOk || !std::isfinite(d) || d > 2147483647.0 || d < -2147483648.0) {
            // 20261031 ZJH 点名键路径与原文，攒进错误表
            lstErr << QCoreApplication::translate("BvRoughModel", "%1/%2 不是整数：「%3」").arg(strPath, QLatin1String(szName), p->strText);
            return 0;                                                          // 20261005 ZJH 记过错
        }
        return static_cast<int>(d);                                            // 20261005 ZJH 截断（与 _ttoi 同向）
    }
    // 20261005 ZJH 范围检查：越界记「BV 配置值越界」（不静默钳位，F4 / D-022 同口径）
    void range(double dValue, double dMin, double dMax, const QString& strKey) {
        if (dValue < dMin || dValue > dMax)  // 20261031 ZJH 超出闭区间才记一条，界内不作声
            lstErr << QCoreApplication::translate("BvRoughModel", "BV 配置值越界：%1 = %2，应在 [%3, %4]").arg(strKey).arg(dValue).arg(dMin).arg(dMax);
    }
};

// 20261007 ZJH P2-4a 读 102 / 103 / 104 / 105 / 302 的精定位段（找线 / 找圆 / 各工具的输出与检测参数）进 *pT（strFine 与 pFine），
// 缺键 / 非数值 / 越界一律记进 rd.lstErr（与粗定位段一起报）。定义在 BvFineModel.h（本头文件末尾包含它）
inline void parseFineSections(const BvXmlNode& root, int nToolType, BvXmlReader& rd, BvRoughTemplate* pT, QStringList* pNotes);

// 20261007 ZJH P2-4a 评审 A5：这份模板在 BV 里加载时还必须读得成的检查模型文件名（105 检查工具开着且方式几何 → "Model1.ptq"、
// 区域 → "Model1.pts"；其余 / 方式「无」→ 空 = 不要）。定义在 BvFineModel.h（本头文件末尾包含它）
inline QString requiredCheckModelFile(const BvRoughTemplate& t);

// 20261005 ZJH 解析一份 101 的 Model.xml（字节）→ 模板（不含训练图路径）。键表与必需性照 BaseRoughSearchTool.cpp:14-655、2704-2824：
// 除 SearchGuiParam（空元素）外每个键都必需。ToolType 107 拒绝（QZ-05），其余非 101 也拒绝（本节点只复刻 101）；
// MaskEnable=1 拒绝（Mask.bmp 的掩模语义未核实、现场无样例，差异登记表 D-066）。pNotes 收「照导但要告知」的事项
// 20261007 ZJH P2-4a 推广到 102 / 103 / 104 / 105 / 302：粗定位段的键与 101 相同，只是没有第二参考点（SecondModelPoint / SecondModelX/Y）
// 与固定点模式（FixedPosMode / FixedPosMode2）；SearchGuiParam 不再是空元素；各工具自己的段由 parseFineSections 读（键表照
// BaseRoughLineSearchTool.cpp:16-1073、BaseRoughCornerSearchTool.cpp:16-1400、BaseRoughCircleSearchTool.cpp:15-1140、
// BaseRoughRectSearchTool.cpp:15-1593、BaseRoughCornerCircleSearchTool.cpp:16-1505）。301 / 106 / 201 / 202 / 401 / 501 / 502 仍拒绝（P3 以后）
inline bool parseModelXml(const QByteArray& baXml, BvRoughTemplate* pOut, BvModelXmlInfo* pInfo, QStringList* pNotes, QString* pErr) {
    BvXmlNode root;                                                            // 20261005 ZJH 整棵树
    if (!parseXmlTree(baXml, &root, pErr)) return false;                       // 20261005 ZJH XML 本身坏了
    // 20261005 ZJH 根必须是 Config
    if (root.strName != QLatin1String("Config")) {
        // 20261031 ZJH 报出实际的根元素名
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "Model.xml 的根元素是「%1」，应为 Config").arg(root.strName);
        return false;                                                          // 20261005 ZJH 失败
    }
    BvXmlReader rd;                                                            // 20261005 ZJH 逐键读取器
    BvModelXmlInfo info;                                                       // 20261005 ZJH 附带信息
    BvRoughTemplate t;                                                         // 20261005 ZJH 输出模板
    const QString strCfg = QStringLiteral("Config");                           // 20261005 ZJH 路径前缀
    info.nToolType = rd.integer(&root, "ToolType", strCfg);                    // 20261005 ZJH 工具类型
    // 20261005 ZJH 类型不对就别往下读了：键表各工具不同，读下去只会报一串无关的缺键
    // 20261007 ZJH P2-4a 支持的类型从 101 扩到 101 / 102 / 103 / 104 / 105 / 302
    if (rd.lstErr.isEmpty() && !isSupportedToolType(info.nToolType)) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才拼说明
            // 20261031 ZJH 107 单独说明是 BV 的死代码，其余类型说明支持范围
            *pErr = info.nToolType == kBvToolType107
                ? QCoreApplication::translate("BvRoughModel", "不支持的工具类型 107（二次粗定位，BV 里是死代码，QZ-05 拒绝加载）")
                : QCoreApplication::translate("BvRoughModel", "不支持的工具类型 %1：BV 粗定位节点复刻 101 / 102 / 103 / 104 / 105 / 302，"
                                                              "301 / 106 / 201 / 202 / 401 / 501 / 502 属 P3 以后").arg(info.nToolType);   // 20261007 ZJH 其余：P3 以后
        }
        return false;                                                          // 20261005 ZJH 失败
    }
    const bool b101 = info.nToolType == kBvToolType101;                        // 20261007 ZJH P2-4a 是不是 101（第二点与固定点模式只有 101 有）
    // ---- 20261005 ZJH CamParam（Base 工具必需，06 §9 裁定 8）----
    const QString strCam = strCfg + QStringLiteral("/CamParam");               // 20261005 ZJH 路径
    const BvXmlNode* pCam = rd.need(&root, "CamParam", strCfg);                // 20261005 ZJH 段
    info.nCamHeight = rd.integer(pCam, "CamHeight", strCam);                   // 20261005 ZJH 相机高
    info.nCamWidth = rd.integer(pCam, "CamWidth", strCam);                     // 20261005 ZJH 相机宽
    // ---- 20261005 ZJH TrainDataParam ----
    const QString strTd = strCfg + QStringLiteral("/TrainDataParam");          // 20261005 ZJH 路径
    const BvXmlNode* pTd = rd.need(&root, "TrainDataParam", strCfg);           // 20261005 ZJH 段
    const int nChannel = rd.integer(pTd, "ImageChannel", strTd);               // 20261005 ZJH 通道
    const int nMode = rd.integer(pTd, "BaseRoughSearchToolIndex", strTd);      // 20261005 ZJH 粗定位方式
    t.nCoarseScale = rd.integer(pTd, "CoarseScale", strTd);                    // 20261005 ZJH 最粗层
    t.nAccuracy = rd.integer(pTd, "Accuracy", strTd);                          // 20261005 ZJH 精度
    t.dTrainAngleLow = rd.real(pTd, "AngleLow", strTd);                        // 20261005 ZJH 训练角下限
    t.dTrainAngleHigh = rd.real(pTd, "AngleHigh", strTd);                      // 20261005 ZJH 训练角上限
    t.nCycleNumber = rd.integer(pTd, "CycleNumber", strTd);                    // 20261005 ZJH 对称周期
    t.dGrau = rd.real(pTd, "Grau", strTd);                                     // 20261005 ZJH 颗粒度
    t.nNoiseThre = rd.integer(pTd, "NoiseThre", strTd);                        // 20261005 ZJH 噪声阈值
    t.nLengthThre = rd.integer(pTd, "LengthThre", strTd);                      // 20261005 ZJH 链长阈值
    const int nMaskEnable = rd.integer(pTd, "MaskEnable", strTd);              // 20261005 ZJH 掩模开关
    // ---- 20261005 ZJH TrainGuiParam ----
    const QString strTg = strCfg + QStringLiteral("/TrainGuiParam");           // 20261005 ZJH 路径
    const BvXmlNode* pTg = rd.need(&root, "TrainGuiParam", strCfg);            // 20261005 ZJH 段
    const QString strPr = strTg + QStringLiteral("/PatternTrainRect");         // 20261005 ZJH 区域训练框路径
    const BvXmlNode* pPr = rd.need(pTg, "PatternTrainRect", strTg);            // 20261005 ZJH 区域训练框
    t.patternRect.dX = rd.real(pPr, "OriginX", strPr);                         // 20261005 ZJH 左
    t.patternRect.dY = rd.real(pPr, "OriginY", strPr);                         // 20261005 ZJH 上
    t.patternRect.dW = rd.real(pPr, "SizeX", strPr);                           // 20261005 ZJH 宽
    t.patternRect.dH = rd.real(pPr, "SizeY", strPr);                           // 20261005 ZJH 高
    const QString strQr = strTg + QStringLiteral("/QuickTrainAffineRect");     // 20261005 ZJH 几何训练框路径
    const BvXmlNode* pQr = rd.need(pTg, "QuickTrainAffineRect", strTg);        // 20261005 ZJH 几何训练框
    t.quickRect.dCenterX = rd.real(pQr, "CenterX", strQr);                     // 20261005 ZJH 中心 x
    t.quickRect.dCenterY = rd.real(pQr, "CenterY", strQr);                     // 20261005 ZJH 中心 y
    t.quickRect.dXLength = rd.real(pQr, "XLength", strQr);                     // 20261005 ZJH x 全长
    t.quickRect.dYLength = rd.real(pQr, "YLength", strQr);                     // 20261005 ZJH y 全长
    t.quickRect.dXRotation = rd.real(pQr, "XRotation", strQr);                 // 20261005 ZJH 旋转（弧度）
    t.quickRect.dSkew = rd.real(pQr, "Skew", strQr);                           // 20261005 ZJH 斜切（弧度）
    const QString strSr = strTg + QStringLiteral("/SearchRect");               // 20261005 ZJH 搜索框路径
    const BvXmlNode* pSr = rd.need(pTg, "SearchRect", strTg);                  // 20261005 ZJH 搜索框
    t.searchRect.dX = rd.real(pSr, "OriginX", strSr);                          // 20261005 ZJH 左
    t.searchRect.dY = rd.real(pSr, "OriginY", strSr);                          // 20261005 ZJH 上
    t.searchRect.dW = rd.real(pSr, "SizeX", strSr);                            // 20261005 ZJH 宽
    t.searchRect.dH = rd.real(pSr, "SizeY", strSr);                            // 20261005 ZJH 高
    const QString strMp = strTg + QStringLiteral("/ModelPoint");               // 20261005 ZJH 参考点路径
    const BvXmlNode* pMp = rd.need(pTg, "ModelPoint", strTg);                  // 20261005 ZJH 参考点
    const double dGuiModelX = rd.real(pMp, "CenterX", strMp);                  // 20261005 ZJH 界面参考点 x
    const double dGuiModelY = rd.real(pMp, "CenterY", strMp);                  // 20261005 ZJH 界面参考点 y
    rd.integer(pMp, "ModelPointVisible", strMp);                               // 20261005 ZJH 显示开关：必需键，读了不用
    double dGuiSecondX = 0.0;                                                  // 20261005 ZJH 界面第二点 x（20261007 ZJH 只有 101 有）
    double dGuiSecondY = 0.0;                                                  // 20261005 ZJH 界面第二点 y
    int nSecondVisible = 0;                                                    // 20261005 ZJH 第二点开关
    int nFixed = 1;                                                            // 20261005 ZJH 固定点主点模式（非 101 不读，取缺省任意点）
    int nFixed2 = 1;                                                           // 20261005 ZJH 固定点第二点模式
    // 20261007 ZJH P2-4a 第二参考点与固定点模式只在 101 的 TrainGuiParam 里（其余工具没有这几个键）
    if (b101) {
        const QString strSp = strTg + QStringLiteral("/SecondModelPoint");     // 20261005 ZJH 第二点路径
        const BvXmlNode* pSp = rd.need(pTg, "SecondModelPoint", strTg);        // 20261005 ZJH 第二点
        dGuiSecondX = rd.real(pSp, "CenterX", strSp);                          // 20261005 ZJH 界面第二点 x
        dGuiSecondY = rd.real(pSp, "CenterY", strSp);                          // 20261005 ZJH 界面第二点 y
        nSecondVisible = rd.integer(pSp, "SecondModelPointVisible", strSp);    // 20261005 ZJH 第二点开关
        nFixed = rd.integer(pTg, "FixedPosMode", strTg);                       // 20261005 ZJH 固定点主点模式
        nFixed2 = rd.integer(pTg, "FixedPosMode2", strTg);                     // 20261005 ZJH 固定点第二点模式
    }
    // ---- 20261005 ZJH SearchDataParam ----
    const QString strSd = strCfg + QStringLiteral("/SearchDataParam");         // 20261005 ZJH 路径
    const BvXmlNode* pSd = rd.need(&root, "SearchDataParam", strCfg);          // 20261005 ZJH 段
    t.nSearchNum = rd.integer(pSd, "SearchNum", strSd);                        // 20261005 ZJH 个数
    t.bSharpEnable = rd.integer(pSd, "EnableSharpScore", strSd) != 0;          // 20261005 ZJH 清晰度开关
    t.dSharpThre = rd.real(pSd, "SharpThre", strSd);                           // 20261005 ZJH 清晰度阈值
    t.dAcceptScore = rd.real(pSd, "AcceptScore", strSd);                       // 20261005 ZJH 相似度
    t.dSearchAngleLow = rd.real(pSd, "AngleLow", strSd);                       // 20261005 ZJH 几何搜索角下限
    t.dSearchAngleHigh = rd.real(pSd, "AngleHigh", strSd);                     // 20261005 ZJH 几何搜索角上限
    t.dSizeLow = rd.real(pSd, "SizeLow", strSd);                               // 20261005 ZJH 缩放下限
    t.dSizeHigh = rd.real(pSd, "SizeHigh", strSd);                             // 20261005 ZJH 缩放上限
    t.bSortEnable = rd.integer(pSd, "CoordSortEnable", strSd) != 0;            // 20261005 ZJH 排序开关
    const int nSortMethod = rd.integer(pSd, "CoordSortMethod", strSd);         // 20261005 ZJH 排序方法
    const int nSortX = rd.integer(pSd, "CoordSortOrderX", strSd);              // 20261005 ZJH X 序
    const int nSortY = rd.integer(pSd, "CoordSortOrderY", strSd);              // 20261005 ZJH Y 序
    t.dSortGap = rd.real(pSd, "CoordSortGap", strSd);                          // 20261005 ZJH 容差
    rd.need(&root, "SearchGuiParam", strCfg);                                  // 20261005 ZJH 空元素，但必须在（BaseRoughSearchTool.cpp:2797-2801）；20261007 ZJH 其余工具里装找线 / 找圆的显示参数
    // ---- 20261005 ZJH TrainResult ----
    const QString strTr = strCfg + QStringLiteral("/TrainResult");             // 20261005 ZJH 路径
    const BvXmlNode* pTr = rd.need(&root, "TrainResult", strCfg);              // 20261005 ZJH 段
    const double dResModelX = rd.real(pTr, "ModelX", strTr);                   // 20261005 ZJH 训练时的模型原点 x
    const double dResModelY = rd.real(pTr, "ModelY", strTr);                   // 20261005 ZJH 训练时的模型原点 y
    double dResSecondX = 0.0;                                                  // 20261005 ZJH 训练时存的第二点 x（20261007 ZJH 只有 101 有）
    double dResSecondY = 0.0;                                                  // 20261005 ZJH 训练时存的第二点 y
    // 20261007 ZJH P2-4a 只有 101 的 TrainResult 有第二点
    if (b101) {
        dResSecondX = rd.real(pTr, "SecondModelX", strTr);                     // 20261005 ZJH 训练时存的第二点 x
        dResSecondY = rd.real(pTr, "SecondModelY", strTr);                     // 20261005 ZJH 训练时存的第二点 y
    }
    info.dBvSharpness = rd.real(pTr, "Sharpness", strTr);                      // 20261005 ZJH BV 训练清晰度（只存档）
    // ---- 20261007 ZJH P2-4a 各工具自己的段（找线 / 找圆 / 输出模式 / 检测 / 检查模板），错误同样攒进 rd ----
    if (!b101) parseFineSections(root, info.nToolType, rd, &t, pNotes);
    // ---- 20261005 ZJH 范围与枚举（BV 界面校验不生效，现场文件可能越界：一律报出、不静默改，X-80 / F4）----
    rd.range(nChannel, 0, 3, strTd + QStringLiteral("/ImageChannel"));                    // 20261005 ZJH 通道 0..3
    rd.range(nMode, 0, 2, strTd + QStringLiteral("/BaseRoughSearchToolIndex"));           // 20261005 ZJH 方式 0..2
    rd.range(t.nCoarseScale, 1, 6, strTd + QStringLiteral("/CoarseScale"));               // 20261005 ZJH 最粗层 1..6
    // 20261005 ZJH 精度只有 1/2/4 三个值
    if (t.nAccuracy != 1 && t.nAccuracy != 2 && t.nAccuracy != 4)
        rd.lstErr << QCoreApplication::translate("BvRoughModel", "BV 配置值越界：%1 = %2，应为 1 / 2 / 4").arg(strTd + QStringLiteral("/Accuracy")).arg(t.nAccuracy);
    rd.range(t.dTrainAngleLow, -180.0, 180.0, strTd + QStringLiteral("/AngleLow"));      // 20261005 ZJH 训练角下限
    rd.range(t.dTrainAngleHigh, -180.0, 180.0, strTd + QStringLiteral("/AngleHigh"));    // 20261005 ZJH 训练角上限
    // 20261005 ZJH 训练角下限不能大于上限
    if (t.dTrainAngleLow > t.dTrainAngleHigh)
        rd.lstErr << QCoreApplication::translate("BvRoughModel", "BV 配置值越界：训练角 AngleLow %1 > AngleHigh %2").arg(t.dTrainAngleLow).arg(t.dTrainAngleHigh);
    rd.range(t.nCycleNumber, 1, 8, strTd + QStringLiteral("/CycleNumber"));               // 20261005 ZJH 周期 1..8
    rd.range(t.dGrau, 1.0, 19.0, strTd + QStringLiteral("/Grau"));                        // 20261005 ZJH 颗粒度 1..19
    rd.range(t.nNoiseThre, 1, 255, strTd + QStringLiteral("/NoiseThre"));                 // 20261005 ZJH 噪声 1..255
    rd.range(t.nLengthThre, 0, 10000, strTd + QStringLiteral("/LengthThre"));             // 20261005 ZJH 链长 ≥ 0
    // 20261007 ZJH 固定点两个模式只有 101 读了
    if (b101) {
        rd.range(nFixed, 0, 1, strTg + QStringLiteral("/FixedPosMode"));                  // 20261005 ZJH 固定点模式 0/1
        rd.range(nFixed2, 0, 1, strTg + QStringLiteral("/FixedPosMode2"));                // 20261005 ZJH 第二点模式 0/1
    }
    rd.range(t.nSearchNum, 1, 1000, strSd + QStringLiteral("/SearchNum"));                // 20261005 ZJH 个数 ≥ 1
    rd.range(t.dAcceptScore, 0.0, 1.0, strSd + QStringLiteral("/AcceptScore"));           // 20261005 ZJH 相似度 0..1
    rd.range(t.dSharpThre, 0.0, 1.0, strSd + QStringLiteral("/SharpThre"));               // 20261005 ZJH 清晰度阈值 0..1
    rd.range(t.dSearchAngleLow, -180.0, 180.0, strSd + QStringLiteral("/AngleLow"));     // 20261005 ZJH 搜索角下限
    rd.range(t.dSearchAngleHigh, -180.0, 180.0, strSd + QStringLiteral("/AngleHigh"));   // 20261005 ZJH 搜索角上限
    // 20261005 ZJH 搜索角下限不能大于上限
    if (t.dSearchAngleLow > t.dSearchAngleHigh)
        rd.lstErr << QCoreApplication::translate("BvRoughModel", "BV 配置值越界：搜索角 AngleLow %1 > AngleHigh %2").arg(t.dSearchAngleLow).arg(t.dSearchAngleHigh);
    rd.range(t.dSizeLow, 0.8, 1.2, strSd + QStringLiteral("/SizeLow"));                   // 20261005 ZJH 缩放下限 0.8..1.2
    rd.range(t.dSizeHigh, 0.8, 1.2, strSd + QStringLiteral("/SizeHigh"));                 // 20261005 ZJH 缩放上限 0.8..1.2
    // 20261005 ZJH 缩放下限不能大于上限
    if (t.dSizeLow > t.dSizeHigh)
        rd.lstErr << QCoreApplication::translate("BvRoughModel", "BV 配置值越界：缩放 SizeLow %1 > SizeHigh %2").arg(t.dSizeLow).arg(t.dSizeHigh);
    rd.range(nSortMethod, 0, 3, strSd + QStringLiteral("/CoordSortMethod"));              // 20261005 ZJH 排序方法 0..3
    rd.range(nSortX, 0, 1, strSd + QStringLiteral("/CoordSortOrderX"));                   // 20261005 ZJH X 序 0/1
    rd.range(nSortY, 0, 1, strSd + QStringLiteral("/CoordSortOrderY"));                   // 20261005 ZJH Y 序 0/1
    rd.range(t.dSortGap, 0.0, 100000.0, strSd + QStringLiteral("/CoordSortGap"));         // 20261005 ZJH 容差 ≥ 0
    // 20261005 ZJH 掩模模板：Mask.bmp 的取值语义（哪一值算「不参与」）未核实、现场无样例——拒绝而不是猜（D-066）
    if (nMaskEnable != 0)
        rd.lstErr << QCoreApplication::translate("BvRoughModel", "掩模模板（MaskEnable=1）暂不支持导入：Mask.bmp 的取值语义待现场样例核实（QF-08）");
    // 20261005 ZJH 有任何一条错误：一次全部报出
    if (!rd.lstErr.isEmpty()) {
        if (pErr) *pErr = rd.lstErr.join(QCoreApplication::translate("BvRoughModel", "；"));  // 20261031 ZJH 各条错误连成一条说明交给调用方
        return false;                                                          // 20261005 ZJH 加载失败
    }
    // ---- 20261005 ZJH 全部合法：枚举落位 ----
    t.channel = static_cast<BvImageChannel>(nChannel);                         // 20261005 ZJH 通道
    t.mode = static_cast<BvRoughMode>(nMode);                                  // 20261005 ZJH 方式
    t.fixedPosMode = static_cast<BvFixedPosMode>(nFixed);                      // 20261005 ZJH 主点模式
    t.fixedPosMode2 = static_cast<BvFixedPosMode>(nFixed2);                    // 20261005 ZJH 第二点模式
    t.sortMethod = static_cast<BvSortMethod>(nSortMethod);                     // 20261005 ZJH 排序方法
    t.sortOrderX = static_cast<BvSortOrder>(nSortX);                           // 20261005 ZJH X 序
    t.sortOrderY = static_cast<BvSortOrder>(nSortY);                           // 20261005 ZJH Y 序
    // ---- 20261005 ZJH 参考点与第二点取「运行态实际用的那一份」----
    // 20261005 ZJH 几何 / 区域的搜索用的是训练结果 ModelX/Y（= GetPatternOrigin = 训练时的 ModelPoint）与 SecondModelX/Y（训练时存的界面第二点，
    // BaseRoughSearchTool.cpp:1735-1738、2303-2309）；固定点用的是正式界面参数 ModelPoint 与 SecondModelPoint（:2395-2396、:2418-2419）
    t.bModelPointCustom = true;                                                // 20261005 ZJH 导入一律用指定点
    if (t.mode == BvRoughMode::Fixed) {  // 20261031 ZJH 固定点方式：取正式界面参数
        t.dModelX = dGuiModelX; t.dModelY = dGuiModelY;                        // 20261005 ZJH 固定点：界面参考点
        t.dSecondX = dGuiSecondX; t.dSecondY = dGuiSecondY;                    // 20261005 ZJH 固定点：界面第二点
    } else {  // 20261031 ZJH 几何 / 区域方式：取训练结果里存的点
        t.dModelX = dResModelX; t.dModelY = dResModelY;                        // 20261005 ZJH 匹配：训练结果原点
        t.dSecondX = dResSecondX; t.dSecondY = dResSecondY;                    // 20261005 ZJH 匹配：训练时存的第二点
    }
    t.bSecondVisible = b101 && nSecondVisible != 0;                            // 20261005 ZJH 第二点开关（正式界面参数；20261007 ZJH 只有 101 有第二点）
    t.nToolType = info.nToolType;                                              // 20261007 ZJH P2-4a 工具类型（精定位段已由 parseFineSections 填好）
    // 20261005 ZJH 界面点与训练结果不一致 = 拖过点却没重训：BV 运行用训练结果，照导并提示
    if (pNotes && t.mode != BvRoughMode::Fixed
        && (std::abs(dGuiModelX - dResModelX) > 1e-6 || std::abs(dGuiModelY - dResModelY) > 1e-6
            || std::abs(dGuiSecondX - dResSecondX) > 1e-6 || std::abs(dGuiSecondY - dResSecondY) > 1e-6)) {
        // 20261031 ZJH 照导，但提示运行时按训练结果取点
        *pNotes << QCoreApplication::translate("BvRoughModel", "界面参考点 / 第二点与训练结果不一致（拖过点没重训）：按 BV 运行态取训练结果的值");
    }
    // 20261005 ZJH 搜索框恰好是整幅相机图 = 整幅搜索（界面上不必画框）；否则只在框内搜索
    t.bSearchFull = std::abs(t.searchRect.dX) < 1e-9 && std::abs(t.searchRect.dY) < 1e-9
                    && std::abs(t.searchRect.dW - info.nCamWidth) < 1e-9 && std::abs(t.searchRect.dH - info.nCamHeight) < 1e-9;
    // 20261005 ZJH 需要告知的近似处（不阻止导入）
    if (pNotes) {
        if (t.mode == BvRoughMode::Geometry)  // 20261031 ZJH 几何方式：提示这是近似实现
            *pNotes << QCoreApplication::translate("BvRoughModel", "几何定位按 HALCON 形状模型近似实现（Grau / NoiseThre / LengthThre 近似映射），须用现场图回归（S-TL-14）");
        if (t.mode == BvRoughMode::Geometry && std::abs(t.quickRect.dSkew) > 1e-9)  // 20261031 ZJH 几何训练框带斜切：提示按 0 近似
            *pNotes << QCoreApplication::translate("BvRoughModel", "几何训练框斜切 %1 rad 按 0 近似").arg(t.quickRect.dSkew);
        if (t.mode == BvRoughMode::Region && t.nCycleNumber != 1)                   // 20261031 ZJH 区域方式且对称周期不是 1：提示按结果角折叠近似
            *pNotes << QCoreApplication::translate("BvRoughModel", "区域旋转对称周期 %1：按结果角折叠近似（HALCON 无对应项）").arg(t.nCycleNumber);
        if (t.bSharpEnable)  // 20261031 ZJH 开了清晰度复核：提示比值阈值要按现场图重标
            *pNotes << QCoreApplication::translate("BvRoughModel", "清晰度复核已开：Quartz 自写清晰度量（Sobel 均值），比值阈值 %1 须按现场图重标（QZ-10）").arg(t.dSharpThre);
    }
    *pOut = t;                                                                 // 20261005 ZJH 交出模板
    if (pInfo) *pInfo = info;                                                  // 20261005 ZJH 交出附带信息
    return true;                                                               // 20261005 ZJH 成功
}

// 20261005 ZJH 读一个 BV 模板目录（…\Pos{i}_M{j}\）：Model.xml + Model.bmp（整幅训练图）。Model.pts / Model.ptq 丢弃——
// 那是 sv 库私有格式，Quartz 用 Model.bmp + XML 里的训练框、参考点、训练参数在 HALCON 重训（S-TL-04、06-A6）。
// 20261007 ZJH P2-4a 评审 A5：105 检查工具开着时照 BV 要求 Model1.ptq / Model1.pts 在（不读内容，缺了整份模板不可用，D-181）。
// 训练图路径填 Model.bmp 的绝对路径；导入方若要把图拷进配方目录，拷完改 strRefImage 即可
inline bool loadModelDir(const QString& strDir, BvRoughTemplate* pOut, BvModelXmlInfo* pInfo, QStringList* pNotes, QString* pErr) {
    const QDir dir(strDir);                                                    // 20261005 ZJH 模板目录
    // 20261005 ZJH 目录不存在（BV GetSearchToolTypeFromFile 同样返回 −1）
    if (!dir.exists()) {
        // 20261031 ZJH 点名不存在的目录，按本机分隔符写
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "模板目录不存在：%1").arg(QDir::toNativeSeparators(strDir));
        return false;                                                          // 20261005 ZJH 失败
    }
    QFile fXml(dir.filePath(QStringLiteral("Model.xml")));                     // 20261005 ZJH Model.xml
    // 20261005 ZJH 读不了
    if (!fXml.open(QIODevice::ReadOnly)) {
        // 20261031 ZJH 点名打不开的 Model.xml
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "读不了 Model.xml：%1").arg(QDir::toNativeSeparators(fXml.fileName()));
        return false;                                                          // 20261005 ZJH 失败
    }
    const QString strBmp = dir.filePath(QStringLiteral("Model.bmp"));          // 20261005 ZJH 训练图
    // 20261005 ZJH Model.bmp 必需（BaseRoughSearchTool.cpp:2831-2840：读不到即加载失败，固定点也要）
    if (!QFileInfo::exists(strBmp)) {
        // 20261031 ZJH 点名缺的 Model.bmp
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "缺 Model.bmp：%1").arg(QDir::toNativeSeparators(strBmp));
        return false;                                                          // 20261005 ZJH 失败
    }
    BvRoughTemplate t;                                                         // 20261005 ZJH 输出模板
    QString strErr;                                                            // 20261005 ZJH 解析错误
    // 20261005 ZJH 解析 XML，错误前面带上文件名
    if (!parseModelXml(fXml.readAll(), &t, pInfo, pNotes, &strErr)) {
        // 20261031 ZJH 文件名在前、解析失败的原因在后
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "%1：%2").arg(QDir::toNativeSeparators(fXml.fileName()), strErr);
        return false;                                                          // 20261005 ZJH 失败
    }
    // 20261007 ZJH P2-4a 评审 A5：105 检查工具开着时 BV 的 LoadModelFromFile 还要读 Model1.ptq（几何）/ Model1.pts（区域），读不成整份模板加载失败
    //（BaseRoughRectSearchTool.cpp:9236-9265，检查训练标志只在这里置真）。内容是 sv 私有格式，Quartz 不读——检查模型照样由 Model.bmp 重训
    //（BV 训检查模型用的也是这张训练图，没有 Model1.bmp，同文件 3382 / 3530 行）；这里只照 BV 要求它在，缺了按不可用、点名（差异登记表 D-181）
    const QString strCheckFile = requiredCheckModelFile(t);                    // 20261007 ZJH 要不要检查模型文件
    // 20261031 ZJH 要检查模型文件却不在：整份模板按不可用拒绝
    if (!strCheckFile.isEmpty() && !QFileInfo::exists(dir.filePath(strCheckFile))) {
        // 20261031 ZJH 拼出缺哪个文件、它应在的完整路径
        if (pErr) *pErr = QCoreApplication::translate("BvRoughModel", "105 检查工具开着而缺 %1（BV 加载此模板会失败）：%2")
                              .arg(strCheckFile, QDir::toNativeSeparators(dir.filePath(strCheckFile)));   // 20261007 ZJH 点名文件
        return false;                                                          // 20261007 ZJH 失败
    }
    t.strRefImage = QFileInfo(strBmp).absoluteFilePath();                      // 20261005 ZJH 训练图 = Model.bmp
    // 20261005 ZJH 记一条「已重训」的来由（S-TL-04：导入时记录已重训）
    if (pNotes) *pNotes << QCoreApplication::translate("BvRoughModel", "Model.pts / Model.ptq 不导入，由 Model.bmp 在 HALCON 重训");
    *pOut = t;                                                                 // 20261005 ZJH 交出
    return true;                                                               // 20261005 ZJH 成功
}

}   // namespace quartz::tools::bv

// 20261007 ZJH P2-4a 精定位段（102 / 103 / 104 / 105 / 302）的配置模型、JSON 互转、校验、辅助点能力、错误文本与 Model.xml 读取。
// 放在本头文件**末尾**包含：上面的 templateFromParams / parseModelXml 先声明后调用 parseFineText / parseFineSections，
// 定义在它里面——凡包含本头文件的编译单元都会拿到定义；它自己也先包含本头文件（#pragma once 保证两种包含顺序都只展开一次）
#include "BvFineModel.h"
