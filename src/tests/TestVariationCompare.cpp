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
#include <QUuid>          // 20260928 ZJH HALCON 优化段 7：用例独占的临时目录名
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
    // 20261103 ZJH 先拷出来：INFO 是惰性的，下面 tab2 还要换缺陷图重跑，再有断言失败时会回头读重跑后的表；res() 缺键给 NaN 不越界
    const double dLoadedCount = res(tab2, "count");             // 装载后 OK 图检出个数（这一次运行的值）
    const double dLoadedTrainCount = res(tab2, "trainCount");   // 装载后读回的训练图张数
    INFO("装载后 OK 图检出 " << dLoadedCount << " 个，trainCount " << dLoadedTrainCount);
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

    // 20260928 ZJH HALCON 优化段 9：检测框画在**标准件坐标**里、跟着零件走。零件挪 (40,40)，坑在图上落到 190..209；
    // 摆正后比对，框 (145..172) 仍框住坑（摆正后坑回到 150..169）。若误把框当图坐标用（不摆正的原图上限域），
    // 图上 145..172 整块落在挪过的亮方内部、碰不到坑 ⇒ 0 个缺陷。两处取值都有讲究：
    //   · 挪 40 而不是 5：5 px 太小，两种实现都能框住坑；
    //   · 框收在亮方（标准件 80..175）**内部**：框若跨过亮方边沿，错误实现会在边沿上报假差异，同样「count ≥ 1」，照样分不开
    HHomMat2D hoShift40; hoShift40.HomMat2dIdentity();
    hoShift40 = hoShift40.HomMat2dTranslate(40.0, 40.0);
    const HImage imgDefectMoved = defectPart(62).AffineTransImage(hoShift40, HString("nearest_neighbor"), HString("false"));
    ps.set("inspectMode", QStringLiteral("roi"));
    ps.set("inspectRoi", QVariantMap{{"r1", 145.0}, {"c1", 145.0}, {"r2", 172.0}, {"c2", 172.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, imgDefectMoved, hoShift40) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);
}

