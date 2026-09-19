// 20260919 ZJH 建模主线与"默认框跟着图走"的纯逻辑（用户 09-19「制作模板的过程有点反人类了」）。
// 这一组用例照的设计选择：
//   ① 默认框按**图幅**现算，而且只在用户**从没画过**时才给——画过的一律不动。
//      「只在没画过时才给」这一条是本组最要紧的：错了的表现是用户换一张图幅不同的工作图，
//      辛辛苦苦画好的模型框被悄悄冲掉，而且没有任何提示；
//   ② 「全图找」是一个**已经定了**的决定，不是"还没做"——判成 Todo 会让主线永远挂着一条红的，
//      逼用户去缩一个他根本不需要缩的范围；
//   ③ 「完成建模」的判据是**参考图文件真的在盘上**，不是路径字符串非空（换台机器 assets 没拷过来
//      是现场真实发生过的，09-18 的 checkReferenceImage 就是为此加的）。
#include <doctest/doctest.h>

#include "ModelSetup.h"

#include <QVariantMap>

using namespace quartz::ui;
using namespace quartz::abi;

namespace {

// 20260919 ZJH 规格缺省逐字照搬 ShapeMatchParams.cpp：(0,0)-(100,100)。
// 这个"左上角 100×100"正是用户说的反人类之一——2000 万像素图上它是个看不见的点
QVariantMap specRoi() {
    return QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0},
                       {QStringLiteral("r2"), 100.0}, {QStringLiteral("c2"), 100.0}};
}

ParamSpec roiSpec(const QString& strKey) {
    ParamSpec s;
    s.strKey = strKey;
    s.strLabel = strKey;
    s.type = ParamType::Roi;
    s.varDefault = specRoi();
    return s;
}

ParamSpec textSpec(const QString& strKey, const QString& strDefault = QString()) {
    ParamSpec s;
    s.strKey = strKey;
    s.strLabel = strKey;
    s.type = ParamType::Text;
    s.varDefault = strDefault;
    return s;
}

// 形状匹配那一套规格：参考图 + 模型区 + 搜索区 + 搜索范围
QVector<ParamSpec> shapeSpecs() {
    return {textSpec(keyRefImage()), roiSpec(keyModelRoi()), roiSpec(keySearchRoi()),
            textSpec(keySearchMode(), QStringLiteral("full"))};
}
// 灰度匹配那一套：有参考图与模型区，**没有**搜索区
QVector<ParamSpec> nccSpecs() {
    return {textSpec(keyRefImage()), roiSpec(keyModelRoi())};
}

// 一份"什么都做好了"的事实，各用例再按需要改坏其中一条
ModelFacts goodFacts() {
    ModelFacts f;
    f.vecSpecs = shapeSpecs();
    f.bHasWorkImage = true;
    f.roiModel = QVariantMap{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 200.0},
                             {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 500.0}};
    f.strSearchMode = QStringLiteral("full");
    f.strRefImage = QStringLiteral("assets/工位1/形状匹配.ref.png");
    f.bRefImageExists = true;
    return f;
}

const ModelStep* stepOf(const QVector<ModelStep>& v, const char* szKey) {
    for (const ModelStep& st : v) {
        if (st.strKey == QLatin1String(szKey)) return &st;
    }
    return nullptr;
}

}   // namespace

