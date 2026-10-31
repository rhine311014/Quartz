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
// 20261007 ZJH P2 收口 M2（D-213，订正 D-142 / D-204「PLC 可见」）：引擎在回复 PLC 之前等回执——改方案只是第一步，位置工位要把参数
// 应用到节点才算数。markAlignRunners 在同步之前记下各位置工位运行实例的「参数入队水位」，alignAppliedProbe 据此给引擎一个「应用了没有」的探针；
// AlignProductOpSyncer 把「编辑器改节点参数 + 回执」打成一包：无头模式没有界面线程，监听里直接在引擎线程上调（方案只有它会写，几个引擎用锁串行）；
// 界面模式由主线程的槽调（main.cpp：先过编辑区的欠账了断）。
// ============================================================================
#include "AlignEngineTypes.h"   // align::AlignProductOpEvent / AlignProductOpReceipt：事件与回执

#include <QJsonObject>   // 方案 align 段
#include <QString>       // 工位名
#include <QStringList>   // 说明
#include <QVector>       // 水位表
#include <functional>    // 探针、运行数据来源
#include <mutex>         // 无头同步器的串行锁

namespace quartz::ui {
class BvTemplateEditor;   // 20261007 ZJH 只用引用
}
namespace quartz::vision {
class Solution;        // 20261007 ZJH 方案（同步器改它）
class StationRunner;   // 20261007 ZJH 位置工位运行实例（水位）
class ToolRegistry;    // 20261007 ZJH 注册表（编辑器要规格）
}
namespace quartz::align {
class AlignDataStore;  // 20261007 ZJH 运行数据（品种表）
}

namespace quartz::app {

class SolutionAssembler;   // 20261007 ZJH 装配器（按工位名找运行实例）

// 20261007 ZJH 一次品种动作同步的结果
struct AlignProductOpOutcome {
    int nNodesChanged = 0;   // 20261007 ZJH 改了几个节点的品种模板
    QStringList lstNotes;    // 20261007 ZJH 逐个节点的说明（没动的原因、做不了的原因；给日志与运行画面底栏）
};

// 20261007 ZJH nOp = align::AlignProductOp 的整数值（0 清空 / 1 复制）；nSrc 清空时为 −1。成功（含「没有要动的」）返回真；任一节点写失败返回假，
// 原因进 lstNotes（别的节点照常处理）
bool applyAlignProductOp(ui::BvTemplateEditor& editor, const QJsonObject& alignSegment, const QString& strWorkstation,
                         int nOp, int nSrc, int nDst, AlignProductOpOutcome* pOut);

// 20261007 ZJH P2 收口 M2：一个 BV 工位映射的位置工位在同步之前的参数入队水位
struct AlignRunnerMarks {
    struct Item {  // 20261031 ZJH 一个位置工位的水位记录
        vision::StationRunner* pRunner = nullptr;   // 20261007 ZJH 运行实例（借用：引擎停之前装配器不拆它，见 alignAppliedProbe）
        QString strStation;                         // 20261007 ZJH 工位名（报错点名）
        quint64 nBefore = 0;                        // 20261007 ZJH 同步之前的入队水位
    };
    QVector<Item> vecItems;                         // 20261007 ZJH 逐个位置工位（去重）
};
// 20261007 ZJH 同步之前调（方案写线程）：这个 BV 工位各位置映射的本机工位此刻的入队水位
AlignRunnerMarks markAlignRunners(SolutionAssembler& assembler, const QJsonObject& alignSegment, const QString& strWorkstation);
// 20261007 ZJH 同步之后调：交回给引擎轮询的探针——同步期间新入队的参数都已应用到节点交回 1，还在队里 0，有应用失败的 −1 并写原因。
// 探针捕获运行实例裸指针：引擎在等回执，拆工位钩子先停引擎（等待随停止标志收场）、再拆工位，探针不会在工位析构之后被调
std::function<int(QString*)> alignAppliedProbe(const AlignRunnerMarks& marks);

// 20261007 ZJH P2 收口 M2：同步器——品种动作 → 按品种模板改节点参数（热更新到位置工位）→ 在回执上 complete（带应用探针）。
// 线程：apply 只在「方案写线程」上调（界面 = 主线程；无头 = 引擎线程，见 HeadlessRunner）；内部一把锁让几个引擎的事件串行
class AlignProductOpSyncer {
public:
    using StoreFn = std::function<align::AlignDataStore*(const QString& strWorkstation)>;   // 20261007 ZJH BV 工位 → 运行数据
    AlignProductOpSyncer(vision::Solution& solution, const vision::ToolRegistry& registry, SolutionAssembler& assembler, StoreFn fnStore);  // 20261031 ZJH 构造：借用方案、注册表、装配器，运行数据按 BV 工位名取
    // 20261007 ZJH 处理一个事件：改节点参数、记日志、回执 complete（成功带应用探针；有节点没改成按失败、原因点名）。pOut 可空
    void apply(const QString& strWorkstation, const align::AlignProductOpEvent& ev, AlignProductOpOutcome* pOut = nullptr);

private:
    std::mutex m_mutex;                     // 20261007 ZJH 几个引擎的事件串行
    vision::Solution& m_solution;           // 20261007 ZJH 方案（借用）
    const vision::ToolRegistry& m_registry;  // 20261007 ZJH 注册表（借用）
    SolutionAssembler& m_assembler;         // 20261007 ZJH 装配器（借用）
    StoreFn m_fnStore;                      // 20261007 ZJH 运行数据来源
};

}  // namespace quartz::app
