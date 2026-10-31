#include "RailBar.h"
#include "DotIcon.h"   // 20260907 ZJH U1-b Task 4：dotIcon() 抽到共用头，供 ToolBox 一并使用，本文件删掉原本地定义
#include "FlowListRows.h"   // 20260927 ZJH ④：跳过与条件节点的措辞与画布、清单共用一份映射
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-i：标题条图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-i：区块标题条
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距取刻度令牌
#include <QBrush>
#include <QColor>
#include <QLabel>
#include <QListWidget>
#include <QSignalBlocker>
#include <QSize>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {
namespace {

// 20260904 ZJH 按 Qt::UserRole 存的原始名字（工位名或节点名）找回列表项：显示文本会被 setStationState/setNodes
// 加上圆点前缀、通过数/耗时等装饰，没法拿显示文本反查，必须另存一份不加工的原始名字。两个列表（工位/节点）
// 结构完全一样，共用这一个查找函数，不重复写两遍
QListWidgetItem* findItemByName(QListWidget* pList, const QString& strName) {
    for (int i = 0; i < pList->count(); ++i) {         // 工位/节点数量都很小（几个到几十个），线性查足够快，不用建索引
        QListWidgetItem* pItem = pList->item(i);        // 取第 i 行的列表项
        if (pItem->data(Qt::UserRole).toString() == strName) return pItem;   // 原始名字对上了：就是这一项
    }
    return nullptr;   // 没找到：调用方各自决定怎么处理（不存在 vs 清空选中）
}

// 20260904 ZJH 灰「未跑」这一份文字+颜色的唯一产出点（Task 6 Ruling 11）：setNodes 的"这一轮缺席"回扫分支与
// setNodeNames 的显式播种都调用它，不允许两处各自维护一份格式字符串——那样以后调文案或配色，改了一处忘了
// 另一处，两条本该看起来完全一样的路径就会悄悄长出差异，操作员会误以为"未跑"和"播种占位"是两种不同的状态
void paintUnrun(QListWidgetItem* pItem, const QString& strName, qreal dpr) {
    // 20260907 ZJH T5（A）：文本去掉「● 」前缀，圆点改由 setIcon(dotIcon(...)) 承担——见 DotIcon.h 的 dotIcon() 注释
    const QString strText = QCoreApplication::translate("quartz::ui::RailBar", "%1  未跑").arg(strName);
    // 20260907 ZJH U1-a Task 4 主题接线：灰改令牌 colorTextDim（原写死 QColor(160,160,160)），深浅两套主题
    // 各自取值不同，现读 Theme::instance().tokens() 而不是缓存一份——本函数调用频率不高（每次数据变化才调
    // 一次），没必要为省这一次查表再加个参数
    // 20260907 ZJH 终审修复波轮 2（简报项 6）：新增 dpr 形参，原样转给 dotIcon()——调用方（setNodes/
    // setNodeNames/repaintTheme）各自用自己的 devicePixelRatioF() 传进来，本函数不缓存、不重算
    pItem->setIcon(dotIcon(Theme::instance().tokens().colorTextDim, dpr));
    pItem->setText(strText);  // 20261031 ZJH 显示「名字  未跑」
    pItem->setForeground(Theme::instance().tokens().colorTextDim);  // 20261031 ZJH 文字也用次要灰
    pItem->setToolTip(strText);  // 20261031 ZJH 悬停给完整文字
}

// 20260905 ZJH S2-b Task 4：正常态（非告警）文字/背景的唯一产出点——setStationState 的非告警分支与
// setStationAlarm 解除告警时的复原分支都调用它，不允许两处各自拼一份"● 名字  pass/runs"格式字符串
// （理由同 paintUnrun：以后调文案/配色，两处不会因为各写各的而悄悄长出差异）
void paintNormal(QListWidgetItem* pItem, const QString& strStation, const StationCounters& counters, const QColor& colorFg, qreal dpr) {
    pItem->setBackground(QBrush());   // 清掉告警态 paintAlarm 可能留下的红底，恢复默认背景
    // 20260907 ZJH T5（A）：文本去掉「● 」前缀，圆点改由 setIcon 承担；文字色仍按原逻辑 setForeground(colorFg)
    // 不动——非选中行两处同色是原有效果，选中行文字被 HighlightedText 接管时，圆点仍走自己的状态色（只带约
    // 30% 主色淡化，QIcon::Selected，见 DotIcon.h 的 dotIcon() 注释），不再像修复前那样被整体替换成文字色
    // 20260907 ZJH 终审修复波轮 2（简报项 6）：新增 dpr 形参，原样转给 dotIcon()，理由同 paintUnrun()
    const QString strText = QStringLiteral("%1  %2/%3").arg(strStation).arg(counters.nPass).arg(counters.nRuns);
    pItem->setIcon(dotIcon(colorFg, dpr));  // 20261031 ZJH 圆点用状态色
    pItem->setText(strText);                // 20261031 ZJH 显示「名字  通过数/运行数」
    pItem->setForeground(colorFg);          // 20261031 ZJH 文字用同一状态色
    pItem->setToolTip(strText);             // 20261031 ZJH 悬停给完整文字，名字可能被窄栏截断
}

// 20260905 ZJH 告警态红底白字「!」的唯一产出点：setStationState（告警期间又收到一条新计数，不能被正常颜色
// 盖掉）与 setStationAlarm（告警刚产生的那一刻）都调用它
void paintAlarm(QListWidgetItem* pItem, const QString& strStation, const QString& strText, qreal dpr) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的令牌
    // 20260907 ZJH 终审修复波轮 2（简报项 4）：告警圆点原引 colorNg（红），但下面 setBackground 用的同样是
    // colorNg 红底——红底红点没有对比度，圆点实际不可见，等于告警行的状态点视觉上消失了。改用 colorOnAccent
    // （彩底之上的通用文字色，两套主题都是白），与下面 setForeground 用的是同一个令牌，红底上清晰可见
    // 20260907 ZJH 同上（简报项 6）：新增 dpr 形参，原样转给 dotIcon()，理由同 paintUnrun()
    pItem->setIcon(dotIcon(t.colorOnAccent, dpr));
    pItem->setText(QStringLiteral("%1  !").arg(strStation));  // 20261031 ZJH 显示「名字  !」
    // 20260907 ZJH U1-b Task 2：红底之上要保证两套主题都读得清，原来这里是刻意写死的白字面量，
    // 现在改引 colorOnAccent——同 Theme.cpp 里 QTabBar::tab:selected 那处收拢的是同一个令牌，
    // 两套主题取值都还是 #FFFFFF，视觉不变
    pItem->setForeground(t.colorOnAccent);
    pItem->setBackground(t.colorNg);   // 红改令牌：原写死 QColor(200,0,0)
    pItem->setToolTip(strText);   // 20260905 ZJH tooltip 给出告警原因原文（"相机 X 离线（重连中，第 N 次）"这类），不是重复"!"
}

