#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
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
// 20260905 ZJH 默认值实测依据：示例图 dot_print_01.png 上 3×3 核跑出 charCount=136（RED，点被切碎，
// 见 task-7-report.md），7×7 收敛到 charCount=12 且与 9×9 结果完全一致（说明 7×7 已经把每个字符内的点粘合
// 完整，继续加大核没有变化，只会增加相邻字符被错误粘连的风险），故默认取更保守的 7×7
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
    QString expectText() const { return m_strExpectText; }
    double  charCountMin() const { return m_dCharCountMin; }
    double  charCountMax() const { return m_dCharCountMax; }
    double  confidenceMin() const { return m_dConfidenceMin; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    OcrRoi  m_roi;
    QString m_strFont = QStringLiteral("Universal_0-9A-Z_Rej.occ");
    QString m_strPolarity = QStringLiteral("dark");
    double  m_dThreshold = 128.0;
    double  m_dCharWidthMin = 3.0, m_dCharWidthMax = 200.0;
    double  m_dCharHeightMin = 5.0, m_dCharHeightMax = 200.0;
    int     m_nCloseWidth = 7, m_nCloseHeight = 7;
    QString m_strExpectText;
    double  m_dCharCountMin = -1e9, m_dCharCountMax = 1e9;
    double  m_dConfidenceMin = 0.5;
};
}
