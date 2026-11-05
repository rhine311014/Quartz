#include "InstanceRun.h"
#include "BaseTransform.h"     // homFromTuple：bases 六元组 → 坐标系
#include "CheckItem.h"         // 保留字段名、检查项键
#include "InstanceRegions.h"   // instanceViewFields：源的第 i 个视图表
#include "Overlay.h"           // 20260928 ZJH ⑤b P3a：序号标签、图形外框

#include <QSet>

#include <algorithm>   // std::max / std::sort
#include <cmath>       // std::isnan
#include <limits>      // quiet_NaN
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260928 ZJH 声明为数值的类型：占位写 NaN（判不合格并点名 #k）；其余（Bool / 文本 / 未知）写无效 QVariant（R7：Bool / 文字不用 false / 空串当占位）
bool isNumericType(int nType) {
    switch (nType) {  // 20261031 ZJH 按元类型编号分流
    case QMetaType::Double:  // 20261031 ZJH 双精度
    case QMetaType::Float:   // 20261031 ZJH 单精度
    case QMetaType::Int:     // 20261031 ZJH 有符号整数
    case QMetaType::UInt:    // 20261031 ZJH 无符号整数
    case QMetaType::LongLong:  // 20261031 ZJH 64 位有符号
    case QMetaType::ULongLong:  // 20261031 ZJH 64 位无符号
    case QMetaType::Short:      // 20261031 ZJH 短整数
    case QMetaType::UShort:     // 20261031 ZJH 无符号短整数
    case QMetaType::Long:       // 20261031 ZJH 长整数
    case QMetaType::ULong:      // 20261031 ZJH 无符号长整数
        return true;   // 数值
    default:           // 20261031 ZJH 布尔、文本与其余类型
        return false;  // 非数值
    }
}

// 20260928 ZJH 一个位置没有值时写什么
QVariant placeholderOf(int nType) {
    // 20261031 ZJH 数值写 NaN 当缺值，其余写无效值
    return isNumericType(nType) ? QVariant(std::numeric_limits<double>::quiet_NaN()) : QVariant();
}

// 20260928 ZJH 状态的全序（数大 = 更差，R7）；跳过不参与比较（全部跳过另行处理）
int severityOf(abi::ToolStatus s) {
    switch (s) {  // 20261031 ZJH 按状态给出严重度
    case abi::ToolStatus::Aborted:     return 7;  // 20261031 ZJH 被停止：最严重
    case abi::ToolStatus::Failed:      return 6;  // 20261031 ZJH 运行失败
    case abi::ToolStatus::ConfigError: return 5;  // 20261031 ZJH 配置错
    case abi::ToolStatus::BadInput:    return 4;  // 20261031 ZJH 输入错
    case abi::ToolStatus::NotFound:    return 3;  // 20261031 ZJH 没找到
    case abi::ToolStatus::Timeout:     return 2;  // 20261031 ZJH 超时
    case abi::ToolStatus::Ok:          return 1;  // 20261031 ZJH 正常
    case abi::ToolStatus::Skipped:     return 0;  // 20261031 ZJH 跳过：最轻
    }
    return 0;   // 不会到这里（枚举已穷举）；MSVC 要求有返回
}

// 20260928 ZJH 状态的中文短词（算子没写原因时拿它顶上，免得原因串只剩一个「#2」）
QString statusWord(abi::ToolStatus s) {
    switch (s) {  // 20261031 ZJH 按状态取短词
    case abi::ToolStatus::Failed:      return QCoreApplication::translate("InstanceRun", "失败");  // 20261031 ZJH 运行失败
    case abi::ToolStatus::ConfigError: return QCoreApplication::translate("InstanceRun", "配置错");  // 20261031 ZJH 配置错误
    case abi::ToolStatus::BadInput:    return QCoreApplication::translate("InstanceRun", "输入错");  // 20261031 ZJH 输入不合法
    case abi::ToolStatus::NotFound:    return QCoreApplication::translate("InstanceRun", "没找到");  // 20261031 ZJH 没找到目标
    case abi::ToolStatus::Timeout:     return QCoreApplication::translate("InstanceRun", "超时");   // 20261031 ZJH 截止时间已过
    case abi::ToolStatus::Aborted:     return QCoreApplication::translate("InstanceRun", "停止");   // 20261031 ZJH 被停止
    case abi::ToolStatus::Ok:  // 20261031 ZJH 正常不需要短词
    case abi::ToolStatus::Skipped:     break;  // 20261031 ZJH 跳过也不需要
    }
    return QString();          // 20261031 ZJH 正常与跳过：返回空串
}

