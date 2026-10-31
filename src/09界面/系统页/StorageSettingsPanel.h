#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计 §9 + 修订 v2 R19/R25/R26）：存储与存图设置。
// 20261027 ZJH P2-h2（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：由 StorageSettingsDialog 改成系统设置页里的一节——
// 不再「确定 / 取消」，**改一项就生效**（勾选 / 下拉当场、数字框回车或离开时、数据根编辑完时）：先校验数据根、更激进的清理改动先摆预估二次确认（从页上弹，2 级），
// 过了交组合根注入的 commitFn 保存 + 审计 + 现改现生效；没过 / 不确认 → 界面退回已生效的那一份。
// 只认 vision::StorageConfig（纯数据）与 PersistStatus（状态快照）——保存、审计、生效、预估、导出都由组合根注入的函数做，本类自己不碰文件、不碰出口
#include "PersistStatus.h"
#include "StorageConfig.h"
#include <QDate>
#include <QStringList>
#include <QWidget>
#include <functional>
#include <thread>   // 20261021 ZJH HC13-P5：导出线程

class QCheckBox;    // 20261031 ZJH 前置声明：勾选框
class QComboBox;    // 20261031 ZJH 前置声明：下拉框
class QDateEdit;    // 20261031 ZJH 前置声明：日期框
class QDoubleSpinBox;  // 20261031 ZJH 前置声明：小数调整框
class QLabel;          // 20261031 ZJH 前置声明：标签
class QLineEdit;       // 20261031 ZJH 前置声明：单行输入框
class QPushButton;     // 20261031 ZJH 前置声明：按钮
class QRadioButton;    // 20261031 ZJH 前置声明：单选按钮
class QSpinBox;        // 20261031 ZJH 前置声明：整数调整框
class QTableWidget;    // 20261031 ZJH 前置声明：表格
class QTimer;          // 20261031 ZJH 前置声明：定时器

namespace quartz::ui {

// 20261031 ZJH 系统设置页里的「存储与存图」一节：改一项就校验、必要时二次确认，再交组合根保存生效，不过就退回
class StorageSettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit StorageSettingsPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：摆总开关、数据根、结果行和存图、磁盘与清理、记录与导出、状态四个页签
    ~StorageSettingsPanel() override;   // 20261021 ZJH HC13-P5：还在导出就等它做完（导出线程用着本对象的回调）

    // 20261027 ZJH 打开这一节时由页调：从来源函数取此刻生效的配置与当前方案的工位名，整节重填（不触发提交）
    // lstStations：覆盖表的行（配置里已有覆盖、但不在当前方案的工位也列出来并注明）
    void setSourceFn(std::function<vision::StorageConfig()> fnConfig, std::function<QStringList()> fnStations);
    void reload();  // 20261031 ZJH 打开这一节时：取此刻生效的配置与工位名，整节重填
    // 20261027 ZJH 评审 1：页被收起（切态、换人、去调机子页）——没交的改动作废、界面退回已生效的那一份（不在收页 / 失焦那一下替人提交）
    void discardPending();
    // 20261027 ZJH 提交：保存 + 审计 + 生效。成功返回 true、pMsg 写给人看的一句（哪些要重启才生效）；失败返回 false、pMsg 写原因
    using CommitFn = std::function<bool(const vision::StorageConfig& cfgNew, const vision::StorageConfig& cfgOld, QString* pMsg)>;
    void setCommitFn(CommitFn fn);  // 20261031 ZJH 组合根注入提交函数

    // 界面上的当前值（未知键原样带着）。20261027 ZJH 评审 5：人没动过的项取已生效的原值（控件会量化：一位小数、范围钳位、认不得的格式落第 0 项——不能借一次无关改动写回去）
    vision::StorageConfig result() const;
    vision::StorageConfig applied() const { return m_cfgApplied; }   // 20261027 ZJH 已生效的那一份
    bool exporting() const { return m_bExporting; }   // 20261021 ZJH HC13-P5：导出进行中（用例看）
    QString note() const;                     // 20261027 ZJH 页上那一行结果（用例看）

    // 20260927 ZJH 状态页每秒刷新（只在这一节露面时跑）
    void setStatusFn(std::function<vision::PersistStatus()> fn);
    // 20260927 ZJH 新设置比旧的更激进（缩短保留天数 / 调小配额 / 调大最低剩余 / 停存改滚动）时，
    // 先问组合根「按新设置下一轮会删掉什么」，把预估摆出来二次确认（评审 v2 R19）
    void setPreviewFn(std::function<QString(const vision::StorageConfig&)> fn);
    // 20260927 ZJH 按天清理被时钟判断暂停时，「确认日期无误，恢复按天清理」按钮调它
    void setResumeRetentionFn(std::function<void()> fn);
    // 20260927 ZJH 导出 CSV（日期闭区间、工位空 = 全部）。返回 false 并写 pErr；pRows 回报导出了几行
    using ExportFn = std::function<bool(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile,
                                        QString* pErr, int* pRows)>;
    void setExportFn(ExportFn fn);  // 20261031 ZJH 组合根注入导出函数，注入后才露「导出 CSV…」按钮

