#include "FooterText.h"

#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 底栏「已运行」文字：按秒、分、时分、天时分档
QString uptimeText(qint64 nSecs) {
    if (nSecs < 0) nSecs = 0;   // 时钟回拨之类的异常输入：按 0 摆，不写负数
    if (nSecs < 60) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1秒").arg(nSecs);  // 20261031 ZJH 不到一分钟：按秒
    const qint64 nMins = nSecs / 60;  // 20261031 ZJH 折成分钟
    if (nMins < 60) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1分").arg(nMins);  // 20261031 ZJH 不到一小时：按分
    const qint64 nHours = nMins / 60;  // 20261031 ZJH 折成小时
    if (nHours < 24) return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1时%2分").arg(nHours).arg(nMins % 60, 2, 10, QLatin1Char('0'));  // 20261031 ZJH 不到一天：时加两位分
    // 20260925 ZJH 按天之后只到小时：跑了三天的产线，分钟已经没有意义，宽度也要收住
    return QCoreApplication::translate("quartz::ui::FooterText", "已运行 %1天%2时").arg(nHours / 24).arg(nHours % 24, 2, 10, QLatin1Char('0'));
}

// 20261031 ZJH 底栏内存文字：不到 1 GB 按 MB 取整，否则按 GB 两位小数
QString memoryText(quint64 nBytes) {
    if (nBytes == 0) return QCoreApplication::translate("quartz::ui::FooterText", "内存 —");   // 取不到：不写「0 MB」，那读起来像"一点没用"
    constexpr double kMiB = 1024.0 * 1024.0;  // 20261031 ZJH 一 MiB 的字节数
    const double dMiB = static_cast<double>(nBytes) / kMiB;  // 20261031 ZJH 折成 MiB
    if (dMiB < 1024.0) return QCoreApplication::translate("quartz::ui::FooterText", "内存 %1 MB").arg(static_cast<qint64>(dMiB + 0.5));  // 20261031 ZJH 不到 1 GB：四舍五入到整 MB
    return QCoreApplication::translate("quartz::ui::FooterText", "内存 %1 GB").arg(dMiB / 1024.0, 0, 'f', 2);  // 20261031 ZJH 1 GB 以上：两位小数
}

// 20261031 ZJH 相机 chip：全在线显示调用方给的常态文字，一台离线原样说，多台报台数与前两台名字
CameraChip cameraChipOf(const QMap<QString, QString>& mapOffline, const QString& strIdleText) {
    if (mapOffline.isEmpty()) return CameraChip{strIdleText, true};          // 全都在线：说闲话
    if (mapOffline.size() == 1) return CameraChip{mapOffline.first(), false};   // 一台离线：原样说它（带重连次数）
    // 多台：报台数 + 前两台的名字（台数已经在前面说了，名字后面只跟「等」）；每台的详情在统计页签的相机分组里
    const QStringList lstNames = mapOffline.keys();
    // 20261031 ZJH 不超过两台全念，多了念前两台加「等」
    const QString strNames = lstNames.size() <= 2 ? lstNames.join(QCoreApplication::translate("quartz::ui::FooterText", "、"))
                                                  : lstNames.mid(0, 2).join(QCoreApplication::translate("quartz::ui::FooterText", "、")) + QCoreApplication::translate("quartz::ui::FooterText", " 等");
    return CameraChip{QCoreApplication::translate("quartz::ui::FooterText", "%1 台相机离线：%2").arg(lstNames.size()).arg(strNames), false};  // 20261031 ZJH 「N 台相机离线：名字」，红色
}

// 20261031 ZJH 断开时长文字：有小时写 时:分:秒，否则 分:秒
QString downDurationText(qint64 nMs) {
    const qint64 nSecs = nMs < 0 ? 0 : nMs / 1000;  // 20261031 ZJH 毫秒折秒，负数按 0
    const qint64 nH = nSecs / 3600, nM = (nSecs / 60) % 60, nS = nSecs % 60;  // 20261031 ZJH 拆成时、分、秒
    if (nH > 0) return QStringLiteral("%1:%2:%3").arg(nH).arg(nM, 2, 10, QLatin1Char('0')).arg(nS, 2, 10, QLatin1Char('0'));  // 20261031 ZJH 有小时：时:分:秒，分秒补两位
    return QStringLiteral("%1:%2").arg(nM, 2, 10, QLatin1Char('0')).arg(nS, 2, 10, QLatin1Char('0'));  // 20261031 ZJH 不到一小时：分:秒
}

