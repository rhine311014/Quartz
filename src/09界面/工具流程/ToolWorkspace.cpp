// 20261011 ZJH Q2b-T5 工具工作区（见头文件）
#include "ToolWorkspace.h"
#include "EditorKeys.h"     // keys::undo / redo：撤销快捷键
#include "PlcDialogs.h"     // 20261101 ZJH P2：PLC 读 / 写的通道下拉候选与字、分配表的表格编辑
#include "I18n.h"           // trTool / trToolField：插件给的显示串按界面语言
#include "NodeRefs.h"
#include "NodeRefCheck.h"     // 20261021 ZJH Q17 评审 B-F3：refNeedOf
#include "FieldPicker.h"      // 20261021 ZJH Q17 评审 B-F3：upstreamNodes / fieldCandidates
#include "FieldPickerDialog.h"   // 20261021 ZJH Q17 评审 B-F3：pickNodeRef（同属性面板「选…」）
#include "PropertyModel.h"   // 20261021 ZJH Q17：splitMultiKeys（多张输入图的已选 / 没选）
#include "PropertyPanel.h"   // 20261021 ZJH Q17：pickOrderedKeys（有序选择器）       // refsIn：断开菜单列出这个参数读的源
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：能不能开放（exposeTypesFor）
#include "IconNames.h"      // 20261028 ZJH P3-b：图标名（页签、触发页签、小按钮）
#include "Icons.h"          // 20261028 ZJH P3-b：themedIcon / iconImage
#include "Theme.h"          // 主题令牌
#include "ThemedWidgets.h"  // 20261028 ZJH P3-g / i：空状态、区块标题条
#include "UiMetrics.h"      // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "ToolCatalog.h"    // 类型显示名、工具说明
#include "ToolConnect.h"    // 候选（参数侧 / 结果侧 / 触发）
#include "ToolRegistry.h"
#include "WrapLayout.h"     // 20261104 ZJH P2b：卡片行、图下读数的换行排布

#include <QAction>   // 20261015 ZJH Q13c-T3：菜单项灰掉并改字
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QDoubleValidator>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QTabWidget>
#include <QSplitter>
#include <QPlainTextEdit>
#include <QPushButton>   // 20261021 ZJH Q17 评审 B-F18：对话框按钮改中文
#include <QFileInfo>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QDialog>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyle>
#include <QTextDocumentFragment>   // 20261021 ZJH Q17-P4：快速信息转纯文字
#include <QInputDialog>   // 20261021 ZJH Q17 评审 B-F19：路径手输
#include <QKeyEvent>   // 20261021 ZJH Q17 评审：行内输入框的 Esc
#include <QTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>

namespace quartz::ui {

namespace {

constexpr const char* kMimeResult = "application/x-quartz-result";   // 20261011 ZJH 结果页签拖出去的负载：「节点\n字段」
constexpr int kRowGap = 26;                                          // 20261011 ZJH 卡片行与面板之间的空隙（弧线画在这里）
constexpr int kEnumDropMax = 8;   // 20261102 ZJH P4-3：选项不多于这么多的下拉页签摆成下拉按钮（不摆 ‹ ›）
// 20261102 ZJH P4-3：这个下拉页签摆成下拉按钮没有（选项不多于 kEnumDropMax）
bool enumIsDropdown(const WsParamTab& t) { return t.lstEnumValues.size() <= kEnumDropMax; }
constexpr int kTabIconSide = 14;                                     // 20261028 ZJH P3-b：页签里标示图标的边长（逻辑像素，比 16 小一号：页签本体只有一行字高）
constexpr int kNameTagW = 26;                                        // 20261028 ZJH 面板左缘竖排名称签的宽（WsVertLabel）
constexpr int kPanelBorderPx = 2;                                    // 20261028 ZJH 面板边框粗细（样式表 QFrame#wsPanel 的 border:2px）

// 20261028 ZJH P3-gi 评审 6：前序 / 后续卡片行的左缩进——让开面板左缘的名称签、与参数页签列左缘对齐。
// 原来写死 36（按旧缝 6 估的，与参数列差 2 px）；缝改 8 后差到 4 px，改成按几何算：面板边框 + 面板左边距 + 签宽 + 签与参数列的缝
// 返回: 卡片行左边距（逻辑像素）
int cardRowIndent() {
    return kPanelBorderPx + uiTokens().nSpace1 + kNameTagW + uiTokens().nSpace2;   // 20261028 ZJH 2 + 4 + 26 + 8 = 40（与 pGrid 的左边距、横向缝同一套令牌）
}

// 20261028 ZJH P3-b 视觉体系：按标签上记的图标名与语气重画位图（当前主题色、标签所在屏的缩放比）
void repaintWsLabelIcon(QLabel* pLabel) {
    const QString strIcon = pLabel->property("wsIcon").toString();                        // 20261028 ZJH 图标名
    const auto tone = static_cast<IconTone>(pLabel->property("wsIconTone").toInt());       // 20261028 ZJH 语气
    const QImage img = iconImage(strIcon, iconToneColor(Theme::instance().tokens(), tone), kTabIconSide, pLabel->devicePixelRatioF());   // 20261028 ZJH 着色位图
    pLabel->setPixmap(QPixmap::fromImage(img));                                          // 20261028 ZJH fromImage 保留缩放比
}

// 20261028 ZJH P3-b：换一个标签的图标（记在动态属性上，切主题时按它重画）
void setWsLabelIcon(QLabel* pLabel, const char* szIcon, IconTone tone) {
    pLabel->setProperty("wsIcon", QString::fromLatin1(szIcon));   // 20261028 ZJH 记下图标名
    pLabel->setProperty("wsIconTone", static_cast<int>(tone));   // 20261028 ZJH 记下语气
    repaintWsLabelIcon(pLabel);                                   // 20261028 ZJH 当场画
}

// 20261028 ZJH P3-b：一枚只做标示的图标标签——页签本体与触发页签里原来的 ◆ 🖼 ↳ ⚡ ✓ 等字（字形随字体走样、150% 屏发糊、切主题不变色）
// 参数: szIcon - IconNames.h 里的图标名；tone - 语气色；pParent - 父控件。返回: 新标签（切主题时自己重画）
QLabel* wsIconLabel(const char* szIcon, IconTone tone, QWidget* pParent) {
    auto* pLabel = new QLabel(pParent);                 // 20261028 ZJH 只放位图
    pLabel->setFixedSize(kTabIconSide, kTabIconSide);   // 20261028 ZJH 固定方块：不随字体撑大
    setWsLabelIcon(pLabel, szIcon, tone);               // 20261028 ZJH 第一次画
    QObject::connect(&Theme::instance(), &Theme::changed, pLabel, [pLabel] { repaintWsLabelIcon(pLabel); });   // 20261028 ZJH 切主题按新令牌重画（标签销毁自动断开）
    return pLabel;                                      // 20261028 ZJH 交给调用方摆进布局
}

// 20261011 ZJH 竖排名称签：文字转 90° 画（蓝底白字）
// 20261021 ZJH Q17 评审 A-6 / B-F13：行内输入框——Esc 交给宿主关掉（不提交）。QLineEdit 自己不管 Esc，按了之后一失焦照样提交
class WsInlineEdit : public QLineEdit {
public:
    using QLineEdit::QLineEdit;       // 20261031 ZJH 沿用基类的构造函数
    std::function<void()> fnEscape;   // 20261021 ZJH 宿主给：关掉、不提交

protected:
    // 20261031 ZJH 拦下 Esc 交给宿主，其余按键照常处理
    void keyPressEvent(QKeyEvent* pEvent) override {
        if (pEvent->key() == Qt::Key_Escape && fnEscape) {   // 20261021 ZJH Esc：放弃这次输入
            fnEscape();  // 20261031 ZJH 交宿主关掉输入框，不提交
            return;      // 20261031 ZJH 不再交给基类
        }
        QLineEdit::keyPressEvent(pEvent);  // 20261031 ZJH 其余按键照常处理
    }
};

// 20261031 ZJH 面板左缘的竖排名称签：主色圆角底，文字转九十度画
class WsVertLabel : public QWidget {
public:
    explicit WsVertLabel(QWidget* pParent) : QWidget(pParent) { setFixedWidth(kNameTagW); }   // 20261028 ZJH 签宽取常量（卡片行缩进按它算）
    // 20261031 ZJH 换文字：悬停也显示全文，并重画
    void setText(const QString& str) {
        m_str = str;  // 20261031 ZJH 记下文字
        setToolTip(str);  // 20261031 ZJH 签窄放不下全文，悬停看全文
        update();         // 20261031 ZJH 排一次重画
    }
    QString text() const { return m_str; }  // 20261031 ZJH 此刻的文字

protected:
    // 20261031 ZJH 画圆角底，再把坐标转九十度画文字
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);  // 20261031 ZJH 在签上画
        p.setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 抗锯齿
        const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
        QPainterPath path;  // 20261031 ZJH 圆角底的路径
        path.addRoundedRect(QRectF(rect()).adjusted(1, 4, -1, -4), t.nRadiusSm, t.nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 4）
        p.fillPath(path, t.colorPrimary);                   // 20261031 ZJH 用主色填底
        p.setPen(t.colorOnAccent);  // 20261031 ZJH 文字用主色上的反白字色
        p.translate(width() / 2.0, height() / 2.0);         // 20261031 ZJH 原点挪到签中心
        p.rotate(90.0);             // 20261031 ZJH 顺时针转九十度，文字竖着排
        const QFontMetrics fm(font());                      // 20261031 ZJH 按本控件字体量文字
        // 20261031 ZJH 文字过长右侧省略，可用长度为签高减去上下留白，至少 10
        const QString str = fm.elidedText(m_str, Qt::ElideRight, std::max(10, height() - 16));
        // 20261031 ZJH 以中心为原点居中画文字
        p.drawText(QRect(-(height() - 16) / 2, -fm.height() / 2, height() - 16, fm.height()), Qt::AlignCenter, str);
    }

private:
    QString m_str;   // 20261011 ZJH 文字
};

// 20261011 ZJH 结果页签的身体：按住拖出去 = 带着「节点.字段」去放置区
class WsDragFrame : public QFrame {
public:
    // 20261031 ZJH 记下这个结果页签属于哪个工具与字段，拖出去时带上
    WsDragFrame(const QString& strNode, const QString& strField, QWidget* pParent) : QFrame(pParent), m_strNode(strNode), m_strField(strField) {}

protected:
    // 20261031 ZJH 左键按下时记下按下点，拖动距离从这里量
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton) m_ptPress = pEvent->position().toPoint();  // 20261031 ZJH 只记左键
        QFrame::mousePressEvent(pEvent);  // 20261031 ZJH 交基类照常处理
    }
    // 20261031 ZJH 左键按住移动够远就开始拖，负载是工具名换行字段名
    void mouseMoveEvent(QMouseEvent* pEvent) override {
        if (!(pEvent->buttons() & Qt::LeftButton)) return;  // 20261031 ZJH 没按住左键不拖
        // 20261031 ZJH 没超过系统的拖动起始距离不拖
        if ((pEvent->position().toPoint() - m_ptPress).manhattanLength() < QApplication::startDragDistance()) return;
        auto* pMime = new QMimeData();                      // 20261031 ZJH 拖动的负载，交给拖动对象后由它释放
        // 20261031 ZJH 负载格式与放置区约定一致
        pMime->setData(QLatin1String(kMimeResult), (m_strNode + QLatin1Char('\n') + m_strField).toUtf8());
        auto* pDrag = new QDrag(this);                      // 20261031 ZJH 拖动对象
        pDrag->setMimeData(pMime);  // 20261031 ZJH 挂上负载
        pDrag->exec(Qt::LinkAction);                        // 20261031 ZJH 开始拖，阻塞到松手为止
    }

private:
    QString m_strNode, m_strField;   // 20261011 ZJH 负载
    QPoint m_ptPress;                // 20261011 ZJH 按下点
};

// 20261011 ZJH 放置区：接结果页签拖来的负载
class WsDropZone : public QFrame {
public:
    std::function<void(const QString& strNode, const QString& strField, const QPoint& ptGlobal)> fnDropped;   // 20261011 ZJH 放下了
    explicit WsDropZone(QWidget* pParent) : QFrame(pParent) { setAcceptDrops(true); }  // 20261031 ZJH 建好就接受拖放

protected:
    // 20261031 ZJH 拖进来时只认结果页签的负载，并把放置区标成高亮
    void dragEnterEvent(QDragEnterEvent* pEvent) override {
        // 20261031 ZJH 负载格式对得上
        if (pEvent->mimeData()->hasFormat(QLatin1String(kMimeResult))) {
            pEvent->acceptProposedAction();  // 20261031 ZJH 接受这次拖放
            setProperty("hot", true);   // 20261011 ZJH 拖进来：变蓝（样式表按属性）
            style()->unpolish(this);    // 20261031 ZJH 属性变了要重新套样式
            style()->polish(this);      // 20261031 ZJH 重新套样式
        }
    }
    // 20261031 ZJH 拖出去了：去掉高亮
    void dragLeaveEvent(QDragLeaveEvent*) override {
        setProperty("hot", false);  // 20261031 ZJH 去掉高亮属性
        style()->unpolish(this);    // 20261031 ZJH 属性变了要重新套样式
        style()->polish(this);      // 20261031 ZJH 重新套样式
    }
    // 20261031 ZJH 放下：去掉高亮，拆出工具名与字段交给回调
    void dropEvent(QDropEvent* pEvent) override {
        setProperty("hot", false);  // 20261031 ZJH 去掉高亮属性
        style()->unpolish(this);    // 20261031 ZJH 属性变了要重新套样式
        style()->polish(this);      // 20261031 ZJH 重新套样式
        // 20261031 ZJH 按换行拆负载，应为工具名与字段两段
        const QStringList lst = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kMimeResult))).split(QLatin1Char('\n'));
        if (lst.size() != 2 || !fnDropped) return;  // 20261031 ZJH 负载不对或没有回调就不接
        pEvent->acceptProposedAction();             // 20261031 ZJH 接受这次放下
        // 20261031 ZJH 回调带上工具名、字段与放下点的全局坐标
        fnDropped(lst.at(0), lst.at(1), mapToGlobal(pEvent->position().toPoint()));
    }
};

// 20261011 ZJH 数值页签的值：双击 = 请工作区就地开输入框（不弹窗）
class WsValueLabel : public QLabel {
public:
    std::function<void()> fnEdit;   // 20261011 ZJH 双击
    using QLabel::QLabel;           // 20261031 ZJH 沿用基类的构造函数

protected:
    // 20261031 ZJH 双击时交给宿主开输入框
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnEdit) fnEdit();  // 20261031 ZJH 有回调才调
    }
};

// 20261011 ZJH 卡片：双击切到那个工具
class WsCardFrame : public QFrame {
public:
    std::function<void()> fnActivated;   // 20261011 ZJH 双击
    using QFrame::QFrame;                // 20261031 ZJH 沿用基类的构造函数

protected:
    // 20261031 ZJH 双击时交给宿主切工具
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnActivated) fnActivated();  // 20261031 ZJH 有回调才调
    }
};

// 20261104 ZJH P2b：标题条上那一句的外壳——左键 / 右键按下都交给宿主弹「改连接」菜单（里面的各段标签不吃鼠标，点哪都落到它）
class WsClickRow : public QWidget {
public:
    std::function<void(const QPoint& ptGlobal)> fnClicked;   // 20261104 ZJH 按下了（全局坐标）
    using QWidget::QWidget;                                  // 20261104 ZJH 沿用基类的构造函数

protected:
    // 20261104 ZJH 左键或右键按下：交宿主弹菜单
    void mousePressEvent(QMouseEvent* pEvent) override {
        if ((pEvent->button() == Qt::LeftButton || pEvent->button() == Qt::RightButton) && fnClicked) {   // 20261104 ZJH 左右键都算
            fnClicked(pEvent->globalPosition().toPoint());   // 20261104 ZJH 交宿主
            pEvent->accept();                                // 20261104 ZJH 吃掉
            return;                                          // 20261104 ZJH 不再交给基类
        }
        QWidget::mousePressEvent(pEvent);   // 20261104 ZJH 别的键照常
    }
};

// 20261104 ZJH P2b：页签名字那一行——不分层只有名字；分层时名字右边一个描边小标「方案 / 配方」（原 makeParamTab 里那一段原样抽出，参数页签与输入图卡共用）。
// 参数: pLabel - 名字标签（已建好、字已省略）；eScope - 存在哪一层；pBox - 页签框（小标那一行认它作父）。返回: 放进页签框的部件（不分层 = 名字标签本身）
QWidget* wsNameRow(QLabel* pLabel, WsScope eScope, QWidget* pBox) {
    if (eScope == WsScope::None) return pLabel;   // 20261031 ZJH 不分层时名字单独一行
    // 20261024 ZJH P2-a5（设计 §1 a5，原型 v13）：名字右边一个描边小标「方案 / 配方」——这个参数存在哪一层
    auto* pRow = new QWidget(pBox);   // 20261024 ZJH 名字 + 小标一行，居中
    auto* pRowL = new QHBoxLayout(pRow);     // 20261031 ZJH 名字加小标的横向布局
    pRowL->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 这一行不留边
    pRowL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(3)
    pRowL->addStretch(1);       // 20261031 ZJH 左弹簧，让名字与小标居中
    pRowL->addWidget(pLabel);   // 20261024 ZJH 名字挪进这一行（换父）
    const bool bSolution = eScope == WsScope::Solution;   // 20261024 ZJH 随方案（连线）还是随配方
    // 20261031 ZJH 小标文字写方案或配方（字挂在 ToolWorkspace 的翻译上下文里，同原来）
    auto* pTag = new QLabel(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "方案") : QCoreApplication::translate("quartz::ui::ToolWorkspace", "配方"), pRow);
    pTag->setObjectName(QStringLiteral("wsScopeTag"));   // 20261024 ZJH 对象名：界面用例按它找小标
    pTag->setProperty("scope", bSolution ? QStringLiteral("solution") : QStringLiteral("recipe"));   // i18n: skip（属性值）
    const ThemeTokens& tk = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    const QColor color = bSolution ? tk.colorScopeSolution : tk.colorScopeRecipe;   // 20261024 ZJH 字与描边同色
    pTag->setStyleSheet(QStringLiteral("color:%1;border:1px solid %1;border-radius:%2px;padding:0px 3px;").arg(color.name()).arg(tk.nRadiusSm));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「小」档，原 3px）
    applyFontRole(pTag, FontRole::Caption);   // 20261024 ZJH 比名字再小一号（20261028 ZJH P3-a：报角色「辅助」9 pt，与名字同一档——五档里没有更小的）
    // 20261024 ZJH 悬停说清这一层是什么意思（同原型的两句）
    pTag->setToolTip(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "属于方案：所有配方共用——改了就是所有尺寸一起改（工具之间的连线都在这一层）")
                               : QCoreApplication::translate("quartz::ui::ToolWorkspace", "随配方：每个尺寸一份，换型自动换"));
    pRowL->addWidget(pTag);  // 20261031 ZJH 小标放在名字右边
    pRowL->addStretch(1);    // 20261031 ZJH 右弹簧
    return pRow;             // 20261031 ZJH 整行交回（调用方放进页签框）
}

// 20261011 ZJH 画一条从 a 到 b 的竖向 S 形弧线，b 端画朝下的小箭头
void drawArc(QPainter& p, const QPointF& a, const QPointF& b, const QColor& c, bool bDashed) {
    QPen pen(c, 2.0);  // 20261031 ZJH 两像素粗的画笔
    if (bDashed) pen.setStyle(Qt::DashLine);  // 20261031 ZJH 触发类连线画虚线
    p.setPen(pen);     // 20261031 ZJH 用这支笔画线
    p.setBrush(Qt::NoBrush);                     // 20261031 ZJH 弧线不填充
    QPainterPath path(a);                        // 20261031 ZJH 路径从起点开始
    const double dMid = (a.y() + b.y()) / 2.0;   // 20261011 ZJH 中段高度
    path.cubicTo(QPointF(a.x(), dMid), QPointF(b.x(), dMid), b);  // 20261031 ZJH 两个控制点都在中段高度，画成竖向 S 形
    p.drawPath(path);  // 20261031 ZJH 画弧线
    p.setPen(Qt::NoPen);  // 20261031 ZJH 箭头不描边
    p.setBrush(c);        // 20261031 ZJH 箭头用线色填满
    p.drawPolygon(QPolygonF{b, b + QPointF(-5.0, -8.0), b + QPointF(5.0, -8.0)});  // 20261031 ZJH 终点处画一个朝下的小三角
}

// 20261011 ZJH Q2d-T11：按标识找页签（普通工具 = 键；群组 = 「成员.键」）
const WsParamTab* findParamTab(const WsModel& m, const QString& strId) {
    // 20261031 ZJH 逐个比标识
    for (const WsParamTab& t : m.vecParams) {
        if (t.tabId() == strId) return &t;  // 20261031 ZJH 找到即返回它的地址
    }
    return nullptr;  // 20261031 ZJH 没有这个参数页签
}
// 20261031 ZJH 按标识找结果页签，没有返回空指针
const WsResultTab* findResultTab(const WsModel& m, const QString& strId) {
    // 20261031 ZJH 逐个比标识
    for (const WsResultTab& r : m.vecResults) {
        if (r.tabId() == strId) return &r;  // 20261031 ZJH 找到即返回它的地址
    }
    return nullptr;  // 20261031 ZJH 没有这个结果页签
}
// 20261011 ZJH Q2d-T11：页签 / 卡片这一头是哪个工具（群组 = 成员；普通 = 本工具）
QString ownerOrSelf(const WsModel& m, const QString& strOwner) { return strOwner.isEmpty() ? m.strNode : strOwner; }
// 20261011 ZJH Q2d-T11：参数页签「连接自…」的候选（群组只给组外、且不在群组下游的）。标识不是页签时按「本工具的键」算（同原来）
QVector<FieldCand> sourcesOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsParamTab* pTab = findParamTab(m, strId);  // 20261031 ZJH 按标识找参数页签
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;  // 20261031 ZJH 页签在就取它所属的工具，不在按本工具算
    const QString strKey = pTab ? pTab->strKey : strId;  // 20261031 ZJH 页签在就取它的键，不在把标识当键
    // 20261031 ZJH 群组只给组外的候选，普通工具按本工具算
    return m.bGroup ? groupParamSources(flow, registry, m.lstMembers, strOwner, strKey) : paramSources(flow, registry, strOwner, strKey);
}
// 20261011 ZJH Q2d-T11：结果页签「连接至…」的候选（群组只给组外、且不在群组上游的）
QVector<ResultTarget> targetsOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsResultTab* pTab = findResultTab(m, strId);  // 20261031 ZJH 按标识找结果页签
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;  // 20261031 ZJH 页签在就取它所属的工具，不在按本工具算
    const QString strField = pTab ? pTab->strField : strId;                      // 20261031 ZJH 页签在就取它的字段，不在把标识当字段
    // 20261031 ZJH 群组只给组外的候选，普通工具按本工具算
    return m.bGroup ? groupResultTargets(flow, registry, m.lstMembers, strOwner, strField) : resultTargets(flow, registry, strOwner, strField);
}

}  // namespace

