#pragma once
#include "Flow.h"
#include "FrameQueue.h"
#include <QJsonObject>
#include <QMap>      // 20260929 ZJH M9 C6c：CaptureStep
#include <QString>
#include <QStringList>
#include <QVector>   // 20260929 ZJH M9 C6c：vecCaptureSteps

namespace quartz::vision {

// 20260903 ZJH 四种触发共用一条通路（spec §5.5）：Continuous/Hardware 帧到即跑，Software 软触发后带超时等帧，Comm 由 S3 的 CommTrigger 转成软触发
// 20260929 ZJH M9 C6b：加 Io——IO 卡输入沿触发（相机侧同软触发，谁来按那一下换成 IO 输入）。只追加在末尾，前四个的数值不变
// 20261013 ZJH Q10a-T4 加 HwSync（硬触发同步，设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §2、裁定 Q10a-R2）：
// 工位侧同软触发（等上膛、带超时等上膛之后的第一帧），相机侧同硬触发（触发源 = 相机的触发线），谁来按那一下 = 视觉自己的 IO 输出打一个脉冲。只追加在末尾
enum class TriggerMode { Continuous, Hardware, Software, Comm, Io, HwSync };
const char* triggerModeName(TriggerMode mode);  // 20261031 ZJH 触发模式 → 方案 JSON 里的名字
bool        triggerModeFromName(const QString& strName, TriggerMode* pOut);  // 20261031 ZJH 方案 JSON 里的名字 → 触发模式，不认识返回假
// 20260903 ZJH 工位配的触发模式（vision::TriggerMode）→ 帧上要写的触发来源标签（abi::TriggerSource）。
// 两个枚举分属不同层（工位配置 vs 帧元数据），故意不合并成一个类型——任一层以后各自演化（比如 abi 给回放/调试帧
// 加一个新来源）都不牵连另一层；写成显式 switch 而不是 static_cast，多出来的枚举值忘了改这里时不会「数值凑巧对上」。
// 放在这里而不是各调用方本地一份：终审 M1 之后 StationRunner（超时记录）与 SolutionAssembler（扇出标签）都要用它，
// 两份一样的 switch 迟早会改歪一边
abi::TriggerSource triggerSourceOf(TriggerMode mode);
// 20260929 ZJH M9 C6b：等外部「按一下」才出帧的模式——Software（软件 / 主机按）与 Io（IO 输入沿按）。运行器据此等触发、带超时，
// 装配层据此把相机配成软触发、把工位的触发函数接到相机的 softTrigger。Comm 在装配期就被拒（通信触发还没接上），接上时再放进来
bool waitsForTrigger(TriggerMode mode);

// 20261010 ZJH Q1 装配工艺引擎底座（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.1）：
// 装配工位的定义放在工位 extra 的这个键下（StationDef 把未知键原样往返，不改序列化）。识别放在内核这一层，
// 因为帧源判定（frameSourceOf）与装配器都要问「这是不是装配工位」，而内核不能反过来依赖装配库
inline constexpr const char* kAssemblyKey = "assembly";
struct StationDef;  // 20261031 ZJH 前向声明：下面两个函数只收它的引用
// 20261010 ZJH extra 里有 assembly 段（对象）即装配工位
bool isAssemblyStation(const StationDef& def);
// 20261023 ZJH P2-a1 位置工位 / 记录工位属于哪个装配工位（extra 的 assemblyOwner / assemblyRecordOwner，与装配库 kPositionOwnerKey / kRecordOwnerKey 同名，
// 用例对账）；普通工位与装配工位本身交回空。内核这一层要用它拦「单独删装配工位的零件」，又不能依赖装配库
QString assemblyOwnerOf(const StationDef& def);

// 20260929 ZJH M9 C6c（设计 §1「C6 细化」）：多帧采集的一步——这一步的相机参数（即时参数；结构 / 触发参数不能逐帧切，解析时拒）
// 与光源（「设备:通道」→ 亮度 0–1000）。一次触发按步依次改参、设光源、软触发、收一帧，N 帧合成一个帧组跑一次流程
struct CaptureStep {
    QMap<QString, QString> mapFeatures;   // 相机参数名 → 值（文本，同 cameras.features 的口径）
    QMap<QString, int>     mapLights;     // 「设备:通道」→ 亮度
};

// 20260903 ZJH 工位定义（spec §5.5）：名字、执行器（local 或 slave:<名字>）、相机列表、触发、队列、标定引用、流程；未知键保留
struct StationDef {
    QString     strName;  // 20261031 ZJH 工位名，全方案唯一
    QString     strExecutor = QStringLiteral("local");  // 20261031 ZJH 执行器：本机或「slave:从机名」
    QStringList lstCameras;  // 20261031 ZJH 本工位用的相机名，第一台是主帧
    TriggerMode trigger = TriggerMode::Continuous;      // 20261031 ZJH 触发模式，缺省连续采集
    int         nTriggerTimeoutMs = 500;                // 20261031 ZJH 软触发后等帧的超时毫秒
    // 20260929 ZJH M9 C4（设备窗口「工位」页）：硬触发的边沿与触发延时（JSON trigger.activation / trigger.delayUs；缺键 = 上升沿、不延时，老方案语义不变）。
    // 原来边沿在装配层写死上升沿、没有延时；且 toJson 只写 mode / timeoutMs，trigger 下别的键一存盘就丢
    QString     strTriggerActivation = QStringLiteral("RisingEdge");   // RisingEdge / FallingEdge
    int         nTriggerDelayUs = 0;                                    // ≥ 0；0 = 不下发 TriggerDelay
    // 20260929 ZJH M9 C6b：IO 触发（trigger.mode = Io 时才有意义；JSON trigger.ioDevice / ioLine / ioEdge，只在 Io 模式写出）
    QString     strIoDevice;                                            // 方案 io.devices 里的设备名
    int         nIoLine = 0;                                            // 输入线号（0 起）
    QString     strIoEdge = QStringLiteral("RisingEdge");              // RisingEdge / FallingEdge
    // 20261013 ZJH Q10a-T4 硬触发同步（trigger.mode = HardwareSync 时才有意义；JSON trigger.syncDevice / syncLine / syncPulseMs，只在这个模式写出）：
    // 视觉的 IO 输出线接到相机的触发输入——工位的触发 = 在这根线上打一个脉冲（同一根线上的相机同一刻曝光）
    QString     strSyncDevice;                                          // 方案 io.devices 里的设备名
    int         nSyncLine = 0;                                          // 输出线号（0 起）
    int         nSyncPulseMs = 5;                                       // 脉宽（1–1000 ms）
    // 20260929 ZJH M9 C6b：结果信号（JSON outputs: {device, okLine, ngLine, pulseMs}；没配 device 就不写这个键）——每条记录按 OK / NG 打一个脉冲
    QString     strOutputDevice;                                        // 空 = 不出结果信号
    int         nOkLine = -1;                                           // -1 = 不接
    int         nNgLine = -1;  // 20261031 ZJH NG 信号的输出线，-1 = 不接
    int         nOutputPulseMs = 50;  // 20261031 ZJH 结果信号的脉宽毫秒
    // 20260929 ZJH M9 C6c：多帧采集（JSON capture.steps；空 = 普通单帧，没配就不写这个键）
    QVector<CaptureStep> vecCaptureSteps;
    // 20260903 ZJH 终审 I5：工位线程喂看门狗的期望周期（JSON 可选键 heartbeatMs，工位级）。喂狗间隔 = 一轮流程
    // 的耗时（取到帧就一路跑到发布记录才回到循环顶），周期定得比现场节拍短就会每轮 Warn、十轮升 Alarm，把真报警
    // 全淹掉（WorkerHost 幽灵 worker 那次的教训）。缺省 2000 ms 对得上 v1 模板算子 delayMs 上界 1000 ms 的两倍余量；
    // S1 的形状匹配/卡尺在大图上单轮过秒是常态，现场按实际节拍往上调
    int         nHeartbeatMs = 2000;
    // 20260903 ZJH S1 节拍预算（JSON 可选键 budgetMs，工位级，缺省 0 = 不限）：runOne 组 RunContext 时填 nDeadlineUs =
    // nowUs + budgetMs，引擎在节点间查、算子在长循环里查 deadlinePassed()。S0-b3 终审 M2 指出这个 abi 字段没有生产写入方，
    // 这里就是那个写入方。与 heartbeatMs 的关系：预算是「一轮该多快」，心跳是「多久没喂狗算失联」，前者应明显小于后者
    int         nBudgetMs = 0;
    int         nQueueCapacity = kDefaultFrameQueueCapacity;  // 20261031 ZJH 帧队列容量，满了丢最旧的
    qint64      nQueueMaxAgeMs = kDefaultFrameMaxAgeMs;       // 20261031 ZJH 帧在队列里最多放多久（毫秒），过期丢掉
    QString     strCalibration;  // 20261031 ZJH 引用的标定名，空 = 不用标定。20261111 ZJH P4：这是**主相机**（lstCameras 第一台 / 图像源 camera 为空那一路）的那一份
    // 20261111 ZJH P4（用户 11-11：多路检测工位每台相机各自一份标定）：其余相机各自的标定文件（相机名 → 相对 recipes 的路径），
    // JSON 键 cameraCalibrations **只在非空时写**——单相机工位与老方案存盘逐字节不变；老程序读到它当未知键原样保留。
    // 按**相机**归属（不按图像源节点：两路共用一台相机就只有一份）。不自动复制：没做的那一路就是没标定
    QMap<QString, QString> mapCameraCalibrations;
    // 20261111 ZJH P4：相机名规整成标定键：空 / 就是主相机（lstCameras 第一台）= 空串（主相机那一份），其余原名
    QString     calibKeyOf(const QString& strCamera) const;
    // 20261111 ZJH P4：这台相机的标定文件（空 / 主相机 = strCalibration，其余查 mapCameraCalibrations；没有 = 空串）
    QString     calibrationOf(const QString& strCamera) const;
    // 20261111 ZJH P4：写这台相机的标定文件（空路径 = 删掉这一份）
    void        setCalibrationOf(const QString& strCamera, const QString& strPath);
    // 20261111 ZJH P4 评审 S1：改相机表（增 / 删 / 换 / 重排）的**唯一入口**。标定一律按相机名归属：改之前 strCalibration 属于旧的第一台、改之后属于新的第一台——
    // 这里把每台相机的标定按名字重新对齐（旧第一台的挪进 cameraCalibrations[旧名]，新第一台表里有的提升成 strCalibration，被移走的相机的标定按名字留着：
    // 加回来 / 改回名字就找得回，谁也不白拿别人的）。相机「改名」= 换了一台新相机：它没有标定，旧名字下的文件仍留在表里。
    // 没动过相机表的方案不走这里，存盘逐字节不变（这是「老方案原样读写」承诺的边界：动了相机表就可能多出 cameraCalibrations 项）
    void        setCameras(const QStringList& lstNew);
    Flow        flow;            // 20261031 ZJH 本工位的流程（节点与连线）
    QJsonObject extra;           // 20261031 ZJH 未知键原样保留，存盘时写回

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH queue.policy 只认 DropOldest（v1）
    QJsonObject toJson() const;  // 20261031 ZJH 写回方案 JSON，未知键一并写出
};

}
