#include "PropertyPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "FieldPickerDialog.h"   // 20260925 ZJH B2：引用参数的「选…」
#include "NodeRefs.h"            // 20260925 ZJH B2：NodeRefFormat
#include "NodeRefCheck.h"        // 20260927 ZJH ②：提交前引用闸、常驻引用问题行
#include "PermGuard.h"           // 20260927 ZJH ②：没有改参权限时不摆「仍然写入」（让模型的权限闸照常拒）
#include <QEvent>

#include "Paths.h"   // 20260918 ZJH P2：路径框的兜底起始目录 = recipes

#include "PathExpand.h"   // 20260918 ZJH P2：起始目录要把 ${VAR} 展开
#include "ViewGeometry.h"   // 20260914 ZJH M1-T6：roiSummaryText 搬到了那里（唯一出处）
#include "Theme.h"
#include "ThemedWidgets.h"   // 20261028 ZJH P3-e：提示条与引用问题行用统一的行内横幅
#include "ThemedStyle.h"     // 20261028 ZJH P3-h：留着的一行操作提示上次要字色（跟主题）
#include "WheelGuard.h"   // 20261012 ZJH Q8 评审 B-I2：没焦点不吃滚轮（挪成公共头，机台页设置栏也用）
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>   // 20260930 ZJH P6g：参数名列宽（用户拖没拖过）
#include <QLabel>
#include <QDialog>          // 20260923 ZJH 多键选择器：就地弹一个小窗，不经宿主分发
#include <QDialogButtonBox>
#include <QFileDialog>   // 20260918 ZJH P2：路径参数的文件/目录框
#include <QLineEdit>
#include <QListWidget>      // 20260923 ZJH 多键选择器的勾选列表（顺序即层序）
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>   // 20261012 ZJH Q5-T6：属性变了重新套样式
#include <QTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <algorithm>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {
namespace {

// 20260927 ZJH ②：引用类下拉（输入图键）没焦点时不吃滚轮——WheelGuard 20261012 ZJH Q8 评审 B-I2 挪到公共头 WheelGuard.h

// 20260904 ZJH 按键在当前行集合里找一行：commitFromEditor 回写编辑器、Roi 摘要重绘都要知道这一行的 ParamType/
// Roi 形状，而 commitFromEditor 本身只收到 key 和 value，没有整行——找不到时返回空指针，调用方各自跳过回写
const PropertyRow* findRow(const QVector<PropertyRow>& vecRows, const QString& strKey) {
    for (const PropertyRow& row : vecRows) {  // 20261031 ZJH 逐行比键名
        if (row.strKey == strKey) return &row;  // 20261031 ZJH 键对上：交回这一行
    }
    return nullptr;  // 20261031 ZJH 没找到：调用方跳过回写
}

// 20260914 ZJH M1-T6：Roi 摘要文字（roiSummaryText）搬到 ViewGeometry 成为唯一出处——「区域」页也要同一份文案，
// 并补上了 ellipse / annulus / polygon。本文件下面三处调用点不变，只是解析到 ViewGeometry.h 里的那个声明

// 20260904 ZJH 把提交生效后的值写回编辑器控件；调用方须先确认 pEditor 是这一行当前挂着的编辑器。全程 QSignalBlocker：
// 写显示值这个动作本身会触发编辑器的 valueChanged/toggled/currentIndexChanged 信号，不挡住的话这条回写会被当成
// "用户又编辑了一次"，再送一轮提交，形成 提交 → 回写 → 触发信号 → 再提交 的死循环（简报明确点名的头号风险）
void writeBack(QWidget* pEditor, const PropertyRow& row, const QVariant& value) {
    switch (row.type) {  // 20261031 ZJH 按参数类型找对应的控件写值
    case abi::ParamType::Bool:  // 20261031 ZJH 布尔：勾选框
        if (auto* pCheck = qobject_cast<QCheckBox*>(pEditor)) {  // 20261031 ZJH 确认是勾选框才写
            const QSignalBlocker blocker(pCheck);                // 20261031 ZJH 挡住 toggled，回写不算一次编辑
            pCheck->setChecked(value.toBool());                  // 20261031 ZJH 写勾选状态
        }
        break;
    case abi::ParamType::Int:  // 20261031 ZJH 整数：整数框
        if (auto* pSpin = qobject_cast<QSpinBox*>(pEditor)) {  // 20261031 ZJH 确认是整数框才写
            const QSignalBlocker blocker(pSpin);               // 20261031 ZJH 挡住值变化信号
            pSpin->setValue(value.toInt());                    // 20261031 ZJH 写整数值
        }
        break;
    case abi::ParamType::Double:  // 20261031 ZJH 小数：小数框
        if (auto* pSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) {  // 20261031 ZJH 确认是小数框才写
            const QSignalBlocker blocker(pSpin);                     // 20261031 ZJH 挡住值变化信号
            pSpin->setValue(value.toDouble());                       // 20261031 ZJH 写小数值
        }
        break;
    // 20260923 ZJH **先 cast 再 findChild**：单键的 Text 编辑器是裸 QLineEdit，多键的是复合件
    //（QLineEdit + 「选择…」）。只写 qobject_cast 的话，多键行的 cast 返回 nullptr，
    // 整条回写静默失效——钳制/拒绝之后编辑器停在旧值上，用户看到的是"改了但没生效"且毫无报错。
    // 这一条是复查时逐支比对 File/Folder 分支才发现的，不是编译能挡住的那类错
    case abi::ParamType::Text: {
        QLineEdit* pLine = qobject_cast<QLineEdit*>(pEditor);  // 20261031 ZJH 单键时编辑器本身就是文本框
        if (!pLine) pLine = pEditor->findChild<QLineEdit*>();  // 20261031 ZJH 不是：多键复合件，往里找文本框
        if (pLine) {  // 20261031 ZJH 找到文本框才写
            const QSignalBlocker blocker(pLine);               // 20261031 ZJH 挡住失焦触发的 editingFinished
            pLine->setText(value.toString());                  // 20261031 ZJH 写文字
        }
        break;
    }
    // 20260918 ZJH P2：路径编辑器是个复合部件（QLineEdit + QPushButton），要往里找那个 QLineEdit。
    // QSignalBlocker 不可省：setText 会触发 editingFinished（失焦时），不挡就是"回显顺手又提交一遍"
    case abi::ParamType::File:
    case abi::ParamType::Folder:  // 20261031 ZJH 目录：同文件一样是文本框加按钮
        if (QLineEdit* pLine = pEditor->findChild<QLineEdit*>()) {  // 20261031 ZJH 往复合件里找文本框
            const QSignalBlocker blocker(pLine);                    // 20261031 ZJH 挡住失焦触发的 editingFinished
            pLine->setText(value.toString());                       // 20261031 ZJH 写路径
        }
        break;
    case abi::ParamType::Enum:  // 20261031 ZJH 枚举：下拉框
        if (auto* pCombo = qobject_cast<QComboBox*>(pEditor)) {  // 20261031 ZJH 确认是下拉框才写
            const QSignalBlocker blocker(pCombo);                // 20261031 ZJH 挡住 currentIndexChanged
            pCombo->setCurrentIndex(pCombo->findData(value));    // 20261031 ZJH 按值找下标并选中，找不到就清空选中
        }
        break;
    case abi::ParamType::Roi:  // 20261031 ZJH 区域：摘要标签加按钮
        // 20260904 ZJH Roi 的"编辑器"是个复合 QWidget（摘要 QLabel + 按钮），QLabel 没有会触发提交的信号，不需要
        // QSignalBlocker；找它唯一的 QLabel 子控件重写摘要文字即可（makeEditor 里只放了这一个 QLabel）
        if (QLabel* pSummary = pEditor->findChild<QLabel*>()) {
            pSummary->setText(roiSummaryText(row.strRoiShape, value.toMap()));  // 20261031 ZJH 按形状重写摘要文字
        }
        break;
    case abi::ParamType::Button:  // 20261031 ZJH 按钮：不提交值
        break;   // 20260904 ZJH Button 不提交值：makeEditor 里 Button 的 clicked 只 emit buttonPressed，从不调 commitFromEditor，这里理论不会被调用
    }
}

// 20260923 ZJH 多键选择器：一个勾选列表 + 上移/下移。**列表从上到下的顺序就是最终的层序**。
//
// 为什么是"一个带勾选的有序列表"而不是"左右两个框"：这两个算子要的不只是"选哪几个"，
// 还有**顺序**（景深融合按对焦距离单调、光度立体与天顶角/方位角逐项对应）。
// 一个列表同时表达"选没选"和"第几层"，用户不用在两个控件之间对照。
//
// 为什么就地弹窗、不走 roiEditRequested 那套宿主分发：那条路要在 FlowEditController 与
// NodeSetupWindow 两个宿主里各加一支键名特判，而这里根本不需要宿主的图/会话上下文——
// 候选在 PropertyModel 里已经算完了。与 File 分支就地弹 QFileDialog 同一取向
bool pickMultiKeys(QWidget* pParent, const QString& strLabel, const QString& strTip,
                   const QStringList& lstSelected, const QStringList& lstRest, QString* pStrOut) {
    QDialog dlg(pParent);  // 20261031 ZJH 就地弹的小窗，父窗口给调用方
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::PropertyPanel", "选择%1").arg(strLabel));  // 20261031 ZJH 窗口标题「选择<参数名>」
    auto* pLay = new QVBoxLayout(&dlg);  // 20261031 ZJH 整窗竖排：提示行、列表、上下移、确定取消

    // 把算子自己的 strTip 原样摆在这里：顺序的硬要求就写在那句话里，
    // 而这个窗口正是用户决定顺序的地方——提示离决策点越近越管用
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：算子的这段说明收进操作提示后面的 ⓘ（还在这个窗口、还在决策点旁边；原来是顶上一段常驻折行字，原字原样）；
    // 操作提示本身是做这件事必须看见的下一步，留在界面上、一行、次要字色
    auto* pHintRow = new QHBoxLayout();   // 20261028 ZJH 一行：操作提示 + ⓘ
    // 20261031 ZJH 操作提示：勾选与顺序的含义
    auto* pHint = new QLabel(QCoreApplication::translate("quartz::ui::PropertyPanel", "勾选要用的图，<b>从上到下的顺序就是层序</b>；用「上移 / 下移」调整。"), &dlg);
    bindThemedColor(pHint, &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-h：留着的操作提示一行、次要字色（跟主题）
    pHintRow->addWidget(pHint);                           // 20261028 ZJH 操作提示
    pHintRow->addWidget(new InfoTip(strTip, &dlg), 0, Qt::AlignVCenter);       // 20261028 ZJH 算子的说明（空 = ⓘ 自己藏起，同原来没有 strTip 时不摆）
    pHintRow->addStretch(1);                              // 20261028 ZJH 余宽放右边
    pLay->addLayout(pHintRow);   // 20261028 ZJH 操作提示 + ⓘ 一行摆在列表上面

    auto* pList = new QListWidget(&dlg);                  // 20261031 ZJH 勾选列表，从上到下即层序
    // 20261031 ZJH 往列表里加一项并设勾选状态
    auto addItem = [pList](const QString& strKey, bool bChecked) {
        auto* pItem = new QListWidgetItem(strKey, pList);  // 20261031 ZJH 新建一项挂进列表
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);      // 20261031 ZJH 让这一项可勾选
        pItem->setCheckState(bChecked ? Qt::Checked : Qt::Unchecked);   // 20261031 ZJH 按入参设勾或不勾
    };
    for (const QString& strKey : lstSelected) addItem(strKey, true);    // 已选的在上，且保持原顺序
    for (const QString& strKey : lstRest) addItem(strKey, false);       // 没选的在下，按流程顺序
    pLay->addWidget(pList, 1);  // 20261031 ZJH 列表拉伸，吃掉剩余高度

    auto* pRow = new QHBoxLayout();  // 20261031 ZJH 上移、下移一行横排
    auto* pBtnUp = new QPushButton(QCoreApplication::translate("quartz::ui::PropertyPanel", "上移"), &dlg);  // 20261031 ZJH 上移按钮
    auto* pBtnDown = new QPushButton(QCoreApplication::translate("quartz::ui::PropertyPanel", "下移"), &dlg);  // 20261031 ZJH 下移按钮
    pRow->addWidget(pBtnUp);         // 20261031 ZJH 上移在左
    pRow->addWidget(pBtnDown);       // 20261031 ZJH 下移紧跟
    pRow->addStretch(1);             // 20261031 ZJH 右边留空
    pLay->addLayout(pRow);           // 20261031 ZJH 按钮行挂在列表下面

    // 20260923 ZJH 上移/下移：takeItem + insertItem 会丢掉勾选态吗？不会——QListWidgetItem 是同一个对象，
    // take 只是把它从列表摘下来，checkState 存在 item 自己身上。但**必须重新设为当前行**，
    // 否则连点两次"上移"第二次会移到别的行上去
    auto move = [pList](int nDelta) {
        // 20261031 ZJH 把当前行挪 nDelta 位，越界就不动
        const int nRow = pList->currentRow();
        if (nRow < 0) return;  // 20261031 ZJH 没有当前行：不动
        const int nNew = nRow + nDelta;  // 20261031 ZJH 目标位置
        if (nNew < 0 || nNew >= pList->count()) return;  // 20261031 ZJH 越界：不动
        QListWidgetItem* pItem = pList->takeItem(nRow);  // 20261031 ZJH 摘下当前行，勾选态跟着这一项走
        pList->insertItem(nNew, pItem);                  // 20261031 ZJH 插到目标位置
        pList->setCurrentRow(nNew);                      // 20261031 ZJH 重新设为当前行，连点照样跟着走
    };
    QObject::connect(pBtnUp, &QPushButton::clicked, &dlg, [move]() { move(-1); });  // 20261031 ZJH 上移：往前挪一位
    QObject::connect(pBtnDown, &QPushButton::clicked, &dlg, [move]() { move(1); });  // 20261031 ZJH 下移：往后挪一位

    auto* pBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);  // 20261031 ZJH 确定与取消按钮
    QObject::connect(pBox, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);               // 20261031 ZJH 确定：关窗并返回接受
    QObject::connect(pBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);               // 20261031 ZJH 取消：关窗并返回拒绝
    pLay->addWidget(pBox);  // 20261031 ZJH 按钮挂在最下面

