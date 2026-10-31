#include "PersistFooter.h"
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

constexpr qint64 kRepeatMs = 600000;   // 20260927 ZJH 计数类报警同一类 10 分钟内只报一次

bool dueAgain(qint64 nLastMs, qint64 nNowMs) { return nLastMs < 0 || nNowMs - nLastMs >= kRepeatMs; }  // 20261031 ZJH 从没报过，或离上次已满 10 分钟：可以再报

}

// 20261031 ZJH 字节数写成人看的「GB / MB / TB」，负数写「—」
QString storageBytesText(qint64 nBytes) {
    if (nBytes < 0) return QStringLiteral("—");  // 20261031 ZJH 未知（-1）写横线
    const double d = static_cast<double>(nBytes);  // 20261031 ZJH 换成浮点好按档位除
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;  // 20261031 ZJH 1 GB 的字节数
    if (d >= 1024.0 * kGiB) return QStringLiteral("%1 TB").arg(d / (1024.0 * kGiB), 0, 'f', 1);  // 20261031 ZJH 1 TB 以上：一位小数的 TB
    if (d >= 10.0 * kGiB) return QStringLiteral("%1 GB").arg(qRound64(d / kGiB));                // 20261031 ZJH 10 GB 以上：整数 GB
    if (d >= kGiB) return QStringLiteral("%1 GB").arg(d / kGiB, 0, 'f', 1);                      // 20261031 ZJH 1 到 10 GB：一位小数的 GB
    constexpr double kMiB = 1024.0 * 1024.0;  // 20261031 ZJH 1 MB 的字节数
    if (d >= 10.0 * kMiB) return QStringLiteral("%1 MB").arg(qRound64(d / kMiB));                // 20261031 ZJH 10 MB 以上：整数 MB
    // 20260927 ZJH 截图复核：刚装好时记录库只有几十 KB，原先一律按整 MB 写成「0 MB」，看着像库是空的 / 没在写
    if (d >= kMiB) return QStringLiteral("%1 MB").arg(d / kMiB, 0, 'f', 1);
    return QStringLiteral("%1 KB").arg(qRound64(d / 1024.0));  // 20261031 ZJH 不到 1 MB：整数 KB
}

