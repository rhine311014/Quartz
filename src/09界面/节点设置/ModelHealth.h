#pragma once
// 20260919 ZJH 模型区体检（用户 09-19「训练模型还是很麻烦」，点名看创科/奥普特/大恒之后）。
//
// 由来：大恒 GxCtrlSys 的 `QShapeModelTeachWidget` 里有一个 `getDifferenceMeanGray(image, region)`——
// 拿区域内平均灰度与区域外平均灰度相减，用这个差去判"这块能不能用"。这个想法是对的，但对**形状匹配**
// 还不够：形状匹配匹的是**梯度**，一块与背景灰度差很大却内部平坦的区域（比如一整块白漆）照样建不出好模型。
// 所以这里量两件事：
//   · 反差 —— 区域内外平均灰度差（大恒那一手，照"这块根本没从背景里凸出来"）；
//   · 边缘 —— 区域内 Sobel 幅值的高分位与超阈占比（照"这块没有可匹的轮廓"，以及反过来的"全是纹理"）。
//
// 为什么值得做成一次**事前**体检而不是等训练完看点数：训练一张 20 MP 的图要几秒，而"框错了地方"这件事
// 在框完的那一刻就已经定了。本项目 09-17 栽过的那个坑正是后者——点阵纹理件框进去 549243 个模型点，
// 训练"成功"了、跑起来却又慢又不准。占比超上限这一条就是专门照它的。
//
// 纯函数，不碰界面与文件，TestModelHealth.cpp 用合成图离屏钉住
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>

namespace quartz::ui {

struct ModelHealth {
    bool    bValid = false;      // 假 = 量不出来（没图/框不合法），strVerdict 说原因
    bool    bWarn = false;       // 真 = 这块多半做不出好模型，界面要把这句话标红
    double  dContrast = 0.0;     // 区域内外平均灰度差（0~255）
    double  dEdgeP95 = 0.0;      // 区域内 Sobel 幅值的 95 分位
    double  dEdgeRatio = 0.0;    // 区域内幅值超阈的像素占比（0~1）
    QString strVerdict;          // 一句人话：好在哪 / 差在哪 / 该怎么办
};

// 20260919 ZJH 按当前工作图与模型框做一次体检。roi 用 r1/c1/r2/c2 四个键（全项目统一口径）。
// 大图先缩到长边 1024 再量：体检要的是"量级对不对"，不是像素精度，而建模页是用户拖框时**每次都要刷新**的地方
ModelHealth checkModelRoi(const HalconCpp::HImage& hoImage, const QVariantMap& roi);

}   // namespace quartz::ui
