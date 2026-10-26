#pragma once
// 20261026 ZJH P2-e2（设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-6）：生产网格的格子规划——
// 一个工位不一定只占一格：多相机检测工位每台相机一格（第一台的格子键仍是工位名，第二台起键「工位 · 相机」），各画各的帧、
// 只叠读那台相机的节点的图元。纯数据 + 纯函数（不认识控件），StationGrid 按它建格子、RunWindow 按它把一条记录拆给几格
#include "RecordView.h"   // 20261026 ZJH recordViewForTile 的参数与返回类型
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::vision {
class Solution;      // 20261026 ZJH 前置声明：planGridTiles 只读方案
struct StationDef;   // 20261026 ZJH 前置声明
class ToolRegistry;  // 20261026 ZJH 前置声明：overlayCameraOf 核上游出不出图
}

namespace quartz::ui {

// 20261026 ZJH 网格里的一格
struct GridTile {
    QString strKey;       // 20261026 ZJH 格子键（StationGrid 按它存格子；单相机工位与多相机工位的第一格 = 工位名）
    QString strStation;   // 20261026 ZJH 这一格归哪个工位（点它选中这个工位；这个工位的记录送进来）
    QString strCamera;    // 20261026 ZJH 画哪台相机的帧：空 = 记录的主帧（单相机工位、多相机工位的第一格）
    QString strHeader;    // 20261026 ZJH 标题条格子键后面那一段（触发方式；多相机工位的第一格前面加相机名）
};
// 20261026 ZJH 四项都一样才算同一格（refreshGridTiles 比对规划变没变、用例比对）
inline bool operator==(const GridTile& a, const GridTile& b) {
    return a.strKey == b.strKey && a.strStation == b.strStation && a.strCamera == b.strCamera && a.strHeader == b.strHeader;
}

// 20261026 ZJH 方案 → 网格的格子：本机执行、有图的工位（装配工位、记录工位不摆，同 asmGridShowsStation），方案顺序；
// 多相机检测工位（stationTriggerCameras 两台及以上）每台一格、挨着摆（副格键撞上已有工位名的不摆、记日志）。fnTrigger 给触发方式的文字（界面的口径，用例可换）
QVector<GridTile> planGridTiles(const vision::Solution& sol, const std::function<QString(const vision::StationDef&)>& fnTrigger);

// 20261026 ZJH 多相机工位里每个节点的图元画在哪台相机的格上：读图的节点 = 读的第一台相机（imageCamerasOf 的头一个）；
// 不读图的节点跟它引用的节点走（几何计算、位置修正、像素转物理…：图元按取数那台的坐标画；评审 I4）；找不到相机的不在表里 = 画在第一格。
// 单相机工位交回空表（一格画全部）
QHash<QString, QString> overlayCameraOf(const vision::StationDef& st, const vision::ToolRegistry& registry);

// 20261026 ZJH 一条记录拆给某一格。lstCameras = 工位一次触发的相机表（stationTriggerCameras；第一台 = 主帧那台）。
// tile.strCamera 空 = 主帧 + 主格的图元（mapNodeCam 里画在别的格子那几台以外的：第一台的、不读图的、相机名配错的）；
// 不空 = 同组里那台相机的帧（显示出口缩过的优先，见 RecordView::vecPeers；没缩过的从主帧的同组帧里找）+ 读那台的节点的图元。
// 这一轮没有那台的帧（缺帧判 NG 的那条）→ 帧与缩图都空，格子只更新判定与件号。mapNodeCam 空 = 不拆图元（单相机工位原样）
RecordView recordViewForTile(const RecordView& v, const GridTile& tile, const QStringList& lstCameras, const QHash<QString, QString>& mapNodeCam);

}   // namespace quartz::ui
