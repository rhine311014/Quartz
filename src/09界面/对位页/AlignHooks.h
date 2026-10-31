#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位界面（AlignWindow / 运行画面对位面板）与组合根之间的钩子和界面层数据。
//
// 分层（TestSourceRules）：本头只用 Qt 值类型、界面层自己定义的 POD，以及 01 视觉内核里的对位配置类型
// （AlignDataStore、BvImportReport——09 可以包含 01 的头）；**不包含对位引擎的任何头**（引擎在另一分支并行开发，
// 组合根 P1-6b 把引擎状态翻成这里的 AlignStationStatus）。
//
// 钩子由组合根（P1-6b，main.cpp）注入。任何一个为空，界面对应的功能按「做不了」如实提示，不崩（同 DeviceHooks）。
// 线程：全部钩子只在界面线程上调。
// ============================================================================
#include <QDateTime>   // 最近指令的时间
#include <QPointF>     // 20261007 ZJH P2-5b 示教偏移（Mark 坐标系 mm）
#include <QString>     // 名字与说明
#include <QStringList>  // 工位名表、告警表
#include <QVector>     // 状态表
#include <functional>  // std::function：钩子

#include "BvImportReport.h"   // quartz::align::BvImportReport：导入报告（导入了什么 / 缺省 / 不支持）

namespace quartz::vision {
class Solution;   // 20261005 ZJH 方案（取 / 改 align 段）：只用指针，不必包含整个头
}
namespace quartz::align {
class AlignDataStore;   // 20261005 ZJH 一个 BV 工位的运行数据（品种表 / 标定 / SearchData）：只用指针
}

