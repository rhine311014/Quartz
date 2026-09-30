#include "PersistFooter.h"
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

constexpr qint64 kRepeatMs = 600000;   // 20260927 ZJH 计数类报警同一类 10 分钟内只报一次

bool dueAgain(qint64 nLastMs, qint64 nNowMs) { return nLastMs < 0 || nNowMs - nLastMs >= kRepeatMs; }

}

QString storageBytesText(qint64 nBytes) {
    if (nBytes < 0) return QStringLiteral("—");
    const double d = static_cast<double>(nBytes);
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    if (d >= 1024.0 * kGiB) return QStringLiteral("%1 TB").arg(d / (1024.0 * kGiB), 0, 'f', 1);
    if (d >= 10.0 * kGiB) return QStringLiteral("%1 GB").arg(qRound64(d / kGiB));
    if (d >= kGiB) return QStringLiteral("%1 GB").arg(d / kGiB, 0, 'f', 1);
    constexpr double kMiB = 1024.0 * 1024.0;
    if (d >= 10.0 * kMiB) return QStringLiteral("%1 MB").arg(qRound64(d / kMiB));
    // 20260927 ZJH 截图复核：刚装好时记录库只有几十 KB，原先一律按整 MB 写成「0 MB」，看着像库是空的 / 没在写
    if (d >= kMiB) return QStringLiteral("%1 MB").arg(d / kMiB, 0, 'f', 1);
    return QStringLiteral("%1 KB").arg(qRound64(d / 1024.0));
}

PersistChip persistChipOf(const vision::PersistStatus& st) {
    PersistChip c;
    if (!st.bEnabled) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图 关");
        c.nTone = 1;
        c.strTip = QCoreApplication::translate("quartz::ui::PersistFooter", "落盘总开关关着：不写库、不存图（系统设置 → 存储与存图）");
        return c;
    }
    if (!st.bActive) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "不落盘");
        c.nTone = 3;
        c.strTip = st.strInactiveWhy.isEmpty() ? QCoreApplication::translate("quartz::ui::PersistFooter", "落盘出口没有起来") : st.strInactiveWhy;
        return c;
    }
    // ---- 明细（悬停）----
    QStringList lstTip;
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "数据根：%1").arg(st.strDataRoot);
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "存图：%1").arg(st.strImageMode);
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "图占用 %1%2（其中回放 %3）；数据盘剩余 %4")
                  .arg(storageBytesText(st.nUsedBytes),
                       st.nMaxBytes > 0 ? QCoreApplication::translate("quartz::ui::PersistFooter", " / 上限 %1").arg(storageBytesText(st.nMaxBytes)) : QString(),
                       storageBytesText(st.nReplayBytes), storageBytesText(st.nFreeBytes));
    if (!st.strToday.isEmpty()) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "今天（%1）：%2 行记录、%3 张图").arg(st.strToday).arg(st.nTodayRows).arg(st.nTodayImages);
    if (st.nImagesRejected + st.nImagesGated > 0) {
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "没存成：被拒 %1 张（写图跟不上或在途满）、停存 %2 张（闸门关着）")
                      .arg(st.nImagesRejected).arg(st.nImagesGated);
    }
    if (st.nImagesFailed > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "写失败 %1 张：%2").arg(st.nImagesFailed).arg(st.strLastImageError);
    if (st.bRecords) {
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "记录库 %1%2").arg(storageBytesText(st.nDbBytes), st.bDbOpen ? QString() : QCoreApplication::translate("quartz::ui::PersistFooter", "（没打开）"));
        if (st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected > 0) {
            lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "没落库：失败 %1 行、提交丢失 %2 行、被拒 %3 行：%4")
                          .arg(st.nRowsFailed).arg(st.nRowsCommitLost).arg(st.nRowsRejected).arg(st.strDbError);
        }
    } else {
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "写库关着");
    }
    if (!st.bOkGateOpen || !st.bNgGateOpen) {
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "闸门：OK %1 / NG %2（%3）")
                      .arg(st.bOkGateOpen ? QCoreApplication::translate("quartz::ui::PersistFooter", "开") : QCoreApplication::translate("quartz::ui::PersistFooter", "关"),
                           st.bNgGateOpen ? QCoreApplication::translate("quartz::ui::PersistFooter", "开") : QCoreApplication::translate("quartz::ui::PersistFooter", "关"), st.strGateWhy);
    }
    if (!st.strLastCleanup.isEmpty()) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "最近清理：%1").arg(st.strLastCleanup);
    if (st.nNgDeletedForCapacity > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "按容量删掉过 %1 张 NG 图（配额不够）").arg(st.nNgDeletedForCapacity);
    if (st.nStuckFiles > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "清理时 %1 个文件删不掉（被占用？）").arg(st.nStuckFiles);
    if (st.bRetentionPaused) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "按天清理已暂停：%1（系统设置 → 存储与存图里确认日期后恢复）").arg(st.strRetentionPauseWhy);
    if (!st.bConfigTrusted) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "存储配置有误：清理只关闸、不删（见日志）");
    if (st.bRootChangePending) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "数据根目录已改，重启后生效");
    c.strTip = lstTip.join(QLatin1Char('\n'));

    // ---- 一句话（按优先级）----
    const quint64 nLost = st.nImagesRejected + st.nImagesGated;
    const quint64 nRowsBad = st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected;
    if (st.bRecords && !st.bDbOpen) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "写库失败");
        c.nTone = 3;
    } else if (!st.bNgGateOpen) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图已停：%1").arg(st.strGateWhy);
        c.nTone = 3;
    } else if (!st.bOkGateOpen) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "OK 图已停：%1").arg(st.strGateWhy);
        c.nTone = 2;
    } else if (st.bRetentionPaused) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "清理已暂停");
        c.nTone = 2;
    } else if (nLost > 0) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图被拒 %1").arg(nLost);
        c.nTone = 2;
    } else if (st.nImagesFailed > 0) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图失败 %1").arg(st.nImagesFailed);
        c.nTone = 2;
    } else if (nRowsBad > 0) {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "写库丢过 %1 行").arg(nRowsBad);
        c.nTone = 2;
    } else {
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图 %1").arg(st.strImageMode);
        if (st.nFreeBytes >= 0) c.strText += QCoreApplication::translate("quartz::ui::PersistFooter", " · 余 %1").arg(storageBytesText(st.nFreeBytes));
        c.nTone = 1;
    }
    return c;
}

