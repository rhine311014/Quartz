// 20261011 ZJH Q2c-T8：模板制作页控制器的用例（设计 §5–§7）。真方案 + 真注册表 + 临时 recipes 目录 + 假评估器（作业线程上按
// 「是不是候选（参考图带版本标签）× 是不是样本（灰度 100）」给分，能切成「候选在样本上找不到」）。
// 钉：缺省图像来源、换图评估、草稿与状态字、训练通过（一批写、v1 原有 + v2、审计一条、候选文件留着）、训练不过（参数不动、候选删光、
// 记最近一次回测、审计、草稿留着）、撤回（回到那一版、不新增版本；文件被改拒绝）、查找期参数、权限、忙时拒、多模板增删。
// 20261102 ZJH U2 删 BV：BV 分品种与拷贝、取图变换只读的用例随功能一起删了。
#include <doctest/doctest.h>
#include "Logger.h"
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateEval.h"
#include "TemplateList.h"
#include "I18n.h"   // 20261011 ZJH Q2c 评审 F15：装英文译文，看审计是不是照旧中文
#include "TemplateVersions.h"   // 20261011 ZJH Q2c 评审 F6：读版本里的文件指纹
#include "TemplatePageController.h"
#include "MaskPaint.h"   // 20261104 ZJH P5-6：maskRegionArea
#include "ToolRegistry.h"
#include "UndoSession.h"   // 20261025 ZJH P2-b4b：方案会话的撤销栈
#include "TemplateBundle.h"   // 20261111 ZJH S3c：BundleContent（装包用例直接喂控制器）
#include "TemplateAccess.h"   // 20261031 ZJH 审核 P3e：templateEvalTempDir（离线评估临时目录，控制器析构时删）
#include "AsmTrunk.h"         // 20261105 ZJH P6-2 assembly::applyPositionTable：几何定位用例建位置工位
#include "AssemblyDef.h"      // 20261105 ZJH P6-2 assembly::AssemblyDef / storeAssemblyDef
#include "AsmMarkChain.h"     // 20261110 ZJH Mark 工具链走查：asmMarkChainAdd
#include "RoiBase.h"          // 20261110 ZJH roiFromBase / roiToBase
#include "BaseTransform.h"    // 20261110 ZJH abi::homToTuple

#include <HalconCpp.h>
#include <QProcess>   // 20261031 ZJH 审核 P3e：mklink /J 建联接点
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>   // 20261102 ZJH 删 BV 时一并删掉了，自动参数那条（extra 里的数组）还要用
#include <QJsonDocument>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSignalSpy>
#include <QFile>
#include <QImage>   // 20261111 ZJH 评审 G1：列目录用例写小图
#include <QJsonObject>
#include <QMutex>
#include <QRegularExpression>   // 20261104 ZJH P5-6b：认涂抹预览的临时文件名
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <algorithm>   // 20261026 ZJH P2-t1：行表里找一行
#include <atomic>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace HalconCpp;

namespace {
ToolRegistry& ctlReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
QVariantMap ctlRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 一张灰度为 nGray 的图（训练图 / 当前帧 50，样本 100）
HImage grayImage(int nGray) {
    HImage img;
    img.GenImageConst("byte", 64, 64);
    return img.ScaleImage(0.0, static_cast<double>(nGray));
}
// 20261011 ZJH 假评估器的剧本（作业线程上读，原子量）
struct FakeScript {
    std::atomic_int  nCalls{0};                    // 被叫了几次
    std::atomic_bool bCandFailOnSamples{false};    // 候选在样本上找不到（退步）
    std::atomic_int  nSleepMs{0};                  // 每次评估睡多久（拉长作业，测忙时拒）
    std::atomic_bool bThrow{false};                // 20261011 ZJH Q2c 评审 F5：评估时抛异常（插件训练炸了）
    std::atomic_bool bCandNaNOnSamples{false};     // 20261102 ZJH Q2c 评审 F12：候选在样本上给 NaN 分（找不到时可能就是 NaN）
    std::atomic_bool bNarrowMiss{false};           // 20261102 ZJH 第 1 刀 A5：线上版本在查找范围里找不到、全角度才找到（件转到 −13.2°）
    std::atomic_int  nWideCalls{0};                // 20261102 ZJH 第 1 刀 A5：全角度评估被叫了几次
    std::atomic_bool bTwin{false};                 // 20261106 ZJH 现场简化 P1b：图上还有一处一样的（收集实例时交回两个）
    std::atomic_bool bTwinLow{false};              // 20261106 ZJH 现场简化 P1b：还有一处，但分数在门限下（0.30）
    std::atomic_bool bMissAll{false};              // 20261106 ZJH 现场简化 P1b：线上版本怎么找都找不到（分数 0）
    // 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：线上版本找到的位置（行、列；NaN = 不报位置）
    std::atomic<double> dFoundRow{std::numeric_limits<double>::quiet_NaN()};
    std::atomic<double> dFoundCol{std::numeric_limits<double>::quiet_NaN()};
    std::atomic_int  nFoundCount{0};               // 20261112 ZJH 用户走查现象 E：线上版本在这张图上找到几个实例（0 = 不报个数，同改前）
    std::atomic_bool bHoldMulti{false};            // 20261112 ZJH P1b B3：收集实例的评估（多找那一次）先不回——造「多找还没回来」的窗口；用例自己放开
    std::atomic_int  nMultiCalls{0};               // 20261106 ZJH 现场简化 P1b：收集实例的评估被叫了几次
    std::atomic_int  nLastCollect{0};              // 20261111 ZJH 评审 S2：最近一次评估收到的 nCollectInstances（「0 = 全部」的收集上限核它）
    QMutex           mutex;                        // 20261011 ZJH Q2c 评审 F6：护下面这张表（作业线程写、用例读）
    QStringList      lstModelFiles;                // 20261011 ZJH Q2c 评审 F6：评估收到的 modelFile 覆盖
    // 20261015 ZJH Q12c 评审 B-I4：每次评估看到了什么（节点、目标里那一份的参考图、是不是候选、图的平均灰度）；mutex 护
    struct Seen {
        QString strNode;   // 20261015 ZJH 目标节点
        QString strRef;    // 20261015 ZJH 目标里那一份的参考图
        bool    bCand;     // 20261015 ZJH 是不是候选（参考图带版本标签）
        double  dGray;     // 20261015 ZJH 图的平均灰度
    };
    QVector<Seen>    vecSeen;                      // 20261015 ZJH 按先后
};
// 20261011 ZJH 目标里候选的参考图：单份看 refImage；多模板看启用的那一份
QString candidateRefOf(const EvalTarget& t) {
    if (t.overrides.contains(keyTemplates())) {
        for (const TemplateItem& it : parseTemplates(t.overrides.value(keyTemplates()).toString())) {
            if (it.bOn) return it.strRefImage;
        }
    }
    return t.overrides.value(QStringLiteral("refImage")).toString();
}
class FakeEvaluator : public ITemplateEvaluator {
public:
    explicit FakeEvaluator(std::shared_ptr<FakeScript> p) : m_p(std::move(p)) {}
    EvalOutcome evaluate(const EvalTarget& t, const HImage& img) override {
        ++m_p->nCalls;
        m_p->nLastCollect = t.nCollectInstances;   // 20261111 ZJH 评审 S2：记下这一次的收集上限
        if (m_p->nSleepMs.load() > 0) QThread::msleep(static_cast<unsigned long>(m_p->nSleepMs.load()));
        // 20261112 ZJH P1b B3：多找那一次（要收集实例）被用例按住时在这里等，最多 20 s（用例忘了放开也不会卡死作业线程）
        for (int i = 0; t.nCollectInstances > 1 && m_p->bHoldMulti.load() && i < 4000; ++i) QThread::msleep(5);   // 20261112 ZJH P1c：只按住多找（收 4 个）；「测试」的主评估只收 1 个，不按
        if (m_p->bThrow.load()) throw std::runtime_error("plugin training blew up");   // 20261011 ZJH Q2c 评审 F5
        if (t.overrides.contains(QStringLiteral("modelFile"))) {   // 20261011 ZJH Q2c 评审 F6：记下这一回让节点把模型写到哪
            QMutexLocker l(&m_p->mutex);
            m_p->lstModelFiles << t.overrides.value(QStringLiteral("modelFile")).toString();
        }
        EvalOutcome o;
        o.bRan = true;
        const bool bCand = candidateRefOf(t).contains(QStringLiteral(".v"));   // 20261011 ZJH 候选的参考图带版本标签
        double dMean = 0.0;
        HTuple htDev;
        dMean = img.Intensity(img, &htDev).D();   // 20261011 ZJH 整幅平均灰度：样本 100、训练图 / 当前帧 50
        const bool bSample = dMean > 90.0;
        {
            QMutexLocker l(&m_p->mutex);   // 20261015 ZJH Q12c 评审 B-I4：记下这一次
            m_p->vecSeen.push_back(FakeScript::Seen{t.strNode, candidateRefOf(t), bCand, dMean});
        }
        o.dScore = (bCand && bSample && m_p->bCandFailOnSamples.load()) ? 0.3 : 0.92;
        if (bCand && bSample && m_p->bCandNaNOnSamples.load()) o.dScore = std::numeric_limits<double>::quiet_NaN();   // 20261011 ZJH Q2c 评审 F12
        if (m_p->bNarrowMiss.load() && !bCand) {   // 20261102 ZJH 第 1 刀 A5：线上那一次找不到，角度窗放到整圈那一次找得到
            const bool bWide = t.overrides.value(QStringLiteral("angleExtent")).toDouble() >= 360.0;   // 20261102 ZJH 是不是全角度那一次
            if (bWide) ++m_p->nWideCalls;
            o.dScore = bWide ? 0.9 : 0.0;
            o.nCount = bWide ? 1 : 0;
            o.dAngleDeg = bWide ? -13.2 : std::numeric_limits<double>::quiet_NaN();
        }
        if (m_p->bMissAll.load() && !bCand) o.dScore = 0.0;   // 20261106 ZJH 现场简化 P1b：线上版本怎么找都找不到
        o.bFound = o.dScore >= t.dThreshold;
        o.dY = m_p->dFoundRow.load();   // 20261110 ZJH 找到的位置（没设 = NaN）
        o.dX = m_p->dFoundCol.load();
        if (m_p->nFoundCount.load() > 0) o.nCount = m_p->nFoundCount.load();   // 20261112 ZJH 现象 E：找到的个数（多于一个 = 图上不止一件）
        // 20261106 ZJH 现场简化 P1b：要收集实例时交回各实例（按分数从高到低）；bTwin = 图上还有一处一样的
        if (t.nCollectInstances > 0) {
            ++m_p->nMultiCalls;
            o.vecInstances = {EvalOutcome::Instance{20.0, 15.0, 0.92}};
            if (m_p->bTwin.load()) o.vecInstances.push_back(EvalOutcome::Instance{20.0, 45.0, 0.90});
            if (m_p->bTwinLow.load()) o.vecInstances.push_back(EvalOutcome::Instance{20.0, 45.0, 0.30});
        }
        return o;
    }

private:
    std::shared_ptr<FakeScript> m_p;
};
// 20261011 ZJH 审计收集（同 TestTemplateAccess）
struct CtlAuditCapture {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    explicit CtlAuditCapture(const QString& strDir) : strLogDir(strDir) {
        QDir().mkpath(strLogDir);
        foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = strLogDir;
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~CtlAuditCapture() { foundation::Logger::instance().resetForTests(); }
    QStringList auditLines(const QString& strKey) {
        REQUIRE(foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strLogDir;
    std::shared_ptr<MemorySink> pMem;
};
// 20261011 ZJH 等一个信号（最多 nMs）
template <typename Signal>
bool waitSignal(TemplatePageController* p, Signal sig, int nMs = 30000) {
    QEventLoop loop;
    bool bGot = false;
    QObject::connect(p, sig, &loop, [&]() {
        bGot = true;
        loop.quit();
    });
    QTimer::singleShot(nMs, &loop, &QEventLoop::quit);
    loop.exec();
    return bGot;
}
// 20261112 ZJH P1b I5：等训练结束并取它「生效没有」（trainFinished 的参数）；最多 nMs
bool waitTrainFinished(TemplatePageController* p, bool* pOk, int nMs = 30000) {
    QEventLoop loop;
    bool bGot = false;
    QObject::connect(p, &TemplatePageController::trainFinished, &loop, [&](bool bOk) {
        bGot = true;
        if (pOk) *pOk = bOk;
        loop.quit();
    });
    QTimer::singleShot(nMs, &loop, &QEventLoop::quit);
    loop.exec();
    return bGot;
}
// 20261011 ZJH Q2c 评审：推事件循环直到作业与控制器都空闲（最多 nMs）
// 20261015 ZJH Q12c-T5：连 IO 线程一起等（写候选、存图，以及作废之后由 IO 线程删的候选文件）
bool waitIdle(TemplatePageController* p, int nMs = 30000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!p->busy() && (!p->job() || !p->job()->busy()) && p->ioIdle() && !p->savingImage()) return true;
    }
    return false;
}
// 20261015 ZJH Q12c-T5：推事件循环直到写候选那一段过去（回测已开跑或已排着；最多 nMs）
bool waitWritten(TemplatePageController* p, int nMs = 10000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (!p->writingCandidate()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return !p->writingCandidate();
}
// 20261011 ZJH 检测工位一套：图像源 → 形状匹配（参考图 assets/工位1/形状匹配.ref.png，灰度 50）；两张样本（灰度 100）
struct CtlRig {
    QTemporaryDir tmp;
    QString strRecipes;
    Solution sol;
    std::shared_ptr<FakeScript> pScript = std::make_shared<FakeScript>();
    bool bPermit = true;
    QString strUser = QStringLiteral("工程师甲");   // 20261011 ZJH Q2c 评审 F14：此刻的登录人（用例中途可换）
    std::function<void()> fnInPermit;                // 20261011 ZJH Q2c 评审 F11：权限框开着时发生的事（嵌套事件循环里回测回来重列清单）
    QStringList lstSamples;
    int nReplay = 0;            // 20261011 ZJH Q2c 评审 F13：样本里回放 / 仿真图张数
    QString strSampleProblem;   // 20261011 ZJH Q2c 评审 F13：记录库取不到样本的原因
    std::unique_ptr<CtlAuditCapture> pAudit;
    std::unique_ptr<TemplatePageController> pCtl;
    const QString strKey = QStringLiteral("工位1/形状匹配");
    HImage hoCurrent = grayImage(50);   // 20261106 ZJH 现场简化 P2：当前帧（用例可换成带形状的图）
    // 20261106 ZJH 现场简化 P4「测试」拍一张：构造时 bGrabHook 真才接（接了就转给它；用例自己填）
    std::function<bool(const QString&, std::function<void(const abi::FramePtr&, const QString&)>, QString*)> fnGrab;
    // 20261110 ZJH bRealEval：用真评估器（真插件训练 / 匹配；训练摘要里才有定位点）
    explicit CtlRig(bool bGrabHook = false, bool bRealEval = false) {
        REQUIRE(tmp.isValid());
        strRecipes = tmp.path() + QStringLiteral("/recipes");
        pAudit = std::make_unique<CtlAuditCapture>(tmp.path() + QStringLiteral("/logs"));
        sol = Solution::makeEmpty(QStringLiteral("控制器"));
        StationDef st;
        st.strName = QStringLiteral("工位1");
        FlowNode src;
        src.strName = QStringLiteral("图像源");
        src.strType = QStringLiteral("ImageSource");
        FlowNode sm;
        sm.strName = QStringLiteral("形状匹配");
        sm.strType = QStringLiteral("ShapeMatch");
        sm.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png"));
        sm.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
        st.flow.nodes << src << sm;
        st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")};
        sol.stations.push_back(st);
        QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
        grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.png")).toStdString().c_str());
        QDir().mkpath(tmp.path() + QStringLiteral("/data"));
        for (int i = 0; i < 2; ++i) {
            const QString s = tmp.path() + QStringLiteral("/data/NG_%1.png").arg(i);
            grayImage(100).WriteImage("png", 0, s.toStdString().c_str());
            lstSamples << s;
        }
        TemplatePageHooks h;
        h.fnRecentImages = [this](const QString&, int, bool bNgOnly) {
            RecentSamples r;   // 20261011 ZJH Q2c 评审 F13：带上来历
            if (strSampleProblem.isEmpty()) r.lstPaths = bNgOnly ? QStringList{lstSamples.first()} : lstSamples;
            r.nReplay = nReplay;
            r.strProblem = strSampleProblem;
            return r;
        };
        h.fnCurrentFrame = [this](const QString&) {
            auto p = std::make_shared<abi::Frame>();
            p->hoImage = hoCurrent;   // 20261106 ZJH 现场简化 P2：用例可换（缺省灰 50）
            return p;
        };
        h.fnPermitEdit = [this]() {
            if (fnInPermit) fnInPermit();   // 20261011 ZJH Q2c 评审 F11
            return bPermit;
        };
        h.fnUser = [this]() { return strUser; };
        const std::shared_ptr<FakeScript> pS = pScript;
        h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
        if (bRealEval) h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<LocalTemplateEvaluator>(ctlReg())); };
        h.strRecipesDir = strRecipes;
        if (bGrabHook) {   // 20261106 ZJH 现场简化 P4
            h.fnGrabFrame = [this](const QString& strSt, std::function<void(const abi::FramePtr&, const QString&)> fnDone, QString* pErr) {
                return fnGrab && fnGrab(strSt, std::move(fnDone), pErr);
            };
        }
        pCtl = std::make_unique<TemplatePageController>(sol, ctlReg(), h);
        pCtl->refresh();
    }
    QString refImage() const { return sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("refImage")).toString(); }
    // 20261011 ZJH 资产目录里带版本标签的文件
    QStringList taggedFiles() const {
        QStringList lst;
        QDirIterator it(strRecipes + QStringLiteral("/assets/工位1"), QDir::Files);
        while (it.hasNext()) {
            const QString f = QFileInfo(it.next()).fileName();
            if (f.contains(QStringLiteral(".v1-")) || f.contains(QStringLiteral(".v2-")) || f.contains(QStringLiteral(".v3-"))) lst << f;
        }
        return lst;
    }
};
}   // namespace

TEST_CASE("Q2c-T8 控制器：缺省训练图、换图评估回来、状态字「未登记」；当前帧与最近一张 NG 图") {
    CtlRig rig;
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 1);
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->imageSource() == TplImageSource::Train);   // 20261011 ZJH 有训练图就看训练图
    CHECK(rig.pCtl->image().IsInitialized());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    CHECK(rig.pCtl->lastEval().bRan);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));   // 20261011 ZJH 训过、没有版本记录
    CHECK(rig.pCtl->onlineVersion() == 0);
    rig.pCtl->setImageSource(TplImageSource::Current);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("当前帧")));
    rig.pCtl->setImageSource(TplImageSource::LatestNg);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("NG_0")));
}

TEST_CASE("Q2c-T8 控制器：改框进草稿「已改未训练」；放弃回到线上") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("已改未训练"));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 44.0);
    rig.pCtl->discardDraft();
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 40.0);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));
}

TEST_CASE("Q2c-T8 控制器：训练通过——一批写参数、v1 原有 + v2、审计一条、候选文件留着、草稿清掉") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.refImage().contains(QStringLiteral(".v2-")));   // 20261011 ZJH 第一次经本页生效：原有那份是 v1，新的是 v2
    CHECK(QFile::exists(rig.strRecipes + QLatin1Char('/') + rig.refImage()));
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].nVersion == 2);   // 20261011 ZJH 新到旧
    CHECK(rows[0].bOnline);
    CHECK(rows[1].nVersion == 1);
    CHECK(rows[1].strNote.contains(QStringLiteral("原有")));
    CHECK(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("v2"));
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效 v2")).size() == 1);
}

TEST_CASE("Q2c-T8 控制器：训练不过——参数不动、候选删光、记最近一次回测、审计、草稿留着") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    rig.pScript->bCandFailOnSamples = true;   // 20261011 ZJH 线上版本在样本上找得到、候选找不到 = 退步
    const QString strBefore = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.refImage() == strBefore);
    CHECK(rig.taggedFiles().isEmpty());   // 20261011 ZJH 候选文件删光
    const QJsonObject last = rig.pCtl->lastBacktest();
    CHECK_FALSE(last.value(QStringLiteral("pass")).toBool());
    CHECK(last.value(QStringLiteral("reason")).toString().contains(QStringLiteral("旧版本找得到")));
    CHECK(rig.pCtl->versionRows().isEmpty());   // 20261011 ZJH 没生效：不登记任何版本
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("回测未过"));   // 20261011 ZJH Q2c 评审 F23：规格 §7 的状态字（原来写「已改未训练」）
    CHECK(rig.pAudit->auditLines(QStringLiteral("重训未生效")).size() == 1);
}

TEST_CASE("Q2c-T8 控制器：撤回回到那一版、不新增版本；文件被改拒绝撤回") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const QString strOrig = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::revertFinished));
    CHECK(rig.refImage() == strOrig);
    CHECK(rig.pCtl->onlineVersion() == 1);
    CHECK(rig.pCtl->versionRows().size() == 2);   // 20261011 ZJH 撤回不新增版本
    CHECK(rig.pAudit->auditLines(QStringLiteral("撤回到 v1")).size() == 1);
    // 20261011 ZJH v2 的参考图被人改过：拒绝撤回到 v2，方案不动
    QString strV2Ref;   // 20261011 ZJH v2 的参考图（带 .v2- 标签的那张）
    {
        QDirIterator it(rig.strRecipes + QStringLiteral("/assets/工位1"), QDir::Files);
        while (it.hasNext()) {
            const QString f = it.next();
            if (f.contains(QStringLiteral(".v2-")) && f.endsWith(QStringLiteral(".ref.png"))) strV2Ref = f;
        }
    }
    REQUIRE_FALSE(strV2Ref.isEmpty());
    {
        QFile f(strV2Ref);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("被改过");
    }
    CHECK_FALSE(rig.pCtl->revertTo(2));
    CHECK(rig.refImage() == strOrig);
}

TEST_CASE("Q2c-T8 控制器：查找期参数改了就生效、不出版本；没权限什么都不动；忙时拒第二次训练") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.66));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.66));
    CHECK(rig.pCtl->versionRows().isEmpty());
    rig.bPermit = false;   // 20261011 ZJH 没权限
    CHECK_FALSE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.5));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK_FALSE(rig.pCtl->train());
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.66));
    rig.bPermit = true;
    rig.pScript->nSleepMs = 30;   // 20261011 ZJH 拉长作业
    REQUIRE(rig.pCtl->train());
    CHECK(rig.pCtl->busy());
    CHECK_FALSE(rig.pCtl->train());   // 20261011 ZJH 忙：拒
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
}

// 20261112 ZJH 遗留修 3：旧版本清单文件坏了时「新增模板」的自救——第一次点拒绝并说「再点一次」，方案不动、坏文件不动；
// 紧接着再点一次：坏清单改名收到一边（.orphan-*，不删）、模板加成
TEST_CASE("leftover3 addTemplate with a corrupt version manifest: the first click refuses and says to click again (nothing touched), the second click sets the broken file aside and adds the template") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    quartz::vision::TemplateVersionStore st(rig.strRecipes, QStringLiteral("assets"));
    const QString strManifest = st.manifestPath(QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    REQUIRE(QDir().mkpath(QFileInfo(strManifest).absolutePath()));
    {
        QFile f(strManifest);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ this is not json");
    }
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    const QString strTemplatesBefore = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("templates")).toString();
    CHECK_FALSE(rig.pCtl->addTemplate());   // 第一次：拒绝
    CHECK(lstMsg.join(QLatin1Char(10)).contains(QStringLiteral("再点一次")));
    CHECK(QFile::exists(strManifest));      // 坏文件没动
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("templates")).toString() == strTemplatesBefore);   // 方案没动
    REQUIRE(rig.pCtl->addTemplate());       // 紧接着第二次：收走坏清单、加成
    const TemplateEntry* pCur = rig.pCtl->current();
    REQUIRE(pCur);
    CHECK(pCur->nTemplate == 1);
    const QStringList lstOrphans = QFileInfo(strManifest).absoluteDir().entryList(QStringList{QStringLiteral("*.orphan-*.json")}, QDir::Files);
    CHECK(lstOrphans.size() == 1);          // 坏清单改名留着（不删）
}

TEST_CASE("Q2c-T8 控制器：多模板新增停用的空模板并选中，训练通过启用；删掉回到一份") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    REQUIRE(rig.pCtl->addTemplate());
    const TemplateEntry* pCur = rig.pCtl->current();
    REQUIRE(pCur);
    CHECK(pCur->nTemplate == 1);
    CHECK(rig.pCtl->pillOf(pCur->key()) == QStringLiteral("未训练"));
    const QString strNewKey = pCur->key();
    rig.pCtl->onRoiDrawn(ctlRoi(5, 5, 30, 30));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QVector<TemplateItem> vec =
        parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[1].bOn);   // 20261011 ZJH 训练通过：启用
    CHECK(vec[1].strRefImage.contains(QStringLiteral(".v1-")));   // 20261011 ZJH 新模板没有原有那份：第一版就是 v1
    REQUIRE(rig.pCtl->select(strNewKey));
    REQUIRE(rig.pCtl->removeTemplate());
    CHECK(parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString()).size()
          == 1);
    CHECK_FALSE(rig.pCtl->removeTemplate());   // 20261011 ZJH 只剩一份：拒绝
}

TEST_CASE("Q2c-T10 控制器：负区域进草稿「已改未训练」；训练通过写带标签的负区域；清空再训置空") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    auto fnClutter = [&rig]() { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("clutterFile")).toString(); };
    CHECK_FALSE(rig.pCtl->currentClutterRegion(nullptr));   // 20261011 ZJH 线上没有负区域
    HRegion hoClutter;
    hoClutter.GenRectangle1(5.0, 5.0, 9.0, 9.0);
    rig.pCtl->onClutterFinished(hoClutter);
    CHECK(rig.pCtl->draft().bClutter);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("已改未训练"));
    HRegion hoNow;
    CHECK(rig.pCtl->currentClutterRegion(&hoNow));   // 20261011 ZJH 草稿里那份
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QString strC = fnClutter();
    CHECK(strC.contains(QStringLiteral(".v2-")));
    CHECK(strC.endsWith(QStringLiteral(".clutter.hobj")));
    CHECK(QFile::exists(rig.strRecipes + QLatin1Char('/') + strC));
    CHECK(rig.pCtl->currentClutterRegion(nullptr));   // 20261011 ZJH 线上那份读得回来
    // 20261011 ZJH 空区域 = 清空；再训练 → 置空
    rig.pCtl->onClutterFinished(HRegion());
    CHECK(rig.pCtl->draft().bClutterCleared);
    CHECK_FALSE(rig.pCtl->currentClutterRegion(nullptr));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(fnClutter().isEmpty());
    CHECK(rig.pCtl->onlineVersion() == 3);
}

TEST_CASE("Q2c 评审 F1 回测算完、结果还没派发时换型：结果作废——参数不动、不登记版本、不记最近一次回测、候选删光") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strBefore = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    rig.pScript->nSleepMs = 50;   // 20261015 ZJH Q12c 评审 B-M3：回测别快到在 waitWritten 那一次转事件循环里就跑完、派发掉
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitWritten(rig.pCtl.get()));   // 20261015 ZJH Q12c-T5：先等写候选那一段过去（回测开跑），本用例要的是「回测算完、结果没派发」
    REQUIRE(rig.pCtl->job()->busy());
    QThread::msleep(800);   // 20261011 ZJH 不推事件循环：作业线程跑完、结果排在界面线程的队列里
    rig.pCtl->reset();      // 20261011 ZJH 换型（组合根在 recipeChanged 里调）——此刻结果还没派发
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.refImage() == strBefore);       // 20261011 ZJH 没写进「新配方」
    CHECK(rig.taggedFiles().isEmpty());       // 20261011 ZJH 候选删光
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->versionRows().isEmpty());     // 20261011 ZJH 没登记原有那份、没有新版本
    CHECK(rig.pCtl->lastBacktest().isEmpty());    // 20261011 ZJH 不往新配方的版本库记最近一次回测
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效")).isEmpty());
}

TEST_CASE("Q2c 评审 F1 撤回的评估算完、还没派发时换型：撤回作废，参数不动") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    const QString strV2 = rig.refImage();
    QSignalSpy spyRev(rig.pCtl.get(), &TemplatePageController::revertFinished);
    REQUIRE(rig.pCtl->revertTo(1));
    QThread::msleep(500);   // 20261011 ZJH 撤回那次评估算完、结果排着
    rig.pCtl->reset();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyRev.count() == 1);
    CHECK_FALSE(spyRev.at(0).at(0).toBool());
    CHECK(rig.refImage() == strV2);   // 20261011 ZJH 没撤回去
}

TEST_CASE("Q2c 评审 F3 训练排在评估后面时点停止：当场作废，不跑回测、不生效、候选删光") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strBefore = rig.refImage();
    rig.pScript->nSleepMs = 1500;   // 20261011 ZJH 评估慢：训练会排在它后面（20261015 ZJH Q12c 评审 B-M4：拉长到 1.5 s，写候选必在它之前交回）
    rig.pCtl->setImageSource(TplImageSource::Current);   // 20261011 ZJH 换图 → 作业开始评估
    REQUIRE(rig.pCtl->job()->busy());
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitWritten(rig.pCtl.get(), 1000));  // 20261015 ZJH Q12c-T5：写候选那一段过去（1.5 s 的评估还没回来）→ 回测排着
    REQUIRE(rig.pCtl->job()->busy());            // 20261015 ZJH 评估还在跑
    REQUIRE(rig.pCtl->queuedBacktestForTest());  // 20261015 ZJH Q12c 评审 B-M4：回测确实排在它后面（不是已经开跑）
    CHECK(rig.pCtl->busy());
    rig.pCtl->stop();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.refImage() == strBefore);
    CHECK(rig.taggedFiles().isEmpty());
}

