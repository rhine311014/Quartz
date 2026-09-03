#include "RailBar.h"
#include <QColor>
#include <QLabel>
#include <QListWidget>
#include <QSignalBlocker>
#include <QVBoxLayout>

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

}   // namespace

RailBar::RailBar(QWidget* pParent) : QWidget(pParent) {
    setFixedWidth(150);   // 20260904 ZJH 简报明确宽度：窄栏，不能占图像区域的地方

    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(4, 4, 4, 4);   // 20260904 ZJH Qt 默认边距在 150px 宽的窄栏里占比过大，收紧一点省地方

    // 20260904 ZJH 上段：工位标签 + 工位列表，stretch=1 与下段对半分
    pLayout->addWidget(new QLabel(QStringLiteral("工位"), this));
    m_pStations = new QListWidget(this);
    pLayout->addWidget(m_pStations, 1);

    // 20260904 ZJH 下段：节点标签 + 节点列表（当前选中工位的节点），stretch=1
    pLayout->addWidget(new QLabel(QStringLiteral("节点"), this));
    m_pNodes = new QListWidget(this);
    pLayout->addWidget(m_pNodes, 1);

    // 20260904 ZJH currentRowChanged(int)：用户点了别的工位行时触发，携带新选中的行号（-1 = 没有选中行）。
    // 程序化重建（setStations 末尾的 setCurrentRow）全程包在 QSignalBlocker 里，不会走到这个 lambda；
    // 这里处理的是"用户真的点了一下"的场景：清空节点列表（旧工位的节点圆点不该跟着新工位走，等下一次
    // setNodes 送新数据来）、记下新选中工位、发 stationSelected 换右侧图像叠加与检查项面板整体显示
    connect(m_pStations, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (nRow < 0) return;   // 20260904 ZJH 防御性跳过：clear() 等操作理论上可能带来的 -1 过渡态，不当成"选中了第 -1 行"处理
        QListWidgetItem* pItem = m_pStations->item(nRow);
        if (!pItem) return;
        m_strStation = pItem->data(Qt::UserRole).toString();   // 原始工位名（不含圆点/计数装饰）
        m_strNode.clear();
        m_pNodes->clear();
        emit stationSelected(m_strStation);
    });

    // 20260904 ZJH 同上，节点列表版：用户点了别的节点行，记下来并发 nodeSelected 换属性抽屉与图像叠加过滤
    connect(m_pNodes, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (nRow < 0) return;
        QListWidgetItem* pItem = m_pNodes->item(nRow);
        if (!pItem) return;
        m_strNode = pItem->data(Qt::UserRole).toString();
        emit nodeSelected(m_strStation, m_strNode);
    });
}

void RailBar::setStations(const QStringList& lstStations) {
    // 20260904 ZJH 重建过程中的 clear()/setCurrentRow() 是程序自己的操作，不该被上面那个 lambda 当成
    // "用户点了一下"处理（会提前发出带着半建好状态的信号）；整个重建过程阻塞信号，最后由本函数统一显式补发
    const QSignalBlocker blocker(m_pStations);
    m_pStations->clear();
    m_pNodes->clear();
    m_strNode.clear();
    m_mapPrevCounters.clear();   // 20260904 ZJH 旧方案各工位的增量比对基线全部作废，换了方案后从零重新累计

    for (const QString& strStation : lstStations) {
        auto* pItem = new QListWidgetItem(m_pStations);       // 追加到 m_pStations 末尾
        pItem->setData(Qt::UserRole, strStation);              // 存原始名字，供 findItemByName 反查
    }
    for (const QString& strStation : lstStations) {
        // 20260904 ZJH 零计数占位：复用 setStationState 同一套配色/格式化规则（nRuns==0 分支天然给灰色 + "0/0"
        // 文本），不用在这里再写一遍格式拼接。此刻列表项已经建好（Qt::UserRole 已设），findItemByName 找得到，
        // 顺带把这个工位的基线快照记进 m_mapPrevCounters，供第一条真实记录到达时比较增量
        setStationState(strStation, StationCounters(), false);
    }

    if (lstStations.isEmpty()) {
        m_strStation.clear();   // 20260904 ZJH 空方案：没有工位可选，currentStation() 明确返回空串
        return;                 // 没有"第一项"，不发 stationSelected
    }
    m_pStations->setCurrentRow(0);            // 仍在 blocker 作用域内，不会触发上面的 lambda
    m_strStation = lstStations.first();
    emit stationSelected(m_strStation);       // 20260904 ZJH 显式补发：等价于"选中第一项"这件事真正发生时该发的信号
}

