#pragma once
// 20260913 ZJH M4-P5 Task17：发送结果算子（A-42）。按模板拼报文并经通道发出。
// 只产载荷——起止符与校验归通道的协议加，见 SendResultParams.h 的职责分界注释
#include "ITool.h"
#include "SendResultParams.h"
namespace quartz::tools {
// 20261031 ZJH 发送结果算子：按模板展开报文，经方案里的通道发出
class SendResultTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("SendResult"); }  // 20261031 ZJH 类型名（注册表与方案文件里的键），静态版给登记用
    QString typeName() const override { return staticTypeName(); }            // 20261031 ZJH 类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("发送结果"); }   // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("通信"); }        // 20261031 ZJH 工具箱里归在「通信」类
    const QVector<abi::ParamSpec>& paramSpecs() const override { return SendResultParams::specs(); }  // 20261031 ZJH 参数规格表（界面按它渲染属性）
    QVector<abi::FieldDesc> outputFields() const override;                    // 20261031 ZJH 声明本节点输出的结果字段
    // 20261031 ZJH 装参数：交给参数类（不校验，恒接受）
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                      // 20261031 ZJH 跑一帧：展开模板、加结束符、经通道发出
    void save(QJsonObject& o) const override { m_params.toJson(o); }          // 20261031 ZJH 参数存进方案文件
    void load(const QJsonObject& o) override { m_params.fromJson(o); }        // 20261031 ZJH 从方案文件读回参数
private:
    SendResultParams m_params;  // 20261031 ZJH 当前生效的参数
};
}
