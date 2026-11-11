// 20261026 ZJH P2-c3 工具流程面板「图像源」页的相机区（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md「c3」）：
// 工位每台相机一行——曝光（µs）、增益（dB）改了就生效（页自己不写，停手 0.3 s / 回车 / 离开时发信号交编辑器走 writeSourceCameraFeature）；
// 像素当量（工位标定，一份）只读 +「去标定…」；多相机工位里每个图像源「读哪台相机」一个下拉（写节点参数 camera，走编辑器改参那条路）。
// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：相机行下面「加一台相机」、第二台起每行「移除」；「读哪台」每个相机来源的图像源都列
// （单相机工位也列：要从这里接第二台），下拉里还有方案里别的相机（加进本工位）与「新增一台相机…」——改工位相机表交编辑器走组合根（结构、重装、一步撤销）。
// 照 MERLIC 图像源配置页：相机参数就在流程旁边改，不必再去顶栏「设备」翻
// 20261104 ZJH P3a（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「图像源」，效果原型图像源工具页 sourcePage）：
// 改成图像源工具页图上方的一排卡片（换行排布，宿主把它交给工具工作区，选中图像源、按检测排法摆时代替通用卡片行）——
//   图像来源三段（相机采集 / 单张图片 / 图片文件夹）、图片路径（文件 / 文件夹时；框里手输回车交，或点按钮选文件 / 选目录）、
//   相机（下拉切换下面曝光 / 增益改的是哪台；旁边「加一台相机」与这台的「移除」）、曝光滑条、增益滑条（滑条 + 数值框，同一停手 0.3 s 再交）、
//   触发三段（连续 / 软触发 / 硬触发；此刻是别的那一种另列一段）、转灰度（开 / 关）、像素当量 +「去标定…」，最下一行页脚。
//   来源不是相机时，相机、曝光、增益三张卡灰掉，悬停说为什么（触发不灰：文件 / 文件夹回放照样分连续按帧率出图、软触发按一次出一张）。
//   「读哪台」挪到整页右栏的参数行（编辑器出行、接改值），这里不再列
#pragma once

#include "SourceCameraEdit.h"   // 20261026 ZJH SourceCameraHooks（读相机此刻的值与范围）
#include "ToolWorkspaceRows.h"  // 20261104 ZJH P3a：WsParamTab（来源 / 路径 / 转灰度三张卡的值、小标、开放名、悬停取工作区模型那一份）

#include <QHash>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QDoubleSpinBox;  // 20261031 ZJH 前置声明：曝光与增益数值框
class QLabel;          // 20261031 ZJH 前置声明：标签与页脚
class QLayout;         // 20261104 ZJH P3a 前置声明：卡片的换行排布
class QLineEdit;       // 20261104 ZJH P3 评审第 1 条前置声明：图片路径框
class QMenu;           // 20261104 ZJH P3a 前置声明：卡片右键菜单
class QSlider;         // 20261104 ZJH P3a 前置声明：曝光 / 增益滑条
class QTimer;          // 20261031 ZJH 前置声明：停手计时器

namespace quartz::vision {
class Solution;        // 20261031 ZJH 前置声明：只读方案里的相机参数
}

