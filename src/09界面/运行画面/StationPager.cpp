// 20260915 ZJH M8-T3 第二刀：见 StationPager.h 头注
#include "StationPager.h"

#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 工位数换算成页数，至少一页
int pageCountFor(int nStations) {
    if (nStations <= kStationsPerPage) return 1;   // 0 个工位也算一页（空网格），调用方不必判 0
    return (nStations + kStationsPerPage - 1) / kStationsPerPage;  // 20261031 ZJH 向上取整：不满一页的余数也占一页
}

// 20261031 ZJH 工位下标落在第几页
int pageOfIndex(int nIndex) {
    return nIndex < 0 ? 0 : nIndex / kStationsPerPage;  // 20261031 ZJH 负下标按第 0 页
}

// 20261031 ZJH 把页号夹进有效范围
int clampPage(int nPage, int nStations) {
    return std::clamp(nPage, 0, pageCountFor(nStations) - 1);  // 20261031 ZJH 下限 0，上限是最后一页
}

// 20261031 ZJH 取这一页上要铺的工位名
QStringList stationsOnPage(const QStringList& lst, int nPage) {
    if (nPage < 0) return QStringList();  // 20261031 ZJH 负页号：没有工位
    const int nFrom = nPage * kStationsPerPage;  // 20261031 ZJH 这一页第一个工位的下标
    if (nFrom >= lst.size()) return QStringList();  // 20261031 ZJH 起点已越过末尾：越界页，没有工位
    return lst.mid(nFrom, kStationsPerPage);        // 20261031 ZJH 从起点取至多一页的工位（末页可能不满）
}

// 20261031 ZJH 页码文字，页号从 1 起显示
QString pageLabel(int nPage, int nPageCount) {
    return QCoreApplication::translate("quartz::ui::StationPager", "第 %1 / %2 页").arg(nPage + 1).arg(std::max(nPageCount, 1));  // 20261031 ZJH 总页数至少按 1 显示，避免出现「第 1 / 0 页」
}

}
