#include "DeviceWindow.h"
#include "UndoSession.h"   // 20261025 ZJH P2-b3：方案会话的撤销栈
#include "AppMode.h"       // 20261025 ZJH P2-b3：生产态不登记
#include "EditorKeys.h"    // 20261025 ZJH P2-b3 评审 13：撤 / 重做的键与主窗口同一张表
#include "CommPage.h"   // 20261020 ZJH Q15b-P2 通讯页
#include "AppSettings.h"      // 预览视图引擎按系统设置（与运行画面的工位格同一口径）
#include "ButtonTone.h"
#include "CameraSpec.h"       // vision::isStructuralFeature
#include "ImageViewPort.h"
#include "ImageViewPorts.h"   // makeImageViewPort / viewEngineFromName
#include "PermGuard.h"
#include "PreviewBridge.h"
#include "RecordView.h"
#include "MotionAbi.h"        // 20261014 ZJH Q11b-T5 运动页的状态位（QUARTZ_MOTION_ST_*）
#include "Solution.h"
#include "Theme.h"            // 20261022 ZJH 界面 P1-e：出错红取主题的 NG 文字色（原来写死 #d9534f）
#include "ThemedStyle.h"      // 20261028 ZJH P3-e：IO 灯 / 输出开关 / 页脚红字的行内样式跟主题
#include "IconNames.h"        // 20261028 ZJH P3-b：点动按钮的图标名
#include "Icons.h"            // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"    // 20261028 ZJH P3-g：预览没开始时的空状态
#include "AcqSequenceListModel.h"   // 20261014 ZJH Q10c-T4 采集序列页的纯逻辑
#include "AcqSequence.h"            // 20261014 ZJH Q10c-T4 导入后的问题（acqSequenceProblemsIn）
#include "AssemblyDef.h"           // 20261014 ZJH Q10c-T4 导入后看有没有装配工位引用这条序列（引用着才重装）
#include "Audit.h"                 // 20261014 ZJH Q10c 评审 B-I3a：导入后重装失败、退回原内容记审计

#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>         // 20261014 ZJH Q10c-T4 读 .seq 文件
#include <QFileDialog>   // 20261014 ZJH Q10c-T4 选 .seq 文件
#include <QGridLayout>   // 20260929 ZJH M9 C6d：IO 页的输入灯 / 输出开关 / 光源行
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>   // 20261004 ZJH 加入方案时问绑到哪个工位
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>      // 20261025 ZJH P2-b3 评审 12：撤销命令里认窗口还在不在
#include <QPushButton>
#include <QShortcut>     // 20261025 ZJH P2-b3 评审 13：窗口里的 Ctrl+Z / Ctrl+Y
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>   // std::max / std::min
#include <climits>
#include <cmath>       // 20261014 ZJH Q11b-T5 std::isfinite（位置读不出）
#include <limits>      // 20261014 ZJH Q11b 评审 quiet_NaN（各轴位置缺省读不出）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260929 ZJH 参数表的列
enum FeatCol { kFeatName = 0, kFeatPlan, kFeatCam, kFeatNew, kFeatNote, kFeatCols };
// 20260929 ZJH 绑定表的列
// 20260929 ZJH M9 C6d：加 IO 触发（设备 / 输入线 / 沿）与结果输出（设备 / OK 线 / NG 线 / 脉冲）七列
enum BindCol { kBindStation = 0, kBindCamera, kBindMode, kBindLine, kBindEdge, kBindDelay, kBindTimeout,
               kBindIoDev, kBindIoLine, kBindIoEdge, kBindOutDev, kBindOkLine, kBindNgLine, kBindPulse, kBindNote, kBindCols };

// 20260929 ZJH 相机状态的中文（装配层给的是 Connected / Reconnecting / Offline；空 = 没装配）
QString stateText(const QString& strState) {
    if (strState == QStringLiteral("Connected")) return QCoreApplication::translate("quartz::ui::DeviceWindow", "已连接");
    if (strState == QStringLiteral("Reconnecting")) return QCoreApplication::translate("quartz::ui::DeviceWindow", "重连中");
    if (strState == QStringLiteral("Offline")) return QCoreApplication::translate("quartz::ui::DeviceWindow", "离线");
    return strState.isEmpty() ? QCoreApplication::translate("quartz::ui::DeviceWindow", "未装配") : strState;
}

// 20260929 ZJH 读一个参数编辑器当前的值（与建编辑器时记的初始值同一种写法，才能比出改没改）
QString editorValue(QWidget* pEditor) {
    if (auto* pCombo = qobject_cast<QComboBox*>(pEditor)) return pCombo->currentText();
    if (auto* pSpin = qobject_cast<QSpinBox*>(pEditor)) return QString::number(pSpin->value());
    if (auto* pDSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) return QString::number(pDSpin->value(), 'g', 12);
    if (auto* pEdit = qobject_cast<QLineEdit*>(pEditor)) return pEdit->text().trimmed();
    return QString();
}

// 20260929 ZJH 按参数描述建编辑器：枚举 / 布尔下拉、整数 / 浮点数值框（带范围与步长）、其余文本框；没有描述（相机没打开）只能改方案值：文本框
QWidget* makeFeatureEditor(const DeviceFeatureRow& row, QWidget* pParent) {
    if (!row.bHasInfo) {
        auto* pEdit = new QLineEdit(row.strPlanValue, pParent);
        pEdit->setPlaceholderText(QCoreApplication::translate("quartz::ui::DeviceWindow", "写进方案的值"));
        return pEdit;
    }
    const vision::FeatureInfo& fi = row.info;
    if (fi.strType == QStringLiteral("enum") || fi.strType == QStringLiteral("bool")) {
        auto* pCombo = new QComboBox(pParent);
        const QStringList lst = fi.strType == QStringLiteral("bool") ? QStringList{QStringLiteral("true"), QStringLiteral("false")} : fi.lstEntries;
        pCombo->addItems(lst);
        const int nIdx = pCombo->findText(fi.strValue);
        if (nIdx >= 0) pCombo->setCurrentIndex(nIdx);
        return pCombo;
    }
    if (fi.strType == QStringLiteral("int")) {
        auto* pSpin = new QSpinBox(pParent);
        const double dMin = fi.bHasRange ? std::max(fi.dMin, static_cast<double>(INT_MIN)) : static_cast<double>(INT_MIN);   // QSpinBox 只装得下 int
        const double dMax = fi.bHasRange ? std::min(fi.dMax, static_cast<double>(INT_MAX)) : static_cast<double>(INT_MAX);
        pSpin->setRange(static_cast<int>(dMin), static_cast<int>(dMax));
        if (fi.dInc >= 1.0) pSpin->setSingleStep(static_cast<int>(fi.dInc));
        pSpin->setValue(static_cast<int>(fi.strValue.toLongLong()));
        pSpin->setKeyboardTracking(false);   // 20261004 ZJH 改了就生效：手打的数回车 / 离开才算，敲一位写一次相机没有意义（箭头、滚轮照样实时）
        return pSpin;
    }
    if (fi.strType == QStringLiteral("float")) {
        auto* pDSpin = new QDoubleSpinBox(pParent);
        pDSpin->setDecimals(3);
        pDSpin->setRange(fi.bHasRange ? fi.dMin : -1e12, fi.bHasRange ? fi.dMax : 1e12);
        pDSpin->setValue(fi.strValue.toDouble());
        pDSpin->setKeyboardTracking(false);   // 20261004 ZJH 同上
        return pDSpin;
    }
    return new QLineEdit(fi.strValue, pParent);   // 文本等其余类型
}

// 20260929 ZJH 说明列：范围 / 枚举项个数，加「结构参数」「只读」「只改方案」这几个要紧的限定
QString featureNote(const DeviceFeatureRow& row) {
    QStringList lst;
    if (row.bHasInfo) {
        if (row.info.bHasRange) {
            QString strRange = QStringLiteral("%1 ~ %2").arg(row.info.dMin, 0, 'g', 10).arg(row.info.dMax, 0, 'g', 10);
            if (row.info.dInc > 0.0) strRange += QCoreApplication::translate("quartz::ui::DeviceWindow", "，步长 %1").arg(row.info.dInc, 0, 'g', 10);
            lst << strRange;
        }
        if (!row.bEditable) lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "相机说只读");
    } else {
        lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "相机没打开或不提供描述：只改方案，下次打开相机生效");
    }
    if (row.bStructural) lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "结构参数：改了要重建相机");
    return lst.join(QCoreApplication::translate("quartz::ui::DeviceWindow", "；"));
}

// 20260929 ZJH 绑定表里的触发模式下拉（通信触发还没接上：只在方案里本来就是它时列出，便于看清现状）
// 20260929 ZJH M9 C6b：IO 触发的设备 / 线号 / 沿在方案里配（设备窗口的 IO 页随后补）；本来就是它时列出，便于看清现状、不被改丢
// 20260929 ZJH M9 C6d：IO 列补上了——方案里有 IO 设备就列出 IO 触发（没有 IO 设备但本来就是它时照上一条列出）
// 20261013 ZJH Q10a-T6 列哪几项挪进 bindingModeChoices（StationBindingModel，可测）；硬触发同步只在本来就是它时列出（位置工位按装配向导的
// 「相机同步」生成，不然下拉没有这一项、应用时被改成连续）
QComboBox* makeModeCombo(vision::TriggerMode mode, bool bOfferIo, QWidget* pParent) {
    auto* pCombo = new QComboBox(pParent);
    for (const vision::TriggerMode m : bindingModeChoices(mode, bOfferIo)) {
        QString strText;   // 20261013 ZJH 这一项的显示名
        switch (m) {
        case vision::TriggerMode::Continuous: strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "连续"); break;
        case vision::TriggerMode::Software:   strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "软触发"); break;
        case vision::TriggerMode::Hardware:   strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "硬触发"); break;
        case vision::TriggerMode::Comm:       strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "通信（未接上）"); break;
        case vision::TriggerMode::Io:         strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "IO 触发"); break;
        case vision::TriggerMode::HwSync:     strText = QCoreApplication::translate("quartz::ui::DeviceWindow", "硬触发同步（装配向导里改）"); break;
        }
        pCombo->addItem(strText, static_cast<int>(m));
    }
    pCombo->setCurrentIndex(pCombo->findData(static_cast<int>(mode)));
    return pCombo;
}

// 20260929 ZJH M9 C6d：IO 设备下拉——首项是「没有」（data 空），再列方案里的设备；方案里没有、行里却指着的名字照原样列出（便于看清现状、不被改丢）
QComboBox* makeIoDeviceCombo(const QStringList& lstDevices, const QString& strCurrent, const QString& strNone, QWidget* pParent) {
    auto* pCombo = new QComboBox(pParent);
    pCombo->setMinimumContentsLength(8);   // 列宽按内容量，「（不出）」这种全角字常被量窄、显示截半：给个下限（按拉丁字符平均宽计，全角字要多给）
    pCombo->addItem(strNone, QString());
    for (const QString& strDev : lstDevices) pCombo->addItem(strDev, strDev);
    if (!strCurrent.isEmpty() && pCombo->findData(strCurrent) < 0) pCombo->addItem(strCurrent + QCoreApplication::translate("quartz::ui::DeviceWindow", "（方案里没有）"), strCurrent);
    pCombo->setCurrentIndex(std::max(0, pCombo->findData(strCurrent)));
    return pCombo;
}

// 20260929 ZJH M9 C6d：线号框——nMin = -1 时最小值显示成「不接」
QSpinBox* makeLineSpin(int nMin, int nValue, QWidget* pParent) {
    auto* pSpin = new QSpinBox(pParent);
    pSpin->setRange(nMin, 255);
    if (nMin < 0) pSpin->setSpecialValueText(QCoreApplication::translate("quartz::ui::DeviceWindow", "不接"));
    pSpin->setValue(nValue);
    return pSpin;
}

// 20260929 ZJH M9 C6d：输入指示灯的样子（亮 = 绿底；灭 = 灰底）。颜色是信号本身的含义，不跟主题
// 20261028 ZJH P3-e（审核 V8）：含义照旧（亮绿灭灰），颜色改取令牌——亮 = OK 填充 + 彩底白字，灭 = 凸起底 + 次要字（原写死 GitHub 绿 / 灰）；
// 登记成跟主题的行内样式（每拍刷新时生成的样式与现有的一样就不重设）
void paintLamp(QLabel* pLamp, bool bOn) {
    bindThemedStyle(pLamp, [bOn](const ThemeTokens& t) {   // 20261028 ZJH 亮灭按值捕获：切主题时按同一亮灭重生成
        return bOn ? QStringLiteral("background: %1; color: %2; border-radius: %3px;").arg(t.colorOk.name(), t.colorOnAccent.name()).arg(t.nRadiusSm)       // 20261028 ZJH 亮：OK 绿底白字
                   : QStringLiteral("background: %1; color: %2; border-radius: %3px;").arg(t.colorRaised.name(), t.colorTextDim.name()).arg(t.nRadiusSm);  // 20261028 ZJH 灭：凸起底次要字
    });
}
}  // namespace

DeviceWindow::DeviceWindow(vision::Solution& solution, DeviceHooks hooks, PreviewBridge* pBridge, QWidget* pParent)
    : QWidget(pParent, Qt::Window)
    , m_solution(solution)
    , m_hooks(std::move(hooks))
    , m_pBridge(pBridge) {
    setWindowTitle(tr("设备"));
    resize(1400, 860);
    auto* pLayout = new QVBoxLayout(this);
    m_pTabs = new QTabWidget(this);
    m_pTabs->addTab(buildCameraPage(), tr("相机"));
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：工位页整页的说明（页里没有字段名可挂）收进页签「工位」上的 ⓘ（原来是页顶一段常驻说明，原字原样）
    addTabInfoTip(m_pTabs, m_pTabs->addTab(buildStationPage(), tr("工位")),
                  tr("每个工位用哪台相机、怎么触发。一台相机被几个工位共用时，它们的触发必须一致（相机只有一份触发设置）。"
                     "改了停手片刻就自动生效：先检查能不能装配，过了才写进方案并重装工位。"
                     "IO 触发：选 IO 设备、输入线与沿；结果输出：每条记录按 OK / NG 在对应线上打一个脉冲（不接 = 不打）。"));
    m_pIoPage = buildIoPage();                                // 20260929 ZJH M9 C6d
    m_pTabs->addTab(m_pIoPage, QStringLiteral("IO"));
    m_pMotionPage = buildMotionPage();                        // 20261014 ZJH Q11b-T5
    m_pTabs->addTab(m_pMotionPage, tr("运动"));
    // 20261014 ZJH Q10c-T4
    // 20261028 ZJH P3-h：采集序列页整页的说明收进页签「采集序列」上的 ⓘ（原来是页顶一段常驻说明，原字原样）
    addTabInfoTip(m_pTabs, m_pTabs->addTab(buildAcqPage(), tr("采集序列")),
                  tr("采集序列在方案的 acquisition 段（MERLIC 序列文件 v2.0 格式，可直接导入 MERLIC 的 .seq）。"
                     "同 MERLIC，这里不编辑序列：改序列就改文件再导入。有问题的序列照样列出、悬停看原因，装配工位引用它时装配会拒。"));
    m_pCommPage = new CommPage(m_hooks.comm, this);           // 20261020 ZJH Q15b-P2：通讯插件实例（钩子是组合根的 installCommHooks 装的）
    m_pTabs->addTab(m_pCommPage, tr("通讯"));
    pLayout->addWidget(m_pTabs);
    // 20260929 ZJH 预览帧：桥在相机线程上投递，这里排队到界面线程取（桥是单消费者：本窗口独占一个，不与运行画面共用）
    if (m_pBridge) connect(m_pBridge, &PreviewBridge::framePosted, this, &DeviceWindow::onPreviewFrame, Qt::QueuedConnection);
    m_pPollTimer = new QTimer(this);
    m_pPollTimer->setInterval(1000);
    connect(m_pPollTimer, &QTimer::timeout, this, &DeviceWindow::pollPreview);
    // 20260929 ZJH M9 C6d：IO 页只在看得见时回读（切到别的页、关窗就停）
    m_pIoTimer = new QTimer(this);
    m_pIoTimer->setInterval(300);
    connect(m_pIoTimer, &QTimer::timeout, this, &DeviceWindow::pollIo);
    // 20261014 ZJH Q11b-T5 运动页同 IO 页：只在看得见时回读
    m_pMotionTimer = new QTimer(this);
    m_pMotionTimer->setInterval(300);
    connect(m_pMotionTimer, &QTimer::timeout, this, &DeviceWindow::pollMotion);
    // 20261004 ZJH 改了就生效（用户 10-04「相机界面改了不实时生效」）的三个单发计时器：
    // 即时参数 0.3 s 防抖；结构参数停手 1.5 s 一次重装；工位表停手 1.5 s 自动应用并重装
    m_pFeatTimer = new QTimer(this);
    m_pFeatTimer->setSingleShot(true);
    m_pFeatTimer->setInterval(300);
    connect(m_pFeatTimer, &QTimer::timeout, this, &DeviceWindow::flushFeatureEdits);
    m_pStructTimer = new QTimer(this);
    m_pStructTimer->setSingleShot(true);
    m_pStructTimer->setInterval(1500);
    connect(m_pStructTimer, &QTimer::timeout, this, &DeviceWindow::flushStructural);
    m_pStationTimer = new QTimer(this);
    m_pStationTimer->setSingleShot(true);
    m_pStationTimer->setInterval(1500);
    connect(m_pStationTimer, &QTimer::timeout, this, &DeviceWindow::onApplyStations);
    connect(m_pTabs, &QTabWidget::currentChanged, this, [this] {
        if (m_pTabs->currentWidget() == m_pIoPage) { onIoSelected(); m_pIoTimer->start(); }
        else m_pIoTimer->stop();
        if (m_pTabs->currentWidget() == m_pMotionPage) { onMotionSelected(); m_pMotionTimer->start(); }   // 20261014 ZJH Q11b-T5
        else m_pMotionTimer->stop();
        m_pCommPage->setActive(m_pTabs->currentWidget() == m_pCommPage);   // 20261020 ZJH Q15b：切进来刷、切走先交改动
    });
}