// 20261031 ZJH 建工具面板：标题条、前序卡片行、面板、后续卡片行与底部放置区，接主题与各按钮
ToolWorkspace::ToolWorkspace(QWidget* pParent) : QWidget(pParent) {
    // 20261028 ZJH P3-i（设计 §9，用户选原型 A「要标题条」）：顶上一条 28 px「工具面板」区块标题条贴边（选了工具写「工具面板 · 名字」），
    // 下面原来的卡片行 / 面板 / 放置区另起一层留边
    auto* pOuter = new QVBoxLayout(this);   // 20261028 ZJH 外层：标题条 + 内容，不留边、不留缝
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pOuter->setSpacing(0);   // 20261028 ZJH 标题条与内容之间不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kToolPanel), tr("工具面板"), this);   // 20261028 ZJH 图标 + 「工具面板」（rebuild 按选中的工具改字）
    pOuter->addWidget(m_pHeader);   // 20261028 ZJH 标题条在最上
    // 20261101 ZJH F2（用户 11-01「卡尺跟着谁走看不出来」）：标题条右侧「跟随：轮廓匹配」——跟随基准的工具才露（refreshFollow）
    m_pFollow = new QLabel(m_pHeader);
    m_pFollow->setObjectName(QStringLiteral("wsFollow"));   // 20261101 ZJH 用例 / 样式按名字找
    applyFontRole(m_pFollow, FontRole::Caption);            // 20261101 ZJH 辅助字号（比标题小一号）
    m_pFollow->hide();                                      // 20261101 ZJH 缺省藏
    m_pHeader->addTrailing(m_pFollow);                      // 20261101 ZJH 挂在标题条右侧
    // 20261104 ZJH P2b（设计 §4 P2「输入连接收成工具页标题里的一句」）：标题字后面一句「← 接在「X」后面」（检测排法才露；各段一个标签，标黄的段单独着色）。
    // 横向不报尺寸（Ignored）：长了在标题条里截掉、全文在悬停，不撑工作区的最小宽；点一下 / 右键弹「改连接」菜单
    auto* pInputLine = new WsClickRow(m_pHeader);
    pInputLine->setObjectName(QStringLiteral("wsInputLine"));                    // 20261104 ZJH 用例按名字找
    pInputLine->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);     // 20261104 ZJH 横向不要宽（多长都不撑）
    pInputLine->setCursor(Qt::PointingHandCursor);                               // 20261104 ZJH 一看就知道能点
    m_pInputLineL = new QHBoxLayout(pInputLine);                                 // 20261104 ZJH 各段横排
    m_pInputLineL->setContentsMargins(0, 0, 0, 0);                               // 20261104 ZJH 不留边
    m_pInputLineL->setSpacing(0);                                                // 20261104 ZJH 段与段之间的「 · 」自带空格
    m_pInputLineL->addStretch(1);                                                // 20261104 ZJH 字靠左（段插在弹簧前面）
    pInputLine->fnClicked = [this](const QPoint& ptGlobal) {                     // 20261104 ZJH 点了：弹改连接菜单（与用例看的同一份）
        QMenu menu(this);                           // 20261104 ZJH 栈上建菜单
        if (!fillInputMenu(menu)) return;           // 20261104 ZJH 没有可改的（第一个工具 / 装配）：不弹
        menu.exec(ptGlobal);                        // 20261104 ZJH 在按下处弹出
    };
    pInputLine->hide();                                                          // 20261104 ZJH 缺省藏（检测排法、选了工具才露）
    m_pInputLine = pInputLine;                                                   // 20261104 ZJH 记下
    m_pHeader->insertAfterTitle(pInputLine, 1);                                  // 20261104 ZJH 紧跟在标题字后面、吃掉剩下的宽
    auto* pV = new QVBoxLayout();           // 20261028 ZJH 内容层（原来直接挂在本部件上）
    // 20261028 ZJH P3-i：左右 12、上 4、下不留（原 10 / 8 / 10 / 6，取刻度令牌）——上面已有标题条隔开；最底下的放置区挪到外层另起一行（见 pFoot）。
    // 调机态整窗高度贴着 900（用例「12 个后续卡片时窗口最小尺寸不超过 1600×900」），标题条多占的 28 px 要从这一列里省回来
    pV->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace1, uiTokens().nSpace3, 0);   // 20261028 ZJH 左右 12、上 4、下 0
    pV->setSpacing(kRowGap);    // 20261031 ZJH 行与行之间留出画弧线的空隙
    pOuter->addLayout(pV, 1);   // 20261028 ZJH 内容层吃掉其余高度
    // 20261021 ZJH Q17-P4：装配工位左上「‹ 阶段板」（缺省不露；宿主 setBackButton 给字才露）
    // 20261028 ZJH P3-g（审核 V12）：没选工具时的一句话（原来是这里左上角一行普通字）改成空状态，挪进右侧快速信息页（见下面 pInfoBody）——
    // 摆在这一列里会多占一百多像素的最小高度，调机态整窗被撑高、出屏（界面设计器用例「窗口不超过 1600 × 900」实测撑到 943）
    // 20261011 ZJH 上方卡片行：前序（左）、输入触发（右）
    m_pPredRow = new QWidget(this);
    auto* pPredRowL = new QHBoxLayout(m_pPredRow);             // 20261031 ZJH 前序卡片行的横向布局
    pPredRowL->setContentsMargins(cardRowIndent(), 0, 0, 0);   // 20261011 ZJH 让开名称签（20261028 ZJH P3-gi 评审 6：按几何算、与参数列对齐，原写死 36）
    m_pPredL = new QHBoxLayout();  // 20261031 ZJH 前序卡片放左边
    m_pTrigInL = new QHBoxLayout();  // 20261031 ZJH 输入触发卡片放右边
    pPredRowL->addLayout(m_pPredL);  // 20261031 ZJH 前序卡片入行
    pPredRowL->addStretch(1);        // 20261031 ZJH 中间弹簧把两组推开
    pPredRowL->addLayout(m_pTrigInL);        // 20261031 ZJH 输入触发卡片入行
    m_pPredWrap = wrapHScroll(m_pPredRow);   // 20261021 ZJH Q17-P4：记下外壳（装配模式整行藏）
    pV->addWidget(m_pPredWrap);   // 20261011 ZJH Q2b 评审 C3：卡片多了横向滚，不撑最小宽度
    // 20261011 ZJH 面板
    m_pPanel = new QFrame(this);
    m_pPanel->setObjectName(QStringLiteral("wsPanel"));  // 20261031 ZJH 对象名，样式表按它画面板边框
    auto* pGrid = new QGridLayout(m_pPanel);             // 20261031 ZJH 面板内用网格：左列名称签，右列上中下三行
    pGrid->setContentsMargins(uiTokens().nSpace1, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 6, 4)
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setHorizontalSpacing(6)
    pGrid->setVerticalSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setVerticalSpacing(6)（6 在 4 / 8 正中，取小的一档：这一列竖向吃紧）

    auto* pName = new WsVertLabel(m_pPanel);         // 20261031 ZJH 竖排名称签
    pName->setObjectName(QStringLiteral("wsName"));  // 20261031 ZJH 起对象名，按名字可找到它
    m_pNameTab = pName;   // 20261011 ZJH 名称签
    pGrid->addWidget(pName, 0, 0, 3, 1);             // 20261031 ZJH 名称签占左列、跨三行
    // 20261011 ZJH 上沿：参数页签 + 「+」 + … + 「⚡ 触发器」 + ×
    auto* pTop = new QHBoxLayout();
    m_pTopL = pTop;   // 20261104 ZJH P3a：记下（专用卡片插在卡片行旁边）
    // 20261021 ZJH Q17-P4：装配工位左上「‹ 阶段板」（缺省不露；宿主 setBackButton 给字才露）。
    // 20261021 ZJH Q17 交测后用户 21:31：放进参数行最左（原来单独占一行，面板上面空出一条）
    m_pBtnBack = new QToolButton(m_pPanel);
    m_pBtnBack->setObjectName(QStringLiteral("wsBack"));  // 20261031 ZJH 对象名，用例按它找返回按钮
    m_pBtnBack->setAutoRaise(true);                       // 20261031 ZJH 扁平外观
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字里的 ‹）
    m_pBtnBack->setIconSize(QSize(16, 16));                                       // 20261028 ZJH 16 逻辑像素
    m_pBtnBack->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                // 20261028 ZJH 图标 + 字（QToolButton 缺省只露图标）
    m_pBtnBack->hide();                        // 20261031 ZJH 缺省不露，宿主给字才露
    connect(m_pBtnBack, &QToolButton::clicked, this, &ToolWorkspace::backRequested);  // 20261031 ZJH 点了通知宿主切回阶段板
    pTop->addWidget(m_pBtnBack, 0, Qt::AlignTop);  // 20261031 ZJH 返回按钮放在参数行最左
    auto* pParamBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：参数页签 + 「+」一起装进横向滚动区
    auto* pParamBoxL = new QHBoxLayout(pParamBox);  // 20261031 ZJH 参数页签与加号的横向布局
    pParamBoxL->setContentsMargins(0, 0, 0, 0);     // 20261031 ZJH 不留边
    m_pParamL = new QHBoxLayout();               // 20261031 ZJH 参数页签行
    m_pParamL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pParamBoxL->addLayout(m_pParamL);            // 20261031 ZJH 参数页签行入框
    m_pBtnAddParam = new QToolButton(pParamBox);  // 20261031 ZJH 参数加号按钮
    m_pBtnAddParam->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    m_pBtnAddParam->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    m_pBtnAddParam->setToolTip(tr("把其余参数加成页签（按现场 / 判定 / 专家分组）"));              // 20261031 ZJH 悬停说明加号的作用
    m_pBtnAddParam->setAccessibleName(m_pBtnAddParam->toolTip());              // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pParamBoxL->addWidget(m_pBtnAddParam, 0, Qt::AlignTop);                    // 20261031 ZJH 加号紧跟在页签后面
    pParamBoxL->addStretch(1);  // 20261031 ZJH 弹簧把页签与加号推到左边
    m_pParamScroll = wrapHScroll(pParamBox);   // 20261104 ZJH P2b：记下外壳（检测排法藏，换成卡片行）
    pTop->addWidget(m_pParamScroll, 1);  // 20261031 ZJH 装进横向滚动区，占满上沿剩余宽度
    // 20261104 ZJH P2b（设计 §4 P2「常用参数卡片（可换行）」，原型 .cards）：检测排法的卡片行——输入图卡 + 现场档全部参数（区域 / 按钮也在这里），
    // 一行放不下就折行（换行排布：最小宽只要最宽那一张，不撑工作区、不撑窗口最小宽）；空白处右键「加到卡片上」
    m_pCardsHost = new QWidget(m_pPanel);
    m_pCardsHost->setObjectName(QStringLiteral("wsCards"));   // 20261104 ZJH 用例按名字找
    m_pCardsL = new WrapLayout(m_pCardsHost, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH 卡与卡横隔 8、竖隔 4
    m_pCardsL->setContentsMargins(0, 0, 0, 0);                 // 20261104 ZJH 不留边（面板自己留边）
    m_pCardsHost->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261104 ZJH 空白处右键
    connect(m_pCardsHost, &QWidget::customContextMenuRequested, this, [this](const QPoint& pt) {
        QMenu menu(this);                                  // 20261104 ZJH 栈上建菜单
        if (!fillBlankCardsMenu(menu)) return;             // 20261104 ZJH P2 评审第 6 条：菜单本体挪进 fillBlankCardsMenu（用例看的同一份）；没选 / 群组不弹
        menu.exec(m_pCardsHost->mapToGlobal(pt));          // 20261104 ZJH 在按下处弹出
    });
    m_pCardsHost->hide();                                      // 20261104 ZJH 缺省藏（旧样子用上面的页签行）
    pTop->addWidget(m_pCardsHost, 1);                          // 20261104 ZJH 与页签行同一位置（两者只露一个）
    // 20261021 ZJH Q17-P1（设计 R1）：右上训练区——现场档的区域与按钮（MERLIC 工具面板右上的训练参数），在「⚡ 触发器」左边
    auto* pTrain = new QFrame(m_pPanel);
    pTrain->setObjectName(QStringLiteral("wsTrainZone"));  // 20261031 ZJH 起对象名，按名字可找到它
    m_pTrainL = new QHBoxLayout(pTrain);                   // 20261031 ZJH 训练区的横向布局
    m_pTrainL->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 不留边
    m_pTrainL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pTop->addWidget(pTrain, 0, Qt::AlignTop);    // 20261031 ZJH 训练区放在参数行右边
    // 20261111 ZJH S5：原来这里有右上「更多设置…」按钮（通向节点设置窗口，缺省不露、宿主按工具开）。窗口整窗退役、
    // 里面只有它才有的五类功能已搬进主界面各处，按钮随之删掉（不留死入口）
    auto* pTrigIn = new QFrame(m_pPanel);          // 20261031 ZJH 输入触发器页签
    pTrigIn->setObjectName(QStringLiteral("wsTrigIn"));  // 20261031 ZJH 对象名，样式表按它画边框
    auto* pTrigInL = new QHBoxLayout(pTrigIn);           // 20261031 ZJH 页签里横排图标、文字与加号
    pTrigInL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pTrigInL->addWidget(wsIconLabel(icons::kTrigger, IconTone::Accent, pTrigIn));   // 20261028 ZJH P3-b：闪电图标（原字里的 ⚡），强调色
    auto* pTrigInLabel = new QLabel(tr("触发器"), pTrigIn);                         // 20261028 ZJH P3-b：字里去掉了 ⚡
    pTrigInL->addWidget(pTrigInLabel);  // 20261031 ZJH 文字入页签
    auto* pTrigInPlus = new QToolButton(pTrigIn);  // 20261031 ZJH 输入触发加号
    pTrigInPlus->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    pTrigInPlus->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    pTrigInPlus->setToolTip(tr("加一条触发连接：那个工具跑完才跑这个"));                     // 20261031 ZJH 悬停说明触发连接的意思
    pTrigInPlus->setAccessibleName(pTrigInPlus->toolTip());                // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pTrigInL->addWidget(pTrigInPlus);  // 20261031 ZJH 加号入页签
    pTrigIn->setContextMenuPolicy(Qt::CustomContextMenu);                  // 20261031 ZJH 接自定义右键菜单
    m_pTrigInTab = pTrigIn;            // 20261031 ZJH 记下页签，弧线端点与显隐用
    pTop->addWidget(pTrigIn, 0, Qt::AlignTop);  // 20261031 ZJH 放在上沿右侧
    m_pBtnDelete = new QToolButton(m_pPanel);   // 20261031 ZJH 删除按钮
    // 20261028 ZJH P3-b：删除（垃圾桶）图标（原 × 字）。P3-e 评审：只有图标的工具按钮挂 tone 属性只换字色、对图标无效——直接用 NG 色图标
    m_pBtnDelete->setIcon(themedIcon(QString::fromLatin1(icons::kDelete), IconTone::Ng));
    m_pBtnDelete->setIconSize(QSize(16, 16));                                  // 20261028 ZJH 16 逻辑像素
    m_pBtnDelete->setToolTip(tr("删除这个工具"));  // 20261031 ZJH 悬停提示，群组时由重建改写
    m_pBtnDelete->setAccessibleName(m_pBtnDelete->toolTip());                  // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pTop->addWidget(m_pBtnDelete, 0, Qt::AlignTop);  // 20261031 ZJH 放在上沿最右
    pGrid->addLayout(pTop, 0, 1);                    // 20261031 ZJH 上沿放进网格右列第一行
    // 20261011 ZJH 中间：图像位 + 说明栏。20261021 ZJH Q17-P2（设计 R2）：说明栏改成页签框（快速信息 / 全部结果 / 检查器），与图之间可拖宽窄
    auto* pMid = new QHBoxLayout();
    auto* pSplit = new QSplitter(Qt::Horizontal, m_pPanel);  // 20261031 ZJH 图像位与说明栏之间可拖宽窄
    pSplit->setObjectName(QStringLiteral("wsSideSplit"));    // 20261031 ZJH 起对象名，按名字可找到它
    m_pSideSplit = pSplit;                                   // 20261103 ZJH S1a：记下（说明栏交出去又收回时插回它右边）
    pSplit->setChildrenCollapsible(false);                   // 20261031 ZJH 两边都不许被拖到收没
    m_pImageHost = new QWidget(pSplit);                      // 20261031 ZJH 图像位
    auto* pImageL = new QVBoxLayout(m_pImageHost);           // 20261031 ZJH 图像位竖排：选择排在上、图像在下
    pImageL->setContentsMargins(0, 0, 0, 0);                 // 20261031 ZJH 不留边
    // 20261021 ZJH Q17-P4：图位上方的选择排（装配拍照工步：它拍的各拍照位置；缺省不露）
    m_pChoiceRow = new QWidget(m_pImageHost);
    m_pChoiceRow->setObjectName(QStringLiteral("wsImageChoices"));  // 20261031 ZJH 起对象名，按名字可找到它
    auto* pChoiceL = new QHBoxLayout(m_pChoiceRow);              // 20261031 ZJH 选择排的横向布局
    pChoiceL->setContentsMargins(0, 0, 0, uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 0, 0, 2)
    pChoiceL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pChoiceL->addStretch(1);   // 20261021 ZJH 按钮靠左（插在弹簧前面）
    m_pChoiceRow->hide();      // 20261031 ZJH 缺省不露
    pImageL->addWidget(m_pChoiceRow, 0);           // 20261031 ZJH 选择排放在图像上方
    // 20261028 ZJH P3-g（审核 V12）：图像位没放预览条时（无头 / 用例）原来居中写「（图像）」，改成空状态
    m_pImageHint = new EmptyState(m_pImageHost);   // 20261028 ZJH 空状态（住在图像位）
    m_pImageHint->setContent(QString::fromLatin1(icons::kEmptyImage), tr("还没有图像"), tr("预览条放进来之后，图像与本工具的叠加画在这里"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pImageHint->setMinimumHeight(120);           // 20261031 ZJH 留够最小高度
    pImageL->addWidget(m_pImageHint, 1);           // 20261031 ZJH 空状态占满图像位
    // 20261104 ZJH P2b（设计 §4 P2「结果前 4 项做成图下的大读数，带单位」，原型 .reads）：图（预览条）下面一排读数——数值大字 + 名 + 单位，没过的标红；
    // 图像类是能点的小签（点了预览条显示那张图）。换行排布（窄了折行、不撑宽）；空白处右键「加一项读数」。检测排法才露
    m_pReadouts = new QWidget(m_pImageHost);
    m_pReadouts->setObjectName(QStringLiteral("wsReadouts"));   // 20261104 ZJH 用例按名字找
    m_pReadoutsL = new WrapLayout(m_pReadouts, uiTokens().nSpace4, uiTokens().nSpace1);   // 20261104 ZJH 项与项横隔 16、竖隔 4（原型 gap 6px 18px）
    m_pReadoutsL->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH 左右 8、上下 4
    m_pReadouts->setContextMenuPolicy(Qt::CustomContextMenu);   // 20261104 ZJH 空白处右键
    connect(m_pReadouts, &QWidget::customContextMenuRequested, this, [this](const QPoint& pt) {
        if (!m_model.bValid || m_model.bGroup) return;      // 20261104 ZJH 没选 / 群组（群组不能加结果）：不弹
        QMenu menu(this);                                   // 20261104 ZJH 栈上建菜单
        QMenu* pAdd = menu.addMenu(tr("加一项读数"));        // 20261104 ZJH 原结果「+」那一份候选
        fillMoreResultsMenu(*pAdd);                         // 20261104 ZJH 显示名
        menu.exec(m_pReadouts->mapToGlobal(pt));            // 20261104 ZJH 在按下处弹出
    });
    m_pReadouts->hide();                                        // 20261104 ZJH 缺省藏（旧样子没有读数）
    pImageL->addWidget(m_pReadouts, 0);                         // 20261104 ZJH 在图位最下面（setImageWidget 把预览条插在它前面）
    m_pSideTabs = new QTabWidget(pSplit);          // 20261031 ZJH 右侧说明栏，页签框
    m_pSideTabs->setObjectName(QStringLiteral("wsSideTabs"));  // 20261031 ZJH 对象名，用例按它找说明栏
    m_pSideTabs->setDocumentMode(true);                        // 20261031 ZJH 文档模式的页签外观
    m_pSideTabs->setMinimumWidth(180);             // 20261031 ZJH 留够最小宽度
    m_pInfo = new QLabel();                        // 20261031 ZJH 快速信息文字
    m_pInfo->setWordWrap(true);                    // 20261031 ZJH 长句自动折行
    m_pInfo->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 靠左上对齐
    m_pInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);                      // 20261031 ZJH 文字可以用鼠标选中复制
    m_pInfo->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：左右 8、上下 4（原 6 / 4，取刻度令牌）
    // 20261028 ZJH P3-g（审核 V12，原型「还没试跑」）：选了工具、还没试跑过时，快速信息下面摆一块空状态，主按钮「试跑一帧」（同编辑器顶栏那颗）。
    // 快速信息与空状态装进同一个内容部件再放进滚动区（原来滚动区里只有 m_pInfo）
    auto* pInfoBody = new QWidget();   // 20261028 ZJH 快速信息页的内容部件（交给滚动区）
    auto* pInfoBodyL = new QVBoxLayout(pInfoBody);   // 20261028 ZJH 竖排：快速信息、空状态
    pInfoBodyL->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 不留边（快速信息标签自带边距）
    pInfoBodyL->setSpacing(0);   // 20261028 ZJH 不留缝
    m_pEmptyHint = new EmptyState(pInfoBody);   // 20261028 ZJH 「还没选工具」空状态（滚动区里：不撑工作区的最小高度）
    m_pEmptyHint->setObjectName(QStringLiteral("wsEmpty"));   // 20261028 ZJH 用例按名字找
    m_pEmptyHint->setContent(QString::fromLatin1(icons::kEmptySelect), tr("还没选工具"), tr("在左边的工具流程里点一个工具：它的参数、结果与前后连接在这里"));   // 20261028 ZJH 图标 + 标题 + 原来那句说明
    pInfoBodyL->addWidget(m_pEmptyHint);   // 20261028 ZJH 没选工具时只有它（快速信息那时是空的）
    // 20261102 ZJH P3-2（用户 11-01 现场走查第 9 条「测量只给 px」）：工位没标定、选中的工具有像素结果时，快速信息顶上一条行内提示 +「去标定」。
    // 放在滚动区里（不撑工作区的最小高度：调机态整窗高度贴着 900），缺省藏（refreshCalibHint 按选中的工具与标定摆）
    m_pCalibBanner = new InlineBanner(pInfoBody);   // 20261102 ZJH 行内横幅（字自带折行，窄说明栏里不撑宽）
    m_pCalibBanner->setObjectName(QStringLiteral("wsCalibHint"));   // 20261102 ZJH 用例按名字找
    m_pCalibBanner->setAction(tr("去标定"), [this] { clickCalib(); });   // 20261102 ZJH 右侧按钮：与用例同一条路
    pInfoBodyL->addWidget(m_pCalibBanner);   // 20261102 ZJH 摆在快速信息上面（结果说明处的第一行）
    pInfoBodyL->addWidget(m_pInfo);   // 20261028 ZJH 快速信息（选了工具才有字）
    m_pRunEmpty = new EmptyState(pInfoBody);   // 20261028 ZJH 「还没试跑」空状态
    m_pRunEmpty->setObjectName(QStringLiteral("wsRunEmpty"));   // 20261028 ZJH 用例按名字找
    m_pRunEmpty->setContent(QString::fromLatin1(icons::kPlay), tr("还没试跑"), tr("试跑一帧：结果写在这里、画在图上"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pRunEmpty->setAction(tr("试跑一帧"), [this] { emit trialRunRequested(); });   // 20261028 ZJH 主按钮：宿主接到编辑器的「试跑一帧」
    m_pRunEmpty->hide();                                        // 20261028 ZJH 缺省藏（refreshInfo 按「选了工具、没跑过、不是装配工步」露）
    pInfoBodyL->addWidget(m_pRunEmpty);   // 20261028 ZJH 空状态在快速信息下面
    pInfoBodyL->addStretch(1);                                  // 20261028 ZJH 字少时内容靠上
    auto* pInfoScroll = new QScrollArea();                      // 20261031 ZJH 快速信息页的滚动区
    pInfoScroll->setWidget(pInfoBody);   // 20261028 ZJH 滚动区装内容部件（原来直接装 m_pInfo）
    pInfoScroll->setWidgetResizable(true);                      // 20261031 ZJH 内容随滚动区宽度伸缩
    pInfoScroll->setFrameShape(QFrame::NoFrame);                // 20261031 ZJH 不画边框
    m_pSideTabs->addTab(pInfoScroll, tr("快速信息"));               // 20261031 ZJH 快速信息作为说明栏第一页
    m_pInfoPage = pInfoScroll;                                      // 20261103 ZJH S1a：记下这一页（前面会插「最近一次」，不再按下标 0 认它）
    pSplit->addWidget(m_pImageHost);  // 20261031 ZJH 左边图像位
    pSplit->addWidget(m_pSideTabs);   // 20261031 ZJH 右边说明栏
    pSplit->setStretchFactor(0, 1);   // 20261031 ZJH 窗口变宽时图像位吃掉多出来的宽度
    pSplit->setStretchFactor(1, 0);   // 20261031 ZJH 说明栏宽度不随窗口伸缩
    pSplit->setSizes({600, 240});     // 20261031 ZJH 初始宽度：图像六百、说明栏二百四
    pMid->addWidget(pSplit, 1);       // 20261031 ZJH 分割器占满中间一行
    m_pBtnInfo = new QToolButton(m_pPanel);                      // 20261031 ZJH 说明栏收起与展开按钮
    m_pBtnInfo->setObjectName(QStringLiteral("wsSideToggle"));   // 20261021 ZJH Q17-P2：用例按名字找
    m_pBtnInfo->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：说明栏开着——向右箭头（点了往右收；原 › 字）
    m_pBtnInfo->setIconSize(QSize(16, 16));                                        // 20261028 ZJH 16 逻辑像素
    m_pBtnInfo->setToolTip(tr("收起 / 展开说明栏"));                    // 20261031 ZJH 悬停说明按钮作用
    m_pBtnInfo->setAccessibleName(m_pBtnInfo->toolTip());                          // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pBtnInfo->setAutoRaise(true);  // 20261031 ZJH 扁平外观
    pMid->addWidget(m_pBtnInfo, 0, Qt::AlignTop);                // 20261031 ZJH 放在说明栏右边靠上
    pGrid->addLayout(pMid, 1, 1);    // 20261031 ZJH 中间一行放进网格右列第二行
    // 20261011 ZJH 下沿：结果页签 + 「+」 + … + 输出触发
    auto* pBottom = new QHBoxLayout();
    auto* pResultBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：结果页签 + 「+」一起装进横向滚动区
    auto* pResultBoxL = new QHBoxLayout(pResultBox);  // 20261031 ZJH 结果页签与加号的横向布局
    pResultBoxL->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 不留边
    m_pResultL = new QHBoxLayout();               // 20261031 ZJH 结果页签行
    m_pResultL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pResultBoxL->addLayout(m_pResultL);           // 20261031 ZJH 结果页签行入框
    m_pBtnAddResult = new QToolButton(pResultBox);  // 20261031 ZJH 结果加号按钮
    m_pBtnAddResult->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    m_pBtnAddResult->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    m_pBtnAddResult->setToolTip(tr("把其余结果加成页签"));   // 20261031 ZJH 悬停说明加号的作用
    m_pBtnAddResult->setAccessibleName(m_pBtnAddResult->toolTip());            // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pResultBoxL->addWidget(m_pBtnAddResult, 0, Qt::AlignBottom);               // 20261031 ZJH 加号靠下对齐
    pResultBoxL->addStretch(1);                     // 20261031 ZJH 弹簧把页签与加号推到左边
    m_pResultWrap = wrapHScroll(pResultBox);          // 20261104 ZJH P2b：记下外壳（输出端口条：检测排法只在画布时露）
    pBottom->addWidget(m_pResultWrap, 1);  // 20261031 ZJH 装进横向滚动区，占满下沿剩余宽度
    auto* pTrigOut = new QFrame(m_pPanel);           // 20261031 ZJH 输出触发器页签
    pTrigOut->setObjectName(QStringLiteral("wsTrigOut"));              // 20261031 ZJH 对象名，样式表按它画边框
    auto* pTrigOutL = new QHBoxLayout(pTrigOut);                       // 20261031 ZJH 页签里横排文字与图标
    pTrigOutL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    auto* pTrigOutText = new QLabel(tr("默认 触发器"), pTrigOut);           // 20261028 ZJH P3-b：字里去掉了 ⚡（条件工具换成「条件」，见 rebuild）
    pTrigOutText->setObjectName(QStringLiteral("wsTrigOutText"));           // 20261028 ZJH rebuild 按名字找字（页签里还有一枚图标标签）
    pTrigOutL->addWidget(pTrigOutText);   // 20261028 ZJH 字摆进触发器页签那一行
    QLabel* pTrigOutIcon = wsIconLabel(icons::kTrigger, IconTone::Accent, pTrigOut);   // 20261028 ZJH P3-b：字后面的闪电图标（条件工具换成勾，见 rebuild）
    pTrigOutIcon->setObjectName(QStringLiteral("wsTrigOutIcon"));           // 20261028 ZJH rebuild 按名字找图标
    pTrigOutL->addWidget(pTrigOutIcon);   // 20261028 ZJH 图标紧跟在字后面
    pTrigOut->setContextMenuPolicy(Qt::CustomContextMenu);                  // 20261031 ZJH 接自定义右键菜单
    pTrigOut->setToolTip(tr("右键：让后面的某个工具等这个工具跑完再跑"));                       // 20261031 ZJH 悬停说明右键的作用
    m_pTrigOutTab = pTrigOut;             // 20261031 ZJH 记下页签，弧线端点与显隐用
    pBottom->addWidget(pTrigOut, 0, Qt::AlignBottom);                       // 20261031 ZJH 放在下沿右侧
    // 20261011 ZJH Q2d：条件工具的「默认」分支页签（MERLIC：条件分支有「条件 / 默认」两个分支触发器）——条件不成立、没写条件或出错时跑
    auto* pElseOut = new QFrame(m_pPanel);
    pElseOut->setObjectName(QStringLiteral("wsElseOut"));                   // 20261031 ZJH 对象名，样式表按它画边框
    auto* pElseOutL = new QHBoxLayout(pElseOut);  // 20261031 ZJH 页签里横排文字与图标
    pElseOutL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pElseOutL->addWidget(new QLabel(tr("默认"), pElseOut));                              // 20261028 ZJH P3-b：字里去掉了 ⚡
    pElseOutL->addWidget(wsIconLabel(icons::kTrigger, IconTone::Accent, pElseOut));     // 20261028 ZJH P3-b：字后面的闪电图标
    pElseOut->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261031 ZJH 接自定义右键菜单
    pElseOut->setToolTip(tr("右键：条件不成立、没写条件或出错时跑哪个工具"));     // 20261031 ZJH 悬停说明默认支什么时候跑
    m_pElseOutTab = pElseOut;  // 20261031 ZJH 记下页签，只有条件工具才露
    pBottom->addWidget(pElseOut, 0, Qt::AlignBottom);       // 20261031 ZJH 放在输出触发页签右边
    pGrid->addLayout(pBottom, 2, 1);                        // 20261031 ZJH 下沿放进网格右列第三行
    pGrid->setRowStretch(1, 1);  // 20261031 ZJH 中间一行吃掉多出来的高度
    pGrid->setColumnStretch(1, 1);  // 20261031 ZJH 右列吃掉多出来的宽度
    pV->addWidget(m_pPanel, 1);     // 20261031 ZJH 面板占满纵向剩余空间
    // 20261011 ZJH 下方卡片行：后续（左）、输出触发（右）
    auto* pSuccRow = new QWidget(this);
    pSuccRow->setObjectName(QStringLiteral("wsSuccRow"));      // 20261031 ZJH 起对象名，按名字可找到它
    auto* pSuccRowL = new QHBoxLayout(pSuccRow);               // 20261031 ZJH 后续卡片行的横向布局
    pSuccRowL->setContentsMargins(cardRowIndent(), 0, 0, 0);   // 20261028 ZJH P3-gi 评审 6：同前序卡片行（原写死 36）
    m_pSuccL = new QHBoxLayout();      // 20261031 ZJH 后续卡片放左边
    m_pTrigOutL = new QHBoxLayout();   // 20261031 ZJH 输出触发卡片
    m_pElseOutL = new QHBoxLayout();   // 20261011 ZJH Q2d：默认支卡片
    pSuccRowL->addLayout(m_pSuccL);    // 20261031 ZJH 后续卡片入行
    pSuccRowL->addStretch(1);          // 20261031 ZJH 中间弹簧把两组推开
    pSuccRowL->addLayout(m_pTrigOutL);     // 20261031 ZJH 输出触发卡片入行
    pSuccRowL->addLayout(m_pElseOutL);     // 20261031 ZJH 默认支卡片在最右
    m_pSuccWrap = wrapHScroll(pSuccRow);   // 20261021 ZJH Q17-P4：记下外壳（装配模式整行藏）
    pV->addWidget(m_pSuccWrap);   // 20261011 ZJH Q2b 评审 C3
    // 20261011 ZJH 最底下：放置区 + 状态栏
    auto* pFoot = new QHBoxLayout();
    pFoot->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)
    auto* pDrop = new WsDropZone(this);      // 20261031 ZJH 底部放置区
    pDrop->setObjectName(QStringLiteral("wsDrop"));  // 20261031 ZJH 对象名，样式表按它画虚线框
    auto* pDropL = new QHBoxLayout(pDrop);           // 20261031 ZJH 放置区里的横向布局
    pDropL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 4, 8, 4)
    // 20261028 ZJH P3-z：结果页签上早已不是「▼」字而是输出图标——提示改说拖的是什么（结果页签本身），不提字形
    auto* pDropLabel = new QLabel(tr("放在此处以创建连接（把结果页签拖进来）"), pDrop);
    pDropLabel->setAlignment(Qt::AlignCenter);    // 20261031 ZJH 放置区文字居中
    pDropL->addWidget(pDropLabel);                // 20261031 ZJH 文字放进放置区
    // 20261031 ZJH 结果页签放下时的回调：只认本工具的结果，弹连接至候选
    pDrop->fnDropped = [this](const QString& strNode, const QString& strField, const QPoint& ptGlobal) {
        if (strNode != m_model.strNode) return;   // 20261011 ZJH 只认本工具的结果
        showTargetMenu(strField, ptGlobal, false);   // 20261011 ZJH 放下 = 弹出候选（工具 ▸ 参数）；20261102 ZJH 只要连接候选，不带「设上下限…」
    };
    m_pDropZone = pDrop;  // 20261031 ZJH 记下放置区，重建时按模式显隐
    pFoot->addWidget(pDrop, 1);        // 20261031 ZJH 放置区占满底行剩余宽度
    m_pStatus = new QLabel(this);      // 20261031 ZJH 右下状态栏
    m_pStatus->setAlignment(Qt::AlignRight | Qt::AlignVCenter);  // 20261031 ZJH 文字靠右、竖直居中
    m_pStatus->setMaximumWidth(260);   // 20261011 ZJH Q2b 评审 C3：长实例名不撑宽（文字在 refreshInfo 里省略）
    pFoot->addWidget(m_pStatus);       // 20261031 ZJH 状态栏放在放置区右边
    // 20261028 ZJH P3-i：放置区这一行挪到外层、与上面的卡片行只隔 8 px（原来在 pV 里，与后续卡片行之间也是 26 px 的弧线缝——那条缝里不画弧线）；
    // 左右与 pV 同样留 12，下面留 4
    pFoot->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace3, uiTokens().nSpace1);   // 20261028 ZJH 左右 12、上 8、下 4
    pOuter->addLayout(pFoot);   // 20261028 ZJH 外层最底下一行
    // 20261011 ZJH 主题样式：面板深蓝边框、放置区灰虚线（拖进来变蓝）、触发页签细边框、标黄页签
    auto fnStyle = [this] {
        const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
        // 20261031 ZJH 整个工作区的样式表，按主题令牌填色
        setStyleSheet(QStringLiteral(
                          // 20261028 ZJH P3-i（审核 V10）：圆角 4px 改取令牌「小」档（%8）
                          "QFrame#wsPanel{border:2px solid %1;border-radius:%8px;background:%2;}"   // 20261028 ZJH 面板
                          "QFrame#wsDrop{border:1px dashed %3;border-radius:%8px;color:%3;}"   // 20261028 ZJH 放置区
                          "QFrame#wsDrop[hot=\"true\"]{border:1px dashed %1;background:%4;}"
                          "QFrame#wsTrigIn,QFrame#wsTrigOut,QFrame#wsElseOut,QFrame#wsTabBody{border:1px solid %3;border-radius:%8px;background:%2;}"   // 20261028 ZJH 触发页签与参数页签
                          // 20261028 ZJH P3-e（审核 V14）：必填没连上——琥珀整块填充（比判定色还抢眼、字读不清）改成 2 px 琥珀描边，字照常色
                          "QFrame#wsTabBody[unset=\"true\"]{border:2px solid %5;}"
                          "QFrame#wsTabBody[tuned=\"true\"]{border:2px solid %7;}"   // 20261012 ZJH Q5-T6：调过的参数（强调色描边）
                          "QFrame#wsCardTop{background:%1;color:%6;border-top-left-radius:%8px;border-top-right-radius:%8px;}"   // 20261028 ZJH 卡片上半
                          "QFrame#wsCardBottom{background:%2;border:1px solid %3;}"   // i18n: skip（样式表；20261103 ZJH 位置修正黄条两条随它删掉）
                          // 20261104 ZJH P2b：标题那一句（次要色、标黄的段琥珀色）；读数的大字没过标红（同「最近一次」的颜色档：resultToneColor 的 Ng = colorNgText）
                          "QLabel#wsInputSeg{color:%3;}QLabel#wsInputSeg[warn=\"true\"]{color:%5;}"
                          "QLabel#wsReadValue[ng=\"true\"]{color:%9;}QLabel#wsReadCaption{color:%3;}"
                          "QLabel#wsCardsHint{color:%3;}")   // i18n: skip（样式表；20261104 ZJH P2 评审第 6 条：卡片行空时那一行提示，次要色）
                          .arg(t.colorPrimary.name(), t.colorPanel.name(), t.colorTextDim.name(), t.colorSelected.name(), t.colorWarnText.name(),   // 20261028 ZJH P3-e：%5 换成面板上的琥珀线色（原填充色）
                               t.colorOnAccent.name(), t.colorAccent.name())   // 20261028 ZJH %6 %7
                          .arg(t.nRadiusSm)            // 20261028 ZJH P3-i：%8 圆角「小」档
                          .arg(t.colorNgText.name()));   // 20261104 ZJH P2b：%9 不合格字色
    };
    fnStyle();  // 20261031 ZJH 先套一次
    connect(&Theme::instance(), &Theme::changed, this, fnStyle);  // 20261031 ZJH 主题一换就重套
    // 20261011 ZJH 接线
    connect(m_pBtnAddParam, &QToolButton::clicked, this, [this] { showMoreParamsMenu(m_pBtnAddParam->mapToGlobal(QPoint(0, m_pBtnAddParam->height()))); });
    // 20261031 ZJH 结果加号：弹出还能加的结果字段
    connect(m_pBtnAddResult, &QToolButton::clicked, this, [this] {
        QMenu menu(this);  // 20261031 ZJH 栈上建菜单
        // 20261031 ZJH 每个候选字段一项，点了加结果页签
        for (const QString& strField : m_model.lstMoreResults) menu.addAction(strField, this, [this, strField] { addResultTab(strField); });
        if (menu.isEmpty()) menu.addAction(tr("（没有别的结果）"))->setEnabled(false);  // 20261031 ZJH 没有候选时给一句灰项说明
        // 20261031 ZJH 在按钮正下方弹出
        menu.exec(m_pBtnAddResult->mapToGlobal(QPoint(0, m_pBtnAddResult->height())));
    });
    // 20261031 ZJH 输入触发加号：在按钮正下方弹触发菜单
    connect(pTrigInPlus, &QToolButton::clicked, this, [this, pTrigInPlus] { showTriggerInMenu(pTrigInPlus->mapToGlobal(QPoint(0, pTrigInPlus->height()))); });
    // 20261031 ZJH 输入触发页签右键：同一个触发菜单
    connect(pTrigIn, &QWidget::customContextMenuRequested, this, [this, pTrigIn](const QPoint& pt) { showTriggerInMenu(pTrigIn->mapToGlobal(pt)); });
    // 20261031 ZJH 输出触发页签右键：输出触发菜单，条件工具转分支菜单
    connect(pTrigOut, &QWidget::customContextMenuRequested, this, [this, pTrigOut](const QPoint& pt) { showTriggerOutMenu(pTrigOut->mapToGlobal(pt)); });
    connect(pElseOut, &QWidget::customContextMenuRequested, this, [this, pElseOut](const QPoint& pt) { showBranchMenu(true, pElseOut->mapToGlobal(pt)); });   // 20261011 ZJH Q2d
    // 20261031 ZJH 删除按钮：请求删掉当前工具或群组
    connect(m_pBtnDelete, &QToolButton::clicked, this, [this] {
        if (m_model.bValid) emit deleteRequested(m_model.strNode);  // 20261031 ZJH 选了工具才发
    });
    // 20261031 ZJH 说明栏收起与展开的切换按钮
    connect(m_pBtnInfo, &QToolButton::clicked, this, [this] {
        m_bInfoOpen = !m_bInfoOpen;   // 20261011 ZJH 收起 / 展开（所有工具一起）；20261021 ZJH Q17-P2：整个说明栏一起
        m_pSideTabs->setVisible(m_bInfoOpen);  // 20261031 ZJH 说明栏整块跟着显示或隐藏
        m_pBtnInfo->setIcon(themedIcon(QString::fromLatin1(m_bInfoOpen ? icons::kChevronRight : icons::kChevronLeft)));   // 20261028 ZJH P3-b：开着朝右（点了收）、收着朝左（点了展；原 › ‹ 字）
    });
    // 20261011 ZJH 撤销 / 重做：焦点在工作区里时也认
    auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);  // 20261031 ZJH 快捷键挂在工作区上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);  // 20261031 ZJH 焦点在工作区或它的子控件里时才生效
        // 20261031 ZJH 按下时请求撤销或重做
        connect(pSc, &QShortcut::activated, this, [this, bUndo] { emit undoRedoRequested(bUndo); });
    };
    fnShortcut(keys::undo(), true);                       // 20261031 ZJH 撤销
    fnShortcut(keys::redo(), false);                      // 20261031 ZJH 重做
    fnShortcut(keys::redoAlt(), false);                   // 20261031 ZJH 重做的另一组按键
    rebuild();  // 20261031 ZJH 按空模型摆出初始样子
}

// 20261031 ZJH 把图像部件放进面板中间，只换父一次
void ToolWorkspace::setImageWidget(QWidget* pImage) {
    if (!pImage || m_pImage == pImage) return;            // 20261031 ZJH 空指针或同一个部件不重复放
    m_pImage = pImage;  // 20261031 ZJH 记下图像部件
    m_pImageHint->hide();                                 // 20261011 ZJH 有图像了：提示不要
    // 20261011 ZJH 换父到图像位（启动时一次）。20261104 ZJH P2b：插在图下读数前面（读数在图下）
    auto* pImageL = static_cast<QVBoxLayout*>(m_pImageHost->layout());   // 20261104 ZJH 图像位的竖排（构造时建的就是它）
    pImageL->insertWidget(pImageL->indexOf(m_pReadouts), pImage);       // 20261104 ZJH 读数那一项前面
    // 20261031 ZJH 换父后要显式显示；20261111 ZJH S1 评审 建议 5：专用面板正占着图像位（让位态）时要显式藏起来（加进已显示的布局的部件会被排队显示，不显式 hide 就露出来），面板走了再露
    if (m_bImageHiddenByPanel) pImage->hide();
    else pImage->show();
}

// 20261031 ZJH 换显示内容：模型没变不重建，正在行内输入时推迟重建
void ToolWorkspace::setModel(const WsModel& model, const vision::Flow& flowEff, const vision::ToolRegistry* pRegistry) {
    m_flow = flowEff;     // 20261011 ZJH 候选按它算（流程参数可能变了，模型没变也换）
    m_pRegistry = pRegistry;  // 20261031 ZJH 注册表，候选按它算
    if (model == m_model && m_nRebuilds > 0) return;   // 20261011 ZJH Q2b 评审 C2：模型没变不重建（页签与正在用的控件都留着）
    const bool bToolChanged = model.strNode != m_model.strNode;   // 20261029 ZJH 审核 A8-1：换了工具（不是同一工具刷新）
    // 20261104 ZJH P2 评审第 5 条（性能）：检测排法里只有值变了（试跑出了新结果、自动重跑、钉图拖手柄、卡片上改了一个数）——不整块重建：
    // 读数 / 结果页签原地改字，值变了的那几张卡单张换掉；样子（卡片集合、读数集合、连线……）变了才整块重建。行内输入框开着照旧推迟（下面那一支）
    // 20261104 ZJH 还有推迟的重建没做时不走这一支：摆着的部件比 m_model 旧，按 m_model 比出来的差不准
    if (!bToolChanged && m_nRebuilds > 0 && fieldLayout() && !numberEditing() && !m_bRebuildPending && wsSameShape(model, m_model)) {
        const WsModel oldModel = m_model;   // 20261104 ZJH 旧的一份（逐项比哪里变了）
        m_model = model;                    // 20261104 ZJH 换上
        updateValuesInPlace(oldModel);      // 20261104 ZJH 原地改值
        return;                             // 20261104 ZJH 不整块重建
    }
    m_model = model;      // 20261011 ZJH 显示模型
    // 20261031 ZJH 换了工具且开着行内输入框
    if (bToolChanged && !m_pNumberEdit.isNull()) {
        // 20261029 ZJH 审核 A8-1：换了工具——行内输入框里的值是给旧工具的：当场关掉、不提交，并且**立即**按新工具重建。
        // 原来只推迟重建：画面停在旧工具的页签上、m_model 却已是新工具，回车 / 旧页签上的开关与 ‹ › 都按新工具解析、写到别的工具上；
        // 框里是非法文字失焦时 Qt 不发 editingFinished，框一直「开着」，工作区就一直卡在旧页签。不看可见与否：藏着的框被删时失焦也会交值
        m_bRebuildPending = false;   // 20261029 ZJH 下面当场重建，cancelNumberEdit 里不用再补
        cancelNumberEdit();          // 20261029 ZJH 关框、不提交半截值
    } else if (numberEditing()) {   // 20261031 ZJH 同一工具刷新时正在行内输入
        m_bRebuildPending = true;   // 20261011 ZJH Q2b 评审 C2：正在行内输入——重建会把输入框连同页签删掉、半截提交；等输入收尾再重建
        return;                     // 20261031 ZJH 先不重建
    }
    rebuild();                      // 20261031 ZJH 按新模型重摆
}

// 20261031 ZJH 行内输入收尾之后补做推迟的重建
void ToolWorkspace::finishNumberEditing() {
    if (!m_bRebuildPending) return;  // 20261031 ZJH 没有推迟的重建就不做事
    m_bRebuildPending = false;       // 20261031 ZJH 清掉推迟标记
    rebuild();   // 20261011 ZJH 补做推迟的重建（按最新的模型）
}

// 20261031 ZJH 记下上次在这个工具上的运行结果，空指针表示没跑过
void ToolWorkspace::setLastRun(const vision::NodeBrief* pBrief) {
    m_bHaveRun = pBrief != nullptr;  // 20261031 ZJH 有没有上次结果
    if (pBrief) m_brief = *pBrief;   // 20261031 ZJH 有就拷一份留着
    refreshInfo();                   // 20261031 ZJH 重拼快速信息与状态栏
}

// 20261031 ZJH 把一排部件装进只横向滚动的区，最小宽度不随个数涨
QWidget* ToolWorkspace::wrapHScroll(QWidget* pContent) {
    auto* pScroll = new QScrollArea(this);  // 20261031 ZJH 滚动区挂在工作区上
    pScroll->setWidget(pContent);           // 20261031 ZJH 内容放进去
    pScroll->setWidgetResizable(true);      // 20261031 ZJH 内容随滚动区宽度伸缩
    pScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不画边框
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);       // 20261031 ZJH 放不下时出横向滚动条
    pScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);        // 20261031 ZJH 纵向永不出滚动条
    pScroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261011 ZJH 横向不报最小宽（内容多了滚）；高度按内容定
    pScroll->viewport()->setAutoFillBackground(false);   // 20261011 ZJH 透明：本部件画在行间的弧线不被盖住
    pContent->setAutoFillBackground(false);              // 20261031 ZJH 内容也透明
    pScroll->setProperty("wsHScroll", true);             // 20261031 ZJH 打标记，重建时按它重算高度
    return pScroll;  // 20261031 ZJH 返回滚动区
}

// 20261031 ZJH 删掉一行里的全部部件：先藏起来，排着删
void ToolWorkspace::clearRow(QLayout* pRow) {
    // 20261031 ZJH 从头逐项取出，取空为止
    while (QLayoutItem* pItem = pRow->takeAt(0)) {
        // 20261031 ZJH 是部件就藏起来排着删
        if (QWidget* w = pItem->widget()) {
            w->hide();          // 20261031 ZJH 先藏起来，按对象名找页签时跳过它
            w->deleteLater();   // 20261011 ZJH 不当场删：可能正处在它自己的信号里（菜单项触发的重摆）
        }
        delete pItem;           // 20261031 ZJH 布局项本身当场删
    }
}

