// 20261027 ZJH P2-h2：存储与存图——系统设置页里的一节（见头文件；由 StorageSettingsDialog 改来）
#include "StorageSettingsPanel.h"
#include "PermGuard.h"       // 20261027 ZJH 评审 1：提交前再核「系统设置」能力
#include "PersistFooter.h"   // 20260927 ZJH storageBytesText：状态页与底栏同一个字节写法
#include "Theme.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>   // 20261021 ZJH HC13-P5：导出完成时窗口还在不在
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260927 ZJH 格式下拉：数据值是 ImageWriter 的格式名；文字带上本机实测（真 20 MP 图写 E 盘，bench20mp），选的人一眼知道代价
void fillFormats(QComboBox* p) {
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "BMP（无损、最快：20 MP 约 41 ms / 19 MB）"), QStringLiteral("bmp"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "TIFF LZW（无损压缩：约 132 ms / 4.5 MB）"), QStringLiteral("tiff lzw"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "TIFF（不压缩：约 44 ms / 19 MB）"), QStringLiteral("tiff"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "PNG（无损、慢：约 425 ms / 5 MB）"), QStringLiteral("png"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "JPEG（有损、小：约 40 ms / 3.8 MB）"), QStringLiteral("jpeg"));
}

// 20260930 ZJH P6f：存图方式的界面文字按枚举另译一份——vision::imageSaveModeLabel 是中文原文，它还进存储设置的审计摘要与落盘日志（留中文，裁定 P6-g）
QString imageSaveModeText(vision::ImageSaveMode m) {
    switch (m) {
    case vision::ImageSaveMode::Off:    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "不存图");
    case vision::ImageSaveMode::All:    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "全部存");
    case vision::ImageSaveMode::NgOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "只存 NG");
    case vision::ImageSaveMode::OkOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "只存 OK");
    case vision::ImageSaveMode::Sample: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "抽样");
    }
    return QString();
}

void fillModes(QComboBox* p) {
    for (vision::ImageSaveMode m : {vision::ImageSaveMode::Off, vision::ImageSaveMode::All, vision::ImageSaveMode::NgOnly,
                                    vision::ImageSaveMode::OkOnly, vision::ImageSaveMode::Sample}) {
        p->addItem(imageSaveModeText(m), QString::fromLatin1(vision::imageSaveModeName(m)));   // 数据是英文名，文字只上屏
    }
}

void selectData(QComboBox* p, const QString& strData) {
    const int n = p->findData(strData);
    p->setCurrentIndex(n >= 0 ? n : 0);
}

QLabel* dimLabel(const QString& strText, QWidget* pParent, QVector<QLabel*>* pList) {
    auto* p = new QLabel(strText, pParent);
    p->setTextFormat(Qt::PlainText);
    p->setWordWrap(true);
    p->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name()));
    pList->append(p);   // 20261027 ZJH 评审 3：记下，换主题时重新上色
    return p;
}

// 20261027 ZJH 评审 1：数据根这一格打了字没回车就走开（点别处、切窗口）——退回已生效的值，结果行说一句
QString rootNotCommittedText() {
    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "数据根目录没改：输完按回车（或用「浏览…」选）才算数");
}

constexpr int kColStation = 0;
constexpr int kColMode = 1;
constexpr int kColFmtNg = 2;
constexpr int kColFmtOk = 3;

}