DeviceWindow::~DeviceWindow() = default;

void DeviceWindow::open() {
    refresh();
    show();   // 先显示再用视图：HALCON 视图的原生窗口句柄只在第一次显示后才有（同节点设置窗口）
    raise();
    activateWindow();
    if (m_pTabs->currentWidget() == m_pIoPage) m_pIoTimer->start();   // 20260929 ZJH M9 C6d：上次关窗时停在 IO 页
    if (m_pTabs->currentWidget() == m_pMotionPage) m_pMotionTimer->start();   // 20261014 ZJH Q11b-T5：上次关窗时停在运动页
    if (m_pTabs->currentWidget() == m_pCommPage) m_pCommPage->setActive(true);   // 20261020 ZJH Q15b：上次关窗时停在通讯页
}

void DeviceWindow::enterPage() {
    refresh();   // 20261027 ZJH P2-h3：同 open，只是不显示 / 置前（主窗口切页时摆上屏）
    if (m_pTabs->currentWidget() == m_pIoPage) m_pIoTimer->start();          // 20261027 ZJH 上次离页时停在 IO 页
    if (m_pTabs->currentWidget() == m_pMotionPage) m_pMotionTimer->start();  // 20261027 ZJH 上次离页时停在运动页
    if (m_pTabs->currentWidget() == m_pCommPage) m_pCommPage->setActive(true);   // 20261027 ZJH 上次离页时停在通讯页
}

void DeviceWindow::leavePage() {
    // 20261004 ZJH 改了就生效：防抖 / 攒着的改动离开前当场写掉（改完马上走，不能因为还没停够 0.3 / 1.5 s 就丢了）
    // 20261027 ZJH P2-h3：原来在 closeEvent 里；挂成页时离页走这里，关窗也走这里
    flushFeatureEdits();
    flushStructural();
    if (m_pStationTimer && m_pStationTimer->isActive()) { m_pStationTimer->stop(); onApplyStations(); }
    stopPreviewIfAny();   // 20260929 ZJH 别把相机丢在预览里：那台相机的检测会一直停着
    m_pIoTimer->stop();   // 20260929 ZJH M9 C6d：不再回读 IO
    m_pMotionTimer->stop();   // 20261027 ZJH 运动页同 IO 页（原来关窗时隐藏连带停：页签没切时 currentChanged 不来）
    m_pCommPage->setActive(false);   // 20261020 ZJH Q15b：先交通讯页防抖中的改动、停计数
}

void DeviceWindow::refresh() {
    // 20260929 ZJH 先跟装配层对一下预览状态：换型 / 重建已把预览清掉（相机对象都换了）就把界面收回；
    // 还在预览——只是窗口开着时又点了一次「设备」把它置前——就接着看，不替人停
    pollPreview();
    m_pBtnPreview->setEnabled(canEdit() || !m_strPreviewCam.isEmpty());   // 没权限不能开预览；已经开着的仍能停
    refreshCameraList();
    refreshFoundList();
    rebuildFeatureTable();
    refreshStationTable();
    refreshIoList();   // 20260929 ZJH M9 C6d
    refreshMotionList();   // 20261014 ZJH Q11b-T5
    refreshAcqList();  // 20261014 ZJH Q10c-T4
    // 20261020 ZJH Q15b 评审 A-M2：通讯页不在这里刷——它在切进来（setActive）、宿主推送（onInstancesChanged）时自己刷；
    // 这里刷会交掉防抖中的改动、重建右栏（别处的操作调 refresh 会打断正在通讯页上编辑的人）
}

void DeviceWindow::commInstancesChanged() {
    m_pCommPage->onInstancesChanged();   // 20261020 ZJH Q15b：宿主说实例变了
}

void DeviceWindow::commLogChanged(int nId) {
    m_pCommPage->onLogChanged(nId);   // 20261020 ZJH Q15b：宿主说某实例日志多了
}

bool DeviceWindow::showCommPageForTest() {
    m_pTabs->setCurrentWidget(m_pCommPage);   // 20261020 ZJH 与点页签同一条路（currentChanged 里刷、起计数）
    return m_pTabs->currentWidget() == m_pCommPage;
}

void DeviceWindow::closeEvent(QCloseEvent* pEvent) {
    leavePage();   // 20261027 ZJH P2-h3：关窗 = 离开（冲刷、退预览、停回读）
    QWidget::closeEvent(pEvent);
}

// ======================= 相机页 =======================
QWidget* DeviceWindow::buildCameraPage() {
    auto* pPage = new QWidget(this);
    auto* pSplit = new QSplitter(Qt::Horizontal, pPage);
    // 左栏：方案里的相机 + 发现的相机
    auto* pLeft = new QWidget(pSplit);
    auto* pLeftLay = new QVBoxLayout(pLeft);
    pLeftLay->addWidget(new QLabel(tr("方案里的相机"), pLeft));
    m_pListCams = new QListWidget(pLeft);
    pLeftLay->addWidget(m_pListCams, 2);
    pLeftLay->addWidget(new QLabel(tr("发现的相机（插件枚举）"), pLeft));
    m_pListFound = new QListWidget(pLeft);
    pLeftLay->addWidget(m_pListFound, 1);
    auto* pFoundBtns = new QHBoxLayout();
    auto* pBtnRefresh = new QPushButton(tr("刷新"), pLeft);
    m_pBtnAddFound = new QPushButton(tr("加入方案"), pLeft);
    pFoundBtns->addWidget(pBtnRefresh);
    pFoundBtns->addWidget(m_pBtnAddFound);
    pLeftLay->addLayout(pFoundBtns);
    connect(m_pListCams, &QListWidget::currentRowChanged, this, [this] { onCameraSelected(); });
    connect(pBtnRefresh, &QPushButton::clicked, this, [this] { refreshFoundList(); });
    connect(m_pBtnAddFound, &QPushButton::clicked, this, [this] { onAddFoundCamera(); });
    // 中间：实时预览
    auto* pCenter = new QWidget(pSplit);
    auto* pCenterLay = new QVBoxLayout(pCenter);
    m_pView = makeImageViewPort(viewEngineFromName(AppSettings::viewEngine()), pCenter);
    pCenterLay->addWidget(m_pView->widget(), 1);
    // 20261028 ZJH P3-g（审核 V12）：第一次开预览之前，图位摆空状态（原来是一块黑底）；开过一次之后图位一直露着（停了也留着最后一帧）
    m_pPreviewEmpty = new EmptyState(pCenter);   // 20261028 ZJH 空状态（住在预览图位）
    m_pPreviewEmpty->setObjectName(QStringLiteral("devPreviewEmpty"));   // 20261028 ZJH 用例按名字找
    m_pPreviewEmpty->setContent(QString::fromLatin1(icons::kCatAcquire), tr("还没开始预览"), tr("左栏选一台相机，点「开始预览」看对焦与曝光（预览期间这台相机的检测暂停）"));   // 20261028 ZJH 图标 + 标题 + 下一步
    pCenterLay->addWidget(m_pPreviewEmpty, 1);   // 20261028 ZJH 与图位同一格位（两者只露一个）
    m_pView->widget()->hide();   // 20261028 ZJH 起始藏图位（onPreviewToggled 进预览成功后露出来）
    auto* pPrevBar = new QHBoxLayout();
    m_pBtnPreview = new QPushButton(tr("开始预览"), pCenter);
    m_pBtnPreview->setCheckable(true);
    m_pBtnPreview->setToolTip(tr("相机脱离触发自由出图，看对焦、看曝光；预览期间这台相机的检测暂停"));
    m_pLblPreview = new QLabel(pCenter);
    m_pLblPreview->setWordWrap(true);
    pPrevBar->addWidget(m_pBtnPreview);
    pPrevBar->addWidget(m_pLblPreview, 1);
    pCenterLay->addLayout(pPrevBar);
    connect(m_pBtnPreview, &QPushButton::toggled, this, [this](bool bOn) { onPreviewToggled(bOn); });
    // 右栏：参数表
    auto* pRight = new QWidget(pSplit);
    auto* pRightLay = new QVBoxLayout(pRight);
    m_pFeatTable = new QTableWidget(0, kFeatCols, pRight);
    m_pFeatTable->setHorizontalHeaderLabels({tr("参数"), tr("方案值"), tr("相机当前"), tr("新值"), tr("说明")});
    m_pFeatTable->verticalHeader()->setVisible(false);
    m_pFeatTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 不用按内容自动列宽：逐项 setItem 时每次整表重摆（本项目踩过的坑）
    m_pFeatTable->horizontalHeader()->setStretchLastSection(true);
    m_pFeatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pRightLay->addWidget(m_pFeatTable, 1);
    auto* pFeatBtns = new QHBoxLayout();
    auto* pBtnRead = new QPushButton(tr("读取相机"), pRight);
    pBtnRead->setToolTip(tr("从相机重读当前值（改了的值会马上写进去，不用点应用）"));
    pFeatBtns->addWidget(pBtnRead);
    pFeatBtns->addStretch(1);
    // 20261004 ZJH 「应用」按钮删了（用户 10-04「相机界面改了不实时生效」）：改一格写一格——即时参数直接写进相机，
    // 结构参数停手 1.5 s 一次重装。见 onFeatureEdited / flushFeatureEdits / flushStructural
    pRightLay->addLayout(pFeatBtns);
    m_pLblFeat = new QLabel(pRight);
    m_pLblFeat->setWordWrap(true);
    pRightLay->addWidget(m_pLblFeat);
    connect(pBtnRead, &QPushButton::clicked, this, [this] {
        flushFeatureEdits();      // 排着的先写掉，再重读（否则重读把刚改的格冲回旧值）
        rebuildFeatureTable();
    });
    pSplit->setStretchFactor(0, 2);
    pSplit->setStretchFactor(1, 5);
    pSplit->setStretchFactor(2, 4);
    // 20260929 ZJH 初始宽度：左栏要放得下「名 · 品牌 · 序列号 · 状态」，右栏要放得下参数表五列（只靠伸缩比，左栏与说明列都被挤没了——冒烟截图看到的）
    pSplit->setSizes({300, 520, 560});
    auto* pLay = new QVBoxLayout(pPage);
    pLay->addWidget(pSplit);
    return pPage;
}

QString DeviceWindow::currentCamera() const {
    const QListWidgetItem* pItem = m_pListCams ? m_pListCams->currentItem() : nullptr;
    return pItem ? pItem->data(Qt::UserRole).toString() : QString();
}

void DeviceWindow::refreshCameraList() {
    const QString strKeep = currentCamera();
    const QStringList lstNames = deviceCameraNames(m_solution);   // cameras 段全部 + 本机相机来源工位引用着的（口径见 StationBindingModel.h）
    QSignalBlocker block(m_pListCams);   // 重填列表不该触发「换了相机」
    m_pListCams->clear();
    for (const QString& strName : lstNames) {
        const QJsonObject cam = m_solution.cameras.value(strName).toObject();
        const QString strBrand = cam.isEmpty() ? tr("模拟（缺省）") : cam.value(QStringLiteral("brand")).toString(tr("模拟"));
        const QString strSerial = cam.value(QStringLiteral("serial")).toString();
        const QString strRawState = m_hooks.fnCameraState ? m_hooks.fnCameraState(strName) : QString();   // 装配层给的（空 = 没装配）
        QString strState = m_hooks.fnCameraState ? stateText(strRawState) : QString();
        // 20261004 ZJH 用户 10-04「相机加入方案显示未装配」：光写「未装配」用户不知道下一步做什么。跟上原因——
        // 没绑到工位 / 绑的工位图像源是文件或文件夹 / 只有从机在用（cameraIdleReason）；原因为空 = 有工位在用，只是还没重装
        if (m_hooks.fnCameraState && strRawState.isEmpty()) {
            const QString strWhy = cameraIdleReason(m_solution, strName);
            strState = strWhy.isEmpty() ? tr("未装配：还没重装") : tr("未装配：%1").arg(strWhy);
        }
        QStringList lstParts{strName, strBrand};
        if (!strSerial.isEmpty()) lstParts << strSerial;
        if (!strState.isEmpty()) lstParts << strState;
        auto* pItem = new QListWidgetItem(lstParts.join(QStringLiteral(" · ")), m_pListCams);
        pItem->setToolTip(pItem->text());   // 左栏被拖窄时悬停看全
        pItem->setData(Qt::UserRole, strName);
    }
    int nRow = 0;
    for (int i = 0; i < m_pListCams->count(); ++i) if (m_pListCams->item(i)->data(Qt::UserRole).toString() == strKeep) nRow = i;
    if (m_pListCams->count() > 0) m_pListCams->setCurrentRow(nRow);
}

void DeviceWindow::refreshFoundList() {
    m_pListFound->clear();
    if (!m_hooks.fnEnumerate) {
        m_pListFound->addItem(tr("（这里不能枚举相机）"));
        return;
    }
    const QVector<vision::CameraInfo> vecFound = m_hooks.fnEnumerate();   // 海康 GigE 发现要一小会儿：只在打开窗口与点「刷新」时做
    for (const vision::CameraInfo& info : vecFound) {
        QString strInPlan;   // 方案里哪台相机就是它（同品牌同序列号）
        for (auto it = m_solution.cameras.constBegin(); it != m_solution.cameras.constEnd(); ++it) {
            const QJsonObject cam = it.value().toObject();
            if (cam.value(QStringLiteral("brand")).toString() == info.strBrand && cam.value(QStringLiteral("serial")).toString() == info.strSerial) strInPlan = it.key();
        }
        QString strText = QStringLiteral("%1 · %2 · %3").arg(info.strBrand, info.strModel, info.strSerial);
        if (!strInPlan.isEmpty()) strText += tr("（已在方案：%1）").arg(strInPlan);
        auto* pItem = new QListWidgetItem(strText, m_pListFound);
        pItem->setToolTip(strText);   // 同左栏：窄时悬停看全
        pItem->setData(Qt::UserRole, info.strBrand + QLatin1Char('\t') + info.strSerial);
        if (!strInPlan.isEmpty()) pItem->setFlags(pItem->flags() & ~Qt::ItemIsEnabled);   // 已在方案里的不能再加
    }
    if (vecFound.isEmpty()) m_pListFound->addItem(tr("（没发现相机：看网线、网口地址与相机是否被别的程序占着）"));
    m_pBtnAddFound->setEnabled(canEdit());
}

void DeviceWindow::onCameraSelected() {
    // 20261004 ZJH 换相机前，原来那台排着的改动先写掉（按 m_strFeatCam 写给原来那台）、攒着的结构参数先重装
    flushFeatureEdits();
    flushStructural();
    if (!m_strPreviewCam.isEmpty() && m_strPreviewCam != currentCamera()) stopPreviewIfAny();   // 换相机：原来那台别留在预览里
    rebuildFeatureTable();
}

void DeviceWindow::rebuildFeatureTable() {
    const QString strCam = currentCamera();
    m_strFeatCam = strCam;    // 20261004 ZJH 参数表从此对应这台（排着的改动写给它）
    m_setFeatDirty.clear();   // 20261004 ZJH 行号作废：表要整张重建
    m_bFeatEditInSetup = false;   // 20261025 ZJH P2-b3：排着的改动作废了
    m_vecFeatRows.clear();
    m_mapInitial.clear();
    m_pFeatTable->setRowCount(0);
    if (strCam.isEmpty()) {
        setStatus(m_pLblFeat, tr("先在左栏选一台相机"), false);
        return;
    }
    const QJsonObject feats = m_solution.cameras.value(strCam).toObject().value(QStringLiteral("features")).toObject();
    for (const DeviceFeatureItem& item : deviceFeatureCatalog()) {
        DeviceFeatureRow row;
        row.strKey = item.strKey;
        row.strLabel = item.strLabel;
        const QJsonValue v = feats.value(item.strKey);
        row.strPlanValue = v.isUndefined() ? QString() : v.toVariant().toString();
        row.bStructural = vision::isStructuralFeature(item.strKey);
        QString strErr;
        if (m_hooks.fnFeatureInfo && m_hooks.fnFeatureInfo(strCam, item.strKey, &row.info, &strErr)) {
            row.bHasInfo = true;
            row.bEditable = row.info.strAccess.isEmpty() || row.info.strAccess == QStringLiteral("rw");
        }
        m_vecFeatRows << row;
    }
    m_pFeatTable->setRowCount(static_cast<int>(m_vecFeatRows.size()));
    const bool bCanEdit = canEdit();
    for (int i = 0; i < m_vecFeatRows.size(); ++i) {
        const DeviceFeatureRow& row = m_vecFeatRows[i];
        m_pFeatTable->setItem(i, kFeatName, new QTableWidgetItem(row.strLabel));
        m_pFeatTable->item(i, kFeatName)->setToolTip(row.strKey);   // 相机节点名（GenICam 名），查手册用
        m_pFeatTable->setItem(i, kFeatPlan, new QTableWidgetItem(row.strPlanValue.isEmpty() ? QStringLiteral("—") : row.strPlanValue));
        m_pFeatTable->setItem(i, kFeatCam, new QTableWidgetItem(row.bHasInfo ? row.info.strValue : QStringLiteral("—")));
        QWidget* pEditor = makeFeatureEditor(row, m_pFeatTable);
        pEditor->setEnabled(bCanEdit && (row.bEditable || !row.bHasInfo));
        m_pFeatTable->setCellWidget(i, kFeatNew, pEditor);
        m_mapInitial.insert(i, editorValue(pEditor));
        // 20261004 ZJH 改了就生效：数值框边拖边改（valueChanged）走 0.3 s 防抖，回车 / 失焦（editingFinished）与下拉选中立刻写；
        // 接线排在设初值之后，建表时的赋值不会被当成用户改动。信号的接收者是编辑器本身：表重建删掉编辑器时连接随之断开
        if (auto* pCombo = qobject_cast<QComboBox*>(pEditor)) {
            connect(pCombo, &QComboBox::currentIndexChanged, pCombo, [this, i] { onFeatureEdited(i, true); });
        } else if (auto* pSpin = qobject_cast<QSpinBox*>(pEditor)) {
            connect(pSpin, &QSpinBox::valueChanged, pSpin, [this, i] { onFeatureEdited(i, false); });
            connect(pSpin, &QSpinBox::editingFinished, pSpin, [this, i] { onFeatureEdited(i, true); });
        } else if (auto* pDSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) {
            connect(pDSpin, &QDoubleSpinBox::valueChanged, pDSpin, [this, i] { onFeatureEdited(i, false); });
            connect(pDSpin, &QDoubleSpinBox::editingFinished, pDSpin, [this, i] { onFeatureEdited(i, true); });
        } else if (auto* pLine = qobject_cast<QLineEdit*>(pEditor)) {
            connect(pLine, &QLineEdit::editingFinished, pLine, [this, i] { onFeatureEdited(i, true); });
        }
        const QString strNote = featureNote(row);
        m_pFeatTable->setItem(i, kFeatNote, new QTableWidgetItem(strNote));
        m_pFeatTable->item(i, kFeatNote)->setToolTip(strNote);   // 说明长：窄窗口下看不全时悬停看
    }
    m_pFeatTable->resizeColumnsToContents();   // 填完量一次（不是每行一次）
    // 20260929 ZJH 「新值」列按编辑器的尺寸提示会量得很宽，把说明列挤出视野：限个宽
    m_pFeatTable->setColumnWidth(kFeatNew, std::min(m_pFeatTable->columnWidth(kFeatNew), 150));
    setStatus(m_pLblFeat, bCanEdit ? QString() : tr("只读：改参要「设备设置」权限"), false);
}

