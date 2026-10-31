#pragma once
// 20260925 ZJH B7（Ruling B7：只做**只读**对比；把参数推到其它配方文件留给用户定）：两份配方的参数差异。
//
// RecipeDoc.h 设计决定② 自己写了代价：配方存全量参数，「这两份配方到底差在哪」要靠工具算——这个工具一直没有，
// φ8 与 φ12 差在哪、另存为之后改了哪些，只能拿文本比较器去比两份 JSON。
//
// **比的是两份合成好的 Solution，不是 RecipeDoc**（审查意见）：
//   · 老格式整份 .json 与 .recipe.json 都能比（用户现场那份 default.json 就是老格式）；
//   · 「正在跑的」直接传内存里那份，没点「确定」、没存盘的改动也在里面；
//   · 节点类型从 FlowNode 取，才查得到参数的中文名与档位（RecipeDoc 里只有「工位/节点 → 参数」，没有类型）。
// 三道归一化，否则满屏假差异：
//   ① 两边先按规格补齐缺键（ParamSet::validate）——规格后加的键不报「只有一边有」；
//   ② 资产路径（assets/…，含多模板 templates 这种 JSON 串里嵌着的）按**文件内容**比，不按字符串比：
//      另存为会把 assets/工位1/x.png 改写成 assets/<新配方>/工位1/x.png，逐字比每个带模板的节点都会报「改值」；
//      反过来同一个路径、内容被重训过，才是「切回旧配方结果为什么不一样」的真正原因——按内容比两头都照顾到；
//   ③ 数值统一成 JSON 数（5 与 5.0 相同），ROI 这种字典按键排序后比。
// 一侧节点带 recipeUnset（配方没设过这个节点，值是规格缺省补的）→ 整节点一行「未设定」，不逐键比——那些值不是谁设的。
// 纯逻辑（文件内容标识由调用方注入），TestRecipeDiff.cpp 在测试进程里直接跑
#include "Solution.h"
#include "ToolRegistry.h"

#include <QString>
#include <QVariant>
#include <QVector>
#include <functional>

namespace quartz::ui {

// 20260925 ZJH 一行的性质
enum class RecipeDiffKind {
    Same,             // 两边相同（「显示相同项」时才列）
    Changed,          // 值不同（含「节点启用」不同）
    NodeOnlyA,        // 节点只在 A 的流程里
    NodeOnlyB,        // 节点只在 B 的流程里
    NodeTypeDiffers,  // 同名节点换了算子类型：整节点一行，不逐键展开
    NodeUnsetA,       // A 这份配方没设过这个节点（按缺省补的）
    NodeUnsetB        // B 同上
};

// 20261031 ZJH 对比表的一行：一个参数，或整节点一行说明
struct RecipeDiffRow {
    QString        strStation;       // 工位
    QString        strNode;          // 节点
    QString        strKey;           // 参数键；整节点那几种为空
    QString        strLabel;         // 参数中文名（ParamSpec::strLabel）；整节点那几种写一句说明
    int            nTierRank = 0;    // 排序用：-1 整节点 / 0 判定档 / 1 现场档 / 2 专家档 / 3 隐藏档
    QString        strA, strB;       // 两边的显示文本（路径只显示文件名，ROI 写成 键=值）
    RecipeDiffKind kind = RecipeDiffKind::Same;  // 20261031 ZJH 这一行的性质，缺省视为两边相同
    // 20260926 ZJH B7 后半：这一行能不能「写入其它配方」。文件 / 目录 / 区域类、模板组、模板清单不推（推了两份配方共用同一份
    // 模板文件，模板走模板包；区域随尺寸不同）；判定档与从机工位的节点能推但缺省不勾。整节点行（strKey 空）不推
    bool           bPushable = false;
    bool           bPushDefault = false;  // 20261031 ZJH 能推时缺省勾不勾，判定档与从机工位缺省不勾
    QString        strType;          // 节点算子类型：推的时候按它的规格校验
    QVariant       varA;             // A 的原值（推的就是它；strA 只是给人看的）
};

// 20261031 ZJH 一次对比的结果：排好序的行与几项统计
struct RecipeDiffResult {
    QVector<RecipeDiffRow> rows;     // 已排序：整节点 → 判定 → 现场 → 专家 → 隐藏；同档内按工位、流程里的节点顺序、规格里的键顺序
    QString strFlowA, strFlowB;      // 两边的流程身份（flowNameOf）；不同时界面要先说一句，免得以为是参数被改了
    int     nDiff = 0;               // 不同的行数（kind != Same）
    int     nDiffJudge = 0;          // 其中判定档的
};

// 20260925 ZJH 资产文件的**内容标识**：同内容同标识；文件不在返回空串。注入它是为了用例不碰盘
using AssetIdFn = std::function<QString(const QString& strAssetPath)>;

// 20260925 ZJH 缺省实现：按 abi::resolveRecipePath 解析（相对路径挂在方案目录下），读文件算 SHA-1。
// 调用方在一次对比里应当包一层缓存——同一份模板在两边各出现几次，不必读几遍（RecipeDiffDialog 就这么做）
QString assetFileId(const QString& strAssetPath);

// 20260925 ZJH 对比。A、B 的含义由调用方定（界面上 A = 正在跑 / 内存，B = 选中的那份）
RecipeDiffResult diffSolutions(const vision::Solution& a, const vision::Solution& b,
                               const vision::ToolRegistry& registry, const AssetIdFn& fnAssetId);

// 20260926 ZJH D1-A2：这个参数能不能从一个节点**原样搬**到另一个节点（B7 推参数与画布「粘贴参数到已应用节点」共用一条规则）。
// 不能搬的：文件 / 目录（模板、参考图、掩模——两个节点共用同一份文件，训练一个就改了另一个）、区域（随各自位置配）、
// 按钮（不是参数）、多模板清单与跟着模板走的参数组
bool paramPushable(const abi::ParamSpec& spec);

// 20260926 ZJH D1-R1/R2/R3：画布「粘贴参数」到**已应用**节点（直写方案）时，剪贴内容里哪些键能搬。三轮复查定下来的规则：
//   · 文件 / 区域 / 按钮 / 模板类不搬（paramPushable）
//   · **节点引用一律不写**，而且剪贴内容的引用必须与目标此刻的有效引用**相同**，否则整次不粘（lstRefMismatch 非空）——
//     R1 单挡引用会拼出自相矛盾的一组（参考位姿 / PLC 地址 / 判定上下限与引用对不上）；R2 整份克隆写引用，引用是某一代方案名，
//     跨过一次应用再撤销 / 重做就写回悬空的旧名，还与画布的输入图登记互相踩。引用相同时配套键天然对得上，引用本身不必写
//     20260927 ZJH D1-R4：「相同」指**每个**引用槽（不只剪贴里写了的）两边按规格缺省补齐、按格式归一（空白、分配表键顺序）后相等
//   · 其余照搬。targetEffective = 目标节点的有效参数（草稿名空间，与剪贴内容同一口径）
struct ParamTransplant {
    abi::ParamSet params;          // 能直写方案的键（不含任何节点引用）
    QStringList   lstFileLike;     // 挡掉的文件 / 目录 / 区域 / 按钮 / 模板类（给提示用的中文名）
    QStringList   lstRefMismatch;  // 与目标不同的节点引用（中文名：剪贴值 ≠ 目标值）——非空时调用方整次不粘
};
// 20261031 ZJH 算出剪贴内容里哪些键能直写进已应用的目标节点，哪些被挡下
ParamTransplant planParamTransplant(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& clip,
                                    const abi::ParamSet& targetEffective);

}
