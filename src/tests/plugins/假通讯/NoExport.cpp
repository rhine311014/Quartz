// 20261020 ZJH Q15a 评审 B-I7：不导出 quartzCommAbiVersion / quartzCommVTable 的 DLL——宿主该拒并说「缺少导出函数」
extern "C" __declspec(dllexport) int fakeCommNothing(void) {
    return 0;   // 20261020 ZJH 随便导出一个别的符号（链接器要有东西可导）
}
