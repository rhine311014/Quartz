// 20261011 ZJH Q2b-T5 工具工作区（见头文件）
#include "ToolWorkspace.h"
#include "EditorKeys.h"     // keys::undo / redo：撤销快捷键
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
    using QLineEdit::QLineEdit;
    std::function<void()> fnEscape;   // 20261021 ZJH 宿主给：关掉、不提交

protected:
    void keyPressEvent(QKeyEvent* pEvent) override {
        if (pEvent->key() == Qt::Key_Escape && fnEscape) {   // 20261021 ZJH Esc：放弃这次输入
            fnEscape();
            return;
        }
        QLineEdit::keyPressEvent(pEvent);
    }
};

class WsVertLabel : public QWidget {
public:
    explicit WsVertLabel(QWidget* pParent) : QWidget(pParent) { setFixedWidth(kNameTagW); }   // 20261028 ZJH 签宽取常量（卡片行缩进按它算）
    void setText(const QString& str) {
        m_str = str;
        setToolTip(str);
        update();
    }
    QString text() const { return m_str; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemeTokens& t = Theme::instance().tokens();
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(1, 4, -1, -4), t.nRadiusSm, t.nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 4）
        p.fillPath(path, t.colorPrimary);
        p.setPen(t.colorOnAccent);
        p.translate(width() / 2.0, height() / 2.0);
        p.rotate(90.0);
        const QFontMetrics fm(font());
        const QString str = fm.elidedText(m_str, Qt::ElideRight, std::max(10, height() - 16));
        p.drawText(QRect(-(height() - 16) / 2, -fm.height() / 2, height() - 16, fm.height()), Qt::AlignCenter, str);
    }

private:
    QString m_str;   // 20261011 ZJH 文字
};

// 20261011 ZJH 结果页签的身体：按住拖出去 = 带着「节点.字段」去放置区
class WsDragFrame : public QFrame {
public:
    WsDragFrame(const QString& strNode, const QString& strField, QWidget* pParent) : QFrame(pParent), m_strNode(strNode), m_strField(strField) {}

protected:
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton) m_ptPress = pEvent->position().toPoint();
        QFrame::mousePressEvent(pEvent);
    }
    void mouseMoveEvent(QMouseEvent* pEvent) override {
        if (!(pEvent->buttons() & Qt::LeftButton)) return;
        if ((pEvent->position().toPoint() - m_ptPress).manhattanLength() < QApplication::startDragDistance()) return;
        auto* pMime = new QMimeData();
        pMime->setData(QLatin1String(kMimeResult), (m_strNode + QLatin1Char('\n') + m_strField).toUtf8());
        auto* pDrag = new QDrag(this);
        pDrag->setMimeData(pMime);
        pDrag->exec(Qt::LinkAction);
    }

private:
    QString m_strNode, m_strField;   // 20261011 ZJH 负载
    QPoint m_ptPress;                // 20261011 ZJH 按下点
};

// 20261011 ZJH 放置区：接结果页签拖来的负载
class WsDropZone : public QFrame {
public:
    std::function<void(const QString& strNode, const QString& strField, const QPoint& ptGlobal)> fnDropped;   // 20261011 ZJH 放下了
    explicit WsDropZone(QWidget* pParent) : QFrame(pParent) { setAcceptDrops(true); }

protected:
    void dragEnterEvent(QDragEnterEvent* pEvent) override {
        if (pEvent->mimeData()->hasFormat(QLatin1String(kMimeResult))) {
            pEvent->acceptProposedAction();
            setProperty("hot", true);   // 20261011 ZJH 拖进来：变蓝（样式表按属性）
            style()->unpolish(this);
            style()->polish(this);
        }
    }
    void dragLeaveEvent(QDragLeaveEvent*) override {
        setProperty("hot", false);
        style()->unpolish(this);
        style()->polish(this);
    }
    void dropEvent(QDropEvent* pEvent) override {
        setProperty("hot", false);
        style()->unpolish(this);
        style()->polish(this);
        const QStringList lst = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kMimeResult))).split(QLatin1Char('\n'));
        if (lst.size() != 2 || !fnDropped) return;
        pEvent->acceptProposedAction();
        fnDropped(lst.at(0), lst.at(1), mapToGlobal(pEvent->position().toPoint()));
    }
};

// 20261011 ZJH 数值页签的值：双击 = 请工作区就地开输入框（不弹窗）
class WsValueLabel : public QLabel {
public:
    std::function<void()> fnEdit;   // 20261011 ZJH 双击
    using QLabel::QLabel;

protected:
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnEdit) fnEdit();
    }
};

// 20261011 ZJH 卡片：双击切到那个工具
class WsCardFrame : public QFrame {
public:
    std::function<void()> fnActivated;   // 20261011 ZJH 双击
    using QFrame::QFrame;

protected:
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnActivated) fnActivated();
    }
};

// 20261011 ZJH 画一条从 a 到 b 的竖向 S 形弧线，b 端画朝下的小箭头
void drawArc(QPainter& p, const QPointF& a, const QPointF& b, const QColor& c, bool bDashed) {
    QPen pen(c, 2.0);
    if (bDashed) pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    QPainterPath path(a);
    const double dMid = (a.y() + b.y()) / 2.0;   // 20261011 ZJH 中段高度
    path.cubicTo(QPointF(a.x(), dMid), QPointF(b.x(), dMid), b);
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(QPolygonF{b, b + QPointF(-5.0, -8.0), b + QPointF(5.0, -8.0)});
}

// 20261011 ZJH Q2d-T11：按标识找页签（普通工具 = 键；群组 = 「成员.键」）
const WsParamTab* findParamTab(const WsModel& m, const QString& strId) {
    for (const WsParamTab& t : m.vecParams) {
        if (t.tabId() == strId) return &t;
    }
    return nullptr;
}
const WsResultTab* findResultTab(const WsModel& m, const QString& strId) {
    for (const WsResultTab& r : m.vecResults) {
        if (r.tabId() == strId) return &r;
    }
    return nullptr;
}
// 20261011 ZJH Q2d-T11：页签 / 卡片这一头是哪个工具（群组 = 成员；普通 = 本工具）
QString ownerOrSelf(const WsModel& m, const QString& strOwner) { return strOwner.isEmpty() ? m.strNode : strOwner; }
// 20261011 ZJH Q2d-T11：参数页签「连接自…」的候选（群组只给组外、且不在群组下游的）。标识不是页签时按「本工具的键」算（同原来）
QVector<FieldCand> sourcesOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsParamTab* pTab = findParamTab(m, strId);
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;
    const QString strKey = pTab ? pTab->strKey : strId;
    return m.bGroup ? groupParamSources(flow, registry, m.lstMembers, strOwner, strKey) : paramSources(flow, registry, strOwner, strKey);
}
// 20261011 ZJH Q2d-T11：结果页签「连接至…」的候选（群组只给组外、且不在群组上游的）
QVector<ResultTarget> targetsOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsResultTab* pTab = findResultTab(m, strId);
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;
    const QString strField = pTab ? pTab->strField : strId;
    return m.bGroup ? groupResultTargets(flow, registry, m.lstMembers, strOwner, strField) : resultTargets(flow, registry, strOwner, strField);
}

}  // namespace

