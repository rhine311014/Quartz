#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include "ThemeTokens.h"
#include "ParamSet.h"   // 20261103 ZJH newNodeParams 的返回类型

namespace quartz::ui {

// 20260913 ZJH M4-P5：加 Comm 一档（PLC读/PLC写/发送结果）。排在 Judge 之后、Template 之前——
// 工具箱里通信节点该跟在判定后面：它们是「把判定结果送出去」的一环
// 20260923 ZJH **Match 追加在末尾**（用户 09-22 的建议②：「工具目录加一个『匹配』分类，
// 把轮廓/灰度/形变三个并排、写清各自擅长什么」）。追加而不插在 Locate 后面，是因为
// 枚举的数值一旦错位，任何存过这些值的地方都会整体读错——与 ParamTier/ParamType 追加新档时
// 同一条纪律。**树上的先后与枚举顺序无关**：ToolBox 按"在目录表里首次出现的顺序"建一级项
// （ToolBox::rebuildTree），所以只要三个匹配算子在表里排在拟合直线前面，「匹配」就出现在「定位」之前
// 20260927 ZJH ④：Logic（逻辑）追加在末尾，给「条件」节点——不归判定（产品评审：与判定同色，操作员会把「不放行」读成 NG），
// 也不能归其它（目录用例要求每个已登记算子都有正经类别）
// 20261027 ZJH A1（裁定 A1-1）：Ai（AI 类：深度学习分类 / 异常 / 分割与 OCR）追加在末尾——同上，数值不错位；树上它出现在 OCR 那一行的位置（读码识别之后）
enum class ToolCategory { Acquire, Locate, Measure, Code, Judge, Comm, Template, Other, Match, Logic, Ai };

// 20260914 ZJH M1-T3（学基恩士 K3「按目的选工具」）：**目的**与上面的**类别**是两套正交的分法。
// 类别答的是"这个算子是什么"（定位/测量/读码…），是工程师的词；目的答的是"我想解决什么"
// （有没有 / 在哪 / 多大 / 有没有缺陷…），是新人与操作员的词。同一个算子可以属于多个目的
// （找圆既能"量尺寸"也能"定位置"），所以 ToolInfo 上是一张表而不是一个值。
// 新人测试的验收口径（总体计划 M1-T3）：**不看文档能找到「量圆直径」**
enum class ToolPurpose {
    Presence,    // 有没有：在不在、有几个
    Position,    // 在哪里：位置、角度、偏移
    Dimension,   // 多大：长宽高径、间距
    Defect,      // 有没有缺陷：划痕、脏污、缺角
    Code,        // 读码：一维码、二维码
    Text,        // 读字：OCR
    Color,       // 颜色/灰度：亮度、色差
    Logic,       // 逻辑：判定、几何运算、位置修正
    Output,      // 送出去：PLC、上位机
    Count        // 哨兵
};
constexpr int kToolPurposeCount = static_cast<int>(ToolPurpose::Count);  // 20261031 ZJH 目的的个数，遍历全部目的时用作上界

// 20261031 ZJH 工具目录里的一条：注册名、显示名、类别、是否缺省隐藏，以及按目的选工具要的三样
struct ToolInfo {
    QString      strType;         // 注册名，如 "ShapeMatch"
    QString      strDisplay;      // 中文名，如 "形状匹配"
    ToolCategory category = ToolCategory::Other;  // 20261031 ZJH 所属类别，决定工具箱分组与节点颜色
    bool         bHiddenByDefault = false;   // Template 缺省隐藏
    // 20260914 ZJH M1-T3：按目的选工具要的三样。
    // lstPurposes：这个算子能解决哪几类问题；strHint：一句人话，告诉新人"它是干什么的"（卡片上显示）；
    // lstAliases：搜索用的别名（"直径""圆心"→ 找圆），现场的叫法与算子名常常对不上
    QVector<ToolPurpose> lstPurposes;
    QString              strHint;  // 20261031 ZJH 卡片上那一句人话说明
    QStringList          lstAliases;  // 20261031 ZJH 搜索用的别名
};

// 20260906 ZJH UI 侧静态目录（U1 设计 §8）：类型名以插件 staticTypeName() 为准，13 个已核对。未知类型回退为「其它 + 类型名」
class ToolCatalog {
public:
    static ToolInfo         info(const QString& strType);             // 20261031 ZJH 按注册名查一条，查不到回退成「其它」
    static QVector<ToolInfo> all();                                   // 目录顺序 = 工具箱顺序
    static QString          categoryName(ToolCategory c);            // 采集 / 定位 / 测量 / 读码识别 / 判定 / 模板 / 其它
    static QColor           categoryColor(ToolCategory c, const ThemeTokens& t);  // 20261031 ZJH 类别对应的节点色，取自当前主题令牌
    // 20261028 ZJH P3-z（设计 §2「工具库每个类别一个图标」）：类别的图标名（IconNames.h 里的 kCat* 等，纯函数）。各类别互不相同
    static QString          categoryIconName(ToolCategory c);

    // 20260914 ZJH M1-T3：按目的选工具。
    static QString           purposeName(ToolPurpose p);   // 「有没有」「在哪里」「多大」…新人的词
    static QString           purposeHint(ToolPurpose p);   // 目的那一栏下面那行小字
    static QVector<ToolPurpose> allPurposes();             // 显示顺序 = 枚举顺序
    // 某个目的下有哪些工具（目录顺序）。bIncludeHidden 为假时不含缺省隐藏的
    static QVector<ToolInfo> byPurpose(ToolPurpose p, bool bIncludeHidden = false);
    // 搜索：匹配中文名 / 类型名 / 别名 / **目的名**。「量圆直径」这种问法，"直径"命中找圆的别名、
    // "量"什么都不命中但不妨碍。**隐藏工具也搜得到**——这是选工具对话框与工具箱树的一处有意区别：
    // 树是浏览，隐藏是为了不让人误拖；搜索要打字，打出「模板」两个字的人就是要它
    static QVector<ToolInfo> search(const QString& strQuery);
    // 20261103 ZJH 新建节点时覆盖规格缺省的那几个键（FlowCanvasModel::addNode 先按规格填缺省、再用它覆盖）。
    // 为什么不直接改规格缺省：规格缺省也是引擎对**缺键**的理解，老方案（含仓库自带的演示方案）里没存这个键的节点会跟着变、
    // 还会因为建模指纹变了而悄悄重训。所以「推荐给新节点的值」与「缺键按什么理解」分成两处：前者在这里，后者留在规格里。
    // 现有一条：轮廓匹配 modelSource = auto（用户 11-03「轮廓匹配杂点太多」）。没有覆盖的类型交回空集
    static abi::ParamSet newNodeParams(const QString& strType);
};

}
