#pragma once
// ============================================================================
// 20261011 ZJH Q2e 新建装配工位向导与组合根之间的钩子（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §5）。
//
// 分层同 AssemblyHooks：本头只含装配库的数据头，不含组合根（10应用）的任何东西；钩子由组合根（main.cpp）注入。
// 任何一个为空：向导里对应的功能如实说「没接上」，不崩。线程：全部钩子只在界面线程上调。
// 新建 / 删除 / 改设置都会整份重装（组合根那一跳：任一装配工位动作进行中拒）；返回真 = 已进方案，*pErr 非空时是附带的告警
// ============================================================================
#include "AssemblyDef.h"     // assembly::AssemblyDef、AsmSlot
#include "AssemblyHooks.h"   // AsmStatusView（标定、试跑看状态）
#include "AsmTypes.h"        // assembly::AsmRole、AsmAction
#include "AsmAutoTune.h"     // 20261012 ZJH Q5-T7：一键调优的汇总
#include "AsmVars.h"         // 20261026 ZJH P2-g3 设基准：引擎变量快照（基准、最近一拍的对象）
#include "Flow.h"            // 20261109 ZJH 对位 Mark 工具链：读位置工位的流程
#include <QImage>            // 20261104 ZJH P5-2 Mark 卡的小图
#include <QSize>             // 20261026 ZJH P2-g3「用图像中心」：图幅

#include <QString>       // 工位名
#include <QStringList>   // 相机名、通道名
#include <QVector>       // 卡槽表、标定键
#include <functional>    // std::function：钩子