    if (dlg.exec() != QDialog::Accepted) return false;   // 取消：一个字都不改
    QStringList lstOut;     // 20261031 ZJH 勾上的键，按列表顺序
    // 20261031 ZJH 逐行收勾上的
    for (int i = 0; i < pList->count(); ++i) {
        QListWidgetItem* pItem = pList->item(i);         // 20261031 ZJH 这一行
        if (pItem->checkState() == Qt::Checked) lstOut << pItem->text();  // 20261031 ZJH 勾上的才收
    }
    // 20260923 ZJH 用「, 」还是「,」？用不带空格的逗号：算子侧 splitList 会 trim，两种都收，
    // 但方案 JSON 里存的串越短越好认，且与两个算子的规格缺省值写法一致
    *pStrOut = lstOut.join(QLatin1Char(','));
    return true;  // 20261031 ZJH 已写出结果
}

// 20260927 ZJH ② 复查 C14：引用问题逐条「· 」成行，最多列 kMaxLines 条，其余只报条数。自动换行的标签每多一行就抬高面板的
// 最小高度，而面板嵌在全屏主窗口的等拉伸网格里——三十行的 PLC 分配表全悬空时会把窗口撑出屏幕（记忆「无边框全屏窗口被撑出屏幕」）
QString cappedIssueLines(const QStringList& lst) {
    constexpr int kMaxLines = 6;   // 面板里最多列几条；应用确认框另有 12 条的上限（对话框高度的余量大得多）
    QStringList lstShown;          // 20261031 ZJH 实际列出的几条
    for (int i = 0; i < lst.size() && i < kMaxLines; ++i) lstShown << QStringLiteral("· %1").arg(lst.at(i));  // 20261031 ZJH 前 kMaxLines 条逐条加圆点
    if (lst.size() > kMaxLines) lstShown << QCoreApplication::translate("quartz::ui::PropertyPanel", "…另有 %1 条").arg(lst.size() - kMaxLines);   // 其余只报条数
    return lstShown.join(QLatin1Char('\n'));   // 每条一行
}

}   // namespace

// 20261021 ZJH Q17：工作区「输入图」页签也用这个选择器（右栏拿掉之后，多张输入图在那里按顺序选）
bool pickOrderedKeys(QWidget* pParent, const QString& strLabel, const QString& strTip, const QStringList& lstSelected, const QStringList& lstRest, QString* pStrOut) {
    return pickMultiKeys(pParent, strLabel, strTip, lstSelected, lstRest, pStrOut);   // 20261021 ZJH 同一个对话框
}

// 20261031 ZJH 点一下「仍然写入」，宿主顶栏那颗转过来用
bool PropertyPanel::clickForceWrite() {
    if (m_pForceWrite->isHidden() || m_pendingForce.strKey.isEmpty()) return false;   // 20261021 ZJH 没挂着（已作废 / 已写）
    m_pForceWrite->click();   // 20261021 ZJH 与点面板上那颗同一条路（核对工位 / 节点 / 值没变才写）
    return true;              // 20261031 ZJH 已经点下
}

// 20261031 ZJH 作废被引用闸拦下的那次提交：收按钮、清那句红字
void PropertyPanel::discardPendingForce() {
    const bool bHadPending = !m_pendingForce.strKey.isEmpty();   // 此刻是否挂着一次被拦下的提交
    m_pForceWrite->hide();  // 20261031 ZJH 收起「仍然写入」
    m_pendingForce = PendingForce();  // 20261031 ZJH 清掉挂着的那次提交
    if (bHadPending) {                // 20261031 ZJH 原来挂着一次：连那句提示一起收
        // 那句「没有写入…可点仍然写入」是为那次提交说的：提交作废，这句也收掉（别的提示不动）
        m_hintKind = HintKind::None;
        m_pHint->setMessage(InlineBanner::Level::Info, QString());   // 20261028 ZJH P3-e：空字 = 横幅藏起（原 clear）
        applyHintColor();  // 20261031 ZJH 横幅重新定级
    }
}

// 20261031 ZJH 构造：标题、参数树、提示条与「仍然写入」、常驻引用问题行，自上而下
PropertyPanel::PropertyPanel(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent)
    : QWidget(pParent), m_solution(solution), m_registry(registry) {
    // 20260907 ZJH 不再是悬浮抽屉：旧版抽屉构造函数这里原本有固定宽度 360 + 不透明 QPalette 背景三行
    // （悬浮在 HalconView 这个原生窗口前面必须自己画满背景，否则透出花屏）。本类摆在哪儿、多宽由外层布局决定——
    // 运行画面右栏「参数」页签会把它嵌进 QTabWidget 跟着页签宽度走，U1-b 流程编辑器也可能是另一种容器，
    // 写死 360 反而妨碍复用；背景色交给 QSS 的 QWidget 基底规则统一上色，不用本类自己画

    auto* pLayout = new QVBoxLayout(this);

    // 20260904 ZJH 标题：显示当前「工位 / 节点」；showNode 之前先给个占位文字，不留空白
    m_pTitle = new QLabel(tr("未选中节点"), this);
    // 20260904 ZJH 防御性编程自查发现：QLabel 默认 Qt::AutoText 会按内容"像不像 HTML"启发式决定要不要当富文本解析；
    // 标题文字里的工位名/节点名来自方案文件（recipe JSON，配置作者写的，不是完全不可控），万一恰好含 '<'/'>' 字符，
    // AutoText 可能把它当成没写全的标签而截断/错渲染。强制 PlainText，文字永远按字面显示，不做任何解析
    m_pTitle->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pTitle);  // 20261031 ZJH 标题放最上面

    m_pTree = new QTreeWidget(this);  // 20261031 ZJH 参数树
    m_pTree->setHeaderLabels({tr("参数"), tr("值")});  // 20261031 ZJH 两列：参数名、值
    m_pTree->setColumnWidth(0, 150);                // 20261031 ZJH 参数名列初始宽 150，之后按内容重算
    // 20260930 ZJH P6g：英文标签比中文长一截（「边幅值阈值」→ Edge amplitude threshold），固定 150 会截成「Edge amplitude th…」，
    // 改为按内容定宽（见 fitNameColumn）。用户拖过表头分隔线就尊重他的宽度——程序自己改宽时由 m_bAutoSizingCol0 挡住这条信号
    connect(m_pTree->header(), &QHeaderView::sectionResized, this, [this](int nSection, int, int) {
        if (nSection == 0 && !m_bAutoSizingCol0) m_bUserSizedCol0 = true;   // 只认参数名列、只认不是程序改的
    });
    m_pTree->viewport()->installEventFilter(this);   // 视口宽度变了（拖分隔条、窗口缩放、首次显示）重算列宽上限
    m_pTree->setAlternatingRowColors(true);   // 20260904 ZJH 隔行底色：现场层常见 5~8 行，颜色交替更容易对齐看清哪行对哪个编辑器
    // 20260907 ZJH T5 终审 B 同根因排查（先 Read 本类实现确认过）：本树不像 CheckItemTable 那样有整行红/黄底
    // （rebuild() 从未调 setBackground），但选中态背景同样会盖掉列 0 的层/分组/参数名文字颜色；而这棵树从来
    // 没连过 itemSelectionChanged，选中高亮本就是没有任何交互意义的视觉噪音。可编辑模式也一并关掉：列 1 的
    // QSpinBox/QComboBox 等是真正的子控件（setItemWidget 挂上去的），点击直接落在控件自己身上、不经过树的
    // 选中模型，Tab 焦点链走的是普通 QWidget 顺序，与树本身是否 NoFocus 无关——两种模式下都关不会影响任何编辑操作
    m_pTree->setSelectionMode(QAbstractItemView::NoSelection);
    m_pTree->setFocusPolicy(Qt::NoFocus);     // 20261031 ZJH 树不抢焦点，编辑器自己收焦点
    pLayout->addWidget(m_pTree, 1);           // 20260904 ZJH stretch=1：树占满标题和提示条之外的全部竖直空间

    // 20260904 ZJH 底部提示条：默认空文本自动换行；showCorrections 按"修正/拒绝/都没有"三种情况填内容与颜色
    // 20260904 ZJH 同上：拒绝原因来自 Solution::setParam 拼的错误文案，理论上是程序自己生成的文本，但拼接过程中
    // 可能带进类似 "< min" 这样的片段；锁死 PlainText，不让 AutoText 的启发式判断有机会误判
    // 20261028 ZJH P3-e（设计 §5）：自己染红 / 琥珀字的 QLabel 换成统一的行内横幅（拒绝 = 出错级、修正 = 警示级）；
    // 横幅的字本来就是纯文字、自动换行，没字自己藏起；颜色归全局样式表按令牌给
    m_pHint = new InlineBanner(this);
    // 20260927 ZJH ②：提示条右侧的「仍然写入」——引用闸拦下提交时才出现
    m_pForceWrite = new QPushButton(tr("仍然写入"), this);
    m_pForceWrite->hide();  // 20261031 ZJH 先藏起，引用闸拦下时才出现
    // 20261031 ZJH 点「仍然写入」：核对还是同一工位与节点，再绕过引用闸提交一次
    connect(m_pForceWrite, &QPushButton::clicked, this, [this] {
        const PendingForce pending = m_pendingForce;  // 20261031 ZJH 先拷下挂着的那次提交
        m_pForceWrite->hide();                        // 20261031 ZJH 点过就收起
        m_pendingForce = PendingForce();              // 20261031 ZJH 清掉挂着的，避免重复点
        // 面板已经换了节点（或工位）：那次提交没有意义了
        if (pending.strKey.isEmpty() || pending.strStation != m_model.station() || pending.strNode != m_model.node()) return;
        m_bBypassRefGate = true;                      // 20261031 ZJH 这一次提交跳过引用闸
        commitFromEditor(pending.strKey, pending.value);  // 20261031 ZJH 按原来的键与值重新提交
        m_bBypassRefGate = false;                     // 20261031 ZJH 恢复引用闸
    });
    auto* pHintRow = new QHBoxLayout();               // 20261031 ZJH 提示条一行：横幅在左，按钮在右
    pHintRow->setContentsMargins(0, 0, 0, 0);         // 20261031 ZJH 这一行不另留边
    pHintRow->addWidget(m_pHint, 1);                  // 20261031 ZJH 横幅吃满宽度
    pHintRow->addWidget(m_pForceWrite, 0, Qt::AlignTop);  // 20261031 ZJH 按钮贴顶，横幅多行时不往下掉
    pLayout->addLayout(pHintRow);                     // 20261031 ZJH 提示行挂在树下面
    // 20260927 ZJH ②：常驻的引用问题行（运行中的方案里本节点的引用问题；没有就空着）
    // 20261028 ZJH P3-e：同上换成行内横幅（有错误 = 出错级、只有提醒 = 警示级；空 = 藏起）
    m_pRefNote = new InlineBanner(this);
    pLayout->addWidget(m_pRefNote);  // 20261031 ZJH 引用问题行放最下面

    // 20260914 ZJH M0（缺口存档 U-09）：订阅主题变更，切深浅时把提示条重新上一遍色。
    // 为什么非订阅不可——提示条的红/橙是 showCorrections 手写的**行内样式表**（`color: #rrggbb`，取自
    // 令牌但写进去就固化成了一串十六进制）。Theme::apply 切换时重新生成的是全局 QSS，行内样式优先级更高、
    // 盖在它上面纹丝不动；于是切到浅色主题后，深色主题那档偏亮的红仍然挂在浅底上，对比度掉到几乎看不清，
    // 而这条提示恰恰是"参数被拒绝了"这种必须看清的话。这是本类与 CheckItemTable/StationTile 等同款的
    // 处理（它们也都因为手算颜色而订阅了同一个信号），本类是这一批里唯一漏掉的
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyHintColor(); });
}

