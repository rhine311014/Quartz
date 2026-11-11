#pragma once
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：setNodeExposes 的参数类型
#include "Station.h"
#include "ToolRegistry.h"
#include <QJsonObject>
#include <QJsonValue>   // 20260914 ZJH setNodeExtra 的参数类型
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>   // 20261007 ZJH P2-5a 评审 M1：setParams 一批键
#include <QVector>
#include <functional>

namespace quartz::vision {

// 20260903 ZJH 方案（spec §5.6）：可读 JSON，未知键原样保留（前向兼容），模板/标定/模型只存相对路径（S1 起）。
// 热更新语义：setParam 按 ParamSpec 校验 → 能自动修正的修正并回显，不能的拒绝并给原因 → 写进方案 → 发 paramChanged → 置脏。
// 谁调 setParam 谁负责把回调接到 StationRunner::setParam，本类不认识工位线程。
// 20260903 ZJH 终审 I4：这一跳由装配层的 SolutionAssembler::bindSolution(*this) 接上（build() 成功后调一次），
// 界面/无头都走它，不要在界面层自己去持 StationRunner*——那会绕过「内核到界面只有一条通道」的分层约束
class Solution {
public:
    // 20261031 ZJH 单键参数改动的回调：工位、节点、参数键、校验后的值
    using ParamChangedFn = std::function<void(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value)>;

    // 20260927 ZJH ②-V1：读进来时文件的格式版本（比本程序新的在 fromJson 就被拒绝）；写出写内容要的最低版本（20261011 ZJH Q2d：requiredFormatVersion）
    int                 nVersion = 1;
    // 20261024 ZJH P2-a5（评审第二轮重要 4）：写出时至少写这一版（缺省 1 = 照旧按内容定）。只有流程文件那一份（flowDocOf）设成 3；不读不存，不进指纹
    int                 nMinWriteVersion = 1;
    QString             strName;  // 20261031 ZJH 方案名，界面标题与另存为时用
    QVector<StationDef> stations;  // 20261031 ZJH 全部工位定义，按方案文件里的顺序
    // 20260903 ZJH S1：相机段（设计 §3.6 / §4.1），相机名 → {folder, loop, fps, width, height, startIndex, poolBlocks}，键都可选；
    // 装配器按它配每台 SimCamera，缺的键用命令行/缺省模板补。S2 真相机时再加品牌与序列号
    QJsonObject         cameras;
    QJsonObject         comm;      // 20260903 ZJH S3 才解释，现在原样存
    // 20260914 ZJH HC7：主从链路段（架构文档 §8）。与 comm 同款——本类只负责原样存取，
    // 解释它是 `05主从/LinkConfig` 的事。**没有这个段就是单机**，一行网络代码都不跑
    QJsonObject         link;
    QJsonObject         assets;    // 20260903 ZJH S1 才解释，现在原样存
    // 20260929 ZJH M9 C6b：IO 与光源设备段 {"devices": {名: {brand, device}}, "tower": {device, green, yellow, red, buzzer}}；
    // 同 link：只在非空时写出（老方案存盘逐字不变）。解释它是装配层的事
    QJsonObject         io;
    // 20261102 ZJH 决定 U2 删 BV：原来的 BV 对位结构配置段 align 随对位引擎删了——老文件里的这个段读进来落在 extra，
    // 装载时由 LegacyAlign.h 的 upgradeLegacyAlignSection 拿掉（置脏、告警点名它当年请来拍照的位置工位）
    // 20261014 ZJH Q10c-T1 采集段 {"sequences": {序列名: MERLIC v2 序列文件}}（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §1）。
    // 同 link / io：本类只原样存取、只在非空时写出（老方案存一次逐字不变）；解释它是 AcqSequence.h 的事
    QJsonObject         acquisition;
    // 20261014 ZJH Q11b-T2 运动设备段 {"devices": {名: {brand, device}}}（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §3）。
    // 同 io：本类只原样存取、只在非空时写出（老方案存一次逐字不变）；解释它是装配层的事
    QJsonObject         motion;
    QStringList ioDeviceNames() const;   // 20260929 ZJH M9 C6b：io.devices 里的设备名（绑定校验、设备窗口下拉用）
    QStringList motionDeviceNames() const;   // 20261014 ZJH Q11b-T2：motion.devices 里的设备名（向导候选、设备窗口运动页用）
    QJsonObject         extra;               // 20261031 ZJH 未知键原样存，写出时原样带回（前向兼容）

