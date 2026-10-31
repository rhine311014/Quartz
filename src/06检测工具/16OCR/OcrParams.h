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
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验后写进成员，拒绝时一个字都不改
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成方案文件的 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 装回（走 fromSet 校验）
    QString imageFrom() const { return m_strImageFrom; }       // 20261031 ZJH 输入图键（节点名.字段）
    OcrRoi  roi() const { return m_roi; }                      // 20261031 ZJH 识别区域（参考坐标系）
    QString font() const { return m_strFont; }                 // 20261031 ZJH 字体文件名（扩展名定分类器）
    QString polarity() const { return m_strPolarity; }         // 20261031 ZJH 字符极性：dark 暗字 / bright 亮字
    double  threshold() const { return m_dThreshold; }         // 20261031 ZJH 手动分割的灰度阈值
    double  charWidthMin() const { return m_dCharWidthMin; }   // 20261031 ZJH 字符最小宽（px）
    double  charWidthMax() const { return m_dCharWidthMax; }   // 20261031 ZJH 字符最大宽（px）
    double  charHeightMin() const { return m_dCharHeightMin; }  // 20261031 ZJH 字符最小高（px）
    double  charHeightMax() const { return m_dCharHeightMax; }  // 20261031 ZJH 字符最大高（px）
    int     closeWidth() const { return m_nCloseWidth; }        // 20261031 ZJH 闭运算核宽（1 = 不做）
    int     closeHeight() const { return m_nCloseHeight; }      // 20261031 ZJH 闭运算核高（1 = 不做）
    bool    ignoreReject() const { return m_bIgnoreReject; }    // 20261031 ZJH 是否剔除拒识段
    QString expectText() const { return m_strExpectText; }      // 20261031 ZJH 比对文本（空 = 不比）
    // 20260913 ZJH M6d / A-29
    QString segMode() const { return m_strSegMode; }
    int     autoMinCharHeight() const { return m_nAutoMinCharHeight; }  // 20261031 ZJH 自动分割的最小字符高（px）
    int     autoMinContrast() const { return m_nAutoMinContrast; }      // 20261031 ZJH 自动分割的最小对比度（0 = 不下发）
    bool    autoEliminateBorderBlobs() const { return m_bAutoEliminateBorderBlobs; }  // 20261031 ZJH 自动分割是否丢掉贴边区域
    int     timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH find_text 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    QString pattern() const { return m_strPattern; }     // 20261031 ZJH 字符正则原文（空 = 不校验）
    const QRegularExpression& patternRe() const { return m_rePattern; }               // 20261031 ZJH 编译好的锚定式正则（整串匹配）
    double  charCountMin() const { return m_dCharCountMin; }  // 20261031 ZJH 字符数下限
    double  charCountMax() const { return m_dCharCountMax; }  // 20261031 ZJH 字符数上限
    double  confidenceMin() const { return m_dConfidenceMin; }                        // 20261031 ZJH 置信度下限
    // 20260930 ZJH P8b 字模比对（OCV，设计 2026-09-30-quartz-p8-m6e-design.md 裁定 P8-d / P8-d′ / P8-e）
    bool    ocvMode() const { return m_bOcvMode; }
    QString ocvFile() const { return m_strOcvFile; }  // 20261031 ZJH 字模文件路径（空 = 只在内存里）
    int     ocvTeachRequest() const { return m_nOcvTeachRequest; }  // 20261031 ZJH 示教计数器（递增一次 = 示教一次）
    double  ocvAbsThreshold() const { return m_dOcvAbsThreshold; }  // 20261031 ZJH 字模灰度容差（平处的噪声地板）
    double  ocvVarThreshold() const { return m_dOcvVarThreshold; }  // 20261031 ZJH 边缘容差倍数
    double  ocvDiffMax() const { return m_dOcvDiffMax; }            // 20261031 ZJH 字模差异上限（px2）
    // 20261027 ZJH A1-a1b 识别引擎（classic / deep）、深度模型档（compact / default）、推理设备（auto / cpu / gpu）
    QString engine() const { return m_strEngine; }
    QString deepModel() const { return m_strDeepModel; }            // 20261031 ZJH 深度模型档：compact / default
    QString device() const { return m_strDevice; }                  // 20261031 ZJH 推理设备：auto / cpu / gpu
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");           // 20261031 ZJH 缺省读图像源节点的图
    OcrRoi  m_roi;  // 20261031 ZJH 识别区域，缺省 640x480 整幅
    QString m_strFont = QStringLiteral("Universal_0-9A-Z_Rej.occ");  // 20261031 ZJH 缺省 CNN 通用字体（数字 + 大写）
    QString m_strPolarity = QStringLiteral("dark");                  // 20261031 ZJH 缺省暗字亮底
    double  m_dThreshold = 128.0;  // 20261031 ZJH 缺省阈值取中灰
    double  m_dCharWidthMin = 3.0, m_dCharWidthMax = 200.0;          // 20261031 ZJH 字宽筛选窗口，缺省 3–200 px
    double  m_dCharHeightMin = 5.0, m_dCharHeightMax = 200.0;        // 20261031 ZJH 字高筛选窗口，缺省 5–200 px
    int     m_nCloseWidth = 1, m_nCloseHeight = 1;                   // 20261031 ZJH 闭运算核缺省 1×1，等于不做
    bool    m_bIgnoreReject = true;  // 20261031 ZJH 缺省剔除拒识段
    QString m_strExpectText;         // 20261031 ZJH 缺省不比对
    // 20260913 ZJH M6d / A-29：分割方式。**缺省仍是 manual**——老配方调好的阈值/宽高/闭运算
    // 一个字都不能被悄悄换掉。auto 走 find_text，由 HALCON 自己找文本行
    QString m_strSegMode = QStringLiteral("manual");
    int     m_nAutoMinCharHeight = 16;       // 20261031 ZJH 自动分割最小字符高缺省 16 px
    int     m_nAutoMinContrast = 0;          // 0 = 不下发，交给 find_text 的隐式默认
    bool    m_bAutoEliminateBorderBlobs = false;  // 20261031 ZJH 缺省不丢贴边区域
    int     m_nTimeoutMs = 0;                // 20260929 ZJH 0 = 自动（10 秒兜底）
    QString m_strPattern;                    // 20261031 ZJH 正则原文，缺省空
    QRegularExpression m_rePattern;          // 20261031 ZJH 编译好的正则，fromSet 里建一次
    // 20260906 ZJH Important 2（Ruling 37）：charCountMin 成员默认同步 specs() 的新默认值 1（没识别到任何
    // 字符判 NG，与一维码/二维码一致）；Minor 6：confidenceMin 成员默认同步 0.3（HALCON 自带点阵图两种
    // 字体实测最低置信度 0.437748/0.316585，默认 0.5 现场首次配置点阵字体必撞 NG）
    double  m_dCharCountMin = 1.0, m_dCharCountMax = 1e9;
    double  m_dConfidenceMin = 0.3;  // 20261031 ZJH 置信度下限缺省 0.3（理由见上）
    // 20260930 ZJH P8b：缺省关——老配方逐位不变；成员缺省与 specs() 的缺省一致
    bool    m_bOcvMode = false;
    QString m_strOcvFile;            // 20261031 ZJH 字模文件，缺省空（只在内存里）
    int     m_nOcvTeachRequest = 0;  // 20261031 ZJH 示教计数，缺省 0
    double  m_dOcvAbsThreshold = 30.0;  // 20261031 ZJH 字模灰度容差缺省 30
    double  m_dOcvVarThreshold = 1.0;   // 20261031 ZJH 边缘容差倍数缺省 1
    double  m_dOcvDiffMax = 20.0;       // 20261031 ZJH 字模差异上限缺省 20 px2
    // 20261027 ZJH A1-a1b：缺省传统字体（旧方案逐字不变）；成员缺省与 specs() 一致
    QString m_strEngine = QStringLiteral("classic");
    QString m_strDeepModel = QStringLiteral("compact");  // 20261031 ZJH 深度模型档缺省精简
    QString m_strDevice = QStringLiteral("auto");        // 20261031 ZJH 推理设备缺省自动
};
}
