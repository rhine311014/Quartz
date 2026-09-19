#pragma once
// 20260919 ZJH 标准形状建模（用户 09-19 点名看创科）：创科 CKVisionBuilder 的模板设置对话框顶部那一排
// 「使用输入图像 | 打开图像… | **标准形状…** | 裁剪图像 | 预处理…」里的第三个。
//
// 它解决的是一类真问题：**手边还没有样品**。定位用的基准标记（Mark 点）绝大多数就是圆、方、十字、圆环
// 这几种规规矩矩的几何形状；图纸上写着 φ2 mm 的圆，标定出来是 120 px——那就没有任何理由非得先拍一张实物图、
// 再从里面框一块出来。直接按理想形状合成一张图去建模，得到的模型甚至比从实拍图里抠的更干净
// （没有噪点、没有光照不均、边缘是理想阶跃）。
//
// 20260919 ZJH 一条要说在前面的限度：合成模型**只适合基准标记这类标准件**。真实零件的轮廓永远与图纸有出入
// （倒角、毛刺、铸造圆角），拿理想形状去匹实物会在分数上吃亏。所以界面上这颗按钮的措辞是
// 「用标准形状（Mark 点）」而不是笼统的「用形状建模」——把适用范围写在按钮上，比写在帮助文档里管用。
//
// 纯函数，不碰界面与文件，TestStandardShape.cpp 用离屏断言钉住
#include <HalconCpp.h>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace quartz::ui {

struct StandardShapeSpec {
    QString strKind = QStringLiteral("circle");   // circle / rect / cross / ring
    double  dSize = 120.0;                        // 外接尺寸（px）：圆与圆环是直径，方是边长，十字是全长
    double  dInnerRatio = 0.5;                    // 圆环内径占外径的比例（只 ring 用）
    double  dArmRatio = 0.25;                     // 十字臂宽占全长的比例（只 cross 用）
    bool    bLightOnDark = true;                  // 真 = 亮图形暗底（最常见）；假 = 反过来
};

// 20260919 ZJH 可选的形状与它们的中文名。界面直接拿去填下拉，不在别处再写一份
QStringList standardShapeKinds();               // {"circle","rect","cross","ring"}
QString     standardShapeLabel(const QString& strKind);   // 「圆」「方」「十字」「圆环」

// 20260919 ZJH 合成一张图：nW×nH 的画布，图形摆正中。
// pRoi 回填图形的外接框**再外扩一圈**——与自动建议同一条理由：形状匹配匹的是梯度，
// 贴着图形边缘切会把最有用的那一圈边界切掉一半。
// 画布尺寸给不合理（小于图形本身）时按图形放大到能装下，不报错——用户填的是"我要多大的圆"，
// 画布多大是我们的事
bool renderStandardShape(const StandardShapeSpec& spec, int nWidth, int nHeight,
                         HalconCpp::HImage* pOut, QVariantMap* pRoi, QString* pErr);

}   // namespace quartz::ui
