#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：对位窗口「虚拟对象」页（虚拟对象示教，08 §4.4.2、UI-34）的纯逻辑（不含 QWidget，测试进程里直接驱动）。
//
// BV CDlgCalcuVirtualObject（2 位版，ui-calib-01 §3）：运行页「计算虚拟对象位置」按钮只在当前品种开了虚拟对象 Mark 时显示；对话框按钮 = 搜对象位置 1 / 2、
// 搜虚拟对象位置 1 / 2、计算、保存，模式 0 在线搜索 / 1 手动输入偏移（手动时两个「搜虚拟对象」禁用、4 个偏移框可写）；计算的前置条件：两个对象位置都搜成功，
// 模式 0 下两个虚拟位置也都要搜成功；保存按扩展号写。Quartz 做成对位窗口里的一页（主会话裁定，不弹窗），步骤经 AlignEngine::postVirtualTeach 投给引擎，
// 引擎自己再按 BV 校验一遍（D 轴一致、标定有效、品种开没开……，AlignEngineVirtual.cpp）；本层只做 BV 对话框那几道**前置校验**与提示，
// 免得点了按钮引擎才回一句失败。
// ============================================================================
#include "AlignHooks.h"   // AlignTeachStep / AlignTeachState

#include <QString>   // 提示
#include <QVector>   // 按位置的表

namespace quartz::ui {

// 20261007 ZJH 示教页此刻知道的事（窗口按运行数据、方案、引擎状态填）
struct AlignTeachContext {
    bool bEngineRunning = false;      // 20261007 ZJH 这个 BV 工位的对位引擎在跑（示教要拍照：引擎线程执行）
    int nPositionNum = 0;             // 20261007 ZJH 位置数 N
    bool bSeparate = false;           // 20261007 ZJH 目标 / 对象分离
    int nExtensionNum = 0;            // 20261007 ZJH 多标定扩展数（扩展号 0..nExtensionNum）
    bool bProductKnown = false;       // 20261007 ZJH 知道当前品种（运行数据能用）
    bool bProductVirtual = false;     // 20261007 ZJH 当前品种开了虚拟对象 Mark
    QVector<bool> vecObjectNode;      // 20261007 ZJH 各位置映射了对象 Mark 节点（N 个）
    QVector<bool> vecVirtualNode;     // 20261007 ZJH 各位置映射了虚拟对象 Mark 节点（N 个）
    // 20261007 ZJH P2-5b 评审 m2：下面两项是**本页本次会话**搜成功过的位置（BV 对话框 vbPosIndex / vbVirtualPosIndex，DlgCalcuVirtualObject 构造时全假、
    // 本页搜成功置真、搜失败置假）——不是引擎结果槽（别处的指令可能早把槽填 OK 了，那不算本次示教搜过）
    QVector<bool> vecObjectOk;        // 20261007 ZJH 各位置对象本页搜成功过（N 个；越界按没有）
    QVector<bool> vecVirtualOk;       // 20261007 ZJH 各位置虚拟对象本页搜成功过（N 个）
    bool bHasOffsets = false;         // 20261007 ZJH 本页算过偏移（保存要先算）
    int nProduct = -1;                // 20261007 ZJH P2-5b 评审 m2：当前品种（0 起；不知道 −1）——换了品种本页的搜索标志与偏移作废
    int nManualPickTimeoutMs = 60000;  // 20261007 ZJH P2-5b 评审 m3：这个工位的手动选点上限（已写进方案的；示教一步的等待上限要比它长）
};

// 20261007 ZJH 示教用到的位置个数：分离时只用对象侧（前 N/2 个），否则 N 个（BV 2 位版就是位置 1、2）
int alignTeachPositionCount(int nPositionNum, bool bSeparate);
// 20261007 ZJH 能不能用「手动输入偏移」（引擎 ComputeManual 只支持不分离 2 位置，BV CalculateObjectToVirtualMarkOffset_NoVirtualSearch）
bool alignTeachManualAllowed(int nPositionNum, bool bSeparate);
// 20261007 ZJH 这一步现在能不能做：空串 = 放行；否则一句 BV 口径的提示（已翻译）。nPos 只对两步搜索有意义；bManualMode = 本页选了手动输入偏移
QString alignTeachBlockReason(const AlignTeachContext& ctx, AlignTeachStep eStep, int nPos, bool bManualMode);
// 20261007 ZJH 一步的名字（状态行用）：「搜对象位置 1」「计算偏移」…
QString alignTeachStepText(AlignTeachStep eStep, int nPos);

}  // namespace quartz::ui
