#pragma once
// 20260919 ZJH 「建模」页的纯逻辑层（用户 09-19：「制作模板的过程有点反人类了，研究下大厂的做法」）。
//
// 研究结论（三家的共同点，正是我们缺的）：
//   · 康耐视 In-Sight EasyBuilder —— 左边一条固定的**应用步骤栏**，下一步永远在眼前；加 PatMax 工具时
//     当场弹出**两个套着的框**（Model 区 + Search 区），拖好按 OK 就完事，**没有单独的训练按钮**。
//   · MVTec MERLIC（easyTouch）—— 鼠标划过图，软件自动高亮可能的目标，点一下就选中，不配任何参数。
//   · 基恩士 CV-X（自动示教）—— 给一批 OK 品，软件自己学"好的长什么样"。
// 归成三条：**模型区与搜索区是一次给的**、**软件先猜人来改**、**主线可见**。
//
// 本层负责第三条与第二条的前半：算出"这个节点建模到哪一步了"，以及"还没画过时该给一个什么样的默认框"。
// 不含任何 QWidget——TestModelSetup.cpp 用手工造的规格与参数离屏钉住每一条规则。
//
// 20260919 ZJH 为什么默认框要在这里现算、而不是写进 ParamSpec::varDefault：
// 规格是算子的**静态**声明，主从两端靠它算参数签名（ParamSignature），让缺省值随图幅漂移，
// 两台一模一样的机器会握不上手。与 09-18 那个 imageFrom 下拉候选同一条理由、同一种做法。
#include "ParamSpec.h"

#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20260919 ZJH 三个键名是**本项目的既定约定**，不是猜的：形状匹配 / 灰度匹配 / 形变匹配三个模板类算子
// 逐字都用这三个键（`grep '"modelRoi"' src/06检测工具` 可复核）。与 09-18 ImageBinding.cpp 里
// kKeyImageFrom / kFieldImage 同一种处理：集中成具名常量，写错一个字母是编译期的事而不是运行期
// "界面看着连上了、参数纹丝不动"。
// 判"是不是模板类节点"用的是 refImage **在不在规格里**，不是类型名——将来新加的模板类算子自动就认
QString keyRefImage();    // "refImage"：参考图路径。有它 = 这个算子要建模
QString keyModelRoi();    // "modelRoi"：模型区（从参考图的这一块建模）
// 20260919 ZJH 规格里有没有某个键。（20261111 ZJH S5：原三处共用——要不要建模、有没有搜索区、有没有掩模；现在剩要不要建模与穴位键两处）
bool hasSpec(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey);
// 取某个键的规格缺省值；键不在规格里返回空 QVariant
QVariant specDefault(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey);

// 20260919 ZJH 这个算子需不需要建模 = 规格里有 refImage
bool needsModeling(const QVector<abi::ParamSpec>& vecSpecs);

// 20261111 ZJH S5 评审 S1：原来这里还有两大块——「默认框跟着图走」（centeredRoi / fullRoi / roiIsUntouched）与「建模五步主线」（ModelStepState / ModelStep /
// ModelFacts / modelSteps / canCommitModel，加 keySearchRoi / keySearchMode 两个键名）。它们只服务于节点设置窗口的建模页（ModelPage），窗口整窗退役后
// 全仓只剩 TestModelSetup 在调，连同用例一并删除；主界面的建模主线在模板页里做（先拖框、训练出版本，自动建议见 ModelSuggest）。

}   // namespace quartz::ui