// 20260907 ZJH U1-a Task 4：工位圆点颜色的唯一产出点，供 setStationState/setStationAlarm 首次判定与
// repaintTheme() 换皮肤共用。bJustFlagged = 本轮比上一轮快照新增了超时或中止计数（琥珀，转瞬即逝的提示）；
// repaintTheme() 没有"上一轮"可比，固定传 false——退化成灰/绿/红三档，理由见 RailBar.h 里 m_vecLastNodes
// 旁边那段注释
QColor stationColor(quint64 nRuns, bool bJustFlagged, bool bLastOk) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的令牌
    if (nRuns == 0) return t.colorTextDim;      // 灰：这个工位还一条记录都没有
    if (bJustFlagged) return t.colorWarnText;   // 琥珀：本次快照比上一次多出了超时或中止计数（20261022 ZJH 界面 P1-e：原借选中色，选中改蓝后改用警示色）
    return bLastOk ? t.colorOkText : t.colorNgText;     // 绿：最近一条通过；红：不通过但不是刚发生的超时/中止
}

// 20260907 ZJH 节点圆点颜色的唯一产出点，供 setNodes 的主循环与 repaintTheme() 换皮肤共用——两处都要
// 「不能只看 status，跑通了但判 NG 的 status 也是 Ok，只有 bOk 能区分」（终审 I3）这条既有规则
QColor nodeColor(const vision::NodeBrief& node) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的令牌
    // 20260918 ZJH 用户 09-18 节点勾选：停用的节点给中性次要色，与"未跑"同一族——它确实没跑，
    // 给绿会让操作员以为这一项验过了，给红更糟（一个自己勾掉的节点凭什么报警）
    // 20260927 ZJH ④ J1 / J3：跳过的节点被引擎判了不合格（停用的判定、一个判定都没参与）就给红——它就是本件 NG 的原因
    // 20260928 ZJH ④-r：判据与画布 / 清单共用 skippedButNg（「沿用上次」的残留 ok 不染红）
    if (node.status == abi::ToolStatus::Skipped) return vision::skippedButNg(node.status, node.bOk, node.skipReason) ? t.colorNgText : t.colorTextDim;
    // 20260927 ZJH ④：条件节点放行 / 不放行给中性色（不写 ok、bOk 恒真，按下面的规则会给绿点，关着的「是反面」被读成「是反面」）；落空才红
    if (node.nGate != 0 && node.status == abi::ToolStatus::Ok) return node.bOk ? t.colorTextDim : t.colorNgText;
    if (node.status != abi::ToolStatus::Ok) {  // 20261031 ZJH 运行状态不是 Ok：失败、超时、中止等
        // 20260904 ZJH status 非 Ok：Timeout 单独给琥珀，其余失败状态（NotFound/BadInput/ConfigError/Failed/Aborted）统一给红
        return (node.status == abi::ToolStatus::Timeout) ? t.colorWarnText : t.colorNgText;   // 20261022 ZJH 界面 P1-e：超时用警示色（选中已改蓝）
    }
    return node.bOk ? t.colorOkText : t.colorNgText;   // status 是 Ok：再看 bOk 才能分清"合格"还是"跑通了但 NG"
}

// 20260904 ZJH 终审 C3(b)：把列表的当前行原地退回到 strName 那一行。整段包 QSignalBlocker——退回本身是
// 程序化操作，不能再触发一遍 currentRowChanged（否则就是无穷递归）。找不到这个名字（空串，或该行已不在
// 表里）时 setCurrentItem(nullptr) 清空选中，不去猜一个别的行：宁可没有选中，也不要选中一个错的
void restoreCurrentRow(QListWidget* pList, const QString& strName) {
    const QSignalBlocker blocker(pList);  // 20261031 ZJH 退回期间挡住 currentRowChanged，免得递归
    pList->setCurrentItem(findItemByName(pList, strName));  // 20261031 ZJH 按名字找回那一行并设为当前，找不到就清空
}

}   // namespace

