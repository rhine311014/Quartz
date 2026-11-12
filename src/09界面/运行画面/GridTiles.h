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
    // 20261026 ZJH P2-e2b 装配按相机合格：同一台相机的几个位置工位一格（键 = 第一个不是标定点的位置工位）
    QStringList lstAlias;                    // 20261026 ZJH 别的工位的记录也送这一格（同一台相机的其余位置工位、标定点）
    QString strTitle;                        // 20261026 ZJH 不空 = 标题条整句（合格格还没来帧时）；空 = 「键 · strHeader」
    QHash<QString, QString> mapFrameTitle;   // 20261026 ZJH 合格格：这一帧是哪个位置工位的 → 标题条整句（这一帧是哪个位置 · 看哪个 Mark）
};
// 20261026 ZJH 七项都一样才算同一格（refreshGridTiles 比对规划变没变、用例比对）
inline bool operator==(const GridTile& a, const GridTile& b) {
    return a.strKey == b.strKey && a.strStation == b.strStation && a.strCamera == b.strCamera && a.strHeader == b.strHeader
           && a.lstAlias == b.lstAlias && a.strTitle == b.strTitle && a.mapFrameTitle == b.mapFrameTitle;   // 20261026 ZJH P2-e2b 合格格的三项也比
}

// 20261026 ZJH 方案 → 网格的格子：本机执行、有图的工位（装配工位、记录工位不摆，同 asmGridShowsStation），方案顺序；
// 多相机检测工位（stationTriggerCameras 两台及以上）每台一格、挨着摆（副格键撞上已有工位名的不摆、记日志）。fnTrigger 给触发方式的文字（界面的口径，用例可换）。
// 20261026 ZJH P2-e2b：本机装配工位的位置工位按相机合格（相机先后与键按位置表顺序；格子摆在键那个位置工位在方案里的位置）——同一台相机的几个位置一格，
// 键 = 第一个不是标定点的位置工位，其余的（含标定点）记成别名、记录送进这一格（归别的装配工位的位置工位不并）；标定点不单占格，那台相机只有标定点时才给它一格
// （不然标定走位时看不到图）。装配定义读不出的照旧一个位置工位一格
// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源，diskRoutesOfCameraStation）：相机格后面每条读盘路再摆一格（单相机工位也摆）——键「工位 · 节点名」、相机字段放路标签（routeFrameTag）、
// strTitle 整句「工位 · 读盘 · <图像源 camera 参数> · 节点名 · 触发」（camera 参数为空时省掉那一段；不只写相机名，免得和那台相机的实时格重名）、strHeader「读盘 · 触发」（弹窗标题用）
QVector<GridTile> planGridTiles(const vision::Solution& sol, const std::function<QString(const vision::StationDef&)>& fnTrigger);

// 20261111 ZJH 混合工位里读盘路的名字：「读盘 · <图像源 camera 参数> · 节点名」，camera 参数（这些盘上的图是哪台相机拍的，与标定同一个字段）为空时「读盘 · 节点名」。
// 网格里读盘格的标题与历史面板里读盘路的角标都用它，两处写法一致；不只写相机名（会和那台相机的实时格 / 角标重名）。「读盘」走翻译
QString diskRouteLabel(const vision::StationDef& st, const QString& strNode);

// 20261026 ZJH 多相机工位里每个节点的图元画在哪台相机的格上：读图的节点 = 读的第一台相机（imageCamerasOf 的头一个）；
// 不读图的节点跟它引用的节点走（几何计算、位置修正、像素转物理…：图元按取数那台的坐标画；评审 I4）；找不到相机的不在表里 = 画在第一格。
// 单相机工位交回空表（一格画全部）
QHash<QString, QString> overlayCameraOf(const vision::StationDef& st, const vision::ToolRegistry& registry);

// 20261111 ZJH 多图像源（文件 / 文件夹）工位的「路」推广相机：一个工位的几格各画哪个「相机」（recordViewForTile 的 lstCameras）。
// 相机工位（两台及以上）= stationTriggerCameras 原样；文件 / 文件夹多源工位 = 各路的帧标签（routeFrameTag，流程顺序）；其余空表。
// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：相机表后面接各读盘路的帧标签（单相机工位也交「相机 + 路标签」，两路及以上就分格）
QStringList tileRoutesOf(const vision::StationDef& st);
// 20261111 ZJH 同上，节点 → 图元画在哪一格：相机工位原样走 overlayCameraOf；文件 / 文件夹多源工位按节点所属那一路（baseSourceNode 上游查找）给路的帧标签，
// 所属图像源不在路里（停用的、相机来源的）不收 = 画在第一格。
// 20261111 ZJH 混合工位：相机路的节点照 overlayCameraOf（单相机的不在表里 = 画在主格），挂在读盘图像源下面的节点（baseSourceNode）记它的路标签——图元只画在本路那一格
QHash<QString, QString> overlayRouteOf(const vision::StationDef& st, const vision::ToolRegistry& registry);

// 20261026 ZJH 一条记录拆给某一格。lstCameras = 工位一次触发的相机表（stationTriggerCameras；第一台 = 主帧那台）。
// tile.strCamera 空 = 主帧 + 主格的图元（mapNodeCam 里画在别的格子那几台以外的：第一台的、不读图的、相机名配错的）；
// 不空 = 同组里那台相机的帧（显示出口缩过的优先，见 RecordView::vecPeers；没缩过的从主帧的同组帧里找）+ 读那台的节点的图元。
// 这一轮没有那台的帧（缺帧判 NG 的那条）→ 帧与缩图都空，格子只更新判定与件号。mapNodeCam 空 = 不拆图元（单相机工位原样）
RecordView recordViewForTile(const RecordView& v, const GridTile& tile, const QStringList& lstCameras, const QHash<QString, QString>& mapNodeCam);

// 20261106 ZJH 现场简化 P3（用户 11-06：双位置运行时只有一个位置在显示抓取结果，另一个根本不显示）：合格格（同一台相机的几个位置一格）
// 一次只来一个位置的那一帧，原来只画它自己的结果。这里记一个位置最近一次的显示包与到达时刻
struct TileShot {
    std::shared_ptr<const vision::DisplayPack> pDisplay;   // 20261106 ZJH 那一次的显示包
    qint64 nMs = 0;                                        // 20261106 ZJH 到达时刻（毫秒）
};
// 20261106 ZJH 位置工位名里的位置名（「装配1·目标1」→「目标1」；没有「·」原样交回）
QString positionNameOf(const QString& strStation);
// 20261106 ZJH 合成合格格这一帧要画的显示包：先画同一格别的位置在 nWindowMs 之内到的结果，再画这一帧自己的（压在最上）；
// 每个位置的图元前面写一行位置名（画在它那几样图元外接框的左上角）。pOwn 空交回空；其余字段（检查项、简报、判定）照这一帧自己的
std::shared_ptr<const vision::DisplayPack> mergeTileShots(const QString& strStation, const std::shared_ptr<const vision::DisplayPack>& pOwn,
                                                          const QVector<QPair<QString, TileShot>>& vecOthers, qint64 nNowMs, qint64 nWindowMs);

}   // namespace quartz::ui
