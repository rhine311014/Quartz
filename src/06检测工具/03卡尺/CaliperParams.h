#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20261031 ZJH 量测矩形：中心行列、角度 phi（弧度）、沿量测方向的半长 len1 与垂直方向的半长 len2，缺省与规格表一致
struct Rect2 { double dRow = 256, dCol = 320, dPhi = 0, dLen1 = 100, dLen2 = 10; };
// 20260903 ZJH 卡尺参数（S1 设计 §3.3）：量测矩形（参考图坐标）、边提取参数、取对方式、限值
class CaliperParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表：属性表的行、量程与缺省，全进程一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验后写进成员，被拒时成员一个不改
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数按键名写进 JSON，存配方用
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，缺键取缺省
    QString imageFrom() const { return m_strImageFrom; }       // 20261031 ZJH 输入图键，形如「节点名.image」
    Rect2   roi() const { return m_roi; }                      // 20261031 ZJH 量测矩形（基准坐标系下）
    double  sigma() const { return m_dSigma; }                 // 20261031 ZJH 边提取的高斯平滑 σ
    double  threshold() const { return m_dThreshold; }         // 20261031 ZJH 边幅值阈值，幅值不到它的边不算
    QString transition() const { return m_strTransition; }     // 20261031 ZJH 边极性：all / positive / negative 与三个最强档
    QString pairSelect() const { return m_strPairSelect; }     // 20261031 ZJH 取对方式：first / last / widest / all
    // 20260910 ZJH T2 P1：量测模式 pairs=边对量宽（measure_pairs）/ pos=单边找位（measure_pos）
    QString mode() const { return m_strMode; }
    // 20260910 ZJH 单边模式的取边方式 first/last/strongest；strongest 是本项目自己挑的（HALCON 的 Select 没有这一档）
    QString edgeSelect() const { return m_strEdgeSelect; }
    // 20260910 ZJH gen_measure_rectangle2 的 Interpolation：nearest_neighbor / bilinear / bicubic
    QString interpolation() const { return m_strInterpolation; }
    // 20260913 ZJH M6b / U-06 调参辅助：是否输出灰度剖面与边候选列表（缺省关）。口径见 .cpp 的 op 注释
    bool    outputProfile() const { return m_bOutputProfile; }
    double  min() const { return m_dMin; }  // 20261031 ZJH 量测值下限，缺省 -1e9 即不判
    double  max() const { return m_dMax; }  // 20261031 ZJH 量测值上限，缺省 1e9 即不判
    // 20261021 ZJH Q16a-P2：节距判定（最小节距 ≥ pitchMinMin、最大节距 ≤ pitchMaxMax；缺省 ∓1e9 = 不判）
    double  pitchMinMin() const { return m_dPitchMinMin; }
    double  pitchMaxMax() const { return m_dPitchMaxMax; }  // 20261031 ZJH 最大节距上限，缺省 1e9 即不判
    // 20261103 ZJH 用户 11-03「还有找不到边的情况」：找边方法 auto（多尺度 + 信噪比，照用户 DEMO，见 00公共/EdgeScan.h）/ threshold（HALCON measure，老卡尺）
    QString method() const { return m_strMethod; }
    double  minSnr() const { return m_dMinSnr; }            // 20261103 ZJH 自动档：判「可靠」的信噪比门槛
    QString channel() const { return m_strChannel; }        // 20261103 ZJH 自动档：通道 auto / gray / texture
    // 20261103 ZJH 锁定的边（波形上单击一个峰写进来；取边 = position 时用）：那条边上一点的**参考图坐标**（运行时经基准变到当前图、再投到此刻的框上——
    // 评审：原来存「离框起点多远」，挪框 / 改框长 / 基准带尺度就对不上）、极性（0 = 没锁）、尺度、对比度、位置容差
    double  lockRow() const { return m_dLockRow; }
    double  lockCol() const { return m_dLockCol; }             // 20261103 ZJH 参考图列
    int     lockPolarity() const { return m_nLockPolarity; }   // 20261103 ZJH −1 / 0 / +1
    double  lockSigma() const { return m_dLockSigma; }         // 20261103 ZJH 0 = 没锁
    double  lockContrast() const { return m_dLockContrast; }   // 20261103 ZJH 0 = 不比对比度
    double  lockTol() const { return m_dLockTol; }             // 20261103 ZJH 0 = 自动
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");   // 20261031 ZJH 缺省读「图像源」节点的输出图
    Rect2   m_roi;  // 20261031 ZJH 量测矩形，缺省值见 Rect2
    double  m_dSigma = 1.0, m_dThreshold = 20.0;            // 20261031 ZJH 平滑 σ 与边幅值阈值的缺省
    QString m_strTransition = QStringLiteral("all"), m_strPairSelect = QStringLiteral("widest");  // 20261031 ZJH 缺省两种极性都要、取最宽的一对
    // 20260910 ZJH 缺省：边对量宽 + 首边。20260912 ZJH A2-T3：插值缺省由最近邻改双线性（精度依据见 .cpp）
    QString m_strMode = QStringLiteral("pairs"), m_strEdgeSelect = QStringLiteral("first");
    // 20260912 ZJH A2-T3：成员缺省与 specs() 的 varDefault 同步改成 bilinear（理由见 CaliperParams.cpp 的 ip 注释）
    QString m_strInterpolation = QStringLiteral("bilinear");
    bool    m_bOutputProfile = false;   // 20260913 ZJH U-06：缺省关，产线上没人看、白占结果表
    double  m_dMin = -1e9, m_dMax = 1e9;                   // 20261031 ZJH 量测值上下限，缺省 ∓1e9 即不判
    double  m_dPitchMinMin = -1e9, m_dPitchMaxMax = 1e9;   // 20261021 ZJH Q16a-P2：与 specs() 缺省一致（不判）
    QString m_strMethod = QStringLiteral("threshold");     // 20261103 ZJH 缺省阈值：老卡尺测量值不变（新建节点由界面写成 auto）
    double  m_dMinSnr = 4.0;                               // 20261103 ZJH 信噪比门槛缺省（同 DEMO）
    QString m_strChannel = QStringLiteral("auto");         // 20261103 ZJH 通道缺省自动
    double  m_dLockRow = 0.0, m_dLockCol = 0.0;            // 20261103 ZJH 锁定的边在参考图上的点（锁定极性为 0 时不看）
    int     m_nLockPolarity = 0;                           // 20261103 ZJH 没锁极性
    double  m_dLockSigma = 0.0, m_dLockContrast = 0.0, m_dLockTol = 0.0;   // 20261103 ZJH 没锁
};
}