// 20261031 ZJH 节点栏一行的文字：跳过的写原因词，条件节点写结论，其余写耗时
QString railNodeText(const vision::NodeBrief& node) {
    // 20260925 ZJH A5b：**跳过的节点没有耗时可言**。原先一律「名字  %.1f ms」，停用节点就显示「上边  0.0 ms」——
    // 与"跑了、只是很快"长得一模一样，生产态里看不出这个节点其实**没在检查**。
    // 两种跳过要分开写：停用是用户的处置（下一轮也不跑）；「本轮只跑别的」是单节点运行留下的（下一轮照跑）。
    // 判据用引擎写进来的原因串：FlowEngine.cpp 给停用写的是「已停用（未运行）」，只有这一种以「已停用」开头
    if (node.status == abi::ToolStatus::Skipped) {
        // 20260927 ZJH ④：判据改用引擎写的跳过原因。原先认错误串前缀「已停用」，而 J1 起停用的判定原因串换成了
        //「判定已停用——…」，前缀判断就会把它写成「未运行」；第三种跳过（条件不放行）出来以后更是张冠李戴
        // 20260927 ZJH ④：三种跳过固定三个词（已停用 / 沿用上次 / 不适用），与画布、清单**同一份映射**（FlowListRows::nodeStatusText）；
        // 没带原因的老简报照旧写「未运行」
        const QString strWord = node.skipReason == vision::SkipReason::None
                                    ? QCoreApplication::translate("quartz::ui::RailBar", "未运行")
                                    : nodeStatusText(node.status, node.bOk, true, node.skipReason);
        return QStringLiteral("%1  %2").arg(node.strNode, strWord);  // 20261031 ZJH 「名字  原因词」
    }
    // 20260927 ZJH ④：条件节点写结论不写耗时（「是反面  不放行 · 正面」），落空写「落空」——同一份映射（gateStatusText）
    if (node.nGate != 0 && node.status == abi::ToolStatus::Ok) {
        return QStringLiteral("%1  %2").arg(node.strNode, gateStatusText(node.nGate, node.bOk, node.strGateValue));  // 20261031 ZJH 「名字  结论」
    }
    return QStringLiteral("%1  %2 ms").arg(node.strNode).arg(node.nUs / 1000.0, 0, 'f', 1);  // 20261031 ZJH 其余：「名字  耗时 ms」，微秒换毫秒保留 1 位
}

// 20261031 ZJH 构造：上段工位列表、下段节点列表，各带一条区块标题条
RailBar::RailBar(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH U1-a Task 4：从悬浮期的定宽 150 改为分割器可拖拽的最小宽 140（布局表：RailBar 最小 140，
    // 初始 180，由 RunWindow 的 QSplitter::setSizes 给初始值）——setFixedWidth 会把 minimumSize 与 maximumSize
    // 一起钉死在同一个数，分割器根本没法把它撑到 180，两条约束互相打架，改 setMinimumWidth 只钉住下限
    setMinimumWidth(140);

    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 整栏竖排：工位段在上，节点段在下
    // 20260904 ZJH Qt 默认边距在这么窄的栏里占比过大，收紧一点省地方
    // 20261028 ZJH P3-i（设计 §9，原型 A）：两段各有一条贴边的 28 px 区块标题条，外层不留边、不留缝；列表各自另起一层留 4 px 边
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pLayout->setSpacing(0);   // 20261028 ZJH 标题条与列表之间不留缝

    // 20260907 ZJH U1-a Task 4 主题接线：工位/节点圆点颜色改从令牌取，深浅切换时这些颜色值本身会变，
    // 必须显式订阅 Theme::changed 主动重画一遍——QSS 重新生成这一步救不了本类手算的 QColor
    connect(&Theme::instance(), &Theme::changed, this, [this] { repaintTheme(); });

    // 20260904 ZJH 上段：工位标签 + 工位列表，stretch=1 与下段对半分
    // 20261028 ZJH P3-i：「工位」标签改成区块标题条（图标 + 粗字，凸起底 + 下边线）
    m_pStationHeader = new RegionHeader(QString::fromLatin1(icons::kLayers), tr("工位"), this);
    pLayout->addWidget(m_pStationHeader);   // 20261028 ZJH 「工位」标题条
    m_pStations = new QListWidget(this);       // 20261031 ZJH 工位列表
    m_pStations->setIconSize(QSize(12, 12));   // 20260907 ZJH T5（A）：圆点图标固定 12×12，与 dotIcon() 的画布尺寸一致
    auto* pStationBody = new QVBoxLayout();    // 20261028 ZJH P3-i：列表外留 4 px 边（标题条贴边、列表不贴）
    pStationBody->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH 四周 4 px（刻度令牌）
    pStationBody->addWidget(m_pStations);   // 20261028 ZJH 工位列表
    pLayout->addLayout(pStationBody, 1);   // 20261028 ZJH 与下段对半分

    // 20260904 ZJH 下段：节点标签 + 节点列表（当前选中工位的节点），stretch=1
    // 20261028 ZJH P3-i：「节点」标签同样改成区块标题条
    m_pNodeHeader = new RegionHeader(QString::fromLatin1(icons::kListTree), tr("节点"), this);
    pLayout->addWidget(m_pNodeHeader);   // 20261028 ZJH 「节点」标题条
    m_pNodes = new QListWidget(this);          // 20261031 ZJH 节点列表
    m_pNodes->setIconSize(QSize(12, 12));      // 20260907 ZJH T5（A）：同上
    auto* pNodeBody = new QVBoxLayout();       // 20261028 ZJH P3-i：同上，列表外留 4 px 边
    pNodeBody->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH 四周 4 px（刻度令牌）
    pNodeBody->addWidget(m_pNodes);   // 20261028 ZJH 节点列表
    pLayout->addLayout(pNodeBody, 1);   // 20261028 ZJH 与上段对半分

    // 20260904 ZJH currentRowChanged(int)：用户点了别的工位行时触发，携带新选中的行号（-1 = 没有选中行）。
    // 程序化重建（setStations 末尾的 setCurrentRow）全程包在 QSignalBlocker 里，不会走到这个 lambda；
    // 这里处理的是"用户真的点了一下"的场景：清空节点列表（旧工位的节点圆点不该跟着新工位走，等下一次
    // setNodes 送新数据来）、记下新选中工位、发 stationSelected 换右侧图像叠加与检查项面板整体显示
    connect(m_pStations, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (nRow < 0) return;   // 20260904 ZJH 防御性跳过：clear() 等操作理论上可能带来的 -1 过渡态，不当成"选中了第 -1 行"处理
        QListWidgetItem* pItem = m_pStations->item(nRow);  // 20261031 ZJH 新选中的那一行
        if (!pItem) return;     // 20261031 ZJH 取不到行：不处理
        if (m_bSelectionLocked) {  // 20261031 ZJH 选中态锁着：拒绝这次换工位
            // 20260904 ZJH 终审 C3(b)：ROI 编辑期间拒绝换工位。必须在下面清 m_strNode/m_pNodes 之前拦下——
            // 那两句是不可逆的（节点列表清掉就得等下一次播种才回来），拦晚了即使不发信号，窄栏也已经被毁了
            restoreCurrentRow(m_pStations, m_strStation);
            emit selectionRefused();  // 20261031 ZJH 告诉窗口这次切换被拒了
            return;                   // 20261031 ZJH 不往下改任何状态
        }
        m_strStation = pItem->data(Qt::UserRole).toString();   // 原始工位名（不含圆点/计数装饰）
        m_strNode.clear();            // 20261031 ZJH 换了工位，旧的节点选中作废
        m_pNodes->clear();            // 20261031 ZJH 清掉旧工位的节点行，等新数据播种
        emit stationSelected(m_strStation);                    // 20261031 ZJH 通知窗口换工位，带新工位名
    });

    // 20260904 ZJH 同上，节点列表版：用户点了别的节点行，记下来并发 nodeSelected 换属性抽屉与图像叠加过滤
    connect(m_pNodes, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (nRow < 0) return;  // 20261031 ZJH 没有选中行的过渡态：不处理
        QListWidgetItem* pItem = m_pNodes->item(nRow);  // 20261031 ZJH 新选中的那一行
        if (!pItem) return;    // 20261031 ZJH 取不到行：不处理
        if (m_bSelectionLocked) {                     // 20261031 ZJH 选中态锁着：拒绝这次换节点
            restoreCurrentRow(m_pNodes, m_strNode);   // 20260904 ZJH 终审 C3(b)：同上，ROI 编辑期间拒绝换节点
            emit selectionRefused();                  // 20261031 ZJH 告诉窗口这次切换被拒了
            return;  // 20261031 ZJH 不往下改任何状态
        }
        m_strNode = pItem->data(Qt::UserRole).toString();  // 20261031 ZJH 记下新选中的节点，取原始名
        emit nodeSelected(m_strStation, m_strNode);        // 20261031 ZJH 通知窗口换节点，带工位名与节点名
    });

    // 20260930 ZJH P2：激活节点行（Windows 上是双击或回车）→ 喊一声"要改这个节点"。锁定期间（ROI 编辑锁）同样拒绝，
    // 与上面换节点那条同一个理由；名字取行里存的原始名（不含圆点 / 状态装饰），与 nodeSelected 同口径
    connect(m_pNodes, &QListWidget::itemActivated, this, [this](QListWidgetItem* pItem) {
        if (!pItem || m_bSelectionLocked) return;                       // 20261031 ZJH 空行或选中态锁着：不当一次激活
        const QString strNode = pItem->data(Qt::UserRole).toString();   // 这一行的节点名
        if (strNode.isEmpty()) return;   // 没有名字的行（理论上不存在）：不当成一次激活
        emit nodeActivated(m_strStation, strNode);                      // 20261031 ZJH 通知窗口要改这个节点，带工位名与节点名
    });
}

