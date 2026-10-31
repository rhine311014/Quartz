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
    if (lstPose.size() != 6) return false;  // 20261031 ZJH 个数不是 6 个就不能用
    // 20261031 ZJH 六个都是有限数才能用
    return std::all_of(lstPose.cbegin(), lstPose.cend(), [](const QVariant& v) { return std::isfinite(v.toDouble()); });
}

// 20261031 ZJH 两个穴位之间的直线距离
double distanceOf(const CavityPt& a, const CavityPt& b) { return std::hypot(a.dRow - b.dRow, a.dCol - b.dCol); }
}   // namespace

// 20261031 ZJH 给穴位编号：按行带或列带聚类，再按起点角定带的先后与带内先后，返回按号排好的列表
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
    // 20261031 ZJH 按分带坐标升序排，相等的保持原顺序
    std::stable_sort(vecSorted.begin(), vecSorted.end(), [&mainOf](const CavityPt& a, const CavityPt& b) { return mainOf(a) < mainOf(b); });
    QVector<QVector<CavityPt>> vecBands;   // 一带一组
    for (const CavityPt& p : vecSorted) {  // 20261031 ZJH 逐个归带
        if (vecBands.isEmpty() || !(mainOf(p) - mainOf(vecBands.last().first()) < dBand)) vecBands.push_back({p});   // 另起一带
        else vecBands.last().push_back(p);                                                                              // 归本带
    }
    // ② 带的先后按起点角；带内按起点角的另一个方向
    if (!bMainAsc) std::reverse(vecBands.begin(), vecBands.end());
    QVector<CavityPt> vecOut;  // 20261031 ZJH 编好号的结果
    for (QVector<CavityPt>& band : vecBands) {  // 20261031 ZJH 逐带排带内顺序，再接到结果末尾
        // 20261031 ZJH 带内按另一个方向排，升降看起点角
        std::stable_sort(band.begin(), band.end(), [&crossOf, bCrossAsc](const CavityPt& a, const CavityPt& b) {
            return bCrossAsc ? crossOf(a) < crossOf(b) : crossOf(a) > crossOf(b);  // 20261031 ZJH 升序或降序比较
        });
        vecOut += band;  // 20261031 ZJH 这一带接到结果末尾
    }
    return vecOut;   // 数组顺序即穴位号
}

// 20261031 ZJH 两份穴位列表是否逐个相同
bool sameCavities(const QVector<CavityPt>& a, const QVector<CavityPt>& b) {
    if (a.size() != b.size()) return false;  // 20261031 ZJH 个数不同就不同
    for (int i = 0; i < a.size(); ++i) {     // 20261031 ZJH 逐个比坐标
        if (a[i].dRow != b[i].dRow || a[i].dCol != b[i].dCol) return false;   // 同一段 JSON 解析出来的逐位相等，不用容差比
    }
    return true;  // 20261031 ZJH 全都相同
}

// 20261031 ZJH 解析穴位 JSON：坏 JSON 得空，缺坐标的元素跳过
QVector<CavityPt> parseCavityJson(const QString& strJson) {
    QVector<CavityPt> vec;  // 20261031 ZJH 解析结果
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();   // 坏 JSON 得空数组
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 逐个元素看
        const QJsonObject o = v.toObject();  // 20261031 ZJH 元素转成对象
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;   // 缺坐标：不认（与算子同口径）
        vec.push_back(CavityPt{o.value(QStringLiteral("r")).toDouble(), o.value(QStringLiteral("c")).toDouble()});  // 20261031 ZJH 取行列坐标收进列表
    }
    return vec;  // 20261031 ZJH 返回解析出的穴位
}

// 20261031 ZJH 生成穴位 JSON：坐标保留两位小数，紧凑格式
QString cavityJson(const QVector<CavityPt>& vec) {
    QJsonArray arr;  // 20261031 ZJH JSON 数组
    // 20261031 ZJH 每个穴写成一个对象，含行与列
    for (const CavityPt& p : vec) arr.append(QJsonObject{{QStringLiteral("r"), round2(p.dRow)}, {QStringLiteral("c"), round2(p.dCol)}});
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));  // 20261031 ZJH 输出紧凑格式的 JSON 文本
}

