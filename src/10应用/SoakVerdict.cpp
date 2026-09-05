// 20260905 ZJH S2-b Task 5：soakVerdict() 是纯函数——不碰文件、不碰时钟、不碰任何运行期对象，
// 输入只有采样数组与一个上限，输出只有一个结论。纯函数是为了让六条判据能在单元测试里离线验证
// （不用真起一次 60 分钟连跑），HeadlessRunner 的 soak 循环只负责喂数据、不参与判定逻辑
#include "SoakVerdict.h"
#include <algorithm>

namespace quartz::app {

namespace {

// 20260905 ZJH 字节转 MB，两位小数：日志摘要给人看，不需要字节级精度
QString bytesToMb(quint64 nBytes) {
    return QString::number(static_cast<double>(nBytes) / 1000.0 / 1000.0, 'f', 2);
}

// 20260905 ZJH 比例转百分比文本，四位小数：判据②③的阈值精细到 0.1%/1.5 倍，展示时不能被四舍五入吃掉
QString ratioToPercent(double dRatio) {
    return QString::number(dRatio * 100.0, 'f', 4);
}

// 20260905 ZJH 通过/失败标记，六行摘要统一用这一个符号表，不在六处各写一遍三元表达式
QString mark(bool bOk) {
    return bOk ? QStringLiteral("✓") : QStringLiteral("✗");   // ✓ / ✗
}

}   // namespace

SoakVerdict soakVerdict(const QVector<SoakSample>& vecSamples, qint64 nMaxAgeLimitUs) {
    SoakVerdict out;
    // 20260905 ZJH size() 在 Qt6 下是 qsizetype（64 位），直接赋给 int 会触发 MSVC 窄化告警（项目零警告纪律，
    // 见 CLAUDE.md 已知陷阱 #3 同类问题）；soak 场景采样数不可能接近 2^31，static_cast 显式收窄没有实际风险
    const int n = static_cast<int>(vecSamples.size());
    if (n < 2) {
        // 20260905 ZJH 样本少于 2 条：连"首尾对比""前后半段"这些判据的最基本前提都不成立，直接判失败而不是
        // 硬凑一个默认通过——soak 判据的存在意义就是不放过任何"看起来没问题但其实什么都没测到"的场景
        out.bPass = false;
        out.lstFailures << QStringLiteral("样本不足（%1 条，至少需要 2 条才能判定）").arg(n);
        out.strSummary = QStringLiteral("样本不足（%1 条），六条判据均无法计算").arg(n);
        return out;
    }

    const SoakSample& first = vecSamples.front();
    const SoakSample& last  = vecSamples.back();
    QStringList lines;   // 20260905 ZJH 六行摘要，最后 join 成 strSummary

    // ① 崩溃目录：末值必须等于首值——soak 期间只要发生过一次崩溃，CrashGuard 就会在 logs/crash 下多出一个目录，
    // 目录数绝不会减少，所以"末==首"就足以判定"期间零崩溃"，不需要逐样本比较
    const bool bC1 = last.nCrashDirs == first.nCrashDirs;
    lines << QStringLiteral("① 崩溃目录：首=%1 末=%2 %3").arg(first.nCrashDirs).arg(last.nCrashDirs).arg(mark(bC1));
    if (!bC1) out.lstFailures << QStringLiteral("崩溃目录数从 %1 变为 %2：soak 期间发生过崩溃").arg(first.nCrashDirs).arg(last.nCrashDirs);

    // ② 池借不到：nPoolFailed/nFrames 都是累计量，末值即总数；总帧为 0 时分母无意义，单独判「没有帧」
    // 而不是把除以零悄悄当成 0/0=pass——那样一条帧都没采到的 soak 会被误判成"完美通过"
    bool bC2 = false;
    if (last.nFrames == 0) {
        lines << QStringLiteral("② 池借不到：总帧数为 0，没有帧 %1").arg(mark(false));
        out.lstFailures << QStringLiteral("总帧数为 0：soak 期间没有采集到任何帧");
    } else {
        const double dRatio = static_cast<double>(last.nPoolFailed) / static_cast<double>(last.nFrames);
        bC2 = dRatio < 0.001;
        // 20260905 ZJH QString::arg() 不认 printf 的 "%%" 转义——它只找 "%"+数字这一种模式，普通的单个 "%"
        // 字符本来就原样保留，写 "%%" 反而会在输出里留下两个百分号（真实撞过：--soak 1 冒烟跑出来是
        // "0.0000%%"），所以这里及下面几处百分号统一只写一个
        lines << QStringLiteral("② 池借不到：%1 / 总帧 %2 = %3% %4").arg(last.nPoolFailed).arg(last.nFrames).arg(ratioToPercent(dRatio)).arg(mark(bC2));
        if (!bC2) out.lstFailures << QStringLiteral("池借不到占比 %1%（%2 / %3）达到或超过 0.1% 阈值").arg(ratioToPercent(dRatio)).arg(last.nPoolFailed).arg(last.nFrames);
    }

    // ③ 队列丢弃：前半段 = 序号 [0, n/2)，后半段 = 序号 [n/2, n)；各自的增量 = 段内末值 - 段内首值。
    // 后半段增量应 ≤ 前半段增量 × 1.5（丢弃速率没有明显加速）；前半段增量恰好为 0 时乘 1.5 还是 0，
    // 任何后半段丢弃都会被误判——所以这一特例单独放宽到"后半段 ≤ 5"，容忍统计噪声但仍能抓住真正的加速
    const int nHalf = n / 2;
    const quint64 nFrontInc = vecSamples[nHalf - 1].nQueueDropped - vecSamples[0].nQueueDropped;
    const quint64 nBackInc  = vecSamples[n - 1].nQueueDropped - vecSamples[nHalf].nQueueDropped;
    const bool bC3 = (nFrontInc == 0) ? (nBackInc <= 5) : (static_cast<double>(nBackInc) <= static_cast<double>(nFrontInc) * 1.5);
    lines << QStringLiteral("③ 队列丢弃：前半段增量=%1 后半段增量=%2 %3").arg(nFrontInc).arg(nBackInc).arg(mark(bC3));
    if (!bC3) out.lstFailures << QStringLiteral("队列丢弃加速：前半段增量 %1，后半段增量 %2").arg(nFrontInc).arg(nBackInc);

    // ④ 帧龄：逐样本检查，只要有一条 nMaxAgeUs 达到或超过上限就判失败——上限是产线能容忍的最大延迟，
    // 哪怕只在某一个 10 秒窗口内越界一次，也代表那段时间下游可能拿到过期图像，不能被后面的正常样本"平均"掉
    qint64 nWorstAge = 0;
    bool bC4 = true;
    for (const SoakSample& s : vecSamples) {
        if (s.nMaxAgeUs > nWorstAge) nWorstAge = s.nMaxAgeUs;
        if (s.nMaxAgeUs >= nMaxAgeLimitUs) bC4 = false;
    }
    lines << QStringLiteral("④ 帧龄：峰值 %1 us / 上限 %2 us %3").arg(nWorstAge).arg(nMaxAgeLimitUs).arg(mark(bC4));
    if (!bC4) out.lstFailures << QStringLiteral("帧龄峰值 %1 us 达到或超过上限 %2 us").arg(nWorstAge).arg(nMaxAgeLimitUs);

    // ⑤ RSS：基准样本序号 = min(30, max(1, n/10))——采样数足够时基准落在第 5 分钟（第 30 条，每条间隔 10 秒）
    // 附近，采样数不足时退到总数的 10% 处（至少第 1 条，避免与首样本重合导致除零）；从基准到末值增长 < 5%，
    // 目的是放过"刚起跑还没到稳态"的头几分钟正常爬升，只抓稳态之后还在涨的真泄漏
    const int nBaseIdx = std::min(30, std::max(1, n / 10));
    const quint64 nBaseRss = vecSamples[std::min(nBaseIdx, n - 1)].nRssBytes;
    double dGrowth = 0.0;
    bool bC5 = true;
    if (nBaseRss > 0) {
        dGrowth = (static_cast<double>(last.nRssBytes) - static_cast<double>(nBaseRss)) / static_cast<double>(nBaseRss);
        bC5 = dGrowth < 0.05;
    } else if (last.nRssBytes > 0) {
        bC5 = false;   // 20260905 ZJH 基准为 0 而末值非 0：数据本身反常（RSS 不该是 0），保守判失败而不是除零崩溃
    }
    lines << QStringLiteral("⑤ RSS：基准(#%1)=%2MB 末值=%3MB 增长=%4% %5")
                 .arg(nBaseIdx).arg(bytesToMb(nBaseRss)).arg(bytesToMb(last.nRssBytes)).arg(ratioToPercent(dGrowth)).arg(mark(bC5));
    if (!bC5) out.lstFailures << QStringLiteral("RSS 从基准 %1MB 增长到 %2MB（+%3%），达到或超过 5% 阈值").arg(bytesToMb(nBaseRss)).arg(bytesToMb(last.nRssBytes)).arg(ratioToPercent(dGrowth));

    // ⑥ 看门狗：nWatchdogAlarms 是累计计数器，只增不减，末值即为整个 soak 期间的 Alarm 总次数；
    // 只要不是 0，就代表至少有一个 worker 曾经沉默超过 10 倍心跳周期，必须判失败
    const bool bC6 = last.nWatchdogAlarms == 0;
    lines << QStringLiteral("⑥ 看门狗 Alarm：末值=%1 %2").arg(last.nWatchdogAlarms).arg(mark(bC6));
    if (!bC6) out.lstFailures << QStringLiteral("看门狗 Alarm 累计 %1 次：至少一个 worker 曾沉默超过 10 倍心跳周期").arg(last.nWatchdogAlarms);

    out.bPass = bC1 && bC2 && bC3 && bC4 && bC5 && bC6;
    out.strSummary = lines.join(QLatin1Char('\n'));
    return out;
}

}