// 20261031 ZJH 换显示的节点：空节点名 = 清空
void PropertyPanel::showNode(const QString& strStation, const QString& strNode) {
    // 20260927 ZJH ② 复查 C12：真换了目标，上一个节点被拦下的提交连同那句红字一起作废（原先按钮收了、红字还挂在新节点下面）
    if (strStation != m_model.station() || strNode != m_model.node()) discardPendingForce();
    // 20260904 ZJH 空节点名 = 清空：外层切工位时用空节点名调这里，先收起旧节点的属性表
    m_model.setNode(m_solution, m_registry, strStation, strNode);
    rebuild();  // 20261031 ZJH 按新节点重建参数树
}

// 20261031 ZJH 按当前工位与节点重新从方案读值并重建
void PropertyPanel::refresh() {
    // 20260904 ZJH 用当前 station()/node() 重新从方案读一遍值（训练后 refImage/trainRequest 变了、或外部改了参数）；
    // 沿用当前这两个名字，不改变"正在看哪个节点"这件事
    m_model.setNode(m_solution, m_registry, m_model.station(), m_model.node());
    rebuild();  // 20261031 ZJH 按新读的值重建参数树
}

// 20260922 ZJH 见头文件。数字取 260：够装下「直线度上限」这种五字标签 + 一个普通数值框，
// 再窄就连参数名都看不全了；而 260 × (12/3) = 1040，远在任何现代屏幕的宽度之内
QSize PropertyPanel::minimumSizeHint() const {
    constexpr int kMaxMinWidth = 260;   // 本面板愿意向外宣告的最大"最小宽度"
    const QSize base = QWidget::minimumSizeHint();  // 20261031 ZJH 布局算出来的最小尺寸
    return QSize(std::min(base.width(), kMaxMinWidth), base.height());  // 20261031 ZJH 宽度封顶 260，高度照布局
}

// 20261031 ZJH 切只读或可编辑，变了才重建
void PropertyPanel::setReadOnly(bool bReadOnly) {
    if (m_bReadOnly == bReadOnly) return;   // 20260907 ZJH 没变化不用重建，避免无谓的整树重造
    discardPendingForce();   // 20260927 ZJH ② 复查 C12：切只读（降权）时被拦下的那次提交作废，不能留着给下一个人点
    m_bReadOnly = bReadOnly;                // 20261031 ZJH 记下新模式
    rebuild();   // 20260907 ZJH 模式切换要立刻反映在树上，不等下一次 showNode/refresh
}

// 20261031 ZJH 外层 ROI 编辑确定后，把新区域按提交通路写进方案
void PropertyPanel::applyRoi(const QString& strKey, const QVariantMap& roi) {
    // 20260904 ZJH 与手改数值同一条提交通路：校验、修正回显、失败回滚、依赖行重建全部复用 commitFromEditor；
    // 成功后这一行摘要文字的刷新也在 commitFromEditor 的回写步骤里统一处理（writeBack 的 Roi 分支找 QLabel 改文字）。
    // 只读模式下 commitFromEditor 开头即短路返回，这里不用重复判断
    commitFromEditor(strKey, roi);
}

// 20261031 ZJH 按行模型重建整棵参数树，并重贴调过参数的高亮
void PropertyPanel::rebuild() {
    m_mapEditors.clear();  // 20261031 ZJH 先清编辑器表，树清空后它们都会被删
    m_pTree->clear();   // 20260904 ZJH QTreeWidget 拥有 setItemWidget 挂上去的编辑器：删项连带删掉，不用逐个 delete
    // 20260904 ZJH 标题先按当前 station()/node() 写好：节点名为空时明确提示"未选中节点"，非空时"<工位> / <节点>"
    m_pTitle->setText(m_model.node().isEmpty() ? tr("未选中节点")
                                                : QStringLiteral("%1 / %2").arg(m_model.station(), m_model.node()));
    refreshRefNote();   // 20260927 ZJH ②：换节点 / 刷新时常驻引用问题行跟着重算（没有节点时清空）
    if (m_pendingForce.strStation != m_model.station() || m_pendingForce.strNode != m_model.node()) discardPendingForce();   // 换了节点：上一个节点被拦下的提交作废
    // 20260927 ZJH ② 复查 R2（K12）：同一节点，但那个键已被外部改过（refresh 重读方案后值变了）——被拦下的那次提交是对旧状态说的，作废
    else if (!m_pendingForce.strKey.isEmpty() && m_model.value(m_pendingForce.strKey) != m_pendingForce.varShown) discardPendingForce();
    if (m_model.node().isEmpty()) return;   // 20260904 ZJH 没有节点：树留空，标题已经写好，不用往下建树

    // 20260904 ZJH 层的显示顺序固定为 现场/判定/专家/显示（设计 §6.1）。核实：本工程唯一的 ParamTier 定义
    // （src/01视觉内核/abi/ParamSpec.h 的 enum class ParamTier，架构设计文档 §5.7 附录同款定义）声明顺序 Field/Judge/Expert/Display 恰好
    // 对应现场/判定/专家/显示这个顺序（枚举声明行自带的中文注释就是这么配的），但这里仍然显式列出、不直接拿
    // static_cast<ParamTier>(i) 挨个转下标遍历——UI 要求的显示顺序和 abi 头文件的枚举声明顺序是两件事，只是眼下
    // 数值恰好相等；写成显式表以后 abi 一侧插入新档位或调整声明顺序，这里不用跟着联动改，也不会因为巧合被打破而静默排错
    // 20260930 ZJH P6g：去掉 static——函数内 static 只在第一次调用时求值，tr() 会钉住那一刻的界面语言
    //（卸掉译文后层名仍是英文，冒烟实测）；四项的小表每次重建现造，代价可以忽略
    struct TierInfo { abi::ParamTier tier; QString strLabel; };
    // 20261031 ZJH 四个档的显示顺序与名字，每次现造以跟上界面语言
    const TierInfo kTierOrder[] = {
        {abi::ParamTier::Field,   tr("现场")},  // 20261031 ZJH 现场档排第一
        {abi::ParamTier::Judge,   tr("判定")},
        {abi::ParamTier::Expert,  tr("专家")},
        {abi::ParamTier::Display, tr("显示")},
        // 20260921 ZJH Hidden **不列在这里**，于是它的行永远进不了树。见 ParamSpec.h 里那段头注：
        // 键仍在、值仍在、算子照读，只是不渲染
    };

    const QVector<PropertyRow> vecRows = m_model.rows();  // 20261031 ZJH 当前节点的全部行
    // 20261031 ZJH 按固定档位顺序逐档建树
    for (const TierInfo& tierInfo : kTierOrder) {
        // 20260914 ZJH M1-T5：整档跳过——节点设置窗口把「判定」档藏起来（上下限只在判定页改）。
        // 放在档这一层而不是行那一层：档节点是懒建的，档内一行都不进就不会出现一个空的「判定」分组标题
        if (m_setHiddenTiers.contains(tierInfo.tier)) continue;
        QTreeWidgetItem* pTierItem = nullptr;          // 20260904 ZJH 懒建：这一层第一次遇到可见行才建，层下没有可见行就不建该层节点
        QMap<QString, QTreeWidgetItem*> mapGroups;     // 20260904 ZJH 本层内 分组名 → 分组节点，出了这层循环就不再用
        // 20261031 ZJH 逐行看是否属于这一档
        for (const PropertyRow& row : vecRows) {
            if (row.tier != tierInfo.tier) continue;   // 不是这一层的行，留给它自己所在的那一轮处理
            if (!m_model.isVisible(row)) continue;      // 依赖键的当前值不在 lstShowWhen 里：这一行现在不该显示
            // 20260907 ZJH 只读新增分支：Button 类型参数（形状匹配的"训练"）是动作触发器，不是可查看的一个值——
            // 只读视图里放一个点了没反应的假按钮只会让人以为软件坏了，干脆整行跳过，不占只读树的一行
            if (m_bReadOnly && row.type == abi::ParamType::Button) continue;
            if (!pTierItem) {  // 20261031 ZJH 这一档遇到第一条可见行：建档节点
                pTierItem = new QTreeWidgetItem(m_pTree);  // 20261031 ZJH 档节点挂在树根
                pTierItem->setText(0, tierInfo.strLabel);  // 20261031 ZJH 第一列写档名
                // 20260921 ZJH **全部默认展开**（用户 09-21：「参数是折叠的导致做起来很麻烦」）。
                // 原先只展开现场档，而且分组那一层也是折着的 —— 于是打开「设定」页看到的是
                // 「现场 → 模型⊞ / 查找⊞ / 输入⊞」，**一个参数都没有**，要点三下才见到第一个值。
                // 对照参考软件：VisionBOX 17 个参数全平铺在一页（整个 6800 行界面定义里搜不到一个"高级"），
                // 奥普特别的工具都有 Advanced，唯独轮廓匹配一个 Advanced 字样都没有 —— 它们是故意选「少」，
                // 不是选「分层」。参数砍到十几个之后，平铺一屏放得下，折叠只剩坏处
                pTierItem->setExpanded(true);
            }
            QTreeWidgetItem*& pGroupItem = mapGroups[row.strGroup];   // 不存在的键，QMap 按值类型默认构造成 nullptr
            if (!pGroupItem) {                   // 20261031 ZJH 这一组第一次出现：建分组节点
                pGroupItem = new QTreeWidgetItem(pTierItem);          // 20261031 ZJH 分组节点挂在档节点下
                pGroupItem->setText(0, row.strGroup);                 // 20261031 ZJH 第一列写分组名
                pGroupItem->setExpanded(true);   // 20260921 ZJH 分组同样默认展开，理由同上面档那一行
            }
            auto* pLeaf = new QTreeWidgetItem(pGroupItem);            // 20261031 ZJH 参数行挂在分组下
            pLeaf->setText(0, row.strLabel);     // 20261031 ZJH 第一列写参数名
            // 20260922 ZJH 提示要**两列都设、而且要设到控件上**（用户 09-22：「鼠标挪到对应的参数旁边停留要有提示」）。
            // 原先只有 setToolTip(0, ...)：第二列被 setItemWidget 放的编辑控件整个盖住，
            // QTreeWidgetItem 那一格的提示根本露不出来——鼠标停在**值**那边（多数人下意识停的位置）什么都没有。
            // 三处一起设：列 0 的名字、列 1 的单元格（控件没铺满时露出的那点空白）、以及控件本身
            // 算子写了提示就用它；没写的用规格现拼一句（见 fallbackTip）——保证任何一行停上去都有东西
            // 20260925 ZJH A8：写了说明的也要带上范围/缺省/键名（见 paramTooltip）——原先恰恰是这批看不到
            const QString strTip = paramTooltip(row);
            pLeaf->setToolTip(0, strTip);  // 20261031 ZJH 参数名列的悬停提示
            pLeaf->setToolTip(1, strTip);  // 20261031 ZJH 值列的悬停提示
            if (m_bReadOnly) {             // 20261031 ZJH 只读模式：第二列只放文字
                // 20260907 ZJH 只读：第二列放纯文字 QLabel，不进 m_mapEditors——没有编辑器，refresh() 也无值可回写
                QWidget* pValue = makeReadOnlyLabel(row);
                pValue->setToolTip(strTip);  // 20261031 ZJH 文字标签也挂提示
                m_pTree->setItemWidget(pLeaf, 1, pValue);    // 20261031 ZJH 挂到第二列
            } else {  // 20261031 ZJH 可编辑模式：按类型造编辑器
                QWidget* pEditor = makeEditor(row);          // 20261031 ZJH 按参数类型造编辑器
                pEditor->setProperty("qzKey", row.strKey);   // 20260904 ZJH 简报要求的调试线索：本实现用 m_mapEditors 按键回写，这个属性备用（例如以后用 Qt 检查器核对某个控件对应哪个键）
                pEditor->setToolTip(strTip);                 // 20261031 ZJH 编辑器本身挂提示，鼠标停在值上也看得到
                m_pTree->setItemWidget(pLeaf, 1, pEditor);   // 20261031 ZJH 挂到第二列
                m_mapEditors.insert(row.strKey, pEditor);    // 20261031 ZJH 登记，提交后按键回写
            }
        }
    }
    fitNameColumn();   // 20260930 ZJH P6g：换了节点，标签长短跟着变——参数名列重新定宽
    applyTunedMarks();  // 20261012 ZJH Q5-T6：期内重建照亮刚调过的参数
}

