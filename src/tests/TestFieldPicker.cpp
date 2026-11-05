// 20260925 ZJH B2 第二段：「选…」的候选——上游全部节点、数值过滤、哪些参数给按钮、试跑值预览
#include <doctest/doctest.h>

#include "FieldPicker.h"
#include "NodeRefs.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <limits>   // 20260928 ZJH ⑤b：占位 NaN

using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& pickerRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
FlowNode mk(const char* szName, const char* szType) {
    FlowNode n;
    n.strName = QString::fromUtf8(szName);
    n.strType = QString::fromUtf8(szType);
    return n;
}
// 20260925 ZJH 菱形：图像源分两路到左右卡尺，两路再汇到判定——判定同时吃两条支路
Flow diamond() {
    Flow f;
    f.nodes << mk("图像源", "ImageSource") << mk("左卡尺", "Caliper") << mk("右卡尺", "Caliper") << mk("判定", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("左卡尺")} << FlowEdge{QStringLiteral("图像源"), QStringLiteral("右卡尺")}
            << FlowEdge{QStringLiteral("左卡尺"), QStringLiteral("判定")} << FlowEdge{QStringLiteral("右卡尺"), QStringLiteral("判定")};
    return f;
}
}   // namespace

TEST_CASE("B2 选字段: 上游是全部祖先（两条支路都算），按拓扑序，不含自己与下游") {
    const Flow f = diamond();
    const QStringList lst = upstreamNodes(f, QStringLiteral("判定"));
    REQUIRE(lst.size() == 3);   // 只沿第一个前驱那条链会漏掉一条支路
    CHECK(lst.first() == QStringLiteral("图像源"));
    CHECK(lst.contains(QStringLiteral("左卡尺")));
    CHECK(lst.contains(QStringLiteral("右卡尺")));
    CHECK(upstreamNodes(f, QStringLiteral("左卡尺")) == QStringList{QStringLiteral("图像源")});   // 右卡尺是兄弟，不是上游
    CHECK(upstreamNodes(f, QStringLiteral("图像源")).isEmpty());
}

TEST_CASE("B2 选字段: 候选来自上游算子的输出声明；判定只收数值") {
    const Flow f = diamond();
    const QVector<FieldCand> vecAll = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), false);
    const QVector<FieldCand> vecNum = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), true);
    REQUIRE_FALSE(vecNum.isEmpty());   // 卡尺至少有数值输出
    CHECK(vecAll.size() >= vecNum.size());
    bool bLeft = false, bRight = false;
    for (const FieldCand& c : vecNum) {
        CHECK(c.bNumeric);
        if (c.strNode == QStringLiteral("左卡尺")) bLeft = true;
        if (c.strNode == QStringLiteral("右卡尺")) bRight = true;
    }
    CHECK(bLeft);
    CHECK(bRight);
}

// 20260927 ZJH ④：条件源要的是标量——真假 / 数 / 文字都列（模板名、来源文件名是文字，不能按「只留数值」滤掉），图像与坐标系不列
TEST_CASE("④ 选字段: 条件源的候选——文字照列，图像 / 坐标系不列") {
    const Flow f = diamond();
    const QVector<FieldCand> vecAll = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), false);
    const QVector<FieldCand> vecScalar = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), false, true);
    bool bImageInAll = false, bTextInScalar = false;
    for (const FieldCand& c : vecAll) {
        if (c.strNode == QStringLiteral("图像源") && c.strField == QStringLiteral("image")) bImageInAll = true;
    }
    for (const FieldCand& c : vecScalar) {
        CHECK_MESSAGE(c.strField != QStringLiteral("image"), c.strNode.toStdString());   // 图像不列
        CHECK_MESSAGE(c.strField != QStringLiteral("base"), c.strNode.toStdString());    // 坐标系不列
        if (c.nType == QMetaType::QString) bTextInScalar = true;                          // 文字照列
    }
    CHECK(bImageInAll);        // 不滤时图像在（证明上面的「不列」是这个开关滤掉的）
    CHECK(bTextInScalar);
}

