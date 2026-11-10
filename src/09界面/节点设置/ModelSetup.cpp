// 20260919 ZJH 「建模」页的纯逻辑层：见 ModelSetup.h 头注。
// 注意：本文件里 modelSteps 产出的 strLabel / strWhy **直接显示在界面上**（ModelPage 用 PlainText 摆），
// 所以文案里不许带 markdown 的 ** 之类记号——写注释的习惯漏进来会原样显示成星号（09-19 驱动程序照出过一次）
#include "ModelSetup.h"
#include "ModelBox.h"   // 20261109 ZJH R1：模型框两种存法（已框的宽高按框自己的方向量）

#include <QtGlobal>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260919 ZJH 四个角的键名。Roi 值在全项目都是这四个键的 map（ViewGeometry 与各算子的 fromSet 逐字一致）
const QLatin1String kR1("r1"), kC1("c1"), kR2("r2"), kC2("c2");
// 20260919 ZJH 比两个坐标是否"同一个值"的容差。JSON 往返后 double 不保证逐位相同，
// 用 qFuzzyCompare 对 0 又不成立（它是相对比较），所以直接给一个绝对容差——坐标是像素，1e-6 远小于一个像素
constexpr double kEps = 1e-6;
bool sameCoord(double a, double b) { return std::fabs(a - b) < kEps; }  // 20261031 ZJH 两个坐标差在容差内就算同一个值
}   // namespace

QString keyRefImage()   { return QStringLiteral("refImage"); }          // 20261031 ZJH 参考图路径的键名
QString keyModelRoi()   { return QStringLiteral("modelRoi"); }          // 20261031 ZJH 模型区的键名
QString keySearchRoi()  { return QStringLiteral("searchRoi"); }         // 20261031 ZJH 搜索区的键名
QString keySearchMode() { return QStringLiteral("searchMode"); }        // 20261031 ZJH 搜索方式的键名

// 20261031 ZJH 规格表里有没有这个键
bool hasSpec(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return true;    // 20261031 ZJH 找到就是有
    }
    return false;  // 20261031 ZJH 整张表都没有
}

// 20261031 ZJH 取某个键的规格缺省值
QVariant specDefault(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return s.varDefault;  // 20261031 ZJH 找到就返回它的缺省值
    }
    return QVariant();  // 20261031 ZJH 键不在规格里，返回空值
}

// 20261031 ZJH 需不需要建模：规格里有参考图这个键就要
bool needsModeling(const QVector<abi::ParamSpec>& vecSpecs) {
    return hasSpec(vecSpecs, keyRefImage());  // 20261031 ZJH 按参考图键在不在规格里判
}

// 20261031 ZJH 图正中按比例取一个框，作为模型区的默认值
QVariantMap centeredRoi(int nWidth, int nHeight, double dFrac) {
    // 20260919 ZJH 图幅非正 = 还没有工作图：返回空 map，调用方据此保持原值不动。
    // 不返回一个"凑合的框"——那会在真图来了之后变成一个莫名其妙的框，比没有更难查
    if (nWidth <= 0 || nHeight <= 0) return QVariantMap();
    // 比例钳到 (0, 1]：0 会得到一个零面积的框（画不出来也训不了），大于 1 就该用 fullRoi
    const double dF = qBound(0.01, dFrac, 1.0);
    const double dW = static_cast<double>(nWidth), dH = static_cast<double>(nHeight);  // 20261031 ZJH 图幅转成浮点，后面都按浮点算
    const double dHalfW = 0.5 * dW * dF, dHalfH = 0.5 * dH * dF;                       // 20261031 ZJH 框的半宽、半高
    const double dCx = 0.5 * (dW - 1.0), dCy = 0.5 * (dH - 1.0);                       // 20261031 ZJH 图的中心（像素下标口径）
    // 20260919 ZJH 右下角取 W−1 / H−1 而不是 W / H：Roi 的四个数是**闭区间的像素下标**
    // （ViewGeometry 与各算子的 CropRectangle1 都按这个口径），写成 W 会越界一个像素
    return QVariantMap{{kR1, qBound(0.0, dCy - dHalfH, dH - 1.0)},
                       {kC1, qBound(0.0, dCx - dHalfW, dW - 1.0)},
                       {kR2, qBound(0.0, dCy + dHalfH, dH - 1.0)},
                       {kC2, qBound(0.0, dCx + dHalfW, dW - 1.0)}};
}

