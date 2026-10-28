#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH OCR 的 ROI 只有 rect1 一种形状（识别区域轴对齐，与一维码/二维码同一取舍），
// 不需要 C4 那套三形状 + shape 枚举切换
struct OcrRoi {
    double dR1 = 0, dC1 = 0, dR2 = 479, dC2 = 639;   // 缺省覆盖整幅常见分辨率（640x480）
};
// 20260905 ZJH OCR 参数（T1 设计 §5.6，第三个追溯类算子，Task 7）：ROI 限定识别区域 + 分割阈值/字符尺寸窗口
// 过滤断开的字符碎片 + 字体（隐含分类器 MLP/CNN）+ 比对文本/字符数/置信度三项判定。
// closeWidth/closeHeight 是 TDD 过程中由 RED 驱动出来的补充参数（brief 计划外允许项）：点阵喷码的字符由离散的点
// 组成，Threshold 直接 Connection 会把每个点切成一个区域，字符数暴涨、每个碎片单独送进分类器全是垃圾识别结果——
// 必须先用 ClosingRectangle1 把同一字符内的点粘合成一体，核大小因喷码点距不同而异，暴露给现场按实际点距调。
// 20260905 ZJH 修复轮 1（Ruling 33）：默认改成 1×1（恒等闭运算），不再默认 7×7——7×7 对全部 8 种字体无条件生效，
// 其中 7 种是连续印刷字体，没验证过粘连风险；1×1 让默认状态对连续印刷字体零影响，点阵/喷码字体现场按需调 5~9
// （示例图 dot_print_01.png 实测：3×3 跑出 charCount=136，7×7 收敛到 12，与 9×9 结果一致，见 task-7-report.md）
// 20260905 ZJH 修复轮 1（Ruling 32）：ignoreReject 剔除 chr(26) 拒识占位符——HALCON 文档「按惯例，拒识类别是
// 额外符号 chr(26)」，追溯工具最核心的用法是拿识别文本去比对人类可读的期望值，混进控制字符会让比对永远失败，
// 默认剔除；rejectCount 是诊断字段，不加判定参数（YAGNI）
class OcrParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    OcrRoi  roi() const { return m_roi; }
    QString font() const { return m_strFont; }
    QString polarity() const { return m_strPolarity; }
    double  threshold() const { return m_dThreshold; }
    double  charWidthMin() const { return m_dCharWidthMin; }
    double  charWidthMax() const { return m_dCharWidthMax; }
    double  charHeightMin() const { return m_dCharHeightMin; }
    double  charHeightMax() const { return m_dCharHeightMax; }
    int     closeWidth() const { return m_nCloseWidth; }
    int     closeHeight() const { return m_nCloseHeight; }
    bool    ignoreReject() const { return m_bIgnoreReject; }
    QString expectText() const { return m_strExpectText; }
    // 20260913 ZJH M6d / A-29
    QString segMode() const { return m_strSegMode; }
    int     autoMinCharHeight() const { return m_nAutoMinCharHeight; }
    int     autoMinContrast() const { return m_nAutoMinContrast; }
    bool    autoEliminateBorderBlobs() const { return m_bAutoEliminateBorderBlobs; }
    int     timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH find_text 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    QString pattern() const { return m_strPattern; }
    const QRegularExpression& patternRe() const { return m_rePattern; }
    double  charCountMin() const { return m_dCharCountMin; }
    double  charCountMax() const { return m_dCharCountMax; }
    double  confidenceMin() const { return m_dConfidenceMin; }
    // 20260930 ZJH P8b 字模比对（OCV，设计 2026-09-30-quartz-p8-m6e-design.md 裁定 P8-d / P8-d′ / P8-e）
    bool    ocvMode() const { return m_bOcvMode; }
    QString ocvFile() const { return m_strOcvFile; }
    int     ocvTeachRequest() const { return m_nOcvTeachRequest; }
    double  ocvAbsThreshold() const { return m_dOcvAbsThreshold; }
    double  ocvVarThreshold() const { return m_dOcvVarThreshold; }
    double  ocvDiffMax() const { return m_dOcvDiffMax; }
    // 20261027 ZJH A1-a1b 识别引擎（classic / deep）、深度模型档（compact / default）、推理设备（auto / cpu / gpu）
    QString engine() const { return m_strEngine; }
    QString deepModel() const { return m_strDeepModel; }
    QString device() const { return m_strDevice; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    OcrRoi  m_roi;
    QString m_strFont = QStringLiteral("Universal_0-9A-Z_Rej.occ");
    QString m_strPolarity = QStringLiteral("dark");
    double  m_dThreshold = 128.0;
    double  m_dCharWidthMin = 3.0, m_dCharWidthMax = 200.0;
    double  m_dCharHeightMin = 5.0, m_dCharHeightMax = 200.0;
    int     m_nCloseWidth = 1, m_nCloseHeight = 1;
    bool    m_bIgnoreReject = true;
    QString m_strExpectText;
    // 20260913 ZJH M6d / A-29：分割方式。**缺省仍是 manual**——老配方调好的阈值/宽高/闭运算
    // 一个字都不能被悄悄换掉。auto 走 find_text，由 HALCON 自己找文本行
    QString m_strSegMode = QStringLiteral("manual");
    int     m_nAutoMinCharHeight = 16;
    int     m_nAutoMinContrast = 0;          // 0 = 不下发，交给 find_text 的隐式默认
    bool    m_bAutoEliminateBorderBlobs = false;
    int     m_nTimeoutMs = 0;                // 20260929 ZJH 0 = 自动（10 秒兜底）
    QString m_strPattern;
    QRegularExpression m_rePattern;
    // 20260906 ZJH Important 2（Ruling 37）：charCountMin 成员默认同步 specs() 的新默认值 1（没识别到任何
    // 字符判 NG，与一维码/二维码一致）；Minor 6：confidenceMin 成员默认同步 0.3（HALCON 自带点阵图两种
    // 字体实测最低置信度 0.437748/0.316585，默认 0.5 现场首次配置点阵字体必撞 NG）
    double  m_dCharCountMin = 1.0, m_dCharCountMax = 1e9;
    double  m_dConfidenceMin = 0.3;
    // 20260930 ZJH P8b：缺省关——老配方逐位不变；成员缺省与 specs() 的缺省一致
    bool    m_bOcvMode = false;
    QString m_strOcvFile;
    int     m_nOcvTeachRequest = 0;
    double  m_dOcvAbsThreshold = 30.0;
    double  m_dOcvVarThreshold = 1.0;
    double  m_dOcvDiffMax = 20.0;
    // 20261027 ZJH A1-a1b：缺省传统字体（旧方案逐字不变）；成员缺省与 specs() 一致
    QString m_strEngine = QStringLiteral("classic");
    QString m_strDeepModel = QStringLiteral("compact");
    QString m_strDevice = QStringLiteral("auto");
};
}
