#pragma once
// 20260929 ZJH M9 C4b（裁定 M9-f / M9-j / M9-l，设计 docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md §1 C4）：
// 「设备」窗口——两页：
//   · 相机：左栏方案里的相机（名 · 品牌 · 序列号 · 状态）与发现的相机（插件枚举，可「加入方案」）；中间实时预览；右栏参数表
//     （曝光、增益、帧率、像素格式、ROI、包大小：方案值 / 相机当前值 / 新值 / 范围）。即时参数在线直写并写回方案；结构参数写回方案后问要不要重建相机。
//   · 工位：绑定表（工位 ↔ 相机 ↔ 触发模式 / 触发线 / 边沿 / 延时 / 超时），应用前先预检（Solution::bindingProblem），过了才写回方案并问要不要重建。
//     20260929 ZJH M9 C6d：同一张表加 IO 触发（设备 / 输入线 / 沿）与结果输出（设备 / OK、NG 线 / 脉冲）几列；多帧采集步数在说明列只读显示。
//   · IO（M9 C6d）：方案里的 IO 设备；右栏看各路输入、点按钮开关输出、调光源亮度（手动写入由组合根记审计）。IO 页可见时每 300 ms 回读一次。
// 形态同节点设置窗口：非模态顶层窗口、关窗只隐藏（组合根栈上单例）。**不认识装配层**——参数描述、在线改参、预览、重建、枚举、相机状态
// 都走组合根给的钩子（main.cpp 接），本类只读写方案（Solution 的写回接口自己置脏、记审计）。改参要「设备设置」权限（EditDevice），提交时再查一次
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

class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QTimer;

namespace quartz::ui {

class ImageViewPort;
class PreviewBridge;

// 20260929 ZJH M9 C6d：IO 设备此刻的样子（IO 页轮询用；组合根从装配层的设备读来填）
struct IoSnapshot {
    QString       strBrand;             // 品牌（显示用）
    bool          bConnected = false;   // 连着没
    QVector<bool> vecInputs;            // 各路输入（下标 = 线号）
    QVector<bool> vecOutputs;           // 各路输出
    QVector<int>  vecLights;            // 各路光源亮度 0–1000（设备没有光源通道 = 空）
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
    std::function<bool(const QString& strDevice, int nLine, bool bOn, QString* pErr)> fnIoWrite;
    std::function<bool(const QString& strDevice, int nChannel, int nLevel, QString* pErr)> fnIoLight;
    // 20261014 ZJH Q10c 评审 B-I3b：动作进行中的装配工位（空 = 没有）——导入被装配工位引用的采集序列要重装，动作进行中不导（重装会中止它）
    std::function<QString()> fnAsmBusy;
    // 20261014 ZJH Q10c 评审 B-I4：装配好的 IO 设备 → 光源路数（采集序列列表核光源通道上限；不知道 = 不在表里或 −1）
    std::function<QMap<QString, int>()> fnIoLightCounts;
};

class DeviceWindow : public QWidget {
    Q_OBJECT
public:
    DeviceWindow(vision::Solution& solution, DeviceHooks hooks, PreviewBridge* pBridge, QWidget* pParent = nullptr);
    ~DeviceWindow() override;