ToolWorkspace::ToolWorkspace(QWidget* pParent) : QWidget(pParent) {
    // 20261028 ZJH P3-i（设计 §9，用户选原型 A「要标题条」）：顶上一条 28 px「工具面板」区块标题条贴边（选了工具写「工具面板 · 名字」），
    // 下面原来的卡片行 / 面板 / 放置区另起一层留边
    auto* pOuter = new QVBoxLayout(this);   // 20261028 ZJH 外层：标题条 + 内容，不留边、不留缝
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pOuter->setSpacing(0);   // 20261028 ZJH 标题条与内容之间不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kToolPanel), tr("工具面板"), this);   // 20261028 ZJH 图标 + 「工具面板」（rebuild 按选中的工具改字）
    pOuter->addWidget(m_pHeader);   // 20261028 ZJH 标题条在最上
    auto* pV = new QVBoxLayout();           // 20261028 ZJH 内容层（原来直接挂在本部件上）
    // 20261028 ZJH P3-i：左右 12、上 4、下不留（原 10 / 8 / 10 / 6，取刻度令牌）——上面已有标题条隔开；最底下的放置区挪到外层另起一行（见 pFoot）。
    // 调机态整窗高度贴着 900（用例「12 个后续卡片时窗口最小尺寸不超过 1600×900」），标题条多占的 28 px 要从这一列里省回来
    pV->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace1, uiTokens().nSpace3, 0);   // 20261028 ZJH 左右 12、上 4、下 0
    pV->setSpacing(kRowGap);
    pOuter->addLayout(pV, 1);   // 20261028 ZJH 内容层吃掉其余高度
    // 20261021 ZJH Q17-P4：装配工位左上「‹ 阶段板」（缺省不露；宿主 setBackButton 给字才露）
    // 20261028 ZJH P3-g（审核 V12）：没选工具时的一句话（原来是这里左上角一行普通字）改成空状态，挪进右侧快速信息页（见下面 pInfoBody）——
    // 摆在这一列里会多占一百多像素的最小高度，调机态整窗被撑高、出屏（界面设计器用例「窗口不超过 1600 × 900」实测撑到 943）
    // 20261011 ZJH 上方卡片行：前序（左）、输入触发（右）
    m_pPredRow = new QWidget(this);
    auto* pPredRowL = new QHBoxLayout(m_pPredRow);
    pPredRowL->setContentsMargins(cardRowIndent(), 0, 0, 0);   // 20261011 ZJH 让开名称签（20261028 ZJH P3-gi 评审 6：按几何算、与参数列对齐，原写死 36）
    m_pPredL = new QHBoxLayout();
    m_pTrigInL = new QHBoxLayout();
    pPredRowL->addLayout(m_pPredL);
    pPredRowL->addStretch(1);
    pPredRowL->addLayout(m_pTrigInL);
    m_pPredWrap = wrapHScroll(m_pPredRow);   // 20261021 ZJH Q17-P4：记下外壳（装配模式整行藏）
    pV->addWidget(m_pPredWrap);   // 20261011 ZJH Q2b 评审 C3：卡片多了横向滚，不撑最小宽度
    // 20261011 ZJH 面板
    m_pPanel = new QFrame(this);
    m_pPanel->setObjectName(QStringLiteral("wsPanel"));
    auto* pGrid = new QGridLayout(m_pPanel);
    pGrid->setContentsMargins(uiTokens().nSpace1, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 6, 4)
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setHorizontalSpacing(6)
    pGrid->setVerticalSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setVerticalSpacing(6)（6 在 4 / 8 正中，取小的一档：这一列竖向吃紧）

    auto* pName = new WsVertLabel(m_pPanel);
    pName->setObjectName(QStringLiteral("wsName"));
    m_pNameTab = pName;   // 20261011 ZJH 名称签
    pGrid->addWidget(pName, 0, 0, 3, 1);
    // 20261011 ZJH 上沿：参数页签 + 「+」 + … + 「⚡ 触发器」 + ×
    auto* pTop = new QHBoxLayout();
    // 20261021 ZJH Q17-P4：装配工位左上「‹ 阶段板」（缺省不露；宿主 setBackButton 给字才露）。
    // 20261021 ZJH Q17 交测后用户 21:31：放进参数行最左（原来单独占一行，面板上面空出一条）
    m_pBtnBack = new QToolButton(m_pPanel);
    m_pBtnBack->setObjectName(QStringLiteral("wsBack"));
    m_pBtnBack->setAutoRaise(true);
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字里的 ‹）
    m_pBtnBack->setIconSize(QSize(16, 16));                                       // 20261028 ZJH 16 逻辑像素
    m_pBtnBack->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                // 20261028 ZJH 图标 + 字（QToolButton 缺省只露图标）
    m_pBtnBack->hide();
    connect(m_pBtnBack, &QToolButton::clicked, this, &ToolWorkspace::backRequested);
    pTop->addWidget(m_pBtnBack, 0, Qt::AlignTop);
    auto* pParamBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：参数页签 + 「+」一起装进横向滚动区
    auto* pParamBoxL = new QHBoxLayout(pParamBox);
    pParamBoxL->setContentsMargins(0, 0, 0, 0);
    m_pParamL = new QHBoxLayout();
    m_pParamL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pParamBoxL->addLayout(m_pParamL);
    m_pBtnAddParam = new QToolButton(pParamBox);
    m_pBtnAddParam->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    m_pBtnAddParam->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    m_pBtnAddParam->setToolTip(tr("把其余参数加成页签（按现场 / 判定 / 专家分组）"));
    m_pBtnAddParam->setAccessibleName(m_pBtnAddParam->toolTip());              // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pParamBoxL->addWidget(m_pBtnAddParam, 0, Qt::AlignTop);
    pParamBoxL->addStretch(1);
    pTop->addWidget(wrapHScroll(pParamBox), 1);
    // 20261021 ZJH Q17-P1（设计 R1）：右上训练区——现场档的区域与按钮（MERLIC 工具面板右上的训练参数），在「⚡ 触发器」左边
    auto* pTrain = new QFrame(m_pPanel);
    pTrain->setObjectName(QStringLiteral("wsTrainZone"));
    m_pTrainL = new QHBoxLayout(pTrain);
    m_pTrainL->setContentsMargins(0, 0, 0, 0);
    m_pTrainL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pTop->addWidget(pTrain, 0, Qt::AlignTop);
    // 20261027 ZJH P2-h4（裁定 h-10）：「更多设置…」在训练区右边（缺省不露；宿主按工具开）
    m_pBtnMore = new QToolButton(m_pPanel);
    m_pBtnMore->setObjectName(QStringLiteral("wsMore"));
    m_pBtnMore->setAutoRaise(true);
    m_pBtnMore->setText(tr("更多设置…"));
    m_pBtnMore->setToolTip(tr("规则表、穴位示教、幅值曲线拖阈值、标准形状、模板包导出导入这几样还在节点设置窗口里：从这里打开"));
    m_pBtnMore->hide();
    connect(m_pBtnMore, &QToolButton::clicked, this, &ToolWorkspace::moreRequested);
    pTop->addWidget(m_pBtnMore, 0, Qt::AlignTop);
    auto* pTrigIn = new QFrame(m_pPanel);
    pTrigIn->setObjectName(QStringLiteral("wsTrigIn"));
    auto* pTrigInL = new QHBoxLayout(pTrigIn);
    pTrigInL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pTrigInL->addWidget(wsIconLabel(icons::kTrigger, IconTone::Accent, pTrigIn));   // 20261028 ZJH P3-b：闪电图标（原字里的 ⚡），强调色
    auto* pTrigInLabel = new QLabel(tr("触发器"), pTrigIn);                         // 20261028 ZJH P3-b：字里去掉了 ⚡
    pTrigInL->addWidget(pTrigInLabel);
    auto* pTrigInPlus = new QToolButton(pTrigIn);
    pTrigInPlus->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    pTrigInPlus->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    pTrigInPlus->setToolTip(tr("加一条触发连接：那个工具跑完才跑这个"));
    pTrigInPlus->setAccessibleName(pTrigInPlus->toolTip());                // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pTrigInL->addWidget(pTrigInPlus);
    pTrigIn->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pTrigInTab = pTrigIn;
    pTop->addWidget(pTrigIn, 0, Qt::AlignTop);
    m_pBtnDelete = new QToolButton(m_pPanel);
    // 20261028 ZJH P3-b：删除（垃圾桶）图标（原 × 字）。P3-e 评审：只有图标的工具按钮挂 tone 属性只换字色、对图标无效——直接用 NG 色图标
    m_pBtnDelete->setIcon(themedIcon(QString::fromLatin1(icons::kDelete), IconTone::Ng));
    m_pBtnDelete->setIconSize(QSize(16, 16));                                  // 20261028 ZJH 16 逻辑像素
    m_pBtnDelete->setToolTip(tr("删除这个工具"));
    m_pBtnDelete->setAccessibleName(m_pBtnDelete->toolTip());                  // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pTop->addWidget(m_pBtnDelete, 0, Qt::AlignTop);
    pGrid->addLayout(pTop, 0, 1);
    // 20261011 ZJH 中间：图像位 + 说明栏。20261021 ZJH Q17-P2（设计 R2）：说明栏改成页签框（快速信息 / 全部结果 / 检查器），与图之间可拖宽窄
    auto* pMid = new QHBoxLayout();
    auto* pSplit = new QSplitter(Qt::Horizontal, m_pPanel);
    pSplit->setObjectName(QStringLiteral("wsSideSplit"));
    pSplit->setChildrenCollapsible(false);
    m_pImageHost = new QWidget(pSplit);
    auto* pImageL = new QVBoxLayout(m_pImageHost);
    pImageL->setContentsMargins(0, 0, 0, 0);
    // 20261021 ZJH Q17-P4：图位上方的选择排（装配拍照工步：它拍的各拍照位置；缺省不露）
    m_pChoiceRow = new QWidget(m_pImageHost);
    m_pChoiceRow->setObjectName(QStringLiteral("wsImageChoices"));
    auto* pChoiceL = new QHBoxLayout(m_pChoiceRow);
    pChoiceL->setContentsMargins(0, 0, 0, uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 0, 0, 2)
    pChoiceL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pChoiceL->addStretch(1);   // 20261021 ZJH 按钮靠左（插在弹簧前面）
    m_pChoiceRow->hide();
    pImageL->addWidget(m_pChoiceRow, 0);
    // 20261028 ZJH P3-g（审核 V12）：图像位没放预览条时（无头 / 用例）原来居中写「（图像）」，改成空状态
    m_pImageHint = new EmptyState(m_pImageHost);   // 20261028 ZJH 空状态（住在图像位）
    m_pImageHint->setContent(QString::fromLatin1(icons::kEmptyImage), tr("还没有图像"), tr("预览条放进来之后，图像与本工具的叠加画在这里"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pImageHint->setMinimumHeight(120);
    pImageL->addWidget(m_pImageHint, 1);
    m_pSideTabs = new QTabWidget(pSplit);
    m_pSideTabs->setObjectName(QStringLiteral("wsSideTabs"));
    m_pSideTabs->setDocumentMode(true);
    m_pSideTabs->setMinimumWidth(180);
    m_pInfo = new QLabel();
    m_pInfo->setWordWrap(true);
    m_pInfo->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_pInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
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
    pInfoBodyL->addWidget(m_pInfo);   // 20261028 ZJH 快速信息（选了工具才有字）
    m_pRunEmpty = new EmptyState(pInfoBody);   // 20261028 ZJH 「还没试跑」空状态
    m_pRunEmpty->setObjectName(QStringLiteral("wsRunEmpty"));   // 20261028 ZJH 用例按名字找
    m_pRunEmpty->setContent(QString::fromLatin1(icons::kPlay), tr("还没试跑"), tr("试跑一帧：结果写在这里、画在图上"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pRunEmpty->setAction(tr("试跑一帧"), [this] { emit trialRunRequested(); });   // 20261028 ZJH 主按钮：宿主接到编辑器的「试跑一帧」
    m_pRunEmpty->hide();                                        // 20261028 ZJH 缺省藏（refreshInfo 按「选了工具、没跑过、不是装配工步」露）
    pInfoBodyL->addWidget(m_pRunEmpty);   // 20261028 ZJH 空状态在快速信息下面
    pInfoBodyL->addStretch(1);                                  // 20261028 ZJH 字少时内容靠上
    auto* pInfoScroll = new QScrollArea();
    pInfoScroll->setWidget(pInfoBody);   // 20261028 ZJH 滚动区装内容部件（原来直接装 m_pInfo）
    pInfoScroll->setWidgetResizable(true);
    pInfoScroll->setFrameShape(QFrame::NoFrame);
    m_pSideTabs->addTab(pInfoScroll, tr("快速信息"));
    pSplit->addWidget(m_pImageHost);
    pSplit->addWidget(m_pSideTabs);
    pSplit->setStretchFactor(0, 1);
    pSplit->setStretchFactor(1, 0);
    pSplit->setSizes({600, 240});
    pMid->addWidget(pSplit, 1);
    m_pBtnInfo = new QToolButton(m_pPanel);
    m_pBtnInfo->setObjectName(QStringLiteral("wsSideToggle"));   // 20261021 ZJH Q17-P2：用例按名字找
    m_pBtnInfo->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：说明栏开着——向右箭头（点了往右收；原 › 字）
    m_pBtnInfo->setIconSize(QSize(16, 16));                                        // 20261028 ZJH 16 逻辑像素
    m_pBtnInfo->setToolTip(tr("收起 / 展开说明栏"));
    m_pBtnInfo->setAccessibleName(m_pBtnInfo->toolTip());                          // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pBtnInfo->setAutoRaise(true);
    pMid->addWidget(m_pBtnInfo, 0, Qt::AlignTop);
    pGrid->addLayout(pMid, 1, 1);
    // 20261011 ZJH 下沿：结果页签 + 「+」 + … + 输出触发
    auto* pBottom = new QHBoxLayout();
    auto* pResultBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：结果页签 + 「+」一起装进横向滚动区
    auto* pResultBoxL = new QHBoxLayout(pResultBox);
    pResultBoxL->setContentsMargins(0, 0, 0, 0);
    m_pResultL = new QHBoxLayout();
    m_pResultL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pResultBoxL->addLayout(m_pResultL);
    m_pBtnAddResult = new QToolButton(pResultBox);
    m_pBtnAddResult->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原 + 字）
    m_pBtnAddResult->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    m_pBtnAddResult->setToolTip(tr("把其余结果加成页签"));
    m_pBtnAddResult->setAccessibleName(m_pBtnAddResult->toolTip());            // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pResultBoxL->addWidget(m_pBtnAddResult, 0, Qt::AlignBottom);
    pResultBoxL->addStretch(1);
    pBottom->addWidget(wrapHScroll(pResultBox), 1);
    auto* pTrigOut = new QFrame(m_pPanel);
    pTrigOut->setObjectName(QStringLiteral("wsTrigOut"));
    auto* pTrigOutL = new QHBoxLayout(pTrigOut);
    pTrigOutL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    auto* pTrigOutText = new QLabel(tr("默认 触发器"), pTrigOut);           // 20261028 ZJH P3-b：字里去掉了 ⚡（条件工具换成「条件」，见 rebuild）
    pTrigOutText->setObjectName(QStringLiteral("wsTrigOutText"));           // 20261028 ZJH rebuild 按名字找字（页签里还有一枚图标标签）
    pTrigOutL->addWidget(pTrigOutText);   // 20261028 ZJH 字摆进触发器页签那一行
    QLabel* pTrigOutIcon = wsIconLabel(icons::kTrigger, IconTone::Accent, pTrigOut);   // 20261028 ZJH P3-b：字后面的闪电图标（条件工具换成勾，见 rebuild）
    pTrigOutIcon->setObjectName(QStringLiteral("wsTrigOutIcon"));           // 20261028 ZJH rebuild 按名字找图标
    pTrigOutL->addWidget(pTrigOutIcon);   // 20261028 ZJH 图标紧跟在字后面
    pTrigOut->setContextMenuPolicy(Qt::CustomContextMenu);
    pTrigOut->setToolTip(tr("右键：让后面的某个工具等这个工具跑完再跑"));
    m_pTrigOutTab = pTrigOut;
    pBottom->addWidget(pTrigOut, 0, Qt::AlignBottom);
    // 20261011 ZJH Q2d：条件工具的「默认」分支页签（MERLIC：条件分支有「条件 / 默认」两个分支触发器）——条件不成立、没写条件或出错时跑
    auto* pElseOut = new QFrame(m_pPanel);
    pElseOut->setObjectName(QStringLiteral("wsElseOut"));
    auto* pElseOutL = new QHBoxLayout(pElseOut);
    pElseOutL->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pElseOutL->addWidget(new QLabel(tr("默认"), pElseOut));                              // 20261028 ZJH P3-b：字里去掉了 ⚡
    pElseOutL->addWidget(wsIconLabel(icons::kTrigger, IconTone::Accent, pElseOut));     // 20261028 ZJH P3-b：字后面的闪电图标
    pElseOut->setContextMenuPolicy(Qt::CustomContextMenu);
    pElseOut->setToolTip(tr("右键：条件不成立、没写条件或出错时跑哪个工具"));
    m_pElseOutTab = pElseOut;
    pBottom->addWidget(pElseOut, 0, Qt::AlignBottom);
    pGrid->addLayout(pBottom, 2, 1);
    pGrid->setRowStretch(1, 1);
    pGrid->setColumnStretch(1, 1);
    pV->addWidget(m_pPanel, 1);
    // 20261011 ZJH 下方卡片行：后续（左）、输出触发（右）
    auto* pSuccRow = new QWidget(this);
    pSuccRow->setObjectName(QStringLiteral("wsSuccRow"));
    auto* pSuccRowL = new QHBoxLayout(pSuccRow);
    pSuccRowL->setContentsMargins(cardRowIndent(), 0, 0, 0);   // 20261028 ZJH P3-gi 评审 6：同前序卡片行（原写死 36）
    m_pSuccL = new QHBoxLayout();
    m_pTrigOutL = new QHBoxLayout();
    m_pElseOutL = new QHBoxLayout();   // 20261011 ZJH Q2d：默认支卡片
    pSuccRowL->addLayout(m_pSuccL);
    pSuccRowL->addStretch(1);
    pSuccRowL->addLayout(m_pTrigOutL);
    pSuccRowL->addLayout(m_pElseOutL);
    m_pSuccWrap = wrapHScroll(pSuccRow);   // 20261021 ZJH Q17-P4：记下外壳（装配模式整行藏）
    pV->addWidget(m_pSuccWrap);   // 20261011 ZJH Q2b 评审 C3
    // 20261011 ZJH 最底下：放置区 + 状态栏
    auto* pFoot = new QHBoxLayout();
    pFoot->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)
    auto* pDrop = new WsDropZone(this);
    pDrop->setObjectName(QStringLiteral("wsDrop"));
    auto* pDropL = new QHBoxLayout(pDrop);
    pDropL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 4, 8, 4)
    // 20261028 ZJH P3-z：结果页签上早已不是「▼」字而是输出图标——提示改说拖的是什么（结果页签本身），不提字形
    auto* pDropLabel = new QLabel(tr("放在此处以创建连接（把结果页签拖进来）"), pDrop);
    pDropLabel->setAlignment(Qt::AlignCenter);
    pDropL->addWidget(pDropLabel);
    pDrop->fnDropped = [this](const QString& strNode, const QString& strField, const QPoint& ptGlobal) {
        if (strNode != m_model.strNode) return;   // 20261011 ZJH 只认本工具的结果
        showTargetMenu(strField, ptGlobal);       // 20261011 ZJH 放下 = 弹出候选（工具 ▸ 参数）
    };
    m_pDropZone = pDrop;
    pFoot->addWidget(pDrop, 1);
    m_pStatus = new QLabel(this);
    m_pStatus->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_pStatus->setMaximumWidth(260);   // 20261011 ZJH Q2b 评审 C3：长实例名不撑宽（文字在 refreshInfo 里省略）
    pFoot->addWidget(m_pStatus);
    // 20261028 ZJH P3-i：放置区这一行挪到外层、与上面的卡片行只隔 8 px（原来在 pV 里，与后续卡片行之间也是 26 px 的弧线缝——那条缝里不画弧线）；
    // 左右与 pV 同样留 12，下面留 4
    pFoot->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace3, uiTokens().nSpace1);   // 20261028 ZJH 左右 12、上 8、下 4
    pOuter->addLayout(pFoot);   // 20261028 ZJH 外层最底下一行
    // 20261011 ZJH 主题样式：面板深蓝边框、放置区灰虚线（拖进来变蓝）、触发页签细边框、标黄页签
    auto fnStyle = [this] {
        const ThemeTokens& t = Theme::instance().tokens();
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
                          "QFrame#wsCardBottom{background:%2;border:1px solid %3;}")   // i18n: skip（样式表）
                          .arg(t.colorPrimary.name(), t.colorPanel.name(), t.colorTextDim.name(), t.colorSelected.name(), t.colorWarnText.name(),   // 20261028 ZJH P3-e：%5 换成面板上的琥珀线色（原填充色）
                               t.colorOnAccent.name(), t.colorAccent.name())   // 20261028 ZJH %6 %7
                          .arg(t.nRadiusSm));   // 20261028 ZJH P3-i：%8 圆角「小」档
    };
    fnStyle();
    connect(&Theme::instance(), &Theme::changed, this, fnStyle);
    // 20261011 ZJH 接线
    connect(m_pBtnAddParam, &QToolButton::clicked, this, [this] { showMoreParamsMenu(m_pBtnAddParam->mapToGlobal(QPoint(0, m_pBtnAddParam->height()))); });
    connect(m_pBtnAddResult, &QToolButton::clicked, this, [this] {
        QMenu menu(this);
        for (const QString& strField : m_model.lstMoreResults) menu.addAction(strField, this, [this, strField] { addResultTab(strField); });
        if (menu.isEmpty()) menu.addAction(tr("（没有别的结果）"))->setEnabled(false);
        menu.exec(m_pBtnAddResult->mapToGlobal(QPoint(0, m_pBtnAddResult->height())));
    });
    connect(pTrigInPlus, &QToolButton::clicked, this, [this, pTrigInPlus] { showTriggerInMenu(pTrigInPlus->mapToGlobal(QPoint(0, pTrigInPlus->height()))); });
    connect(pTrigIn, &QWidget::customContextMenuRequested, this, [this, pTrigIn](const QPoint& pt) { showTriggerInMenu(pTrigIn->mapToGlobal(pt)); });
    connect(pTrigOut, &QWidget::customContextMenuRequested, this, [this, pTrigOut](const QPoint& pt) { showTriggerOutMenu(pTrigOut->mapToGlobal(pt)); });
    connect(pElseOut, &QWidget::customContextMenuRequested, this, [this, pElseOut](const QPoint& pt) { showBranchMenu(true, pElseOut->mapToGlobal(pt)); });   // 20261011 ZJH Q2d
    connect(m_pBtnDelete, &QToolButton::clicked, this, [this] {
        if (m_model.bValid) emit deleteRequested(m_model.strNode);
    });
    connect(m_pBtnInfo, &QToolButton::clicked, this, [this] {
        m_bInfoOpen = !m_bInfoOpen;   // 20261011 ZJH 收起 / 展开（所有工具一起）；20261021 ZJH Q17-P2：整个说明栏一起
        m_pSideTabs->setVisible(m_bInfoOpen);
        m_pBtnInfo->setIcon(themedIcon(QString::fromLatin1(m_bInfoOpen ? icons::kChevronRight : icons::kChevronLeft)));   // 20261028 ZJH P3-b：开着朝右（点了收）、收着朝左（点了展；原 › ‹ 字）
    });
    // 20261011 ZJH 撤销 / 重做：焦点在工作区里时也认
    auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);
        pSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(pSc, &QShortcut::activated, this, [this, bUndo] { emit undoRedoRequested(bUndo); });
    };
    fnShortcut(keys::undo(), true);
    fnShortcut(keys::redo(), false);
    fnShortcut(keys::redoAlt(), false);
    rebuild();
}