// ============================================================================
// 20261004 ZJH 相机参数改了就生效（用户 10-04「相机界面改了不实时生效」）。
// 原来的 onApplyFeatures 是点「应用」一次收集全表；现在改一格写一格：
//   即时参数（曝光、增益、帧率、包大小）：相机开着就在线直写、再写回方案，预览里当场看得到；相机没开只写方案；
//   结构参数（像素格式、宽高、偏移）：先写进方案，停手 1.5 s 一次重装（连续改宽、高只重装一次），原来在预览就接着预览；
//   吸附不了 / 相机拒收：那一格退回改之前的值，状态行红字说原因。
// 怎么生效由纯函数 planFeatureEdit 定（与原来 splitEdits / snapToInfo 同一口径，有单测）
// ============================================================================

namespace {
// 把一个值摆回编辑器（不触发改动信号：这是程序在退回 / 摆吸附结果，不是用户改的）
void setEditorValue(QWidget* pEditor, const QString& strValue) {
    const QSignalBlocker block(pEditor);
    if (auto* pCombo = qobject_cast<QComboBox*>(pEditor)) { pCombo->setCurrentIndex(std::max(0, pCombo->findText(strValue))); return; }
    if (auto* pSpin = qobject_cast<QSpinBox*>(pEditor)) { pSpin->setValue(static_cast<int>(strValue.toLongLong())); return; }
    if (auto* pDSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) { pDSpin->setValue(strValue.toDouble()); return; }
    if (auto* pEdit = qobject_cast<QLineEdit*>(pEditor)) pEdit->setText(strValue);
}
}   // namespace

void DeviceWindow::onFeatureEdited(int nRow, bool bNow) {
    m_setFeatDirty.insert(nRow);   // 记下这一行，写的时候以编辑器此刻的值为准
    if (undoRecording()) m_bFeatEditInSetup = true;   // 20261025 ZJH P2-b3 评审 5：调机态改的——落盘时已切到生产态也照样登记
    if (bNow) flushFeatureEdits(); // 回车 / 失焦 / 下拉选中：当场写
    else m_pFeatTimer->start();    // 拖箭头、滚轮：停手 0.3 s 再写（每次都重新计时）
}

void DeviceWindow::flushFeatureEdits() {
    if (m_pFeatTimer) m_pFeatTimer->stop();
    if (m_setFeatDirty.isEmpty()) return;
    QList<int> lstRows = m_setFeatDirty.values();   // 按行号顺序写（状态行的说明也按表上的顺序）
    std::sort(lstRows.begin(), lstRows.end());
    m_setFeatDirty.clear();
    const bool bSetupEdit = m_bFeatEditInSetup;   // 20261025 ZJH P2-b3 评审 5：这一批是不是调机态改的
    m_bFeatEditInSetup = false;
    const QString strCam = m_strFeatCam;   // 表对应的那台（换相机时排着的改动写给原来那台）
    if (strCam.isEmpty()) return;
    if (!canEdit()) {   // 写的那一刻再查一次：打开窗口之后可能已经注销或降权
        setStatus(m_pLblFeat, tr("需要「设备设置」权限"), true);
        rebuildFeatureTable();   // 编辑器退回现值
        return;
    }
    if (!m_solution.cameras.contains(strCam)) {
        setStatus(m_pLblFeat, tr("相机 %1 没写进方案（是缺省模拟相机）：先从「发现的相机」加入方案，再改参数").arg(strCam), true);
        rebuildFeatureTable();
        return;
    }
    QStringList lstMsg;    // 状态行：写了什么、吸附成了什么、哪些没写进去
    bool bError = false;   // 有没有没写进去的
    bool bEdited = false;  // 方案改没改（改了要喊组合根刷新别的窗口）
    // 20261025 ZJH P2-b3：撤销登记——动手前的方案（有结构 / 下次生效参数时整步快照）、即时参数逐个记下改前改后（撤销直接下发旧值）
    const bool bRecord = m_pUndoSession && (undoRecording() || bSetupEdit);   // 20261025 ZJH 评审 5：此刻调机态，或改的那一刻是调机态
    const QByteArray baBefore = bRecord ? m_pUndoSession->stepSnapshot() : QByteArray();
    QVector<LiveFeatureChange> vecLiveOld;   // 20261025 ZJH 即时参数：改前（相机值、方案里的原值）
    QVector<LiveFeatureChange> vecLiveNew;   // 20261025 ZJH 即时参数：改后
    QStringList lstLabels;                   // 20261025 ZJH 改了的参数中文名（步名）
    bool bPlanChange = false;                // 20261025 ZJH 有没有结构 / 下次生效参数
    for (const int i : lstRows) {
        if (i < 0 || i >= m_vecFeatRows.size()) continue;   // 表重建过：行号作废
        QWidget* pEditor = m_pFeatTable->cellWidget(i, kFeatNew);
        const QString strNow = editorValue(pEditor);          // 用户此刻填的
        if (strNow == m_mapInitial.value(i)) continue;        // 改回了原值：不写
        DeviceFeatureRow& row = m_vecFeatRows[i];
        const FeatureEditPlan plan = planFeatureEdit(row, strNow);
        if (plan.kind == FeatureEditKind::Invalid) {
            lstMsg << tr("%1：%2").arg(row.strLabel, plan.strNote);
            bError = true;
            setEditorValue(pEditor, m_mapInitial.value(i));   // 退回改之前
            continue;
        }
        if (plan.kind == FeatureEditKind::NoChange) {   // 与方案、相机都一样：记住这个值，什么都不写
            m_mapInitial[i] = strNow;
            continue;
        }
        QString strErr;   // 写不进去的原因
        QString strCamBefore = row.info.strValue;   // 20261025 ZJH P2-b3：相机此刻的值（撤销下发它）
        if (bRecord && plan.kind == FeatureEditKind::Live && m_hooks.fnFeatureInfo) {   // 20261025 ZJH 评审 7：表上那份是上次回读的，下发前现读一次（对位基线复位这类瞬时写会改相机）
            vision::FeatureInfo fiNow;
            QString strInfoErr;
            if (m_hooks.fnFeatureInfo(strCam, row.strKey, &fiNow, &strInfoErr)) strCamBefore = fiNow.strValue;
        }
        const QJsonValue jvPlanBefore = m_solution.cameras.value(strCam).toObject().value(QStringLiteral("features")).toObject().value(row.strKey);   // 20261025 ZJH 方案里的原值
        if (plan.kind == FeatureEditKind::Live && m_hooks.fnApplyLive && !m_hooks.fnApplyLive(strCam, row.strKey, plan.strValue, &strErr)) {
            // 即时参数先在线直写；相机不收就不改方案（免得方案与相机对不上）
            lstMsg << tr("%1 没写进相机：%2").arg(row.strLabel, strErr);
            bError = true;
            setEditorValue(pEditor, m_mapInitial.value(i));
            continue;
        }
        if (!m_solution.setCameraFeature(strCam, row.strKey, plan.strValue, &strErr)) {
            lstMsg << tr("%1 没写进方案：%2").arg(row.strLabel, strErr);
            bError = true;
            continue;
        }
        bEdited = true;
        lstLabels << row.strLabel;
        if (plan.kind == FeatureEditKind::Live) {   // 20261025 ZJH P2-b3：即时参数记改前改后
            // 20261025 ZJH 评审 8：改后的方案值写完回读（方案里原是数 8000、相机不同时改成 8000：按文本比没写，方案里还是数——重做要放回的是它）
            const QJsonValue jvPlanAfter = m_solution.cameras.value(strCam).toObject().value(QStringLiteral("features")).toObject().value(row.strKey);
            vecLiveOld.push_back({row.strKey, strCamBefore, jvPlanBefore});
            vecLiveNew.push_back({row.strKey, plan.strValue, jvPlanAfter});
        } else {
            bPlanChange = true;
        }
        row.strPlanValue = plan.strValue;
        if (QTableWidgetItem* pPlan = m_pFeatTable->item(i, kFeatPlan)) pPlan->setText(plan.strValue);
        if (plan.kind == FeatureEditKind::Live) {
            // 相机可能把值落到自己的步进上：写完回读一次「相机当前」，读不回来就显示写进去的值
            vision::FeatureInfo fi;
            QString strInfoErr;
            if (m_hooks.fnFeatureInfo && m_hooks.fnFeatureInfo(strCam, row.strKey, &fi, &strInfoErr)) row.info = fi;
            else row.info.strValue = plan.strValue;
            if (QTableWidgetItem* pCam = m_pFeatTable->item(i, kFeatCam)) pCam->setText(row.info.strValue);
        }
        if (plan.strValue != strNow) setEditorValue(pEditor, plan.strValue);   // 吸附过：把吸附后的值摆回去
        m_mapInitial[i] = plan.strValue;
        if (!plan.strNote.isEmpty()) lstMsg << QStringLiteral("%1 %2").arg(row.strLabel, plan.strNote);
        if (plan.kind == FeatureEditKind::Structural) {
            if (!m_lstStructPending.contains(row.strLabel)) m_lstStructPending << row.strLabel;
            m_pStructTimer->start();   // 停手 1.5 s 一次重装
            lstMsg << tr("%1 = %2 已写进方案，停手后重装相机生效").arg(row.strLabel, plan.strValue);
        } else if (plan.kind == FeatureEditKind::PlanOnly) {
            lstMsg << tr("%1 = %2 已写进方案，下次打开相机生效").arg(row.strLabel, plan.strValue);
        } else {
            lstMsg << tr("%1 = %2 已生效").arg(row.strLabel, row.info.strValue);
        }
    }
    if (bEdited) emit solutionEdited();
    if (bEdited && bRecord) {
        const QString strText = tr("改相机 %1 的%2").arg(strCam, lstLabels.join(tr("、")));   // 20261025 ZJH 步名
        if (bPlanChange) {
            // 20261025 ZJH 有结构 / 下次生效参数：整步快照（撤销 = 方案换回去、重装——结构参数没有在线入口）
            m_pUndoSession->recordStep(strText, baBefore);
        } else {
            // 20261025 ZJH 只有即时参数：反向命令（撤销 = 旧值直接下发给相机、方案里放回，不重装）；同一台相机同一组键 1 s 内合成一步（拖箭头、滚轮）
            QStringList lstKeys;
            for (const LiveFeatureChange& c : vecLiveNew) lstKeys << c.strKey;
            QVector<LiveFeatureChange> vecUndo = vecLiveOld;
            std::reverse(vecUndo.begin(), vecUndo.end());   // 20261025 ZJH 撤销倒着来
            const QPointer<DeviceWindow> pSelf(this);   // 20261025 ZJH 评审 12：栈比窗口活得久时不碰已析构的窗口
            const auto fnApply = [pSelf, strCam](const QVector<LiveFeatureChange>& vec, QString* pWhy) {
                if (!pSelf) {
                    if (pWhy) *pWhy = tr("设备窗口已经不在了");
                    return false;
                }
                return pSelf->applyLiveFeaturesForUndo(strCam, vec, pWhy);
            };
            m_pUndoSession->recordAction(strText,
                                         [fnApply, vecUndo](QString* pWhy) { return fnApply(vecUndo, pWhy); },
                                         [fnApply, vecLiveNew](QString* pWhy) { return fnApply(vecLiveNew, pWhy); },
                                         QStringLiteral("cam/%1/%2").arg(strCam, lstKeys.join(QLatin1Char('|'))));
        }
    }
    if (!lstMsg.isEmpty()) setStatus(m_pLblFeat, lstMsg.join(tr("；")), bError);
}

void DeviceWindow::setUndoSession(UndoSession* pSession) {
    m_pUndoSession = pSession;
    if (pSession && !m_bFlushRegistered) {   // 20261025 ZJH 撤 / 重做之前先把还在防抖的写掉（评审 12：只挂一次；会话没有摘除接口，窗口先死时回调认 QPointer）
        m_bFlushRegistered = true;
        const QPointer<DeviceWindow> pSelf(this);
        pSession->addFlushFn([pSelf] {
            if (pSelf) pSelf->flushPendingForUndo();
        });
    }
    if (m_pCommPage) {   // 20261025 ZJH P2-b3b：通讯页改的（实例增删改）登记成反向命令；登记与否同本窗口（有会话且调机态）
        const QPointer<DeviceWindow> pSelf(this);
        m_pCommPage->setUndoRecorder([pSelf] { return pSelf && pSelf->undoRecording(); },
                                     [pSelf](const CommUndoStep& step) {
                                         if (pSelf) pSelf->recordCommStep(step);
                                     });
    }
}

void DeviceWindow::recordCommStep(const CommUndoStep& step) {
    if (!m_pUndoSession) return;   // 20261025 ZJH 没接会话
    const QPointer<DeviceWindow> pSelf(this);
    // 20261025 ZJH 撤 / 重做做成了：通讯页按宿主重同步（评审 4：交不了的有错改动作废、右栏重建；宿主的推送是排队的，这一下先刷）
    const auto fnWrap = [pSelf](const CommUndoFn& fn) {
        return [pSelf, fn](QString* pWhy) {
            const bool bOk = fn && fn(pWhy);
            if (bOk && pSelf && pSelf->m_pCommPage) pSelf->m_pCommPage->resyncAfterUndo();
            return bOk;
        };
    };
    // 20261025 ZJH 不合并（防抖已经合过；合了之后前一条「做完的样子」对不上此刻，核对会拒）；不碰方案：推之前先核对栈外写入（评审 3）
    m_pUndoSession->recordNeutralAction(step.strText, fnWrap(step.fnUndo), fnWrap(step.fnRedo));
}

void DeviceWindow::refreshAfterUndo(bool bStructural) {
    if (bStructural) {   // 20261025 ZJH 评审 9：重装已经做了——排着的结构重装作废（不然 1.5 s 后再重装一次、说「已重装生效」，它的重读还会丢掉防抖中的参数）
        if (m_pStructTimer) m_pStructTimer->stop();
        m_lstStructPending.clear();
    }
    if (!isVisible()) return;   // 20261025 ZJH 关着：下次打开 open() 全量刷新
    pollPreview();              // 20261025 ZJH 重装会把预览清掉：界面收回
    refreshCameraList();
    rebuildFeatureTable();
    refreshStationTable();
    refreshAcqList();
}

void DeviceWindow::refreshFeatureTableFor(const QString& strCamera) {
    if (!isVisible() || currentCamera() != strCamera) return;   // 20261026 ZJH 关着 / 看的是别的相机：下次打开或切过去时按方案重读
    if (m_pFeatTimer && m_pFeatTimer->isActive()) flushFeatureEdits();   // 20261026 ZJH 这里还在防抖的先写掉（重建会清排着的行）
    rebuildFeatureTable();   // 20261026 ZJH 重读（相机当前 / 方案两列）
}

void DeviceWindow::setUndoRedoFn(std::function<QString(bool bUndo, bool* pOk)> fn) {
    const bool bFirst = !m_fnUndoRedo;   // 20261025 ZJH 快捷键只建一次
    m_fnUndoRedo = std::move(fn);
    if (!bFirst) return;
    if (!isWindow()) return;   // 20261027 ZJH P2-h3：挂成主窗口的页——主窗口的 Ctrl+Z 管这里（再建一个同键的两个都不响）
    const auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);
        pSc->setContext(Qt::WindowShortcut);   // 20261025 ZJH 本窗口激活时；编辑框里打字时的 Ctrl+Z 照旧归编辑框（它先接快捷键覆盖事件）
        connect(pSc, &QShortcut::activated, this, [this, bUndo] {
            if (!m_fnUndoRedo) return;
            bool bOk = false;
            const QString strMsg = m_fnUndoRedo(bUndo, &bOk);
            if (!strMsg.isEmpty()) setStatus(currentPageStatus(), strMsg, !bOk);   // 20261025 ZJH 结果写当前页的页脚（主窗口底栏在后面看不见）
        });
    };
    fnShortcut(keys::undo(), true);
    fnShortcut(keys::redo(), false);
    fnShortcut(keys::redoAlt(), false);
}

