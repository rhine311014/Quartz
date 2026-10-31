#include "NodeItem.h"
#include "FlowListRows.h"   // 20260925 ZJH A5c：状态文字与流程清单共用 nodeStatusText

#include "Theme.h"
#include "ToolCatalog.h"

#include <QCursor>       // 20260909 ZJH U1-d Task 3：▶ 热区换手型光标——QGraphicsItem::setCursor/cursor() 要完整的 QCursor 类型
#include <QFontMetricsF>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>   // 20260909 ZJH U1-d Task 3：▶ 三角形用 QPolygonF 三点构造
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260907 ZJH 卡片圆角半径。设计给的是固定 6，不走 ThemeTokens::nRadiusPx——那个令牌是给 QSS 控件用的，
// 两套主题都是 6，此处硬编成同一个数值是为了让端口坐标、边框内缩量这些几何量在一处闭合，不受令牌改动牵连
constexpr double kRadius = 6.0;
constexpr double kTextMargin = 10.0;   // 体内文字左右留白：略大于端口半径（悬停 7），保证文字不会压到端口圆点上

// 20260907 ZJH 按运行态取边框色。与 RailBar::nodeColor() 同一套判据（Timeout 琥珀 / Ok 且 bOk 绿 / 其余红），
// 未跑用 colorBorder 这个中性描边色——它本来就是"没有语义、只是个框"的意思，正合"还没跑过"的语义
QColor borderColorFor(NodeItem::NodeState state, const ThemeTokens& t) {
    // 20261031 ZJH 按运行态逐档取色
    switch (state) {
        case NodeItem::NodeState::Ok:      return t.colorOkText;     // 20261031 ZJH 跑通且合格
        case NodeItem::NodeState::Ng:      return t.colorNgText;     // 20261031 ZJH 量出来超差
        case NodeItem::NodeState::Timeout: return t.colorWarnText;   // 琥珀，与窄栏超时圆点同色（20261022 ZJH 界面 P1-e：原借选中色，选中改蓝后改用警示色）
        case NodeItem::NodeState::Unrun:   return t.colorBorder;   // 20261031 ZJH 还没跑过：中性描边色
        case NodeItem::NodeState::Skipped: return t.colorBorder;   // 20260918 ZJH 没跑就是没跑：与"未跑"同一个中性描边色，绝不给绿也不给红
        case NodeItem::NodeState::Failed:  return t.colorNgText;       // 20260925 ZJH A5c：红，但画成虚线（见 paint），与判 NG 的实线分开
        case NodeItem::NodeState::Aborted: return t.colorTextDim;  // 20260925 ZJH A5c：被叫停不是判废，中性色，比"未跑"的描边亮一档以示"跑过"
        case NodeItem::NodeState::Gate:    return t.colorTextDim;  // 20260927 ZJH ④：条件跑成了——跑过、但结论是中性的，同「被叫停」那一档
    }
    return t.colorBorder;   // 20260907 ZJH 兜底：四个枚举值上面已全覆盖，这行只为消掉 /W4 的"不是所有路径都返回值"
}

}   // namespace

// ---------------------------------------------------------------- PortItem

PortItem::PortItem(NodeItem* pNode, bool bOutput)
    : QGraphicsEllipseItem(pNode), m_pNode(pNode), m_bOutput(bOutput) {
    // 20260907 ZJH 外接矩形以原点为中心（而不是设计文字里写的左上角 (-5, …)）：两种写法几何上完全等价，
    // 但"原点即圆心"让 centerScenePos() 直接退化成 scenePos()，连线端点取值不必再算半径偏移，少一处出错点
    setDiameter(kDiameter);
    // 20260907 ZJH 圆心贴在卡片左/右边缘、体高中线上：输入在 x=0、输出在 x=kNodeW，y 都是标题条下沿加半个体高
    const double dCy = NodeItem::kHeadH + NodeItem::kBodyH / 2.0;
    setPos(bOutput ? static_cast<double>(NodeItem::kNodeW) : 0.0, dCy);  // 20261031 ZJH 输出贴右缘、输入贴左缘，纵向都在体高中线
    setAcceptHoverEvents(true);   // 悬停放大要靠它，QGraphicsItem 默认不收悬停事件
    setZValue(2.0);               // 压在卡片体（z=1）之上，保证端口永远可点、不被父项遮住
    // 20260907 ZJH 这里设一次 pen/brush 只是为了让基类 boundingRect() 把 1px 描边宽度算进去（它读 pen().widthF()）；
    // 真正显示用的颜色在 paint() 里每次从令牌现取，所以主题切换后不需要回头改这两个值
    const ThemeTokens& t = Theme::instance().tokens();
    // 20261004 ZJH 端口描边改用独立令牌 colorPortStroke（原来借图像区底色；图像区在浅色主题下变浅了，值取原来借到的那个）
    setPen(QPen(t.colorPortStroke, 1.0));
    setBrush(t.colorAccent);  // 20261031 ZJH 填充用强调色，与 paint 里现取的同一个令牌
    // 20261031 ZJH 悬停提示：输出端口说怎么连线，输入端口只标名字
    setToolTip(bOutput ? QCoreApplication::translate("quartz::ui::NodeItem", "输出：按住拖到下一个节点连线") : QCoreApplication::translate("quartz::ui::NodeItem", "输入"));
}

// 20261031 ZJH 改端口直径，圆心保持在原点
void PortItem::setDiameter(double dDiameter) {
    // 20260907 ZJH setRect 内部会调 prepareGeometryChange()，缩放端口不会留下重绘残影，本函数不必自己再调
    setRect(-dDiameter / 2.0, -dDiameter / 2.0, dDiameter, dDiameter);
}

// 20261031 ZJH 画端口圆点，颜色每次从主题令牌现取
void PortItem::paint(QPainter* pPainter, const QStyleOptionGraphicsItem*, QWidget*) {
    // 20260907 ZJH 不调基类 paint、也不在这里 setPen/setBrush：基类靠成员 pen()/brush() 作画，而在 paint 里
    // 改这两个成员会触发 update() 从而无限重绘。直接用局部画笔画同一个椭圆，既避开重绘环，又满足
    // "颜色每次 paint 现取、不缓存"的主题要求
    const ThemeTokens& t = Theme::instance().tokens();
    pPainter->setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，小圆点边缘才不毛糙
    pPainter->setPen(QPen(t.colorPortStroke, 1.0));   // 深色描边把圆点从卡片底色上分离出来（20261004 ZJH 独立令牌，不再借图像区底色）
    pPainter->setBrush(t.colorAccent);             // 主强调色填充：端口是"可交互"的视觉信号
    pPainter->drawEllipse(rect());                 // 20261031 ZJH 按当前外接矩形画圆，悬停时已放大
}

// 20261031 ZJH 鼠标进入端口
void PortItem::hoverEnterEvent(QGraphicsSceneHoverEvent* pEvent) {
    setDiameter(kHoverDiameter);   // 放大既是"这里能拖"的提示，也真的把命中区域变大，不必像素级对准
    QGraphicsEllipseItem::hoverEnterEvent(pEvent);  // 20261031 ZJH 交回基类做缺省处理
}

