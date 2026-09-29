// 20260928 ZJH ⑤b P6a：「穴位」页的纯逻辑（见 CavityTeach.h 头注）
#include "CavityTeach.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P6b：kFieldCavityFilled（核对读这一轮的 cavityFilled）

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>   // 20260928 ZJH ⑤b P6b：空穴号列表

#include <algorithm>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260928 ZJH 两位小数（穴位只为认件，不是测量值；JSON 短一些、人也看得懂）
double round2(double d) { return std::round(d * 100.0) / 100.0; }

// 20260928 ZJH 位姿六元组可用：恰好 6 个有限数
bool poseUsable(const QVariantList& lstPose) {
    if (lstPose.size() != 6) return false;
    return std::all_of(lstPose.cbegin(), lstPose.cend(), [](const QVariant& v) { return std::isfinite(v.toDouble()); });
}

double distanceOf(const CavityPt& a, const CavityPt& b) { return std::hypot(a.dRow - b.dRow, a.dCol - b.dCol); }
}   // namespace

QVector<CavityPt> numberCavities(const QVector<CavityPt>& vec, CavityOrder order, CavityCorner corner, double dBand) {
    const bool bRowMajor = order == CavityOrder::RowMajor;                                  // 先行后列：按行分带
    const bool bTop = corner == CavityCorner::TopLeft || corner == CavityCorner::TopRight;   // 行从上往下数
    const bool bLeft = corner == CavityCorner::TopLeft || corner == CavityCorner::BottomLeft;   // 列从左往右数
    const auto mainOf = [bRowMajor](const CavityPt& p) { return bRowMajor ? p.dRow : p.dCol; };    // 分带的坐标
    const auto crossOf = [bRowMajor](const CavityPt& p) { return bRowMajor ? p.dCol : p.dRow; };   // 带内排序的坐标
    const bool bMainAsc = bRowMajor ? bTop : bLeft;    // 带的先后：先行后列看上下、先列后行看左右
    const bool bCrossAsc = bRowMajor ? bLeft : bTop;   // 带内的先后
    // ① 按分带坐标升序，聚类：与本带第一个的差 < dBand 就归本带（件摆得不齐时同一行不出锯齿）
    QVector<CavityPt> vecSorted = vec;
    std::stable_sort(vecSorted.begin(), vecSorted.end(), [&mainOf](const CavityPt& a, const CavityPt& b) { return mainOf(a) < mainOf(b); });
    QVector<QVector<CavityPt>> vecBands;   // 一带一组
    for (const CavityPt& p : vecSorted) {
        if (vecBands.isEmpty() || !(mainOf(p) - mainOf(vecBands.last().first()) < dBand)) vecBands.push_back({p});   // 另起一带
        else vecBands.last().push_back(p);                                                                              // 归本带
    }
    // ② 带的先后按起点角；带内按起点角的另一个方向
    if (!bMainAsc) std::reverse(vecBands.begin(), vecBands.end());
    QVector<CavityPt> vecOut;
    for (QVector<CavityPt>& band : vecBands) {
        std::stable_sort(band.begin(), band.end(), [&crossOf, bCrossAsc](const CavityPt& a, const CavityPt& b) {
            return bCrossAsc ? crossOf(a) < crossOf(b) : crossOf(a) > crossOf(b);
        });
        vecOut += band;
    }
    return vecOut;   // 数组顺序即穴位号
}

bool sameCavities(const QVector<CavityPt>& a, const QVector<CavityPt>& b) {
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a[i].dRow != b[i].dRow || a[i].dCol != b[i].dCol) return false;   // 同一段 JSON 解析出来的逐位相等，不用容差比
    }
    return true;
}

QVector<CavityPt> parseCavityJson(const QString& strJson) {
    QVector<CavityPt> vec;
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();   // 坏 JSON 得空数组
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;   // 缺坐标：不认（与算子同口径）
        vec.push_back(CavityPt{o.value(QStringLiteral("r")).toDouble(), o.value(QStringLiteral("c")).toDouble()});
    }
    return vec;
}

