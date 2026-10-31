#pragma once
#include "ITool.h"
#include <functional>
#include <memory>
namespace quartz::abi {
// 20260902 ZJH 注册反转（spec §5.7）：主程序实现并递给插件，插件不链接主程序的注册表符号
class IToolRegistry {
public:
    using Factory = std::function<std::unique_ptr<ITool>()>;  // 20261031 ZJH 算子工厂：每调一次造一个新的算子实例
    virtual ~IToolRegistry() = default;                       // 20261031 ZJH 虚析构：经基类指针销毁实现类时不漏析构
    virtual bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) = 0;   // 重名一律拒绝
};
}
