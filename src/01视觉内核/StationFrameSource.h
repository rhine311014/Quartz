#pragma once
#include "Station.h"
#include <QString>

namespace quartz::vision {

// 20260909 ZJH U1-e A（设计 §3.1）：一个工位的图**到底从哪来**，唯一的判定处。
// 用户实测提的问题是「模拟相机为什么会常驻？不应该按照我配置的流程走吗」——U1-d 给图像源节点加了「来源」
// 之后，"图从哪来"事实上有了两套说法：装配器按方案的 cameras 段开相机当节拍，流程里的图像源节点又自己去读盘
// 上的图。两套重叠的后果就是模拟相机白跑（开着、取着流、占着池块），而它出的像素在文件来源下一个字节都不会被用。
// 本函数把「以流程里的图像源节点为准」这条规则写死在一处：装配器（要不要建相机、要不要建节拍器）与运行画面
// （相机 chip 该显示什么）都只问它，谁也不再自己去解析 params 里的键名——两处各解析一份，改一处漏一处时
// 表现是"界面说不开相机、装配器却照开"，这种自相矛盾在现场最难查
enum class FrameSourceKind {
    Camera,   // 相机采集（含模拟相机）：与 U1-e 之前完全一致
    File,     // 单张图片：工位不开相机，节拍由 FrameClock 给
    Folder,   // 图片文件夹回放：同上
    Tick      // 20261010 ZJH Q1 装配工位（设计 2026-10-10-quartz-q1-assembly-engine-design 裁定 Q1-a）：不取图，节拍器出没有像素的帧，一次触发跑一轮
};

struct StationFrameSource {
    FrameSourceKind kind = FrameSourceKind::Camera;   // 缺省相机采集——没有图像源节点的工位、老方案都走这一支
    QString         strNode;                          // 认定来源的那个图像源节点名（日志/界面点名用；Camera 时是第一个图像源节点名或空）
    double          dFps = 10.0;                      // 文件/文件夹来源时内部节拍器的出帧频率；Camera 时无意义
};

// 20260909 ZJH 找**第一个** type=="ImageSource" 的节点：params.source ∈ {"file","folder"} → File/Folder，
// fps 取 params.fps（缺省 10，越界钳进图像源参数声明的 [0.1,200]）；其余情况（没有图像源节点、source 缺键、
// source=="camera"）一律 Camera。取第一个而不是遍历全部：一个工位的流程里图像源节点通常只有一个，真有多个时
// 「谁给节拍」也只能有一个答案，取拓扑上最靠前的那个（nodes 的存储顺序即方案文件里的书写顺序）最符合直觉
StationFrameSource frameSourceOf(const StationDef& def);

// 20261026 ZJH P2-c1 评审 I1：一次触发要戳的相机——相机来源的工位：工位相机去空、去重（同名两次只算一台）；多帧采集（一台拍 N 步）只有第一台；
// 文件 / 文件夹 / 装配节拍来源：空。两台及以上 = 多相机凑组的工位：工位运行器按它凑组、装配器一下戳全部、体检与单次运行按整张表戳——
// 原来各处各认「第一台」，多相机工位走那些路必超时（缺第二台）
QStringList stationTriggerCameras(const StationDef& def);

// 20261111 ZJH 多图像源（文件 / 文件夹）工位的「路」：非装配工位、来源是文件 / 文件夹（frameSourceOf）、流程里启用的文件 / 文件夹图像源节点 ≥ 2 个时，
// 按流程顺序（flow.nodes 存放顺序，不是节点名排序）交回这些节点名；否则交空表（单图像源、相机来源、装配工位、停用后只剩一个都是空）。
// 运行画面按它每一路摆一格、显示帧按它把各路的图挂进主帧的同组帧；单图像源与相机工位不走这条路
QStringList imageSourceRoutesOf(const StationDef& def);
// 20261111 ZJH 混合工位的「读盘路」：非装配工位、来源是相机（frameSourceOf 判 Camera）且工位有相机（stationTriggerCameras 非空）时，按流程顺序（flow.nodes 存放顺序）交回
// 启用着的 file / folder 图像源节点名（≥1 条就交，相机路已占一格、读盘路各再占一格）；其余情况（纯相机、纯读盘、单图像源、停用的读盘源、对位 / 装配工位）交空表。
// 与 imageSourceRoutesOf 互斥（来源是文件时本函数交空）。运行画面按它给读盘路各摆一格、显示帧按它把读盘图挂进相机主帧的同组帧、存图按它把读盘路存进回放子树
QStringList diskRoutesOfCameraStation(const StationDef& def);
// 20261111 ZJH 流程里启用着的图像源节点名（流程存放顺序，不分来源种类）。第一个就是「第一路」：运行画面的路（imageSourceRoutesOf）、编辑器调机图的第一路、
// 本地试跑里吃主钉帧的那个图像源都按它认——停用的图像源不算，免得第一个图像源停用后各处对第一路的认法对不上
QStringList enabledImageSourcesOf(const Flow& flow);
// 20261111 ZJH 上面 frameSourceOf 的「第一个图像源」同样按它认：取第一个启用着的，一个都没启用才退回第一个图像源（老口径）
// 20261111 ZJH 路的帧标签：显示帧上 Frame::strCamera 写成它，网格按它认「这一帧是哪一路」（节点名前面加 @route/，不会与相机名撞）
QString routeFrameTag(const QString& strNode);
// 20261111 ZJH 是不是路的帧标签
bool isRouteFrameTag(const QString& strTag);
// 20261111 ZJH 路的帧标签 → 图像源节点名（routeFrameTag 的反函数）；不是路标签（相机名）原样交回。历史面板给各路标角标用
QString routeNodeOfFrameTag(const QString& strTag);

}