// 20261031 ZJH 按落盘状态拼底栏「存图」格：一句话、色调与悬停明细
PersistChip persistChipOf(const vision::PersistStatus& st) {
    PersistChip c;  // 20261031 ZJH 要交回的格子
    if (!st.bEnabled) {  // 20261031 ZJH 总开关关着：次要色写「存图 关」
        // 20261031 ZJH 格子写「存图 关」
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图 关");
        c.nTone = 1;     // 20261031 ZJH 关是用户选的，不算出事
        // 20261031 ZJH 悬停说明总开关在哪里开
        c.strTip = QCoreApplication::translate("quartz::ui::PersistFooter", "落盘总开关关着：不写库、不存图（系统设置 → 存储与存图）");
        return c;        // 20261031 ZJH 别的都不用看了，直接交回
    }
    if (!st.bActive) {   // 20261031 ZJH 开着却没起来：红色「不落盘」
        // 20261031 ZJH 格子写「不落盘」
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "不落盘");
        c.nTone = 3;     // 20261031 ZJH 红：本班的图与记录都没落盘
        // 20261031 ZJH 悬停写出口没起来的原因，没给原因用通用一句
        c.strTip = st.strInactiveWhy.isEmpty() ? QCoreApplication::translate("quartz::ui::PersistFooter", "落盘出口没有起来") : st.strInactiveWhy;
        return c;        // 20261031 ZJH 交回，不再列明细
    }
    // ---- 明细（悬停）----
    QStringList lstTip;
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "数据根：%1").arg(st.strDataRoot);  // 20261031 ZJH 第一行：数据根目录
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "存图：%1").arg(st.strImageMode);  // 20261031 ZJH 存图策略一句话
    lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "图占用 %1%2（其中回放 %3）；数据盘剩余 %4")   // 20261031 ZJH 图占用、上限（有才写）、回放占用、盘剩余
                  .arg(storageBytesText(st.nUsedBytes),
                       st.nMaxBytes > 0 ? QCoreApplication::translate("quartz::ui::PersistFooter", " / 上限 %1").arg(storageBytesText(st.nMaxBytes)) : QString(),
                       storageBytesText(st.nReplayBytes), storageBytesText(st.nFreeBytes));
    if (!st.strToday.isEmpty()) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "今天（%1）：%2 行记录、%3 张图").arg(st.strToday).arg(st.nTodayRows).arg(st.nTodayImages);  // 20261031 ZJH 有今天的计数：写今天几行记录、几张图
    if (st.nImagesRejected + st.nImagesGated > 0) {  // 20261031 ZJH 有没存成的：被拒与闸门停存分开写
        // 20261031 ZJH 张数分两种原因写
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "没存成：被拒 %1 张（写图跟不上或在途满）、停存 %2 张（闸门关着）")
                      .arg(st.nImagesRejected).arg(st.nImagesGated);
    }
    if (st.nImagesFailed > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "写失败 %1 张：%2").arg(st.nImagesFailed).arg(st.strLastImageError);  // 20261031 ZJH 有写失败的：张数与最后一次的原因
    if (st.bRecords) {  // 20261031 ZJH 写库开着：写库大小，没打开要注明
        // 20261031 ZJH 写库大小，库没打开时补一句「没打开」
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "记录库 %1%2").arg(storageBytesText(st.nDbBytes), st.bDbOpen ? QString() : QCoreApplication::translate("quartz::ui::PersistFooter", "（没打开）"));
        if (st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected > 0) {  // 20261031 ZJH 有没落库的行：按三种原因分开写
            // 20261031 ZJH 失败、提交丢失、被拒三种行数与最后的库错误
            lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "没落库：失败 %1 行、提交丢失 %2 行、被拒 %3 行：%4")
                          .arg(st.nRowsFailed).arg(st.nRowsCommitLost).arg(st.nRowsRejected).arg(st.strDbError);
        }
    } else {  // 20261031 ZJH 写库关着：明细里说一句
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "写库关着");  // 20261031 ZJH 只写一句写库关着
    }
    if (!st.bOkGateOpen || !st.bNgGateOpen) {  // 20261031 ZJH 有闸门关着：写两道闸门的开关与原因
        // 20261031 ZJH 两道闸门各写开或关，括号里写原因
        lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "闸门：OK %1 / NG %2（%3）")
                      .arg(st.bOkGateOpen ? QCoreApplication::translate("quartz::ui::PersistFooter", "开") : QCoreApplication::translate("quartz::ui::PersistFooter", "关"),
                           st.bNgGateOpen ? QCoreApplication::translate("quartz::ui::PersistFooter", "开") : QCoreApplication::translate("quartz::ui::PersistFooter", "关"), st.strGateWhy);
    }
    if (!st.strLastCleanup.isEmpty()) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "最近清理：%1").arg(st.strLastCleanup);  // 20261031 ZJH 有最近一次清理的说明就写上
    if (st.nNgDeletedForCapacity > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "按容量删掉过 %1 张 NG 图（配额不够）").arg(st.nNgDeletedForCapacity);  // 20261031 ZJH 按容量删过 NG 图：写张数
    if (st.nStuckFiles > 0) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "清理时 %1 个文件删不掉（被占用？）").arg(st.nStuckFiles);   // 20261031 ZJH 有删不掉的文件：写个数
    if (st.bRetentionPaused) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "按天清理已暂停：%1（系统设置 → 存储与存图里确认日期后恢复）").arg(st.strRetentionPauseWhy);  // 20261031 ZJH 按天清理暂停了：写原因与怎么恢复
    if (!st.bConfigTrusted) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "存储配置有误：清理只关闸、不删（见日志）");                      // 20261031 ZJH 配置读坏或有警告：清理只关闸不删
    if (st.bRootChangePending) lstTip << QCoreApplication::translate("quartz::ui::PersistFooter", "数据根目录已改，重启后生效");  // 20261031 ZJH 数据根改了还没重启
    c.strTip = lstTip.join(QLatin1Char('\n'));  // 20261031 ZJH 明细一项一行

    // ---- 一句话（按优先级）----
    const quint64 nLost = st.nImagesRejected + st.nImagesGated;  // 20261031 ZJH 没存成的张数：被拒加停存
    const quint64 nRowsBad = st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected;  // 20261031 ZJH 没落库的行数：失败、提交丢失、被拒合计
    if (st.bRecords && !st.bDbOpen) {  // 20261031 ZJH 写库开着却打不开：红
        // 20261031 ZJH 格子写「写库失败」
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "写库失败");
        c.nTone = 3;                   // 20261031 ZJH 红
    } else if (!st.bNgGateOpen) {      // 20261031 ZJH NG 闸门也关了：红（NG 图都不存）
        // 20261031 ZJH 格子写「存图已停」加原因
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图已停：%1").arg(st.strGateWhy);
        c.nTone = 3;                   // 20261031 ZJH 红
    } else if (!st.bOkGateOpen) {  // 20261031 ZJH 只关了 OK 闸门：琥珀
        // 20261031 ZJH 格子写「OK 图已停」加原因
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "OK 图已停：%1").arg(st.strGateWhy);
        c.nTone = 2;                   // 20261031 ZJH 琥珀
    } else if (st.bRetentionPaused) {  // 20261031 ZJH 按天清理暂停：琥珀
        // 20261031 ZJH 格子写「清理已暂停」
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "清理已暂停");
        c.nTone = 2;                   // 20261031 ZJH 琥珀
    } else if (nLost > 0) {  // 20261031 ZJH 有没存成的图：琥珀
        // 20261031 ZJH 格子写被拒张数
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图被拒 %1").arg(nLost);
        c.nTone = 2;                   // 20261031 ZJH 琥珀
    } else if (st.nImagesFailed > 0) {  // 20261031 ZJH 有写失败的图：琥珀
        // 20261031 ZJH 格子写失败张数
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图失败 %1").arg(st.nImagesFailed);
        c.nTone = 2;                   // 20261031 ZJH 琥珀
    } else if (nRowsBad > 0) {  // 20261031 ZJH 有没落库的行：琥珀
        // 20261031 ZJH 格子写丢过的行数
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "写库丢过 %1 行").arg(nRowsBad);
        c.nTone = 2;                   // 20261031 ZJH 琥珀
    } else {  // 20261031 ZJH 一切正常：次要色写策略
        c.strText = QCoreApplication::translate("quartz::ui::PersistFooter", "存图 %1").arg(st.strImageMode);  // 20261031 ZJH 写「存图」加策略
        if (st.nFreeBytes >= 0) c.strText += QCoreApplication::translate("quartz::ui::PersistFooter", " · 余 %1").arg(storageBytesText(st.nFreeBytes));  // 20261031 ZJH 盘剩余已知就补上「余多少」
        c.nTone = 1;  // 20261031 ZJH 次要色
    }
    return c;  // 20261031 ZJH 交回格子
}

