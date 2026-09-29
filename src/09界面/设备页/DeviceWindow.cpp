#include "DeviceWindow.h"
#include "AppSettings.h"      // 预览视图引擎按系统设置（与运行画面的工位格同一口径）
#include "ButtonTone.h"
#include "CameraSpec.h"       // vision::isStructuralFeature
#include "ImageViewPort.h"
#include "ImageViewPorts.h"   // makeImageViewPort / viewEngineFromName
#include "PermGuard.h"
#include "PreviewBridge.h"
#include "RecordView.h"
#include "Solution.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>   // 20260929 ZJH M9 C6d：IO 页的输入灯 / 输出开关 / 光源行
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>   // std::max / std::min
#include <climits>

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
    if (strState == QStringLiteral("Connected")) return QStringLiteral("已连接");
    if (strState == QStringLiteral("Reconnecting")) return QStringLiteral("重连中");
    if (strState == QStringLiteral("Offline")) return QStringLiteral("离线");
    return strState.isEmpty() ? QStringLiteral("未装配") : strState;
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
        pEdit->setPlaceholderText(QStringLiteral("写进方案的值"));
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
        return pSpin;
    }
    if (fi.strType == QStringLiteral("float")) {
        auto* pDSpin = new QDoubleSpinBox(pParent);
        pDSpin->setDecimals(3);
        pDSpin->setRange(fi.bHasRange ? fi.dMin : -1e12, fi.bHasRange ? fi.dMax : 1e12);
        pDSpin->setValue(fi.strValue.toDouble());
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
            if (row.info.dInc > 0.0) strRange += QStringLiteral("，步长 %1").arg(row.info.dInc, 0, 'g', 10);
            lst << strRange;
        }
        if (!row.bEditable) lst << QStringLiteral("相机说只读");
    } else {
        lst << QStringLiteral("相机没打开或不提供描述：只改方案，下次打开相机生效");
    }
    if (row.bStructural) lst << QStringLiteral("结构参数：改了要重建相机");
    return lst.join(QStringLiteral("；"));
}

// 20260929 ZJH 绑定表里的触发模式下拉（通信触发还没接上：只在方案里本来就是它时列出，便于看清现状）
QComboBox* makeModeCombo(vision::TriggerMode mode, bool bOfferIo, QWidget* pParent) {
    auto* pCombo = new QComboBox(pParent);
    pCombo->addItem(QStringLiteral("连续"), static_cast<int>(vision::TriggerMode::Continuous));
    pCombo->addItem(QStringLiteral("软触发"), static_cast<int>(vision::TriggerMode::Software));
    pCombo->addItem(QStringLiteral("硬触发"), static_cast<int>(vision::TriggerMode::Hardware));
    if (mode == vision::TriggerMode::Comm) pCombo->addItem(QStringLiteral("通信（未接上）"), static_cast<int>(vision::TriggerMode::Comm));
    // 20260929 ZJH M9 C6b：IO 触发的设备 / 线号 / 沿在方案里配（设备窗口的 IO 页随后补）；本来就是它时列出，便于看清现状、不被改丢
    // 20260929 ZJH M9 C6d：IO 列补上了——方案里有 IO 设备就列出 IO 触发（没有 IO 设备但本来就是它时照上一条列出）
    if (bOfferIo || mode == vision::TriggerMode::Io) pCombo->addItem(QStringLiteral("IO 触发"), static_cast<int>(vision::TriggerMode::Io));
    pCombo->setCurrentIndex(pCombo->findData(static_cast<int>(mode)));
    return pCombo;
}

// 20260929 ZJH M9 C6d：IO 设备下拉——首项是「没有」（data 空），再列方案里的设备；方案里没有、行里却指着的名字照原样列出（便于看清现状、不被改丢）
QComboBox* makeIoDeviceCombo(const QStringList& lstDevices, const QString& strCurrent, const QString& strNone, QWidget* pParent) {
    auto* pCombo = new QComboBox(pParent);
    pCombo->setMinimumContentsLength(8);   // 列宽按内容量，「（不出）」这种全角字常被量窄、显示截半：给个下限（按拉丁字符平均宽计，全角字要多给）
    pCombo->addItem(strNone, QString());
    for (const QString& strDev : lstDevices) pCombo->addItem(strDev, strDev);
    if (!strCurrent.isEmpty() && pCombo->findData(strCurrent) < 0) pCombo->addItem(strCurrent + QStringLiteral("（方案里没有）"), strCurrent);
    pCombo->setCurrentIndex(std::max(0, pCombo->findData(strCurrent)));
    return pCombo;
}