QLabel* DeviceWindow::currentPageStatus() const {
    const QWidget* pPage = m_pTabs ? m_pTabs->currentWidget() : nullptr;
    for (QLabel* pLbl : {m_pLblFeat, m_pLblStation, m_pLblIo, m_pLblMotion, m_pLblAcq}) {   // 20261025 ZJH 当前页上的那个页脚
        if (pLbl && pPage && pPage->isAncestorOf(pLbl)) return pLbl;
    }
    return m_pLblFeat;   // 20261025 ZJH 通讯页没有这类页脚：写相机页的
}

bool DeviceWindow::undoRecording() const {
    return m_pUndoSession && AppMode::instance().mode() == AppMode::Mode::Setup;   // 20261025 ZJH 生产态不进栈（P2b-5）
}

void DeviceWindow::flushPendingForUndo() {
    if (m_pFeatTimer && m_pFeatTimer->isActive()) flushFeatureEdits();             // 20261025 ZJH 相机参数还在 0.3 s 防抖里
    if (m_pStationTimer && m_pStationTimer->isActive()) {                          // 20261025 ZJH 工位表还在 1.5 s 防抖里
        m_pStationTimer->stop();
        onApplyStations();
    }
    if (m_pCommPage) m_pCommPage->flushPending();   // 20261025 ZJH P2-b3b：通讯页还在防抖的（停着 0.3 s、运行中 1.5 s）、打了字没交的
}

bool DeviceWindow::applyLiveFeaturesForUndo(const QString& strCam, const QVector<LiveFeatureChange>& vecChanges, QString* pWhy) {
    // 20261025 ZJH 逐个：先下发给相机，再把方案里的值放回。相机不收（掉线、此刻范围变了）方案照样放回、交回告警——
    // 撤销以方案为准：当成没做成会让这一步一直撤不动、挡住更早的撤销；相机下次打开 / 重装按方案下发，参数表「方案 / 相机」两列也看得出差
    QStringList lstRejected;   // 20261025 ZJH 相机没收的（键与原因）
    // 20261025 ZJH 评审 11：没收的相机，装配层的回放副本还是撤掉的值（掉线重连按它回放）——告警说「重装相机后」，不说「下次打开」
    for (const LiveFeatureChange& c : vecChanges) {
        QString strErr;
        if (!m_hooks.fnApplyLive || !m_hooks.fnApplyLive(strCam, c.strKey, c.strCamValue, &strErr)) {
            lstRejected << tr("%1（%2）").arg(c.strKey, strErr.isEmpty() ? tr("没接相机") : strErr);
        }
        if (!m_solution.restoreCameraFeature(strCam, c.strKey, c.jvPlan, &strErr)) {   // 20261025 ZJH 方案里没这台相机：真没做成
            if (pWhy) *pWhy = strErr;
            return false;
        }
    }
    emit solutionEdited();
    if (isVisible() && currentCamera() == strCam) rebuildFeatureTable();   // 20261025 ZJH 开着、看的是这台：表跟上
    if (!lstRejected.isEmpty() && pWhy) {   // 20261025 ZJH 做成了、有告警
        *pWhy = tr("相机 %1 没收：%2——方案已放回，重装相机后按方案生效").arg(strCam, lstRejected.join(tr("；")));
    }
    return true;   // 20261025 ZJH 方案放回了
}

void DeviceWindow::flushStructural() {
    // 20261025 ZJH P2-b3 评审 9：重装后要重读参数表（清掉排着的行）——防抖中的参数先写掉，不然拖着曝光时碰上这一下就丢了
    if (m_pFeatTimer && m_pFeatTimer->isActive()) flushFeatureEdits();
    if (m_pStructTimer) m_pStructTimer->stop();
    if (m_lstStructPending.isEmpty()) return;
    const QStringList lstKeys = m_lstStructPending;   // 这一轮重装覆盖的参数（中文名）
    m_lstStructPending.clear();
    const QString strCam = m_strFeatCam;                     // 改的是哪一台
    const bool bWasPreviewing = !m_strPreviewCam.isEmpty();  // 重装会停预览：原来在预览，装完接着预览
    const bool bOk = rebuildNow();                           // 保持原运行态；失败弹框（结构参数改坏了相机可能打不开）
    rebuildFeatureTable();                                   // 重读相机当前值（宽高等可能被相机落到合法值）
    refreshCameraList();
    if (bOk && bWasPreviewing && currentCamera() == strCam && m_pBtnPreview) m_pBtnPreview->setChecked(true);   // 接着预览（走用户点「开始预览」同一条路）
    setStatus(m_pLblFeat, bOk ? tr("改了结构参数（%1），已重装生效").arg(lstKeys.join(tr("、")))
                              : tr("结构参数（%1）已写进方案，重装失败，下次重装（重启、换型）时生效").arg(lstKeys.join(tr("、"))),
              !bOk);
}

void DeviceWindow::onAddFoundCamera() {
    if (!canEdit()) {
        setStatus(m_pLblFeat, tr("需要「设备设置」权限"), true);
        return;
    }
    // 20261025 ZJH P2-b3 评审 10：防抖中的先写掉、各自成步——不然在下面「绑到哪个工位」框的事件循环里到点，被这一步的前后快照一起吞进去；
    // 工位表的那笔原来还会被末尾的重读丢掉
    flushPendingForUndo();
    const QListWidgetItem* pItem = m_pListFound->currentItem();
    if (!pItem || !(pItem->flags() & Qt::ItemIsEnabled) || pItem->data(Qt::UserRole).toString().isEmpty()) {
        setStatus(m_pLblFeat, tr("先在「发现的相机」里选一台还没在方案里的"), true);
        return;
    }
    const QStringList lst = pItem->data(Qt::UserRole).toString().split(QLatin1Char('\t'));   // 品牌 \t 序列号
    const QString strName = m_solution.freeCameraName();
    const QByteArray baBefore = undoRecording() ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261025 ZJH P2-b3：动手前的方案（加相机 + 绑工位一起算一步）
    QString strErr;
    if (!m_solution.addCamera(strName, lst.value(0), lst.value(1), &strErr)) {
        setStatus(m_pLblFeat, strErr, true);
        return;
    }
    emit solutionEdited();
    // 20261004 ZJH 用户 10-04「相机加入方案显示未装配」：装配器按工位建相机，没绑到本机相机来源工位的相机不会被打开——
    // 列表里「未装配」、预览与读写参数都用不了，原来还得自己去「工位」页选相机、点应用、再答「现在重建？」。
    // 改成加入时紧接着问一句绑到哪个工位：选了就绑（图像源是文件 / 文件夹的一并改成相机取图）、直接重装
    const QVector<BindChoice> vecChoices = bindChoicesOf(m_solution);   // 本机工位
    QString strBoundTo;   // 绑到了哪个工位（空 = 没绑）
    QString strBindErr;   // 绑不上的原因
    bool bRebuilt = false;   // 绑上之后重装成功没有
    if (!vecChoices.isEmpty()) {
        QStringList lstItems;   // 对话框里的选项：每个工位一行 + 最后「先不绑」
        for (const BindChoice& c : vecChoices) {
            QString strText = c.strCurrentCamera.isEmpty() ? tr("%1（现在没有相机）").arg(c.strStation)
                                                          : tr("%1（换掉现在的 %2）").arg(c.strStation, c.strCurrentCamera);
            if (c.bFileSource) strText += tr("——图像源现在是文件 / 文件夹，会改成相机取图");   // 说在前头：这一步会改流程参数
            lstItems << strText;
        }
        lstItems << tr("先不绑（相机先不打开，以后在「工位」页绑）");
        bool bOk = false;   // 用户点了确定（取消 / 关窗 = 先不绑）
        const QString strPicked = QInputDialog::getItem(this, tr("把 %1 绑到哪个工位").arg(strName),
                                                        tr("绑上就按这个工位打开相机，马上能预览、改参数："), lstItems, 0, false, &bOk);
        const int nPick = bOk ? static_cast<int>(lstItems.indexOf(strPicked)) : -1;   // 选的是第几个工位（最后一项「先不绑」不在 vecChoices 里）
        if (nPick >= 0 && nPick < vecChoices.size()) {
            BindUndo undo;   // 绑之前的样子：重装失败要退回去
            strBindErr = bindCameraToStation(&m_solution, strName, vecChoices[nPick].strStation, &undo);
            if (strBindErr.isEmpty()) {
                strBoundTo = vecChoices[nPick].strStation;
                emit solutionEdited();
                const bool bWasRunning = productionRunning();   // 绑之前产线在不在跑（重装失败会把它停下，退回后要按这个起）
                QString strOpenErr;   // 重装失败的原因（多半是相机打不开：网络不通 / 被占用）
                bRebuilt = rebuildWith(bWasRunning, false, &strOpenErr);   // 直接重装；失败先不弹框，下面退回原绑定再说
                if (!bRebuilt) {
                    // 20261004 ZJH 实机（10-04）：绑上真相机后打不开（MV_E_NETER 0x80000206），装配失败会清空全部工位，方案又已改成用这台相机——
                    // 产线从此起不来。退回绑之前（相机列表、图像源来源），再按原样重装，让运行回到能跑的样子；相机本身留在方案里（用户加的）
                    const QString strUndoErr = undoBindCamera(&m_solution, undo);
                    emit solutionEdited();
                    QString strRestoreErr;   // 退回之后重装的失败原因
                    const bool bRestored = strUndoErr.isEmpty() && rebuildWith(bWasRunning, true, &strRestoreErr);
                    if (!strUndoErr.isEmpty()) {
                        strBindErr = tr("绑到 %1 后打不开：%2；退回原来的绑定也失败了：%3（请到「工位」页手动改回）").arg(strBoundTo, strOpenErr, strUndoErr);
                    } else if (!bRestored) {
                        strBindErr = tr("绑到 %1 后打不开：%2；已退回原来的绑定，但重装也失败了：%3").arg(strBoundTo, strOpenErr, strRestoreErr);
                    } else {
                        strBindErr = tr("绑到 %1 后打不开：%2；已退回原来的绑定，运行已恢复。问题解决后到「工位」页再绑").arg(strBoundTo, strOpenErr);
                    }
                    strBoundTo.clear();   // 最终没绑上
                }
            }
        }
    }
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(tr("加相机 %1").arg(strName), baBefore);   // 20261025 ZJH P2-b3：结构快照步（绑没绑上都算这一步：方案此刻的样子）
    refreshCameraList();
    refreshFoundList();
    refreshStationTable();   // 工位页的相机列跟着变
    for (int i = 0; i < m_pListCams->count(); ++i) if (m_pListCams->item(i)->data(Qt::UserRole).toString() == strName) m_pListCams->setCurrentRow(i);
    if (!strBindErr.isEmpty()) {
        setStatus(m_pLblFeat, tr("已加入方案（名为 %1），但没绑上：%2").arg(strName, strBindErr), true);
    } else if (strBoundTo.isEmpty()) {
        setStatus(m_pLblFeat, tr("已加入方案，名为 %1；还没绑工位，相机先不打开——到「工位」页绑定后生效").arg(strName), false);
    } else if (bRebuilt) {
        setStatus(m_pLblFeat, tr("已加入方案并绑到 %2（名为 %1），已重装：可以预览、改参数了").arg(strName, strBoundTo), false);
    } else {
        setStatus(m_pLblFeat, tr("已加入方案并绑到 %2（名为 %1），但重装失败：下次重装（重启、换型或在「工位」页再改一格）时生效").arg(strName, strBoundTo), true);
    }
}

void DeviceWindow::onPreviewToggled(bool bStart) {
    if (!bStart) {
        stopPreviewIfAny();
        return;
    }
    if (!canEdit()) {   // 20260929 ZJH 预览会暂停这台相机的检测：与改参同一道「设备设置」权限（提交时再查一次，同应用）
        QSignalBlocker block(m_pBtnPreview);
        m_pBtnPreview->setChecked(false);
        setStatus(m_pLblPreview, tr("需要「设备设置」权限"), true);
        return;
    }
    const QString strCam = currentCamera();
    QString strErr;
    const bool bOk = !strCam.isEmpty() && m_hooks.fnPreview && m_hooks.fnPreview(strCam, true, &strErr);
    if (!bOk) {
        QSignalBlocker block(m_pBtnPreview);   // 回弹按钮不该再触发一次停预览
        m_pBtnPreview->setChecked(false);
        setStatus(m_pLblPreview, strCam.isEmpty() ? tr("先在左栏选一台相机")
                                                  : tr("进预览失败：%1").arg(strErr.isEmpty() ? tr("这里不能预览") : strErr), true);
        return;
    }
    m_strPreviewCam = strCam;
    m_bFirstPreviewFrame = true;
    m_pPreviewEmpty->hide();       // 20261028 ZJH P3-g：进了预览——空状态换成图位
    m_pView->widget()->show();   // 20261028 ZJH 图位露出来
    m_pBtnPreview->setText(tr("停止预览"));
    m_pPollTimer->start();
    setStatus(m_pLblPreview, tr("预览中：相机脱离触发自由出图，这台相机的检测暂停"), false);
}

void DeviceWindow::onPreviewFrame() {
    if (!m_pBridge) return;
    const abi::FramePtr pFrame = m_pBridge->takeLatest();   // 单消费者：取走即清空
    if (!pFrame || m_strPreviewCam.isEmpty() || !isVisible()) return;
    RecordView view;
    view.strStation = m_strPreviewCam;
    view.pFrame = pFrame;
    view.bHasFrame = true;
    m_pView->showRecord(view);
    if (m_bFirstPreviewFrame) {   // 新一轮预览的第一帧：适配窗口并报一次图幅
        m_pView->fitToWindow();
        m_bFirstPreviewFrame = false;
        try {
            Hlong nW = 0, nH = 0;   // 图幅：GetImageSize 出 Hlong，转成 qlonglong 再交给 arg（HALCON 返回类型不直接喂 QString）
            pFrame->hoImage.GetImageSize(&nW, &nH);
            setStatus(m_pLblPreview, tr("预览中 · %1 × %2").arg(static_cast<qlonglong>(nW)).arg(static_cast<qlonglong>(nH)), false);
        } catch (...) {   // 未初始化的图会抛 HALCON 异常：只是少报一次图幅，画面照常
        }
    }
}

void DeviceWindow::stopPreviewIfAny() {
    m_pPollTimer->stop();
    if (!m_strPreviewCam.isEmpty()) {
        QString strErr;
        if (m_hooks.fnPreview && !m_hooks.fnPreview(m_strPreviewCam, false, &strErr)) {
            setStatus(m_pLblPreview, tr("退预览时恢复检测失败：%1").arg(strErr), true);
        } else {
            setStatus(m_pLblPreview, tr("预览已停"), false);
        }
        m_strPreviewCam.clear();
    }
    if (m_pBridge) m_pBridge->clear();
    QSignalBlocker block(m_pBtnPreview);
    m_pBtnPreview->setChecked(false);
    m_pBtnPreview->setText(tr("开始预览"));
}

void DeviceWindow::pollPreview() {
    if (m_strPreviewCam.isEmpty()) { m_pPollTimer->stop(); return; }
    if (m_hooks.fnIsPreviewing && !m_hooks.fnIsPreviewing(m_strPreviewCam)) {   // 别处重装配 / 停机把预览清掉了
        m_strPreviewCam.clear();
        stopPreviewIfAny();
        setStatus(m_pLblPreview, tr("预览已结束（方案重装配或停机了）"), false);
    }
}

// ======================= 工位页 =======================
QWidget* DeviceWindow::buildStationPage() {
    auto* pPage = new QWidget(this);
    auto* pLay = new QVBoxLayout(pPage);
    // 20261028 ZJH P3-h：原来页顶这段说明挪到页签「工位」上的 ⓘ（构造函数里 addTabInfoTip）
    m_pStationTable = new QTableWidget(0, kBindCols, pPage);
    m_pStationTable->setHorizontalHeaderLabels({tr("工位"), tr("相机"), tr("触发"), tr("触发线"),
                                                tr("边沿"), tr("延时 µs"), tr("超时 ms"),
                                                tr("IO 设备"), tr("输入线"), tr("输入沿"),
                                                tr("结果输出"), tr("OK 线"), tr("NG 线"), tr("脉冲 ms"), tr("说明")});
    m_pStationTable->verticalHeader()->setVisible(false);
    m_pStationTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pStationTable->horizontalHeader()->setStretchLastSection(true);
    m_pStationTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pLay->addWidget(m_pStationTable, 1);
    // 20261004 ZJH 「应用」按钮删了（用户 10-04「先做 A 然后做 B」——B = 工位页也改了就生效）：表里任何一格改了，
    // 停手 1.5 s 自动应用并重装（m_pStationTimer → onApplyStations）。连着改几格只重装一次
    m_pLblStation = new QLabel(pPage);
    m_pLblStation->setWordWrap(true);
    pLay->addWidget(m_pLblStation);
    return pPage;
}

