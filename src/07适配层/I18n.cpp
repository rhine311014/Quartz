#include "I18n.h"
#include <QCoreApplication>
#include <QTranslator>

namespace quartz::ui::i18n {

namespace {
// 20260929 ZJH 装着的译文（进程里至多一份；reset / 再 install 先卸掉它）与当前语言
QTranslator* s_pTranslator = nullptr;
QString      s_strCurrent = QStringLiteral("zh");
}   // namespace

QStringList languageCodes() {
    return {QStringLiteral("zh"), QStringLiteral("en")};   // 第一个是缺省
}

QString languageName(const QString& strCode) {
    if (strCode == QLatin1String("zh")) return QStringLiteral("中文");     // 各用各自的语言写：切到哪种都认得出来   // 20260930 ZJH P6f：语言的自称，两种界面下都写「中文」（i18n: skip）
    if (strCode == QLatin1String("en")) return QStringLiteral("English");
    return strCode;
}

QString normalized(const QString& strCode) {
    return languageCodes().contains(strCode) ? strCode : languageCodes().first();   // 认不出（手改、老版本写的）回落缺省
}

void reset() {
    if (s_pTranslator) {
        QCoreApplication::removeTranslator(s_pTranslator);
        delete s_pTranslator;
        s_pTranslator = nullptr;
    }
    s_strCurrent = QStringLiteral("zh");
}

bool install(const QString& strCode, QString* pErr) {
    reset();   // 再调一次先卸掉上一次装的（进程里至多一份）
    const QString strLang = normalized(strCode);
    if (strLang == QLatin1String("zh")) return true;   // 中文什么都不装（裁定 P6-h）：源文字就是中文
    auto* pTranslator = new QTranslator();
    const QString strQm = QStringLiteral(":/i18n/quartz_%1.qm").arg(strLang);
    if (!pTranslator->load(strQm)) {   // 构建没把译文嵌进来（资源缺失）：照常用中文跑
        delete pTranslator;
        if (pErr) *pErr = QStringLiteral("没找到界面译文 %1，照常用中文").arg(strQm);   // 20260930 ZJH P6f：只进日志（i18n: skip）
        return false;
    }
    QCoreApplication::installTranslator(pTranslator);
    s_pTranslator = pTranslator;
    s_strCurrent = strLang;
    return true;
}

QString current() {
    return s_strCurrent;
}

}