// 20261031 ZJH 整幅图的框，作为搜索区的默认值
QVariantMap fullRoi(int nWidth, int nHeight) {
    if (nWidth <= 0 || nHeight <= 0) return QVariantMap();  // 20261031 ZJH 还没有工作图就返回空，调用方保持原值
    // 20261031 ZJH 左上角是原点，右下角是最后一行最后一列
    return QVariantMap{{kR1, 0.0}, {kC1, 0.0},
                       {kR2, static_cast<double>(nHeight - 1)}, {kC2, static_cast<double>(nWidth - 1)}};
}

// 20261031 ZJH 这个框是否还停在规格缺省上，也就是用户从没画过
bool roiIsUntouched(const QVariantMap& roi, const QVariantMap& roiSpecDefault) {
    // 20260919 ZJH 缺省不是一个 map（算子没声明这个键、或方案手改坏了）：当作"动过"处理。
    // 宁可不替用户塞新默认值，也不要把一个可能是人家画的框冲掉——替用户改画面上的东西，错了最难发现
    if (roiSpecDefault.isEmpty()) return false;
    if (roi.isEmpty()) return true;   // 值空 = 从没写过，算没画过
    for (const QLatin1String& k : {kR1, kC1, kR2, kC2}) {  // 20261031 ZJH 四个角逐个比
        const QString strK = QString(k);                   // 20261031 ZJH 键名转成字符串，下面查表用
        if (!roi.contains(strK) || !roiSpecDefault.contains(strK)) return false;  // 20261031 ZJH 任一边缺这个角就当画过
        if (!sameCoord(roi.value(strK).toDouble(), roiSpecDefault.value(strK).toDouble())) return false;  // 20261031 ZJH 有一个角对不上就是画过
    }
    return true;  // 20261031 ZJH 四个角都等于缺省：没画过
}

