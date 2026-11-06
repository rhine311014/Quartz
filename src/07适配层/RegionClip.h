#pragma once
// 20261106 ZJH 界面线程撑大区域裁剪范围的转交口。界面不直连引擎层（TestSourceRules「依赖方向」：09 只许经 07 用 02），
// 这里只原样转给 HalconEngine::ensureRegionClipFits——为什么要撑、什么时候撑，见 HalconEngine.h 那条注释
#include "HalconEngine.h"
#include <HalconCpp.h>

namespace quartz::ui {

// 20261106 ZJH HalconView 换上图（实况帧 / 静态调机图 / 替身）时调：图多半在别的线程建，界面线程之后在这张图上
// 涂掩模、框选区生成的区域，按界面线程自己的裁剪范围裁，不撑就可能被裁成 128×128
inline void ensureRegionClipFits(const HalconCpp::HImage& hoImage) {
    vision::HalconEngine::ensureRegionClipFits(hoImage);   // 20261106 ZJH 原样转交（空图 / 未初始化句柄由它自己不动）
}

}
