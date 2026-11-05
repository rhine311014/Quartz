#pragma once
#include "CheckItem.h"
#include "CheckItemRows.h"   // 20260914 ZJH M0-T2（U-07）：NodeError 与 CheckItemRow 的出处
#include "ThemeTokens.h"     // 20261028 ZJH P3-e：胶囊与色条的取色（纯函数参数）
#include <QColor>
#include <QRect>
#include <QString>
#include <QVector>
#include <QWidget>

class QFontMetrics;   // 20261028 ZJH checkPillRect 的参数（只用引用，不必引全头）
class QShowEvent;     // 20261029 ZJH 审核 A7-5：showEvent 的参数
class QTableWidget;   // 20261031 ZJH 前置声明：内部表格控件只用指针

namespace quartz::ui {

class RegionHeader;   // 20261028 ZJH P3-i：区块标题条

// 20261028 ZJH P3-e 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §5，用户选原型 A）：检查项表不再整行涂淡红 / 土黄底——
// 「判定」列画一颗胶囊（OK 绿实心白字、NG / 失败红实心白字、缺值琥珀实心深字、提示琥珀描边琥珀字），首格左侧一条 3 px 色条（NG 红、缺值琥珀）。
// 下面几个是纯函数（表格的委托按它们画，用例直接调）
// 20261028 ZJH 胶囊的样子（None = 不画胶囊，照普通字）。NotJudged（评审）：「未判」行——行状态仍是 NG（色条照画），胶囊只描边，与量出来的 NG 分得开
enum class CheckPill { None, Ok, Ng, Missing, Warn, NotJudged };
CheckPill checkPillOf(const CheckItemRow& row);          // 20261028 ZJH 一行的胶囊：按行状态；合格行只有判定写「OK」才画（节点「说明」行照普通字）
QString checkPillText(const CheckItemRow& row);          // 20261028 ZJH 胶囊里的字：缺值行写「缺值」（行模型的判定仍是 NG），其余照行模型的判定
struct CheckPillLook {    // 20261028 ZJH 胶囊三色（全取令牌，checkPillLook 交回）
    QColor colorFill;     // 20261028 ZJH 填充（无效 = 不填，只描边）
    QColor colorText;     // 20261028 ZJH 字色
    QColor colorBorder;   // 20261028 ZJH 描边（无效 = 不描边）
};
CheckPillLook checkPillLook(CheckPill ePill, const ThemeTokens& t);   // 20261028 ZJH 胶囊的颜色（全取令牌）
QColor checkStripeColor(CheckRowState eState, const ThemeTokens& t);  // 20261028 ZJH 首格左侧色条的颜色（无效 = 不画）
// 20261028 ZJH 胶囊在格子里的位置：高 = 字高 + 4，宽 = 字宽 + 14（至少 36），在格子里居中。fm 是胶囊字体（判定列的粗体）
QRect checkPillRect(const QRect& rcCell, const QFontMetrics& fm, const QString& strText);

// 20260907 ZJH 检查项表（U1-a Task 3）：右栏「判定」页签用，五列固定表头「序号 / 检查项 / 实测 / 合格范围 / 判定」，
// 数据经 checkItemRows()（Task 2 落地）格式化——本类不再自己拼数值字符串，只管拿到手的五列文本怎么上色、怎么摆。
// U1-a Task 3 落地时与旧版检查项表（七列：名称/来源/实测/下限/上限/单位/结果）并存，互不影响；
// U1-a Task 4 接线后旧类已删除，本类是运行画面「判定」页签唯一的检查项展示控件
class CheckItemTable : public QWidget {
    Q_OBJECT
public:
    explicit CheckItemTable(QWidget* pParent = nullptr);  // 20261031 ZJH 建表头与表格，连主题切换重画
    // 20260914 ZJH M0-T2（缺口存档 U-07）：检查项与「本轮失败节点的原因」一次给齐（原 setItems 的位置）。
    // 合成一个方法而不是并列两个 setter，有两个理由：① 两者同属一轮的快照，分两次给会让表格白重建一遍；
    // ② 更要紧的是，分两个 setter 就允许"只更新检查项、忘了更新错误"——上一轮的失败原因会挂在新一轮的
    // 表尾继续显示，操作员按着一条早已消失的原因去查一台正常的设备。合成一个方法从签名上就杜绝这件事。
    // 与旧 setItems 同一约定：每次给的都是**全量快照**不是增量（没失败的那一轮第二个参数给空表）
    void setContent(const QVector<abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors);
    void setNodeFilter(const QString& strNode);  // 20261031 ZJH 只显示某个节点的项（空 = 全部），设完重摆
    // 20260907 ZJH 用 checkItemRows() 重新格式化并重刷整表。构造时已连了 Theme::changed，外部通常不用手动调，仅在需要强制刷一次时用
    // 20261028 ZJH P3-e：不再涂行底——判定列胶囊 + 首格左侧色条（见上面的纯函数），由表格的委托按格子里记的行状态画
    void rebuild();
    // 20260915 ZJH M8-T2（U-17）：允许双击「合格范围」列改这一项的上下限。本表仍不认识 Solution——只把"用户想改
    // 这一项"喊出去，权限、键名解析、写回都在窗口。缺省关着：图集面板等别的宿主复用本表时不该平白多出一个入口
    void setLimitEditable(bool bOn);
    void setHeaderShown(bool bShown);                         // 20261028 ZJH P3-i：顶上「检查项」区块标题条露不露（缺省露）
    RegionHeader* regionHeader() const { return m_pHeader; }  // 20261028 ZJH P3-i：用例看
    // 20260928 ZJH ⑤b P3c：这一轮的全部检查项（改限小窗要知道被点的那一项在本件里有几个共用限值、实测范围多少）。
    // 调用方当场拷走再用：下一帧 setContent 会重赋这个向量
    const QVector<abi::CheckItem>& items() const { return m_vecItems; }

signals:
    // 20260915 ZJH M8-T2：用户双击了某条检查项（失败节点行不发）。带整条检查项：窗口要用 strNode/strSource 找键、
    // 用 dMin/dMax/dValue/strUnit 预填对话框
    void limitEditRequested(const quartz::abi::CheckItem& item);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261029 ZJH 审核 A7-5：上屏时样式表字体才生效，照量一次列宽

private:
    // 20261029 ZJH 审核 A7-5：四列短列按内容量宽，只在行数 / 各列最宽的字变了时量（bForce = 照量）
    void fitColumns(bool bForce);

    QTableWidget*             m_pTable = nullptr;    // 20261031 ZJH 内部表格，五列
    RegionHeader*             m_pHeader = nullptr;   // 20261028 ZJH P3-i：「检查项」区块标题条
    QVector<abi::CheckItem>   m_vecItems;        // 20261031 ZJH 这一轮的全部检查项快照（全量，不是增量）
    QVector<NodeError>        m_vecNodeErrors;   // 20260914 ZJH 本轮失败节点的原因，全量快照
    QString                   m_strNodeFilter;         // 20261031 ZJH 节点过滤名（空 = 全部）
    QVector<CheckItemRow>     m_vecRows;               // 20260915 ZJH M8-T2：本次 rebuild 摆出来的行，双击按行号找回检查项
    bool                      m_bLimitEditable = false;  // 20261031 ZJH 是否开放双击某行改上下限（提示挂在合格范围格），缺省关
    QVector<int>              m_vecColumnSig;          // 20261029 ZJH 审核 A7-5：上次量列宽时的指纹（行数 + 四列最宽的字），没变不重量
};

}
