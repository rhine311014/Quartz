#pragma once
// 20260929 ZJH M9 C4b：设备窗口「工位」页绑定表的纯逻辑——从方案取行、把改过的行写回方案（先预检、再动真方案）。
// 不碰任何部件，单测覆盖（TestDeviceModels.cpp）
#include "Solution.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH 绑定表的一行（一个工位）
struct StationBindingRow {
    QString             strStation;
    QString             strCamera;                                    // 工位的第一台相机（空 = 无）；多相机工位只编第一台，其余原样保留
    vision::TriggerMode mode = vision::TriggerMode::Continuous;
    QString             strTriggerLine = QStringLiteral("Line0");     // 这台相机的硬触发线（相机级属性，显示与改的都是相机的）
    QString             strActivation = QStringLiteral("RisingEdge"); // 硬触发边沿
    int                 nDelayUs = 0;                                 // 触发延时 µs
    int                 nTimeoutMs = 500;                             // 软触发 / 硬触发等帧超时
    bool                bFileSource = false;                          // 文件 / 文件夹来源：不开相机、不能硬触发（界面据此提示）
    bool                bRemote = false;                              // 从机工位（executor 不是 local）：本机不装配，只读
    // 20260929 ZJH M9 C6d：IO 触发与结果输出（工位级）；多帧采集步数只读显示（步骤本身在方案 JSON 里配）
    QString             strIoDevice;                                  // IO 触发的设备（触发模式是 IO 触发时才用；空 = 没选）
    int                 nIoLine = 0;                                  // IO 触发的输入线（0 起）
    QString             strIoEdge = QStringLiteral("RisingEdge");     // IO 触发的沿
    QString             strOutputDevice;                              // 结果输出设备（空 = 不出结果信号）
    int                 nOkLine = -1;                                 // OK 脉冲线（-1 = 不接）
    int                 nNgLine = -1;                                 // NG 脉冲线（-1 = 不接）
    int                 nPulseMs = 50;                                // 结果脉冲宽度 ms
    int                 nCaptureSteps = 0;                            // 多帧采集步数（0 = 单帧）
};

QVector<StationBindingRow> bindingRowsOf(const vision::Solution& solution);

// 20260929 ZJH 应用：先在一份副本上改（绑定相机、触发、相机触发线）、查 Solution::bindingProblem——有问题**不动真方案**、返回问题说明；
// 没问题再逐项调真方案的写回接口（各自置脏、记审计）。从机行跳过。成功返回空串，*pnChanged = 真的改了几项（没变的不算）
QString applyBindingRows(vision::Solution* pSolution, const QVector<StationBindingRow>& rows, int* pnChanged);

// 20260929 ZJH 设备窗口相机列表列哪些名字：cameras 段里的全部（没工位用的也列——刚加入方案、还没绑工位的就是这样，要能先调参数），
// 加上本机相机来源工位引用着、没写进 cameras 段的（装配时按缺省模拟相机建）。从机工位本机不装配、文件来源工位不开相机：
// 它们引用的名字本机建不出相机，不列（与 SolutionAssembler::build 同口径），列出来只会显示成「模拟（缺省）· 未装配」误导人
QStringList deviceCameraNames(const vision::Solution& solution);

}