StorageSettingsPanel::StorageSettingsPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("storageSettingsPanel"));
    auto* pLayout = new QVBoxLayout(this);

    // ---- 总体（标签页之上：总开关与数据根是「全都管」的两项）----
    m_pChkEnabled = new QCheckBox(tr("落盘：检测记录写进记录库，按下面的条件存图"), this);
    pLayout->addWidget(m_pChkEnabled);
    auto* pRowRoot = new QHBoxLayout;
    pRowRoot->addWidget(new QLabel(tr("数据根目录"), this));
    m_pEditRoot = new QLineEdit(this);
    m_pEditRoot->setObjectName(QStringLiteral("storageRoot"));
    m_pEditRoot->setPlaceholderText(tr("空 = 程序目录下的 data"));
    pRowRoot->addWidget(m_pEditRoot, 1);
    auto* pBtnBrowse = new QPushButton(tr("浏览…"), this);
    connect(pBtnBrowse, &QPushButton::clicked, this, [this] {
        // 20261027 ZJH 选文件框从页上弹（2 级）；选定即提交（同在框里改完）
        const QString strDir = QFileDialog::getExistingDirectory(this, tr("选数据根目录（建议独立的数据盘）"), m_pEditRoot->text());
        if (strDir.isEmpty()) return;
        m_pEditRoot->setText(QDir::toNativeSeparators(strDir));
        m_bRootCommit = true;   // 20261027 ZJH 选定 = 交数据根
        commitFromUi();
        m_bRootCommit = false;
    });
    pRowRoot->addWidget(pBtnBrowse);
    pLayout->addLayout(pRowRoot);
    pLayout->addWidget(dimLabel(tr("图放在 <数据根>/images/日期/工位/OK|NG，记录库是 <数据根>/db/records.sqlite。"
                                               "建议放独立的数据盘：与系统盘、文件夹回放读盘同盘会抢带宽。不能是盘根、不能是网络路径。改数据根重启后生效。"),
                                this, &m_vecDim));
    // 20261027 ZJH 一行结果：改动生效了 / 被拒的原因（原来是确定时弹告警框）
    m_pNote = new QLabel(this);
    m_pNote->setObjectName(QStringLiteral("storageNote"));
    m_pNote->setTextFormat(Qt::PlainText);
    m_pNote->setWordWrap(true);
    pLayout->addWidget(m_pNote);

    auto* pTabs = new QTabWidget(this);
    pLayout->addWidget(pTabs, 1);

    // ================= 存图 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        auto* pForm = new QFormLayout;
        m_pCmbMode = new QComboBox(pPage);
        fillModes(m_pCmbMode);
        pForm->addRow(tr("存图条件"), m_pCmbMode);
        auto* pRowSample = new QHBoxLayout;
        m_pSpinSample = new QSpinBox(pPage);
        m_pSpinSample->setRange(1, 1000000);
        m_pSpinSample->setPrefix(tr("每 "));
        m_pSpinSample->setSuffix(tr(" 件存 1 件"));
        m_pChkKeepNg = new QCheckBox(tr("NG 仍然全存"), pPage);
        pRowSample->addWidget(m_pSpinSample);
        pRowSample->addWidget(m_pChkKeepNg);
        pRowSample->addStretch(1);
        pForm->addRow(tr("抽样"), pRowSample);
        m_pCmbFmtNg = new QComboBox(pPage);
        fillFormats(m_pCmbFmtNg);
        pForm->addRow(tr("NG 图格式"), m_pCmbFmtNg);
        m_pCmbFmtOk = new QComboBox(pPage);
        fillFormats(m_pCmbFmtOk);
        pForm->addRow(tr("OK 图格式"), m_pCmbFmtOk);
        m_pSpinQuality = new QSpinBox(pPage);
        m_pSpinQuality->setRange(1, 100);
        pForm->addRow(tr("JPEG 质量"), m_pSpinQuality);
        pV->addLayout(pForm);
        pV->addWidget(dimLabel(tr("NG = 工位判不合格（停线 / 换型打断的那一轮只写记录不存图）。一条写图线程每秒约写 25 张 20 MP 的 BMP 或 JPEG——"
                                              "高节拍下「全部存」写不过来的会被拒，底栏「存图」格里有张数。立即生效。"),
                               pPage, &m_vecDim));
        pV->addWidget(new QLabel(tr("按工位覆盖（按工位名，对所有方案里同名的工位都生效）"), pPage));
        m_pTblOverrides = new QTableWidget(pPage);
        m_pTblOverrides->setColumnCount(4);
        m_pTblOverrides->setHorizontalHeaderLabels({tr("工位"), tr("存图条件"), tr("NG 格式"), tr("OK 格式")});
        m_pTblOverrides->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20260927 ZJH 不用 ResizeToContents（记忆：逐项 setItem 时 O(n²) 卡死）
        m_pTblOverrides->horizontalHeader()->setStretchLastSection(true);   // 20260927 ZJH 截图复核：末列铺满，表头右端不留一截空白
        m_pTblOverrides->verticalHeader()->hide();
        pV->addWidget(m_pTblOverrides, 1);
        pTabs->addTab(pPage, tr("存图"));
    }

    // ================= 磁盘与清理 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        auto* pForm = new QFormLayout;
        m_pSpinMaxGB = new QDoubleSpinBox(pPage);
        m_pSpinMaxGB->setRange(0.0, 1.0e6);
        m_pSpinMaxGB->setDecimals(1);
        m_pSpinMaxGB->setSuffix(QStringLiteral(" GB"));
        m_pSpinMaxGB->setSpecialValueText(tr("不限"));
        pForm->addRow(tr("图占用上限"), m_pSpinMaxGB);
        m_pSpinMinFreeGB = new QDoubleSpinBox(pPage);
        m_pSpinMinFreeGB->setRange(0.0, 1.0e5);
        m_pSpinMinFreeGB->setDecimals(1);
        m_pSpinMinFreeGB->setSuffix(QStringLiteral(" GB"));
        m_pSpinMinFreeGB->setSpecialValueText(tr("不查"));
        pForm->addRow(tr("数据盘至少留"), m_pSpinMinFreeGB);
        const auto daySpin = [pPage]() {
            auto* p = new QSpinBox(pPage);
            p->setRange(0, 3650);
            p->setSuffix(tr(" 天"));
            p->setSpecialValueText(tr("不按天删"));
            return p;
        };
        m_pSpinOkDays = daySpin();
        m_pSpinOkDays->setObjectName(QStringLiteral("storageOkDays"));
        pForm->addRow(tr("OK 图留"), m_pSpinOkDays);
        m_pSpinNgDays = daySpin();
        m_pSpinNgDays->setObjectName(QStringLiteral("storageNgDays"));
        pForm->addRow(tr("NG 图留"), m_pSpinNgDays);
        m_pSpinNgKeepMin = daySpin();
        m_pSpinNgKeepMin->setSpecialValueText(tr("不保底"));
        pForm->addRow(tr("NG 至少留（按容量删也不越过）"), m_pSpinNgKeepMin);
        auto* pRowFull = new QHBoxLayout;
        m_pRadRoll = new QRadioButton(tr("滚动删最旧的（先删回放与 OK，再删够老的 NG）"), pPage);
        m_pRadStop = new QRadioButton(tr("停止存图并报警"), pPage);
        auto* pGroup = new QButtonGroup(pPage);
        pGroup->addButton(m_pRadRoll);
        pGroup->addButton(m_pRadStop);
        m_pRadRoll->setChecked(true);
        pRowFull->addWidget(m_pRadRoll);
        pRowFull->addWidget(m_pRadStop);
        pRowFull->addStretch(1);
        pForm->addRow(tr("到上限或剩余不足时"), pRowFull);
        pV->addLayout(pForm);
        m_pChkSimulated = new QCheckBox(tr("模拟相机 / 文件夹回放 / 文件来源的工位也落盘（图进 images_replay，容量不够时最先删）"), pPage);
        pV->addWidget(m_pChkSimulated);
        auto* pRowK = new QHBoxLayout;
        pRowK->addWidget(new QLabel(tr("每台相机最多同时在写"), pPage));
        m_pSpinInFlight = new QSpinBox(pPage);
        m_pSpinInFlight->setRange(1, 16);
        m_pSpinInFlight->setSuffix(tr(" 张"));
        pRowK->addWidget(m_pSpinInFlight);
        pRowK->addStretch(1);
        pV->addLayout(pRowK);
        pV->addWidget(dimLabel(tr("按天删：「留 N 天」= 今天与之前的 N-1 天。剩余不足时绝不删 NG——剩余可能是别的程序占的，不拿证据去换；"
                                              "删完仍不够就停止存图并报警。系统日期可疑（比上次见到的晚很多天）时按天清理自动暂停，到「状态」页确认后恢复。"
                                              "每台相机在写的张数会从相机的像素池里扣块，改了要重启软件才生效；其余立即生效。"),
                               pPage, &m_vecDim));
        pV->addStretch(1);
        pTabs->addTab(pPage, tr("磁盘与清理"));
    }

    // ================= 记录与导出 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        auto* pRowRec = new QHBoxLayout;
        m_pChkRecords = new QCheckBox(tr("写记录库，保留"), pPage);
        m_pSpinRecordDays = new QSpinBox(pPage);
        m_pSpinRecordDays->setRange(0, 3650);
        m_pSpinRecordDays->setSuffix(tr(" 天"));
        m_pSpinRecordDays->setSpecialValueText(tr("一直留"));
        pRowRec->addWidget(m_pChkRecords);
        pRowRec->addWidget(m_pSpinRecordDays);
        pRowRec->addStretch(1);
        pV->addLayout(pRowRec);
        pV->addWidget(dimLabel(tr("每次检测一行：时刻、工位、方案、件号、判定、耗时、图路径与图的去向（已存 / 被拒 / 写失败 / 已清理 / 停存）、"
                                              "全部检查项与没通过的节点及原因。每行约 1 KB，10 件/秒一天约 0.9 GB（不算进图的上限）。立即生效。"),
                               pPage, &m_vecDim));
        auto* pRowExp = new QHBoxLayout;
        m_pDateFrom = new QDateEdit(QDate::currentDate(), pPage);
        m_pDateFrom->setCalendarPopup(true);
        m_pDateFrom->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        m_pDateTo = new QDateEdit(QDate::currentDate(), pPage);
        m_pDateTo->setCalendarPopup(true);
        m_pDateTo->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        m_pCmbExportStation = new QComboBox(pPage);
        m_pBtnExport = new QPushButton(tr("导出 CSV…"), pPage);
        m_pBtnExport->hide();   // 20260927 ZJH 组合根注入了导出函数才显示
        pRowExp->addWidget(new QLabel(tr("从"), pPage));
        pRowExp->addWidget(m_pDateFrom);
        pRowExp->addWidget(new QLabel(tr("到"), pPage));
        pRowExp->addWidget(m_pDateTo);
        pRowExp->addWidget(m_pCmbExportStation);
        pRowExp->addWidget(m_pBtnExport);
        pRowExp->addStretch(1);
        pV->addLayout(pRowExp);
        m_pLblExport = new QLabel(pPage);
        m_pLblExport->setTextFormat(Qt::PlainText);
        m_pLblExport->setWordWrap(true);
        m_pLblExport->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pV->addWidget(m_pLblExport);
        connect(m_pBtnExport, &QPushButton::clicked, this, [this] {
            if (!m_fnExport) return;
            const QDate dFrom = m_pDateFrom->date();
            const QDate dTo = m_pDateTo->date();
            if (dFrom > dTo) {
                m_pLblExport->setText(tr("起始日期晚于结束日期"));
                return;
            }
            const QString strStation = m_pCmbExportStation->currentData().toString();
            const QString strDefault = QDir::home().filePath(QStringLiteral("quartz_records_%1_%2%3.csv")
                                                                 .arg(dFrom.toString(QStringLiteral("yyyyMMdd")), dTo.toString(QStringLiteral("yyyyMMdd")),
                                                                      strStation.isEmpty() ? QString() : QLatin1Char('_') + strStation));
            const QString strFile = QFileDialog::getSaveFileName(this, tr("导出检测记录"), strDefault, QStringLiteral("CSV (*.csv)"));
            if (strFile.isEmpty()) return;
            startExport(dFrom, dTo, strStation, strFile);   // 20261021 ZJH HC13-P5：后台导出（原来在这里同步做、窗口卡住）
        });
        pV->addStretch(1);
        pTabs->addTab(pPage, tr("记录与导出"));
    }

    // ================= 状态 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        m_pLblStatus = new QLabel(tr("（出口没有接上）"), pPage);
        m_pLblStatus->setTextFormat(Qt::PlainText);
        m_pLblStatus->setWordWrap(true);
        m_pLblStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_pLblStatus->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        pV->addWidget(m_pLblStatus, 1);
        auto* pRowBtn = new QHBoxLayout;
        m_pBtnOpenDir = new QPushButton(tr("打开存图目录"), pPage);
        connect(m_pBtnOpenDir, &QPushButton::clicked, this, [this] {
            if (m_strStatusRoot.isEmpty()) return;
            const QString strImages = m_strStatusRoot + QStringLiteral("/images");
            QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(strImages).exists() ? strImages : m_strStatusRoot));
        });
        m_pBtnResume = new QPushButton(tr("确认日期无误，恢复按天清理"), pPage);
        m_pBtnResume->hide();
        connect(m_pBtnResume, &QPushButton::clicked, this, [this] {
            if (!m_fnResume) return;
            const auto btn = QMessageBox::question(this, tr("恢复按天清理"),
                                                   tr("按天清理是因为系统日期可疑才暂停的。确认电脑的日期时间正确吗？\n"
                                                                  "恢复后，早于保留天数的图与记录会在下一轮被删掉。"),
                                                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (btn != QMessageBox::Yes) return;
            m_fnResume();
            refreshStatus();
        });
        pRowBtn->addWidget(m_pBtnOpenDir);
        pRowBtn->addWidget(m_pBtnResume);
        pRowBtn->addStretch(1);
        pV->addLayout(pRowBtn);
        pTabs->addTab(pPage, tr("状态"));
    }

    // 20261027 ZJH P2-h2：改一项就提交。数字框关掉逐键跟踪——打「30」不会先按「3」提交一次（回车 / 离开才算改完）；
    // 评审 2：上下箭头 / 长按每步都发改动——停手 0.4 s 才交（回车 / 离开当场交），连按七下只交一次、只问一次
    m_pSpinTimer = new QTimer(this);
    m_pSpinTimer->setSingleShot(true);
    m_pSpinTimer->setInterval(400);
    connect(m_pSpinTimer, &QTimer::timeout, this, [this] { commitFromUi(); });
    const auto flushSpin = [this] {   // 20261027 ZJH 回车 / 离开：排着的当场交
        if (!m_pSpinTimer->isActive()) return;
        m_pSpinTimer->stop();
        commitFromUi();
    };
    for (QSpinBox* p : {m_pSpinInFlight, m_pSpinSample, m_pSpinQuality, m_pSpinOkDays, m_pSpinNgDays, m_pSpinNgKeepMin, m_pSpinRecordDays}) {
        p->setKeyboardTracking(false);
        connect(p, qOverload<int>(&QSpinBox::valueChanged), this, [this] { if (!m_bFilling) m_pSpinTimer->start(); });
        connect(p, &QSpinBox::editingFinished, this, flushSpin);
        guardWheel(p);
    }
    for (QDoubleSpinBox* p : {m_pSpinMaxGB, m_pSpinMinFreeGB}) {
        p->setKeyboardTracking(false);
        connect(p, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { if (!m_bFilling) m_pSpinTimer->start(); });
        connect(p, &QDoubleSpinBox::editingFinished, this, flushSpin);
        guardWheel(p);
    }
    for (QCheckBox* p : {m_pChkEnabled, m_pChkSimulated, m_pChkKeepNg, m_pChkRecords}) {
        connect(p, &QCheckBox::toggled, this, [this] { commitFromUi(); });
    }
    for (QComboBox* p : {m_pCmbMode, m_pCmbFmtNg, m_pCmbFmtOk}) {
        connect(p, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });
        guardWheel(p);
    }
    connect(m_pRadStop, &QRadioButton::toggled, this, [this] { commitFromUi(); });   // 20261027 ZJH 两颗互斥：只接一颗（另一颗跟着翻）
    // 20261027 ZJH 评审 1：数据根回车才交（浏览选定也算）；打了字没回车就走开 = 不算（失焦、切窗口、页被收起都会发 editingFinished）
    connect(m_pEditRoot, &QLineEdit::returnPressed, this, [this] {
        m_bRootCommit = true;
        commitFromUi();
        m_bRootCommit = false;
    });
    connect(m_pEditRoot, &QLineEdit::editingFinished, this, [this] {
        if (m_bFilling || QDir::fromNativeSeparators(m_pEditRoot->text().trimmed()) == m_cfgApplied.strDataRoot) return;   // 20261027 ZJH 回车交过了 / 没动
        const QSignalBlocker block(m_pEditRoot);
        m_pEditRoot->setText(QDir::toNativeSeparators(m_cfgApplied.strDataRoot));
        setNote(rootNotCommittedText(), false);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { restyle(); });   // 20261027 ZJH 评审 3：常驻页要跟主题
    m_pTimer = new QTimer(this);
    m_pTimer->setInterval(1000);
    connect(m_pTimer, &QTimer::timeout, this, &StorageSettingsPanel::refreshStatus);
    fill(m_cfgApplied);   // 20261027 ZJH 没接来源之前按缺省配置摆着
}