// ============================================================================
// ⑥ 20260928 ZJH HALCON 优化段 7（TDD）：比对阶段的 HALCON 异常不作废模型
// run() 的 catch 此前一律 resetModel()；而 m_strLoadedFrom 从不清空 ⇒ **从文件装载的模型抛一次异常就再也不重装**，
// 节点永久报「尚未示教」——7×24 产线上一帧坏图就停摆。触发用 16 位图：相机切到 Mono10/12 的真实情形，
// 会话基准 B5 实测 compare_variation_model 对 uint2 报 #9001。比对只读模型，这时模型并没有「状态不明」；
// 只有本帧动过模型（逐帧训练 / 完成 / 文件夹训练）时出的异常才需要作废（原设计「半个模型比没有模型危险」照旧成立）
// ============================================================================
TEST_CASE("差分比对 ⑥: 比对阶段抛异常不作废模型——坏帧 Failed、下一帧照常比对；训练中抛异常仍作废") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTrainer = loadTool(registry);
    REQUIRE(pTrainer);
    QString strErr;
    // 用例独占的临时目录（不用共享的 .tmp_test），收尾删除
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_halconopt_vc_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    struct DirCleanup { QString strPath; ~DirCleanup() { QDir(strPath).removeRecursively(); } } cleanup{strDir};
    const QString strModel = strDir + QStringLiteral("/vm.vam");
    // 训练 4 张 → 完成 → 落盘（与用例 ④ 同一套）
    ParamSet ps = baseParams();
    ps.set("modelFile", strModel);
    REQUIRE(pTrainer->applyParams(ps, &strErr));
    ResultTable tab;
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTrainer->applyParams(ps, &strErr));
        REQUIRE(runTool(pTrainer.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTrainer->applyParams(ps, &strErr));
    REQUIRE(runTool(pTrainer.get(), tab, okPart(50)) == ToolStatus::Ok);
    REQUIRE(QFile::exists(strModel));
    const HImage imgBad = okPart(51).ConvertImageType("uint2");   // 同图幅、16 位：比对报 #9001

    // ---- ① 文件装载的模型（缺陷现场的形态）----
    std::unique_ptr<ITool> pLoaded = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pLoaded);
    ParamSet psLoad = baseParams();
    psLoad.set("modelFile", strModel);
    REQUIRE(pLoaded->applyParams(psLoad, &strErr));
    ResultTable tabL;
    REQUIRE(runTool(pLoaded.get(), tabL, okPart(60)) == ToolStatus::Ok);    // 首帧：从文件装载后比对
    CHECK(runTool(pLoaded.get(), tabL, imgBad) == ToolStatus::Failed);        // 坏帧本身判 Failed（不是业务 NG）
    // 修复前：这里起每一帧都是 ConfigError「尚未示教」
    REQUIRE(runTool(pLoaded.get(), tabL, okPart(61)) == ToolStatus::Ok);
    CHECK(res(tabL, "count") == doctest::Approx(0.0));
    REQUIRE(runTool(pLoaded.get(), tabL, defectPart(62)) == ToolStatus::Ok);  // 模型完好：缺陷照样检出
    CHECK(res(tabL, "count") >= 1.0);
    // ①′ 装载后**第一帧就是坏帧**：这一帧先按当前阈值重新 prepare（段 8），再在比对阶段抛异常——prepare 已成功，模型不该被作废
    std::unique_ptr<ITool> pLoaded2 = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pLoaded2);
    REQUIRE(pLoaded2->applyParams(psLoad, &strErr));
    ResultTable tabL2;
    CHECK(runTool(pLoaded2.get(), tabL2, imgBad) == ToolStatus::Failed);
    REQUIRE(runTool(pLoaded2.get(), tabL2, okPart(64)) == ToolStatus::Ok);
    CHECK(res(tabL2, "count") == doctest::Approx(0.0));

    // ---- ② 只在内存里的模型（不落盘）：比对阶段的异常同样不作废 ----
    std::unique_ptr<ITool> pMem = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pMem);
    ParamSet psMem = baseParams();   // modelFile 为空
    REQUIRE(pMem->applyParams(psMem, &strErr));
    ResultTable tabM;
    for (int i = 0; i < 4; ++i) {
        psMem.set("trainRequest", i + 1);
        REQUIRE(pMem->applyParams(psMem, &strErr));
        REQUIRE(runTool(pMem.get(), tabM, okPart(i)) == ToolStatus::ConfigError);
    }
    psMem.set("finishRequest", 1);
    REQUIRE(pMem->applyParams(psMem, &strErr));
    REQUIRE(runTool(pMem.get(), tabM, okPart(70)) == ToolStatus::Ok);
    CHECK(runTool(pMem.get(), tabM, imgBad) == ToolStatus::Failed);
    REQUIRE(runTool(pMem.get(), tabM, okPart(71)) == ToolStatus::Ok);
    CHECK(res(tabM, "count") == doctest::Approx(0.0));

    // ---- ③ 边界：训练中（本帧动过模型）抛异常，原设计照旧——作废，回到「尚未示教」----
    std::unique_ptr<ITool> pTrainBad = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pTrainBad);
    ParamSet psTB = baseParams();
    REQUIRE(pTrainBad->applyParams(psTB, &strErr));
    ResultTable tabT;
    psTB.set("trainRequest", 1);
    REQUIRE(pTrainBad->applyParams(psTB, &strErr));
    REQUIRE(runTool(pTrainBad.get(), tabT, okPart(0)) == ToolStatus::ConfigError);   // 累加 1 张
    psTB.set("trainRequest", 2);
    REQUIRE(pTrainBad->applyParams(psTB, &strErr));
    CHECK(runTool(pTrainBad.get(), tabT, imgBad) == ToolStatus::Failed);           // 训练这一帧抛异常
    psTB.set("finishRequest", 1);
    REQUIRE(pTrainBad->applyParams(psTB, &strErr));
    // 已作废：没有可完成的训练 ⇒ ConfigError（原设计：半个模型比没有模型危险）
    CHECK(runTool(pTrainBad.get(), tabT, okPart(1)) == ToolStatus::ConfigError);
}

