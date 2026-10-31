// 20261007 ZJH BV 对位复刻 P2-5a：调机态右栏「BV 模板」条（说明见 BvTemplateBar.h）
#include "BvTemplateBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "ElidedChip.h"   // 状态行（省略号让路，不撑宽右栏：运行画面是无边框全屏窗口）
#include "Theme.h"        // 主题令牌取色

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollBar>       // 20261007 ZJH 评审 m7：重建精定位表时留住滚动位置
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <algorithm>   // std::max

namespace quartz::ui {

namespace {
constexpr int kRolePath = Qt::UserRole + 1;   // 20261007 ZJH 精定位表一行的路径
constexpr int kRoleRow = Qt::UserRole + 2;    // 20261007 ZJH 精定位表一行在 m_state.vecFineRows 里的下标
constexpr int kArmMs = 3000;                  // 20261007 ZJH 就地二次确认的时窗（毫秒）
}  // namespace

BvTemplateBar::BvTemplateBar(QWidget* pParent) : QWidget(pParent) {                                 // 20261007 ZJH 构造：摆控件、接线；缺省藏着
    auto* pLayout = new QVBoxLayout(this);                                       // 20261007 ZJH 竖排：选择行 / 按钮行 / 状态行 / 精定位表
    pLayout->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace2, uiTokens().nSpace2, uiTokens().nSpace1);                                     // 20261007 ZJH 与属性面板同样的边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 4)）
    pLayout->setSpacing(uiTokens().nSpace1);                                                      // 20261007 ZJH 间距（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    auto* pRowSel = new QHBoxLayout();                                           // 20261007 ZJH 选择行
    pRowSel->addWidget(new QLabel(tr("品种"), this));                            // 20261007 ZJH 标签
    m_pProduct = new QComboBox(this);                                            // 20261007 ZJH 品种下拉
    m_pProduct->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261007 ZJH 不按最长项撑宽右栏
    m_pProduct->setMinimumContentsLength(6);                                     // 20261007 ZJH 至少看得见「品种 12」
    m_pProduct->setToolTip(tr("编辑哪个品种的模板（缺省 = 对位当前品种）。这个位置没有模板的品种也列着，选它再点「新建」"));  // 20261007 ZJH 悬停说明
    pRowSel->addWidget(m_pProduct, 1);                                           // 20261007 ZJH 吃剩余宽度
    pRowSel->addWidget(new QLabel(tr("模板槽"), this));                          // 20261007 ZJH 标签
    m_pSlot = new QComboBox(this);                                               // 20261007 ZJH 槽下拉
    m_pSlot->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);                 // 20261007 ZJH 同上：不撑宽右栏
    m_pSlot->setMinimumContentsLength(5);                                        // 20261007 ZJH 「候补 4（空）」
    m_pSlot->setToolTip(tr("模板 0 = 基准，候补 1–4 = 模板 0 找不到时依次试的候补（BV 候选 0–4）"));  // 20261007 ZJH 悬停说明
    pRowSel->addWidget(m_pSlot, 1);                                              // 20261007 ZJH 吃剩余宽度
    pLayout->addLayout(pRowSel);                                                 // 20261007 ZJH 摆上
    auto* pRowBtn = new QHBoxLayout();                                           // 20261007 ZJH 按钮行
    m_pBtnNew = new QToolButton(this);                                           // 20261007 ZJH 新建 ▾
    m_pBtnNew->setText(tr("新建"));                                                                 // 20261007 ZJH 按钮字
    m_pBtnNew->setPopupMode(QToolButton::InstantPopup);                          // 20261007 ZJH 点就出菜单
    auto* pMenuNew = new QMenu(m_pBtnNew);                                       // 20261007 ZJH 新建的两种
    QAction* pNewCopy = pMenuNew->addAction(tr("拷当前这份"));                   // 20261007 ZJH 新品种拷整套、新候补拷模板 0
    QAction* pNewDefault = pMenuNew->addAction(tr("BV 新建缺省（没有训练图）"));  // 20261007 ZJH 缺省
    m_pBtnNew->setMenu(pMenuNew);                                                                   // 20261007 ZJH 挂菜单
    m_pBtnNew->setToolTip(tr("下拉选中的那一份还没有模板时建它：新品种拷当前品种的整套、新候补拷本品种的模板 0；或从 BV 新建缺省起"));  // 20261007 ZJH 悬停说明
    pRowBtn->addWidget(m_pBtnNew);                                                                  // 20261007 ZJH 摆上
    m_pBtnClear = new QToolButton(this);                                         // 20261007 ZJH 清掉 ▾
    m_pBtnClear->setText(tr("清掉"));                                                               // 20261007 ZJH 按钮字
    m_pBtnClear->setPopupMode(QToolButton::InstantPopup);                                           // 20261007 ZJH 点就出菜单
    auto* pMenuClear = new QMenu(m_pBtnClear);                                   // 20261007 ZJH 清候补 / 删品种
    QAction* pClearSlot = pMenuClear->addAction(tr("清掉这个候补"));                                // 20261007 ZJH 清当前候补（模板 0 不能清）
    QAction* pRemoveProduct = pMenuClear->addAction(tr("删除本品种在这里的模板"));                  // 20261007 ZJH 删这个品种在本节点的整套
    m_pBtnClear->setMenu(pMenuClear);                                                               // 20261007 ZJH 挂菜单
    pRowBtn->addWidget(m_pBtnClear);                                                                // 20261007 ZJH 摆上
    m_pBtnPreview = new QPushButton(tr("预览卡尺"), this);                       // 20261007 ZJH 本地运行到此
    m_pBtnPreview->setToolTip(tr("本地运行到这个节点：大图上画出每把卡尺随粗定位结果搬过去之后的位置（产线画面不画）"));  // 20261007 ZJH 悬停说明
    pRowBtn->addWidget(m_pBtnPreview);                                                              // 20261007 ZJH 摆上
    pRowBtn->addStretch(1);                                                      // 20261007 ZJH 靠左
    pLayout->addLayout(pRowBtn);                                                 // 20261007 ZJH 摆上
    m_pStatus = new ElidedChip(this);                                            // 20261007 ZJH 状态行
    pLayout->addWidget(m_pStatus);                                                                  // 20261007 ZJH 摆上
    // 20261007 ZJH 表标题。评审 m10：换省略标签——不省略的 QLabel 最小宽度 = 整段文字宽，会把右栏乃至无边框全屏主窗口撑出屏幕
    //（memory qt-fullscreen-window-outgrows-screen）；省略了悬停看全文
    m_pFineTitle = new ElidedChip(this);                                         // 20261007 ZJH 表标题
    m_pFineTitle->setChipText(tr("精定位参数（改一格校验一格，改了即写回）"));                      // 20261007 ZJH 标题文字（悬停提示同全文）
    pLayout->addWidget(m_pFineTitle);                                                               // 20261007 ZJH 摆上
    m_pFine = new QTreeWidget(this);                                             // 20261007 ZJH 精定位表
    m_pFine->setColumnCount(2);                                                  // 20261007 ZJH 名称 | 值
    m_pFine->setHeaderLabels({tr("参数"), tr("值")});                                               // 20261007 ZJH 表头
    m_pFine->header()->setSectionResizeMode(0, QHeaderView::Interactive);        // 20261007 ZJH 别用 ResizeToContents（逐项 setItem 时整表重摆，见 qt-tablewidget-resize-to-contents-hang）
    m_pFine->header()->setStretchLastSection(true);                              // 20261007 ZJH 值列吃剩余
    m_pFine->setColumnWidth(0, 150);                                             // 20261007 ZJH 名称列宽
    m_pFine->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);  // 20261007 ZJH 双击 / F2 / 再点一下进编辑
    m_pFine->setUniformRowHeights(true);                                         // 20261007 ZJH 行高一致（滚动快）
    pLayout->addWidget(m_pFine, 1);                                              // 20261007 ZJH 吃剩余高度
    m_pArmTimer = new QTimer(this);                                              // 20261007 ZJH 二次确认时窗
    m_pArmTimer->setSingleShot(true);                                                               // 20261007 ZJH 一次性
    m_pArmTimer->setInterval(kArmMs);                                                               // 20261007 ZJH 3 秒
    connect(m_pArmTimer, &QTimer::timeout, this, [this] {   // 20261007 ZJH 时窗过了：作废那一下
        m_strArmed.clear();                                                                         // 20261007 ZJH 作废等确认的动作
        setState(m_state);                                                       // 20261007 ZJH 状态行退回
    });                                                                                             // 20261007 ZJH 时窗定时器的连接收尾
    // ---- 20261007 ZJH 接线：用户动作 → 信号 ----
    // 20261007 ZJH 亲手换品种：从那个品种的模板 0 看起（槽下拉还是上一个品种的配置，沿用它的槽号没有意义）
    connect(m_pProduct, &QComboBox::activated, this, [this](int) {                                  // 20261007 ZJH 品种下拉
        if (m_bFilling) return;                                                  // 20261007 ZJH 程序化重摆
        emit targetChosen(m_pProduct->currentData().toInt(), 0);                                    // 20261007 ZJH 新品种的模板 0
    });                                                                                             // 20261007 ZJH 品种下拉的连接收尾
    connect(m_pSlot, &QComboBox::activated, this, [this](int) { onComboActivated(); });      // 20261007 ZJH 亲手选槽
    connect(pNewCopy, &QAction::triggered, this, [this] { onCreateClicked(true); });               // 20261007 ZJH 新建：拷当前
    connect(pNewDefault, &QAction::triggered, this, [this] { onCreateClicked(false); });           // 20261007 ZJH 新建：缺省
    connect(pClearSlot, &QAction::triggered, this, [this] { onClearSlotClicked(); });              // 20261007 ZJH 清候补：就地二次确认（不弹框，用户 09-30 规矩）
    connect(pRemoveProduct, &QAction::triggered, this, [this] { onRemoveProductClicked(); });      // 20261007 ZJH 删品种：同上
    connect(m_pBtnPreview, &QPushButton::clicked, this, &BvTemplateBar::previewRequested);       // 20261007 ZJH 预览卡尺
    connect(m_pFine, &QTreeWidget::itemChanged, this, &BvTemplateBar::onFineItemChanged);        // 20261007 ZJH 表里一格改了
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyStatusColor(); });          // 20261007 ZJH 换主题重新上色
    setVisible(false);                                                           // 20261007 ZJH 缺省藏着（面板不是 BV 节点）
}

