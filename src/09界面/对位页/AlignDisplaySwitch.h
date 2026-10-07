#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：PLC 的 FCPI 切显示工位（08 UI-14、10 章 S-CMD-17、03 §2.35）在运行画面上怎么切（纯逻辑）。
//
// BV：主窗口有工位按钮（0 = 全部，k = 只看第 k 个工位）；FCPI 的 P1 = 0..4 投递「切到工位 P1」，主窗口只在索引与上次不同时才切
//（VisionASMDLG.cpp:4064-4075，「同值不重复切换」）。Quartz 的一个 BV 工位由几个位置工位（Quartz 工位）组成——「只看第 k 个 BV 工位」=
// 运行画面的工位网格只铺这个 BV 工位的位置工位（按位置号顺序，没映射工位的位置跳过）。k 按方案 align 段里 BV 工位的排列顺序数（第 k 个，1 起）。
// Q10 不扩展：上限由引擎判（QZ-20 按实际工位数），界面收到越界的值不切。
// ============================================================================
#include <QJsonObject>   // 方案 align 段
#include <QString>       // 工位标题
#include <QStringList>   // 位置工位名

namespace quartz::ui {

// 20261007 ZJH align 段里第 nIndex 个 BV 工位（1 起）的位置工位（按位置号、去重）；*pTitle（可空）= 「WS1 预对位」。nIndex 越界交回假
bool alignDisplayStationsOf(const QJsonObject& alignSegment, int nIndex, QStringList* pStations, QString* pTitle);

class AlignDisplaySwitch {
public:
    // 20261007 ZJH 收到一条 FCPI（P1 原值）：要切交回真并给出只看的工位（空 = 全部）与标题；与上次同值、或越界、或那个 BV 工位没有位置工位交回假
    bool decide(const QJsonObject& alignSegment, int nIndex, QStringList* pStations, QString* pTitle);
    // 20261007 ZJH 用户在界面上点了「显示全部」：当前索引回 0（之后 PLC 再发 0 不重复切，发 k 照切）
    void noteShowAll() { m_nLast = 0; }
    int last() const { return m_nLast; }   // 20261007 ZJH 当前显示的索引（0 = 全部）

private:
    int m_nLast = 0;   // 20261007 ZJH 当前显示的索引（BV 主窗口起来时显示全部）
};

}  // namespace quartz::ui
