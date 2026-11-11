#include "CalibTable.h"
#include "PathExpand.h"
#include <QCryptographicHash>   // 20261111 ZJH P2：内参指纹（SHA-1）
#include <QDateTime>             // 20261111 ZJH P2：各层「做的时间」
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QHash>
#include <QStringList>
#include <algorithm>
#include <initializer_list>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

const double kNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 换算失败时交出的占位值
// 20260913 ZJH HALCON 的世界坐标本位是**米**（标定板描述文件 .descr/.cpd 里的坐标就是米），
// 本项目的标定文件与 ICalibView 一律 mm，所以要换算。
//
// **HALCON 偏差，第一版在这里栽过**：image_points_to_world_plane 的 Scale 参数不是「乘上去的因子」，
// 而是**目标单位有多少米**——文档给的建议值是 'm'=1.0、'cm'=0.01、'mm'=0.001、'microns'=1e-6。
// 要毫米就得传 0.001；传 1000 不会报错，只会让结果小 1e6 倍，然后一路静默地错下去
//（症状是 worldMmToPixel 把每个点都投到主点上，且"精确 vs 一阶近似"的差值小得像零）。
constexpr double kMeterPerMm = 0.001;      // 1 mm = 0.001 m，直接就是 Scale 参数要的那个数
constexpr double kUmPerMm    = 1000.0;     // 20261031 ZJH 1 mm 等于 1000 µm
// 20260913 ZJH 雅可比中心差分的步长。取 0.5 px 而不是 1 px：畸变在视场边缘变化快，步长小一点更贴近
// 「这一点上」的局部尺度；再小就开始被 double 的相减抵消吃掉有效位（世界坐标是 1e-1 量级的 mm）
constexpr double kJacStepPx = 0.5;
// 20260913 ZJH 投影变换的齐次分量下限：低于它说明该像素点被映到了无穷远（相机平面与世界平面接近平行于视线），
// 这时没有有限的世界坐标，必须报失败而不是除出一个巨大的假数
constexpr double kHomogeneousEps = 1e-12;

// 20261031 ZJH 数值数组转成 JSON 数组
QJsonArray vecToJsonArray(const QVector<double>& vec) {
    QJsonArray arr;  // 20261031 ZJH 结果
    for (double d : vec) arr.push_back(d);  // 20261031 ZJH 逐个数加进数组
    return arr;      // 20261031 ZJH 返回 JSON 数组
}

// 20260913 ZJH JSON 数组 → QVector<double>。非数值元素一律当 0 而不是跳过：跳过会让数组**变短**，
// 于是「camPar 长度不对」这个错被改写成「camPar 里某个数是 0」，后者查起来难得多
QVector<double> jsonArrayToVec(const QJsonValue& val) {
    QVector<double> vec;  // 20261031 ZJH 结果
    const QJsonArray arr = val.toArray();  // 20261031 ZJH 取出 JSON 数组
    vec.reserve(arr.size());               // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
    for (const QJsonValue& v : arr) vec.push_back(v.toDouble(0.0));  // 20261031 ZJH 非数值元素当 0
    return vec;  // 20261031 ZJH 返回数值数组
}

// 20261031 ZJH 数组里是否全是有限数
bool allFinite(const QVector<double>& vec) {
    for (double d : vec) {  // 20261031 ZJH 逐个看
        if (!std::isfinite(d)) return false;  // 20261031 ZJH 有 NaN 或无穷就不合格
    }
    return true;            // 20261031 ZJH 全是有限数
}

// 20260913 ZJH 6 元仿射 tuple → HHomMat2D。HALCON 的 hom_mat2d 是行优先的 2×3：
//   [a b tx c d ty]  ⇒  Qx = a·Px + b·Py + tx；Qy = c·Px + d·Py + ty
HHomMat2D makeAffine(double a, double b, double tx, double c, double d, double ty) {
    const double arr[6] = {a, b, tx, c, d, ty};  // 20261031 ZJH 按行优先排成 6 元
    return HHomMat2D(HTuple(arr, 6));            // 20261031 ZJH 用 6 元构造仿射矩阵
}

}   // namespace

// ============================================================================
// HTuple ↔ QVector<double>（CalibTable 与 CalibSolver 共用，声明在头文件里）
// ============================================================================

// 20261031 ZJH HTuple 转成数值数组，转换失败给空表
QVector<double> calibTupleToVec(const HTuple& tup) {
    QVector<double> vec;  // 20261031 ZJH 结果
    try {                 // 20261031 ZJH HALCON 转换可能抛异常
        // 20260913 ZJH 必须先 TupleReal()：位姿 tuple 的第 7 元是**整数**表示码，混合类型的 tuple
        // 直接 DArr() 拿不到 double 数组；TupleReal() 把整数一并转成 double，之后取内部指针才安全
        const HTuple tupReal = tup.TupleReal();
        const Hlong nLen = tupReal.Length();             // 20261031 ZJH 元素个数
        if (nLen <= 0) return vec;                       // 空 tuple：返回空表，不是错误
        vec.reserve(static_cast<int>(nLen));             // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
        const double* pArr = tupReal.DArr();             // 20261031 ZJH 内部 double 数组指针
        if (!pArr) return vec;                           // 防御：拿不到内部指针就当空
        for (Hlong i = 0; i < nLen; ++i) vec.push_back(pArr[i]);  // 20261031 ZJH 逐个拷出
    } catch (HException&) {  // 20261031 ZJH HALCON 抛了异常
        vec.clear();                                     // 转换失败宁可给空表，也不给半截数据
    }
    return vec;  // 20261031 ZJH 返回数值数组
}

// 20261031 ZJH 数值数组转成 HTuple
HTuple calibVecToTuple(const QVector<double>& vec) {
    // 20260913 ZJH 空表要单独分支：HTuple(nullptr, 0) 不是合法用法
    if (vec.isEmpty()) return HTuple();
    return HTuple(vec.constData(), static_cast<Hlong>(vec.size()));  // 20261031 ZJH 用内部数组与长度构造
}

// ============================================================================
// 模式枚举与镜头型号表
// ============================================================================

// 20261031 ZJH 模式枚举转成文件里的字符串
QString calibModeToString(CalibMode mode) {
    switch (mode) {  // 20261031 ZJH 按模式分派
        case CalibMode::Scale:  return QStringLiteral("scale");  // 20261031 ZJH 比例
        case CalibMode::NPoint: return QStringLiteral("nPoint");  // 20261031 ZJH 九点
        case CalibMode::Plate:  return QStringLiteral("plate");   // 20261031 ZJH 标定板
        case CalibMode::None:   break;  // 20261031 ZJH 没有标定：落到下面的缺省
    }
    return QStringLiteral("none");      // 20261031 ZJH 没有标定
}

// 20261031 ZJH 文件里的字符串转回模式枚举，认不出时 pOk 置假并返回 None
CalibMode calibModeFromString(const QString& strMode, bool* pOk) {
    if (pOk) *pOk = true;  // 20261031 ZJH 先按认得处理
    if (strMode == QStringLiteral("scale"))  return CalibMode::Scale;  // 20261031 ZJH 比例
    if (strMode == QStringLiteral("nPoint")) return CalibMode::NPoint;  // 20261031 ZJH 九点
    if (strMode == QStringLiteral("plate"))  return CalibMode::Plate;   // 20261031 ZJH 标定板
    if (strMode == QStringLiteral("none"))   return CalibMode::None;    // 20261031 ZJH 没有标定
    if (pOk) *pOk = false;                   // 20260913 ZJH 未知模式必须报错，不能悄悄退化成 none
    return CalibMode::None;                  // 20261031 ZJH 认不出：按 None 返回，pOk 已置假
}

// ============================================================================
// 20260913 ZJH 镜头型号与内参槽位表。
//
// 逐条抄自 HALCON 26.05 文档 doc/html/reference/operators/toc_calibration.html 的「Camera Parameters」
// 一节（14 种面阵型号），**不是凭记忆写的**。线扫的 4 种（line_scan_*）与面阵不同构，不在本阶段。
//
// 三处很容易记错、这里写清楚：
//   ① 现行的内参 tuple **第一元是型号字符串**，其后才是数值。本表只描述数值部分。
//   ② 物侧远心型号的首个数值是**放大倍率**，不是焦距——两者量纲都不同，填错了标定必然发散。
//   ③ 远心与倾斜**可以组合**（tilt_object_side_telecentric / tilt_bilateral_telecentric），
//      那正是半导体高精度测量最常用的一档。别按「远心和倾斜二选一」去设计界面。
// 文档里带 * 的参数（多数型号的 Sy、双侧远心的 Sx/Sy）是**固定不参与优化**的，但它们仍占 tuple 的位置，
// 所以本表照列——这张表描述的是「tuple 长什么样」，不是「哪些会被优化」
// ============================================================================
namespace {
using S = CamParSlot;  // 20261031 ZJH 槽位枚举的简写
// 20260913 ZJH 几段共用的尾巴，避免每一行重复写
const QVector<S> kTailSxSy   = {S::Sx, S::Sy, S::Cx, S::Cy, S::ImageWidth, S::ImageHeight};
const QVector<S> kDivision   = {S::Kappa};  // 20261031 ZJH 除式畸变只有一个系数
const QVector<S> kPolynomial = {S::K1, S::K2, S::K3, S::P1, S::P2};  // 20261031 ZJH 多项式畸变：三个径向加两个切向

// 20261031 ZJH 把几段槽位依次拼成一张表
QVector<S> joinSlots(std::initializer_list<QVector<S>> lst) {
    QVector<S> out;  // 20261031 ZJH 结果
    for (const QVector<S>& part : lst) out += part;  // 20261031 ZJH 逐段接上
    return out;      // 20261031 ZJH 返回拼好的表
}

// 20261031 ZJH 型号名到槽位表的映射，首次调用时建好
const QHash<QString, QVector<S>>& camParSlotTable() {
    static const QHash<QString, QVector<S>> s_map = [] {  // 20261031 ZJH 静态表，只建一次
        QHash<QString, QVector<S>> m;                     // 20261031 ZJH 型号名到槽位表
        // 投影（普通镜头）
        m[QStringLiteral("area_scan_division")]    = joinSlots({{S::Focus}, kDivision, kTailSxSy});
        m[QStringLiteral("area_scan_polynomial")]  = joinSlots({{S::Focus}, kPolynomial, kTailSxSy});  // 20261031 ZJH 多项式畸变
        // 超远心
        m[QStringLiteral("area_scan_hypercentric_division")]   = joinSlots({{S::Focus}, kDivision, kTailSxSy});
        // 20261031 ZJH 超远心多项式
        m[QStringLiteral("area_scan_hypercentric_polynomial")] = joinSlots({{S::Focus}, kPolynomial, kTailSxSy});
        // 物侧远心：首元是放大倍率
        m[QStringLiteral("area_scan_telecentric_division")]    = joinSlots({{S::Magnification}, kDivision, kTailSxSy});
        // 20261031 ZJH 物侧远心多项式
        m[QStringLiteral("area_scan_telecentric_polynomial")]  = joinSlots({{S::Magnification}, kPolynomial, kTailSxSy});
        // 像面倾斜（Scheimpflug）：多 ImagePlaneDist / Tilt / Rot
        m[QStringLiteral("area_scan_tilt_division")] =
            joinSlots({{S::Focus}, kDivision, {S::ImagePlaneDist, S::Tilt, S::Rot}, kTailSxSy});
        m[QStringLiteral("area_scan_tilt_polynomial")] =  // 20261031 ZJH 倾斜多项式
            joinSlots({{S::Focus}, kPolynomial, {S::ImagePlaneDist, S::Tilt, S::Rot}, kTailSxSy});
        // 像侧远心 + 倾斜：没有 ImagePlaneDist（像侧远心时它无意义）
        m[QStringLiteral("area_scan_tilt_image_side_telecentric_division")] =
            joinSlots({{S::Focus}, kDivision, {S::Tilt, S::Rot}, kTailSxSy});
        m[QStringLiteral("area_scan_tilt_image_side_telecentric_polynomial")] =  // 20261031 ZJH 像侧远心倾斜多项式
            joinSlots({{S::Focus}, kPolynomial, {S::Tilt, S::Rot}, kTailSxSy});
        // 物侧远心 + 倾斜：首元是放大倍率，且**有** ImagePlaneDist
        m[QStringLiteral("area_scan_tilt_object_side_telecentric_division")] =
            joinSlots({{S::Magnification}, kDivision, {S::ImagePlaneDist, S::Tilt, S::Rot}, kTailSxSy});
        m[QStringLiteral("area_scan_tilt_object_side_telecentric_polynomial")] =  // 20261031 ZJH 物侧远心倾斜多项式
            joinSlots({{S::Magnification}, kPolynomial, {S::ImagePlaneDist, S::Tilt, S::Rot}, kTailSxSy});
        // 双侧远心 + 倾斜：放大倍率，没有 ImagePlaneDist
        m[QStringLiteral("area_scan_tilt_bilateral_telecentric_division")] =
            joinSlots({{S::Magnification}, kDivision, {S::Tilt, S::Rot}, kTailSxSy});
        m[QStringLiteral("area_scan_tilt_bilateral_telecentric_polynomial")] =  // 20261031 ZJH 双侧远心倾斜多项式
            joinSlots({{S::Magnification}, kPolynomial, {S::Tilt, S::Rot}, kTailSxSy});
        return m;  // 20261031 ZJH 返回建好的表
    }();
    return s_map;  // 20261031 ZJH 返回静态表
}
}   // namespace

// 20261031 ZJH 某型号的内参槽位表，未知型号返回空表
const QVector<CamParSlot>& calibCamParSlots(const QString& strCameraType) {
    static const QVector<CamParSlot> s_empty;  // 20261031 ZJH 未知型号时交出的空表
    const auto it = camParSlotTable().constFind(strCameraType);  // 20261031 ZJH 查表
    return it == camParSlotTable().constEnd() ? s_empty : it.value();  // 20261031 ZJH 查不到返回空表
}

// 20261031 ZJH 支持的镜头型号列表，即界面下拉框的顺序
const QStringList& calibCameraTypes() {
    // 20260913 ZJH 顺序固定成「普通 → 远心 → 倾斜 → 超远心」，各自除式在前多项式在后：
    // 这就是界面下拉框的顺序，按现场使用频度排，不按字母序
    static const QStringList s_lstTypes = {
        QStringLiteral("area_scan_division"),  // 20261031 ZJH 普通镜头，除式畸变
        QStringLiteral("area_scan_polynomial"),
        QStringLiteral("area_scan_telecentric_division"),
        QStringLiteral("area_scan_telecentric_polynomial"),
        QStringLiteral("area_scan_tilt_division"),
        QStringLiteral("area_scan_tilt_polynomial"),
        QStringLiteral("area_scan_tilt_object_side_telecentric_division"),
        QStringLiteral("area_scan_tilt_object_side_telecentric_polynomial"),
        QStringLiteral("area_scan_tilt_bilateral_telecentric_division"),
        QStringLiteral("area_scan_tilt_bilateral_telecentric_polynomial"),
        QStringLiteral("area_scan_tilt_image_side_telecentric_division"),
        QStringLiteral("area_scan_tilt_image_side_telecentric_polynomial"),
        QStringLiteral("area_scan_hypercentric_division"),
        QStringLiteral("area_scan_hypercentric_polynomial"),
    };
    return s_lstTypes;  // 20261031 ZJH 返回型号列表
}

// 20261031 ZJH 型号名是否在支持的列表里
bool calibCameraTypeValid(const QString& strType) { return camParSlotTable().contains(strType); }