// 20261031 ZJH 按显示模型重摆页签、卡片与各按钮的显隐
void ToolWorkspace::rebuild() {
    ++m_nRebuilds;   // 20261011 ZJH Q2b 评审：用例数重建次数
    m_mapTabBodies.clear();   // 20261012 ZJH Q5-T6：旧页签马上藏起来等删，高亮只贴这一轮新造的
    clearRow(m_pPredL);       // 20261031 ZJH 前序卡片行
    clearRow(m_pTrigInL);     // 20261031 ZJH 输入触发卡片行
    clearRow(m_pParamL);   // 20261031 ZJH 参数页签行
    clearRow(m_pTrainL);   // 20261021 ZJH Q17-P1
    clearRow(m_pResultL);  // 20261031 ZJH 结果页签行
    clearRow(m_pSuccL);    // 20261031 ZJH 后续卡片行
    clearRow(m_pTrigOutL);   // 20261031 ZJH 输出触发卡片行
    clearRow(m_pElseOutL);   // 20261011 ZJH Q2d
    clearRow(m_pCardsL);     // 20261104 ZJH P2b：卡片行
    clearRow(m_pReadoutsL);  // 20261104 ZJH P2b：图下读数
    const bool bValid = m_model.bValid;  // 20261031 ZJH 选没选工具
    const bool bField = fieldLayout();   // 20261104 ZJH P2b：按检测排法摆（开着且不在装配模式）
    // 20261031 ZJH 没选工具时露空状态。20261104 ZJH P2a：说明栏交给整页右栏时「还没选工具」由右栏上块露（不用翻页就看得见），这里不再露
    m_pEmptyHint->setVisible(!bValid && !m_bSideOut);
    // 20261028 ZJH P3-gi 评审 2：「还没选工具」住在快速信息页里——没选工具时切回这一页（别的页签是宿主挂的结果 / 检查器，没选工具时没东西看），
    // 免得人停在别的页签上看到一片空白；说明栏被人主动收起的不替他展开
    // 20261103 ZJH S1a：「最近一次」（最前那一页）列的是全站，没选工具也有东西看——停在它上面不切走；快速信息按页认（前面插了一页，下标不再是 0）
    QWidget* pCurSide = m_pSideTabs->currentWidget();   // 20261103 ZJH 人此刻停在哪一页
    if (!bValid && pCurSide != m_pInfoPage && pCurSide != m_pLeadPage.data()) {   // 20261103 ZJH 宿主挂的结果 / 检查器页
        // 20261104 ZJH P2a：交给整页右栏时「还没选工具」不在快速信息页了——切回「最近一次」（露着的话）；收回工作区时照旧切回快速信息
        const int nLead = m_pLeadPage ? m_pSideTabs->indexOf(m_pLeadPage.data()) : -1;   // 20261104 ZJH 「最近一次」那一页
        const bool bToLead = m_bSideOut && nLead >= 0 && m_pSideTabs->isTabVisible(nLead);   // 20261104 ZJH 交出去了且它露着
        m_pSideTabs->setCurrentWidget(bToLead ? m_pLeadPage.data() : m_pInfoPage);   // 20261104 ZJH 切过去
    }
    // 20261031 ZJH 加号、删除按钮跟着有没有选工具显隐（20261104 ZJH P2b：触发页签、放置区、前后卡片行挪进 applyWiring——还要看排法与「列表 / 画布」）
    m_pBtnDelete->setVisible(bValid && !m_bAsmMode);   // 20261031 ZJH 选了工具才露；20261021 ZJH Q17-P4：装配模式（主干结构锁定）不露
    // 20261011 ZJH Q2d-T11：群组不能加参数 / 结果（MERLIC 同）。20261104 ZJH P2b（设计 §4 P2「「+」菜单退役」）：检测排法不露——
    // 加卡片挪进卡片右键「加到卡片上」、加读数挪进读数右键「加一项读数」；装配节点工作区、独立编辑器照旧
    m_pBtnAddParam->setVisible(bValid && !m_model.bGroup && !bField);
    m_pBtnAddResult->setVisible(bValid && !m_model.bGroup && !bField);
    m_pParamScroll->setVisible(!bField);             // 20261104 ZJH P2b：旧样子的页签行（检测排法换成卡片行）
    // 20261104 ZJH P3a：选中的是宿主给了专用卡片的那一类（图像源）、按检测排法摆——专用卡片代替通用卡片行（同一位置）
    // 20261111 ZJH S1：选中的是宿主给了专用面板的那一类（计算：规则表）——面板占图像位；它的参数都在面板里，卡片行让位（不论排法；群组不算）
    QWidget* pTypePanel = (bValid && !m_model.bGroup) ? m_mapTypePanels.value(m_model.strType).data() : nullptr;   // 20261111 ZJH S1：此刻该露的专用面板（没有 = 空）
    const bool bTypeCards = bField && bValid && !m_model.bGroup && m_pTypeCards && m_model.strType == m_strTypeCardsType;
    m_pCardsHost->setVisible(bField && bValid && !bTypeCards && !pTypePanel);   // 20261104 ZJH P2b：卡片行（20261104 ZJH P3a：专用卡片露着时让位）
    if (m_pTypeCards) m_pTypeCards->setVisible(bTypeCards);      // 20261104 ZJH P3a：专用卡片
    // 20261111 ZJH S1：专用面板露着时占图像位，预览条 / 空状态让位（pTypePanel 见上）
    for (auto it = m_mapTypePanels.cbegin(); it != m_mapTypePanels.cend(); ++it) {   // 20261111 ZJH S1：逐个专用面板，只留该露的那一个
        if (it.value()) it.value()->setVisible(it.value() == pTypePanel);            // 20261111 ZJH S1：宿主先没了的跳过
    }
    if (pTypePanel && !m_bImageHiddenByPanel) {   // 20261111 ZJH S1：面板刚露出来：预览条与空状态让位
        if (m_pImage) m_pImage->hide();           // 20261111 ZJH S1：预览条先藏（这一类没有图可看）
        m_pImageHint->hide();                     // 20261111 ZJH S1：空状态也藏
        m_bImageHiddenByPanel = true;             // 20261111 ZJH S1：记下是我们藏的
    } else if (!pTypePanel && m_bImageHiddenByPanel) {   // 20261111 ZJH S1：面板走了：把让出的位置还回去
        if (m_pImage) m_pImage->show();           // 20261111 ZJH S1：有预览条就露预览条
        else m_pImageHint->show();                // 20261111 ZJH S1：没放预览条（用例 / 无头）露回空状态
        m_bImageHiddenByPanel = false;            // 20261111 ZJH S1：不再处于让位态
    }
    m_pReadouts->setVisible(bField && bValid);       // 20261104 ZJH P2b：图下读数
    // 20261104 ZJH P2b 的连接部件露藏（applyWiring）挪到下面卡片都建好、当场露出来之后：P2 评审第 2 条起列表模式要逐张卡片分「数据 / 触发」露藏
    // 20261011 ZJH Q2d 评审 B-M3：群组上的 × 删的是全部成员——提示说清（原来写「删除这个工具」）
    m_pBtnDelete->setToolTip(m_model.bGroup ? tr("删除群组「%1」和里面的 %2 个工具（Ctrl+Z 一步撤回）").arg(m_model.strNode).arg(m_model.lstMembers.size())
                                            : tr("删除这个工具"));
    auto* pName = static_cast<WsVertLabel*>(m_pNameTab);   // 20261011 ZJH 名称签（内部类没有 Q_OBJECT，不能 findChild）
    // 20261031 ZJH 名称签在才写字
    if (pName) {
        // 20261011 ZJH Q2d-T11：群组写「群组 · 名字」
        QString strDisplay = !bValid ? QString() : (m_model.bGroup ? tr("群组") : trTool(ToolCatalog::info(m_model.strType).strDisplay));
        // 20261021 ZJH Q17-P4：工具目录里没有的类型（装配工步）用注册表里工具自己的显示名
        if (bValid && !m_model.bGroup && m_pRegistry && ToolCatalog::info(m_model.strType).strDisplay == m_model.strType) {
            // 20261031 ZJH 注册表能建出这个工具就用它自己的显示名
            if (const std::unique_ptr<abi::ITool> pTool = m_pRegistry->create(m_model.strType)) strDisplay = trTool(pTool->displayName());
        }
        // 20261021 ZJH Q17 交测后用户 21:31：节点名里已经带着显示名（「拍照定位·目标」「形状匹配1」）时只写节点名，不写成「拍照定位 · 拍照定位·目标」
        const bool bNameHasDisplay = !strDisplay.isEmpty() && m_model.strNode.startsWith(strDisplay);
        pName->setText(bValid ? (bNameHasDisplay ? m_model.strNode : strDisplay + QStringLiteral(" · ") + m_model.strNode) : QString());   // i18n: skip（拼名字）
        pName->setVisible(bValid);  // 20261031 ZJH 没选工具时藏起
        // 20261028 ZJH P3-i：区块标题条跟着写「工具面板 · 名字」（没选工具只写「工具面板」）
        m_pHeader->setTitle(bValid ? tr("工具面板 · %1").arg(pName->text()) : tr("工具面板"));   // 20261028 ZJH 名称签上的字就是「显示名 · 节点名」
    }
    // 20261031 ZJH 选了工具：按模型摆页签与卡片
    if (bValid) {
        for (const WsParamTab& t : m_model.vecParams) {
            if (!bField) {   // 20261104 ZJH P2b：旧样子照旧
                (t.bTraining ? m_pTrainL : m_pParamL)->addWidget(makeParamTab(t), 0, Qt::AlignTop);   // 20261021 ZJH Q17-P1：区域 / 按钮进训练区
                continue;    // 20261104 ZJH 下一个
            }
            if (t.eKind == WsTabKind::Ref) continue;   // 20261104 ZJH P2b：检测排法——引用收进标题条那一句（点开能改连接），不上卡
            if (bTypeCards) continue;                  // 20261104 ZJH P3a：专用卡片露着：通用卡片不造（参数由专用卡片与整页右栏摆）
            if (pTypePanel) continue;                  // 20261111 ZJH S1：专用面板露着：通用卡片不造（参数在面板里）
            // 20261104 ZJH P2b：输入图做一张下拉卡；其余（含区域 / 按钮）都是卡片，按模型顺序进卡片行
            m_pCardsL->addWidget(t.eKind == WsTabKind::Image ? makeImageCard(t) : makeParamTab(t));
        }
        // 20261104 ZJH P2 评审第 6 条：检测排法里一张卡都没有的工具（判定：规则在右栏、连接收在标题那一句）——卡片行露一行次要色提示，
        // 让「右键加到卡片上」看得见；提示本身不接右键（交给卡片行，同空白处）。群组不能加参数：不露
        if (bField && !m_model.bGroup && !bTypeCards && !pTypePanel && m_pCardsL->count() == 0) {   // 20261104 ZJH P3a：专用卡片露着时不露这一行
            // 20261104 ZJH 有候选：说参数在右栏、右键这里能加；一个可调参数都没有：只说没有
            auto* pHint = new QLabel(m_model.vecMoreParams.isEmpty() ? tr("这个工具没有可调的参数")
                                                                     : tr("这个工具的参数都在右栏；右键这里可以把参数加到卡片上"), m_pCardsHost);
            pHint->setObjectName(QStringLiteral("wsCardsHint"));    // 20261104 ZJH 用例按名字找
            pHint->setContextMenuPolicy(Qt::NoContextMenu);         // 20261104 ZJH 右键交给卡片行（弹「加到卡片上」）
            applyFontRole(pHint, FontRole::Caption);                // 20261104 ZJH 辅助字号（次要字色在工作区样式表里按名字给，切主题跟着换）
            m_pCardsL->addWidget(pHint);                            // 20261104 ZJH 进卡片行（下次重建 clearRow 收走）
        }
        // 20261031 ZJH 结果页签靠下对齐（20261104 ZJH P2b：检测排法里它们是输出端口条，只在画布时露——照样建，露藏归 applyWiring）
        for (const WsResultTab& r : m_model.vecResults) m_pResultL->addWidget(makeResultTab(r), 0, Qt::AlignBottom);
        if (bField) {   // 20261104 ZJH P2b：图下大读数（前四项 + 老方案「+」加过的 + 开放了的，同结果页签那一份）
            for (const WsResultTab& r : m_model.vecResults) m_pReadoutsL->addWidget(makeReadout(r));
            for (const WsReadoutNote& n : m_model.vecNotes) m_pReadoutsL->addWidget(makeReadoutNote(n));   // 20261104 ZJH P3c：末尾的说明项（卡尺：可选的边、位置跟随谁）
        }
        for (const WsCard& c : m_model.vecPred) m_pPredL->addWidget(makeCard(c, true));  // 20261031 ZJH 前序卡片
        for (const WsCard& c : m_model.vecTrigIn) m_pTrigInL->addWidget(makeCard(c, true));      // 20261031 ZJH 输入触发卡片
        for (const WsCard& c : m_model.vecSucc) m_pSuccL->addWidget(makeCard(c, false));         // 20261031 ZJH 后续卡片
        for (const WsCard& c : m_model.vecTrigOut) m_pTrigOutL->addWidget(makeCard(c, false));   // 20261031 ZJH 输出触发卡片
        for (const WsCard& c : m_model.vecElseOut) m_pElseOutL->addWidget(makeCard(c, false));   // 20261011 ZJH Q2d：默认支的后续
        m_pBtnAddParam->setEnabled(!m_model.lstMoreParams.isEmpty());  // 20261031 ZJH 没有候选时参数加号灰掉
        m_pBtnAddResult->setEnabled(!m_model.lstMoreResults.isEmpty());  // 20261031 ZJH 没有候选时结果加号灰掉
        // 20261011 ZJH 输出触发页签：条件节点写「条件 ✓」（Q2d：与「默认 ⚡」并排，MERLIC 的两个分支触发器）
        if (auto* pLabel = m_pTrigOutTab->findChild<QLabel*>(QStringLiteral("wsTrigOutText"))) pLabel->setText(m_model.bCondition ? tr("条件") : tr("默认 触发器"));   // 20261028 ZJH P3-b：字里不再带 ✓ ⚡（按名字找：页签里还有图标标签）
        if (auto* pIcon = m_pTrigOutTab->findChild<QLabel*>(QStringLiteral("wsTrigOutIcon"))) setWsLabelIcon(pIcon, m_model.bCondition ? icons::kCheck : icons::kTrigger, m_model.bCondition ? IconTone::Ok : IconTone::Accent);   // 20261028 ZJH 条件：绿勾；其余：闪电
    }
    // 20261011 ZJH Q2d-T11：新页签与卡片当场露出来再量高度——加进已显示的父部件时 Qt 是排队显示的（_q_showIfNotHidden），
    // 量的那一刻它们还藏着、布局不算它们，各排高度量成一条滚动条那么矮（工作区露着时点工具，页签被裁掉；群组截图照出来的）
    for (QLayout* pRow : std::initializer_list<QLayout*>{m_pPredL, m_pTrigInL, m_pParamL, m_pTrainL, m_pResultL, m_pSuccL, m_pTrigOutL, m_pElseOutL, m_pCardsL, m_pReadoutsL}) {   // 20261104 ZJH P2b：加卡片行、读数
        // 20261031 ZJH 逐个部件
        for (int i = 0; i < pRow->count(); ++i) {
            if (QWidget* w = pRow->itemAt(i)->widget()) w->show();  // 20261031 ZJH 是部件就当场显示
        }
    }
    refreshInfo();  // 20261031 ZJH 重拼快速信息与状态栏
    refreshCalibHint();  // 20261102 ZJH P3-2：「未标定」提示跟着选中的工具（有没有像素结果）
    refreshFollow();     // 20261101 ZJH F2：标题旁「跟随：X」跟着选中的工具
    refreshInputLine();  // 20261104 ZJH P2b：标题条上「← 接在「X」后面」跟着选中的工具（检测排法才露）
    // 20261104 ZJH P2b：连接部件（前序 / 后续卡片行、放置区、触发页签、输出端口条）——卡片都露出来之后再摆（列表模式逐张藏数据卡片）；
    // 里面顺带按此刻露着的内容重算横向滚动区的高度（20261011 ZJH Q2b 评审 C3 那一段挪进 fitScrollHeights）
    applyWiring();
    QMetaObject::invokeMethod(this, qOverload<>(&QWidget::update), Qt::QueuedConnection);  // 20261031 ZJH 排队再重画一次，布局生效后弧线位置才准
}

// 20261011 ZJH Q2b 评审 C3：横向滚动区的高度按内容（加一条横向滚动条的高）——它们横向不报最小宽，纵向要撑出内容。
// 20261104 ZJH P2 评审第 2 条：从 rebuild 末尾抽出来——列表 / 画布切换时露着的卡片变了，也要重算（原来只在重建时算一次）
void ToolWorkspace::fitScrollHeights() {
    for (QScrollArea* pScroll : findChildren<QScrollArea*>()) {
        if (!pScroll->property("wsHScroll").toBool() || !pScroll->widget()) continue;  // 20261031 ZJH 只处理本类建的横向滚动区
        // 20261031 ZJH 高度定为内容高度加一条横向滚动条的高度
        pScroll->setFixedHeight(pScroll->widget()->sizeHint().height() + pScroll->horizontalScrollBar()->sizeHint().height());
    }
}

// 20261031 ZJH 建一个参数页签：本体按种类摆值与按钮，名字在下，右键给连接或收起、开放菜单
QWidget* ToolWorkspace::makeParamTab(const WsParamTab& t) {
    // 20261021 ZJH Q17 评审 B-F5：本体悬停 = 参数说明（键名 · 范围 · 缺省）+ 换行 + 操作说明（原来只有操作说明）
    const QString strHoverAll = t.strHover;
    // 20261031 ZJH 悬停文字：有参数说明时把操作说明接在后面
    auto fnHover = [strHoverAll](const QString& strOp) { return strHoverAll.isEmpty() ? strOp : strHoverAll + QStringLiteral("\n") + strOp; };
    auto* pBox = new QWidget(m_pPanel);  // 20261031 ZJH 页签框挂在面板上
    pBox->setObjectName(QStringLiteral("param:") + t.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.键」
    auto* pV = new QVBoxLayout(pBox);    // 20261031 ZJH 竖向：本体在上、名字在下
    pV->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
    pV->setSpacing(0);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(1)
    auto* pBody = new QFrame(pBox);          // 20261031 ZJH 页签本体
    pBody->setObjectName(QStringLiteral("wsTabBody"));  // 20261031 ZJH 本体的对象名，样式表按它画边框与标黄描边
    pBody->setProperty("unset", t.bUnset);   // 20261011 ZJH 必填没连上：标黄
    pBody->setProperty("tuned", tunedNow(t));   // 20261012 ZJH Q5-T6：取样 / 一键调优刚写过（期内重建照亮）
    m_mapTabBodies.insert(t.tabId(), pBody);    // 20261012 ZJH Q5-T6：高亮到期 / 新来时按它找本体
    auto* pH = new QHBoxLayout(pBody);          // 20261031 ZJH 本体里横排图标、值与按钮
    pH->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pH->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(3)
    const QString strKey = t.tabId();   // 20261011 ZJH 页签标识（回调都按它认页签）
    if (!t.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的页签前面一个主色小菱形（同 MERLIC 开放过的参数图标变绿），悬停说开放名
        QLabel* pMark = wsIconLabel(icons::kDiamond, IconTone::Accent, pBody);   // 20261028 ZJH P3-b：菱形图标（原 ◆ 字），强调色
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setToolTip(tr("配方参数「%1」（在步骤条「输出」那一页改名、改位号）").arg(t.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改（20261103 ZJH S1b：页挪进「输出」步骤页）
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在页签本体最左
    }
    // 20261031 ZJH 图像页签：只摆图像图标
    if (t.eKind == WsTabKind::Image) {
        pH->addWidget(wsIconLabel(icons::kImage, IconTone::Text, pBody));   // 20261028 ZJH P3-b：图像图标（原 🖼 字）
        // 20261031 ZJH 悬停说连着哪张图，没连时说没连
        pBody->setToolTip(t.strValue.isEmpty() ? tr("输入图：没连") : tr("输入图：%1").arg(t.strValue));
    } else if (t.eKind == WsTabKind::Ref) {  // 20261031 ZJH 引用页签
        const QString strShown = t.strValue.isEmpty() ? tr("（没连）") : t.strValue;                     // 20261031 ZJH 没连时显示没连
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原字前的 ↳）
        auto* pText = new QLabel(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 150), pBody);   // 20261028 ZJH P3-b：只剩值
        pText->setToolTip(strShown);  // 20261031 ZJH 悬停看全文
        pH->addWidget(pText);         // 20261031 ZJH 值放进本体
    } else if (t.eKind == WsTabKind::Enum) {  // 20261031 ZJH 下拉页签
        // 20261021 ZJH Q17-P1：下拉「↳ ‹ 文字 ›」——‹ › 步过选项，点值弹选项（MERLIC 文字型参数）
        // 20261102 ZJH P4-3（用户 11-01 现场走查第 3 条「一格格切，看不出是个列表」）：选项不多于 kEnumDropMax 个时只摆一颗带 ▾ 的下拉按钮
        //（单击弹出全部选项）；多于的照旧 ‹ ›，值上也带 ▾、单击弹列表
        const bool bDrop = enumIsDropdown(t);   // 20261102 ZJH 摆成下拉按钮
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        if (!bDrop) {                  // 20261102 ZJH 选项多：留 ‹（下拉按钮没有）
            auto* pDec = new QToolButton(pBody);  // 20261031 ZJH 上一项按钮
            pDec->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：左箭头图标（原 ‹ 字）
            pDec->setIconSize(QSize(kTabIconSide, kTabIconSide));                   // 20261028 ZJH 与页签里的标示图标同大
            // 20261028 ZJH P3-b2 评审：不给按钮单设提示——悬停冒泡到页签本体的详细说明（参数说明 + 操作提示）；读屏名照留
            pDec->setAccessibleName(tr("上一项"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
            pDec->setAutoRaise(true);             // 20261031 ZJH 扁平外观
            pH->addWidget(pDec);                  // 20261031 ZJH 左箭头
            connect(pDec, &QToolButton::clicked, this, [this, strKey] { stepParam(strKey, -1); });   // 20261031 ZJH 点左箭头换到上一项
        }
        auto* pVal = new QToolButton(pBody);  // 20261031 ZJH 中间的值按钮，点了弹选项
        pVal->setObjectName(QStringLiteral("wsValue"));  // 20261031 ZJH 对象名，用例按它找值控件
        pVal->setText(fontMetrics().elidedText(trTool(t.strValue), Qt::ElideRight, 140));  // 20261031 ZJH 显示当前选项文字，过长右侧省略
        pVal->setIcon(themedIcon(QString::fromLatin1(icons::kChevronDown)));   // 20261102 ZJH P4-3：▾ 图标：一看就知道能点开（同 PLC 通道下拉）
        pVal->setIconSize(QSize(kTabIconSide, kTabIconSide));                  // 20261102 ZJH 与页签里的标示图标同大
        pVal->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                // 20261102 ZJH ▾ + 字
        pVal->setProperty("chevron", true);              // 20261102 ZJH 带 ▾ 的标记（用例看）
        pVal->setAccessibleName(trTool(t.strValue));     // 20261102 ZJH 读屏名：当前选项全文
        pVal->setAutoRaise(true);                        // 20261031 ZJH 扁平外观
        pH->addWidget(pVal);                             // 20261031 ZJH 值
        if (!bDrop) {                                    // 20261102 ZJH 选项多：留 ›
            auto* pInc = new QToolButton(pBody);             // 20261031 ZJH 下一项按钮
            pInc->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：右箭头图标（原 › 字）
            pInc->setIconSize(QSize(kTabIconSide, kTabIconSide));                    // 20261028 ZJH 与页签里的标示图标同大
            // 20261028 ZJH P3-b2 评审：同上，悬停给页签的详细说明
            pInc->setAccessibleName(tr("下一项"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
            pInc->setAutoRaise(true);             // 20261031 ZJH 扁平外观
            pH->addWidget(pInc);                  // 20261031 ZJH 右箭头
            connect(pInc, &QToolButton::clicked, this, [this, strKey] { stepParam(strKey, 1); });   // 20261031 ZJH 点右箭头换到下一项
        }
        // 20261031 ZJH 点值时按此刻的模型弹选项菜单（20261102 ZJH P4-3：各项由 fillEnumMenu 摆，用例看的是同一份）
        connect(pVal, &QToolButton::clicked, this, [this, strKey, pVal] {
            QMenu menu(this);              // 20261031 ZJH 栈上建菜单
            fillEnumMenu(menu, strKey);    // 20261102 ZJH 按此刻的模型摆各项（页签没了 = 空）
            if (menu.isEmpty()) return;    // 20261031 ZJH 页签没了不弹
            menu.exec(pVal->mapToGlobal(QPoint(0, pVal->height())));      // 20261031 ZJH 在值按钮正下方弹出
        });
        // 20261021 ZJH Q17 评审 B-F5：带参数说明；20261102 ZJH P4-3：下拉按钮只说点一下选，选项多的另说箭头
        pBody->setToolTip(fnHover(bDrop ? tr("点一下，从全部选项里选") : tr("点左右箭头换一项；点值弹出全部选项")));
    } else if (t.eKind == WsTabKind::Bool) {              // 20261031 ZJH 开关页签
        // 20261021 ZJH Q17-P1：开关——点一下切换
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        auto* pVal = new QToolButton(pBody);  // 20261031 ZJH 值按钮，点一下切换
        pVal->setObjectName(QStringLiteral("wsValue"));                      // 20261031 ZJH 对象名，用例按它找值控件
        pVal->setCheckable(true);             // 20261031 ZJH 能按下
        pVal->setChecked(t.varValue.toBool());  // 20261031 ZJH 开着时显示为按下
        pVal->setText(t.strValue);                                                          // 20261028 ZJH P3-b：已译的开 / 关（勾挪到图标）
        if (t.varValue.toBool()) pVal->setIcon(themedIcon(QString::fromLatin1(icons::kCheck)));   // 20261028 ZJH 开着：勾图标（原字前的 ✓；按下的主色底上自动取白）
        pVal->setIconSize(QSize(kTabIconSide, kTabIconSide));                               // 20261028 ZJH 与页签里的标示图标同大
        pVal->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                            // 20261028 ZJH 图标 + 字（关着没图标就只有字）
        pVal->setAutoRaise(true);  // 20261031 ZJH 扁平外观
        pH->addWidget(pVal);       // 20261031 ZJH 放进本体
        const bool bNow = t.varValue.toBool();          // 20261031 ZJH 建页签时的开关状态
        // 20261031 ZJH 点了写相反的值
        connect(pVal, &QToolButton::clicked, this, [this, strKey, bNow] { setParam(strKey, !bNow); });
        pBody->setToolTip(fnHover(tr("点一下切换开 / 关")));   // 20261021 ZJH Q17 评审 B-F5
    } else if (t.eKind == WsTabKind::Text && isPlcChannelTab(t)) {   // 20261101 ZJH P2-1：PLC 读 / 写的「通道」
        // 20261101 ZJH 用户 11-01 现场走查：原来单击没反应、双击才出文本框手打通道名，没有通道时不知道去哪配——
        // 改成点一下弹下拉：方案 comm 段里能读写寄存器的通道，最后一项「新建 PLC 通道…」
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261101 ZJH 子项箭头图标（同别的页签）
        auto* pPick = new QToolButton(pBody);                                // 20261101 ZJH 值 = 一颗下拉按钮
        pPick->setObjectName(QStringLiteral("wsPlcChannel"));                // 20261101 ZJH 用例按名字找
        const QString strShown = plcChannelShown(t.varValue.toString(), channelChoicesFor(t));   // 20261101 ZJH 没选「点这里选」、方案里没有的标出来
        pPick->setText(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 200));           // 20261101 ZJH 长名字中间省略
        pPick->setIcon(themedIcon(QString::fromLatin1(icons::kChevronDown)));               // 20261101 ZJH 向下箭头：一看就知道能点开
        pPick->setIconSize(QSize(kTabIconSide, kTabIconSide));                              // 20261101 ZJH 与页签里的标示图标同大
        pPick->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                            // 20261101 ZJH 箭头 + 字
        pPick->setAutoRaise(true);                                                          // 20261101 ZJH 扁平外观
        pPick->setAccessibleName(strShown);                                                 // 20261101 ZJH 读屏名（全文，用例也读它）
        // 20261101 ZJH 点了在按钮正下方弹候选（按此刻的候选现算）
        connect(pPick, &QToolButton::clicked, this, [this, strKey, pPick] { showPlcChannelMenu(strKey, pPick->mapToGlobal(QPoint(0, pPick->height()))); });
        pH->addWidget(pPick);   // 20261101 ZJH 放进本体
        // 20261101 ZJH 悬停：参数说明 + 怎么选、没有怎么建（发送结果的通道界面上建不了：说去哪儿加）
        pBody->setToolTip(fnHover(isSendChannelTab(t) ? tr("点一下选能发报文的通道（文本 / ASCII）；没有要在方案文件的通信配置里加")
                                                      : tr("点一下选通道；方案里没有就选「新建 PLC 通道…」")));
    } else if (t.eKind == WsTabKind::Text && isPlcRowsTab(t)) {   // 20261101 ZJH P2-3：PLC 写的「输出分配表」
        // 20261101 ZJH 用户 11-01 现场走查：原来显示 JSON 原文 []、单击双击都没反应——改成摘要「N 项 · D起–D止」，点一下开表格编辑
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261101 ZJH 子项箭头图标
        auto* pOpen = new QToolButton(pBody);                                // 20261101 ZJH 值 = 一颗按钮（摘要）
        pOpen->setObjectName(QStringLiteral("wsPlcRows"));                   // 20261101 ZJH 用例按名字找
        pOpen->setText(fontMetrics().elidedText(t.strValue, Qt::ElideRight, 200));   // 20261101 ZJH 摘要（模型里已换成摘要，不露 JSON）
        pOpen->setIcon(themedIcon(QString::fromLatin1(icons::kTable)));              // 20261101 ZJH 表格图标：点开是表
        pOpen->setIconSize(QSize(kTabIconSide, kTabIconSide));                       // 20261101 ZJH 与页签里的标示图标同大
        pOpen->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                     // 20261101 ZJH 图标 + 字
        pOpen->setAutoRaise(true);                                                   // 20261101 ZJH 扁平外观
        pOpen->setAccessibleName(t.strValue);                                        // 20261101 ZJH 读屏名（全文，用例也读它）
        // 20261101 ZJH 点了推到这次点击处理之后再开表格（同文字 / 路径页签：模态框的嵌套事件循环里这颗按钮可能被重建删掉）
        connect(pOpen, &QToolButton::clicked, this, [this, strKey] {
            const QString strNodeAt = m_model.strNode;   // 20261101 ZJH 点击时显示的工具
            QTimer::singleShot(0, this, [this, strKey, strNodeAt] {   // 20261101 ZJH 下一拍再开
                if (!m_model.bValid || m_model.strNode != strNodeAt) return;   // 20261101 ZJH 那一拍之前换了工具：放弃
                openPlcRows(strKey);                                           // 20261101 ZJH 开表格
            });
        });
        pH->addWidget(pOpen);   // 20261101 ZJH 放进本体
        pBody->setToolTip(fnHover(tr("点一下打开表格：选要写的结果、格式、倍率")));   // 20261101 ZJH 悬停
    } else if (t.eKind == WsTabKind::Text) {            // 20261031 ZJH 文字页签
        // 20261021 ZJH Q17-P1：文字——双击输入（单行就地；多行 / JSON 表弹编辑框）
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        // 20261031 ZJH 空值显示空，多行内容压成一行显示
        const QString strShown = t.varValue.toString().isEmpty() ? tr("（空）") : t.varValue.toString().simplified();
        // 20261031 ZJH 显示文字过长右侧省略，双击可输入
        auto* pVal = new WsValueLabel(fontMetrics().elidedText(strShown, Qt::ElideRight, 150), pBody);
        pVal->setObjectName(QStringLiteral("wsValue"));                      // 20261031 ZJH 对象名，用例按它找值控件
        pVal->setMinimumWidth(36);              // 20261031 ZJH 留够最短宽度
        const QString strTabKey = strKey;       // 20261031 ZJH 拷出页签标识给回调用
        QPointer<QWidget> pBodyGuard = pBody;   // 20261021 ZJH 推迟一拍时页签可能已重建
        // 20261031 ZJH 双击时推迟一拍再开输入框
        pVal->fnEdit = [this, strTabKey, pBodyGuard] {
            // 20261029 ZJH 审核 P3b2：双击这一刻把目标抓下来（哪个工具；页签键 strTabKey 已抓）——推迟的那一拍只按抓下的目标找。
            // 原来那一拍按「此刻的模型」找同名页签：其间换了同类型的工具，框就开到新工具上、回车把字写进新工具
            const QString strNodeAt = m_model.strNode;   // 20261029 ZJH 双击时工作区显示的工具（群组是群组名，页签键里带成员名）
            // 20261021 ZJH Q17 评审 A-7：推到这次双击处理之后再开——多行弹框的嵌套事件循环里本页签可能被重建删掉，不能在它自己的处理函数里跑
            QTimer::singleShot(0, this, [this, strTabKey, pBodyGuard, strNodeAt] {
                if (!m_model.bValid || m_model.strNode != strNodeAt) return;   // 20261029 ZJH 那一拍之前换了工具（或没选了）：放弃这次输入
                const WsParamTab* pTab = paramTab(strTabKey);                   // 20261029 ZJH 同一工具里按抓下的键找
                if (!pTab || pTab->eKind != WsTabKind::Text) return;            // 20261029 ZJH 页签没了 / 不再是文字页签：放弃
                // 20261029 ZJH 那一拍之前同一工具重建过：双击的页签已藏起来等删，不拿它当锚（editTextValue 改找露着的那个）
                QWidget* pAnchor = (pBodyGuard && !pBodyGuard->isHidden()) ? pBodyGuard.data() : nullptr;
                editTextValue(*pTab, pAnchor);   // 20261029 ZJH 开框（单行就地、多行弹框）
            });
        };
        pH->addWidget(pVal);                     // 20261031 ZJH 放进本体
        // 20261031 ZJH 悬停：参数说明加双击的作用，引用格式再加右键选引用的说明
        pBody->setToolTip(fnHover(t.bMultiLine ? tr("双击打开编辑框") : tr("双击输入")) + (t.nRefFormat >= 0 ? QStringLiteral("\n") + tr("右键「选引用…」从上游工具里选") : QString()));
    } else if (t.eKind == WsTabKind::Path) {     // 20261031 ZJH 路径页签
        // 20261021 ZJH Q17-P1：文件 / 文件夹——点值弹选择框
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        const QString strPath = t.varValue.toString();                       // 20261031 ZJH 此刻的路径
        // 20261031 ZJH 没选时显示没选，否则只显示文件名
        const QString strShown = strPath.isEmpty() ? tr("（没选）") : QFileInfo(strPath).fileName();
        auto* pVal = new QToolButton(pBody);  // 20261031 ZJH 值按钮，点了弹选择框
        pVal->setObjectName(QStringLiteral("wsValue"));                      // 20261031 ZJH 对象名，用例按它找值控件
        pVal->setText(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 130));                            // 20261028 ZJH P3-b：只剩文件名（文件夹 / 文件挪到图标）
        pVal->setIcon(themedIcon(QString::fromLatin1(t.bFolder ? icons::kFolderOpen : icons::kFile)));      // 20261028 ZJH 选目录 / 文件图标（原 📁 📄 字）
        pVal->setIconSize(QSize(kTabIconSide, kTabIconSide));                                               // 20261028 ZJH 与页签里的标示图标同大
        pVal->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                                            // 20261028 ZJH 图标 + 字
        pVal->setAutoRaise(true);  // 20261031 ZJH 扁平外观
        pVal->setToolTip(strPath);  // 20261031 ZJH 悬停看完整路径
        const QString strTabKey = strKey;  // 20261031 ZJH 拷出页签标识给回调用
        // 20261031 ZJH 点值时推迟一拍再弹选择框
        connect(pVal, &QToolButton::clicked, this, [this, strTabKey] {
            // 20261029 ZJH 审核 P3b2：点击这一刻把目标抓下来（哪个工具；页签键 strTabKey 已抓）——推迟的那一拍只按抓下的目标找（同文字页签）。
            // 原来那一拍按「此刻的模型」找同名页签：其间换了同类型的工具，选文件框就弹给新工具、选了写进新工具
            const QString strNodeAt = m_model.strNode;   // 20261029 ZJH 点击时工作区显示的工具（群组是群组名，页签键里带成员名）
            // 20261021 ZJH Q17 评审 A-7：推到点击处理之后再开文件框（同文字）
            QTimer::singleShot(0, this, [this, strTabKey, strNodeAt] {
                if (!m_model.bValid || m_model.strNode != strNodeAt) return;   // 20261029 ZJH 那一拍之前换了工具（或没选了）：放弃
                const WsParamTab* pTab = paramTab(strTabKey);                   // 20261029 ZJH 同一工具里按抓下的键找
                if (!pTab || pTab->eKind != WsTabKind::Path) return;            // 20261029 ZJH 页签没了 / 不再是路径页签：放弃
                choosePath(*pTab);   // 20261029 ZJH 弹选文件 / 选文件夹框
            });
        });
        pH->addWidget(pVal);         // 20261031 ZJH 放进本体
        pBody->setToolTip(fnHover(tr("点值选择；右键可手输或清空")));   // 20261021 ZJH Q17 评审 B-F19
    } else if (t.eKind == WsTabKind::Roi || t.eKind == WsTabKind::Button) {  // 20261031 ZJH 区域与按钮页签，摆在训练区
        // 20261021 ZJH Q17-P1：训练区——区域「□ 区域名」点了进图上框选；按钮写按钮名、点了执行
        auto* pBtn = new QToolButton(pBody);
        pBtn->setObjectName(QStringLiteral("wsValue"));  // 20261031 ZJH 对象名，用例按它找值控件
        pBtn->setText(t.eKind == WsTabKind::Roi ? tr("在图上画") : trTool(t.strLabel));   // 20261028 ZJH P3-b：区域按钮的 □ 挪到图标
        if (t.eKind == WsTabKind::Roi) pBtn->setIcon(themedIcon(QString::fromLatin1(icons::kDrawOnImage)));   // 20261028 ZJH 区域：在图上画的图标（原 □ 字）
        pBtn->setIconSize(QSize(kTabIconSide, kTabIconSide));                              // 20261028 ZJH 与页签里的标示图标同大
        pBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                           // 20261028 ZJH 图标 + 字（按钮页签没图标就只有字）
        pBtn->setAutoRaise(true);  // 20261031 ZJH 扁平外观
        pBtn->setToolTip(t.strTip.isEmpty() ? QString() : trTool(t.strTip));              // 20261031 ZJH 有提示才设悬停
        const QString strTabKey = strKey;  // 20261031 ZJH 拷出页签标识给回调用
        // 20261031 ZJH 点了走训练区那条路
        connect(pBtn, &QToolButton::clicked, this, [this, strTabKey] { pressTraining(strTabKey); });
        pH->addWidget(pBtn);  // 20261031 ZJH 按钮放进页签本体
    } else {                  // 20261031 ZJH 数值页签
        // 20261011 ZJH 数值：「↳ ‹ 值 ›」——点 ‹ › 按步长加减，双击值直接输入
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        auto* pDec = new QToolButton(pBody);  // 20261031 ZJH 减一步按钮
        pDec->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：左箭头图标（原 ‹ 字）
        pDec->setIconSize(QSize(kTabIconSide, kTabIconSide));                   // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：同上
        pDec->setAccessibleName(tr("减一步"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pDec->setAutoRaise(true);             // 20261031 ZJH 扁平外观
        auto* pVal = new WsValueLabel(t.strValue, pBody);  // 20261031 ZJH 中间的值，双击可输入
        pVal->setMinimumWidth(36);            // 20261031 ZJH 值标签至少 36 像素宽
        if (!t.strSuffix.trimmed().isEmpty()) pVal->setText(t.strValue + t.strSuffix);   // 20261021 ZJH Q17 评审 B-F5：值带单位（双击输入时只取数字，见下）
        pVal->setAlignment(Qt::AlignCenter);     // 20261031 ZJH 值居中
        pVal->setToolTip(tr("双击输入"));            // 20261031 ZJH 悬停提示可双击输入
        const QString strNumText = t.strValue;   // 20261021 ZJH 输入框里只放数字（不带单位）
        pVal->fnEdit = [this, strKey, strNumText] { beginNumberEdit(strKey, strNumText); };   // 20261011 ZJH 双击值就地输入（不弹窗）
        auto* pInc = new QToolButton(pBody);     // 20261031 ZJH 加一步按钮
        pInc->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：右箭头图标（原 › 字）
        pInc->setIconSize(QSize(kTabIconSide, kTabIconSide));                    // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：同上
        pInc->setAccessibleName(tr("加一步"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pInc->setAutoRaise(true);             // 20261031 ZJH 扁平外观
        pH->addWidget(pDec);                  // 20261031 ZJH 左箭头
        pH->addWidget(pVal);                  // 20261031 ZJH 值
        pH->addWidget(pInc);                  // 20261031 ZJH 右箭头
        // 20261031 ZJH 点左箭头减一步
        connect(pDec, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, -1); });
        // 20261031 ZJH 点右箭头加一步
        connect(pInc, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, 1); });
        pBody->setToolTip(fnHover(tr("点左右箭头加减；双击值输入")));   // 20261021 ZJH Q17 评审 B-F5；20261028 ZJH P3-b：‹ › 字换成了箭头图标，说法跟着改
    }
    // 20261104 ZJH P2b：检测排法的卡片名字在上、控件在下（原型 .card 的 cl 行）；旧样子照旧本体在上、名字在下
    const bool bNameOnTop = fieldLayout();
    if (!bNameOnTop) pV->addWidget(pBody);  // 20261031 ZJH 页签本体放进页签框（20261104 ZJH 旧样子：先放本体）
    // 20261011 ZJH 名字写在页签下面；Q2d-T11：群组写「工具名.参数名」（MERLIC），长了省略、悬停看全名
    const QString strName = t.strOwner.isEmpty() ? trTool(t.strLabel) : t.strOwner + QLatin1Char('.') + trTool(t.strLabel);
    // 20261021 ZJH Q17-P1：按钮页签的名字已写在按钮上，下面写「训练参数」占位（与旁边的区域页签对齐）
    const QString strUnder = t.eKind == WsTabKind::Button ? tr("训练参数") : strName;
    // 20261031 ZJH 名字过长中间省略
    auto* pLabel = new QLabel(fontMetrics().elidedText(strUnder, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(t.strHover.isEmpty() ? strName : strName + QStringLiteral("\n") + t.strHover);   // 20261021 ZJH Q17 评审 B-F5：名字悬停带说明、范围、缺省
    pLabel->setAlignment(Qt::AlignHCenter);     // 20261031 ZJH 名字居中
    applyFontRole(pLabel, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：页签名报角色「辅助」（9 pt；原来正文 ×0.9）
    // 20261031 ZJH 不分层时名字单独一行；分方案和配方两层时，名字右边带小标（20261104 ZJH P2b：那一段抽成 wsNameRow，输入图卡共用）
    pV->addWidget(wsNameRow(pLabel, t.eScope, pBox));
    if (bNameOnTop) pV->addWidget(pBody);   // 20261104 ZJH P2b：检测排法的卡片——名字在上，本体放在名字下面
    if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) {   // 20261021 ZJH Q17-P1：只有连接器页签给连接菜单；其余可编辑页签走「收起 / 开放」菜单
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);            // 20261031 ZJH 页签框接自定义右键菜单
        // 20261031 ZJH 右键页签框弹连接菜单，坐标转成全局
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showSourceMenu(strKey, pBox->mapToGlobal(pt)); });
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);           // 20261031 ZJH 本体也接自定义右键菜单，弹的是同一个连接菜单
        // 20261031 ZJH 右键本体弹同一个连接菜单
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showSourceMenu(strKey, pBody->mapToGlobal(pt)); });
    } else {   // 20261015 ZJH Q13c-T3：数值页签原来没有右键菜单；现在给开放 / 取消开放
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 整个页签框（含名字）右键走自定义菜单
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showNumberMenu(strKey, pBox->mapToGlobal(pt)); });  // 20261015 ZJH 右键框：弹数值页签菜单（坐标转全局）
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 本体是子控件，自己也要设，否则右键不冒泡到框
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showNumberMenu(strKey, pBody->mapToGlobal(pt)); });  // 20261015 ZJH 右键本体：同一个菜单
    }
    if (!t.strExposed.isEmpty()) pLabel->setToolTip(tr("%1\n配方参数「%2」").arg(strName, t.strExposed));   // 20261015 ZJH Q13c-T3：名字的悬停带上开放名
    return pBox;  // 20261031 ZJH 返回建好的参数页签
}