// 20261031 ZJH 鼠标离开端口
void PortItem::hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) {
    setDiameter(kDiameter);   // 复原，否则鼠标划过一圈之后满屏都是放大的端口
    QGraphicsEllipseItem::hoverLeaveEvent(pEvent);  // 20261031 ZJH 交回基类做缺省处理
}

// ---------------------------------------------------------------- NodeItem

NodeItem::NodeItem(const QString& strName, const QString& strType, QGraphicsItem* pParent)
    : QGraphicsObject(pParent), m_strName(strName), m_strType(strType),
      m_strLine1(QCoreApplication::translate("quartz::ui::NodeItem", "未跑")) {   // 20260907 ZJH 缺省第一行就是"未跑"，与 RailBar 从未跑过的节点措辞一致
    // 20260907 ZJH 三个标志缺一不可：Movable 让用户拖动、Selectable 让删除/属性面板能选中它、
    // SendsGeometryChanges 让 itemChange 收到 ItemPositionHasChanged（Qt 默认关掉这个通知以省开销）
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setZValue(1.0);   // 卡片压在连线（z=0）之上：连线从卡片背后穿过，视觉上才像"接到端口上"
    setToolTip(strName);  // 20261031 ZJH 悬停先显示节点名，有了结果再由 updateToolTip 补全
    // 20260909 ZJH U1-d Task 3：卡片本体也要收悬停事件（此前只有两个 PortItem 子图元收）——标题条右侧的
    // ▶「运行到此」热区要在鼠标移进去时换成手型光标，没有这一行 hoverMoveEvent 一次都不会被调用
    setAcceptHoverEvents(true);
    // 20260907 ZJH 两个端口做成子图元，构造顺序上父项（this）此刻已经是完整的 QGraphicsItem，可安全当父用
    m_pPortIn = new PortItem(this, false);
    m_pPortOut = new PortItem(this, true);  // 20261031 ZJH 右侧输出端口
    rebuildTextCache();   // 20260907 ZJH 先把字体与省略后的文字算出来，paint() 里就不必每帧再算一遍
}

// 20260907 ZJH 修复轮 1（M9）：字体与省略结果的唯一产出点。字体从令牌现取（换主题会变字族/字号），
// 省略宽度用卡片可用宽（总宽减去左右各 kTextMargin）。第二行为空串时不做省略、也不画，省一次无谓计算
void NodeItem::rebuildTextCache() {
    const ThemeTokens& t = Theme::instance().tokens();                // 20261031 ZJH 当前主题的字体令牌
    m_fontTitle = QFont(t.strFontFamily, t.nFontPt);                  // 20261031 ZJH 标题字体：主题字族、正文字号
    m_fontTitle.setBold(true);                                        // 标题加粗：卡片上唯一的主信息
    m_fontBody = QFont(t.strFontFamily, qMax(7, t.nFontPt - 1));      // 体内两行比正文小 1pt，qMax 兜住下限防非法字号
    const double dTextW = kNodeW - 2.0 * kTextMargin;                 // 可用文字宽，体内两行用它
    // 20260909 ZJH U1-d Task 3：标题这一段的可用宽要再减去 ▶ 热区的边长（kHeadH）——热区压在标题条最右侧，
    // 标题若仍按整条宽度省略，长名字会一路画到 ▶ 底下把它糊掉。体内两行不受影响（热区只占标题条那一行）
    // 20260918 ZJH 用户 09-18 节点勾选：标题两侧各让出一格——右边是 ▶，左边是勾选框，
    // 不减这一格的话长节点名会画到勾选框底下
    const double dTitleW = dTextW - 2.0 * static_cast<double>(kHeadH);
    // 20260907 ZJH 节点名可以很长（去重后还带" 2"后缀），超宽中间省略——宁可看不全也不能画到卡片外面去
    m_strTitleShown = QFontMetricsF(m_fontTitle).elidedText(m_strName, Qt::ElideMiddle, dTitleW);
    const QFontMetricsF fmBody(m_fontBody);  // 20261031 ZJH 体内两行的字体度量，省略与徽标宽度都靠它
    // 20260918 ZJH 用户 09-18 节点勾选：停用时第一行一律「已停用」，压过运行态那三个词——用户此刻要知道的是
    // "它不参与了"，而不是"它上一轮 OK 过"。m_strLine1 本身不动（重新启用时不必回头重算它）
    // 20260918 ZJH 停用时第一行一律「已停用」，压过运行态那三个词——用户此刻要知道的是"它不参与了"。
    // setBrief 收到 Skipped 时已经写好了这句，这里再兜一次：勾掉的那一瞬间还没跑过新的一轮，
    // m_strLine1 停在上一轮的「OK」上，不覆盖就会出现"灰卡片写着 OK"的自相矛盾
    // 20260928 ZJH ⑤b P3e：源卡片第一行右侧挂「逐个 ×6」徽标——状态词让出徽标那一截，免得压在一起
    const double dLine1W = m_instRole == InstanceRole::Source ? dTextW - fmBody.horizontalAdvance(instanceSourceBadge(m_nFound)) - 6.0 : dTextW;
    // 20261031 ZJH 第一行：停用写「已停用」，否则写状态词，超宽右侧省略
    m_strLine1Shown = fmBody.elidedText(m_bEnabled ? m_strLine1 : tr("已停用"), Qt::ElideRight, dLine1W);
    // 20261031 ZJH 第二行：空串不省略也不画，否则按可用宽右侧省略
    m_strLine2Shown = m_strLine2.isEmpty() ? QString() : fmBody.elidedText(m_strLine2, Qt::ElideRight, dTextW);
    update();   // 排版变了必然要重画；本函数的每个调用点都是"内容真的变了"，不存在白刷
}

// 20261031 ZJH 换主题时由画布逐张调用
void NodeItem::refreshTheme() {
    rebuildTextCache();   // 20260907 ZJH 换主题：字族/字号可能变，省略结果必须按新字体重算，不能只 update()
}

// 20261031 ZJH 改名后同步标题与悬停提示
void NodeItem::setNodeName(const QString& strName) {
    if (m_strName == strName) return;   // 20260907 ZJH 改成同一个名字是无操作，不必白重排一次版
    m_strName = strName;  // 20261031 ZJH 记下新名字
    updateToolTip();      // 20260914 ZJH M0-T2：统一走这个出口，改名时保住已有的失败原因那一行
    rebuildTextCache();   // 标题文字变了要按新名字重算省略并重绘；moved 信号带的名字下次发时自然是新名字
}

