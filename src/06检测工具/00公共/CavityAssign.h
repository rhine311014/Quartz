#pragma once
// 20260928 ZJH ⑤b P5b 固定穴位（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R9）：
// 三个匹配（形状 / 灰度 / 形变）共用的穴位几何——解析示教的穴位、容差、归位、按穴对齐、两项检查、穴位叠加。
// header-only：各插件各编一份（与 ToolHelpers.h 同一做法），不新建库。纯几何、不碰 HALCON：穴位在当前图的位置由算子
// 用输入基准（ctx.hoBase）变换好再传进来——「有上游基准就跟」，没有上游基准时基准是单位阵、穴位就在示教的位置
#include "CheckItem.h"
#include <QCoreApplication>   // 20260930 ZJH P6h：说明与图上文字在产生处译
#include "Overlay.h"
#include "ResultTable.h"   // writeAligned：按穴对齐的列表一次写进表

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace quartz::tools::cavity {

// 20260928 ZJH 一个位置：x = 列、y = 行（与 OverlayItem 的点同口径）
using Pt = QPointF;

// 20260928 ZJH 解析 cavities 参数：JSON 数组 [{"r": 行, "c": 列}, …]，参考系坐标（示教时按 inv(输入基准) 反投影过）。
// 空串 / 解析不了 / 空数组 → 空（= 变长模式）；缺坐标的元素不认
inline QVector<Pt> parseCavities(const QString& strJson) {
    QVector<Pt> vec;   // 解析出的穴位
    if (strJson.trimmed().isEmpty()) return vec;   // 没示教：变长模式
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();   // 解析不了得到空数组
    // 20261031 ZJH 逐个元素取行、列坐标
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();        // 20261031 ZJH 不是对象的元素得到空对象，下一行按缺坐标跳过
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;   // 缺坐标：不认
        // 20261031 ZJH 按 x = 列、y = 行收下这个穴位
        vec << Pt(o.value(QStringLiteral("c")).toDouble(), o.value(QStringLiteral("r")).toDouble());
    }
    return vec;   // 示教的穴位（顺序即穴位号：第 k 个 = k+1 号穴）
}

// 20260928 ZJH 相邻穴的最小间距（像素）；少于 2 个穴返回 +∞
inline double minSpacing(const QVector<Pt>& vec) {
    double dMin = std::numeric_limits<double>::infinity();   // 目前见到的最小间距
    // 20261031 ZJH 外层逐个穴位，内层只看排在它后面的穴
    for (int i = 0; i < vec.size(); ++i) {
        for (int j = i + 1; j < vec.size(); ++j) {   // 两两比，穴位数几十个，O(n²) 足够
            // 20261031 ZJH 两穴之间的欧氏距离，与目前的最小值取小
            dMin = std::min(dMin, std::hypot(vec[i].x() - vec[j].x(), vec[i].y() - vec[j].y()));
        }
    }
    return dMin;  // 20261031 ZJH 最小间距，少于 2 个穴时仍是 +∞
}

// 20260928 ZJH 容差（R9）：用户值 > 0 用用户值，但大于相邻穴半间距时钳到半间距（*pbClamped 回写真，算子据此留一句提示）；
// ≤ 0 = 自动 = 半间距；只有一个穴时 = 模型区短边的一半（dModelShortSide，算子给）
inline double toleranceOf(const QVector<Pt>& vecRef, double dUser, double dModelShortSide, bool* pbClamped) {
    const double dHalf = minSpacing(vecRef) / 2.0;                                      // 单穴时为 +∞
    const double dAuto = std::isfinite(dHalf) ? dHalf : std::max(1.0, dModelShortSide / 2.0);   // 自动容差（至少 1 像素）
    if (pbClamped) *pbClamped = false;  // 20261031 ZJH 缺省：没钳
    if (dUser <= 0.0) return dAuto;                              // 0 = 自动
    if (std::isfinite(dHalf) && dUser > dHalf) {                 // 大于半间距：邻穴的件会被吸进来，钳住
        if (pbClamped) *pbClamped = true;                        // 20261031 ZJH 告诉算子容差被钳了
        return dHalf;  // 20261031 ZJH 钳到半间距
    }
    return dUser;                                                // 用户值
}

// 20260928 ZJH 找到的一个（当前图坐标）
struct Hit {
    double dRow = 0.0;     // 行
    double dCol = 0.0;     // 列
    double dScore = 0.0;   // 分数（归位按分数从高到低）
};

// 20260928 ZJH 归位结果
struct Assign {
    QVector<int> vecHitOfCavity;   // 每一穴归上的是第几个找到的（下标进 vecHits）；-1 = 空穴
    QVector<int> vecOutside;       // 穴位外的个（超出容差 / 想归的穴已被占），按分数从高到低
    QVector<int> vecDup;           // 每一穴另有几个也想归它（重复，已算进穴位外）
    int          nFilled = 0;      // 有料的穴数
};