// 20261031 ZJH 拼出 HALCON 认的完整内参 tuple：型号字符串在前，数值在后
HTuple calibMakeCamParTuple(const QString& strCameraType, const QVector<double>& vecCamPar) {
    // 20260913 ZJH 型号字符串必须在最前面。老式「不带型号、由 CameraType 参数另给」的形式 HALCON 仍认，
    // 但那种形式下 8 个数的 division 与 8 个数的 telecentric_division **长度完全相同、无法区分**，
    // 存进文件再读回来就分不清了。所以本项目统一用带型号的现行形式
    const QByteArray baType = strCameraType.toUtf8();  // 20261031 ZJH 型号转成 UTF-8
    HTuple tup{baType.constData()};                    // 20261031 ZJH 第一元是型号字符串
    return tup.TupleConcat(calibVecToTuple(vecCamPar));  // 20261031 ZJH 后面接上数值部分
}

// 20261031 ZJH 把完整内参 tuple 拆成型号与数值，第一元不是字符串时返回假
bool calibSplitCamParTuple(const HTuple& tup, QString* pType, QVector<double>* pVec) {
    try {  // 20261031 ZJH HALCON 取值可能抛异常
        if (tup.Length() < 2) return false;  // 20261031 ZJH 不到两元：至少要型号加一个数
        // 20260913 ZJH 第一元必须是字符串；不是就说明拿到的是老式 tuple（或根本不是内参），
        // 此时**不猜型号**——猜错会让后面所有换算静默错位，报失败让调用方去查
        // 20260913 ZJH 转成 int 再比：HTupleType 的枚举量是由另一套 C 枚举（STRING_PAR 等）赋值的，
        // 直接用 != 比会触发 MSVC C5054「不同类型的枚举之间的运算符已弃用」，而本项目是零警告红线
        if (static_cast<int>(tup[0].Type()) != static_cast<int>(eTupleTypeString)) return false;
        if (pType) *pType = QString::fromUtf8(tup[0].S().Text());  // 20261031 ZJH 第一元是型号名
        if (pVec) {  // 20261031 ZJH 调用方要数值部分才拆
            pVec->clear();  // 20261031 ZJH 先清空
            pVec->reserve(static_cast<int>(tup.Length()) - 1);     // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
            for (Hlong i = 1; i < tup.Length(); ++i) pVec->push_back(tup[i].D());  // 20261031 ZJH 第二元起都是数值
        }
        return true;  // 20261031 ZJH 拆好了
    } catch (HException&) {  // 20261031 ZJH HALCON 抛了异常
        return false;  // 20261031 ZJH 按失败处理
    }
}

// ============================================================================
// CalibResidual
// ============================================================================

QJsonObject CalibResidual::toJson() const {
    // 20261031 ZJH 残差报告写成 JSON
    QJsonObject o;
    o.insert(QStringLiteral("count"), nCount);  // 20261031 ZJH 点数
    o.insert(QStringLiteral("rmsPx"), dRmsPx);  // 20261031 ZJH 像素残差均方根
    o.insert(QStringLiteral("maxPx"), dMaxPx);  // 20261031 ZJH 像素残差最大值
    o.insert(QStringLiteral("rmsMm"), dRmsMm);  // 20261031 ZJH 物理残差均方根
    o.insert(QStringLiteral("maxMm"), dMaxMm);  // 20261031 ZJH 物理残差最大值
    return o;  // 20261031 ZJH 返回 JSON
}

// 20261031 ZJH 从 JSON 读回残差报告，缺键按 0
void CalibResidual::fromJson(const QJsonObject& o) {
    nCount = o.value(QStringLiteral("count")).toInt(0);  // 20261031 ZJH 点数
    dRmsPx = o.value(QStringLiteral("rmsPx")).toDouble(0.0);  // 20261031 ZJH 像素残差均方根
    dMaxPx = o.value(QStringLiteral("maxPx")).toDouble(0.0);  // 20261031 ZJH 像素残差最大值
    dRmsMm = o.value(QStringLiteral("rmsMm")).toDouble(0.0);  // 20261031 ZJH 物理残差均方根
    dMaxMm = o.value(QStringLiteral("maxMm")).toDouble(0.0);  // 20261031 ZJH 物理残差最大值
}

// ============================================================================
// 20261111 ZJH 映射层建立在哪种像素上、内参指纹
// ============================================================================

// 20261111 ZJH 文件里的字符串："raw" / "undistorted"
QString calibMapBasisToString(CalibMapBasis eBasis) {
    return eBasis == CalibMapBasis::Undistorted ? QStringLiteral("undistorted") : QStringLiteral("raw");  // 20261111 ZJH 两种取值
}

// 20261111 ZJH 字符串转回；认不出时 pOk 置假（按 Raw 返回，由调用方决定要不要拒）
CalibMapBasis calibMapBasisFromString(const QString& strBasis, bool* pOk) {
    if (pOk) *pOk = true;  // 20261111 ZJH 先按认得处理
    if (strBasis == QStringLiteral("raw")) return CalibMapBasis::Raw;                      // 20261111 ZJH 基于原始像素
    if (strBasis == QStringLiteral("undistorted")) return CalibMapBasis::Undistorted;      // 20261111 ZJH 基于去畸变像素
    if (pOk) *pOk = false;  // 20261111 ZJH 未知取值必须报错，不能悄悄当成 raw（会静默地不叠内参）
    return CalibMapBasis::Raw;  // 20261111 ZJH 认不出：按 Raw 返回，pOk 已置假
}

// 20261111 ZJH 内参指纹：型号 + 内参数值逐个按 17 位有效数字写成文本，SHA-1 取前 16 位十六进制
QString calibIntrinsicsFingerprint(const CalibPlateData& plate) {
    QByteArray baText = plate.strCameraType.toUtf8();  // 20261111 ZJH 从型号名起
    // 20261111 ZJH 逐个内参数值接在后面，用竖线隔开；QByteArray::number 与区域设置无关，'g' + 17 位有效数字能区分相邻的两个 double
    for (double dValue : plate.vecCamPar) {
        baText += '|';                                  // 20261111 ZJH 分隔符，免得「1」「23」与「12」「3」撞成同一串
        baText += QByteArray::number(dValue, 'g', 17);  // 20261111 ZJH 这一个内参数值
    }
    const QByteArray baHash = QCryptographicHash::hash(baText, QCryptographicHash::Sha1);  // 20261111 ZJH 20 字节摘要
    return QString::fromLatin1(baHash.toHex().left(16));  // 20261111 ZJH 前 16 位十六进制（够分辨「同一份内参」，又短得能写进文件）
}

// ============================================================================
// 构造与装载
// ============================================================================

CalibTable::CalibTable() { clear(); }

// 20261111 ZJH 当前时刻的 ISO 文本，各 setXxx 记「这一层是什么时候做的」
QString CalibTable::nowText() {
    return QDateTime::currentDateTime().toString(Qt::ISODate);  // 20261111 ZJH 本机本地时间，如 2026-11-11T14:20:05
}

// 20261031 ZJH 回到没有标定的状态，矩阵全置单位阵
void CalibTable::clear() {
    m_pRectCache = std::make_shared<RectifyCache>();   // 20261021 ZJH Q16c：模型变了，校正映射缓存换新
    m_map = MapLayer();     // 20261111 ZJH 映射层清空
    m_intr = IntrLayer();   // 20261111 ZJH 内参层清空
    m_strCopiedCamera.clear();   // 20261111 ZJH P4：不再是复制来的
    m_strCopiedTime.clear();
    // 20260913 ZJH 矩阵都置单位阵而不是留默认构造：默认构造的 HHomMat2D 是无效句柄，
    // 一旦被 worldFromPixel() 交出去，调用方用它就是一个 HALCON 异常，且现场看不出与「没标定」的区别
    m_hoMapAff.HomMat2dIdentity();
    m_hoMapAffInv.HomMat2dIdentity();  // 20261031 ZJH 仿射的逆
    m_hoMapProj.HomMat2dIdentity();    // 20261031 ZJH 投影矩阵
    m_hoMapProjInv.HomMat2dIdentity(); // 20261031 ZJH 投影的逆
    m_hoApprox.HomMat2dIdentity();     // 20261111 ZJH 合成的一阶近似
    m_dMapNominal = 0.0;               // 20261111 ZJH 映射层标称比例清零
    m_dIntrNominal = 0.0;              // 20261111 ZJH 内参层标称比例清零
    m_bUndistOk = false;               // 20261111 ZJH 没有内参：去不了畸变
    m_strIntrFp.clear();               // 20261111 ZJH 没有内参：没有指纹
}

// 20261111 ZJH 只清映射层，内参层原样
void CalibTable::clearMapping() {
    m_map = MapLayer();                // 20261111 ZJH 映射层清空
    m_strCopiedCamera.clear(); m_strCopiedTime.clear();   // 20261111 ZJH P4：改过一层，不再是纯复制
    m_hoMapAff.HomMat2dIdentity();     // 20261111 ZJH 映射矩阵置单位阵
    m_hoMapAffInv.HomMat2dIdentity();  // 20261111 ZJH 同上
    m_hoMapProj.HomMat2dIdentity();    // 20261111 ZJH 同上
    m_hoMapProjInv.HomMat2dIdentity(); // 20261111 ZJH 同上
    m_dMapNominal = 0.0;               // 20261111 ZJH 标称比例清零
    rebuildComposite(nullptr);         // 20261111 ZJH 合成量跟着变（只剩内参层时拟一阶近似；失败留单位阵）
}

// 20261111 ZJH 只清内参层，映射层原样（映射若基于去畸变像素，没了内参它就过期）
void CalibTable::clearIntrinsics() {
    m_pRectCache = std::make_shared<RectifyCache>();   // 20261111 ZJH 内参没了：校正映射缓存换新
    m_intr = IntrLayer();              // 20261111 ZJH 内参层清空
    m_strCopiedCamera.clear(); m_strCopiedTime.clear();   // 20261111 ZJH P4：改过一层，不再是纯复制
    m_bUndistOk = false;               // 20261111 ZJH 去不了畸变
    m_strIntrFp.clear();               // 20261111 ZJH 没有指纹
    m_dIntrNominal = 0.0;              // 20261111 ZJH 内参层标称比例清零
    rebuildComposite(nullptr);         // 20261111 ZJH 合成量跟着变
}

// 20261111 ZJH 映射层要基于去畸变像素时的前提：有内参层、且该型号去得了畸变
bool CalibTable::requireUndistortion(QString* pErr) const {
    if (!m_intr.bPresent) {  // 20261111 ZJH 没有内参层
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "没有内参层，不能在去畸变后的像素上做映射");
        return false;        // 20261111 ZJH 拒
    }
    if (!m_bUndistOk) {      // 20261111 ZJH 这个型号的内参建不出去畸变的版本
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "这个镜头型号（%1）去不了畸变，映射只能基于原始像素做").arg(m_intr.plate.strCameraType);
        return false;        // 20261111 ZJH 拒
    }
    return true;             // 20261111 ZJH 可以
}

// 20261031 ZJH 装载比例标定，失败时原状态不变
bool CalibTable::setScale(double dMmPerPixel, QString* pErr, bool bOnUndistorted) {
    // 20260913 ZJH 比例必须是有限正数：0 会让所有读数变成 0（看着像「量到了就是零」），负数没有物理意义
    if (!std::isfinite(dMmPerPixel) || dMmPerPixel <= 0.0) {
        // 20261031 ZJH 报出收到的值
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "比例标定：mm/px 必须是有限正数，收到 %1").arg(dMmPerPixel);
        return false;  // 20261031 ZJH 拒
    }
    return setScaleXY(dMmPerPixel, dMmPerPixel, pErr, bOnUndistorted);  // 20261111 ZJH P1：单个比例就是 X = Y 的特例，走同一条装载路径（X = Y 时逐位与原来相同）
}

// 20261111 ZJH P1：X / Y 分开的比例标定。X = 沿列（横向）mm/px、Y = 沿行（纵向）mm/px，都必须是有限正数；只换映射层，失败时原状态不变
bool CalibTable::setScaleXY(double dXMmPerPixel, double dYMmPerPixel, QString* pErr, bool bOnUndistorted) {
    // 20261111 ZJH 两个比例各自校验、各自点名：现场手填时「是 X 还是 Y 填错了」要一眼看出来
    if (!std::isfinite(dXMmPerPixel) || dXMmPerPixel <= 0.0) {
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "比例标定：X 方向 mm/px 必须是有限正数，收到 %1").arg(dXMmPerPixel);
        return false;  // 20261111 ZJH 拒
    }
    if (!std::isfinite(dYMmPerPixel) || dYMmPerPixel <= 0.0) {
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "比例标定：Y 方向 mm/px 必须是有限正数，收到 %1").arg(dYMmPerPixel);
        return false;  // 20261111 ZJH 拒
    }
    if (bOnUndistorted && !requireUndistortion(pErr)) return false;  // 20261111 ZJH 要基于去畸变像素：先看内参层在不在
    MapLayer layer;                       // 20261111 ZJH 新的映射层
    layer.eMode = CalibMode::Scale;       // 20261111 ZJH 比例模式
    layer.dSx = dXMmPerPixel;             // 20261111 ZJH 沿列的比例
    layer.dSy = dYMmPerPixel;             // 20261111 ZJH 沿行的比例
    layer.eBasis = bOnUndistorted ? CalibMapBasis::Undistorted : CalibMapBasis::Raw;  // 20261111 ZJH 基于哪种像素
    if (bOnUndistorted) layer.strIntrFp = m_strIntrFp;  // 20261111 ZJH 记下基于的内参指纹：内参重做过它就对不上、映射判过期
    layer.strTime = nowText();            // 20261111 ZJH 做的时间
    return installMapping(layer, pErr);   // 20261111 ZJH 整体换入映射层（内参层不动），建不起来自己回滚
}

// 20261031 ZJH 装载九点（N 点）标定：仿射至少 3 点、投影至少 4 点，残差由本函数算，只换映射层，失败时原状态不变
bool CalibTable::setNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective, QString* pErr, bool bOnUndistorted) {
    // 20260913 ZJH 点数下限由数学决定，不是拍脑袋：仿射 6 个自由度需 3 点，投影 8 个自由度需 4 点。
    // 现场实际应给更多点（九点标定就是 9 个）——多出来的点让最小二乘有意义，也才有残差可看
    const int nMin = bProjective ? 4 : 3;
    if (vecPoints.size() < nMin) {  // 20261031 ZJH 点数不够
        // 20261031 ZJH 报出仿射或投影、至少几个点、收到几个
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "%1点标定至少要 %2 个点，收到 %3 个")
                              .arg(bProjective ? QCoreApplication::translate("CalibTable", "投影") : QCoreApplication::translate("CalibTable", "仿射"))
                              .arg(nMin).arg(vecPoints.size());
        return false;  // 20261031 ZJH 拒
    }
    for (int i = 0; i < vecPoints.size(); ++i) {  // 20261031 ZJH 逐个查点对
        const CalibPointPair& p = vecPoints[i];   // 20261031 ZJH 当前点对
        if (!std::isfinite(p.dRow) || !std::isfinite(p.dCol) || !std::isfinite(p.dXMm) || !std::isfinite(p.dYMm)) {  // 20261031 ZJH 有非有限数
            // 20261031 ZJH 报出是第几个点（1 起）
            if (pErr) *pErr = QCoreApplication::translate("CalibTable", "N 点标定：第 %1 个点含非有限数").arg(i + 1);
            return false;  // 20261031 ZJH 拒
        }
    }
    if (bOnUndistorted && !requireUndistortion(pErr)) return false;  // 20261111 ZJH 要基于去畸变像素：先看内参层在不在
    MapLayer layer;                       // 20261111 ZJH 新的映射层
    layer.eMode = CalibMode::NPoint;      // 20261111 ZJH 九点模式
    layer.bProjective = bProjective;      // 20261111 ZJH 是否投影
    layer.vecPoints = vecPoints;          // 20261111 ZJH 点对
    layer.eBasis = bOnUndistorted ? CalibMapBasis::Undistorted : CalibMapBasis::Raw;  // 20261111 ZJH 基于哪种像素
    if (bOnUndistorted) {                 // 20261111 ZJH 基于去畸变像素：点对里的像素先按内参去畸变，存进去的就是去畸变后的坐标
        layer.strIntrFp = m_strIntrFp;    // 20261111 ZJH 记下基于的内参指纹
        for (int i = 0; i < layer.vecPoints.size(); ++i) {  // 20261111 ZJH 逐点去畸变
            CalibPointPair& p = layer.vecPoints[i];          // 20261111 ZJH 当前点对（原地改像素）
            double dUr = 0.0, dUc = 0.0;                     // 20261111 ZJH 去畸变后的行列
            if (!undistortPixel(p.dRow, p.dCol, &dUr, &dUc)) {   // 20261111 ZJH 去不了（点在内参的有效范围外等）
                if (pErr) *pErr = QCoreApplication::translate("CalibTable", "N 点标定：第 %1 个点的像素去不了畸变").arg(i + 1);
                return false;  // 20261111 ZJH 拒
            }
            p.dRow = dUr;                                    // 20261111 ZJH 换成去畸变后的行
            p.dCol = dUc;                                    // 20261111 ZJH 换成去畸变后的列
        }
    }
    layer.strTime = nowText();            // 20261111 ZJH 做的时间
    if (!installMapping(layer, pErr)) return false;   // 20261111 ZJH 整体换入映射层（内参层不动），建不起来自己回滚
    // 20260913 ZJH 残差在这里就算好并存进模型：向导要显示它，标定文件要记录它，
    // 而它只有在「点对 + 刚解出的矩阵」都在手上时才算得出来
    m_map.residual = computePointResidual();
    return true;  // 20261031 ZJH 装好了
}

