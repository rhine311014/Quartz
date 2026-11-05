#pragma once
// 20261011 ZJH Q2a-T9 卡槽区的内置节点「拍照阶段」（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-7）。
// 挂在位置工位 / 记录工位里：参数 phase 由位置端口每次拍照临时下发（跑完自动恢复；单独试跑这个工位时用存着的值），
// 输出几个布尔给阶段门当条件源。不读运行时、不判 NG（不写 ok）——它只是把「这一拍是为什么拍的」告诉同工位的门
#include "ITool.h"

namespace quartz::assembly {

// 20261031 ZJH 卡槽区「拍照阶段」节点：只把这一拍的阶段告诉同工位的门
class AsmShotPhaseTool : public abi::ITool {
public:
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    QString category() const override;     // 20261031 ZJH 工具分类（装配）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
    void save(QJsonObject& o) const override;                    // 20261031 ZJH 把生效的参数写进方案 JSON
    void load(const QJsonObject& o) override;                    // 20261031 ZJH 从方案 JSON 读回参数（不在这里校验，下次 applyParams 再核）

private:
    int m_nPhase = 0;   // 这一拍的阶段（0 拍目标 / 1 拍对象 / 2 复检 / 3 标定）
};

}   // namespace quartz::assembly