void ToolWorkspace::setImageWidget(QWidget* pImage) {
    if (!pImage || m_pImage == pImage) return;
    m_pImage = pImage;
    m_pImageHint->hide();                                 // 20261011 ZJH 有图像了：提示不要
    m_pImageHost->layout()->addWidget(pImage);            // 20261011 ZJH 换父到图像位（启动时一次）
    pImage->show();
}

void ToolWorkspace::setModel(const WsModel& model, const vision::Flow& flowEff, const vision::ToolRegistry* pRegistry) {
    m_flow = flowEff;     // 20261011 ZJH 候选按它算（流程参数可能变了，模型没变也换）
    m_pRegistry = pRegistry;
    if (model == m_model && m_nRebuilds > 0) return;   // 20261011 ZJH Q2b 评审 C2：模型没变不重建（页签与正在用的控件都留着）
    const bool bToolChanged = model.strNode != m_model.strNode;   // 20261029 ZJH 审核 A8-1：换了工具（不是同一工具刷新）
    m_model = model;      // 20261011 ZJH 显示模型
    if (bToolChanged && !m_pNumberEdit.isNull()) {
        // 20261029 ZJH 审核 A8-1：换了工具——行内输入框里的值是给旧工具的：当场关掉、不提交，并且**立即**按新工具重建。
        // 原来只推迟重建：画面停在旧工具的页签上、m_model 却已是新工具，回车 / 旧页签上的开关与 ‹ › 都按新工具解析、写到别的工具上；
        // 框里是非法文字失焦时 Qt 不发 editingFinished，框一直「开着」，工作区就一直卡在旧页签。不看可见与否：藏着的框被删时失焦也会交值
        m_bRebuildPending = false;   // 20261029 ZJH 下面当场重建，cancelNumberEdit 里不用再补
        cancelNumberEdit();          // 20261029 ZJH 关框、不提交半截值
    } else if (numberEditing()) {
        m_bRebuildPending = true;   // 20261011 ZJH Q2b 评审 C2：正在行内输入——重建会把输入框连同页签删掉、半截提交；等输入收尾再重建
        return;
    }
    rebuild();
}

void ToolWorkspace::finishNumberEditing() {
    if (!m_bRebuildPending) return;
    m_bRebuildPending = false;
    rebuild();   // 20261011 ZJH 补做推迟的重建（按最新的模型）
}

void ToolWorkspace::setLastRun(const vision::NodeBrief* pBrief) {
    m_bHaveRun = pBrief != nullptr;
    if (pBrief) m_brief = *pBrief;
    refreshInfo();
}

QWidget* ToolWorkspace::wrapHScroll(QWidget* pContent) {
    auto* pScroll = new QScrollArea(this);
    pScroll->setWidget(pContent);
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    pScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pScroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261011 ZJH 横向不报最小宽（内容多了滚）；高度按内容定
    pScroll->viewport()->setAutoFillBackground(false);   // 20261011 ZJH 透明：本部件画在行间的弧线不被盖住
    pContent->setAutoFillBackground(false);
    pScroll->setProperty("wsHScroll", true);
    return pScroll;
}

void ToolWorkspace::clearRow(QHBoxLayout* pRow) {
    while (QLayoutItem* pItem = pRow->takeAt(0)) {
        if (QWidget* w = pItem->widget()) {
            w->hide();
            w->deleteLater();   // 20261011 ZJH 不当场删：可能正处在它自己的信号里（菜单项触发的重摆）
        }
        delete pItem;
    }
}

void ToolWorkspace::rebuild() {
    ++m_nRebuilds;   // 20261011 ZJH Q2b 评审：用例数重建次数
    m_mapTabBodies.clear();   // 20261012 ZJH Q5-T6：旧页签马上藏起来等删，高亮只贴这一轮新造的
    clearRow(m_pPredL);
    clearRow(m_pTrigInL);
    clearRow(m_pParamL);
    clearRow(m_pTrainL);   // 20261021 ZJH Q17-P1
    clearRow(m_pResultL);
    clearRow(m_pSuccL);
    clearRow(m_pTrigOutL);
    clearRow(m_pElseOutL);   // 20261011 ZJH Q2d
    const bool bValid = m_model.bValid;
    m_pEmptyHint->setVisible(!bValid);
    // 20261028 ZJH P3-gi 评审 2：「还没选工具」住在快速信息页里——没选工具时切回这一页（别的页签是宿主挂的结果 / 检查器，没选工具时没东西看），
    // 免得人停在别的页签上看到一片空白；说明栏被人主动收起的不替他展开
    if (!bValid && m_pSideTabs->currentIndex() != 0) m_pSideTabs->setCurrentIndex(0);   // 20261028 ZJH 0 = 快速信息
    for (QWidget* w : {static_cast<QWidget*>(m_pBtnAddParam), static_cast<QWidget*>(m_pBtnAddResult), m_pTrigInTab, m_pTrigOutTab,
                       static_cast<QWidget*>(m_pBtnDelete), static_cast<QWidget*>(m_pDropZone)}) {
        w->setVisible(bValid);
    }
    m_pElseOutTab->setVisible(bValid && m_model.bCondition);   // 20261011 ZJH Q2d：只有条件工具有「默认」页签
    m_pBtnAddParam->setVisible(bValid && !m_model.bGroup);      // 20261011 ZJH Q2d-T11：群组不能加参数（MERLIC 同）
    m_pBtnAddResult->setVisible(bValid && !m_model.bGroup);
    // 20261021 ZJH Q17-P4：装配模式——主干结构锁定：触发页签、×、放置区、前后卡片行都不露
    if (m_bAsmMode) {
        for (QWidget* w : {m_pTrigInTab, m_pTrigOutTab, m_pElseOutTab, static_cast<QWidget*>(m_pBtnDelete), static_cast<QWidget*>(m_pDropZone)}) w->setVisible(false);
    }
    m_pPredWrap->setVisible(!m_bAsmMode);
    m_pSuccWrap->setVisible(!m_bAsmMode);
    // 20261011 ZJH Q2d 评审 B-M3：群组上的 × 删的是全部成员——提示说清（原来写「删除这个工具」）
    m_pBtnDelete->setToolTip(m_model.bGroup ? tr("删除群组「%1」和里面的 %2 个工具（Ctrl+Z 一步撤回）").arg(m_model.strNode).arg(m_model.lstMembers.size())
                                            : tr("删除这个工具"));
    auto* pName = static_cast<WsVertLabel*>(m_pNameTab);   // 20261011 ZJH 名称签（内部类没有 Q_OBJECT，不能 findChild）
    if (pName) {
        // 20261011 ZJH Q2d-T11：群组写「群组 · 名字」
        QString strDisplay = !bValid ? QString() : (m_model.bGroup ? tr("群组") : trTool(ToolCatalog::info(m_model.strType).strDisplay));
        // 20261021 ZJH Q17-P4：工具目录里没有的类型（装配工步）用注册表里工具自己的显示名
        if (bValid && !m_model.bGroup && m_pRegistry && ToolCatalog::info(m_model.strType).strDisplay == m_model.strType) {
            if (const std::unique_ptr<abi::ITool> pTool = m_pRegistry->create(m_model.strType)) strDisplay = trTool(pTool->displayName());
        }
        // 20261021 ZJH Q17 交测后用户 21:31：节点名里已经带着显示名（「拍照定位·目标」「形状匹配1」）时只写节点名，不写成「拍照定位 · 拍照定位·目标」
        const bool bNameHasDisplay = !strDisplay.isEmpty() && m_model.strNode.startsWith(strDisplay);
        pName->setText(bValid ? (bNameHasDisplay ? m_model.strNode : strDisplay + QStringLiteral(" · ") + m_model.strNode) : QString());   // i18n: skip（拼名字）
        pName->setVisible(bValid);
        // 20261028 ZJH P3-i：区块标题条跟着写「工具面板 · 名字」（没选工具只写「工具面板」）
        m_pHeader->setTitle(bValid ? tr("工具面板 · %1").arg(pName->text()) : tr("工具面板"));   // 20261028 ZJH 名称签上的字就是「显示名 · 节点名」
    }
    if (bValid) {
        for (const WsParamTab& t : m_model.vecParams) (t.bTraining ? m_pTrainL : m_pParamL)->addWidget(makeParamTab(t), 0, Qt::AlignTop);   // 20261021 ZJH Q17-P1：区域 / 按钮进训练区
        for (const WsResultTab& r : m_model.vecResults) m_pResultL->addWidget(makeResultTab(r), 0, Qt::AlignBottom);
        for (const WsCard& c : m_model.vecPred) m_pPredL->addWidget(makeCard(c, true));
        for (const WsCard& c : m_model.vecTrigIn) m_pTrigInL->addWidget(makeCard(c, true));
        for (const WsCard& c : m_model.vecSucc) m_pSuccL->addWidget(makeCard(c, false));
        for (const WsCard& c : m_model.vecTrigOut) m_pTrigOutL->addWidget(makeCard(c, false));
        for (const WsCard& c : m_model.vecElseOut) m_pElseOutL->addWidget(makeCard(c, false));   // 20261011 ZJH Q2d：默认支的后续
        m_pBtnAddParam->setEnabled(!m_model.lstMoreParams.isEmpty());
        m_pBtnAddResult->setEnabled(!m_model.lstMoreResults.isEmpty());
        // 20261011 ZJH 输出触发页签：条件节点写「条件 ✓」（Q2d：与「默认 ⚡」并排，MERLIC 的两个分支触发器）
        if (auto* pLabel = m_pTrigOutTab->findChild<QLabel*>(QStringLiteral("wsTrigOutText"))) pLabel->setText(m_model.bCondition ? tr("条件") : tr("默认 触发器"));   // 20261028 ZJH P3-b：字里不再带 ✓ ⚡（按名字找：页签里还有图标标签）
        if (auto* pIcon = m_pTrigOutTab->findChild<QLabel*>(QStringLiteral("wsTrigOutIcon"))) setWsLabelIcon(pIcon, m_model.bCondition ? icons::kCheck : icons::kTrigger, m_model.bCondition ? IconTone::Ok : IconTone::Accent);   // 20261028 ZJH 条件：绿勾；其余：闪电
    }
    // 20261011 ZJH Q2d-T11：新页签与卡片当场露出来再量高度——加进已显示的父部件时 Qt 是排队显示的（_q_showIfNotHidden），
    // 量的那一刻它们还藏着、布局不算它们，各排高度量成一条滚动条那么矮（工作区露着时点工具，页签被裁掉；群组截图照出来的）
    for (QHBoxLayout* pRow : {m_pPredL, m_pTrigInL, m_pParamL, m_pTrainL, m_pResultL, m_pSuccL, m_pTrigOutL, m_pElseOutL}) {
        for (int i = 0; i < pRow->count(); ++i) {
            if (QWidget* w = pRow->itemAt(i)->widget()) w->show();
        }
    }
    refreshInfo();
    // 20261011 ZJH Q2b 评审 C3：横向滚动区的高度按内容（加一条横向滚动条的高）——它们横向不报最小宽，纵向要撑出内容
    for (QScrollArea* pScroll : findChildren<QScrollArea*>()) {
        if (!pScroll->property("wsHScroll").toBool() || !pScroll->widget()) continue;
        pScroll->setFixedHeight(pScroll->widget()->sizeHint().height() + pScroll->horizontalScrollBar()->sizeHint().height());
    }
    update();   // 20261011 ZJH 弧线重画（下一轮布局之后位置才对：再排一次）
    QMetaObject::invokeMethod(this, qOverload<>(&QWidget::update), Qt::QueuedConnection);
}

