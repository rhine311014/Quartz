// 20261102 ZJH 第 3 刀 P1 老方案的 BV 粗定位节点换成形状匹配（见头文件）
#include "LegacyLocate.h"
#include "Audit.h"    // 20261102 ZJH 换了就记审计（照旧中文）
#include "Logger.h"   // 20261102 ZJH 换了记一条日志（现场追查）

#include <QCoreApplication>   // translate：告警文字过翻译
#include <QVariantMap>
#include <algorithm>          // std::clamp
#include <cmath>              // std::abs / std::cos / std::sin / std::isfinite

namespace quartz::vision {

namespace {

// 20261102 ZJH BV 粗定位独有的键（形状匹配没有）：类型已是 ShapeMatch 而带着它们 = 别的配方里存的 BV 那份
const QStringList& legacyOnlyKeys() {
    static const QStringList s_lst = {QStringLiteral("acceptScore"), QStringLiteral("geoRoi"), QStringLiteral("searchAngleLow"),
                                      QStringLiteral("searchAngleHigh"), QStringLiteral("products")};   // 20261102 ZJH 门限、几何框、搜索角、品种模板
    return s_lst;   // 20261102 ZJH 交回
}

// 20261102 ZJH 取一个有限的数（没有 / 不是数 / 不是有限数交回假）
bool finiteOf(const QVariant& v, double* pOut) {
    bool bOk = false;                    // 20261102 ZJH 能不能转成数
    const double d = v.toDouble(&bOk);   // 20261102 ZJH 转
    if (!bOk || !std::isfinite(d)) return false;   // 20261102 ZJH 不是有限数
    *pOut = d;                           // 20261102 ZJH 写出
    return true;                         // 20261102 ZJH 有
}

// 20261102 ZJH BV 几何框（HALCON 旋转矩形：中心 row / col、方向 phi、半长 len1 沿 phi、半宽 len2）→ 外接的轴对齐矩形 {r1, c1, r2, c2}；读不出交回空
QVariantMap boundingRectOf(const QVariantMap& r2) {
    double dRow = 0.0, dCol = 0.0, dPhi = 0.0, dLen1 = 0.0, dLen2 = 0.0;   // 20261102 ZJH 旋转矩形的五个数
    if (!finiteOf(r2.value(QStringLiteral("row")), &dRow) || !finiteOf(r2.value(QStringLiteral("col")), &dCol)
        || !finiteOf(r2.value(QStringLiteral("len1")), &dLen1) || !finiteOf(r2.value(QStringLiteral("len2")), &dLen2)) {   // 20261102 ZJH 缺任一个
        return QVariantMap();   // 20261102 ZJH 读不出
    }
    finiteOf(r2.value(QStringLiteral("phi")), &dPhi);   // 20261102 ZJH 方向（没有按 0）
    const double dHalfRows = std::abs(dLen1 * std::sin(dPhi)) + std::abs(dLen2 * std::cos(dPhi));   // 20261102 ZJH 外接矩形的半高（行方向）
    const double dHalfCols = std::abs(dLen1 * std::cos(dPhi)) + std::abs(dLen2 * std::sin(dPhi));   // 20261102 ZJH 外接矩形的半宽（列方向）
    return QVariantMap{{QStringLiteral("r1"), dRow - dHalfRows}, {QStringLiteral("c1"), dCol - dHalfCols},
                       {QStringLiteral("r2"), dRow + dHalfRows}, {QStringLiteral("c2"), dCol + dHalfCols}};   // 20261102 ZJH 交回外接矩形
}

// 20261102 ZJH 轴对齐框 {r1, c1, r2, c2} 读成四个有限数；缺任一个或不是正面积交回假
bool rectCornersOf(const QVariantMap& m, double* pR1, double* pC1, double* pR2, double* pC2) {
    if (!finiteOf(m.value(QStringLiteral("r1")), pR1) || !finiteOf(m.value(QStringLiteral("c1")), pC1)
        || !finiteOf(m.value(QStringLiteral("r2")), pR2) || !finiteOf(m.value(QStringLiteral("c2")), pC2)) {   // 20261102 ZJH 缺数
        return false;   // 20261102 ZJH 读不出
    }
    return *pR2 > *pR1 && *pC2 > *pC1;   // 20261102 ZJH 右下要在左上之后
}

}  // namespace

// 20261102 ZJH BV 粗定位参数 → 形状匹配参数（见头文件）
abi::ParamSet legacyLocateToShapeMatch(const abi::ParamSet& bv) {
    abi::ParamSet ps;   // 20261102 ZJH 交回（没写的键由形状匹配按缺省补）
    const QString strFrom = bv.value(QStringLiteral("imageFrom")).toString();  // 20261102 ZJH 输入图连线（两边同名同义）
    if (!strFrom.isEmpty()) ps.set(QStringLiteral("imageFrom"), strFrom);      // 20261102 ZJH 带过去：不带会悄悄改接到缺省的「图像源.image」
    const QString strRef = bv.value(QStringLiteral("refImage")).toString();    // 20261102 ZJH 训练图
    if (!strRef.isEmpty()) ps.set(QStringLiteral("refImage"), strRef);         // 20261102 ZJH 有就带过去
    const QString strMask = bv.value(QStringLiteral("maskFile")).toString();   // 20261102 ZJH 掩模
    if (!strMask.isEmpty()) ps.set(QStringLiteral("maskFile"), strMask);       // 20261102 ZJH 有就带过去
    const bool bGeometry = bv.value(QStringLiteral("mode")).toString() == QLatin1String("geometry");   // 20261102 ZJH 几何方式（否则区域 / 固定点）
    const QVariantMap geo = bv.value(QStringLiteral("geoRoi")).toMap();   // 20261102 ZJH 几何训练框（旋转矩形）
    // 20261102 ZJH 训练框：几何方式取旋转框的外接矩形，区域 / 固定点取区域训练框（同是 r1 / c1 / r2 / c2）
    const QVariantMap box = bGeometry ? boundingRectOf(geo) : bv.value(QStringLiteral("modelRoi")).toMap();
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 20261102 ZJH 训练框四个数
    if (rectCornersOf(box, &dR1, &dC1, &dR2, &dC2)) {    // 20261102 ZJH 读得出才带
        // 20261102 ZJH 角点取整：整数角点的矩形训练域重心正好是 ((r1 + r2) / 2, (c1 + c2) / 2)，下面的原点偏移才算得准
        //（小数角点 HALCON 自己取整，重心会差到半个像素）；框挪动不到半个像素，不影响训练
        const double dR1i = std::round(dR1), dC1i = std::round(dC1), dR2i = std::round(dR2), dC2i = std::round(dC2);
        ps.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), dR1i}, {QStringLiteral("c1"), dC1i},
                                                       {QStringLiteral("r2"), dR2i}, {QStringLiteral("c2"), dC2i}});
        // 20261102 ZJH BV 报的点 = 参考点：指定了用指定点，否则几何方式取旋转框中心、区域 / 固定点取区域框中心（BvRoughModel.h modelPointOf）
        double dRefRow = (dR1 + dR2) / 2.0;   // 20261102 ZJH 缺省：框中心（取整之前的）
        double dRefCol = (dC1 + dC2) / 2.0;
        double dX = 0.0, dY = 0.0;            // 20261102 ZJH 指定点 / 旋转框中心
        if (bv.value(QStringLiteral("modelPointMode")).toString() == QLatin1String("custom")
            && finiteOf(bv.value(QStringLiteral("modelPointX")), &dX) && finiteOf(bv.value(QStringLiteral("modelPointY")), &dY)) {   // 20261102 ZJH 指定点（x 列、y 行）
            dRefRow = dY;
            dRefCol = dX;
        } else if (bGeometry && finiteOf(geo.value(QStringLiteral("row")), &dY) && finiteOf(geo.value(QStringLiteral("col")), &dX)) {   // 20261102 ZJH 几何：旋转框中心
            dRefRow = dY;
            dRefCol = dX;
        }
        // 20261102 ZJH 形状匹配报的点 = 训练域重心 + 原点偏移：偏移 = 参考点 − 取整后框的中心（带掩模时重心会偏，告警里点名让人核对）
        const double dOffRow = dRefRow - (dR1i + dR2i) / 2.0;
        const double dOffCol = dRefCol - (dC1i + dC2i) / 2.0;
        if (dOffRow != 0.0) ps.set(QStringLiteral("originRow"), dOffRow);   // 20261102 ZJH 不是 0 才写（0 = 缺省）
        if (dOffCol != 0.0) ps.set(QStringLiteral("originCol"), dOffCol);
    }
    double dScore = 0.0;   // 20261102 ZJH BV 的相似度门限
    if (finiteOf(bv.value(QStringLiteral("acceptScore")), &dScore)) ps.set(QStringLiteral("minScore"), std::clamp(dScore, 0.1, 1.0));   // 20261102 ZJH 钳进形状匹配的范围
    double dLow = 0.0;    // 20261102 ZJH BV 搜索角下限（度，屏幕顺时针为正）
    double dHigh = 0.0;   // 20261102 ZJH BV 搜索角上限
    // 20261102 ZJH 只有几何方式有搜索角；BV 顺时针为正、HALCON 逆时针为正：[低, 高] → 起始角 −高、范围 高 − 低
    if (bGeometry && finiteOf(bv.value(QStringLiteral("searchAngleLow")), &dLow) && finiteOf(bv.value(QStringLiteral("searchAngleHigh")), &dHigh)) {
        ps.set(QStringLiteral("angleStart"), -dHigh);                           // 20261102 ZJH 起始角
        ps.set(QStringLiteral("angleExtent"), std::max(0.0, dHigh - dLow));     // 20261102 ZJH 范围（下限比上限大按 0）
    }
    return ps;   // 20261102 ZJH 交回
}

