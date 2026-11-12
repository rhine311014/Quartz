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
    // 20261031 ZJH 类型名到逐个分类的登记表，首次调用时建好、之后只读
    static const QHash<QString, PerInstanceClass> s_map = [] {
        QHash<QString, PerInstanceClass> m;  // 20261031 ZJH 正在建的表
        // 可以逐个跑：测量、定位、图像处理——无跨次状态、判据不依赖单一参考（R10）
        for (const char* sz : {"BarCode", "Binarize", "Blob", "Caliper", "CaliperArray", "ColorExtract", "ContourDefect", "DataCode",
                               "Deblur", "EdgeImage", "FindCircle", "FindCorner", "FindEllipse", "FindRect", "FitLine",   // 20261103 ZJH 位置修正随算子删掉
                               "GeoCalc", "Gray", "ImageMath", "ImageQuality", "ImageTransform", "Ocr", "PixelToPhysical",
                               "Preprocess", "Rectify", "ScratchLines", "SurfaceTexture", "Template",
                               "ShapeMatch", "NccMatch", "DeformableMatch"}) {   // 三个匹配：不开逐个检测时作二级精定位（开了 = 嵌套，另报错）
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Eligible);       // 20261031 ZJH 登记为可逐个跑
        }
        // 在外面用区的结果（汇总、分流、对外发送、取图）：不逐个跑、也不报错
        for (const char* sz : {"Judge", "Calc", "Condition", "PlcRead", "PlcWrite", "SendResult", "ImageSource"}) {   // 20260929 ZJH P5b：计算同判定
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Consumer);  // 20261031 ZJH 登记为在外面用结果
        }
        // 不能逐个跑：差分比对按基准摆正后整幅比单一参考（区内 N−1 个必假 NG，数据评审 M7）；景深融合 / 光度立体要多张图
        for (const char* sz : {"VariationCompare", "DepthOfFieldFusion", "PhotometricStereo"}) {
            m.insert(QString::fromLatin1(sz), PerInstanceClass::Cannot);          // 20261031 ZJH 登记为不能逐个跑
        }
        m.insert(QStringLiteral("MarkPick"), PerInstanceClass::Consumer);   // 20261109 ZJH 对位 Mark 取数：读上游的点与角度，不逐个跑
        m.insert(QStringLiteral("ColorRecognize"), PerInstanceClass::Eligible);   // 20261021 ZJH scripts/new_tool.ps1 登记：颜色识别
        m.insert(QStringLiteral("DataHistory"), PerInstanceClass::Consumer);   // 20261021 ZJH scripts/new_tool.ps1 登记：数据历史
        m.insert(QStringLiteral("FitPoints"), PerInstanceClass::Eligible);   // 20261021 ZJH scripts/new_tool.ps1 登记：点集拟合
        m.insert(QStringLiteral("TrendEdge"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：趋势边缘
        m.insert(QStringLiteral("DlSegment"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分割
        m.insert(QStringLiteral("DlAnomaly"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习异常检测
        m.insert(QStringLiteral("DlClassify"), PerInstanceClass::Eligible);   // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分类
        return m;  // 20261031 ZJH 交出建好的表
    }();
    return s_map;  // 20261031 ZJH 返回登记表
}

// 20261031 ZJH 参数有效值的文字是不是「真」
bool isTrueText(const QString& str) {
    const QString s = str.trimmed().toLower();                      // 20261031 ZJH 去空白、转小写后再比
    return s == QLatin1String("true") || s == QLatin1String("1");   // Bool 参数的有效值文字形式（QVariant(bool).toString()）
}

// 不能逐个跑的原因（给错误文案用；任何非 Eligible 都给一句）
QString whyNotText(const FlowNode& node, const InstanceTypeInfo& info) {
    switch (perInstanceClassOf(node.strType)) {  // 20261031 ZJH 按类型的逐个分类给原因
    case PerInstanceClass::Eligible:             // 20261031 ZJH 可逐个跑的类型
        // 20260928 ZJH 可逐个跑的类型里只有预处理带条件：帧平均 ≥ 2 有跨次状态
        if (node.strType == QLatin1String("Preprocess") && info.fnParam(node, QStringLiteral("frameAvg")).toInt() >= 2)
            return QCoreApplication::translate("InstanceRegions", "帧平均要攒多帧，逐个会把 N 个当成 N 帧");
        return QString();  // 20261031 ZJH 可逐个跑：没有原因
    case PerInstanceClass::Consumer:  // 20261031 ZJH 在外面用结果的类型
        return QCoreApplication::translate("InstanceRegions", "判定、条件、通信、图像源不逐个跑，它们在逐个检测外面用结果");  // 20261031 ZJH 说明它们本就在外面用
    case PerInstanceClass::Cannot:    // 20261031 ZJH 不能逐个跑的类型
        // 20261031 ZJH 差分比对：比单一参考，逐个时会误判
        if (node.strType == QLatin1String("VariationCompare")) return QCoreApplication::translate("InstanceRegions", "它整幅图比单一参考，逐个时其余的都会判 NG");
        return QCoreApplication::translate("InstanceRegions", "它要多张图");  // 20261031 ZJH 其余（景深融合、光度立体）：要多张图
    case PerInstanceClass::Unknown:   // 20261031 ZJH 没登记的类型
        break;
    }
    return QCoreApplication::translate("InstanceRegions", "这种节点没登记能不能逐个跑");  // 20261031 ZJH 没登记：说明这种节点没登记
}

// 从 seeds 出发沿连线（正向 / 反向）可达的节点（不含 seeds 自己，除非经环回到——DAG 上不会）
QSet<QString> reachFrom(const QStringList& lstSeeds, const QHash<QString, QStringList>& mapAdj) {
    QSet<QString> setSeen;  // 20261031 ZJH 走到过的节点
    QStringList lstStack = lstSeeds;  // 20261031 ZJH 待展开的节点栈，从起点出发
    while (!lstStack.isEmpty()) {     // 20261031 ZJH 深度优先，直到栈空
        const QString strCur = lstStack.takeLast();  // 20261031 ZJH 弹出一个点
        for (const QString& strNext : mapAdj.value(strCur)) {  // 20261031 ZJH 沿邻接表找它的邻居
            if (setSeen.contains(strNext)) continue;           // 20261031 ZJH 走过的不再走
            setSeen.insert(strNext);                 // 20261031 ZJH 记为走过
            lstStack << strNext;                     // 20261031 ZJH 压栈继续展开
        }
    }
    return setSeen;  // 20261031 ZJH 返回可达的节点集合
}

QString quoted(const QString& str) { return QCoreApplication::translate("InstanceRegions", "『%1』").arg(str); }  // 20261031 ZJH 给节点名套上『』引号（可翻译），用在问题句子里

// 20260930 ZJH P6h：问题句子的主语——面板上持有者自称「本节点」，运行期由源节点报时换成持有者名（quoted）。
// 句子把主语留作占位符、两种说法各拼一次；原来运行期那份是拿面板那份按中文原文去前缀、替换「本节点」，界面换成英文就截不到
QString thisNodeText() { return QCoreApplication::translate("InstanceRegions", "本节点"); }

// 20261021 ZJH Q16a 评审 A-A1：整节点引用（BareName）的槽里，哪些实际读的是固定的列表字段——区成员判定按这个字段算（空 = 真读整节点）。
// 目前只有点集拟合的 pointsFrom（读 <节点>.rows / cols，同轴等长，取 rows 代表）
QString bareRefListField(const QString& strType, const QString& strKey) {
    if (strType == QLatin1String("FitPoints") && strKey == QLatin1String("pointsFrom")) return QStringLiteral("rows");  // 20261031 ZJH 点集拟合的点来源槽读的是行坐标列表
    return QString();  // 20261031 ZJH 其余槽：真读整节点
}

}   // namespace

// 20261031 ZJH 按源名找它的区，没有返回空指针
const InstanceRegion* InstanceRegions::regionOf(const QString& strSource) const {
    for (const InstanceRegion& r : vecRegions) {  // 20261031 ZJH 逐个区找
        if (r.strSource == strSource) return &r;  // 20261031 ZJH 找到：返回这个区
    }
    return nullptr;  // 20261031 ZJH 没有这个源的区
}

// 20261031 ZJH 是不是能找到多个的匹配源（三种匹配之一）
bool isInstanceSourceType(const QString& strType) {
    return strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch");  // 20261031 ZJH 形状、灰度、形变匹配三种
}

// 20261031 ZJH 查一个类型的逐个分类
PerInstanceClass perInstanceClassOf(const QString& strType) {
    return classTable().value(strType, PerInstanceClass::Unknown);   // 没登记 = 不逐个跑（正向登记）
}

// 20261031 ZJH 这个节点此刻能不能逐个跑，不能时回写原因
bool canRunPerInstance(const FlowNode& node, const InstanceTypeInfo& info, QString* pstrWhy) {
    const PerInstanceClass cls = perInstanceClassOf(node.strType);  // 20261031 ZJH 节点类型的逐个分类
    QString strWhy = whyNotText(node, info);                        // 20261031 ZJH 不能逐个跑的原因，能跑时为空
    const bool bCan = cls == PerInstanceClass::Eligible && strWhy.isEmpty();  // 20261031 ZJH 登记为可逐个跑且没有附加条件挡住
    // Consumer / Unknown 本就在外面用（或没登记），不算「本该逐个却不能」——不回写原因，调用方据此不报「不能逐个跑」
    if (pstrWhy) *pstrWhy = (cls == PerInstanceClass::Consumer || cls == PerInstanceClass::Unknown) ? QString() : strWhy;
    return bCan;  // 20261031 ZJH 返回能不能逐个跑
}

// 20261031 ZJH 源类型的第 i 个视图字段表：单值字段名对应逐个列表字段名
const QVector<QPair<QString, QString>>& instanceViewFields(const QString& strType) {
    // 20260928 ZJH R5：标量 ← 逐个列表。形状匹配补了 clutterScores、形变补了 angles（⑤b P1）；base ← bases 由引擎另行换成坐标系
    static const QVector<QPair<QString, QString>> s_shape = {
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},  // 20261031 ZJH 行、列
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("scaleRow"), QStringLiteral("scaleRows")}, {QStringLiteral("scaleCol"), QStringLiteral("scaleCols")},
        {QStringLiteral("templateName"), QStringLiteral("templateNames")}, {QStringLiteral("clutterScore"), QStringLiteral("clutterScores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_ncc = {  // 20261031 ZJH 灰度匹配的视图字段
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},  // 20261031 ZJH 行、列
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_deform = {  // 20261031 ZJH 形变匹配的视图字段
        {QStringLiteral("row"), QStringLiteral("rows")}, {QStringLiteral("col"), QStringLiteral("cols")},  // 20261031 ZJH 行、列
        {QStringLiteral("angle"), QStringLiteral("angles")}, {QStringLiteral("score"), QStringLiteral("scores")},
        {QStringLiteral("base"), QStringLiteral("bases")},
    };
    static const QVector<QPair<QString, QString>> s_none;  // 20261031 ZJH 其余类型：空表
    if (strType == QLatin1String("ShapeMatch")) return s_shape;  // 20261031 ZJH 形状匹配
    if (strType == QLatin1String("NccMatch")) return s_ncc;      // 20261031 ZJH 灰度匹配
    if (strType == QLatin1String("DeformableMatch")) return s_deform;  // 20261031 ZJH 形变匹配
    return s_none;  // 20261031 ZJH 不是匹配源：空表
}

// 20261031 ZJH 源的节点级字段（与第几个无关），视图不改它们
const QStringList& instanceNodeLevelFields() {
    // 20260928 ZJH 与个无关：个数 / 找没找到 / 节点结论 / 检查项 / 叠加；形变的 hom（只有第 1 个的 9 个数）在视图里写空（区内没有读 hom 的算子）
    // 20260928 ZJH ⑤b P5b：固定穴位的各穴有料（cavityFilled，instance 轴但没有「这一个的」标量）、有料穴数、穴位外——整件的事，视图不改
    static const QStringList s_lst = {QStringLiteral("count"), QStringLiteral("found"), QStringLiteral("ok"), QStringLiteral("items"),
                                      QStringLiteral("overlay"), QStringLiteral("hom"), QStringLiteral("cavityFilled"),
                                      QStringLiteral("filled"), QStringLiteral("outside")};
    return s_lst;  // 20261031 ZJH 返回固定的字段名表
}

// 20261031 ZJH 按读者看目标的输出字段：跨区读时单值字段改成逐个列表，并多一个逐个结论
QVector<abi::FieldDesc> readerFieldsOf(const InstanceRegions& regions, const QString& strReader, const QString& strTarget,
                                       const QVector<abi::FieldDesc>& vecDeclared) {
    const QString strTargetRegion = regions.mapRegionOf.value(strTarget);   // 目标所在的合法区（按源名）；不在区里为空
    if (strTargetRegion.isEmpty() || regions.mapRegionOf.value(strReader) == strTargetRegion) return vecDeclared;   // 同区 / 目标不在区里：原声明
    QVector<abi::FieldDesc> vecOut;  // 20261031 ZJH 改写后的字段声明
    vecOut.reserve(vecDeclared.size() + 1);  // 20261031 ZJH 多留一个给逐个结论
    for (const abi::FieldDesc& fd : vecDeclared) {  // 20261031 ZJH 逐个原声明字段
        abi::FieldDesc view = fd;                   // 20261031 ZJH 拷一份再改
        // 保留字段保持单值（ok 是全部个的与，Ruling ⑤b-h）；图 / 坐标系不写回（外面读是错误，区的体检报）；本来就是列表的首尾相接、仍是列表
        const bool bReserved = fd.strName == QLatin1String(abi::kFieldOk) || fd.strName == QLatin1String(abi::kFieldSkipped)
                            || fd.strName == QLatin1String(abi::kFieldBranch) || fd.strName == QLatin1String("sourceText");
        if (!bReserved && !fd.bMultiRow && fd.nType != QMetaType::UnknownType) {  // 20261031 ZJH 非保留、单值、类型已知：改成逐个列表
            view.bMultiRow = true;                     // 20261031 ZJH 改为多值
            view.nElemType = fd.nType;                 // 元素类型取原声明
            view.nType = QMetaType::QVariantList;      // 20261031 ZJH 整体类型是列表
            view.strAxis = QStringLiteral("each");     // 独立轴名，不与区内二级匹配自己的 instance 轴混（R7）
            view.strDisplay = fd.strDisplay + QStringLiteral("（逐个）");  // 20261031 ZJH 显示名加「（逐个）」
        }
        vecOut << view;   // 20261031 ZJH 收进结果
    }
    abi::FieldDesc oks;   // 逐个的结论（Ruling ⑤b-h：ok 保持单值，逐个的另放这里）
    oks.strName = QStringLiteral("oks");  // 20261031 ZJH 字段名
    oks.strDisplay = QStringLiteral("通过（逐个）");  // 20261031 ZJH 显示名
    oks.nType = QMetaType::QVariantList;        // 20261031 ZJH 整体类型是列表
    oks.bMultiRow = true;                       // 20261031 ZJH 多值
    oks.nElemType = QMetaType::Bool;            // 20261031 ZJH 元素是布尔
    oks.strAxis = QStringLiteral("each");       // 20261031 ZJH 与上面同一条逐个轴
    vecOut << oks;  // 20261031 ZJH 收进结果
    return vecOut;  // 20261031 ZJH 返回读者看到的字段声明
}

namespace {
// 20260928 ZJH ⑤b P6：cavities 的 JSON 解成（行, 列）——有 r / c 的才认（与算子 CavityAssign::parseCavities 同口径）
QVector<QPointF> cavityPointsOf(const QString& strJson) {
    QVector<QPointF> vec;   // x = 行、y = 列（只在本文件内部这么用）
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();  // 20261031 ZJH 解析整段 JSON 数组
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 逐个元素
        const QJsonObject o = v.toObject();  // 20261031 ZJH 一个穴位对象
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;  // 20261031 ZJH 缺行或缺列：不认
        vec << QPointF(o.value(QStringLiteral("r")).toDouble(), o.value(QStringLiteral("c")).toDouble());  // 20261031 ZJH 收下这个穴位的行列
    }
    return vec;  // 20261031 ZJH 返回解析出的穴位点
}
}   // namespace

// 20261031 ZJH 示教了几个穴：有行列的元素个数
int cavityCountOf(const QString& strJson) {
    return static_cast<int>(cavityPointsOf(strJson).size());  // 20261031 ZJH 穴位点的个数
}

namespace {
// 20261112 ZJH 走查三：穴位指纹的三代算法。Legacy = 10-29 之前；V1 = 10-29 起（整串 templates 参数进指纹——名字、启停、单模板 / 清单写法都在里面，
// 所以单模板加第二份 / 改名 / 启停之后已示教的穴位被误报「模型改过」）；V2 = 现行（形状匹配只算每份模板的参考图、模型区、原点，见 shapeLocatingLines）
enum class FpAlgo { Legacy, V1, V2 };

// 20261112 ZJH 一个键的有效值：写了取写的、没写取规格缺省（与 effectiveRefValue 同口径；没给注册表时没写的键是无效值）
QVariant effectiveVariantOf(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry) {
    QVariant var;   // 20261112 ZJH 有效值
    if (params.contains(strKey)) {   // 20261029 ZJH 写了：取写的
        var = params.value(strKey);  // 20261031 ZJH 显式写了：取写的值
    } else if (pRegistry) {          // 20261029 ZJH 没写：规格缺省（与算子缺键时的回退同一口径）
        // 20261029 ZJH 逐个规格找这个键
        for (const abi::ParamSpec& spec : pRegistry->paramSpecs(strType)) {
            if (spec.strKey == strKey) { var = spec.varDefault; break; }   // 20261029 ZJH 找到：取缺省
        }
    }
    return var;   // 20261112 ZJH 交回有效值
}

// 20261112 ZJH 走查三：模型框的规整写法（与模板清单、平键两种存法无关）——五键（rect2）与老四键各写各的形态，数一律按 17 位有效数字写（10 与 10.0 同字）。
// 键不齐的缺键按 0（同 abi::modelBoxOf 的口径；本文件不引 HALCON 头，所以不直接调它）
QString canonicalRoiText(const QVariantMap& roi) {
    const auto fnNum = [&roi](const char* szKey) { return QString::number(roi.value(QLatin1String(szKey)).toDouble(), 'g', 17); };   // 20261112 ZJH 一个键的数字文字
    const bool bRect2 = roi.contains(QStringLiteral("row")) && roi.contains(QStringLiteral("col")) && roi.contains(QStringLiteral("phi"))
                        && roi.contains(QStringLiteral("len1")) && roi.contains(QStringLiteral("len2"));   // 20261112 ZJH 五键齐：旋转框
    if (bRect2) return QStringLiteral("rect2:") + fnNum("row") + QLatin1Char(',') + fnNum("col") + QLatin1Char(',') + fnNum("phi") + QLatin1Char(',') + fnNum("len1") + QLatin1Char(',') + fnNum("len2");
    return QStringLiteral("rect1:") + fnNum("r1") + QLatin1Char(',') + fnNum("c1") + QLatin1Char(',') + fnNum("r2") + QLatin1Char(',') + fnNum("c2");   // 20261112 ZJH 老四键
}

// 20261112 ZJH 走查三：形状匹配「决定件位置的内容」按模板逐份写成行——每份 = 参考图 + 模型框 + 原点，**不含**名字、启停；
// 没训练的份（没有参考图）不参与（单模板加一份停用的空模板不该改指纹）。清单为空 = 单模板：节点自己的平键就是第 0 份（与「只有第 0 份且内容相同的清单」同一个结果）。
// 原点分两种、不混：这一份自己设了原点（参考图上的绝对位置）写 abs，没设的用节点级偏移（相对训练域重心的量，originRow / originCol）写 off
QStringList shapeLocatingLines(const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    const QString strType = QStringLiteral("ShapeMatch");   // 20261112 ZJH 取有效值要按的类型
    const auto fnEff = [&](const char* szKey) { return effectiveVariantOf(strType, params, QLatin1String(szKey), pRegistry); };   // 20261112 ZJH 有效值
    const QString strOffset = QStringLiteral("off:") + fnEff("originRow").toString() + QLatin1Char(',') + fnEff("originCol").toString();   // 20261112 ZJH 节点级原点偏移
    QStringList lstLines;   // 20261112 ZJH 交回的行
    const QString strTemplates = fnEff("templates").toString().trimmed();   // 20261112 ZJH 多模板清单原文（空 = 单模板）
    bool bList = false;     // 20261112 ZJH 清单里有至少一份
    if (!strTemplates.isEmpty()) {
        QJsonParseError err{};   // 20261112 ZJH 解析错误
        const QJsonDocument doc = QJsonDocument::fromJson(strTemplates.toUtf8(), &err);   // 20261112 ZJH 解析清单
        if (err.error != QJsonParseError::NoError || !doc.isArray()) {   // 20261112 ZJH 坏清单（手敲坏了）：读不出内容，退回整串原文（至少「清单变了」查得出）
            lstLines << QStringLiteral("templatesRaw=") + strTemplates;
            return lstLines;
        }
        for (const QJsonValue& v : doc.array()) {   // 20261112 ZJH 逐份
            bList = true;                           // 20261112 ZJH 清单非空
            const QJsonObject o = v.toObject();     // 20261112 ZJH 这一份
            const QString strRef = o.value(QStringLiteral("refImage")).toString();   // 20261112 ZJH 参考图
            if (strRef.isEmpty()) continue;         // 20261112 ZJH 没训练的份：不参与
            const QString strOrigin = o.contains(QStringLiteral("origin"))
                                          ? QStringLiteral("abs:") + QString::number(o.value(QStringLiteral("origin")).toObject().value(QStringLiteral("row")).toDouble(), 'g', 17) + QLatin1Char(',')
                                                + QString::number(o.value(QStringLiteral("origin")).toObject().value(QStringLiteral("col")).toDouble(), 'g', 17)
                                          : strOffset;   // 20261112 ZJH 这一份自己的原点，没设用节点级偏移
            lstLines << QStringLiteral("slot=") + strRef + QLatin1Char('|') + canonicalRoiText(o.value(QStringLiteral("modelRoi")).toObject().toVariantMap()) + QLatin1Char('|') + strOrigin;
        }
    }
    if (!bList) {   // 20261112 ZJH 单模板（或空数组）：平键就是唯一的一份
        const QString strRef = fnEff("refImage").toString();   // 20261112 ZJH 平键的参考图
        if (!strRef.isEmpty()) lstLines << QStringLiteral("slot=") + strRef + QLatin1Char('|') + canonicalRoiText(fnEff("modelRoi").toMap()) + QLatin1Char('|') + strOffset;
    }
    return lstLines;   // 20261112 ZJH 交回
}

// 20261029 ZJH 全仓审核 A2-8：指纹里一个键的取值文字。Legacy = 10-29 之前的算法（一律 effectiveRefValue 的 toString）——
// 它对 QVariantMap / QVariantList 得空串，模型区域（P::Roi）那一段恒为「modelRoi=」；只留着认老指纹（见 cavityFingerprintMatches）。
// 新算法：有效值（写了取写的、没写取规格缺省，与 effectiveRefValue 同口径）是复合值时转紧凑 JSON（对象按键名排序，键序稳定；
// 整数与小数同值写法相同——方案 JSON 往返后 10 变 10.0 不算改过）；标量照旧 toString，与老算法逐字相同
QString fingerprintValueText(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry, bool bLegacy) {
    if (bLegacy) return effectiveRefValue(strType, params, strKey, pRegistry);   // 20261029 ZJH 老算法：原样
    const QVariant var = effectiveVariantOf(strType, params, strKey, pRegistry);   // 20261029 ZJH 有效值
    const int nType = var.typeId();   // 20261029 ZJH 按实际装的类型分
    // 20261029 ZJH 复合值（模型区域、多边形……）：紧凑 JSON；QJsonDocument 的对象按键名排序输出
    if (nType == QMetaType::QVariantMap || nType == QMetaType::QVariantList || nType == QMetaType::QVariantHash) {
        return QString::fromUtf8(QJsonDocument::fromVariant(var).toJson(QJsonDocument::Compact));   // 20261029 ZJH 序列化后的文字
    }
    return var.toString();   // 20261029 ZJH 标量：与老算法（effectiveRefValue）同一个文字
}

// 20261029 ZJH 全仓审核 A2-8：指纹本体（三代算法共用，只差取值文字与形状匹配那一段）
QString cavityFingerprintOf(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry, FpAlgo eAlgo) {
    const bool bLegacy = eAlgo == FpAlgo::Legacy;   // 20261112 ZJH 取值文字是不是老写法
    // 20261112 ZJH 走查三：形状匹配的 V2 另走「按模板逐份」的写法（模型来源、重训计数照旧；参考图 / 模型框 / 原点 / 模板列表由 shapeLocatingLines 规整）
    const bool bShapeV2 = eAlgo == FpAlgo::V2 && strType == QLatin1String("ShapeMatch");
    // 20261031 ZJH 决定件位置的公共建模键
    QStringList lstKeys = bShapeV2 ? QStringList{QStringLiteral("modelFile"), QStringLiteral("trainRequest")}   // 20261112 ZJH V2：平键的参考图 / 模型框由逐份那一段管
                                   : QStringList{QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("trainRequest")};
    // 20261031 ZJH 形状匹配另加模板列表与原点偏移（V2 不加：它们已规整进逐份那一段）
    if (strType == QLatin1String("ShapeMatch")) { if (!bShapeV2) lstKeys << QStringLiteral("templates") << QStringLiteral("originRow") << QStringLiteral("originCol"); }
    else if (strType == QLatin1String("DeformableMatch")) lstKeys << QStringLiteral("mode");  // 20261031 ZJH 形变匹配另加模式
    else if (strType != QLatin1String("NccMatch")) return QString();   // 不是三个匹配：没有穴位
    QStringList lstVals;   // 键 = 有效值（规格缺省补齐），按上面的固定顺序
    // 20261029 ZJH 全仓审核 A2-8：取值改走 fingerprintValueText（复合值序列化；老算法照旧）
    for (const QString& strKey : lstKeys) lstVals << strKey + QLatin1Char('=') + fingerprintValueText(strType, params, strKey, pRegistry, bLegacy);
    if (bShapeV2) lstVals << shapeLocatingLines(params, pRegistry);   // 20261112 ZJH 走查三：每份模板的参考图 / 模型框 / 原点（不含名字、启停）
    // 摘要只为「同不同」，不是安全边界：MD5 取前 16 位，短到能躺在参数里给人看
    return QString::fromLatin1(QCryptographicHash::hash(lstVals.join(QLatin1Char('\x1f')).toUtf8(), QCryptographicHash::Md5).toHex().left(16));
}
}   // namespace

// 20261031 ZJH 按新算法算模型指纹
QString cavityModelFingerprint(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    return cavityFingerprintOf(strType, params, pRegistry, FpAlgo::V2);   // 20261112 ZJH 走查三：现行算法（形状匹配只算每份模板的参考图 / 模型框 / 原点）
}

// 20261031 ZJH 存的指纹与现值对不对得上
bool cavityFingerprintMatches(const QString& strStored, const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    if (strStored == cavityModelFingerprint(strType, params, pRegistry)) return true;   // 20261029 ZJH 新算法对得上：没过期
    // 20261112 ZJH 走查三：10-29 起存的（V1：整串 templates 进指纹）对得上 = 示教之后什么都没变（连名字、启停都没动），不算过期；装载时会换成现行算法的
    if (strStored == cavityFingerprintOf(strType, params, pRegistry, FpAlgo::V1)) return true;
    // 20261029 ZJH 老算法（10-29 之前示教时存的）对得上：除模型区域外都没变——模型区域那一段老指纹里本来就是空的，查不了，
    // 不当过期（否则升级后已示教的穴位一次性全部报「模型改过」）。装载时 upgradeLegacyCavityFingerprints 会把它换成新算法的
    return strStored == cavityFingerprintOf(strType, params, pRegistry, FpAlgo::Legacy);
}

// 20261031 ZJH 把老算法存的穴位指纹换成新算法的，返回换了几个
int upgradeLegacyCavityFingerprints(Flow& flow, const ToolRegistry* pRegistry) {
    int nUpgraded = 0;   // 20261029 ZJH 换了几个
    // 20261029 ZJH 逐个节点：三个匹配、存了指纹、指纹是老算法的
    for (FlowNode& node : flow.nodes) {
        if (!isInstanceSourceType(node.strType)) continue;   // 20261029 ZJH 不是三个匹配：没有穴位指纹
        const QString strStored = node.params.value(QStringLiteral("cavityFp")).toString();   // 20261029 ZJH 示教时存的指纹
        if (strStored.isEmpty()) continue;   // 20261029 ZJH 没存（手填的穴位 / 没示教）：不碰
        const QString strNew = cavityModelFingerprint(node.strType, node.params, pRegistry);   // 20261029 ZJH 新算法的现值
        if (strStored == strNew) continue;   // 20261029 ZJH 已是新算法的（或两种算法本来一样）：不碰
        // 20261029 ZJH 老算法对不上 = 示教之后别的建模键改过，真过期：留着让体检报（20261112 ZJH 走查三：V1 与 Legacy 两代老算法都认）
        if (strStored != cavityFingerprintOf(node.strType, node.params, pRegistry, FpAlgo::V1)
            && strStored != cavityFingerprintOf(node.strType, node.params, pRegistry, FpAlgo::Legacy)) continue;
        node.params.set(QStringLiteral("cavityFp"), strNew);   // 20261029 ZJH 换成新算法：以此刻的模型区域为准，之后拖区域就查得出
        ++nUpgraded;   // 20261029 ZJH 记一个
    }
    return nUpgraded;   // 20261029 ZJH 交回换了几个
}

// 20261031 ZJH 穴位改动的审计摘要：改前几个穴，改后几个穴并说明删、加或重排
CavityChange cavityChangeSummary(const QString& strOldJson, const QString& strNewJson) {
    const QVector<QPointF> vecOld = cavityPointsOf(strOldJson);  // 20261031 ZJH 改前的穴位点
    const QVector<QPointF> vecNew = cavityPointsOf(strNewJson);  // 20261031 ZJH 改后的穴位点
    CavityChange out;  // 20261031 ZJH 摘要结果
    out.strFrom = QStringLiteral("%1 个穴").arg(vecOld.size());    // 20261031 ZJH 改前只写个数
    // 20261031 ZJH 原来没有、现在有：示教
    if (vecOld.isEmpty() && !vecNew.isEmpty()) { out.strTo = QStringLiteral("%1 个穴（示教）").arg(vecNew.size()); return out; }
    // 20261031 ZJH 现在没有：原来有算清空，原来也没有写 0 个
    if (vecNew.isEmpty()) { out.strTo = vecOld.isEmpty() ? QStringLiteral("0 个穴") : QStringLiteral("0 个穴（清空）"); return out; }
    // 同一个穴 = 位置差不到半个像素（改编号只换顺序、位置不变）
    // 名字别叫 near：Windows 的 windef.h 把 near / far 定义成空宏
    const auto samePos = [](const QPointF& a, const QPointF& b) { return std::abs(a.x() - b.x()) < 0.5 && std::abs(a.y() - b.y()) < 0.5; };
    QStringList lstDel;    // 删掉的旧穴号（1 起）
    for (int i = 0; i < vecOld.size(); ++i) {  // 20261031 ZJH 逐个旧穴看还在不在
        // 20261031 ZJH 新穴里有同一位置的就算还在
        const bool bKept = std::any_of(vecNew.cbegin(), vecNew.cend(), [&](const QPointF& p) { return samePos(p, vecOld[i]); });
        if (!bKept) lstDel << QString::number(i + 1);  // 20261031 ZJH 不在了：记下它的号
    }
    int nAdd = 0;          // 新加的个数
    for (const QPointF& p : vecNew) {                  // 20261031 ZJH 逐个新穴
        // 20261031 ZJH 旧穴里没有同一位置的：算新加
        if (!std::any_of(vecOld.cbegin(), vecOld.cend(), [&](const QPointF& q) { return samePos(p, q); })) ++nAdd;
    }
    QStringList lstWhat;   // 括号里的说明
    if (!lstDel.isEmpty()) lstWhat << QStringLiteral("删 %1 号").arg(lstDel.join(QStringLiteral("、")));  // 20261031 ZJH 有删的：列出号
    if (nAdd > 0) lstWhat << QStringLiteral("加 %1 个").arg(nAdd);  // 20261031 ZJH 有加的：报个数
    if (lstWhat.isEmpty()) {   // 个个都在：只剩编号变没变
        bool bSameOrder = vecOld.size() == vecNew.size();         // 20261031 ZJH 个数相同才可能顺序不变
        for (int i = 0; bSameOrder && i < vecOld.size(); ++i) bSameOrder = samePos(vecOld[i], vecNew[i]);  // 20261031 ZJH 逐位比位置
        lstWhat << (bSameOrder ? QStringLiteral("没变") : QStringLiteral("重新编号"));  // 20261031 ZJH 顺序不变写没变，否则写重新编号
    }
    // 20261031 ZJH 改后写个数加括号说明
    out.strTo = QStringLiteral("%1 个穴（%2）").arg(vecNew.size()).arg(lstWhat.join(QStringLiteral("，")));
    return out;  // 20261031 ZJH 返回摘要
}

// 20261031 ZJH 按工具注册表现取逐个检测要用的类型信息回调
InstanceTypeInfo instanceTypeInfoFor(const ToolRegistry& registry) {
    InstanceTypeInfo info;                  // 20261031 ZJH 要返回的回调集
    const ToolRegistry* pReg = &registry;   // 按指针捕获：registry 比返回值活得久（头注）
    // 会发基准 = 输出声明里有 base（与 ⑤a NodeRefCheck::declaresBase 同一判据）
    info.fnDeclaresBase = [pReg](const QString& strType) {
        for (const abi::FieldDesc& fd : pReg->outputFields(strType)) {  // 20261031 ZJH 逐个输出声明
            if (fd.strName == QLatin1String(abi::kFieldBase)) return true;  // 20261031 ZJH 有 base 字段：会发基准
        }
        return false;  // 20261031 ZJH 没有：不发基准
    };
    // 20261031 ZJH 这个节点是否跟随输入基准
    info.fnFollowsBase = [pReg](const FlowNode& node) { return followsBase(node.strType, node.params, pReg); };
    // 20261031 ZJH 取参数有效值，没写取规格缺省
    info.fnParam = [pReg](const FlowNode& node, const QString& strKey) { return effectiveRefValue(node.strType, node.params, strKey, pReg); };
    // 20261031 ZJH 这个节点引用了哪些节点与字段
    info.fnRefs = [pReg](const FlowNode& node) { return referencedTargets(node.strType, node.params, pReg->paramSpecs(node.strType)); };
    return info;  // 20261031 ZJH 返回填好的回调集
}

// 20261031 ZJH 算整条流程的逐个检测区、执行顺序与体检问题
InstanceRegions computeInstanceRegions(const Flow& flow, const QStringList& lstTopo, const InstanceTypeInfo& info) {
    InstanceRegions out;  // 20261031 ZJH 计算结果
    // ---- 0) 源：启用、三个匹配之一、「逐个检测」有效值为真 ----
    QStringList lstSources;
    for (const QString& strName : lstTopo) {  // 20261031 ZJH 按拓扑序找源
        const FlowNode* p = flow.node(strName);  // 20261031 ZJH 当前节点
        // 20261031 ZJH 启用、是匹配源、打开了逐个检测：算一个源
        if (p && p->bEnabled && isInstanceSourceType(p->strType) && isTrueText(info.fnParam(*p, QStringLiteral("perInstance")))) lstSources << strName;
    }
    if (lstSources.isEmpty()) {   // 没有源：顺序逐字不变（没开逐个检测的方案行为与今天相同）
        out.lstOrder = lstTopo;   // 20261031 ZJH 执行顺序就是传入的拓扑序
        return out;               // 20261031 ZJH 没有区可算，直接返回
    }
    // ---- 1) 邻接表与缓存 ----
    QHash<QString, int> mapIdx;                    // 节点 → 拓扑序下标（出队键、区内排序）
    for (int i = 0; i < lstTopo.size(); ++i) mapIdx.insert(lstTopo[i], i);  // 20261031 ZJH 记下每个节点的拓扑序下标
    QHash<QString, QStringList> mapSucc, mapPred;  // 只收两端都在的连线（悬空边由 validate 报）
    for (const FlowEdge& e : flow.edges) {         // 20261031 ZJH 逐条连线建邻接表
        if (!mapIdx.contains(e.strFrom) || !mapIdx.contains(e.strTo)) continue;  // 20261031 ZJH 端点不在拓扑序里（悬空边）：跳过
        mapSucc[e.strFrom] << e.strTo;             // 20261031 ZJH 后继表
        mapPred[e.strTo] << e.strFrom;             // 20261031 ZJH 前驱表
    }
    QHash<QString, QVector<NodeRefHit>> mapRefs;   // 每个节点的引用（算一次）
    for (const QString& strName : lstTopo) {       // 20261031 ZJH 逐个节点算一次引用
        if (const FlowNode* p = flow.node(strName)) mapRefs.insert(strName, info.fnRefs(*p));  // 20261031 ZJH 节点存在才算
    }
    // 输入基准的发出者：沿首前驱往上，第一个启用且声明了 base 输出的节点（与引擎 mapEffBase 的接力、⑤a multiBaseSourceOf 同一规矩——
    // 停用的、不发基准的、条件节点都只是把基准接力传下去）。局限：汇合处引擎取第一个没被判不适用的前驱，这里取首前驱（⑤a R4 同一说法）
    QHash<QString, QString> mapOrigin;
    // 20261031 ZJH 求一个节点的输入基准发出者，结果缓存
    const auto inputOrigin = [&](const QString& strNode) -> QString {
        const auto itCache = mapOrigin.constFind(strNode);  // 20261031 ZJH 先查缓存
        if (itCache != mapOrigin.cend()) return itCache.value();  // 20261031 ZJH 算过：直接返回
        QSet<QString> setSeen;  // 20261031 ZJH 走过的节点，防止绕圈
        const QStringList lstFirst = flow.predecessors(strNode);  // 20261031 ZJH 这个节点的前驱
        QString strCur = lstFirst.isEmpty() ? QString() : lstFirst.first();  // 20261031 ZJH 从首前驱开始往上找
        QString strFound;       // 20261031 ZJH 找到的发出者，没找到为空
        while (!strCur.isEmpty() && !setSeen.contains(strCur)) {             // 20261031 ZJH 沿首前驱一路往上，直到没有前驱或绕回
            setSeen.insert(strCur);  // 20261031 ZJH 记为走过
            const FlowNode* p = flow.node(strCur);  // 20261031 ZJH 当前节点
            if (!p) break;           // 20261031 ZJH 节点不在：停止
            if (p->bEnabled && info.fnDeclaresBase(p->strType)) { strFound = strCur; break; }  // 20261031 ZJH 启用且发基准：就是它
            const QStringList lstPreds = flow.predecessors(strCur);  // 20261031 ZJH 当前节点的前驱
            strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();                        // 20261031 ZJH 继续沿首前驱往上
        }
        mapOrigin.insert(strNode, strFound);  // 20261031 ZJH 写缓存
        return strFound;                      // 20261031 ZJH 返回发出者，没有时为空
    };
    // 同一节点同一种问题只报一次
    QSet<QString> setIssueKeys;
    // 20260930 ZJH P6h：fnSentence(主语) 给不带前缀的整句；面板那份 =「逐个检测：」+ 主语「本节点」，运行期那份 = 主语换持有者名
    const auto addIssue = [&](const QString& strNode, const QString& strKey, bool bError, InstanceIssueCode code,
                              const std::function<QString(const QString&)>& fnSentence, const QString& strSource) {
        // 20261031 ZJH 去重键：节点、参数键、问题种类、相关源四项拼成
        const QString strDedup = strNode + QLatin1Char('\x1f') + strKey + QLatin1Char('\x1f') + QString::number(static_cast<int>(code))
                               + QLatin1Char('\x1f') + strSource;
        if (setIssueKeys.contains(strDedup)) return;  // 20261031 ZJH 已报过：不再报
        setIssueKeys.insert(strDedup);                // 20261031 ZJH 登记已报
        const QString strText = QCoreApplication::translate("InstanceRegions", "逐个检测：%1").arg(fnSentence(thisNodeText()));   // 面板上看的
        // 20261031 ZJH 收下问题：面板文字与运行期文字各存一份
        out.vecIssues.push_back({strNode, strKey, bError, code, strText, strSource, fnSentence(quoted(strNode))});
    };
    // ---- 2) 每个源的区（不动点）----
    for (const QString& strS : lstSources) {
        const FlowNode* pS = flow.node(strS);  // 20261031 ZJH 源节点
        InstanceRegion rg;                     // 20261031 ZJH 这个源的区
        rg.strSource = strS;                   // 20261031 ZJH 记下源名
        const QVector<QPair<QString, QString>>& vecView = instanceViewFields(pS->strType);  // 20261031 ZJH 源类型的第 i 个视图字段表
        // 20261031 ZJH 判断一个字段是不是源的逐个视图字段
        const auto isViewField = [&vecView](const QString& strField) {
            for (const auto& pr : vecView) if (pr.first == strField) return true;           // 20261031 ZJH 在视图表里就是
            return false;  // 20261031 ZJH 不在：节点级字段
        };
        const QSet<QString> setDesc = reachFrom({strS}, mapSucc);   // S 的后代
        QSet<QString> setR;  // 20261031 ZJH 区内节点集合，不断扩充
        bool bChanged = true;  // 20261031 ZJH 本轮有没有新入区的
        while (bChanged) {     // 20261031 ZJH 扩到不动点为止
            bChanged = false;  // 20261031 ZJH 先假设这一轮没有变化
            // (a) 跟随基准且发出者是 S 或区内节点；(b) 引用了区内节点，或引用了 S 的逐个字段 / 整节点（nodeA=S 读的就是 row / col / angle）
            for (const QString& strN : lstTopo) {
                if (strN == strS || setR.contains(strN) || !setDesc.contains(strN)) continue;  // 20261031 ZJH 源自己、已入区、不是源的后代：都跳过
                const FlowNode* p = flow.node(strN);  // 20261031 ZJH 候选节点
                if (!p) continue;                     // 20261031 ZJH 节点不在：跳过
                bool bQualifies = false;              // 20261031 ZJH 这个节点该不该入区
                if (info.fnFollowsBase(*p)) {         // 20261031 ZJH 它跟随输入基准
                    const QString strOrigin = inputOrigin(strN);  // 20261031 ZJH 它的输入基准发出者
                    if (strOrigin == strS || setR.contains(strOrigin)) bQualifies = true;  // 20261031 ZJH 发出者是源或区内节点：入区
                }
                if (!bQualifies) {  // 20261031 ZJH 还没判入区：再看它引用了谁
                    for (const NodeRefHit& hit : mapRefs.value(strN)) {                    // 20261031 ZJH 逐条引用
                        if (setR.contains(hit.target.strNode)) { bQualifies = true; break; }  // 20261031 ZJH 引用了区内节点：入区
                        // 20261021 ZJH Q16a 评审 A-A1：整节点引用里有的槽读的其实是固定的**列表**字段（点集拟合的 pointsFrom 读 rows / cols）——
                        // 按那个字段算：直接读 S 的列表不是「读 S 的第 i 个」，不入区（入了会逐个跑 N 遍、出 N 份一样的拟合）；读区内节点照样入区
                        const QString strField = hit.target.strField.isEmpty() ? bareRefListField(p->strType, hit.strKey) : hit.target.strField;
                        // 20261031 ZJH 读的是源的逐个视图字段，或整节点读源：入区
                        if (hit.target.strNode == strS && (strField.isEmpty() || isViewField(strField))) { bQualifies = true; break; }
                    }
                }
                if (!bQualifies) continue;  // 20261031 ZJH 不该入区：看下一个
                QString strWhy;             // 20261031 ZJH 不能逐个跑的原因
                if (!canRunPerInstance(*p, info, &strWhy)) {  // 20261031 ZJH 该入区却不能逐个跑
                    // 跟着源 / 读区里的数据、却不能逐个跑：Cannot 类（与带跨次状态的预处理）报错；Consumer / Unknown 本就在外面用，不报
                    if (!strWhy.isEmpty()) {
                        // 20261031 ZJH 报「不能逐个跑」错误，挂在这个节点上
                        addIssue(strN, QString(), true, InstanceIssueCode::CannotPerInstance,
                                 [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%3跟着%1逐个的结果，但不能逐个跑（%2）——放到逐个检测外面，或去掉它与%1的联系")
                                     .arg(quoted(strS), strWhy, strMe); }, strS);
                    }
                    continue;
                }
                setR.insert(strN);  // 20261031 ZJH 入区
                bChanged = true;    // 20261031 ZJH 有变化，再扫一轮
            }
            // 夹心（Ruling ⑤b-d）：x 不在区里，区能到 x、x 又能到区（按可达性，不按直接连线）——可逐个跑的吸进区，不能的报「夹在中间」
            if (!setR.isEmpty()) {
                const QStringList lstR(setR.cbegin(), setR.cend());  // 20261031 ZJH 当前区内节点列表
                const QSet<QString> setFromR = reachFrom(lstR, mapSucc);  // 20261031 ZJH 区能走到的节点
                const QSet<QString> setToR = reachFrom(lstR, mapPred);    // 20261031 ZJH 能走到区的节点
                for (const QString& strX : lstTopo) {                     // 20261031 ZJH 按拓扑序找夹在区中间的节点
                    if (strX == strS || setR.contains(strX) || !setFromR.contains(strX) || !setToR.contains(strX)) continue;  // 20261031 ZJH 不在区里且两头都可达的才算夹心
                    const FlowNode* pX = flow.node(strX);                 // 20261031 ZJH 夹心节点
                    if (!pX) continue;  // 20261031 ZJH 节点不在：跳过
                    QString strWhy;     // 20261031 ZJH 不能逐个跑的原因
                    if (canRunPerInstance(*pX, info, &strWhy)) {          // 20261031 ZJH 能逐个跑：吸进区
                        setR.insert(strX);  // 20261031 ZJH 入区
                        bChanged = true;    // 20261031 ZJH 有变化，再扫一轮
                        continue;
                    }
                    // 点名前后两个区内节点：前 = 拓扑序最后一个能到它的，后 = 拓扑序第一个它能到的
                    const QSet<QString> setXAnc = reachFrom({strX}, mapPred);
                    const QSet<QString> setXDesc = reachFrom({strX}, mapSucc);  // 20261031 ZJH 它能走到的节点
                    QString strBefore, strAfter;  // 20261031 ZJH 它前后的两个区内节点
                    for (const QString& strM : lstTopo) {                       // 20261031 ZJH 按拓扑序找它前后的区内节点
                        if (!setR.contains(strM)) continue;                     // 20261031 ZJH 不是区内节点：跳过
                        if (setXAnc.contains(strM)) strBefore = strM;                       // 覆盖：留下最后一个
                        if (strAfter.isEmpty() && setXDesc.contains(strM)) strAfter = strM;  // 第一个
                    }
                    // 20261031 ZJH 报「夹在中间」错误，点名前后两个区内节点
                    addIssue(strX, QString(), true, InstanceIssueCode::Between,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%4不在逐个检测里，却接在逐个的%1后面、又连到逐个的%2前面，排不出先后（%3）——把%4挪到逐个检测后面（去掉它连往%2的那一路）")
                                 .arg(quoted(strBefore), quoted(strAfter), whyNotText(*pX, info), strMe); }, strS);
                }
            }
        }
        for (const QString& strN : lstTopo) {  // 20261031 ZJH 按拓扑序收区内节点
            if (setR.contains(strN)) rg.lstMembers << strN;  // 20261031 ZJH 在区里的才收
        }
        out.vecRegions.push_back(rg);                        // 20261031 ZJH 收下这个区（含不合法的）
    }
    // ---- 3) 跨区：嵌套、重叠 ----
    QHash<QString, QStringList> mapOwners;   // 节点 → 它进了哪些源的区
    for (const InstanceRegion& rg : out.vecRegions) {  // 20261031 ZJH 逐个区登记成员归属
        for (const QString& strM : rg.lstMembers) mapOwners[strM] << rg.strSource;  // 20261031 ZJH 成员 → 源
    }
    for (const InstanceRegion& rg : out.vecRegions) {  // 20261031 ZJH 逐个区查嵌套
        for (const QString& strM : rg.lstMembers) {    // 20261031 ZJH 逐个成员
            if (lstSources.contains(strM)) {           // 20261031 ZJH 成员本身也是源：逐个里再逐个
                // 20261031 ZJH 嵌套问题的说法
                const auto fnNested = [&](const QString& strMe) {
                    // 20261031 ZJH 点名外层源，说明暂不支持并给出改法
                    return QCoreApplication::translate("InstanceRegions", "%2也开了逐个检测，却在%1的逐个检测里——暂不支持逐个里再逐个，关掉其中一个的「逐个检测」")
                        .arg(quoted(rg.strSource), strMe);
                };
                addIssue(strM, QStringLiteral("perInstance"), true, InstanceIssueCode::Nested, fnNested, rg.strSource);  // 20261031 ZJH 外层源记一条
                addIssue(strM, QStringLiteral("perInstance"), true, InstanceIssueCode::Nested, fnNested, strM);   // 两个源都记一条，两个区都不展开
            }
        }
    }
    for (auto it = mapOwners.cbegin(); it != mapOwners.cend(); ++it) {  // 20261031 ZJH 逐个节点看归属
        if (it.value().size() < 2) continue;  // 20261031 ZJH 只归一个区：没有重叠
        for (const QString& strOwner : it.value()) {                    // 20261031 ZJH 每个相关源都记一条
            // 20261031 ZJH 报「同时跟着两个源」错误
            addIssue(it.key(), QString(), true, InstanceIssueCode::Overlap,
                     [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%3同时跟着%1和%2逐个跑——一个节点只能跟一个逐个检测，只读其中一个的结果，或关掉另一个的「逐个检测」")
                         .arg(quoted(it.value().at(0)), quoted(it.value().at(1)), strMe); }, strOwner);
        }
    }
    // ---- 4) 区外的节点怎么读区里的东西 ----
    for (const InstanceRegion& rg : out.vecRegions) {
        const QSet<QString> setR(rg.lstMembers.cbegin(), rg.lstMembers.cend());  // 20261031 ZJH 本区的成员集合
        const QString& strS = rg.strSource;  // 20261031 ZJH 本区的源
        const FlowNode* pS = flow.node(strS);  // 20261031 ZJH 源节点
        const QVector<QPair<QString, QString>>& vecView = instanceViewFields(pS ? pS->strType : QString());  // 20261031 ZJH 源类型的逐个视图字段表
        // 20261031 ZJH 判断一个字段是不是源的逐个视图字段
        const auto isViewField = [&vecView](const QString& strField) {
            for (const auto& pr : vecView) if (pr.first == strField) return true;  // 20261031 ZJH 在视图表里就是
            return false;  // 20261031 ZJH 不在：节点级字段
        };
        const QSet<QString> setDesc = reachFrom({strS}, mapSucc);                  // 20261031 ZJH 源的全部后代
        const QSet<QString> setToR = setR.isEmpty() ? QSet<QString>() : reachFrom(QStringList(setR.cbegin(), setR.cend()), mapPred);  // 20261031 ZJH 能走到区的节点
        for (const QString& strX : lstTopo) {  // 20261031 ZJH 按拓扑序看区外的每个节点
            if (strX == strS || setR.contains(strX)) continue;                     // 20261031 ZJH 源与区内节点不看
            const FlowNode* pX = flow.node(strX);  // 20261031 ZJH 区外节点
            if (!pX) continue;                     // 20261031 ZJH 节点不在：跳过
            for (const NodeRefHit& hit : mapRefs.value(strX)) {                    // 20261031 ZJH 逐条看它的引用
                const bool bReadsR = setR.contains(hit.target.strNode);            // 20261031 ZJH 读了区内节点
                // 20261031 ZJH 读了源的逐个视图字段
                const bool bReadsSView = hit.target.strNode == strS && !hit.target.strField.isEmpty() && isViewField(hit.target.strField);
                // 源与区之间的条件读源的逐个字段 / 区里的字段：条件不逐个判，会按第 1 个定整支（内核评审 M1）
                if (pX->strType == QLatin1String("Condition") && setDesc.contains(strX) && setToR.contains(strX) && (bReadsR || bReadsSView)) {
                    // 20261031 ZJH 报「条件读逐个的值」错误
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::GateReadsSource,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读「%1.%2」，但%4（条件）在%3与逐个检测之间、不逐个判，会按第 1 个定整支——把分流放到逐个检测外面，或改读与个无关的值")
                                 .arg(hit.target.strNode, hit.target.strField, quoted(strS), strMe); }, strS);
                    continue;
                }
                if (!bReadsR) continue;  // 20261031 ZJH 没读区内节点：不再往下查
                if (hit.strKey == QLatin1String("imageFrom") || hit.target.strField == QLatin1String("image")) {  // 20261031 ZJH 读区内节点的图
                    // 20261031 ZJH 报「区外拿不到逐个的图」错误
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::ImageOut,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读「%1.image」，而%2在逐个检测里、每个出一张图，外面拿不到——从%2连一根线到%3，它就会跟着逐个跑")
                                 .arg(hit.target.strNode, quoted(hit.target.strNode), strMe); }, strS);
                } else if (pX->strType == QLatin1String("PlcWrite") || pX->strType == QLatin1String("SendResult")) {  // 20261031 ZJH 输出节点读区内节点
                    // 20261031 ZJH 读的是什么：整节点或节点加字段
                    const QString strWhat = hit.target.strField.isEmpty() ? hit.target.strNode : hit.target.strNode + QLatin1Char('.') + hit.target.strField;
                    // 20261031 ZJH 报「输出读逐个的值」错误
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::OutputReads,
                             [&](const QString&) { return QCoreApplication::translate("InstanceRegions", "读「%1」，它在逐个检测里、每个一个值；对外只发工位总结论——改读「判定.ok」或判定的规则值")
                                 .arg(strWhat); }, strS);
                } else if (hit.format == NodeRefFormat::BareName && !reachFrom({hit.target.strNode}, mapSucc).contains(strX)) {  // 20261031 ZJH 按节点名读、却不在它后面
                    // 20261031 ZJH 报「不在下游」错误
                    addIssue(strX, hit.strKey, true, InstanceIssueCode::NotDownstream,
                             [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "读%1，但%2不在%1后面（没有线从%1连过来），跑的时候%1还没逐个跑完——从%1连一根线到%2")
                                 .arg(quoted(hit.target.strNode), strMe); }, strS);
                }
            }
        }
        // 提醒（挂在源 / 区内节点上）
        if (pS) {
            if (rg.lstMembers.isEmpty()) {  // 20261031 ZJH 区里没有节点
                // 20261031 ZJH 提醒：开了逐个检测却没有节点跟着
                addIssue(strS, QStringLiteral("perInstance"), false, InstanceIssueCode::EmptyRegion,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "开了「逐个检测」，但后面没有节点跟着它的位置量——卡尺、找圆接在它后面就会逐个跑；二级匹配要把「搜索范围」改成「指定区域」"); },
                         strS);
            }
            const QString strNum = info.fnParam(*pS, QStringLiteral("numMatches")).trimmed();  // 20261031 ZJH 源的查找个数参数
            if (strNum == QLatin1String("1")) {  // 20261031 ZJH 只找一个
                // 20261031 ZJH 提醒：最多只跑一个
                addIssue(strS, QStringLiteral("numMatches"), false, InstanceIssueCode::SingleMatch,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "查找个数是 1，最多只跑一个——料盘上几个就填几个"); }, strS);
            } else if (strNum == QLatin1String("0")) {  // 20261031 ZJH 找全部
                // 20261031 ZJH 提醒：节拍与记录量随个数增加
                addIssue(strS, QStringLiteral("numMatches"), false, InstanceIssueCode::FindAll,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "查找个数 0 = 找全部，节拍与记录量随个数增加——知道上限就填上"); }, strS);
            }
            // 20261031 ZJH 形状匹配按分数排序
            if (pS->strType == QLatin1String("ShapeMatch") && info.fnParam(*pS, QStringLiteral("sortBy")).trimmed() == QLatin1String("score")) {
                // 20261031 ZJH 提醒：编号会随分数变
                addIssue(strS, QStringLiteral("sortBy"), false, InstanceIssueCode::SortByScore,
                         [](const QString&) { return QCoreApplication::translate("InstanceRegions", "编号按「结果顺序」排；现在按分数排，同一个位置每件的编号会变——要编号对得上位置，改成按行或按列"); }, strS);
            }
        }
        // 20261103 ZJH 原有一段「区内位置修正开了偏移 / 旋转上限」的提醒（FixtureLimits），随位置修正算子删掉（用户 11-03）
    }
    // ---- 5) 错误 → 区不合法（Ruling ⑤b-c：运行期不展开，源节点报第一条错误）----
    const auto refreshValidity = [&out]() {
        for (InstanceRegion& rg : out.vecRegions) {  // 20261031 ZJH 逐个区重新判合法
            for (const InstanceIssue& is : out.vecIssues) {  // 20261031 ZJH 找这个源的第一条错误
                if (!is.bError || is.strSource != rg.strSource) continue;  // 20261031 ZJH 不是错误或不属于这个区：看下一条
                if (rg.bValid) {                     // 20261031 ZJH 原来合法
                    rg.bValid = false;               // 20261031 ZJH 改为不合法，运行期不展开
                    // 运行期由源节点报，读的人不在持有者的面板里：不带「逐个检测：」前缀、主语是持有者名。
                    // 20260930 ZJH P6h：取产生处拼好的那份（原来按中文原文去前缀、替换「本节点」，界面换成英文就截不到）
                    rg.strFirstError = is.strRuntimeText;
                }
                break;
            }
        }
    };
    refreshValidity();                      // 20261031 ZJH 先按目前的错误定一次合法性
    // ---- 6) 执行顺序：合法区收缩成一点再拓扑排序；成环 → 涉及的区记错、重来 ----
    for (int nGuard = 0; nGuard <= out.vecRegions.size(); ++nGuard) {
        QHash<QString, QString> mapSuper;   // 节点 → 收缩后的点（合法区的成员 → 源名加前缀；其余 → 自己）
        QHash<QString, int> mapKey;         // 点 → 出队键（成员在原拓扑序里的最小下标，扰动最小）
        for (const QString& strName : lstTopo) {  // 20261031 ZJH 先让每个节点自成一点
            mapSuper.insert(strName, strName);    // 20261031 ZJH 默认收缩到自己
            mapKey.insert(strName, mapIdx.value(strName));  // 20261031 ZJH 出队键用原拓扑序下标
        }
        for (const InstanceRegion& rg : out.vecRegions) {                     // 20261031 ZJH 合法区收缩成一点
            if (!rg.bValid || rg.lstMembers.isEmpty()) continue;              // 20261031 ZJH 不合法或空区：不收缩
            const QString strSuper = QStringLiteral("\x1e") + rg.strSource;   // 不会与节点名撞的前缀
            int nMin = INT_MAX;  // 20261031 ZJH 区内成员的最小下标
            for (const QString& strM : rg.lstMembers) {                       // 20261031 ZJH 逐个成员并进区点
                mapSuper.insert(strM, strSuper);  // 20261031 ZJH 成员 → 区点
                nMin = std::min(nMin, mapIdx.value(strM));                    // 20261031 ZJH 更新最小下标
                mapKey.remove(strM);              // 20261031 ZJH 成员不再单独出队
            }
            mapKey.insert(strSuper, nMin);        // 20261031 ZJH 区点按最小下标出队
        }
        QHash<QString, QSet<QString>> mapCSucc;   // 收缩图（去重边）
        QHash<QString, int> mapIndeg;             // 20261031 ZJH 收缩图上每个点的入度
        for (auto it = mapKey.cbegin(); it != mapKey.cend(); ++it) mapIndeg.insert(it.key(), 0);  // 20261031 ZJH 每个点入度先置 0
        for (auto it = mapSucc.cbegin(); it != mapSucc.cend(); ++it) {  // 20261031 ZJH 按原后继表建收缩图
            const QString strU = mapSuper.value(it.key());              // 20261031 ZJH 起点收缩后的点
            for (const QString& strTo : it.value()) {                   // 20261031 ZJH 逐个后继
                const QString strV = mapSuper.value(strTo);             // 20261031 ZJH 终点收缩后的点
                if (strU == strV || mapCSucc[strU].contains(strV)) continue;  // 20261031 ZJH 区内部的边或重复边：跳过
                mapCSucc[strU].insert(strV);  // 20261031 ZJH 记下收缩边
                ++mapIndeg[strV];             // 20261031 ZJH 终点入度加一
            }
        }
        std::map<int, QString> mapReady;   // 出队键 → 点（有序）
        for (auto it = mapIndeg.cbegin(); it != mapIndeg.cend(); ++it) {  // 20261031 ZJH 入度为 0 的点入就绪表
            if (it.value() == 0) mapReady.emplace(mapKey.value(it.key()), it.key());  // 20261031 ZJH 按出队键排好
        }
        QStringList lstContracted;  // 20261031 ZJH 收缩图的拓扑序
        while (!mapReady.empty()) {  // 20261031 ZJH 按出队键从小到大依次出队
            const QString strV = mapReady.begin()->second;  // 20261031 ZJH 取键最小的就绪点
            mapReady.erase(mapReady.begin());               // 20261031 ZJH 出队
            lstContracted << strV;   // 20261031 ZJH 排进收缩序
            for (const QString& strW : mapCSucc.value(strV)) {  // 20261031 ZJH 它的后继入度减一
                if (--mapIndeg[strW] == 0) mapReady.emplace(mapKey.value(strW), strW);  // 20261031 ZJH 入度归零就进就绪表
            }
        }
        if (lstContracted.size() == mapIndeg.size()) {   // 无环：展开
            QHash<QString, QStringList> mapMembers;      // 20261031 ZJH 区点 → 区内成员
            for (const InstanceRegion& rg : out.vecRegions) {  // 20261031 ZJH 收集合法区的成员
                if (rg.bValid && !rg.lstMembers.isEmpty()) mapMembers.insert(QStringLiteral("\x1e") + rg.strSource, rg.lstMembers);  // 20261031 ZJH 合法且非空的区才收缩过
            }
            for (const QString& strV : lstContracted) {        // 20261031 ZJH 按收缩序展开
                const auto itM = mapMembers.constFind(strV);   // 20261031 ZJH 是不是区点
                if (itM != mapMembers.cend()) out.lstOrder << itM.value();  // 20261031 ZJH 区点：展开成区内成员
                else out.lstOrder << strV;                     // 20261031 ZJH 普通点：原样
            }
            break;
        }
        // 成环：还没出队的收缩点里，凡是区的都记「多区成环」并改为不合法，再排一次（每轮至少少一个合法区，必收敛）
        QStringList lstCycleSources;
        for (auto it = mapIndeg.cbegin(); it != mapIndeg.cend(); ++it) {  // 20261031 ZJH 入度没清零的区点：没能出队（在环上或被环挡在下游）
            if (it.value() > 0 && it.key().startsWith(QLatin1Char('\x1e'))) lstCycleSources << it.key().mid(1);  // 20261031 ZJH 记下它的源名
        }
        if (lstCycleSources.isEmpty()) {   // 原图本身成环（validate 会报）：退回传入的拓扑序
            out.lstOrder = lstTopo;        // 20261031 ZJH 用传入的拓扑序
            break;
        }
        for (const QString& strSrc : lstCycleSources) {  // 20261031 ZJH 每个成环的区都记一条
            QStringList lstOthers = lstCycleSources;     // 20261031 ZJH 别的成环区
            lstOthers.removeAll(strSrc);                 // 20261031 ZJH 去掉自己
            // 20261031 ZJH 报「多区成环」错误，点名另一个区
            addIssue(strSrc, QStringLiteral("perInstance"), true, InstanceIssueCode::MultiCycle,
                     [&](const QString& strMe) { return QCoreApplication::translate("InstanceRegions", "%2与%1的逐个检测互相接在对方中间，排不出先后——理顺连线，让一个整体排在另一个前面")
                         .arg(lstOthers.isEmpty() ? QCoreApplication::translate("InstanceRegions", "别的") : quoted(lstOthers.first()), strMe); }, strSrc);
        }
        refreshValidity();  // 20261031 ZJH 按新错误重判合法性，再排一次
    }
    if (out.lstOrder.isEmpty()) out.lstOrder = lstTopo;   // 兜底（守卫轮数用完——不会发生）
    // ---- 7) 合法区的成员表 ----
    for (const InstanceRegion& rg : out.vecRegions) {
        if (!rg.bValid) continue;  // 20261031 ZJH 不合法的区：成员不进表
        for (const QString& strM : rg.lstMembers) out.mapRegionOf.insert(strM, rg.strSource);  // 20261031 ZJH 成员 → 源
    }
    return out;                    // 20261031 ZJH 返回各区、执行顺序与体检问题
}

}   // namespace quartz::vision