QWidget* ToolWorkspace::makeParamTab(const WsParamTab& t) {
    // 20261021 ZJH Q17 评审 B-F5：本体悬停 = 参数说明（键名 · 范围 · 缺省）+ 换行 + 操作说明（原来只有操作说明）
    const QString strHoverAll = t.strHover;
    auto fnHover = [strHoverAll](const QString& strOp) { return strHoverAll.isEmpty() ? strOp : strHoverAll + QStringLiteral("\n") + strOp; };
    auto* pBox = new QWidget(m_pPanel);
    pBox->setObjectName(QStringLiteral("param:") + t.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.键」
    auto* pV = new QVBoxLayout(pBox);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(0);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(1)
    auto* pBody = new QFrame(pBox);
    pBody->setObjectName(QStringLiteral("wsTabBody"));
    pBody->setProperty("unset", t.bUnset);   // 20261011 ZJH 必填没连上：标黄
    pBody->setProperty("tuned", tunedNow(t));   // 20261012 ZJH Q5-T6：取样 / 一键调优刚写过（期内重建照亮）
    m_mapTabBodies.insert(t.tabId(), pBody);    // 20261012 ZJH Q5-T6：高亮到期 / 新来时按它找本体
    auto* pH = new QHBoxLayout(pBody);
    pH->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    pH->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(3)
    const QString strKey = t.tabId();   // 20261011 ZJH 页签标识（回调都按它认页签）
    if (!t.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的页签前面一个主色小菱形（同 MERLIC 开放过的参数图标变绿），悬停说开放名
        QLabel* pMark = wsIconLabel(icons::kDiamond, IconTone::Accent, pBody);   // 20261028 ZJH P3-b：菱形图标（原 ◆ 字），强调色
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setToolTip(tr("配方参数「%1」（在「配方参数和结果」页改名、改位号）").arg(t.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在页签本体最左
    }
    if (t.eKind == WsTabKind::Image) {
        pH->addWidget(wsIconLabel(icons::kImage, IconTone::Text, pBody));   // 20261028 ZJH P3-b：图像图标（原 🖼 字）
        pBody->setToolTip(t.strValue.isEmpty() ? tr("输入图：没连") : tr("输入图：%1").arg(t.strValue));
    } else if (t.eKind == WsTabKind::Ref) {
        const QString strShown = t.strValue.isEmpty() ? tr("（没连）") : t.strValue;
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原字前的 ↳）
        auto* pText = new QLabel(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 150), pBody);   // 20261028 ZJH P3-b：只剩值
        pText->setToolTip(strShown);
        pH->addWidget(pText);
    } else if (t.eKind == WsTabKind::Enum) {
        // 20261021 ZJH Q17-P1：下拉「↳ ‹ 文字 ›」——‹ › 步过选项，点值弹选项（MERLIC 文字型参数）
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        auto* pDec = new QToolButton(pBody);
        pDec->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：左箭头图标（原 ‹ 字）
        pDec->setIconSize(QSize(kTabIconSide, kTabIconSide));                   // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：不给按钮单设提示——悬停冒泡到页签本体的详细说明（参数说明 + 操作提示）；读屏名照留
        pDec->setAccessibleName(tr("上一项"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pDec->setAutoRaise(true);
        auto* pVal = new QToolButton(pBody);
        pVal->setObjectName(QStringLiteral("wsValue"));
        pVal->setText(fontMetrics().elidedText(trTool(t.strValue), Qt::ElideRight, 140));
        pVal->setAutoRaise(true);
        auto* pInc = new QToolButton(pBody);
        pInc->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：右箭头图标（原 › 字）
        pInc->setIconSize(QSize(kTabIconSide, kTabIconSide));                    // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：同上，悬停给页签的详细说明
        pInc->setAccessibleName(tr("下一项"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pInc->setAutoRaise(true);
        pH->addWidget(pDec);
        pH->addWidget(pVal);
        pH->addWidget(pInc);
        connect(pDec, &QToolButton::clicked, this, [this, strKey] { stepParam(strKey, -1); });
        connect(pInc, &QToolButton::clicked, this, [this, strKey] { stepParam(strKey, 1); });
        connect(pVal, &QToolButton::clicked, this, [this, strKey, pVal] {
            const WsParamTab* pTab = paramTab(strKey);
            if (!pTab) return;
            QMenu menu(this);
            for (int i = 0; i < pTab->lstEnumValues.size(); ++i) {   // 20261021 ZJH 每个选项一项，当前那项打勾
                const QString strValue = pTab->lstEnumValues[i];
                QAction* pAct = menu.addAction(trTool(i < pTab->lstEnumTexts.size() ? pTab->lstEnumTexts[i] : strValue), this, [this, strKey, strValue] { setParam(strKey, strValue); });
                pAct->setCheckable(true);
                pAct->setChecked(strValue == pTab->varValue.toString());
            }
            menu.exec(pVal->mapToGlobal(QPoint(0, pVal->height())));
        });
        pBody->setToolTip(fnHover(tr("点左右箭头换一项；点值选")));   // 20261021 ZJH Q17 评审 B-F5：带参数说明；20261028 ZJH P3-b：‹ › 字换成了箭头图标，说法跟着改
    } else if (t.eKind == WsTabKind::Bool) {
        // 20261021 ZJH Q17-P1：开关——点一下切换
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        auto* pVal = new QToolButton(pBody);
        pVal->setObjectName(QStringLiteral("wsValue"));
        pVal->setCheckable(true);
        pVal->setChecked(t.varValue.toBool());
        pVal->setText(t.strValue);                                                          // 20261028 ZJH P3-b：已译的开 / 关（勾挪到图标）
        if (t.varValue.toBool()) pVal->setIcon(themedIcon(QString::fromLatin1(icons::kCheck)));   // 20261028 ZJH 开着：勾图标（原字前的 ✓；按下的主色底上自动取白）
        pVal->setIconSize(QSize(kTabIconSide, kTabIconSide));                               // 20261028 ZJH 与页签里的标示图标同大
        pVal->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                            // 20261028 ZJH 图标 + 字（关着没图标就只有字）
        pVal->setAutoRaise(true);
        pH->addWidget(pVal);
        const bool bNow = t.varValue.toBool();
        connect(pVal, &QToolButton::clicked, this, [this, strKey, bNow] { setParam(strKey, !bNow); });
        pBody->setToolTip(fnHover(tr("点一下切换开 / 关")));   // 20261021 ZJH Q17 评审 B-F5
    } else if (t.eKind == WsTabKind::Text) {
        // 20261021 ZJH Q17-P1：文字——双击输入（单行就地；多行 / JSON 表弹编辑框）
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        const QString strShown = t.varValue.toString().isEmpty() ? tr("（空）") : t.varValue.toString().simplified();
        auto* pVal = new WsValueLabel(fontMetrics().elidedText(strShown, Qt::ElideRight, 150), pBody);
        pVal->setObjectName(QStringLiteral("wsValue"));
        pVal->setMinimumWidth(36);
        const QString strTabKey = strKey;
        QPointer<QWidget> pBodyGuard = pBody;   // 20261021 ZJH 推迟一拍时页签可能已重建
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
        pH->addWidget(pVal);
        pBody->setToolTip(fnHover(t.bMultiLine ? tr("双击打开编辑框") : tr("双击输入")) + (t.nRefFormat >= 0 ? QStringLiteral("\n") + tr("右键「选引用…」从上游工具里选") : QString()));
    } else if (t.eKind == WsTabKind::Path) {
        // 20261021 ZJH Q17-P1：文件 / 文件夹——点值弹选择框
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        const QString strPath = t.varValue.toString();
        const QString strShown = strPath.isEmpty() ? tr("（没选）") : QFileInfo(strPath).fileName();
        auto* pVal = new QToolButton(pBody);
        pVal->setObjectName(QStringLiteral("wsValue"));
        pVal->setText(fontMetrics().elidedText(strShown, Qt::ElideMiddle, 130));                            // 20261028 ZJH P3-b：只剩文件名（文件夹 / 文件挪到图标）
        pVal->setIcon(themedIcon(QString::fromLatin1(t.bFolder ? icons::kFolderOpen : icons::kFile)));      // 20261028 ZJH 选目录 / 文件图标（原 📁 📄 字）
        pVal->setIconSize(QSize(kTabIconSide, kTabIconSide));                                               // 20261028 ZJH 与页签里的标示图标同大
        pVal->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                                            // 20261028 ZJH 图标 + 字
        pVal->setAutoRaise(true);
        pVal->setToolTip(strPath);
        const QString strTabKey = strKey;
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
        pH->addWidget(pVal);
        pBody->setToolTip(fnHover(tr("点值选择；右键可手输或清空")));   // 20261021 ZJH Q17 评审 B-F19
    } else if (t.eKind == WsTabKind::Roi || t.eKind == WsTabKind::Button) {
        // 20261021 ZJH Q17-P1：训练区——区域「□ 区域名」点了进图上框选；按钮写按钮名、点了执行
        auto* pBtn = new QToolButton(pBody);
        pBtn->setObjectName(QStringLiteral("wsValue"));
        pBtn->setText(t.eKind == WsTabKind::Roi ? tr("在图上画") : trTool(t.strLabel));   // 20261028 ZJH P3-b：区域按钮的 □ 挪到图标
        if (t.eKind == WsTabKind::Roi) pBtn->setIcon(themedIcon(QString::fromLatin1(icons::kDrawOnImage)));   // 20261028 ZJH 区域：在图上画的图标（原 □ 字）
        pBtn->setIconSize(QSize(kTabIconSide, kTabIconSide));                              // 20261028 ZJH 与页签里的标示图标同大
        pBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);                           // 20261028 ZJH 图标 + 字（按钮页签没图标就只有字）
        pBtn->setAutoRaise(true);
        pBtn->setToolTip(t.strTip.isEmpty() ? QString() : trTool(t.strTip));
        const QString strTabKey = strKey;
        connect(pBtn, &QToolButton::clicked, this, [this, strTabKey] { pressTraining(strTabKey); });
        pH->addWidget(pBtn);
    } else {
        // 20261011 ZJH 数值：「↳ ‹ 值 ›」——点 ‹ › 按步长加减，双击值直接输入
        pH->addWidget(wsIconLabel(icons::kSubItem, IconTone::Dim, pBody));   // 20261028 ZJH P3-b：子项箭头图标（原 ↳ 字）
        auto* pDec = new QToolButton(pBody);
        pDec->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：左箭头图标（原 ‹ 字）
        pDec->setIconSize(QSize(kTabIconSide, kTabIconSide));                   // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：同上
        pDec->setAccessibleName(tr("减一步"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pDec->setAutoRaise(true);
        auto* pVal = new WsValueLabel(t.strValue, pBody);
        pVal->setMinimumWidth(36);
        if (!t.strSuffix.trimmed().isEmpty()) pVal->setText(t.strValue + t.strSuffix);   // 20261021 ZJH Q17 评审 B-F5：值带单位（双击输入时只取数字，见下）
        pVal->setAlignment(Qt::AlignCenter);
        pVal->setToolTip(tr("双击输入"));
        const QString strNumText = t.strValue;   // 20261021 ZJH 输入框里只放数字（不带单位）
        pVal->fnEdit = [this, strKey, strNumText] { beginNumberEdit(strKey, strNumText); };   // 20261011 ZJH 双击值就地输入（不弹窗）
        auto* pInc = new QToolButton(pBody);
        pInc->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：右箭头图标（原 › 字）
        pInc->setIconSize(QSize(kTabIconSide, kTabIconSide));                    // 20261028 ZJH 与页签里的标示图标同大
        // 20261028 ZJH P3-b2 评审：同上
        pInc->setAccessibleName(tr("加一步"));   // 20261028 ZJH 评审：读屏名单写（按钮不设悬停提示，悬停给页签的详细说明）
        pInc->setAutoRaise(true);
        pH->addWidget(pDec);
        pH->addWidget(pVal);
        pH->addWidget(pInc);
        connect(pDec, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, -1); });
        connect(pInc, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, 1); });
        pBody->setToolTip(fnHover(tr("点左右箭头加减；双击值输入")));   // 20261021 ZJH Q17 评审 B-F5；20261028 ZJH P3-b：‹ › 字换成了箭头图标，说法跟着改
    }
    pV->addWidget(pBody);
    // 20261011 ZJH 名字写在页签下面；Q2d-T11：群组写「工具名.参数名」（MERLIC），长了省略、悬停看全名
    const QString strName = t.strOwner.isEmpty() ? trTool(t.strLabel) : t.strOwner + QLatin1Char('.') + trTool(t.strLabel);
    // 20261021 ZJH Q17-P1：按钮页签的名字已写在按钮上，下面写「训练参数」占位（与旁边的区域页签对齐）
    const QString strUnder = t.eKind == WsTabKind::Button ? tr("训练参数") : strName;
    auto* pLabel = new QLabel(fontMetrics().elidedText(strUnder, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(t.strHover.isEmpty() ? strName : strName + QStringLiteral("\n") + t.strHover);   // 20261021 ZJH Q17 评审 B-F5：名字悬停带说明、范围、缺省
    pLabel->setAlignment(Qt::AlignHCenter);
    applyFontRole(pLabel, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：页签名报角色「辅助」（9 pt；原来正文 ×0.9）
    if (t.eScope == WsScope::None) {
        pV->addWidget(pLabel);
    } else {
        // 20261024 ZJH P2-a5（设计 §1 a5，原型 v13）：名字右边一个描边小标「方案 / 配方」——这个参数存在哪一层
        auto* pRow = new QWidget(pBox);   // 20261024 ZJH 名字 + 小标一行，居中
        auto* pRowL = new QHBoxLayout(pRow);
        pRowL->setContentsMargins(0, 0, 0, 0);
        pRowL->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(3)
        pRowL->addStretch(1);
        pRowL->addWidget(pLabel);   // 20261024 ZJH 名字挪进这一行（换父）
        const bool bSolution = t.eScope == WsScope::Solution;   // 20261024 ZJH 随方案（连线）还是随配方
        auto* pTag = new QLabel(bSolution ? tr("方案") : tr("配方"), pRow);
        pTag->setObjectName(QStringLiteral("wsScopeTag"));   // 20261024 ZJH 对象名：界面用例按它找小标
        pTag->setProperty("scope", bSolution ? QStringLiteral("solution") : QStringLiteral("recipe"));   // i18n: skip（属性值）
        const ThemeTokens& tk = Theme::instance().tokens();
        const QColor color = bSolution ? tk.colorScopeSolution : tk.colorScopeRecipe;   // 20261024 ZJH 字与描边同色
        pTag->setStyleSheet(QStringLiteral("color:%1;border:1px solid %1;border-radius:%2px;padding:0px 3px;").arg(color.name()).arg(tk.nRadiusSm));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「小」档，原 3px）
        applyFontRole(pTag, FontRole::Caption);   // 20261024 ZJH 比名字再小一号（20261028 ZJH P3-a：报角色「辅助」9 pt，与名字同一档——五档里没有更小的）
        // 20261024 ZJH 悬停说清这一层是什么意思（同原型的两句）
        pTag->setToolTip(bSolution ? tr("属于方案：所有配方共用——改了就是所有尺寸一起改（工具之间的连线都在这一层）")
                                   : tr("随配方：每个尺寸一份，换型自动换"));
        pRowL->addWidget(pTag);
        pRowL->addStretch(1);
        pV->addWidget(pRow);
    }
    if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) {   // 20261021 ZJH Q17-P1：只有连接器页签给连接菜单；其余可编辑页签走「收起 / 开放」菜单
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showSourceMenu(strKey, pBox->mapToGlobal(pt)); });
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showSourceMenu(strKey, pBody->mapToGlobal(pt)); });
    } else {   // 20261015 ZJH Q13c-T3：数值页签原来没有右键菜单；现在给开放 / 取消开放
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 整个页签框（含名字）右键走自定义菜单
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showNumberMenu(strKey, pBox->mapToGlobal(pt)); });  // 20261015 ZJH 右键框：弹数值页签菜单（坐标转全局）
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 本体是子控件，自己也要设，否则右键不冒泡到框
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showNumberMenu(strKey, pBody->mapToGlobal(pt)); });  // 20261015 ZJH 右键本体：同一个菜单
    }
    if (!t.strExposed.isEmpty()) pLabel->setToolTip(tr("%1\n配方参数「%2」").arg(strName, t.strExposed));   // 20261015 ZJH Q13c-T3：名字的悬停带上开放名
    return pBox;
}

