#pragma once
#include "OcrParams.h"
#include "OcvTemplates.h"   // 20260930 ZJH P8b 字模比对
#include "OcrDeep.h"        // 20261027 ZJH A1-a1b 深度 OCR
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20261027 ZJH A1-a1b：加了 engine——传统字体（下面这段说的）/ 深度 OCR（OcrDeep.h）；判定与输出字段两种共用
// 20260905 ZJH OCR（T1 设计 §5.6，第三个追溯类算子）：经典 OCR（字符分割 + HALCON 预训练字体识别），不做 Deep OCR
// （HDlModelOcr 需要 DL 运行时，与 S6 解耦，v1 加一个 engine 参数即可平滑升级，现在加是 YAGNI）。
// 字体句柄按字体名缓存（读字体是磁盘 IO，每帧读会把节拍拖垮）；.omc→HOCRMlp+DoOcrMultiClassMlp，
// .occ→HOCRCnn+DoOcrMultiClassCnn，两套分类器互不通用，用扩展名分派，不做独立 engine 参数
// （用户选字体已隐含分类器，多一个开关只会让两者不一致时行为不可预测）
class OcrTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Ocr"); }    // 20261031 ZJH 类型名（注册表与方案文件里的键），静态版给登记用
    QString typeName() const override { return staticTypeName(); }       // 20261031 ZJH 类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("OCR"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("AI"); }   // 20261027 ZJH A1：原「追溯」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return OcrParams::specs(); }  // 20261031 ZJH 参数规格表（界面按它渲染属性）
    QVector<abi::FieldDesc> outputFields() const override;               // 20261031 ZJH 声明本节点输出的结果字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;                     // 20261031 ZJH 校验并装入参数，拒绝时一个字都不改
    abi::ToolStatus run(abi::ToolContext& ctx) override;                 // 20261031 ZJH 跑一帧：分割、识别、字模比对、判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }     // 20261031 ZJH 参数存进方案文件
    void load(const QJsonObject& o) override { m_params.fromJson(o); }   // 20261031 ZJH 从方案文件读回参数
private:
    OcrParams          m_params;  // 20261031 ZJH 当前生效的参数
    HalconCpp::HOCRMlp m_mlp;     // 20261031 ZJH MLP 分类器句柄（.omc 字体用）
    HalconCpp::HOCRCnn m_cnn;     // 20261031 ZJH CNN 分类器句柄（.occ 字体用）
    bool               m_bFontReady = false;  // 20261031 ZJH 字体句柄已读好（出异常后置假，下一帧重读）
    QString            m_strLoadedFont;   // 20260905 ZJH 读字体是磁盘 IO，每帧读会把节拍拖垮；字体名变了才重读
    // 20260930 ZJH P8b 字模比对：字模（示教 / 装载 / 比对）与示教计数器的「上一次取值 + 待处理」。
    // 同差分比对：applyParams 只记下「点了示教」，示教要当前帧、在 run() 里做；第一次装参数（打开配方）不算点了示教
    OcvTemplates       m_ocv;
    bool               m_bParamsEverSet = false;  // 20261031 ZJH 装过参数没有（第一次装不算点了示教）
    int                m_nLastOcvTeach = 0;       // 20261031 ZJH 上次装参数时的示教计数
    bool               m_bOcvTeachPending = false;  // 20261031 ZJH 点了示教、等下一帧 run 去教
    DeepOcrEngine      m_deep;   // 20261027 ZJH A1-a1b 深度 OCR（模型档 + 设备不变不重建）
};
}
