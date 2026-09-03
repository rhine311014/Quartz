#pragma once
#include "FieldDesc.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include "ToolContext.h"
#include "ToolStatus.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::abi {
// 20260902 ZJH 算子唯一接口。新虚函数只准追加在末尾，改签名或插在中间必须升 kAbiVersion
class ITool {
public:
    virtual ~ITool() = default;
    virtual QString typeName() const = 0;
    virtual QString displayName() const = 0;
    virtual QString category() const = 0;                       // 采集 / 定位 / 测量 / 判定 / 通信 / 输出
    virtual const QVector<ParamSpec>& paramSpecs() const = 0;   // 静态声明，不跑也能问
    virtual QVector<FieldDesc> outputFields() const = 0;
    // 20260903 ZJH 收到的是宿主（Solution::setParam）已按 ParamSpec 校验并修正过的值集；算子可防御性再校验，
    // 但回显修正是宿主的事，算子不得依赖这里报错来提示用户（abi v2 契约）
    virtual bool applyParams(const ParamSet& params, QString* pErr) = 0;
    virtual ToolStatus run(ToolContext& ctx) = 0;              // 绝不抛异常
    virtual void save(QJsonObject& o) const = 0;
    virtual void load(const QJsonObject& o) = 0;
};
}
