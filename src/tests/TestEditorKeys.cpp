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
}

TEST_CASE("快捷键表 S5: 节点设置窗口撤了，表里只剩编辑器与运行画面两个范围") {
    // 20261111 ZJH S5 撤窗：原来还有一个 NodeSetup 范围（窗口底栏 F5 / F6），窗口没了它的键位一并没了；
    // 范围逐条核对——将来谁再加一个独立窗口范围，要在这里明确改一次
    int nEditor = 0, nRunScreen = 0;   // 20261111 ZJH 各范围的条数
    for (const keys::Binding& b : keys::allBindings()) {   // 20261111 ZJH 逐条绑定
        CAPTURE(b.strAction.toStdString());   // 20261111 ZJH 失败时带上动作名
        const bool bKnownScope = (b.scope == keys::Scope::Editor || b.scope == keys::Scope::RunScreen);   // 20261111 ZJH 只许这两个范围
        CHECK(bKnownScope);   // 20261111 ZJH 每条绑定的范围只许是编辑器或运行画面
        if (b.scope == keys::Scope::Editor) ++nEditor;   // 20261111 ZJH 编辑器范围计数
        else ++nRunScreen;                                // 20261111 ZJH 其余（上面已核过只能是运行画面）
    }
    CHECK(nEditor > 0);      // 20261111 ZJH 编辑器范围不能空（防表被清空后上面的循环空转也绿）
    CHECK(nRunScreen > 0);   // 20261111 ZJH 运行画面范围同样不能空
}

TEST_CASE("快捷键表 A4: 每条绑定都是一个真键，不是空的 QKeySequence") {
    // 20260925 ZJH QKeySequence(QKeySequence::StandardKey) 在某个平台没有定义时会是空的——
    // 那一条就成了"菜单上标着、按下去什么都不是"
    for (const keys::Binding& b : keys::allBindings()) {
        CAPTURE(b.strAction.toStdString());
        CHECK_FALSE(b.key.isEmpty());
    }
}

TEST_CASE("快捷键表 A4: 主界面里「试跑 / 运行到此」的键就是登记的那两个，F5 / F6 手感不变") {
    // 20261111 ZJH S5：原来这条钉的是「编辑器顶栏与节点设置窗口同义同键」，窗口撤了，改钉主界面这两个动作确实登记在 Editor 范围里、键是 F5 / F6
    bool bTrial = false, bRunTo = false;   // 20261111 ZJH 表里有没有找到这两条
    for (const keys::Binding& b : keys::allBindings()) {   // 20261111 ZJH 逐条绑定
        if (b.scope != keys::Scope::Editor) continue;   // 20261111 ZJH 只看编辑器范围
        if (b.key == keys::trialRun() && b.strAction == QCoreApplication::translate("quartz::ui::EditorKeys", "试跑一帧")) bTrial = true;
        if (b.key == keys::runTo() && b.strAction == QCoreApplication::translate("quartz::ui::EditorKeys", "运行到此")) bRunTo = true;
    }
    CHECK(bTrial);   // 20261111 ZJH 表里找到了「试跑一帧」且键是 trialRun()
    CHECK(bRunTo);   // 20261111 ZJH 表里找到了「运行到此」且键是 runTo()
    CHECK(keys::trialRun() == QKeySequence(Qt::Key_F5));   // 20261111 ZJH 试跑一帧仍是 F5
    CHECK(keys::runTo() == QKeySequence(Qt::Key_F6));      // 20261111 ZJH 运行到此仍是 F6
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
