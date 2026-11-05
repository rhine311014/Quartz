#pragma once
// 20260929 ZJH M9 C4b（裁定 M9-f / M9-j / M9-l，设计 docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md §1 C4）：
// 「设备」窗口——两页：
//   · 相机：左栏方案里的相机（名 · 品牌 · 序列号 · 状态）与发现的相机（插件枚举，可「加入方案」）；中间实时预览；右栏参数表
//     （曝光、增益、帧率、像素格式、ROI、包大小：方案值 / 相机当前值 / 新值 / 范围）。即时参数在线直写并写回方案；结构参数写回方案后问要不要重建相机。
//   · 工位：绑定表（工位 ↔ 相机 ↔ 触发模式 / 触发线 / 边沿 / 延时 / 超时），应用前先预检（Solution::bindingProblem），过了才写回方案并问要不要重建。
//     20260929 ZJH M9 C6d：同一张表加 IO 触发（设备 / 输入线 / 沿）与结果输出（设备 / OK、NG 线 / 脉冲）几列；多帧采集步数在说明列只读显示。
//   · IO（M9 C6d）：方案里的 IO 设备；右栏看各路输入、点按钮开关输出、调光源亮度（手动写入由组合根记审计）。IO 页可见时每 300 ms 回读一次。
//   · 运动（Q11b-T5）：方案里的运动设备；右栏看连接、状态位、各轴位置，按步长点动、停止全部轴、复位故障（点动经装配工位的触发中枢借用，
//     点动 / 停止 / 复位由组合根记审计；停止不要权限）。运动页可见时每 300 ms 回读一次。
//   · 通讯（Q15b）：通讯插件实例（CommPage：增删、改参数、启停、看日志）与两条内置条目的状态；走组合根给的 CommHooks（10应用/DeviceCommHooks），
//     要「通讯设置」权限（EditComm）。页可见时每 1 s 刷一次计数。
// 形态同节点设置窗口：非模态顶层窗口、关窗只隐藏（组合根栈上单例）。**不认识装配层**——参数描述、在线改参、预览、重建、枚举、相机状态
// 都走组合根给的钩子（main.cpp 接），本类只读写方案（Solution 的写回接口自己置脏、记审计）。改参要「设备设置」权限（EditDevice），提交时再查一次
#include "CommUiTypes.h"   // 20261020 ZJH Q15b：通讯页的界面侧类型与钩子
#include "DeviceFeatureModel.h"
#include "StationBindingModel.h"

#include <QMap>
#include <QSet>      // 20261004 ZJH m_setFeatDirty
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>
#include <memory>

class QDoubleSpinBox;   // 20261014 ZJH Q11b-T5 运动页点动步长
class QLabel;           // 20261031 ZJH 前置声明：各页的标签与页脚
class QListWidget;      // 20261031 ZJH 前置声明：相机、IO、运动设备列表
class QPushButton;      // 20261031 ZJH 前置声明：按钮
class QSpinBox;         // 20261031 ZJH 前置声明：光源亮度框
class QTableWidget;     // 20261031 ZJH 前置声明：参数表、工位表、采集序列表
class QTabWidget;       // 20261031 ZJH 前置声明：页签容器
class QTimer;           // 20261031 ZJH 前置声明：防抖与回读计时器

