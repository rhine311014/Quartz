// 20260907 ZJH SM Task 11：评测主循环实现——每个用例先训练两条引擎各一次，再分别跑自然/合成/负样本三类图，
// 每个 (case, engine) 落一份 CSV，全部跑完落 summary.md/summary.json，门槛判定与「通用不劣于经典」的无条件门槛都在这里
#include "EvalRunner.h"
#include "EvalEngine.h"
#include "EvalSynth.h"
#include "Paths.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <cmath>

namespace quartz::app::eval {

namespace {

// 20260908 ZJH 收尾波 C1：给 HALCON 自己的随机数发生器播种，让「同一份配置连跑两次」逐字节可复现。
// 起因：合成样本的几何量（旋转/缩放/平移/遮挡/亮度/噪声幅值）由 EvalSynth::generateSamples 的 std::mt19937
// 按 SynthSpec::nSeed 采样，同 spec 同果；但 applySample 最后一步的 HImage::AddNoiseWhite 用的是 **HALCON 的**
// 随机源（add_noise_white 文档：噪声由 C 函数 drand48 生成，种子见 set_system 的 'seed_rand'），没播过种时它
// 按系统时间自播——于是「噪声幅值 sigma」是确定的，而「按这个 sigma 抽出来的那一张噪声图」每次都不同。
// 这正是验收记录 §5.3.1 记的「board 检出率两次跑差一个样本」的真正来源（原先被误归因成「HALCON 内核复算抖动」）。
// 20260908 ZJH HALCON 偏差（HSystem.h 确认）：SetSystem 只有四个静态重载——(HTuple,HTuple):43、
// (HString,HString):46、(const char*,const char*):49、(const wchar_t*,const wchar_t*):53，**没有**
// 「const char* 键 + HTuple 值」的混合重载；键名必须与值一起包成 HTuple，才能稳定命中第一条而不是撞歧义
// 20260908 ZJH set_system 文档原文：'seed_rand' 播的是**线程私有**（thread specific）发生器。本评测的合成图
// 全部在调用 run() 的这一个线程上顺序生成（add_noise_white 只在 tuple 层/通道层自动并行，而这里是单图单通道），
// 所以在这个线程上播一次就覆盖了后面所有 AddNoiseWhite；若将来把合成挪进线程池，每条工作线程都要各自播种
bool seedHalconRand(unsigned nSeed, QTextStream& out) {
    try {
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("seed_rand"), HalconCpp::HTuple(static_cast<Hlong>(nSeed)));
        return true;
    } catch (HalconCpp::HException& e) {
        // 20260908 ZJH 播种失败不能当没看见：整份评测的「可复现」承诺就靠这一行，静默继续等于悄悄退回旧的随机行为
        out << "set_system('seed_rand') 失败: " << e.ErrorMessage().Text() << "\n";
        return false;
    }
}

// 20260908 ZJH 收尾波 C1：整份配置只取一个种子——第一个真正生成合成样本的用例（nCount > 0）的 seed。
// 一个合成用例都没有时取 1（SynthSpec::nSeed 的缺省值）：此时没有 AddNoiseWhite 会被调用，取哪个常数都行，
// 关键是「不随时间变」；取常数而不是随机值，是为了让「没有合成样本」的配置也保持逐次可复现
unsigned pickSeed(const EvalConfig& cfg) {
    for (const EvalCase& c : cfg.vecCases)
        if (c.synth.nCount > 0) return c.synth.nSeed;
    return 1u;
}

// 20260908 ZJH SM 后续波 W1-1：门槛未过的文案里要把「实测值 / 基线值 / 容差」三个数并排摆出来，用固定 4 位
// 小数——检出率这类比值差一个样本往往只差千分之几，默认的 'g' 格式会写成 0.444444444 这种一长串，三个数排在
// 一行里根本看不出差多少
QString num4(double d) {
    return QString::number(d, 'f', 4);
}

}   // namespace

