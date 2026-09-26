#pragma once
// 20260925 ZJH B7：配方对比窗——只读的一张表（工位 | 节点 | 参数 | 档 | A | B），缺省只列不同项，判定档在最前。
// 数据由 RecipeDiff.h 的 diffSolutions 算好交进来，本类只管摆；不写回、不合并（Ruling B7）
#include "RecipeDiff.h"
#include "RecipePush.h"   // 20260926 ZJH B7 后半：勾选的行 → PushItem

#include <QDialog>
#include <QString>
#include <QVector>
#include <functional>

class QCheckBox;
class QPushButton;
class QTableWidget;

namespace quartz::ui {

class RecipeDiffDialog : public QDialog {
public:
    // strTitleA / strTitleB：两边各是哪一份，写在表头（「正在跑（内存，含没存盘的改动）」「φ12.recipe.json」）
    RecipeDiffDialog(const RecipeDiffResult& diff, const QString& strTitleA, const QString& strTitleB, QWidget* pParent = nullptr);
    // 20260926 ZJH B7 后半：宿主注入「把勾选的 A 值写进其它配方」——本窗只收勾选，目标配方与写盘由宿主（认识配方目录）做。
    // 没注入就不出勾选列与按钮（Ruling B7 的只读对比原样）
    using PushFn = std::function<void(const QVector<PushItem>& vecItems)>;
    void setPushFn(PushFn fn);

private:
    void refill();   // 按「显示相同的参数」重铺表格

    QVector<PushItem> pickedItems() const;  // 20260926 ZJH B7 后半：表里勾上的行

    RecipeDiffResult m_diff;                // 对比结果（本窗只读它）
    QTableWidget*    m_pTable = nullptr;
    QCheckBox*       m_pChkSame = nullptr;  // 勾上连相同项一起列（缺省不勾：只看不同）
    PushFn           m_fnPush;              // 20260926 ZJH B7 后半
    QPushButton*     m_pBtnPush = nullptr;
};

}
