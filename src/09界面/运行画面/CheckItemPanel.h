#pragma once
#include "CheckItem.h"
#include <QString>
#include <QVector>
#include <QWidget>

class QTableWidget;

namespace quartz::ui {

// 20260904 ZJH 底部检查项表（设计 §6.1）：名称 / 来源 / 实测 / 下限 / 上限 / 单位 / 结果；不合格行整行标红。
// 数据来自显示包，每 100 ms 随节流器刷新一次；按选中节点过滤（空 = 全部）
class CheckItemPanel : public QWidget {
    Q_OBJECT
public:
    explicit CheckItemPanel(QWidget* pParent = nullptr);
    void setItems(const QVector<abi::CheckItem>& vecItems);
    void setNodeFilter(const QString& strNode);

private:
    void rebuild();
    QTableWidget*             m_pTable = nullptr;
    QVector<abi::CheckItem>   m_vecItems;
    QString                   m_strNodeFilter;
};

}
