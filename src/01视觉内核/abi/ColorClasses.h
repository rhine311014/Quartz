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
// 20261031 ZJH 原始 Y / U / V 换成与亮度无关的色度（cu, cv），经指针交回
inline void chromaOf(double dY, double dU, double dV, double* pCu, double* pCv) {
    const double k = kChromaYRef / std::max(dY, kChromaYFloor);   // 20261021 ZJH 归一系数
    *pCu = (dU - 128.0) * k;                                       // 20261021 ZJH 去掉 128 的平移再归一
    *pCv = (dV - 128.0) * k;  // 20261031 ZJH V 同样去平移再归一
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
    c.strName = strName;         // 20261031 ZJH 类名
    if (nCount <= 0) return c;   // 20261021 ZJH 没有样本
    double dSu = 0.0, dSv = 0.0;   // 20261021 ZJH 和
    for (int i = 0; i < nCount; ++i) {  // 20261031 ZJH 第一遍：累加求均值
        dSu += pU[i];                   // 20261031 ZJH U 的和
        dSv += pV[i];                   // 20261031 ZJH V 的和
    }
    c.dMuU = dSu / nCount;   // 20261021 ZJH 均值
    c.dMuV = dSv / nCount;                    // 20261031 ZJH V 均值
    double dUU = 0.0, dUV = 0.0, dVV = 0.0;   // 20261021 ZJH 离差积和
    // 20261031 ZJH 第二遍：累加离差积，求协方差
    for (int i = 0; i < nCount; ++i) {
        const double du = pU[i] - c.dMuU, dv = pV[i] - c.dMuV;  // 20261031 ZJH 本样本离均值的偏差
        dUU += du * du;                       // 20261031 ZJH UU 离差积
        dUV += du * dv;                       // 20261031 ZJH UV 离差积
        dVV += dv * dv;                       // 20261031 ZJH VV 离差积
    }
    c.dCovUU = dUU / nCount;   // 20261021 ZJH 总体协方差（教颜色的样本量大，有偏无偏差不多）
    c.dCovUV = dUV / nCount;   // 20261031 ZJH 协方差 UV
    c.dCovVV = dVV / nCount;   // 20261031 ZJH 协方差 VV
    c.dCount = nCount;         // 20261031 ZJH 记下样本数，合并时加权用
    return c;                  // 20261031 ZJH 返回这批样本的统计
}

// 20261021 ZJH 两批样本的统计合并（Ctrl 放宽：并进同名类）。按样本数加权，协方差含两组均值之差（并集的真协方差）
inline ColorClass mergeColorStats(const ColorClass& a, const ColorClass& b) {
    if (a.dCount <= 0.0) return b;   // 20261021 ZJH 一边空：取另一边
    if (b.dCount <= 0.0) return a;   // 20261031 ZJH 另一边空：取这一边
    ColorClass c;                    // 20261021 ZJH 并集
    c.strName = a.strName;           // 20261031 ZJH 合并后沿用第一边的类名
    c.dCount = a.dCount + b.dCount;  // 20261031 ZJH 总样本数
    const double wa = a.dCount / c.dCount, wb = b.dCount / c.dCount;   // 20261021 ZJH 两边权重
    c.dMuU = wa * a.dMuU + wb * b.dMuU;  // 20261031 ZJH 合并后的 U 均值：按样本数加权
    c.dMuV = wa * a.dMuV + wb * b.dMuV;  // 20261031 ZJH 合并后的 V 均值
    // 20261021 ZJH E[(x−μ)(x−μ)ᵀ] = Σ w_i (Σ_i + (μ_i − μ)(μ_i − μ)ᵀ)
    const double dau = a.dMuU - c.dMuU, dav = a.dMuV - c.dMuV, dbu = b.dMuU - c.dMuU, dbv = b.dMuV - c.dMuV;
    c.dCovUU = wa * (a.dCovUU + dau * dau) + wb * (b.dCovUU + dbu * dbu);  // 20261031 ZJH 并集协方差 UU：各自协方差加均值偏移项
    c.dCovUV = wa * (a.dCovUV + dau * dav) + wb * (b.dCovUV + dbu * dbv);  // 20261031 ZJH 并集协方差 UV
    c.dCovVV = wa * (a.dCovVV + dav * dav) + wb * (b.dCovVV + dbv * dbv);  // 20261031 ZJH 并集协方差 VV
    return c;  // 20261031 ZJH 返回合并后的类
}

// 20261021 ZJH 较大特征值的平方根（颜色「散不散」：一块均匀的颜色只有几个灰度级；混了两种颜色会上几十）
inline double colorSpread(const ColorClass& c) {
    const double dTr = c.dCovUU + c.dCovVV;                                              // 20261021 ZJH 迹
    const double dDet = c.dCovUU * c.dCovVV - c.dCovUV * c.dCovUV;                       // 20261021 ZJH 行列式
    const double dLam = 0.5 * dTr + std::sqrt(std::max(0.0, 0.25 * dTr * dTr - dDet));   // 20261021 ZJH 大特征值
    return std::sqrt(std::max(0.0, dLam));  // 20261031 ZJH 开方得离散程度，负数钳成 0
}

