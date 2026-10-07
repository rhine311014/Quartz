#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：运行画面「就地手动选点」的纯逻辑（不含 QWidget，测试进程里直接驱动）。
//
// 规格：04 §4.6、08 UI-36、10 章 S-HSK-12 / QU-10 / X-66；用户界面规矩（09-30「主界面就地做、不弹窗」）。
// BV 逐个失败位置弹模态框（同步阻塞工作线程、没有超时）；Quartz 在运行画面该位置那一格的图上点：顶部提示条说明点哪个位置的什么 Mark、
// 倒计时（引擎的上限，QU-10 缺省 60 s），点一下落十字、可再点改，「确认」交出、「放弃」整体失败。
// 几个 BV 工位同时要人点时排队，一次只摆一个（队头）；每个请求的倒计时从**到达**算起（引擎从发起就开始计时，排在后面的也在走表）。
// 三种收场都回到「没选成」：放弃、倒计时到期（本层出队并回答放弃，不留悬空的提示条）、引擎撤销（超时 / 停止运行：直接出队，不回答）。
// 点的坐标是画面那一帧的原图像素（x 列、y 行），连同那一帧的宽高交出——换算到定位节点坐标系（取图变换之后，R-119）在组合根做。
// 20261007 ZJH P2-5b 评审 M1：还交出那一帧的采集时刻——只有点在定位失败那一帧上才算数（运行画面「确认」按它亮灭，组合根再核一遍）。
// ============================================================================
#include "AlignHooks.h"   // AlignManualPickPrompt / AlignManualPickAnswer

#include <QPointF>   // 点
#include <QString>   // 提示文字
#include <QVector>   // 队列

namespace quartz::ui {

// 20261007 ZJH 提示条标题：「手动选点 · WS0 位置 1 目标（品种 2）」
QString alignManualPickTitle(const AlignManualPickPrompt& p);
// 20261007 ZJH 剩余时间的文字：「剩 58 s」（向上取整到秒，不显示负数）
QString alignManualPickRemainText(int nRemainMs);

class AlignManualPickQueue {
public:
    // 20261007 ZJH 来一次请求（nNowMs = 到达时刻，单调毫秒）。同号重复到达忽略
    void push(const AlignManualPickPrompt& p, qint64 nNowMs);
    // 20261007 ZJH 引擎撤销（超时 / 停止）：出队、不回答。返回真 = 撤的是队头（界面要换下一个或收起提示条）
    bool withdraw(quint64 nId);
    bool hasCurrent() const { return !m_vecItems.isEmpty(); }   // 20261007 ZJH 有没有要摆的
    const AlignManualPickPrompt* current() const;               // 20261007 ZJH 队头（没有空指针）
    int size() const { return static_cast<int>(m_vecItems.size()); }   // 20261007 ZJH 排着几个
    // 20261007 ZJH 队头还剩多少毫秒（≥0；没有队头 0）
    int remainingMs(qint64 nNowMs) const;
    // 20261007 ZJH 到期的（剩余 ≤0，不只是队头）全部出队，交回对它们的「放弃」回答（调用方转给组合根）
    QVector<AlignManualPickAnswer> expire(qint64 nNowMs);
    // 20261007 ZJH 队头落点（原图像素 + 那一帧的宽高与采集时刻）。没有队头返回假
    bool setPoint(double dX, double dY, int nFrameWidth, int nFrameHeight, qint64 nFrameTsUs = 0);
    // 20261007 ZJH P2-5b 评审 M1：去掉队头的点（定位失败那一帧刚到、旧帧上点的不算了）。没有队头 / 没点过什么都不做
    void clearPoint();
    bool hasPoint() const;                                      // 20261007 ZJH 队头点过没有
    QPointF point() const;                                      // 20261007 ZJH 队头的点（没点过 (0,0)）
    qint64 pointFrameTsUs() const;                              // 20261007 ZJH P2-5b 评审 M1：队头的点落在哪一帧上（采集时刻；没点过 0）
    // 20261007 ZJH 确认：队头点过 → 交出「点好」并出队；没点过返回假（确认按钮此时是灰的）
    bool confirm(AlignManualPickAnswer* pOut);
    // 20261007 ZJH 放弃：队头 → 交出「放弃」并出队；没有队头返回假
    bool abandon(AlignManualPickAnswer* pOut);
    // 20261007 ZJH 全部放弃（窗口关闭时）：交回每一个的放弃回答并清空
    QVector<AlignManualPickAnswer> abandonAll();

private:
    // 20261007 ZJH 队里的一项
    struct Item {
        AlignManualPickPrompt prompt;   // 20261007 ZJH 请求
        qint64 nArrivedMs = 0;          // 20261007 ZJH 到达时刻
        bool bPoint = false;            // 20261007 ZJH 点过没有
        double dX = 0.0;                // 20261007 ZJH 点（原图列）
        double dY = 0.0;                // 20261007 ZJH 点（原图行）
        int nFrameWidth = 0;            // 20261007 ZJH 点时那一帧的宽
        int nFrameHeight = 0;           // 20261007 ZJH 点时那一帧的高
        qint64 nFrameTsUs = 0;          // 20261007 ZJH P2-5b 评审 M1：点时那一帧的采集时刻（回答带着，组合根核对）
    };
    static int remainOf(const Item& it, qint64 nNowMs);   // 20261007 ZJH 一项的剩余毫秒（可为负）
    QVector<Item> m_vecItems;                             // 20261007 ZJH 先到先摆
};

}  // namespace quartz::ui