// 20261031 ZJH 按一轮的简报定卡片档位与两行文字，内容没变就不重画
void NodeItem::setBrief(const vision::NodeBrief& brief) {
    // 20260907 ZJH 判据与 RailBar::nodeColor() 逐条对齐：Timeout 优先（它既不算通过也不算判废，单独给琥珀），
    // 然后才是"跑通且自判合格"给绿；剩下的（status 是别的失败值，或 status Ok 但 bOk 假的"跑通了但 NG"）一律红
    // 修复轮 1（I2）：先算到三个局部量里，跟成员比过之后才决定要不要落库——见下面那道相等守卫
    NodeState state = NodeState::Ng;
    QString   strLine1;  // 20261031 ZJH 体内第一行的状态词
    // 20260925 ZJH P1 复查 R5：**停用的节点一律按 Skipped 摆**，不管送来的简报说什么。
    // 刚勾掉、还没「应用到运行」时，产线仍按旧流程在跑它，简报照样送来 NG/失败——
    // 画出来就是蒙灰的卡片底下一行红字，而这个节点在用户眼里已经不参与了
    const abi::ToolStatus status = m_bEnabled ? brief.status : abi::ToolStatus::Skipped;
    // 20260918 ZJH 用户 09-18：Skipped 必须单独一支，否则会落进最后那个 else 被画成红色——
    // 单跑一次就把上游全染红，是最刺眼的假信息。两种措辞分开：被勾掉的说「已停用」，
    // 这一轮没轮到的说「未重跑」（它上一轮的结论仍然作数，只是这次没有重新算）
    if (status == abi::ToolStatus::Skipped) {
        // 20260928 ZJH ④-r：跳过却被引擎判了不合格（J1 停用的判定 / J3）画成红卡片——它就是本件 NG 的原因。
        // 判据用简报自己的状态：刚勾掉、简报还是上一轮的（不是 Skipped）照旧灰
        state = vision::skippedButNg(brief.status, brief.bOk, brief.skipReason) ? NodeState::Ng : NodeState::Skipped;
        // 20260927 ZJH ④：按引擎给的原因固定三个词（已停用 / 沿用上次 / 不适用），与流程清单同一份映射；
        // 卡片被勾掉而简报还是旧的（原因不是 Disabled）时照旧写「已停用」
        strLine1 = m_bEnabled ? nodeStatusText(status, brief.bOk, true, brief.skipReason) : tr("已停用");
    } else if (brief.nGate != 0 && status == abi::ToolStatus::Ok) {  // 20261031 ZJH 条件节点跑成了
        // 20260927 ZJH ④：条件节点跑成了——放行 / 不放行中性色；落空（引擎补了 ok=false）才红。读到的值放第二行（卡片窄）
        state = brief.bOk ? NodeState::Gate : NodeState::Ng;
        strLine1 = gateStatusText(brief.nGate, brief.bOk, QString());  // 20261031 ZJH 第一行写放行、不放行或落空，读到的值另放第二行
    } else if (status == abi::ToolStatus::Timeout) {                   // 20261031 ZJH 超时
        state = NodeState::Timeout;  // 20261031 ZJH 琥珀边框
        strLine1 = tr("超时");         // 20261031 ZJH 第一行写超时
    } else if (status == abi::ToolStatus::Ok && brief.bOk) {  // 20261031 ZJH 跑通且合格
        state = NodeState::Ok;       // 20261031 ZJH 绿边框
        strLine1 = QStringLiteral("OK");     // 20261031 ZJH 第一行写 OK
    } else if (status == abi::ToolStatus::Ok) {  // 20261031 ZJH 跑通了但没合格
        state = NodeState::Ng;               // 跑通了、量出来超差：这才是「NG」
        strLine1 = ngWithInstance(QStringLiteral("NG"), brief.nFirstNg, brief.bCavity);   // 20260928 ZJH ⑤b P3e：逐个检测时带第一个不合格「NG（#3）」；P5a 穴位「NG（3 号穴）」
    } else if (status == abi::ToolStatus::Aborted) {  // 20261031 ZJH 本轮被叫停，算子收到停止请求主动退出
        state = NodeState::Aborted;          // 20260925 ZJH A5c：被叫停，不是判废
        strLine1 = nodeStatusText(status, brief.bOk, m_bEnabled);   // 20261031 ZJH 第一行写「已停止」，与流程清单同一份说法
    } else {  // 20261031 ZJH 其余失败状态
        state = NodeState::Failed;           // 20260925 ZJH A5c：未找到 / 输入错 / 配置错 / 失败——根本没量出来
        strLine1 = nodeStatusText(status, brief.bOk, m_bEnabled);   // 与流程清单逐字一致
    }
    // 20260907 ZJH nUs 是微秒，除 1000.0 转毫秒保留 1 位小数，格式与 RailBar 的「12.3 ms」完全一致——
    // 同一个节点在窄栏和画布上显示的耗时必须一模一样，否则操作员会以为是两个不同的数
    // 20260918 ZJH Skipped 不写耗时：它一次都没跑，摆一个「0.0 ms」等于说"跑了，快得很"，正好相反
    // 20260927 ZJH ④：条件节点第二行写读到的值（「读到 反面」）——为什么放 / 不放比耗时有用；没读到才退回耗时
    // 20260928 ZJH ⑤b P3e：耗时那一行对区内节点带个数「6 个 · 72.0 ms」（与流程清单同一个 nodeTimeText）；原始数先存下，
    // 画布后算出角色时（setInstanceRole）按新角色重排这一行
    const bool bGateValue = brief.nGate != 0 && status == abi::ToolStatus::Ok && !brief.strGateValue.isEmpty();
    m_nUs = brief.nUs;  // 20261031 ZJH 记下耗时，换角色时要按新角色重排第二行
    m_nInstances = brief.nInstances;  // 20261031 ZJH 记下个数，同上
    m_bHasTime = status != abi::ToolStatus::Skipped && !bGateValue;  // 20261031 ZJH 跳过、条件读到值时第二行不是耗时
    // 20261031 ZJH 第二行：跳过不写，条件读到值写值，其余写耗时（区内成员带个数）
    const QString strLine2 = status == abi::ToolStatus::Skipped
                                 ? QString()
                                 : bGateValue
                                       ? tr("读到 %1").arg(brief.strGateValue)
                                       : nodeTimeText(brief.nUs, m_instRole == InstanceRole::Member ? brief.nInstances : -1);
    const bool bFoundChanged = m_nFound != brief.nInstances;   // 20260928 ZJH ⑤b P3e：源徽标「逐个 ×6」的个数变了也要重画
    m_nFound = brief.nInstances;  // 20261031 ZJH 记下源这一件找到几个，徽标要用
    // 20260907 ZJH 修复轮 1（I2）增量守卫：三项全同就直接走人。applyBriefs 每帧（设计 §11 是 20 fps）把全部
    // 节点过一遍，而相邻两帧之间绝大多数节点的状态与两行文字完全没变；没有这道守卫就是上百个 update()
    // 加上百次重排版，白烧 CPU。WireItem::setDownstreamNg 早就有同款守卫，当初节点侧漏了。
    // 耗时字符串参与比较——它变了本来就该重画，不能为了少刷几次把它排除在外（那会让画面停在旧数字上）
    // 20260914 ZJH M0-T2（U-07）：失败原因也参与这道守卫——只有原因变了（状态与两行文字都没变）
    // 同样要刷新 tooltip，否则会停在上一轮的报文上，排障时看到的是一条过期信息，比没有更糟
    if (state == m_state && strLine1 == m_strLine1 && strLine2 == m_strLine2 && brief.strError == m_strError && !bFoundChanged) return;
    m_state = state;  // 20261031 ZJH 落库：边框档位
    m_strLine1 = strLine1;  // 20261031 ZJH 第一行原文
    m_strLine2 = strLine2;  // 20261031 ZJH 第二行原文
    m_strError = brief.strError;  // 20261031 ZJH 失败原因，进悬停提示
    updateToolTip();      // 20261031 ZJH 悬停提示跟着刷新
    rebuildTextCache();   // 内部已经 update()，这里不必再调一次
}

