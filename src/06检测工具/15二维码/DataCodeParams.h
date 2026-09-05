#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 二维码的 ROI 只有 rect1 一种形状（读码区域轴对齐；符号本身可以是斜的，find_data_code_2d 自己会找方向），
// 与一维码 BarCodeRoi 同一取舍，不需要 C4 那套三形状 + shape 枚举切换
struct DataCodeRoi {
    double dR1 = 0, dC1 = 0, dR2 = 479, dC2 = 639;   // 缺省覆盖整幅常见分辨率（640x480）
};
// 20260905 ZJH 二维码参数（T1 设计 §5.6，追溯类，Task 6）：ROI 限定搜索范围 + 符号类型/识别档位/极性/超时
// 下发给 HDataCode2D + 比对文本判定。与一维码 BarCodeParams 的关键差异：codeType 没有 "auto"——
// create_data_code_2d_model 建模时就定死符号类型，不像 HBarCode 那样能在 FindBarCode 调用时临时传 "auto" 自动判别
// （brief 顶部核实块：get_data_code_2d_results.html 的结果名里没有 symbol_type，只能查 decoded_data/decoded_string/
// status/symbol_rows/symbol_cols 等，没有「判别出的实际符号类型」这个结果，所以 codeType 输出只能回显参数）
class DataCodeParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString     imageFrom() const { return m_strImageFrom; }
    DataCodeRoi roi() const { return m_roi; }
    QString     codeType() const { return m_strCodeType; }
    QString     preset() const { return m_strPreset; }
    QString     polarity() const { return m_strPolarity; }
    int         timeoutMs() const { return m_nTimeoutMs; }
    QString     expectText() const { return m_strExpectText; }
    double      countMin() const { return m_dCountMin; }
    double      countMax() const { return m_dCountMax; }
private:
    QString     m_strImageFrom = QStringLiteral("图像源.image");
    DataCodeRoi m_roi;
    QString     m_strCodeType = QStringLiteral("Data Matrix ECC 200");
    QString     m_strPreset = QStringLiteral("standard_recognition");
    QString     m_strPolarity = QStringLiteral("any");
    int         m_nTimeoutMs = 200;
    QString     m_strExpectText;
    double      m_dCountMin = 1.0, m_dCountMax = 1e9;
};
}