    // 20261027 ZJH 用例找部件
    QCheckBox*      chkEnabled() const { return m_pChkEnabled; }
    QLineEdit*      editRoot() const { return m_pEditRoot; }  // 20261031 ZJH 数据根目录输入框
    QComboBox*      cmbMode() const { return m_pCmbMode; }    // 20261031 ZJH 存图条件下拉框
    QSpinBox*       spinOkDays() const { return m_pSpinOkDays; }  // 20261031 ZJH OK 图保留天数
    QSpinBox*       spinNgDays() const { return m_pSpinNgDays; }  // 20261031 ZJH NG 图保留天数
    QTableWidget*   overrides() const { return m_pTblOverrides; }  // 20261031 ZJH 按工位覆盖表

signals:
    void committed(const QString& strMsg);   // 20261027 ZJH 一次改动生效了（页把这句也写到底栏）

protected:
    bool eventFilter(QObject* pObj, QEvent* pEvent) override;   // 20261027 ZJH 评审 2：没拿焦点的数字框 / 下拉不吃滚轮（鼠标扫过不改值）
    void showEvent(QShowEvent* pEvent) override;   // 20261027 ZJH 露面：状态每秒刷新起来
    void hideEvent(QHideEvent* pEvent) override;   // 20261027 ZJH 藏起：停刷

private:
    void fill(const vision::StorageConfig& cfg);   // 20261027 ZJH 按一份配置填界面（挡住信号，不触发提交）
    vision::StorageConfig widgetConfig() const;    // 20261027 ZJH 控件此刻的原样读数（result 拿它与 m_cfgShown 比出人改了哪几项）
    void guardWheel(QWidget* p);                   // 20261027 ZJH 评审 2：强焦点 + 滚轮过滤
    void restyle();                                // 20261027 ZJH 评审 3：换主题后说明字与结果行重新上色
    void commitFromUi();                           // 20261027 ZJH 有控件改完了：校验 → 确认 → 提交；不过就退回
    void revertUi();                               // 20261027 ZJH 界面退回已生效的那一份
    void setNote(const QString& strText, bool bBad);  // 20261031 ZJH 写结果行，bBad 为真时红字，空串就藏起
    void refreshStatus();  // 20261031 ZJH 每秒刷新状态页文字与两颗按钮
    void syncEnables();    // 20261031 ZJH 按当前选择启用或置灰抽样数、NG 全存与记录保留天数
    // 20261021 ZJH HC13-P5（设计 R5-2）：导出 CSV 放后台线程（大日期范围要读几十万行、写几十 MB，原来在界面线程上同步做、窗口卡住）
    void startExport(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile);
    void finishExport(bool bOk, const QString& strFile, const QString& strErr, int nRows);   // 20261021 ZJH 回到界面线程收尾
    std::thread                                     m_threadExport;   // 20261021 ZJH 导出线程（收尾时 join）
    bool                                            m_bExporting = false;   // 20261021 ZJH 导出进行中（只在界面线程读写）

