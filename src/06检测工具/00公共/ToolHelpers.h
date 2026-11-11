#pragma once
// 20260913 ZJH A4-T1（= 总体计划 M0-T4）：算子共用的小助手。
//
// 起因：这几个函数此前在各算子 .cpp 的匿名命名空间里**逐字重复**——`spec` 10 份、`field` 11 份、
// `rectOverlay` 7 份、`centerOutsideImage` 6 份、`roiRegion` 5 份、rect1 版 `placeRoi` 3 份
//（用脚本剥掉注释后按函数体哈希比对，除 ROI 结构体名外逐字相同）。重复本身不算错，真正的代价是
// 「改一处忘改另外几处」：A1-T4 给 ROI 半长补基准系尺度那一轮就要同时改八个文件，一份漏掉就是
// 一个只在带尺度定位时才现形的静默错值。
//
// 三条边界，决定了本文件**不是**什么：
//   · header-only、全部 `inline`，**不进任何导出表**，不改 ABI（`kAbiVersion` 不动）。每个算子 DLL
//     各自内联一份，与 abi 的 `BaseTransform.h` 同样的定位；
//   · 只收「多处逐字相同」的部分。各算子独有的（卡尺的 `rectOutsideImage`、拟合直线的 `placeLine`）
//     一律留在原地——把只用一次的东西搬进公共头，只会让读的人多跳一次文件；
//   · 几何约定在这里**定死一次**：rect2 的 Length1 沿 phi、Length2 垂直；rect1 折成 rect2 时
//     「列差配 Len1、行差配 Len2」。这条以前在七个文件里各写一遍注释，现在只写这一遍。
#include "BaseTransform.h"
#include "ICalibView.h"   // 20261111 ZJH 像素转物理与几何运算共用的标定换算（exactDistanceMm / exactCircleDiameterMm）
#include "FieldDesc.h"
#include "Logger.h"     // 20260914 ZJH validateParams 落 WARN 用；Logger 编在 quartz_abi.dll 里，算子本就链得到
#include "Overlay.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include "ResultTable.h"   // 20260928 ZJH ⑤a：readUpstreamNumber 读结果表
#include <QLatin1String>
#include <QMetaType>   // 20260928 ZJH ⑤a：listField 用 QMetaType::QVariantList
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <cmath>
#include <initializer_list>   // 20261029 ZJH 审核 P3b1：clearStaleOutputImages 的输出图键表
#include <limits>             // 20261111 ZJH readRectifyGeometry 的 NaN 占位
#include <string>      // 20260929 ZJH ScopedOperatorTimeout 存算子名
#include <HalconCpp.h>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20260914 ZJH 参数校验的**统一入口**：`ParamSet::validate` 对越界值是静默钳位、对缺键是填缺省，
// 修正记录走它的第四个出参 `pCorrections`——而 27 个算子的 `fromSet` 里只有模板一处传了它，
// 其余全是三参数调用，那份记录当场被丢掉。于是「值被悄悄改了」这件事在 26 个算子上完全不可见：
// 现场把 `elementSizeMax` 填成 30、被上界钳成 20，判据整体变了，一条信息都没有。
// 与架构线 2026-09-14 对主从参数漂移的协调结论一致：四种漂移里它是唯一「已经检测到、结果被丢掉」的一种。
//
// 这里只做一件事：把修正记录接住，非空就落一条 WARN（模块名 = 算子类型名），再原样交还调用方。
//   · 只在 **通过** 时记：validate 拒绝时按契约「io 与 pCorrections 一个字都没动过」，没东西可记；
//   · 频率无忧：fromSet 只在 applyParams / load 时跑，不在帧循环里；
//   · 缺键填缺省 **不算修正**（ParamSet::validate 的缺省分支明写），所以老配方缺新键不会刷屏——真会刷屏的只有
//     「varDefault 落在 [varMin,varMax] 之外」这种规格自身的错，TestParamCorrectionLog.cpp 用一条
//     遍历全部算子 specs 的用例把它钉死，让这条 WARN 永远只在**用户填的值**越界时出现。
inline bool validateParams(const QVector<abi::ParamSpec>& specs, abi::ParamSet& io, QString* pErr,
                           const char* szTool, QStringList* pCorrectionsOut = nullptr) {
    QStringList lstFixes;  // 20261031 ZJH 接住校验的修正记录
    const bool bOk = abi::ParamSet::validate(specs, io, pErr, &lstFixes);  // 20261031 ZJH 钳位越界、填缺省，修正记录写进上一行的表
    if (bOk && !lstFixes.isEmpty())  // 20261031 ZJH 通过且确有钳位，才落一条警告
        QZ_LOGW(szTool, QStringLiteral("参数越界已钳位：%1").arg(lstFixes.join(QStringLiteral("; "))));
    if (pCorrectionsOut) *pCorrectionsOut = lstFixes;                      // 20261031 ZJH 调用方要修正记录就原样交还
    return bOk;                      // 20261031 ZJH 通过与否，与校验本身相同
}