// 20260929 ZJH M9 C6d：线号框——nMin = -1 时最小值显示成「不接」
QSpinBox* makeLineSpin(int nMin, int nValue, QWidget* pParent) {
    auto* pSpin = new QSpinBox(pParent);
    pSpin->setRange(nMin, 255);
    if (nMin < 0) pSpin->setSpecialValueText(QStringLiteral("不接"));
    pSpin->setValue(nValue);
    return pSpin;
}

// 20260929 ZJH M9 C6d：输入指示灯的样子（亮 = 绿底；灭 = 灰底）。颜色是信号本身的含义，不跟主题
void paintLamp(QLabel* pLamp, bool bOn) {
    pLamp->setStyleSheet(bOn ? QStringLiteral("background: #3fb950; color: #0d1117; border-radius: 4px;")
                             : QStringLiteral("background: #6e7681; color: #f0f6fc; border-radius: 4px;"));
}
}  // namespace

DeviceWindow::DeviceWindow(vision::Solution& solution, DeviceHooks hooks, PreviewBridge* pBridge, QWidget* pParent)
    : QWidget(pParent, Qt::Window)
    , m_solution(solution)
    , m_hooks(std::move(hooks))
    , m_pBridge(pBridge) {
    setWindowTitle(QStringLiteral("设备"));
    resize(1400, 860);
    auto* pLayout = new QVBoxLayout(this);
    m_pTabs = new QTabWidget(this);
    m_pTabs->addTab(buildCameraPage(), QStringLiteral("相机"));
    m_pTabs->addTab(buildStationPage(), QStringLiteral("工位"));
    m_pIoPage = buildIoPage();                                // 20260929 ZJH M9 C6d
    m_pTabs->addTab(m_pIoPage, QStringLiteral("IO"));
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
    connect(m_pTabs, &QTabWidget::currentChanged, this, [this] {
        if (m_pTabs->currentWidget() == m_pIoPage) { onIoSelected(); m_pIoTimer->start(); }
        else m_pIoTimer->stop();
    });
}

DeviceWindow::~DeviceWindow() = default;

void DeviceWindow::open() {
    refresh();
    show();   // 先显示再用视图：HALCON 视图的原生窗口句柄只在第一次显示后才有（同节点设置窗口）
    raise();
    activateWindow();
    if (m_pTabs->currentWidget() == m_pIoPage) m_pIoTimer->start();   // 20260929 ZJH M9 C6d：上次关窗时停在 IO 页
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
}

void DeviceWindow::closeEvent(QCloseEvent* pEvent) {
    stopPreviewIfAny();   // 20260929 ZJH 别把相机丢在预览里：那台相机的检测会一直停着
    m_pIoTimer->stop();   // 20260929 ZJH M9 C6d：关窗不再回读 IO
    QWidget::closeEvent(pEvent);
}

