#pragma once
// ============================================================================
// 20261012 ZJH Q6-T6 精度体检作业（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §0.5、§4）。
//
// 20261012 ZJH 两层：
//   · PrecisionRunner：一步在一个对象上怎么测。纯 C++、阻塞、只经钩子碰外界——作业线程上跑；用例里直接同步跑（假钩子 + 假平台）。
//   · PrecisionCheckJob：在自己的一条线程上按任务表一条条跑，每条结果回界面线程；可中止（两条之间、每一拍之间看中止标志）。
//
// 20261012 ZJH 钩子由组合根注入（main.cpp）：取帧、诊断运行、拍 Mark（装配：经位置端口诊断拍照并换算平台坐标）、借 / 还中枢、读轴位、走平台、
// 标定残差、板标定、金样目录、适用性。设备类钩子在作业线程上调，实现自己保证线程安全；读方案的三个（fnContext / fnResidualKeys /
// fnGoldenDir）由页面控制器在界面线程上先算好、换成查表再交给作业（20261012 ZJH 评审 B-M13）。哪个没注入，用到它的那一步就「没测成」。
// 20261012 ZJH 评审 A-I1：钩子里抛的异常在作业里兜住、记成「没测成」，走位步照样回起点、还中枢——不许漏出作业线程。
//
// 20261012 ZJH 走位三步（4 / 7 / 8）的固定套路：先借中枢（借不到 = 没测成，原因照中枢的话）→ 记起始轴位 → 走、等、拍 → **无论成败**走回起始轴位 → 还中枢。
// 平台坐标的约定与运行换算同一条（P = B − s⊙(a − Q) + H(u − m)：相对**标定认为的**旋转中心、扣掉当前轴位），由此：
//   · 第 4 步：同一轴位拍两张，P 之差就是物理跳变；
//   · 第 7 步：绕真中心转 θ（带 XY 跟随让 Mark 留在视野里），c = (I − R)⁻¹(Pθ − R·P0) 就是真中心相对标定中心的偏移，|c| 即偏心；
//   · 第 8 步：命令平移 c 时 P 变化 = 实走 − 命令，所以「实测位移 = 命令 + ΔP」，再按去程 / 回程拟合线性度与死区。
// 线程：PrecisionCheckJob 的构造、start、abort、析构与三个回调都在界面线程；钩子在作业线程
// ============================================================================
#include "AlignTypes.h"       // 20261012 ZJH align::Axis3（装配的虚拟 XYD 轴位）
#include "CalibTable.h"       // 20261012 ZJH vision::CalibPlateData（第 5 步的板标定）
#include "PrecisionCheck.h"   // 20261012 ZJH vision::precision::PrecisionStep / Result / Thresholds / Context

#include <HalconCpp.h>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <atomic>
#include <functional>
#include <limits>
#include <thread>