QWidget* ToolWorkspace::makeResultTab(const WsResultTab& r) {
    auto* pBox = new QWidget(m_pPanel);
    pBox->setObjectName(QStringLiteral("result:") + r.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.字段」
    auto* pV = new QVBoxLayout(pBox);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(0);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(1)
    // 20261011 ZJH 名字写在页签上面；Q2d-T11：群组写「工具名.结果名」
    const QString strName = r.strOwner.isEmpty() ? trToolField(r.strLabel) : r.strOwner + QLatin1Char('.') + trToolField(r.strLabel);
    auto* pLabel = new QLabel(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(strName);
    pLabel->setAlignment(Qt::AlignHCenter);
    applyFontRole(pLabel, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：页签名报角色「辅助」（9 pt；原来正文 ×0.9）
    pV->addWidget(pLabel);
    auto* pBody = new WsDragFrame(m_model.strNode, r.tabId(), pBox);   // 20261011 ZJH 负载带页签标识（放下时按它弹候选）
    pBody->setObjectName(QStringLiteral("wsTabBody"));
    auto* pH = new QHBoxLayout(pBody);
    pH->setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2);   // 20261028 ZJH P3-i：左右取刻度令牌（原 6）；上下仍 2 px——页签行在调机态竖向吃紧，放到 4 px 两行就多 8 px（源码规则例外清单里写了理由）
    if (!r.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的结果页签前面一个主色小菱形（同参数页签）
        QLabel* pMark = wsIconLabel(icons::kDiamond, IconTone::Accent, pBody);   // 20261028 ZJH P3-b：菱形图标（原 ◆ 字），强调色
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setToolTip(tr("配方结果「%1」（在「配方参数和结果」页改名、改位号）").arg(r.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在结果值前面
        pLabel->setToolTip(tr("%1\n配方结果「%2」").arg(strName, r.strExposed));   // 20261015 ZJH 名字的悬停带上开放名
    }
    // 20261028 ZJH P3-b：图像结果只摆图像图标（原 🖼 字）；数值结果摆「输出」图标 + 值（原字前的 ↓）
    pH->addWidget(wsIconLabel(r.bImage ? icons::kImage : icons::kOutput, r.bImage ? IconTone::Text : IconTone::Dim, pBody));
    if (!r.bImage) pH->addWidget(new QLabel(r.strValue.isEmpty() ? QStringLiteral("—") : r.strValue, pBody));   // 20261028 ZJH 值（空 = 占位横线）；i18n: skip（值 / 占位）
    pBody->setToolTip(tr("按住拖到底下的放置区，或右键「连接至…」接到后面工具的参数上"));
    pV->addWidget(pBody);
    const QString strField = r.tabId();   // 20261011 ZJH 页签标识
    pBody->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strField](const QPoint& pt) { showTargetMenu(strField, pBody->mapToGlobal(pt)); });
    return pBox;
}

QWidget* ToolWorkspace::makeCard(const WsCard& c, bool bPred) {
    auto* pCard = new WsCardFrame(this);
    pCard->setObjectName((bPred ? QStringLiteral("pred:") : QStringLiteral("succ:")) + c.strNode + QLatin1Char(':') + c.strTabKey);   // i18n: skip（对象名）
    pCard->setProperty("wsTrigger", c.eKind != ToolEdgeKind::Data);
    auto* pV = new QVBoxLayout(pCard);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(0);
    const QString strTool = trTool(ToolCatalog::info(c.strType).strDisplay);   // 20261011 ZJH 类型显示名
    const QString strToolLine = strTool == c.strNode ? c.strNode : c.strNode + QStringLiteral(" · ") + strTool;   // i18n: skip（拼名字）
    auto* pTop = new QFrame(pCard);
    auto* pBottom = new QFrame(pCard);
    // 20261011 ZJH 前序：上半蓝底写工具、下半白底写结果名；后续：上下颠倒
    QFrame* pToolPart = bPred ? pTop : pBottom;
    QFrame* pTextPart = bPred ? pBottom : pTop;
    pToolPart->setObjectName(QStringLiteral("wsCardTop"));
    pTextPart->setObjectName(QStringLiteral("wsCardBottom"));
    auto* pToolL = new QHBoxLayout(pToolPart);
    pToolL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 3, 8, 3)
    auto* pToolLabel = new QLabel(fontMetrics().elidedText(strToolLine, Qt::ElideRight, 150), pToolPart);
    pToolLabel->setStyleSheet(QStringLiteral("color:%1;font-weight:bold;").arg(Theme::instance().tokens().colorOnAccent.name()));   // i18n: skip（样式）
    pToolL->addWidget(pToolLabel);
    auto* pTextL = new QHBoxLayout(pTextPart);
    pTextL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 3, 8, 3)
    pTextL->addWidget(new QLabel(fontMetrics().elidedText(trToolField(c.strLabel), Qt::ElideRight, 150), pTextPart));
    pV->addWidget(pTop);
    pV->addWidget(pBottom);
    pCard->setToolTip(tr("双击切到「%1」").arg(c.strNode));
    const QString strNode = c.strNode;
    pCard->fnActivated = [this, strNode] { activateCard(strNode); };
    return pCard;
}

QWidget* ToolWorkspace::tabWidgetFor(const QString& strKey, bool bParam) const {
    // 20261011 ZJH Q2d-T11：重建时旧页签只是藏起来等 deleteLater（clearRow），删掉之前同名的新旧两个都在——取没藏起来的那个。
    // 原来 findChild 先碰上的常是旧的：弧线落到面板左角、行内输入框开在藏着的页签上（群组页签重建前后同名，截图照出来的）
    const QString strName = (bParam ? QStringLiteral("param:") : QStringLiteral("result:")) + strKey;   // i18n: skip（对象名）
    for (QWidget* w : m_pPanel->findChildren<QWidget*>(strName)) {
        if (!w->isHidden()) return w;   // 20261011 ZJH 没被 clearRow 藏起来的（工作区整个没显示时也算：看的是自己的藏起标志）
    }
    return nullptr;
}

void ToolWorkspace::paintEvent(QPaintEvent* pEvent) {
    QWidget::paintEvent(pEvent);
    if (!m_model.bValid) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();
    const QRect rcPanel = m_pPanel->geometry();   // 20261011 ZJH 面板（本部件坐标）
    auto colorOf = [&t](const WsCard& c) {   // 20261011 ZJH 条件的两支橙（Q2d：默认支同）、触发灰、数据蓝
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) return t.colorWarnText;
        return c.eKind == ToolEdgeKind::Trigger ? t.colorTextDim : t.colorPrimary;
    };
    // 20261011 ZJH 页签的横坐标（本部件坐标）；页签不在（基准 / 触发）落到名称签
    auto tabX = [&](const QString& strKey, bool bParam) -> double {
        QWidget* w = strKey.isEmpty() ? nullptr : tabWidgetFor(strKey, bParam);
        if (!w || !w->isVisible()) return rcPanel.left() + 14.0;
        return w->mapTo(this, QPoint(w->width() / 2, 0)).x();
    };
    for (QWidget* w : findChildren<QWidget*>()) {
        const QString strName = w->objectName();
        const bool bPred = strName.startsWith(QStringLiteral("pred:"));   // i18n: skip（对象名）
        const bool bSucc = strName.startsWith(QStringLiteral("succ:"));   // i18n: skip（对象名）
        if ((!bPred && !bSucc) || !w->isVisible()) continue;
        const QString strRest = strName.mid(5);                 // 20261011 ZJH 「节点:页签键」
        const qsizetype nColon = strRest.lastIndexOf(QLatin1Char(':'));
        const QString strNode = strRest.left(nColon);
        const QString strTab = strRest.mid(nColon + 1);
        // 20261011 ZJH 找对应的卡片数据（线型与颜色）
        const QVector<WsCard>* pVecs[2] = {bPred ? &m_model.vecPred : &m_model.vecSucc, bPred ? &m_model.vecTrigIn : &m_model.vecTrigOut};
        const WsCard* pCard = nullptr;
        for (const QVector<WsCard>* pv : pVecs) {
            for (const WsCard& c : *pv) {
                if (c.strNode == strNode && c.strTabKey == strTab) pCard = &c;
            }
        }
        bool bElseCard = false;   // 20261011 ZJH Q2d：默认支的后续卡片（连到「默认」页签）
        if (!bPred && !pCard) {
            for (const WsCard& c : m_model.vecElseOut) {
                if (c.strNode == strNode && c.strTabKey == strTab) { pCard = &c; bElseCard = true; }
            }
        }
        if (!pCard) continue;
        const bool bTrig = pCard->eKind != ToolEdgeKind::Data;
        const QRect rcCard(w->mapTo(this, QPoint(0, 0)), w->size());
        if (bPred) {
            const double dX = bTrig ? m_pTrigInTab->mapTo(this, QPoint(m_pTrigInTab->width() / 2, 0)).x() : tabX(strTab, true);
            drawArc(p, QPointF(rcCard.center().x(), rcCard.bottom() + 1.0), QPointF(dX, rcPanel.top() - 1.0), colorOf(*pCard), bTrig);
        } else {
            QWidget* pOutTab = bElseCard ? m_pElseOutTab : m_pTrigOutTab;   // 20261011 ZJH Q2d：默认支连到「默认」页签
            const double dX = bTrig ? pOutTab->mapTo(this, QPoint(pOutTab->width() / 2, 0)).x() : tabX(strTab, false);
            drawArc(p, QPointF(dX, rcPanel.bottom() + 1.0), QPointF(rcCard.center().x(), rcCard.top() - 1.0), colorOf(*pCard), bTrig);
        }
    }
}

void ToolWorkspace::showSourceMenu(const QString& strKey, const QPoint& ptGlobal) {
    if (m_bAsmMode) return;   // 20261021 ZJH Q17-P4：主干结构锁定，不出连接菜单
    if (!m_model.bValid || !m_pRegistry) return;
    // 20261021 ZJH Q17：多张输入图（层序有语义）不一项项连——给有序选择器（原来右栏的「选择…」）
    if (const WsParamTab* pMulti = paramTab(strKey); pMulti && pMulti->eKind == WsTabKind::Image && pMulti->bMultiKey) {
        QMenu menuM(this);
        menuM.addAction(tr("按顺序选输入图…"), this, [this, strKey] { pickMultiImages(strKey); });
        menuM.exec(ptGlobal);
        return;
    }
    QMenu menu(this);
    QMenu* pFrom = menu.addMenu(tr("连接自…"));
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 源工具 → 子菜单
    QStringList lstOrder;           // 20261011 ZJH 源工具的出现顺序（候选已按拓扑序）
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strSrc = c.strNode, strField = c.strField;
        if (strField.isEmpty()) {
            pFrom->addAction(strSrc, this, [this, strKey, strSrc] { chooseSource(strKey, strSrc, QString()); });   // 20261011 ZJH 整节点引用：直接选工具
            continue;
        }
        if (!mapSub.contains(strSrc)) {
            mapSub.insert(strSrc, new QMenu(strSrc, pFrom));
            lstOrder << strSrc;
        }
        mapSub.value(strSrc)->addAction(trToolField(c.strDisplay.isEmpty() ? c.strField : c.strDisplay), this,
                                        [this, strKey, strSrc, strField] { chooseSource(strKey, strSrc, strField); });
    }
    for (const QString& s : lstOrder) pFrom->addMenu(mapSub.value(s));
    pFrom->setEnabled(!pFrom->isEmpty());
    // 20261011 ZJH 断开：这个参数此刻读的每个源一项（输入图不给断开）
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref || t.strValue.isEmpty()) continue;
        menu.addSeparator();
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            const QString strSrc = tg.strNode;
            menu.addAction(tr("断开「%1」").arg(strSrc), this, [this, strKey, strSrc] { chooseDisconnect(strKey, strSrc); });
        }
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showTargetMenu(const QString& strField, const QPoint& ptGlobal) {
    if (m_bAsmMode) {   // 20261021 ZJH Q17-P4：主干结构锁定，不出连接菜单（Q17 评审 B-F14：「+」加的结果页签照样能收起，同参数页签）
        const WsResultTab* pRes = findResultTab(m_model, strField);
        if (!pRes || !pRes->bExtra || !pRes->strExposed.isEmpty()) return;
        QMenu menuA(this);
        menuA.addAction(tr("收起这个页签"), this, [this, strField] { collapseTab(strField, false); });
        menuA.exec(ptGlobal);
        return;
    }
    if (!m_model.bValid || !m_pRegistry) return;
    QMenu menu(this);
    QMenu* pTo = menu.addMenu(tr("连接至…"));
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 目标工具 → 子菜单
    QStringList lstOrder;
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strNode = t.strNode, strKey = t.strKey;
        if (!mapSub.contains(strNode)) {
            mapSub.insert(strNode, new QMenu(strNode, pTo));
            lstOrder << strNode;
        }
        mapSub.value(strNode)->addAction(trTool(t.strKeyLabel), this, [this, strField, strNode, strKey] { chooseTarget(strField, strNode, strKey); });
    }
    for (const QString& s : lstOrder) pTo->addMenu(mapSub.value(s));
    pTo->setEnabled(!pTo->isEmpty());
    // 20261011 ZJH 断开：后面读这个结果的每个参数一项
    bool bSep = false;
    for (const WsCard& c : m_model.vecSucc) {
        if (c.strTabKey != strField || c.strOtherKey.isEmpty()) continue;
        if (!bSep) { menu.addSeparator(); bSep = true; }
        const QString strNode = c.strNode, strKey = c.strOtherKey, strSelf = ownerOrSelf(m_model, c.strOwner);   // 20261011 ZJH Q2d-T11：群组 = 成员
        menu.addAction(tr("断开「%1」的「%2」").arg(strNode, trTool(c.strLabel)), this, [this, strNode, strKey, strSelf] { emit disconnectRequested(strNode, strKey, strSelf); });
    }
    addExposeActions(menu, strField, false);   // 20261015 ZJH Q13c-T3：「设为配方结果」/「取消开放」
    for (const WsResultTab& r : m_model.vecResults) {   // 20261021 ZJH Q17-P1：「+」加的（没开放的）能收起
        if (r.tabId() != strField || !r.bExtra || !r.strExposed.isEmpty()) continue;
        menu.addSeparator();
        menu.addAction(tr("收起这个页签"), this, [this, strField] { collapseTab(strField, false); });
    }
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出，选完或点空白才返回
}