// 20261031 ZJH 换一批工位：重建工位列表、清空节点与缓存，选中第一个并补发 stationSelected
void RailBar::setStations(const QStringList& lstStations) {
    // 20260904 ZJH 重建过程中的 clear()/setCurrentRow() 是程序自己的操作，不该被上面那个 lambda 当成
    // "用户点了一下"处理（会提前发出带着半建好状态的信号）；整个重建过程阻塞信号，最后由本函数统一显式补发
    const QSignalBlocker blocker(m_pStations);
    m_pStations->clear();        // 20261031 ZJH 清掉旧工位行
    m_pNodes->clear();           // 20261031 ZJH 清掉旧节点行
    m_strNode.clear();           // 20261031 ZJH 旧的节点选中作废
    m_mapPrevCounters.clear();   // 20260904 ZJH 旧方案各工位的增量比对基线全部作废，换了方案后从零重新累计
    // 20260905 ZJH S2-b Task 4：旧方案各工位的告警与"最近一次 bLastOk"缓存同理作废——新方案的工位名可能与旧的
    // 撞名但语义完全不同，绝不能让上一份方案遗留的红色告警带进新方案
    m_mapAlarm.clear();
    m_mapLastOk.clear();  // 20261031 ZJH 旧方案的最近判定缓存作废

    // 20261031 ZJH 逐个工位建一行，先只存原始名
    for (const QString& strStation : lstStations) {
        auto* pItem = new QListWidgetItem(m_pStations);       // 追加到 m_pStations 末尾
        pItem->setData(Qt::UserRole, strStation);              // 存原始名字，供 findItemByName 反查
    }
    // 20261031 ZJH 逐个工位画零计数的灰色占位
    for (const QString& strStation : lstStations) {
        // 20260904 ZJH 零计数占位：复用 setStationState 同一套配色/格式化规则（nRuns==0 分支天然给灰色 + "0/0"
        // 文本），不用在这里再写一遍格式拼接。此刻列表项已经建好（Qt::UserRole 已设），findItemByName 找得到，
        // 顺带把这个工位的基线快照记进 m_mapPrevCounters，供第一条真实记录到达时比较增量
        setStationState(strStation, StationCounters(), false);
    }

    if (lstStations.isEmpty()) {  // 20261031 ZJH 空方案
        m_strStation.clear();   // 20260904 ZJH 空方案：没有工位可选，currentStation() 明确返回空串
        return;                 // 没有"第一项"，不发 stationSelected
    }
    m_pStations->setCurrentRow(0);            // 仍在 blocker 作用域内，不会触发上面的 lambda
    m_strStation = lstStations.first();       // 20261031 ZJH 记下当前工位为第一个
    emit stationSelected(m_strStation);       // 20260904 ZJH 显式补发：等价于"选中第一项"这件事真正发生时该发的信号
}

