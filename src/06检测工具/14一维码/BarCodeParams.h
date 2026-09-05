#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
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
private:
    QString    m_strImageFrom = QStringLiteral("图像源.image");
    BarCodeRoi m_roi;
    QString    m_strCodeType = QStringLiteral("auto");
    double     m_dElementSizeMin = 1.5;
    int        m_nTimeoutMs = 100;
    QString    m_strExpectText;
    double     m_dCountMin = 1.0, m_dCountMax = 1e9;
};
}
