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

class IoDevice {
public:
    // 输入沿：线号（0 起）、上升沿为真、主机单调时钟（回调到达那一刻，同相机帧口径）
    using EdgeHandler = std::function<void(int nLine, bool bRising, qint64 nTsUs)>;

    IoDevice(const QuartzIoVTable* pVt, const QString& strName);
    ~IoDevice();   // 关设备、毁插件句柄
    IoDevice(const IoDevice&) = delete;
    IoDevice& operator=(const IoDevice&) = delete;

    QString     name() const { return m_strName; }   // 方案里 io.devices 的键
    QString     brand() const;
    QStringList enumerate() const;                    // 插件列出的设备名
    bool open(const QString& strDevice, QString* pErr);
    void close();
    bool isOpen() const { return m_bOpen.load(); }
    bool isConnected() const;

    int  inputCount() const;
    int  outputCount() const;
    int  lightCount() const;
    bool readInput(int nLine, bool* pOn, QString* pErr) const;
    bool writeOutput(int nLine, bool bOn, QString* pErr);
    bool readOutput(int nLine, bool* pOn, QString* pErr) const;
    bool pulseOutput(int nLine, int nWidthMs, QString* pErr);          // 置位 nWidthMs 毫秒后复位，不阻塞
    bool setLight(int nChannel, int nLevel, QString* pErr);            // 0..QUARTZ_IO_LIGHT_MAX
    bool getLight(int nChannel, int* pLevel, QString* pErr) const;
    bool strobe(int nChannel, int nWidthUs, QString* pErr);

    void    setEdgeHandler(EdgeHandler fn);   // 任意时候可换；空 = 不要沿
    quint64 edgeCount() const { return m_nEdges.load(std::memory_order_relaxed); }   // 收到的沿总数（统计 / 用例）

private:
    static void onEdgeThunk(void* pUser, int nLine, int bRising);
    static void onLogThunk(void* pUser, int nLevel, const char* szText);

    const QuartzIoVTable* m_pVt = nullptr;
    void*                 m_h = nullptr;      // 插件句柄（构造时 create，析构时 destroy）
    QString               m_strName;
    QuartzIoHostApi       m_api{};            // 交给插件的回调表（open 时填好，插件存指针，所以放成员）
    std::atomic<bool>     m_bOpen{false};
    mutable QMutex        m_handlerMutex;     // 护 m_fnEdge
    EdgeHandler           m_fnEdge;
    std::atomic<quint64>  m_nEdges{0};
};

}
