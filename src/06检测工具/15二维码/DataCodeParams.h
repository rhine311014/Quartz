#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 二维码的 ROI 只有 rect1 一种形状（读码区域轴对齐；符号本身可以是斜的，find_data_code_2d 自己会找方向），
// 与一维码 BarCodeRoi 同一取舍，不需要 C4 那套三形状 + shape 枚举切换
struct DataCodeRoi {
    double dR1 = 0, dC1 = 0, dR2 = 479, dC2 = 639;   // 缺省覆盖整幅常见分辨率（640x480）
};
// 20260910 ZJH T2 P1 Task 7「按预设」哨兵：两个 Enum 型可选参数（contrastTolerance / deformationTolerance）
// 取这个值时**不下发** SetDataCode2dParam，让 default_parameters 档位的隐式默认说了算。
// Int 型可选参数用 0 表达同一含义（HALCON 侧这些参数的合法下界都 ≥1，0 不会与真实取值撞车）。
// 写成常量而不是散落的字面量：DataCodeParams.cpp 的枚举表与 DataCodeTool.cpp 的下发判断必须用同一个字符串
inline constexpr const char* kDataCodePreset = "preset";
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
    // 20260910 ZJH T2 P1 Task 7 八个新键的访问器。除 stopAfterResultNum（走 find_data_code_2d 的 GenParam）外，
    // 其余七个都是 set_data_code_2d_param 的模型参数，取 0/preset 时一律不下发（见 DataCodeTool.cpp configureModel）
    int         stopAfterResultNum() const { return m_nStopAfterResultNum; }
    int         moduleSizeMin() const { return m_nModuleSizeMin; }
    int         moduleSizeMax() const { return m_nModuleSizeMax; }
    int         symbolSizeMin() const { return m_nSymbolSizeMin; }
    int         symbolSizeMax() const { return m_nSymbolSizeMax; }
    int         contrastMin() const { return m_nContrastMin; }
    QString     contrastTolerance() const { return m_strContrastTolerance; }
    QString     deformationTolerance() const { return m_strDeformationTolerance; }
    // 20260913 ZJH M6d / A-28
    QString     codeTypes() const { return m_strCodeTypes; }
    const QStringList& codeTypeList() const { return m_lstCodeTypeList; }
    QString     mirrored() const { return m_strMirrored; }
    bool        gradeIso15415() const { return m_bGradeIso15415; }
    double      gradeMin() const { return m_dGradeMin; }
    QString     pattern() const { return m_strPattern; }
    const QRegularExpression& patternRe() const { return m_rePattern; }
private:
    QString     m_strImageFrom = QStringLiteral("图像源.image");
    DataCodeRoi m_roi;
    QString     m_strCodeType = QStringLiteral("Data Matrix ECC 200");
    QString     m_strPreset = QStringLiteral("standard_recognition");
    QString     m_strPolarity = QStringLiteral("any");
    int         m_nTimeoutMs = 200;
    QString     m_strExpectText;
    double      m_dCountMin = 1.0, m_dCountMax = 1e9;
    // 20260910 ZJH T2 P1 Task 7：缺省全是「不下发」（0 / preset），保证老配方（JSON 里没有这八个键）
    // 载入后与 Task 6 的行为逐字节一致——新参数不许在用户毫无察觉的情况下改变既有方案的解码结果
    int         m_nStopAfterResultNum = 0;               // 0=不限，FindDataCode2d 沿用 kMaxSearchSymbols(1000)
    int         m_nModuleSizeMin = 0, m_nModuleSizeMax = 0;   // 模块尺寸（像素）上下限，0=按识别档位预设
    int         m_nSymbolSizeMin = 0, m_nSymbolSizeMax = 0;   // 符号尺寸（模块数，含义随码制）上下限，0=按预设
    int         m_nContrastMin = 0;                      // 最小前景/背景灰度差，0=按预设
    QString     m_strContrastTolerance = QLatin1String(kDataCodePreset);      // 局部对比度容差，preset=不下发
    QString     m_strDeformationTolerance = QLatin1String(kDataCodePreset);   // 曲面形变容差，preset=不下发
    // 20260913 ZJH M6d / A-28。**没有 HALCON 意义上的 auto**：create_data_code_2d_model 的 SymbolType
    // 是 const HString&（头文件确认，单值），类型在建模时定死。所谓「自动」只能是「建 N 个模型依次试」，
    // 所以这里存的是一张清单，run() 里按清单顺序试、**第一个读到就收手**
    QString     m_strCodeTypes;
    QStringList m_lstCodeTypeList;
    QString     m_strMirrored = QStringLiteral("any");
    bool        m_bGradeIso15415 = false;
    double      m_dGradeMin = -1e9;
    QString     m_strPattern;
    QRegularExpression m_rePattern;
};
}
