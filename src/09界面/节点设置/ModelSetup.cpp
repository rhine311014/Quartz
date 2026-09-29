// 20260919 ZJH 「建模」页的纯逻辑层：见 ModelSetup.h 头注。
// 注意：本文件里 modelSteps 产出的 strLabel / strWhy **直接显示在界面上**（ModelPage 用 PlainText 摆），
// 所以文案里不许带 markdown 的 ** 之类记号——写注释的习惯漏进来会原样显示成星号（09-19 驱动程序照出过一次）
#include "ModelSetup.h"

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
bool sameCoord(double a, double b) { return std::fabs(a - b) < kEps; }
}   // namespace

QString keyRefImage()   { return QStringLiteral("refImage"); }
QString keyModelRoi()   { return QStringLiteral("modelRoi"); }
QString keySearchRoi()  { return QStringLiteral("searchRoi"); }
QString keySearchMode() { return QStringLiteral("searchMode"); }

bool hasSpec(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey == strKey) return true;
    }
    return false;
}

QVariant specDefault(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey == strKey) return s.varDefault;
    }
    return QVariant();
}

bool needsModeling(const QVector<abi::ParamSpec>& vecSpecs) {
    return hasSpec(vecSpecs, keyRefImage());
}

QVariantMap centeredRoi(int nWidth, int nHeight, double dFrac) {
    // 20260919 ZJH 图幅非正 = 还没有工作图：返回空 map，调用方据此保持原值不动。
    // 不返回一个"凑合的框"——那会在真图来了之后变成一个莫名其妙的框，比没有更难查
    if (nWidth <= 0 || nHeight <= 0) return QVariantMap();
    // 比例钳到 (0, 1]：0 会得到一个零面积的框（画不出来也训不了），大于 1 就该用 fullRoi
    const double dF = qBound(0.01, dFrac, 1.0);
    const double dW = static_cast<double>(nWidth), dH = static_cast<double>(nHeight);
    const double dHalfW = 0.5 * dW * dF, dHalfH = 0.5 * dH * dF;
    const double dCx = 0.5 * (dW - 1.0), dCy = 0.5 * (dH - 1.0);
    // 20260919 ZJH 右下角取 W−1 / H−1 而不是 W / H：Roi 的四个数是**闭区间的像素下标**
    // （ViewGeometry 与各算子的 CropRectangle1 都按这个口径），写成 W 会越界一个像素
    return QVariantMap{{kR1, qBound(0.0, dCy - dHalfH, dH - 1.0)},
                       {kC1, qBound(0.0, dCx - dHalfW, dW - 1.0)},
                       {kR2, qBound(0.0, dCy + dHalfH, dH - 1.0)},
                       {kC2, qBound(0.0, dCx + dHalfW, dW - 1.0)}};
}

QVariantMap fullRoi(int nWidth, int nHeight) {
    if (nWidth <= 0 || nHeight <= 0) return QVariantMap();
    return QVariantMap{{kR1, 0.0}, {kC1, 0.0},
                       {kR2, static_cast<double>(nHeight - 1)}, {kC2, static_cast<double>(nWidth - 1)}};
}

bool roiIsUntouched(const QVariantMap& roi, const QVariantMap& roiSpecDefault) {
    // 20260919 ZJH 缺省不是一个 map（算子没声明这个键、或方案手改坏了）：当作"动过"处理。
    // 宁可不替用户塞新默认值，也不要把一个可能是人家画的框冲掉——替用户改画面上的东西，错了最难发现
    if (roiSpecDefault.isEmpty()) return false;
    if (roi.isEmpty()) return true;   // 值空 = 从没写过，算没画过
    for (const QLatin1String& k : {kR1, kC1, kR2, kC2}) {
        const QString strK = QString(k);
        if (!roi.contains(strK) || !roiSpecDefault.contains(strK)) return false;
        if (!sameCoord(roi.value(strK).toDouble(), roiSpecDefault.value(strK).toDouble())) return false;
    }
    return true;
}

