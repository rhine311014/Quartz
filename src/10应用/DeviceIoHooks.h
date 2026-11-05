#pragma once
// 20260929 ZJH M9 C6d：设备窗口 IO 页的三个钩子——读设备此刻的样子、手动写一路输出、手动设一路光源（后两个记审计：旧 → 新）。
// 从组合根（main.cpp）抽出来，好在用例里接真装配器与假 IO 插件测。设备归装配层（重建会换掉）：每次按名字现取、不缓存指针；
// IoDevice 的读写本身线程安全，这几个钩子都在界面线程上调
#include "DeviceWindow.h"   // ui::DeviceHooks / ui::IoSnapshot

namespace quartz::vision {
class Solution;   // 20261029 ZJH 审核 A6-6：手动写输出前查这根线被谁占着（方案里的结果线、同步线、塔灯、装配握手线）
}

namespace quartz::app {

class SolutionAssembler;

// 20260929 ZJH 往 pHooks 里装 fnIoSnapshot / fnIoWrite / fnIoLight；pAssembler 要比 pHooks 里的钩子活得久（组合根里两者同一个栈帧）
// 20261029 ZJH 审核 A6-6：pSol 给了（组合根给当前方案，要比钩子活得久）时，产线在跑（装配器起着）就不许手动写被占用的输出线——
// 20261029 ZJH 占用口径同装配期 asmCheckIoLineClaims（工位 OK / NG 线、相机同步线、塔灯、装配数字 I/O 握手线），拒并点名「这是谁的哪根线」；停着照常写。空 = 不核（老用例）
void installIoHooks(ui::DeviceHooks* pHooks, SolutionAssembler* pAssembler, const vision::Solution* pSol = nullptr);

}