    void open();      // 两页都按方案现况刷新，显示并置前
    void refresh();   // 只刷新不弹窗（换型之后窗口开着时用）

signals:
    void solutionEdited();   // 方案被改了（已置脏）：组合根据此让别的窗口跟着刷新

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 关窗先退预览，别把相机丢在预览里

private:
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
    QString currentCamera() const;
    // ---- 工位页 ----
    QWidget* buildStationPage();
    void refreshStationTable();
    void onApplyStations();                   // 20261004 ZJH 不再挂在「应用」按钮上：工位表改了停手 1.5 s 自动调（m_pStationTimer）
    // ---- IO 页（M9 C6d） ----
    QWidget* buildIoPage();
    void refreshIoList();                     // 方案里的 IO 设备（选回原来那台）
    void onIoSelected();                      // 换了设备：按它的路数重建右栏（输入灯、输出开关、光源行）
    void applyIoSnapshot(const IoSnapshot& snap);   // 把回读的状态画到右栏（光源框不跟：免得冲掉正在输的数）
    void pollIo();                            // IO 页可见时定时回读；设备没了 / 路数变了就重建右栏
    void onIoOutputClicked(const QString& strDevice, int nLine, bool bOn);
    void onIoLightSet(const QString& strDevice, int nChannel, int nLevel);
    QString currentIoDevice() const;
    // ---- 20261014 ZJH Q10c-T4 采集序列页（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R11）----
    QWidget* buildAcqPage();
    void refreshAcqList();                    // 方案里的序列（名字、通道数、图像名、可用 / 问题）
    void onImportAcq();                       // 导入 .seq：选文件 → 名字取文件名 → 重名问覆盖 → 写进方案（被装配工位引用着就重装）
public:
    // 20261014 ZJH Q10c-T4 用例口子（与点按钮同一条路，跳过选文件框）：导入一份文件；bConfirmOverwrite = 重名时替人答「覆盖」与否
    bool importAcqFileForTest(const QString& strPath, bool bConfirmOverwrite);
    QTableWidget* acqTable() const { return m_pAcqTable; }   // 20261014 ZJH 列表（用例读行）
    QString acqStatusText() const;                           // 20261014 ZJH 页脚的字（用例核导入结果）
    QStringList acqParamSetRowsForTest() const;              // 20261014 ZJH 评审 B-I5：参数集表的行（「相机|集|参数」）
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
    void setStatus(QLabel* pLabel, const QString& strText, bool bError);

    vision::Solution&            m_solution;
    DeviceHooks                  m_hooks;
    PreviewBridge*               m_pBridge = nullptr;
    QTabWidget*                  m_pTabs = nullptr;
    // 相机页
    QListWidget*                 m_pListCams = nullptr;     // 方案里的相机（每项 data = 相机名）
    QListWidget*                 m_pListFound = nullptr;    // 发现的相机（每项 data = 品牌 \t 序列号）
    QPushButton*                 m_pBtnAddFound = nullptr;
    QPushButton*                 m_pBtnPreview = nullptr;   // 可勾选：勾上 = 预览中
    QLabel*                      m_pLblPreview = nullptr;
    std::unique_ptr<ImageViewPort> m_pView;                 // 预览视图（引擎按系统设置）
    QTableWidget*                m_pFeatTable = nullptr;
    QVector<DeviceFeatureRow>    m_vecFeatRows;             // 与参数表行一一对应
    QMap<int, QString>           m_mapInitial;              // 行号 → 编辑器初始值（判断用户改没改）；20261004 起写成功后更新成新值
    QString                      m_strFeatCam;              // 20261004 ZJH 参数表此刻对应的相机（换相机时排着的改动要写给原来那台，不能用 currentCamera）
    QSet<int>                    m_setFeatDirty;            // 20261004 ZJH 改过、还没写的行
    QStringList                  m_lstStructPending;        // 20261004 ZJH 已写进方案、等重装的结构参数（中文名，状态行说）
    QTimer*                      m_pFeatTimer = nullptr;    // 20261004 ZJH 即时参数 0.3 s 防抖（拖数值框箭头时不逐个值都写相机）
    QTimer*                      m_pStructTimer = nullptr;  // 20261004 ZJH 结构参数停手 1.5 s 再重装（连续改宽、高只重装一次）
    QLabel*                      m_pLblFeat = nullptr;
    QString                      m_strPreviewCam;           // 正在预览的相机（空 = 没在预览）
    bool                         m_bFirstPreviewFrame = true;   // 新一轮预览的第一帧要适配窗口
    QTimer*                      m_pPollTimer = nullptr;        // 预览中每秒一次 pollPreview
    // 工位页
    QTableWidget*                m_pStationTable = nullptr;
    QVector<StationBindingRow>   m_vecBindRows;             // 与绑定表行一一对应（隐藏字段从这里带）
    QTimer*                      m_pStationTimer = nullptr; // 20261004 ZJH 工位表改了停手 1.5 s 自动应用并重装（原「应用」按钮删了）
    QLabel*                      m_pLblStation = nullptr;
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
    QPushButton*                 m_pBtnAcqImport = nullptr; // 「导入 .seq 文件…」
    QLabel*                      m_pLblAcq = nullptr;       // 页脚（导入结果、出错）
    QTableWidget*                m_pParamSetTable = nullptr;   // 20261014 ZJH Q10c 评审 B-I5：相机参数集（只读：相机 / 参数集 / 参数）
};

}
