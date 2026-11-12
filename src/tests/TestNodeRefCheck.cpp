// 20260927 ZJH ②（对照猫头鹰「编辑时就校验引用」）：节点参数引用的编辑期体检。
//
// 每条规则一条正例（该报的报了）+ 反例（正常方案不误报）。随仓库发的全部方案必须零 Error——体检一上线就把
// 正常在跑的方案标红，用户会立刻学会无视它，那比不做还糟。用真实插件的规格与输出字段（PluginHost 装 build 下的 DLL）
#include <doctest/doctest.h>

#include "AsmToolRegistry.h"   // 20261010 ZJH Q1-15：装配主干的内置工具（注册表与 main 一致：插件 + 内置）
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6：cavityModelFingerprint
#include "NodeRefCheck.h"
#include "NodeRefs.h"
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>

using namespace quartz;
using namespace quartz::vision;

namespace {

ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        // 20261010 ZJH Q1-15：随仓库发的演示方案带装配工位，主干节点是进程内内置工具（main 在插件之后注册）——不注册的话它们一律「未登记」
        quartz::assembly::registerAssemblyTools(s, std::make_shared<quartz::assembly::AsmRuntimeDirectory>(), nullptr);
        bLoaded = true;
    }
    return s;
}

FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

void link(Flow& f, const QString& a, const QString& b) { f.edges << FlowEdge{a, b}; }

// 某节点某键上某种问题的条数
int countOf(const QVector<RefIssue>& vec, const QString& strNode, const QString& strKey, RefIssueCode code) {
    int n = 0;
    for (const RefIssue& i : vec) {
        if (i.strNode == strNode && i.strKey == strKey && i.code == code) ++n;
    }
    return n;
}
const RefIssue* find(const QVector<RefIssue>& vec, const QString& strNode, const QString& strKey, RefIssueCode code) {
    for (const RefIssue& i : vec) {
        if (i.strNode == strNode && i.strKey == strKey && i.code == code) return &i;
    }
    return nullptr;
}
int errorsOf(const QVector<RefIssue>& vec) {
    int n = 0;
    for (const RefIssue& i : vec) n += i.level == RefIssueLevel::Error ? 1 : 0;
    return n;
}
QString dump(const QVector<RefIssue>& vec) {
    QStringList lst;
    for (const RefIssue& i : vec) lst << QStringLiteral("%1/%2:%3").arg(i.strNode, i.strKey, i.strText);
    return lst.join(QStringLiteral(" | "));
}

// 图像源 → 卡尺（稀疏：没写 imageFrom，靠缺省读 图像源.image）
Flow basic() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺"));
    return f;
}

}   // namespace

TEST_CASE("② 引用体检: 正常流程零问题；随仓库发的全部方案零 Error（防误报）") {
    CHECK(checkNodeRefs(basic(), reg()).isEmpty());
    QDir dir(QStringLiteral(QUARTZ_REPO_RECIPES));
    REQUIRE(dir.exists());
    int nFiles = 0;
    for (const QString& strFile : dir.entryList({QStringLiteral("*.json")}, QDir::Files)) {
        Solution sol;
        QString strErr;
        if (!sol.load(dir.filePath(strFile), &strErr)) continue;   // 配方文件（*.recipe.json）走别的装法，这里只看整份方案
        ++nFiles;
        for (const StationDef& st : sol.stations) {
            const QVector<RefIssue> vec = checkNodeRefs(st.flow, reg());
            CHECK_MESSAGE(errorsOf(vec) == 0, (strFile + QStringLiteral(" / ") + st.strName + QStringLiteral(": ") + dump(vec)).toStdString());
        }
    }
    CHECK(nFiles >= 5);
}

TEST_CASE("② 引用体检: 节点不在 / 缺省占位 / 写法不对") {
    Flow f = basic();
    f.nodes[0].strName = QStringLiteral("相机A");   // 采集节点改了名：卡尺的缺省「图像源.image」悬空
    f.edges[0].strFrom = QStringLiteral("相机A");
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::DefaultPlaceholder) == 1);
    f.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机B.image"));   // 写了、但不在
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::NodeMissing) == 1);
    f.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机A"));   // 只填了节点名
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::BadShape) == 1);
    f.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机A.image "));   // 尾空格：运行期不 trim
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::Whitespace) == 1);
    f.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机A.image"));
    CHECK(checkNodeRefs(f, reg()).isEmpty());
    // 光度立体的缺省是四个「光N.image」：合并成一条占位提示，不是四条「不在流程里」
    Flow g = basic();
    g.nodes << mk(QStringLiteral("光度"), QStringLiteral("PhotometricStereo"));
    link(g, QStringLiteral("图像源"), QStringLiteral("光度"));
    vec = checkNodeRefs(g, reg());
    CHECK(countOf(vec, QStringLiteral("光度"), QStringLiteral("imageFrom"), RefIssueCode::DefaultPlaceholder) == 1);
    CHECK(countOf(vec, QStringLiteral("光度"), QStringLiteral("imageFrom"), RefIssueCode::NodeMissing) == 0);
}

TEST_CASE("② 引用体检: 执行顺序——下游与无连线排在后面都是 Error，无连线排在前面是 Warning") {
    // 图像源 → 卡尺 → 预处理；卡尺读 预处理.image（下游）
    Flow f = basic();
    f.nodes << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("预处理"));
    f.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::RunsLater);
    REQUIRE(p != nullptr);
    CHECK(p->level == RefIssueLevel::Error);
    // 图像源 → 形状匹配；PLC写 只连图像源、读 形状匹配.score：同层按名字排，「P」< 「形」，PLC写 先跑 → 读不到
    Flow g;
    g.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"));
    link(g, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(g, QStringLiteral("图像源"), QStringLiteral("PLC写"));
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"形状匹配.score\"}]"));
    vec = checkNodeRefs(g, reg());
    REQUIRE(find(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::RunsLater) != nullptr);
    CHECK(find(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::RunsLater)->level == RefIssueLevel::Error);
    // 同一搭法，名字反过来（「A匹配」排在「PLC写」前面）：只是碰巧先跑 → Warning
    g.node(QStringLiteral("形状匹配"))->strName = QStringLiteral("A匹配");
    g.edges[0].strTo = QStringLiteral("A匹配");
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"A匹配.score\"}]"));
    vec = checkNodeRefs(g, reg());
    const RefIssue* pW = find(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::Unordered);
    REQUIRE(pW != nullptr);
    CHECK(pW->level == RefIssueLevel::Warning);
    CHECK(errorsOf(vec) == 0);
}

TEST_CASE("② 引用体检: 判定规则——字段不在、种类、只填一侧（挂在空着那一侧）、填数字、自引用") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")) << mk(QStringLiteral("码"), QStringLiteral("BarCode"))
            << mk(QStringLiteral("阵列"), QStringLiteral("CaliperArray")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("图像源"), QStringLiteral("预处理"));
    link(f, QStringLiteral("图像源"), QStringLiteral("码"));
    link(f, QStringLiteral("图像源"), QStringLiteral("阵列"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("预处理"), QStringLiteral("判定"));
    link(f, QStringLiteral("码"), QStringLiteral("判定"));
    link(f, QStringLiteral("阵列"), QStringLiteral("判定"));
    FlowNode& j = *f.node(QStringLiteral("判定"));
    j.params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.widht"));      // 拼错的字段
    j.params.set(QStringLiteral("rule1Right"), QStringLiteral("预处理.image"));   // 图：要数值
    j.params.set(QStringLiteral("rule2Left"), QStringLiteral("码.text"));         // 文本：提醒
    j.params.set(QStringLiteral("rule2Right"), QStringLiteral("阵列.values"));    // 多值：错误（⑤a 起；原先提醒、运行期取第一个）
    j.params.set(QStringLiteral("rule3Left"), QStringLiteral("判定.rule1Value"));  // 读前面规则的值：放行
    j.params.set(QStringLiteral("rule3Right"), QStringLiteral("12.5"));           // 填了数字
    j.params.set(QStringLiteral("rule4Left"), QStringLiteral("判定.rule4Value"));  // 读自己这一条：读不到
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::FieldMissing) == 1);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Right"), RefIssueCode::KindMismatch) == 1);
    REQUIRE(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::KindText) != nullptr);
    CHECK(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::KindText)->level == RefIssueLevel::Warning);
    REQUIRE(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Right"), RefIssueCode::KindList) != nullptr);
    // 20260928 ZJH ⑤a：多值接单值是**错误**——运行期不再取第一个（判配置错），编辑期就要拦下来
    CHECK(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Right"), RefIssueCode::KindList)->level == RefIssueLevel::Error);
    CHECK(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Right"), RefIssueCode::KindList)->strText.contains(QStringLiteral("多个值")));
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule3Left"), RefIssueCode::SelfRef) == 0);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule3Right"), RefIssueCode::NumberLiteral) == 1);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule4Left"), RefIssueCode::SelfRef) == 1);
    // 规则 4 只填了左：20260928 ZJH ⑤a（Ruling ⑤-d）起右侧可空（空 = 拿左字段直接比上下限），不报「只填一侧」
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule4Right"), RefIssueCode::OneSided) == 0);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule4Left"), RefIssueCode::OneSided) == 0);
    // 逗号小数也算数字
    Flow g = f;
    g.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule3Right"), QStringLiteral("12,5"));
    CHECK(countOf(checkNodeRefs(g, reg()), QStringLiteral("判定"), QStringLiteral("rule3Right"), RefIssueCode::NumberLiteral) == 1);
}

