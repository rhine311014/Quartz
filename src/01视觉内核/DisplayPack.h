#pragma once
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolStatus.h"
#include <QString>
#include <QVector>

namespace quartz::vision {

// 20260903 ZJH 左栏圆点用的节点摘要：名字、状态、耗时（来自 RunReport）
struct NodeBrief {
    QString         strNode;
    abi::ToolStatus status = abi::ToolStatus::Ok;
    qint64          nUs = 0;
};

// 20260903 ZJH 显示包（S1 设计 §5.2）：一次运行给界面看的全部非像素内容。像素不在这里——帧本身随 RunRecord::pFrame 走，
// 界面直接把 HImage 交给 HALCON 窗口（用户决策 6）。按拓扑序打包，每项带 strNode，界面可按选中节点过滤。
// 工位线程建、之后只读，所以不加锁；用 shared_ptr<const> 传，桥与节流器零拷贝
struct DisplayPack {
    QVector<abi::OverlayItem> overlays;
    QVector<abi::CheckItem>   items;
    QVector<NodeBrief>        nodes;
    bool                      bOk = false;   // 工位结果：有判定节点取它的 ok，否则各节点 ok 的 AND
};

}