// 20261031 ZJH 程序化选中某个工位行，不发 stationSelected
void RailBar::selectStation(const QString& strStation) {
    // 20260907 ZJH 终审 F7：锁定期间一律不动。setSelectionLocked(true) 的语义是「ROI 正在图上编辑，选中态
    // 必须钉死」（见头文件那段 C3(b)）——构造函数里两条用户点击路径（工位行/节点行的 currentRowChanged）
    // 都已经把选中行原地退回去了，唯独本函数这条程序化入口没判锁，于是"点网格里的另一格"就成了绕过锁的
    // 后门：格子那条路直接调本函数改掉 m_strStation，「确定」随后会把 ROI 框提交到别的节点上，同名参数键
    // 场景下还能通过校验，静默毁配方——正是那条锁当初要防的事。
    // **不**发 selectionRefused：那条信号是"用户点了窄栏另一行、被我拒了，请窗口去解释"的语义；本函数的
    // 调用方是 RunWindow 自己（点格同步过来的），它紧接着就会走一遍 onStationSelected，再收一条自己触发的
    // 拒绝提示只会绕一圈说同一件事。真正该拦住"点格"这个动作的地方在窗口那一层，不在本栏
    if (m_bSelectionLocked) return;
    // 20260907 ZJH U1-c Task 3：先查得到行才动手——找不到就整段跳过（头文件声明处注释：宁可保持原样，
    // 也不要像 restoreCurrentRow 那样把 setCurrentItem(nullptr) 当成"清空选中"用；那条函数是"退回原选中行"
    // 的语义，找不到时清空是对的，本函数是"切到指定工位"，切不过去就该什么都不发生）
    QListWidgetItem* pItem = findItemByName(m_pStations, strStation);
    if (!pItem) return;  // 20261031 ZJH 找不到这个工位：什么都不做
    // 20260907 ZJH QSignalBlocker 挡住 setCurrentItem 触发的 currentRowChanged：那个 lambda 会把这次程序化
    // 选中当成"用户点了一下"，emit 一条 stationSelected 出去（见构造函数里的连接）——调用方（RunWindow 点格
    // 那条路）紧接着自己就会走一遍 onStationSelected，多绕这一圈只会把同一件事做两遍
    const QSignalBlocker blocker(m_pStations);
    m_pStations->setCurrentItem(pItem);  // 20261031 ZJH 把这一行设为当前
    // 20260907 ZJH 三行内部状态与用户点击那条路径（构造函数里的 currentRowChanged lambda）逐字一致：
    // 记下新工位名、清空当前节点、清空节点列表。少任何一行，本栏记着的"我在看哪个工位/哪个节点"就会与
    // 屏幕上的高亮行对不上——currentStation() 是 onFlushed 判"这一条要不要上右栏"的唯一依据，绝不能滞后
    m_strStation = strStation;
    m_strNode.clear();  // 20261031 ZJH 当前节点清空
    m_pNodes->clear();  // 20261031 ZJH 节点列表清空，等调用方重新播种
}

// 20261031 ZJH 按某工位最新计数与判定给它的一行上色，告警态优先
void RailBar::setStationState(const QString& strStation, const StationCounters& counters, bool bLastOk) {
    QListWidgetItem* pItem = findItemByName(m_pStations, strStation);  // 20261031 ZJH 按原始名找这个工位的行
    if (!pItem) return;   // 20260904 ZJH 不在当前工位列表里（方案已经换过、或调用方传错名字）：不静默插入新行，直接忽略

    // 20260904 ZJH 上一次看到的这个工位的快照；QMap 查不到键时 value() 返回默认构造（全零），当成"从未见过"
    const StationCounters prevCounters = m_mapPrevCounters.value(strStation);
    // 20260904 ZJH 本次快照比上一次多出了超时或中止计数——说明最近发生的是超时/中止而不是单纯判定 NG。
    // StationCounters 只有累计数、没有"最近一条到底是什么状态"这个字段，只能靠跟上一次快照的差值近似判断
    const bool bJustFlagged = counters.nAborted > prevCounters.nAborted || counters.nTimeouts > prevCounters.nTimeouts;
    const QColor colorFg = stationColor(counters.nRuns, bJustFlagged, bLastOk);   // 20260907 ZJH 改走令牌，见文件顶部 stationColor()
    m_mapPrevCounters[strStation] = counters;   // 更新快照，供下一次调用比较增量
    m_mapLastOk[strStation] = bLastOk;          // 20260905 ZJH S2-b Task 4：缓存最近一次 bLastOk，供 setStationAlarm 解除告警时复原颜色
    const qreal dpr = devicePixelRatioF();      // 20260907 ZJH 终审修复波轮 2（简报项 6）：本控件所在屏幕的 DPI，供 dotIcon() 按物理像素画圆

    // 20260905 ZJH S2-b Task 4：告警优先级高于这一整套判定颜色——即使这一条记录本身是"通过"，只要工位挂着
    // 告警（相机离线/看门狗静默），窄栏就该继续显示红底感叹号，不能被这一条正常记录悄悄盖掉
    const auto itAlarm = m_mapAlarm.constFind(strStation);
    if (itAlarm != m_mapAlarm.constEnd() && !itAlarm.value().isEmpty()) {  // 20261031 ZJH 这个工位挂着告警
        paintAlarm(pItem, strStation, itAlarm.value(), dpr);               // 20261031 ZJH 继续画红底感叹号
        return;  // 20261031 ZJH 不画正常配色
    }
    // 20260907 ZJH 终审修复波轮 2（简报项 5）：订正旧注释——圆点自 Ruling 9（A）起已经不是文本前缀「●」，
    // 改由 paintNormal 内部 setIcon(dotIcon(colorFg, dpr)) 画图标；图标不会像修复前那样被选中态整体替换成
    // 文字色（只带约 30% 主色淡化，QIcon::Selected，见 DotIcon.h 的 dotIcon() 注释），setForeground 现在只管文字色
    // 20260904 ZJH 名字可能被窄栏截断，悬停给完整文字（design §6.1「悬停显示名字」）——paintNormal 内部处理
    paintNormal(pItem, strStation, counters, colorFg, dpr);
}

