#pragma once
#include <QHash>          // 20260915 ZJH U-06：LocalRunResult::scalars
#include <QVariantList>
// 20260908 ZJH U1-d Task 2：本地执行器——编辑器/节点设置窗口「试跑一帧」「运行到此」按钮背后的适配层（S1 设计 §4.2）。
// 只依赖 QtCore + vision（不含 QWidget，见 07适配层 README 的分工）：把一条草稿 Flow（可能还没存进方案）交给工作线程
// instantiate/run，再用 Task 1 的 buildDisplayPack 打包成界面能画的 RecordView。
// 与 StationRunner 的关键差异：StationRunner 是常驻工位、连续跑、心跳驱动（WorkerHost）；本类是一次性请求/响应
// （点一下按钮跑一帧），用轻量的 QThread + 工作 QObject（moveToThread）足够，不需要心跳/看门狗那一整套
#include "Flow.h"
#include "FlowEngine.h"   // 20260908 ZJH LocalRunResult::report 是 vision::RunReport 的值成员，需要完整类型（不能只前置声明）
#include "Frame.h"
#include "RecordView.h"
#include "Station.h"   // 20261111 ZJH P4：applyStationCalibration 读工位的各相机标定文件
#include "ToolRegistry.h"
#include "TrialComm.h"   // 20260927 ZJH ③：请求带试跑通信安排、结果带回通信记录
#include <QMetaType>
#include <QObject>
#include <QMap>
#include <QString>
#include <atomic>

class QThread;   // 20260908 ZJH 前置声明足够：只在 .cpp 里 new，头文件只存指针（同 AcquisitionWorker.h 的写法）