namespace quartz::ui {

// 20261031 ZJH 图像源页的相机区（20261104 ZJH P3a：图像源工具页图上方的一排卡片）
class SourceCameraPanel : public QWidget {
    Q_OBJECT
public:
    explicit SourceCameraPanel(QWidget* pParent = nullptr);   // 20261026 ZJH 空页（setModel 之后才有卡）
    // 20261026 ZJH 页面要显示的一份（编辑器每次刷新「图像源」页时给）
    struct Model {
        QString strStation;                              // 20261026 ZJH 工位（空 = 没打开工位：什么都不画）
        QStringList lstCameras;                          // 20261026 ZJH 工位相机（同方案里的顺序；第一台是主帧）
        QVector<QPair<QString, QString>> vecSources;     // 20261026 ZJH 流程里的图像源（相机来源）：节点名（草稿名）、它的「相机」参数（空 = 第一台）——「移除」看有没有人在读
        // 20261111 ZJH P4（每台相机各自一份标定）：每台相机的标定情况（键 = 相机名）。多相机工位的「像素当量」卡按卡上指着的那台取；
        // 没有这张表（单相机 / 老调用方）退回下面三个字段（主相机那一份）
        struct CamCalib {
            double  dMmPerPixel = 0.0;       // 20261111 ZJH 这台相机标定的像素当量（0 = 没标定 / 没装载 / 映射要重做）
            QString strNote;                 // 20261111 ZJH 状态说明（叠用 / 没叠用 / 映射要重做 / 复制自 / 比例 X ≠ Y；空 = 没有要说的）
            bool    bConfigured = false;     // 20261111 ZJH 方案里给这台相机配了标定文件
        };
        QMap<QString, CamCalib> mapCamCalib;
        double dMmPerPixel = 0.0;                        // 20261026 ZJH 工位标定的像素当量（0 = 没标定 / 没装载 / 映射要重做）；20261111 ZJH P4：主相机那一份
        QString strCalibNote;                            // 20261111 ZJH 两层共存：标定的状态说明（叠用 / 没叠用 / 映射要重做 / 比例 X ≠ Y；空 = 没有要说的）
        bool bCalibConfigured = false;                   // 20261026 ZJH 方案里给这个工位配了标定文件（像素当量 0 时说「没装载」而不是「没标定」）
        bool bEditCamera = false;                        // 20261026 ZJH 能改相机参数（调机态 + 设备设置权限）
        bool bCanCalib = false;                          // 20261026 ZJH 能去标定（调机态 + 标定权限）
        bool bEditCameras = false;                       // 20261103 ZJH 能改工位相机表（调机态 + 改流程权限 + 本机相机来源的检测工位 + 接了钩子）
        QString strNoCamerasWhy;                         // 20261103 ZJH 不能改相机表的原因（按钮悬停说）
        // 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发」）：工位的触发方式（同设备页写同一处）
        vision::TriggerMode eTrigger = vision::TriggerMode::Continuous;   // 20261103 ZJH 此刻的触发
        bool bEditTrigger = false;                       // 20261103 ZJH 能改（调机态 + 设备设置权限 + 本机检测工位 + 接了钩子）
        QString strNoTriggerWhy;                         // 20261103 ZJH 不能改的原因（悬停说）
        // ---- 20261104 ZJH P3a：选中的图像源（卡片按它摆来源 / 路径 / 转灰度，相机三张卡按它的来源灰不灰）----
        QString strNode;                                 // 20261104 ZJH 选中的图像源（草稿名；空 = 没选图像源：只摆工位那几张）
        QString strSource;                               // 20261104 ZJH 它的来源键（camera / file / folder；空 = 相机）
        QString strReadCamera;                           // 20261104 ZJH 它读的那台（参数空 = 工位第一台；切到这个图像源时「相机」卡先指着它）
        QVector<WsParamTab> vecTabs;                     // 20261104 ZJH 它的来源 / 图片路径 / 转灰度三格（取工作区检测排法那一份：值、小标、开放名、悬停；路径只在文件 / 文件夹时有）
        QHash<QString, QString> mapExposeWhy;            // 20261104 ZJH 这几格不能开放成配方参数的原因（键 → 原因；空 = 能开放）
        bool bScopeTags = false;                         // 20261104 ZJH 分层方案（流程 + 配方）才标「方案 / 配方」小标（老的单文件方案不标，同工作区）
        // ---- 20261104 ZJH P3 评审第 3 条：原相机区 bEditSource / setLockedSources 的语义搬回来（来源 / 图片路径 / 转灰度是图像源的参数）----
        bool bEditParams = false;                        // 20261104 ZJH 能改图像源的参数（调机态 + 改参数权限；同写路 setParamValue 的闸）
        QString strNoParamsWhy;                          // 20261104 ZJH 不能改的原因（卡片灰掉时悬停说）
        QHash<QString, QString> mapLockedWhy;            // 20261104 ZJH 选中的图像源锁定了的参数键 → 原因（source / imageFile / toGray 里的；锁了那张卡灰掉、悬停说它）
    };
    // 20261103 ZJH 「读哪台」下拉里「新增一台相机…」那一项的数据（相机名不会是它：控制字符开头；20261104 ZJH P3a：右栏「图像源读」那一行用）
    static QString newCameraTag() { return QStringLiteral("\x01new"); }
    // 20261026 ZJH 换一份模型并重建各卡；相机参数按 hooks 现读（读不回的灰着、显示方案值）
    void setModel(const Model& model, const vision::Solution& sol, const SourceCameraHooks& hooks);
    void setStatus(const QString& strText, bool bError);   // 20261026 ZJH 页脚一句（写成了 / 没写成的原因；出错标红）
    QString statusText() const;                            // 20261026 ZJH 页脚此刻的话（用例看）
    // 20261026 ZJH 评审 I2：停手里还没交出去的那一下当场交（撤 / 重做之前、换工位之前）
    // 20261104 ZJH P3 评审第 1 条：图片路径框里打了字没回车的也算停手中的——一并交（各卡片的动作入口先叫它：路径先成一步，动作再成一步）
    void flushPending();
    bool hasPending() const { return m_pending.bValid; }   // 20261026 ZJH 有没有停手中的（用例看）

