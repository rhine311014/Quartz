#pragma once
#include "CheckItem.h"
#include "CheckItemRows.h"   // 20260914 ZJH M0-T2（U-07）：NodeError 与 CheckItemRow 的出处
#include <QString>
#include <QVector>
#include <QWidget>

class QTableWidget;

namespace quartz::ui {

// 20260907 ZJH 检查项表（U1-a Task 3）：右栏「判定」页签用，五列固定表头「序号 / 检查项 / 实测 / 合格范围 / 判定」，
// 数据经 checkItemRows()（Task 2 落地）格式化——本类不再自己拼数值字符串，只管拿到手的五列文本怎么上色、怎么摆。
// U1-a Task 3 落地时与旧版检查项表（七列：名称/来源/实测/下限/上限/单位/结果）并存，互不影响；
// U1-a Task 4 接线后旧类已删除，本类是运行画面「判定」页签唯一的检查项展示控件
class CheckItemTable : public QWidget {
    Q_OBJECT
public:
    explicit CheckItemTable(QWidget* pParent = nullptr);
    // 20260914 ZJH M0-T2（缺口存档 U-07）：检查项与「本轮失败节点的原因」一次给齐（原 setItems 的位置）。
    // 合成一个方法而不是并列两个 setter，有两个理由：① 两者同属一轮的快照，分两次给会让表格白重建一遍；
    // ② 更要紧的是，分两个 setter 就允许"只更新检查项、忘了更新错误"——上一轮的失败原因会挂在新一轮的
    // 表尾继续显示，操作员按着一条早已消失的原因去查一台正常的设备。合成一个方法从签名上就杜绝这件事。
    // 与旧 setItems 同一约定：每次给的都是**全量快照**不是增量（没失败的那一轮第二个参数给空表）
    void setContent(const QVector<abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors);
    void setNodeFilter(const QString& strNode);
    // 20260907 ZJH 用 checkItemRows() 重新格式化并重刷整表；NG 行底色 tokens.colorNg 淡化、缺值行 colorMissing
    // （20260929 ZJH P5d：提示行 colorWarnFill 淡化）
    // 淡化，文字统一 colorText。构造时已连了 Theme::changed，外部通常不用手动调，仅在需要强制刷一次时用
    void rebuild();
    // 20260915 ZJH M8-T2（U-17）：允许双击「合格范围」列改这一项的上下限。本表仍不认识 Solution——只把"用户想改
    // 这一项"喊出去，权限、键名解析、写回都在窗口。缺省关着：图集面板等别的宿主复用本表时不该平白多出一个入口
    void setLimitEditable(bool bOn);
    // 20260928 ZJH ⑤b P3c：这一轮的全部检查项（改限小窗要知道被点的那一项在本件里有几个共用限值、实测范围多少）。
    // 调用方当场拷走再用：下一帧 setContent 会重赋这个向量
    const QVector<abi::CheckItem>& items() const { return m_vecItems; }

signals:
    // 20260915 ZJH M8-T2：用户双击了某条检查项（失败节点行不发）。带整条检查项：窗口要用 strNode/strSource 找键、
    // 用 dMin/dMax/dValue/strUnit 预填对话框
    void limitEditRequested(const quartz::abi::CheckItem& item);

private:
    QTableWidget*             m_pTable = nullptr;
    QVector<abi::CheckItem>   m_vecItems;
    QVector<NodeError>        m_vecNodeErrors;   // 20260914 ZJH 本轮失败节点的原因，全量快照
    QString                   m_strNodeFilter;
    QVector<CheckItemRow>     m_vecRows;               // 20260915 ZJH M8-T2：本次 rebuild 摆出来的行，双击按行号找回检查项
    bool                      m_bLimitEditable = false;
};

}
