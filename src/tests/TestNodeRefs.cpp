// 20260925 ZJH A3b：节点参数里对别的节点的引用（NodeRefs）。
//
// 这一组钉两件事：① 每种格式都认得、改得对；② **绝不做子串替换**——「卡尺」不能改到「卡尺阵列」头上。
// 第②条是这类改写最容易写错、也最难被发现的地方：改错了不报错，只是某个节点悄悄读了另一个节点的数
#include <doctest/doctest.h>

#include "NodeRefs.h"

using namespace quartz;
using namespace quartz::vision;

namespace {
abi::ParamSet one(const QString& strKey, const QString& strValue) {
    abi::ParamSet ps;
    ps.set(strKey, strValue);
    return ps;
}
QString after(const QString& strType, const QString& strKey, const QString& strValue, const NodeNameMap& map) {
    abi::ParamSet ps = one(strKey, strValue);
    rewriteNodeRefs(strType, ps, map);
    return ps.value(strKey).toString();
}
}   // namespace

TEST_CASE("NodeRefs A3b: 每种格式都改得对，映射外的名字原样") {
    const NodeNameMap map{{QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    // 输入图键（单键 / 多键）
    CHECK(after(QStringLiteral("FindCircle"), QStringLiteral("imageFrom"), QStringLiteral("卡尺.image"), map) == QStringLiteral("卡尺 2.image"));
    CHECK(after(QStringLiteral("DepthOfFieldFusion"), QStringLiteral("imageFrom"),
                QStringLiteral("焦1.image,卡尺.image"), map) == QStringLiteral("焦1.image,卡尺 2.image"));
    // 裸节点名
    CHECK(after(QStringLiteral("GeoCalc"), QStringLiteral("nodeA"), QStringLiteral("卡尺"), map) == QStringLiteral("卡尺 2"));
    // 分号列表
    CHECK(after(QStringLiteral("Judge"), QStringLiteral("useNodes"), QStringLiteral("找圆;卡尺"), map) == QStringLiteral("找圆;卡尺 2"));
    // 规则字段；右边填的是数字时不动
    CHECK(after(QStringLiteral("Judge"), QStringLiteral("rule2Left"), QStringLiteral("卡尺.width"), map) == QStringLiteral("卡尺 2.width"));
    CHECK(after(QStringLiteral("Judge"), QStringLiteral("rule2Right"), QStringLiteral("12.5"), map) == QStringLiteral("12.5"));
    // 发送模板：只改 {名.字段}，内建占位符与普通文字不动
    CHECK(after(QStringLiteral("SendResult"), QStringLiteral("template"),
                QStringLiteral("R,{station},{result},{卡尺.width},{找圆.diameter}"), map)
          == QStringLiteral("R,{station},{result},{卡尺 2.width},{找圆.diameter}"));
    // PLC 写分配表
    const QString strRows = after(QStringLiteral("PlcWrite"), QStringLiteral("rows"),
                                  QStringLiteral(R"([{"key":"卡尺.width","format":"s32","scale":100}])"), map);
    CHECK(strRows.contains(QStringLiteral("\"卡尺 2.width\"")));
    CHECK(strRows.contains(QStringLiteral("\"scale\":100")));   // 别的字段原样保留
}

TEST_CASE("Q16a review NodeRefs: fit points and data history references follow a rename") {
    // 20261021 ZJH Q16a 评审 B §2：两个新登记的槽改名跟着变（删掉 NodeRefs.cpp 里那两行就红）
    const NodeNameMap map{{QStringLiteral("斑点"), QStringLiteral("孔")}, {QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    CHECK(after(QStringLiteral("FitPoints"), QStringLiteral("pointsFrom"), QStringLiteral("斑点"), map) == QStringLiteral("孔"));
    CHECK(after(QStringLiteral("DataHistory"), QStringLiteral("valueFrom"), QStringLiteral("卡尺.value"), map) == QStringLiteral("卡尺 2.value"));
    CHECK(after(QStringLiteral("FitPoints"), QStringLiteral("pointsFrom"), QStringLiteral("斑点阵列"), map) == QStringLiteral("斑点阵列"));   // 20261021 ZJH 整词
}

TEST_CASE("NodeRefs A3b: **整词**替换——「卡尺」绝不改到「卡尺阵列」头上") {
    const NodeNameMap map{{QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    CHECK(after(QStringLiteral("FindCircle"), QStringLiteral("imageFrom"), QStringLiteral("卡尺阵列.image"), map) == QStringLiteral("卡尺阵列.image"));
    CHECK(after(QStringLiteral("GeoCalc"), QStringLiteral("nodeA"), QStringLiteral("卡尺阵列"), map) == QStringLiteral("卡尺阵列"));
    CHECK(after(QStringLiteral("Judge"), QStringLiteral("useNodes"), QStringLiteral("卡尺阵列;大卡尺"), map) == QStringLiteral("卡尺阵列;大卡尺"));
    CHECK(after(QStringLiteral("SendResult"), QStringLiteral("template"), QStringLiteral("{卡尺阵列.width}"), map) == QStringLiteral("{卡尺阵列.width}"));
}

TEST_CASE("NodeRefs A3b: 键只在登记了它的算子上认——别的算子同名键不碰") {
    // 20260925 ZJH 形状匹配有个 templates（复数、JSON），发送结果的 template 是报文模板——
    // 按键名一刀切会把不相干的参数也拿去改。登记表按（类型, 键）认
    const NodeNameMap map{{QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    CHECK(after(QStringLiteral("ShapeMatch"), QStringLiteral("template"), QStringLiteral("{卡尺.width}"), map) == QStringLiteral("{卡尺.width}"));
    CHECK(after(QStringLiteral("Caliper"), QStringLiteral("nodeA"), QStringLiteral("卡尺"), map) == QStringLiteral("卡尺"));
}

TEST_CASE("NodeRefs A3b: 没被引用时一个字节都不动（不把空白、JSON 格式「规范化」成改过的样子）") {
    const NodeNameMap map{{QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    abi::ParamSet ps = one(QStringLiteral("rows"), QStringLiteral("[ {\"key\" : \"找圆.diameter\"} ]"));
    CHECK(rewriteNodeRefs(QStringLiteral("PlcWrite"), ps, map).isEmpty());
    CHECK(ps.value(QStringLiteral("rows")).toString() == QStringLiteral("[ {\"key\" : \"找圆.diameter\"} ]"));
    abi::ParamSet ps2 = one(QStringLiteral("useNodes"), QStringLiteral(" 找圆 ; 判定 "));
    CHECK(rewriteNodeRefs(QStringLiteral("Judge"), ps2, map).isEmpty());
    CHECK(ps2.value(QStringLiteral("useNodes")).toString() == QStringLiteral(" 找圆 ; 判定 "));
    // 坏 JSON：原样返回，这里不是校验 JSON 的地方
    abi::ParamSet ps3 = one(QStringLiteral("rows"), QStringLiteral("[{坏"));
    CHECK(rewriteNodeRefs(QStringLiteral("PlcWrite"), ps3, map).isEmpty());
}

TEST_CASE("NodeRefs A3b: 查谁引用了某个节点（删除前点名、改名同步用）") {
    Flow f;
    auto add = [&](const QString& strName, const QString& strType, const QString& strKey, const QString& strValue) {
        FlowNode n;
        n.strName = strName;
        n.strType = strType;
        if (!strKey.isEmpty()) n.params.set(strKey, strValue);
        f.nodes.push_back(n);
    };
    add(QStringLiteral("卡尺"), QStringLiteral("Caliper"), QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    add(QStringLiteral("判定"), QStringLiteral("Judge"), QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    add(QStringLiteral("发送"), QStringLiteral("SendResult"), QStringLiteral("template"), QStringLiteral("{卡尺.width}"));
    add(QStringLiteral("卡尺阵列"), QStringLiteral("CaliperArray"), QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    const QStringList lst = nodesReferencing(f, QStringLiteral("卡尺"));
    CHECK(lst == QStringList{QStringLiteral("判定"), QStringLiteral("发送")});
    CHECK(nodesReferencing(f, QStringLiteral("图像源")) == QStringList{QStringLiteral("卡尺"), QStringLiteral("卡尺阵列")});
    CHECK(nodesReferencing(f, QStringLiteral("没人用")).isEmpty());
}

TEST_CASE("P3 复查 R14: 结果表的键改名——按最后一个点切，节点名带点也不误伤") {
    // 本节点的键：换前缀
    CHECK(renamedResultKey(QStringLiteral("卡尺.edgePos"), QStringLiteral("卡尺"), QStringLiteral("主卡尺")) == QStringLiteral("主卡尺.edgePos"));
    // 「卡尺.左」是另一个节点（名字带点）：改「卡尺」碰不到它——原先 startsWith("卡尺.") 会把它搬成「主卡尺.左.edgePos」
    CHECK(renamedResultKey(QStringLiteral("卡尺.左.edgePos"), QStringLiteral("卡尺"), QStringLiteral("主卡尺")).isEmpty());
    // 改的正是带点的那个节点：整段节点名换掉
    CHECK(renamedResultKey(QStringLiteral("卡尺.左.edgePos"), QStringLiteral("卡尺.左"), QStringLiteral("左卡尺")) == QStringLiteral("左卡尺.edgePos"));
    // 整词：「卡尺阵列」不是「卡尺」
    CHECK(renamedResultKey(QStringLiteral("卡尺阵列.width"), QStringLiteral("卡尺"), QStringLiteral("主卡尺")).isEmpty());
    // 不是「名.字段」形状：不动
    CHECK(renamedResultKey(QStringLiteral("卡尺"), QStringLiteral("卡尺"), QStringLiteral("主卡尺")).isEmpty());
    CHECK(renamedResultKey(QStringLiteral(".edgePos"), QString(), QStringLiteral("主卡尺")).isEmpty());
}

// 20260927 ZJH ②：列出一个值里引用了哪些「节点[.字段]」——给编辑期引用体检用，解析必须与改写同一套
namespace {
QStringList flat(const QVector<NodeRefTarget>& vec) {
    QStringList lst;
    for (const NodeRefTarget& t : vec) lst << (t.strField.isEmpty() ? t.strNode : t.strNode + QLatin1Char('|') + t.strField);
    return lst;
}
}   // namespace

TEST_CASE("② refsIn: 各格式列出引用，与改写同一套解析") {
    CHECK(flat(refsIn(NodeRefFormat::FieldRef, QStringLiteral(" 卡尺.width "))) == QStringList{QStringLiteral("卡尺|width")});
    CHECK(flat(refsIn(NodeRefFormat::FieldRef, QStringLiteral("卡尺.左.edgePos"))) == QStringList{QStringLiteral("卡尺.左|edgePos")});   // 按最后一个点切
    CHECK(refsIn(NodeRefFormat::FieldRef, QString()).isEmpty());
    CHECK(refsIn(NodeRefFormat::FieldRef, QStringLiteral("12")).isEmpty());   // 不是「名.字段」形状
    CHECK(flat(refsIn(NodeRefFormat::FieldRef, QStringLiteral("12.5"))) == QStringList{QStringLiteral("12|5")});   // 形状上是引用：当不当常数由调用方判
    CHECK(flat(refsIn(NodeRefFormat::FieldRefList, QStringLiteral("相机A.image, 相机B.image"))) ==
          QStringList({QStringLiteral("相机A|image"), QStringLiteral("相机B|image")}));
    CHECK(flat(refsIn(NodeRefFormat::BareName, QStringLiteral(" 找圆1 "))) == QStringList{QStringLiteral("找圆1")});
    CHECK(refsIn(NodeRefFormat::BareName, QStringLiteral("  ")).isEmpty());
    CHECK(flat(refsIn(NodeRefFormat::NameList, QStringLiteral("卡尺; ;找圆"))) == QStringList({QStringLiteral("卡尺"), QStringLiteral("找圆")}));
    CHECK(flat(refsIn(NodeRefFormat::Template, QStringLiteral("{station},{卡尺.width},{seq},{找圆.radius}"))) ==
          QStringList({QStringLiteral("卡尺|width"), QStringLiteral("找圆|radius")}));   // 内建占位符没有点：跳过
    CHECK(flat(refsIn(NodeRefFormat::JsonRowsKey, QStringLiteral("[{\"key\":\"找圆.diameter\",\"scale\":100},{\"key\":\"\"}]"))) ==
          QStringList{QStringLiteral("找圆|diameter")});
    CHECK(refsIn(NodeRefFormat::JsonRowsKey, QStringLiteral("[{坏")).isEmpty());   // 坏 JSON：不在这里报
    // 列出的每个节点，改写时也一定改得到（同一套解析）
    const QString strTpl = QStringLiteral("{卡尺.width}|{卡尺阵列.values}");
    for (const NodeRefTarget& t : refsIn(NodeRefFormat::Template, strTpl)) {
        CHECK(after(QStringLiteral("SendResult"), QStringLiteral("template"), strTpl, NodeNameMap{{t.strNode, QStringLiteral("X")}}) != strTpl);
    }
}

TEST_CASE("② refSlotsFor: 通用槽（输入图键）加本类型登记的槽") {
    QStringList lstKeys;
    for (const NodeRefSlot& s : refSlotsFor(QStringLiteral("Judge"))) lstKeys << s.strKey;
    CHECK(lstKeys.contains(QStringLiteral("imageFrom")));
    CHECK(lstKeys.contains(QStringLiteral("useNodes")));
    CHECK(lstKeys.contains(QStringLiteral("rule4Right")));
    CHECK_FALSE(lstKeys.contains(QStringLiteral("nodeA")));   // 几何运算的槽不属于判定
}

TEST_CASE("P5c NodeRefs：计算节点的规则——表达式里的 {名.字段} 整词改名、文字里的花括号不碰、没改时一个字节不动、坏 JSON 原样；refsIn / refItemsIn 列出引用；登记槽") {
    const NodeNameMap map{{QStringLiteral("卡尺"), QStringLiteral("卡尺 2")}};
    const QString strRules = QStringLiteral(R"js([{"name":"间距","expr":"abs({卡尺.x} - {卡尺阵列.x}) + max({卡尺.w})","max":5},{"name":"码","expr":"regex({读码.text}, '{卡尺.x}')"}])js");
    const QString strAfter = after(QStringLiteral("Calc"), QStringLiteral("rules"), strRules, map);
    CHECK(strAfter.contains(QStringLiteral("abs({卡尺 2.x} - {卡尺阵列.x})")));   // 整词：卡尺阵列不动
    CHECK(strAfter.contains(QStringLiteral("max({卡尺 2.w})")));
    CHECK(strAfter.contains(QStringLiteral("'{卡尺.x}'")));                         // 文字里的花括号不碰
    CHECK(strAfter.contains(QStringLiteral("\"max\":5")));                          // 别的键原样
    const QString strUntouched = QStringLiteral(R"js([ {"name": "a", "expr": "{找圆.r} > 1"} ])js");
    CHECK(after(QStringLiteral("Calc"), QStringLiteral("rules"), strUntouched, map) == strUntouched);   // 没被引用：一个字节都不动
    CHECK(after(QStringLiteral("Calc"), QStringLiteral("rules"), QStringLiteral("[{\"name\": "), map) == QStringLiteral("[{\"name\": "));   // 坏 JSON 原样
    const QVector<NodeRefTarget> vec = refsIn(NodeRefFormat::JsonRowsExpr, strRules);
    REQUIRE(vec.size() == 4);                                                         // 卡尺.x、卡尺阵列.x、卡尺.w、读码.text（文字里的不算）
    CHECK(vec[0].strNode == QStringLiteral("卡尺"));
    CHECK(vec[0].strField == QStringLiteral("x"));
    CHECK(vec[1].strNode == QStringLiteral("卡尺阵列"));
    CHECK(vec[3].strNode == QStringLiteral("读码"));
    CHECK(vec[3].strField == QStringLiteral("text"));
    CHECK(refItemsIn(NodeRefFormat::JsonRowsExpr, strRules)
          == QStringList{QStringLiteral("卡尺.x"), QStringLiteral("卡尺阵列.x"), QStringLiteral("卡尺.w"), QStringLiteral("读码.text")});
    CHECK(refsIn(NodeRefFormat::JsonRowsExpr, QStringLiteral("oops")).isEmpty());
    bool bFound = false;
    for (const NodeRefSlot& s : refSlotsFor(QStringLiteral("Calc"))) {
        if (s.strKey != QStringLiteral("rules")) continue;
        bFound = true;
        CHECK(s.format == NodeRefFormat::JsonRowsExpr);
    }
    CHECK(bFound);
}

// 20261102 ZJH P4-4（用户 11-01 现场走查第 4 条）：图像源「图片路径」在图片文件夹来源下按选目录摆——属性表与工作区共用的这一条规则
TEST_CASE("P4-4 effectiveParamType: the image source path is a folder while the source is folder, a file otherwise; other keys keep their spec type") {
    abi::ParamSpec file;                         // 20261102 ZJH 图像源的「图片路径」：规格写 File
    file.strKey = QStringLiteral("imageFile");   // 20261102 ZJH 键
    file.type = abi::ParamType::File;   // 20261102 ZJH 规格类型
    CHECK(effectiveParamType(file, one(QStringLiteral("source"), QStringLiteral("folder"))) == abi::ParamType::Folder);   // 20261102 ZJH 文件夹来源：选目录
    CHECK(effectiveParamType(file, one(QStringLiteral("source"), QStringLiteral("file"))) == abi::ParamType::File);       // 20261102 ZJH 单张图片：选文件
    CHECK(effectiveParamType(file, abi::ParamSet()) == abi::ParamType::File);                                            // 20261102 ZJH 缺键 = 相机采集：照规格
    abi::ParamSpec other = file;                 // 20261102 ZJH 别的 File 键：不受来源影响
    other.strKey = QStringLiteral("modelFile");   // 20261102 ZJH 换个键
    CHECK(effectiveParamType(other, one(QStringLiteral("source"), QStringLiteral("folder"))) == abi::ParamType::File);
    abi::ParamSpec text;                         // 20261102 ZJH 同名但不是 File 型：照规格（只改 File 型）
    text.strKey = QStringLiteral("imageFile");   // 20261102 ZJH 同名键
    text.type = abi::ParamType::Text;   // 20261102 ZJH 文字型
    CHECK(effectiveParamType(text, one(QStringLiteral("source"), QStringLiteral("folder"))) == abi::ParamType::Text);
}