void DeviceWindow::refreshStationTable() {
    m_vecBindRows = bindingRowsOf(m_solution);
    QStringList lstCams = deviceCameraNames(m_solution);   // 相机下拉：与相机页同一份名单，再补上各行当前绑着的（从机 / 文件来源行的也要显示得出来）
    for (const StationBindingRow& row : m_vecBindRows) if (!row.strCamera.isEmpty() && !lstCams.contains(row.strCamera)) lstCams << row.strCamera;
    const QStringList lstIo = m_solution.ioDeviceNames();   // 20260929 ZJH M9 C6d：IO 设备下拉（IO 触发、结果输出共用一份）
    const bool bCanEdit = canEdit();
    m_pStationTable->setRowCount(static_cast<int>(m_vecBindRows.size()));
    for (int i = 0; i < m_vecBindRows.size(); ++i) {
        const StationBindingRow& row = m_vecBindRows[i];
        const bool bEditable = bCanEdit && !row.bRemote;
        m_pStationTable->setItem(i, kBindStation, new QTableWidgetItem(row.strStation));
        auto* pCam = new QComboBox(m_pStationTable);
        pCam->addItem(tr("（无）"), QString());
        for (const QString& strCam : lstCams) pCam->addItem(strCam, strCam);
        pCam->setCurrentIndex(std::max(0, pCam->findData(row.strCamera)));
        auto* pMode = makeModeCombo(row.mode, !lstIo.isEmpty(), m_pStationTable);
        auto* pLine = new QComboBox(m_pStationTable);
        pLine->addItems({QStringLiteral("Line0"), QStringLiteral("Line1"), QStringLiteral("Line2"), QStringLiteral("Line3")});
        if (pLine->findText(row.strTriggerLine) < 0) pLine->addItem(row.strTriggerLine);   // 方案里写了别的线名：照原样列出
        pLine->setCurrentText(row.strTriggerLine);
        auto* pEdge = new QComboBox(m_pStationTable);
        pEdge->addItem(tr("上升沿"), QStringLiteral("RisingEdge"));
        pEdge->addItem(tr("下降沿"), QStringLiteral("FallingEdge"));
        pEdge->setCurrentIndex(std::max(0, pEdge->findData(row.strActivation)));
        auto* pDelay = new QSpinBox(m_pStationTable);
        pDelay->setRange(0, 10000000);
        pDelay->setValue(row.nDelayUs);
        auto* pTimeout = new QSpinBox(m_pStationTable);
        pTimeout->setRange(1, 600000);
        pTimeout->setValue(row.nTimeoutMs);
        // 20260929 ZJH M9 C6d：IO 触发三列 + 结果输出四列
        auto* pIoDev = makeIoDeviceCombo(lstIo, row.strIoDevice, tr("（无）"), m_pStationTable);
        auto* pIoLine = makeLineSpin(0, row.nIoLine, m_pStationTable);
        auto* pIoEdge = new QComboBox(m_pStationTable);
        pIoEdge->addItem(tr("上升沿"), QStringLiteral("RisingEdge"));
        pIoEdge->addItem(tr("下降沿"), QStringLiteral("FallingEdge"));
        pIoEdge->setCurrentIndex(std::max(0, pIoEdge->findData(row.strIoEdge)));
        auto* pOutDev = makeIoDeviceCombo(lstIo, row.strOutputDevice, tr("（不出）"), m_pStationTable);
        auto* pOk = makeLineSpin(-1, row.nOkLine, m_pStationTable);
        auto* pNg = makeLineSpin(-1, row.nNgLine, m_pStationTable);
        auto* pPulse = new QSpinBox(m_pStationTable);
        pPulse->setRange(1, 10000);
        pPulse->setValue(row.nPulseMs);
        for (QWidget* pW : std::initializer_list<QWidget*>{pCam, pMode, pLine, pEdge, pDelay, pTimeout, pOutDev, pOk, pNg, pPulse}) pW->setEnabled(bEditable);
        // 20260929 ZJH M9 C6d：IO 触发三列只在触发模式是 IO 触发时可改（别的模式下值原样留着，存盘也不写）
        auto syncIo = [pMode, pIoDev, pIoLine, pIoEdge, bEditable] {
            const bool bIo = static_cast<vision::TriggerMode>(pMode->currentData().toInt()) == vision::TriggerMode::Io;
            for (QWidget* pW : std::initializer_list<QWidget*>{pIoDev, pIoLine, pIoEdge}) pW->setEnabled(bEditable && bIo);
        };
        connect(pMode, &QComboBox::currentIndexChanged, pIoDev, syncIo);   // 上下文取同一行的格子：行重建时连接随之作废
        syncIo();
        m_pStationTable->setCellWidget(i, kBindCamera, pCam);
        m_pStationTable->setCellWidget(i, kBindMode, pMode);
        m_pStationTable->setCellWidget(i, kBindLine, pLine);
        m_pStationTable->setCellWidget(i, kBindEdge, pEdge);
        m_pStationTable->setCellWidget(i, kBindDelay, pDelay);
        m_pStationTable->setCellWidget(i, kBindTimeout, pTimeout);
        m_pStationTable->setCellWidget(i, kBindIoDev, pIoDev);
        m_pStationTable->setCellWidget(i, kBindIoLine, pIoLine);
        m_pStationTable->setCellWidget(i, kBindIoEdge, pIoEdge);
        m_pStationTable->setCellWidget(i, kBindOutDev, pOutDev);
        m_pStationTable->setCellWidget(i, kBindOkLine, pOk);
        m_pStationTable->setCellWidget(i, kBindNgLine, pNg);
        m_pStationTable->setCellWidget(i, kBindPulse, pPulse);
        // 20261004 ZJH 改了就生效：任何一格改了都重新计时，停手 1.5 s 自动应用并重装（接线排在设初值之后，建表时的赋值不算改动；
        // 接收者是格子本身，表重建删掉格子时连接随之断开）
        for (QComboBox* pCombo : {pCam, pMode, pLine, pEdge, pIoDev, pIoEdge, pOutDev}) {
            connect(pCombo, &QComboBox::currentIndexChanged, pCombo, [this] {
                if (undoRecording()) m_bStationEditInSetup = true;   // 20261025 ZJH P2-b3 评审 5：调机态改的
                m_pStationTimer->start();
                setStatus(m_pLblStation, tr("停手片刻就应用并重装…"), false);
            });
        }
        for (QSpinBox* pSpin : {pDelay, pTimeout, pIoLine, pOk, pNg, pPulse}) {
            connect(pSpin, &QSpinBox::valueChanged, pSpin, [this] {
                if (undoRecording()) m_bStationEditInSetup = true;   // 20261025 ZJH P2-b3 评审 5：调机态改的
                m_pStationTimer->start();
                setStatus(m_pLblStation, tr("停手片刻就应用并重装…"), false);
            });
        }
        QStringList lstNote;
        if (row.bRemote) lstNote << tr("从机工位：本机不装配，只读");
        if (row.bFileSource) lstNote << tr("图像来源是文件 / 文件夹：不开相机，不能硬触发");
        // 20261014 ZJH Q10a 评审 B-M6：硬触发同步说清同步线与改的地方
        if (row.mode == vision::TriggerMode::HwSync) lstNote << tr("硬触发同步：IO 设备 %1 输出 %2（在装配向导「相机同步」里改）").arg(row.strSyncDevice).arg(row.nSyncLine);
        if (row.nCaptureSteps > 0) lstNote << tr("多帧采集 %1 步（步骤在方案 capture 段里配）").arg(row.nCaptureSteps);   // 20260929 ZJH M9 C6d
        m_pStationTable->setItem(i, kBindNote, new QTableWidgetItem(lstNote.join(tr("；"))));
    }
    m_pStationTable->resizeColumnsToContents();
    setStatus(m_pLblStation, bCanEdit ? QString() : tr("只读：改工位的相机与触发要「设备设置」权限"), false);
}

void DeviceWindow::onApplyStations() {
    if (!canEdit()) {
        setStatus(m_pLblStation, tr("需要「设备设置」权限"), true);
        return;
    }
    QVector<StationBindingRow> rows = m_vecBindRows;   // 隐藏字段（文件来源 / 从机标记）从取行时带着
    for (int i = 0; i < rows.size(); ++i) {
        StationBindingRow& row = rows[i];
        if (row.bRemote) continue;
        row.strCamera = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindCamera))->currentData().toString();
        row.mode = static_cast<vision::TriggerMode>(qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindMode))->currentData().toInt());
        row.strTriggerLine = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindLine))->currentText();
        row.strActivation = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindEdge))->currentData().toString();
        row.nDelayUs = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindDelay))->value();
        row.nTimeoutMs = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindTimeout))->value();
        row.strIoDevice = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindIoDev))->currentData().toString();   // 20260929 ZJH M9 C6d
        row.nIoLine = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindIoLine))->value();
        row.strIoEdge = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindIoEdge))->currentData().toString();
        row.strOutputDevice = qobject_cast<QComboBox*>(m_pStationTable->cellWidget(i, kBindOutDev))->currentData().toString();
        row.nOkLine = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindOkLine))->value();
        row.nNgLine = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindNgLine))->value();
        row.nPulseMs = qobject_cast<QSpinBox*>(m_pStationTable->cellWidget(i, kBindPulse))->value();
    }
    int nChanged = 0;
    const bool bSetupEdit = m_bStationEditInSetup;   // 20261025 ZJH P2-b3 评审 5：这一批是不是调机态改的
    m_bStationEditInSetup = false;
    const bool bRecord = m_pUndoSession && (undoRecording() || bSetupEdit);
    const QByteArray baBefore = bRecord ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261025 ZJH P2-b3：动手前的方案
    const QString strProblem = applyBindingRows(&m_solution, rows, &nChanged);
    if (!strProblem.isEmpty()) {
        setStatus(m_pLblStation, tr("没应用（方案没动）：%1").arg(strProblem), true);
        return;
    }
    if (nChanged == 0) {
        setStatus(m_pLblStation, tr("没有改动"), false);
        return;
    }
    emit solutionEdited();
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(tr("改工位的相机 / 触发 / IO / 输出（%1 项）").arg(nChanged), baBefore);   // 20261025 ZJH P2-b3：结构快照步（撤销 = 换回去、重装）
    const bool bRebuilt = rebuildNow();   // 20261004 ZJH 改了就生效：直接重装，不再问「现在重建？」
    refreshStationTable();
    refreshCameraList();
    setStatus(m_pLblStation, bRebuilt ? tr("已应用 %1 项并重装生效").arg(nChanged)
                                      : tr("已应用 %1 项（写进方案），重装失败；下次重装（重启、换型或再改一格）时生效").arg(nChanged), !bRebuilt);
}

// ======================= IO 页（M9 C6d） =======================
QWidget* DeviceWindow::buildIoPage() {
    auto* pPage = new QWidget(this);
    auto* pLay = new QHBoxLayout(pPage);
    auto* pLeft = new QVBoxLayout();
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：IO 页的说明收进字段名「方案里的 IO 设备」后面的 ⓘ（原来是列表下面一段常驻说明，原字原样）
    pLeft->addWidget(withInfoTip(new QLabel(tr("方案里的 IO 设备"), pPage),
                                 tr("IO 设备在方案的 io 段里配。这里看各路输入、点按钮开关输出、调光源亮度。"
                                    "手动输出和产线的结果信号 / 塔灯用的是同一路，产线在跑时慎用；手动写入都记审计。"), pPage));
    m_pListIo = new QListWidget(pPage);
    pLeft->addWidget(m_pListIo, 1);
    pLay->addLayout(pLeft, 1);
    auto* pRight = new QVBoxLayout();
    m_pIoPanel = new QWidget(pPage);
    auto* pPanelLay = new QVBoxLayout(m_pIoPanel);
    pPanelLay->setContentsMargins(0, 0, 0, 0);
    pRight->addWidget(m_pIoPanel, 1);
    m_pLblIo = new QLabel(pPage);
    m_pLblIo->setWordWrap(true);
    pRight->addWidget(m_pLblIo);
    pLay->addLayout(pRight, 3);
    connect(m_pListIo, &QListWidget::currentRowChanged, this, [this] { onIoSelected(); });
    return pPage;
}

void DeviceWindow::refreshIoList() {
    const QString strKeep = currentIoDevice();
    {
        QSignalBlocker block(m_pListIo);   // 重填期间不触发「换了设备」
        m_pListIo->clear();
        const QJsonObject devices = m_solution.io.value(QStringLiteral("devices")).toObject();
        int nRow = 0;
        for (const QString& strName : m_solution.ioDeviceNames()) {
            const QString strBrand = devices.value(strName).toObject().value(QStringLiteral("brand")).toString();
            auto* pItem = new QListWidgetItem(QStringLiteral("%1 · %2").arg(strName, strBrand.isEmpty() ? tr("？") : strBrand), m_pListIo);
            pItem->setData(Qt::UserRole, strName);
            if (strName == strKeep) nRow = m_pListIo->count() - 1;   // 选回原来那台；没有就第一台
        }
        if (m_pListIo->count() > 0) m_pListIo->setCurrentRow(nRow);
    }
    onIoSelected();
}

QString DeviceWindow::currentIoDevice() const {
    const QListWidgetItem* pItem = m_pListIo ? m_pListIo->currentItem() : nullptr;
    return pItem ? pItem->data(Qt::UserRole).toString() : QString();
}

void DeviceWindow::onIoSelected() {
    // 右栏整块重建：路数随设备变。直接删旧内容——这里不在它自己的事件处理里（按钮的槽只写设备、不重建）
    // 20261029 ZJH 审核 A7-4：输出按钮的槽里回读发现要重建时走 refreshIo(true) 推迟一拍到这里，上面那句才成立
    delete m_pIoInner;
    m_pIoInner = nullptr;
    m_pLblIoState = nullptr;   // 跟着右栏内容一起没了
    m_vecInLamps.clear();
    m_vecOutBtns.clear();
    m_vecLightSpins.clear();
    m_strIoShown.clear();
    const QString strDev = currentIoDevice();
    if (strDev.isEmpty()) {
        setStatus(m_pLblIo, m_pListIo->count() == 0 ? tr("方案里没有 IO 设备（在方案的 io.devices 里配）") : QString(), false);
        return;
    }
    IoSnapshot snap;
    QString strErr;
    if (!m_hooks.fnIoSnapshot || !m_hooks.fnIoSnapshot(strDev, &snap, &strErr)) {
        setStatus(m_pLblIo, tr("%1 读不到：%2").arg(strDev, strErr.isEmpty() ? tr("没接 IO 钩子") : strErr), true);
        return;
    }
    const bool bCanEdit = canEdit();
    m_pIoInner = new QWidget(m_pIoPanel);
    auto* pLay = new QVBoxLayout(m_pIoInner);
    m_pLblIoState = new QLabel(m_pIoInner);
    pLay->addWidget(m_pLblIoState);
    auto* pInBox = new QGroupBox(tr("输入（%1 路）").arg(snap.vecInputs.size()), m_pIoInner);
    auto* pInGrid = new QGridLayout(pInBox);
    for (int i = 0; i < snap.vecInputs.size(); ++i) {
        auto* pLamp = new QLabel(QString::number(i), pInBox);
        pLamp->setAlignment(Qt::AlignCenter);
        pLamp->setMinimumSize(40, 28);
        pInGrid->addWidget(pLamp, i / 8, i % 8);   // 一行 8 路
        m_vecInLamps << pLamp;
    }
    pLay->addWidget(pInBox);
    auto* pOutBox = new QGroupBox(tr("输出（%1 路；点一下开 / 关）").arg(snap.vecOutputs.size()), m_pIoInner);
    auto* pOutGrid = new QGridLayout(pOutBox);
    for (int i = 0; i < snap.vecOutputs.size(); ++i) {
        auto* pBtn = new QPushButton(QString::number(i), pOutBox);
        pBtn->setCheckable(true);
        // 开着的输出与亮着的输入灯同一种绿（信号本身的含义，不跟主题）；默认的「按下」样子在现场一眼分不出开关
        // 20261028 ZJH P3-e：开 = OK 填充 + 彩底白字，关 = 普通按钮的凸起底 + 次要字（原写死 GitHub 绿）；跟主题。
        // 关的那条只在可用时生效：控件自己的样式表压过全局的，不限定 enabled 会把禁用字色也盖掉
        bindThemedStyle(pBtn, [](const ThemeTokens& t) {
            return QStringLiteral("QPushButton:checked { background: %1; color: %2; } QPushButton:!checked:enabled { color: %3; }")
                .arg(t.colorOk.name(), t.colorOnAccent.name(), t.colorTextDim.name());   // 20261028 ZJH %1 开的底（OK 填充）、%2 开的字（彩底白）、%3 关的字（次要色）
        });
        pBtn->setEnabled(bCanEdit);
        pOutGrid->addWidget(pBtn, i / 8, i % 8);
        connect(pBtn, &QPushButton::clicked, this, [this, strDev, i](bool bOn) { onIoOutputClicked(strDev, i, bOn); });
        m_vecOutBtns << pBtn;
    }
    pLay->addWidget(pOutBox);
    if (!snap.vecLights.isEmpty()) {
        auto* pLightBox = new QGroupBox(tr("光源（%1 路；亮度 0–1000）").arg(snap.vecLights.size()), m_pIoInner);
        auto* pLightGrid = new QGridLayout(pLightBox);
        for (int c = 0; c < snap.vecLights.size(); ++c) {
            pLightGrid->addWidget(new QLabel(tr("通道 %1").arg(c), pLightBox), c, 0);
            auto* pSpin = new QSpinBox(pLightBox);
            pSpin->setRange(0, 1000);
            pSpin->setValue(snap.vecLights[c]);
            pSpin->setEnabled(bCanEdit);
            pLightGrid->addWidget(pSpin, c, 1);
            auto* pBtnSet = new QPushButton(tr("设"), pLightBox);
            pBtnSet->setEnabled(bCanEdit);
            pLightGrid->addWidget(pBtnSet, c, 2);
            connect(pBtnSet, &QPushButton::clicked, this, [this, strDev, c, pSpin] { onIoLightSet(strDev, c, pSpin->value()); });
            m_vecLightSpins << pSpin;
        }
        pLightGrid->setColumnStretch(3, 1);
        pLay->addWidget(pLightBox);
    }
    pLay->addStretch(1);
    m_pIoPanel->layout()->addWidget(m_pIoInner);
    m_strIoShown = strDev;
    applyIoSnapshot(snap);
    setStatus(m_pLblIo, bCanEdit ? QString() : tr("只读：开关输出、调光源要「设备设置」权限"), false);   // 换了设备：上一台的操作反馈不留
}

