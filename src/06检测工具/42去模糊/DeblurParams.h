#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260923 ZJH **单图去模糊**（用户 09-23：「这个工具应该是在当前图片上把模糊的那一部分变清晰吧，
// 不需要升降 Z 轴拍两次」——他指的是景深融合，而那个确实非拍多张不可；这个节点才是他要的东西）。
//
// **先把物理说清楚，免得用错**：
//   镜头把一个物点的光摊成一个圆斑（散焦），高频细节就此**离开了传感器**。
//   「凭空把糊的变清楚」做不到——那是在造不存在的信息。
//   但**反卷积**不是凭空造：模糊是一次卷积，只要那部分信号还没被噪声与量化淹没，
//   就能解回来一部分。这是本节点能做的事，也是它的上限。
//
// 三种方式，按"知不知道模糊是怎么来的"排：
//   · **锐化**（emphasize）——不问模糊怎么来的，只把已有边缘的对比度拉高。
//     最快最稳、绝不会产生振铃；代价是它**没有恢复任何信息**，只是让眼睛更容易看见。
//     日常首选：一张只是"有点发软"的图，这一档就够。
//   · **去散焦**（gen_psf_defocus + wiener_filter_ni）——**真正的反卷积**。
//     要给一个模糊半径；给对了细节是真解回来的，给大了会出振铃（边缘旁边一圈鬼影）。
//   · **去运动模糊**（gen_psf_motion + wiener_filter_ni）——同上，但模糊来自相对运动，
//     要再给一个方向角。飞拍时件没停稳、或传送带上抓拍会撞上。
//
// **一条必须说在前面的限制**：本节点对整张图用**同一个** PSF。
// 而现场「工件有高低差」造成的模糊，**视野里各处糊的程度并不一样**——
// 这一档救不了，那是景深融合（多张不同对焦面）或光度立体的活。
// 这不是实现偷懒：空间变化的 PSF 需要知道每个像素的离焦量，而那个量本身就要靠多张图才能测出来。
class DeblurParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，全部实例共用一份）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 解析值集并写进成员（不会拒绝）
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进 JSON（存盘用）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回参数

    QString imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键（节点.字段）
    QString method() const { return m_strMethod; }        // 20261031 ZJH 方式：emphasize / defocus / motion
    int     maskSize() const { return m_nMaskSize; }      // 20261031 ZJH 锐化窗口（奇数）
    double  factor() const { return m_dFactor; }          // 20261031 ZJH 锐化强度
    double  blurRadius() const { return m_dBlurRadius; }  // 20261031 ZJH 模糊半径（像素）：散焦圆斑半径或拖影长度
    int     motionAngle() const { return m_nMotionAngle; }  // 20261031 ZJH 运动方向（度），0 为水平
    int     noiseMask() const { return m_nNoiseMask; }      // 20261031 ZJH 维纳滤波估噪声的窗口（奇数）

private:
    QString m_strMethod    = QStringLiteral("emphasize");   // 20261031 ZJH 方式，缺省锐化
    QString m_strImageFrom = QStringLiteral("图像源.image");   // 20261031 ZJH 输入图键，缺省接图像源的输出图
    int     m_nMaskSize    = 7;  // 20261031 ZJH 锐化窗口，缺省 7
    double  m_dFactor      = 1.5;  // 20261031 ZJH 锐化强度，缺省 1.5
    double  m_dBlurRadius  = 3.0;  // 20261031 ZJH 模糊半径，缺省 3
    int     m_nMotionAngle = 0;    // 20261031 ZJH 运动方向，缺省 0
    int     m_nNoiseMask   = 15;   // 20261031 ZJH 噪声估计窗口，缺省 15
};

}   // namespace quartz::tools