// 20261015 ZJH Q13c-T3：数值页签的右键菜单——只有开放 / 取消开放（改值点 ‹ › 或双击）
void ToolWorkspace::showNumberMenu(const QString& strKey, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_pRegistry) return;   // 20261015 ZJH 没选工具 / 没注册表：不弹
    QMenu menu(this);  // 20261015 ZJH 栈上菜单：exec 返回即销毁
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->eKind == WsTabKind::Path) {   // 20261021 ZJH Q17 评审 B-F19：路径能手输、能清空
        menu.addAction(tr("输入路径…"), this, [this, strKey] { QTimer::singleShot(0, this, [this, strKey] { typePath(strKey); }); });
        if (!pTab->varValue.toString().isEmpty()) menu.addAction(tr("清空"), this, [this, strKey] { setParam(strKey, QString()); });
    }
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->eKind == WsTabKind::Text && pTab->nRefFormat >= 0) {   // 20261021 ZJH Q17 评审 B-F3：引用格式的文字
        menu.addAction(tr("选引用…"), this, [this, strKey] { QTimer::singleShot(0, this, [this, strKey] { pickRef(strKey); }); });
    }
    if (const WsParamTab* pTab = paramTab(strKey); pTab && pTab->bExtra && pTab->strExposed.isEmpty()) {   // 20261021 ZJH Q17-P1：「+」加的（没开放的）能收起
        menu.addAction(tr("收起这个页签"), this, [this, strKey] { collapseTab(strKey, true); });
    }
    addExposeActions(menu, strKey, true);  // 20261015 ZJH 按参数页签加「设为配方参数」/「取消开放」
    if (menu.isEmpty()) return;            // 20261021 ZJH 训练区页签：什么都不能做就不弹空菜单
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出
}

// 20261021 ZJH Q17-P1：档的界面文字（模型里是插件原文写法）
static QString wsTierText(const QString& strTier) {
    if (strTier == QStringLiteral("现场")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "现场");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("判定")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "判定");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("专家")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "专家");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("显示")) return QCoreApplication::translate("quartz::ui::ToolWorkspace", "显示");   // i18n: skip（左边是模型里的档名键）
    return strTier;
}

// 20261021 ZJH Q17-P1：参数「+」菜单——按档分组（现场 → 判定 → 专家 → 显示），每项「中文名⇥此刻的值」
void ToolWorkspace::showMoreParamsMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;
    QMenu menu(this);
    QString strTier;   // 20261021 ZJH 当前分组
    for (const WsMoreItem& it : m_model.vecMoreParams) {
        if (it.strTier != strTier) {   // 20261021 ZJH 换组：加组标题
            strTier = it.strTier;
            menu.addSection(wsTierText(strTier));
        }
        const QString strKey = it.strKey;
        const QString strText = trTool(it.strLabel) + (it.strValue.isEmpty() ? QString() : QStringLiteral("\t") + trTool(it.strValue));   // i18n: skip（值写在右列）
        menu.addAction(strText, this, [this, strKey] { addParamTab(strKey); });
    }
    if (menu.isEmpty()) menu.addAction(tr("（没有别的参数）"))->setEnabled(false);
    menu.exec(ptGlobal);
}

// 20261021 ZJH Q17-P1：文字页签的输入——单行盖在页签上就地输入（回车 / 失焦提交，Esc 不提交）；多行 / JSON 表弹编辑框
void ToolWorkspace::editTextValue(const WsParamTab& tIn, QWidget* pAnchor) {
    const WsParamTab t = tIn;   // 20261021 ZJH Q17 评审 A-1：拷一份——对话框的嵌套事件循环里模型可能被重给，引用会悬空
    const QString strKey = t.tabId();
    // 20261029 ZJH 审核 A8-1：打开这一刻把目标抓下来（工具 / 成员名、参数键）——框关了之后只写它，不按那时的模型重新解析（期间可能换了工具）
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 写到哪个工具（群组里是成员）
    const QString strKeyT = t.strKey;                             // 20261029 ZJH 写哪个参数键
    if (t.bMultiLine) {
        QDialog dlg(this);
        dlg.setWindowTitle(trTool(t.strLabel));
        auto* pL = new QVBoxLayout(&dlg);
        auto* pEdit = new QPlainTextEdit(t.varValue.toString(), &dlg);
        pEdit->setMinimumSize(420, 220);
        pL->addWidget(pEdit);
        auto* pBtns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        pBtns->button(QDialogButtonBox::Ok)->setText(tr("确定"));         // 20261021 ZJH Q17 评审 B-F18：进程没装 Qt 译文，标准按钮是英文
        pBtns->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
        connect(pBtns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(pBtns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        pL->addWidget(pBtns);
        // 20261021 ZJH 没改不发（不推空撤销）；20261029 ZJH 审核 A8-1：写打开时抓下的目标（同 setParam 文字页签那一支）
        if (dlg.exec() == QDialog::Accepted && pEdit->toPlainText() != t.varValue.toString()) emit paramEdited(strNodeT, strKeyT, pEdit->toPlainText());
        return;
    }
    cancelNumberEdit();   // 20261021 ZJH 同时只开一个（与数值的行内输入共用一个槽：输入期间推迟重建）
    // 20261029 ZJH 审核 P3b2：先收旧框、再定锚——收旧框时补做推迟的重建会把锚页签藏起来等删（同 beginNumberEdit），
    // 原来先定锚再收旧框，新框挂在藏起来的旧页签上看不见；锚被藏了就改找重建后露着的同名页签
    QWidget* pTab = (pAnchor && !pAnchor->isHidden()) ? pAnchor : tabWidgetFor(strKey, true);
    if (!pTab) return;   // 20261029 ZJH 没有露着的这个页签：不开框
    auto* pEdit = new WsInlineEdit(t.varValue.toString(), pTab);   // 20261021 ZJH Q17 评审：Esc 不提交
    pEdit->fnEscape = [this] { cancelNumberEdit(); };
    const QString strOld = t.varValue.toString();   // 20261021 ZJH 原值：没改不发
    pEdit->setGeometry(pTab->rect());
    pEdit->selectAll();
    pEdit->show();
    pEdit->setFocus(Qt::OtherFocusReason);
    m_pNumberEdit = pEdit;
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strNodeT, strKeyT, strOld] {
        if (pEdit->property("done").toBool()) return;   // 20261021 ZJH 回车之后失焦还会再来一次
        pEdit->setProperty("done", true);
        const QString strText = pEdit->text();
        pEdit->hide();
        pEdit->deleteLater();
        // 20261021 ZJH Q17 评审 B-F13：没改不发（不推一条空撤销）；20261029 ZJH 审核 A8-1：写开框时抓下的目标
        if (strText != strOld) emit paramEdited(strNodeT, strKeyT, strText);
        finishNumberEditing();
    });
}

// 20261021 ZJH Q17-P1：路径页签——弹选文件 / 选文件夹框，选了才写
void ToolWorkspace::choosePath(const WsParamTab& tIn) {
    const WsParamTab t = tIn;   // 20261021 ZJH Q17 评审 A-1：拷一份——文件框的嵌套事件循环里模型可能被重给（自动重跑、调优作业、模板页写参数），原引用会悬空
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 审核 A8-1：打开这一刻抓下写到哪个工具（框里期间可能换了工具）
    const QString strNow = t.varValue.toString();
    const QString strTitle = tr("选择%1").arg(trTool(t.strLabel));   // 20261021 ZJH Q17 评审 B-F18
    const QString strPicked = t.bFolder ? QFileDialog::getExistingDirectory(this, strTitle, strNow)
                                        : QFileDialog::getOpenFileName(this, strTitle, strNow, trTool(t.strFileFilter));
    if (!strPicked.isEmpty() && strPicked != strNow) emit paramEdited(strNodeT, t.strKey, strPicked);   // 20261021 ZJH 只用拷贝；没改不发；20261029 ZJH 写抓下的目标
}

void ToolWorkspace::typePath(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);
    if (!pTab || pTab->eKind != WsTabKind::Path) return;
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份（输入框的嵌套事件循环）
    const QString strNodeT = ownerOrSelf(m_model, t.strOwner);   // 20261029 ZJH 审核 A8-1：打开这一刻抓下写到哪个工具（框里期间可能换了工具）
    bool bOk = false;
    const QString strNew = QInputDialog::getText(this, trTool(t.strLabel), tr("路径（可写 ${变量}；相对路径按方案目录解释）"), QLineEdit::Normal, t.varValue.toString(), &bOk);
    if (bOk && strNew != t.varValue.toString()) emit paramEdited(strNodeT, t.strKey, strNew.trimmed());   // 20261021 ZJH 取消 / 没改：不发；20261029 ZJH 写抓下的目标
}

void ToolWorkspace::pickRef(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);
    if (!pTab || pTab->nRefFormat < 0 || !m_pRegistry) return;
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份（选择器的嵌套事件循环）
    const QString strNode = ownerOrSelf(m_model, t.strOwner);   // 20261021 ZJH 群组里写到成员
    const vision::FlowNode* pSelf = m_flow.node(strNode);
    const auto eFmt = static_cast<vision::NodeRefFormat>(t.nRefFormat);
    const bool bFields = eFmt == vision::NodeRefFormat::FieldRef || eFmt == vision::NodeRefFormat::Template;   // 20261021 ZJH 要列字段的格式
    // 20261021 ZJH 候选按「这个参数要什么」收（同属性面板：模板不列多值与图，判定只列数值标量）
    const vision::RefNeed eNeed = pSelf ? vision::refNeedOf(pSelf->strType, t.strKey, pSelf->params, m_pRegistry) : vision::RefNeed::Scalar;
    const QVector<FieldCand> vecFields = bFields ? fieldCandidates(m_flow, *m_pRegistry, strNode, eNeed) : QVector<FieldCand>();
    QString strNew;
    if (!pickNodeRef(this, trTool(t.strLabel), t.nRefFormat, upstreamNodes(m_flow, strNode), vecFields, {}, t.varValue.toString(), &strNew)) return;   // 20261021 ZJH 取消
    if (strNew == t.varValue.toString()) return;   // 20261021 ZJH 没改
    emit paramEdited(strNode, t.strKey, strNew);   // 20261021 ZJH 编辑器写之前过引用闸
}

const WsParamTab* ToolWorkspace::paramTab(const QString& strTabId) const {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() == strTabId) return &t;
    }
    return nullptr;
}

bool ToolWorkspace::stepParam(const QString& strKey, int nDir) {
    const WsParamTab* pTab = paramTab(strKey);
    if (!pTab) return false;
    if (pTab->eKind == WsTabKind::Number) return stepNumber(strKey, nDir);
    if (pTab->eKind != WsTabKind::Enum || pTab->lstEnumValues.isEmpty()) return false;
    const int nNow = static_cast<int>(pTab->lstEnumValues.indexOf(pTab->varValue.toString()));   // 20261021 ZJH 没找到 = -1（按第一项之前算）
    const int nNew = std::clamp(nNow + nDir, 0, static_cast<int>(pTab->lstEnumValues.size()) - 1);   // 20261021 ZJH 到头不绕回（同数值到范围边上停住）
    if (nNew == nNow) return true;   // 20261021 ZJH 已在头 / 尾：不发
    const QString strNodeC = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
    const QVariant varC = pTab->lstEnumRaw.value(nNew, pTab->lstEnumValues[nNew]);   // 20261021 ZJH Q17 评审 A-5：规格原值（整数枚举写整数）
    emit paramEdited(strNodeC, strKeyC, varC);
    return true;
}

bool ToolWorkspace::setParam(const QString& strKey, const QVariant& value) {
    const WsParamTab* pTab = paramTab(strKey);
    if (!pTab) return false;
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);   // 20261021 ZJH 群组写到成员
    const QString strKeyC = pTab->strKey;                            // 20261021 ZJH 先拷：发信号之后 pTab 可能随旧模型没了
    switch (pTab->eKind) {
    case WsTabKind::Number: {
        bool bOk = false;
        const double dValue = value.toDouble(&bOk);   // 20261021 ZJH 数值页签：转成数
        return bOk && editNumber(strKey, dValue);
    }
    case WsTabKind::Enum: {
        const int nIdx = static_cast<int>(pTab->lstEnumValues.indexOf(value.toString()));   // 20261021 ZJH 第几个选项
        if (nIdx < 0) return false;   // 20261021 ZJH 不是选项之一
        const QVariant varC = pTab->lstEnumRaw.value(nIdx, value.toString());   // 20261021 ZJH Q17 评审 A-5：规格原值（整数枚举写整数）
        emit paramEdited(strNode, strKeyC, varC);
        return true;
    }
    case WsTabKind::Bool:
        emit paramEdited(strNode, strKeyC, value.toBool());
        return true;
    case WsTabKind::Text:
    case WsTabKind::Path:
        emit paramEdited(strNode, strKeyC, value.toString());
        return true;
    default:
        return false;   // 20261021 ZJH 图像 / 引用走连接菜单；区域 / 按钮走训练区
    }
}

bool ToolWorkspace::pressTraining(const QString& strKey) {
    const WsParamTab* pTab = paramTab(strKey);
    if (!pTab || !pTab->bTraining) return false;
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
    if (pTab->eKind == WsTabKind::Roi) emit roiRequested(strNode, strKeyC);
    else emit buttonRequested(strNode, strKeyC);
    return true;
}

bool ToolWorkspace::collapseTab(const QString& strKey, bool bParam) {
    if (bParam) {
        const WsParamTab* pTab = paramTab(strKey);
        if (!pTab || !pTab->bExtra || !pTab->strExposed.isEmpty()) return false;   // 20261021 ZJH 缺省露的 / 开放了的不能收
        const QString strNodeC = ownerOrSelf(m_model, pTab->strOwner), strKeyC = pTab->strKey;   // 20261021 ZJH 先拷（同上）
        emit extraParamRemoved(strNodeC, strKeyC);
        return true;
    }
    for (const WsResultTab& r : m_model.vecResults) {
        if (r.tabId() != strKey || !r.bExtra || !r.strExposed.isEmpty()) continue;
        const QString strNodeC = ownerOrSelf(m_model, r.strOwner), strFieldC = r.strField;   // 20261021 ZJH 先拷（同上）
        emit extraResultRemoved(strNodeC, strFieldC);
        return true;
    }
    return false;
}

QStringList ToolWorkspace::trainingTabKeys() const {
    QStringList lst;
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.bTraining) lst << t.tabId();
    }
    return lst;
}

