#pragma once
#include <QByteArray>
#include <QCoreApplication>   // 20261011 ZJH Q2d：缺省实现的说明文字
#include <QString>
#include <QVector>
#include <QtGlobal>
namespace quartz::abi {
// 20260902 ZJH 算子访问通信的只读接口，实现在主程序（CommPool），算子看不见实现类（spec §5.7）。
// 20260913 ZJH M4-P4：实现来了——`src/04通信/CommPool`，由 SolutionAssembler 按方案 comm 段建好后
// 注入 RunContext::pComm。算子按通道名寻址，看不见通道是主站还是从站
class ICommAccess {
public:
    virtual ~ICommAccess() = default;  // 20261031 ZJH 虚析构：经接口指针销毁实现类
    virtual bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;  // 20261031 ZJH 从指定通道的起始地址读 nCount 个字
    virtual bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) = 0;      // 20261031 ZJH 往指定通道的起始地址写一串字
    // 20260913 ZJH M4-P4：字节通道，「发送结果」算子用（A-42）。按上面那条规矩**追加在末尾**，
    // `kAbiVersion` 不动——算子是本接口的**调用方**而非实现方，尾部追加不改变既有两个方法的
    // vtable 偏移，已编译的算子 DLL 照旧可用。同款先例见 ICalibView.h 的标定线追加。
    // 架构线若判定要升版，改一个常量即可，本线无异议
    virtual bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) = 0;
    // 20261011 ZJH Q2d：触发**本机**另一个工位按件号 nPartNo 跑一轮（内置工具「触发工位」用）。**尾部追加、带缺省实现**：
    // 已有的实现（通信池、试跑替身、用例假件）不必改；调用方只有内置工具（与宿主同一次编译），不会有新调用方撞旧宿主——
    // 同 sendBytes 的规矩，`kAbiVersion` 不动。缺省 = 这个宿主不支持（返回假、写原因）
    virtual bool triggerStation(const QString& strStation, quint64 nPartNo, QString* pErr) {
        (void)strStation;  // 20261031 ZJH 缺省实现用不到参数，显式丢弃以免未用告警
        (void)nPartNo;     // 20261031 ZJH 同上，丢弃件号参数
        if (pErr) *pErr = QCoreApplication::translate("quartz::abi::ICommAccess", "这个运行环境不支持触发工位");  // 20261031 ZJH 调用方要原因就写上「不支持」
        return false;      // 20261031 ZJH 缺省一律失败：这个宿主不支持触发工位
    }
    // 新虚函数只准追加在末尾
};
}
