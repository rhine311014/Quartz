#include "StorageSettingsDialog.h"
#include "PersistFooter.h"   // 20260927 ZJH storageBytesText：状态页与底栏同一个字节写法
#include "Theme.h"
#include <QApplication>   // 20260927 ZJH 导出时的等待光标
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDialogButtonBox>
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
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260927 ZJH 格式下拉：数据值是 ImageWriter 的格式名；文字带上本机实测（真 20 MP 图写 E 盘，bench20mp），选的人一眼知道代价
void fillFormats(QComboBox* p) {
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "BMP（无损、最快：20 MP 约 41 ms / 19 MB）"), QStringLiteral("bmp"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "TIFF LZW（无损压缩：约 132 ms / 4.5 MB）"), QStringLiteral("tiff lzw"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "TIFF（不压缩：约 44 ms / 19 MB）"), QStringLiteral("tiff"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "PNG（无损、慢：约 425 ms / 5 MB）"), QStringLiteral("png"));
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "JPEG（有损、小：约 40 ms / 3.8 MB）"), QStringLiteral("jpeg"));
}

// 20260930 ZJH P6f：存图方式的界面文字按枚举另译一份——vision::imageSaveModeLabel 是中文原文，它还进存储设置的审计摘要与落盘日志（留中文，裁定 P6-g）
QString imageSaveModeText(vision::ImageSaveMode m) {
    switch (m) {
    case vision::ImageSaveMode::Off:    return QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "不存图");
    case vision::ImageSaveMode::All:    return QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "全部存");
    case vision::ImageSaveMode::NgOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "只存 NG");
    case vision::ImageSaveMode::OkOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "只存 OK");
    case vision::ImageSaveMode::Sample: return QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "抽样");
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

QLabel* dimLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);
    p->setTextFormat(Qt::PlainText);
    p->setWordWrap(true);
    p->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name()));
    return p;
}

constexpr int kColStation = 0;
constexpr int kColMode = 1;
constexpr int kColFmtNg = 2;
constexpr int kColFmtOk = 3;

}