namespace quartz::ui {

// 20261005 ZJH 界面上一格文字的语气（取主题令牌里的文字色：Ok → colorOkText、Ng → colorNgText、Warn → colorWarnText、Dim → colorTextDim）
enum class AlignTone {
    Normal,   // 20261005 ZJH 普通（跟主题正文色）
    Ok,       // 20261005 ZJH 成功 / 判定 OK
    Ng,       // 20261005 ZJH 失败 / 判定 NG / 非法值
    Warn,     // 20261005 ZJH 要人留意（P1 不支持、引用对不上、重装没接上…）
    Dim,      // 20261005 ZJH 次要（未标定、还没有数据）
};

// 20261005 ZJH 对位工位与 PLC 的连接状态（界面层自己的枚举；P1-6b 由引擎 / 通道状态映射过来）
enum class AlignLinkState {
    Unknown,      // 20261005 ZJH 不知道（引擎没起、钩子没给）
    Online,       // 20261005 ZJH 在线（最近一次读写成功）
    Connecting,   // 20261005 ZJH 正在连 / 退避重连（不是失败：正确处置是等）
    Offline,      // 20261005 ZJH 断开（重连也连不上）
};

// 20261005 ZJH 三个量的一组（X / Y / D：mm / mm / 度；平台位的 D 在直线驱动时是 mm 行程）
struct AlignAxisTriple {
    double dX = 0.0;   // 20261005 ZJH X
    double dY = 0.0;   // 20261005 ZJH Y
    double dD = 0.0;   // 20261005 ZJH D
};

// 20261005 ZJH 一个 BV 工位此刻的运行状态（运行页的表格与运行画面的对位面板都显示它；组合根经 fnStatus 给）
struct AlignStationStatus {
    QString strWorkstation;                        // 20261005 ZJH BV 工位名（AlignWorkstationConfig::strName，如 WS0）
    QString strDisplayName;                        // 20261005 ZJH 显示名（如「预对位」；空 = 只显示工位名）
    bool bEngineRunning = false;                   // 20261005 ZJH 这个工位的对位引擎在不在跑
    AlignLinkState eLink = AlignLinkState::Unknown;   // 20261005 ZJH PLC 通信状态
    QString strLinkText;                           // 20261005 ZJH 通信细节（通道名、最近一次通信错误；可空）
    int nProduct = -1;                             // 20261005 ZJH 当前品种下标（0 起；−1 = 不知道）
    QString strLastCommand;                        // 20261005 ZJH 最近一条指令码（如 FACO；空 = 开机后还没收到）
    QDateTime dtLastCommand;                       // 20261005 ZJH 最近一条指令的完成时间（无效 = 没有）
    double dElapsedMs = -1.0;                      // 20261005 ZJH 最近一条指令耗时（ms；负 = 不知道）
    bool bHasResult = false;                       // 20261005 ZJH 最近一条指令有没有回复结果码（未知指令、设计内不回复时为假）
    int nResultCode = 0;                           // 20261005 ZJH 回给 PLC 的结果码
    bool bResultOk = false;                        // 20261005 ZJH 结果码是不是成功（OK / Retry 由引擎判）
    QString strError;                              // 20261005 ZJH 内部错误描述（S-HSK-11：只进状态与日志，PLC 只拿到成功 / 失败）
    QStringList lstConfigWarnings;                 // 20261007 ZJH P2 收口 M3：装配期对这个工位的告警（BV 粗定位节点辅助点不足：该位置拍照会回失败 3003）
    bool bHasOutputs = false;                      // 20261005 ZJH 最近一次对位有没有算出偏差（P / C / O / A）
    AlignAxisTriple product;                       // 20261005 ZJH P：产品偏差
    AlignAxisTriple platformDisplay;               // 20261005 ZJH C：平台偏差（显示版）
    AlignAxisTriple platformMotion;                // 20261005 ZJH O：平台运动量（发 PLC 的那份）
    AlignAxisTriple axisAbsolute;                  // 20261005 ZJH A：绝对目标轴位（MMVA）
    int nRound = 0;                                // 20261005 ZJH 对位轮次（本轮第几次；0 = 还没对位）
    bool bHasPlatformPos = false;                  // 20261005 ZJH 有没有视觉当前平台位
    AlignAxisTriple platformPos;                   // 20261005 ZJH 视觉当前平台位（最近一次读到的轴位）
};

// 20261005 ZJH 一次 BV 配置导入的结果（组合根的导入钩子填；失败时报告也要有，界面据此列出全部原因）
struct AlignImportOutcome {
    bool bOk = false;                     // 20261005 ZJH 导入成功没有（失败 = 方案与运行数据一个字都没动）
    QString strError;                     // 20261005 ZJH 失败原因摘要（成功时空）
    quartz::align::BvImportReport report;  // 20261005 ZJH 导入报告：导入了什么 / 补了什么缺省 / 假缺省 / P1 不执行 / 不支持 / 告警
    QStringList lstWorkstations;          // 20261005 ZJH 导入的 BV 工位名
    QStringList lstReplaced;              // 20261005 ZJH 被替换掉的现有工位数据目录（工位名）
    QStringList lstCreated;               // 20261005 ZJH 新建的工位数据目录（工位名）
    QString strBackupDir;                 // 20261005 ZJH 被替换的旧数据搬去的备份目录（空 = 没有旧数据被替换）
    QStringList lstWarnings;              // 20261005 ZJH 非致命问题（模板重训失败、回滚了上次中断的导入…）
    QStringList lstStations;              // 20261006 ZJH P1-5b 生成的位置工位名（「WS0-位置1」…，组合根 importBvAlign 填）
    int nTemplates = 0;                   // 20261006 ZJH 评审 m7：装进定位节点的模板份数（组合根填；界面模型记审计时带上，组合根不另记）
};

// ---------------------------------------------------------------------------
// 20261007 ZJH P2-5b 手动选点（S-HSK-12、04 §4.6、UI-36、QU-10）：组合根的 ManualPickBroker 把引擎的 ManualPickRequest 翻成下面这份
//（界面层不包含引擎头），交给运行画面在该位置的图上就地点选；界面的回答经 AlignManualPickAnswer 交回，组合根换算成定位节点坐标系再给引擎
// ---------------------------------------------------------------------------
struct AlignManualPickPrompt {
    quint64 nId = 0;            // 20261007 ZJH 界面侧请求号（全进程唯一；回答与撤销都按它对号）
    QString strWorkstation;     // 20261007 ZJH BV 工位名（提示条标题）
    int nMarkType = 0;          // 20261007 ZJH 0 目标 / 1 对象（BV WM_OBJ_TAR_MANUAL_SELECT_MARK 的 wParam）
    int nPosition = -1;         // 20261007 ZJH BV 位置号（0 起）
    QString strStation;         // 20261007 ZJH 这个位置的 Quartz 工位（取它那一格的画面当底图）
    QString strNode;            // 20261007 ZJH 定位节点（提示条点名）
    int nProduct = -1;          // 20261007 ZJH 当前品种（0 起）
    qint64 nFrameTsUs = 0;      // 20261007 ZJH 定位失败那一帧的采集时刻（界面据此核对底图是不是这一帧）
    int nImageWidth = 0;        // 20261007 ZJH 定位节点坐标系的图幅（取图变换之后，R-119）
    int nImageHeight = 0;       // 20261007 ZJH 同上
    int nTimeoutMs = 0;         // 20261007 ZJH 引擎等多久（倒计时；到点引擎会撤销）
};
// 20261007 ZJH P2-5b 界面对一次手动选点的回答
struct AlignManualPickAnswer {
    quint64 nId = 0;            // 20261007 ZJH 回答哪一次（AlignManualPickPrompt::nId）
    bool bPicked = false;       // 20261007 ZJH 真 = 点好并确认；假 = 放弃（超时到期也按放弃）
    double dX = 0.0;            // 20261007 ZJH 点在画面那一帧上的列（相机原图像素；组合根按定位节点的取图变换换算，R-119）
    double dY = 0.0;            // 20261007 ZJH 行
    int nFrameWidth = 0;        // 20261007 ZJH 画面那一帧的宽（原图图幅，换算用）
    int nFrameHeight = 0;       // 20261007 ZJH 高
    // 20261007 ZJH P2-5b 评审 M1：点的是哪一帧（画面那一帧的采集时刻）。组合根核对它等于请求的 nFrameTsUs（请求不知道帧时刻 = 0 时不核）——
    // 不等 = 点在别的帧上（比如上一件的图），按没选成处理，绝不按成功回 PLC
    qint64 nFrameTsUs = 0;
};

// ---------------------------------------------------------------------------
// 20261007 ZJH P2-5b 虚拟对象示教（08 §4.4.2、UI-34）：对位窗口「虚拟对象」页 ↔ 组合根 ↔ AlignEngine::postVirtualTeach。界面层自己的 POD
// ---------------------------------------------------------------------------
enum class AlignTeachStep {
    SnapObject,      // 20261007 ZJH 搜对象位置 k（BV SingleCameraAlignerObjectSearchExFOBJ）
    SnapVirtual,     // 20261007 ZJH 搜虚拟对象位置 k（BV FVOJ）
    Compute,         // 20261007 ZJH 按两张结果槽求偏移（在线搜索模式）
    ComputeManual,   // 20261007 ZJH 手输偏移求（手动输入模式，只不分离 2 位置）
    Save,            // 20261007 ZJH 存偏移（按扩展号写进品种并落盘）
};
struct AlignTeachRequest {
    AlignTeachStep eStep = AlignTeachStep::SnapObject;   // 20261007 ZJH 哪一步
    int nPos = 0;                                        // 20261007 ZJH 位置（0 起；两步搜索用）
    int nEx = 0;                                         // 20261007 ZJH 扩展号（计算 / 存用）
    QVector<QPointF> vecManual;                          // 20261007 ZJH 手输偏移（Mark 坐标系 mm，N 个）
    QVector<QPointF> vecOffsets;                         // 20261007 ZJH 要存的偏移（N 个）
};
struct AlignTeachState {
    quint64 nSeq = 0;               // 20261007 ZJH 引擎处理完的示教步数（投一步、等它涨 1）
    bool bLastOk = false;           // 20261007 ZJH 最近一步成没成
    QString strLastError;           // 20261007 ZJH 最近一步失败的原因（已翻译）
    QVector<bool> vecObjectOk;      // 20261007 ZJH 各位置对象结果有没有（N 个）
    QVector<bool> vecVirtualOk;     // 20261007 ZJH 各位置虚拟对象结果有没有（N 个）
    QVector<QPointF> vecOffsets;    // 20261007 ZJH 最近一次计算出的偏移（N 个）
    quint64 nLastRequestId = 0;     // 20261007 ZJH P2-5b 评审 m3：引擎最近处理完的那一步的请求号（界面按投递时拿到的号认自己那一步）
};

// 20261007 ZJH P2-5b 导入的选择（导入页的两个勾选）
struct AlignImportChoice {
    bool bAllowUnsupported = false;   // 20261007 ZJH 有不支持的项照样导入、只标记（迁移预演）
    // 20261007 ZJH P2-4b 评审修正交来（D-183 / R-127）：共用相机的各位置用自己的取图变换（缺省关 = 照 BV；开了须重训模板、重做标定）
    bool bOwnPosTransfer = false;
};

// 20261005 ZJH 组合根给对位界面的钩子。任何一个为空：对应功能如实提示「做不了」，不崩
struct AlignHooks {
    // 20261005 ZJH 方案（取 / 改 Solution::align）。界面只改 align 段并置脏（markDirty），存盘走方案的「脏则存」三条路；
    // 返回空指针 = 没有方案（界面整页只读并提示）
    std::function<quartz::vision::Solution*()> fnSolution;
    // 20261005 ZJH BV 工位名 → 它的运行数据（AlignDataStore，组合根持有、已 load）。没有这个工位的数据返回空指针。
    // 界面在界面线程上调它的读写接口（写时复制：引擎线程下一条指令就读到新值）
    std::function<quartz::align::AlignDataStore*(const QString& strWorkstation)> fnStore;
    // 20261005 ZJH 停 → 按方案重装对位引擎 → bRunAfter 为真才起。失败返回假并写原因（界面标红，不弹框）
    std::function<bool(bool bRunAfter, QString* pErr)> fnRebuild;
    // 20261005 ZJH 导入 BV 的 VSConfig 目录（组合根实现：停引擎 → BvConfigImporter::importDir → commit → 写 Solution 的 align / comm 段 →
    // 重新 load 各工位数据 → 模板重训 → 重装）。bAllowUnsupported：有「P1 不支持」的项时照样导入、只标记（迁移预演）。
    // 失败返回假：方案与运行数据都不动，pOut->report 照样列出原因。
    // 20261006 ZJH P1-5b：导入本体是组合根的 app::importBvAlign（读 → 生成位置工位与节点参数 → 重训校验 → 落盘 → 换方案段 → 重新 load），
    // 它不重装；钩子实现（P1-6b）在它成功之后按自己的重装路径装配一次，原来在跑才起引擎
    // 20261007 ZJH P2-5b：第二个参数由 bAllowUnsupported 改成 AlignImportChoice（加「共用相机各位置用自己的取图变换」，R-127）
    std::function<bool(const QString& strDir, const AlignImportChoice& choice, AlignImportOutcome* pOut)> fnImport;
    // 20261005 ZJH 每个 BV 工位此刻的运行状态（运行页与运行画面的对位面板定时取）
    std::function<QVector<AlignStationStatus>()> fnStatus;
    // 20261005 ZJH 起 / 停对位引擎（bStart 真 = 起）。失败返回假并写原因
    std::function<bool(bool bStart, QString* pErr)> fnStartStop;
    // 20261005 ZJH 对位引擎此刻在不在跑（没接按停着算）。切品种只在停着时放行（S-UI-06）；结构改动重装后按它决定起不起
    std::function<bool()> fnRunning;
    // 20261007 ZJH P2-3 评审 M1：BV 工位名 → 请求这个工位的对位引擎重载对位工具（AlignEngine::reloadToolParams：不阻塞、多次合并，引擎下一条指令
    // 按当前品种重新取虚拟对象使能与产品尺寸；引擎没在跑 / 没装配好什么都不做，下次启动自然按品种装）。品种页每写成功一项就调一次——
    // BV 界面改产品参数一定伴随一次工具重载（D-149 订正），只有 PLC 的 FVAS / FVPC 不重载。没接：品种照写，这两项要等停起才生效
    std::function<void(const QString& strWorkstation)> fnReloadToolParams;
    // 20261007 ZJH P2-5b 虚拟对象示教：投一步给这个 BV 工位的对位引擎（不阻塞；引擎线程下一拍执行，一律不回复 PLC）。没装配 / 没在跑 / 排队满
    // 返回假并写原因。没接：示教页整页说「没接上」。
    // 20261007 ZJH P2-5b 评审 m3：投进去时 *pnRequestId 交回引擎分配的请求号（做完回显在 AlignTeachState::nLastRequestId）
    std::function<bool(const QString& strWorkstation, const AlignTeachRequest& req, quint64* pnRequestId, QString* pErr)> fnVirtualTeach;
    // 20261007 ZJH P2-5b 虚拟对象示教的状态（引擎状态快照里那一份；没装配返回假）。示教页只在等一步的结果时取（每 150 ms）
    std::function<bool(const QString& strWorkstation, AlignTeachState* pOut)> fnVirtualTeachState;
};

}  // namespace quartz::ui