TEST_CASE("ModelSetup 09-19: 默认框按图幅现算，居中且落在图内") {
    // 20260919 ZJH 2000 万像素那一档（5120×4096）：居中三分之一的框该是 1706×1365 左右，
    // 而不是规格里那个左上角 100×100。差着两个数量级，这正是用户抱怨的东西
    const QVariantMap roi = centeredRoi(5120, 4096, 1.0 / 3.0);
    REQUIRE_FALSE(roi.isEmpty());
    const double dR1 = roi.value(QStringLiteral("r1")).toDouble();
    const double dC1 = roi.value(QStringLiteral("c1")).toDouble();
    const double dR2 = roi.value(QStringLiteral("r2")).toDouble();
    const double dC2 = roi.value(QStringLiteral("c2")).toDouble();
    CHECK(dC2 - dC1 == doctest::Approx(5120.0 / 3.0).epsilon(0.01));
    CHECK(dR2 - dR1 == doctest::Approx(4096.0 / 3.0).epsilon(0.01));
    // 居中：左右留白相等
    CHECK(dC1 == doctest::Approx(5119.0 - dC2).epsilon(0.01));
    CHECK(dR1 == doctest::Approx(4095.0 - dR2).epsilon(0.01));
    // 20260919 ZJH 落在图内且右下角取 W−1 / H−1：Roi 四个数是**闭区间像素下标**，
    // 写成 W 会越界一个像素（下游 CropRectangle1 会抛）
    CHECK(dR1 >= 0.0);
    CHECK(dC1 >= 0.0);
    CHECK(dR2 <= 4095.0);
    CHECK(dC2 <= 5119.0);

    const QVariantMap full = fullRoi(5120, 4096);
    CHECK(full.value(QStringLiteral("r1")).toDouble() == doctest::Approx(0.0));
    CHECK(full.value(QStringLiteral("c1")).toDouble() == doctest::Approx(0.0));
    CHECK(full.value(QStringLiteral("r2")).toDouble() == doctest::Approx(4095.0));
    CHECK(full.value(QStringLiteral("c2")).toDouble() == doctest::Approx(5119.0));

    // 比例被钳进 (0, 1]：0 会得到零面积的框（画不出来也训不了），大于 1 该用 fullRoi
    const QVariantMap tiny = centeredRoi(1000, 1000, 0.0);
    CHECK(tiny.value(QStringLiteral("c2")).toDouble() > tiny.value(QStringLiteral("c1")).toDouble());
    const QVariantMap huge = centeredRoi(1000, 1000, 5.0);
    CHECK(huge.value(QStringLiteral("c1")).toDouble() >= 0.0);
    CHECK(huge.value(QStringLiteral("c2")).toDouble() <= 999.0);

    // 还没有工作图（图幅 0）：返回空，调用方据此保持原值——不返回一个"凑合的框"
    CHECK(centeredRoi(0, 0, 0.5).isEmpty());
    CHECK(fullRoi(0, 0).isEmpty());
}

TEST_CASE("ModelSetup 09-19: 只有从没画过才替用户塞默认框；画过的一律不动") {
    // 20260919 ZJH 本组最要紧的一条。错了的表现：用户换一张图幅不同的工作图，
    // 画好的模型框被悄悄冲掉，而且没有任何提示——这种"替用户改画面上的东西"的错最难发现
    CHECK(roiIsUntouched(specRoi(), specRoi()));                 // 逐位等于缺省 = 没画过
    QVariantMap drawn = specRoi();
    drawn[QStringLiteral("c2")] = 101.0;                         // 只差一个角
    CHECK_FALSE(roiIsUntouched(drawn, specRoi()));               // 也算画过
    CHECK(roiIsUntouched(QVariantMap(), specRoi()));             // 值空 = 从没写过

    // JSON 往返之后 double 不保证逐位相同，1e-9 的出入仍该算"没画过"
    QVariantMap jitter = specRoi();
    jitter[QStringLiteral("r2")] = 100.0 + 1e-9;
    CHECK(roiIsUntouched(jitter, specRoi()));

    // 20260919 ZJH 缺省不是一个 map（算子没声明这个键、或方案被手改坏了）：当作"动过"。
    // 宁可不塞默认值，也不要冲掉一个可能是人家画的框
    CHECK_FALSE(roiIsUntouched(specRoi(), QVariantMap()));
}