namespace quartz::ui {

class CommPage;   // 20261020 ZJH Q15b-P2 通讯页
class EmptyState;   // 20261028 ZJH P3-g：空状态
class ImageViewPort;  // 20261031 ZJH 前置声明：预览视图
class PreviewBridge;  // 20261031 ZJH 前置声明：预览桥（相机帧送到界面线程）

// 20260929 ZJH M9 C6d：IO 设备此刻的样子（IO 页轮询用；组合根从装配层的设备读来填）
struct IoSnapshot {
    QString       strBrand;             // 品牌（显示用）
    bool          bConnected = false;   // 连着没
    QVector<bool> vecInputs;            // 各路输入（下标 = 线号）
    QVector<bool> vecOutputs;           // 各路输出
    QVector<int>  vecLights;            // 各路光源亮度 0–1000（设备没有光源通道 = 空）
};

// 20261014 ZJH Q11b-T5 运动设备此刻的样子（运动页右栏，设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §5）
// 20261014 ZJH Q11b 评审 A-M3 / A-M4：各轴各报状态（各轴一行显示）；轴名只在建右栏时取（bNames）；A-S2 带停止锁存
struct MotionSnapshot {
    QString         strBrand;             // 20261014 ZJH 品牌（显示用）
    bool            bConnected = false;   // 20261014 ZJH 连着没
    bool            bHeld = false;        // 20261014 ZJH 评审 A-S2 被「停止」锁住了（「解除停止」才放开）
    unsigned int    nFlags = 0;           // 20261014 ZJH 全部轴合起来的状态位（MotionAbi.h 的 QUARTZ_MOTION_ST_*；由各轴合成）
    int             nFaultCode = 0;       // 20261014 ZJH 故障码（故障位为 1 时有效：第一根故障轴的）
    int             nAxisCount = 0;       // 20261014 ZJH 轴数（回读时据此判要不要重建右栏）
    QStringList     lstAxisNames;         // 20261014 ZJH 各轴名（下标 = 轴号；只在要轴名时填）
    QVector<double> vecPos;               // 20261014 ZJH 各轴位置（读不出 = NaN）
    QVector<unsigned int> vecAxisFlags;   // 20261014 ZJH 评审 A-M3 各轴状态位（读不出 = 0）
    QVector<int>    vecAxisFault;         // 20261014 ZJH 评审 A-M3 各轴故障码
    bool            bCanReset = false;    // 20261014 ZJH 插件有复位故障
    QString         strReadErr;           // 20261014 ZJH 位置 / 状态读不出的原因（空 = 都读到了；读不出时位置 NaN、状态位 0）
};

// 20261014 ZJH Q11b 评审 A-S1 / B-S1：点动的进度（一次只一笔；组合根在界面线程上推进，界面不阻塞、途中照样能按停止）
struct MotionJogState {
    bool    bActive = false;    // 20261014 ZJH 有一笔在走
    QString strDevice;          // 20261014 ZJH 在走那一笔的设备
    int     nAxis = -1;         // 20261014 ZJH 在走那一笔的轴
    quint64 nSeq = 0;           // 20261014 ZJH 收尾过的笔数（每收尾一笔加一；窗口据此认新结论）
    bool    bLastOk = false;    // 20261014 ZJH 最近收尾的那一笔到位了没有
    QString strLast;            // 20261014 ZJH 最近收尾的那一笔的结论（给人看）
};

// 20260929 ZJH 组合根给的钩子。任何一个为空，窗口里对应的功能按「做不了」处理并如实提示，不崩
struct DeviceHooks {
    std::function<bool(const QString& strCamera, const QString& strKey, vision::FeatureInfo* pOut, QString* pErr)> fnFeatureInfo;   // 相机参数描述（装配层控制锁内）
    std::function<bool(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr)> fnApplyLive;        // 在线直写即时参数
    std::function<bool(const QString& strCamera, bool bEnter, QString* pErr)> fnPreview;                                             // 进 / 出预览
    std::function<bool(const QString& strCamera)> fnIsPreviewing;                                                                     // 还在不在预览（重建会把它清掉）
    // 停 → 重装配 → bRunAfter 为真才起。20261004 ZJH 原来是钩子自己判「原来在跑才起」；改成调用方说：绑相机后重装失败要退回原绑定再装一次，
    // 第一次失败已经把产线停了，第二次要按**绑定之前**的运行状态起，钩子自己判只会看到「停着」
    std::function<bool(bool bRunAfter, QString* pErr)> fnRebuild;
    std::function<bool()> fnRunning;                                                                                                  // 20261004 ZJH 产线此刻在不在跑
    std::function<QVector<vision::CameraInfo>()> fnEnumerate;                                                                         // 插件枚举到的相机
    std::function<QString(const QString& strCamera)> fnCameraState;                                                                   // 相机名 → 状态文字；空 = 没装配
    // 20260929 ZJH M9 C6d：IO 页——读设备此刻的样子（没装配返回假）、手动写一路输出、手动设一路光源（后两个由组合根记审计）
    std::function<bool(const QString& strDevice, IoSnapshot* pOut, QString* pErr)> fnIoSnapshot;
    std::function<bool(const QString& strDevice, int nLine, bool bOn, QString* pErr)> fnIoWrite;  // 20261031 ZJH 手动写一路输出（组合根记审计）
    std::function<bool(const QString& strDevice, int nChannel, int nLevel, QString* pErr)> fnIoLight;  // 20261031 ZJH 手动设一路光源亮度（组合根记审计）
    // 20261014 ZJH Q10c 评审 B-I3b：动作进行中的装配工位（空 = 没有）——导入被装配工位引用的采集序列要重装，动作进行中不导（重装会中止它）
    std::function<QString()> fnAsmBusy;
    // 20261014 ZJH Q10c 评审 B-I4：装配好的 IO 设备 → 光源路数（采集序列列表核光源通道上限；不知道 = 不在表里或 −1）
    std::function<QMap<QString, int>()> fnIoLightCounts;
    // 20261014 ZJH Q11b-T5 运动页（评审后）——读设备此刻的样子（bNames = 连轴名一起取，建右栏时要；没装配返回假）、
    // 点动一根轴（步长带正负；起一笔就返回：经装配工位的触发中枢借用、下发，之后组合根在界面线程上读状态收尾——fnMotionJogState 看进度与结论）、
    // 停止（锁住这台设备、中止全部轴、收掉在途点动、中止在跑的动作；页面上不另查权限）、解除停止、复位报故障的轴；都由组合根记审计
    std::function<bool(const QString& strDevice, bool bNames, MotionSnapshot* pOut, QString* pErr)> fnMotionSnapshot;
    std::function<bool(const QString& strDevice, int nAxis, double dStep, QString* pErr)> fnMotionJog;  // 20261031 ZJH 点动一根轴，步长带正负，起一笔就返回
    std::function<MotionJogState()> fnMotionJogState;  // 20261031 ZJH 点动的进度与最近一笔的结论
    std::function<bool(const QString& strDevice, QString* pErr)> fnMotionHalt;  // 20261031 ZJH 停止：锁住设备并中止全部轴
    std::function<bool(const QString& strDevice, QString* pErr)> fnMotionRelease;                       // 20261031 ZJH 解除停止锁
    std::function<bool(const QString& strDevice, QString* pErr)> fnMotionReset;  // 20261031 ZJH 复位报故障的轴
    // 20261020 ZJH Q15b-P1：「通讯」页的钩子（组合根的 installCommHooks 装；各成员为空 = 对应功能做不了）
    CommHooks comm;
};

class UndoSession;   // 20261025 ZJH P2-b3：方案会话的撤销栈
struct CommUndoStep;  // 20261025 ZJH P2-b3b：通讯页登记的一步

// 20261031 ZJH 设备窗口：相机、工位、IO、运动、采集序列、通讯六页，只读写方案，其余都走组合根的钩子
class DeviceWindow : public QWidget {
    Q_OBJECT
public:
    DeviceWindow(vision::Solution& solution, DeviceHooks hooks, PreviewBridge* pBridge, QWidget* pParent = nullptr);  // 20261031 ZJH 方案引用、钩子与预览桥都由组合根给
    ~DeviceWindow() override;  // 20261031 ZJH 缺省析构，定义放在源文件里，那里预览视图是完整类型