// 20261031 ZJH 正投影：参考系坐标按位姿六元组换到当前图
CavityPt applyPose(const QVariantList& lstPose, const CavityPt& pt) {
    if (!poseUsable(lstPose)) return pt;   // 坏六元组：按单位阵
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();  // 20261031 ZJH 取线性部分第一行与平移
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();  // 20261031 ZJH 取线性部分第二行与平移
    return CavityPt{a * pt.dRow + b * pt.dCol + c, d * pt.dRow + e * pt.dCol + f};   // HALCON 的 x 是行
}

// 20261031 ZJH 位姿六元组求逆，不可用或不可逆返回假
bool invertPose(const QVariantList& lstPose, QVariantList* pInv) {
    if (!poseUsable(lstPose)) return false;            // 20261031 ZJH 六元组不可用：求不了逆
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();  // 20261031 ZJH 取线性部分第一行与平移
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();  // 20261031 ZJH 取线性部分第二行与平移
    const double dDet = a * e - b * d;                 // 线性部分的行列式
    if (std::abs(dDet) < 1e-12) return false;          // 不可逆（退化成一条线 / 一个点）
    if (pInv) {  // 20261031 ZJH 调用方要结果才写回
        // [[a b][d e]]⁻¹ = [[e −b][−d a]] / det；平移 = −A⁻¹·t
        *pInv = QVariantList{e / dDet, -b / dDet, (b * f - e * c) / dDet, -d / dDet, a / dDet, (d * c - a * f) / dDet};
    }
    return true;  // 20261031 ZJH 可逆
}

// 20261031 ZJH 反投影：当前图上的位置按输入基准的逆换回参考系
QVector<CavityPt> toReference(const QVector<CavityPt>& vecImage, const QVariantList& lstInputBase) {
    QVariantList lstInv;   // inv(输入基准)
    if (!invertPose(lstInputBase, &lstInv)) return vecImage;   // 没有 / 坏 / 不可逆：按单位阵（第一级匹配没有上游基准就是这样）
    QVector<CavityPt> vecOut;  // 20261031 ZJH 结果列表
    vecOut.reserve(vecImage.size());  // 20261031 ZJH 预留容量，免得反复扩容
    for (const CavityPt& p : vecImage) vecOut.push_back(applyPose(lstInv, p));  // 20261031 ZJH 逐个按逆位姿换算
    return vecOut;                    // 20261031 ZJH 返回参考系坐标
}

// 20261031 ZJH 加一个穴：离已有每个穴都不小于最小间距才加
bool addCavity(QVector<CavityPt>* pVec, const CavityPt& pt, double dMinGap) {
    if (!pVec || !std::isfinite(pt.dRow) || !std::isfinite(pt.dCol)) return false;   // NaN 位置不加
    for (const CavityPt& q : *pVec) {                    // 20261031 ZJH 逐个比已有的穴
        if (distanceOf(q, pt) < dMinGap) return false;   // 与已有的穴重合：拒
    }
    pVec->push_back(pt);  // 20261031 ZJH 不重合，接到末尾
    return true;          // 20261031 ZJH 加上了
}

// 20261031 ZJH 把这次找到的件里不重合的补成新穴，返回补了几个
int mergeNewCavities(QVector<CavityPt>* pVec, const QVector<CavityPt>& vecFound, double dMinGap) {
    int nAdded = 0;   // 补了几个
    for (const CavityPt& p : vecFound) {             // 20261031 ZJH 逐个尝试加
        if (addCavity(pVec, p, dMinGap)) ++nAdded;   // 接在末尾：已有编号不动
    }
    return nAdded;  // 20261031 ZJH 返回补了几个
}

