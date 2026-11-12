#pragma once
#include "CheckItem.h"
#include "Frame.h"
#include "Overlay.h"
#include "ResultTable.h"
#include "SkipReason.h"   // 20260927 ZJH ④：简报带跳过原因
#include "ToolStatus.h"
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260908 ZJH U1-d Task2 Ruling1（定向复审）：改直接 include FlowEngine.h 为前置声明——本头只在 buildDisplayPack
// 的函数签名里用到 RunReport 的引用（不需要完整类型），而 FlowEngine.h 还带进 Flow.h/ITool.h/ToolRegistry.h/
// RunContext.h/LogThrottle.h 一整串，本头与它的消费方（FlowCanvas.h/RailBar.h/NodeItem.h/RecordView.h 等，均已核实
// 不直接用 RunReport/FlowEngine/ToolRegistry）都用不上这些。真正要访问 RunReport 字段的 DisplayPack.cpp 自己补
// #include "FlowEngine.h"；若日后某个消费方也需要完整类型，让那个消费方自己直接 include，不要退回本头的直接 include
struct RunReport;

// 20260903 ZJH 左栏圆点用的节点摘要：名字、状态、耗时（来自 RunReport）
// 20260904 ZJH 终审 I3：加 bOk = 这个节点**自己的判定**（结果表里的 `节点.ok`，算子没写就退回「状态 Ok 即通过」）。
// 只有 status 不够画 S1-b 的 RailBar：设计 §6.1 要「灰未跑 / 绿 Ok / 红 NG 或 Failed / 黄 Timeout」，
// 而「跑通了但判 NG」与「跑通了且合格」的 status 都是 Ok，两者只能靠 bOk 区分；从 items 反推也不行——
// 图像源这类节点一条检查项都没有。工位线程本来就算出了这个值（拿去推工位结果），顺手存下来，别让 S1-b 半路回头改内核
struct NodeBrief {
    QString         strNode;  // 20261031 ZJH 节点名
    abi::ToolStatus status = abi::ToolStatus::Ok;  // 20261031 ZJH 本轮的运行状态，缺省按跑通算
    qint64          nUs = 0;                       // 20261031 ZJH 本节点耗时，单位微秒
    bool            bOk = false;                   // 20261031 ZJH 本节点自己的判定（合格为真）
    // 20260914 ZJH M0-T2（缺口存档 U-07）：算子这一轮失败的原因，原样来自 NodeReport::strErr
    // （更上游是算子写的 ctx.strError，FlowEngine.cpp 已经存好，只是从前没往界面送）。
    // **尾部追加**，既有字段顺序一个不动。空串 = 没有错误可报（正常跑完，或算子没写原因）。
    // 与 status/bOk 是**各自独立**的三件事：算子完全可以在 Ok 的同时留一句提示，
    // 所以界面不要用"有没有错误串"去反推合格与否，那两个判据另有出处
    QString         strError;
    // 20260927 ZJH ④：status 为 Skipped 时是哪一种跳过（原样来自 NodeReport::skipReason）。**尾部追加**；
    // buildDisplayPack 按字段名逐个赋值，不靠位置初始化——漏传一个尾部字段照样编得过，只会让它静默停在缺省值上
    SkipReason      skipReason = SkipReason::None;
    // 20260927 ZJH ④：条件节点这一件的结论（界面写「放行 · 读到 X」/「不放行 · 读到 X」，中性色）。
    // 0 = 不是条件节点或没跑；1 = 放行；2 = 不放行。条件不写 ok，bOk 恒真——只看 bOk 会把关着的「是反面」画成绿色 OK（产品评审）
    int             nGate = 0;
    QString         strGateValue;   // 条件读到的值（sourceText）；空 = 没读到
    // 20260928 ZJH ⑤b P3a：逐个检测。nInstances 原样来自 NodeReport（区内节点 = 逐个跑了几个；源 = 找到几个；-1 = 不是逐个的）；
    // nFirstNg = 第一个不合格的个（0 起，从结果表的 <节点>.oks 算；没有 = -1）——卡片写「NG（#3）」。**尾部追加**
    int             nInstances = -1;
    int             nFirstNg = -1;  // 20261031 ZJH 第一个不合格的个，0 起，没有为 -1
    // 20260928 ZJH ⑤b P5a：原样来自 NodeReport::bCavity（固定穴位模式：卡片、清单写「NG（3 号穴）」）。**尾部追加**
    bool            bCavity = false;
};

