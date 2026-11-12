#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T7：模板制作页的离线评估与回测作业（设计 §6.2–6.3）。
//
// 评估 = 在工位现行流程的拷贝上、拿一张图跑到目标节点、取分数。拷贝里做三件事（prepareEvalFlow）：
//   ① 目标节点换上要试的参数（候选建模键 / 压低的门限 / BV 限定品种与槽 / 画卡尺框）；
//   ② 全部图像源改成相机来源——文件 / 文件夹来源根本不读传进来的帧（ImageSourceTool）；
//   ③ 其余一个字不动（上游预处理、定位照样跑，候选看到的输入图与产线同口径）。
// 执行器是专用的（不用编辑器、图集那两个，它们一跑完会把统计灌给别的面板），在回测作业自己的线程上同步跑；
// 界面线程只投请求、收信号。ITemplateEvaluator 是接口：控制器用例给假的，产线给 LocalTemplateEvaluator。
// 回测顺序：先候选跑训练图（候选在这一步训出模型、写在候选主干下）→ 线上版本跑各张样本 → 候选跑各张样本；
// 判据在 BacktestJudge（纯函数），本类只收集分数。停止在两张之间生效。
// ============================================================================
#include "BacktestJudge.h"     // BacktestInputs / BacktestSample / EvalOutcome
#include "Flow.h"              // vision::Flow
#include "LocalFlowRunner.h"   // LocalFlowRunner / RecordView

#include <HalconCpp.h>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <atomic>
#include <limits>   // 20261112 ZJH P1b：EvalInstancePick 的缺省 NaN
#include <memory>

class QThread;  // 20261031 ZJH 前置声明：头里只用到它的指针

namespace quartz::vision {
class ToolRegistry;  // 20261031 ZJH 前置声明：评估器构造时引用的算子注册表
}

