// 20261019 ZJH Q14a 操作员界面设计器的编辑会话（设计 R3 / R4 / R7 / R9 / R10）。
// 设计页只把鼠标与按键翻译成 UiEditSession 的调用，于是「拖到这里行不行」「粘贴之后编号是什么」「撤销回到哪」都在这里钉：
// 插入（吸网格、缺省尺寸、贴边夹回、单例拒）、选中（Ctrl 加减、主控件是最后选的、拉框、命中最上面的）、拖完一步撤销、方向键按像素、
// 属性改几何守最小尺寸、层次四种、对齐、剪贴（新编号、每次再错一格、内建面板跳过并点名）、属性收拾、视图增删改名与运行视图、
// 工作区尺寸与背景、撤销 / 重做（回到当时的视图与选中、新改动清重做、网格不进撤销）、恢复出厂、遮挡提示、撤销上限
#include <doctest/doctest.h>

#include "UiCatalog.h"
#include "UiEditSession.h"
#include "UiI18n.h"   // 20261019 ZJH Q14g：译文

using namespace quartz::ui;

namespace {

// 20261019 ZJH 只有一个空视图（1200 × 800）的文档，三种角色都看它
UiDoc oneViewDoc() {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("view1");
    v.strName = QStringLiteral("主");
    doc.vecViews = {v};
    doc.arrRunViews = {v.strId, v.strId, v.strId};
    return doc;   // 20261019 ZJH 返回文档（网格缺省 10、吸附开）
}

// 20261019 ZJH 往文档第一个视图里放一个控件（属性取缺省）
void put(UiDoc* pDoc, const char* szId, const char* szKind, const QRect& rc) {
    pDoc->vecViews[0].vecWidgets << UiWidget{QLatin1String(szId), QLatin1String(szKind), rc, uiDefaultProps(QLatin1String(szKind))};
}

QRect rectOf(const UiEditSession& s, const char* szId) {
    const UiWidget* w = s.currentView().find(QLatin1String(szId));
    return w ? w->rc : QRect();   // 20261019 ZJH 没有返回空矩形
}

QStringList idsOf(const UiEditSession& s) {
    QStringList lst;   // 20261019 ZJH 当前视图的编号（按 Z 顺序）
    for (const UiWidget& w : s.currentView().vecWidgets) lst << w.strId;
    return lst;
}

}   // namespace

TEST_CASE("Q14a UiEditSession: inserting snaps the drop point, takes the default size and props, clamps at the border and selects the new widget") {
    UiEditSession s(oneViewDoc());
    QString strWhy;
    CHECK(s.insertWidget(QStringLiteral("numeric"), QPoint(33, 47), &strWhy) == QStringLiteral("numeric#1"));
    CHECK(rectOf(s, "numeric#1") == QRect(30, 50, 300, 200));   // 20261019 ZJH 落点吸成 (30, 50)，缺省 300 × 200
    CHECK(s.currentView().find(QStringLiteral("numeric#1"))->mapProps == uiDefaultProps(QStringLiteral("numeric")));
    CHECK(s.selection() == QStringList{QStringLiteral("numeric#1")});
    CHECK(s.canUndo());
    CHECK(s.insertWidget(QStringLiteral("numeric"), QPoint(1190, 790)) == QStringLiteral("numeric#2"));
    CHECK(rectOf(s, "numeric#2") == QRect(900, 600, 300, 200));   // 20261019 ZJH 落在右下角：整块夹回
    CHECK(s.insertAtTopLeft(QLatin1String(PanelId::kVerdict)) == QStringLiteral("verdict"));   // 20261019 ZJH 双击：左上角
    CHECK(rectOf(s, "verdict") == QRect(0, 0, 300, 200));
    CHECK(idsOf(s).last() == QStringLiteral("verdict"));   // 20261019 ZJH 新插的在最上层

    const int nChanges = s.changeCount();
    CHECK_FALSE(s.canInsert(QLatin1String(PanelId::kVerdict), &strWhy));   // 20261019 ZJH 单例已在本视图：控件库灰掉
    CHECK(s.insertWidget(QLatin1String(PanelId::kVerdict), QPoint(500, 500), &strWhy).isEmpty());
    CHECK(strWhy.contains(QStringLiteral("已经有「判定块」")));
    CHECK(s.insertWidget(QStringLiteral("gauge"), QPoint(0, 0), &strWhy).isEmpty());
    CHECK(strWhy.contains(QStringLiteral("没有「gauge」")));
    CHECK(s.changeCount() == nChanges);   // 20261019 ZJH 被拒的不算改动

    UiGrid g = s.doc().grid;   // 20261019 ZJH 吸附关掉：落点原样
    g.bSnap = false;
    s.setGrid(g);
    CHECK(s.insertWidget(QStringLiteral("label"), QPoint(33, 47)) == QStringLiteral("label#1"));
    CHECK(rectOf(s, "label#1") == QRect(33, 47, 160, 40));
}

TEST_CASE("Q14a UiEditSession: selection — click, ctrl toggles, the primary is the last one, select all, rubber band, topmost hit") {
    UiDoc doc = oneViewDoc();
    put(&doc, "rect#1", "rect", QRect(0, 0, 100, 100));
    put(&doc, "rect#2", "rect", QRect(50, 50, 100, 100));   // 20261019 ZJH 后放的在上
    UiEditSession s(doc);
    CHECK(s.widgetAt(QPoint(60, 60)) == QStringLiteral("rect#2"));   // 20261019 ZJH 重叠处命中上面那个
    CHECK(s.widgetAt(QPoint(10, 10)) == QStringLiteral("rect#1"));
    CHECK(s.widgetAt(QPoint(500, 500)).isEmpty());
    s.select(QStringLiteral("rect#1"));
    s.select(QStringLiteral("rect#2"), true);
    CHECK(s.selection() == QStringList{QStringLiteral("rect#1"), QStringLiteral("rect#2")});
    CHECK(s.primary() == QStringLiteral("rect#2"));   // 20261019 ZJH 最后选的是主控件
    s.select(QStringLiteral("rect#1"), true);         // 20261019 ZJH Ctrl 点已选的：去掉
    CHECK(s.selection() == QStringList{QStringLiteral("rect#2")});
    s.select(QStringLiteral("nope"));                 // 20261019 ZJH 不在视图里：忽略
    CHECK(s.selection() == QStringList{QStringLiteral("rect#2")});
    s.selectAll();
    CHECK(s.selection() == QStringList{QStringLiteral("rect#1"), QStringLiteral("rect#2")});
    CHECK(s.widgetsIn(QRect(0, 0, 20, 20)) == QStringList{QStringLiteral("rect#1")});
    s.selectOnly({QStringLiteral("rect#2"), QStringLiteral("nope"), QStringLiteral("rect#2")});
    CHECK(s.selection() == QStringList{QStringLiteral("rect#2")});
    s.clearSelection();
    CHECK(s.selection().isEmpty());
    CHECK_FALSE(s.canUndo());   // 20261019 ZJH 选中不进撤销
}