// 20261031 ZJH 装载标定板标定：校验型号、内参长度、位姿与图幅，只换内参层，失败时原状态不变
bool CalibTable::setPlate(const CalibPlateData& plate, QString* pErr) {
    IntrLayer layer;             // 20261111 ZJH 新的内参层
    layer.bPresent = true;       // 20261111 ZJH 有内参层
    layer.plate = plate;         // 20261111 ZJH 模型数据
    layer.strTime = nowText();   // 20261111 ZJH 做的时间
    return installIntrinsics(layer, pErr);  // 20261111 ZJH 校验并整体换入内参层（映射层不动）
}

// 20261111 ZJH 校验并整体换入映射层（setXxx 与读文件共用）：不判内参在不在（文件里读到过期的映射也要装进来，运行时才判不可用）
bool CalibTable::installMapping(const MapLayer& layer, QString* pErr) {
    if (layer.eMode == CalibMode::None) { clearMapping(); return true; }  // 20261111 ZJH 换入「没有」就是清掉
    if (layer.eMode == CalibMode::Plate) {   // 20261111 ZJH 映射层只有比例 / 九点两种
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "映射层只能是比例或九点");
        return false;  // 20261111 ZJH 拒
    }
    if (layer.eMode == CalibMode::Scale) {   // 20261111 ZJH 比例：X、Y 都是有限正数（读文件走到这里也要拦住坏值）
        if (!std::isfinite(layer.dSx) || layer.dSx <= 0.0) {
            if (pErr) *pErr = QCoreApplication::translate("CalibTable", "比例标定：X 方向 mm/px 必须是有限正数，收到 %1").arg(layer.dSx);
            return false;  // 20261111 ZJH 拒
        }
        if (!std::isfinite(layer.dSy) || layer.dSy <= 0.0) {
            if (pErr) *pErr = QCoreApplication::translate("CalibTable", "比例标定：Y 方向 mm/px 必须是有限正数，收到 %1").arg(layer.dSy);
            return false;  // 20261111 ZJH 拒
        }
    } else {                                  // 20261111 ZJH 九点：点数与有限性（读文件走到这里也要拦住坏点）
        const int nMin = layer.bProjective ? 4 : 3;   // 20261111 ZJH 仿射 3 点、投影 4 点
        if (layer.vecPoints.size() < nMin) {
            if (pErr) *pErr = QCoreApplication::translate("CalibTable", "%1点标定至少要 %2 个点，收到 %3 个")
                                  .arg(layer.bProjective ? QCoreApplication::translate("CalibTable", "投影") : QCoreApplication::translate("CalibTable", "仿射"))
                                  .arg(nMin).arg(layer.vecPoints.size());
            return false;  // 20261111 ZJH 拒
        }
        for (int i = 0; i < layer.vecPoints.size(); ++i) {  // 20261111 ZJH 逐个查点对
            const CalibPointPair& p = layer.vecPoints[i];   // 20261111 ZJH 当前点对
            if (!std::isfinite(p.dRow) || !std::isfinite(p.dCol) || !std::isfinite(p.dXMm) || !std::isfinite(p.dYMm)) {
                if (pErr) *pErr = QCoreApplication::translate("CalibTable", "N 点标定：第 %1 个点含非有限数").arg(i + 1);
                return false;  // 20261111 ZJH 拒
            }
        }
    }
    const CalibTable backup = *this;   // 20261111 ZJH 失败不留半套模型：先备份，装不成就整体回滚
    m_map = layer;                     // 20261111 ZJH 换入新的映射层
    m_strCopiedCamera.clear(); m_strCopiedTime.clear();   // 20261111 ZJH P4：改过一层，不再是纯复制
    if (!rebuildMapping(pErr) || !rebuildComposite(pErr)) { *this = backup; return false; }  // 20261111 ZJH 派生量建不起来就整体回滚
    return true;  // 20261111 ZJH 装好了
}

// 20261111 ZJH 校验并整体换入内参层（setPlate 与读文件共用），失败时原状态不变
bool CalibTable::installIntrinsics(const IntrLayer& layer, QString* pErr) {
    const CalibPlateData& plate = layer.plate;   // 20261111 ZJH 要装的模型数据
    if (!calibCameraTypeValid(plate.strCameraType)) {  // 20261031 ZJH 型号不认识
        // 20261031 ZJH 报出型号
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定板标定：未知镜头型号 %1").arg(plate.strCameraType);
        return false;  // 20261031 ZJH 拒
    }
    // 20260913 ZJH 内参长度必须**精确**等于该型号的槽位数。这一条挡的是最危险的一类错：长度对不上时
    // HALCON 未必报错，而是按它自己的解释去读，于是 Cx 的位置上读到的是 Tilt——程序照跑，读数静默地错。
    // 有了槽位表就能在装载时挡住，不必等到量出怪值再去查
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(plate.strCameraType);
    if (plate.vecCamPar.size() != vecSlots.size()) {  // 20261031 ZJH 内参长度与槽位数不符
        // 20261031 ZJH 报出型号、应有个数与收到个数
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定板标定：型号 %1 的内参应为 %2 个数，收到 %3 个")
                              .arg(plate.strCameraType).arg(vecSlots.size()).arg(plate.vecCamPar.size());
        return false;  // 20261031 ZJH 拒
    }
    if (!allFinite(plate.vecCamPar)) {  // 20261031 ZJH 内参有非有限数
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定板标定：内参含非有限数");  // 20261031 ZJH 报出原因
        return false;                   // 20261031 ZJH 拒
    }
    // 20260913 ZJH 位姿固定 7 元（3 平移 + 3 旋转 + 1 表示码），这个长度与型号无关，可以硬校验
    if (plate.vecPose.size() != 7 || !allFinite(plate.vecPose)) {
        // 20261031 ZJH 报出位姿元数
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定板标定：位姿必须是 7 元有限数，收到 %1 元").arg(plate.vecPose.size());
        return false;  // 20261031 ZJH 拒
    }
    if (plate.nImageWidth <= 0 || plate.nImageHeight <= 0) {  // 20261031 ZJH 图幅非法
        // 20261031 ZJH 报出收到的图幅
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定板标定：图像尺寸非法 %1×%2").arg(plate.nImageWidth).arg(plate.nImageHeight);
        return false;  // 20261031 ZJH 拒
    }
    const CalibTable backup = *this;   // 20261031 ZJH 先备份，装不成就整体回滚
    m_intr = layer;                    // 20261111 ZJH 换入新的内参层
    m_strCopiedCamera.clear(); m_strCopiedTime.clear();   // 20261111 ZJH P4：改过一层，不再是纯复制
    m_intr.bPresent = true;            // 20261111 ZJH 有内参层
    if (!rebuildIntrinsics(pErr) || !rebuildComposite(pErr)) { *this = backup; return false; }  // 20261031 ZJH 派生量建不起来就整体回滚
    return true;                       // 20261031 ZJH 装好了
}

// 20261111 ZJH 把一层整份换成 src 的那一层，另一层不动；src 没有这一层就清掉这一层
bool CalibTable::replaceLayerFrom(CalibLayer eLayer, const CalibTable& src, QString* pErr) {
    if (eLayer == CalibLayer::Mapping) {  // 20261111 ZJH 换映射层
        if (!src.hasMapping()) { clearMapping(); return true; }  // 20261111 ZJH 源表没有映射层：这边清掉
        return installMapping(src.m_map, pErr);                   // 20261111 ZJH 整份搬过来（备注 / 残差 / 时间 / 基于哪种像素与指纹都在里面）
    }
    if (!src.hasIntrinsics()) { clearIntrinsics(); return true; }  // 20261111 ZJH 源表没有内参层：这边清掉
    return installIntrinsics(src.m_intr, pErr);                    // 20261111 ZJH 整份搬过来
}

// ============================================================================
// 派生量
// ============================================================================

// 20261111 ZJH 映射层的派生量：仿射 / 投影矩阵与标称比例
bool CalibTable::rebuildMapping(QString* pErr) {
    // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
    try {
        switch (m_map.eMode) {  // 20261031 ZJH 按模式建派生量
            case CalibMode::None:                      // 20261111 ZJH 没有映射层：单位阵
            case CalibMode::Plate:                     // 20261111 ZJH 映射层不会是 Plate（installMapping 已拦），按没有处理
                m_hoMapAff.HomMat2dIdentity();         // 20261031 ZJH 仿射置单位阵
                m_hoMapAffInv.HomMat2dIdentity();      // 20261031 ZJH 逆仿射置单位阵
                m_dMapNominal = 0.0;                   // 20261111 ZJH 没有标称比例
                return true;  // 20261031 ZJH 没有派生量要建

            case CalibMode::Scale: {                   // 20261031 ZJH 比例模式
                // 20260913 ZJH 坐标口径（ICalibView.h 头注）：输入 (row, col)、输出 (X, Y)，且 X∥col、Y∥row。
                // 于是 X = sx·col、Y = sy·row，矩阵是 [0 sx 0; sy 0 0]——**行列式为负是这条约定的必然结果，不是写反了**
                // 20261111 ZJH P1：X、Y 各一个比例；sx = sy = s 时与原来的 [0 s 0; s 0 0] 逐位相同
                const double dSx = m_map.dSx, dSy = m_map.dSy;
                m_hoMapAff    = makeAffine(0.0, dSx, 0.0, dSy, 0.0, 0.0);  // 20261031 ZJH 像素到世界的仿射
                // 20261111 ZJH 逆矩阵把 (X, Y) 变回 (row, col)：row = Y / sy、col = X / sx，矩阵 [0 1/sy 0; 1/sx 0 0]
                m_hoMapAffInv = makeAffine(0.0, 1.0 / dSy, 0.0, 1.0 / dSx, 0.0, 0.0);  // 20261031 ZJH 世界到像素的仿射
                // 20261111 ZJH 标称比例：X = Y 时就是这个数本身（不过 √(s·s)，免得舍入让老结果变样）；X ≠ Y 取几何平均，同九点各向异性下的口径
                m_dMapNominal = (dSx == dSy) ? dSx : std::sqrt(dSx * dSy);
                return true;                           // 20260913 ZJH 标称比例就是模型本身，不再由雅可比回算
            }

            case CalibMode::NPoint: {              // 20261031 ZJH 九点模式
                const qsizetype nCount = m_map.vecPoints.size();   // 20260929 ZJH 点数；只用于 reserve 与循环，与容器同型
                QVector<double> vecRow, vecCol, vecX, vecY, vecOne;  // 20261031 ZJH 像素行列、世界 X Y、齐次分量 1
                vecRow.reserve(nCount); vecCol.reserve(nCount);      // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
                vecX.reserve(nCount);   vecY.reserve(nCount);   vecOne.reserve(nCount);  // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
                double dSumRow = 0.0, dSumCol = 0.0;                 // 20261031 ZJH 像素行列之和，求质心用
                for (const CalibPointPair& p : m_map.vecPoints) {    // 20261031 ZJH 逐个点对装进数组
                    vecRow.push_back(p.dRow); vecCol.push_back(p.dCol);                  // 20261031 ZJH 像素行列
                    vecX.push_back(p.dXMm);   vecY.push_back(p.dYMm);                    // 20261031 ZJH 世界坐标
                    vecOne.push_back(1.0);  // 20261031 ZJH 齐次分量恒为 1
                    dSumRow += p.dRow; dSumCol += p.dCol;  // 20261031 ZJH 累加行列
                }
                const HTuple htRow = calibVecToTuple(vecRow), htCol = calibVecToTuple(vecCol);  // 20261031 ZJH 像素行列转 HTuple
                const HTuple htX   = calibVecToTuple(vecX),   htY   = calibVecToTuple(vecY);    // 20261031 ZJH 世界坐标转 HTuple
                const HTuple htOne = calibVecToTuple(vecOne);  // 20261031 ZJH 齐次分量转 HTuple
                // 20260913 ZJH 仿射永远都拟一份：投影模式下它当 worldFromPixel() 的一阶近似（拿同一组点对拟，
                // 比另撒网格更贴切——近似要在标定点覆盖的区域最准）
                m_hoMapAff.VectorToHomMat2d(htRow, htCol, htX, htY);
                m_hoMapAffInv = m_hoMapAff.HomMat2dInvert();  // 20261031 ZJH 仿射求逆
                if (m_map.bProjective) {  // 20261031 ZJH 投影模式才另拟投影矩阵
                    // HALCON 偏差：hom_vector_to_proj_hom_mat2d 吃的是**齐次**坐标（多一路权重 Pw/Qw，全填 1），
                    // 且 C++ 里 HomVectorToProjHomMat2d 是 void、直接设 this；同名的 VectorToProjHomMat2d
                    // 返回的是**协方差**不是矩阵，别照着名字短的那个写
                    m_hoMapProj.HomVectorToProjHomMat2d(htRow, htCol, htOne, htX, htY, htOne,
                                                        "normalized_dlt");
                    // 20260913 ZJH 逆变换把点对反过来再拟一次：hom_mat2d_invert 只认 6 元仿射，9 元投影它不接
                    m_hoMapProjInv.HomVectorToProjHomMat2d(htX, htY, htOne, htRow, htCol, htOne,
                                                           "normalized_dlt");
                }
                // 20260913 ZJH 锚点取标定点的质心：标称比例应当报「标定覆盖到的区域」的尺度，
                // 而不是图像中心（N 点标定完全可能只覆盖画面一角）
                const double dAnchorRow = dSumRow / nCount, dAnchorCol = dSumCol / nCount;
                // 20260913 ZJH 标称比例由锚点处的雅可比行列式回算：|det| 是「1 px² 等于多少 mm²」，
                // 开方就是「1 px 等于多少 mm」。非线性模式下这个数只是**一个代表值**，真要读数请用 lengthMmAt
                double dDet = 0.0;
                const PixelToWorldFn fnMap = [this](double dR, double dC, double* pX, double* pY) { return mapToWorld(dR, dC, pX, pY); };  // 20261111 ZJH 只看映射层
                if (!jacobianDetOf(fnMap, dAnchorRow, dAnchorCol, &dDet) || !(std::fabs(dDet) > 0.0)) {  // 20261031 ZJH 锚点处的雅可比行列式
                    if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定模型退化：锚点 (%1, %2) 处的雅可比行列式为 0，"  // 20261031 ZJH 算不出或为 0：模型退化
                                                                  "多半是标定点共线或全部重合")
                                          .arg(dAnchorRow).arg(dAnchorCol);
                    return false;  // 20261031 ZJH 拒
                }
                m_dMapNominal = std::sqrt(std::fabs(dDet));  // 20261031 ZJH 标称比例：雅可比行列式绝对值开方
                return true;       // 20261031 ZJH 建好了
            }
        }
        return true;  // 20261111 ZJH 枚举穷尽之后不会走到这里，给编译器一个出口
    } catch (HException& e) {                        // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定模型构造失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;      // 20261031 ZJH 拒
    }
}

