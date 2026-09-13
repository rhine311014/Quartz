#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 一维码的 ROI 只有 rect1 一种形状（条码框轴对齐；条码本身可以是斜的，find_bar_code 自己会找方向），
// 不需要 C4 那套三形状 + shape 枚举切换，直接存左上右下四个角点即可
struct BarCodeRoi {
    double dR1 = 0, dC1 = 0, dR2 = 479, dC2 = 639;   // 缺省覆盖整幅常见分辨率（640x480）
};
// 20260905 ZJH 一维码参数（T1 设计 §5.5，追溯类）：ROI 限定搜索范围 + 码制/最小模块宽/超时下发给 HBarCode + 比对文本判定
class BarCodeParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString    imageFrom() const { return m_strImageFrom; }
    BarCodeRoi roi() const { return m_roi; }
    QString    codeType() const { return m_strCodeType; }
    double     elementSizeMin() const { return m_dElementSizeMin; }
    int        timeoutMs() const { return m_nTimeoutMs; }
    QString    expectText() const { return m_strExpectText; }
    double     countMin() const { return m_dCountMin; }
    double     countMax() const { return m_dCountMax; }
    // 20260910 ZJH T2 P1 新增六键：前四个直接下发 HALCON find_bar_code 的同名解码参数（见 BarCodeTool::run）
    double     elementSizeMax() const { return m_dElementSizeMax; }
    double     orientation() const { return m_dOrientation; }
    double     orientationTol() const { return m_dOrientationTol; }
    double     measThresh() const { return m_dMeasThresh; }
    // 20260910 ZJH stop_after_result_num：0=不限，BarCodeTool 只在 >0 时才下发这个 GenParam
    int        stopAfterResultNum() const { return m_nStopAfterResultNum; }
    // 20260910 ZJH codeTypes 原始文本（逗号分隔），按原样落盘往返；解析结果见 codeTypeList()
    QString    codeTypes() const { return m_strCodeTypes; }
    // 20260913 ZJH M6d / A-27：码文正则校验与 ISO 15416 印刷质量分级
    QString    pattern() const { return m_strPattern; }
    // 20260913 ZJH 正则**在 fromSet 里编译一次**存起来，不要每帧现构造：QRegularExpression 把编译结果
    // 缓存在对象内部，每帧新建一个对象等于每帧重新编译一遍 PCRE
    const QRegularExpression& patternRe() const { return m_rePattern; }
    bool       gradeIso15416() const { return m_bGradeIso15416; }
    int        reflectanceRef() const { return m_nReflectanceRef; }
    double     gradeMin() const { return m_dGradeMin; }
    // 20260910 ZJH 多码制清单（已校验、已 trim、已去空项）：空表示未启用多码制，调用方应改用 codeType() 单选值
    QStringList codeTypeList() const { return m_lstCodeTypeList; }
private:
    QString    m_strImageFrom = QStringLiteral("图像源.image");
    BarCodeRoi m_roi;
    QString    m_strCodeType = QStringLiteral("auto");
    double     m_dElementSizeMin = 1.5;
    int        m_nTimeoutMs = 100;
    QString    m_strExpectText;
    double     m_dCountMin = 1.0, m_dCountMax = 1e9;
    // 20260910 ZJH 缺省与 HALCON find_bar_code 自身缺省一致：老配方（没有这六个键）加载后解码结果逐位不变
    double     m_dElementSizeMax = 8.0;
    double     m_dOrientation = 0.0, m_dOrientationTol = 90.0;
    double     m_dMeasThresh = 0.05;
    int        m_nStopAfterResultNum = 0;
    QString    m_strCodeTypes;
    // 20260913 ZJH M6d / A-27。分级**缺省关**：HALCON 要求先开 persistence 模式（存解码中间结果）
    // 才能评级，那是实打实的内存与时间开销，产线跑起来并不需要逐帧评级
    QString    m_strPattern;
    QRegularExpression m_rePattern;
    bool       m_bGradeIso15416 = false;
    int        m_nReflectanceRef = 255;
    double     m_dGradeMin = -1e9;
    QStringList m_lstCodeTypeList;
};
}
