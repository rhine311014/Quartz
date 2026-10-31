#pragma once
// 20261020 ZJH Q15b-P2 设备窗口「通讯」页（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R3–R8、R11，照 MERLIC RTE Setup「通讯」选项卡的截图）：
//   · 左栏「插件实例」：刷新；配置读坏过的提示；表三列 状态（圆点）/ 编号 / 名称，表顶两条内置条目（产线控制块、IO 控制线，灰字只读）；右键菜单 启动 / 停止 / 删除；
//     底部「＋ 添加插件实例」弹出插件清单。
//   · 右栏：滚动区里是「插件参数」段（插件名字版本说明只读；实例名、访问等级（只列插件支持的，含控制时常驻提示）、日志级别可改；状态行带在排 / 丢弃）
//     与「用户参数」段（按类别可折叠的分组、按类型的编辑器、单项着色与图标、压灰）；固定在底部（照 MERLIC，评审 B-I2）的是消息条、提示行、启动 / 停止 / 删除、实例日志。
//   · 改了就生效（取舍 B-a / B-b / B-c）：编辑器交值 → 当场校验着色 → 没有 error：停着的停手 0.3 s 存、运行中的停手 1.5 s 按新参数重起；
//     有 error 这一项不生效、实例照旧（之前已通过校验还在等的改动当场生效：评审 A-I2）。
//   · 写操作要「通讯设置」权限（取舍 B-e），交值那一刻再查一次；没有就整页只读、页脚说原因。
// 后端全走组合根给的 CommHooks（不认识宿主）；宿主的推送由组合根接到 onInstancesChanged / onLogChanged
#include "CommPageModel.h"
#include "CommUiTypes.h"
#include "CommUndo.h"   // 20261025 ZJH P2-b3b：改 / 加 / 删实例登记成撤销步

#include <QHash>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QWidget>

class QComboBox;  // 20261031 ZJH 前置声明：头里只用指针，实现文件再 include
class QLabel;     // 20261031 ZJH 前置声明，同上
class QLineEdit;  // 20261031 ZJH 前置声明，同上
class QPlainTextEdit;  // 20261031 ZJH 前置声明，同上
class QPushButton;     // 20261031 ZJH 前置声明，同上
class QScrollArea;     // 20261031 ZJH 前置声明，同上
class QTimer;          // 20261031 ZJH 前置声明，同上
class QTreeWidget;     // 20261031 ZJH 前置声明，同上
class QTreeWidgetItem;  // 20261031 ZJH 前置声明，同上

namespace quartz::ui {

class InlineBanner;   // 20261028 ZJH P3-e：消息条换成统一的行内横幅（ThemedWidgets.h）

// 20261031 ZJH 设备窗口「通讯」页：左栏实例列表，右栏参数编辑与日志
class CommPage : public QWidget {
    Q_OBJECT
public:
    explicit CommPage(CommHooks hooks, QWidget* pParent = nullptr);  // 20261031 ZJH hooks 是组合根给的后端钩子，页只通过它读写实例

    void refresh();                    // 20261020 ZJH 重读实例与内置条目、重建右栏（选回原来那一项；先交掉防抖中的改动）
    void onInstancesChanged();         // 20261020 ZJH 宿主说实例变了（组合根接）：刷列表与状态，不打断正在编辑的
    void onLogChanged(int nId);        // 20261020 ZJH 宿主说某实例日志多了：选中的是它就刷日志框
    void flushPending();               // 20261020 ZJH 把防抖中的改动当场交掉（关窗、切页、切实例前）
    void setActive(bool bOn);          // 20261020 ZJH 页看得见：1 s 刷一次计数（在排 / 丢弃）；看不见就停并交掉改动
    // 20261025 ZJH P2-b3b：撤销登记（设备窗口接到方案会话）——fnRecording 此刻改的要不要登记（有会话且调机态）；改 / 加 / 删成了交 fnRecord 一步。
    // 防抖中的改动按改的那一刻定登记与否（切生产态时组合根先切模式再关窗，关窗那次交改动已是生产态）
    void setUndoRecorder(std::function<bool()> fnRecording, std::function<void(const CommUndoStep&)> fnRecord);
    // 20261025 ZJH P2-b3b 评审 4：撤 / 重做改了宿主之后——右栏按宿主重读，落盘时交不了的（有错的那一项，本来就没生效）作废：
    // 不然之后改好那一项，会把撤之前的其它项一起交回去
    void resyncAfterUndo();