// 20261031 ZJH 把本节点的行、列两个列表逐个配成位置，无效值跳过
QVector<CavityPt> foundPositions(const QVariantList& lstRows, const QVariantList& lstCols) {
    QVector<CavityPt> vec;  // 20261031 ZJH 配对结果
    const int n = static_cast<int>(std::min(lstRows.size(), lstCols.size()));   // 两列不等长：按短的配对
    for (int i = 0; i < n; ++i) {  // 20261031 ZJH 逐个配对
        bool bRowOk = false, bColOk = false;  // 20261031 ZJH 行、列各自能否转成数
        const double dRow = lstRows.at(i).toDouble(&bRowOk);                    // 20261031 ZJH 这一个的行坐标
        const double dCol = lstCols.at(i).toDouble(&bColOk);                    // 20261031 ZJH 这一个的列坐标
        if (!bRowOk || !bColOk || !std::isfinite(dRow) || !std::isfinite(dCol)) continue;   // 无效占位（空穴）/ NaN：跳过
        vec.push_back(CavityPt{dRow, dCol});  // 20261031 ZJH 有效就收进来
    }
    return vec;  // 20261031 ZJH 返回这一轮找到的位置
}

// 20261031 ZJH 判「件在不在已有穴上」的距离：用户容差钳到半间距，自动时取半间距
double cavityGap(const QVector<CavityPt>& vecCavities, const QVector<CavityPt>& vecFound, double dTol) {
    // 间距：已有穴的优先（算子归位按它钳）；只有一个穴时取这次找到的件的
    double dHalf = halfMinSpacing(vecCavities);
    if (dHalf <= 0.0) dHalf = halfMinSpacing(vecFound);                  // 20261031 ZJH 已有穴不足两个，改用这次找到的件算间距
    if (dTol > 0.0) return dHalf > 0.0 ? std::min(dTol, dHalf) : dTol;   // 用户给了：钳到半间距（定不出间距就照用户的）
    return dHalf;                                                         // 自动：半间距；两边都定不出为 0
}

// 20261031 ZJH 删掉指定下标的穴，后面的号往前补，并回写删了哪几号
QVector<CavityPt> removeCavities(const QVector<CavityPt>& vec, QVector<int> vecRows, QStringList* pNos) {
    std::sort(vecRows.begin(), vecRows.end());  // 20261031 ZJH 下标升序排
    vecRows.erase(std::unique(vecRows.begin(), vecRows.end()), vecRows.end());   // 去重
    QVector<CavityPt> vecOut = vec;             // 20261031 ZJH 结果先拷一份
    QStringList lstNos;  // 20261031 ZJH 删掉的穴号
    for (int i = static_cast<int>(vecRows.size()) - 1; i >= 0; --i) {   // 从大到小删：前面的下标不受影响
        const int nRow = vecRows[i];            // 20261031 ZJH 这次要删的下标
        if (nRow < 0 || nRow >= vecOut.size()) continue;                // 20261031 ZJH 越界的不理
        vecOut.remove(nRow);                    // 20261031 ZJH 删掉这一个
        lstNos.prepend(QString::number(nRow + 1));                      // 20261031 ZJH 记下穴号（1 起），保持升序
    }
    if (pNos) *pNos = lstNos;                   // 20261031 ZJH 调用方要就回写删了哪几号
    return vecOut;  // 20261031 ZJH 返回删完的列表
}

