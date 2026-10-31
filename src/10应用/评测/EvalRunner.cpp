// 20260907 ZJH SM Task 11：评测主循环实现——每个用例先训练两条引擎各一次，再分别跑自然/合成/负样本三类图，
// 每个 (case, engine) 落一份 CSV，全部跑完落 summary.md/summary.json，门槛判定与「通用不劣于经典」的无条件门槛都在这里
// 20260908 ZJH SM 后续波 W2-0（上一句的订正）：两处门槛的**判据**都已下沉到 EvalReport 的纯函数
// （gatePass 与 compareToClassic），本文件只剩「拿哪一份汇总跟哪一份比」「失败项怎么记进报告」「退出码怎么定」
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
    // 20261031 ZJH HALCON 算子出错时转成日志并返回假
    try {
        // 20261031 ZJH 键与值都包成 HTuple，命中全 HTuple 重载
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("seed_rand"), HalconCpp::HTuple(static_cast<Hlong>(nSeed)));
        return true;  // 20261031 ZJH 播种成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 播种失败
        // 20260908 ZJH 播种失败不能当没看见：整份评测的「可复现」承诺就靠这一行，静默继续等于悄悄退回旧的随机行为
        out << "set_system('seed_rand') 失败: " << e.ErrorMessage().Text() << "\n";
        return false;  // 20261031 ZJH 告诉调用方播种失败，评测应中止
    }
}

// 20260908 ZJH 收尾波 C1：整份配置只取一个种子——第一个真正生成合成样本的用例（nCount > 0）的 seed。
// 一个合成用例都没有时取 1（SynthSpec::nSeed 的缺省值）：此时没有 AddNoiseWhite 会被调用，取哪个常数都行，
// 关键是「不随时间变」；取常数而不是随机值，是为了让「没有合成样本」的配置也保持逐次可复现
// 20260908 ZJH SM 后续波 W2-0（上一句的适用范围订正）：合成图的播种已改成**每个用例用自己的 seed**，本函数
// 因此只剩一个用途——run() 起手那一次「兜底播种」，保证进程里第一次 HALCON 随机调用之前发生器就已确定，
// 不残留按系统时间自播的状态。它挑哪个用例的 seed 已不再影响任何一张合成图的内容
unsigned pickSeed(const EvalConfig& cfg) {
    // 20261031 ZJH 找第一个真的要生成合成样本的用例
    for (const EvalCase& c : cfg.vecCases)
        if (c.synth.nCount > 0) return c.synth.nSeed;
    return 1u;  // 20261031 ZJH 一个合成用例都没有：取缺省种子 1
}

// 20260908 ZJH SM 后续波 W2-0：原先这里还有一个 num4（4 位小数格式化），随「不劣于经典」的三条比较一起
// 搬进了 EvalReport.cpp 的匿名命名空间——本文件已无人调用它，留着就是一个必然触发 C4505 的死函数

}   // namespace

