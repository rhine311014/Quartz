#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计 §9 + 修订 v2 R19/R25/R26）：存储与存图设置对话框。
// 从系统设置里的「存储与存图…」、或运行画面底栏的「存图」格打开（组合根注入，都过 SystemSettings 权限门）。
// 只认 vision::StorageConfig（纯数据）与 PersistStatus（状态快照）——保存、审计、生效、预估、导出都由组合根注入的函数做，
// 对话框自己不碰文件、不碰出口
#include "PersistStatus.h"
#include "StorageConfig.h"
#include <QDate>
#include <QDialog>
#include <QStringList>
#include <functional>
#include <thread>   // 20261021 ZJH HC13-P5：导出线程

class QCheckBox;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTableWidget;
class QTimer;

namespace quartz::ui {

class StorageSettingsDialog : public QDialog {
    Q_OBJECT
public:
    // 20260927 ZJH lstStations：当前方案的工位名（覆盖表的行；配置里已有覆盖、但不在当前方案的工位也列出来并注明）
    StorageSettingsDialog(const vision::StorageConfig& cfg, const QStringList& lstStations, QWidget* pParent = nullptr);
    ~StorageSettingsDialog() override;   // 20261021 ZJH HC13-P5：还在导出就等它做完（导出线程用着本对象的回调）

    vision::StorageConfig result() const;   // 界面上的当前值（未知键原样带着）
    bool exporting() const { return m_bExporting; }   // 20261021 ZJH HC13-P5：导出进行中（用例看）

    // 20260927 ZJH 状态页每秒刷新
    void setStatusFn(std::function<vision::PersistStatus()> fn);
    // 20260927 ZJH 确定前：新设置比旧的更激进（缩短保留天数 / 调小配额 / 调大最低剩余 / 停存改滚动）时，
    // 先问组合根「按新设置下一轮会删掉什么」，把预估摆出来二次确认（评审 v2 R19）
    void setPreviewFn(std::function<QString(const vision::StorageConfig&)> fn);
    // 20260927 ZJH 按天清理被时钟判断暂停时，「确认日期无误，恢复按天清理」按钮调它
    void setResumeRetentionFn(std::function<void()> fn);
    // 20260927 ZJH 导出 CSV（日期闭区间、工位空 = 全部）。返回 false 并写 pErr；pRows 回报导出了几行
    using ExportFn = std::function<bool(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile,
                                        QString* pErr, int* pRows)>;
    void setExportFn(ExportFn fn);

protected:
    void accept() override;
    // 20261021 ZJH HC13-P5（设计 R5-2）：导出进行中不许关（Esc / 标题栏 × 都走这里）——导出线程在写文件、完成回调要回到本对象
    void reject() override;

private:
    void refreshStatus();
    void syncEnables();
    // 20261021 ZJH HC13-P5（设计 R5-2）：导出 CSV 放后台线程（大日期范围要读几十万行、写几十 MB，原来在界面线程上同步做、窗口卡住）
    void startExport(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile);
    void finishExport(bool bOk, const QString& strFile, const QString& strErr, int nRows);   // 20261021 ZJH 回到界面线程收尾
    std::thread                                     m_threadExport;   // 20261021 ZJH 导出线程（收尾时 join）
    bool                                            m_bExporting = false;   // 20261021 ZJH 导出进行中（只在界面线程读写）

    vision::StorageConfig                           m_cfgIn;          // 打开时的值（判断「更激进」、保留未知键）
    QStringList                                     m_lstStations;
    std::function<vision::PersistStatus()>          m_fnStatus;
    std::function<QString(const vision::StorageConfig&)> m_fnPreview;
    std::function<void()>                           m_fnResume;
    ExportFn                                        m_fnExport;
    QTimer*        m_pTimer = nullptr;
    // ---- 总体 ----
    QCheckBox*     m_pChkEnabled = nullptr;
    QLineEdit*     m_pEditRoot = nullptr;
    QCheckBox*     m_pChkSimulated = nullptr;
    QSpinBox*      m_pSpinInFlight = nullptr;
    // ---- 存图 ----
    QComboBox*     m_pCmbMode = nullptr;
    QSpinBox*      m_pSpinSample = nullptr;
    QCheckBox*     m_pChkKeepNg = nullptr;
    QComboBox*     m_pCmbFmtNg = nullptr;
    QComboBox*     m_pCmbFmtOk = nullptr;
    QSpinBox*      m_pSpinQuality = nullptr;
    QTableWidget*  m_pTblOverrides = nullptr;
    // ---- 磁盘与清理 ----
    QDoubleSpinBox* m_pSpinMaxGB = nullptr;
    QDoubleSpinBox* m_pSpinMinFreeGB = nullptr;
    QSpinBox*      m_pSpinOkDays = nullptr;
    QSpinBox*      m_pSpinNgDays = nullptr;
    QSpinBox*      m_pSpinNgKeepMin = nullptr;
    QRadioButton*  m_pRadRoll = nullptr;
    QRadioButton*  m_pRadStop = nullptr;
    // ---- 记录与导出 ----
    QCheckBox*     m_pChkRecords = nullptr;
    QSpinBox*      m_pSpinRecordDays = nullptr;
    QDateEdit*     m_pDateFrom = nullptr;
    QDateEdit*     m_pDateTo = nullptr;
    QComboBox*     m_pCmbExportStation = nullptr;
    QPushButton*   m_pBtnExport = nullptr;
    QLabel*        m_pLblExport = nullptr;
    // ---- 状态 ----
    QLabel*        m_pLblStatus = nullptr;
    QPushButton*   m_pBtnOpenDir = nullptr;
    QPushButton*   m_pBtnResume = nullptr;
    QString        m_strStatusRoot;   // 状态里的实际数据根（「打开存图目录」用它，不用输入框里还没生效的）
};

}
