// 20260915 ZJH M8-T3 第二刀：见 StationPager.h 头注
#include "StationPager.h"

#include <algorithm>

namespace quartz::ui {

int pageCountFor(int nStations) {
    if (nStations <= kStationsPerPage) return 1;   // 0 个工位也算一页（空网格），调用方不必判 0
    return (nStations + kStationsPerPage - 1) / kStationsPerPage;
}

int pageOfIndex(int nIndex) {
    return nIndex < 0 ? 0 : nIndex / kStationsPerPage;
}

int clampPage(int nPage, int nStations) {
    return std::clamp(nPage, 0, pageCountFor(nStations) - 1);
}

QStringList stationsOnPage(const QStringList& lst, int nPage) {
    if (nPage < 0) return QStringList();
    const int nFrom = nPage * kStationsPerPage;
    if (nFrom >= lst.size()) return QStringList();
    return lst.mid(nFrom, kStationsPerPage);
}

QString pageLabel(int nPage, int nPageCount) {
    return QStringLiteral("第 %1 / %2 页").arg(nPage + 1).arg(std::max(nPageCount, 1));
}

}
