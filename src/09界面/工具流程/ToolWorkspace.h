#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T5 工具工作区（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §4，照 MERLIC workspace_connections 与原型第 7 版）：
//   上方：前序卡片（上半蓝底写工具，下半白底写结果名）→ 蓝色弧线落到参数页签；输入触发卡片在右上，虚线落到「⚡ 触发器」
//   面板（深蓝边框）：左缘竖排名称签；上沿参数页签（图像图标 / 引用「↳ 值」/ 数值「↳ ‹ 值 ›」，名字在下，「+」加）、右上「+ ⚡ 触发器」与 × 删除；
//                    中间图像（预览条，启动时放进来一次）+ 右侧可收起的快速信息；下沿结果页签（名字在上，▼ 可拖，「+」加）、右下「默认 触发器 ⚡」/「条件 ⚡」
//   下方：后续卡片（上半白底写参数名，下半蓝底写工具）；最底下「放在此处以创建连接」放置区；右下状态栏「实例名：耗时」
// 连接在页签上右键「连接自… / 连接至… / 断开连接」从候选里选（候选来自 ToolConnect 的纯函数）。本部件不写任何东西：只发信号，编辑器经守卫执行
// ============================================================================
#include "CpkQuickAdd.h"        // 20261110 ZJH P3：结果右键「加入 CPK 统计」的状态
#include "DisplayPack.h"         // vision::NodeBrief
#include "Flow.h"
#include "ToolWorkspaceRows.h"   // WsModel
#include "PlcRows.h"             // 20261101 ZJH P2-3：输出分配表的行（用例口 commitPlcRows 的参数）

#include <functional>               // 20261101 ZJH P2-3：开表格的用例钩子

#include <QDeadlineTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QHash>            // 20261012 ZJH Q5-T6：页签本体表
#include <QPointer>
#include <QSet>             // 20261012 ZJH Q5-T6：高亮的键
#include <QString>
#include <QStringList>
#include <QVariant>   // 20261021 ZJH Q17-P1：paramEdited 的值
#include <QVector>    // 20261021 ZJH Q17-P4：选择排按钮
#include <QWidget>

class QFrame;  // 20261031 ZJH 前置声明：面板与放置区的边框
class QHBoxLayout;  // 20261031 ZJH 前置声明：页签行与卡片行用的横向布局
class QLayout;      // 20261104 ZJH P2b 前置声明：卡片行、图下读数的换行排布（WrapLayout 派生自它）
class QLabel;  // 20261031 ZJH 前置声明：快速信息与状态栏的文字
class QMenu;   // 20261015 ZJH Q13c-T3：addExposeActions 的参数
class QPushButton;  // 20261101 ZJH F2：黄条上的「把这一帧设为基准」
class QSplitter;    // 20261103 ZJH S1a：图像位与说明栏之间的分割器（说明栏收回时插回去）
class QTabWidget;   // 20261021 ZJH Q17-P2：说明栏
class QTimer;       // 20261031 ZJH 前置声明：调过参数高亮到期的单发计时器
class QToolButton;  // 20261031 ZJH 前置声明：加号、删除、返回等小按钮
class QVBoxLayout;  // 20261031 ZJH 前置声明：竖向布局

namespace quartz::ui {
class PlcRowsDialog;  // 20261101 ZJH P2-3：输出分配表对话框（开表格的用例钩子的参数）
class EmptyState;     // 20261028 ZJH P3-g：空状态
class RegionHeader;   // 20261028 ZJH P3-i：区块标题条
class InlineBanner;   // 20261102 ZJH P3-2：「未标定」行内提示
}

namespace quartz::vision {
class ToolRegistry;  // 20261031 ZJH 前置声明：算子注册表，本类只借用不拥有
}

namespace quartz::ui {

// 20261104 ZJH P2a：参数 / 结果为什么不能开放成配方参数 / 结果（空 = 能开放）——工具不在流程里、参数锁定、对应表里一种类型都没有。
// 工作区页签（exposeRefusal）与整页右栏的行共用这一份判定
QString wsExposeRefusal(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const QString& strNode, const QString& strRef, bool bParam);
// 20261104 ZJH P2a：往菜单里加开放项——已开放（strExposed 非空）：「取消开放「名」」；没开放：「设为配方参数 / 结果」，strWhy 非空时灰着、原因拼在字后。
// 工作区页签右键（addExposeActions）与整页右栏行的右键共用这一份（菜单前面已有项时先加分隔线）
void addWsExposeActions(QMenu& menu, QObject* pCtx, const QString& strExposed, const QString& strWhy, bool bParam,
                        const std::function<void()>& fnExpose, const std::function<void()>& fnUnexpose);
// 20261104 ZJH P2 评审第 3 条：引用格式文字参数（发送模板这类，t.nRefFormat >= 0）的「选引用…」——候选按「这个参数要什么」收（上游节点、上游字段），
// 弹 pickNodeRef（同属性面板「选…」）。strNode = 写到哪个工具（群组里是成员）。点了确定且值变了 = 真、*pOut 是新值；取消 / 没改 / 不是引用格式 = 假。
// 工作区页签右键与整页右栏行的右键共用这一份（结果都经 paramEdited 交编辑器：过引用闸、进撤销栈）
bool wsPickRef(QWidget* pParent, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const WsParamTab& t, QString* pOut);

// 20261031 ZJH 工具面板：选中工具四周摆参数与结果页签和前后卡片，只发信号不写方案
class ToolWorkspace : public QWidget {
    Q_OBJECT
public:
    explicit ToolWorkspace(QWidget* pParent = nullptr);  // 20261031 ZJH 建面板的各行与说明栏

    void setImageWidget(QWidget* pImage);   // 图像（预览条）：放进面板中间（换父一次；之后一直住在这里）
    void setModel(const WsModel& model, const vision::Flow& flowEff, const vision::ToolRegistry* pRegistry);   // 换内容（选中、拓扑、参数变了都重给）
    void setLastRun(const vision::NodeBrief* pBrief);   // 上次在这个工具上的结果（快速信息与状态栏；空 = 没跑过）
    const WsModel& model() const { return m_model; }    // 20261031 ZJH 当前显示模型，用例与宿主读

