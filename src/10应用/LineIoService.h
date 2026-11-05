#pragma once
// 20261018 ZJH Q13e-T3 IO 控制线服务（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R1、R6、R7、§2、§3）。
// 机器级配置 config/line_io.json（没有这个文件 = 不启用，今天的行为）→ 经 IO 插件宿主自己开一台设备（全程常驻：停机、卸载、复位、重装、换型都不关）→
// 核线号与路数 → IO 控制线（LineIoControl）。控制线的命令投回界面线程交给产线运行时（来源 IO）；运行时的状态推给控制线；
// 控制线的结果收件箱挂到结果汇集器。方案 io.devices 不能再用同一台设备（装配前与换型预检都核，冲突就不装并点名）。
// 与产线控制块（PLC 字块）可以同时启用：两边都经运行时同一个入口，谁先到谁做（设计 R6）
#include "IoDevice.h"        // 20261018 ZJH IO 设备
#include "IoPluginHost.h"    // 20261018 ZJH IO 插件宿主（按品牌给函数表）
#include "LineIoControl.h"   // 20261018 ZJH IO 控制线
#include "LineResults.h"     // 20261018 ZJH 结果汇集器
#include "LineRuntime.h"     // 20261018 ZJH 产线运行时

#include <QElapsedTimer>   // 20261018 ZJH 断开起算的时钟
#include <QJsonObject>     // 20261018 ZJH 配置与方案 io 段
#include <QObject>         // 20261018 ZJH 服务是界面线程上的 QObject（信号、排队调用）
#include <QPointer>        // 20261018 ZJH 弱引用产线运行时
#include <QString>         // 20261018 ZJH 原因、一句话
#include <QStringList>     // 20261018 ZJH 配置提醒
#include <QTimer>          // 20261018 ZJH 断线监视定时器

#include <memory>   // 20261018 ZJH 设备与控制线的独占所有权

namespace quartz::app {   // 20261018 ZJH 应用层（组合根）命名空间

// 20261018 ZJH 机器级配置（设计 §3）
struct LineIoConfig {
    bool                  bEnabled = false;   // 20261018 ZJH enabled：不启用 = 今天的行为
    QString               strBrand;           // 20261018 ZJH device.brand：IO 插件品牌（同方案 io.devices 的写法）
    QString               strDevice;          // 20261018 ZJH device.device：插件认的设备名
    vision::LineIoMap     map;                // 20261018 ZJH inputs / outputs：各信号的线号（-1 = 不接）
    vision::LineIoOptions opt;                // 20261018 ZJH pollMs / debounceMs / readyLowMs（已钳）
    // 20261018 ZJH 不拦启用、但现场该知道的事（认不得的键、类型不对用了缺省、被钳过的值、接了号位却没接准备配方、缺 enabled）——组合根写进日志
    QStringList           lstWarnings;
};

// 20261018 ZJH 解析一段配置；坏配置写原因返回假（键名带上，现场好找）
bool parseLineIoConfig(const QJsonObject& o, LineIoConfig* pOut, QString* pErr);
// 20261018 ZJH 读配置文件；文件不在 = 不启用（返回真、bEnabled 假）；读不了 / 坏了返回假
bool loadLineIoConfig(const QString& strPath, LineIoConfig* pOut, QString* pErr);
// 20261018 ZJH 配置文件的位置：<root>/config/line_io.json
QString lineIoConfigPath();

// 20261018 ZJH IO 控制线服务（界面线程上的对象）：开设备、核线号、起控制线、推状态、断线监视、核方案 IO 冲突
class LineIoService : public QObject {
    Q_OBJECT
public:
    // 20261018 ZJH pRuntime、pIoHost 借用（组合根保证比本服务活得久；pIoHost 可空：用例经 setVTableForTest 直接给函数表）
    LineIoService(vision::LineRuntime* pRuntime, vision::IoPluginHost* pIoHost, QObject* pParent = nullptr);
    ~LineIoService() override;   // 20261018 ZJH 停（同 stop）

    // 20261018 ZJH 只给用例：不经插件宿主、直接用这张函数表开设备（start 之前设）
    void setVTableForTest(const QuartzIoVTable* pVt) { m_pVtForTest = pVt; }
    // 20261018 ZJH 结果汇集器（借用；start 之前设）——起来时把控制线的收件箱挂上去
    void setResultHub(vision::LineResultHub* pHub) { m_pHub = pHub; }

