#pragma once
// ============================================================================
// 20261014 ZJH Q10c-T1 采集序列的模型与校验（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §1–§2、裁定 Q10c-R1 / R5）。
//
// 一条序列 = 几条「通道」（每台设备一条，并行执行），通道里按序执行「动作」。格式对齐 MERLIC 26.03 的序列文件 v2.0：
//   {"Version": "2.0", "Lanes": [{"DeviceType": "ImageSource", "DeviceId": "<相机>", "AlternativeParameterSet": null | "<参数集>",
//                                 "Actions": [{"Type": "AcquireImage" | "SetParameter" | "Delay" | "Barrier", "Attributes": {…}}]}]}
// Quartz 扩展：DeviceType "Io"（方案 io.devices 里的设备，只收 SetLight / Delay / Barrier）与动作 SetLight {Channel, Level, ExcludeFromRollback}。
// 方案里存在 acquisition.sequences.<序列名> 下（Solution::acquisition 原样存；只在有序列时写）。
//
// 读入（acqSequenceFromJson）只管结构与类型认不认得（缺键、类型错、动作类型认不得 → 拒并点名到路径）；
// 规则（图像重名、屏障死锁、设备 / 参数集在方案里、不许改结构 / 触发参数、数值范围）归 acqSequenceProblems，全部列出、逐条点名。
// 只用 Qt Core，不碰相机与装配层（执行在 10应用 的执行器里）。
// ============================================================================
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {   // 20261014 ZJH 视觉内核

class Solution;   // 20261014 ZJH 前置声明：校验上下文从方案取

// 20261014 ZJH 通道的设备种类
enum class AcqDeviceType : int {
    ImageSource = 0,   // 相机（方案 cameras 段）
    Io = 1,            // IO / 光源设备（方案 io.devices；Quartz 扩展）
};

// 20261014 ZJH 动作种类
enum class AcqActionType : int {
    AcquireImage = 0,   // 采一张图（图像名在整条序列里唯一）
    SetParameter = 1,   // 写一个相机参数（缺省执行完回滚）
    Delay = 2,          // 等若干毫秒
    Barrier = 3,        // 同名屏障跨通道会合
    SetLight = 4,       // 设一路光源亮度（Quartz 扩展，缺省执行完回滚）
};

// 20261014 ZJH 一个动作（按种类只用其中几项）
struct AcqAction {
    AcqActionType eType = AcqActionType::AcquireImage;   // 20261014 ZJH 动作种类
    QString    strImage;               // AcquireImage：图像名
    QString    strParam;               // SetParameter：参数名
    QString    strValue;               // SetParameter：参数值（文本，下发给相机插件用）
    QJsonValue jvValue;                // SetParameter：参数值的原样 JSON（写回时照原类型写，导入的文件往返不变样；缺省 null = 没有原样值，写 strValue）
    bool       bNoRollback = false;    // SetParameter / SetLight：ExcludeFromRollback（执行完不回滚）
    int        nDelayMs = 0;           // Delay：毫秒
    QString    strBarrier;             // Barrier：屏障名
    int        nChannel = 0;           // SetLight：光源通道
    int        nLevel = 0;             // SetLight：亮度
};

// 20261014 ZJH 一条通道
struct AcqLane {
    AcqDeviceType      eDevice = AcqDeviceType::ImageSource;   // 设备种类
    QString            strDevice;                              // 设备名（相机名 / IO 设备名）
    QString            strParamSet;                            // 备选参数集名（空 = 主参数集，即方案 features；只对相机）
    QVector<AcqAction> vecActions;                             // 动作（按序）
};

// 20261014 ZJH 一条序列
struct AcqSequence {
    QString          strName;     // 序列名（方案里 sequences 的键）
    // 20261014 ZJH 评审 A-M8：文件版本的原样 JSON 值（字符串 "2.0" 或数字都原样写回；主版本只认 2；文件没写 = undefined，写回 "2.0"）
    QJsonValue       jvVersion{QJsonValue::Undefined};
    QVector<AcqLane> vecLanes;    // 通道（并行）
    QJsonObject      extra;       // 顶层认不得的键（如 $schema）原样往返
};

// 20261014 ZJH 读一条序列（strName = 序列名，报错点名用）。结构 / 类型不对返回假并在 *pErr 点名到 JSON 路径（下标从 0 起，同 stations[i]，
// 如 Lanes[1].Actions[0].Attributes.ImageName）。通道与动作里认不得的键拒（拼错的可选键被忽略会悄悄改变回滚行为）；顶层认不得的键（$schema）原样留
bool acqSequenceFromJson(const QString& strName, const QJsonObject& o, AcqSequence* pOut, QString* pErr);
// 20261014 ZJH 写一条序列（Version 照读进来的原样写、代码拼的写 "2.0"；可选键只在有值时写）
QJsonObject acqSequenceToJson(const AcqSequence& seq);

// 20261014 ZJH 校验要看的方案事实
struct AcqCheckContext {
    QStringList                 lstCameras;      // 方案 cameras 段里的相机名
    QMap<QString, QMap<QString, QStringList>> mapParamSets;   // 相机 → 参数集名 → 集里的参数名（cameras.<相机>.paramSets）
    QStringList                 lstIoDevices;    // 方案 io.devices 里的设备名
    // 20261014 ZJH 评审 B-I6：相机 → 品牌（方案 cameras.<相机>.brand；空 = 模拟相机）。MERLIC / HALCON 采集接口写法的参数名（[Consumer]exposure）只有 GenICam 相机认
    QMap<QString, QString>      mapCameraBrand;
    // 20261014 ZJH 评审 B-I4：IO 设备 → 光源路数（装配好的才知道；不在表里或 < 0 = 不知道，不核通道上限）
    QMap<QString, int>          mapIoLights;
};
// 20261014 ZJH 从方案取校验上下文
AcqCheckContext acqCheckContextOf(const Solution& sol);
// 20261014 ZJH 序列的全部问题（空 = 可用）：逐条点名（第几条通道、第几个动作、哪个名字）
QStringList acqSequenceProblems(const AcqSequence& seq, const AcqCheckContext& ctx);
// 20261014 ZJH 屏障会不会互相等死：同名屏障在含它的各通道里出现次数要相同；按「某屏障名在全部含它的通道里都排在最前就一起放行」反复放，
// 放不动还有剩下的 = 死锁。死锁返回真并在 *pWhy 写每条卡住的通道停在哪个屏障
bool acqBarrierDeadlock(const AcqSequence& seq, QString* pWhy);

// 20261014 ZJH 方案采集段里的序列名（升序）
QStringList acqSequenceNames(const Solution& sol);
// 20261014 ZJH 读方案里的一条序列（没有或读不出返回假、写 *pErr）
bool acqSequenceOf(const Solution& sol, const QString& strName, AcqSequence* pOut, QString* pErr);
// 20261014 ZJH 方案里一条序列的问题（读不出也算一条；没有这条序列也算一条；空 = 可用）。mapIoLights = 装配好的 IO 设备的光源路数（给了才核光源通道上限）
QStringList acqSequenceProblemsIn(const Solution& sol, const QString& strName, const QMap<QString, int>& mapIoLights = {});
// 20261014 ZJH 评审 B-I6：参数名去掉采集接口前缀、MERLIC 的 EasyParams 换成 SFNC 名（[Consumer]exposure → ExposureTime、[Device]TriggerMode → TriggerMode）；
// 不带前缀的原样交回。*pbPrefixed = 有没有「[模块]」前缀
QString acqSfncNameOf(const QString& strParam, bool* pbPrefixed = nullptr);

// 20261014 ZJH 动作种类的写法（AcquireImage / SetParameter / Delay / Barrier / SetLight）
QString acqActionTypeKey(AcqActionType eType);
// 20261014 ZJH 通道的称呼「通道 2（Cam1）」（nLane 从 0 起，显示从 1 起；空设备名写「无设备名」）——校验与执行器的报错共用
QString acqLaneLabel(int nLane, const AcqLane& lane);
// 20261014 ZJH 动作的称呼「通道 2（Cam1）动作 3（Delay）」（nAct 从 0 起，须在范围内）
QString acqActionLabel(int nLane, const AcqLane& lane, int nAct);
// 20261014 ZJH 一条序列里全部 AcquireImage 的图像名（按通道、动作顺序）
QStringList acqImageNames(const AcqSequence& seq);

}   // namespace quartz::vision
