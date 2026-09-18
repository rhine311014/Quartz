#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision 的 ImageArithmetic）：**两张图之间**的像素级运算。
// 这是本项目此前完全缺的一类——预处理、几何校正、表面纹理都是"一张图进、一张图出"，
// 没有任何节点能把两张图放在一起算。
//
// 现场用途（每一种运算都对应一类真问题）：
//   · sub / absdiff（相减 / 绝对值差）—— **有无检测与异物比对**：同一工位拍两张（有件/无件、
//     上料前/后、两种光源），相减之后只剩变化的那一块。与差分比对节点的分工：那个要先训练一个
//     统计模型（多张 OK 图的均值与方差），本节点不训练、就当场比两张，适合"参照物这一轮才拍到"的场合。
//   · add（相加）—— 多次曝光/多光源累加，把暗处提亮。
//   · mult（相乘）—— 拿一张二值图当**掩模**去乘原图：掩模外的像素归零，等于"只保留这块区域的灰度"。
//     配合二值化节点，这是最省事的"按区域裁灰度"的做法。
//   · weighted（加权融合）—— 按权重混两张，常用于把增强图与原图按比例调和，避免增强过头。
//
// 两张图**必须同尺寸**（HALCON 的逐像素算子要求）。不同尺寸时报一句说清两边图幅的人话，
// 不做自动缩放——那是在替用户猜，而缩放会静默改变量测口径。
class ImageMathParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString imageFromB() const { return m_strImageFromB; }
    QString op() const { return m_strOp; }
    double  weightA() const { return m_dWeightA; }
    double  weightB() const { return m_dWeightB; }
    double  offset() const { return m_dOffset; }
    double  meanMin() const { return m_dMeanMin; }
    double  meanMax() const { return m_dMeanMax; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strImageFromB;   // 20260918 ZJH 缺省空串：必须由用户指定第二张图，猜一个只会静默算错
    QString m_strOp = QStringLiteral("absdiff");
    double  m_dWeightA = 0.5, m_dWeightB = 0.5, m_dOffset = 0.0;
    double  m_dMeanMin = -1e9, m_dMeanMax = 1e9;
};

}   // namespace quartz::tools