// 20260913 ZJH 结果字段描述子的构造糖。11 个算子逐字相同（判定算子那份签名少一个单位参数、
// 调用点按位置传 bMulti，形状不同，留在它自己文件里不动）
inline abi::FieldDesc field(const char* szName, const char* szDisplay, int nType,
                            const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f;  // 20261031 ZJH 字段描述子
    f.strName = QLatin1String(szName);       // 20261031 ZJH 字段名（结果表键的后半段）
    f.strDisplay = QString::fromUtf8(szDisplay);  // 20261031 ZJH 界面显示名（UTF-8 源串）
    f.nType = nType;   // 20261031 ZJH 值类型（QMetaType 编号）
    f.strUnit = QString::fromUtf8(szUnit);   // 20260930 ZJH P6g 前置修复：单位里有「°」「个」，按 UTF-8 转（原来 Latin-1 转成乱码）
    f.bMultiRow = bMulti;                    // 20261031 ZJH 是否多值（列表字段）
    return f;          // 20261031 ZJH 交回描述子
}

// 20260928 ZJH ⑤a（abi v3）：列表字段的构造糖——nType 固定 QVariantList、bMultiRow 为真，另声明元素类型与平行轴。
// 约定见架构 spec §5.3「多值约定」：同一节点里轴名相同的列表同序、要么等长要么为空；"instance" 专指三个匹配的逐实例列表；
// 载荷数组（剖面、边候选、直方图……）轴留空。守护用例 TestFieldDecl 遍历全部算子钉住「列表必声明元素类型、标量不带轴」
inline abi::FieldDesc listField(const char* szName, const char* szDisplay, int nElemType,
                                const char* szUnit = "", const char* szAxis = "") {
    abi::FieldDesc f = field(szName, szDisplay, QMetaType::QVariantList, szUnit, true);  // 20261031 ZJH 先按列表类型、多值建出公共部分
    f.nElemType = nElemType;  // 20261031 ZJH 列表元素类型
    f.strAxis = QLatin1String(szAxis);  // 20261031 ZJH 平行轴名，空表示载荷数组
    return f;                 // 20261031 ZJH 交回描述子
}

// 20260928 ZJH ⑤a：读上游一个数值字段的结果。原先像素转物理 / 位置修正（readNumber）、几何运算（readOne）三份逐字相同的函数，
// 合成这一份，多了「多值」一档——原先它们都取 lst[0]，一图多件时静默只用第一个件的值。三档口径原样（与三处原注释同一条裁定）：
//   · Missing   键不存在 / 为空 → 接线错误（节点名写错、上游没跑），调用方报 BadInput；
//   · NotNumber 值是字符串 → 同样按接线错误。QString("abc").canConvert<double>() 是 true，toDouble() 却静默得 0，
//               那会把一次接线错误伪装成「量出来就是 0」，最难查；
//   · Multi     这一件有不止一个值（多值字段接到了只收一个值的地方）→ 接线错误，点名几个值，**绝不取第一个**；
//   · Ok        值是 NaN 也算 Ok 并把 NaN 带出去——那是业务结果（上游这一帧没量到），要顺着传下去变成业务 NG，不是设备故障
enum class UpstreamRead { Ok, Missing, NotNumber, Multi };
// 20261031 ZJH 读上游一个单值数值字段，按四档交回结果，失败时写原因
inline UpstreamRead readUpstreamNumber(const abi::ResultTable& table, const QString& strNode, const QString& strField,
                                       double* pOut, QString* pErr) {
    const QString strKey = abi::ResultTable::keyOf(strNode, strField);  // 20261031 ZJH 结果表键：节点名加字段名
    if (!table.hasScalar(strKey)) {  // 20261031 ZJH 键不存在：节点名写错，或上游没跑
        // 20261031 ZJH 点名缺的是哪个键
        if (pErr) *pErr = QCoreApplication::translate("ToolHelpers", "上游缺字段：%1").arg(strKey);
        return UpstreamRead::Missing;  // 20261031 ZJH 按缺字段报
    }
    const QVariantList lst = table.scalar(strKey);  // 20261031 ZJH 这个键的全部值
    if (lst.isEmpty()) {               // 20261031 ZJH 键在，但一个值都没有
        // 20261031 ZJH 点名为空的键
        if (pErr) *pErr = QCoreApplication::translate("ToolHelpers", "上游字段为空：%1").arg(strKey);
        return UpstreamRead::Missing;  // 20261031 ZJH 同样按缺字段报
    }
    if (lst.size() > 1) {              // 20261031 ZJH 这一件有多个值：不能只取第一个
        // 20261031 ZJH 点名键与值的个数，提示改读单值字段
        if (pErr) *pErr = QCoreApplication::translate("ToolHelpers", "上游字段「%1」这一件有 %2 个值，这里只接一个值——改读单值字段（只是排第 1 的）").arg(strKey).arg(lst.size());
        return UpstreamRead::Multi;    // 20261031 ZJH 按多值报
    }
    const QVariant& v = lst[0];        // 20261031 ZJH 唯一的那个值
    if (!v.canConvert<double>() || v.typeId() == QMetaType::QString) {  // 20261031 ZJH 转不成数，或是字符串（字符串也能静默转成 0）
        // 20261031 ZJH 点名不是数值的键
        if (pErr) *pErr = QCoreApplication::translate("ToolHelpers", "上游字段不是数值：%1").arg(strKey);
        return UpstreamRead::NotNumber;  // 20261031 ZJH 按非数值报
    }
    *pOut = v.toDouble();                // 20261031 ZJH 交出数值（NaN 原样带出）
    return UpstreamRead::Ok;             // 20261031 ZJH 读到了
}
// 只关心「读到了没有」的调用方（读不到一律 BadInput）
inline bool readNumber(const abi::ResultTable& table, const QString& strNode, const QString& strField, double* pOut, QString* pErr) {
    return readUpstreamNumber(table, strNode, strField, pOut, pErr) == UpstreamRead::Ok;  // 20261031 ZJH 只有读到了才为真
}