void StorageSettingsPanel::setSourceFn(std::function<vision::StorageConfig()> fnConfig, std::function<QStringList()> fnStations) {
    m_fnConfig = std::move(fnConfig);
    m_fnStations = std::move(fnStations);
}

void StorageSettingsPanel::setCommitFn(CommitFn fn) { m_fnCommit = std::move(fn); }

bool StorageSettingsPanel::eventFilter(QObject* pObj, QEvent* pEvent) {
    // 20261027 ZJH 评审 2：数字框 / 下拉缺省吃滚轮——鼠标在页上滚过就改了值、当场落盘。没拿焦点的不吃（点进去之后滚轮照旧能调）
    if (pEvent->type() == QEvent::Wheel) {
        if (auto* pW = qobject_cast<QWidget*>(pObj); pW && !pW->hasFocus()) {
            pEvent->ignore();
            return true;
        }
    }
    return QWidget::eventFilter(pObj, pEvent);
}

void StorageSettingsPanel::guardWheel(QWidget* p) {
    p->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 滚轮不再给焦点
    p->installEventFilter(this);
}

void StorageSettingsPanel::restyle() {
    const QString strDim = QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name());
    for (QLabel* p : m_vecDim) p->setStyleSheet(strDim);
    setNote(m_pNote->text(), m_bNoteBad);
}

