// 20260915 ZJH M8-T3：见 LayoutSet.h 头注
#include "LayoutSet.h"

#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 角色映射到画面：操作员看操作员屏，其余看工程师屏
Screen screenForRole(Role role) {
    // 20260915 ZJH 只分两档：工程师与管理员看同一屏（管理员多的是用户管理，不是多一屏）
    return (role == Role::Operator) ? Screen::Operator : Screen::Engineer;
}

// 20261031 ZJH 画面的中文显示名，经翻译表取当前语言
QString screenTitle(Screen s) {
    // 20261031 ZJH 操作员屏与工程师屏各给一个标题
    return (s == Screen::Operator) ? QCoreApplication::translate("quartz::ui::LayoutSet", "操作员画面") : QCoreApplication::translate("quartz::ui::LayoutSet", "工程师画面");
}

LayoutSet::LayoutSet() : m_op(ScreenLayout::defaultLayout()), m_eng(ScreenLayout::defaultLayout()) {}  // 20261031 ZJH 两套都从出厂布局起步

// 20261031 ZJH 按画面取对应那一套布局
const ScreenLayout& LayoutSet::layoutFor(Screen s) const {
    return (s == Screen::Operator) ? m_op : m_eng;  // 20261031 ZJH 操作员屏返回操作员那份，否则返回工程师那份
}

// 20261031 ZJH 按画面整份替换对应那一套布局
void LayoutSet::setLayout(Screen s, const ScreenLayout& layout) {
    if (s == Screen::Operator) m_op = layout; else m_eng = layout;  // 20261031 ZJH 只改选中的那一套，另一套不动
}

// 20261031 ZJH 两套画面写成 version 1 的 JSON，现只有用例拿它造旧格式文件
QJsonObject LayoutSet::toJson() const {
    QJsonObject obj;  // 20261031 ZJH 顶层对象
    obj.insert(QStringLiteral("version"), 1);  // 20261031 ZJH 旧格式版本号写 1
    obj.insert(QStringLiteral("operator"), m_op.toJson());  // 20261031 ZJH 操作员屏布局
    obj.insert(QStringLiteral("engineer"), m_eng.toJson());  // 20261031 ZJH 工程师屏布局
    return obj;  // 20261031 ZJH 返回拼好的整份 JSON
}

// 20261031 ZJH 读旧格式 JSON 成两套画面，某套坏了只回落那一套
LayoutSet LayoutSet::fromJson(const QJsonObject& obj, QString* pErr) {
    LayoutSet set;  // 20261031 ZJH 两套都先是出厂布局，读不到的那套保持出厂
    if (pErr) pErr->clear();  // 20261031 ZJH 先清空出错说明，没出错时返回空串
    // 20260915 ZJH 单份旧格式：顶层直接是 ScreenLayout（有 "panels"）。两套都取它——老用户升级后看到的还是他拖好的那屏
    if (obj.contains(QStringLiteral("panels"))) {
        QString strErr;       // 20261031 ZJH 读单份布局的出错说明
        const ScreenLayout single = ScreenLayout::fromJson(obj, &strErr);  // 20261031 ZJH 按单份布局读一次
        set.m_op = single;    // 20261031 ZJH 操作员屏取它
        set.m_eng = single;   // 20261031 ZJH 工程师屏也取它
        if (pErr && !strErr.isEmpty()) *pErr = strErr;                     // 20261031 ZJH 单份读出错就原样转给调用方
        return set;           // 20261031 ZJH 单份旧格式到此读完
    }
    QString strErrOp, strErrEng;  // 20261031 ZJH 两套各自的出错说明，分开记好分别报
    set.m_op = ScreenLayout::fromJson(obj.value(QStringLiteral("operator")).toObject(), &strErrOp);  // 20261031 ZJH 读操作员屏，缺键时得到空对象并回落出厂
    if (obj.contains(QStringLiteral("engineer"))) {  // 20261031 ZJH 文件里有工程师屏才单独读它
        set.m_eng = ScreenLayout::fromJson(obj.value(QStringLiteral("engineer")).toObject(), &strErrEng);  // 20261031 ZJH 读工程师屏，坏了只回落这一套
    } else {                    // 20261031 ZJH 缺工程师屏的分支
        set.m_eng = set.m_op;   // 20260915 ZJH 缺工程师屏：先跟操作员屏一样，等现场自己拖
    }
    if (pErr) {                 // 20261031 ZJH 调用方要出错说明才拼
        QStringList lst;        // 20261031 ZJH 收集两套各自的出错说明
        if (!strErrOp.isEmpty()) lst << QStringLiteral("操作员画面：%1").arg(strErrOp);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        if (!strErrEng.isEmpty()) lst << QStringLiteral("工程师画面：%1").arg(strErrEng);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        *pErr = lst.join(QStringLiteral("；"));   // 20260930 ZJH P6e：只进日志（i18n: skip）
    }
    return set;  // 20261031 ZJH 返回读好的两套画面
}