void BvTemplateBar::setState(const BvBarState& state) {                                             // 20261007 ZJH 按事实重摆
    m_state = state;                                                             // 20261007 ZJH 记下
    setVisible(state.bShow);                                                     // 20261007 ZJH 不是 BV 节点：整条藏起来
    if (!state.bShow) return;                                                    // 20261007 ZJH 藏着就不摆
    m_bFilling = true;                                                           // 20261007 ZJH 程序化重摆开始
    {
        const QSignalBlocker blockP(m_pProduct);                                 // 20261007 ZJH 不当用户选择
        m_pProduct->clear();                                                                        // 20261007 ZJH 清空重填
        if (state.bPerProduct) {   // 20261007 ZJH 按品种：逐个品种
            for (const BvTemplateEditor::ProductChoice& c : state.vecProducts) m_pProduct->addItem(c.strLabel, c.nProduct);  // 20261007 ZJH 逐个品种（data = 下标）
            m_pProduct->setCurrentIndex(std::max(0, m_pProduct->findData(state.current.nProduct)));   // 20261007 ZJH 选中正在编辑的
        } else {   // 20261007 ZJH 不分品种：只有顶层
            m_pProduct->addItem(tr("不分品种（顶层模板）"), -1);                                    // 20261007 ZJH 唯一一项
        }
        m_pProduct->setEnabled(state.bPerProduct);                               // 20261007 ZJH 不分品种没得选
    }
    refillSlotCombo(state.current.nSlot);                                        // 20261007 ZJH 槽下拉
    const bool bEdit = state.bEditable;                                          // 20261007 ZJH 能不能改
    m_pBtnNew->setEnabled(bEdit);                                                // 20261007 ZJH 新建（不分品种时只能新建品种模板，由宿主判）
    m_pBtnClear->setEnabled(bEdit && state.bPerProduct);                         // 20261007 ZJH 清掉只对按品种的
    m_pBtnPreview->setEnabled(state.bFine);                                      // 20261007 ZJH 有卡尺才有得预览
    m_strArmed.clear();                                                          // 20261007 ZJH 换了事实：等确认的作废
    m_pArmTimer->stop();                                                                            // 20261007 ZJH 时窗停掉
    m_bStatusError = state.bStatusError;                                         // 20261007 ZJH 状态行回到事实（评审 m1：缺辅助点标红）
    m_bStatusWarn = state.bStatusWarn;                                                              // 20261007 ZJH 琥珀色与否
    m_pStatus->setChipText(state.strStatus);                                                        // 20261007 ZJH 状态行文字
    m_pStatus->setToolTip(state.strStatus);                                      // 20261007 ZJH 省略了也看得到全文
    applyStatusColor();                                                                             // 20261007 ZJH 上色
    // ---- 20261007 ZJH 精定位表 ----
    m_pFineTitle->setVisible(state.bFine || !state.strFineError.isEmpty());      // 20261007 ZJH 101 不显示
    m_pFine->setVisible(state.bFine || !state.strFineError.isEmpty());                              // 20261007 ZJH 表同上
    // 20261007 ZJH 评审 m7：原来每次刷新整表 clear() 重建——改一格表就跳回顶上、折起来的组又全展开、当前格丢了；
    // 形状没变（同一个工具类型的同一套键）就原地改值，变了才重建（重建也留住展开 / 滚动 / 当前格）
    if (fineShapeSame(state)) updateFineValues(state);                           // 20261007 ZJH 原地改值
    else rebuildFine(state);                                                     // 20261007 ZJH 重建
    m_bFilling = false;                                                          // 20261007 ZJH 重摆结束
}