// 20261111 ZJH 像素转物理与几何运算（unit=mm）共用的精确档换算：把量测的端点各自映到世界坐标再在世界里算，不用「像素读数 × 比例」
//（各向比例不同或有畸变时后者必错）。原先只在像素转物理里，几何运算选毫米时要同一套，故挪到这里作唯一出处。
// 两个像素点之间的真实距离（mm）：两端各自经标定映到世界再求欧氏距离；任一端映不到世界平面返回假（*pMm 不动）
inline bool exactDistanceMm(const abi::ICalibView& calib, double dR1, double dC1, double dR2, double dC2, double* pMm) {
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;  // 20261111 ZJH 两端点的世界坐标（mm）
    if (!calib.pixelToWorldMm(dR1, dC1, &dX1, &dY1)) return false;  // 20261111 ZJH 第一个点映不到世界平面：失败
    if (!calib.pixelToWorldMm(dR2, dC2, &dX2, &dY2)) return false;  // 20261111 ZJH 第二个点同样
    *pMm = std::hypot(dX2 - dX1, dY2 - dY1);                        // 20261111 ZJH 世界平面里的欧氏距离就是真长度
    return true;  // 20261111 ZJH 换算成功
}
// 20261111 ZJH 一个圆的真实直径（mm）：取圆周上互相垂直的两对对径点（横、竖各一对），各自映到世界求弦长再平均——
// 各向异性（或斜视）下横直径与竖直径本来就不等，平均才是这个圆的代表直径。任一弦映不到世界平面返回假（*pMm 不动）
inline bool exactCircleDiameterMm(const abi::ICalibView& calib, double dRow, double dCol, double dRadius, double* pMm) {
    double dHoriz = 0.0, dVert = 0.0;  // 20261111 ZJH 横弦与竖弦的世界长度
    // 20261111 ZJH 水平方向的一对对径点：同一行、左右各一个半径
    if (!exactDistanceMm(calib, dRow, dCol - dRadius, dRow, dCol + dRadius, &dHoriz)) return false;
    // 20261111 ZJH 竖直方向的一对对径点：同一列、上下各一个半径
    if (!exactDistanceMm(calib, dRow - dRadius, dCol, dRow + dRadius, dCol, &dVert)) return false;
    *pMm = 0.5 * (dHoriz + dVert);  // 20261111 ZJH 两条弦长取平均作直径
    return true;  // 20261111 ZJH 换算成功
}

// 20261111 ZJH P4（防重复校正）：上游量测是在几何校正后的图上做的时，像素坐标是校正图坐标——**不能**再按原图去畸变、套映射，
// 直接按校正节点输出的 pixelSize / originRow / originCol 换算（世界 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize，
// 校正图的像素是正方形，长度 = 像素长度 × pixelSize，面积 = 像素面积 × pixelSize²）。用 ICalibView 的形状包起来，下面的换算代码一行不用分叉。
// 原先只在像素转物理里，几何运算选毫米时要同一套（量在校正图上的输入不能套原图标定），故挪到这里作唯一出处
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
// 20261111 ZJH 读校正节点这一轮给出的校正图几何（pixelSize / originRow / originCol）。三个都读到、像素尺寸是正的有限数、原点是有限数才返回真；
// 否则（校正失败或没跑）返回假，*pPx / *pOr / *pOc 不可用——调用方各自报「上游量测在几何校正「X」的校正图上做，但它这一轮没有给出像素尺寸 / 原点」
inline bool readRectifyGeometry(const abi::ResultTable& table, const QString& strRectifyNode, double* pPx, double* pOr, double* pOc) {
    // 20261111 ZJH 读校正节点的一个标量，缺 / 空一律当 NaN
    const auto fnScalar = [&table, &strRectifyNode](const char* szField) {
        const QVariantList lst = table.scalar(abi::ResultTable::keyOf(strRectifyNode, QString::fromLatin1(szField)));
        return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();
    };
    *pPx = fnScalar("pixelSize");   // 20261111 ZJH 校正图的像素尺寸
    *pOr = fnScalar("originRow");   // 20261111 ZJH 世界原点在校正图里的行
    *pOc = fnScalar("originCol");   // 20261111 ZJH 列
    return *pPx > 0.0 && std::isfinite(*pPx) && std::isfinite(*pOr) && std::isfinite(*pOc);   // 20261111 ZJH 像素尺寸为正有限、原点有限才可用
}