TEST_CASE("Q14a UiEditSession: a drag commits one undo step, an unchanged drop is no step, nudging moves by pixels and stops the group at the border") {
    UiDoc doc = oneViewDoc();
    put(&doc, "rect#1", "rect", QRect(100, 100, 100, 100));
    put(&doc, "rect#2", "rect", QRect(300, 100, 50, 50));
    UiEditSession s(doc);
    CHECK(s.commitGeometry({{QStringLiteral("rect#1"), QRect(10, 10, 100, 100)}, {QStringLiteral("rect#2"), QRect(1190, 10, 50, 50)}}));
    CHECK(rectOf(s, "rect#1") == QRect(10, 10, 100, 100));
    CHECK(rectOf(s, "rect#2") == QRect(1150, 10, 50, 50));   // 20261019 ZJH 夹进工作区
    CHECK(s.undo());
    CHECK(rectOf(s, "rect#1") == QRect(100, 100, 100, 100));   // 20261019 ZJH 一步撤销回到拖之前（两个一起）
    CHECK(rectOf(s, "rect#2") == QRect(300, 100, 50, 50));
    CHECK(s.redo());
    CHECK(rectOf(s, "rect#2") == QRect(1150, 10, 50, 50));
    CHECK_FALSE(s.commitGeometry({{QStringLiteral("rect#1"), QRect(10, 10, 100, 100)}}));   // 20261019 ZJH 原地放下：不留空步

    s.selectOnly({QStringLiteral("rect#1"), QStringLiteral("rect#2")});
    CHECK(s.nudgeSelected(QPoint(-1, 1)));
    CHECK(rectOf(s, "rect#1") == QRect(9, 11, 100, 100));   // 20261019 ZJH 按像素（不吸网格）
    CHECK(rectOf(s, "rect#2") == QRect(1149, 11, 50, 50));
    CHECK(s.nudgeSelected(QPoint(5000, 0)));
    CHECK(rectOf(s, "rect#2") == QRect(1150, 11, 50, 50));   // 20261019 ZJH 整群顶到右缘停下
    CHECK(rectOf(s, "rect#1") == QRect(10, 11, 100, 100));   // 20261019 ZJH 相对位置不变
    s.clearSelection();
    CHECK_FALSE(s.nudgeSelected(QPoint(1, 0)));
}

TEST_CASE("Q14a UiEditSession: rect edits from the property panel respect the minimum size and the view; the z index moves") {
    UiDoc doc = oneViewDoc();
    put(&doc, "numeric#1", "numeric", QRect(0, 0, 300, 200));
    put(&doc, "rect#1", "rect", QRect(0, 0, 10, 10));
    UiEditSession s(doc);
    CHECK(s.setWidgetRect(QStringLiteral("numeric#1"), QRect(1190, 0, 10, 10)));
    CHECK(rectOf(s, "numeric#1") == QRect(1120, 0, 80, 50));   // 20261019 ZJH 数值最小 80 × 50，夹进工作区
    CHECK(s.setWidgetZ(QStringLiteral("numeric#1"), 9));
    CHECK(idsOf(s) == QStringList{QStringLiteral("rect#1"), QStringLiteral("numeric#1")});   // 20261019 ZJH 越界钳到最上
    CHECK_FALSE(s.setWidgetZ(QStringLiteral("numeric#1"), 1));   // 20261019 ZJH 已经在那：没变
    CHECK_FALSE(s.setWidgetRect(QStringLiteral("nope"), QRect(0, 0, 100, 100)));
}

TEST_CASE("Q14a UiEditSession: four z order operations keep the relative order of the selection") {
    UiDoc doc = oneViewDoc();
    for (const char* sz : {"rect#1", "rect#2", "rect#3", "rect#4"}) put(&doc, sz, "rect", QRect(0, 0, 50, 50));
    UiEditSession s(doc);
    const QStringList lstBC{QStringLiteral("rect#2"), QStringLiteral("rect#3")};
    s.selectOnly(lstBC);
    CHECK(s.zOrderSelected(UiZOrder::Raise));
    CHECK(idsOf(s) == QStringList{QStringLiteral("rect#1"), QStringLiteral("rect#4"), QStringLiteral("rect#2"), QStringLiteral("rect#3")});   // 20261019 ZJH 整块上移一位
    CHECK_FALSE(s.zOrderSelected(UiZOrder::Raise));   // 20261019 ZJH 已在最上：没变、不留空步
    CHECK(s.zOrderSelected(UiZOrder::Lower));
    CHECK(idsOf(s) == QStringList{QStringLiteral("rect#1"), QStringLiteral("rect#2"), QStringLiteral("rect#3"), QStringLiteral("rect#4")});
    CHECK(s.zOrderSelected(UiZOrder::Back));
    CHECK(idsOf(s) == QStringList{QStringLiteral("rect#2"), QStringLiteral("rect#3"), QStringLiteral("rect#1"), QStringLiteral("rect#4")});
    CHECK(s.zOrderSelected(UiZOrder::Front));
    CHECK(idsOf(s) == QStringList{QStringLiteral("rect#1"), QStringLiteral("rect#4"), QStringLiteral("rect#2"), QStringLiteral("rect#3")});
    s.clearSelection();
    CHECK_FALSE(s.zOrderSelected(UiZOrder::Front));
}

TEST_CASE("Q14a UiEditSession: aligning needs two widgets, follows the primary and clamps into the view") {
    UiDoc doc = oneViewDoc();
    put(&doc, "rect#1", "rect", QRect(100, 100, 300, 50));
    put(&doc, "rect#2", "rect", QRect(0, 0, 50, 50));
    UiEditSession s(doc);
    s.select(QStringLiteral("rect#1"));
    CHECK_FALSE(s.alignSelected(UiAlign::Left));   // 20261019 ZJH 只有一个
    s.select(QStringLiteral("rect#2"), true);      // 20261019 ZJH 主控件 rect#2
    CHECK(s.alignSelected(UiAlign::Top));
    CHECK(rectOf(s, "rect#1") == QRect(100, 0, 300, 50));
    CHECK(rectOf(s, "rect#2") == QRect(0, 0, 50, 50));   // 20261019 ZJH 主控件不动
    CHECK(s.alignSelected(UiAlign::Right));
    CHECK(rectOf(s, "rect#1") == QRect(0, 0, 300, 50));   // 20261019 ZJH 右对齐算出 −250：夹回 0
}