// 20260928 ZJH 一个的原因（给人看）：超时一律写中文（引擎截止分支从 P8 起也写中文；这里不看原文，统一成一句）；
// 算子没写原因的用状态词顶上
QString reasonOf(abi::ToolStatus status, const QString& strErr) {
    // 20261031 ZJH 超时统一写一句，不看算子原文
    if (status == abi::ToolStatus::Timeout) return QCoreApplication::translate("InstanceRun", "超时（工位截止时间已过）");
    // 20261031 ZJH 算子没写原因：用状态短词拼一句
    if (strErr.isEmpty()) return QCoreApplication::translate("InstanceRun", "没跑成（%1）").arg(statusWord(status));
    return strErr;  // 20261031 ZJH 算子写了原因：原样用
}

// 20260928 ZJH 出错 = 既不是 Ok 也不是跳过
bool isErrorStatus(abi::ToolStatus s) { return s != abi::ToolStatus::Ok && s != abi::ToolStatus::Skipped; }

// 20260928 ZJH 写回时保持单值的保留字段（显示包、引擎、判定、{result} 都直接取 first()）；ok 另有口径，不在此列
bool isSingleReserved(const QString& strField) {
    // 20261031 ZJH 跳过标记、分支结论、来源文字这三个保持单值
    return strField == QLatin1String(abi::kFieldSkipped) || strField == QLatin1String(abi::kFieldBranch) || strField == QLatin1String("sourceText");
}

// 20260928 ZJH ⑤b P3a：一组叠加图形的外框左上角（x = 列最小、y = 行最小）。折线 / 矩形看顶点、圆看外切正方形、文字看锚点；一个点都没有返回假
bool overlayTopLeft(const QVariantList& lstOverlay, QPointF* pPt) {
    bool bAny = false;   // 有没有点
    double dMinX = 0.0, dMinY = 0.0;                    // 20261031 ZJH 目前见到的最小列与最小行
    // 20261031 ZJH 收一个点：更新最小行列
    const auto take = [&bAny, &dMinX, &dMinY](double dX, double dY) {
        if (std::isnan(dX) || std::isnan(dY)) return;   // 坏点不算
        if (!bAny) { dMinX = dX; dMinY = dY; bAny = true; return; }  // 20261031 ZJH 第一个点：直接作为初值
        dMinX = std::min(dMinX, dX);                    // 20261031 ZJH 列取更小的
        dMinY = std::min(dMinY, dY);                    // 20261031 ZJH 行取更小的
    };
    for (const abi::OverlayItem& ov : abi::overlaysFromList(lstOverlay)) {  // 20261031 ZJH 逐个叠加图元
        if (ov.kind == abi::OverlayKind::Circle) {              // 20261031 ZJH 圆单独算外切正方形
            take(ov.dCol - ov.dRadius, ov.dRow - ov.dRadius);   // 圆：外切正方形的左上
            continue;
        }
        for (const QPointF& pt : ov.pts) take(pt.x(), pt.y());   // 折线 / 矩形 / 文字锚点
    }
    if (bAny && pPt) *pPt = QPointF(dMinX, dMinY);               // 20261031 ZJH 有点才回写左上角
    return bAny;  // 20261031 ZJH 返回有没有点
}

// 20260928 ZJH ⑤b P3a：第 i 个的件位置可用（在表里、行列都不是 NaN）
bool anchorOf(const QVector<QPointF>& vecAnchor, int i, QPointF* pPt) {
    if (i < 0 || i >= vecAnchor.size()) return false;  // 20261031 ZJH 下标越界：没有位置
    const QPointF& pt = vecAnchor.at(i);               // 20261031 ZJH 第 i 个的件位置
    if (std::isnan(pt.x()) || std::isnan(pt.y())) return false;  // 20261031 ZJH 行或列是 NaN：位置算不出来
    if (pPt) *pPt = pt;  // 20261031 ZJH 回写位置
    return true;         // 20261031 ZJH 位置可用
}

}   // namespace

// 20261031 ZJH 源这一轮找到了几个：按行坐标列表的长度算，源没出结果返回 -1
int instanceCountOf(const abi::ResultTable& table, const QString& strSource) {
    const QString strKey = abi::ResultTable::keyOf(strSource, QStringLiteral("rows"));  // 20261031 ZJH 源的行坐标列表在结果表里的键
    if (!table.hasScalar(strKey)) return -1;   // 源没跑出结果（上一轮没跑、或跑之前就失败了）
    return static_cast<int>(table.scalar(strKey).size());   // 找到的个数
}

