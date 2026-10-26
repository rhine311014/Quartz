#pragma once
// 20261010 ZJH Q1-9 工步共用的两步：拍照（一个用途的全部位置一次并行拍，裁定 Q1-d）与按引擎变量计算。
// 拍照工步、计算工步、闭环对位（复合节点）、复检都调这两个，保证「单独按计算」和「闭环里的计算」是同一套逻辑
#include "AsmCompute.h"
#include "AsmPipeline.h"   // 20261011 ZJH Q2a-T3：五步与设置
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
    QStringList      lstFailed;          // 没定位成功的位置名（20261011 ZJH Q2a-T9 含卡槽判 NG 的位置）
    QStringList      lstSlotNg;          // 20261011 ZJH Q2a-T9 卡槽判 NG 的说明（「位置 X 的卡槽 Y 判 NG」，按位置顺序）
    align::Axis3     axis;               // 拍照时的轴位
    AsmErr           eErr = AsmErr::None;   // 失败的错误码（拍照失败 / 被中止 / 配置错）
    QString          strErr;             // 原因
    // 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3、裁定 Q10a-R4）：这一拍的节拍——
    // 运行期统计，不进引擎变量、不落盘。与 vecMarks 同序
    QVector<qint64>  vecTrigUs;          // 各位置的相机被戳的时刻（主机单调时钟；0 = 没戳）
    QVector<qint64>  vecLatencyUs;       // 各位置的出帧时延（帧到达主机 − 被戳；没拿到帧 = −1）
    qint64           nSkewUs = -1;       // 拿到帧的位置里帧时刻最晚 − 最早（一个都没拿到 = −1）
    qint64           nShotUs = 0;        // 发出请求 → 全部回来（含上膛、戳、等帧、各位置跑完定位）
};

// 20261010 ZJH 拍一个用途的全部位置：读当前轴位 → 端口并行拍 → 写进引擎变量（失败的点记为无效，旧的有效值不留着被误用）→ 落盘。
// 20261011 ZJH Q2a-T9 eShot = 这一拍的拍照阶段（拍目标 / 拍对象 / 复检），下发给挂了卡槽的位置工位
bool captureRole(AsmRuntime& rt, AsmRole eRole, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut);
// 20261011 ZJH Q2a-T5 一次并行拍指定的几个位置（按给的顺序出结果）：读当前轴位 → 端口拍。不写引擎变量（标定走位拍的不是对位用的 Mark）。
// 失败时 pOut 里已拍到的逐位置结果照给（没拿到端口 / 轴位时为空）。
// 20261011 ZJH Q2a-T9 挂了影响回复卡槽的位置：请求带拍照阶段（临时参数）与要核判定的卡槽；卡槽判 NG 的位置记失败，
// 只有卡槽判 NG（定位都成了）时错误码是「卡槽判 NG」，原因点名「位置 X 的卡槽 Y」
bool capturePositions(AsmRuntime& rt, const QVector<AsmPosition>& vecPos, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut);

// 20261011 ZJH Q2a-T3 计算段的参数：补偿 / 求解 / 判定三个节点的参数取自运行时的主干节点参数镜像（缺的键回缺省），
// 补偿量取自引擎变量（补偿表 + 基础 + 目标补偿），超限取自工位定义
struct AsmPipelineSettings {
    int              nGroup = 0;   // 补偿组号（0–24）
    AsmCompSettings  comp;         // 补偿
    AsmSolveSettings solve;        // 求解
    AsmJudgeSettings judge;        // 判定
    AsmEwmaSettings  ewma;         // 20261012 ZJH Q7：EWMA 偏置的设置（补偿节点「EWMA 偏置」一组；复检更新 B 用）
};
// 20261011 ZJH 取计算段参数：组号越界报配置错并点名
AsmErr pipelineSettingsOf(AsmRuntime& rt, const AsmVarsData& v, AsmPipelineSettings* pOut, QString* pDetail);
// 20261011 ZJH 由引擎变量里的 Mark 与标定拼像素→世界的输入（按点号升序；缺位置报配置错）。
// 20261026 ZJH P2-g1：目标+对象的点——对象那侧是它拍的 Mark，目标那侧是基准（没设基准报 NoReference、点名位置）
AsmErr computeInputOf(AsmRuntime& rt, const AsmVarsData& v, AsmComputeIn* pIn, QString* pDetail);
// 20261026 ZJH P2-g1（裁定 P2g-5）：位置表里第一个还没设基准的目标+对象位置名（空 = 都设了 / 没有这种位置）
QString asmMissingReference(const AssemblyDef& def, const AsmVarsData& v);
// 20261027 ZJH P2-g1 评审重要 1：这个目标+对象位置此刻的基准——按位置工位名找，设基准时的相机与此刻不同 = 没设（交回假）
bool asmRefOf(const AsmPosition& pos, const AsmVarsData& v, AsmRefPose* pOut);
// 20261026 ZJH P2-g3（裁定 P2g-3）「设为基准（当前这件）」：这个目标+对象位置最近一拍的对象位姿（像素、度）。没拍过 / 没定位成功写原因交回假
bool asmReferenceFromLastShot(const AssemblyDef& def, const AsmVarsData& v, const QString& strPosition, align::Pose* pOut, QString* pWhy);
// 20261026 ZJH P2-g2（裁定 P2g-6 / P2g-7）：对位之后（bAligned：计算的运动输出成了、闭环下发过）/ 一件做完（bRechecked：复检算完）把该作废的 Mark 打「用过」——
// 定义开了 objectOnce 时对位之后、复检之后全部对象；「每次拍」的目标在复检之后，没有复检段时在对位之后
void asmSpendMarks(AsmRuntime& rt, bool bAligned, bool bRechecked);
// 20261011 ZJH 把计算结果写回引擎变量（最近一次输出 A 与产品偏差 P；落盘在一轮结束时）
void noteComputeOutput(AsmRuntime& rt, const align::AlignOutputs& out);

// 20261010 ZJH 用引擎变量里的目标 / 对象 Mark 与标定算一次（五步全链，参数见 pipelineSettingsOf）；成功时把输出写回引擎变量。
// 20261011 ZJH pJudged 可空：闭环要判定结果（精度内 / 超限）。
// 20261012 ZJH Q7：bApplyBias 假 = 不加 EWMA 偏置（复检在「理想」位置上算残差，裁定 Q7-R1；计算、闭环照加）
AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail, AsmJudged* pJudged = nullptr, bool bApplyBias = true);

// 20261013 ZJH Q9c-T3 料坐标系：位置表里的料按 Mark 序号 → 引擎变量里这一拍的料 Mark → 各自那份标定（asmCalibRoleOf）→ 平台坐标 → 绝对坐标（+ s⊙a）→ 料坐标系。
// 没有料位置报配置错；Mark 没拍到 / 无效报缺 Mark；标定无效报没有标定；换算失败报计算失败（都点名位置）。pAbs / pAxisShot 可空
AsmErr asmPartFrameOf(AsmRuntime& rt, const AssemblyDef& def, const AsmVarsData& v, AsmPickFrame* pFrame, QVector<align::CoordPos>* pAbs, align::Axis3* pAxisShot,
                      QString* pDetail);

// 20261012 ZJH Q7 评审 A-I1：这一次瞄准成了（「计算」的运动输出成了 / 闭环对位收敛）——开着 EWMA 时记下瞄准令牌（这一次扣的 B），
// 留给贴合之后的复检用一次；关着不碰引擎变量（关着的工位文件不动）。工位线程上调
void noteEwmaAim(AsmRuntime& rt, const align::Pose& poseBiasUsed);

}   // namespace quartz::assembly
