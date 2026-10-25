#pragma once
// 20260918 ZJH P1「连线即数据」（用户 09-18 对照参考软件 XXVision）：连线时自动把下游的「输入图键」
// （imageFrom）绑到上游，用户不必再勾「显示专家参数」手填一个字符串。
//
// **为什么需要这一层**：Quartz 的连线只定执行顺序（Flow.h 类注释原话「数据一律走结果表」），每个节点
// 读哪张图靠自己的 imageFrom 参数，缺省永远是「图像源.image」。后果是：在 图像源→找圆 中间插一个
// 预处理，找圆仍然读原图——线画对了、结果是错的，而且不报任何错。XXVision 的端口连线天然没有这个问题
// （连了就是数据流），我们补的就是这一层"连线动作 → 参数"的翻译。
//
// **为什么是纯函数而不是塞进 FlowCanvasModel**：它要能在只有 QCoreApplication 的测试进程里被钉住
// （同 FlowReorder 的既有做法）。本文件不依赖任何 QWidget，只认 Flow 与 ToolRegistry。
#include "Flow.h"
#include "ToolRegistry.h"
#include <QString>
#include <QStringList>   // 20260926 ZJH D1-R2：rebindKeyAfterDisconnect 的剩余前驱
#include <QPair>         // 20260927 ZJH P4：rebindAfterReorder 的 <节点, 新图键>
#include <QVector>
#include <QHash>         // 20261026 ZJH P2-c2：imageCamerasOf 的结果