void DeviceWindow::applyIoSnapshot(const IoSnapshot& snap) {
    for (int i = 0; i < m_vecInLamps.size() && i < snap.vecInputs.size(); ++i) paintLamp(m_vecInLamps[i], snap.vecInputs[i]);
    for (int i = 0; i < m_vecOutBtns.size() && i < snap.vecOutputs.size(); ++i) m_vecOutBtns[i]->setChecked(snap.vecOutputs[i]);   // setChecked 不发 clicked
    if (m_pLblIoState) {
        setStatus(m_pLblIoState, snap.bConnected ? tr("%1 · %2 · 已连接").arg(m_strIoShown, snap.strBrand)
                                                 : tr("%1 · %2 · 断开了").arg(m_strIoShown, snap.strBrand), !snap.bConnected);
    }
}

void DeviceWindow::pollIo() {
    refreshIo(false);   // 20261029 ZJH 审核 A7-4：定时器那条路——不在右栏控件的信号里，可以当场重建
}

void DeviceWindow::refreshIo(bool bDeferRebuild) {
    if (!isVisible() || m_pTabs->currentWidget() != m_pIoPage) return;
    const QString strDev = currentIoDevice();
    if (strDev.isEmpty()) return;
    // 20261029 ZJH 审核 A7-4：要重建右栏时，从输出按钮的槽里来的推迟一拍——onIoSelected 当场 delete 右栏，被点的按钮就在里面、还在自己的 clicked 里
    const auto fnRebuild = [this, bDeferRebuild] {   // 20261029 ZJH 重建右栏（按来路决定当场还是推迟一拍）
        if (bDeferRebuild) QTimer::singleShot(0, this, [this] { onIoSelected(); });   // 20261029 ZJH 按钮的槽：等这一拍处理完再重建
        else onIoSelected();                                                          // 20261029 ZJH 定时器：当场重建
    };
    if (strDev != m_strIoShown) { fnRebuild(); return; }   // 先前没装配、现在可能有了（20261029 ZJH 经 fnRebuild）
    IoSnapshot snap;
    QString strErr;
    if (!m_hooks.fnIoSnapshot || !m_hooks.fnIoSnapshot(strDev, &snap, &strErr)) { fnRebuild(); return; }   // 设备没了（重建 / 换型）：收起右栏并说明（20261029 ZJH 经 fnRebuild）
    if (snap.vecInputs.size() != m_vecInLamps.size() || snap.vecOutputs.size() != m_vecOutBtns.size() || snap.vecLights.size() != m_vecLightSpins.size()) {
        fnRebuild();   // 路数变了（重建后换了设备）：按新的路数重建（20261029 ZJH 经 fnRebuild）
        return;
    }
    applyIoSnapshot(snap);
}

void DeviceWindow::onIoOutputClicked(const QString& strDevice, int nLine, bool bOn) {
    if (!canEdit()) {
        setStatus(m_pLblIo, tr("需要「设备设置」权限"), true);
    } else {
        QString strErr;
        if (!m_hooks.fnIoWrite || !m_hooks.fnIoWrite(strDevice, nLine, bOn, &strErr)) {
            setStatus(m_pLblIo, tr("输出 %1 没写进：%2").arg(nLine).arg(strErr.isEmpty() ? tr("没接 IO 钩子") : strErr), true);
            refreshIo(true);   // 以设备回读为准：写不进时按钮弹回去（20261029 ZJH 审核 A7-4：在按钮自己的 clicked 里，要重建就推迟一拍）
            return;
        }
        // 20260930 ZJH P6f：两句写全（不拼「已」+「开 / 关」）——英文里开关词的位置与中文不同
        setStatus(m_pLblIo, (bOn ? tr("输出 %1 已开") : tr("输出 %1 已关")).arg(nLine), false);
    }
    refreshIo(true);   // 20261029 ZJH 审核 A7-4：同上，从按钮的槽里来
}

void DeviceWindow::onIoLightSet(const QString& strDevice, int nChannel, int nLevel) {
    if (!canEdit()) { setStatus(m_pLblIo, tr("需要「设备设置」权限"), true); return; }
    QString strErr;
    if (!m_hooks.fnIoLight || !m_hooks.fnIoLight(strDevice, nChannel, nLevel, &strErr)) {
        setStatus(m_pLblIo, tr("光源通道 %1 没设上：%2").arg(nChannel).arg(strErr.isEmpty() ? tr("没接 IO 钩子") : strErr), true);
        return;
    }
    setStatus(m_pLblIo, tr("光源通道 %1 设为 %2").arg(nChannel).arg(nLevel), false);
}

// ======================= 20261014 ZJH Q11b-T5 运动页 =======================
// 20261014 ZJH Q11b 评审后：点动异步（界面不阻塞、途中照样能按停止，A-S1 / B-S1）；停止锁住这台设备、「解除停止」才放开（A-S2）；
// 各轴一行带自己的状态（A-M3）；轴名只在建右栏时取（A-M4）
namespace {
// 20261014 ZJH 状态位说成一句：就绪 / 没就绪、到位、运动中、故障（码 N）
QString motionFlagsText(unsigned int nFlags, int nFaultCode) {
    QStringList lst;   // 20261014 ZJH 各项
    lst << ((nFlags & QUARTZ_MOTION_ST_READY) ? QCoreApplication::translate("quartz::ui::DeviceWindow", "就绪") : QCoreApplication::translate("quartz::ui::DeviceWindow", "没就绪"));
    if (nFlags & QUARTZ_MOTION_ST_INPOS) lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "到位");       // 20261014 ZJH 到位
    if (nFlags & QUARTZ_MOTION_ST_MOVING) lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "运动中");    // 20261014 ZJH 在走
    if (nFlags & QUARTZ_MOTION_ST_FAULT) lst << QCoreApplication::translate("quartz::ui::DeviceWindow", "故障（码 %1）").arg(nFaultCode);   // 20261014 ZJH 故障
    return lst.join(QCoreApplication::translate("quartz::ui::DeviceWindow", "、"));   // 20261014 ZJH 交回
}
}   // namespace

QWidget* DeviceWindow::buildMotionPage() {
    auto* pPage = new QWidget(this);                             // 20261014 ZJH 页
    auto* pLay = new QHBoxLayout(pPage);                         // 20261014 ZJH 左列表、右详情
    auto* pLeft = new QVBoxLayout();                             // 20261014 ZJH 左列
    // 20261014 ZJH 评审 A-I5 / B-M6：页面说明照实写（停止会锁住设备；品牌是运动插件报的品牌名）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这段说明收进字段名「方案里的运动设备」后面的 ⓘ（原来是列表下面一段常驻说明，原字原样）
    pLeft->addWidget(withInfoTip(new QLabel(tr("方案里的运动设备"), pPage),
                                 tr("运动设备在方案的 motion 段里配（品牌 = 运动插件报的品牌名、设备 = 插件里的设备名）。这里看各轴位置与状态、点动、停止、复位故障。"
                                    "点动经用到这根轴的装配工位的触发中枢借用：工位在跑动作时不能点动。「停止」会锁住这台设备——装配工位、精度体检、点动都不能再动它，"
                                    "按「解除停止」才放开。点动、停止、解除、复位都记审计。"), pPage));
    m_pListMotion = new QListWidget(pPage);                      // 20261014 ZJH 设备列表
    pLeft->addWidget(m_pListMotion, 1);
    pLay->addLayout(pLeft, 1);
    auto* pRight = new QVBoxLayout();                            // 20261014 ZJH 右栏
    m_pMotionPanel = new QWidget(pPage);                         // 20261014 ZJH 右栏容器
    auto* pPanelLay = new QVBoxLayout(m_pMotionPanel);
    pPanelLay->setContentsMargins(0, 0, 0, 0);
    pRight->addWidget(m_pMotionPanel, 1);
    m_pLblMotion = new QLabel(pPage);                            // 20261014 ZJH 页脚
    m_pLblMotion->setWordWrap(true);
    pRight->addWidget(m_pLblMotion);
    pLay->addLayout(pRight, 3);
    connect(m_pListMotion, &QListWidget::currentRowChanged, this, [this] { onMotionSelected(); });   // 20261014 ZJH 换设备重建右栏
    return pPage;   // 20261014 ZJH 交回
}

void DeviceWindow::refreshMotionList() {
    const QString strKeep = currentMotionDevice();   // 20261014 ZJH 选回原来那台
    {
        QSignalBlocker block(m_pListMotion);         // 20261014 ZJH 重填期间不触发「换了设备」
        m_pListMotion->clear();
        const QJsonObject devices = m_solution.motion.value(QStringLiteral("devices")).toObject();   // 20261014 ZJH 方案里的运动设备
        int nRow = 0;                                 // 20261014 ZJH 选中哪行
        for (const QString& strName : m_solution.motionDeviceNames()) {   // 20261014 ZJH 逐台
            const QString strBrand = devices.value(strName).toObject().value(QStringLiteral("brand")).toString();   // 20261014 ZJH 品牌
            auto* pItem = new QListWidgetItem(QStringLiteral("%1 · %2").arg(strName, strBrand.isEmpty() ? tr("？") : strBrand), m_pListMotion);
            pItem->setData(Qt::UserRole, strName);    // 20261014 ZJH 设备名
            if (strName == strKeep) nRow = m_pListMotion->count() - 1;   // 20261014 ZJH 原来那台
        }
        if (m_pListMotion->count() > 0) m_pListMotion->setCurrentRow(nRow);   // 20261014 ZJH 选上
    }
    onMotionSelected();   // 20261014 ZJH 按选中的重建右栏
}

QString DeviceWindow::currentMotionDevice() const {
    const QListWidgetItem* pItem = m_pListMotion ? m_pListMotion->currentItem() : nullptr;   // 20261014 ZJH 选中的那项
    return pItem ? pItem->data(Qt::UserRole).toString() : QString();   // 20261014 ZJH 设备名（没选 = 空）
}

void DeviceWindow::onMotionSelected() {
    // 20261014 ZJH 右栏整块重建：轴数随设备变。直接删旧内容——这里不在右栏控件自己的信号里（按钮的槽要重建时推迟一拍，见 refreshMotion）
    delete m_pMotionInner;
    m_pMotionInner = nullptr;
    m_pLblMotionState = nullptr;   // 20261014 ZJH 跟着右栏内容一起没了
    m_pMotionStep = nullptr;
    m_pBtnMotionHalt = nullptr;
    m_pBtnMotionRelease = nullptr;
    m_pBtnMotionReset = nullptr;
    m_vecMotionNames.clear();
    m_vecMotionPos.clear();
    m_vecMotionAxisState.clear();
    m_vecMotionJog.clear();
    m_strMotionShown.clear();
    m_bMotionHeldShown = false;
    m_bMotionCanReset = false;
    const QString strDev = currentMotionDevice();   // 20261014 ZJH 选中的设备
    // 20261014 ZJH 没选：方案里没有就说怎么配
    if (strDev.isEmpty()) {
        setStatus(m_pLblMotion, m_pListMotion->count() == 0 ? tr("方案里没有运动设备（在方案的 motion.devices 里配）") : QString(), false);
        return;
    }
    MotionSnapshot snap;   // 20261014 ZJH 设备此刻的样子（连轴名）
    QString strErr;
    // 20261014 ZJH 读不到（没装配 / 没接钩子）：说清楚、不建右栏
    if (!m_hooks.fnMotionSnapshot || !m_hooks.fnMotionSnapshot(strDev, true, &snap, &strErr)) {
        setStatus(m_pLblMotion, tr("%1 读不到：%2").arg(strDev, strErr.isEmpty() ? tr("没接运动钩子") : strErr), true);
        return;
    }
    const bool bCanEdit = canEdit();   // 20261014 ZJH 点动、复位、解除停止要「设备设置」权限
    m_pMotionInner = new QWidget(m_pMotionPanel);
    auto* pLay = new QVBoxLayout(m_pMotionInner);
    m_pLblMotionState = new QLabel(m_pMotionInner);   // 20261014 ZJH 状态行
    m_pLblMotionState->setWordWrap(true);
    pLay->addWidget(m_pLblMotionState);
    auto* pTop = new QHBoxLayout();                   // 20261014 ZJH 步长、停止、解除停止、复位
    pTop->addWidget(new QLabel(tr("点动步长"), m_pMotionInner));
    m_pMotionStep = new QDoubleSpinBox(m_pMotionInner);
    m_pMotionStep->setRange(0.001, 100.0);            // 20261014 ZJH mm 或度
    m_pMotionStep->setDecimals(3);
    m_pMotionStep->setValue(0.1);                     // 20261014 ZJH 缺省一小步
    m_pMotionStep->setToolTip(tr("每按一次 − / + 走多少（直线轴 mm、旋转轴度）"));
    pTop->addWidget(m_pMotionStep);
    m_pBtnMotionHalt = new QPushButton(tr("停止"), m_pMotionInner);   // 20261014 ZJH 总能按
    setButtonTone(m_pBtnMotionHalt, ButtonTone::Stop);   // 20261028 ZJH P3-e（审核 V9）：运动停止——NG 红实心白字（同顶栏产线「停止」），一眼找得到
    m_pBtnMotionHalt->setToolTip(tr("中止这台设备全部轴并锁住它（装配工位、精度体检、点动都不能再动，按「解除停止」才放开）"));
    connect(m_pBtnMotionHalt, &QPushButton::clicked, this, [this, strDev] { onMotionHalt(strDev); });
    pTop->addWidget(m_pBtnMotionHalt);
    m_pBtnMotionRelease = new QPushButton(tr("解除停止"), m_pMotionInner);   // 20261014 ZJH 评审 A-S2
    m_pBtnMotionRelease->setToolTip(tr("放开「停止」的锁，这台设备又能动了（要「设备设置」权限）"));
    connect(m_pBtnMotionRelease, &QPushButton::clicked, this, [this, strDev] { onMotionRelease(strDev); });
    pTop->addWidget(m_pBtnMotionRelease);
    m_pBtnMotionReset = new QPushButton(tr("复位故障"), m_pMotionInner);
    m_pBtnMotionReset->setToolTip(snap.bCanReset ? tr("复位这台设备报故障的轴") : tr("这个运动插件不支持复位故障（在控制器自己的软件里复位）"));
    connect(m_pBtnMotionReset, &QPushButton::clicked, this, [this, strDev] { onMotionReset(strDev); });
    pTop->addWidget(m_pBtnMotionReset);
    pTop->addStretch(1);
    pLay->addLayout(pTop);
    auto* pAxisBox = new QGroupBox(tr("各轴（%1 根）").arg(snap.nAxisCount), m_pMotionInner);   // 20261014 ZJH 一根轴一行
    auto* pGrid = new QGridLayout(pAxisBox);
    // 20261014 ZJH 逐根：轴号、轴名、位置、状态、− / +
    for (int k = 0; k < snap.nAxisCount; ++k) {
        pGrid->addWidget(new QLabel(tr("轴 %1").arg(k), pAxisBox), k, 0);   // 20261014 ZJH 轴号
        auto* pName = new QLabel(snap.lstAxisNames.value(k), pAxisBox);     // 20261014 ZJH 轴名（插件不给 = 空）
        pGrid->addWidget(pName, k, 1);
        auto* pPos = new QLabel(pAxisBox);                                   // 20261014 ZJH 位置（回读时填）
        pPos->setMinimumWidth(110);
        pPos->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        pGrid->addWidget(pPos, k, 2);
        auto* pState = new QLabel(pAxisBox);                                 // 20261014 ZJH 评审 A-M3 这根轴的状态（回读时填）
        pGrid->addWidget(pState, k, 3);
        // 20261014 ZJH − / + 两颗（能不能按由 updateMotionButtons 定）
        for (const int nSign : {-1, 1}) {
            auto* pBtn = new QPushButton(pAxisBox);                                                            // 20261028 ZJH P3-b：只有图标（原 − / + 字）
            pBtn->setIcon(themedIcon(QString::fromLatin1(nSign < 0 ? icons::kRemove : icons::kAdd)));         // 20261028 ZJH P3-b：减号 / 加号图标
            pBtn->setIconSize(QSize(16, 16));                                                                  // 20261028 ZJH 16 逻辑像素
            pBtn->setToolTip(nSign < 0 ? tr("轴 %1 往负向按步长点动").arg(k) : tr("轴 %1 往正向按步长点动").arg(k));   // 20261028 ZJH 只有图标：悬停说清方向
            pBtn->setAccessibleName(pBtn->toolTip());                                                          // 20261028 ZJH 读屏说的与悬停同一句
            connect(pBtn, &QPushButton::clicked, this, [this, strDev, k, nSign] { onMotionJog(strDev, k, nSign); });
            pGrid->addWidget(pBtn, k, nSign < 0 ? 4 : 5);
            m_vecMotionJog << pBtn;
        }
        m_vecMotionNames << pName;
        m_vecMotionPos << pPos;
        m_vecMotionAxisState << pState;
    }
    pGrid->setColumnStretch(6, 1);
    pLay->addWidget(pAxisBox);
    pLay->addStretch(1);
    m_pMotionPanel->layout()->addWidget(m_pMotionInner);
    m_strMotionShown = strDev;               // 20261014 ZJH 右栏按这台建的
    m_bMotionCanReset = snap.bCanReset;      // 20261014 ZJH 插件能不能复位
    if (m_hooks.fnMotionJogState) m_nJogSeqSeen = m_hooks.fnMotionJogState().nSeq;   // 20261014 ZJH 换了设备：之前那笔点动的结论不另报
    applyMotionSnapshot(snap);
    // 20261014 ZJH 换了设备：上一台的反馈不留；只读时说清楚
    setStatus(m_pLblMotion, bCanEdit ? QString() : tr("只读：点动、复位故障、解除停止要「设备设置」权限"), false);
}

