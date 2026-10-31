#pragma once
// 20260929 ZJH M9 C6a：一台 IO / 光源设备的 C++ 包装（对插件函数表的薄封装，同 PluginCamera 之于相机插件）。
// 线程：open / close 只在控制线程调；读写输出、脉冲、光源、读输入可在任意线程调（插件按 IoAbi.h 约定线程安全）；
// 输入沿处理器在插件线程上调——处理器里不做重活，要么转发要么投递；换处理器与回调之间有锁，不会调到半个对象
#include "IoAbi.h"

#include <QMutex>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

namespace quartz::vision {

// 20261031 ZJH 一台 IO / 光源设备：对插件函数表的薄封装
class IoDevice {
public:
    // 输入沿：线号（0 起）、上升沿为真、主机单调时钟（回调到达那一刻，同相机帧口径）
    using EdgeHandler = std::function<void(int nLine, bool bRising, qint64 nTsUs)>;

    IoDevice(const QuartzIoVTable* pVt, const QString& strName);  // 20261031 ZJH 构造：记下函数表与设备名，并建插件句柄
    ~IoDevice();   // 关设备、毁插件句柄
    IoDevice(const IoDevice&) = delete;              // 20261031 ZJH 禁止拷贝：插件存着本对象的指针
    IoDevice& operator=(const IoDevice&) = delete;   // 20261031 ZJH 禁止拷贝赋值，理由同上

    QString     name() const { return m_strName; }   // 方案里 io.devices 的键
    QString     brand() const;                        // 20261031 ZJH 插件自报的品牌名
    QStringList enumerate() const;                    // 插件列出的设备名
    bool open(const QString& strDevice, QString* pErr);  // 20261031 ZJH 按设备名打开，失败时说清原因
    void close();  // 20261031 ZJH 关闭设备（可重复调）
    bool isOpen() const { return m_bOpen.load(); }       // 20261031 ZJH 是否已打开
    bool isConnected() const;  // 20261031 ZJH 打开着且插件说连着

    int  inputCount() const;   // 20261031 ZJH 输入线个数，插件不提供为 0
    int  outputCount() const;  // 20261031 ZJH 输出线个数，插件不提供为 0
    int  lightCount() const;   // 20261031 ZJH 光源通道个数，插件不提供为 0
    bool readInput(int nLine, bool* pOn, QString* pErr) const;         // 20261031 ZJH 读一条输入线的电平
    bool writeOutput(int nLine, bool bOn, QString* pErr);              // 20261031 ZJH 写一条输出线的电平
    bool readOutput(int nLine, bool* pOn, QString* pErr) const;        // 20261031 ZJH 读一条输出线当前的电平
    bool pulseOutput(int nLine, int nWidthMs, QString* pErr);          // 置位 nWidthMs 毫秒后复位，不阻塞
    bool setLight(int nChannel, int nLevel, QString* pErr);            // 0..QUARTZ_IO_LIGHT_MAX
    bool getLight(int nChannel, int* pLevel, QString* pErr) const;     // 20261031 ZJH 读一个光源通道的当前亮度
    bool strobe(int nChannel, int nWidthUs, QString* pErr);            // 20261031 ZJH 频闪一次，亮 nWidthUs 微秒

    void    setEdgeHandler(EdgeHandler fn);   // 任意时候可换；空 = 不要沿
    quint64 edgeCount() const { return m_nEdges.load(std::memory_order_relaxed); }   // 收到的沿总数（统计 / 用例）

private:
    static void onEdgeThunk(void* pUser, int nLine, int bRising);                    // 20261031 ZJH 插件回调输入沿的入口（静态转发）
    static void onLogThunk(void* pUser, int nLevel, const char* szText);             // 20261031 ZJH 插件日志的入口（静态转发）

    const QuartzIoVTable* m_pVt = nullptr;    // 20261031 ZJH 插件的函数表，不归本对象
    void*                 m_h = nullptr;      // 插件句柄（构造时 create，析构时 destroy）
    QString               m_strName;          // 20261031 ZJH 设备名（方案 io.devices 的键）
    QuartzIoHostApi       m_api{};            // 交给插件的回调表（open 时填好，插件存指针，所以放成员）
    std::atomic<bool>     m_bOpen{false};     // 20261031 ZJH 是否已打开（回调据此丢掉关闭过程中的沿）
    mutable QMutex        m_handlerMutex;     // 护 m_fnEdge
    EdgeHandler           m_fnEdge;           // 20261031 ZJH 输入沿处理器，空 = 不要沿
    std::atomic<quint64>  m_nEdges{0};        // 20261031 ZJH 收到的沿总数
};

}