// ============================================================================
// ⑦ 20260928 ZJH HALCON 优化段 8：改阈值即时生效 + 亮暗分开设阈值（「机器视觉世界」《Halcon 差异模型全解析》）
// 此前 prepare_variation_model 只在「完成训练 / 文件夹训练」那一刻按当时的阈值调一次：属性表里改绝对阈值 / 方差倍数
// **不生效**，从文件装载的模型也只认训练当时烤进 .vam 的阈值——而差异模型的日常就是「误报多调大、漏检多调小」地反复调。
// 会话基准 B6 实测：装载后的模型重新 prepare 立即生效（.vam 保留均值 / 方差图）。
// 亮暗分开：prepare 的两个阈值都可传两值元组，[0] 管过亮、[1] 管过暗（文档已核）；印刷常用「亮宽暗严」或反过来
// ============================================================================
TEST_CASE("差分比对 ⑦: 改阈值不重训即时生效（内存 / 文件装载）；亮暗分开设阈值；新键存取恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_halconopt_vc7_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    struct DirCleanup { QString strPath; ~DirCleanup() { QDir(strPath).removeRecursively(); } } cleanup{strDir};
    const QString strModel = strDir + QStringLiteral("/vm.vam");
    ParamSet ps = baseParams();           // 绝对阈值 20、方差倍数 2
    ps.set("modelFile", strModel);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tab;
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(50)) == ToolStatus::Ok);
    // 亮方（灰约 180）里一块 20×20：亮缺陷刷成 230（高出约 50）、暗缺陷刷成 130（低出约 50）
    auto withPatch = [](int nSeed, double dGray) {
        HRegion patch; patch.GenRectangle1(100.0, 100.0, 119.0, 119.0);
        return okPart(nSeed).PaintRegion(patch, dGray, "fill");
    };
    REQUIRE(runTool(pTool.get(), tab, withPatch(51, 230.0)) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);                      // 阈值 20：亮缺陷检出
    // ① 改绝对阈值到 100、不重训：差 50 的亮缺陷应当不再报（修复前：仍按训练时的 20 报出来）
    ps.set("absThreshold", 100.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, withPatch(52, 230.0)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    // ② 改回 20，打开「亮暗分开」、过暗绝对阈值 100：亮缺陷照报，暗缺陷不报
    ps.set("absThreshold", 20.0);
    ps.set("splitDark", true);
    ps.set("absThresholdDark", 100.0);
    ps.set("varThresholdDark", 2.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, withPatch(53, 230.0)) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);
    REQUIRE(runTool(pTool.get(), tab, withPatch(54, 130.0)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    // ③ 关掉「亮暗分开」：过暗方向回到跟随过亮（20），暗缺陷又报
    ps.set("splitDark", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, withPatch(55, 130.0)) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);
    // ④ 从文件装载的模型用**当前配方**的阈值，不是训练时烤进 .vam 的那一套（训练时是 20）
    std::unique_ptr<ITool> pLoaded = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pLoaded);
    ParamSet psLoad = baseParams();
    psLoad.set("modelFile", strModel);
    psLoad.set("absThreshold", 100.0);
    REQUIRE(pLoaded->applyParams(psLoad, &strErr));
    ResultTable tabL;
    REQUIRE(runTool(pLoaded.get(), tabL, withPatch(56, 230.0)) == ToolStatus::Ok);
    CHECK(res(tabL, "count") == doctest::Approx(0.0));
    // ⑤ 规格缺省 = 老行为（不分开）；三个新键随配方存取恒等
    bool bSawSplit = false;
    for (const ParamSpec& s : pTool->paramSpecs())
        if (s.strKey == QStringLiteral("splitDark")) { bSawSplit = true; CHECK_FALSE(s.varDefault.toBool()); }
    CHECK(bSawSplit);
    ps.set("splitDark", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o1, o2;
    pTool->save(o1);
    CHECK(o1.value(QStringLiteral("splitDark")).toBool());
    CHECK(o1.value(QStringLiteral("absThresholdDark")).toDouble() == doctest::Approx(100.0));
    std::unique_ptr<ITool> pCopy = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pCopy);
    pCopy->load(o1);
    pCopy->save(o2);
    CHECK(o1 == o2);
}

