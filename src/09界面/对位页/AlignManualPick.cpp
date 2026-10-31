// 20261007 ZJH BetterVision 对位复刻 P2-5b：运行画面就地手动选点的纯逻辑（说明见 AlignManualPick.h）
#include "AlignManualPick.h"

#include <QCoreApplication>   // QCoreApplication::translate：提示文字

namespace quartz::ui {

// 20261031 ZJH 手动选点提示条的标题：工位、位置、目标还是对象，知道品种时带上
QString alignManualPickTitle(const AlignManualPickPrompt& p) {
    // 20261031 ZJH Mark 类别：1 为对象，其余为目标
    const QString strKind = p.nMarkType == 1 ? QCoreApplication::translate("quartz::ui::AlignManualPick", "对象")
                                             : QCoreApplication::translate("quartz::ui::AlignManualPick", "目标");   // 20261007 ZJH 0 目标 / 1 对象
    // 20261031 ZJH 「手动选点 · 工位 位置 号 类别」
    QString strText = QCoreApplication::translate("quartz::ui::AlignManualPick", "手动选点 · %1 位置 %2 %3")
                          .arg(p.strWorkstation).arg(p.nPosition + 1).arg(strKind);   // 20261007 ZJH 工位、位置（1 起）、类别
    // 20261007 ZJH 知道品种就带上（BV 对话框标题里有品种）
    if (p.nProduct >= 0) {
        strText += QCoreApplication::translate("quartz::ui::AlignManualPick", "（品种 %1）").arg(p.nProduct + 1);  // 20261031 ZJH 品种号从 1 起显示
    }
    return strText;   // 20261007 ZJH 交回
}

// 20261031 ZJH 倒计时文字，按秒向上取整
QString alignManualPickRemainText(int nRemainMs) {
    const int nSec = nRemainMs <= 0 ? 0 : (nRemainMs + 999) / 1000;   // 20261007 ZJH 向上取整到秒（还剩 0.2 s 也显示 1 s，到 0 才收）
    return QCoreApplication::translate("quartz::ui::AlignManualPick", "剩 %1 s").arg(nSec);   // 20261007 ZJH 交回
}

// 20261031 ZJH 新的选点请求排到队尾，同号重复到达的忽略
void AlignManualPickQueue::push(const AlignManualPickPrompt& p, qint64 nNowMs) {
    // 20261007 ZJH 同号重复到达：忽略（投递重放之类）
    for (const Item& it : m_vecItems) {
        if (it.prompt.nId == p.nId) return;  // 20261031 ZJH 已经在队里，不再排
    }
    Item it;                    // 20261007 ZJH 新的一项
    it.prompt = p;              // 20261007 ZJH 请求
    it.nArrivedMs = nNowMs;     // 20261007 ZJH 到达时刻（倒计时从这里算）
    m_vecItems.push_back(it);   // 20261007 ZJH 排到队尾
}

// 20261031 ZJH 引擎撤回一次请求：出队，交回撤的是不是队头
bool AlignManualPickQueue::withdraw(quint64 nId) {
    // 20261007 ZJH 逐项找这个号
    for (int i = 0; i < m_vecItems.size(); ++i) {
        if (m_vecItems.at(i).prompt.nId == nId) {  // 20261031 ZJH 找到这个号
            m_vecItems.removeAt(i);   // 20261007 ZJH 出队（不回答：引擎已经不等了）
            return i == 0;            // 20261007 ZJH 撤的是不是队头
        }
    }
    return false;   // 20261007 ZJH 不在队里
}

// 20261031 ZJH 队头的请求，队空为空
const AlignManualPickPrompt* AlignManualPickQueue::current() const {
    return m_vecItems.isEmpty() ? nullptr : &m_vecItems.first().prompt;   // 20261007 ZJH 队头
}

// 20261031 ZJH 某一项还剩多少毫秒，可为负
int AlignManualPickQueue::remainOf(const Item& it, qint64 nNowMs) {
    const qint64 nLeft = static_cast<qint64>(it.prompt.nTimeoutMs) - (nNowMs - it.nArrivedMs);   // 20261007 ZJH 上限 − 已过
    return static_cast<int>(nLeft);   // 20261007 ZJH 上限 ≤ 10 min，收窄安全
}

// 20261031 ZJH 队头还剩多少毫秒，不报负数
int AlignManualPickQueue::remainingMs(qint64 nNowMs) const {
    if (m_vecItems.isEmpty()) return 0;                   // 20261007 ZJH 没有队头
    const int n = remainOf(m_vecItems.first(), nNowMs);   // 20261007 ZJH 队头的
    return n < 0 ? 0 : n;                                 // 20261007 ZJH 不报负数
}

// 20261031 ZJH 把已到期的各项出队，按没选成回答
QVector<AlignManualPickAnswer> AlignManualPickQueue::expire(qint64 nNowMs) {
    QVector<AlignManualPickAnswer> vec;   // 20261007 ZJH 到期的回答
    // 20261007 ZJH 逐项看（不只队头：排在后面的也在走表，引擎那边同样会到点撤销）；出队的不前进下标
    for (int i = 0; i < m_vecItems.size();) {
        if (remainOf(m_vecItems.at(i), nNowMs) > 0) {   // 20261007 ZJH 还没到
            ++i;                                          // 20261007 ZJH 看下一项
            continue;
        }
        AlignManualPickAnswer a;                          // 20261007 ZJH 到期 = 没选成（点过也一样：没确认就不算）
        a.nId = m_vecItems.at(i).prompt.nId;              // 20261007 ZJH 哪一次
        vec.push_back(a);                                 // 20261007 ZJH 收下
        m_vecItems.removeAt(i);                           // 20261007 ZJH 出队（提示条不留）
    }
    return vec;   // 20261007 ZJH 交回
}

// 20261031 ZJH 记下用户在队头那次请求上点的位置与那一帧的尺寸、时刻，队空返回假
bool AlignManualPickQueue::setPoint(double dX, double dY, int nFrameWidth, int nFrameHeight, qint64 nFrameTsUs) {
    if (m_vecItems.isEmpty()) return false;   // 20261007 ZJH 没有队头
    Item& it = m_vecItems.first();            // 20261007 ZJH 队头
    it.bPoint = true;                         // 20261007 ZJH 点过了
    it.dX = dX;                               // 20261007 ZJH 列
    it.dY = dY;                               // 20261007 ZJH 行
    it.nFrameWidth = nFrameWidth;             // 20261007 ZJH 那一帧的宽
    it.nFrameHeight = nFrameHeight;           // 20261007 ZJH 那一帧的高
    it.nFrameTsUs = nFrameTsUs;               // 20261007 ZJH P2-5b 评审 M1：那一帧的采集时刻
    return true;                              // 20261007 ZJH 成功
}

// 20261031 ZJH 清掉队头已点的位置
void AlignManualPickQueue::clearPoint() {
    if (m_vecItems.isEmpty()) return;         // 20261007 ZJH 没有队头
    Item& it = m_vecItems.first();            // 20261007 ZJH 队头
    it.bPoint = false;                        // 20261007 ZJH 没点过了
    it.dX = 0.0;                              // 20261007 ZJH 清列
    it.dY = 0.0;                              // 20261007 ZJH 清行
    it.nFrameWidth = 0;                       // 20261007 ZJH 清宽
    it.nFrameHeight = 0;                      // 20261007 ZJH 清高
    it.nFrameTsUs = 0;                        // 20261007 ZJH 清帧时刻
}

// 20261031 ZJH 队头是否已点过位置
bool AlignManualPickQueue::hasPoint() const {
    return !m_vecItems.isEmpty() && m_vecItems.first().bPoint;   // 20261007 ZJH 队头点过
}

// 20261031 ZJH 队头点的位置，没点过返回零点
QPointF AlignManualPickQueue::point() const {
    if (!hasPoint()) return QPointF();                                       // 20261007 ZJH 没点过
    return QPointF(m_vecItems.first().dX, m_vecItems.first().dY);            // 20261007 ZJH 队头的点
}

// 20261031 ZJH 队头点的位置落在哪一帧上，单位微秒
qint64 AlignManualPickQueue::pointFrameTsUs() const {
    if (!hasPoint()) return 0;                                               // 20261007 ZJH 没点过
    return m_vecItems.first().nFrameTsUs;                                    // 20261007 ZJH 队头的点落在的那一帧
}

// 20261031 ZJH 确认队头：出队并交回点好的回答，没点过返回假
bool AlignManualPickQueue::confirm(AlignManualPickAnswer* pOut) {
    if (!hasPoint()) return false;                 // 20261007 ZJH 没点过不能确认
    const Item it = m_vecItems.takeFirst();        // 20261007 ZJH 出队
    AlignManualPickAnswer a;                       // 20261007 ZJH 回答
    a.nId = it.prompt.nId;                         // 20261007 ZJH 哪一次
    a.bPicked = true;                              // 20261007 ZJH 点好了
    a.dX = it.dX;                                  // 20261007 ZJH 列
    a.dY = it.dY;                                  // 20261007 ZJH 行
    a.nFrameWidth = it.nFrameWidth;                // 20261007 ZJH 那一帧的宽
    a.nFrameHeight = it.nFrameHeight;              // 20261007 ZJH 那一帧的高
    a.nFrameTsUs = it.nFrameTsUs;                  // 20261007 ZJH P2-5b 评审 M1：点在哪一帧上（组合根核对）
    if (pOut) *pOut = a;                           // 20261007 ZJH 交出
    return true;                                   // 20261007 ZJH 成功
}

// 20261031 ZJH 放弃队头：出队并交回没选成的回答，队空返回假
bool AlignManualPickQueue::abandon(AlignManualPickAnswer* pOut) {
    if (m_vecItems.isEmpty()) return false;        // 20261007 ZJH 没有队头
    AlignManualPickAnswer a;                       // 20261007 ZJH 放弃
    a.nId = m_vecItems.takeFirst().prompt.nId;     // 20261007 ZJH 出队
    if (pOut) *pOut = a;                           // 20261007 ZJH 交出
    return true;                                   // 20261007 ZJH 成功
}

// 20261031 ZJH 全部放弃：每一项都按没选成回答并清空队列
QVector<AlignManualPickAnswer> AlignManualPickQueue::abandonAll() {
    QVector<AlignManualPickAnswer> vec;            // 20261007 ZJH 回答
    // 20261007 ZJH 每一个都按放弃回答
    for (const Item& it : m_vecItems) {
        AlignManualPickAnswer a;                   // 20261007 ZJH 放弃
        a.nId = it.prompt.nId;                     // 20261007 ZJH 哪一次
        vec.push_back(a);                          // 20261007 ZJH 收下
    }
    m_vecItems.clear();                            // 20261007 ZJH 清空
    return vec;                                    // 20261007 ZJH 交回
}

}  // namespace quartz::ui