// ======================= 相机页 =======================
QWidget* DeviceWindow::buildCameraPage() {
    auto* pPage = new QWidget(this);
    auto* pSplit = new QSplitter(Qt::Horizontal, pPage);
    // 左栏：方案里的相机 + 发现的相机
    auto* pLeft = new QWidget(pSplit);
    auto* pLeftLay = new QVBoxLayout(pLeft);
    pLeftLay->addWidget(new QLabel(QStringLiteral("方案里的相机"), pLeft));
    m_pListCams = new QListWidget(pLeft);
    pLeftLay->addWidget(m_pListCams, 2);
    pLeftLay->addWidget(new QLabel(QStringLiteral("发现的相机（插件枚举）"), pLeft));
    m_pListFound = new QListWidget(pLeft);
    pLeftLay->addWidget(m_pListFound, 1);
    auto* pFoundBtns = new QHBoxLayout();
    auto* pBtnRefresh = new QPushButton(QStringLiteral("刷新"), pLeft);
    m_pBtnAddFound = new QPushButton(QStringLiteral("加入方案"), pLeft);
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
    auto* pPrevBar = new QHBoxLayout();
    m_pBtnPreview = new QPushButton(QStringLiteral("开始预览"), pCenter);
    m_pBtnPreview->setCheckable(true);
    m_pBtnPreview->setToolTip(QStringLiteral("相机脱离触发自由出图，看对焦、看曝光；预览期间这台相机的检测暂停"));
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
    m_pFeatTable->setHorizontalHeaderLabels({QStringLiteral("参数"), QStringLiteral("方案值"), QStringLiteral("相机当前"), QStringLiteral("新值"), QStringLiteral("说明")});
    m_pFeatTable->verticalHeader()->setVisible(false);
    m_pFeatTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 不用按内容自动列宽：逐项 setItem 时每次整表重摆（本项目踩过的坑）
    m_pFeatTable->horizontalHeader()->setStretchLastSection(true);
    m_pFeatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pRightLay->addWidget(m_pFeatTable, 1);
    auto* pFeatBtns = new QHBoxLayout();
    auto* pBtnRead = new QPushButton(QStringLiteral("读取相机"), pRight);
    auto* pBtnApply = new QPushButton(QStringLiteral("应用"), pRight);
    setButtonTone(pBtnApply, ButtonTone::Primary);
    pFeatBtns->addWidget(pBtnRead);
    pFeatBtns->addStretch(1);
    pFeatBtns->addWidget(pBtnApply);
    pRightLay->addLayout(pFeatBtns);
    m_pLblFeat = new QLabel(pRight);
    m_pLblFeat->setWordWrap(true);
    pRightLay->addWidget(m_pLblFeat);
    connect(pBtnRead, &QPushButton::clicked, this, [this] { rebuildFeatureTable(); });
    connect(pBtnApply, &QPushButton::clicked, this, [this] { onApplyFeatures(); });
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
        const QString strBrand = cam.isEmpty() ? QStringLiteral("模拟（缺省）") : cam.value(QStringLiteral("brand")).toString(QStringLiteral("模拟"));
        const QString strSerial = cam.value(QStringLiteral("serial")).toString();
        const QString strState = m_hooks.fnCameraState ? stateText(m_hooks.fnCameraState(strName)) : QString();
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
        m_pListFound->addItem(QStringLiteral("（这里不能枚举相机）"));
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
        if (!strInPlan.isEmpty()) strText += QStringLiteral("（已在方案：%1）").arg(strInPlan);
        auto* pItem = new QListWidgetItem(strText, m_pListFound);
        pItem->setToolTip(strText);   // 同左栏：窄时悬停看全
        pItem->setData(Qt::UserRole, info.strBrand + QLatin1Char('\t') + info.strSerial);
        if (!strInPlan.isEmpty()) pItem->setFlags(pItem->flags() & ~Qt::ItemIsEnabled);   // 已在方案里的不能再加
    }
    if (vecFound.isEmpty()) m_pListFound->addItem(QStringLiteral("（没发现相机：看网线、网口地址与相机是否被别的程序占着）"));
    m_pBtnAddFound->setEnabled(canEdit());
}

void DeviceWindow::onCameraSelected() {
    if (!m_strPreviewCam.isEmpty() && m_strPreviewCam != currentCamera()) stopPreviewIfAny();   // 换相机：原来那台别留在预览里
    rebuildFeatureTable();
}

void DeviceWindow::rebuildFeatureTable() {
    const QString strCam = currentCamera();
    m_vecFeatRows.clear();
    m_mapInitial.clear();
    m_pFeatTable->setRowCount(0);
    if (strCam.isEmpty()) {
        setStatus(m_pLblFeat, QStringLiteral("先在左栏选一台相机"), false);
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
        const QString strNote = featureNote(row);
        m_pFeatTable->setItem(i, kFeatNote, new QTableWidgetItem(strNote));
        m_pFeatTable->item(i, kFeatNote)->setToolTip(strNote);   // 说明长：窄窗口下看不全时悬停看
    }
    m_pFeatTable->resizeColumnsToContents();   // 填完量一次（不是每行一次）
    // 20260929 ZJH 「新值」列按编辑器的尺寸提示会量得很宽，把说明列挤出视野：限个宽
    m_pFeatTable->setColumnWidth(kFeatNew, std::min(m_pFeatTable->columnWidth(kFeatNew), 150));
    setStatus(m_pLblFeat, bCanEdit ? QString() : QStringLiteral("只读：改参要「设备设置」权限"), false);
}

