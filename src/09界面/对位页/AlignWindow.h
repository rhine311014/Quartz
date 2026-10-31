#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：「对位」窗口（规格 08 章、10 章 §3.17 S-UI P1 条目；计划 P1-6 第 1 条）。
//
// 形态照设备窗口（DeviceWindow）：非模态顶层窗口、组合根栈上单例、关窗只隐藏、组合根注入一组钩子（AlignHooks）、改了就生效。
// 五页：
//   · 工位：BV 工位列表与结构配置（系统级、平台、中间平台、位置与相机、PLC 通信、兼容开关、平台选项）+ 位置映射表
//     （位置 k ↔ Quartz 工位 ↔ 目标 / 对象 / 标定 Mark 节点 ↔ 候补数）。改了停手 1.5 s 写进方案并重装；非法值退回并标红。
//   · 品种：品种表（当前品种、名称）、精度与次数、延时、求解、补偿方式、目标补偿、候补；补偿 25 组 + 基础、下料 25 组、
//     目标固定补偿 25 组、品种级曝光 / 增益。改了即写运行数据（引擎下一条指令就用），写审计。切当前品种只在对位停着时。
//   · 标定：每品种每位置的标定结果只读查看（H、旋转中心、基准像点、标定轴位、φ、12 像点、评价与诊断逐条 OK / NG）。
//   · 导入：选 BV 的 VSConfig 目录 → 导入钩子 → 显示导入报告；失败不覆盖。
//   · 运行：对位引擎起 / 停，每个 BV 工位的状态（最近指令、结果码、P / C / O / A、轮次、平台位、通信）。
// 本类只摆控件、转发用户动作、按信号刷新；判断、写回、审计、重装都在 AlignPageModel（测试直接驱动它）。
// 改动要「对位设置」权限（入口已过调机态与权限两道闸，提交时 AlignPageModel 再查一次）。
// ============================================================================
#include "AlignHooks.h"   // AlignHooks、AlignTone
#include <QElapsedTimer>  // 20261007 ZJH P2-5b 示教一步等了多久
#include <QPointF>        // 20261007 ZJH P2-5b 示教偏移
#include <QVector>        // 20261007 ZJH P2-5b 示教偏移表

#include <QJsonObject>    // 字段编辑器的取值来源
#include <QString>        // 文字
#include <QWidget>        // 顶层窗口
#include <functional>     // 编辑器提交回调

class QCheckBox;          // 20261031 ZJH 前向声明：各页的勾选框
class QComboBox;          // 20261031 ZJH 前向声明：工位、品种、槽等下拉
class QLabel;             // 20261031 ZJH 前向声明：状态行与说明标签
class QLineEdit;          // 20261031 ZJH 前向声明：导入目录输入框
class QListWidget;        // 20261031 ZJH 前向声明：品种列表
class QPlainTextEdit;     // 20261031 ZJH 前向声明：导入报告全文
class QPushButton;    // 20261031 ZJH 前向声明：各页按钮
class QRadioButton;   // 20261007 ZJH P2-5b 示教页的模式
class QScrollArea;    // 20261031 ZJH 前向声明：字段区滚动容器
class QTabWidget;     // 20261031 ZJH 前向声明：页签
class QTableWidget;   // 20261031 ZJH 前向声明：各张表格
class QTableWidgetItem;  // 20261031 ZJH 前向声明：表格的一格
class QTimer;            // 20261031 ZJH 前向声明：运行页与示教页的定时器
class QGridLayout;       // 20261031 ZJH 前向声明：字段编辑器摆放用的网格

