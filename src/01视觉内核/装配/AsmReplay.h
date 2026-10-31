#pragma once
// 20261011 ZJH Q2a-T7 重放与工步字段（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）。
// 重放 = 用胶囊里的输入、此刻的参数镜像重算一次（纯函数：不拍照、不动平台、不写引擎变量），交回新输出与逐字段差异。
// 计算段五个工步与标定求解能重放；拍照定位、闭环对位、复检、标定走位要拍照或动平台，存标定会改标定库——都不能重放。
// 工步写结果表与重放出字段用同一套函数（asmXxxFields），比对时不会因为两套格式化代码各走各的而出现假差异
#include "AsmCalibCore.h"   // AsmCalibWalk / AsmCalibCamResult
#include "AsmCapsule.h"     // AsmCapsule / AsmFields
#include "FieldDesc.h"      // abi::FieldDesc
#include "ToolContext.h"    // abi::ToolContext
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::assembly {

class AsmRuntime;  // 20261031 ZJH 前置声明：胶囊作用域与重放都只按引用用运行时（交胶囊、取胶囊）

// 20261011 ZJH 一次重放的结果
struct AsmReplayResult {
    bool        bOk = false;     // 重放成了（没胶囊、不能重放、算不成都是假）
    QString     strWhy;          // 不成的原因
    AsmFields   fields;          // 新输出（与胶囊 outputs 同键）
    QStringList lstChanged;      // 与胶囊 outputs 不同的键
};
// 20261011 ZJH 重放一个节点（任意线程；只读运行时）
AsmReplayResult asmReplay(AsmRuntime& rt, const QString& strNode);

// 20261011 ZJH 计算段与标定求解的字段（在线写结果表、胶囊、重放三处同一套）
AsmFields asmComputeInFields(const AsmComputeIn& in);                                          // 像素→世界的输入：逐点像素、角度、拍照轴位、标定有没有
AsmFields asmWorldFields(const AsmWorldPoints& w);                                             // 像素→世界的输出：逐点对象 / 目标的世界坐标、基准轴位
AsmFields asmCompFields(const AsmWorldPoints& w, const AsmCompensated& c, int nGroup);         // 补偿的输出：补偿后的对象点、用的补偿量、组号
AsmFields asmCompInFields(const AsmWorldPoints& w, const AsmCompensated& c);                   // 求解的输入：补偿后的对象点、目标点
AsmFields asmSolveFields(const AsmSolved& s);                                                  // 求解的输出：产品位姿原始量、平台位姿、分支、点数
AsmFields asmJudgeFields(const AsmJudged& j);                                                  // 判定的输出：P、C、超限、精度内
AsmFields asmMotionFields(const AsmWorldPoints& w, const align::AlignOutputs& o, const AsmStageOut& st);   // 运动输出：A、O、增量、D 轴单位；20261011 ZJH Q4-T4 实轴目标与增量、轴名、轴数
// 20261012 ZJH Q4 评审 A-8：转不到时的运动输出字段——只有虚拟 A、O、增量（实轴字段一个都不留）；在线与重放同一套
AsmFields asmMotionFieldsVirtual(const AsmWorldPoints& w, const align::AlignOutputs& o);
AsmFields asmStageFields(const AsmStageOut& st, bool bWithInc);   // 20261011 ZJH Q4-T4 实轴字段（运动输出带增量；闭环对位只要目标）
// 20261013 ZJH Q9c-T3 拾取：料坐标系、槽、抓取位姿、料偏差、离示教的平移、判定超了没有；实轴（转得到时）——在线与重放同一套键。
// 20261013 ZJH Q9c 评审 A-I1：料偏差写输出版（plat = 逻辑平台：乘轴向，同计算的产品偏差 P）
AsmFields asmPickFields(const AsmPickFrame& f, int nSlot, const AsmPickSolved& s, const AsmStageOut& st, bool bWithStage, bool bLimitNg, const align::PlatformParam& plat);
AsmFields asmCalibWalkFields(const AsmCalibWalk& walk);                                        // 标定求解的输入：各相机、用的位置、点数、求精次数、基准轴位
AsmFields asmCalibSolveFields(const QVector<AsmCalibCamResult>& vec);                          // 标定求解的输出：逐相机分辨率、φ、残差、B、评价、镜像
// 20261011 ZJH 一组字段写进结果表（这个节点名下）
void asmPutFields(abi::ToolContext& ctx, const AsmFields& f);
// 20261011 ZJH 从结果表读回这个节点声明的输出字段（ok / err 不抄：它们另放在胶囊的结论里）
AsmFields asmFieldsFromTable(abi::ToolContext& ctx, const QVector<abi::FieldDesc>& vecFields);

// 20261011 ZJH 胶囊作用域：工步 run 里拿到运行时之后建一个，run 不论从哪个出口返回，收尾时都交一份胶囊——
// 输出与结论从结果表抄（done / fail 已经写好了）。能重放的计算工步算成时调 setReplay 带上重放上下文；没调（没算成）就记成
// 不能重放、原因「上次没算成」。本来就不能重放的工步（要拍照 / 动平台 / 写标定）构造时给原因
class AsmCapsuleScope {
public:
    // 20261011 ZJH psTool = 工具实例的生效参数（镜像里改过的键在构造时叠上去）；strNoReplay 非空 = 这种工步本来就不能重放
    AsmCapsuleScope(AsmRuntime& rt, abi::ToolContext& ctx, const QString& strType, const abi::ParamSet& psTool,
                    const QVector<abi::FieldDesc>& vecFields, const QString& strNoReplay = QString());
    ~AsmCapsuleScope();  // 20261031 ZJH 析构即收尾：从结果表抄输出与结论，交一份胶囊
    AsmCapsuleScope(const AsmCapsuleScope&) = delete;  // 20261031 ZJH 禁止拷贝：析构有交胶囊的副作用
    AsmCapsuleScope& operator=(const AsmCapsuleScope&) = delete;                   // 20261031 ZJH 禁止拷贝赋值
    void setInputs(const AsmFields& f) { m_cap.inputs = f; }                       // 给人看的输入
    void setReplay(const AsmRound& round, const AsmComputeIn* pIn = nullptr);       // 算成了：带上重放上下文

private:
    AsmRuntime&             m_rt;          // 运行时（交胶囊的地方）
    abi::ToolContext&       m_ctx;         // 本节点的上下文（收尾时从它的结果表抄）
    QVector<abi::FieldDesc> m_vecFields;   // 本节点声明的输出字段
    QString                 m_strNoReplay;  // 本来就不能重放的原因（空 = 计算工步）
    bool                    m_bReplay = false;   // 调过 setReplay
    AsmCapsule              m_cap;         // 攒着的胶囊
};

}   // namespace quartz::assembly