// 20261111 ZJH 内参层的派生量：HALCON 内参 / 位姿句柄、世界到相机变换、去畸变用的内参、指纹与图像中心处的标称比例
bool CalibTable::rebuildIntrinsics(QString* pErr) {
    m_pRectCache = std::make_shared<RectifyCache>();   // 20261021 ZJH Q16c：内参变了，校正映射缓存换新（旧的还被别的拷贝用着也不影响它们）
    const CalibPlateData& plate = m_intr.plate;         // 20261111 ZJH 内参层的模型数据
    try {  // 20261111 ZJH HALCON 运算可能抛异常
        // 20260913 ZJH 交给 HALCON 的内参必须带上型号字符串（现行形式）：不带的话
        // area_scan_division 与 area_scan_telecentric_division 都是 8 个数、HALCON 分不出是哪种
        m_hoCamPar = HCamPar(calibMakeCamParTuple(plate.strCameraType, plate.vecCamPar));
        m_hoPose   = HPose(calibVecToTuple(plate.vecPose));  // 20261031 ZJH 位姿
        m_hoWorldToCam = m_hoPose.PoseToHomMat3d();            // 20261031 ZJH 世界到相机的三维变换，由位姿现算
        m_strIntrFp = calibIntrinsicsFingerprint(plate);       // 20261111 ZJH 内参指纹
        // 20261111 ZJH 去畸变的目标内参：同一份内参、畸变系数全置 0，Mode = 'fixed' 只改畸变系数、焦距 / 主点 / 像元 / 倾斜都不变，
        // 所以去畸变后的像素与原像素在画面中心处几乎重合、尺度一致。多项式型号要 5 个系数（K1 K2 K3 P1 P2），除式型号 1 个（κ）。
        // 个别型号若建不出来只是「去不了畸变」，不影响只用内参层，所以单独接住、不让 setPlate 失败
        m_bUndistOk = false;  // 20261111 ZJH 先当去不了
        try {
            HTuple htCoeffs;   // 20261111 ZJH 全 0 的畸变系数
            const int nCoeffs = plate.strCameraType.contains(QStringLiteral("polynomial")) ? 5 : 1;   // 20261111 ZJH 多项式 5 个、除式 1 个
            for (int i = 0; i < nCoeffs; ++i) htCoeffs.Append(0.0);   // 20261111 ZJH 逐个补 0
            m_hoCamParUndist = m_hoCamPar.ChangeRadialDistortionCamPar(HString("fixed"), htCoeffs);   // 20261111 ZJH 去畸变的内参
            m_bUndistOk = true;   // 20261111 ZJH 建成了
        } catch (HException&) {   // 20261111 ZJH 这个型号建不出来：保持去不了畸变
        }
        // 20260913 ZJH 标称比例由图像中心处的雅可比行列式回算（标定板覆盖整幅图，中心是最有代表性的一点）
        const double dAnchorRow = 0.5 * (plate.nImageHeight - 1);  // 20261111 ZJH 锚点行
        const double dAnchorCol = 0.5 * (plate.nImageWidth - 1);   // 20261111 ZJH 锚点列
        double dDet = 0.0;
        const PixelToWorldFn fnPlate = [this](double dR, double dC, double* pX, double* pY) { return plateToWorld(dR, dC, pX, pY); };  // 20261111 ZJH 只看内参层
        if (!jacobianDetOf(fnPlate, dAnchorRow, dAnchorCol, &dDet) || !(std::fabs(dDet) > 0.0)) {  // 20261031 ZJH 锚点处的雅可比行列式
            if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定模型退化：锚点 (%1, %2) 处的雅可比行列式为 0，"  // 20261031 ZJH 算不出或为 0：模型退化
                                                          "多半是标定点共线或全部重合")
                                  .arg(dAnchorRow).arg(dAnchorCol);
            return false;  // 20261031 ZJH 拒
        }
        m_dIntrNominal = std::sqrt(std::fabs(dDet));  // 20261031 ZJH 标称比例：雅可比行列式绝对值开方
        return true;  // 20261111 ZJH 建好了
    } catch (HException& e) {                        // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定模型构造失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;      // 20261031 ZJH 拒
    }
}

// 20261111 ZJH 合成量：worldFromPixel() 交出去的仿射。不可用时单位阵；只有映射层且不叠内参时就是映射层矩阵（精确 / 投影下的一阶近似）；
// 只有内参层、或映射叠用了内参去畸变时在整幅图上撒网格拟一个一阶近似
bool CalibTable::rebuildComposite(QString* pErr) {
    m_hoApprox.HomMat2dIdentity();   // 20261111 ZJH 先置单位阵（不可用时就是它）
    if (!hasScale()) return true;    // 20261111 ZJH 没有标定 / 映射过期：不可用，单位阵
    if (m_map.eMode != CalibMode::None) {   // 20261111 ZJH 有映射层
        if (mappingUsesIntrinsics()) return fitApproxAffineOnGrid(pErr);   // 20261111 ZJH 叠用了内参去畸变：矩阵装不下畸变，撒网格拟一阶近似
        m_hoApprox = m_hoMapAff;     // 20261111 ZJH 基于原始像素：映射层矩阵就是答案
        return true;                 // 20261111 ZJH 拟好了
    }
    return fitApproxAffineOnGrid(pErr);   // 20261111 ZJH 只有内参层：撒网格拟一阶近似（同原来的标定板模式）
}

// 20261111 ZJH 只有映射层的点级映射：输入像素已是这层建立时用的坐标（基于去畸变像素的，调用方先去过畸变）。失败写 NaN 返回假，绝不抛异常
bool CalibTable::mapToWorld(double dRow, double dCol, double* pXMm, double* pYMm) const {
    if (pXMm) *pXMm = kNaN;  // 20261111 ZJH 先写 NaN：失败路径上调用方不必自己清
    if (pYMm) *pYMm = kNaN;  // 20261111 ZJH 同上
    if (m_map.eMode == CalibMode::None) return false;  // 20261111 ZJH 没有映射层：换不了
    try {  // 20261111 ZJH HALCON 运算可能抛异常
        double dX = kNaN, dY = kNaN;  // 20261111 ZJH 换算结果
        if (m_map.eMode == CalibMode::NPoint && m_map.bProjective) {  // 20261031 ZJH 投影的九点模式
            double dQy = 0.0, dQw = 0.0;  // 20261031 ZJH 齐次坐标的另外两个分量
            // HALCON 偏差：ProjectiveTransPoint2d **返回** Qx，另外两路由指针出参给（与 AffineTransPoint2d 同形态）
            const double dQx = m_hoMapProj.ProjectiveTransPoint2d(dRow, dCol, 1.0, &dQy, &dQw);
            if (!(std::fabs(dQw) > kHomogeneousEps)) return false;   // 映到无穷远：没有有限世界坐标
            dX = dQx / dQw;  // 20261031 ZJH 齐次坐标除回普通坐标
            dY = dQy / dQw;  // 20261031 ZJH Y 同样除以齐次分量
        } else {             // 20261031 ZJH 比例与仿射九点：直接仿射变换
            dX = m_hoMapAff.AffineTransPoint2d(dRow, dCol, &dY);  // 20261031 ZJH 仿射变换出 X，Y 由出参带回
        }
        if (!std::isfinite(dX) || !std::isfinite(dY)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pXMm) *pXMm = dX;  // 20261031 ZJH 调用方要才写回
        if (pYMm) *pYMm = dY;  // 20261031 ZJH 同上
        return true;           // 20261031 ZJH 换算成功
    } catch (HException&) {    // 20261031 ZJH HALCON 抛了异常
        return false;          // 20260913 ZJH 契约是「绝不抛」：算子在运行路径上调它
    }
}

// 20261111 ZJH 只有映射层的反向映射：世界 → 这层的像素坐标（基于去畸变像素的，得到的是去畸变后的坐标，调用方再加畸变）
bool CalibTable::mapFromWorld(double dXMm, double dYMm, double* pRow, double* pCol) const {
    if (pRow) *pRow = kNaN;  // 20261111 ZJH 先写 NaN
    if (pCol) *pCol = kNaN;  // 20261111 ZJH 同上
    if (m_map.eMode == CalibMode::None) return false;  // 20261111 ZJH 没有映射层：换不了
    try {                    // 20261031 ZJH HALCON 运算可能抛异常
        double dRow = kNaN, dCol = kNaN;  // 20261031 ZJH 换算结果
        if (m_map.eMode == CalibMode::NPoint && m_map.bProjective) {  // 20261031 ZJH 投影的九点模式：用反向投影矩阵
            double dQy = 0.0, dQw = 0.0;  // 20261031 ZJH 齐次坐标的另外两个分量
            const double dQx = m_hoMapProjInv.ProjectiveTransPoint2d(dXMm, dYMm, 1.0, &dQy, &dQw);  // 20261031 ZJH 世界到像素的投影变换
            if (!(std::fabs(dQw) > kHomogeneousEps)) return false;  // 20261031 ZJH 映到无穷远：失败
            dRow = dQx / dQw;             // 20261031 ZJH 齐次坐标除回普通坐标
            dCol = dQy / dQw;             // 20261031 ZJH 列同样除以齐次分量
        } else {  // 20261031 ZJH 比例与仿射九点：用逆仿射
            dRow = m_hoMapAffInv.AffineTransPoint2d(dXMm, dYMm, &dCol);  // 20261031 ZJH 仿射变换出行，列由出参带回
        }
        if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pRow) *pRow = dRow;  // 20261031 ZJH 调用方要才写回
        if (pCol) *pCol = dCol;  // 20261031 ZJH 同上
        return true;             // 20261031 ZJH 换算成功
    } catch (HException&) {      // 20261031 ZJH HALCON 抛了异常
        return false;            // 20261031 ZJH 契约是绝不抛：按失败处理
    }
}

// 20261111 ZJH 只有内参层的点级映射（原来的标定板模式）：原始像素 → 世界平面上的 mm。失败写 NaN 返回假，绝不抛异常
bool CalibTable::plateToWorld(double dRow, double dCol, double* pXMm, double* pYMm) const {
    if (pXMm) *pXMm = kNaN;  // 20261111 ZJH 先写 NaN
    if (pYMm) *pYMm = kNaN;  // 20261111 ZJH 同上
    if (!m_intr.bPresent) return false;  // 20261111 ZJH 没有内参层：换不了
    try {                    // 20261111 ZJH HALCON 运算可能抛异常
        HTuple htX, htY;     // 20261031 ZJH 世界坐标输出
        // HALCON 偏差：Scale 是**目标单位有多少米**（'mm' 等价于 0.001），不是乘上去的因子。
        // 传数字而不传字符串：字符串拼错时 HALCON 报的错与单位无关、很难联想到这里
        m_hoCamPar.ImagePointsToWorldPlane(m_hoPose, HTuple(dRow), HTuple(dCol), HTuple(kMeterPerMm), &htX, &htY);
        if (htX.Length() < 1 || htY.Length() < 1) return false;  // 20261031 ZJH 没有结果：失败
        const double dX = htX.D();  // 20261031 ZJH X（mm）
        const double dY = htY.D();  // 20261031 ZJH Y（mm）
        if (!std::isfinite(dX) || !std::isfinite(dY)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pXMm) *pXMm = dX;  // 20261031 ZJH 调用方要才写回
        if (pYMm) *pYMm = dY;  // 20261031 ZJH 同上
        return true;           // 20261031 ZJH 换算成功
    } catch (HException&) {    // 20261031 ZJH HALCON 抛了异常
        return false;          // 20260913 ZJH 契约是「绝不抛」：算子在运行路径上调它
    }
}

// 20261111 ZJH 只有内参层的反向映射：世界平面上的 mm → 原始像素
bool CalibTable::plateFromWorld(double dXMm, double dYMm, double* pRow, double* pCol) const {
    if (pRow) *pRow = kNaN;  // 20261111 ZJH 先写 NaN
    if (pCol) *pCol = kNaN;  // 20261111 ZJH 同上
    if (!m_intr.bPresent) return false;  // 20261111 ZJH 没有内参层：换不了
    try {                    // 20261031 ZJH HALCON 运算可能抛异常
        // 20260913 ZJH 三步：mm → m（HALCON 位姿的平移分量是米）；世界点经位姿变到**相机坐标系**；
        // 再由内参投影成像素。位姿本身就是「世界平面在相机坐标系下的位姿」，所以方向正好是世界→相机，不用求逆
        double dCamY = 0.0, dCamZ = 0.0;
        // 20261031 ZJH 世界点（米）变到相机坐标系
        const double dCamX = m_hoWorldToCam.AffineTransPoint3d(dXMm * kMeterPerMm, dYMm * kMeterPerMm, 0.0,
                                                               &dCamY, &dCamZ);
        HTuple htRow, htCol;  // 20261031 ZJH 投影出的像素行列
        m_hoCamPar.Project3dPoint(HTuple(dCamX), HTuple(dCamY), HTuple(dCamZ), &htRow, &htCol);  // 20261031 ZJH 按内参投影成像素
        if (htRow.Length() < 1 || htCol.Length() < 1) return false;  // 20261031 ZJH 没有结果：失败
        const double dRow = htRow.D();     // 20261031 ZJH 投影出的像素行
        const double dCol = htCol.D();     // 20261031 ZJH 投影出的像素列
        if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pRow) *pRow = dRow;  // 20261031 ZJH 调用方要才写回
        if (pCol) *pCol = dCol;  // 20261031 ZJH 同上
        return true;             // 20261031 ZJH 换算成功
    } catch (HException&) {      // 20261031 ZJH HALCON 抛了异常
        return false;            // 20261031 ZJH 契约是绝不抛：按失败处理
    }
}

