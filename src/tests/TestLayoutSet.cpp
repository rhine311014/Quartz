// 20260915 ZJH M8-T3（U-01）：两套画面 + 随方案存的纯逻辑层。
// 钉死的是三件事：① 哪种人看哪一套；② 旧的单份布局升级后两套都是它（老用户拖好的屏不能没了）、缺工程师屏时
// 取操作员屏、某一套坏了只有那一套回落；③ 文件名怎么从方案路径推出来、存读往返不丢东西、文件不存在不是错误
#include <doctest/doctest.h>

#include "LayoutSet.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace quartz::ui;

TEST_CASE("LayoutSet: 操作员看操作员屏，工程师与管理员看工程师屏") {
    CHECK(screenForRole(Role::Operator) == Screen::Operator);
    CHECK(screenForRole(Role::Engineer) == Screen::Engineer);
    CHECK(screenForRole(Role::Admin) == Screen::Engineer);
    CHECK(screenTitle(Screen::Operator) == QStringLiteral("操作员画面"));
    CHECK(screenTitle(Screen::Engineer) == QStringLiteral("工程师画面"));
}

TEST_CASE("LayoutSet: 出厂两套一样；改一套不影响另一套；存取往返不丢东西") {
    LayoutSet set;
    CHECK(set.layoutFor(Screen::Operator).toJson() == set.layoutFor(Screen::Engineer).toJson());
    ScreenLayout op = ScreenLayout::defaultLayout();
    op.setVisible(QLatin1String(PanelId::kTplStatus), false);   // 操作员屏不看模板状态（20261011 ZJH Q3-T3：检测出厂右下由统计改成模板状态）
    set.setLayout(Screen::Operator, op);
    REQUIRE(set.layoutFor(Screen::Operator).find(QLatin1String(PanelId::kTplStatus)));
    CHECK_FALSE(set.layoutFor(Screen::Operator).find(QLatin1String(PanelId::kTplStatus))->bVisible);
    CHECK(set.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kTplStatus))->bVisible);   // 工程师屏没被牵连

    QString strErr;
    const LayoutSet back = LayoutSet::fromJson(set.toJson(), &strErr);
    CHECK(strErr.isEmpty());
    CHECK(back.layoutFor(Screen::Operator).toJson() == set.layoutFor(Screen::Operator).toJson());
    CHECK(back.layoutFor(Screen::Engineer).toJson() == set.layoutFor(Screen::Engineer).toJson());
    CHECK(set.toJson().value(QStringLiteral("version")).toInt() == 1);
}

TEST_CASE("LayoutSet: 旧的单份布局升级——两套都取它") {
    ScreenLayout old = ScreenLayout::defaultLayout();
    old.setVisible(QLatin1String(PanelId::kProps), false);
    QString strErr;
    const LayoutSet set = LayoutSet::fromJson(old.toJson(), &strErr);   // 顶层直接是 panels
    CHECK(strErr.isEmpty());
    CHECK_FALSE(set.layoutFor(Screen::Operator).find(QLatin1String(PanelId::kProps))->bVisible);
    CHECK_FALSE(set.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kProps))->bVisible);
}

TEST_CASE("LayoutSet: 缺工程师屏取操作员屏；操作员屏坏了只有它回落出厂，工程师屏照旧") {
    ScreenLayout op = ScreenLayout::defaultLayout();
    op.setVisible(QLatin1String(PanelId::kSpc), false);
    QJsonObject obj;
    obj.insert(QStringLiteral("operator"), op.toJson());
    QString strErr;
    LayoutSet set = LayoutSet::fromJson(obj, &strErr);
    CHECK(strErr.isEmpty());
    CHECK_FALSE(set.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kSpc))->bVisible);

    // 操作员屏写坏（两块面板叠在一起）：只有它回落，工程师屏保留
    QJsonObject bad = op.toJson();
    QJsonArray arrPanels = bad.value(QStringLiteral("panels")).toArray();
    REQUIRE(arrPanels.size() >= 2);
    QJsonObject p0 = arrPanels[0].toObject();
    QJsonObject p1 = arrPanels[1].toObject();
    p1.insert(QStringLiteral("col"), p0.value(QStringLiteral("col")));
    p1.insert(QStringLiteral("row"), p0.value(QStringLiteral("row")));
    p1.insert(QStringLiteral("colSpan"), p0.value(QStringLiteral("colSpan")));
    p1.insert(QStringLiteral("rowSpan"), p0.value(QStringLiteral("rowSpan")));
    p1.insert(QStringLiteral("visible"), true);
    p0.insert(QStringLiteral("visible"), true);
    arrPanels[0] = p0;
    arrPanels[1] = p1;
    bad.insert(QStringLiteral("panels"), arrPanels);
    // 20260915 ZJH 用"藏掉参数"区分工程师屏：把缺省隐藏的日志/报警勾出来会与邻居重叠、整份被拒（那正是本设计要防的）
    ScreenLayout eng = ScreenLayout::defaultLayout();
    eng.setVisible(QLatin1String(PanelId::kProps), false);
    QJsonObject obj2;
    obj2.insert(QStringLiteral("operator"), bad);
    obj2.insert(QStringLiteral("engineer"), eng.toJson());
    set = LayoutSet::fromJson(obj2, &strErr);
    CHECK(strErr.contains(QStringLiteral("操作员画面")));
    CHECK(set.layoutFor(Screen::Operator).toJson() == ScreenLayout::defaultLayout().toJson());
    CHECK_FALSE(set.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kProps))->bVisible);
}

