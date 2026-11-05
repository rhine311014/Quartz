#pragma once
// 20261020 ZJH Q15a-T2 通讯插件的纯逻辑（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R4–R10，ADR 0039）：
// 机器级配置 config/comm_plugins.json 的读写与修复、插件声明参数的解析与收拾、校验结果解析、动作 JSON 解析、
// 事件 / 结果 / 状态快照 / 配方的 JSON 生成、每实例的有界事件队列、结果仓库。
// 宿主 CommPluginHost（T3）与界面（Q15b）只调这里；JSON 结构由这里一处生成、用例钉住（插件作者照 SDK 文档读）。
// 不依赖部件，只依赖 Qt Core 与运行时的公共类型
#include "CommAbi.h"       // 20261020 ZJH 事件类型、访问等级位
#include "LineResults.h"   // 20261020 ZJH 结果记录
#include "LineTypes.h"     // 20261020 ZJH 状态、命令

#include <QByteArray>       // 20261020 ZJH JSON 载荷
#include <QHash>            // 20261020 ZJH 校验结果的单项级别
#include <QJsonObject>      // 20261020 ZJH 参数、配置
#include <QJsonValue>       // 20261020 ZJH 缺省值、用户号
#include <QMutex>           // 20261020 ZJH 队列与仓库的锁
#include <QString>          // 20261020 ZJH 名字、原因
#include <QStringList>      // 20261020 ZJH 提醒
#include <QVector>          // 20261020 ZJH 实例、参数声明
#include <QWaitCondition>   // 20261020 ZJH 等事件

#include <deque>   // 20261020 ZJH 事件队列、结果仓库