// 20261031 ZJH 评测主循环：逐用例训练各引擎、跑三类图、落 CSV 与汇总、判门槛，返回退出码（0 通过、1 出错、2 门槛未过）
int EvalRunner::run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries) {
    // 20260908 ZJH 收尾波 C1：播种排在整个 run() 的最前面——配置已经解析好（cfg 是入参），而下面任何一次
    // ReadImage/applySample 都还没发生，第一张合成图起就走确定序列
    // 20260908 ZJH SM 后续波 W2-0：这一次是**兜底**（理由见 pickSeed 上方）；每个用例合成前还会用它自己的
    // seed + 轮号再播一次，真正决定合成图内容的是那一次
    if (!seedHalconRand(pickSeed(cfg), out)) return 1;
    quartz::vision::ToolRegistry registry;  // 20261031 ZJH 算子注册表，通用引擎从这里建插件
    quartz::vision::PluginHost host;        // 20261031 ZJH 插件宿主，负责扫插件目录
    // 20260907 ZJH 只在真的要跑 generic 引擎时才扫插件目录：classic-only 的配置不依赖插件体系，跑不起来也不该因为
    // 插件目录不存在而报错——PluginHost::loadAll 本身目录不存在时返回 0，这里的 if 纯粹是省一次没必要的扫描
    if (cfg.lstEngines.contains(QStringLiteral("generic"))) host.loadAll(strPluginDir, registry);
    QString strErr;  // 20261031 ZJH 引擎工厂等环节带回的错误原因
    // 20261031 ZJH 建不出输出目录就直接失败
    if (!QDir().mkpath(cfg.strOutputDir)) { out << "cannot create " << cfg.strOutputDir << "\n"; return 1; }
    // 20260907 ZJH 工作目录：通用引擎训练落盘的 .ref.png/.gshm/.contours.hobj/.model.json/.clutter.hobj 全放这里，
    // 与 CSV/summary 分开，避免评测产物和中间训练资产混在 outputDir 根目录里
    const QString strWork = cfg.strOutputDir + QStringLiteral("/work");
    // 20260908 ZJH 修复轮 1 Minor 9：与上面 strOutputDir 同款检查——mkpath 失败（权限/磁盘满/路径含非法字符）
    // 不该被无视，静默继续只会让后面每一次训练落盘都莫名其妙地失败，报错信息离真正原因隔了好几层
    if (!QDir().mkpath(strWork)) { out << "cannot create " << strWork << "\n"; return 1; }
    QVector<EvalSummary> vecAll;  // 20261031 ZJH 全部（用例，引擎）的汇总
    QStringList lstGateLines;     // 20261031 ZJH 门槛未过项与查找出错等提示行
    int nExit = 0;                // 20261031 ZJH 退出码，门槛未过时改为 2
    // 20261031 ZJH 逐个用例评测
    for (const EvalCase& c : cfg.vecCases) {
        HalconCpp::HImage ref;    // 20261031 ZJH 本用例的参考图
        // 20261031 ZJH 读图失败时 HALCON 会抛异常
        try {
            // 20261031 ZJH 读参考图（相对图根目录）
            ref.ReadImage((cfg.strImageRoot + QLatin1Char('/') + c.strRef).toStdString().c_str());
            if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();   // 20260907 ZJH 形状匹配走灰度，彩色参考图先转一次
        } catch (HalconCpp::HException& e) {                       // 20261031 ZJH 参考图读不到
            // 20261031 ZJH 报出哪个用例读参考图失败
            out << c.strName << ": read ref failed: " << e.ErrorMessage().Text() << "\n";
            return 1;  // 20261031 ZJH 整份评测中止
        }
        // 20260907 ZJH 两条引擎的合成样本原点都取训练域矩形重心：评测不用掩模，矩形重心就是矩形几何中心 = 两条引擎
        // 实际训练时 HALCON 给这个矩形形状模型选的原点（无掩模时训练域重心与外接矩形重心重合）
        const double dOriginRow = (c.dR1 + c.dR2) / 2.0, dOriginCol = (c.dC1 + c.dC2) / 2.0;
        // 20261031 ZJH 按合成谱采样出全部合成样本（只算参数，还没出图）
        const QVector<SynthSample> vecSynth = generateSamples(c.synth, dOriginRow, dOriginCol);
        // 20261031 ZJH 展开自然样本的通配模式
        const QStringList lstNatural = EvalConfig::expandGlobs(cfg.strImageRoot, c.lstNatural);
        // 20261031 ZJH 展开负样本的通配模式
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
        QVector<const SynthSample*> vecSynthOk;  // 20261031 ZJH 与 vecSynthImg 一一对应的样本参数（只收合成成功的）
        // 20260908 ZJH 收尾波 C1：每个用例合成前再播一次同一个种子。只在 run() 开头播一次也能做到「整批跑两次相同」，
        // 但第 N 个用例拿到的噪声序列会取决于前 N−1 个用例一共消耗掉多少个随机数——改配置里任何一个用例的 count、
        // 或者只挑一个用例单独重跑，后面所有用例的噪声实现就全变了，跟整批跑的结果对不上。每个用例都从同一点重新
        // 开始，用例之间才彼此独立、可以单独复现
        // 20260908 ZJH SM 后续波 W1-2：多种子多轮之后，播种从「每个用例一次」细化到「每个用例的每一轮一次」，
        // 第 r 轮播 <本用例的 seed> + r —— 与 EvalSynth::generateSamples 给第 r 轮用的 mt19937 种子同一个式子，
        // 几何量与噪声实现这才是同一轮的一套。r == 0 时就是用例自己的 seed，所以 seedRounds == 1 的老配置行为一字不变。
        // vecSynth 是按轮首尾相接拼出来的（第 0 轮的全部样本、再第 1 轮……），所以只要 nRound 一变就重播一次
        // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 1）：基准种子从 nSeed（= pickSeed(cfg)，**第一个**合成用例
        // 的 seed）改成 c.synth.nSeed（**本用例**的 seed）。原先两者在「配置里所有用例的 seed 都一样」时才相等，
        // 而本配置每个用例的 seed 各不相同（board 1、metal-parts 2 …）——于是同一个用例的几何量播的是 2+r、
        // 噪声播的却是 1+r，「几何与噪声同源」这句注释与代码对不上。改用例自己的 seed 之后两者真正同源；
        // 代价是带 noiseSigma 且 seed ≠ 首个用例的两个用例（metal-parts、rings_and_nuts）的噪声实现会变一次，
        // 数字随之变动——本波要整体重跑并整表替换验收记录 §5，所以是重跑一次就收敛的一次性代价
        int nCurRound = 0;
        if (!seedHalconRand(c.synth.nSeed, out)) return 1;  // 20261031 ZJH 本用例第 0 轮用自己的种子播一次
        // 20261031 ZJH 逐个样本出合成图
        for (const SynthSample& s : vecSynth) {
            // 20261031 ZJH 进入新的一轮
            if (s.nRound != nCurRound) {
                nCurRound = s.nRound;                       // 20261031 ZJH 记下当前轮号
                // 20261031 ZJH 用本用例种子加轮号重新播种
                if (!seedHalconRand(c.synth.nSeed + static_cast<unsigned>(nCurRound), out)) return 1;
            }
            // 20261031 ZJH 合成时 HALCON 可能抛异常
            try {
                vecSynthImg << applySample(ref, s, c);  // 20261031 ZJH 出这张合成图
                vecSynthOk << &s;                       // 20261031 ZJH 合成成功才记下它的样本参数
            } catch (HalconCpp::HException& e) {        // 20261031 ZJH 这一张合成失败
                // 20261031 ZJH 记一行日志后跳过，不影响其余样本
                out << c.strName << ": synth " << s.nRound << "-" << s.nIndex << " 合成失败: " << e.ErrorMessage().Text() << "\n";
            }
        }
        QMap<QString, EvalSummary> mapByEngine;  // 20261031 ZJH 每条引擎的汇总，供「通用不劣于经典」对比
        // 20261031 ZJH 逐条引擎跑本用例
        for (const QString& strEngine : cfg.lstEngines) {
            // 20261031 ZJH 按引擎名建引擎
            std::unique_ptr<IEvalEngine> pEngine = makeEngine(strEngine, registry, &strErr);
            // 20261031 ZJH 建不出引擎
            if (!pEngine) {
                out << strErr << "\n";  // 20261031 ZJH 先报出原因
                // 20260908 ZJH 修复轮 1 Minor 8：generic 引擎创建失败最常见的原因是插件目录扫描没找到/指纹校验不通过，
                // PluginHost::records() 才知道具体是哪个 DLL、被拒的原因；只打"没有 ShapeMatch 算子"一行，现场排查
                // 时没有任何线索能往下查
                if (strEngine == QStringLiteral("generic")) {
                    // 20261031 ZJH 逐个没加载成功的插件报出文件与原因
                    for (const quartz::vision::PluginRecord& rec : host.records())
                        if (!rec.bLoaded) out << "  plugin " << rec.strFile << ": " << rec.strReason << "\n";
                }
                return 1;  // 20261031 ZJH 整份评测中止
            }
            QElapsedTimer t; t.start();  // 20261031 ZJH 训练计时开始
            // 20261031 ZJH 训练失败就整份评测中止
            if (!pEngine->train(ref, c, strWork, &strErr)) { out << c.strName << "/" << strEngine << ": train failed: " << strErr << "\n"; return 1; }
            // 20261031 ZJH 报出训练耗时
            out << c.strName << "/" << strEngine << ": trained in " << t.elapsed() << " ms\n";
            QVector<EvalRow> rows;       // 20261031 ZJH 本（用例，引擎）的全部行
            // 20260908 ZJH 修复轮 1 Minor 6/7：这一个 (case, engine) 组合里 find() 报错的次数；出错那一次的
            // "耗时"多半是异常处理提前返回，不代表真实查找耗时，选择"最简单又一致"的处理方式——不计时（dTimeMs
            // 保持 EvalRow 缺省值 0），而不是仍然记一个会污染 mean/P95 的数字；报错次数跑完这个引擎后追加一行
            // 提示到 lstGateLines（纯信息性，不改变 nExit——find 报错已经通过 hit.bFound==false 计入检出率了，
            // 门槛判定不需要重复反映一遍）
            int nFindErrors = 0;
            // 20260907 ZJH 三类图（自然/合成/负样本）共用同一段“跑一张图、记一行”的逻辑，用 lambda 抽出来避免复制三遍；
            // pS 非空时把合成样本的解析真值一并填进这一行，供后续 summarize() 算位置/角度/缩放误差
            auto runOne = [&](const HalconCpp::HImage& img, const QString& strImage, const char* szKind, const SynthSample* pS) {
                EvalRow r;  // 20261031 ZJH 本张图的记录行
                // 20261031 ZJH 填用例、引擎、图名、样本种类
                r.strCase = c.strName; r.strEngine = strEngine; r.strImage = strImage; r.strKind = QLatin1String(szKind);
                // 20261031 ZJH 合成样本：填真值（位置、角度、缩放）
                if (pS) { r.dTruthRow = pS->dTruthRow; r.dTruthCol = pS->dTruthCol; r.dTruthAngle = pS->dRotDeg; r.dTruthScale = pS->dScale; }
                EvalHit hit;  // 20261031 ZJH 本次查找结果
                QElapsedTimer tf; tf.start();                      // 20261031 ZJH 查找计时开始
                const bool bOk = pEngine->find(img, &hit, &strErr);  // 20261031 ZJH 跑一次查找
                // 20261031 ZJH 查找出错：报一行并计数
                if (!bOk) { out << "  find error on " << strImage << ": " << strErr << "\n"; ++nFindErrors; }
                r.dTimeMs = bOk ? tf.nsecsElapsed() / 1e6 : 0.0;   // 20260908 ZJH Minor 6/7：出错的这一次不计时
                // 20260908 ZJH SM 后续波 W1-4：光把 dTimeMs 记 0 还不够——0 照样会被 summarize 当成一次「极快的
                // 查找」算进 mean/P95，报错越多耗时看着越好。打上 bError，让 summarize 把这一行整个从耗时统计里剔掉
                r.bError = !bOk;
                // 20261031 ZJH 是否找到、找到几个
                r.bFound = hit.bFound; r.nCount = hit.nCount;
                // 20261031 ZJH 实测位置与角度
                r.dRow = hit.dRow; r.dCol = hit.dCol; r.dAngle = hit.dAngleDeg;
                // 20261031 ZJH 实测缩放、分数与杂波得分
                r.dScaleRow = hit.dScaleRow; r.dScaleCol = hit.dScaleCol; r.dScore = hit.dScore; r.dClutter = hit.dClutter;
                rows << r;  // 20261031 ZJH 收进本组合的记录
            };
            // 20260908 ZJH 修复轮 1 Minor 10：自然图与负样本图除了 kind 标签外，读图→坏图跳过→记一行三步完全一样，
            // 抽成一个 lambda 消掉重复；合成图已经在上面按用例统一建好（Important 1+2），这里直接迭代现成的图
            auto runGroup = [&](const QStringList& lst, const char* szKind) {
                // 20261031 ZJH 逐张读图并跑一次
                for (const QString& f : lst) {
                    HalconCpp::HImage img;  // 20261031 ZJH 本张图
                    // 20261031 ZJH 读图失败时 HALCON 会抛异常
                    try {
                        // 20261031 ZJH 读图（相对图根目录）
                        img.ReadImage((cfg.strImageRoot + QLatin1Char('/') + f).toStdString().c_str());
                        if (img.CountChannels() > 1) img = img.Rgb1ToGray();  // 20261031 ZJH 彩色图先转灰度
                    } catch (HalconCpp::HException&) { continue; }   // 20260907 ZJH 读不到就跳过这一张，不让一张坏图拖垮整份评测
                    runOne(img, f, szKind, nullptr);  // 20261031 ZJH 记一行，自然与负样本没有真值
                }
            };
            runGroup(lstNatural, "natural");          // 20261031 ZJH 跑自然样本
            // 20260908 ZJH SM 后续波 W1-2：image 列写 synth-<轮>-<全局序号>。带上轮号，是因为多轮之后「第 12 个
            // 样本」这种说法已经不够定位——要复现某一张合成图，得知道它是第几轮（哪个种子）生成的
            for (int i = 0; i < vecSynthImg.size(); ++i)
                runOne(vecSynthImg[i], QStringLiteral("synth-%1-%2").arg(vecSynthOk[i]->nRound).arg(vecSynthOk[i]->nIndex), "synthetic", vecSynthOk[i]);
            runGroup(lstNeg, "negative");  // 20261031 ZJH 跑负样本
            // 20261031 ZJH 有查找出错就在报告里记一行提示（不改退出码）
            if (nFindErrors > 0) lstGateLines << QStringLiteral("%1/%2: %3 次查找出错").arg(c.strName, strEngine).arg(nFindErrors);
            // 20261031 ZJH 本（用例，引擎）的 CSV：用例名-引擎名.csv
            QFile fCsv(cfg.strOutputDir + QLatin1Char('/') + c.strName + QLatin1Char('-') + strEngine + QStringLiteral(".csv"));
            // 20261031 ZJH 能打开才写，覆盖旧文件
            if (fCsv.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                QTextStream ts(&fCsv);  // 20261031 ZJH 文本流写 CSV
                ts << csvHeader() << "\n";  // 20261031 ZJH 先写表头
                for (const EvalRow& r : rows) ts << csvLine(r) << "\n";  // 20261031 ZJH 逐行写记录
            }
            const EvalSummary s = summarize(c.strName, strEngine, rows);  // 20261031 ZJH 汇总本组合的全部行
            mapByEngine.insert(strEngine, s);  // 20261031 ZJH 按引擎名存起来，供对比
            vecAll << s;                       // 20261031 ZJH 收进全部汇总
            QStringList lstFail;               // 20261031 ZJH 门槛未过项
            // 20260907 ZJH 只对 generic 引擎跑配置里的 gates 段：classic 是评测基线，不该被 gates 卡；generic 才是
            // 真正要交付验收的那条路径
            // 20260908 ZJH SM 后续波 W1-1：用例写了自己的 gates 就用它，否则落回全局 gates。整段覆盖而不是逐键
            // 合并——图集难度差得远（规整板卡 vs 细长笔杆），一条全局线要么松到卡不住难例、要么紧到误杀易例；
            // 逐键合并则会让「只想放宽检出率」的用例悄悄继承全局其余三条，读配置的人分不清哪条在生效
            const EvalGates& gates = c.gates.bSet ? c.gates : cfg.gates;
            // 20261031 ZJH 只对通用引擎判门槛，未过就记下
            if (strEngine == QStringLiteral("generic") && !gatePass(s, gates, &lstFail)) {
                nExit = 2;  // 20261031 ZJH 退出码改为门槛未过
                // 20261031 ZJH 未过项加用例名前缀记进报告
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
            // 20260908 ZJH SM 后续波 W2-0（W1 评审 Important）：三条比较连同容差公式与文案整段搬进了
            // EvalReport::compareToClassic（纯函数，能对着构造好的 EvalSummary 单测边界）。这里只剩「谁跟谁比」
            // 与「怎么记进报告」：文案前缀 c.strName 由本处统一加，与上面 gatePass 的失败项写法完全一致
            QStringList lstWorse;  // 20261031 ZJH 「不劣于经典」的未过项
            // 20261031 ZJH 通用对比经典，有劣化就记下
            if (!compareToClassic(mapByEngine[QStringLiteral("generic")], mapByEngine[QStringLiteral("classic")], &lstWorse)) {
                nExit = 2;         // 20261031 ZJH 退出码改为门槛未过
                // 20261031 ZJH 未过项加用例名前缀记进报告
                for (const QString& l : lstWorse) lstGateLines << c.strName + QStringLiteral(": ") + l;
            }
        }
    }
    QFile fMd(cfg.strOutputDir + QStringLiteral("/summary.md"));  // 20261031 ZJH 汇总 Markdown 文件
    // 20261031 ZJH 能打开才写汇总表与门槛行
    if (fMd.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) { QTextStream ts(&fMd); ts << summaryMarkdown(vecAll, lstGateLines); }
    QJsonArray arr;  // 20261031 ZJH 汇总的 JSON 数组
    for (const EvalSummary& s : vecAll) arr << summaryJson(s);    // 20261031 ZJH 逐个汇总转 JSON
    QFile fJson(cfg.strOutputDir + QStringLiteral("/summary.json"));  // 20261031 ZJH 汇总 JSON 文件
    // 20261031 ZJH 能打开才写
    if (fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) fJson.write(QJsonDocument(arr).toJson());
    out << summaryMarkdown(vecAll, lstGateLines);                     // 20261031 ZJH 汇总表也打到输出流
    if (pSummaries) *pSummaries = vecAll;  // 20261031 ZJH 需要时把全部汇总交回调用方
    return nExit;  // 20261031 ZJH 返回退出码
}

// 20261031 ZJH 命令行入口：读配置文件后跑评测，插件目录用缺省位置
int EvalRunner::runFile(const QString& strConfigPath, QTextStream& out) {
    EvalConfig cfg;  // 20261031 ZJH 评测配置
    QString strErr;  // 20261031 ZJH 读配置的错误原因
    // 20261031 ZJH 配置读不了就报错，退出码 1
    if (!EvalConfig::load(strConfigPath, &cfg, &strErr)) { out << "config error: " << strErr << "\n"; return 1; }
    // 20261031 ZJH 用缺省插件目录跑评测
    return run(cfg, quartz::foundation::Paths::pluginsTools(), out, nullptr);
}

}   // namespace quartz::app::eval