// 20261031 ZJH 源是不是固定穴位模式，是的话回写每个穴有没有件
bool cavityModeOf(const abi::ResultTable& table, const QString& strSource, QVector<bool>* pFilled) {
    const QVariantList lst = table.scalar(abi::ResultTable::keyOf(strSource, QLatin1String(abi::kFieldCavityFilled)));  // 20261031 ZJH 源写的逐穴占用表
    if (lst.isEmpty()) return false;   // 没有这个键（变长模式）/ 空表：不是穴位模式
    if (pFilled) {                     // 20261031 ZJH 调用方要逐穴占用
        pFilled->clear();              // 20261031 ZJH 先清空再逐个填
        for (const QVariant& v : lst) *pFilled << v.toBool();   // 无效值（占位）toBool 为假：算空
    }
    return true;                       // 20261031 ZJH 是穴位模式
}

// 20261031 ZJH 把源的第 i 个写成隔离表里的单值视图，并按第 i 个的位姿写坐标系，位姿无效返回假
bool writeInstanceView(abi::ResultTable& ti, const abi::ResultTable& t0, const QString& strSource, const QString& strType, int i,
                       HalconCpp::HHomMat2D* pHom) {
    // 20260928 ZJH 标量 ← 逐个列表的第 i 个。坐标系不走标量（另按 bases 写 frameMat）
    for (const auto& pr : instanceViewFields(strType)) {
        if (pr.first == QLatin1String(abi::kFieldBase)) continue;   // base ← bases 在下面单独处理
        const QVariantList lst = t0.scalar(abi::ResultTable::keyOf(strSource, pr.second));  // 20261031 ZJH 源在主表里的逐个列表
        // 列表不够长（老数据没有这条列表）写空：读者看到「缺」，不拿第 1 个冒充第 i 个（⑤a 那种静默错）
        ti.setScalar(strSource, pr.first, i < lst.size() ? QVariantList{lst.at(i)} : QVariantList());
    }
    // 20260928 ZJH 形变的 hom 只有第 1 个的 9 个数：区内没有读它的算子，写空免得被当成这一个的
    if (t0.hasScalar(abi::ResultTable::keyOf(strSource, QStringLiteral("hom")))) ti.setScalar(strSource, QStringLiteral("hom"), {});
    // 20260928 ZJH 位姿：bases[i] 是六元组（BaseTransform.h 的 homToTuple）；缺或含 NaN = 这一个的位姿算不出来
    const QVariantList bases = t0.scalar(abi::ResultTable::keyOf(strSource, QStringLiteral("bases")));
    if (i >= bases.size()) return false;   // bases 比 rows 短（不该发生）：当位姿无效
    const QVariantList tuple = bases.at(i).toList();  // 20261031 ZJH 第 i 个的位姿六元组
    if (tuple.size() != 6) return false;   // 不是六元组
    for (const QVariant& v : tuple) {                 // 20261031 ZJH 逐个核六元组里有没有 NaN
        if (std::isnan(v.toDouble())) return false;   // 坏位姿占位（nanHomTuple）
    }
    const HalconCpp::HHomMat2D hom = abi::homFromTuple(tuple);        // 20261031 ZJH 由六元组还原成二维变换
    ti.setFrameMat(strSource, QLatin1String(abi::kFieldBase), hom);   // 区内按表读 <源>.base 的也拿到这一个的
    if (pHom) *pHom = hom;  // 20261031 ZJH 调用方要变换就回写
    return true;   // 位姿有效
}

