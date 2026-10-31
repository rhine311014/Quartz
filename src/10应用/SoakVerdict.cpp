// 20260905 ZJH S2-b Task 5：soakVerdict() 是纯函数——不碰文件、不碰时钟、不碰任何运行期对象，
// 输入只有采样数组与一个上限，输出只有一个结论。纯函数是为了让六条判据能在单元测试里离线验证
// （不用真起一次 60 分钟连跑），HeadlessRunner 的 soak 循环只负责喂数据、不参与判定逻辑
#include "SoakVerdict.h"
#include <algorithm>

namespace quartz::app {

namespace {

// 20260905 ZJH 字节转 MB，两位小数：日志摘要给人看，不需要字节级精度
QString bytesToMb(quint64 nBytes) {
    return QString::number(static_cast<double>(nBytes) / 1000.0 / 1000.0, 'f', 2);  // 20261031 ZJH 按十进制兆（1000 乘 1000）换算，两位小数
}

// 20260905 ZJH 比例转百分比文本，四位小数：判据②③的阈值精细到 0.1%/1.5 倍，展示时不能被四舍五入吃掉
QString ratioToPercent(double dRatio) {
    return QString::number(dRatio * 100.0, 'f', 4);  // 20261031 ZJH 乘 100 成百分数，四位小数
}

// 20260905 ZJH 通过/失败标记，六行摘要统一用这一个符号表，不在六处各写一遍三元表达式
QString mark(bool bOk) {
    return bOk ? QStringLiteral("✓") : QStringLiteral("✗");   // ✓ / ✗
}

}   // namespace

// 20261031 ZJH 按六条判据给长跑结论
SoakVerdict soakVerdict(const QVector<SoakSample>& vecSamples, qint64 nMaxAgeLimitUs) {
    SoakVerdict out;  // 20261031 ZJH 结论，缺省通过，下面逐条判
    // 20260905 ZJH size() 在 Qt6 下是 qsizetype（64 位），直接赋给 int 会触发 MSVC 窄化告警（项目零警告纪律，
    // 见 CLAUDE.md 已知陷阱 #3 同类问题）；soak 场景采样数不可能接近 2^31，static_cast 显式收窄没有实际风险
    const int n = static_cast<int>(vecSamples.size());
    // 20261031 ZJH 少于两条采样
    if (n < 2) {
        // 20260905 ZJH 样本少于 2 条：连"首尾对比""前后半段"这些判据的最基本前提都不成立，直接判失败而不是
        // 硬凑一个默认通过——soak 判据的存在意义就是不放过任何"看起来没问题但其实什么都没测到"的场景
        out.bPass = false;
        out.lstFailures << QStringLiteral("样本不足（%1 条，至少需要 2 条才能判定）").arg(n);  // 20261031 ZJH 失败原因写进清单
        out.strSummary = QStringLiteral("样本不足（%1 条），六条判据均无法计算").arg(n);       // 20261031 ZJH 总表只写这一句
        return out;  // 20261031 ZJH 交回失败结论
    }

    const SoakSample& first = vecSamples.front();  // 20261031 ZJH 首样本（判据①④的起点）
    const SoakSample& last  = vecSamples.back();   // 20261031 ZJH 末样本（累计量即总数）
    QStringList lines;   // 20260905 ZJH 六行摘要，最后 join 成 strSummary

    // ① 崩溃目录：末值必须等于首值——soak 期间只要发生过一次崩溃，CrashGuard 就会在 logs/crash 下多出一个目录，
    // 目录数绝不会减少，所以"末==首"就足以判定"期间零崩溃"，不需要逐样本比较
    const bool bC1 = last.nCrashDirs == first.nCrashDirs;
    lines << QStringLiteral("① 崩溃目录：首=%1 末=%2 %3").arg(first.nCrashDirs).arg(last.nCrashDirs).arg(mark(bC1));  // 20261031 ZJH 摘要第①行
    // 20261031 ZJH 崩溃目录数变了：记失败原因
    if (!bC1) out.lstFailures << QStringLiteral("崩溃目录数从 %1 变为 %2：soak 期间发生过崩溃").arg(first.nCrashDirs).arg(last.nCrashDirs);

    // ② 池借不到：nPoolFailed/nFrames 都是累计量，末值即总数；总帧为 0 时分母无意义，单独判「没有帧」
    // 而不是把除以零悄悄当成 0/0=pass——那样一条帧都没采到的 soak 会被误判成"完美通过"
    bool bC2 = false;
    if (last.nFrames == 0) {  // 20261031 ZJH 一帧都没采到
        lines << QStringLiteral("② 池借不到：总帧数为 0，没有帧 %1").arg(mark(false));  // 20261031 ZJH 摘要第②行，直接打叉
        out.lstFailures << QStringLiteral("总帧数为 0：soak 期间没有采集到任何帧");       // 20261031 ZJH 记失败原因
    } else {                  // 20261031 ZJH 有帧：按丢帧占比判
        // 20261021 ZJH HC13-P4（设计 R4-1）：分子加上采集队列满丢的（SPSC）——同是「采集侧真丢帧」，原来只数池借不到
        const quint64 nLost = last.nPoolFailed + last.nSpscDropped;   // 20261021 ZJH 采集侧丢的合计
        const double dRatio = static_cast<double>(nLost) / static_cast<double>(last.nFrames);  // 20261031 ZJH 丢帧占总帧的比例
        bC2 = dRatio < 0.001;  // 20261031 ZJH 千分之一阈值
        // 20260905 ZJH QString::arg() 不认 printf 的 "%%" 转义——它只找 "%"+数字这一种模式，普通的单个 "%"
        // 字符本来就原样保留，写 "%%" 反而会在输出里留下两个百分号（真实撞过：--soak 1 冒烟跑出来是
        // "0.0000%%"），所以这里及下面几处百分号统一只写一个
        lines << QStringLiteral("② 采集侧丢帧：池借不到 %1 + 采集队列满 %2 / 总帧 %3 = %4% %5").arg(last.nPoolFailed).arg(last.nSpscDropped).arg(last.nFrames).arg(ratioToPercent(dRatio)).arg(mark(bC2));
        // 20261031 ZJH 占比达到阈值：记失败原因
        if (!bC2) out.lstFailures << QStringLiteral("采集侧丢帧占比 %1%（池借不到 %2 + 采集队列满 %3 / %4）达到或超过 0.1% 阈值").arg(ratioToPercent(dRatio)).arg(last.nPoolFailed).arg(last.nSpscDropped).arg(last.nFrames);
    }

    // ③ 队列丢弃：前半段 = 序号 [0, n/2)，后半段 = 序号 [n/2, n)；各自的增量 = 段内末值 - 段内首值。
    // 后半段增量应 ≤ 前半段增量 × 1.5（丢弃速率没有明显加速）；前半段增量恰好为 0 时乘 1.5 还是 0，
    // 任何后半段丢弃都会被误判——所以这一特例单独放宽到"后半段 ≤ 5"，容忍统计噪声但仍能抓住真正的加速
    const int nHalf = n / 2;
    const quint64 nFrontInc = vecSamples[nHalf - 1].nQueueDropped - vecSamples[0].nQueueDropped;  // 20261031 ZJH 前半段（序号 0 到 nHalf-1）的丢弃增量
    const quint64 nBackInc  = vecSamples[n - 1].nQueueDropped - vecSamples[nHalf].nQueueDropped;  // 20261031 ZJH 后半段（序号 nHalf 到 n-1）的丢弃增量
    // 20261031 ZJH 前半段为零时放宽到后半段不超过 5，否则不超过前半段的 1.5 倍
    const bool bC3 = (nFrontInc == 0) ? (nBackInc <= 5) : (static_cast<double>(nBackInc) <= static_cast<double>(nFrontInc) * 1.5);
    // 20261031 ZJH 摘要第③行
    lines << QStringLiteral("③ 队列丢弃：前半段增量=%1 后半段增量=%2 %3").arg(nFrontInc).arg(nBackInc).arg(mark(bC3));
    // 20261031 ZJH 丢弃加速：记失败原因
    if (!bC3) out.lstFailures << QStringLiteral("队列丢弃加速：前半段增量 %1，后半段增量 %2").arg(nFrontInc).arg(nBackInc);

    // ④ 帧龄 + 过期帧占比：帧龄部分逐样本检查，只要有一条 nMaxAgeUs 达到或超过上限就判失败——上限是产线能
    // 容忍的最大延迟，哪怕只在某一个 10 秒窗口内越界一次，也代表那段时间下游可能拿到过期图像，不能被后面的
    // 正常样本"平均"掉。
    // 20260905 ZJH S2-b 终审修复波（I5）：单看帧龄峰值有个漏洞——nMaxAgeUs 只是"当前还留在队列里那一帧"的龄，
    // 被 DropOldest/超龄丢弃策略提前清掉的帧从来没机会被这个字段看到，队列可以一边把帧龄压得很低（旧帧总被
    // 及时甩掉）一边持续批量丢过期帧，判据④原来会对这种工况视而不见。补上过期帧占比这一半：全程 nQueueExpired
    // 增量（末样本减首样本，与③同款累计量取增量手法）占总帧数的比例必须 < 0.1%，与②「池借不到」用同一档
    // 千分之一阈值——过期丢帧和池借不到都是"该给下游的帧没给到"，用同一档容忍度合理。两个子判据都要过，
    // ④才算过
    qint64 nWorstAge = 0;
    bool bC4Age = true;  // 20261031 ZJH 帧龄子判据，任一样本越界就置假
    // 20261031 ZJH 逐样本找帧龄峰值并查是否越界
    for (const SoakSample& s : vecSamples) {
        if (s.nMaxAgeUs > nWorstAge) nWorstAge = s.nMaxAgeUs;  // 20261031 ZJH 记峰值（摘要用）
        if (s.nMaxAgeUs >= nMaxAgeLimitUs) bC4Age = false;     // 20261031 ZJH 达到或超过上限就判失败
    }
    const quint64 nExpiredInc = last.nQueueExpired - first.nQueueExpired;  // 20261031 ZJH 全程过期帧增量（累计量取末减首）
    // 20261031 ZJH 过期帧占总帧的比例，总帧为 0 时记 0
    const double dExpiredRatio = last.nFrames > 0 ? static_cast<double>(nExpiredInc) / static_cast<double>(last.nFrames) : 0.0;
    // 20260906 ZJH 修复轮 2（M2）：上一版注释说"不能悄悄当 0/0=pass"，但下面这一行在 nFrames==0 且
    // nExpiredInc==0 时确实让 bC4Expired 判 true——注释与实现原本对不上。实际口径：总帧为 0 这个异常已经
    // 由判据②显式判失败（"总帧数为 0：soak 期间没有采集到任何帧"，见上面 bC2 分支），整条 soakVerdict 的
    // bPass 早就被②拖成假，这里不需要再重复挡一次；④这个子判据只在"没有帧却仍有过期帧计数"这种自相矛盾的
    // 坏数据时才保守判失败（nExpiredInc != 0 那一支），单纯的"总帧为 0"交给②负责，不是本行的职责
    const bool bC4Expired = last.nFrames > 0 ? dExpiredRatio < 0.001 : (nExpiredInc == 0);
    const bool bC4 = bC4Age && bC4Expired;  // 20261031 ZJH 两个子判据都过，判据④才过
    // 20261031 ZJH 摘要第④行
    lines << QStringLiteral("④ 帧龄：峰值 %1 us / 上限 %2 us；过期帧：增量 %3 / 总帧 %4 = %5% %6")
                 .arg(nWorstAge).arg(nMaxAgeLimitUs).arg(nExpiredInc).arg(last.nFrames).arg(ratioToPercent(dExpiredRatio)).arg(mark(bC4));
    // 20261031 ZJH 帧龄越界：记失败原因
    if (!bC4Age) out.lstFailures << QStringLiteral("帧龄峰值 %1 us 达到或超过上限 %2 us").arg(nWorstAge).arg(nMaxAgeLimitUs);
    // 20261031 ZJH 过期占比达到阈值：记失败原因
    if (!bC4Expired) out.lstFailures << QStringLiteral("过期帧占比 %1%（增量 %2 / 总帧 %3）达到或超过 0.1% 阈值").arg(ratioToPercent(dExpiredRatio)).arg(nExpiredInc).arg(last.nFrames);

    // ⑤ RSS：基准样本序号 = min(30, max(1, n/10))——采样数足够时基准落在第 5 分钟（第 30 条，每条间隔 10 秒）
    // 附近，采样数不足时退到总数的 10% 处（至少第 1 条，避免与首样本重合导致除零）；从基准到末值增长 < 5%，
    // 目的是放过"刚起跑还没到稳态"的头几分钟正常爬升，只抓稳态之后还在涨的真泄漏
    const int nBaseIdx = std::min(30, std::max(1, n / 10));
    // 20261021 ZJH HC13-P4（设计 R4-1）：看私有提交；基准样本与末样本都采到了才用它，否则退回工作集（老采样 / 采不到），打印注明用的哪个
    const SoakSample& base = vecSamples[std::min(nBaseIdx, n - 1)];
    const bool bPrivate = base.nPrivateBytes > 0 && last.nPrivateBytes > 0;   // 20261021 ZJH 用不用私有提交
    const quint64 nBaseMem = bPrivate ? base.nPrivateBytes : base.nRssBytes;  // 20261021 ZJH 基准
    const quint64 nLastMem = bPrivate ? last.nPrivateBytes : last.nRssBytes;  // 20261021 ZJH 末值
    const QString strMemName = bPrivate ? QStringLiteral("私有提交") : QStringLiteral("工作集");   // 20261021 ZJH 打印用
    double dGrowth = 0.0;  // 20261031 ZJH 内存增长率，基准为 0 时保持 0
    bool bC5 = true;       // 20261031 ZJH 判据⑤，缺省通过
    // 20261031 ZJH 基准有值：按增长率判
    if (nBaseMem > 0) {
        // 20261031 ZJH 相对基准的增长率
        dGrowth = (static_cast<double>(nLastMem) - static_cast<double>(nBaseMem)) / static_cast<double>(nBaseMem);
        bC5 = dGrowth < 0.05;  // 20261031 ZJH 增长不到 5% 才算过
    } else if (nLastMem > 0) {  // 20261031 ZJH 基准为 0 而末值不为 0
        bC5 = false;   // 20260905 ZJH 基准为 0 而末值非 0：数据本身反常（内存不该是 0），保守判失败而不是除零崩溃
    }
    // 20261031 ZJH 摘要第⑤行，注明用的是哪种内存口径
    lines << QStringLiteral("⑤ 内存（%1）：基准(#%2)=%3MB 末值=%4MB 增长=%5% %6")
                 .arg(strMemName).arg(nBaseIdx).arg(bytesToMb(nBaseMem)).arg(bytesToMb(nLastMem)).arg(ratioToPercent(dGrowth)).arg(mark(bC5));
    // 20261031 ZJH 增长达到阈值：记失败原因
    if (!bC5) out.lstFailures << QStringLiteral("%1从基准 %2MB 增长到 %3MB（+%4%），达到或超过 5% 阈值").arg(strMemName, bytesToMb(nBaseMem), bytesToMb(nLastMem), ratioToPercent(dGrowth));

    // ⑥ 看门狗：nWatchdogAlarms 是累计计数器，只增不减，末值即为整个 soak 期间的 Alarm 总次数；
    // 只要不是 0，就代表至少有一个 worker 曾经沉默超过 10 倍心跳周期，必须判失败
    const bool bC6 = last.nWatchdogAlarms == 0;
    // 20261031 ZJH 摘要第⑥行
    lines << QStringLiteral("⑥ 看门狗 Alarm：末值=%1 %2").arg(last.nWatchdogAlarms).arg(mark(bC6));
    // 20261031 ZJH 有过看门狗报警：记失败原因
    if (!bC6) out.lstFailures << QStringLiteral("看门狗 Alarm 累计 %1 次：至少一个 worker 曾沉默超过 10 倍心跳周期").arg(last.nWatchdogAlarms);

    out.bPass = bC1 && bC2 && bC3 && bC4 && bC5 && bC6;  // 20261031 ZJH 六条全过才通过
    out.strSummary = lines.join(QLatin1Char('\n'));      // 20261031 ZJH 六行摘要换行拼成总表
    return out;  // 20261031 ZJH 交回结论
}

}
