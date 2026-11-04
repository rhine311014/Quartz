#pragma once
// ============================================================================
// 20261104 ZJH P2a 整页右栏上块「参数 · <工具名>」的内容（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P1「右栏（新）」、
// §4 P2「判定档、专家档进右栏，按分组一行一项，改了就生效」；效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 paramsHtml：prow / pgrp）。
// 从上到下：
//   ① 工具说明（目录里那句人话，一行、放不下省略，全文在悬停）；没选工具时换成「还没选工具」空状态，群组写一句「群组没有参数」
//   ② 「未标定：结果是像素（px）」+「去标定」（判据在工作区 wsCalibHintDue，宿主转过来；快速信息页交出去时不再露这一条；20261104 ZJH P2 评审第 1 条：群组同判据，不另排除）
//   ③ 图像源页（一行摘要 + ⓘ；只在选中图像源时露。20261104 ZJH P3a：相机区挪到中间工具面板图上方的卡片，这里不再重复摆；
//      帧率 / 帧序号、等帧超时 / 图像源读两组由编辑器出成下面的参数行）
//   ④ 判定 / 专家 / 显示三组参数，一行一项：左参数名（定宽、省略、悬停全名 + 规格说明）、中编辑器（数值 / 下拉 / 开关 / 文字 / 路径）、右单位与小标
// 本部件不写方案：改值只发信号（与工作区页签同名同参的 valueEdited / paramEdited），编辑器接到工作区页签那同一条写入口（撤销、钳位提示、权限、锁、热更新）。
// 刷新：行的样子（键、种类、选项、单位、开放名、小标）没变时原地改值、不重建；正在打字的框不改；样子变了重建——旧行先挡信号再藏、排着删（不在它自己的信号里同步删）
// ============================================================================
#include "Flow.h"
#include "ToolWorkspaceRows.h"   // WsSideModel

#include <functional>   // 20261104 ZJH P2 评审第 5 条：有效流程按需取（不每次重给都拷一份）

#include <QHash>
#include <QPointer>
#include <QSet>   // 20261104 ZJH P3b：跳过的键
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QGridLayout;   // 20261104 ZJH 前向声明：参数行的网格
class QLabel;        // 20261104 ZJH 前向声明：说明、组标题、参数名、单位
class QMenu;         // 20261104 ZJH 前向声明：行的右键菜单
class QTimer;        // 20261104 ZJH P3 评审第 2 条前向声明：工位级数值行的停手计时
class QVBoxLayout;   // 20261104 ZJH 前向声明：整体竖排

namespace quartz::vision {
class ToolRegistry;   // 20261104 ZJH 前向声明：开放判定要它（只借用）
}

namespace quartz::ui {

class EmptyState;     // 20261104 ZJH 「还没选工具」空状态（ThemedWidgets.h）
class InlineBanner;   // 20261104 ZJH 「未标定」行内提示（ThemedWidgets.h）

class SideParamPanel : public QWidget {
    Q_OBJECT
public:
    explicit SideParamPanel(QWidget* pParent = nullptr);   // 20261104 ZJH 构造：说明、提示、图像源位、参数网格（缺省「还没选工具」）

    // 20261104 ZJH 换内容（选中、参数、流程、撤销 / 重做都重给）；注册表给右键开放的判定与「选引用…」用（不拥有注册表）。
    // 20261104 ZJH P2 评审第 5 条：不再随模型收一份有效流程（每次重给都拷一整份 Flow）——要用时（右键、选引用）按 setFlowSource 给的现取
    void setModel(const WsSideModel& model, const vision::ToolRegistry* pRegistry);
    void setFlowSource(std::function<vision::Flow()> fnFlow) { m_fnFlow = std::move(fnFlow); }   // 20261104 ZJH 宿主给：此刻的有效流程（草稿拓扑 + 方案参数）
    const WsSideModel& model() const { return m_model; }   // 20261104 ZJH 此刻的模型（宿主读标题、用例读）
    void setSourcePage(QWidget* pPage);    // 20261104 ZJH 图像源页放进来（换父，只此一次；选中图像源才露）
    void setCalibHint(bool bShown);        // 20261104 ZJH 「未标定」提示露不露（宿主接工作区的 calibHintDueChanged）
    // 20261104 ZJH P3b：模板页的右栏摆在本面板上面时（模板就地、右栏 3 列）——它已经列的键（查找期、建模、框 / 掩模 / 原点 / 模板表）这里不再列：
    // 同一个键两个编辑器、两条写路（模板页是草稿 + 重训，这里直写）会互相打架。空 = 全列（缺省）
    void setSkipKeys(const QStringList& lstKeys);
    QStringList skipKeys() const;          // 20261104 ZJH P3b 用例：此刻跳过的键（排过序）
    // 20261104 ZJH P3 评审第 2 条：工位级的数值行（键「@」开头：等帧超时——改了整份重装）不按每一下 valueChanged 交：回车 / 失焦当场交，
    // 箭头 / 滚轮连着改停手 0.3 s 再交（合成一次重装、一步撤销）。宿主在撤 / 重做之前、换工位之前叫它把停手中的那一下交掉
    void flushPending();
    bool hasPending() const { return m_pending.bValid; }   // 20261104 ZJH 有没有停手中的（用例看）