// 20261031 ZJH 在整幅图上撒网格逐点精确映射，最小二乘拟一个仿射当一阶近似
bool CalibTable::fitApproxAffineOnGrid(QString* pErr) {
    if (!m_intr.bPresent) {  // 20261111 ZJH 防御：撒网格要图幅，图幅来自内参层
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "没有内参层，无法拟一阶近似");
        return false;        // 20261111 ZJH 拒
    }
    // 20260913 ZJH 在整幅图上撒 5×5 网格，逐点走**精确**映射，再最小二乘拟一个仿射。
    // 为什么不用四个角：角点落在畸变最大处，只用它们会把整幅图的近似往边缘拉偏；均匀网格才是「整幅图上的一阶近似」
    constexpr int kGrid = 5;
    QVector<double> vecRow, vecCol, vecX, vecY;  // 20261031 ZJH 网格点的像素行列与世界坐标
    vecRow.reserve(kGrid * kGrid); vecCol.reserve(kGrid * kGrid);  // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
    vecX.reserve(kGrid * kGrid);   vecY.reserve(kGrid * kGrid);    // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
    const double dMaxRow = m_intr.plate.nImageHeight - 1.0;        // 20261031 ZJH 最后一行的坐标
    const double dMaxCol = m_intr.plate.nImageWidth - 1.0;         // 20261031 ZJH 最后一列的坐标
    for (int i = 0; i < kGrid; ++i) {  // 20261031 ZJH 网格行
        for (int j = 0; j < kGrid; ++j) {  // 20261031 ZJH 网格列
            const double dRow = dMaxRow * i / (kGrid - 1);         // 20261031 ZJH 网格点的行坐标
            const double dCol = dMaxCol * j / (kGrid - 1);         // 20261031 ZJH 网格点的列坐标
            double dX = 0.0, dY = 0.0;     // 20261031 ZJH 该点的世界坐标
            // 20260913 ZJH 个别网格点映射失败（极端畸变下会有）就跳过，不让整套标定因为一个角点报废
            if (!pixelToWorldMm(dRow, dCol, &dX, &dY)) continue;
            vecRow.push_back(dRow); vecCol.push_back(dCol);  // 20261031 ZJH 记下像素行列
            vecX.push_back(dX);     vecY.push_back(dY);      // 20261031 ZJH 记下世界坐标
        }
    }
    if (vecRow.size() < 3) {  // 20261031 ZJH 映射成功的点不到 3 个：拟不了仿射
        // 20261031 ZJH 报出映射成功的点数
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "整幅图上只有 %1 个点映射成功，无法拟一阶近似")
                              .arg(vecRow.size());
        return false;         // 20261031 ZJH 拒
    }
    try {                     // 20261031 ZJH HALCON 拟合可能抛异常
        // 20261031 ZJH 网格点的像素坐标对世界坐标，最小二乘拟一个仿射
        m_hoApprox.VectorToHomMat2d(calibVecToTuple(vecRow), calibVecToTuple(vecCol), calibVecToTuple(vecX), calibVecToTuple(vecY));
    } catch (HException& e) {  // 20261031 ZJH HALCON 拟合失败
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "一阶近似拟合失败：%1")
                              .arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 拒
    }
    return true;       // 20261031 ZJH 拟好了
}

// 20261031 ZJH 某像素处的雅可比行列式（mm 平方每像素平方），中心差分求导。fn = 要求导的「像素到世界」
bool CalibTable::jacobianDetOf(const PixelToWorldFn& fn, double dRow, double dCol, double* pDet) {
    if (pDet) *pDet = 0.0;  // 20261031 ZJH 先写 0，失败路径上调用方不必自己清
    double dXrp = 0.0, dYrp = 0.0, dXrm = 0.0, dYrm = 0.0, dXcp = 0.0, dYcp = 0.0, dXcm = 0.0, dYcm = 0.0;  // 20261031 ZJH 行、列两个方向前后各挪半步的四个世界坐标
    // 20260913 ZJH 中心差分：四次精确映射换一个二阶精度的导数，比前向差分（一阶）明显准，代价只多两次
    if (!fn(dRow + kJacStepPx, dCol, &dXrp, &dYrp)) return false;
    if (!fn(dRow - kJacStepPx, dCol, &dXrm, &dYrm)) return false;  // 20261031 ZJH 行方向往回半步
    if (!fn(dRow, dCol + kJacStepPx, &dXcp, &dYcp)) return false;  // 20261031 ZJH 列方向往前半步
    if (!fn(dRow, dCol - kJacStepPx, &dXcm, &dYcm)) return false;  // 20261031 ZJH 列方向往回半步
    const double dStep = 2.0 * kJacStepPx;            // 20261031 ZJH 前后两点的像素间距
    const double dXdRow = (dXrp - dXrm) / dStep;      // ∂X/∂row
    const double dYdRow = (dYrp - dYrm) / dStep;      // ∂Y/∂row
    const double dXdCol = (dXcp - dXcm) / dStep;      // ∂X/∂col
    const double dYdCol = (dYcp - dYcm) / dStep;      // ∂Y/∂col
    const double dDet = dXdRow * dYdCol - dXdCol * dYdRow;  // 20261031 ZJH 雅可比行列式
    if (!std::isfinite(dDet)) return false;                 // 20261031 ZJH 算出非有限数：失败
    if (pDet) *pDet = dDet;  // 20261031 ZJH 调用方要结果才写回
    return true;             // 20261031 ZJH 算出来了
}

// 20261031 ZJH 按映射层回算九点的点对残差，正反两个方向都记（用映射层自己的点级映射：点对里存的就是这层建立时用的坐标）
CalibResidual CalibTable::computePointResidual() const {
    CalibResidual res;  // 20261031 ZJH 残差报告
    double dSumSqMm = 0.0, dSumSqPx = 0.0;  // 20261031 ZJH 物理残差与像素残差的平方和
    for (const CalibPointPair& p : m_map.vecPoints) {  // 20261031 ZJH 逐个点对回算
        double dX = 0.0, dY = 0.0;                 // 20261031 ZJH 像素正向换到的世界坐标
        if (!mapToWorld(p.dRow, p.dCol, &dX, &dY)) continue;  // 20261031 ZJH 换不了就跳过
        double dRow = 0.0, dCol = 0.0;             // 20261031 ZJH 世界反向换回的像素坐标
        if (!mapFromWorld(p.dXMm, p.dYMm, &dRow, &dCol)) continue;  // 20261031 ZJH 换不了就跳过
        // 20260913 ZJH 正反两个方向都记：像素残差用来跟「<0.05 px」这类通用门槛比，
        // 物理残差才是现场关心的「这套标定能保证多少 µm」。只报一个方向会让另一头的问题看不见
        const double dErrMm = std::hypot(dX - p.dXMm, dY - p.dYMm);
        const double dErrPx = std::hypot(dRow - p.dRow, dCol - p.dCol);  // 20261031 ZJH 像素残差（px）
        dSumSqMm += dErrMm * dErrMm;  // 20261031 ZJH 累加物理残差平方
        dSumSqPx += dErrPx * dErrPx;  // 20261031 ZJH 累加像素残差平方
        res.dMaxMm = std::max(res.dMaxMm, dErrMm);                       // 20261031 ZJH 更新物理残差最大值
        res.dMaxPx = std::max(res.dMaxPx, dErrPx);                       // 20261031 ZJH 更新像素残差最大值
        ++res.nCount;                 // 20261031 ZJH 正反都换算成功的点又多一个
    }
    if (res.nCount > 0) {             // 20261031 ZJH 有点才算均方根
        res.dRmsMm = std::sqrt(dSumSqMm / res.nCount);  // 20261031 ZJH 物理残差均方根
        res.dRmsPx = std::sqrt(dSumSqPx / res.nCount);  // 20261031 ZJH 像素残差均方根
    }
    return res;  // 20261031 ZJH 返回残差报告
}

// ============================================================================
// abi::ICalibView
// ============================================================================

// 20261111 ZJH 映射层过期：基于去畸变像素、但此刻没有内参层或内参指纹与它记的不一致
bool CalibTable::mappingStale() const {
    if (m_map.eMode == CalibMode::None || m_map.eBasis != CalibMapBasis::Undistorted) return false;  // 20261111 ZJH 没有映射层 / 基于原始像素：不存在过期
    // 20261111 ZJH 内参没了、指纹对不上（内参重做过 / 文件被手改），或这份内参去不了畸变（叠不了就不能当原始像素算，否则静默地错）
    return !m_intr.bPresent || m_map.strIntrFp != m_strIntrFp || !m_bUndistOk;
}

// 20261111 ZJH 运行时是否叠用内参去畸变：映射基于去畸变像素、没过期、且这份内参去得了畸变
bool CalibTable::mappingUsesIntrinsics() const {
    if (m_map.eMode == CalibMode::None || m_map.eBasis != CalibMapBasis::Undistorted) return false;  // 20261111 ZJH 没有映射层 / 基于原始像素：不叠
    return !mappingStale();   // 20261111 ZJH 没过期（含「去得了畸变」）就叠
}

// 20261111 ZJH 有没有可用的标定：见头文件注释
bool CalibTable::hasScale() const {
    if (m_map.eMode != CalibMode::None) return !mappingStale();  // 20261111 ZJH 有映射层：没过期才可用（过期不许静默算）
    return m_intr.bPresent;  // 20261111 ZJH 只有内参层：可用；什么都没有：不可用
}

double CalibTable::mmPerPixel() const {
    // 20260913 ZJH 没有标定时返回 0 而不是 NaN：hasScale() 已经说了「没有」，这里再给个 NaN 只会让
    // 忘记判 hasScale 的调用方把 NaN 传播出去；0 至少在下游一眼看得出不对
    if (!hasScale()) return 0.0;
    return m_map.eMode != CalibMode::None ? m_dMapNominal : m_dIntrNominal;  // 20261111 ZJH 有映射层取它的标称比例，否则取内参层的
}

// 20261031 ZJH 是否有非线性成分：投影的九点、只有内参层、或映射叠用了内参去畸变是，比例与仿射九点不是
bool CalibTable::nonlinear() const {
    if (!hasScale()) return false;   // 20261111 ZJH 没有可用的标定：没有非线性可言
    if (m_map.eMode != CalibMode::None) {  // 20261111 ZJH 有映射层
        if (mappingUsesIntrinsics()) return true;  // 20261111 ZJH 叠用了去畸变：含畸变校正
        // 20260913 ZJH Scale 与 NPoint(仿射) 下矩阵就是模型本身，精确；投影九点矩阵只是一阶近似
        return m_map.eMode == CalibMode::NPoint && m_map.bProjective;
    }
    return true;   // 20261111 ZJH 只有内参层（原来的 Plate 模式）：非线性
}

// 20261111 ZJH 标定不可用的人话原因（P3：映射基于去畸变像素、但内参变了 / 没了）
QString CalibTable::unusableReason() const {
    if (!mappingStale()) return QString();   // 20261111 ZJH 可用或根本没有标定：没有要说的
    if (!m_intr.bPresent) {   // 20261111 ZJH 内参层没有了
        return QCoreApplication::translate("CalibTable", "内参层没有了，映射要重做：这份映射是在按内参去畸变后的像素上做的，现在没有内参可去畸变");
    }
    if (m_map.strIntrFp == m_strIntrFp) {   // 20261111 ZJH 指纹一致却去不了畸变（这个镜头型号没有去畸变的内参）：映射只能重做成基于原始像素
        return QCoreApplication::translate("CalibTable", "这份内参去不了畸变，映射要重做（基于原始像素）");
    }
    // 20261111 ZJH 内参还在、但与做映射时的不一致（内参重做过）
    return QCoreApplication::translate("CalibTable", "内参变了，映射要重做：这份映射是按旧内参去畸变后做的，与现在的内参对不上");
}

// 20261111 ZJH 两层的叠用情况：叠用中 / 映射没和内参叠用 / 映射要重做；只有一层或都没有时没有「叠不叠用」可说，返回空
QString CalibTable::layerNote() const {
    // 20261111 ZJH 评审 I1：过期要先判——映射基于去畸变像素、内参层被清掉时 m_intr 已不在，原来先判「只有一层」就返回空，
    // 图像源页因此误报「标定文件没装载」、向导层说明也不提要重做
    if (mappingStale()) return unusableReason();                                // 20261111 ZJH 过期：说要重做
    if (!m_intr.bPresent || m_map.eMode == CalibMode::None) return QString();   // 20261111 ZJH 只有一层或都没有
    if (m_map.eBasis == CalibMapBasis::Raw) {   // 20261111 ZJH 两层都有，但映射是在没有内参时做的
        return QCoreApplication::translate("CalibTable", "映射是在没有内参时做的，没有和内参叠用；把映射重做一次就能叠用");
    }
    return QCoreApplication::translate("CalibTable", "内参与映射叠用：先按内参去畸变，再套映射");   // 20261111 ZJH 叠用中
}

// 20261111 ZJH 一句状态说明：比例 X ≠ Y 时两个比例都写（标称比例只是几何平均），两层都有时接上叠用情况；没有要说的返回空
QString CalibTable::statusNote() const {
    QStringList lstParts;  // 20261111 ZJH 要说的几句
    if (m_map.eMode == CalibMode::Scale && m_map.dSx != m_map.dSy) {   // 20261111 ZJH 手填 / 量出的 X、Y 不同：界面上的单个数是几何平均，两个真值在这里
        lstParts << QCoreApplication::translate("CalibTable", "比例 X %1 / Y %2 mm/px").arg(m_map.dSx, 0, 'g', 6).arg(m_map.dSy, 0, 'g', 6);
    }
    const QString strLayer = layerNote();   // 20261111 ZJH 两层的叠用情况
    if (!strLayer.isEmpty()) lstParts << strLayer;
    // 20261111 ZJH P4：复制来的标定标明来源与时刻，方便日后区分是不是真标的
    if (!m_strCopiedCamera.isEmpty()) {
        QString strWhen = m_strCopiedTime;   // 20261111 ZJH 复制时刻（ISO 文本）
        const QDateTime dt = QDateTime::fromString(m_strCopiedTime, Qt::ISODate);
        if (dt.isValid()) strWhen = dt.toString(QStringLiteral("yyyy-MM-dd HH:mm"));   // 20261111 ZJH 写成给人看的
        lstParts << QCoreApplication::translate("CalibTable", "复制自 %1（%2）").arg(m_strCopiedCamera, strWhen);
    }
    return lstParts.join(QCoreApplication::translate("CalibTable", "；"));   // 20261111 ZJH 一并交回
}