void StorageSettingsPanel::discardPending() {
    if (m_bCommitting) return;   // 20261027 ZJH 确认框开着：那一次自己收尾（不确认 = 退回；降权时上面的框被收掉也是不确认）
    m_pSpinTimer->stop();        // 20261027 ZJH 排着的数字不交
    revertUi();                  // 20261027 ZJH 界面回已生效的那一份——之后收页那一下的失焦就没东西可交
}

void StorageSettingsPanel::reload() {
    if (m_bCommitting) return;   // 20261027 ZJH 确认框开着时别重填（提交完会按结果填）
    m_pSpinTimer->stop();        // 20261027 ZJH 重填：排着的数字作废（重读的就是此刻生效的）
    m_cfgApplied = m_fnConfig ? m_fnConfig() : vision::StorageConfig();   // 20261027 ZJH 此刻生效的那一份
    m_lstStations = m_fnStations ? m_fnStations() : QStringList();         // 20261027 ZJH 当前方案的工位（方案可能换过）
    {
        const QSignalBlocker block(m_pCmbExportStation);
        const QString strKeep = m_pCmbExportStation->currentData().toString();   // 20261027 ZJH 导出选的工位尽量留着
        m_pCmbExportStation->clear();
        m_pCmbExportStation->addItem(tr("全部工位"), QString());
        for (const QString& strSt : m_lstStations) m_pCmbExportStation->addItem(strSt, strSt);
        selectData(m_pCmbExportStation, strKeep);
    }
    if (!m_bExporting) {
        // 20261027 ZJH 评审 3：常驻页开机就建好——导出的起止日期每次打开回到今天、上一次的导出结果不留（7×24 开着一周，缺省区间还是开机那天）
        m_pDateFrom->setDate(QDate::currentDate());
        m_pDateTo->setDate(QDate::currentDate());
        m_pLblExport->clear();
    }
    fill(m_cfgApplied);
    setNote(QString(), false);
    refreshStatus();
}