TEST_CASE("⑤a 选字段: 按「这个参数要什么」收候选——与体检同一判据（选得到的不会被体检判错）") {
    Flow f;
    f.nodes << mk("图像源", "ImageSource") << mk("阵列", "CaliperArray") << mk("码", "BarCode") << mk("收", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("阵列")} << FlowEdge{QStringLiteral("图像源"), QStringLiteral("码")}
            << FlowEdge{QStringLiteral("阵列"), QStringLiteral("收")} << FlowEdge{QStringLiteral("码"), QStringLiteral("收")};
    auto has = [](const QVector<FieldCand>& vec, const char* szNode, const char* szField) {
        for (const FieldCand& c : vec) if (c.strNode == QString::fromUtf8(szNode) && c.strField == QLatin1String(szField)) return true;
        return false;
    };
    // 模板（Scalar）：数值、文字可以；多值、图不行（原先模板的候选什么都列）
    const QVector<FieldCand> vecT = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::Scalar);
    CHECK(has(vecT, "码", "text"));
    CHECK(has(vecT, "阵列", "count"));
    CHECK_FALSE(has(vecT, "阵列", "values"));
    CHECK_FALSE(has(vecT, "码", "texts"));
    CHECK_FALSE(has(vecT, "图像源", "image"));
    // 判定 / PLC 写（Numeric）：只数值标量
    const QVector<FieldCand> vecN = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::Numeric);
    CHECK(has(vecN, "阵列", "count"));
    CHECK_FALSE(has(vecN, "阵列", "values"));
    CHECK_FALSE(has(vecN, "码", "text"));
    // 条件源（ScalarOrIndexed，有「第几个值」）：数值 / 文字列表可以；检查项这类结构、图不行
    const QVector<FieldCand> vecG = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::ScalarOrIndexed);
    CHECK(has(vecG, "阵列", "values"));
    CHECK(has(vecG, "码", "texts"));
    CHECK(has(vecG, "码", "text"));
    CHECK_FALSE(has(vecG, "阵列", "items"));
    CHECK_FALSE(has(vecG, "图像源", "image"));
}

TEST_CASE("⑤a 选字段: 能找到多个的实例源，单值字段的显示名标「（只是排第 1 的）」；个数 / 找到 / 通过是汇总不标；只找一个时不标") {
    Flow f;
    f.nodes << mk("图像源", "ImageSource") << mk("匹配", "ShapeMatch") << mk("收", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("匹配")} << FlowEdge{QStringLiteral("匹配"), QStringLiteral("收")};
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("numMatches"), 6);
    auto displayOf = [](const QVector<FieldCand>& vec, const char* szField) {
        for (const FieldCand& c : vec) if (c.strNode == QStringLiteral("匹配") && c.strField == QLatin1String(szField)) return c.strDisplay;
        return QString();
    };
    QVector<FieldCand> vec = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::Numeric);
    CHECK(displayOf(vec, "score").endsWith(QStringLiteral("（只是排第 1 的）")));
    CHECK_FALSE(displayOf(vec, "count").contains(QStringLiteral("排第 1")));
    vec = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), false);   // 老接口同样标
    CHECK(displayOf(vec, "score").endsWith(QStringLiteral("（只是排第 1 的）")));
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("numMatches"), 1);
    vec = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::Numeric);
    CHECK_FALSE(displayOf(vec, "score").contains(QStringLiteral("排第 1")));
}

TEST_CASE("⑤a 选字段: 判定选了多值取法——列定了轴的数值列表（逐实例 / 各点值），不列剖面这类载荷与检查项；只收单值时底部提示指路") {
    Flow f;
    f.nodes << mk("图像源", "ImageSource") << mk("卡尺", "Caliper") << mk("阵列", "CaliperArray") << mk("收", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")} << FlowEdge{QStringLiteral("图像源"), QStringLiteral("阵列")}
            << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("收")} << FlowEdge{QStringLiteral("阵列"), QStringLiteral("收")};
    auto has = [](const QVector<FieldCand>& vec, const char* szNode, const char* szField) {
        for (const FieldCand& c : vec) if (c.strNode == QString::fromUtf8(szNode) && c.strField == QLatin1String(szField)) return true;
        return false;
    };
    const QVector<FieldCand> vec = fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::NumericOrList);
    CHECK(has(vec, "阵列", "values"));        // 各点值（caliper 轴）
    CHECK(has(vec, "卡尺", "distances"));     // 边对距离（pair 轴）
    CHECK(has(vec, "卡尺", "value"));         // 一个数也行
    CHECK_FALSE(has(vec, "卡尺", "profile"));  // 剖面是载荷：聚合没意义
    CHECK_FALSE(has(vec, "阵列", "items"));   // 检查项
    const QString strHint = multiValueHint(vec);
    CHECK(strHint.contains(QStringLiteral("多值取法")));
    CHECK(strHint.contains(QStringLiteral("另有 ")));
    CHECK(multiValueHint(fieldCandidates(f, pickerRegistry(), QStringLiteral("收"), RefNeed::Numeric)).isEmpty());   // 没有多值：不说
}