bool BvTemplateBar::fineShapeSame(const BvBarState& state) const {                                  // 20261007 ZJH 评审 m7：行的形状变没变
    if (state.bEditable != m_bShownEditable || state.strFineError != m_strShownFineError) return false;   // 20261007 ZJH 可编辑性 / 错误行变了
    if (state.vecFineRows.size() != m_vecShownRows.size()) return false;         // 20261007 ZJH 行数变了
    for (int i = 0; i < state.vecFineRows.size(); ++i) {                         // 20261007 ZJH 逐行比形状
        const BvFineRow& a = state.vecFineRows.at(i);                            // 20261007 ZJH 新
        const BvFineRow& b = m_vecShownRows.at(i);                               // 20261007 ZJH 摆着的
        // 20261007 ZJH 路径、组与否、值的类型（布尔格是勾选框、别的是文字格）都要相同
        if (a.strPath != b.strPath || a.bGroup != b.bGroup || a.value.isBool() != b.value.isBool() || a.strLabel != b.strLabel) return false;
    }
    return !state.vecFineRows.isEmpty();                                         // 20261007 ZJH 空表照常重建（清掉残留）
}

void BvTemplateBar::updateFineValues(const BvBarState& state) {                                    // 20261007 ZJH 评审 m7：原地改值
    const QSignalBlocker blockF(m_pFine);                                        // 20261007 ZJH 改值不当用户改动
    for (int i = 0; i < state.vecFineRows.size(); ++i) {                         // 20261007 ZJH 逐行
        const BvFineRow& row = state.vecFineRows.at(i);                          // 20261007 ZJH 这一行
        if (row.bGroup) continue;                                                // 20261007 ZJH 组行没有值
        QTreeWidgetItem* pItem = fineItem(row.strPath);                          // 20261007 ZJH 摆着的那一项（同形状必在）
        if (!pItem) continue;                                                    // 20261007 ZJH 防御
        if (row.value.isBool()) {   // 20261007 ZJH 勾选框：不同才改（不白发一次数据变化）
            const Qt::CheckState cs = row.value.toBool() ? Qt::Checked : Qt::Unchecked;   // 20261007 ZJH 应有的勾选态
            if (pItem->checkState(1) != cs) pItem->setCheckState(1, cs);         // 20261007 ZJH 改
        } else {                    // 20261007 ZJH 文字格
            const QString strText = bvFineCellText(row.value);                   // 20261007 ZJH 应有的文字
            if (pItem->text(1) != strText) pItem->setText(1, strText);           // 20261007 ZJH 改
        }
    }
    m_vecShownRows = state.vecFineRows;                                          // 20261007 ZJH 记下摆着的值（行下标不变）
}

