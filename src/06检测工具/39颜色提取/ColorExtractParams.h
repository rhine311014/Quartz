#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision 的 ColorExtract）：本项目的**第一个彩色节点**。
//
// 在此之前，全项目对彩色图只做一件事：`rgb1_to_gray` 直接压成灰度，颜色信息当场丢光。
// 于是这几类活一件都干不了：
//   · 线束/端子的**线序**检查——红蓝棕黄的顺序对不对，灰度图里几根线一模一样。
//   · 指示灯**亮的是哪一个颜色**——红灯绿灯在灰度图上可能一样亮。
//   · 药片/糖果/塑件的**混料**——同形状不同色，灰度分不开。
//   · 某个颜色的**面积占比**——印刷偏色、喷涂漏喷。
//
// 两种模式：
//   · channel（通道提取）—— 取出 R/G/B/H/S/V 中的一个通道当灰度图交给下游。最常用的是 S（饱和度）：
//     彩色件在 S 通道上与灰白底的反差远大于亮度上的反差，二值化一刀就切开了。
//     H（色调）适合"分辨是哪个颜色"，但它是环形量（0 和 255 都是红），跨红色的件要小心。
//   · distance（颜色距离）—— 给一个参考颜色，逐像素算它到这个颜色的 RGB 欧氏距离，输出一张
//     "越像越暗"的距离图。配合容差就得到"这个颜色的区域"，占比可以直接判。
//     比逐通道设上下限好用：一个容差顶三对阈值，而且不会因为整体明暗漂移而全线失守。
//
// 输入**必须是三通道彩色图**。灰度图进来时报一句人话——把"节点静默输出一张全黑图"
// 换成"这个节点要彩色图，你上游给的是灰度"，现场少查半小时。
class ColorExtractParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString mode() const { return m_strMode; }
    QString channel() const { return m_strChannel; }
    double  refR() const { return m_dRefR; }
    double  refG() const { return m_dRefG; }
    double  refB() const { return m_dRefB; }
    double  tolerance() const { return m_dTolerance; }
    bool    binaryOut() const { return m_bBinaryOut; }
    double  ratioMin() const { return m_dRatioMin; }
    double  ratioMax() const { return m_dRatioMax; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strMode = QStringLiteral("channel");
    QString m_strChannel = QStringLiteral("s");
    double  m_dRefR = 255.0, m_dRefG = 0.0, m_dRefB = 0.0;   // 缺省参考色取纯红：最常见的指示灯/线色
    double  m_dTolerance = 60.0;
    bool    m_bBinaryOut = false;
    double  m_dRatioMin = -1.0e9, m_dRatioMax = 1.0e9;
};

}   // namespace quartz::tools