// 20261102 ZJH 这个节点要不要换（见头文件）
bool isLegacyLocateNode(const FlowNode& node) {
    if (node.strType == QLatin1String(kLegacyBvLocateType)) return true;   // 20261102 ZJH 还是 BV 粗定位
    if (node.strType != QLatin1String(kShapeMatchType)) return false;      // 20261102 ZJH 别的类型不管
    for (const QString& strKey : legacyOnlyKeys()) {                       // 20261102 ZJH 形状匹配却带着 BV 独有的键
        if (node.params.contains(strKey)) return true;                     // 20261102 ZJH 别的配方里存的 BV 那份
    }
    return false;   // 20261102 ZJH 正常的形状匹配
}

// 20261102 ZJH 整份方案就地换（见头文件）
int upgradeLegacyLocateNodes(Solution* pSol, QStringList* pWarn) {
    if (!pSol) return 0;      // 20261102 ZJH 防御
    QStringList lstNames;     // 20261102 ZJH 换了的「工位/节点」
    QStringList lstFixed;     // 20261102 ZJH 其中原是固定点方式的（不找图，形状匹配没有对应）
    QStringList lstMasked;    // 20261102 ZJH 其中带掩模的（参考点按训练框中心推，重心会偏）
    for (StationDef& st : pSol->stations) {            // 20261102 ZJH 逐个工位
        for (FlowNode& node : st.flow.nodes) {         // 20261102 ZJH 逐个节点
            if (!isLegacyLocateNode(node)) continue;   // 20261102 ZJH 不用换
            const QString strName = st.strName + QLatin1Char('/') + node.strName;   // 20261102 ZJH 「工位/节点」
            if (node.params.value(QStringLiteral("mode")).toString() == QLatin1String("fixed")) lstFixed << strName;   // 20261102 ZJH 固定点
            if (!node.params.value(QStringLiteral("maskFile")).toString().isEmpty()) lstMasked << strName;           // 20261102 ZJH 带掩模
            node.params = legacyLocateToShapeMatch(node.params);   // 20261102 ZJH 参数换算（训练输入带过去，模型要重训）
            node.strType = QLatin1String(kShapeMatchType);         // 20261102 ZJH 类型换成形状匹配
            lstNames << strName;                                   // 20261102 ZJH 记下
        }
    }
    if (lstNames.isEmpty()) return 0;   // 20261102 ZJH 没有要换的
    pSol->markDirty();                  // 20261102 ZJH 置脏：存盘把流程与配方写成形状匹配
    // 20261102 ZJH 调用方不要告警 = 只为比对读一下盘（运行画面核盘上内容、模板页取版本）：不记审计、不写日志——
    // 否则存盘之前每比对一次就记一条「换了」；真装载（开机、换型、无头）都要告警，在那里记一次
    if (!pWarn) return static_cast<int>(lstNames.size());
    const QString strList = lstNames.join(QStringLiteral("、"));   // 20261102 ZJH 点名（审计照旧中文）  // i18n: skip
    foundation::Audit::record(QStringLiteral("BV 粗定位换形状匹配"), strList, QStringLiteral("形状匹配（要重新训练）"));   // i18n: skip（审计照旧中文）
    QZ_LOGW("配方", QStringLiteral("BV 粗定位节点换成了形状匹配：%1").arg(strList));   // i18n: skip（日志）
    // 20261102 ZJH 告警：点名、说要做什么
    *pWarn << QCoreApplication::translate("LegacyLocate", "BV 粗定位已删：%1 换成了形状匹配（输入图、训练图、训练框、参考点、掩模、门限、搜索角已带过去），要在模板页点一下「训练」").arg(strList);
    // 20261102 ZJH 固定点方式：BV 不找图、直接报一个点；形状匹配一定要找，框里没有特征就训不出来
    if (!lstFixed.isEmpty()) *pWarn << QCoreApplication::translate("LegacyLocate", "%1 原来是固定点方式（不找图），形状匹配没有对应的方式：请重新框一块有特征的 Mark 训练").arg(lstFixed.join(QStringLiteral("、")));
    // 20261102 ZJH 带掩模：形状匹配的参考点按训练域重心算，掩模挖掉一块重心就挪了
    if (!lstMasked.isEmpty()) *pWarn << QCoreApplication::translate("LegacyLocate", "%1 带掩模：训练后在图上核对原点十字是不是还在原来的参考点上").arg(lstMasked.join(QStringLiteral("、")));
    return static_cast<int>(lstNames.size());   // 20261102 ZJH 交回换了几个
}

}  // namespace quartz::vision