void StorageSettingsPanel::fill(const vision::StorageConfig& cfg) {
    m_bFilling = true;   // 20261027 ZJH 下面每个 set 都会发改动信号：这期间不算人改的
    m_pChkEnabled->setChecked(cfg.bEnabled);
    m_pEditRoot->setText(QDir::toNativeSeparators(cfg.strDataRoot));
    m_pChkSimulated->setChecked(cfg.bIncludeSimulated);
    m_pSpinInFlight->setValue(cfg.nInFlightPerCamera);
    selectData(m_pCmbMode, QString::fromLatin1(vision::imageSaveModeName(cfg.images.mode)));
    m_pSpinSample->setValue(cfg.images.nSampleEvery);
    m_pChkKeepNg->setChecked(cfg.images.bSampleKeepNg);
    selectData(m_pCmbFmtNg, cfg.images.strFormatNg);
    selectData(m_pCmbFmtOk, cfg.images.strFormatOk);
    m_pSpinQuality->setValue(cfg.images.nJpegQuality);
    m_pSpinMaxGB->setValue(cfg.disk.dMaxGB);
    m_pSpinMinFreeGB->setValue(cfg.disk.dMinFreeGB);
    m_pSpinOkDays->setValue(cfg.disk.nOkDays);
    m_pSpinNgDays->setValue(cfg.disk.nNgDays);
    m_pSpinNgKeepMin->setValue(cfg.disk.nNgKeepMinDays);
    (cfg.disk.whenFull == vision::DiskFullAction::Stop ? m_pRadStop : m_pRadRoll)->setChecked(true);
    m_pChkRecords->setChecked(cfg.bRecords);
    m_pSpinRecordDays->setValue(cfg.nRecordDays);
    // ---- 按工位覆盖：行 = 当前方案的工位 + 配置里有覆盖的别的工位名 ----
    QStringList lstRows = m_lstStations;
    for (auto it = cfg.stationOverrides.constBegin(); it != cfg.stationOverrides.constEnd(); ++it) {
        if (!lstRows.contains(it.key())) lstRows << it.key();
    }
    if (lstRows == m_lstOvRows) {
        // 20261027 ZJH 行没变（退回、提交后重填多半如此）：格内下拉原地改选中——不能删了重建：退回可能正是某个格内下拉自己的信号引出来的，删发信号的那个会崩
        for (int r = 0; r < lstRows.size(); ++r) {
            const QJsonObject oOv = cfg.stationOverrides.value(lstRows[r]);
            const QStringList lstKeys = {QString(), QStringLiteral("mode"), QStringLiteral("formatNg"), QStringLiteral("formatOk")};   // 下标 = 列
            for (int c : {kColMode, kColFmtNg, kColFmtOk}) {
                if (auto* pCmb = qobject_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, c))) {
                    const QSignalBlocker block(pCmb);   // 20261027 ZJH 原地改不发信号
                    selectData(pCmb, oOv.value(lstKeys[c]).toString());
                }
            }
        }
        m_bFilling = false;
        m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：填完那一刻的读数
        syncEnables();
        return;
    }
    if (m_bCommitting) {
        // 20261027 ZJH 行变了、又正处在提交里（某个控件的信号还没返回）：重建排到下一拍（同上：不在发信号的控件底下删它）
        const vision::StorageConfig cfgLater = cfg;
        QTimer::singleShot(0, this, [this, cfgLater] { fill(cfgLater); });
        m_bFilling = false;
        syncEnables();
        return;
    }
    m_lstOvRows = lstRows;
    m_pTblOverrides->clearContents();   // 20261027 ZJH 旧的格内下拉随之删掉
    m_pTblOverrides->setRowCount(static_cast<int>(lstRows.size()));   // 20260929 ZJH 表格行数是 int；工位数个位到十位
    for (int r = 0; r < lstRows.size(); ++r) {
        const QString& strSt = lstRows[r];
        auto* pItem = new QTableWidgetItem(strSt);
        pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);
        if (!m_lstStations.contains(strSt)) pItem->setToolTip(tr("不在当前方案里（别的方案有这个工位名）"));
        m_pTblOverrides->setItem(r, kColStation, pItem);
        const QJsonObject oOv = cfg.stationOverrides.value(strSt);
        auto* pMode = new QComboBox(m_pTblOverrides);
        pMode->addItem(tr("跟随缺省"), QString());
        fillModes(pMode);
        selectData(pMode, oOv.value(QStringLiteral("mode")).toString());
        connect(pMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });
        guardWheel(pMode);   // 20261027 ZJH 评审 2：覆盖表里的下拉被滚轮扫过不改值
        m_pTblOverrides->setCellWidget(r, kColMode, pMode);
        for (int c : {kColFmtNg, kColFmtOk}) {
            auto* pFmt = new QComboBox(m_pTblOverrides);
            pFmt->addItem(tr("跟随缺省"), QString());
            fillFormats(pFmt);
            selectData(pFmt, oOv.value(c == kColFmtNg ? QStringLiteral("formatNg") : QStringLiteral("formatOk")).toString());
            connect(pFmt, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });
            guardWheel(pFmt);
            m_pTblOverrides->setCellWidget(r, c, pFmt);
        }
    }
    m_pTblOverrides->resizeColumnsToContents();   // 20260927 ZJH 填完量一次（记忆 qt-tablewidget-resize-to-contents-hang 的做法）
    m_bFilling = false;
    m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：填完那一刻的读数
    syncEnables();
}

