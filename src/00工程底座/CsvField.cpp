// 20261109 ZJH CSV 字段转义（见头文件）：函数体原样从 10应用/存储/RecordExport.cpp 搬来，口径不变
#include "CsvField.h"

#include <QRegularExpression>   // 20261021 ZJH HC13-P5：判普通数字（防公式注入）

namespace quartz::foundation {

// 20261031 ZJH 把一格文字转成合法的 CSV 字段：该加引号的加，像公式的前面加单引号
QString csvField(const QString& s) {
    // 20261021 ZJH HC13-P5（设计 R5-1）：防公式注入——以 = + - @ 制表符 回车开头、又不是普通数字的格，Excel / WPS 打开会当公式执行
    //（节点名 / 检查项名 / 配方名都是现场可改的文字，「=HYPERLINK(…)」这类能被带进导出文件）。前面加一个 ' 并加引号：表格软件按文字显示。
    // 负数测量值（-0.05、-1e-3）照常是数字，不加
    static const QRegularExpression s_reNumber(QStringLiteral(R"re(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)re"));   // 20261021 ZJH 普通数字
    bool bFormula = false;   // 20261021 ZJH 像不像公式
    // 20261031 ZJH 非空才看首字符
    if (!s.isEmpty()) {
        const QChar c0 = s.front();   // 20261021 ZJH 首字符
        // 20261031 ZJH 首字符是公式起始符或制表、回车
        const bool bLead = c0 == QLatin1Char('=') || c0 == QLatin1Char('+') || c0 == QLatin1Char('-') || c0 == QLatin1Char('@')
                           || c0 == QLatin1Char('\t') || c0 == QLatin1Char('\r');
        bFormula = bLead && !s_reNumber.match(s).hasMatch();  // 20261031 ZJH 首字符可疑且不是普通数字，才算公式
    }
    // 20261031 ZJH 公式、含逗号、引号、换行或首尾空白的格都要加引号
    const bool bQuote = bFormula || s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"')) || s.contains(QLatin1Char('\n'))
                        || s.contains(QLatin1Char('\r')) || (!s.isEmpty() && (s.front().isSpace() || s.back().isSpace()));
    if (!bQuote) return s;                        // 20261031 ZJH 不需要引号：原样返回
    QString t = s;  // 20261031 ZJH 要改写的副本
    t.replace(QLatin1Char('"'), QStringLiteral("\"\""));  // 20261031 ZJH 格里的双引号按 CSV 规则双写
    if (bFormula) t.prepend(QLatin1Char('\''));   // 20261021 ZJH 公式：前面加 '
    return QLatin1Char('"') + t + QLatin1Char('"');       // 20261031 ZJH 两头加双引号
}

}   // namespace quartz::foundation