TEST_CASE("② 引用体检: 发送模板、PLC 表、必填槽、依赖键藏起来的槽") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("发送"), QStringLiteral("SendResult")) << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"))
            << mk(QStringLiteral("几何"), QStringLiteral("GeoCalc")) << mk(QStringLiteral("像转"), QStringLiteral("PixelToPhysical"));   // 20261103 ZJH 原是位置修正，随它删掉换成像素转物理（同样有必填槽、按模式藏的槽）
    link(f, QStringLiteral("卡尺"), QStringLiteral("发送"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("PLC写"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("几何"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("像转"));
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("{station},{卡尺},{图像源.image},{卡尺.width}"));
    f.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺.width\"},1,{\"key\":\"\"}]"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());   // 20261103 ZJH 像转的 nodeA 空着（必填）
    CHECK(countOf(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder) == 1);   // {卡尺}
    CHECK(countOf(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::KindMismatch) == 1);          // {图像源.image}
    CHECK(countOf(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadRows) == 2);                  // 非对象行、空 key
    {
        // 两种坏行要分得开：第 2 行是「不是对象」，第 3 行是「没有填 key」（非对象行不能被当成空 key 顶替）
        QStringList lstRows;
        for (const RefIssue& i : vec) {
            if (i.strNode == QStringLiteral("PLC写") && i.code == RefIssueCode::BadRows) lstRows << i.strText;
        }
        REQUIRE(lstRows.size() == 2);
        CHECK(lstRows.at(0).contains(QStringLiteral("第 2 行不是")));
        CHECK(lstRows.at(1).contains(QStringLiteral("第 3 行没有填 key")));
    }
    CHECK(countOf(vec, QStringLiteral("几何"), QStringLiteral("nodeA"), RefIssueCode::RequiredEmpty) == 1);
    CHECK(countOf(vec, QStringLiteral("几何"), QStringLiteral("nodeB"), RefIssueCode::RequiredEmpty) == 1);
    CHECK(countOf(vec, QStringLiteral("像转"), QStringLiteral("nodeA"), RefIssueCode::RequiredEmpty) == 1);   // 20261103 ZJH 原核位置修正点 + 角度时 nodeB 必填
    // 模板缺字段策略是「留空」时，不认识的占位符只提醒
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("onMissing"), QStringLiteral("empty"));
    vec = checkNodeRefs(f, reg());
    REQUIRE(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder) != nullptr);
    CHECK(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder)->level == RefIssueLevel::Warning);
    // 像转切到不用 nodeB 的模式（单点），nodeB 里残留一个不存在的名字：面板把它藏起来了，运行期也不读——不报
    // （20261103 ZJH 原用位置修正切出点 + 角度 / 两点模式，随它删掉换成像素转物理）
    Flow g = f;
    g.node(QStringLiteral("像转"))->params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));
    g.node(QStringLiteral("像转"))->params.set(QStringLiteral("kind"), QStringLiteral("point"));
    g.node(QStringLiteral("像转"))->params.set(QStringLiteral("nodeB"), QStringLiteral("早就删掉的节点"));
    vec = checkNodeRefs(g, reg());
    CHECK(countOf(vec, QStringLiteral("像转"), QStringLiteral("nodeB"), RefIssueCode::NodeMissing) == 0);
    CHECK(countOf(vec, QStringLiteral("像转"), QStringLiteral("nodeB"), RefIssueCode::RequiredEmpty) == 0);
    // 20261103 ZJH 对照：切回两点档（nodeB 露出来），同一个残留名字就要报——证明上面不报是因为藏起来了
    g.node(QStringLiteral("像转"))->params.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));
    vec = checkNodeRefs(g, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("像转"), QStringLiteral("nodeB"), RefIssueCode::NodeMissing) == 1, dump(vec).toStdString());
}

// 20260928 ZJH ⑤a P1：多值不再静默取首——编辑期就是错误
namespace {
Flow multiFlow() {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("阵列"), QStringLiteral("CaliperArray")) << mk(QStringLiteral("码"), QStringLiteral("BarCode"))
            << mk(QStringLiteral("发送"), QStringLiteral("SendResult")) << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"))
            << mk(QStringLiteral("像转"), QStringLiteral("PixelToPhysical"))   // 20261103 ZJH 原还有一个位置修正「修正」，随它删掉
            << mk(QStringLiteral("门"), QStringLiteral("Condition"));
    link(f, QStringLiteral("图像源"), QStringLiteral("阵列"));
    link(f, QStringLiteral("图像源"), QStringLiteral("码"));
    for (const QString& strTo : {QStringLiteral("发送"), QStringLiteral("PLC写"), QStringLiteral("像转"), QStringLiteral("门")}) {
        link(f, QStringLiteral("阵列"), strTo);
        link(f, QStringLiteral("码"), strTo);
        link(f, QStringLiteral("卡尺"), strTo);
    }
    return f;
}
}   // namespace

TEST_CASE("⑤a 体检: 多值接单值是错误——模板、PLC 写表；取值字段按它读的节点查（不在用的模式不查）") {   // 20261103 ZJH 「角度字段」那半随位置修正删掉
    Flow f = multiFlow();
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("{阵列.values}"));
    f.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"阵列.values\"}]"));
    FlowNode& px = *f.node(QStringLiteral("像转"));
    px.params.set(QStringLiteral("kind"), QStringLiteral("length"));
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("阵列"));
    px.params.set(QStringLiteral("valueField"), QStringLiteral("values"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* pT = find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::KindList);
    REQUIRE_MESSAGE(pT != nullptr, dump(vec).toStdString());   // 原先模板对列表完全不查，运行期发第一个
    CHECK(pT->level == RefIssueLevel::Error);
    const RefIssue* pR = find(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::KindList);
    REQUIRE(pR != nullptr);
    CHECK(pR->level == RefIssueLevel::Error);
    CHECK(pR->strText.contains(QStringLiteral("一行只写一个")));
    const RefIssue* pV = find(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::KindList);
    REQUIRE_MESSAGE(pV != nullptr, dump(vec).toStdString());   // 原先取值字段不在任何表里，体检看不见
    CHECK(pV->level == RefIssueLevel::Error);
    CHECK(pV->strTargetNode == QStringLiteral("阵列"));
    // 取值字段接文字：运行期任何文字都当接线错误（BadInput）——这里是错误，不是提醒
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("码"));
    px.params.set(QStringLiteral("valueField"), QStringLiteral("text"));
    vec = checkNodeRefs(f, reg());
    const RefIssue* pTxt = find(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::KindMismatch);
    REQUIRE_MESSAGE(pTxt != nullptr, dump(vec).toStdString());
    CHECK(pTxt->level == RefIssueLevel::Error);
    // 字段拼错
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));
    px.params.set(QStringLiteral("valueField"), QStringLiteral("widht"));
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::FieldMissing) == 1);
    // 不在用的模式（两点）：取值字段面板藏起来、运行期也不读——不查
    px.params.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::FieldMissing) == 0);
    // 持有者停用：降为提示
    px.params.set(QStringLiteral("kind"), QStringLiteral("length"));
    px.bEnabled = false;
    vec = checkNodeRefs(f, reg());
    REQUIRE(find(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::FieldMissing) != nullptr);
    CHECK(find(vec, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::FieldMissing)->level == RefIssueLevel::Warning);
}

TEST_CASE("⑤a 体检: 条件源按元素类型收——数值 / 文字列表可以（有「第几个值」），检查项这类结构不行；文字列表配真假报错") {
    Flow f = multiFlow();
    FlowNode& g = *f.node(QStringLiteral("门"));
    g.params.set(QStringLiteral("op"), QStringLiteral("equals"));
    g.params.set(QStringLiteral("value"), QStringLiteral("1"));
    g.params.set(QStringLiteral("source"), QStringLiteral("阵列.values"));   // 数值列表：可以
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("门"), QStringLiteral("source"), RefIssueCode::KindMismatch) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("source"), RefIssueCode::KindList) == 0);
    g.params.set(QStringLiteral("source"), QStringLiteral("阵列.items"));    // 检查项：取出来是空串，静默不放行
    vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("门"), QStringLiteral("source"), RefIssueCode::KindMismatch);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());
    CHECK(p->level == RefIssueLevel::Error);
    g.params.set(QStringLiteral("source"), QStringLiteral("码.texts"));      // 文字列表配「为真」：判不了真假
    g.params.set(QStringLiteral("op"), QStringLiteral("isTrue"));
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateTextTruth) != nullptr, dump(vec).toStdString());
}

// 20261103 ZJH 原用「位置修正换到点 + 角度让角度字段开始被读」，位置修正随用户 11-03 拍板删掉，换成像素转物理换到长度档让取值字段开始被读
TEST_CASE("⑤a 提交闸: 改一个不是引用的键（像素转物理换到长度档）引出的新错误也算——按整份流程比；无关的键没有新错误") {
    Flow f = multiFlow();
    FlowNode& px = *f.node(QStringLiteral("像转"));
    px.params.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));   // 取值字段这时不在用
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("阵列"));
    px.params.set(QStringLiteral("valueField"), QStringLiteral("values"));
    CHECK(countOf(checkNodeRefs(f, reg()), QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::KindList) == 0);
    // 原先属性面板只拦引用槽的键：kind 不是引用槽，这一下直接热更新进产线
    const QVector<RefIssue> vecNew = newRefErrorsForEdit(f, QStringLiteral("像转"), QStringLiteral("kind"), QStringLiteral("length"), reg());
    CHECK_MESSAGE(find(vecNew, QStringLiteral("像转"), QStringLiteral("valueField"), RefIssueCode::KindList) != nullptr, dump(vecNew).toStdString());
    CHECK(newRefErrorsForEdit(f, QStringLiteral("像转"), QStringLiteral("unit"), QStringLiteral("mm"), reg()).isEmpty());   // 20261103 ZJH 改单位：无关的键
    // 「只填一侧」只认挂在被编辑键上的：先填右的录入，「只填了右侧」挂在空着的左侧、不是正在编辑的键——不拦
    // （20260928 ZJH ⑤a P4：右侧可空之后「只填了左」不再报，改用「先填右」来钉这条规则）
    Flow j = basic();
    j.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(j, QStringLiteral("卡尺"), QStringLiteral("判定"));
    const QVector<RefIssue> vecJ = newRefErrorsForEdit(j, QStringLiteral("判定"), QStringLiteral("rule1Right"), QStringLiteral("卡尺.value"), reg());
    CHECK_MESSAGE(countOf(vecJ, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::OneSided) == 0, dump(vecJ).toStdString());
    Flow k = j;
    k.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.value"));
    CHECK(countOf(checkNodeRefs(k, reg()), QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::OneSided) == 1);   // 体检本身照报（只是不拦这一下）
}

// 20260928 ZJH ⑤a P4：判定「多值取法」
TEST_CASE("⑤a 判定多值取法 体检: 选了取法后左字段收数值列表；结构列表报种类不对；右侧仍只收一个值；只收单值时的多值文案指路取法") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("阵列"), QStringLiteral("CaliperArray")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("图像源"), QStringLiteral("阵列"));
    link(f, QStringLiteral("阵列"), QStringLiteral("判定"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    FlowNode& j = *f.node(QStringLiteral("判定"));
    j.params.set(QStringLiteral("rule1Agg"), QStringLiteral("all"));
    j.params.set(QStringLiteral("rule1Left"), QStringLiteral("阵列.values"));   // 数值列表：可以
    j.params.set(QStringLiteral("rule2Agg"), QStringLiteral("min"));
    j.params.set(QStringLiteral("rule2Left"), QStringLiteral("阵列.items"));    // 检查项：比不了
    j.params.set(QStringLiteral("rule3Agg"), QStringLiteral("max"));
    j.params.set(QStringLiteral("rule3Left"), QStringLiteral("卡尺.value"));    // 一个数也行
    j.params.set(QStringLiteral("rule3Right"), QStringLiteral("阵列.values"));  // 右侧仍只收一个值
    j.params.set(QStringLiteral("rule4Left"), QStringLiteral("阵列.values"));   // 只收单值却给了多值
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::KindList) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::KindMismatch) == 0);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::KindMismatch) == 1);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule3Left"), RefIssueCode::KindMismatch) == 0);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule3Right"), RefIssueCode::KindList) == 1);
    const RefIssue* p4 = find(vec, QStringLiteral("判定"), QStringLiteral("rule4Left"), RefIssueCode::KindList);
    REQUIRE(p4 != nullptr);
    CHECK(p4->strText.contains(QStringLiteral("多值取法")));
    CHECK(refNeedOf(QStringLiteral("Judge"), QStringLiteral("rule1Left"), j.params, &reg()) == RefNeed::NumericOrList);
    CHECK(refNeedOf(QStringLiteral("Judge"), QStringLiteral("rule1Right"), j.params, &reg()) == RefNeed::Numeric);
    CHECK(refNeedOf(QStringLiteral("Judge"), QStringLiteral("rule4Left"), j.params, &reg()) == RefNeed::Numeric);
}