// 20261031 ZJH 按收齐的事实算出建模主线的五步，顺序固定，每步带一句原因
QVector<ModelStep> modelSteps(const ModelFacts& facts) {
    QVector<ModelStep> v;  // 20261031 ZJH 五步的结果列表

    // ---- ① 取图 ----
    // 20260919 ZJH 排第一不是因为它最难，而是因为后面每一步都要它：没有工作图就画不了框、
    // 也存不出参考图。现状里这一步是"用户自己得想到去点抓当前帧"，主线把它摆出来
    {
        ModelStep st;  // 20261031 ZJH 第一步：取工作图
        st.strKey = QStringLiteral("image");  // 20261031 ZJH 键名「image」
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "① 取一张工作图");  // 20261031 ZJH 显示文字
        st.state = facts.bHasWorkImage ? ModelStepState::Done : ModelStepState::Todo;     // 20261031 ZJH 有工作图就算完成
        // 20261031 ZJH 原因：有图说已有，没图说去哪儿取
        st.strWhy = facts.bHasWorkImage ? QCoreApplication::translate("quartz::ui::ModelSetup", "已有工作图")
                                        : QCoreApplication::translate("quartz::ui::ModelSetup", "点顶栏「抓当前帧」或「换图…」");
        v.push_back(st);  // 20261031 ZJH 收进主线
    }

    // ---- ② 框模型区 ----
    {
        ModelStep st;  // 20261031 ZJH 第二步：框模型区
        st.strKey = QStringLiteral("model");  // 20261031 ZJH 键名「model」
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "② 框出模型区");  // 20261031 ZJH 显示文字
        const QVariantMap defModel = specDefault(facts.vecSpecs, keyModelRoi()).toMap();  // 20261031 ZJH 模型区的规格缺省值
        const bool bUntouched = roiIsUntouched(facts.roiModel, defModel);                 // 20261031 ZJH 还停在缺省上就是没框过
        st.state = bUntouched ? ModelStepState::Todo : ModelStepState::Done;              // 20261031 ZJH 没框过是待做，框过算完成
        // 20261031 ZJH 原因：没框过说怎么框，框过写框的宽高
        st.strWhy = bUntouched
            ? QCoreApplication::translate("quartz::ui::ModelSetup", "在图上把要找的那个特征框起来。只框特征本身，别把背景圈进去")
            : QCoreApplication::translate("quartz::ui::ModelSetup", "已框 %1×%2 px")
                  // 20261109 ZJH R1：框的宽高按框自己的方向量（转过的 rect2 框没有 r1..c2 键，原来会写成 0×0；老四键原样相减，逐字同改前）
                  .arg(qRound(abi::modelBoxOf(facts.roiModel).dC2 - abi::modelBoxOf(facts.roiModel).dC1))
                  .arg(qRound(abi::modelBoxOf(facts.roiModel).dR2 - abi::modelBoxOf(facts.roiModel).dR1));
        v.push_back(st);  // 20261031 ZJH 收进主线
    }

    // ---- ③ 框搜索范围 ----
    {
        ModelStep st;  // 20261031 ZJH 第三步：定搜索范围
        st.strKey = QStringLiteral("search");  // 20261031 ZJH 键名「search」
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "③ 定搜索范围");  // 20261031 ZJH 显示文字
        if (!hasSpec(facts.vecSpecs, keySearchRoi())) {  // 20261031 ZJH 规格里没有搜索区：这个算子整幅找
            // 20260919 ZJH 灰度匹配 / 形变匹配没有这个键，它们永远整幅找。
            // 不适用要**显式摆出来并说明**，直接不显示的话用户会以为这一步漏了
            st.state = ModelStepState::NotApply;
            // 20261031 ZJH 说明没有这一步
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "本算子整幅图找，没有这一步");
        } else if (facts.strSearchMode == QLatin1String("full")) {  // 20261031 ZJH 选了整幅找：这也是定好了的决定
            // 20260919 ZJH 全图找也是一个**已经定了**的决定，不是"还没做"。
            // 把它判成 Todo 会让主线上永远挂着一条红的，用户被逼着去缩一个他根本不需要缩的范围
            st.state = ModelStepState::Done;
            // 20261031 ZJH 说明整幅找，并提示可以缩小提速
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "整幅图找。件的位置固定时改成「只在框里找」能快不少");
        } else {  // 20261031 ZJH 选了只在框里找
            const QVariantMap defSearch = specDefault(facts.vecSpecs, keySearchRoi()).toMap();  // 20261031 ZJH 搜索区的规格缺省值
            const bool bUntouched = roiIsUntouched(facts.roiSearch, defSearch);                 // 20261031 ZJH 还停在缺省上就是没画过
            st.state = bUntouched ? ModelStepState::Todo : ModelStepState::Done;                // 20261031 ZJH 没画过是待做，画过算完成
            // 20261031 ZJH 原因：没画过提示先画框，画过只写「只在框里找」
            st.strWhy = bUntouched ? QCoreApplication::translate("quartz::ui::ModelSetup", "已选「只在框里找」，但框还没画——先把范围框出来")
                                   : QCoreApplication::translate("quartz::ui::ModelSetup", "只在框里找");
        }
        v.push_back(st);  // 20261031 ZJH 收进主线
    }

    // ---- ④ 掩模 / 负区域（可选）----
    {
        // 20260919 ZJH 09-17 为了"像基恩士一样干净"把掩模与负区域整组挪进了专家档，结果是
        // 模板制作的一个核心动作被藏进了"勾选显示专家参数"后面。主线把它摆回来，但标成**可选**：
        // 大多数件不需要，需要的人一眼找得到
        ModelStep st;
        st.strKey = QStringLiteral("mask");  // 20261031 ZJH 第四步：掩模与负区域
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "④ 挡掉不要的地方（可选）");  // 20261031 ZJH 显示文字
        st.state = ModelStepState::Optional;  // 20261031 ZJH 这一步永远是可选
        if (facts.bHasMask && facts.bHasClutter) {  // 20261031 ZJH 两样都设了
            // 20261031 ZJH 写「已设掩模与负区域」
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设掩模与负区域");
        } else if (facts.bHasMask) {                // 20261031 ZJH 只设了掩模
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设掩模");  // 20261031 ZJH 写「已设掩模」
        } else if (facts.bHasClutter) {  // 20261031 ZJH 只设了负区域
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设负区域");  // 20261031 ZJH 写「已设负区域」
        } else {  // 20261031 ZJH 都没设
            // 20261031 ZJH 提示什么时候该用掩模
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "模型区里有会变的地方（喷码、反光）就用掩模挡掉");
        }
        v.push_back(st);  // 20261031 ZJH 收进主线
    }

    // ---- ⑤ 完成建模 ----
    {
        // 20260919 ZJH 这一步问的是"建模到底成没成"，判据是**参考图这个文件真的在盘上**：
        // refImage 只是一个路径字符串，路径填着而文件不在（换了台机器、assets 没拷过来）是现场真实发生过的
        // （09-18 的 checkReferenceImage 就是为此加的）。只判字符串非空会给出一个假的"已完成"
        // 20260919 ZJH 用户 09-19「训练模型还是很麻烦」：**画完模型框其实模型就已经建好了**
        // （NodeSetupController::onRoiEdited 的「画区域即训练」会存参考图，算子见 modelRoi 变了自行重训）。
        // 所以这一步在正常路径上是**自动变绿的**，不是一步要用户去做的事——措辞必须说清楚这一点，
        // 否则用户框完还在找"训练按钮在哪"，那正是他说麻烦的由来
        ModelStep st;
        st.strKey = QStringLiteral("commit");  // 20261031 ZJH 第五步：模型，键名「commit」
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "⑤ 模型");  // 20261031 ZJH 显示文字
        if (facts.strRefImage.isEmpty()) {     // 20261031 ZJH 参考图路径为空：还没建过模
            st.state = ModelStepState::Todo;   // 20261031 ZJH 待做
            // 20261031 ZJH 说明框完按确定就建好了
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "框完模型区按「确定」，模型就建好了——不用再找训练按钮");
        } else if (!facts.bRefImageExists) {   // 20261031 ZJH 路径填着但文件不在盘上
            st.state = ModelStepState::Todo;   // 20261031 ZJH 待做
            // 20261031 ZJH 说明参考图不在了，重新框一次即可
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "参考图不在了：%1。重新框一次模型区即可").arg(facts.strRefImage);
        } else {  // 20261031 ZJH 参考图在盘上
            st.state = ModelStepState::Done;   // 20261031 ZJH 已完成
            // 20261031 ZJH 写明参考图路径
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已建好，参考图 %1").arg(facts.strRefImage);
        }
        v.push_back(st);                       // 20261031 ZJH 收进主线
    }

    return v;  // 20261031 ZJH 返回五步主线
}

// 20261031 ZJH 「完成建模」能不能按：除收尾那步外，没有一步是待做
bool canCommitModel(const QVector<ModelStep>& vecSteps) {
    for (const ModelStep& st : vecSteps) {  // 20261031 ZJH 逐步看
        // 20260919 ZJH commit 自己不算：这个函数回答的就是"commit 能不能按"，把它算进去会变成"按过才能按"
        if (st.strKey == QLatin1String("commit")) continue;
        if (st.state == ModelStepState::Todo) return false;  // 20261031 ZJH 还有待做的步骤就不能按
    }
    return true;  // 20261031 ZJH 都完成或可选、不适用：可以按
}

}   // namespace quartz::ui