// ============================================================================
// ⑧ 20260928 ZJH HALCON 优化段 9：可选检测区（《为什么你的差异模型总误报》的后处理思路：每件都变的区域不参与比对）。
// 照五件事：框外缺陷不报、框内照报；「面积占比」的分母是框内面积；框整个在图外报配置错误（不许悄悄全判合格）；
// 只限比对不限训练——改框不必重训；叠加层末尾是 Info 色检测框；新键存取恒等
// ============================================================================
TEST_CASE("差分比对 ⑧: 检测区只比框内——框外缺陷不报、占比按框内面积、框在图外报配置错误、改框不必重训") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps = baseParams();          // 内存训练、不摆正：框坐标 = 图坐标
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tab;
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(80)) == ToolStatus::Ok);
    // 整幅：缺陷件（坑在 (150..169, 150..169)）检出
    REQUIRE(runTool(pTool.get(), tab, defectPart(81)) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);
    const double dRatioFull = res(tab, "areaRatio");    // 分母是整幅 256×256
    // 框住左上角、不含坑：不报（不重训——计数器没动，只改了框）
    ps.set("inspectMode", QStringLiteral("roi"));
    ps.set("inspectRoi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 127.0}, {"c2", 127.0}});
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, defectPart(82)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(tab.scalar("比对.ok")[0].toBool());
    // 框住坑（40×40 = 1600 px）：照报；占比 = 缺陷总面积 / 1600
    ps.set("inspectRoi", QVariantMap{{"r1", 140.0}, {"c1", 140.0}, {"r2", 179.0}, {"c2", 179.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, defectPart(83)) == ToolStatus::Ok);
    CHECK(res(tab, "count") >= 1.0);
    CHECK(res(tab, "areaRatio") == doctest::Approx(res(tab, "areaSum") / 1600.0));
    CHECK(res(tab, "areaRatio") > dRatioFull * 10.0);   // 分母从 65536 缩到 1600
    {
        const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("比对.overlay"));
        REQUIRE_FALSE(ov.isEmpty());
        CHECK(ov.back().kind == OverlayKind::Rect);       // 末项是检测框
        CHECK(ov.back().color == OverlayColor::Info);
    }
    // 框整个在图外：配置错误，绝不悄悄出「0 个缺陷、合格」
    ps.set("inspectRoi", QVariantMap{{"r1", 1000.0}, {"c1", 1000.0}, {"r2", 1100.0}, {"c2", 1100.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tabOut;              // 自建上下文：要读 ctx.strError（runTool 不外露）
    tabOut.setImage(QStringLiteral("图像源"), QStringLiteral("image"), defectPart(84));
    RunContext rcOut; rcOut.pTable = &tabOut;
    ToolContext ctxOut(rcOut); ctxOut.strNode = QStringLiteral("比对");
    ctxOut.hoBase = identity();
    CHECK(pTool->run(ctxOut) == ToolStatus::ConfigError);
    CHECK(ctxOut.strError.contains(QStringLiteral("图外")));
    CHECK(overlaysFromList(tabOut.scalar("比对.overlay")).size() == 1);   // 照画出检测框，现场一眼看出框画飞了
    // 规格缺省 = 整幅（老行为）；新键随配方存取恒等
    bool bSawInspect = false;
    for (const ParamSpec& s : pTool->paramSpecs())
        if (s.strKey == QStringLiteral("inspectMode")) { bSawInspect = true; CHECK(s.varDefault.toString() == QStringLiteral("full")); }
    CHECK(bSawInspect);
    QJsonObject o1, o2;
    pTool->save(o1);
    CHECK(o1.value(QStringLiteral("inspectMode")).toString() == QStringLiteral("roi"));
    std::unique_ptr<ITool> pCopy = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pCopy);
    pCopy->load(o1);
    pCopy->save(o2);
    CHECK(o1 == o2);
}

namespace {
// 20261029 ZJH 全仓审核 A5 第 4 / 5 条用例共用：新建一个实例，逐帧训练 4 张（图由 fnImg 按序号给）→ 完成 → 落盘到 strModel。
// 训练用独立实例：被测实例只负责「装载 / 热改参数」，训练过程不混进被测状态
void trainToFile(ToolRegistry& registry, const QString& strModel, HImage (*fnImg)(int)) {
    std::unique_ptr<ITool> pTrainer = registry.create(QStringLiteral("VariationCompare"));   // 20261029 ZJH 训练用实例
    REQUIRE(pTrainer);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps = baseParams();                                                // 20261029 ZJH 不摆正、阈值 20 / 2
    ps.set("modelFile", strModel);                                             // 20261029 ZJH 训完落到这份文件
    REQUIRE_MESSAGE(pTrainer->applyParams(ps, &strErr), strErr.toStdString());   // 20261029 ZJH 第一次不算点击
    ResultTable tab;                                                           // 20261029 ZJH 训练用的结果表
    // 20261029 ZJH 逐帧累加 4 张：每次递增 trainRequest，跑一帧
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);                                         // 20261029 ZJH 点一次「训练」
        REQUIRE(pTrainer->applyParams(ps, &strErr));
        REQUIRE(runTool(pTrainer.get(), tab, fnImg(i)) == ToolStatus::ConfigError);   // 20261029 ZJH 训练中尚无可用模型
    }
    ps.set("finishRequest", 1);                                                // 20261029 ZJH 点「完成训练」
    REQUIRE(pTrainer->applyParams(ps, &strErr));
    REQUIRE(runTool(pTrainer.get(), tab, fnImg(50)) == ToolStatus::Ok);       // 20261029 ZJH prepare 并落盘
    REQUIRE(QFile::exists(strModel));                                          // 20261029 ZJH 资产真的写出来了
}
// 20261029 ZJH 跑一帧并把状态与报文都交回（runTool 不外露 ctx.strError）
ToolStatus runWithError(ITool* pTool, ResultTable& table, const HImage& img, QString* pErr) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);   // 20261029 ZJH 输入图
    RunContext rc; rc.pTable = &table;                                         // 20261029 ZJH 运行上下文
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");                 // 20261029 ZJH 节点名与其它用例一致
    ctx.hoBase = identity();                                                   // 20261029 ZJH 不摆正时基准不起作用，给单位阵
    const ToolStatus st = pTool->run(ctx);                                     // 20261029 ZJH 跑一帧
    *pErr = ctx.strError;                                                      // 20261029 ZJH 报文交回
    return st;                                                                 // 20261029 ZJH 状态交回
}
}   // namespace