    // 20261018 ZJH 按配置起：不启用的配置什么都不做、返回真。起来之后运行时置「受 IO 控制」（界面启停换型要先接管）
    bool start(const LineIoConfig& cfg, QString* pErr);
    // 20261018 ZJH 停：控制线全部输出写 0、停线程，关设备；运行时撤掉「受 IO 控制」那一份（幂等）
    void stop();
    bool    active() const { return m_pControl != nullptr; }   // 20261018 ZJH 在跑
    QString summary() const { return m_strSummary; }           // 20261018 ZJH 一句话（界面 tooltip：品牌、设备、路数）
    bool    linkOk() const;                                     // 20261018 ZJH 最近一拍读写成没成
    QString linkError() const;                                  // 20261018 ZJH 最近一次读写失败的原文
    // 20261018 ZJH 把运行时此刻的状态推给控制线（接 stateChanged）
    void pushStatus();
    // 20261018 ZJH 设计 R1：方案的 io 段用了与控制线同一台设备（同品牌、同设备名）就点名拒——两个句柄开同一张卡的行为取决于插件。
    // 没起（没启用）时不核。组合根接成装配前的检查（开机、换型、重装都过）与换型预检
    bool checkIoConflict(const QJsonObject& solutionIo, QString* pErr) const;
    vision::LineIoControl* controlForTest() { return m_pControl.get(); }   // 20261018 ZJH 只给用例
    // 20261018 ZJH Q13e 评审 S17：只给用例——断线报警的门槛换成 nMs、停掉 500 ms 的监视定时器（用例自己调 linkTickForTest 走拍）
    void setLinkLostMsForTest(int nMs);
    void linkTickForTest() { onLinkTick(); }   // 20261018 ZJH 只给用例：走一拍断线监视

signals:
    // 20261018 ZJH 读写断开连续超过 3 s（设计 R7：卡掉线、线缆、驱动）——组合根记一条报警；恢复时撤
    void linkLost(const QString& strWhy);   // 20261018 ZJH 断开超过 3 s 发一次；携带最近一次读写失败的原文
    void linkRestored();                    // 20261018 ZJH 报过断线之后又通了：发一次
    // 20261018 ZJH 一条 IO 命令没做成（本地拒的、运行时拒的、做了没成的）——IO 线没有错误码，原因只有这里；组合根进报警台账（界面线程发）
    void commandFailed(const QString& strWhy);

private:
    void onLinkTick();   // 20261018 ZJH 断线监视一拍

    QPointer<vision::LineRuntime>          m_pRuntime;             // 20261018 ZJH 产线运行时（借用）
    vision::IoPluginHost*                  m_pIoHost = nullptr;    // 20261018 ZJH IO 插件宿主（借用，可空）
    const QuartzIoVTable*                  m_pVtForTest = nullptr;  // 20261018 ZJH 用例给的函数表（空 = 经宿主）
    vision::LineResultHub*                 m_pHub = nullptr;       // 20261018 ZJH 结果汇集器（借用，可空）
    std::unique_ptr<vision::IoDevice>      m_pDevice;              // 20261018 ZJH 自己开的设备（常驻）——先建后拆
    std::unique_ptr<vision::LineIoControl> m_pControl;             // 20261018 ZJH 控制线（借设备）——后建先拆
    LineIoConfig                           m_cfg;                  // 20261018 ZJH 起来时的配置（核冲突用）
    QString                                m_strSummary;           // 20261018 ZJH 一句话
    QTimer*                                m_pLinkTimer = nullptr;  // 20261018 ZJH 断线监视（界面线程，500 ms）
    QElapsedTimer                          m_downClock;            // 20261018 ZJH 从什么时候开始断（无效 = 通着）
    bool                                   m_bLostReported = false;   // 20261018 ZJH 已经报过断线
    int                                    m_nLinkLostMs = 3000;      // 20261018 ZJH 连续断开多久报一次（设计 R7：3 s；用例可改）
    // 20261018 ZJH Q13e 评审 A-M2：启动代次——每次 start 加 1；投回界面线程的命令带着投递时的代次，对不上（停过 / 重起过）就回拒、不交运行时
    quint64                                m_nStartGen = 0;
};

}   // namespace quartz::app