void BvTemplateBar::rebuildFine(const BvBarState& state) {                                          // 20261007 ZJH 整表重建（留住展开 / 滚动 / 当前格）
    const QSignalBlocker blockF(m_pFine);                                        // 20261007 ZJH 填表不当用户改动
    // 20261007 ZJH 评审 m7：重建前记下用户的视角——折起来的组、竖向滚动位置、当前格
    QStringList lstCollapsed;                                                    // 20261007 ZJH 折起来的组的路径
    for (QTreeWidgetItemIterator it(m_pFine); *it; ++it) {                       // 20261007 ZJH 逐项
        if ((*it)->childCount() > 0 && !(*it)->isExpanded()) lstCollapsed << (*it)->data(0, kRolePath).toString();   // 20261007 ZJH 折着的组
    }
    const int nScroll = m_pFine->verticalScrollBar() ? m_pFine->verticalScrollBar()->value() : 0;   // 20261007 ZJH 竖向滚动位置
    const QString strCurrent = m_pFine->currentItem() ? m_pFine->currentItem()->data(0, kRolePath).toString() : QString();   // 20261007 ZJH 当前格
    m_pFine->clear();                                                                               // 20261007 ZJH 清空重填
    if (!state.strFineError.isEmpty()) {   // 20261007 ZJH 读不出来：一行说原因
        auto* pItem = new QTreeWidgetItem(m_pFine);                                                 // 20261007 ZJH 一行
        pItem->setText(0, tr("读不出"));                                                            // 20261007 ZJH 名称
        pItem->setText(1, state.strFineError);                                                      // 20261007 ZJH 原因
        pItem->setToolTip(1, state.strFineError);                                                   // 20261007 ZJH 悬停看全文
    }
    const bool bEdit = state.bEditable;                                          // 20261007 ZJH 能不能改
    QVector<QTreeWidgetItem*> vecParents;                                        // 20261007 ZJH 每一层最近的组行（下标 = 深度）
    for (int i = 0; i < state.vecFineRows.size(); ++i) {   // 20261007 ZJH 逐行
        const BvFineRow& row = state.vecFineRows.at(i);                          // 20261007 ZJH 这一行
        QTreeWidgetItem* pParent = (row.nDepth > 0 && row.nDepth - 1 < vecParents.size()) ? vecParents.at(row.nDepth - 1) : nullptr;   // 20261007 ZJH 挂在上一层的组下
        auto* pItem = pParent ? new QTreeWidgetItem(pParent) : new QTreeWidgetItem(m_pFine);       // 20261007 ZJH 新行
        pItem->setText(0, row.strLabel);                                         // 20261007 ZJH 名称
        pItem->setToolTip(0, row.strPath);                                       // 20261007 ZJH 悬停看路径（报错点名用的就是它）
        pItem->setData(0, kRolePath, row.strPath);                               // 20261007 ZJH 路径
        pItem->setData(0, kRoleRow, i);                                          // 20261007 ZJH 下标
        if (row.bGroup) {   // 20261007 ZJH 组行：加粗、不能改
            QFont f = pItem->font(0);                                                               // 20261007 ZJH 取字体
            f.setBold(true);                                                                        // 20261007 ZJH 加粗
            pItem->setFont(0, f);                                                                   // 20261007 ZJH 换上
            pItem->setFlags(Qt::ItemIsEnabled);                                                     // 20261007 ZJH 只读
            vecParents.resize(row.nDepth + 1);                                   // 20261007 ZJH 这一层的组
            vecParents[row.nDepth] = pItem;                                                         // 20261007 ZJH 记下这一层的组
            continue;                                                                               // 20261007 ZJH 组行没有值
        }
        Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;          // 20261007 ZJH 叶子
        if (row.value.isBool()) {   // 20261007 ZJH 布尔：勾选框
            if (bEdit) flags |= Qt::ItemIsUserCheckable;                                            // 20261007 ZJH 能改才可勾
            pItem->setFlags(flags);                                                                 // 20261007 ZJH 布尔格的标志
            pItem->setCheckState(1, row.value.toBool() ? Qt::Checked : Qt::Unchecked);              // 20261007 ZJH 勾选态 = 值
        } else {   // 20261007 ZJH 数 / 掩模：文字
            if (bEdit) flags |= Qt::ItemIsEditable;                                                 // 20261007 ZJH 能改才可编辑
            pItem->setFlags(flags);                                                                 // 20261007 ZJH 文字格的标志
            pItem->setText(1, bvFineCellText(row.value));                                           // 20261007 ZJH 值的文字
        }
    }
    m_pFine->expandAll();                                                        // 20261007 ZJH 全展开（一眼看全）
    for (const QString& strPath : lstCollapsed) {                                // 20261007 ZJH 评审 m7：用户折起来的组照旧折着
        if (QTreeWidgetItem* p = fineItem(strPath)) p->setExpanded(false);       // 20261007 ZJH 还在就折回去
    }
    if (!strCurrent.isEmpty()) {                                                 // 20261007 ZJH 当前格还在就选回它
        if (QTreeWidgetItem* p = fineItem(strCurrent)) m_pFine->setCurrentItem(p);   // 20261007 ZJH 选回
    }
    if (m_pFine->verticalScrollBar()) m_pFine->verticalScrollBar()->setValue(nScroll);   // 20261007 ZJH 滚回原处（超出范围 Qt 自己钳）
    m_vecShownRows = state.vecFineRows;                                          // 20261007 ZJH 记下摆着的行
    m_bShownEditable = state.bEditable;                                          // 20261007 ZJH 记下可编辑性
    m_strShownFineError = state.strFineError;                                    // 20261007 ZJH 记下错误行
}