// 20261031 ZJH 重建悬停提示：节点名，再按需补停用说明、失败原因、未设定提示与引用问题
void NodeItem::updateToolTip() {
    // 20260914 ZJH M0-T2（U-07）：失败原因放 tooltip 不放卡面——卡片就那么大，塞一句 HALCON 报文
    // 会把节点名挤没；而"为什么失败"是排障时才需要的信息，鼠标停一下就能看到，正合适。
    // 没有原因时 tooltip 退回只有节点名，与 setNodeName 的既有行为一致
    // 20260918 ZJH 用户 09-18 节点勾选：停用时把话说全——卡面只有"已停用"三个字，tooltip 补上怎么恢复
    QString strTip = m_strName;
    if (!m_bEnabled) strTip += tr("\n已停用：本节点不参与运行（点标题左侧的勾选框恢复）");  // 20261031 ZJH 停用：补一句怎么恢复
    if (!m_strError.isEmpty()) strTip += tr("\n失败原因：%1").arg(m_strError);  // 20261031 ZJH 有失败原因就附上
    if (m_bRecipeUnset) strTip += tr("\n本配方从没设定过这个节点：参数是出厂缺省。改它的任一参数即确认");  // 20261031 ZJH 本配方未设定：说清怎么消掉角标
    // 20260927 ZJH ②：引用问题逐条列出（卡面只有一个小三角，原因放这里——同失败原因的取舍）
    for (const QString& s : m_lstRefErrors) strTip += tr("\n引用错误：%1").arg(s);
    for (const QString& s : m_lstRefWarnings) strTip += tr("\n引用提醒：%1").arg(s);  // 20261031 ZJH 引用提醒逐条列出
    setToolTip(strTip);  // 20261031 ZJH 交给图元
}

// 20261031 ZJH 回到未跑：清掉档位、两行文字、个数与失败原因
void NodeItem::clearBrief() {
    // 20260907 ZJH 修复轮 1（I2）同款守卫：换工位/应用拓扑后 clearBriefs 会把全部节点过一遍，而多数本就是灰的
    if (m_state == NodeState::Unrun && m_strLine1 == tr("未跑") && m_strLine2.isEmpty()
        && m_strError.isEmpty()) return;
    m_state = NodeState::Unrun;  // 20261031 ZJH 档位回到未跑
    m_strLine1 = tr("未跑");       // 20261031 ZJH 第一行回到未跑
    m_strLine2.clear();   // 20260907 ZJH 连旧耗时一起抹掉：留着一个"上次跑出来的数字"配灰色未跑框自相矛盾（同 RailBar 的取舍）
    m_bHasTime = false;   // 20260928 ZJH ⑤b P3e：没有耗时行、源徽标回到「逐个」（个数不知道）
    m_nFound = -1;        // 20261031 ZJH 源找到几个回到不知道
    // 20260914 ZJH M0-T2（U-07）：失败原因同理一起抹——回到"未跑"还挂着上一轮的报文，
    // 鼠标停上去看到一条与当前状态矛盾的信息，比没有更容易误导
    m_strError.clear();
    updateToolTip();  // 20261031 ZJH 悬停提示退回只有节点名
    rebuildTextCache();  // 20261031 ZJH 重算省略文字并重画
}

void NodeItem::setNodeEnabled(bool bEnabled) {   // 20260929 ZJH 规范审查 P0-7：原名 setEnabled（遮蔽 QGraphicsItem 的非虚同名函数）
    // 20260918 ZJH 用户 09-18 节点勾选：只改外观。体内第一行在停用时写「已停用」——它比边框颜色更直白，
    // 而边框此刻仍是上一轮的运行态（那是事实：这个节点上一次确实跑出过那个结果），两者不冲突
    if (m_bEnabled == bEnabled) return;   // 值没变不白重排一次版（rebuildScene 会把全部节点过一遍）
    m_bEnabled = bEnabled;                // 20261031 ZJH 记下新值
    // 20260918 ZJH 勾掉的那一下就把边框打回中性：卡片压暗了却还镶着一圈绿边，等于说"它合格"——
    // 而它此刻根本不参与。恢复启用时不动 m_state：上一轮的结论仍是事实，下一次运行会覆盖它
    if (!bEnabled) m_state = NodeState::Skipped;
    updateToolTip();      // 停用/恢复的说明要跟着变
    rebuildTextCache();   // 第一行文字要跟着变，内部已经 update()
}

// 20261031 ZJH 标出这个节点在本配方里从没设定过
void NodeItem::setRecipeUnset(bool bUnset) {
    if (m_bRecipeUnset == bUnset) return;   // 值没变不白重画（rebuildScene 会把全部节点过一遍）
    m_bRecipeUnset = bUnset;                // 20261031 ZJH 记下新值
    updateToolTip();                        // 20261031 ZJH 悬停提示加上或去掉那一句
    update();  // 20261031 ZJH 角标要重画
}

// 20261031 ZJH 设逐个检测里的角色与所在区是否有效
void NodeItem::setInstanceRole(InstanceRole role, bool bValid) {
    if (m_instRole == role && m_bInstValid == bValid) return;   // 没变不白重排（每次改参都会全量刷一遍）
    m_instRole = role;  // 20261031 ZJH 记下角色
    m_bInstValid = bValid;  // 20261031 ZJH 记下区是否有效
    // 20260928 ZJH ⑤b P3e：第二行是耗时时按新角色重排（区内带个数）；源的徽标占第一行右侧，省略宽度随之变
    if (m_bHasTime) m_strLine2 = nodeTimeText(m_nUs, role == InstanceRole::Member ? m_nInstances : -1);
    rebuildTextCache();     // 20261031 ZJH 徽标与色带都要重排重画
}

// 20261031 ZJH 设引用体检的错误与提醒
void NodeItem::setRefIssues(const QStringList& lstErrors, const QStringList& lstWarnings) {
    if (m_lstRefErrors == lstErrors && m_lstRefWarnings == lstWarnings) return;   // 没变不白重画（每次改动都会全量刷一遍）
    m_lstRefErrors = lstErrors;  // 20261031 ZJH 记下错误
    m_lstRefWarnings = lstWarnings;  // 20261031 ZJH 记下提醒
    updateToolTip();                 // 20261031 ZJH 悬停提示逐条列出
    update();                        // 20261031 ZJH 角标要重画
}

// 20261031 ZJH 开或关成环高亮红框
void NodeItem::setCycleHighlight(bool bOn) {
    if (m_bCycleHighlight == bOn) return;   // 值没变就别白重绘一遍（highlightCycle 可能被连点几次触发）
    m_bCycleHighlight = bOn;                // 20261031 ZJH 记下新值
    update();  // 20261031 ZJH 重画红框
}