void DeviceWindow::onApplyFeatures() {
    if (!canEdit()) {   // 提交时再查一次：打开窗口之后可能已经注销或降权
        setStatus(m_pLblFeat, QStringLiteral("需要「设备设置」权限"), true);
        return;
    }
    const QString strCam = currentCamera();
    if (strCam.isEmpty()) return;
    if (!m_solution.cameras.contains(strCam)) {
        setStatus(m_pLblFeat, QStringLiteral("相机 %1 没写进方案（是缺省模拟相机）：先从「发现的相机」加入方案，再改参数").arg(strCam), true);
        return;
    }
    QMap<QString, QString> mapEdited;   // 用户真动过的格
    QStringList lstNotes;               // 被吸附了的说明
    for (int i = 0; i < m_vecFeatRows.size(); ++i) {
        QString strValue = editorValue(m_pFeatTable->cellWidget(i, kFeatNew));
        if (strValue == m_mapInitial.value(i)) continue;
        const DeviceFeatureRow& row = m_vecFeatRows[i];
        if (row.bHasInfo) {
            QString strNote;
            if (!snapToInfo(row.info, &strValue, &strNote)) {
                setStatus(m_pLblFeat, QStringLiteral("%1：%2").arg(row.strLabel, strNote), true);
                return;
            }
            if (!strNote.isEmpty()) lstNotes << QStringLiteral("%1 %2").arg(row.strLabel, strNote);
        }
        mapEdited.insert(row.strKey, strValue);
    }
    const FeatureEdits ed = splitEdits(m_vecFeatRows, mapEdited);
    if (ed.vecLive.isEmpty() && ed.vecStructural.isEmpty()) {
        setStatus(m_pLblFeat, QStringLiteral("没有改动"), false);
        return;
    }
    QStringList lstFail;   // 写不进去的
    int nDone = 0;
    for (const QPair<QString, QString>& kv : ed.vecLive) {
        QString strErr;
        bool bHasInfo = false;
        for (const DeviceFeatureRow& row : m_vecFeatRows) if (row.strKey == kv.first) bHasInfo = row.bHasInfo;
        // 即时参数：相机开着就先在线直写（写不进就不改方案，免得方案与相机对不上）；相机没开只改方案
        if (bHasInfo && m_hooks.fnApplyLive && !m_hooks.fnApplyLive(strCam, kv.first, kv.second, &strErr)) {
            lstFail << strErr;
            continue;
        }
        if (!m_solution.setCameraFeature(strCam, kv.first, kv.second, &strErr)) { lstFail << strErr; continue; }
        ++nDone;
    }
    QStringList lstStructKeys;
    for (const QPair<QString, QString>& kv : ed.vecStructural) {
        QString strErr;
        if (!m_solution.setCameraFeature(strCam, kv.first, kv.second, &strErr)) { lstFail << strErr; continue; }
        lstStructKeys << kv.first;
        ++nDone;
    }
    if (nDone > 0) emit solutionEdited();
    QStringList lstMsg;
    if (nDone > 0) lstMsg << QStringLiteral("已应用 %1 项（写进方案，关窗 / 换型时存盘）").arg(nDone);
    lstMsg << lstNotes;
    if (!lstFail.isEmpty()) lstMsg << QStringLiteral("没写进去：%1").arg(lstFail.join(QStringLiteral("；")));
    if (!lstStructKeys.isEmpty()) {
        if (askRebuild(QStringLiteral("改了结构参数（%1）：要重建相机才能生效。").arg(lstStructKeys.join(QStringLiteral("、"))))) {
            lstMsg << QStringLiteral("已重建");
        } else {
            lstMsg << QStringLiteral("结构参数下次重建（重启、换型或在这里再点应用）时生效");
        }
    }
    rebuildFeatureTable();
    refreshCameraList();
    setStatus(m_pLblFeat, lstMsg.join(QStringLiteral("；")), !lstFail.isEmpty());
}

void DeviceWindow::onAddFoundCamera() {
    if (!canEdit()) {
        setStatus(m_pLblFeat, QStringLiteral("需要「设备设置」权限"), true);
        return;
    }
    const QListWidgetItem* pItem = m_pListFound->currentItem();
    if (!pItem || !(pItem->flags() & Qt::ItemIsEnabled) || pItem->data(Qt::UserRole).toString().isEmpty()) {
        setStatus(m_pLblFeat, QStringLiteral("先在「发现的相机」里选一台还没在方案里的"), true);
        return;
    }
    const QStringList lst = pItem->data(Qt::UserRole).toString().split(QLatin1Char('\t'));   // 品牌 \t 序列号
    const QString strName = m_solution.freeCameraName();
    QString strErr;
    if (!m_solution.addCamera(strName, lst.value(0), lst.value(1), &strErr)) {
        setStatus(m_pLblFeat, strErr, true);
        return;
    }
    emit solutionEdited();
    refreshCameraList();
    refreshFoundList();
    for (int i = 0; i < m_pListCams->count(); ++i) if (m_pListCams->item(i)->data(Qt::UserRole).toString() == strName) m_pListCams->setCurrentRow(i);
    setStatus(m_pLblFeat, QStringLiteral("已加入方案，名为 %1：到「工位」页把它绑到工位、应用并重建后生效").arg(strName), false);
}