// 20260928 ZJH ⑤a P2：基准只量第一个
TEST_CASE("⑤a 基准只量第一个: 跟随节点与实例源两头提醒；找一个 / 整幅图搜索 / 不按基准摆正都不报；穿过不发基准的节点往上找") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle")) << mk(QStringLiteral("比对"), QStringLiteral("VariationCompare"))
            << mk(QStringLiteral("二级"), QStringLiteral("ShapeMatch"));
    link(f, QStringLiteral("图像源"), QStringLiteral("匹配"));
    link(f, QStringLiteral("匹配"), QStringLiteral("预处理"));   // 预处理不发基准：基准接力穿过它
    link(f, QStringLiteral("预处理"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("匹配"), QStringLiteral("找圆"));
    link(f, QStringLiteral("匹配"), QStringLiteral("比对"));
    link(f, QStringLiteral("匹配"), QStringLiteral("二级"));
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("numMatches"), 6);
    f.node(QStringLiteral("比对"))->params.set(QStringLiteral("alignByBase"), false);   // 不按基准摆正：不读基准
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* pC = find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly);
    REQUIRE_MESSAGE(pC != nullptr, dump(vec).toStdString());   // 原先：一声不吭，卡尺只量第 1 个件
    CHECK(pC->level == RefIssueLevel::Warning);
    CHECK(pC->strTargetNode == QStringLiteral("匹配"));
    CHECK(pC->strText.contains(QStringLiteral("最多找 6 个")));
    CHECK(pC->strText.contains(QStringLiteral("按分数排第 1")));
    CHECK(find(vec, QStringLiteral("找圆"), QString(), RefIssueCode::BaseFirstOnly) != nullptr);
    CHECK(countOf(vec, QStringLiteral("比对"), QString(), RefIssueCode::BaseFirstOnly) == 0);   // 关了按基准摆正
    CHECK(countOf(vec, QStringLiteral("二级"), QString(), RefIssueCode::BaseFirstOnly) == 0);   // 二级匹配缺省整幅图搜索：不看基准
    const RefIssue* pS = find(vec, QStringLiteral("匹配"), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly);
    REQUIRE(pS != nullptr);                                       // 源这头也挂一条（调参的地方是它）
    CHECK(pS->strText.contains(QStringLiteral("「卡尺」")));
    CHECK(pS->strText.contains(QStringLiteral("「找圆」")));
    // 二级匹配改成在指定区域里搜：框跟随基准，也报
    f.node(QStringLiteral("二级"))->params.set(QStringLiteral("searchMode"), QStringLiteral("roi"));
    vec = checkNodeRefs(f, reg());
    CHECK(find(vec, QStringLiteral("二级"), QString(), RefIssueCode::BaseFirstOnly) != nullptr);
    // 按行排：文案说「最上面」
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    vec = checkNodeRefs(f, reg());
    REQUIRE(find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly) != nullptr);
    CHECK(find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly)->strText.contains(QStringLiteral("最上面")));
    // 只找一个：不报
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("numMatches"), 1);
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly) == 0);
    CHECK(countOf(vec, QStringLiteral("匹配"), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly) == 0);
    // strOnly 只查一个节点：只出它持有的那条
    f.node(QStringLiteral("匹配"))->params.set(QStringLiteral("numMatches"), 6);
    vec = checkNodeRefs(f, reg(), QStringLiteral("卡尺"));
    CHECK(find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly) != nullptr);
    CHECK(countOf(vec, QStringLiteral("匹配"), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly) == 0);
    CHECK(countOf(vec, QStringLiteral("找圆"), QString(), RefIssueCode::BaseFirstOnly) == 0);   // 别的跟随节点不混进来（属性面板只看这一个）
}

// 20261103 ZJH 原还核「位置修正读多实例源不把多实例洗掉」那一半，随位置修正删掉；换成「隔着只接力、不发基准的预处理照样追到实例源」
TEST_CASE("⑤a 基准只量第一个: 灰度匹配查找个数 0 = 找全部；隔着不发基准的节点照样追到实例源；停用的源不算") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("灰度"), QStringLiteral("NccMatch"))
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob"));
    link(f, QStringLiteral("图像源"), QStringLiteral("灰度"));
    link(f, QStringLiteral("灰度"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("灰度"), QStringLiteral("预处理"));
    link(f, QStringLiteral("预处理"), QStringLiteral("斑点"));
    f.node(QStringLiteral("灰度"))->params.set(QStringLiteral("numMatches"), 0);   // 0 = 找全部（原先的判据「> 1」漏掉它）
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* pC = find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly);
    REQUIRE_MESSAGE(pC != nullptr, dump(vec).toStdString());
    CHECK(pC->strText.contains(QStringLiteral("找全部")));
    const RefIssue* pB = find(vec, QStringLiteral("斑点"), QString(), RefIssueCode::BaseFirstOnly);
    REQUIRE_MESSAGE(pB != nullptr, dump(vec).toStdString());   // 预处理不发基准、只接力：斑点的基准仍来自实例源
    CHECK(pB->strTargetNode == QStringLiteral("灰度"));
    // 停用的实例源这一轮不跑、不发基准：不报
    f.node(QStringLiteral("灰度"))->bEnabled = false;
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly) == 0);
}

TEST_CASE("② 引用体检: 停用——持有者停用全降为提示；目标停用读不到标量，出图节点转得下来的图不报") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")) << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"))
            << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("图像源"), QStringLiteral("预处理"));
    link(f, QStringLiteral("预处理"), QStringLiteral("找圆"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("找圆"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("发送"));
    f.node(QStringLiteral("找圆"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    f.node(QStringLiteral("预处理"))->bEnabled = false;   // 停用的预处理把图像源的图转发成自己的 image
    f.node(QStringLiteral("卡尺"))->bEnabled = false;     // 判定点名的卡尺停用：读不到它的 ok
    f.node(QStringLiteral("发送"))->bEnabled = false;
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("{早删了.x}"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("找圆"), QStringLiteral("imageFrom"), RefIssueCode::TargetDisabled) == 0);   // 转得下来
    REQUIRE(find(vec, QStringLiteral("判定"), QStringLiteral("useNodes"), RefIssueCode::TargetDisabled) != nullptr);
    CHECK(find(vec, QStringLiteral("判定"), QStringLiteral("useNodes"), RefIssueCode::TargetDisabled)->level == RefIssueLevel::Error);
    REQUIRE(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::NodeMissing) != nullptr);
    CHECK(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::NodeMissing)->level == RefIssueLevel::Warning);   // 持有者停用
    // 停用的景深融合：fused 不会被转发
    Flow g = basic();
    g.nodes << mk(QStringLiteral("融合"), QStringLiteral("DepthOfFieldFusion")) << mk(QStringLiteral("圆"), QStringLiteral("FindCircle"));
    link(g, QStringLiteral("图像源"), QStringLiteral("融合"));
    link(g, QStringLiteral("融合"), QStringLiteral("圆"));
    g.node(QStringLiteral("融合"))->bEnabled = false;
    g.node(QStringLiteral("融合"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    g.node(QStringLiteral("圆"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("融合.fused"));
    CHECK(countOf(checkNodeRefs(g, reg()), QStringLiteral("圆"), QStringLiteral("imageFrom"), RefIssueCode::TargetDisabled) == 1);
}

TEST_CASE("② 引用体检: 类型未登记只报一条；strOnly 只查一个节点") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("外来"), QStringLiteral("没有这个插件")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("外来"), QStringLiteral("判定"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("外来.x"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.widht"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::TypeUnregistered) == 1);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::FieldMissing) == 0);
    const QVector<RefIssue> vecOnly = checkNodeRefs(f, reg(), QStringLiteral("卡尺"));
    CHECK(vecOnly.isEmpty());
    CHECK(checkNodeRefs(f, reg(), QStringLiteral("判定")).size() == vec.size());
}

TEST_CASE("② 引用体检: 描述带持有者与参数中文名；日志行带工位与级别，不用「node X 状态:」句式") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.widht"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.width"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::FieldMissing);
    REQUIRE(p != nullptr);
    QString strLabel;   // 规格里的中文名
    for (const abi::ParamSpec& s : reg().paramSpecs(QStringLiteral("Judge"))) {
        if (s.strKey == QLatin1String("rule1Left")) strLabel = s.strLabel;
    }
    REQUIRE_FALSE(strLabel.isEmpty());
    const QString strDesc = describeRefIssue(*p, f, reg());
    CHECK(strDesc.startsWith(QStringLiteral("「判定」") + strLabel + QStringLiteral("：")));
    const QStringList lst = refIssueLogLines(QStringLiteral("工位1"), f, reg());
    REQUIRE(lst.size() == vec.size());
    CHECK(lst.first().startsWith(QStringLiteral("工位1：「判定」")));
    CHECK(lst.first().endsWith(QStringLiteral("（错误）")));
    for (const QString& s : lst) CHECK_FALSE(s.contains(QRegularExpression(QStringLiteral("node \\S+ \\w+:"))));   // 健康闸门的句式
}

TEST_CASE("② 种类守护: 每个 UnknownType 输出字段要么是坐标系 base，要么在图的白名单里") {
    // 种类判别是约定（不改 ABI）：新算子用 UnknownType 装了别的东西，这里红，逼人来登记
    const QSet<QString> setImages = {QStringLiteral("image"), QStringLiteral("albedo"), QStringLiteral("height"), QStringLiteral("nrow"),
                                     QStringLiteral("ncol"), QStringLiteral("fused"), QStringLiteral("depth"), QStringLiteral("confidence"),
                                     QStringLiteral("imageR"), QStringLiteral("imageG"), QStringLiteral("imageB")};   // 20261021 ZJH Q16c-P4：颜色提取拆三通道
    int nTypes = 0;
    for (const QString& strType : reg().typeNames()) {
        ++nTypes;
        for (const abi::FieldDesc& fd : reg().outputFields(strType)) {
            if (fd.nType != QMetaType::UnknownType) continue;
            CHECK_MESSAGE((fd.strName == QLatin1String("base") || setImages.contains(fd.strName)),
                          (strType + QLatin1Char('.') + fd.strName).toStdString());
            CHECK(fieldKindOf(fd) == (fd.strName == QLatin1String("base") ? FieldKind::Frame : FieldKind::Image));
        }
    }
    CHECK(nTypes >= 30);
}

TEST_CASE("② 按有效值改写: 没写 imageFrom 的节点改名时写成显式新键；不带注册表时照旧不动") {
    abi::ParamSet ps;   // 稀疏：没写 imageFrom，实际读 图像源.image
    CHECK(rewriteNodeRefs(QStringLiteral("Caliper"), ps, NodeNameMap{{QStringLiteral("图像源"), QStringLiteral("相机A")}}).isEmpty());
    CHECK_FALSE(ps.contains(QStringLiteral("imageFrom")));
    const QStringList lst = rewriteNodeRefs(QStringLiteral("Caliper"), ps, NodeNameMap{{QStringLiteral("图像源"), QStringLiteral("相机A")}}, &reg());
    CHECK(lst == QStringList{QStringLiteral("imageFrom")});
    CHECK(ps.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("相机A.image"));
    // 与改名无关的节点一个键都不添
    abi::ParamSet ps2;
    CHECK(rewriteNodeRefs(QStringLiteral("Caliper"), ps2, NodeNameMap{{QStringLiteral("别的"), QStringLiteral("X")}}, &reg()).isEmpty());
    CHECK(ps2.keys().isEmpty());
    // 查引用同理：稀疏卡尺按缺省引用了图像源
    Flow f = basic();
    CHECK(nodesReferencing(f, QStringLiteral("图像源")).isEmpty());
    CHECK(nodesReferencing(f, QStringLiteral("图像源"), &reg()) == QStringList{QStringLiteral("卡尺")});
    // 去模糊的 imageFrom 空串 = 读图像源
    abi::ParamSet ps3;
    ps3.set(QStringLiteral("imageFrom"), QString());
    CHECK(effectiveRefValue(QStringLiteral("Deblur"), ps3, QStringLiteral("imageFrom"), &reg()) == QStringLiteral("图像源.image"));
}

TEST_CASE("② 复查 R1: 像素转物理两点模式 nodeB 可空；末尾带点、空占位符、读空规则的值都报") {
    // C1：拟合直线 → 像素转物理（两点、nodeB 留空）是推荐用法：留空时算子读 nodeA 自己的 row1/col1/row2/col2——零错误
    Flow f = basic();
    f.nodes << mk(QStringLiteral("换算"), QStringLiteral("PixelToPhysical"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("换算"));
    f.node(QStringLiteral("换算"))->params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("换算"), QStringLiteral("nodeB"), RefIssueCode::RequiredEmpty) == 0);
    CHECK_MESSAGE(errorsOf(vec) == 0, dump(vec).toStdString());
    // nodeA 仍必填
    f.node(QStringLiteral("换算"))->params.set(QStringLiteral("nodeA"), QString());
    CHECK(countOf(checkNodeRefs(f, reg()), QStringLiteral("换算"), QStringLiteral("nodeA"), RefIssueCode::RequiredEmpty) == 1);

    // C6：「名.」漏了字段名——判定、PLC 表、单键输入图都报写法不对（原先当整节点引用跳过了字段检查）
    Flow g = basic();
    g.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"));
    link(g, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(g, QStringLiteral("卡尺"), QStringLiteral("PLC写"));
    g.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺."));
    // 20260927 ZJH ② 复查 R2（K11）：右侧填卡尺**真有**的字段（卡尺没有 width），别让无关的 FieldMissing 混进来
    g.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.value"));
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺.\"}]"));
    g.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源."));
    vec = checkNodeRefs(g, reg());
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::BadShape) == 1);
    CHECK(countOf(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadShape) == 1);
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::BadShape) == 1);
    CHECK_MESSAGE(errorsOf(vec) == 3, dump(vec).toStdString());   // 只有这三条写法错
    // K6：写法错的「图像源.」不再当成整节点目标往下查——图像源停用时不多报一条与写法无关的「停用，转发不下来」
    g.node(QStringLiteral("图像源"))->bEnabled = false;
    vec = checkNodeRefs(g, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::BadShape) == 1);
    CHECK_MESSAGE(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::TargetDisabled) == 0, dump(vec).toStdString());

    // C7：模板里的空占位符「{}」「{ }」运行期也算一个、查不到字段——缺字段策略缺省（fail）时是错误
    Flow h = basic();
    h.nodes << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    link(h, QStringLiteral("卡尺"), QStringLiteral("发送"));
    h.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("R,{station},{ },{},{卡尺.value}"));
    vec = checkNodeRefs(h, reg());
    CHECK(countOf(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder) == 2);
    CHECK_MESSAGE(errorsOf(vec) == 2, dump(vec).toStdString());   // 只有两个空占位符
    REQUIRE(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder) != nullptr);
    CHECK(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder)->level == RefIssueLevel::Error);
    CHECK(find(vec, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder)->strText.contains(QStringLiteral("空的占位符")));

    // C5：规则 2 读规则 1 的值，而规则 1 两侧都空——那个值每件都是空的
    Flow j = basic();
    j.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(j, QStringLiteral("卡尺"), QStringLiteral("判定"));
    j.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule2Left"), QStringLiteral("判定.rule1Value"));
    j.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule2Right"), QStringLiteral("卡尺.value"));
    vec = checkNodeRefs(j, reg());
    REQUIRE(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::EmptyRuleRef) != nullptr);
    CHECK(find(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::EmptyRuleRef)->level == RefIssueLevel::Error);
    // 规则 1 只要填了一侧就在算，读它不再报 EmptyRuleRef
    // 20260928 ZJH ⑤a（Ruling ⑤-d）：只填了左侧是合法写法（右侧空 = 拿左字段直接比上下限），不再报「只填一侧」——整份流程零错误
    j.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    vec = checkNodeRefs(j, reg());
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule2Left"), RefIssueCode::EmptyRuleRef) == 0);
    CHECK(countOf(vec, QStringLiteral("判定"), QStringLiteral("rule1Right"), RefIssueCode::OneSided) == 0);
    CHECK_MESSAGE(errorsOf(vec) == 0, dump(vec).toStdString());
}

