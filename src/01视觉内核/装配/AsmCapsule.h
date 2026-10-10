#pragma once
// 20261011 ZJH Q2a-T7 工步胶囊（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）。
// 每个工步在生产轮里跑完，把「输入 + 用的参数 + 输出」交给运行时（每节点留最近一份）——检查器显示上次输入 / 输出、重放重算都用它。
// 给人看的输入 / 输出是「字段 → 值列表」（与结果表同一套键与值）；重放用的是类型化的中间结构（本轮上下文快照），
// 不经文本格式：double 走一趟文本再读回末位可能变，「参数不变重放 == 在线」就成了碰运气
#include "AsmCompute.h"    // AsmComputeIn：像素→世界的输入
#include "AsmPipeline.h"   // AsmRound：本轮上下文
#include "ParamSet.h"      // abi::ParamSet
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace quartz::assembly {

// 20261011 ZJH 一组字段：字段名 → 值（标量是一个元素的列表，逐点 / 逐相机的是多元素；与结果表 setScalar 同形状）
using AsmFields = QMap<QString, QVariantList>;

// 20261011 ZJH 一份胶囊
struct AsmCapsule {
    QString       strNode;              // 节点名
    QString       strType;              // 节点类型
    quint64       nRunSeq = 0;          // 哪一轮
    qint64        nTsMs = 0;            // 墙钟（毫秒）
    abi::ParamSet params;               // 用的参数（生效值：工具缺省 + 镜像里改过的）
    AsmFields     inputs;               // 给人看的输入
    AsmFields     outputs;              // 给人看的输出（与结果表同键同值；ok / err 另放在下面三项）
    bool          bOk = false;          // 本轮结论（结果表 ok）
    int           nErr = 0;             // 错误码（结果表 err）
    QString       strErr;               // 原因 / 说明（节点报告的那句）
    bool          bReplayable = false;  // 能不能重放
    QString       strNoReplay;          // 不能重放的原因（要拍照 / 动平台 / 写标定 / 上次没算成）
    AsmRound      round;                // 重放用：这一步开跑前的本轮上下文
    AsmComputeIn  computeIn;            // 重放用：像素→世界的输入（Mark 与标定）
};

// 20261011 ZJH 两列值逐位相同：长度、逐个元素的类型与值都一样；double 按位比（差一个 ulp 也算不同），NaN 与 NaN 算相同
bool asmFieldsEqual(const QVariantList& a, const QVariantList& b);
// 20261011 ZJH 两组字段里不同的键（一边有一边没有也算；按键升序）
QStringList asmFieldsDiff(const AsmFields& a, const AsmFields& b);

}   // namespace quartz::assembly