// 20261021 ZJH 像素 (u, v) 对类 c 的分数 p = exp(−½ d²)（d 为马氏距离）。识别时协方差对角加 dNoise²（噪声扩展）与 dFloor（防奇异）
inline double colorScore(const ColorClass& c, double u, double v, double dNoise, double dFloor = 1.0) {
    const double a = c.dCovUU + dNoise * dNoise + dFloor;   // 20261021 ZJH 扩展后的协方差
    const double b = c.dCovUV;  // 20261031 ZJH 扩展后的协方差 UV（不加噪声项）
    const double d = c.dCovVV + dNoise * dNoise + dFloor;   // 20261031 ZJH 扩展后的协方差 VV
    const double dDet = a * d - b * b;                      // 20261021 ZJH 行列式（a、d ≥ 1 且 |b| ≤ √(UU·VV) 时为正）
    if (!(dDet > 1e-12)) return 0.0;                        // 20261021 ZJH 退化：不认
    const double du = u - c.dMuU, dv = v - c.dMuV;          // 20261031 ZJH 像素离类中心的偏差
    const double dD2 = (d * du * du - 2.0 * b * du * dv + a * dv * dv) / dDet;   // 20261021 ZJH 马氏距离²
    return std::exp(-0.5 * dD2);  // 20261031 ZJH 分数：马氏距离越大越接近 0
}

// 20261021 ZJH 解析 classes 参数（JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv], n}）；格式不对的项跳过，pBad 记有没有跳过
inline QVector<ColorClass> parseColorClasses(const QString& strJson, bool* pBad = nullptr) {
    QVector<ColorClass> vec;   // 20261021 ZJH 结果
    if (pBad) *pBad = false;                       // 20261031 ZJH 先把「有跳过」标志清掉
    if (strJson.trimmed().isEmpty()) return vec;   // 20261021 ZJH 还没教过
    const QJsonDocument doc = QJsonDocument::fromJson(strJson.toUtf8());  // 20261031 ZJH 按 UTF-8 解析 JSON
    if (!doc.isArray()) {   // 20261021 ZJH 不是数组：整份不认
        if (pBad) *pBad = true;                    // 20261031 ZJH 告诉调用方格式不对
        return vec;         // 20261031 ZJH 整份不认，返回空表
    }
    // 20261031 ZJH 逐项解析颜色类
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 这一项当对象读
        const QJsonArray mu = o.value(QStringLiteral("mu")).toArray();  // 20261031 ZJH 均值 [u, v]
        const QJsonArray cov = o.value(QStringLiteral("cov")).toArray();  // 20261031 ZJH 协方差 [uu, uv, vv]
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();  // 20261031 ZJH 颜色名，去首尾空白
        if (strName.isEmpty() || mu.size() != 2 || cov.size() != 3) {   // 20261021 ZJH 缺键：跳过
            if (pBad) *pBad = true;  // 20261031 ZJH 记下有跳过的项
            continue;
        }
        ColorClass c;                // 20261031 ZJH 解析出的颜色类
        c.strName = strName;         // 20261031 ZJH 颜色名
        c.dMuU = mu.at(0).toDouble();  // 20261031 ZJH U 均值
        c.dMuV = mu.at(1).toDouble();  // 20261031 ZJH V 均值
        c.dCovUU = cov.at(0).toDouble();  // 20261031 ZJH 协方差 UU
        c.dCovUV = cov.at(1).toDouble();  // 20261031 ZJH 协方差 UV
        c.dCovVV = cov.at(2).toDouble();  // 20261031 ZJH 协方差 VV
        c.dCount = o.value(QStringLiteral("n")).toDouble(1.0);  // 20261031 ZJH 样本数，缺键当 1
        const bool bFinite = std::isfinite(c.dMuU) && std::isfinite(c.dMuV) && std::isfinite(c.dCovUU) && std::isfinite(c.dCovUV) && std::isfinite(c.dCovVV);  // 20261031 ZJH 五个统计量都得是有限数
        if (!bFinite || c.dCovUU < 0.0 || c.dCovVV < 0.0) {   // 20261021 ZJH 非有限 / 负方差：跳过
            if (pBad) *pBad = true;  // 20261031 ZJH 记下有跳过的项
            continue;
        }
        vec.push_back(c);            // 20261031 ZJH 合格的类收下
    }
    return vec;                      // 20261031 ZJH 返回解析出的全部颜色类
}

// 20261021 ZJH 写成 classes 参数的 JSON（紧凑；数值保留 4 位小数够用）
inline QString serializeColorClasses(const QVector<ColorClass>& vec) {
    QJsonArray arr;   // 20261021 ZJH 结果数组
    auto r4 = [](double d) { return std::round(d * 1e4) / 1e4; };   // 20261021 ZJH 4 位小数（JSON 好读、往返稳定）
    // 20261031 ZJH 每个颜色类写成一个 JSON 对象
    for (const ColorClass& c : vec) {
        QJsonObject o;  // 20261031 ZJH 这一类的 JSON 对象
        o.insert(QStringLiteral("name"), c.strName);                // 20261031 ZJH 颜色名
        o.insert(QStringLiteral("mu"), QJsonArray{r4(c.dMuU), r4(c.dMuV)});  // 20261031 ZJH 均值 [u, v]，保留 4 位小数
        o.insert(QStringLiteral("cov"), QJsonArray{r4(c.dCovUU), r4(c.dCovUV), r4(c.dCovVV)});  // 20261031 ZJH 协方差 [uu, uv, vv]
        o.insert(QStringLiteral("n"), c.dCount);                    // 20261031 ZJH 样本数，原样写
        arr.push_back(o);  // 20261031 ZJH 压进数组
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));  // 20261031 ZJH 紧凑格式的 JSON 文本
}

}   // namespace quartz::abi