// 20261031 ZJH 建一个结果页签：名字在上、可拖的本体在下，右键连接至
QWidget* ToolWorkspace::makeResultTab(const WsResultTab& r) {
    auto* pBox = new QWidget(m_pPanel);  // 20261031 ZJH 页签框挂在面板上
    pBox->setObjectName(QStringLiteral("result:") + r.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.字段」
    auto* pV = new QVBoxLayout(pBox);    // 20261031 ZJH 竖向：名字在上、本体在下
    pV->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
    pV->setSpacing(0);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(1)
    // 20261011 ZJH 名字写在页签上面；Q2d-T11：群组写「工具名.结果名」
    const QString strName = r.strOwner.isEmpty() ? trToolField(r.strLabel) : r.strOwner + QLatin1Char('.') + trToolField(r.strLabel);
    // 20261031 ZJH 名字过长中间省略
    auto* pLabel = new QLabel(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(strName);                // 20261031 ZJH 悬停看全名
    pLabel->setAlignment(Qt::AlignHCenter);     // 20261031 ZJH 名字居中
    applyFontRole(pLabel, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：页签名报角色「辅助」（9 pt；原来正文 ×0.9）
    pV->addWidget(pLabel);                      // 20261031 ZJH 名字放在上面
    auto* pBody = new WsDragFrame(m_model.strNode, r.tabId(), pBox);   // 20261011 ZJH 负载带页签标识（放下时按它弹候选）
    pBody->setObjectName(QStringLiteral("wsTabBody"));                 // 20261031 ZJH 本体的对象名，样式表按它画边框
    auto* pH = new QHBoxLayout(pBody);          // 20261031 ZJH 本体里横排图标与值
    pH->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    if (!r.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的结果页签前面一个主色小菱形（同参数页签）
        QLabel* pMark = wsIconLabel(icons::kDiamond, IconTone::Accent, pBody);   // 20261028 ZJH P3-b：菱形图标（原 ◆ 字），强调色
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setToolTip(tr("配方结果「%1」（在步骤条「输出」那一页改名、改位号）").arg(r.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改（20261103 ZJH S1b：页挪进「输出」步骤页）
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在结果值前面
        pLabel->setToolTip(tr("%1\n配方结果「%2」").arg(strName, r.strExposed));   // 20261015 ZJH 名字的悬停带上开放名
    }
    // 20261028 ZJH P3-b：图像结果只摆图像图标（原 🖼 字）；数值结果摆「输出」图标 + 值（原字前的 ↓）
    pH->addWidget(wsIconLabel(r.bImage ? icons::kImage : icons::kOutput, r.bImage ? IconTone::Text : IconTone::Dim, pBody));
    if (!r.bImage) {   // 20261028 ZJH 数值结果：值（空 = 占位横线）
        auto* pValue = new QLabel(r.strValue.isEmpty() ? QStringLiteral("—") : r.strValue, pBody);   // i18n: skip（值 / 占位）
        pValue->setObjectName(QStringLiteral("wsResultValue"));   // 20261104 ZJH P2 评审第 5 条：只有值变了时按名字找到它原地改字
        pH->addWidget(pValue);                                    // 20261104 ZJH 放进本体
    }
    pBody->setToolTip(tr("按住拖到底下的放置区，或右键「连接至…」接到后面工具的参数上"));  // 20261031 ZJH 悬停说明怎么接到后面的工具
    pV->addWidget(pBody);                 // 20261031 ZJH 本体放在名字下面
    const QString strField = r.tabId();   // 20261011 ZJH 页签标识
    pBody->setContextMenuPolicy(Qt::CustomContextMenu);       // 20261031 ZJH 本体接自定义右键菜单
    // 20261031 ZJH 右键本体弹连接至菜单，坐标转成全局
    connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strField](const QPoint& pt) { showTargetMenu(strField, pBody->mapToGlobal(pt)); });
    return pBox;  // 20261031 ZJH 返回建好的结果页签
}

// 20261031 ZJH 建一张卡片：前序上半写工具下半写结果名，后续上下颠倒，双击切到那个工具
QWidget* ToolWorkspace::makeCard(const WsCard& c, bool bPred) {
    auto* pCard = new WsCardFrame(this);  // 20261031 ZJH 能响应双击的卡片框
    pCard->setObjectName((bPred ? QStringLiteral("pred:") : QStringLiteral("succ:")) + c.strNode + QLatin1Char(':') + c.strTabKey);   // i18n: skip（对象名）
    pCard->setProperty("wsTrigger", c.eKind != ToolEdgeKind::Data);  // 20261031 ZJH 卡片上记下是不是不带数据的触发类连线，数据连线为假
    auto* pV = new QVBoxLayout(pCard);    // 20261031 ZJH 竖向：上下两半
    pV->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 不留边
    pV->setSpacing(0);                    // 20261031 ZJH 上下两半紧挨着
    const QString strTool = trTool(ToolCatalog::info(c.strType).strDisplay);   // 20261011 ZJH 类型显示名
    const QString strToolLine = strTool == c.strNode ? c.strNode : c.strNode + QStringLiteral(" · ") + strTool;   // i18n: skip（拼名字）
    auto* pTop = new QFrame(pCard);       // 20261031 ZJH 上半
    auto* pBottom = new QFrame(pCard);    // 20261031 ZJH 下半
    // 20261011 ZJH 前序：上半蓝底写工具、下半白底写结果名；后续：上下颠倒
    QFrame* pToolPart = bPred ? pTop : pBottom;
    QFrame* pTextPart = bPred ? pBottom : pTop;  // 20261031 ZJH 写结果名或参数名的那一半
    pToolPart->setObjectName(QStringLiteral("wsCardTop"));  // 20261031 ZJH 写工具的那一半，样式表给主色底、上沿圆角
    pTextPart->setObjectName(QStringLiteral("wsCardBottom"));                        // 20261031 ZJH 写名字的那一半，样式表给面板底色加细边框
    auto* pToolL = new QHBoxLayout(pToolPart);              // 20261031 ZJH 工具那一半的横向布局
    pToolL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 3, 8, 3)
    // 20261031 ZJH 工具名过长右侧省略
    auto* pToolLabel = new QLabel(fontMetrics().elidedText(strToolLine, Qt::ElideRight, 150), pToolPart);
    pToolLabel->setStyleSheet(QStringLiteral("color:%1;font-weight:bold;").arg(Theme::instance().tokens().colorOnAccent.name()));   // i18n: skip（样式）
    pToolL->addWidget(pToolLabel);  // 20261031 ZJH 放进工具那一半
    auto* pTextL = new QHBoxLayout(pTextPart);  // 20261031 ZJH 名字那一半的横向布局
    pTextL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 3, 8, 3)
    // 20261031 ZJH 结果名或参数名，过长右侧省略
    pTextL->addWidget(new QLabel(fontMetrics().elidedText(trToolField(c.strLabel), Qt::ElideRight, 150), pTextPart));
    pV->addWidget(pTop);                        // 20261031 ZJH 上半入卡片
    pV->addWidget(pBottom);                     // 20261031 ZJH 下半入卡片
    pCard->setToolTip(tr("双击切到「%1」").arg(c.strNode));  // 20261031 ZJH 悬停说明双击的作用
    const QString strNode = c.strNode;                 // 20261031 ZJH 拷出工具名给回调用
    pCard->fnActivated = [this, strNode] { activateCard(strNode); };  // 20261031 ZJH 双击时走与用例同一条路
    return pCard;  // 20261031 ZJH 返回建好的卡片
}

// 20261031 ZJH 按对象名找露着的页签部件，弧线端点与行内输入框都用它
QWidget* ToolWorkspace::tabWidgetFor(const QString& strKey, bool bParam) const {
    // 20261011 ZJH Q2d-T11：重建时旧页签只是藏起来等 deleteLater（clearRow），删掉之前同名的新旧两个都在——取没藏起来的那个。
    // 原来 findChild 先碰上的常是旧的：弧线落到面板左角、行内输入框开在藏着的页签上（群组页签重建前后同名，截图照出来的）
    const QString strName = (bParam ? QStringLiteral("param:") : QStringLiteral("result:")) + strKey;   // i18n: skip（对象名）
    // 20261031 ZJH 同名的可能新旧两个都在
    for (QWidget* w : m_pPanel->findChildren<QWidget*>(strName)) {
        if (!w->isHidden()) return w;   // 20261011 ZJH 没被 clearRow 藏起来的（工作区整个没显示时也算：看的是自己的藏起标志）
    }
    return nullptr;                     // 20261031 ZJH 没有露着的这个页签
}

// 20261031 ZJH 在卡片与页签之间的空隙里画弧线箭头
void ToolWorkspace::paintEvent(QPaintEvent* pEvent) {
    QWidget::paintEvent(pEvent);  // 20261031 ZJH 先交基类绘制，弧线画在它上面
    if (!m_model.bValid) return;  // 20261031 ZJH 没选工具不画
    QPainter p(this);             // 20261031 ZJH 在本部件上画
    p.setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 抗锯齿，弧线不起毛
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    const QRect rcPanel = m_pPanel->geometry();   // 20261011 ZJH 面板（本部件坐标）
    auto colorOf = [&t](const WsCard& c) {   // 20261011 ZJH 条件的两支橙（Q2d：默认支同）、触发灰、数据蓝
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) return t.colorWarnText;  // 20261031 ZJH 条件的两支用警示色
        return c.eKind == ToolEdgeKind::Trigger ? t.colorTextDim : t.colorPrimary;                       // 20261031 ZJH 触发用暗灰，数据用主色
    };
    // 20261011 ZJH 页签的横坐标（本部件坐标）；页签不在（基准 / 触发）落到名称签
    auto tabX = [&](const QString& strKey, bool bParam) -> double {
        QWidget* w = strKey.isEmpty() ? nullptr : tabWidgetFor(strKey, bParam);  // 20261031 ZJH 键为空时没有页签可落
        if (!w || !w->isVisible()) return rcPanel.left() + 14.0;                 // 20261031 ZJH 找不到或藏着的落到左缘名称签附近
        return w->mapTo(this, QPoint(w->width() / 2, 0)).x();                    // 20261031 ZJH 页签上沿中点的横坐标
    };
    // 20261031 ZJH 遍历所有前序与后续卡片
    for (QWidget* w : findChildren<QWidget*>()) {
        const QString strName = w->objectName();  // 20261031 ZJH 卡片的对象名带着工具名与页签键
        const bool bPred = strName.startsWith(QStringLiteral("pred:"));   // i18n: skip（对象名）
        const bool bSucc = strName.startsWith(QStringLiteral("succ:"));   // i18n: skip（对象名）
        if ((!bPred && !bSucc) || !w->isVisible()) continue;    // 20261031 ZJH 不是卡片或没显示的跳过
        const QString strRest = strName.mid(5);                 // 20261011 ZJH 「节点:页签键」
        const qsizetype nColon = strRest.lastIndexOf(QLatin1Char(':'));   // 20261031 ZJH 最后一个冒号分开工具名与页签键
        const QString strNode = strRest.left(nColon);                     // 20261031 ZJH 工具名
        const QString strTab = strRest.mid(nColon + 1);                   // 20261031 ZJH 页签键
        // 20261011 ZJH 找对应的卡片数据（线型与颜色）
        const QVector<WsCard>* pVecs[2] = {bPred ? &m_model.vecPred : &m_model.vecSucc, bPred ? &m_model.vecTrigIn : &m_model.vecTrigOut};
        const WsCard* pCard = nullptr;  // 20261031 ZJH 对上的卡片数据
        // 20261031 ZJH 在数据卡片与触发卡片两列里找
        for (const QVector<WsCard>* pv : pVecs) {
            // 20261031 ZJH 逐张比工具名与页签键
            for (const WsCard& c : *pv) {
                if (c.strNode == strNode && c.strTabKey == strTab) pCard = &c;  // 20261031 ZJH 对上了就记下
            }
        }
        bool bElseCard = false;   // 20261011 ZJH Q2d：默认支的后续卡片（连到「默认」页签）
        // 20261031 ZJH 后续里没找到时再找默认支
        if (!bPred && !pCard) {
            // 20261031 ZJH 逐张比工具名与页签键
            for (const WsCard& c : m_model.vecElseOut) {
                if (c.strNode == strNode && c.strTabKey == strTab) { pCard = &c; bElseCard = true; }  // 20261031 ZJH 对上了就记下并标成默认支
            }
        }
        if (!pCard) continue;  // 20261031 ZJH 找不到数据就不画
        const bool bTrig = pCard->eKind != ToolEdgeKind::Data;  // 20261031 ZJH 不带数据的连线画虚线
        const QRect rcCard(w->mapTo(this, QPoint(0, 0)), w->size());  // 20261031 ZJH 卡片在本部件里的矩形
        // 20261031 ZJH 前序卡片：从卡片下沿画到面板上沿
        if (bPred) {
            // 20261031 ZJH 触发卡片落到触发器页签中点，数据卡片落到对应参数页签
            const double dX = bTrig ? m_pTrigInTab->mapTo(this, QPoint(m_pTrigInTab->width() / 2, 0)).x() : tabX(strTab, true);
            // 20261031 ZJH 从卡片下沿中点画到面板上沿
            drawArc(p, QPointF(rcCard.center().x(), rcCard.bottom() + 1.0), QPointF(dX, rcPanel.top() - 1.0), colorOf(*pCard), bTrig);
        } else {  // 20261031 ZJH 后续卡片：从面板下沿画到卡片上沿
            QWidget* pOutTab = bElseCard ? m_pElseOutTab : m_pTrigOutTab;   // 20261011 ZJH Q2d：默认支连到「默认」页签
            // 20261031 ZJH 触发卡片出自输出触发页签，数据卡片出自对应结果页签
            const double dX = bTrig ? pOutTab->mapTo(this, QPoint(pOutTab->width() / 2, 0)).x() : tabX(strTab, false);
            // 20261031 ZJH 从面板下沿画到卡片上沿中点
            drawArc(p, QPointF(dX, rcPanel.bottom() + 1.0), QPointF(rcCard.center().x(), rcCard.top() - 1.0), colorOf(*pCard), bTrig);
        }
    }
}

// 20261031 ZJH 参数页签右键菜单：连接自候选、断开现有源，多图页签改给有序选择器
void ToolWorkspace::showSourceMenu(const QString& strKey, const QPoint& ptGlobal) {
    QMenu menu(this);                            // 20261031 ZJH 栈上建菜单
    if (!fillSourceMenu(menu, strKey)) return;   // 20261104 ZJH P2b：菜单本体挪进 fillSourceMenu（标题那一句的子菜单、用例看的同一份）；没有可弹的不弹
    if (fieldLayout() && !m_model.bGroup) {      // 20261104 ZJH P2b：检测排法的输入图卡右键——再给原参数「+」那一份候选
        menu.addSeparator();                              // 20261104 ZJH 与连接项隔开
        fillMoreParamsMenu(*menu.addMenu(tr("加到卡片上")));   // 20261104 ZJH 子菜单：按档分组、名 + 此刻的值
    }
    menu.exec(ptGlobal);  // 20261031 ZJH 弹出菜单
}

// 20261104 ZJH P2b：连接器的菜单本体（原 showSourceMenu 的身子原样搬来）：多张输入图给有序选择器；否则「连接自…」按源工具分组 + 每个在读的源一项「断开」
bool ToolWorkspace::fillSourceMenu(QMenu& menu, const QString& strKey) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：主干结构锁定，不出连接菜单
    if (!m_model.bValid || !m_pRegistry) return false;  // 20261031 ZJH 没选工具或没有注册表就没有候选
    // 20261021 ZJH Q17：多张输入图（层序有语义）不一项项连——给有序选择器（原来右栏的「选择…」）
    if (const WsParamTab* pMulti = paramTab(strKey); pMulti && pMulti->eKind == WsTabKind::Image && pMulti->bMultiKey) {
        // 20261031 ZJH 唯一一项：打开有序选择器
        menu.addAction(tr("按顺序选输入图…"), this, [this, strKey] { pickMultiImages(strKey); });
        return true;  // 20261031 ZJH 多图页签到此为止
    }
    QMenu* pFrom = menu.addMenu(tr("连接自…"));  // 20261031 ZJH 子菜单：按源工具分组列候选
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 源工具 → 子菜单
    QStringList lstOrder;           // 20261011 ZJH 源工具的出现顺序（候选已按拓扑序）
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strSrc = c.strNode, strField = c.strField;                    // 20261031 ZJH 拷出源工具与字段给菜单项用
        // 20261031 ZJH 字段为空表示整节点引用
        if (strField.isEmpty()) {
            pFrom->addAction(strSrc, this, [this, strKey, strSrc] { chooseSource(strKey, strSrc, QString()); });   // 20261011 ZJH 整节点引用：直接选工具
            continue;
        }
        // 20261031 ZJH 第一次见到这个源工具就建它的子菜单
        if (!mapSub.contains(strSrc)) {
            mapSub.insert(strSrc, new QMenu(strSrc, pFrom));  // 20261031 ZJH 子菜单挂在连接自下面
            lstOrder << strSrc;  // 20261031 ZJH 记下出现顺序
        }
        // 20261031 ZJH 子菜单里一项一个字段，有显示名用显示名，点了连上
        mapSub.value(strSrc)->addAction(trToolField(c.strDisplay.isEmpty() ? c.strField : c.strDisplay), this,
                                        [this, strKey, strSrc, strField] { chooseSource(strKey, strSrc, strField); });
    }
    for (const QString& s : lstOrder) pFrom->addMenu(mapSub.value(s));  // 20261031 ZJH 按出现顺序挂上各源工具的子菜单
    pFrom->setEnabled(!pFrom->isEmpty());  // 20261031 ZJH 没有候选时灰掉
    // 20261011 ZJH 断开：这个参数此刻读的每个源一项（输入图不给断开）
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref || t.strValue.isEmpty()) continue;  // 20261031 ZJH 只看这个引用页签，且它连着东西
        menu.addSeparator();  // 20261031 ZJH 与连接项隔开
        // 20261031 ZJH 它此刻引用的每个目标
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            const QString strSrc = tg.strNode;  // 20261031 ZJH 拷出源工具名给菜单项用
            // 20261031 ZJH 断开项，点了断开这个源
            menu.addAction(tr("断开「%1」").arg(strSrc), this, [this, strKey, strSrc] { chooseDisconnect(strKey, strSrc); });
        }
    }
    return true;   // 20261104 ZJH 有菜单可弹
}

// 20261031 ZJH 结果页签右键菜单：连接至候选、断开后面读它的参数、开放与收起
// 20261102 ZJH P3-3：菜单内容挪进 fillTargetMenu（用例看的与弹出来的是同一份）；bWithLimits = 带「设上下限…」（放置区弹出的连接候选不带）
void ToolWorkspace::showTargetMenu(const QString& strField, const QPoint& ptGlobal, bool bWithLimits) {
    QMenu menu(this);                                          // 20261102 ZJH 栈上建菜单
    if (!fillTargetMenu(menu, strField, bWithLimits)) return;  // 20261102 ZJH 没东西可弹：不弹
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出，选完或点空白才返回
}

// 20261102 ZJH P3-3：往菜单里摆结果页签的各项（原 showTargetMenu 的菜单内容原样搬来）；弹不出菜单交回假
bool ToolWorkspace::fillTargetMenu(QMenu& menu, const QString& strField, bool bWithLimits) {
    if (m_bAsmMode) {   // 20261021 ZJH Q17-P4：主干结构锁定，不出连接菜单（Q17 评审 B-F14：「+」加的结果页签照样能收起，同参数页签）
        const WsResultTab* pRes = findResultTab(m_model, strField);  // 20261031 ZJH 按标识找结果页签
        if (!pRes || !pRes->bExtra || !pRes->strExposed.isEmpty()) return false;  // 20261031 ZJH 不是加号加的或开放了的不能收，不弹
        // 20261031 ZJH 唯一一项：收起这个结果页签
        menu.addAction(tr("收起这个页签"), this, [this, strField] { collapseTab(strField, false); });
        return true;           // 20261031 ZJH 装配模式到此为止
    }
    if (!m_model.bValid || !m_pRegistry) return false;  // 20261031 ZJH 没选工具或没有注册表就没有候选
    QMenu* pTo = menu.addMenu(tr("连接至…"));        // 20261031 ZJH 子菜单：按目标工具分组列候选
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 目标工具 → 子菜单
    QStringList lstOrder;           // 20261031 ZJH 目标工具的出现顺序
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strNode = t.strNode, strKey = t.strKey;  // 20261031 ZJH 拷出目标工具与参数键给菜单项用
        // 20261031 ZJH 第一次见到这个目标工具就建它的子菜单
        if (!mapSub.contains(strNode)) {
            mapSub.insert(strNode, new QMenu(strNode, pTo));   // 20261031 ZJH 子菜单挂在连接至下面
            lstOrder << strNode;  // 20261031 ZJH 记下出现顺序
        }
        // 20261031 ZJH 子菜单里一项一个参数，点了连上
        mapSub.value(strNode)->addAction(trTool(t.strKeyLabel), this, [this, strField, strNode, strKey] { chooseTarget(strField, strNode, strKey); });
    }
    for (const QString& s : lstOrder) pTo->addMenu(mapSub.value(s));  // 20261031 ZJH 按出现顺序挂上各目标工具的子菜单
    pTo->setEnabled(!pTo->isEmpty());  // 20261031 ZJH 没有候选时灰掉
    // 20261011 ZJH 断开：后面读这个结果的每个参数一项
    bool bSep = false;
    // 20261031 ZJH 后续卡片里读这个结果的参数
    for (const WsCard& c : m_model.vecSucc) {
        if (c.strTabKey != strField || c.strOtherKey.isEmpty()) continue;  // 20261031 ZJH 不是这个结果或没有参数键的跳过
        if (!bSep) { menu.addSeparator(); bSep = true; }                   // 20261031 ZJH 第一次加断开项前先隔开
        const QString strNode = c.strNode, strKey = c.strOtherKey, strSelf = ownerOrSelf(m_model, c.strOwner);   // 20261011 ZJH Q2d-T11：群组 = 成员
        // 20261031 ZJH 断开项，点了让那个参数不再读本结果
        menu.addAction(tr("断开「%1」的「%2」").arg(strNode, trTool(c.strLabel)), this, [this, strNode, strKey, strSelf] { emit disconnectRequested(strNode, strKey, strSelf); });
    }
    // 20261102 ZJH P3-3（用户 11-01 现场走查第 10 条「判定入口难找」）：数值结果直达上下限总表的这一项（切页、选中、进下限格编辑）
    const WsResultTab* pLimRes = findResultTab(m_model, strField);   // 20261102 ZJH 这个结果页签
    if (bWithLimits && pLimRes && !pLimRes->bImage) {                 // 20261102 ZJH 图像结果没有上下限；放置区弹出的连接候选不带
        menu.addSeparator();   // 20261102 ZJH 与连接 / 断开隔开
        menu.addAction(tr("设上下限…"), this, [this, strField] { requestLimits(strField); });   // 20261102 ZJH 与用例同一条路
        // 20261110 ZJH P3 一键进 CPK：紧挨「设上下限…」——能加的出「加入 CPK 统计」，已加过的出灰着的「已加入 CPK 统计」（不重复加）
        if (m_fnCpkState) {
            const CpkQuickState eCpk = m_fnCpkState(ownerOrSelf(m_model, pLimRes->strOwner), pLimRes->strField);   // 20261110 ZJH P3：此刻的状态（草稿名 → 宿主换方案名）
            if (eCpk == CpkQuickState::CanAdd) menu.addAction(tr("加入 CPK 统计"), this, [this, strField] { requestCpkAdd(strField); });   // 20261110 ZJH P3：与用例同一条路
            else if (eCpk == CpkQuickState::Added) menu.addAction(tr("已加入 CPK 统计"))->setEnabled(false);   // 20261110 ZJH P3：已加入：灰着只作提示
            // 20261111 ZJH 工具刚插进来还没同步进方案：置灰并说明（同步完这一项自动恢复可点；点不了，requestCpkAdd 也只认 CanAdd）
            else if (eCpk == CpkQuickState::NotSynced) menu.addAction(tr("加入 CPK 统计（稍等，工具还没同步）"))->setEnabled(false);
        }
    }
    addExposeActions(menu, strField, false);   // 20261015 ZJH Q13c-T3：「设为配方结果」/「取消开放」
    for (const WsResultTab& r : m_model.vecResults) {   // 20261021 ZJH Q17-P1：「+」加的（没开放的）能收起
        if (r.tabId() != strField || !r.bExtra || !r.strExposed.isEmpty()) continue;  // 20261031 ZJH 只看这个结果页签，且是加号加的没开放的
        menu.addSeparator();                   // 20261031 ZJH 与前面的项隔开
        // 20261031 ZJH 点了收起这个结果页签
        menu.addAction(tr("收起这个页签"), this, [this, strField] { collapseTab(strField, false); });
    }
    return true;   // 20261102 ZJH 有菜单可弹
}

// 20261015 ZJH Q13c-T3：数值页签的右键菜单——只有开放 / 取消开放（改值点 ‹ › 或双击）
void ToolWorkspace::showNumberMenu(const QString& strKey, const QPoint& ptGlobal) {
    QMenu menu(this);  // 20261015 ZJH 栈上菜单：exec 返回即销毁
    if (!fillNumberMenu(menu, strKey)) return;   // 20261104 ZJH P2b：菜单本体挪进 fillNumberMenu（用例看的同一份）；什么都不能做就不弹空菜单
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出
}

// 20261104 ZJH P2b：可编辑页签 / 卡片右键的菜单本体（原 showNumberMenu 的身子原样搬来）；检测排法另加「加到卡片上」（原参数「+」那一份候选）
bool ToolWorkspace::fillNumberMenu(QMenu& menu, const QString& strKey) {
    if (!m_model.bValid || !m_pRegistry) return false;   // 20261015 ZJH 没选工具 / 没注册表：不弹
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->eKind == WsTabKind::Path) {   // 20261021 ZJH Q17 评审 B-F19：路径能手输、能清空
        // 20261031 ZJH 路径页签：手输，排到下一轮事件循环再弹输入框
        menu.addAction(tr("输入路径…"), this, [this, strKey] { QTimer::singleShot(0, this, [this, strKey] { typePath(strKey); }); });
        // 20261031 ZJH 有值时给清空项
        if (!pTab->varValue.toString().isEmpty()) menu.addAction(tr("清空"), this, [this, strKey] { setParam(strKey, QString()); });
    }
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->eKind == WsTabKind::Text && pTab->nRefFormat >= 0) {   // 20261021 ZJH Q17 评审 B-F3：引用格式的文字
        // 20261031 ZJH 引用格式的文字页签：排到下一轮事件循环再弹引用选择器
        menu.addAction(tr("选引用…"), this, [this, strKey] { QTimer::singleShot(0, this, [this, strKey] { pickRef(strKey); }); });
    }
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->bExtra && pTab->strExposed.isEmpty()) {   // 20261021 ZJH Q17-P1：「+」加的（没开放的）能收起
        // 20261031 ZJH 点了收起这个参数页签
        menu.addAction(tr("收起这个页签"), this, [this, strKey] { collapseTab(strKey, true); });
    }
    addExposeActions(menu, strKey, true);  // 20261015 ZJH 按参数页签加「设为配方参数」/「取消开放」
    // 20261104 ZJH P2b（设计 §4 P2「「+」菜单退役」）：检测排法没有「+」——卡片右键给同一份候选（按档分组、名 + 此刻的值；点一项 = 原来在「+」里点它）
    if (fieldLayout() && !m_model.bGroup) {
        if (!menu.isEmpty()) menu.addSeparator();               // 20261104 ZJH 与前面的项隔开
        fillMoreParamsMenu(*menu.addMenu(tr("加到卡片上")));     // 20261104 ZJH 子菜单
    }
    return !menu.isEmpty();   // 20261021 ZJH 训练区页签：什么都不能做就不弹空菜单
}

// 20261021 ZJH Q17-P1：档的界面文字（模型里是插件原文写法）
static QString wsTierText(const QString& strTier) {
    if (strTier == QStringLiteral("现场")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "现场");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("判定")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "判定");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("专家")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "专家");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("显示")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "显示");   // i18n: skip（左边是模型里的档名键）
    return strTier;  // 20261031 ZJH 认不出的档原样返回
}

// 20261021 ZJH Q17-P1：参数「+」菜单——按档分组（现场 → 判定 → 专家 → 显示），每项「中文名⇥此刻的值」
void ToolWorkspace::showMoreParamsMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;  // 20261031 ZJH 没选工具不弹
    QMenu menu(this);  // 20261031 ZJH 栈上建菜单
    fillMoreParamsMenu(menu);   // 20261104 ZJH P2b：各项挪进 fillMoreParamsMenu（检测排法卡片右键「加到卡片上」用同一份）
    menu.exec(ptGlobal);  // 20261031 ZJH 弹出菜单
}

// 20261104 ZJH P2b：参数「+」那一份候选（原 showMoreParamsMenu 的身子原样搬来）——按档分组（现场 → 判定 → 专家 → 显示），每项「中文名⇥此刻的值」
void ToolWorkspace::fillMoreParamsMenu(QMenu& menu) {
    QString strTier;   // 20261021 ZJH 当前分组
    // 20261031 ZJH 候选项已按档排好，逐项加
    for (const WsMoreItem& it : m_model.vecMoreParams) {
        if (it.strTier != strTier) {   // 20261021 ZJH 换组：加组标题
            strTier = it.strTier;      // 20261031 ZJH 记下新的一组
            menu.addSection(wsTierText(strTier));  // 20261031 ZJH 加组标题
        }
        const QString strKey = it.strKey;          // 20261031 ZJH 拷出键给菜单项用
        const QString strText = trTool(it.strLabel) + (it.strValue.isEmpty() ? QString() : QStringLiteral("\t") + trTool(it.strValue));   // i18n: skip（值写在右列）
        menu.addAction(strText, this, [this, strKey] { addParamTab(strKey); });  // 20261031 ZJH 点了加这个参数页签
    }
    if (menu.isEmpty()) menu.addAction(tr("（没有别的参数）"))->setEnabled(false);       // 20261031 ZJH 一项都没有时给一句灰项说明
}

// 20261104 ZJH P2b：结果「+」那一份候选（检测排法读数右键「加一项读数」）——每项写显示名（界面语言；原「+」写的是字段名），点了 = 原来在「+」里点它
void ToolWorkspace::fillMoreResultsMenu(QMenu& menu) {
    const vision::FlowNode* pNode = m_flow.node(m_model.strNode);   // 20261104 ZJH 选中的工具（取类型认显示名）
    const QVector<abi::FieldDesc> vecFields = (pNode && m_pRegistry) ? m_pRegistry->outputFields(pNode->strType) : QVector<abi::FieldDesc>();   // 20261104 ZJH 它的输出字段
    for (const QString& strField : m_model.lstMoreResults) {   // 20261104 ZJH 逐个候选
        QString strText = strField;                             // 20261104 ZJH 缺省写字段名
        for (const abi::FieldDesc& fd : vecFields) {            // 20261104 ZJH 找显示名
            if (fd.strName == strField && !fd.strDisplay.isEmpty()) strText = trToolField(fd.strDisplay);   // 20261104 ZJH 有就用（界面语言）
        }
        menu.addAction(strText, this, [this, strField] { addResultTab(strField); });   // 20261104 ZJH 点了 = 结果「+」里选它
    }
    if (menu.isEmpty()) menu.addAction(tr("（没有别的结果）"))->setEnabled(false);   // 20261104 ZJH 一项都没有时给一句灰项说明（同结果「+」）
}

