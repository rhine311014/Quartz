#include "FooterText.h"

#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QString uptimeText(qint64 nSecs) {
    if (nSecs < 0) nSecs = 0;   // 时钟回拨之类的异常输入：按 0 摆，不写负数
    if (nSecs < 60) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1秒").arg(nSecs);
    const qint64 nMins = nSecs / 60;
    if (nMins < 60) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1分").arg(nMins);
    const qint64 nHours = nMins / 60;
    if (nHours < 24) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1时%2分").arg(nHours).arg(nMins % 60, 2, 10, QLatin1Char('0'));
    // 20260925 ZJH 按天之后只到小时：跑了三天的产线，分钟已经没有意义，宽度也要收住
    return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1天%2时").arg(nHours / 24).arg(nHours % 24, 2, 10, QLatin1Char('0'));
}

QString memoryText(quint64 nBytes) {
    if (nBytes == 0) return QCoreApplication::translate("quartz::ui::FooterText", "内存 —");   // 取不到：不写「0 MB」，那读起来像"一点没用"
    constexpr double kMiB = 1024.0 * 1024.0;
    const double dMiB = static_cast<double>(nBytes) / kMiB;
    if (dMiB < 1024.0) return QCoreApplication::translate("quartz::ui::FooterText", "内存 %1 MB").arg(static_cast<qint64>(dMiB + 0.5));
    return QCoreApplication::translate("quartz::ui::FooterText", "内存 %1 GB").arg(dMiB / 1024.0, 0, 'f', 2);
}

CameraChip cameraChipOf(const QMap<QString, QString>& mapOffline, const QString& strIdleText) {
    if (mapOffline.isEmpty()) return CameraChip{strIdleText, true};          // 全都在线：说闲话
    if (mapOffline.size() == 1) return CameraChip{mapOffline.first(), false};   // 一台离线：原样说它（带重连次数）
    // 多台：报台数 + 前两台的名字（台数已经在前面说了，名字后面只跟「等」）；每台的详情在统计页签的相机分组里
    const QStringList lstNames = mapOffline.keys();
    const QString strNames = lstNames.size() <= 2 ? lstNames.join(QCoreApplication::translate("quartz::ui::FooterText", "、"))
                                                  : lstNames.mid(0, 2).join(QCoreApplication::translate("quartz::ui::FooterText", "、")) + QCoreApplication::translate("quartz::ui::FooterText", " 等");
    return CameraChip{QCoreApplication::translate("quartz::ui::FooterText", "%1 台相机离线：%2").arg(lstNames.size()).arg(strNames), false};
}

QString downDurationText(qint64 nMs) {
    const qint64 nSecs = nMs < 0 ? 0 : nMs / 1000;
    const qint64 nH = nSecs / 3600, nM = (nSecs / 60) % 60, nS = nSecs % 60;
    if (nH > 0) return QStringLiteral("%1:%2:%3").arg(nH).arg(nM, 2, 10, QLatin1Char('0')).arg(nS, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(nM, 2, 10, QLatin1Char('0')).arg(nS, 2, 10, QLatin1Char('0'));
}

CommChip commChipIdle(const QVector<CommLinkInfo>& vecLinks) {
    CommChip chip;
    if (vecLinks.isEmpty()) return chip;   // 方案里没有通信：照旧藏起来
    QStringList lstNames;
    for (const CommLinkInfo& l : vecLinks) lstNames << l.strName;
    chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "通信 已停");
    chip.nTone = 1;   // 次要色：停着是常态，不是故障
    chip.strTip = QCoreApplication::translate("quartz::ui::FooterText", "工位没在跑，通信通道没开：%1\n启动后这里显示各路连接状态").arg(lstNames.join(QCoreApplication::translate("quartz::ui::FooterText", "、")));
    return chip;
}