void DeviceWindow::applyMotionSnapshot(const MotionSnapshot& snap) {
    // 20261014 ZJH 各轴位置与状态
    for (int k = 0; k < m_vecMotionPos.size(); ++k) {
        const double d = snap.vecPos.value(k, std::numeric_limits<double>::quiet_NaN());   // 20261014 ZJH 这根轴的位置
        m_vecMotionPos[k]->setText(std::isfinite(d) ? QString::number(d, 'f', 4) : tr("读不出"));
        const unsigned int nFlags = snap.vecAxisFlags.value(k, 0u);   // 20261014 ZJH 这根轴的状态位
        // 20261014 ZJH 读不出（有原因、这根轴没读到状态）就说读不出，不当「没就绪」
        if (k < m_vecMotionAxisState.size()) {
            m_vecMotionAxisState[k]->setText((!snap.strReadErr.isEmpty() && nFlags == 0u) ? tr("读不出") : motionFlagsText(nFlags, snap.vecAxisFault.value(k)));
        }
    }
    // 20261014 ZJH 状态行：名 · 品牌 · 连接 · 状态位（读不出时说原因，不当「没就绪」）· 锁没锁
    if (m_pLblMotionState) {
        const QString strLink = snap.bConnected ? tr("已连接") : tr("断开了");
        const QString strFlags = snap.strReadErr.isEmpty() ? motionFlagsText(snap.nFlags, snap.nFaultCode) : tr("读不出：%1").arg(snap.strReadErr);
        QString strLine = QStringLiteral("%1 · %2 · %3 · %4").arg(m_strMotionShown, snap.strBrand, strLink, strFlags);
        if (snap.bHeld) strLine += tr(" · 已被「停止」锁住（按「解除停止」才能再动）");   // 20261014 ZJH 评审 A-S2
        setStatus(m_pLblMotionState, strLine,
                  !snap.bConnected || snap.bHeld || !snap.strReadErr.isEmpty() || (snap.nFlags & QUARTZ_MOTION_ST_FAULT) != 0u);
    }
    m_bMotionHeldShown = snap.bHeld;   // 20261014 ZJH 按钮据此灰
    updateMotionButtons();
}

void DeviceWindow::updateMotionButtons() {
    const bool bCanEdit = canEdit();   // 20261014 ZJH 当前用户能不能改设备
    bool bJogBusy = false;             // 20261014 ZJH 有一笔点动在走
    if (m_hooks.fnMotionJogState) bJogBusy = m_hooks.fnMotionJogState().bActive;
    // 20261014 ZJH 点动：要权限、没锁着、没有一笔在走（一次只一笔）
    for (QPushButton* pBtn : m_vecMotionJog) pBtn->setEnabled(bCanEdit && !m_bMotionHeldShown && !bJogBusy);
    if (m_pBtnMotionRelease) m_pBtnMotionRelease->setEnabled(bCanEdit && m_bMotionHeldShown);   // 20261014 ZJH 解除：要权限、锁着才有用
    if (m_pBtnMotionReset) m_pBtnMotionReset->setEnabled(bCanEdit && m_bMotionCanReset);        // 20261014 ZJH 复位：要权限、插件要支持
    if (m_pBtnMotionHalt) m_pBtnMotionHalt->setEnabled(true);                                   // 20261014 ZJH 停止总能按
}

void DeviceWindow::absorbJogResult() {
    if (!m_hooks.fnMotionJogState) return;   // 20261014 ZJH 没接钩子
    const MotionJogState js = m_hooks.fnMotionJogState();   // 20261014 ZJH 进度
    // 20261014 ZJH 新收尾了一笔：报结论
    if (js.nSeq != m_nJogSeqSeen) {
        m_nJogSeqSeen = js.nSeq;
        setStatus(m_pLblMotion, js.strLast, !js.bLastOk);
    }
}

void DeviceWindow::pollMotion() {
    refreshMotion(false);   // 20261014 ZJH 定时器那条路：不在右栏的信号里，可以当场重建
}

void DeviceWindow::refreshMotion(bool bDeferRebuild) {
    // 20261014 ZJH 评审 A-S1：点动的结论（不论眼下看的是哪台）——收尾了新的一笔就报到页脚；有一笔在走时读快些
    absorbJogResult();   // 20261014 ZJH 新收尾的一笔报到页脚
    if (m_hooks.fnMotionJogState) {
        const int nWantMs = m_hooks.fnMotionJogState().bActive ? 50 : 300;   // 20261014 ZJH 回读间隔（有一笔在走时读快些）
        if (m_pMotionTimer && m_pMotionTimer->interval() != nWantMs) m_pMotionTimer->setInterval(nWantMs);
    }
    if (!isVisible() || m_pTabs->currentWidget() != m_pMotionPage) return;   // 20261014 ZJH 看不见不回读
    const QString strDev = currentMotionDevice();
    if (strDev.isEmpty()) return;   // 20261014 ZJH 没选
    MotionSnapshot snap;
    QString strErr;
    // 20261014 ZJH 右栏还是按这台建的、读得到、轴数没变：原地刷（不取轴名）
    const bool bSame = strDev == m_strMotionShown && m_hooks.fnMotionSnapshot && m_hooks.fnMotionSnapshot(strDev, false, &snap, &strErr)
                       && snap.nAxisCount == m_vecMotionPos.size();
    if (bSame) {
        applyMotionSnapshot(snap);
        return;
    }
    // 20261014 ZJH 先前没装配现在有了、设备没了、轴数变了：重建右栏（收起并说明 / 按新的轴数建）。从右栏按钮来的推迟一拍
    if (bDeferRebuild) QTimer::singleShot(0, this, [this] { onMotionSelected(); });
    else onMotionSelected();
}

void DeviceWindow::onMotionJog(const QString& strDevice, int nAxis, int nSign) {
    absorbJogResult();   // 20261014 ZJH 上一笔的结论先收（下面写这一笔的）
    if (!canEdit()) { setStatus(m_pLblMotion, tr("需要「设备设置」权限"), true); return; }   // 20261014 ZJH 点动要权限
    const double dStep = (m_pMotionStep ? m_pMotionStep->value() : 0.1) * (nSign < 0 ? -1.0 : 1.0);   // 20261014 ZJH 带正负的步长
    QString strErr;
    // 20261014 ZJH 起一笔（评审 A-S1：起了就返回，结论由回读报到页脚）
    if (!m_hooks.fnMotionJog || !m_hooks.fnMotionJog(strDevice, nAxis, dStep, &strErr)) {
        setStatus(m_pLblMotion, tr("轴 %1 没点动：%2").arg(QString::number(nAxis), strErr.isEmpty() ? tr("没接运动钩子") : strErr), true);
    } else {
        setStatus(m_pLblMotion, tr("轴 %1 点动中（步长 %2）…").arg(QString::number(nAxis), QString::number(dStep)), false);
    }
    refreshMotion(true);   // 20261014 ZJH 点动钮跟着灰（有一笔在走）、回读
}

void DeviceWindow::onMotionHalt(const QString& strDevice) {
    absorbJogResult();   // 20261014 ZJH 已收尾那一笔的结论先收（下面写停止的）
    QString strErr;   // 20261014 ZJH 页面上不另查权限（裁定 Q11b-R7）
    const bool bHooked = static_cast<bool>(m_hooks.fnMotionHalt);   // 20261014 ZJH 接了停止钩子（接了就一定先锁住）
    // 20261014 ZJH 停不住：说清楚（接了钩子的话设备已锁住）
    if (!bHooked || !m_hooks.fnMotionHalt(strDevice, &strErr)) {
        setStatus(m_pLblMotion, bHooked ? tr("没停住：%1（这台设备已锁住，按「解除停止」才能再动）").arg(strErr) : tr("没停住：没接运动钩子"), true);
    } else {
        setStatus(m_pLblMotion, tr("%1 全部轴已中止并锁住：按「解除停止」才能再动").arg(strDevice), false);
    }
    if (m_hooks.fnMotionJogState) m_nJogSeqSeen = m_hooks.fnMotionJogState().nSeq;   // 20261014 ZJH 停止顺带收掉的点动不另报
    refreshMotion(true);
}

void DeviceWindow::onMotionRelease(const QString& strDevice) {
    absorbJogResult();   // 20261014 ZJH 已收尾那一笔的结论先收（下面写解除的）
    if (!canEdit()) { setStatus(m_pLblMotion, tr("需要「设备设置」权限"), true); return; }   // 20261014 ZJH 解除要权限
    QString strErr;
    // 20261014 ZJH 解除停止
    if (!m_hooks.fnMotionRelease || !m_hooks.fnMotionRelease(strDevice, &strErr)) {
        setStatus(m_pLblMotion, tr("没解除：%1").arg(strErr.isEmpty() ? tr("没接运动钩子") : strErr), true);
    } else {
        setStatus(m_pLblMotion, tr("%1 已解除停止").arg(strDevice), false);
    }
    refreshMotion(true);
}

void DeviceWindow::onMotionReset(const QString& strDevice) {
    absorbJogResult();   // 20261014 ZJH 已收尾那一笔的结论先收（下面写复位的）
    if (!canEdit()) { setStatus(m_pLblMotion, tr("需要「设备设置」权限"), true); return; }   // 20261014 ZJH 复位要权限
    QString strErr;
    // 20261014 ZJH 复位报故障的轴
    if (!m_hooks.fnMotionReset || !m_hooks.fnMotionReset(strDevice, &strErr)) {
        setStatus(m_pLblMotion, tr("没复位：%1").arg(strErr.isEmpty() ? tr("没接运动钩子") : strErr), true);
    } else {
        setStatus(m_pLblMotion, tr("%1 已复位故障").arg(strDevice), false);
    }
    refreshMotion(true);
}

bool DeviceWindow::showMotionPageForTest() {
    if (!m_pMotionPage) return false;
    m_pTabs->setCurrentWidget(m_pMotionPage);   // 20261014 ZJH 与点页签同一条路（currentChanged 里重建右栏、起回读）
    return m_pTabs->currentWidget() == m_pMotionPage;
}

QStringList DeviceWindow::motionDeviceItemsForTest() const {
    QStringList lst;   // 20261014 ZJH 左列的设备名
    for (int i = 0; m_pListMotion && i < m_pListMotion->count(); ++i) lst << m_pListMotion->item(i)->data(Qt::UserRole).toString();
    return lst;
}

QStringList DeviceWindow::motionAxisRowsForTest() const {
    QStringList lst;   // 20261014 ZJH 「轴号|轴名|位置」
    for (int k = 0; k < m_vecMotionPos.size(); ++k) lst << QStringLiteral("%1|%2|%3").arg(QString::number(k), m_vecMotionNames.at(k)->text(), m_vecMotionPos.at(k)->text());
    return lst;
}

QStringList DeviceWindow::motionAxisStatesForTest() const {
    QStringList lst;   // 20261014 ZJH 各轴状态格
    for (const QLabel* pLbl : m_vecMotionAxisState) lst << pLbl->text();
    return lst;
}

QString DeviceWindow::motionStateText() const { return m_pLblMotionState ? m_pLblMotionState->text() : QString(); }   // 20261014 ZJH 状态行
QString DeviceWindow::motionStatusText() const { return m_pLblMotion ? m_pLblMotion->text() : QString(); }            // 20261014 ZJH 页脚

bool DeviceWindow::selectMotionDeviceForTest(const QString& strDevice) {
    // 20261014 ZJH 找到那一项就选上（与用户点同一条路：currentRowChanged 重建右栏）
    for (int i = 0; m_pListMotion && i < m_pListMotion->count(); ++i) {
        if (m_pListMotion->item(i)->data(Qt::UserRole).toString() != strDevice) continue;
        m_pListMotion->setCurrentRow(i);
        return true;
    }
    return false;   // 20261014 ZJH 没有这一项
}

bool DeviceWindow::motionJogActiveForTest() const {
    return m_hooks.fnMotionJogState && m_hooks.fnMotionJogState().bActive;   // 20261014 ZJH 有没有一笔在走
}

bool DeviceWindow::jogMotionForTest(int nAxis, int nSign, double dStep) {
    const int nIdx = 2 * nAxis + (nSign < 0 ? 0 : 1);   // 20261014 ZJH 这颗按钮
    if (!m_pMotionStep || nAxis < 0 || nIdx >= m_vecMotionJog.size() || !m_vecMotionJog.at(nIdx)->isEnabled()) return false;   // 20261014 ZJH 灰着点不了
    m_pMotionStep->setValue(dStep);   // 20261014 ZJH 设步长
    m_vecMotionJog.at(nIdx)->click();  // 20261014 ZJH 与用户点同一条路
    return true;
}

bool DeviceWindow::haltMotionForTest() {
    if (!m_pBtnMotionHalt || !m_pBtnMotionHalt->isEnabled()) return false;   // 20261014 ZJH 没有 / 灰着
    m_pBtnMotionHalt->click();   // 20261014 ZJH 与用户点同一条路
    return true;
}

bool DeviceWindow::releaseMotionForTest() {
    if (!m_pBtnMotionRelease || !m_pBtnMotionRelease->isEnabled()) return false;   // 20261014 ZJH 灰着点不了
    m_pBtnMotionRelease->click();
    return true;
}

bool DeviceWindow::resetMotionForTest() {
    if (!m_pBtnMotionReset || !m_pBtnMotionReset->isEnabled()) return false;   // 20261014 ZJH 灰着点不了
    m_pBtnMotionReset->click();
    return true;
}

// 20261029 ZJH 审核 A7-4 IO 页的用例口子
bool DeviceWindow::showIoPageForTest() {
    if (!m_pIoPage) return false;               // 20261029 ZJH 没有这一页
    m_pTabs->setCurrentWidget(m_pIoPage);       // 20261029 ZJH 与点页签同一条路（currentChanged 里重建右栏、起回读）
    return m_pTabs->currentWidget() == m_pIoPage;   // 20261029 ZJH 切过去了没有
}

int DeviceWindow::ioOutputCountForTest() const { return static_cast<int>(m_vecOutBtns.size()); }   // 20261029 ZJH 右栏输出按钮个数

bool DeviceWindow::clickIoOutputForTest(int nLine) {
    if (nLine < 0 || nLine >= m_vecOutBtns.size() || !m_vecOutBtns.at(nLine)->isEnabled()) return false;   // 20261029 ZJH 没有这一路 / 灰着点不了
    QPointer<QPushButton> pBtn = m_vecOutBtns.at(nLine);   // 20261029 ZJH 守卫：点下去之后它可能被删（正是要测的那一条）
    pBtn->click();                                         // 20261029 ZJH 与用户点同一条路
    return true;                                           // 20261029 ZJH 点了（之后不再碰 pBtn）
}

QString DeviceWindow::ioStatusText() const { return m_pLblIo ? m_pLblIo->text() : QString(); }   // 20261029 ZJH IO 页页脚

// ======================= 20261014 ZJH Q10c-T4 采集序列页 =======================
QWidget* DeviceWindow::buildAcqPage() {
    auto* pPage = new QWidget(this);                         // 20261014 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);                     // 20261014 ZJH 竖排：说明、表、按钮行、页脚
    // 20261028 ZJH P3-h：原来页顶这段说明挪到页签「采集序列」上的 ⓘ（构造函数里 addTabInfoTip）
    m_pAcqTable = new QTableWidget(0, 4, pPage);             // 20261014 ZJH 名字 / 通道 / 图像 / 状态
    m_pAcqTable->setHorizontalHeaderLabels({tr("名字"), tr("通道"), tr("图像"), tr("状态")});
    m_pAcqTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20261014 ZJH 只读
    m_pAcqTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pAcqTable->verticalHeader()->setVisible(false);
    m_pAcqTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261014 ZJH 填完量一次（逐项自动列宽是 O(n²)）
    m_pAcqTable->horizontalHeader()->setStretchLastSection(true);
    pLay->addWidget(m_pAcqTable, 1);
    auto* pBtnRow = new QHBoxLayout();                       // 20261014 ZJH 按钮行
    m_pBtnAcqImport = new QPushButton(tr("导入 .seq 文件…"), pPage);
    m_pBtnAcqImport->setToolTip(tr("名字取文件名；方案里已有同名的会问是否覆盖。导入后照常校验，被装配工位引用着的序列导入后重装生效"));
    connect(m_pBtnAcqImport, &QPushButton::clicked, this, &DeviceWindow::onImportAcq);
    pBtnRow->addWidget(m_pBtnAcqImport);
    pBtnRow->addStretch(1);
    pLay->addLayout(pBtnRow);
    // 20261014 ZJH Q10c 评审 B-I5：相机参数集只读列出——同序列，参数集写在方案文件里（cameras.<相机>.paramSets），这里只看
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：表上方只留短标题「相机参数集」，括号里的说明连同原句收进它后面的 ⓘ（原字原样）
    pLay->addWidget(withInfoTip(new QLabel(tr("相机参数集"), pPage),
                                tr("相机参数集（序列通道的 AlternativeParameterSet 引用它；写在方案的 cameras.<相机>.paramSets 里，这里只看）"), pPage));   // 20261014 ZJH 说明在表上方
    m_pParamSetTable = new QTableWidget(0, 3, pPage);        // 20261014 ZJH 相机 / 参数集 / 参数
    m_pParamSetTable->setHorizontalHeaderLabels({tr("相机"), tr("参数集"), tr("参数")});   // 20261014 ZJH 三列表头
    m_pParamSetTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20261014 ZJH 只读
    m_pParamSetTable->verticalHeader()->setVisible(false);   // 20261014 ZJH 不要行号
    m_pParamSetTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261014 ZJH 不用自动列宽（逐项 setItem 时每次重量整列）；填完量一次
    m_pParamSetTable->horizontalHeader()->setStretchLastSection(true);   // 20261014 ZJH 参数列吃掉余宽
    m_pParamSetTable->setMaximumHeight(160);                 // 20261014 ZJH 参数集一般不多：不挤占序列表
    pLay->addWidget(m_pParamSetTable);   // 20261014 ZJH 序列表下方
    m_pLblAcq = new QLabel(pPage);                           // 20261014 ZJH 页脚
    m_pLblAcq->setWordWrap(true);
    pLay->addWidget(m_pLblAcq);
    return pPage;
}