// 20261031 ZJH 把区内一个节点逐个跑出的 N 份报告合并成一条：耗时求和、状态取最差、原因带序号
NodeReport mergeInstanceReports(const QString& strNode, const QVector<NodeReport>& vecPer, bool bCavity) {
    NodeReport out;                     // 20261031 ZJH 合并后的报告
    out.strName = strNode;              // 20261031 ZJH 节点名
    if (vecPer.isEmpty()) return out;   // 一个都没跑（调用方不该这样调）：给一条空的 Ok
    for (const NodeReport& nr : vecPer) out.nUs += nr.nUs;   // 耗时求和：画布卡片「6 个 · 72.0 ms」按总耗时
    // 20260928 ZJH 全部是跳过（停用 / 不适用 / 沿用上次对每一个都一样）：记跳过，保留原因与原文（与个无关，不加序号）
    const bool bAllSkipped = std::all_of(vecPer.cbegin(), vecPer.cend(), [](const NodeReport& nr) { return nr.status == abi::ToolStatus::Skipped; });
    if (bAllSkipped) {  // 20261031 ZJH 每一个都被跳过
        out.status = abi::ToolStatus::Skipped;  // 20261031 ZJH 合并后也记跳过
        out.skipReason = vecPer.first().skipReason;  // 20261031 ZJH 跳过原因取第一个的
        out.strErr = vecPer.first().strErr;          // 20261031 ZJH 原文取第一个的
        return out;  // 20261031 ZJH 返回跳过报告
    }
    // 20260928 ZJH 状态取最差（跳过不参与）
    int nWorst = 0;
    for (const NodeReport& nr : vecPer) {  // 20261031 ZJH 逐个比严重度
        if (nr.status == abi::ToolStatus::Skipped) continue;  // 20261031 ZJH 跳过的不参与
        if (severityOf(nr.status) > nWorst) {                 // 20261031 ZJH 比目前最差的还差
            nWorst = severityOf(nr.status);                   // 20261031 ZJH 记下新的最差严重度
            out.status = nr.status;  // 20261031 ZJH 状态取这一个的
        }
    }
    QVector<int> vecErr;   // 出错的个（下标）
    for (int i = 0; i < vecPer.size(); ++i) {  // 20261031 ZJH 收集出错的下标
        if (isErrorStatus(vecPer[i].status)) vecErr << i;  // 20261031 ZJH 既非正常也非跳过：算出错
    }
    if (vecErr.isEmpty()) {                    // 20261031 ZJH 没有出错的个
        // 20260928 ZJH 全部跑成（可能带提示）：每一个的提示都一样 → 原样；否则第一个非空的加序号
        // 20260928 ZJH ⑤b P4：跳过的个（只跑第 k 个时其余个）的原因不是提示，不参与——原先合并出「#1 本轮只跑第 3 个」挂在节点上
        int nFirst = -1;                 // 20261031 ZJH 第一个带提示的下标
        bool bSame = true;               // 20261031 ZJH 跑了的个提示是否都一样
        const QString* pRef = nullptr;   // 第一个跑了的个的提示：「都一样」拿它比
        for (int i = 0; i < vecPer.size(); ++i) {  // 20261031 ZJH 逐个看提示
            if (vecPer[i].status == abi::ToolStatus::Skipped) continue;  // 20261031 ZJH 跳过的个不参与
            if (!pRef) pRef = &vecPer[i].strErr;   // 20261031 ZJH 记下第一个跑了的个的提示作为基准
            if (nFirst < 0 && !vecPer[i].strErr.isEmpty()) nFirst = i;   // 20261031 ZJH 记下第一个非空提示的下标
            if (vecPer[i].strErr != *pRef) bSame = false;                // 20261031 ZJH 有不一样的就不能原样用
        }
        if (nFirst < 0) return out;   // 都没提示
        out.strErr = bSame ? vecPer[nFirst].strErr : abi::instanceTagText(nFirst, bCavity) + QLatin1Char(' ') + vecPer[nFirst].strErr;   // 20260928 ZJH ⑤b P5a：写法统一
        return out;                   // 20261031 ZJH 返回不带错误的合并报告
    }
    const int nFirst = vecErr.first();  // 20261031 ZJH 第一个出错的个
    const QString strReason = reasonOf(vecPer[nFirst].status, vecPer[nFirst].strErr);  // 20261031 ZJH 它的原因（给人看）
    // 20260928 ZJH 与个无关：每一个都出了同一种错、原因一样（汇合读不适用的配置错这类）→ 不加序号
    bool bSame = vecErr.size() == vecPer.size();
    for (int i : vecErr) {  // 20261031 ZJH 逐个核出错的个
        // 20261031 ZJH 状态或原因不同：要加序号
        if (vecPer[i].status != vecPer[nFirst].status || reasonOf(vecPer[i].status, vecPer[i].strErr) != strReason) bSame = false;
    }
    if (bSame) {            // 20261031 ZJH 每一个都同样出错
        out.strErr = strReason;  // 20261031 ZJH 原因不加序号
        return out;              // 20261031 ZJH 返回合并报告
    }
    out.strErr = abi::instanceTagText(nFirst, bCavity) + QLatin1Char(' ') + strReason;   // 第一个出错的（1 起，与界面、导出同一记法；穴位模式「k 号穴」）
    // 20261031 ZJH 不止一个出错：补一句还有几个
    if (vecErr.size() > 1) out.strErr += QCoreApplication::translate("InstanceRun", "；另有 %1 个出错").arg(vecErr.size() - 1);
    return out;  // 20261031 ZJH 返回合并报告
}

