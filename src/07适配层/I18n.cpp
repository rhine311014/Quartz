#include "I18n.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（插件显示串查表的唯一实现）
#include <QCoreApplication>
#include <QTranslator>

namespace quartz::ui::i18n {

namespace {
// 20260929 ZJH 装着的译文（进程里至多一份；reset / 再 install 先卸掉它）与当前语言
QTranslator* s_pTranslator = nullptr;
QTranslator* s_pToolsTranslator = nullptr;   // 20260930 ZJH P6g：插件显示串那一份（tools_*.qm；缺了不算失败：插件的字照旧中文）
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
    if (s_pToolsTranslator) {   // 20260930 ZJH P6g
        QCoreApplication::removeTranslator(s_pToolsTranslator);
        delete s_pToolsTranslator;
        s_pToolsTranslator = nullptr;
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
    // 20260930 ZJH P6g：插件显示串的译文另装一份；没嵌进来（资源缺）就只是插件的字照旧中文，界面语言照装
    auto* pTools = new QTranslator();
    if (pTools->load(QStringLiteral(":/i18n/tools_%1.qm").arg(strLang))) {
        QCoreApplication::installTranslator(pTools);
        s_pToolsTranslator = pTools;
    } else {
        delete pTools;
    }
    s_strCurrent = strLang;
    return true;
}

QString current() {
    return s_strCurrent;
}

}

namespace quartz::ui {

QString trTool(const QString& strSource) {
    return abi::toolText(strSource);   // 20260930 ZJH P6h：查表挪进 abi（内核、插件拼报错引用参数名也要用），这里只转一手
}

QString trToolField(const QString& strDisplay) {
    // 核心（InstanceRegions）给逐个检测区里的字段接的后缀；与那边逐字相同（i18n: skip）
    static const QString s_strPerInst = QStringLiteral("（逐个）");   // i18n: skip
    if (strDisplay.endsWith(s_strPerInst)) {
        return QCoreApplication::translate("quartz::ui::I18n", "%1（逐个）").arg(trTool(strDisplay.chopped(s_strPerInst.size())));
    }
    return trTool(strDisplay);
}

}