// 20260928 ZJH 归位（R9）：找到的个按分数从高到低，各自只认**最近的穴**——在容差内且空 → 归位；已被占 → 记重复、算穴位外；
// 超出容差 → 穴位外。不会把错位件推进邻穴造成假满。vecCav = 穴位在当前图的位置
inline Assign assign(const QVector<Pt>& vecCav, const QVector<Hit>& vecHits, double dTol) {
    Assign a;  // 20261031 ZJH 归位结果
    a.vecHitOfCavity = QVector<int>(vecCav.size(), -1);   // 先全当空穴
    a.vecDup = QVector<int>(vecCav.size(), 0);             // 20261031 ZJH 各穴的重复数先全为 0
    QVector<int> vecOrder(vecHits.size());                 // 处理顺序：分数从高到低（同分按找到的顺序）
    std::iota(vecOrder.begin(), vecOrder.end(), 0);        // 20261031 ZJH 先按找到的顺序编号 0..n−1
    // 20261031 ZJH 按分数从高到低稳定排序，同分保持找到的顺序
    std::stable_sort(vecOrder.begin(), vecOrder.end(), [&vecHits](int x, int y) { return vecHits[x].dScore > vecHits[y].dScore; });
    // 20261031 ZJH 按分数从高到低逐个归位
    for (int h : vecOrder) {
        int nBest = -1;                                        // 最近的穴
        double dBest = std::numeric_limits<double>::infinity();  // 20261031 ZJH 到最近穴位的距离
        for (int c = 0; c < vecCav.size(); ++c) {                // 20261031 ZJH 逐个穴位比距离
            // 20261031 ZJH 这个件到第 c 个穴位的距离（像素）
            const double d = std::hypot(vecHits[h].dCol - vecCav[c].x(), vecHits[h].dRow - vecCav[c].y());
            if (d < dBest) { dBest = d; nBest = c; }             // 20261031 ZJH 更近就记下（等距时取先出现的穴）
        }
        if (nBest < 0 || !(dBest <= dTol)) { a.vecOutside << h; continue; }   // 没有穴 / 超出容差（NaN 位置也在这里）：穴位外
        if (a.vecHitOfCavity[nBest] >= 0) {                                  // 最近的穴已被分数更高的占了：重复
            ++a.vecDup[nBest];  // 20261031 ZJH 这一穴多一个重复
            a.vecOutside << h;  // 20261031 ZJH 重复的件也算穴位外
            continue;
        }
        a.vecHitOfCavity[nBest] = h;   // 归位
        ++a.nFilled;                   // 20261031 ZJH 有料穴数加一
    }
    return a;  // 20261031 ZJH 交回归位结果
}

// 20260928 ZJH 按穴对齐：lstPerHit 是按找到的顺序排的逐个值，返回长度 = 穴位数的列表，空穴写无效 QVariant（R9；⑤a 的占位约定）
inline QVariantList aligned(const Assign& a, const QVariantList& lstPerHit) {
    QVariantList lst;  // 20261031 ZJH 输出：长度 = 穴位数
    // 20261031 ZJH 每穴取归上那个件的值，空穴或下标越界写无效值
    for (int h : a.vecHitOfCavity) lst << ((h >= 0 && h < lstPerHit.size()) ? lstPerHit.at(h) : QVariant());
    return lst;        // 20261031 ZJH 按穴对齐的列表
}

// 20260928 ZJH cavityFilled（instance 轴 Bool）：引擎据此判空穴（abi::kFieldCavityFilled）
inline QVariantList filledList(const Assign& a) {
    QVariantList lst;  // 20261031 ZJH 输出：每穴一个布尔
    for (int h : a.vecHitOfCavity) lst << (h >= 0);  // 20261031 ZJH 归上了件就是有料
    return lst;        // 20261031 ZJH 各穴是否有料
}

// 20260928 ZJH 穴位模式的输出一次写齐（R9）：逐个的列表按穴对齐（空穴无效值）、cavityFilled、有料穴数 filled、穴位外 outside；
// count 写找到的全部（= filled + outside，用例钉住）。vecPerHit = （字段名, 按找到顺序的逐个值）
inline void writeAligned(abi::ResultTable& table, const QString& strNode, const Assign& a,
                         const QVector<QPair<QString, QVariantList>>& vecPerHit, int nFound) {
    for (const auto& pr : vecPerHit) table.setScalar(strNode, pr.first, aligned(a, pr.second));   // instance 轴：长度 = 穴位数
    table.setScalar(strNode, QLatin1String(abi::kFieldCavityFilled), filledList(a));              // 20261031 ZJH 各穴是否有料，引擎据此判空穴
    table.setScalar(strNode, QStringLiteral("filled"), {a.nFilled});  // 20261031 ZJH 有料的穴数
    table.setScalar(strNode, QStringLiteral("outside"), {static_cast<int>(a.vecOutside.size())});  // 20261031 ZJH 穴位外的个数
    table.setScalar(strNode, QStringLiteral("count"), {nFound});      // 20261031 ZJH 找到的全部个数（= 有料 + 穴位外）
}

