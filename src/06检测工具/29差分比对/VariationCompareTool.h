#pragma once
#include "VariationCompareParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {

// 20260913 ZJH M6c 差分比对（A-22）。create → train×N → prepare → compare。
//
// **全部模型操作都在 run() 里做**，applyParams 只记下「有人点了按钮」。理由：
// 逐帧累加**必须**在 run() 里（要当前帧），把其余三个请求也放进 run() 就只有一个状态迁移点、
// 一条线程，状态机才说得清。代价是文件夹训练也要跑一次流程——设置窗口的「运行到此」正是为此存在。
//
// 训练态**不落盘**：中途换参数、换配方、重启就没了。这是有意的——半套训练态落盘比丢掉更危险，
// 现场不知道模型里到底攒了什么。只有「完成训练」才 prepare 并写资产。
class VariationCompareTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("VariationCompare"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("差分比对"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return VariationCompareParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }

private:
    void resetModel();
    // 20260913 ZJH 资产：与形状匹配同一套约定（已核实其 assetStem()）——参数给模型文件路径，
    // 经 abi::resolveRecipePath 解析（相对路径按配方目录解），去掉扩展名得到基名；
    // 写 <stem>.vam 与 <stem>.model.json，先写 .tmp 再整体改名提交
    QString assetStem() const;
    bool saveAssets(QString* pErr) const;
    bool loadAssets(QString* pErr);
    bool trainFromFolder(QString* pErr);
    // 20260928 ZJH HALCON 优化段 8：prepare 用的那套阈值。此前只在「完成训练」时按当时的阈值 prepare 一次，
    // 之后改阈值不生效、从文件装载也只认训练时烤进 .vam 的阈值；现在记下上次 prepare 的键，比对前与当前参数一比，不同就重新 prepare
    struct ThresholdKey {
        double dAbs = 0.0, dVar = 0.0;           // 过亮（不分开时两个方向共用）
        bool   bSplit = false;                   // 亮暗分开
        double dAbsDark = 0.0, dVarDark = 0.0;   // 过暗（不分开时归零：改了也不必重新 prepare）
        bool operator==(const ThresholdKey&) const = default;
    };
    ThresholdKey currentThresholdKey() const;    // 按当前参数算出的键
    void prepareThresholds();                    // 按当前参数 prepare 并记键；HALCON 抛异常由调用方的 catch 兜

    VariationCompareParams m_params;
    bool m_bParamsEverSet = false;
    // 四个请求计数器的上一次取值 + 待处理标志。计数器变了就置位，run() 里消费并清掉。
    // 用「待处理标志」而不是在 applyParams 里直接做，是因为逐帧累加要当前帧（见类注释）
    int  m_nLastTrain = 0, m_nLastFinish = 0, m_nLastClear = 0, m_nLastFolder = 0;
    bool m_bPendingTrain = false, m_bPendingFinish = false, m_bPendingClear = false, m_bPendingFolder = false;

    HalconCpp::HVariationModel m_model;
    bool  m_bTraining = false;    // 已 create、正在累加
    bool  m_bReady = false;       // 已 prepare，可以比对
    int   m_nTrainCount = 0;
    Hlong m_nModelW = 0, m_nModelH = 0;
    // 20260913 ZJH 落盘时的 alignByBase：训练与比对必须在同一个坐标系里，装载时不一致就拒绝
    // 20261029 ZJH 全仓审核 A5 第 5 条：run() 每帧比对前也与它核一次（模型就绪后在属性表里切开关同样拒绝）
    bool    m_bModelAlignByBase = false;
    // 装载只试一次：失败了每帧重试既慢又刷屏。基名变了才重试
    QString m_strLoadedFrom;
    QString m_strLoadError;
    ThresholdKey m_preparedKey;                  // 20260928 ZJH 段 8：模型上次 prepare 用的阈值
    bool         m_bPreparedKeyValid = false;    // 20260928 ZJH 段 8：假 = 刚装载 / 刚作废，还没按当前参数 prepare 过
};

}   // namespace quartz::tools
