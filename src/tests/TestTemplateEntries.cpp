// 20261011 ZJH Q2c-T2：模板制作页清单条目的用例（设计 §3）。真实插件规格 + 手搭方案：
// 检测工位按工具流程顺序、多模板逐份；装配工位按拍照位置表列 Mark、位置工位不单独成组；按品种的 Mark 按所选品种列；键稳定、文件键净化。
#include <doctest/doctest.h>
#include "AsmTrunk.h"         // applyPositionTable、AsmTableChange
#include "AssemblyDef.h"      // AssemblyDef、AsmPosition、storeAssemblyDef
#include "BvTemplateEdit.h"   // 品种模板的构造（bvSetSlotTemplate / bvProductsText）
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateEntries.h"
#include "TemplateList.h"     // 多模板清单的序列化
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QJsonObject>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace quartz::assembly;

namespace {
// 20261011 ZJH 真实插件注册表
ToolRegistry& entriesReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
FlowNode entryNode(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}
// 20261011 ZJH 一条链：图像源 → 形状匹配（两份模板）→ 斑点 → 差分 → 分类
StationDef inspectionStation(const QString& strName) {
    StationDef st;
    st.strName = strName;
    FlowNode sm = entryNode(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"));
    TemplateItem a;
    a.strName = QStringLiteral("模板");
    a.strRefImage = QStringLiteral("assets/工位1/形状匹配.模板.ref.png");
    TemplateItem b;
    b.strName = QStringLiteral("模板2");
    b.strRefImage = QStringLiteral("assets/工位1/形状匹配.模板2.ref.png");
    sm.params.set(QStringLiteral("templates"), serializeTemplates({a, b}));
    st.flow.nodes << entryNode(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << sm << entryNode(QStringLiteral("斑点"), QStringLiteral("Blob"))
                  << entryNode(QStringLiteral("差分"), QStringLiteral("VariationCompare")) << entryNode(QStringLiteral("分类"), QStringLiteral("DlClassify"));
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")} << FlowEdge{QStringLiteral("形状匹配"), QStringLiteral("斑点")}
                  << FlowEdge{QStringLiteral("斑点"), QStringLiteral("差分")} << FlowEdge{QStringLiteral("差分"), QStringLiteral("分类")};
    return st;
}
// 20261011 ZJH 装配工位「装配1」：目标 / 对象各一个位置（点 1），品种表 A / B / C、当前品种 B
Solution assemblySolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("条目"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    AssemblyDef d;
    d.lstProducts = QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")};
    d.nProduct = 1;
    storeAssemblyDef(&st, d);
    sol.stations.push_back(st);
    for (bool bTarget : {true, false}) {
        AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
        pos.strCamera = QStringLiteral("相机1");
        pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
        pos.nPoint = 1;
        d.vecPositions.push_back(pos);
    }
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    sol.stations.push_back(inspectionStation(QStringLiteral("工位1")));
    return sol;
}
// 20261011 ZJH 某组里的条目
QVector<TemplateEntry> inGroup(const TemplateEntryList& lst, const QString& strGroupKey) {
    QVector<TemplateEntry> vec;
    for (const TemplateEntry& e : lst.vecEntries) {
        if (e.strGroupKey == strGroupKey) vec << e;
    }
    return vec;
}
}   // namespace

TEST_CASE("Q2c-T2 清单：检测工位按工具流程顺序列要训练的节点，多模板逐份，不要训练的不列") {
    Solution sol = Solution::makeEmpty(QStringLiteral("检测"));
    sol.stations.push_back(inspectionStation(QStringLiteral("工位1")));
    const TemplateEntryList lst = templateEntries(sol, entriesReg(), -1);
    REQUIRE(lst.vecEntries.size() == 4);
    CHECK(lst.vecEntries[0].strNode == QStringLiteral("形状匹配"));
    CHECK(lst.vecEntries[0].nTemplate == 0);
    CHECK(lst.vecEntries[0].strTemplate == QStringLiteral("模板"));
    CHECK(lst.vecEntries[0].eKind == TrainKind::Template);
    CHECK(lst.vecEntries[1].nTemplate == 1);
    CHECK(lst.vecEntries[1].strLabel.contains(QStringLiteral("模板2")));
    CHECK(lst.vecEntries[2].strNode == QStringLiteral("差分"));
    CHECK(lst.vecEntries[2].eKind == TrainKind::Counter);
    CHECK(lst.vecEntries[3].strNode == QStringLiteral("分类"));
    CHECK(lst.vecEntries[3].eKind == TrainKind::Package);
    for (const TemplateEntry& e : lst.vecEntries) {
        CHECK(e.strGroupKey == QStringLiteral("工位1"));
        CHECK(e.strStation == QStringLiteral("工位1"));
    }
    CHECK_FALSE(lst.bHasProductDim);   // 20261011 ZJH 纯检测：没有品种维度
}

TEST_CASE("Q2c-T2 清单：装配工位按拍照位置表列 Mark，位置工位不单独成组") {
    const Solution sol = assemblySolution();
    const TemplateEntryList lst = templateEntries(sol, entriesReg(), -1);
    const QVector<TemplateEntry> vecAsm = inGroup(lst, QStringLiteral("装配1"));
    REQUIRE(vecAsm.size() == 2);
    CHECK(vecAsm[0].strLabel.contains(QStringLiteral("左目标")));
    CHECK(vecAsm[0].strLabel.contains(QStringLiteral("目标")));
    CHECK(vecAsm[1].strLabel.contains(QStringLiteral("对象")));
    for (const TemplateEntry& e : vecAsm) {
        CHECK(e.eKind == TrainKind::BvSlot);
        CHECK(e.strNode == QStringLiteral("Mark"));
        CHECK(e.nProduct == -1);   // 20261011 ZJH 生成器出的 Mark 不分品种
        CHECK(e.nSlot == 0);
        CHECK(e.strStation != QStringLiteral("装配1"));   // 20261011 ZJH 节点在位置工位里
    }
    // 20261011 ZJH 位置工位不单独成组：组只有装配1 与工位1
    QStringList lstGroups;
    for (const TemplateEntry& e : lst.vecEntries) {
        if (!lstGroups.contains(e.strGroupKey)) lstGroups << e.strGroupKey;
    }
    CHECK(lstGroups == QStringList{QStringLiteral("装配1"), QStringLiteral("工位1")});
    CHECK_FALSE(lst.bHasProductDim);   // 20261011 ZJH 还没有按品种的 Mark
}

TEST_CASE("Q2c-T2 清单：按品种的 Mark 在所选品种下列模板 0 与已配置的候补，缺这个品种占一条") {
    Solution sol = assemblySolution();
    // 20261011 ZJH 左目标的 Mark 改成按品种：品种 A（下标 0）只有模板 0；品种 B（下标 1）模板 0 + 候补 1
    const TemplateEntryList lst0 = templateEntries(sol, entriesReg(), -1);
    const QVector<TemplateEntry> vecBefore = inGroup(lst0, QStringLiteral("装配1"));
    REQUIRE(vecBefore.size() == 2);   // 20261011 ZJH 先判长度再取值（Debug 版 Qt 越界弹模态框，进程会静默挂住）
    const QString strTargetStation = vecBefore.at(0).strStation;
    BvProductSets sets;
    QString strErr;
    const QJsonObject tpl{{QStringLiteral("refImage"), QStringLiteral("a.png")}};
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{0, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 1}, tpl, &strErr));
    StationDef* pSt = sol.station(strTargetStation);
    REQUIRE(pSt);
    FlowNode* pMark = pSt->flow.node(QStringLiteral("Mark"));
    REQUIRE(pMark);
    pMark->params.set(QStringLiteral("products"), bvProductsText(sets));
    // 20261011 ZJH 跟产线当前品种（B = 下标 1）
    const TemplateEntryList lstCur = templateEntries(sol, entriesReg(), -1);
    CHECK(lstCur.bHasProductDim);
    CHECK(lstCur.nProduct == 1);
    CHECK(lstCur.lstProducts == QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});
    QVector<TemplateEntry> vec = inGroup(lstCur, QStringLiteral("装配1"));
    REQUIRE(vec.size() == 3);   // 20261011 ZJH 左目标：模板 0 + 候补 1；左对象：不分品种一条
    CHECK(vec[0].nProduct == 1);
    CHECK(vec[0].nSlot == 0);
    CHECK(vec[1].nSlot == 1);
    CHECK(vec[1].strLabel.contains(QStringLiteral("候补 1")));
    CHECK(vec[2].nProduct == -1);
    // 20261011 ZJH 选品种 A：只有模板 0
    vec = inGroup(templateEntries(sol, entriesReg(), 0), QStringLiteral("装配1"));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].nProduct == 0);
    CHECK_FALSE(vec[0].bMissing);
    // 20261011 ZJH 选品种 C：这个节点没有它的模板——占一条、标缺
    vec = inGroup(templateEntries(sol, entriesReg(), 2), QStringLiteral("装配1"));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].nProduct == 2);
    CHECK(vec[0].bMissing);
}

