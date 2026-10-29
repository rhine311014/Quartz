// 20260928 ZJH ⑤b 逐个检测区的纯逻辑（设计修订 v2 R2 / R5，Ruling ⑤b-a…d）。头注见 InstanceRegions.h
#include "InstanceRegions.h"
#include <QCoreApplication>     // 20260930 ZJH P6h：问题句子在产生处译（裁定 P6-e）
#include <QCryptographicHash>   // 20260928 ZJH ⑤b P6：穴位数 / 模型指纹 / 改动摘要
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "CheckItem.h"      // kFieldBase（「会发基准」= 输出声明里有 base）
#include "ToolRegistry.h"   // instanceTypeInfoFor

#include <QSet>

#include <QPointF>     // 20260928 ZJH ⑤b P6：穴位点
#include <algorithm>   // std::min（收缩点的出队键）
#include <cmath>       // 20260928 ZJH ⑤b P6：std::abs（穴位位置比对）
#include <climits>     // INT_MAX
#include <functional>  // 20260930 ZJH P6h：问题句子按主语现拼
#include <map>

namespace quartz::vision {

namespace {

// 20260928 ZJH 类型名写字面量（01视觉内核不依赖算子插件，与 NodeRefs 同）
const QHash<QString, PerInstanceClass>& classTable() {
    static const QHash<QString, PerInstanceClass> s_map = [] {
        QHash<QString, PerInstanceClass> m;
        // 可以逐个跑：测量、定位、图像处理——无跨次状态、判据不依赖单一参考（R10）
        for (const char* sz : {"BarCode", "Binarize", "Blob", "Caliper", "CaliperArray", "ColorExtract", "ContourDefect", "DataCode",
                               "Deblur", "EdgeImage", "FindCircle", "FindCorner", "FindEllipse", "FindRect", "FitLine", "Fixture",
                               "GeoCalc", "Gray", "ImageMath", "ImageQuality", "ImageTransform", "Ocr", "PixelToPhysical",
                               "Preprocess", "Rectify", "ScratchLines", "SurfaceTexture", "Template",
                               "ShapeMatch", "NccMatch", "DeformableMatch"}) {   // 三个匹配：不开逐个检测时作二级精定位（开了 = 嵌套，另报错）
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Eligible);
        }
        // 在外面用区的结果（汇总、分流、对外发送、取图）：不逐个跑、也不报错
        for (const char* sz : {"Judge", "Calc", "Condition", "PlcRead", "PlcWrite", "SendResult", "ImageSource"}) {   // 20260929 ZJH P5b：计算同判定
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Consumer);
        }
        // 不能逐个跑：差分比对按基准摆正后整幅比单一参考（区内 N−1 个必假 NG，数据评审 M7）；景深融合 / 光度立体要多张图
        for (const char* sz : {"VariationCompare", "DepthOfFieldFusion", "PhotometricStereo"}) {
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Cannot);
        }
        m.insert(QStringLiteral("ColorRecognize"), PerInstanceClass::Eligible);   // 20261021 ZJH scripts/new_tool.ps1 登记：颜色识别
        m.insert(QStringLiteral("DataHistory"), PerInstanceClass::Consumer);   // 20261021 ZJH scripts/new_tool.ps1 登记：数据历史
        m.insert(QStringLiteral("FitPoints"), PerInstanceClass::Eligible);   // 20261021 ZJH scripts/new_tool.ps1 登记：点集拟合
        m.insert(QStringLiteral("BvRoughLocate"), PerInstanceClass::Eligible);   // 20261005 ZJH scripts/new_tool.ps1 登记：BV 粗定位
        m.insert(QStringLiteral("TrendEdge"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：趋势边缘
        m.insert(QStringLiteral("DlSegment"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分割
        m.insert(QStringLiteral("DlAnomaly"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习异常检测
        m.insert(QStringLiteral("DlClassify"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分类
        return m;
    }();
    return s_map;
}

bool isTrueText(const QString& str) {
    const QString s = str.trimmed().toLower();
    return s == QLatin1String("true") || s == QLatin1String("1");   // Bool 参数的有效值文字形式（QVariant(bool).toString()）
}

// 不能逐个跑的原因（给错误文案用；任何非 Eligible 都给一句）
QString whyNotText(const FlowNode& node, const InstanceTypeInfo& info) {
    switch (perInstanceClassOf(node.strType)) {
    case PerInstanceClass::Eligible:
        // 20260928 ZJH 可逐个跑的类型里只有预处理带条件：帧平均 ≥ 2 有跨次状态
        if (node.strType == QLatin1String("Preprocess") && info.fnParam(node, QStringLiteral("frameAvg")).toInt() >= 2)
            return QCoreApplication::translate("InstanceRegions", "帧平均要攒多帧，逐个会把 N 个当成 N 帧");
        return QString();
    case PerInstanceClass::Consumer:
        return QCoreApplication::translate("InstanceRegions", "判定、条件、通信、图像源不逐个跑，它们在逐个检测外面用结果");
    case PerInstanceClass::Cannot:
        if (node.strType == QLatin1String("VariationCompare")) return QCoreApplication::translate("InstanceRegions", "它整幅图比单一参考，逐个时其余的都会判 NG");
        return QCoreApplication::translate("InstanceRegions", "它要多张图");
    case PerInstanceClass::Unknown:
        break;
    }
    return QCoreApplication::translate("InstanceRegions", "这种节点没登记能不能逐个跑");
}

// 从 seeds 出发沿连线（正向 / 反向）可达的节点（不含 seeds 自己，除非经环回到——DAG 上不会）
QSet<QString> reachFrom(const QStringList& lstSeeds, const QHash<QString, QStringList>& mapAdj) {
    QSet<QString> setSeen;
    QStringList lstStack = lstSeeds;
    while (!lstStack.isEmpty()) {
        const QString strCur = lstStack.takeLast();
        for (const QString& strNext : mapAdj.value(strCur)) {
            if (setSeen.contains(strNext)) continue;
            setSeen.insert(strNext);
            lstStack << strNext;
        }
    }
    return setSeen;
}

QString quoted(const QString& str) { return QCoreApplication::translate("InstanceRegions", "『%1』").arg(str); }

// 20260930 ZJH P6h：问题句子的主语——面板上持有者自称「本节点」，运行期由源节点报时换成持有者名（quoted）。
// 句子把主语留作占位符、两种说法各拼一次；原来运行期那份是拿面板那份按中文原文去前缀、替换「本节点」，界面换成英文就截不到
QString thisNodeText() { return QCoreApplication::translate("InstanceRegions", "本节点"); }

// 20261021 ZJH Q16a 评审 A-A1：整节点引用（BareName）的槽里，哪些实际读的是固定的列表字段——区成员判定按这个字段算（空 = 真读整节点）。
// 目前只有点集拟合的 pointsFrom（读 <节点>.rows / cols，同轴等长，取 rows 代表）
QString bareRefListField(const QString& strType, const QString& strKey) {
    if (strType == QLatin1String("FitPoints") && strKey == QLatin1String("pointsFrom")) return QStringLiteral("rows");
    return QString();
}

}   // namespace

const InstanceRegion* InstanceRegions::regionOf(const QString& strSource) const {
    for (const InstanceRegion& r : vecRegions) {
        if (r.strSource == strSource) return &r;
    }
    return nullptr;
}

bool isInstanceSourceType(const QString& strType) {
    return strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch");
}

PerInstanceClass perInstanceClassOf(const QString& strType) {
    return classTable().value(strType, PerInstanceClass::Unknown);   // 没登记 = 不逐个跑（正向登记）
}

bool canRunPerInstance(const FlowNode& node, const InstanceTypeInfo& info, QString* pstrWhy) {
    const PerInstanceClass cls = perInstanceClassOf(node.strType);
    QString strWhy = whyNotText(node, info);
    const bool bCan = cls == PerInstanceClass::Eligible && strWhy.isEmpty();
    // Consumer / Unknown 本就在外面用（或没登记），不算「本该逐个却不能」——不回写原因，调用方据此不报「不能逐个跑」
    if (pstrWhy) *pstrWhy = (cls == PerInstanceClass::Consumer || cls == PerInstanceClass::Unknown) ? QString() : strWhy;
    return bCan;
}

const QVector<QPair<QString, QString>>& instanceViewFields(const QString& strType) {
    // 20260928 ZJH R5：标量 ← 逐个列表。形状匹配补了 clutterScores、形变补了 angles（⑤b P1）；base ← bases 由引擎另行换成坐标系
    static const QVector<QPair<QString, QString>> s_shape = {
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("scaleRow"), QStringLiteral("scaleRows")}, {QStringLiteral("scaleCol"), QStringLiteral("scaleCols")},
        {QStringLiteral("templateName"), QStringLiteral("templateNames")}, {QStringLiteral("clutterScore"), QStringLiteral("clutterScores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_ncc = {
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_deform = {
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_none;
    if (strType == QLatin1String("ShapeMatch")) return s_shape;
    if (strType == QLatin1String("NccMatch")) return s_ncc;
    if (strType == QLatin1String("DeformableMatch")) return s_deform;
    return s_none;
}

const QStringList& instanceNodeLevelFields() {
    // 20260928 ZJH 与个无关：个数 / 找没找到 / 节点结论 / 检查项 / 叠加；形变的 hom（只有第 1 个的 9 个数）在视图里写空（区内没有读 hom 的算子）
    // 20260928 ZJH ⑤b P5b：固定穴位的各穴有料（cavityFilled，instance 轴但没有「这一个的」标量）、有料穴数、穴位外——整件的事，视图不改
    static const QStringList s_lst = {QStringLiteral("count"), QStringLiteral("found"), QStringLiteral("ok"), QStringLiteral("items"),
                                      QStringLiteral("overlay"), QStringLiteral("hom"), QStringLiteral("cavityFilled"),
                                      QStringLiteral("filled"), QStringLiteral("outside")};
    return s_lst;
}

QVector<abi::FieldDesc> readerFieldsOf(const InstanceRegions& regions, const QString& strReader, const QString& strTarget,
                                       const QVector<abi::FieldDesc>& vecDeclared) {
    const QString strTargetRegion = regions.mapRegionOf.value(strTarget);   // 目标所在的合法区（按源名）；不在区里为空
    if (strTargetRegion.isEmpty() || regions.mapRegionOf.value(strReader) == strTargetRegion) return vecDeclared;   // 同区 / 目标不在区里：原声明
    QVector<abi::FieldDesc> vecOut;
    vecOut.reserve(vecDeclared.size() + 1);
    for (const abi::FieldDesc& fd : vecDeclared) {
        abi::FieldDesc view = fd;
        // 保留字段保持单值（ok 是全部个的与，Ruling ⑤b-h）；图 / 坐标系不写回（外面读是错误，区的体检报）；本来就是列表的首尾相接、仍是列表
        const bool bReserved = fd.strName == QLatin1String(abi::kFieldOk) || fd.strName == QLatin1String(abi::kFieldSkipped)
                            || fd.strName == QLatin1String(abi::kFieldBranch) || fd.strName == QLatin1String("sourceText");
        if (!bReserved && !fd.bMultiRow && fd.nType != QMetaType::UnknownType) {
            view.bMultiRow = true;
            view.nElemType = fd.nType;                 // 元素类型取原声明
            view.nType = QMetaType::QVariantList;
            view.strAxis = QStringLiteral("each");     // 独立轴名，不与区内二级匹配自己的 instance 轴混（R7）
            view.strDisplay = fd.strDisplay + QStringLiteral("（逐个）");
        }
        vecOut << view;
    }
    abi::FieldDesc oks;   // 逐个的结论（Ruling ⑤b-h：ok 保持单值，逐个的另放这里）
    oks.strName = QStringLiteral("oks");
    oks.strDisplay = QStringLiteral("通过（逐个）");
    oks.nType = QMetaType::QVariantList;
    oks.bMultiRow = true;
    oks.nElemType = QMetaType::Bool;
    oks.strAxis = QStringLiteral("each");
    vecOut << oks;
    return vecOut;
}

namespace {
// 20260928 ZJH ⑤b P6：cavities 的 JSON 解成（行, 列）——有 r / c 的才认（与算子 CavityAssign::parseCavities 同口径）
QVector<QPointF> cavityPointsOf(const QString& strJson) {
    QVector<QPointF> vec;   // x = 行、y = 列（只在本文件内部这么用）
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;
        vec << QPointF(o.value(QStringLiteral("r")).toDouble(), o.value(QStringLiteral("c")).toDouble());
    }
    return vec;
}
}   // namespace

int cavityCountOf(const QString& strJson) {
    return static_cast<int>(cavityPointsOf(strJson).size());
}

namespace {
// 20261029 ZJH 全仓审核 A2-8：指纹里一个键的取值文字。bLegacy = 10-29 之前的算法（一律 effectiveRefValue 的 toString）——
// 它对 QVariantMap / QVariantList 得空串，模型区域（P::Roi）那一段恒为「modelRoi=」；只留着认老指纹（见 cavityFingerprintMatches）。
// 新算法：有效值（写了取写的、没写取规格缺省，与 effectiveRefValue 同口径）是复合值时转紧凑 JSON（对象按键名排序，键序稳定；
// 整数与小数同值写法相同——方案 JSON 往返后 10 变 10.0 不算改过）；标量照旧 toString，与老算法逐字相同
QString fingerprintValueText(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry, bool bLegacy) {
    if (bLegacy) return effectiveRefValue(strType, params, strKey, pRegistry);   // 20261029 ZJH 老算法：原样
    QVariant var;   // 20261029 ZJH 有效值
    if (params.contains(strKey)) {   // 20261029 ZJH 写了：取写的
        var = params.value(strKey);
    } else if (pRegistry) {          // 20261029 ZJH 没写：规格缺省（与算子缺键时的回退同一口径）
        // 20261029 ZJH 逐个规格找这个键
        for (const abi::ParamSpec& spec : pRegistry->paramSpecs(strType)) {
            if (spec.strKey == strKey) { var = spec.varDefault; break; }   // 20261029 ZJH 找到：取缺省
        }
    }
    const int nType = var.typeId();   // 20261029 ZJH 按实际装的类型分
    // 20261029 ZJH 复合值（模型区域、多边形……）：紧凑 JSON；QJsonDocument 的对象按键名排序输出
    if (nType == QMetaType::QVariantMap || nType == QMetaType::QVariantList || nType == QMetaType::QVariantHash) {
        return QString::fromUtf8(QJsonDocument::fromVariant(var).toJson(QJsonDocument::Compact));   // 20261029 ZJH 序列化后的文字
    }
    return var.toString();   // 20261029 ZJH 标量：与老算法（effectiveRefValue）同一个文字
}

// 20261029 ZJH 全仓审核 A2-8：指纹本体（新老两种算法共用，只差取值文字）
QString cavityFingerprintOf(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry, bool bLegacy) {
    QStringList lstKeys = {QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("trainRequest")};
    if (strType == QLatin1String("ShapeMatch")) lstKeys << QStringLiteral("templates") << QStringLiteral("originRow") << QStringLiteral("originCol");
    else if (strType == QLatin1String("DeformableMatch")) lstKeys << QStringLiteral("mode");
    else if (strType != QLatin1String("NccMatch")) return QString();   // 不是三个匹配：没有穴位
    QStringList lstVals;   // 键 = 有效值（规格缺省补齐），按上面的固定顺序
    // 20261029 ZJH 全仓审核 A2-8：取值改走 fingerprintValueText（复合值序列化；老算法照旧）
    for (const QString& strKey : lstKeys) lstVals << strKey + QLatin1Char('=') + fingerprintValueText(strType, params, strKey, pRegistry, bLegacy);
    // 摘要只为「同不同」，不是安全边界：MD5 取前 16 位，短到能躺在参数里给人看
    return QString::fromLatin1(QCryptographicHash::hash(lstVals.join(QLatin1Char('\x1f')).toUtf8(), QCryptographicHash::Md5).toHex().left(16));
}
}   // namespace

QString cavityModelFingerprint(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    return cavityFingerprintOf(strType, params, pRegistry, /*bLegacy*/false);   // 20261029 ZJH 全仓审核 A2-8：新算法（模型区域进指纹）
}

bool cavityFingerprintMatches(const QString& strStored, const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    if (strStored == cavityModelFingerprint(strType, params, pRegistry)) return true;   // 20261029 ZJH 新算法对得上：没过期
    // 20261029 ZJH 老算法（10-29 之前示教时存的）对得上：除模型区域外都没变——模型区域那一段老指纹里本来就是空的，查不了，
    // 不当过期（否则升级后已示教的穴位一次性全部报「模型改过」）。装载时 upgradeLegacyCavityFingerprints 会把它换成新算法的
    return strStored == cavityFingerprintOf(strType, params, pRegistry, /*bLegacy*/true);
}

int upgradeLegacyCavityFingerprints(Flow& flow, const ToolRegistry* pRegistry) {
    int nUpgraded = 0;   // 20261029 ZJH 换了几个
    // 20261029 ZJH 逐个节点：三个匹配、存了指纹、指纹是老算法的
    for (FlowNode& node : flow.nodes) {
        if (!isInstanceSourceType(node.strType)) continue;   // 20261029 ZJH 不是三个匹配：没有穴位指纹
        const QString strStored = node.params.value(QStringLiteral("cavityFp")).toString();   // 20261029 ZJH 示教时存的指纹
        if (strStored.isEmpty()) continue;   // 20261029 ZJH 没存（手填的穴位 / 没示教）：不碰
        const QString strNew = cavityModelFingerprint(node.strType, node.params, pRegistry);   // 20261029 ZJH 新算法的现值
        if (strStored == strNew) continue;   // 20261029 ZJH 已是新算法的（或两种算法本来一样）：不碰
        // 20261029 ZJH 老算法对不上 = 示教之后别的建模键改过，真过期：留着让体检报
        if (strStored != cavityFingerprintOf(node.strType, node.params, pRegistry, /*bLegacy*/true)) continue;
        node.params.set(QStringLiteral("cavityFp"), strNew);   // 20261029 ZJH 换成新算法：以此刻的模型区域为准，之后拖区域就查得出
        ++nUpgraded;   // 20261029 ZJH 记一个
    }
    return nUpgraded;   // 20261029 ZJH 交回换了几个
}

CavityChange cavityChangeSummary(const QString& strOldJson, const QString& strNewJson) {
    const QVector<QPointF> vecOld = cavityPointsOf(strOldJson);
    const QVector<QPointF> vecNew = cavityPointsOf(strNewJson);
    CavityChange out;
    out.strFrom = QStringLiteral("%1 个穴").arg(vecOld.size());
    if (vecOld.isEmpty() && !vecNew.isEmpty()) { out.strTo = QStringLiteral("%1 个穴（示教）").arg(vecNew.size()); return out; }
    if (vecNew.isEmpty()) { out.strTo = vecOld.isEmpty() ? QStringLiteral("0 个穴") : QStringLiteral("0 个穴（清空）"); return out; }
    // 同一个穴 = 位置差不到半个像素（改编号只换顺序、位置不变）
    // 名字别叫 near：Windows 的 windef.h 把 near / far 定义成空宏
    const auto samePos = [](const QPointF& a, const QPointF& b) { return std::abs(a.x() - b.x()) < 0.5 && std::abs(a.y() - b.y()) < 0.5; };
    QStringList lstDel;    // 删掉的旧穴号（1 起）
    for (int i = 0; i < vecOld.size(); ++i) {
        const bool bKept = std::any_of(vecNew.cbegin(), vecNew.cend(), [&](const QPointF& p) { return samePos(p, vecOld[i]); });
        if (!bKept) lstDel << QString::number(i + 1);
    }
    int nAdd = 0;          // 新加的个数
    for (const QPointF& p : vecNew) {
        if (!std::any_of(vecOld.cbegin(), vecOld.cend(), [&](const QPointF& q) { return samePos(p, q); })) ++nAdd;
    }
    QStringList lstWhat;   // 括号里的说明
    if (!lstDel.isEmpty()) lstWhat << QStringLiteral("删 %1 号").arg(lstDel.join(QStringLiteral("、")));
    if (nAdd > 0) lstWhat << QStringLiteral("加 %1 个").arg(nAdd);
    if (lstWhat.isEmpty()) {   // 个个都在：只剩编号变没变
        bool bSameOrder = vecOld.size() == vecNew.size();
        for (int i = 0; bSameOrder && i < vecOld.size(); ++i) bSameOrder = samePos(vecOld[i], vecNew[i]);
        lstWhat << (bSameOrder ? QStringLiteral("没变") : QStringLiteral("重新编号"));
    }
    out.strTo = QStringLiteral("%1 个穴（%2）").arg(vecNew.size()).arg(lstWhat.join(QStringLiteral("，")));
    return out;
}

InstanceTypeInfo instanceTypeInfoFor(const ToolRegistry& registry) {
    InstanceTypeInfo info;
    const ToolRegistry* pReg = &registry;   // 按指针捕获：registry 比返回值活得久（头注）
    // 会发基准 = 输出声明里有 base（与 ⑤a NodeRefCheck::declaresBase 同一判据）
    info.fnDeclaresBase = [pReg](const QString& strType) {
        for (const abi::FieldDesc& fd : pReg->outputFields(strType)) {
            if (fd.strName == QLatin1String(abi::kFieldBase)) return true;
        }
        return false;
    };
    info.fnFollowsBase = [pReg](const FlowNode& node) { return followsBase(node.strType, node.params, pReg); };
    info.fnParam = [pReg](const FlowNode& node, const QString& strKey) { return effectiveRefValue(node.strType, node.params, strKey, pReg); };
    info.fnRefs = [pReg](const FlowNode& node) { return referencedTargets(node.strType, node.params, pReg->paramSpecs(node.strType)); };
    return info;
}

InstanceRegions computeInstanceRegions(const Flow& flow, const QStringList& lstTopo, const InstanceTypeInfo& info) {
    InstanceRegions out;
    // ---- 0) 源：启用、三个匹配之一、「逐个检测」有效值为真 ----
    QStringList lstSources;
    for (const QString& strName : lstTopo) {
        const FlowNode* p = flow.node(strName);
        if (p && p->bEnabled && isInstanceSourceType(p->strType) && isTrueText(info.fnParam(*p, QStringLiteral("perInstance")))) lstSources << strName;
    }
    if (lstSources.isEmpty()) {   // 没有源：顺序逐字不变（没开逐个检测的方案行为与今天相同）
        out.lstOrder = lstTopo;
        return out;
    }
    // ---- 1) 邻接表与缓存 ----
    QHash<QString, int> mapIdx;                    // 节点 → 拓扑序下标（出队键、区内排序）
    for (int i = 0; i < lstTopo.size(); ++i) mapIdx.insert(lstTopo[i], i);
    QHash<QString, QStringList> mapSucc, mapPred;  // 只收两端都在的连线（悬空边由 validate 报）
    for (const FlowEdge& e : flow.edges) {
        if (!mapIdx.contains(e.strFrom) || !mapIdx.contains(e.strTo)) continue;
        mapSucc[e.strFrom] << e.strTo;
        mapPred[e.strTo] << e.strFrom;
    }
    QHash<QString, QVector<NodeRefHit>> mapRefs;   // 每个节点的引用（算一次）
    for (const QString& strName : lstTopo) {
        if (const FlowNode* p = flow.node(strName)) mapRefs.insert(strName, info.fnRefs(*p));
    }
    // 输入基准的发出者：沿首前驱往上，第一个启用且声明了 base 输出的节点（与引擎 mapEffBase 的接力、⑤a multiBaseSourceOf 同一规矩——
    // 停用的、不发基准的、条件节点都只是把基准接力传下去）。局限：汇合处引擎取第一个没被判不适用的前驱，这里取首前驱（⑤a R4 同一说法）
    QHash<QString, QString> mapOrigin;
    const auto inputOrigin = [&](const QString& strNode) -> QString {
        const auto itCache = mapOrigin.constFind(strNode);
        if (itCache != mapOrigin.cend()) return itCache.value();
        QSet<QString> setSeen;
        const QStringList lstFirst = flow.predecessors(strNode);
        QString strCur = lstFirst.isEmpty() ? QString() : lstFirst.first();
        QString strFound;
        while (!strCur.isEmpty() && !setSeen.contains(strCur)) {
            setSeen.insert(strCur);
            const FlowNode* p = flow.node(strCur);
            if (!p) break;
            if (p->bEnabled && info.fnDeclaresBase(p->strType)) { strFound = strCur; break; }
            const QStringList lstPreds = flow.predecessors(strCur);
            strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();
        }
        mapOrigin.insert(strNode, strFound);
        return strFound;
    };
    // 同一节点同一种问题只报一次
    QSet<QString> setIssueKeys;
    // 20260930 ZJH P6h：fnSentence(主语) 给不带前缀的整句；面板那份 =「逐个检测：」+ 主语「本节点」，运行期那份 = 主语换持有者名
    const auto addIssue = [&](const QString& strNode, const QString& strKey, bool bError, InstanceIssueCode code,
                              const std::function<QString(const QString&)>& fnSentence, const QString& strSource) {
        const QString strDedup = strNode + QLatin1Char('\x1f') + strKey + QLatin1Char('\x1f') + QString::number(static_cast<int>(code))
                               + QLatin1Char('\x1f') + strSource;
        if (setIssueKeys.contains(strDedup)) return;
        setIssueKeys.insert(strDedup);
        const QString strText = QCoreApplication::translate("InstanceRegions", "逐个检测：%1").arg(fnSentence(thisNodeText()));   // 面板上看的
        out.vecIssues.push_back({strNode, strKey, bError, code, strText, strSource, fnSentence(quoted(strNode))});
    };
    // ---- 2) 每个源的区（不动点）----
    for (const QString& strS : lstSources) {
        const FlowNode* pS = flow.node(strS);
        InstanceRegion rg;
        rg.strSource = strS;
        const QVector<QPair<QString, QString>>& vecView = instanceViewFields(pS->strType);
        const auto isViewField = [&vecView](const QString& strField) {
            for (const auto& pr : vecView) if (pr.first == strField) return true;
            return false;
        };
        const QSet<QString> setDesc = reachFrom({strS}, mapSucc);   // S 的后代
        QSet<QString> setR;
        bool bChanged = true;
        while (bChanged) {
            bChanged = false;
            // (a) 跟随基准且发出者是 S 或区内节点；(b) 引用了区内节点，或引用了 S 的逐个字段 / 整节点（nodeA=S 读的就是 row / col / angle）
            for (const QString& strN : lstTopo) {
                if (strN == strS || setR.contains(strN) || !setDesc.contains(strN)) continue;
                const FlowNode* p = flow.node(strN);
                if (!p) continue;
                bool bQualifies = false;
                if (info.fnFollowsBase(*p)) {
                    const QString strOrigin = inputOrigin(strN);
                    if (strOrigin == strS || setR.contains(strOrigin)) bQualifies = true;
                }
                if (!bQualifies) {
                    for (const NodeRefHit& hit : mapRefs.value(strN)) {
                        if (setR.contains(hit.target.strNode)) { bQualifies = true; break; }
                        // 20261021 ZJH Q16a 评审 A-A1：整节点引用里有的槽读的其实是固定的**列表**字段（点集拟合的 pointsFrom 读 rows / cols）——
                        // 按那个字段算：直接读 S 的列表不是「读 S 的第 i 个」，不入区（入了会逐个跑 N 遍、出 N 份一样的拟合）；读区内节点照样入区
                        const QString strField = hit.target.strField.isEmpty() ? bareRefListField(p->strType, hit.strKey) : hit.target.strField;
                        if (hit.target.strNode == strS && (strField.isEmpty() || isViewField(strField))) { bQualifies = true; break; }
                    }
                }
                if (!bQualifies) continue;
                QString strWhy;
                if (!canRunPerInstance(*p, info, &strWhy)) {
                    // 跟着源 / 读区里的数据、却不能逐个跑：Cannot 类（与带跨次状态的预处理）报错；Consumer / Unknown 本就在外面用，不报
                    if (!strWhy.isEmpty()) {
                        addIssue(strN, QString(), true, InstanceIssueCode::CannotPerInstance,
                                 [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%3跟着%1逐个的结果，但不能逐个跑（%2）——放到逐个检测外面，或去掉它与%1的联系")
                                     .arg(quoted(strS), strWhy, strMe); }, strS);
                    }
                    continue;
                }
                setR.insert(strN);
                bChanged = true;
            }
            // 夹心（Ruling ⑤b-d）：x 不在区里，区能到 x、x 又能到区（按可达性，不按直接连线）——可逐个跑的吸进区，不能的报「夹在中间」
            if (!setR.isEmpty()) {
                const QStringList lstR(setR.cbegin(), setR.cend());
                const QSet<QString> setFromR = reachFrom(lstR, mapSucc);
                const QSet<QString> setToR = reachFrom(lstR, mapPred);
                for (const QString& strX : lstTopo) {
                    if (strX == strS || setR.contains(strX) || !setFromR.contains(strX) || !setToR.contains(strX)) continue;
                    const FlowNode* pX = flow.node(strX);
                    if (!pX) continue;
                    QString strWhy;
                    if (canRunPerInstance(*pX, info, &strWhy)) {
                        setR.insert(strX);
                        bChanged = true;
                        continue;
                    }
                    // 点名前后两个区内节点：前 = 拓扑序最后一个能到它的，后 = 拓扑序第一个它能到的
                    const QSet<QString> setXAnc = reachFrom({strX}, mapPred);
                    const QSet<QString> setXDesc = reachFrom({strX}, mapSucc);
                    QString strBefore, strAfter;
                    for (const QString& strM : lstTopo) {
                        if (!setR.contains(strM)) continue;
                        if (setXAnc.contains(strM)) strBefore = strM;                       // 覆盖：留下最后一个
                        if (strAfter.isEmpty() && setXDesc.contains(strM)) strAfter = strM;  // 第一个
                    }
                    addIssue(strX, QString(), true, InstanceIssueCode::Between,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%4不在逐个检测里，却接在逐个的%1后面、又连到逐个的%2前面，排不出先后（%3）——把%4挪到逐个检测后面（去掉它连往%2的那一路）")
                                 .arg(quoted(strBefore), quoted(strAfter), whyNotText(*pX, info), strMe); }, strS);
                }
            }
        }
        for (const QString& strN : lstTopo) {
            if (setR.contains(strN)) rg.lstMembers << strN;
        }
        out.vecRegions.push_back(rg);
    }
    // ---- 3) 跨区：嵌套、重叠 ----
    QHash<QString, QStringList> mapOwners;   // 节点 → 它进了哪些源的区
    for (const InstanceRegion& rg : out.vecRegions) {
        for (const QString& strM : rg.lstMembers) mapOwners[strM] << rg.strSource;
    }
    for (const InstanceRegion& rg : out.vecRegions) {
        for (const QString& strM : rg.lstMembers) {
            if (lstSources.contains(strM)) {
                const auto fnNested = [&](const QString& strMe) {
                    return QCoreApplication::translate("InstanceRegions", "%2也开了逐个检测，却在%1的逐个检测里——暂不支持逐个里再逐个，关掉其中一个的「逐个检测」")
                        .arg(quoted(rg.strSource), strMe);
                };
                addIssue(strM, QStringLiteral("perInstance"), true, InstanceIssueCode::Nested, fnNested, rg.strSource);
                addIssue(strM, QStringLiteral("perInstance"), true, InstanceIssueCode::Nested, fnNested, strM);   // 两个源都记一条，两个区都不展开
            }
        }
    }
    for (auto it = mapOwners.cbegin(); it != mapOwners.cend(); ++it) {
        if (it.value().size() < 2) continue;
        for (const QString& strOwner : it.value()) {
            addIssue(it.key(), QString(), true, InstanceIssueCode::Overlap,
                     [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%3同时跟着%1和%2逐个跑——一个节点只能跟一个逐个检测，只读其中一个的结果，或关掉另一个的「逐个检测」")
                         .arg(quoted(it.value().at(0)), quoted(it.value().at(1)), strMe); }, strOwner);
        }
    }
    // ---- 4) 区外的节点怎么读区里的东西 ----
    for (const InstanceRegion& rg : out.vecRegions) {
        const QSet<QString> setR(rg.lstMembers.cbegin(), rg.lstMembers.cend());
        const QString& strS = rg.strSource;
        const FlowNode* pS = flow.node(strS);
        const QVector<QPair<QString, QString>>& vecView = instanceViewFields(pS ? pS->strType : QString());
        const auto isViewField = [&vecView](const QString& strField) {
            for (const auto& pr : vecView) if (pr.first == strField) return true;
            return false;
        };
        const QSet<QString> setDesc = reachFrom({strS}, mapSucc);
        const QSet<QString> setToR = setR.isEmpty() ? QSet<QString>() : reachFrom(QStringList(setR.cbegin(), setR.cend()), mapPred);
        for (const QString& strX : lstTopo) {
            if (strX == strS || setR.contains(strX)) continue;
            const FlowNode* pX = flow.node(strX);
            if (!pX) continue;
            for (const NodeRefHit& hit : mapRefs.value(strX)) {
                const bool bReadsR = setR.contains(hit.target.strNode);
                const bool bReadsSView = hit.target.strNode == strS && !hit.target.strField.isEmpty() && isViewField(hit.target.strField);
                // 源与区之间的条件读源的逐个字段 / 区里的字段：条件不逐个判，会按第 1 个定整支（内核评审 M1）
                if (pX->strType == QLatin1String("Condition") && setDesc.contains(strX) && setToR.contains(strX) && (bReadsR || bReadsSView)) {
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::GateReadsSource,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读「%1.%2」，但%4（条件）在%3与逐个检测之间、不逐个判，会按第 1 个定整支——把分流放到逐个检测外面，或改读与个无关的值")
                                 .arg(hit.target.strNode, hit.target.strField, quoted(strS), strMe); }, strS);
                    continue;
                }
                if (!bReadsR) continue;
                if (hit.strKey == QLatin1String("imageFrom") || hit.target.strField == QLatin1String("image")) {
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::ImageOut,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读「%1.image」，而%2在逐个检测里、每个出一张图，外面拿不到——从%2连一根线到%3，它就会跟着逐个跑")
                                 .arg(hit.target.strNode, quoted(hit.target.strNode), strMe); }, strS);
                } else if (pX->strType == QLatin1String("PlcWrite") || pX->strType == QLatin1String("SendResult")) {
                    const QString strWhat = hit.target.strField.isEmpty() ? hit.target.strNode : hit.target.strNode + QLatin1Char('.') + hit.target.strField;
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::OutputReads,
                             [&](const QString&) { return QCoreApplication::translate("InstanceRegions", "读「%1」，它在逐个检测里、每个一个值；对外只发工位总结论——改读「判定.ok」或判定的规则值")
                                 .arg(strWhat); }, strS);
                } else if (hit.format == NodeRefFormat::BareName && !reachFrom({hit.target.strNode}, mapSucc).contains(strX)) {
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::NotDownstream,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读%1，但%2不在%1后面（没有线从%1连过来），跑的时候%1还没逐个跑完——从%1连一根线到%2")
                                 .arg(quoted(hit.target.strNode), strMe); }, strS);
                }
            }
        }
        // 提醒（挂在源 / 区内节点上）
        if (pS) {
            if (rg.lstMembers.isEmpty()) {
                addIssue(strS, QStringLiteral("perInstance"), false, InstanceIssueCode::EmptyRegion,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "开了「逐个检测」，但后面没有节点跟着它的位置量——卡尺、找圆接在它后面就会逐个跑；二级匹配要把「搜索范围」改成「指定区域」"); },
                         strS);
            }
            const QString strNum = info.fnParam(*pS, QStringLiteral("numMatches")).trimmed();
            if (strNum == QLatin1String("1")) {
                addIssue(strS, QStringLiteral("numMatches"), false, InstanceIssueCode::SingleMatch,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "查找个数是 1，最多只跑一个——料盘上几个就填几个"); }, strS);
            } else if (strNum == QLatin1String("0")) {
                addIssue(strS, QStringLiteral("numMatches"), false, InstanceIssueCode::FindAll,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "查找个数 0 = 找全部，节拍与记录量随个数增加——知道上限就填上"); }, strS);
            }
            if (pS->strType == QLatin1String("ShapeMatch") && info.fnParam(*pS, QStringLiteral("sortBy")).trimmed() == QLatin1String("score")) {
                addIssue(strS, QStringLiteral("sortBy"), false, InstanceIssueCode::SortByScore,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "编号按「结果顺序」排；现在按分数排，同一个位置每件的编号会变——要编号对得上位置，改成按行或按列"); }, strS);
            }
        }
        for (const QString& strM : rg.lstMembers) {
            const FlowNode* pM = flow.node(strM);
            if (!pM || pM->strType != QLatin1String("Fixture")) continue;
            const double dShift = info.fnParam(*pM, QStringLiteral("shiftMax")).toDouble();
            const double dRot = info.fnParam(*pM, QStringLiteral("rotTol")).toDouble();
            if (dShift < 1e9 || dRot < 1e9) {
                addIssue(strM, dShift < 1e9 ? QStringLiteral("shiftMax") : QStringLiteral("rotTol"), false, InstanceIssueCode::FixtureLimits,
                         [](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%1的偏移 / 旋转上限相对一个示教位姿，逐个时从 #2 起会超限——在逐个检测里去掉上限，或把位置修正放到外面").arg(strMe); },
                         strS);
            }
        }
    }
    // ---- 5) 错误 → 区不合法（Ruling ⑤b-c：运行期不展开，源节点报第一条错误）----
    const auto refreshValidity = [&out]() {
        for (InstanceRegion& rg : out.vecRegions) {
            for (const InstanceIssue& is : out.vecIssues) {
                if (!is.bError || is.strSource != rg.strSource) continue;
                if (rg.bValid) {
                    rg.bValid = false;
                    // 运行期由源节点报，读的人不在持有者的面板里：不带「逐个检测：」前缀、主语是持有者名。
                    // 20260930 ZJH P6h：取产生处拼好的那份（原来按中文原文去前缀、替换「本节点」，界面换成英文就截不到）
                    rg.strFirstError = is.strRuntimeText;
                }
                break;
            }
        }
    };
    refreshValidity();
    // ---- 6) 执行顺序：合法区收缩成一点再拓扑排序；成环 → 涉及的区记错、重来 ----
    for (int nGuard = 0; nGuard <= out.vecRegions.size(); ++nGuard) {
        QHash<QString, QString> mapSuper;   // 节点 → 收缩后的点（合法区的成员 → 源名加前缀；其余 → 自己）
        QHash<QString, int> mapKey;         // 点 → 出队键（成员在原拓扑序里的最小下标，扰动最小）
        for (const QString& strName : lstTopo) {
            mapSuper.insert(strName, strName);
            mapKey.insert(strName, mapIdx.value(strName));
        }
        for (const InstanceRegion& rg : out.vecRegions) {
            if (!rg.bValid || rg.lstMembers.isEmpty()) continue;
            const QString strSuper = QStringLiteral("\x1e") + rg.strSource;   // 不会与节点名撞的前缀
            int nMin = INT_MAX;
            for (const QString& strM : rg.lstMembers) {
                mapSuper.insert(strM, strSuper);
                nMin = std::min(nMin, mapIdx.value(strM));
                mapKey.remove(strM);
            }
            mapKey.insert(strSuper, nMin);
        }
        QHash<QString, QSet<QString>> mapCSucc;   // 收缩图（去重边）
        QHash<QString, int> mapIndeg;
        for (auto it = mapKey.cbegin(); it != mapKey.cend(); ++it) mapIndeg.insert(it.key(), 0);
        for (auto it = mapSucc.cbegin(); it != mapSucc.cend(); ++it) {
            const QString strU = mapSuper.value(it.key());
            for (const QString& strTo : it.value()) {
                const QString strV = mapSuper.value(strTo);
                if (strU == strV || mapCSucc[strU].contains(strV)) continue;
                mapCSucc[strU].insert(strV);
                ++mapIndeg[strV];
            }
        }
        std::map<int, QString> mapReady;   // 出队键 → 点（有序）
        for (auto it = mapIndeg.cbegin(); it != mapIndeg.cend(); ++it) {
            if (it.value() == 0) mapReady.emplace(mapKey.value(it.key()), it.key());
        }
        QStringList lstContracted;
        while (!mapReady.empty()) {
            const QString strV = mapReady.begin()->second;
            mapReady.erase(mapReady.begin());
            lstContracted << strV;
            for (const QString& strW : mapCSucc.value(strV)) {
                if (--mapIndeg[strW] == 0) mapReady.emplace(mapKey.value(strW), strW);
            }
        }
        if (lstContracted.size() == mapIndeg.size()) {   // 无环：展开
            QHash<QString, QStringList> mapMembers;
            for (const InstanceRegion& rg : out.vecRegions) {
                if (rg.bValid && !rg.lstMembers.isEmpty()) mapMembers.insert(QStringLiteral("\x1e") + rg.strSource, rg.lstMembers);
            }
            for (const QString& strV : lstContracted) {
                const auto itM = mapMembers.constFind(strV);
                if (itM != mapMembers.cend()) out.lstOrder << itM.value();
                else out.lstOrder << strV;
            }
            break;
        }
        // 成环：还没出队的收缩点里，凡是区的都记「多区成环」并改为不合法，再排一次（每轮至少少一个合法区，必收敛）
        QStringList lstCycleSources;
        for (auto it = mapIndeg.cbegin(); it != mapIndeg.cend(); ++it) {
            if (it.value() > 0 && it.key().startsWith(QLatin1Char('\x1e'))) lstCycleSources << it.key().mid(1);
        }
        if (lstCycleSources.isEmpty()) {   // 原图本身成环（validate 会报）：退回传入的拓扑序
            out.lstOrder = lstTopo;
            break;
        }
        for (const QString& strSrc : lstCycleSources) {
            QStringList lstOthers = lstCycleSources;
            lstOthers.removeAll(strSrc);
            addIssue(strSrc, QStringLiteral("perInstance"), true, InstanceIssueCode::MultiCycle,
                     [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%2与%1的逐个检测互相接在对方中间，排不出先后——理顺连线，让一个整体排在另一个前面")
                         .arg(lstOthers.isEmpty() ? QCoreApplication::translate("InstanceRegions", "别的") : quoted(lstOthers.first()), strMe); }, strSrc);
        }
        refreshValidity();
    }
    if (out.lstOrder.isEmpty()) out.lstOrder = lstTopo;   // 兜底（守卫轮数用完——不会发生）
    // ---- 7) 合法区的成员表 ----
    for (const InstanceRegion& rg : out.vecRegions) {
        if (!rg.bValid) continue;
        for (const QString& strM : rg.lstMembers) out.mapRegionOf.insert(strM, rg.strSource);
    }
    return out;
}

}   // namespace quartz::vision
