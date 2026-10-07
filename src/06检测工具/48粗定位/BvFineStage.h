// 20261007 ZJH 对位 P2-4a：BV 粗定位节点的精定位段——粗定位每个候选之后跑一遍（BV 各工具 Base*ToolSearch 候选循环体的复刻）。
// 规格：docs/reference/bettervision/06-搜索工具.md §1.9（刚体跟随）、§1.10（卡尺）、§1.11（失败语义）、§3.1–§3.5（各工具的组装）。
// 只被本插件包含（HALCON 头只经插件私有头传递）
#pragma once
#include "BvRoughModel.h"   // 20261007 ZJH 模板与精定位配置（末尾带进 BvFineModel.h、BvCaliper.h）
#include "Overlay.h"        // 20261007 ZJH 叠加图元
#include <HalconCpp.h>      // 20261007 ZJH 搜索图（103 预处理就地改写）
#include <QPointF>
#include <QString>
#include <QVector>
#include <array>

namespace quartz::tools {

// 20261007 ZJH 粗定位交给精定位段的一个候选（06 §1.9：T = P − R(θ)O，子工具几何 x' = P + R(θ)(x − O)，不乘尺度）
struct BvRoughPose {
    QPointF         ptP;                                // 20261007 ZJH P：训练参考点在当前图的位置（GetPosition）
    double          dThetaDeg = 0.0;                    // 20261007 ZJH θ：粗定位角（度，BV 正向）
    QPointF         ptO;                                // 20261007 ZJH O：训练参考点（训练图坐标，GetModelOrigin / GetPatternOrigin）
    double          dScore = 0.0;                       // 20261007 ZJH 粗定位分数
    bool            bNoRough = false;                   // 20261007 ZJH 无粗定位（方式「固定点」= BV 索引 2）：P = O、θ = 0，子工具在训练位置
    bv::BvRoughMode mode = bv::BvRoughMode::Region;     // 20261007 ZJH 粗定位方式（302 的 aux2、105 模式 0 的辅助角按它分）
};

// 20261007 ZJH 照抄 BV 的怪行为的修正开关（节点级参数，缺省 = 与 BV 一致）
struct BvFineCompat {
    bool bFix302Aux2 = false;       // 20261007 ZJH X-72：302 区域版 / 无粗定位版也写 aux2（圆心）
    bool bFix105AuxAngle = false;   // 20261007 ZJH X-73：105 几何版模式 0 也写辅助角 0（= 粗定位角）
    bool bShowCalipers = false;     // 20261007 ZJH P2-5a 叠加里画随动后的卡尺框（节点参数 showCalipers；不是 BV 怪行为，只影响显示）
};

// 20261007 ZJH 精定位段的结局
struct BvFineOut {
    bool    bOk = false;                         // 20261007 ZJH 成功
    int     nErr = 0;                            // 20261007 ZJH 失败时的 BV 错误号（0 = BV 也不置码的失败：104 偏移非法 / 半径 NG）
    QString strWhy;                              // 20261007 ZJH 失败原因（附在「Err:%d…」之后）
    double  dX = 0.0;                            // 20261007 ZJH 主点 x
    double  dY = 0.0;                            // 20261007 ZJH 主点 y
    double  dAngle = 0.0;                        // 20261007 ZJH 角度（度，BV 正向）
    double  dScore = 0.0;                        // 20261007 ZJH 分数
    std::array<QPointF, 4> arrAux{};             // 20261007 ZJH 辅助点 0..3（没写的为 (0,0)，同 CSearchResult 缺省）
    std::array<double, 4>  arrAuxAngle{};        // 20261007 ZJH 辅助角 0..3（度）
    int     nAuxMask = 0;                        // 20261007 ZJH 这个结果实际写了哪些辅助点（第 k 位 = aux k）
    QVector<abi::OverlayItem> ov;                // 20261007 ZJH 叠加（拟合线 / 圆、拟合点、交点、灰度框）
};

// 20261007 ZJH 跑一个候选的精定位段。hoWork：转灰后的搜索图——103 开了预处理时就地改写（BV 两条线、各候选串行叠加在同一幅图上），
// 调用方在一次搜索里传同一个对象。nToolType 必须是 102 / 103 / 104 / 105 / 302（105 的检查工具由调用方另跑）
BvFineOut runFineStage(int nToolType, const bv::BvFineConfig& f, const BvRoughPose& pose, const BvFineCompat& compat, HalconCpp::HImage* pWork);

}   // namespace quartz::tools