TEST_CASE("Q2c-T2 清单：键稳定、文件键净化、空方案空表") {
    TemplateEntry e;
    e.strStation = QStringLiteral("装配1·左目标");
    e.strNode = QStringLiteral("Mark");
    e.nProduct = 1;
    e.nSlot = 2;
    CHECK(e.key() == QStringLiteral("装配1·左目标/Mark@p1c2"));
    CHECK(e.fileKey() == QStringLiteral("Mark@p1c2"));
    TemplateEntry m;
    m.strStation = QStringLiteral("工位1");
    m.strNode = QStringLiteral("形状匹配");
    m.nTemplate = 1;
    m.strTemplate = QStringLiteral("反面 B");
    CHECK(m.key() == QStringLiteral("工位1/形状匹配#反面 B"));
    CHECK(m.fileKey() == QStringLiteral("形状匹配#反面_B"));   // 20261011 ZJH 空白换下划线、中文保留
    CHECK(templateFileSafe(QStringLiteral("a/b:c*d?e\"f<g>h|i\\j")) == QStringLiteral("a_b_c_d_e_f_g_h_i_j"));
    CHECK(templateFileSafe(QString()) == QStringLiteral("_"));
    const Solution empty = Solution::makeEmpty(QStringLiteral("空"));
    CHECK(templateEntries(empty, entriesReg(), -1).vecEntries.isEmpty());
}

