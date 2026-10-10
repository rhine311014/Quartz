#pragma once
// 20261010 ZJH Q1-9 工步共用的两步：拍照（一个用途的全部位置一次并行拍，裁定 Q1-d）与按引擎变量计算。
// 拍照工步、计算工步、闭环对位（复合节点）、复检都调这两个，保证「单独按计算」和「闭环里的计算」是同一套逻辑
#include "AsmCompute.h"
#include "AsmRuntime.h"
#include <QStringList>
#include <QVector>
#include <atomic>

namespace quartz::assembly {

// 20261010 ZJH 一次拍照的结果
struct AsmCaptureResult {
    bool             bAllOk = false;      // 全部位置都定位成功
    QVector<AsmMark> vecMarks;           // 各位置的 Mark（按点号升序，与 vecPoints / vecPositions 同序）
    QVector<int>     vecPoints;          // 点号
    QStringList      lstPositions;       // 位置名
    QStringList      lstFailed;          // 没定位成功的位置名
    align::Axis3     axis;               // 拍照时的轴位
    AsmErr           eErr = AsmErr::None;   // 失败的错误码（拍照失败 / 被中止 / 配置错）
    QString          strErr;             // 原因
};

// 20261010 ZJH 拍一个用途的全部位置：读当前轴位 → 端口并行拍 → 写进引擎变量（失败的点记为无效，旧的有效值不留着被误用）→ 落盘
bool captureRole(AsmRuntime& rt, AsmRole eRole, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut);

// 20261010 ZJH 用引擎变量里的目标 / 对象 Mark 与标定算一次；成功时把输出写回引擎变量并落盘
AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail);

}   // namespace quartz::assembly
