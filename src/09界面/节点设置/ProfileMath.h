#pragma once
// 20260915 ZJH U-06 调参辅助（界面侧；算法侧 09-13 已让卡尺输出 profile/edgePos/edgeAmp）：幅值曲线控件的纯几何——
// 纵轴范围（曲线、候选幅值、±阈值、0 都要看得见，再留 5% 边）、值 ↔ 像素的互换、过阈值的候选数。
// 不含 QWidget，TestProfileMath.cpp 离屏钉住；ProfileChart 只负责画与拖
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

struct ProfileScale {
    double dMin = -1.0;
    double dMax = 1.0;
};

// 20260915 ZJH 纵轴范围：覆盖 profile、edgeAmp、±dThreshold 与 0，再各留 5%；全空或极差为 0 时给 ±1（别除零）
ProfileScale profileScale(const QVector<double>& vecProfile, const QVector<double>& vecEdgeAmp, double dThreshold);
// 20260915 ZJH 值 → 像素 y（nTop 是绘图区上沿，nHeight 高；dMax 在上沿、dMin 在下沿）；反向同理
double valueToY(double dValue, const ProfileScale& scale, int nTop, int nHeight);
double yToValue(double dY, const ProfileScale& scale, int nTop, int nHeight);
// 20260915 ZJH |幅值| ≥ 阈值的候选个数（卡尺的 threshold 判的是绝对值，极性另有 transition 参数管）
int passingCandidates(const QVector<double>& vecEdgeAmp, double dThreshold);
QVector<double> toDoubles(const QVariantList& lst);   // 结果表里的 QVariantList → double；转不了的当 0

}
