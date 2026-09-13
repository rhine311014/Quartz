// 20260913 ZJH M6c Task 5：差分比对的模型与训练态。三组用例：
//   ① **方差模型的意义自证**——训练 8 张带扰动的 OK 图后，同分布的新 OK 图零差异，
//      而带已知缺陷的图检得出。只测"检出了缺陷"不够：必须同时证明它**容忍正常波动**，
//      否则一个把所有波动都报出来的实现也能通过。两条缺一不可。
//   ② 训练态机：累加、完成、清空；没训练过报 ConfigError（不是 NG、也不是 Failed）；
//      图幅与模型不符报 ConfigError（**不做自动缩放**——缩放后的结果量纲对、数值全错）。
//   ③ 参数校验与 JSON 往返。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("VariationCompare"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }

// 20260913 ZJH 标准件：256×256，底 60，中间一块 (80,80)-(175,175) 的亮方（灰 180）。
// 叠一层**确定性**扰动模拟「同一个零件每次成像略有不同」：沿列 0→8 的斜面 + 随 nSeed 变的 ±4 偏置。
// **不用 add_noise_white**——它没有种子入参（已核实 HImage.h：`HImage AddNoiseWhite(double Amp) const`），
// 用例会在 CI 上随机红。可复现性优先于"像真噪声"：方差模型要学的是"这里允许有波动"，
// 一个随 nSeed 平移的确定性扰动同样能表达这件事，而且每次跑都一样。
// 幅度刻意压在 0–16：clean(60..180) + wobble(0..16) − 6 全程落在 [54, 190]，
// 中间不会碰到 byte 的 0/255 边界被**截断**（截断会让扰动变成非线性、破坏可复现性）
HImage okPart(int nSeed) {
    HImage img; img.GenImageConst("byte", 256, 256); img = img.ScaleImage(0.0, 60.0);
    HRegion block; block.GenRectangle1(80.0, 80.0, 175.0, 175.0);
    const HImage clean = img.PaintRegion(block, 180.0, "fill");
    // GenImageSurfaceFirstOrder(Type, Alpha, Beta, Gamma, Row, Column, Width, Height)
    // 生成 Alpha*(r−Row) + Beta*(c−Column) + Gamma（八参，已核实 HImage.h:3362）
    HImage wobble;
    wobble.GenImageSurfaceFirstOrder("byte", 0.0, 8.0 / 256.0,
                                     4.0 + 4.0 * std::sin(0.7 * nSeed), 0.0, 0.0, 256, 256);
    // AddImage(Image2, Mult, Add) = (I1 + I2)*Mult + Add（HImage.h:3057）
    return clean.AddImage(wobble, 1.0, -6.0);
}
// 缺陷件：同一个零件，在亮方右下角挖掉一个 20×20 的坑（回到底色 60，落差 120）
HImage defectPart(int nSeed) {
    HRegion hole; hole.GenRectangle1(150.0, 150.0, 169.0, 169.0);
    return okPart(nSeed).PaintRegion(hole, 60.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    const QVariantList lst = t.scalar(QStringLiteral("比对.") + QLatin1String(szField));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}
ParamSet baseParams() {
    ParamSet ps;
    ps.set("modelFile", QString());     // 本组只在内存里训练，不落盘（资产在 Task 6 验）
    ps.set("absThreshold", 20.0);
    ps.set("varThreshold", 2.0);
    ps.set("alignByBase", false);       // 对位单独在 Task 7 验
    ps.set("openRadius", 1.0);
    ps.set("areaMin", 50.0);
    ps.set("areaMax", 1e9);
    return ps;
}
}   // namespace