TEST_CASE("Q2c 评审 F3 撤回进行中点停止：回来的结果作废，参数不动") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    const QString strV2 = rig.refImage();
    rig.pScript->nSleepMs = 400;
    QSignalSpy spyRev(rig.pCtl.get(), &TemplatePageController::revertFinished);
    REQUIRE(rig.pCtl->revertTo(1));
    rig.pCtl->stop();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyRev.count() == 1);
    CHECK_FALSE(spyRev.at(0).at(0).toBool());
    CHECK(rig.refImage() == strV2);
}

TEST_CASE("Q2c 评审 F5 评估器抛异常：进程不崩，训练按没生效收尾、说原因，作业空出来") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->bThrow = true;
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.taggedFiles().isEmpty());
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("plugin training blew up")));
    rig.pScript->bThrow = false;   // 20261011 ZJH 作业还能接着用
    CHECK(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
}

TEST_CASE("Q2c 评审 F12 分数是 NaN（找不到）：按 0 分算，失败原因里不出现 nan") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->bCandNaNOnSamples = true;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strReason = rig.pCtl->lastBacktest().value(QStringLiteral("reason")).toString();
    INFO(strReason.toStdString());
    CHECK_FALSE(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
    CHECK_FALSE(strReason.contains(QStringLiteral("nan"), Qt::CaseInsensitive));
}

TEST_CASE("Q2c 评审 F10 有版本后又被属性面板改成「未登记」，这时重训：先把当时那份登记成一版，撤回得了") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    // 20261011 ZJH 有人在属性面板里直接改了模型框（专家后门）→ 线上「未登记」
    QString strErr;
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("modelRoi"), ctlRoi(8, 8, 50, 50), ctlReg(), &strErr));
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 0);
    rig.pCtl->onRoiDrawn(ctlRoi(14, 14, 46, 46));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->versionRows().size() == 4);   // 20261011 ZJH v1 原有、v2、v3（属性面板改的那份）、v4
    REQUIRE(rig.pCtl->revertTo(3));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QVariantMap roi = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("modelRoi")).toMap();
    CHECK(roi.value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));   // 20261011 ZJH 回到属性面板改的那份
}

TEST_CASE("Q2c 评审 F11 权限框开着时清单被重列（嵌套事件循环里回测回来）：改查找期参数照样写对那一条，不碰悬空指针") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.fnInPermit = [&rig]() { rig.pCtl->refresh(); };   // 20261011 ZJH 清单重建：旧条目的内存放掉
    CHECK(rig.pCtl->setLive(QStringLiteral("minScore"), 0.61));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.61));
}

TEST_CASE("Q2c 评审 F14 版本与审计记的是点「训练」的人，不是回测结束时的登录人") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->nSleepMs = 150;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    rig.strUser = QStringLiteral("工程师乙");   // 20261011 ZJH 回测期间换了人
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strUser == QStringLiteral("工程师甲"));
    CHECK(rows[1].strUser == QStringLiteral("工程师甲"));
}

TEST_CASE("Q2c 评审 F4 多模板撤回到没原点的一版：那一份的原点撤掉，线上认得出是那一版") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->addTemplate());   // 20261011 ZJH 收成多模板：第一份 = 原来那份（训练过、没原点）
    QString strFirst;   // 20261011 ZJH 第一份的条目键
    for (const TemplateEntry& x : rig.pCtl->entries().vecEntries) {
        if (x.nTemplate == 0) strFirst = x.key();
    }
    REQUIRE_FALSE(strFirst.isEmpty());
    REQUIRE(rig.pCtl->select(strFirst));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onOriginClicked(20.0, 22.0);   // 20261011 ZJH 草稿里设原点
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);   // 20261011 ZJH v1 原有（没原点）、v2（有原点）
    auto fnItem0 = [&rig]() {
        const QVector<TemplateItem> vec =
            parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString());
        return vec.isEmpty() ? TemplateItem() : vec[0];
    };
    REQUIRE(fnItem0().bHasOrigin);
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK_FALSE(fnItem0().bHasOrigin);           // 20261011 ZJH 原点撤掉了
    CHECK(rig.pCtl->onlineVersion() == 1);        // 20261011 ZJH 线上认得出是 v1（不是「未登记」）
}

// 20261031 ZJH 审核 P3e：控制器析构删离线评估临时目录原来用 QDir::removeRecursively——Windows 上它钻进联接点（mklink /J），
// 20261031 ZJH 把链接指向的别处（别的盘上的真文件）一并删掉。现在用 removeTreeNoFollow：联接点只删它自己，临时目录照样收干净
TEST_CASE("Audit P3e template page: destroying the controller removes the offline-eval temp dir but never follows a junction inside it") {
    QTemporaryDir outside;          // 20261031 ZJH 链接指向的地方（模拟别的盘）；先于控制器建、后于控制器拆
    REQUIRE(outside.isValid());     // 20261031 ZJH 前提：临时目录建成了
    const QString strGolden = outside.path() + QStringLiteral("/big/金样.bmp");   // 20261031 ZJH 别的盘上的真文件
    REQUIRE(QDir().mkpath(QFileInfo(strGolden).absolutePath()));                  // 20261031 ZJH 先建它所在的目录
    {
        QFile f(strGolden);                         // 20261031 ZJH 写进一点内容
        REQUIRE(f.open(QIODevice::WriteOnly));      // 20261031 ZJH 前提：写得进
        f.write("golden");                          // 20261031 ZJH 内容随便，后面核它还在
    }
    const QString strEvalDir = templateEvalTempDir();   // 20261031 ZJH 本进程的离线评估临时目录（控制器析构时删的就是它）
    REQUIRE(QDir().mkpath(strEvalDir));                 // 20261031 ZJH 先建出来（评估写过模型就有）
    const QString strLink = strEvalDir + QStringLiteral("/big");   // 20261031 ZJH 临时目录里的联接点
    // 20261031 ZJH 建联接点 strLink → outside/big（同 TestStationRename / TestBvConfigImporter 的建法）
    const int nMk = QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                                                              QDir::toNativeSeparators(strLink), QDir::toNativeSeparators(outside.path() + QStringLiteral("/big"))});
    // 20261031 ZJH 本机建不出联接点：这一条跳过（临时目录收回去）
    if (nMk != 0 || !QFileInfo(strLink).isJunction()) {
        MESSAGE("本机建不出联接点（mklink /J 失败），跳过");   // i18n: skip
        QDir().rmdir(strEvalDir);   // 20261031 ZJH 空目录收回去
        return;                     // 20261031 ZJH 跳过
    }
    {
        QTemporaryDir tmp;                                                      // 20261031 ZJH 控制器的临时 recipes 根
        REQUIRE(tmp.isValid());                                                 // 20261031 ZJH 前提
        Solution sol = Solution::makeEmpty(QStringLiteral("析构"));            // 20261031 ZJH 空方案就够（只测析构那一步）
        TemplatePageHooks h;                                                    // 20261031 ZJH 钩子：只给必需的
        h.fnPermitEdit = []() { return true; };                                // 20261031 ZJH 放行
        h.strRecipesDir = tmp.path() + QStringLiteral("/recipes");              // 20261031 ZJH recipes 根
        TemplatePageController ctl(sol, ctlReg(), h);                          // 20261031 ZJH 建一个控制器，出了这个块就析构
        ctl.refresh();                                                          // 20261031 ZJH 列一次清单（空）
    }
    // 20261031 ZJH 这段测：临时目录与联接点都收掉了，联接点指向的那份文件还在（修复前被一起删了）
    CHECK_FALSE(QFileInfo::exists(strEvalDir));                       // 20261031 ZJH 临时目录收干净了
    CHECK(QFileInfo::exists(strGolden));                              // 20261031 ZJH 链接指向的文件没被删
    if (QFileInfo(strLink).isJunction()) QDir().rmdir(strLink);       // 20261031 ZJH 收尾：链接还在就先删链接，免得别处钻进去
    QDir().rmdir(strEvalDir);                                         // 20261031 ZJH 收尾：临时目录还在（空）就删
}

TEST_CASE("Q2c 评审 F6 灰度匹配离线评估：模型文件一律写到临时目录，不碰产线那份；版本指纹只记源文件") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
    Solution sol = Solution::makeEmpty(QStringLiteral("灰度"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode ncc;
    ncc.strName = QStringLiteral("灰度");
    ncc.strType = QStringLiteral("NccMatch");
    ncc.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/灰度.ref.png"));
    ncc.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
    ncc.params.set(QStringLiteral("modelFile"), QStringLiteral("assets/工位1/灰度.ncm"));
    st.flow.nodes << src << ncc;
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("灰度")};
    sol.stations.push_back(st);
    QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
    grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/灰度.ref.png")).toStdString().c_str());
    {
        QFile f(strRecipes + QStringLiteral("/assets/工位1/灰度.ncm"));   // 20261011 ZJH 产线那份模型（字节随便，不许被改）
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("production-model");
    }
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = strRecipes;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.entries().vecEntries.size() == 1);
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    REQUIRE(waitIdle(&ctl));
    ctl.onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(ctl.train());
    REQUIRE(waitIdle(&ctl));
    REQUIRE(ctl.onlineVersion() == 2);
    QStringList lstSeen;
    {
        QMutexLocker l(&pS->mutex);
        lstSeen = pS->lstModelFiles;
    }
    INFO(lstSeen.join(QStringLiteral(" | ")).toStdString());
    REQUIRE_FALSE(lstSeen.isEmpty());
    for (const QString& f : lstSeen) {
        CHECK_FALSE(f.startsWith(QStringLiteral("assets/")));   // 20261011 ZJH 不是 recipes 下的相对路径
        CHECK_FALSE(QDir::cleanPath(f).startsWith(QDir::cleanPath(strRecipes)));
    }
    // 20261011 ZJH 版本指纹：没有派生的 .ncm（产线就地重训会重写它，指纹会漂）
    vision::TemplateVersionStore store(strRecipes, QStringLiteral("assets"));
    QVector<vision::TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(store.load(QStringLiteral("工位1"), ctl.entries().vecEntries[0].fileKey(), &vec, &last, &strErr));
    REQUIRE(vec.size() == 2);
    for (const vision::TemplateVersion& v : vec) {
        for (const vision::TemplateFileRef& r : v.files) CHECK_FALSE(r.strPath.endsWith(QStringLiteral(".ncm")));
    }
}

TEST_CASE("Q2c 评审 F9 只给模型文件（复用别处模型）的形状匹配：算训练过；不让新增模板（会让产线一个启用模板都没有）") {
    CtlRig rig;
    QString strErr;
    {
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/共享.gshm"));   // 20261011 ZJH 别处训好的模型
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("shared-model");
    }
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("refImage"), QString(), ctlReg(), &strErr));
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("modelFile"), QStringLiteral("assets/工位1/共享.gshm"), ctlReg(), &strErr));
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));   // 20261011 ZJH 训练过、没有版本（原先报「未训练」）
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    CHECK_FALSE(rig.pCtl->addTemplate());
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("模型文件")));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString().isEmpty());
}

TEST_CASE("Q2c 评审 F13 样本没取到 / 有回放图：回测说明里说清楚") {
    {
        CtlRig rig;
        rig.strSampleProblem = QStringLiteral("记录库没开（存储设置里关了写库）");
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strSummary = rig.pCtl->lastBacktest().value(QStringLiteral("summary")).toString();
        INFO(strSummary.toStdString());
        CHECK(strSummary.contains(QStringLiteral("记录库没开")));
    }
    {
        CtlRig rig;
        rig.nReplay = 2;   // 20261011 ZJH 两张样本都是回放 / 仿真图
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strSummary = rig.pCtl->lastBacktest().value(QStringLiteral("summary")).toString();
        INFO(strSummary.toStdString());
        CHECK(strSummary.contains(QStringLiteral("回放")));
    }
}

TEST_CASE("Q2c 评审 F15 英文界面下审计与版本说明照旧中文（裁定 P6-g，审计按关键字查不漏）") {
    struct LangGuard {
        ~LangGuard() { quartz::ui::i18n::reset(); }   // 20261011 ZJH 不让后面的用例看到英文
    } guard;
    QString strErr;
    REQUIRE_MESSAGE(quartz::ui::i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效 v2")).size() == 1);
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strNote.contains(QStringLiteral("调机重训")));
    CHECK(rows[1].strNote.contains(QStringLiteral("原有")));
}

TEST_CASE("Q2c 评审 F17 模板页写了参数要喊一声（别的参数视图跟上）：改查找期参数、训练生效都发 paramsWritten") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::paramsWritten);
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.62));
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toString() == QStringLiteral("工位1"));
    CHECK(spy.at(0).at(1).toString() == QStringLiteral("形状匹配"));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(spy.count() >= 2);   // 20261011 ZJH 生效那一批也喊
    const int nAfterTrain = static_cast<int>(spy.count());   // 20261011 ZJH 撤回之前喊过几次
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::revertFinished));
    CHECK(spy.count() > nAfterTrain);   // 20261011 ZJH 撤回写回了参考图等参数，也要喊
}

TEST_CASE("Q2c 评审 F21 模板页能不能接住一个节点：列得出的接得住，列不出的（不认识的节点）接不住") {
    CtlRig rig;
    CHECK(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("形状匹配")));
    CHECK_FALSE(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("图像源")));     // 20261011 ZJH 不用训练
    CHECK_FALSE(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("不存在")));
}

TEST_CASE("Q2c 评审 F23 灰度匹配的角度窗是建模输入：进草稿、训练生效才写") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
    Solution sol = Solution::makeEmpty(QStringLiteral("灰度草稿"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode ncc;
    ncc.strName = QStringLiteral("灰度");
    ncc.strType = QStringLiteral("NccMatch");
    ncc.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/灰度.ref.png"));
    ncc.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
    st.flow.nodes << src << ncc;
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("灰度")};
    sol.stations.push_back(st);
    QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
    grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/灰度.ref.png")).toStdString().c_str());
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = strRecipes;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    REQUIRE(waitIdle(&ctl));
    const QStringList lstEditable = ctl.draftModelKeys();   // 20261011 ZJH 右栏能进草稿的建模键
    CHECK(lstEditable.contains(QStringLiteral("angleStart")));
    ctl.setDraftModelParam(QStringLiteral("angleStart"), -12.0);
    CHECK(ctl.pillOf(ctl.entries().vecEntries[0].key()) == QStringLiteral("已改未训练"));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("灰度"))->params.value(QStringLiteral("angleStart")).toDouble() != doctest::Approx(-12.0));
    REQUIRE(ctl.train());
    REQUIRE(waitIdle(&ctl));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("灰度"))->params.value(QStringLiteral("angleStart")).toDouble() == doctest::Approx(-12.0));
}

// 20261011 ZJH Q3-T6 现场改模板（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.3）：模板制作页精简态的清单只露这个工位
TEST_CASE("Q3-T6 控制器：按工位过滤清单——只列这个工位的条目、选中的被滤掉就清掉、别的工位选不上；清过滤回全部") {
    CtlRig rig;
    StationDef st2;
    st2.strName = QStringLiteral("工位2");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode sm;
    sm.strName = QStringLiteral("定位2");
    sm.strType = QStringLiteral("ShapeMatch");
    st2.flow.nodes << src << sm;
    st2.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位2")};
    rig.sol.stations.push_back(st2);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 2);
    REQUIRE(rig.pCtl->select(rig.strKey));   // 20261011 ZJH 先选中工位1 那一条
    rig.pCtl->setStationFilter(QStringLiteral("工位2"));
    CHECK(rig.pCtl->stationFilter() == QStringLiteral("工位2"));
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 1);
    CHECK(rig.pCtl->entries().vecEntries[0].strStation == QStringLiteral("工位2"));
    CHECK(rig.pCtl->current() == nullptr);                  // 20261011 ZJH 选中的那条被滤掉了
    CHECK_FALSE(rig.pCtl->select(rig.strKey));              // 20261011 ZJH 别的工位的条目选不上
    CHECK_FALSE(rig.pCtl->selectNode(QStringLiteral("工位1"), QStringLiteral("形状匹配")));
    CHECK(rig.pCtl->selectNode(QStringLiteral("工位2"), QStringLiteral("定位2")));
    rig.pCtl->setStationFilter(QString());
    CHECK(rig.pCtl->entries().vecEntries.size() == 2);      // 20261011 ZJH 清过滤：回全部
    CHECK(rig.pCtl->current() != nullptr);                  // 20261011 ZJH 选中的那条还在
}

TEST_CASE("Q3-T6 控制器：只用当前帧（现场改模板）——选中有训练图的条目也看当前帧、换来源不理；关掉回到缺省（有训练图看训练图）") {
    CtlRig rig;
    rig.pCtl->setCurrentFrameOnly(true);
    CHECK(rig.pCtl->currentFrameOnly());
    REQUIRE(rig.pCtl->select(rig.strKey));   // 20261011 ZJH 这一条有训练图（缺省会看训练图）
    CHECK(rig.pCtl->imageSource() == TplImageSource::Current);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("当前帧")));
    rig.pCtl->setImageSource(TplImageSource::Train);   // 20261011 ZJH 换来源：不理
    CHECK(rig.pCtl->imageSource() == TplImageSource::Current);
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 42, 42));   // 20261011 ZJH 改框进草稿
    CHECK(rig.pCtl->statusText().contains(QStringLiteral("用当前帧重训")));   // 20261011 ZJH 状态行与精简态的按钮同一个叫法
    rig.pCtl->setCurrentFrameOnly(false);
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->imageSource() == TplImageSource::Train);   // 20261011 ZJH 回到缺省
}

// ---------------------------------------------------------------- 20261015 ZJH Q12c-T5 训练写候选、存图挪到 IO 线程

TEST_CASE("Q12c-T5 train returns before the candidate is written, busy covers the write, and the train then goes live as before") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    rig.pCtl->setWriteDelayForTest(300);   // 20261015 ZJH 写候选慢（20 MP 的样子）
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    QElapsedTimer t;
    t.start();
    REQUIRE(rig.pCtl->train());
    CHECK(t.elapsed() < 150);                     // 20261015 ZJH 界面线程上只拍了快照
    CHECK(rig.pCtl->busy());                      // 20261015 ZJH 写候选期间就是「训练中」
    CHECK(rig.pCtl->writingCandidate());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("训练中"));
    CHECK(rig.taggedFiles().isEmpty());           // 20261015 ZJH 还没写
    CHECK_FALSE(rig.pCtl->train());               // 20261015 ZJH 忙：第二次拒
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK(spyDone.at(0).at(0).toBool());
    CHECK(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.refImage().contains(QStringLiteral(".v2-")));
    CHECK(QFile::exists(rig.strRecipes + QLatin1Char('/') + rig.refImage()));
    // 20261015 ZJH 写候选时预算的指纹与盘上一致：两版都核得过
    QVector<TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(TemplateVersionStore(rig.strRecipes, QStringLiteral("assets")).load(QStringLiteral("工位1"), QStringLiteral("形状匹配"), &vec, &last, &strErr));
    REQUIRE(vec.size() == 2);
    for (const TemplateVersion& v : vec) {
        QString strWhy;
        CHECK_MESSAGE(verifyVersionFiles(v, rig.strRecipes, &strWhy), strWhy.toStdString());
        for (const TemplateFileRef& f : v.files) CHECK_FALSE(f.strMd5.isEmpty());
    }
}

TEST_CASE("Q12c-T5 the version records the candidate's fingerprint from when it was written, so a candidate altered during the backtest is caught at revert") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    rig.pScript->nSleepMs = 200;   // 20261015 ZJH 回测慢：在它跑的期间改候选
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitWritten(rig.pCtl.get()));
    QStringList lstCand;   // 20261015 ZJH 写出的候选参考图
    for (const QString& f : rig.taggedFiles()) {
        if (f.endsWith(QStringLiteral(".ref.png"))) lstCand << f;
    }
    REQUIRE(lstCand.size() == 1);
    {
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/") + lstCand.first());
        REQUIRE(f.open(QIODevice::Append));
        f.write("tampered");   // 20261015 ZJH PNG 尾巴后面多几个字节：图照样读得出，内容已不是写候选时那份
    }
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    REQUIRE(rig.pCtl->revertTo(1));   // 20261015 ZJH 先回 v1（v1 的文件没动）
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 1);
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    CHECK_FALSE(rig.pCtl->revertTo(2));   // 20261015 ZJH v2 的参考图与登记时的指纹对不上：拒绝
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("被改过")));
}

TEST_CASE("Q12c-T5 stop while the candidate is being written ends the train as stopped and leaves no candidate file, mid-write or after the write lands") {
    for (const bool bLanded : {false, true}) {
        CAPTURE(bLanded);
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strBefore = rig.refImage();
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        // 20261015 ZJH 没写完：编码慢 300 ms（睡在开写之后：停在写的半中间，IO 线程写完看见已作废要自己删——评审 B-I2）
        if (!bLanded) rig.pCtl->setWriteDelayForTest(300);
        QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
        REQUIRE(rig.pCtl->train());
        if (bLanded) {   // 20261015 ZJH 不推事件循环：等 IO 线程交了结果（收尾排在界面线程队列里），这时停——由停的一方删
            QElapsedTimer t;
            t.start();
            while (!rig.pCtl->candidateLandedForTest() && t.elapsed() < 5000) QThread::msleep(5);
            REQUIRE(rig.pCtl->candidateLandedForTest());   // 20261015 ZJH Q12c 评审 B-M6：读口代替「睡一下赌它交了」
            REQUIRE_FALSE(rig.taggedFiles().isEmpty());
        }
        REQUIRE(rig.pCtl->writingCandidate());
        rig.pCtl->stop();
        CHECK_FALSE(rig.pCtl->busy());   // 20261015 ZJH 当场收尾
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(spyDone.count() == 1);
        CHECK_FALSE(spyDone.at(0).at(0).toBool());
        CHECK(rig.refImage() == strBefore);       // 20261015 ZJH 没生效
        CHECK(rig.taggedFiles().isEmpty());       // 20261015 ZJH 候选一个不留（没写完的由 IO 线程写完后删、写完的当场删）
        CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("stopped")).toBool());   // 20261015 ZJH 与停掉排着的回测同一种记法
        CHECK(rig.pCtl->versionRows().isEmpty());
        CHECK(rig.pCtl->draft().dirty());         // 20261015 ZJH 草稿留着
    }
}

TEST_CASE("Q12c-T5 a solution reset during the candidate write voids the train and deletes the candidate") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strBefore = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    rig.pCtl->setWriteDelayForTest(300);
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    rig.pCtl->reset();   // 20261015 ZJH 换型
    CHECK_FALSE(rig.pCtl->busy());
    REQUIRE(spyDone.count() == 1);   // 20261015 ZJH 当场收尾
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(spyDone.count() == 1);              // 20261015 ZJH 写完回来不再收第二次尾
    CHECK(rig.refImage() == strBefore);
    CHECK(rig.taggedFiles().isEmpty());       // 20261015 ZJH IO 线程写完看见作废：自己删
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->versionRows().isEmpty());
    CHECK(rig.pCtl->lastBacktest().isEmpty());   // 20261015 ZJH 换了方案：不往版本库记
}

TEST_CASE("Q12c-T5 destroying the controller during the candidate write leaves no candidate file, mid-write or after the write lands") {
    for (const bool bLanded : {false, true}) {
        CAPTURE(bLanded);
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        if (!bLanded) rig.pCtl->setWriteDelayForTest(300);   // 20261015 ZJH 编码中途析构（看取消：停的时候编码收手、写完自己删）
        REQUIRE(rig.pCtl->train());
        if (bLanded) {   // 20261015 ZJH 写完、收尾还排着时析构
            QElapsedTimer t;
            t.start();
            while (!rig.pCtl->candidateLandedForTest() && t.elapsed() < 5000) QThread::msleep(5);
            REQUIRE(rig.pCtl->candidateLandedForTest());   // 20261015 ZJH Q12c 评审 B-M6
        }
        QElapsedTimer t;
        t.start();
        rig.pCtl.reset();   // 20261015 ZJH 析构：作废在写的候选、限时停 IO 线程
        CHECK(t.elapsed() < 2000);
        QCoreApplication::processEvents();   // 20261015 ZJH 排着的收尾到了也不跑（宿主没了）
        CHECK(rig.taggedFiles().isEmpty());
    }
}

TEST_CASE("Q12c-T5 destroying the controller while an uninterruptible candidate encode outlasts the stop bound returns within the bound, and the detached write still deletes its candidate") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    rig.pCtl->setWriteDelayForTest(2500, true);   // 20261015 ZJH 编码 2.5 s 且停不下来（网络盘 / 超大图），比析构限时 1.5 s 长
    REQUIRE(rig.pCtl->train());
    QThread::msleep(100);   // 20261015 ZJH 让 IO 线程进到编码那一段
    QElapsedTimer t;
    t.start();
    rig.pCtl.reset();   // 20261015 ZJH 析构：作废、限时等、等不到就放手
    const qint64 nDtorMs = t.elapsed();
    CHECK(nDtorMs >= BackgroundIo::kStopWaitMs - 100);   // 20261015 ZJH 等了限时那么久（评审 B-M1）
    CHECK(nDtorMs < BackgroundIo::kStopWaitMs + 1000);   // 20261015 ZJH 没有陪着编码卡住
    QThread::msleep(2500);   // 20261015 ZJH 放手的线程编完码、写出候选、看见已作废自己删（编码从训练起 2.5 s）
    CHECK(rig.taggedFiles().isEmpty());
}

TEST_CASE("Q12c-T5 a candidate write that fails or throws ends the train with the reason, nothing goes live, and the next train works") {
    for (const TemplatePageController::TestWriteFault eFault : {TemplatePageController::TestWriteFault::Fail, TemplatePageController::TestWriteFault::Throw}) {
        CAPTURE(static_cast<int>(eFault));
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strBefore = rig.refImage();
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        QStringList lstMsg;
        QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
        QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
        rig.pCtl->setWriteFaultForTest(eFault);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(spyDone.count() == 1);
        CHECK_FALSE(spyDone.at(0).at(0).toBool());
        CHECK_FALSE(rig.pCtl->busy());   // 20261015 ZJH 没卡在「训练中」
        CHECK(rig.refImage() == strBefore);
        REQUIRE_FALSE(lstMsg.isEmpty());
        CHECK(lstMsg.last().contains(QStringLiteral("candidate write")));
        CHECK(rig.pCtl->versionRows().isEmpty());
        CHECK(rig.pCtl->lastBacktest().isEmpty());                            // 20261015 ZJH Q12c 评审 B-M7：写不成不记回测
        CHECK(rig.pAudit->auditLines(QStringLiteral("重训未生效")).isEmpty());   // 20261015 ZJH 也不审计（同原来 train() 当场返回假）
        rig.pCtl->setWriteFaultForTest(TemplatePageController::TestWriteFault::None);   // 20261015 ZJH 再训一次照常
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->onlineVersion() == 2);
    }
}

TEST_CASE("Q12c-T5 saving the image into the training folder writes in the background, then reports and audits under the user who clicked") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
    Solution sol = Solution::makeEmpty(QStringLiteral("训练集"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode vc;
    vc.strName = QStringLiteral("差分");
    vc.strType = QStringLiteral("VariationCompare");
    vc.params.set(QStringLiteral("trainFolder"), QStringLiteral("train/差分"));
    st.flow.nodes << src << vc;
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("差分")};
    sol.stations.push_back(st);
    QString strUser = QStringLiteral("工程师甲");
    TemplatePageHooks h;
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<abi::Frame>();
        p->hoImage = grayImage(80);
        return p;
    };
    h.fnPermitEdit = []() { return true; };
    h.fnUser = [&strUser]() { return strUser; };
    h.strRecipesDir = strRecipes;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.entries().vecEntries.size() == 1);
    REQUIRE(ctl.entries().vecEntries[0].eKind == TrainKind::Counter);
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    REQUIRE(ctl.image().IsInitialized());   // 20261015 ZJH 训练集类：看当前帧
    QStringList lstMsg;
    QObject::connect(&ctl, &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    const QString strFolder = strRecipes + QStringLiteral("/train/差分");   // 20261015 ZJH 训练文件夹
    const QStringList lstCounters = ctl.currentKeys().lstCounters;           // 20261015 ZJH 计数器键（训练 / 文件夹训练 / 完成训练）
    REQUIRE_FALSE(lstCounters.isEmpty());
    const int nCounterBefore = sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("差分"))->params.value(lstCounters.first()).toInt();
    ctl.setWriteDelayForTest(500);   // 20261015 ZJH 存图慢：写完、改名之前停 0.5 s
    REQUIRE(ctl.saveImageToTrainFolder());
    CHECK(ctl.savingImage());   // 20261015 ZJH 交给 IO 线程了；收尾要推事件循环才到
    CHECK(lstMsg.isEmpty());
    strUser = QStringLiteral("工程师乙");   // 20261015 ZJH 写的期间换了人
    // 20261015 ZJH Q12c 评审 A-I1：写的期间——图在 .saving 子目录里，训练文件夹本层一张都看不到（「文件夹训练」读不到半截图）
    QElapsedTimer tSaving;
    tSaving.start();
    while (QDir(strFolder + QStringLiteral("/.saving")).entryList({QStringLiteral("*.png")}, QDir::Files).isEmpty() && tSaving.elapsed() < 3000) QThread::msleep(5);
    CHECK(QDir(strFolder + QStringLiteral("/.saving")).entryList({QStringLiteral("*.png")}, QDir::Files).size() == 1);
    CHECK(QDir(strFolder).entryList({QStringLiteral("*.png")}, QDir::Files).isEmpty());
    // 20261015 ZJH 存图没落盘：计数器（「文件夹训练」）拒、参数不动
    CHECK_FALSE(ctl.counterAction(lstCounters.first()));
    REQUIRE_FALSE(lstMsg.isEmpty());   // 20261015 ZJH 先判非空再取 last（空表取 last 在 Debug 下弹断言框、进程挂住——变异 C16 撞上过）
    CHECK(lstMsg.last().contains(QStringLiteral("正在存图")));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("差分"))->params.value(lstCounters.first()).toInt() == nCounterBefore);
    REQUIRE(waitIdle(&ctl));
    CHECK_FALSE(ctl.savingImage());
    const QStringList lstFiles = QDir(strFolder).entryList({QStringLiteral("*.png")}, QDir::Files);
    REQUIRE(lstFiles.size() == 1);
    CHECK_FALSE(QDir(strFolder + QStringLiteral("/.saving")).exists());   // 20261015 ZJH 子目录用完删了
    CHECK(ctl.counterAction(lstCounters.first()));   // 20261015 ZJH 落盘之后计数器照常
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(lstFiles.first()));
    const QStringList lstAudit = audit.auditLines(QStringLiteral("训练集"));
    REQUIRE(lstAudit.size() == 1);
    CHECK(lstAudit.first().contains(QStringLiteral("工程师甲")));   // 20261015 ZJH 记在点按钮的人头上
    CHECK_FALSE(lstAudit.first().contains(QStringLiteral("工程师乙")));
}