namespace quartz::ui {

// 20260908 ZJH 工作对象前置声明——定义与实现全在 LocalFlowRunner.cpp（含 Q_OBJECT，AUTOMOC 靠 .cpp 末尾
// #include "LocalFlowRunner.moc" 处理，同 TestWorkerHost.cpp::ProbeWorker 的写法）。踩过的坑：本来想把它
// 当 LocalFlowRunner 的私有嵌套类，moc 直接报错「Meta object features not supported for nested classes」——
// Qt moc 不支持 Q_OBJECT 用在嵌套类上（不管访问级别），只能是命名空间作用域的顶层类，故改成这样
class LocalFlowRunnerWorker;

struct LocalRunRequest;
// 20261111 ZJH P4：把工位的全部相机标定（主相机 strCalibration + 其余 mapCameraCalibrations）、主相机名与相机数抄进试跑请求——所有开试跑的地方一律走它，口径与产线同一份
void applyStationCalibration(LocalRunRequest* pReq, const vision::StationDef& def);

// 20260908 ZJH 一次本地试跑的输入：flow 是草稿流程快照（可能还没存盘，编辑器改了参数/连线之后直接拿当前内存态来跑）；
// pFrame 非空时把它当这一轮的帧（相机来源必须给，否则报错不执行）；为空时文件/文件夹来源自己从盘上读，帧只当节拍；
// strStopAfter 非空即「运行到此」，命中 flow 里某节点名就跑完它（含）收尾，其后节点不跑也不进报告
struct LocalRunRequest {
    vision::Flow  flow;  // 20261031 ZJH 草稿流程快照（可能还没存盘）
    QString       strStation;  // 20261031 ZJH 工位名
    QString       strStopAfter;  // 20261031 ZJH 非空即运行到此：跑完这个节点（含）收尾
    abi::FramePtr pFrame;        // 20261031 ZJH 这一轮的帧，相机来源必须给
    qint64        nBudgetMs = 0;  // 20261031 ZJH 时间预算（毫秒），0 表示不设截止
    // 20260918 ZJH 用户 09-18「单个节点运行」（参考 XXVision 卡片上的 ▶）：非空即"只跑这一个节点"，
    // 上游用**上一轮留下的结果表**（本执行器自己缓存着），其余节点记 Skipped。
    // 退化规则见 runImpl：拓扑变了、或上一轮压根没跑过、或这个节点上一轮没跑到，都自动退回"运行到此"——
    // 20260929 ZJH ③ 修复（P4-3）：工位、标定（文件或它的修改时间）、输入帧（相机名 / 帧号 / 时间戳 / 件号）任一换了也退回——
    // 宁可多跑一遍，也不能拿一张对不上的旧表喂给算子（那会让用户看着一个"跑通了"的结果，其实读的是别的拓扑的数据）
    QString       strOnly;
    // 20260927 ZJH ③（对照猫头鹰「试跑时输出默认只预览」）：这一轮的通信安排。pDryRun 为空（没注入提供者：单测 / 旧路径）时
    // rc.pComm 留空，行为与改动前逐字一致；非空时执行器在栈上放一个 TrialCommAccess 注入——写 / 发拦下（或真发）、读不给占位值
    TrialCommPlan comm;
    // 20260927 ZJH ③ P4：本工位的标定文件（StationDef::strCalibration，与产线 StationRunner 装的是同一个字符串）。
    // 原先试跑从不注入 rc.pCalib，工位明明标定过，像素转物理在试跑里也必报「本工位没有标定」。空 = 这个工位没标定
    QString       strCalibration;
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：其余相机各自的标定文件（StationDef::mapCameraCalibrations）、主相机名（lstCameras 第一台）、相机总数——
    // 试跑按「节点 → 来源相机」取标定，口径与产线 StationRunner 同一份（CalibSet）。缺省（旧调用方 / 单相机）= 只有 strCalibration 那一份，行为不变
    QMap<QString, QString> mapCameraCalibrations;
    QString       strPrimaryCamera;
    int           nCameras = 0;
    // 20260928 ZJH ⑤b P4（R14）：单跑的目标在逐个检测区里时只跑第几个（0 起，节点设置窗口「看 #3」时的改参自动单跑）；-1 = 全部。
    // 引擎是否真这么跑了看结果里的 report.nOnlyInstance（单跑被退化成运行到此、个数越界时都不生效）
    int           nOnlyInstance = -1;
    // 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：真且 pFrame 有像素时，这一轮里
    // 文件 / 文件夹来源的图像源一律吃钉住的帧——只在请求拷贝里把它们改成相机来源、相机名给空（= 主帧，同 showCalipers 注入的手法），
    // 不从盘上读、文件夹不前进；方案与产线一个字都不动。相机来源的图像源照旧吃 pFrame。「转灰度」照节点参数在流程里做（钉的是原图）
    bool          bPinFrame = false;
    // 20261102 ZJH 钉图 P1：流程里不止一个文件来源图像源时各钉各的——节点名 → 这个节点钉住的帧（不在表里的吃 pFrame）。只在 bPinFrame 时看
    QHash<QString, abi::FramePtr> mapPinFrames;
    // 20261102 ZJH 钉图 P1：钉图这一轮第一个图像源的「来源文件」（编辑器按调机图给的绝对路径；内存里的相机帧为空）。
    // 钉图时图像源按相机来源跑、表里的 sourceFile 是空串，结果的 strSourceFile 改照它填（「当前图加为」记来源要用）
    QString       strPinSourceFile;
};

// 20260908 ZJH 一次本地试跑的输出：report/view 与工位线程 RunRecord 同一套口径（RecordView 见 07适配层/RecordView.h）。
// strSourceFile 是流程里第一个 ImageSource 节点这一轮的 sourceFile 标量（文件/文件夹来源有值，相机来源为空）——
// 结果表本身不进 RecordView，文件夹逐张前进这件事只能靠这个字段回填出来对外证明，测试断言用它
struct LocalRunResult {
    bool              bOk = false;  // 20261031 ZJH 流程走完了（不代表判定合格）
    QString           strError;     // 20261031 ZJH 没走完时的原因
    vision::RunReport report;       // 20261031 ZJH 引擎的运行报告
    RecordView        view;         // 20261031 ZJH 打包好的显示视图，判定看它的 bOk
    qint64            nTotalUs = 0;  // 20261031 ZJH 这一轮引擎总耗时（微秒）
    QString           strSourceFile;  // 20261031 ZJH 第一个图像源这一轮读的文件（相机来源为空）；20261102 ZJH 钉图时 = 请求的 strPinSourceFile
    // 20260915 ZJH U-06 调参辅助：这一轮结果表里的**全部标量**（键 = 节点.字段，值 = QVariantList），如卡尺的
    // profile / edgePos / edgeAmp。RecordView 只带检查项（标量），曲线这种数组进不了它；本地试跑是给人看的，
    // 把标量表整份拷过来代价可忽略（图像不拷——那些仍只在 view.pFrame 里）
    QHash<QString, QVariantList> scalars;
    // 20260918 ZJH 「单个节点运行」：这一轮**实际**只跑了哪一个节点（空 = 不是单跑）。请求里的 strOnly 可能被
    // 退化规则驳回（拓扑变了、上游没结果），调用方要按"真正发生了什么"措辞，不能照着自己发出去的请求说话
    QString                      strRanOnly;
    // 20260925 ZJH B5（阿丘 txcz.png / gdlt.png：多图算子画布上方可切图）：这一轮结果表里各节点写出的**全部图**
    // （键 = 节点.字段，如「预处理.image」「光度立体.albedo」）。只拷句柄（HALCON 引用计数，不拷像素）；执行器自己的
    // m_tablePrev 本来就持着同一批，不多占像素内存。收全部而不是只收选中节点：用户跑完再改选别的节点，不必重跑就能看。
    // **寿命契约**（见 Frame::pKeepAlive 的注释）：停用节点转发的图、预处理全关时原样输出的图，都可能就是上游那张相机池块图——
    // 界面要留着这些图，必须连同本结构的 view.pFrame 一起留（它带着 pKeepAlive），否则先 CopyImage 再存。
    // 键由各算子的 outputFields 枚举（不给 ResultTable 这个 ABI 头加方法：动它，所有算子插件都要跟着重建）。
    // 这一轮**失败**的节点（BadInput/ConfigError/Failed/Timeout/Aborted）自己的输出不收：单跑模式下表是上一轮留下来的，
    // 失败节点表里那张是上一轮的旧图，拿出来展示就是把旧结论当成新结论
    QHash<QString, HalconCpp::HImage> images;
    // 20260927 ZJH ③：这一轮经通信出口的全部调用（拦下的、真发的、没读的），按发生先后；没注入通信安排时为空。
    // 真发的审计已在工作线程上当场写过（TrialCommAccess::auditLive），这里只给界面展示
    QVector<TrialOutput> outputs;
    // 20260928 ZJH ⑤b P4（R14）：逐个检测区里每一个的图（下标 = 第几个，0 起；键 = 节点.字段）。逐个的图不写回主表（images 里没有），
    // 引擎每一个跑完回调时从隔离表收下来；只收这一个里跑成了的区内节点（同 images 的口径），只拷句柄。没跑的个是空表
    QVector<QHash<QString, HalconCpp::HImage>> instImages;
};

// 20260908 ZJH 本地执行器：持一份按拓扑键缓存的 FlowInstance——同一条流程连续试跑（比如文件夹来源一张接一张、
// 或属性面板改完参数点「应用」）不必每次重新 instantiate（形状匹配训练很贵）；拓扑（节点名+类型+连线）不变只
// applyParams 热更新，拓扑一变（加删节点、改连线）就整份重建。缓存成员只在工作线程碰（放进 LocalFlowRunnerWorker，
// moveToThread 到 m_pThread）；runSync() 是给测试/同步调用方的直通版本，直接转调 Worker 的同一份实现——
// 调用方要保证不会让它跟 start() 派出去的异步请求在同一实例上并发（类注释即契约，不额外加互斥锁）
class LocalFlowRunner : public QObject {
    Q_OBJECT
public:
    explicit LocalFlowRunner(const vision::ToolRegistry& registry, QObject* pParent = nullptr);  // 20261031 ZJH registry 是算子注册表，构造时起工作线程
    ~LocalFlowRunner() override;                 // 20260908 ZJH 等工作线程收尾：quit()+wait()，绝不能线程还活着时删工作对象

