#pragma once
#include "CheckItem.h"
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
    void setItems(const QVector<abi::CheckItem>& vecItems);
    void setNodeFilter(const QString& strNode);
    // 20260907 ZJH 用 checkItemRows() 重新格式化并重刷整表；NG 行底色 tokens.colorNg 淡化、缺值行 colorMissing
    // 淡化，文字统一 colorText。构造时已连了 Theme::changed，外部通常不用手动调，仅在需要强制刷一次时用
    void rebuild();

private:
    QTableWidget*             m_pTable = nullptr;
    QVector<abi::CheckItem>   m_vecItems;
    QString                   m_strNodeFilter;
};

}
