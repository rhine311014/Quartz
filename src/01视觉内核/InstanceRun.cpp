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
    switch (nType) {
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Long:
    case QMetaType::ULong:
        return true;   // 数值
    default:
        return false;  // 非数值
    }
}

// 20260928 ZJH 一个位置没有值时写什么
QVariant placeholderOf(int nType) {
    return isNumericType(nType) ? QVariant(std::numeric_limits<double>::quiet_NaN()) : QVariant();
}

// 20260928 ZJH 状态的全序（数大 = 更差，R7）；跳过不参与比较（全部跳过另行处理）
int severityOf(abi::ToolStatus s) {
    switch (s) {
    case abi::ToolStatus::Aborted:     return 7;
    case abi::ToolStatus::Failed:      return 6;
    case abi::ToolStatus::ConfigError: return 5;
    case abi::ToolStatus::BadInput:    return 4;
    case abi::ToolStatus::NotFound:    return 3;
    case abi::ToolStatus::Timeout:     return 2;
    case abi::ToolStatus::Ok:          return 1;
    case abi::ToolStatus::Skipped:     return 0;
    }
    return 0;   // 不会到这里（枚举已穷举）；MSVC 要求有返回
}

// 20260928 ZJH 状态的中文短词（算子没写原因时拿它顶上，免得原因串只剩一个「#2」）
QString statusWord(abi::ToolStatus s) {
    switch (s) {
    case abi::ToolStatus::Failed:      return QCoreApplication::translate("InstanceRun", "失败");
    case abi::ToolStatus::ConfigError: return QCoreApplication::translate("InstanceRun", "配置错");
    case abi::ToolStatus::BadInput:    return QCoreApplication::translate("InstanceRun", "输入错");
    case abi::ToolStatus::NotFound:    return QCoreApplication::translate("InstanceRun", "没找到");
    case abi::ToolStatus::Timeout:     return QCoreApplication::translate("InstanceRun", "超时");
    case abi::ToolStatus::Aborted:     return QCoreApplication::translate("InstanceRun", "停止");
    case abi::ToolStatus::Ok:
    case abi::ToolStatus::Skipped:     break;
    }
    return QString();
}

// 20260928 ZJH 一个的原因（给人看）：超时一律写中文（引擎截止分支从 P8 起也写中文；这里不看原文，统一成一句）；
// 算子没写原因的用状态词顶上
QString reasonOf(abi::ToolStatus status, const QString& strErr) {
    if (status == abi::ToolStatus::Timeout) return QCoreApplication::translate("InstanceRun", "超时（工位截止时间已过）");
    if (strErr.isEmpty()) return QCoreApplication::translate("InstanceRun", "没跑成（%1）").arg(statusWord(status));
    return strErr;
}

// 20260928 ZJH 出错 = 既不是 Ok 也不是跳过
bool isErrorStatus(abi::ToolStatus s) { return s != abi::ToolStatus::Ok && s != abi::ToolStatus::Skipped; }

// 20260928 ZJH 写回时保持单值的保留字段（显示包、引擎、判定、{result} 都直接取 first()）；ok 另有口径，不在此列
bool isSingleReserved(const QString& strField) {
    return strField == QLatin1String(abi::kFieldSkipped) || strField == QLatin1String(abi::kFieldBranch) || strField == QLatin1String("sourceText");
}

// 20260928 ZJH ⑤b P3a：一组叠加图形的外框左上角（x = 列最小、y = 行最小）。折线 / 矩形看顶点、圆看外切正方形、文字看锚点；一个点都没有返回假
bool overlayTopLeft(const QVariantList& lstOverlay, QPointF* pPt) {
    bool bAny = false;   // 有没有点
    double dMinX = 0.0, dMinY = 0.0;
    const auto take = [&bAny, &dMinX, &dMinY](double dX, double dY) {
        if (std::isnan(dX) || std::isnan(dY)) return;   // 坏点不算
        if (!bAny) { dMinX = dX; dMinY = dY; bAny = true; return; }
        dMinX = std::min(dMinX, dX);
        dMinY = std::min(dMinY, dY);
    };
    for (const abi::OverlayItem& ov : abi::overlaysFromList(lstOverlay)) {
        if (ov.kind == abi::OverlayKind::Circle) {
            take(ov.dCol - ov.dRadius, ov.dRow - ov.dRadius);   // 圆：外切正方形的左上
            continue;
        }
        for (const QPointF& pt : ov.pts) take(pt.x(), pt.y());   // 折线 / 矩形 / 文字锚点
    }
    if (bAny && pPt) *pPt = QPointF(dMinX, dMinY);
    return bAny;
}