// 20261031 ZJH 把区内一个节点逐个跑出的结果按声明合并写回主表：ok 与 oks、检查项、叠加图形、其余字段
void writeBackInstances(abi::ResultTable& table, const QString& strNode, const QVector<abi::FieldDesc>& vecDecl,
                        const QVector<InstanceSnap>& vecSnap, const QVector<QPointF>& vecAnchor, bool bCavity) {
    const int nN = static_cast<int>(vecSnap.size());   // 个数
    if (nN == 0) return;                      // 20261031 ZJH 一个都没有：不写
    QHash<QString, abi::FieldDesc> mapDecl;   // 字段名 → 声明
    for (const abi::FieldDesc& fd : vecDecl) mapDecl.insert(fd.strName, fd);  // 20261031 ZJH 建字段名到声明的索引
    const QString strOk = QLatin1String(abi::kFieldOk);                       // 20261031 ZJH 合格字段名
    const QString strItems = QLatin1String(abi::kFieldItems);                 // 20261031 ZJH 检查项字段名
    const QString strOverlay = QLatin1String(abi::kFieldOverlay);             // 20261031 ZJH 叠加图形字段名

    // ---- 20260928 ZJH ① ok / oks（Ruling ⑤b-h：ok 保持单值——显示包、④ 的 anyNgSoFar、判定、{result} 都只取 first()）----
    bool bAnyWroteOk = false;        // 有哪一个写了 ok
    bool bAllOkOrSkipped = true;     // 每一个都是 Ok 或跳过
    QVector<bool> vecOkI(nN, false);  // 逐个的结论：状态 Ok 且写了 ok 且为真（缺了算假）
    for (int i = 0; i < nN; ++i) {   // 20261031 ZJH 逐个汇总合格结论
        const QVariantList lstOk = vecSnap[i].mapScalars.value(strOk);  // 20261031 ZJH 这一个写的合格值
        if (!lstOk.isEmpty()) bAnyWroteOk = true;                       // 20261031 ZJH 写了 ok 就记下
        if (isErrorStatus(vecSnap[i].status)) bAllOkOrSkipped = false;  // 20261031 ZJH 有一个出错：不是全部正常
        // 20261031 ZJH 这一个合格：状态正常、写了 ok 且为真
        vecOkI[i] = vecSnap[i].status == abi::ToolStatus::Ok && !lstOk.isEmpty() && lstOk.first().toBool();
    }
    const bool bWriteOk = bAnyWroteOk || !bAllOkOrSkipped;   // 都没写且都正常（停用、只出图的节点）：同今天，不写
    if (bWriteOk) {  // 20261031 ZJH 要写合格字段
        bool bAll = true;  // 20261031 ZJH 全部跑了的个是否都合格
        QVariantList lstOks;  // 20261031 ZJH 逐个合格列表
        for (int i = 0; i < nN; ++i) {  // 20261031 ZJH 逐个填
            // 20260928 ZJH ⑤b P4（Ruling ⑤b-ae）：跳过的个（只跑第 k 个时其余个）这一轮没有结论——不进与，oks 该位写无效占位（简报算第一个不合格时跳过它）。
            // 全部跳过走不到这里：没人写 ok、也没人出错，bWriteOk 为假
            if (vecSnap[i].status == abi::ToolStatus::Skipped) {
                lstOks << QVariant();  // 20261031 ZJH 跳过的个写无效占位
                continue;
            }
            bAll = bAll && vecOkI[i];  // 20261031 ZJH 与上这一个的结论
            lstOks << vecOkI[i];       // 20261031 ZJH 记下这一个的结论
        }
        table.setScalar(strNode, strOk, {bAll});  // 20261031 ZJH 单值合格：全部跑了的个都合格才合格
        table.setScalar(strNode, QLatin1String(abi::kFieldOks), lstOks);  // 20261031 ZJH 逐个合格列表
    }
    // 20260928 ZJH 不合格的个（挑无轴载荷用）：写了 ok 的与 oks 同口径；都没写 ok 时按状态
    QVector<bool> vecBad(nN, false);
    for (int i = 0; i < nN; ++i) vecBad[i] = bWriteOk ? !vecOkI[i] : isErrorStatus(vecSnap[i].status);  // 20261031 ZJH 逐个定是否不合格

    // ---- 20260928 ZJH ② items：首尾相接、逐条盖 inst；没跑成且一项都没出的个补 NaN 项（Ruling ⑤b-w）----
    QVector<QPair<QString, QString>> vecItemKeys;              // 出现过的（名, 来源），按首次出现的顺序
    QHash<QPair<QString, QString>, QVariantMap> mapItemTpl;    // （名, 来源）→ 第一次出现的那一项（补项照它的限值与单位）
    bool bAnyItems = false;                                    // 有哪一个写了 items 键（写了空表也算）
    for (const InstanceSnap& snap : vecSnap) {                 // 20261031 ZJH 扫每一个，收集出现过的检查项
        const auto itItems = snap.mapScalars.constFind(strItems);  // 20261031 ZJH 这一个的检查项
        if (itItems == snap.mapScalars.cend()) continue;           // 20261031 ZJH 这一个没写检查项：跳过
        bAnyItems = true;  // 20261031 ZJH 有人写了检查项
        for (const QVariant& v : itItems.value()) {                // 20261031 ZJH 逐条检查项
            const QVariantMap m = v.toMap();                       // 20261031 ZJH 一条检查项
            // 20261031 ZJH 以名字与来源作为检查项的身份
            const QPair<QString, QString> key(m.value(QStringLiteral("name")).toString(), m.value(QStringLiteral("source")).toString());
            if (mapItemTpl.contains(key)) continue;                // 20261031 ZJH 见过的不再收
            vecItemKeys << key;  // 20261031 ZJH 记下首次出现的顺序
            mapItemTpl.insert(key, m);  // 20261031 ZJH 记下模板
        }
    }
    QVariantList lstItems;              // 20261031 ZJH 合并后的检查项
    for (int i = 0; i < nN; ++i) {      // 20261031 ZJH 逐个拼接
        QPointF ptAnchor;                                         // 这一个的件位置
        const bool bAnchor = anchorOf(vecAnchor, i, &ptAnchor);   // 20260928 ZJH ⑤b P3a：知道位置才盖 r / c
        // 20261031 ZJH 给一条检查项盖上这一个的行列位置
        const auto stampPos = [bAnchor, &ptAnchor](QVariantMap& m) {
            if (!bAnchor) return;  // 20261031 ZJH 不知道位置：不盖
            m.insert(QLatin1String(abi::kItemRow), ptAnchor.y());   // 行
            m.insert(QLatin1String(abi::kItemCol), ptAnchor.x());   // 列
        };
        const QVariantList lstMine = vecSnap[i].mapScalars.value(strItems);  // 20261031 ZJH 这一个自己出的检查项
        for (const QVariant& v : lstMine) {               // 20261031 ZJH 逐条盖序号与位置
            QVariantMap m = v.toMap();                    // 20261031 ZJH 拷一份再改
            m.insert(QLatin1String(abi::kItemInst), i);   // 盖序号（0 起）：直接改 QVariantMap，经 CheckItem 往返会吞未知键
            if (bCavity) m.insert(QLatin1String(abi::kItemCavity), true);   // 20260928 ZJH ⑤b P5a：序号是穴位号（界面、导出写「k 号穴」）
            stampPos(m);  // 20261031 ZJH 盖位置
            lstItems << m;                      // 20261031 ZJH 收进合并表
        }
        if (!lstMine.isEmpty() || !isErrorStatus(vecSnap[i].status)) continue;   // 出了项、或跑成了只是没出项：不替它补
        for (const auto& key : vecItemKeys) {   // 没跑成、一项都没出：按同节点别的个出过的补一条 NaN 项，表与 SPC 不静默缺行
            QVariantMap m = mapItemTpl.value(key);  // 20261031 ZJH 照模板拷一份
            m.insert(QStringLiteral("value"), std::numeric_limits<double>::quiet_NaN());  // 20261031 ZJH 值写 NaN
            m.insert(QStringLiteral("ok"), false);  // 20261031 ZJH 判不合格
            m.insert(QLatin1String(abi::kItemNote), reasonOf(vecSnap[i].status, vecSnap[i].strErr));  // 20261031 ZJH 备注写这一个没跑成的原因
            m.insert(QLatin1String(abi::kItemInst), i);                     // 20261031 ZJH 盖序号
            if (bCavity) m.insert(QLatin1String(abi::kItemCavity), true);   // 20260928 ZJH ⑤b P5a
            stampPos(m);   // 模板取自算子的输出（算子不写位置），盖这一个的
            lstItems << m;  // 20261031 ZJH 收进合并表
        }
    }
    // 20261031 ZJH 有人写过检查项，或补了项：写回主表
    if (bAnyItems || !lstItems.isEmpty()) table.setScalar(strNode, strItems, lstItems);

    // ---- 20260928 ZJH ③ overlay：首尾相接 ----
    bool bAnyOverlay = false;
    QVariantList lstOverlay;  // 20261031 ZJH 合并后的叠加图形
    for (const InstanceSnap& snap : vecSnap) {  // 20261031 ZJH 逐个拼接叠加图形
        const auto itOv = snap.mapScalars.constFind(strOverlay);  // 20261031 ZJH 这一个的叠加图形
        if (itOv == snap.mapScalars.cend()) continue;             // 20261031 ZJH 没画：跳过
        bAnyOverlay = true;                     // 20261031 ZJH 有人画了东西
        lstOverlay += itOv.value();             // 20261031 ZJH 接在后面
    }
    // 20260928 ZJH ⑤b P3a：再给每一个补一个序号标签「#k」（R7 / R12：选中区内节点时看得到每个框是第几个）。放在这一个图形外框的左上角，
    // 这一个没画东西（没跑成）就放在件位置；颜色按这一个在本节点的结论。只给画东西的节点补——只出图的节点不补，免得件位置上叠一堆「#k」
    if (bAnyOverlay) {
        for (int i = 0; i < nN; ++i) {  // 20261031 ZJH 逐个补序号标签
            if (vecSnap[i].status == abi::ToolStatus::Skipped) continue;   // 20260928 ZJH ⑤b P4：这一轮没跑的个不标（只跑第 k 个时其余个）
            QPointF ptTag;              // 20261031 ZJH 标签放的位置
            if (!overlayTopLeft(vecSnap[i].mapScalars.value(strOverlay), &ptTag) && !anchorOf(vecAnchor, i, &ptTag)) continue;   // 放哪都不知道：不标
            abi::OverlayItem tag;       // 20261031 ZJH 序号标签
            tag.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字图元
            // 按这一个的结论；不出结论的节点（没写 ok 且每一个都跑成 / 跳过——有一个没跑成就会写 ok）中性色
            tag.color = bWriteOk ? (vecOkI[i] ? abi::OverlayColor::Ok : abi::OverlayColor::Ng) : abi::OverlayColor::Info;
            tag.pts = {ptTag};                  // 20261031 ZJH 锚点
            tag.strText = abi::instanceTagText(i, bCavity);   // 1 起，与原因、判定、导出同一记法（R1；穴位模式「k 号穴」）
            lstOverlay << tag.toVariant();                    // 20261031 ZJH 收进叠加图形
        }
        table.setScalar(strNode, strOverlay, lstOverlay);     // 20261031 ZJH 写回主表
    }

    // ---- 20260928 ZJH ④ 其余字段按声明分三类：标量 / 有轴列表 / 无轴载荷（没声明的也算载荷）----
    QSet<QString> setFields;   // 各个写过的字段的并集
    for (const InstanceSnap& snap : vecSnap) {  // 20261031 ZJH 逐个收集写过的字段名
        for (auto it = snap.mapScalars.cbegin(); it != snap.mapScalars.cend(); ++it) setFields.insert(it.key());  // 20261031 ZJH 这一个写过的每个键
    }
    QStringList lstFields(setFields.cbegin(), setFields.cend());  // 20261031 ZJH 转成列表以便排序
    std::sort(lstFields.begin(), lstFields.end());   // 定序：写回与用例都稳定
    QHash<QString, QStringList> mapAxisFields;   // 轴名 → 该轴上的列表字段
    QStringList lstPayload;                      // 无轴载荷 + 没声明的键
    // 20261031 ZJH 逐字段按种类写回
    for (const QString& strField : lstFields) {
        if (strField == strOk || strField == strItems || strField == strOverlay) continue;   // 上面已处理
        if (isSingleReserved(strField)) {   // 单值保留字段：取第一个写了的
            for (const InstanceSnap& snap : vecSnap) {  // 20261031 ZJH 找第一个写了它的个
                const auto it = snap.mapScalars.constFind(strField);  // 20261031 ZJH 这一个写的值
                if (it == snap.mapScalars.cend()) continue;           // 20261031 ZJH 没写：看下一个
                table.setScalar(strNode, strField, it.value());       // 20261031 ZJH 原样写回
                break;
            }
            continue;
        }
        const auto itDecl = mapDecl.constFind(strField);  // 20261031 ZJH 查字段声明
        if (itDecl == mapDecl.cend()) {   // 没声明：不知道结构，按载荷只留一个
            lstPayload << strField;       // 20261031 ZJH 归入载荷
            continue;
        }
        if (!itDecl->bMultiRow) {   // 声明单值的标量 → 长度 N 的逐个列表
            QVariantList lst;       // 20261031 ZJH 逐个列表
            for (const InstanceSnap& snap : vecSnap) {  // 20261031 ZJH 逐个取第一个值
                const QVariantList v = snap.mapScalars.value(strField);  // 20261031 ZJH 这一个写的值
                lst << (v.isEmpty() ? placeholderOf(itDecl->nType) : v.first());  // 20261031 ZJH 没写的位置补占位
            }
            table.setScalar(strNode, strField, lst);                     // 20261031 ZJH 写回主表
            continue;
        }
        if (!itDecl->strAxis.isEmpty()) mapAxisFields[itDecl->strAxis] << strField;   // 有轴列表：按轴一起接
        else lstPayload << strField;                                                   // 无轴载荷
    }
    // 20260928 ZJH 有轴列表：同一个里同轴的先补齐到等长（⑤a R1 不变式：同轴等长或为空），再首尾相接；段长写 seg_<轴>
    for (auto itAxis = mapAxisFields.cbegin(); itAxis != mapAxisFields.cend(); ++itAxis) {
        const QStringList& lstAxis = itAxis.value();  // 20261031 ZJH 这条轴上的全部列表字段
        QHash<QString, QVariantList> mapOut;   // 字段 → 接好的列表
        QVariantList lstSeg;                   // 各个的段长
        for (const InstanceSnap& snap : vecSnap) {    // 20261031 ZJH 逐个拼接
            qsizetype nLen = 0;   // 这一个在该轴上的长度 = 该轴各列表里最长的
            for (const QString& strField : lstAxis) nLen = std::max(nLen, snap.mapScalars.value(strField).size());  // 20261031 ZJH 求这一个在该轴上的最大长度
            for (const QString& strField : lstAxis) {  // 20261031 ZJH 逐字段接上并补齐
                const QVariantList v = snap.mapScalars.value(strField);  // 20261031 ZJH 这一个写的列表
                QVariantList& out = mapOut[strField];                    // 20261031 ZJH 接到合并结果上
                out += v;  // 20261031 ZJH 先接原值
                for (qsizetype j = v.size(); j < nLen; ++j) out << placeholderOf(mapDecl.value(strField).nElemType);   // 补齐
            }
            lstSeg << static_cast<int>(nLen);  // 20261031 ZJH 记下这一个的段长
        }
        for (const QString& strField : lstAxis) table.setScalar(strNode, strField, mapOut.value(strField));  // 20261031 ZJH 写回每个轴上字段
        // 20261031 ZJH 写回各个的段长，读者据此切回每一个的那一段
        table.setScalar(strNode, QLatin1String(abi::kFieldSegPrefix) + itAxis.key(), lstSeg);
    }
    // 20260928 ZJH 无轴载荷：不拼（剖面接起来没有意义），只留一个——第一个不合格且有载荷的个（看它为什么不合格），否则第一个有载荷的
    if (!lstPayload.isEmpty()) {
        // 20261031 ZJH 判断这一个有没有任何载荷字段
        const auto hasPayload = [&lstPayload](const InstanceSnap& snap) {
            // 20261031 ZJH 任一载荷字段在这一个里写过就算有
            return std::any_of(lstPayload.cbegin(), lstPayload.cend(), [&snap](const QString& f) { return snap.mapScalars.contains(f); });
        };
        int nPick = -1;  // 20261031 ZJH 要留的那一个（下标）
        for (int i = 0; i < nN && nPick < 0; ++i) {  // 20261031 ZJH 先找第一个不合格且有载荷的
            if (vecBad[i] && hasPayload(vecSnap[i])) nPick = i;  // 20261031 ZJH 找到就记下
        }
        for (int i = 0; i < nN && nPick < 0; ++i) {              // 20261031 ZJH 没找到不合格且有载荷的：退而找第一个有载荷的
            if (hasPayload(vecSnap[i])) nPick = i;               // 20261031 ZJH 找到就记下
        }
        if (nPick >= 0) {  // 20261031 ZJH 找到了可留的
            for (const QString& strField : lstPayload) {         // 20261031 ZJH 逐个载荷字段
                const auto it = vecSnap[nPick].mapScalars.constFind(strField);          // 20261031 ZJH 这一个写的值
                // 20261031 ZJH 写了才写回主表
                if (it != vecSnap[nPick].mapScalars.cend()) table.setScalar(strNode, strField, it.value());
            }
            table.setScalar(strNode, QLatin1String(abi::kFieldPayloadInst), {nPick});   // 留的是第几个（0 起）
        }
    }
}

}   // namespace quartz::vision