// 20261031 ZJH 内参层下算原图到校正图的映射（20261111 ZJH 只看内参层，与映射层无关），按图幅缓存，失败时经 pWhy 带回原因
bool CalibTable::rectifyMap(int nImgW, int nImgH, abi::RectifyMap* pOut, QString* pWhy) const {
    auto bad = [pWhy](const QString& s) {   // 20261021 ZJH 写原因、返回假
        if (pWhy) *pWhy = s;                // 20261031 ZJH 调用方要原因才写
        return false;                       // 20261031 ZJH 失败
    };
    // 20261021 ZJH 只有内参层有内参与位姿（比例 / 点对模式只有平面映射，去不了畸变，取舍 C-e）
    // 20261111 ZJH 两层共存后：有内参层就能做，映射层是什么、过没过期都无关
    // 20261031 ZJH 没有内参层：没有内参与位姿，拒
    if (!m_intr.bPresent) return bad(QCoreApplication::translate("CalibTable", "这个工位的标定没有内参与位姿（要用标定板标定）"));
    // 20261031 ZJH 图幅太小：拒
    if (nImgW <= 1 || nImgH <= 1) return bad(QCoreApplication::translate("CalibTable", "图幅不对：%1 × %2").arg(nImgW).arg(nImgH));
    // 20261021 ZJH Q16c 评审 A-4：内参（主点、像元）是按标定时的传感器坐标定的，上游裁切 / 缩放 / binning 过的图套上去会静默算错——图幅不同就拒
    if (nImgW != m_intr.plate.nImageWidth || nImgH != m_intr.plate.nImageHeight) {
        // 20261031 ZJH 报出两次的图幅，提示要接相机原图
        return bad(QCoreApplication::translate("CalibTable", "图幅 %1 × %2 与标定时的 %3 × %4 不同（上游裁切或缩放过？）：按标定校正要接相机原图")
                       .arg(nImgW).arg(nImgH).arg(m_intr.plate.nImageWidth).arg(m_intr.plate.nImageHeight));
    }
    const std::shared_ptr<RectifyCache> pCache = m_pRectCache;   // 20261021 ZJH 拿住这一份（模型被换掉时旧缓存照样活着）
    std::lock_guard<std::mutex> lock(pCache->mtx);                        // 20261031 ZJH 锁住这份缓存再查再填，防多处同时调用时读写交错
    if (pCache->bValid && pCache->nW == nImgW && pCache->nH == nImgH) {   // 20261021 ZJH 命中：同图幅不重算
        if (pOut) *pOut = pCache->map;  // 20261031 ZJH 调用方要结果才拷
        return true;                    // 20261031 ZJH 用缓存
    }
    try {  // 20261031 ZJH HALCON 运算可能抛异常
        // 20261021 ZJH ① 中心与中心旁一个像素、原图四条边（每边等距 17 点，含四角）投到世界平面（mm）：
        //   中心那一像素定像素尺寸（分辨率与原图相当）；四条边定画幅——只取四角时枕形畸变（κ > 0）往外鼓的边中段会被切掉（Q16c 评审 A-5）
        const double dW1 = static_cast<double>(nImgW - 1), dH1 = static_cast<double>(nImgH - 1);             // 20261031 ZJH 宽减一是最后一列的坐标，高减一是最后一行的坐标
        const double dCr = 0.5 * dH1, dCc = 0.5 * dW1;   // 20261021 ZJH 图中心
        HTuple htRows, htCols;  // 20261031 ZJH 要投到世界平面的像素点
        for (const auto& rc : {std::pair<double, double>{dCr, dCc}, {dCr, dCc + 1.0}, {dCr + 1.0, dCc}}) {   // 20261021 ZJH 前三个：中心与两个邻点
            htRows.Append(rc.first);       // 20261031 ZJH 采样点的行坐标
            htCols.Append(rc.second);      // 20261031 ZJH 采样点的列坐标
        }
        constexpr int kEdgeSamples = 17;   // 20261021 ZJH 每条边的采样点数（含两端）
        for (int i = 0; i < kEdgeSamples; ++i) {   // 20261021 ZJH 上 / 下 / 左 / 右四条边
            const double t = static_cast<double>(i) / (kEdgeSamples - 1);  // 20261031 ZJH 沿边的位置比例，0 到 1
            // 20261031 ZJH 四条边上各取一点：上边、下边、左边、右边
            for (const auto& rc : {std::pair<double, double>{0.0, t * dW1}, {dH1, t * dW1}, {t * dH1, 0.0}, {t * dH1, dW1}}) {
                htRows.Append(rc.first);           // 20261031 ZJH 边点的行坐标
                htCols.Append(rc.second);          // 20261031 ZJH 边点的列坐标
            }
        }
        HTuple htX, htY;   // 20261021 ZJH 世界坐标（mm：Scale 传「目标单位有多少米」）
        m_hoCamPar.ImagePointsToWorldPlane(m_hoPose, htRows, htCols, HTuple(kMeterPerMm), &htX, &htY);  // 20261031 ZJH 全部采样点投到世界平面（mm）
        // 20261031 ZJH 投回的点不全：拒
        if (htX.Length() < htRows.Length()) return bad(QCoreApplication::translate("CalibTable", "图角投不到世界平面"));
        double dMinX = htX[3].D(), dMaxX = dMinX, dMinY = htY[3].D(), dMaxY = dMinY;                    // 20261031 ZJH 外接框的初值取第 4 个点（第一个边点）
        for (Hlong i = 4; i < htX.Length(); ++i) {   // 20261021 ZJH 边上各点的外接框
            dMinX = std::min(dMinX, htX[i].D());     // 20261031 ZJH 更新最小 X
            dMaxX = std::max(dMaxX, htX[i].D());     // 20261031 ZJH 更新最大 X
            dMinY = std::min(dMinY, htY[i].D());     // 20261031 ZJH 更新最小 Y
            dMaxY = std::max(dMaxY, htY[i].D());     // 20261031 ZJH 更新最大 Y
        }
        const double dPxCol = std::hypot(htX[1].D() - htX[0].D(), htY[1].D() - htY[0].D());   // 20261021 ZJH 中心处沿列一个像素的世界长度
        const double dPxRow = std::hypot(htX[2].D() - htX[0].D(), htY[2].D() - htY[0].D());   // 20261021 ZJH 沿行
        double dPx = 0.5 * (dPxCol + dPxRow);                                                   // 20261021 ZJH 校正图的像素尺寸（mm / px）
        // 20261031 ZJH 像素尺寸或画幅算出非法值
        if (!(dPx > 0.0) || !std::isfinite(dPx) || !std::isfinite(dMaxX - dMinX) || !std::isfinite(dMaxY - dMinY)) {
            return bad(QCoreApplication::translate("CalibTable", "算不出校正图的像素尺寸（位姿不对？）"));        // 20261031 ZJH 报出原因
        }
        // 20261021 ZJH ② 画幅：外接框按像素尺寸铺开。每边封顶 8192，总像素封顶原图的 1.5 倍（双线性映射每像素约 12 字节，
        //   斜拍撑到 8192² 时一张映射近 800 MB，Q16c 评审 A-3）——超了就把像素放大到装得下
        constexpr double kMaxSide = 8192.0;
        constexpr double kMaxAreaFactor = 1.5;  // 20261031 ZJH 总像素上限是原图的几倍
        dPx = std::max({dPx, (dMaxX - dMinX) / (kMaxSide - 1.0), (dMaxY - dMinY) / (kMaxSide - 1.0)});      // 20261031 ZJH 每边不超过 8192 像素：必要时把像素放大
        const double dAreaCap = kMaxAreaFactor * static_cast<double>(nImgW) * static_cast<double>(nImgH);   // 20261021 ZJH 总像素上限
        const double dArea = ((dMaxX - dMinX) / dPx + 1.0) * ((dMaxY - dMinY) / dPx + 1.0);                 // 20261021 ZJH 按当前像素尺寸的画幅
        if (dArea > dAreaCap) dPx *= std::sqrt(dArea / dAreaCap);   // 20261021 ZJH 两边同比放大像素
        const int nOutW = static_cast<int>(std::ceil((dMaxX - dMinX) / dPx)) + 1;  // 20261031 ZJH 校正图宽
        const int nOutH = static_cast<int>(std::ceil((dMaxY - dMinY) / dPx)) + 1;  // 20261031 ZJH 校正图高
        // 20261021 ZJH ③ 位姿原点挪到外接框左上角（米）：校正图的 (0, 0) 对着世界 (minX, minY)
        const HPose hoPoseShifted = m_hoPose.SetOriginPose(dMinX * kMeterPerMm, dMinY * kMeterPerMm, 0.0);
        HImage hoMap;  // 20261031 ZJH 映射图
        // 20261031 ZJH 生成原图到世界平面的双线性映射图
        hoMap.GenImageToWorldPlaneMap(m_hoCamPar, hoPoseShifted, nImgW, nImgH, nOutW, nOutH, HTuple(dPx * kMeterPerMm), "bilinear");
        abi::RectifyMap m;  // 20261031 ZJH 交出去的映射结果
        m.hoMap = hoMap;    // 20261031 ZJH 映射图
        m.nWidth = nOutW;   // 20261031 ZJH 校正图宽
        m.nHeight = nOutH;  // 20261031 ZJH 校正图高
        m.dPixelMm = dPx;              // 20261031 ZJH 校正图每像素多少毫米
        m.dOriginRow = -dMinY / dPx;   // 20261021 ZJH 世界原点在校正图里的位置
        m.dOriginCol = -dMinX / dPx;   // 20261031 ZJH 世界原点在校正图里的列位置
        pCache->map = m;               // 20261031 ZJH 存进缓存
        pCache->nW = nImgW;            // 20261031 ZJH 缓存对应的图宽
        pCache->nH = nImgH;            // 20261031 ZJH 缓存对应的图高
        pCache->bValid = true;         // 20261031 ZJH 缓存有效
        if (pOut) *pOut = m;           // 20261031 ZJH 调用方要结果才拷
        return true;                   // 20261031 ZJH 算好了
    } catch (HException& e) {          // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        return bad(QCoreApplication::translate("CalibTable", "算校正映射失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}

// 20261031 ZJH 像素坐标精确换到世界坐标（mm），失败时输出 NaN 并返回假，绝不抛异常
bool CalibTable::pixelToWorldMm(double dRow, double dCol, double* pXMm, double* pYMm) const {
    if (pXMm) *pXMm = kNaN;                       // 20260913 ZJH 先写 NaN：失败路径上调用方不必自己清
    if (pYMm) *pYMm = kNaN;                       // 20261031 ZJH 同上
    if (!hasScale()) return false;                // 20261111 ZJH 没有可用的标定（没有 / 映射过期）：换不了
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261031 ZJH 输入非有限数：换不了
    try {  // 20261031 ZJH HALCON 运算可能抛异常
        double dX = kNaN, dY = kNaN;              // 20261031 ZJH 换算结果
        if (m_map.eMode != CalibMode::None) {     // 20261111 ZJH 有映射层：套映射（基于去畸变像素的先按内参去畸变，再套）
            double dMapRow = dRow, dMapCol = dCol;   // 20261111 ZJH 喂给映射层的像素：基于原始像素的就是原样
            if (mappingUsesIntrinsics() && !undistortPixel(dRow, dCol, &dMapRow, &dMapCol)) return false;  // 20261111 ZJH 叠用：先去畸变，去不了就失败
            if (!mapToWorld(dMapRow, dMapCol, &dX, &dY)) return false;  // 20261111 ZJH 套映射
        } else if (!plateToWorld(dRow, dCol, &dX, &dY)) {   // 20261111 ZJH 只有内参层：走内参加位姿（原来的标定板模式）
            return false;
        }
        if (!std::isfinite(dX) || !std::isfinite(dY)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pXMm) *pXMm = dX;  // 20261031 ZJH 调用方要才写回
        if (pYMm) *pYMm = dY;  // 20261031 ZJH 同上
        return true;           // 20261031 ZJH 换算成功
    } catch (HException&) {                        // 20261031 ZJH HALCON 抛了异常
        return false;                              // 20260913 ZJH 契约是「绝不抛」：算子在运行路径上调它
    }
}

// 20261031 ZJH 世界坐标（mm）精确换回像素坐标，失败时输出 NaN 并返回假，绝不抛异常
bool CalibTable::worldMmToPixel(double dXMm, double dYMm, double* pRow, double* pCol) const {
    if (pRow) *pRow = kNaN;  // 20261031 ZJH 先写 NaN，失败路径上调用方不必自己清
    if (pCol) *pCol = kNaN;  // 20261031 ZJH 同上
    if (!hasScale()) return false;  // 20261111 ZJH 没有可用的标定：换不了
    if (!std::isfinite(dXMm) || !std::isfinite(dYMm)) return false;  // 20261031 ZJH 输入非有限数：换不了
    try {                    // 20261031 ZJH HALCON 运算可能抛异常
        double dRow = kNaN, dCol = kNaN;          // 20261031 ZJH 换算结果
        if (m_map.eMode != CalibMode::None) {     // 20261111 ZJH 有映射层：先反向套映射，基于去畸变像素的再加畸变回到原始像素
            if (!mapFromWorld(dXMm, dYMm, &dRow, &dCol)) return false;  // 20261111 ZJH 反向映射
            if (mappingUsesIntrinsics()) {        // 20261111 ZJH 叠用：得到的是去畸变后的像素，加上畸变才是原图上的位置
                double dRawRow = kNaN, dRawCol = kNaN;   // 20261111 ZJH 加畸变后的原始像素
                if (!distortPixel(dRow, dCol, &dRawRow, &dRawCol)) return false;  // 20261111 ZJH 加不了畸变：失败
                dRow = dRawRow; dCol = dRawCol;   // 20261111 ZJH 换成原始像素
            }
        } else if (!plateFromWorld(dXMm, dYMm, &dRow, &dCol)) {   // 20261111 ZJH 只有内参层：世界到相机再投影
            return false;
        }
        if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261031 ZJH 结果非有限：失败
        if (pRow) *pRow = dRow;  // 20261031 ZJH 调用方要才写回
        if (pCol) *pCol = dCol;  // 20261031 ZJH 同上
        return true;             // 20261031 ZJH 换算成功
    } catch (HException&) {      // 20261031 ZJH HALCON 抛了异常
        return false;            // 20261031 ZJH 契约是绝不抛：按失败处理
    }
}

// 20261111 ZJH 原始像素 → 去畸变后的像素：同一份内参把畸变系数置 0，其余不变（change_radial_distortion_points）
bool CalibTable::undistortPixel(double dRow, double dCol, double* pRow, double* pCol) const {
    if (pRow) *pRow = kNaN;  // 20261111 ZJH 先写 NaN
    if (pCol) *pCol = kNaN;  // 20261111 ZJH 同上
    if (!m_intr.bPresent || !m_bUndistOk) return false;  // 20261111 ZJH 没有内参层 / 该型号去不了畸变
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261111 ZJH 输入非有限数
    try {  // 20261111 ZJH HALCON 运算可能抛异常
        HTuple htRow, htCol;   // 20261111 ZJH 去畸变后的行列
        // 20261111 ZJH 按 CamParamIn（原内参）把像素投到像平面、再按 CamParamOut（无畸变内参）投回像素：这就是「去畸变」
        m_hoCamPar.ChangeRadialDistortionPoints(HTuple(dRow), HTuple(dCol), m_hoCamParUndist, &htRow, &htCol);
        if (htRow.Length() < 1 || htCol.Length() < 1) return false;  // 20261111 ZJH 没有结果
        const double dR = htRow.D(), dC = htCol.D();   // 20261111 ZJH 结果
        if (!std::isfinite(dR) || !std::isfinite(dC)) return false;  // 20261111 ZJH 结果非有限：失败
        if (pRow) *pRow = dR;  // 20261111 ZJH 调用方要才写回
        if (pCol) *pCol = dC;  // 20261111 ZJH 同上
        return true;           // 20261111 ZJH 去好了
    } catch (HException&) {    // 20261111 ZJH HALCON 抛了异常
        return false;          // 20261111 ZJH 契约是绝不抛
    }
}

// 20261111 ZJH 去畸变后的像素 → 原始像素：目标与来源内参对调（无畸变内参 → 原内参）
bool CalibTable::distortPixel(double dRow, double dCol, double* pRow, double* pCol) const {
    if (pRow) *pRow = kNaN;  // 20261111 ZJH 先写 NaN
    if (pCol) *pCol = kNaN;  // 20261111 ZJH 同上
    if (!m_intr.bPresent || !m_bUndistOk) return false;  // 20261111 ZJH 没有内参层 / 该型号去不了畸变
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) return false;  // 20261111 ZJH 输入非有限数
    try {  // 20261111 ZJH HALCON 运算可能抛异常
        HTuple htRow, htCol;   // 20261111 ZJH 加畸变后的行列
        m_hoCamParUndist.ChangeRadialDistortionPoints(HTuple(dRow), HTuple(dCol), m_hoCamPar, &htRow, &htCol);
        if (htRow.Length() < 1 || htCol.Length() < 1) return false;  // 20261111 ZJH 没有结果
        const double dR = htRow.D(), dC = htCol.D();   // 20261111 ZJH 结果
        if (!std::isfinite(dR) || !std::isfinite(dC)) return false;  // 20261111 ZJH 结果非有限：失败
        if (pRow) *pRow = dR;  // 20261111 ZJH 调用方要才写回
        if (pCol) *pCol = dC;  // 20261111 ZJH 同上
        return true;           // 20261111 ZJH 加好了
    } catch (HException&) {    // 20261111 ZJH HALCON 抛了异常
        return false;          // 20261111 ZJH 契约是绝不抛
    }
}

// 20261031 ZJH 某点处、某方向一段像素长度换成毫米：两端点各自精确映射后求距离
double CalibTable::lengthMmAt(double dRow, double dCol, double dLenPx, double dDirRad) const {
    if (!hasScale()) return kNaN;  // 20261111 ZJH 没有可用的标定：返回 NaN
    // 20261031 ZJH 输入有非有限数：返回 NaN
    if (!std::isfinite(dRow) || !std::isfinite(dCol) || !std::isfinite(dLenPx) || !std::isfinite(dDirRad)) return kNaN;
    // 20260913 ZJH 把这一段的两个端点**各自精确映到世界**再求距离，不走局部雅可比。
    // 同样的代价（两次映射 vs 四次），结果却是精确的：物理上直的边在图上被畸变弯了，但两个端点的世界坐标
    // 仍然是那条边的两端，弦长就是真长度。跨越大畸变区时这一条比雅可比近似明显更准。
    // 20261111 ZJH 比例 X ≠ Y 时方向自然生效：两端点各自映到世界，ΔX = sx·Δcol、ΔY = sy·Δrow，弦长 = √((sx·Δcol)² + (sy·Δrow)²)
    const double dHalf = 0.5 * std::fabs(dLenPx);  // 20261031 ZJH 半长（像素）
    // 20260913 ZJH 角度约定与拟合直线/位置修正同源：行向下为正，所以方向向量的行分量取负
    const double dDRow = -std::sin(dDirRad) * dHalf;
    const double dDCol = std::cos(dDirRad) * dHalf;  // 20261031 ZJH 方向向量的列分量
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;  // 20261031 ZJH 两端点的世界坐标
    if (!pixelToWorldMm(dRow - dDRow, dCol - dDCol, &dX1, &dY1)) return kNaN;  // 20261031 ZJH 一端映射失败：返回 NaN
    if (!pixelToWorldMm(dRow + dDRow, dCol + dDCol, &dX2, &dY2)) return kNaN;  // 20261031 ZJH 另一端映射失败：返回 NaN
    return std::hypot(dX2 - dX1, dY2 - dY1);            // 20261031 ZJH 两端点的世界距离就是长度（mm）
}

// 20261031 ZJH 某点处一块像素面积换成平方毫米：乘该点的雅可比行列式
double CalibTable::areaMm2At(double dRow, double dCol, double dAreaPx2) const {
    if (!hasScale()) return kNaN;  // 20261111 ZJH 没有可用的标定：返回 NaN
    // 20261031 ZJH 输入有非有限数：返回 NaN
    if (!std::isfinite(dRow) || !std::isfinite(dCol) || !std::isfinite(dAreaPx2)) return kNaN;
    // 20260913 ZJH 面积没有方向，锚点处的雅可比行列式就是完整的一阶答案（面积的一阶量本来就是行列式）。
    // 这里确实是**局部近似**：斑点横跨大畸变区时会有偏差，要精确得把轮廓逐点映射后再算面积（节点层的事）。
    // 20261111 ZJH 比例 X ≠ Y 时行列式 = sx·sy（面积乘 sx·sy）；叠用内参去畸变时求导的是合成后的映射（含去畸变）
    double dDet = 0.0;
    const PixelToWorldFn fnComposite = [this](double dR, double dC, double* pX, double* pY) { return pixelToWorldMm(dR, dC, pX, pY); };  // 20261111 ZJH 对合成映射求导
    if (!jacobianDetOf(fnComposite, dRow, dCol, &dDet)) return kNaN;  // 20261031 ZJH 雅可比算不出：返回 NaN
    return std::fabs(dDet) * dAreaPx2;                 // 20261031 ZJH 面积乘雅可比行列式的绝对值
}

// ============================================================================
// 单位
// ============================================================================

bool CalibTable::unitValid(const QString& strUnit) {
    // 20261031 ZJH 只认毫米与微米两种单位
    return strUnit == QStringLiteral("mm") || strUnit == QStringLiteral("um");
}

// 20261031 ZJH 毫米换成指定单位，微米时乘 1000
double CalibTable::mmToUnit(double dMm, const QString& strUnit) {
    return strUnit == QStringLiteral("um") ? dMm * kUmPerMm : dMm;  // 20261031 ZJH 微米乘 1000，毫米原样
}

// 20261031 ZJH 指定单位换回毫米
double CalibTable::unitToMm(double dValue, const QString& strUnit) {
    return strUnit == QStringLiteral("um") ? dValue / kUmPerMm : dValue;  // 20261031 ZJH 微米除以 1000，毫米原样
}

// ============================================================================
// 文件
// ============================================================================

// 20261111 ZJH 这份标定写成 v1 够不够：单层、比例 X = Y、映射基于原始像素（v1 表达不了两层 / X ≠ Y / 去畸变基准）
bool CalibTable::needsV2() const {
    if (m_intr.bPresent && m_map.eMode != CalibMode::None) return true;   // 20261111 ZJH 两层共存
    if (m_map.eMode == CalibMode::Scale && m_map.dSx != m_map.dSy) return true;   // 20261111 ZJH 比例 X ≠ Y
    if (m_map.eMode != CalibMode::None && m_map.eBasis != CalibMapBasis::Raw) return true;   // 20261111 ZJH 映射基于去畸变像素
    return false;   // 20261111 ZJH v1 够用
}

// 20261111 ZJH 写出：按内容要的最低版本写（用户裁定）——v1 的文件 1.0.0 也读得了，只有真需要的才写 v2
QJsonObject CalibTable::toJson() const {
    QJsonObject o = needsV2() ? toJsonV2() : toJsonV1();   // 20261111 ZJH 按需选格式
    if (!m_strCopiedCamera.isEmpty()) {   // 20261111 ZJH P4：复制来源（老读者当未知键忽略，所以 v1 也能带）
        QJsonObject oc;
        oc.insert(QStringLiteral("camera"), m_strCopiedCamera);
        oc.insert(QStringLiteral("time"), m_strCopiedTime);
        o.insert(QStringLiteral("copiedFrom"), oc);
    }
    return o;   // 20261111 ZJH 交回
}

// 20261111 ZJH P4：读顶层复制来源
void CalibTable::readCopiedFrom(const QJsonObject& o) {
    const QJsonObject oc = o.value(QStringLiteral("copiedFrom")).toObject();   // 20261111 ZJH 没有键 = 空对象
    m_strCopiedCamera = oc.value(QStringLiteral("camera")).toString();
    m_strCopiedTime = oc.value(QStringLiteral("time")).toString();
}

// 20261111 ZJH 老格式（version 1，只写当前那一层）：与 P2 之前逐字段相同，另带可选的 time（老读者忽略）
QJsonObject CalibTable::toJsonV1() const {
    QJsonObject o;   // 20261111 ZJH 标定文件的 JSON
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("mode"), calibModeToString(mode()));   // 20261111 ZJH 当前模式（无 = none）
    o.insert(QStringLiteral("unit"), QStringLiteral("mm"));
    if (m_map.eMode != CalibMode::None) {   // 20261111 ZJH 只有映射层（单层）
        if (!m_map.strNote.isEmpty()) o.insert(QStringLiteral("note"), m_map.strNote);
        if (!m_map.strTime.isEmpty()) o.insert(QStringLiteral("time"), m_map.strTime);
        if (m_map.eMode == CalibMode::Scale) {
            QJsonObject sj;
            sj.insert(QStringLiteral("mmPerPixel"), m_map.dSx);   // 20261111 ZJH X = Y 才会走到这里
            o.insert(QStringLiteral("scale"), sj);
        } else {
            QJsonObject n;
            n.insert(QStringLiteral("projective"), m_map.bProjective);
            QJsonArray arrPts;
            for (const CalibPointPair& p : m_map.vecPoints) {
                QJsonObject po;
                po.insert(QStringLiteral("row"), p.dRow); po.insert(QStringLiteral("col"), p.dCol);
                po.insert(QStringLiteral("x"), p.dXMm); po.insert(QStringLiteral("y"), p.dYMm);
                arrPts.push_back(po);
            }
            n.insert(QStringLiteral("points"), arrPts);
            o.insert(QStringLiteral("nPoint"), n);
        }
        if (m_map.residual.valid()) o.insert(QStringLiteral("residual"), m_map.residual.toJson());
    } else if (m_intr.bPresent) {   // 20261111 ZJH 只有内参层
        if (!m_intr.strNote.isEmpty()) o.insert(QStringLiteral("note"), m_intr.strNote);
        if (!m_intr.strTime.isEmpty()) o.insert(QStringLiteral("time"), m_intr.strTime);
        QJsonObject p;
        p.insert(QStringLiteral("cameraType"), m_intr.plate.strCameraType);
        p.insert(QStringLiteral("camPar"), vecToJsonArray(m_intr.plate.vecCamPar));
        p.insert(QStringLiteral("pose"), vecToJsonArray(m_intr.plate.vecPose));
        p.insert(QStringLiteral("plateDescr"), m_intr.plate.strPlateDescr);
        p.insert(QStringLiteral("imageWidth"), m_intr.plate.nImageWidth);
        p.insert(QStringLiteral("imageHeight"), m_intr.plate.nImageHeight);
        p.insert(QStringLiteral("poseCount"), m_intr.plate.nPoseCount);
        o.insert(QStringLiteral("plate"), p);
        if (m_intr.residual.valid()) o.insert(QStringLiteral("residual"), m_intr.residual.toJson());
    }
    return o;   // 20261111 ZJH 交回
}