TEST_CASE("B2 选字段: 哪些参数给「选…」——按 NodeRefs 表，输入图键与 PLC 表除外") {
    CHECK(pickerFormatOf(QStringLiteral("Judge"), QStringLiteral("useNodes")) == static_cast<int>(NodeRefFormat::NameList));
    CHECK(pickerFormatOf(QStringLiteral("Judge"), QStringLiteral("rule1Left")) == static_cast<int>(NodeRefFormat::FieldRef));
    CHECK(pickerFormatOf(QStringLiteral("GeoCalc"), QStringLiteral("nodeA")) == static_cast<int>(NodeRefFormat::BareName));
    CHECK(pickerFormatOf(QStringLiteral("SendResult"), QStringLiteral("template")) == static_cast<int>(NodeRefFormat::Template));
    CHECK(pickerFormatOf(QStringLiteral("Caliper"), QStringLiteral("imageFrom")) == -1);   // 已有下拉
    CHECK(pickerFormatOf(QStringLiteral("PlcWrite"), QStringLiteral("rows")) == -1);       // 整张表
    CHECK(pickerFormatOf(QStringLiteral("Caliper"), QStringLiteral("nodeA")) == -1);       // 类型对不上
}

TEST_CASE("B2 结果页: 按输出声明逐个列，值按「节点.字段」取，没跑到写「—」") {
    quartz::abi::FieldDesc fdW;
    fdW.strName = QStringLiteral("width");
    fdW.strDisplay = QStringLiteral("宽度");
    fdW.nType = QMetaType::Double;
    fdW.strUnit = QStringLiteral("px");
    quartz::abi::FieldDesc fdN;
    fdN.strName = QStringLiteral("count");
    fdN.nType = QMetaType::Int;
    QHash<QString, QVariantList> mapScalars;
    mapScalars.insert(QStringLiteral("卡尺.width"), {12.5});
    mapScalars.insert(QStringLiteral("别的.count"), {3});   // 别的节点的同名字段不能串进来
    const QVector<NodeResultRow> rows = nodeResultRows(QStringLiteral("卡尺"), {fdW, fdN}, mapScalars);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strField == QStringLiteral("width"));
    CHECK(rows[0].strType == QStringLiteral("小数"));
    CHECK(rows[0].strValue == QStringLiteral("12.5"));
    CHECK(rows[0].bHasValue);
    CHECK(rows[1].strType == QStringLiteral("整数"));
    CHECK(rows[1].strValue == QStringLiteral("—"));
    CHECK_FALSE(rows[1].bHasValue);
    CHECK(fieldTypeText(QMetaType::Bool) == QStringLiteral("是否"));
    CHECK(fieldTypeText(QMetaType::QString) == QStringLiteral("文字"));
}

TEST_CASE("B2 选字段: 试跑值预览") {
    CHECK(scalarPreview({}) == QStringLiteral("—"));
    CHECK(scalarPreview({1.5}) == QStringLiteral("1.5"));
    CHECK(scalarPreview({QStringLiteral("abc")}) == QStringLiteral("abc"));
    CHECK(scalarPreview({1, 2, 3, 4}) == QStringLiteral("1, 2, 3 …（共 4 个）"));
    CHECK(scalarPreview({1, 2}) == QStringLiteral("1, 2（共 2 个）"));
    // 20260928 ZJH ⑤a：结构元素（检查项 / 叠加）与嵌套列表（位姿）只报个数——原先逐个转文字是空串，显示成「, , （共 3 个）」
    CHECK(scalarPreview({QVariantMap{{"a", 1}}, QVariantMap{{"a", 2}}}) == QStringLiteral("（共 2 个）"));
    QVariantList lstNested;                        // 别写成 {QVariantList{1, 2}}：单元素同类型的花括号是拷贝构造，得到的是 {1, 2}
    lstNested << QVariant(QVariantList{1, 2});
    CHECK(scalarPreview(lstNested) == QStringLiteral("（共 1 个）"));
    // 悬停逐个带序号列全（与匹配轮廓上的序号对上）；结构元素不列
    CHECK(scalarListing({0.9, 0.8, 0.7, 0.6}) == QStringLiteral("1：0.9\n2：0.8\n3：0.7\n4：0.6"));
    CHECK(scalarListing({QVariantMap{{"a", 1}}}).isEmpty());
}