// 20261029 ZJH 审核 P3b1（README 新增算子清单第 12 条「每轮开头先把自己声明的输出清成缺省」）：出图节点的输出图也是声明的输出，
// 缺省 = 不在表里。原先十一个出图节点都没清：失败早退（没有输入图、配置错、HALCON 异常）时单跑沿用上一轮的结果表，
// 下游拿到上一帧的图还当是这一帧的；多图节点（颜色提取拆通道、光度立体 / 景深融合的可选输出）成功的一轮也会留着没出的那几张旧图。
// ResultTable 没有单删一个图键的接口，只有 removeNode（删本节点的全部键：标量 / 坐标系 / 图 / 点云）——表里挂着本节点任一张旧输出图时
// 整个清掉，调用方紧接着照常把声明的标量写成缺省（与 22几何校正 P2d2 同一做法）。只在有旧图时才清：产线每帧新表，这一句从不触发
// 参数：table - 结果表；strNode - 本节点名；lstImageKeys - 本节点声明的全部输出图字段名
inline void clearStaleOutputImages(abi::ResultTable& table, const QString& strNode, std::initializer_list<const char*> lstImageKeys) {
    // 20261029 ZJH 逐个输出图键看表里有没有上一轮的
    for (const char* szKey : lstImageKeys) {
        // 20261029 ZJH 有一张就整节点清掉（清一次就够，不必再看后面的键）
        if (table.hasImage(abi::ResultTable::keyOf(strNode, QLatin1String(szKey)))) {
            table.removeNode(strNode);   // 20261029 ZJH 删本节点全部键，调用方随后重写标量缺省
            return;                      // 20261029 ZJH 已清
        }
    }
}

// 20260913 ZJH 参数规格的构造糖。10 个 *Params.cpp 逐字相同。
// 只填最常用的六项，其余（varMin/varMax/lstEnumText/strTip/strDependKey…）由调用方按需再赋，
// 这与原先各文件里的用法完全一致——刻意不做成「一口气填满」的大参数表，那种签名没人记得住
inline abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier,
                           const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s;  // 20261031 ZJH 规格
    s.strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键（存盘与结果表用的英文名）
    s.strLabel = QString::fromUtf8(szLabel);  // 20261031 ZJH 界面显示名（UTF-8 源串）
    s.tier = tier;                    // 20261031 ZJH 档位：现场 / 判定 / 专家 / 显示 / 隐藏
    s.strGroup = QString::fromUtf8(szGroup);  // 20261031 ZJH 属性表里的分组名
    s.type = type;                    // 20261031 ZJH 参数类型，决定界面用什么编辑器
    s.varDefault = varDefault;        // 20261031 ZJH 缺省值
    return s;  // 20261031 ZJH 交回规格，其余字段由调用方再填
}

// 20260929 ZJH 规范审查 P2-a：双精度参数规格的构造糖——spec() 之上再填量程与提示。原来 7 个 *Params.cpp 各抄一份、
// 剥掉注释后逐字相同（形状匹配、二值化、图像运算、图像变换、边缘图、颜色提取、去模糊），合并到这里
inline abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                          double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef);   // 前六项
    s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip);                  // 量程与提示
    return s;   // 返回填好的规格
}

// 20260913 ZJH 旋转矩形的四角叠加（列=x 行=y）。**几何约定的唯一出处**：长轴沿 phi、短轴垂直。
// 七个算子逐字相同。顺序是左上→右上→右下→左下，与 OverlayKind::Rect 的约定一致
inline abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it;  // 20261031 ZJH 叠加图元
    it.kind = abi::OverlayKind::Rect;  // 20261031 ZJH 四角矩形
    it.color = abi::OverlayColor::Info;  // 20261031 ZJH 信息色
    const double c = std::cos(dPhi), s = std::sin(dPhi);  // 20261031 ZJH 方向角的余弦、正弦
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;  // 20261031 ZJH 长轴半向量 (ax, ay) 与短轴半向量 (bx, by)，x 为列、y 为行
    // 20261031 ZJH 中心各加减两个半向量，得四个角
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by),
              QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;  // 20261031 ZJH 交回矩形叠加
}