void RailBar::setStationState(const QString& strStation, const StationCounters& counters, bool bLastOk) {
    QListWidgetItem* pItem = findItemByName(m_pStations, strStation);
    if (!pItem) return;   // 20260904 ZJH 不在当前工位列表里（方案已经换过、或调用方传错名字）：不静默插入新行，直接忽略

    // 20260904 ZJH 上一次看到的这个工位的快照；QMap 查不到键时 value() 返回默认构造（全零），当成"从未见过"
    const StationCounters prevCounters = m_mapPrevCounters.value(strStation);
    QColor colorFg;
    if (counters.nRuns == 0) {
        colorFg = QColor(160, 160, 160);   // 灰：这个工位还一条记录都没有
    } else if (counters.nAborted > prevCounters.nAborted || counters.nTimeouts > prevCounters.nTimeouts) {
        // 20260904 ZJH 黄：本次快照比上一次多出了超时或中止计数——说明最近发生的是超时/中止而不是单纯判定 NG。
        // StationCounters 只有累计数、没有"最近一条到底是什么状态"这个字段，只能靠跟上一次快照的差值近似判断
        colorFg = QColor(210, 160, 0);
    } else if (bLastOk) {
        colorFg = QColor(0, 150, 0);       // 绿：最近一条通过，且这次没有新增超时/中止
    } else {
        colorFg = QColor(200, 0, 0);       // 红：最近一条不通过，但不是刚发生的超时或中止——普通判定 NG 或 Failed
    }
    m_mapPrevCounters[strStation] = counters;   // 更新快照，供下一次调用比较增量

    // 20260904 ZJH 圆点用文本前缀「●」而不是图标：setForeground 给整个 item 的文字（含前缀）统一上色，简单、省一次绘制
    const QString strText = QStringLiteral("● %1  %2/%3").arg(strStation).arg(counters.nPass).arg(counters.nRuns);
    pItem->setText(strText);
    pItem->setForeground(colorFg);
    pItem->setToolTip(strText);   // 20260904 ZJH 名字可能被 150px 窄栏截断，悬停给完整文字（design §6.1「悬停显示名字」）
}

void RailBar::setNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes) {
    if (strStation != m_strStation) return;   // 20260904 ZJH 简报明确：只在这批数据是"当前选中工位"的时候才更新，别的工位的数据直接丢弃

    const QString strPrevNode = m_strNode;    // 20260904 ZJH 重建前记下选中节点名：QListWidgetItem 指针本身会随 clear() 失效，只有名字能带过重建
    const QSignalBlocker blocker(m_pNodes);   // 下面这些程序化操作不当"用户点选"处理，理由同 setStations
    m_pNodes->clear();
    for (const vision::NodeBrief& node : vecNodes) {
        auto* pItem = new QListWidgetItem(m_pNodes);
        pItem->setData(Qt::UserRole, node.strNode);   // 存原始节点名，供 findItemByName 反查

        // 20260904 ZJH 节点圆点着色：不能只看 status——「跑通了但判 NG」的 status 也是 Ok，必须看 bOk（终审 I3）
        QColor colorFg;
        if (node.status != abi::ToolStatus::Ok) {
            // 20260904 ZJH status 非 Ok：Timeout 单独给黄，其余失败状态（NotFound/BadInput/ConfigError/Failed/Aborted）统一给红
            colorFg = (node.status == abi::ToolStatus::Timeout) ? QColor(210, 160, 0) : QColor(200, 0, 0);
        } else {
            colorFg = node.bOk ? QColor(0, 150, 0) : QColor(200, 0, 0);   // status 是 Ok：再看 bOk 才能分清"合格"还是"跑通了但 NG"
        }
        // 20260904 ZJH nUs 是微秒，除 1000.0 转毫秒、保留 1 位小数，格式对齐简报给的示例「12.3 ms」
        const QString strText = QStringLiteral("● %1  %2 ms").arg(node.strNode).arg(node.nUs / 1000.0, 0, 'f', 1);
        pItem->setText(strText);
        pItem->setForeground(colorFg);
        pItem->setToolTip(strText);   // 悬停给完整文字，理由同 setStationState
    }

    // 20260904 ZJH 按名字找回原来选中的节点：这一批 vecNodes 可能因为上一轮流程中止而比之前少几个节点，
    // 原来选中的节点未必还在
    QListWidgetItem* pRestored = strPrevNode.isEmpty() ? nullptr : findItemByName(m_pNodes, strPrevNode);
    if (pRestored) {
        m_pNodes->setCurrentItem(pRestored);   // 信号仍被阻塞，不会误触发上面注册的槽
        return;                                // m_strNode 不用变，还是 strPrevNode 这个名字
    }
    m_pNodes->setCurrentRow(-1);
    const bool bHadSelection = !strPrevNode.isEmpty();
    m_strNode.clear();
    // 20260904 ZJH 只有"原来确实选中了某个节点、这次却找不到了"才通知外部（比如上一轮中止，流程没跑到它）；
    // 原本就没选中任何节点时不要每 100 ms 刷新一次就空发一次信号——下游 MainWindow 会跟着做一次没必要的收起动作
    if (bHadSelection) emit nodeSelected(m_strStation, QString());
}

}