// 20260928 ZJH 第一个有料的穴 k0（标量与 base 取它，R9）；一个都没有 = -1
inline int firstFilled(const Assign& a) {
    for (int k = 0; k < a.vecHitOfCavity.size(); ++k) {  // 20261031 ZJH 按穴位号从小到大找
        if (a.vecHitOfCavity[k] >= 0) return k;          // 20261031 ZJH 第一个有料的穴
    }
    return -1;  // 20261031 ZJH 一个有料的都没有
}

// 20260929 ZJH 一个根因一行红：「未找到」那一句。三个匹配的节点提示与「分数」缺值说明都从这里取——逐字相同，
// 检查项表按「缺值项的说明出现在节点原因里」把分数收进「有料穴数」那一行（CheckItemRows.cpp 的 checkTableRows）
inline QString notFoundText(double dMinScore) {
    return QCoreApplication::translate("CavityAssign", "未找到（minScore=%1）").arg(dMinScore);  // 20261031 ZJH 说明里带上最低分阈值
}

// 20260929 ZJH 一个根因一行红：穴位模式「分数」缺值时的说明。一个都没找到 = 「未找到」那一句（与节点提示同一句：收进有料穴数那一行）；
// 找到了但穴位里一个都没有（整盘偏出容差）= 另一句——它自己的原因，免得检查项表把不相干的提示（容差被钳住）拼到它名字上。
// 分数不是缺值返回空串
inline QString scoreNote(double dScore, bool bNothingFound, double dMinScore) {
    if (!std::isnan(dScore)) return QString();  // 20261031 ZJH 分数有值：不用说明
    // 20261031 ZJH 一个都没找到用「未找到」那一句，找到了却全在穴位外用另一句
    return bNothingFound ? notFoundText(dMinScore) : QCoreApplication::translate("CavityAssign", "穴位里一个件都没有，没有分数可评");
}

// 20260928 ZJH 检查项「有料穴数」：值 = 有料的穴数，限 [穴位数, 穴位数]；有空穴时 note「空：2、5 号」（通过 = 值在限内，R9）
inline abi::CheckItem filledItem(const Assign& a, const QString& strSource) {
    abi::CheckItem it;  // 20261031 ZJH 检查项
    const int nN = static_cast<int>(a.vecHitOfCavity.size());   // 穴位数
    it.strName = QStringLiteral("有料穴数");                        // 20261031 ZJH 检查项名
    it.strSource = strSource;  // 20261031 ZJH 来源节点
    it.dValue = a.nFilled;     // 20261031 ZJH 值：有料的穴数
    it.dMin = nN;              // 20261031 ZJH 下限：每一穴都要有料
    it.dMax = nN;              // 20261031 ZJH 上限同下限
    it.bOk = abi::CheckItem::inRange(it.dValue, it.dMin, it.dMax);  // 20261031 ZJH 值在限内才算通过
    QStringList lstEmpty;   // 空穴号（1 起）
    for (int k = 0; k < nN; ++k) {  // 20261031 ZJH 逐穴收集空穴号
        if (a.vecHitOfCavity[k] < 0) lstEmpty << QString::number(k + 1);  // 20261031 ZJH 空穴：记下穴位号（1 起）
    }
    // 20261031 ZJH 有空穴时说明里写出是哪几号，用顿号隔开
    if (!lstEmpty.isEmpty()) it.strNote = QCoreApplication::translate("CavityAssign", "空：%1 号").arg(lstEmpty.join(QCoreApplication::translate("CavityAssign", "、")));
    return it;  // 20261031 ZJH 交回检查项
}