TEST_CASE("ModelSetup 09-19: 五步主线——每一步都答得出「接下来该点哪儿」") {
    // 一个全新的形状匹配节点：什么都没做
    ModelFacts fresh;
    fresh.vecSpecs = shapeSpecs();
    fresh.roiModel = specRoi();
    fresh.roiSearch = specRoi();
    fresh.strSearchMode = QStringLiteral("full");
    const QVector<ModelStep> vFresh = modelSteps(fresh);
    REQUIRE(vFresh.size() == 5);
    CHECK(stepOf(vFresh, "image")->state == ModelStepState::Todo);
    CHECK(stepOf(vFresh, "model")->state == ModelStepState::Todo);
    CHECK(stepOf(vFresh, "commit")->state == ModelStepState::Todo);
    // 每一步都必须带一句人话，不能是空的——步骤栏的价值全在这句话上
    for (const ModelStep& st : vFresh) {
        CHECK_FALSE(st.strLabel.isEmpty());
        CHECK_FALSE(st.strWhy.isEmpty());
    }
    CHECK_FALSE(canCommitModel(vFresh));

    // 20260919 ZJH 「全图找」是**已经定了**的决定，不是没做。判成 Todo 会让主线永远挂着一条红的，
    // 逼用户去缩一个他根本不需要缩的范围
    CHECK(stepOf(vFresh, "search")->state == ModelStepState::Done);

    // 都做好了：能收尾
    const QVector<ModelStep> vGood = modelSteps(goodFacts());
    CHECK(canCommitModel(vGood));
    CHECK(stepOf(vGood, "commit")->state == ModelStepState::Done);
    CHECK(stepOf(vGood, "model")->state == ModelStepState::Done);
    // 模型区做完之后那句话要报出**框多大**，用户据此判断自己是不是框歪了
    CHECK(stepOf(vGood, "model")->strWhy.contains(QStringLiteral("300")));   // 宽 = 500 − 200
    CHECK(stepOf(vGood, "model")->strWhy.contains(QStringLiteral("200")));   // 高 = 300 − 100

    // 掩模那一步永远是可选，做没做都不挡收尾
    CHECK(stepOf(vGood, "mask")->state == ModelStepState::Optional);
    ModelFacts masked = goodFacts();
    masked.bHasMask = true;
    CHECK(stepOf(modelSteps(masked), "mask")->strWhy.contains(QStringLiteral("掩模")));
    CHECK(canCommitModel(modelSteps(masked)));
}

TEST_CASE("ModelSetup 09-19: 选了「只在框里找」却没画框，主线要拦住") {
    ModelFacts f = goodFacts();
    f.strSearchMode = QStringLiteral("roi");
    f.roiSearch = specRoi();          // 还停在缺省
    const QVector<ModelStep> v = modelSteps(f);
    CHECK(stepOf(v, "search")->state == ModelStepState::Todo);
    CHECK_FALSE(canCommitModel(v));

    // 画了就过
    f.roiSearch = QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0},
                              {QStringLiteral("r2"), 999.0}, {QStringLiteral("c2"), 999.0}};
    CHECK(stepOf(modelSteps(f), "search")->state == ModelStepState::Done);
    CHECK(canCommitModel(modelSteps(f)));
}

TEST_CASE("ModelSetup 09-19: 没有搜索区的算子，那一步标「不适用」而不是消失") {
    // 20260919 ZJH 灰度匹配 / 形变匹配整幅图找。不适用要**显式摆出来并说明**——
    // 直接不显示的话，用户会以为这一步漏了，或者以为软件坏了
    ModelFacts f = goodFacts();
    f.vecSpecs = nccSpecs();
    const QVector<ModelStep> v = modelSteps(f);
    REQUIRE(v.size() == 5);                                        // 五步一步不少
    CHECK(stepOf(v, "search")->state == ModelStepState::NotApply);
    CHECK(stepOf(v, "search")->strWhy.contains(QStringLiteral("整幅")));
    CHECK(canCommitModel(v));                                      // 不适用不挡收尾

    CHECK(needsModeling(nccSpecs()));
    // 没有 refImage 的算子（斑点、卡尺…）根本不需要建模页
    CHECK_FALSE(needsModeling({roiSpec(QStringLiteral("roi"))}));
}

TEST_CASE("ModelSetup 09-19: 参考图路径填着但文件不在，算没建成并点名那个路径") {
    // 20260919 ZJH 换了台机器、assets 没拷过来——现场真实发生过。只判字符串非空会给出一个假的「已完成」，
    // 用户会对着一个根本跑不起来的节点查半天参数
    ModelFacts f = goodFacts();
    f.bRefImageExists = false;
    const QVector<ModelStep> v = modelSteps(f);
    CHECK(stepOf(v, "commit")->state == ModelStepState::Todo);
    CHECK(stepOf(v, "commit")->strWhy.contains(f.strRefImage));    // 点名是哪个文件不在
    CHECK(canCommitModel(v));                                      // 前四步都好，收尾按钮仍该亮着（让人能重建一次）
}
