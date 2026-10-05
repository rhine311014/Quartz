// 20261005 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（粗定位 / BvRoughLocate），对位 P1-5a 改写为 BV 粗定位的参数类
#pragma once
#include "BvRoughModel.h"   // 20261005 ZJH 模板数据模型与参数互转（06检测工具/00公共）
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <array>

namespace quartz::tools {

// 20261005 ZJH BV 粗定位的参数：分两级——
//   · 节点级：输入图键、运行时选第几个候补、候补 1..4 的 JSON、训练计数、单帧查找上限；
//     20261006 ZJH P1-5b 加：候补区间起点 / 终点 / 启用位图（对位引擎每拍临时下发，同一帧上逐个试）与软件 Gamma；
//   · 模板级：一个 101 工具的全部配置（方式、训练图、训练框、参考点、第二点、固定点模式、区域 / 几何训练参数、搜索参数）。
// 模板 0（基准）的模板级参数铺在顶层（界面的建模页、框选编辑器直接认 refImage / modelRoi / searchRoi 这几个键）；
// 候补 1..4 各是 candidates 数组里的一个对象（键与顶层模板级键逐字相同，缺的键取规格缺省，null = 该候补没配置）。
// 全部参数先过 ParamSet::validate（单键钳位、缺键填缺省），再过 bv::templateFromParams（跨键校验）——任何一处不过，整份拒绝、一个字不落地
class BvRoughLocateParams {
public:
    BvRoughLocateParams();                                       // 20261005 ZJH 构造即是一份全缺省、校验过的参数
    static const QVector<abi::ParamSpec>& specs();               // 20261005 ZJH 全部规格（节点级 + 模板级）
    static const QVector<abi::ParamSpec>& templateSpecs();       // 20261005 ZJH 模板级子集（候补 JSON 的每一项按它校验）
    bool fromSet(const abi::ParamSet& params, QString* pErr);    // 20261005 ZJH 校验并落地；失败时本对象一个字不改
    void toJson(QJsonObject& o) const;                           // 20261005 ZJH 按规格逐键写出（三处天然同步：写的就是校验过的那份）
    void fromJson(const QJsonObject& o);                         // 20261005 ZJH 读回（坏 JSON 保持原值）
    QString imageFrom() const { return m_strImageFrom; }         // 20261005 ZJH 输入图键
    int     candidate() const { return m_nCandidate; }           // 20261005 ZJH 运行时选的候补下标 0..4
    int     trainRequest() const { return m_nTrainRequest; }     // 20261005 ZJH 训练计数（递增 = 全部重训）
    int     timeoutMs() const { return m_nTimeoutMs; }           // 20261005 ZJH 单帧查找上限（毫秒，≤ 3000）
    // 20261006 ZJH P1-5b 候补循环（对位引擎每拍临时下发，BV 04 §4.3 线程层）：起点 −1 = 不走区间（按 candidate 单选）、
    // −2 = 待命（同一位置工位里对位请求的是另一个定位节点，本节点这一拍不搜）、0..4 = 区间起点
    int     candStart() const { return m_nCandStart; }
    int     candEnd() const { return m_nCandEnd; }               // 20261006 ZJH 区间终点（闭区间；小于起点按起点）
    int     candMask() const { return m_nCandMask; }             // 20261006 ZJH 候补启用位图（位 j = 模板 j；模板 0 恒参与，不看位 0）
    double  gamma() const { return m_dGamma; }                   // 20261006 ZJH 软件 Gamma（1 = 不变换；≤0 也按不变换）
    // 20261005 ZJH 第 j 个模板的配置（j 越界按 0）
    const bv::BvRoughTemplate& slot(int j) const { return m_arrSlots[static_cast<size_t>(j >= 0 && j < bv::kBvCandidateCount ? j : 0)]; }
    // 20261005 ZJH 第 j 个模板是否配置了（模板 0 恒真；候补看 JSON 里是不是对象）
    bool slotConfigured(int j) const { return j >= 0 && j < bv::kBvCandidateCount && m_arrConfigured[static_cast<size_t>(j)]; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");   // 20261005 ZJH 输入图键（缺省接图像源）
    int     m_nCandidate = 0;                                     // 20261005 ZJH 选中的候补
    int     m_nTrainRequest = 0;                                  // 20261005 ZJH 训练计数
    int     m_nTimeoutMs = 2000;                                  // 20261005 ZJH 单帧查找上限
    int     m_nCandStart = -1;                                    // 20261006 ZJH 候补区间起点（−1 不走区间、−2 待命）
    int     m_nCandEnd = -1;                                      // 20261006 ZJH 候补区间终点
    int     m_nCandMask = 31;                                     // 20261006 ZJH 候补启用位图（缺省五个全启用）
    double  m_dGamma = 1.0;                                       // 20261006 ZJH 软件 Gamma（缺省不变换）
    std::array<bv::BvRoughTemplate, bv::kBvCandidateCount> m_arrSlots;   // 20261005 ZJH 五个模板的配置
    std::array<bool, bv::kBvCandidateCount> m_arrConfigured{};           // 20261005 ZJH 五个模板是否配置
    abi::ParamSet m_setChecked;                                   // 20261005 ZJH 校验过的整份参数（toJson 照它写）
};

}   // namespace quartz::tools
