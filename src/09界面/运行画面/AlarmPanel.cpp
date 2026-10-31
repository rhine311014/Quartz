// 20260915 ZJH M3-T5：报警面板（见 AlarmPanel.h 头注）
#include "AlarmPanel.h"
#include "PermGuard.h"   // 20261019 ZJH Q14b（设计 R7）：确认报警先过能力闸
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColTime = 0, kColLevel = 1, kColSource = 2, kColText = 3, kColAck = 4;  // 20261031 ZJH 表格五列的列号：时间、级别、来源、内容、确认
}

// 20261031 ZJH 建面板：上面计数行与全部确认，下面报警表或空状态
AlarmPanel::AlarmPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 竖排：工具行在上、表在下
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：四周 8 px（原 6，取刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：工具行与表之间 4 px（刻度令牌）
    auto* pBar = new QHBoxLayout;           // 20261031 ZJH 工具行：计数在左、按钮在右
    m_pCount = new QLabel(this);            // 20261031 ZJH 「未确认 N」计数
    m_pAckAll = new QPushButton(tr("全部确认"), this);                     // 20261031 ZJH 一键确认全部未确认报警
    pBar->addWidget(m_pCount, 1);           // 20261031 ZJH 计数吃掉工具行剩余宽度
    pBar->addWidget(m_pAckAll);             // 20261031 ZJH 按钮靠右
    pLayout->addLayout(pBar);               // 20261031 ZJH 工具行放进竖排

    m_pTable = new QTableWidget(0, 5, this);  // 20261031 ZJH 报警表，起始零行五列
    m_pTable->setHorizontalHeaderLabels({tr("时间"), tr("级别"), tr("来源"), tr("内容"), QString()});  // 20261031 ZJH 表头文字，确认列不写表头
    m_pTable->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要行号列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一下选整行
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20261031 ZJH 表格只读，不让双击编辑
    m_pTable->setShowGrid(false);                   // 20261031 ZJH 不画格线
    // 20260915 ZJH 真机实测修正：来源列按内容自适应会把整张表撑出面板宽度——「SPC 工位1/形状匹配/分数」一类的来源
    // 很长，右边的内容列被挤成"…"、确认键被挤出可视区。改成：来源固定 150 px 内省略号截断（悬停看全），内容列吃剩余，
    // 确认键按内容。面板再窄也保证确认键在屏上
    // 20260915 ZJH 同 HistoryPanel 的教训：列宽不用 ResizeToContents 自动模式（每次 setItem 都重量整列，O(n²)），
    // 全部 Interactive，rebuild 填完后 resizeColumnsToContents() 量一次，再把来源钉回 150、内容列吃剩余
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(false);  // 20261031 ZJH 最后一列不自动拉伸（内容列另设拉伸）
    m_pTable->horizontalHeader()->setHighlightSections(false);   // 20261031 ZJH 选中时表头不高亮
    m_pTable->setTextElideMode(Qt::ElideRight);                  // 20261031 ZJH 放不下的字在右边省略
    m_pTable->setWordWrap(false);      // 20261031 ZJH 单行显示，不折行
    pLayout->addWidget(m_pTable, 1);   // 20261031 ZJH 表格占剩余高度
    // 20261028 ZJH P3-g（审核 V12）：一条报警都没有时表格换成空状态（图标 + 一句话），不留一张只有表头的空表
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本面板所有）
    m_pEmpty->setObjectName(QStringLiteral("alarmEmpty"));   // 20261028 ZJH 用例按名字找
    m_pEmpty->setContent(QString::fromLatin1(icons::kBell), tr("没有报警"), tr("出了报警这里会列出来；确认过的变灰"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pTable->hide();                                         // 20261028 ZJH 起始没有报警：先摆空状态（rebuild 按有没有报警换）
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    // 20261019 ZJH Q14b（设计 R7）：确认先过能力闸——三种角色现在都有、等于不拦；角色表以后可配时不用再改这里
    connect(m_pAckAll, &QPushButton::clicked, this, [this] {
        if (!PermGuard::instance().require(Capability::AckAlarm)) return;   // 20261019 ZJH 没这个能力（登录框里取消了）：不确认
        if (m_pCenter) m_pCenter->ackAll();   // 20261019 ZJH 全部确认
    });
    connect(&Theme::instance(), &Theme::changed, this, &AlarmPanel::scheduleRebuild);  // 20261031 ZJH 切主题时按新颜色重摆
    // 20260915 ZJH 「确认」不再是每行一颗 QPushButton（setCellWidget 是整张表里最贵的一项），改成最后一列的可点格：
    // 点到未确认行的那一格就确认。行的 id 存在该格的 UserRole 里
    connect(m_pTable, &QTableWidget::cellClicked, this, [this](int nRow, int nCol) {
        if (nCol != kColAck || !m_pCenter) return;  // 20261031 ZJH 只认确认列，且要有台账
        QTableWidgetItem* pCell = m_pTable->item(nRow, kColAck);  // 20261031 ZJH 被点的那一格
        if (!pCell) return;     // 20261031 ZJH 空格子不管
        const quint64 nId = pCell->data(Qt::UserRole).toULongLong();  // 20261031 ZJH 取格子里存的报警编号
        if (nId == 0) return;   // 20261019 ZJH 已确认的行（格子里没有编号）
        // 20261019 ZJH Q14b（设计 R7）：先过能力闸；编号先取出来（登录框是嵌套事件循环，其间表会重建、格子指针作废）
        if (!PermGuard::instance().require(Capability::AckAlarm)) return;
        if (m_pCenter) m_pCenter->ack(nId);   // ack → changed → scheduleRebuild
    });
    m_pRebuildTimer = new QTimer(this);       // 20261031 ZJH 合并重摆用的计时器
    m_pRebuildTimer->setSingleShot(true);     // 20261031 ZJH 只触发一次
    m_pRebuildTimer->setInterval(200);        // 20261031 ZJH 200 ms 内的变化合成一次重摆
    connect(m_pRebuildTimer, &QTimer::timeout, this, &AlarmPanel::rebuild);  // 20261031 ZJH 到点整表重摆
    rebuild();  // 20261031 ZJH 起始先摆一次（空状态）
}

// 20261031 ZJH 记脏并排一次合并重摆，没上屏时只记脏
void AlarmPanel::scheduleRebuild() {
    m_bDirty = true;            // 20261031 ZJH 台账有变，要重摆
    if (!isVisible()) return;   // 没上屏：露面时（showEvent）再摆
    if (!m_pRebuildTimer->isActive()) m_pRebuildTimer->start();  // 20261031 ZJH 计时器没在跑才启动，跑着就等它
}

// 20261031 ZJH 露面时把隐藏期间攒下的变化补摆一次
void AlarmPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先走基类的露面处理
    if (m_bDirty) rebuild();     // 20261031 ZJH 有攒下的变化才摆
}