// 20261031 ZJH 给刚取样或调优过的键挂一段时间的强调高亮
void PropertyPanel::setTunedKeys(const QString& strStation, const QString& strNode, const QStringList& lstKeys, int nMs) {
    m_strTunedStation = strStation;                                    // 20261012 ZJH 高亮属于哪个节点
    m_strTunedNode = strNode;  // 20261031 ZJH 高亮属于哪个节点
    m_setTunedKeys = QSet<QString>(lstKeys.cbegin(), lstKeys.cend());  // 20261012 ZJH 新的一批顶掉上一批
    m_tunedDeadline = QDeadlineTimer(std::max(0, nMs));                // 20261012 ZJH 到期
    if (!m_pTunedTimer) {                                              // 20261012 ZJH 懒建到期定时器
        m_pTunedTimer = new QTimer(this);  // 20261031 ZJH 新建到期定时器
        m_pTunedTimer->setSingleShot(true);  // 20261031 ZJH 只响一次
        // 20261031 ZJH 到期：清高亮表并摘掉属性
        connect(m_pTunedTimer, &QTimer::timeout, this, [this] {
            m_setTunedKeys.clear();   // 20261012 ZJH 到期：表清空、编辑器摘属性
            applyTunedMarks();        // 20261031 ZJH 摘掉编辑器上的属性
        });
    }
    m_pTunedTimer->start(std::max(0, nMs));  // 20261031 ZJH 重新开始计时
    applyTunedMarks();   // 20261012 ZJH 此刻的编辑器当场亮
}

// 20261031 ZJH 按高亮表给编辑器贴或摘属性 tuned
void PropertyPanel::applyTunedMarks() {
    // 20261012 ZJH 表里的键属于面板此刻显示的节点、还没到期，才亮
    const bool bLive = !m_setTunedKeys.isEmpty() && !m_tunedDeadline.hasExpired() && m_model.station() == m_strTunedStation
                       && m_model.node() == m_strTunedNode;
    // 20261031 ZJH 逐个编辑器按高亮表贴或摘属性
    for (auto it = m_mapEditors.cbegin(); it != m_mapEditors.cend(); ++it) {
        QWidget* pEditor = it.value();  // 20261031 ZJH 这个键的编辑器
        const bool bOn = bLive && m_setTunedKeys.contains(it.key());   // 20261012 ZJH 这一个该不该亮
        if (pEditor->property("tuned").toBool() == bOn) continue;      // 20261012 ZJH 没变不重贴
        pEditor->setProperty("tuned", bOn);  // 20261031 ZJH 贴或摘属性
        // 20261012 ZJH 属性选择器要重新套样式；区域行是复合控件（摘要标签 + 按钮），后代选择器靠子控件也重套
        QList<QWidget*> lstWidgets = pEditor->findChildren<QWidget*>();   // 20261012 ZJH 先落成具名变量（范围 for 里接临时量会悬空）
        lstWidgets << pEditor;               // 20261031 ZJH 编辑器自身也要重套样式
        // 20261031 ZJH 逐个控件重套样式，属性选择器才生效
        for (QWidget* w : lstWidgets) {
            w->style()->unpolish(w);         // 20261031 ZJH 先撤掉旧样式
            w->style()->polish(w);           // 20261031 ZJH 按新属性重套
        }
        pEditor->update();                   // 20261031 ZJH 重画
    }
}

// 20261031 ZJH 此刻带 tuned 的编辑器的键，用例读
QStringList PropertyPanel::tunedKeys() const {
    QStringList lst;   // 20261012 ZJH 此刻带 tuned 的编辑器
    // 20261031 ZJH 逐个编辑器看有没有贴着 tuned
    for (auto it = m_mapEditors.cbegin(); it != m_mapEditors.cend(); ++it) {
        if (it.value()->property("tuned").toBool()) lst << it.key();  // 20261031 ZJH 带属性的收进来
    }
    return lst;  // 20261031 ZJH 交回键表
}

// 20260930 ZJH P6g：参数名列按最长标签定宽。下限 150 = 原先的固定宽（中文标签基本都在这以内，中文界面不变样）；
// 上限取树视口的一半——值列至少留一半给数值框 / 下拉，不能为了露全标签把值挤没。面板拉宽时上限跟着放宽，
// 英文长标签就露全了；用户手动拖过分隔线就不再动（他的宽度优先）
void PropertyPanel::fitNameColumn() {
    if (m_bUserSizedCol0) return;   // 用户拖过：尊重他的宽度
    constexpr int kMinWidth = 150;  // 原先的固定宽
    m_bAutoSizingCol0 = true;       // 下面两次改宽是程序自己改的，不算用户拖
    m_pTree->resizeColumnToContents(0);   // 先量出最长标签（含层级缩进）要多宽
    const int nCap = std::max(kMinWidth, m_pTree->viewport()->width() / 2);   // 至少把一半留给值列
    m_pTree->setColumnWidth(0, std::clamp(m_pTree->columnWidth(0), kMinWidth, nCap));  // 20261031 ZJH 参数名列宽夹在 150 与上限之间
    m_bAutoSizingCol0 = false;            // 20261031 ZJH 程序改宽结束，之后的宽度变化算用户拖的
}

// 20261031 ZJH 事件过滤：树视口尺寸变了就重算参数名列宽
bool PropertyPanel::eventFilter(QObject* pWatched, QEvent* pEvent) {
    // 20260930 ZJH P6g：树视口尺寸变了（拖分隔条、窗口缩放、首次显示）——参数名列的上限跟着变，重算一次
    if (pWatched == m_pTree->viewport() && pEvent->type() == QEvent::Resize) fitNameColumn();
    return QWidget::eventFilter(pWatched, pEvent);   // 不吞事件：视口照常处理自己的尺寸变化
}