    vision::StorageConfig                           m_cfgApplied;     // 20261027 ZJH 此刻生效的那一份（判断「更激进」、保留未知键、退回）
    vision::StorageConfig                           m_cfgShown;       // 20261027 ZJH 评审 5：填完那一刻控件的读数（与它比 = 人改了什么）
    QTimer*                                         m_pSpinTimer = nullptr;   // 20261027 ZJH 评审 2：数字框去抖（箭头连按 / 长按只交一次）
    bool                                            m_bRootCommit = false;    // 20261027 ZJH 评审 1：这一次是不是数据根回车 / 浏览交的（别的时候数据根取已生效的）
    bool                                            m_bNoteBad = false;       // 20261027 ZJH 结果行是不是坏消息（换主题重新上色）
    QStringList                                     m_lstStations;    // 20261027 ZJH 当前方案的工位（覆盖表与导出下拉）
    QStringList                                     m_lstOvRows;      // 20261027 ZJH 覆盖表此刻摆着哪些行（行没变就原地改，不删重建）
    bool                                            m_bFilling = false;     // 20261027 ZJH 正在按配置填界面：控件信号不算改动
    bool                                            m_bCommitting = false;  // 20261027 ZJH 正在提交（确认框开着时别的控件失焦又来一次）
    bool                                            m_bAgain = false;       // 20261027 ZJH 提交期间又有改动：提交完再看一次
    std::function<vision::StorageConfig()>          m_fnConfig;             // 20261031 ZJH 取此刻生效配置的函数
    std::function<QStringList()>                    m_fnStations;           // 20261031 ZJH 取当前方案工位名的函数
    CommitFn                                        m_fnCommit;             // 20261031 ZJH 保存、审计、生效的提交函数
    std::function<vision::PersistStatus()>          m_fnStatus;             // 20261031 ZJH 取落盘状态快照的函数
    std::function<QString(const vision::StorageConfig&)> m_fnPreview;       // 20261031 ZJH 按新设置预估下一轮会删掉什么的函数
    std::function<void()>                           m_fnResume;             // 20261031 ZJH 恢复按天清理的函数
    ExportFn                                        m_fnExport;             // 20261031 ZJH 导出 CSV 的函数（在后台线程里调）
    QTimer*        m_pTimer = nullptr;  // 20261031 ZJH 状态页每秒刷新的定时器
    QLabel*        m_pNote = nullptr;   // 20261027 ZJH 一行结果（原来的告警框改写在这里）
    // ---- 总体 ----
    QCheckBox*     m_pChkEnabled = nullptr;
    QLineEdit*     m_pEditRoot = nullptr;  // 20261031 ZJH 数据根目录输入框
    QCheckBox*     m_pChkSimulated = nullptr;  // 20261031 ZJH 模拟相机与回放来源也落盘
    QSpinBox*      m_pSpinInFlight = nullptr;  // 20261031 ZJH 每台相机最多同时在写的张数
    // ---- 存图 ----
    QComboBox*     m_pCmbMode = nullptr;
    QSpinBox*      m_pSpinSample = nullptr;    // 20261031 ZJH 抽样：每多少件存 1 件
    QCheckBox*     m_pChkKeepNg = nullptr;     // 20261031 ZJH 抽样时 NG 仍然全存
    QComboBox*     m_pCmbFmtNg = nullptr;      // 20261031 ZJH NG 图格式
    QComboBox*     m_pCmbFmtOk = nullptr;      // 20261031 ZJH OK 图格式
    QSpinBox*      m_pSpinQuality = nullptr;   // 20261031 ZJH JPEG 质量
    QTableWidget*  m_pTblOverrides = nullptr;  // 20261031 ZJH 按工位覆盖表：工位、存图条件、NG 格式、OK 格式四列
    // ---- 磁盘与清理 ----
    QDoubleSpinBox* m_pSpinMaxGB = nullptr;
    QDoubleSpinBox* m_pSpinMinFreeGB = nullptr;  // 20261031 ZJH 数据盘至少留（GB）
    QSpinBox*      m_pSpinOkDays = nullptr;      // 20261031 ZJH OK 图保留天数
    QSpinBox*      m_pSpinNgDays = nullptr;      // 20261031 ZJH NG 图保留天数
    QSpinBox*      m_pSpinNgKeepMin = nullptr;   // 20261031 ZJH NG 至少保留天数（按容量删也不越过）
    QRadioButton*  m_pRadRoll = nullptr;         // 20261031 ZJH 满了时滚动删最旧的
    QRadioButton*  m_pRadStop = nullptr;         // 20261031 ZJH 满了时停止存图并报警
    // ---- 记录与导出 ----
    QCheckBox*     m_pChkRecords = nullptr;
    QSpinBox*      m_pSpinRecordDays = nullptr;  // 20261031 ZJH 记录库保留天数
    QDateEdit*     m_pDateFrom = nullptr;        // 20261031 ZJH 导出起始日期
    QDateEdit*     m_pDateTo = nullptr;          // 20261031 ZJH 导出结束日期
    QComboBox*     m_pCmbExportStation = nullptr;  // 20261031 ZJH 导出哪个工位（空数据 = 全部）
    QPushButton*   m_pBtnExport = nullptr;         // 20261031 ZJH 「导出 CSV…」按钮
    QLabel*        m_pLblExport = nullptr;         // 20261031 ZJH 导出进度与结果
    // ---- 状态 ----
    QLabel*        m_pLblStatus = nullptr;
    QPushButton*   m_pBtnOpenDir = nullptr;        // 20261031 ZJH 「打开存图目录」按钮
    QPushButton*   m_pBtnResume = nullptr;         // 20261031 ZJH 「恢复按天清理」按钮（暂停时才露）
    QString        m_strStatusRoot;   // 状态里的实际数据根（「打开存图目录」用它，不用输入框里还没生效的）
};

}