// 20261031 ZJH 停线时的通信 chip：只说已停，悬停列出各路名字
CommChip commChipIdle(const QVector<CommLinkInfo>& vecLinks) {
    CommChip chip;  // 20261031 ZJH 结果，缺省不显示
    if (vecLinks.isEmpty()) return chip;   // 方案里没有通信：照旧藏起来
    QStringList lstNames;                  // 20261031 ZJH 收集各路通道名
    for (const CommLinkInfo& l : vecLinks) lstNames << l.strName;  // 20261031 ZJH 逐路取名字
    chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "通信 已停");  // 20261031 ZJH 「通信 已停」
    chip.nTone = 1;   // 次要色：停着是常态，不是故障
    chip.strTip = QCoreApplication::translate("quartz::ui::FooterText", "工位没在跑，通信通道没开：%1\n启动后这里显示各路连接状态").arg(lstNames.join(QCoreApplication::translate("quartz::ui::FooterText", "、")));  // 20261031 ZJH 悬停说明通道没开，启动后才有状态
    return chip;      // 20261031 ZJH 交回
}

// 20261031 ZJH 运行中的通信 chip：全通、一路断、多路断三种写法，悬停逐路列状态
CommChip commChipOf(const QVector<CommLinkInfo>& vecLinks, const QHash<QString, qint64>& mapDownSinceMs, qint64 nNowMs) {
    CommChip chip;  // 20261031 ZJH 结果，缺省不显示
    if (vecLinks.isEmpty()) return chip;   // 方案里没有通信：这一格藏起来
    QStringList lstDown, lstTip;           // 20261031 ZJH 断开的通道名、悬停的逐行文字
    for (const CommLinkInfo& l : vecLinks) {  // 20261031 ZJH 逐路看连接状态
        // 20261031 ZJH 状态码换成文字：2 已连接、1 连接中、其余离线
        const QString strState = l.nState == 2 ? QCoreApplication::translate("quartz::ui::FooterText", "已连接")
                               : l.nState == 1 ? QCoreApplication::translate("quartz::ui::FooterText", "连接中") : QCoreApplication::translate("quartz::ui::FooterText", "离线");
        QString strLine = QCoreApplication::translate("quartz::ui::FooterText", "%1：%2").arg(l.strName, strState);  // 20261031 ZJH 悬停的一行「名字：状态」
        if (l.nState != 2) {  // 20261031 ZJH 没连上的：记进断开名单，补断了多久与重连次数
            lstDown << l.strName;  // 20261031 ZJH 记进断开名单
            const auto it = mapDownSinceMs.constFind(l.strName);  // 20261031 ZJH 找这一路开始断开的时刻
            if (it != mapDownSinceMs.constEnd()) strLine += QCoreApplication::translate("quartz::ui::FooterText", "，已断 %1").arg(downDurationText(nNowMs - *it));  // 20261031 ZJH 记过时刻：补断了多久
            if (l.nRetry > 0) strLine += QCoreApplication::translate("quartz::ui::FooterText", "，重连第 %1 次").arg(l.nRetry);  // 20261031 ZJH 有重连次数：补第几次
        }
        lstTip << strLine;  // 20261031 ZJH 收进悬停
    }
    chip.strTip = lstTip.join(QLatin1Char('\n'));  // 20261031 ZJH 悬停逐行拼起来
    if (lstDown.isEmpty()) {                       // 20261031 ZJH 全通
        chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "通信 %1/%1").arg(vecLinks.size());   // 全通：次要色，常驻但不抢眼
        chip.nTone = 1;  // 20261031 ZJH 次要色
        return chip;     // 20261031 ZJH 交回
    }
    chip.nTone = 2;      // 20261031 ZJH 有断开：红色
    if (lstDown.size() == 1) {  // 20261031 ZJH 只断一路
        // 一路断：点名 + 断了多久（「PLC1 断开 03:12」）——多久比「断了」本身更要紧，决定要不要停线去查
        const auto it = mapDownSinceMs.constFind(lstDown.first());
        // 20261031 ZJH 记过断开时刻就带时长，否则只说断开
        chip.strText = it != mapDownSinceMs.constEnd()
                           ? QCoreApplication::translate("quartz::ui::FooterText", "%1 断开 %2").arg(lstDown.first(), downDurationText(nNowMs - *it))
                           : QCoreApplication::translate("quartz::ui::FooterText", "%1 断开").arg(lstDown.first());
        return chip;  // 20261031 ZJH 交回
    }
    // 20261031 ZJH 多路断：不超过两路全念，多了念前两路加「等」
    const QString strNames = lstDown.size() <= 2 ? lstDown.join(QCoreApplication::translate("quartz::ui::FooterText", "、"))
                                                 : lstDown.mid(0, 2).join(QCoreApplication::translate("quartz::ui::FooterText", "、")) + QCoreApplication::translate("quartz::ui::FooterText", " 等");
    chip.strText = QCoreApplication::translate("quartz::ui::FooterText", "%1 路通信断开：%2").arg(lstDown.size()).arg(strNames);  // 20261031 ZJH 「N 路通信断开：名字」
    return chip;  // 20261031 ZJH 交回
}

