// 20260908 ZJH U1-d Task 2：LocalFlowRunner 实现——工作线程本地跑草稿流程、按拓扑键缓存实例、源图回填
#include "LocalFlowRunner.h"
#include "Clock.h"
#include "DisplayPack.h"
#include "ITool.h"
#include "ResultTable.h"
#include "RunContext.h"
#include <QMetaObject>
#include <QThread>
#include <memory>

namespace quartz::ui {

// 20260908 ZJH 工作对象：moveToThread 到 LocalFlowRunner::m_pThread，FlowInstance 缓存（拓扑键/运行序号一起）
// 只在工作线程碰。必须是命名空间作用域的顶层类，不能嵌套进 LocalFlowRunner——moc 不支持 Q_OBJECT 用在嵌套类上
// （报错 "Meta object features not supported for nested classes"，见 LocalFlowRunner.h 里前置声明处的注释）。
// 定义与实现全放本 .cpp，文件末尾 #include "LocalFlowRunner.moc" 供 AUTOMOC 处理（同 src/tests/TestWorkerHost.cpp::
// ProbeWorker 的写法）；对外只在头文件里留一个前置声明，LocalFlowRunner 的公开接口不泄露这个实现细节
class LocalFlowRunnerWorker : public QObject {
    Q_OBJECT
public:
    explicit LocalFlowRunnerWorker(const vision::ToolRegistry& registry) : m_registry(registry) {}
    LocalRunResult runImpl(const LocalRunRequest& req);   // 20260908 ZJH 真正干活：runSync 与 start() 的异步路径共用同一份实现
signals:
    void done(const quartz::ui::LocalRunResult& result);
private:
    const vision::ToolRegistry&           m_registry;
    std::unique_ptr<vision::FlowInstance> m_pInst;        // 20260908 ZJH 当前缓存的实例；拓扑变了整份换掉，不修修补补
    QString                               m_strInstKey;   // 20260908 ZJH m_pInst 对应的拓扑键（topologyKey 的结果），判断要不要重建
    quint64                               m_nRunSeq = 0;  // 20260908 ZJH 本执行器累计运行序号，单调递增，不跨 LocalFlowRunner 实例共享
};

QString LocalFlowRunner::topologyKey(const vision::Flow& flow) {
    // 20260908 ZJH 只认拓扑：节点名+类型、连线的 from/to，不含参数与画布坐标——改参数不该让缓存的
    // FlowInstance 作废（applyParams 热更新更便宜，尤其形状匹配训练很贵），改连线/增删节点必须重建
    QStringList lstParts;
    for (const vision::FlowNode& n : flow.nodes) lstParts << (n.strName + QLatin1Char(':') + n.strType);
    lstParts.sort();   // 节点按名字排序：字典序即整串 "name:type" 的排序结果一致（name 是前缀）
    QStringList lstEdges;
    for (const vision::FlowEdge& e : flow.edges) lstEdges << (e.strFrom + QStringLiteral(">") + e.strTo);
    lstEdges.sort();
    lstParts += lstEdges;
    return lstParts.join(QLatin1Char(';'));   // 稳定序 + 固定分隔符：同一拓扑任何时候都算出同一个键
}

QString LocalFlowRunner::cameraSourceNodeWithoutFrame(const vision::Flow& flow, bool bHasFrame) {
    for (const vision::FlowNode& n : flow.nodes) {
        if (n.strType != QStringLiteral("ImageSource")) continue;
        const QString strSource = n.params.value(QStringLiteral("source")).toString();
        // 20260908 ZJH 与 ImageSourceParams.cpp::sourceFromKey 同一口径：空串（老方案缺键）或显式 "camera" 都是
        // 相机来源；这里只看 flow 节点的原始参数快照（还没经过 ParamSet::validate 的枚举钳制），在 instantiate
        // 之前就能判断，早失败、错误信息直给节点名
        if ((strSource.isEmpty() || strSource == QStringLiteral("camera")) && !bHasFrame) return n.strName;
    }
    return QString();   // 20260908 ZJH 没有这样的节点：不需要帧也能跑（纯文件/文件夹来源，或相机来源已经给了帧）
}

LocalFlowRunner::LocalFlowRunner(const vision::ToolRegistry& registry, QObject* pParent)
    : QObject(pParent) {
    // 20260908 ZJH finished 信号跨线程排队要传 LocalRunResult：Qt 的队列连接靠 QMetaType 拷贝/析构排队里的参数，
    // 不注册的话运行期只会打一条 "Cannot queue arguments" 警告然后把这次调用悄悄丢掉——构造期注册一次，全程有效
    qRegisterMetaType<quartz::ui::LocalRunResult>();
    m_pWorker = new LocalFlowRunnerWorker(registry);   // 20260908 ZJH 无父对象：moveToThread 要求对象转移前没有父
    m_pThread = new QThread();
    m_pWorker->moveToThread(m_pThread);
    // 20260908 ZJH 工作线程算完先落 m_bBusy=false 再转发 finished：主线程里 finished 槽内调用 busy() 看到的必是 false
    // （下面 start() 用例：QCoreApplication::processEvents 排到这个 lambda 时就是这个次序）。显式 Qt::QueuedConnection：
    // m_pWorker 在工作线程、this 在创建者线程，emit done(...) 时把这个 lambda 的调用投进 this 所在线程的事件队列
    connect(m_pWorker, &LocalFlowRunnerWorker::done, this, [this](const LocalRunResult& res) {
        m_bBusy.store(false);
        emit finished(res);
    }, Qt::QueuedConnection);
    m_pThread->start();
}

LocalFlowRunner::~LocalFlowRunner() {
    // 20260908 ZJH 先 quit 工作线程的事件循环、wait 它真正退出，确认线程不再跑了才能安全删工作对象——
    // 反过来（先删对象）会让还没处理完的排队调用访问已经释放的内存
    m_pThread->quit();
    m_pThread->wait();
    delete m_pWorker;
    delete m_pThread;
}

bool LocalFlowRunner::busy() const { return m_bBusy.load(); }

void LocalFlowRunner::start(const LocalRunRequest& req) {
    // 20260908 ZJH 忙则忽略：compare_exchange 原子地把 false 换成 true，只有第一个赶上的调用者能真正派工作线程去跑，
    // 后面在它跑完之前再调 start() 的，直接原样返回（不排队、不报错，界面按钮忙态期间本来就该禁用）
    bool bExpected = false;
    if (!m_bBusy.compare_exchange_strong(bExpected, true)) return;
    LocalFlowRunnerWorker* pWorker = m_pWorker;
    // 20260908 ZJH invokeMethod 的仿函数重载按值把 req 整体搬进工作线程执行：这条路径不走 QMetaType 参数封送
    // （只有当参数要跨线程当"信号参数"传递时才需要 Q_DECLARE_METATYPE/qRegisterMetaType），LocalRunRequest 不必注册元类型
    QMetaObject::invokeMethod(pWorker, [pWorker, req]() {
        const LocalRunResult res = pWorker->runImpl(req);
        emit pWorker->done(res);
    }, Qt::QueuedConnection);
}

LocalRunResult LocalFlowRunner::runSync(const LocalRunRequest& req) {
    // 20260908 ZJH 防御性编程补充：runSync 与 start() 共用同一个 LocalFlowRunnerWorker 的缓存状态
    // （m_pInst/m_strInstKey/m_nRunSeq，均无锁），类注释里"调用方保证不并发"只是约定，代码本身此前一点没拦。
    // 忙态时若真被并发调用，两个线程会同时踩这份状态——数据竞争，未定义行为。这里用 busy() 做早失败拦截，
    // 至少把"最常见的误用"（start() 还没跑完就调 runSync）从静默 UB 变成明确报错；仍是尽力而为：
    // busy() 到 runImpl() 真正开始之间还有一条极窄的 TOCTOU 窗口（另一线程恰好在这中间调 start()），
    // 完整杜绝需要给 Worker 状态加互斥锁，超出本任务范围，此处如实记在收尾报告里
    if (m_bBusy.load()) {
        LocalRunResult res;
        res.strError = QStringLiteral("本地执行器忙：上一次 start() 请求还没跑完，不能在此期间调用 runSync");
        return res;
    }
    // 20260908 ZJH 直接同步转调工作对象的实现：调用方保证不会与 start() 派出去的异步请求在同一实例上并发（类注释即契约）
    return m_pWorker->runImpl(req);
}

LocalRunResult LocalFlowRunnerWorker::runImpl(const LocalRunRequest& req) {
    LocalRunResult res;
    // 20260908 ZJH 帧规则最先查：相机来源没帧是「参数/环境没配对」，不该走到 instantiate/run 才暴露
    const QString strNeedFrame = LocalFlowRunner::cameraSourceNodeWithoutFrame(req.flow, req.pFrame != nullptr);
    if (!strNeedFrame.isEmpty()) {
        res.strError = QStringLiteral("节点「%1」是相机来源，需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹").arg(strNeedFrame);
        return res;   // 20260908 ZJH bOk 保持默认 false：这不是一次跑失败的结果，是压根没跑
    }
    // 20260908 ZJH 实例缓存：拓扑键没变就复用旧实例只 applyParams（便宜）；变了整份重建（instantiate 可能很贵，
    // 比如形状匹配要重新训练模板）
    const QString strKey = LocalFlowRunner::topologyKey(req.flow);
    QString strErr;
    if (!m_pInst || strKey != m_strInstKey) {
        auto pInst = std::make_unique<vision::FlowInstance>();
        if (!vision::FlowEngine::instantiate(req.flow, m_registry, *pInst, &strErr)) {
            res.strError = strErr;
            m_pInst.reset();       // 20260908 ZJH 实例化失败：缓存清空而不是留半成品，下一轮强制重建，不会拿着坏实例硬跑
            m_strInstKey.clear();
            return res;
        }
        m_pInst = std::move(pInst);
        m_strInstKey = strKey;
    } else {
        // 20260908 ZJH 拓扑不变：把 flow 里每个节点当前的参数值集热更新进已有实例（属性面板可能在两次试跑之间
        // 改过参数；即使没改，applyParams 重放一遍也是幂等的，代价可忽略）
        for (const vision::FlowNode& n : req.flow.nodes) {
            if (!vision::FlowEngine::applyParams(*m_pInst, n.strName, n.params, &strErr)) {
                res.strError = QStringLiteral("节点 %1 参数应用失败：%2").arg(n.strName, strErr);
                return res;
            }
        }
    }
    abi::ResultTable table;
    abi::RunContext  rc;
    // 20260908 ZJH 文件/文件夹来源不看帧——rc.frame 只当这一轮的节拍（ImageSourceTool::run 里 source!=camera 时
    // 根本不读 pFrame->hoImage）；没有外部帧时给个空白 Frame 占位，避免下游任何访问 rc.frame 的代码碰空指针
    rc.frame = req.pFrame ? req.pFrame : std::make_shared<abi::Frame>();
    rc.pTable = &table;
    rc.strStation = req.strStation;
    rc.nRunSeq = ++m_nRunSeq;   // 20260908 ZJH 本执行器实例内单调递增，不跨 LocalFlowRunner 实例共享
    rc.nDeadlineUs = req.nBudgetMs > 0 ? foundation::nowUs() + req.nBudgetMs * 1000 : 0;
    res.report = vision::FlowEngine::run(*m_pInst, rc, req.strStopAfter);
    // 20260908 ZJH 判定节点名字表：只有本地才知道哪些节点是 Judge（typeName() 要碰工具实例），buildDisplayPack
    // 本身不认识 FlowInstance，收好名字表传给它就行（Task 1 定的口径，见 DisplayPack.h/.cpp 注释）
    QStringList lstJudge;
    for (const auto& kv : m_pInst->tools) {
        if (kv.second && kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;
    }
    auto pPack = std::make_shared<vision::DisplayPack>(vision::buildDisplayPack(res.report, table, lstJudge));

    // 20260908 ZJH 源图回填：找流程里第一个 ImageSource 节点，把它写进结果表 <节点>.image 的图取出来当这次的显示帧——
    // 文件/文件夹来源时，算子看到的图（读盘那张）与用户在界面上看到的必须是同一张，不能还留着上一轮/旧的相机帧。
    // pFrameLocal 是可写句柄（要给 hoImage 赋值），最终交给 res.view.pFrame（类型 abi::FramePtr = shared_ptr<const Frame>）
    // 时走 non-const→const 的隐式转换；反过来把 const 的 req.pFrame 硬塞回可写变量不合法（shared_ptr<const T> 不能
    // 隐式转 shared_ptr<T>）——brief 原伪代码 `pFrameOut = req.pFrame` 那句编不过，这里改成分支赋值到 const 的
    // pFrameOut，两条分支都只做「加 const」方向的转换
    auto pFrameLocal = std::make_shared<abi::Frame>();
    bool bImg = false;
    for (const vision::FlowNode& n : req.flow.nodes) {
        if (n.strType != QStringLiteral("ImageSource")) continue;
        const QString strImgKey = abi::ResultTable::keyOf(n.strName, QStringLiteral("image"));
        if (table.hasImage(strImgKey)) { pFrameLocal->hoImage = table.image(strImgKey); bImg = true; }
        const QString strSrcKey = abi::ResultTable::keyOf(n.strName, QStringLiteral("sourceFile"));
        if (table.hasScalar(strSrcKey) && !table.scalar(strSrcKey).isEmpty()) res.strSourceFile = table.scalar(strSrcKey).first().toString();
        break;   // 20260908 ZJH 只认第一个 ImageSource 节点：多头节点的流程不在 S1 范围内
    }
    abi::FramePtr pFrameOut;
    if (bImg) pFrameOut = pFrameLocal;              // 回填成功：界面看到的就是算子看到的那张文件图
    else if (req.pFrame) pFrameOut = req.pFrame;    // 没回填到（没有 ImageSource 节点，或它这轮没写出 image）但有外部帧：退回原始帧
    else pFrameOut = pFrameLocal;                   // 两者都没有：给个空白 Frame 占位，不让 view.pFrame 是空指针

    res.view.strStation = req.strStation;
    res.view.nRunSeq    = rc.nRunSeq;
    res.view.bHasFrame  = true;
    res.view.pFrame      = pFrameOut;
    res.view.pDisplay    = pPack;
    res.view.bOk         = pPack->bOk;
    res.view.bEngineOk   = res.report.bOk;
    res.view.bAborted    = res.report.bAborted;
    res.view.nTotalUs    = res.report.nTotalUs;
    res.nTotalUs          = res.report.nTotalUs;
    res.bOk = true;   // 20260908 ZJH 跑到这里就是「流程走完了」，不代表判定合格——合格与否看 res.view.bOk（§2 原则 3）
    return res;
}

}

#include "LocalFlowRunner.moc"