// 20261031 ZJH 外接矩形：卡片四周各多留 3 像素给外框与抗锯齿
QRectF NodeItem::boundingRect() const {
    // 20260907 ZJH 比卡片本体四周各多一圈：选中时的 2px 外框画在 -1 处、笔宽向外还占半像素，
    // 不留这圈余量的话外框会被裁掉一半，拖动时还会留下重绘残影
    // 20260922 ZJH **2.0 不够，改 3.0**（用户 09-22：「拖动节点还有浅浅的残影」）。
    // 算一遍就清楚：选中/成环外框画在 rcCard.adjusted(-1,-1,1,1) 上、笔宽 2.0，
    // 描边外缘正好落在 **-2.0** —— 与原来的余量**严丝合缝、一点不剩**；
    // 而画布开着抗锯齿（FlowCanvas 构造里 setRenderHint(Antialiasing)），
    // 描边还会再往外糊约半个像素，那半个像素就落在 boundingRect 之外。
    // QGraphicsScene 只按 boundingRect 判脏，于是节点移走后那圈**淡淡的抗锯齿边**不会被擦掉——
    // 用户看到的「浅浅的残影」就是它，颜色淡正是因为漏掉的只有抗锯齿的过渡像素。
    // 3.0 给足 1px 富余（外缘 -2.0 + 抗锯齿 ~0.5 + 余量）
    return QRectF(-3.0, -3.0, kNodeW + 6.0, kHeadH + kBodyH + 6.0);
}

// 20261031 ZJH 卡片本体的圆角矩形路径
QPainterPath NodeItem::cardShape() {
    // 20260914 ZJH M0-T5：卡片本体的圆角矩形路径。paint() 填卡片底、裁标题条圆角用它，shape() 也用它——
    // 一处几何两处消费，不会哪天改了一边忘了另一边
    const QRectF rcCard(0.0, 0.0, static_cast<double>(kNodeW), static_cast<double>(kHeadH + kBodyH));
    QPainterPath path;  // 20261031 ZJH 空路径
    path.addRoundedRect(rcCard, kRadius, kRadius);  // 20261031 ZJH 加入整张卡片大小的圆角矩形
    return path;        // 20261031 ZJH 返回卡片路径
}

// 20261031 ZJH 命中区域：与画出来的卡片同一块圆角矩形
QPainterPath NodeItem::shape() const {
    // 20260914 ZJH M0-T5：命中区与画出来的卡片是同一块几何。两个 PortItem 是独立的子图元、各有各的 shape，
    // 且本类没有设 ItemClipsChildrenToShape，所以收窄父项的命中区不会动到端口那两个圆点的可点范围
    // （它们横向本来就探出卡片边缘半个直径，正是靠自己的 shape 被点中的）
    return cardShape();
}