    // ---- 20261104 ZJH 用例（与人点 / 输入 / 选同一条路）----
    QStringList groupTitles() const;                    // 露着的组标题（界面语言，顺序）
    QStringList rowKeys() const;                        // 露着的行的键（顺序）
    QWidget* rowEditor(const QString& strKey) const;    // 某一行的编辑器（没有 = 空）
    QString rowNameText(const QString& strKey) const;   // 某一行左边名字的全名（悬停第一行；没有 = 空）
    QString rowTail(const QString& strKey) const;       // 某一行右边的字（单位、开放名、小标，空格隔开；没有 = 空）
    QString rowValueText(const QString& strKey) const;  // 某一行编辑器上此刻的字（数值 / 文字 / 路径的框里、下拉的当前项、开关「开 / 关」）
    // 改一行：数值 = 框里填好回车、下拉 = 选那一项、开关 = 拨到、文字 / 路径 = 框里填好回车（与人操作走编辑器同一个信号）；行不在 / 种类不对 = 假
    bool editRow(const QString& strKey, const QVariant& value);
    QStringList rowMenuTexts(const QString& strKey);    // 某一行右键菜单各项的字（分隔线不算；行不在 = 空）
    bool exposeRow(const QString& strKey);              // 右键「设为配方参数」（灰着 / 已开放 / 行不在 = 假）
    bool unexposeRow(const QString& strKey);            // 右键「取消开放」（没开放 / 行不在 = 假）
    // 20261104 ZJH P2 评审第 3 条：右键「选引用…」——开工作区页签那同一个引用选择器（wsPickRef），选了经 paramEdited 交同一条写入口（过引用闸、进撤销栈）。
    // 菜单项推到下一拍再调它；行不在 / 不是引用格式 = 假（开了选择器 = 真，取消也算）
    bool pickRef(const QString& strKey);
    QString hintText() const;                           // 工具说明全文（没选工具 / 群组 / 没有说明 = 空）
    QString noteText() const;                           // 说明位置上的那一句（群组「群组没有参数」、没有可调参数的说明；没有 = 空）
    bool emptyShown() const;                            // 「还没选工具」露着没有
    EmptyState* emptyState() const { return m_pEmpty; } // 「还没选工具」空状态本体
    bool calibHintShown() const;                        // 「未标定」提示露着没有
    QString calibHintText() const;                      // 提示那句话（不露 = 空）
    bool clickCalib();                                  // 点「去标定」（不露 = 假）
    int rebuildCount() const { return m_nRebuilds; }    // 行整排重建过几次（值变原地刷不算）

signals:
    void valueEdited(const QString& strNode, const QString& strKey, double dValue);              // 数值行改了（同工作区页签：编辑器写、钳了说一句）
    void paramEdited(const QString& strNode, const QString& strKey, const QVariant& value);      // 下拉 / 开关 / 文字 / 路径行改了（同工作区页签）
    void exposeRequested(const QString& strNode, const QString& strRef, bool bParam);            // 右键「设为配方参数」（同工作区页签）
    void unexposeRequested(const QString& strNode, const QString& strRef, bool bParam);          // 右键「取消开放」（同工作区页签）
    void calibRequested();                                                                       // 点了「去标定」（同工作区快速信息页那一颗）
    void shownNodeChanged(const QString& strNode);                                               // 摆着的工具换了（宿主改标题「参数 · 工具名」；没选 = 空）

private:
    struct Row {                       // 20261104 ZJH 摆着的一行
        WsParamTab tab;                // 20261104 ZJH 这一行的模型（建行时那一份；原地刷时换成新的）
        QLabel* pName = nullptr;       // 20261104 ZJH 左边参数名
        QWidget* pEditor = nullptr;    // 20261104 ZJH 中间编辑器（数值框 / 下拉 / 开关 / 文字框 / 路径框）
        QWidget* pTail = nullptr;      // 20261104 ZJH 右边单位、小标、开放记号
    };
    void showModel(const WsSideModel& model);          // 20261104 ZJH P3b：滤掉跳过的键后换上（原 setModel 的身子：没变不动、只值变原地改、样子变重建）
    void rebuildRows();                                // 20261104 ZJH 按模型整排重建（行的样子变了）
    void refreshValues();                              // 20261104 ZJH 行的样子没变：原地改各编辑器的值（正在打字的跳过）
    void refreshHead();                                // 20261104 ZJH 说明 / 空状态 / 群组那一句 / 图像源页的露藏
    void addRow(QGridLayout* pGrid, int nRow, const WsParamTab& t);   // 20261104 ZJH 摆一行（名字、编辑器、尾巴）
    QWidget* makeEditor(const WsParamTab& t, QWidget* pParent);   // 20261104 ZJH 按种类造编辑器、接上发信号
    QWidget* makeTail(const WsParamTab& t, QWidget* pParent);     // 20261104 ZJH 尾巴：单位、小标「方案 / 配方」、开放记号
    void setEditorValue(QWidget* pEditor, const WsParamTab& t);   // 20261104 ZJH 把模型里的值写进编辑器（挡着信号）
    bool editorBusy(QWidget* pEditor) const;           // 20261104 ZJH 这个编辑器正在打字（有焦点、框里的字还没交）
    void showRowMenu(const QString& strKey, const QPoint& ptGlobal);   // 20261104 ZJH 行的右键菜单（开放 / 取消开放；引用格式的文字行另有「选引用…」）
    bool fillRowMenu(QMenu& menu, const QString& strKey);              // 20261104 ZJH 摆右键菜单各项（弹出与用例看同一份；行不在 = 假）
    const Row* rowOf(const QString& strKey) const;     // 20261104 ZJH 按键找摆着的行（没有 = 空）
    void commitNumber(const QString& strKey, double dValue);           // 20261104 ZJH 数值框交值：发 valueEdited（工具名按建行时抓下的）
    void commitParam(const QString& strKey, const QVariant& value);    // 20261104 ZJH 别的种类交值：发 paramEdited
    void pendStation(const QString& strKey, double dValue);            // 20261104 ZJH P3 评审第 2 条：工位级数值行改了一下——记下、重新计时（停手再交）
    void resyncRow(const QString& strKey);             // 20261104 ZJH 交值之后按模型把这一行摆回（被钳成原值 / 被拒时模型没变、不会重给）
    void choosePath(const QString& strKey);            // 20261104 ZJH 路径行「…」：弹选文件 / 选目录框