// 20261021 ZJH Q17-P1：文字页签的输入——单行盖在页签上就地输入（回车 / 失焦提交，Esc 不提交）；多行 / JSON 表弹编辑框
void ToolWorkspace::editTextValue(const WsParamTab& tIn, QWidget* pAnchor) {
    const WsParamTab t = tIn;   // 20261021 ZJH Q17 评审 A-1：拷一份——对话框的嵌套事件循环里模型可能被重给，引用会悬空
    const QString strKey = t.tabId();  // 20261031 ZJH 页签标识，开框时找页签部件用
    // 20261029 ZJH 审核 A8-1：打开这一刻把目标抓下来（工具 / 成员名、参数键）——框关了之后只写它，不按那时的模型重新解析（期间可能换了工具）
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 写到哪个工具（群组里是成员）
    const QString strKeyT = t.strKey;                             // 20261029 ZJH 写哪个参数键
    // 20261031 ZJH 多行或表格内容：弹编辑框
    if (t.bMultiLine) {
        QDialog dlg(this);  // 20261031 ZJH 栈上建对话框
        dlg.setWindowTitle(trTool(t.strLabel));                   // 20261031 ZJH 标题是参数名
        auto* pL = new QVBoxLayout(&dlg);  // 20261031 ZJH 竖向布局
        auto* pEdit = new QPlainTextEdit(t.varValue.toString(), &dlg);  // 20261031 ZJH 多行编辑框，初值为此刻的值
        pEdit->setMinimumSize(420, 220);   // 20261031 ZJH 留够编辑区大小
        pL->addWidget(pEdit);              // 20261031 ZJH 编辑框入布局
        // 20261031 ZJH 确定与取消按钮
        auto* pBtns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        pBtns->button(QDialogButtonBox::Ok)->setText(tr("确定"));         // 20261021 ZJH Q17 评审 B-F18：进程没装 Qt 译文，标准按钮是英文
        pBtns->button(QDialogButtonBox::Cancel)->setText(tr("取消"));     // 20261031 ZJH 取消按钮文字
        connect(pBtns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);  // 20261031 ZJH 确定即接受
        connect(pBtns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);  // 20261031 ZJH 取消即拒绝
        pL->addWidget(pBtns);  // 20261031 ZJH 按钮行入布局
        // 20261021 ZJH 没改不发（不推空撤销）；20261029 ZJH 审核 A8-1：写打开时抓下的目标（同 setParam 文字页签那一支）
        if (dlg.exec() == QDialog::Accepted && pEdit->toPlainText() != t.varValue.toString()) emit paramEdited(strNodeT, strKeyT, pEdit->toPlainText());
        return;           // 20261031 ZJH 多行分支到此为止
    }
    cancelNumberEdit();   // 20261021 ZJH 同时只开一个（与数值的行内输入共用一个槽：输入期间推迟重建）
    // 20261029 ZJH 审核 P3b2：先收旧框、再定锚——收旧框时补做推迟的重建会把锚页签藏起来等删（同 beginNumberEdit），
    // 原来先定锚再收旧框，新框挂在藏起来的旧页签上看不见；锚被藏了就改找重建后露着的同名页签
    QWidget* pTab = (pAnchor && !pAnchor->isHidden()) ? pAnchor : tabWidgetFor(strKey, true);
    if (!pTab) return;   // 20261029 ZJH 没有露着的这个页签：不开框
    auto* pEdit = new WsInlineEdit(t.varValue.toString(), pTab);   // 20261021 ZJH Q17 评审：Esc 不提交
    pEdit->fnEscape = [this] { cancelNumberEdit(); };              // 20261031 ZJH Esc 时关掉、不提交
    const QString strOld = t.varValue.toString();   // 20261021 ZJH 原值：没改不发
    pEdit->setGeometry(pTab->rect());               // 20261031 ZJH 输入框盖满整个页签
    pEdit->selectAll();  // 20261031 ZJH 全选，打字即替换
    pEdit->show();       // 20261031 ZJH 显示输入框
    pEdit->setFocus(Qt::OtherFocusReason);              // 20261031 ZJH 拿到焦点，可以直接打字
    m_pNumberEdit = pEdit;  // 20261031 ZJH 记下开着的输入框，与数值输入共用
    // 20261031 ZJH 回车或失焦时提交，只写开框时抓下的目标
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strNodeT, strKeyT, strOld] {
        if (pEdit->property("done").toBool()) return;   // 20261021 ZJH 回车之后失焦还会再来一次
        pEdit->setProperty("done", true);               // 20261031 ZJH 标记已处理，后来的那次直接返回
        const QString strText = pEdit->text();          // 20261031 ZJH 输入框里的文字
        pEdit->hide();         // 20261031 ZJH 先藏起来
        pEdit->deleteLater();  // 20261031 ZJH 排着删，不在它自己的信号里删
        // 20261021 ZJH Q17 评审 B-F13：没改不发（不推一条空撤销）；20261029 ZJH 审核 A8-1：写开框时抓下的目标
        if (strText != strOld) emit paramEdited(strNodeT, strKeyT, strText);
        finishNumberEditing();  // 20261031 ZJH 输入收尾，补做推迟的重建
    });
}

// 20261021 ZJH Q17-P1：路径页签——弹选文件 / 选文件夹框，选了才写
void ToolWorkspace::choosePath(const WsParamTab& tIn) {
    const WsParamTab t = tIn;   // 20261021 ZJH Q17 评审 A-1：拷一份——文件框的嵌套事件循环里模型可能被重给（自动重跑、调优作业、模板页写参数），原引用会悬空
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 审核 A8-1：打开这一刻抓下写到哪个工具（框里期间可能换了工具）
    const QString strNow = t.varValue.toString();                  // 20261031 ZJH 此刻的路径，文件框从这里打开
    const QString strTitle = tr("选择%1").arg(trTool(t.strLabel));   // 20261021 ZJH Q17 评审 B-F18
    // 20261031 ZJH 文件夹类型弹选文件夹框，否则按过滤器弹选文件框
    const QString strPicked = t.bFolder ? QFileDialog::getExistingDirectory(this, strTitle, strNow)
                                        : QFileDialog::getOpenFileName(this, strTitle, strNow, trTool(t.strFileFilter));
    if (!strPicked.isEmpty() && strPicked != strNow) emit paramEdited(strNodeT, t.strKey, strPicked);   // 20261021 ZJH 只用拷贝；没改不发；20261029 ZJH 写抓下的目标
}

// 20261031 ZJH 路径页签手输：弹输入框，可以写变量
void ToolWorkspace::typePath(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);                 // 20261031 ZJH 按标识找参数页签
    if (!pTab || pTab->eKind != WsTabKind::Path) return;         // 20261031 ZJH 不是路径页签不弹
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份（输入框的嵌套事件循环）
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 审核 A8-1：打开这一刻抓下写到哪个工具（框里期间可能换了工具）
    bool bOk = false;             // 20261031 ZJH 用户是否按了确定
    // 20261031 ZJH 弹单行输入框，初值为此刻的路径
    const QString strNew = QInputDialog::getText(this, trTool(t.strLabel), tr("路径（可写 ${变量}；相对路径按方案目录解释）"), QLineEdit::Normal, t.varValue.toString(), &bOk);
    if (bOk && strNew != t.varValue.toString()) emit paramEdited(strNodeT, t.strKey, strNew.trimmed());   // 20261021 ZJH 取消 / 没改：不发；20261029 ZJH 写抓下的目标
}

// 20261031 ZJH 文字页签是引用时弹引用选择器，选了才写
void ToolWorkspace::pickRef(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);                // 20261031 ZJH 按标识找参数页签
    if (!pTab || pTab->nRefFormat < 0 || !m_pRegistry) return;  // 20261031 ZJH 不是引用格式或没有注册表就不弹
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份（选择器的嵌套事件循环）
    const QString strNode = ownerOrSelf(m_model, t.strOwner);   // 20261021 ZJH 群组里写到成员
    QString strNew;  // 20261031 ZJH 选择器给回的新引用
    // 20261104 ZJH P2 评审第 3 条：候选与弹框抽成 wsPickRef（整页右栏的行用同一份）；取消 / 没改：不写
    if (!wsPickRef(this, m_flow, *m_pRegistry, strNode, t, &strNew)) return;
    emit paramEdited(strNode, t.strKey, strNew);   // 20261021 ZJH 编辑器写之前过引用闸
}

// 20261104 ZJH P2 评审第 3 条：引用格式文字参数的「选引用…」（原 ToolWorkspace::pickRef 的身子原样搬来，口径见头文件）
bool wsPickRef(QWidget* pParent, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const WsParamTab& t, QString* pOut) {
    if (t.nRefFormat < 0 || !pOut) return false;             // 20261104 ZJH 不是引用格式 / 没处交回：不弹
    const vision::FlowNode* pSelf = flow.node(strNode);       // 20261031 ZJH 写到的那个工具，取它的类型与参数
    const auto eFmt = static_cast<vision::NodeRefFormat>(t.nRefFormat);  // 20261031 ZJH 引用格式
    const bool bFields = eFmt == vision::NodeRefFormat::FieldRef || eFmt == vision::NodeRefFormat::Template;   // 20261021 ZJH 要列字段的格式
    // 20261021 ZJH 候选按「这个参数要什么」收（同属性面板：模板不列多值与图，判定只列数值标量）
    const vision::RefNeed eNeed = pSelf ? vision::refNeedOf(pSelf->strType, t.strKey, pSelf->params, &registry) : vision::RefNeed::Scalar;
    // 20261031 ZJH 要列字段的格式才收字段候选
    const QVector<FieldCand> vecFields = bFields ? fieldCandidates(flow, registry, strNode, eNeed) : QVector<FieldCand>();
    QString strNew;  // 20261031 ZJH 选择器给回的新引用
    if (!pickNodeRef(pParent, trTool(t.strLabel), t.nRefFormat, upstreamNodes(flow, strNode), vecFields, {}, t.varValue.toString(), &strNew)) return false;   // 20261021 ZJH 取消
    if (strNew == t.varValue.toString()) return false;   // 20261021 ZJH 没改
    *pOut = strNew;   // 20261104 ZJH 交回新值
    return true;      // 20261104 ZJH 选了、变了
}

// 20261031 ZJH 按标识找参数页签，没有返回空指针
const WsParamTab* ToolWorkspace::paramTab(const QString& strTabId) const {
    // 20261031 ZJH 逐个比标识
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() == strTabId) return &t;  // 20261031 ZJH 找到即返回它的地址
    }
    return nullptr;  // 20261031 ZJH 没有这个页签
}

// 20261031 ZJH 数值或下拉页签点一下左右箭头，别的种类返回假
bool ToolWorkspace::stepParam(const QString& strKey, int nDir) {
    const WsParamTab* pTab = paramTab(strKey);  // 20261031 ZJH 按标识找参数页签
    if (!pTab) return false;                    // 20261031 ZJH 没有这个页签
    if (pTab->eKind == WsTabKind::Number) return stepNumber(strKey, nDir);                       // 20261031 ZJH 数值页签走数值步进
    if (pTab->eKind != WsTabKind::Enum || pTab->lstEnumValues.isEmpty()) return false;           // 20261031 ZJH 只剩下拉页签能步进，没有选项也不行
    if (enumIsDropdown(*pTab)) return false;   // 20261102 ZJH P4-3：摆成下拉按钮的没有 ‹ ›（用例口与界面同口径：点不到的箭头不算）
    const int nNow = static_cast<int>(pTab->lstEnumValues.indexOf(pTab->varValue.toString()));   // 20261021 ZJH 没找到 = -1（按第一项之前算）
    const int nNew = std::clamp(nNow + nDir, 0, static_cast<int>(pTab->lstEnumValues.size()) - 1);   // 20261021 ZJH 到头不绕回（同数值到范围边上停住）
    if (nNew == nNow) return true;   // 20261021 ZJH 已在头 / 尾：不发
    const QString strNodeC = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
    const QVariant varC = pTab->lstEnumRaw.value(nNew, pTab->lstEnumValues[nNew]);   // 20261021 ZJH Q17 评审 A-5：规格原值（整数枚举写整数）
    emit paramEdited(strNodeC, strKeyC, varC);  // 20261031 ZJH 交给编辑器写，可撤销
    return true;  // 20261031 ZJH 已交
}

// 20261031 ZJH 按页签种类写一个值，数值、下拉、开关、文字、路径都认，种类不对或值不合法返回假
bool ToolWorkspace::setParam(const QString& strKey, const QVariant& value) {
    const WsParamTab* pTab = paramTab(strKey);                      // 20261031 ZJH 按标识找参数页签
    if (!pTab) return false;  // 20261031 ZJH 没有这个页签
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);   // 20261021 ZJH 群组写到成员
    const QString strKeyC = pTab->strKey;                            // 20261021 ZJH 先拷：发信号之后 pTab 可能随旧模型没了
    // 20261031 ZJH 按页签种类分别处理
    switch (pTab->eKind) {
    case WsTabKind::Number: {  // 20261031 ZJH 数值页签
        bool bOk = false;      // 20261031 ZJH 是否转得成数
        const double dValue = value.toDouble(&bOk);   // 20261021 ZJH 数值页签：转成数
        return bOk && editNumber(strKey, dValue);     // 20261031 ZJH 转得成才走数值输入那条路
    }
    case WsTabKind::Enum: {           // 20261031 ZJH 下拉页签
        const int nIdx = static_cast<int>(pTab->lstEnumValues.indexOf(value.toString()));   // 20261021 ZJH 第几个选项
        if (nIdx < 0) return false;   // 20261021 ZJH 不是选项之一
        if (pTab->lstEnumOff.contains(value.toString())) return false;   // 20261111 ZJH 灰掉的选项不能再选（当前值已是它时不经这里、也就不改）
        const QVariant varC = pTab->lstEnumRaw.value(nIdx, value.toString());   // 20261021 ZJH Q17 评审 A-5：规格原值（整数枚举写整数）
        emit paramEdited(strNode, strKeyC, varC);  // 20261031 ZJH 交给编辑器写，可撤销
        return true;                  // 20261031 ZJH 已交
    }
    case WsTabKind::Bool:             // 20261031 ZJH 开关页签
        emit paramEdited(strNode, strKeyC, value.toBool());  // 20261031 ZJH 按真假写
        return true;                  // 20261031 ZJH 已交
    case WsTabKind::Text:             // 20261031 ZJH 文字页签
    case WsTabKind::Path:             // 20261031 ZJH 路径页签
        emit paramEdited(strNode, strKeyC, value.toString());  // 20261031 ZJH 按文字写
        return true;    // 20261031 ZJH 已交
    default:            // 20261031 ZJH 其余种类
        return false;   // 20261021 ZJH 图像 / 引用走连接菜单；区域 / 按钮走训练区
    }
}

// 20261031 ZJH 训练区点一下：区域进图上框选，按钮交宿主执行
bool ToolWorkspace::pressTraining(const QString& strKey) {
    const WsParamTab* pTab = paramTab(strKey);  // 20261031 ZJH 按标识找参数页签
    if (!pTab || !pTab->bTraining) return false;  // 20261031 ZJH 不是训练区的页签返回假
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
    if (pTab->eKind == WsTabKind::Roi) emit roiRequested(strNode, strKeyC);                 // 20261031 ZJH 区域页签：请求图上框选
    else emit buttonRequested(strNode, strKeyC);  // 20261031 ZJH 按钮页签：请求执行训练、编辑掩模等
    return true;  // 20261031 ZJH 已交
}

// 20261031 ZJH 右键收起加号加出来的页签，缺省露的与开放了的不能收
bool ToolWorkspace::collapseTab(const QString& strKey, bool bParam) {
    if (bParam) {  // 20261031 ZJH 参数页签
        const WsParamTab* pTab = paramTab(strKey);  // 20261031 ZJH 按标识找参数页签
        if (!pTab || !pTab->bExtra || !pTab->strExposed.isEmpty()) return false;   // 20261021 ZJH 缺省露的 / 开放了的不能收
        const QString strNodeC = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
        emit extraParamRemoved(strNodeC, strKeyC);  // 20261031 ZJH 通知编辑器从加号页签表里去掉
        return true;  // 20261031 ZJH 已交
    }
    // 20261031 ZJH 结果页签：按标识找
    for (const WsResultTab& r : m_model.vecResults) {
        if (r.tabId() != strKey || !r.bExtra || !r.strExposed.isEmpty()) continue;           // 20261031 ZJH 标识不对、不是加号加的或开放了的都跳过
        const QString strNodeC = ownerOrSelf(m_model, r.strOwner), strFieldC = r.strField;   // 20261021 ZJH 先拷（同上）
        emit extraResultRemoved(strNodeC, strFieldC);  // 20261031 ZJH 通知编辑器从加号结果表里去掉
        return true;  // 20261031 ZJH 已交
    }
    return false;     // 20261031 ZJH 没有可收起的这个页签
}

// 20261031 ZJH 用例口：训练区页签的标识，按显示顺序
QStringList ToolWorkspace::trainingTabKeys() const {
    QStringList lst;  // 20261031 ZJH 收集标识
    // 20261031 ZJH 逐个参数页签
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.bTraining) lst << t.tabId();  // 20261031 ZJH 只收训练区的
    }
    return lst;  // 20261031 ZJH 返回标识表
}

// 20261031 ZJH 往说明栏挂一页，挂过的只改标题
void ToolWorkspace::addSidePage(QWidget* pPage, const QString& strTitle) {
    if (!pPage) return;  // 20261031 ZJH 空页不挂
    const int nIdx = m_pSideTabs->indexOf(pPage);  // 20261031 ZJH 说明栏里有没有这一页
    if (nIdx >= 0) {   // 20261021 ZJH 挂过的：只改标题
        m_pSideTabs->setTabText(nIdx, strTitle);   // 20261031 ZJH 改标题
        return;        // 20261031 ZJH 不重复挂
    }
    m_pSideTabs->addTab(pPage, strTitle);   // 20261021 ZJH 换父到说明栏（宿主之后不再动它的父子关系）
}

// 20261031 ZJH 说明栏某一页露不露，没挂过的不做事
void ToolWorkspace::setSidePageShown(QWidget* pPage, bool bShown) {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;  // 20261031 ZJH 这一页的序号，没挂为负
    if (nIdx < 0) return;  // 20261031 ZJH 没挂过
    m_pSideTabs->setTabVisible(nIdx, bShown);                   // 20261031 ZJH 显示或隐藏这一页的页签
    // 20261021 ZJH 藏的正是当前页：回快速信息（20261103 ZJH S1a：按页认，前面可能插了「最近一次」）
    if (!bShown && m_pSideTabs->currentIndex() == nIdx) m_pSideTabs->setCurrentWidget(m_pInfoPage);
}

// 20261031 ZJH 切到说明栏的某一页，藏着的页不切
void ToolWorkspace::showSidePage(QWidget* pPage) {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;  // 20261031 ZJH 这一页的序号，没挂为负
    if (nIdx < 0 || !m_pSideTabs->isTabVisible(nIdx)) return;   // 20261031 ZJH 没挂过或藏着就不切
    if (!m_bSideOut && !m_bInfoOpen) m_pBtnInfo->click();   // 20261021 ZJH 收着：先展开（20261103 ZJH S1a：交给宿主时一直露着，没有收 / 展开）
    m_pSideTabs->setCurrentIndex(nIdx);      // 20261031 ZJH 切过去
}

// 20261103 ZJH S1a：说明栏交给宿主 / 收回。交出去：藏收 / 展开钮（说明栏不在工作区里了），宿主随后 addWidget 换父、show；
// 收回：插回分割器右边、两边宽还原、按原来的收 / 展开露藏。只动父子关系与露藏，页签内容、当前页一概不碰
void ToolWorkspace::setSideHandedOut(bool bOut) {
    if (bOut == m_bSideOut) return;   // 20261103 ZJH 没变：不动（反复摆不抖）
    m_bSideOut = bOut;                // 20261103 ZJH 记下此刻在哪
    // 20261104 ZJH P2a：工具说明、「未标定」提示、「还没选工具」三样交出去时在整页右栏上块、收回时回快速信息页——当场按新位置重摆这三样
    m_pEmptyHint->setVisible(!m_model.bValid && !m_bSideOut);   // 20261104 ZJH 还没选工具
    refreshInfo();                    // 20261104 ZJH 工具说明那一行
    refreshCalibHint();               // 20261104 ZJH 未标定提示
    if (bOut) {                       // 20261103 ZJH 交出去
        m_lstSplitSizes = m_pSideSplit->sizes();   // 20261103 ZJH 记下两边的宽（收回时还原）
        m_pBtnInfo->hide();                        // 20261103 ZJH 收 / 展开钮藏起：说明栏摆在宿主那里，一直露着
        m_pSideTabs->setVisible(true);             // 20261103 ZJH 人收起过也重新露（宿主换父后它自己再 show 一次）
        return;                                    // 20261103 ZJH 换父交给宿主
    }
    m_pSideSplit->insertWidget(1, m_pSideTabs);    // 20261103 ZJH 收回：换父回分割器右边（宿主布局里那一项随换父自动摘掉）
    if (m_lstSplitSizes.size() == 2) m_pSideSplit->setSizes(m_lstSplitSizes);   // 20261103 ZJH 两边宽还原
    m_pBtnInfo->show();                            // 20261103 ZJH 收 / 展开钮回来
    m_pSideTabs->setVisible(m_bInfoOpen);          // 20261103 ZJH 照人原来的收 / 展开
}

// 20261103 ZJH S1a：挂在最前一页（整页右栏的「最近一次」）；挂过的只改标题
void ToolWorkspace::insertLeadSidePage(QWidget* pPage, const QString& strTitle) {
    if (!pPage) return;                             // 20261103 ZJH 空页不挂
    const int nIdx = m_pSideTabs->indexOf(pPage);   // 20261103 ZJH 挂过没有
    if (nIdx >= 0) {                                // 20261103 ZJH 挂过：只改标题
        m_pSideTabs->setTabText(nIdx, strTitle);    // 20261103 ZJH 改标题
        return;                                     // 20261103 ZJH 不重复挂
    }
    m_pSideTabs->insertTab(0, pPage, strTitle);     // 20261103 ZJH 换父到说明栏、排在最前（当前页不变：页签条插在前面时自己往后挪下标）
    m_pLeadPage = pPage;                            // 20261103 ZJH 记下（没选工具时不切走的那一页）
}

// 20261031 ZJH 用例口：说明栏某一页露着没有
bool ToolWorkspace::sidePageShown(QWidget* pPage) const {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;  // 20261031 ZJH 这一页的序号，没挂为负
    return nIdx >= 0 && m_pSideTabs->isTabVisible(nIdx);        // 20261031 ZJH 挂过且露着才为真
}

// 20261031 ZJH 用例口：说明栏露着的页标题，按顺序
QStringList ToolWorkspace::sidePageTitles() const {
    QStringList lst;  // 20261031 ZJH 收集标题
    // 20261031 ZJH 逐页看
    for (int i = 0; i < m_pSideTabs->count(); ++i) {
        if (m_pSideTabs->isTabVisible(i)) lst << m_pSideTabs->tabText(i);  // 20261031 ZJH 露着的才收
    }
    return lst;  // 20261031 ZJH 返回标题表
}

// 20261031 ZJH 用例口：参数页签上显示的值文字
QString ToolWorkspace::paramTabText(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);  // 20261031 ZJH 按标识找参数页签
    return pTab ? pTab->strValue : QString();   // 20261031 ZJH 没有这个页签返回空
}

// 20261104 ZJH P2a：开放项的菜单本体（原 addExposeActions 的后半段抽出来，工作区页签与整页右栏的行共用；字仍挂在 ToolWorkspace 的翻译上下文里）
void addWsExposeActions(QMenu& menu, QObject* pCtx, const QString& strExposed, const QString& strWhy, bool bParam,
                        const std::function<void()>& fnExpose, const std::function<void()>& fnUnexpose) {
    if (!menu.isEmpty()) menu.addSeparator();   // 20261015 ZJH 与连接类的菜单项隔开
    if (!strExposed.isEmpty()) {   // 20261015 ZJH 已开放：给取消
        // 20261015 ZJH 点了发取消开放请求，由控制器入撤销栈
        menu.addAction(QCoreApplication::translate("quartz::ui::ToolWorkspace", "取消开放「%1」").arg(strExposed), pCtx, [fnUnexpose] { if (fnUnexpose) fnUnexpose(); });
        return;  // 20261015 ZJH 已开放就只给取消这一项
    }
    // 20261015 ZJH 按页签种类给开放项，点了发开放请求
    QAction* pAct = menu.addAction(bParam ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "设为配方参数") : QCoreApplication::translate("quartz::ui::ToolWorkspace", "设为配方结果"),
                                   pCtx, [fnExpose] { if (fnExpose) fnExpose(); });
    if (!strWhy.isEmpty()) {   // 20261015 ZJH 不能开放：灰着，原因写在悬停与状态提示里
        pAct->setEnabled(false);  // 20261015 ZJH 灰掉：看得见但点不了，让人知道有这功能
        pAct->setText(QCoreApplication::translate("quartz::ui::ToolWorkspace", "%1（%2）").arg(pAct->text(), strWhy));  // 20261015 ZJH 原因直接拼在菜单项文字后面，不用再悬停找
    }
}

// 20261104 ZJH P2a：为什么不能开放（原 exposeRefusal 的判定本体抽出来，工作区页签与整页右栏的行共用）
QString wsExposeRefusal(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const QString& strNode, const QString& strRef, bool bParam) {
    if (!pRegistry) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "这个页签不在了");   // 20261104 ZJH 没注册表：同原来「页签不在」那一句
    const vision::FlowNode* pNode = flow.node(strNode);   // 20261015 ZJH 工具（有效流程）
    if (!pNode) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "工具「%1」不在流程里").arg(strNode);  // 20261015 ZJH 工具刚被删：说清是哪个
    if (bParam && pNode->paramLocked(strRef)) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "这个参数锁定，不能开放");   // 20261015 ZJH 装配主干锁着的（R6）
    QString strWhyNot;   // 20261015 ZJH 不能开放的原因（R4 对应表）
    // 20261015 ZJH 按工具类型与键查能开放成哪些 PLC 类型；一种都没有时 strWhyNot 带原因
    const QVector<vision::ExposeType> vecTypes = vision::exposeTypesFor(bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result,
                                                                        pNode->strType, strRef, *pRegistry, &strWhyNot);  // 20261015 ZJH 续行：工具类型、键、登记表、原因出参
    return vecTypes.isEmpty() ? strWhyNot : QString();   // 20261015 ZJH 能开放成至少一种类型 = 没有原因
}

// 20261015 ZJH Q13c-T3：往菜单里加开放项——已开放：「取消开放「名字」」；没开放：「设为配方参数 / 结果」（不能开放时灰着、原因写在菜单项上）
void ToolWorkspace::addExposeActions(QMenu& menu, const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具（群组 = 成员）与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return;   // 20261015 ZJH 页签不在：不加
    const QString strExposed = tabExposedName(strTabId, bParam);   // 20261015 ZJH 此刻的开放名
    const QString strWhy = strExposed.isEmpty() ? exposeRefusal(strTabId, bParam) : QString();   // 20261015 ZJH 不能开放的原因（已开放时给的是取消，不用算）
    // 20261104 ZJH P2a：菜单本体与整页右栏共用（点了发开放 / 取消开放请求，由控制器入撤销栈）
    addWsExposeActions(menu, this, strExposed, strWhy, bParam, [this, strNode, strRef, bParam] { emit exposeRequested(strNode, strRef, bParam); },
                       [this, strNode, strRef, bParam] { emit unexposeRequested(strNode, strRef, bParam); });
}

// 20261015 ZJH Q13c-T3：页签标识 → 它对应的工具名与键（参数键 / 结果字段名）；群组页签给成员名
// 返回: true = 找到页签并填好两个出参; false = 页签不在（出参不动）
bool ToolWorkspace::tabTarget(const QString& strTabId, bool bParam, QString* pNode, QString* pRef) const {
    if (!m_model.bValid) return false;   // 20261015 ZJH 没选工具
    if (bParam) {   // 20261015 ZJH 参数页签：按标识找
        for (const WsParamTab& t : m_model.vecParams) {  // 20261015 ZJH 逐个参数页签比标识
            if (t.tabId() != strTabId) continue;  // 20261015 ZJH 不是这一个：看下一个
            *pNode = t.strOwner.isEmpty() ? m_model.strNode : t.strOwner;   // 20261015 ZJH 群组里是成员
            *pRef = t.strKey;  // 20261015 ZJH 引用 = 参数键
            return true;  // 20261015 ZJH 找到了
        }
        return false;   // 20261015 ZJH 页签不在
    }
    for (const WsResultTab& r : m_model.vecResults) {   // 20261015 ZJH 结果页签
        if (r.tabId() != strTabId) continue;  // 20261015 ZJH 不是这一个：看下一个
        *pNode = r.strOwner.isEmpty() ? m_model.strNode : r.strOwner;  // 20261015 ZJH 群组里是成员，普通工具是自己
        *pRef = r.strField;  // 20261015 ZJH 引用 = 结果字段名
        return true;  // 20261015 ZJH 找到了
    }
    return false;   // 20261015 ZJH 页签不在
}

// 20261015 ZJH Q13c-T3：页签此刻的开放名（空 = 没开放或页签不在）
QString ToolWorkspace::tabExposedName(const QString& strTabId, bool bParam) const {
    if (bParam) {  // 20261015 ZJH 参数页签：在参数页签里找
        for (const WsParamTab& t : m_model.vecParams) {  // 20261015 ZJH 逐个比标识
            if (t.tabId() == strTabId) return t.strExposed;   // 20261015 ZJH 参数页签的开放名
        }
        return QString();   // 20261015 ZJH 页签不在
    }
    for (const WsResultTab& r : m_model.vecResults) {  // 20261015 ZJH 结果页签：在结果页签里找
        if (r.tabId() == strTabId) return r.strExposed;   // 20261015 ZJH 结果页签的开放名
    }
    return QString();   // 20261015 ZJH 页签不在
}

// 20261015 ZJH Q13c-T3：这个页签为什么不能开放（空 = 能开放，或已开放给的是取消）；菜单灰项与 exposeTab 共用这一个判定
QString ToolWorkspace::exposeRefusal(const QString& strTabId, bool bParam) const {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!m_pRegistry || !tabTarget(strTabId, bParam, &strNode, &strRef)) return tr("这个页签不在了");  // 20261015 ZJH 没注册表或页签已被重建掉
    return wsExposeRefusal(m_flow, m_pRegistry, strNode, strRef, bParam);   // 20261104 ZJH P2a：判定本体与整页右栏共用
}

// 20261015 ZJH Q13c-T3：按页签开放（与右键菜单项同一条判定与信号；界面用例不弹菜单直接调它）
// 返回: true = 已发开放请求; false = 菜单里本来就没有可点的这一项
bool ToolWorkspace::exposeTab(const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return false;           // 20261015 ZJH 页签不在
    if (!tabExposedName(strTabId, bParam).isEmpty()) return false;               // 20261015 ZJH 已开放：菜单里没有这一项
    if (!exposeRefusal(strTabId, bParam).isEmpty()) return false;                // 20261015 ZJH 灰着：点不了
    emit exposeRequested(strNode, strRef, bParam);                               // 20261015 ZJH 与菜单项同一条路
    return true;  // 20261015 ZJH 请求已发出（成没成由控制器决定）
}

// 20261015 ZJH Q13c-T3：按页签取消开放（同 exposeTab，走取消那一项）
// 返回: true = 已发取消请求; false = 页签不在或本来没开放
bool ToolWorkspace::unexposeTab(const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return false;   // 20261015 ZJH 页签不在
    if (tabExposedName(strTabId, bParam).isEmpty()) return false;        // 20261015 ZJH 没开放：菜单里没有这一项
    emit unexposeRequested(strNode, strRef, bParam);                     // 20261015 ZJH 与菜单项同一条路
    return true;  // 20261015 ZJH 请求已发出
}

// 20261031 ZJH 输入触发器页签的右键菜单：加触发候选与断开现有触发
void ToolWorkspace::showTriggerInMenu(const QPoint& ptGlobal) {
    QMenu menu(this);                       // 20261031 ZJH 栈上建菜单，关了即销毁
    if (!fillTriggerInMenu(menu)) return;   // 20261104 ZJH P2 评审第 2 条：菜单本体挪进 fillTriggerInMenu（用例看的同一份）；没选工具不弹
    menu.exec(ptGlobal);                    // 20261031 ZJH 弹出菜单
}

// 20261104 ZJH 输入「触发器」页签的菜单本体（原 showTriggerInMenu 的身子原样搬来）：加触发（候选）+ 每条现有触发一项「断开」（条件门灰着说去哪改）
bool ToolWorkspace::fillTriggerInMenu(QMenu& menu) {
    if (!m_model.bValid) return false;  // 20261031 ZJH 没选工具不弹
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发（MERLIC 同）
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);  // 20261031 ZJH 灰项说明为什么不能加
        return true;          // 20261031 ZJH 群组到此为止
    }
    QMenu* pAdd = menu.addMenu(tr("加触发：等它跑完"));  // 20261031 ZJH 子菜单：从候选里选一个源
    // 20261031 ZJH 每个能连进来的源一项，点了加触发
    for (const QString& strSrc : triggerSources(m_flow, m_model.strNode)) pAdd->addAction(strSrc, this, [this, strSrc] { addTriggerFrom(strSrc); });
    pAdd->setEnabled(!pAdd->isEmpty());          // 20261031 ZJH 没有候选时子菜单灰掉
    if (!m_model.vecTrigIn.isEmpty()) menu.addSeparator();  // 20261031 ZJH 下面列现有触发，先隔开
    // 20261031 ZJH 每条现有输入触发一项
    for (const WsCard& c : m_model.vecTrigIn) {
        const QString strSrc = c.strNode;                   // 20261031 ZJH 拷出源工具名给菜单项用
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) {  // 20261031 ZJH 来自条件的门不是触发
            // 20261011 ZJH Q2b 评审 I4：条件门不是触发——拆它等于这个工具每件都跑；在条件工具上改（Q2d：默认支同）
            menu.addAction(tr("条件门「%1」：在条件工具上改").arg(strSrc))->setEnabled(false);
            continue;
        }
        // 20261031 ZJH 普通触发给断开项
        menu.addAction(tr("断开触发「%1」").arg(strSrc), this, [this, strSrc] { removeTriggerFrom(strSrc); });
    }
    return true;   // 20261104 ZJH 有菜单可弹
}