CommChip commChipOf(const QVector<CommLinkInfo>& vecLinks, const QHash<QString, qint64>& mapDownSinceMs, qint64 nNowMs) {
    CommChip chip;
    if (vecLinks.isEmpty()) return chip;   // 方案里没有通信：这一格藏起来
    QStringList lstDown, lstTip;
    for (const CommLinkInfo& l : vecLinks) {
        const QString strState = l.nState == 2 ? QCoreApplication::translate("quartz::ui::FooterText", "已连接")
                               : l.nState == 1 ? QCoreApplication::translate("quartz::ui::FooterText", "连接中") : QCoreApplication::translate("quartz::ui::FooterText", "离线");
        QString strLine = QCoreApplication::translate("quartz::ui::FooterText", "%1：%2").arg(l.strName, strState);
        if (l.nState != 2) {
            lstDown << l.strName;
            const auto it = mapDownSinceMs.constFind(l.strName);
            if (it != mapDownSinceMs.constEnd()) strLine += QCoreApplication::translate("quartz::ui::FooterText", "，已断 %1").arg(downDurationText(nNowMs - *it));
            if (l.nRetry > 0) strLine += QCoreApplication::translate("quartz::ui::FooterText", "，重连第 %1 次").arg(l.nRetry);
        }
        lstTip << strLine;
    }
    chip.strTip = lstTip.join(QLatin1Char('\n'));
    if (lstDown.isEmpty()) {
        chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "通信 %1/%1").arg(vecLinks.size());   // 全通：次要色，常驻但不抢眼
        chip.nTone = 1;
        return chip;
    }
    chip.nTone = 2;
    if (lstDown.size() == 1) {
        // 一路断：点名 + 断了多久（「PLC1 断开 03:12」）——多久比「断了」本身更要紧，决定要不要停线去查
        const auto it = mapDownSinceMs.constFind(lstDown.first());
        chip.strText = it != mapDownSinceMs.constEnd()
                           ? QCoreApplication::translate("quartz::ui::FooterText", "%1 断开 %2").arg(lstDown.first(), downDurationText(nNowMs - *it))
                           : QCoreApplication::translate("quartz::ui::FooterText", "%1 断开").arg(lstDown.first());
        return chip;
    }
    const QString strNames = lstDown.size() <= 2 ? lstDown.join(QCoreApplication::translate("quartz::ui::FooterText", "、"))
                                                 : lstDown.mid(0, 2).join(QCoreApplication::translate("quartz::ui::FooterText", "、")) + QCoreApplication::translate("quartz::ui::FooterText", " 等");
    chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "%1 路通信断开：%2").arg(lstDown.size()).arg(strNames);
    return chip;
}

QStringList trackCommLinks(const QVector<CommLinkInfo>& vecLinks, qint64 nNowMs, qint64 nAlarmAfterMs,
                           QHash<QString, qint64>* pDownSince, QSet<QString>* pAlarmed) {
    QStringList lstAlarm;
    if (!pDownSince || !pAlarmed) return lstAlarm;
    QSet<QString> setAlive;   // 这一次池里还在的通道
    for (const CommLinkInfo& l : vecLinks) {
        setAlive.insert(l.strName);
        if (l.nState == 2) {
            pDownSince->remove(l.strName);   // 通上了：断开计时清零
            pAlarmed->remove(l.strName);     // 下次再断再报
        } else if (!pDownSince->contains(l.strName)) {
            pDownSince->insert(l.strName, nNowMs);   // 第一次看到它不在「已连接」
        }
    }
    // 换方案之后已经不在的通道：两张表都删
    for (auto it = pDownSince->begin(); it != pDownSince->end();) {
        if (!setAlive.contains(it.key())) it = pDownSince->erase(it);
        else ++it;
    }
    for (auto it = pAlarmed->begin(); it != pAlarmed->end();) {
        if (!setAlive.contains(*it)) it = pAlarmed->erase(it);
        else ++it;
    }
    // 断开满时限、这次还没报过的：报一次
    for (const CommLinkInfo& l : vecLinks) {   // 按池里的顺序报，报警台账里的先后与通道顺序一致
        const auto it = pDownSince->constFind(l.strName);
        if (it == pDownSince->constEnd() || nNowMs - *it < nAlarmAfterMs || pAlarmed->contains(l.strName)) continue;
        pAlarmed->insert(l.strName);
        lstAlarm << l.strName;
    }
    return lstAlarm;
}

QString disabledChipText(int nDisabled) {
    if (nDisabled <= 0) return QString();   // 没有停用的：这一格藏起来
    return QCoreApplication::translate("quartz::ui::FooterText", "停用 %1").arg(nDisabled);
}

}