void DeviceWindow::onPreviewToggled(bool bStart) {
    if (!bStart) {
        stopPreviewIfAny();
        return;
    }
    if (!canEdit()) {   // 20260929 ZJH 预览会暂停这台相机的检测：与改参同一道「设备设置」权限（提交时再查一次，同应用）
        QSignalBlocker block(m_pBtnPreview);
        m_pBtnPreview->setChecked(false);
        setStatus(m_pLblPreview, QStringLiteral("需要「设备设置」权限"), true);
        return;
    }
    const QString strCam = currentCamera();
    QString strErr;
    const bool bOk = !strCam.isEmpty() && m_hooks.fnPreview && m_hooks.fnPreview(strCam, true, &strErr);
    if (!bOk) {
        QSignalBlocker block(m_pBtnPreview);   // 回弹按钮不该再触发一次停预览
        m_pBtnPreview->setChecked(false);
        setStatus(m_pLblPreview, strCam.isEmpty() ? QStringLiteral("先在左栏选一台相机")
                                                  : QStringLiteral("进预览失败：%1").arg(strErr.isEmpty() ? QStringLiteral("这里不能预览") : strErr), true);
        return;
    }
    m_strPreviewCam = strCam;
    m_bFirstPreviewFrame = true;
    m_pBtnPreview->setText(QStringLiteral("停止预览"));
    m_pPollTimer->start();
    setStatus(m_pLblPreview, QStringLiteral("预览中：相机脱离触发自由出图，这台相机的检测暂停"), false);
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
            setStatus(m_pLblPreview, QStringLiteral("预览中 · %1 × %2").arg(static_cast<qlonglong>(nW)).arg(static_cast<qlonglong>(nH)), false);
        } catch (...) {   // 未初始化的图会抛 HALCON 异常：只是少报一次图幅，画面照常
        }
    }
}

void DeviceWindow::stopPreviewIfAny() {
    m_pPollTimer->stop();
    if (!m_strPreviewCam.isEmpty()) {
        QString strErr;
        if (m_hooks.fnPreview && !m_hooks.fnPreview(m_strPreviewCam, false, &strErr)) {
            setStatus(m_pLblPreview, QStringLiteral("退预览时恢复检测失败：%1").arg(strErr), true);
        } else {
            setStatus(m_pLblPreview, QStringLiteral("预览已停"), false);
        }
        m_strPreviewCam.clear();
    }
    if (m_pBridge) m_pBridge->clear();
    QSignalBlocker block(m_pBtnPreview);
    m_pBtnPreview->setChecked(false);
    m_pBtnPreview->setText(QStringLiteral("开始预览"));
}

void DeviceWindow::pollPreview() {
    if (m_strPreviewCam.isEmpty()) { m_pPollTimer->stop(); return; }
    if (m_hooks.fnIsPreviewing && !m_hooks.fnIsPreviewing(m_strPreviewCam)) {   // 别处重装配 / 停机把预览清掉了
        m_strPreviewCam.clear();
        stopPreviewIfAny();
        setStatus(m_pLblPreview, QStringLiteral("预览已结束（方案重装配或停机了）"), false);
    }
}

