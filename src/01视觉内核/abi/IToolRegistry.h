#pragma once
#include "ITool.h"
#include <functional>
#include <memory>
namespace quartz::abi {
// 20260902 ZJH 注册反转（spec §5.7）：主程序实现并递给插件，插件不链接主程序的注册表符号
class IToolRegistry {
public:
    using Factory = std::function<std::unique_ptr<ITool>()>;
    virtual ~IToolRegistry() = default;
    virtual bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) = 0;   // 重名一律拒绝
};
}