QTreeWidgetItem* BvTemplateBar::fineItem(const QString& strPath) const {                            // 20261007 ZJH 路径 → 摆着的那一项
    for (QTreeWidgetItemIterator it(m_pFine); *it; ++it) {                       // 20261007 ZJH 逐项找
        if ((*it)->data(0, kRolePath).toString() == strPath) return *it;         // 20261007 ZJH 找到
    }
    return nullptr;                                                              // 20261007 ZJH 没有
}

void BvTemplateBar::refillSlotCombo(int nSlot) {                                                    // 20261007 ZJH 槽下拉：模板 0、候补 1..4
    const QSignalBlocker block(m_pSlot);                                         // 20261007 ZJH 不当用户选择
    m_pSlot->clear();                                                                               // 20261007 ZJH 清空重填
    const int nCount = m_state.bPerProduct ? 5 : 1;                              // 20261007 ZJH 不分品种只有模板 0
    for (int j = 0; j < nCount; ++j) {   // 20261007 ZJH 模板 0、候补 1..4
        QString strText = bvSlotLabel(j);                                        // 20261007 ZJH 槽名
        if (m_state.bPerProduct && !m_state.arrSlotConfigured[static_cast<size_t>(j)]) strText += tr("（空）");   // 20261007 ZJH 没有模板
        m_pSlot->addItem(strText, j);                                                               // 20261007 ZJH data = 槽号
    }
    m_pSlot->setCurrentIndex(std::max(0, m_pSlot->findData(nSlot)));             // 20261007 ZJH 选中
    m_pSlot->setEnabled(m_state.bPerProduct);                                    // 20261007 ZJH 不分品种没得选
}