namespace quartz::ui {

// 20261011 ZJH 一次评估要跑什么
struct EvalTarget {
    vision::Flow flow;            // 工位现行流程（拷贝；prepareEvalFlow 在它上面改）
    QString      strStation;      // 工位
    QString      strNode;         // 目标节点（跑到它为止）
    QString      strCalibration;  // 工位的标定文件（与产线同一份；空 = 没标定）
    // 20261111 ZJH P4：其余相机各自的标定文件、主相机名、相机数（见 LocalRunRequest 同名字段）；setStationCalibration 一次抄全
    QMap<QString, QString> mapCameraCalibrations;
    QString      strPrimaryCamera;
    int          nCameras = 0;
    void setStationCalibration(const vision::StationDef& def) {   // 20261111 ZJH P4：从工位定义抄全部相机的标定
        strCalibration = def.strCalibration; mapCameraCalibrations = def.mapCameraCalibrations;
        strPrimaryCamera = def.lstCameras.value(0); nCameras = static_cast<int>(def.lstCameras.size());
    }
    QVariantMap  overrides;       // 目标节点要换上的参数
    QString      strScoreKey = QStringLiteral("score");   // 单实例分数字段
    QString      strScoresKey;    // 多实例分数字段（空 = 没有）
    double       dThreshold = 0.5;   // 判「找到」的门限（分数 ≥ 它）
    // 20261106 ZJH 现场简化 P1b：> 0 时把目标节点的各实例（rows / cols / scores）按分数从高到低收进 EvalOutcome::vecInstances，最多这么多个
    int          nCollectInstances = 0;
    // 20261105 ZJH P6-2 几何定位（找圆 / 找矩形 / 找顶点 / Blob）：不看分数，按对位端口同一个口径判「找到」——目标节点状态 Ok、
    // x / y 有、ok 不为假、found 不为假、count > 0（键由界面按 assembly::asmLocatorOutputs 给；空 = 这种节点不出）
    bool         bLocator = false;
    QString      strXKey;         // x（列）
    QString      strYKey;         // y（行）
    QString      strAngleKey;     // 角度（空 = 不出角度）
    bool         bNegateAngle = false;   // 角度取反（HALCON 逆时针为正 → 对位库正向）
    QString      strFoundKey;     // 找到标志（匹配类）
    QString      strCountKey;     // 个数（Blob）
};

// 20261112 ZJH P1b I1：评估器从节点的多实例结果列里认「分数最高的那个实例」并取它的位置与角度（纯函数，单测直接测）。
// 规则：分数列里转得出有限数的才参与比（穴位模式空穴的无效值、NaN 都不算；同分取靠前的）；认出来之后 rows / cols / angles 三列在这个下标上都可用
//（下标没越界、格子有效、是有限数）才一起取（bPose），只有一两列可用就都不取（不让位置与角度又来自不同的件）；
// dMaxAbsAngleDeg = 角度列里「分数有效且不低于 dMinScore（判定门限）」的实例的最大 |角|（自动角度范围用，穴位 / 多实例时件有正有反，范围必须盖住全部真件；
// 回测时查找门限被压低，门限以下的弱匹配——近对称 Mark 上常是翻转 180° 的假匹配——不统计，免得自动范围被撑成 ±180°；没有可统计的 = NaN）
// 20261112 ZJH P1c R3：调用方传判定门限（节点的 dThreshold），不传压低后的查找门限
struct EvalInstancePick {
    qsizetype nBest = -1;       // 分数最高那个实例的下标（-1 = 分数列里没有可比的）
    double    dScore = std::numeric_limits<double>::quiet_NaN();   // 它的分数（nBest < 0 时 NaN）
    // 20261112 ZJH 遗留修 4：显示用的那一件 = 产线下游取的那一件。结果列的次序就是产线的次序（按分数 / 行 / 列排过，穴位模式按穴号），
    // 产线取排第一的；评估时查找门限被压低，列里混着门限以下的弱匹配，所以取「列里第一个分数有效且不低于 dMinScore 的」。
    // 一个过门限的都没有：退回最高分那件（照旧报没找到时的最高分）。按分数排序的节点上它就是最高分那件，与原来一样
    qsizetype nShown = -1;      // 显示用那一件的下标（-1 = 分数列里没有可比的）
    double    dShownScore = std::numeric_limits<double>::quiet_NaN();   // 它的分数（nShown < 0 时 NaN）
    bool      bPose = false;    // 位置与角度三列在 nShown 上都可用（20261112 ZJH 遗留修 4：原来看 nBest）
    double    dRow = 0.0;       // bPose 时：行
    double    dCol = 0.0;       // bPose 时：列
    double    dAngleDeg = 0.0;  // bPose 时：角度（度）
    double    dMaxAbsAngleDeg = std::numeric_limits<double>::quiet_NaN();   // 所有有效实例里最大的 |角|（度）
};
EvalInstancePick pickEvalInstance(const QVariantList& lstScores, const QVariantList& lstRows, const QVariantList& lstCols, const QVariantList& lstAngles, double dMinScore);

// 20261011 ZJH 流程拷贝：目标节点换参、全部图像源改相机来源
vision::Flow prepareEvalFlow(const vision::Flow& flow, const QString& strNode, const QVariantMap& overrides);

// 20261011 ZJH 评估器接口（在调用线程上同步跑）
class ITemplateEvaluator {
public:
    virtual ~ITemplateEvaluator() = default;  // 20261031 ZJH 虚析构：作业经基类指针删掉具体评估器
    // 20261031 ZJH 拿一张图按目标跑一次评估，返回是否跑成、分数与是否找到
    virtual EvalOutcome evaluate(const EvalTarget& target, const HalconCpp::HImage& hoImage) = 0;
};

// 20261011 ZJH 产线用的评估器：自带一个本地执行器，runSync 在调用线程（回测作业的线程）上跑；第一次跑时给这条线程设 HALCON 线程预算
class LocalTemplateEvaluator : public ITemplateEvaluator {
public:
    explicit LocalTemplateEvaluator(const vision::ToolRegistry& registry);  // 20261031 ZJH 注册表交给自带的执行器，用来实例化算子
    // 20261031 ZJH 在流程拷贝上跑到目标节点，取分数、角度、个数与耗时
    EvalOutcome evaluate(const EvalTarget& target, const HalconCpp::HImage& hoImage) override;

private:
    LocalFlowRunner m_runner;   // 专用执行器（实例按拓扑缓存，换参只 applyParams）
    const vision::ToolRegistry& m_registry;   // 20261110 ZJH 查目标节点的规格里有没有「输出幅值曲线」开关
};

// 20261011 ZJH 一次回测的输入
struct BacktestRequest {
    bool               bHasOnline = false;   // 有没有线上版本（没有 = 首次训练，不跑线上那一批）
    EvalTarget         online;               // 线上版本（工位现行参数）
    EvalTarget         candidate;            // 候选
    HalconCpp::HImage  hoTrain;              // 训练图
    QString            strTrainLabel;        // 训练图来源（给人看）
    QStringList        lstSamples;           // 样本图（绝对路径，新到旧）
    QVariantMap        roi;                  // 候选模型框（解释失败原因用）
    bool               bHasMask = false;     // 候选有没有掩模
    HalconCpp::HRegion hoMask;               // 候选掩模
    QString            strWhat;              // 找的是什么（「Mark」「工件」）
    QString            strSampleNote;        // 20261011 ZJH Q2c 评审 F13：样本的来历（交给判据写进说明）
};

class TemplateBacktestWorker;   // 作业线程上的干活对象（cpp 里定义）

// 20261011 ZJH 回测作业：一条自己的线程，串行跑评估与回测；界面线程只调 start* / stop，结果经信号回到界面线程
class TemplateBacktestJob : public QObject {
    Q_OBJECT
public:
    // 20261031 ZJH 构造：接管评估器，起作业线程并把干活对象挪过去
    explicit TemplateBacktestJob(std::unique_ptr<ITemplateEvaluator> pEvaluator, QObject* pParent = nullptr);
    ~TemplateBacktestJob() override;   // 20261011 ZJH 先停、再等线程收尾（绝不在线程还活着时删干活对象）

    bool busy() const { return m_bBusy.load(); }   // 20261011 ZJH 有活在跑
    bool startBacktest(const BacktestRequest& req);   // 20261011 ZJH 忙则拒（假）
    bool startEval(const EvalTarget& target, const HalconCpp::HImage& hoImage, int nToken);   // 20261011 ZJH 单张评估；nToken 原样带回（界面认是不是最新那次）
    void stop();   // 20261011 ZJH 请求停止（两张之间生效；回测结果标 bStopped）

signals:
    void progress(int nDone, int nTotal);                                       // 回测进度（界面线程收）
    void backtestFinished(const quartz::ui::BacktestInputs& inputs);            // 回测跑完（含被停止）——判据由调用方跑 judgeBacktest
    void evalFinished(int nToken, const quartz::ui::EvalOutcome& outcome);       // 单张评估跑完

private:
    QThread*                m_pThread = nullptr;   // 作业线程
    TemplateBacktestWorker* m_pWorker = nullptr;   // 干活对象（moveToThread 到 m_pThread）
    std::atomic_bool        m_bBusy{false};        // 有活在跑
    std::shared_ptr<std::atomic_bool> m_pStop;     // 停止标志（干活对象共用）
};

}   // namespace quartz::ui