    bool        fromJson(const QJsonObject& o, QString* pErr);        // 20261031 ZJH 从 JSON 读方案，结构错返回假并写原因
    QJsonObject toJson() const;              // 20261031 ZJH 写成 JSON，未知键原样带回
    bool        load(const QString& strPath, QString* pErr);          // 20260903 ZJH 文件不存在、JSON 坏、结构错都返回 false 并给原因
    // 20260903 ZJH 建父目录、缩进写出，成功后清脏。20261021 ZJH HC13-P1（设计 R1-1）：原子写（先写临时文件、commit 才替换），替换前把上一版留成 <路径>.bak
    bool        save(const QString& strPath, QString* pErr);
    // 20261021 ZJH HC13-P1（设计 R1-3）：读方案；主文件打不开 / JSON 坏 / 结构不认时退回 <路径>.bak。
    // 退了 bak：返回真、*pbUsedBak = 真、*pErr 写**主文件**坏的原因（调用方报警用）、方案置脏（下次存盘就把主文件修好）。
    // 主文件是更新版本的程序存的（格式太新）不退——那不是损坏，退回旧备份会静默丢掉新内容。bak 也读不了：返回假，原因写主文件的
    bool        loadWithBackup(const QString& strPath, bool* pbUsedBak, QString* pErr);
    StationDef*       station(const QString& strStation);  // 20261031 ZJH 按名字找工位，找不到返回空指针
    const StationDef* station(const QString& strStation) const;  // 20261031 ZJH 只读版本

