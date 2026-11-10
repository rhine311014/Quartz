#pragma once
// ============================================================================
// 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写在工具面板上的纯逻辑（QCoreApplication 里测，见 TestToolWorkspaceRows.cpp）——
//   · 通道下拉的候选：方案 comm 段里能读写寄存器的通道（口径同 10应用 asmWordChannels：去掉 ascii / text 协议）；
//   · 新建 PLC 通道：协议表（显示名、网口 / 串口、缺省端口、有没有站号）、缺省名字（PLC1 起自增不撞名）、写进 comm.channels 的 JSON（形状照 CommConfig::toJson）、
//     校验（先过组合根注入的 CommConfig::fromJson，不过再点名哪一项）；
//   · 输出分配表的摘要「N 项 · D起–D止」与每行占的地址（地址跨度按 abi/PlcRows.h，与运行期同口径）。
// 09 不能包含 04 / 10 的头（源码规则）：comm 段只读通道名与协议类型这两个键，校验经注入的函数（20261102 ZJH 原来引的先例 对位页/AlignPageModel 随删 BV 删除）
// ============================================================================
#include "PlcRows.h"   // 20261101 ZJH 分配表的行模型与地址跨度（abi，与运行期同口径）

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::ui {

inline constexpr const char* kPlcWriteType = "PlcWrite";   // 20261101 ZJH PLC 写的类型名（插件登记的名字）
inline constexpr const char* kPlcReadType = "PlcRead";     // 20261101 ZJH PLC 读的类型名

bool isPlcTool(const QString& strType);   // 20261101 ZJH 是不是 PLC 读 / 写（通道格改下拉的两个工具）
inline constexpr const char* kSendResultType = "SendResult";   // 20261101 ZJH 发送结果的类型名
bool isSendTool(const QString& strType);  // 20261101 ZJH P2 追加：是不是发送结果（通道格同样改下拉，候选是能发报文的通道）
// 20261101 ZJH P2 追加：方案 comm 段里「发送结果」能发报文的通道名（ASCII 模板 / 文本协议；寄存器协议发出去是乱码，从站不发字节）
QStringList sendChannels(const QJsonObject& comm);

// 20261101 ZJH 方案 comm 段里能读写寄存器的通道名（按配置顺序；空名跳过；ascii / text 协议不算——它们只收发文本）
QStringList plcWordChannels(const QJsonObject& comm);
// 20261101 ZJH 通道格上写的字：空 = 「点这里选」；不在候选里（老方案手填的）照样写名字并标「（方案里没有这个通道）」
QString plcChannelShown(const QString& strValue, const QStringList& lstChannels);

QString plcAddrText(int nStart, int nWords);                      // 20261101 ZJH 一段地址：一个字写「D100」，多个字写「D101–D102」
QString plcRowsSummary(const QString& strRowsJson, int nStart);   // 20261101 ZJH 分配表摘要：空表「点这里选要写的结果」，有内容「N 项 · D起–D止」，读不了也不露原文
QStringList plcFormats();                                         // 20261101 ZJH 格式的取值（u16 / s16 / u32 / s32 / f32，按这个顺序）
QString plcFormatText(const QString& strFormat);                  // 20261101 ZJH 格式的中文说明（「32 位整数」）；认不出的写「不认识的格式：原文」
QString plcOrderText(const QString& strOrder);                    // 20261101 ZJH 字序的中文说明（「高位字在前」）

// 20261101 ZJH 新建 PLC 通道能选的一种协议
struct PlcProtocolInfo {
    QString strType;        // 20261101 ZJH comm 段里的协议类型（modbusTcp / mc3e / pcLink / modbusRtu）
    QString strText;        // 20261101 ZJH 显示名（Modbus TCP / 三菱 MC 3E ……）
    bool bSerial = false;   // 20261101 ZJH 走串口（给串口名、波特率）；假 = 走网口（给 IP、端口）
    int nDefaultPort = 0;   // 20261101 ZJH 网口协议的缺省端口（串口为 0）
    bool bUnit = false;     // 20261101 ZJH 有站号 / 单元号（Modbus 才有）
    // 20261110 ZJH 走三菱 MELSEC 板卡（CC-Link IE 控制网，给通道号、网络号、站号）；这一种的 strType 是界面自己的键 "melsecBoard"，
    // 写进 comm 段时传输 = melsecBoard、协议 = mc3e（见 plcChannelJson）
    bool bBoard = false;
};
QVector<PlcProtocolInfo> plcProtocols();             // 20261101 ZJH 能选的协议（CommConfig 支持、能读写寄存器、主站能主动去连的）
PlcProtocolInfo plcProtocolOf(const QString& strType);   // 20261101 ZJH 按类型取一种（不认识 = 第一种）

// 20261101 ZJH 新建 PLC 通道对话框的表单
struct PlcChannelForm {
    QString strName;                                   // 20261101 ZJH 通道名（工具按它寻址，全表唯一）
    QString strProtocol = QStringLiteral("modbusTcp");  // 20261101 ZJH 协议类型
    QString strHost;                                   // 20261101 ZJH 网口：PLC 的 IP
    int nPort = 502;                                   // 20261101 ZJH 网口：端口
    int nUnitId = 1;                                   // 20261101 ZJH Modbus：站号 / 单元号
    QString strSerialPort;                             // 20261101 ZJH 串口：串口名（COM3）
    int nBaud = 9600;                                  // 20261101 ZJH 串口：波特率
    int nBoardChannel = 151;                           // 20261110 ZJH 板卡：通道号（151 = CC-Link IE 控制网第 1 块板卡）
    int nBoardNetwork = 1;                             // 20261110 ZJH 板卡：PLC 所在的网络号
    int nBoardStation = 1;                             // 20261110 ZJH 板卡：PLC 的站号
};
QString nextPlcChannelName(const QJsonObject& comm);                                 // 20261101 ZJH 缺省名字：PLC1 起自增，跟方案里任何通道都不撞名
QJsonObject plcChannelJson(const PlcChannelForm& form);                             // 20261101 ZJH 表单 → comm.channels 里的一条（形状照 CommConfig::toJson）
QJsonObject commWithChannel(const QJsonObject& comm, const QJsonObject& channel);   // 20261101 ZJH comm 段末尾加一条通道（别的键原样）
QString plcChannelSummary(const PlcChannelForm& form);                             // 20261101 ZJH 一句话说这条通道（「Modbus TCP 192.168.0.10:502」）

// 20261101 ZJH 校验 comm 段的函数（组合根注入 CommConfig::fromJson；用例同样注入它）：过了交回真，不过把原因写进 *pErr
using CommCheckFn = std::function<bool(const QJsonObject& comm, QString* pErr)>;
// 20261101 ZJH 新建前的校验：先用 fnCheck 校验「加上这一条之后的 comm 段」，过了 = 空串；不过就点名哪一项（*pField = name / host / port / unit / serial / baud，
// 认不出是哪一项 = 空、话里带校验原文）。fnCheck 没接 = 不能建（说一句）
// 20261110 ZJH 板卡多三项：boardChannel / boardNetwork / boardStation
QString plcChannelProblem(const PlcChannelForm& form, const QJsonObject& comm, const CommCheckFn& fnCheck, QString* pField);

}  // namespace quartz::ui