QVector<PersistAlarm> trackPersistAlarms(const vision::PersistStatus& st, qint64 nNowMs, PersistAlarmState* p) {
    QVector<PersistAlarm> out;
    const quint64 nRejected = st.nImagesRejected + st.nImagesGated;
    const quint64 nRowsBad = st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected;
    if (!p->bInit) {
        // 20260927 ZJH 头一秒：把现状记下作为基线；只有「总开关开着却没起来」这一条当场报（开机就该知道本班不落盘）
        p->bInit = true;
        if (st.bEnabled && !st.bActive) {
            out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "本机不落盘：%1").arg(st.strInactiveWhy)});
        }
        p->nRejected = nRejected;
        p->nFailed = st.nImagesFailed;
        p->nRowsBad = nRowsBad;
        p->nNgDeleted = st.nNgDeletedForCapacity;
        p->nStuck = st.nStuckFiles;
        p->bActive = st.bActive;
        p->bOkGate = st.bOkGateOpen;
        p->bNgGate = st.bNgGateOpen;
        p->bPaused = st.bRetentionPaused;
        p->bDbOpen = !st.bRecords || st.bDbOpen;
        return out;
    }
    if (!st.bEnabled || !st.bActive) {
        // 20260927 ZJH 关着 / 没起来：别的都不用报了（格子里写着），只在「起着 → 停了」那一下报
        if (p->bActive && st.bEnabled && !st.bActive) {
            out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "本机不落盘：%1").arg(st.strInactiveWhy)});
        }
        p->bActive = st.bActive;
        return out;
    }
    p->bActive = true;
    // ---- 状态类：好 → 坏 那一下 ----
    if (p->bNgGate && !st.bNgGateOpen) {
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "存图已停（%1）：NG 图也不再存").arg(st.strGateWhy)});
    } else if (p->bOkGate && !st.bOkGateOpen && st.bNgGateOpen) {
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "OK 图已停存（%1），NG 图还在存").arg(st.strGateWhy)});
    }
    p->bOkGate = st.bOkGateOpen;
    p->bNgGate = st.bNgGateOpen;
    if (!p->bPaused && st.bRetentionPaused) {
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "按天清理已暂停：系统日期可疑，确认无误后在存储设置里恢复")});
    }
    p->bPaused = st.bRetentionPaused;
    const bool bDbOk = !st.bRecords || st.bDbOpen;
    if (p->bDbOpen && !bDbOk) {
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "写库"), QCoreApplication::translate("quartz::ui::PersistFooter", "记录库打不开：本班的检测记录没有落库")});
    }
    p->bDbOpen = bDbOk;
    // ---- 计数类：多了、且同一类 10 分钟内没报过 ----
    if (nRejected > p->nRejected && dueAgain(p->nLastRejectMs, nNowMs)) {
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "有图没存成：写图跟不上、在途满或闸门关着（张数见底栏「存图」格）")});
        p->nLastRejectMs = nNowMs;
    }
    p->nRejected = nRejected;
    if (st.nImagesFailed > p->nFailed && dueAgain(p->nLastFailMs, nNowMs)) {
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "有图写盘失败（原因见底栏「存图」格的提示与日志）")});
        p->nLastFailMs = nNowMs;
    }
    p->nFailed = st.nImagesFailed;
    if (nRowsBad > p->nRowsBad && dueAgain(p->nLastRowsMs, nNowMs)) {
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "写库"), QCoreApplication::translate("quartz::ui::PersistFooter", "有检测记录没落库（原因见底栏「存图」格的提示与日志）")});
        p->nLastRowsMs = nNowMs;
    }
    p->nRowsBad = nRowsBad;
    if (st.nNgDeletedForCapacity > p->nNgDeleted && dueAgain(p->nLastNgDeletedMs, nNowMs)) {
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "配额不够，按容量删了 NG 图：调大配额或把数据根换到大盘")});
        p->nLastNgDeletedMs = nNowMs;
    }
    p->nNgDeleted = st.nNgDeletedForCapacity;
    if (st.nStuckFiles > p->nStuck && dueAgain(p->nLastStuckMs, nNowMs)) {
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "清理时有图删不掉（被看图软件或杀毒占用？），稍后自动再试")});
        p->nLastStuckMs = nNowMs;
    }
    p->nStuck = st.nStuckFiles;
    return out;
}

}