// 20261031 ZJH 只读模式第二列：把当前值转成人读文字的标签
QWidget* PropertyPanel::makeReadOnlyLabel(const PropertyRow& row) {
    // 20260907 ZJH 只读第二列：把当前值转成人读文字。不建任何会发信号的控件，纯展示——
    // 这也是为什么只读模式下 roiEditRequested/buttonPressed/paramCommitted 永不发出：这里根本没有信号源
    QString strText;
    switch (row.type) {  // 20261031 ZJH 按参数类型转文字
    case abi::ParamType::Bool:  // 20261031 ZJH 布尔：是或否
        strText = row.varValue.toBool() ? tr("是") : tr("否");  // 20261031 ZJH 真写「是」，假写「否」
        break;
    case abi::ParamType::Int:   // 20261031 ZJH 整数
        strText = QString::number(row.varValue.toInt());          // 20261031 ZJH 整数转文字
        if (!row.strSuffix.isEmpty()) strText += row.strSuffix;   // 20260907 ZJH 跟可编辑模式的 QSpinBox::setSuffix 显示同一份信息，只读别丢单位
        break;
    case abi::ParamType::Double:  // 20261031 ZJH 小数
        strText = QString::number(row.varValue.toDouble(), 'f', row.nDecimals);   // 20260907 ZJH 小数位数与 QDoubleSpinBox::setDecimals 同口径
        if (!row.strSuffix.isEmpty()) strText += row.strSuffix;                   // 20261031 ZJH 有单位就接上
        break;
    case abi::ParamType::Text:  // 20261031 ZJH 文本
    // 20260918 ZJH P2：路径也原样显示（只读态下它就是一行字），与 Text 同款
    case abi::ParamType::File:
    case abi::ParamType::Folder:             // 20261031 ZJH 目录
        strText = row.varValue.toString();   // 20260907 ZJH 文本类原样显示，不做加工
        break;
    case abi::ParamType::Enum: {             // 20261031 ZJH 枚举：按值找显示文字
        // 20260907 ZJH 按值找回对应的显示文字，逻辑与 makeEditor 里 QComboBox::findData 等价（按值找下标）；
        // lstEnumText/lstEnumValue 长度理论相等，取较短者兜底，避免规格写漏一半时越界（同 makeEditor 的防御）
        const int nCount = static_cast<int>(std::min(row.lstEnumText.size(), row.lstEnumValue.size()));
        int nIndex = -1;  // 20261031 ZJH 找到的下标，-1 = 不在表里
        // 20261031 ZJH 逐个枚举值比
        for (int i = 0; i < nCount; ++i) {
            if (row.lstEnumValue[i] == row.varValue) { nIndex = i; break; }  // 20261031 ZJH 对上就记下并停
        }
        // 20260907 ZJH 当前值不在枚举表里（规格升级、方案文件被手改坏）：显示空串而不是瞎猜一个，
        // 与 makeEditor 里 nIndex<0 时 setCurrentIndex(-1) 清空显示的处理同一个态度——看得出不对劲，好过看不出是假的
        strText = (nIndex >= 0) ? row.lstEnumText[nIndex] : QString();
        break;
    }
    case abi::ParamType::Roi:  // 20261031 ZJH 区域：写成摘要文字
        strText = roiSummaryText(row.strRoiShape, row.varValue.toMap());   // 20260907 ZJH 复用与可编辑模式相同的摘要文字生成，两种模式看到的文案一致
        break;
    case abi::ParamType::Button:  // 20261031 ZJH 按钮：只读模式下不建
        break;   // 20260907 ZJH 不会走到这里：rebuild() 对只读模式下的 Button 行已经整行 continue，本函数理论不会被调用
    }
    auto* pLabel = new QLabel(strText);     // 20261031 ZJH 纯文字标签
    pLabel->setTextFormat(Qt::PlainText);   // 20260907 ZJH 同 m_pTitle/m_pHint：值来自方案文件/算子规格，不做 HTML 解析
    return pLabel;  // 20261031 ZJH 交回标签
}