TEST_CASE("Q14a UiEditSession: copy, cut and paste give new ids, step one grid further each time, skip built-ins already there and name them") {
    UiDoc doc = oneViewDoc();
    put(&doc, "verdict", "verdict", QRect(0, 0, 300, 200));
    put(&doc, "numeric#1", "numeric", QRect(400, 0, 300, 200));
    UiEditSession s(doc);
    QString strWhy;
    CHECK_FALSE(s.paste(&strWhy));   // 20261019 ZJH 还没复制过
    CHECK_FALSE(s.canPaste());
    s.selectAll();
    CHECK(s.copySelected());
    CHECK(s.paste(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("「判定块」本视图已经有了")));   // 20261019 ZJH 内建面板跳过并点名
    CHECK(rectOf(s, "numeric#2") == QRect(410, 10, 300, 200));             // 20261019 ZJH 错开一格
    CHECK(s.selection() == QStringList{QStringLiteral("numeric#2")});
    CHECK(s.paste(&strWhy));
    CHECK(rectOf(s, "numeric#3") == QRect(420, 20, 300, 200));             // 20261019 ZJH 再错一格
    s.addView();   // 20261019 ZJH 到空视图里粘：判定块也粘得上
    CHECK(s.paste(&strWhy));
    CHECK(strWhy.isEmpty());
    CHECK(idsOf(s) == QStringList{QStringLiteral("verdict"), QStringLiteral("numeric#1")});
    CHECK(rectOf(s, "verdict") == QRect(30, 30, 300, 200));
    CHECK(s.setCurrentView(0));
    s.select(QStringLiteral("numeric#2"));
    CHECK(s.cutSelected(&strWhy));
    CHECK_FALSE(s.currentView().find(QStringLiteral("numeric#2")));
    CHECK(s.paste(&strWhy));
    CHECK(s.currentView().find(QStringLiteral("numeric#4")));   // 20261019 ZJH 删掉的号不复用
    s.select(QStringLiteral("verdict"));
    CHECK(s.copySelected());
    const UiDoc docBefore = s.doc();
    CHECK_FALSE(s.paste(&strWhy));   // 20261019 ZJH 只有一个已在的内建面板：一个都没粘上
    CHECK(strWhy.contains(QStringLiteral("没有可粘贴的")));
    CHECK(s.doc() == docBefore);
    s.clearSelection();
    CHECK_FALSE(s.cutSelected(&strWhy));
}

TEST_CASE("Q14a UiEditSession: props go through the catalog and keys outside the spec are refused") {
    UiDoc doc = oneViewDoc();
    put(&doc, "label#1", "label", QRect(0, 0, 160, 40));
    put(&doc, "verdict", "verdict", QRect(300, 0, 300, 200));
    UiEditSession s(doc);
    CHECK(s.setProp(QStringLiteral("label#1"), QStringLiteral("fontPt"), 500));
    CHECK(s.currentView().find(QStringLiteral("label#1"))->mapProps.value(QStringLiteral("fontPt")).toInt() == 72);   // 20261019 ZJH 钳到上限
    CHECK_FALSE(s.setProp(QStringLiteral("label#1"), QStringLiteral("fontPt"), 72));   // 20261019 ZJH 没变：不留空步
    CHECK(s.setProp(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("一号线")));
    CHECK_FALSE(s.setProp(QStringLiteral("label#1"), QStringLiteral("nonsense"), 1));
    CHECK_FALSE(s.setProp(QStringLiteral("verdict"), QStringLiteral("text"), QStringLiteral("x")));   // 20261019 ZJH 内建面板没有种类属性
    CHECK_FALSE(s.setProp(QStringLiteral("nope"), QStringLiteral("text"), QStringLiteral("x")));
}

TEST_CASE("Q14d UiEditSession: view access per role is undoable; a role's run view cannot be made inaccessible and an inaccessible view cannot become a run view") {
    UiEditSession s(UiDoc::factoryDoc(false));   // 20261019 ZJH view1（操作员的运行视图）、view2（工程师 / 管理员的）
    QString strWhy;
    REQUIRE(s.setCurrentView(1));   // 20261019 ZJH view2
    CHECK(s.setViewAccess(Role::Operator, UiAccess::None, &strWhy));   // 20261019 ZJH 不是操作员的运行视图：行
    CHECK(s.doc().vecViews[1].access(Role::Operator) == UiAccess::None);
    CHECK_FALSE(s.setViewAccess(Role::Operator, UiAccess::None));   // 20261019 ZJH 没变：不留空步
    CHECK_FALSE(s.setViewAccess(Role::Engineer, UiAccess::None, &strWhy));   // 20261019 ZJH 工程师的运行视图：拒
    CHECK(strWhy.contains(QStringLiteral("运行视图")));
    CHECK(s.doc().vecViews[1].access(Role::Engineer) == UiAccess::Write);
    CHECK(s.setViewAccess(Role::Engineer, UiAccess::Read, &strWhy));   // 20261019 ZJH 只读可以
    strWhy.clear();
    CHECK_FALSE(s.setRunView(Role::Operator, QStringLiteral("view2"), &strWhy));   // 20261019 ZJH 操作员不能访问 view2：不能做操作员的运行视图
    CHECK(strWhy.contains(QStringLiteral("不能访问")));
    CHECK(s.doc().runViewId(Role::Operator) == QStringLiteral("view1"));
    CHECK(s.undo());   // 20261019 ZJH 撤销「工程师只读」
    CHECK(s.doc().vecViews[1].access(Role::Engineer) == UiAccess::Write);
    CHECK(s.undo());   // 20261019 ZJH 撤销「操作员不能访问」
    CHECK(s.doc().vecViews[1].access(Role::Operator) == UiAccess::Write);
    CHECK(s.setRunView(Role::Operator, QStringLiteral("view2")));   // 20261019 ZJH 现在能
}

TEST_CASE("Q14d UiEditSession review: removing a role's run view falls back to the first view that role can access, or is refused when there is none") {
    UiEditSession s(UiDoc::factoryDoc(false));   // 20261019 ZJH view1（操作员）、view2（工程师 / 管理员）
    QString strWhy;
    REQUIRE(s.addView() == QStringLiteral("view3"));
    REQUIRE(s.setRunView(Role::Admin, QStringLiteral("view3")));
    REQUIRE(s.setCurrentView(0));
    REQUIRE(s.setViewAccess(Role::Admin, UiAccess::None, &strWhy));   // 20261019 ZJH 主视图对管理员不能访问（不是管理员的运行视图：行）
    REQUIRE(s.removeView(2, &strWhy));
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view2"));   // 20261019 ZJH 跳过不能访问的主视图（评审 A-I3）
    CHECK(s.doc().runViewId(Role::Operator) == QStringLiteral("view1"));   // 20261019 ZJH 别的角色不动
    CHECK(s.doc().runViewId(Role::Engineer) == QStringLiteral("view2"));   // 20261019 ZJH Q14d 变异 S04：工程师的运行视图不是删的那个，不重挑（重挑会落到能访问的第一个 view1）
    CHECK(s.undo());
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view3"));
    REQUIRE(s.setCurrentView(1));
    REQUIRE(s.setViewAccess(Role::Admin, UiAccess::None, &strWhy));   // 20261019 ZJH view2 对管理员也不能访问
    strWhy.clear();
    CHECK_FALSE(s.removeView(2, &strWhy));   // 20261019 ZJH 删了 view3 管理员就没有能访问的视图：拒
    CHECK(strWhy.contains(QStringLiteral("运行视图")));
    CHECK(strWhy.contains(QStringLiteral("放开")));
    CHECK(s.doc().vecViews.size() == 3);
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view3"));
    REQUIRE(s.setViewAccess(Role::Admin, UiAccess::Read, &strWhy));   // 20261019 ZJH 只读也算看得到
    CHECK(s.removeView(2, &strWhy));
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view2"));
}

