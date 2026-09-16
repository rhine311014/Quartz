#pragma once
// 20260915 ZJH M8-T3 第二刀（缺口存档 U-15「多工位 >9」）：分页的纯逻辑。9 格一页（GridShape 封顶 3×3），
// 第 10 个工位起翻页。
// 为什么分页不滚动：滚动会让部分格子只露一半，而格子里是实时画面——半格画面既看不清，现场还会以为软件显示坏了。
// 分页每一页都是完整的网格；翻页除了按钮，还由"左栏点工位"自动带过去（点第 11 个工位，画面就翻到第二页）。
// 纯函数、不依赖 Qt 部件，StationGrid 按这里的结果决定这一页铺哪几个工位
#include <QString>
#include <QStringList>

namespace quartz::ui {

constexpr int kStationsPerPage = 9;

int pageCountFor(int nStations);                              // 0..9 → 1；10..18 → 2；…（恒 ≥ 1）
int pageOfIndex(int nIndex);                                  // 工位下标 → 页号（负下标按 0）
int clampPage(int nPage, int nStations);                      // 夹进 [0, pageCount-1]
QStringList stationsOnPage(const QStringList& lst, int nPage);   // 这一页的工位（越界页返回空表）
QString pageLabel(int nPage, int nPageCount);                 // 「第 2 / 3 页」（页号从 1 起显示）

}