// 20260928 ZJH 检查项「穴位外」：值 = 穴位外的个数（重复 + 超出容差），上限 0；note 说清是哪种（「3 号穴有 2 个」「穴位外 1 个」）
inline abi::CheckItem outsideItem(const Assign& a, const QString& strSource) {
    abi::CheckItem it;  // 20261031 ZJH 检查项
    it.strName = QStringLiteral("穴位外");                     // 20261031 ZJH 检查项名
    it.strSource = strSource;  // 20261031 ZJH 来源节点
    it.dValue = static_cast<double>(a.vecOutside.size());   // 20260929 ZJH 穴位外的个数作检查项的值（检查项的值一律是 double）
    it.dMax = 0.0;   // 下限不限（缺省 -1e9 哨兵）
    it.bOk = abi::CheckItem::inRange(it.dValue, it.dMin, it.dMax);  // 20261031 ZJH 值在限内（即为 0）才算通过
    QStringList lstWhy;   // 原因
    int nDup = 0;         // 重复的个数合计
    for (int k = 0; k < a.vecDup.size(); ++k) {                     // 20261031 ZJH 逐穴看有没有重复
        if (a.vecDup[k] <= 0) continue;  // 20261031 ZJH 这一穴没有重复：跳过
        lstWhy << QCoreApplication::translate("CavityAssign", "%1 号穴有 %2 个").arg(k + 1).arg(a.vecDup[k] + 1);   // 归上的 1 个 + 重复的
        nDup += a.vecDup[k];             // 20261031 ZJH 累计重复的个数
    }
    const int nFar = static_cast<int>(a.vecOutside.size()) - nDup;   // 超出容差的
    // 20261031 ZJH 超出容差的另记一条
    if (nFar > 0) lstWhy << QCoreApplication::translate("CavityAssign", "穴位外 %1 个").arg(nFar);
    it.strNote = lstWhy.join(QCoreApplication::translate("CavityAssign", "；"));  // 20261031 ZJH 各条原因用分号连起来
    return it;  // 20261031 ZJH 交回检查项
}

// 20260928 ZJH 穴位叠加（R9，Ruling ⑤b-ah：三种语义色、靠文字区分）：每一穴一个圈（半径 = 容差）+ 号码——有料的按这一穴的结论着色
//（vecCavOk[k]，没给按合格），空穴红圈、号码后加「空」；穴位外的个在它的位置标红字「外」（它的轮廓 / 框算子照常画）
inline QVariantList overlays(const QVector<Pt>& vecCav, const Assign& a, const QVector<Hit>& vecHits, double dTol, const QVector<bool>& vecCavOk) {
    QVariantList lst;  // 20261031 ZJH 叠加图元列表
    // 20261031 ZJH 每一穴画一个圈加一个号码
    for (int k = 0; k < vecCav.size(); ++k) {
        const bool bFilled = a.vecHitOfCavity.value(k, -1) >= 0;  // 20261031 ZJH 这一穴有没有料
        const bool bOk = bFilled && vecCavOk.value(k, true);      // 20261031 ZJH 有料、且这一穴结论合格（没给按合格）
        abi::OverlayItem ring;   // 穴位圈
        ring.kind = abi::OverlayKind::Circle;                     // 20261031 ZJH 圆
        ring.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 合格用合格色，空穴或不合格用不合格色
        ring.dRow = vecCav[k].y();  // 20261031 ZJH 圆心行 = 穴位 y
        ring.dCol = vecCav[k].x();  // 20261031 ZJH 圆心列 = 穴位 x
        ring.dRadius = dTol;        // 20261031 ZJH 半径 = 容差
        lst << ring.toVariant();    // 20261031 ZJH 收进列表
        abi::OverlayItem tag;    // 号码（空穴补「空」）
        tag.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字
        tag.color = ring.color;             // 20261031 ZJH 与圈同色
        // 20260928 ZJH ⑤b P8：画在穴位中心——有料时压在件上（与变长的「#k」同一种读法），空穴落在空位上；
        // 原来画在圈的右上角（不压件），验收截图里深绿字压中灰底、缩到窗口里几乎看不见，容差大时还挤到邻穴圈边上
        tag.pts = {Pt(vecCav[k].x(), vecCav[k].y())};
        tag.strText = bFilled ? QString::number(k + 1) : QCoreApplication::translate("CavityAssign", "%1 空").arg(k + 1);   // 20260930 ZJH P6h：带参数的图上文字在产生处译
        lst << tag.toVariant();  // 20261031 ZJH 收进列表
    }
    // 20261031 ZJH 穴位外的件逐个标「外」
    for (int h : a.vecOutside) {
        if (h < 0 || h >= vecHits.size()) continue;  // 20261031 ZJH 下标越界的防御：跳过
        abi::OverlayItem tag;    // 穴位外的个：红字「外」
        tag.kind = abi::OverlayKind::Text;           // 20261031 ZJH 文字
        tag.color = abi::OverlayColor::Ng;           // 20261031 ZJH 不合格色
        tag.pts = {Pt(vecHits[h].dCol, vecHits[h].dRow)};  // 20261031 ZJH 画在这个件的位置（x 为列、y 为行）
        tag.strText = QStringLiteral("外");                 // 20261031 ZJH 标「外」
        lst << tag.toVariant();                      // 20261031 ZJH 收进列表
    }
    return lst;  // 20261031 ZJH 交回全部穴位叠加
}

}   // namespace quartz::tools::cavity