BvSlotRef BvTemplateBar::chosenTarget() const {                                                     // 20261007 ZJH 两个下拉此刻的选择
    return BvSlotRef{m_pProduct->currentData().toInt(), m_pSlot->currentData().toInt()};   // 20261007 ZJH 两个下拉此刻的
}

void BvTemplateBar::onComboActivated() {                                                            // 20261007 ZJH 槽下拉被用户换了
    if (m_bFilling) return;                                                      // 20261007 ZJH 程序化重摆
    const BvSlotRef r = chosenTarget();                                          // 20261007 ZJH 选的（品种不变、换了槽）
    emit targetChosen(r.nProduct, r.nSlot);                                      // 20261007 ZJH 宿主判有没有模板
}

void BvTemplateBar::onCreateClicked(bool bCopy) {                                                  // 20261007 ZJH 「新建 ▾」的一项
    const BvSlotRef r = chosenTarget();                                          // 20261007 ZJH 下拉选中的那一份
    // 20261007 ZJH 评审 M4：不分品种的节点点「新建」= 转成按品种、给品种表里的全部品种各生成一份——就地二次确认、点名哪些品种
    if (!m_state.bPerProduct && !m_state.vecConvertProducts.isEmpty()) {
        // 20261007 ZJH P2-5a 复审 Minor 7：「拷当前」与「BV 缺省」说的后果不同（缺省那个品种产线拍它会报未训练）
        armOrFire(bCopy ? QStringLiteral("newcopy") : QStringLiteral("newdefault"), bvConvertAsk(m_state.vecConvertProducts, bCopy, m_state.nConvertRequested),   // 20261007 ZJH 第一下只说后果
                  [this, r, bCopy] { emit createRequested(r.nProduct, r.nSlot, bCopy); });          // 20261007 ZJH 第二下才真发
        return;                                                                                     // 20261007 ZJH 等第二下
    }
    emit createRequested(r.nProduct, r.nSlot, bCopy);                            // 20261007 ZJH 按品种的节点新建一份：直接发（不影响别的品种）
}

void BvTemplateBar::onClearSlotClicked() {                                                          // 20261007 ZJH 「清掉这个候补」
    const BvSlotRef r = chosenTarget();                                          // 20261007 ZJH 下拉选中的那一份
    armOrFire(QStringLiteral("clear"), bvClearSlotAsk(r.nProduct, r.nSlot),      // 20261007 ZJH 第一下只说后果（评审 m11：「品种 N」放句首）
              [this, r] { emit clearSlotRequested(r.nProduct, r.nSlot); });                         // 20261007 ZJH 第二下才真发
}

void BvTemplateBar::onRemoveProductClicked() {                                                      // 20261007 ZJH 「删除本品种模板」
    const BvSlotRef r = chosenTarget();                                          // 20261007 ZJH 下拉选中的那一份
    int nWithTemplates = 0;                                                      // 20261007 ZJH 这个节点里有模板的品种数
    for (const BvTemplateEditor::ProductChoice& c : m_state.vecProducts) nWithTemplates += c.bHasTemplates ? 1 : 0;   // 20261007 ZJH 数
    const bool bLast = nWithTemplates == 1;                                      // 20261007 ZJH 评审 m6：这是最后一个品种模板（删掉后节点不分品种）
    armOrFire(QStringLiteral("remove"), bvRemoveProductAsk(r.nProduct, bLast),   // 20261007 ZJH 第一下只说后果（如实说最后一个的后果）
              [this, r] { emit removeProductRequested(r.nProduct); });                              // 20261007 ZJH 第二下才真发
}