QString cavityJson(const QVector<CavityPt>& vec) {
    QJsonArray arr;
    for (const CavityPt& p : vec) arr.append(QJsonObject{{QStringLiteral("r"), round2(p.dRow)}, {QStringLiteral("c"), round2(p.dCol)}});
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

CavityPt applyPose(const QVariantList& lstPose, const CavityPt& pt) {
    if (!poseUsable(lstPose)) return pt;   // 坏六元组：按单位阵
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();
    return CavityPt{a * pt.dRow + b * pt.dCol + c, d * pt.dRow + e * pt.dCol + f};   // HALCON 的 x 是行
}

bool invertPose(const QVariantList& lstPose, QVariantList* pInv) {
    if (!poseUsable(lstPose)) return false;
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();
    const double dDet = a * e - b * d;                 // 线性部分的行列式
    if (std::abs(dDet) < 1e-12) return false;          // 不可逆（退化成一条线 / 一个点）
    if (pInv) {
        // [[a b][d e]]⁻¹ = [[e −b][−d a]] / det；平移 = −A⁻¹·t
        *pInv = QVariantList{e / dDet, -b / dDet, (b * f - e * c) / dDet, -d / dDet, a / dDet, (d * c - a * f) / dDet};
    }
    return true;
}

QVector<CavityPt> toReference(const QVector<CavityPt>& vecImage, const QVariantList& lstInputBase) {
    QVariantList lstInv;   // inv(输入基准)
    if (!invertPose(lstInputBase, &lstInv)) return vecImage;   // 没有 / 坏 / 不可逆：按单位阵（第一级匹配没有上游基准就是这样）
    QVector<CavityPt> vecOut;
    vecOut.reserve(vecImage.size());
    for (const CavityPt& p : vecImage) vecOut.push_back(applyPose(lstInv, p));
    return vecOut;
}

bool addCavity(QVector<CavityPt>* pVec, const CavityPt& pt, double dMinGap) {
    if (!pVec || !std::isfinite(pt.dRow) || !std::isfinite(pt.dCol)) return false;   // NaN 位置不加
    for (const CavityPt& q : *pVec) {
        if (distanceOf(q, pt) < dMinGap) return false;   // 与已有的穴重合：拒
    }
    pVec->push_back(pt);
    return true;
}

int mergeNewCavities(QVector<CavityPt>* pVec, const QVector<CavityPt>& vecFound, double dMinGap) {
    int nAdded = 0;   // 补了几个
    for (const CavityPt& p : vecFound) {
        if (addCavity(pVec, p, dMinGap)) ++nAdded;   // 接在末尾：已有编号不动
    }
    return nAdded;
}

QVector<CavityPt> foundPositions(const QVariantList& lstRows, const QVariantList& lstCols) {
    QVector<CavityPt> vec;
    const int n = static_cast<int>(std::min(lstRows.size(), lstCols.size()));   // 两列不等长：按短的配对
    for (int i = 0; i < n; ++i) {
        bool bRowOk = false, bColOk = false;
        const double dRow = lstRows.at(i).toDouble(&bRowOk);
        const double dCol = lstCols.at(i).toDouble(&bColOk);
        if (!bRowOk || !bColOk || !std::isfinite(dRow) || !std::isfinite(dCol)) continue;   // 无效占位（空穴）/ NaN：跳过
        vec.push_back(CavityPt{dRow, dCol});
    }
    return vec;
}

double cavityGap(const QVector<CavityPt>& vecCavities, const QVector<CavityPt>& vecFound, double dTol) {
    // 间距：已有穴的优先（算子归位按它钳）；只有一个穴时取这次找到的件的
    double dHalf = halfMinSpacing(vecCavities);
    if (dHalf <= 0.0) dHalf = halfMinSpacing(vecFound);
    if (dTol > 0.0) return dHalf > 0.0 ? std::min(dTol, dHalf) : dTol;   // 用户给了：钳到半间距（定不出间距就照用户的）
    return dHalf;                                                         // 自动：半间距；两边都定不出为 0
}

QVector<CavityPt> removeCavities(const QVector<CavityPt>& vec, QVector<int> vecRows, QStringList* pNos) {
    std::sort(vecRows.begin(), vecRows.end());
    vecRows.erase(std::unique(vecRows.begin(), vecRows.end()), vecRows.end());   // 去重
    QVector<CavityPt> vecOut = vec;
    QStringList lstNos;
    for (int i = static_cast<int>(vecRows.size()) - 1; i >= 0; --i) {   // 从大到小删：前面的下标不受影响
        const int nRow = vecRows[i];
        if (nRow < 0 || nRow >= vecOut.size()) continue;
        vecOut.remove(nRow);
        lstNos.prepend(QString::number(nRow + 1));
    }
    if (pNos) *pNos = lstNos;
    return vecOut;
}

QVector<CavityPt> relocateCavities(const QVector<CavityPt>& vecOld, const QVector<CavityPt>& vecFound, double dTol, int* pnMoved) {
    QVector<CavityPt> vecOut = vecOld;                  // 找不到新位置的穴原样留着
    QVector<bool> vecTaken(vecFound.size(), false);     // 新位置被哪个穴占了
    int nMoved = 0;
    for (CavityPt& cav : vecOut) {
        int nBest = -1;                                 // 离这个穴最近、还空着的新位置
        double dBest = std::numeric_limits<double>::infinity();
        for (int i = 0; i < vecFound.size(); ++i) {
            if (vecTaken[i]) continue;
            const double d = distanceOf(cav, vecFound[i]);
            if (d < dBest) { dBest = d; nBest = i; }
        }
        if (nBest < 0 || !(dBest <= dTol)) continue;   // 容差内没有：留着
        vecTaken[nBest] = true;
        cav = vecFound[nBest];
        ++nMoved;
    }
    if (pnMoved) *pnMoved = nMoved;
    return vecOut;
}

int teachMatchCount(const QVector<abi::ParamSpec>& vecSpecs) {
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey != QLatin1String("numMatches")) continue;
        if (s.varMin.toDouble() <= 0.0) return 0;      // 允许 0 = 找全部（灰度 / 形变）
        return s.varMax.toInt();                        // 不允许 0（形状匹配 1..100）：给上限
    }
    return 0;
}