void ToolWorkspace::addSidePage(QWidget* pPage, const QString& strTitle) {
    if (!pPage) return;
    const int nIdx = m_pSideTabs->indexOf(pPage);
    if (nIdx >= 0) {   // 20261021 ZJH 挂过的：只改标题
        m_pSideTabs->setTabText(nIdx, strTitle);
        return;
    }
    m_pSideTabs->addTab(pPage, strTitle);   // 20261021 ZJH 换父到说明栏（宿主之后不再动它的父子关系）
}

void ToolWorkspace::setSidePageShown(QWidget* pPage, bool bShown) {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;
    if (nIdx < 0) return;
    m_pSideTabs->setTabVisible(nIdx, bShown);
    if (!bShown && m_pSideTabs->currentIndex() == nIdx) m_pSideTabs->setCurrentIndex(0);   // 20261021 ZJH 藏的正是当前页：回快速信息
}

void ToolWorkspace::showSidePage(QWidget* pPage) {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;
    if (nIdx < 0 || !m_pSideTabs->isTabVisible(nIdx)) return;
    if (!m_bInfoOpen) m_pBtnInfo->click();   // 20261021 ZJH 收着：先展开
    m_pSideTabs->setCurrentIndex(nIdx);
}

bool ToolWorkspace::sidePageShown(QWidget* pPage) const {
    const int nIdx = pPage ? m_pSideTabs->indexOf(pPage) : -1;
    return nIdx >= 0 && m_pSideTabs->isTabVisible(nIdx);
}

QStringList ToolWorkspace::sidePageTitles() const {
    QStringList lst;
    for (int i = 0; i < m_pSideTabs->count(); ++i) {
        if (m_pSideTabs->isTabVisible(i)) lst << m_pSideTabs->tabText(i);
    }
    return lst;
}

QString ToolWorkspace::paramTabText(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);
    return pTab ? pTab->strValue : QString();
}

// 20261015 ZJH Q13c-T3：往菜单里加开放项——已开放：「取消开放「名字」」；没开放：「设为配方参数 / 结果」（不能开放时灰着、原因写在菜单项上）
void ToolWorkspace::addExposeActions(QMenu& menu, const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具（群组 = 成员）与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return;   // 20261015 ZJH 页签不在：不加
    if (!menu.isEmpty()) menu.addSeparator();   // 20261015 ZJH 与连接类的菜单项隔开
    const QString strExposed = tabExposedName(strTabId, bParam);   // 20261015 ZJH 此刻的开放名
    if (!strExposed.isEmpty()) {   // 20261015 ZJH 已开放：给取消
        menu.addAction(tr("取消开放「%1」").arg(strExposed), this, [this, strNode, strRef, bParam] { emit unexposeRequested(strNode, strRef, bParam); });  // 20261015 ZJH 点了发取消开放请求，由控制器入撤销栈
        return;  // 20261015 ZJH 已开放就只给取消这一项
    }
    const QString strWhy = exposeRefusal(strTabId, bParam);   // 20261015 ZJH 不能开放的原因
    QAction* pAct = menu.addAction(bParam ? tr("设为配方参数") : tr("设为配方结果"), this, [this, strNode, strRef, bParam] { emit exposeRequested(strNode, strRef, bParam); });  // 20261015 ZJH 按页签种类给开放项，点了发开放请求
    if (!strWhy.isEmpty()) {   // 20261015 ZJH 不能开放：灰着，原因写在悬停与状态提示里
        pAct->setEnabled(false);  // 20261015 ZJH 灰掉：看得见但点不了，让人知道有这功能
        pAct->setText(tr("%1（%2）").arg(pAct->text(), strWhy));  // 20261015 ZJH 原因直接拼在菜单项文字后面，不用再悬停找
    }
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
    const vision::FlowNode* pNode = m_flow.node(strNode);   // 20261015 ZJH 工具（有效流程）
    if (!pNode) return tr("工具「%1」不在流程里").arg(strNode);  // 20261015 ZJH 工具刚被删：说清是哪个
    if (bParam && pNode->paramLocked(strRef)) return tr("这个参数锁定，不能开放");   // 20261015 ZJH 装配主干锁着的（R6）
    QString strWhyNot;   // 20261015 ZJH 不能开放的原因（R4 对应表）
    // 20261015 ZJH 按工具类型与键查能开放成哪些 PLC 类型；一种都没有时 strWhyNot 带原因
    const QVector<vision::ExposeType> vecTypes = vision::exposeTypesFor(bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result,
                                                                        pNode->strType, strRef, *m_pRegistry, &strWhyNot);  // 20261015 ZJH 续行：工具类型、键、登记表、原因出参
    return vecTypes.isEmpty() ? strWhyNot : QString();   // 20261015 ZJH 能开放成至少一种类型 = 没有原因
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

void ToolWorkspace::showTriggerInMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;
    QMenu menu(this);
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发（MERLIC 同）
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);
        menu.exec(ptGlobal);
        return;
    }
    QMenu* pAdd = menu.addMenu(tr("加触发：等它跑完"));
    for (const QString& strSrc : triggerSources(m_flow, m_model.strNode)) pAdd->addAction(strSrc, this, [this, strSrc] { addTriggerFrom(strSrc); });
    pAdd->setEnabled(!pAdd->isEmpty());
    if (!m_model.vecTrigIn.isEmpty()) menu.addSeparator();
    for (const WsCard& c : m_model.vecTrigIn) {
        const QString strSrc = c.strNode;
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) {
            // 20261011 ZJH Q2b 评审 I4：条件门不是触发——拆它等于这个工具每件都跑；在条件工具上改（Q2d：默认支同）
            menu.addAction(tr("条件门「%1」：在条件工具上改").arg(strSrc))->setEnabled(false);
            continue;
        }
        menu.addAction(tr("断开触发「%1」").arg(strSrc), this, [this, strSrc] { removeTriggerFrom(strSrc); });
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showTriggerOutMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发
        QMenu menu(this);
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);
        menu.exec(ptGlobal);
        return;
    }
    if (m_model.bCondition) {   // 20261011 ZJH Q2d：条件工具的这个页签是「条件」支
        showBranchMenu(false, ptGlobal);
        return;
    }
    QMenu menu(this);
    QMenu* pAdd = menu.addMenu(tr("触发：让它等这个跑完"));
    // 20261011 ZJH 候选 = 把本工具列为触发候选的那些工具（连上不成环、还没直接连着）
    for (const vision::FlowNode& n : m_flow.nodes) {
        if (n.strName == m_model.strNode || !triggerSources(m_flow, n.strName).contains(m_model.strNode)) continue;
        const QString strTarget = n.strName, strSelf = m_model.strNode;
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget] { emit triggerAddRequested(strSelf, strTarget); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());
    if (!m_model.vecTrigOut.isEmpty()) menu.addSeparator();
    for (const WsCard& c : m_model.vecTrigOut) {
        const QString strTarget = c.strNode, strSelf = m_model.strNode;
        menu.addAction(tr("断开触发「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit triggerRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showBranchMenu(bool bElse, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_model.bCondition) return;
    QMenu menu(this);
    const QString strSelf = m_model.strNode;   // 20261011 ZJH 条件工具
    QMenu* pAdd = menu.addMenu(bElse ? tr("不成立或出错时跑…") : tr("条件成立时跑…"));
    for (const QString& strTarget : gateTargets(m_flow, strSelf, bElse)) {
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget, bElse] { emit branchAddRequested(strSelf, strTarget, bElse); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());
    const QVector<WsCard>& vec = bElse ? m_model.vecElseOut : m_model.vecTrigOut;   // 20261011 ZJH 这一支现有的后续
    if (!vec.isEmpty()) menu.addSeparator();
    for (const WsCard& c : vec) {
        const QString strTarget = c.strNode;
        menu.addAction(tr("断开「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit branchRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);
}

bool ToolWorkspace::elseTabVisible() const { return m_pElseOutTab && m_pElseOutTab->isVisibleTo(this); }   // 20261011 ZJH 露着（父窗口显示时就看得见）

bool ToolWorkspace::addBranchTo(const QString& strTarget, bool bElse) {
    if (!m_model.bValid || !m_model.bCondition) return false;                          // 20261011 ZJH 不是条件：没有分支页签
    if (!gateTargets(m_flow, m_model.strNode, bElse).contains(strTarget)) return false;   // 20261011 ZJH 不在菜单的候选里
    emit branchAddRequested(m_model.strNode, strTarget, bElse);
    return true;
}

bool ToolWorkspace::removeBranchTo(const QString& strTarget) {
    if (!m_model.bValid || !m_model.bCondition) return false;
    for (const QVector<WsCard>* pVec : {&m_model.vecTrigOut, &m_model.vecElseOut}) {   // 20261011 ZJH 两个分支页签的「断开」
        for (const WsCard& c : *pVec) {
            if (c.strNode != strTarget) continue;
            emit branchRemoveRequested(m_model.strNode, strTarget);
            return true;
        }
    }
    return false;
}

void ToolWorkspace::refreshInfo() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20261028 ZJH P3-g：「还没试跑」空状态——选了单个工具（群组没有自己的结果）、没跑过、不是装配工步（装配工步在生产轮里跑，不试跑）才露
    m_pRunEmpty->setVisible(m_model.bValid && !m_model.bGroup && !m_bHaveRun && !m_bAsmMode);   // 20261028 ZJH 四个条件都满足才露
    if (!m_model.bValid) {
        m_pInfo->clear();
        m_pStatus->clear();
        return;
    }
    if (m_model.bGroup) {
        // 20261011 ZJH Q2d-T11：群组的快速信息说怎么用；状态栏只写名字（MERLIC：群组不提供处理时间）
        QStringList lstG;
        lstG << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
        lstG << tr("群组「%1」：%2 个工具（%3）").arg(m_model.strNode).arg(m_model.lstMembers.size()).arg(m_model.lstMembers.join(tr("、"))).toHtmlEscaped();
        lstG << tr("只露连到组外的参数与结果、各成员的常用数值，名字写「工具名.参数名」").toHtmlEscaped();
        lstG << tr("能改值、能断开 / 改接组外连接、能改名（F2）；不能加触发与参数——要改没露出来的，先取消组合（Ctrl+U）").toHtmlEscaped();
        m_pInfo->setText(lstG.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));
        return;
    }
    const ToolInfo info = ToolCatalog::info(m_model.strType);   // 20261011 ZJH 工具说明
    QStringList lst;
    lst << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
    if (!info.strHint.isEmpty()) lst << info.strHint.toHtmlEscaped();
    if (!m_model.bEnabled) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorWarnText.name(), tr("已停用：这一轮不跑").toHtmlEscaped());   // i18n: skip（富文本）
    if (m_bHaveRun) {
        const double dMs = m_brief.nUs / 1000.0;   // 20261011 ZJH 耗时（毫秒）
        const QString strState = m_brief.status == abi::ToolStatus::Skipped ? tr("跳过")
                                 : (m_brief.status == abi::ToolStatus::Ok ? (m_brief.bOk ? tr("通过") : tr("不通过")) : tr("出错"));
        lst << tr("上次：%1 · %2 毫秒").arg(strState, QString::number(dMs, 'f', 2)).toHtmlEscaped();
        if (!m_brief.strError.isEmpty()) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorNgText.name(), m_brief.strError.toHtmlEscaped());   // i18n: skip（富文本）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(tr("%1：%2 毫秒").arg(m_model.strNode, QString::number(dMs, 'f', 2)), Qt::ElideMiddle, 250));
    } else {
        // 20261021 ZJH Q17-P4：装配工步在生产轮里跑（不试跑），本轮摘要由宿主附在下面
        // 20261028 ZJH P3-g：原来这里加一行「还没跑过：按顶栏「试跑」」，改由下面的「还没试跑」空状态说（带「试跑一帧」按钮）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));
    }
    for (const QString& strLine : m_lstExtraInfo) lst << strLine.toHtmlEscaped();   // 20261021 ZJH Q17-P4：宿主给的附加行（装配工步的本轮摘要）
    m_pInfo->setText(lst.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
}

void ToolWorkspace::pickMultiImages(const QString& strTabId) {
    const WsParamTab* pTab = paramTab(strTabId);
    if (!pTab || !m_pRegistry || !pTab->bMultiKey) return;
    const WsParamTab t = *pTab;   // 20261021 ZJH 拷一份：对话框开着时模型可能被重给
    QStringList lstCand;          // 20261021 ZJH 候选键「工具.字段」（流程顺序、组外）
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strTabId)) {
        if (!c.strField.isEmpty()) lstCand << c.strNode + QLatin1Char('.') + c.strField;
    }
    QStringList lstRest;   // 20261021 ZJH 没选的候选
    const QStringList lstSel = splitMultiKeys(t.strValue, lstCand, &lstRest);   // 20261021 ZJH 已选的，照原顺序
    QString strNew;
    if (!pickOrderedKeys(this, trToolField(t.strLabel), t.strTip, lstSel, lstRest, &strNew)) return;   // 20261021 ZJH 取消：不改
    setMultiImages(strTabId, strNew.split(QLatin1Char(','), Qt::SkipEmptyParts));
}

QString ToolWorkspace::tabHover(const QString& strKey) const {
    const WsParamTab* pTab = paramTab(strKey);
    return pTab ? pTab->strHover : QString();
}

QWidget* ToolWorkspace::inlineEditor() const { return m_pNumberEdit.data(); }

bool ToolWorkspace::setMultiImages(const QString& strKey, const QStringList& lstKeys) {
    const WsParamTab* pTab = paramTab(strKey);
    if (!pTab || pTab->eKind != WsTabKind::Image || !pTab->bMultiKey) return false;   // 20261021 ZJH 不是多图页签
    const QString strNode = ownerOrSelf(m_model, pTab->strOwner);   // 20261021 ZJH 发信号前拷出来（接收方会重给模型）
    const QString strParam = pTab->strKey;
    emit paramEdited(strNode, strParam, lstKeys.join(QLatin1Char(',')));   // 20261021 ZJH 同属性面板写法：不带空格的逗号
    return true;
}

void ToolWorkspace::setAssemblyMode(bool bOn) {
    if (m_bAsmMode == bOn) return;   // 20261021 ZJH 没变
    m_bAsmMode = bOn;
    if (numberEditing()) m_bRebuildPending = true;   // 20261021 ZJH 正在行内输入：收尾后再重摆（同 setModel）
    else rebuild();
}

void ToolWorkspace::setBackButton(const QString& strText) {
    m_pBtnBack->setText(strText);
    m_pBtnBack->setVisible(!strText.isEmpty());   // 20261021 ZJH 空 = 不露
}

void ToolWorkspace::setMoreButton(bool bShown) {
    m_pBtnMore->setVisible(bShown);
}