// 20261031 ZJH 方案路径换成并排的画面文件路径，空路径返回空串
QString LayoutSet::pathForRecipe(const QString& strRecipePath) {
    if (strRecipePath.trimmed().isEmpty()) return QString();  // 20261031 ZJH 没有方案文件时用全局那份，返回空串
    QString strBase = strRecipePath;  // 20261031 ZJH 从方案路径出发拼画面文件名
    if (strBase.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) strBase.chop(5);  // 20261031 ZJH 去掉末尾的 .json，不分大小写
    return strBase + QStringLiteral(".layout.json");          // 20261031 ZJH 接上画面文件后缀
}

// 20261011 ZJH Q3 评审修正 M-3：Q3 之前的检测出厂（统计在右下可见；模板状态、装配看板那时没有，读回时按出厂位置补成隐藏）。
// 升级前在「界面」里没动过就点了确定的现场，文件读回来就是这一份——它也是「没被人改过的出厂」
// 20261019 ZJH Q14a：从匿名命名空间挪出、改名 legacyInspectionFactoryLayout（UiDoc 的 adaptUiDocToSolution 同用）
ScreenLayout legacyInspectionFactoryLayout() {
    ScreenLayout layout = ScreenLayout::railFactoryLayout();       // 20261031 ZJH 从当前出厂出发再改成老样子（20261104 ZJH P4：那时带左栏，从带左栏的出厂出发）
    layout.setVisible(QLatin1String(PanelId::kTplStatus), false);  // 20261031 ZJH 那时还没有模板状态，藏起来
    layout.setVisible(QLatin1String(PanelId::kSideTabs), false);   // 20261022 ZJH 界面 P1-b：那时也没有右栏页签（与统计同格，不藏会重叠）
    layout.setVisible(QLatin1String(PanelId::kStats), true);       // 20261031 ZJH 那时统计在右下可见
    return layout;  // 20261031 ZJH 返回老检测出厂
}

// 20261022 ZJH 界面 P1-b：P1 之前（Q3 起）的检测出厂——右下单独一块模板状态、没有右栏页签。
// 没动过「界面」的现场存下来的就是这一份，adaptUiDocToSolution 认出来后换成现在的出厂（右栏页签）
ScreenLayout q3InspectionFactoryLayout() {
    ScreenLayout layout = ScreenLayout::railFactoryLayout();        // 20261031 ZJH 从当前出厂出发再改成 Q3 那时的样子（20261104 ZJH P4：那时带左栏，从带左栏的出厂出发）
    layout.setVisible(QLatin1String(PanelId::kSideTabs), false);    // 20261022 ZJH 那时没有右栏页签
    layout.setVisible(QLatin1String(PanelId::kTplStatus), true);    // 20261022 ZJH 模板状态单独上屏
    return layout;  // 20261031 ZJH 返回 Q3 检测出厂
}

// 20261102 ZJH 第 1 刀 A9：11-02 之前的装配出厂——从检测出厂出发，判定 / 检查项 / 模板状态 / 统计 / 右栏页签全藏，装配看板占满右栏 8 行
ScreenLayout p1AssemblyFactoryLayout() {
    ScreenLayout layout = ScreenLayout::railFactoryLayout();   // 20261102 ZJH 从检测出厂出发（面板集合同那时；20261104 ZJH P4：那时带左栏，从带左栏的出厂出发）
    // 20261102 ZJH 那时右栏这几块全藏
    for (const char* szId : {PanelId::kVerdict, PanelId::kChecks, PanelId::kTplStatus, PanelId::kStats, PanelId::kSideTabs}) layout.setVisible(QLatin1String(szId), false);
    if (PanelPlacement* pBoard = layout.find(QLatin1String(PanelId::kAsmBoard))) {   // 20261102 ZJH 装配看板
        pBoard->nRowSpan = 8;     // 20261102 ZJH 那时占满右栏
        pBoard->bVisible = true;  // 20261102 ZJH 上屏
    }
    return layout;  // 20261102 ZJH 返回旧装配出厂
}

}