TEST_CASE("⑤a 类型文字按声明写：多值·小数 / 多值·文字 / 检查项 / 叠加 / 多值·位姿；标量同老口径") {
    auto fd = [](const char* szName, int nType, int nElem) {
        quartz::abi::FieldDesc f;
        f.strName = QLatin1String(szName);
        f.nType = nType;
        f.nElemType = nElem;
        return f;
    };
    CHECK(fieldTypeText(fd("scores", QMetaType::QVariantList, QMetaType::Double)) == QStringLiteral("多值·小数"));
    CHECK(fieldTypeText(fd("texts", QMetaType::QVariantList, QMetaType::QString)) == QStringLiteral("多值·文字"));
    CHECK(fieldTypeText(fd("items", QMetaType::QVariantList, QMetaType::QVariantMap)) == QStringLiteral("检查项"));
    CHECK(fieldTypeText(fd("overlay", QMetaType::QVariantList, QMetaType::QVariantMap)) == QStringLiteral("叠加"));
    CHECK(fieldTypeText(fd("bases", QMetaType::QVariantList, QMetaType::QVariantList)) == QStringLiteral("多值·位姿"));
    CHECK(fieldTypeText(fd("score", QMetaType::Double, 0)) == QStringLiteral("小数"));
    // 结果页：多值的悬停列全、同轴字段的类型列悬停说同序
    quartz::abi::FieldDesc rows = fd("rows", QMetaType::QVariantList, QMetaType::Double);
    rows.strDisplay = QStringLiteral("行（全部）"); rows.strAxis = QStringLiteral("instance");
    quartz::abi::FieldDesc cols = fd("cols", QMetaType::QVariantList, QMetaType::Double);
    cols.strDisplay = QStringLiteral("列（全部）"); cols.strAxis = QStringLiteral("instance");
    QHash<QString, QVariantList> mapVals;
    mapVals.insert(QStringLiteral("匹配.rows"), {1.0, 2.0});
    const QVector<NodeResultRow> vecRows = nodeResultRows(QStringLiteral("匹配"), {rows, cols}, mapVals);
    REQUIRE(vecRows.size() == 2);
    CHECK(vecRows[0].strType == QStringLiteral("多值·小数"));
    CHECK(vecRows[0].strValueTip == QStringLiteral("1：1\n2：2"));
    CHECK(vecRows[0].strTypeTip.contains(QStringLiteral("「列（全部）」")));
    CHECK(vecRows[1].strValueTip.isEmpty());   // 没值：不列
    // 20260928 ZJH ⑤a P5：位姿列表（bases）本期没有消费方，结果页不列
    quartz::abi::FieldDesc bases = fd("bases", QMetaType::QVariantList, QMetaType::QVariantList);
    CHECK(nodeResultRows(QStringLiteral("匹配"), {rows, bases}, mapVals).size() == 1);
    // 输出页与结果页共用这一条判据（输出页是 QWidget，本进程建不了，靠判据本身守）：位姿列表不列，数值列表与标量照列
    CHECK_FALSE(listedOnResultPages(bases));
    CHECK(listedOnResultPages(rows));
    CHECK(listedOnResultPages(fd("score", QMetaType::Double, 0)));
}

// 20260925 ZJH P3 复查 R7：判定「参与节点」空 = 全部上游。修复前选择窗打开时一个都不勾（与实际相反），
// 照着勾一个就把判定从「全部」收窄成「只这一个」，其它节点的 NG 从此不再让判定失败
TEST_CASE("P3 复查 R7: 参与节点名单——空值打开全勾，原样确定仍写回空") {
    const QStringList lstNodes{QStringLiteral("件定位"), QStringLiteral("上边"), QStringLiteral("左边")};
    CHECK(nameListInitialChecks(QString(), lstNodes) == lstNodes);                          // 空 = 全部：全勾
    CHECK(nameListInitialChecks(QStringLiteral(" 上边 ;左边"), lstNodes) == QStringList{QStringLiteral("上边"), QStringLiteral("左边")});
    // 原值为空、仍然全勾：写回空（保持「全部上游」，以后新连的上游也自动参与）
    CHECK(nameListResult(lstNodes, QString(), lstNodes).isEmpty());
    // 原值为空、去掉一个：写显式名单
    CHECK(nameListResult({QStringLiteral("件定位"), QStringLiteral("左边")}, QString(), lstNodes) == QStringLiteral("件定位;左边"));
    // 原值是显式的全名单：保持显式，不擅自改成空（两者语义不同：新连的上游进不进）
    CHECK(nameListResult(lstNodes, QStringLiteral("件定位;上边;左边"), lstNodes) == QStringLiteral("件定位;上边;左边"));
    // 原值里不在候选中的名字（悬空 / 线还没接上）原样留在后面
    CHECK(nameListResult({QStringLiteral("上边")}, QStringLiteral("上边;旧节点"), lstNodes) == QStringLiteral("上边;旧节点"));
}