// ============================================================================
// ① 方差模型的意义自证：容忍波动 + 检出缺陷，两条缺一不可
// ============================================================================
TEST_CASE("差分比对 ①: 训练后容忍正常波动、检出已知缺陷") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "VariationCompare");
    CHECK(pTool->displayName() == "差分比对");
    CHECK(pTool->category() == "检测");
    QString strErr;
    ResultTable tab;

    // 没训练过：ConfigError——不是业务 NG、也不是 Failed。
    // 与像素转物理「没有标定就报错，绝不退化成 1 mm/px」同一条口径：
    // 装作能算会给出量纲对、数值全错的结果，比停线危险得多
    REQUIRE_MESSAGE(pTool->applyParams(baseParams(), &strErr), strErr.toStdString());
    CHECK(runTool(pTool.get(), tab, okPart(0)) == ToolStatus::ConfigError);

    // 逐帧累加训练 8 张
    ParamSet ps = baseParams();
    for (int i = 0; i < 8; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        // 训练期间仍然没有可用模型 ⇒ 仍是 ConfigError
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    // 完成训练 ⇒ prepare，之后才能比对
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(100)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(8.0));

    // **容忍正常波动**：同分布的新 OK 图零差异
    INFO("OK 图检出 " << res(tab, "count") << " 个（必须为 0），总面积 " << res(tab, "areaSum"));
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(res(tab, "areaSum") == doctest::Approx(0.0));   // 无缺陷时总面积是 0 不是 NaN
    CHECK(std::isnan(res(tab, "areaMax")));               // 但"最大的那一个"不存在 ⇒ NaN
    CHECK(tab.scalar("比对.ok")[0].toBool());

    // **检出缺陷**：20×20 = 400 px 的坑必须报出来
    REQUIRE(runTool(pTool.get(), tab, defectPart(101)) == ToolStatus::Ok);
    INFO("缺陷图检出 " << res(tab, "count") << " 个，最大面积 " << res(tab, "areaMax"));
    CHECK(res(tab, "count") >= 1.0);
    CHECK(res(tab, "areaMax") == doctest::Approx(400.0).epsilon(0.25));

    // 四条检查项齐备
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("比对.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "缺陷个数");
    CHECK(items[1].strName == "最大面积");
    CHECK(items[2].strName == "总面积");
    CHECK(items[3].strName == "面积占比");
    // 判定：最大面积上限 100 ⇒ 400 的坑判 NG
    ps.set("areaMaxLimit", 100.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, defectPart(102)) == ToolStatus::Ok);
    CHECK_FALSE(tab.scalar("比对.ok")[0].toBool());
    CHECK_FALSE(checkItemsFromList(tab.scalar("比对.items"))[1].bOk);
}

// ============================================================================
// ② 训练态机与两条 ConfigError
// ============================================================================
TEST_CASE("差分比对 ②: 训练态机（累加/完成/清空）与两条 ConfigError") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 20260913 ZJH **第一次 applyParams 不算一次点击**——这是有意的，与形状匹配同一套：
    // 装载配方时 trainRequest 可能已经是 5，那不该在开机时触发一次训练。
    // 所以先调一次 applyParams 把基线定下来（真实链路里就是节点实例化时那一次），
    // 之后递增才被当成点击。用例 ② 最初漏了这一步，trainCount 少了 1 才发现
    ParamSet ps = baseParams();
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(runTool(pTool.get(), tab, okPart(0)) == ToolStatus::ConfigError);
    CHECK(res(tab, "trainCount") == doctest::Approx(0.0));   // 这一次没有被当成训练
    for (int i = 0; i < 3; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(50)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(3.0));

    SUBCASE("清空后回到未训练态") {
        ps.set("clearRequest", 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(runTool(pTool.get(), tab, okPart(51)) == ToolStatus::ConfigError);
        CHECK(res(tab, "trainCount") == doctest::Approx(0.0));
    }

    SUBCASE("图幅与模型不符报 ConfigError，不做自动缩放") {
        // 20260913 ZJH 差分模型与图幅**死绑**（create_variation_model 就要 W/H）。
        // 换相机或加了裁剪就必须重训——不做自动缩放，缩放后的比对结果量纲对、数值全错，
        // 比直接报错危险得多
        HImage small; small.GenImageConst("byte", 128, 128); small = small.ScaleImage(0.0, 60.0);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
        tab.setImage(QStringLiteral("图像源"), QStringLiteral("image"), small);
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);
        CHECK(ctx.strError.contains(QStringLiteral("图幅")));
    }

    SUBCASE("没训练过一帧就点完成 ⇒ ConfigError，文案说清") {
        std::unique_ptr<ITool> pFresh = registry.create(QStringLiteral("VariationCompare"));
        REQUIRE(pFresh);
        ParamSet psF = baseParams();
        REQUIRE(pFresh->applyParams(psF, &strErr));
        psF.set("finishRequest", 1);
        REQUIRE(pFresh->applyParams(psF, &strErr));
        ResultTable tab2;
        RunContext rc; rc.pTable = &tab2;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
        tab2.setImage(QStringLiteral("图像源"), QStringLiteral("image"), okPart(0));
        CHECK(pFresh->run(ctx) == ToolStatus::ConfigError);
        CHECK(ctx.strError.contains(QStringLiteral("训练")));
    }
}