TEST_CASE("Q12c-T5 stopping a train during its candidate write and training again at once: the stopped write's late return does not touch the new train") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    rig.pCtl->setWriteDelayForTest(300);   // 20261015 ZJH 第一次：写得慢，停在写的期间
    REQUIRE(rig.pCtl->train());
    rig.pCtl->stop();
    REQUIRE(spyDone.count() == 1);         // 20261015 ZJH 第一次当场按停止收尾
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    rig.pCtl->setWriteDelayForTest(0);     // 20261015 ZJH 第二次：马上再训（第一次的写还在 IO 线程上）
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 2);
    CHECK(spyDone.at(1).at(0).toBool());   // 20261015 ZJH 第二次照常生效（没被第一次晚回来的结果收掉）
    CHECK(rig.pCtl->onlineVersion() == 2);
    QStringList lstRefs;                   // 20261015 ZJH 盘上带标签的参考图：只剩第二次那一张
    for (const QString& f : rig.taggedFiles()) {
        if (f.endsWith(QStringLiteral(".ref.png"))) lstRefs << f;
    }
    CHECK(lstRefs.size() == 1);
    CHECK(rig.refImage().endsWith(lstRefs.value(0)));
}

TEST_CASE("Q12c-T5 the backtest uses what was on screen when train was pressed even if the selection changes during the candidate write") {
    CtlRig rig;
    // 20261015 ZJH Q12c 评审 B-I4：同一工位再加一个训过的形状匹配「形状匹配2」（参考图灰度 60，与第一条的 50 认得出）
    QString strErr;
    StationDef* pSt = rig.sol.station(QStringLiteral("工位1"));
    REQUIRE(pSt);
    FlowNode sm2;
    sm2.strName = QStringLiteral("形状匹配2");
    sm2.strType = QStringLiteral("ShapeMatch");
    sm2.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配2.ref.png"));
    sm2.params.set(QStringLiteral("modelRoi"), ctlRoi(5, 5, 30, 30));
    pSt->flow.nodes << sm2;
    pSt->flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配2")};
    grayImage(60).WriteImage("png", 0, (rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配2.ref.png")).toStdString().c_str());
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 2);
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    {
        QMutexLocker l(&rig.pScript->mutex);   // 20261015 ZJH 只看训练之后的评估
        rig.pScript->vecSeen.clear();
    }
    rig.pCtl->setWriteDelayForTest(300);   // 20261015 ZJH 写候选 0.3 s：这期间换选中
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    REQUIRE(rig.pCtl->select(QStringLiteral("工位1/形状匹配2")));   // 20261015 ZJH 写候选期间选另一条（图换成它的训练图 60、线上模型换成它的）
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK(spyDone.at(0).at(0).toBool());   // 20261015 ZJH 第一条照常生效
    CHECK(rig.refImage().contains(QStringLiteral(".v2-")));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配2"))->params.value(QStringLiteral("refImage")).toString()
          == QStringLiteral("assets/工位1/形状匹配2.ref.png"));   // 20261015 ZJH 第二条不动
    QVector<FakeScript::Seen> vecSeen;   // 20261015 ZJH 训练之后的评估
    {
        QMutexLocker l(&rig.pScript->mutex);
        vecSeen = rig.pScript->vecSeen;
    }
    int nCand = 0;      // 20261015 ZJH 第一条的候选评估次数
    int nOnline = 0;    // 20261015 ZJH 第一条的线上评估次数
    for (const FakeScript::Seen& s : vecSeen) {
        if (s.strNode != QStringLiteral("形状匹配")) continue;   // 20261015 ZJH 第二条自己的评估（换选中时评当前图）不算
        if (s.bCand) {
            if (nCand == 0) CHECK(s.dGray == doctest::Approx(50.0).epsilon(0.02));   // 20261015 ZJH 回测先跑的训练图：点训练时那张（50），不是换选中后的（60）
            ++nCand;
        } else {
            CHECK(s.strRef == QStringLiteral("assets/工位1/形状匹配.ref.png"));   // 20261015 ZJH 线上那一批：第一条的线上模型，不是第二条的
            ++nOnline;
        }
    }
    CHECK(nCand == 3);     // 20261015 ZJH 训练图一次 + 两张样本
    CHECK(nOnline == 2);   // 20261015 ZJH 两张样本
}

// 20261025 ZJH P2-b4b 模板页进撤销栈（设计「b4 细则」）
namespace {
const FlowNode* ctlNode(const CtlRig& rig) { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配")); }
}   // namespace

TEST_CASE("P2-b4b template page: a passed training is one step — undo puts the old model back and the draft it used (dirty again), redo applies it again; nothing is recorded while not recording") {
    CtlRig rig;
    UndoSession session(rig.sol);
    bool bRecording = true;   // 20261025 ZJH 调机态
    rig.pCtl->setUndoSession(&session, [&bRecording] { return bRecording; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const QString strOrig = rig.refImage();
    const QByteArray ba0 = session.currentSnapshot();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    CHECK_FALSE(rig.pCtl->undoBlockReason().isEmpty());   // 20261025 ZJH 回测在途：不让撤
    QByteArray baBeforeTrain;   // 20261025 ZJH 训练落下之前的方案（含下面的探针一步）
    {
        // 20261025 ZJH 评审 7：闸挂在会话上——会话自己就拒（组合根不用另写）。先登记一步好有东西可撤
        QString strWhyBusy;
        const QByteArray baProbe = session.stepSnapshot();
        rig.sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.set(QStringLiteral("probe"), 1);
        REQUIRE(session.recordStep(QStringLiteral("探针"), baProbe));
        baBeforeTrain = session.currentSnapshot();
        CHECK_FALSE(session.undo(&strWhyBusy));
        CHECK(strWhyBusy.contains(QStringLiteral("回测")));
    }
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.pCtl->undoBlockReason().isEmpty());
    REQUIRE(rig.refImage().contains(QStringLiteral(".v2-")));
    CHECK(session.stack()->count() == 3);   // 20261025 ZJH P2-b4b2：草稿里的框一步 + 探针一步 + 训练一步
    CHECK(session.undoText().contains(QStringLiteral("v2")));
    const QByteArray ba1 = session.currentSnapshot();
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.refImage() == strOrig);
    CHECK(session.currentSnapshot() == baBeforeTrain);
    CHECK(rig.pCtl->draft().dirty());   // 20261025 ZJH 训练用掉的草稿放回来了
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 44.0);
    CHECK(rig.pCtl->onlineVersion() == 1);   // 20261025 ZJH 线上版本按参数比出来：回到「原有」那份
    REQUIRE(session.redo(&strWhy));
    CHECK(session.currentSnapshot() == ba1);
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->onlineVersion() == 2);
    // 20261025 ZJH 评审 5：训完又画了新框（草稿脏）再撤训练——新草稿不被盖掉；重做回 v2。
    // P2-b4b2 之后登记了的框先撤的是框那一步：这里用不登记时画的框（同「草稿脏」）
    bRecording = false;
    rig.pCtl->onRoiDrawn(ctlRoi(20, 20, 50, 50));
    bRecording = true;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 50.0);
    REQUIRE(session.redo(&strWhy));
    CHECK(rig.pCtl->onlineVersion() == 2);
    // 20261025 ZJH 不登记的时候（生产态）：改了照样生效、栈不动；训练也不进栈
    bRecording = false;
    const int nCountOff = session.stack()->count();
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.61));
    rig.pCtl->onRoiDrawn(ctlRoi(14, 14, 46, 46));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.refImage().contains(QStringLiteral(".v3-")));
    CHECK(session.stack()->count() == nCountOff);
}

TEST_CASE("P2-b4b template page: a revert is one step; quick edits of one search parameter merge into one step (not tied to the editor's station); add / remove template are steps; each undo is byte for byte and tells the page") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    qint64 nMs = 0;   // 20261025 ZJH 评审 7：假钟（合并不赌真实时长）
    session.setClockFn([&nMs] { return nMs; });
    session.setCurrentStationFn([] { return QStringLiteral("别的工位"); });   // 20261025 ZJH 编辑器此刻在别的工位
    QSignalSpy spyRestored(rig.pCtl.get(), &TemplatePageController::restoredByUndo);
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    QString strWhy;
    // 20261025 ZJH 查找期参数连着改两下：一步；撤销回到改之前
    const QByteArray baL0 = session.currentSnapshot();
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.66));
    nMs = 400;
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.67));
    CHECK(session.stack()->count() == 1);
    CHECK(session.stationOf(session.stack()->command(0)).isEmpty());   // 20261025 ZJH 评审 3：不认编辑器的工位（撤之前不切编辑器）
    nMs = 2000;
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.68));   // 20261025 ZJH 隔了 1 s 以上：新的一步
    CHECK(session.stack()->count() == 2);
    REQUIRE(session.undo(&strWhy));
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == baL0);
    CHECK(spyRestored.count() == 2);   // 20261025 ZJH 每次还原都喊页面（模板状态重算、手柄重挂）
    // 20261025 ZJH 训练 → 撤回到 v1：撤回是一步，撤销它回到 v2
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QByteArray baV2 = session.currentSnapshot();
    const int nIdxV2 = session.stack()->index();
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::revertFinished));
    CHECK(session.stack()->index() == nIdxV2 + 1);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("v1")));   // 20261025 ZJH 撤回之后看的是 v1 的训练图
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == baV2);
    CHECK(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("v2")));   // 20261025 ZJH 评审 2：撤销之后图按此刻的线上版本重取
    // 20261025 ZJH 加一份模板：一步；撤销回到一份
    const QByteArray baA0 = session.currentSnapshot();
    REQUIRE(rig.pCtl->addTemplate());
    CHECK(parseTemplates(ctlNode(rig)->params.value(keyTemplates()).toString()).size() == 2);
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == baA0);
    // 20261025 ZJH 再加、再删：删是一步，撤销回到两份
    REQUIRE(session.redo(&strWhy));
    rig.pCtl->refresh();
    const TemplateEntry* pTwo = nullptr;
    for (const TemplateEntry& x : rig.pCtl->entries().vecEntries) {
        if (x.nTemplate == 1) pTwo = &x;
    }
    REQUIRE(pTwo);
    REQUIRE(rig.pCtl->select(pTwo->key()));
    const QByteArray baR0 = session.currentSnapshot();
    REQUIRE(rig.pCtl->removeTemplate());
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == baR0);
}

TEST_CASE("P2-b4b template page: an outside write before a template step clears the stack first") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.66));
    REQUIRE(session.stack()->count() == 1);
    rig.sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.set(QStringLiteral("plc"), 7);   // 20261025 ZJH 栈外写入（PLC 写参数这类）
    QSignalSpy spyCleared(&session, &UndoSession::cleared);
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.7));
    CHECK(spyCleared.count() == 1);
    CHECK(session.stack()->count() == 1);   // 20261025 ZJH 只剩这一步（没把栈外写入吞进来）
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.value(QStringLiteral("plc")).toInt() == 7);
}

TEST_CASE("P2-b4b2 template page drafts: each draft edit is one step that leaves the solution alone; box edits within 1 s merge, a repeat is not pushed; undo / redo put the draft back (on its entry); discarding is a step; training after a draft unwinds in order") {
    CtlRig rig;
    UndoSession session(rig.sol);
    bool bRecording = true;   // 20261025 ZJH 调机态
    rig.pCtl->setUndoSession(&session, [&bRecording] { return bRecording; });
    qint64 nMs = 0;   // 20261025 ZJH 假钟（合并不赌真实时长）
    session.setClockFn([&nMs] { return nMs; });
    session.setCurrentStationFn([] { return QStringLiteral("别的工位"); });   // 20261025 ZJH 编辑器此刻在别的工位：草稿步不认它
    QSignalSpy spyDraft(rig.pCtl.get(), &TemplatePageController::draftRestoredByUndo);   // 20261025 ZJH 草稿换回了（只模板页接）
    QSignalSpy spyRestored(rig.pCtl.get(), &TemplatePageController::restoredByUndo);      // 20261025 ZJH 方案换回了（草稿步不该发）
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const QByteArray ba0 = session.currentSnapshot();
    QString strWhy;
    // 20261025 ZJH 框：停住两次（1 s 内）合一步；隔久了同一个框再报一次（停在原处）不压
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    nMs = 300;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 46, 46));
    CHECK(session.stack()->count() == 1);
    nMs = 5000;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 46, 46));
    CHECK(session.stack()->count() == 1);
    CHECK(session.stationOf(session.stack()->command(0)).isEmpty());
    CHECK(session.undoText().contains(QStringLiteral("框")));
    // 20261025 ZJH 原点、建模键、掩模：各一步；方案一个字节都没动
    rig.pCtl->onOriginClicked(20.0, 30.0);
    nMs = 5100;
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 3);
    nMs = 5200;
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 4);   // 20261025 ZJH 同一个键 1 s 内：合进上一步
    HalconCpp::HRegion hoMask;
    hoMask.GenRectangle1(15.0, 15.0, 25.0, 25.0);
    rig.pCtl->onMaskFinished(hoMask);
    CHECK(session.stack()->count() == 4);
    CHECK(session.currentSnapshot() == ba0);
    CHECK(rig.pCtl->draft().bMask);
    // 20261025 ZJH 评审 3：同一块掩模再「完成」、原点点同一处——没变，不压
    rig.pCtl->onMaskFinished(hoMask);
    rig.pCtl->onOriginClicked(20.0, 30.0);
    CHECK(session.stack()->count() == 4);
    // 20261025 ZJH 撤掩模 → 掩模没了、原点和建模键还在；撤建模键 → 回到没有这个键（不是 3）
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().bMask);
    CHECK(rig.pCtl->draft().bOrigin);
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().modelParams.contains(QStringLiteral("numLevels")));
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().bOrigin);
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 46.0);
    REQUIRE(session.undo(&strWhy));   // 20261025 ZJH 连着拖的框一起撤：回到没有草稿
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 40.0);
    CHECK(spyDraft.count() == 4);      // 20261025 ZJH 每次都喊页面（手柄重挂、掩模 / 原点重画）
    CHECK(spyRestored.count() == 0);   // 20261025 ZJH 评审 6：方案没动，不让运行窗口重算模板状态
    CHECK(session.currentSnapshot() == ba0);
    // 20261025 ZJH 重做一路回来：框 46（连着拖合成的一步取的是后一次）、原点、建模键 4、掩模
    REQUIRE(session.redo(&strWhy));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 46.0);
    for (int i = 0; i < 3; ++i) REQUIRE(session.redo(&strWhy));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 46.0);
    CHECK(rig.pCtl->draft().bOrigin);
    CHECK(rig.pCtl->draft().modelParams.value(QStringLiteral("numLevels")).toInt() == 4);
    CHECK(rig.pCtl->draft().bMask);
    CHECK(spyDraft.count() == 8);   // 20261025 ZJH 重做也喊
    // 20261025 ZJH 放弃改动：一步；撤销把整份草稿放回来
    rig.pCtl->discardDraft();
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(session.stack()->count() == 5);
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pCtl->draft().bMask);
    CHECK(rig.pCtl->draft().bOrigin);
    // 20261025 ZJH 没有草稿时放弃改动：没变，不压
    REQUIRE(session.redo(&strWhy));
    rig.pCtl->discardDraft();
    CHECK(session.stack()->count() == 5);
    // 20261025 ZJH 画框 → 训练：撤训练放回草稿（框 44），再撤框回到没有草稿；方案回到训练之前
    const QByteArray baT0 = session.currentSnapshot();
    nMs = 9000;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK_FALSE(rig.pCtl->draft().dirty());
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 44.0);
    CHECK(rig.pCtl->draft().dirty());
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(session.currentSnapshot() == baT0);
    // 20261025 ZJH 撤的是别的条目的草稿：选回那一条（加一份模板好有两条）
    REQUIRE(rig.pCtl->addTemplate());
    rig.pCtl->refresh();
    QString strT0, strT1;   // 20261025 ZJH 两份模板的条目键
    for (const TemplateEntry& x : rig.pCtl->entries().vecEntries) {
        if (x.nTemplate == 0) strT0 = x.key();
        if (x.nTemplate == 1) strT1 = x.key();
    }
    REQUIRE((!strT0.isEmpty() && !strT1.isEmpty()));
    REQUIRE(rig.pCtl->select(strT1));
    nMs = 20000;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 48, 48));
    REQUIRE(rig.pCtl->select(strT0));
    REQUIRE(session.undo(&strWhy));
    REQUIRE(rig.pCtl->current());
    CHECK(rig.pCtl->current()->key() == strT1);
    CHECK_FALSE(rig.pCtl->draft().dirty());
    // 20261025 ZJH 负区域：一步（这一条已有草稿：两边都有草稿时比较落到负区域那一条）；撤销拿掉
    nMs = 40000;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 30, 30));
    HalconCpp::HRegion hoClutter;
    hoClutter.GenRectangle1(30.0, 30.0, 35.0, 35.0);
    const int nIdxC = session.stack()->index();
    rig.pCtl->onClutterFinished(hoClutter);
    CHECK(rig.pCtl->draft().bClutter);
    CHECK(session.stack()->index() == nIdxC + 1);
    CHECK(session.undoText().contains(QStringLiteral("负区域")));
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().bClutter);
    CHECK(rig.pCtl->draft().bRoi);   // 20261025 ZJH 框那一步还在
    // 20261025 ZJH 不登记的时候（生产态）：草稿照样改、栈不动
    bRecording = false;
    const int nOff = session.stack()->index();
    const int nCountOff = session.stack()->count();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 50, 50));
    CHECK(rig.pCtl->draft().dirty());
    CHECK(session.stack()->index() == nOff);
    CHECK(session.stack()->count() == nCountOff);
}

// 20261026 ZJH P2-t1（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-1）：形状匹配的建模键在右栏能改（进草稿）；
// 值回到线上那个数就从草稿里拿掉（取消勾又勾回「自动」不留「已改未训练」）；行表带训练摘要读回的自动值与场景
TEST_CASE("P2-t1 controller: shape match model keys go into the draft, a value back to the online one leaves the draft, and rows carry the read-back auto value") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->draftModelKeys().contains(QStringLiteral("numLevels")));
    CHECK(rig.pCtl->draftModelKeys().contains(QStringLiteral("contrast")));
    const QVariant varOnline = rig.pCtl->onlineModel().value(QStringLiteral("numLevels"));   // 20261026 ZJH 线上层数
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);   // 20261026 ZJH 取消勾：写读回的 5
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("已改未训练"));
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), varOnline.isValid() ? varOnline : QVariant(0));   // 20261026 ZJH 勾回自动：回到线上值
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));
    // 20261026 ZJH 训练摘要放在参考图旁（主干名 = 参考图去扩展名）：行表读回自动值、场景说常规
    CHECK(rig.pCtl->currentModelJson().isEmpty());
    const QString strJson = rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json");
    {
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("numLevels"), 5}, {QStringLiteral("contrastHigh"), 33.0}, {QStringLiteral("textureMode"), false},
                                          {QStringLiteral("trainedAt"), QStringLiteral("2026-10-26T15:00:00")}}).toJson());
    }
    CHECK(rig.pCtl->currentModelJson().value(QStringLiteral("numLevels")).toInt() == 5);
    const QVector<TplParamRow> rows = rig.pCtl->modelRows();
    const auto it = std::find_if(rows.cbegin(), rows.cend(), [](const TplParamRow& r) { return r.strKey == QLatin1String("numLevels"); });
    REQUIRE(it != rows.cend());
    CHECK(it->bAutoCapable);
    CHECK(it->strAutoValue == QStringLiteral("5"));
    CHECK(rig.pCtl->sceneText() == QStringLiteral("常规"));
}

// 20261026 ZJH P2-t1 / t2 评审：草稿里还有别的键时，回到线上值的只摘掉那一个（仍「已改未训练」）；参考轮廓按摘要的重心 + 原点偏移摆到参考图上
TEST_CASE("P2-t1 controller: a key back to its online value leaves only that key out of the draft; reference contours sit at centroid plus origin offset") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    rig.pCtl->setDraftModelParam(QStringLiteral("contrast"), 30);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 0);   // 20261026 ZJH 回到线上（自动）
    CHECK(rig.pCtl->draft().dirty());
    CHECK_FALSE(rig.pCtl->draft().modelParams.contains(QStringLiteral("numLevels")));
    CHECK(rig.pCtl->draft().modelParams.value(QStringLiteral("contrast")).toInt() == 30);
    // 20261026 ZJH 参考轮廓：模型坐标系里一条线 (0,0)→(0,30)；重心 (20, 10) + 原点偏移 (1, 2) → 参考图上 (21, 12)→(21, 42)
    const QString strStem = rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref");
    {
        HalconCpp::HXLDCont cont;
        cont.GenContourPolygonXld(HalconCpp::HTuple(0.0).Append(0.0), HalconCpp::HTuple(0.0).Append(30.0));
        cont.WriteObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        QFile f(strStem + QStringLiteral(".model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 20.0}, {QStringLiteral("domainCentroidCol"), 10.0},
                                          {QStringLiteral("originRow"), 1.0}, {QStringLiteral("originCol"), 2.0}, {QStringLiteral("roi"), QJsonObject()}}).toJson());
    }
    const QVector<quartz::abi::OverlayItem> ref = rig.pCtl->referenceContours();
    REQUIRE_FALSE(ref.isEmpty());
    REQUIRE_FALSE(ref.first().pts.isEmpty());
    CHECK(ref.first().pts.first().y() == doctest::Approx(21.0));
    CHECK(ref.first().pts.first().x() == doctest::Approx(12.0));
    CHECK(ref.first().strNode == QStringLiteral("形状匹配"));
    CHECK(ref.first().color == quartz::abi::OverlayColor::Ng);
}

// 20261026 ZJH P2-t3（裁定 P2t-3 / P2t-5）：查找期「自动」的标志存节点附加键 tplAuto（不进规格、全关了键拿掉、进撤销栈）；
// 勾了自动的训练通过后按实拍写最低分数与角度；调机态（门关）变差也照用并标红，生产态（门开）不生效
TEST_CASE("P2-t3 controller: live auto flags live in the node extra, training rewrites the auto values from real shots, and worse goes live only with the gate off") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->liveAutoCapable(QLatin1String(kTplAutoScore)));
    CHECK(rig.pCtl->liveAutoCapable(QLatin1String(kTplAutoAngle)));
    CHECK_FALSE(rig.pCtl->liveAuto(QLatin1String(kTplAutoScore)));
    const auto fnExtra = [&rig]() { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->extra; };
    CHECK_FALSE(fnExtra().contains(QLatin1String(kTplAutoKey)));
    REQUIRE(rig.pCtl->setLiveAuto(QLatin1String(kTplAutoScore), true));
    REQUIRE(rig.pCtl->setLiveAuto(QLatin1String(kTplAutoAngle), true));
    CHECK(rig.pCtl->liveAuto(QLatin1String(kTplAutoScore)));
    CHECK(fnExtra().value(QLatin1String(kTplAutoKey)).toArray().size() == 2);
    // 20261026 ZJH 训练（假评估器）：通过后最低分数按实拍写（钳 0.30–0.80）、角度对称至少 ±10°
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    const auto fnParam = [&rig](const char* sz) { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QLatin1String(sz)).toDouble(); };
    CHECK(fnParam("minScore") >= 0.30 - 1e-9);
    CHECK(fnParam("minScore") <= 0.80 + 1e-9);
    CHECK(fnParam("angleStart") <= -10.0 + 1e-9);
    CHECK(fnParam("angleExtent") == doctest::Approx(-2.0 * fnParam("angleStart")));
    CHECK(rig.pCtl->lastBacktest().contains(QStringLiteral("autoScoreBasis")));
    // 20261026 ZJH 全关了：键拿掉（老方案逐字节）
    REQUIRE(rig.pCtl->setLiveAuto(QLatin1String(kTplAutoScore), false));
    REQUIRE(rig.pCtl->setLiveAuto(QLatin1String(kTplAutoAngle), false));
    CHECK_FALSE(fnExtra().contains(QLatin1String(kTplAutoKey)));
    CHECK(rig.pCtl->gateWorse());   // 20261026 ZJH 控制器缺省是门（页面调机态才关）
}

// 20261026 ZJH P2-t3（裁定 P2t-5，D-p）：调机态（门关）候选退步也照用、最近一次回测与效果条标「比调之前差」；生产态（门开）不生效
TEST_CASE("P2-t3 controller: with the gate off a worse candidate still goes live and is marked worse; with the gate on it does not go live") {
    {
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->setGateWorse(false);
        rig.pScript->bCandFailOnSamples = true;   // 20261026 ZJH 候选在样本上找不到：退步
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->onlineVersion() > 0);                                   // 20261026 ZJH 照用了
        CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
        CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("worse")).toBool());
        CHECK(rig.pCtl->currentEffect().bWorse);
    }
    {
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pScript->bCandFailOnSamples = true;
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->onlineVersion() == 0);                                  // 20261026 ZJH 门：没生效
        CHECK_FALSE(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
    }
}

// 20261026 ZJH P2-t4（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-6，D-p）：调机态建模参数改了马上重训——
// 防抖后自己训（线上就是新的、草稿清掉）；值没变不训；连着两下合成一次；关掉（生产态）不训
TEST_CASE("P2-t4 controller: with live retrain on a model key change trains by itself after the debounce; the same value does not; two quick changes train once; off means no training") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    rig.pCtl->setLiveRetrain(true);
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    CHECK(rig.pCtl->retrainScheduled());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toBool());
    CHECK(ctlNode(rig)->params.value(QStringLiteral("numLevels")).toInt() == 5);   // 20261026 ZJH 线上是新的
    CHECK_FALSE(rig.pCtl->draft().dirty());
    // 20261026 ZJH 同值：不排
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    CHECK_FALSE(rig.pCtl->retrainScheduled());
    // 20261026 ZJH 连着两下：只训一次、按最后那个值
    spy.clear();
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 4);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 6);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    {
        QElapsedTimer t;   // 20261026 ZJH 再等一个防抖周期：不该有第二次
        t.start();
        while (t.elapsed() < 2 * TemplatePageController::kRetrainDebounceMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(spy.count() == 1);
    CHECK(ctlNode(rig)->params.value(QStringLiteral("numLevels")).toInt() == 6);
    // 20261026 ZJH 改了又改回线上值：排着的撤掉
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 3);
    CHECK(rig.pCtl->retrainScheduled());
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 6);
    CHECK_FALSE(rig.pCtl->retrainScheduled());
    // 20261026 ZJH 关掉：改了只进草稿
    rig.pCtl->setLiveRetrain(false);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 3);
    CHECK_FALSE(rig.pCtl->retrainScheduled());
    CHECK(rig.pCtl->draft().dirty());
}

TEST_CASE("P2-t4 controller: a live retrain is one undo step back to the old model") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const QString strOrig = rig.refImage();   // 20261026 ZJH 原来的参考图
    rig.pCtl->setGateWorse(false);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.refImage() != strOrig);
    CHECK(ctlNode(rig)->params.value(QStringLiteral("numLevels")).toInt() == 5);
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.refImage() == strOrig);   // 20261026 ZJH 回到旧模型（候选文件从不覆盖：旧主干逐字节还在）
    CHECK(ctlNode(rig)->params.value(QStringLiteral("numLevels")).toInt() == 0);
}

// 20261104 ZJH P5-6 掩模涂抹的两层一次进草稿（页面每涂一笔交一次）：一步撤销、步名带模板名；两层都没变不记步；擦光记成清空；
// 调机马上重训——训练在途时又涂了（边训边涂）：那次结果作废、草稿留着、按最新的再训；撤掉这次重训草稿放回（连按撤销掩模一路变少，不忽有忽无）
TEST_CASE("P5-6 controller: setMaskLayers puts both layers in the draft as one undo step; no change records nothing; a retrain overtaken by a new stroke is dropped and redone; undo goes back stroke by stroke") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    const auto rect = [](double dR1, double dC1, double dR2, double dC2) {   // 20261104 ZJH 一个轴对齐矩形（含端点）
        HalconCpp::HRegion ho;
        ho.GenRectangle1(dR1, dC1, dR2, dC2);
        return ho;
    };
    // 20261104 ZJH ① 两层一次进草稿：一步，步名带模板名
    const int nIdx0 = session.stack()->index();
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), rect(30, 30, 39, 39), QStringLiteral("涂一笔"));
    CHECK(session.stack()->index() == nIdx0 + 1);
    CHECK(session.stack()->text(nIdx0).contains(QStringLiteral("形状匹配")));
    CHECK(session.stack()->text(nIdx0).contains(QStringLiteral("涂一笔")));
    CHECK(rig.pCtl->draft().bMask);
    CHECK(rig.pCtl->draft().bClutter);
    // 20261104 ZJH ② 同样的两层再交一次（关注涂在空白上、同一块再贴一次）：不记步、不通知刷新（也就不排重训）
    {
        QSignalSpy spyChanged(rig.pCtl.get(), &TemplatePageController::changed);
        rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), rect(30, 30, 39, 39), QStringLiteral("涂一笔"));
        CHECK(session.stack()->index() == nIdx0 + 1);
        CHECK(spyChanged.count() == 0);
    }
    // 20261104 ZJH ③ 擦光：记成清空（训练时写空）
    rig.pCtl->setMaskLayers(HalconCpp::HRegion(), HalconCpp::HRegion(), QStringLiteral("全擦"));
    CHECK(session.stack()->index() == nIdx0 + 2);
    CHECK_FALSE(rig.pCtl->draft().bMask);
    CHECK(rig.pCtl->draft().bMaskCleared);
    CHECK(rig.pCtl->draft().bClutterCleared);
    // 20261104 ZJH ④ 边训边涂：涂一笔 → 防抖到点开训 → 训练在途时又涂一笔 → 训完后涂的还在、接着再训 → 再训完草稿清掉、线上两块都在
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    CHECK(rig.pCtl->retrainScheduled());
    {
        QElapsedTimer t;   // 20261104 ZJH 等防抖到点、训练开跑
        t.start();
        while (!rig.pCtl->busy() && t.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    REQUIRE(rig.pCtl->busy());
    const int nIdxStrokes = session.stack()->index();   // 20261104 ZJH 「涂一笔」之后
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19).Union2(rect(50, 50, 59, 59)), HalconCpp::HRegion(), QStringLiteral("又涂一笔"));   // 20261104 ZJH 训练在途时又涂
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(spy.count() == 1);
    CHECK_FALSE(spy.at(0).at(0).toBool());                    // 20261104 ZJH 那次按旧草稿训的：作废
    CHECK(session.stack()->index() == nIdxStrokes + 1);       // 20261104 ZJH 没登记训练步
    HalconCpp::HRegion hoNow;   // 20261104 ZJH 此刻该画的掩模
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(200.0));   // 20261104 ZJH 后涂的那一块还在（草稿）
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->retrainScheduled());                      // 20261104 ZJH 按最新的再训
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(spy.count() == 2);
    CHECK(spy.at(1).at(0).toBool());                          // 20261104 ZJH 这次生效
    CHECK_FALSE(rig.pCtl->draft().dirty());                   // 20261104 ZJH 训完：草稿清掉
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(200.0));   // 20261104 ZJH 线上就是两块
    REQUIRE(session.stack()->index() == nIdxStrokes + 2);     // 20261104 ZJH 栈：…[涂一笔][又涂一笔][训练]
    // 20261104 ZJH 连按撤销：掩模一路变少——撤训练（两块回到草稿，照样看得见）→ 撤「又涂一笔」（剩一块）→ 撤「涂一笔」（没有）
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(200.0));
    CHECK(rig.pCtl->draft().dirty());
    REQUIRE(session.undo(&strWhy));
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(100.0));
    REQUIRE(session.undo(&strWhy));
    CHECK((!rig.pCtl->currentMaskRegion(&hoNow) || maskRegionArea(hoNow) == 0.0));
}

