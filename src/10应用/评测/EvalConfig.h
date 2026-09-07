// 20260907 ZJH SM Task 10：评测配置——JSON → 结构体，纯数据 + 纯函数，不碰文件系统之外的任何运行期对象
#pragma once
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <QJsonObject>

namespace quartz::app::eval {

// 20260907 ZJH 一个用例下合成样本的生成范围：旋转/缩放/平移/遮挡/亮度/噪声，均为 [min, max] 均匀分布区间
struct SynthSpec {
    int      nCount = 0;       // 生成样本数
    unsigned nSeed = 1;        // std::mt19937 种子，同参同果
    double   dRotMin = 0, dRotMax = 0;       // 旋转角范围（度）
    double   dScaleMin = 1, dScaleMax = 1;   // 缩放范围
    double   dShiftMin = 0, dShiftMax = 0;   // 平移范围（像素，行/列各自独立采样）
    double   dOcclMin = 0, dOcclMax = 0;     // 遮挡比例范围 [0,1]
    double   dBrightMin = 0, dBrightMax = 0; // 亮度偏移范围
    double   dNoiseMin = 0, dNoiseMax = 0;   // 高斯噪声 sigma 范围
};

// 20260907 ZJH 一个评测用例：一张参考图 + 一个模型 ROI + 自然/负样本图案 + 合成谱 + 杂波圆（供通用引擎的 clutterFile）
struct EvalCase {
    QString              strName, strRef;          // strRef：参考图相对 imageRoot 的路径
    double               dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;   // 模型 ROI：矩形对角点（行1,列1,行2,列2）
    QVariantMap          params;                    // 透传给匹配算子的参数（如 minScore）
    QStringList          lstNatural, lstNegatives;   // 通配模式列表（相对 imageRoot），Task 11/12 用 expandGlobs 展开
    SynthSpec            synth;                      // 合成样本谱；未配置时 nCount == 0 表示不生成
    QVector<QVector<double>> vecClutterCircles;       // 每个元素 [row, col, radius]
};

// 20260907 ZJH 门槛：bSet 为假表示配置未写 gates 段，gatePass 恒真（评测可以先跑数据、后补门槛）
struct EvalGates {
    bool   bSet = false;
    double dDetectRateMin = 0, dFalsePosRateMax = 1, dPosErr3SigmaMax = 1e9, dAngleErr3SigmaMax = 1e9;
};

struct EvalConfig {
    QString            strImageRoot, strOutputDir;   // 绝对路径（相对路径已按配置文件所在目录展开）
    QStringList        lstEngines;                    // "classic" / "generic"，至少一个
    QVector<EvalCase>  vecCases;
    EvalGates          gates;

    // 20260907 ZJH 读文件 → JSON 解析 → parse；相对路径相对配置文件所在目录（不是 strBaseDir 参数本身传入的当前目录）
    static bool load(const QString& strPath, EvalConfig* pOut, QString* pErr);
    // 20260907 ZJH 纯解析：strBaseDir 是相对路径的展开基准，调用方传配置文件所在目录（或测试里的任意基准目录）
    static bool parse(const QJsonObject& o, const QString& strBaseDir, EvalConfig* pOut, QString* pErr);
    // 20260907 ZJH "dir/name-*.png" → 相对 strRoot 的路径列表，按文件名排序；strRoot 不存在或无匹配返回空列表
    static QStringList expandGlobs(const QString& strRoot, const QStringList& lstPatterns);
};

}   // namespace quartz::app::eval
