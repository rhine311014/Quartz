// 20261026 ZJH P2-e1 单机整线条的那一句（见头文件）
#include "LineVerdictText.h"

#include <QCoreApplication>   // 20261026 ZJH 文案翻译
#include <QStringList>

namespace quartz::ui {

QString lineVerdictBarText(const vision::LineVerdict& v, quint64 nPass, quint64 nTotal) {
    // 20261026 ZJH 这一件叫什么：按件号写件号、按计数写第几件
    const QString strWhich = v.bByCount ? QCoreApplication::translate("quartz::ui::LineVerdictText", "第 %1 件").arg(v.nCount)
                                        : QCoreApplication::translate("quartz::ui::LineVerdictText", "件号 %1").arg(v.nPartNo);
    QString strResult;   // 20261026 ZJH 结论（NG 带原因）
    if (v.bOk) {
        strResult = QStringLiteral("OK");   // i18n: skip（判定字）
    } else {
        QStringList lstWhy;   // 20261026 ZJH NG 的原因
        if (!v.lstNotOk.isEmpty()) lstWhy << QCoreApplication::translate("quartz::ui::LineVerdictText", "%1 NG").arg(v.lstNotOk.join(QCoreApplication::translate("quartz::ui::LineVerdictText", "、")));
        if (!v.lstMissing.isEmpty()) lstWhy << QCoreApplication::translate("quartz::ui::LineVerdictText", "缺 %1").arg(v.lstMissing.join(QCoreApplication::translate("quartz::ui::LineVerdictText", "、")));
        strResult = QCoreApplication::translate("quartz::ui::LineVerdictText", "NG：%1").arg(lstWhy.join(QCoreApplication::translate("quartz::ui::LineVerdictText", "；")));
    }
    const QString strHow = v.bByCount ? QCoreApplication::translate("quartz::ui::LineVerdictText", "按计数")   // 20261026 ZJH 靠不靠得住要看得出
                                      : QCoreApplication::translate("quartz::ui::LineVerdictText", "按件号");
    // 20261026 ZJH 评审 M3：一次多参（分开 .arg 时工位名里恰好有「%4」会被后一次吃掉）
    return QCoreApplication::translate("quartz::ui::LineVerdictText", "整线 %1 %2 · %3 · 通过 %4 / 共 %5")
        .arg(strWhich, strResult, strHow, QString::number(nPass), QString::number(nTotal));   // 20261026 ZJH 交回
}

}   // namespace quartz::ui