TEST_CASE("Q14e UiEditSession: the view background image and offset are undoable edits, clamped, and unchanged values leave no step") {
    UiEditSession s(UiDoc::factoryDoc(false));
    CHECK(s.setViewBackgroundImage(QStringLiteral(" assets\\ui\\a.png ")));
    CHECK(s.currentView().strBgImage == QStringLiteral("assets/ui/a.png"));
    CHECK_FALSE(s.setViewBackgroundImage(QStringLiteral("assets/ui/a.png")));   // 20261019 ZJH 没变：不留空步
    CHECK(s.setViewBackgroundOffset(QPoint(-999999, 30)));
    CHECK(s.currentView().ptBgOffset == QPoint(-kUiViewMaxW, 30));
    CHECK(s.setViewBackgroundOffset(QPoint(-kUiViewMaxW, 999999)));   // 20261019 ZJH Y 也钳
    CHECK(s.currentView().ptBgOffset == QPoint(-kUiViewMaxW, kUiViewMaxH));
    CHECK(s.undo());
    CHECK_FALSE(s.setViewBackgroundOffset(QPoint(-kUiViewMaxW, 30)));
    CHECK(s.undo());
    CHECK(s.currentView().ptBgOffset == QPoint(0, 0));
    CHECK(s.undo());
    CHECK(s.currentView().strBgImage.isEmpty());
}

