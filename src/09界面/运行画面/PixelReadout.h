#pragma once
// 20260925 ZJH B1（阿丘 txck.png：画布左下常驻「W:1920 H:1080 | x:166 y:-52 | Gray:165」）：
// 鼠标所在像素的读数文字。调阈值时最常问的一句就是「这一块到底多亮」——原先只能靠猜，
// 或者去 HDevelop 里另开一遍图。纯函数，TestPixelReadout.cpp 在测试进程里直接跑。
//
// 读的是**画面上这张底图**，前缀「底图」写明这一点：节点设置窗口的底图是源图，而节点实际读的是
// imageFrom 指向的图（可能是预处理之后的）；两者不同时，读数说的是底图（Ruling B1）
#include <QString>
#include <QVector>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// nW / nH   —— 底图尺寸；任一 <= 0 = 没有底图，返回空串
// bInside   —— 鼠标是否在图内；不在时只报尺寸
// nRow/nCol —— 像素坐标（行、列）；读数写 x = 列、y = 行，与 HALCON / 阿丘一致
// vecVals   —— 该像素各通道的值：1 通道写「灰度」，3 通道写「RGB a,b,c」，其余逗号相连；空 = 取不到，不写值
// strLabel  —— 读数前缀，说明读的是哪张图。20260925 ZJH B5：预览可切「底图 / 输入 / 输出」，前缀跟着切，
//              免得用户对着输出图读数、却以为读的是底图
QString pixelReadoutText(int nW, int nH, bool bInside, int nRow, int nCol, const QVector<double>& vecVals,
                         const QString& strLabel = QCoreApplication::translate("quartz::ui::PixelReadout", "底图"));

// 20260929 ZJH 16 位显示：单个像素值的文字——整数值（8 / 16 位图、带负号的 int2）不带小数，浮点给 5 位有效数字。
// 原是 pixelReadoutText 内部的匿名函数；GL 引擎的读数（GlImageView → ViewToolBar）也用它，两个引擎报出的数字写法一致
QString pixelValueText(double dValue);

}