// 20260913 ZJH 出图预检：ROI 被基准系推出图外是**正常业务情形**（零件缺失、来料偏位、定位到别处），
// 应判业务 NG 而不是让 HALCON 抛异常记 Failed——现场看不懂错误码，运行画面会画成故障色而非 NG 色，
// notOk 统计也串味。判据只有「中心是否出图」这一条就够：矩形与圆都必然包含自己的中心，
// 所以「中心在图内」已经蕴含「ROI 与图必有交集」。六个算子逐字相同。
// （卡尺那份在中心检查之后还算了一遍四角包围盒，那段是死代码——中心检查放行后 dRow∈[0,H)，
//   dR2≥0 与 dR1<H 恒成立，四个比较全假。它留在卡尺自己文件里，见那里的说明）
inline bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;  // 20261031 ZJH 中心行或列落在 [0, 图幅) 之外即出图
}

// 20260913 ZJH 过完基准系之后的 ROI 几何。两个形态：
//   · PlacedShape —— 三形状（rect1 / rect2 / circle）归一后的结果，斑点与浓淡检测用；
//   · PlacedRect  —— 只有轴对齐矩形一种来源的结果，一维码 / 二维码 / OCR 用。
// 不合并成一个：后三者根本没有圆这条路，给它们一个永远为假的 bCircle 只会让读的人去找「圆在哪」
struct PlacedShape {
    bool   bCircle = false;  // 20261031 ZJH 是不是圆（否则按旋转矩形）
    double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0, dRadius = 0;  // 20261031 ZJH 当前图上的中心、方向角、半长半宽、半径
};
// 20261031 ZJH 轴对齐矩形过基准系后的旋转矩形
struct PlacedRect {
    double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0;               // 20261031 ZJH 当前图上的中心、方向角、半长半宽
};

// 20261031 ZJH 过完基准系的三形状 ROI 生成 HALCON 区域
inline HalconCpp::HRegion roiRegion(const PlacedShape& p) {
    // 20260913 ZJH 签名先查 HRegion.h：GenRectangle2 / GenCircle 是**原地改写自身**的成员函数，
    // 不是返回新对象的工厂（TestFindCircle.cpp 里 `HRegion disc; disc.GenCircle(...)` 是成例）
    HalconCpp::HRegion reg;
    if (p.bCircle) reg.GenCircle(p.dRow, p.dCol, p.dRadius);  // 20261031 ZJH 圆：中心加半径
    else           reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);  // 20261031 ZJH 否则：旋转矩形
    return reg;  // 20261031 ZJH 交回区域
}
// 20261031 ZJH 过完基准系的矩形 ROI 生成 HALCON 区域
inline HalconCpp::HRegion roiRegion(const PlacedRect& p) {
    HalconCpp::HRegion reg;  // 20261031 ZJH 输出区域
    reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);  // 20261031 ZJH 原地生成旋转矩形
    return reg;              // 20261031 ZJH 交回区域
}