void prepareTeachParams(abi::ParamSet* pParams, const QVector<abi::ParamSpec>& vecSpecs) {
    if (!pParams) return;
    pParams->set(QStringLiteral("cavities"), QString());                        // 按变长找：每个件都报位置
    pParams->set(QStringLiteral("numMatches"), teachMatchCount(vecSpecs));      // 整盘都找出来
}

QVector<QPair<QString, QVariant>> cavityWritePlan(const QVector<CavityPt>& vec, const QString& strFp, const QVector<abi::ParamSpec>& vecSpecs) {
    QVector<QPair<QString, QVariant>> vecPlan;
    if (vec.isEmpty()) {
        vecPlan.push_back({QStringLiteral("cavities"), QString()});
        vecPlan.push_back({QStringLiteral("cavityFp"), QString()});
        return vecPlan;   // 回到变长模式：查找个数由人定，不动
    }
    vecPlan.push_back({QStringLiteral("cavities"), cavityJson(vec)});
    vecPlan.push_back({QStringLiteral("cavityFp"), strFp});
    int nMax = std::numeric_limits<int>::max();   // 规格上限（形状 / 形变 100、灰度 1000）
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey == QLatin1String("numMatches") && s.varMax.isValid()) nMax = s.varMax.toInt();
    }
    vecPlan.push_back({QStringLiteral("numMatches"), std::min(static_cast<int>(vec.size()) + 1, nMax)});   // 多放的件才查得出（R11）
    return vecPlan;
}

vision::Flow cavityTeachFlow(const vision::Flow& flow, const QString& strNode, const QVector<abi::ParamSpec>& vecSpecs) {
    vision::Flow out;
    const vision::FlowNode* pNode = flow.node(strNode);
    if (!pNode) return out;   // 节点不在：空流程（调用方报错）
    QString strSrc = QStringLiteral("示教参考图");   // 20260930 ZJH P6c：临时流程里的节点名（结果表键、imageFrom 的一半），不上屏、不随界面语言变（i18n: skip）
    if (strSrc == strNode) strSrc += QLatin1Char('_');   // 与节点撞名：结果表键会串
    vision::FlowNode src;
    src.strName = strSrc;
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 帧 = 参考图（调用方给）
    vision::FlowNode me = *pNode;
    me.bEnabled = true;                                                     // 停用的节点也要能示教（引擎跳过停用的）
    prepareTeachParams(&me.params, vecSpecs);
    me.params.set(QStringLiteral("imageFrom"), strSrc + QStringLiteral(".image"));   // 读参考图，不读原流程的上游
    out.nodes = {src, me};
    out.edges = {vision::FlowEdge{strSrc, strNode}};
    return out;
}