// 20261031 ZJH 设或清某工位的告警，并当场重画这一行
void RailBar::setStationAlarm(const QString& strStation, const QString& strText) {
    if (strText.isEmpty()) m_mapAlarm.remove(strStation);  // 20261031 ZJH 空串：清除告警
    else                   m_mapAlarm[strStation] = strText;  // 20261031 ZJH 非空：记下告警原因

    QListWidgetItem* pItem = findItemByName(m_pStations, strStation);  // 20261031 ZJH 按原始名找这个工位的行
    if (!pItem) return;   // 20260905 ZJH 工位不在当前列表里（方案已换/名字打错）：静默忽略，同 setStationState 的既有约定

    const qreal dpr = devicePixelRatioF();   // 20260907 ZJH 终审修复波轮 2（简报项 6）：同 setStationState()
    if (!strText.isEmpty()) {                // 20261031 ZJH 新挂上告警
        paintAlarm(pItem, strStation, strText, dpr);  // 20261031 ZJH 画红底感叹号
        return;  // 20261031 ZJH 不往下复原
    }
    // 20260905 ZJH 告警解除：立刻用缓存的最近一次计数/判定复原正常配色，不等下一条 onFlushed——相机离线期间
    // 这个工位很可能根本没有新记录进来（帧流本身就断了），干等的话红底会一直留到不知道什么时候。
    // 只算灰/绿/红三档（跳过"刚超时/中止"的琥珀瞬时态）：见 m_mapLastOk 类头注释，告警解除时那多半早已时过境迁
    const StationCounters counters = m_mapPrevCounters.value(strStation);
    const bool bLastOk = m_mapLastOk.value(strStation, false);  // 20261031 ZJH 最近一次判定，没有记录按不通过
    paintNormal(pItem, strStation, counters, stationColor(counters.nRuns, false, bLastOk), dpr);  // 20261031 ZJH 按缓存的计数与判定复原正常配色，不带琥珀态
}

