#include "I18n.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（插件显示串查表的唯一实现）
#include <QCoreApplication>
#include <QTranslator>

namespace quartz::ui::i18n {

namespace {
// 20260929 ZJH 装着的译文（进程里至多一份；reset / 再 install 先卸掉它）与当前语言
QTranslator* s_pTranslator = nullptr;
QTranslator* s_pToolsTranslator = nullptr;   // 20260930 ZJH P6g：插件显示串那一份（tools_*.qm；缺了不算失败：插件的字照旧中文）
QString      s_strCurrent = QStringLiteral("zh");  // 20261031 ZJH 当前语言代码，缺省中文
}   // namespace

// 20261031 ZJH 认得的语言代码，第一个是缺省
QStringList languageCodes() {
    return {QStringLiteral("zh"), QStringLiteral("en")};   // 第一个是缺省
}

// 20261031 ZJH 下拉里给人看的语言名，认不出的代码原样返回
QString languageName(const QString& strCode) {
    if (strCode == QLatin1String("zh")) return QStringLiteral("中文");     // 各用各自的语言写：切到哪种都认得出来   // 20260930 ZJH P6f：语言的自称，两种界面下都写「中文」（i18n: skip）
    if (strCode == QLatin1String("en")) return QStringLiteral("English");  // 20261031 ZJH 英文的自称
    return strCode;  // 20261031 ZJH 认不出：原样返回
}

// 20261031 ZJH 认不出的语言代码回落缺省
QString normalized(const QString& strCode) {
    return languageCodes().contains(strCode) ? strCode : languageCodes().first();   // 认不出（手改、老版本写的）回落缺省
}

// 20261031 ZJH 卸掉装过的两份译文，回到中文
void reset() {
    if (s_pTranslator) {  // 20261031 ZJH 装过界面译文才卸
        QCoreApplication::removeTranslator(s_pTranslator);  // 20261031 ZJH 从应用上摘下
        delete s_pTranslator;   // 20261031 ZJH 释放
        s_pTranslator = nullptr;  // 20261031 ZJH 清空，免得再卸一次
    }
    if (s_pToolsTranslator) {   // 20260930 ZJH P6g
        QCoreApplication::removeTranslator(s_pToolsTranslator);  // 20261031 ZJH 从应用上摘下
        delete s_pToolsTranslator;  // 20261031 ZJH 释放
        s_pToolsTranslator = nullptr;  // 20261031 ZJH 清空
    }
    s_strCurrent = QStringLiteral("zh");  // 20261031 ZJH 回到中文
}

// 20261031 ZJH 装某种语言的译文：先卸旧的，中文不装，界面译文装不上交回假，插件译文缺了不算失败
bool install(const QString& strCode, QString* pErr) {
    reset();   // 再调一次先卸掉上一次装的（进程里至多一份）
    const QString strLang = normalized(strCode);       // 20261031 ZJH 认不出的回落中文
    if (strLang == QLatin1String("zh")) return true;   // 中文什么都不装（裁定 P6-h）：源文字就是中文
    auto* pTranslator = new QTranslator();             // 20261031 ZJH 界面译文的翻译器
    const QString strQm = QStringLiteral(":/i18n/quartz_%1.qm").arg(strLang);  // 20261031 ZJH 嵌在资源里的译文文件
    if (!pTranslator->load(strQm)) {   // 构建没把译文嵌进来（资源缺失）：照常用中文跑
        delete pTranslator;            // 20261031 ZJH 装不上：释放
        if (pErr) *pErr = QStringLiteral("没找到界面译文 %1，照常用中文").arg(strQm);   // 20260930 ZJH P6f：只进日志（i18n: skip）
        return false;                  // 20261031 ZJH 装失败，程序照常用中文
    }
    QCoreApplication::installTranslator(pTranslator);                      // 20261031 ZJH 装到应用上
    s_pTranslator = pTranslator;       // 20261031 ZJH 记下，reset 时卸
    // 20260930 ZJH P6g：插件显示串的译文另装一份；没嵌进来（资源缺）就只是插件的字照旧中文，界面语言照装
    auto* pTools = new QTranslator();
    if (pTools->load(QStringLiteral(":/i18n/tools_%1.qm").arg(strLang))) {  // 20261031 ZJH 插件显示串的译文
        QCoreApplication::installTranslator(pTools);                        // 20261031 ZJH 装到应用上
        s_pToolsTranslator = pTools;  // 20261031 ZJH 记下，reset 时卸
    } else {  // 20261031 ZJH 没嵌进来：插件的字照旧中文
        delete pTools;                // 20261031 ZJH 释放
    }
    s_strCurrent = strLang;           // 20261031 ZJH 记下当前语言
    return true;                      // 20261031 ZJH 装好了
}

// 20261031 ZJH 当前装的语言（没装或装失败是中文）
QString current() {
    return s_strCurrent;  // 20261031 ZJH 交回当前语言代码
}

}

namespace quartz::ui {

// 20261031 ZJH 插件给的显示串按界面语言翻译，没有译文原样返回
QString trTool(const QString& strSource) {
    return abi::toolText(strSource);   // 20260930 ZJH P6h：查表挪进 abi（内核、插件拼报错引用参数名也要用），这里只转一手
}

// 20261031 ZJH 输出字段显示名的翻译：带逐个后缀的拆开分别译再接回
QString trToolField(const QString& strDisplay) {
    // 核心（InstanceRegions）给逐个检测区里的字段接的后缀；与那边逐字相同（i18n: skip）
    static const QString s_strPerInst = QStringLiteral("（逐个）");   // i18n: skip
    if (strDisplay.endsWith(s_strPerInst)) {                      // 20261031 ZJH 带逐个后缀
        // 20261031 ZJH 去掉后缀译名字，再接上译过的后缀
        return QCoreApplication::translate("quartz::ui::I18n", "%1（逐个）").arg(trTool(strDisplay.chopped(s_strPerInst.size())));
    }
    return trTool(strDisplay);  // 20261031 ZJH 不带后缀：直接译
}

}
