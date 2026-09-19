#pragma once
#include <QString>
#include <HalconCpp.h>

namespace quartz::tools {

// 20260919 ZJH 8 位灰度 BMP 的快速读取（用户 09-19：「压到 ms 级，半导体最在意 TT」）。
//
// 为什么要自己读：20 MP（5472×3648）的 8 位 BMP，HALCON `read_image` 实测 **17.2 ms**，
// 而且这 17.2 ms 与磁盘无关——反复读同一张（OS 文件缓存全命中）仍是 17.6 ms，说明花在
// 它自己的解析与内存搬运上。自己读 = fread 3.3 ms + 行翻转 1.4 ms + gen_image1_extern 0.02 ms
// = **4.8 ms**，与 `read_image` 的结果逐像素比对差异 0 个。换格式救不了：同一张图存成 png
// 要 59 ms、tiff 23 ms，bmp 已经是最快的那个。后台预读也救不了：主线程在做 20 MP 的活时
// 内存带宽已经吃满，预读只省下 2 ms。
//
// 适用范围刻意收得很窄——**只认 8 位灰度调色板、不压缩的 BMP**，其余一切（24 位、RLE、
// 伪彩色调色板、头部对不上、文件被截断）一律返回 false 交回 `read_image`。宁可慢，不可读出花图。
//
// 应急开关：环境变量 QUARTZ_FAST_BMP=0 可整体关掉这条快路径（与 QUARTZ_HALCON_MEM_CACHE 同一路数）。
//
// 像素内存：走 `gen_image1_extern` 零拷贝，缓冲由 HALCON 在删图时经 ClearProc 回收
// （文档规定签名 void(void*)、__cdecl；实测 200 次建图回调 200 次，不泄漏）。
// 绝不复用缓冲——那张图交出去之后，下游节点、显示线程、存图都可能还握着它。
//
// 返回 true 表示 *pOut 已经是读好的图；返回 false 表示"这张图我不处理"，调用方照旧走 read_image。
// 注意 false 不区分"不适用"与"文件坏了"：两种情况都该交给 read_image，由它给出统一的错误文本。
bool fastReadGrayBmp(const QString& strPath, HalconCpp::HImage* pOut);

}