void StorageSettingsPanel::revertUi() { fill(m_cfgApplied); }

QString StorageSettingsPanel::note() const { return m_pNote->text(); }

void StorageSettingsPanel::setNote(const QString& strText, bool bBad) {
    m_bNoteBad = bBad;   // 20261027 ZJH 换主题时按它重新上色
    m_pNote->setText(strText);
    m_pNote->setStyleSheet(bBad ? QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()) : QString());   // 20261027 ZJH 同配方页：坏消息红字
    m_pNote->setVisible(!strText.isEmpty());
}

void StorageSettingsPanel::commitFromUi() {
    if (m_bFilling) return;   // 20261027 ZJH 程序在填界面
    if (m_bCommitting) {      // 20261027 ZJH 确认框开着时又有控件改完（失焦）：提交完再看一次
        m_bAgain = true;
        return;
    }
    syncEnables();
    // 20261027 ZJH 评审 1：此刻还得有「系统设置」能力（闲置退回操作员、注销那一拍，控件失焦也会走到这里）——没有就退回、不交
    if (!PermGuard::instance().can(Capability::SystemSettings)) {
        m_pSpinTimer->stop();
        revertUi();
        return;
    }
    const vision::StorageConfig c = result();
    if (c.toJson() == m_cfgApplied.toJson()) return;   // 20261027 ZJH 没变（例如点了同一项）
    m_bCommitting = true;
    // 20260927 ZJH 数据根先校验（空 = 缺省，交给出口解析；非空要是个合法的本机子目录）。20261027 ZJH 只在它变了时查（别的项改动不被一个老值拦住）
    bool bOk = true;
    if (c.strDataRoot != m_cfgApplied.strDataRoot && !c.strDataRoot.isEmpty()) {
        QString strErr;
        if (!vision::StorageConfig::validateDataRoot(QDir::cleanPath(c.strDataRoot), &strErr)) {
            setNote(tr("数据根目录没改：%1").arg(strErr), true);
            bOk = false;
        }
    }
    // 20260927 ZJH 更激进的改动（会让下一轮清理删得更多）：先把预估摆出来，二次确认（评审 v2 R19）。20261027 ZJH 确认框从页上弹（2 级）
    if (bOk) {
        const QStringList lstMore = vision::StorageConfig::moreAggressiveChanges(m_cfgApplied, c);
        if (!lstMore.isEmpty()) {
            QString strMsg = tr("这些改动会让清理删得更多：\n· %1").arg(lstMore.join(QStringLiteral("\n· ")));
            if (m_fnPreview) strMsg += tr("\n\n按新设置，下一轮清理预计：%1").arg(m_fnPreview(c));
            strMsg += tr("\n\n删掉的图找不回来。确定要改吗？");
            const auto btn = QMessageBox::warning(this, tr("确认清理设置"), strMsg, QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (btn != QMessageBox::Yes) {
                setNote(tr("清理设置没改"), false);
                bOk = false;
            }
        }
    }
    // 20261027 ZJH 交组合根：保存 + 审计 + 生效
    if (bOk && !PermGuard::instance().can(Capability::SystemSettings)) bOk = false;   // 20261027 ZJH 评审 1：确认框开着时换了人（闲置降权）：不交
    if (bOk) {
        QString strMsg;
        if (!m_fnCommit) {
            setNote(tr("没接上存储设置的保存"), true);
            bOk = false;
        } else if (!m_fnCommit(c, m_cfgApplied, &strMsg)) {
            setNote(tr("保存失败：%1").arg(strMsg), true);
            bOk = false;
        } else {
            m_cfgApplied = c;   // 20261027 ZJH 生效了：之后的「更激进」按它比
            m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：此刻控件的读数就是「人看见的已生效」
            setNote(strMsg, false);
            emit committed(strMsg);
        }
    }
    if (!bOk) revertUi();   // 20261027 ZJH 没过：界面退回已生效的那一份（不留一个「看着改了、其实没生效」的值）
    m_bCommitting = false;
    if (m_bAgain) {   // 20261027 ZJH 确认框开着时别的控件改完了：再看一次（被退回的话没变化，直接返回）
        m_bAgain = false;
        commitFromUi();
    }
}

void StorageSettingsPanel::syncEnables() {
    const bool bSample = m_pCmbMode->currentData().toString() == QStringLiteral("sample");
    m_pSpinSample->setEnabled(bSample);
    m_pChkKeepNg->setEnabled(bSample);
    m_pSpinRecordDays->setEnabled(m_pChkRecords->isChecked());
}

void StorageSettingsPanel::setStatusFn(std::function<vision::PersistStatus()> fn) {
    m_fnStatus = std::move(fn);
    refreshStatus();
    if (m_fnStatus && isVisible()) m_pTimer->start();
}

void StorageSettingsPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refreshStatus();
    if (m_fnStatus) m_pTimer->start();   // 20261027 ZJH 露着才每秒刷（原来是对话框开着就刷）
}

void StorageSettingsPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pTimer->stop();
}

void StorageSettingsPanel::setPreviewFn(std::function<QString(const vision::StorageConfig&)> fn) { m_fnPreview = std::move(fn); }

void StorageSettingsPanel::setResumeRetentionFn(std::function<void()> fn) { m_fnResume = std::move(fn); }

StorageSettingsPanel::~StorageSettingsPanel() {
    // 20261021 ZJH HC13-P5：还在导出（随主窗口一起析构的那种）——等导出线程做完；它的完成回调经 QPointer 投递，本对象没了就不执行
    if (m_threadExport.joinable()) m_threadExport.join();
}

void StorageSettingsPanel::startExport(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile) {
    if (m_bExporting || !m_fnExport) return;      // 20261021 ZJH 已在导出 / 没接
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 上一次的线程（早已做完）收掉
    m_bExporting = true;                          // 20261021 ZJH 导出中
    m_pBtnExport->setEnabled(false);              // 20261021 ZJH 不重复点
    m_pLblExport->setText(tr("正在导出…"));       // 20261021 ZJH 告诉人在做（20261027 ZJH 离开这一页照样导，回来看结果）
    const ExportFn fn = m_fnExport;               // 20261021 ZJH 按值带进线程（导出只读库、写文件，不碰界面对象）
    QPointer<StorageSettingsPanel> pSelf(this);   // 20261021 ZJH 完成时窗口还在不在
    m_threadExport = std::thread([fn, dFrom, dTo, strStation, strFile, pSelf] {
        QString strErr;   // 20261021 ZJH 失败原因
        int nRows = 0;    // 20261021 ZJH 导出行数
        bool bOk = false; // 20261021 ZJH 成没成
        try {
            bOk = fn(dFrom, dTo, strStation, strFile, &strErr, &nRows);
        } catch (...) {
            strErr = QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "导出时出了异常");   // 20261021 ZJH 评审 B-m8：上屏的原因要译（translate 工作线程上也能用）
        }
        // 20261021 ZJH 回界面线程收尾（窗口没了就什么都不做：QPointer 在投递那一刻判）
        QMetaObject::invokeMethod(qApp, [pSelf, bOk, strFile, strErr, nRows] {
            if (pSelf) pSelf->finishExport(bOk, strFile, strErr, nRows);
        }, Qt::QueuedConnection);
    });
}

void StorageSettingsPanel::finishExport(bool bOk, const QString& strFile, const QString& strErr, int nRows) {
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 线程此刻已经投递完、在退出
    m_bExporting = false;                        // 20261021 ZJH 导完了
    m_pBtnExport->setEnabled(true);
    m_pLblExport->setText(bOk ? tr("已导出 %1 行：%2").arg(nRows).arg(QDir::toNativeSeparators(strFile))
                              : tr("导出失败：%1").arg(strErr));
}

void StorageSettingsPanel::setExportFn(ExportFn fn) {
    m_fnExport = std::move(fn);
    m_pBtnExport->setVisible(m_fnExport != nullptr);
}

void StorageSettingsPanel::refreshStatus() {
    if (!m_fnStatus) return;
    const vision::PersistStatus st = m_fnStatus();
    m_strStatusRoot = st.strDataRoot;
    const PersistChip chip = persistChipOf(st);
    m_pLblStatus->setText(chip.strText + QStringLiteral("\n\n") + chip.strTip);
    m_pBtnOpenDir->setEnabled(!m_strStatusRoot.isEmpty());
    m_pBtnResume->setVisible(st.bRetentionPaused && m_fnResume != nullptr);
}