TEST_CASE("② 复查 R1: 新引入的错误——之前只是提示（持有者停用）的升成错误算新引入，之前就是错误的不算") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("旧卡尺.value"));
    // 右侧要填卡尺**真有**的字段（value）：写成不存在的字段会另报一条 FieldMissing，它同样随停用降为提示、勾回后升成错误，
    // newRefErrors 把它也算新引入是对的——这条用例只想看 NodeMissing 那一条，别让第二条问题混进期望
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.value"));
    Flow fDisabled = f;
    fDisabled.node(QStringLiteral("判定"))->bEnabled = false;   // 方案里停用：同一问题降为提示
    const QVector<RefIssue> vecBefore = checkNodeRefs(fDisabled, reg());
    const QVector<RefIssue> vecAfter = checkNodeRefs(f, reg());   // 草稿里勾回启用
    // 整个流程只有这一条引用问题（右侧 卡尺.value 合法）；20260927 ZJH ④ 起停用的判定另挂一条「判定已停用」提醒（不进提交闸）
    REQUIRE(vecBefore.size() == 2);
    REQUIRE(find(vecBefore, QStringLiteral("判定"), QString(), RefIssueCode::JudgeDisabled) != nullptr);
    CHECK(find(vecBefore, QStringLiteral("判定"), QString(), RefIssueCode::JudgeDisabled)->level == RefIssueLevel::Warning);
    REQUIRE(find(vecBefore, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::NodeMissing) != nullptr);
    CHECK(find(vecBefore, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::NodeMissing)->level == RefIssueLevel::Warning);
    REQUIRE(find(vecAfter, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::NodeMissing) != nullptr);
    CHECK(find(vecAfter, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::NodeMissing)->level == RefIssueLevel::Error);
    // 身份相同、级别从提示升成错误：算新引入（原先按身份不分级别比，勾回停用节点就能不经确认带着错误上线）
    const QVector<RefIssue> vecNew = newRefErrors(vecBefore, vecAfter);
    REQUIRE(vecNew.size() == 1);
    CHECK(vecNew.at(0).code == RefIssueCode::NodeMissing);
    CHECK(vecNew.at(0).strNode == QStringLiteral("判定"));
    CHECK(vecNew.at(0).strKey == QStringLiteral("rule1Left"));
    // 之前就是错误：不算新引入；提示一律不算
    CHECK(newRefErrors(vecAfter, vecAfter).isEmpty());
    CHECK(newRefErrors({}, vecBefore).isEmpty());
}

TEST_CASE("② 复查 R2: 读别的判定的空规则值、单张输入图空着 / 带逗号、参与节点只有空白") {
    // K2：判定B 读判定A 的 rule2Value，而判定A 的规则 2 两侧都空——运行期写空列表，判定B 每件「缺字段」
    Flow f = basic();
    f.nodes << mk(QStringLiteral("判定A"), QStringLiteral("Judge")) << mk(QStringLiteral("判定B"), QStringLiteral("Judge"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定A"));
    link(f, QStringLiteral("判定A"), QStringLiteral("判定B"));
    f.node(QStringLiteral("判定A"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    f.node(QStringLiteral("判定A"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.edge1Row"));
    f.node(QStringLiteral("判定B"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("判定A.rule2Value"));
    f.node(QStringLiteral("判定B"))->params.set(QStringLiteral("rule1Right"), QStringLiteral("卡尺.value"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    REQUIRE(find(vec, QStringLiteral("判定B"), QStringLiteral("rule1Left"), RefIssueCode::EmptyRuleRef) != nullptr);
    CHECK(find(vec, QStringLiteral("判定B"), QStringLiteral("rule1Left"), RefIssueCode::EmptyRuleRef)->level == RefIssueLevel::Error);
    CHECK(find(vec, QStringLiteral("判定B"), QStringLiteral("rule1Left"), RefIssueCode::EmptyRuleRef)->strTargetNode == QStringLiteral("判定A"));
    CHECK_MESSAGE(errorsOf(vec) == 1, dump(vec).toStdString());
    // 读的是判定A 在算的规则 1：不报
    f.node(QStringLiteral("判定B"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("判定A.rule1Value"));
    CHECK_MESSAGE(errorsOf(checkNodeRefs(f, reg())) == 0, dump(checkNodeRefs(f, reg())).toStdString());

    // K13：单张输入图显式空串 / 只有空白——算子原样取值，每帧没有输入图
    Flow g = basic();
    g.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QString());
    CHECK(countOf(checkNodeRefs(g, reg()), QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::RequiredEmpty) == 1);
    g.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("  "));
    CHECK(countOf(checkNodeRefs(g, reg()), QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::RequiredEmpty) == 1);
    // K15：单张输入图带逗号——运行期整串当一个键，两项各自合法也读不到
    g.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image,图像源.image"));
    vec = checkNodeRefs(g, reg());
    CHECK(countOf(vec, QStringLiteral("卡尺"), QStringLiteral("imageFrom"), RefIssueCode::BadShape) == 1);
    CHECK_MESSAGE(errorsOf(vec) == 1, dump(vec).toStdString());
    // 反例：写成缺省那一个键照常零问题
    g.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    CHECK(checkNodeRefs(g, reg()).isEmpty());

    // K14：参与节点里只含空白的项——运行期 trim 成空节点名，每件「缺字段：.ok」
    Flow h = basic();
    h.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(h, QStringLiteral("卡尺"), QStringLiteral("判定"));
    h.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺; "));
    CHECK(countOf(checkNodeRefs(h, reg()), QStringLiteral("判定"), QStringLiteral("useNodes"), RefIssueCode::Whitespace) == 1);
    h.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral(" "));
    CHECK(countOf(checkNodeRefs(h, reg()), QStringLiteral("判定"), QStringLiteral("useNodes"), RefIssueCode::Whitespace) == 1);
    // 反例：连续分号（空串项运行期被跳过）与正常写法不报
    h.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;;"));
    CHECK(countOf(checkNodeRefs(h, reg()), QStringLiteral("判定"), QStringLiteral("useNodes"), RefIssueCode::Whitespace) == 0);
}

TEST_CASE("② 复查 R2: 同一键上再添一个不同的坏项算新引入（身份带出问题的那一项）") {
    // K3：模板里已有一个坏占位符，再加一个「{}」——原先两条身份相同，闸与留痕都当「原来就有」
    Flow f = basic();
    f.nodes << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("发送"));
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("R,{station},{fooBar}"));
    const QVector<RefIssue> vecBefore = checkNodeRefs(f, reg());
    REQUIRE(countOf(vecBefore, QStringLiteral("发送"), QStringLiteral("template"), RefIssueCode::TemplatePlaceholder) == 1);
    f.node(QStringLiteral("发送"))->params.set(QStringLiteral("template"), QStringLiteral("R,{station},{fooBar},{}"));
    const QVector<RefIssue> vecNew = newRefErrors(vecBefore, checkNodeRefs(f, reg()));
    REQUIRE(vecNew.size() == 1);
    CHECK(vecNew.at(0).code == RefIssueCode::TemplatePlaceholder);
    CHECK(vecNew.at(0).strItem.isEmpty());   // 新添的是那个空占位符
    // 原样不动：零新引入
    CHECK(newRefErrors(checkNodeRefs(f, reg()), checkNodeRefs(f, reg())).isEmpty());

    // PLC 表：上面插一行合法的，原有坏项的行号变了但不算新引入（身份按 key 原文，不按行号）
    Flow g = basic();
    g.nodes << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"));
    link(g, QStringLiteral("卡尺"), QStringLiteral("PLC写"));
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺\"}]"));
    const QVector<RefIssue> vecRowsBefore = checkNodeRefs(g, reg());
    REQUIRE(countOf(vecRowsBefore, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadShape) == 1);
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺.value\"},{\"key\":\"卡尺\"}]"));
    CHECK(newRefErrors(vecRowsBefore, checkNodeRefs(g, reg())).isEmpty());
    // 再添一个不同的坏 key：恰一条新引入
    g.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺.value\"},{\"key\":\"卡尺\"},{\"key\":\"图像源\"}]"));
    const QVector<RefIssue> vecRowsNew = newRefErrors(vecRowsBefore, checkNodeRefs(g, reg()));
    REQUIRE(vecRowsNew.size() == 1);
    CHECK(vecRowsNew.at(0).strItem == QStringLiteral("图像源"));
}

