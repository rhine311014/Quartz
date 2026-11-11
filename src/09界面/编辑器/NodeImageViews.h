#pragma once
// 20260925 ZJH B5（阿丘 txcz.png / gdlt.png：多图算子画布上方可切图）：一个节点在预览里**能切到哪几张图**。
//
// 为什么要算：本地试跑的底图永远是第一个图像源那张，而 12 个出图算子（预处理、几何校正、二值化、去模糊、
// 光度立体……）的输出界面上一张都看不到，调这几类节点只能看下游找圆找边的结果间接猜。
//
// 「输入」取本节点参数 imageFrom 指的键，**不是**底图：流程 取图 → 预处理 → 去模糊 里，去模糊真正读的是
// 「预处理.image」。拿底图冒充输入，比对出来的差异里就混进了预处理的效果。
// 纯函数（只认 Flow / FieldDesc / 键集合），TestNodeImageViews.cpp 在测试进程里直接跑
#include "FieldDesc.h"
#include "Flow.h"

#include <QSet>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260925 ZJH 一张可看的输出图
struct NodeImageOutput {
    QString strKey;       // 结果表键「节点.字段」，到 LocalRunResult::images 里取图用
    QString strDisplay;   // 界面上的名字：FieldDesc::strDisplay（「反照率图」），空则退回字段名
};

// 20260925 ZJH 一个节点的可切选项
struct NodeImageViews {
    QString                   strInputKey;   // 本节点真正读的那张；空 = 读的就是底图，或这一轮结果里没有这张
    QVector<NodeImageOutput>  vecOutputs;    // 本节点这一轮写出的图，按算子声明 outputFields 的顺序
};

// 20260925 ZJH 与底图是同一张的那个键：流程里**第一个**图像源节点的「名.image」。依据是本地执行器的源图回填
// （LocalFlowRunner.cpp：只认第一个 ImageSource，把它这一轮的 image 当显示帧），节点设置窗口再把它设成工作图。
// 流程里没有图像源返回空串
QString baseImageKey(const vision::Flow& flow);

// 20261110 ZJH 多图像源：选中节点自己的底图键。节点是图像源 = 它自己的「名.image」；是下游工具 = 沿连线往上游（广度优先，最近的先）
// 找到的那个图像源；上游没有图像源、节点名为空或不在流程里 = 退回第一个图像源（单图像源流程与上面一个参数的版本逐字相同）
QString baseImageKey(const vision::Flow& flow, const QString& strNode);
// 20261110 ZJH 多图像源：上面那个函数用的上游查找——选中节点所属那一路的图像源节点名（同一套规则，返回名字而不是图键；没有图像源 = 空串）。
// 没试跑时按它找这一路钉住的图（FlowEditController 的显示替身与取样都走它）
QString baseSourceNode(const vision::Flow& flow, const QString& strNode);

// 20260925 ZJH 算一个节点的可切选项。
//   node         —— 节点（读它的 imageFrom 参数；一串键时取第一个，光度立体 / 景深融合就是一串）
//   vecFields    —— 该节点类型的输出字段（ToolRegistry::outputFields），决定输出图的顺序与中文名
//   setImageKeys —— 这一轮结果里有的图键（LocalRunResult::images 的键）；没有的不列——列了点下去是空的
//   strBaseKey   —— baseImageKey() 的结果：输入或输出恰好就是底图那张时不单列（点了画面不变，只会让人困惑）
NodeImageViews nodeImageViews(const vision::FlowNode& node, const QVector<abi::FieldDesc>& vecFields,
                              const QSet<QString>& setImageKeys, const QString& strBaseKey);

}