// 20261031 ZJH 画卡片：底、标题条、勾选框、运行键、两行文字、边框、角标、停用蒙版
void NodeItem::paint(QPainter* pPainter, const QStyleOptionGraphicsItem*, QWidget*) {
    const ThemeTokens& t = Theme::instance().tokens();   // 每次现取，主题切换后无需失效任何缓存
    pPainter->setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，圆角与三角才平滑

    const QRectF rcCard(0.0, 0.0, static_cast<double>(kNodeW), static_cast<double>(kHeadH + kBodyH));  // 20261031 ZJH 卡片本体矩形，不含外围余量
    const QPainterPath pathCard = cardShape();   // 20260914 ZJH M0-T5：与 shape() 共用同一块几何，不各画各的
    pPainter->fillPath(pathCard, t.colorPanel);   // 卡片底：与右侧属性面板同一个面板色，视觉上是"同一层材质"

    // 20260907 ZJH 标题条要"上圆角、下直角"：直接 fillRect 会把左右上角的圆角填成方角，所以先把整张卡片的
    // 圆角路径设成裁剪区，再填一个矩形——超出圆角的部分被裁掉，得到的正是想要的上圆下方形状
    pPainter->save();
    pPainter->setClipPath(pathCard);  // 20261031 ZJH 裁到卡片圆角里
    const QColor colorHead = ToolCatalog::categoryColor(ToolCatalog::info(m_strType).category, t);  // 20261031 ZJH 标题条按算子类别取色
    pPainter->fillRect(QRectF(0.0, 0.0, static_cast<double>(kNodeW), static_cast<double>(kHeadH)), colorHead);  // 20261031 ZJH 填标题条矩形，上面两角被裁成圆角
    pPainter->restore();              // 20261031 ZJH 撤掉裁剪

    // 20261004 ZJH 用户 10-04「主题是白色的时候画布也要变成白色」：画布变成浅灰之后，白卡片与画布只差一点点亮度，
    // 平时（没选中、没出错）也描一圈画布线色。深色主题下它与卡片底几乎同色，视觉基本不变；选中 / 出错的粗框照旧画在它上面
    pPainter->save();
    pPainter->setBrush(Qt::NoBrush);  // 20261031 ZJH 只描边不填充
    pPainter->setPen(QPen(t.colorCanvasLine, 1.0));  // 20261031 ZJH 画布线色细描边
    pPainter->drawPath(pathCard);                    // 20261031 ZJH 沿卡片圆角描一圈
    pPainter->restore();              // 20261031 ZJH 恢复画笔与画刷

    // 20260907 ZJH 标题文字：彩底之上一律 colorOnAccent（U1-b Task 2 新增的令牌），不写 Qt::white 字面量，
    // 也不用 colorText——后者是按"中性面板底"设计的，压在饱和类别色上对比度不够。
    // 修复轮 1（M9）：字体与省略结果都来自 rebuildTextCache() 的成员缓存，paint 里一次排版都不做
    // 20260928 ZJH ⑤b P3e：区内节点卡片左缘一条 4px 色带（跟着源逐个跑）——强调色；区有体检错误时改琥珀（本轮不展开）。
    // 裁到卡片圆角里画，与标题条同一手法；正文从 kTextMargin 起，色带压不到字
    if (m_instRole == InstanceRole::Member) {
        pPainter->save();  // 20261031 ZJH 保存画笔状态，下面要裁剪
        pPainter->setClipPath(pathCard);  // 20261031 ZJH 裁到卡片圆角里
        // 20261031 ZJH 左缘 4 像素色带：区有效用强调色，有错用警示色
        pPainter->fillRect(QRectF(0.0, static_cast<double>(kHeadH), 4.0, static_cast<double>(kBodyH)), m_bInstValid ? t.colorAccent : t.colorWarnText);
        pPainter->restore();              // 20261031 ZJH 撤掉裁剪
    }

    pPainter->setFont(m_fontTitle);       // 20261031 ZJH 标题用加粗字体
    pPainter->setPen(t.colorOnAccent);    // 20261031 ZJH 彩底上的前景色
    // 20260909 ZJH U1-d Task 3：标题矩形右侧让出 ▶ 热区的一格（宽度与 rebuildTextCache 里的 dTitleW 同源），
    // 省略后的文字不会伸到三角形底下
    // 20260918 ZJH 用户 09-18 节点勾选：文字起点从勾选框右侧开始（原来是 kTextMargin）
    const QRectF rcHeadText(kHeadH + 2.0, 0.0, kNodeW - kTextMargin - 2.0 * kHeadH, static_cast<double>(kHeadH));
    pPainter->drawText(rcHeadText, Qt::AlignVCenter | Qt::AlignLeft, m_strTitleShown);  // 20261031 ZJH 画省略好的节点名

    // 20260918 ZJH 用户 09-18 节点勾选：标题条最左侧的勾选框。启用画一个 ✓，停用只剩空框——
    // 用"有没有勾"表达状态，而不是靠颜色（彩色标题条上的颜色差别在浅色主题里几乎看不出来）
    {
        const QRectF rcBox = enableBoxRect().adjusted(6.0, 6.0, -6.0, -6.0);  // 20261031 ZJH 勾选框比热区四边各缩 6 像素
        pPainter->setBrush(Qt::NoBrush);  // 20261031 ZJH 空框只描边
        pPainter->setPen(QPen(t.colorOnAccent, 1.4));                 // 20261031 ZJH 框线用彩底前景色
        pPainter->drawRoundedRect(rcBox, t.nRadiusSm, t.nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 2）
        // 20261031 ZJH 启用时在框里画勾
        if (m_bEnabled) {
            // 对勾：三点折线（左中 → 底中 → 右上），落在框内并留出一点余白
            QPainterPath pathTick;
            pathTick.moveTo(rcBox.left() + rcBox.width() * 0.22, rcBox.top() + rcBox.height() * 0.52);  // 20261031 ZJH 起点：左侧中部
            pathTick.lineTo(rcBox.left() + rcBox.width() * 0.44, rcBox.top() + rcBox.height() * 0.76);  // 20261031 ZJH 折点：底部偏左
            pathTick.lineTo(rcBox.left() + rcBox.width() * 0.80, rcBox.top() + rcBox.height() * 0.26);  // 20261031 ZJH 终点：右上
            pPainter->setPen(QPen(t.colorOnAccent, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));   // 20261031 ZJH 勾用粗一点的圆头线
            pPainter->drawPath(pathTick);  // 20261031 ZJH 画勾
        }
    }

    // 20260909 ZJH U1-d Task 3：标题条右侧的 ▶「运行到此」。用 colorOnAccent 而不是字面量 Qt::white——
    // 它底下是饱和的类别色（标题条），"压在强调色上的前景色"正是这个令牌的语义，浅色主题下白色三角会糊掉。
    // 内缩 5 px 留出可视留白：热区（kHeadH×kHeadH=24×24）本身要够大好点，画出来的图形不必占满它
    const QRectF rcRunGlyph = runButtonRect().adjusted(5.0, 5.0, -5.0, -5.0);
    QPolygonF polyRun;  // 20261031 ZJH 运行键的三角形
    polyRun << QPointF(rcRunGlyph.left(), rcRunGlyph.top())                 // 左上
            << QPointF(rcRunGlyph.right(), rcRunGlyph.center().y())         // 右中（三角尖，指向"往后跑"的方向）
            << QPointF(rcRunGlyph.left(), rcRunGlyph.bottom());             // 左下
    pPainter->setPen(Qt::NoPen);       // 20261031 ZJH 三角不描边
    pPainter->setBrush(t.colorOnAccent);  // 20261031 ZJH 填彩底前景色
    pPainter->drawPolygon(polyRun);    // 20261031 ZJH 画三角
    pPainter->setBrush(Qt::NoBrush);   // 20260909 ZJH 复位画刷：下面状态边框那一段假设 brush 是空的（只描边不填充）

    // 20260907 ZJH 体内两行都用 colorTextDim：它们是从属信息（状态词 + 耗时），压过标题会喧宾夺主
    pPainter->setFont(m_fontBody);
    pPainter->setPen(t.colorTextDim);              // 20261031 ZJH 缺省用次要色
    const double dLineH = 19.0;                    // 两行各 19px，加上下留白正好铺满 kBodyH=44
    const double dBodyTop = static_cast<double>(kHeadH) + 3.0;  // 20261031 ZJH 正文从标题条下沿往下 3 像素起
    const QRectF rcLine1(kTextMargin, dBodyTop, kNodeW - 2.0 * kTextMargin, dLineH);  // 20261031 ZJH 第一行矩形，左右各留文字边距
    const QRectF rcLine2(kTextMargin, dBodyTop + dLineH, kNodeW - 2.0 * kTextMargin, dLineH);  // 20261031 ZJH 第二行矩形，紧接第一行
    // 20260925 ZJH A5c：要人管的两档（NG / 没量出来）状态词用红字，其余照旧次要色——
    // 这一行是卡片上唯一说清"出了什么事"的地方，灰字写「配置错」太容易被扫过去
    // 20260925 ZJH P1 复查 R5：停用的卡片不画红字。setEnabled(false) 与 setBrief 都已把状态压成 Skipped，
    // 这里再兜一道：将来谁加了第三条改 m_state 的路，停用蒙版底下也不会冒出一行红字
    if (m_bEnabled && (m_state == NodeState::Ng || m_state == NodeState::Failed)) pPainter->setPen(t.colorNgText);
    pPainter->drawText(rcLine1, Qt::AlignVCenter | Qt::AlignLeft, m_strLine1Shown);  // 20261031 ZJH 画第一行状态词
    // 20260928 ZJH ⑤b P3e：源卡片第一行右侧「逐个 ×6」（强调色；区有体检错误时琥珀）
    if (m_instRole == InstanceRole::Source) {
        pPainter->setPen(m_bInstValid ? t.colorAccent : t.colorWarnText);            // 20261031 ZJH 徽标色：区有效强调色，有错警示色
        pPainter->drawText(rcLine1, Qt::AlignVCenter | Qt::AlignRight, instanceSourceBadge(m_nFound));  // 20261031 ZJH 第一行右对齐画「逐个」徽标
    }
    pPainter->setPen(t.colorTextDim);   // 20261031 ZJH 第二行恢复次要色
    if (!m_strLine2Shown.isEmpty()) {   // 未跑时第二行是空串，不必白跑一趟 drawText
        pPainter->drawText(rcLine2, Qt::AlignVCenter | Qt::AlignLeft, m_strLine2Shown);  // 20261031 ZJH 画第二行
    }

    // 20260907 ZJH 状态边框 1.5px：内缩半个笔宽（0.75）画，让描边完全落在卡片矩形之内，
    // 否则相邻卡片贴很近时两条边框会互相压住对方半个像素
    pPainter->setBrush(Qt::NoBrush);
    QPen penBorder(borderColorFor(m_state, t), 1.5);  // 20261031 ZJH 状态边框的笔，颜色按档位取
    // 20260925 ZJH A5c：「没量出来」用虚线，与「量出来超差」的实线分开。颜色都是红——都要人管——
    // 但文字才是主要载体（第一行写出具体类别），虚线只是辅助：色弱的人也能分得清
    if (m_state == NodeState::Failed) penBorder.setStyle(Qt::DashLine);
    pPainter->setPen(penBorder);  // 20261031 ZJH 用上面配好的笔
    pPainter->drawRoundedRect(rcCard.adjusted(0.75, 0.75, -0.75, -0.75), kRadius, kRadius);  // 20261031 ZJH 内缩半个笔宽画状态边框

    // 20260907 ZJH 选中外框：画在卡片外一圈（-1），与状态边框错开，两者可以同时看见——
    // 用户需要同时知道"这个节点选中了"和"它上一轮是 OK 还是 NG"，不能互相覆盖
    if (isSelected()) {
        pPainter->setPen(QPen(t.colorSelected, 2.0));  // 20261031 ZJH 选中色 2 像素
        pPainter->drawRoundedRect(rcCard.adjusted(-1.0, -1.0, 1.0, 1.0), kRadius + 1.0, kRadius + 1.0);  // 20261031 ZJH 画在卡片外一圈
    }
    // 20260907 ZJH 成环高亮画在最后，位置与选中外框重合：连线被拒是需要立刻看见的错误反馈，
    // 优先级高于"哪个节点当前选中"这种常驻状态，所以让红框覆盖琥珀选中框
    if (m_bCycleHighlight) {
        pPainter->setPen(QPen(t.colorNgText, 2.0));  // 20261031 ZJH 红色 2 像素
        pPainter->drawRoundedRect(rcCard.adjusted(-1.0, -1.0, 1.0, 1.0), kRadius + 1.0, kRadius + 1.0);  // 20261031 ZJH 与选中框同一位置
    }

    // 20260918 ZJH 用户 09-18 节点勾选：停用态整张卡片压一层半透明的面板色。画在**最后**、盖住标题条与
    // 状态边框——那正是要传达的意思："这一格眼下不参与"。不改成灰度重画各个元素：一层蒙版只有三行代码，
    // 且换主题时自动跟着走（面板色本身是令牌）；透明度 0.55 是试出来的——再淡看不出停用，再浓连节点名都读不出来
    // 20260925 ZJH A3c：「本配方尚未设定」角标——卡片右上角（标题条下沿）一个琥珀色小三角。
    // 画在停用蒙版**之前**：停用的节点被压暗时角标也跟着淡下去，主次不乱
    // 20260927 ZJH ②：引用体检角标——卡片**右下角**一个小三角（右上角是「尚未设定」，正文两行左对齐、右下角空着）。
    // 有错误红色（应用前会被问），只有提醒琥珀色。同样画在停用蒙版之前，停用节点的角标跟着淡下去（它的问题本来就只算提醒）
    if (!m_lstRefErrors.isEmpty() || !m_lstRefWarnings.isEmpty()) {
        const double dS = 10.0;  // 20261031 ZJH 角标三角边长
        const QPointF ptBottomRight(rcCard.right() - 1.0, rcCard.bottom() - 1.0);  // 20261031 ZJH 右下角顶点
        QPolygonF tri;           // 20261031 ZJH 角标三角
        tri << ptBottomRight << QPointF(ptBottomRight.x() - dS, ptBottomRight.y()) << QPointF(ptBottomRight.x(), ptBottomRight.y() - dS);  // 20261031 ZJH 直角在右下的三角
        pPainter->setPen(Qt::NoPen);  // 20261031 ZJH 角标不描边
        pPainter->setBrush(m_lstRefErrors.isEmpty() ? t.colorWarnText : t.colorNgText);  // 20261031 ZJH 有错误用红，只有提醒用警示色
        pPainter->drawPolygon(tri);   // 20261031 ZJH 画角标
        pPainter->setBrush(Qt::NoBrush);  // 20261031 ZJH 复位画刷
    }
    // 20261031 ZJH 本配方从没设定过：右上角画警示色小三角
    if (m_bRecipeUnset) {
        const double dS = 10.0;   // 三角边长；再大会压到体内第一行的状态字
        const QPointF ptTopRight(rcCard.right() - 1.0, static_cast<double>(kHeadH));  // 20261031 ZJH 标题条下沿右端，作为三角的直角顶点
        QPolygonF tri;            // 20261031 ZJH 角标三角
        tri << ptTopRight << QPointF(ptTopRight.x() - dS, ptTopRight.y()) << QPointF(ptTopRight.x(), ptTopRight.y() + dS);  // 20261031 ZJH 直角在右上、向下展开的三角
        pPainter->setPen(Qt::NoPen);  // 20261031 ZJH 不描边
        pPainter->setBrush(t.colorWarnText);  // 20261031 ZJH 警示色填充
        pPainter->drawPolygon(tri);           // 20261031 ZJH 画角标
        pPainter->setBrush(Qt::NoBrush);      // 20261031 ZJH 复位画刷
    }
    // 20261031 ZJH 停用：整张卡片盖一层半透明面板色
    if (!m_bEnabled) {
        pPainter->setPen(Qt::NoPen);  // 20261031 ZJH 蒙版不描边
        QColor colorVeil = t.colorPanel;  // 20261031 ZJH 取面板色作蒙版底色
        colorVeil.setAlphaF(0.55f);   // 20260918 ZJH QColor::setAlphaF 收 float，写 double 字面量是一次隐式截断（/W4 会报 C4305）
        pPainter->setBrush(colorVeil);    // 20261031 ZJH 用半透明色填
        pPainter->drawPath(pathCard);     // 20261031 ZJH 盖满整张卡片
        pPainter->setBrush(Qt::NoBrush);  // 20261031 ZJH 复位画刷
    }
}

// 20261031 ZJH 位置变完后发 moved，宿主同步模型与连线
QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant& value) {
    // 20260907 ZJH 只关心"位置已经变完"这一种通知：用 HasChanged 而不是 ItemPositionChange（正在变），
    // 后者要求返回修正后的位置、语义是"拦截并改写"，这里不需要吸附/限位，只想在事后同步模型与连线。
    // 拖动过程中这个分支每像素都会进一次，所以里面只发信号、不做任何重活（脏检查留到鼠标释放）
    if (change == ItemPositionHasChanged) {
        emit moved(m_strName, pos());                    // 20261031 ZJH 带上节点名与新位置
    }
    return QGraphicsObject::itemChange(change, value);   // 其余通知一律交回基类，不改写任何返回值
}