// 20260913 ZJH 三形状 ROI 过基准系。模板而不是具体类型：斑点与浓淡各自在自己的 Params.h 里
// 定义了同构的 ShapeRoi（strShape / dR1 dC1 dR2 dC2 / dRow2 dCol2 dPhi dLen1 dLen2 / dRowC dColC dRadius），
// 两个结构体不同名却同形，模板刚好覆盖，不必为了抽公共而把它们也合并（那会动到参数解析）。
//
// 三件事在这里一次做完，顺序有意义：
//   ① rect1 折成 rect2（phi=0）——基准系带旋转时轴对齐矩形会变成旋转矩形，按 r1c1r2c2 直接生成
//      会得到一个方向错误的框，现场表现是「ROI 不跟着零件转」；
//   ② 中心过基准系走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓用的
//      AffineTransContourXld 同口径；用 AffineTransPoint2d 的话基准系一带旋转就差整 1 px；
//   ③ 半长/半径跟着基准系的**尺度**走（A1-T4）。圆在各向异性下的像是椭圆、半径没有唯一的像，
//      取 sqrt(|det M|) 的等效半径，边界见 BaseTransform.h
template <class RoiT>
inline PlacedShape placeShapeRoi(const RoiT& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedShape p;  // 20261031 ZJH 输出
    double dRow0 = 0, dCol0 = 0;  // 20261031 ZJH 参考图上的中心，下面过基准系
    if (roi.strShape == QLatin1String("circle")) {  // 20261031 ZJH 圆
        p.bCircle = true;         // 20261031 ZJH 标记为圆
        dRow0 = roi.dRowC; dCol0 = roi.dColC;       // 20261031 ZJH 圆心
        p.dRadius = roi.dRadius;           // 20261031 ZJH 半径
        p.dLen1 = p.dLen2 = roi.dRadius;   // 出图预检按外接正方形算，够用且偏保守
    } else if (roi.strShape == QLatin1String("rect2")) {  // 20261031 ZJH 旋转矩形：原样取中心、角与半长半宽
        dRow0 = roi.dRow2; dCol0 = roi.dCol2;  // 20261031 ZJH 中心
        p.dPhi = roi.dPhi; p.dLen1 = roi.dLen1; p.dLen2 = roi.dLen2;  // 20261031 ZJH 方向角与半长、半宽
    } else {  // 20261031 ZJH 其余按轴对齐矩形，折成方向角为 0 的旋转矩形
        dRow0 = (roi.dR1 + roi.dR2) * 0.5; dCol0 = (roi.dC1 + roi.dC2) * 0.5;  // 20261031 ZJH 中心 = 两角的中点
        p.dPhi = 0.0;  // 20261031 ZJH 轴对齐：方向角为 0
        // 几何约定（与 rectOverlay 同一套）：phi=0 时 Length1 沿列（x）、Length2 沿行（y），
        // 所以列差配 Len1、行差配 Len2，别写反
        p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5;
        p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;  // 20261031 ZJH 行差的一半配 Len2
    }
    if (p.bCircle) {  // 20261031 ZJH 圆：半径按等效尺度缩放
        const double dRadiusScale = abi::radiusScaleOfBase(hoBase);  // 20261031 ZJH 等效半径缩放（各向异性时取面积守恒值）
        p.dRadius *= dRadiusScale;  // 20261031 ZJH 半径缩放
        p.dLen1 *= dRadiusScale; p.dLen2 *= dRadiusScale;            // 20261031 ZJH 外接正方形的半边一并缩放
    } else {                        // 20261031 ZJH 矩形：两个方向各自按基准尺度缩放
        const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, p.dPhi);  // 20261031 ZJH 沿长轴、短轴各自的缩放（按参考图里的角度问）
        p.dLen1 *= scBase.dAlongLen1;  // 20261031 ZJH 半长沿长轴缩放
        p.dLen2 *= scBase.dAlongLen2;  // 20261031 ZJH 半宽沿短轴缩放
    }
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, dRow0, dCol0);  // 20261031 ZJH 中心按像素口径过基准系
    p.dRow = ptBase.dRow;              // 20261031 ZJH 当前图上的中心行
    p.dCol = ptBase.dCol;              // 20261031 ZJH 当前图上的中心列
    p.dPhi += abi::rotationOfBase(hoBase);  // 20261031 ZJH 方向角加上基准的旋转
    return p;  // 20261031 ZJH 交回过完基准系的 ROI
}

// 20260913 ZJH 只有轴对齐矩形一种来源的 ROI 过基准系（一维码 / 二维码 / OCR）。三处此前逐字相同，
// 差别仅在 ROI 结构体名（BarCodeRoi / DataCodeRoi / OcrRoi，都只有 dR1 dC1 dR2 dC2），故用模板。
// 折算与口径的理由同上面的 placeShapeRoi，不再重复
template <class RoiT>
inline PlacedRect placeRect1Roi(const RoiT& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedRect p;  // 20261031 ZJH 输出
    const double dRow0 = (roi.dR1 + roi.dR2) * 0.5, dCol0 = (roi.dC1 + roi.dC2) * 0.5;  // 20261031 ZJH 参考图上的中心 = 两角的中点
    p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5;  // 20261031 ZJH 列差的一半配 Len1
    p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;  // 20261031 ZJH 行差的一半配 Len2
    const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, 0.0);            // 20261031 ZJH 轴对齐：按方向角 0 问两个方向的缩放
    p.dLen1 *= scBase.dAlongLen1;                 // 20261031 ZJH 半长沿列方向缩放
    p.dLen2 *= scBase.dAlongLen2;                 // 20261031 ZJH 半宽沿行方向缩放
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, dRow0, dCol0);        // 20261031 ZJH 中心按像素口径过基准系
    p.dRow = ptBase.dRow;  // 20261031 ZJH 当前图上的中心行
    p.dCol = ptBase.dCol;  // 20261031 ZJH 当前图上的中心列
    p.dPhi = abi::rotationOfBase(hoBase);  // 20261031 ZJH 方向角 = 基准的旋转（参考图里为 0）
    return p;              // 20261031 ZJH 交回过完基准系的矩形
}