// 20261104 ZJH P2 评审第 2 条 用例看：输入「触发器」页签右键菜单各项（与弹出来的同一份）
QStringList ToolWorkspace::triggerInMenuTexts() {
    QMenu menu;                                       // 20261104 ZJH 不弹，只摆
    if (!fillTriggerInMenu(menu)) return QStringList();   // 20261104 ZJH 弹不出：空
    QStringList lst;                                  // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {            // 20261104 ZJH 逐项（子菜单是一项，字是它的标题）
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261031 ZJH 输出触发器页签的右键菜单：让别的工具等本工具跑完，或断开
void ToolWorkspace::showTriggerOutMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;  // 20261031 ZJH 没选工具不弹
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发
        QMenu menu(this);   // 20261031 ZJH 栈上建菜单
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);  // 20261031 ZJH 灰项说明为什么不能加
        menu.exec(ptGlobal);    // 20261031 ZJH 弹出菜单
        return;                 // 20261031 ZJH 群组到此为止
    }
    if (m_model.bCondition) {   // 20261011 ZJH Q2d：条件工具的这个页签是「条件」支
        showBranchMenu(false, ptGlobal);  // 20261031 ZJH 交给分支菜单，条件支
        return;                 // 20261031 ZJH 分支菜单处理完了
    }
    QMenu menu(this);           // 20261031 ZJH 栈上建菜单
    QMenu* pAdd = menu.addMenu(tr("触发：让它等这个跑完"));  // 20261031 ZJH 子菜单：选一个让它等本工具的目标
    // 20261011 ZJH 候选 = 把本工具列为触发候选的那些工具（连上不成环、还没直接连着）
    for (const vision::FlowNode& n : m_flow.nodes) {
        // 20261031 ZJH 跳过本工具自己与不能把本工具当触发源的工具
        if (n.strName == m_model.strNode || !triggerSources(m_flow, n.strName).contains(m_model.strNode)) continue;
        const QString strTarget = n.strName, strSelf = m_model.strNode;  // 20261031 ZJH 拷出名字给菜单项用
        // 20261031 ZJH 点了请求加一条从本工具到目标的触发
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget] { emit triggerAddRequested(strSelf, strTarget); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());  // 20261031 ZJH 没有候选时子菜单灰掉
    if (!m_model.vecTrigOut.isEmpty()) menu.addSeparator();  // 20261031 ZJH 下面列现有输出触发，先隔开
    // 20261031 ZJH 每条现有输出触发一项
    for (const WsCard& c : m_model.vecTrigOut) {
        const QString strTarget = c.strNode, strSelf = m_model.strNode;  // 20261031 ZJH 拷出名字给菜单项用
        // 20261031 ZJH 断开项，点了请求去掉这条触发
        menu.addAction(tr("断开触发「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit triggerRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);  // 20261031 ZJH 弹出菜单
}

// 20261031 ZJH 条件工具的分支页签菜单：成立或默认支连到谁、断开哪一个
void ToolWorkspace::showBranchMenu(bool bElse, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_model.bCondition) return;  // 20261031 ZJH 不是条件工具不弹
    QMenu menu(this);  // 20261031 ZJH 栈上建菜单
    const QString strSelf = m_model.strNode;   // 20261011 ZJH 条件工具
    QMenu* pAdd = menu.addMenu(bElse ? tr("不成立或出错时跑…") : tr("条件成立时跑…"));  // 20261031 ZJH 子菜单：按是哪一支写标题
    // 20261031 ZJH 这一支能连的目标
    for (const QString& strTarget : gateTargets(m_flow, strSelf, bElse)) {
        // 20261031 ZJH 点了请求把这个目标接到这一支
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget, bElse] { emit branchAddRequested(strSelf, strTarget, bElse); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());  // 20261031 ZJH 没有候选时子菜单灰掉
    const QVector<WsCard>& vec = bElse ? m_model.vecElseOut : m_model.vecTrigOut;   // 20261011 ZJH 这一支现有的后续
    if (!vec.isEmpty()) menu.addSeparator();  // 20261031 ZJH 下面列现有后续，先隔开
    // 20261031 ZJH 每个现有后续一项
    for (const WsCard& c : vec) {
        const QString strTarget = c.strNode;  // 20261031 ZJH 拷出名字给菜单项用
        // 20261031 ZJH 断开项，点了请求断开这一支上的目标
        menu.addAction(tr("断开「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit branchRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);                      // 20261031 ZJH 弹出菜单
}

bool ToolWorkspace::elseTabVisible() const { return m_pElseOutTab && m_pElseOutTab->isVisibleTo(this); }   // 20261011 ZJH 露着（父窗口显示时就看得见）

// 20261031 ZJH 用例口：分支页签菜单里选一个目标，不在候选里返回假
bool ToolWorkspace::addBranchTo(const QString& strTarget, bool bElse) {
    if (!m_model.bValid || !m_model.bCondition) return false;                          // 20261011 ZJH 不是条件：没有分支页签
    if (!gateTargets(m_flow, m_model.strNode, bElse).contains(strTarget)) return false;   // 20261011 ZJH 不在菜单的候选里
    emit branchAddRequested(m_model.strNode, strTarget, bElse);                        // 20261031 ZJH 交给编辑器连这一支
    return true;  // 20261031 ZJH 已交
}

// 20261031 ZJH 用例口：两个分支页签菜单里的断开，没连着返回假
bool ToolWorkspace::removeBranchTo(const QString& strTarget) {
    if (!m_model.bValid || !m_model.bCondition) return false;  // 20261031 ZJH 不是条件工具没有分支页签
    for (const QVector<WsCard>* pVec : {&m_model.vecTrigOut, &m_model.vecElseOut}) {   // 20261011 ZJH 两个分支页签的「断开」
        // 20261031 ZJH 在这一支的后续里找
        for (const WsCard& c : *pVec) {
            if (c.strNode != strTarget) continue;              // 20261031 ZJH 不是这个目标就跳过
            emit branchRemoveRequested(m_model.strNode, strTarget);                    // 20261031 ZJH 交给编辑器断开
            return true;  // 20261031 ZJH 已交
        }
    }
    return false;         // 20261031 ZJH 两支都没连着它
}

// 20261031 ZJH 重拼快速信息与状态栏：说明、启用状态、上次结果与宿主附加行
void ToolWorkspace::refreshInfo() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌，富文本着色用
    // 20261028 ZJH P3-g：「还没试跑」空状态——选了单个工具（群组没有自己的结果）、没跑过、不是装配工步（装配工步在生产轮里跑，不试跑）才露
    m_pRunEmpty->setVisible(m_model.bValid && !m_model.bGroup && !m_bHaveRun && !m_bAsmMode);   // 20261028 ZJH 四个条件都满足才露
    if (!m_model.bValid) {  // 20261031 ZJH 没选工具
        m_pInfo->clear();   // 20261031 ZJH 快速信息清空
        m_pStatus->clear();  // 20261031 ZJH 状态栏清空
        return;              // 20261031 ZJH 没有可写的
    }
    if (m_model.bGroup) {    // 20261031 ZJH 群组
        // 20261011 ZJH Q2d-T11：群组的快速信息说怎么用；状态栏只写名字（MERLIC：群组不提供处理时间）
        QStringList lstG;
        lstG << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
        lstG << tr("群组「%1」：%2 个工具（%3）").arg(m_model.strNode).arg(m_model.lstMembers.size()).arg(m_model.lstMembers.join(tr("、"))).toHtmlEscaped();  // 20261031 ZJH 首行写群组名、成员数与成员名
        lstG << tr("只露连到组外的参数与结果、各成员的常用数值，名字写「工具名.参数名」").toHtmlEscaped();      // 20261031 ZJH 说明群组露哪些东西
        lstG << tr("能改值、能断开 / 改接组外连接、能改名（F2）；不能加触发与参数——要改没露出来的，先取消组合（Ctrl+U）").toHtmlEscaped();  // 20261031 ZJH 说明群组能改什么、不能改什么
        m_pInfo->setText(lstG.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));  // 20261031 ZJH 状态栏只写群组名，过长中间省略
        return;  // 20261031 ZJH 群组到此为止
    }
    const ToolInfo info = ToolCatalog::info(m_model.strType);   // 20261011 ZJH 工具说明
    QStringList lst;  // 20261031 ZJH 快速信息的各行，最后用换行标签拼起来
    lst << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
    // 20261031 ZJH 目录里有工具说明就写上。20261104 ZJH P2a：说明栏交给整页右栏时工具说明在右栏上块最上面（同一句不写两处）
    if (!info.strHint.isEmpty() && !m_bSideOut) lst << info.strHint.toHtmlEscaped();
    if (!m_model.bEnabled) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorWarnText.name(), tr("已停用：这一轮不跑").toHtmlEscaped());   // i18n: skip（富文本）
    if (m_bHaveRun) {  // 20261031 ZJH 跑过：写上次的状态与耗时
        const double dMs = m_brief.nUs / 1000.0;   // 20261011 ZJH 耗时（毫秒）
        // 20261031 ZJH 状态文字：跳过、通过、不通过或出错
        const QString strState = m_brief.status == abi::ToolStatus::Skipped ? tr("跳过")
                                 : (m_brief.status == abi::ToolStatus::Ok ? (m_brief.bOk ? tr("通过") : tr("不通过")) : tr("出错"));
        lst << tr("上次：%1 · %2 毫秒").arg(strState, QString::number(dMs, 'f', 2)).toHtmlEscaped();  // 20261031 ZJH 写一行上次的状态与耗时
        if (!m_brief.strError.isEmpty()) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorNgText.name(), m_brief.strError.toHtmlEscaped());   // i18n: skip（富文本）
        // 20261031 ZJH 状态栏写工具名与耗时，过长中间省略
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(tr("%1：%2 毫秒").arg(m_model.strNode, QString::number(dMs, 'f', 2)), Qt::ElideMiddle, 250));
    } else {  // 20261031 ZJH 没跑过
        // 20261021 ZJH Q17-P4：装配工步在生产轮里跑（不试跑），本轮摘要由宿主附在下面
        // 20261028 ZJH P3-g：原来这里加一行「还没跑过：按顶栏「试跑」」，改由下面的「还没试跑」空状态说（带「试跑一帧」按钮）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));
    }
    for (const QString& strLine : m_lstExtraInfo) lst << strLine.toHtmlEscaped();   // 20261021 ZJH Q17-P4：宿主给的附加行（装配工步的本轮摘要）
    m_pInfo->setText(lst.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
}

// 20261031 ZJH 多图页签的有序选择器：列出候选、按原顺序带上已选的，确定后整串写回
void ToolWorkspace::pickMultiImages(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);  // 20261031 ZJH 按标识找这个参数页签
    if (!pTab || !m_pRegistry || !pTab->bMultiKey) return;  // 20261031 ZJH 页签不在、没有注册表或不是多图页签就不弹
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份：对话框开着时模型可能被重给
    QStringList lstCand;          // 20261021 ZJH 候选键「工具.字段」（流程顺序、组外）
    // 20261031 ZJH 从连接候选里取带字段的那些拼成工具点字段
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strTabId)) {
        if (!c.strField.isEmpty()) lstCand << c.strNode + QLatin1Char('.') + c.strField;  // 20261031 ZJH 整节点引用没有字段，不进候选
    }
    QStringList lstRest;   // 20261021 ZJH 没选的候选
    const QStringList lstSel = splitMultiKeys(t.strValue, lstCand, &lstRest);   // 20261021 ZJH 已选的，照原顺序
    QString strNew;        // 20261031 ZJH 选择器给回的逗号串
    if (!pickOrderedKeys(this, trToolField(t.strLabel), t.strTip, lstSel, lstRest, &strNew)) return;   // 20261021 ZJH 取消：不改
    setMultiImages(strTabId, strNew.split(QLatin1Char(','), Qt::SkipEmptyParts));                      // 20261031 ZJH 按逗号拆开交同一条写入路
}

// 20261031 ZJH 用例口：参数页签的悬停全文，没有这个页签返回空
QString ToolWorkspace::tabHover(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);  // 20261031 ZJH 按标识找参数页签
    return pTab ? pTab->strHover : QString();   // 20261031 ZJH 有就返回悬停全文
}

QWidget* ToolWorkspace::inlineEditor() const { return m_pNumberEdit.data(); }  // 20261031 ZJH 用例口：开着的行内输入框，没有为空

// 20261031 ZJH 多图页签按给定顺序写回，不是多图页签返回假
bool ToolWorkspace::setMultiImages(const QString& strKey, const QStringList& lstKeys) {
    const WsParamTab* pTab = paramTab(strKey);                      // 20261031 ZJH 按标识找参数页签
    if (!pTab || pTab->eKind != WsTabKind::Image || !pTab->bMultiKey) return false;   // 20261021 ZJH 不是多图页签
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);   // 20261021 ZJH 发信号前拷出来（接收方会重给模型）
    const QString strParam = pTab->strKey;  // 20261031 ZJH 参数键也先拷出来
    emit paramEdited(strNode, strParam, lstKeys.join(QLatin1Char(',')));   // 20261021 ZJH 同属性面板写法：不带空格的逗号
    return true;  // 20261031 ZJH 已交给编辑器
}

// 20261031 ZJH 切换装配工位的节点面板模式，主干结构锁定
void ToolWorkspace::setAssemblyMode(bool bOn) {
    if (m_bAsmMode == bOn) return;   // 20261021 ZJH 没变
    const bool bWasField = fieldLayout();   // 20261104 ZJH P2b：进出装配模式之前按不按检测排法摆（装配模式一律旧样子）
    m_bAsmMode = bOn;                // 20261031 ZJH 记下新模式
    if (numberEditing()) m_bRebuildPending = true;   // 20261021 ZJH 正在行内输入：收尾后再重摆（同 setModel）
    else rebuild();                  // 20261031 ZJH 没在输入就当场重摆
    refreshCalibHint();              // 20261102 ZJH P3-2：装配工步不露「未标定」（推迟重摆时也当场跟上）
    if (fieldLayout() != bWasField) emit fieldLayoutChanged(fieldLayout());   // 20261104 ZJH P2b：排法变了——编辑器按新出法重出模型
}

// 20261031 ZJH 设置左上返回按钮的文字，空串时藏起来
void ToolWorkspace::setBackButton(const QString& strText) {
    m_pBtnBack->setText(strText);                 // 20261031 ZJH 按钮文字
    m_pBtnBack->setVisible(!strText.isEmpty());   // 20261021 ZJH 空 = 不露
}

// 20261031 ZJH 用例口：点返回，不露时返回假
bool ToolWorkspace::clickBack() {
    if (m_pBtnBack->isHidden()) return false;   // 20261021 ZJH 不露
    m_pBtnBack->click();                          // 20261021 ZJH 与用户点同一条路
    return true;  // 20261031 ZJH 已点
}

// 20261031 ZJH 重摆图位上方的选择排：每项一颗可勾选按钮，空表时整排藏起
void ToolWorkspace::setImageChoices(const QStringList& lstChoices, int nCurrent) {
    const int nCur = lstChoices.isEmpty() ? -1 : std::clamp(nCurrent, 0, static_cast<int>(lstChoices.size()) - 1);   // 20261021 ZJH 钳进范围
    if (lstChoices == m_lstImageChoices && nCur == m_nImageChoice) return;   // 20261021 ZJH 没变不重摆（按钮可能正在发信号）
    m_lstImageChoices = lstChoices;  // 20261031 ZJH 记下选择项
    m_nImageChoice = nCur;           // 20261031 ZJH 记下钳过的选中项
    auto* pL = qobject_cast<QHBoxLayout*>(m_pChoiceRow->layout());           // 20261031 ZJH 选择排的横向布局
    // 20261031 ZJH 收掉旧按钮
    for (const QPointer<QToolButton>& p : m_vecChoiceBtns) {
        if (!p) continue;   // 20261031 ZJH 已被删的跳过
        pL->removeWidget(p);  // 20261031 ZJH 先从布局摘下
        p->hide();          // 20261031 ZJH 先藏起来
        p->deleteLater();   // 20261021 ZJH 排着删：可能正处在它自己的 clicked 里
    }
    m_vecChoiceBtns.clear();  // 20261031 ZJH 旧按钮表清空
    // 20261031 ZJH 每一项建一颗按钮
    for (int i = 0; i < lstChoices.size(); ++i) {
        auto* pBtn = new QToolButton(m_pChoiceRow);  // 20261031 ZJH 新按钮挂在选择排上
        pBtn->setText(lstChoices.at(i));             // 20261031 ZJH 按钮文字是这一项的名字
        pBtn->setCheckable(true);                    // 20261031 ZJH 能勾选，表示当前选中
        pBtn->setChecked(i == nCur);                 // 20261031 ZJH 当前项勾上
        pBtn->setAutoRaise(true);                    // 20261031 ZJH 扁平外观
        connect(pBtn, &QToolButton::clicked, this, [this, i] { chooseImage(i); });  // 20261031 ZJH 点了走与用例同一条路
        pL->insertWidget(i, pBtn);   // 20261021 ZJH 插在弹簧前面
        m_vecChoiceBtns.push_back(pBtn);             // 20261031 ZJH 记进按钮表，与选择项同序
    }
    m_pChoiceRow->setVisible(!lstChoices.isEmpty());  // 20261031 ZJH 有选择项才露出这一排
}

// 20261031 ZJH 选中图位上方的一项：勾上它、通知宿主换图，越界返回假
bool ToolWorkspace::chooseImage(int nIndex) {
    if (nIndex < 0 || nIndex >= m_lstImageChoices.size()) return false;   // 20261021 ZJH 越界
    m_nImageChoice = nIndex;  // 20261031 ZJH 记下选中项
    // 20261031 ZJH 逐颗按钮更新勾选状态
    for (int i = 0; i < m_vecChoiceBtns.size(); ++i) {
        if (m_vecChoiceBtns.at(i)) m_vecChoiceBtns.at(i)->setChecked(i == nIndex);   // 20261021 ZJH 单选的样子
    }
    emit imageChoiceChosen(nIndex);  // 20261031 ZJH 通知宿主换钉在预览条上的图
    return true;                     // 20261031 ZJH 已选
}

// 20261031 ZJH 快速信息末尾附加几行，变了才刷新
void ToolWorkspace::setExtraInfo(const QStringList& lstLines) {
    if (lstLines == m_lstExtraInfo) return;   // 20261021 ZJH 没变
    m_lstExtraInfo = lstLines;                // 20261031 ZJH 记下附加行
    refreshInfo();  // 20261031 ZJH 重拼快速信息
}

QString ToolWorkspace::infoPlainText() const { return QTextDocumentFragment::fromHtml(m_pInfo->text()).toPlainText(); }  // 20261031 ZJH 用例口：快速信息去掉富文本标记后的纯文字

// 20261031 ZJH 用例口：左缘名称签上的字
QString ToolWorkspace::nameText() const {
    const auto* pName = static_cast<const WsVertLabel*>(m_pNameTab);   // 20261021 ZJH 内部类
    return pName ? pName->text() : QString();  // 20261031 ZJH 名称签不在就返回空
}

// 20261031 ZJH 给调过的参数页签描边，到期自动摘掉
void ToolWorkspace::setTunedKeys(const QString& strNode, const QStringList& lstKeys, int nMs) {
    m_strTunedNode = strNode;                                          // 20261012 ZJH 高亮属于哪个工具
    m_setTunedKeys = QSet<QString>(lstKeys.cbegin(), lstKeys.cend());  // 20261012 ZJH 新的一批顶掉上一批
    m_tunedDeadline = QDeadlineTimer(std::max(0, nMs));                // 20261012 ZJH 到期
    if (!m_pTunedTimer) {                                              // 20261012 ZJH 懒建到期定时器
        m_pTunedTimer = new QTimer(this);  // 20261031 ZJH 单发定时器，到期清掉高亮
        m_pTunedTimer->setSingleShot(true);  // 20261031 ZJH 只触发一次
        // 20261031 ZJH 到期时清表并摘掉描边
        connect(m_pTunedTimer, &QTimer::timeout, this, [this] {
            m_setTunedKeys.clear();   // 20261012 ZJH 到期：表清空、描边摘掉
            applyTunedMarks();        // 20261031 ZJH 按清空后的表重贴，描边全摘
        });
    }
    m_pTunedTimer->start(std::max(0, nMs));  // 20261031 ZJH 每次给新一批都从头计时
    applyTunedMarks();   // 20261012 ZJH 此刻露着的页签当场亮
}

// 20261031 ZJH 这个页签此刻该不该描边
bool ToolWorkspace::tunedNow(const WsParamTab& t) const {
    if (m_setTunedKeys.isEmpty() || m_tunedDeadline.hasExpired()) return false;   // 20261012 ZJH 没有 / 过期
    const QString strOwner = t.strOwner.isEmpty() ? m_model.strNode : t.strOwner;   // 20261012 ZJH 群组里按成员认
    return strOwner == m_strTunedNode && m_setTunedKeys.contains(t.strKey);         // 20261031 ZJH 工具对得上且键在高亮表里才亮
}

// 20261031 ZJH 按高亮表给本轮页签本体贴或摘描边属性
void ToolWorkspace::applyTunedMarks() {
    // 20261031 ZJH 逐个参数页签核对
    for (const WsParamTab& t : m_model.vecParams) {
        QFrame* pBody = m_mapTabBodies.value(t.tabId());   // 20261012 ZJH 这一轮的本体（还没重建过 / 已删 = 空）
        if (!pBody) continue;  // 20261031 ZJH 本体不在就跳过
        const bool bOn = tunedNow(t);                       // 20261012 ZJH 该不该亮
        if (pBody->property("tuned").toBool() == bOn) continue;   // 20261012 ZJH 没变不重贴
        pBody->setProperty("tuned", bOn);  // 20261031 ZJH 贴上或摘下描边属性
        pBody->style()->unpolish(pBody);   // 20261012 ZJH 属性选择器要重新套一遍样式才生效
        pBody->style()->polish(pBody);     // 20261031 ZJH 重新套样式
        pBody->update();                   // 20261031 ZJH 重画
    }
}

// 20261031 ZJH 用例口：此刻描着边的页签标识
QStringList ToolWorkspace::tunedTabIds() const {
    QStringList lst;   // 20261012 ZJH 此刻描着边的页签
    // 20261031 ZJH 逐个参数页签看本体上的描边属性
    for (const WsParamTab& t : m_model.vecParams) {
        const QFrame* pBody = m_mapTabBodies.value(t.tabId());  // 20261031 ZJH 这一轮的页签本体
        if (pBody && pBody->property("tuned").toBool()) lst << t.tabId();  // 20261031 ZJH 本体在且描着边才收
    }
    return lst;  // 20261031 ZJH 返回描边的页签标识
}

// 20261031 ZJH 用例口：参数页签的标识，按显示顺序
QStringList ToolWorkspace::paramTabKeys() const {
    QStringList lst;  // 20261031 ZJH 收集标识
    for (const WsParamTab& t : m_model.vecParams) lst << t.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.键」
    return lst;       // 20261031 ZJH 返回标识表
}

// 20261031 ZJH 用例口：结果页签的标识，按显示顺序
QStringList ToolWorkspace::resultTabFields() const {
    QStringList lst;  // 20261031 ZJH 收集标识
    for (const WsResultTab& r : m_model.vecResults) lst << r.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.字段」
    return lst;       // 20261031 ZJH 返回标识表
}

// 20261031 ZJH 用例口：某一列卡片的工具名，0 前序、1 后续、2 输入触发、3 输出触发
QStringList ToolWorkspace::cardNodes(int nWhich) const {
    // 20261011 ZJH Q2d：4 = 默认支的后续卡片
    const QVector<WsCard>* pVec = nWhich == 0   ? &m_model.vecPred
                                  : nWhich == 1 ? &m_model.vecSucc
                                  : nWhich == 2 ? &m_model.vecTrigIn
                                  : nWhich == 4 ? &m_model.vecElseOut
                                                : &m_model.vecTrigOut;
    QStringList lst;  // 20261031 ZJH 收集工具名
    for (const WsCard& c : *pVec) lst << c.strNode;  // 20261031 ZJH 按卡片顺序取工具名
    return lst;       // 20261031 ZJH 返回工具名表
}

// 20261031 ZJH 用例口：参数页签是否标黄
bool ToolWorkspace::tabUnset(const QString& strKey) const {
    // 20261031 ZJH 按标识找页签
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() == strKey) return t.bUnset;  // 20261031 ZJH 找到就返回标黄状态
    }
    return false;  // 20261031 ZJH 没有这个页签按不标黄算
}

QString ToolWorkspace::statusText() const { return m_pStatus->text(); }  // 20261031 ZJH 用例口：状态栏全文

// 20261031 ZJH 参数页签连接自候选里的一项，与右键菜单同一条路
bool ToolWorkspace::chooseSource(const QString& strKey, const QString& strSrc, const QString& strField) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    if (!m_model.bValid || !m_pRegistry) return false;        // 20261031 ZJH 没选工具或没有注册表就没有候选
    const WsParamTab* pTab = findParamTab(m_model, strKey);   // 20261011 ZJH Q2d-T11：标识 → 成员与键
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;  // 20261031 ZJH 写到哪个工具，群组里是成员
    const QString strRawKey = pTab ? pTab->strKey : strKey;   // 20261031 ZJH 写哪个参数键，群组里去掉成员前缀
    // 20261031 ZJH 在候选里找这一项
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {
        if (c.strNode == strSrc && c.strField == strField) {                // 20261031 ZJH 源工具与字段都对得上
            emit connectRequested(strOwner, strRawKey, strSrc, strField);   // 20261011 ZJH 在候选里：交给编辑器（群组：写到成员）
            return true;  // 20261031 ZJH 已交给编辑器
        }
    }
    return false;   // 20261011 ZJH 不在候选里（菜单里本来就没有这一项）
}

// 20261031 ZJH 结果页签连接至候选里的一项：后面工具的参数接到本工具的结果
bool ToolWorkspace::chooseTarget(const QString& strField, const QString& strNode, const QString& strKey) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    if (!m_model.bValid || !m_pRegistry) return false;            // 20261031 ZJH 没选工具或没有注册表就没有候选
    const WsResultTab* pTab = findResultTab(m_model, strField);   // 20261011 ZJH Q2d-T11：标识 → 成员与字段
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;  // 20261031 ZJH 结果属于哪个工具，群组里是成员
    const QString strRawField = pTab ? pTab->strField : strField;            // 20261031 ZJH 结果字段，群组里去掉成员前缀
    // 20261031 ZJH 在候选里找这一项
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {
        if (t.strNode == strNode && t.strKey == strKey) {                    // 20261031 ZJH 目标工具与参数键都对得上
            emit connectRequested(strNode, strKey, strOwner, strRawField);   // 20261011 ZJH 后面那个工具的参数接到本工具（群组：成员）的结果
            return true;  // 20261031 ZJH 已交给编辑器
        }
    }
    return false;         // 20261031 ZJH 不在候选里
}

// 20261031 ZJH 用例口：结果拖到放置区再选一项
bool ToolWorkspace::dropResult(const QString& strField, const QString& strNode, const QString& strKey) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有放置区
    // 20261011 ZJH 放置区弹出的候选与「连接至…」是同一份：放下之后选一项走同一条路
    if (!resultTabFields().contains(strField)) return false;   // 20261011 ZJH 只有露着的结果页签拖得出来
    return chooseTarget(strField, strNode, strKey);            // 20261031 ZJH 走连接至的同一条路
}

// 20261031 ZJH 参数页签断开一个源，只对引用页签有效
bool ToolWorkspace::chooseDisconnect(const QString& strKey, const QString& strSrc) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    // 20261031 ZJH 按标识找引用页签
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref) continue;  // 20261031 ZJH 标识不对或不是引用页签就跳过
        // 20261031 ZJH 看它此刻引用的每个目标
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            if (tg.strNode == strSrc) {  // 20261031 ZJH 连着这个源
                emit disconnectRequested(ownerOrSelf(m_model, t.strOwner), t.strKey, strSrc);   // 20261011 ZJH Q2d-T11：群组写到成员
                return true;             // 20261031 ZJH 已交给编辑器
            }
        }
    }
    return false;   // 20261011 ZJH 没连着它 / 输入图（不给断开）
}

// 20261031 ZJH 数值页签按步长加减一步，结果钳进范围
bool ToolWorkspace::stepNumber(const QString& strKey, int nDir) {
    // 20261031 ZJH 按标识找数值页签
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;  // 20261031 ZJH 标识不对或不是数值页签就跳过
        double dNew = t.dValue + nDir * t.dStep;                    // 20261011 ZJH 按步长
        if (t.bHasRange) dNew = std::clamp(dNew, t.dMin, t.dMax);   // 20261011 ZJH 钳到规格范围
        if (t.bInt) dNew = std::round(dNew);                        // 20261031 ZJH 整数参数取整
        const QString strNodeC = ownerOrSelf(m_model, t.strOwner), strKeyC = t.strKey;   // 20261021 ZJH Q17-P1：先拷——收信号的一方写值会让工作区重建、t 随旧模型没了
        emit valueEdited(strNodeC, strKeyC, dNew);   // 20261011 ZJH Q2d-T11：群组写到成员
        return true;  // 20261031 ZJH 已交给编辑器
    }
    return false;     // 20261031 ZJH 没有这个数值页签
}

// 20261031 ZJH 数值页签直接写一个值，整数参数取整，范围交方案钳
bool ToolWorkspace::editNumber(const QString& strKey, double dValue) {
    // 20261031 ZJH 按标识找数值页签
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;               // 20261031 ZJH 标识不对或不是数值页签就跳过
        const QString strNodeC = ownerOrSelf(m_model, t.strOwner), strKeyC = t.strKey;   // 20261021 ZJH Q17-P1：先拷（同上）
        emit valueEdited(strNodeC, strKeyC, t.bInt ? std::round(dValue) : dValue);   // 20261011 ZJH 范围由方案钳；Q2d-T11：群组写到成员
        return true;  // 20261031 ZJH 已交给编辑器
    }
    return false;     // 20261031 ZJH 没有这个数值页签
}

// 20261031 ZJH 用例口：加号里加一个参数页签，不在候选里返回假
bool ToolWorkspace::addParamTab(const QString& strKey) {
    if (!m_model.lstMoreParams.contains(strKey)) return false;  // 20261031 ZJH 不在候选里
    emit extraParamAdded(m_model.strNode, strKey);              // 20261031 ZJH 通知编辑器记下加出来的页签
    return true;  // 20261031 ZJH 已加
}

// 20261031 ZJH 用例口：加号里加一个结果页签，不在候选里返回假
bool ToolWorkspace::addResultTab(const QString& strField) {
    if (!m_model.lstMoreResults.contains(strField)) return false;  // 20261031 ZJH 不在候选里
    emit extraResultAdded(m_model.strNode, strField);              // 20261031 ZJH 通知编辑器记下加出来的结果页签
    return true;  // 20261031 ZJH 已加
}

// 20261031 ZJH 用例口：触发器加号里选一个源，加一条触发连接
bool ToolWorkspace::addTriggerFrom(const QString& strSrc) {
    if (!m_model.bValid || m_model.bGroup || !triggerSources(m_flow, m_model.strNode).contains(strSrc)) return false;   // 20261011 ZJH Q2d-T11：群组不能加触发
    emit triggerAddRequested(strSrc, m_model.strNode);  // 20261031 ZJH 交给编辑器加触发连接
    return true;  // 20261031 ZJH 已交
}

// 20261031 ZJH 用例口：断开一条输入触发连接，条件门不算触发
bool ToolWorkspace::removeTriggerFrom(const QString& strSrc) {
    if (m_model.bGroup) return false;   // 20261011 ZJH Q2d-T11：群组不动触发（要改先取消组合）
    // 20261031 ZJH 在输入触发卡片里找这个源
    for (const WsCard& c : m_model.vecTrigIn) {
        if (c.strNode == strSrc && c.eKind != ToolEdgeKind::Gate && c.eKind != ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2b 评审 I4：门不算触发（Q2d：默认支同）
            emit triggerRemoveRequested(strSrc, m_model.strNode);  // 20261031 ZJH 交给编辑器去掉这条触发
            return true;  // 20261031 ZJH 已交
        }
    }
    return false;         // 20261031 ZJH 没有这条触发
}

// 20261031 ZJH 在数值页签上开行内输入框并填进文字，不提交，回车或失焦时才写
bool ToolWorkspace::beginNumberEdit(const QString& strKey, const QString& strText) {
    bool bNumber = false;  // 20261031 ZJH 是否找到了数值页签
    // 20261029 ZJH 审核 A8-1：开框这一刻就把目标抓下来（工具 / 成员名、参数键、要不要取整）——提交只认抓下的目标，
    // 不在回车那一刻按「此刻的模型」重新解析（那时可能已换了工具，同名页签会把值写到别的工具上）
    QString strNodeT;     // 20261029 ZJH 写到哪个工具（群组里是成员）
    QString strKeyT;      // 20261029 ZJH 写哪个参数键
    bool bIntT = false;   // 20261029 ZJH 整数参数：提交前取整
    for (const WsParamTab& t : m_model.vecParams) {   // 20261029 ZJH 找这个数值页签
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;   // 20261029 ZJH 不是它
        bNumber = true;                                 // 20261029 ZJH 是数值页签
        strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 群组写到成员（同 editNumber）
        strKeyT = t.strKey;                             // 20261029 ZJH 参数键（群组里页签标识是「成员.键」，写入用键本身）
        bIntT = t.bInt;                                 // 20261029 ZJH 整数参数提交时取整
    }
    if (!bNumber) return false;                   // 20261031 ZJH 不是数值页签不开框
    cancelNumberEdit();                           // 20261011 ZJH 同时只开一个
    // 20261029 ZJH 审核 P3b2：先收旧框、再取页签——收旧框时会补做推迟的重建（同一工具刷新时推迟的），把此刻露着的页签藏起来等删；
    // 原来先取页签再收旧框，新框挂在被藏起来的旧页签上看不见（随后跟着旧页签一起删），双击像没反应
    QWidget* pTab = tabWidgetFor(strKey, true);   // 20261011 ZJH 那个数值页签（20261029 ZJH 重建之后露着的那个）
    if (!pTab) return false;                      // 20261029 ZJH 重建后没有这个页签：不开框
    auto* pEdit = new WsInlineEdit(strText, pTab);   // 20261011 ZJH 盖在页签身上（20261021 ZJH Q17 评审：Esc 不提交）
    pEdit->fnEscape = [this] { cancelNumberEdit(); };   // 20261021 ZJH 关掉、不提交（deleteLater，不在它自己的按键处理里删）
    pEdit->setGeometry(pTab->rect());                   // 20261031 ZJH 输入框盖满整个页签
    pEdit->setValidator(new QDoubleValidator(pEdit));   // 20261031 ZJH 只收数字
    pEdit->selectAll();  // 20261031 ZJH 全选，打字即替换
    pEdit->show();       // 20261031 ZJH 显示输入框
    pEdit->setFocus(Qt::OtherFocusReason);              // 20261031 ZJH 拿到焦点，可以直接打字
    m_pNumberEdit = pEdit;  // 20261031 ZJH 记下开着的输入框
    // 20261031 ZJH 回车或失焦时提交：按开框时抓下的目标写值
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strNodeT, strKeyT, bIntT] {
        if (pEdit->property("done").toBool()) return;   // 20261011 ZJH 回车之后失焦还会再来一次
        pEdit->setProperty("done", true);               // 20261031 ZJH 标记已处理，后来的那次直接返回
        bool bOk = false;  // 20261031 ZJH 解析是否成功
        const double dValue = QLocale::c().toDouble(pEdit->text().trimmed(), &bOk);  // 20261031 ZJH 按 C 区域格式解析，小数点不随系统语言变
        pEdit->hide();     // 20261031 ZJH 先藏起来
        pEdit->deleteLater();    // 20261031 ZJH 排着删，不在它自己的信号里删
        // 20261029 ZJH 审核 A8-1：只写开框时抓下的目标（同 editNumber：范围由方案钳，整数参数取整）
        if (bOk) emit valueEdited(strNodeT, strKeyT, bIntT ? std::round(dValue) : dValue);
        finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
    });
    return true;                 // 20261031 ZJH 已开框
}

bool ToolWorkspace::numberEditing() const { return !m_pNumberEdit.isNull() && m_pNumberEdit->isVisible(); }  // 20261031 ZJH 行内输入框还开着且看得见

// 20261104 ZJH P1 评审第 8 条：行内输入框开着就当场交值（见头文件）
bool ToolWorkspace::commitNumberEdit() {
    auto* pEdit = qobject_cast<QLineEdit*>(m_pNumberEdit.data());   // 20261104 ZJH 开着的行内输入框（成员按 QWidget 存）
    if (!pEdit || pEdit->property("done").toBool()) return false;   // 20261104 ZJH 没开着 / 已交过：不做
    emit pEdit->editingFinished();   // 20261104 ZJH 走开框时接的那个处理（同回车：按抓下的目标写值、关框、补做推迟的重建）
    return true;                     // 20261104 ZJH 交了
}

// 20261031 ZJH 关掉行内输入框且不提交，对应 Esc
void ToolWorkspace::cancelNumberEdit() {
    if (m_pNumberEdit.isNull()) return;         // 20261031 ZJH 没开着就不做事
    m_pNumberEdit->setProperty("done", true);   // 20261011 ZJH 关掉时不提交
    m_pNumberEdit->hide();                      // 20261031 ZJH 藏起来
    m_pNumberEdit->deleteLater();               // 20261031 ZJH 排着删
    m_pNumberEdit.clear();   // 20261031 ZJH 清掉指针，后面判断不再认它
    finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
}

QString ToolWorkspace::deleteButtonTip() const { return m_pBtnDelete->toolTip(); }   // 20261011 ZJH Q2d 评审 B-M3：用例口

// 20261031 ZJH 用例口：双击卡片切到那个工具，不在任何一列返回假
bool ToolWorkspace::activateCard(const QString& strNode) {
    for (int i = 0; i < 5; ++i) {   // 20261011 ZJH Q2d 评审 B-I5：含 4 = 默认支那一列（原来漏了，双击没反应）
        // 20261031 ZJH 在这一列卡片里
        if (cardNodes(i).contains(strNode)) {
            emit nodeActivated(strNode);  // 20261031 ZJH 通知宿主切到那个工具
            return true;                  // 20261031 ZJH 已切
        }
    }
    return false;  // 20261031 ZJH 哪一列都没有它
}

// ---- 20261101 ZJH F2（用户 11-01「位置修正根本没法用」）：跟随基准的工具标题旁写跟随谁（20261103 ZJH 位置修正的黄条与来源下拉随位置修正删掉）----


// 20261101 ZJH 按模型摆标题条右侧的「跟随：X」：跟随基准的单个工具才露
void ToolWorkspace::refreshFollow() {
    if (!m_pFollow) return;   // 20261101 ZJH 构造之前不摆
    const bool bShow = m_model.bValid && !m_model.bGroup && !m_model.strFollowBase.isEmpty();   // 20261101 ZJH 有提供者才说
    m_pFollow->setVisible(bShow);   // 20261101 ZJH 显隐
    m_pFollow->setText(bShow ? tr("跟随：%1").arg(m_model.strFollowBase) : QString());   // 20261101 ZJH 写实际的基准提供者
    // 20261101 ZJH 悬停说清跟随的意思（现场看得懂：框跟着谁找到的位置走）
    m_pFollow->setToolTip(bShow ? tr("这个工具的框跟着「%1」找到的位置走").arg(m_model.strFollowBase) : QString());
}

// 20261101 ZJH 用例看：标题旁「跟随：X」（不露 = 空）
QString ToolWorkspace::followText() const { return (m_pFollow && !m_pFollow->isHidden()) ? m_pFollow->text() : QString(); }
// 20261101 ZJH 用例看：它的悬停
QString ToolWorkspace::followTip() const { return (m_pFollow && !m_pFollow->isHidden()) ? m_pFollow->toolTip() : QString(); }


// ---- 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写的通道下拉、输出分配表的摘要与表格编辑 ----

// 20261101 ZJH 宿主给通道候选：变了且此刻露着 PLC 通道格就重摆（格上的「方案里没有这个通道」跟着变）
void ToolWorkspace::setPlcChannels(const QStringList& lstChannels) {
    if (lstChannels == m_lstPlcChannels) return;   // 20261101 ZJH 没变：不动（记录流每拍都会重给）
    m_lstPlcChannels = lstChannels;                 // 20261101 ZJH 记下
    refreshChannelTabs();                           // 20261101 ZJH 露着通道格就重摆
}

// 20261101 ZJH P2 追加：宿主给「发送结果」能发报文的通道（变了且露着它的通道格就重摆）
void ToolWorkspace::setSendChannels(const QStringList& lstChannels) {
    if (lstChannels == m_lstSendChannels) return;   // 20261101 ZJH 没变：不动
    m_lstSendChannels = lstChannels;                 // 20261101 ZJH 记下
    refreshChannelTabs();                            // 20261101 ZJH 露着通道格就重摆
}

// 20261101 ZJH P2 追加：候选变了，此刻露着通道格就重摆（格上的「方案里没有这个通道」跟着变）
void ToolWorkspace::refreshChannelTabs() {
    bool bHasTab = false;                           // 20261101 ZJH 此刻有没有通道格
    for (const WsParamTab& t : m_model.vecParams) bHasTab = bHasTab || isPlcChannelTab(t);   // 20261101 ZJH 逐个看
    if (!m_model.bValid || !bHasTab) return;        // 20261101 ZJH 没露：不用重摆
    if (numberEditing()) {                          // 20261101 ZJH 正在行内输入：等输入收尾再重摆（同 setModel）
        m_bRebuildPending = true;                   // 20261101 ZJH 记下欠着
        return;                                     // 20261101 ZJH 输入收尾时补做
    }
    rebuild();   // 20261101 ZJH 按新候选重摆
}

// 20261101 ZJH 这一格的工具（群组里是成员）是不是某一种
static bool wsTabOwnerIs(const vision::Flow& flow, const WsModel& model, const WsParamTab& t, const std::function<bool(const QString&)>& fnType) {
    const vision::FlowNode* pNode = flow.node(t.strOwner.isEmpty() ? model.strNode : t.strOwner);   // 20261101 ZJH 这一格属于的工具
    return pNode && fnType(pNode->strType);   // 20261101 ZJH 工具在、类型对
}

