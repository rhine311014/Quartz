#pragma once
#include "DeblurParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260923 ZJH **单图去模糊**（用户 09-23 点名）。原理、三种方式的分工、以及
// 「为什么它救不了高低差造成的模糊」全部写在 DeblurParams.h 的头注里，不在这里重复。
//
// 产出一张图 `image` 进结果表，下游把自己的「输入图键」指过来接着用——
// 与二值化/预处理同一个形态：主产物是图，处在链条前端。
//
// 无状态：每轮只按参数算一次，不缓存任何东西
class DeblurTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Deblur"); }  // 20261031 ZJH 类型名：注册表与配方都按它认这个算子
    QString typeName() const override { return staticTypeName(); }        // 20261031 ZJH 实例上问类型名，与静态的同一个
    QString displayName() const override { return QStringLiteral("去模糊"); }  // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("采集"); }      // 20261031 ZJH 算子分类：主产物是图，归采集
    // 20261031 ZJH 参数规格表（键、类型、范围、缺省），静态声明，不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DeblurParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                  // 20261031 ZJH 本算子写进结果表的输出字段声明
    // 20261031 ZJH 收下宿主给的参数：直接交给参数类解析并写进成员
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 每帧去模糊一次并写结果，不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }        // 20261031 ZJH 把当前参数写进 JSON 对象
    void load(const QJsonObject& o) override { m_params.fromJson(o); }      // 20261031 ZJH 从 JSON 对象读回参数
private:
    DeblurParams m_params;  // 20261031 ZJH 当前生效的参数（本算子唯一的状态）
};

}   // namespace quartz::tools