// 20261031 ZJH 可编辑模式：按参数类型造一个编辑器，接好提交信号
QWidget* PropertyPanel::makeEditor(const PropertyRow& row) {
    // 20260904 ZJH lambda 只能安全捕获"值"：row 引用的是 rebuild() 局部变量 vecRows 里的一个元素，makeEditor
    // 返回之后这个引用就失效了；下面每个 connect 的 lambda 都只捕获从 row 拷出来的 QString（strKey/strShape），
    // 绝不捕获 row 本身或它的引用
    switch (row.type) {
    case abi::ParamType::Bool: {                      // 20261031 ZJH 布尔：勾选框
        auto* pWidget = new QCheckBox();              // 20261031 ZJH 勾选框
        pWidget->setChecked(row.varValue.toBool());   // 20260904 ZJH 初值先设：这时还没 connect，不会触发提交
        const QString strKey = row.strKey;            // 20261031 ZJH 只捕获键的拷贝
        // 20260904 ZJH toggled(bool)：用户点击切换勾选状态时触发，携带切换后的新状态；Bool 没有中间态，直接提交
        connect(pWidget, &QCheckBox::toggled, this, [this, strKey](bool bChecked) {
            commitFromEditor(strKey, bChecked);       // 20261031 ZJH 切换即提交
        });
        return pWidget;  // 20261031 ZJH 交回勾选框
    }
    case abi::ParamType::Int: {  // 20261031 ZJH 整数：整数框
        auto* pWidget = new QSpinBox();  // 20261031 ZJH 整数框
        // 20260904 ZJH 范围为空 QVariant（规格没写上下限）时兜到 int 全范围，否则 QSpinBox 默认 0..99 会把不在
        // 这个区间的缺省值/当前值卡住；"是否设了范围"用 isValid() 判断，与 abi::ParamSet::validate 的钳制判据一致
        const int nMin = row.varMin.isValid() ? row.varMin.toInt() : std::numeric_limits<int>::min();
        const int nMax = row.varMax.isValid() ? row.varMax.toInt() : std::numeric_limits<int>::max();  // 20261031 ZJH 上限，没写按整型最大
        pWidget->setRange(nMin, nMax);  // 20261031 ZJH 设范围
        if (!row.strSuffix.isEmpty()) pWidget->setSuffix(row.strSuffix);  // 20261031 ZJH 有单位就显示在框尾
        // 20260904 ZJH 奇数专用步进：上下箭头每次 ±2 仍是奇数；真正"拒绝偶数"的校验在 ParamSet::validate，
        // 这里只是让默认的上下箭头顺着约束走，不代替校验
        if (row.bOddOnly) pWidget->setSingleStep(2);
        pWidget->setValue(row.varValue.toInt());   // 20260904 ZJH 初值先设，之后才 connect，理由同 Bool 分支
        const QString strKey = row.strKey;         // 20261031 ZJH 只捕获键的拷贝
        // 20261031 ZJH 编辑完成：失焦或回车时提交一次
        connect(pWidget, &QSpinBox::editingFinished, this, [this, pWidget, strKey]() {
            // 20260904 ZJH editingFinished：失焦或按回车时触发一次，连续调整数值的中间过程不会逐次触发，符合"编辑完成才提交"
            commitFromEditor(strKey, pWidget->value());
        });
        return pWidget;  // 20261031 ZJH 交回整数框
    }
    case abi::ParamType::Double: {  // 20261031 ZJH 小数：小数框
        auto* pWidget = new QDoubleSpinBox();  // 20261031 ZJH 小数框
        pWidget->setDecimals(row.nDecimals);   // 20261031 ZJH 小数位数按规格
        const double dMin = row.varMin.isValid() ? row.varMin.toDouble() : -1e9;  // 20261031 ZJH 下限，没写按 -1e9
        const double dMax = row.varMax.isValid() ? row.varMax.toDouble() : 1e9;   // 20261031 ZJH 上限，没写按 1e9
        pWidget->setRange(dMin, dMax);         // 20261031 ZJH 设范围
        if (!row.strSuffix.isEmpty()) pWidget->setSuffix(row.strSuffix);          // 20261031 ZJH 有单位就显示在框尾
        pWidget->setValue(row.varValue.toDouble());  // 20261031 ZJH 初值先设，之后才接信号
        const QString strKey = row.strKey;           // 20261031 ZJH 只捕获键的拷贝
        // 20261031 ZJH 编辑完成：失焦或回车时提交一次
        connect(pWidget, &QDoubleSpinBox::editingFinished, this, [this, pWidget, strKey]() {
            commitFromEditor(strKey, pWidget->value());  // 20261031 ZJH 提交框里的值
        });
        return pWidget;  // 20261031 ZJH 交回小数框
    }
    // 20260923 ZJH 多键的 Text（景深融合 / 光度立体的「输入图键」）：文本框 + 「选择…」。
    // 结构照搬下面 File/Folder 那一支——它已经把复合件的边距、spacing、按钮不抢宽、
    // 手敲照样走同一条提交通路这四件事解决过一遍了，没必要再发明一遍。
    // **文本框留着**（不是只给按钮）：串短的时候直接敲比开窗快，而且能粘贴
    case abi::ParamType::Text:
        if (row.bMultiKey) {  // 20261031 ZJH 多键文本：文本框加「选择…」
            auto* pWrap = new QWidget();            // 20261031 ZJH 复合件外框
            auto* pLay = new QHBoxLayout(pWrap);    // 20261031 ZJH 横排：文本框在左，按钮在右
            pLay->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 复合件不另留边
            pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
            auto* pLine = new QLineEdit(pWrap);     // 20261031 ZJH 文本框
            pLine->setText(row.varValue.toString());  // 20261031 ZJH 初值
            auto* pBtn = new QPushButton(tr("选择…"), pWrap);  // 20261031 ZJH 「选择…」：开有序多键选择器
            // 20260923 ZJH 按钮设 Fixed：属性面板的最小宽被钳在 260px（见 minimumSizeHint 那条注释），
            // 给按钮设最小宽会让它在窄面板里被裁掉右半截、点不到
            pBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
            pLay->addWidget(pLine, 1);  // 20261031 ZJH 文本框吃满
            pLay->addWidget(pBtn, 0);   // 20261031 ZJH 按钮不拉伸
            const QString strKey = row.strKey;  // 20261031 ZJH 只捕获键的拷贝
            const QString strLabel = row.strLabel;  // 20261031 ZJH 选择器标题用的参数名
            const QString strTip = row.strTip;      // 20261031 ZJH 选择器里显示的算子说明
            // 候选由 PropertyModel 现算好放在 lstEnumValue 里（多键这一档 row.type 仍是 Text，
            // 借用这两个字段只是为了不给 PropertyRow 再加一对同义字段）
            QStringList lstCand;
            for (const QVariant& v : row.lstEnumValue) lstCand << v.toString();  // 20261031 ZJH 候选值转成字符串
            // 20261031 ZJH 文本框编辑完成：直接提交框里的串
            connect(pLine, &QLineEdit::editingFinished, this, [this, pLine, strKey]() {
                commitFromEditor(strKey, pLine->text());   // 手敲/粘贴照旧走同一条提交通路
            });
            // 20261031 ZJH 点「选择…」：按当前串分出已选与其余，弹选择器
            connect(pBtn, &QPushButton::clicked, this, [this, pLine, strKey, strLabel, strTip, lstCand]() {
                QStringList lstRest;                       // 20261031 ZJH 没选的候选
                const QStringList lstSel = splitMultiKeys(pLine->text(), lstCand, &lstRest);    // 20261031 ZJH 当前串里已选的键，按原顺序
                QString strNew;  // 20261031 ZJH 选择器给回的新串
                if (!pickMultiKeys(this, strLabel, strTip, lstSel, lstRest, &strNew)) return;   // 取消
                pLine->setText(strNew);  // 20261031 ZJH 新串写回文本框
                commitFromEditor(strKey, strNew);  // 20261031 ZJH 提交新串
            });
            return pWrap;                // 20261031 ZJH 交回复合件
        } else if (row.nRefFormat >= 0) {          // 20261031 ZJH 引用类文本：文本框加「选…」
            // 20260925 ZJH B2（阿丘「变量链接」）：**引用参数给「选…」**——上游节点与它们的输出字段列出来点，
            // 不用再先记住上游叫什么、字段名怎么拼。文本框照旧留着：短的直接敲比开窗快，也能粘贴
            auto* pWrap = new QWidget();
            auto* pLay = new QHBoxLayout(pWrap);    // 20261031 ZJH 横排：文本框在左，按钮在右
            pLay->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 复合件不另留边
            pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
            auto* pLine = new QLineEdit(pWrap);     // 20261031 ZJH 文本框
            pLine->setText(row.varValue.toString());  // 20261031 ZJH 初值
            auto* pBtn = new QPushButton(tr("选…"), pWrap);                     // 20261031 ZJH 「选…」：从上游节点与字段里挑
            pBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);   // 同「选择…」那条注释：别给最小宽
            pBtn->setToolTip(tr("从上游节点与它们的输出里选"));    // 20261031 ZJH 悬停说明按钮的用途
            pLay->addWidget(pLine, 1);                // 20261031 ZJH 文本框吃满
            pLay->addWidget(pBtn, 0);                 // 20261031 ZJH 按钮不拉伸
            const QString strKey = row.strKey;        // 20261031 ZJH 只捕获键的拷贝
            const QString strLabel = row.strLabel;    // 20261031 ZJH 选择器标题用的参数名
            const int nFormat = row.nRefFormat;       // 20261031 ZJH 引用格式，决定选节点还是选字段
            // 20261031 ZJH 文本框编辑完成：直接提交框里的串
            connect(pLine, &QLineEdit::editingFinished, this, [this, pLine, strKey]() {
                commitFromEditor(strKey, pLine->text());   // 手敲/粘贴照旧走同一条提交通路
            });
            // 20261031 ZJH 点「选…」：取流程、按格式列候选，弹选择器
            connect(pBtn, &QPushButton::clicked, this, [this, pLine, strKey, strLabel, nFormat]() {
                // 流程：宿主给的（编辑器给草稿，刚连的线也算），没给就用方案现行的
                vision::Flow flow;
                if (m_fnFlow) {  // 20261031 ZJH 宿主给了流程来源
                    flow = m_fnFlow();  // 20261031 ZJH 用宿主给的流程，编辑器给的是草稿
                } else if (const vision::StationDef* pDef = m_solution.station(m_model.station())) {  // 20261031 ZJH 没给：用方案里这个工位现行的流程
                    flow = pDef->flow;  // 20261031 ZJH 现行流程
                }
                const QString strNode = m_model.node();  // 20261031 ZJH 本节点名
                const auto fmt = static_cast<vision::NodeRefFormat>(nFormat);  // 20261031 ZJH 引用格式
                const bool bFields = (fmt == vision::NodeRefFormat::FieldRef || fmt == vision::NodeRefFormat::Template);  // 20261031 ZJH 要选字段的格式：「名.字段」或发送模板
                // 判定规则比的是数：只列数值输出；发送模板什么都能拼
                // 20260927 ZJH ④：条件源也是「名.字段」格式，但要的是标量（真假 / 数 / 文字——模板名是文字），不按数值滤、只去掉图像
                // 20260928 ZJH ⑤a：候选按「这个参数要什么」收（refNeedOf / fieldFits，与引用体检同一判据）——模板不再列多值与图，
                // 判定只列数值标量，条件源列数值 / 文字（含列表）但不列检查项这类结构；选得到的不会被体检判错
                const vision::FlowNode* pSelf = flow.node(strNode);
                const vision::RefNeed need = pSelf ? vision::refNeedOf(pSelf->strType, strKey, pSelf->params, &m_registry) : vision::RefNeed::Scalar;  // 20261031 ZJH 这个参数要什么类型的值，找不到本节点按标量算
                const QVector<FieldCand> vecFields = bFields ? fieldCandidates(flow, m_registry, strNode, need) : QVector<FieldCand>();                // 20261031 ZJH 要选字段时现算候选，否则不列字段
                // 20260928 ZJH ⑤a P4：判定左字段还是「只收单值」时，上游的多值字段不在候选里——底部说一句怎么用它们
                QString strFoot;
                if (pSelf && pSelf->strType == QLatin1String("Judge") && need == vision::RefNeed::Numeric && strKey.endsWith(QLatin1String("Left"))) {  // 20261031 ZJH 判定左字段且只收数值：给多值字段的用法提示
                    strFoot = multiValueHint(fieldCandidates(flow, m_registry, strNode, vision::RefNeed::NumericOrList));  // 20261031 ZJH 底部提示：上游多值字段怎么用
                }
                QString strNew;  // 20261031 ZJH 选择器给回的新串
                // 20261031 ZJH 弹节点或字段选择器，取消就不改
                if (!pickNodeRef(this, strLabel, nFormat, upstreamNodes(flow, strNode), vecFields, m_fnFieldValue,
                                 pLine->text(), &strNew, strFoot)) return;   // 取消
                pLine->setText(strNew);  // 20261031 ZJH 新串写回文本框
                commitFromEditor(strKey, strNew);  // 20261031 ZJH 提交新串
            });
            return pWrap;                // 20261031 ZJH 交回复合件
        } else {  // 20261031 ZJH 普通文本：单个文本框
            auto* pWidget = new QLineEdit();  // 20261031 ZJH 文本框
            pWidget->setText(row.varValue.toString());  // 20261031 ZJH 初值
            const QString strKey = row.strKey;          // 20261031 ZJH 只捕获键的拷贝
            // 20260904 ZJH editingFinished：失焦或回车触发；不用 textChanged——那个逐字符触发，会把每一次按键都当成一次提交
            connect(pWidget, &QLineEdit::editingFinished, this, [this, pWidget, strKey]() {
                commitFromEditor(strKey, pWidget->text());  // 20261031 ZJH 提交框里的文字
            });
            return pWidget;  // 20261031 ZJH 交回文本框
        }
    // 20260918 ZJH P2（用户 09-18 对照 XXVision）：路径参数 = 文本框 + 「浏览…」。
    // 为什么还留着文本框而不是只给一个按钮：路径里常带 ${HALCONEXAMPLES} 这种变量，或者要从别处粘一段进来，
    // 纯按钮反而堵死了这两条路。文件框选完把**绝对路径**写回去（用户选的就是那个文件），
    // 相对路径的解释权仍在算子侧（abi::resolveRecipePath），这里不替它做决定
    case abi::ParamType::File:
    case abi::ParamType::Folder: {  // 20261031 ZJH 目录：同一个编辑器
        auto* pWrap = new QWidget();            // 20261031 ZJH 复合件外框
        auto* pLay = new QHBoxLayout(pWrap);    // 20261031 ZJH 横排：文本框在左，按钮在右
        pLay->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 复合件不另留边
        pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
        auto* pLine = new QLineEdit(pWrap);     // 20261031 ZJH 路径文本框
        pLine->setText(row.varValue.toString());  // 20261031 ZJH 初值
        auto* pBtn = new QPushButton(tr("浏览…"), pWrap);  // 20261031 ZJH 「浏览…」：开文件或目录框
        // 20260918 ZJH 按钮不抢横向空间：路径本身才是要看清的那一半
        pBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        pLay->addWidget(pLine, 1);                       // 20261031 ZJH 文本框吃满
        pLay->addWidget(pBtn, 0);                        // 20261031 ZJH 按钮不拉伸
        const QString strKey = row.strKey;               // 20261031 ZJH 只捕获键的拷贝
        const bool bFolder = (row.type == abi::ParamType::Folder);  // 20261031 ZJH 是选目录还是选文件
        const QString strFilter = row.strFileFilter.isEmpty() ? tr("所有文件 (*)") : row.strFileFilter;  // 20261031 ZJH 文件过滤器，规格没写就列所有文件
        const QString strLabel = row.strLabel;         // 20261031 ZJH 对话框标题用的参数名
        // 20261031 ZJH 文本框编辑完成：直接提交框里的串
        connect(pLine, &QLineEdit::editingFinished, this, [this, pLine, strKey]() {
            commitFromEditor(strKey, pLine->text());   // 手敲/粘贴照旧走同一条提交通路
        });
        // 20261031 ZJH 点「浏览…」：从当前值所在目录起开框，选中就写回并提交
        connect(pBtn, &QPushButton::clicked, this, [this, pLine, strKey, bFolder, strFilter, strLabel]() {
            // 20260918 ZJH 起始目录：当前值展开 ${VAR} 后的所在目录，没有就退到 recipes（与图像源「浏览…」的既有口径一致）
            QString strStart = foundation::Paths::recipes();
            const QString strCur = abi::expandEnv(pLine->text());  // 20261031 ZJH 当前值展开环境变量后的路径
            if (!strCur.isEmpty()) {  // 20261031 ZJH 当前有值：试着从它所在的目录开始
                const QFileInfo fi(strCur);                        // 20261031 ZJH 当前路径的文件信息
                if (fi.exists()) strStart = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();  // 20261031 ZJH 存在：目录就用它，文件用它所在目录
                else if (QFileInfo(fi.absolutePath()).exists()) strStart = fi.absolutePath();        // 20261031 ZJH 不存在但上级目录在：用上级目录
            }
            // 20261031 ZJH 按类型开目录框或文件框
            const QString strPicked = bFolder
                ? QFileDialog::getExistingDirectory(this, tr("选择%1").arg(strLabel), strStart)
                : QFileDialog::getOpenFileName(this, tr("选择%1").arg(strLabel), strStart, strFilter);
            if (strPicked.isEmpty()) return;   // 用户取消：什么都不改
            pLine->setText(strPicked);         // 20261031 ZJH 选中的写回文本框
            commitFromEditor(strKey, strPicked);  // 20261031 ZJH 提交选中的路径
        });
        return pWrap;  // 20261031 ZJH 交回复合件
    }
    case abi::ParamType::Enum: {  // 20261031 ZJH 枚举：下拉框
        auto* pWidget = new QComboBox();  // 20261031 ZJH 下拉框
        // 20260904 ZJH lstEnumText/lstEnumValue 按下标一一对应（ParamSpec 的约定）：显示文字给人看，userData 是真正要提交的值；
        // 两张表长度理论上相等，取较短者兜底，避免规格写漏一半时越界
        const int nCount = static_cast<int>(std::min(row.lstEnumText.size(), row.lstEnumValue.size()));
        for (int i = 0; i < nCount; ++i) pWidget->addItem(row.lstEnumText[i], row.lstEnumValue[i]);  // 20261031 ZJH 逐项加入：显示文字配上真正要提交的值
        const int nIndex = pWidget->findData(row.varValue);   // 20260904 ZJH QVariant 比较用 findData，不用字符串比大小
        // 20260904 ZJH 防御性编程自查发现：addItem 从空到非空那一下会把 currentIndex 自动跳到 0（Qt 的默认行为），
        // 如果这里当 nIndex<0（当前值不在枚举表里，比如规格升级、方案文件被手改坏）时什么都不做，编辑器会停在
        // "看起来选中了第 0 项"的假象上——用户会以为当前值就是第 0 项，但方案里真正存的其实是别的值。
        // setCurrentIndex(-1) 是 QComboBox 的合法输入，效果是清空选中显示（不可编辑的 QComboBox 会显示空白），
        // 用"看得出不对劲的空白"替换"看不出是假的第 0 项"，不强行选一个假值
        pWidget->setCurrentIndex(nIndex);
        const QString strKey = row.strKey;  // 20261031 ZJH 只捕获键的拷贝
        // 20260927 ZJH ②：引用类下拉（输入图键）没焦点时不吃滚轮，见 WheelGuard
        if (strKey == QLatin1String("imageFrom") || strKey == QLatin1String("imageFromB")) {
            pWidget->setFocusPolicy(Qt::StrongFocus);  // 20261031 ZJH 拿到焦点才响应滚轮
            pWidget->installEventFilter(new WheelGuard(pWidget));  // 20261031 ZJH 装滚轮守卫，没焦点时吞掉滚轮
        }
        // 20261031 ZJH 选中项变了：提交这一项的值
        connect(pWidget, &QComboBox::currentIndexChanged, this, [this, pWidget, strKey](int) {
            // 20260904 ZJH currentIndexChanged(int)：用户选中新项时触发（代码调用 setCurrentIndex 也会触发，
            // 所以上面设初值必须在这个 connect 之前，否则这里会把初值当成一次"用户提交"打进去）
            commitFromEditor(strKey, pWidget->currentData());
        });
        return pWidget;  // 20261031 ZJH 交回下拉框
    }
    case abi::ParamType::Button: {  // 20261031 ZJH 按钮：如训练
        auto* pWidget = new QPushButton(row.strLabel);  // 20261031 ZJH 按钮，字就是参数名
        const QString strKey = row.strKey;              // 20261031 ZJH 只捕获键的拷贝
        // 20260904 ZJH clicked：点击触发，不带数据。Button 类型参数（比如形状匹配的"训练"）本身不提交任何值，
        // 点击语义完全由外层按键名解释，这里只负责转发
        connect(pWidget, &QPushButton::clicked, this, [this, strKey]() {
            emit buttonPressed(strKey);  // 20261031 ZJH 通知外层哪个键的按钮被按下
        });
        return pWidget;                  // 20261031 ZJH 交回按钮
    }
    case abi::ParamType::Roi: {          // 20261031 ZJH 区域：摘要加「在图上编辑」
        auto* pWidget = new QWidget();   // 20261031 ZJH 复合件外框
        auto* pRowLayout = new QHBoxLayout(pWidget);  // 20261031 ZJH 横排：摘要在左，按钮在右
        pRowLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 复合件不另留边
        auto* pSummary = new QLabel(roiSummaryText(row.strRoiShape, row.varValue.toMap()), pWidget);  // 20261031 ZJH 摘要标签：按形状写区域的当前值
        auto* pBtnEdit = new QPushButton(tr("在图上编辑"), pWidget);  // 20261031 ZJH 「在图上编辑」按钮
        pRowLayout->addWidget(pSummary, 1);                      // 20261031 ZJH 摘要吃满
        pRowLayout->addWidget(pBtnEdit, 0);                      // 20261031 ZJH 按钮不拉伸
        const QString strKey = row.strKey;                       // 20261031 ZJH 只捕获键的拷贝
        const QString strShape = row.strRoiShape;                // 20261031 ZJH 只捕获形状的拷贝
        // 20260904 ZJH 「在图上编辑」本身不产生任何提交：只是把当前值连同形状请求给外层，它转给 HalconView
        // 挂 drawing object 编辑；用户拖完手柄确定后的结果经本类的 applyRoi 才真正提交（同一条通路）。
        // 取值用 m_model.value(strKey) 现读而不是捕获 row.varValue 的快照，保证点击那一刻拿到的是当前真值
        connect(pBtnEdit, &QPushButton::clicked, this, [this, strKey, strShape]() {
            emit roiEditRequested(strKey, strShape, m_model.value(strKey).toMap());  // 20261031 ZJH 请外层在图上编辑，带键、形状与此刻的区域值
        });
        return pWidget;  // 20261031 ZJH 交回复合件
    }
    }
    return nullptr;   // 20260904 ZJH switch 已覆盖 ParamType 的全部枚举值，这行只是让函数在所有路径上都有明确返回值，理论不会走到
}

