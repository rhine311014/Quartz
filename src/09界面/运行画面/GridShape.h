#pragma once
// 20260907 ZJH U1-c Task 1（简报 §Step 3，设计 §2.1）：网格排布——工位数 → 行列，供运行画面多工位网格铺工位用。
// 纯函数、不依赖 Qt/HALCON 任何类型，StationGrid（Task 2）按此结果决定 QGridLayout 的行列数

namespace quartz::ui {

// 20260907 ZJH 行列结果：默认值 1×1（0/1 工位或调用前的兜底状态），行列恒 ≥ 1，调用方可放心直接拿去做
// 除法/取模而不必再判空
struct GridShape {
    int nRows = 1;   // 网格行数
    int nCols = 1;   // 网格列数
};

// 20260907 ZJH 工位数 → 行列（设计 §2.1）：0/1→1×1；2→1×2（横排，两工位并排比竖排顺手）；3–4→2×2；
// 5–6→2×3；7–9→3×3；>9 同样封顶 3×3——调用方（StationGrid）只铺前 9 个工位，超出部分本任务不处理分页/滚动
GridShape gridShape(int nStations);

}