    vision::Flow flowNow() const { return m_fnFlow ? m_fnFlow() : vision::Flow(); }   // 20261104 ZJH 此刻的有效流程（宿主没给 = 空流程）

    WsSideModel m_model;                                // 20261104 ZJH 此刻摆着的模型（20261104 ZJH P3b：已滤掉跳过的键）
    WsSideModel m_modelRaw;                             // 20261104 ZJH P3b：宿主给的原样模型（跳过的键变了按它重滤）
    QSet<QString> m_setSkip;                            // 20261104 ZJH P3b：跳过的键（空 = 全列）
    std::function<vision::Flow()> m_fnFlow;             // 20261104 ZJH P2 评审第 5 条：右键开放判定、选引用按它现取（原来每次重给都拷一份 m_flow）
    const vision::ToolRegistry* m_pRegistry = nullptr;  // 20261104 ZJH 注册表（不拥有）
    QVBoxLayout* m_pMainL = nullptr;                    // 20261104 ZJH 整体竖排
    QLabel* m_pHint = nullptr;                          // 20261104 ZJH 工具说明（一行，省略，全文在悬停；本体是 .cpp 里会自己省略的标签）
    QString m_strHintFull;                              // 20261104 ZJH 工具说明全文（省略按宽度现算）
    QLabel* m_pNote = nullptr;                          // 20261104 ZJH 说明位置的一句（群组没有参数 / 这个工具没有别的参数）
    EmptyState* m_pEmpty = nullptr;                     // 20261104 ZJH 「还没选工具」
    InlineBanner* m_pCalib = nullptr;                   // 20261104 ZJH 「未标定」提示
    bool m_bCalibShown = false;                         // 20261104 ZJH 宿主给的「该露」
    QPointer<QWidget> m_pSourcePage;                    // 20261104 ZJH 放进来的图像源页（没给 = 空）
    QWidget* m_pRowsHost = nullptr;                     // 20261104 ZJH 参数行的容器（整排重建时整个换掉）
    QVector<Row> m_vecRows;                             // 20261104 ZJH 摆着的行（与模型同序）
    QStringList m_lstGroupTitles;                       // 20261104 ZJH 摆着的组标题
    int m_nRebuilds = 0;                                // 20261104 ZJH 整排重建次数（用例看）
    int m_nNameWidth = 0;                               // 20261104 ZJH 参数名一列的定宽（按字宽算一次）
    // 20261104 ZJH P3 评审第 2 条：工位级数值行停手中的那一下（同一时刻只有一行：换了一行先交上一行）
    struct Pending {
        bool bValid = false;     // 20261104 ZJH 有没有
        QString strNode;         // 20261104 ZJH 改的时候摆着的工具（交给编辑器认的名字）
        QString strKey;          // 20261104 ZJH 哪一行（「@」开头的键）
        double dValue = 0.0;     // 20261104 ZJH 最新的值
    };
    Pending m_pending;                                  // 20261104 ZJH 停手中的
    QTimer* m_pPendTimer = nullptr;                     // 20261104 ZJH 停手 0.3 s
};

}  // namespace quartz::ui