TEST_CASE("② 复查 R3: 应用前比对先按改名映射整份改写方案流程——本就写坏的项所在节点改了名，老问题不算新引入") {
    // 方案：图像源 → 卡尺 → PLC写，PLC 表里本来就有一行写坏的 key「卡尺.」（漏了字段名）
    Flow live = basic();
    live.nodes << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"));
    link(live, QStringLiteral("卡尺"), QStringLiteral("PLC写"));
    live.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"卡尺.value\"},{\"key\":\"卡尺.\"}]"));
    // 被改名的节点自己也持着一个本就写坏的引用（输入图漏了字段名）：持有者名要跟着换，不然身份对不上
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源."));
    // 草稿：卡尺改名为左卡尺（画布改名同一个改写：「卡尺.」跟着变成「左卡尺.」，出问题那一项的原文变了）
    const NodeNameMap mapRename{{QStringLiteral("卡尺"), QStringLiteral("左卡尺")}};
    Flow draft = live;
    for (FlowNode& node : draft.nodes) {
        rewriteNodeRefs(node.strType, node.params, mapRename, &reg());
        node.strName = mapRename.value(node.strName, node.strName);
    }
    for (FlowEdge& edge : draft.edges) {
        edge.strFrom = mapRename.value(edge.strFrom, edge.strFrom);
        edge.strTo = mapRename.value(edge.strTo, edge.strTo);
    }
    REQUIRE(countOf(checkNodeRefs(draft, reg()), QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadShape) == 1);          // 老问题还在
    REQUIRE(countOf(checkNodeRefs(draft, reg()), QStringLiteral("左卡尺"), QStringLiteral("imageFrom"), RefIssueCode::BadShape) == 1);   // 持有者换了名
    // 只换持有者 / 目标两个名字的老做法会把它当成新的（项原文「卡尺.」≠「左卡尺.」）；整份改写后同一身份，不算新引入
    CHECK(newRefErrorsAgainstLive(live, mapRename, draft, reg()).isEmpty());
    // 反例：草稿里真的新添一行坏 key，照样算新引入
    draft.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"),
                                                     QStringLiteral("[{\"key\":\"左卡尺.value\"},{\"key\":\"左卡尺.\"},{\"key\":\"不存在.x\"}]"));
    const QVector<RefIssue> vecNew = newRefErrorsAgainstLive(live, mapRename, draft, reg());
    REQUIRE(vecNew.size() == 1);
    CHECK(vecNew.at(0).strTargetNode == QStringLiteral("不存在"));
}

// ---- 20260927 ZJH ④ 条件跳过的编辑期体检（设计修订 v2 R13）----

TEST_CASE("④ 体检: 条件还没设（提醒）、比较值没填（错误）、文字判真假（错误）；判定停用（提醒）") {
    Flow f = basic();   // 图像源 → 卡尺
    f.nodes << mk(QStringLiteral("门"), QStringLiteral("Condition"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());   // 缺省「总是执行」
    REQUIRE(find(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateUnset) != nullptr);
    CHECK(find(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateUnset)->level == RefIssueLevel::Warning);
    CHECK_MESSAGE(errorsOf(vec) == 0, dump(vec).toStdString());
    // 等于但比较值没填：错误；不再提醒「还没设」
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("value"), RefIssueCode::GateValueEmpty) == 1);
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateUnset) == 0);
    // 条件源按标量查：文字字段（来源文件名）不报「不是数」
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("source"), RefIssueCode::KindText) == 0);
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(errorsOf(vec) == 0, dump(vec).toStdString());
    // 文字字段配「为真」：判不了真假，错误
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("isTrue"));
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateTextTruth) == 1);
    // 数值字段配「为真」：可以
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.width"));
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("门"), QStringLiteral("op"), RefIssueCode::GateTextTruth) == 0);
    // 判定停用：提醒（每件判不合格）
    Flow j = basic();
    j.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(j, QStringLiteral("卡尺"), QStringLiteral("判定"));
    j.node(QStringLiteral("判定"))->bEnabled = false;
    vec = checkNodeRefs(j, reg());
    REQUIRE(find(vec, QStringLiteral("判定"), QString(), RefIssueCode::JudgeDisabled) != nullptr);
    CHECK(find(vec, QStringLiteral("判定"), QString(), RefIssueCode::JudgeDisabled)->level == RefIssueLevel::Warning);
}

TEST_CASE("④ 体检: 汇合读分支数据报错（与引擎同一规矩）；同一支里读、读条件自己的输出不报") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("预处理A"), QStringLiteral("Preprocess")) << mk(QStringLiteral("读者"), QStringLiteral("Preprocess"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    f.node(QStringLiteral("预处理A"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理A.image"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("预处理A"));
    link(f, QStringLiteral("预处理A"), QStringLiteral("读者"));
    // 读者只从预处理A 来：也归门管，同一支里读——不报
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
    // 再从图像源连一根线过来：读者有不经过门的来路，读预处理A（归门管）——错误
    link(f, QStringLiteral("图像源"), QStringLiteral("读者"));
    vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());
    CHECK(p->level == RefIssueLevel::Error);
    CHECK(p->strText.contains(QStringLiteral("「门」")));
    // 读条件自己（几何运算点名「门」，门有不经过自己的来路吗？门就是它自己）不报：条件跑了它的输出就在。
    // 用不豁免的几何运算——发送结果 / PLC 写本就豁免汇合检查，拿它们测等于没测
    Flow g = f;
    g.nodes << mk(QStringLiteral("几何"), QStringLiteral("GeoCalc"));
    link(g, QStringLiteral("图像源"), QStringLiteral("几何"));
    link(g, QStringLiteral("门"), QStringLiteral("几何"));
    g.node(QStringLiteral("几何"))->params.set(QStringLiteral("nodeA"), QStringLiteral("门"));
    g.node(QStringLiteral("几何"))->params.set(QStringLiteral("nodeB"), QStringLiteral("图像源"));
    vec = checkNodeRefs(g, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("几何"), QStringLiteral("nodeA"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
}

TEST_CASE("④ 体检: 孤门管着 PLC 写 / 发送结果 / 全部判定——提醒后果；有同源兄弟条件（几支分流）时不报") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("发送"));   // 典型直线链：…→条件→判定→发送，条件插在链里
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* pJ = find(vec, QStringLiteral("判定"), QString(), RefIssueCode::GateStarvesOutput);
    const RefIssue* pS = find(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput);
    REQUIRE_MESSAGE(pJ != nullptr, dump(vec).toStdString());
    REQUIRE(pS != nullptr);
    CHECK(pJ->level == RefIssueLevel::Warning);
    CHECK(pS->strText.contains(QStringLiteral("收不到")));
    // 加一个同源兄弟条件（正面 / 反面分流）：按「几支分流」看待，不再提醒
    Flow g = f;
    g.nodes << mk(QStringLiteral("门2"), QStringLiteral("Condition"));
    g.node(QStringLiteral("门2"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    g.node(QStringLiteral("门2"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    g.node(QStringLiteral("门2"))->params.set(QStringLiteral("value"), QStringLiteral("b.bmp"));
    link(g, QStringLiteral("图像源"), QStringLiteral("门2"));
    vec = checkNodeRefs(g, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("判定"), QString(), RefIssueCode::GateStarvesOutput) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput) == 0);
    // 发送连到条件之外（也从图像源来）：不再被门支配，不提醒
    Flow h = f;
    link(h, QStringLiteral("图像源"), QStringLiteral("发送"));
    vec = checkNodeRefs(h, reg());
    CHECK(countOf(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput) == 0);
    // 20260928 ZJH ④ 复查 R1（终审 #7）：兄弟与引擎分组同口径——「总是执行」的、停用的同源条件不算兄弟（引擎不把它们编进组）
    Flow k = g;
    k.node(QStringLiteral("门2"))->params.set(QStringLiteral("op"), QStringLiteral("always"));
    vec = checkNodeRefs(k, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput) != nullptr, dump(vec).toStdString());
    Flow m = g;
    m.node(QStringLiteral("门2"))->bEnabled = false;
    vec = checkNodeRefs(m, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput) != nullptr, dump(vec).toStdString());
}

// 20261011 ZJH Q2d-T3：条件 → 预处理A（条件支）/ 预处理B（默认支）→ 两支汇合到读者
Flow ifElseRead() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("预处理A"), QStringLiteral("Preprocess")) << mk(QStringLiteral("预处理B"), QStringLiteral("Preprocess"))
            << mk(QStringLiteral("读者"), QStringLiteral("Preprocess"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    f.node(QStringLiteral("预处理A"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    f.node(QStringLiteral("预处理B"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("预处理A"));
    f.edges << FlowEdge{QStringLiteral("门"), QStringLiteral("预处理B"), QString::fromLatin1(kBranchElse)};
    link(f, QStringLiteral("预处理A"), QStringLiteral("读者"));
    link(f, QStringLiteral("预处理B"), QStringLiteral("读者"));
    return f;
}

TEST_CASE("Q2d-T3 体检拆门：if / else 汇合后读条件支的数据报错——门不成立时那一支不走、读不到") {
    Flow f = ifElseRead();
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理A.image"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());   // 20261011 ZJH 原先：门支配读者（两支都经过它），不报——运行时却每件配置错
    CHECK(p->level == RefIssueLevel::Error);
    CHECK(p->strText.contains(QStringLiteral("「门」")));
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理B.image"));   // 20261011 ZJH 读默认支那头：同样报
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) != nullptr, dump(vec).toStdString());
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));   // 20261011 ZJH 读门之前的：不报
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
}

TEST_CASE("Q2d-T3 体检拆门：默认支里读同一支的数据不报") {
    Flow f = ifElseRead();
    f.edges.removeIf([](const FlowEdge& e) { return e.strFrom == QStringLiteral("预处理A") && e.strTo == QStringLiteral("读者"); });   // 20261011 ZJH 读者只从默认支来
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理B.image"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
}

TEST_CASE("Q2d-T3 体检：带默认支的门不算孤门——它不放行的件走默认支，条件支上的判定 / 发送不提醒") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("发送"), QStringLiteral("SendResult"))
            << mk(QStringLiteral("兜底判定"), QStringLiteral("Judge"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("发送"));
    f.edges << FlowEdge{QStringLiteral("门"), QStringLiteral("兜底判定"), QString::fromLatin1(kBranchElse)};
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("发送"), QString(), RefIssueCode::GateStarvesOutput) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("判定"), QString(), RefIssueCode::GateStarvesOutput) == 0);
    CHECK(countOf(vec, QStringLiteral("兜底判定"), QString(), RefIssueCode::GateStarvesOutput) == 0);
}

