#pragma once
// 20260925 ZJH A4（阿丘 AQVision 对照）：界面快捷键的**唯一出处**。
//
// 为什么要一张表：同一个键要出现在三处——真正生效的 QShortcut / 按钮 setShortcut、右键菜单右侧的按键提示、
// 按钮悬停提示里的「（F5）」。三处各写一个字面量，迟早有一处改了另两处没改：菜单上写着 F6，按下去却是 F7。
// AQVision 的流程栏右键菜单每一项右侧都标着快捷键（手册截图 ytc.png），用鼠标的人顺带就学会了键盘——
// 这件事值得学，但前提是标出来的键**一定是真的那个键**，所以从这张表取。
//
// 这次顺带修掉的缺陷：Ctrl+S 原先挂在 FlowEditController 自己身上（WindowShortcut），而窗口收敛后
// 那个控件**从不显示**（部件交给运行画面去摆，surfaceSelf 直接返回）——一个从不显示的窗口不可能成为
// 活动窗口，Ctrl+S 于是**永远不会触发**（09-22 收敛窗口时留下的）。现在挂到按钮上：按钮可见且可用才生效，
// 生产态编辑器顶栏被藏起来，这些键自然失效，不用另写判断。
//
// 明确不做的键（记下来免得将来有人加回去）：
//   · Enter —— 会抢走属性面板数值框的回车提交；双击卡片已经能打开节点设置
//   · F1    —— 没有帮助系统可接
//   · 启动/停止、生产/调机切换、应用到运行、退出 —— 会停线或改产线状态，不给单键
//
// 纯头文件、不含部件：allBindings() 能在测试进程里被逐条核对「同一范围内没有撞键」
#include <QKeySequence>
#include <QString>
#include <QVector>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui::keys {

// 20260925 ZJH **一律写明确按键，不用 QKeySequence::StandardKey**（Copy/Undo/Save 那一套）。
// 标准键要问平台主题才解析得出来，测试进程只有 QCoreApplication、平台主题是空指针——
// 构造 QKeySequence(QKeySequence::Delete) 当场 SIGSEGV（本表的撞键用例第一次跑就撞上了）。
// 本软件只跑 Windows，标准键在 Windows 上就是下面这些固定组合，写明确的反而确定、可测、不随平台漂
// ---- 画布 / 流程清单：挂在部件上（WidgetWithChildrenShortcut），焦点在它们里面才生效 ----
inline QKeySequence rename()    { return QKeySequence(Qt::Key_F2); }                    // 重命名选中的节点
inline QKeySequence runTo()     { return QKeySequence(Qt::Key_F6); }                    // 运行到此（含上游）
inline QKeySequence runOnly()   { return QKeySequence(Qt::Key_F7); }                    // 只运行本节点（上游用缓存）
inline QKeySequence remove()    { return QKeySequence(Qt::Key_Delete); }                // 删除
inline QKeySequence copyNodes() { return QKeySequence(Qt::CTRL | Qt::Key_C); }          // 复制节点
inline QKeySequence pasteNodes(){ return QKeySequence(Qt::CTRL | Qt::Key_V); }          // 粘贴节点
inline QKeySequence undo()      { return QKeySequence(Qt::CTRL | Qt::Key_Z); }          // 20261031 ZJH 撤销
inline QKeySequence redo()      { return QKeySequence(Qt::CTRL | Qt::Key_Y); }               // 20261031 ZJH 重做
inline QKeySequence redoAlt()   { return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z); }   // 另一半人的肌肉记忆
inline QKeySequence selectAll() { return QKeySequence(Qt::CTRL | Qt::Key_A); }          // 20261031 ZJH 全选
inline QKeySequence group()     { return QKeySequence(Qt::CTRL | Qt::Key_G); }          // 20261011 ZJH Q2d-T10：组合（工具流程里多选的）
inline QKeySequence ungroup()   { return QKeySequence(Qt::CTRL | Qt::Key_U); }          // 20261011 ZJH Q2d-T10：取消组合（选中的群组）

