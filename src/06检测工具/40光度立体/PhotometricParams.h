#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
namespace quartz::tools {

// 20260923 ZJH **光度立体**（用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」）。
//
// 原理一句话：同一个视野、**同一个相机位置**，换 N 个不同方向的光各拍一张。
// 同一块表面在不同光向下的明暗差异，只取决于它的**朝向**——由此反解出每个像素的表面法线，
// 进而分离出两样东西：
//   · **反照率 albedo**——把"因为倾斜/高低差而造成的明暗"整片除掉之后，剩下的**材质本身的反射率**。
//     这正是用户要的那句「让成像完全一致」：一个有高低差的工件，直接拍会一边亮一边暗，
//     阈值怎么调都顾此失彼；而 albedo 图上高低差被抹平了，只剩下真正的缺陷与印刷/纹理。
//   · **高度场 height**与**梯度/法线**——用来看形貌（压痕、凸点、字符凹凸）。
//
// **现场怎么接**：流程里放 N 个图像源节点（各自对应一个光向的那张图），
// 本节点的「输入图键」里按**逗号分隔**把它们列出来，顺序必须与下面的光向角一一对应。
//
// **HALCON 的硬约束**（都来自官方文档，不是猜的，逐条对应下面的校验）：
//   · **至少 3 张**图，且光向**不得共面**（共面时方程组奇异，HALCON 当场抛异常）；
//   · 相机视点在这 N 张之间必须完全一致（所以是换光不是换相机/动件）；
//   · 输入必须是**单通道**图，byte 或 uint2；N 张的图幅必须一致；
//   · 假定朗伯面、正交投影（远心或长焦）、方形像素。
//
// 光向用 **Slant（天顶角）+ Tilt（方位角）**两个角度给，单位**度**，不是方向向量：
//   · Slant = 相机光轴与照明方向的夹角。官方经验值 **30°~60°**；
//   · Tilt = 光投影到物平面内的方位角。**0° = 光从右边来、90° = 从上、180° = 从左**。
//     官方例程里出现过负角（-176.1、-86.8），所以文档标的 0~360 只是建议区间，负角可用。
// 四个光源的典型配法：Slant 全 45°，Tilt = 0 / 90 / 180 / 270（环形四向）。
//
// **授权提醒**：photometric_stereo 属 HALCON **3D Metrology** 模块，不在 Foundation 里。
// 没有这个模块的授权时算子会抛异常，本节点把它翻译成一句人话而不是让异常穿出去。
class PhotometricParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，全部实例共用一份）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 解析值集并写进成员，失败时带回原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进 JSON（存盘用）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回参数（同样走解析与校验）

    QString     imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键原串（逗号分隔）
    // 20260923 ZJH 逗号分隔的图键拆好的表（fromSet 里拆一次，run 里直接用）。
    // 为什么用"一个 Text 键装一串"而不是 imageFrom1..N 多个键：本架构的 `Solution::setParam`
    // 有键白名单，**不在静态 specs 里的键当场被拒**，所以 imageFrom#0/#1/… 这种动态键走不通；
    // 而固定开 8 个键又会让界面上常年摆着一排空框。一个键装一串是这两者之外唯一干净的解
    const QStringList& imageKeys() const { return m_lstImageKeys; }
    const QVector<double>& slants() const { return m_vecSlants; }  // 20261031 ZJH 各光源的天顶角（度），与图键同序
    const QVector<double>& tilts() const { return m_vecTilts; }    // 20261031 ZJH 各光源的方位角（度），与图键同序
    QString     resultType() const { return m_strResultType; }     // 20261031 ZJH 产出哪些结果：all / albedo / height_field / gradient
    QString     reconMethod() const { return m_strReconMethod; }   // 20261031 ZJH 高度重建方法：poisson / fft_cyclic / rft_cyclic
    bool        uncalibrated() const { return m_bUncalibrated; }   // 20261031 ZJH 免标定档：不用光向，从图像本身估

private:
    // 20261031 ZJH 输入图键原串，缺省四张：光1 到光4 的输出图
    QString         m_strImageFrom = QStringLiteral("光1.image,光2.image,光3.image,光4.image");
    QStringList     m_lstImageKeys;  // 20261031 ZJH 拆好的图键表
    QString         m_strSlants = QStringLiteral("45,45,45,45");  // 20261031 ZJH 天顶角原串，缺省四个 45°
    QString         m_strTilts  = QStringLiteral("0,90,180,270");  // 20261031 ZJH 方位角原串，缺省环形四向
    QVector<double> m_vecSlants, m_vecTilts;                       // 20261031 ZJH 解析后的天顶角、方位角
    QString         m_strResultType   = QStringLiteral("all");     // 20261031 ZJH 缺省全部产出
    QString         m_strReconMethod  = QStringLiteral("poisson");  // 20261031 ZJH 缺省泊松重建
    bool            m_bUncalibrated   = false;                      // 20261031 ZJH 缺省按光向计算（不免标定）
};

}   // namespace quartz::tools