    // ---- 20261104 ZJH P3a 用例（与人点 / 选 / 输入同一条路）----
    QStringList cardKeys() const;                          // 露着的卡（source / imageFile / camera / exposure / gain / trigger / toGray / pixel，顺序）
    QWidget* card(const QString& strKey) const;            // 某张卡（没有 = 空）
    bool cardOff(const QString& strKey) const;             // 这张卡灰着没有（来源不是相机）
    QString cardTip(const QString& strKey) const;          // 这张卡的悬停（灰着时说为什么）
    QString chosenCamera() const { return m_strChosen; }   // 「相机」卡此刻指着哪台（曝光 / 增益改它）
    bool chooseCamera(const QString& strCamera);           // 「相机」下拉里选一台（不在工位相机里 = 假）
    bool chooseSource(const QString& strKey);              // 「图像来源」点一段（camera / file / folder；没这一段 / 灰着 = 假）
    bool chooseTrigger(vision::TriggerMode mode);          // 「触发」点一段（没这一段 / 灰着 = 假）
    bool chooseGray(bool bOn);                             // 「转灰度」点开 / 关（没这张卡 = 假）
    bool typePath(const QString& strPath);                 // 「图片路径」框里填好回车（没这张卡 = 假）
    QStringList cardMenuTexts(const QString& strKey);      // 某张卡右键菜单各项的字（来源 / 路径 / 转灰度有开放菜单；别的 = 空）
    bool exposeCard(const QString& strKey);                // 右键「设为配方参数」（灰着 / 已开放 / 没这张卡 = 假）

signals:
    // 20261026 ZJH 用户改了一个相机参数（键 = ExposureTime / Gain，值 = 文本）：编辑器去写（相机 → 方案 → 撤销）
    void featureEdited(const QString& strCamera, const QString& strKey, const QString& strValue);
    // 20261103 ZJH 「加一台相机」：编辑器给工位加一台新相机
    void addCameraRequested(const QString& strStation);
    // 20261103 ZJH 「相机」卡上这台的「移除」：编辑器把它从工位相机表里拿掉
    void removeCameraRequested(const QString& strStation, const QString& strCamera);
    // 20261026 ZJH 「去标定…」
    void calibRequested(const QString& strStation, const QString& strCamera);   // 20261111 ZJH P4：带上卡上指着的相机
    // 20261103 ZJH U5：「触发」选了一种（nMode = vision::TriggerMode 的值）：编辑器改工位触发（重装、一步撤销）
    void triggerChosen(const QString& strStation, int nMode);
    // 20261104 ZJH P3a：来源 / 图片路径 / 转灰度改了（同工作区页签那一个信号：编辑器经改参那条路写，撤销、权限、锁、热更新都同一份）
    void paramEdited(const QString& strNode, const QString& strKey, const QVariant& value);
    // 20261104 ZJH P3a：卡片右键「设为配方参数」/「取消开放」（同工作区页签：编辑器起名、分位号、进撤销栈）
    void exposeRequested(const QString& strNode, const QString& strRef, bool bParam);
    void unexposeRequested(const QString& strNode, const QString& strRef, bool bParam);

private:
    // 20261026 ZJH 一个相机参数的数值框（按相机此刻的范围；相机读不回 / 只读 / 方案里没这台的灰着、提示说为什么）
    QDoubleSpinBox* makeFeatureSpin(const QString& strCamera, const QString& strKey, const QString& strObjPrefix, int nDecimals, const QString& strSuffix,
                                    bool bEditable, QWidget* pParent);
    QSlider* makeFeatureSlider(QDoubleSpinBox* pSpin, const QString& strObjName, bool bLog, QWidget* pParent);   // 20261104 ZJH P3a：与数值框联动的滑条
    void rebuild();                                         // 20261104 ZJH P3a：按记下的模型重摆全部卡（换相机也走它）
    QWidget* newCard(const QString& strKey, const QString& strTitle, WsScope eScope, QWidget** ppBody);   // 20261104 ZJH P3a：一张卡的外壳（名字 + 小标在上、本体在下）
    void setCardOff(QWidget* pCard, const QString& strWhy);  // 20261104 ZJH P3a：卡灰掉（里面的控件不能点）、悬停说为什么
    const WsParamTab* tabOf(const QString& strKey) const;   // 20261104 ZJH P3a：模型里这一格（没有 = 空）
    bool fillCardMenu(QMenu& menu, const QString& strKey);  // 20261104 ZJH P3a：卡片右键的菜单本体（弹出与用例看同一份；没菜单 = 假）
    void pickPath();                                        // 20261104 ZJH P3a：路径卡的按钮——推到下一拍弹选文件 / 选目录框
    void flushFeature();                                    // 20261104 ZJH P3 评审第 1 条：只交停手中的曝光 / 增益（换模型时用：路径框由重摆那一头挡、延后补交）
    bool commitPath();                                      // 20261104 ZJH P3 评审第 1 条：路径框改过没交就交（正在重摆 / 没改过 = 假）
    void resyncChoices();                                   // 20261104 ZJH P3 评审第 3 条：来源 / 转灰度 / 路径按此刻的模型摆回（编辑器拒了、模型没重给时）
    // 20261026 ZJH 停手中的一下（同一时刻只有一个：换了参数先把上一个交掉）
    struct Pending {
        bool bValid = false;   // 20261026 ZJH 有没有
        QString strCamera;     // 20261026 ZJH 哪台相机
        QString strKey;        // 20261026 ZJH 哪个参数
        QString strValue;      // 20261026 ZJH 值（文本）
    };
    Pending m_pending;                  // 20261026 ZJH 停手中的
    QTimer* m_pTimer = nullptr;         // 20261026 ZJH 停手 0.3 s（同设备窗口参数表）
    QWidget* m_pRows = nullptr;         // 20261026 ZJH 各卡的容器（整块换掉，免得控件在自己的信号里被删）
    QLayout* m_pCardsL = nullptr;       // 20261104 ZJH P3a：容器里的换行排布
    QLabel* m_pLblStatus = nullptr;     // 20261026 ZJH 页脚
    QString m_strStation;               // 20261026 ZJH 当前工位（「去标定…」带出去）
    // ---- 20261104 ZJH P3a：重摆要的那一份（换相机时不用编辑器重给）----
    Model m_model;                                // 20261104 ZJH 此刻的模型
    SourceCameraHooks m_hooks;                    // 20261104 ZJH 读相机的钩子（拷一份：std::function）
    QHash<QString, QString> m_mapPlanFeature;     // 20261104 ZJH 方案里各台相机的曝光 / 增益（「相机/键」→ 值；读不回时显示它）
    QSet<QString> m_setInPlan;                    // 20261104 ZJH 方案相机段里有的相机（缺省模拟相机没有：改不了）
    QString m_strChosen;                          // 20261104 ZJH 「相机」卡指着的那台
    QHash<QString, QPointer<QWidget>> m_mapCards; // 20261104 ZJH 这一轮的各张卡（键 → 卡）
    QStringList m_lstCardKeys;                    // 20261104 ZJH 这一轮露着的卡（顺序）
    QPointer<QLineEdit> m_pPathEdit;              // 20261104 ZJH P3 评审第 1 条：这一轮的图片路径框（没有路径卡 = 空）
    QString m_strPathNode;                        // 20261104 ZJH 路径框属于哪个图像源（建卡那一刻的）
    QString m_strPathStation;                     // 20261104 ZJH P4 评审修复第 3 条：路径框属于哪个工位（建卡那一刻的；延后补交到点时核对）
    bool m_bRebuilding = false;                   // 20261104 ZJH P3 评审第 1 条：正在重摆（这时不交路径：旧框藏起失焦那一次挡住、延后补交）
};

}   // namespace quartz::ui