TEST_CASE("④ 复查 R1: 「总是执行」的条件从不关门——汇合读它那一支不报（引擎永远不会让那一支不适用）；停用的照报") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("预处理A"), QStringLiteral("Preprocess")) << mk(QStringLiteral("读者"), QStringLiteral("Preprocess"));
    f.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("always"));
    f.node(QStringLiteral("预处理A"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理A.image"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("预处理A"));
    link(f, QStringLiteral("预处理A"), QStringLiteral("读者"));
    link(f, QStringLiteral("图像源"), QStringLiteral("读者"));
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
    // 停用的门每件都关（引擎 R3）：照报
    f.node(QStringLiteral("门"))->bEnabled = false;
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch) != nullptr, dump(vec).toStdString());
}

// ---------------- 20260928 ZJH ⑤b 逐个检测：体检接入（设计修订 v2 R2 / R8） ----------------
namespace {
// 图像源 → 形状匹配（逐个检测，按行排）→ 卡尺 → 换算（像素转物理，nodeA=卡尺，取 value）
Flow perInstanceFlow(bool bOn) {
    Flow f;
    FlowNode src = mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"));
    src.params.set(QStringLiteral("perInstance"), bOn);
    src.params.set(QStringLiteral("numMatches"), 6);
    src.params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    FlowNode px = mk(QStringLiteral("换算"), QStringLiteral("PixelToPhysical"));
    px.params.set(QStringLiteral("kind"), QStringLiteral("length"));
    px.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));
    px.params.set(QStringLiteral("valueField"), QStringLiteral("value"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << src << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << px;
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("换算"));
    return f;
}
}   // namespace

TEST_CASE("⑤b 体检: 开了逐个检测时区内跟随者不再报「只量第 1 个」；关着时提醒指向「逐个检测」开关") {
    QVector<RefIssue> vec = checkNodeRefs(perInstanceFlow(false), reg());
    const RefIssue* pOff = find(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly);
    REQUIRE_MESSAGE(pOff != nullptr, dump(vec).toStdString());
    CHECK(pOff->strText.contains(QStringLiteral("打开「形状匹配」的「逐个检测」")));
    const RefIssue* pSrcOff = find(vec, QStringLiteral("形状匹配"), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly);
    REQUIRE(pSrcOff != nullptr);
    CHECK(pSrcOff->strText.contains(QStringLiteral("逐个检测")));
    vec = checkNodeRefs(perInstanceFlow(true), reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("卡尺"), QString(), RefIssueCode::BaseFirstOnly) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("形状匹配"), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly) == 0);
    CHECK(errorsOf(vec) == 0);
    // 区内的换算读区内卡尺的 value（同一个区，每个里是单值）：合法，不报多值
    CHECK(countOf(vec, QStringLiteral("换算"), QStringLiteral("valueField"), RefIssueCode::KindList) == 0);
}

TEST_CASE("⑤b 体检: 区的问题以 PerInstance 进体检——判定夹在区里是错误；「只查一个节点」时只出它的") {
    Flow f = perInstanceFlow(true);
    f.nodes << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    link(f, QStringLiteral("换算"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("找圆"));   // 找圆的基准经判定接力自形状匹配 → 进区；判定夹在中间
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("判定"), QString(), RefIssueCode::PerInstance);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());
    CHECK(p->level == RefIssueLevel::Error);
    CHECK(p->strText.startsWith(QStringLiteral("逐个检测：")));
    CHECK(p->strTargetNode == QStringLiteral("形状匹配"));
    int nSame = 0;   // 同一持有者同一句话只一条
    for (const RefIssue& i : vec) nSame += (i.strNode == p->strNode && i.strText == p->strText) ? 1 : 0;
    CHECK(nSame == 1);
    const QVector<RefIssue> vecOnly = checkNodeRefs(f, reg(), QStringLiteral("找圆"));
    CHECK(countOf(vecOnly, QStringLiteral("判定"), QString(), RefIssueCode::PerInstance) == 0);
}

TEST_CASE("⑤b 体检: 重叠（一个节点跟两个源）两个源各记了一份，体检里合成一条") {
    Flow f;
    FlowNode s1 = mk(QStringLiteral("匹配1"), QStringLiteral("ShapeMatch"));
    FlowNode s2 = mk(QStringLiteral("匹配2"), QStringLiteral("NccMatch"));
    for (FlowNode* p : {&s1, &s2}) { p->params.set(QStringLiteral("perInstance"), true); p->params.set(QStringLiteral("numMatches"), 6); }
    s1.params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    FlowNode g = mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc"));
    g.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺1"));
    g.params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺2"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << s1 << s2 << mk(QStringLiteral("卡尺1"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("卡尺2"), QStringLiteral("Caliper")) << g;
    link(f, QStringLiteral("图像源"), QStringLiteral("匹配1"));
    link(f, QStringLiteral("图像源"), QStringLiteral("匹配2"));
    link(f, QStringLiteral("匹配1"), QStringLiteral("卡尺1"));
    link(f, QStringLiteral("匹配2"), QStringLiteral("卡尺2"));
    link(f, QStringLiteral("卡尺1"), QStringLiteral("几何运算"));
    link(f, QStringLiteral("卡尺2"), QStringLiteral("几何运算"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("几何运算"), QString(), RefIssueCode::PerInstance) == 1, dump(vec).toStdString());
}

TEST_CASE("⑤b 体检: 字段按读者看——区外判定只收单值时读区内标量报多值，选了多值取法合法，读 oks 合法") {
    Flow f = perInstanceFlow(true);
    FlowNode j = mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    j.params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));   // 只收单值：区外看是多值·逐个
    j.params.set(QStringLiteral("rule2Agg"), QStringLiteral("all"));
    j.params.set(QStringLiteral("rule2Left"), QStringLiteral("换算.value"));   // 多值取法：收数值列表
    j.params.set(QStringLiteral("rule3Agg"), QStringLiteral("all"));
    j.params.set(QStringLiteral("rule3Left"), QStringLiteral("卡尺.oks"));     // 逐个结论（引擎写回的，声明里没有，视图补上）
    f.nodes << j;
    link(f, QStringLiteral("换算"), QStringLiteral("判定"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p1 = find(vec, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::KindList);
    REQUIRE_MESSAGE(p1 != nullptr, dump(vec).toStdString());
    CHECK(p1->level == RefIssueLevel::Error);
    for (const QString& strKey : {QStringLiteral("rule2Left"), QStringLiteral("rule3Left")}) {
        INFO(strKey.toStdString());
        bool bErr = false;
        for (const RefIssue& i : vec) bErr = bErr || (i.strNode == QStringLiteral("判定") && i.strKey == strKey && i.level == RefIssueLevel::Error);
        CHECK_FALSE_MESSAGE(bErr, dump(vec).toStdString());
    }
    // 开关关着：同一份规则 1 合法（卡尺是单值），规则 3 读 oks 是「没有这个字段」
    Flow fOff = f;
    fOff.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("perInstance"), false);
    const QVector<RefIssue> vecOff = checkNodeRefs(fOff, reg());
    CHECK(countOf(vecOff, QStringLiteral("判定"), QStringLiteral("rule1Left"), RefIssueCode::KindList) == 0);
    CHECK(countOf(vecOff, QStringLiteral("判定"), QStringLiteral("rule3Left"), RefIssueCode::FieldMissing) == 1);
}

TEST_CASE("⑤b 体检: 「谁先跑」按引擎的执行顺序——拓扑序里排在区内节点之前、收缩后排在区后面的判定只是「碰巧先跑」提醒") {
    // 形状匹配之后同层就绪「卡尺」「尺寸判定」：卡尺(U+5361) 先；卡尺之后就绪「找圆」「尺寸判定」：尺(U+5C3A) < 找(U+627E)
    // → 拓扑序里判定排在找圆前面（按拓扑序会报「在本节点之后才跑」错误）；逐个检测区收缩后找圆紧跟卡尺、判定在后
    Flow f;
    FlowNode src = mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"));
    src.params.set(QStringLiteral("perInstance"), true);
    src.params.set(QStringLiteral("numMatches"), 6);
    src.params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    FlowNode j = mk(QStringLiteral("尺寸判定"), QStringLiteral("Judge"));
    j.params.set(QStringLiteral("rule1Agg"), QStringLiteral("all"));
    j.params.set(QStringLiteral("rule1Left"), QStringLiteral("找圆.radius"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << src << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle")) << j;
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("找圆"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("尺寸判定"));   // 判定没从找圆连线
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("尺寸判定"), QStringLiteral("rule1Left"), RefIssueCode::RunsLater) == 0, dump(vec).toStdString());
    CHECK(countOf(vec, QStringLiteral("尺寸判定"), QStringLiteral("rule1Left"), RefIssueCode::Unordered) == 1);
}