namespace quartz::ui {

// 20261012 ZJH 体检对象：一个检测工位，或装配工位名下的一个拍照位置
struct PrecisionTarget {
    QString strStation;       // 20261012 ZJH 检测工位名；装配时是装配工位名（借中枢、走平台按它）
    int nPosition = -1;       // 20261012 ZJH 装配的位置号（0 起）；-1 = 检测工位本身
    QString strPosStation;    // 20261012 ZJH 装配位置对应的位置工位（取帧、诊断运行、金样都按它）；检测时空
    QString strLabel;         // 20261012 ZJH 显示名（报告「对象」一列）
    bool isAssembly() const { return nPosition >= 0; }                                      // 20261012 ZJH 是装配的一个位置
    QString imageStation() const { return isAssembly() ? strPosStation : strStation; }      // 20261012 ZJH 拍图的那个工位
};

// 20261012 ZJH 装配位置诊断拍一次 Mark 的结果
struct PrecisionMarkShot {
    double dPxX = 0.0;        // 20261012 ZJH 像素 x（列）
    double dPxY = 0.0;        // 20261012 ZJH 像素 y（行）
    bool bPlat = false;       // 20261012 ZJH 平台坐标算出来了（这个位置有标定）
    double dPlatX = 0.0;      // 20261012 ZJH 平台坐标 X（mm；运行同一换算，见文件头）
    double dPlatY = 0.0;      // 20261012 ZJH 平台坐标 Y（mm）
    // 20261012 ZJH Q6 评审（A 线范围外第 2 条）：平台坐标为什么没算出来（没标定 / 读轴位失败）；bPlat 真时空。
    // 读轴位失败不再让这一拍失败——第 2 步只要像素，偶发读轴失败不该让整步白跑
    QString strPlatWhy;
};

// 20261012 ZJH 上次标定的残差（第 6 步）
struct PrecisionCalibResidual {
    double dMaxUm = 0.0;                                             // 20261012 ZJH 最大残差（µm）
    double dRmsUm = std::numeric_limits<double>::quiet_NaN();        // 20261012 ZJH 均方根（µm；Q1 旧装配标定没存 = NaN）
    int nPoints = 0;                                                 // 20261012 ZJH 点数（0 = 不知道）
    QString strSource;                                               // 20261012 ZJH 出处一句话（「九点标定 · 相机1/对象 · 2026-10-11 15:20」……）
};

// 20261012 ZJH Q9b-T5 一个位置的视野（第 6 步按视野取走位步长）
struct PrecisionFov {
    int nImageW = 0;          // 20261012 ZJH 图宽（px）
    int nImageH = 0;          // 20261012 ZJH 图高（px）
    double dMmPerPx = 0.0;    // 20261012 ZJH 分辨率（mm / px，按标定 H 的面积比开方）
};

// 20261012 ZJH 钩子（组合根注入；作业线程上调）
struct PrecisionHooks {
    // 20261012 ZJH 适用性用的工位情况（空 = 不判适用性，照跑）
    std::function<vision::precision::PrecisionContext(const PrecisionTarget& t)> fnContext;
    // 20261012 ZJH 只取帧一张（不跑流程、不发布）：成功写 *pImage
    std::function<bool(const QString& strStation, HalconCpp::HImage* pImage, QString* pErr)> fnGrab;
    // 20261012 ZJH 诊断运行一次（不发布、不注入通信），回传 lstNodes 这些节点的标量（键「节点.字段」）
    std::function<bool(const QString& strStation, const QStringList& lstNodes, QVariantMap* pScalars, QString* pErr)> fnDiagRun;
    // 20261012 ZJH Q6 评审 A-I3 / B-I4：装配：经位置端口诊断拍一次这个位置（带当前品种、按角色的拍照阶段，同生产拍照口径），
    // 回传 lstNodes 这些节点的标量（键「节点.字段」）。第 3 步对装配对象用它——直接诊断运行位置工位会丢掉品种与阶段，Mark 用错模板、卡槽工具被阶段门挡掉
    std::function<bool(const PrecisionTarget& t, const QStringList& lstNodes, QVariantMap* pScalars, QString* pErr)> fnSnapDiagRun;
    // 20261012 ZJH 第 3 步要读的残差键（「节点.rms」）：按工位流程里的拟合直线 / 找圆给（20261012 ZJH 评审 A-I2：卡尺阵列的 stdDev 是几何离散不是边点抖动，不读）
    std::function<QStringList(const QString& strStation)> fnResidualKeys;
    // 20261012 ZJH 装配：诊断拍一次这个位置的 Mark（不发布、不占中枢）
    std::function<bool(const PrecisionTarget& t, PrecisionMarkShot* pShot, QString* pErr)> fnSnapMark;
    // 20261012 ZJH 装配：借中枢（借出期间 PLC / 手动动作一律回忙）；借不到返回假并说是谁占着
    std::function<bool(const QString& strAsm, QString* pErr)> fnBorrow;
    // 20261012 ZJH 装配：还中枢
    std::function<void(const QString& strAsm)> fnGiveBack;
    // 20261012 ZJH 装配：读当前轴位
    std::function<bool(const QString& strAsm, align::Axis3* pAxis, QString* pErr)> fnCurrentAxis;
    // 20261012 ZJH 装配：走到「起始轴位 + 平台坐标系里的增量」并阻塞到位（mm、mm、度；角度 x→y 为正，同 align::Pose）；增量全 0 = 回起点
    std::function<bool(const QString& strAsm, const align::Axis3& axisStart, double dDxMm, double dDyMm, double dDDeg, QString* pErr)>
        fnMovePlatform;
    // 20261012 ZJH Q6 评审 B-S2 / A-M13：装配：这一下能不能走（单次移动防撞限位、物理平台转得到），不动平台；走不了返回假并说明。
    // 走位三步在动第一下之前把要去的几处都核一遍，一处走不了一步都不走（空 = 不预检；走位钩子自己仍会拒超限的那一下）
    std::function<bool(const QString& strAsm, const align::Axis3& axisStart, double dDxMm, double dDyMm, double dDDeg, QString* pErr)>
        fnCheckMove;
    // 20261012 ZJH 第 6 步：上次标定的残差
    std::function<bool(const PrecisionTarget& t, PrecisionCalibResidual* pOut, QString* pErr)> fnCalibResidual;
    // 20261012 ZJH Q9b-T5 第 6 步走位步长自动时用：这个位置的视野（图幅 × 分辨率）；取不到返回假
    std::function<bool(const PrecisionTarget& t, PrecisionFov* pOut, QString* pErr)> fnFieldOfView;
    // 20261012 ZJH Q9b-T5 「标定走位」节点的 X / Y 步长（mm）：第 6 步自动步长的封顶值与视野取不到时的退路（× 3，Q9b-R13）；取不到返回假
    std::function<bool(const QString& strAsm, double* pdStepX, double* pdStepY)> fnCalibStep;
    // 20261012 ZJH 第 5 步：检测工位的板标定
    std::function<bool(const QString& strStation, vision::CalibPlateData* pPlate, QString* pErr)> fnPlateCalib;
    // 20261012 ZJH 第 1 步：金样目录（空串 = 不知道放哪）
    std::function<QString(const QString& strStation)> fnGoldenDir;
    // 20261012 ZJH 等待（第 4 步停稳）：空 = 真睡（每 ≤20 ms 看一次中止）；用例注入假的
    std::function<void(int nMs, const std::atomic_bool& bAbort)> fnSleep;
};

// 20261012 ZJH 各步的参数（体检页右边那一栏）
struct PrecisionParams {
    int nRepeat = 50;                              // 20261012 ZJH 2：诊断运行 / 拍照次数
    QString strFeatureNode;                        // 20261012 ZJH 2（检测工位）：取坐标的特征节点
    QString strFieldX = QStringLiteral("x");       // 20261012 ZJH 2（检测工位）：x 字段
    QString strFieldY = QStringLiteral("y");       // 20261012 ZJH 2（检测工位）：y 字段
    QString strPlateDescr;                         // 20261012 ZJH 5：板描述文件（空 = 按标定记下的文件名找：内置的 22 个走 ${APPDIR}/calib，20261108 ZJH T3）
    double dSettleAwayMm = 1.0;                    // 20261012 ZJH 4：先沿 X 走开多远再回来（mm），回来那一下就是「到位即拍」
    int nSettleMs = 500;                           // 20261012 ZJH 4：到位即拍之后等多久再拍第二张（ms）
    double dTurnDeg = 3.0;                         // 20261012 ZJH 7：转角（度，钳到 0.1–10）
    int nShotsPerAngle = 3;                        // 20261012 ZJH 7：每个角度拍几次取平均
    double dStepUm = 20.0;                         // 20261012 ZJH 8：步长（µm）
    int nSteps = 5;                                // 20261012 ZJH 8：去几步（回同样几步）
    double dHandEyeStepMm = 0.0;                   // 20261012 ZJH Q9b-T5 6：九宫格步长（mm；0 = 自动：视野短边 1/4，按 Mark 离图边的余量收小，再按标定走位步长 × 3 封顶）
    int nHandEyeShots = 3;                         // 20261012 ZJH Q9b-T5 6：每点拍几次取平均（钳到 1–20）
};

// 20261012 ZJH 板描述文件的缺省猜法：标定只记了文件名，按 ${HALCONROOT}/calib/<文件名> 找。
// 20261108 ZJH T3：文件名是内置那 22 个之一时交回内置的 ${APPDIR}/calib/<文件名>（软件自带，现场不必装 HALCON 安装目录）
// 记的不是 .descr / .cpd（编码棋盘格记的是一句描述）返回空
QString guessPlateDescr(const vision::CalibPlateData& plate);

// 20261012 ZJH 第 9 步手工录入的结果：测值与阈值比出通过 / 超差，说明里写「手工录入」与现场备注
vision::precision::PrecisionResult precisionManualResult(const PrecisionTarget& t, double dJumpUm, const QString& strNote,
                                                        const vision::precision::PrecisionThresholds& thr);

// 20261012 ZJH 一步在一个对象上怎么测（阻塞；中止标志在每一拍之间看）
class PrecisionRunner {
public:
    PrecisionRunner(PrecisionHooks hooks, const vision::precision::PrecisionThresholds& thr);  // 20261031 ZJH 构造：hooks 是注入的钩子，thr 是判通过的阈值
    // 20261012 ZJH 跑一步：不适用 → NotApplicable（不碰任何钩子）；缺钩子 / 拍不成 / 中止 → Error；测出来 → Pass / Fail
    vision::precision::PrecisionResult run(vision::precision::PrecisionStep eStep, const PrecisionTarget& t, const PrecisionParams& p,
                                           const std::atomic_bool& bAbort);

private:
    using Result = vision::precision::PrecisionResult;  // 20261031 ZJH 结果类型的简写
    bool stepOds(const PrecisionTarget& t, Result* pR);  // 20261031 ZJH 第 1 步：对金样的光学成像一致性
    // 20261031 ZJH 第 2 步：静止时连拍或连跑，算特征坐标的 3σ
    bool stepRepeat(const PrecisionTarget& t, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    bool stepFeatureFit(const PrecisionTarget& t, Result* pR);  // 20261031 ZJH 第 3 步：读拟合直线、找圆的拟合残差
    bool stepIntrinsics(const PrecisionTarget& t, const PrecisionParams& p, Result* pR);  // 20261031 ZJH 第 5 步：按已有内参回算板图的重投影误差
    bool stepHandEye(const PrecisionTarget& t, Result* pR);     // 20261031 ZJH 第 6 步（不能走位时）：读上次标定的残差
    // 20261012 ZJH 走位三步：在借到中枢、记下起始轴位之后调；返回后由 runMotion 负责回起点、还中枢
    bool stepSettle(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    // 20261031 ZJH 第 7 步：正反各转一角，解出真旋转中心相对标定中心的偏心
    bool stepRotation(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    // 20261031 ZJH 第 8 步：沿 X、Y 小步长去回，拟合线性误差与死区
    bool stepLinearity(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    // 20261012 ZJH Q9b-T5 第 6 步走位反向验证（runMotion 里调）
    bool stepHandEyeVerify(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    // 20261012 ZJH Q9b-T5 第 6 步的走位步长（mm）：参数给了用参数；否则按视野与 Mark 起点像素自动取、再按标定走位步长 × 3 封顶（Q9b-R13）；
    // 视野取不到退回标定走位步长 × 3。*pstrHow 说怎么取的
    bool handEyeStep(const PrecisionTarget& t, const PrecisionParams& p, double dPxX, double dPxY, double* pdStep, QString* pstrHow, QString* pErr);
    // 20261031 ZJH 走位步的固定套路：借中枢、记起始轴位、调对应的步，无论成败回起点再还中枢
    bool runMotion(vision::precision::PrecisionStep eStep, const PrecisionTarget& t, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR);
    // 20261012 ZJH 评审 B-S2 / A-M13：走位前预检（vecMoves 是相对起始轴位的平台增量）。一处走不了返回假、*pErr 是钩子的原因；没注入 fnCheckMove 照过
    bool checkMoves(const PrecisionTarget& t, const align::Axis3& axisStart, const QVector<align::Pose>& vecMoves, QString* pErr);
    // 20261012 ZJH 走一下（数着：这一步一下都没发出去——比如预检就拒了——收尾时不用回起点）
    bool movePlatform(const PrecisionTarget& t, const align::Axis3& axisStart, double dDxMm, double dDyMm, double dDDeg, QString* pErr);
    // 20261012 ZJH 拍 n 次取平均的平台坐标（要平台坐标；任一张失败 / 中止返回假）
    bool snapPlatAverage(const PrecisionTarget& t, int nShots, const std::atomic_bool& bAbort, double* pdX, double* pdY, double* pdSpread, QString* pErr,
                         double* pdPxX = nullptr, double* pdPxY = nullptr);   // 20261012 ZJH Q9b-T5 顺带交回平均像素
    void sleepMs(int nMs, const std::atomic_bool& bAbort);                    // 20261031 ZJH 等待：有注入的就用它，否则真睡并看中止

    PrecisionHooks m_hooks;                                   // 20261012 ZJH 钩子
    int m_nMovesIssued = 0;                                   // 20261012 ZJH 这一步发出去的走位次数（runMotion 开头清零；0 = 不用回起点）
    vision::precision::PrecisionThresholds m_thr;             // 20261012 ZJH 阈值
};

// 20261012 ZJH 一条任务：哪一步、对谁、用什么参数
struct PrecisionTask {
    vision::precision::PrecisionStep eStep = vision::precision::PrecisionStep::Ods;  // 20261031 ZJH 哪一步
    PrecisionTarget target;  // 20261031 ZJH 对谁测
    PrecisionParams params;  // 20261031 ZJH 这一步的参数
};

// 20261012 ZJH 体检作业：自己一条线程按任务表跑，结果逐条回界面线程
class PrecisionCheckJob : public QObject {
public:
    using ResultFn = std::function<void(int nIndex, const vision::precision::PrecisionResult& r)>;   // 20261012 ZJH 一条测完（界面线程）
    using ProgressFn = std::function<void(int nIndex)>;                                               // 20261012 ZJH 开始测第几条（界面线程）
    using DoneFn = std::function<void(bool bAborted)>;                                                // 20261012 ZJH 全部完（界面线程）
    explicit PrecisionCheckJob(QObject* pParent = nullptr);  // 20261031 ZJH 构造：不起线程，start 才起
    ~PrecisionCheckJob() override;   // 20261012 ZJH 中止并等作业线程收尾（排队中的回调随对象一起作废）
    bool busy() const { return m_bBusy.load(); }   // 20261012 ZJH 有一次在跑
    // 20261012 ZJH 发起一次：已在跑 / 任务表空 → 假并说原因。真 = 已开跑（回调一定在之后的事件循环里调，不会在本函数里同步调）。
    // 中止后没跑到的任务各回一条「没测（已中止）」，fnDone(true)
    bool start(const PrecisionHooks& hooks, const vision::precision::PrecisionThresholds& thr, const QVector<PrecisionTask>& vecTasks,
               ResultFn fnResult, ProgressFn fnProgress, DoneFn fnDone, QString* pErr);
    void abort() { m_bAbort.store(true); }   // 20261012 ZJH 请求中止（当前这一拍做完就停；走位步照样回起点、还中枢）
    void waitIdle() { joinThread(); }        // 20261012 ZJH 等作业线程退出（先 abort 才不会久等）；之后排队的回调照常在界面线程跑

    // 20261012 ZJH Q6-T7 在作业线程上做一件别的事（设为金样：取帧、量指标、存盘）。fnWork 在作业线程跑，*pbOk 写成没成，
    // 返回一句话；fnDone 在界面线程拿到这两样。与 start 互斥（busy 时拒）
    using WorkFn = std::function<QString(const std::atomic_bool& bAbort, bool* pbOk)>;
    using WorkDoneFn = std::function<void(bool bOk, const QString& strMsg)>;  // 20261031 ZJH 另一件事做完的回调（界面线程）
    bool startWork(WorkFn fnWork, WorkDoneFn fnDone, QString* pErr);          // 20261031 ZJH 发起另一件事：在跑或没活就拒绝并说原因

private:
    void joinThread();   // 20261012 ZJH 等上一次的线程收尾

    std::thread m_thread;               // 20261012 ZJH 作业线程
    std::atomic_bool m_bAbort{false};   // 20261012 ZJH 中止标志
    std::atomic_bool m_bBusy{false};    // 20261012 ZJH 在跑
    ResultFn m_fnResult;                // 20261012 ZJH 这一次的回调（界面线程用）
    ProgressFn m_fnProgress;            // 20261031 ZJH 开始测第几条的回调（界面线程用）
    DoneFn m_fnDone;                    // 20261031 ZJH 全部完的回调（界面线程用）
};

}   // 20261012 ZJH namespace quartz::ui