    // 20261031 ZJH 改一个节点参数：按规格校验与修正，写进方案、置脏、回调，修正说明进 pCorrections
    bool setParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value,
                  const ToolRegistry& registry, QString* pErr, QStringList* pCorrections = nullptr);
    void setParamChanged(ParamChangedFn fn) { m_paramChanged = std::move(fn); }  // 20261031 ZJH 挂单键参数改动的回调
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M1：一次写一个节点的多个键——整批校验（一个不过一个字不写）、置脏、审计、**一次**回调。
    // 为什么要它：按品种编辑模板换编辑目标时要把十几个模板级键载入编辑缓冲，逐键 setParam 等于往工位线程入队十几份整套参数、
    // 工位两拍之间逐份 applyParams；批量写只入队一份。strAuditTo 非空 = 整批记一条审计（strAuditFrom → strAuditTo，如「编辑目标切到 品种 2·候补 1」），
    // 空 = 逐键记（同 setParam）。批量回调没接时退回逐键调 ParamChangedFn（老接法照样工作）
    using ParamsChangedFn = std::function<void(const QString& strStation, const QString& strNode, const QVariantMap& values)>;
    // 20261031 ZJH 一次写一个节点的多个键，整批校验，审计口径见上
    bool setParams(const QString& strStation, const QString& strNode, const QVariantMap& values, const ToolRegistry& registry, QString* pErr,
                   const QString& strAuditFrom = QString(), const QString& strAuditTo = QString());
    void setParamsChanged(ParamsChangedFn fn) { m_paramsChanged = std::move(fn); }  // 20261031 ZJH 挂批量参数改动的回调
    // 20260907 ZJH U1-b（设计 §7）：整段替换某工位的流程——编辑器改的是本地草稿，「应用到运行」时整体提交。
    // 只查结构与类型（Flow::validate 带注册表），通过才替换、置脏、回调；参数值不在这里校验（节点参数
    // 仍走 setParam 的逐键校验，草稿里新节点带的是规格缺省值，本就合法）。回调与 ParamChangedFn 同款：
    // 谁调 replaceFlow 谁负责把重装配接上（组合根 main.cpp 的 fnApplyTopology），本类不认识装配器
    using FlowChangedFn = std::function<void(const QString& strStation)>;
    bool replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr);  // 20261031 ZJH 整段替换工位流程，结构不过就拒绝
    void setFlowChanged(FlowChangedFn fn) { m_flowChanged = std::move(fn); }  // 20261031 ZJH 挂流程替换后的回调
    // 20261004 ZJH 用户 10-04「拖到节点图后直接可以编辑，删除应用到运行按钮」：画布改了就自动同步进方案。
    // 只挪了卡片位置时走这一条：把 flow 里同名节点的坐标（dPosX/dPosY）抄进方案并置脏（关窗照常存盘），
    // 别的一概不动（参数、边、启用、extra）。**不记审计、不发 flowChanged**——坐标不参与运行，拖一下卡片记一条审计、
    // 让运行画面重播种一次左栏，都是噪音。方案里没有的节点略过（那是结构改动，归 replaceFlow）。未知工位返回假
    bool replaceLayout(const QString& strStation, const Flow& flow, QString* pErr = nullptr);
    // 20260914 ZJH M1-T4（界面线，输出页）：往某节点的 extra 里写一个键（输出页存 extra["outputs"]）。
    // 与 setParam 同口径：工位/节点不存在就拒绝不新建；成功置脏。**不发 paramChanged 回调**——
    // extra 不是算子参数，工位线程的 applyParams 不需要也不该为它重装；消费方（M4 输出分配表）自己按方案读
    bool setNodeExtra(const QString& strStation, const QString& strNode, const QString& strKey, const QJsonValue& value, QString* pErr);
    // 20261021 ZJH Q17-P1（取舍 D-b）：写节点上工具面板「+」加出来的页签（附加键 wsTabs；两组都空删键）。界面摆法：变了才置脏，
    // 不记审计、不回调工位（不改流程行为）。工位 / 节点不存在返回假（不新建）
    bool setNodeWsTabs(const QString& strStation, const QString& strNode, const QStringList& lstParams, const QStringList& lstResults, QString* pErr);
    // 20261015 ZJH Q13c-T2（设计 2026-10-15-quartz-q13c-interface-design R1 / R6 / R7）：写一个节点的开放标记（整组替换；空 = 取消这个节点的全部开放）。
    // 名字去首尾空白；名字 / 引用为空、位号不在 0–kExposeMaxSlot 直接拒。再在方案副本上核对（checkExposes，pRegistry 非空时连引用与类型一起核），
    // **只拦这次改动带进来的问题**（同 replaceFlow 的触发工位口径：方案原来就有的问题不挡别的修改，否则人连修都修不了）。
    // 通过才写节点附加键、置脏、记审计「开放 工位/节点」、回调；没变什么都不做、返回真。工位 / 节点不存在返回假（不新建）。
    // 回调带这个工位此刻的开放结果清单：装配器拿它热换运行器的抄值清单（开放标记不改变流程行为，不重装工位）
    using ExposesChangedFn = std::function<void(const QString& strStation, const QVector<ExposeItem>& vecResults)>;
    bool setNodeExposes(const QString& strStation, const QString& strNode, const QVector<ExposeItem>& vecItems,  // 20261015 ZJH 整组替换某节点的开放标记
                        const ToolRegistry* pRegistry, QString* pErr);  // 20261015 ZJH pRegistry 可空（空则不核引用与类型）；pErr 收被拒原因
    void setExposesChanged(ExposesChangedFn fn) { m_exposesChanged = std::move(fn); }  // 20261015 ZJH 装配器挂开放结果变化回调（热换运行器抄值清单）
    // 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：某工位的统计项变了（CpkConfig 的 setCpkItems /
    // applyCpkStep 写完调 notifyCpkItemsChanged）——装配器据此按这份方案热换那个工位运行器的「选中组」（被选进统计项的工具字段；不重装，下一件生效）。
    // 回调在调用线程（界面线程）同步执行，带上发通知的那个方案对象——方案拷贝时回调跟着拷，接收方按对象认（只认自己绑的那一份，副本上试改不动运行器）；
    // replaceContent 保留它（同别的回调）
    using CpkItemsChangedFn = std::function<void(const Solution& sol, const QString& strStation)>;
    void setCpkItemsChanged(CpkItemsChangedFn fn) { m_cpkItemsChanged = std::move(fn); }   // 20261109 ZJH 装配器挂统计项变化回调
    void notifyCpkItemsChanged(const QString& strStation) const { if (m_cpkItemsChanged) m_cpkItemsChanged(*this, strStation); }   // 20261109 ZJH 有回调才调
    // 20260915 ZJH M5-T2（标定向导）：写工位的标定文件路径（相对 recipes/ 的 <工位>.calib.json）并置脏。
    // 标定不是热更新对象（StationRunner 构造时一次性加载），调用方保存后要重装工位才生效。工位不存在返回 false
    bool setStationCalibration(const QString& strStation, const QString& strCalibPath, QString* pErr);
    // 20261111 ZJH P4：写工位里**某台相机**的标定文件路径（空相机 / 主相机 = 老的 strCalibration；空路径 = 删这一台的）并置脏。工位不存在返回 false
    bool setStationCameraCalibration(const QString& strStation, const QString& strCamera, const QString& strCalibPath, QString* pErr);
    // 20260929 ZJH M9 C4（设备窗口）：相机参数、相机触发线、工位触发、工位绑定的相机写回方案。都置脏、都记审计（旧 → 新）；值没变什么都不做。
    // 这些都属于流程层：存盘写进 flows/<流程>.flow.json，对用同一流程的全部配方生效。**不发回调**——即时参数由调用方另走
    // SolutionAssembler::setCameraFeature 在线生效；结构参数、触发与绑定要调用方存盘后重装配
    bool setCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr);
    // 20261025 ZJH P2-b3：撤销用——把一个相机参数放回原来的 JSON 值（数还是数、文本还是文本；Undefined = 原来没设，删掉这个键）。
    // 没变不置脏不审计；变了置脏、记审计。相机不在方案里交回假
    bool restoreCameraFeature(const QString& strCamera, const QString& strKey, const QJsonValue& value, QString* pErr);
    // 20261031 ZJH 写相机的触发线，置脏、记审计
    bool setCameraTriggerLine(const QString& strCamera, const QString& strLine, QString* pErr);
    // 20261031 ZJH 写工位的触发方式、超时、激活沿与延时
    bool setStationTrigger(const QString& strStation, TriggerMode mode, int nTimeoutMs, const QString& strActivation, int nDelayUs, QString* pErr);
    // 20261031 ZJH 改工位绑定的相机列表
    bool setStationCameras(const QString& strStation, const QStringList& lstCameras, QString* pErr);
    // 20261004 ZJH 用户 10-04「相机加入方案显示未装配」：设备窗口「加入方案」时直接绑到工位，工位的图像源若是文件 / 文件夹，
    // 要一并改成相机取图（不改的话绑了也不开相机，还是「未装配」）。把工位流程里**第一个**图像源节点（与 frameSourceOf 同一口径）
    // 的 source 写成 camera：置脏、记审计（同参数改动的格式）；不发热更新——换来源要重装运行才生效，调用方紧接着重装。
    // 已经是相机取图、或流程里没有图像源节点（本来就按相机采集）：什么都不改，返回真。未知工位返回假
    bool useCameraSource(const QString& strStation, QString* pErr);
    // 20261004 ZJH 同一个节点的来源写成指定值（camera / file / folder，别的值拒绝）——绑相机后重装失败要把来源退回原来的文件 / 文件夹。
    // 置脏、记审计，不发热更新（理由同上）；值没变或没有图像源节点：什么都不改，返回真。未知工位返回假
    bool setFrameSourceKey(const QString& strStation, const QString& strKey, QString* pErr);
    // 20260929 ZJH M9 C6d（设备窗口工位页）：工位的 IO 触发（设备、输入线、沿）与结果输出（设备、OK / NG 线、脉冲宽度）写回方案，同上：置脏、记审计、没变不动。
    // 只查单字段（线号不为负 / 结果线只认 -1 或非负、沿只认两种、脉冲 > 0）；设备在不在由绑定预检（bindingProblem）查，线号超没超路数到装配期才知道（要开设备）
    bool setStationIoTrigger(const QString& strStation, const QString& strDevice, int nLine, const QString& strEdge, QString* pErr);
    // 20261031 ZJH 写工位结果输出：设备、OK / NG 线号、脉冲毫秒
    bool setStationOutputs(const QString& strStation, const QString& strDevice, int nOkLine, int nNgLine, int nPulseMs, QString* pErr);
    // 20260929 ZJH M9 C4：工位与相机的绑定能不能装配——设备窗口「应用」前预检，口径与 SolutionAssembler::build 的拒绝条件一致
    // （文件 / 文件夹来源不能硬触发、共用一台相机的工位触发模式必须一致、通信触发还没接上），另加一条 build 不拦的：
    // 共用一台相机的工位边沿 / 延时也必须一致（相机只有一份，build 会静默取第一个工位的值）。没问题返回空串，否则返回第一条问题的说明
    QString bindingProblem() const;
    QStringList bindingProblems() const;   // 20261023 ZJH P2-a1 评审 A-2：全部问题（顺序同 bindingProblem 的判定顺序；新增工位按差集比要它）
    // 20261011 ZJH Q2d：方案里的「触发工位」合不合法（本机工位里启用的、填了目标的）——触发自己、目标不在 / 不在本机 / 不是软触发 / 是装配工位、
    // 触发关系成环；第一处问题的说明，没有问题返回空。改流程（replaceFlow）、改目标（setParam）、装配（build）、设备窗口（bindingProblem）都过它
    QString stationTriggerProblem() const;
    // 20260929 ZJH M9 C4b（设备窗口「发现的相机 → 加入方案」）：往 cameras 段加一台相机（品牌 + 序列号），置脏、记审计。
    // 名字为空 / 已被占用（cameras 段里有、或被某工位引用着）/ 品牌为空都拒绝
    bool    addCamera(const QString& strCamera, const QString& strBrand, const QString& strSerial, QString* pErr);
    // 20261023 ZJH P2-a1（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-1 / P2a-3）：新增 / 删除普通（检测）工位——方案层事务。
    // 新增：名字去首尾空白、不能空、不能撞任何工位；装配工位不从这里建（走装配向导 createAssemblyStation）；nIndex < 0 或越界 = 放末尾。
    // 在副本上核触发工位与相机绑定，只拦这次带进来的问题（方案原有的不挡）；失败方案一个字节不动；成功置脏、记审计「新建工位/<名>」。
    // 不回调、不重装（重装归组合根）
    bool addStation(const StationDef& st, int nIndex, QString* pErr);
    // 20261023 ZJH P2-a1 删除：只删普通工位（装配工位走 removeAssemblyStation；装配工位拥有的位置 / 记录工位不能单独删）；
    // 删了带进新问题（别的工位的触发工位指着它……）拒并点名。pRemoved / pIndex 交回被删的工位与原下标（撤销按原位放回，可空）；
    // 成功置脏、记审计「删除工位/<名>」；模板资产与版本库不动
    bool removeStation(const QString& strStation, StationDef* pRemoved, int* pIndex, QString* pErr);
    // 20261024 ZJH P2-a5（设计 §2 P2a-13）：工位名合不合法（去首尾空白之后传进来）——不能空、不能含 Windows 文件名非法字符（工位名还要当目录名）。
    // 合法返回空串，否则返回原因。新增（addStation）与改名（renameStation）同一口径
    static QString stationNameProblem(const QString& strTrimmedName);
    // 20261024 ZJH P2-a5（设计 §2 P2a-5 / P2a-13）：普通（检测）工位改名——方案层事务（盘上的配方、资产、布局、存图覆盖归组合根）。
    // 新名去首尾空白、过 stationNameProblem、与别的工位撞名不分大小写（只改大小写允许）；名字没变什么都不做、交回真。
    // 拒：装配工位与它的位置 / 记录工位（名字锁着）、由从机执行的工位（主从按工位名派活）、新名正被别的工位的触发工位当目标（那个目标原来不在，改名会把它悄悄接上）。
    // 一起改：工位名、别的工位触发工位节点的 target。失败方案一个字节不动；成功置脏、记审计「工位改名/<旧名>」旧 → 新
    // 20261102 ZJH 决定 U2 删 BV：原来还拒「新名被对位配置当目标」、一起改对位配置 positions[].station，随 align 段删了
    bool renameStation(const QString& strOld, const QString& strNew, QString* pErr);
    // 20261023 ZJH P2-a1 新检测工位的缺省样子：一个「图像源」节点（ImageSource，参数留空 = 规格缺省「相机采集」）、绑定这些相机、连续触发、本机执行。
    // 20261026 ZJH P2-c4：多台相机时第二台起每台再一个「图像源 N」（camera = 那一台）
    static StationDef makeInspectionStation(const QString& strName, const QStringList& lstCameras);
    // 20260929 ZJH M9 C4b：给新相机起个没被占用的名字：前缀 + 1、2、3…（cameras 段与各工位引用都避开）
    QString freeCameraName(const QString& strPrefix = QStringLiteral("Cam")) const;
    // 20261025 ZJH P2-b（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md P2b-3）：撤销 / 重做一条快照命令——方案从 from 那样变成 to 那样的
    // 这一步，套到此刻的方案上（撤销 = 套「改后 → 改前」，重做 = 套「改前 → 改后」）。**在原对象上换内容、保留回调**——换型那种整对象 move 赋值
    // 会把回调一起换掉（摸底：setFlowChanged 就这样丢过）。
    //   · from 与 to 只差参数（含节点附加键里的「本配方尚未设定」），且没有哪个参数键被删掉：只改这一步改过的那几个键（此刻方案里别的改动——
    //     比如这一步之后才同步进来的编辑器草稿——不动；节点已经不在就跳过），走参数回调热更新，*pbStructural = 假；
    //   · 差在别处（工位、流程拓扑、相机、采集……）：*pbStructural = 真（调用方重装、重铺）。20261025 ZJH P2-b2：按工位粒度套差量——
    //     顶层段只换这一步改过的；工位按名字认，这一步删的删、加的按 to 里的前后位置插回、改过的整站换成 to 那份，别的工位不动。
    // 各节点的工作区页签（wsTabs，Q17 D-b 不进栈）两种都保留此刻的。快照读不了：交回假、方案不动、*pErr 写原因。成功置脏
    bool applySnapshotStep(const QJsonObject& from, const QJsonObject& to, bool* pbStructural, QString* pErr);
    // 20261025 ZJH P2-b2b：换成另一份方案的内容（换型读进来的、回滚的快照），**保留本对象的回调**（逐键 / 批量参数、流程变了、开放项变了）——
    // 原来换型整对象 move 赋值，回调一起被换成空的：组合根只在开机挂过一次的「流程变了」从第一次换型起就没了（编辑器改流程、运行画面与节点设置窗不再收到）
    void replaceContent(Solution other);
    bool isDirty() const { return m_bDirty; }  // 20261031 ZJH 方案有没有未存的改动
    void clearDirty() { m_bDirty = false; }    // 20261031 ZJH 存盘成功后清脏
    // 20260925 ZJH P1 复查 R2：换型失败回滚时恢复"换型前是脏的"。fromJson 会把脏标记清零，
    // 回滚后内存里还是那份没存的改动，却不再算脏——关窗与之后的换型都不会存它，进程一退就丢
    void markDirty() { m_bDirty = true; }

    static Solution makeEmpty(const QString& strName);   // 20260903 ZJH 零工位：无头跑空方案用
    static Solution makeDefault();                        // 20260903 ZJH 一个工位「工位1」、相机 Sim1、Continuous、一个模板节点「模板」
    static QString  defaultPath();                        // Paths::recipes() + "/default.json"