// ============================================================================
// ⑨ 20261029 ZJH 全仓审核 A5 第 4 条（先红后绿）：同一实例热改 modelFile（属性表改参 → StationRunner::setParam →
// 原实例 applyParams，不重建实例）。原先装载条件 `!m_bReady && … && m_strLoadedFrom != assetStem()` 的 `!m_bReady`
// 前置让「基名变了才重试」在已有模型时根本到不了——界面显示新路径，节点照旧按上一份模型比，图幅相同时一条错都不报。
// 判据有分辨力：A 用 OK 件训（坑 = 缺陷），B 用带坑的件训（坑 = 正常）；同一张带坑的图，A 判出缺陷、B 判 0 个
// ============================================================================
TEST_CASE("差分比对 A5-4: 同一实例热改 modelFile——下一帧按新模型比；改回再按旧的；改成不存在的文件报配置错、不再拿旧模型") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadTool(registry);                         // 20261029 ZJH 被测实例（顺带装插件）
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams / run 的报文
    // 20261029 ZJH 用例独占的临时目录（不用共享的 .tmp_test），收尾删除
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_a5_vc4_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    struct DirCleanup { QString strPath; ~DirCleanup() { QDir(strPath).removeRecursively(); } } cleanup{strDir};   // 20261029 ZJH 析构即删
    const QString strModelA = strDir + QStringLiteral("/a.vam");               // 20261029 ZJH OK 件训的模型
    const QString strModelB = strDir + QStringLiteral("/b.vam");               // 20261029 ZJH 带坑件训的模型
    trainToFile(registry, strModelA, &okPart);                                 // 20261029 ZJH 训 A
    trainToFile(registry, strModelB, &defectPart);                             // 20261029 ZJH 训 B
    // 20261029 ZJH 被测实例首装 A：带坑的图判出缺陷（前提，修前修后都成立）
    ParamSet ps = baseParams();                                                // 20261029 ZJH 与训练同一套阈值
    ps.set("modelFile", strModelA);                                            // 20261029 ZJH 先指 A
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tab;                                                           // 20261029 ZJH 被测实例的结果表
    REQUIRE(runTool(pTool.get(), tab, defectPart(90)) == ToolStatus::Ok);     // 20261029 ZJH 首帧装 A 后比对
    CHECK(res(tab, "count") >= 1.0);                                           // 20261029 ZJH A 看坑是缺陷
    // 20261029 ZJH 关键判据 1：热改 modelFile → B，下一帧必须按 B 比（坑在 B 里是正常的 ⇒ 0 个）
    ps.set("modelFile", strModelB);                                            // 20261029 ZJH 属性表里换成另一份模型
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, defectPart(91)) == ToolStatus::Ok);     // 20261029 ZJH 下一帧
    INFO("换成 B 后同一类带坑图检出 " << res(tab, "count") << " 个（按 B 比应为 0；仍 ≥1 说明还在拿 A 比）");
    CHECK(res(tab, "count") == doctest::Approx(0.0));                          // 20261029 ZJH 按 B 比
    // 20261029 ZJH 关键判据 2：改回 A，又按 A 比（不是只认「第一次换」）
    ps.set("modelFile", strModelA);                                            // 20261029 ZJH 换回 A
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, defectPart(92)) == ToolStatus::Ok);     // 20261029 ZJH 下一帧
    CHECK(res(tab, "count") >= 1.0);                                           // 20261029 ZJH 按 A 比又判出坑
    // 20261029 ZJH 关键判据 3：改成一份不存在的模型——报配置错并点名，绝不悄悄接着拿 A 比
    ps.set("modelFile", strDir + QStringLiteral("/missing.vam"));              // 20261029 ZJH 不存在的文件
    REQUIRE(pTool->applyParams(ps, &strErr));
    const ToolStatus stMissing = runWithError(pTool.get(), tab, defectPart(93), &strErr);   // 20261029 ZJH 下一帧
    INFO("指向不存在的模型：状态 " << static_cast<int>(stMissing) << "，报文 " << strErr.toStdString());
    CHECK(stMissing == ToolStatus::ConfigError);                               // 20261029 ZJH 配置错，不是业务结果
    CHECK(strErr.contains(QStringLiteral("不存在")));                          // 20261029 ZJH 说清是文件没有
    // 20261029 ZJH 同一个基名再 apply 一次（参数没变）不许把已装好的模型作废重装：换回 A、跑一帧、再原样 apply、再跑
    ps.set("modelFile", strModelA);                                            // 20261029 ZJH 换回 A
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, defectPart(94)) == ToolStatus::Ok);     // 20261029 ZJH 装 A
    REQUIRE(pTool->applyParams(ps, &strErr));                                  // 20261029 ZJH 原样再 apply（基名没变）
    REQUIRE(runTool(pTool.get(), tab, defectPart(95)) == ToolStatus::Ok);     // 20261029 ZJH 照常比对
    CHECK(res(tab, "count") >= 1.0);                                           // 20261029 ZJH 仍是 A
}

