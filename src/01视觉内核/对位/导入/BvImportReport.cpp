// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入报告（条目的种类与用途见 BvImportReport.h）
#include "BvImportReport.h"
#include <QCoreApplication>   // QCoreApplication::translate：分节标题在产生处翻译
#include <QJsonArray>         // 条目数组

namespace quartz::align {

namespace {

// 20261005 ZJH 全部种类（toText / toJson 按这个顺序分节，与枚举值顺序一致）
constexpr BvImportItemKind kAllKinds[] = {
    BvImportItemKind::Imported,     // 20261005 ZJH 导入了什么
    BvImportItemKind::Defaulted,    // 20261005 ZJH 缺省补了什么
    BvImportItemKind::FakeDefault,  // 20261005 ZJH 假缺省
    BvImportItemKind::Marked,       // 20261005 ZJH 保留但 P1 不执行
    BvImportItemKind::Unsupported,  // 20261005 ZJH P1 不支持
    BvImportItemKind::Warning,      // 20261005 ZJH 告警
};

}  // namespace

// 20261031 ZJH 追加一条报告条目：种类、出处、说明，以及供用例与界面查找的稳定标识
void BvImportReport::add(BvImportItemKind eKind, const QString& strWhere, const QString& strMessage, const QString& strCode) {
    BvImportItem item;              // 20261005 ZJH 新条目
    item.eKind = eKind;             // 20261005 ZJH 种类
    item.strWhere = strWhere;       // 20261005 ZJH 出处
    item.strCode = strCode;         // 20261005 ZJH 稳定标识
    item.strMessage = strMessage;   // 20261005 ZJH 说明
    vecItems.push_back(item);       // 20261005 ZJH 追加（保持产生顺序，便于对照导入流程）
}

// 20261031 ZJH 数某一种类的条目有多少条
int BvImportReport::count(BvImportItemKind eKind) const {
    int nCount = 0;                               // 20261005 ZJH 计数
    for (const BvImportItem& item : vecItems) {   // 20261005 ZJH 逐条
        if (item.eKind == eKind) {                // 20261005 ZJH 种类相同才算
            ++nCount;                             // 20261005 ZJH 计一条
        }
    }
    return nCount;   // 20261005 ZJH 返回条数
}

// 20261031 ZJH 取出某一种类的全部条目，保持产生顺序
QVector<BvImportItem> BvImportReport::items(BvImportItemKind eKind) const {
    QVector<BvImportItem> vec;                    // 20261005 ZJH 结果
    for (const BvImportItem& item : vecItems) {   // 20261005 ZJH 逐条
        if (item.eKind == eKind) {                // 20261005 ZJH 种类相同
            vec.push_back(item);                  // 20261005 ZJH 收下
        }
    }
    return vec;   // 20261005 ZJH 返回这一类
}

// 20261031 ZJH 查有没有指定种类与标识的条目，出处关键字为空时不限出处
bool BvImportReport::hasCode(BvImportItemKind eKind, const QString& strCode, const QString& strWhereContains) const {
    for (const BvImportItem& item : vecItems) {                                          // 20261005 ZJH 逐条
        if (item.eKind != eKind || item.strCode != strCode) {                            // 20261005 ZJH 种类或标识不对
            continue;                                                                    // 20261005 ZJH 下一条
        }
        if (strWhereContains.isEmpty() || item.strWhere.contains(strWhereContains)) {   // 20261005 ZJH 出处不限或匹配
            return true;                                                                 // 20261005 ZJH 找到
        }
    }
    return false;   // 20261005 ZJH 没有
}

// 20261031 ZJH 种类转固定英文键，供 JSON 报告使用
QString BvImportReport::kindKey(BvImportItemKind eKind) {
    switch (eKind) {   // 20261005 ZJH 每个种类一个固定英文键（JSON 用，不翻译；不写 default，漏枚举值由 /w44062 报出来）
        case BvImportItemKind::Imported: return QStringLiteral("imported");          // 20261005 ZJH 导入了什么
        case BvImportItemKind::Defaulted: return QStringLiteral("defaulted");        // 20261005 ZJH 缺省
        case BvImportItemKind::FakeDefault: return QStringLiteral("fakeDefault");    // 20261005 ZJH 假缺省
        case BvImportItemKind::Marked: return QStringLiteral("marked");              // 20261005 ZJH 保留不执行
        case BvImportItemKind::Unsupported: return QStringLiteral("unsupported");    // 20261005 ZJH 不支持
        case BvImportItemKind::Warning: return QStringLiteral("warning");            // 20261005 ZJH 告警
    }
    return QStringLiteral("unknown");   // 20261005 ZJH 越界的枚举值（只在内存被写坏时出现）
}

// 20261031 ZJH 种类转界面上显示的分节标题，已按当前语言翻译
QString BvImportReport::kindTitle(BvImportItemKind eKind) {
    switch (eKind) {   // 20261005 ZJH 分节标题（界面与报告文本用，已翻译）
        // 20261031 ZJH 导入成功的条目
        case BvImportItemKind::Imported: return QCoreApplication::translate("BvImport", "导入了什么");
        // 20261031 ZJH BV 配置缺这个键、按 BV 同样的缺省值补上
        case BvImportItemKind::Defaulted: return QCoreApplication::translate("BvImport", "缺键取缺省（与 BV 同口径）");
        // 20261031 ZJH BV 的缺省值本身未定义、只能猜一个值，需人工核对
        case BvImportItemKind::FakeDefault: return QCoreApplication::translate("BvImport", "假缺省（BV 实际值未定义，请对照 BV 核对）");
        // 20261031 ZJH 原样保存进方案但当前版本不执行
        case BvImportItemKind::Marked: return QCoreApplication::translate("BvImport", "已原样保留、暂不执行");
        // 20261031 ZJH 当前版本完全不支持、没有导入
        case BvImportItemKind::Unsupported: return QCoreApplication::translate("BvImport", "暂不支持");
        // 20261031 ZJH 需要人工核对的告警
        case BvImportItemKind::Warning: return QCoreApplication::translate("BvImport", "告警（请核对）");
    }
    return QString();   // 20261005 ZJH 越界的枚举值：空标题
}

// 20261031 ZJH 生成给人看的纯文本报告：按种类分节，每条一行
QString BvImportReport::toText() const {
    QString strText;                                       // 20261005 ZJH 结果
    for (const BvImportItemKind eKind : kAllKinds) {       // 20261005 ZJH 逐个种类分节
        const QVector<BvImportItem> vec = items(eKind);    // 20261005 ZJH 这一类的条目
        if (vec.isEmpty()) {                               // 20261005 ZJH 没有就不出这一节
            continue;                                      // 20261005 ZJH 下一类
        }
        // 20261005 ZJH 节标题 + 条数（格式串只用 ASCII 标点：译文由 kindTitle 负责，格式本身不进翻译）
        strText += QStringLiteral("[%1] %2\n").arg(kindTitle(eKind)).arg(vec.size());
        for (const BvImportItem& item : vec) {             // 20261005 ZJH 逐条一行
            if (item.strWhere.isEmpty()) {                 // 20261005 ZJH 没有出处：只写说明
                // 20261031 ZJH 只写说明，前面加缩进与短横
                strText += QStringLiteral("  - %1\n").arg(item.strMessage);
            } else {                                       // 20261005 ZJH 有出处：「出处: 说明」
                // 20261031 ZJH 写成「出处: 说明」
                strText += QStringLiteral("  - %1: %2\n").arg(item.strWhere, item.strMessage);
            }
        }
    }
    return strText;   // 20261005 ZJH 返回整份文本
}

// 20261031 ZJH 生成 JSON 报告：各类条数加全部条目，供界面与用例读取
QJsonObject BvImportReport::toJson() const {
    QJsonObject oCounts;                                      // 20261005 ZJH 各类条数
    for (const BvImportItemKind eKind : kAllKinds) {          // 20261005 ZJH 逐个种类
        oCounts.insert(kindKey(eKind), count(eKind));         // 20261005 ZJH 写条数（0 也写，界面不必判缺键）
    }
    QJsonArray arrItems;                                      // 20261005 ZJH 条目数组
    for (const BvImportItem& item : vecItems) {               // 20261005 ZJH 逐条
        QJsonObject o;                                        // 20261005 ZJH 一条
        o.insert(QStringLiteral("kind"), kindKey(item.eKind));   // 20261005 ZJH 种类键
        o.insert(QStringLiteral("where"), item.strWhere);        // 20261005 ZJH 出处
        o.insert(QStringLiteral("code"), item.strCode);          // 20261005 ZJH 稳定标识
        o.insert(QStringLiteral("message"), item.strMessage);    // 20261005 ZJH 说明
        arrItems.append(o);                                   // 20261005 ZJH 追加
    }
    QJsonObject oReport;                                      // 20261005 ZJH 整份
    oReport.insert(QStringLiteral("counts"), oCounts);        // 20261005 ZJH 条数
    oReport.insert(QStringLiteral("items"), arrItems);        // 20261005 ZJH 条目
    return oReport;   // 20261005 ZJH 返回
}

}  // namespace quartz::align
