#pragma once
// 20260925 ZJH B2 第三段（阿丘右上常驻的「模块输出」mksc.png）：编辑器右栏「参数｜结果」的「结果」页。
// 列出选中节点的**全部输出字段**与上一次本地试跑的值——用「选…」引用它之前先看一眼它都产出了什么、值对不对；
// 原先要看一个节点吐出了什么，只能去读算子源码或者翻节点设置窗口的「输出」页（那一页是勾选要发给上位机的字段）。
// 页名不叫「输出」：节点设置窗口里已有同名页，两处同名不同义会让人以为是同一个东西。
#include "FieldPicker.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前置声明：顶部提示行
class QTreeWidget;  // 20261031 ZJH 前置声明：输出字段表

namespace quartz::ui {

// 20261031 ZJH 编辑器右栏「结果」页：选中节点的全部输出字段与上一次试跑的值
class NodeResultView : public QWidget {
    Q_OBJECT
public:
    explicit NodeResultView(QWidget* pParent = nullptr);  // 20261031 ZJH 建提示行与四列字段表，起始显示「选中一个节点」
    // strNode 空 = 没选中节点；bHasRun = 上一次本地试跑有没有这个工位的结果（决定提示那一句怎么说）
    void showRows(const QString& strNode, const QVector<NodeResultRow>& vecRows, bool bHasRun);

private:
    QLabel*      m_pHint = nullptr;   // 顶上一句：选了谁 / 为什么是空的
    QTreeWidget* m_pTree = nullptr;   // 输出 / 类型 / 试跑值 / 单位
};

}
