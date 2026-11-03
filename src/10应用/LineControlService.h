#pragma once
// 20261015 ZJH Q13a-T4 产线控制服务（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4.1）。
// 机器级配置 config/line_control.json → 自建一条通道（通道池里只有这一条）→ 字读写适配器 → 产线控制块。
// 控制块的命令投回界面线程交给产线运行时；运行时的状态推给控制块；运行时的自发错误（不是 PLC / 界面下的命令引起的）报给 PLC。
// **配置在本机、不随配方走**（照 MERLIC：通讯插件在 RTE Setup 里配，不在 MVApp 里）——它要在停线时、换型过程中一直在线，
// PLC 才能下「启动」「换型」；方案里的通道停线时随装配器一起停（SolutionAssembler::stopAll 最后停通道池），接不了这个活
#include "ChannelWordIo.h"      // 20261102 ZJH 决定 U2 删 BV：ChannelWordIo（04 通道 → 01 字读写；原 AlignAssembler.h 里的 BvChannelWordIo）
#include "CommConfig.h"         // 20261015 ZJH 通道配置（与方案 comm 段同一个格式）
#include "CommPool.h"           // 20261015 ZJH 通道池
#include "LineControlBlock.h"   // 20261015 ZJH 产线控制块
#include "LineRuntime.h"        // 20261015 ZJH 产线运行时

#include <QElapsedTimer>
#include <QJsonObject>
#include <QStringList>
#include <QTimer>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

namespace quartz::app {

// 20261015 ZJH 机器级配置（设计 §4.1）
struct LineControlConfig {
    bool                bEnabled = false;   // 20261015 ZJH enabled：不启用 = 今天的行为（界面直接控制）
    comm::ChannelConfig channel;            // 20261015 ZJH channel：与方案 comm 段的通道同一个格式（主站 / 从站、TCP / 串口 / UDP）
    int                 nBase = 0;          // 20261015 ZJH base：控制块基址（字地址）
    int                 nPollMs = 20;       // 20261015 ZJH pollMs：轮询周期（钳到 [5, 1000]）
    int                 nHeartbeatMs = 500;  // 20261015 ZJH heartbeatMs：心跳周期（钳到 [100, 10000]）
    // 20261015 ZJH Q13a 评审 B-M3：不拦启用、但现场该知道的事（拼错 / 认不得的键、类型不对用了缺省、被钳过的周期、心跳比轮询还快、缺 enabled）——组合根写进日志
    QStringList         lstWarnings;
    // 20261015 ZJH Q13d-T6（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md §3）：
    // singleJobTimeoutMs：单次运行最多等多久（1000–600000，缺省 10000；不启用控制块时也读，界面「运行一次」同样按它）
    int                 nSingleJobTimeoutMs = 10000;
    // 20261015 ZJH results / iterParams：结果区与迭代参数区每类型预留几个、结果模式、出队容量与超时（单帧字数在起服务时按通道填）
    vision::LineResultOptions results;
};

// 20261015 ZJH 解析一段配置；坏配置写原因返回假（键名带上，现场好找）
bool parseLineControlConfig(const QJsonObject& o, LineControlConfig* pOut, QString* pErr);
// 20261015 ZJH 读配置文件；文件不在 = 不启用（返回真、bEnabled 假）；读不了 / 坏了返回假
bool loadLineControlConfig(const QString& strPath, LineControlConfig* pOut, QString* pErr);
// 20261015 ZJH 配置文件的位置：<root>/config/line_control.json
QString lineControlConfigPath();
// 20261024 ZJH P2-a4「新建配方」框里那句：PLC 怎么按号换到一份配方（地址按 lcbmap：B+0 命令码、B+1 配方号有效、B+2..3 配方号）。
// bConfigured = 配置里启用了；bStarted = 起来了（strProblem 是没起来的原因）；没启用时指出配置文件、并提一句数字 I/O 控制线
QString recipeSwitchHowText(bool bConfigured, bool bStarted, int nBase, const QString& strConfigPath, const QString& strProblem);

// 20261031 ZJH PLC 控制块服务：按配置开通道、跑控制块线程，让 PLC 启停换型
class LineControlService : public QObject {
    Q_OBJECT
public:
    explicit LineControlService(vision::LineRuntime* pRuntime, QObject* pParent = nullptr);  // 20261031 ZJH pRuntime 为借用的产线运行时
    ~LineControlService() override;   // 20261015 ZJH 停（同 stop）

