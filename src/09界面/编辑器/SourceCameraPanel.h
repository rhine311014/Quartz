// 20261026 ZJH P2-c3 工具流程面板「图像源」页的相机区（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md「c3」）：
// 工位每台相机一行——曝光（µs）、增益（dB）改了就生效（页自己不写，停手 0.3 s / 回车 / 离开时发信号交编辑器走 writeSourceCameraFeature）；
// 像素当量（工位标定，一份）只读 +「去标定…」；多相机工位里每个图像源「读哪台相机」一个下拉（写节点参数 camera，走编辑器改参那条路）。
// 照 MERLIC 图像源配置页：相机参数就在流程旁边改，不必再去顶栏「设备」翻
#pragma once

#include "SourceCameraEdit.h"   // 20261026 ZJH SourceCameraHooks（读相机此刻的值与范围）

#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QDoubleSpinBox;  // 20261031 ZJH 前置声明：曝光与增益数值框
class QGridLayout;     // 20261031 ZJH 前置声明：各行的网格布局
class QLabel;          // 20261031 ZJH 前置声明：标签与页脚
class QPushButton;     // 20261031 ZJH 前置声明：「去标定」按钮
class QTimer;          // 20261031 ZJH 前置声明：停手计时器

namespace quartz::vision {
class Solution;        // 20261031 ZJH 前置声明：只读方案里的相机参数
}

namespace quartz::ui {

// 20261031 ZJH 图像源页的相机区：每台相机一行曝光与增益，加像素当量与图像源读哪台
class SourceCameraPanel : public QWidget {
    Q_OBJECT
public:
    explicit SourceCameraPanel(QWidget* pParent = nullptr);   // 20261026 ZJH 空页（setModel 之后才有行）
    // 20261026 ZJH 页面要显示的一份（编辑器每次刷新「图像源」页时给）
    struct Model {
        QString strStation;                              // 20261026 ZJH 工位（空 = 没打开工位：什么都不画）
        QStringList lstCameras;                          // 20261026 ZJH 工位相机（同方案里的顺序；第一台是主帧）
        QVector<QPair<QString, QString>> vecSources;     // 20261026 ZJH 流程里的图像源（相机来源）：节点名（草稿名）、它的「相机」参数（空 = 第一台）
        QSet<QString> setLockedSources;                  // 20261026 ZJH 「相机」参数锁定了的图像源（下拉灰着）
        double dMmPerPixel = 0.0;                        // 20261026 ZJH 工位标定的像素当量（0 = 没标定 / 没装载）
        bool bCalibConfigured = false;                   // 20261026 ZJH 方案里给这个工位配了标定文件（像素当量 0 时说「没装载」而不是「没标定」）
        bool bEditCamera = false;                        // 20261026 ZJH 能改相机参数（调机态 + 设备设置权限）
        bool bEditSource = false;                        // 20261026 ZJH 能改图像源读哪台（调机态 + 改参数权限）
        bool bCanCalib = false;                          // 20261026 ZJH 能去标定（调机态 + 标定权限）
    };
    // 20261026 ZJH 换一份模型并重建各行；相机参数按 hooks 现读（读不回的灰着、显示方案值）
    void setModel(const Model& model, const vision::Solution& sol, const SourceCameraHooks& hooks);
    void setStatus(const QString& strText, bool bError);   // 20261026 ZJH 页脚一句（写成了 / 没写成的原因；出错标红）
    QString statusText() const;                            // 20261026 ZJH 页脚此刻的话（用例看）
    // 20261026 ZJH 评审 I2：停手里还没交出去的那一下当场交（撤 / 重做之前、换工位之前）
    void flushPending();
    bool hasPending() const { return m_pending.bValid; }   // 20261026 ZJH 有没有停手中的（用例看）

signals:
    // 20261026 ZJH 用户改了一个相机参数（键 = ExposureTime / Gain，值 = 文本）：编辑器去写（相机 → 方案 → 撤销）
    void featureEdited(const QString& strCamera, const QString& strKey, const QString& strValue);
    // 20261026 ZJH 用户给图像源选了相机（空 = 第一台）：编辑器改节点参数 camera
    void sourceCameraChosen(const QString& strNode, const QString& strCamera);
    // 20261026 ZJH 「去标定…」
    void calibRequested(const QString& strStation);

private:
    // 20261026 ZJH 一个相机参数的数值框（按相机此刻的范围；相机读不回 / 只读 / 方案里没这台的灰着、提示说为什么）
    QDoubleSpinBox* makeFeatureSpin(const QString& strCamera, const QString& strKey, const QString& strObjPrefix, int nDecimals, const QString& strSuffix,
                                    bool bEditable, const vision::Solution& sol, const SourceCameraHooks& hooks);
    // 20261026 ZJH 停手中的一下（同一时刻只有一个：换了参数先把上一个交掉）
    struct Pending {
        bool bValid = false;   // 20261026 ZJH 有没有
        QString strCamera;     // 20261026 ZJH 哪台相机
        QString strKey;        // 20261026 ZJH 哪个参数
        QString strValue;      // 20261026 ZJH 值（文本）
    };
    Pending m_pending;                  // 20261026 ZJH 停手中的
    QTimer* m_pTimer = nullptr;         // 20261026 ZJH 停手 0.3 s（同设备窗口参数表）
    QGridLayout* m_pGrid = nullptr;     // 20261026 ZJH 相机各行（每次 setModel 清掉重建）
    QWidget* m_pRows = nullptr;         // 20261026 ZJH 各行的容器（整块换掉，免得控件在自己的信号里被删）
    QLabel* m_pLblStatus = nullptr;     // 20261026 ZJH 页脚
    QString m_strStation;               // 20261026 ZJH 当前工位（「去标定…」带出去）
};

}   // namespace quartz::ui
