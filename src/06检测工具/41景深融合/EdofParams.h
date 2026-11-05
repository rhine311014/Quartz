#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
namespace quartz::tools {

// 20260923 ZJH **景深融合 / EDOF**（用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」）。
//
// 原理一句话：同一个视野，**改变对焦距离**各拍一张（或相机/镜头做一次 Z 扫描）。
// 每个像素在这 N 张里总有一张最清晰；把"最清晰的那一层"逐像素挑出来拼成一张图，
// 就得到一张**处处清晰**的合成图；而"第几层最清晰"本身就是一张**深度图**。
//
// 与光度立体的分工（两个都能治"高低差"，但治的不是同一件事）：
//   · **光度立体**治的是**明暗不均**——高低差让同一材质一边亮一边暗，它把明暗抹平；
//   · **景深融合**治的是**虚实不均**——高低差超出景深，一部分清晰一部分糊，它把虚的补清楚。
//   现场两样往往同时存在：先景深融合拿到处处清晰的图，再检测；要连明暗也拉平就上光度立体。
//
// **现场怎么接**：流程里放 N 个图像源节点（各自对应一个对焦位置的那张图），
// 本节点的「输入图键」里按**逗号分隔**列出来。顺序决定深度图的层号，
// 所以**必须按对焦距离单调排列**（从近到远或从远到近），乱序会让深度图失去意义。
//
// **HALCON 的硬约束**（逐条来自官方文档）：
//   · 输入要打包成一幅**多通道图**（N 个对焦层 = N 个通道）——
//     **注意这与光度立体恰好相反**，那边要的是图像数组。两条链路不能共用打包代码；
//   · `depth_from_focus` **只吃 byte**（光度立体反倒支持 uint2）。上 12 bit 相机时要先降到 8 bit；
//   · 深度图的像素值 = 最清晰那一层的**通道号**，所以**层数超过 255 会被截断**；
//   · 合成清晰图用 `select_grayvalues_from_channels`，同样只吃 byte。
//
// **授权提醒**：depth_from_focus 属 HALCON **3D Metrology** 模块，不在 Foundation 里。
class EdofParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，全部实例共用一份）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 解析值集并写进成员，失败时带回原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进 JSON（存盘用）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回参数（同样走解析与校验）

    QString            imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键原串（逗号分隔）
    // 20260923 ZJH 逗号分隔的图键拆好的表。为什么是"一个 Text 键装一串"而不是 imageFrom1..N：
    // 本架构的 Solution::setParam 有键白名单，不在静态 specs 里的键当场被拒，
    // 所以动态键走不通；固定开 N 个键又会让界面常年摆着一排空框
    const QStringList& imageKeys() const { return m_lstImageKeys; }
    QString filter() const { return m_strFilter; }  // 20261031 ZJH 清晰度判据：bandpass / highpass
    int     filterMask() const { return m_nFilterMask; }  // 20261031 ZJH 判据窗口（奇数，行列同值）
    QString selection() const { return m_strSelection; }  // 20261031 ZJH 取哪一层：local / next_maximum
    bool    outputFused() const { return m_bOutputFused; }  // 20261031 ZJH 要不要输出合成清晰图

private:
    QString     m_strImageFrom = QStringLiteral("焦1.image,焦2.image,焦3.image");  // 20261031 ZJH 输入图键原串，缺省三层：焦1 到焦3 的输出图
    QStringList m_lstImageKeys;  // 20261031 ZJH 拆好的图键表
    QString     m_strFilter    = QStringLiteral("bandpass");                    // 20261031 ZJH 清晰度判据，缺省带通
    int         m_nFilterMask  = 7;  // 20261031 ZJH 判据窗口，缺省 7
    QString     m_strSelection = QStringLiteral("local");                       // 20261031 ZJH 取哪一层，缺省局部最清晰
    bool        m_bOutputFused = true;  // 20261031 ZJH 缺省输出合成清晰图
};

}   // namespace quartz::tools
