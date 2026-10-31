#pragma once
// 20260925 ZJH B7：配方对比——只读的一张表（工位 | 节点 | 参数 | 档 | A | B），缺省只列不同项，判定档在最前。
// 数据由 RecipeDiff.h 的 diffSolutions 算好交进来，本类只管摆；不写回、不合并（Ruling B7）。
// 20261027 ZJH P2-h1（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：由对话框改成配方管理页右栏里的一块（D-a：不在子框里再弹框）
#include "RecipeDiff.h"
#include "RecipePush.h"   // 20260926 ZJH B7 后半：勾选的行 → PushItem

#include <QString>
#include <QVector>
#include <QWidget>
#include <functional>

class QCheckBox;  // 20261031 ZJH 前置声明：「显示相同的参数」勾选框
class QLabel;     // 20261031 ZJH 前置声明：表头与行内提示
class QPushButton;  // 20261031 ZJH 前置声明：「写入其它配方」按钮
class QTableWidget;  // 20261031 ZJH 前置声明：对比表

namespace quartz::ui {

// 20261031 ZJH 配方管理页右栏的对比块：只读对比表，可勾行交给宿主推送
class RecipeDiffPanel : public QWidget {
public:
    explicit RecipeDiffPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建表头、表格、勾选框与按钮
    // 20261027 ZJH 换一份对比结果（strTitleA / strTitleB：两边各是哪一份，写在表头；勾选按这一份重算缺省）
    void setDiff(const RecipeDiffResult& diff, const QString& strTitleA, const QString& strTitleB);
    // 20260926 ZJH B7 后半：宿主注入「把勾选的 A 值写进其它配方」——本块只收勾选，目标配方与写盘由宿主（认识配方目录）做。
    // 没注入就不出勾选列与按钮（Ruling B7 的只读对比原样）
    using PushFn = std::function<void(const QVector<PushItem>& vecItems)>;
    void setPushFn(PushFn fn);              // 20261031 ZJH 注入推送回调，同时决定出不出勾选列与按钮
    void setNote(const QString& strNote);   // 20261027 ZJH 表下一行提示（原来弹的「一行都没勾」改写在这里）
    QTableWidget* table() const { return m_pTable; }        // 20261027 ZJH 用例口子
    QPushButton* pushButton() const { return m_pBtnPush; }  // 20261027 ZJH 用例口子

private:
    void refill();   // 按「显示相同的参数」重铺表格
    QVector<PushItem> pickedItems() const;  // 20260926 ZJH B7 后半：表里勾上的行

    RecipeDiffResult m_diff;                // 对比结果（本块只读它）
    // 20260926 ZJH P3 复查 R14：勾选状态，与 m_diff.rows 同下标（切「显示相同的参数」整表重铺不丢勾）
    QVector<Qt::CheckState> m_vecPick;
    QLabel*          m_pHead = nullptr;     // 20261027 ZJH 表头（比的是哪两份、差几项）
    QTableWidget*    m_pTable = nullptr;    // 20261031 ZJH 对比表：工位、节点、参数、档、A、B 几列
    QCheckBox*       m_pChkSame = nullptr;  // 勾上连相同项一起列（缺省不勾：只看不同）
    PushFn           m_fnPush;              // 20260926 ZJH B7 后半
    QPushButton*     m_pBtnPush = nullptr;  // 20261031 ZJH 「写入其它配方」按钮，没注入推送回调时不显示
    QLabel*          m_pNote = nullptr;     // 20261027 ZJH 行内提示
};

}