// 20260928 ZJH ⑤b P3a：第 i 个的件位置可用（在表里、行列都不是 NaN）
bool anchorOf(const QVector<QPointF>& vecAnchor, int i, QPointF* pPt) {
    if (i < 0 || i >= vecAnchor.size()) return false;
    const QPointF& pt = vecAnchor.at(i);
    if (std::isnan(pt.x()) || std::isnan(pt.y())) return false;
    if (pPt) *pPt = pt;
    return true;
}

}   // namespace

int instanceCountOf(const abi::ResultTable& table, const QString& strSource) {
    const QString strKey = abi::ResultTable::keyOf(strSource, QStringLiteral("rows"));
    if (!table.hasScalar(strKey)) return -1;   // 源没跑出结果（上一轮没跑、或跑之前就失败了）
    return static_cast<int>(table.scalar(strKey).size());   // 找到的个数
}

bool cavityModeOf(const abi::ResultTable& table, const QString& strSource, QVector<bool>* pFilled) {
    const QVariantList lst = table.scalar(abi::ResultTable::keyOf(strSource, QLatin1String(abi::kFieldCavityFilled)));
    if (lst.isEmpty()) return false;   // 没有这个键（变长模式）/ 空表：不是穴位模式
    if (pFilled) {
        pFilled->clear();
        for (const QVariant& v : lst) *pFilled << v.toBool();   // 无效值（占位）toBool 为假：算空
    }
    return true;
}

bool writeInstanceView(abi::ResultTable& ti, const abi::ResultTable& t0, const QString& strSource, const QString& strType, int i,
                       HalconCpp::HHomMat2D* pHom) {
    // 20260928 ZJH 标量 ← 逐个列表的第 i 个。坐标系不走标量（另按 bases 写 frameMat）
    for (const auto& pr : instanceViewFields(strType)) {
        if (pr.first == QLatin1String(abi::kFieldBase)) continue;   // base ← bases 在下面单独处理
        const QVariantList lst = t0.scalar(abi::ResultTable::keyOf(strSource, pr.second));
        // 列表不够长（老数据没有这条列表）写空：读者看到「缺」，不拿第 1 个冒充第 i 个（⑤a 那种静默错）
        ti.setScalar(strSource, pr.first, i < lst.size() ? QVariantList{lst.at(i)} : QVariantList());
    }
    // 20260928 ZJH 形变的 hom 只有第 1 个的 9 个数：区内没有读它的算子，写空免得被当成这一个的
    if (t0.hasScalar(abi::ResultTable::keyOf(strSource, QStringLiteral("hom")))) ti.setScalar(strSource, QStringLiteral("hom"), {});
    // 20260928 ZJH 位姿：bases[i] 是六元组（BaseTransform.h 的 homToTuple）；缺或含 NaN = 这一个的位姿算不出来
    const QVariantList bases = t0.scalar(abi::ResultTable::keyOf(strSource, QStringLiteral("bases")));
    if (i >= bases.size()) return false;   // bases 比 rows 短（不该发生）：当位姿无效
    const QVariantList tuple = bases.at(i).toList();
    if (tuple.size() != 6) return false;   // 不是六元组
    for (const QVariant& v : tuple) {
        if (std::isnan(v.toDouble())) return false;   // 坏位姿占位（nanHomTuple）
    }
    const HalconCpp::HHomMat2D hom = abi::homFromTuple(tuple);
    ti.setFrameMat(strSource, QLatin1String(abi::kFieldBase), hom);   // 区内按表读 <源>.base 的也拿到这一个的
    if (pHom) *pHom = hom;
    return true;   // 位姿有效
}