namespace {
// 20261104 ZJH P5-6b：推事件循环直到条件成立（最多 nMs）
bool pumpCtlUntil(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return fn();
}
// 20261104 ZJH P5-6b：recipes 下涂抹预览的临时文件数（标签「p<序号>-<时刻>」）
int previewFileCount(const QString& strRecipes) {
    int n = 0;
    const QRegularExpression re(QStringLiteral("\\.p\\d+-\\d{8}T"));
    QDirIterator it(strRecipes, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (re.match(QFileInfo(it.next()).fileName()).hasMatch()) ++n;
    }
    return n;
}
// 20261104 ZJH P5-6b 评审 5：recipes 下涂抹预览的临时文件名（排好序）
QStringList previewFileNames(const QString& strRecipes) {
    QStringList lst;
    const QRegularExpression re(QStringLiteral("\\.p\\d+-\\d{8}T"));
    QDirIterator it(strRecipes, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strName = QFileInfo(it.next()).fileName();
        if (re.match(strName).hasMatch()) lst << strName;
    }
    lst.sort();
    return lst;
}
// 20261104 ZJH P5-6b：先正式训一版（把线上那份登记上：之后每次正式训都只多一版）
void trainBaseline(CtlRig& rig) {
    rig.pCtl->setLiveRetrain(false);
    rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 4);
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE_FALSE(rig.pCtl->draft().dirty());
}
}   // namespace

// 20261104 ZJH P5-6b（用户 11-04「每涂一笔就多一个版本」→「改成这样」）：涂抹段里每笔只预览——线上、版本、撤销栈都不动，预览的临时文件只留最新一份；
// 段结束（离开掩模工具）正式训一次：一个版本、一步训练撤销，临时文件全删
TEST_CASE("P5-6b controller: in a mask session strokes only preview (online, versions and the undo stack untouched); ending the session trains once and removes the preview files") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(600000);   // 20261104 ZJH 停手不会到点：只有段结束才正式训
    const auto rect = [](double dR1, double dC1, double dR2, double dC2) {
        HalconCpp::HRegion ho;
        ho.GenRectangle1(dR1, dC1, dR2, dC2);
        return ho;
    };
    const QString strRef0 = rig.refImage();                 // 20261104 ZJH 线上那份的参考图
    const qsizetype nVer0 = rig.pCtl->versionRows().size();  // 20261104 ZJH 版本数
    const int nIdx0 = session.stack()->index();             // 20261104 ZJH 栈位
    rig.pCtl->setMaskSession(true);
    CHECK(rig.pCtl->maskSession());
    // 20261104 ZJH 第一笔：只排预览与停手正式训
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    CHECK_FALSE(rig.pCtl->retrainScheduled());
    CHECK(rig.pCtl->maskCommitPending());
    REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->maskPreviewShown() && !rig.pCtl->maskPreviewPending(); }, 15000));
    CHECK(rig.refImage() == strRef0);                       // 20261104 ZJH 线上没动
    CHECK(rig.pCtl->versionRows().size() == nVer0);         // 20261104 ZJH 版本没加
    CHECK(session.stack()->index() == nIdx0 + 1);           // 20261104 ZJH 栈里只多那一笔
    CHECK(rig.pCtl->draft().dirty());
    CHECK_FALSE(rig.pCtl->busy());                          // 20261104 ZJH 预览不算「训练中」（撤销照常）
    const int nFiles1 = previewFileCount(rig.strRecipes);
    CHECK(nFiles1 > 0);                                     // 20261104 ZJH 预览的临时文件在
    const QStringList lstFiles1 = previewFileNames(rig.strRecipes);
    {
        QMutexLocker l(&rig.pScript->mutex);                // 20261104 ZJH 评审 5：评的是候选（参考图带预览标签），不是线上那份
        REQUIRE_FALSE(rig.pScript->vecSeen.isEmpty());
        CHECK(rig.pScript->vecSeen.last().strRef.contains(QStringLiteral(".p")));
    }
    // 20261104 ZJH 第二笔：预览换成新的，上一份的临时文件删掉（只留一份）
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19).Union2(rect(30, 30, 39, 39)), HalconCpp::HRegion(), QStringLiteral("又涂一笔"));
    REQUIRE(rig.pCtl->maskPreviewPending());
    REQUIRE(pumpCtlUntil([&rig] { return !rig.pCtl->maskPreviewPending(); }, 15000));
    CHECK(rig.pCtl->maskPreviewShown());
    CHECK(previewFileCount(rig.strRecipes) == nFiles1);
    CHECK(previewFileNames(rig.strRecipes) != lstFiles1);   // 20261104 ZJH 评审 5：换成了新的一份（不是第二笔的预览静默丢了）
    CHECK(session.stack()->index() == nIdx0 + 2);
    CHECK(rig.pCtl->versionRows().size() == nVer0);
    // 20261104 ZJH 段里撤一笔：重新预览（模型跟着草稿走）；重做回来同样
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pCtl->maskPreviewPending());
    REQUIRE(pumpCtlUntil([&rig] { return !rig.pCtl->maskPreviewPending(); }, 15000));
    CHECK(session.stack()->index() == nIdx0 + 1);
    REQUIRE(session.redo(&strWhy));
    CHECK(rig.pCtl->maskPreviewPending());
    REQUIRE(pumpCtlUntil([&rig] { return !rig.pCtl->maskPreviewPending(); }, 15000));
    CHECK(session.stack()->index() == nIdx0 + 2);
    CHECK(rig.pCtl->versionRows().size() == nVer0);
    // 20261104 ZJH 段结束：当场正式训一次
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    rig.pCtl->setMaskSession(false);
    CHECK_FALSE(rig.pCtl->maskSession());
    CHECK(rig.pCtl->busy());                                // 20261104 ZJH 开训了
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toBool());
    CHECK(rig.pCtl->versionRows().size() == nVer0 + 1);     // 20261104 ZJH 这一段只多一版
    CHECK(session.stack()->index() == nIdx0 + 3);           // 20261104 ZJH 两笔 + 一步训练
    CHECK(rig.refImage() != strRef0);                       // 20261104 ZJH 线上换成新的
    CHECK(previewFileCount(rig.strRecipes) == 0);           // 20261104 ZJH 临时文件全删
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK_FALSE(rig.pCtl->maskPreviewShown());              // 20261104 ZJH 画的是线上那份的评估
    HalconCpp::HRegion hoNow;
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(200.0));
}

// 20261104 ZJH P5-6b：涂抹段里停手到点就正式训一次（段照常开着，接着涂又是新的一段计时）；没正式训的笔段结束时补训
TEST_CASE("P5-6b controller: in a mask session stopping for the idle time trains once and the session stays open; strokes after it train again when the session ends") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(1500);   // 20261104 ZJH 停手 1.5 s 正式训
    const auto rect = [](double dR1, double dC1, double dR2, double dC2) {
        HalconCpp::HRegion ho;
        ho.GenRectangle1(dR1, dC1, dR2, dC2);
        return ho;
    };
    const qsizetype nVer0 = rig.pCtl->versionRows().size();
    const int nIdx0 = session.stack()->index();
    rig.pCtl->setMaskSession(true);
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19).Union2(rect(30, 30, 39, 39)), HalconCpp::HRegion(), QStringLiteral("又涂一笔"));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished, 30000));   // 20261104 ZJH 停手到点
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->maskSession());                          // 20261104 ZJH 段还开着
    CHECK(rig.pCtl->versionRows().size() == nVer0 + 1);      // 20261104 ZJH 两笔一版
    CHECK(previewFileCount(rig.strRecipes) == 0);            // 20261104 ZJH 正式训一开跑，预览的临时文件就删了
    CHECK(session.stack()->index() == nIdx0 + 3);
    CHECK_FALSE(rig.pCtl->maskCommitPending());
    // 20261104 ZJH 接着涂一笔、不等停手就结束段：补训一次
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("擦回去"));
    CHECK(rig.pCtl->maskCommitPending());
    rig.pCtl->setMaskSession(false);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->versionRows().size() == nVer0 + 2);
    CHECK(previewFileCount(rig.strRecipes) == 0);
    // 20261104 ZJH 没涂过的段：开了又关，不训
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    rig.pCtl->setMaskSession(true);
    rig.pCtl->setMaskSession(false);
    CHECK_FALSE(rig.pCtl->busy());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(spy.count() == 0);
}

// 20261105 ZJH P6-2：对位位置工位的 Mark 用几何定位——清单里是「几何定位」条目（不训练、不拦标定）；框是工具自己的搜索框、形状跟着工具；
// 图上拖框直接写进方案（进撤销栈）、照节点参数在这张图上评一次（按端口口径找到、读出位置）；找顶点两个框能切；Blob 的框跟着 shape
namespace {
struct LocRig {
    QTemporaryDir tmp;
    QString strRecipes;
    Solution sol;
    std::unique_ptr<TemplatePageController> pCtl;
    const QString strSt = QStringLiteral("装配1·对象1");
    const QString strKey = QStringLiteral("装配1·对象1/Mark");
    // 20261110 ZJH Mark 工具链走查：fnPrep 在建控制器前改方案（挂链上工具），fnEval 换评估器（假评估器回一个不是单位阵的基准）
    explicit LocRig(const QString& strLoc, const std::function<void(Solution&)>& fnPrep = {},
                    const std::function<std::unique_ptr<ITemplateEvaluator>()>& fnEval = {}) {
        REQUIRE(tmp.isValid());
        strRecipes = tmp.path() + QStringLiteral("/recipes");
        QDir().mkpath(strRecipes);
        sol = Solution::makeEmpty(QStringLiteral("几何定位"));
        sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
        StationDef st;   // 20261105 ZJH 装配工位（拍照位置表由 applyPositionTable 建位置工位）
        st.strName = QStringLiteral("装配1");
        st.trigger = quartz::vision::TriggerMode::Software;
        quartz::assembly::storeAssemblyDef(&st, quartz::assembly::AssemblyDef());
        sol.stations.push_back(st);
        quartz::assembly::AssemblyDef d;
        for (const auto& [strName, eRole] : {std::pair<QString, quartz::assembly::AsmRole>{QStringLiteral("目标1"), quartz::assembly::AsmRole::Target},
                                             {QStringLiteral("对象1"), quartz::assembly::AsmRole::Object}}) {
            quartz::assembly::AsmPosition p;
            p.strName = strName;
            p.strCamera = QStringLiteral("相机1");
            p.eRole = eRole;
            p.nPoint = 1;
            d.vecPositions.push_back(p);
        }
        d.vecPositions[1].strLocator = strLoc;
        QString strErr;
        REQUIRE_MESSAGE(quartz::assembly::applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
        TemplatePageHooks h;
        h.fnCurrentFrame = [](const QString&) {   // 20261105 ZJH 暗底上一个亮圆（圆心 行 100、列 120，半径 30）
            HalconCpp::HImage img;
            img.GenImageConst("byte", 240, 240);
            img = img.ScaleImage(0.0, 30.0);
            HalconCpp::HRegion disc;
            disc.GenCircle(100.0, 120.0, 30.0);
            auto p = std::make_shared<abi::Frame>();
            p->hoImage = img.PaintRegion(disc, 220.0, "fill");
            return p;
        };
        h.fnPermitEdit = [] { return true; };
        h.fnUser = [] { return QStringLiteral("工程师甲"); };
        h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<LocalTemplateEvaluator>(ctlReg())); };   // 20261105 ZJH 真评估（真插件）
        h.strRecipesDir = strRecipes;
        if (fnEval) h.fnMakeEvaluator = fnEval;   // 20261110 ZJH 用例自带评估器
        if (fnPrep) fnPrep(sol);                  // 20261110 ZJH 建控制器前改方案
        pCtl = std::make_unique<TemplatePageController>(sol, ctlReg(), h);
        pCtl->refresh();
    }
    QVariant nodeParam(const QString& strParam) const { return sol.station(strSt)->flow.node(QStringLiteral("Mark"))->params.value(strParam); }
};
}   // namespace

TEST_CASE("P6-2 controller: a position station's find-circle Mark is a locator entry; drawing its search box writes it live (undoable) and re-evaluates") {
    LocRig rig(QStringLiteral("circle"));
    const TemplateEntry* pListed = nullptr;
    for (const TemplateEntry& e : rig.pCtl->entries().vecEntries) {
        if (e.key() == rig.strKey) pListed = &e;
    }
    REQUIRE(pListed != nullptr);
    CHECK(pListed->eKind == TrainKind::Locator);
    CHECK(isNodeTrained(rig.sol, ctlReg(), rig.strSt, QStringLiteral("Mark"), rig.strRecipes));   // 20261105 ZJH 不用训练：标定门 / 向导不拦
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("不用训练"));
    CHECK(rig.pCtl->locatorRois() == QStringList{QStringLiteral("circleRoi")});
    CHECK(rig.pCtl->locatorRoi() == QStringLiteral("circleRoi"));
    CHECK(rig.pCtl->currentRoiShape() == QStringLiteral("circle"));
    const QStringList lstParams = rig.pCtl->locatorParamKeys();
    CHECK(lstParams.contains(QStringLiteral("threshold")));          // 20261105 ZJH 现场档
    CHECK(lstParams.contains(QStringLiteral("transition")));
    CHECK_FALSE(lstParams.contains(QStringLiteral("circleRoi")));    // 20261105 ZJH 框在图上改
    CHECK_FALSE(lstParams.contains(QStringLiteral("sigma")));        // 20261105 ZJH 专家档不露
    CHECK(rig.pCtl->statusText().contains(QStringLiteral("不用训练")));
    CHECK_FALSE(rig.pCtl->train());                                  // 20261105 ZJH 不训练
    // 20261105 ZJH 缺省框（256/320/40）落在 240×240 的图外：没找到
    CHECK_FALSE(rig.pCtl->lastEval().bFound);
    // 20261105 ZJH 拖框：直接写进方案（不进草稿）、重评找到圆心
    const QVariantMap roi{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 30.0}};
    rig.pCtl->onRoiDrawn(roi);
    CHECK(rig.nodeParam(QStringLiteral("circleRoi")).toMap() == roi);
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->displayRoi() == roi);
    REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->lastEval().bFound; }, 15000));
    CHECK(std::abs(rig.pCtl->lastEval().dX - 120.0) < 1.0);
    CHECK(std::abs(rig.pCtl->lastEval().dY - 100.0) < 1.0);
    CHECK(rig.pCtl->currentEffect().strInfo.contains(QStringLiteral("找到")));
    // 20261105 ZJH 撤销：框回原来那个（方案里）
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.nodeParam(QStringLiteral("circleRoi")).toMap() != roi);
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->displayRoi() != roi);
    // 20261105 ZJH 改右栏参数：同样直接写进方案
    REQUIRE(rig.pCtl->setLive(QStringLiteral("threshold"), 35.0));
    CHECK(rig.nodeParam(QStringLiteral("threshold")).toDouble() == doctest::Approx(35.0));
}

TEST_CASE("P6-2 controller: find corner has two switchable search boxes and hides emitBase; Blob's box follows its shape") {
    {
        LocRig rig(QStringLiteral("corner"));
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->current()->eKind == TrainKind::Locator);
        CHECK(rig.pCtl->locatorRois() == QStringList({QStringLiteral("roiA"), QStringLiteral("roiB")}));
        CHECK(rig.pCtl->locatorRoi() == QStringLiteral("roiA"));
        CHECK(rig.pCtl->currentRoiShape() == QStringLiteral("rect2"));
        CHECK(rig.pCtl->setLocatorRoi(QStringLiteral("roiB")));
        CHECK(rig.pCtl->locatorRoi() == QStringLiteral("roiB"));
        CHECK_FALSE(rig.pCtl->setLocatorRoi(QStringLiteral("nope")));
        // 20261105 ZJH 变异补漏：换到别的条目再回来——改的框回第一个
        REQUIRE(rig.pCtl->select(QStringLiteral("装配1·目标1/Mark")));
        REQUIRE(rig.pCtl->select(rig.strKey));
        CHECK(rig.pCtl->locatorRoi() == QStringLiteral("roiA"));
        REQUIRE(rig.pCtl->setLocatorRoi(QStringLiteral("roiB")));
        CHECK(rig.pCtl->displayRoi() == rig.pCtl->liveParams().value(QStringLiteral("roiB")).toMap());   // 20261105 ZJH 有效值（没写过的取规格缺省）
        CHECK_FALSE(rig.pCtl->locatorParamKeys().contains(QStringLiteral("emitBase")));   // 20261105 ZJH 位置工位必须发基准：不露
        // 20261105 ZJH 改第二个框：写的是 roiB，roiA 不动
        const QVariantMap roiA0 = rig.pCtl->liveParams().value(QStringLiteral("roiA")).toMap();   // 20261105 ZJH 有效值
        QVariantMap roiB = rig.pCtl->liveParams().value(QStringLiteral("roiB")).toMap();
        REQUIRE_FALSE(roiB.isEmpty());
        roiB.insert(QStringLiteral("row"), roiB.value(QStringLiteral("row")).toDouble() + 5.0);
        rig.pCtl->onRoiDrawn(roiB);
        CHECK(rig.nodeParam(QStringLiteral("roiB")).toMap() == roiB);
        CHECK(rig.pCtl->liveParams().value(QStringLiteral("roiA")).toMap() == roiA0);
    }
    {
        LocRig rig(QStringLiteral("blob"));
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QStringList lstNow = rig.pCtl->locatorRois();
        REQUIRE(lstNow.size() == 1);   // 20261105 ZJH 三个框只露 shape 选的那一个
        CHECK(rig.pCtl->locatorParamKeys().contains(QStringLiteral("shape")));
        REQUIRE(rig.pCtl->setLive(QStringLiteral("shape"), QStringLiteral("circle")));
        CHECK(rig.pCtl->locatorRois() == QStringList{QStringLiteral("roiCircle")});
        CHECK(rig.pCtl->currentRoiShape() == QStringLiteral("circle"));
        // 20261105 ZJH P6 评审 2：手柄还挂在旧形状（轴向矩形）上时松手——形状对不上，不写进圆框
        const QVariant varCircle0 = rig.pCtl->liveParams().value(QStringLiteral("roiCircle"));
        rig.pCtl->onRoiDrawn(QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 10.0}, {QStringLiteral("r2"), 50.0}, {QStringLiteral("c2"), 50.0}});
        CHECK(rig.pCtl->liveParams().value(QStringLiteral("roiCircle")) == varCircle0);
        const QVariantMap circle{{QStringLiteral("row"), 60.0}, {QStringLiteral("col"), 70.0}, {QStringLiteral("radius"), 20.0}};
        rig.pCtl->onRoiDrawn(circle);   // 20261105 ZJH 形状对上：写
        CHECK(rig.nodeParam(QStringLiteral("roiCircle")).toMap() == circle);
    }
    {   // 20261105 ZJH P6 评审 10：灰度匹配当位置 Mark——模板类条目，版本清单另起（文件键带类型后缀），形状匹配那份照旧叫 Mark
        LocRig rig(QStringLiteral("ncc"));
        const TemplateEntry* pNcc = nullptr;
        for (const TemplateEntry& e : rig.pCtl->entries().vecEntries) {
            if (e.key() == rig.strKey) pNcc = &e;
        }
        REQUIRE(pNcc != nullptr);
        CHECK(pNcc->eKind == TrainKind::Template);
        CHECK(pNcc->fileKey() == QStringLiteral("Mark~NccMatch"));
        LocRig rigShape{QString()};   // 20261105 ZJH 花括号：圆括号会被当成函数声明
        for (const TemplateEntry& e : rigShape.pCtl->entries().vecEntries) {
            if (e.key() == rigShape.strKey) CHECK(e.fileKey() == QStringLiteral("Mark"));
        }
    }
}

// 20261104 ZJH P5-6b 评审 1：段里撤 / 重做一笔只预览、不计停手；撤掉段里那次训练，停手计时不会把它训回来，重做还在，段结束也不补训
TEST_CASE("P5-6b controller: undo in a mask session only previews; undoing the session's training is not trained back by the idle timer and redo stays") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(800);   // 20261104 ZJH 停手 0.8 s 正式训
    const auto rect = [](double dR1, double dC1, double dR2, double dC2) {
        HalconCpp::HRegion ho;
        ho.GenRectangle1(dR1, dC1, dR2, dC2);
        return ho;
    };
    rig.pCtl->setMaskSession(true);
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished, 30000));   // 20261104 ZJH 停手到点训了一版
    REQUIRE(waitIdle(rig.pCtl.get()));
    const qsizetype nVer1 = rig.pCtl->versionRows().size();
    rig.pCtl->setMaskLayers(rect(10, 10, 19, 19).Union2(rect(30, 30, 39, 39)), HalconCpp::HRegion(), QStringLiteral("又涂一笔"));
    CHECK(rig.pCtl->maskCommitPending());
    QString strWhy;
    REQUIRE(session.undo(&strWhy));                      // 20261104 ZJH 撤「又涂一笔」
    CHECK_FALSE(rig.pCtl->maskCommitPending());          // 20261104 ZJH 撤销不计停手
    CHECK(rig.pCtl->maskPreviewPending());               // 20261104 ZJH 只重新预览（这里草稿回到线上那样：画线上那份）
    REQUIRE(pumpCtlUntil([&rig] { return !rig.pCtl->maskPreviewPending(); }, 15000));
    REQUIRE(session.undo(&strWhy));                      // 20261104 ZJH 撤段里那次训练（草稿放回）
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->draft().dirty());
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    {
        QElapsedTimer t;   // 20261104 ZJH 等过两个停手周期：不该自己训回来
        t.start();
        while (t.elapsed() < 2500) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(spy.count() == 0);
    CHECK(session.stack()->canRedo());                   // 20261104 ZJH 重做还在
    CHECK(rig.pCtl->versionRows().size() == nVer1);
    rig.pCtl->setMaskSession(false);                     // 20261104 ZJH 段结束也不补训（撤掉的训练不自动训回来）
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK_FALSE(rig.pCtl->busy());
    CHECK(spy.count() == 0);
}

// 20261104 ZJH P5-6b 评审 1：段里还欠着没训的笔时撤一笔（草稿仍然有改动）——停手计时撤掉、不自动训（不截断重做），段结束再补训
TEST_CASE("P5-6b controller: undoing a stroke while earlier strokes are still untrained does not start the idle training; the session end trains them") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(800);
    const qsizetype nVer0 = rig.pCtl->versionRows().size();
    HalconCpp::HRegion hoA, hoB;
    hoA.GenRectangle1(10.0, 10.0, 19.0, 19.0);
    hoB.GenRectangle1(30.0, 30.0, 39.0, 39.0);
    rig.pCtl->setMaskSession(true);
    rig.pCtl->setMaskLayers(hoA, HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    rig.pCtl->setMaskLayers(hoA.Union2(hoB), HalconCpp::HRegion(), QStringLiteral("又涂一笔"));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));                     // 20261104 ZJH 撤「又涂一笔」：草稿还剩「涂一笔」
    CHECK(rig.pCtl->draft().dirty());
    CHECK_FALSE(rig.pCtl->maskCommitPending());         // 20261104 ZJH 撤销不计停手
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::trainFinished);
    {
        QElapsedTimer t;   // 20261104 ZJH 等过两个停手周期：不自己训
        t.start();
        while (t.elapsed() < 2500) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(spy.count() == 0);
    CHECK(session.stack()->canRedo());                  // 20261104 ZJH 重做还在
    rig.pCtl->setMaskSession(false);                    // 20261104 ZJH 段结束：补训「涂一笔」
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->versionRows().size() == nVer0 + 1);
    HalconCpp::HRegion hoNow;
    REQUIRE(rig.pCtl->currentMaskRegion(&hoNow));
    CHECK(maskRegionArea(hoNow) == doctest::Approx(100.0));
}

// 20261104 ZJH P5-6b 评审 5：控制器析构时预览还在评——临时文件照样删干净
TEST_CASE("P5-6b controller: destroying the controller while a preview is being evaluated leaves no preview files") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(600000);
    HalconCpp::HRegion hoA;
    hoA.GenRectangle1(10.0, 10.0, 19.0, 19.0);
    rig.pCtl->setMaskSession(true);
    rig.pScript->nSleepMs = 1500;                        // 20261104 ZJH 评估拉长：析构时还在评
    const int nCalls0 = rig.pScript->nCalls.load();      // 20261104 ZJH 评估开跑前的次数
    rig.pCtl->setMaskLayers(hoA, HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    // 20261104 ZJH 等预览评估真开跑（假评估器进门就计数，接着睡 1.5 s）：析构时它在评、文件在用
    REQUIRE(pumpCtlUntil([&rig, nCalls0] { return rig.pScript->nCalls.load() > nCalls0; }, 10000));
    REQUIRE(previewFileCount(rig.strRecipes) > 0);
    rig.pCtl.reset();                                    // 20261104 ZJH 析构（停作业、等线程）
    CHECK(pumpCtlUntil([&rig] { return previewFileCount(rig.strRecipes) == 0; }, 5000));
    rig.pScript->nSleepMs = 0;
}

// 20261104 ZJH P5-6b 评审：启动清扫只删旧的涂抹预览临时文件（新的、正式版本的不碰）
TEST_CASE("P5-6b sweepStalePreviewFiles removes old preview files only") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDir = tmp.path() + QStringLiteral("/assets/工位1");
    QDir().mkpath(strDir);
    const auto touch = [&strDir](const QString& strName, qint64 nAgeMs) {
        const QString strPath = strDir + QLatin1Char('/') + strName;
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(QDateTime::currentDateTime().addMSecs(-nAgeMs), QFileDevice::FileModificationTime));
        f.close();
        return strPath;
    };
    const QString strOld = touch(QStringLiteral("形状匹配.p3-20261104T101500123.ref.png"), 3600 * 1000);     // 20261104 ZJH 一小时前的预览
    const QString strNew = touch(QStringLiteral("形状匹配.p4-20261104T221500456.mask.hobj"), 1000);        // 20261104 ZJH 刚写的预览
    const QString strVer = touch(QStringLiteral("形状匹配.v3-20261104T101500.ref.png"), 3600 * 1000);       // 20261104 ZJH 正式版本
    CHECK(sweepStalePreviewFiles(tmp.path(), 10 * 60 * 1000) == 1);
    CHECK_FALSE(QFile::exists(strOld));
    CHECK(QFile::exists(strNew));
    CHECK(QFile::exists(strVer));
}

// 20261026 ZJH P2-t5（裁定 P2t-7）：训练图上点模型轮廓——那一段并进掩模草稿、自动的对比度键锁成读回值、原点钉在原来的参考点；
// 点偏了拒；调机态马上重训（排上防抖）
TEST_CASE("P2-t5 controller: clicking the model contour on the training image erases that stretch into the draft mask, locks auto contrast, pins the origin and schedules a retrain") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    // 20261026 ZJH 线上模型的轮廓与摘要（参考图旁）：一条 200 px 横线，模型坐标系原点在 (0, 0)，重心 (20, 10)
    const QString strStem = rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref");
    {
        HalconCpp::HXLDCont cont;
        HalconCpp::HTuple htR, htC;
        for (int i = 0; i <= 200; ++i) {
            htR.Append(5.0);
            htC.Append(static_cast<double>(i));
        }
        cont.GenContourPolygonXld(htR, htC);
        cont.WriteObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        QFile f(strStem + QStringLiteral(".model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 20.0}, {QStringLiteral("domainCentroidCol"), 10.0}, {QStringLiteral("roi"), QJsonObject()},
                                          {QStringLiteral("contrastHigh"), 31.0}, {QStringLiteral("contrastLow"), 15.0}, {QStringLiteral("minContrast"), 7.0}}).toJson());
    }
    REQUIRE(rig.pCtl->eraseCapable());
    rig.pCtl->setLiveRetrain(true);
    CHECK_FALSE(rig.pCtl->eraseContourAt(80.0, 110.0, 6.0));   // 20261026 ZJH 离边 55 px：没点中
    CHECK_FALSE(rig.pCtl->draft().dirty());
    REQUIRE(rig.pCtl->eraseContourAt(27.0, 110.0, 6.0));      // 20261026 ZJH 参考图上那条线在行 25：点在线下 2 px
    const TemplateDraft d = rig.pCtl->draft();
    REQUIRE(d.bMask);
    CHECK(d.hoMask.TestRegionPoint(25, 110));
    CHECK_FALSE(d.hoMask.TestRegionPoint(25, 20));             // 20261026 ZJH 只擦点击处两边各 30 px
    CHECK(d.modelParams.value(QStringLiteral("minContrast")).toInt() == 7);   // 20261026 ZJH 自动的最小对比度锁成读回值
    CHECK_FALSE(d.modelParams.contains(QStringLiteral("contrast")));      // 20261026 ZJH 对比度手填（缺省 20）：不动
    CHECK_FALSE(d.modelParams.contains(QStringLiteral("contrastLow")));   // 20261026 ZJH 低阈 0 在对比度手填时是「同高阈」：不锁
    CHECK(d.bOrigin);
    CHECK(d.dOriginRow == doctest::Approx(20.0));
    CHECK(d.dOriginCol == doctest::Approx(10.0));
    CHECK(rig.pCtl->retrainScheduled());
    // 20261026 ZJH 别的图上不让擦（轮廓在参考图坐标里）
    rig.pCtl->setLiveRetrain(false);
    rig.pCtl->setImageSource(TplImageSource::Current);
    CHECK_FALSE(rig.pCtl->eraseContourAt(27.0, 110.0, 6.0));
}