// 20261031 ZJH 鼠标按下：运行键与勾选框自己处理，其余交给基类
void NodeItem::mousePressEvent(QGraphicsSceneMouseEvent* pEvent) {
    // 20260909 ZJH U1-d Task 3：标题条右侧 ▶ 的命中。三点讲究：
    // ① 只认左键——右键要留给画布的上下文菜单（那里也有一项「运行到此」），中键是平移手势；
    // ② accept 之后**立刻 return**，不调基类——基类那一版会 setSelected(true) 并进入拖动态，于是点一次 ▶
    //    就顺带把选中挪过来（属性面板、预览过滤跟着变），而设计明确要求"点击不改变选中"；
    // ③ 不在这里做任何"能不能跑"的判断（忙态、草稿是否合法）——图元只喊"有人点了这里"，判断在 FlowEditController
    if (pEvent->button() == Qt::LeftButton && runButtonRect().contains(pEvent->pos())) {
        emit runRequested();  // 20261031 ZJH 请宿主运行到此
        pEvent->accept();     // 20261031 ZJH 吃掉事件
        return;               // 20261031 ZJH 不调基类，选中保持不变
    }
    // 20260918 ZJH 用户 09-18 节点勾选：左侧勾选框，三点讲究与 ▶ 完全一致（只认左键、accept 后立刻 return
    // 不改选中、判断留给宿主）。带的是**取反后的值**而不是"请切换"——宿主收到的是一个明确的目标状态，
    // 撤销命令里记的也是它，不必再回头问图元当前是什么
    if (pEvent->button() == Qt::LeftButton && enableBoxRect().contains(pEvent->pos())) {
        emit enableToggleRequested(!m_bEnabled);  // 20261031 ZJH 带要切换到的值
        pEvent->accept();                       // 20261031 ZJH 吃掉事件
        return;  // 20261031 ZJH 不调基类，选中保持不变
    }
    QGraphicsObject::mousePressEvent(pEvent);   // 其余位置维持原行为：选中 + 可拖动
}