int EvalRunner::run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries) {
    // 20260908 ZJH 收尾波 C1：播种排在整个 run() 的最前面——配置已经解析好（cfg 是入参），而下面任何一次
    // ReadImage/applySample 都还没发生，第一张合成图起就走确定序列
    const unsigned nSeed = pickSeed(cfg);
    if (!seedHalconRand(nSeed, out)) return 1;
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    // 20260907 ZJH 只在真的要跑 generic 引擎时才扫插件目录：classic-only 的配置不依赖插件体系，跑不起来也不该因为
    // 插件目录不存在而报错——PluginHost::loadAll 本身目录不存在时返回 0，这里的 if 纯粹是省一次没必要的扫描
    if (cfg.lstEngines.contains(QStringLiteral("generic"))) host.loadAll(strPluginDir, registry);
    QString strErr;
    if (!QDir().mkpath(cfg.strOutputDir)) { out << "cannot create " << cfg.strOutputDir << "\n"; return 1; }
    // 20260907 ZJH 工作目录：通用引擎训练落盘的 .ref.png/.gshm/.contours.hobj/.model.json/.clutter.hobj 全放这里，
    // 与 CSV/summary 分开，避免评测产物和中间训练资产混在 outputDir 根目录里
    const QString strWork = cfg.strOutputDir + QStringLiteral("/work");
    // 20260908 ZJH 修复轮 1 Minor 9：与上面 strOutputDir 同款检查——mkpath 失败（权限/磁盘满/路径含非法字符）
    // 不该被无视，静默继续只会让后面每一次训练落盘都莫名其妙地失败，报错信息离真正原因隔了好几层
    if (!QDir().mkpath(strWork)) { out << "cannot create " << strWork << "\n"; return 1; }
    QVector<EvalSummary> vecAll;
    QStringList lstGateLines;
    int nExit = 0;
    for (const EvalCase& c : cfg.vecCases) {
        HalconCpp::HImage ref;
        try {
            ref.ReadImage((cfg.strImageRoot + QLatin1Char('/') + c.strRef).toStdString().c_str());
            if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();   // 20260907 ZJH 形状匹配走灰度，彩色参考图先转一次
        } catch (HalconCpp::HException& e) {
            out << c.strName << ": read ref failed: " << e.ErrorMessage().Text() << "\n";
            return 1;
        }
        // 20260907 ZJH 两条引擎的合成样本原点都取训练域矩形重心：评测不用掩模，矩形重心就是矩形几何中心 = 两条引擎
        // 实际训练时 HALCON 给这个矩形形状模型选的原点（无掩模时训练域重心与外接矩形重心重合）
        const double dOriginRow = (c.dR1 + c.dR2) / 2.0, dOriginCol = (c.dC1 + c.dC2) / 2.0;
        const QVector<SynthSample> vecSynth = generateSamples(c.synth, dOriginRow, dOriginCol);
        const QStringList lstNatural = EvalConfig::expandGlobs(cfg.strImageRoot, c.lstNatural);
        const QStringList lstNeg     = EvalConfig::expandGlobs(cfg.strImageRoot, c.lstNegatives);
        // 20260908 ZJH 修复轮 1 Important 1+2：合成图必须在用例级别只做一次、两条引擎共用同一批图——
        // (a) HImage::AddNoiseWhite 用的是 HALCON 自己的全局 RNG，不受 EvalSynth::generateSamples 的 mt19937
        // 种子控制；如果每条引擎各自调一次 applySample，同一个 SynthSample 在 classic/generic 两次调用会各自吐出
        // 不同的噪声实现，下面"通用不劣于经典"的逐用例对比就不是同一批图上的公平比较，噪声差异会被误判成引擎优劣；
        // (b) 原来 applySample 是自然/合成/负样本三类图里唯一没有 try/catch 包住的一条路径——退化缩放（dScale
        // 采样到接近 0）等边界输入触发的 HException 会一路逃出 run()/runFile()/main()，让整个评测进程崩溃而不是
        // 报一行错误后继续跑其余样本。这里一次性建好这一批图，每个样本各自 try/catch，失败的样本记一行日志后跳过
        // （不进 vecSynthImg/vecSynthOk），两条引擎因此看到完全相同的一批合成图，nPositives 在 classic/generic
        // 之间也保持一致（都是"总样本数 − 本用例合成失败数"，与哪条引擎无关）
        QVector<HalconCpp::HImage> vecSynthImg;
        QVector<const SynthSample*> vecSynthOk;
        // 20260908 ZJH 收尾波 C1：每个用例合成前再播一次同一个种子。只在 run() 开头播一次也能做到「整批跑两次相同」，
        // 但第 N 个用例拿到的噪声序列会取决于前 N−1 个用例一共消耗掉多少个随机数——改配置里任何一个用例的 count、
        // 或者只挑一个用例单独重跑，后面所有用例的噪声实现就全变了，跟整批跑的结果对不上。每个用例都从同一点重新
        // 开始，用例之间才彼此独立、可以单独复现
        // 20260908 ZJH SM 后续波 W1-2：多种子多轮之后，播种从「每个用例一次」细化到「每个用例的每一轮一次」，
        // 第 r 轮播 nSeed + r —— 与 EvalSynth::generateSamples 给第 r 轮用的 mt19937 种子同一个式子，几何量与
        // 噪声实现这才是同一轮的一套。仍然从 nSeed 起（r == 0），所以 seedRounds == 1 的老配置行为一字不变。
        // vecSynth 是按轮首尾相接拼出来的（第 0 轮的全部样本、再第 1 轮……），所以只要 nRound 一变就重播一次
        int nCurRound = 0;
        if (!seedHalconRand(nSeed, out)) return 1;
        for (const SynthSample& s : vecSynth) {
            if (s.nRound != nCurRound) {
                nCurRound = s.nRound;
                if (!seedHalconRand(nSeed + static_cast<unsigned>(nCurRound), out)) return 1;
            }
            try {
                vecSynthImg << applySample(ref, s, c);
                vecSynthOk << &s;
            } catch (HalconCpp::HException& e) {
                out << c.strName << ": synth " << s.nRound << "-" << s.nIndex << " 合成失败: " << e.ErrorMessage().Text() << "\n";
            }
        }
        QMap<QString, EvalSummary> mapByEngine;
        for (const QString& strEngine : cfg.lstEngines) {
            std::unique_ptr<IEvalEngine> pEngine = makeEngine(strEngine, registry, &strErr);
            if (!pEngine) {
                out << strErr << "\n";
                // 20260908 ZJH 修复轮 1 Minor 8：generic 引擎创建失败最常见的原因是插件目录扫描没找到/指纹校验不通过，
                // PluginHost::records() 才知道具体是哪个 DLL、被拒的原因；只打"没有 ShapeMatch 算子"一行，现场排查
                // 时没有任何线索能往下查
                if (strEngine == QStringLiteral("generic")) {
                    for (const quartz::vision::PluginRecord& rec : host.records())
                        if (!rec.bLoaded) out << "  plugin " << rec.strFile << ": " << rec.strReason << "\n";
                }
                return 1;
            }
            QElapsedTimer t; t.start();
            if (!pEngine->train(ref, c, strWork, &strErr)) { out << c.strName << "/" << strEngine << ": train failed: " << strErr << "\n"; return 1; }
            out << c.strName << "/" << strEngine << ": trained in " << t.elapsed() << " ms\n";
            QVector<EvalRow> rows;
            // 20260908 ZJH 修复轮 1 Minor 6/7：这一个 (case, engine) 组合里 find() 报错的次数；出错那一次的
            // "耗时"多半是异常处理提前返回，不代表真实查找耗时，选择"最简单又一致"的处理方式——不计时（dTimeMs
            // 保持 EvalRow 缺省值 0），而不是仍然记一个会污染 mean/P95 的数字；报错次数跑完这个引擎后追加一行
            // 提示到 lstGateLines（纯信息性，不改变 nExit——find 报错已经通过 hit.bFound==false 计入检出率了，
            // 门槛判定不需要重复反映一遍）
            int nFindErrors = 0;
            // 20260907 ZJH 三类图（自然/合成/负样本）共用同一段“跑一张图、记一行”的逻辑，用 lambda 抽出来避免复制三遍；
            // pS 非空时把合成样本的解析真值一并填进这一行，供后续 summarize() 算位置/角度/缩放误差
            auto runOne = [&](const HalconCpp::HImage& img, const QString& strImage, const char* szKind, const SynthSample* pS) {
                EvalRow r;
                r.strCase = c.strName; r.strEngine = strEngine; r.strImage = strImage; r.strKind = QLatin1String(szKind);
                if (pS) { r.dTruthRow = pS->dTruthRow; r.dTruthCol = pS->dTruthCol; r.dTruthAngle = pS->dRotDeg; r.dTruthScale = pS->dScale; }
                EvalHit hit;
                QElapsedTimer tf; tf.start();
                const bool bOk = pEngine->find(img, &hit, &strErr);
                if (!bOk) { out << "  find error on " << strImage << ": " << strErr << "\n"; ++nFindErrors; }
                r.dTimeMs = bOk ? tf.nsecsElapsed() / 1e6 : 0.0;   // 20260908 ZJH Minor 6/7：出错的这一次不计时
                // 20260908 ZJH SM 后续波 W1-4：光把 dTimeMs 记 0 还不够——0 照样会被 summarize 当成一次「极快的
                // 查找」算进 mean/P95，报错越多耗时看着越好。打上 bError，让 summarize 把这一行整个从耗时统计里剔掉
                r.bError = !bOk;
                r.bFound = hit.bFound; r.nCount = hit.nCount;
                r.dRow = hit.dRow; r.dCol = hit.dCol; r.dAngle = hit.dAngleDeg;
                r.dScaleRow = hit.dScaleRow; r.dScaleCol = hit.dScaleCol; r.dScore = hit.dScore; r.dClutter = hit.dClutter;
                rows << r;
            };
            // 20260908 ZJH 修复轮 1 Minor 10：自然图与负样本图除了 kind 标签外，读图→坏图跳过→记一行三步完全一样，
            // 抽成一个 lambda 消掉重复；合成图已经在上面按用例统一建好（Important 1+2），这里直接迭代现成的图
            auto runGroup = [&](const QStringList& lst, const char* szKind) {
                for (const QString& f : lst) {
                    HalconCpp::HImage img;
                    try {
                        img.ReadImage((cfg.strImageRoot + QLatin1Char('/') + f).toStdString().c_str());
                        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
                    } catch (HalconCpp::HException&) { continue; }   // 20260907 ZJH 读不到就跳过这一张，不让一张坏图拖垮整份评测
                    runOne(img, f, szKind, nullptr);
                }
            };
            runGroup(lstNatural, "natural");
            // 20260908 ZJH SM 后续波 W1-2：image 列写 synth-<轮>-<全局序号>。带上轮号，是因为多轮之后「第 12 个
            // 样本」这种说法已经不够定位——要复现某一张合成图，得知道它是第几轮（哪个种子）生成的
            for (int i = 0; i < vecSynthImg.size(); ++i)
                runOne(vecSynthImg[i], QStringLiteral("synth-%1-%2").arg(vecSynthOk[i]->nRound).arg(vecSynthOk[i]->nIndex), "synthetic", vecSynthOk[i]);
            runGroup(lstNeg, "negative");
            if (nFindErrors > 0) lstGateLines << QStringLiteral("%1/%2: %3 次查找出错").arg(c.strName, strEngine).arg(nFindErrors);
            QFile fCsv(cfg.strOutputDir + QLatin1Char('/') + c.strName + QLatin1Char('-') + strEngine + QStringLiteral(".csv"));
            if (fCsv.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                QTextStream ts(&fCsv);
                ts << csvHeader() << "\n";
                for (const EvalRow& r : rows) ts << csvLine(r) << "\n";
            }
            const EvalSummary s = summarize(c.strName, strEngine, rows);
            mapByEngine.insert(strEngine, s);
            vecAll << s;
            QStringList lstFail;
            // 20260907 ZJH 只对 generic 引擎跑配置里的 gates 段：classic 是评测基线，不该被 gates 卡；generic 才是
            // 真正要交付验收的那条路径
            // 20260908 ZJH SM 后续波 W1-1：用例写了自己的 gates 就用它，否则落回全局 gates。整段覆盖而不是逐键
            // 合并——图集难度差得远（规整板卡 vs 细长笔杆），一条全局线要么松到卡不住难例、要么紧到误杀易例；
            // 逐键合并则会让「只想放宽检出率」的用例悄悄继承全局其余三条，读配置的人分不清哪条在生效
            const EvalGates& gates = c.gates.bSet ? c.gates : cfg.gates;
            if (strEngine == QStringLiteral("generic") && !gatePass(s, gates, &lstFail)) {
                nExit = 2;
                for (const QString& l : lstFail) lstGateLines << c.strName + QStringLiteral(": ") + l;
            }
        }
        // 20260907 ZJH 无条件门槛（spec §7.3）：通用不劣于经典。浮点噪声给 5% + 0.01 px 的余量，检出率/误检率不给余量——
        // 这两个是计数比值，同一批样本上两条引擎理应给出完全确定的对比，没有"噪声"这一说
        // 20260908 ZJH SM 后续波 W1-1（上一句的订正，裁定见 docs/验收记录-SM.md §3）：检出率/误检率**也**要给容差，
        // 容差就是「1 个样本」（1/正样本数、1/负样本数）。理由是实测出来的：两条引擎在同一批合成图上仍会有个别样本
        // 一个找到、一个没找到（亚像素细化与金字塔层数的实现差异，落在 minScore 门槛线附近的那一两张图上），把它当
        // 「通用劣于经典」拦下来，拦的是噪声不是回归。容差只放到 1 个样本：差 2 个就一定报——真回归不会只差一个。
        // 代价写明白：1 个样本以内的真实差距会被这条容差藏住；对冲手段是 W1-2 的 seedRounds——样本量翻倍，容差自己减半
        // 20260908 ZJH SM 后续波 W1-1：bCompareToClassic 为 false 的用例整段跳过。这类用例两条引擎的参数是**刻意**
        // 不对等的（比如只给通用侧 maxDeformation，经典 API 根本没这个参数），比的不是同一件事，硬比只会得到一个
        // 必然的假红；但两条引擎的表和 CSV 照出，数据仍然留在报告里供人肉对照
        if (c.bCompareToClassic && mapByEngine.contains(QStringLiteral("classic")) && mapByEngine.contains(QStringLiteral("generic"))) {
            const EvalSummary& a = mapByEngine[QStringLiteral("classic")];
            const EvalSummary& b = mapByEngine[QStringLiteral("generic")];
            // 20260908 ZJH 容差用经典侧的样本数算：两条引擎跑的是同一批图（合成图在引擎循环之上一次性建好），
            // nPositives/nNegatives 必然相等，取哪一侧都一样，取基线侧是为了读起来就是「相对基线放一个样本」。
            // 分母为 0 时容差取 0：没有样本就没有「一个样本的余量」可言（检出率此时两侧都是 0，本来也不会触发）
            const double dTolDetect = a.nPositives > 0 ? 1.0 / static_cast<double>(a.nPositives) : 0.0;
            if (b.dDetectRate < a.dDetectRate - dTolDetect) {
                nExit = 2;
                lstGateLines << QStringLiteral("%1: 通用检出率 %2 低于经典 %3 超出 1 个样本的容差 %4")
                                    .arg(c.strName, num4(b.dDetectRate), num4(a.dDetectRate), num4(dTolDetect));
            }
            // 20260908 ZJH 负样本为 0 时这一条整个不比：误检率两侧都是 summarize 给的 0.0（分母为 0 的约定值），
            // 比出来的「都是 0、没劣化」是个没有信息的恒真判断，还会让人误以为这个用例真的验过误检
            if (a.nNegatives > 0) {
                const double dTolFalse = 1.0 / static_cast<double>(a.nNegatives);
                if (b.dFalsePosRate > a.dFalsePosRate + dTolFalse) {
                    nExit = 2;
                    lstGateLines << QStringLiteral("%1: 通用误检率 %2 高于经典 %3 超出 1 个样本的容差 %4")
                                        .arg(c.strName, num4(b.dFalsePosRate), num4(a.dFalsePosRate), num4(dTolFalse));
                }
            }
            // 20260908 ZJH 原来判的是 !isnan，改成 isfinite：dPos3Sigma 走的是标准差公式，理论上不会是 inf，但
            // 「非 NaN」并不排除 inf，而 inf 参与 ×1.05+0.01 之后的比较会得到一条没法解读的门槛行。要比就两边都得是有限数
            const double dTolPos = a.dPos3Sigma * 1.05 + 0.01;   // 相对 5% + 绝对 0.01 px：亚像素细化的实现差异量级
            if (std::isfinite(a.dPos3Sigma) && std::isfinite(b.dPos3Sigma) && b.dPos3Sigma > dTolPos) {
                nExit = 2;
                lstGateLines << QStringLiteral("%1: 通用位置 3σ %2 劣于经典 %3 超出 ×1.05+0.01 的容差上限 %4")
                                    .arg(c.strName, num4(b.dPos3Sigma), num4(a.dPos3Sigma), num4(dTolPos));
            }
        }
    }
    QFile fMd(cfg.strOutputDir + QStringLiteral("/summary.md"));
    if (fMd.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) { QTextStream ts(&fMd); ts << summaryMarkdown(vecAll, lstGateLines); }
    QJsonArray arr;
    for (const EvalSummary& s : vecAll) arr << summaryJson(s);
    QFile fJson(cfg.strOutputDir + QStringLiteral("/summary.json"));
    if (fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) fJson.write(QJsonDocument(arr).toJson());
    out << summaryMarkdown(vecAll, lstGateLines);
    if (pSummaries) *pSummaries = vecAll;
    return nExit;
}

int EvalRunner::runFile(const QString& strConfigPath, QTextStream& out) {
    EvalConfig cfg;
    QString strErr;
    if (!EvalConfig::load(strConfigPath, &cfg, &strErr)) { out << "config error: " << strErr << "\n"; return 1; }
    return run(cfg, quartz::foundation::Paths::pluginsTools(), out, nullptr);
}

}   // namespace quartz::app::eval
