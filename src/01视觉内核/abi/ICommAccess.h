#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>
#include <QtGlobal>
namespace quartz::abi {
// 20260902 ZJH 算子访问通信的只读接口，实现在主程序（CommPool），算子看不见实现类（spec §5.7）。
// 20260913 ZJH M4-P4：实现来了——`src/04通信/CommPool`，由 SolutionAssembler 按方案 comm 段建好后
// 注入 RunContext::pComm。算子按通道名寻址，看不见通道是主站还是从站
class ICommAccess {
public:
    virtual ~ICommAccess() = default;
    virtual bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) = 0;
    // 20260913 ZJH M4-P4：字节通道，「发送结果」算子用（A-42）。按上面那条规矩**追加在末尾**，
    // `kAbiVersion` 保持 2 不动——算子是本接口的**调用方**而非实现方，尾部追加不改变既有两个方法的
    // vtable 偏移，已编译的算子 DLL 照旧可用。同款先例见 ICalibView.h 的标定线追加。
    // 架构线若判定要升版，改一个常量即可，本线无异议
    virtual bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) = 0;
    // 新虚函数只准追加在末尾
};
}