// 20261031 ZJH 跟踪各路通信的断开时刻，断满时限且没报过的返回去报一次
QStringList trackCommLinks(const QVector<CommLinkInfo>& vecLinks, qint64 nNowMs, qint64 nAlarmAfterMs,
                           QHash<QString, qint64>* pDownSince, QSet<QString>* pAlarmed) {
    QStringList lstAlarm;     // 20261031 ZJH 这一次要报警的通道名
    if (!pDownSince || !pAlarmed) return lstAlarm;  // 20261031 ZJH 缺表就无从跟踪
    QSet<QString> setAlive;   // 这一次池里还在的通道
    for (const CommLinkInfo& l : vecLinks) {        // 20261031 ZJH 逐路更新断开时刻
        setAlive.insert(l.strName);                 // 20261031 ZJH 记下这一路还在池里
        if (l.nState == 2) {                 // 20261031 ZJH 连上了：清掉计时与已报标记
            pDownSince->remove(l.strName);   // 通上了：断开计时清零
            pAlarmed->remove(l.strName);     // 下次再断再报
        } else if (!pDownSince->contains(l.strName)) {  // 20261031 ZJH 刚断：记下首次看到断开的时刻
            pDownSince->insert(l.strName, nNowMs);   // 第一次看到它不在「已连接」
        }
    }
    // 换方案之后已经不在的通道：两张表都删
    for (auto it = pDownSince->begin(); it != pDownSince->end();) {
        if (!setAlive.contains(it.key())) it = pDownSince->erase(it);  // 20261031 ZJH 不在池里的通道：从断开表删掉
        else ++it;  // 20261031 ZJH 还在的跳过
    }
    for (auto it = pAlarmed->begin(); it != pAlarmed->end();) {        // 20261031 ZJH 已报表也照样清
        if (!setAlive.contains(*it)) it = pAlarmed->erase(it);         // 20261031 ZJH 不在池里的删掉
        else ++it;  // 20261031 ZJH 还在的跳过
    }
    // 断开满时限、这次还没报过的：报一次
    for (const CommLinkInfo& l : vecLinks) {   // 按池里的顺序报，报警台账里的先后与通道顺序一致
        const auto it = pDownSince->constFind(l.strName);  // 20261031 ZJH 这一路开始断开的时刻
        if (it == pDownSince->constEnd() || nNowMs - *it < nAlarmAfterMs || pAlarmed->contains(l.strName)) continue;  // 20261031 ZJH 没断、没断满时限、或已报过：跳过
        pAlarmed->insert(l.strName);                       // 20261031 ZJH 记作已报，下次不重复
        lstAlarm << l.strName;  // 20261031 ZJH 收进报警名单
    }
    return lstAlarm;            // 20261031 ZJH 这一次新满时限的通道
}

// 20261031 ZJH 底栏「停用 N」chip 文字，没有停用的返回空
QString disabledChipText(int nDisabled) {
    if (nDisabled <= 0) return QString();   // 没有停用的：这一格藏起来
    return QCoreApplication::translate("quartz::ui::FooterText", "停用 %1").arg(nDisabled);  // 20261031 ZJH 「停用 N」
}

}
