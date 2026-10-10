#pragma once
// 20261011 ZJH Q2a-T9 卡槽区的内置节点「拍照阶段」（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-7）。
// 挂在位置工位 / 记录工位里：参数 phase 由位置端口每次拍照临时下发（跑完自动恢复；单独试跑这个工位时用存着的值），
// 输出几个布尔给阶段门当条件源。不读运行时、不判 NG（不写 ok）——它只是把「这一拍是为什么拍的」告诉同工位的门
#include "ITool.h"

namespace quartz::assembly {

class AsmShotPhaseTool : public abi::ITool {
public:
    QString typeName() const override;
    QString displayName() const override;
    QString category() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override;
    void load(const QJsonObject& o) override;

private:
    int m_nPhase = 0;   // 这一拍的阶段（0 拍目标 / 1 拍对象 / 2 复检 / 3 标定）
};

}   // namespace quartz::assembly
