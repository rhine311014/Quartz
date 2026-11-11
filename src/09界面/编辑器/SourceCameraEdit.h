// 20261026 ZJH P2-c3 工具流程面板「图像源」页就地改相机（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md「c3」）：
// 曝光、增益这类即时参数在页上改了就生效——现读相机此刻的值 → 下发给相机 → 写进方案 → 登记一步撤销（撤销 = 旧值下发、方案里放回）。
// 与设备窗口同一个合并键（cam/<相机>/<键>）：两边连着拖同一个参数 1 s 内合成一步。不碰界面，纯逻辑（用例在只有 QCoreApplication 的进程里钉）。
// 只管「相机开着、方案里有这台」的即时参数：相机没开（只能写方案、下次打开生效）的那一种在设备窗口改（页上灰着、说去哪改）
#pragma once

#include "ICamera.h"   // 20261026 ZJH vision::FeatureInfo（相机参数的当前值与范围）
#include "Station.h"   // 20261103 ZJH U5：vision::TriggerMode（图像源页改触发）

#include <QString>
#include <functional>

namespace quartz::vision {
class Solution;   // 20261026 ZJH 方案（相机参数的方案值在 cameras 段）
}

namespace quartz::ui {

class UndoSession;   // 20261026 ZJH 方案会话的撤销栈

// 20261026 ZJH 页上改相机用的钩子（组合根给，接装配器；与设备窗口的 fnFeatureInfo / fnApplyLive 同一份）
struct SourceCameraHooks {
    // 20261026 ZJH 读相机此刻的参数（值、范围、读写）；相机没开 / 不认这个键返回假
    std::function<bool(const QString& strCamera, const QString& strKey, vision::FeatureInfo* pOut, QString* pErr)> fnFeatureInfo;
    // 20261026 ZJH 在线下发一个即时参数（写相机并进重连回放副本、对位基线跟着换）
    std::function<bool(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr)> fnApplyLive;
    // 20261026 ZJH 「去标定…」：打开这个工位的标定（像素当量是工位一份）；组合根走运行画面标定入口那两道闸
    // 20261111 ZJH P4：带上要标的相机（每台相机各自一份标定；空 = 单相机工位 / 主相机）
    std::function<void(const QString& strStation, const QString& strCamera)> fnOpenCalib;
    // 20261026 ZJH 这个工位标定的像素当量（mm/px；0 = 没标定 / 工位没装起来）
    // 20261111 ZJH P4：按相机取（每台相机各自一份标定）
    std::function<double(const QString& strStation, const QString& strCamera)> fnMmPerPixel;
    // 20261111 ZJH 两层共存：工位标定的一句状态说明（比例 X ≠ Y 的两个值 / 内参与映射叠用中 / 映射没和内参叠用 / 映射要重做；没有要说的返回空）。没给 = 不显示
    std::function<QString(const QString& strStation, const QString& strCamera)> fnCalibNote;   // 20261111 ZJH P4：按相机取
    // 20261026 ZJH 撤 / 重做换回了相机参数之后叫（编辑器借它刷新页面、喊设备窗口跟上；组合根不用给）
    std::function<void(const QString& strCamera)> fnAfterPut;
    // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：改工位相机表（加 / 移除相机），顺带把一个图像源改读某台（strNode 空 = 不改；strNodeCamera 空 = 第一台）。
    // 组合根走 app::setStationCamerasOnLine（产线闸 → 方案里没有的记成模拟相机 → 换表 → 整份重装 → 重铺）；撤销步由编辑器在调用前后取快照登记。
    // 交回真 = 已改（*pWhy 非空时是告警）；假 = 没改、*pWhy 写原因。没给 = 页上的加 / 移除灰着
    std::function<bool(const QString& strStation, const QStringList& lstCameras, const QString& strNode, const QString& strNodeCamera, QString* pWhy)> fnSetStationCameras;
    // 20261103 ZJH U5（11-02 裁定）：改工位的触发方式——组合根走 app::setStationTriggerOnLine（产线闸 → 绑定预检 → 写方案 → 整份重装 → 重铺），
    // 同设备页写的那一处；撤销步由编辑器在调用前后取快照登记。返回同上；没给 = 页上的「触发」灰着
    std::function<bool(const QString& strStation, vision::TriggerMode mode, QString* pWhy)> fnSetStationTrigger;
    // 20261104 ZJH P3a（设计 §4 P3「等帧超时进右栏」）：改工位的等帧超时（毫秒）——组合根走 app::setStationTimeoutOnLine（产线闸 → 写方案 → 整份重装 → 重铺），
    // 同设备页工位表写的那一处；撤销步由编辑器在调用前后取快照登记。返回同上；没给 = 右栏那一行改了说原因、不写
    std::function<bool(const QString& strStation, int nTimeoutMs, QString* pWhy)> fnSetStationTimeout;
};

// 20261026 ZJH 改一个即时相机参数（曝光 / 增益）。顺序同设备窗口：相机先收、再写方案（相机不收就不改方案，免得两边对不上）；
// pSession 非空才登记撤销（调用方按调机态 / 不在撤销途中决定给不给）。strLabel = 步名里的参数名（「曝光」）。
// 交回做成了没有；*pMsg 写给页脚的一句（做成：生效值；没做成：原因）
bool writeSourceCameraFeature(vision::Solution& sol, UndoSession* pSession, const SourceCameraHooks& hooks, const QString& strCamera,
                              const QString& strKey, const QString& strValue, const QString& strLabel, QString* pMsg);

// 20261026 ZJH 方案里这台相机这个键的值（文本；没写 = 空）
QString solutionCameraFeature(const vision::Solution& sol, const QString& strCamera, const QString& strKey);

// 20261026 ZJH 评审 I1：两个参数值是不是同一个（都是数按数比——「8000.0000」与「8000」算同一个；否则按文本）
bool sameFeatureValue(const QString& a, const QString& b);

}   // namespace quartz::ui
