#pragma once
// ============================================================================
// 20261021 ZJH Q16c 颜色识别的颜色模型（设计 docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md §1 / §2，取舍 C-a）。
// 每个颜色类 = YUV 里 U / V 两维的均值与 2 × 2 协方差（MERLIC Recognize Color 同样只在 U / V 上训练与识别，抗光照）。
// 纯头文件、只用 Qt Core：颜色识别插件（06检测工具/51颜色识别）与取样模块（01视觉内核/取样，教颜色）共用这一份数学与 JSON 口径，
// 两边不各写一份（插件只链 quartz_abi，头文件放在 abi 下才包含得到）。
// 线程：无状态，任意线程可调。
// ============================================================================
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace quartz::abi {

// 20261021 ZJH 取舍 C-h：颜色特征 = 亮度归一化的 U / V。HALCON 的 trans_from_rgb('yuv') 对 byte 图把 U / V 平移了 128；
// U − 128、V − 128 与亮度成正比（RGB 整体乘 k，二者也乘 k），原始值下光照一变颜色就「跑」（实测亮度降 20%，V 差约 26 级、远超一类的离散）。
// 除以亮度 Y（下限 kChromaYFloor，太暗的像素色度噪声大）再乘 kChromaYRef，就只剩色度、与亮度无关；中等亮度时数值与原始 U / V 偏移相当
constexpr double kChromaYRef = 128.0;     // 20261021 ZJH 归一到这个亮度
constexpr double kChromaYFloor = 32.0;    // 20261021 ZJH 亮度下限（防暗像素放大噪声）
inline void chromaOf(double dY, double dU, double dV, double* pCu, double* pCv) {
    const double k = kChromaYRef / std::max(dY, kChromaYFloor);   // 20261021 ZJH 归一系数
    *pCu = (dU - 128.0) * k;                                       // 20261021 ZJH 去掉 128 的平移再归一
    *pCv = (dV - 128.0) * k;
}

// 20261021 ZJH 一个颜色类（归一化 U / V 两维高斯；见 chromaOf）
struct ColorClass {
    QString strName;            // 颜色名（教的时候填的 teachName）
    double  dMuU = 0.0;         // U 均值
    double  dMuV = 0.0;         // V 均值
    double  dCovUU = 0.0;       // 协方差 UU
    double  dCovUV = 0.0;       // 协方差 UV
    double  dCovVV = 0.0;       // 协方差 VV
    double  dCount = 0.0;       // 样本数（合并时按它加权）
};

// 20261021 ZJH 一批 U / V 样本的统计（均值与总体协方差；空样本返回 dCount = 0）
inline ColorClass colorStatsOf(const QString& strName, const double* pU, const double* pV, int nCount) {
    ColorClass c;            // 20261021 ZJH 结果
    c.strName = strName;
    if (nCount <= 0) return c;   // 20261021 ZJH 没有样本
    double dSu = 0.0, dSv = 0.0;   // 20261021 ZJH 和
    for (int i = 0; i < nCount; ++i) {
        dSu += pU[i];
        dSv += pV[i];
    }
    c.dMuU = dSu / nCount;   // 20261021 ZJH 均值
    c.dMuV = dSv / nCount;
    double dUU = 0.0, dUV = 0.0, dVV = 0.0;   // 20261021 ZJH 离差积和
    for (int i = 0; i < nCount; ++i) {
        const double du = pU[i] - c.dMuU, dv = pV[i] - c.dMuV;
        dUU += du * du;
        dUV += du * dv;
        dVV += dv * dv;
    }
    c.dCovUU = dUU / nCount;   // 20261021 ZJH 总体协方差（教颜色的样本量大，有偏无偏差不多）
    c.dCovUV = dUV / nCount;
    c.dCovVV = dVV / nCount;
    c.dCount = nCount;
    return c;
}

// 20261021 ZJH 两批样本的统计合并（Ctrl 放宽：并进同名类）。按样本数加权，协方差含两组均值之差（并集的真协方差）
inline ColorClass mergeColorStats(const ColorClass& a, const ColorClass& b) {
    if (a.dCount <= 0.0) return b;   // 20261021 ZJH 一边空：取另一边
    if (b.dCount <= 0.0) return a;
    ColorClass c;                    // 20261021 ZJH 并集
    c.strName = a.strName;
    c.dCount = a.dCount + b.dCount;
    const double wa = a.dCount / c.dCount, wb = b.dCount / c.dCount;   // 20261021 ZJH 两边权重
    c.dMuU = wa * a.dMuU + wb * b.dMuU;
    c.dMuV = wa * a.dMuV + wb * b.dMuV;
    // 20261021 ZJH E[(x−μ)(x−μ)ᵀ] = Σ w_i (Σ_i + (μ_i − μ)(μ_i − μ)ᵀ)
    const double dau = a.dMuU - c.dMuU, dav = a.dMuV - c.dMuV, dbu = b.dMuU - c.dMuU, dbv = b.dMuV - c.dMuV;
    c.dCovUU = wa * (a.dCovUU + dau * dau) + wb * (b.dCovUU + dbu * dbu);
    c.dCovUV = wa * (a.dCovUV + dau * dav) + wb * (b.dCovUV + dbu * dbv);
    c.dCovVV = wa * (a.dCovVV + dav * dav) + wb * (b.dCovVV + dbv * dbv);
    return c;
}

// 20261021 ZJH 较大特征值的平方根（颜色「散不散」：一块均匀的颜色只有几个灰度级；混了两种颜色会上几十）
inline double colorSpread(const ColorClass& c) {
    const double dTr = c.dCovUU + c.dCovVV;                                              // 20261021 ZJH 迹
    const double dDet = c.dCovUU * c.dCovVV - c.dCovUV * c.dCovUV;                       // 20261021 ZJH 行列式
    const double dLam = 0.5 * dTr + std::sqrt(std::max(0.0, 0.25 * dTr * dTr - dDet));   // 20261021 ZJH 大特征值
    return std::sqrt(std::max(0.0, dLam));
}

// 20261021 ZJH 像素 (u, v) 对类 c 的分数 p = exp(−½ d²)（d 为马氏距离）。识别时协方差对角加 dNoise²（噪声扩展）与 dFloor（防奇异）
inline double colorScore(const ColorClass& c, double u, double v, double dNoise, double dFloor = 1.0) {
    const double a = c.dCovUU + dNoise * dNoise + dFloor;   // 20261021 ZJH 扩展后的协方差
    const double b = c.dCovUV;
    const double d = c.dCovVV + dNoise * dNoise + dFloor;
    const double dDet = a * d - b * b;                      // 20261021 ZJH 行列式（a、d ≥ 1 且 |b| ≤ √(UU·VV) 时为正）
    if (!(dDet > 1e-12)) return 0.0;                        // 20261021 ZJH 退化：不认
    const double du = u - c.dMuU, dv = v - c.dMuV;
    const double dD2 = (d * du * du - 2.0 * b * du * dv + a * dv * dv) / dDet;   // 20261021 ZJH 马氏距离²
    return std::exp(-0.5 * dD2);
}

// 20261021 ZJH 解析 classes 参数（JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv], n}）；格式不对的项跳过，pBad 记有没有跳过
inline QVector<ColorClass> parseColorClasses(const QString& strJson, bool* pBad = nullptr) {
    QVector<ColorClass> vec;   // 20261021 ZJH 结果
    if (pBad) *pBad = false;
    if (strJson.trimmed().isEmpty()) return vec;   // 20261021 ZJH 还没教过
    const QJsonDocument doc = QJsonDocument::fromJson(strJson.toUtf8());
    if (!doc.isArray()) {   // 20261021 ZJH 不是数组：整份不认
        if (pBad) *pBad = true;
        return vec;
    }
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();
        const QJsonArray mu = o.value(QStringLiteral("mu")).toArray();
        const QJsonArray cov = o.value(QStringLiteral("cov")).toArray();
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();
        if (strName.isEmpty() || mu.size() != 2 || cov.size() != 3) {   // 20261021 ZJH 缺键：跳过
            if (pBad) *pBad = true;
            continue;
        }
        ColorClass c;
        c.strName = strName;
        c.dMuU = mu.at(0).toDouble();
        c.dMuV = mu.at(1).toDouble();
        c.dCovUU = cov.at(0).toDouble();
        c.dCovUV = cov.at(1).toDouble();
        c.dCovVV = cov.at(2).toDouble();
        c.dCount = o.value(QStringLiteral("n")).toDouble(1.0);
        const bool bFinite = std::isfinite(c.dMuU) && std::isfinite(c.dMuV) && std::isfinite(c.dCovUU) && std::isfinite(c.dCovUV) && std::isfinite(c.dCovVV);
        if (!bFinite || c.dCovUU < 0.0 || c.dCovVV < 0.0) {   // 20261021 ZJH 非有限 / 负方差：跳过
            if (pBad) *pBad = true;
            continue;
        }
        vec.push_back(c);
    }
    return vec;
}

// 20261021 ZJH 写成 classes 参数的 JSON（紧凑；数值保留 4 位小数够用）
inline QString serializeColorClasses(const QVector<ColorClass>& vec) {
    QJsonArray arr;   // 20261021 ZJH 结果数组
    auto r4 = [](double d) { return std::round(d * 1e4) / 1e4; };   // 20261021 ZJH 4 位小数（JSON 好读、往返稳定）
    for (const ColorClass& c : vec) {
        QJsonObject o;
        o.insert(QStringLiteral("name"), c.strName);
        o.insert(QStringLiteral("mu"), QJsonArray{r4(c.dMuU), r4(c.dMuV)});
        o.insert(QStringLiteral("cov"), QJsonArray{r4(c.dCovUU), r4(c.dCovUV), r4(c.dCovVV)});
        o.insert(QStringLiteral("n"), c.dCount);
        arr.push_back(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

}   // namespace quartz::abi
