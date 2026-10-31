#pragma once
// 20261014 ZJH Q11b-T1 一台运动控制器的 C++ 包装（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §2，裁定 Q11b-R2）——
// 对插件函数表的薄封装，同 IoDevice 之于 IO 插件。线程：open / close 只在控制线程调；其余可在任意线程调（插件按 MotionAbi.h 约定线程安全）。
// 失败一律带设备名把插件原话说成一句；轴号先在这里核一遍（插件也会核），报错口径统一。
// 20261014 ZJH Q11b 评审 A-I3：close 与别的线程正在进行的插件调用不重叠——每次调插件记在途计数；close 先挡新调用、再等在途归零（有上限），
//   等不到（某条线程卡死在插件里，比如被强杀的工位线程拿着插件内部的锁）就把设备标成「中毒」：之后不再调插件、不 close / destroy，记 Fatal——
//   宁可漏一个句柄，也不让界面线程在 close 里永久挂死（同 StationRunner 的中毒）。
// 20261014 ZJH Q11b 评审 A-S2（裁定 Q11b-R10）：手动停止锁存在宿主侧（插件不知道）——置位期间 moveAbs 一律拒并说怎么解除；
//   读位置、读状态、中止、复位照常。由装配器按设备名置 / 清（跨重装保留），设备窗口「停止」置、「解除停止」清
#include "MotionAbi.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>

namespace quartz::vision {

// 20261031 ZJH 一台运动控制器：对插件函数表的薄封装，带在途计数与手动停止锁存
class MotionDevice {
public:
    MotionDevice(const QuartzMotionVTable* pVt, const QString& strName);   // 20261014 ZJH 构造时 create 插件句柄
    ~MotionDevice();                                                       // 20261014 ZJH 关设备、毁插件句柄；中毒了两样都跳过
    MotionDevice(const MotionDevice&) = delete;      // 20261031 ZJH 禁止拷贝：插件存着本对象的指针
    MotionDevice& operator=(const MotionDevice&) = delete;                 // 20261031 ZJH 禁止拷贝赋值，理由同上

    QString     name() const { return m_strName; }   // 20261014 ZJH 方案里 motion.devices 的键
    QString     brand() const;                        // 20261014 ZJH 插件自报的品牌
    QStringList enumerate() const;                    // 20261014 ZJH 插件列出的设备名
    bool open(const QString& strDevice, QString* pErr);   // 20261014 ZJH 打开（已开着返回真；中毒了拒）
    // 20261014 ZJH 关：挡新调用 → 等在途调用归零（≤ closeWaitMs）→ 插件 close（插件中止本句柄下发过的轴）。等不到 = 中毒（见文件头）
    void close();
    bool isOpen() const { return m_bOpen.load(); }        // 20261014 ZJH 开着没有
    bool isConnected() const;                             // 20261014 ZJH 开着且插件说连着
    bool isPoisoned() const { return m_bPoisoned.load(); }   // 20261014 ZJH 评审 A-I3 中毒了（不再调插件）
    void setCloseWaitMs(int nMs) { m_nCloseWaitMs = nMs < 1 ? 1 : nMs; }   // 20261014 ZJH 评审 A-I3 关闭时等在途调用的上限（缺省 3000 ms；用例缩短）

    // 20261014 ZJH 评审 A-S2 手动停止锁存（见文件头）
    void setHeld(bool bHeld) { m_bHeld.store(bHeld); }
    bool isHeld() const { return m_bHeld.load(); }  // 20261031 ZJH 手动停止是否锁着

    int     axisCount() const;           // 20261014 ZJH 轴数（没打开 = 0）
    QString axisName(int nAxis) const;   // 20261014 ZJH 轴名（插件不给或失败 = 空串）
    bool canHalt() const;                // 20261014 ZJH 插件有中止
    bool canResetFault() const;          // 20261014 ZJH 插件有复位故障

