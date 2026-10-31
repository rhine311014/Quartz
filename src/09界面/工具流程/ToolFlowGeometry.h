#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T1 工具流程的几何（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §2）。
// 照 MERLIC 的工具流程面板：工具按连接自上而下自动分层排布，连线由系统画成直角折线（从源框底边出、在行间横走、从目标框顶边落下）。
// 这里全是纯函数（QCoreApplication 里测），视图（ToolFlowView）只拿结果去画。
// 排布只在视图里用：不写节点坐标、不触发方案的 Layout 同步——工具流程是只读视图，用户不摆位置、不拉线（探索 4.4 节）
// ============================================================================
#include "DisplayPack.h"   // vision::NodeBrief：「本轮没执行」判定
#include "Flow.h"          // vision::Flow

#include <QHash>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::vision {
class ToolRegistry;  // 20261031 ZJH 前向声明：算子注册表（判连线种类要查参数规格）
}

namespace quartz::ui {

// 20261011 ZJH 一个工具在工具流程里的格
struct ToolFlowCell {
    int nRow = 0;       // 第几行（最长路分层：没有前驱的在第 0 行，其余 = 前驱最大行 + 1）
    double dX = 0.0;    // 横向位置（列单位，可以是半格；整体最小为 0）
};

// 20261011 ZJH 整个工具流程的排布
struct ToolFlowLayout {
    bool bValid = false;                    // 假 = 空流程或成环（视图画空，不崩）
    QHash<QString, ToolFlowCell> mapCell;   // 节点名 → 格
    QStringList lstOrder;                   // 自上而下、行内自左而右（搜索、键盘、确定性用）
    int nRows = 0;                          // 行数
    double dWidth = 0.0;                    // 横向占几格（最右框的横向位置 + 1）
};

// 20261011 ZJH 自动分层排布（设计 2.1）：行 = 最长路分层；行内按前驱 / 后继的重心上下各扫两遍定顺序（并列按拓扑序下标）；
// 横向位置自上而下取前驱的平均处，同行相邻至少隔 1 格、整组围绕想放的平均处居中，最后整体平移到最小为 0
ToolFlowLayout toolFlowLayout(const vision::Flow& flow);

// 20261011 ZJH 连线分类（设计 2.3）
enum class ToolEdgeKind {
    Data,      // 数据：目标的引用参数读源的结果，或目标跟随基准且源是它的第一个前驱（实线）
    Trigger,   // 触发：只定先后（灰色虚线，源端空心小圆点）
    Gate,      // 条件门：源是条件节点，后面的只在条件放行时跑（橙色虚线，源端实心小圆点）
    GateElse   // 20261011 ZJH Q2d：条件的默认支——条件不成立 / 出错 / 停用时跑（虚线，源端空心小圆点标「默认」）
};
// 20261011 ZJH 判一条边的种类。pRegistry 为空时取不到参数规格（缺省的输入图、基准跟随都认不出）：除条件门外一律算触发
ToolEdgeKind toolEdgeKind(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const QString& strFrom, const QString& strTo);

// 20261011 ZJH 画法的尺寸（100% 缩放下的像素）
struct ToolFlowMetrics {
    double dBoxW = 150.0;    // 方框宽
    double dBoxH = 46.0;     // 方框高
    double dGapX = 28.0;     // 同行相邻方框的间隔
    double dGapY = 44.0;     // 行与行之间的通道高
    double dMargin = 16.0;   // 四周留白（绕行道在留白之外再往外排）
    double dLane = 6.0;      // 同一通道里不同高度 / 绕行道之间的间距
};

// 20261011 ZJH 某个工具的方框（场景坐标）；不在排布里给空矩形
QRectF toolBoxRect(const ToolFlowLayout& layout, const QString& strNode, const ToolFlowMetrics& m);

// 20261011 ZJH 一条画好的连线
struct RoutedEdge {
    QString strFrom;                          // 源
    QString strTo;                            // 目标
    ToolEdgeKind eKind = ToolEdgeKind::Data;  // 种类（决定线型与颜色）
    QPolygonF poly;                           // 折线：起点在源框底边，终点在目标框顶边，每段横或竖
};

// 20261011 ZJH 连线（设计 2.2）：数据线出在源框底边中点，触发 / 条件线出在底边右侧四分之一处；目标有多条入线时顶边上按源的横向位置排开落点；
// 相邻行之间在通道里横走（同一通道里横段区间重叠的不同源各占一个高度，同源共用）；跨多行的走列外侧的绕行道（每条一道）。
// 保证：每段横或竖、不穿过任何别的方框、同输入同输出
// 20261011 ZJH Q2d：pKinds 非空时按它取边的种类（键「源\x1f目标」；收起群组后的边种类照原流程里的那条边，见 collapseGroups）
QVector<RoutedEdge> routeToolFlow(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const ToolFlowLayout& layout,
                                  const ToolFlowMetrics& m, const QHash<QString, ToolEdgeKind>* pKinds = nullptr);

// 20261011 ZJH Q2d：群组在工具流程里收成一个点（MERLIC：群组显示成一摞，不管里面有几个工具都一样）
inline constexpr const char* kToolGroupType = "__ToolGroup__";   // 收起后群组那个点的类型名（不是算子，只在视图里用）
// 20261031 ZJH 群组收起之后的流程，以及成员与群组、边与种类的对照表
struct CollapsedFlow {
    vision::Flow flow;                          // 收起后的流程：组外节点照旧，每个群组一个点（放在第一个成员的位置）
    QHash<QString, QString> mapMemberToGroup;   // 成员 → 群组名
    QHash<QString, ToolEdgeKind> mapKind;       // 收起后的边（「源\x1f目标」）→ 种类（原流程里第一条对应边的种类）
    QHash<QString, QStringList> mapGroupMembers;  // 收起了的群组 → 成员（流程顺序）
    QHash<QString, QString> mapBrokenMember;      // 20261011 ZJH Q2d 评审 B-I1：收不起来的群组（被别处的编辑弄得不凸）的成员 → 群组名
};
// 20261011 ZJH 组内的边不画、组外连到任一成员的边连到群组框（同一对端点只留一条）；没有群组、或收起来成环（手改坏的群组）时原样不收
CollapsedFlow collapseGroups(const vision::Flow& flow, const vision::ToolRegistry* pRegistry);

// 20261011 ZJH 全部方框与连线的外接矩形再加留白（视图的场景大小）
QRectF toolFlowBounds(const ToolFlowLayout& layout, const QVector<RoutedEdge>& vecEdges, const ToolFlowMetrics& m);

// 20261011 ZJH 搜索（设计 2.5）：按实例名或类型显示名（fnDisplay 把类型名翻成显示名）找，不分大小写、包含即中；按排布顺序给命中的节点名
QStringList toolFlowSearch(const ToolFlowLayout& layout, const vision::Flow& flow, const QString& strQuery,
                           const std::function<QString(const QString& strType)>& fnDisplay);

// 20261011 ZJH 「本轮没执行」（设计 2.4 斜纹）：跑过之后（bHaveRun）不在结果里、或状态是跳过 → 真；还没跑过一律假
bool toolNotExecuted(const QString& strNode, const QHash<QString, vision::NodeBrief>& mapBriefs, bool bHaveRun);

}  // namespace quartz::ui