// 20260928 ZJH ⑤b P5c（设计修订 v2 R2 / R13）：固定穴位与体量的两条提醒，都挂在匹配的「查找个数」上
TEST_CASE("⑤b P5c 体检: 示教了穴位但查找个数 ≤ 穴位数提醒查不出多放的；逐个检测找全部且没穴位提醒体量") {
    const auto cavityIssues = [](const QVector<RefIssue>& vec) {
        QStringList lst;
        for (const RefIssue& is : vec) {
            if (is.code == RefIssueCode::Cavity) lst << is.strKey + QStringLiteral("|") + is.strText;
        }
        return lst;
    };
    Flow f;
    FlowNode src;
    src.strName = QStringLiteral("匹配");
    src.strType = QStringLiteral("NccMatch");
    src.params.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2},{"r":3,"c":4},{"r":5}])js"));   // 缺坐标的第 3 个不算：2 个穴
    src.params.set(QStringLiteral("numMatches"), 2);
    f.nodes << src;
    QStringList lst = cavityIssues(checkNodeRefs(f, reg()));
    REQUIRE(lst.size() == 1);
    CHECK(lst[0].startsWith(QStringLiteral("numMatches|示教了 2 个穴，查找个数只有 2")));
    CHECK(lst[0].contains(QStringLiteral("至少填 3")));
    f.nodes[0].params.set(QStringLiteral("numMatches"), 3);   // 穴位数 + 1：不提醒
    CHECK(cavityIssues(checkNodeRefs(f, reg())).isEmpty());
    f.nodes[0].params.set(QStringLiteral("numMatches"), 0);   // 找全部：不提醒（示教了穴位，不算体量那条）
    CHECK(cavityIssues(checkNodeRefs(f, reg())).isEmpty());
    f.nodes[0].params.set(QStringLiteral("perInstance"), true);   // 开了逐个检测也不算体量那条：穴位数就是上限
    CHECK(cavityIssues(checkNodeRefs(f, reg())).isEmpty());
    f.nodes[0].params.set(QStringLiteral("perInstance"), false);
    // 没示教穴位、开了逐个检测、找全部：体量提醒
    f.nodes[0].params.set(QStringLiteral("cavities"), QString());
    f.nodes[0].params.set(QStringLiteral("perInstance"), true);
    lst = cavityIssues(checkNodeRefs(f, reg()));
    REQUIRE(lst.size() == 1);
    CHECK(lst[0].startsWith(QStringLiteral("numMatches|查找个数 0 = 找全部")));
    f.nodes[0].params.set(QStringLiteral("perInstance"), false);   // 没开逐个检测：不提醒
    CHECK(cavityIssues(checkNodeRefs(f, reg())).isEmpty());
    // 停用的不查
    f.nodes[0].params.set(QStringLiteral("perInstance"), true);
    f.nodes[0].bEnabled = false;
    CHECK(cavityIssues(checkNodeRefs(f, reg())).isEmpty());
}

// 20260928 ZJH ⑤b P6（R11）：穴位是按旧模型示教的——示教时存的模型指纹与现值对不上就提醒（挂在 cavities 上）；没存指纹不下结论
TEST_CASE("⑤b P6 体检: 模型指纹对不上提醒「模型改过」，对得上或没存不提醒") {
    Flow f;
    FlowNode src;
    src.strName = QStringLiteral("匹配");
    src.strType = QStringLiteral("NccMatch");
    src.params.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2},{"r":3,"c":4}])js"));
    src.params.set(QStringLiteral("numMatches"), 3);
    src.params.set(QStringLiteral("cavityFp"), QStringLiteral("0123456789abcdef"));
    f.nodes << src;
    const auto stale = [](const QVector<RefIssue>& vec) {
        int n = 0;
        for (const RefIssue& is : vec) {
            if (is.code == RefIssueCode::Cavity && is.strKey == QStringLiteral("cavities") && is.strText.startsWith(QStringLiteral("模型改过"))) ++n;
        }
        return n;
    };
    CHECK(stale(checkNodeRefs(f, reg())) == 1);
    f.nodes[0].params.set(QStringLiteral("cavityFp"), cavityModelFingerprint(QStringLiteral("NccMatch"), f.nodes[0].params, &reg()));
    CHECK(stale(checkNodeRefs(f, reg())) == 0);
    f.nodes[0].params.set(QStringLiteral("cavityFp"), QString());   // 没存指纹（手填的穴位）：不下结论
    CHECK(stale(checkNodeRefs(f, reg())) == 0);
}

// 20261029 ZJH 全仓审核 A2-8：示教之后只拖了「模型区域」——算子按新区域重训、件落点整体偏移，体检要提醒「模型改过」。
// 原来指纹里模型区域那一段取 QVariantMap 的 toString（空串），拖了区域指纹不变，提醒永远不出
TEST_CASE("A2-8 体检: 示教后只改了模型区域，提醒「模型改过」") {
    Flow f;
    FlowNode src;   // 20261029 ZJH 一个示教了穴位的灰度匹配
    src.strName = QStringLiteral("匹配");
    src.strType = QStringLiteral("NccMatch");
    src.params.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2},{"r":3,"c":4}])js"));   // 20261029 ZJH 两个穴
    src.params.set(QStringLiteral("numMatches"), 3);   // 20261029 ZJH 查找个数大于穴位数
    src.params.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0},
                                                           {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 120.0}});   // 20261029 ZJH 示教时的区域
    f.nodes << src;
    f.nodes[0].params.set(QStringLiteral("cavityFp"), cavityModelFingerprint(QStringLiteral("NccMatch"), f.nodes[0].params, &reg()));   // 20261029 ZJH 示教时存的指纹
    const auto stale = [](const QVector<RefIssue>& vec) {   // 20261029 ZJH 「模型改过」那条的条数
        int n = 0;
        for (const RefIssue& is : vec) {
            if (is.code == RefIssueCode::Cavity && is.strKey == QStringLiteral("cavities") && is.strText.startsWith(QStringLiteral("模型改过"))) ++n;
        }
        return n;
    };
    CHECK(stale(checkNodeRefs(f, reg())) == 0);   // 20261029 ZJH 刚示教：不提醒
    f.nodes[0].params.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 40.0}, {QStringLiteral("c1"), 20.0},
                                                                  {QStringLiteral("r2"), 140.0}, {QStringLiteral("c2"), 120.0}});   // 20261029 ZJH 只拖了区域
    CHECK(stale(checkNodeRefs(f, reg())) == 1);   // 20261029 ZJH 要提醒（修前 0）
}

// 20261112 ZJH 走查三：开线前检查也报过「模型改过，穴位是按旧模型示教的」——单模板加第二份 / 改名 / 启停之后，老算法（整串 templates 进指纹）存的指纹对不上。
// 现行算法只算每份已训练模板的参考图 / 模型框 / 原点：这些操作不改指纹；真改了模型（换参考图）照旧报
TEST_CASE("walkfix3 体检: 示教后单模板转清单 / 改名 / 启停不报「模型改过」，换了参考图照报") {
    Flow f;
    FlowNode src;   // 20261112 ZJH 一个示教了穴位的形状匹配（单模板，已训练）
    src.strName = QStringLiteral("匹配");
    src.strType = QStringLiteral("ShapeMatch");
    src.params.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2},{"r":3,"c":4}])js"));
    src.params.set(QStringLiteral("numMatches"), 3);
    src.params.set(QStringLiteral("refImage"), QStringLiteral("a.png"));
    src.params.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 120.0}});
    f.nodes << src;
    f.nodes[0].params.set(QStringLiteral("cavityFp"), cavityModelFingerprint(QStringLiteral("ShapeMatch"), f.nodes[0].params, &reg()));   // 示教时存的指纹
    const auto stale = [](const QVector<RefIssue>& vec) {
        int n = 0;
        for (const RefIssue& is : vec) {
            if (is.code == RefIssueCode::Cavity && is.strKey == QStringLiteral("cavities") && is.strText.startsWith(QStringLiteral("模型改过"))) ++n;
        }
        return n;
    };
    CHECK(stale(checkNodeRefs(f, reg())) == 0);   // 刚示教：不提醒
    // 单模板收成清单第 0 份、再加一份停用的空模板；第 0 份改名、停用——都不是改模型
    const QString strRoi = QStringLiteral(R"("modelRoi":{"r1":10,"c1":20,"r2":110,"c2":120})");
    f.nodes[0].params.set(QStringLiteral("templates"), QStringLiteral(R"([{"name":"模板","on":true,"refImage":"a.png",)") + strRoi + QStringLiteral(R"(},{"name":"模板2","on":false,"refImage":"",)") + strRoi + QStringLiteral("}]"));
    CHECK(stale(checkNodeRefs(f, reg())) == 0);   // 修前 1
    f.nodes[0].params.set(QStringLiteral("templates"), QStringLiteral(R"([{"name":"改名了","on":false,"refImage":"a.png",)") + strRoi + QStringLiteral(R"(},{"name":"模板2","on":false,"refImage":"",)") + strRoi + QStringLiteral("}]"));
    CHECK(stale(checkNodeRefs(f, reg())) == 0);   // 修前 1
    // 真换了参考图：照报
    f.nodes[0].params.set(QStringLiteral("templates"), QStringLiteral(R"([{"name":"改名了","on":false,"refImage":"b.png",)") + strRoi + QStringLiteral("}]"));
    CHECK(stale(checkNodeRefs(f, reg())) == 1);
}

// 20261029 ZJH 全仓审核相邻问题（审核 S7 的编辑期一侧）：PLC 写运行期 parseRows 对 format / wordOrder 写错（大小写、别名、不是字符串）、
// scale 为 0 整表拒绝（ConfigError）；体检原来只核 key，编辑期一条都查不出，要到产线跑起来才报。两边必须同口径：缺键取缺省不报
TEST_CASE("审核 S7 体检: PLC 分配表 format / wordOrder 写错、scale 为 0 当场报 BadRows 并点名行与原文；缺键与合法写法不报") {
    Flow f = basic();                                                    // 20261029 ZJH 图像源 → 卡尺
    f.nodes << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"));  // 20261029 ZJH 再接一个 PLC 写
    link(f, QStringLiteral("卡尺"), QStringLiteral("PLC写"));
    struct Case { const char* szRows; const char* szWord; int nRow; };   // 20261029 ZJH 分配表原文、报错里要点名的原文、第几行
    const Case arrCases[] = {   // 20261029 ZJH 与 TestCommTools「审核 S7 PLC 写」运行期那组同一批写法
        {R"([{"key":"卡尺.width","format":"u16"},{"key":"卡尺.width","format":"S32"}])", "S32", 2},          // 20261029 ZJH 大小写
        {R"([{"key":"卡尺.width","format":"int32"}])", "int32", 1},                                           // 20261029 ZJH 别名
        {R"([{"key":"卡尺.width","format":"float"}])", "float", 1},                                           // 20261029 ZJH 别名
        {R"([{"key":"卡尺.width","format":"s32","wordOrder":"LowFirst"}])", "LowFirst", 1},                   // 20261029 ZJH 字序大小写
        {R"([{"key":"卡尺.width","format":"s32","wordOrder":"little"}])", "little", 1},                       // 20261029 ZJH 字序别名
        {R"([{"key":"卡尺.width","format":32}])", "32", 1},                                                   // 20261029 ZJH 不是字符串
        {R"([{"key":"卡尺.width"},{"key":"卡尺.width","scale":0}])", "scale", 2},                              // 20261029 ZJH 乘数为 0
    };
    // 20261029 ZJH 逐组：每组恰好一条 BadRows，点名第几行与写的是什么
    for (const Case& c : arrCases) {
        const std::string strCase = std::string("rows ") + c.szRows;   // 20261029 ZJH 先拼成 std::string 再交 INFO（裸 const char* 会被打成地址）
        INFO(strCase);
        f.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QString::fromUtf8(c.szRows));   // 20261029 ZJH 写进分配表
        const QVector<RefIssue> vec = checkNodeRefs(f, reg());   // 20261029 ZJH 体检
        INFO(dump(vec).toStdString());   // 20261029 ZJH 失败时看全部问题
        REQUIRE(countOf(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadRows) == 1);   // 20261029 ZJH 报了（修前 0）
        const RefIssue* pBad = find(vec, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadRows);   // 20261029 ZJH 那一条
        CHECK(pBad->level == RefIssueLevel::Error);                                        // 20261029 ZJH 运行期整表拒绝：是错误
        CHECK(pBad->strText.contains(QStringLiteral("第 %1 行").arg(c.nRow)));             // 20261029 ZJH 点名第几行
        CHECK(pBad->strText.contains(QString::fromUtf8(c.szWord)));                        // 20261029 ZJH 点名写的是什么
    }
    // 20261029 ZJH 对照：缺 format / wordOrder / scale 取缺省、合法写法、scale 不是数（运行期按缺省 1 取）——运行期都照常写，体检也不报
    f.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"),
        QStringLiteral(R"([{"key":"卡尺.width"},{"key":"卡尺.width","format":"u32","wordOrder":"lowFirst","scale":0.5},{"key":"卡尺.width","format":"f32","wordOrder":"highFirst","scale":"x"}])"));
    const QVector<RefIssue> vecOk = checkNodeRefs(f, reg());   // 20261029 ZJH 体检
    CHECK_MESSAGE(countOf(vecOk, QStringLiteral("PLC写"), QStringLiteral("rows"), RefIssueCode::BadRows) == 0, dump(vecOk).toStdString());
}

