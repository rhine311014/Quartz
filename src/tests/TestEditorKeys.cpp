// 20260925 ZJH A4：界面快捷键表（EditorKeys.h）。
//
// 为什么值得一份用例：这张表的全部价值在于「菜单上标的键 == 按下去生效的键 == 提示里写的键」，
// 以及「同一处不会有两个动作抢同一个键」。后者一旦发生，Qt 的表现是**两个都不触发**（歧义快捷键），
// 而且不报任何错——用户只会觉得"这个键怎么没用"。人肉记住哪些键用过了不可靠，这里逐条核对
#include <doctest/doctest.h>

#include "EditorKeys.h"

#include <QSet>

using namespace quartz::ui;

namespace {
// 20260925 ZJH 取某些范围里的全部绑定，查有没有两个动作用同一个键
QStringList collisions(const QList<keys::Scope>& lstScopes) {
    QHash<QString, QString> mapSeen;   // 按键文字 → 第一个占用它的动作
    QStringList lstClash;
    for (const keys::Binding& b : keys::allBindings()) {
        if (!lstScopes.contains(b.scope)) continue;
        const QString strKey = b.key.toString(QKeySequence::PortableText);
        if (mapSeen.contains(strKey)) lstClash << QStringLiteral("%1：%2 与 %3").arg(strKey, mapSeen.value(strKey), b.strAction);
        else mapSeen.insert(strKey, b.strAction);
    }
    return lstClash;
}
}   // namespace

TEST_CASE("快捷键表 A4: 同一范围里没有两个动作抢同一个键") {
    // 20260925 ZJH 编辑器与运行画面同在主窗口里（调机态编辑区就摆在运行画面上），要合起来查：
    // 运行画面的 WindowShortcut 与编辑器的键撞了，同样会变成歧义键
    const QStringList lstMain = collisions({keys::Scope::Editor, keys::Scope::RunScreen});
    CHECK_MESSAGE(lstMain.isEmpty(), lstMain.join(QStringLiteral("；")).toStdString());
    // 节点设置窗口是独立的顶层窗口，单独查（它的 F5/F6 与编辑器同义同键是**刻意**的，不算撞）
    const QStringList lstSetup = collisions({keys::Scope::NodeSetup});
    CHECK_MESSAGE(lstSetup.isEmpty(), lstSetup.join(QStringLiteral("；")).toStdString());
}

TEST_CASE("快捷键表 A4: 每条绑定都是一个真键，不是空的 QKeySequence") {
    // 20260925 ZJH QKeySequence(QKeySequence::StandardKey) 在某个平台没有定义时会是空的——
    // 那一条就成了"菜单上标着、按下去什么都不是"
    for (const keys::Binding& b : keys::allBindings()) {
        CAPTURE(b.strAction.toStdString());
        CHECK_FALSE(b.key.isEmpty());
    }
}

TEST_CASE("快捷键表 A4: 两个窗口里同义的动作用同一个键，手感一致") {
    CHECK(keys::trialRun() == keys::setupRunAll());   // 试跑：编辑器顶栏与节点设置窗口都是 F5
    CHECK(keys::runTo() == keys::setupRunTo());       // 运行到此：都是 F6
}

TEST_CASE("快捷键表 A4: 菜单与提示文字的格式") {
    // 20260925 ZJH 菜单用「动作\t按键」——QMenu 把 \t 之后右对齐成快捷键列；只是显示、不在 QAction 上登记，
    // 否则与部件上那一份构成歧义键、两边都不触发
    const QString strMenu = keys::menuText(QStringLiteral("只运行本节点"), keys::runOnly());
    CHECK(strMenu == QStringLiteral("只运行本节点\tF7"));
    const QString strTip = keys::tipText(QStringLiteral("试跑"), keys::trialRun());
    CHECK(strTip == QStringLiteral("试跑（F5）"));
}

TEST_CASE("快捷键表 A4: 刻意不给单键的动作确实没有被登记") {
    // 20260925 ZJH Enter 会抢走属性面板数值框的回车提交；F1 没有帮助系统可接（见 EditorKeys.h 头注）
    for (const keys::Binding& b : keys::allBindings()) {
        CAPTURE(b.strAction.toStdString());
        CHECK(b.key != QKeySequence(Qt::Key_Return));
        CHECK(b.key != QKeySequence(Qt::Key_Enter));
        CHECK(b.key != QKeySequence(Qt::Key_F1));
    }
}