QVector<ModelStep> modelSteps(const ModelFacts& facts) {
    QVector<ModelStep> v;

    // ---- ① 取图 ----
    // 20260919 ZJH 排第一不是因为它最难，而是因为后面每一步都要它：没有工作图就画不了框、
    // 也存不出参考图。现状里这一步是"用户自己得想到去点抓当前帧"，主线把它摆出来
    {
        ModelStep st;
        st.strKey = QStringLiteral("image");
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "① 取一张工作图");
        st.state = facts.bHasWorkImage ? ModelStepState::Done : ModelStepState::Todo;
        st.strWhy = facts.bHasWorkImage ? QCoreApplication::translate("quartz::ui::ModelSetup", "已有工作图")
                                        : QCoreApplication::translate("quartz::ui::ModelSetup", "点顶栏「抓当前帧」或「换图…」");
        v.push_back(st);
    }

    // ---- ② 框模型区 ----
    {
        ModelStep st;
        st.strKey = QStringLiteral("model");
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "② 框出模型区");
        const QVariantMap defModel = specDefault(facts.vecSpecs, keyModelRoi()).toMap();
        const bool bUntouched = roiIsUntouched(facts.roiModel, defModel);
        st.state = bUntouched ? ModelStepState::Todo : ModelStepState::Done;
        st.strWhy = bUntouched
            ? QCoreApplication::translate("quartz::ui::ModelSetup", "在图上把要找的那个特征框起来。只框特征本身，别把背景圈进去")
            : QCoreApplication::translate("quartz::ui::ModelSetup", "已框 %1×%2 px")
                  .arg(qRound(facts.roiModel.value(QStringLiteral("c2")).toDouble()
                              - facts.roiModel.value(QStringLiteral("c1")).toDouble()))
                  .arg(qRound(facts.roiModel.value(QStringLiteral("r2")).toDouble()
                              - facts.roiModel.value(QStringLiteral("r1")).toDouble()));
        v.push_back(st);
    }

    // ---- ③ 框搜索范围 ----
    {
        ModelStep st;
        st.strKey = QStringLiteral("search");
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "③ 定搜索范围");
        if (!hasSpec(facts.vecSpecs, keySearchRoi())) {
            // 20260919 ZJH 灰度匹配 / 形变匹配没有这个键，它们永远整幅找。
            // 不适用要**显式摆出来并说明**，直接不显示的话用户会以为这一步漏了
            st.state = ModelStepState::NotApply;
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "本算子整幅图找，没有这一步");
        } else if (facts.strSearchMode == QLatin1String("full")) {
            // 20260919 ZJH 全图找也是一个**已经定了**的决定，不是"还没做"。
            // 把它判成 Todo 会让主线上永远挂着一条红的，用户被逼着去缩一个他根本不需要缩的范围
            st.state = ModelStepState::Done;
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "整幅图找。件的位置固定时改成「只在框里找」能快不少");
        } else {
            const QVariantMap defSearch = specDefault(facts.vecSpecs, keySearchRoi()).toMap();
            const bool bUntouched = roiIsUntouched(facts.roiSearch, defSearch);
            st.state = bUntouched ? ModelStepState::Todo : ModelStepState::Done;
            st.strWhy = bUntouched ? QCoreApplication::translate("quartz::ui::ModelSetup", "已选「只在框里找」，但框还没画——先把范围框出来")
                                   : QCoreApplication::translate("quartz::ui::ModelSetup", "只在框里找");
        }
        v.push_back(st);
    }

    // ---- ④ 掩模 / 负区域（可选）----
    {
        // 20260919 ZJH 09-17 为了"像基恩士一样干净"把掩模与负区域整组挪进了专家档，结果是
        // 模板制作的一个核心动作被藏进了"勾选显示专家参数"后面。主线把它摆回来，但标成**可选**：
        // 大多数件不需要，需要的人一眼找得到
        ModelStep st;
        st.strKey = QStringLiteral("mask");
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "④ 挡掉不要的地方（可选）");
        st.state = ModelStepState::Optional;
        if (facts.bHasMask && facts.bHasClutter) {
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设掩模与负区域");
        } else if (facts.bHasMask) {
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设掩模");
        } else if (facts.bHasClutter) {
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已设负区域");
        } else {
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "模型区里有会变的地方（喷码、反光）就用掩模挡掉");
        }
        v.push_back(st);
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
        st.strKey = QStringLiteral("commit");
        st.strLabel = QCoreApplication::translate("quartz::ui::ModelSetup", "⑤ 模型");
        if (facts.strRefImage.isEmpty()) {
            st.state = ModelStepState::Todo;
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "框完模型区按「确定」，模型就建好了——不用再找训练按钮");
        } else if (!facts.bRefImageExists) {
            st.state = ModelStepState::Todo;
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "参考图不在了：%1。重新框一次模型区即可").arg(facts.strRefImage);
        } else {
            st.state = ModelStepState::Done;
            st.strWhy = QCoreApplication::translate("quartz::ui::ModelSetup", "已建好，参考图 %1").arg(facts.strRefImage);
        }
        v.push_back(st);
    }

    return v;
}

bool canCommitModel(const QVector<ModelStep>& vecSteps) {
    for (const ModelStep& st : vecSteps) {
        // 20260919 ZJH commit 自己不算：这个函数回答的就是"commit 能不能按"，把它算进去会变成"按过才能按"
        if (st.strKey == QLatin1String("commit")) continue;
        if (st.state == ModelStepState::Todo) return false;
    }
    return true;
}

}   // namespace quartz::ui
