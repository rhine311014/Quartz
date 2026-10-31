#pragma once
// 20260915 ZJH U-06 调参辅助（界面侧；算法侧 09-13 已让卡尺输出 profile/edgePos/edgeAmp）：幅值曲线控件的纯几何——
// 纵轴范围（曲线、候选幅值、±阈值、0 都要看得见，再留 5% 边）、值 ↔ 像素的互换、过阈值的候选数。
// 不含 QWidget，TestProfileMath.cpp 离屏钉住；ProfileChart 只负责画与拖
#include <QString>        // 20260928 ZJH ⑤b P4：profileHeaderText
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

// 20260922 ZJH **把扁平的剖面数组切成几条**（用户 09-22：拟合直线有 30 个量测区 ⇒ 30 条波形叠画）。
// 卡尺只有一个量测框 ⇒ 一条；拟合直线的 N 条首尾相接扁平存在同一个数组里，
// 每条多长由算子另给一个 profileLen 字段。
//
// 为什么这三行要抽出来单测：切错步长的后果**比没有这张图更糟**——
// 相邻两条会被接成一条锯齿曲线，看起来像"信号噪声很大"，用户会据此把阈值调高，
// 而真实波形其实很干净。图表是拿来做判断的，宁可退化成一条长曲线，也不能给一张错的。
// 所以非法输入（≤1、比总长还大、除不尽）一律退化成"只有一条"。
struct ProfileSplit {
    int nLen    = 0;   // 每条多长
    int nCurves = 0;   // 几条
};
ProfileSplit profileSplit(int nTotal, int nProfileLen);  // 20261031 ZJH 按总长与每条长度切分，非法输入退化成一条

// 20261031 ZJH 幅值曲线的纵轴量程
struct ProfileScale {
    double dMin = -1.0;  // 20261031 ZJH 下沿对应的值
    double dMax = 1.0;   // 20261031 ZJH 上沿对应的值
};

// 20260915 ZJH 纵轴范围：覆盖 profile、edgeAmp、±dThreshold 与 0，再各留 5%；全空或极差为 0 时给 ±1（别除零）
ProfileScale profileScale(const QVector<double>& vecProfile, const QVector<double>& vecEdgeAmp, double dThreshold);
// 20260915 ZJH 值 → 像素 y（nTop 是绘图区上沿，nHeight 高；dMax 在上沿、dMin 在下沿）；反向同理
double valueToY(double dValue, const ProfileScale& scale, int nTop, int nHeight);
double yToValue(double dY, const ProfileScale& scale, int nTop, int nHeight);  // 20261031 ZJH 纵坐标换回数值，拖阈值线时用
// 20260915 ZJH |幅值| ≥ 阈值的候选个数（卡尺的 threshold 判的是绝对值，极性另有 transition 参数管）
int passingCandidates(const QVector<double>& vecEdgeAmp, double dThreshold);
// 20260928 ZJH ⑤b P4（R14）：幅值曲线顶部那行。nInst ≥ 0 = 这条曲线是逐个检测里第几个的（0 起，写回时留下的 payloadInst）→
// 前面加「幅值曲线 · #k · 」，一眼知道看的是哪一个的剖面；-1 = 不是逐个的，与原来逐字相同
// 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式写「幅值曲线 · 3 号穴 · 」
QString profileHeaderText(double dThreshold, int nPass, int nTotal, int nInst, bool bCavity = false);
QVector<double> toDoubles(const QVariantList& lst);   // 结果表里的 QVariantList → double；转不了的当 0

}