void BvTemplateBar::triggerCreate(bool bCopy) { onCreateClicked(bCopy); }        // 20261007 ZJH 驱动程序用：等于点了菜单项
void BvTemplateBar::triggerRemoveProduct() { onRemoveProductClicked(); }         // 20261007 ZJH 驱动程序用：等于点了菜单项

void BvTemplateBar::chooseTarget(int nProduct, int nSlot) {                                      // 20261007 ZJH 离屏驱动程序用：等于用户选
    {
        const QSignalBlocker bp(m_pProduct);                                     // 20261007 ZJH 程序化定位
        const QSignalBlocker bs(m_pSlot);                                                           // 20261007 ZJH 槽下拉同样不发信号
        m_pProduct->setCurrentIndex(std::max(0, m_pProduct->findData(nProduct)));                   // 20261007 ZJH 定位品种
        m_pSlot->setCurrentIndex(std::max(0, m_pSlot->findData(nSlot)));                            // 20261007 ZJH 定位槽
    }
    emit targetChosen(nProduct, nSlot);                                          // 20261007 ZJH 与用户选同一条路
}

void BvTemplateBar::onFineItemChanged(QTreeWidgetItem* pItem, int nColumn) {                        // 20261007 ZJH 表里一格改了：解析、交宿主
    if (m_bFilling || !pItem || nColumn != 1) return;                            // 20261007 ZJH 程序化 / 不是值列
    const int nRow = pItem->data(0, kRoleRow).toInt();                           // 20261007 ZJH 行下标
    if (nRow < 0 || nRow >= m_state.vecFineRows.size()) return;                  // 20261007 ZJH 表已换（防御）
    const BvFineRow& row = m_state.vecFineRows.at(nRow);                         // 20261007 ZJH 这一行
    if (row.bGroup) return;                                                      // 20261007 ZJH 组行不改
    QJsonValue value;                                                            // 20261007 ZJH 解析结果
    if (row.value.isBool()) {   // 20261007 ZJH 勾选框
        value = QJsonValue(pItem->checkState(1) == Qt::Checked);                                    // 20261007 ZJH 勾选态即值
        if (value == row.value) return;                                          // 20261007 ZJH 没变
    } else {   // 20261007 ZJH 文字
        QString strErr;                                                          // 20261007 ZJH 认不出的原因
        if (!bvFineParseCell(row.value, pItem->text(1), &value, &strErr)) {                         // 20261007 ZJH 按原类型解析
            showMessage(tr("%1：%2").arg(row.strLabel, strErr), true);           // 20261007 ZJH 说原因
            const QSignalBlocker block(m_pFine);                                                    // 20261007 ZJH 退回时不当用户改动
            pItem->setText(1, bvFineCellText(row.value));                        // 20261007 ZJH 退回原值
            return;                                                                                 // 20261007 ZJH 认不出：不交出去
        }
        if (bvFineCellText(value) == bvFineCellText(row.value)) return;          // 20261007 ZJH 没变（焦点穿越）
    }
    // 20261007 ZJH 评审 C2：**排队**交给宿主，不在这个回调里同步发。宿主写完会重摆本条（setState → 精定位表重建 / 改值），
    // 同步发的话就在 itemChanged 回调里删掉了正在改的这一项——Qt 的 QTreeWidgetItem::setData 在发完数据变化之后对勾选态
    // 还要读这一项的父指针去通知父项，读的是已释放的内存（Debug 堆下必崩，Release 下读到什么算什么）。
    // 路径与值都拷出来（row 是 m_state 里的引用，重摆后悬空）；接收方按这两个值做事，不再回头看这一项
    const QString strPath = row.strPath;                                         // 20261007 ZJH 拷路径
    QTimer::singleShot(0, this, [this, strPath, value] { emit fineValueEdited(strPath, value); });   // 20261007 ZJH 回到事件循环再发（本条先析构则自动作废）
}

bool BvTemplateBar::editFineCell(const QString& strPath, const QString& strText) {                  // 20261007 ZJH 离屏驱动程序用：等于用户在这一格敲字
    QTreeWidgetItemIterator it(m_pFine);                                         // 20261007 ZJH 逐行找
    while (*it) {                                                                                   // 20261007 ZJH 逐行
        if ((*it)->data(0, kRolePath).toString() == strPath) {   // 20261007 ZJH 找到这一格
            const int nRow = (*it)->data(0, kRoleRow).toInt();                                      // 20261007 ZJH 行下标
            if (nRow >= 0 && nRow < m_state.vecFineRows.size() && m_state.vecFineRows.at(nRow).value.isBool()) {  // 20261007 ZJH 布尔格
                const bool b = (strText == QStringLiteral("1") || strText == tr("是"));   // 20261007 ZJH 布尔格：按文字勾
                (*it)->setCheckState(1, b ? Qt::Checked : Qt::Unchecked);        // 20261007 ZJH 触发 itemChanged
            } else {                                                                                // 20261007 ZJH 数 / 掩模格
                (*it)->setText(1, strText);                                      // 20261007 ZJH 触发 itemChanged（与编辑器提交同一个信号）
            }
            return true;                                                                            // 20261007 ZJH 找到了
        }
        ++it;                                                                                       // 20261007 ZJH 下一行
    }
    return false;   // 20261007 ZJH 没有这一格
}