// ======================= 工位页 =======================
QWidget* DeviceWindow::buildStationPage() {
    auto* pPage = new QWidget(this);
    auto* pLay = new QVBoxLayout(pPage);
    auto* pHint = new QLabel(QStringLiteral("每个工位用哪台相机、怎么触发。一台相机被几个工位共用时，它们的触发必须一致（相机只有一份触发设置）。"
                                            "应用前先检查能不能装配，过了才写进方案；要重建工位才生效。"
                                            "IO 触发：选 IO 设备、输入线与沿；结果输出：每条记录按 OK / NG 在对应线上打一个脉冲（不接 = 不打）。"), pPage);
    pHint->setWordWrap(true);
    pLay->addWidget(pHint);
    m_pStationTable = new QTableWidget(0, kBindCols, pPage);
    m_pStationTable->setHorizontalHeaderLabels({QStringLiteral("工位"), QStringLiteral("相机"), QStringLiteral("触发"), QStringLiteral("触发线"),
                                                QStringLiteral("边沿"), QStringLiteral("延时 µs"), QStringLiteral("超时 ms"),
                                                QStringLiteral("IO 设备"), QStringLiteral("输入线"), QStringLiteral("输入沿"),
                                                QStringLiteral("结果输出"), QStringLiteral("OK 线"), QStringLiteral("NG 线"), QStringLiteral("脉冲 ms"), QStringLiteral("说明")});
    m_pStationTable->verticalHeader()->setVisible(false);
    m_pStationTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pStationTable->horizontalHeader()->setStretchLastSection(true);
    m_pStationTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pLay->addWidget(m_pStationTable, 1);
    auto* pBtns = new QHBoxLayout();
    auto* pBtnApply = new QPushButton(QStringLiteral("应用"), pPage);
    setButtonTone(pBtnApply, ButtonTone::Primary);
    pBtns->addStretch(1);
    pBtns->addWidget(pBtnApply);
    pLay->addLayout(pBtns);
    m_pLblStation = new QLabel(pPage);
    m_pLblStation->setWordWrap(true);
    pLay->addWidget(m_pLblStation);
    connect(pBtnApply, &QPushButton::clicked, this, [this] { onApplyStations(); });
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
        pCam->addItem(QStringLiteral("（无）"), QString());
        for (const QString& strCam : lstCams) pCam->addItem(strCam, strCam);
        pCam->setCurrentIndex(std::max(0, pCam->findData(row.strCamera)));
        auto* pMode = makeModeCombo(row.mode, !lstIo.isEmpty(), m_pStationTable);
        auto* pLine = new QComboBox(m_pStationTable);
        pLine->addItems({QStringLiteral("Line0"), QStringLiteral("Line1"), QStringLiteral("Line2"), QStringLiteral("Line3")});
        if (pLine->findText(row.strTriggerLine) < 0) pLine->addItem(row.strTriggerLine);   // 方案里写了别的线名：照原样列出
        pLine->setCurrentText(row.strTriggerLine);
        auto* pEdge = new QComboBox(m_pStationTable);
        pEdge->addItem(QStringLiteral("上升沿"), QStringLiteral("RisingEdge"));
        pEdge->addItem(QStringLiteral("下降沿"), QStringLiteral("FallingEdge"));
        pEdge->setCurrentIndex(std::max(0, pEdge->findData(row.strActivation)));
        auto* pDelay = new QSpinBox(m_pStationTable);
        pDelay->setRange(0, 10000000);
        pDelay->setValue(row.nDelayUs);
        auto* pTimeout = new QSpinBox(m_pStationTable);
        pTimeout->setRange(1, 600000);
        pTimeout->setValue(row.nTimeoutMs);
        // 20260929 ZJH M9 C6d：IO 触发三列 + 结果输出四列
        auto* pIoDev = makeIoDeviceCombo(lstIo, row.strIoDevice, QStringLiteral("（无）"), m_pStationTable);
        auto* pIoLine = makeLineSpin(0, row.nIoLine, m_pStationTable);
        auto* pIoEdge = new QComboBox(m_pStationTable);
        pIoEdge->addItem(QStringLiteral("上升沿"), QStringLiteral("RisingEdge"));
        pIoEdge->addItem(QStringLiteral("下降沿"), QStringLiteral("FallingEdge"));
        pIoEdge->setCurrentIndex(std::max(0, pIoEdge->findData(row.strIoEdge)));
        auto* pOutDev = makeIoDeviceCombo(lstIo, row.strOutputDevice, QStringLiteral("（不出）"), m_pStationTable);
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
        QStringList lstNote;
        if (row.bRemote) lstNote << QStringLiteral("从机工位：本机不装配，只读");
        if (row.bFileSource) lstNote << QStringLiteral("图像来源是文件 / 文件夹：不开相机，不能硬触发");
        if (row.nCaptureSteps > 0) lstNote << QStringLiteral("多帧采集 %1 步（步骤在方案 capture 段里配）").arg(row.nCaptureSteps);   // 20260929 ZJH M9 C6d
        m_pStationTable->setItem(i, kBindNote, new QTableWidgetItem(lstNote.join(QStringLiteral("；"))));
    }
    m_pStationTable->resizeColumnsToContents();
    setStatus(m_pLblStation, bCanEdit ? QString() : QStringLiteral("只读：改工位的相机与触发要「设备设置」权限"), false);
}