// 20260928 ZJH ④ 终审复查 R1（Ruling ④-r）：跳过的节点**被引擎判了不合格**——J1 停用的判定、J3 本件一个判定都没参与。
// 它就是本件 NG 的原因，画布卡片、流程清单、窄栏、检查项表、试跑提示一律按不合格（红）摆，不能只有窄栏是红的、卡片是灰的。
// 「沿用上次」（单跑时别的节点）不在此列：它的 ok 是上一轮留在表里的，这一轮没有新结论——算进来会让单跑一次就把上游染红
inline bool skippedButNg(abi::ToolStatus status, bool bOk, SkipReason reason) {
    return status == abi::ToolStatus::Skipped && !bOk && reason != SkipReason::OnlyOther;  // 20261031 ZJH 被引擎跳过、没判合格、又不是「沿用上次」，才算不合格
}

// 20260903 ZJH 显示包（S1 设计 §5.2）：一次运行给界面看的全部非像素内容。像素不在这里——帧本身随 RunRecord::pFrame 走，
// 界面直接把 HImage 交给 HALCON 窗口（用户决策 6）。按拓扑序打包，每项带 strNode，界面可按选中节点过滤。
// 工位线程建、之后只读，所以不加锁；用 shared_ptr<const> 传，桥与节流器零拷贝
struct DisplayPack {
    QVector<abi::OverlayItem> overlays;  // 20261031 ZJH 各节点的叠加图元，按拓扑序
    QVector<abi::CheckItem>   items;     // 20261031 ZJH 各节点的检查项，按拓扑序
    QVector<NodeBrief>        nodes;     // 20261031 ZJH 各节点的简报，按拓扑序
    // 20260904 ZJH 工位结果（终审 I1 收紧）：!bAborted && 各节点 ok 的 AND && (有判定节点 ? 该判定的 ok : true)。
    // 故障维度（bAll）与判据维度（判定）是两条正交的闸门，缺一条就可能把真故障读成合格，理由见 buildDisplayPack
    // 实现（DisplayPack.cpp；20260908 ZJH U1-d 从 StationRunner::runOne 抽出，原位置改调用本函数）
    bool                      bOk = false;
};

// 20260908 ZJH U1-d：显示包打包从 StationRunner::runOne 抽成公开函数——编辑器/节点设置窗口的本地试跑要用同一套
// 三道闸门（未中止 / 全节点 ok / 判定节点 ok），不能各写一份口径。判定节点由调用方按 typeName()=="Judge" 列出，
// 本函数只认名字，不碰工具实例，因而不依赖 FlowInstance
DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const QStringList& lstJudgeNodes);

// 20260909 ZJH 用户实测：图像源改成文件后实时预览仍是相机帧。发布给显示的帧在「图像源来源是文件/文件夹」时改为算子实际
// 看到的图（结果表 <节点>.image，且 <节点>.sourceFile 非空才算文件来源），元数据与 pKeepAlive 从相机帧拷贝——池块账不变；
// 相机来源原样返回 pCamera（不把转灰后的图当底图，运行画面的彩色实况不受影响）。lstImageSourceNodes 由调用方按 typeName()
// =="ImageSource" 收集（同 lstJudgeNodes 的分工：本头不认识 FlowInstance）
// 20261111 ZJH 多图像源（文件 / 文件夹）工位的显示帧：lstRoutes = imageSourceRoutesOf（流程顺序的各路图像源节点名）。空表 = 上面的老行为、一字不变。
// 路数 ≥ 2 时：主帧取流程顺序里第一路有图的（第一路这一轮没图就由下一路顶上），strCamera 打成那一路的标签（routeFrameTag）；其余有图的路各拷一个帧外壳
// （只拷图像句柄，带自己那一路的标签、不带同组帧）挂进主帧的 vecPeers；一路都没图交空。帧外壳只拷句柄不拷像素，工位线程上不新增像素拷贝
// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的显示帧：lstDiskPeers = diskRoutesOfCameraStation（流程顺序的读盘图像源节点名）。非空且 pCamera 有像素时：
// 主帧仍是相机帧（像素与相机同组帧都保留，不再把读盘图换进主帧）；读盘路这一轮有图的各拷一个帧外壳（只拷句柄，标签 routeFrameTag(节点名)，不带同组帧）追加在相机同组帧之后。
// 空表 = 不分读盘路（上面各条行为不变）；非空时 lstRoutes / lstImageSourceNodes 不参与（混合工位的 lstRoutes 本来就是空）
abi::FramePtr displayFrameFor(const abi::ResultTable& table, const QStringList& lstImageSourceNodes, const abi::FramePtr& pCamera,
                              const QStringList& lstRoutes = {}, const QStringList& lstDiskPeers = {});

}