QString cavityVerifyText(int nCavities, const QVariantList& lstFilled, int nOutside) {
    QStringList lstEmpty;   // 空穴号（1 起）
    int nFilled = 0;        // 有料的穴数
    for (int k = 0; k < lstFilled.size(); ++k) {
        if (lstFilled.at(k).toBool()) ++nFilled;
        else lstEmpty << QString::number(k + 1);
    }
    QString strText = QCoreApplication::translate("quartz::ui::CavityTeach", "%1 个穴 %2 个有料，%3 个穴位外").arg(nCavities).arg(nFilled).arg(nOutside);
    if (!lstEmpty.isEmpty()) strText += QCoreApplication::translate("quartz::ui::CavityTeach", "（空：%1 号）").arg(lstEmpty.join(QCoreApplication::translate("quartz::ui::CavityTeach", "、")));
    return strText;
}

QString cavityVerifyOf(const QHash<QString, QVariantList>& mapScalars, const QString& strNode) {
    const QString strPrefix = strNode + QLatin1Char('.');
    const auto it = mapScalars.constFind(strPrefix + QLatin1String(abi::kFieldCavityFilled));
    // 这一轮不是穴位模式 / 本节点没跑到。20260928 ZJH ⑤b P8：变长模式算子也写 cavityFilled，只是空列表（⑤a 不变式）——空也不是穴位模式
    if (it == mapScalars.cend() || it->isEmpty()) return QString();
    const QVariantList lstOutside = mapScalars.value(strPrefix + QStringLiteral("outside"));
    return cavityVerifyText(static_cast<int>(it->size()), *it, lstOutside.isEmpty() ? 0 : lstOutside.first().toInt());
}

QString cavityToleranceText(double dTol, double dHalf, int nCavities) {
    const QString strHalf = QString::number(dHalf, 'f', 1);
    if (dTol <= 0.0) {
        if (dHalf > 0.0) return QCoreApplication::translate("quartz::ui::CavityTeach", "自动：相邻穴最小间距的一半 = %1 px").arg(strHalf);
        // 20260928 ZJH ⑤b P8：还没示教时别说「只有一个穴时」（验收截图里看到的）
        return nCavities <= 0 ? QCoreApplication::translate("quartz::ui::CavityTeach", "自动：示教后按相邻穴最小间距的一半算")
                              : QCoreApplication::translate("quartz::ui::CavityTeach", "自动：只有一个穴时按模型区短边的一半");
    }
    const QString strTol = QString::number(dTol, 'f', 1);
    if (dHalf > 0.0 && dTol > dHalf) {
        return QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px 大于相邻穴间距的一半（%2），会按 %2 算——再大邻穴的件就会被吸进来").arg(strTol, strHalf);
    }
    return dHalf > 0.0 ? QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px（自动会是 %2）").arg(strTol, strHalf) : QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px").arg(strTol);
}

QString cavityTeachText(int nFound, bool bOnReference) {
    if (nFound <= 0) {
        return bOnReference ? QCoreApplication::translate("quartz::ui::CavityTeach", "参考图上没找到件——参考图不是整盘的图：改用当前工作图示教")
                            : QCoreApplication::translate("quartz::ui::CavityTeach", "当前工作图上没找到件——先把整盘的图换进来（换图… / 抓当前帧）再示教");
    }
    if (bOnReference && nFound < 2) {
        return QCoreApplication::translate("quartz::ui::CavityTeach", "参考图上只找到 %1 个——参考图不是整盘的图（合成模型 / 装模板来的），示教不了穴位：改用当前工作图示教").arg(nFound);
    }
    return QCoreApplication::translate("quartz::ui::CavityTeach", "示教了 %1 个穴").arg(nFound);
}

bool cavityTeachUsable(int nFound, bool bOnReference) { return nFound >= (bOnReference ? 2 : 1); }

double halfMinSpacing(const QVector<CavityPt>& vec) {
    if (vec.size() < 2) return 0.0;
    double dMin = std::numeric_limits<double>::infinity();
    for (int i = 0; i < vec.size(); ++i) {
        for (int j = i + 1; j < vec.size(); ++j) dMin = std::min(dMin, distanceOf(vec[i], vec[j]));   // 两两比，穴位数几十个
    }
    return dMin / 2.0;
}

}   // namespace quartz::ui
