#pragma once
// 20261010 ZJH Q1-9 把主干的五个内置工具注册进工具注册表（ADR 0002：进程内工厂，不做插件、不升 ABI）。
// 组合根（main / 无界面运行器）在载入插件之前或之后各调一次都行——同名先到先得，内置类型名都带 Asm 前缀不会撞插件
#include "AsmRuntime.h"
#include "ToolRegistry.h"
#include <QString>
#include <memory>

namespace quartz::assembly {

// 20261010 ZJH 注册 AsmAction / AsmCapture / AsmSolve / AsmClosedLoop / AsmRecheck；工厂各持一份运行时目录。任一个注册不上返回 false
bool registerAssemblyTools(vision::ToolRegistry& registry, std::shared_ptr<AsmRuntimeDirectory> pDir, QString* pErr);

}   // namespace quartz::assembly