    // ---- 用例口子（与点按钮 / 改编辑器同一条路；做不了返回假）----
    QStringList rowsForTest() const;                              // 20261020 ZJH 左栏各行「状态|编号|名称」（内置条目编号为空）
    bool selectInstanceForTest(int nId);                          // 20261020 ZJH 选一个实例
    bool selectBuiltinForTest(int nIndex);                        // 20261020 ZJH 选一条内置条目
    QStringList addMenuForTest() const;                           // 20261020 ZJH 「添加」菜单的项「名字 版本|能点」
    int  addInstanceForTest(const QString& strPlugin);            // 20261020 ZJH 加一个实例并选中（返回编号；做不了 0）
    QStringList groupTitlesForTest() const;                       // 20261020 ZJH 用户参数的分组标题
    QStringList paramRowsForTest() const;                         // 20261020 ZJH 用户参数各行「组|显示名|键」
    bool setParamForTest(const QString& strKey, const QVariant& v);   // 20261020 ZJH 改一项参数（经编辑器交值；压灰 / 只读 = 假）
    bool typeParamForTest(const QString& strKey, const QString& strText);   // 20261020 ZJH 往文本参数里打字但不交（交值靠失焦 / 关窗 / 切页）
    bool setNameForTest(const QString& strName);                  // 20261020 ZJH 改实例名（经名字框交值）
    QString nameTextForTest() const;                              // 20261020 ZJH 名字框此刻的字（没有 = 空）
    bool setAccessForTest(quint32 nAccess);                       // 20261020 ZJH 改访问等级（经下拉）
    QStringList accessChoicesForTest() const;                     // 20261020 ZJH 访问等级下拉的项
    bool startForTest();                                          // 20261020 ZJH 按「启动」
    bool stopForTest();                                           // 20261020 ZJH 按「停止」
    bool removeForTest();                                         // 20261020 ZJH 按「删除」（替人答「删」）
    QString bannerTextForTest() const;                            // 20261020 ZJH 消息条的字（不显示 = 空）
    QString bannerLevelForTest() const;                           // 20261020 ZJH 消息条的级别
    QString fieldLevelForTest(const QString& strKey) const;       // 20261020 ZJH 一项编辑器的着色级别
    bool fieldEnabledForTest(const QString& strKey) const;        // 20261020 ZJH 一项编辑器能不能改
    QVariant fieldValueForTest(const QString& strKey) const;      // 20261020 ZJH 一项编辑器此刻显示的值
    QString editorTraitsForTest(const QString& strKey) const;     // 20261020 ZJH 一项编辑器的种类与设置（「real|后缀|小数位|步长」「password」……）
    QString statusTextForTest() const;                            // 20261020 ZJH 页脚（操作反馈）
    QString stateTextForTest() const;                             // 20261020 ZJH 右栏状态行
    QString accessWarningForTest() const;                         // 20261020 ZJH 访问等级下面的提示（不显示 = 空）
    QString runningHintForTest() const;                           // 20261020 ZJH 提示行（运行中改会重起 / 做不了的原因；不显示 = 空）
    QString builtinTextForTest() const;                           // 20261020 ZJH 右栏内置条目的文字
    QString configNoteForTest() const;                            // 20261020 ZJH 配置读坏过的提示（不显示 = 空）
    bool pendingForTest() const;                                  // 20261020 ZJH 有没有防抖中的改动
    QStringList logLinesForTest() const;                          // 20261020 ZJH 日志框的行
    bool buttonEnabledForTest(const QString& strWhich) const;     // 20261020 ZJH 「start」/「stop」/「remove」/「add」/「rescan」能不能按

private:
    // 20261020 ZJH 左栏选中的是什么
    enum class Kind { None, Builtin, Instance };
    void rebuildList();                                // 20261020 ZJH 重建左栏（选回原来那一项；没了就置「没选」）
    void refreshListStates();                          // 20261020 ZJH 只刷左栏各行的状态（不动选中；行的集合变了整表重建）
    void refreshConfigNote();                          // 20261020 ZJH 配置读坏过的提示
    void onSelectionChanged();                         // 20261020 ZJH 换了选中：先交改动，再重建右栏
    void rebuildRight();                               // 20261020 ZJH 按选中重建右栏（滚动区内容 + 底部的显隐）
    void deferRebuildRight();                          // 20261020 ZJH 推迟一拍重建（从右栏自己的控件的槽里来）
    void buildInstancePanel(QWidget* pInner);          // 20261020 ZJH 实例的滚动区内容
    void buildBuiltinPanel(QWidget* pInner, const CommUiBuiltin& b);   // 20261020 ZJH 内置条目的滚动区内容
    QWidget* buildEditor(const CommUiParamSpec& spec, bool bEditable);  // 20261020 ZJH 一项参数的编辑器
    void onParamCommitted(const QString& strKey, const QVariant& vEditor);   // 20261020 ZJH 一项参数交值
    void onSettingsCommitted();                        // 20261020 ZJH 名字 / 访问等级 / 日志级别交值
    void validateAndSchedule();                        // 20261020 ZJH 校验、着色；没错：停手 0.3 s（停着）/ 1.5 s（运行中）生效
    void applyNow();                                   // 20261020 ZJH 把最近一份通过校验的改动交给钩子（存盘、运行中的重起）
    void commitFocusedEditor();                        // 20261020 ZJH 右栏里有焦点、打过字没交的编辑框：先让它交
    void applyValidationVisuals();                     // 20261020 ZJH 按校验结论给编辑器着色、压灰、出消息条
    void refreshInstanceStatus();                      // 20261020 ZJH 刷右栏状态行、按钮、提示（不重建编辑器）
    void refreshLog();                                 // 20261020 ZJH 刷日志框（原来在底就跟到底，不在底不动）
    void onStart();                                    // 20261020 ZJH 启动
    void onStop();                                     // 20261020 ZJH 停止
    void onRemove(bool bAskUser);                      // 20261020 ZJH 删除（bAskUser 假 = 用例替人答「删」）
    void onAdd(const QString& strPlugin);              // 20261020 ZJH 添加
    void showListMenu(const QPoint& pos);              // 20261020 ZJH 左栏右键菜单
    void fillAddMenu();                                // 20261020 ZJH 「添加」菜单（插件清单）
    bool canEdit() const;                              // 20261020 ZJH 当前用户有「通讯设置」
    bool currentInstance(CommUiInstance* pOut) const;  // 20261020 ZJH 宿主此刻的选中实例（没有 = 假）
    void setStatus(const QString& strText, bool bError);   // 20261020 ZJH 页脚