// 20261031 ZJH 按新模型重新归位：每个穴换成容差内最近且没被占的新位置，找不到的原样留着
QVector<CavityPt> relocateCavities(const QVector<CavityPt>& vecOld, const QVector<CavityPt>& vecFound, double dTol, int* pnMoved) {
    QVector<CavityPt> vecOut = vecOld;                  // 找不到新位置的穴原样留着
    QVector<bool> vecTaken(vecFound.size(), false);     // 新位置被哪个穴占了
    int nMoved = 0;  // 20261031 ZJH 换了几个
    for (CavityPt& cav : vecOut) {                      // 20261031 ZJH 逐个穴找新位置
        int nBest = -1;                                 // 离这个穴最近、还空着的新位置
        double dBest = std::numeric_limits<double>::infinity();  // 20261031 ZJH 最近距离，起始为无穷大
        for (int i = 0; i < vecFound.size(); ++i) {              // 20261031 ZJH 逐个新位置比
            if (vecTaken[i]) continue;                  // 20261031 ZJH 已被别的穴占了就跳过
            const double d = distanceOf(cav, vecFound[i]);       // 20261031 ZJH 这个穴到新位置的距离
            if (d < dBest) { dBest = d; nBest = i; }             // 20261031 ZJH 更近就记下
        }
        if (nBest < 0 || !(dBest <= dTol)) continue;   // 容差内没有：留着
        vecTaken[nBest] = true;                        // 20261031 ZJH 占下这个新位置
        cav = vecFound[nBest];  // 20261031 ZJH 穴换到新位置，编号不动
        ++nMoved;               // 20261031 ZJH 换了一个
    }
    if (pnMoved) *pnMoved = nMoved;  // 20261031 ZJH 调用方要就回写换了几个
    return vecOut;                   // 20261031 ZJH 返回归位后的列表
}

// 20261031 ZJH 示教时查找个数放开到多少
int teachMatchCount(const QVector<abi::ParamSpec>& vecSpecs) {
    for (const abi::ParamSpec& s : vecSpecs) {         // 20261031 ZJH 在规格里找查找个数这个键
        if (s.strKey != QLatin1String("numMatches")) continue;  // 20261031 ZJH 不是这个键就跳过
        if (s.varMin.toDouble() <= 0.0) return 0;      // 允许 0 = 找全部（灰度 / 形变）
        return s.varMax.toInt();                        // 不允许 0（形状匹配 1..100）：给上限
    }
    return 0;  // 20261031 ZJH 规格里没有这个键
}

// 20261031 ZJH 把示教那一轮的参数改成：清掉穴位、查找个数放开
void prepareTeachParams(abi::ParamSet* pParams, const QVector<abi::ParamSpec>& vecSpecs) {
    if (!pParams) return;  // 20261031 ZJH 没给参数表就不改
    pParams->set(QStringLiteral("cavities"), QString());                        // 按变长找：每个件都报位置
    pParams->set(QStringLiteral("numMatches"), teachMatchCount(vecSpecs));      // 整盘都找出来
}

// 20261031 ZJH 写穴位时要写的键与值，按顺序写
QVector<QPair<QString, QVariant>> cavityWritePlan(const QVector<CavityPt>& vec, const QString& strFp, const QVector<abi::ParamSpec>& vecSpecs) {
    QVector<QPair<QString, QVariant>> vecPlan;  // 20261031 ZJH 写回清单
    if (vec.isEmpty()) {                        // 20261031 ZJH 清空穴位
        vecPlan.push_back({QStringLiteral("cavities"), QString()});  // 20261031 ZJH 穴位写空
        vecPlan.push_back({QStringLiteral("cavityFp"), QString()});  // 20261031 ZJH 模型指纹写空
        return vecPlan;   // 回到变长模式：查找个数由人定，不动
    }
    vecPlan.push_back({QStringLiteral("cavities"), cavityJson(vec)});  // 20261031 ZJH 穴位写成 JSON
    vecPlan.push_back({QStringLiteral("cavityFp"), strFp});            // 20261031 ZJH 写下模型指纹
    int nMax = std::numeric_limits<int>::max();   // 规格上限（形状 / 形变 100、灰度 1000）
    for (const abi::ParamSpec& s : vecSpecs) {    // 20261031 ZJH 在规格里找查找个数的上限
        if (s.strKey == QLatin1String("numMatches") && s.varMax.isValid()) nMax = s.varMax.toInt();        // 20261031 ZJH 有上限就用它
    }
    vecPlan.push_back({QStringLiteral("numMatches"), std::min(static_cast<int>(vec.size()) + 1, nMax)});   // 多放的件才查得出（R11）
    return vecPlan;  // 20261031 ZJH 返回写回清单
}