// 20261031 ZJH 把编辑器交上来的值提交进方案，前面依次过只读、值没变、提交闸、引用闸
void PropertyPanel::commitFromEditor(const QString& strKey, const QVariant& value) {
    // 20260907 ZJH 只读短路：整个类只有这一处真正改方案，堵在这个唯一入口上最省心——不管是哪个编辑器的信号
    // 触发的、还是外层直接调 applyRoi，只读模式下一律不生效、不发 paramCommitted。只读模式其实没有编辑器会
    // 调到这里（makeEditor 根本没被调用），这一行是防外部直接调 applyRoi 的最后一道闸
    if (m_bReadOnly) return;
    // 20260904 ZJH 终审 I5：值真的变了才往下走。行的类型与当前值在提交前就要取（提交成功后 m_model 里的
    // 值会被换成方案里落下的那个，比不出"用户这次改没改"）；找不到这一行时不拦——宁可多提交一次，
    // 也不因为一次查找失败把用户真的编辑吞掉
    const QVector<PropertyRow> vecBefore = m_model.rows();
    if (const PropertyRow* pRowBefore = findRow(vecBefore, strKey)) {  // 20261031 ZJH 取得到这一行提交前的样子
        // 20260904 ZJH 纯焦点穿越（Tab 走过一遍面板、鼠标点到别的编辑器）：不提交、不置脏、不刷提示条，
        // 也不发 paramCommitted——状态栏的 ● 必须只在真有改动时才亮，它是关窗自动存的唯一门禁。
        // 比较规则本身在 PropertyModel.h/.cpp（纯逻辑，被 TestPropertyModel 的用例钉住）
        if (sameAsRowValue(*pRowBefore, value)) return;
    }
    // 20261007 ZJH P2-5a 提交闸：宿主说这样改不合法（BV 模板的跨键规则等）就不写——编辑器退回旧值、提示条点名原因。
    // 排在引用闸之前：不合法的值连「仍然写入」都不该给
    if (m_fnCommitGuard) {                                                                          // 20261007 ZJH 宿主注入了闸
        const QString strWhy = m_fnCommitGuard(m_model.station(), m_model.node(), strKey, value);   // 20261007 ZJH 宿主的结论
        if (!strWhy.isEmpty()) {                                                                    // 20261007 ZJH 不合法：不写
            if (QWidget* pEditor = m_mapEditors.value(strKey, nullptr)) {   // 20261007 ZJH 编辑器退回方案里的值
                if (const PropertyRow* pRow = findRow(vecBefore, strKey)) writeBack(pEditor, *pRow, m_model.value(strKey));  // 20261007 ZJH 退回方案里的值
            }
            m_pForceWrite->hide();                                       // 20261007 ZJH 不给「仍然写入」
            m_pendingForce = PendingForce();                                                        // 20261007 ZJH 作废被引用闸拦下的那次
            m_hintKind = HintKind::Rejected;                             // 20261007 ZJH 红字
            m_pHint->setMessage(InlineBanner::Level::Error, tr("没有写入：%1").arg(strWhy));        // 20261007 ZJH 说原因（20261028 ZJH P3-e：出错级横幅）
            applyHintColor();                                                                       // 20261007 ZJH 上色
            emit hintShown(m_pHint->text(), true, false);                                           // 20261021 ZJH Q17 评审 B-F8：宿主转到顶栏
            return;                                                      // 20261007 ZJH 方案一个字不动
        }
    }
    // 20260927 ZJH ②：引用闸。面板提交**直接热更新到在跑的产线**（不经「应用」），是引用写入的主路径——
    // 这一下若新引入了引用错误（原有的不算），先不写：编辑器回到旧值，提示条说原因，摆一颗「仍然写入」。
    // **不弹模态框**：这里常在失焦 / 切窗触发的嵌套事件循环里（PropertyModel::commit 与节点设置窗口都为此不弹框）
    if (!m_bBypassRefGate && PermGuard::instance().can(Capability::EditParams)) {
        const QStringList lstNewErrors = newRefErrorsFor(strKey, value);  // 20261031 ZJH 这次提交新引入的引用错误
        if (!lstNewErrors.isEmpty()) {  // 20261031 ZJH 有新错误：不写
            if (QWidget* pEditor = m_mapEditors.value(strKey, nullptr)) {  // 20261031 ZJH 找得到这个键的编辑器
                if (const PropertyRow* pRow = findRow(vecBefore, strKey)) writeBack(pEditor, *pRow, m_model.value(strKey));  // 20261031 ZJH 编辑器退回方案里的值
            }
            // 20260927 ZJH ② 复查 R2（K12）：连同此刻面板上这个键的值一起记——外部（节点设置窗口 / 运行画面 / 粘贴参数）
            // 改了它之后，这次被拦下的旧值再点「仍然写入」就会盖掉别人刚写好的新值
            m_pendingForce = PendingForce{m_model.station(), m_model.node(), strKey, value, m_model.value(strKey)};
            m_hintKind = HintKind::Rejected;  // 20261031 ZJH 红字档
            m_pHint->setMessage(InlineBanner::Level::Error, tr("没有写入——这样填会让运行中的方案读不到：\n%1\n确认无误可点「仍然写入」").arg(cappedIssueLines(lstNewErrors)));   // 20261028 ZJH P3-e：出错级横幅
            applyHintColor();                 // 20261031 ZJH 按档位上色
            m_pForceWrite->show();            // 20261031 ZJH 摆出「仍然写入」
            emit hintShown(m_pHint->text(), true, true);   // 20261021 ZJH Q17 评审 B-F8：宿主转到顶栏、挂「仍然写入」
            return;  // 20261031 ZJH 方案一个字不动
        }
    }
    QString strErr;  // 20261031 ZJH 提交失败的原因
    QStringList lstFixes;  // 20261031 ZJH 提交时做的修正（钳位等）
    // 20260904 ZJH 提交的唯一通路：PropertyModel::commit 内部转 Solution::setParam，校验/钳制/置脏/回调工位全在
    // 那一层；成功时 commit 已经把方案里落下的值同步回 m_model，下面统一用 m_model.value(strKey) 取"这一刻应该
    // 显示的值"——失败分支这一读法本身就等于"提交前的旧值"（commit 失败时模型不动，见 PropertyModel.cpp 注释）
    const bool bCommitted = m_model.commit(m_solution, m_registry, strKey, value, &strErr, &lstFixes);
    showCorrections(bCommitted ? lstFixes : QStringList{}, bCommitted ? QString{} : strErr);  // 20261031 ZJH 成功显示修正项，失败显示原因

    // 20260904 ZJH 回写编辑器：无论成功失败，编辑器上此刻显示的都可能不是 m_model 里的真值（成功时用户敲的原始
    // 值可能被钳制/修正过；失败时编辑器还停在被拒绝的那个值），统一在这里校平。writeBack 内部全程 QSignalBlocker——
    // 这是防「提交 → 回写 → 触发编辑器信号 → 又提交」死循环的关键一步，写显示值这个动作不能被误当成一次新编辑
    QWidget* pEditor = m_mapEditors.value(strKey, nullptr);
    const QVector<PropertyRow> vecRows = m_model.rows();  // 20261031 ZJH 提交后的行集合
    const PropertyRow* pRow = findRow(vecRows, strKey);   // 20261031 ZJH 这个键对应的行
    if (pEditor && pRow) writeBack(pEditor, *pRow, m_model.value(strKey));  // 20261031 ZJH 编辑器与行都在才回写

    if (!bCommitted) return;   // 20260904 ZJH 拒绝：方案和模型都没变，没有下游要通知，到此为止
    refreshRefNote();   // 20260927 ZJH ②：提交后本节点的引用问题可能变了
    emit paramCommitted(strKey);  // 20261031 ZJH 通知外层这个键提交成功
    // 20260904 ZJH 依赖键变化可能让别的行的可见性跟着变（isVisible 靠依赖键的当前值判断 lstShowWhen）：只要有别的
    // 行 strDependKey 指向这个刚提交的键，就整树重建——新可见的行带着当前值出现，刚变不可见的行消失
    bool bHasDependents = false;
    for (const PropertyRow& row : vecRows) {  // 20261031 ZJH 逐行找依赖这个键的
        if (row.strDependKey == strKey) { bHasDependents = true; break; }  // 20261031 ZJH 找到一个就够了
    }
    if (bHasDependents) rebuild();            // 20261031 ZJH 有依赖行：整树重建
}