// 20261031 ZJH 按一次记录的节点简报合并刷新当前工位的节点行
void RailBar::setNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes) {
    if (strStation != m_strStation) return;   // 20260904 ZJH 简报明确：只在这批数据是"当前选中工位"的时候才更新，别的工位的数据直接丢弃
    // 20260907 ZJH U1-a Task 4：缓存这一份原始数据，供 repaintTheme() 在主题切换时不等新数据到达也能重算节点颜色
    // （RailBar.h 里 m_vecLastNodes 旁边的注释写了为什么）；只存"当前选中工位"这一份，与上面的早退守卫一致
    m_vecLastNodes = vecNodes;
    const qreal dpr = devicePixelRatioF();   // 20260907 ZJH 终审修复波轮 2（简报项 6）：本函数下面两处 dotIcon()/paintUnrun() 都要用

    // 20260904 ZJH Ruling 10 预评审修复：改成合并更新，不再整批清空重建。中止/超时的那一轮报告里，后面还没
    // 跑到的节点在 vecNodes 里根本没有条目（FlowEngine::run 在节点之间查到 rc.pStop 置位就中止收尾，不会为剩下的节点
    // 补一条 NodeReport，见 FlowEngine::run 的停机中止分支）——链条不该因此变短。整批清空重建的旧写法会让这些节点跟着
    // 从列表里消失，操作员看到的是"链条突然变短"，比"这一行看着有点旧"更容易被误读成"配方被改了"。
    // 合并规则三条：① vecNodes 里有的节点原地更新颜色/文字；② 本站之前上过榜、这一轮没出现的节点保留原有
    // 位置，改画成"未跑"灰色（视觉上与从未跑过的节点完全一样）；③ 全新节点按 vecNodes 的遍历顺序追加到末尾，
    // 已有节点的相对顺序不因为合并而改变——操作员靠位置认链条上的第几步，位置不能因为哪一轮报告不全就跳动
    const QSignalBlocker blocker(m_pNodes);   // 下面这些程序化操作不当"用户点选"处理，理由同 setStations

    // 20261031 ZJH 逐个上榜的节点：原地更新或追加
    for (const vision::NodeBrief& node : vecNodes) {
        QListWidgetItem* pItem = findItemByName(m_pNodes, node.strNode);  // 20261031 ZJH 按原始节点名找行
        if (!pItem) {  // 20261031 ZJH 找不到：全新节点
            pItem = new QListWidgetItem(m_pNodes);        // 20260904 ZJH 找不到：全新节点，追加到列表末尾，与 vecNodes 的遍历顺序一致
            pItem->setData(Qt::UserRole, node.strNode);    // 存原始节点名，供 findItemByName 反查
        }
        // 20260904 ZJH 节点圆点着色：不能只看 status——「跑通了但判 NG」的 status 也是 Ok，必须看 bOk（终审 I3）。
        // 20260907 ZJH 改走令牌：颜色计算挪进 nodeColor()（文件顶部），setNodes 与 repaintTheme() 共用同一份规则
        // 20260904 ZJH nUs 是微秒，除 1000.0 转毫秒、保留 1 位小数，格式对齐简报给的示例「12.3 ms」
        // 20260907 ZJH T5（A）：文本去掉「● 」前缀，圆点改由 setIcon 承担（同 paintNormal 等三处统一）；
        // colorNode 只算一次，图标与文字色共用同一个值，不重复调 nodeColor()
        const QColor colorNode = nodeColor(node);
        const QString strText = railNodeText(node);   // 20260925 ZJH A5b：停用写「已停用」而不是假的 0.0 ms
        pItem->setIcon(dotIcon(colorNode, dpr));      // 20261031 ZJH 圆点用节点状态色
        pItem->setText(strText);                      // 20261031 ZJH 显示节点文字
        pItem->setForeground(colorNode);              // 20261031 ZJH 文字同色
        // 悬停给完整文字，理由同 setStationState。20260925 ZJH A5b：有原因的（停用/本轮只跑别的/失败）给原因原文
        pItem->setToolTip(node.strError.isEmpty() ? strText : node.strError);
    }

    // 20260904 ZJH 反向扫一遍：本站列表里已经存在、但没出现在这一轮 vecNodes 里的行，保留位置改画成"未跑"灰色。
    // 不保留旧的耗时数字——那是上一次真正跑出来的值，跟"未跑"的灰色放在一起会显得自相矛盾；文字与颜色都要
    // 跟"从未跑过"的节点完全一样，操作员不该看出"这行曾经跑过"与"这行从没跑过"有任何视觉区别
    for (int i = 0; i < m_pNodes->count(); ++i) {
        // 20261031 ZJH 逐行反扫
        QListWidgetItem* pItem = m_pNodes->item(i);
        const QString strName = pItem->data(Qt::UserRole).toString();   // 20261031 ZJH 这一行的原始节点名
        bool bInLatest = false;  // 20261031 ZJH 这一轮报告里有没有它
        // 20261031 ZJH 在本轮报告里找这个名字
        for (const vision::NodeBrief& node : vecNodes) {
            if (node.strNode == strName) { bInLatest = true; break; }   // 这一轮报告里有它，上面那个循环已经刷新过
        }
        if (bInLatest) continue;           // 20261031 ZJH 本轮有它：上面已经刷新过
        paintUnrun(pItem, strName, dpr);   // 20260904 ZJH 灰「未跑」的唯一产出点，setNodeNames 的显式播种共用同一份（Ruling 11）
    }

    // 20260904 ZJH 选中态：合并模型下已有的行不会被删除（只会改色/改文字），Qt 的 currentItem 天然保持不变，
    // 不需要再像整批重建那样"记名字→clear→按名字找回来"。这里只做一次防御性核对——万一 m_strNode 指向一个
    // 合并后仍然找不到的名字（正常情况下只有切工位那条路径才会清空列表，而那条路径本身已经在 setStations 与
    // 上面 currentRowChanged 的 lambda 里清空了 m_strNode，理论到不了这里），清空选中并通知外部，不留一个
    // "选中了个不存在的节点"的假状态
    if (!m_strNode.isEmpty() && !findItemByName(m_pNodes, m_strNode)) {
        m_pNodes->setCurrentRow(-1);  // 20261031 ZJH 清掉选中行
        m_strNode.clear();            // 20261031 ZJH 当前节点作废
        emit nodeSelected(m_strStation, QString());  // 20261031 ZJH 通知外部当前没有选中节点
    }
}

// 20261031 ZJH 只清当前选中节点，不动工位选中与列表内容，不发信号
void RailBar::clearCurrentNode() {
    // 20260907 ZJH 终审 F2：只清"当前选中节点"这一件事，不动工位选中、不动列表内容、不发信号。
    // QSignalBlocker 挡住 clearSelection() 触发的 currentRowChanged——那个 lambda 会把这次程序化清空
    // 当成"用户点了一下"再发一条 nodeSelected 出去，而本方法的契约就是不发信号（头文件声明处注释）
    m_strNode.clear();
    const QSignalBlocker blocker(m_pNodes);  // 20261031 ZJH 挡住清选中触发的 currentRowChanged
    m_pNodes->clearSelection();    // 20261031 ZJH 去掉高亮
    m_pNodes->setCurrentRow(-1);   // clearSelection() 只去掉高亮，currentItem 仍指着原来那一行，一并归零态
}

