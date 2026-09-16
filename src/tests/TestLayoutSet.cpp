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
    op.setVisible(QLatin1String(PanelId::kStats), false);   // 操作员屏不看统计
    set.setLayout(Screen::Operator, op);
    REQUIRE(set.layoutFor(Screen::Operator).find(QLatin1String(PanelId::kStats)));
    CHECK_FALSE(set.layoutFor(Screen::Operator).find(QLatin1String(PanelId::kStats))->bVisible);
    CHECK(set.layoutFor(Screen::Engineer).find(QLatin1String(PanelId::kStats))->bVisible);   // 工程师屏没被牵连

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
