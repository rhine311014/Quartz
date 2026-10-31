#pragma once
// 20260919 ZJH 「建模」页（用户 09-19：「制作模板的过程有点反人类了，研究下大厂的做法」）。
//
// 对标康耐视 In-Sight EasyBuilder 左边那条**应用步骤栏**：它的价值不在好看，而在于用户**任何时刻都答得出
// "我接下来该点哪儿"**。我们此前没有这条主线——做一个模板要：回编辑器点「应用到运行」→ 开设置窗口 →
// 抓帧 → 在一张 44 行的参数表里认出「模型区域」那一行 → 点行上的小按钮 → 画框 → 再去找「搜索区域」
// 再画一次 → 掩模和负区域还得先勾「显示专家参数」才露得出来。每一步都要用户**自己知道**下一步是什么。
//
// 本页把这一串收成五行，每行摆着：做没做、为什么还没做、一颗「去做」。外加两颗按钮：
//   · 「自动建议」—— 对标 MERLIC 的 easyTouch，软件先猜一个框（见 ModelSuggest.h），用户点一下接受或拖着改；
//   · 「完成建模」—— 对标康耐视 PatMax 的那颗 OK：**没有单独的训练按钮**，按下去就是
//     存参考图 + 建模 + 自动跑一遍，一气呵成。
//
// 分层与判定页/区域页一致：哪一步算做完、为什么、能不能收尾，全在 ModelSetup（纯函数，有用例）；
// 本类不认识 Solution 也不认识 ToolRegistry——内容由窗口喂进来（setSteps），按钮只发信号
#include "ModelSetup.h"
#include "ThemeTokens.h"   // 20261028 ZJH P3-e：圆点记令牌成员指针

#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;  // 20261031 ZJH 标签，头文件里只用指针
class QPushButton;  // 20261031 ZJH 按钮
class QListWidget;  // 20261031 ZJH 多模板清单
class QListWidgetItem;  // 20261031 ZJH 清单里的一项

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口的「建模」页：五步主线加几颗按钮，只摆内容与发信号
class ModelPage : public QWidget {
    Q_OBJECT
public:
    explicit ModelPage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建好五行主线、多模板清单与各按钮，信号一次接好