    void open();      // 两页都按方案现况刷新，显示并置前
    // 20261027 ZJH P2-h3（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：挂成主窗口调机态的一页时用这两个——
    // enterPage = open 去掉显示 / 置前（主窗口按页号摆它）；leavePage = 原来关窗做的事（防抖中的改动写掉、退预览、停回读、通讯页交改动）
    void enterPage();
    void leavePage();  // 20261031 ZJH 离开这一页：写掉防抖中的改动、退预览、停回读
    void refresh();   // 只刷新不弹窗（换型之后窗口开着时用）
    // 20261025 ZJH P2-b3（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b3 细则」）：方案会话的撤销栈——调机态改的相机参数、
    // 工位绑定 / 触发 / IO / 输出、加相机、导入采集序列登记进去；撤 / 重做之前先把还在防抖的改动写掉。nullptr = 不登记
    void setUndoSession(UndoSession* pSession);
    // 20261025 ZJH P2-b3 评审 1 / 9：快照还原之后组合根叫（结构变了的在重装之后）——按方案重读相机列表、参数表、工位表、采集序列（不重新枚举相机、
    // 不碰 IO / 运动页）；bStructural 真：重装已做，参数页排着的结构重装作废（不再重装一次、不说「已重装生效」）
    void refreshAfterUndo(bool bStructural);
    // 20261026 ZJH P2-c3 评审 I4：别处（图像源页）改了这台相机的参数——开着、看的正是它才重建参数表；先把这里防抖中的改动写掉（不吞掉）
    void refreshFeatureTableFor(const QString& strCamera);
    // 20261025 ZJH P2-b3 评审 13：本窗口是顶层窗口，主窗口的 Ctrl+Z 在这里不响应——自己挂快捷键，经组合根走主窗口同一条撤 / 重做路；
    // fn 交回给人看的那句（写当前页的页脚），*pOk = 撤成了、没有告警。
    // 20261027 ZJH P2-h3：挂成主窗口的页（不是顶层窗口）时不建——主窗口自己的 Ctrl+Z 管得着这里，两个同键快捷键在同一个窗口里会互相顶掉（谁都不响）
    void setUndoRedoFn(std::function<QString(bool bUndo, bool* pOk)> fn);
    // 20261020 ZJH Q15b-P2：通讯插件宿主的两条推送（09 收不到 10 的信号类型，组合根 connect 过来）——实例变了 / 某实例日志多了
    void commInstancesChanged();
    void commLogChanged(int nId);  // 20261031 ZJH 某个通讯实例的日志多了（带实例编号）
    CommPage* commPageForTest() const { return m_pCommPage; }   // 20261020 ZJH 只给用例：通讯页本身
    bool showCommPageForTest();                                 // 20261020 ZJH 只给用例：切到通讯页（与点页签同一条路）

signals:
    void solutionEdited();   // 方案被改了（已置脏）：组合根据此让别的窗口跟着刷新

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 关窗先退预览，别把相机丢在预览里

private:
    bool undoRecording() const;   // 20261025 ZJH P2-b3：此刻改的要不要登记（有会话且调机态）
    QLabel* currentPageStatus() const;   // 20261025 ZJH P2-b3：当前页的页脚（撤 / 重做结果写这里）
    void recordCommStep(const CommUndoStep& step);   // 20261025 ZJH P2-b3b：通讯页的一步登记进会话（撤 / 重做之后通讯页跟上）
    void flushPendingForUndo();   // 20261025 ZJH P2-b3：撤 / 重做之前——相机参数、工位表还在防抖的当场写掉
    // 20261025 ZJH P2-b3：撤 / 重做一组即时相机参数：逐个下发给相机、方案里放回（方案值 Undefined = 原来没设）；下发失败交回假
    struct LiveFeatureChange { QString strKey; QString strCamValue; QJsonValue jvPlan; };
    bool applyLiveFeaturesForUndo(const QString& strCam, const QVector<LiveFeatureChange>& vecChanges, QString* pWhy);  // 20261031 ZJH 逐个下发并放回方案，失败时 pWhy 说原因
    // ---- 相机页 ----
    QWidget* buildCameraPage();
    void refreshCameraList();                 // 方案里的相机
    void refreshFoundList();                  // 发现的相机（调枚举钩子）
    void onCameraSelected();                  // 换了相机：退掉原来的预览、重建参数表
    void rebuildFeatureTable();               // 按当前相机取方案值与描述，逐行放编辑器
    // 20261004 ZJH 用户 10-04「相机界面改了不实时生效」：原来的 onApplyFeatures（点「应用」一次收集全表）删了，改成改一格写一格
    void onFeatureEdited(int nRow, bool bNow);   // 某一格改了：记下；bNow = 立刻写（回车 / 失焦 / 下拉选中），否则 0.3 s 防抖
    void flushFeatureEdits();                    // 把记下的格逐个按 planFeatureEdit 写进相机 / 方案（结构参数只写方案、攒着等重装）
    void flushStructural();                      // 攒着的结构参数一次重装（停手 1.5 s），原来在预览就接着预览
    void onAddFoundCamera();                  // 发现的相机 → 加入方案
    void onPreviewToggled(bool bStart);       // 开始 / 停止预览
    void onPreviewFrame();                    // 预览桥来帧（界面线程）
    void stopPreviewIfAny();                  // 有预览就退掉（关窗、换相机、重建前）
    void pollPreview();                       // 预览中每秒问一次还在不在预览：别处重装配会把预览清掉，窗口要跟着收回
    QString currentCamera() const;            // 20261031 ZJH 相机列表此刻选中的相机名（没选为空）
    // ---- 工位页 ----
    QWidget* buildStationPage();
    void refreshStationTable();               // 20261031 ZJH 按方案重摆绑定表
    void onApplyStations();                   // 20261004 ZJH 不再挂在「应用」按钮上：工位表改了停手 1.5 s 自动调（m_pStationTimer）
    // ---- IO 页（M9 C6d） ----
    QWidget* buildIoPage();
    void refreshIoList();                     // 方案里的 IO 设备（选回原来那台）
    void onIoSelected();                      // 换了设备：按它的路数重建右栏（输入灯、输出开关、光源行）
    void applyIoSnapshot(const IoSnapshot& snap);   // 把回读的状态画到右栏（光源框不跟：免得冲掉正在输的数）
    void pollIo();                            // IO 页可见时定时回读；设备没了 / 路数变了就重建右栏
    // 20261029 ZJH 审核 A7-4：回读并刷右栏。bDeferRebuild = 从右栏自己的输出按钮来（clicked 的槽里）——要重建时推迟一拍，
    // 不当场删掉正在发 clicked 的按钮（同运动页 refreshMotion）；定时器那条路当场重建
    void refreshIo(bool bDeferRebuild);
    void onIoOutputClicked(const QString& strDevice, int nLine, bool bOn);  // 20261031 ZJH 点了某一路输出开关
    void onIoLightSet(const QString& strDevice, int nChannel, int nLevel);  // 20261031 ZJH 某一路光源亮度改了
    QString currentIoDevice() const;          // 20261031 ZJH IO 列表此刻选中的设备名
    // ---- 20261014 ZJH Q11b-T5 运动页（设计 §5，裁定 Q11b-R7）----
    QWidget* buildMotionPage();
    void refreshMotionList();                 // 20261014 ZJH 方案里的运动设备（选回原来那台）
    void onMotionSelected();                  // 20261014 ZJH 换了设备：按它的轴数重建右栏（状态、各轴、点动）
    void applyMotionSnapshot(const MotionSnapshot& snap);   // 20261014 ZJH 把回读的状态与位置画到右栏
    void pollMotion();                        // 20261014 ZJH 运动页可见时定时回读；设备没了 / 轴数变了就重建右栏
    // 20261014 ZJH Q11b-T6 自查：回读并刷右栏。bDeferRebuild = 从右栏自己的按钮来（点动 / 停止 / 复位的槽里）——要重建时推迟一拍，
    // 不当场删掉正在发 clicked 的按钮（记忆「控件在自己的信号里被删」）；定时器那条路当场重建
    void refreshMotion(bool bDeferRebuild);
    void onMotionJog(const QString& strDevice, int nAxis, int nSign);   // 20261014 ZJH 点动（要「设备设置」权限）
    void onMotionHalt(const QString& strDevice);    // 20261014 ZJH 停止（页面上不另查权限：设备窗口本身只给调机态、有「设备设置」权限的人开）
    void onMotionRelease(const QString& strDevice);  // 20261014 ZJH 评审 A-S2 解除停止（要「设备设置」权限）
    void updateMotionButtons();                     // 20261014 ZJH 按权限、锁存、有没有点动在走刷按钮（停止总能按）
    // 20261014 ZJH 有新收尾的一笔点动就把结论写进页脚（回读与各按钮的槽开头都先收：按钮自己的反馈写在后面，不被回读盖掉）
    void absorbJogResult();
    void onMotionReset(const QString& strDevice);   // 20261014 ZJH 复位故障（要「设备设置」权限）
    QString currentMotionDevice() const;            // 20261031 ZJH 运动列表此刻选中的设备名
    // ---- 20261014 ZJH Q10c-T4 采集序列页（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R11）----
    QWidget* buildAcqPage();
    void refreshAcqList();                    // 方案里的序列（名字、通道数、图像名、可用 / 问题）
    void onImportAcq();                       // 导入 .seq：选文件 → 名字取文件名 → 重名问覆盖 → 写进方案（被装配工位引用着就重装）
public:
    // 20261014 ZJH Q10c-T4 用例口子（与点按钮同一条路，跳过选文件框）：导入一份文件；bConfirmOverwrite = 重名时替人答「覆盖」与否
    bool importAcqFileForTest(const QString& strPath, bool bConfirmOverwrite);
    // 20261025 ZJH P2-b3 用例口子：相机页的参数表 / 相机列表 / 发现列表、工位表、「加入方案」（与点按钮同一条路）
    QTableWidget* featureTableForTest() const { return m_pFeatTable; }
    QListWidget* cameraListForTest() const { return m_pListCams; }  // 20261031 ZJH 只给用例：方案相机列表
    QListWidget* foundListForTest() const { return m_pListFound; }  // 20261031 ZJH 只给用例：发现的相机列表
    QTableWidget* stationTableForTest() const { return m_pStationTable; }  // 20261031 ZJH 只给用例：工位绑定表
    void addFoundCameraForTest() { onAddFoundCamera(); }     // 20261031 ZJH 只给用例：按「加入方案」
    QTableWidget* acqTable() const { return m_pAcqTable; }   // 20261014 ZJH 列表（用例读行）
    QString acqStatusText() const;                           // 20261014 ZJH 页脚的字（用例核导入结果）
    QStringList acqParamSetRowsForTest() const;              // 20261014 ZJH 评审 B-I5：参数集表的行（「相机|集|参数」）
    // 20261014 ZJH Q11b-T5 运动页的用例口子（与点按钮同一条路）
    bool showMotionPageForTest();                            // 20261014 ZJH 切到运动页（有这一页返回真）
    QStringList motionDeviceItemsForTest() const;            // 20261014 ZJH 左列的项（设备名）
    QStringList motionAxisRowsForTest() const;               // 20261014 ZJH 右栏各轴（「轴号|轴名|位置」）
    QString motionStateText() const;                         // 20261014 ZJH 右栏顶上的状态行
    QString motionStatusText() const;                        // 20261014 ZJH 页脚（操作反馈）
    bool jogMotionForTest(int nAxis, int nSign, double dStep);   // 20261014 ZJH 设步长后按某根轴的 − / +（按钮灰着 = 假）
    bool haltMotionForTest();                                // 20261014 ZJH 按「停止」
    bool resetMotionForTest();                               // 20261014 ZJH 按「复位故障」（灰着 = 假）
    bool releaseMotionForTest();                             // 20261014 ZJH 评审 A-S2 按「解除停止」（灰着 = 假）
    QStringList motionAxisStatesForTest() const;             // 20261014 ZJH 评审 A-M3 右栏各轴的状态格
    bool selectMotionDeviceForTest(const QString& strDevice);   // 20261014 ZJH 在左列选一台（有这一项返回真）
    bool motionJogActiveForTest() const;                     // 20261014 ZJH 评审 A-S1 有没有一笔点动在走
    // 20261029 ZJH 审核 A7-4 IO 页的用例口子（与点按钮同一条路）
    bool showIoPageForTest();                                // 20261029 ZJH 切到 IO 页（有这一页返回真）
    int ioOutputCountForTest() const;                        // 20261029 ZJH 右栏输出按钮个数（右栏收起 = 0）
    bool clickIoOutputForTest(int nLine);                    // 20261029 ZJH 点第 nLine 路输出（没有这一路 / 灰着 = 假）
    QString ioStatusText() const;                            // 20261029 ZJH 页脚（操作反馈）
private:
    // 20261014 ZJH 导入的实际一步。fnAskOverwrite(问话) = 重名时问要不要覆盖（问话里点名正在用它的装配工位）
    bool importAcqFile(const QString& strPath, const std::function<bool(const QString&)>& fnAskOverwrite);
    QMap<QString, int> ioLightCounts() const;   // 20261014 ZJH 评审 B-I4：装配好的 IO 设备的光源路数（没接钩子 = 空）
    // ---- 公用 ----
    bool canEdit() const;                     // 当前用户有「设备设置」权限
    bool rebuildNow();   // 20261004 ZJH 直接重装（原 askRebuild 先问「现在重建？」，改了就生效之后不问）、保持原运行态；失败弹框；返回是否重装成功
    // 20261004 ZJH 指定装完起不起、失败弹不弹框；pErr 回传失败原因。rebuildNow = rebuildWith(产线在跑, true, nullptr)
    bool rebuildWith(bool bRunAfter, bool bWarnOnFail, QString* pErr);
    bool productionRunning() const;   // 20261004 ZJH 产线此刻在不在跑（没接钩子按停着算）
    void setStatus(QLabel* pLabel, const QString& strText, bool bError);  // 20261031 ZJH 写一页的页脚，出错时用错误色