// ---- 编辑器顶栏：挂在按钮上，调机态顶栏可见才生效 ----
inline QKeySequence trialRun()  { return QKeySequence(Qt::Key_F5); }                    // 试跑一帧
inline QKeySequence save()      { return QKeySequence(Qt::CTRL | Qt::Key_S); }          // 保存

// ---- 节点设置窗口：挂在它底栏的按钮上 ----
inline QKeySequence setupRunAll() { return QKeySequence(Qt::Key_F5); }   // 试跑（与编辑器的 F5 同义，手感一致）
inline QKeySequence setupRunTo()  { return QKeySequence(Qt::Key_F6); }   // 运行到此（同上）

// ---- 运行画面：单帧态「下一帧」，只在单帧态由 RunWindow 打开 ----
inline QKeySequence nextFrame()    { return QKeySequence(Qt::Key_N); }
inline QKeySequence nextFrameAlt() { return QKeySequence(Qt::Key_Right); }  // 20261031 ZJH 下一帧的另一个键：右方向键

// 20260925 ZJH 按键的显示文字。NativeText：Windows 上是「Ctrl+S」「Del」，与系统菜单一致
inline QString keyText(const QKeySequence& key) { return key.toString(QKeySequence::NativeText); }

// 20260925 ZJH 菜单项文字：「动作\t按键」。QMenu 把 \t 之后的部分右对齐显示成快捷键列——
// 只是显示，**不在 QAction 上登记快捷键**：真正生效的那一份在部件/按钮上，登记两份会让 Qt 判成歧义键、两边都不触发
inline QString menuText(const QString& strAction, const QKeySequence& key) {
    return strAction + QLatin1Char('\t') + keyText(key);  // 20261031 ZJH 动作名、制表符、按键文字连成一串
}

// 20260925 ZJH 按钮悬停提示：「原提示（F5）」
inline QString tipText(const QString& strTip, const QKeySequence& key) {
    // 20261031 ZJH 原提示后面加括号写上按键
    return QCoreApplication::translate("quartz::ui::EditorKeys", "%1（%2）").arg(strTip, keyText(key));
}

// 20260925 ZJH 生效范围。**同一范围内不许撞键**；Editor 与 RunScreen 同在主窗口里，也要合起来查
enum class Scope { Editor, NodeSetup, RunScreen };

// 20261031 ZJH 一条快捷键登记：生效范围、动作名、按键
struct Binding {
    Scope        scope;  // 20261031 ZJH 生效范围，同一范围内不许撞键
    QString      strAction;  // 20261031 ZJH 动作名，界面文字
    QKeySequence key;        // 20261031 ZJH 按键
};

// 20260925 ZJH 全部登记。新加快捷键**必须**加在这里——用例靠它查撞键
inline QVector<Binding> allBindings() {
    return {  // 20261031 ZJH 按范围逐条列出全部快捷键
        // 20261031 ZJH 编辑器范围：画布、流程清单与顶栏的键
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "重命名"), rename()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "运行到此"), runTo()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "只运行本节点"), runOnly()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "删除"), remove()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "复制节点"), copyNodes()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "粘贴节点"), pasteNodes()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "撤销"), undo()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "重做"), redo()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "重做（另一键）"), redoAlt()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "全选"), selectAll()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "组合"), group()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "取消组合"), ungroup()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "试跑一帧"), trialRun()},
        {Scope::Editor, QCoreApplication::translate("quartz::ui::EditorKeys", "保存"), save()},
        {Scope::NodeSetup, QCoreApplication::translate("quartz::ui::EditorKeys", "试跑"), setupRunAll()},
        {Scope::NodeSetup, QCoreApplication::translate("quartz::ui::EditorKeys", "运行到此"), setupRunTo()},
        {Scope::RunScreen, QCoreApplication::translate("quartz::ui::EditorKeys", "下一帧"), nextFrame()},
        {Scope::RunScreen, QCoreApplication::translate("quartz::ui::EditorKeys", "下一帧（另一键）"), nextFrameAlt()},
    };
}

}   // namespace quartz::ui::keys