// 20261111 ZJH 新格式（version 2）：intrinsics 块（有内参层才写）+ mapping 块（有映射层才写），两层各写各的
QJsonObject CalibTable::toJsonV2() const {
    QJsonObject o;  // 20261031 ZJH 标定文件的 JSON
    o.insert(QStringLiteral("version"), 2);  // 20261111 ZJH 文件格式版本：两层共存后升到 2（老程序读到 2 会响亮拒绝，不会半读）
    // 20260913 ZJH 文件里写死 mm：这个键不是「可选单位」，是给读文件的人一个明确交代——
    // 里面所有长度都是毫米。µm 只出现在算子的显示层（设计规格 §0 ③）
    o.insert(QStringLiteral("unit"), QStringLiteral("mm"));

    if (m_intr.bPresent) {  // 20261111 ZJH 有内参层才写这一块
        QJsonObject p;      // 20261031 ZJH 内参块
        p.insert(QStringLiteral("cameraType"), m_intr.plate.strCameraType);  // 20261031 ZJH 镜头型号
        p.insert(QStringLiteral("camPar"), vecToJsonArray(m_intr.plate.vecCamPar));  // 20261031 ZJH 内参数值部分
        p.insert(QStringLiteral("pose"), vecToJsonArray(m_intr.plate.vecPose));      // 20261031 ZJH 位姿
        p.insert(QStringLiteral("plateDescr"), m_intr.plate.strPlateDescr);          // 20261031 ZJH 用的哪块板
        p.insert(QStringLiteral("imageWidth"), m_intr.plate.nImageWidth);            // 20261031 ZJH 图幅宽
        p.insert(QStringLiteral("imageHeight"), m_intr.plate.nImageHeight);          // 20261031 ZJH 图幅高
        p.insert(QStringLiteral("poseCount"), m_intr.plate.nPoseCount);              // 20261031 ZJH 参与的姿态数
        if (m_intr.residual.valid()) p.insert(QStringLiteral("residual"), m_intr.residual.toJson());  // 20261111 ZJH 有残差才写
        if (!m_intr.strNote.isEmpty()) p.insert(QStringLiteral("note"), m_intr.strNote);   // 20261111 ZJH 有备注才写
        if (!m_intr.strTime.isEmpty()) p.insert(QStringLiteral("time"), m_intr.strTime);   // 20261111 ZJH 有记录才写做的时间
        o.insert(QStringLiteral("intrinsics"), p);  // 20261111 ZJH 写进文件
    }
    if (m_map.eMode != CalibMode::None) {  // 20261111 ZJH 有映射层才写这一块
        QJsonObject m;      // 20261111 ZJH 映射块
        m.insert(QStringLiteral("mode"), calibModeToString(m_map.eMode));            // 20261111 ZJH scale / nPoint
        m.insert(QStringLiteral("basis"), calibMapBasisToString(m_map.eBasis));      // 20261111 ZJH 基于原始像素还是去畸变后的像素
        if (!m_map.strIntrFp.isEmpty()) m.insert(QStringLiteral("intrinsicsFp"), m_map.strIntrFp);   // 20261111 ZJH 基于去畸变像素时：当时的内参指纹
        if (m_map.eMode == CalibMode::Scale) {  // 20261111 ZJH 比例块
            QJsonObject s;  // 20261031 ZJH 比例块
            s.insert(QStringLiteral("mmPerPixelX"), m_map.dSx);   // 20261111 ZJH 沿列（横向）每像素多少毫米
            s.insert(QStringLiteral("mmPerPixelY"), m_map.dSy);   // 20261111 ZJH 沿行（纵向）每像素多少毫米
            m.insert(QStringLiteral("scale"), s);                 // 20261031 ZJH 写进映射块
        } else {                                // 20261111 ZJH 九点块
            QJsonObject n;  // 20261031 ZJH 九点块
            n.insert(QStringLiteral("projective"), m_map.bProjective);  // 20261031 ZJH 是否投影
            QJsonArray arrPts;     // 20261031 ZJH 点对数组
            for (const CalibPointPair& p : m_map.vecPoints) {           // 20261031 ZJH 逐个点对
                QJsonObject po;    // 20261031 ZJH 一个点对
                po.insert(QStringLiteral("row"), p.dRow);           // 20261031 ZJH 像素行
                po.insert(QStringLiteral("col"), p.dCol);           // 20261031 ZJH 像素列
                po.insert(QStringLiteral("x"), p.dXMm);             // 20261031 ZJH 世界 X（mm）
                po.insert(QStringLiteral("y"), p.dYMm);             // 20261031 ZJH 世界 Y（mm）
                arrPts.push_back(po);  // 20261031 ZJH 加进数组
            }
            n.insert(QStringLiteral("points"), arrPts);             // 20261031 ZJH 写入点对
            m.insert(QStringLiteral("nPoint"), n);                  // 20261031 ZJH 写进映射块
        }
        if (m_map.residual.valid()) m.insert(QStringLiteral("residual"), m_map.residual.toJson());   // 20261111 ZJH 有残差才写
        if (!m_map.strNote.isEmpty()) m.insert(QStringLiteral("note"), m_map.strNote);   // 20261111 ZJH 有备注才写
        if (!m_map.strTime.isEmpty()) m.insert(QStringLiteral("time"), m_map.strTime);   // 20261111 ZJH 有记录才写做的时间
        o.insert(QStringLiteral("mapping"), m);  // 20261111 ZJH 写进文件
    }
    return o;  // 20261031 ZJH 返回整份 JSON
}

