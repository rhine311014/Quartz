// 20260915 ZJH U-06：幅值曲线控件的纯几何（见 ProfileMath.h 头注）
#include "ProfileMath.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P5a：instanceTagText

#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260922 ZJH 见头文件。三条退化判据，每一条都对应一种会画出错图的输入
ProfileSplit profileSplit(int nTotal, int nProfileLen) {
    if (nTotal <= 0) return {0, 0};                                  // 没数据
    // 长度非法（0 / 1 / 负数）、或比总长还大：当作"只有一条"。
    // nProfileLen == 1 也归到这里——每条只有一个点画不成曲线，而且那多半是调用方传错了
    if (nProfileLen <= 1 || nProfileLen > nTotal) return {nTotal, 1};
    // 除不尽：说明这两个数对不上（算子与界面版本不一致之类）。不要"画到哪算哪"——
    // 最后那条残缺的会在图上拖出一条不存在的斜线。整个退化成一条，宁可不切
    if (nTotal % nProfileLen != 0) return {nTotal, 1};
    return {nProfileLen, nTotal / nProfileLen};  // 20261031 ZJH 能整除：每条这么长，共这么多条
}


// 20261031 ZJH 算纵轴量程：容下剖面、候选幅值、正负阈值与零，再各留 5%
ProfileScale profileScale(const QVector<double>& vecProfile, const QVector<double>& vecEdgeAmp, double dThreshold) {
    double dMin = 0.0, dMax = 0.0;   // 0 永远在范围里：阈值线是相对 0 的
    bool bAny = false;               // 20261031 ZJH 是否收到过任何有效值
    // 20261031 ZJH 收一个值，扩展最小最大值，非数与无穷跳过
    auto take = [&](double d) {
        if (std::isnan(d) || std::isinf(d)) return;  // 20261031 ZJH 非数与无穷不参与量程
        if (!bAny) { dMin = std::min(0.0, d); dMax = std::max(0.0, d); bAny = true; }  // 20261031 ZJH 第一个有效值：量程从它和零之间起步
        else { dMin = std::min(dMin, d); dMax = std::max(dMax, d); }                   // 20261031 ZJH 之后的值只往外扩
    };
    for (double d : vecProfile) take(d);  // 20261031 ZJH 收全部剖面值
    for (double d : vecEdgeAmp) take(d);  // 20261031 ZJH 收全部候选幅值
    take(std::abs(dThreshold));           // 20261031 ZJH 正阈值线要看得见
    take(-std::abs(dThreshold));          // 20261031 ZJH 负阈值线要看得见
    ProfileScale s;                       // 20261031 ZJH 结果，缺省就是正负 1
    if (!bAny || dMax - dMin <= 0.0) { s.dMin = -1.0; s.dMax = 1.0; return s; }  // 20261031 ZJH 没有有效值或极差为零，给正负 1 免得除零
    const double dPad = (dMax - dMin) * 0.05;  // 20261031 ZJH 上下各留极差的 5%
    s.dMin = dMin - dPad;                      // 20261031 ZJH 下沿外扩
    s.dMax = dMax + dPad;                      // 20261031 ZJH 上沿外扩
    return s;  // 20261031 ZJH 返回量程
}

// 20261031 ZJH 数值换绘图区里的纵坐标，最大值在上沿
double valueToY(double dValue, const ProfileScale& scale, int nTop, int nHeight) {
    const double dRange = scale.dMax - scale.dMin;            // 20261031 ZJH 量程跨度
    if (dRange <= 0.0 || nHeight <= 0) return nTop;           // 20261031 ZJH 跨度或高度非法时贴在上沿，不除零
    return nTop + (scale.dMax - dValue) / dRange * nHeight;   // dMax 在上沿
}

// 20261031 ZJH 纵坐标换回数值，拖阈值线时用
double yToValue(double dY, const ProfileScale& scale, int nTop, int nHeight) {
    if (nHeight <= 0) return scale.dMax;  // 20261031 ZJH 高度非法时给最大值，不除零
    return scale.dMax - (dY - nTop) / nHeight * (scale.dMax - scale.dMin);  // 20261031 ZJH 上沿是最大值，往下按比例递减
}

// 20261031 ZJH 拼曲线顶部那行：阈值、过阈值候选数，逐个检测时前面加第几个
QString profileHeaderText(double dThreshold, int nPass, int nTotal, int nInst, bool bCavity) {
    // 20261031 ZJH 主体部分：阈值、过阈值的候选数与总数、拖线提示
    const QString strBody = QCoreApplication::translate("quartz::ui::ProfileMath", "阈值 %1 · %2 / %3 个候选过阈值 · 拖红线改阈值")
                                .arg(QString::number(dThreshold, 'g', 4)).arg(nPass).arg(nTotal);
    if (nInst < 0) return strBody;                                              // 不是逐个的：原样
    return QCoreApplication::translate("quartz::ui::ProfileMath", "幅值曲线 · %1 · %2").arg(abi::instanceTagText(nInst, bCavity), strBody);   // 1 起（R1）；穴位「3 号穴」（P5a）
}

// 20261031 ZJH 数幅值绝对值够阈值的候选个数
int passingCandidates(const QVector<double>& vecEdgeAmp, double dThreshold) {
    int n = 0;  // 20261031 ZJH 计数
    for (double d : vecEdgeAmp) if (!std::isnan(d) && std::abs(d) >= dThreshold) ++n;  // 20261031 ZJH 非数不算，绝对值够阈值就计一个
    return n;   // 20261031 ZJH 返回过阈值的个数
}

// 20261031 ZJH 把结果表里的变体列表转成双精度数组
QVector<double> toDoubles(const QVariantList& lst) {
    QVector<double> out;  // 20261031 ZJH 输出
    out.reserve(lst.size());  // 20261031 ZJH 预留容量，一次分配
    for (const QVariant& v : lst) out.push_back(v.toDouble());  // 20261031 ZJH 逐个转，转不了的得 0
    return out;               // 20261031 ZJH 返回转好的数组
}

}
