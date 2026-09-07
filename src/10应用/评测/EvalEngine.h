// 20260907 ZJH SM Task 11：评测引擎接口——经典（HALCON classic API 内联）与通用（真插件 ShapeMatch）两条路径统一成
// 同一形状：train() 建模一次，find() 反复在样本图上跑，EvalRunner 主循环不关心走的是哪条路径
#pragma once
#include "EvalConfig.h"
#include <HalconCpp.h>
#include <QString>
#include <limits>
#include <memory>

namespace quartz::vision { class ToolRegistry; }

namespace quartz::app::eval {

// 20260907 ZJH 一次 find() 的结果，两条引擎路径统一到这一份形状；double 缺省 NaN（未命中/该引擎不产出的量说不出话，
// 不该假装是 0——0 是一个会被当成"真值"参与误差统计的合法数）
struct EvalHit {
    bool   bFound     = false;
    double dRow       = std::numeric_limits<double>::quiet_NaN();
    double dCol       = std::numeric_limits<double>::quiet_NaN();
    double dAngleDeg  = std::numeric_limits<double>::quiet_NaN();
    double dScaleRow  = std::numeric_limits<double>::quiet_NaN();
    double dScaleCol  = std::numeric_limits<double>::quiet_NaN();
    double dClutter   = std::numeric_limits<double>::quiet_NaN();
    double dScore     = 0;   // 20260907 ZJH 与 EvalRow 同款例外：不是"真值 vs 实测"的误差量，未命中就是 0，NaN 没有意义
    int    nCount     = 0;
};

// 20260907 ZJH 评测引擎接口：train 一次建模（经典引擎现算模型，通用引擎驱动真插件 applyParams 落盘 .gshm），
// find 反复调用；两者都不抛异常（内部吞 HException，转成 *pErr 返回 false）
class IEvalEngine {
public:
    virtual ~IEvalEngine() = default;
    virtual QString name() const = 0;
    virtual bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString& strWorkDir, QString* pErr) = 0;
    virtual bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) = 0;
};

// 20260907 ZJH 引擎工厂："classic" 现场 new 一个不依赖插件的经典引擎；"generic" 从 registry 里 create("ShapeMatch")，
// 插件目录没扫到就返回空并给出原因；未知引擎名同样返回空
std::unique_ptr<IEvalEngine> makeEngine(const QString& strName, quartz::vision::ToolRegistry& registry, QString* pErr);

}   // namespace quartz::app::eval