    // 20261014 ZJH 下发绝对目标（不阻塞；插件返回前清这几根轴的到位）。轴号与目标一一对应；手动停止锁着时拒
    bool moveAbs(const QVector<int>& vecAxes, const QVector<double>& vecTargets, QString* pErr);
    // 20261014 ZJH 实际位置。评审 A-I6：缓冲预填 NaN——插件漏填的轴落进调用方的「不是有限数」拒绝，不当 0 用
    bool readPos(const QVector<int>& vecAxes, QVector<double>* pOut, QString* pErr) const;
    // 20261014 ZJH 这几根轴合起来的状态（QUARTZ_MOTION_ST_*）与故障码（故障位为 1 时有效）
    bool status(const QVector<int>& vecAxes, unsigned int* pFlags, int* pFaultCode, QString* pErr) const;
    bool halt(const QVector<int>& vecAxes, QString* pErr);         // 20261014 ZJH 中止（不续走）
    bool resetFault(const QVector<int>& vecAxes, QString* pErr);   // 20261014 ZJH 复位故障

private:
    // 20261014 ZJH 评审 A-I3 在途调用的守卫：进得去（没在关、没中毒）才调插件，出作用域减计数
    class CallGuard {
    public:
        explicit CallGuard(const MotionDevice* pDev);  // 20261031 ZJH 构造：先记在途，在关或中毒就不进（计数还回去）
        ~CallGuard();                       // 20261031 ZJH 析构：进来过就减在途计数
        CallGuard(const CallGuard&) = delete;          // 20261031 ZJH 禁止拷贝：拷出来会多减一次计数
        CallGuard& operator=(const CallGuard&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上
        bool ok() const { return m_bOk; }   // 20261014 ZJH 进来了
    private:
        const MotionDevice* m_pDev;   // 20261014 ZJH 哪台
        bool                m_bOk;    // 20261014 ZJH 进来了没有
    };

    // 20261014 ZJH 调插件之前的公共检查：中毒 / 在关 / 没打开 / 插件没这个函数——说成一句返回真（不能调）
    bool blocked(const CallGuard& guard, bool bHasFn, const char* szWhat, QString* pErr) const;
    // 20261014 ZJH 评审 A-I3 挡新调用、等在途调用归零（≤ m_nCloseWaitMs）；等不到就中毒、记 Fatal，返回假
    bool quiesce();
    bool checkAxes(const QVector<int>& vecAxes, const char* szWhat, QString* pErr) const;   // 20261014 ZJH 轴号非空且在范围里
    static void onLogThunk(void* pUser, int nLevel, const char* szText);                     // 20261014 ZJH 插件日志转进 Quartz 日志

    const QuartzMotionVTable* m_pVt = nullptr;   // 20261014 ZJH 函数表（宿主登记的，进程内常驻）
    void*                     m_h = nullptr;     // 20261014 ZJH 插件句柄（构造时 create，析构时 destroy）
    QString                   m_strName;         // 20261014 ZJH 设备名（方案里的键）
    QuartzMotionHostApi       m_api{};           // 20261014 ZJH 交给插件的回调表（open 时填好，插件存指针，所以放成员）
    std::atomic<bool>         m_bOpen{false};    // 20261014 ZJH 开着没有
    std::atomic<bool>         m_bClosing{false};   // 20261014 ZJH 评审 A-I3 正在关（挡新调用）
    std::atomic<bool>         m_bPoisoned{false};  // 20261014 ZJH 评审 A-I3 中毒（关闭时等不到在途调用返回）
    mutable std::atomic<int>  m_nInFlight{0};      // 20261014 ZJH 评审 A-I3 在途的插件调用数
    std::atomic<bool>         m_bHeld{false};      // 20261014 ZJH 评审 A-S2 手动停止锁存
    int                       m_nCloseWaitMs = 3000;   // 20261014 ZJH 评审 A-I3 关闭时等在途调用的上限（ms）
};

}
