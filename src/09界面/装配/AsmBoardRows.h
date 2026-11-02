#pragma once
// ============================================================================
// 20261010 ZJH Q1-13 阶段板与工步追踪的显示文字（纯函数，不碰 QWidget；见 TestAsmBoardRows.cpp）。
//
// 为什么抽成纯函数：阶段板卡片、动作条、追踪列表、时间轴四处的文字与语气要彼此一致（同一个节点在卡片上说「NG」、在追踪里说「OK」
// 会直接误导人），集中一处才好用例钉住；部件（AsmStageBoard / AsmTracePanel）只管摆。
// 语气沿用流程清单的 ResultTone（OK 绿 / NG 红 / 超时琥珀 / 其余中性），取色口径与编辑器同一份。
// 状态口径：装配工步「干成了但判不合格」时 status 仍是 Ok、原因写进 strErr（AsmStepTool::done 的约定：成功不写说明），
// 所以 Ok + 有原因 = NG；干不成（Failed / Aborted …）按流程清单的状态词。
// ============================================================================
#include "AssemblyHooks.h"   // AsmStatusView、装配库的数据头
#include "DisplayPack.h"     // 20261011 ZJH Q2a-T11 vision::NodeBrief：卡槽卡片的状态（20261102 ZJH 也带进 abi::OverlayItem：基准十字）
#include "FlowListRows.h"    // ResultTone、nodeStatusText：与流程清单同一套词与语气
#include "ToolCatalog.h"     // 20261027 ZJH A1 ToolInfo：卡槽工具下拉的判据

#include <QString>       // 文字
#include <QStringList>   // 卡片逐行
#include <QVector>       // 列、项、时间轴条