StorageSettingsDialog::StorageSettingsDialog(const vision::StorageConfig& cfg, const QStringList& lstStations, QWidget* pParent)
    : QDialog(pParent), m_cfgIn(cfg), m_lstStations(lstStations) {
    setWindowTitle(tr("存储与存图"));
    setModal(true);
    auto* pLayout = new QVBoxLayout(this);

    // ---- 总体（标签页之上：总开关与数据根是「全都管」的两项）----
    m_pChkEnabled = new QCheckBox(tr("落盘：检测记录写进记录库，按下面的条件存图"), this);
    m_pChkEnabled->setChecked(cfg.bEnabled);
    pLayout->addWidget(m_pChkEnabled);
    auto* pRowRoot = new QHBoxLayout;
    pRowRoot->addWidget(new QLabel(tr("数据根目录"), this));
    m_pEditRoot = new QLineEdit(cfg.strDataRoot, this);
    m_pEditRoot->setPlaceholderText(tr("空 = 程序目录下的 data"));
    pRowRoot->addWidget(m_pEditRoot, 1);
    auto* pBtnBrowse = new QPushButton(tr("浏览…"), this);
    connect(pBtnBrowse, &QPushButton::clicked, this, [this] {
        const QString strDir = QFileDialog::getExistingDirectory(this, tr("选数据根目录（建议独立的数据盘）"), m_pEditRoot->text());
        if (!strDir.isEmpty()) m_pEditRoot->setText(QDir::toNativeSeparators(strDir));
    });
    pRowRoot->addWidget(pBtnBrowse);
    pLayout->addLayout(pRowRoot);
    pLayout->addWidget(dimLabel(tr("图放在 <数据根>/images/日期/工位/OK|NG，记录库是 <数据根>/db/records.sqlite。"
                                               "建议放独立的数据盘：与系统盘、文件夹回放读盘同盘会抢带宽。不能是盘根、不能是网络路径。改数据根重启后生效。"),
                                this));

    auto* pTabs = new QTabWidget(this);
    pLayout->addWidget(pTabs, 1);

    // ================= 存图 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        auto* pForm = new QFormLayout;
        m_pCmbMode = new QComboBox(pPage);
        fillModes(m_pCmbMode);
        selectData(m_pCmbMode, QString::fromLatin1(vision::imageSaveModeName(cfg.images.mode)));
        pForm->addRow(tr("存图条件"), m_pCmbMode);
        auto* pRowSample = new QHBoxLayout;
        m_pSpinSample = new QSpinBox(pPage);
        m_pSpinSample->setRange(1, 1000000);
        m_pSpinSample->setPrefix(tr("每 "));
        m_pSpinSample->setSuffix(tr(" 件存 1 件"));
        m_pSpinSample->setValue(cfg.images.nSampleEvery);
        m_pChkKeepNg = new QCheckBox(tr("NG 仍然全存"), pPage);
        m_pChkKeepNg->setChecked(cfg.images.bSampleKeepNg);
        pRowSample->addWidget(m_pSpinSample);
        pRowSample->addWidget(m_pChkKeepNg);
        pRowSample->addStretch(1);
        pForm->addRow(tr("抽样"), pRowSample);
        m_pCmbFmtNg = new QComboBox(pPage);
        fillFormats(m_pCmbFmtNg);
        selectData(m_pCmbFmtNg, cfg.images.strFormatNg);
        pForm->addRow(tr("NG 图格式"), m_pCmbFmtNg);
        m_pCmbFmtOk = new QComboBox(pPage);
        fillFormats(m_pCmbFmtOk);
        selectData(m_pCmbFmtOk, cfg.images.strFormatOk);
        pForm->addRow(tr("OK 图格式"), m_pCmbFmtOk);
        m_pSpinQuality = new QSpinBox(pPage);
        m_pSpinQuality->setRange(1, 100);
        m_pSpinQuality->setValue(cfg.images.nJpegQuality);
        pForm->addRow(tr("JPEG 质量"), m_pSpinQuality);
        pV->addLayout(pForm);
        pV->addWidget(dimLabel(tr("NG = 工位判不合格（停线 / 换型打断的那一轮只写记录不存图）。一条写图线程每秒约写 25 张 20 MP 的 BMP 或 JPEG——"
                                              "高节拍下「全部存」写不过来的会被拒，底栏「存图」格里有张数。立即生效。"),
                               pPage));
        pV->addWidget(new QLabel(tr("按工位覆盖（按工位名，对所有方案里同名的工位都生效）"), pPage));
        m_pTblOverrides = new QTableWidget(pPage);
        m_pTblOverrides->setColumnCount(4);
        m_pTblOverrides->setHorizontalHeaderLabels({tr("工位"), tr("存图条件"), tr("NG 格式"), tr("OK 格式")});
        m_pTblOverrides->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20260927 ZJH 不用 ResizeToContents（记忆：逐项 setItem 时 O(n²) 卡死）
        m_pTblOverrides->verticalHeader()->hide();
        QStringList lstRows = lstStations;
        for (auto it = cfg.stationOverrides.constBegin(); it != cfg.stationOverrides.constEnd(); ++it) {
            if (!lstRows.contains(it.key())) lstRows << it.key();
        }
        m_pTblOverrides->setRowCount(static_cast<int>(lstRows.size()));   // 20260929 ZJH 表格行数是 int；工位数个位到十位
        for (int r = 0; r < lstRows.size(); ++r) {
            const QString& strSt = lstRows[r];
            auto* pItem = new QTableWidgetItem(strSt);
            pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);
            if (!lstStations.contains(strSt)) pItem->setToolTip(tr("不在当前方案里（别的方案有这个工位名）"));
            m_pTblOverrides->setItem(r, kColStation, pItem);
            const QJsonObject oOv = cfg.stationOverrides.value(strSt);
            auto* pMode = new QComboBox(m_pTblOverrides);
            pMode->addItem(tr("跟随缺省"), QString());
            fillModes(pMode);
            selectData(pMode, oOv.value(QStringLiteral("mode")).toString());
            m_pTblOverrides->setCellWidget(r, kColMode, pMode);
            for (int c : {kColFmtNg, kColFmtOk}) {
                auto* pFmt = new QComboBox(m_pTblOverrides);
                pFmt->addItem(tr("跟随缺省"), QString());
                fillFormats(pFmt);
                selectData(pFmt, oOv.value(c == kColFmtNg ? QStringLiteral("formatNg") : QStringLiteral("formatOk")).toString());
                m_pTblOverrides->setCellWidget(r, c, pFmt);
            }
        }
        m_pTblOverrides->resizeColumnsToContents();   // 20260927 ZJH 填完量一次（记忆 qt-tablewidget-resize-to-contents-hang 的做法）
        m_pTblOverrides->horizontalHeader()->setStretchLastSection(true);   // 20260927 ZJH 截图复核：末列铺满，表头右端不留一截空白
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
        m_pSpinMaxGB->setValue(cfg.disk.dMaxGB);
        pForm->addRow(tr("图占用上限"), m_pSpinMaxGB);
        m_pSpinMinFreeGB = new QDoubleSpinBox(pPage);
        m_pSpinMinFreeGB->setRange(0.0, 1.0e5);
        m_pSpinMinFreeGB->setDecimals(1);
        m_pSpinMinFreeGB->setSuffix(QStringLiteral(" GB"));
        m_pSpinMinFreeGB->setSpecialValueText(tr("不查"));
        m_pSpinMinFreeGB->setValue(cfg.disk.dMinFreeGB);
        pForm->addRow(tr("数据盘至少留"), m_pSpinMinFreeGB);
        const auto daySpin = [pPage](int nValue) {
            auto* p = new QSpinBox(pPage);
            p->setRange(0, 3650);
            p->setSuffix(tr(" 天"));
            p->setSpecialValueText(tr("不按天删"));
            p->setValue(nValue);
            return p;
        };
        m_pSpinOkDays = daySpin(cfg.disk.nOkDays);
        pForm->addRow(tr("OK 图留"), m_pSpinOkDays);
        m_pSpinNgDays = daySpin(cfg.disk.nNgDays);
        pForm->addRow(tr("NG 图留"), m_pSpinNgDays);
        m_pSpinNgKeepMin = daySpin(cfg.disk.nNgKeepMinDays);
        m_pSpinNgKeepMin->setSpecialValueText(tr("不保底"));
        pForm->addRow(tr("NG 至少留（按容量删也不越过）"), m_pSpinNgKeepMin);
        auto* pRowFull = new QHBoxLayout;
        m_pRadRoll = new QRadioButton(tr("滚动删最旧的（先删回放与 OK，再删够老的 NG）"), pPage);
        m_pRadStop = new QRadioButton(tr("停止存图并报警"), pPage);
        auto* pGroup = new QButtonGroup(pPage);
        pGroup->addButton(m_pRadRoll);
        pGroup->addButton(m_pRadStop);
        (cfg.disk.whenFull == vision::DiskFullAction::Stop ? m_pRadStop : m_pRadRoll)->setChecked(true);
        pRowFull->addWidget(m_pRadRoll);
        pRowFull->addWidget(m_pRadStop);
        pRowFull->addStretch(1);
        pForm->addRow(tr("到上限或剩余不足时"), pRowFull);
        pV->addLayout(pForm);
        m_pChkSimulated = new QCheckBox(tr("模拟相机 / 文件夹回放 / 文件来源的工位也落盘（图进 images_replay，容量不够时最先删）"), pPage);
        m_pChkSimulated->setChecked(cfg.bIncludeSimulated);
        pV->addWidget(m_pChkSimulated);
        auto* pRowK = new QHBoxLayout;
        pRowK->addWidget(new QLabel(tr("每台相机最多同时在写"), pPage));
        m_pSpinInFlight = new QSpinBox(pPage);
        m_pSpinInFlight->setRange(1, 16);
        m_pSpinInFlight->setSuffix(tr(" 张"));
        m_pSpinInFlight->setValue(cfg.nInFlightPerCamera);
        pRowK->addWidget(m_pSpinInFlight);
        pRowK->addStretch(1);
        pV->addLayout(pRowK);
        pV->addWidget(dimLabel(tr("按天删：「留 N 天」= 今天与之前的 N-1 天。剩余不足时绝不删 NG——剩余可能是别的程序占的，不拿证据去换；"
                                              "删完仍不够就停止存图并报警。系统日期可疑（比上次见到的晚很多天）时按天清理自动暂停，到「状态」页确认后恢复。"
                                              "每台相机在写的张数会从相机的像素池里扣块，改了要重启软件才生效；其余立即生效。"),
                               pPage));
        pV->addStretch(1);
        pTabs->addTab(pPage, tr("磁盘与清理"));
    }

    // ================= 记录与导出 =================
    {
        auto* pPage = new QWidget(pTabs);
        auto* pV = new QVBoxLayout(pPage);
        auto* pRowRec = new QHBoxLayout;
        m_pChkRecords = new QCheckBox(tr("写记录库，保留"), pPage);
        m_pChkRecords->setChecked(cfg.bRecords);
        m_pSpinRecordDays = new QSpinBox(pPage);
        m_pSpinRecordDays->setRange(0, 3650);
        m_pSpinRecordDays->setSuffix(tr(" 天"));
        m_pSpinRecordDays->setSpecialValueText(tr("一直留"));
        m_pSpinRecordDays->setValue(cfg.nRecordDays);
        pRowRec->addWidget(m_pChkRecords);
        pRowRec->addWidget(m_pSpinRecordDays);
        pRowRec->addStretch(1);
        pV->addLayout(pRowRec);
        pV->addWidget(dimLabel(tr("每次检测一行：时刻、工位、方案、件号、判定、耗时、图路径与图的去向（已存 / 被拒 / 写失败 / 已清理 / 停存）、"
                                              "全部检查项与没通过的节点及原因。每行约 1 KB，10 件/秒一天约 0.9 GB（不算进图的上限）。立即生效。"),
                               pPage));
        auto* pRowExp = new QHBoxLayout;
        m_pDateFrom = new QDateEdit(QDate::currentDate(), pPage);
        m_pDateFrom->setCalendarPopup(true);
        m_pDateFrom->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        m_pDateTo = new QDateEdit(QDate::currentDate(), pPage);
        m_pDateTo->setCalendarPopup(true);
        m_pDateTo->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        m_pCmbExportStation = new QComboBox(pPage);
        m_pCmbExportStation->addItem(tr("全部工位"), QString());
        for (const QString& strSt : lstStations) m_pCmbExportStation->addItem(strSt, strSt);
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

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &StorageSettingsDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &StorageSettingsDialog::reject);
    pLayout->addWidget(pButtons);

    connect(m_pChkEnabled, &QCheckBox::toggled, this, [this] { syncEnables(); });
    connect(m_pChkRecords, &QCheckBox::toggled, this, [this] { syncEnables(); });
    connect(m_pCmbMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { syncEnables(); });
    syncEnables();
    m_pTimer = new QTimer(this);
    m_pTimer->setInterval(1000);
    connect(m_pTimer, &QTimer::timeout, this, &StorageSettingsDialog::refreshStatus);
    resize(820, 640);
}