    bool busy() const;                        // 20260908 ZJH 上一次 start() 的请求还没跑完（worker 与主线程都可能读它）
    void start(const LocalRunRequest& req);      // 20260908 ZJH 忙则忽略；完成 emit finished（主线程）
    // 20260908 ZJH 同步核心：缓存实例、帧规则、run、打包、源图回填
    // 20260909 ZJH 修复轮1 I2（硬性约定，不是建议）：本函数在**调用者所在线程**同步跑 instantiate/applyParams/run——
    // instantiate 可能触发算子训练（形状匹配这类可能是秒级甚至更久），run 本身也不保证快。界面线程一律走 start()
    // （工作线程跑，完成经 finished 信号回主线程）；只有测试、脚本这类明确不介意阻塞调用线程的场景才能直接调
    // runSync。谁在 UI 线程上调 runSync，谁承担界面卡死的后果——这不是本函数文档的可选建议
    LocalRunResult runSync(const LocalRunRequest& req);

    // 20260928 ZJH HALCON 优化段 3：工作线程的 HALCON 自动并行线程预算（tsp_thread_num）。取值依据见 .cpp 构造函数里的注释
    static constexpr int kHalconThreadBudget = 2;
    // 20260928 ZJH HALCON 优化段 3：诊断口——到工作线程上读 HALCON 此刻生效的 tsp_thread_num（从没设过为 -1，读不到为 0）。
    // 阻塞到工作线程答完：工作线程正在跑流程时要等它跑完，只给诊断与用例用，别放热路径；不能在工作线程自己身上调（Qt 判死锁）
    int workerHalconThreads() const;
    // 20261111 ZJH P4 评审 I3：试跑标定缓存里此刻有几份表（诊断口，给用例；只在没有异步请求在跑时读）
    int calibCacheEntries() const;

