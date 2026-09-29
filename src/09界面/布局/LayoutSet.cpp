// 20260915 ZJH M8-T3：见 LayoutSet.h 头注
#include "LayoutSet.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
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

bool LayoutSet::load(const QString& strPath, QString* pErr) {
    if (pErr) pErr->clear();
    QFile file(strPath);
    if (!file.exists()) return false;   // 这份方案还没自己的画面：不是错误
    if (!file.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QStringLiteral("打不开 %1：%2").arg(strPath, file.errorString());   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QStringLiteral("%1 不是合法的 JSON：%2").arg(strPath, parseErr.errorString());   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;
    }
    QString strErr;
    *this = fromJson(doc.object(), &strErr);
    // 20260915 ZJH 某一套坏了已各自回落出厂，文件本身算读到了（返回真）；原因带出去让调用方记日志
    if (pErr) *pErr = strErr;
    return true;
}

bool LayoutSet::save(const QString& strPath, QString* pErr) const {
    if (pErr) pErr->clear();
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    // 20260915 ZJH QSaveFile：写到临时文件再原子改名，断电不会留下半份布局（半份布局 fromJson 会整份拒绝回落出厂，
    // 现场看到的是"我拖的画面没了"）
    QSaveFile file(strPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QStringLiteral("写不了 %1：%2").arg(strPath, file.errorString());   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (pErr) *pErr = QStringLiteral("写 %1 失败：%2").arg(strPath, file.errorString());   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return false;
    }
    return true;
}

}