// 20261026 ZJH P2-t4 评审 S1 / I6：眼前不是训练图时改了只进草稿（不拿别的图重训）；自动重训撤销后草稿是干净的；
// P2-t3 评审 I2：变差照用的那一版记版本号，红标只对它
TEST_CASE("P2-t4 controller: off the training image a change only drafts; undoing a live retrain leaves a clean draft; the worse mark is tied to its version") {
    {
        CtlRig rig;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->setLiveRetrain(true);
        rig.pCtl->setImageSource(TplImageSource::Current);
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
        CHECK_FALSE(rig.pCtl->retrainScheduled());   // 20261026 ZJH 不是训练图：不排
        CHECK(rig.pCtl->draft().dirty());
    }
    {
        CtlRig rig;
        UndoSession session(rig.sol);
        rig.pCtl->setUndoSession(&session, [] { return true; });
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        rig.pCtl->setGateWorse(false);
        rig.pCtl->setLiveRetrain(true);
        rig.pScript->bCandFailOnSamples = true;   // 20261026 ZJH 候选退步：变差照用
        rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("version")).toInt() == rig.pCtl->onlineVersion());
        CHECK(rig.pCtl->currentEffect().bWorse);
        QString strWhy;
        REQUIRE(session.undo(&strWhy));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK_FALSE(rig.pCtl->draft().dirty());        // 20261026 ZJH 自动重训用掉的草稿不放回
        CHECK_FALSE(rig.pCtl->currentEffect().bWorse);  // 20261026 ZJH 线上不是那一版了：不红
    }
}

// 20261026 ZJH P2-t5 评审：对比度与低阈都自动时两个都锁成读回值（低阈在对比度手填时是「同高阈」，不锁）
TEST_CASE("P2-t5 controller: with contrast and its low threshold both automatic, erasing locks both to the read-back values") {
    CtlRig rig;
    rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("contrast"), 0);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strStem = rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref");
    {
        HalconCpp::HXLDCont cont;
        HalconCpp::HTuple htR, htC;
        for (int i = 0; i <= 200; ++i) {
            htR.Append(5.0);
            htC.Append(static_cast<double>(i));
        }
        cont.GenContourPolygonXld(htR, htC);
        cont.WriteObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        QFile f(strStem + QStringLiteral(".model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 20.0}, {QStringLiteral("domainCentroidCol"), 10.0}, {QStringLiteral("originRow"), 3.0},
                                          {QStringLiteral("roi"), QJsonObject()}, {QStringLiteral("contrastHigh"), 31.0}, {QStringLiteral("contrastLow"), 15.0},
                                          {QStringLiteral("minContrast"), 7.0}}).toJson());
    }
    REQUIRE(rig.pCtl->eraseContourAt(30.0, 110.0, 6.0));   // 20261026 ZJH 参考点行 = 20 + 3：线在行 28
    const TemplateDraft d = rig.pCtl->draft();
    CHECK(d.modelParams.value(QStringLiteral("contrast")).toInt() == 31);
    CHECK(d.modelParams.value(QStringLiteral("contrastLow")).toInt() == 15);
    CHECK(d.modelParams.value(QStringLiteral("minContrast")).toInt() == 7);
    CHECK(d.dOriginRow == doctest::Approx(23.0));   // 20261026 ZJH 原点钉在重心 + 偏移
}

// 20261026 ZJH P2-f2a（裁定 P2f2-3）：方案级工位（装配标定点）训练写共享 assets，不跟配方的资产目录走（删配方不能带走标定模板）；对照：普通工位写配方的
TEST_CASE("P2-f2a controller: a solution scoped entry trains into the shared assets; an ordinary one into the recipe's asset dir") {
    for (const bool bScoped : {true, false}) {
        INFO("scoped ", bScoped);
        CtlRig rig;
        rig.sol.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/φ8"));
        if (bScoped) rig.sol.station(QStringLiteral("工位1"))->extra.insert(QStringLiteral("solutionScoped"), true);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        REQUIRE(rig.pCtl->onlineVersion() == 2);
        const QString strRef = rig.refImage();
        INFO(strRef.toStdString());
        // 20261026 ZJH 评审次要 5：版本清单也跟着（共享 assets 下，不在配方的资产目录里）
        const bool bSharedVersions = QDir(rig.strRecipes + QStringLiteral("/assets/工位1/versions")).exists();
        const bool bRecipeVersions = QDir(rig.strRecipes + QStringLiteral("/assets/φ8/工位1/versions")).exists();
        if (bScoped) {
            CHECK(strRef.startsWith(QStringLiteral("assets/工位1/")));
            CHECK(bSharedVersions);
            CHECK_FALSE(bRecipeVersions);
        } else {
            CHECK(strRef.startsWith(QStringLiteral("assets/φ8/")));
            CHECK(bRecipeVersions);
            CHECK_FALSE(bSharedVersions);
        }
    }
}

// ============================================================================
// 20261101 ZJH P1-1 / P1-2（用户 11-01「别人家点进去就有图，不用每次跑一帧」）：工位「调机当前图」的规则、模板页当前帧走它、
// 「从文件打开…」与「上一张 / 下一张」
// ============================================================================
namespace {
// 20261101 ZJH 一帧：灰度 nGray 的图、采集时刻 nTsUs
abi::FramePtr p1Frame(int nGray, qint64 nTsUs) {
    auto p = std::make_shared<abi::Frame>();   // 20261101 ZJH 新帧
    p->hoImage = grayImage(nGray);             // 20261101 ZJH 像素
    p->nTsUs = nTsUs;                          // 20261101 ZJH 采集时刻
    return p;                                  // 20261101 ZJH 交回
}
// 20261101 ZJH 一张三通道彩图（三个通道灰度 30 / 60 / 90）
HImage p1ColorImage() { return grayImage(30).Compose3(grayImage(60), grayImage(90)); }
// 20261101 ZJH 一个工位：只有图像源（strSource / strImageFile；空 = 不设那个键）
StationDef p1Station(const QString& strSource, const QString& strImageFile) {
    StationDef st;                                   // 20261101 ZJH 工位
    st.strName = QStringLiteral("工位1");             // 20261101 ZJH 名字同 CtlRig
    FlowNode src;                                    // 20261101 ZJH 图像源
    src.strName = QStringLiteral("图像源");           // 20261101 ZJH 节点名
    src.strType = QStringLiteral("ImageSource");     // 20261101 ZJH 类型
    if (!strSource.isEmpty()) src.params.set(QStringLiteral("source"), strSource);           // 20261101 ZJH 来源
    if (!strImageFile.isEmpty()) src.params.set(QStringLiteral("imageFile"), strImageFile);  // 20261101 ZJH 图片路径
    st.flow.nodes << src;                            // 20261101 ZJH 放进流程
    return st;                                       // 20261101 ZJH 交回
}
// 20261101 ZJH 图的通道数（没初始化 = 0）
Hlong p1Channels(const abi::FramePtr& p) { return (p && p->hoImage.IsInitialized()) ? p->hoImage.CountChannels().L() : 0; }
// 20261101 ZJH 一个图片文件夹：a_01.png（灰）、b_02.png（彩）、c_03.bmp（灰）、notes.txt（不是图）
QString p1Folder(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");                                                    // 20261101 ZJH 目录
    QDir().mkpath(strDir);                                                                                       // 20261101 ZJH 建出来
    grayImage(40).WriteImage("png", 0, (strDir + QStringLiteral("/a_01.png")).toStdString().c_str());           // 20261101 ZJH 第一张
    p1ColorImage().WriteImage("png", 0, (strDir + QStringLiteral("/b_02.png")).toStdString().c_str());          // 20261101 ZJH 第二张（彩）
    grayImage(70).WriteImage("bmp", 0, (strDir + QStringLiteral("/c_03.bmp")).toStdString().c_str());           // 20261101 ZJH 第三张
    QFile f(strDir + QStringLiteral("/notes.txt"));                                                              // 20261101 ZJH 不是图
    if (f.open(QIODevice::WriteOnly)) f.write("x");                                                              // 20261101 ZJH 写一个字节
    return strDir;                                                                                               // 20261101 ZJH 交回目录
}
// 20261101 ZJH 两个路径是不是同一个文件
bool p1Same(const QString& a, const QString& b) { return QFileInfo(a) == QFileInfo(b); }
}   // namespace

TEST_CASE("P1-1 setup image: the newer of the editor frame and the run grid frame wins, one alone is used, the editor frame counts only on its own station, a camera source with neither gives nothing") {
    const StationDef def = p1Station(QString(), QString());   // 20261101 ZJH 相机来源（缺键）
    const abi::FramePtr pOld = p1Frame(10, 100);               // 20261101 ZJH 旧一帧
    const abi::FramePtr pNew = p1Frame(20, 200);               // 20261101 ZJH 新一帧
    // 20261101 ZJH 运行格子那帧新：运行格子赢
    SetupImage si = setupImageOf(def, QStringLiteral("工位1"), pOld, pNew);
    CHECK(si.pFrame == pNew);
    CHECK(si.eOrigin == SetupImageOrigin::RunGrid);
    // 20261101 ZJH 编辑器那帧新：编辑器赢
    si = setupImageOf(def, QStringLiteral("工位1"), pNew, pOld);
    CHECK(si.pFrame == pNew);
    CHECK(si.eOrigin == SetupImageOrigin::Editor);
    // 20261101 ZJH 只有一张：就用那张
    CHECK(setupImageOf(def, QStringLiteral("工位1"), pOld, nullptr).pFrame == pOld);
    CHECK(setupImageOf(def, QStringLiteral("工位1"), nullptr, pOld).pFrame == pOld);
    // 20261101 ZJH 编辑器在别的工位：它那帧不算；运行格子也没有 → 相机来源给空
    si = setupImageOf(def, QStringLiteral("工位2"), pNew, nullptr);
    CHECK(si.pFrame == nullptr);
    CHECK(si.eOrigin == SetupImageOrigin::None);
    CHECK(si.strProblem.isEmpty());
    CHECK(setupImageOf(def, QStringLiteral("工位2"), pNew, pOld).pFrame == pOld);   // 20261101 ZJH 编辑器不算时运行格子照用
    // 20261101 ZJH 没像素的帧（试跑的占位帧）不算
    CHECK(setupImageOf(def, QStringLiteral("工位1"), std::make_shared<abi::Frame>(), pOld).pFrame == pOld);
}

TEST_CASE("P1-1 setup image: with no frame a file source reads its picture, a folder source reads an existing file or the folder's first image by name, ${VAR} expands, color turns gray when toGray is on, problems are told") {
    QTemporaryDir tmp;                                   // 20261101 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = p1Folder(tmp.path());         // 20261101 ZJH 图片文件夹
    // 20261101 ZJH 单张图片：读 imageFile（彩图、toGray 缺省真 → 转成单通道）
    SetupImage si = setupImageOf(p1Station(QStringLiteral("file"), strDir + QStringLiteral("/b_02.png")), QString(), nullptr, nullptr);
    CHECK(si.eOrigin == SetupImageOrigin::SourceFile);
    CHECK(p1Same(si.strFile, strDir + QStringLiteral("/b_02.png")));
    CHECK(p1Channels(si.pFrame) == 1);
    CHECK(si.bConverted);
    // 20261101 ZJH toGray 关：照原样三通道
    StationDef defColor = p1Station(QStringLiteral("file"), strDir + QStringLiteral("/b_02.png"));
    defColor.flow.nodes[0].params.set(QStringLiteral("toGray"), false);
    si = setupImageOf(defColor, QString(), nullptr, nullptr);
    CHECK(p1Channels(si.pFrame) == 3);
    CHECK_FALSE(si.bConverted);
    CHECK_FALSE(sourceToGray(defColor));
    // 20261101 ZJH 文件夹（imageFile 是目录）：按名字排第一张 a_01.png
    const StationDef defFolder = p1Station(QStringLiteral("folder"), strDir);
    si = setupImageOf(defFolder, QString(), nullptr, nullptr);
    CHECK(p1Same(si.strFile, strDir + QStringLiteral("/a_01.png")));
    CHECK(p1Channels(si.pFrame) == 1);
    CHECK_FALSE(si.bConverted);   // 20261101 ZJH 本来就是灰图
    // 20261101 ZJH 文件夹（imageFile 是其中一张图）：就用那张
    si = setupImageOf(p1Station(QStringLiteral("folder"), strDir + QStringLiteral("/c_03.bmp")), QString(), nullptr, nullptr);
    CHECK(p1Same(si.strFile, strDir + QStringLiteral("/c_03.bmp")));
    // 20261101 ZJH ${VAR} 照图像源工具展开
    qputenv("QZ_P1_SETUP_DIR", strDir.toUtf8());
    si = setupImageOf(p1Station(QStringLiteral("file"), QStringLiteral("${QZ_P1_SETUP_DIR}/c_03.bmp")), QString(), nullptr, nullptr);
    CHECK(p1Same(si.strFile, strDir + QStringLiteral("/c_03.bmp")));
    CHECK(p1Channels(si.pFrame) == 1);
    qunsetenv("QZ_P1_SETUP_DIR");
    // 20261101 ZJH 有帧时帧优先（不读盘）
    const abi::FramePtr pRun = p1Frame(20, 5);
    CHECK(setupImageOf(defFolder, QString(), nullptr, pRun).pFrame == pRun);
    // 20261101 ZJH 读不出：给空、说原因
    si = setupImageOf(p1Station(QStringLiteral("file"), strDir + QStringLiteral("/nope.png")), QString(), nullptr, nullptr);
    CHECK(si.pFrame == nullptr);
    CHECK_FALSE(si.strProblem.isEmpty());
    QDir().mkpath(tmp.path() + QStringLiteral("/empty"));   // 20261101 ZJH 空文件夹
    si = setupImageOf(p1Station(QStringLiteral("folder"), tmp.path() + QStringLiteral("/empty")), QString(), nullptr, nullptr);
    CHECK(si.pFrame == nullptr);
    CHECK_FALSE(si.strProblem.isEmpty());
    si = setupImageOf(p1Station(QStringLiteral("file"), QString()), QString(), nullptr, nullptr);   // 20261101 ZJH 路径没填
    CHECK(si.pFrame == nullptr);
    CHECK_FALSE(si.strProblem.isEmpty());
    // 20261101 ZJH 目录里的图（同图像源工具：名字序、只认图片）与起始目录
    const QStringList lst = sourceFolderImages(strDir);
    REQUIRE(lst.size() == 3);
    CHECK(p1Same(lst.at(0), strDir + QStringLiteral("/a_01.png")));
    CHECK(p1Same(lst.at(2), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(QFileInfo(sourceImageDir(defFolder)) == QFileInfo(strDir));
    CHECK(QFileInfo(sourceImageDir(p1Station(QStringLiteral("file"), strDir + QStringLiteral("/b_02.png")))) == QFileInfo(strDir));
    CHECK(sourceImageDir(p1Station(QString(), QString())).isEmpty());   // 20261101 ZJH 相机来源没有目录
}

// 20261111 ZJH 多图像源调机图第 3 件：文件夹来源里按名字排第一的那张读不出，不静默「没有图」——按名字序找第一张读得出来的；一张都读不出才没有图并说原因
TEST_CASE("setup image: a folder whose first picture by name is unreadable falls to the first readable one; nothing readable gives no picture and says why") {
    QTemporaryDir tmp;                                   // 20261111 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = tmp.path() + QStringLiteral("/imgs");   // 20261111 ZJH 图片文件夹
    QDir().mkpath(strDir);                                          // 20261111 ZJH 建出来
    QFile bad(strDir + QStringLiteral("/a_00.png"));                // 20261111 ZJH 排第一的：扩展名是 png、内容是文字
    REQUIRE(bad.open(QIODevice::WriteOnly));
    bad.write("not an image");                                      // 20261111 ZJH 写一句文字
    bad.close();                                                    // 20261111 ZJH 落盘
    grayImage(70).WriteImage("png", 0, (strDir + QStringLiteral("/b_01.png")).toStdString().c_str());   // 20261111 ZJH 排第二的是好图
    grayImage(90).WriteImage("png", 0, (strDir + QStringLiteral("/c_02.png")).toStdString().c_str());   // 20261111 ZJH 第三张
    SetupImage si = setupImageOf(p1Station(QStringLiteral("folder"), strDir), QString(), nullptr, nullptr);
    CHECK(si.pFrame != nullptr);                                                       // 20261111 ZJH 有图
    CHECK(p1Same(si.strFile, strDir + QStringLiteral("/b_01.png")));                   // 20261111 ZJH 是排下来第一张读得出的
    CHECK(si.eOrigin == SetupImageOrigin::SourceFile);
    // 20261111 ZJH 一张读得出的都没有：没有图、说原因
    QDir().mkpath(tmp.path() + QStringLiteral("/allbad"));                              // 20261111 ZJH 全坏的文件夹
    QFile bad2(tmp.path() + QStringLiteral("/allbad/z.png"));                           // 20261111 ZJH 唯一一张读不出
    REQUIRE(bad2.open(QIODevice::WriteOnly));
    bad2.write("nope");                                                                  // 20261111 ZJH 写一句文字
    bad2.close();                                                                        // 20261111 ZJH 落盘
    si = setupImageOf(p1Station(QStringLiteral("folder"), tmp.path() + QStringLiteral("/allbad")), QString(), nullptr, nullptr);
    CHECK(si.pFrame == nullptr);
    CHECK_FALSE(si.strProblem.isEmpty());
}

TEST_CASE("P1-1 template page current image: through the setup image hook the current source shows the image source's own picture by name; with nothing it says how to get one, never 'the station is not running'") {
    CtlRig rig;                                                   // 20261101 ZJH 方案、recipes、审计
    const QString strDir = p1Folder(rig.tmp.path());              // 20261101 ZJH 图片文件夹
    FlowNode* pSrc = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("图像源"));   // 20261101 ZJH 图像源节点
    REQUIRE(pSrc);
    pSrc->params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261101 ZJH 图片文件夹来源
    pSrc->params.set(QStringLiteral("imageFile"), strDir);                  // 20261101 ZJH 指着目录
    TemplatePageHooks h;                                                    // 20261101 ZJH 同组合根：当前帧走调机当前图
    h.fnSetupImage = [&rig](const QString& strStation) {
        const StationDef* pDef = rig.sol.station(strStation);              // 20261101 ZJH 工位
        return pDef ? setupImageOf(*pDef, QString(), nullptr, nullptr) : SetupImage();   // 20261101 ZJH 没开线、编辑器没帧
    };
    h.fnPermitEdit = [] { return true; };   // 20261101 ZJH 有权限
    h.strRecipesDir = rig.strRecipes;       // 20261101 ZJH 资产目录
    TemplatePageController ctl(rig.sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.select(rig.strKey));
    ctl.setImageSource(TplImageSource::Current);
    CHECK(ctl.image().IsInitialized());                                     // 20261101 ZJH 点进去就有图
    CHECK(ctl.imageLabel().contains(QStringLiteral("图像源的图片")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("a_01.png")));
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/a_01.png")));
    // 20261101 ZJH 相机来源、两张帧都没有：没图，说人话（试跑一帧 / 启动产线 / 从文件打开），不说「工位没在跑」
    pSrc->params.set(QStringLiteral("source"), QStringLiteral("camera"));
    ctl.setImageSource(TplImageSource::Current);
    CHECK_FALSE(ctl.image().IsInitialized());
    // 20261112 ZJH 走查修复二项 4a：相机来源、没有调机图、产线没跑时「试跑一帧」是不跑的（说「需要一帧」）——提示不能再叫人点它，改说走得通的做法（编辑器那句同口径：「用最新一帧」/「从文件打开…」）
    CHECK_FALSE(ctl.imageLabel().contains(QStringLiteral("试跑一帧")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("用最新一帧")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("从文件打开")));
    CHECK_FALSE(ctl.imageLabel().contains(QStringLiteral("工位没在跑")));
}

TEST_CASE("P1-2 template page open from file: the pick hook starts in the image source folder, the pick shows as a local file, previous / next step through the folder by name and wrap, cancel keeps the image, current-frame-only refuses") {
    CtlRig rig;                                                   // 20261101 ZJH 方案、recipes、审计
    const QString strDir = p1Folder(rig.tmp.path());              // 20261101 ZJH 图片文件夹
    FlowNode* pSrc = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("图像源"));   // 20261101 ZJH 图像源节点
    REQUIRE(pSrc);
    pSrc->params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261101 ZJH 图片文件夹来源
    pSrc->params.set(QStringLiteral("imageFile"), strDir);                  // 20261101 ZJH 指着目录
    QString strSeenStart;    // 20261101 ZJH 选文件框收到的起始目录
    QString strPick;         // 20261101 ZJH 选文件框交回的路径（空 = 取消）
    int nPicks = 0;          // 20261101 ZJH 弹了几次
    TemplatePageHooks h;
    h.fnSetupImage = [&rig](const QString& strStation) {
        const StationDef* pDef = rig.sol.station(strStation);              // 20261101 ZJH 工位
        return pDef ? setupImageOf(*pDef, QString(), nullptr, nullptr) : SetupImage();   // 20261101 ZJH 没开线、编辑器没帧
    };
    h.fnPickImageFile = [&](const QString& strStart) {
        strSeenStart = strStart;   // 20261101 ZJH 记下起始目录
        ++nPicks;                  // 20261101 ZJH 记一次
        return strPick;            // 20261101 ZJH 交回这一次的选择
    };
    h.fnPermitEdit = [] { return true; };   // 20261101 ZJH 有权限
    h.strRecipesDir = rig.strRecipes;       // 20261101 ZJH 资产目录
    TemplatePageController ctl(rig.sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.select(rig.strKey));
    // 20261101 ZJH ① 从文件打开 b_02.png：起始目录 = 图像源的文件夹；来源换成本地文件；能翻
    strPick = strDir + QStringLiteral("/b_02.png");
    CHECK(ctl.openImageFile());
    CHECK(nPicks == 1);
    CHECK(QFileInfo(strSeenStart) == QFileInfo(strDir));
    CHECK(ctl.imageSource() == TplImageSource::LocalFile);
    REQUIRE(ctl.image().IsInitialized());
    CHECK(ctl.image().CountChannels().L() == 1);                            // 20261101 ZJH 彩图照图像源的「转灰度」转成灰度
    CHECK(ctl.imageLabel().contains(QStringLiteral("b_02.png")));
    CHECK(p1Same(ctl.imageFilePath(), strPick));
    CHECK(ctl.canStepImage());
    // 20261101 ZJH ② 下一张 c_03.bmp → 再下一张回到 a_01.png（到头循环）→ 上一张回到 c_03.bmp
    CHECK(ctl.stepImage(1));
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("c_03.bmp")));
    CHECK(ctl.stepImage(1));
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/a_01.png")));
    CHECK(ctl.stepImage(-1));
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/c_03.bmp")));
    // 20261101 ZJH ③ 取消：图不变
    strPick.clear();
    CHECK_FALSE(ctl.openImageFile());
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(ctl.image().IsInitialized());
    // 20261101 ZJH ④ 当前帧读的是图像源自己的图（a_01.png）：同样能翻，翻到的按本地文件看
    ctl.setImageSource(TplImageSource::Current);
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/a_01.png")));
    CHECK(ctl.canStepImage());
    CHECK(ctl.stepImage(1));
    CHECK(ctl.imageSource() == TplImageSource::LocalFile);
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/b_02.png")));
    // 20261101 ZJH ⑤ 训练图（来自资产文件）不翻
    ctl.setImageSource(TplImageSource::Train);
    CHECK_FALSE(ctl.canStepImage());
    CHECK_FALSE(ctl.stepImage(1));
    // 20261101 ZJH ⑥ 现场改模板（只用当前帧）：不弹框、不翻
    ctl.setCurrentFrameOnly(true);
    strPick = strDir + QStringLiteral("/b_02.png");
    const int nPicksBefore = nPicks;   // 20261101 ZJH 弹框次数
    CHECK_FALSE(ctl.openImageFile());
    CHECK(nPicks == nPicksBefore);
    CHECK_FALSE(ctl.canStepImage());
    CHECK(ctl.imageSource() == TplImageSource::Current);
}

// 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：模板页「当前帧」拿工位的调机图；
// 页上「从文件打开…」「上一张 / 下一张」换的是工位的调机图（走钩子，编辑器那边写进配方）、换完按调机图重取；钩子拒了就只在页上看这张本地文件、说原因
TEST_CASE("pin P1 template page: the current image is the station's setup image; open from file and previous / next pin a new setup image through the hook and the page then shows it; a refused pin falls back to a local view and says why") {
    CtlRig rig;                                                   // 20261102 ZJH 方案、recipes、审计
    const QString strDir = p1Folder(rig.tmp.path());              // 20261102 ZJH 图片文件夹：a_01.png、b_02.png（彩）、c_03.bmp
    FlowNode* pSrc = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("图像源"));   // 20261102 ZJH 图像源节点
    REQUIRE(pSrc);                                                // 20261102 ZJH 要在
    pSrc->params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261102 ZJH 图片文件夹来源
    pSrc->params.set(QStringLiteral("imageFile"), strDir);                  // 20261102 ZJH 指着目录
    QHash<QString, QString> mapPinned;                                      // 20261102 ZJH 假编辑器：工位 → 调机图文件
    mapPinned.insert(QStringLiteral("工位1"), strDir + QStringLiteral("/b_02.png"));   // 20261102 ZJH 此刻钉着第二张
    int nPins = 0;                  // 20261102 ZJH 钉图钩子被叫了几次
    bool bRefuse = false;           // 20261102 ZJH 钉图钩子这一次拒不拒
    QString strPick;                // 20261102 ZJH 选文件框交回的路径
    TemplatePageHooks h;            // 20261102 ZJH 注入的服务
    // 20261102 ZJH 同组合根：当前帧 = 编辑器的调机图（这里是假的：按 mapPinned 读那张，「转灰度」照图像源）
    h.fnSetupImage = [&](const QString& strStation) {
        SetupImage si;                                             // 20261102 ZJH 交回的调机图
        const QString strFile = mapPinned.value(strStation);       // 20261102 ZJH 钉着的那张
        if (strFile.isEmpty()) return si;                          // 20261102 ZJH 没钉：没有图
        si.pFrame = frameFromImageFile(strFile, true, &si.bConverted, nullptr);   // 20261102 ZJH 读成一帧（转灰度）
        si.eOrigin = SetupImageOrigin::Pinned;                     // 20261102 ZJH 来自调机图
        si.strFile = strFile;                                      // 20261102 ZJH 哪个文件
        si.strLabel = QStringLiteral("调机图：%1").arg(QFileInfo(strFile).fileName());   // 20261102 ZJH 芯片上那句
        return si;                                                 // 20261102 ZJH 交回
    };
    // 20261102 ZJH 假编辑器换调机图：记下来（拒的时候说原因）
    h.fnPinSetupImage = [&](const QString& strStation, const QString& strFile, QString* pWhy) {
        ++nPins;                                                   // 20261102 ZJH 记一次
        if (bRefuse) {                                             // 20261102 ZJH 这一次拒
            if (pWhy) *pWhy = QStringLiteral("编辑器不在这个工位");  // 20261102 ZJH 原因
            return false;                                          // 20261102 ZJH 没换
        }
        mapPinned.insert(strStation, strFile);                     // 20261102 ZJH 换上
        return true;                                               // 20261102 ZJH 换了
    };
    h.fnPickImageFile = [&](const QString&) { return strPick; };   // 20261102 ZJH 选文件框：交回 strPick
    h.fnPermitEdit = [] { return true; };   // 20261102 ZJH 有权限
    h.strRecipesDir = rig.strRecipes;       // 20261102 ZJH 资产目录
    TemplatePageController ctl(rig.sol, ctlReg(), h);   // 20261102 ZJH 被测
    QStringList lstMsg;   // 20261102 ZJH 页上的提示
    QObject::connect(&ctl, &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });   // 20261102 ZJH 收提示
    ctl.refresh();                      // 20261102 ZJH 列清单
    REQUIRE(ctl.select(rig.strKey));    // 20261102 ZJH 选中形状匹配
    // 20261102 ZJH ① 当前帧 = 调机图（第二张），说法照调机图芯片
    ctl.setImageSource(TplImageSource::Current);
    REQUIRE(ctl.image().IsInitialized());
    CHECK(ctl.imageLabel().contains(QStringLiteral("调机图")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("b_02.png")));
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/b_02.png")));
    CHECK(ctl.canStepImage());
    // 20261102 ZJH ② 下一张：经钩子把工位调机图换成 c_03.bmp，页面仍是「当前帧」、显示的就是它
    CHECK(ctl.stepImage(1));
    CHECK(nPins == 1);
    CHECK(p1Same(mapPinned.value(QStringLiteral("工位1")), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(ctl.imageSource() == TplImageSource::Current);
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(ctl.imageLabel().contains(QStringLiteral("调机图")));
    // 20261102 ZJH ③ 再下一张：到头循环回 a_01.png
    CHECK(ctl.stepImage(1));
    CHECK(p1Same(mapPinned.value(QStringLiteral("工位1")), strDir + QStringLiteral("/a_01.png")));
    // 20261102 ZJH ④ 从文件打开 b_02.png：同样换调机图
    strPick = strDir + QStringLiteral("/b_02.png");
    CHECK(ctl.openImageFile());
    CHECK(nPins == 3);
    CHECK(p1Same(mapPinned.value(QStringLiteral("工位1")), strPick));
    CHECK(ctl.imageSource() == TplImageSource::Current);
    CHECK(p1Same(ctl.imageFilePath(), strPick));
    // 20261102 ZJH ⑤ 钩子拒了：调机图不变，页上只看这张本地文件，说原因
    bRefuse = true;
    lstMsg.clear();
    CHECK(ctl.stepImage(1));
    CHECK(p1Same(mapPinned.value(QStringLiteral("工位1")), strPick));   // 20261102 ZJH 调机图没换
    CHECK(ctl.imageSource() == TplImageSource::LocalFile);               // 20261102 ZJH 页上按本地文件看
    CHECK(p1Same(ctl.imageFilePath(), strDir + QStringLiteral("/c_03.bmp")));
    CHECK(lstMsg.join(QLatin1Char('|')).contains(QStringLiteral("编辑器不在这个工位")));
}

// 20261102 ZJH 第 1 刀 A5（docs/界面与原型操作对照-2026-11-02.md）：线上版本在这张图上没找到、而查找范围不满一圈——在后台把角度放到整圈再找一次：
// 找到了就记在这次结果上（效果条点名「转了 −13.2°、不在查找范围」）；只补一次，不改节点参数
TEST_CASE("Cut 1 A5 controller: a miss inside a narrow angle window triggers one full-angle retry whose angle reaches the effect bar; parameters stay put") {
    CtlRig rig;
    rig.pScript->bNarrowMiss = true;   // 20261102 ZJH 件转到了 0°～5° 外面
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("angleStart"), 0.0);    // 20261102 ZJH 老缺省：只查正方向
    pNode->params.set(QStringLiteral("angleExtent"), 5.0);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261102 ZJH 线上那一次回来：没找到，全角度在排
    CHECK(rig.pCtl->lastEval().bRan);
    CHECK_FALSE(rig.pCtl->lastEval().bFound);
    CHECK(rig.pCtl->lastEval().bWidePending);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261102 ZJH 全角度那一次回来
    CHECK(rig.pScript->nWideCalls.load() == 1);
    CHECK_FALSE(rig.pCtl->lastEval().bWidePending);
    CHECK(rig.pCtl->lastEval().bWideFound);
    CHECK(rig.pCtl->lastEval().dWideAngleDeg == doctest::Approx(-13.2));
    CHECK_FALSE(rig.pCtl->lastEval().bFound);   // 20261102 ZJH 结论仍是线上那一次的：没找到
    const TemplateEffect e = rig.pCtl->currentEffect();
    CHECK(e.bAngleOutside);
    CHECK(e.strVerdict.contains(QStringLiteral("不在查找范围")));
    // 20261102 ZJH 节点参数一个没动（全角度只是评估时的覆盖）
    CHECK(pNode->params.value(QStringLiteral("angleStart")).toDouble() == doctest::Approx(0.0));
    CHECK(pNode->params.value(QStringLiteral("angleExtent")).toDouble() == doctest::Approx(5.0));
}

