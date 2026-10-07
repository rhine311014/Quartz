#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5a：「按品种编辑模板」界面的组合根钩子。
//
// 界面层（09）不能包含 06检测工具/00公共（TestSourceRules），而模板级键的缺省、跨键校验（含精定位 validateFine）、精定位 JSON 的规范化、
// 位置的取图变换（R-119）都在那几个 header-only 文件里（BvRoughModel.h / BvFineModel.h / BvImageTransferModel.h / BvImageTransfer.h）——插件用的就是它们。
// 组合根两边都看得见：在这里把它们包成 std::function 交给界面（ui::BvTemplateHooks），界面与插件按同一份规则判，不各写一份。
// 20261007 ZJH P2-4b 评审 Minor 6：节点参数 → 变换用与插件同一个 bv::transferFromParams（BvImageTransferModel.h，只用 QtCore）；
// 调机态的变换后工作图要跑插件同一条 HALCON 管线，所以本文件的 .cpp 是组合根里唯一包含 BvImageTransfer.h（带 HalconCpp.h）的地方
// （TestSourceRules「组合根只包含 06/00公共 里不带 HALCON 的头」的例外清单）。
// 本文件编进 quartz 与 quartz_tests（同 AlignImport / AlignWiring）。
// 20261007 ZJH P2-5a 评审 m1：钩子再加 fnAuxShortfall——改了模板之后这个位置在这个品种下还出不出得了对位方式要的辅助点
//（align::alignAuxMaskAt × bv::auxCapabilityOfNodeParams，与装配期核对同一套），「BV 模板」条当场红字提示（照写）。
// ============================================================================
#include "BvTemplateEdit.h"   // ui::BvTemplateHooks（09界面/对位页）

#include <QPointF>       // 20261007 ZJH P2-5b 手动选点的点
#include <QString>
#include <QVariantMap>
#include <functional>

namespace HalconCpp {
class HImage;   // 20261007 ZJH 只用引用 / 指针
}
namespace quartz::align {
class AlignDataStore;   // 20261007 ZJH 只用指针
}

namespace quartz::app {

// 20261007 ZJH 造界面要的钩子。fnStore：BV 工位名 → 运行数据（AlignWiring::store；可空 = 品种下拉只按节点里有模板的品种列）
ui::BvTemplateHooks makeBvTemplateHooks(std::function<align::AlignDataStore*(const QString&)> fnStore);

// 20261007 ZJH 节点参数里的取图变换会不会改动图像（软件 Gamma ≠ 1、Bayer、旋转 / 镜像、形态学任一开着）。
// 改动 = 节点定位用的是变换后的图，框选与训练也得在变换后的图上做（R-119 ③）
bool bvTransferActive(const QVariantMap& nodeParams);

// 20261007 ZJH 把相机原图按节点参数做同一组取图变换（bv::applyImageTransfer：Gamma → Bayer → 旋转 → 镜像 → 形态学），交回**深拷贝**的变换后图
// （不钉相机池块，可跨帧持有）。不改动图像时原样深拷贝；失败返回假并写原因
bool bvTransferWorkImage(const QVariantMap& nodeParams, const HalconCpp::HImage& hoIn, HalconCpp::HImage* pOut, QString* pErr);

// 20261007 ZJH P2-5b 手动选点（R-119 ④）：运行画面那一格显示的是相机原图（nWidth × nHeight），操作员点在原图上；定位节点（与引擎）要的是
// 取图变换之后的坐标——按节点参数的旋转 / 镜像（bv::transferPoint，像素中心口径）换过去。不旋转不镜像原样交回
QPointF bvPickToNodePoint(const QVariantMap& nodeParams, int nWidth, int nHeight, const QPointF& ptRaw);

}  // namespace quartz::app
