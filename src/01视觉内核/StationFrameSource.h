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

}