namespace quartz::ui {

// 20261010 ZJH 阶段板一列里的一格：门（画成段标题）或工步卡片
struct AsmBoardItem {
    bool bGate = false;   // 真 = 门（段标题，不是卡片）
    QString strNode;      // 节点名（点卡片 = 选中它）
    QString strTitle;     // 显示：门 =「门·拍目标 · 拍目标 / 全流程」；卡片 = 节点名
};

// 20261011 ZJH Q2a-T5 阶段板的列数：贴装四个阶段 + 「标定」
inline constexpr int kAsmBoardStages = 5;

// 20261010 ZJH 阶段板的一列（一个阶段）
struct AsmBoardColumn {
    int nStage = 0;                  // 阶段号 1–5（5 = 标定）
    QString strTitle;                // 「1 来料预检」…
    QString strSlotNote;             // 卡槽占位说明（空 = 这一列没有占位）
    QVector<AsmBoardItem> vecItems;  // 本列的门与卡片（执行顺序）
};

// 20261010 ZJH 主干按阶段排成列（四个贴装阶段 + 20261011 ZJH Q2a-T5「标定」；头节点「动作」不进列，阶段板把它单独摆在列上方）
QVector<AsmBoardColumn> asmBoardColumns(const assembly::AssemblyDef& def);
// 20261010 ZJH 这个节点是不是主干里的门（20261013 ZJH Q9c-T6 按全部段的规格认：裁定 Q9c-R11，缺省定义没有拾取段，拾取门原来认不出、会被画上时间轴）
bool asmIsGate(const QString& strNode);

// 20261010 ZJH 一张卡片这一轮的状态
struct AsmCardState {
    QString strStatus;                    // 「OK」「NG」「不适用」「失败」…；没跑「—」
    ResultTone eTone = ResultTone::Dim;   // 语气
    QString strTime;                      // 耗时「12.3 ms」（没跑为空）
    QString strWhy;                       // 原因（NG / 失败时的说明；其余空）
};
// 20261010 ZJH pLast = 最近一次触发（空 = 还没有）
AsmCardState asmCardState(const QString& strNode, const assembly::AsmTraceEntry* pLast);
// 20261011 ZJH Q2a-T8 卡片逐段亮起（Q1 M5）：lstLive = 本轮还没收尾时已开跑的节点（开跑顺序）。最后一个「进行中」、前面的「本轮已跑」；
// 不在里面的照上一轮（pLast）的结果；lstLive 空 = 没有在跑的轮次，同上一个重载
AsmCardState asmCardState(const QString& strNode, const assembly::AsmTraceEntry* pLast, const QStringList& lstLive);

// 20261010 ZJH 卡片里逐行的细节：拍照 = 逐位置 Mark（没找到写明）；计算 = 目标轴位 A 与产品偏差 P；闭环 = 逐轮子步；复检 = 残差；动作 = 本轮动作与来源；
// 20261013 ZJH Q9c-T6 拍料 = 逐个料 Mark；拾取求解 = 最近一次的抓取位姿与料偏差、抓取位记没记、示教了几槽
QStringList asmCardLines(const QString& strNode, const AsmStatusView& view, const assembly::AsmTraceEntry* pLast);
// 20261102 ZJH 第 2 刀 P1（对照 A8，原型的「未设基准」角标）：「拍照定位·对象」卡片顶上那一句——有目标+对象位置还没设基准时
// 点名第一个、说去哪设；都设了 / 不是这张卡片 / 没装配上（引擎变量读不到，不能断言没设）= 空
QString asmRefMissingLine(const QString& strNode, const assembly::AssemblyDef& def, const AsmStatusView& view);
// 20261102 ZJH 第 2 刀 P3（对照 A8，原型的基准十字）：目标+对象位置的位置工位那一格叠上的基准——横竖两段折线（臂长 = 图幅长边的 6%、至少 20 px，
// 图幅不知道时按 1000 px 算）+「基准 <位置>」字，信息色（OverlayItem 坐标是原图像素：col = x、row = y）
QVector<abi::OverlayItem> asmRefOverlays(const assembly::AsmRefPose& ref, const QString& strPosition, int nImageW, int nImageH);
// 20261013 ZJH Q9c-T6 抓取位一句话（阶段板拾取行、拾取求解卡片共用）：「抓取位没记 · 已示教 0 槽」/「抓取位已记 (x, y, d°) HH:mm:ss · 已示教 n 槽」
QString asmGripText(const assembly::AsmPickVars& pick);

// 20261010 ZJH 动作条右边「最近结果」一句；*pTone 交回语气（可空）
QString asmLastText(const AsmStatusView& view, ResultTone* pTone);
// 20261010 ZJH Q1-15 动作条的状态词：没接上（bHooked 假）/ 没装配 / 产线停着（先按顶栏「启动」）/ 忙 / 空闲；*pTone 交回语气（可空）
QString asmStateText(const AsmStatusView& view, bool bHooked, ResultTone* pTone);
// 20261010 ZJH Q1-15 能不能发动作：装配上了、产线在跑、不忙（按钮的可用性按它）
bool asmCanFire(const AsmStatusView& view);

// 20261011 ZJH Q2a-T11 卡槽卡片（设计 §6）：标题「卡槽名 · 工具」、一行「位置 · 挂法」，状态取挂载处工位最近一条记录里这个节点的简报
struct AsmSlotCardView {
    QString      strTitle;   // 「读码 · 二维码」
    QString      strLine;    // 「对象1 · 影响回复」/「对象1 · 只记录（记录工位）」
    AsmCardState state;      // 状态词：没有记录「—」、跳过、OK、NG（带原因）、失败（带原因）
};
// 20261011 ZJH pBrief = 挂载处工位最近一条记录里这个节点（空 = 还没有记录 / 记录里没有它）
AsmSlotCardView asmSlotCard(const assembly::AsmSlot& slot, const QString& strToolDisplay, const vision::NodeBrief* pBrief);
// 20261011 ZJH 卡槽挂在哪个工位：影响回复 = 那个位置的位置工位；只记录 = 那个位置的记录工位
QString asmSlotHost(const QString& strAsm, const assembly::AssemblyDef& def, const assembly::AsmSlot& slot);
// 20261011 ZJH 新卡槽的缺省名：工具显示名；撞了已有卡槽名或位置工位里的固定节点名（图像源、定位节点、拍照阶段、阶段门）就加 2、3……
QString asmSlotNewName(const assembly::AssemblyDef& def, const QString& strBase);
// 20261011 ZJH 新卡槽的缺省挂法（设计 §6）：读码识别类（一维码 / 二维码 / OCR）= 影响回复，其余 = 只记录
assembly::AsmSlotMode asmSlotDefaultMode(const QString& strToolType);
// 20261027 ZJH A1（裁定 A1-3）：卡槽工具下拉列不列这个工具——能当检测用的：测量（含缺陷）、读码识别、匹配（有无）、AI（深度学习与 OCR）；缺省隐藏的不列
bool asmSlotToolOffered(const ToolInfo& ti);
// 20261011 ZJH 新卡槽的缺省位置（设计 §6）：第一个对象位置；没有对象位置就第一个位置
QString asmSlotDefaultPosition(const assembly::AssemblyDef& def);
// 20261011 ZJH 挂上之后的一句提示（设计 §6、探索 §5.3 第 4 条）：挂到哪、输入图是什么、跟随哪个定位节点
QString asmSlotMountedHint(const assembly::AssemblyDef& def, const assembly::AsmSlot& slot);

// 20261010 ZJH 工步追踪列表的一行
struct AsmTraceListRow {
    QString strTime;                      // 时刻「21:13:05」
    QString strAction;                    // 动作
    QString strSource;                    // 来源
    QString strResult;                    // 结果「OK」「NG」「被中止」「没跑」
    QString strCost;                      // 耗时「225.2 ms」
    ResultTone eTone = ResultTone::Dim;   // 结果的语气
};
AsmTraceListRow asmTraceListRow(const assembly::AsmTraceEntry& e);

// 20261010 ZJH 时间轴的一条（节点或复合节点的子步）
struct AsmTimelineBar {
    QString strLabel;                     // 节点名 / 「第 2 轮 · 拍对象」
    qint64 nStartUs = 0;                  // 开始偏移（微秒）
    qint64 nUs = 0;                       // 耗时（微秒）
    bool bSub = false;                    // 子步（缩进画在复合节点下面）
    ResultTone eTone = ResultTone::Dim;   // 颜色
    QString strNote;                      // 说明（悬停看）
};
// 20261010 ZJH 一次触发的时间轴：跑了的工步（门不上轴——阶段板上它们也不是卡片）+ 复合节点的子步；*pSpanUs = 最晚结束时刻（可空）
QVector<AsmTimelineBar> asmTimelineBars(const assembly::AsmTraceEntry& e, qint64* pSpanUs);

// 20261010 ZJH 耗时文字：≥ 1 ms 一位小数「12.3 ms」，不到 1 ms 两位「0.05 ms」
QString asmUsText(qint64 nUs);
// 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3）：拍照卡片的节拍两行——
// 「出帧 位置1 12.3 ms · 位置2 12.5 ms」（逐位置出帧时延，戳了没出帧写明）、「偏差 0.2 ms · 整拍 25.1 ms」（帧时刻最晚 − 最早；这个节点的耗时）。
// pNode = 最近一次触发里这个拍照节点的记录（子步由拍照工步逐位置记）；没有子步交回空
QStringList asmShotLines(const assembly::AsmTraceNode* pNode);

}  // namespace quartz::ui
