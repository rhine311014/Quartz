#pragma once
// ============================================================================
// 20261012 ZJH Q8 机台示意的组合根接线（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.5）。
// main.cpp 的装配界面钩子（fnMachine / fnSetMachine / fnImportDxf）与界面用例台架共用这一份。
//
// 线程：全部只在界面线程调——方案归界面线程所有；运行时的标定库带锁、引擎变量取快照。读 DXF 走 HALCON：导入时读一次（大图可能几百毫秒），
// 之后示意用缓存（文件没变不重读）；大小上限 20 MB 在 asmReadDxf 里核（20261012 ZJH Q8 评审 A-M4）。
// 取数（裁定 Q8-R6）：示意只读标定与引擎变量，不拍照、不读实时轴位。装配上了取运行时手里那份（最新）；没装配上读盘
//（recipes/assembly/<工位>/calib.json 与当前品种的 .vars.json，同向导的取标定那条路）。工件外形按缓存读（文件没变不重读）。
// ============================================================================
#include "AsmMachine.h"    // assembly::AsmMachineScene：示意
#include "AssemblyDef.h"   // assembly::AsmMachineDef：机台设置

#include <QString>
#include <memory>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明，免得头文件拉进整个方案定义
}
namespace quartz::assembly {
class AsmRuntime;  // 20261031 ZJH 前置声明，示意取运行时手里的标定与变量
}

namespace quartz::app {

// 20261012 ZJH 工位数据目录：<配方根>/assembly/<工位（Windows 非法字符换全角）>（同装配器 dataDirOf）
QString assemblyDataDir(const QString& strRecipesRoot, const QString& strStation);

// 20261012 ZJH 现算一个装配工位的机台示意：定义取方案；标定、引擎变量 pRt 非空取运行时、为空读盘；工件外形按缓存读。
// 工位不在 / 不是装配工位 / 定义读不出：只出一条说明
assembly::AsmMachineScene assemblyMachineScene(const vision::Solution& sol, const QString& strStation, const QString& strRecipesRoot,
                                                const std::shared_ptr<assembly::AsmRuntime>& pRt);

// 20261012 ZJH 改机台设置（摆放、机械手范围、清掉工件外形）：写进方案、置脏、记审计（照旧中文）。失败方案不动；没变不记审计
bool setAssemblyMachineSettings(vision::Solution* pSol, const QString& strStation, const assembly::AsmMachineDef& machine, QString* pErr);

// 20261012 ZJH 导入 DXF：先核工位与现有机台设置、大小（≤ 20 MB）、读得出，才拷进工位数据目录（原子换上），再写方案
//（文件名、原文件名；摆放保持原样——重导一版改过的图不丢已调好的位置）、记审计。任何一步失败方案不动。
// 20261012 ZJH Q8 评审 A-I2：文件名 = workpiece-<内容 SHA-1 前 12 位>.dxf（数据目录按工位名全局共用，换型的几份方案不互相覆盖；旧文件不删）
bool importAssemblyDxf(vision::Solution* pSol, const QString& strStation, const QString& strRecipesRoot, const QString& strSrcPath, QString* pErr);

}   // namespace quartz::app
