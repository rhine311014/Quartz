#pragma once
// 20260929 ZJH M9 C4b：设备窗口「工位」页绑定表的纯逻辑——从方案取行、把改过的行写回方案（先预检、再动真方案）。
// 不碰任何部件，单测覆盖（TestDeviceModels.cpp）
#include "Solution.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH 绑定表的一行（一个工位）
struct StationBindingRow {
    QString             strStation;  // 20261031 ZJH 工位名（行的键）
    QString             strCamera;                                    // 工位的第一台相机（空 = 无）；多相机工位只编第一台，其余原样保留
    vision::TriggerMode mode = vision::TriggerMode::Continuous;       // 20261031 ZJH 工位触发模式
    QString             strTriggerLine = QStringLiteral("Line0");     // 这台相机的硬触发线（相机级属性，显示与改的都是相机的）
    QString             strActivation = QStringLiteral("RisingEdge");  // 硬触发边沿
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
    // 20261014 ZJH Q10a 评审 B-M6：硬触发同步的同步线（只读显示；在装配向导「相机同步」里改）
    QString             strSyncDevice;
    int                 nSyncLine = 0;  // 20261031 ZJH 同步线号
};

QVector<StationBindingRow> bindingRowsOf(const vision::Solution& solution);  // 20261031 ZJH 方案里每个工位出一行，按方案顺序

// 20261013 ZJH Q10a-T6 绑定表触发模式下拉列哪几项（顺序即下拉顺序；DeviceWindow 按它填）：连续 / 软触发 / 硬触发总列；
// 通信只在本来就是它时列（还没接上）；IO 触发在方案里有 IO 设备（bOfferIo）或本来就是它时列；
// 硬触发同步只在本来就是它时列——位置工位按装配向导的「相机同步」生成（裁定 Q10a-R8），这里改不了，列出来只为看清现状、应用时不被改丢；
// 20261014 ZJH Q10a 评审 B-I4：本来就是硬触发同步时只列它一项（原来还能改成连续 / 软 / 硬 / IO，装配定义仍说硬触发同步、向导拉不回来）
QVector<vision::TriggerMode> bindingModeChoices(vision::TriggerMode current, bool bOfferIo);

// 20260929 ZJH 应用：先在一份副本上改（绑定相机、触发、相机触发线）、查 Solution::bindingProblem——有问题**不动真方案**、返回问题说明；
// 没问题再逐项调真方案的写回接口（各自置脏、记审计）。从机行跳过。成功返回空串，*pnChanged = 真的改了几项（没变的不算）
QString applyBindingRows(vision::Solution* pSolution, const QVector<StationBindingRow>& rows, int* pnChanged);

// 20260929 ZJH 设备窗口相机列表列哪些名字：cameras 段里的全部（没工位用的也列——刚加入方案、还没绑工位的就是这样，要能先调参数），
// 加上本机相机来源工位引用着、没写进 cameras 段的（装配时按缺省模拟相机建）。从机工位本机不装配、文件来源工位不开相机：
// 它们引用的名字本机建不出相机，不列（与 SolutionAssembler::build 同口径），列出来只会显示成「模拟（缺省）· 未装配」误导人
QStringList deviceCameraNames(const vision::Solution& solution);

// ---- 20261004 ZJH 用户 10-04「相机加入方案显示未装配」：加入方案时一步绑到工位（方案 A）----
// 装配器按工位建相机：没绑到本机相机来源工位的相机不会被打开，设备窗口里显示「未装配」、预览与读写参数都用不了。
// 「加入方案」之后紧接着问「绑到哪个工位」，选了就绑、图像源是文件 / 文件夹的一并改成相机取图、再重装

// 「绑到哪个工位」的一个候选
struct BindChoice {
    QString strStation;          // 工位名
    QString strCurrentCamera;    // 它现在的第一台相机（空 = 没绑）
    bool    bFileSource = false;  // 图像源是文件 / 文件夹：绑这台相机会一并改成相机取图（选项文字要说出来）
};
// 本机工位按方案里的顺序（从机工位本机不装配，绑了也不开，不列）
QVector<BindChoice> bindChoicesOf(const vision::Solution& solution);

// 绑定之前的样子——绑上之后重装失败（相机打不开：网络不通、被占用）要退回去，不能把一份能跑的方案留成跑不起来的
struct BindUndo {
    QString     strStation;      // 绑的是哪个工位（空 = 什么都没改，无须退）
    QStringList lstOldCameras;   // 绑之前的相机列表
    QString     strOldSource;    // 绑之前第一个图像源节点的来源（file / folder）；空 = 没改来源
};

// 把相机绑成工位的第一台相机（其余原样保留）；图像源是文件 / 文件夹时一并改成相机取图（Solution::useCameraSource）。
// 先在副本上预检（Solution::bindingProblem，与工位页「应用」同一道关），有问题真方案一点不动、返回问题说明；
// 成功返回空串（置脏、记审计），pUndo 给了就填上绑之前的样子
QString bindCameraToStation(vision::Solution* pSolution, const QString& strCamera, const QString& strStation, BindUndo* pUndo = nullptr);
// 退回绑之前：相机列表与图像源来源各写回原值（各记一笔审计）。undo.strStation 为空时什么都不做。成功返回空串
QString undoBindCamera(vision::Solution* pSolution, const BindUndo& undo);

// 相机为什么没被装配——设备窗口相机列表「未装配」后面跟的原因。空串 = 有本机相机来源工位在用它（装配器会建它，没装配是还没重装）；
// 否则是一句原因：没绑到工位 / 绑的工位图像源是文件或文件夹 / 只有从机工位在用
QString cameraIdleReason(const vision::Solution& solution, const QString& strCamera);

}