void StorageSettingsDialog::syncEnables() {
    const bool bSample = m_pCmbMode->currentData().toString() == QStringLiteral("sample");
    m_pSpinSample->setEnabled(bSample);
    m_pChkKeepNg->setEnabled(bSample);
    m_pSpinRecordDays->setEnabled(m_pChkRecords->isChecked());
}

void StorageSettingsDialog::setStatusFn(std::function<vision::PersistStatus()> fn) {
    m_fnStatus = std::move(fn);
    refreshStatus();
    if (m_fnStatus) m_pTimer->start();
}

void StorageSettingsDialog::setPreviewFn(std::function<QString(const vision::StorageConfig&)> fn) { m_fnPreview = std::move(fn); }

void StorageSettingsDialog::setResumeRetentionFn(std::function<void()> fn) { m_fnResume = std::move(fn); }

StorageSettingsDialog::~StorageSettingsDialog() {
    // 20261021 ZJH HC13-P5：还在导出（窗口被父对象连带析构的那种）——等导出线程做完；它的完成回调经 QPointer 投递，本对象没了就不执行
    if (m_threadExport.joinable()) m_threadExport.join();
}

void StorageSettingsDialog::reject() {
    // 20261021 ZJH HC13-P5：导出进行中不关，说一句（关掉的话导出照样在写文件，结果却没人看）
    if (m_bExporting) {
        m_pLblExport->setText(tr("正在导出，导完再关"));
        return;
    }
    QDialog::reject();
}

