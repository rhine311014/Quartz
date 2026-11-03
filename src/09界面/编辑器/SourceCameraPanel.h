// 20261026 ZJH P2-c3 工具流程面板「图像源」页的相机区（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md「c3」）：
// 工位每台相机一行——曝光（µs）、增益（dB）改了就生效（页自己不写，停手 0.3 s / 回车 / 离开时发信号交编辑器走 writeSourceCameraFeature）；
// 像素当量（工位标定，一份）只读 +「去标定…」；多相机工位里每个图像源「读哪台相机」一个下拉（写节点参数 camera，走编辑器改参那条路）。
// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：相机行下面「加一台相机」、第二台起每行「移除」；「读哪台」每个相机来源的图像源都列
// （单相机工位也列：要从这里接第二台），下拉里还有方案里别的相机（加进本工位）与「新增一台相机…」——改工位相机表交编辑器走组合根（结构、重装、一步撤销）。
// 照 MERLIC 图像源配置页：相机参数就在流程旁边改，不必再去顶栏「设备」翻
#pragma once

#include "SourceCameraEdit.h"   // 20261026 ZJH SourceCameraHooks（读相机此刻的值与范围）

#include <QHash>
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
        // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：工位建好以后也能加 / 移除相机、图像源能改读方案里别的相机或新增一台
        QStringList lstOtherCameras;                     // 20261103 ZJH 方案里有、这个工位还没用的相机（「读哪台」里列成「加进本工位」）
        QHash<QString, QString> mapCameraUsers;          // 20261103 ZJH 评审：别的工位用着的相机 → 那些工位（顿号连起来；下拉里标出来，触发方式不同时组合根会拒）
        bool bEditCameras = false;                       // 20261103 ZJH 能改工位相机表（调机态 + 改流程权限 + 本机相机来源的检测工位 + 接了钩子）
        QString strNoCamerasWhy;                         // 20261103 ZJH 不能改相机表的原因（按钮悬停说）
        // 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发」）：工位的触发方式（同设备页写同一处）
        vision::TriggerMode eTrigger = vision::TriggerMode::Continuous;   // 20261103 ZJH 此刻的触发
        bool bEditTrigger = false;                       // 20261103 ZJH 能改（调机态 + 设备设置权限 + 本机检测工位 + 接了钩子）
        QString strNoTriggerWhy;                         // 20261103 ZJH 不能改的原因（下拉悬停说）
    };
    // 20261103 ZJH 「读哪台」下拉里「新增一台相机…」那一项的数据（相机名不会是它：控制字符开头）
    static QString newCameraTag() { return QStringLiteral("\x01new"); }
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
    // 20261026 ZJH 用户给图像源选了相机（空 = 第一台）：编辑器改节点参数 camera（20261103 ZJH 选的是方案里别的相机：编辑器先把它加进本工位）
    void sourceCameraChosen(const QString& strNode, const QString& strCamera);
    // 20261103 ZJH 「读哪台」选了「新增一台相机…」：编辑器给工位加一台新相机、这个图像源改读它（一步撤销）
    void sourceNewCameraRequested(const QString& strNode);
    // 20261103 ZJH 「加一台相机」：编辑器给工位加一台新相机
    void addCameraRequested(const QString& strStation);
    // 20261103 ZJH 某台相机那一行的「移除」：编辑器把它从工位相机表里拿掉
    void removeCameraRequested(const QString& strStation, const QString& strCamera);
    // 20261026 ZJH 「去标定…」
    void calibRequested(const QString& strStation);
    // 20261103 ZJH U5：「触发」下拉选了一种（nMode = vision::TriggerMode 的值）：编辑器改工位触发（重装、一步撤销）
    void triggerChosen(const QString& strStation, int nMode);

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
