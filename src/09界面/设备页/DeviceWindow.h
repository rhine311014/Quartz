#pragma once
// 20260929 ZJH M9 C4b（裁定 M9-f / M9-j / M9-l，设计 docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md §1 C4）：
// 「设备」窗口——两页：
//   · 相机：左栏方案里的相机（名 · 品牌 · 序列号 · 状态）与发现的相机（插件枚举，可「加入方案」）；中间实时预览；右栏参数表
//     （曝光、增益、帧率、像素格式、ROI、包大小：方案值 / 相机当前值 / 新值 / 范围）。即时参数在线直写并写回方案；结构参数写回方案后问要不要重建相机。
//   · 工位：绑定表（工位 ↔ 相机 ↔ 触发模式 / 触发线 / 边沿 / 延时 / 超时），应用前先预检（Solution::bindingProblem），过了才写回方案并问要不要重建。
// 形态同节点设置窗口：非模态顶层窗口、关窗只隐藏（组合根栈上单例）。**不认识装配层**——参数描述、在线改参、预览、重建、枚举、相机状态
// 都走组合根给的钩子（main.cpp 接），本类只读写方案（Solution 的写回接口自己置脏、记审计）。改参要「设备设置」权限（EditDevice），提交时再查一次
#include "DeviceFeatureModel.h"
#include "StationBindingModel.h"

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>
#include <memory>

class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTabWidget;
class QTimer;

namespace quartz::ui {

class ImageViewPort;
class PreviewBridge;

// 20260929 ZJH 组合根给的钩子。任何一个为空，窗口里对应的功能按「做不了」处理并如实提示，不崩
struct DeviceHooks {
    std::function<bool(const QString& strCamera, const QString& strKey, vision::FeatureInfo* pOut, QString* pErr)> fnFeatureInfo;   // 相机参数描述（装配层控制锁内）
    std::function<bool(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr)> fnApplyLive;        // 在线直写即时参数
    std::function<bool(const QString& strCamera, bool bEnter, QString* pErr)> fnPreview;                                             // 进 / 出预览
    std::function<bool(const QString& strCamera)> fnIsPreviewing;                                                                     // 还在不在预览（重建会把它清掉）
    std::function<bool(QString* pErr)> fnRebuild;                                                                                     // 停 → 重装配 →（原来在跑才）起
    std::function<QVector<vision::CameraInfo>()> fnEnumerate;                                                                         // 插件枚举到的相机
    std::function<QString(const QString& strCamera)> fnCameraState;                                                                   // 相机名 → 状态文字；空 = 没装配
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
    void onApplyFeatures();                   // 应用参数表
    void onAddFoundCamera();                  // 发现的相机 → 加入方案
    void onPreviewToggled(bool bStart);       // 开始 / 停止预览
    void onPreviewFrame();                    // 预览桥来帧（界面线程）
    void stopPreviewIfAny();                  // 有预览就退掉（关窗、换相机、重建前）
    void pollPreview();                       // 预览中每秒问一次还在不在预览：别处重装配会把预览清掉，窗口要跟着收回
    QString currentCamera() const;
    // ---- 工位页 ----
    QWidget* buildStationPage();
    void refreshStationTable();
    void onApplyStations();
    // ---- 公用 ----
    bool canEdit() const;                     // 当前用户有「设备设置」权限
    bool askRebuild(const QString& strWhy);   // 问要不要现在重建，要就调钩子并在页脚报结果；返回是否重建成功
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
    QMap<int, QString>           m_mapInitial;              // 行号 → 编辑器初始值（判断用户改没改）
    QLabel*                      m_pLblFeat = nullptr;
    QString                      m_strPreviewCam;           // 正在预览的相机（空 = 没在预览）
    bool                         m_bFirstPreviewFrame = true;   // 新一轮预览的第一帧要适配窗口
    QTimer*                      m_pPollTimer = nullptr;        // 预览中每秒一次 pollPreview
    // 工位页
    QTableWidget*                m_pStationTable = nullptr;
    QVector<StationBindingRow>   m_vecBindRows;             // 与绑定表行一一对应（隐藏字段从这里带）
    QLabel*                      m_pLblStation = nullptr;
};

}