namespace quartz::ui {

// 20260918 ZJH 这个类型的算子**吃图**吗（规格里有 imageFrom 键）。22 个算子有，判定/PLC 读写/发送结果没有。
// 按规格判而不是按类型名硬编码：将来加的算子只要声明了这个键就自动纳入
bool nodeTakesImageInput(const vision::ToolRegistry& registry, const QString& strType);

// 20260918 ZJH 这个类型的算子**出图**吗（输出字段里有 image）。当前只有 图像源/预处理/几何校正/表面纹理 四个。
// 注意这一个要造一个算子实例才问得到（outputFields 不是静态表），调用方不必在意——registry 内部有缓存
bool nodeEmitsImage(const vision::ToolRegistry& registry, const QString& strType);

// 20260918 ZJH 连线 strFrom → 某节点时，下游的 imageFrom 应该绑成哪个键。
// 规则：strFrom 自己出图就用「strFrom.image」；不出图（形状匹配、找圆这些）就**继承它读的那张**——
// 沿首前驱链往上找第一个出图的节点。找不到返回空串（调用方据此决定不动原值）。
// 为什么继承而不是停在第一跳：现场典型链「图像源→形状匹配→卡尺」里，卡尺应该读图像源那张，
// 而不是一个根本不存在的「形状匹配.image」——那个键不存在，算子会报「没有输入图」。
// 20260918 ZJH 环保护：沿链上溯时记录走过的名字，撞到重复就停。正常流程不会成环（connect 挡住了），
// 但本函数也会被"还没提交的草稿"调用，宁可返回空串也不能在界面线程里转死循环
QString imageKeyForUpstream(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom);

// 20260923 ZJH 这个类型的 imageFrom 装的是**一串键**吗（景深融合、光度立体）。
// 按规格里的 bMultiKey 判，不按类型名硬编码——与 nodeTakesImageInput 同一取向
bool imageInputIsMultiKey(const vision::ToolRegistry& registry, const QString& strType);

// 20260918 ZJH 把 strTo 的 imageFrom 绑到 strFrom 那条链给的图键上。返回真 = 真的写了新值
// （节点不吃图、算不出键、或值本来就一样，都返回假——调用方据此决定要不要记一条撤销命令）。
// **无条件覆盖**：用户刚画的这条线就是他的意图，比参数表里上一次留下的字符串更能代表"现在想要什么"
//
// 20260923 ZJH **多键的算子除外：一个字都不碰**（返回假）。原因不是"懒得实现追加"，是顺序：
// 景深融合要求各层按对焦距离单调、光度立体要求与天顶角/方位角逐项对应，而**连线顺序给不了这个保证**。
// 让连线往里追加，看起来聪明，实际是在用户没察觉的情况下决定层序——那正是"看着连对了、结果是错的"，
// 而这一层当初就是为了消灭这种事才加的。所以多键交给属性面板的选择器，那里用户能看见并调整顺序。
// 这也顺带治了用户 09-23 撞的那个坑：连一次线把三键缺省抹成单键，整个工位起不来（退出码 4）
bool bindImageInput(vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom, const QString& strTo);

// 20260926 ZJH D1-R1/R2：断开 strFrom → strTo 之后，下游的输入图该改读哪张（画布删线时用，抽成纯函数好在测试进程里钉住）。
//   flowEff —— **断线之前**的有效流程（草稿拓扑 + 方案现行参数）；lstLeft —— 断线之后还连着的前驱（调用方已去掉同一批要删的线）
// 返回空串 = 不动：下游不吃图 / 多键 / 没在读这条链的图 / 剩下的线里还有谁供着这张图 / 剩下的一张图都出不了（让算子照常报错）。
// 否则返回剩下的前驱里第一条出得了图的链给的键。删一根线之后原来那张图往往仍然有效（与删中间节点不同），所以先核「还有谁供着」
QString rebindKeyAfterDisconnect(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strFrom,
                                 const QString& strTo, const QStringList& lstLeft);

// 20260927 ZJH P4：节点此刻实际读哪张图——参数里写了就是它，没写（稀疏配方）就是规格缺省；规格里没有这个键返回空串。
// 随仓库发的示例配方吃图节点都没写 imageFrom，按缺省读「图像源.image」；把「没写」当空串，会把跟着线走的节点当成「没在读这条链」，
// 撤销时要写回的旧值也会变成空串。判「跟没跟线」、给 SetImageInputCommand 传旧有效值，一律用它
QString effectiveImageFrom(const vision::ToolRegistry& registry, const vision::FlowNode& node);

// 20261026 ZJH P2-c2（设计 2026-10-26-quartz-p2c-multicam-design「c2」）：多相机工位里每个节点最终读的是哪几台相机的图（节点 → 相机，按先后去重）——
// 图像源看它的「相机」参数（空 = 工位第一台；只有 file / folder 来源没有相机，同 frameSourceOf）；别的节点顺着它用着的输入图槽
// （imageFrom 含多键、imageFromB；与引用体检同一个解析 referencedTargets：有效值、只算用着的槽、按最后一个点切节点名）往上找，
// 每一跳核上游真出图（字段是 image、类型出图、没停用）——运行时读不到的键不算。不读图的（判定、PLC 读写）、成环的没有这一项。
// lstCameras 少于两台交回空表（单相机工位不必写）。一次遍历全流程、带记忆（工具流程每次刷新都算）
QHash<QString, QStringList> imageCamerasOf(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstCameras);

// 20260927 ZJH P4：清单里上移 / 下移（直线段里换位）之后，哪些节点的输入图要跟着改读。
//   flowEff —— **换位之前**的有效流程；vecRemove / vecAdd —— FlowReorder 出的换位计划（先删后加，加的顺序即自上而下）
// 判据：按换位后的拓扑序走每个节点，只动「原先读的正是某个前驱那条链给的图」的节点（跟着线走的，没写 imageFrom 按规格缺省算）；
// 跟的那条线还在就接着跟（链上游可能变了——经不出图节点继承来的更下游也跟着改），换掉了就跟替它的那条新线
// （换位后有、换位前没有的前驱；只有移上来的节点会一次接手多条，它跟被越过者当时跟的那条）。
// 换位后的边表按画布实际执行的算：删加条数相同时逐对原位替换（ReplaceEdgeCommand），各节点前驱先后不变。
// 手工指到别处的、不吃图的、多键的不动；新链出不了图就保持原值（让算子照常报错）。返回 <节点, 新图键>，按拓扑序、只含真要改的
QVector<QPair<QString, QString>> rebindAfterReorder(const vision::Flow& flowEff, const vision::ToolRegistry& registry,
                                                    const QVector<vision::FlowEdge>& vecRemove, const QVector<vision::FlowEdge>& vecAdd);

}   // namespace quartz::ui