// 20261031 ZJH 用方案里的节点名单把当前工位的链条摆成全灰「未跑」
void RailBar::setNodeNames(const QString& strStation, const QStringList& lstNodes) {
    // 20260904 ZJH 只接受当前选中工位的数据，理由同 setNodes：非当前工位此刻没人看这份窄栏，填了也白填
    if (strStation != m_strStation) return;
    // 20260907 ZJH 评审修复轮 1 M2：切工位播种时必须把 m_vecLastNodes 一并清空——它缓存的是"当前选中工位"
    // 最近一次 setNodes() 收到的原始数据，专供 repaintTheme() 在没有新数据到达时也能按新令牌重算节点颜色
    // （RailBar.h 该字段声明处注释）。本方法只负责把节点链摆成全灰"未跑"占位，不触碰 m_vecLastNodes 的话，
    // 它还留着切工位前那个旧工位的节点名与耗时数据；若换工位后、第一条 setNodes() 到达前用户恰好切换了一次
    // 主题，repaintTheme() 会拿旧工位同名节点（节点名常常同名，比如都有"定位"/"测量"）的颜色/耗时重画这份
    // 刚播种成全灰的新链条，界面上出现新工位还没跑过一次却显示着旧数据的颜色，与刚播种的灰色初始态自相矛盾
    m_vecLastNodes.clear();
    // 20260904 ZJH 显式播种入口（Task 6 Ruling 11）：调用方（RunWindow::onStationSelected）只在刚选中
    // 一个工位、还没有任何记录时调用它，此刻 m_pNodes 理应已经是空的（切工位的两条既有路径——用户点击的
    // currentRowChanged lambda、setStations 换方案——都会先 clear() 再选中新工位）。这里仍然显式 clear()
    // 一次而不是假设调用方已经清过：这个方法的契约是"按给定顺序把这份名单原样摆成灰色"，契约不应该依赖
    // "调用者恰好在空列表上调它"这种没有类型系统保证的隐性前提
    const QSignalBlocker blocker(m_pNodes);   // 程序化重建不当"用户点选"处理，理由同 setStations/setNodes
    m_pNodes->clear();                       // 20261031 ZJH 清掉旧节点行，不依赖调用方已清过
    const qreal dpr = devicePixelRatioF();   // 20260907 ZJH 终审修复波轮 2（简报项 6）：同 setStationState()
    // 20261031 ZJH 按名单顺序逐个建行
    for (const QString& strName : lstNodes) {
        auto* pItem = new QListWidgetItem(m_pNodes);   // 按 lstNodes 的顺序依次追加
        pItem->setData(Qt::UserRole, strName);          // 存原始名字，供 findItemByName 反查
        paintUnrun(pItem, strName, dpr);                // 全部涂灰「未跑」——与 setNodes 缺席回扫用的是同一份颜色/文字
    }
    // 20260904 ZJH 不设选中态、不发信号（简报原文）：这只是把链条摆出来看，不是一次真实的"节点被选中"事件。
    // clear() 本身已经让 currentRow() 归零态（-1），不需要再显式调 setCurrentRow(-1)；m_strNode 是否清空
    // 由调用方（切工位的既有两条路径）负责，本方法不越权去动它
}

// 20261031 ZJH 换主题时按缓存的数据把两段列表重画一遍，不产生新数据
void RailBar::repaintTheme() {
    // 20260907 ZJH U1-a Task 4：工位列表按缓存的计数/告警重新着色——不产生新数据，只是让已经在屏幕上的每一行
    // 换一遍颜色；逻辑与 setStationState/setStationAlarm 一致（告警优先，其次灰/琥珀/绿/红），琥珀这里固定
    // 传 false（见 RailBar.h m_vecLastNodes 旁的注释）
    const qreal dpr = devicePixelRatioF();   // 20260907 ZJH 终审修复波轮 2（简报项 6）：下面两段循环共用同一个 dpr
    // 20261031 ZJH 逐个工位行重新上色
    for (int i = 0; i < m_pStations->count(); ++i) {
        QListWidgetItem* pItem = m_pStations->item(i);  // 20261031 ZJH 这一行
        const QString strStation = pItem->data(Qt::UserRole).toString();  // 20261031 ZJH 这一行的原始工位名
        const auto itAlarm = m_mapAlarm.constFind(strStation);            // 20261031 ZJH 查它有没有告警
        if (itAlarm != m_mapAlarm.constEnd() && !itAlarm.value().isEmpty()) {  // 20261031 ZJH 挂着告警
            paintAlarm(pItem, strStation, itAlarm.value(), dpr);               // 20261031 ZJH 画红底感叹号
            continue;
        }
        const StationCounters counters = m_mapPrevCounters.value(strStation);  // 20261031 ZJH 最近一次的计数快照
        const bool bLastOk = m_mapLastOk.value(strStation, false);             // 20261031 ZJH 最近一次判定，没有记录按不通过
        paintNormal(pItem, strStation, counters, stationColor(counters.nRuns, false, bLastOk), dpr);  // 20261031 ZJH 按灰、绿、红三档画正常配色
    }

    // 20260907 ZJH 节点列表：按 m_vecLastNodes（当前选中工位最近一次 setNodes 的原始数据）重算颜色；
    // 不在其中的行——播种占位、或曾经跑过这一轮缺席的行——统一按"未跑"置灰，与 setNodes 反向扫一遍的规则一致
    for (int i = 0; i < m_pNodes->count(); ++i) {
        // 20261031 ZJH 逐个节点行重新上色
        QListWidgetItem* pItem = m_pNodes->item(i);
        const QString strName = pItem->data(Qt::UserRole).toString();  // 20261031 ZJH 这一行的原始节点名
        const vision::NodeBrief* pFound = nullptr;                     // 20261031 ZJH 在最近一次简报里找到的条目
        // 20261031 ZJH 按名字在最近一次简报里找
        for (const vision::NodeBrief& node : m_vecLastNodes) {
            if (node.strNode == strName) { pFound = &node; break; }    // 20261031 ZJH 找到就记下并停
        }
        if (!pFound) {  // 20261031 ZJH 简报里没有：按未跑置灰
            paintUnrun(pItem, strName, dpr);  // 20261031 ZJH 灰「未跑」
            continue;
        }
        // 20260907 ZJH T5（A）：同 setNodes() 的节点主循环，文本去掉「● 」前缀、圆点改 setIcon，两处保持统一
        const QColor colorNode = nodeColor(*pFound);
        const QString strText = railNodeText(*pFound);   // 20260925 ZJH A5b：与 setNodes 同一个函数，换主题后不会变回「0.0 ms」
        pItem->setIcon(dotIcon(colorNode, dpr));         // 20261031 ZJH 圆点用节点状态色
        pItem->setText(strText);  // 20261031 ZJH 显示节点文字
        pItem->setForeground(colorNode);                 // 20261031 ZJH 文字同色
        pItem->setToolTip(pFound->strError.isEmpty() ? strText : pFound->strError);  // 20261031 ZJH 悬停：有原因给原因原文，否则给完整文字
    }
}

}