// ============================================================================
// ③ 参数校验与往返
// ============================================================================
TEST_CASE("差分比对 ③: 参数校验与 JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;

    ParamSet ps = baseParams();
    ps.set("absThreshold", 33.5);
    ps.set("varThreshold", 2.5);
    ps.set("areaSumMax", 999.0);
    ps.set("alignByBase", true);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // 上游缺图判 BadInput——**先于**缺模型的 ConfigError：没有图连"要不要比"都谈不上
    ResultTable empty;
    RunContext rc; rc.pTable = &empty;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK_FALSE(ctx.strError.isEmpty());

    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o == o2);
    CHECK(o.value(QStringLiteral("absThreshold")).toDouble() == doctest::Approx(33.5));
    CHECK(o.value(QStringLiteral("varThreshold")).toDouble() == doctest::Approx(2.5));
    CHECK(o.value(QStringLiteral("areaSumMax")).toDouble() == doctest::Approx(999.0));
    CHECK(o.value(QStringLiteral("alignByBase")).toBool());
}

// ============================================================================
// ④ 资产落盘 / 装载，文件夹训练
// ============================================================================
// 20260913 ZJH M6c Task 6。四条判据：
//   · 训练完落盘，换一个**新实例**装载后能直接比对（不必重训）——这是资产存在的全部意义；
//   · **文件夹训练先清空累加态**：先累加 2 帧再点文件夹训练，trainCount 必须是文件夹里的张数，
//     不是 2 + 张数。不允许两种来源混进同一个模型，否则模型里到底有什么就说不清了；
//   · 元数据里的 trainCount 与实际张数一致（现场判断「这个模型靠不靠谱」的第一手依据）；
//   · **alignByBase 与落盘时不一致要拒绝装载**——训练与比对必须在同一个坐标系里，
//     否则模型与被检图对不上，而表现出来是"零件到处都不一样"，根本想不到是这个开关。
TEST_CASE("差分比对 ④: 资产落盘/装载，文件夹训练先清空累加态") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 20260913 ZJH 一次性文件建在**本会话独占**的临时目录，**不用 .tmp_test/**——
    // 那是全项目共享的，并行会话按「任务结束删整个目录」的老规矩删过一次，连别人的东西一起删了
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_m6c_vc");
    QDir(strDir).removeRecursively();
    REQUIRE(QDir().mkpath(strDir));
    const QString strModel = strDir + QStringLiteral("/vm.vam");
    const QString strImgDir = strDir + QStringLiteral("/ok");
    REQUIRE(QDir().mkpath(strImgDir));
    for (int i = 0; i < 5; ++i)
        okPart(i).WriteImage("png", 0, (strImgDir + QStringLiteral("/ok%1.png").arg(i)).toStdString().c_str());

    // ---- ① 逐帧训练 4 张 → 完成 → 落盘 ----
    ParamSet ps = baseParams();
    ps.set("modelFile", strModel);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 第一次不算点击
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(50)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(4.0));
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strDir + QStringLiteral("/vm.model.json")));

    // ---- ② 新实例装载后直接可用，不必重训 ----
    std::unique_ptr<ITool> pFresh = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pFresh);
    ParamSet psLoad = baseParams();
    psLoad.set("modelFile", strModel);
    REQUIRE_MESSAGE(pFresh->applyParams(psLoad, &strErr), strErr.toStdString());
    ResultTable tab2;
    REQUIRE(runTool(pFresh.get(), tab2, okPart(60)) == ToolStatus::Ok);
    INFO("装载后 OK 图检出 " << tab2.scalar("比对.count")[0].toDouble() << " 个，trainCount "
         << tab2.scalar("比对.trainCount")[0].toDouble());
    CHECK(tab2.scalar("比对.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK(tab2.scalar("比对.trainCount")[0].toDouble() == doctest::Approx(4.0));
    // 装载的模型照样检得出缺陷
    REQUIRE(runTool(pFresh.get(), tab2, defectPart(61)) == ToolStatus::Ok);
    CHECK(tab2.scalar("比对.count")[0].toDouble() >= 1.0);

    // ---- ③ alignByBase 与落盘时不一致 ⇒ 拒绝装载 ----
    std::unique_ptr<ITool> pWrong = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pWrong);
    ParamSet psWrong = baseParams();
    psWrong.set("modelFile", strModel);
    psWrong.set("alignByBase", true);          // 落盘时是 false
    REQUIRE(pWrong->applyParams(psWrong, &strErr));
    ResultTable tab3;
    RunContext rc3; rc3.pTable = &tab3;
    ToolContext ctx3(rc3); ctx3.strNode = QStringLiteral("比对");
    tab3.setImage(QStringLiteral("图像源"), QStringLiteral("image"), okPart(62));
    CHECK(pWrong->run(ctx3) == ToolStatus::ConfigError);
    INFO(ctx3.strError.toStdString());
    CHECK(ctx3.strError.contains(QStringLiteral("摆正")));

    // ---- ④ 文件夹训练**先清空**累加态 ----
    std::unique_ptr<ITool> pMix = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pMix);
    ParamSet psMix = baseParams();
    psMix.set("trainFolder", strImgDir);
    ResultTable tab4;
    REQUIRE(pMix->applyParams(psMix, &strErr));
    for (int i = 0; i < 2; ++i) {
        psMix.set("trainRequest", i + 1);
        REQUIRE(pMix->applyParams(psMix, &strErr));
        REQUIRE(runTool(pMix.get(), tab4, okPart(i)) == ToolStatus::ConfigError);
    }
    CHECK(tab4.scalar("比对.trainCount")[0].toDouble() == doctest::Approx(2.0));
    psMix.set("folderTrainRequest", 1);
    REQUIRE(pMix->applyParams(psMix, &strErr));
    REQUIRE(runTool(pMix.get(), tab4, okPart(70)) == ToolStatus::Ok);
    INFO("混用后 trainCount = " << tab4.scalar("比对.trainCount")[0].toDouble()
         << "（必须是文件夹里的 5，不是 2+5=7）");
    CHECK(tab4.scalar("比对.trainCount")[0].toDouble() == doctest::Approx(5.0));
    CHECK(tab4.scalar("比对.count")[0].toDouble() == doctest::Approx(0.0));

    // 文件夹里没有图 ⇒ ConfigError，文案说清是哪个目录
    std::unique_ptr<ITool> pEmpty = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pEmpty);
    ParamSet psEmpty = baseParams();
    psEmpty.set("trainFolder", strDir);        // 这一层只有子目录与模型文件，没有图
    REQUIRE(pEmpty->applyParams(psEmpty, &strErr));
    psEmpty.set("folderTrainRequest", 1);
    REQUIRE(pEmpty->applyParams(psEmpty, &strErr));
    ResultTable tab5;
    RunContext rc5; rc5.pTable = &tab5;
    ToolContext ctx5(rc5); ctx5.strNode = QStringLiteral("比对");
    tab5.setImage(QStringLiteral("图像源"), QStringLiteral("image"), okPart(0));
    CHECK(pEmpty->run(ctx5) == ToolStatus::ConfigError);
    CHECK(ctx5.strError.contains(QStringLiteral("没有图片")));

    QDir(strDir).removeRecursively();
}

// ============================================================================
// ⑤ 对位
// ============================================================================
// 20260913 ZJH M6c Task 7。差分比对是**逐像素**比，来料偏一点就满屏差异——
// 这是本节点最容易配错的地方，而且配错的表现（整幅偏移导致的假差异）看上去很像
// 「零件真的不一样」。判据：同一个零件挪 5 px，接基准零差异、不接基准大片误报。
//
// 顺带钉住摆正的一个副作用：摆正必然在图边空出一条带（原来没有像素的地方），
// affine_trans_image 把它填成 0，与模型对不上。算子把**有效区**限出来再比，
// 所以接基准那一次的差异必须接近 0，而不是"沿图边一圈"。
TEST_CASE("差分比对 ⑤: 对位——挪 5 px 后接基准零差异、不接基准大片误报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    ParamSet ps = baseParams();
    ps.set("alignByBase", true);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 第一次不算点击
    for (int i = 0; i < 6; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(60)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(0.0));

    // 零件挪 (5, 5)，基准也给 (5, 5)：摆正后与模型对得上 ⇒ 差异接近 0
    HHomMat2D hoShift; hoShift.HomMat2dIdentity();
    hoShift = hoShift.HomMat2dTranslate(5.0, 5.0);   // HALCON 的 (Tx, Ty) = (行, 列)
    const HImage imgMoved = okPart(61).AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
    REQUIRE(runTool(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
    const double dWithBase = res(tab, "areaSum");
    INFO("接基准：差异总面积 " << dWithBase << "（重采样与边界会留一点残差，但应远小于不接基准）");
    CHECK(dWithBase < 300.0);

    // **分辨力自证**：同一张挪过的图不接基准 ⇒ 亮方四条边整圈错位、外加平移露出的边带，大片误报
    REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
    const double dNoBase = res(tab, "areaSum");
    INFO("不接基准：差异总面积 " << dNoBase << "（亮方边长 96、四条边各错 5 px ⇒ 约 1900 以上）");
    CHECK(dNoBase > 1000.0);
    CHECK(dNoBase > dWithBase * 3.0);
}