// 20261031 ZJH 换台账：断开旧台账、订阅新台账，并当场重摆
void AlarmPanel::setCenter(AlarmCenter* pCenter) {
    if (m_pCenter) disconnect(m_pCenter, nullptr, this, nullptr);  // 20261031 ZJH 先断开旧台账的全部连接
    m_pCenter = pCenter;  // 20261031 ZJH 记下新台账（不拥有）
    if (m_pCenter) connect(m_pCenter, &AlarmCenter::changed, this, &AlarmPanel::scheduleRebuild);  // 20261031 ZJH 订阅新台账的变化，合并重摆
    rebuild();            // 20261031 ZJH 按新台账摆一次
}

// 20261031 ZJH 按台账此刻内容整表重摆，并刷新计数与按钮
void AlarmPanel::rebuild() {
    m_bDirty = false;  // 20261031 ZJH 这次摆完就不脏了
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    const QVector<AlarmRecord> vec = m_pCenter ? m_pCenter->records() : QVector<AlarmRecord>{};           // 20261031 ZJH 台账全部记录，没台账就空
    const int nActive = m_pCenter ? m_pCenter->activeCount() : 0;  // 20261031 ZJH 未确认条数
    m_pCount->setText(nActive > 0 ? tr("未确认 %1 条（共 %2 条）").arg(nActive).arg(vec.size())                   // 20261031 ZJH 有未确认：说几条未确认、共几条
                                  : (vec.isEmpty() ? QString() : tr("全部已确认（共 %1 条）").arg(vec.size())));   // 20261028 ZJH P3-gi 评审 7：没有报警时计数行留空——空状态的标题已经写了「没有报警」，不说两遍
    m_pAckAll->setEnabled(nActive > 0);     // 20261031 ZJH 有未确认才能点全部确认
    m_pEmpty->setVisible(vec.isEmpty());    // 20261028 ZJH P3-g：没有报警 → 空状态
    m_pTable->setVisible(!vec.isEmpty());   // 20261028 ZJH 有报警才摆表
    m_pTable->setUpdatesEnabled(false);     // 20261031 ZJH 填表期间先停重画
    m_pTable->setRowCount(static_cast<int>(vec.size()));  // 20261031 ZJH 行数跟记录条数一致
    for (int i = 0; i < vec.size(); ++i) {                // 20261031 ZJH 逐条记录填一行
        const AlarmRecord& r = vec[i];                    // 20261031 ZJH 这一行的报警记录
        // 20261022 ZJH 界面 P1-e（审核 V8）：警告行改琥珀（原来用强调蓝，与顶栏报警徽标的黄、「确认」那一格的蓝链接撞成一片）——红 = 错误、琥珀 = 警告、灰 = 已确认
        const QColor color = r.bAcked ? t.colorTextDim : (r.level == AlarmLevel::Error ? t.colorNgText : t.colorWarnText);
        auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(r.nTsMs).toString(QStringLiteral("MM-dd HH:mm:ss")));  // 20261031 ZJH 时间列：月-日 时:分:秒
        auto* pLevel = new QTableWidgetItem(r.level == AlarmLevel::Error ? tr("错误") : tr("警告"));  // 20261031 ZJH 级别列：错误或警告
        auto* pSource = new QTableWidgetItem(r.strSource);  // 20261031 ZJH 来源列
        pSource->setToolTip(r.strSource);   // 来源列固定宽，长名靠悬停看全
        // 20260915 ZJH 去重计次与最近件号摆在内容后面：「触发规则 5（×37，最近件号 1487）」
        QString strText = r.strText;
        if (r.nRepeat > 1 && r.nPartNo != 0) strText += tr("（×%1，最近件号 %2）").arg(r.nRepeat).arg(r.nPartNo);  // 20261031 ZJH 重复过且有件号：带次数与最近件号
        else if (r.nRepeat > 1) strText += tr("（×%1）").arg(r.nRepeat);  // 20261031 ZJH 只重复过：带次数
        else if (r.nPartNo != 0) strText += tr("（件号 %1）").arg(r.nPartNo);  // 20261031 ZJH 只有件号：带件号
        auto* pText = new QTableWidgetItem(strText);                       // 20261031 ZJH 内容列
        pText->setToolTip(strText);  // 20261031 ZJH 内容可能被省略，悬停看全
        for (QTableWidgetItem* p : {pTime, pLevel, pSource, pText}) p->setForeground(color);  // 20261031 ZJH 前四列统一按状态着色
        m_pTable->setItem(i, kColTime, pTime);  // 20261031 ZJH 填时间列
        m_pTable->setItem(i, kColLevel, pLevel);  // 20261031 ZJH 填级别列
        m_pTable->setItem(i, kColSource, pSource);  // 20261031 ZJH 填来源列
        m_pTable->setItem(i, kColText, pText);      // 20261031 ZJH 填内容列
        if (r.bAcked) {  // 20261031 ZJH 已确认的行：确认列写确认时刻
            auto* pAcked = new QTableWidgetItem(tr("已确认 %1").arg(QDateTime::fromMSecsSinceEpoch(r.nAckTsMs).toString(QStringLiteral("HH:mm"))));  // 20261031 ZJH 「已确认 时:分」
            pAcked->setForeground(t.colorTextDim);  // 20261031 ZJH 用次要色
            m_pTable->setItem(i, kColAck, pAcked);  // 20261031 ZJH 填确认列，格子里不存编号
        } else {  // 20261031 ZJH 未确认的行：确认列是可点的「确认」
            auto* pAck = new QTableWidgetItem(tr("确认"));  // 20261031 ZJH 可点的确认格
            pAck->setForeground(t.colorAccent);           // 20261031 ZJH 用强调色，像链接
            pAck->setTextAlignment(Qt::AlignCenter);      // 20261031 ZJH 居中
            pAck->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(r.nId));   // cellClicked 按它找回是哪条
            pAck->setToolTip(tr("点一下确认这条报警"));            // 20261031 ZJH 悬停说明点它做什么
            m_pTable->setItem(i, kColAck, pAck);          // 20261031 ZJH 填确认列
        }
    }
    m_pTable->resizeColumnsToContents();                  // 20261031 ZJH 先按内容量一次列宽
    m_pTable->horizontalHeader()->resizeSection(kColSource, 150);  // 20261031 ZJH 来源列钉回 150 px，长名省略
    m_pTable->horizontalHeader()->setSectionResizeMode(kColText, QHeaderView::Stretch);  // 20261031 ZJH 内容列吃剩余宽度
    m_pTable->setUpdatesEnabled(true);                    // 20261031 ZJH 填完恢复重画
}

}