// 20260913 ZJH 无向直线/矩形的角差（度）：先取模 180 落进 [0,180)，再折到 [0,90]——
// 一条线与它反向是同一条线，所以 179° 与 1° 的差是 2° 而不是 178°；矩形同理（φ 与 φ+180 是同一个矩形）。
// NaN 原样传播：拟合失败时角度是 NaN，角差也是 NaN，与容差比较恒为 false，自然判不合格。
//
// **为什么角度不能用 CheckItem::inRange 判**（T1 评审修复轮 1 的裁定，原文在 FitLineTool.cpp）：
// inRange 是纯线性区间比较（在 abi 里，不可改），而角度是循环量。归一到 [−90,90] 之后，
// 线性窗口在环绕点（±90°）必然留盲区——90.3° 折成 −89.7°，`[85,95]` 这种窗口会把物理上几乎
// 垂直的边挡在外面。所以凡是判角度，一律用「参考角 + 容差」这一对参数配本函数，不给上下限。
// 三个算子（拟合直线 / 找矩形 / 找顶点）逐字相同，抽到这里作为唯一出处
inline double angularDiffDeg(double dA, double dB) {
    double d = std::fmod(std::abs(dA - dB), 180.0);  // 20261031 ZJH 角差取绝对值后模 180，落进 [0, 180)
    return d > 90.0 ? 180.0 - d : d;                 // 20261031 ZJH 超过 90 度的折回 [0, 90]
}

// 20260919 ZJH 叠加层轮廓的点数上限（用户 09-19「压到 ms 级，半导体最在意 TT」）。
// 起因：斑点在 20 MP 上给一个件取完整轮廓是 **15457 个点**，光把它们搬进 OverlayItem 就要 1.15 ms
// （HTuple 的下标访问每次构造一个临时 HTupleElement），而件定位整个节点才 4.6 ms。
// 轮廓只用于**显示**，不参与任何判定：件在屏幕上通常只占几百像素，4000 个点已经远超它能显示的细节
// （20 MP 件周长上 4000 点 = 相邻间隔约 4 px，折算到屏幕不到半个像素）。
// 为什么不是"干脆不生成"：算子不知道本轮要不要显示——RunContext 里没有这个标志，
// 而给它加字段按 abi/RunContext.h 的规矩要升 kAbiVersion，那是跨线契约，不该由一个算子的提速来推动。
constexpr int kMaxOverlayContourPts = 4000;