private:
    // 20261011 ZJH Q2d：strStation/strNode 若是触发工位，换上 params 之后会不会带进新的触发问题（会：返回假并说明）
    bool triggerParamsAcceptable(const QString& strStation, const QString& strNode, const abi::ParamSet& params, QString* pErr) const;
    // 20261023 ZJH P2-a1 工位表换成 vecAfter 会不会带进新问题（触发工位按身份键；bCheckBinding 时相机绑定比全部问题的差集）：有交回说明，没有交回空
    QString stationsChangeProblem(const QVector<StationDef>& vecAfter, bool bCheckBinding) const;
    ParamChangedFn m_paramChanged;     // 20261031 ZJH 单键参数改动的回调
    ParamsChangedFn m_paramsChanged;   // 20261007 ZJH P2-5a 评审 M1：批量写的回调（见 setParams）
    FlowChangedFn  m_flowChanged;        // 20261031 ZJH 流程替换后的回调
    ExposesChangedFn m_exposesChanged;   // 20261015 ZJH Q13c-T2：开放标记改了（见 setNodeExposes）
    CpkItemsChangedFn m_cpkItemsChanged;   // 20261109 ZJH CPK 统计 P2：统计项变了（见 notifyCpkItemsChanged）
    bool           m_bDirty = false;     // 20261031 ZJH 有没有未存的改动
};

// 20260930 ZJH 审计栏里的参数值文本（Solution::setParam 用）。QVariant::toString 对 QVariantMap / QVariantList
// （ROI、多边形顶点表……）返回**空串**——「在图上框」一次改动在审计里前后两栏都是空的，事后查不出框挪到了哪。
// 复合值转成紧凑 JSON（键序固定、可比对）；标量照旧 toString
QString auditValueText(const QVariant& value);

}