TEST_CASE("Q14e UiEditSession review: shrinking a table drops the cells that fall outside, so growing it again does not bring them back") {
    UiDoc doc = UiDoc::factoryDoc(false);
    QVariantMap m = uiDefaultProps(QStringLiteral("table"));
    m.insert(QStringLiteral("rows"), 3);
    m.insert(QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("头")}},
                                                   QVariantMap{{QStringLiteral("r"), 2}, {QStringLiteral("c"), 1}, {QStringLiteral("text"), QStringLiteral("底")}}});
    doc.vecViews[0].vecWidgets << UiWidget{QStringLiteral("table#1"), QStringLiteral("table"), QRect(0, 0, 360, 100), uiNormalizeProps(QStringLiteral("table"), m)};
    UiEditSession s(doc);
    CHECK(s.setProp(QStringLiteral("table#1"), QStringLiteral("rows"), 1));
    CHECK(s.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")).toList().size() == 1);   // 20261019 ZJH 出界的那格丢了
    CHECK(s.setProp(QStringLiteral("table#1"), QStringLiteral("rows"), 3));
    CHECK(s.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")).toList().size() == 1);   // 20261019 ZJH 放大不复活
    CHECK(s.undo());
    CHECK(s.undo());
    CHECK(s.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")).toList().size() == 2);   // 20261019 ZJH 撤销回来
}

TEST_CASE("Q14g UiEditSession: translations are undoable edits; source language, untranslatable keys and unknown widgets are refused; copy and paste keep them; shrinking a table drops them") {
    UiDoc doc = UiDoc::factoryDoc(false);
    QVariantMap mLbl = uiDefaultProps(QStringLiteral("label"));
    mLbl.insert(QStringLiteral("text"), QStringLiteral("良率"));
    QVariantMap mTbl = uiDefaultProps(QStringLiteral("table"));
    mTbl.insert(QStringLiteral("rows"), 2);
    mTbl.insert(QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("宽度")}}});
    doc.vecViews[0].vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 200, 40), uiNormalizeProps(QStringLiteral("label"), mLbl)}
                               << UiWidget{QStringLiteral("table#1"), QStringLiteral("table"), QRect(0, 100, 360, 100), uiNormalizeProps(QStringLiteral("table"), mTbl)}
                               << UiWidget{QStringLiteral("paramCombo#1"), QStringLiteral("paramCombo"), QRect(0, 300, 200, 40), uiDefaultProps(QStringLiteral("paramCombo"))};
    UiEditSession s(doc);
    const auto tr = [&s](const char* szId, const char* szKey) {   // 20261019 ZJH 此刻那条英文译文
        const UiWidget* w = s.currentView().find(QLatin1String(szId));
        return w ? uiTranslation(w->mapProps, QStringLiteral("en"), QLatin1String(szKey)) : QStringLiteral("<no widget>");
    };
    CHECK(s.setTranslation(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("en"), QStringLiteral(" Yield ")));
    CHECK(tr("label#1", "text") == QStringLiteral("Yield"));
    CHECK_FALSE(s.setTranslation(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("en"), QStringLiteral("Yield")));   // 20261019 ZJH 没变：不留空步
    CHECK_FALSE(s.setTranslation(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("zh"), QStringLiteral("良")));   // 20261019 ZJH 源语言：拒
    CHECK_FALSE(s.setTranslation(QStringLiteral("label#1"), QStringLiteral("color"), QStringLiteral("en"), QStringLiteral("red")));   // 20261019 ZJH 颜色不可翻
    CHECK_FALSE(s.setTranslation(QStringLiteral("paramCombo#1"), QStringLiteral("items"), QStringLiteral("en"), QStringLiteral("fast")));   // 20261019 ZJH 值清单不翻
    CHECK_FALSE(s.setTranslation(QStringLiteral("table#1"), QStringLiteral("cells:0,0"), QStringLiteral("en"), QStringLiteral("x")));   // 20261019 ZJH 没文字的格
    CHECK_FALSE(s.setTranslation(QStringLiteral("nope#1"), QStringLiteral("text"), QStringLiteral("en"), QStringLiteral("x")));   // 20261019 ZJH 没这个控件
    CHECK(s.setTranslation(QStringLiteral("table#1"), QStringLiteral("cells:1,0"), QStringLiteral("en"), QStringLiteral("Width")));
    // 20261019 ZJH 视图名
    CHECK(s.setViewNameTranslation(QStringLiteral("en"), QStringLiteral(" Main ")));
    CHECK(s.currentView().mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    CHECK_FALSE(s.setViewNameTranslation(QStringLiteral("zh"), QStringLiteral("主")));
    CHECK(s.setViewNameTranslation(QStringLiteral("en"), QStringLiteral("  ")));   // 20261019 ZJH 空 = 去掉
    CHECK(s.currentView().mapNames.isEmpty());
    // 20261019 ZJH 撤销：视图名去掉 → 视图名设 → 单元格 → 标签
    CHECK(s.undo());
    CHECK(s.currentView().mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    CHECK(s.undo());
    CHECK(s.undo());
    CHECK(tr("table#1", "cells:1,0").isEmpty());
    CHECK(s.redo());
    CHECK(tr("table#1", "cells:1,0") == QStringLiteral("Width"));
    // 20261019 ZJH 复制粘贴带着译文（R11）
    s.selectOnly({QStringLiteral("label#1")});
    s.copySelected();
    QString strWhy;
    CHECK(s.paste(&strWhy));
    REQUIRE(s.selection().size() == 1);
    const UiWidget* pPasted = s.currentView().find(s.selection().first());
    REQUIRE(pPasted != nullptr);
    CHECK(pPasted->strId != QStringLiteral("label#1"));
    CHECK(uiTranslation(pPasted->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield"));
    // 20261019 ZJH 表格缩到一行：第 2 行那格连同译文一起丢（R11）
    CHECK(s.setProp(QStringLiteral("table#1"), QStringLiteral("rows"), 1));
    CHECK(tr("table#1", "cells:1,0").isEmpty());
    CHECK_FALSE(s.currentView().find(QStringLiteral("table#1"))->mapProps.contains(QLatin1String(kUiI18nKey)));
    // 20261019 ZJH 源文字改了译文还在（键没变）
    CHECK(s.setProp(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("合格率")));
    CHECK(tr("label#1", "text") == QStringLiteral("Yield"));
}

TEST_CASE("Q14g review UiEditSession: only languages the program knows are accepted; importing as the source language is refused with a reason and zero counts; an empty source text can be translated") {
    UiDoc doc = UiDoc::factoryDoc(false);
    QVariantMap mBtn = uiDefaultProps(QStringLiteral("button"));
    mBtn.insert(QStringLiteral("label"), QString());   // 20261019 ZJH 标题空（按绑定起名）
    doc.vecViews[0].vecWidgets << UiWidget{QStringLiteral("button#9"), QStringLiteral("button"), QRect(0, 0, 200, 80), uiNormalizeProps(QStringLiteral("button"), mBtn)};
    UiEditSession s(doc);
    CHECK_FALSE(s.setTranslation(QStringLiteral("button#9"), QStringLiteral("label"), QStringLiteral("fr"), QStringLiteral("Démarrer")));   // 20261019 ZJH 程序不认得
    CHECK_FALSE(s.setViewNameTranslation(QStringLiteral("fr"), QStringLiteral("Principal")));
    CHECK(s.setTranslation(QStringLiteral("button#9"), QStringLiteral("label"), QStringLiteral("en"), QStringLiteral("Start")));   // 20261019 ZJH 取舍 T1-c
    int nApplied = -1;
    int nUnmatched = -1;
    int nStale = -1;
    QString strWhy;
    const QString strXml = uiExportTs(s.doc(), QStringLiteral("en"));
    CHECK_FALSE(s.importTranslations(strXml, QStringLiteral("zh"), &nApplied, &nUnmatched, &strWhy, &nStale));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(nApplied == 0);
    CHECK(nUnmatched == 0);
    CHECK(nStale == 0);
    strWhy.clear();
    CHECK_FALSE(s.importTranslations(strXml, QStringLiteral("fr"), &nApplied, &nUnmatched, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    // 20261019 ZJH Q14g 变异 S06：文件没写语言（文件层核不出来）——会话层照样拒源语言
    QString strNoLang = strXml;
    strNoLang.replace(QLatin1String(" language=\"en\""), QString());
    REQUIRE_FALSE(strNoLang.contains(QLatin1String(" language=")));
    const UiDoc before = s.doc();
    strWhy.clear();
    CHECK_FALSE(s.importTranslations(strNoLang, QStringLiteral("zh"), &nApplied, &nUnmatched, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(s.doc() == before);
}

TEST_CASE("Q14g UiEditSession: importing a ts file is one undo step; files that are not ts are refused and change nothing") {
    UiDoc doc = UiDoc::factoryDoc(false);
    QVariantMap mLbl = uiDefaultProps(QStringLiteral("label"));
    mLbl.insert(QStringLiteral("text"), QStringLiteral("良率"));
    doc.vecViews[0].vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 200, 40), uiNormalizeProps(QStringLiteral("label"), mLbl)};
    UiEditSession s(doc);
    QString strXml = uiExportTs(s.doc(), QStringLiteral("en"));
    const QString strViewId = s.doc().vecViews.at(0).strId;
    const QString strNeedle = QStringLiteral("<comment>%1/label#1/text</comment>").arg(strViewId);
    REQUIRE(strXml.contains(strNeedle));
    const qsizetype nTr = strXml.indexOf(QLatin1String("<translation"), strXml.indexOf(strNeedle));
    const qsizetype nEnd = strXml.indexOf(QLatin1String("</translation>"), nTr);
    strXml.replace(nTr, nEnd - nTr, QStringLiteral("<translation>Yield"));
    int nApplied = -1;
    int nUnmatched = -1;
    QString strWhy;
    CHECK(s.importTranslations(strXml, QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy));
    CHECK(nApplied == 1);
    CHECK(nUnmatched == 0);
    CHECK(strWhy.isEmpty());
    CHECK(uiTranslation(s.currentView().find(QStringLiteral("label#1"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield"));
    CHECK_FALSE(s.importTranslations(strXml, QStringLiteral("en"), &nApplied, &nUnmatched));   // 20261019 ZJH 再导一次：没变、不留空步
    CHECK(nApplied == 1);
    CHECK(s.undo());   // 20261019 ZJH 一步撤销
    CHECK_FALSE(s.currentView().find(QStringLiteral("label#1"))->mapProps.contains(QLatin1String(kUiI18nKey)));
    const UiDoc before = s.doc();
    CHECK_FALSE(s.importTranslations(QStringLiteral("not xml"), QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(s.doc() == before);
    strWhy.clear();
    CHECK_FALSE(s.importTranslations(strXml, QStringLiteral("zh"), &nApplied, &nUnmatched, &strWhy));   // 20261019 ZJH 源语言：拒
    CHECK(s.doc() == before);
}

TEST_CASE("Q14a UiEditSession: views — add switches to it, rename refuses empty and duplicates, the main view stays, run views follow a removed view") {
    UiEditSession s(UiDoc::factoryDoc(false));
    QString strWhy;
    s.setCurrentView(1);
    s.select(QStringLiteral("verdict"));
    CHECK(s.addView() == QStringLiteral("view3"));
    CHECK(s.currentViewIndex() == 2);
    CHECK(s.currentView().strName == QStringLiteral("视图 3"));
    CHECK(s.currentView().sz == QSize(1200, 800));
    CHECK(s.selection().isEmpty());
    CHECK_FALSE(s.renameView(2, QStringLiteral("  "), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("不能为空")));
    CHECK_FALSE(s.renameView(2, QStringLiteral("操作员画面"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("已经有叫「操作员画面」")));
    CHECK(s.renameView(2, QStringLiteral(" 检查 ")));
    CHECK(s.currentView().strName == QStringLiteral("检查"));
    CHECK(s.setRunView(Role::Admin, QStringLiteral("view3")));
    CHECK_FALSE(s.setRunView(Role::Admin, QStringLiteral("nope")));
    CHECK(s.removeView(2));
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view1"));   // 20261019 ZJH 删掉的运行视图改指主视图
    CHECK(s.doc().toJson().value(QStringLiteral("runViews")).toObject().value(QStringLiteral("admin")).toString() == QStringLiteral("view1"));   // 20261019 ZJH 存下来的也改了（变异 S27）
    CHECK(s.currentViewIndex() == 1);                                    // 20261019 ZJH 停到前一个
    CHECK_FALSE(s.removeView(0, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("主视图不能删")));
    CHECK(s.undo());   // 20261019 ZJH 撤销删视图：视图与运行视图都回来，回到当时所在的视图
    CHECK(s.doc().vecViews.size() == 3);
    CHECK(s.doc().runViewId(Role::Admin) == QStringLiteral("view3"));
    CHECK(s.currentViewIndex() == 2);
    UiEditSession s2(s.doc());   // 20261019 ZJH 删当前前面的视图：当前还是同一个视图（下标前移一位）、选中留着
    s2.setCurrentView(2);
    CHECK(s2.insertWidget(QStringLiteral("rect"), QPoint(0, 0)) == QStringLiteral("rect#1"));
    CHECK(s2.removeView(1));
    CHECK(s2.currentViewIndex() == 1);
    CHECK(s2.currentView().strId == QStringLiteral("view3"));
    CHECK(s2.selection() == QStringList{QStringLiteral("rect#1")});
}

TEST_CASE("Q14a UiEditSession: the view size is clamped and pulls widgets inside; bad background colors are refused") {
    UiEditSession s(UiDoc::factoryDoc(false));
    CHECK(s.setViewSize(QSize(100, 100)));
    CHECK(s.currentView().sz == QSize(kUiViewMinW, kUiViewMinH));
    CHECK(rectOf(s, "verdict") == QRect(0, 0, 200, 150));   // 20261019 ZJH 原 (902, 0, 298, 198)：缩到工作区、夹回
    CHECK(s.setViewBackground(QStringLiteral("#ABCDEF")));
    CHECK(s.currentView().strBg == QStringLiteral("#abcdef"));
    CHECK_FALSE(s.setViewBackground(QStringLiteral("blue")));
    CHECK(s.setViewBackground(QString()));   // 20261019 ZJH 回到跟主题
    CHECK(s.currentView().strBg.isEmpty());
}

TEST_CASE("Q14a UiEditSession: undo and redo return to the view and selection of the time, a new edit clears redo, grid changes count but are not undone") {
    UiEditSession s(UiDoc::factoryDoc(false));
    s.setCurrentView(1);
    s.select(QStringLiteral("checks"));
    const int n0 = s.changeCount();
    CHECK(s.insertWidget(QStringLiteral("rect"), QPoint(0, 0)) == QStringLiteral("rect#1"));
    s.setCurrentView(0);
    CHECK(s.undo());
    CHECK(s.currentViewIndex() == 1);   // 20261019 ZJH 回到改动发生的视图
    CHECK(s.selection() == QStringList{QStringLiteral("checks")});   // 20261019 ZJH 与当时的选中
    CHECK_FALSE(s.currentView().find(QStringLiteral("rect#1")));
    CHECK(s.canRedo());
    CHECK(s.redo());
    CHECK(s.currentView().find(QStringLiteral("rect#1")));
    CHECK(s.undo());
    CHECK(s.insertWidget(QStringLiteral("label"), QPoint(0, 0)) == QStringLiteral("label#1"));
    CHECK_FALSE(s.canRedo());   // 20261019 ZJH 新改动清掉重做
    CHECK(s.changeCount() == n0 + 5);   // 20261019 ZJH 插入、撤销、重做、撤销、插入：撤销 / 重做也计改动（要存盘）
    UiGrid g = s.doc().grid;
    g.nSize = 20;
    const int nBeforeGrid = s.changeCount();
    CHECK(s.setGrid(g));
    CHECK(s.changeCount() == nBeforeGrid + 1);   // 20261019 ZJH 网格不进撤销，但计改动（要存盘；变异 S32）
    CHECK_FALSE(s.setGrid(g));
    CHECK(s.changeCount() == nBeforeGrid + 1);   // 20261019 ZJH 没变不计
    g.nSize = 1000;
    CHECK(s.setGrid(g));
    CHECK(s.doc().grid.nSize == kUiGridMax);
    CHECK(s.undo());                        // 20261019 ZJH 撤销插入标签
    CHECK(s.doc().grid.nSize == kUiGridMax);   // 20261019 ZJH 网格不跟着撤
}

TEST_CASE("Q14a UiEditSession: restoring the factory replaces the current view only, by solution type, and is undoable") {
    UiDoc doc = UiDoc::factoryDoc(false);
    doc.vecViews[0].vecWidgets.removeFirst();
    doc.vecViews[0].sz = QSize(1600, 900);
    UiEditSession s(doc, true);   // 20261019 ZJH 方案有装配工位：恢复成装配出厂
    CHECK(s.restoreFactory());
    CHECK(s.currentView().vecWidgets == UiDoc::factoryDoc(true).vecViews.at(0).vecWidgets);
    CHECK(s.currentView().sz == QSize(kUiDefaultViewW, kUiDefaultViewH));
    CHECK(s.doc().vecViews.at(1) == doc.vecViews.at(1));   // 20261019 ZJH 别的视图不动
    CHECK(s.undo());
    CHECK(s.doc() == doc);
}

// 20261104 ZJH 调机界面重排 P4 评审修复第 1 条：「恢复出厂」也照出厂代号走——恢复出来的是这份文档那一代的出厂；
// 装配方案里恢复的装配出厂存下来，装配工位删光后回的是那一代的检测出厂（新文档：没有左栏；老文件：带左栏）
TEST_CASE("P4 fix: restoring the factory follows the factory generation of the document") {
    const QVector<UiWidget> vecNew = uiViewFromLegacy(ScreenLayout::defaultLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets;       // 20261104 ZJH 新检测出厂
    const QVector<UiWidget> vecRail = uiViewFromLegacy(ScreenLayout::railFactoryLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets;  // 20261104 ZJH 带左栏的检测出厂
    const QVector<UiWidget> vecAsm = uiViewFromLegacy(ScreenLayout::defaultAssemblyLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets;   // 20261104 ZJH 装配出厂
    // 20261104 ZJH ① 没存过布局的文档、装配方案：view2 被人改过，恢复出厂 → 装配出厂；存盘后在检测方案里读回 → 新出厂（没有左栏）
    UiDoc docNew = adaptUiDocToSolution(UiDoc(), true);   // 20261104 ZJH 没存过布局 + 装配工位
    docNew.vecViews[1].vecWidgets.removeFirst();          // 20261104 ZJH view2 被人改过
    UiEditSession sNew(docNew, true);
    REQUIRE(sNew.setCurrentView(1));
    CHECK(sNew.restoreFactory());
    CHECK(sNew.currentView().vecWidgets == vecAsm);
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(sNew.doc().toJson()), false).vecViews.at(1).vecWidgets == vecNew);
    // 20261104 ZJH ② 老文件（没有出厂代号）读出来的文档：装配方案里恢复 → 装配出厂；读回检测方案 → 带左栏那一代
    QJsonObject jsOld = docNew.toJson();
    jsOld.remove(QStringLiteral("factoryGen"));   // 20261104 ZJH 11-04 之前存的没有代号
    UiEditSession sOld(UiDoc::fromJson(jsOld), true);
    REQUIRE(sOld.setCurrentView(1));
    CHECK(sOld.restoreFactory());
    CHECK(sOld.currentView().vecWidgets == vecAsm);
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(sOld.doc().toJson()), false).vecViews.at(1).vecWidgets == vecRail);
    // 20261104 ZJH ③ 老文件、检测方案里恢复出厂：带左栏的检测出厂（那一代的出厂；不在同一份文档里混两代）
    UiEditSession sOldInsp(UiDoc::fromJson(jsOld), false);
    REQUIRE(sOldInsp.setCurrentView(1));
    CHECK(sOldInsp.restoreFactory());
    CHECK(sOldInsp.currentView().vecWidgets == vecRail);
    // 20261104 ZJH ④ 新文档、检测方案里恢复出厂：新检测出厂
    UiEditSession sNewInsp(docNew, false);
    REQUIRE(sNewInsp.setCurrentView(1));
    CHECK(sNewInsp.restoreFactory());
    CHECK(sNewInsp.currentView().vecWidgets == vecNew);
}

TEST_CASE("Q14a UiEditSession: coverage warnings name covered data widgets and widgets drawn over image widgets") {
    UiDoc doc = oneViewDoc();
    put(&doc, "rect#1", "rect", QRect(0, 0, 50, 50));         // 20261019 ZJH 在判定块下面：不算压
    put(&doc, "verdict", "verdict", QRect(0, 0, 300, 200));
    put(&doc, "rect#2", "rect", QRect(150, 0, 300, 200));     // 20261019 ZJH 压住判定块右半
    put(&doc, "image", "image", QRect(0, 300, 600, 400));
    put(&doc, "label#1", "label", QRect(10, 310, 160, 40));   // 20261019 ZJH 盖在工位画面上
    UiEditSession s(doc);
    const QStringList lst = s.coverageWarnings();
    CHECK(lst.size() == 2);
    CHECK(lst.contains(QStringLiteral("「判定块」被上面的控件压住了 50%")));
    CHECK(lst.contains(QStringLiteral("「标签 · 标签」盖在「工位画面」上：运行时会被图像挡住")));
    CHECK(UiEditSession(oneViewDoc()).coverageWarnings().isEmpty());
}

TEST_CASE("Q14a UiEditSession: moving an undersized widget from the property panel keeps its size; changing a side applies the minimum") {
    UiDoc doc = oneViewDoc();   // 20261019 ZJH 评审 A-6：旧布局 1 × 1 格的工位画面 96 × 96（下限 160 × 120）
    put(&doc, "image", "image", QRect(0, 0, 96, 96));
    UiEditSession s(doc);
    CHECK(s.setWidgetRect(QStringLiteral("image"), QRect(1, 0, 96, 96)));
    CHECK(rectOf(s, "image") == QRect(1, 0, 96, 96));     // 20261019 ZJH 只挪 X：不撑大
    CHECK(s.setWidgetRect(QStringLiteral("image"), QRect(1, 0, 100, 96)));
    CHECK(rectOf(s, "image") == QRect(1, 0, 160, 96));    // 20261019 ZJH 改了宽：宽守下限，高不动
    CHECK(s.setWidgetRect(QStringLiteral("image"), QRect(1, 0, 160, 50)));
    CHECK(rectOf(s, "image") == QRect(1, 0, 160, 120));   // 20261019 ZJH 改了高：高守下限
}

TEST_CASE("Q14a UiEditSession: a wrong colour is refused with the reason, for widget props and the view background alike") {
    UiDoc doc = oneViewDoc();   // 20261019 ZJH 评审 A-4：收拾成「跟主题」会把配好的颜色静默清掉
    put(&doc, "rect#1", "rect", QRect(0, 0, 100, 100));
    UiEditSession s(doc);
    QString strWhy;
    CHECK(s.setProp(QStringLiteral("rect#1"), QStringLiteral("fill"), QStringLiteral("#123456")));
    const int nChanges = s.changeCount();
    CHECK_FALSE(s.setProp(QStringLiteral("rect#1"), QStringLiteral("fill"), QStringLiteral("red"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("#rrggbb")));
    CHECK(s.currentView().find(QStringLiteral("rect#1"))->mapProps.value(QStringLiteral("fill")).toString() == QStringLiteral("#123456"));   // 20261019 ZJH 原来的颜色还在
    CHECK(s.changeCount() == nChanges);
    CHECK(s.setProp(QStringLiteral("rect#1"), QStringLiteral("fill"), QString()));   // 20261019 ZJH 空 = 跟主题：合法
    QString strWhy2;
    CHECK_FALSE(s.setViewBackground(QStringLiteral("blue"), &strWhy2));
    CHECK(strWhy2.contains(QStringLiteral("#rrggbb")));
    QString strWhy3;
    CHECK(s.setViewBackground(QStringLiteral("#1E88E5"), &strWhy3));
    CHECK_FALSE(s.setViewBackground(QStringLiteral("#1e88e5"), &strWhy3));   // 20261019 ZJH 没变：拒，但不说格式不对
    CHECK(strWhy3.isEmpty());
}

TEST_CASE("Q14a UiEditSession: undo and redo land on views by id — after removing a view in front, and redoing an added view lands on it") {
    UiEditSession s(UiDoc::factoryDoc(false));   // 20261019 ZJH 评审 A-M3：view1 / view2
    s.addView();                  // 20261019 ZJH view3
    s.addView();                  // 20261019 ZJH view4
    REQUIRE(s.setCurrentView(2));   // 20261019 ZJH 停在 view3
    CHECK(s.removeView(1));       // 20261019 ZJH 删前面的 view2：当前还是 view3（下标 1）
    CHECK(s.currentView().strId == QStringLiteral("view3"));
    CHECK(s.undo());
    CHECK(s.currentView().strId == QStringLiteral("view3"));   // 20261019 ZJH 下标 2
    CHECK(s.redo());
    CHECK(s.currentView().strId == QStringLiteral("view3"));   // 20261019 ZJH 下标 1（按下标落地会停到 view4）
    UiEditSession s2(UiDoc::factoryDoc(false));
    CHECK(s2.addView() == QStringLiteral("view3"));
    CHECK(s2.undo());
    CHECK(s2.currentView().strId == QStringLiteral("view1"));   // 20261019 ZJH 撤销回到加之前所在的视图
    CHECK(s2.redo());
    CHECK(s2.currentView().strId == QStringLiteral("view3"));   // 20261019 ZJH 重做落在新视图
}

TEST_CASE("Q14a UiEditSession: switching views clears the selection") {
    UiEditSession s(UiDoc::factoryDoc(false));   // 20261019 ZJH 评审 B-14：两个出厂视图都有判定块，选中带过去会删到另一个视图的
    s.select(QStringLiteral("verdict"));
    REQUIRE(s.selection() == QStringList{QStringLiteral("verdict")});
    CHECK(s.setCurrentView(1));
    CHECK(s.selection().isEmpty());
    CHECK_FALSE(s.setCurrentView(1));   // 20261019 ZJH 没换
    CHECK_FALSE(s.setCurrentView(5));   // 20261019 ZJH 越界
}

TEST_CASE("Q14a UiEditSession: coverage warnings leave uncovered data widgets and widgets beside an image alone") {
    UiDoc doc = oneViewDoc();   // 20261019 ZJH 评审 B-15：再放一个没被压的数值、一个不与工位画面相交的标签
    put(&doc, "verdict", "verdict", QRect(0, 0, 300, 200));
    put(&doc, "rect#1", "rect", QRect(150, 0, 300, 200));       // 20261019 ZJH 压住判定块右半
    put(&doc, "numeric#1", "numeric", QRect(800, 0, 300, 200));   // 20261019 ZJH 谁也没压它
    put(&doc, "image", "image", QRect(0, 300, 600, 400));
    put(&doc, "label#1", "label", QRect(10, 310, 160, 40));       // 20261019 ZJH 盖在工位画面上
    put(&doc, "label#2", "label", QRect(700, 310, 160, 40));      // 20261019 ZJH 在工位画面旁边：不算
    const QStringList lst = UiEditSession(doc).coverageWarnings();
    CHECK(lst.size() == 2);
    CHECK(lst.contains(QStringLiteral("「判定块」被上面的控件压住了 50%")));
    CHECK(lst.contains(QStringLiteral("「标签 · 标签」盖在「工位画面」上：运行时会被图像挡住")));
}

TEST_CASE("Q14a UiEditSession: paste steps by max(grid, 10), clamps at the border, keeps the z order of the copy; new views take the current size and a free name") {
    UiDoc doc = oneViewDoc();   // 20261019 ZJH 评审 B-16
    put(&doc, "rect#1", "rect", QRect(100, 100, 50, 50));
    put(&doc, "rect#2", "rect", QRect(120, 120, 50, 50));   // 20261019 ZJH 在上
    doc.grid.nSize = 4;   // 20261019 ZJH 网格 4：错开 10
    UiEditSession s(doc);
    s.select(QStringLiteral("rect#2"));
    s.select(QStringLiteral("rect#1"), true);   // 20261019 ZJH 反着选：粘出来的上下关系仍按 Z 顺序
    CHECK(s.copySelected());
    CHECK(s.paste());
    CHECK(rectOf(s, "rect#3") == QRect(110, 110, 50, 50));   // 20261019 ZJH rect#1 的副本先粘（在下）
    CHECK(rectOf(s, "rect#4") == QRect(130, 130, 50, 50));
    CHECK(idsOf(s).mid(2) == QStringList({QStringLiteral("rect#3"), QStringLiteral("rect#4")}));
    UiGrid g = s.doc().grid;
    g.nSize = 20;   // 20261019 ZJH 网格 20：错开 20
    s.setGrid(g);
    CHECK(s.paste());
    CHECK(rectOf(s, "rect#5") == QRect(130, 130, 50, 50));   // 20261019 ZJH 剪贴板位置已错到 (110, 110)，再错 20
    UiDoc corner = oneViewDoc();
    put(&corner, "rect#1", "rect", QRect(1145, 745, 50, 50));
    UiEditSession s2(corner);
    s2.selectAll();
    CHECK(s2.copySelected());
    CHECK(s2.paste());
    CHECK(rectOf(s2, "rect#2") == QRect(1150, 750, 50, 50));   // 20261019 ZJH 错出工作区：夹回
    UiDoc big = oneViewDoc();
    big.vecViews[0].sz = QSize(1600, 900);
    UiEditSession s3(big);
    CHECK(s3.renameView(0, QStringLiteral("视图 2")));   // 20261019 ZJH 先占掉「视图 2」
    s3.addView();
    CHECK(s3.currentView().sz == QSize(1600, 900));     // 20261019 ZJH 同当前工作区尺寸
    CHECK(s3.currentView().strName == QStringLiteral("视图 3"));   // 20261019 ZJH 撞名往后数
}

TEST_CASE("Q14a UiEditSession: redo after switching tabs does not carry the other view's selection") {
    UiEditSession s(UiDoc::factoryDoc(false));   // 20261019 ZJH 两个出厂视图都有判定块（变异 S07）
    CHECK(s.insertWidget(QStringLiteral("rect"), QPoint(0, 0)) == QStringLiteral("rect#1"));   // 20261019 ZJH 在主视图改一处
    CHECK(s.setCurrentView(1));
    s.select(QStringLiteral("verdict"));   // 20261019 ZJH 第二个视图里选中判定块
    CHECK(s.undo());
    CHECK(s.currentViewIndex() == 0);
    CHECK(s.redo());   // 20261019 ZJH 重做落在主视图，不带第二个视图的选中（主视图里也有同号的判定块）
    CHECK(s.currentViewIndex() == 0);
    CHECK_FALSE(s.isSelected(QStringLiteral("verdict")));
}

TEST_CASE("Q14a UiEditSession: a data widget covered only at a corner is still reported, at least 1%") {
    UiDoc doc = oneViewDoc();   // 20261019 ZJH 变异 S36：0.04% 四舍五入是 0，至少报 1%
    put(&doc, "verdict", "verdict", QRect(0, 0, 300, 200));
    put(&doc, "rect#1", "rect", QRect(295, 195, 50, 50));   // 20261019 ZJH 盖住右下角 5 × 5
    CHECK(UiEditSession(doc).coverageWarnings() == QStringList{QStringLiteral("「判定块」被上面的控件压住了 1%")});
}

TEST_CASE("Q14a UiEditSession: the undo history is capped") {
    UiDoc doc = oneViewDoc();
    put(&doc, "rect#1", "rect", QRect(0, 0, 50, 50));
    UiEditSession s(doc);
    s.select(QStringLiteral("rect#1"));
    for (int i = 0; i < UiEditSession::kMaxUndo + 5; ++i) {   // 20261019 ZJH 来回挪（每次都真的变了）
        REQUIRE(s.nudgeSelected(QPoint(i % 2 == 0 ? 1 : -1, 0)));
    }
    int nUndo = 0;
    while (s.undo()) ++nUndo;
    CHECK(nUndo == UiEditSession::kMaxUndo);
}