TEST_CASE("LayoutSet: 文件名从方案路径推出来") {
    CHECK(LayoutSet::pathForRecipe(QStringLiteral("recipes/t1_demo.json")) == QStringLiteral("recipes/t1_demo.layout.json"));
    CHECK(LayoutSet::pathForRecipe(QStringLiteral("E:/x/刹车盘.JSON")) == QStringLiteral("E:/x/刹车盘.layout.json"));
    CHECK(LayoutSet::pathForRecipe(QStringLiteral("abc")) == QStringLiteral("abc.layout.json"));
    CHECK(LayoutSet::pathForRecipe(QString()).isEmpty());
    CHECK(LayoutSet::pathForRecipe(QStringLiteral("  ")).isEmpty());
}

TEST_CASE("LayoutSet: 存读往返；文件不存在返回假且没有错误；坏 JSON 返回假且说明") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("sub/t1.layout.json"));
    LayoutSet none;
    QString strErr = QStringLiteral("x");
    CHECK_FALSE(none.load(strPath, &strErr));
    CHECK(strErr.isEmpty());

    LayoutSet set;
    ScreenLayout eng = ScreenLayout::defaultLayout();
    eng.setVisible(QLatin1String(PanelId::kStats), false);
    set.setLayout(Screen::Engineer, eng);
    REQUIRE(set.save(strPath, &strErr));   // 目录不存在会自己建
    CHECK(strErr.isEmpty());
    LayoutSet back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(strErr.isEmpty());
    CHECK_FALSE(back.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kStats))->bVisible);
    CHECK(back.layoutFor(Screen::Operator).toJson() == ScreenLayout::defaultLayout().toJson());

    QFile bad(strPath);
    REQUIRE(bad.open(QIODevice::WriteOnly | QIODevice::Truncate));
    bad.write("{ not json");
    bad.close();
    CHECK_FALSE(back.load(strPath, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// 20261011 ZJH Q3-T3「界面跟着方案变」（设计 §2.4、裁定 Q3-R5）：只换与出厂逐字一样的那套；两套各自看；不落盘（纯函数，不碰文件）
TEST_CASE("Q3-T3 adaptLayoutSetToSolution：没改过的出厂随方案换（两个方向）；人改过的那套不动；两套各自看；面板顺序不同也认出厂") {
    const QJsonObject jsInsp = ScreenLayout::defaultLayout().toJson();
    const QJsonObject jsAsm = ScreenLayout::defaultAssemblyLayout().toJson();
    // 20261011 ZJH ① 两套都是检测出厂、方案有装配工位 → 两套都换成装配出厂
    const LayoutSet a = adaptLayoutSetToSolution(LayoutSet(), true);
    CHECK(a.layoutFor(Screen::Operator).toJson() == jsAsm);
    CHECK(a.layoutFor(Screen::Engineer).toJson() == jsAsm);
    // 20261011 ZJH ② 反向：装配出厂、方案没有装配工位 → 换回检测出厂
    const LayoutSet b = adaptLayoutSetToSolution(a, false);
    CHECK(b.layoutFor(Screen::Operator).toJson() == jsInsp);
    CHECK(b.layoutFor(Screen::Engineer).toJson() == jsInsp);
    // 20261011 ZJH ③ 已经对路：原样（检测出厂 + 没有装配工位；装配出厂 + 有装配工位）
    CHECK(adaptLayoutSetToSolution(LayoutSet(), false).layoutFor(Screen::Operator).toJson() == jsInsp);
    CHECK(adaptLayoutSetToSolution(a, true).layoutFor(Screen::Engineer).toJson() == jsAsm);
    // 20261011 ZJH ④ 工程师屏人改过（判定块缩成 1 行）、操作员屏没改 → 只换操作员屏
    LayoutSet c;
    ScreenLayout eng = ScreenLayout::defaultLayout();
    REQUIRE(eng.place(QLatin1String(PanelId::kVerdict), 9, 0, 3, 1));
    c.setLayout(Screen::Engineer, eng);
    const LayoutSet ca = adaptLayoutSetToSolution(c, true);
    CHECK(ca.layoutFor(Screen::Operator).toJson() == jsAsm);
    CHECK(ca.layoutFor(Screen::Engineer).toJson() == eng.toJson());
    // 20261011 ZJH ⑤ 只改了显隐（藏掉模板状态）也算改过；多一个（哪怕隐藏的）控件实例也算改过
    LayoutSet d;
    ScreenLayout op = ScreenLayout::defaultLayout();
    op.setVisible(QLatin1String(PanelId::kTplStatus), false);
    d.setLayout(Screen::Operator, op);
    ScreenLayout eng2 = ScreenLayout::defaultLayout();
    REQUIRE(eng2.place(QLatin1String(PanelId::kRail), 0, 0, 1, 8));   // 20261011 ZJH 腾出列 1
    const QString strInst = eng2.addPanel(QLatin1String(PanelId::kNumeric), QVariantMap(), 1, 1);
    REQUIRE_FALSE(strInst.isEmpty());
    eng2.setVisible(strInst, false);
    REQUIRE(eng2.place(QLatin1String(PanelId::kRail), 0, 0, 2, 8));   // 20261011 ZJH 栏挪回原样：只多一个隐藏的实例
    d.setLayout(Screen::Engineer, eng2);
    const LayoutSet da = adaptLayoutSetToSolution(d, true);
    CHECK(da.layoutFor(Screen::Operator).toJson() == op.toJson());
    CHECK(da.layoutFor(Screen::Engineer).toJson() == eng2.toJson());
    // 20261011 ZJH ⑥ 面板顺序不同、内容一样（读回时补齐的面板排在末尾）也认作出厂
    QJsonObject jsRev = jsInsp;
    QJsonArray arr = jsRev.value(QStringLiteral("panels")).toArray();
    QJsonArray arrRev;
    for (qsizetype i = arr.size() - 1; i >= 0; --i) arrRev.push_back(arr.at(i));
    jsRev.insert(QStringLiteral("panels"), arrRev);
    QString strErr;
    LayoutSet e;
    e.setLayout(Screen::Operator, ScreenLayout::fromJson(jsRev, &strErr));
    REQUIRE(strErr.isEmpty());
    REQUIRE(e.layoutFor(Screen::Operator).toJson() != jsInsp);   // 20261011 ZJH 顺序确实不同（逐字比 JSON 认不出）
    CHECK(adaptLayoutSetToSolution(e, true).layoutFor(Screen::Operator).toJson() == jsAsm);
}

// 20261011 ZJH Q3 评审修正 M-3：升级前存的「没改过的旧出厂」（统计可见、文件里没有模板状态 / 装配看板）读回后也认作出厂
TEST_CASE("Q3 review M-3 旧出厂布局文件读回后认作出厂：纯检测换成新检测出厂、有装配工位换成装配出厂；旧出厂上动过一处的不动") {
    // 20261011 ZJH 旧出厂（Q3 之前）：统计在右下可见；模板状态、装配看板那时还没有——从 JSON 里抠掉，读回时按出厂位置补成隐藏
    ScreenLayout old = ScreenLayout::defaultLayout();
    old.setVisible(QLatin1String(PanelId::kTplStatus), false);
    old.setVisible(QLatin1String(PanelId::kStats), true);
    QJsonObject js = old.toJson();
    QJsonArray arrOld;
    for (const QJsonValue& v : js.value(QStringLiteral("panels")).toArray()) {
        const QString strId = v.toObject().value(QStringLiteral("id")).toString();
        if (strId == QLatin1String(PanelId::kTplStatus) || strId == QLatin1String(PanelId::kAsmBoard)) continue;
        arrOld.push_back(v);
    }
    js.insert(QStringLiteral("panels"), arrOld);
    QString strErr;
    const LayoutSet set = LayoutSet::fromJson(js, &strErr);   // 20261011 ZJH 单份旧格式：两套都取它
    REQUIRE(strErr.isEmpty());
    CHECK(adaptLayoutSetToSolution(set, false).layoutFor(Screen::Operator).toJson() == ScreenLayout::defaultLayout().toJson());
    CHECK(adaptLayoutSetToSolution(set, false).layoutFor(Screen::Engineer).toJson() == ScreenLayout::defaultLayout().toJson());
    CHECK(adaptLayoutSetToSolution(set, true).layoutFor(Screen::Operator).toJson() == ScreenLayout::defaultAssemblyLayout().toJson());
    // 20261011 ZJH 旧出厂上动过一处（判定块缩成 1 行）：人改过，不动
    ScreenLayout oldMoved = ScreenLayout::fromJson(js, &strErr);
    REQUIRE(strErr.isEmpty());
    REQUIRE(oldMoved.place(QLatin1String(PanelId::kVerdict), 9, 0, 3, 1));
    LayoutSet set2;
    set2.setLayout(Screen::Operator, oldMoved);
    CHECK(adaptLayoutSetToSolution(set2, true).layoutFor(Screen::Operator).toJson() == oldMoved.toJson());
}