int BvTemplateBar::fineRowCount() const {                                                           // 20261007 ZJH 表里的行数
    int n = 0;                                                                   // 20261007 ZJH 计数
    QTreeWidgetItemIterator it(m_pFine);                                                            // 20261007 ZJH 逐行走
    while (*it) { ++n; ++it; }                                                                      // 20261007 ZJH 数一遍
    return n;                                                                                       // 20261007 ZJH 交回
}

QString BvTemplateBar::statusText() const { return m_pStatus->chipText(); }   // 20261007 ZJH 全文

void BvTemplateBar::setPending(int nProduct, int nSlot, const std::array<bool, 5>& arrConfigured, const QString& strText) {  // 20261007 ZJH 选了还没有模板的那一份
    m_bFilling = true;                                                           // 20261007 ZJH 程序化
    {
        const QSignalBlocker block(m_pProduct);                                  // 20261007 ZJH 品种下拉停在选的那个
        m_pProduct->setCurrentIndex(std::max(0, m_pProduct->findData(nProduct)));                   // 20261007 ZJH 品种下拉停在选的那个
    }
    const std::array<bool, 5> arrKeep = m_state.arrSlotConfigured;               // 20261007 ZJH 事实里的（正在编辑那个品种的）
    m_state.arrSlotConfigured = arrConfigured;                                   // 20261007 ZJH 槽下拉按选的品种填
    refillSlotCombo(nSlot);                                                                         // 20261007 ZJH 按选的品种重填槽下拉
    m_state.arrSlotConfigured = arrKeep;                                         // 20261007 ZJH 事实不改（下一次 setState 按它）
    m_bFilling = false;                                                                             // 20261007 ZJH 程序化结束
    m_pBtnClear->setEnabled(false);                                              // 20261007 ZJH 还没有的东西没得清
    m_pBtnNew->setEnabled(m_state.bEditable);                                    // 20261007 ZJH 能改就能建
    showMessage(strText, false);                                                 // 20261007 ZJH 说怎么建
}

void BvTemplateBar::showMessage(const QString& strText, bool bError) {                              // 20261007 ZJH 状态行临时说一句
    m_bStatusError = bError;                                                     // 20261007 ZJH 红 / 正常
    m_bStatusWarn = false;                                                                          // 20261007 ZJH 不是提醒
    m_pStatus->setChipText(strText);                                                                // 20261007 ZJH 文字
    m_pStatus->setToolTip(strText);                                                                 // 20261007 ZJH 悬停看全文
    applyStatusColor();                                                                             // 20261007 ZJH 上色
}

void BvTemplateBar::armOrFire(const QString& strKey, const QString& strAsk, const std::function<void()>& fnFire) {  // 20261007 ZJH 就地二次确认（不弹框）
    if (m_strArmed == strKey && m_pArmTimer->isActive()) {   // 20261007 ZJH 时窗内第二下：真做
        m_strArmed.clear();                                                                         // 20261007 ZJH 清掉等确认
        m_pArmTimer->stop();                                                                        // 20261007 ZJH 时窗停掉
        fnFire();                                                                                   // 20261007 ZJH 真做
        return;                                                                                     // 20261007 ZJH 做完了
    }
    m_strArmed = strKey;                                                         // 20261007 ZJH 第一下：只记下、说清楚后果
    m_pArmTimer->start();                                                                           // 20261007 ZJH 开时窗
    showMessage(strAsk, true);                                                                      // 20261007 ZJH 说后果（红字）
}

void BvTemplateBar::applyStatusColor() {                                                            // 20261007 ZJH 状态行按主题令牌上色
    const ThemeTokens& t = Theme::instance().tokens();                           // 20261007 ZJH 当前主题
    const QColor c = m_bStatusError ? t.colorNgText : (m_bStatusWarn ? t.colorWarnText : t.colorTextDim);   // 20261007 ZJH 红 / 琥珀 / 次要灰
    m_pStatus->setStyleSheet(QStringLiteral("color: %1;").arg(c.name()));                           // 20261007 ZJH 行内样式（颜色来自令牌，不写死）
}

}  // namespace quartz::ui
