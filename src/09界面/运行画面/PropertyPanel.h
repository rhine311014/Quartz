#pragma once
#include "PropertyModel.h"
#include <functional>   // 20260925 ZJH B2：「选…」的提供者
#include <QDeadlineTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QMap>
#include <QSet>   // 20260914 ZJH M1-T5：m_setHiddenTiers
#include <QString>
#include <QVariantMap>
#include <QWidget>

class QTreeWidget;  // 20261031 ZJH 前置声明：参数树控件，只在 .cpp 里用到完整定义
class QTreeWidgetItem;  // 20261031 ZJH 前置声明：参数树的一行
class QLabel;           // 20261031 ZJH 前置声明：标题与只读值标签
class QPushButton;      // 20261031 ZJH 前置声明：「仍然写入」按钮
class QTimer;   // 20261012 ZJH Q5-T6

namespace quartz::ui {

class InlineBanner;   // 20261028 ZJH P3-e：提示条与引用问题行换成统一的行内横幅（ThemedWidgets.h）

// 20261021 ZJH Q17：多键的有序选择器（勾选 + 上移 / 下移，从上到下就是层序）；取消返回假、*pStrOut 不动。属性面板与工作区共用
bool pickOrderedKeys(QWidget* pParent, const QString& strLabel, const QString& strTip, const QStringList& lstSelected, const QStringList& lstRest, QString* pStrOut);

// 20260907 ZJH 属性面板（U1-a Task 3，从 S1-b 那版悬浮属性抽屉抽取）：只认 PropertyModel 的行，不认识任何
// 具体算子；编辑完成（回车/失焦/选中变化）才提交，提交结果回显钳制后的值——这一整套逻辑与旧版抽屉完全一致，
// 逐函数原样迁入（showNode/refresh/applyRoi/rebuild/makeEditor/commitFromEditor/showCorrections）。
// 唯一新增：setReadOnly(true) 后 rebuild() 走只读分支，第二列放纯文字 QLabel 而不建可交互编辑器——
// 运行画面右栏「参数」页签用只读模式查看当前值，U1-b 的流程编辑器按可编辑模式复用同一个类，不必另写一份。
// 本类不再像旧版抽屉那样假定自己是悬浮在图像上的浮层：不设固定宽度、不画不透明背景，
// 摆在哪儿、多大交给外层布局决定（QSS 已经给 QWidget 基底上了色，普通面板嵌进任意容器都不会露底）。
// 生命周期：持 Solution& 与 ToolRegistry& 的引用，两者都活得比本控件久（main.cpp 的声明顺序保证）
class PropertyPanel : public QWidget {
    Q_OBJECT
public:
    // 20261031 ZJH 构造：持方案与算子注册表的引用，搭好标题、参数树与提示条
    PropertyPanel(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    void showNode(const QString& strStation, const QString& strNode);   // 空节点名 = 清空
    void refresh();                                                      // 重新读方案里的值（训练后、外部改参后）
    // 20260907 ZJH 只读开关：true 时 rebuild() 只显示文字不建编辑器，且 commitFromEditor 直接短路——
    // 双保险：既不给用户递交互控件，也不给任何意外调用（比如外部误调 applyRoi）留下真能改方案的口子
    void setReadOnly(bool bReadOnly);
    // 20260925 ZJH B2：「选…」要的两样东西，宿主提供（都可以不给）。
    // 流程：编辑器给**草稿**——刚连上还没应用的线，上游候选也要算进去；不给就用方案现行流程。
    // 试跑值：「节点.字段」→ 上一次本地试跑的值预览；不给就不显示值那一列
    void setFlowProvider(std::function<vision::Flow()> fn) { m_fnFlow = std::move(fn); }
    // 20261031 ZJH 宿主注入「节点.字段 → 试跑值」的取值函数，供「选…」显示值列
    void setFieldValueProvider(std::function<QString(const QString&)> fn) { m_fnFieldValue = std::move(fn); }
    // 20260927 ZJH ②：编辑器注入「草稿里有没有这个名字」——面板在方案名空间里体检，引用了编辑器里改名 / 新拖、还没应用的名字时
    // 要说「还没应用」，不能只说「不在流程里」（画布上明明看得见它）。节点设置窗口不注入
    void setDraftNameProbe(std::function<bool(const QString& strStation, const QString& strName)> fn) { m_fnDraftHasName = std::move(fn); }
    // 20261007 ZJH P2-5a 提交闸（宿主注入，可空）：一次提交写进方案之前问一声「这样改合法吗」，返回非空 = 不写，原因摆在提示条上、
    // 编辑器退回旧值。BV 粗定位节点的模板级键靠它按插件同一套跨键规则（训练角上下限、精定位越界…）先拦——
    // Solution::setParam 只做单键钳位，跨键不合法的值进了方案，工位那边的 applyParams 整份拒收、只在日志里说一句，界面看不出来
    using CommitGuardFn = std::function<QString(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value)>;
    void setCommitGuard(CommitGuardFn fn) { m_fnCommitGuard = std::move(fn); }  // 20261031 ZJH 宿主注入提交闸，空函数 = 不拦

    // 20260922 ZJH **参数面板绝不该决定窗口有多宽**（用户 09-22：「退出按钮不见了」）。
    //
    // 实测出来的机理，不是推断：`拟合直线` 的「角度容差」与「直线度上限」两个判定参数
    // varMax = 1e9、nDecimals = 3，于是编辑器是个要显示 `1000000000.000°` 的 QDoubleSpinBox——
    // 量过：它的 minimumSizeHint 是 **138 px**，而普通参数（0.1~1.0，两位小数）只要 **62 px**，差 76 px。
    // 这 76 px 会被运行画面那个 12 列**等拉伸**网格放大：本面板占 3 列，
    // 它要 W 则整个网格要 12/3 × W = **4W**——面板多要 76 px，窗口就要多 300 px。
    // 于是窗口被撑得比屏幕还宽，顶栏右侧的「系统设置 / 主题 / 退出」整段被推出屏幕，
    // **用户连退出按钮都点不到**。
    //
    // 这个缺陷一直都在，只是此前本面板住在独立的编辑器窗口里，撑坏的是那扇窗；
    // 窗口收敛（09-22）把它挪进主窗口之后，撑坏的就成了主窗口。
    //
    // 为什么不去改那两个参数的 varMax：**varMin/varMax 进 ParamSignature**
    // （`类型名|下界|上界`），改了会让主从两端的规格对不上 ⇒ 判为不兼容 ⇒ **停线**。
    // 界面上的显示宽度问题不该用"改算子规格"去解。
    //
    // 所以这里把本面板的最小宽钉死：内容比它宽就在面板内部横向滚动，
    // 由**面板自己**消化，绝不外溢给窗口。高度不限（纵向本来就滚）
    QSize minimumSizeHint() const override;
    // 20260914 ZJH M1-T5：不显示某些档的参数。节点设置窗口用它把 Judge 档（上下限）藏起来——
    // 上下限从此只在「判定」页改。两处都能改同一个数，用户改了一处看另一处没变，就会以为软件坏了
    void setHiddenTiers(const QSet<abi::ParamTier>& setTiers);
    bool readOnly() const { return m_bReadOnly; }  // 20261031 ZJH 当前是否只读模式
    // 20260907 ZJH ROI 编辑确定后由外层调回来：把新 ROI 提交进方案（与手改数值同一条通路）；
    // 只读模式下会被 commitFromEditor 的只读短路吞掉（不生效、不发信号），调用方理论上不该在只读面板上调这个
    void applyRoi(const QString& strKey, const QVariantMap& roi);
    // 20261012 ZJH Q5-T6（裁定 Q5-R6）：取样 / 一键调优写过的键在编辑器上强调色描边与字 nMs 毫秒。按「工位 / 节点」（方案名）记：
    // 面板显示别的节点时不亮、期内换回来照亮；rebuild 造编辑器时贴属性 tuned（全局样式表认它），到期定时器摘掉
    void setTunedKeys(const QString& strStation, const QString& strNode, const QStringList& lstKeys, int nMs = 3000);
    QStringList tunedKeys() const;   // 用例读：此刻带 tuned 的编辑器的键
    QString station() const { return m_model.station(); }  // 20261031 ZJH 当前显示的工位名，来自行模型
    QString node() const { return m_model.node(); }        // 20261031 ZJH 当前显示的节点名，来自行模型

signals:
    // 20260907 ZJH 用户点了 Roi 行的「在图上编辑」：转给外层挂 drawing object；只读模式下这一行连按钮都不显示，永不发出
    void roiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    // 20260907 ZJH 用户点了 Button 类型参数（形状匹配的「训练」）：只读模式下 Button 行整体不显示，永不发出
    void buttonPressed(const QString& strKey);
    // 20260907 ZJH 一个键提交成功：只读模式下 commitFromEditor 直接短路，永不发出
    void paramCommitted(const QString& strKey);
    // 20261021 ZJH Q17 评审 B-F8：提示条写了一句（拒绝 / 修正 / 被引用闸拦下）——面板不上屏时宿主转到顶栏；bCanForce = 挂着「仍然写入」
    void hintShown(const QString& strText, bool bError, bool bCanForce);

private:
    void rebuild();                                    // 按行模型重建整棵树
    QWidget* makeEditor(const PropertyRow& row);       // 按 ParamType 造编辑器（可编辑模式）
    // 20260907 ZJH 只读模式的第二列：数值/枚举/布尔转成人读文字，Roi 显示摘要，Button 不建（调用方对 Button 整行 continue，不会调用本函数）
    QWidget* makeReadOnlyLabel(const PropertyRow& row);
    void commitFromEditor(const QString& strKey, const QVariant& value);  // 20261031 ZJH 把编辑器交上来的值提交进方案，并回显钳位结果
    void showCorrections(const QStringList& lstFixes, const QString& strErr);  // 20261031 ZJH 在提示条上显示修正项或拒绝原因
    // 20260914 ZJH M0（缺口存档 U-09）：把提示条重新上一遍色。提示条的红/橙是**手算**的行内样式表
    // （`color: #rrggbb`），令牌里的颜色值本身会随深浅主题变，而已经写进样式表的那串十六进制不会——
    // Theme 重新生成全局 QSS 这一步救不了行内样式。故本类必须订阅 Theme::changed 主动调这一句，
    // 否则切主题那一刻提示条会停在上一套配色上，直到下一次提交才被顺带刷新
    void applyHintColor();
    // 20260927 ZJH ②：这次提交会不会**新引入**引用错误（与提交前比差集，原有的不算）。返回给人看的若干句；空 = 放行
    QStringList newRefErrorsFor(const QString& strKey, const QVariant& value) const;
    // 20260927 ZJH ②：重算本节点在运行中的方案里的引用问题，写到常驻那一行
    void refreshRefNote();
    // 20260930 ZJH P6g：参数名列按最长标签定宽（夹在 150 与树视口一半之间）；用户手动拖过就不再动。见 .cpp
    void fitNameColumn();
protected:
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;   // 20260930 ZJH P6g：树视口变宽变窄时重算参数名列宽
private:

    vision::Solution&            m_solution;                        // 20261031 ZJH 方案引用：提交参数、读当前值都走它
    const vision::ToolRegistry&  m_registry;                        // 20261031 ZJH 算子注册表引用：查参数规格用
    PropertyModel                m_model;  // 20261031 ZJH 行模型：把节点参数整理成一行行给面板摆
    bool                         m_bReadOnly = false;                 // 20261031 ZJH 真 = 只读模式，只显示文字不建编辑器
    std::function<vision::Flow()>                   m_fnFlow;         // 20260925 ZJH B2：见 setFlowProvider
    std::function<QString(const QString&)>          m_fnFieldValue;   // 20260925 ZJH B2：见 setFieldValueProvider
    QSet<abi::ParamTier>         m_setHiddenTiers;   // 20260914 ZJH M1-T5：rebuild 时跳过这些档   // 20260907 ZJH 缺省可编辑：与旧版抽屉原行为一致，只读是显式选择
    QTreeWidget*                 m_pTree = nullptr;          // 20261031 ZJH 参数树：第一列参数名，第二列编辑器或文字
    bool                         m_bUserSizedCol0 = false;   // 20260930 ZJH P6g：用户手动拖过参数名列（之后不再自动定宽）
    bool                         m_bAutoSizingCol0 = false;  // 20260930 ZJH P6g：程序正在改列宽（挡掉 sectionResized 的误判）
    QLabel*                      m_pTitle = nullptr;   // 20260904 ZJH 顶部标题「<工位> / <节点>」：rebuild() 动态改它的文字
    InlineBanner*                m_pHint = nullptr;     // 20260904 ZJH 底部提示条：显示修正回显或拒绝原因（20261028 ZJH P3-e：自己染色的 QLabel → 行内横幅）
    // 20260927 ZJH ②：引用闸拦下提交时摆出来的「仍然写入」（非模态：提交可能由失焦 / 切窗触发，在那里弹模态框会嵌套事件循环）
    QPushButton*                 m_pForceWrite = nullptr;
    InlineBanner*                m_pRefNote = nullptr;  // 20260927 ZJH ②：常驻一行——本节点在运行中的方案里还有哪些引用问题（20261028 ZJH P3-e：行内横幅）
    bool                         m_bRefNoteError = false;   // 常驻行里有没有错误（决定红 / 琥珀；切主题重新上色要用）
    bool                         m_bBypassRefGate = false;  // 「仍然写入」那一次提交跳过引用闸
    // 20260927 ZJH ② 复查 R2（K12）：varShown = 被拦下那一刻面板上这个键的值；之后方案里的值变了（外部提交）就作废
    struct PendingForce { QString strStation, strNode, strKey; QVariant value; QVariant varShown; };
public:
    // 20260927 ZJH ② 复查 C12：作废被引用闸拦下的那次提交（收起「仍然写入」、清掉那句红字）。
    // 面板自己在换节点 / 切只读时调；关窗、换型前由宿主窗口调——只按工位名 / 节点名核对挡不住「换了配方、名字相同」
    void discardPendingForce();
    bool clickForceWrite();   // 20261021 ZJH Q17 评审 B-F8：点「仍然写入」（宿主顶栏那颗转过来；没挂着 = 假）
private:
    PendingForce                 m_pendingForce;            // 被拦下的那一次提交（点「仍然写入」时核对仍是同一工位 / 节点 / 键）
    std::function<bool(const QString&, const QString&)> m_fnDraftHasName;   // 20260927 ZJH ②：见 setDraftNameProbe
    CommitGuardFn                m_fnCommitGuard;           // 20261007 ZJH P2-5a：见 setCommitGuard（空 = 不拦）
    // 20260914 ZJH M0（U-09）：提示条当前是哪一档，切主题时据此重新取色。只存"哪一档"不存颜色值——
    // 颜色是令牌的函数，存下来就会与令牌脱钩，正是这一条缺口原本的成因
    enum class HintKind { None, Rejected, Fixed };
    HintKind                     m_hintKind = HintKind::None;  // 20261031 ZJH 提示条当前档位，切主题时据此重新上色
    QMap<QString, QWidget*>      m_mapEditors;          // 键 → 编辑器，refresh 时按值回写；只读模式下始终为空（没有编辑器可回写）
    // 20261012 ZJH Q5-T6 调过的参数高亮
    QString                      m_strTunedStation;     // 高亮属于哪个工位
    QString                      m_strTunedNode;        // 哪个节点（方案名）
    QSet<QString>                m_setTunedKeys;        // 高亮的键
    QDeadlineTimer               m_tunedDeadline;       // 到期
    QTimer*                      m_pTunedTimer = nullptr;   // 到期摘掉（单发，懒建）
    void applyTunedMarks();                             // 按高亮表给编辑器贴 / 摘属性 tuned
};

}