// 20261101 ZJH 这一格是不是 PLC 读 / 写的通道格
bool ToolWorkspace::isPlcChannelTab(const WsParamTab& t) const {
    if (!m_model.bValid || t.eKind != WsTabKind::Text || t.strKey != QLatin1String("channel")) return false;   // 20261101 ZJH 不是文字的 channel：不是
    // 20261101 ZJH 工具是 PLC 读 / 写，或（P2 追加）发送结果
    return wsTabOwnerIs(m_flow, m_model, t, [](const QString& strType) { return isPlcTool(strType) || isSendTool(strType); });
}

// 20261101 ZJH P2 追加：这一格是不是发送结果的通道格
bool ToolWorkspace::isSendChannelTab(const WsParamTab& t) const {
    if (!isPlcChannelTab(t)) return false;   // 20261101 ZJH 不是通道格：不是
    return wsTabOwnerIs(m_flow, m_model, t, [](const QString& strType) { return isSendTool(strType); });   // 20261101 ZJH 工具是发送结果
}

// 20261101 ZJH P2 追加：这一格的候选（不是通道格 = 空）
QStringList ToolWorkspace::channelChoicesFor(const WsParamTab& t) const {
    if (!isPlcChannelTab(t)) return {};                               // 20261101 ZJH 不是通道格：没有
    return isSendChannelTab(t) ? m_lstSendChannels : m_lstPlcChannels;   // 20261101 ZJH 发送结果：文本 / ASCII；PLC：寄存器通道
}

// 20261101 ZJH 这一格是不是 PLC 写的输出分配表格
bool ToolWorkspace::isPlcRowsTab(const WsParamTab& t) const {
    if (!m_model.bValid || t.eKind != WsTabKind::Text || t.strKey != QLatin1String("rows")) return false;   // 20261101 ZJH 不是文字的 rows：不是
    return wsTabOwnerIs(m_flow, m_model, t, [](const QString& strType) { return strType == QLatin1String(kPlcWriteType); });   // 20261101 ZJH 工具是 PLC 写
}

// 20261101 ZJH 用例看：通道下拉的候选（此刻没露 PLC 通道格 = 空）
QStringList ToolWorkspace::plcChannelChoices() const {
    // 20261101 ZJH 有一格 PLC 通道格才有候选
    for (const WsParamTab& t : m_model.vecParams) {
        if (isPlcChannelTab(t)) return channelChoicesFor(t);   // 20261101 ZJH 这一格的候选（PLC / 发送结果各有各的）
    }
    return {};   // 20261101 ZJH 没露
}

// 20261101 ZJH 用例看：通道格上的字（读按钮的读屏名：全文，不受省略影响）
QString ToolWorkspace::plcChannelText(const QString& strTabId) const {
    const QFrame* pBody = m_mapTabBodies.value(strTabId);                                               // 20261101 ZJH 这一格的本体
    const auto* pPick = pBody ? pBody->findChild<QToolButton*>(QStringLiteral("wsPlcChannel")) : nullptr;   // 20261101 ZJH 下拉按钮
    return pPick ? pPick->accessibleName() : QString();                                                 // 20261101 ZJH 不是通道格 = 空
}

// 20261101 ZJH 用例口 / 菜单项：下拉里点一个通道（不在候选里 = 假）
bool ToolWorkspace::pickPlcChannel(const QString& strTabId, const QString& strChannel) {
    const WsParamTab* pTab = paramTab(strTabId);                                   // 20261101 ZJH 这一格
    if (!pTab || !isPlcChannelTab(*pTab) || !channelChoicesFor(*pTab).contains(strChannel)) return false;   // 20261101 ZJH 不是通道格 / 不在候选里
    emit plcChannelChosen(ownerOrSelf(m_model, pTab->strOwner), strChannel);       // 20261101 ZJH 交编辑器写（一步撤销）
    return true;   // 20261101 ZJH 已交
}

// 20261101 ZJH 用例口 / 菜单项：「新建 PLC 通道…」（不是通道格 = 假）
bool ToolWorkspace::requestNewPlcChannel(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);                      // 20261101 ZJH 这一格
    if (!pTab || !isPlcChannelTab(*pTab)) return false;               // 20261101 ZJH 不是通道格
    if (isSendChannelTab(*pTab)) return false;                        // 20261101 ZJH P2 追加：发送结果的协议对话框不支持，没有新建项
    emit plcChannelCreateRequested(ownerOrSelf(m_model, pTab->strOwner));   // 20261101 ZJH 交编辑器开对话框、写 comm 段并选进来
    return true;   // 20261101 ZJH 已交
}

// 20261101 ZJH 摆通道下拉的各项：候选（当前的打勾）；PLC 通道格分隔后最后一项「新建 PLC 通道…」（加号图标）；
// 发送结果的通道格没有新建项（对话框不支持文本 / ASCII），改成一句灰项说去哪儿配。方案里一条候选都没有时先给一句灰项
void ToolWorkspace::fillChannelMenu(QMenu& menu, const QString& strTabId) const {
    const WsParamTab* pTab = paramTab(strTabId);          // 20261101 ZJH 这一格
    if (!pTab || !isPlcChannelTab(*pTab)) return;         // 20261101 ZJH 不是通道格：什么都不摆
    const QString strCur = pTab->varValue.toString().trimmed();   // 20261101 ZJH 此刻选的
    const QStringList lstChoices = channelChoicesFor(*pTab);      // 20261101 ZJH 候选
    const bool bSend = isSendChannelTab(*pTab);                   // 20261101 ZJH 是发送结果
    auto* pSelf = const_cast<ToolWorkspace*>(this);               // 20261101 ZJH 菜单项的回调要发信号（摆菜单本身不改状态）
    // 20261101 ZJH 每个候选一项；点了推到菜单收起之后再写（写完工作区重摆会删掉弹出它的按钮）
    for (const QString& strCh : lstChoices) {
        QAction* pAct = menu.addAction(strCh, pSelf, [pSelf, strTabId, strCh] { QTimer::singleShot(0, pSelf, [pSelf, strTabId, strCh] { pSelf->pickPlcChannel(strTabId, strCh); }); });
        pAct->setCheckable(true);           // 20261101 ZJH 能打勾
        pAct->setChecked(strCh == strCur);  // 20261101 ZJH 当前选的那项打勾
    }
    // 20261101 ZJH 方案里还没有候选：说一句（发送结果与 PLC 说法不同）
    if (lstChoices.isEmpty()) menu.addAction(bSend ? tr("（方案里还没有能发报文的通道）") : tr("（方案里还没有 PLC 通道）"))->setEnabled(false);
    menu.addSeparator();   // 20261101 ZJH 与候选隔开
    // 20261101 ZJH 发送结果：没有新建项，说去哪儿配（灰项，点不了）
    if (bSend) {
        menu.addAction(tr("文本 / ASCII 通道在方案文件的通信配置里加，界面上还不能新建"))->setEnabled(false);
        return;   // 20261101 ZJH 摆完
    }
    // 20261101 ZJH PLC：最后一项新建（推到菜单收起之后再开对话框）
    menu.addAction(themedIcon(QString::fromLatin1(icons::kAdd)), tr("新建 PLC 通道…"), pSelf,
                   [pSelf, strTabId] { QTimer::singleShot(0, pSelf, [pSelf, strTabId] { pSelf->requestNewPlcChannel(strTabId); }); });
}

// 20261102 ZJH P4-3：摆下拉页签点开的各项——每个选项一项、当前那项打勾；点了推到菜单收起之后再写（写完工作区重摆会删掉弹出它的按钮）
void ToolWorkspace::fillEnumMenu(QMenu& menu, const QString& strTabId) const {
    const WsParamTab* pTab = paramTab(strTabId);                   // 20261102 ZJH 按标识现找页签（建页签时的数据可能已过时）
    if (!pTab || pTab->eKind != WsTabKind::Enum) return;           // 20261102 ZJH 不是下拉页签：什么都不摆
    menu.setToolTipsVisible(true);                                 // 20261111 ZJH 灰项悬停要能显示说明
    auto* pSelf = const_cast<ToolWorkspace*>(this);                // 20261102 ZJH 菜单项的回调要写参数（摆菜单本身不改状态）
    for (int i = 0; i < pTab->lstEnumValues.size(); ++i) {         // 20261021 ZJH 每个选项一项
        const QString strValue = pTab->lstEnumValues[i];           // 20261031 ZJH 这一项的取值
        // 20261031 ZJH 显示文字缺了就用取值；点了下一拍写这个取值
        QAction* pAct = menu.addAction(trTool(i < pTab->lstEnumTexts.size() ? pTab->lstEnumTexts[i] : strValue), pSelf,   // 20261102 ZJH 显示文字（插件原文按界面语言译）
                                       [pSelf, strTabId, strValue] { QTimer::singleShot(0, pSelf, [pSelf, strTabId, strValue] { pSelf->setParam(strTabId, strValue); }); });
        pAct->setData(strValue);                                   // 20261102 ZJH 记下取值（用例口按它找）
        pAct->setCheckable(true);                                  // 20261031 ZJH 能打勾
        pAct->setChecked(strValue == pTab->varValue.toString());   // 20261031 ZJH 当前取值那项打勾
        // 20261111 ZJH 列着但点不了的项（几何运算：所选卡尺是单边模式时的第二边 / 两边中点）灰掉，悬停说为什么；当前值已是它时仍打着勾、不改值
        if (pTab->lstEnumOff.contains(strValue)) {
            pAct->setEnabled(false);                               // 20261111 ZJH 灰掉：菜单里点不了
            pAct->setToolTip(pTab->strEnumOffWhy);                 // 20261111 ZJH 悬停：为什么灰
        }
    }
}

// 20261102 ZJH P4-3 用例看：下拉页签露着 ‹ › 没有（读本体里两颗箭头按钮）
bool ToolWorkspace::enumArrowsShown(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);                     // 20261102 ZJH 这一格
    if (!pTab || pTab->eKind != WsTabKind::Enum) return false;     // 20261102 ZJH 不是下拉页签
    const QFrame* pBody = m_mapTabBodies.value(strKey);   // 20261102 ZJH 这一格的本体
    if (!pBody) return false;                                      // 20261102 ZJH 本体不在
    for (const QToolButton* pBtn : pBody->findChildren<QToolButton*>()) {   // 20261102 ZJH 逐颗按钮
        if (pBtn->accessibleName() == tr("上一项") && !pBtn->isHidden()) return true;   // 20261102 ZJH 有露着的「上一项」
    }
    return false;   // 20261102 ZJH 没有箭头
}

// 20261102 ZJH P4-3 用例看：值上带 ▾ 没有（值按钮上的标记）
bool ToolWorkspace::enumHasChevron(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);                     // 20261102 ZJH 这一格
    if (!pTab || pTab->eKind != WsTabKind::Enum) return false;     // 20261102 ZJH 不是下拉页签
    const QFrame* pBody = m_mapTabBodies.value(strKey);   // 20261102 ZJH 这一格的本体
    const auto* pVal = pBody ? pBody->findChild<QToolButton*>(QStringLiteral("wsValue")) : nullptr;   // 20261102 ZJH 值按钮
    return pVal && pVal->property("chevron").toBool();             // 20261102 ZJH 带 ▾ 的值按钮做了标记
}

// 20261102 ZJH P4-3 用例看：单击值弹出的各项的字（与点开的菜单同一份摆法）
QStringList ToolWorkspace::enumMenuTexts(const QString& strKey) const {
    QMenu menu;                          // 20261102 ZJH 不弹，只摆
    fillEnumMenu(menu, strKey);          // 20261102 ZJH 摆
    QStringList lst;                     // 20261102 ZJH 交回
    for (const QAction* pAct : menu.actions()) lst << pAct->text();   // 20261102 ZJH 逐项
    return lst;                          // 20261102 ZJH 交回
}

// 20261111 ZJH 用例看：下拉页签点开的菜单里这一项能不能点（灰掉 = 假；不在选项里 = 假）
bool ToolWorkspace::enumOptionEnabled(const QString& strKey, const QString& strValue) const {
    QMenu menu;                          // 20261111 ZJH 不弹，只摆
    fillEnumMenu(menu, strKey);          // 20261111 ZJH 摆
    for (const QAction* pAct : menu.actions()) {   // 20261111 ZJH 找取值对上的那项
        if (pAct->data().toString() == strValue) return pAct->isEnabled();   // 20261111 ZJH 灰掉的 = 假
    }
    return false;                        // 20261111 ZJH 不在选项里
}

// 20261102 ZJH P4-3 用例口：弹出的选项里点一项（与菜单项同一条路：触发那一项）
bool ToolWorkspace::pickEnumOption(const QString& strKey, const QString& strValue) {
    QMenu menu;                          // 20261102 ZJH 不弹，只摆
    fillEnumMenu(menu, strKey);          // 20261102 ZJH 摆
    for (QAction* pAct : menu.actions()) {   // 20261102 ZJH 找取值对上的那项
        if (pAct->data().toString() != strValue) continue;   // 20261102 ZJH 不是
        pAct->trigger();                 // 20261102 ZJH 点它（下一拍写）
        return true;                     // 20261102 ZJH 点了
    }
    return false;                        // 20261102 ZJH 不在选项里
}

// 20261102 ZJH P4-4 用例看：路径页签选目录还是选文件
bool ToolWorkspace::pathTabFolder(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);                     // 20261102 ZJH 这一格
    return pTab && pTab->eKind == WsTabKind::Path && pTab->bFolder;   // 20261102 ZJH 路径页签且选目录
}

// 20261101 ZJH 用例看：通道下拉各项的字（与点开的菜单同一份摆法；分隔线不算）
QStringList ToolWorkspace::channelMenuTexts(const QString& strTabId) const {
    QMenu menu;                         // 20261101 ZJH 不弹，只摆
    fillChannelMenu(menu, strTabId);    // 20261101 ZJH 摆
    QStringList lst;                    // 20261101 ZJH 交回
    for (const QAction* pAct : menu.actions()) {   // 20261101 ZJH 逐项
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261101 ZJH 分隔线不算
    }
    return lst;   // 20261101 ZJH 交回
}

// 20261101 ZJH 通道格点一下：按 fillChannelMenu 摆好弹出
void ToolWorkspace::showPlcChannelMenu(const QString& strTabId, const QPoint& ptGlobal) {
    QMenu menu(this);                   // 20261101 ZJH 栈上建菜单
    fillChannelMenu(menu, strTabId);    // 20261101 ZJH 摆各项
    if (menu.isEmpty()) return;         // 20261101 ZJH 不是通道格：不弹
    menu.exec(ptGlobal);                // 20261101 ZJH 弹出
}

// 20261101 ZJH 用例看：分配表格上的摘要（读按钮的读屏名：全文）
QString ToolWorkspace::plcRowsText(const QString& strTabId) const {
    const QFrame* pBody = m_mapTabBodies.value(strTabId);                                             // 20261101 ZJH 这一格的本体
    const auto* pOpen = pBody ? pBody->findChild<QToolButton*>(QStringLiteral("wsPlcRows")) : nullptr;   // 20261101 ZJH 摘要按钮
    return pOpen ? pOpen->accessibleName() : QString();                                               // 20261101 ZJH 不是分配表格 = 空
}

// 20261101 ZJH 用例口 / 表格交值：整张表写回 rows（参数键不改、形状照算子的解析；与别的参数同一条写路：撤销、审计、热更新）
bool ToolWorkspace::commitPlcRows(const QString& strTabId, const QVector<abi::PlcRowSpec>& vecRows) {
    const WsParamTab* pTab = paramTab(strTabId);            // 20261101 ZJH 这一格
    if (!pTab || !isPlcRowsTab(*pTab)) return false;        // 20261101 ZJH 不是分配表格
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);   // 20261101 ZJH 写到哪个工具（群组里是成员）
    emit paramEdited(strNode, pTab->strKey, abi::plcRowsToJson(vecRows));   // 20261101 ZJH 交编辑器写
    return true;   // 20261101 ZJH 已交
}

// 20261101 ZJH 点分配表格：开表格编辑（一级弹窗；用例钩子在就交给它、不 exec）
bool ToolWorkspace::openPlcRows(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);                        // 20261101 ZJH 这一格
    if (!pTab || !isPlcRowsTab(*pTab) || !m_pRegistry) return false;    // 20261101 ZJH 不是分配表格 / 没注册表
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);       // 20261101 ZJH 哪个工具（群组里是成员）
    const QString strKey = pTab->strKey;                                // 20261101 ZJH 参数键（rows）
    const vision::FlowNode* pNode = m_flow.node(strNode);               // 20261101 ZJH 那个工具（有效参数）
    if (!pNode) return false;                                           // 20261101 ZJH 不在：不开
    const int nStart = pNode->params.value(QStringLiteral("address"), 0).toInt();   // 20261101 ZJH 起始地址（缺了取规格缺省 0）
    QVector<abi::PlcRowSpec> vecRows;                                   // 20261101 ZJH 此刻的表
    abi::plcRowsFromJson(pTab->varValue.toString(), &vecRows);          // 20261101 ZJH 读不了（手改坏了）就从空表起
    // 20261101 ZJH 结果字段的候选：上游输出里「PLC 写这一格要的」（与引用体检同一判据：只列数值单值）
    const vision::RefNeed eNeed = vision::refNeedOf(pNode->strType, strKey, pNode->params, m_pRegistry);
    const QVector<FieldCand> vecFields = fieldCandidates(m_flow, *m_pRegistry, strNode, eNeed);   // 20261101 ZJH 候选字段
    const QStringList lstUp = upstreamNodes(m_flow, strNode);           // 20261101 ZJH 上游工具
    PlcRowsDialog dlg(tr("输出分配表：%1").arg(strNode), nStart, vecRows, this);   // 20261101 ZJH 一级弹窗
    // 20261101 ZJH 结果列写「工具名.字段名」（字段取它的显示名；候选里没有的照原键）
    dlg.setFieldTextFn([vecFields](const QString& strRef) {
        for (const FieldCand& c : vecFields) {   // 20261101 ZJH 逐个候选比「节点.字段」
            if (c.strNode + QLatin1Char('.') + c.strField == strRef) return c.strNode + QLatin1Char('.') + trToolField(c.strDisplay.isEmpty() ? c.strField : c.strDisplay);
        }
        return strRef;   // 20261101 ZJH 没找到：原键
    });
    const QString strTitle = tr("选要写进 PLC 的结果");   // 20261101 ZJH 选择窗标题
    // 20261101 ZJH 挑字段：同属性面板「选…」的选择窗（单选「节点.字段」）
    dlg.setPickFn([this, strTitle, lstUp, vecFields](const QString& strCur, QString* pOut) {
        return pickNodeRef(this, strTitle, static_cast<int>(vision::NodeRefFormat::FieldRef), lstUp, vecFields, {}, strCur, pOut);
    });
    // 20261101 ZJH 每交一次值就写回（没有「应用」按钮）：写到打开这一刻抓下的工具（框里期间可能换了选中）
    dlg.setCommitFn([this, strNode, strKey](const QVector<abi::PlcRowSpec>& vecNow) { emit paramEdited(strNode, strKey, abi::plcRowsToJson(vecNow)); });
    // 20261101 ZJH 用例：交给钩子操作，不真弹
    if (m_fnRowsHook) {
        m_fnRowsHook(dlg);   // 20261101 ZJH 钩子里点 / 选 / 输入
        return true;         // 20261101 ZJH 已开过
    }
    dlg.exec();      // 20261101 ZJH 真弹（关框就完：改的早已写回）
    return true;     // 20261101 ZJH 已开过
}

// ---- 20261102 ZJH P3-2：「未标定：结果是像素（px）」行内提示 ----

// 20261102 ZJH 宿主给这个工位标定了没有：变了就重摆（模型没变时 setModel 不重建，提示要自己跟上）
void ToolWorkspace::setStationCalibrated(bool bCalibrated) {
    if (m_bStationCalibrated == bCalibrated) return;   // 20261102 ZJH 没变：不动
    m_bStationCalibrated = bCalibrated;                // 20261102 ZJH 记下
    refreshCalibHint();                                // 20261102 ZJH 提示跟上
}

// 20261102 ZJH 按选中的工具与标定摆提示：选了工具、不是装配工步（装配有自己的标定）、工位没标定、露着的结果里有像素单位的才露
void ToolWorkspace::refreshCalibHint() {
    const bool bDue = wsCalibHintDue(m_model, m_bAsmMode, m_bStationCalibrated);   // 20261102 ZJH 四条都满足才露（20261104 ZJH P2a：判据抽成纯函数，右栏共用）
    // 20261104 ZJH P2a（设计 2026-11-03-quartz-field-layout-design §4 P1「快速信息的未标定提示并进参数区顶部」）：说明栏交给整页右栏时这一条由右栏上块露
    //（选中就看得见、不用翻到快速信息页），这里不再露——同一句话不出现两处；装配排法说明栏收回工作区时照旧在这里露
    const bool bShow = bDue && !m_bSideOut;
    // 20261102 ZJH 露：一行字（警示档）；不露：空字 = 藏起整条（InlineBanner 的约定）。字直接写在 tr 里（抽取认得）
    m_pCalibBanner->setMessage(InlineBanner::Level::Warn, bShow ? tr("未标定：结果是像素（px）") : QString());
    if (bDue == m_bCalibDue) return;   // 20261104 ZJH 该不该露没变：不报
    m_bCalibDue = bDue;                // 20261104 ZJH 记下
    emit calibHintDueChanged(bDue);    // 20261104 ZJH 报给宿主（整页右栏上块跟着露 / 藏）
}

// 20261102 ZJH 用例看：提示露着没有（说明栏收着时也按「该不该露」算：横幅自己没被藏）
bool ToolWorkspace::calibHintShown() const { return !m_pCalibBanner->isHidden(); }

// 20261102 ZJH 用例看：提示那句话（不露 = 空）
QString ToolWorkspace::calibHintText() const { return calibHintShown() ? m_pCalibBanner->text() : QString(); }

// 20261102 ZJH P3-3 用例看：结果页签右键菜单里各项的字（与弹出来的同一份：fillTargetMenu）
QStringList ToolWorkspace::targetMenuTexts(const QString& strField) {
    QMenu menu;                                      // 20261102 ZJH 不弹，只摆
    if (!fillTargetMenu(menu, strField, true)) return QStringList();   // 20261102 ZJH 弹不出菜单：空
    QStringList lst;                                 // 20261102 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {           // 20261102 ZJH 逐项（子菜单是一项，字是它的标题）
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261102 ZJH 分隔线不算
    }
    return lst;   // 20261102 ZJH 交回
}

// 20261102 ZJH P3-3 用例口：点「设上下限…」——数值结果页签才有；群组里按成员发
bool ToolWorkspace::requestLimits(const QString& strField) {
    const WsResultTab* pRes = findResultTab(m_model, strField);   // 20261102 ZJH 按标识找结果页签
    if (!m_model.bValid || m_bAsmMode || !pRes || pRes->bImage) return false;   // 20261102 ZJH 没选工具 / 装配模式 / 不在 / 图像结果：没有这一项
    emit limitsRequested(ownerOrSelf(m_model, pRes->strOwner), pRes->strField);  // 20261102 ZJH 工具（群组里是成员）+ 字段
    return true;   // 20261102 ZJH 发出去了
}

// 20261110 ZJH P3 用例口：点「加入 CPK 统计」——只有能加且没加过的数值结果才发（菜单上同样的判据）；群组里按成员发
bool ToolWorkspace::requestCpkAdd(const QString& strField) {
    const WsResultTab* pRes = findResultTab(m_model, strField);   // 20261110 ZJH 按标识找结果页签
    if (!m_model.bValid || m_bAsmMode || !pRes || pRes->bImage || !m_fnCpkState) return false;   // 20261110 ZJH 没选工具 / 装配模式 / 不在 / 图像结果 / 宿主没给：没有这一项
    const QString strOwner = ownerOrSelf(m_model, pRes->strOwner);   // 20261110 ZJH 工具（群组里是成员）
    if (m_fnCpkState(strOwner, pRes->strField) != CpkQuickState::CanAdd) return false;   // 20261110 ZJH 加不了 / 已加过：不发
    emit cpkAddRequested(strOwner, pRes->strField);   // 20261110 ZJH 交宿主（编辑器转运行画面：一步写方案、进撤销）
    return true;   // 20261110 ZJH 发出去了
}

// 20261102 ZJH 用例口：点「去标定」——不露时不发（与按钮看不见点不着一致）
bool ToolWorkspace::clickCalib() {
    if (!calibHintShown()) return false;   // 20261102 ZJH 提示没露：点不着
    emit calibRequested();                  // 20261102 ZJH 交宿主（编辑器转运行画面的标定入口：调机态 + 标定权限两道闸）
    return true;                            // 20261102 ZJH 发出去了
}

// ============================================================================
// 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2）：检测排法的工具页
// ============================================================================

// 20261104 ZJH 开 / 关检测排法：排法真变了才动——先让编辑器按新出法重出模型（fieldLayoutChanged），再按此刻的模型重摆（模型没变时编辑器不会重给）
void ToolWorkspace::setFieldLayout(bool bOn) {
    if (m_bFieldLayout == bOn) return;        // 20261104 ZJH 没变（反复摆不抖）
    const bool bWas = fieldLayout();          // 20261104 ZJH 之前按不按检测排法摆
    m_bFieldLayout = bOn;                     // 20261104 ZJH 记下
    if (fieldLayout() == bWas) return;        // 20261104 ZJH 装配模式开着：照旧是旧样子，什么都不用动
    emit fieldLayoutChanged(fieldLayout());   // 20261104 ZJH 编辑器按新出法重出模型（会经 setModel 重摆）
    if (numberEditing()) m_bRebuildPending = true;   // 20261104 ZJH 正在行内输入：收尾后再重摆（同 setModel）
    else rebuild();                                  // 20261104 ZJH 按此刻的模型、新排法重摆
}

// 20261104 ZJH 宿主给：左栏工具流程此刻是不是「画布」——只动连接部件的露藏（不重建页签：正在输入的框不受影响）
void ToolWorkspace::setCanvasMode(bool bCanvas) {
    if (m_bCanvasMode == bCanvas) return;   // 20261104 ZJH 没变
    m_bCanvasMode = bCanvas;                // 20261104 ZJH 记下
    applyWiring();                          // 20261104 ZJH 按新看法露 / 藏
}

// 20261104 ZJH 连接部件的露藏：旧样子同原来（选了工具才露、装配模式不露）；检测排法另要左栏是「画布」（设计 §4 P2「只在画布模式下显示」）。
// 20261104 ZJH P2 评审第 2 条：设计只让列表模式藏输出端口条、下游工具卡片、放置区——输入 / 输出触发页签列表模式也露（触发连接在列表模式下也能改：
// 页签上的「+」与右键）；前序卡片行列表模式只露触发卡片（读数据的那几张照藏：标题那一句已说接在谁后面），让「有输入图又有触发」的工具的触发也看得见
void ToolWorkspace::applyWiring() {
    const bool bValid = m_model.bValid;                          // 20261104 ZJH 选没选工具
    const bool bWire = !fieldLayout() || m_bCanvasMode;          // 20261104 ZJH 连接部件该不该露（旧样子一律该）
    const bool bTabs = bValid && bWire && !m_bAsmMode;           // 20261104 ZJH 放置区：选了工具、该露、不是装配模式（Q17-P4：主干结构锁定）
    const bool bTrigTabs = bValid && !m_bAsmMode;                // 20261104 ZJH P2 评审第 2 条：触发页签不看列表 / 画布（选了工具、不是装配模式就露）
    m_pTrigInTab->setVisible(bTrigTabs);                         // 20261104 ZJH 输入「触发器」页签
    m_pTrigOutTab->setVisible(bTrigTabs);                        // 20261104 ZJH 输出「默认 触发器」/「条件」页签（条件工具的「条件」支也在这里改）
    m_pElseOutTab->setVisible(bTrigTabs && m_model.bCondition);  // 20261011 ZJH Q2d：只有条件工具有「默认」页签
    m_pDropZone->setVisible(bTabs);                              // 20261104 ZJH 「放在此处以创建连接」
    // 20261104 ZJH 前序卡片行逐张：该露连接部件时全露；列表模式只露触发卡片（触发 / 条件门连进来的，卡片上记着 wsTrigger）
    bool bTrigCard = false;   // 20261104 ZJH 前序卡片行里露着一张触发卡片没有
    for (QLayout* pRow : std::initializer_list<QLayout*>{m_pPredL, m_pTrigInL}) {   // 20261104 ZJH 前序（左）、输入触发（右）
        for (int i = 0; i < pRow->count(); ++i) {                                    // 20261104 ZJH 逐张
            QWidget* w = pRow->itemAt(i)->widget();                                  // 20261104 ZJH 这一张
            if (!w) continue;                                                        // 20261104 ZJH 不是部件（弹簧）
            const bool bTrig = w->property("wsTrigger").toBool();                    // 20261104 ZJH 触发卡片
            w->setVisible(bWire || bTrig);                                           // 20261104 ZJH 数据卡片只在该露连接部件时露
            bTrigCard = bTrigCard || bTrig;                                          // 20261104 ZJH 记下有触发卡片
        }
    }
    m_pPredWrap->setVisible(!m_bAsmMode && (bWire || bTrigCard));   // 20261031 ZJH 前序卡片行（装配模式藏）；20261104 ZJH 列表模式有触发卡片才露
    m_pSuccWrap->setVisible(bWire && !m_bAsmMode);               // 20261031 ZJH 后续卡片行（装配模式藏；检测排法的列表模式藏：下游卡片只在画布）
    m_pResultWrap->setVisible(bWire);                            // 20261104 ZJH 输出端口条（结果页签行：拖到放置区连到后面的工具）
    fitScrollHeights();   // 20261104 ZJH 露着的卡片变了：横向滚动区按此刻的内容重算高度（不然切回画布数据卡片被裁）
    update();   // 20261104 ZJH 弧线跟着重画（卡片藏了就不画）
}

// 20261104 ZJH 用例看：数据连接部件此刻露没露（后续卡片行与输出端口条看自己的藏起标志；选了工具时再看放置区）。
// 20261104 ZJH P2 评审第 2 条：触发页签不再跟它（列表模式也露），另看 triggerTabsShown
bool ToolWorkspace::wiringShown() const {
    const bool bRows = !m_pSuccWrap->isHidden() && !m_pResultWrap->isHidden();   // 20261104 ZJH 两排
    if (!m_model.bValid) return bRows;                                            // 20261104 ZJH 没选工具：放置区本来就不露
    return bRows && !m_pDropZone->isHidden();                                     // 20261104 ZJH 全露才算
}

// 20261104 ZJH 用例看：「+」有一颗露着没有
bool ToolWorkspace::addButtonsShown() const { return !m_pBtnAddParam->isHidden() || !m_pBtnAddResult->isHidden(); }

// 20261104 ZJH P2 评审第 2 条 用例看：输入 / 输出触发页签露着没有（看自己的藏起标志）
bool ToolWorkspace::triggerTabsShown() const { return !m_pTrigInTab->isHidden() && !m_pTrigOutTab->isHidden(); }

// 20261104 ZJH P2 评审第 6 条 用例看：卡片行空时那一行提示
QString ToolWorkspace::cardsHintText() const {
    if (m_pCardsHost->isHidden()) return QString();   // 20261104 ZJH 卡片行不露（旧样子 / 没选工具）：没有
    for (int i = 0; i < m_pCardsL->count(); ++i) {    // 20261104 ZJH 卡片行里找那一行（clearRow 已把旧的摘出布局）
        auto* pLabel = qobject_cast<QLabel*>(m_pCardsL->itemAt(i)->widget());   // 20261104 ZJH 这一项
        if (pLabel && pLabel->objectName() == QLatin1String("wsCardsHint") && !pLabel->isHidden()) return pLabel->text();   // 20261104 ZJH 就是它
    }
    return QString();   // 20261104 ZJH 有卡片：不露
}

// 20261104 ZJH 卡片行空白处右键的菜单本体：「加到卡片上」子菜单（原参数「+」那一份候选：按档分组、名 + 此刻的值）
bool ToolWorkspace::fillBlankCardsMenu(QMenu& menu) {
    if (!m_model.bValid || m_model.bGroup) return false;   // 20261104 ZJH 没选 / 群组（群组不能加参数）：不弹
    fillMoreParamsMenu(*menu.addMenu(tr("加到卡片上")));     // 20261104 ZJH 子菜单
    return true;                                           // 20261104 ZJH 有菜单可弹
}

