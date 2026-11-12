#pragma once
// 20260919 ZJH P3「自动建议」（用户 09-19「研究下大厂的做法」）：对标 MVTec MERLIC 的 **easyTouch**——
// 鼠标在图上划过，软件自动把可能的目标高亮出来，点一下就选中，不配任何参数。
//
// 我们做不到"鼠标划到哪就猜到哪"（那要一套随光标位置增量求解的机制），但能做到它的**一半、也是最值钱的
// 那一半**：打开建模页时先替用户猜一个框，虚线摆出来，点一下接受、拖一下改。用户面对的不再是一张白图
// 加一个左上角看不见的小框，而是一个"大致对了、改改就能用"的建议。
//
// 猜法用的全是我们自己已有的东西（09-18 P3 那五个节点的同一批算子）：大津法二值化 → 形态学去噪 →
// 最大连通域 → 外接框。**两个极性都试**，选其中更像"一个零件"的那个。
//
// 20260919 ZJH 猜不出来时必须**明说猜不出来**，不能返回一个凑合的框：
// 一个错的建议比没有建议更糟——用户会以为软件已经替他找对了，直接按下一步，到产线上才发现模型是背景。
// 所以 bValid=false 时调用方明说猜不出来、保持原框（20261111 ZJH S5：原来写的「退回 centeredRoi 那个图正中三分之一」随窗口建模页删除）。
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>

namespace quartz::ui {

struct RoiSuggestion {
    bool        bValid = false;   // 假 = 猜不出来，调用方保持原框不动（20261111 ZJH S5：原来写的「退回 centeredRoi」已随窗口建模页删除）
    QVariantMap roi;              // 原图坐标系的 r1/c1/r2/c2（bValid 为假时为空）
    QString     strWhy;           // 猜出来的依据，或猜不出来的原因——两种都要能说给用户听
    double      dCoverage = 0.0;  // 建议框占图幅的比例，供界面显示"框住了约 x%"
};

// 20260919 ZJH 在一张工作图上猜一个模型框。
// 大图先缩到长边 512 再猜（2000 万像素图上做连通域要好几秒，而猜一个框根本不需要那个精度），
// 结果按缩放比放回**原图**坐标——调用方拿到的框可以直接提交给 modelRoi。
// 纯函数、不碰文件系统与界面，TestModelSuggest.cpp 用合成图离屏钉住
RoiSuggestion suggestModelRoi(const HalconCpp::HImage& hoImage);

}   // namespace quartz::ui
