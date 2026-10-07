#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：PLC 品种动作（FPEP 清空 / FPCP 复制，03 §2.39）→ 定位模板跟着清 / 拷。
//
// BV：ProductEmpty 删掉该品种目录里的模板（Jobs\NNN\*Models、JobCalibs\NNN\CalibModels），之后这个品种的定位工具是空的（搜索失败）；
// ProductCopy 把源品种的各类模板库逐个复制给目的品种。Quartz 的模板在位置工位的 BV 粗定位节点参数 products 里（品种下标 → 模板 0 + 候补），
// 引擎够不着方案、只发事件（AlignProductOpListener），由组合根在主线程按事件改节点参数（BvTemplateEditor：先写回手上的缓冲改动、改完按需重载缓冲）。
// 规则：
//   · 只动方案 align 段里这个 BV 工位映射了的节点（目标 / 对象 / 标定 / 虚拟对象，bvTemplateEntries），同一个节点只动一次；
//   · 不是 BV 粗定位、或不分品种（products 空：各品种共用顶层那一套）的节点：不动，说一句；
//   · 清空：删掉该品种的整套模板（之后切到它报未训练，同 BV 搜索失败）；**它是节点里唯一的品种模板时不删**——删光会让节点退回「不分品种」、
//     所有品种共用顶层那一套，被清的品种反而找得到 Mark（差异登记表 P2-5b 节）。20261007 ZJH P2-5b 评审 m6：这时改写一份没训练的占位
//    （BvTemplateEditor::resetProductUntrained：模板 0 参数沿用、训练图与掩模清空、候补全清）——节点仍按品种、这个品种报未训练，与 BV 一致，说一句；
//   · 复制：源品种有模板 → 目的品种整套换成源的（训练图按内容命名、两份共用同一个文件，R-133）；源没有 → 目的品种的也删掉（BV 拷的是空目录），
//     是唯一的那一份时同样改写占位。
// 线程：只在主线程调（改方案）。
// ============================================================================
#include <QJsonObject>   // 方案 align 段
#include <QString>       // 工位名
#include <QStringList>   // 说明

namespace quartz::ui {
class BvTemplateEditor;   // 20261007 ZJH 只用引用
}

namespace quartz::app {

// 20261007 ZJH 一次品种动作同步的结果
struct AlignProductOpOutcome {
    int nNodesChanged = 0;   // 20261007 ZJH 改了几个节点的品种模板
    QStringList lstNotes;    // 20261007 ZJH 逐个节点的说明（没动的原因、做不了的原因；给日志与运行画面底栏）
};

// 20261007 ZJH nOp = align::AlignProductOp 的整数值（0 清空 / 1 复制）；nSrc 清空时为 −1。成功（含「没有要动的」）返回真；任一节点写失败返回假，
// 原因进 lstNotes（别的节点照常处理）
bool applyAlignProductOp(ui::BvTemplateEditor& editor, const QJsonObject& alignSegment, const QString& strWorkstation,
                         int nOp, int nSrc, int nDst, AlignProductOpOutcome* pOut);

}  // namespace quartz::app