bool ToolWorkspace::clickMore() {
    if (m_pBtnMore->isHidden()) return false;   // 20261027 ZJH 不露
    m_pBtnMore->click();                          // 20261027 ZJH 与用户点同一条路
    return true;
}

bool ToolWorkspace::clickBack() {
    if (m_pBtnBack->isHidden()) return false;   // 20261021 ZJH 不露
    m_pBtnBack->click();                          // 20261021 ZJH 与用户点同一条路
    return true;
}

void ToolWorkspace::setImageChoices(const QStringList& lstChoices, int nCurrent) {
    const int nCur = lstChoices.isEmpty() ? -1 : std::clamp(nCurrent, 0, static_cast<int>(lstChoices.size()) - 1);   // 20261021 ZJH 钳进范围
    if (lstChoices == m_lstImageChoices && nCur == m_nImageChoice) return;   // 20261021 ZJH 没变不重摆（按钮可能正在发信号）
    m_lstImageChoices = lstChoices;
    m_nImageChoice = nCur;
    auto* pL = qobject_cast<QHBoxLayout*>(m_pChoiceRow->layout());
    for (const QPointer<QToolButton>& p : m_vecChoiceBtns) {
        if (!p) continue;
        pL->removeWidget(p);
        p->hide();
        p->deleteLater();   // 20261021 ZJH 排着删：可能正处在它自己的 clicked 里
    }
    m_vecChoiceBtns.clear();
    for (int i = 0; i < lstChoices.size(); ++i) {
        auto* pBtn = new QToolButton(m_pChoiceRow);
        pBtn->setText(lstChoices.at(i));
        pBtn->setCheckable(true);
        pBtn->setChecked(i == nCur);
        pBtn->setAutoRaise(true);
        connect(pBtn, &QToolButton::clicked, this, [this, i] { chooseImage(i); });
        pL->insertWidget(i, pBtn);   // 20261021 ZJH 插在弹簧前面
        m_vecChoiceBtns.push_back(pBtn);
    }
    m_pChoiceRow->setVisible(!lstChoices.isEmpty());
}

bool ToolWorkspace::chooseImage(int nIndex) {
    if (nIndex < 0 || nIndex >= m_lstImageChoices.size()) return false;   // 20261021 ZJH 越界
    m_nImageChoice = nIndex;
    for (int i = 0; i < m_vecChoiceBtns.size(); ++i) {
        if (m_vecChoiceBtns.at(i)) m_vecChoiceBtns.at(i)->setChecked(i == nIndex);   // 20261021 ZJH 单选的样子
    }
    emit imageChoiceChosen(nIndex);
    return true;
}

void ToolWorkspace::setExtraInfo(const QStringList& lstLines) {
    if (lstLines == m_lstExtraInfo) return;   // 20261021 ZJH 没变
    m_lstExtraInfo = lstLines;
    refreshInfo();
}

QString ToolWorkspace::infoPlainText() const { return QTextDocumentFragment::fromHtml(m_pInfo->text()).toPlainText(); }

QString ToolWorkspace::nameText() const {
    const auto* pName = static_cast<const WsVertLabel*>(m_pNameTab);   // 20261021 ZJH 内部类
    return pName ? pName->text() : QString();
}

void ToolWorkspace::setTunedKeys(const QString& strNode, const QStringList& lstKeys, int nMs) {
    m_strTunedNode = strNode;                                          // 20261012 ZJH 高亮属于哪个工具
    m_setTunedKeys = QSet<QString>(lstKeys.cbegin(), lstKeys.cend());  // 20261012 ZJH 新的一批顶掉上一批
    m_tunedDeadline = QDeadlineTimer(std::max(0, nMs));                // 20261012 ZJH 到期
    if (!m_pTunedTimer) {                                              // 20261012 ZJH 懒建到期定时器
        m_pTunedTimer = new QTimer(this);
        m_pTunedTimer->setSingleShot(true);
        connect(m_pTunedTimer, &QTimer::timeout, this, [this] {
            m_setTunedKeys.clear();   // 20261012 ZJH 到期：表清空、描边摘掉
            applyTunedMarks();
        });
    }
    m_pTunedTimer->start(std::max(0, nMs));
    applyTunedMarks();   // 20261012 ZJH 此刻露着的页签当场亮
}

bool ToolWorkspace::tunedNow(const WsParamTab& t) const {
    if (m_setTunedKeys.isEmpty() || m_tunedDeadline.hasExpired()) return false;   // 20261012 ZJH 没有 / 过期
    const QString strOwner = t.strOwner.isEmpty() ? m_model.strNode : t.strOwner;   // 20261012 ZJH 群组里按成员认
    return strOwner == m_strTunedNode && m_setTunedKeys.contains(t.strKey);
}

void ToolWorkspace::applyTunedMarks() {
    for (const WsParamTab& t : m_model.vecParams) {
        QFrame* pBody = m_mapTabBodies.value(t.tabId());   // 20261012 ZJH 这一轮的本体（还没重建过 / 已删 = 空）
        if (!pBody) continue;
        const bool bOn = tunedNow(t);                       // 20261012 ZJH 该不该亮
        if (pBody->property("tuned").toBool() == bOn) continue;   // 20261012 ZJH 没变不重贴
        pBody->setProperty("tuned", bOn);
        pBody->style()->unpolish(pBody);   // 20261012 ZJH 属性选择器要重新套一遍样式才生效
        pBody->style()->polish(pBody);
        pBody->update();
    }
}

QStringList ToolWorkspace::tunedTabIds() const {
    QStringList lst;   // 20261012 ZJH 此刻描着边的页签
    for (const WsParamTab& t : m_model.vecParams) {
        const QFrame* pBody = m_mapTabBodies.value(t.tabId());
        if (pBody && pBody->property("tuned").toBool()) lst << t.tabId();
    }
    return lst;
}

QStringList ToolWorkspace::paramTabKeys() const {
    QStringList lst;
    for (const WsParamTab& t : m_model.vecParams) lst << t.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.键」
    return lst;
}

QStringList ToolWorkspace::resultTabFields() const {
    QStringList lst;
    for (const WsResultTab& r : m_model.vecResults) lst << r.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.字段」
    return lst;
}

QStringList ToolWorkspace::cardNodes(int nWhich) const {
    // 20261011 ZJH Q2d：4 = 默认支的后续卡片
    const QVector<WsCard>* pVec = nWhich == 0   ? &m_model.vecPred
                                  : nWhich == 1 ? &m_model.vecSucc
                                  : nWhich == 2 ? &m_model.vecTrigIn
                                  : nWhich == 4 ? &m_model.vecElseOut
                                                : &m_model.vecTrigOut;
    QStringList lst;
    for (const WsCard& c : *pVec) lst << c.strNode;
    return lst;
}

bool ToolWorkspace::tabUnset(const QString& strKey) const {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() == strKey) return t.bUnset;
    }
    return false;
}

QString ToolWorkspace::statusText() const { return m_pStatus->text(); }

bool ToolWorkspace::chooseSource(const QString& strKey, const QString& strSrc, const QString& strField) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    if (!m_model.bValid || !m_pRegistry) return false;
    const WsParamTab* pTab = findParamTab(m_model, strKey);   // 20261011 ZJH Q2d-T11：标识 → 成员与键
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;
    const QString strRawKey = pTab ? pTab->strKey : strKey;
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {
        if (c.strNode == strSrc && c.strField == strField) {
            emit connectRequested(strOwner, strRawKey, strSrc, strField);   // 20261011 ZJH 在候选里：交给编辑器（群组：写到成员）
            return true;
        }
    }
    return false;   // 20261011 ZJH 不在候选里（菜单里本来就没有这一项）
}

bool ToolWorkspace::chooseTarget(const QString& strField, const QString& strNode, const QString& strKey) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    if (!m_model.bValid || !m_pRegistry) return false;
    const WsResultTab* pTab = findResultTab(m_model, strField);   // 20261011 ZJH Q2d-T11：标识 → 成员与字段
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;
    const QString strRawField = pTab ? pTab->strField : strField;
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {
        if (t.strNode == strNode && t.strKey == strKey) {
            emit connectRequested(strNode, strKey, strOwner, strRawField);   // 20261011 ZJH 后面那个工具的参数接到本工具（群组：成员）的结果
            return true;
        }
    }
    return false;
}

bool ToolWorkspace::dropResult(const QString& strField, const QString& strNode, const QString& strKey) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有放置区
    // 20261011 ZJH 放置区弹出的候选与「连接至…」是同一份：放下之后选一项走同一条路
    if (!resultTabFields().contains(strField)) return false;   // 20261011 ZJH 只有露着的结果页签拖得出来
    return chooseTarget(strField, strNode, strKey);
}

bool ToolWorkspace::chooseDisconnect(const QString& strKey, const QString& strSrc) {
    if (m_bAsmMode) return false;   // 20261021 ZJH Q17-P4：装配模式没有连接菜单
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref) continue;
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            if (tg.strNode == strSrc) {
                emit disconnectRequested(ownerOrSelf(m_model, t.strOwner), t.strKey, strSrc);   // 20261011 ZJH Q2d-T11：群组写到成员
                return true;
            }
        }
    }
    return false;   // 20261011 ZJH 没连着它 / 输入图（不给断开）
}

bool ToolWorkspace::stepNumber(const QString& strKey, int nDir) {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;
        double dNew = t.dValue + nDir * t.dStep;                    // 20261011 ZJH 按步长
        if (t.bHasRange) dNew = std::clamp(dNew, t.dMin, t.dMax);   // 20261011 ZJH 钳到规格范围
        if (t.bInt) dNew = std::round(dNew);
        const QString strNodeC = ownerOrSelf(m_model, t.strOwner), strKeyC = t.strKey;   // 20261021 ZJH Q17-P1：先拷——收信号的一方写值会让工作区重建、t 随旧模型没了
        emit valueEdited(strNodeC, strKeyC, dNew);   // 20261011 ZJH Q2d-T11：群组写到成员
        return true;
    }
    return false;
}

bool ToolWorkspace::editNumber(const QString& strKey, double dValue) {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;
        const QString strNodeC = ownerOrSelf(m_model, t.strOwner), strKeyC = t.strKey;   // 20261021 ZJH Q17-P1：先拷（同上）
        emit valueEdited(strNodeC, strKeyC, t.bInt ? std::round(dValue) : dValue);   // 20261011 ZJH 范围由方案钳；Q2d-T11：群组写到成员
        return true;
    }
    return false;
}

bool ToolWorkspace::addParamTab(const QString& strKey) {
    if (!m_model.lstMoreParams.contains(strKey)) return false;
    emit extraParamAdded(m_model.strNode, strKey);
    return true;
}

bool ToolWorkspace::addResultTab(const QString& strField) {
    if (!m_model.lstMoreResults.contains(strField)) return false;
    emit extraResultAdded(m_model.strNode, strField);
    return true;
}

bool ToolWorkspace::addTriggerFrom(const QString& strSrc) {
    if (!m_model.bValid || m_model.bGroup || !triggerSources(m_flow, m_model.strNode).contains(strSrc)) return false;   // 20261011 ZJH Q2d-T11：群组不能加触发
    emit triggerAddRequested(strSrc, m_model.strNode);
    return true;
}

bool ToolWorkspace::removeTriggerFrom(const QString& strSrc) {
    if (m_model.bGroup) return false;   // 20261011 ZJH Q2d-T11：群组不动触发（要改先取消组合）
    for (const WsCard& c : m_model.vecTrigIn) {
        if (c.strNode == strSrc && c.eKind != ToolEdgeKind::Gate && c.eKind != ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2b 评审 I4：门不算触发（Q2d：默认支同）
            emit triggerRemoveRequested(strSrc, m_model.strNode);
            return true;
        }
    }
    return false;
}

bool ToolWorkspace::beginNumberEdit(const QString& strKey, const QString& strText) {
    bool bNumber = false;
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
    if (!bNumber) return false;
    cancelNumberEdit();                           // 20261011 ZJH 同时只开一个
    // 20261029 ZJH 审核 P3b2：先收旧框、再取页签——收旧框时会补做推迟的重建（同一工具刷新时推迟的），把此刻露着的页签藏起来等删；
    // 原来先取页签再收旧框，新框挂在被藏起来的旧页签上看不见（随后跟着旧页签一起删），双击像没反应
    QWidget* pTab = tabWidgetFor(strKey, true);   // 20261011 ZJH 那个数值页签（20261029 ZJH 重建之后露着的那个）
    if (!pTab) return false;                      // 20261029 ZJH 重建后没有这个页签：不开框
    auto* pEdit = new WsInlineEdit(strText, pTab);   // 20261011 ZJH 盖在页签身上（20261021 ZJH Q17 评审：Esc 不提交）
    pEdit->fnEscape = [this] { cancelNumberEdit(); };   // 20261021 ZJH 关掉、不提交（deleteLater，不在它自己的按键处理里删）
    pEdit->setGeometry(pTab->rect());
    pEdit->setValidator(new QDoubleValidator(pEdit));
    pEdit->selectAll();
    pEdit->show();
    pEdit->setFocus(Qt::OtherFocusReason);
    m_pNumberEdit = pEdit;
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strNodeT, strKeyT, bIntT] {
        if (pEdit->property("done").toBool()) return;   // 20261011 ZJH 回车之后失焦还会再来一次
        pEdit->setProperty("done", true);
        bool bOk = false;
        const double dValue = QLocale::c().toDouble(pEdit->text().trimmed(), &bOk);
        pEdit->hide();
        pEdit->deleteLater();
        // 20261029 ZJH 审核 A8-1：只写开框时抓下的目标（同 editNumber：范围由方案钳，整数参数取整）
        if (bOk) emit valueEdited(strNodeT, strKeyT, bIntT ? std::round(dValue) : dValue);
        finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
    });
    return true;
}

bool ToolWorkspace::numberEditing() const { return !m_pNumberEdit.isNull() && m_pNumberEdit->isVisible(); }

void ToolWorkspace::cancelNumberEdit() {
    if (m_pNumberEdit.isNull()) return;
    m_pNumberEdit->setProperty("done", true);   // 20261011 ZJH 关掉时不提交
    m_pNumberEdit->hide();
    m_pNumberEdit->deleteLater();
    m_pNumberEdit.clear();
    finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
}

QString ToolWorkspace::deleteButtonTip() const { return m_pBtnDelete->toolTip(); }   // 20261011 ZJH Q2d 评审 B-M3：用例口

bool ToolWorkspace::activateCard(const QString& strNode) {
    for (int i = 0; i < 5; ++i) {   // 20261011 ZJH Q2d 评审 B-I5：含 4 = 默认支那一列（原来漏了，双击没反应）
        if (cardNodes(i).contains(strNode)) {
            emit nodeActivated(strNode);
            return true;
        }
    }
    return false;
}

}  // namespace quartz::ui