// 20261031 ZJH 鼠标松开：按下点在运行键或勾选框上就吃掉，不改选中
void NodeItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* pEvent) {
    // 20260909 ZJH 修复轮 1（I1）：与 mousePressEvent 成对。判据用 **buttonDownPos**（这一次按下时的图元局部
    // 坐标）而不是 pEvent->pos()（松开时的位置）——用户可能在热区里按下、手抖着挪出几像素再松开，用松开点
    // 判会漏判成"不是点 ▶"，于是落进基类那一支把选中挪过来，正是本条要修的现象。按下点在热区内就吃掉这次
    // release：不调基类 = 不做那次推迟到 release 的 clearSelection + setSelected，选中原封不动
    if (pEvent->button() == Qt::LeftButton &&
        (runButtonRect().contains(pEvent->buttonDownPos(Qt::LeftButton)) ||
         enableBoxRect().contains(pEvent->buttonDownPos(Qt::LeftButton)))) {   // 20260918 ZJH 勾选框与 ▶ 同款成对处理
        pEvent->accept();  // 20261031 ZJH 吃掉这次松开
        return;            // 20261031 ZJH 不调基类，选中保持原样
    }
    QGraphicsObject::mouseReleaseEvent(pEvent);   // 其余位置维持原行为：推迟选中 + 结束拖动
}

// 20261031 ZJH 鼠标在卡片上移动：进出运行键与勾选框时换光标
void NodeItem::hoverMoveEvent(QGraphicsSceneHoverEvent* pEvent) {
    // 20260909 ZJH U1-d Task 3：进出热区换光标。用 hoverMove 而不是 hoverEnter——热区只是卡片的一小块，
    // 鼠标从卡片别处滑进这一块时不会再有 enter 事件，只有 move 能持续跟踪位置。setCursor 只在值真的要变时
    // 才调（Qt 内部会因此改整个图元的光标属性并触发一次视图更新），避免鼠标在卡片上移动时每像素都设一遍
    // 20260918 ZJH 用户 09-18 节点勾选：勾选框与 ▶ 都是可点的小块，光标一视同仁
    const bool bInRun = runButtonRect().contains(pEvent->pos()) || enableBoxRect().contains(pEvent->pos());
    // 20261031 ZJH 进了可点的小块且光标还不是手型
    if (bInRun && cursor().shape() != Qt::PointingHandCursor) {
        setCursor(Qt::PointingHandCursor);  // 20261031 ZJH 换成手型
    } else if (!bInRun && hasCursor()) {    // 20261031 ZJH 离开可点小块且之前改过光标
        unsetCursor();   // 回到卡片其余部分：交还给视图的缺省光标（拖动手势那套）
    }
    QGraphicsObject::hoverMoveEvent(pEvent);  // 20261031 ZJH 交回基类
}

// 20261031 ZJH 鼠标离开卡片：复位光标
void NodeItem::hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) {
    // 20260909 ZJH U1-d Task 3：从热区直接滑出卡片外时 hoverMoveEvent 收不到"已经出去了"那一下，
    // 手型光标会留在屏幕上。离开卡片一律复位，与上面的 unsetCursor 是同一件事的两条出口
    if (hasCursor()) unsetCursor();
    QGraphicsObject::hoverLeaveEvent(pEvent);  // 20261031 ZJH 交回基类
}

// 20261031 ZJH 双击：运行键补跑、勾选框不响应、标题条改名、卡片体打开设置
void NodeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* pEvent) {
    // 20260909 ZJH U1-d Task 3：▶ 热区也在标题条内，但双击它绝不能弹改名框——用户想的是"再跑一次"。
    // Qt 的次序是「press → release → doubleClick」，第一下 press 已经发过一次 runRequested，这一下补第二次，
    // 与普通按钮被双击时发两次 clicked() 的行为对齐（第二次通常会被 FlowEditController 的忙态挡掉，这没关系）
    if (pEvent->button() == Qt::LeftButton && runButtonRect().contains(pEvent->pos())) {
        emit runRequested();  // 20261031 ZJH 补发第二次运行请求
        pEvent->accept();     // 20261031 ZJH 吃掉事件
        return;               // 20261031 ZJH 不再往下判
    }
    // 20260918 ZJH 用户 09-18 节点勾选：勾选框也在标题条内，双击它不能弹改名框。**第二下不再切换**——
    // 双击一个勾选框，用户的本意是"点了一下"（勾上又勾掉等于什么都没做，却在撤销栈里压了两条命令）
    if (pEvent->button() == Qt::LeftButton && enableBoxRect().contains(pEvent->pos())) {
        pEvent->accept();  // 20261031 ZJH 吃掉事件，不切换也不改名
        return;            // 20261031 ZJH 不再往下判
    }
    // 20260907 ZJH 只有双击"标题条"才当改名请求：卡片体是显示运行结果的区域，将来可能要接别的双击语义
    // （例如双击体内跳到该节点的属性），现在就把触发区限死在标题条，避免以后语义打架
    if (pEvent->pos().y() < static_cast<double>(kHeadH)) {
        emit renameRequested(m_strName);  // 20261031 ZJH 请宿主弹改名框
        pEvent->accept();                 // 20261031 ZJH 吃掉事件
        return;  // 20261031 ZJH 不再往下判
    }
    // 20260919 ZJH 用户 09-19：**双击卡片体 = 打开这个节点的设置窗口**。这正是上面那条注释 09-07 预留的语义。
    // 起因是用户拖进一个形状匹配、看到"未训练：没有模型文件也没有参考图"，却在编辑器里找不到从哪做模板——
    // 从画布过去此前只有"选中 → 在属性表里认出某个按钮 → 点它"一条路
    emit setupRequested(m_strName);
    pEvent->accept();  // 20261031 ZJH 吃掉事件
}

}