// 20261031 ZJH 在参考图上示教用的临时流程：一个相机来源接本节点的副本
vision::Flow cavityTeachFlow(const vision::Flow& flow, const QString& strNode, const QVector<abi::ParamSpec>& vecSpecs) {
    vision::Flow out;         // 20261031 ZJH 临时流程
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261031 ZJH 在原流程里找这个节点
    if (!pNode) return out;   // 节点不在：空流程（调用方报错）
    QString strSrc = QStringLiteral("示教参考图");   // 20260930 ZJH P6c：临时流程里的节点名（结果表键、imageFrom 的一半），不上屏、不随界面语言变（i18n: skip）
    if (strSrc == strNode) strSrc += QLatin1Char('_');   // 与节点撞名：结果表键会串
    vision::FlowNode src;                       // 20261031 ZJH 临时的图像源节点
    src.strName = strSrc;                       // 20261031 ZJH 起名
    src.strType = QStringLiteral("ImageSource");         // 20261031 ZJH 类型是图像源
    src.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 帧 = 参考图（调用方给）
    vision::FlowNode me = *pNode;                        // 20261031 ZJH 拷一份本节点
    me.bEnabled = true;                                                     // 停用的节点也要能示教（引擎跳过停用的）
    prepareTeachParams(&me.params, vecSpecs);            // 20261031 ZJH 清掉穴位、查找个数放开
    me.params.set(QStringLiteral("imageFrom"), strSrc + QStringLiteral(".image"));   // 读参考图，不读原流程的上游
    out.nodes = {src, me};  // 20261031 ZJH 两个节点：图像源在前
    out.edges = {vision::FlowEdge{strSrc, strNode}};     // 20261031 ZJH 一条边：图像源接本节点
    return out;             // 20261031 ZJH 返回临时流程
}

// 20261031 ZJH 核对结果的一句话：几个穴几个有料、几个在穴位外，有空穴时列出空穴号
QString cavityVerifyText(int nCavities, const QVariantList& lstFilled, int nOutside) {
    QStringList lstEmpty;   // 空穴号（1 起）
    int nFilled = 0;        // 有料的穴数
    for (int k = 0; k < lstFilled.size(); ++k) {  // 20261031 ZJH 逐穴看有没有料
        if (lstFilled.at(k).toBool()) ++nFilled;  // 20261031 ZJH 有料就计数
        else lstEmpty << QString::number(k + 1);  // 20261031 ZJH 没料就记下穴号
    }
    // 20261031 ZJH 主句：穴数、有料数、穴位外的件数
    QString strText = QCoreApplication::translate("quartz::ui::CavityTeach", "%1 个穴 %2 个有料，%3 个穴位外").arg(nCavities).arg(nFilled).arg(nOutside);
    // 20261031 ZJH 有空穴时补上空穴号
    if (!lstEmpty.isEmpty()) strText += QCoreApplication::translate("quartz::ui::CavityTeach", "（空：%1 号）").arg(lstEmpty.join(QCoreApplication::translate("quartz::ui::CavityTeach", "、")));
    return strText;  // 20261031 ZJH 返回核对的话
}

// 20261031 ZJH 这一轮本节点是穴位模式就给核对的话，否则给空
QString cavityVerifyOf(const QHash<QString, QVariantList>& mapScalars, const QString& strNode) {
    const QString strPrefix = strNode + QLatin1Char('.');  // 20261031 ZJH 本节点结果键的前缀
    const auto it = mapScalars.constFind(strPrefix + QLatin1String(abi::kFieldCavityFilled));  // 20261031 ZJH 找本节点的有料标志列表
    // 这一轮不是穴位模式 / 本节点没跑到。20260928 ZJH ⑤b P8：变长模式算子也写 cavityFilled，只是空列表（⑤a 不变式）——空也不是穴位模式
    if (it == mapScalars.cend() || it->isEmpty()) return QString();
    const QVariantList lstOutside = mapScalars.value(strPrefix + QStringLiteral("outside"));   // 20261031 ZJH 穴位外的件数
    // 20261031 ZJH 按有料列表与穴位外件数拼核对的话
    return cavityVerifyText(static_cast<int>(it->size()), *it, lstOutside.isEmpty() ? 0 : lstOutside.first().toInt());
}