namespace {
// 20261111 ZJH 读九点点对数组（v1 的 nPoint 块与 v2 的 mapping.nPoint 块共用）
QVector<CalibPointPair> readPointPairs(const QJsonObject& n) {
    QVector<CalibPointPair> vecPts;  // 20261031 ZJH 点对
    const QJsonArray arrPts = n.value(QStringLiteral("points")).toArray();  // 20261031 ZJH 点对数组
    vecPts.reserve(arrPts.size());   // 20261031 ZJH 按已知个数预留容量，免得边收边扩容
    for (const QJsonValue& v : arrPts) {  // 20261031 ZJH 逐个点对
        const QJsonObject po = v.toObject();  // 20261031 ZJH 一个点对的 JSON
        CalibPointPair p;                     // 20261031 ZJH 要填的点对
        p.dRow = po.value(QStringLiteral("row")).toDouble(0.0);  // 20261031 ZJH 像素行
        p.dCol = po.value(QStringLiteral("col")).toDouble(0.0);  // 20261031 ZJH 像素列
        p.dXMm = po.value(QStringLiteral("x")).toDouble(0.0);    // 20261031 ZJH 世界 X（mm）
        p.dYMm = po.value(QStringLiteral("y")).toDouble(0.0);    // 20261031 ZJH 世界 Y（mm）
        vecPts.push_back(p);  // 20261031 ZJH 加进点对
    }
    return vecPts;  // 20261031 ZJH 返回点对
}

// 20261111 ZJH 读内参块的模型数据（v1 的 plate 块与 v2 的 intrinsics 块字段相同）
CalibPlateData readPlateData(const QJsonObject& pj) {
    CalibPlateData plate;  // 20261031 ZJH 要填的模型数据
    plate.strCameraType  = pj.value(QStringLiteral("cameraType")).toString();  // 20261031 ZJH 镜头型号
    plate.vecCamPar      = jsonArrayToVec(pj.value(QStringLiteral("camPar")));  // 20261031 ZJH 内参数值部分
    plate.vecPose        = jsonArrayToVec(pj.value(QStringLiteral("pose")));    // 20261031 ZJH 位姿
    plate.strPlateDescr  = pj.value(QStringLiteral("plateDescr")).toString();   // 20261031 ZJH 用的哪块板
    plate.nImageWidth    = pj.value(QStringLiteral("imageWidth")).toInt(0);     // 20261031 ZJH 图幅宽
    plate.nImageHeight   = pj.value(QStringLiteral("imageHeight")).toInt(0);    // 20261031 ZJH 图幅高
    plate.nPoseCount     = pj.value(QStringLiteral("poseCount")).toInt(0);      // 20261031 ZJH 参与的姿态数
    return plate;  // 20261031 ZJH 返回模型数据
}
}   // namespace

// 20261111 ZJH 读老格式（version 1，只写当前模式那一块）：scale / nPoint 读成映射层（基于原始像素），plate 读成内参层；顶层备注与残差归那一层
bool CalibTable::readFileV1(const QJsonObject& o, QString* pErr) {
    bool bModeOk = false;  // 20261031 ZJH 模式是否认得
    const CalibMode mode = calibModeFromString(o.value(QStringLiteral("mode")).toString(), &bModeOk);       // 20261031 ZJH 读出模式
    if (!bModeOk) {        // 20261031 ZJH 模式不认得
        if (pErr) *pErr = QStringLiteral("标定文件：未知模式 %1").arg(o.value(QStringLiteral("mode")).toString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;      // 20261031 ZJH 拒
    }
    const QString strNote = o.value(QStringLiteral("note")).toString();  // 20261031 ZJH 备注（归那一层）
    const bool bHasResidual = o.contains(QStringLiteral("residual"));    // 20261111 ZJH 顶层有没有残差
    CalibResidual fileResidual;  // 20261111 ZJH 文件里的残差
    if (bHasResidual) fileResidual.fromJson(o.value(QStringLiteral("residual")).toObject());  // 20261111 ZJH 读出
    switch (mode) {        // 20261031 ZJH 按模式装模型
        case CalibMode::None:  // 20261031 ZJH 没有标定
            return true;       // 20261111 ZJH 空表（调用方给的是新建的临时对象）
        case CalibMode::Scale: {  // 20261031 ZJH 比例模式
            const QJsonObject sj = o.value(QStringLiteral("scale")).toObject();  // 20261111 ZJH 比例块
            // 20261111 ZJH P1：老文件只有单个 mmPerPixel（X = Y 同值）；中间版本写过 X / Y 两个，有就用
            const double dOld = sj.value(QStringLiteral("mmPerPixel")).toDouble(0.0);
            MapLayer layer;                                       // 20261111 ZJH 映射层
            layer.eMode = CalibMode::Scale;                       // 20261111 ZJH 比例
            layer.dSx = sj.value(QStringLiteral("mmPerPixelX")).toDouble(dOld);   // 20261111 ZJH 沿列
            layer.dSy = sj.value(QStringLiteral("mmPerPixelY")).toDouble(dOld);   // 20261111 ZJH 沿行
            layer.strNote = strNote;                              // 20261111 ZJH 顶层备注归映射层
            layer.strTime = o.value(QStringLiteral("time")).toString();   // 20261111 ZJH 顶层做的时间归映射层（老文件没有）
            if (bHasResidual) layer.residual = fileResidual;      // 20261111 ZJH 顶层残差归映射层
            return installMapping(layer, pErr);  // 20261111 ZJH 装进（非法值在里面拒）
        }
        case CalibMode::NPoint: {  // 20261031 ZJH 九点模式
            const QJsonObject n = o.value(QStringLiteral("nPoint")).toObject();  // 20261031 ZJH 九点块
            MapLayer layer;                                       // 20261111 ZJH 映射层
            layer.eMode = CalibMode::NPoint;                      // 20261111 ZJH 九点
            layer.bProjective = n.value(QStringLiteral("projective")).toBool(false);   // 20261111 ZJH 是否投影
            layer.vecPoints = readPointPairs(n);                  // 20261111 ZJH 点对
            layer.strNote = strNote;                              // 20261111 ZJH 顶层备注归映射层
            layer.strTime = o.value(QStringLiteral("time")).toString();   // 20261111 ZJH 顶层做的时间归映射层
            if (!installMapping(layer, pErr)) return false;       // 20261111 ZJH 装进，失败时原因已写好
            // 20260913 ZJH 文件里的残差**盖过**刚装时现算的那份：load(save()) 要逐字段恒等；没写残差的老文件用现算的
            m_map.residual = bHasResidual ? fileResidual : computePointResidual();
            return true;  // 20261031 ZJH 读好了
        }
        case CalibMode::Plate: {  // 20261031 ZJH 标定板模式
            IntrLayer layer;                                      // 20261111 ZJH 内参层
            layer.bPresent = true;                                // 20261111 ZJH 有内参层
            layer.plate = readPlateData(o.value(QStringLiteral("plate")).toObject());  // 20261111 ZJH 模型数据
            layer.strNote = strNote;                              // 20261111 ZJH 顶层备注归内参层
            layer.strTime = o.value(QStringLiteral("time")).toString();   // 20261111 ZJH 顶层做的时间归内参层
            if (bHasResidual) layer.residual = fileResidual;      // 20261111 ZJH 顶层残差归内参层
            return installIntrinsics(layer, pErr);  // 20261111 ZJH 装进
        }
    }
    return true;  // 20261111 ZJH 枚举穷尽之后不会走到这里
}

// 20261111 ZJH 读新格式（version 2）：intrinsics 块与 mapping 块各自装各自的
bool CalibTable::readFileV2(const QJsonObject& o, QString* pErr) {
    if (o.contains(QStringLiteral("intrinsics"))) {  // 20261111 ZJH 有内参层
        const QJsonObject pj = o.value(QStringLiteral("intrinsics")).toObject();  // 20261111 ZJH 内参块
        IntrLayer layer;                                     // 20261111 ZJH 内参层
        layer.bPresent = true;                               // 20261111 ZJH 有内参层
        layer.plate = readPlateData(pj);                     // 20261111 ZJH 模型数据
        if (pj.contains(QStringLiteral("residual"))) layer.residual.fromJson(pj.value(QStringLiteral("residual")).toObject());  // 20261111 ZJH 残差
        layer.strNote = pj.value(QStringLiteral("note")).toString();   // 20261111 ZJH 备注
        layer.strTime = pj.value(QStringLiteral("time")).toString();   // 20261111 ZJH 做的时间
        if (!installIntrinsics(layer, pErr)) return false;   // 20261111 ZJH 装进，失败时原因已写好
    }
    if (o.contains(QStringLiteral("mapping"))) {   // 20261111 ZJH 有映射层
        const QJsonObject mj = o.value(QStringLiteral("mapping")).toObject();  // 20261111 ZJH 映射块
        bool bModeOk = false;   // 20261111 ZJH 映射模式认不认得
        const CalibMode eMode = calibModeFromString(mj.value(QStringLiteral("mode")).toString(), &bModeOk);   // 20261111 ZJH 读出模式
        if (!bModeOk || (eMode != CalibMode::Scale && eMode != CalibMode::NPoint)) {   // 20261111 ZJH 映射层只认比例 / 九点
            if (pErr) *pErr = QStringLiteral("标定文件：未知映射模式 %1").arg(mj.value(QStringLiteral("mode")).toString());   // 20261111 ZJH 只进日志，句子留中文（i18n: skip）
            return false;       // 20261111 ZJH 拒（响亮拒绝，不当成没有映射层）
        }
        bool bBasisOk = false;  // 20261111 ZJH 基于哪种像素认不认得（缺键按 raw）
        // 20261111 ZJH 评审 m2：v2 映射块**必须**写 basis（写出方总会写）：缺键只可能是手改 / 截断，去畸变映射的点存的是去畸变坐标，按 raw 用会静默地偏——拒
        const CalibMapBasis eBasis = calibMapBasisFromString(mj.value(QStringLiteral("basis")).toString(), &bBasisOk);
        if (!bBasisOk) {   // 20261111 ZJH 缺键或认不出：拒
            if (pErr) *pErr = QStringLiteral("标定文件：映射层缺像素基准或写法不认识 %1").arg(mj.value(QStringLiteral("basis")).toString());   // 20261111 ZJH 只进日志（i18n: skip）
            return false;       // 20261111 ZJH 拒
        }
        MapLayer layer;                                      // 20261111 ZJH 映射层
        layer.eMode = eMode;                                 // 20261111 ZJH 模式
        layer.eBasis = eBasis;                               // 20261111 ZJH 基于哪种像素
        layer.strIntrFp = mj.value(QStringLiteral("intrinsicsFp")).toString();   // 20261111 ZJH 基于的内参指纹
        if (eMode == CalibMode::Scale) {                     // 20261111 ZJH 比例
            const QJsonObject sj = mj.value(QStringLiteral("scale")).toObject();   // 20261111 ZJH 比例块
            const double dOld = sj.value(QStringLiteral("mmPerPixel")).toDouble(0.0);   // 20261111 ZJH 兜底：手改成单值
            layer.dSx = sj.value(QStringLiteral("mmPerPixelX")).toDouble(dOld);   // 20261111 ZJH 沿列
            layer.dSy = sj.value(QStringLiteral("mmPerPixelY")).toDouble(dOld);   // 20261111 ZJH 沿行
        } else {                                             // 20261111 ZJH 九点
            const QJsonObject n = mj.value(QStringLiteral("nPoint")).toObject();   // 20261111 ZJH 九点块
            layer.bProjective = n.value(QStringLiteral("projective")).toBool(false);   // 20261111 ZJH 是否投影
            layer.vecPoints = readPointPairs(n);             // 20261111 ZJH 点对
        }
        const bool bHasResidual = mj.contains(QStringLiteral("residual"));   // 20261111 ZJH 有没有残差
        if (bHasResidual) layer.residual.fromJson(mj.value(QStringLiteral("residual")).toObject());   // 20261111 ZJH 读出
        layer.strNote = mj.value(QStringLiteral("note")).toString();   // 20261111 ZJH 备注
        layer.strTime = mj.value(QStringLiteral("time")).toString();   // 20261111 ZJH 做的时间
        if (!installMapping(layer, pErr)) return false;      // 20261111 ZJH 装进，失败时原因已写好
        // 20261111 ZJH 九点没写残差的（手改过）用现算的；比例没有残差
        if (eMode == CalibMode::NPoint && !bHasResidual) m_map.residual = computePointResidual();
    }
    return true;  // 20261111 ZJH 读好了（两层都没有 = 空表）
}

// 20261031 ZJH 从标定 JSON 读回模型，版本或模式认不出、模型装不进时返回假，原状态不变
bool CalibTable::fromJson(const QJsonObject& o, QString* pErr) {
    const int nVersion = o.value(QStringLiteral("version")).toInt(0);  // 20261031 ZJH 文件格式版本，缺键为 0
    // 20260913 ZJH 版本必须认得：将来 v3 加了新模型，老程序读到它应当**响亮地拒绝**，
    // 而不是把认识的那部分读进去、剩下的当默认值——那会得到一套看着正常、实际不完整的标定。
    // 20261111 ZJH 两层共存后认 1（老格式）与 2（新格式）
    if (nVersion != 1 && nVersion != 2) {
        if (pErr) *pErr = QStringLiteral("标定文件版本 %1 不认识（本程序只认 1 和 2）").arg(nVersion);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 拒
    }
    CalibTable tmp;  // 20261111 ZJH 先装进临时对象：全部成功才换进本对象（失败时原状态不变，不留半套）
    const bool bOk = (nVersion == 1) ? tmp.readFileV1(o, pErr) : tmp.readFileV2(o, pErr);   // 20261111 ZJH 按格式读
    if (!bOk) return false;   // 20261111 ZJH 没装进：原因已写好，原状态不变
    tmp.readCopiedFrom(o);    // 20261111 ZJH P4：复制来源（装层会清掉它，所以装完才读）
    *this = tmp;              // 20261111 ZJH 换进本对象
    return true;  // 20261031 ZJH 读好了
}

// 20261031 ZJH 从文件读标定，相对路径相对 recipes 目录
bool CalibTable::load(const QString& strPath, QString* pErr) {
    // 20260913 ZJH 相对路径相对 recipes/（与模板 .shm、DL 模型同一条规矩，见 abi/PathExpand.h）
    const QString strFull = abi::resolveRecipePath(strPath);
    QFile file(strFull);  // 20261031 ZJH 要读的文件
    if (!file.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
        if (pErr) *pErr = QStringLiteral("标定文件打不开：%1（%2）").arg(strFull, file.errorString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;                       // 20261031 ZJH 拒
    }
    const QByteArray ba = file.readAll();   // 20261031 ZJH 整个文件读进来
    file.close();  // 20261031 ZJH 读完就关
    QJsonParseError parseErr{};             // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(ba, &parseErr);  // 20261031 ZJH 按 JSON 解析
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {  // 20261031 ZJH 不是合法 JSON 对象
        if (pErr) *pErr = QStringLiteral("标定文件不是合法 JSON 对象：%1（%2）").arg(strFull, parseErr.errorString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 拒
    }
    return fromJson(doc.object(), pErr);  // 20261031 ZJH 交给 fromJson 装模型
}

// 20261031 ZJH 把标定存成 JSON 文件，原子写，写失败不毁旧文件
bool CalibTable::save(const QString& strPath, QString* pErr) const {
    const QString strFull = abi::resolveRecipePath(strPath);  // 20261031 ZJH 相对路径展开成全路径
    // 20260913 ZJH 用 QSaveFile 而不是 QFile：标定是一份要用很久的资产，写到一半断电/崩溃不能把旧文件毁掉。
    // QSaveFile 写临时文件、commit 时原子替换，失败就什么都没动
    QSaveFile file(strFull);
    if (!file.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开写
        // 20261031 ZJH 报出路径与原因
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定文件写不了：%1（%2）").arg(strFull, file.errorString());
        return false;                        // 20261031 ZJH 拒
    }
    const QJsonDocument doc(toJson());       // 20261031 ZJH 当前模型序列化
    if (file.write(doc.toJson(QJsonDocument::Indented)) < 0) {  // 20261031 ZJH 写临时文件失败
        // 20261031 ZJH 报出路径
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定文件写入失败：%1").arg(strFull);
        return false;                        // 20261031 ZJH 拒
    }
    if (!file.commit()) {                    // 20261031 ZJH 原子替换失败
        // 20261031 ZJH 报出路径与原因
        if (pErr) *pErr = QCoreApplication::translate("CalibTable", "标定文件提交失败：%1（%2）").arg(strFull, file.errorString());
        return false;                        // 20261031 ZJH 拒
    }
    return true;  // 20261031 ZJH 保存成功
}

}   // namespace quartz::vision