// 20261104 ZJH P2 评审第 5 条：只有值变了（wsSameShape）——不整块重建：读数大字 / 没过标红、结果页签上的值原地改；
// 值变了的卡片单张换掉（同位置；区域 / 按钮卡上不写值，不换）。别的卡片部件、焦点、弧线位置都不动
void ToolWorkspace::updateValuesInPlace(const WsModel& oldModel) {
    // 20261104 ZJH ① 卡片：同序同数（样子一样），逐张比
    for (qsizetype i = 0; i < m_model.vecParams.size() && i < oldModel.vecParams.size(); ++i) {
        const WsParamTab& t = m_model.vecParams.at(i);   // 20261104 ZJH 新的一张
        if (t == oldModel.vecParams.at(i)) continue;     // 20261104 ZJH 没变：不动
        if (t.eKind == WsTabKind::Roi || t.eKind == WsTabKind::Button) continue;   // 20261104 ZJH 区域 / 按钮卡上不写值（点了按此刻的模型走）：不换
        replaceCard(t);                                  // 20261104 ZJH 换掉这一张
    }
    // 20261104 ZJH ② 结果：读数与结果页签（端口条）按名字找，原地改字与标红
    for (qsizetype i = 0; i < m_model.vecResults.size() && i < oldModel.vecResults.size(); ++i) {
        const WsResultTab& r = m_model.vecResults.at(i);   // 20261104 ZJH 新的一项
        if (r == oldModel.vecResults.at(i) || r.bImage) continue;   // 20261104 ZJH 没变 / 图像结果（没有值）：不动
        for (int k = 0; k < m_pReadoutsL->count(); ++k) {           // 20261104 ZJH 图下读数（clearRow 已把旧的摘出布局）
            QWidget* w = m_pReadoutsL->itemAt(k)->widget();         // 20261104 ZJH 这一项
            if (!w || w->objectName() != QStringLiteral("readout:") + r.tabId()) continue;   // i18n: skip（对象名）——不是它
            if (auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsReadValue"))) {        // 20261104 ZJH 大字
                pValue->setText(wsReadoutText(r));   // 20261104 ZJH 新值（没有 = 「—」）
                pValue->setProperty("ng", r.bNg);    // 20261104 ZJH 没过标红
                pValue->style()->unpolish(pValue);   // 20261104 ZJH 属性选择器换了：重新套样式
                pValue->style()->polish(pValue);
            }
        }
        for (int k = 0; k < m_pResultL->count(); ++k) {             // 20261104 ZJH 结果页签行（输出端口条）
            QWidget* w = m_pResultL->itemAt(k)->widget();           // 20261104 ZJH 这一项
            if (!w || w->objectName() != QStringLiteral("result:") + r.tabId()) continue;   // i18n: skip（对象名）——不是它
            if (auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsResultValue"))) pValue->setText(r.strValue.isEmpty() ? QStringLiteral("—") : r.strValue);   // i18n: skip（值 / 占位）
        }
    }
    // 20261104 ZJH P3c ③ 读数末尾的说明项：同序同数（样子一样），大字与悬停原地改
    for (const WsReadoutNote& n : m_model.vecNotes) {
        for (int k = 0; k < m_pReadoutsL->count(); ++k) {           // 20261104 ZJH 图下读数行
            QWidget* w = m_pReadoutsL->itemAt(k)->widget();         // 20261104 ZJH 这一项
            if (!w || w->objectName() != QStringLiteral("readnote:") + n.strId) continue;   // i18n: skip（对象名）——不是它
            if (auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsReadValue"))) pValue->setText(n.strValue);   // 20261104 ZJH 新的大字
            w->setToolTip(n.strTip);                                // 20261104 ZJH 新的悬停
        }
    }
    applyTunedMarks();   // 20261104 ZJH 换上来的卡片照「调过」高亮（期内）
    update();            // 20261104 ZJH 弧线重画（换上来的卡片同位置）
}

// 20261104 ZJH P2 评审第 5 条：卡片行里换掉一张——同一位置插新的，旧的藏起、排着删（可能正处在它自己按钮的信号里：卡片上点 ‹ › 改值 → 重给模型 → 到这里）
void ToolWorkspace::replaceCard(const WsParamTab& t) {
    auto* pCards = static_cast<WrapLayout*>(m_pCardsL);   // 20261104 ZJH 卡片行的换行排布（构造时建的就是它）
    const QString strName = QStringLiteral("param:") + t.tabId();   // i18n: skip（对象名）
    for (int i = 0; i < pCards->count(); ++i) {           // 20261104 ZJH 找它在第几项
        QWidget* w = pCards->itemAt(i)->widget();         // 20261104 ZJH 这一项
        if (!w || w->objectName() != strName) continue;   // 20261104 ZJH 不是它
        QWidget* pNew = t.eKind == WsTabKind::Image ? makeImageCard(t) : makeParamTab(t);   // 20261104 ZJH 按新值造一张（输入图的值是连线、算样子，不会走到这里；照写全）
        delete pCards->takeAt(i);   // 20261104 ZJH 旧的摘出布局（布局项当场删）
        w->hide();                  // 20261104 ZJH 先藏（按名字找卡时跳过它）
        w->deleteLater();           // 20261104 ZJH 排着删
        pCards->insertWidget(i, pNew);   // 20261104 ZJH 新的插回同一位置
        pNew->show();               // 20261104 ZJH 当场露（同 rebuild：加进已显示的父部件是排队显示的）
        return;                     // 20261104 ZJH 换好了
    }
}

// 20261104 ZJH 用例看：卡片行空白处右键菜单各项（与弹出来的同一份）
QStringList ToolWorkspace::blankCardsMenuTexts() {
    QMenu menu;                                        // 20261104 ZJH 不弹，只摆
    if (!fillBlankCardsMenu(menu)) return QStringList();   // 20261104 ZJH 弹不出：空
    QStringList lst;                                   // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {             // 20261104 ZJH 逐项（子菜单是一项，字是它的标题）
        if (!pAct->isSeparator()) lst << pAct->text();  // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH P3a：宿主给某一类工具的专用卡片——插进面板上沿、卡片行旁边（换父进面板这一次），先藏着；按此刻的模型重摆一次（选着的正是这一类就露）
void ToolWorkspace::setTypeCards(const QString& strType, QWidget* pCards) {
    if (!pCards || m_pTypeCards == pCards) return;        // 20261104 ZJH 没给 / 已给过：不动
    m_strTypeCardsType = strType;                          // 20261104 ZJH 归哪一类
    m_pTypeCards = pCards;                                 // 20261104 ZJH 记下
    m_pTopL->insertWidget(m_pTopL->indexOf(m_pCardsHost) + 1, pCards, 1);   // 20261104 ZJH 紧挨着卡片行、同样吃满上沿剩下的宽（两者只露一个）
    pCards->hide();                                        // 20261104 ZJH 先藏
    rebuild();                                             // 20261104 ZJH 按此刻的模型摆（选着的正是这一类就露）
}

// 20261104 ZJH P3a 用例看：专用卡片此刻露着没有
bool ToolWorkspace::typeCardsShown() const { return m_pTypeCards && !m_pTypeCards->isHidden(); }

// 20261111 ZJH S1：宿主给某一类工具的专用面板——插进图像位（预览条前面、读数上面，换父进面板这一次），先藏着；按此刻的模型重摆一次（选着的正是这一类就露）
void ToolWorkspace::setTypePanel(const QString& strType, QWidget* pPanel) {
    if (!pPanel || m_mapTypePanels.value(strType) == pPanel) return;   // 20261111 ZJH S1：没给 / 已给过：不动
    m_mapTypePanels.insert(strType, pPanel);                           // 20261111 ZJH S1：记下，类型名 → 面板
    auto* pImageL = static_cast<QVBoxLayout*>(m_pImageHost->layout()); // 20261111 ZJH S1：图像位的竖排（构造时建的就是它）
    pImageL->insertWidget(pImageL->indexOf(m_pReadouts), pPanel, 1);   // 20261111 ZJH S1：读数那一项前面，吃满图位剩下的高（图让位时它就是主角）
    pPanel->hide();                                                    // 20261111 ZJH S1：先藏
    rebuild();                                                         // 20261111 ZJH S1：按此刻的模型摆（选着的正是这一类就露）
}

// 20261111 ZJH S1 用例看：这一类的专用面板此刻露着没有
bool ToolWorkspace::typePanelShown(const QString& strType) const {
    const QPointer<QWidget> pPanel = m_mapTypePanels.value(strType);   // 20261111 ZJH S1：这一类的面板
    return pPanel && !pPanel->isHidden();                              // 20261111 ZJH S1：给过且没藏
}

// 20261104 ZJH P3a：宿主给图下那一条带——插在读数下面（图位竖排的最后），先藏着；露不露归宿主
void ToolWorkspace::setImageStrip(QWidget* pStrip) {
    if (!pStrip || m_pImageStrip == pStrip) return;   // 20261104 ZJH 没给 / 已给过：不动
    m_pImageStrip = pStrip;                           // 20261104 ZJH 记下
    auto* pImageL = static_cast<QVBoxLayout*>(m_pImageHost->layout());   // 20261104 ZJH 图像位的竖排（构造时建的就是它）
    pImageL->insertWidget(pImageL->indexOf(m_pReadouts) + 1, pStrip, 0);  // 20261104 ZJH 读数下面（换父进图位）
    pStrip->hide();                                   // 20261104 ZJH 先藏（宿主按选中摆）
}

// 20261104 ZJH 用例看：卡片行里的卡（按摆的顺序；旧样子 = 空）
QStringList ToolWorkspace::cardKeys() const {
    QStringList lst;                                     // 20261104 ZJH 交回的标识
    if (!fieldLayout()) return lst;                      // 20261104 ZJH 旧样子没有卡片行
    for (int i = 0; i < m_pCardsL->count(); ++i) {       // 20261104 ZJH 逐项（clearRow 已把旧的摘出布局）
        QWidget* w = m_pCardsL->itemAt(i)->widget();     // 20261104 ZJH 这一项的部件
        if (w && w->objectName().startsWith(QStringLiteral("param:"))) lst << w->objectName().mid(6);   // i18n: skip（对象名前缀）——去掉「param:」
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 连接器此刻读的东西：每个引用写「工具 · 字段显示名」（整节点 / 点名只写工具），多个用顿号；没连 = 「（没连）」
QString ToolWorkspace::refShownText(const WsParamTab& t) const {
    QStringList lst;   // 20261104 ZJH 各项
    for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {   // 20261104 ZJH 引用里的每一项
        QString strField = tg.strField;   // 20261104 ZJH 缺省写字段名
        const vision::FlowNode* pSrc = m_flow.node(tg.strNode);   // 20261104 ZJH 源工具（在流程里才认显示名）
        if (pSrc && m_pRegistry && !tg.strField.isEmpty()) {      // 20261104 ZJH 有字段：找显示名
            for (const abi::FieldDesc& fd : m_pRegistry->outputFields(pSrc->strType)) {
                if (fd.strName == tg.strField && !fd.strDisplay.isEmpty()) strField = trToolField(fd.strDisplay);   // 20261104 ZJH 界面语言
            }
        }
        lst << (strField.isEmpty() ? tg.strNode : tg.strNode + QStringLiteral(" · ") + strField);   // i18n: skip（拼名字）
    }
    if (lst.isEmpty()) return t.strValue.trimmed().isEmpty() ? tr("（没连）") : t.strValue.trimmed();   // 20261104 ZJH 没连 / 拆不出引用原样写
    return lst.join(tr("、"));   // 20261104 ZJH 多个用顿号
}

// 20261104 ZJH 检测排法的输入图卡（原型「输入图 [下拉]」）：名字 + 小标在上，本体一颗下拉——点了列能读的图（单张），多张输入图开有序选择器；
// 必填没连 / 连不上本体琥珀描边（同原页签）；右键同原页签「连接自… / 断开」+「加到卡片上」
QWidget* ToolWorkspace::makeImageCard(const WsParamTab& t) {
    auto* pBox = new QWidget(m_pPanel);                                   // 20261104 ZJH 卡片框挂在面板上（弧线、行内输入按 param: 名字找它）
    pBox->setObjectName(QStringLiteral("param:") + t.tabId());            // i18n: skip（对象名）——与原页签同名（前序卡片的弧线落在它上面）
    auto* pV = new QVBoxLayout(pBox);                                     // 20261104 ZJH 竖排：名字在上、本体在下
    pV->setContentsMargins(0, 0, 0, 0);                                   // 20261104 ZJH 不留边
    pV->setSpacing(0);                                                    // 20261104 ZJH 不留缝
    const QString strName = t.strOwner.isEmpty() ? trTool(t.strLabel) : t.strOwner + QLatin1Char('.') + trTool(t.strLabel);   // 20261104 ZJH 名字（群组写「成员.名」）
    auto* pLabel = new QLabel(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160), pBox);   // 20261104 ZJH 名字过长中间省略
    pLabel->setToolTip(t.strTip.isEmpty() ? strName : strName + QStringLiteral("\n") + trTool(t.strTip));   // 20261104 ZJH 悬停全名 + 说明（多张输入图的层序要求在这里）
    pLabel->setAlignment(Qt::AlignHCenter);                               // 20261104 ZJH 居中
    applyFontRole(pLabel, FontRole::Caption);                             // 20261104 ZJH 辅助字号（同页签名字）
    pV->addWidget(wsNameRow(pLabel, t.eScope, pBox));                     // 20261104 ZJH 名字 + 小标「方案」（连线随方案）
    auto* pBody = new QFrame(pBox);                                       // 20261104 ZJH 本体
    pBody->setObjectName(QStringLiteral("wsTabBody"));                    // 20261104 ZJH 同页签本体的边框样式
    pBody->setProperty("unset", t.bUnset);                                // 20261104 ZJH 必填没连 / 连不上：琥珀描边
    auto* pH = new QHBoxLayout(pBody);                                    // 20261104 ZJH 本体横排：图标 + 下拉
    pH->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261104 ZJH 同页签本体（上下 2：卡片行竖向吃紧）
    pH->setSpacing(uiTokens().nSpace1);                                   // 20261104 ZJH 图标与下拉之间 4
    pH->addWidget(wsIconLabel(icons::kImage, IconTone::Text, pBody));     // 20261104 ZJH 图像图标
    auto* pPick = new QToolButton(pBody);                                 // 20261104 ZJH 下拉按钮
    pPick->setObjectName(QStringLiteral("wsImageSource"));                // 20261104 ZJH 用例按名字找
    const QString strShown = t.bMultiKey ? tr("%1 张（点开排顺序）").arg(vision::refsIn(t.format, t.strValue).size()) : refShownText(t);   // 20261104 ZJH 读哪张 / 多张写张数
    pPick->setText(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 200));   // 20261104 ZJH 长了中间省略
    pPick->setAccessibleName(strShown);                                   // 20261104 ZJH 读屏名（全文；用例也读它）
    pPick->setToolTip(strShown);                                          // 20261104 ZJH 悬停全文
    pPick->setIcon(themedIcon(QString::fromLatin1(icons::kChevronDown))); // 20261104 ZJH ▾：一看就知道能点开（同下拉页签）
    pPick->setIconSize(QSize(kTabIconSide, kTabIconSide));                // 20261104 ZJH 与页签里的标示图标同大
    pPick->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);              // 20261104 ZJH ▾ + 字
    pPick->setAutoRaise(true);                                            // 20261104 ZJH 扁平外观
    const QString strKey = t.tabId();                                     // 20261104 ZJH 卡片标识（回调按它认）
    // 20261104 ZJH 点了在按钮正下方弹能读的图（按此刻的候选现算；多张输入图开有序选择器）
    connect(pPick, &QToolButton::clicked, this, [this, strKey, pPick] { showImageSourceMenu(strKey, pPick->mapToGlobal(QPoint(0, pPick->height()))); });
    pH->addWidget(pPick);                                                 // 20261104 ZJH 放进本体
    pBody->setToolTip(t.bUnset ? tr("输入图还没连上：点下拉选一张") : tr("点下拉换一张输入图；右键「连接自…」"));   // 20261104 ZJH 悬停说怎么用
    pV->addWidget(pBody);                                                 // 20261104 ZJH 本体在名字下面
    for (QWidget* w : {static_cast<QWidget*>(pBox), static_cast<QWidget*>(pBody)}) {   // 20261104 ZJH 框与本体右键：同原页签的连接菜单
        w->setContextMenuPolicy(Qt::CustomContextMenu);                                // 20261104 ZJH 接自定义右键菜单
        connect(w, &QWidget::customContextMenuRequested, this, [this, w, strKey](const QPoint& pt) { showSourceMenu(strKey, w->mapToGlobal(pt)); });
    }
    return pBox;   // 20261104 ZJH 交回
}

// 20261104 ZJH 输入图卡的下拉：单张 = 能读的图逐项（现在读的那一项打勾），选一项走「连接自…」那条路；多张 = 推到下一拍开有序选择器
void ToolWorkspace::showImageSourceMenu(const QString& strTabId, const QPoint& ptGlobal) {
    const WsParamTab* pTab = paramTab(strTabId);   // 20261104 ZJH 这张卡
    if (!pTab || pTab->eKind != WsTabKind::Image) return;   // 20261104 ZJH 卡没了 / 不是输入图：不弹
    if (pTab->bMultiKey) {   // 20261104 ZJH 多张输入图：层序有语义，不一项项连
        const QString strNodeAt = m_model.strNode;   // 20261104 ZJH 点击时显示的工具
        QTimer::singleShot(0, this, [this, strTabId, strNodeAt] {   // 20261104 ZJH 推到这次点击处理之后（模态框的嵌套事件循环里这颗按钮可能被重建删掉）
            if (m_model.bValid && m_model.strNode == strNodeAt) pickMultiImages(strTabId);   // 20261104 ZJH 那一拍之前没换工具才开
        });
        return;   // 20261104 ZJH 多张到此为止
    }
    QMenu menu(this);                                  // 20261104 ZJH 栈上建菜单
    if (!fillImageSourceMenu(menu, strTabId)) return;  // 20261104 ZJH 摆不出：不弹
    menu.exec(ptGlobal);                               // 20261104 ZJH 弹出
}

// 20261104 ZJH 输入图卡下拉的各项（弹出与用例看同一份）：上游能读的图，每项「工具 · 图」；此刻读的那一项打勾；一项都没有给一句灰项
bool ToolWorkspace::fillImageSourceMenu(QMenu& menu, const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);   // 20261104 ZJH 这张卡
    if (!pTab || pTab->eKind != WsTabKind::Image || pTab->bMultiKey || !m_model.bValid || !m_pRegistry || m_bAsmMode) return false;   // 20261104 ZJH 不是单张输入图 / 没有候选可算
    const QString strNow = pTab->strValue.trimmed();   // 20261104 ZJH 此刻读的「工具.字段」
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strTabId)) {   // 20261104 ZJH 同「连接自…」的候选（群组只给组外）
        if (c.strField.isEmpty()) continue;   // 20261104 ZJH 整节点引用不是一张图
        const QString strSrc = c.strNode, strField = c.strField;   // 20261104 ZJH 拷出给菜单项用
        const QString strText = strSrc + QStringLiteral(" · ") + trToolField(c.strDisplay.isEmpty() ? c.strField : c.strDisplay);   // i18n: skip（拼名字）
        QAction* pAct = menu.addAction(strText, this, [this, strTabId, strSrc, strField] { chooseSource(strTabId, strSrc, strField); });   // 20261104 ZJH 点了 = 连接自这一项
        pAct->setCheckable(true);                                                   // 20261104 ZJH 能打勾
        pAct->setChecked(strNow == strSrc + QLatin1Char('.') + strField);           // 20261104 ZJH 此刻读的那一项打勾
    }
    if (menu.isEmpty()) menu.addAction(tr("（上游没有能读的图）"))->setEnabled(false);   // 20261104 ZJH 一项都没有：灰项说明
    return true;   // 20261104 ZJH 有菜单可弹
}

// 20261104 ZJH 用例看：输入图卡下拉里的各项
QStringList ToolWorkspace::imageCardChoices(const QString& strTabId) {
    QMenu menu;                                                    // 20261104 ZJH 不弹，只摆
    if (!fillImageSourceMenu(menu, strTabId)) return QStringList();   // 20261104 ZJH 摆不出：空
    QStringList lst;                                               // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (pAct->isEnabled() && !pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 灰项说明不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：输入图卡上写的此刻读哪张
QString ToolWorkspace::imageCardText(const QString& strTabId) const {
    const QString strName = QStringLiteral("param:") + strTabId;   // i18n: skip（对象名）
    for (QWidget* w : m_pCardsHost->findChildren<QWidget*>(strName)) {   // 20261104 ZJH 同名的新旧两个都可能在
        if (w->isHidden()) continue;   // 20261104 ZJH 旧的藏着等删
        if (auto* pPick = w->findChild<QToolButton*>(QStringLiteral("wsImageSource"))) return pPick->accessibleName();   // 20261104 ZJH 全文
    }
    return QString();   // 20261104 ZJH 不是输入图卡
}

// 20261104 ZJH 图下一项读数：数值 = 大字（上次的值，没有「—」；没过标红）+ 名与单位；图像 = 能点的小签（点了预览条显示那张图）。右键同结果页签那一份 + 「加一项读数」
QWidget* ToolWorkspace::makeReadout(const WsResultTab& r) {
    const QString strId = r.tabId();   // 20261104 ZJH 标识（回调按它认）
    const QString strName = r.strOwner.isEmpty() ? trToolField(r.strLabel) : r.strOwner + QLatin1Char('.') + trToolField(r.strLabel);   // 20261104 ZJH 名（群组写「成员.名」）
    QWidget* pOut = nullptr;   // 20261104 ZJH 交回的部件
    if (r.bImage) {            // 20261104 ZJH 图像类：小签
        auto* pBtn = new QToolButton(m_pReadouts);
        pBtn->setIcon(themedIcon(QString::fromLatin1(icons::kImage)));      // 20261104 ZJH 图像图标
        pBtn->setIconSize(QSize(kTabIconSide, kTabIconSide));                // 20261104 ZJH 同页签图标大小
        pBtn->setText(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160));   // 20261104 ZJH 名
        pBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);              // 20261104 ZJH 图标 + 字
        pBtn->setToolTip(tr("点一下：预览条显示「%1」这张图").arg(strName));   // 20261104 ZJH 悬停说点了干什么
        connect(pBtn, &QToolButton::clicked, this, [this, strId] { clickReadoutImage(strId); });   // 20261104 ZJH 与用例同一条路
        pOut = pBtn;           // 20261104 ZJH 交回它
    } else {                   // 20261104 ZJH 数值类：大字 + 名与单位
        auto* pBox = new QFrame(m_pReadouts);
        auto* pV = new QVBoxLayout(pBox);                 // 20261104 ZJH 竖排：大字在上、名在下（原型 .read）
        pV->setContentsMargins(0, 0, 0, 0);               // 20261104 ZJH 不留边
        pV->setSpacing(0);                                // 20261104 ZJH 不留缝
        auto* pValue = new QLabel(wsReadoutText(r), pBox);   // 20261104 ZJH 大字：上次的值，没有「—」
        pValue->setObjectName(QStringLiteral("wsReadValue"));   // 20261104 ZJH 样式表按名字着色（没过标红）
        pValue->setProperty("ng", r.bNg);                 // 20261104 ZJH 没过
        QFont f = Theme::fontFor(Theme::instance().tokens(), FontRole::Title);   // 20261104 ZJH 标题字号、加粗（原型 18px 粗）
        pValue->setFont(f);                               // 20261104 ZJH 套上
        pValue->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261104 ZJH 能选中复制
        pValue->setContextMenuPolicy(Qt::NoContextMenu);  // 20261104 ZJH 右键交给读数框（不出标签自己的复制菜单）
        pV->addWidget(pValue);                            // 20261104 ZJH 大字
        auto* pCapRow = new QWidget(pBox);                // 20261104 ZJH 名与单位一行（开放了的前面一个菱形）
        auto* pCapL = new QHBoxLayout(pCapRow);           // 20261104 ZJH 横排
        pCapL->setContentsMargins(0, 0, 0, 0);            // 20261104 ZJH 不留边
        pCapL->setSpacing(uiTokens().nSpace1);            // 20261104 ZJH 4
        if (!r.strExposed.isEmpty()) {                    // 20261104 ZJH 开放了：主色小菱形（同结果页签），悬停说开放名
            QLabel* pMark = wsIconLabel(icons::kDiamond, IconTone::Accent, pCapRow);
            pMark->setObjectName(QStringLiteral("wsExposeMark"));   // 20261104 ZJH 用例按名字找
            pMark->setToolTip(tr("配方结果「%1」（在步骤条「输出」那一页改名、改位号）").arg(r.strExposed));   // 20261104 ZJH 同结果页签那一句
            pCapL->addWidget(pMark);                      // 20261104 ZJH 放在名字前面
        }
        const QString strCap = r.strUnit.trimmed().isEmpty() ? strName : strName + QLatin1Char(' ') + r.strUnit.trimmed();   // 20261104 ZJH 「名 单位」（原型「边位置 px」）
        auto* pCap = new QLabel(fontMetrics().elidedText(strCap, Qt::ElideMiddle, 180), pCapRow);   // 20261104 ZJH 长了中间省略
        pCap->setObjectName(QStringLiteral("wsReadCaption"));   // 20261104 ZJH 样式表给次要色
        pCap->setProperty("fullText", strCap);           // 20261104 ZJH 全文（用例读）
        applyFontRole(pCap, FontRole::Caption);          // 20261104 ZJH 辅助字号
        pCapL->addWidget(pCap);                          // 20261104 ZJH 名与单位
        pCapL->addStretch(1);                            // 20261104 ZJH 靠左
        pV->addWidget(pCapRow);                          // 20261104 ZJH 放在大字下面
        pBox->setToolTip(strCap + QStringLiteral("\n") + tr("右键：连接至… / 设上下限… / 设为配方结果 / 加一项读数"));   // 20261104 ZJH 悬停说右键能做什么
        pOut = pBox;           // 20261104 ZJH 交回它
    }
    pOut->setObjectName(QStringLiteral("readout:") + strId);   // i18n: skip（对象名）——不与端口条的「result:」同名（弧线落点认那一个）
    pOut->setContextMenuPolicy(Qt::CustomContextMenu);          // 20261104 ZJH 接自定义右键菜单
    connect(pOut, &QWidget::customContextMenuRequested, this, [this, pOut, strId](const QPoint& pt) {
        QMenu menu(this);                                 // 20261104 ZJH 栈上建菜单
        if (!fillReadoutMenu(menu, strId)) return;        // 20261104 ZJH 摆不出：不弹
        menu.exec(pOut->mapToGlobal(pt));                 // 20261104 ZJH 在按下处弹出
    });
    return pOut;   // 20261104 ZJH 交回
}

// 20261104 ZJH 读数的右键：结果页签那一份（连接至、断开、设上下限、开放、收起）+ 「加一项读数」（原结果「+」那一份候选）
bool ToolWorkspace::fillReadoutMenu(QMenu& menu, const QString& strTabId) {
    if (!fillTargetMenu(menu, strTabId, true)) return false;   // 20261104 ZJH 同结果页签（弹不出 = 不弹）
    if (!m_model.bGroup) {                                     // 20261104 ZJH 群组不能加结果
        if (!menu.isEmpty()) menu.addSeparator();              // 20261104 ZJH 与前面的项隔开
        fillMoreResultsMenu(*menu.addMenu(tr("加一项读数")));   // 20261104 ZJH 子菜单
    }
    return true;   // 20261104 ZJH 有菜单可弹
}

// 20261104 ZJH 用例看：图下读数（按摆的顺序）
QStringList ToolWorkspace::readoutFields() const {
    QStringList lst;                                       // 20261104 ZJH 交回的标识
    if (m_pReadouts->isHidden()) return lst;               // 20261104 ZJH 不露：空
    for (int i = 0; i < m_pReadoutsL->count(); ++i) {      // 20261104 ZJH 逐项（clearRow 已把旧的摘出布局）
        QWidget* w = m_pReadoutsL->itemAt(i)->widget();    // 20261104 ZJH 这一项
        if (w && w->objectName().startsWith(QStringLiteral("readout:"))) lst << w->objectName().mid(8);   // i18n: skip（对象名前缀）——去掉「readout:」
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：某一项读数上的字——数值「大字 | 名 单位」、图像「名」
QString ToolWorkspace::readoutText(const QString& strTabId) const {
    for (int i = 0; i < m_pReadoutsL->count(); ++i) {      // 20261104 ZJH 逐项
        QWidget* w = m_pReadoutsL->itemAt(i)->widget();    // 20261104 ZJH 这一项
        if (!w || w->objectName() != QStringLiteral("readout:") + strTabId) continue;   // 20261104 ZJH 不是它
        if (auto* pBtn = qobject_cast<QToolButton*>(w)) return pBtn->text();             // 20261104 ZJH 图像小签：名
        auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsReadValue"));             // 20261104 ZJH 大字
        auto* pCap = w->findChild<QLabel*>(QStringLiteral("wsReadCaption"));             // 20261104 ZJH 名与单位
        return (pValue ? pValue->text() : QString()) + QStringLiteral(" | ") + (pCap ? pCap->property("fullText").toString() : QString());   // i18n: skip（用例拼接）
    }
    return QString();   // 20261104 ZJH 没有这一项
}

// 20261104 ZJH 用例看：某一项标红了没有
bool ToolWorkspace::readoutNg(const QString& strTabId) const {
    for (int i = 0; i < m_pReadoutsL->count(); ++i) {      // 20261104 ZJH 逐项
        QWidget* w = m_pReadoutsL->itemAt(i)->widget();    // 20261104 ZJH 这一项
        if (!w || w->objectName() != QStringLiteral("readout:") + strTabId) continue;   // 20261104 ZJH 不是它
        auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsReadValue"));             // 20261104 ZJH 大字
        return pValue && pValue->property("ng").toBool();                                // 20261104 ZJH 标没标
    }
    return false;   // 20261104 ZJH 没有这一项
}

// 20261104 ZJH P3c（设计 §4 P3「卡尺：图下读数……可选的边几条、位置跟着谁走」，原型 caliperReads）：读数末尾的一项说明——同数值读数的样子（大字 + 名），
// 但不是结果字段：没有自己的右键（交给读数行：「加一项读数」）、不标红。数字（「2」「—」）用标题字号，文字（「跟随：轮廓匹配」）小一号，免得一行放不下
QWidget* ToolWorkspace::makeReadoutNote(const WsReadoutNote& n) {
    auto* pBox = new QFrame(m_pReadouts);
    pBox->setObjectName(QStringLiteral("readnote:") + n.strId);   // i18n: skip（对象名）——不与结果读数「readout:」同名（readoutFields 只列结果）
    pBox->setContextMenuPolicy(Qt::NoContextMenu);                // 20261104 ZJH 右键交给读数行
    pBox->setToolTip(n.strTip);                                   // 20261104 ZJH 悬停全文
    auto* pV = new QVBoxLayout(pBox);                 // 20261104 ZJH 竖排：大字在上、名在下
    pV->setContentsMargins(0, 0, 0, 0);               // 20261104 ZJH 不留边
    pV->setSpacing(0);                                // 20261104 ZJH 不留缝
    auto* pValue = new QLabel(n.strValue, pBox);      // 20261104 ZJH 大字
    pValue->setObjectName(QStringLiteral("wsReadValue"));   // 20261104 ZJH 同数值读数的样式（不打 ng：说明项不判过不过）
    bool bNum = false;                                // 20261104 ZJH 是不是数（或占位横线）
    static_cast<void>(n.strValue.toDouble(&bNum));    // 20261104 ZJH 试着按数读（只要读没读成）
    pValue->setFont(Theme::fontFor(Theme::instance().tokens(), bNum || n.strValue == QStringLiteral("—") ? FontRole::Title : FontRole::Subtitle));   // i18n: skip（占位横线）——数大、字小一号
    pValue->setContextMenuPolicy(Qt::NoContextMenu);  // 20261104 ZJH 右键交给读数行
    pV->addWidget(pValue);                            // 20261104 ZJH 大字
    auto* pCap = new QLabel(n.strCaption, pBox);      // 20261104 ZJH 名
    pCap->setObjectName(QStringLiteral("wsReadCaption"));   // 20261104 ZJH 样式表给次要色
    applyFontRole(pCap, FontRole::Caption);           // 20261104 ZJH 辅助字号
    pCap->setContextMenuPolicy(Qt::NoContextMenu);    // 20261104 ZJH 右键交给读数行
    pV->addWidget(pCap);                              // 20261104 ZJH 放在大字下面
    return pBox;   // 20261104 ZJH 交回
}

// 20261104 ZJH P3c 用例看：读数末尾的说明项（按摆的顺序；读数行藏着 = 空）
QStringList ToolWorkspace::readoutNoteIds() const {
    QStringList lst;                                       // 20261104 ZJH 交回的标识
    if (m_pReadouts->isHidden()) return lst;               // 20261104 ZJH 不露：空
    for (int i = 0; i < m_pReadoutsL->count(); ++i) {      // 20261104 ZJH 逐项（clearRow 已把旧的摘出布局）
        QWidget* w = m_pReadoutsL->itemAt(i)->widget();    // 20261104 ZJH 这一项
        if (w && w->objectName().startsWith(QStringLiteral("readnote:"))) lst << w->objectName().mid(9);   // i18n: skip（对象名前缀）——去掉「readnote:」
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH P3c 用例看：某一项说明上的字「大字 | 名」
QString ToolWorkspace::readoutNoteText(const QString& strId) const {
    for (int i = 0; i < m_pReadoutsL->count(); ++i) {      // 20261104 ZJH 逐项
        QWidget* w = m_pReadoutsL->itemAt(i)->widget();    // 20261104 ZJH 这一项
        if (!w || w->objectName() != QStringLiteral("readnote:") + strId) continue;   // 20261104 ZJH 不是它
        auto* pValue = w->findChild<QLabel*>(QStringLiteral("wsReadValue"));          // 20261104 ZJH 大字
        auto* pCap = w->findChild<QLabel*>(QStringLiteral("wsReadCaption"));          // 20261104 ZJH 名
        return (pValue ? pValue->text() : QString()) + QStringLiteral(" | ") + (pCap ? pCap->text() : QString());   // i18n: skip（用例拼接）
    }
    return QString();   // 20261104 ZJH 没有这一项
}

// 20261104 ZJH 用例口：点图像类读数小签——按成员 / 字段交编辑器（预览条显示那张图）
bool ToolWorkspace::clickReadoutImage(const QString& strTabId) {
    const WsResultTab* pRes = findResultTab(m_model, strTabId);   // 20261104 ZJH 这一项
    if (!m_model.bValid || !pRes || !pRes->bImage) return false;   // 20261104 ZJH 没有 / 不是图像
    emit resultImageRequested(ownerOrSelf(m_model, pRes->strOwner), pRes->strField);   // 20261104 ZJH 工具（群组里是成员）+ 字段
    return true;   // 20261104 ZJH 发出去了
}

// 20261104 ZJH 按模型摆标题条上那一句：检测排法、选了工具才露；各段一个标签（标黄的段琥珀色），段间「 · 」；悬停全文 + 怎么改
void ToolWorkspace::refreshInputLine() {
    if (!m_pInputLine) return;   // 20261104 ZJH 构造之前不摆
    const bool bShow = fieldLayout() && m_model.bValid;                                      // 20261104 ZJH 该不该露
    m_vecInputSegs = bShow ? wsInputSegments(m_model) : QVector<WsInputSeg>();               // 20261104 ZJH 此刻的各段
    // 20261104 ZJH 收掉旧标签（弹簧留着）：藏起、排着删
    while (m_pInputLineL->count() > 1) {
        QLayoutItem* pItem = m_pInputLineL->takeAt(0);   // 20261104 ZJH 从头摘
        if (QWidget* w = pItem->widget()) {              // 20261104 ZJH 是标签
            w->hide();                                   // 20261104 ZJH 先藏
            w->deleteLater();                            // 20261104 ZJH 排着删（可能正在它外壳的按下处理里）
        }
        delete pItem;                                    // 20261104 ZJH 布局项当场删
    }
    int nAt = 0;   // 20261104 ZJH 插到第几项（弹簧前面）
    for (int i = 0; i < m_vecInputSegs.size(); ++i) {   // 20261104 ZJH 逐段
        if (i > 0) {   // 20261104 ZJH 段间分隔
            auto* pSep = new QLabel(QStringLiteral(" · "), m_pInputLine);   // i18n: skip（分隔符）
            pSep->setObjectName(QStringLiteral("wsInputSeg"));               // 20261104 ZJH 同段的次要色
            pSep->setAttribute(Qt::WA_TransparentForMouseEvents);           // 20261104 ZJH 点它落到外壳
            m_pInputLineL->insertWidget(nAt++, pSep);                        // 20261104 ZJH 插进去
        }
        auto* pSeg = new QLabel(m_vecInputSegs[i].strText, m_pInputLine);    // 20261104 ZJH 这一段
        pSeg->setObjectName(QStringLiteral("wsInputSeg"));                   // 20261104 ZJH 样式表按名字着色
        pSeg->setProperty("warn", m_vecInputSegs[i].bWarn);                 // 20261104 ZJH 标黄
        pSeg->setAttribute(Qt::WA_TransparentForMouseEvents);               // 20261104 ZJH 点它落到外壳
        m_pInputLineL->insertWidget(nAt++, pSeg);                            // 20261104 ZJH 插进去
    }
    const bool bAny = !m_vecInputSegs.isEmpty();   // 20261104 ZJH 有字
    m_pInputLine->setToolTip(bAny ? wsInputLine(m_vecInputSegs) + QStringLiteral("\n") + tr("点一下：改连接（连接自… / 断开）") : QString());   // 20261104 ZJH 悬停全文 + 怎么改
    m_pInputLine->setVisible(bShow && bAny);       // 20261104 ZJH 露 / 藏
}

// 20261104 ZJH 用例看：标题条上那一句
QString ToolWorkspace::inputLineText() const { return m_pInputLine->isHidden() ? QString() : wsInputLine(m_vecInputSegs); }

// 20261104 ZJH 用例看：有没有标黄的段
bool ToolWorkspace::inputLineWarn() const {
    if (m_pInputLine->isHidden()) return false;   // 20261104 ZJH 不露
    for (const WsInputSeg& s : m_vecInputSegs) {
        if (s.bWarn) return true;   // 20261104 ZJH 有一段标黄
    }
    return false;   // 20261104 ZJH 都不黄
}

// 20261104 ZJH 标题那一句点开的菜单：只有一个连接器 = 直接是它的「连接自… / 断开」；几个 = 每个一个子菜单（标题写参数名）。第一个工具那一句没有可改的
bool ToolWorkspace::fillInputMenu(QMenu& menu) {
    if (!fieldLayout() || !m_model.bValid || m_bAsmMode) return false;   // 20261104 ZJH 不露 / 装配：不弹
    QStringList lstIds;   // 20261104 ZJH 有连接器的段
    for (const WsInputSeg& s : m_vecInputSegs) {
        if (!s.strTabId.isEmpty()) lstIds << s.strTabId;   // 20261104 ZJH 只要连接器那几段
    }
    if (lstIds.isEmpty()) return false;                     // 20261104 ZJH 没有可改的
    if (lstIds.size() == 1) return fillSourceMenu(menu, lstIds.first());   // 20261104 ZJH 一个：直接摆它的
    for (const QString& strId : lstIds) {                   // 20261104 ZJH 几个：每个一个子菜单
        const WsParamTab* pTab = paramTab(strId);           // 20261104 ZJH 它的页签模型（取名字）
        if (!pTab) continue;                                // 20261104 ZJH 不在（不会发生）
        const QString strName = pTab->strOwner.isEmpty() ? trTool(pTab->strLabel) : pTab->strOwner + QLatin1Char('.') + trTool(pTab->strLabel);   // 20261104 ZJH 子菜单标题
        QMenu* pSub = menu.addMenu(strName);                // 20261104 ZJH 子菜单
        if (!fillSourceMenu(*pSub, strId)) pSub->setEnabled(false);   // 20261104 ZJH 摆不出：灰着
    }
    return !menu.isEmpty();   // 20261104 ZJH 有菜单可弹
}

// 20261104 ZJH 用例看：标题那一句点开的菜单各项（子菜单写标题；分隔线不算）
QStringList ToolWorkspace::inputMenuTexts() {
    QMenu menu;                                   // 20261104 ZJH 不弹，只摆
    if (!fillInputMenu(menu)) return QStringList();   // 20261104 ZJH 弹不出：空
    QStringList lst;                              // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：某张卡右键菜单各项（输入图卡 = 连接菜单 + 加到卡片上；别的卡 = 可编辑页签菜单）
QStringList ToolWorkspace::cardMenuTexts(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);   // 20261104 ZJH 这张卡
    if (!pTab) return QStringList();               // 20261104 ZJH 没有
    QMenu menu;                                    // 20261104 ZJH 不弹，只摆
    bool bOk = false;                              // 20261104 ZJH 摆没摆出
    if (pTab->eKind == WsTabKind::Image || pTab->eKind == WsTabKind::Ref) {   // 20261104 ZJH 连接器卡：同 showSourceMenu
        bOk = fillSourceMenu(menu, strTabId);      // 20261104 ZJH 连接菜单
        if (bOk && fieldLayout() && !m_model.bGroup) {   // 20261104 ZJH 检测排法另加「加到卡片上」
            menu.addSeparator();                         // 20261104 ZJH 隔开
            fillMoreParamsMenu(*menu.addMenu(tr("加到卡片上")));   // 20261104 ZJH 子菜单
        }
    } else {
        bOk = fillNumberMenu(menu, strTabId);      // 20261104 ZJH 可编辑卡：同 showNumberMenu
    }
    if (!bOk) return QStringList();                // 20261104 ZJH 摆不出：空
    QStringList lst;                               // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：「加到卡片上」子菜单各项（档名小节、灰项说明不算）
QStringList ToolWorkspace::addCardMenuTexts() {
    QMenu menu;                    // 20261104 ZJH 不弹，只摆
    fillMoreParamsMenu(menu);      // 20261104 ZJH 同子菜单那一份
    QStringList lst;               // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator() && pAct->isEnabled()) lst << pAct->text();   // 20261104 ZJH addSection 是分隔类的项；灰项说明不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：某一项读数右键菜单各项（子菜单写标题；分隔线不算）
QStringList ToolWorkspace::readoutMenuTexts(const QString& strTabId) {
    QMenu menu;                                        // 20261104 ZJH 不弹，只摆
    if (!fillReadoutMenu(menu, strTabId)) return QStringList();   // 20261104 ZJH 弹不出：空
    QStringList lst;                                   // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 用例看：「加一项读数」子菜单各项（灰项说明不算）
QStringList ToolWorkspace::addReadoutMenuTexts() {
    QMenu menu;                    // 20261104 ZJH 不弹，只摆
    fillMoreResultsMenu(menu);     // 20261104 ZJH 同子菜单那一份
    QStringList lst;               // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator() && pAct->isEnabled()) lst << pAct->text();   // 20261104 ZJH 灰项说明不算
    }
    return lst;   // 20261104 ZJH 交回
}

}  // namespace quartz::ui