TEST_CASE("Q9b-T3 清单：装配工位的标定点照样列出来训练（它的 Mark 要训练），标签写「标定点」、不写点号") {
    Solution sol = assemblySolution();
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &d, nullptr));
    AsmPosition c = d.vecPositions.at(1);   // 20261012 ZJH 相机1 的标定点
    c.strName = QStringLiteral("针尖1");   // 20261012 ZJH 名字里不带「标定点」：用途文字才看得出来
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.strStation.clear();
    d.vecPositions.push_back(c);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    const QVector<TemplateEntry> vecAsm = inGroup(templateEntries(sol, entriesReg(), -1), QStringLiteral("装配1"));
    REQUIRE(vecAsm.size() == 3);
    const TemplateEntry& e = vecAsm.at(2);
    INFO(e.strLabel.toStdString());
    CHECK(e.strLabel.contains(QStringLiteral("针尖1")));
    CHECK(e.strLabel.contains(QStringLiteral("标定点")));
    CHECK_FALSE(e.strLabel.contains(QStringLiteral("对象")));   // 20261012 ZJH 不说成对象
    CHECK_FALSE(e.strLabel.contains(QStringLiteral("点0")));
}

TEST_CASE("Q9c-T2 entries: a part position is listed for training as name · 料 · MarkN (its point is the part Mark number, not a pairing point)") {
    Solution sol = assemblySolution();
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &d, nullptr));
    AsmPosition c = d.vecPositions.at(1);   // 20261013 ZJH 抄一行改成料（料盘相机就用相机1）
    c.strName = QStringLiteral("盘里那颗");   // 20261013 ZJH 名字里不带「料」：用途文字才看得出来
    c.eRole = AsmRole::Part;
    c.nPoint = 1;
    c.strStation.clear();
    d.vecPositions.push_back(c);
    d.sections.bPick = true;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    const QVector<TemplateEntry> vecAsm = inGroup(templateEntries(sol, entriesReg(), -1), QStringLiteral("装配1"));
    REQUIRE(vecAsm.size() == 3);
    const TemplateEntry& e = vecAsm.at(2);
    INFO(e.strLabel.toStdString());
    CHECK(e.strLabel.contains(QStringLiteral("盘里那颗")));
    CHECK(e.strLabel.contains(QStringLiteral("料")));
    CHECK(e.strLabel.contains(QStringLiteral("Mark1")));
    CHECK_FALSE(e.strLabel.contains(QStringLiteral("点1")));
}