namespace {
// 20261106 ZJH 现场简化 P2：64×64 灰底（50）上一个黑方块，行 15–30、列 20–35——外沿亚像素边缘 14.5 / 30.5、19.5 / 35.5，中心 (22.5, 27.5)；
// 在模型框 (10,10)-(40,40)（重心 25, 25）里偏了 (−2.5, +2.5)
HImage squareImage() {
    HImage img = grayImage(200);
    HRegion sq;
    sq.GenRectangle1(15.0, 20.0, 30.0, 35.0);
    return img.PaintRegion(sq, 0.0, "fill");
}
// 20261106 ZJH 节点此刻的定位点偏移（行、列）
QPointF ctlOriginOffset(const CtlRig& rig) {
    const FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    return pNode ? QPointF(pNode->params.value(QStringLiteral("originCol")).toDouble(), pNode->params.value(QStringLiteral("originRow")).toDouble()) : QPointF(-999, -999);
}
// 20261106 ZJH 把台架的「工位1」变成一个装配工位的位置工位（目标1 / 对象1 一对，目标1 = 工位1 的形状匹配）——
// 位置工位只随所属装配工位的拍照位置表列进清单，所以要有真的装配工位
void ctlMakePositionStation(CtlRig& rig) {
    assembly::AssemblyDef def;   // 20261106 ZJH 最小装配定义
    def.lstProducts = {QStringLiteral("品种1")};
    for (bool bTarget : {true, false}) {
        assembly::AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("目标1") : QStringLiteral("对象1");
        pos.strCamera = QStringLiteral("Cam1");
        pos.eRole = bTarget ? assembly::AsmRole::Target : assembly::AsmRole::Object;
        pos.nPoint = 1;
        pos.strStation = bTarget ? QStringLiteral("工位1") : QStringLiteral("工位1·对象1");
        pos.strMarkNode = QStringLiteral("形状匹配");
        def.vecPositions.push_back(pos);
    }
    StationDef asmSt;   // 20261106 ZJH 装配工位
    asmSt.strName = QStringLiteral("装配1");
    quartz::assembly::storeAssemblyDef(&asmSt, def);   // 20261106 ZJH 同 P6-2 用例的存法
    rig.sol.stations.push_back(asmSt);
    rig.sol.station(QStringLiteral("工位1"))->extra.insert(QStringLiteral("assemblyOwner"), QStringLiteral("装配1"));
}
// 20261106 ZJH 现场简化 P3：再补上对象1 那个位置工位（也有一个形状匹配，没参考图 = 没训过）
void ctlAddObjectStation(CtlRig& rig) {
    StationDef st = *rig.sol.station(QStringLiteral("工位1"));   // 20261106 ZJH 抄一份工位1 的流程
    st.strName = QStringLiteral("工位1·对象1");
    st.flow.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("refImage"), QString());
    rig.sol.stations.push_back(st);
}
}   // namespace

// 20261106 ZJH 现场简化 P3（用户 11-06：双位置做完一个又要回去选另一个）：同一装配工位的位置成一组；生产态按其中一个位置过滤时整组都留；
// 组里下一个没训过的，都训过为空
// 20261106 ZJH 推事件循环直到条件成立（最多 nMs）
bool ctlPumpUntil(const std::function<bool()>& fn, int nMs = 10000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return fn();
}

// 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始在模板界面中保留测试功能」）：「测试」没接拍照——用眼前这张找一次，提示行说找到、分数与位置；图不换
TEST_CASE("FieldSimplify P4 template test: without a grab hook it finds once on the image at hand and reports score and position") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    QString strWhy;
    REQUIRE_MESSAGE(rig.pCtl->canTest(&strWhy), strWhy.toStdString());
    const int nCalls = rig.pScript->nCalls.load();
    REQUIRE_MESSAGE(rig.pCtl->testOnce(&strWhy), strWhy.toStdString());
    CHECK(rig.pCtl->testing());
    CHECK_FALSE(rig.pCtl->canTest(nullptr));   // 20261106 ZJH 在等结果：不能再点
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：")); }));
    const QString strAll = lstMsg.join(QLatin1Char('\n'));
    CHECK(strAll.contains(QStringLiteral("测试：找到了，分数 0.92")));
    CHECK(strAll.contains(QStringLiteral("位置 (行 20.00, 列 15.00)")));
    CHECK(rig.pScript->nCalls.load() > nCalls);   // 20261106 ZJH 找了一次
    CHECK_FALSE(rig.pCtl->testing());
    CHECK(rig.pCtl->imageSource() == TplImageSource::Train);   // 20261106 ZJH 没拍：图不换
    // 20261106 ZJH 没找到：说最高分与门限
    REQUIRE(waitIdle(rig.pCtl.get()));
    lstMsg.clear();
    rig.pScript->bMissAll = true;
    REQUIRE(rig.pCtl->testOnce(&strWhy));
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：")); }));
    CHECK(lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：没找到（最高分 0.00")));
    REQUIRE(waitIdle(rig.pCtl.get()));
}

// 20261106 ZJH 现场简化 P4：没训练的不能测（说原因）
TEST_CASE("FieldSimplify P4 template test: an untrained entry cannot be tested and says why") {
    CtlRig rig;
    rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("refImage"), QString());
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QString strWhy;
    CHECK_FALSE(rig.pCtl->canTest(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("还没训练")));
    strWhy.clear();
    CHECK_FALSE(rig.pCtl->testOnce(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("还没训练")));
    CHECK_FALSE(rig.pCtl->testing());
}

// 20261106 ZJH 现场简化 P4：接了拍照——现拍一张换上（来源写当前帧、说明写「测试拍的一张…没钉成调机图」）、在这张上找；拍不了 / 没拍到说原因、用眼前这张找
TEST_CASE("FieldSimplify P4 template test: with a grab hook it shows the fresh frame without pinning and finds on it; a refused or empty grab falls back to the image at hand") {
    CtlRig rig(true);
    int nGrabs = 0;   // 20261106 ZJH 拍了几次
    rig.fnGrab = [&nGrabs](const QString& strSt, std::function<void(const abi::FramePtr&, const QString&)> fnDone, QString*) {
        CHECK(strSt == QStringLiteral("工位1"));
        ++nGrabs;
        QTimer::singleShot(10, [fnDone] {   // 20261106 ZJH 异步回（同组合根）
            auto p = std::make_shared<abi::Frame>();
            p->hoImage = grayImage(77);
            fnDone(p, QStringLiteral("相机「相机1」现拍"));
        });
        return true;
    };
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    QString strWhy;
    REQUIRE_MESSAGE(rig.pCtl->testOnce(&strWhy), strWhy.toStdString());
    CHECK(rig.pCtl->testing());   // 20261106 ZJH 在拍
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：找到了")); }));
    CHECK(nGrabs == 1);
    CHECK(rig.pCtl->imageSource() == TplImageSource::Current);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("测试拍的一张")));
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("没钉成调机图")));
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("相机1")));
    {
        QMutexLocker lock(&rig.pScript->mutex);
        REQUIRE_FALSE(rig.pScript->vecSeen.isEmpty());
        bool bOnFresh = false;   // 20261106 ZJH 有一次评估是在灰度 77 那张上
        for (const auto& seen : rig.pScript->vecSeen) bOnFresh = bOnFresh || std::abs(seen.dGray - 77.0) < 0.5;
        CHECK(bOnFresh);
    }
    REQUIRE(waitIdle(rig.pCtl.get()));
    // 20261106 ZJH 拍不了：说原因，用眼前这张找
    lstMsg.clear();
    rig.fnGrab = [](const QString&, std::function<void(const abi::FramePtr&, const QString&)>, QString* pErr) {
        if (pErr) *pErr = QStringLiteral("相机占着");
        return false;
    };
    REQUIRE(rig.pCtl->testOnce(&strWhy));
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：找到了")); }));
    CHECK(lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("拍不了（相机占着）")));
    REQUIRE(waitIdle(rig.pCtl.get()));
    // 20261106 ZJH 拍了没出图：说原因，用眼前这张找
    lstMsg.clear();
    rig.fnGrab = [](const QString&, std::function<void(const abi::FramePtr&, const QString&)> fnDone, QString*) {
        QTimer::singleShot(10, [fnDone] { fnDone(abi::FramePtr(), QStringLiteral("到时没出图")); });
        return true;
    };
    REQUIRE(rig.pCtl->testOnce(&strWhy));
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：找到了")); }));
    CHECK(lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("没拍到（到时没出图）")));
    REQUIRE(waitIdle(rig.pCtl.get()));
}

TEST_CASE("FieldSimplify P3 controller: positions of one assembly form a group; the production filter keeps the whole group; next untrained skips trained ones") {
    CtlRig rig;
    ctlMakePositionStation(rig);
    ctlAddObjectStation(rig);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));   // 20261106 ZJH 目标1（工位1，有参考图 = 训过）
    const QVector<TemplateEntry> vec = rig.pCtl->groupEntries();
    REQUIRE(vec.size() == 2);
    CHECK(vec.at(1).strStation == QStringLiteral("工位1·对象1"));
    CHECK(rig.pCtl->nextUntrainedInGroup() == QStringLiteral("工位1·对象1/形状匹配"));
    // 20261106 ZJH 生产态按目标1 过滤：对象1 也还在
    rig.pCtl->setStationFilter(QStringLiteral("工位1"));
    CHECK(rig.pCtl->select(QStringLiteral("工位1·对象1/形状匹配")));
    REQUIRE(rig.pCtl->select(rig.strKey));
    // 20261106 ZJH 对象1 也有了参考图：都训过
    rig.sol.station(QStringLiteral("工位1·对象1"))->flow.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png"));
    CHECK(rig.pCtl->nextUntrainedInGroup().isEmpty());
    // 20261106 ZJH 普通检测工位：没有组
    CtlRig plain;
    REQUIRE(plain.pCtl->select(plain.strKey));
    CHECK(plain.pCtl->groupEntries().isEmpty());
    CHECK(plain.pCtl->nextUntrainedInGroup().isEmpty());
}

namespace {
// 20261106 ZJH 让台架那个模板回到「还没训练过」：清掉参考图，当前帧换成带方块的图，图像来源用当前帧，拖一个框
void ctlUntrainedWithSquare(CtlRig& rig) {
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("refImage"), QString());
    rig.hoCurrent = squareImage();
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    rig.pCtl->setImageSource(TplImageSource::Current);
    rig.pCtl->onRoiDrawn(ctlRoi(10, 10, 40, 40));
}
}   // namespace

// 20261106 ZJH 现场简化 P2（AlignSim 单目标实测：定位点 = 框中心，框偏 0.7 mm 位置就偏 0.7 mm）：「放到图形中心」——按眼前这张图在模型框里的形状算中心，
// 进定位点草稿（点「训练」生效）；框里没有形状说原因、定位点不动
TEST_CASE("FieldSimplify P2 controller: centre-on-shape puts the draft locating point on the shape centre inside the model box; no edges leaves it alone") {
    {
        CtlRig rig;
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->centerOrigin());
        const TemplateDraft d = rig.pCtl->draft();
        CHECK(d.bOrigin);
        CHECK(d.dOriginRow == doctest::Approx(22.5).epsilon(0.01));
        CHECK(d.dOriginCol == doctest::Approx(27.5).epsilon(0.01));
        double dR = 0.0, dC = 0.0;   // 20261106 ZJH 图上十字画在这里
        REQUIRE(rig.pCtl->currentOriginPoint(&dR, &dC));
        CHECK(dR == doctest::Approx(22.5).epsilon(0.01));
        CHECK(dC == doctest::Approx(27.5).epsilon(0.01));
    }
    {
        CtlRig rig;   // 20261106 ZJH 纯灰图：没有形状
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->centerOrigin());
        CHECK_FALSE(rig.pCtl->draft().bOrigin);
    }
}

// 20261106 ZJH 现场简化 P2（用户 11-06 裁定）：位置工位（对位 / 拾取）的 Mark 第一次训练、没设过定位点——训练前自动放到图形中心；
// 普通工位照旧（框中心，不动人家的跟随工具）；人自己设了定位点不改
TEST_CASE("FieldSimplify P2 controller: the first training of a position station's Mark centres the locating point on the shape; a normal station or a set point is left alone") {
    {
        CtlRig rig;   // 20261106 ZJH 位置工位、第一次训练
        ctlMakePositionStation(rig);
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        const QPointF off = ctlOriginOffset(rig);
        CHECK(off.y() == doctest::Approx(-2.5).epsilon(0.01));
        CHECK(off.x() == doctest::Approx(2.5).epsilon(0.01));
    }
    {
        CtlRig rig;   // 20261106 ZJH 普通工位：框中心（偏移 0）
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-9);
        CHECK(std::abs(ctlOriginOffset(rig).y()) < 1e-9);
    }
    {
        CtlRig rig;   // 20261106 ZJH 位置工位，但人自己点了定位点：照人的
        ctlMakePositionStation(rig);
        ctlUntrainedWithSquare(rig);
        rig.pCtl->onOriginClicked(25.0, 25.0);   // 20261106 ZJH 点在框中心
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-6);
        CHECK(std::abs(ctlOriginOffset(rig).y()) < 1e-6);
    }
}

// 20261106 ZJH 现场走查（AlignSim 标定点重画了模型框，定位点还按旧框的偏移挂着、离 Mark 中心约 120 px）：位置工位的 Mark 训过之后换了模型框、
// 没动定位点——重训时定位点放回新框里形状的中心；同一个框重画一遍不动；人这次点了定位点照人的；普通工位不动
TEST_CASE("Field walk controller: re-boxing a trained position station's Mark puts the locating point back on the shape centre; same box, a clicked point or a normal station is left alone") {
    {
        CtlRig rig;   // 20261106 ZJH 位置工位：第一次训练放到图形中心（偏移 列 +2.5、行 -2.5），再换个框重训
        ctlMakePositionStation(rig);
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        REQUIRE(ctlOriginOffset(rig).x() == doctest::Approx(2.5).epsilon(0.01));
        rig.pCtl->onRoiDrawn(ctlRoi(10, 15, 40, 45));   // 20261106 ZJH 框中心 (25, 30)，方块中心 (22.5, 27.5)
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        const QPointF off = ctlOriginOffset(rig);
        CHECK(off.y() == doctest::Approx(-2.5).epsilon(0.01));
        CHECK(off.x() == doctest::Approx(-2.5).epsilon(0.01));   // 20261106 ZJH 旧偏移是 +2.5
    }
    {
        CtlRig rig;   // 20261106 ZJH 位置工位，第一次训练时人点在框中心；同一个框重画一遍再训：定位点照旧
        ctlMakePositionStation(rig);
        ctlUntrainedWithSquare(rig);
        rig.pCtl->onOriginClicked(25.0, 25.0);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        REQUIRE(std::abs(ctlOriginOffset(rig).x()) < 1e-6);
        REQUIRE(rig.pCtl->train());                      // 20261106 ZJH 框不动、只重训
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-6);
        rig.pCtl->onRoiDrawn(ctlRoi(10, 10, 40, 40));   // 20261106 ZJH 同一个框
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-6);
        CHECK(std::abs(ctlOriginOffset(rig).y()) < 1e-6);
    }
    {
        CtlRig rig;   // 20261106 ZJH 位置工位，换框的同时人点了定位点：照人的
        ctlMakePositionStation(rig);
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        rig.pCtl->onRoiDrawn(ctlRoi(10, 15, 40, 45));
        rig.pCtl->onOriginClicked(25.0, 30.0);   // 20261106 ZJH 点在新框中心
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-6);
        CHECK(std::abs(ctlOriginOffset(rig).y()) < 1e-6);
    }
    {
        CtlRig rig;   // 20261106 ZJH 普通工位换框：照旧不动（偏移 0，后面挂着跟随工具）
        ctlUntrainedWithSquare(rig);
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        rig.pCtl->onRoiDrawn(ctlRoi(10, 15, 40, 45));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
        CHECK(std::abs(ctlOriginOffset(rig).x()) < 1e-9);
        CHECK(std::abs(ctlOriginOffset(rig).y()) < 1e-9);
    }
}

// 20261106 ZJH 现场简化 P1c（AlignSim 双目标实测：搜索区只能改 JSON）：模板页画搜索框——写 searchMode=roi 与框（角点规整），改了就生效、一步撤销、不出版本；
// 清掉回整幅图；撤两步方案逐字节回原样；没权限什么都不动
TEST_CASE("FieldSimplify P1c controller: a search box drawn on the template page goes live as searchMode=roi plus the box in one undo step; clearing returns to the whole image") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    qint64 nMs = 0;   // 20261106 ZJH 假钟：两次改动隔开，不合并
    session.setClockFn([&nMs] { return nMs; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    CHECK(rig.pCtl->searchBoxCapable());
    CHECK(rig.pCtl->searchBox().isEmpty());   // 20261106 ZJH 缺省整幅图
    const QByteArray ba0 = session.currentSnapshot();
    REQUIRE(rig.pCtl->setSearchBox(ctlRoi(30, 50, 10, 5)));   // 20261106 ZJH 反着拖的框
    pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    CHECK(pNode->params.value(QStringLiteral("searchMode")).toString() == QStringLiteral("roi"));
    const QVariantMap sr = pNode->params.value(QStringLiteral("searchRoi")).toMap();
    CHECK(sr.value(QStringLiteral("r1")).toDouble() == doctest::Approx(10.0));
    CHECK(sr.value(QStringLiteral("r2")).toDouble() == doctest::Approx(30.0));
    CHECK(sr.value(QStringLiteral("c1")).toDouble() == doctest::Approx(5.0));
    CHECK(sr.value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));
    CHECK(rig.pCtl->searchBox().value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));
    CHECK(session.stack()->count() == 1);         // 20261106 ZJH 两个键一步
    CHECK(rig.pCtl->versionRows().isEmpty());     // 20261106 ZJH 查找期：不出版本
    nMs = 3000;
    REQUIRE(rig.pCtl->setSearchBox(QVariantMap()));   // 20261106 ZJH 清掉
    pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    CHECK(pNode->params.value(QStringLiteral("searchMode")).toString() == QStringLiteral("full"));
    CHECK(rig.pCtl->searchBox().isEmpty());
    CHECK(session.stack()->count() == 2);
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == ba0);
    rig.bPermit = false;   // 20261106 ZJH 没权限：什么都不动
    CHECK_FALSE(rig.pCtl->setSearchBox(ctlRoi(1, 1, 20, 20)));
    CHECK(session.currentSnapshot() == ba0);
}

// 20261106 ZJH 现场简化 P1b（AlignSim 双目标实测：两个一模一样的方框，整图只报一个、报哪个随机）：线上版本找到了、节点只找 1 个——
// 后台多找一次（查找个数放宽）；除最高那个以外还有过门限的，记在这次结果上，效果条接一句提醒并点名分数；节点参数不动
TEST_CASE("FieldSimplify P1b controller: a found template with a second instance above the pass line gets one multi-match check and the effect bar warns") {
    CtlRig rig;
    rig.pScript->bTwin = true;   // 20261106 ZJH 图上还有一处一样的
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    const QVariant varNum = pNode->params.value(QStringLiteral("numMatches"));   // 20261106 ZJH 节点自己的查找个数（应原样不动）
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261106 ZJH 线上那一次回来：找到，多找一次在排
    CHECK(rig.pCtl->lastEval().bFound);
    CHECK(rig.pCtl->lastEval().bMultiPending);
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261106 ZJH 多找的那一次回来
    CHECK(rig.pScript->nMultiCalls.load() == 1);
    CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
    REQUIRE(rig.pCtl->lastEval().vecOthers.size() == 1);
    CHECK(rig.pCtl->lastEval().vecOthers.first().dCol == doctest::Approx(45.0));
    CHECK(rig.pCtl->lastEval().vecOthers.first().dScore == doctest::Approx(0.90));
    const TemplateEffect e = rig.pCtl->currentEffect();
    CHECK(e.bMultiMatch);
    CHECK(e.strVerdict.contains(QStringLiteral("也能匹配")));
    CHECK(e.strVerdict.contains(QStringLiteral("0.90")));
    CHECK(pNode->params.value(QStringLiteral("numMatches")) == varNum);   // 20261106 ZJH 多找只是评估时的覆盖
}

// 20261106 ZJH 现场简化 P1b：只有一处过门限不提醒；节点本来就找好几个（要的就是多个）不多找；没找到不多找（那时补的是全角度）
TEST_CASE("FieldSimplify P1b controller: no multi-match warning with a single passing instance, no extra check when the node already asks for several or when nothing was found") {
    {
        CtlRig rig;   // 20261106 ZJH 只有一处
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK(rig.pScript->nMultiCalls.load() == 1);
        CHECK(rig.pCtl->lastEval().vecOthers.isEmpty());
        CHECK_FALSE(rig.pCtl->currentEffect().bMultiMatch);
    }
    {
        CtlRig rig;   // 20261106 ZJH 还有一处，但分数在门限下：不算
        rig.pScript->bTwinLow = true;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK(rig.pScript->nMultiCalls.load() == 1);
        CHECK(rig.pCtl->lastEval().vecOthers.isEmpty());
        CHECK_FALSE(rig.pCtl->currentEffect().bMultiMatch);
    }
    {
        CtlRig rig;   // 20261106 ZJH 节点本来就找 2 个
        rig.pScript->bTwin = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("numMatches"), 2);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
        CHECK_FALSE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady, 600));   // 20261106 ZJH 不再有第二次
        CHECK(rig.pScript->nMultiCalls.load() == 1);   // 20261111 ZJH 查找个数 2：主评估自己就收各实例（1 次，原来 0 次），没有第二次多找（上一行）
    }
    {
        CtlRig rig;   // 20261106 ZJH 没找到：补的是全角度，不多找
        rig.pScript->bTwin = true;
        rig.pScript->bNarrowMiss = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("angleStart"), 0.0);
        pNode->params.set(QStringLiteral("angleExtent"), 5.0);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bFound);
        CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261106 ZJH 全角度那一次
        CHECK(rig.pScript->nMultiCalls.load() == 0);
    }
    {
        CtlRig rig;   // 20261106 ZJH 没找到、角度本来就是整圈（不补全角度）：也不多找
        rig.pScript->bTwin = true;
        rig.pScript->bMissAll = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("angleStart"), -180.0);
        pNode->params.set(QStringLiteral("angleExtent"), 360.0);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bFound);
        CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
        CHECK_FALSE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady, 600));   // 20261106 ZJH 不再有第二次
        CHECK(rig.pScript->nMultiCalls.load() == 0);
    }
}


// 20261111 ZJH 用户 11-11「匹配工具只有判定搜索个数没有设置搜索个数」：节点要找多个（查找个数 ≠ 1）时，主评估本身就收各实例——过门限的记成「找到」（含最高那个，
// 不是 vecOthers 的警告）、不再多找一次；查找个数 = 1 时 vecFound 为空、多找照旧；0 = 全部同样不多找
TEST_CASE("NumMatches controller: a node asking for several (or all) collects the passing instances as found in the main evaluation, with no extra multi check; one keeps the old warning path") {
    {
        CtlRig rig;   // 20261111 ZJH 查找个数 3、图上两处过门限
        rig.pScript->bTwin = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("numMatches"), 3);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
        CHECK(rig.pCtl->lastEval().vecFound.size() == 2);   // 20261111 ZJH 0.92 与 0.90 都过门限
        CHECK(rig.pCtl->foundCount() == 2);
        CHECK(rig.pCtl->lastEval().vecOthers.isEmpty());    // 20261111 ZJH 要多个：不是「别处也能匹配」的警告
        CHECK_FALSE(rig.pCtl->currentEffect().bMultiMatch);
        CHECK(rig.pCtl->currentEffect().strVerdict.contains(QStringLiteral("找到 2 个")));
        CHECK_FALSE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady, 600));   // 20261111 ZJH 没有第二次
        CHECK(rig.pScript->nMultiCalls.load() == 1);        // 20261111 ZJH 只有主评估那一次（它收了实例）
    }
    {
        CtlRig rig;   // 20261111 ZJH 查找个数 3、第二处分数在门限下：只有最高那个算找到
        rig.pScript->bTwinLow = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("numMatches"), 3);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK(rig.pCtl->lastEval().vecFound.size() == 1);
        CHECK(rig.pCtl->foundCount() == 1);
    }
    {
        CtlRig rig;   // 20261111 ZJH 0 = 全部：同样主评估收实例、不多找
        rig.pScript->bTwin = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("numMatches"), 0);   // 20261111 ZJH 直接写节点（形状匹配的规格范围是 1..100，这里只验控制器对 0 的口径）
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bMultiPending);
        CHECK(rig.pCtl->lastEval().vecFound.size() == 2);
        CHECK(rig.pCtl->lastEval().vecOthers.isEmpty());
        CHECK_FALSE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady, 600));
        CHECK(rig.pScript->nMultiCalls.load() == 1);
    }
    {
        CtlRig rig;   // 20261111 ZJH 查找个数 1：vecFound 空、多找照旧（vecOthers 是警告）
        rig.pScript->bTwin = true;
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK(rig.pCtl->lastEval().vecFound.isEmpty());
        CHECK(rig.pCtl->foundCount() == 1);
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));   // 20261111 ZJH 多找的那一次
        CHECK(rig.pCtl->lastEval().vecFound.isEmpty());
        CHECK(rig.pCtl->lastEval().vecOthers.size() == 1);
    }
}

