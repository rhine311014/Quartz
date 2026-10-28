// 20260915 ZJH M8-T3：见 LayoutSet.h 头注
#include "LayoutSet.h"

#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

Screen screenForRole(Role role) {
    // 20260915 ZJH 只分两档：工程师与管理员看同一屏（管理员多的是用户管理，不是多一屏）
    return (role == Role::Operator) ? Screen::Operator : Screen::Engineer;
}

QString screenTitle(Screen s) {
    return (s == Screen::Operator) ? QCoreApplication::translate("quartz::ui::LayoutSet", "操作员画面") : QCoreApplication::translate("quartz::ui::LayoutSet", "工程师画面");
}

LayoutSet::LayoutSet() : m_op(ScreenLayout::defaultLayout()), m_eng(ScreenLayout::defaultLayout()) {}

const ScreenLayout& LayoutSet::layoutFor(Screen s) const {
    return (s == Screen::Operator) ? m_op : m_eng;
}

void LayoutSet::setLayout(Screen s, const ScreenLayout& layout) {
    if (s == Screen::Operator) m_op = layout; else m_eng = layout;
}

QJsonObject LayoutSet::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("version"), 1);
    obj.insert(QStringLiteral("operator"), m_op.toJson());
    obj.insert(QStringLiteral("engineer"), m_eng.toJson());
    return obj;
}

LayoutSet LayoutSet::fromJson(const QJsonObject& obj, QString* pErr) {
    LayoutSet set;
    if (pErr) pErr->clear();
    // 20260915 ZJH 单份旧格式：顶层直接是 ScreenLayout（有 "panels"）。两套都取它——老用户升级后看到的还是他拖好的那屏
    if (obj.contains(QStringLiteral("panels"))) {
        QString strErr;
        const ScreenLayout single = ScreenLayout::fromJson(obj, &strErr);
        set.m_op = single;
        set.m_eng = single;
        if (pErr && !strErr.isEmpty()) *pErr = strErr;
        return set;
    }
    QString strErrOp, strErrEng;
    set.m_op = ScreenLayout::fromJson(obj.value(QStringLiteral("operator")).toObject(), &strErrOp);
    if (obj.contains(QStringLiteral("engineer"))) {
        set.m_eng = ScreenLayout::fromJson(obj.value(QStringLiteral("engineer")).toObject(), &strErrEng);
    } else {
        set.m_eng = set.m_op;   // 20260915 ZJH 缺工程师屏：先跟操作员屏一样，等现场自己拖
    }
    if (pErr) {
        QStringList lst;
        if (!strErrOp.isEmpty()) lst << QStringLiteral("操作员画面：%1").arg(strErrOp);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        if (!strErrEng.isEmpty()) lst << QStringLiteral("工程师画面：%1").arg(strErrEng);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        *pErr = lst.join(QStringLiteral("；"));   // 20260930 ZJH P6e：只进日志（i18n: skip）
    }
    return set;
}

QString LayoutSet::pathForRecipe(const QString& strRecipePath) {
    if (strRecipePath.trimmed().isEmpty()) return QString();
    QString strBase = strRecipePath;
    if (strBase.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) strBase.chop(5);
    return strBase + QStringLiteral(".layout.json");
}

// 20261011 ZJH Q3 评审修正 M-3：Q3 之前的检测出厂（统计在右下可见；模板状态、装配看板那时没有，读回时按出厂位置补成隐藏）。
// 升级前在「界面」里没动过就点了确定的现场，文件读回来就是这一份——它也是「没被人改过的出厂」
// 20261019 ZJH Q14a：从匿名命名空间挪出、改名 legacyInspectionFactoryLayout（UiDoc 的 adaptUiDocToSolution 同用）
ScreenLayout legacyInspectionFactoryLayout() {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    layout.setVisible(QLatin1String(PanelId::kTplStatus), false);
    layout.setVisible(QLatin1String(PanelId::kSideTabs), false);   // 20261022 ZJH 界面 P1-b：那时也没有右栏页签（与统计同格，不藏会重叠）
    layout.setVisible(QLatin1String(PanelId::kStats), true);
    return layout;
}

// 20261022 ZJH 界面 P1-b：P1 之前（Q3 起）的检测出厂——右下单独一块模板状态、没有右栏页签。
// 没动过「界面」的现场存下来的就是这一份，adaptUiDocToSolution 认出来后换成现在的出厂（右栏页签）
ScreenLayout q3InspectionFactoryLayout() {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    layout.setVisible(QLatin1String(PanelId::kSideTabs), false);    // 20261022 ZJH 那时没有右栏页签
    layout.setVisible(QLatin1String(PanelId::kTplStatus), true);    // 20261022 ZJH 模板状态单独上屏
    return layout;
}

}