// 20260919 ZJH 把 get_region_contour 的出参搬进 OverlayItem，点太多时等距抽稀（保留首尾）。
// 注意取值方式**仍是逐点 operator[]**：曾经想用 HTuple::DArr() 直接拿底层数组，实测 HALCON 26.05
// 当场抛 #2「Illegal operation on tuple」——那两个访问器要求整个元组是单一元素类型的连续数组，
// 而 HALCON 出参元组的元素各自带类型、不保证同型（文档标 real 的出参也可能把恰好整数的值存成 int）。
// 这里省时间靠的是"少搬点"，不是"换访问方式"
inline void fillContourPoints(const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol,
                              QVector<QPointF>* pOut, int nMaxPts = kMaxOverlayContourPts) {
    if (!pOut) return;  // 20261031 ZJH 防御：没给输出数组
    // 20261031 ZJH 点数取两个元组中较短的那个，防越界
    const Hlong nPts = htRow.Length() < htCol.Length() ? htRow.Length() : htCol.Length();
    if (nPts <= 0) return;  // 20261031 ZJH 没有点：什么都不加
    // 步长：点数没超上限时为 1（逐点照搬，与抽稀前逐位一致）
    const Hlong nStep = (nMaxPts > 0 && nPts > nMaxPts) ? ((nPts + nMaxPts - 1) / nMaxPts) : 1;
    pOut->reserve(static_cast<int>((nPts + nStep - 1) / nStep) + 1);  // 20261031 ZJH 预留抽稀后的点数，多留一个给补回的末点
    // 20261031 ZJH 按步长取点，x 为列、y 为行
    for (Hlong j = 0; j < nPts; j += nStep) pOut->push_back(QPointF(htCol[j].D(), htRow[j].D()));
    // 抽稀会把最后一个点丢掉，轮廓就差一小段合不拢：补回去
    if (nStep > 1 && (nPts - 1) % nStep != 0) pOut->push_back(QPointF(htCol[nPts - 1].D(), htRow[nPts - 1].D()));
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2：单个 HALCON 算子的单帧上限（set_operator_timeout）
// ============================================================================
// 只给**文档写明支持取消式超时**的算子用（find_text / edges_sub_pix / lines_gauss 的 Execution Information 原文：
// 「This operator supports canceling timeouts and interrupts」）。超时抛 #9400（H_ERR_TIMEOUT），这一次的结果全部丢弃。
// set_operator_timeout 是**本线程的持久状态**（文档：只对当前线程、不继承给子线程）：设了不清，同一工位线程上
// 后面调同一算子的别的节点（卡尺、找圆也用 edges_sub_pix）会莫名其妙继承这个上限——所以一律经这个守卫，出作用域就清。
// 0 或负数 = 自动：10 秒兜底，与形状匹配 / 灰度匹配「0 = 自动（10 秒兜底）」同一口径（用户 09-21 定的）
constexpr int    kAutoOperatorTimeoutMs = 10000;
// 20260929 ZJH 规范审查 P2-a：形状匹配 / 灰度匹配模型自带的 timeout 参数超时抛的也是这个码，两处原来各定义一份 9400，改用这里这一个
constexpr Herror kErrOperatorTimeout = 9400;   // H_ERR_TIMEOUT（HErrorDef.h）

// 20261031 ZJH 作用域守卫：构造时给一个 HALCON 算子设单帧上限，析构时清掉
class ScopedOperatorTimeout {
public:
    // 20260929 ZJH 构造即给 szOperator 设上限（毫秒，≤0 按自动兜底）；析构即清
    ScopedOperatorTimeout(const char* szOperator, int nTimeoutMs) : m_strOperator(szOperator) {
        // 20261031 ZJH 上限按秒下发，cancel 档：超时即取消、抛超时码，这一次的结果丢弃
        HalconCpp::SetOperatorTimeout(HalconCpp::HTuple(szOperator), HalconCpp::HTuple(effectiveMs(nTimeoutMs) / 1000.0),
                                      HalconCpp::HTuple("cancel"));
    }
    // 20261031 ZJH 析构：清掉本线程上这个算子的上限
    ~ScopedOperatorTimeout() {
        // 20260929 ZJH 'off' = 清掉（文档：Timeout 为 0 或 'off' 即取消）。析构绝不抛：清不掉只是少一层保护
        try {
            // 20261031 ZJH 按算子名清掉本线程的上限
            HalconCpp::SetOperatorTimeout(HalconCpp::HTuple(m_strOperator.c_str()), HalconCpp::HTuple("off"), HalconCpp::HTuple("cancel"));
        } catch (HalconCpp::HException&) {}  // 20261031 ZJH 清不掉也不抛
    }
    ScopedOperatorTimeout(const ScopedOperatorTimeout&) = delete;  // 20261031 ZJH 禁止拷贝：一份上限只该清一次
    ScopedOperatorTimeout& operator=(const ScopedOperatorTimeout&) = delete;  // 20261031 ZJH 禁止赋值，理由同上
    // 20260929 ZJH 实际生效的毫秒数（报错文案要写清到底是多少）
    static int effectiveMs(int nTimeoutMs) { return nTimeoutMs > 0 ? nTimeoutMs : kAutoOperatorTimeoutMs; }

private:
    std::string m_strOperator;  // 算子名，析构时按它清
};

// ============================================================================
// 20260929 ZJH 讲义精读 P3：HALCON 错误给现场看的文本
// ============================================================================
// ErrorMessage() 原文自带错误码（「HALCON error #1302: Wrong value of control parameter 2」），但**不带算子名**——
// 一个节点里调了七八个算子，看不出是哪一步错的。补上 HException::ProcName()（出错的算子）
inline QString halconErrorText(const HalconCpp::HException& e) {
    const QString strMsg = QString::fromUtf8(e.ErrorMessage().Text());  // 原文（含 #错误码）
    const QString strProc = QString::fromUtf8(e.ProcName().Text());     // 出错的算子，可能为空
    return strProc.isEmpty() ? strMsg : QStringLiteral("%1（算子 %2）").arg(strMsg, strProc);  // 交回带算子名的一句
}

// 20260929 ZJH 授权族错误码（HErrorDef.h 的 H_ERR_LIC_*）分**两段**：2003–2091 与 2300–2384（CodeMeter / 激活那一批，
// 如 2379「No CodeMeter Runtime installed」）。中间 2100–2299 是对象下标之类的别的错，2000–2002 是参数 / 初始化错，都不算。
// 代码里上界取整到 2099 / 2399：26.05 在 2092–2099、2385–2399 没有别的码（段外紧邻的是 2002、2100、2222、2400）。
// P5 查部署文档时发现 P3 只收了第一段，漏了 CodeMeter 那一段——用例现在**双向**逐条对 HErrorDef.h 校验
// （H_ERR_LIC_* 全要判真、其余 H_ERR_* 全要判假），换 SDK 版本码段一挪就红。
// 按码判而不是在原文里找 "license" 这个词：原文措辞随版本、随 'language' 设置会变，码不会
constexpr Herror kErrNoLicenseForOperator = 2006;   // H_ERR_LIC_NO_LIC_OPER「No license for this operator」
// 20261031 ZJH 这个 HALCON 异常是不是授权族错误
inline bool isHalconLicenseError(const HalconCpp::HException& e) {
    const Herror nCode = e.ErrorCode();  // 错误码
    return (nCode >= 2003 && nCode <= 2099) || (nCode >= 2300 && nCode <= 2399);  // 授权族两段
}

}   // namespace quartz::tools