NodeReport mergeInstanceReports(const QString& strNode, const QVector<NodeReport>& vecPer, bool bCavity) {
    NodeReport out;
    out.strName = strNode;
    if (vecPer.isEmpty()) return out;   // 一个都没跑（调用方不该这样调）：给一条空的 Ok
    for (const NodeReport& nr : vecPer) out.nUs += nr.nUs;   // 耗时求和：画布卡片「6 个 · 72.0 ms」按总耗时
    // 20260928 ZJH 全部是跳过（停用 / 不适用 / 沿用上次对每一个都一样）：记跳过，保留原因与原文（与个无关，不加序号）
    const bool bAllSkipped = std::all_of(vecPer.cbegin(), vecPer.cend(), [](const NodeReport& nr) { return nr.status == abi::ToolStatus::Skipped; });
    if (bAllSkipped) {
        out.status = abi::ToolStatus::Skipped;
        out.skipReason = vecPer.first().skipReason;
        out.strErr = vecPer.first().strErr;
        return out;
    }
    // 20260928 ZJH 状态取最差（跳过不参与）
    int nWorst = 0;
    for (const NodeReport& nr : vecPer) {
        if (nr.status == abi::ToolStatus::Skipped) continue;
        if (severityOf(nr.status) > nWorst) {
            nWorst = severityOf(nr.status);
            out.status = nr.status;
        }
    }
    QVector<int> vecErr;   // 出错的个（下标）
    for (int i = 0; i < vecPer.size(); ++i) {
        if (isErrorStatus(vecPer[i].status)) vecErr << i;
    }
    if (vecErr.isEmpty()) {
        // 20260928 ZJH 全部跑成（可能带提示）：每一个的提示都一样 → 原样；否则第一个非空的加序号
        // 20260928 ZJH ⑤b P4：跳过的个（只跑第 k 个时其余个）的原因不是提示，不参与——原先合并出「#1 本轮只跑第 3 个」挂在节点上
        int nFirst = -1;
        bool bSame = true;
        const QString* pRef = nullptr;   // 第一个跑了的个的提示：「都一样」拿它比
        for (int i = 0; i < vecPer.size(); ++i) {
            if (vecPer[i].status == abi::ToolStatus::Skipped) continue;
            if (!pRef) pRef = &vecPer[i].strErr;
            if (nFirst < 0 && !vecPer[i].strErr.isEmpty()) nFirst = i;
            if (vecPer[i].strErr != *pRef) bSame = false;
        }
        if (nFirst < 0) return out;   // 都没提示
        out.strErr = bSame ? vecPer[nFirst].strErr : abi::instanceTagText(nFirst, bCavity) + QLatin1Char(' ') + vecPer[nFirst].strErr;   // 20260928 ZJH ⑤b P5a：写法统一
        return out;
    }
    const int nFirst = vecErr.first();
    const QString strReason = reasonOf(vecPer[nFirst].status, vecPer[nFirst].strErr);
    // 20260928 ZJH 与个无关：每一个都出了同一种错、原因一样（汇合读不适用的配置错这类）→ 不加序号
    bool bSame = vecErr.size() == vecPer.size();
    for (int i : vecErr) {
        if (vecPer[i].status != vecPer[nFirst].status || reasonOf(vecPer[i].status, vecPer[i].strErr) != strReason) bSame = false;
    }
    if (bSame) {
        out.strErr = strReason;
        return out;
    }
    out.strErr = abi::instanceTagText(nFirst, bCavity) + QLatin1Char(' ') + strReason;   // 第一个出错的（1 起，与界面、导出同一记法；穴位模式「k 号穴」）
    if (vecErr.size() > 1) out.strErr += QCoreApplication::translate("InstanceRun", "；另有 %1 个出错").arg(vecErr.size() - 1);
    return out;
}

