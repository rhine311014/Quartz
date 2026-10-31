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
QString keySearchRoi();   // "searchRoi"：搜索区（只形状匹配有，另两个是全图找）
QString keySearchMode();  // "searchMode"：full = 全图找，roi = 只在搜索区里找

// 20260919 ZJH 规格里有没有某个键。三处判断（要不要建模、有没有搜索区、有没有掩模）共用
bool hasSpec(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey);
// 取某个键的规格缺省值；键不在规格里返回空 QVariant
QVariant specDefault(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey);

// 20260919 ZJH 这个算子需不需要建模 = 规格里有 refImage
bool needsModeling(const QVector<abi::ParamSpec>& vecSpecs);

// ---- P2：默认框跟着图走 ----
// 20260919 ZJH 现状是规格缺省写死 (0,0)-(100,100)：在 2000 万像素的图上那是左上角一个看不见的点，
// 用户第一次打开建模页看到的是"框在哪？"。这两个函数按**当前工作图的图幅**现算一个能看见的框。
//
// 居中 dFrac 比例的矩形（dFrac=1/3 → 正中约三分之一）。图幅非正时返回空 map（调用方保持原值）
QVariantMap centeredRoi(int nWidth, int nHeight, double dFrac);
// 整幅图。搜索区的默认——"先全图找得到，再谈缩小范围提速"，反过来会让人第一次就搜不到
QVariantMap fullRoi(int nWidth, int nHeight);

// 20260919 ZJH 这个 roi 是不是还停在规格缺省上（= 用户从没画过）。
// 只在"没画过"时才替用户塞新默认值——画过的一律不动，否则换一张图幅不同的工作图会把人家画好的框冲掉。
// 四个角逐个比，容差 1e-6（JSON 往返后 double 不保证逐位相同）
bool roiIsUntouched(const QVariantMap& roi, const QVariantMap& roiSpecDefault);

// ---- 建模主线（对标康耐视的应用步骤栏）----
// 20260919 ZJH 不叫 StepState：`09界面/设置导航/SetupSteps.h` 里已经有一个同名枚举，
// 那是**整个方案**的五步向导（方案→取图→流程→判定→输出），这里是**一个节点**的建模主线，
// 两者作用域不同、状态集也不同（它有 Blocked，我们有 Optional 与 NotApply），不该合并。
// 词汇沿用它的 Todo/Done，读代码的人一眼知道是同一套东西的两个尺度
enum class ModelStepState {
    Todo,       // 还没做，且是往下走的拦路虎
    Done,       // 做过了
    Optional,   // 可选，不做也能完成建模（掩模/负区域）
    NotApply    // 这个算子没有这一步（灰度/形变匹配没有搜索区）
};

// 20261031 ZJH 建模主线里的一步：键、显示文字、状态与一句原因，界面按它摆一行
struct ModelStep {
    QString   strKey;     // "image" / "model" / "search" / "mask" / "commit"
    QString   strLabel;   // 「② 框模型区」
    ModelStepState state = ModelStepState::Todo;  // 20261031 ZJH 这一步的状态，缺省按「待做」算
    QString   strWhy;     // 一句话说明：没做的原因，或做过之后的摘要
};

// 20260919 ZJH 算主线要的全部事实。之所以把它们收成一个入参结构而不是让本层去读 Solution：
// 本层要能在只有 QCoreApplication 的测试进程里跑，而 Solution 会拖进插件宿主与算子注册表
struct ModelFacts {
    QVector<abi::ParamSpec> vecSpecs;         // 这个算子的规格
    bool        bHasWorkImage = false;        // 窗口里此刻有没有一张工作图
    QVariantMap roiModel;                     // modelRoi 的当前值
    QVariantMap roiSearch;                    // searchRoi 的当前值（算子没有这个键时为空）
    QString     strSearchMode;                // searchMode 的当前值
    QString     strRefImage;                  // refImage 的当前值（路径）
    bool        bRefImageExists = false;      // 那个路径的文件在不在（调用方查盘，本层不碰文件系统）
    bool        bHasMask = false;             // 掩模文件在不在
    bool        bHasClutter = false;          // 负区域文件在不在
};

// 20260919 ZJH 五步主线。顺序固定，每一步带一句"为什么还没完成"——
// 康耐视那条步骤栏的价值不在于好看，而在于**任何时刻都答得出"我接下来该点哪儿"**
QVector<ModelStep> modelSteps(const ModelFacts& facts);

// 20260919 ZJH 整条主线能不能收尾（「完成建模」按钮亮不亮）：所有非可选、非不适用的步骤都已完成。
// 注意 commit 那一步自己不算在内——它问的就是"能不能按"，把它算进去会变成"按过才能按"
bool canCommitModel(const QVector<ModelStep>& vecSteps);

}   // namespace quartz::ui
