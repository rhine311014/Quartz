#pragma once
// 20260927 ZJH ③ P2（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：试跑通信的组合根接线。
// 07适配层 的 ICommDryRun（界面库只认这个接口）与 04通信 的 CommDryRun（走产线那几行代码的校验）互不认识，
// 只有组合根同时看得见两边——这里把后者包成前者；再加上「试跑真发」要用的试跑自有真通道池。
//
// 试跑自有池为什么不借产线那一个：产线池在产线停着时是停过的（主站停后要重建才起得来），产线跑着时又不该让试跑插进去发；
// 自己建一个只含**能主动去连的主站**的池（tcpClient / serial），从站与监听型主站一律不建——开监听会与产线抢端口。
// 连接超时钳到 ≤2000 ms：与 MasterChannel 把请求超时钳到 2000 同一个理由（WorkerHost::stop 缺省只等 3000，
// 卡在一次连接里的通道线程会被强制终止并记 Fatal）；开关打开时是在界面线程上同步起池，这个钳位也把最坏等待压住
#include "CommPool.h"
#include "TrialComm.h"

#include <QJsonObject>
#include <QString>

#include <memory>

namespace quartz::app {

// 按方案的 comm 段造一份试跑校验件（每次试跑请求新建一份）。comm 段为空也给一份零通道的：报「没有定义任何通道」，与产线同文；
// comm 段解析失败时，每个调用都报「方案 comm 段有误：…」
std::shared_ptr<ui::ICommDryRun> makeCommDryRun(const QJsonObject& commSection);

// 试跑自有的真通道池：只建能主动去连的主站、连接超时钳到 ≤2000 ms，建好即 startAll（等首连）。
// 一条这样的通道都没有、配置有误、起不来时返回空并写 pErr
std::shared_ptr<comm::CommPool> openTrialLivePool(const QJsonObject& commSection, QString* pErr);

// 试跑池的状态一句话：「主站 N 条 / 已连 M 条」，没连上的点名；pbAllConnected 回填是否全连上
// 20260930 ZJH P6f：bForAudit 真 = 审计用的中文原文（裁定 P6-g）；假 = 当前界面语言（芯片 / 提示条）
QString trialLivePoolStatus(const comm::CommPool& pool, bool* pbAllConnected = nullptr, bool bForAudit = false);

}   // namespace quartz::app