// 20260928 ZJH ⑤b 逐个检测：拾取器候选按读者看（与体检同一个 readerFieldsOf）
TEST_CASE("⑤b 选…: 区外的判定——区内字段只在选了多值取法时列（多值·逐个）、另有「通过（逐个）」；区内读源的标量标「（这一个的）」") {
    Flow f;
    FlowNode src = mk("形状匹配", "ShapeMatch");
    src.params.set(QStringLiteral("perInstance"), true);
    src.params.set(QStringLiteral("numMatches"), 6);
    src.params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    FlowNode px = mk("换算", "PixelToPhysical");
    px.params.set(QStringLiteral("kind"), QStringLiteral("length"));
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));
    f.nodes << mk("图像源", "ImageSource") << src << mk("卡尺", "Caliper") << px << mk("判定", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")} << FlowEdge{QStringLiteral("形状匹配"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("换算")} << FlowEdge{QStringLiteral("换算"), QStringLiteral("判定")};
    const auto has = [](const QVector<FieldCand>& vec, const char* szNode, const char* szField) -> const FieldCand* {
        for (const FieldCand& c : vec) {
            if (c.strNode == QString::fromUtf8(szNode) && c.strField == QString::fromUtf8(szField)) return &c;
        }
        return nullptr;
    };
    // 区外的判定、只收单值：区内卡尺的 value 是多值·逐个，不列
    const QVector<FieldCand> vecNum = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), RefNeed::Numeric);
    CHECK(has(vecNum, "卡尺", "value") == nullptr);
    CHECK(has(vecNum, "卡尺", "oks") == nullptr);
    CHECK(has(vecNum, "形状匹配", "count") != nullptr);   // 源的节点级字段照列
    // 选了多值取法：列出来，类型是逐个的列表，显示名带「（逐个）」；另有 oks
    const QVector<FieldCand> vecAgg = fieldCandidates(f, pickerRegistry(), QStringLiteral("判定"), RefNeed::NumericOrList);
    const FieldCand* pVal = has(vecAgg, "卡尺", "value");
    REQUIRE(pVal != nullptr);
    CHECK(pVal->nType == QMetaType::QVariantList);
    CHECK(pVal->strDisplay.endsWith(QStringLiteral("（逐个）")));
    const FieldCand* pOks = has(vecAgg, "卡尺", "oks");
    REQUIRE(pOks != nullptr);
    CHECK(pOks->strDisplay == QStringLiteral("通过（逐个）"));
    // 区内的换算看源：源的标量是「这一个的」，区外的判定看源仍是「只是排第 1 的」
    const QVector<FieldCand> vecIn = fieldCandidates(f, pickerRegistry(), QStringLiteral("换算"), RefNeed::Numeric);
    const FieldCand* pRowIn = has(vecIn, "形状匹配", "row");
    REQUIRE(pRowIn != nullptr);
    CHECK(pRowIn->strDisplay.endsWith(QStringLiteral("（这一个的）")));
    const FieldCand* pRowOut = has(vecNum, "形状匹配", "row");
    REQUIRE(pRowOut != nullptr);
    CHECK(pRowOut->strDisplay.endsWith(QStringLiteral("（只是排第 1 的）")));
    // 区内的换算看区内的卡尺：同一个区，按原声明（单值），照列
    CHECK(has(vecIn, "卡尺", "value") != nullptr);
}


// 20260928 ZJH ⑤b：逐个写回的占位（数值 NaN、其余无效值，R7）——预览写「—」、悬停列表写「没量到 / —」，不写「nan」、不留空
TEST_CASE("⑤b 试跑值预览: 逐个写回的占位不写 nan") {
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    CHECK(scalarPreview({dNan}) == QStringLiteral("—"));
    CHECK(scalarPreview({1.5, dNan, 2.0}) == QStringLiteral("1.5, —, 2（共 3 个）"));
    CHECK(scalarPreview({QVariant()}) == QStringLiteral("—"));
    CHECK(scalarListing({0.9, dNan, QVariant(), QStringLiteral("A")}) == QStringLiteral("1：0.9\n2：没量到\n3：—\n4：A"));
}