// 20261111 ZJH 用户 11-11：查找个数 ≠ 1 且节点没开逐个检测时模板页提示（numMatchesHintDue）；setPerInstance 就地打开：写方案、一步撤销、撤两步方案逐字节回原样；
// 逐个检测不在查找期键里（改不了别的）；没权限什么都不动
TEST_CASE("NumMatches controller: the per-instance hint is due for several found and switch off, setPerInstance writes the node in one undo step; no permission changes nothing") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    qint64 nMs = 0;   // 20261111 ZJH 假钟：两次改动隔开，不合并
    session.setClockFn([&nMs] { return nMs; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const auto fnPer = [&rig] {   // 20261111 ZJH 节点此刻的逐个检测
        const FlowNode* p = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        return p && p->params.value(QStringLiteral("perInstance"), false).toBool();
    };
    CHECK_FALSE(rig.pCtl->numMatchesHintDue());   // 20261111 ZJH 查找个数 1：不提示
    const QByteArray ba0 = session.currentSnapshot();
    REQUIRE(rig.pCtl->setLive(QStringLiteral("numMatches"), 3));   // 20261111 ZJH 本页改成 3（进栈第一步）
    CHECK(rig.pCtl->numMatchesHintDue());          // 20261111 ZJH 个数 3 且逐个检测没开：提示
    nMs = 3000;
    QString strErr;
    REQUIRE(rig.pCtl->setPerInstance(true, &strErr));
    CHECK(fnPer());
    CHECK_FALSE(rig.pCtl->numMatchesHintDue());    // 20261111 ZJH 开了：不再提示
    CHECK(session.stack()->count() == 2);          // 20261111 ZJH 查找个数一步、逐个检测一步
    QString strWhy;
    REQUIRE(session.undo(&strWhy));                // 20261111 ZJH 撤逐个检测
    CHECK_FALSE(fnPer());
    CHECK(rig.pCtl->numMatchesHintDue());
    REQUIRE(session.undo(&strWhy));                // 20261111 ZJH 再撤查找个数
    CHECK(session.currentSnapshot() == ba0);       // 20261111 ZJH 方案逐字节回原样
    REQUIRE_FALSE(rig.pCtl->liveParams().contains(QStringLiteral("perInstance")));   // 20261111 ZJH 逐个检测不进查找期键（右栏不多一行）
    rig.bPermit = false;   // 20261111 ZJH 没权限：什么都不动
    CHECK_FALSE(rig.pCtl->setPerInstance(true, &strErr));
    CHECK(session.currentSnapshot() == ba0);
}

// 20261111 ZJH 评审 S1：查找个数 3 → 改回 1、重评还没回来时，效果条按「发评估那一刻」的个数说话——不能再说「找到 2 个（查找个数 1）」，旧的绿圈（vecFound）也不挂到新评估上
TEST_CASE("NumMatches controller: changing the count back to 1 clears the stale found list at once; the effect bar never mixes an old found count with the new wanted count") {
    CtlRig rig;
    rig.pScript->bTwin = true;
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("numMatches"), 3);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->lastEval().vecFound.size() == 2);   // 20261111 ZJH 两处过门限
    CHECK(rig.pCtl->currentEffect().strVerdict.contains(QStringLiteral("找到 2 个（查找个数 3）")));
    REQUIRE(rig.pCtl->setLive(QStringLiteral("numMatches"), 1));   // 20261111 ZJH 改回 1：新评估已发出、还没回来
    CHECK(rig.pCtl->lastEval().vecFound.isEmpty());                // 20261111 ZJH 旧绿圈不留
    CHECK_FALSE(rig.pCtl->currentEffect().strVerdict.contains(QStringLiteral("个（查找个数")));   // 20261111 ZJH 没有「找到 N 个（查找个数 1）」这种拼错的话
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->lastEval().vecFound.isEmpty());                // 20261111 ZJH 回来之后个数 1：仍为空
    CHECK_FALSE(rig.pCtl->currentEffect().strVerdict.contains(QStringLiteral("个（查找个数")));
}

// 20261111 ZJH 评审 S2：「0 = 全部」的收集上限取该工具「查找个数」规格的上界（灰度匹配 1000、形状匹配 100），不写死 100
TEST_CASE("NumMatches controller: zero (= all) collects up to the upper bound of the tool's numMatches spec") {
    {
        CtlRig rig;   // 20261111 ZJH 形状匹配：规格上界从注册表读（不在测试里抄数）
        int nMax = 0;   // 20261111 ZJH 规格上界
        for (const abi::ParamSpec& s : ctlReg().paramSpecs(QStringLiteral("ShapeMatch"))) {
            if (s.strKey == QLatin1String("numMatches")) nMax = s.varMax.toInt();
        }
        REQUIRE(nMax > 0);
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("numMatches"), 0);   // 20261111 ZJH 0 = 全部（直接写节点，同 NumMatches 例的做法）
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pScript->nLastCollect.load() == nMax);
    }
    {
        QTemporaryDir tmp;   // 20261111 ZJH 灰度匹配：上界 1000（评审 S2 要钉的口径）
        REQUIRE(tmp.isValid());
        const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
        CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
        Solution sol = Solution::makeEmpty(QStringLiteral("灰度"));
        StationDef st;
        st.strName = QStringLiteral("工位1");
        FlowNode src;
        src.strName = QStringLiteral("图像源");
        src.strType = QStringLiteral("ImageSource");
        FlowNode ncc;
        ncc.strName = QStringLiteral("灰度");
        ncc.strType = QStringLiteral("NccMatch");
        ncc.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/灰度.ref.png"));
        ncc.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
        ncc.params.set(QStringLiteral("numMatches"), 0);
        st.flow.nodes << src << ncc;
        st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("灰度")};
        sol.stations.push_back(st);
        QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
        grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/灰度.ref.png")).toStdString().c_str());
        const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
        TemplatePageHooks h;
        h.fnPermitEdit = []() { return true; };
        h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
        h.strRecipesDir = strRecipes;
        TemplatePageController ctl(sol, ctlReg(), h);
        ctl.refresh();
        REQUIRE(ctl.entries().vecEntries.size() == 1);
        REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
        REQUIRE(waitIdle(&ctl));
        CHECK(pS->nLastCollect.load() == 1000);
    }
}

// 20261111 ZJH 评审 S3：别处（整页右栏下面的参数面板、编辑器属性表）改了选中节点的查找期键 / 搜索框键，页面结果要重评、跟着新；与查找无关的键（建模键）不重评
TEST_CASE("NumMatches controller: a find-time or search-box key changed elsewhere re-evaluates the page; an unrelated model key does not") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const TrainKeys keys = rig.pCtl->currentKeys();   // 20261111 ZJH 键集
    REQUIRE(keys.lstLive.contains(QStringLiteral("minScore")));
    REQUIRE(keys.bSearchBox);
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    const QString strSt = QStringLiteral("工位1"), strNd = QStringLiteral("形状匹配");   // 20261111 ZJH 工位名、节点名
    int nCalls = rig.pScript->nCalls.load();   // 20261111 ZJH 此刻评估次数
    pNode->params.set(QStringLiteral("minScore"), 0.6);   // 20261111 ZJH 别处改了最低分数
    rig.pCtl->onNodeParamsElsewhere(strSt, strNd, QStringLiteral("minScore"));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nCalls.load() > nCalls);   // 20261111 ZJH 重评了
    nCalls = rig.pScript->nCalls.load();
    pNode->params.set(QStringLiteral("angleExtent"), 40.0);   // 20261111 ZJH 别处改了角度窗
    rig.pCtl->onNodeParamsElsewhere(strSt, strNd, QStringLiteral("angleExtent"));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nCalls.load() > nCalls);
    nCalls = rig.pScript->nCalls.load();
    rig.pCtl->onNodeParamsElsewhere(strSt, strNd, QStringLiteral("searchRoi"));   // 20261111 ZJH 别处改了搜索框
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nCalls.load() > nCalls);
    nCalls = rig.pScript->nCalls.load();
    rig.pCtl->onNodeParamsElsewhere(strSt, strNd, QStringLiteral("numLevels"));   // 20261111 ZJH 建模键：要重训才生效，不重评
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nCalls.load() == nCalls);
    rig.pCtl->onNodeParamsElsewhere(strSt, QStringLiteral("别的节点"), QStringLiteral("minScore"));   // 20261111 ZJH 不是选中的节点：不管
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nCalls.load() == nCalls);
}

// 20261111 ZJH 评审 S3：训练在途（作业忙）时别处改了查找个数——不读盘、不抢作业、不丢：训练结束后重评的结果是新个数的
TEST_CASE("NumMatches controller: a count changed elsewhere while training is under way waits and is evaluated afterwards with the new count") {
    CtlRig rig;
    rig.pScript->bTwin = true;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    rig.pScript->nSleepMs = 150;   // 20261111 ZJH 拉长作业：训练在途够久
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(rig.pCtl->busy());   // 20261111 ZJH 训练中
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("numMatches"), 3);   // 20261111 ZJH 别处把查找个数改成 3
    rig.pCtl->onNodeParamsElsewhere(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("numMatches"));
    CHECK(rig.pCtl->busy());   // 20261111 ZJH 没把在途的训练搅掉
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    rig.pScript->nSleepMs = 0;
    REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->lastEval().vecFound.size() == 2; }, 15000));   // 20261111 ZJH 空了以后的评估按新个数 3 收实例
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pScript->nLastCollect.load() == 3);
}

// 20261111 ZJH 评审 S5：涂抹预览那次评估也带 vecFound（查找个数 ≠ 1 时）——不然涂一笔图上「找到」标记与效果条的个数就丢了
TEST_CASE("NumMatches controller: a mask preview evaluation also collects the passing instances when several are wanted") {
    CtlRig rig;
    rig.pScript->bTwin = true;
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("numMatches"), 3);
    rig.pCtl->refresh();
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->setGateWorse(false);
    trainBaseline(rig);
    rig.pCtl->setLiveRetrain(true);
    rig.pCtl->setMaskCommitIdleForTest(600000);   // 20261111 ZJH 停手不会到点：只有预览
    HalconCpp::HRegion hoRect;
    hoRect.GenRectangle1(10, 10, 19, 19);
    rig.pCtl->setMaskSession(true);
    rig.pCtl->setMaskLayers(hoRect, HalconCpp::HRegion(), QStringLiteral("涂一笔"));
    REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->maskPreviewShown() && !rig.pCtl->maskPreviewPending(); }, 15000));
    CHECK(rig.pCtl->lastEval().vecFound.size() == 2);   // 20261111 ZJH 预览的结果也带「找到」的两个
    CHECK(rig.pCtl->foundCount() == 2);
    CHECK(rig.pCtl->currentEffect().strVerdict.contains(QStringLiteral("找到 2 个（查找个数 3）")));
    CHECK(rig.pScript->nLastCollect.load() == 3);        // 20261111 ZJH 预览那次发出去时收了实例
}

// 20261111 ZJH 评审 S7：「测试」找多个时，结果话后面接上排第 1 的实例位置（原来只说个数与最高分）
TEST_CASE("NumMatches controller: the test result for several found also says where the first one is") {
    CtlRig rig;
    rig.pScript->bTwin = true;
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("numMatches"), 3);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    QString strWhy;
    REQUIRE_MESSAGE(rig.pCtl->testOnce(&strWhy), strWhy.toStdString());
    REQUIRE(ctlPumpUntil([&] { return lstMsg.join(QLatin1Char('\n')).contains(QStringLiteral("测试：")); }));
    const QString strAll = lstMsg.join(QLatin1Char('\n'));
    CHECK(strAll.contains(QStringLiteral("测试：找到 2 个（查找个数 3），最高分 0.92")));
    CHECK(strAll.contains(QStringLiteral("位置 (行 20.00, 列 15.00)")));   // 20261111 ZJH 第 1 个实例（假评估器给的 20, 15）
    REQUIRE(waitIdle(rig.pCtl.get()));
}

// 20261102 ZJH 第 1 刀 A5：找到了不补；查找范围本来就是整圈也不补（再找一次也一样）
TEST_CASE("Cut 1 A5 controller: no full-angle retry when the online model found the part or the window already covers the full circle") {
    {
        CtlRig rig;   // 20261102 ZJH 线上那一次找到了
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK(rig.pCtl->lastEval().bFound);
        CHECK_FALSE(rig.pCtl->lastEval().bWidePending);
        CHECK(rig.pScript->nWideCalls.load() == 0);
    }
    {
        CtlRig rig;   // 20261102 ZJH 查找范围已经是整圈：没找到也不补
        rig.pScript->bNarrowMiss = true;
        FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
        REQUIRE(pNode);
        pNode->params.set(QStringLiteral("angleStart"), -180.0);
        pNode->params.set(QStringLiteral("angleExtent"), 360.0);
        rig.pCtl->refresh();
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
        CHECK_FALSE(rig.pCtl->lastEval().bWidePending);
        CHECK(rig.pScript->nWideCalls.load() == 0);
    }
}

// 20261103 ZJH U4（11-02 裁定「模板就地、用钉住的调机图、改了就重训」）：工作台上就地做时页面打开「先看调机图」——
// 选中 / 打开时换成工位钉住的调机图；在它上面改建模参数马上重训（同训练图）；普通当前帧照旧只进草稿；工位没有调机图退回训练图
TEST_CASE("U4 controller: preferring the setup image shows the pinned setup image, live-retrains on a settled one but not on an auto-picked camera frame, and falls back to the training image when the station has none") {
    CtlRig rig;
    bool bHavePinned = true;     // 20261103 ZJH 工位有没有钉住的调机图
    bool bStable = true;         // 20261103 ZJH 交回的调机图定没定下来（评审 2：假 = 没记下、自动取的最近一张相机帧，生产接线就是这样交的）
    TemplatePageHooks h;         // 20261103 ZJH 同 CtlRig 的钩子，另给调机图
    h.fnSetupImage = [&](const QString&) {
        SetupImage si;                                    // 20261103 ZJH 交回的图
        if (!bHavePinned) return si;                      // 20261103 ZJH 没有图
        auto pFrame = std::make_shared<abi::Frame>();     // 20261103 ZJH 一帧（帧指针是只读的，先建好再交）
        pFrame->hoImage = grayImage(70);
        si.pFrame = pFrame;
        si.eOrigin = SetupImageOrigin::Pinned;            // 20261103 ZJH 编辑器只交 Pinned（同 FlowEditController::setupImageFor）
        si.bStable = bStable;                             // 20261103 ZJH 定没定下来
        si.strFile = rig.tmp.path() + QStringLiteral("/pinned.png");
        si.bConverted = true;                             // 20261103 ZJH 不拷文件（盘上没有这张）
        return si;
    };
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261103 ZJH 没有生产图
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("工程师甲"); };
    const std::shared_ptr<FakeScript> pS = rig.pScript;
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = rig.strRecipes;
    TemplatePageController ctl(rig.sol, ctlReg(), h);   // 20261103 ZJH 被测（同一份方案）
    ctl.refresh();
    // 20261103 ZJH 不偏好（整页做）：有训练图看训练图，原样
    REQUIRE(ctl.select(rig.strKey));
    REQUIRE(waitIdle(&ctl));
    CHECK(ctl.imageSource() == TplImageSource::Train);
    // 20261103 ZJH 偏好调机图：只记开关（评审 5），下一次选中时看钉住的那张
    ctl.setPreferSetupImage(true);
    CHECK(ctl.imageSource() == TplImageSource::Train);
    REQUIRE(ctl.select(rig.strKey));
    REQUIRE(waitIdle(&ctl));
    CHECK(ctl.imageSource() == TplImageSource::Current);
    CHECK(ctl.imageIsPinnedSetup());
    // 20261103 ZJH 在调机图上改建模参数：防抖后自己训（线上就是新的）
    ctl.setGateWorse(false);
    ctl.setLiveRetrain(true);
    ctl.setDraftModelParam(QStringLiteral("numLevels"), 5);
    CHECK(ctl.retrainScheduled());
    REQUIRE(waitSignal(&ctl, &TemplatePageController::trainFinished));
    REQUIRE(waitIdle(&ctl));
    CHECK(ctlNode(rig)->params.value(QStringLiteral("numLevels")).toInt() == 5);
    // 20261103 ZJH 评审 2：自动取的最近一张相机帧（没记下，可能是 NG 件）：只进草稿、不重训
    bStable = false;
    ctl.setImageSource(TplImageSource::Current);
    REQUIRE(waitIdle(&ctl));
    CHECK_FALSE(ctl.imageIsPinnedSetup());
    ctl.setDraftModelParam(QStringLiteral("numLevels"), 4);
    CHECK_FALSE(ctl.retrainScheduled());
    CHECK(ctl.draft().dirty());
    ctl.discardDraft();
    // 20261103 ZJH 工位没有调机图：重新选中时退回训练图（不给一张空图）
    bHavePinned = false;
    REQUIRE(ctl.select(rig.strKey));
    REQUIRE(waitIdle(&ctl));
    CHECK(ctl.imageSource() == TplImageSource::Train);
    CHECK(ctl.image().IsInitialized());
    // 20261103 ZJH 关掉偏好：再选中按原来的规矩（有训练图看训练图）
    bHavePinned = true;
    bStable = true;
    ctl.setPreferSetupImage(false);
    REQUIRE(ctl.select(rig.strKey));
    REQUIRE(waitIdle(&ctl));
    CHECK(ctl.imageSource() == TplImageSource::Train);
}

// 20261110 ZJH Mark 工具链真软件走查（11-10）：链上找线跟着 Mark 的基准走——运行时把框当参考系坐标、按这一帧的基准变到图上。
// 模板页原来把参数里的框原样摆到图上、画的框原样写回：人把框拖到边上，工具却在另一处找（走查里差 (+17, −14) 像素，没找到）。
// 现在：评估带回目标节点看到的输入基准，图上摆的是换到这一帧的框，画的框换回参考系再写
namespace {
// 20261110 ZJH 假评估器：不跑流程，回「跑成了、没找到」+ 固定的输入基准
class BaseEvaluator : public ITemplateEvaluator {
public:
    explicit BaseEvaluator(const QVariantList& lstBase) : m_lstBase(lstBase) {}
    EvalOutcome evaluate(const EvalTarget&, const HalconCpp::HImage&) override {
        EvalOutcome o;
        o.bRan = true;
        o.lstInputBase = m_lstBase;
        return o;
    }

private:
    QVariantList m_lstBase;
};
// 20261110 ZJH 两个框差在容差内（来回换算只差舍入）
bool roiNear(const QVariantMap& a, const QVariantMap& b, double dTol = 1e-6) {
    if (a.keys() != b.keys()) return false;
    for (auto it = a.constBegin(); it != a.constEnd(); ++it) {
        if (std::abs(it.value().toDouble() - b.value(it.key()).toDouble()) > dTol) return false;
    }
    return true;
}
// 20261110 ZJH 找线节点参数里的框；节点没写这个键（刚加上）= 规格缺省
QVariantMap lineRoiOf(const Solution& sol, const QString& strSt, const QString& strNode) {
    const QVariantMap roi = sol.station(strSt)->flow.node(strNode)->params.value(QStringLiteral("lineRoi")).toMap();
    if (!roi.isEmpty()) return roi;
    return QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 60.0}, {QStringLiteral("len2"), 20.0}};
}
}   // namespace

TEST_CASE("Mark chain walkthrough: a chain tool's box is shown in this frame and written back in the reference frame (follows the Mark base)") {
    HalconCpp::HHomMat2D hoBase;
    hoBase = hoBase.HomMat2dRotate(0.2, 0.0, 0.0).HomMat2dTranslate(17.0, -14.0);   // 20261110 ZJH 带一点旋转的平移：不是单位阵
    const QVariantList lstBase = abi::homToTuple(hoBase);
    QString strLine;   // 20261110 ZJH 链上找线的节点名
    const auto fnPrep = [&strLine](Solution& sol) {
        StationDef* pSt = sol.station(QStringLiteral("装配1·对象1"));
        REQUIRE(pSt != nullptr);
        quartz::assembly::AsmChainKind kind;
        REQUIRE(quartz::assembly::asmMarkChainKind(QStringLiteral("findLine"), &kind));
        QString strErr;
        REQUIRE_MESSAGE(quartz::assembly::asmMarkChainAdd(&pSt->flow, QStringLiteral("Mark"), pSt->flow.node(QStringLiteral("Mark"))->strType, kind, &strLine, &strErr),
                        strErr.toStdString());
    };
    SUBCASE("non-identity base: shown = stored mapped into this frame; drawn is mapped back before it is written") {
        LocRig rig(QStringLiteral("circle"), fnPrep, [lstBase] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<BaseEvaluator>(lstBase)); });
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        UndoSession session(rig.sol);
        rig.pCtl->setUndoSession(&session, [] { return true; });
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(rig.pCtl->locatorRoi() == QStringLiteral("lineRoi"));
        const auto fnStored = [&rig, &strLine] { return lineRoiOf(rig.sol, rig.strSt, strLine); };
        const QVariantMap roiStored = fnStored();
        const quartz::vision::RoiShown shown = quartz::vision::roiFromBase(QStringLiteral("rect2"), roiStored, hoBase);
        REQUIRE_FALSE(roiNear(shown.roi, roiStored, 1.0));                 // 20261110 ZJH 夹具自检：这个基准确实把框挪走了
        CHECK(roiNear(rig.pCtl->displayRoi(), shown.roi));                 // 20261110 ZJH 图上摆的是这一帧的框（改前：参数原样）
        const quint64 nSerial = rig.pCtl->locatorBaseSerial();
        CHECK(nSerial > 0);                                                // 20261110 ZJH 基准到了：页面据此重挂手柄
        // 20261110 ZJH 人在图上画一个框：写进参数的是换回参考系的那一份，图上摆的还是人画的
        const QVariantMap roiDrawn{{QStringLiteral("row"), 120.0}, {QStringLiteral("col"), 90.0}, {QStringLiteral("phi"), 0.3},
                                   {QStringLiteral("len1"), 40.0}, {QStringLiteral("len2"), 12.0}};
        rig.pCtl->onRoiDrawn(roiDrawn);
        bool bBoxed = false;
        const QVariantMap roiWant = quartz::vision::roiToBase(QStringLiteral("rect2"), quartz::vision::RoiShown{QStringLiteral("rect2"), roiDrawn}, hoBase, &bBoxed);
        CHECK(roiNear(fnStored(), roiWant));
        CHECK_FALSE(roiNear(fnStored(), roiDrawn, 1.0));
        CHECK(roiNear(rig.pCtl->displayRoi(), roiDrawn, 1e-4));
        // 20261110 ZJH 手柄停住再报同一个框（来回换算只差舍入）：不再写一遍
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QVariantMap roiAfter = fnStored();
        rig.pCtl->onRoiDrawn(rig.pCtl->displayRoi());
        CHECK(fnStored() == roiAfter);
        CHECK(rig.pCtl->locatorBaseSerial() == nSerial);                   // 20261110 ZJH 基准没变：不重挂（拖着的手柄不被打断）
    }
    SUBCASE("real evaluator: the outcome carries the input base the node saw (identity here: a find-circle Mark emits none)") {
        LocRig rig(QStringLiteral("circle"), fnPrep);
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->lastEval().bRan; }, 15000));
        CHECK(rig.pCtl->lastEval().lstInputBase.size() == 6);
        const QVariantMap roiStored = lineRoiOf(rig.sol, rig.strSt, strLine);
        CHECK(roiNear(rig.pCtl->displayRoi(), roiStored));                 // 20261110 ZJH 单位阵：图上就是参数
    }
    // 20261110 ZJH 用户 11-10 看真软件：20 MP 图上缺省框太小、横着，对不上竖边——没设过的框直接拖；找线按长边定方向
    SUBCASE("a never-framed chain tool counts as box-missing (the page goes straight to drag-a-box); a tall first drag on a find-line means a vertical line") {
        const QVariantList lstId = abi::homToTuple(HalconCpp::HHomMat2D());
        LocRig rig(QStringLiteral("circle"), fnPrep, [lstId] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<BaseEvaluator>(lstId)); });
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->boxMissing());
        rig.pCtl->onRoiDrawn(QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 50.0}, {QStringLiteral("phi"), 0.0},
                                          {QStringLiteral("len1"), 10.0}, {QStringLiteral("len2"), 60.0}});
        QVariantMap roi = lineRoiOf(rig.sol, rig.strSt, strLine);
        CHECK(roi.value(QStringLiteral("len1")).toDouble() == doctest::Approx(60.0));
        CHECK(roi.value(QStringLiteral("len2")).toDouble() == doctest::Approx(10.0));
        CHECK(roi.value(QStringLiteral("phi")).toDouble() == doctest::Approx(1.5707963267948966));
        CHECK(roi.value(QStringLiteral("row")).toDouble() == doctest::Approx(100.0));
        CHECK_FALSE(rig.pCtl->boxMissing());
        // 20261110 ZJH 框过了：之后人自己摆成什么样就是什么样（不再替他转）
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(QVariantMap{{QStringLiteral("row"), 90.0}, {QStringLiteral("col"), 50.0}, {QStringLiteral("phi"), 0.0},
                                          {QStringLiteral("len1"), 10.0}, {QStringLiteral("len2"), 60.0}});
        roi = lineRoiOf(rig.sol, rig.strSt, strLine);
        CHECK(roi.value(QStringLiteral("len1")).toDouble() == doctest::Approx(10.0));
        CHECK(roi.value(QStringLiteral("phi")).toDouble() == doctest::Approx(0.0));
    }
    // 20261110 ZJH 用户 11-10「测试时搜索成功或者失败都不要显示自己绘制的 ROI」
    SUBCASE("test view: after 「测试」 only results are drawn until the user goes back to a tool / another entry") {
        const QVariantList lstId = abi::homToTuple(HalconCpp::HHomMat2D());
        LocRig rig(QStringLiteral("circle"), fnPrep, [lstId] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<BaseEvaluator>(lstId)); });
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK_FALSE(rig.pCtl->testView());
        QString strWhy;
        REQUIRE_MESSAGE(rig.pCtl->testOnce(&strWhy), strWhy.toStdString());
        CHECK(rig.pCtl->testView());
        REQUIRE(waitIdle(rig.pCtl.get()));
        CHECK(rig.pCtl->testView());            // 20261110 ZJH 结果回来了还是只画结果（成功失败都一样）
        rig.pCtl->endTestView();                // 20261110 ZJH 点工具按钮
        CHECK_FALSE(rig.pCtl->testView());
        REQUIRE(rig.pCtl->testOnce(&strWhy));
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(rig.pCtl->select(rig.strKey));  // 20261110 ZJH 换条目
        CHECK_FALSE(rig.pCtl->testView());
    }
    // 20261110 ZJH 用户 11-10「没有卡尺曲线图，检测工位是有的」
    SUBCASE("charts: the evaluation of a find-line brings back its profile curves (the page shows them under the image)") {
        LocRig rig(QStringLiteral("circle"), fnPrep);
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        REQUIRE(rig.pCtl->setLive(QStringLiteral("numMeasures"), 5));        // 20261110 ZJH 短短一段上少摆几个量测区
        REQUIRE(rig.pCtl->setLive(QStringLiteral("measureWidth"), 2.0));
        REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.2));
        // 20261110 ZJH 圆顶上那一小段近似直线（圆心行 100、列 120、半径 30：顶在行 70；±8 列内弧高约 1 px）
        rig.pCtl->onRoiDrawn(QVariantMap{{QStringLiteral("row"), 70.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("phi"), 0.0},
                                          {QStringLiteral("len1"), 8.0}, {QStringLiteral("len2"), 10.0}});
        REQUIRE(pumpCtlUntil([&rig] { return rig.pCtl->lastEval().bFound; }, 15000));
        const QVariantMap mapChart = rig.pCtl->lastEval().mapChart;
        CHECK(mapChart.value(QStringLiteral("profile")).toList().size() > 0);
        CHECK(mapChart.value(QStringLiteral("profileLen")).toList().value(0).toInt() > 0);
        // 20261110 ZJH 只是评估拷贝里打开：方案里的节点没被写上这个开关
        CHECK_FALSE(rig.sol.station(rig.strSt)->flow.node(strLine)->params.value(QStringLiteral("outputProfile")).toBool());
    }
    SUBCASE("upstream did not locate (NaN base): the drawn box is not written") {
        const double dNan = std::numeric_limits<double>::quiet_NaN();
        const QVariantList lstBad{dNan, dNan, dNan, dNan, dNan, dNan};
        LocRig rig(QStringLiteral("circle"), fnPrep, [lstBad] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<BaseEvaluator>(lstBad)); });
        const QString strKey = rig.strSt + QLatin1Char('/') + strLine;
        REQUIRE(rig.pCtl->select(strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QVariantMap roiBefore = lineRoiOf(rig.sol, rig.strSt, strLine);
        QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::message);
        rig.pCtl->onRoiDrawn(QVariantMap{{QStringLiteral("row"), 120.0}, {QStringLiteral("col"), 90.0}, {QStringLiteral("phi"), 0.3},
                                          {QStringLiteral("len1"), 40.0}, {QStringLiteral("len2"), 12.0}});
        CHECK(lineRoiOf(rig.sol, rig.strSt, strLine) == roiBefore);
        CHECK(spy.count() == 1);   // 20261110 ZJH 说一句为什么没写
    }
}

// 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：线上模型框是训练图上的坐标；眼前这张图上件挪了位置，框还摆在老地方、
// 匹配结果在别处——这时点「训练」训的是框下面随便什么东西。找到了就把框与定位点平移到找到的地方，没拖过框的训练按图上摆的那个框训
TEST_CASE("model box follows the match 11-10: on an image where the part moved, the box and origin are drawn where the model was found; training uses that box") {
    CtlRig rig;
    // 20261110 ZJH 线上那份的训练摘要：训练时定位点在训练图的 (行 25, 列 25)（训练域重心，偏移 0）
    {
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 25.0}, {QStringLiteral("domainCentroidCol"), 25.0},
                                          {QStringLiteral("originRow"), 0.0}, {QStringLiteral("originCol"), 0.0}}).toJson());
    }
    const auto fnRoi = [&rig] { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("modelRoi")).toMap(); };
    // 20261110 ZJH 换一次图（重取 + 重评），等这一次评估报的行到了
    const auto fnEvalAt = [&rig](double dRow, double dCol) {
        rig.pScript->dFoundRow = dRow;
        rig.pScript->dFoundCol = dCol;
        rig.pCtl->setImageSource(TplImageSource::Current);
        // 20261112 ZJH P1b B3：框要等「多找」回来、确认图上没有别处的同款件才跟着挪，所以也等多找那一次回来
        return ctlPumpUntil([&rig, dRow] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound && std::abs(rig.pCtl->lastEval().dY - dRow) < 1e-9 && !rig.pCtl->lastEval().bMultiPending; });
    };
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    // ① 就在训练时的位置找到（差不到半个像素）：框原样、手柄不抖
    REQUIRE(fnEvalAt(25.2, 25.0));
    CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));
    // ② 件挪了（行 +7、列 +9）：框与定位点跟过去，换代号变（页面重挂手柄）
    const quint64 nSerial = rig.pCtl->locatorBaseSerial();
    REQUIRE(fnEvalAt(32.0, 34.0));
    CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));
    CHECK(rig.pCtl->locatorBaseSerial() != nSerial);
    double dRow = 0.0, dCol = 0.0;
    REQUIRE(rig.pCtl->currentOriginPoint(&dRow, &dCol));
    CHECK(dRow == doctest::Approx(32.0));
    CHECK(dCol == doctest::Approx(34.0));
    // ③ 人拖过框：就是他摆的（不再替他挪）；放弃改动回到跟着找到的位置
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK(rig.pCtl->displayRoi() == ctlRoi(12, 12, 44, 44));
    rig.pCtl->discardDraft();
    CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));
    // ④ 没拖过框直接点训练：按图上摆的那个框训（写进参数的是挪过的框，不是训练图上的老坐标）
    REQUIRE(fnRoi() == ctlRoi(10, 10, 40, 40));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(fnRoi() == ctlRoi(17, 19, 47, 49));
}

