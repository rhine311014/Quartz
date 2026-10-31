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
// 20260902 ZJH 算子唯一接口。
// 20260929 ZJH 规范审查 P0-7：原注释「新虚函数只准追加在末尾，改签名或插在中间必须升 kAbiVersion」只对了一半——
// ITool 由**插件实现、宿主调用**：末尾追加一个虚函数，旧插件的虚函数表里根本没有那个槽位，宿主一调就越界；
// 而加载器只比 kAbiVersion，不升版就拦不住。所以对本接口，**任何**改动（追加 / 改签名 / 调顺序 / 改缺省实现）都必须升
// kAbiVersion，与 ToolPluginAbi.h「任何契约改动即 +1」同一口径。src/tests/TestAbi.cpp 钉着本接口的纯虚函数集合
// 与跨 DLL 结构的尺寸，一变就编不过或红——那时改快照的同一个提交里必须同时升版
class ITool {
public:
    virtual ~ITool() = default;  // 20261031 ZJH 虚析构：宿主经基类指针销毁插件里的实现类
    virtual QString typeName() const = 0;                       // 20261031 ZJH 类型名，注册表与方案文件按它找工厂，全局唯一
    virtual QString displayName() const = 0;                    // 20261031 ZJH 给用户看的工具名
    virtual QString category() const = 0;                       // 采集 / 定位 / 测量 / 判定 / 通信 / 输出
    virtual const QVector<ParamSpec>& paramSpecs() const = 0;   // 静态声明，不跑也能问
    virtual QVector<FieldDesc> outputFields() const = 0;        // 20261031 ZJH 本算子输出哪些字段（自描述），下游按它挑字段
    // 20260903 ZJH 收到的是宿主（Solution::setParam）已按 ParamSpec 校验并修正过的值集；算子可防御性再校验，
    // 但回显修正是宿主的事，算子不得依赖这里报错来提示用户（abi v2 契约）
    virtual bool applyParams(const ParamSet& params, QString* pErr) = 0;
    virtual ToolStatus run(ToolContext& ctx) = 0;              // 绝不抛异常
    virtual void save(QJsonObject& o) const = 0;               // 20261031 ZJH 把算子自己的状态写进方案 JSON
    virtual void load(const QJsonObject& o) = 0;               // 20261031 ZJH 从方案 JSON 读回算子自己的状态
};
}