void DeviceWindow::refreshAcqList() {
    if (!m_pAcqTable) return;                                // 20261014 ZJH 防御
    const QVector<AcqSequenceRow> vecRows = acqSequenceRows(m_solution, ioLightCounts());   // 20261014 ZJH 方案里的序列（评审 B-I4 带光源路数）
    m_pAcqTable->setRowCount(0);                             // 20261014 ZJH 整表重填（序列少，只在打开 / 导入时刷）
    m_pAcqTable->setRowCount(static_cast<int>(vecRows.size()));
    for (int i = 0; i < vecRows.size(); ++i) {               // 20261014 ZJH 逐行
        const AcqSequenceRow& r = vecRows[i];
        const bool bOk = r.lstProblems.isEmpty();            // 20261014 ZJH 可用
        // 20261014 ZJH Q10c-T5：状态列直接带上第一条原因（列宽够，现场一眼看得到；全部问题在悬停里）
        const QString strState = bOk ? tr("可用") : tr("%1 个问题：%2").arg(r.lstProblems.size()).arg(r.lstProblems.first());
        const QString strTip = bOk ? QString() : r.lstProblems.join(QLatin1Char('\n'));   // 20261014 ZJH 悬停看全部问题
        const QStringList lstCells = {r.strName, QString::number(r.nLanes), r.lstImages.join(tr("、")), strState};
        for (int c = 0; c < lstCells.size(); ++c) {
            auto* pItem = new QTableWidgetItem(lstCells.at(c));
            pItem->setToolTip(c == 3 ? strTip : lstCells.at(c));
            if (c == 3 && !bOk) pItem->setForeground(Theme::instance().tokens().colorNgText);   // 20261014 ZJH 有问题标红（同页脚出错色；20261022 ZJH 界面 P1-e：取主题 NG 文字色）
            m_pAcqTable->setItem(i, c, pItem);
        }
    }
    m_pAcqTable->resizeColumnsToContents();                  // 20261014 ZJH 填完量一次
    // 20261014 ZJH Q10c 评审 B-I5：参数集（相机按名字、集按名字；参数写「名=值」）
    if (m_pParamSetTable) {
        QVector<QStringList> vecSetRows;                      // 20261014 ZJH 行
        for (auto it = m_solution.cameras.constBegin(); it != m_solution.cameras.constEnd(); ++it) {   // 20261014 ZJH 逐台相机（按名字）
            const QJsonObject sets = it.value().toObject().value(QStringLiteral("paramSets")).toObject();   // 20261014 ZJH 这台相机的参数集
            for (auto s = sets.constBegin(); s != sets.constEnd(); ++s) {   // 20261014 ZJH 逐个参数集（按集名）
                QStringList lstKv;                            // 20261014 ZJH 名=值
                const QJsonObject kv = s.value().toObject();   // 20261014 ZJH 集里的参数
                for (auto p = kv.constBegin(); p != kv.constEnd(); ++p) lstKv << QStringLiteral("%1=%2").arg(p.key(), p.value().toVariant().toString());   // i18n: skip（参数名=值）
                vecSetRows << QStringList{it.key(), s.key(), lstKv.join(QStringLiteral("  "))};   // 20261014 ZJH 一行：相机、集名、「名=值」
            }
        }
        m_pParamSetTable->setRowCount(0);   // 20261014 ZJH 整表重填（只在打开 / 导入时刷）
        m_pParamSetTable->setRowCount(static_cast<int>(vecSetRows.size()));   // 20261014 ZJH 行数
        for (int r = 0; r < vecSetRows.size(); ++r) {   // 20261014 ZJH 逐行
            for (int c = 0; c < 3; ++c) {   // 20261014 ZJH 逐列
                auto* pItem = new QTableWidgetItem(vecSetRows[r].at(c));   // 20261014 ZJH 单元格（表接管）
                pItem->setToolTip(vecSetRows[r].at(c));      // 20261014 ZJH 参数多时悬停看全
                m_pParamSetTable->setItem(r, c, pItem);   // 20261014 ZJH 放进表
            }
        }
        m_pParamSetTable->resizeColumnsToContents();          // 20261014 ZJH 填完量一次
    }
    m_pBtnAcqImport->setEnabled(canEdit());                  // 20261014 ZJH 改方案要「设备设置」权限
    if (vecRows.isEmpty()) setStatus(m_pLblAcq, tr("方案里还没有采集序列"), false);
}

void DeviceWindow::onImportAcq() {
    if (!canEdit()) {                                        // 20261014 ZJH 评审 B-m6：没权限说一声（同窗口其它写操作的口径）
        setStatus(m_pLblAcq, tr("导入采集序列要「设备设置」权限"), true);   // 20261014 ZJH 页脚说要什么权限
        return;   // 20261014 ZJH 不弹文件框
    }
    const QString strPath = QFileDialog::getOpenFileName(this, tr("导入采集序列"), QString(), tr("采集序列 (*.seq *.json);;全部文件 (*)"));
    if (strPath.isEmpty()) return;                           // 20261014 ZJH 取消
    importAcqFile(strPath, [this](const QString& strQuestion) {   // 20261014 ZJH 重名：问一下（问话里点名正在用它的装配工位）
        return QMessageBox::question(this, tr("覆盖采集序列"), strQuestion) == QMessageBox::Yes;   // 20261014 ZJH 是 = 覆盖
    });
}

// 20261014 ZJH 装配好的 IO 设备的光源路数（见头文件）
QMap<QString, int> DeviceWindow::ioLightCounts() const {
    return m_hooks.fnIoLightCounts ? m_hooks.fnIoLightCounts() : QMap<QString, int>();   // 20261014 ZJH 没接钩子 = 不知道
}

QString DeviceWindow::acqStatusText() const { return m_pLblAcq ? m_pLblAcq->text() : QString(); }   // 20261014 ZJH 页脚的字

QStringList DeviceWindow::acqParamSetRowsForTest() const {
    QStringList lst;                                         // 20261014 ZJH 评审 B-I5：一行拼成「相机|集|参数」
    if (!m_pParamSetTable) return lst;                       // 20261014 ZJH 页还没建
    for (int r = 0; r < m_pParamSetTable->rowCount(); ++r) {   // 20261014 ZJH 逐行
        QStringList lstCells;                                // 20261014 ZJH 三格
        for (int c = 0; c < 3; ++c) lstCells << (m_pParamSetTable->item(r, c) ? m_pParamSetTable->item(r, c)->text() : QString());   // 20261014 ZJH 空格写空
        lst << lstCells.join(QLatin1Char('|'));              // 20261014 ZJH 收下
    }
    return lst;                                              // 20261014 ZJH 交回
}

bool DeviceWindow::importAcqFileForTest(const QString& strPath, bool bConfirmOverwrite) {
    return importAcqFile(strPath, [bConfirmOverwrite](const QString&) { return bConfirmOverwrite; });   // 20261014 ZJH 替人答
}

bool DeviceWindow::importAcqFile(const QString& strPath, const std::function<bool(const QString&)>& fnAskOverwrite) {
    if (!canEdit()) {                                        // 20261014 ZJH 评审 B-m6：用例口子也查权限
        setStatus(m_pLblAcq, tr("导入采集序列要「设备设置」权限"), true);   // 20261014 ZJH 页脚说要什么权限
        return false;   // 20261014 ZJH 不导
    }
    flushPendingForUndo();   // 20261025 ZJH P2-b3 评审 10：防抖中的先写掉、各自成步（覆盖确认框、重装失败框的事件循环里到点会被这一步吞进去）
    QFile f(strPath);                                        // 20261014 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) {
        setStatus(m_pLblAcq, tr("打不开 %1：%2").arg(strPath, f.errorString()), true);
        return false;
    }
    const QByteArray ba = f.readAll();                       // 20261014 ZJH 内容
    const QString strName = acqSequenceNameOfFile(strPath);  // 20261014 ZJH 名字取文件名
    const QStringList lstUsers = acqSequenceUsers(m_solution, strName);   // 20261014 ZJH 评审 B-I3：现有拍照阶段引用着它的装配工位
    const QString strUsers = lstUsers.join(tr("、"));      // 20261014 ZJH 点名用
    // 20261014 ZJH 评审 B-I3b：被引用着 = 导入要重装；装配动作进行中不导（重装会中止正在做的对位 / 拾取）
    if (!lstUsers.isEmpty() && m_hooks.fnAsmBusy) {
        const QString strBusy = m_hooks.fnAsmBusy();         // 20261014 ZJH 动作进行中的装配工位
        if (!strBusy.isEmpty()) {   // 20261014 ZJH 有装配工位正在做动作
            setStatus(m_pLblAcq, tr("装配工位「%1」动作进行中：等它做完再导入（采集序列「%2」被装配工位「%3」引用着，导入要重装）").arg(strBusy, strName, strUsers), true);   // 20261014 ZJH 点名忙的工位、序列与引用它的工位
            return false;   // 20261014 ZJH 不导
        }
    }
    // 20261014 ZJH 评审 B-I3a：被引用着的先核这份文件导入后的问题——有问题就不导（重装会因它失败、全部工位停）。
    // 不在方案副本上试导入：导入会记审计，每导入一次多一条、不覆盖时还留下一条假的（修正轮自查）
    if (!lstUsers.isEmpty()) {
        QStringList lstTry;                                  // 20261014 ZJH 导入后会有的问题
        QString strTryErr;                                   // 20261014 ZJH 读不进的原因
        if (!acqImportProblems(m_solution, strName, ba, ioLightCounts(), &lstTry, &strTryErr)) {   // 20261014 ZJH 读不进：点名
            setStatus(m_pLblAcq, tr("导入失败：%1").arg(strTryErr), true);   // 20261014 ZJH 与不被引用时同一句
            return false;                                    // 20261014 ZJH 不导
        }
        if (!lstTry.isEmpty()) {   // 20261014 ZJH 导入后会有问题
            setStatus(m_pLblAcq, tr("采集序列「%1」被装配工位「%2」引用着，这份文件有问题：%3——没有导入（先改好文件，或先让装配工位改用别的序列）")   // 20261014 ZJH 点名序列、引用它的工位与第一条问题、给出路
                                     .arg(strName, strUsers, lstTry.first()), true);   // 20261014 ZJH %1 序列、%2 工位、%3 问题
            return false;   // 20261014 ZJH 不导
        }
    }
    const QJsonValue jvOld = m_solution.acquisition.value(QStringLiteral("sequences")).toObject().value(strName);   // 20261014 ZJH 原内容（重装失败退回用；没有 = undefined）
    const QByteArray baBefore = undoRecording() ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261025 ZJH P2-b3：动手前的方案
    QString strErr;                                          // 20261014 ZJH 导入失败原因
    AcqImportResult eRes = importAcqSequence(&m_solution, strName, ba, false, &strErr, strPath);   // 20261014 ZJH 先不覆盖地试（重名才问）；来源路径进审计
    if (eRes == AcqImportResult::Exists) {                   // 20261014 ZJH 重名：问过才覆盖（被引用着的说清楚会立即重装）
        const QString strQuestion = lstUsers.isEmpty()   // 20261014 ZJH 问话：没被引用 / 被引用（说清会立即重装）
            ? tr("方案里已有采集序列「%1」，用这份文件覆盖？").arg(strName)   // 20261014 ZJH 没被引用
            : tr("方案里已有采集序列「%1」，装配工位「%2」正在用它，覆盖后立即重装（产线会停一下）。用这份文件覆盖？").arg(strName, strUsers);   // 20261014 ZJH 被引用：点名工位
        if (!fnAskOverwrite || !fnAskOverwrite(strQuestion)) {   // 20261014 ZJH 没问到或答否：不覆盖
            setStatus(m_pLblAcq, tr("没有覆盖采集序列「%1」").arg(strName), false);
            return false;
        }
        eRes = importAcqSequence(&m_solution, strName, ba, true, &strErr, strPath);   // 20261014 ZJH 答是：覆盖
    }
    if (eRes == AcqImportResult::Unchanged) {                // 20261014 ZJH 评审 B-I3c：一模一样——不置脏、不重装
        setStatus(m_pLblAcq, tr("采集序列「%1」与方案里的一样，没有改动").arg(strName), false);   // 20261014 ZJH 页脚说没改
        return true;   // 20261014 ZJH 算成功（没什么要做）
    }
    if (eRes != AcqImportResult::Ok) {                       // 20261014 ZJH 读不进：点名
        setStatus(m_pLblAcq, tr("导入失败：%1").arg(strErr), true);
        return false;
    }
    refreshAcqList();                                        // 20261014 ZJH 列表跟上
    emit solutionEdited();                                   // 20261014 ZJH 别的窗口（向导的候选）跟着刷
    const QStringList lstProb = vision::acqSequenceProblemsIn(m_solution, strName, ioLightCounts());   // 20261014 ZJH 导入后的问题
    QString strDone = lstProb.isEmpty() ? tr("已导入采集序列「%1」").arg(strName)   // 20261014 ZJH 页脚：导入了 / 导入了但有问题
                                        : tr("已导入采集序列「%1」，但有 %2 个问题（悬停状态列看原因）").arg(strName).arg(lstProb.size());   // 20261014 ZJH 有问题：说几个、去哪看
    if (!lstUsers.isEmpty()) {                               // 20261014 ZJH 被引用着：重装生效（没被引用的不打扰产线）
        const bool bWasRunning = productionRunning();        // 20261014 ZJH 导入之前产线在不在跑（重装失败会停下，退回后按它起）
        QString strRbErr;                                    // 20261014 ZJH 重装失败的原因
        if (!rebuildWith(bWasRunning, false, &strRbErr)) {   // 20261014 ZJH 重装失败
            // 20261014 ZJH 评审 B-I3a：同「加相机并绑工位」——退回原内容、再按原样重装，让运行回到能跑的样子
            QJsonObject acq = m_solution.acquisition;        // 20261014 ZJH 采集段
            QJsonObject seqs = acq.value(QStringLiteral("sequences")).toObject();   // 20261014 ZJH 全部序列
            if (jvOld.isUndefined()) seqs.remove(strName);   // 20261014 ZJH 原来没有：删掉
            else seqs.insert(strName, jvOld);                // 20261014 ZJH 原来有：放回
            acq.insert(QStringLiteral("sequences"), seqs);   // 20261014 ZJH 放回采集段
            m_solution.acquisition = acq;   // 20261014 ZJH 写回方案
            m_solution.markDirty();   // 20261014 ZJH 随方案存盘
            foundation::Audit::record(QStringLiteral("采集序列 %1").arg(strName), QStringLiteral("导入后重装失败"), QStringLiteral("退回原内容"));   // i18n: skip（审计）
            refreshAcqList();   // 20261014 ZJH 列表跟上
            emit solutionEdited();   // 20261014 ZJH 向导候选跟上
            QString strRestoreErr;                           // 20261014 ZJH 退回之后重装的原因
            const bool bRestored = rebuildWith(bWasRunning, true, &strRestoreErr);   // 20261014 ZJH 按原内容再重装（导入前在跑就接着跑）
            setStatus(m_pLblAcq, bRestored ? tr("导入采集序列「%1」后重装失败：%2；已退回原内容，运行已恢复").arg(strName, strRbErr)   // 20261014 ZJH 退回后重装成没成，分开说
                                           : tr("导入采集序列「%1」后重装失败：%2；已退回原内容，但重装也失败了：%3").arg(strName, strRbErr, strRestoreErr), true);   // 20261014 ZJH 退回后也没装上：两个原因都说
            return false;   // 20261014 ZJH 导入没生效
        }
        strDone += tr("；装配工位「%1」已重装").arg(strUsers);   // 20261014 ZJH 页脚补一句已重装
    }
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(tr("导入采集序列「%1」").arg(strName), baBefore);   // 20261025 ZJH P2-b3：结构快照步（撤销 = 换回去、重装）
    setStatus(m_pLblAcq, strDone, !lstProb.isEmpty());
    return true;
}

// ======================= 公用 =======================
bool DeviceWindow::canEdit() const {
    return PermGuard::instance().can(Capability::EditDevice);
}

// 20261004 ZJH 原来叫 askRebuild：先问「现在重建？（产线会停一下）」再重建。用户 10-04 定了「改了就生效、不要应用这一步」
// （画布那边删了「应用到运行」），设备窗口同一口径：点了「应用」/「加入方案」就是要它生效，直接重装。
// 重装由组合根的钩子做（devHooks.fnRebuild：原来在跑才重新起，停着的只装配，不替人把产线拉起来）。
// 失败仍弹框：产线原本在跑时重装失败，产线会因此停下，这件事必须让人看到
bool DeviceWindow::rebuildNow() {
    return rebuildWith(productionRunning(), true, nullptr);   // 原来在跑才重新起：停着就只装配，别替人把产线开起来
}

bool DeviceWindow::rebuildWith(bool bRunAfter, bool bWarnOnFail, QString* pErr) {
    if (!m_hooks.fnRebuild) return false;   // 没接重装钩子（单元测试 / 无头）：只改了方案
    stopPreviewIfAny();   // 重装会把相机对象全换掉：预览先收
    QString strErr;       // 重装失败的原因
    if (!m_hooks.fnRebuild(bRunAfter, &strErr)) {
        if (pErr) *pErr = strErr;
        if (bWarnOnFail) QMessageBox::warning(this, tr("重装失败"), strErr);
        return false;
    }
    return true;
}

bool DeviceWindow::productionRunning() const {
    return m_hooks.fnRunning && m_hooks.fnRunning();
}

void DeviceWindow::setStatus(QLabel* pLabel, const QString& strText, bool bError) {
    if (!pLabel) return;
    pLabel->setText(strText);
    // 出错标红；其余跟主题（20261022 ZJH 界面 P1-e：红也跟主题——取 NG 文字色，原来写死 #d9534f）
    // 20261028 ZJH P3-e（审核 V18）：红登记成跟主题的行内样式（原来烘进样式表、切主题不换）
    if (bError) bindThemedColor(pLabel, &ThemeTokens::colorNgText);
    else clearThemedStyle(pLabel);   // 20261028 ZJH 没出错：清掉行内样式（回落常规字色）
}

}