    // ---- 20261011 ZJH 用例（与用户在菜单里选 / 点 / 拖同一条路）----
    QStringList paramTabKeys() const;                     // 参数页签的键（顺序）
    QStringList resultTabFields() const;                  // 结果页签的字段（顺序）
    QStringList cardNodes(int nWhich) const;              // 卡片的工具：0 前序、1 后续、2 输入触发、3 输出触发
    bool tabUnset(const QString& strKey) const;           // 参数页签标黄了没有
    QString statusText() const;                           // 状态栏全文
    bool chooseSource(const QString& strKey, const QString& strSrc, const QString& strField);    // 参数页签「连接自…」里选一项（不在候选里 = 假）
    bool chooseTarget(const QString& strField, const QString& strNode, const QString& strKey);   // 结果页签「连接至…」里选一项
    bool dropResult(const QString& strField, const QString& strNode, const QString& strKey);     // 结果拖到放置区、再在弹出的候选里选一项
    bool chooseDisconnect(const QString& strKey, const QString& strSrc);                         // 参数页签「断开连接」
    bool stepNumber(const QString& strKey, int nDir);     // 数值页签点 ‹（-1）/ ›（+1）
    bool editNumber(const QString& strKey, double dValue);   // 数值页签双击输入
    bool addParamTab(const QString& strKey);              // 参数「+」里选一项
    bool addResultTab(const QString& strField);           // 结果「+」里选一项
    bool addTriggerFrom(const QString& strSrc);           // 触发器「+」里选一项
    bool removeTriggerFrom(const QString& strSrc);        // 触发器页签右键「断开」
    // 20261011 ZJH Q2d：条件工具下沿的两个分支页签（用例口，与右键菜单同一条路）
    bool elseTabVisible() const;                          // 「默认 ⚡」页签露着没有（只有条件工具有）
    bool addBranchTo(const QString& strTarget, bool bElse);   // 「条件 ✓」/「默认 ⚡」页签菜单里选一个目标（不在候选里 = 假）
    bool removeBranchTo(const QString& strTarget);        // 两个分支页签菜单里的「断开」
    bool activateCard(const QString& strNode);            // 双击卡片（不在卡片里 = 假）
    QString deleteButtonTip() const;                      // 20261011 ZJH Q2d 评审 B-M3：× 的悬停提示（群组要说清删的是群组）
    // 20261012 ZJH Q5-T6（裁定 Q5-R6）：取样 / 一键调优写过的键在页签上强调色描边 nMs 毫秒。按工具名记（群组里按成员认）；
    // 期内重建照亮、到期清。瞬时状态，不进显示模型（WsModel 的 operator== 不看它，模型没变不重建这条规矩照旧）
    void setTunedKeys(const QString& strNode, const QStringList& lstKeys, int nMs = 3000);
    QStringList tunedTabIds() const;                      // 用例读：此刻描着边的页签（tabId）
    // 20261011 ZJH Q2b 评审：重建计数与行内输入（与双击值同一条路）
    int rebuildCount() const { return m_nRebuilds; }      // 页签与卡片整排重建过几次
    bool beginNumberEdit(const QString& strKey, const QString& strText);   // 在数值页签上开行内输入框、填进 strText（不提交）
    bool numberEditing() const;                           // 行内输入框还开着
    void cancelNumberEdit();                              // 关掉行内输入框、不提交（Esc）
    // 20261104 ZJH P1 评审第 8 条：行内输入框开着就当场交值（与回车 / 失焦同一个处理：写开框时抓下的目标、关框、补做推迟的重建）。
    // 宿主换掉工作区那一格之前调——不先交的话，藏工作区那一刻失焦才交，交值又经信号回来摆那一格（重入）。没开着 / 已交过：什么都不做、交回假
    bool commitNumberEdit();
    // 20261015 ZJH Q13c-T3（设计 2026-10-15-quartz-q13c-interface-design R8）：开放成配方参数 / 结果（用例口，与页签右键菜单同一条路）。
    // strTabId = 页签标识（群组里是「成员.键」）；页签不在、不能开放（菜单里灰着）、已开放 / 没开放时返回假
    bool exposeTab(const QString& strTabId, bool bParam);         // 「设为配方参数 / 设为配方结果」
    bool unexposeTab(const QString& strTabId, bool bParam);       // 「取消开放」
    QString tabExposedName(const QString& strTabId, bool bParam) const;   // 页签上的开放名（没开放 / 页签不在 = 空）
    QString exposeRefusal(const QString& strTabId, bool bParam) const;    // 「设为…」灰着的原因（能开放 = 空；已开放的页签给的是「取消开放」，调用方先判，这里不管）
    // ---- 20261021 ZJH Q17-P1（设计 R1）：新种类页签的用例口（与点 / 选 / 输入同一条路）----
    bool stepParam(const QString& strKey, int nDir);                 // 数值 / 下拉页签点 ‹（-1）/ ›（+1）；别的种类 = 假
    bool setParam(const QString& strKey, const QVariant& value);     // 下拉选一项 / 开关切到 / 文字输入 / 路径选好（数值走 editNumber）；种类不对 = 假
    bool pressTraining(const QString& strKey);                       // 右上训练区点区域 / 按钮页签
    bool collapseTab(const QString& strKey, bool bParam);            // 页签右键「收起」（只有「+」加的能收）
    QStringList trainingTabKeys() const;                             // 训练区的页签键（顺序）
    bool setMultiImages(const QString& strKey, const QStringList& lstKeys);   // 20261021 ZJH Q17 用例口：多张输入图按这个顺序（与选择器点「确定」同一条路；不是多图页签 = 假）
    QString tabHover(const QString& strKey) const;                   // 20261021 ZJH Q17 评审 用例口：参数页签的悬停全文（没有这个页签 = 空）
    QWidget* inlineEditor() const;                                   // 20261021 ZJH Q17 评审 用例口：开着的行内输入框（没有 = 空；按 Esc 用）
    QString paramTabText(const QString& strKey) const;               // 页签上显示的值文字（用例看）
    // ---- 20261102 ZJH P4-3（用户 11-01 现场走查第 3 条「枚举参数看不到选项」）：选项不多于 8 个的下拉页签摆成带 ▾ 的下拉按钮、单击弹出全部选项；
    // 多于 8 个的照旧 ‹ 值 ›，值上也带 ▾、单击弹列表 ----
    bool enumArrowsShown(const QString& strKey) const;               // 用例看：下拉页签露着 ‹ › 没有（不是下拉页签 = 假）
    bool enumHasChevron(const QString& strKey) const;                // 用例看：值上带 ▾ 没有（不是下拉页签 = 假）
    QStringList enumMenuTexts(const QString& strKey) const;          // 用例看：单击值弹出的各项的字（不是下拉页签 = 空）
    bool pickEnumOption(const QString& strKey, const QString& strValue);   // 用例口：弹出的选项里点一项（不在选项里 = 假；与菜单项同一条路）
    // ---- 20261102 ZJH P4-4（第 4 条「图片文件夹选成了文件」）：路径页签选目录还是选文件，与属性表同一口径（vision::effectiveParamType）----
    bool pathTabFolder(const QString& strKey) const;                 // 用例看：路径页签选目录（真）还是选文件（不是路径页签 = 假）
    // ---- 20261021 ZJH Q17-P2（设计 R2）：右侧说明栏是页签框——第一页「快速信息」，宿主再挂别的页（全部结果、检查器）----
    void addSidePage(QWidget* pPage, const QString& strTitle);       // 挂一页（换父到说明栏；挂过的再挂只改标题）
    void setSidePageShown(QWidget* pPage, bool bShown);              // 这一页露不露（装配工位才露「检查器」）
    void showSidePage(QWidget* pPage);                               // 切到这一页（说明栏收着就先展开）
    QStringList sidePageTitles() const;                              // 露着的页的标题（顺序；用例看）
    bool sidePageShown(QWidget* pPage) const;                        // 这一页露着没有（没挂 = 假）
    // ---- 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」）：说明栏可以整个交给宿主——检测工位调机态摆进整页右栏下块，
    // 装配排法收回到图像右边（原样子）。说明栏是普通部件（不含原生 HALCON 窗口），可以换父 ----
    QTabWidget* sideTabs() const { return m_pSideTabs; }             // 说明栏本体（交出去之后宿主把它 addWidget 进自己的布局）
    void setSideHandedOut(bool bOut);                                // 真 = 交给宿主（藏收 / 展开钮；宿主随后换父摆放）；假 = 收回分割器右边、按原来的收 / 展开露藏
    bool sideHandedOut() const { return m_bSideOut; }                // 20261103 ZJH 说明栏此刻交在宿主那里
    // 挂在最前一页（整页右栏的「最近一次」）：没选工具时也留在这一页（别的宿主页没选工具时切回快速信息）；挂过的再挂只改标题
    void insertLeadSidePage(QWidget* pPage, const QString& strTitle);
    // ---- 20261021 ZJH Q17-P4（设计 R4，方案 A）：装配工位的节点面板 ----
    void setAssemblyMode(bool bOn);                                  // 主干结构锁定：不画前序 / 后续 / 触发卡片、不出 × / 放置区 / 连接菜单
    bool assemblyMode() const { return m_bAsmMode; }                 // 20261031 ZJH 是否处于装配工位的节点面板模式
    void setBackButton(const QString& strText);                      // 左上返回按钮（空 = 不露；装配工位写「‹ 阶段板」）
    bool clickBack();                                                // 用例口：点返回（不露 = 假）
    // 20261027 ZJH P2-h4（裁定 h-10）：右上「更多设置…」——只在节点设置窗口里才有的几页（规则表、穴位示教、幅值曲线、标准形状、模板包……）从这里进；
    // 宿主按「这个工具在不在窗口里有东西可调」开关
    void setMoreButton(bool bShown);
    bool clickMore();                                                // 用例口：点「更多设置…」（不露 = 假）
    void setImageChoices(const QStringList& lstChoices, int nCurrent);   // 图位上方一排选择（拍照工步：它拍的各拍照位置）；空 = 不露
    QStringList imageChoices() const { return m_lstImageChoices; }   // 用例看
    int imageChoice() const { return m_nImageChoice; }               // 用例看：选中的（没有 = -1）
    bool chooseImage(int nIndex);                                    // 用例口：点一项（越界 = 假）
    void setExtraInfo(const QStringList& lstLines);                  // 快速信息末尾加几行（装配工步：卡片同款的本轮摘要）；空 = 不加
    QString infoPlainText() const;                                   // 用例看：快速信息的纯文字
    QString nameText() const;                                        // 用例看：左缘名称签的字
    bool sideOpen() const { return m_bInfoOpen; }                    // 说明栏展开着没有
    // ---- 20261101 ZJH F2（用户 11-01「位置修正根本没法用」）：跟随基准的工具标题旁写跟随谁（20261103 ZJH 位置修正的黄条、来源下拉随它删掉）----
    QString followText() const;                                      // 用例看：标题旁「跟随：X」（不跟随 = 空）
    QString followTip() const;                                       // 用例看：它的悬停
    // ---- 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写的「通道」改下拉、「输出分配表」写摘要点开表格 ----
    void setPlcChannels(const QStringList& lstChannels);             // 宿主给：方案 comm 段里能读写寄存器的通道（变了且选着 PLC 工具就重摆）
    void setSendChannels(const QStringList& lstChannels);            // 20261101 ZJH P2 追加：宿主给「发送结果」能发报文的通道（文本 / ASCII；变了且选着它就重摆）
    QStringList plcChannelChoices() const;                           // 用例看：通道下拉的候选（不含最后那项「新建 PLC 通道…」）
    QString plcChannelText(const QString& strTabId = QStringLiteral("channel")) const;   // 用例看：通道格上的字（不是 PLC 通道格 = 空）
    bool pickPlcChannel(const QString& strTabId, const QString& strChannel);   // 用例口：下拉里点一个通道（不在候选里 = 假；与菜单项同一条路）
    bool requestNewPlcChannel(const QString& strTabId = QStringLiteral("channel"));   // 用例口：下拉最后一项「新建 PLC 通道…」（不是通道格 = 假）
    QStringList channelMenuTexts(const QString& strTabId = QStringLiteral("channel")) const;   // 用例看：通道格点开的下拉里各项的字（分隔线不算；不是通道格 = 空）
    QString plcRowsText(const QString& strTabId = QStringLiteral("rows")) const;   // 用例看：分配表格上的摘要（不是分配表格 = 空）
    bool commitPlcRows(const QString& strTabId, const QVector<abi::PlcRowSpec>& vecRows);   // 用例口：表格交值（与对话框交值同一条路：写回 rows）
    bool openPlcRows(const QString& strTabId = QStringLiteral("rows"));   // 用例口：点分配表格打开表格编辑（与点按钮同一条路）
    void setPlcRowsDialogHook(std::function<void(PlcRowsDialog&)> fn) { m_fnRowsHook = std::move(fn); }   // 用例注入：开表格时不 exec、交给它操作（空 = 真弹）
    // ---- 20261102 ZJH P3-2（用户 11-01 现场走查第 9 条「测量只给 px」）：工位没标定、选中的工具有像素单位的结果时，
    // 快速信息页顶上一条行内提示「未标定：结果是像素（px）」+「去标定」（不弹窗）----
    void setStationCalibrated(bool bCalibrated);                     // 宿主给：这个工位标定了没有（变了就重摆提示；缺省按标定过，不露）
    // 20261104 ZJH P2a：提示「该不该露」（wsCalibHintDue，与露在哪无关）——说明栏交给整页右栏时快速信息页不再露这条，由右栏上块露（宿主接 calibHintDueChanged）
    bool calibHintDue() const { return m_bCalibDue; }
    bool calibHintShown() const;                                     // 用例看：提示露着没有
    QString calibHintText() const;                                   // 用例看：提示那句话（不露 = 空）
    bool clickCalib();                                               // 用例口：点「去标定」（不露 = 假；与用户点同一条路）
    // ---- 20261102 ZJH P3-3（用户 11-01 现场走查第 10 条「判定入口难找」）：结果页签右键「设上下限…」----
    QStringList targetMenuTexts(const QString& strField);            // 用例看：结果页签右键菜单里各项的字（子菜单写标题、分隔线不算；弹不出菜单 = 空）
    bool requestLimits(const QString& strField);                     // 用例口：点「设上下限…」（不是数值结果页签 = 假；与菜单项同一条路）
    // 20261110 ZJH P3 一键进 CPK：结果页签 / 读数右键「加入 CPK 统计」。宿主给状态函数（工具名 = 草稿名，群组里是成员；字段）——不给 = 菜单不出这一项
    using CpkStateFn = std::function<CpkQuickState(const QString& strNode, const QString& strField)>;
    void setCpkStateFn(CpkStateFn fn) { m_fnCpkState = std::move(fn); }
    bool requestCpkAdd(const QString& strField);                     // 20261110 ZJH P3 用例口：点「加入 CPK 统计」（不是能加的数值结果 / 已加过 = 假；与菜单项同一条路）
    // ---- 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2，原型工具页）：检测排法的工具页——开关缺省是旧样子（装配节点工作区、独立编辑器照旧）----
    //   现场档参数全部上卡（卡片行放不下换行，不撑宽）；参数 / 结果「+」不露（加卡片 / 加读数挪进卡片 / 读数的右键）；
    //   输入图 / 引用的连接器页签收成标题条上一句「← 接在「X」后面」（点开能改连接），输入图另做一张下拉卡；结果做成图下的大读数（数值大字 + 名 + 单位，没过标红）；
    //   连接部件（前序 / 后续卡片、放置区、触发页签、输出端口条）只在左栏工具流程是「画布」时露
    void setFieldLayout(bool bOn);                                   // 真 = 检测排法（宿主接管、说明栏交到整页右栏时开）；假 = 旧样子（缺省）
    bool fieldLayout() const { return m_bFieldLayout && !m_bAsmMode; }   // 此刻按检测排法摆（开着且不在装配模式）——编辑器出模型时按它选 WsLayout
    void setCanvasMode(bool bCanvas);                                // 宿主给：左栏工具流程此刻是不是「画布」（缺省真；旧样子不看它）
    bool canvasMode() const { return m_bCanvasMode; }                // 用例看
    bool wiringShown() const;                                        // 用例看：数据连接部件此刻露没露（后续卡片行、放置区、输出端口条都按这一条；20261104 ZJH P2 评审第 2 条：触发页签不归它）
    bool triggerTabsShown() const;                                   // 20261104 ZJH P2 评审第 2 条 用例看：输入 / 输出触发页签露着没有（列表模式也露）
    QStringList triggerInMenuTexts();                                // 20261104 ZJH 用例看：输入「触发器」页签右键菜单各项（子菜单写标题；分隔线不算；弹不出 = 空）
    QString cardsHintText() const;                                   // 20261104 ZJH P2 评审第 6 条 用例看：卡片行空时那一行提示（不露 = 空）
    QStringList blankCardsMenuTexts();                               // 20261104 ZJH 用例看：卡片行空白处（含那一行提示）右键菜单各项（弹不出 = 空）
    bool addButtonsShown() const;                                    // 用例看：参数 / 结果「+」有一颗露着没有（看自己的藏起标志，不看父窗口显没显示）
    QStringList cardKeys() const;                                    // 用例看：卡片行里的卡（tabId，顺序；旧样子 = 空）
    QString inputLineText() const;                                   // 用例看：标题条上那一句（不露 = 空）
    bool inputLineWarn() const;                                      // 用例看：那一句里有没有标黄的段
    QStringList inputMenuTexts();                                    // 用例看：点那一句弹出的菜单各项（子菜单写标题；分隔线不算；弹不出 = 空）
    QStringList readoutFields() const;                               // 用例看：图下读数（tabId，顺序；不露 = 空）
    QString readoutText(const QString& strTabId) const;              // 用例看：某一项读数上的字「值 | 名 单位」（没有这一项 = 空）
    bool readoutNg(const QString& strTabId) const;                   // 用例看：某一项标红了没有
    // 20261104 ZJH P3c（设计 §4 P3「卡尺」：图下读数补「可选的边几条、位置跟着谁走」）：读数末尾的说明项（WsModel::vecNotes；不是结果字段，没有右键连接 / 上下限）
    QStringList readoutNoteIds() const;                              // 用例看：说明项的标识（顺序；不露 = 空）
    QString readoutNoteText(const QString& strId) const;             // 用例看：某一项上的字「大字 | 名」（没有这一项 = 空）
    bool clickReadoutImage(const QString& strTabId);                 // 用例口：点图像类读数小签（不是图像类 / 没有 = 假；与人点同一条路）
    QStringList cardMenuTexts(const QString& strTabId);              // 用例看：某张卡右键菜单各项的字（子菜单写标题；分隔线不算；没有这张卡 = 空）
    QStringList addCardMenuTexts();                                  // 用例看：「加到卡片上」子菜单各项（档名小节不算）
    QStringList readoutMenuTexts(const QString& strTabId);           // 用例看：某一项读数右键菜单各项（同 targetMenuTexts 的写法）
    QStringList addReadoutMenuTexts();                               // 用例看：「加一项读数」子菜单各项
    QStringList imageCardChoices(const QString& strTabId);           // 用例看：输入图卡下拉里的各项「工具 · 图」（不是输入图卡 = 空；选一项走 chooseSource，同人点）
    QString imageCardText(const QString& strTabId) const;            // 用例看：输入图卡上写的此刻读哪张（不是输入图卡 = 空）
    // ---- 20261104 ZJH P3a（设计 §4 P3「图像源」）：某一类工具的专用卡片——宿主给一块部件（图像源的相机 / 曝光 / 增益 / 触发……卡片），
    // 选中这一类工具、按检测排法摆时代替通用卡片行（同一位置；换父进面板一次，普通部件）；别的时候藏着。旧样子、装配模式照旧用通用页签 ----
    void setTypeCards(const QString& strType, QWidget* pCards);
    bool typeCardsShown() const;                                     // 用例看：专用卡片此刻露着没有（看自己的藏起标志）
    // ---- 20261111 ZJH S1（节点设置窗口退役）：某一类工具的专用面板——宿主给一块部件（计算工具的规则表），选中这一类工具时占图像位
    // （那一类工具没有图可看；预览条与空状态让位、读数留在下面），别的时候藏着；可按多类工具各给一块。检测排法与旧样子都露（「更多设置…」两种排法都有）。
    void setTypePanel(const QString& strType, QWidget* pPanel);
    bool typePanelShown(const QString& strType) const;               // 用例看：这一类的专用面板此刻露着没有（看自己的藏起标志）
    // ---- 20261104 ZJH P3a（设计 §4 P3「图集收成图下一条可展开的带」）：图下一条带（宿主给，摆在读数下面；露不露归宿主）----
    void setImageStrip(QWidget* pStrip);
    RegionHeader* regionHeader() const { return m_pHeader; }         // 20261028 ZJH P3-i：顶上的「工具面板」区块标题条（用例看）
    EmptyState* runEmptyState() const { return m_pRunEmpty; }        // 20261028 ZJH P3-g：「还没试跑」空状态（用例看）
    EmptyState* emptyState() const { return m_pEmptyHint; }          // 20261028 ZJH P3-g：「还没选工具」空状态（用例看）

signals:
    void connectRequested(const QString& strNode, const QString& strKey, const QString& strSrc, const QString& strField);   // 参数接到 源.字段
    void disconnectRequested(const QString& strNode, const QString& strKey, const QString& strSrc);                         // 参数不再读这个源
    void valueEdited(const QString& strNode, const QString& strKey, double dValue);                                          // 数值改了
    void triggerAddRequested(const QString& strSrc, const QString& strNode);                                                 // 加触发连接
    void triggerRemoveRequested(const QString& strSrc, const QString& strNode);                                              // 去掉触发连接
    void branchAddRequested(const QString& strGate, const QString& strTarget, bool bElse);                                  // 20261011 ZJH Q2d：条件连一支（bElse = 默认支）
    void branchRemoveRequested(const QString& strGate, const QString& strTarget);                                           // 20261011 ZJH Q2d：断开条件的一支
    void nodeActivated(const QString& strNode);                                                                              // 双击卡片：切到那个工具
    void deleteRequested(const QString& strNode);                                                                            // × 删除工具
    void extraParamAdded(const QString& strNode, const QString& strKey);                                                     // 「+」加了一个参数页签
    void extraResultAdded(const QString& strNode, const QString& strField);                                                  // 「+」加了一个结果页签
    void undoRedoRequested(bool bUndo);                                                                                      // Ctrl+Z / Ctrl+Y
    // 20261015 ZJH Q13c-T3：页签右键开放 / 取消开放（strNode = 工具；群组里是成员；strRef = 参数键 / 结果字段）。编辑器起名、分位号、写进方案（可撤销）
    void exposeRequested(const QString& strNode, const QString& strRef, bool bParam);  // 20261015 ZJH 点了「设为配方参数 / 结果」时发；bParam = 参数还是结果
    void unexposeRequested(const QString& strNode, const QString& strRef, bool bParam);  // 20261015 ZJH 点了「取消开放」时发；参数同上
    // ---- 20261021 ZJH Q17-P1 ----
    void paramEdited(const QString& strNode, const QString& strKey, const QVariant& value);   // 下拉 / 开关 / 文字 / 路径页签改了值（编辑器经 setParamValue 写，可撤销）
    void roiRequested(const QString& strNode, const QString& strKey);      // 训练区点了区域页签：进图上框选
    void buttonRequested(const QString& strNode, const QString& strKey);   // 训练区点了按钮页签：训练、编辑掩模……
    void extraParamRemoved(const QString& strNode, const QString& strKey);   // 「+」加出来的参数页签右键「收起」
    void extraResultRemoved(const QString& strNode, const QString& strField);   // 「+」加出来的结果页签右键「收起」
    void backRequested();                                            // 20261021 ZJH Q17-P4：点了左上返回（宿主切回阶段板）
    void moreRequested();                                            // 20261027 ZJH P2-h4：点了「更多设置…」（宿主按当前工具开）
    void imageChoiceChosen(int nIndex);                              // 20261021 ZJH Q17-P4：图位上方选了一项（宿主换钉在预览条上的图）
    void trialRunRequested();                                        // 20261028 ZJH P3-g：点了「还没试跑」空状态上的「试跑一帧」（宿主走编辑器的试跑一帧）
    void plcChannelChosen(const QString& strNode, const QString& strChannel);   // 20261101 ZJH P2-1：PLC 读 / 写的通道下拉选了一个（编辑器写 channel，一步撤销）
    void plcChannelCreateRequested(const QString& strNode);                     // 20261101 ZJH P2-2：通道下拉最后一项「新建 PLC 通道…」（编辑器开对话框、写 comm 段并选进来，一步撤销）
    void calibRequested();                                                      // 20261102 ZJH P3-2：点了「未标定」提示上的「去标定」（编辑器转运行画面的标定入口）
    void calibHintDueChanged(bool bDue);                                        // 20261104 ZJH P2a：「未标定」提示该不该露变了（换工具、标定、装配模式；整页右栏上块跟着露 / 藏）
    void limitsRequested(const QString& strNode, const QString& strField);      // 20261102 ZJH P3-3：结果页签右键「设上下限…」（strNode = 工具，群组里是成员；编辑器转运行画面开上下限页）
    void cpkAddRequested(const QString& strNode, const QString& strField);      // 20261110 ZJH P3：点了「加入 CPK 统计」（strNode = 工具，群组里是成员；编辑器转运行画面写统计项）
    void fieldLayoutChanged(bool bOn);                                          // 20261104 ZJH P2b：按不按检测排法摆变了（setFieldLayout / 装配模式进出；编辑器按新出法重出模型）
    void resultImageRequested(const QString& strNode, const QString& strField); // 20261104 ZJH P2b：点了图像类读数小签（strNode = 工具，群组里是成员；编辑器让预览条显示那张图）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 卡片与页签之间的弧线箭头（画在行与行之间的空隙里）

private:
    void rebuild();                                                       // 按模型重摆页签与卡片
    void clearRow(QLayout* pRow);                                         // 删掉一行里的全部部件（20261104 ZJH P2b：横排与换行排布都收）
    // ---- 20261104 ZJH P2b ----
    void applyWiring();                                                   // 按排法与「列表 / 画布」摆连接部件的露藏（不重建页签）
    void fitScrollHeights();                                              // 20261104 ZJH P2 评审第 2 条：横向滚动区的高度按此刻露着的内容重算（露藏变了要跟）
    bool fillTriggerInMenu(QMenu& menu);                                  // 20261104 ZJH 输入「触发器」页签的菜单本体（原 showTriggerInMenu 的身子；没选工具 = 假）
    bool fillBlankCardsMenu(QMenu& menu);                                 // 20261104 ZJH 卡片行空白处右键的菜单本体（「加到卡片上」；没选 / 群组 = 假）
    void updateValuesInPlace(const WsModel& oldModel);                    // 20261104 ZJH P2 评审第 5 条：只有值变了——读数 / 结果页签原地改字、值变了的卡片单张换掉（不整块重建）
    void replaceCard(const WsParamTab& t);                                // 20261104 ZJH P2 评审第 5 条：卡片行里换掉这一张（同位置；旧的藏起、排着删）
    QWidget* makeImageCard(const WsParamTab& t);                          // 检测排法的输入图卡：名字 + 一颗下拉（点了列能读的图；多张输入图开有序选择器）
    QWidget* makeReadout(const WsResultTab& r);                           // 图下一项读数（数值：大字 + 名 + 单位；图像：能点的小签）
    QWidget* makeReadoutNote(const WsReadoutNote& n);                     // 20261104 ZJH P3c：读数末尾的一项说明（大字 + 名；右键交给读数行）
    void refreshInputLine();                                              // 按模型摆标题条上那一句
    bool fillSourceMenu(QMenu& menu, const QString& strTabId);            // 摆连接器的「连接自… / 断开」（原 showSourceMenu 的菜单本体；装配模式 / 没选 = 假）
    bool fillNumberMenu(QMenu& menu, const QString& strTabId);            // 摆可编辑页签的右键（原 showNumberMenu 的菜单本体；检测排法另加「加到卡片上」）
    void fillMoreParamsMenu(QMenu& menu);                                 // 摆「+」那一份候选（按档分组、名 + 此刻的值；原 showMoreParamsMenu 的本体）
    void fillMoreResultsMenu(QMenu& menu);                                // 摆结果「+」那一份候选（显示名）
    bool fillInputMenu(QMenu& menu);                                      // 摆标题那一句点开的菜单：每个连接器一个子菜单（同页签右键那一份）
    bool fillReadoutMenu(QMenu& menu, const QString& strTabId);           // 摆读数右键：结果页签那一份 + 「加一项读数」
    void showImageSourceMenu(const QString& strTabId, const QPoint& ptGlobal);   // 输入图卡的下拉：能读的图（多张输入图 = 有序选择器）
    bool fillImageSourceMenu(QMenu& menu, const QString& strTabId);      // 摆输入图卡下拉的各项（弹出与用例看同一份；不是单张输入图 = 假）
    QString refShownText(const WsParamTab& t) const;                      // 连接器此刻读的东西写成「工具 · 字段显示名」（多个用顿号；没连 = 「（没连）」）
    QWidget* makeParamTab(const WsParamTab& t);                           // 一个参数页签
    QWidget* makeResultTab(const WsResultTab& r);                         // 一个结果页签
    QWidget* makeCard(const WsCard& c, bool bPred);                       // 一张卡片
    void showSourceMenu(const QString& strKey, const QPoint& ptGlobal);   // 参数页签右键菜单
    bool isPlcChannelTab(const WsParamTab& t) const;                      // 20261101 ZJH P2-1：这一格是不是通道下拉格（PLC 读 / 写；P2 追加：发送结果）
    bool isSendChannelTab(const WsParamTab& t) const;                     // 20261101 ZJH P2 追加：这一格是不是发送结果的通道格（候选是文本 / ASCII、没有新建项）
    QStringList channelChoicesFor(const WsParamTab& t) const;             // 20261101 ZJH P2 追加：这一格的候选（PLC：寄存器通道；发送结果：文本 / ASCII）
    void fillChannelMenu(QMenu& menu, const QString& strTabId) const;     // 20261101 ZJH P2 追加：摆通道下拉的各项（点开的菜单与用例看的同一份）
    void fillEnumMenu(QMenu& menu, const QString& strTabId) const;        // 20261102 ZJH P4-3：摆下拉页签点开的各项（点开的菜单与用例看的同一份）
    void refreshChannelTabs();                                            // 20261101 ZJH P2 追加：候选变了且露着通道格就重摆
    bool isPlcRowsTab(const WsParamTab& t) const;                         // 20261101 ZJH P2-3：这一格是不是 PLC 写的输出分配表格
    void showPlcChannelMenu(const QString& strTabId, const QPoint& ptGlobal);   // 20261101 ZJH P2-1：通道格点一下弹的候选
    void refreshFollow();                                                 // 20261101 ZJH F2：按模型摆标题旁的「跟随：X」
    // 结果页签右键菜单 / 放置区弹出（20261102 ZJH P3-3：bWithLimits = 带「设上下限…」，放置区弹出的连接候选传假）
    void showTargetMenu(const QString& strField, const QPoint& ptGlobal, bool bWithLimits = true);
    bool fillTargetMenu(QMenu& menu, const QString& strField, bool bWithLimits);   // 20261102 ZJH P3-3：摆菜单的各项（弹出与用例看同一份；弹不出 = 假）
    void showTriggerInMenu(const QPoint& ptGlobal);                       // 输入触发「+」与断开
    void showTriggerOutMenu(const QPoint& ptGlobal);                      // 输出触发：连接至与断开（条件工具 = 「条件」支）
    void showBranchMenu(bool bElse, const QPoint& ptGlobal);              // 20261011 ZJH Q2d：条件工具的分支页签菜单（连到谁 / 断开）
    void showNumberMenu(const QString& strKey, const QPoint& ptGlobal);   // 20261015 ZJH Q13c-T3：数值页签右键菜单（开放 / 取消开放）；20261021 ZJH Q17-P1：可编辑页签共用（加「收起」）
    void showMoreParamsMenu(const QPoint& ptGlobal);                      // 20261021 ZJH Q17-P1：参数「+」菜单（按档分组、中文名、此刻的值）
    void editTextValue(const WsParamTab& t, QWidget* pAnchor);            // 20261021 ZJH Q17-P1：文字页签的输入（单行就地、多行弹框）
    void choosePath(const WsParamTab& t);                                 // 20261021 ZJH Q17-P1：路径页签弹选择框
    void pickMultiImages(const QString& strTabId);                        // 20261021 ZJH Q17：多张输入图的有序选择器
    void pickRef(const QString& strTabId);                                // 20261021 ZJH Q17 评审 B-F3：文字页签的引用选择器（同属性面板「选…」）
    void typePath(const QString& strTabId);                               // 20261021 ZJH Q17 评审 B-F19：路径页签手输（能写 ${变量}）
    const WsParamTab* paramTab(const QString& strTabId) const;            // 20261021 ZJH Q17-P1：按标识找参数页签（没有 = 空）
    void addExposeActions(QMenu& menu, const QString& strTabId, bool bParam);   // 20261015 ZJH Q13c-T3：往菜单里加「设为配方参数 / 结果」或「取消开放」
    bool tabTarget(const QString& strTabId, bool bParam, QString* pNode, QString* pRef) const;   // 20261015 ZJH Q13c-T3：页签 → （工具 / 成员, 键）；页签不在 = 假
    QWidget* tabWidgetFor(const QString& strKey, bool bParam) const;      // 某个页签部件（箭头端点）
    void refreshInfo();                                                   // 快速信息与状态栏