    vision::Solution&            m_solution;                   // 20261031 ZJH 方案（组合根所有，本窗口只读写）
    DeviceHooks                  m_hooks;                      // 20261031 ZJH 组合根给的钩子
    UndoSession*                 m_pUndoSession = nullptr;     // 20261025 ZJH P2-b3：方案会话的撤销栈（没接 = 不登记）
    bool                         m_bFlushRegistered = false;   // 20261025 ZJH P2-b3 评审 12：落盘回调只挂一次
    // 20261025 ZJH P2-b3 评审 5：防抖中的改动是不是在调机态改的——登记与否按改的那一刻（切生产态时 main 先切模式再关窗，关窗那次落盘已是生产态）
    bool                         m_bFeatEditInSetup = false;
    bool                         m_bStationEditInSetup = false;  // 20261031 ZJH 工位表防抖中的改动是不是在调机态改的
    std::function<QString(bool, bool*)> m_fnUndoRedo;          // 20261025 ZJH P2-b3 评审 13：窗口里的 Ctrl+Z / Ctrl+Y 走这里
    PreviewBridge*               m_pBridge = nullptr;          // 20261031 ZJH 预览桥（不拥有）
    QTabWidget*                  m_pTabs = nullptr;            // 20261031 ZJH 六个页签的容器
    // 相机页
    QListWidget*                 m_pListCams = nullptr;     // 方案里的相机（每项 data = 相机名）
    QListWidget*                 m_pListFound = nullptr;    // 发现的相机（每项 data = 品牌 \t 序列号）
    QPushButton*                 m_pBtnAddFound = nullptr;  // 20261031 ZJH 「加入方案」按钮
    QPushButton*                 m_pBtnPreview = nullptr;   // 可勾选：勾上 = 预览中
    QLabel*                      m_pLblPreview = nullptr;     // 20261031 ZJH 预览状态文字（预览中、已停、出错原因）
    EmptyState*                  m_pPreviewEmpty = nullptr;   // 20261028 ZJH P3-g：第一次开预览之前代替图位
    std::unique_ptr<ImageViewPort> m_pView;                 // 预览视图（引擎按系统设置）
    QTableWidget*                m_pFeatTable = nullptr;    // 20261031 ZJH 相机参数表
    QVector<DeviceFeatureRow>    m_vecFeatRows;             // 与参数表行一一对应
    QMap<int, QString>           m_mapInitial;              // 行号 → 编辑器初始值（判断用户改没改）；20261004 起写成功后更新成新值
    QString                      m_strFeatCam;              // 20261004 ZJH 参数表此刻对应的相机（换相机时排着的改动要写给原来那台，不能用 currentCamera）
    QSet<int>                    m_setFeatDirty;            // 20261004 ZJH 改过、还没写的行
    QStringList                  m_lstStructPending;        // 20261004 ZJH 已写进方案、等重装的结构参数（中文名，状态行说）
    QTimer*                      m_pFeatTimer = nullptr;    // 20261004 ZJH 即时参数 0.3 s 防抖（拖数值框箭头时不逐个值都写相机）
    QTimer*                      m_pStructTimer = nullptr;  // 20261004 ZJH 结构参数停手 1.5 s 再重装（连续改宽、高只重装一次）
    QLabel*                      m_pLblFeat = nullptr;      // 20261031 ZJH 相机页页脚
    QString                      m_strPreviewCam;           // 正在预览的相机（空 = 没在预览）
    bool                         m_bFirstPreviewFrame = true;   // 新一轮预览的第一帧要适配窗口
    QTimer*                      m_pPollTimer = nullptr;        // 预览中每秒一次 pollPreview
    // 工位页
    QTableWidget*                m_pStationTable = nullptr;
    QVector<StationBindingRow>   m_vecBindRows;             // 与绑定表行一一对应（隐藏字段从这里带）
    QTimer*                      m_pStationTimer = nullptr;  // 20261004 ZJH 工位表改了停手 1.5 s 自动应用并重装（原「应用」按钮删了）
    QLabel*                      m_pLblStation = nullptr;   // 20261031 ZJH 工位页页脚
    // IO 页（M9 C6d）
    QWidget*                     m_pIoPage = nullptr;       // 页本身（判断当前页是不是它）
    QListWidget*                 m_pListIo = nullptr;       // 方案里的 IO 设备（每项 data = 设备名）
    QWidget*                     m_pIoPanel = nullptr;      // 右栏容器
    QWidget*                     m_pIoInner = nullptr;      // 右栏内容（随设备重建）
    QVector<QLabel*>             m_vecInLamps;              // 输入指示（下标 = 线号）
    QVector<QPushButton*>        m_vecOutBtns;              // 输出开关（可勾选：勾上 = 开）
    QVector<QSpinBox*>           m_vecLightSpins;           // 光源亮度
    QLabel*                      m_pLblIoState = nullptr;   // 右栏顶上的连接状态（随右栏重建；轮询时更新）
    QLabel*                      m_pLblIo = nullptr;        // IO 页页脚（操作反馈、出错；轮询不覆盖）
    QTimer*                      m_pIoTimer = nullptr;      // IO 页可见时 300 ms 一次 pollIo
    QString                      m_strIoShown;              // 右栏当前按哪台设备建的（空 = 没建）
    // 20261014 ZJH Q10c-T4 采集序列页
    QTableWidget*                m_pAcqTable = nullptr;     // 列表：名字 / 通道 / 图像 / 状态
    QPushButton*                 m_pBtnAcqImport = nullptr;  // 「导入 .seq 文件…」
    QLabel*                      m_pLblAcq = nullptr;       // 页脚（导入结果、出错）
    QTableWidget*                m_pParamSetTable = nullptr;   // 20261014 ZJH Q10c 评审 B-I5：相机参数集（只读：相机 / 参数集 / 参数）
    // 20261014 ZJH Q11b-T5 运动页
    QWidget*                     m_pMotionPage = nullptr;      // 20261014 ZJH 页本身（判断当前页是不是它）
    QListWidget*                 m_pListMotion = nullptr;      // 20261014 ZJH 方案里的运动设备（每项 data = 设备名）
    QWidget*                     m_pMotionPanel = nullptr;     // 20261014 ZJH 右栏容器
    QWidget*                     m_pMotionInner = nullptr;     // 20261014 ZJH 右栏内容（随设备重建）
    QLabel*                      m_pLblMotionState = nullptr;  // 20261014 ZJH 右栏顶上的状态行（随右栏重建；轮询时更新）
    QDoubleSpinBox*              m_pMotionStep = nullptr;      // 20261014 ZJH 点动步长（随右栏重建）
    QPushButton*                 m_pBtnMotionHalt = nullptr;   // 20261014 ZJH 停止（随右栏重建）
    QPushButton*                 m_pBtnMotionReset = nullptr;  // 20261014 ZJH 复位故障（随右栏重建）
    QPushButton*                 m_pBtnMotionRelease = nullptr;   // 20261014 ZJH 评审 A-S2 解除停止（随右栏重建）
    QVector<QLabel*>             m_vecMotionAxisState;         // 20261014 ZJH 评审 A-M3 各轴状态格
    quint64                      m_nJogSeqSeen = 0;            // 20261014 ZJH 评审 A-S1 已报过结论的点动笔数（新收尾的一笔才报到页脚）
    bool                         m_bMotionHeldShown = false;   // 20261014 ZJH 评审 A-S2 右栏这台此刻锁着（按钮据此灰）
    bool                         m_bMotionCanReset = false;    // 20261014 ZJH 右栏这台的插件能复位故障
    QVector<QLabel*>             m_vecMotionNames;             // 20261014 ZJH 各轴名（下标 = 轴号）
    QVector<QLabel*>             m_vecMotionPos;               // 20261014 ZJH 各轴位置
    QVector<QPushButton*>        m_vecMotionJog;               // 20261014 ZJH 点动按钮（每根轴 −、+ 两颗：下标 2k、2k+1）
    QLabel*                      m_pLblMotion = nullptr;       // 20261014 ZJH 运动页页脚（操作反馈、出错；轮询不覆盖）
    QTimer*                      m_pMotionTimer = nullptr;     // 20261014 ZJH 运动页可见时 300 ms 一次 pollMotion
    QString                      m_strMotionShown;             // 20261014 ZJH 右栏当前按哪台设备建的（空 = 没建）
    CommPage*                    m_pCommPage = nullptr;        // 20261020 ZJH Q15b-P2 通讯页
};

}