    // 20260908 ZJH 节点名+类型、边按 from>to，各自排序后拼接、";" 分隔——只认拓扑，不含参数/画布坐标：
    // 改参数不该让缓存的 FlowInstance 作废（applyParams 热更新更便宜），改连线/增删节点必须重建
    static QString topologyKey(const vision::Flow& flow);
    // 20260908 ZJH 遍历 ImageSource 节点：source 为空（老方案缺键，缺省相机采集）或显式 "camera"，且 bHasFrame 为假
    // → 返回该节点名（需要一帧却没有）；没有这样的节点返回空串。只看 flow 节点的原始参数快照，不实例化、不碰工具，
    // 因而能在 instantiate 之前抢先给出人话错误，不必等引擎跑到一半才发现读不到帧
    static QString cameraSourceNodeWithoutFrame(const vision::Flow& flow, bool bHasFrame);
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：这次请求可以真发的节点——只运行 X = {X}；运行到 X = X 的上游 ∪ {X}；整条 = 空（不限）。
    // 按**请求**算（执行器退化之前）：只运行退化成运行到此 / 整条，多跑的节点照样只拦截
    static QSet<QString> liveScope(const vision::Flow& flow, const QString& strStopAfter, const QString& strOnly);

signals:
    void finished(const quartz::ui::LocalRunResult& result);  // 20261031 ZJH 一次试跑完成（主线程），带这一轮的结果

private:
    LocalFlowRunnerWorker* m_pWorker = nullptr;   // 20260908 ZJH moveToThread 到 m_pThread；构造时无父对象（moveToThread 的前提）
    QThread*                m_pThread = nullptr;   // 20261031 ZJH 工作线程（构造时建，析构时收尾）
    std::atomic_bool        m_bBusy{false};        // 20260908 ZJH start()/finished 之间为真；worker 线程与主线程都可能碰，故用原子量
};

}
Q_DECLARE_METATYPE(quartz::ui::LocalRunResult)  // 20261031 ZJH 让 LocalRunResult 能装进排队信号
