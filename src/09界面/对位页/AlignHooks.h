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
#include <QString>     // 名字与说明
#include <QStringList> // 工位名表、告警表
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
    quartz::align::BvImportReport report; // 20261005 ZJH 导入报告：导入了什么 / 补了什么缺省 / 假缺省 / P1 不执行 / 不支持 / 告警
    QStringList lstWorkstations;          // 20261005 ZJH 导入的 BV 工位名
    QStringList lstReplaced;              // 20261005 ZJH 被替换掉的现有工位数据目录（工位名）
    QStringList lstCreated;               // 20261005 ZJH 新建的工位数据目录（工位名）
    QString strBackupDir;                 // 20261005 ZJH 被替换的旧数据搬去的备份目录（空 = 没有旧数据被替换）
    QStringList lstWarnings;              // 20261005 ZJH 非致命问题（模板重训失败、回滚了上次中断的导入…）
    QStringList lstStations;              // 20261006 ZJH P1-5b 生成的位置工位名（「WS0-位置1」…，组合根 importBvAlign 填）
    int nTemplates = 0;                   // 20261006 ZJH 评审 m7：装进定位节点的模板份数（组合根填；界面模型记审计时带上，组合根不另记）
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
    std::function<bool(const QString& strDir, bool bAllowUnsupported, AlignImportOutcome* pOut)> fnImport;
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
};

}  // namespace quartz::ui