namespace quartz::ui {

class AlignPageModel;  // 20261031 ZJH 前向声明：逻辑层（判断、写回、审计、重装都在它）
struct AlignFieldSpec;  // 20261031 ZJH 前向声明：字段描述

// 20261031 ZJH 「对位」窗口：只摆控件、转发用户动作、按信号刷新
class AlignWindow : public QWidget {
    Q_OBJECT
public:
    explicit AlignWindow(AlignHooks hooks, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：组合根注入钩子，建逻辑层与各页
    ~AlignWindow() override;         // 20261031 ZJH 析构：各部件与逻辑层是子对象，随窗口一起销毁

    void open();                     // 20261005 ZJH 按方案现况刷新全部页，显示并置前
    // 20261027 ZJH P2-h3（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：挂成主窗口调机态的一页时用这两个——
    // enterPage = open 去掉显示 / 置前；leavePage = 原来关窗做的事（停手中的结构改动当场写掉）
    void enterPage();
    void leavePage();                // 20261031 ZJH 离开这一页时调：停手中的结构改动当场写掉
    void refresh();                  // 20261005 ZJH 只刷新不弹窗（同一份方案的刷新：攒着的结构改动先写掉）
    // 20261006 ZJH 评审 m3：换了方案（换型）之后的刷新——攒着的结构改动属于旧方案，作废不写（AlignPageModel::reloadForNewSolution），再按新方案重读
    void refreshForNewSolution();
    AlignPageModel* model() const;   // 20261005 ZJH 逻辑层（组合根接信号、截图夹具用）
    // 20261025 ZJH P2-b5b：本窗口里按 Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z 走主窗口同一条路（闸、编辑区、底栏都一样），结果写本窗口的状态行
    void setUndoRedoFn(std::function<QString(bool bUndo, bool* pOk)> fn);
    // 20261007 ZJH P2-5b 用例与截图夹具：切到某一页（0 工位 / 1 品种 / 2 标定 / 3 导入 / 4 运行 / 5 虚拟对象）
    void showPage(int nIndex);
    // 20261007 ZJH P2-5b 用例与截图夹具：虚拟对象页点一步（与点按钮同一条路）；返回被前置校验拦下的原因（空 = 投出去了或钩子失败，看状态行）
    QString teachStepForTest(int nStep, int nPos);
    QString teachStatusText() const { return m_strTeachText; }   // 20261007 ZJH 虚拟对象页状态行
    // 20261007 ZJH P2-5b 评审 M2 / m3 用例：换顶上的工位下拉（与用户选一项同一条路，下拉灰着也照换——核的是换了之后的收场）、下拉亮没亮、
    // 「保存」亮没亮（= 本页算过偏移）、示教一步最多等多久（缺省按该工位手动选点上限 + 30 s）
    void selectWorkstationForTest(int nIndex);
    bool workstationComboEnabled() const;                        // 20261031 ZJH 用例：顶上工位下拉亮没亮
    bool teachSaveEnabled() const;  // 20261031 ZJH 用例：「保存」亮没亮
    void setTeachWaitLimitForTest(qint64 nMs) { m_nTeachWaitLimitForTestMs = nMs; }  // 20261031 ZJH 用例：设示教一步最多等多久（0 = 按工位配置算）
    QString productCellText(int nRow, int nCol) const;           // 20261007 ZJH 补偿表一格的显示文字（μm 显示用例）
    QStringList offsetHeaders() const;                            // 20261007 ZJH 补偿表表头（μm 显示用例）
    bool importOwnTransferChecked() const;                        // 20261007 ZJH 导入页「各位置用自己的取图变换」勾没勾（缺省不勾）

signals:
    // 20261005 ZJH 方案的 align 段被改了（已置脏）：组合根据此让编辑器 / 运行画面跟着刷新
    void solutionEdited();
    // 20261007 ZJH P2-5a「改模板」：位置映射表某行的「改模板 ▾」点了某个 Mark 节点——组合根切调机态、编辑区跳到它（BV UI-24 的 Quartz 形态）
    void templateEditRequested(const QString& strStation, const QString& strNode);

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20261005 ZJH 关窗前把停手中的结构改动当场写掉
    void showEvent(QShowEvent* pEvent) override;     // 20261005 ZJH 露面时开始轮询运行状态
    void hideEvent(QHideEvent* pEvent) override;     // 20261005 ZJH 隐藏时停止轮询

private:
    // ---- 公用 ----
    int currentWs() const;                           // 20261005 ZJH 顶上工位下拉选中的 BV 工位（−1 = 没有）
    void refreshWsCombo();                           // 20261005 ZJH 按草稿重填工位下拉（尽量选回原来那个）
    void onWsChanged();                              // 20261005 ZJH 换了工位：结构 / 品种 / 标定三页跟着换
    void setStatus(QLabel* pLabel, const QString& strText, AlignTone eTone);   // 20261005 ZJH 状态行（取主题文字色）
    void applyToneToItem(QTableWidgetItem* pItem, AlignTone eTone) const;     // 20261005 ZJH 表格一格上色
    void reapplyTones();                             // 20261005 ZJH 换主题后重新上色
    // 20261005 ZJH 按字段描述在网格里摆一组「标签 + 编辑器」（每行两组）；fnCommit 在用户改了值时被调（参数 = 路径、新值）
    void addFieldEditors(QGridLayout* pGrid, int* pnRow, const QVector<AlignFieldSpec>& vecSpecs, const QJsonObject& joValues,
                         bool bEditable, const std::function<void(const QString&, const QJsonValue&)>& fnCommit);
    // 20261031 ZJH 建一个字段的编辑器：按字段种类挑控件，用户改了值调提交回调
    QWidget* makeFieldEditor(const AlignFieldSpec& spec, const QJsonValue& value, bool bEditable,
                             const std::function<void(const QString&, const QJsonValue&)>& fnCommit);

    // ---- 工位页 ----
    QWidget* buildStructurePage();
    void rebuildStructureEditors();                  // 20261005 ZJH 按草稿重建结构页（重读、退回、加删工位后）
    void scheduleStructureRebuild();                 // 20261005 ZJH 推迟一拍重建（发信号的编辑器自己不能在它的信号里被删）
    void rebuildPositionTable();                     // 20261005 ZJH 位置映射表（位置数 / 工位改了要重填节点下拉）
    void schedulePositionRebuild();                  // 20261005 ZJH 推迟一拍重建位置映射表
    void onStructureCommit(const QString& strPath, const QJsonValue& value, bool bSystem);   // 20261005 ZJH 结构字段被改
    void onAddWorkstation();                         // 20261005 ZJH 「添加工位」
    void onRemoveWorkstation();                      // 20261005 ZJH 「删除工位」（先确认）

    // ---- 品种页 ----
    QWidget* buildProductPage();
    void refreshProductPage();                       // 20261005 ZJH 品种列表 + 选中品种的全部编辑器
    void refreshProductListTexts();                  // 20261005 ZJH 只刷品种列表的文字（改名、当前标注），不重建编辑器
    void rebuildProductEditors();                    // 20261005 ZJH 选中品种的字段与四张表
    void fillOffsetTables(const QJsonObject& joProduct, bool bEditable);   // 20261005 ZJH 补偿 / 下料 / 目标固定补偿 / 相机四张表
    void onOffsetItemChanged(QTableWidgetItem* pItem);   // 20261005 ZJH 补偿类表格一格被改
    void onSetCurrentProduct();                      // 20261005 ZJH 「设为当前品种」
    int currentProduct() const;                      // 20261005 ZJH 品种列表选中的品种（−1 = 没有）

    // ---- 标定页 ----
    QWidget* buildCalibPage();
    void refreshCalibProducts();                     // 20261005 ZJH 重填标定页的品种下拉与槽下拉
    void refreshCalibView();                         // 20261005 ZJH 按选中的品种 / 槽重填两张表

    // ---- 导入页 ----
    QWidget* buildImportPage();
    void onBrowseImport();                           // 20261005 ZJH 「选择…」目录
    void onRunImport();                              // 20261005 ZJH 「导入」

    // ---- 运行页 ----
    QWidget* buildRunPage();
    void refreshRunPage();                           // 20261005 ZJH 起停按钮与状态表（定时）

    // ---- 20261007 ZJH P2-5b 虚拟对象页（虚拟对象示教，08 §4.4.2、UI-34；BV CDlgCalcuVirtualObject 的 Quartz 形态：对位窗口里一页，不弹窗）----
    QWidget* buildTeachPage();
    void refreshTeachPage();                         // 20261007 ZJH 按工位重摆位置行、扩展号、按钮可用与提示
    QString onTeachStep(int nStep, int nPos);        // 20261007 ZJH 点了一步：前置校验 → 投给引擎 → 等结果（返回拦下的原因）
    void pollTeach();                                // 20261007 ZJH 等一步的结果（引擎示教状态的 nSeq 涨 1）
    void setTeachStatus(const QString& strText, AlignTone eTone);   // 20261007 ZJH 状态行
    // 20261007 ZJH P2-5b 评审 m2：本页本次会话的「已搜到」标志与算过的偏移一并作废（换工位 / 换品种 / 换扩展号 / 引擎起停）
    void clearTeachSession();
    // 20261007 ZJH P2-5b 评审 M2：进入 / 结束「等一步」——等待期间顶上工位下拉灰着（页等的是投递时那个工位）
    void setTeachWaiting(bool bWaiting);
    AlignPageModel* m_pModel = nullptr;      // 20261005 ZJH 逻辑层（子对象）
    std::function<QString(bool, bool*)> m_fnUndoRedo;   // 20261025 ZJH P2-b5b：撤 / 重做（主窗口那一条路）
    QComboBox* m_pWsCombo = nullptr;         // 20261005 ZJH 顶上的 BV 工位下拉（data = 工位下标）
    QTabWidget* m_pTabs = nullptr;           // 20261005 ZJH 五个页签
    bool m_bRebuilding = false;              // 20261005 ZJH 正在按数据重填编辑器（这期间编辑器发的改动信号不算用户改动）
    // 20261005 ZJH 工位页
    QScrollArea* m_pStructScroll = nullptr;  // 20261005 ZJH 字段区滚动容器
    QPushButton* m_pBtnAddWs = nullptr;      // 20261005 ZJH 添加工位
    QPushButton* m_pBtnRemoveWs = nullptr;   // 20261005 ZJH 删除工位
    QTableWidget* m_pPosTable = nullptr;     // 20261005 ZJH 位置映射表（重建结构页时一起建）
    QLabel* m_pLblStruct = nullptr;          // 20261005 ZJH 结构页状态行
    QString m_strStructText;                 // 20261005 ZJH 状态行文字（换主题重新上色用）
    AlignTone m_eStructTone = AlignTone::Normal;   // 20261005 ZJH 状态行语气
    bool m_bStructRebuildQueued = false;     // 20261005 ZJH 结构页重建已排队
    bool m_bPosRebuildQueued = false;        // 20261005 ZJH 位置表重建已排队
    // 20261005 ZJH 品种页
    QListWidget* m_pProductList = nullptr;   // 20261005 ZJH 品种列表（data = 品种下标）
    QPushButton* m_pBtnSetCurrent = nullptr;  // 20261005 ZJH 设为当前品种
    QScrollArea* m_pProductScroll = nullptr;  // 20261005 ZJH 字段区滚动容器
    QTableWidget* m_pOffsetTable = nullptr;  // 20261005 ZJH 补偿值 0（基础）+ 1..25
    QTableWidget* m_pBenchTable = nullptr;   // 20261005 ZJH 下料补偿 1..25
    QTableWidget* m_pFixTable = nullptr;     // 20261005 ZJH 目标固定补偿 1..25
    QTableWidget* m_pCameraTable = nullptr;  // 20261005 ZJH 品种级相机（曝光 / 增益）
    QLabel* m_pLblProduct = nullptr;         // 20261005 ZJH 品种页状态行
    QString m_strProductText;                // 20261005 ZJH 状态行文字
    AlignTone m_eProductTone = AlignTone::Normal;   // 20261005 ZJH 状态行语气
    bool m_bFillingTables = false;           // 20261005 ZJH 正在填表（itemChanged 不算用户改动）
    bool m_bOwnProductEdit = false;          // 20261005 ZJH 正在提交本页编辑器的改动（随后的 productsChanged 不整页重建）
    // 20261005 ZJH 标定页
    QComboBox* m_pCalibProduct = nullptr;    // 20261005 ZJH 品种下拉（data = 品种下标）
    QComboBox* m_pCalibSlot = nullptr;       // 20261005 ZJH 槽下拉（data = 槽号）
    QLabel* m_pLblCalibSummary = nullptr;    // 20261005 ZJH 摘要 / 没有标定的提示
    QTableWidget* m_pCalibTable = nullptr;   // 20261005 ZJH 项 / 值 / 判定
    QTableWidget* m_pPointTable = nullptr;   // 20261005 ZJH 12 个走位像点
    // 20261005 ZJH 导入页
    QLineEdit* m_pImportDir = nullptr;       // 20261005 ZJH VSConfig 目录
    QCheckBox* m_pImportAllow = nullptr;     // 20261005 ZJH 不支持的项只标记、照样导入（预演）
    QCheckBox* m_pImportOwnTransfer = nullptr;   // 20261007 ZJH P2-5b 共用相机各位置用自己的取图变换（R-127，缺省不勾 = 照 BV）
    QPushButton* m_pBtnImport = nullptr;     // 20261005 ZJH 导入
    QLabel* m_pLblImport = nullptr;          // 20261005 ZJH 导入结论
    QString m_strImportText;                 // 20261005 ZJH 结论文字
    AlignTone m_eImportTone = AlignTone::Normal;   // 20261005 ZJH 结论语气
    QPlainTextEdit* m_pImportReport = nullptr;     // 20261005 ZJH 导入报告全文
    // 20261005 ZJH 运行页
    QPushButton* m_pBtnStart = nullptr;      // 20261005 ZJH 启动对位
    QPushButton* m_pBtnStop = nullptr;       // 20261005 ZJH 停止对位
    QLabel* m_pLblEngine = nullptr;          // 20261005 ZJH 引擎状态 / 起停失败原因
    QString m_strEngineText;                 // 20261005 ZJH 状态文字
    AlignTone m_eEngineTone = AlignTone::Normal;   // 20261005 ZJH 状态语气
    QTableWidget* m_pRunTable = nullptr;     // 20261005 ZJH 各工位状态
    QTimer* m_pRunTimer = nullptr;           // 20261005 ZJH 窗口可见时 500 ms 一次刷新运行页
    // 20261007 ZJH P2-5b 工位页「显示专家项」（Quartz 自己加的修正开关这类）
    QCheckBox* m_pShowExpert = nullptr;      // 20261007 ZJH 勾选框
    // 20261007 ZJH P2-5b 虚拟对象页
    QComboBox* m_pTeachEx = nullptr;         // 20261007 ZJH 扩展号（1..扩展数+1）
    QRadioButton* m_pTeachOnline = nullptr;  // 20261007 ZJH 在线搜索
    QRadioButton* m_pTeachManual = nullptr;  // 20261007 ZJH 手动输入偏移
    QTableWidget* m_pTeachTable = nullptr;   // 20261007 ZJH 每个示教位置一行
    QPushButton* m_pBtnTeachCompute = nullptr;   // 20261007 ZJH 计算偏移
    QPushButton* m_pBtnTeachSave = nullptr;      // 20261007 ZJH 保存
    QLabel* m_pLblTeach = nullptr;           // 20261007 ZJH 状态行
    QLabel* m_pLblTeachHint = nullptr;       // 20261007 ZJH 页说明（品种没开虚拟对象时的提示）
    QString m_strTeachText;                  // 20261007 ZJH 状态行文字
    AlignTone m_eTeachTone = AlignTone::Normal;   // 20261007 ZJH 状态行语气
    QTimer* m_pTeachTimer = nullptr;         // 20261007 ZJH 等结果的轮询（150 ms，只在等时跑）
    QElapsedTimer m_teachWait;               // 20261007 ZJH 这一步等了多久（超过上限按没回应）
    bool m_bTeachWaiting = false;            // 20261007 ZJH 正在等一步
    // 20261007 ZJH P2-5b 评审 m3：按请求号认自己那一步（原来按 nSeq 涨 1 认——超时后迟到的完成会被下一步认领）
    quint64 m_nTeachPendingReq = 0;          // 20261007 ZJH 在等的那一步的请求号（引擎分配）
    // 20261007 ZJH P2-5b 评审 M2：投递时的工位名——轮询按它取状态（原来按当前下拉取，等待中切工位就认了别的工位的步数与偏移）
    QString m_strTeachPendingWs;
    AlignTeachRequest m_teachPendingReq;     // 20261007 ZJH 在等的那一步（「保存」成功后按它记审计，评审 m1）
    qint64 m_nTeachWaitLimitMs = 0;          // 20261007 ZJH 这一步最多等多久（评审 m3：该工位手动选点上限 + 30 s）
    int m_nTeachPendingStep = 0;             // 20261007 ZJH 在等的是哪一步（AlignTeachStep 的整数值）
    int m_nTeachPendingPos = 0;              // 20261007 ZJH 在等的位置
    AlignTeachState m_teachState;            // 20261007 ZJH 最近一次取到的引擎示教状态
    QVector<QPointF> m_vecTeachOffsets;      // 20261007 ZJH 算出来的偏移（N 个，存的就是它）
    bool m_bTeachHasOffsets = false;         // 20261007 ZJH 算过没有
    // 20261007 ZJH P2-5b 评审 m2：本页本次会话搜成功过的位置（BV vbPosIndex / vbVirtualPosIndex：搜成功置真、搜失败置假）
    QVector<bool> m_vecTeachObjFound;        // 20261007 ZJH 对象
    QVector<bool> m_vecTeachVirFound;        // 20261007 ZJH 虚拟对象
    int m_nTeachProduct = -2;                // 20261007 ZJH 这些标志属于哪个当前品种（−2 = 还没看过；换了就作废）
    qint64 m_nTeachWaitLimitForTestMs = 0;   // 20261007 ZJH P2-5b 评审 m3 用例：等一步的上限（0 = 按工位配置算）
};

}  // namespace quartz::ui