// 20261031 ZJH 容差提示：自动时说自动值，超过半间距说会被钳住，其余写用户值与自动值对照
QString cavityToleranceText(double dTol, double dHalf, int nCavities) {
    const QString strHalf = QString::number(dHalf, 'f', 1);  // 20261031 ZJH 半间距，保留一位小数
    if (dTol <= 0.0) {  // 20261031 ZJH 容差为 0：自动
        // 20261031 ZJH 能算出半间距就写出自动值
        if (dHalf > 0.0) return QCoreApplication::translate("quartz::ui::CavityTeach", "自动：相邻穴最小间距的一半 = %1 px").arg(strHalf);
        // 20260928 ZJH ⑤b P8：还没示教时别说「只有一个穴时」（验收截图里看到的）
        return nCavities <= 0 ? QCoreApplication::translate("quartz::ui::CavityTeach", "自动：示教后按相邻穴最小间距的一半算")
                              : QCoreApplication::translate("quartz::ui::CavityTeach", "自动：只有一个穴时按模型区短边的一半");
    }
    const QString strTol = QString::number(dTol, 'f', 1);  // 20261031 ZJH 用户给的容差，保留一位小数
    if (dHalf > 0.0 && dTol > dHalf) {                     // 20261031 ZJH 大于半间距：会被钳住
        // 20261031 ZJH 说明会按半间距算以及原因
        return QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px 大于相邻穴间距的一半（%2），会按 %2 算——再大邻穴的件就会被吸进来").arg(strTol, strHalf);
    }
    // 20261031 ZJH 有半间距时写用户值与自动值对照，否则只写用户值
    return dHalf > 0.0 ? QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px（自动会是 %2）").arg(strTol, strHalf) : QCoreApplication::translate("quartz::ui::CavityTeach", "容差 %1 px").arg(strTol);
}

// 20261031 ZJH 示教结果的一句话：没找到、参考图上不到 2 个、示教了几个
QString cavityTeachText(int nFound, bool bOnReference) {
    if (nFound <= 0) {  // 20261031 ZJH 一个都没找到
        // 20261031 ZJH 按示教用的图说该怎么办
        return bOnReference ? QCoreApplication::translate("quartz::ui::CavityTeach", "参考图上没找到件——参考图不是整盘的图：改用当前工作图示教")
                            : QCoreApplication::translate("quartz::ui::CavityTeach", "当前工作图上没找到件——先把整盘的图换进来（换图… / 抓当前帧）再示教");
    }
    if (bOnReference && nFound < 2) {  // 20261031 ZJH 参考图上不到两个
        // 20261031 ZJH 说明参考图不是整盘的图，改用当前工作图
        return QCoreApplication::translate("quartz::ui::CavityTeach", "参考图上只找到 %1 个——参考图不是整盘的图（合成模型 / 装模板来的），示教不了穴位：改用当前工作图示教").arg(nFound);
    }
    return QCoreApplication::translate("quartz::ui::CavityTeach", "示教了 %1 个穴").arg(nFound);  // 20261031 ZJH 示教成功，报个数
}

bool cavityTeachUsable(int nFound, bool bOnReference) { return nFound >= (bOnReference ? 2 : 1); }  // 20261031 ZJH 参考图上至少 2 个才能写，当前工作图上 1 个也行

// 20261031 ZJH 相邻穴最小间距的一半，不足两个穴返回 0
double halfMinSpacing(const QVector<CavityPt>& vec) {
    if (vec.size() < 2) return 0.0;  // 20261031 ZJH 不足两个穴
    double dMin = std::numeric_limits<double>::infinity();  // 20261031 ZJH 最小间距，起始为无穷大
    for (int i = 0; i < vec.size(); ++i) {                  // 20261031 ZJH 两两比距离
        for (int j = i + 1; j < vec.size(); ++j) dMin = std::min(dMin, distanceOf(vec[i], vec[j]));   // 两两比，穴位数几十个
    }
    return dMin / 2.0;  // 20261031 ZJH 返回最小间距的一半
}

}   // namespace quartz::ui
