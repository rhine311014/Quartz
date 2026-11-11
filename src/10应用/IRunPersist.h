#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §1、修订 v2 R6–R10）：
// 装配器看得见的落盘出口接口。**纯虚、只有头文件**——SolutionAssembler.cpp 同时编进 quartz.exe、quartz_tests 与
// quartz_host.dll，接口不能带进 Qt6Sql；实现（PersistService）在 10应用/存储，由组合根注入。宿主不注入就不落盘。
//
// 装配器的调用顺序（控制线程，工位全停）：
//   build() 开头 beginAssembly(方案名) → 逐个本地工位 noteStation → 逐台新建的相机 noteCamera →
//   建相机时每台多配 inFlightReserve() 块池块（帧账里记一行「落盘出口在途」）→ setPublisher 时包一层 onRecord
#include "RunRecord.h"
#include <QString>
#include <QStringList>

namespace quartz::app {

// 20261031 ZJH 落盘出口的纯虚接口，实现由组合根注入
class IRunPersist {
public:
    virtual ~IRunPersist() = default;  // 20261031 ZJH 经接口指针删除实现对象时要虚析构

    // 20260927 ZJH 新一次装配开始：**等写图队列清空**再往下（工位已停，不会再有新图）。队列里一帧就钉住旧相机整块池 arena
    // （帧的 pKeepAlive 持的是整个池），不等的话新池已经分配、旧池还没放，峰值内存谁也没算过（评审 v2 R9）。超时照常往下并警告
    virtual void beginAssembly(const QString& strRecipe) = 0;
    // 20260927 ZJH 每个本地工位：是不是文件 / 文件夹来源；它消费的相机（超时记录没有帧，按它定来源）
    virtual void noteStation(const QString& strStation, bool bFileSource, const QStringList& lstCameras) = 0;
    // 20260927 ZJH 每台相机：是不是模拟（Sim / Fake 品牌）——定这台相机帧的来源标记与图进哪棵子树
    virtual void noteCamera(const QString& strCamera, bool bSimulated) = 0;
    // 20260927 ZJH 每台相机要给落盘出口预留几块池块（= 每相机在途上限 K）。只要装了出口就预留，不看模式与开关——
    // 模式现改现生效才不会撞「在途满」或抢池（评审 v2 R6）
    virtual int inFlightReserve() const = 0;
    // 20260927 ZJH 工位线程上调：**绝不阻塞、绝不抛**（装配器的包装层还会再兜一层 catch(...)）
    virtual void onRecord(const vision::RunRecord& rec) = 0;
    // 20261111 ZJH 多路存图：多图像源（文件 / 文件夹）工位登记「路」的帧标签（routeFrameTag，流程顺序）。出口按它给每一路定固定的文件名后缀序号
    // （第一路 = 0、第二路 = 1…），某一路这一拍没图时其余路的后缀不变。相机工位不必登记（出口用 noteStation 给的相机表）。
    // 缺省什么都不做，老的实现与用例里的假出口不受影响。beginAssembly 之后调
    virtual void noteStationRoutes(const QString& strStation, const QStringList& lstRouteTags) { Q_UNUSED(strStation); Q_UNUSED(lstRouteTags); }
};

}