void StorageSettingsDialog::startExport(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile) {
    if (m_bExporting || !m_fnExport) return;      // 20261021 ZJH 已在导出 / 没接
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 上一次的线程（早已做完）收掉
    m_bExporting = true;                          // 20261021 ZJH 导出中
    m_pBtnExport->setEnabled(false);              // 20261021 ZJH 不重复点
    m_pLblExport->setText(tr("正在导出…"));       // 20261021 ZJH 告诉人在做
    const ExportFn fn = m_fnExport;               // 20261021 ZJH 按值带进线程（导出只读库、写文件，不碰界面对象）
    QPointer<StorageSettingsDialog> pSelf(this);  // 20261021 ZJH 完成时窗口还在不在
    m_threadExport = std::thread([fn, dFrom, dTo, strStation, strFile, pSelf] {
        QString strErr;   // 20261021 ZJH 失败原因
        int nRows = 0;    // 20261021 ZJH 导出行数
        bool bOk = false; // 20261021 ZJH 成没成
        try {
            bOk = fn(dFrom, dTo, strStation, strFile, &strErr, &nRows);
        } catch (...) {
            strErr = QCoreApplication::translate("quartz::ui::StorageSettingsDialog", "导出时出了异常");   // 20261021 ZJH 评审 B-m8：上屏的原因要译（translate 工作线程上也能用）
        }
        // 20261021 ZJH 回界面线程收尾（窗口没了就什么都不做：QPointer 在投递那一刻判）
        QMetaObject::invokeMethod(qApp, [pSelf, bOk, strFile, strErr, nRows] {
            if (pSelf) pSelf->finishExport(bOk, strFile, strErr, nRows);
        }, Qt::QueuedConnection);
    });
}