// ============================================================================
// ⑩ 20261029 ZJH 全仓审核 A5 第 5 条（先红后绿）：「按基准摆正」在模型就绪后被切换。README：「装载时若 alignByBase 与落盘时
// 不一致直接拒绝——训练与比对必须在同一坐标系」，可这道闸只在 loadAssets 首装时生效；m_bModelAlignByBase 只写不读，
// run() 直接按新开关处理输入图再与旧模型比——满屏假差异或校正两次，而表现像「零件真的不一样」
// ============================================================================
TEST_CASE("差分比对 A5-5: 模型就绪后切换「按基准摆正」——比对前拒绝（ConfigError，与装载同一句）；切回来照常比对") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadTool(registry);                         // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH 报文
    // 20261029 ZJH ① 内存里训的模型（不落盘）：不摆正下训练 4 张 → 完成
    ParamSet ps = baseParams();                                                // 20261029 ZJH alignByBase = 假
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tab;                                                           // 20261029 ZJH 结果表
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);                                         // 20261029 ZJH 点一次「训练」
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);   // 20261029 ZJH 训练中
    }
    ps.set("finishRequest", 1);                                                // 20261029 ZJH 完成训练
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(60)) == ToolStatus::Ok);         // 20261029 ZJH 模型就绪
    // 20261029 ZJH 关键判据 1：就绪后打开「按基准摆正」——下一帧拒绝比对
    ps.set("alignByBase", true);                                               // 20261029 ZJH 属性表里切开关
    REQUIRE(pTool->applyParams(ps, &strErr));
    const ToolStatus stOn = runWithError(pTool.get(), tab, okPart(61), &strErr);   // 20261029 ZJH 下一帧
    INFO("切开关后：状态 " << static_cast<int>(stOn) << "，报文 " << strErr.toStdString());
    CHECK(stOn == ToolStatus::ConfigError);                                    // 20261029 ZJH 拒绝，不出读数
    CHECK(strErr.contains(QStringLiteral("摆正")));                            // 20261029 ZJH 与装载那句同口径
    CHECK(strErr.contains(QStringLiteral("同一个坐标系")));
    CHECK_FALSE(tab.scalar("比对.ok")[0].toBool());                            // 20261029 ZJH 不通过
    // 20261029 ZJH 切回来：模型没被作废，照常比对
    ps.set("alignByBase", false);                                              // 20261029 ZJH 改回训练时的设置
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(62)) == ToolStatus::Ok);         // 20261029 ZJH 照常
    CHECK(res(tab, "count") == doctest::Approx(0.0));                          // 20261029 ZJH OK 图零差异
    // 20261029 ZJH ② 从文件装载的模型同样拦：落盘时不摆正，装好之后再切开关
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_a5_vc5_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    struct DirCleanup { QString strPath; ~DirCleanup() { QDir(strPath).removeRecursively(); } } cleanup{strDir};   // 20261029 ZJH 析构即删
    const QString strModel = strDir + QStringLiteral("/vm.vam");               // 20261029 ZJH 落盘路径
    trainToFile(registry, strModel, &okPart);                                  // 20261029 ZJH 训一份（不摆正）
    std::unique_ptr<ITool> pLoaded = registry.create(QStringLiteral("VariationCompare"));   // 20261029 ZJH 装载用的新实例
    REQUIRE(pLoaded);
    ParamSet psLoad = baseParams();                                            // 20261029 ZJH 与落盘一致：不摆正
    psLoad.set("modelFile", strModel);
    REQUIRE(pLoaded->applyParams(psLoad, &strErr));
    ResultTable tabL;                                                          // 20261029 ZJH 结果表
    REQUIRE(runTool(pLoaded.get(), tabL, okPart(63)) == ToolStatus::Ok);      // 20261029 ZJH 首帧装载并比对
    psLoad.set("alignByBase", true);                                           // 20261029 ZJH 装好之后切开关
    REQUIRE(pLoaded->applyParams(psLoad, &strErr));
    const ToolStatus stLoaded = runWithError(pLoaded.get(), tabL, okPart(64), &strErr);   // 20261029 ZJH 下一帧
    INFO("文件模型切开关后：状态 " << static_cast<int>(stLoaded) << "，报文 " << strErr.toStdString());
    CHECK(stLoaded == ToolStatus::ConfigError);                                // 20261029 ZJH 同样拒绝
    CHECK(strErr.contains(QStringLiteral("摆正")));
}