    // 20260919 ZJH 全量刷新主线。bBusy = 此刻有图上交互正在进行（画框/掩模/检视），
    // 这时所有「去做」都要禁掉：会话期再开一个 drawing object 会顶掉用户正在画的那个
    void setSteps(const QVector<ModelStep>& vecSteps, bool bBusy);
    // 20260920 ZJH 多模板清单（用户 09-20）。**只在算子支持 templates 时才显示**——
    // 灰度匹配/形变匹配没有这个参数，给它们摆一张空清单只会让人以为自己漏配了什么。
    // lstNames 与 vecOn 一一对应；nCurrent 是当前选中项（-1 = 没有选中）。
    // 重填时内部会挡住 itemChanged：不挡的话，刷新一次会按项数发出 N 次「用户改了勾选」，
    // 每一次都写一遍参数、每一次都过一遍重训判据
    void setTemplates(const QStringList& lstNames, const QVector<bool>& vecOn, int nCurrent, bool bVisible);
    // 20260919 ZJH 自动建议的结果（猜中了框住多少、或者为什么猜不出来）。两种都要说给用户听——
    // 只在成功时说话的话，用户点了没反应会以为按钮坏了
    void setSuggestText(const QString& strText, bool bError);
    // 20260919 ZJH 模型区体检的判词（用户 09-19 看过大恒源码之后）：这块能不能做出好模型。
    // 摆在「自动建议」下面——两者说的是同一件事的两头：一个替你挑一块，一个告诉你挑得对不对
    void setHealthText(const QString& strText, bool bWarn);
    // 20260919 ZJH 已经有模型时，底下那颗按钮从「完成建模」改称「用当前图重新建模」——
    // 画完框模型就建好了，这颗按钮在正常路径上是**不需要按**的，不能让它看着像必走的一步

signals:
    void stepActionRequested(const QString& strKey);   // 某一步的「去做」；strKey 见 ModelStep::strKey
    void suggestRequested();                           // 「自动建议」
    // 20260919 ZJH 用户 09-19 点名看创科：对标它模板设置对话框顶部的「标准形状…」。
    // 手边还没样品时，直接拿圆/方/十字/圆环合成一张图去建模——Mark 点这类标准件最常用
    void standardShapeRequested();
    // 20260919 ZJH 用户 09-19 点名看创科：三家都有的「存模板 / 装模板」。
    // 省掉的是整个重做过程——一个 Mark 点的模板做一次，换节点换方案直接装上
    void exportRequested();
    void importRequested();  // 20261031 ZJH 「装模板…」：从一个模板文件夹装到这个节点
    void commitRequested();                            // 「完成建模」
    // 20260920 ZJH 多模板清单的五个动作。本页只管发信号，增删改的判断全在控制器与 TemplateList 纯逻辑层
    void templateSelected(int nIndex);                 // 选中第 nIndex 份：下面五步随即作用在它身上
    void templateToggled(int nIndex, bool bOn);        // 勾/去勾：只影响参不参与训练与查找
    void templateAddRequested();                       // 「新增」
    void templateRemoveRequested(int nIndex);          // 「删除」
    void templateRenameRequested(int nIndex);          // 「重命名」

private:
    // 20260919 ZJH 五行是**建好之后只改文字**，不是每次重摆。行数固定，重摆没有收益，
    // 却会让按钮在用户手指底下被销毁重建（点击丢失），也会闪
    struct Row {
        QLabel*      pDot   = nullptr;   // 状态圆点：绿=做过、橙=待做、灰=可选/不适用
        QLabel*      pLabel = nullptr;   // 「② 框出模型区」
        QLabel*      pWhy   = nullptr;   // 一句人话
        QPushButton* pGo    = nullptr;   // 「去做」
        QColor ThemeTokens::* pDotTone = &ThemeTokens::colorTextDim;   // 20261028 ZJH P3-e：圆点用哪个令牌色（存令牌不存颜色，切主题按新令牌重画）
    };
    // 20261028 ZJH P3-e：按 r.pDotTone 取当前主题的颜色画这一行的实心圆点（setSteps 与切主题共用）
    void paintDot(Row& r);
    Row          m_arrRows[5];  // 20261031 ZJH 五步主线的五行，下标就是步序
    // 20260919 ZJH 行下标 → 步骤键。按钮的信号在构造时就按**行下标**接死了，点击时要把下标翻回键；
    // 每次 setSteps 重连信号的话，一次点击会发出 N 份（刷新过 N 次就跑 N 遍训练）
    QStringList  m_vecKeys;
    QPushButton* m_pBtnSuggest = nullptr;   // 20261031 ZJH 「自动建议模型区」按钮
    QPushButton* m_pBtnShape   = nullptr;   // 20260919 ZJH 用标准形状建模
    QPushButton* m_pBtnExport  = nullptr;   // 20260919 ZJH 存模板到文件夹
    QPushButton* m_pBtnImport  = nullptr;   // 20260919 ZJH 从文件夹装模板
    QPushButton* m_pBtnCommit  = nullptr;   // 20261031 ZJH 「完成建模」按钮，有模型后改称「用当前图重新建模」
    QLabel*      m_pSuggestMsg = nullptr;   // 20261031 ZJH 自动建议结果的说明行
    QLabel*      m_pHealthMsg  = nullptr;   // 20260919 ZJH 模型区体检判词
    // 20260920 ZJH 多模板清单。整块（标题 + 列表 + 四个按钮）挂在 m_pTplBox 上，
    // 一次 setVisible 收放——分散地 hide 五个控件迟早漏掉一个，在没有 templates 的算子上留下半截界面
    QWidget*     m_pTplBox     = nullptr;
    QListWidget* m_pTplList    = nullptr;  // 20261031 ZJH 模板列表，每项可勾选是否参与
    QPushButton* m_pTplAdd     = nullptr;  // 20261031 ZJH 「新增」模板按钮
    QPushButton* m_pTplRemove  = nullptr;  // 20261031 ZJH 「删除」模板按钮，没选中时灰掉
    QPushButton* m_pTplRename  = nullptr;  // 20261031 ZJH 「重命名」模板按钮，没选中时灰掉
    // 20260920 ZJH 重填期间置位，itemChanged / currentRowChanged 一律早退。
    // QListWidget 在 addItem 与 setCheckState 时都会发 itemChanged，不挡住的话
    // 「刷新一次」会被当成「用户逐项改了一遍勾选」，每一项都写一次参数
    bool         m_bTplFilling = false;
};

}   // namespace quartz::ui