// 20261111 ZJH 评审 G1：编辑器列目录取图（sourceFolderImages）与图像源算子同口径——同组帧（_C<n>）不收，调机钉的「第一张」才与运行读的一致
TEST_CASE("sourceFolderImages: peer frames (_C<n>) are skipped like the image-source tool") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    for (const char* szName : {"NG_100000_001_S1.png", "NG_100000_001_S1_C2.png", "NG_100001_001_S2.png"}) {
        QImage img(4, 4, QImage::Format_Grayscale8);
        img.fill(0);
        REQUIRE(img.save(tmp.path() + QLatin1Char('/') + QString::fromLatin1(szName)));
    }
    const QStringList lst = sourceFolderImages(tmp.path());
    REQUIRE(lst.size() == 2);
    CHECK(lst.at(0).endsWith(QStringLiteral("NG_100000_001_S1.png")));
    CHECK(lst.at(1).endsWith(QStringLiteral("NG_100001_001_S2.png")));
}

// 20261111 ZJH S3c（评审 N4）：对位 / 拾取位置工位的 Mark 装入带非零定位点的单份包——包的定位点要原样搬过来，不被「第一次训练 / 换了框自动放图形中心」盖掉。
// 包的框与线上不同（线上还没训练）；训练后 originRow / originCol 等于包里的偏移
TEST_CASE("S3c N4 controller: installing a single-template bundle with a non-zero locating point on a position station keeps the bundle's point (no auto-centring)") {
    CtlRig rig;
    ctlMakePositionStation(rig);
    FlowNode* pNode = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"));
    REQUIRE(pNode);
    pNode->params.set(QStringLiteral("refImage"), QString());   // 20261111 ZJH 线上还没训练
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    BundleContent content;   // 20261111 ZJH 手拼一个包的内容：方块图、框 (10,10)-(40,40)、定位点偏移 (行 +3、列 -4)
    content.strToolType = QStringLiteral("ShapeMatch");
    content.hoRef = squareImage();
    content.roiModel = ctlRoi(10, 10, 40, 40);
    content.mapParams.insert(QStringLiteral("originRow"), 3.0);
    content.mapParams.insert(QStringLiteral("originCol"), -4.0);
    QStringList lstNotApplied;
    REQUIRE(rig.pCtl->installBundle(content, QStringLiteral("包"), QStringLiteral("包"), &lstNotApplied));
    CHECK(rig.pCtl->draft().bOrigin);   // 20261111 ZJH 定位点进了草稿（换算成图像坐标），不是只躺在建模键里
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QPointF off = ctlOriginOffset(rig);   // 20261111 ZJH (列, 行)
    CHECK(off.y() == doctest::Approx(3.0).epsilon(0.001));
    CHECK(off.x() == doctest::Approx(-4.0).epsilon(0.001));
}

// 20261111 ZJH S3c（评审建议 7）：包里没有可用的参考图时装不进去，要说原因（原来悄悄交回假、调用方却当控制器说过了）
TEST_CASE("S3c installBundle without a usable reference image says why") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    BundleContent content;   // 20261111 ZJH 空内容：没有参考图
    CHECK_FALSE(rig.pCtl->installBundle(content, QStringLiteral("包"), QStringLiteral("包"), nullptr));
    CHECK_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.join(QLatin1Char(10)).contains(QStringLiteral("参考图")));
}

// 20261112 ZJH 用户走查现象 E（最重）：有穴位 / 多实例时，模板页红色模型框被「跟着找到的位置」平移到第一个结果上——那可能是别的件；
// 此时拖框、或不拖直接点「训练」，模型会静默换成另一个件。要的行为：节点示教过穴位、这次评估找到不止一个实例、或眼前就是训练图时，红框不平移；
// 不拖直接训练按线上模型区训；拖了就是拖到的坐标（单实例、非训练图上平移那条原有路径见上一个用例，保持不变）
TEST_CASE("fix E model box does not follow the first result when the node has taught cavities, when more than one instance was found, or on the training image; training keeps the online box; a drag is kept as drawn") {
    CtlRig rig;
    {   // 20261112 ZJH 线上那份的训练摘要：训练时定位点在训练图的 (行 25, 列 25)
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 25.0}, {QStringLiteral("domainCentroidCol"), 25.0},
                                          {QStringLiteral("originRow"), 0.0}, {QStringLiteral("originCol"), 0.0}}).toJson());
    }
    const auto fnRoi = [&rig] { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("modelRoi")).toMap(); };
    // 20261112 ZJH 在 eSource 这个来源上评一次，等这一次评估报的行到了
    const auto fnEvalAt = [&rig](double dRow, double dCol, TplImageSource eSource) {
        rig.pScript->dFoundRow = dRow;
        rig.pScript->dFoundCol = dCol;
        rig.pCtl->setImageSource(eSource);
        return ctlPumpUntil([&rig, dRow] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound && std::abs(rig.pCtl->lastEval().dY - dRow) < 1e-9 && !rig.pCtl->lastEval().bMultiPending; });
    };
    // 20261112 ZJH 红框没被平移、定位点还在训练时的位置；不拖直接训练模型区不变；拖了就是拖到的坐标
    const auto fnCheckNoFollow = [&rig, &fnRoi](const char* szWhy) {
        INFO(szWhy);
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 红框就画在线上模型区原位
        double dRow = 0.0, dCol = 0.0;
        REQUIRE(rig.pCtl->currentOriginPoint(&dRow, &dCol));
        CHECK(dRow == doctest::Approx(25.0));                       // 20261112 ZJH 定位点也不跟着挪
        CHECK(dCol == doctest::Approx(25.0));
        // 20261112 ZJH 人拖一下框：草稿里就是拖到的坐标（不是平移后的）
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        CHECK(rig.pCtl->draft().bRoi);
        CHECK(rig.pCtl->draft().roi == ctlRoi(12, 12, 44, 44));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(12, 12, 44, 44));
        rig.pCtl->discardDraft();
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 放弃后回到线上原位
        // 20261112 ZJH 不拖直接点训练：训练候选的模型区就是线上的，不是别处那个结果的位置
        REQUIRE(fnRoi() == ctlRoi(10, 10, 40, 40));
        const int nVerBefore = rig.pCtl->onlineVersion();   // 20261112 ZJH P1b I5：训练前的线上版本（要核训练真的生效、版本涨了，别只等到信号）
        bool bTrainOk = false;
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitTrainFinished(rig.pCtl.get(), &bTrainOk));
        CHECK(bTrainOk);                                          // 20261112 ZJH P1b I5：训练生效了
        CHECK(rig.pCtl->onlineVersion() > nVerBefore);            // 20261112 ZJH P1b I5：版本涨了
        CHECK(fnRoi() == ctlRoi(10, 10, 40, 40));
    };
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    SUBCASE("this evaluation found more than one instance (the first one may be another part)") {
        rig.pScript->nFoundCount = 2;
        REQUIRE(fnEvalAt(32.0, 34.0, TplImageSource::Current));
        fnCheckNoFollow("two instances found: the box stays on the online model area");
    }
    SUBCASE("the node has taught cavities (results are re-ordered by cavity number)") {
        rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("cavities"), QStringLiteral("[{\"r\":25,\"c\":25},{\"r\":25,\"c\":300}]"));
        REQUIRE(fnEvalAt(32.0, 34.0, TplImageSource::Current));
        fnCheckNoFollow("cavities taught: the box stays on the online model area");
    }
    SUBCASE("the picture is the training image itself: never follow, even if the evaluation reports another place") {
        REQUIRE(fnEvalAt(32.0, 34.0, TplImageSource::Train));
        fnCheckNoFollow("training image: the box stays on the online model area");
    }
}

// 20261112 ZJH P1b B3（评审：守卫「找到不止一个实例」被多找的异步窗口绕过）：节点只找 1 个（缺省）时，主评估回来 nCount 就是 1，别处那件要靠多找那一次（几百 ms ～ 2 s）
// 才发现。窗口里红框不能平移——此刻点训练 / 拖框会用平移后的坐标；每次改参数重评也不能先跳到另一件再跳回来；多找发不出按「不知道别处有没有」处理
TEST_CASE("P1b B3 the box does not follow the first result while the multi-instance check is still out (train and drag use the true area), nor when the check could not be sent; a confirmed answer is kept while re-evaluating") {
    CtlRig rig;
    {   // 20261112 ZJH 线上那份的训练摘要：训练时定位点在训练图的 (行 25, 列 25)
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 25.0}, {QStringLiteral("domainCentroidCol"), 25.0},
                                          {QStringLiteral("originRow"), 0.0}, {QStringLiteral("originCol"), 0.0}}).toJson());
    }
    const auto fnRoi = [&rig] { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("modelRoi")).toMap(); };
    // 20261112 ZJH 换到「当前帧」、重评，等主评估回来（报的行到了）；多找那一次不等（用例按住它造窗口）
    const auto fnMainEvalAt = [&rig](double dRow, double dCol) {
        rig.pScript->dFoundRow = dRow;
        rig.pScript->dFoundCol = dCol;
        rig.pCtl->setImageSource(TplImageSource::Current);
        return ctlPumpUntil([&rig, dRow] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound && std::abs(rig.pCtl->lastEval().dY - dRow) < 1e-9; });
    };
    // 20261112 ZJH 等多找回来（pending 清掉）
    const auto fnWaitMulti = [&rig] { return ctlPumpUntil([&rig] { return !rig.pCtl->lastEval().bMultiPending; }); };
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->nFoundCount = 1;   // 20261112 ZJH 缺省的 numMatches=1：主评估只报一个
    SUBCASE("numMatches=1 and the other part is found only by the multi check: nothing moves in the window; train and drag in the window use the true area") {
        rig.pScript->bTwin = true;           // 20261112 ZJH 图上还有一处一样的（多找那次才发现）
        rig.pScript->bHoldMulti = true;      // 20261112 ZJH 多找先不回
        REQUIRE(fnMainEvalAt(32.0, 34.0));
        REQUIRE(rig.pCtl->lastEval().bMultiPending);   // 20261112 ZJH 夹具自检：窗口开着
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 窗口里红框在线上原位（改前：已平移到 (17,19,47,49)）
        double dRow = 0.0, dCol = 0.0;
        REQUIRE(rig.pCtl->currentOriginPoint(&dRow, &dCol));
        CHECK(dRow == doctest::Approx(25.0));                       // 20261112 ZJH 定位点也不跟
        CHECK(dCol == doctest::Approx(25.0));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));              // 20261112 ZJH 窗口里拖框：草稿就是拖到的坐标
        CHECK(rig.pCtl->draft().roi == ctlRoi(12, 12, 44, 44));
        rig.pCtl->discardDraft();
        // 20261112 ZJH 窗口里不拖直接点训练：按线上框训（改前：采用平移后的框 (17,19,47,49)）
        const int nVerBefore = rig.pCtl->onlineVersion();
        bool bTrainOk = false;
        REQUIRE(rig.pCtl->train());
        rig.pScript->bHoldMulti = false;     // 20261112 ZJH 放开多找（训练的回测排在它后面）
        REQUIRE(waitTrainFinished(rig.pCtl.get(), &bTrainOk));
        CHECK(bTrainOk);
        CHECK(rig.pCtl->onlineVersion() > nVerBefore);
        CHECK(fnRoi() == ctlRoi(10, 10, 40, 40));
    }
    SUBCASE("numMatches=1 and the multi check finds the other part: the final state is the online area too") {
        rig.pScript->bTwin = true;
        REQUIRE(fnMainEvalAt(32.0, 34.0));
        REQUIRE(fnWaitMulti());
        CHECK_FALSE(rig.pCtl->lastEval().vecOthers.isEmpty());   // 20261112 ZJH 夹具自检：多找发现了别处的那件
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));
    }
    SUBCASE("one part only: the box follows it once the multi check has confirmed there is no other, and keeps following while a re-evaluation is out") {
        rig.pScript->bHoldMulti = true;
        REQUIRE(fnMainEvalAt(32.0, 34.0));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 窗口里还不确认
        rig.pScript->bHoldMulti = false;
        REQUIRE(fnWaitMulti());
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));   // 20261112 ZJH 多找回来没有别的件：跟过去（原有行为）
        // 20261112 ZJH 改参数重评：主评估回来、新的多找还没回来——沿用上一次已确认的结论（还是跟着），不先跳回去
        rig.pScript->bHoldMulti = true;
        rig.pCtl->reevaluate();
        REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bMultiPending; }));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));
        rig.pScript->bHoldMulti = false;
        REQUIRE(fnWaitMulti());
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));
    }
    SUBCASE("two parts: the box stays on the online area and does not jump to the other part and back while a re-evaluation is out") {
        rig.pScript->bTwin = true;
        REQUIRE(fnMainEvalAt(32.0, 34.0));
        REQUIRE(fnWaitMulti());
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));
        rig.pScript->bHoldMulti = true;
        rig.pCtl->reevaluate();                                     // 20261112 ZJH 改参数重评
        REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bMultiPending; }));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 窗口里不跳（改前：新结果 nCount=1、vecOthers 被清空 → 先跳到另一件）
        rig.pScript->bHoldMulti = false;
        REQUIRE(fnWaitMulti());
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));
    }
    SUBCASE("the multi check can not be sent (the job is busy with a queued backtest): unknown whether another part exists, so the box does not follow") {
        rig.pScript->nSleepMs = 200;   // 20261112 ZJH 主评估多睡一会：趁它在跑点训练，训练排在它后面，评估一回来作业就被训练的回测占着
        rig.pScript->dFoundRow = 32.0;
        rig.pScript->dFoundCol = 34.0;
        rig.pCtl->setImageSource(TplImageSource::Current);
        REQUIRE(rig.pCtl->train());    // 20261112 ZJH 排在评估后面
        REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound; }));
        CHECK(rig.pCtl->lastEval().bMultiFailed);                   // 20261112 ZJH 多找发不出：记成「不知道」
        CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH 改前：已平移（多找永远发现不了别处那件）
        rig.pScript->nSleepMs = 0;
        rig.pCtl->stop();
        waitIdle(rig.pCtl.get());
    }
    // 20261112 ZJH P1c R1（评审 R1 / 协调者裁定）：窗口里点训练，训的就是画面上那个框——显示与训练同一口径（都用 matchShift），不再有「画着 A 训 B」的矛盾。
    // 改前 train() 多一道「多找没回来就不采用」，与显示（沿用已确认的结论）矛盾：画面是平移后的框、训的却是线上原位
    SUBCASE("a training started while a re-evaluation's multi check is out trains the box that is displayed (the confirmed shift), not another one") {
        REQUIRE(fnMainEvalAt(32.0, 34.0));
        REQUIRE(fnWaitMulti());
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));   // 20261112 ZJH 已确认：跟着挪
        rig.pScript->bHoldMulti = true;
        rig.pCtl->reevaluate();                                     // 20261112 ZJH 重评：新的多找还没回来
        REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bMultiPending; }));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));   // 20261112 ZJH 显示沿用已确认的结论
        bool bTrainOk = false;
        REQUIRE(rig.pCtl->train());                                 // 20261112 ZJH P1c R1：窗口里点训练：画面上是什么框就训什么框
        rig.pScript->bHoldMulti = false;
        REQUIRE(waitTrainFinished(rig.pCtl.get(), &bTrainOk));
        CHECK(bTrainOk);
        CHECK(fnRoi() == ctlRoi(17, 19, 47, 49));                   // 20261112 ZJH P1c R1：训的是显示的（已确认平移后的）框；改前训了线上原位 (10,10,40,40)
    }
    rig.pScript->bHoldMulti = false;   // 20261112 ZJH 收尾：不留按住的多找
}

// 20261112 ZJH P1b 现象 B（延迟登记）：标准形状 / 装模板包起草稿与放框当时不压撤销步；训练没开起来（train() 被拒）时当场补压**一条**草稿步，
// 撤销它草稿就没了；补压之后（延迟登记已结束）再拖框是普通草稿步
TEST_CASE("P1b deferred draft step: starting a generated draft pushes nothing; when train() is refused the one draft step is pushed at once (undo takes the draft away), later box drags are ordinary steps") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->useGeneratedImage(grayImage(70), QStringLiteral("标准形状")));
    const int nIdx0 = session.stack()->index();
    rig.pCtl->beginGeneratedDraft(QStringLiteral("起标准形状草稿"));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK(session.stack()->index() == nIdx0);                       // 20261112 ZJH 起草稿 + 放框：当时不压步
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->draft().bFromGenerated);
    rig.bPermit = false;                                            // 20261112 ZJH 没权限：train() 被拒
    CHECK_FALSE(rig.pCtl->train());
    CHECK(session.stack()->index() == nIdx0 + 1);                   // 20261112 ZJH 被拒：补压了一条草稿步
    CHECK(session.undoText().contains(QStringLiteral("起标准形状草稿")));
    CHECK(rig.pCtl->draft().dirty());                               // 20261112 ZJH 草稿照旧留着
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().dirty());                         // 20261112 ZJH 撤销：起草稿之前（没有草稿）
    rig.pCtl->onRoiDrawn(ctlRoi(14, 14, 46, 46));                   // 20261112 ZJH 延迟登记已结束：这是普通草稿步
    CHECK(session.stack()->index() == nIdx0 + 1);
    CHECK(session.undoText().contains(QStringLiteral("框模板")));
}


// 20261112 ZJH P1c R2（评审 R2）：「按合成图做的」标记只在起草稿（标准形状 / 装包）那一刻打——之后在合成图上手拖框 / 涂掩模 / 设原点 / 改建模键，
// 草稿里的内容同样在那张合成图的坐标系里，不打标记的话离开合成图再重做这一步，会把它放到训练图上（页面写「已改」、点训练却训不了）。
// 要的行为：合成图上做的任何草稿改动都带标记；离开合成图后重做这一步不放回、并说原因（R4：撤销步返回真 + 告警）
TEST_CASE("P1c R2 every draft edit made on the generated picture is marked as made on it; after leaving that picture, redoing the step does not put it back and says why") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const auto rect = [](double dR1, double dC1, double dR2, double dC2) {   // 20261112 ZJH 一个轴对齐矩形（含端点）
        HalconCpp::HRegion ho;
        ho.GenRectangle1(dR1, dC1, dR2, dC2);
        return ho;
    };
    std::function<void()> fnEdit;   // 20261112 ZJH 在合成图上做的那一种草稿改动
    SUBCASE("box dragged") { fnEdit = [&rig] { rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44)); }; }
    SUBCASE("mask finished") { fnEdit = [&rig, &rect] { rig.pCtl->onMaskFinished(rect(10, 10, 19, 19)); }; }
    SUBCASE("clutter finished") { fnEdit = [&rig, &rect] { rig.pCtl->onClutterFinished(rect(30, 30, 39, 39)); }; }
    SUBCASE("mask layers painted") { fnEdit = [&rig, &rect] { rig.pCtl->setMaskLayers(rect(10, 10, 19, 19), HalconCpp::HRegion(), QStringLiteral("涂一笔")); }; }
    SUBCASE("origin clicked") { fnEdit = [&rig] { rig.pCtl->onOriginClicked(20.0, 30.0); }; }
    SUBCASE("model key changed") { fnEdit = [&rig] { rig.pCtl->setDraftModelParam(QStringLiteral("numLevels"), 3); }; }
    REQUIRE(static_cast<bool>(fnEdit));
    REQUIRE(rig.pCtl->useGeneratedImage(grayImage(70), QStringLiteral("标准形状")));
    CHECK(rig.pCtl->imageSource() == TplImageSource::Generated);
    const int nIdx0 = session.stack()->index();
    fnEdit();                                                  // 20261112 ZJH 在合成图上改草稿（没经 beginGeneratedDraft）
    CHECK(session.stack()->index() == nIdx0 + 1);             // 20261112 ZJH 一条普通草稿步
    REQUIRE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->draft().bFromGenerated);                  // 20261112 ZJH P1c R2：带「按合成图做的」标记（改前：没有）
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pCtl->draft().dirty());                   // 20261112 ZJH 撤销：草稿没了
    rig.pCtl->setImageSource(TplImageSource::Train);          // 20261112 ZJH 离开合成图：回到训练图
    REQUIRE(waitIdle(rig.pCtl.get()));
    strWhy.clear();
    REQUIRE(session.redo(&strWhy));                           // 20261112 ZJH 重做那一步：做成了（返回真），但草稿放不回来
    CHECK_FALSE(rig.pCtl->draft().dirty());                   // 20261112 ZJH P1c R2：合成图坐标系里的草稿不放到训练图上（改前：放回了）
    CHECK_MESSAGE(strWhy.contains(QStringLiteral("没有可放回的内容")), (std::string("P1c R4: the step says nothing could be put back; got: ") + strWhy.toStdString()));   // 20261112 ZJH P1c R4：告警说清楚
}

// 20261112 ZJH P1c S3（评审建议）：测试拍照换了帧，上一帧确认过的「红框跟着挪」结论不该沿用——新帧的多找没回来之前红框在线上原位（沿用旧结论 = 画着上一帧的挪法）
TEST_CASE("P1c S3 replacing the frame by a test grab drops the confirmed shift: until the new frame's multi check answers, the box is on the online area") {
    CtlRig rig(true);
    {   // 20261112 ZJH 线上那份的训练摘要：训练时定位点在训练图的 (行 25, 列 25)
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 25.0}, {QStringLiteral("domainCentroidCol"), 25.0},
                                          {QStringLiteral("originRow"), 0.0}, {QStringLiteral("originCol"), 0.0}}).toJson());
    }
    rig.fnGrab = [](const QString&, std::function<void(const abi::FramePtr&, const QString&)> fnDone, QString*) {
        QTimer::singleShot(10, [fnDone] {   // 20261112 ZJH 异步回一帧
            auto p = std::make_shared<abi::Frame>();
            p->hoImage = grayImage(77);
            fnDone(p, QStringLiteral("相机「相机1」现拍"));
        });
        return true;
    };
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->nFoundCount = 1;
    rig.pScript->dFoundRow = 32.0;
    rig.pScript->dFoundCol = 34.0;
    rig.pCtl->setImageSource(TplImageSource::Current);
    REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound && !rig.pCtl->lastEval().bMultiPending; }));
    CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));   // 20261112 ZJH 夹具自检：这一帧上已确认只有一件、框跟着挪了
    rig.pScript->bHoldMulti = true;                             // 20261112 ZJH 新帧的多找先不回
    QString strWhy;
    REQUIRE_MESSAGE(rig.pCtl->testOnce(&strWhy), strWhy.toStdString());
    REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bMultiPending; }));   // 20261112 ZJH 新帧的主评估回来了、多找还欠着
    CHECK(rig.pCtl->displayRoi() == ctlRoi(10, 10, 40, 40));   // 20261112 ZJH P1c S3：窗口里在线上原位（改前：沿用上一帧的结论，仍是 (17,19,47,49)）
    rig.pScript->bHoldMulti = false;
    REQUIRE(ctlPumpUntil([&rig] { return !rig.pCtl->lastEval().bMultiPending; }));
    CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));   // 20261112 ZJH 多找回来确认只有一件：又跟着挪
    REQUIRE(waitIdle(rig.pCtl.get()));
}

// 20261112 ZJH P1c S4（评审建议）：用户在「多找没回来」的窗口里拖了框（草稿里有框），多找回来时挪法的结论变了——画面上画的是草稿框、根本没变，
// 不该换代（换代 = 页面重挂手柄，会把正拖着的手柄打断）。没有草稿框时照常换代
TEST_CASE("P1c S4 when the multi check returns while the user holds a draft box, the shift change does not re-hang the handles (no serial bump); without a draft box it still does") {
    CtlRig rig;
    {   // 20261112 ZJH 线上那份的训练摘要：训练时定位点在训练图的 (行 25, 列 25)
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 25.0}, {QStringLiteral("domainCentroidCol"), 25.0},
                                          {QStringLiteral("originRow"), 0.0}, {QStringLiteral("originCol"), 0.0}}).toJson());
    }
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->nFoundCount = 1;
    rig.pScript->dFoundRow = 32.0;
    rig.pScript->dFoundCol = 34.0;
    rig.pScript->bHoldMulti = true;                // 20261112 ZJH 多找先不回
    rig.pCtl->setImageSource(TplImageSource::Current);
    REQUIRE(ctlPumpUntil([&rig] { return rig.pCtl->lastEval().bRan && rig.pCtl->lastEval().bFound && rig.pCtl->lastEval().bMultiPending; }));
    SUBCASE("a draft box is held: the serial stays") {
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));   // 20261112 ZJH 窗口里拖框
        const quint64 nSerial = rig.pCtl->locatorBaseSerial();
        rig.pScript->bHoldMulti = false;
        REQUIRE(ctlPumpUntil([&rig] { return !rig.pCtl->lastEval().bMultiPending; }));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(12, 12, 44, 44));   // 20261112 ZJH 画的还是草稿框
        CHECK(rig.pCtl->locatorBaseSerial() == nSerial);           // 20261112 ZJH P1c S4：没换代（改前：多找确认可以挪，换代了）
    }
    SUBCASE("no draft box: the shift change re-hangs the handles") {
        const quint64 nSerial = rig.pCtl->locatorBaseSerial();
        rig.pScript->bHoldMulti = false;
        REQUIRE(ctlPumpUntil([&rig] { return !rig.pCtl->lastEval().bMultiPending; }));
        CHECK(rig.pCtl->displayRoi() == ctlRoi(17, 19, 47, 49));
        CHECK(rig.pCtl->locatorBaseSerial() > nSerial);            // 20261112 ZJH 对照：没有草稿框，框挪了就要换代
    }
    rig.pScript->bHoldMulti = false;
    REQUIRE(waitIdle(rig.pCtl.get()));
}

// 20261112 ZJH P1c R5（评审 R5）：补偿出口的撤销栈——标准形状 / 装包起了草稿后训练没生效的各个出口，必须恰好补压一条草稿步（栈不被清、不多不少）；
// 换方案则整段丢弃（不补压、也不留着复活）。「回测开不成」那个出口只在作业忙标志与 busy() 之间的数据竞争里才走到，无法确定性地测
TEST_CASE("P1c R5 compensation exits: a failed candidate write and a draft moved during training each leave exactly one draft step (stack kept, undo puts the earlier draft back); a reset drops the deferred step without pushing") {
    CtlRig rig;
    UndoSession session(rig.sol);
    rig.pCtl->setUndoSession(&session, [] { return true; });
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(11, 11, 41, 41));   // 20261112 ZJH 先在训练图上手拖一个框 B0（栈里先有一步：证明「栈不被清」）
    REQUIRE(session.stack()->index() == 1);
    const int nIdx0 = session.stack()->index();     // 20261112 ZJH 起标准形状草稿之前的栈位置
    REQUIRE(rig.pCtl->useGeneratedImage(grayImage(70), QStringLiteral("标准形状")));
    rig.pCtl->beginGeneratedDraft(QStringLiteral("起标准形状草稿"));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));   // 20261112 ZJH 合成图上的草稿框 G1（延迟登记中：这两步都不单独压）
    REQUIRE(session.stack()->index() == nIdx0);
    REQUIRE(rig.pCtl->draft().bFromGenerated);
    // 20261112 ZJH 每个出口之后：栈里恰好多一条草稿步；那一步撤销 = 回到起草稿之前的 B0（不是合成图上的 G1）
    const auto fnCheckOneStepAndUndo = [&](const char* szWhy) {
        INFO(szWhy);
        CHECK(session.stack()->index() == nIdx0 + 1);                                  // 20261112 ZJH 恰好一步
        CHECK(session.stack()->count() == nIdx0 + 1);                                  // 20261112 ZJH 栈没被清、没多出别的步
        CHECK(session.undoText().contains(QStringLiteral("起标准形状草稿")));
        QString strWhy;
        REQUIRE(session.undo(&strWhy));
        CHECK(rig.pCtl->draft().bRoi);
        CHECK(rig.pCtl->draft().roi == ctlRoi(11, 11, 41, 41));                        // 20261112 ZJH 撤销：回到起草稿之前的 B0
        CHECK_FALSE(rig.pCtl->draft().bFromGenerated);
        CHECK(session.stack()->index() == nIdx0);
    };
    SUBCASE("the candidate cannot be written") {
        rig.pCtl->setWriteFaultForTest(TemplatePageController::TestWriteFault::Fail);
        bool bOk = true;
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitTrainFinished(rig.pCtl.get(), &bOk));
        CHECK_FALSE(bOk);                                                              // 20261112 ZJH 训练没生效
        CHECK(rig.pCtl->draft().dirty());                                              // 20261112 ZJH 草稿照旧留着
        fnCheckOneStepAndUndo("write failed");
    }
    SUBCASE("the draft is moved while the training runs") {
        bool bOk = true;
        REQUIRE(rig.pCtl->train());
        const HalconCpp::HRegion hoMask = [] { HalconCpp::HRegion ho; ho.GenRectangle1(10.0, 10.0, 19.0, 19.0); return ho; }();
        rig.pCtl->setMaskLayers(hoMask, HalconCpp::HRegion(), QStringLiteral("涂一笔"));   // 20261112 ZJH 训练在途时又涂了一笔
        REQUIRE(waitTrainFinished(rig.pCtl.get(), &bOk));
        CHECK_FALSE(bOk);                                                              // 20261112 ZJH 这次作废
        CHECK(rig.pCtl->draft().bMask);                                                // 20261112 ZJH 后涂的那笔留在草稿里
        fnCheckOneStepAndUndo("draft moved");
    }
    SUBCASE("a reset drops the deferred step: nothing is pushed, and later edits are ordinary steps") {
        rig.pCtl->reset();                                                             // 20261112 ZJH 换方案
        CHECK(session.stack()->index() == nIdx0);                                      // 20261112 ZJH 没补压
        CHECK(session.stack()->count() == nIdx0);                                      // 20261112 ZJH 也没留着复活
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onOriginClicked(20.0, 30.0);                                         // 20261112 ZJH 之后的改动是普通草稿步（延迟登记已结束；不用拖框：同键 1 s 内会和前面那一步合并）
        CHECK(session.stack()->index() == nIdx0 + 1);
        CHECK(session.undoText().contains(QStringLiteral("定位点")));
    }
}
