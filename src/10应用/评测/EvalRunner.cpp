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

int EvalRunner::run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries) {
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
        for (const SynthSample& s : vecSynth) {
            try {
                vecSynthImg << applySample(ref, s, c);
                vecSynthOk << &s;
            } catch (HalconCpp::HException& e) {
                out << c.strName << ": synth " << s.nIndex << " 合成失败: " << e.ErrorMessage().Text() << "\n";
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
            for (int i = 0; i < vecSynthImg.size(); ++i)
                runOne(vecSynthImg[i], QStringLiteral("synth-%1").arg(vecSynthOk[i]->nIndex), "synthetic", vecSynthOk[i]);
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
            if (strEngine == QStringLiteral("generic") && !gatePass(s, cfg.gates, &lstFail)) {
                nExit = 2;
                for (const QString& l : lstFail) lstGateLines << c.strName + QStringLiteral(": ") + l;
            }
        }
        // 20260907 ZJH 无条件门槛（spec §7.3）：通用不劣于经典。浮点噪声给 5% + 0.01 px 的余量，检出率/误检率不给余量——
        // 这两个是计数比值，同一批样本上两条引擎理应给出完全确定的对比，没有"噪声"这一说
        if (mapByEngine.contains(QStringLiteral("classic")) && mapByEngine.contains(QStringLiteral("generic"))) {
            const EvalSummary& a = mapByEngine[QStringLiteral("classic")];
            const EvalSummary& b = mapByEngine[QStringLiteral("generic")];
            if (b.dDetectRate < a.dDetectRate) {
                nExit = 2;
                lstGateLines << QStringLiteral("%1: 通用检出率 %2 低于经典 %3").arg(c.strName).arg(b.dDetectRate).arg(a.dDetectRate);
            }
            if (b.dFalsePosRate > a.dFalsePosRate) {
                nExit = 2;
                lstGateLines << QStringLiteral("%1: 通用误检率 %2 高于经典 %3").arg(c.strName).arg(b.dFalsePosRate).arg(a.dFalsePosRate);
            }
            if (!std::isnan(a.dPos3Sigma) && !std::isnan(b.dPos3Sigma) && b.dPos3Sigma > a.dPos3Sigma * 1.05 + 0.01) {
                nExit = 2;
                lstGateLines << QStringLiteral("%1: 通用位置 3σ %2 劣于经典 %3").arg(c.strName).arg(b.dPos3Sigma).arg(a.dPos3Sigma);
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