// 20261031 ZJH 每秒调一次：对比上一秒的记账，返回这一秒该报的存图报警
QVector<PersistAlarm> trackPersistAlarms(const vision::PersistStatus& st, qint64 nNowMs, PersistAlarmState* p) {
    QVector<PersistAlarm> out;  // 20261031 ZJH 这一秒要报的
    const quint64 nRejected = st.nImagesRejected + st.nImagesGated;  // 20261031 ZJH 没存成的张数：被拒加停存
    const quint64 nRowsBad = st.nRowsFailed + st.nRowsCommitLost + st.nRowsRejected;  // 20261031 ZJH 没落库的行数合计
    if (!p->bInit) {            // 20261031 ZJH 还没记基线：这一秒只记现状
        // 20260927 ZJH 头一秒：把现状记下作为基线；只有「总开关开着却没起来」这一条当场报（开机就该知道本班不落盘）
        p->bInit = true;
        if (st.bEnabled && !st.bActive) {  // 20261031 ZJH 开着却没起来：开机当场报
            // 20261031 ZJH 报错：本机不落盘，带原因
            out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "本机不落盘：%1").arg(st.strInactiveWhy)});
        }
        p->nRejected = nRejected;          // 20261031 ZJH 记下各项计数作为基线
        p->nFailed = st.nImagesFailed;     // 20261031 ZJH 基线：写失败张数
        p->nRowsBad = nRowsBad;            // 20261031 ZJH 基线：没落库行数
        p->nNgDeleted = st.nNgDeletedForCapacity;  // 20261031 ZJH 基线：按容量删掉的 NG 图
        p->nStuck = st.nStuckFiles;                // 20261031 ZJH 基线：删不掉的文件数
        p->bActive = st.bActive;                   // 20261031 ZJH 基线：出口在不在工作
        p->bOkGate = st.bOkGateOpen;               // 20261031 ZJH 基线：OK 闸门
        p->bNgGate = st.bNgGateOpen;               // 20261031 ZJH 基线：NG 闸门
        p->bPaused = st.bRetentionPaused;          // 20261031 ZJH 基线：按天清理暂停
        p->bDbOpen = !st.bRecords || st.bDbOpen;   // 20261031 ZJH 基线：写库正常（写库关着也算正常）
        return out;  // 20261031 ZJH 头一秒报的（至多一条）
    }
    if (!st.bEnabled || !st.bActive) {             // 20261031 ZJH 关着或没起来
        // 20260927 ZJH 关着 / 没起来：别的都不用报了（格子里写着），只在「起着 → 停了」那一下报
        if (p->bActive && st.bEnabled && !st.bActive) {
            // 20261031 ZJH 报错：本机不落盘，带原因
            out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "本机不落盘：%1").arg(st.strInactiveWhy)});
        }
        p->bActive = st.bActive;  // 20261031 ZJH 记下这一秒出口的状态
        return out;               // 20261031 ZJH 其余都不报
    }
    p->bActive = true;            // 20261031 ZJH 走到这里出口在工作
    // ---- 状态类：好 → 坏 那一下 ----
    if (p->bNgGate && !st.bNgGateOpen) {  // 20261031 ZJH NG 闸门刚关：报错
        // 20261031 ZJH 报错：NG 图也不再存，带闸门原因
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "存图已停（%1）：NG 图也不再存").arg(st.strGateWhy)});
    } else if (p->bOkGate && !st.bOkGateOpen && st.bNgGateOpen) {  // 20261031 ZJH 只有 OK 闸门刚关：报警告
        // 20261031 ZJH 报警告：OK 图停存、NG 图还在存
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "OK 图已停存（%1），NG 图还在存").arg(st.strGateWhy)});
    }
    p->bOkGate = st.bOkGateOpen;  // 20261031 ZJH 记下这一秒的 OK 闸门
    p->bNgGate = st.bNgGateOpen;  // 20261031 ZJH 记下这一秒的 NG 闸门
    if (!p->bPaused && st.bRetentionPaused) {  // 20261031 ZJH 按天清理刚暂停：报警告
        // 20261031 ZJH 报警告：按天清理暂停
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "按天清理已暂停：系统日期可疑，确认无误后在存储设置里恢复")});
    }
    p->bPaused = st.bRetentionPaused;          // 20261031 ZJH 记下这一秒的暂停状态
    const bool bDbOk = !st.bRecords || st.bDbOpen;  // 20261031 ZJH 写库关着或库开着都算正常
    if (p->bDbOpen && !bDbOk) {                     // 20261031 ZJH 写库刚坏：报错
        // 20261031 ZJH 报错：记录库打不开
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "写库"), QCoreApplication::translate("quartz::ui::PersistFooter", "记录库打不开：本班的检测记录没有落库")});
    }
    p->bDbOpen = bDbOk;  // 20261031 ZJH 记下这一秒的写库状态
    // ---- 计数类：多了、且同一类 10 分钟内没报过 ----
    if (nRejected > p->nRejected && dueAgain(p->nLastRejectMs, nNowMs)) {  // 20261031 ZJH 没存成的张数涨了且该报了
        // 20261031 ZJH 报警告：有图没存成（固定文案，张数在格子里）
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "有图没存成：写图跟不上、在途满或闸门关着（张数见底栏「存图」格）")});
        p->nLastRejectMs = nNowMs;  // 20261031 ZJH 记下这一类报的时刻
    }
    p->nRejected = nRejected;       // 20261031 ZJH 更新没存成的基线
    if (st.nImagesFailed > p->nFailed && dueAgain(p->nLastFailMs, nNowMs)) {  // 20261031 ZJH 写失败涨了且该报了：报错
        // 20261031 ZJH 报错：有图写盘失败
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "存图"), QCoreApplication::translate("quartz::ui::PersistFooter", "有图写盘失败（原因见底栏「存图」格的提示与日志）")});
        p->nLastFailMs = nNowMs;    // 20261031 ZJH 记下这一类报的时刻
    }
    p->nFailed = st.nImagesFailed;  // 20261031 ZJH 更新写失败的基线
    if (nRowsBad > p->nRowsBad && dueAgain(p->nLastRowsMs, nNowMs)) {  // 20261031 ZJH 没落库的行涨了且该报了：报错
        // 20261031 ZJH 报错：有检测记录没落库
        out.push_back({true, QCoreApplication::translate("quartz::ui::PersistFooter", "写库"), QCoreApplication::translate("quartz::ui::PersistFooter", "有检测记录没落库（原因见底栏「存图」格的提示与日志）")});
        p->nLastRowsMs = nNowMs;    // 20261031 ZJH 记下这一类报的时刻
    }
    p->nRowsBad = nRowsBad;         // 20261031 ZJH 更新没落库的基线
    if (st.nNgDeletedForCapacity > p->nNgDeleted && dueAgain(p->nLastNgDeletedMs, nNowMs)) {  // 20261031 ZJH 按容量删的 NG 图涨了且该报了
        // 20261031 ZJH 报警告：按容量删了 NG 图
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "配额不够，按容量删了 NG 图：调大配额或把数据根换到大盘")});
        p->nLastNgDeletedMs = nNowMs;  // 20261031 ZJH 记下这一类报的时刻
    }
    p->nNgDeleted = st.nNgDeletedForCapacity;  // 20261031 ZJH 更新删 NG 的基线
    if (st.nStuckFiles > p->nStuck && dueAgain(p->nLastStuckMs, nNowMs)) {  // 20261031 ZJH 删不掉的文件涨了且该报了
        // 20261031 ZJH 报警告：有图删不掉
        out.push_back({false, QCoreApplication::translate("quartz::ui::PersistFooter", "清盘"), QCoreApplication::translate("quartz::ui::PersistFooter", "清理时有图删不掉（被看图软件或杀毒占用？），稍后自动再试")});
        p->nLastStuckMs = nNowMs;              // 20261031 ZJH 记下这一类报的时刻
    }
    p->nStuck = st.nStuckFiles;                // 20261031 ZJH 更新删不掉的基线
    return out;  // 20261031 ZJH 交回这一秒该报的
}

}