    // 20261015 ZJH 按配置起：不启用的配置什么都不做、返回真。起来之后运行时置「受 PLC 控制」（界面启停换型要先接管）
    bool start(const LineControlConfig& cfg, QString* pErr);
    // 20261015 ZJH 停：控制块写停机状态、停线程，通道停掉；运行时撤掉「受 PLC 控制」（幂等）
    void stop();
    bool    active() const { return m_pBlock != nullptr; }   // 20261015 ZJH 在跑
    QString summary() const { return m_strSummary; }         // 20261015 ZJH 一句话（界面 tooltip：通道、地址、基址）
    bool    linkOk() const;                                   // 20261015 ZJH 最近一拍读写成没成
    QString linkError() const;                                // 20261015 ZJH 最近一次读写失败的原文
    // 20261015 ZJH 当前配方号怎么问（界面线程现问；组合根接 RecipeManager）
    void setRecipeNoFn(std::function<qint32()> fn) { m_fnRecipeNo = std::move(fn); }
    // 20261015 ZJH Q13b-T1：方案库里的配方数怎么问（B+20..21；界面线程现问，组合根接 RecipeManager::recipeCount）
    void setRecipeCountFn(std::function<qint32()> fn) { m_fnRecipeCount = std::move(fn); }
    // 20261015 ZJH 把运行时此刻的状态推给控制块（接 stateChanged、换型完成）
    void pushStatus();
    // 20261015 ZJH Q13a 评审 B-I5：方案的 comm 段与控制块的通道抢同一个资源（同一个串口、同一个从站监听端口）就点名拒——
    // 抢串口时两边都只会静默重连，现场看不出原因。没起（没启用）时不核。组合根接成装配前的检查（开机、换型、重装都过）
    bool checkCommConflict(const QJsonObject& solutionComm, QString* pErr) const;
    vision::LineControlBlock* blockForTest() { return m_pBlock.get(); }   // 20261015 ZJH 只给用例
    // 20261015 ZJH Q13d-T6：结果汇集器（借用；start 之前设）——起来时把控制块的收件箱挂上去、按它的清单核结果区预留够不够
    void setResultHub(vision::LineResultHub* pHub) { m_pHub = pHub; }
    // 20261015 ZJH Q13d 评审 B-I2：全方案的开放项（组合根按方案现取）——起来时、清单换过时按它核迭代参数区预留够不够（只看参数）。空 = 不核
    void setExposesFn(std::function<QVector<vision::ExposeItem>()> fn) { m_fnExposes = std::move(fn); }

signals:
    // 20261015 ZJH Q13a 评审 B-I6：读写断开连续超过 3 s（PLC 掉线、网线、配置的地址不通）——组合根记一条报警；恢复时撤
    void linkLost(const QString& strWhy);
    void linkRestored();  // 20261031 ZJH 断开后读写又恢复时发，组合根撤掉那条报警
    // 20261015 ZJH Q13d-T6：有开放结果的位号超出结果区预留（PLC 读不到）——组合根进报警台账；清单变了重核，同一份只报一次
    void resultAreaShort(const QString& strWhy);

private:
    QPointer<vision::LineRuntime>              m_pRuntime;    // 20261015 ZJH 产线运行时（借用）
    std::unique_ptr<comm::CommPool>            m_pPool;       // 20261015 ZJH 自己的通道池（只有一条）——先建后拆
    std::unique_ptr<ChannelWordIo>             m_pIo;         // 20261015 ZJH 字读写适配器（借通道池的通道）
    std::unique_ptr<vision::LineControlBlock>  m_pBlock;      // 20261015 ZJH 控制块（借适配器）——最后建、最先拆
    std::function<qint32()>                    m_fnRecipeNo;  // 20261015 ZJH 当前配方号
    std::function<qint32()>                    m_fnRecipeCount;   // 20261015 ZJH Q13b：配方数
    QString                                    m_strSummary;  // 20261015 ZJH 一句话
    LineControlConfig                          m_cfg;         // 20261015 ZJH 起来时的配置（核通道冲突用）
    QTimer*                                    m_pLinkTimer = nullptr;   // 20261015 ZJH 断线监视（界面线程，500 ms）
    QElapsedTimer                              m_downClock;              // 20261015 ZJH 从什么时候开始断（单调时钟；无效 = 通着）
    bool                                       m_bLostReported = false;  // 20261015 ZJH 已经报过断线
    void onLinkTick();                                                    // 20261015 ZJH 断线监视一拍
    // ---- 20261015 ZJH Q13d-T6 ----
    vision::LineResultHub*                     m_pHub = nullptr;          // 20261015 ZJH 结果汇集器（借用）
    std::function<QVector<vision::ExposeItem>()> m_fnExposes;             // 20261015 ZJH Q13d 评审 B-I2：全方案开放项（核迭代参数区预留）
    QString                                    m_strShortReported;        // 20261015 ZJH 上一次报过的「预留不够」（同一份不重报）
    void checkResultReserve();                                            // 20261015 ZJH 按汇集器的清单核结果区预留
};

}   // namespace quartz::app