    CommHooks                    m_hooks;                    // 20261020 ZJH 组合根给的钩子
    QTreeWidget*                 m_pList = nullptr;          // 20261020 ZJH 左栏实例表
    QLabel*                      m_pLblConfigNote = nullptr;  // 20261020 ZJH 配置读坏过的提示（评审 B-I4）
    QPushButton*                 m_pBtnRescan = nullptr;     // 20261020 ZJH 刷新
    QPushButton*                 m_pBtnAdd = nullptr;        // 20261020 ZJH ＋ 添加插件实例
    QScrollArea*                 m_pScroll = nullptr;        // 20261020 ZJH 右栏滚动区（参数段）
    QWidget*                     m_pRightInner = nullptr;    // 20261020 ZJH 滚动区内容（随选中重建）
    QWidget*                     m_pBottom = nullptr;        // 20261020 ZJH 右栏底部（固定；只有选中实例时显示）
    InlineBanner*                m_pBanner = nullptr;        // 20261020 ZJH 消息条（20261028 ZJH P3-e：QLabel + 手拼底色 → 行内横幅三档）
    QString                      m_strBannerLevel;           // 20261028 ZJH P3-e：消息条的级别原样（info / warning / error，用例读；横幅自己的属性是 info / warn / error）
    QLabel*                      m_pLblRunningHint = nullptr;  // 20261020 ZJH 提示行
    QPushButton*                 m_pBtnStart = nullptr;      // 20261020 ZJH 启动
    QPushButton*                 m_pBtnStop = nullptr;       // 20261020 ZJH 停止
    QPushButton*                 m_pBtnRemove = nullptr;     // 20261020 ZJH 删除
    QPlainTextEdit*              m_pLog = nullptr;           // 20261020 ZJH 实例日志
    QLabel*                      m_pLblStatus = nullptr;     // 20261020 ZJH 页脚（操作反馈）
    QTimer*                      m_pApplyTimer = nullptr;    // 20261020 ZJH 停手再生效
    QTimer*                      m_pTickTimer = nullptr;     // 20261020 ZJH 页可见时 1 s 刷一次计数
    // 20261020 ZJH 滚动区里的控件（随滚动区重建；QPointer：重建后旧的自动置空）
    QPointer<QLineEdit>          m_pEditName;                // 20261020 ZJH 实例名
    QPointer<QComboBox>          m_pComboAccess;             // 20261020 ZJH 访问等级
    QPointer<QLabel>             m_pLblAccessWarn;           // 20261020 ZJH 含控制的常驻提示
    QPointer<QComboBox>          m_pComboLog;                // 20261020 ZJH 日志级别
    QPointer<QLabel>             m_pLblState;                // 20261020 ZJH 状态行
    QPointer<QLabel>             m_pLblStateDot;             // 20261028 ZJH P3-b：状态行前的圆点图标（原富文本里的 ● 字；与左栏同一种圆点）
    QPointer<QTreeWidget>        m_pParamTree;               // 20261020 ZJH 用户参数
    QPointer<QLabel>             m_pLblBuiltin;              // 20261020 ZJH 内置条目的说明
    QHash<QString, QPointer<QWidget>> m_mapEditors;          // 20261020 ZJH 键 → 编辑器
    QHash<QString, QTreeWidgetItem*>  m_mapParamItems;       // 20261020 ZJH 键 → 参数行（名称列放级别图标）
    // 20261020 ZJH 选中与编辑状态
    Kind                         m_eKind = Kind::None;       // 20261020 ZJH 选中的是什么
    int                          m_nSelId = 0;               // 20261020 ZJH 选中的实例编号（Instance）
    int                          m_nSelBuiltin = -1;         // 20261020 ZJH 选中的内置条目下标（Builtin）
    CommUiInstance               m_cur;                      // 20261020 ZJH 右栏正在编辑的那一份（交值后改它，可能含没通过校验的项）
    CommUiInstance               m_applyCfg;                 // 20261020 ZJH 最近一份通过校验、等着生效的配置（评审 A-I2）
    QVector<CommUiParamSpec>     m_vecSpecs;                 // 20261020 ZJH 这一实例插件的参数声明
    CommUiValidation             m_valid;                    // 20261020 ZJH 最近一次校验结论
    QString                      m_strApplyError;            // 20261020 ZJH 最近一次交给钩子的问题（消息条第一行）
    bool                         m_bDirty = false;           // 20261020 ZJH m_applyCfg 有没交给钩子的改动
    bool                         m_bRebuildQueued = false;   // 20261020 ZJH 已排了一次推迟重建
    std::function<bool()>        m_fnUndoRecording;          // 20261025 ZJH P2-b3b：此刻要不要登记
    std::function<void(const CommUndoStep&)> m_fnUndoRecord;  // 20261025 ZJH P2-b3b：登记一步
    bool                         m_bEditInSetup = false;     // 20261025 ZJH P2-b3b：等着生效的改动是调机态改的
    bool undoRecordingNow() const;                           // 20261025 ZJH P2-b3b：接了登记且此刻要登记
};

}   // namespace quartz::ui