void DeviceWindow::onApplyStations() {
    if (!canEdit()) {
        setStatus(m_pLblStation, QStringLiteral("需要「设备设置」权限"), true);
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
    const QString strProblem = applyBindingRows(&m_solution, rows, &nChanged);
    if (!strProblem.isEmpty()) {
        setStatus(m_pLblStation, QStringLiteral("没应用（方案没动）：%1").arg(strProblem), true);
        return;
    }
    if (nChanged == 0) {
        setStatus(m_pLblStation, QStringLiteral("没有改动"), false);
        return;
    }
    emit solutionEdited();
    const bool bRebuilt = askRebuild(QStringLiteral("改了 %1 项工位设置：要重建工位才能生效。").arg(nChanged));
    refreshStationTable();
    refreshCameraList();
    setStatus(m_pLblStation, bRebuilt ? QStringLiteral("已应用 %1 项并重建").arg(nChanged)
                                      : QStringLiteral("已应用 %1 项（写进方案）；下次重建（重启、换型或在这里再点应用）时生效").arg(nChanged), false);
}

// ======================= IO 页（M9 C6d） =======================
QWidget* DeviceWindow::buildIoPage() {
    auto* pPage = new QWidget(this);
    auto* pLay = new QHBoxLayout(pPage);
    auto* pLeft = new QVBoxLayout();
    pLeft->addWidget(new QLabel(QStringLiteral("方案里的 IO 设备"), pPage));
    m_pListIo = new QListWidget(pPage);
    pLeft->addWidget(m_pListIo, 1);
    auto* pHint = new QLabel(QStringLiteral("IO 设备在方案的 io 段里配。这里看各路输入、点按钮开关输出、调光源亮度。"
                                            "手动输出和产线的结果信号 / 塔灯用的是同一路，产线在跑时慎用；手动写入都记审计。"), pPage);
    pHint->setWordWrap(true);
    pLeft->addWidget(pHint);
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
            auto* pItem = new QListWidgetItem(QStringLiteral("%1 · %2").arg(strName, strBrand.isEmpty() ? QStringLiteral("？") : strBrand), m_pListIo);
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
    delete m_pIoInner;
    m_pIoInner = nullptr;
    m_pLblIoState = nullptr;   // 跟着右栏内容一起没了
    m_vecInLamps.clear();
    m_vecOutBtns.clear();
    m_vecLightSpins.clear();
    m_strIoShown.clear();
    const QString strDev = currentIoDevice();
    if (strDev.isEmpty()) {
        setStatus(m_pLblIo, m_pListIo->count() == 0 ? QStringLiteral("方案里没有 IO 设备（在方案的 io.devices 里配）") : QString(), false);
        return;
    }
    IoSnapshot snap;
    QString strErr;
    if (!m_hooks.fnIoSnapshot || !m_hooks.fnIoSnapshot(strDev, &snap, &strErr)) {
        setStatus(m_pLblIo, QStringLiteral("%1 读不到：%2").arg(strDev, strErr.isEmpty() ? QStringLiteral("没接 IO 钩子") : strErr), true);
        return;
    }
    const bool bCanEdit = canEdit();
    m_pIoInner = new QWidget(m_pIoPanel);
    auto* pLay = new QVBoxLayout(m_pIoInner);
    m_pLblIoState = new QLabel(m_pIoInner);
    pLay->addWidget(m_pLblIoState);
    auto* pInBox = new QGroupBox(QStringLiteral("输入（%1 路）").arg(snap.vecInputs.size()), m_pIoInner);
    auto* pInGrid = new QGridLayout(pInBox);
    for (int i = 0; i < snap.vecInputs.size(); ++i) {
        auto* pLamp = new QLabel(QString::number(i), pInBox);
        pLamp->setAlignment(Qt::AlignCenter);
        pLamp->setMinimumSize(40, 28);
        pInGrid->addWidget(pLamp, i / 8, i % 8);   // 一行 8 路
        m_vecInLamps << pLamp;
    }
    pLay->addWidget(pInBox);
    auto* pOutBox = new QGroupBox(QStringLiteral("输出（%1 路；点一下开 / 关）").arg(snap.vecOutputs.size()), m_pIoInner);
    auto* pOutGrid = new QGridLayout(pOutBox);
    for (int i = 0; i < snap.vecOutputs.size(); ++i) {
        auto* pBtn = new QPushButton(QString::number(i), pOutBox);
        pBtn->setCheckable(true);
        // 开着的输出与亮着的输入灯同一种绿（信号本身的含义，不跟主题）；默认的「按下」样子在现场一眼分不出开关
        pBtn->setStyleSheet(QStringLiteral("QPushButton:checked { background: #3fb950; color: #0d1117; }"));
        pBtn->setEnabled(bCanEdit);
        pOutGrid->addWidget(pBtn, i / 8, i % 8);
        connect(pBtn, &QPushButton::clicked, this, [this, strDev, i](bool bOn) { onIoOutputClicked(strDev, i, bOn); });
        m_vecOutBtns << pBtn;
    }
    pLay->addWidget(pOutBox);
    if (!snap.vecLights.isEmpty()) {
        auto* pLightBox = new QGroupBox(QStringLiteral("光源（%1 路；亮度 0–1000）").arg(snap.vecLights.size()), m_pIoInner);
        auto* pLightGrid = new QGridLayout(pLightBox);
        for (int c = 0; c < snap.vecLights.size(); ++c) {
            pLightGrid->addWidget(new QLabel(QStringLiteral("通道 %1").arg(c), pLightBox), c, 0);
            auto* pSpin = new QSpinBox(pLightBox);
            pSpin->setRange(0, 1000);
            pSpin->setValue(snap.vecLights[c]);
            pSpin->setEnabled(bCanEdit);
            pLightGrid->addWidget(pSpin, c, 1);
            auto* pBtnSet = new QPushButton(QStringLiteral("设"), pLightBox);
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
    setStatus(m_pLblIo, bCanEdit ? QString() : QStringLiteral("只读：开关输出、调光源要「设备设置」权限"), false);   // 换了设备：上一台的操作反馈不留
}

void DeviceWindow::applyIoSnapshot(const IoSnapshot& snap) {
    for (int i = 0; i < m_vecInLamps.size() && i < snap.vecInputs.size(); ++i) paintLamp(m_vecInLamps[i], snap.vecInputs[i]);
    for (int i = 0; i < m_vecOutBtns.size() && i < snap.vecOutputs.size(); ++i) m_vecOutBtns[i]->setChecked(snap.vecOutputs[i]);   // setChecked 不发 clicked
    if (m_pLblIoState) {
        setStatus(m_pLblIoState, snap.bConnected ? QStringLiteral("%1 · %2 · 已连接").arg(m_strIoShown, snap.strBrand)
                                                 : QStringLiteral("%1 · %2 · 断开了").arg(m_strIoShown, snap.strBrand), !snap.bConnected);
    }
}

void DeviceWindow::pollIo() {
    if (!isVisible() || m_pTabs->currentWidget() != m_pIoPage) return;
    const QString strDev = currentIoDevice();
    if (strDev.isEmpty()) return;
    if (strDev != m_strIoShown) { onIoSelected(); return; }   // 先前没装配、现在可能有了
    IoSnapshot snap;
    QString strErr;
    if (!m_hooks.fnIoSnapshot || !m_hooks.fnIoSnapshot(strDev, &snap, &strErr)) { onIoSelected(); return; }   // 设备没了（重建 / 换型）：收起右栏并说明
    if (snap.vecInputs.size() != m_vecInLamps.size() || snap.vecOutputs.size() != m_vecOutBtns.size() || snap.vecLights.size() != m_vecLightSpins.size()) {
        onIoSelected();   // 路数变了（重建后换了设备）：按新的路数重建
        return;
    }
    applyIoSnapshot(snap);
}

void DeviceWindow::onIoOutputClicked(const QString& strDevice, int nLine, bool bOn) {
    if (!canEdit()) {
        setStatus(m_pLblIo, QStringLiteral("需要「设备设置」权限"), true);
    } else {
        QString strErr;
        if (!m_hooks.fnIoWrite || !m_hooks.fnIoWrite(strDevice, nLine, bOn, &strErr)) {
            setStatus(m_pLblIo, QStringLiteral("输出 %1 没写进：%2").arg(nLine).arg(strErr.isEmpty() ? QStringLiteral("没接 IO 钩子") : strErr), true);
            pollIo();   // 以设备回读为准：写不进时按钮弹回去
            return;
        }
        setStatus(m_pLblIo, QStringLiteral("输出 %1 已%2").arg(nLine).arg(bOn ? QStringLiteral("开") : QStringLiteral("关")), false);
    }
    pollIo();
}

void DeviceWindow::onIoLightSet(const QString& strDevice, int nChannel, int nLevel) {
    if (!canEdit()) { setStatus(m_pLblIo, QStringLiteral("需要「设备设置」权限"), true); return; }
    QString strErr;
    if (!m_hooks.fnIoLight || !m_hooks.fnIoLight(strDevice, nChannel, nLevel, &strErr)) {
        setStatus(m_pLblIo, QStringLiteral("光源通道 %1 没设上：%2").arg(nChannel).arg(strErr.isEmpty() ? QStringLiteral("没接 IO 钩子") : strErr), true);
        return;
    }
    setStatus(m_pLblIo, QStringLiteral("光源通道 %1 设为 %2").arg(nChannel).arg(nLevel), false);
}

// ======================= 公用 =======================
bool DeviceWindow::canEdit() const {
    return PermGuard::instance().can(Capability::EditDevice);
}

bool DeviceWindow::askRebuild(const QString& strWhy) {
    if (!m_hooks.fnRebuild) return false;
    const QMessageBox::StandardButton ret = QMessageBox::question(this, QStringLiteral("重建"), strWhy + QStringLiteral("\n现在重建？（产线会停一下）"),
                                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) return false;
    stopPreviewIfAny();   // 重建会把相机对象全换掉：预览先收
    QString strErr;
    if (!m_hooks.fnRebuild(&strErr)) {
        QMessageBox::warning(this, QStringLiteral("重建失败"), strErr);
        return false;
    }
    return true;
}

void DeviceWindow::setStatus(QLabel* pLabel, const QString& strText, bool bError) {
    if (!pLabel) return;
    pLabel->setText(strText);
    pLabel->setStyleSheet(bError ? QStringLiteral("color: #d9534f;") : QString());   // 出错标红；其余跟主题
}

}