// 20260928 ZJH ⑤b R8：结果页 / 输出页按区外读者看——区内节点的标量是多值·逐个、另有「通过（逐个）」、带回源名；
// 源自己与区外节点照原声明；不在流程里的节点给空表、源名清空（输出页是 QWidget 建不了，靠这里守它喂的东西）
TEST_CASE("⑤b 结果页 / 输出页: 区内节点按区外读者看，源与区外照原声明") {
    Flow f;
    FlowNode src = mk("形状匹配", "ShapeMatch");
    src.params.set(QStringLiteral("perInstance"), true);
    src.params.set(QStringLiteral("numMatches"), 6);
    src.params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    f.nodes << mk("图像源", "ImageSource") << src << mk("卡尺", "Caliper") << mk("判定", "Judge");
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")} << FlowEdge{QStringLiteral("形状匹配"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("判定")};
    const auto find = [](const QVector<quartz::abi::FieldDesc>& vec, const char* szName) -> const quartz::abi::FieldDesc* {
        for (const quartz::abi::FieldDesc& fd : vec) {
            if (fd.strName == QString::fromUtf8(szName)) return &fd;
        }
        return nullptr;
    };
    QString strRegion = QStringLiteral("脏值");   // 进来时的旧值必须被覆盖
    const QVector<quartz::abi::FieldDesc> vecCal = outsideViewFields(f, pickerRegistry(), QStringLiteral("卡尺"), &strRegion);
    CHECK(strRegion == QStringLiteral("形状匹配"));
    const quartz::abi::FieldDesc* pVal = find(vecCal, "value");
    REQUIRE(pVal != nullptr);
    CHECK(pVal->nType == QMetaType::QVariantList);
    CHECK(pVal->strDisplay.endsWith(QStringLiteral("（逐个）")));
    const quartz::abi::FieldDesc* pOks = find(vecCal, "oks");
    REQUIRE(pOks != nullptr);
    CHECK(pOks->strDisplay == QStringLiteral("通过（逐个）"));
    // 结果页一行：值是逐个的列表，悬停逐个列、占位写「没量到」
    QHash<QString, QVariantList> mapVals;
    mapVals.insert(QStringLiteral("卡尺.value"), {1.0, std::numeric_limits<double>::quiet_NaN()});
    const QVector<NodeResultRow> vecRows = nodeResultRows(QStringLiteral("卡尺"), vecCal, mapVals);
    const NodeResultRow* pRow = nullptr;
    for (const NodeResultRow& row : vecRows) {
        if (row.strField == QStringLiteral("value")) pRow = &row;
    }
    REQUIRE(pRow != nullptr);
    CHECK(pRow->strValue == QStringLiteral("1, —（共 2 个）"));
    CHECK(pRow->strValueTip == QStringLiteral("1：1\n2：没量到"));
    // 源自己：原声明、不带源名
    strRegion = QStringLiteral("脏值");
    const QVector<quartz::abi::FieldDesc> vecSrc = outsideViewFields(f, pickerRegistry(), QStringLiteral("形状匹配"), &strRegion);
    CHECK(strRegion.isEmpty());
    CHECK_FALSE(vecSrc.isEmpty());
    CHECK(find(vecSrc, "oks") == nullptr);
    // 区外的判定：原声明
    strRegion = QStringLiteral("脏值");
    CHECK(find(outsideViewFields(f, pickerRegistry(), QStringLiteral("判定"), &strRegion), "oks") == nullptr);
    CHECK(strRegion.isEmpty());
    // 不在流程里：空表、源名清空；不传源名指针也行
    strRegion = QStringLiteral("脏值");
    CHECK(outsideViewFields(f, pickerRegistry(), QStringLiteral("没有这个"), &strRegion).isEmpty());
    CHECK(strRegion.isEmpty());
    CHECK(find(outsideViewFields(f, pickerRegistry(), QStringLiteral("卡尺")), "oks") != nullptr);
    // 输出页置灰时那句话：说清为什么不发、在哪个区
    CHECK(instanceOutputNote(QStringLiteral("形状匹配")).startsWith(QStringLiteral("逐个结果不对外发")));
    CHECK(instanceOutputNote(QStringLiteral("形状匹配")).contains(QStringLiteral("「形状匹配」")));
}
