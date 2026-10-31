#pragma once
#include "DataCodeParams.h"
#include "ITool.h"
#include <HalconCpp.h>
#include <QStringList>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 二维码（T1 设计 §5.6，第二个追溯类算子）：HDataCode2D 句柄建一次缓存在成员里（建模型比
// SetDataCode2dParam 贵得多，与一维码 HBarCode 同一手法）；但 create_data_code_2d_model 的符号类型是建模时定死的
// （与一维码不同——HBarCode 的码制在 FindBarCode 调用时临时传，运行时可切），codeType 参数变了必须重建句柄，
// 所以多缓存一个 m_strModelType 记住上次建模用的类型，不一致就重建。读不到码/解码超时是产线上的正常 NG
// （Ok+ok=false），不是设备故障——Failed 只留给 HALCON 抛异常
class DataCodeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DataCode"); }  // 20261031 ZJH 类型名，登记工厂与配方里都认它
    QString typeName() const override { return staticTypeName(); }          // 20261031 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("二维码"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("追溯"); }      // 20261031 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DataCodeParams::specs(); }  // 20261031 ZJH 参数规格表，属性面板按它渲染
    QVector<abi::FieldDesc> outputFields() const override;                  // 20261031 ZJH 声明输出字段：码文、类型、个数、等级、中止码与判定
    // 20260910 ZJH T2 P1 Task 7：applyParams 从「只解析参数」升级成「解析 + 在临时模型上试下发」，实现挪进 .cpp。
    // 原因：新增的七个模型参数是否合法**取决于码制**（contrast_min 对 DM ECC200 是未知参数、deformation_tolerance
    // 对 Micro QR/PDF417/Aztec 是未知参数、symbol_size_* 的合法区间每种码制都不同），只有真的下发给 HALCON 才知道。
    // 不在这里拦，错误会推迟到 run() 变成一次 Failed（故障色），现场看到的是「设备坏了」而不是「参数填错了」
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 每帧执行：按类型清单读码并判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }  // 20261031 ZJH 参数存进配方 JSON
    // 20260912 ZJH A3-T2：load 不经 applyParams，参数换了一整套，已下发标记必须跟着作废
    void load(const QJsonObject& o) override { m_params.fromJson(o); m_bParamsSent = false; }
private:
    DataCodeParams          m_params;  // 20261031 ZJH 本节点的参数
    // 20260913 ZJH M6d / A-28：从「一个模型」变成「一串模型」。HALCON 的 create_data_code_2d_model
    // 只吃**单个**符号类型（HDataCode2D.h 确认签名是 const HString&），运行时也换不了，
    // 所以「自动判别」只能是「建 N 个模型按清单顺序试」。单选类型时 N=1，与改造前逐字等价
    QVector<HalconCpp::HDataCode2D> m_vecModels;
    QStringList             m_lstModelTypes;     // 与 m_vecModels 一一对应；与当前参数的清单不一致就整体重建
    bool                    m_bModelReady = false;  // 20261031 ZJH 模型串是否已建好
    // 20260912 ZJH A3-T2：整套解码参数是否已经下发到当前这个模型句柄上。原实现**每帧**调一次
    // configureModel，而它的第一步是 `default_parameters`——把模型全部参数复位到档位默认，
    // 是这一族里最贵的一个调用；后面还要跟 3 到 10 次 SetDataCode2dParam，每个都各带一层 try/catch。
    // 参数在两帧之间几乎从不变化，所以改成「变过才发」。置 false 的时机只有三处：applyParams（下面那个
    // 重载的末尾）、load、以及重建模型句柄（新句柄上什么都没设过），覆盖参数或句柄变化的全部路径
    bool                    m_bParamsSent = false;
};
}