TEST_CASE("P5c 体检: 计算节点的规则——写法（JSON / 名字 / 表达式语法带行列）、标量处接多值字段报错（[k] 与汇总不报）、结构列表报种类不对、缺字段；汇合后读分支不报") {
    Flow f = basic();                                                    // 图像源 → 卡尺
    f.nodes << mk(QStringLiteral("计算"), QStringLiteral("Calc"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("计算"));
    const auto setRules = [&f](const char* sz) { f.node(QStringLiteral("计算"))->params.set(QStringLiteral("rules"), QString::fromUtf8(sz)); };
    // 正常的：标量、下标、汇总——零 Error
    setRules(R"js([{"name":"宽","expr":"{卡尺.value} > 1"},{"name":"下标","expr":"{卡尺.distances}[1] > 1"},{"name":"汇总","expr":"max({卡尺.distances}) > 1"}])js");
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(errorsOf(vec) == 0, dump(vec).toStdString());
    // 标量处接多值字段
    setRules(R"js([{"name":"多值","expr":"{卡尺.distances} > 1"}])js");
    vec = checkNodeRefs(f, reg());
    const RefIssue* pList = find(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::KindList);
    REQUIRE_MESSAGE(pList != nullptr, dump(vec).toStdString());
    CHECK(pList->strText.contains(QStringLiteral("「多值」")));
    CHECK(pList->strText.contains(QStringLiteral("[k]")));
    // 结构列表（检查项）连汇总也接不了：种类不对
    setRules(R"js([{"name":"结构","expr":"count({卡尺.items}) > 0"}])js");
    vec = checkNodeRefs(f, reg());
    const RefIssue* pStruct = find(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::KindMismatch);
    REQUIRE_MESSAGE(pStruct != nullptr, dump(vec).toStdString());
    CHECK(pStruct->strText.contains(QStringLiteral("计算规则")));        // 说的是计算规则，不是「条件」
    // 缺字段
    setRules(R"js([{"name":"缺","expr":"{卡尺.nope} > 1"}])js");
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(find(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::FieldMissing) != nullptr, dump(vec).toStdString());
    // 写法：表达式语法错带行列、缺名字、缺表达式；JSON 坏
    setRules(R"js([{"name":"坏","expr":"1 +"},{"expr":"{卡尺.value}"},{"name":"空"}])js");
    vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::BadRule) == 3, dump(vec).toStdString());
    CHECK(dump(vec).contains(QStringLiteral("第 1 行第 4 列")));
    CHECK(dump(vec).contains(QStringLiteral("缺名字")));                  // 20260929 ZJH P5e-1：措辞随公共那份解析（裁定 P5-r）
    CHECK(dump(vec).contains(QStringLiteral("缺表达式")));
    setRules("[{\"name\": ");
    vec = checkNodeRefs(f, reg());
    CHECK(countOf(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::BadRule) == 1);
    CHECK(dump(vec).contains(QStringLiteral("JSON")));
    // 汇合后读分支里的节点：计算把不适用的引用当那条不参与（同判定），不报汇合
    Flow g;
    g.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("计算"), QStringLiteral("Calc"));
    g.node(QStringLiteral("门"))->params.set(QStringLiteral("op"), QStringLiteral("equals"));
    g.node(QStringLiteral("门"))->params.set(QStringLiteral("source"), QStringLiteral("图像源.sourceFile"));
    g.node(QStringLiteral("门"))->params.set(QStringLiteral("value"), QStringLiteral("a.bmp"));
    g.node(QStringLiteral("计算"))->params.set(QStringLiteral("rules"), QStringLiteral(R"js([{"name":"宽","expr":"{卡尺.value} > 1"}])js"));
    link(g, QStringLiteral("图像源"), QStringLiteral("门"));
    link(g, QStringLiteral("门"), QStringLiteral("卡尺"));
    link(g, QStringLiteral("卡尺"), QStringLiteral("计算"));
    link(g, QStringLiteral("图像源"), QStringLiteral("计算"));
    vec = checkNodeRefs(g, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::JoinReadsBranch) == 0, dump(vec).toStdString());
}

// 20260929 ZJH P5e-1（裁定 P5-r）：体检的规则写法改由公共目录那一份解析判——与计算节点应用参数同一份：名字重复、级别拼错、
// 下限不是数、下限大于上限也在编辑期报出来（原先只查 JSON / 名字 / 表达式，这几样要跑一轮才红）
TEST_CASE("P5e 体检: 计算规则与计算节点同一份解析——名字重复 / 级别拼错 / 下限不是数 / 下限大于上限也报，一处一条") {
    Flow f = basic();                                                    // 图像源 → 卡尺
    f.nodes << mk(QStringLiteral("计算"), QStringLiteral("Calc"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("计算"));
    f.node(QStringLiteral("计算"))->params.set(QStringLiteral("rules"), QString::fromUtf8(R"js([{"name":"甲","expr":"{卡尺.value} > 1"},
        {"name":"甲","expr":"{卡尺.value} > 2"},
        {"name":"乙","expr":"{卡尺.value}","level":"warn"},
        {"name":"丙","expr":"{卡尺.value}","min":"1"},
        {"name":"丁","expr":"{卡尺.value}","min":5,"max":1},
        {"expr":"{卡尺.distances} > 1"}])js"));
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    CHECK_MESSAGE(countOf(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::BadRule) == 5, dump(vec).toStdString());
    const QString strAll = dump(vec);
    CHECK(strAll.contains(QStringLiteral("重复")));
    CHECK(strAll.contains(QStringLiteral("级别只认 NG / Warn")));
    CHECK(strAll.contains(QStringLiteral("下限（min）要是数")));
    CHECK(strAll.contains(QStringLiteral("大于上限")));
    // 别处写错（缺名字）的那条照样查引用：标量处接多值字段也报
    CHECK_MESSAGE(find(vec, QStringLiteral("计算"), QStringLiteral("rules"), RefIssueCode::KindList) != nullptr, strAll.toStdString());
}

TEST_CASE("Q2d 评审 A-M1：汇合读默认支那头，说明写「放行时读不到」；读条件支那头写「不放行时读不到」") {
    Flow f = ifElseRead();
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理B.image"));   // 20261011 ZJH 默认支那头
    QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* p = find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());
    CHECK_MESSAGE(p->strText.contains(QStringLiteral("放行时读不到")), p->strText.toStdString());
    CHECK_MESSAGE(!p->strText.contains(QStringLiteral("不放行时")), p->strText.toStdString());   // 20261011 ZJH 原来写反了
    CHECK(p->strText.contains(QStringLiteral("默认支")));
    f.node(QStringLiteral("读者"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理A.image"));   // 20261011 ZJH 条件支那头
    vec = checkNodeRefs(f, reg());
    p = find(vec, QStringLiteral("读者"), QStringLiteral("imageFrom"), RefIssueCode::JoinReadsBranch);
    REQUIRE_MESSAGE(p != nullptr, dump(vec).toStdString());
    CHECK_MESSAGE(p->strText.contains(QStringLiteral("不放行时读不到")), p->strText.toStdString());
}

TEST_CASE("Q16a 评审 A-A14 / B-I8 体检: 点集拟合的点来源要出 rows / cols 两个数值列表（接卡尺报、接斑点 / 卡尺阵列不报）；点来源与数据历史的统计值空着必须填") {
    Flow f = basic();
    f.nodes << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("阵列"), QStringLiteral("CaliperArray"))
            << mk(QStringLiteral("拟合A"), QStringLiteral("FitPoints")) << mk(QStringLiteral("拟合B"), QStringLiteral("FitPoints"))
            << mk(QStringLiteral("拟合C"), QStringLiteral("FitPoints")) << mk(QStringLiteral("拟合D"), QStringLiteral("FitPoints"))
            << mk(QStringLiteral("历史"), QStringLiteral("DataHistory"));
    link(f, QStringLiteral("图像源"), QStringLiteral("斑点"));
    link(f, QStringLiteral("图像源"), QStringLiteral("阵列"));
    for (const char* sz : {"拟合A", "拟合B", "拟合C", "拟合D"}) {
        link(f, QStringLiteral("卡尺"), QString::fromUtf8(sz));
        link(f, QStringLiteral("斑点"), QString::fromUtf8(sz));
        link(f, QStringLiteral("阵列"), QString::fromUtf8(sz));
    }
    link(f, QStringLiteral("卡尺"), QStringLiteral("历史"));
    f.node(QStringLiteral("拟合A"))->params.set(QStringLiteral("pointsFrom"), QStringLiteral("卡尺"));   // 20261021 ZJH 卡尺只出单值
    f.node(QStringLiteral("拟合B"))->params.set(QStringLiteral("pointsFrom"), QStringLiteral("斑点"));
    f.node(QStringLiteral("拟合C"))->params.set(QStringLiteral("pointsFrom"), QStringLiteral("阵列"));
    f.node(QStringLiteral("拟合D"))->params.set(QStringLiteral("pointsFrom"), QString());              // 20261021 ZJH 空着
    f.node(QStringLiteral("历史"))->params.set(QStringLiteral("valueFrom"), QString());
    const QVector<RefIssue> vec = checkNodeRefs(f, reg());
    const RefIssue* pA = find(vec, QStringLiteral("拟合A"), QStringLiteral("pointsFrom"), RefIssueCode::FieldMissing);
    REQUIRE_MESSAGE(pA != nullptr, dump(vec).toStdString());
    CHECK(pA->strText.contains(QStringLiteral("点列表")));
    CHECK(pA->level == RefIssueLevel::Error);
    CHECK(countOf(vec, QStringLiteral("拟合B"), QStringLiteral("pointsFrom"), RefIssueCode::FieldMissing) == 0);
    CHECK(countOf(vec, QStringLiteral("拟合C"), QStringLiteral("pointsFrom"), RefIssueCode::FieldMissing) == 0);
    CHECK(countOf(vec, QStringLiteral("拟合D"), QStringLiteral("pointsFrom"), RefIssueCode::RequiredEmpty) == 1);
    CHECK(countOf(vec, QStringLiteral("历史"), QStringLiteral("valueFrom"), RefIssueCode::RequiredEmpty) == 1);
}