void StorageSettingsDialog::finishExport(bool bOk, const QString& strFile, const QString& strErr, int nRows) {
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 线程此刻已经投递完、在退出
    m_bExporting = false;                        // 20261021 ZJH 导完了
    m_pBtnExport->setEnabled(true);
    m_pLblExport->setText(bOk ? tr("已导出 %1 行：%2").arg(nRows).arg(QDir::toNativeSeparators(strFile))
                              : tr("导出失败：%1").arg(strErr));
}

void StorageSettingsDialog::setExportFn(ExportFn fn) {
    m_fnExport = std::move(fn);
    m_pBtnExport->setVisible(m_fnExport != nullptr);
}

void StorageSettingsDialog::refreshStatus() {
    if (!m_fnStatus) return;
    const vision::PersistStatus st = m_fnStatus();
    m_strStatusRoot = st.strDataRoot;
    const PersistChip chip = persistChipOf(st);
    m_pLblStatus->setText(chip.strText + QStringLiteral("\n\n") + chip.strTip);
    m_pBtnOpenDir->setEnabled(!m_strStatusRoot.isEmpty());
    m_pBtnResume->setVisible(st.bRetentionPaused && m_fnResume != nullptr);
}

vision::StorageConfig StorageSettingsDialog::result() const {
    vision::StorageConfig c = m_cfgIn;   // 20260927 ZJH 从打开时的值出发：界面上没有的键（extra、覆盖里的抽样数等）原样带着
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
        const QString strSt = m_pTblOverrides->item(r, kColStation)->text();
        QJsonObject o = c.stationOverrides.value(strSt);   // 20260927 ZJH 表里只管三列；覆盖里别的键（sampleEvery 等）原样留着
        const auto setKey = [&o](const QString& strKey, const QString& strVal) {
            if (strVal.isEmpty()) o.remove(strKey);
            else o.insert(strKey, strVal);
        };
        setKey(QStringLiteral("mode"), static_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, kColMode))->currentData().toString());
        setKey(QStringLiteral("formatNg"), static_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, kColFmtNg))->currentData().toString());
        setKey(QStringLiteral("formatOk"), static_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, kColFmtOk))->currentData().toString());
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

void StorageSettingsDialog::accept() {
    // 20261021 ZJH HC13-P5（评审 A-N8 / B-I7）：导出进行中不确定——确定会让对话框关掉、析构时等导出线程做完，界面又冻到导完（同 reject 拦）
    if (m_bExporting) {
        m_pLblExport->setText(tr("正在导出，导完再关"));
        return;
    }
    const vision::StorageConfig c = result();
    // 20260927 ZJH 数据根先校验（空 = 缺省，交给出口解析；非空要是个合法的本机子目录）
    if (!c.strDataRoot.isEmpty()) {
        QString strErr;
        if (!vision::StorageConfig::validateDataRoot(QDir::cleanPath(c.strDataRoot), &strErr)) {
            QMessageBox::warning(this, tr("数据根目录"), strErr);
            return;
        }
    }
    // 20260927 ZJH 更激进的改动（会让下一轮清理删得更多）：先把预估摆出来，二次确认（评审 v2 R19）
    const QStringList lstMore = vision::StorageConfig::moreAggressiveChanges(m_cfgIn, c);
    if (!lstMore.isEmpty()) {
        QString strMsg = tr("这些改动会让清理删得更多：\n· %1").arg(lstMore.join(QStringLiteral("\n· ")));
        if (m_fnPreview) strMsg += tr("\n\n按新设置，下一轮清理预计：%1").arg(m_fnPreview(c));
        strMsg += tr("\n\n删掉的图找不回来。确定要改吗？");
        const auto btn = QMessageBox::warning(this, tr("确认清理设置"), strMsg, QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (btn != QMessageBox::Yes) return;
    }
    QDialog::accept();
}

}
