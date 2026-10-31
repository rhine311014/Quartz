#pragma once
#include "RectifyParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260913 ZJH M6a 几何校正（A-02）。与预处理的分工：预处理改灰度，本节点改几何。
// 三种模式与各自的用途见 RectifyParams.h 的头注。无状态：每轮只按参数与基准重采样一次
class RectifyTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Rectify"); }  // 20261031 ZJH 类型名：方案文件与插件登记都按它认这个算子
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 接口要的类型名，与静态版同一个串
    QString displayName() const override { return QStringLiteral("几何校正"); }  // 20261031 ZJH 界面上显示的中文名
    // 20260913 ZJH 与预处理同归「采集」：都处在链条前端、产出的是图而不是测量读数
    QString category() const override { return QStringLiteral("采集"); }
    // 20261031 ZJH 参数规格表（静态声明，不跑也能问），属性面板按它渲染
    const QVector<abi::ParamSpec>& paramSpecs() const override { return RectifyParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;  // 20261031 ZJH 声明的输出字段：图、图幅、标定档的像素尺寸与原点等
    // 20261031 ZJH 收参数：交给参数类校验并写进成员，失败时 pErr 带原因、成员不动
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;    // 20261031 ZJH 跑一轮：按模式出一张图，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }  // 20261031 ZJH 存盘：参数写进方案 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }  // 20261031 ZJH 读盘：从方案 JSON 恢复参数
private:
    RectifyParams m_params;  // 20261031 ZJH 本节点的全部参数（算子无别的状态）
};

}   // namespace quartz::tools