    WsModel m_model;                                     // 显示模型
    vision::Flow m_flow;                                 // 候选按它算（草稿拓扑 + 方案参数）
    const vision::ToolRegistry* m_pRegistry = nullptr;   // 注册表（不拥有）
    bool m_bHaveRun = false;                             // 有上次结果
    vision::NodeBrief m_brief;                           // 上次结果
    bool m_bInfoOpen = true;                             // 快速信息展开着

    QWidget* m_pPredRow = nullptr;          // 上方卡片行
    QHBoxLayout* m_pPredL = nullptr;        // 前序卡片（左）
    QHBoxLayout* m_pTrigInL = nullptr;      // 输入触发卡片（右）
    QFrame* m_pPanel = nullptr;             // 面板（深蓝边框）
    QWidget* m_pNameTab = nullptr;          // 左缘竖排名称签（内部类 WsVertLabel）
    QHBoxLayout* m_pParamL = nullptr;       // 参数页签行
    QWidget* m_pParamScroll = nullptr;      // 20261104 ZJH P2b：参数页签行的横向滚动外壳（检测排法藏，换成卡片行）
    QWidget* m_pCardsHost = nullptr;        // 20261104 ZJH P2b：卡片行（换行排布；检测排法露）
    QLayout* m_pCardsL = nullptr;           // 20261104 ZJH P2b：卡片行的换行排布
    QWidget* m_pResultWrap = nullptr;       // 20261104 ZJH P2b：结果页签行的横向滚动外壳（输出端口条：检测排法只在画布时露）
    QWidget* m_pReadouts = nullptr;         // 20261104 ZJH P2b：图下读数（换行排布；检测排法露）
    QLayout* m_pReadoutsL = nullptr;        // 20261104 ZJH P2b：读数的换行排布
    QWidget* m_pInputLine = nullptr;        // 20261104 ZJH P2b：标题条上「← 接在「X」后面」那一句（各段一个标签）
    QHBoxLayout* m_pInputLineL = nullptr;   // 20261104 ZJH P2b：那一句的横排
    QVector<WsInputSeg> m_vecInputSegs;     // 20261104 ZJH P2b：那一句此刻的各段
    bool m_bFieldLayout = false;            // 20261104 ZJH P2b：宿主开了检测排法
    QHBoxLayout* m_pTopL = nullptr;         // 20261104 ZJH P3a：面板上沿那一行（专用卡片插在卡片行旁边）
    QPointer<QWidget> m_pTypeCards;         // 20261104 ZJH P3a：宿主给的专用卡片（没给 = 空；宿主先没了也不悬空）
    QString m_strTypeCardsType;             // 20261104 ZJH P3a：专用卡片归哪一类工具（类型名）
    QPointer<QWidget> m_pImageStrip;        // 20261104 ZJH P3a：图下那一条带（宿主给；没给 = 空）
    QHash<QString, QPointer<QWidget>> m_mapTypePanels;   // 20261111 ZJH S1：类型名 → 宿主给的专用面板（占图像位；宿主先没了也不悬空）
    bool m_bImageHiddenByPanel = false;     // 20261111 ZJH S1：预览条 / 空状态此刻是被专用面板让位藏起来的（专用面板走了才还回去）
    bool m_bCanvasMode = true;              // 20261104 ZJH P2b：左栏工具流程此刻是「画布」（缺省真）
    QHBoxLayout* m_pTrainL = nullptr;       // 20261021 ZJH Q17-P1：右上训练区（区域 / 按钮页签）
    QToolButton* m_pBtnAddParam = nullptr;  // 参数「+」
    QWidget* m_pTrigInTab = nullptr;        // 「⚡ 触发器」
    QToolButton* m_pBtnDelete = nullptr;    // × 删除
    QWidget* m_pImageHost = nullptr;        // 图像位
    QPointer<QWidget> m_pImage;             // 放进来的图像部件（预览条）
    EmptyState* m_pImageHint = nullptr;     // 没放图像时的提示（20261028 ZJH P3-g：改成空状态）
    EmptyState* m_pRunEmpty = nullptr;      // 20261028 ZJH P3-g：选了工具、还没试跑时快速信息下面的空状态（主按钮「试跑一帧」）
    RegionHeader* m_pHeader = nullptr;      // 20261028 ZJH P3-i：顶上的「工具面板」区块标题条
    QLabel* m_pInfo = nullptr;              // 快速信息
    QTabWidget* m_pSideTabs = nullptr;   // 20261021 ZJH Q17-P2：说明栏（页签框：快速信息 / 全部结果 / 检查器）
    QWidget* m_pInfoPage = nullptr;      // 20261103 ZJH S1a：「快速信息」那一页（前面可能插了「最近一次」，不能再按下标 0 认它）
    QPointer<QWidget> m_pLeadPage;       // 20261103 ZJH S1a：挂在最前、没选工具也不切走的那一页（「最近一次」；没有 = 空）
    QSplitter* m_pSideSplit = nullptr;   // 20261103 ZJH S1a：图像位与说明栏之间的分割器（说明栏收回时插回它右边）
    QList<int> m_lstSplitSizes;          // 20261103 ZJH S1a：交出去之前分割器两边的宽（收回时还原，人拖过的宽不丢）
    bool m_bSideOut = false;             // 20261103 ZJH S1a：说明栏交在宿主那里
    bool m_bAsmMode = false;                 // 20261021 ZJH Q17-P4：装配模式
    QToolButton* m_pBtnBack = nullptr;       // 20261021 ZJH Q17-P4：左上返回
    QToolButton* m_pBtnMore = nullptr;       // 20261027 ZJH P2-h4：右上「更多设置…」
    QWidget* m_pPredWrap = nullptr;          // 20261021 ZJH Q17-P4：前序卡片行的滚动外壳（装配模式藏）
    QWidget* m_pSuccWrap = nullptr;          // 20261021 ZJH Q17-P4：后续卡片行的滚动外壳（装配模式藏）
    QWidget* m_pChoiceRow = nullptr;         // 20261021 ZJH Q17-P4：图位上方的选择排
    QVector<QPointer<QToolButton>> m_vecChoiceBtns;   // 20261021 ZJH Q17-P4：选择排里的按钮（与 m_lstImageChoices 同序）
    QStringList m_lstImageChoices;           // 20261021 ZJH Q17-P4：选择项
    int m_nImageChoice = -1;                 // 20261021 ZJH Q17-P4：选中项（没有 = -1）
    QStringList m_lstExtraInfo;              // 20261021 ZJH Q17-P4：快速信息末尾的几行
    QToolButton* m_pBtnInfo = nullptr;      // 快速信息 › / ‹
    QHBoxLayout* m_pResultL = nullptr;      // 结果页签行
    QToolButton* m_pBtnAddResult = nullptr;  // 结果「+」
    QWidget* m_pTrigOutTab = nullptr;       // 「默认 触发器 ⚡」/「条件 ⚡」
    QHBoxLayout* m_pSuccL = nullptr;        // 后续卡片（左）
    QHBoxLayout* m_pTrigOutL = nullptr;     // 输出触发卡片（右）
    QWidget* m_pElseOutTab = nullptr;       // 20261011 ZJH Q2d：「默认 ⚡」（只有条件工具露）
    QHBoxLayout* m_pElseOutL = nullptr;     // 20261011 ZJH Q2d：默认支卡片（最右）
    QFrame* m_pDropZone = nullptr;          // 放置区
    QLabel* m_pStatus = nullptr;            // 状态栏
    EmptyState* m_pEmptyHint = nullptr;     // 没选工具时的一句话（20261028 ZJH P3-g：改成空状态）
    int m_nRebuilds = 0;                    // 20261011 ZJH Q2b 评审：整排重建次数（用例看）
    QPointer<QWidget> m_pNumberEdit;        // 20261011 ZJH Q2b 评审：开着的行内输入框
    bool m_bRebuildPending = false;         // 20261011 ZJH Q2b 评审 C2：行内输入时来了新模型，等输入收尾再重建
    void finishNumberEditing();             // 20261011 ZJH Q2b 评审 C2：行内输入收尾（提交或关掉）之后补做推迟的重建
    QWidget* wrapHScroll(QWidget* pContent);   // 20261011 ZJH Q2b 评审 C3：把一排装进只横向滚动的区（最小宽度不随个数涨）
    // 20261012 ZJH Q5-T6 调过的参数高亮
    QString m_strTunedNode;                         // 高亮属于哪个工具（草稿名）
    QSet<QString> m_setTunedKeys;                   // 高亮的键
    QDeadlineTimer m_tunedDeadline;                 // 到期
    QTimer* m_pTunedTimer = nullptr;                // 到期清（单发，懒建）
    QHash<QString, QPointer<QFrame>> m_mapTabBodies;   // 本轮重建造的参数页签本体（tabId → 本体；旧的藏着等 deleteLater，不在里面）
    // ---- 20261101 ZJH F2 ----
    QLabel* m_pFollow = nullptr;              // 标题条右侧的「跟随：X」（不跟随时藏）
    // ---- 20261101 ZJH P2 ----
    QStringList m_lstPlcChannels;                         // 方案 comm 段里能读写寄存器的通道（宿主给）
    QStringList m_lstSendChannels;                        // 20261101 ZJH P2 追加：方案 comm 段里能发报文的通道（文本 / ASCII，宿主给）
    std::function<void(PlcRowsDialog&)> m_fnRowsHook;     // 用例注入：开表格时交给它（空 = 真弹）
    CpkStateFn m_fnCpkState;                              // 20261110 ZJH P3：宿主给的「这个结果在 CPK 上的状态」（空 = 不出菜单项）
    // ---- 20261102 ZJH P3-2 ----
    bool m_bStationCalibrated = true;         // 宿主给的「这个工位标定了」（缺省真：没接宿主的工作区不露提示）
    bool m_bCalibDue = false;                 // 20261104 ZJH P2a：提示此刻该不该露（变了发 calibHintDueChanged）
    InlineBanner* m_pCalibBanner = nullptr;   // 快速信息页顶上的「未标定」行内提示（缺省藏）
    void refreshCalibHint();                  // 按选中的工具与标定摆提示
    bool tunedNow(const WsParamTab& t) const;       // 这个页签此刻该不该亮
    void applyTunedMarks();                         // 按高亮表给页签本体贴 / 摘属性 tuned
};

}  // namespace quartz::ui