void writeBackInstances(abi::ResultTable& table, const QString& strNode, const QVector<abi::FieldDesc>& vecDecl,
                        const QVector<InstanceSnap>& vecSnap, const QVector<QPointF>& vecAnchor, bool bCavity) {
    const int nN = static_cast<int>(vecSnap.size());   // 个数
    if (nN == 0) return;
    QHash<QString, abi::FieldDesc> mapDecl;   // 字段名 → 声明
    for (const abi::FieldDesc& fd : vecDecl) mapDecl.insert(fd.strName, fd);
    const QString strOk = QLatin1String(abi::kFieldOk);
    const QString strItems = QLatin1String(abi::kFieldItems);
    const QString strOverlay = QLatin1String(abi::kFieldOverlay);

    // ---- 20260928 ZJH ① ok / oks（Ruling ⑤b-h：ok 保持单值——显示包、④ 的 anyNgSoFar、判定、{result} 都只取 first()）----
    bool bAnyWroteOk = false;        // 有哪一个写了 ok
    bool bAllOkOrSkipped = true;     // 每一个都是 Ok 或跳过
    QVector<bool> vecOkI(nN, false); // 逐个的结论：状态 Ok 且写了 ok 且为真（缺了算假）
    for (int i = 0; i < nN; ++i) {
        const QVariantList lstOk = vecSnap[i].mapScalars.value(strOk);
        if (!lstOk.isEmpty()) bAnyWroteOk = true;
        if (isErrorStatus(vecSnap[i].status)) bAllOkOrSkipped = false;
        vecOkI[i] = vecSnap[i].status == abi::ToolStatus::Ok && !lstOk.isEmpty() && lstOk.first().toBool();
    }
    const bool bWriteOk = bAnyWroteOk || !bAllOkOrSkipped;   // 都没写且都正常（停用、只出图的节点）：同今天，不写
    if (bWriteOk) {
        bool bAll = true;
        QVariantList lstOks;
        for (int i = 0; i < nN; ++i) {
            // 20260928 ZJH ⑤b P4（Ruling ⑤b-ae）：跳过的个（只跑第 k 个时其余个）这一轮没有结论——不进与，oks 该位写无效占位（简报算第一个不合格时跳过它）。
            // 全部跳过走不到这里：没人写 ok、也没人出错，bWriteOk 为假
            if (vecSnap[i].status == abi::ToolStatus::Skipped) {
                lstOks << QVariant();
                continue;
            }
            bAll = bAll && vecOkI[i];
            lstOks << vecOkI[i];
        }
        table.setScalar(strNode, strOk, {bAll});
        table.setScalar(strNode, QLatin1String(abi::kFieldOks), lstOks);
    }
    // 20260928 ZJH 不合格的个（挑无轴载荷用）：写了 ok 的与 oks 同口径；都没写 ok 时按状态
    QVector<bool> vecBad(nN, false);
    for (int i = 0; i < nN; ++i) vecBad[i] = bWriteOk ? !vecOkI[i] : isErrorStatus(vecSnap[i].status);

    // ---- 20260928 ZJH ② items：首尾相接、逐条盖 inst；没跑成且一项都没出的个补 NaN 项（Ruling ⑤b-w）----
    QVector<QPair<QString, QString>> vecItemKeys;              // 出现过的（名, 来源），按首次出现的顺序
    QHash<QPair<QString, QString>, QVariantMap> mapItemTpl;    // （名, 来源）→ 第一次出现的那一项（补项照它的限值与单位）
    bool bAnyItems = false;                                    // 有哪一个写了 items 键（写了空表也算）
    for (const InstanceSnap& snap : vecSnap) {
        const auto itItems = snap.mapScalars.constFind(strItems);
        if (itItems == snap.mapScalars.cend()) continue;
        bAnyItems = true;
        for (const QVariant& v : itItems.value()) {
            const QVariantMap m = v.toMap();
            const QPair<QString, QString> key(m.value(QStringLiteral("name")).toString(), m.value(QStringLiteral("source")).toString());
            if (mapItemTpl.contains(key)) continue;
            vecItemKeys << key;
            mapItemTpl.insert(key, m);
        }
    }
    QVariantList lstItems;
    for (int i = 0; i < nN; ++i) {
        QPointF ptAnchor;                                         // 这一个的件位置
        const bool bAnchor = anchorOf(vecAnchor, i, &ptAnchor);   // 20260928 ZJH ⑤b P3a：知道位置才盖 r / c
        const auto stampPos = [bAnchor, &ptAnchor](QVariantMap& m) {
            if (!bAnchor) return;
            m.insert(QLatin1String(abi::kItemRow), ptAnchor.y());   // 行
            m.insert(QLatin1String(abi::kItemCol), ptAnchor.x());   // 列
        };
        const QVariantList lstMine = vecSnap[i].mapScalars.value(strItems);
        for (const QVariant& v : lstMine) {
            QVariantMap m = v.toMap();
            m.insert(QLatin1String(abi::kItemInst), i);   // 盖序号（0 起）：直接改 QVariantMap，经 CheckItem 往返会吞未知键
            if (bCavity) m.insert(QLatin1String(abi::kItemCavity), true);   // 20260928 ZJH ⑤b P5a：序号是穴位号（界面、导出写「k 号穴」）
            stampPos(m);
            lstItems << m;
        }
        if (!lstMine.isEmpty() || !isErrorStatus(vecSnap[i].status)) continue;   // 出了项、或跑成了只是没出项：不替它补
        for (const auto& key : vecItemKeys) {   // 没跑成、一项都没出：按同节点别的个出过的补一条 NaN 项，表与 SPC 不静默缺行
            QVariantMap m = mapItemTpl.value(key);
            m.insert(QStringLiteral("value"), std::numeric_limits<double>::quiet_NaN());
            m.insert(QStringLiteral("ok"), false);
            m.insert(QLatin1String(abi::kItemNote), reasonOf(vecSnap[i].status, vecSnap[i].strErr));
            m.insert(QLatin1String(abi::kItemInst), i);
            if (bCavity) m.insert(QLatin1String(abi::kItemCavity), true);   // 20260928 ZJH ⑤b P5a
            stampPos(m);   // 模板取自算子的输出（算子不写位置），盖这一个的
            lstItems << m;
        }
    }
    if (bAnyItems || !lstItems.isEmpty()) table.setScalar(strNode, strItems, lstItems);

    // ---- 20260928 ZJH ③ overlay：首尾相接 ----
    bool bAnyOverlay = false;
    QVariantList lstOverlay;
    for (const InstanceSnap& snap : vecSnap) {
        const auto itOv = snap.mapScalars.constFind(strOverlay);
        if (itOv == snap.mapScalars.cend()) continue;
        bAnyOverlay = true;
        lstOverlay += itOv.value();
    }
    // 20260928 ZJH ⑤b P3a：再给每一个补一个序号标签「#k」（R7 / R12：选中区内节点时看得到每个框是第几个）。放在这一个图形外框的左上角，
    // 这一个没画东西（没跑成）就放在件位置；颜色按这一个在本节点的结论。只给画东西的节点补——只出图的节点不补，免得件位置上叠一堆「#k」
    if (bAnyOverlay) {
        for (int i = 0; i < nN; ++i) {
            if (vecSnap[i].status == abi::ToolStatus::Skipped) continue;   // 20260928 ZJH ⑤b P4：这一轮没跑的个不标（只跑第 k 个时其余个）
            QPointF ptTag;
            if (!overlayTopLeft(vecSnap[i].mapScalars.value(strOverlay), &ptTag) && !anchorOf(vecAnchor, i, &ptTag)) continue;   // 放哪都不知道：不标
            abi::OverlayItem tag;
            tag.kind = abi::OverlayKind::Text;
            // 按这一个的结论；不出结论的节点（没写 ok 且每一个都跑成 / 跳过——有一个没跑成就会写 ok）中性色
            tag.color = bWriteOk ? (vecOkI[i] ? abi::OverlayColor::Ok : abi::OverlayColor::Ng) : abi::OverlayColor::Info;
            tag.pts = {ptTag};
            tag.strText = abi::instanceTagText(i, bCavity);   // 1 起，与原因、判定、导出同一记法（R1；穴位模式「k 号穴」）
            lstOverlay << tag.toVariant();
        }
        table.setScalar(strNode, strOverlay, lstOverlay);
    }

    // ---- 20260928 ZJH ④ 其余字段按声明分三类：标量 / 有轴列表 / 无轴载荷（没声明的也算载荷）----
    QSet<QString> setFields;   // 各个写过的字段的并集
    for (const InstanceSnap& snap : vecSnap) {
        for (auto it = snap.mapScalars.cbegin(); it != snap.mapScalars.cend(); ++it) setFields.insert(it.key());
    }
    QStringList lstFields(setFields.cbegin(), setFields.cend());
    std::sort(lstFields.begin(), lstFields.end());   // 定序：写回与用例都稳定
    QHash<QString, QStringList> mapAxisFields;   // 轴名 → 该轴上的列表字段
    QStringList lstPayload;                      // 无轴载荷 + 没声明的键
    for (const QString& strField : lstFields) {
        if (strField == strOk || strField == strItems || strField == strOverlay) continue;   // 上面已处理
        if (isSingleReserved(strField)) {   // 单值保留字段：取第一个写了的
            for (const InstanceSnap& snap : vecSnap) {
                const auto it = snap.mapScalars.constFind(strField);
                if (it == snap.mapScalars.cend()) continue;
                table.setScalar(strNode, strField, it.value());
                break;
            }
            continue;
        }
        const auto itDecl = mapDecl.constFind(strField);
        if (itDecl == mapDecl.cend()) {   // 没声明：不知道结构，按载荷只留一个
            lstPayload << strField;
            continue;
        }
        if (!itDecl->bMultiRow) {   // 声明单值的标量 → 长度 N 的逐个列表
            QVariantList lst;
            for (const InstanceSnap& snap : vecSnap) {
                const QVariantList v = snap.mapScalars.value(strField);
                lst << (v.isEmpty() ? placeholderOf(itDecl->nType) : v.first());
            }
            table.setScalar(strNode, strField, lst);
            continue;
        }
        if (!itDecl->strAxis.isEmpty()) mapAxisFields[itDecl->strAxis] << strField;   // 有轴列表：按轴一起接
        else lstPayload << strField;                                                   // 无轴载荷
    }
    // 20260928 ZJH 有轴列表：同一个里同轴的先补齐到等长（⑤a R1 不变式：同轴等长或为空），再首尾相接；段长写 seg_<轴>
    for (auto itAxis = mapAxisFields.cbegin(); itAxis != mapAxisFields.cend(); ++itAxis) {
        const QStringList& lstAxis = itAxis.value();
        QHash<QString, QVariantList> mapOut;   // 字段 → 接好的列表
        QVariantList lstSeg;                   // 各个的段长
        for (const InstanceSnap& snap : vecSnap) {
            qsizetype nLen = 0;   // 这一个在该轴上的长度 = 该轴各列表里最长的
            for (const QString& strField : lstAxis) nLen = std::max(nLen, snap.mapScalars.value(strField).size());
            for (const QString& strField : lstAxis) {
                const QVariantList v = snap.mapScalars.value(strField);
                QVariantList& out = mapOut[strField];
                out += v;
                for (qsizetype j = v.size(); j < nLen; ++j) out << placeholderOf(mapDecl.value(strField).nElemType);   // 补齐
            }
            lstSeg << static_cast<int>(nLen);
        }
        for (const QString& strField : lstAxis) table.setScalar(strNode, strField, mapOut.value(strField));
        table.setScalar(strNode, QLatin1String(abi::kFieldSegPrefix) + itAxis.key(), lstSeg);
    }
    // 20260928 ZJH 无轴载荷：不拼（剖面接起来没有意义），只留一个——第一个不合格且有载荷的个（看它为什么不合格），否则第一个有载荷的
    if (!lstPayload.isEmpty()) {
        const auto hasPayload = [&lstPayload](const InstanceSnap& snap) {
            return std::any_of(lstPayload.cbegin(), lstPayload.cend(), [&snap](const QString& f) { return snap.mapScalars.contains(f); });
        };
        int nPick = -1;
        for (int i = 0; i < nN && nPick < 0; ++i) {
            if (vecBad[i] && hasPayload(vecSnap[i])) nPick = i;
        }
        for (int i = 0; i < nN && nPick < 0; ++i) {
            if (hasPayload(vecSnap[i])) nPick = i;
        }
        if (nPick >= 0) {
            for (const QString& strField : lstPayload) {
                const auto it = vecSnap[nPick].mapScalars.constFind(strField);
                if (it != vecSnap[nPick].mapScalars.cend()) table.setScalar(strNode, strField, it.value());
            }
            table.setScalar(strNode, QLatin1String(abi::kFieldPayloadInst), {nPick});   // 留的是第几个（0 起）
        }
    }
}

}   // namespace quartz::vision