vision::StorageConfig StorageSettingsPanel::result() const {
    // 20261027 ZJH 评审 5：逐项——控件读数与填完时一样（人没动）就取已生效的原值，动过的取控件的
    const vision::StorageConfig w = widgetConfig();
    const vision::StorageConfig& s = m_cfgShown;
    const vision::StorageConfig& a = m_cfgApplied;
    vision::StorageConfig c = a;   // 20260927 ZJH 从已生效的值出发：界面上没有的键（extra、覆盖里的抽样数等）原样带着
    const auto pick = [](const auto& wv, const auto& sv, const auto& av) { return wv == sv ? av : wv; };
    c.bEnabled = pick(w.bEnabled, s.bEnabled, a.bEnabled);
    c.strDataRoot = m_bRootCommit ? w.strDataRoot : a.strDataRoot;   // 20261027 ZJH 评审 1：数据根只在回车 / 浏览时交
    c.bIncludeSimulated = pick(w.bIncludeSimulated, s.bIncludeSimulated, a.bIncludeSimulated);
    c.nInFlightPerCamera = pick(w.nInFlightPerCamera, s.nInFlightPerCamera, a.nInFlightPerCamera);
    c.images.mode = pick(w.images.mode, s.images.mode, a.images.mode);
    c.images.nSampleEvery = pick(w.images.nSampleEvery, s.images.nSampleEvery, a.images.nSampleEvery);
    c.images.bSampleKeepNg = pick(w.images.bSampleKeepNg, s.images.bSampleKeepNg, a.images.bSampleKeepNg);
    c.images.strFormatNg = pick(w.images.strFormatNg, s.images.strFormatNg, a.images.strFormatNg);
    c.images.strFormatOk = pick(w.images.strFormatOk, s.images.strFormatOk, a.images.strFormatOk);
    c.images.nJpegQuality = pick(w.images.nJpegQuality, s.images.nJpegQuality, a.images.nJpegQuality);
    c.disk.dMaxGB = pick(w.disk.dMaxGB, s.disk.dMaxGB, a.disk.dMaxGB);
    c.disk.dMinFreeGB = pick(w.disk.dMinFreeGB, s.disk.dMinFreeGB, a.disk.dMinFreeGB);
    c.disk.nOkDays = pick(w.disk.nOkDays, s.disk.nOkDays, a.disk.nOkDays);
    c.disk.nNgDays = pick(w.disk.nNgDays, s.disk.nNgDays, a.disk.nNgDays);
    c.disk.nNgKeepMinDays = pick(w.disk.nNgKeepMinDays, s.disk.nNgKeepMinDays, a.disk.nNgKeepMinDays);
    c.disk.whenFull = pick(w.disk.whenFull, s.disk.whenFull, a.disk.whenFull);
    c.bRecords = pick(w.bRecords, s.bRecords, a.bRecords);
    c.nRecordDays = pick(w.nRecordDays, s.nRecordDays, a.nRecordDays);
    // 20261027 ZJH 按工位覆盖：每个工位的三个键各比一次（表里只管三列；覆盖里别的键原样留着）
    QStringList lstSt = w.stationOverrides.keys();
    for (const QString& k : s.stationOverrides.keys()) if (!lstSt.contains(k)) lstSt << k;
    for (const QString& strSt : lstSt) {
        QJsonObject o = a.stationOverrides.value(strSt);
        const QJsonObject ow = w.stationOverrides.value(strSt);
        const QJsonObject os = s.stationOverrides.value(strSt);
        for (const QString& strKey : {QStringLiteral("mode"), QStringLiteral("formatNg"), QStringLiteral("formatOk")}) {
            if (ow.value(strKey) == os.value(strKey)) continue;   // 20261027 ZJH 人没动：原值（含没有）留着
            if (ow.contains(strKey)) o.insert(strKey, ow.value(strKey));
            else o.remove(strKey);
        }
        if (o.isEmpty()) c.stationOverrides.remove(strSt);
        else c.stationOverrides.insert(strSt, o);
    }
    return c;
}

vision::StorageConfig StorageSettingsPanel::widgetConfig() const {
    vision::StorageConfig c = m_cfgApplied;   // 20261027 ZJH 控件原样读数（界面上没有的键从已生效的带着，只为凑一份完整的配置）
    c.bEnabled = m_pChkEnabled->isChecked();
    c.strDataRoot = QDir::fromNativeSeparators(m_pEditRoot->text().trimmed());
    c.bIncludeSimulated = m_pChkSimulated->isChecked();
    c.nInFlightPerCamera = m_pSpinInFlight->value();
    vision::imageSaveModeFromName(m_pCmbMode->currentData().toString(), &c.images.mode);
    c.images.nSampleEvery = m_pSpinSample->value();
    c.images.bSampleKeepNg = m_pChkKeepNg->isChecked();
    c.images.strFormatNg = m_pCmbFmtNg->currentData().toString();
    c.images.strFormatOk = m_pCmbFmtOk->currentData().toString();
    c.images.nJpegQuality = m_pSpinQuality->value();
    for (int r = 0; r < m_pTblOverrides->rowCount(); ++r) {
        const QTableWidgetItem* pSt = m_pTblOverrides->item(r, kColStation);
        if (!pSt) continue;   // 20261027 ZJH 重填当中
        const QString strSt = pSt->text();
        QJsonObject o = c.stationOverrides.value(strSt);   // 20260927 ZJH 表里只管三列；覆盖里别的键（sampleEvery 等）原样留着
        const auto setKey = [&o](const QString& strKey, const QString& strVal) {
            if (strVal.isEmpty()) o.remove(strKey);
            else o.insert(strKey, strVal);
        };
        const auto cellData = [this, r](int nCol) {
            const auto* pCmb = qobject_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, nCol));
            return pCmb ? pCmb->currentData().toString() : QString();
        };
        setKey(QStringLiteral("mode"), cellData(kColMode));
        setKey(QStringLiteral("formatNg"), cellData(kColFmtNg));
        setKey(QStringLiteral("formatOk"), cellData(kColFmtOk));
        if (o.isEmpty()) c.stationOverrides.remove(strSt);
        else c.stationOverrides.insert(strSt, o);
    }
    c.disk.dMaxGB = m_pSpinMaxGB->value();
    c.disk.dMinFreeGB = m_pSpinMinFreeGB->value();
    c.disk.nOkDays = m_pSpinOkDays->value();
    c.disk.nNgDays = m_pSpinNgDays->value();
    c.disk.nNgKeepMinDays = m_pSpinNgKeepMin->value();
    c.disk.whenFull = m_pRadStop->isChecked() ? vision::DiskFullAction::Stop : vision::DiskFullAction::Roll;
    c.bRecords = m_pChkRecords->isChecked();
    c.nRecordDays = m_pSpinRecordDays->value();
    return c;
}

}