namespace quartz::ui {

// 20261011 ZJH 组合根读标定库给的一份：有标定的「相机/用途」（recipes/assembly/<工位>/calib.json）
struct AsmWizardCalibKey {
    QString strCamera;                                      // 相机名
    assembly::AsmRole eRole = assembly::AsmRole::Object;    // 用途
    double dMaxResidualMm = 0.0;                            // 最大残差（mm；0 = 没记，Q1 的旧标定）
    qint64 nTsMs = 0;                                       // 标定时刻（墙钟毫秒；0 = 没记）
    // 20261014 ZJH Q10b 评审 B-S1 / A-I2：标定时的安装方式——第 3 步按它认（与这台相机此刻的安装方式对不上 = 没标，同运行时 calibFor）
    assembly::AsmMount eMount = assembly::AsmMount::Fixed;
    QString strFp;   // 20261026 ZJH P2-f2b：标定时的指纹（空 = 老标定；与此刻对不上 = 没标）
};

// 20261011 ZJH 组合根给向导的钩子（「去训练 Mark」跳模板制作页不走钩子：页面发信号，运行画面自己接——模板制作页在它手里）
// 20261103 ZJH P5：新建 / 删除的两个钩子退了——对位工位在左栏「加工位」里建、在工位列表里删（同检测工位那一条路，连位置工位一起）
struct AsmWizardHooks {
    // 20261011 ZJH 建过之后改设置：位置表、平台轴向、运动、触发、可选工段（其余字段组合根取方案现行那份）→ 整份重装
    std::function<bool(const QString& strName, const assembly::AssemblyDef& def, QString* pErr)> fnApplyDef;
    // 20261011 ZJH 改卡槽表（同阶段板）
    std::function<bool(const QString& strName, const QVector<assembly::AsmSlot>& vecSlots, QString* pErr)> fnApplySlots;
    // 20261011 ZJH 方案里这个装配工位现行那份定义（带位置工位名；不是装配工位 / 不在返回假）
    std::function<bool(const QString& strName, assembly::AssemblyDef* pOut)> fnDefOf;
    // 20261011 ZJH 方案里的工位名（起缺省名、查撞名）、相机名、通信通道名
    std::function<QStringList()> fnStations;
    std::function<QStringList()> fnCameras;  // 20261031 ZJH 方案里的相机名
    std::function<QStringList()> fnChannels;  // 20261031 ZJH 方案里的通信通道名
    // 20261012 ZJH Q9a-T3 方案 comm 段里的文本通道名（「机械手」运动输出与机器人请求的候选；没给 = 没有）
    std::function<QStringList()> fnTextChannels;
    // 20261014 ZJH Q11b-T4 方案 motion 段里的运动设备名（「运动插件」运动输出的候选；没给 = 没有）
    std::function<QStringList()> fnMotionDevices;
    // 20261013 ZJH Q10a-T6 方案 io 段里的 IO 设备名（硬触发同步的候选；没给 = 没有）
    std::function<QStringList()> fnIoDevices;
    // 20261014 ZJH Q10a 评审 B-S1 IO 设备 → 输出路数（装配好的才知道；不在表里或 −1 = 不知道，不核线号）
    std::function<QHash<QString, int>()> fnIoOutputCounts;
    // 20261018 ZJH Q13e 评审 B-M9 IO 设备 → 输入路数（同上；数字 I/O 的动作线按它核）
    std::function<QHash<QString, int>()> fnIoInputCounts;
    // 20261014 ZJH Q10c-T4 方案 acquisition 段里的采集序列 → 问题（空 = 可用；没给 = 没有序列）
    std::function<QMap<QString, QStringList>()> fnAcqSequences;
    // 20261011 ZJH 发一个动作（标定、试跑的拍目标 / 拍对象 / 计算；来源 = 手动）、取状态（产线在不在跑、忙不忙、最近一次完成）。
    // 20261011 ZJH Q2e 评审 B-M5：交回请求号——等完成按「最近一次完成的请求号 == 它」认，不靠「请求号变了 + 动作种类」猜
    std::function<bool(const QString& strStation, assembly::AsmAction eAction, quint64* pReqId, QString* pErr)> fnFire;
    std::function<AsmStatusView(const QString& strStation)> fnStatus;  // 20261031 ZJH 取这个装配工位此刻的状态（在不在跑、忙不忙、最近一次完成）
    // 20261011 ZJH 这个装配工位有标定的「相机/用途」
    std::function<QVector<AsmWizardCalibKey>(const QString& strStation)> fnCalibKeys;
    // 20261011 ZJH 任一装配工位动作进行中（改设置被拒时据此判断是「忙」——忙就把改动留着、跑完自己生效；别的原因才报错）
    std::function<bool()> fnBusy;
    // 20261012 ZJH Q5-T7 一键调优（裁定 Q5-R8）：这个装配工位名下能调的工具，「工位 · 工具」（空 = 没有；第 4 步按它亮 / 灰）
    std::function<QStringList(const QString& strStation)> fnTunable;
    // 20261012 ZJH Q5-T7 一键调优：各位置 / 记录工位最近一帧 → 逐个调 → 有变化的写进方案；交回汇总。
    // 20261012 ZJH Q5 评审 A-4 / A-5：改异步——组合根在专用执行器的工作线程上把各工位按最近一帧试跑一轮（取工具真读的图与这一帧的基准），
    // 跑完回界面线程调、写方案，经 fnDone 交回汇总（一定在之后的事件循环里调）。交回假 = 没发起（*pErr 说原因）
    std::function<bool(const QString& strStation, std::function<void(const assembly::AsmAutoTuneReport& report)> fnDone, QString* pErr)> fnAutoTune;
    // 20261011 ZJH 当前登录的人有没有「编辑流程」能力（没有：入口不露、页面只读）
    std::function<bool()> fnPermit;
    // 20261012 ZJH Q9b-T3 读这个装配工位运动输出的当前位姿（虚拟 XYθ；第 3 步「读当前」写进标定基准位）。
    // 组合根借中枢（动作进行中回忙）、读完还；装配工位没在跑 / 没有运动输出 / 读失败交回假并说原因
    std::function<bool(const QString& strStation, align::Axis3* pOut, QString* pErr)> fnCurrentPose;
    // 20261013 ZJH Q9c-T6 第 4 步「记抓取位」：借中枢 → 读运动输出此刻的位姿 → 写进引擎变量当示教用的抓取位（落盘、审计）→ 还；*pOut 交回读到的位姿
    std::function<bool(const QString& strStation, align::Axis3* pOut, QString* pErr)> fnRecordGrip;
    // 20261013 ZJH Q9c 评审 B-S2：某个主干节点此刻的参数（运行时的参数镜像）——第 4 步看「拾取求解」的抓取位来源（当前位姿时不用记抓取位）
    std::function<abi::ParamSet(const QString& strStation, const QString& strNode)> fnNodeParams;
    // 20261023 ZJH P2-f1 第 3 步标定开始门：位置工位上这个 Mark 节点训过没有（与模板制作页、A 面模板状态同一个判法）。
    // 没接上 = 不核（同原来的门）；标定走位拍的是标定来源的 Mark，没训过整次标定作废，所以开始前就拦。
    // 20261102 ZJH 决定 U2 删 BV：去掉品种参数 nProduct（原来给 BV 按品种的 Mark 认品种用；模板没有品种维度了）
    std::function<bool(const QString& strStation, const QString& strNode)> fnMarkTrained;
    // 20261026 ZJH P2-g3（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-3）设基准：此刻运行时当前品种的引擎变量与品种名（没装配上 = 假）
    std::function<bool(const QString& strStation, assembly::AsmVarsData* pOut, QString* pOwner)> fnVarsOf;   // 20261102 ZJH 第 2 刀 P2：*pOwner = 这份引擎变量是谁的（配方的资产前缀）
    // 20261026 ZJH P2-g3 设一个目标+对象位置的基准（图像位姿：像素、度）——进撤销栈、记审计；品种刚换了 / 不是目标+对象拒
    std::function<bool(const QString& strStation, const QString& strOwner, const QString& strPosition, const align::Pose& pose, QString* pErr)> fnSetReference;
    // 20261026 ZJH P2-g3「用图像中心」：位置工位最近一帧的图幅（没有 = 无效尺寸）
    std::function<QSize(const QString& strPositionStation)> fnImageSize;
    // 20261104 ZJH P5-2 Mark 卡的小图：位置工位最近一帧缩好的小图（没有帧 = 空图；本页每秒问一回，组合根按帧记着、同一帧不重缩）
    std::function<QImage(const QString& strPositionStation)> fnThumbnail;
    // 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」）：卡上「拍」——取这个位置工位一帧、钉成它的调机图（不用开线）。
    // 异步：交回真 = 已开始，结果回 fnDone（界面线程，bOk + 一句说明）；交回假 = 没开始，*pErr 说原因
    // 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：改成收一组位置工位（同一拍组：同相机、同一侧、同安装、同取图来源，
    // 六步页按 assembly::asmShotGroups 排好）——只取一次图（读盘来源只让第一个换图 / 重读；产线在跑用第一个的最近一帧），钉进组里每个位置工位，整组一步撤销
    std::function<bool(const QStringList& lstPositionStations, std::function<void(bool bOk, const QString& strMsg)> fnDone, QString* pErr)> fnGrabPosition;
    // 20261104 ZJH P5-4 ① 曝光（同原型「对位工位的曝光是工位级」）：读这台相机此刻的曝光（µs；读不到 = 负）/ 改这几台（下发相机、写方案、
    // 几台合记一步撤销——评审 M2；*pMsg 说结果，没成的点名相机）。要「设备设置」权限、调机态（评审 M1：组合根再核一次）
    std::function<double(const QString& strCamera)> fnExposureOf;
    std::function<bool(const QStringList& lstCameras, double dUs, QString* pMsg)> fnSetExposure;
    // 20261104 ZJH P5-5（用户 11-04「没办法像检测一样选自己的文件」）：位置工位的图像来源——读：*pSource = camera / folder / file、*pPath = 路径原文
    // （没有这个工位 / 图像源交回假）；改：写来源与路径（一步撤销、运行欠一次重装；要调机态与改参数权限，组合根再核），*pMsg 说结果 / 原因。两个都接上 ① 的卡才露来源
    std::function<bool(const QString& strPositionStation, QString* pSource, QString* pPath)> fnPositionSourceOf;
    std::function<bool(const QString& strPositionStation, const QString& strSource, const QString& strPath, QString* pMsg)> fnSetPositionSource;
    // 20261104 ZJH P5-3 ④ 关键参数卡：方案里这个工位流程节点此刻的参数（读方案那份——产线没装配上也看得到；空 = 退回 fnNodeParams 的运行时镜像）
    std::function<abi::ParamSet(const QString& strStation, const QString& strNode)> fnFlowParams;
    // 20261106 ZJH 现场简化 P4（用户 11-06「软件上只需要做好模板选好单位幂，移动步长等」）：② 页直接改「标定走位」的步长——写方案里这个工位流程节点的一个参数
    // （按参数声明校验 / 修正、审计、热更新进运行时；调机态进撤销栈）。写不进交回假、*pErr 说原因；*pFixed（可空）= 修正后实际写进的值
    std::function<bool(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value, QVariant* pFixed, QString* pErr)> fnSetFlowParam;
    // 20261106 ZJH 现场简化 P6（AlignSim 实测：产线在跑时点「拍」只能钉最近一帧）：停线——同顶栏「停止」（等在跑的动作做完再停）。
    // 停稳（或没停成）后在界面线程上经 fnDone 回；交回假 = 发不出去（*pErr 说原因）
    std::function<bool(std::function<void(bool bOk, const QString& strWhy)> fnDone, QString* pErr)> fnStopLine;
    // 20261107 ZJH ⑤「新建 PLC 通道…」（用户 11-07「这里改不了」：方案里一条通道都没有，PLC / 周期交换选不了，界面上又没地方配）：
    // 开检测输出页同一个框、同一套校验（「编辑流程」权限、撞名、通信校验）→ 通道加进方案 comm 段 → 叫 fnUse(新通道名) 把它用上
    //（向导把点的那个下拉切到 PLC、整份重装）→ 两件合成一步撤销（组合根接运行画面 createPlcChannelThen）。
    // 取消：交回假、*pWhy 空、什么都不动；不成（权限 / 校验 / fnUse 交回假）：交回假、*pWhy 说原因，comm 段放回原样；
    // 成了：*pName = 新通道名、*pSummary = 一句话（「Modbus TCP 192.168.0.10:502」）。没接上 = 下拉末项与说明行的按钮灰着
    std::function<bool(std::function<bool(const QString& strName, QString* pWhy)> fnUse, QString* pName, QString* pSummary, QString* pWhy)> fnCreatePlcChannel;
    // 20261109 ZJH 对位 Mark 工具链（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md；用户 11-09「海康对位能组合不同算法工具再选数据」）：
    // 读：位置工位此刻的流程（方案那份；没有这个工位交回假）——页面按它算工具链条与卡片上的一句话；
    // 改：加 / 删工具、设取数、设链上的几何运算（组合根交编辑器：名下位置工位、改流程权限、一步撤销、运行欠一次重装；写不进交回假、*pErr 说原因）。
    // 四个改的都接上才露「+ 加工具」与取数一行
    std::function<bool(const QString& strPositionStation, vision::Flow* pOut)> fnFlowOf;
    std::function<bool(const QString& strPositionStation, const QString& strMark, const QString& strKindKey, QString* pNew, QString* pErr)> fnChainAdd;
    std::function<bool(const QString& strPositionStation, const QString& strMark, const QString& strNode, QString* pErr)> fnChainRemove;
    std::function<bool(const QString& strPositionStation, const QString& strMark, const abi::ParamSet& psRefs, QString* pErr)> fnChainSetPick;
    std::function<bool(const QString& strPositionStation, const QString& strMark, const QString& strNode, const QString& strA, const QString& strB,
                       const QString& strMeasure, QString* pErr)> fnChainSetGeo;
};

}  // namespace quartz::ui