// 20261031 ZJH 设不显示的档，变了才重建
void PropertyPanel::setHiddenTiers(const QSet<abi::ParamTier>& setTiers) {
    if (m_setHiddenTiers == setTiers) return;  // 20261031 ZJH 没变：不重建
    m_setHiddenTiers = setTiers;               // 20261031 ZJH 记下要藏的档
    rebuild();  // 20261031 ZJH 按新设置重建
}

// 20261031 ZJH 这次提交会不会新引入引用错误，返回给人看的若干句，空 = 放行
QStringList PropertyPanel::newRefErrorsFor(const QString& strKey, const QVariant& value) const {
    const vision::StationDef* pDef = m_solution.station(m_model.station());  // 20261031 ZJH 当前工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_model.node()) : nullptr;  // 20261031 ZJH 当前节点，工位不在就为空
    if (!pNode) return {};  // 20261031 ZJH 节点不在：放行
    // 提交前的问题当底：只拦**新引入**的错误——原有的只提示，不然逐个修多目标引用时，改好一个就被剩下的拦住
    // 20260927 ZJH ② 复查 C2/C8：差集改用 newRefErrors（之前只是提示的、现在成了错误，算新引入），与应用前确认同一口径
    // 20260927 ZJH ② 复查 R2（K1）：比**整份流程**，不再只看被编辑的键——清空规则 1 的最后一侧时，新错误（EmptyRuleRef）挂在
    // 读它的 rule2Left 上，别的判定读它时挂在别的节点上，按键过滤两头都丢，闸放行直接热更新进产线。
    // 唯一例外是「只填一侧」只认挂在被编辑键上的——判据收进 vision::newRefErrorsForEdit，测试与这里共用
    // 20260928 ZJH ⑤a（内核 / 产品评审）：**不再只拦引用槽的键**。原先非引用键直接放行，而位置修正换到「点 + 角度」、
    // 像素转物理换模式会让角度字段 / 取值字段开始被读（字段名参数本身也不是引用槽）——新错误不经确认就热更新进产线。
    // 每次提交多两遍体检（毫秒级）
    const QVector<vision::RefIssue> vecNew = vision::newRefErrorsForEdit(pDef->flow, m_model.node(), strKey, value, m_registry);
    if (vecNew.isEmpty()) return {};       // 20261031 ZJH 没有新错误：放行
    vision::Flow flowAfter = pDef->flow;   // 描述文案要按改后的流程取参数名
    flowAfter.node(m_model.node())->params.set(strKey, value);  // 20261031 ZJH 改后流程里写上这一次的值
    QStringList lst;                       // 20261031 ZJH 给人看的若干句
    // 20261031 ZJH 逐条新错误转成一句
    for (const vision::RefIssue& i : vecNew) {
        // 本节点键上的照旧只说原因；落在别的键 / 别的节点上的带上持有者与参数名，不然看不出说的是哪一处
        QString strLine = (i.strNode == m_model.node() && i.strKey == strKey) ? i.strText : vision::describeRefIssue(i, flowAfter, m_registry);
        // 名字在编辑器草稿里有、方案里没有：画布的改动没能写进方案（20261004 起改了就生效，只剩校验不过 / 身份不够这一种）
        if (i.code == vision::RefIssueCode::NodeMissing && m_fnDraftHasName && m_fnDraftHasName(m_model.station(), i.strTargetNode))
            strLine += tr("（编辑器里有这个名字，但还没写进方案——看编辑区顶栏的原因，或填运行中的名字）");
        lst << strLine;  // 20261031 ZJH 收进结果
    }
    return lst;          // 20261031 ZJH 交回给人看的句子
}

// 20261031 ZJH 重算本节点在运行中的方案里的引用问题，写到常驻那一行
void PropertyPanel::refreshRefNote() {
    m_bRefNoteError = false;  // 20261031 ZJH 先当作没有错误
    const vision::StationDef* pDef = m_solution.station(m_model.station());  // 20261031 ZJH 当前工位
    // 20261031 ZJH 没有节点或节点不在方案里：清空常驻行并返回
    if (m_model.node().isEmpty() || !pDef || !pDef->flow.node(m_model.node())) { m_pRefNote->setMessage(InlineBanner::Level::Warn, QString()); applyHintColor(); return; }   // 20261028 ZJH P3-e：空字 = 藏起
    QStringList lst;          // 20261031 ZJH 每条问题一句
    // 20261031 ZJH 逐条本节点的引用问题
    for (const vision::RefIssue& i : vision::checkNodeRefs(pDef->flow, m_registry, m_model.node())) {
        m_bRefNoteError = m_bRefNoteError || i.level == vision::RefIssueLevel::Error;  // 20261031 ZJH 有一条是错误级就记下
        QString strLine = vision::describeRefIssue(i, pDef->flow, m_registry);         // 20261031 ZJH 问题转成给人看的一句
        if (i.code == vision::RefIssueCode::NodeMissing && m_fnDraftHasName && m_fnDraftHasName(m_model.station(), i.strTargetNode))  // 20261031 ZJH 名字在草稿里有、方案里没有：补一句说明
            strLine += tr("（编辑器里有这个名字，但还没写进方案）");
        lst << strLine;  // 20261031 ZJH 收进结果
    }
    // 标明是「运行中的方案」：面板改的就是它；画布角标看的是编辑器草稿，两者在应用前可能不同
    // 20261028 ZJH P3-e：有错误出错级、只有提醒警示级（applyHintColor 里按 m_bRefNoteError 再定一次，这里先给对）
    m_pRefNote->setMessage(m_bRefNoteError ? InlineBanner::Level::Error : InlineBanner::Level::Warn,
                           lst.isEmpty() ? QString() : tr("引用问题（运行中的方案）：\n%1").arg(cappedIssueLines(lst)));
    applyHintColor();  // 20261031 ZJH 按档位重新上色
}

// 20261031 ZJH 按提交结果写提示条：拒绝、修正或清空
void PropertyPanel::showCorrections(const QStringList& lstFixes, const QString& strErr) {
    m_pForceWrite->hide();            // 20260927 ZJH ②：任何一次真正的提交结果出来，先前被拦下的那次就作废
    m_pendingForce = PendingForce();  // 20261031 ZJH 清掉挂着的那次提交
    // 20260907 ZJH 红/橙字改从令牌取色（旧版抽屉写死 "red"/"darkorange"）：colorNg 语义就是"不合格/被拒绝"，
    // colorMissing（琥珀色）语义是"缺/需要留意"，拿来表示"值被修正过但仍接受"比另起一个专用令牌更省，且深浅主题都跟着换
    if (!strErr.isEmpty()) {
        // 20260904 ZJH 拒绝：Solution::setParam 给的原因原样显示，红色示警——这种情况编辑器已经回滚，操作员要知道为什么没生效
        m_hintKind = HintKind::Rejected;
        m_pHint->setMessage(InlineBanner::Level::Error, tr("拒绝：%1").arg(strErr));   // 20261028 ZJH P3-e：出错级横幅
        emit hintShown(m_pHint->text(), true, false);   // 20261021 ZJH Q17 评审 B-F8
    } else if (!lstFixes.isEmpty()) {                   // 20261031 ZJH 值被接受但改过
        // 20260904 ZJH 修正：值被接受但改过（越界钳制、偶数拨成奇数等），醒目色提示但不是错误
        m_hintKind = HintKind::Fixed;
        m_pHint->setMessage(InlineBanner::Level::Warn, tr("已修正：%1").arg(lstFixes.join(tr("；"))));   // 20261028 ZJH P3-e：警示级横幅
        emit hintShown(m_pHint->text(), false, false);   // 20261021 ZJH Q17 评审 B-F8
    } else {  // 20261031 ZJH 原样接受
        // 20260904 ZJH 没有修正也没有错误：原样接受，提示条清空，不留旧内容误导下一次操作
        m_hintKind = HintKind::None;
        m_pHint->setMessage(InlineBanner::Level::Info, QString());   // 20261028 ZJH P3-e：空字 = 藏起（原 clear）
    }
    // 20260914 ZJH M0（U-09）：上色从这里抽走，改由 applyHintColor() 按 m_hintKind 统一决定——切主题时
    // 那一条信号槽要重跑的正是"上色"这一半，而"写什么字"那一半不能重跑（原文本早已交出去、这里也拿不回来）
    applyHintColor();
}

// 20261031 ZJH 提示条与常驻引用问题行按当前档位重新定级，切主题时也调
void PropertyPanel::applyHintColor() {
    // 20260914 ZJH M0（缺口存档 U-09）：提示条按当前档位重新从令牌取色。每次都重新读 tokens()，
    // 不缓存颜色值——颜色是令牌的函数，缓存下来就会与令牌脱钩（这条缺口原本就是这么来的）
    // 20261028 ZJH P3-e（设计 §5）：提示条与引用问题行换成行内横幅后，颜色归全局样式表（按横幅的 level 属性取令牌，切主题自动跟），
    // 这里不再拼行内样式表，只按档位定横幅级别：拒绝 = 出错、修正 = 警示、都没有 = 藏起
    switch (m_hintKind) {
    case HintKind::Rejected:  // 20261031 ZJH 拒绝档
        // colorNg 语义就是"不合格/被拒绝"
        m_pHint->setMessage(InlineBanner::Level::Error, m_pHint->text());   // 20261028 ZJH 出错级（字不动）
        break;
    case HintKind::Fixed:  // 20261031 ZJH 修正档
        // colorMissing（琥珀色）语义是"缺/需要留意"，拿来表示"值被修正过但仍接受"比另起一个专用令牌更省
        m_pHint->setMessage(InlineBanner::Level::Warn, m_pHint->text());    // 20261028 ZJH 警示级（字不动）
        break;
    case HintKind::None:  // 20261031 ZJH 无提示档
        // 20260914 ZJH 清空那一档把样式表也清掉：留着一条 color 规则会让将来摆进去的普通文字继承上一次的红
        m_pHint->setMessage(InlineBanner::Level::Info, QString());          // 20261028 ZJH 没字：横幅藏起
        break;
    }
    // 20260927 ZJH ②：常驻引用问题行同样从令牌取色（有错误红、只有提醒琥珀）
    // 20261028 ZJH P3-e：同上，按有没有错误定横幅级别（字不动）
    if (m_pRefNote) m_pRefNote->setMessage(m_bRefNoteError ? InlineBanner::Level::Error : InlineBanner::Level::Warn, m_pRefNote->text());
}

}