namespace quartz::app {   // 20261020 ZJH 应用层（组合根）命名空间

// ---------------------------------------------------------------------------
// 访问等级（设计 R6）
// ---------------------------------------------------------------------------
inline constexpr quint32 kCommAccessMonitor = QUARTZ_COMM_ACCESS_MONITOR;   // 20261020 ZJH 收事件、查询
inline constexpr quint32 kCommAccessControl = QUARTZ_COMM_ACCESS_CONTROL;   // 20261020 ZJH 发动作
inline constexpr quint32 kCommAccessBoth = kCommAccessMonitor | kCommAccessControl;   // 20261020 ZJH 两样都要
// 20261020 ZJH 配置里的写法："monitor" / "control" / "both"（0 = "none"，只在插件什么都不声明时出现）
QString commAccessName(quint32 nAccess);
// 20261020 ZJH 读配置里的写法；认不出返回假
bool commAccessFromName(const QString& strName, quint32* pOut);

// ---------------------------------------------------------------------------
// 机器级配置（设计 R9）
// ---------------------------------------------------------------------------
inline constexpr int kCommNameMaxChars = 64;   // 20261020 ZJH 实例名最长几个字符（审计里「插件:<实例名>」）

// 20261020 ZJH 一个插件实例的配置
struct CommInstanceConfig {
    int         nId = 0;                               // 20261020 ZJH 编号（≥ 1、全表唯一；日志 / 界面 / 审计认它）
    QString     strPlugin;                             // 20261020 ZJH 插件名（插件 name() 报的）
    QString     strName;                               // 20261020 ZJH 实例名（显示、审计；空时补「<插件> <编号>」）
    bool        bEnabled = false;                      // 20261020 ZJH 开机时起不起
    quint32     nAccess = kCommAccessMonitor;          // 20261020 ZJH 想要的访问等级（实际授予 = 这个 ∩ 插件声明）
    QString     strLogLevel = QStringLiteral("info");  // 20261020 ZJH 实例日志的门槛：debug / info / warning / error
    QJsonObject objParams;                             // 20261020 ZJH 插件参数（读盘时原样留着；起实例前按声明收拾）
};

// 20261020 ZJH 整份配置
struct CommPluginsConfig {
    QVector<CommInstanceConfig> vecInstances;   // 20261020 ZJH 按编号从小到大
    // 20261020 ZJH 不拦读入、但现场该知道的事（认不得的键、坏实例跳过、编号重复改号、级别写错取缺省……）——组合根写进日志
    QStringList                 lstWarnings;
};

// 20261020 ZJH 日志级别的写法：debug / info / warning / error（认不出返回假）
bool commLogLevelFromName(const QString& strName, int* pLevel);
// 20261020 ZJH 解析一段配置（修复式：坏实例跳过并说、编号重复后来的改号、名字空补缺省、名字重复后来的加编号）；顶层不是 {instances: [...]} 才返回假
bool parseCommPluginsConfig(const QJsonObject& o, CommPluginsConfig* pOut, QString* pErr);
// 20261020 ZJH 配置 → JSON（写盘用；不带 lstWarnings）
QJsonObject commPluginsConfigToJson(const CommPluginsConfig& cfg);
// 20261020 ZJH 读配置文件：文件不在 = 没有实例（返回真）；读不了 / 不是 JSON 对象返回假
bool loadCommPluginsConfig(const QString& strPath, CommPluginsConfig* pOut, QString* pErr);
// 20261020 ZJH 写配置文件（先写临时文件再换名：写到一半断电不留半份）
bool saveCommPluginsConfig(const QString& strPath, const CommPluginsConfig& cfg, QString* pErr);
// 20261020 ZJH 配置文件的位置：<root>/config/comm_plugins.json
QString commPluginsConfigPath();
// 20261020 ZJH 下一个可用编号（现有最大 + 1；空表 = 1；最大号已到 qint32 上限时从 1 起找空号——Q15a 评审 A-M5）
int commNextInstanceId(const CommPluginsConfig& cfg);

// ---------------------------------------------------------------------------
// 声明式参数（设计 R10）
// ---------------------------------------------------------------------------
enum class CommParamType { Int, Real, Bool, Text, Password, Enum };   // 20261020 ZJH 参数类型（界面按它选控件）

// 20261020 ZJH 枚举参数的一个选项
struct CommParamItem {
    QJsonValue value;      // 20261020 ZJH 存进配置的值（字符串或数字）
    QString    strTitle;   // 20261020 ZJH 显示的文字（空 = 显示值本身）
};

// 20261020 ZJH 一项参数声明
struct CommParamSpec {
    QString                strKey;                         // 20261020 ZJH 键（配置 params 里的名字；全表唯一）
    QString                strTitle;                       // 20261020 ZJH 显示名（空 = 键）
    QString                strCategory;                    // 20261020 ZJH 类别（界面分组；空 = 「常规」）
    CommParamType          eType = CommParamType::Text;    // 20261020 ZJH 类型
    QJsonValue             defVal;                         // 20261020 ZJH 缺省值（已按类型收拾好）
    bool                   bHasMin = false;                // 20261020 ZJH 有没有下限（int / real）
    bool                   bHasMax = false;                // 20261020 ZJH 有没有上限
    double                 dMin = 0.0;                     // 20261020 ZJH 下限
    double                 dMax = 0.0;                     // 20261020 ZJH 上限
    double                 dStep = 0.0;                    // 20261020 ZJH 步长（界面用；0 = 控件缺省）
    QVector<CommParamItem> vecItems;                       // 20261020 ZJH 枚举的选项（enum 必须至少一个）
    QString                strSuffix;                      // 20261020 ZJH 单位后缀（如「ms」）
    QString                strHint;                        // 20261020 ZJH 提示（tooltip）
    // 20261020 ZJH Q15f 评审 B-I3（Q15b R12 推下来的）：控件提示——text 参数写 "directory" / "file" 时通讯页在输入框尾部加「选目录 / 选文件」按钮；
    // 别的类型或认不出的提示忽略（只提醒），ABI 不变（旧宿主不认这个键也照常用）
    QString                strWidget;
};

// 20261020 ZJH 类型的写法："int" / "real" / "bool" / "text" / "password" / "enum"
QString commParamTypeName(CommParamType eType);
// 20261020 ZJH 解析插件 paramSpecs() 返回的 JSON（空串 / NULL = 没有参数）。坏的项跳过并提醒；整份不是数组返回假
bool parseCommParamSpecs(const QByteArray& json, QVector<CommParamSpec>* pOut, QStringList* pWarnings, QString* pErr);
// 20261020 ZJH 按声明收拾一份参数：只留声明过的键（别的去掉并提醒）、缺的补缺省、类型不符取缺省并提醒、数值越界钳并提醒、枚举不在选项里取缺省并提醒
QJsonObject tidyCommParams(const QVector<CommParamSpec>& vecSpecs, const QJsonObject& objIn, QStringList* pWarnings);

// ---------------------------------------------------------------------------
// 校验结果（设计 R10）
// ---------------------------------------------------------------------------
// 20261020 ZJH 一条校验消息
struct CommValidateMessage {
    QString strLevel;   // 20261020 ZJH info / warning / error
    QString strText;    // 20261020 ZJH 插件写的话
};

// 20261020 ZJH 插件 validate() 的结论
struct CommValidation {
    QVector<CommValidateMessage> vecMessages;   // 20261020 ZJH 整体消息
    QHash<QString, QString>      mapFields;     // 20261020 ZJH 单项级别（键 → info / warning / error；界面给那一项着色）
    QStringList                  lstDisabled;   // 20261020 ZJH 当前配置下不起作用的键（界面压灰）
    bool hasError() const;                      // 20261020 ZJH 有没有 error 级（整体或单项）：有就不让启动
};

// 20261020 ZJH 解析校验 JSON（空 = 没有消息）；级别认不出当 info；不是对象返回假
bool parseCommValidation(const QByteArray& json, CommValidation* pOut);

// 20261020 ZJH 起实例时交给插件 start / validate 的 JSON：{"id", "name", "access", "logLevel", "params"}（params 已收拾，access = 实际授予）
QByteArray commStartConfigJson(const CommInstanceConfig& cfg, quint32 nGrantedAccess, const QJsonObject& objTidyParams);

// ---------------------------------------------------------------------------
// 动作（设计 R5）
// ---------------------------------------------------------------------------
inline constexpr int kCommIdMaxChars = 256;   // 20261020 ZJH 测量号 / 零件号最长几个字符（再长拒：多半是插件拼错了字段）

// 20261020 ZJH 一个解析好的动作
struct CommAction {
    vision::LineCommand eCmd = vision::LineCommand::None;   // 20261020 ZJH 对应的命令（码同 MERLIC 1–9）
    QString             strAction;                          // 20261020 ZJH 动作名原文（ActionDone 带回）
    bool                bRecipeIdInUse = false;             // 20261020 ZJH 带了配方号
    qint32              nRecipeId = 0;                      // 20261020 ZJH 配方号（准备配方要）
    QString             strMeasId;                          // 20261020 ZJH 测量号（启动 / 单次运行带上，随结果回去）
    QString             strPartId;                          // 20261020 ZJH 零件号
    QJsonValue          userId;                             // 20261020 ZJH 插件自己的号（任意 JSON，ActionDone 原样带回）
};

// 20261020 ZJH 动作名 ↔ 命令："SelectModeAutomatic" / "PrepareRecipe" / "UnprepareRecipe" / "StartSingleJob" / "StartContinuous" / "Halt" / "Reset" / "Stop" / "Abort"
QString commActionName(vision::LineCommand eCmd);
// 20261020 ZJH 解析动作 JSON：认不出的动作、读不出的 JSON、配方号不是整数、准备配方没带配方号、号不是字符串或太长，写原因返回假；认不得的键不管（向前兼容）
bool parseCommAction(const QByteArray& json, CommAction* pOut, QString* pWhy);

// ---------------------------------------------------------------------------
// 事件与快照（设计 R4、R7、R8）
// ---------------------------------------------------------------------------
// 20261020 ZJH 状态的对外写法（照 MERLIC）：Preoperational / Initialized / Ready / SingleExecution / ContinuousExecution / Error / Halted
QString commStateName(vision::LineState eState);
// 20261020 ZJH 命令来源的对外写法（Error 事件的 source）：Ui / Plc / Io / Boot / Recipe / Reassemble / Link / Plugin
QString commSourceName(vision::LineSource eSource);
// 20261020 ZJH {from, to, stateCode, busy, takenOver}（Q15a 评审 B-I3：接管 / 交还时状态没变、状态码变了也发，from = to）
QByteArray commEventStateChanged(vision::LineState eFrom, vision::LineState eTo, int nStateCode, bool bBusy, bool bTakenOver);
QByteArray commEventEmpty();                                                                                   // 20261020 ZJH {}：Shutdown
QByteArray commEventReady(quint32 nEndedJobId);   // 20261020 ZJH {jobId}：进就绪；jobId = 刚结束的那个作业（没有 = 0；Q15a 评审 B-M2）
QByteArray commEventRecipe(qint32 nRecipeNo);                                                                  // 20261020 ZJH {recipeNo}
QByteArray commEventJobStarted(quint32 nJobId, qint32 nRecipeNo, bool bContinuous, const QString& strMeasId, const QString& strPartId);
QByteArray commEventError(quint32 nCode, const QString& strWhy, const QString& strSource);                      // 20261020 ZJH {code, why, source}
// 20261020 ZJH {actionId, userId, action, ok, code, why, jobId}：jobId = 这个动作起的作业（启动 / 单次运行做成了才有，别的 = 0；Q15a 评审 B-I4）
QByteArray commEventActionDone(quint32 nActionId, const QJsonValue& userId, const QString& strAction, bool bOk, quint32 nCode, const QString& strWhy, quint32 nJobId);
// 20261020 ZJH 结果记录 → JSON（设计 R7）：{resultId, jobId, recipeNo, state, judge, station, timestamp, jobStart, measId, partId, values:[{name, type, slot, valid, value, values?}]}
QJsonObject commResultJson(const vision::LineResultRecord& rec);
QByteArray  commEventResult(const vision::LineResultRecord& rec);
// 20261020 ZJH 给一个事件的 JSON 前面加上丢弃数（nDropped = 0 原样返回）
QByteArray commWithDropped(const QByteArray& json, quint32 nDropped);

// 20261020 ZJH 状态快照（界面线程按信号更新，插件任何线程读）
struct CommStatusSnapshot {
    vision::LineState eState = vision::LineState::Preoperational;   // 20261020 ZJH 状态
    int               nStateCode = 0;                                // 20261020 ZJH 状态码（同 PLC 状态字）
    bool              bBusy = false;                                 // 20261020 ZJH 生命周期动作进行中
    bool              bTakenOver = false;                            // 20261020 ZJH 界面接管着
    bool              bRemote = false;                               // 20261020 ZJH 受远程控制（任何来源）
    qint32            nRecipeNo = 0;                                 // 20261020 ZJH 已准备的配方号（0 = 没有）
    quint32           nJobId = 0;                                    // 20261020 ZJH 正在跑的作业号（0 = 没有）
    quint32           nLastResultId = 0;                             // 20261020 ZJH 最近一条结果号
};
// 20261020 ZJH {state, stateName, stateCode, busy, takenOver, remote, recipeNo, jobId, lastResultId}
QByteArray commStatusJson(const CommStatusSnapshot& snap);

// 20261020 ZJH 一条配方
struct CommRecipeEntry {
    qint32  nRecipeNo = 0;     // 20261020 ZJH 配方号
    QString strName;           // 20261020 ZJH 名字
    bool    bPrepared = false;  // 20261020 ZJH 当前准备着的那一个
};
// 20261020 ZJH [{recipeNo, name, prepared}]
QByteArray commRecipesJson(const QVector<CommRecipeEntry>& vec);
// 20261020 ZJH Q15g-P1（设计 2026-10-20-quartz-q15g-opcua-design R1）：结果区清单 → [{name, type, slot}]（getLayout 的载荷；type 同结果 values 的写法）
QByteArray commLayoutJson(const QVector<vision::ExposeItem>& vecLayout);

// ---------------------------------------------------------------------------
// 每实例的事件队列（设计 R4，取舍 T1-c）
// ---------------------------------------------------------------------------
inline constexpr int kCommEventQueueCap = 256;   // 20261020 ZJH 缺省容量

// 20261020 ZJH 有界队列：满了丢最旧、把丢弃数带在下一个取出的事件上。任何线程 push、插件一条线程 wait（线程安全）
class CommEventQueue {
public:
    explicit CommEventQueue(int nCapacity = kCommEventQueueCap);
    // 20261020 ZJH 放一个事件；满了先丢最旧那个（丢弃数 +1）
    void push(int nType, const QByteArray& json);
    // 20261020 ZJH 取一个事件，最多等 nTimeoutMs（< 0 一直等）：有就写类型与 JSON（带丢弃数）返回真；超时返回假。
    // 关闭之后队列空了立即返回假（Q15a 评审 A-M7：插件吞掉 Shutdown 再 waitEvent(-1) 也不会让 stop 里的 join 永远等不到）
    bool wait(int nTimeoutMs, int* pType, QByteArray* pJson);
    int     size() const;               // 20261020 ZJH 在排的个数
    quint64 droppedTotal() const;       // 20261020 ZJH 累计丢了几个（界面显示）
    void    close();                    // 20261020 ZJH 关闭：排着的照样能取，取完不再等（宿主放了 Shutdown 之后调；叫醒在等的）
    bool    closed() const;             // 20261020 ZJH 关了没有
private:
    struct Item {
        int        nType = 0;   // 20261020 ZJH 事件类型
        QByteArray json;        // 20261020 ZJH 载荷
    };
    mutable QMutex   m_mutex;              // 20261020 ZJH 护下面全部
    QWaitCondition   m_cond;               // 20261020 ZJH 有事件了
    std::deque<Item> m_items;              // 20261020 ZJH 排着的
    int              m_nCap;               // 20261020 ZJH 容量（≥ 1）
    quint32          m_nDroppedPending = 0;   // 20261020 ZJH 还没告诉插件的丢弃数
    quint64          m_nDroppedTotal = 0;     // 20261020 ZJH 累计
    bool             m_bClosed = false;       // 20261020 ZJH 关了
};

// ---------------------------------------------------------------------------
// 结果仓库（设计 R7：宿主留最近 N 条给 getResult / getResults）
// ---------------------------------------------------------------------------
inline constexpr int kCommResultStoreCap = 100;   // 20261020 ZJH 缺省留几条

// 20261020 ZJH 最近 N 条结果的 JSON（线程安全：界面线程放、插件线程读）
class CommResultStore {
public:
    explicit CommResultStore(int nCapacity = kCommResultStoreCap);
    void       add(quint32 nResultId, const QByteArray& json);   // 20261020 ZJH 放一条（满了丢最旧）
    QByteArray get(quint32 nResultId) const;                     // 20261020 ZJH 按号取（0 = 最近一条）；没有返回空
    QByteArray latest(int nMax) const;                           // 20261020 ZJH 最近 nMax 条的 JSON 数组（旧的在前；nMax ≤ 0 = 空数组）
    int        size() const;                                     // 20261020 ZJH 留着几条
private:
    struct Item {
        quint32    nResultId = 0;   // 20261020 ZJH 结果号
        QByteArray json;            // 20261020 ZJH 结果 JSON（commResultJson 的紧凑写法）
    };
    mutable QMutex   m_mutex;   // 20261020 ZJH 护下面
    std::deque<Item> m_items;   // 20261020 ZJH 旧的在前
    int              m_nCap;    // 20261020 ZJH 容量（≥ 1）
};

}   // namespace quartz::app
