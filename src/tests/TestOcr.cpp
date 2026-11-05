// 20260905 ZJH OCR：HALCON 自带点阵喷码示例图 → 分割出若干字符、识别文本非空、置信度过线（RED 阶段：不做形态学
// 闭运算时 Connection 会把喷码的离散点各自切成一个区域，charCount 暴涨——靠 ClosingRectangle1 把点粘成字符修好，
// 详见 DEVLOG/task-7-report 的 RED 记录）；MLP(.omc)/CNN(.occ) 两个分类器分支都真跑，证明分派不是死代码；
// 字符数窗口判 NG；比对文本不符判 NG；空白图 charCount=0 判 NG（状态仍 Ok）；ROI 出图 charCount 留 NaN；
// 平移基准系（Ruling 27）；无输入图 BadInput；load(save()) 恒等。
// 修复轮 1（Ruling 32/33）：ignoreReject 默认剔除 chr(26) 拒识段——追溯工具最核心的用法是拿识别文本去比对人类
// 可读的期望值，混进控制字符会让比对永远失败，默认路径必须能过现场用法（expectText="0649H0306"）；
// ignoreReject=false 保留原始行为（含拒识段，两个旧钉死断言迁移到这里）；closeWidth/closeHeight 默认改惰性
// 1×1（对 7 种连续印刷字体零影响），点阵图用例显式设 7×7；补一条 closeWidth=1 时 charCount 远大于真实字符数的
// 区分力断言，把 RED 机制锁进回归
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonObject>
#include <QElapsedTimer>   // 20261027 ZJH A1-a1b 深度 OCR 单帧耗时（验收记录）
#include <QRegularExpression>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadOcr(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Ocr"));
}
}
TEST_CASE("OCR: 点阵喷码示例图识别、忽略拒识段默认行为、MLP与CNN两分类器分支、字符数窗口、比对文本、空白图判NG、无输入图BadInput、load(save())恒等") {
    // 20260905 ZJH 示例图缺失要响亮地失败，不能静默跳过——静默跳过等于这条用例常年不跑却一直显示绿
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Ocr");
    CHECK(pTool->category() == "AI");   // 20261027 ZJH A1：原「追溯」
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    const QChar kReject(0x1A);   // 20260905 ZJH HALCON 文档 create_ocr_class_mlp.html："拒识类别按惯例是额外符号 chr(26)"
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("polarity", QStringLiteral("dark"));
    // 20260905 ZJH 修复轮 1（Ruling 33）：closeWidth/closeHeight 默认已改成惰性 1×1，点阵图用例必须显式设成
    // 5~9 才能把点粘成字符——7×7 是实测收敛值（3×3 时 charCount=136，7×7 收敛到与 9×9 一致，见 task-7-report.md）
    ps.set("closeWidth", 7); ps.set("closeHeight", 7);
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    // 20260905 ZJH 测试强化（跑通后钉死）：实测剔除拒识段后的 confidence 与含拒识段时完全一样（0.437748/0.316585，
    // 见下方两处钉死值）——说明本图里置信度最低的字符恰好不是被拒识的那几个，收紧到 0.3（比 RED 阶段宽松值紧、
    // 又在两个实测值下方留余量）
    ps.set("confidenceMin", 0.3);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 默认路径（ignoreReject=true）：这就是现场用法——识别文本干净、可以直接跟人类可读的期望值比对。
    // 实测钉死：charCount=9（12 个分割段 - 3 个被拒识）、text="0649H0306"（不含 chr(26)）、rejectCount=3
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(9.0));
    CHECK(table.scalar("识别.text")[0].toString() == "0649H0306");
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(3.0));
    const double dConfidenceMlp = table.scalar("识别.confidence")[0].toDouble();
    CHECK(dConfidenceMlp == doctest::Approx(0.437748).epsilon(0.001));
    CHECK(dConfidenceMlp > 0.0);
    CHECK(dConfidenceMlp <= 1.0);
    CHECK(table.scalar("识别.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("识别.overlay")).size() >= 1);

    // 20260906 ZJH 延后项 ⑫（必修）：置信度判定的正反用例——此前从未有「置信度低于阈值 → NG」的覆盖，
    // 只测过 confidenceMin 恰好卡在实测值下方的合法通过路径。同图同字体（DotPrint，closeWidth/closeHeight
    // 已在上面显式设成 7），confidenceMin=0.9 高过实测的 0.437748，必须判 NG；charCount 不受影响仍是 9
    // （字符数窗口没变，只是置信度这一项单独判不合格），items 里必须能翻出一条 strName=="置信度"、bOk=false
    // 的项——这条断言同时守住 Ruling 35「charCount>0 时置信度项存在」的半边（另一半是 charCount==0 时不存在，
    // 见下方空白图用例）
    ps.set("confidenceMin", 0.9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(9.0));
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    {
        const QVector<CheckItem> vecItems = checkItemsFromList(table.scalar("识别.items"));
        bool bFoundConf = false, bConfOk = true;
        for (const CheckItem& it : vecItems) { if (it.strName == QStringLiteral("置信度")) { bFoundConf = true; bConfOk = it.bOk; } }
        CHECK(bFoundConf);
        CHECK_FALSE(bConfOk);
    }
    // 20260906 ZJH 反向：confidenceMin 收紧回 0.3（实测值 0.437748 之下留余量），置信度项必须回到 bOk=true，
    // 整体 ok 也应回到 true——证明上面的 NG 是 confidenceMin 真的在起作用，不是这张图/这个字体本身就过不了
    ps.set("confidenceMin", 0.3);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(9.0));
    CHECK(table.scalar("识别.ok")[0].toBool());
    {
        const QVector<CheckItem> vecItems = checkItemsFromList(table.scalar("识别.items"));
        bool bFoundConf = false, bConfOk = false;
        for (const CheckItem& it : vecItems) { if (it.strName == QStringLiteral("置信度")) { bFoundConf = true; bConfOk = it.bOk; } }
        CHECK(bFoundConf);
        CHECK(bConfOk);
    }

    // 20260905 ZJH .occ 分类器分支：同一张图换成 CNN 字体，证明 DoOcrMultiClassCnn 分支不是死代码。
    // CNN 用的是通用字体（非点阵专训），把其中 2 个分隔符误判成字母 N/W 而不是拒识（只剩 2 个 rejectCount，
    // charCount=10），识别结果与 MLP 明显不同，证明两条分支各自真跑了各自的分类器
    ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(10.0));
    CHECK(table.scalar("识别.text")[0].toString() == "06NWH0306W");
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(2.0));
    const double dConfidenceCnn = table.scalar("识别.confidence")[0].toDouble();
    CHECK(dConfidenceCnn == doctest::Approx(0.316585).epsilon(0.001));
    CHECK(dConfidenceCnn > 0.0);
    CHECK(dConfidenceCnn <= 1.0);

    // 20260905 ZJH ignoreReject=false 路径：保留原始行为（含拒识段），两条 chr(26) 钉死断言从修复前的默认路径
    // 迁移到这里（未删除）——charCount 回到 12（分割段总数，不剔除），text 含 chr(26) 占位符，confidence 不变
    // （拒识段不是本图置信度最低的字符，min 不受影响）。confidenceMin 保持 0.3（两个实测值都在其上方）
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("ignoreReject", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(12.0));
    const QString strExpectMlpRaw = QStringLiteral("06") + kReject + QStringLiteral("49H") + kReject + QStringLiteral("0306") + kReject;
    CHECK(table.scalar("识别.text")[0].toString() == strExpectMlpRaw);
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(3.0));   // rejectCount 不受 ignoreReject 影响，仍是诊断真值
    CHECK(table.scalar("识别.confidence")[0].toDouble() == doctest::Approx(0.437748).epsilon(0.001));
    CHECK(table.scalar("识别.ok")[0].toBool());

    ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(12.0));
    const QString strExpectCnnRaw = QStringLiteral("06NW") + kReject + QStringLiteral("H") + kReject + QStringLiteral("0306W");
    CHECK(table.scalar("识别.text")[0].toString() == strExpectCnnRaw);
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(2.0));
    CHECK(table.scalar("识别.confidence")[0].toDouble() == doctest::Approx(0.316585).epsilon(0.001));
    CHECK(table.scalar("识别.ok")[0].toBool());

    // 20260905 ZJH 复位：切回 MLP 字体、默认 ignoreReject=true，后续窗口/比对文本/基准系/闭运算区分力用例都假定这个状态
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("ignoreReject", true);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 字符数窗口收到 [1,1]：默认路径实际字符数是 9（不再是修复前的 12），仍 > 1，判不合格，状态仍 Ok
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(9.0));   // 个数没变，仍是 9，只是撞了上限
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 比对文本给一个必然不符的值：判不合格，但状态仍是 Ok
    ps.set("expectText", QStringLiteral("__绝不可能的识别文本__"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());

    // 20260905 ZJH 修复轮 1（Ruling 32）核心用例——现场用法：人类可读的期望文本，默认 ignoreReject=true 时必须能过。
    // 这条是本次修复要解决的根本问题：追溯工具的比对对象是"0649H0306"这种人写的期望值，不是带控制字符的原始输出
    ps.set("expectText", QStringLiteral("0649H0306"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.ok")[0].toBool());
    // 20260905 ZJH 同一期望在 ignoreReject=false 下必须判不合格——原始文本带 chr(26)，跟人类可读期望值对不上，
    // 这条反向断言证明 ignoreReject 真的在切换比对对象，不是摆设参数
    ps.set("ignoreReject", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    // 20260905 ZJH 复位：expectText 清空、ignoreReject 回默认 true，后续基准系/闭运算区分力/空白图用例假定这个状态
    ps.set("expectText", QString());
    ps.set("ignoreReject", true);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 基准系平移证明 hoBase 生效（Ruling 27：只证明平移，不强制旋转）：从刚识别出的字符外接框
    // 算出真实质心，构造一个故意偏移 (dOff,dOff) 的窄 ROI，再用同样 (dOff,dOff) 的平移基准系把它推回字符上——
    // 如果 hoBase 没真正落到 placeRoi() 里，这个偏移过的窄框覆盖不到字符，识别不到任何字符
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    double dMinRow = 1e18, dMaxRow = -1e18, dMinCol = 1e18, dMaxCol = -1e18;
    for (const OverlayItem& it : overlaysFromList(table.scalar("识别.overlay"))) {
        if (it.kind == OverlayKind::Rect && it.color == OverlayColor::Ok && !it.pts.isEmpty()) {
            for (const QPointF& pt : it.pts) { dMinRow = std::min(dMinRow, pt.y()); dMaxRow = std::max(dMaxRow, pt.y()); dMinCol = std::min(dMinCol, pt.x()); dMaxCol = std::max(dMaxCol, pt.x()); }
        }
    }
    REQUIRE(dMaxRow > dMinRow);   // 20260905 ZJH 拿到字符外接框才能继续，否则下面的平移用例无意义
    const double dCenterRow = (dMinRow + dMaxRow) * 0.5, dCenterCol = (dMinCol + dMaxCol) * 0.5;
    // 20260905 ZJH 窄框半径按实测外接框 + 20px 余量算，不猜一个固定值
    const double dHalfRow = (dMaxRow - dMinRow) * 0.5 + 20.0, dHalfCol = (dMaxCol - dMinCol) * 0.5 + 20.0;
    const double dOff = 300.0;
    ps.set("roi", QVariantMap{{"r1", dCenterRow - dOff - dHalfRow}, {"c1", dCenterCol - dOff - dHalfCol}, {"r2", dCenterRow - dOff + dHalfRow}, {"c2", dCenterCol - dOff + dHalfCol}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(dOff, dOff);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 窄框只是把同一批字符往外扩了 20px 余量，分割/识别结果应与整幅 ROI 时完全一致——
    // 精确断言而不是非空断言，才能证明 hoBase 平移后识别到的还是同一批字符，不是随便识别到点什么就算数
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(9.0));
    CHECK(table.scalar("识别.text")[0].toString() == "0649H0306");
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(3.0));
    CHECK(table.scalar("识别.ok")[0].toBool());

    // 20260905 ZJH 反过来：巨大平移把 ROI 推出图外——业务 NG（状态仍是 Ok），charCount/confidence/rejectCount
    // 这里真正留 NaN（没扫），与下面「空白图→charCount=0」的分支要分清：出图是「没扫」，扫了没找到是「扫了但没有」
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("识别.charCount")[0].toDouble()));
    CHECK(std::isnan(table.scalar("识别.confidence")[0].toDouble()));
    CHECK(std::isnan(table.scalar("识别.rejectCount")[0].toDouble()));
    CHECK(table.scalar("识别.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("识别.overlay")).size() >= 1);   // ROI 框仍照画，只是没有字符外接框

    // 20260905 ZJH 复位基准系与 ROI：后续闭运算区分力/空白图用例假定 identity + 覆盖整幅
    ctx.hoBase.HomMat2dIdentity();
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 修复轮 1（Ruling 33）区分力断言：同一张点阵图、同一字体，closeWidth=closeHeight=1（新默认值，
    // 即"什么都不做"）时字符被切碎，charCount 远大于真实字符数——这条直接对应 RED 阶段实测的 136（3×3 时的量级），
    // 断言 >30 即可（不抄具体数字，允许 HALCON 版本/环境差异），把"闭运算参数真的在起作用"这个事实锁进回归。
    // 用 ignoreReject=false 让 charCount 直接等于分割段总数，跟 RED 记录的语义一一对应，不被拒识剔除稀释
    ps.set("closeWidth", 1); ps.set("closeHeight", 1);
    ps.set("ignoreReject", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() > 30.0);
    // 20260905 ZJH 复位：闭运算核与 ignoreReject 都回到本用例后续假定的状态
    ps.set("closeWidth", 7); ps.set("closeHeight", 7);
    ps.set("ignoreReject", true);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260906 ZJH 空白图：分割不到字符 → charCount=0（真实值，两态之一）、confidence 留 NaN（没有字符可量，
    // "没有数据"而非"量出来是0"）、rejectCount=0（真实值，扫了但没有任何段，自然也没有拒识段）、text 空。
    // ScaleImage(0.0, 255.0) 用 Mult=0 把 GenImageConst 留下的任意内容强制清成均匀灰度 255——落在默认
    // polarity=dark/threshold=128 的 [0,128] 分割区间之外，不管 GenImageConst 的原始填充值是什么都保证分割不到前景
    HImage blank; blank.GenImageConst("byte", 200, 200); blank = blank.ScaleImage(0.0, 255.0);
    table.setImage("图像源", "image", blank);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});

    // 20260906 ZJH Ruling 35 核心用例：charCountMin=0（「可选文字」，合法现场配置——刹车盘这类无字图案就该这样配）
    // + 无字图 → 必须能过。修复前 RED：默认 ignoreReject=true 下 confidence 恒为 NaN，
    // CheckItem::inRange(NaN,...) 恒 false，ok 恒为 false，这条合法配置永远过不了——与一维码/二维码的
    // countMin=0 已经能过不一致，三个追溯算子行为矛盾（见 task-7-report.md 修复轮 2 的 RED 记录）
    ps.set("charCountMin", 0.0); ps.set("charCountMax", 1e9); ps.set("confidenceMin", 0.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(0.0));
    CHECK(std::isnan(table.scalar("识别.confidence")[0].toDouble()));
    CHECK(table.scalar("识别.rejectCount")[0].toDouble() == doctest::Approx(0.0));
    CHECK(table.scalar("识别.text")[0].toString().isEmpty());
    CHECK(table.scalar("识别.ok")[0].toBool());   // 20260906 ZJH Ruling 35：charCount==0 时置信度不适用，不拖累整体判定
    // 20260906 ZJH 置信度这一项不该出现在 items 里（charCount==0 时不发，OcrTool.cpp 的 Ruling 35 抑制逻辑）——
    // 若这里还能翻出一条 strName=="置信度" 的项，说明抑制逻辑失效，界面会显示一条 NaN 却 bOk=true 的自相矛盾行
    {
        const QVector<CheckItem> vecItems = checkItemsFromList(table.scalar("识别.items"));
        bool bHasConfItem = false;
        for (const CheckItem& it : vecItems) { if (it.strName == QStringLiteral("置信度")) bHasConfItem = true; }
        CHECK_FALSE(bHasConfItem);
    }

    // 20260906 ZJH 同一张空白图，charCountMin 收紧到 1：字符数窗口仍在起作用，ok 必须重新变回 false——
    // 这也是"分割不到字符 → ok=false"这条既有意图的显式版本（之前隐式依赖上文窗口用例遗留的 charCountMin=1，
    // 修复轮 2 改成显式设置，不再依赖调用顺序里的残留状态）
    ps.set("charCountMin", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(0.0));
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());

    // 20260906 ZJH Important 2（Ruling 37）RED→GREEN：charCountMin 一个字都不设、走 OcrParams::specs() 声明的
    // 默认值——修复前默认是哨兵 -1e9（"不限"），空白图 charCount=0 落在 [-1e9,1e9] 内判合格，等于「OCR 节点
    // 接错线/字体选错/没识别到任何字符」默认反而"通过"，追溯工具最基本的职责就是"认出字符"，不该默认放行。
    // 修复后默认改 1，同一张空白图不设 charCountMin 时必须 ok=false——与上面 Ruling 35 用例（显式设
    // charCountMin=0 时仍要 ok=true，可选文字场景的合法放开）分别钉死"默认值安全"与"手动放开仍可用"两态，
    // 不能因为改默认值就把 Ruling 35 那条用例改坏。用全新 ParamSet（不复用上面链式复用的 ps）确保
    // charCountMin 真的一个字都没被设置过，不是恰好残留了 1.0
    {
        ParamSet psDefault;
        psDefault.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
        psDefault.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
        psDefault.set("polarity", QStringLiteral("dark"));
        psDefault.set("closeWidth", 7); psDefault.set("closeHeight", 7);
        QString strErrDefault;
        REQUIRE(pTool->applyParams(psDefault, &strErrDefault));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(0.0));
        CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
        // 20260906 ZJH 复位：后续用例（无输入图/load-save）不依赖 ps 的具体值，但为了不影响 pTool 内部状态
        // 之外的任何隐含假设，把 ps（外层那份，后面还会用到）重新下发一遍，回到本用例前面假定的状态
        REQUIRE(pTool->applyParams(ps, &strErr));
    }

    // 20260905 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "识别";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));

    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Ocr");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// 20260910 ZJH T2 P1 Task 8（规格 §5.6）：font 枚举追加 SEMI 与 HandWritten_0-9——本机 %HALCONROOT%/ocr 目录确认
// 只有 SEMI_Rej.omc/SEMI_NoRej.omc、HandWritten_0-9_Rej.omc/HandWritten_0-9_NoRej.omc 四个文件；现有 8 个条目
// 全部只用 Rej 变体（一个 NoRej 都没有），按同一口径这里也只加 Rej 变体两项，断言数维持 2（不是 4）
TEST_CASE("OCR P1: 字体表含 SEMI 与 HandWritten，且字体文件存在、可读") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadOcr(registry); REQUIRE(pTool);
    const ParamSpec* pFont = nullptr; for (const ParamSpec& s : pTool->paramSpecs()) if (s.strKey == "font") pFont = &s;
    REQUIRE(pFont);
    // 20260910 ZJH ParamSpec::lstEnumValue 实际类型是 QVariantList（内部装 QVariant<QString>），不是 QStringList——
    // 先 Read ParamSpec.h 确认字段类型（CLAUDE.md 规则 7：调已有 API 前必须先看头文件签名，不按计划盲写），
    // 用 .toString() 转出真正的字符串再筛选，range-for 直接绑 const QString& 编不过
    QStringList lstNew;
    for (const QVariant& v : pFont->lstEnumValue) {
        const QString strVal = v.toString();
        if (strVal.contains(QStringLiteral("SEMI")) || strVal.contains(QStringLiteral("HandWritten"))) lstNew << strVal;
    }
    CHECK(lstNew.size() == 2);
    // 20260910 ZJH 终审修复波 Minor（Task 8 评审）：size==2 只防「多了/少了几个」，精确断言两个具体文件名
    // 才防「拼错成别的名字但数量凑巧还是 2 个」这类问题——与 OcrParams.cpp 的 lstEnumValue 字面量逐字对齐
    CHECK(lstNew.contains(QStringLiteral("SEMI_Rej.omc")));
    CHECK(lstNew.contains(QStringLiteral("HandWritten_0-9_Rej.omc")));
    for (const QString& v : lstNew) {
        // 20260910 ZJH 与 OcrTool.cpp 同一套字体解析口径：OcrTool::run() 把 lstEnumValue 里的裸文件名原样交给
        // HOCRMlp/HOCRCnn 构造函数，不自己拼路径，靠 HALCON 内部按 HALCONROOT 环境变量在 ocr/ 目录下查找
        // （OcrTool::run 里 Ruling 34 Minor 那段注释：修复轮 1 删掉的显式 HALCONROOT/ocr/<name> 拼接说明的正是这一套查找逻辑，
        // 不是一条死代码退路）。测试要用 QFileInfo::exists 验真实文件存在，就得在测试这边显式拼出同一路径
        const QString strPath = expandEnv(QStringLiteral("${HALCONROOT}/ocr/") + v);
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        HOCRMlp mlp; CHECK_NOTHROW(mlp.ReadOcrClassMlp(strPath.toStdString().c_str()));
    }

    // 20260910 ZJH 只证明新字体走通完整链路（不断言识别结果）：SEMI 字体在 HALCON 自带点阵示例图上跑一遍
    // run()，只要求状态 Ok——SEMI 不是为点阵字体训练的，识别文本/字符数没有实际意义，不该也不需要钉死
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("SEMI_Rej.omc"));
    ps.set("polarity", QStringLiteral("dark"));
    // 20260910 ZJH 终审修复波 Minor（Task 8 评审）：7×7 沿用本文件 DotPrint 用例已验证的收敛值，非为 SEMI 专门
    // 调参——本用例本就不断言识别结果，只要求 run() 状态 Ok，没有必要另外调阈值
    ps.set("closeWidth", 7); ps.set("closeHeight", 7);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
}
// 20260912 ZJH A1-T3：字符宽/高的上下限缺**跨键校验**，以及字体族切换时另一族的分类器句柄不释放。
//   ① 上下限倒置（min > max）时 select_shape 的筛选区间是空集。RED 实测（HALCON 26.05）：它**不是**温和地
//      筛出 0 个字符，而是**直接抛异常**，整个节点记 Failed —— 界面上是故障色，现场会去查相机和光源，
//      查半天查不到「字符最大宽填得比最小宽还小」这一行参数上。这与斑点 anisometryMax 那处记录的
//      select_shape 行为完全一致（BlobParams::fromSet 的校验 2）。与卡尺 sigma、一维码 elementSize 同一条
//      纪律：参数填得没道理要在 applyParams 当场拒绝并说清楚，不能留到运行期变成一个说不出原因的设备故障。
//      这里同时守「拒绝 = 一个字都没改」：拒绝之后再跑一次，上一组合法参数的识别结果必须原样还在。
//   ② `.omc`（MLP）与 `.occ`（CNN）两族分类器各有一个成员句柄，原实现切换字体时只给新族赋值，旧族那个
//      句柄一直挂着（CNN 字体动辄几十上百 MB）。句柄释放本身在单元测试里看不见，本用例守的是切换**行为**
//      正确：来回切三次，每次都要真的按当前字体识别，不会因为释放动作误伤正在用的那一族。
TEST_CASE("OCR A1: 字符宽高上下限倒置要在参数层拒绝、字体族来回切换不误伤") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("polarity", QStringLiteral("dark"));
    ps.set("closeWidth", 7); ps.set("closeHeight", 7);
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dBaseCount = table.scalar("识别.charCount")[0].toDouble();
    REQUIRE(dBaseCount >= 1.0);   // 基准读数：后面每次拒绝之后都拿它比，证明参数确实没被半改

    // ---- ① 宽度上下限倒置：必须在 applyParams 就拒绝，且文案带上两个具体数值 ----
    // 取值都落在 spec 范围 [1,500] 内，不会先被 ParamSet::validate 的通用钳制改写，干净触发跨键校验
    ps.set("charWidthMin", 200.0);
    ps.set("charWidthMax", 30.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("200")));
    CHECK(strErr.contains(QStringLiteral("30")));
    // 拒绝 = 一个字都没改：上一组参数原样生效
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(dBaseCount));
    ps.set("charWidthMin", 3.0); ps.set("charWidthMax", 200.0);

    // ---- ① 之二 高度上下限倒置 ----
    ps.set("charHeightMin", 180.0);
    ps.set("charHeightMax", 20.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("180")));
    CHECK(strErr.contains(QStringLiteral("20")));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(dBaseCount));
    ps.set("charHeightMin", 5.0); ps.set("charHeightMax", 200.0);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // ---- ② 字体族来回切换：MLP → CNN → MLP → CNN，每次都要真的按当前字体识别 ----
    // 判据不碰句柄本身（单元测试看不见），只要求每一步都跑得通、且识别文本非空——释放旧族句柄的动作
    // 若误伤了正在用的那一族，这里会立刻变成 Failed 或空文本
    for (int i = 0; i < 2; ++i) {
        ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));   // CNN
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("识别.charCount")[0].toDouble() >= 1.0);
        ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));    // MLP
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(dBaseCount));
    }
}

// 20260913 ZJH M6d / A-29 两组用例。
//
// 自动分割那一组的关键判据不是「读出了字」，而是两条结构不变量：
//   ① lines 拼起来必须**逐字等于** text（ignoreReject=false 时 text 就是全量拼接）——
//      这一条钉住「按行切」与「分类出来的整串」下标一致。切偏一位、少切一行都会当场露。
//   ② 手动档 lineCount 恒为 1、lines 恰好一个元素——两档的字段形状必须一致，
//      否则下游得分情况写，换个分割方式就得改流程。
// 再加一条参数真下发的证明：把最小字符高抬到字高之上，必须一个字都分不出来。
TEST_CASE("OCR: M6d 自动分割——多行切分与整串一致、手动档形状不变、最小字符高真下发") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/article_label_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    ps.set("polarity", QStringLiteral("dark"));
    // 20260913 ZJH 用 ignoreReject=false：text 就是全量拼接（strRaw），与 lines 的拼接口径一致，
    // 「lines 拼起来等于 text」这条不变量才立得住。开着 ignoreReject 时 text 已经删过字符，两者本就不该相等
    ps.set("ignoreReject", false);
    ps.set("charCountMin", 1.0);
    ps.set("confidenceMin", 0.0);

    // ---- 自动分割 ----
    ps.set("segMode", QStringLiteral("auto"));
    ps.set("autoMinCharHeight", 12);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tA;
    tA.setImage("图像源", "image", img);
    {
        RunContext rc; rc.pTable = &tA;
        ToolContext ctx(rc); ctx.strNode = "字符";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    }
    const double dLines = tA.scalar("字符.lineCount")[0].toDouble();
    const QVariantList lstLines = tA.scalar("字符.lines");
    const QString strTextAuto = tA.scalar("字符.text")[0].toString();
    INFO("自动分割：行数 " << dLines << "，字符数 " << tA.scalar("字符.charCount")[0].toDouble()
                          << "，文本 " << strTextAuto.toStdString());
    REQUIRE(dLines >= 2.0);                                   // 标签图至少两行
    REQUIRE(lstLines.size() == static_cast<int>(dLines));     // lines 与 lineCount 必须对得上
    // **结构不变量**：逐行拼起来必须逐字等于整串
    QString strJoined;
    for (const QVariant& v : lstLines) strJoined += v.toString();
    CHECK(strJoined == strTextAuto);
    CHECK(tA.scalar("字符.charCount")[0].toDouble() > 0.0);

    // ---- 最小字符高抬到字高之上：必须一个字都分不出来（证明这个参数真的下发了） ----
    ps.set("autoMinCharHeight", 400);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tH;
    tH.setImage("图像源", "image", img);
    {
        RunContext rc; rc.pTable = &tH;
        ToolContext ctx(rc); ctx.strNode = "字符";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    }
    INFO("最小字符高 400 时：行数 " << tH.scalar("字符.lineCount")[0].toDouble()
                                   << "，字符数 " << tH.scalar("字符.charCount")[0].toDouble());
    CHECK(tH.scalar("字符.charCount")[0].toDouble() == doctest::Approx(0.0));
    CHECK_FALSE(tH.scalar("字符.ok")[0].toBool());   // charCountMin=1，分不出字就该判 NG

    // ---- 手动档：字段形状不变（lineCount 恒 1、lines 恰好一个元素） ----
    ps.set("segMode", QStringLiteral("manual"));
    ps.set("autoMinCharHeight", 12);
    ps.set("threshold", 128.0);
    ps.set("charCountMin", 0.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tM;
    tM.setImage("图像源", "image", img);
    {
        RunContext rc; rc.pTable = &tM;
        ToolContext ctx(rc); ctx.strNode = "字符";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    }
    CHECK(tM.scalar("字符.lineCount")[0].toDouble() == doctest::Approx(1.0));
    REQUIRE(tM.scalar("字符.lines").size() == 1);
    CHECK(tM.scalar("字符.lines")[0].toString() == tM.scalar("字符.text")[0].toString());

    // ---- 出图时行数与逐行文本都停在「没量到」 ----
    ps.set("roi", QVariantMap{{"r1", 9000.0}, {"c1", 9000.0}, {"r2", 9100.0}, {"c2", 9100.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tO;
    tO.setImage("图像源", "image", img);
    {
        RunContext rc; rc.pTable = &tO;
        ToolContext ctx(rc); ctx.strNode = "字符";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    }
    CHECK(std::isnan(tO.scalar("字符.lineCount")[0].toDouble()));
    CHECK(tO.scalar("字符.lines").isEmpty());
}

TEST_CASE("OCR: M6d 字符正则——整串匹配、非法正则参数层就拒、留空不出检查项、JSON 往返") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("closeWidth", 5); ps.set("closeHeight", 5);
    ps.set("charCountMin", 1.0);
    ps.set("confidenceMin", 0.0);
    auto runWith = [&](ResultTable& tab) {
        tab.setImage("图像源", "image", img);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = "字符";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    };
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t0; runWith(t0);
    const QString strText = t0.scalar("字符.text")[0].toString();
    REQUIRE_FALSE(strText.isEmpty());
    INFO("识别文本 " << strText.toStdString());
    // 留空：不出检查项
    for (const CheckItem& it : checkItemsFromList(t0.scalar("字符.items"))) CHECK(it.strName != QStringLiteral("字符正则"));

    // 全串转义必然匹配
    ps.set("pattern", QRegularExpression::escape(strText));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tOk; runWith(tOk);
    CHECK(tOk.scalar("字符.ok")[0].toBool());
    bool bHasPat = false;
    for (const CheckItem& it : checkItemsFromList(tOk.scalar("字符.items"))) if (it.strName == QStringLiteral("字符正则")) bHasPat = true;
    CHECK(bHasPat);

    // 只写首字符：找子串会过，整串匹配必须不过
    ps.set("pattern", QRegularExpression::escape(strText.left(1)));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tSub; runWith(tSub);
    CHECK_FALSE(tSub.scalar("字符.ok")[0].toBool());

    // 「格式对但内容不同」也要判过——这正是正则与「比对文本」的分野：
    // 用与识别结果同长度的「任意可打印字符」模式，换型换料号也不用改这条
    ps.set("pattern", QStringLiteral("[ -~]{%1}").arg(strText.length()));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tCls; runWith(tCls);
    CHECK(tCls.scalar("字符.ok")[0].toBool());
    // 长度差一位就该判不过（证明整串锚定真的生效）
    ps.set("pattern", QStringLiteral("[ -~]{%1}").arg(strText.length() + 1));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tLen; runWith(tLen);
    CHECK_FALSE(tLen.scalar("字符.ok")[0].toBool());

    // 非法正则在参数层就拒
    ps.set("pattern", QStringLiteral("[0-9"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("正则")));

    // JSON 往返带上五个新键
    ps.set("pattern", QStringLiteral("[A-Z0-9]+"));
    ps.set("segMode", QStringLiteral("auto"));
    ps.set("autoMinCharHeight", 20);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("pattern").toString() == QStringLiteral("[A-Z0-9]+"));
    CHECK(o.value("segMode").toString() == QStringLiteral("auto"));
    CHECK(o.value("autoMinCharHeight").toInt() == 20);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Ocr"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2 段 1（TDD）：亮字暗底
// ============================================================================
// read_ocr_class_mlp / read_ocr_class_cnn 文档原文：「the pretrained OCR classifiers were trained with symbols
// that are printed dark on light」。本节点的「字符极性=亮字」只管**分割**（阈值取 [T,255]、find_text 设
// light_on_dark），分类却仍把原图喂给分类器——亮字图在预训练字体眼里是一张「反色的字」。
// 判据：把暗字图反色成亮字图，按 bright + 对称阈值（128 ↔ 127，保证分割出的区域一模一样）去读，
// 结果必须与原图按 dark 读的**逐字一致**。手动 / 自动两档、MLP / CNN 两族都走一遍
namespace {
struct OcrRead {
    QString strText;          // 识别文本
    double  dCharCount = 0.0;  // 字符数
    double  dConfidence = 0.0;  // 最小置信度
};

// 20260929 ZJH 用给定参数在给定图上跑一次 OCR，取文本 / 字符数 / 置信度
OcrRead runOcrOnce(ITool* pTool, const HImage& img, const ParamSet& ps) {
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    OcrRead r;
    r.strText = table.scalar("识别.text")[0].toString();
    r.dCharCount = table.scalar("识别.charCount")[0].toDouble();
    r.dConfidence = table.scalar("识别.confidence")[0].toDouble();
    return r;  // 交回这一次的读数
}
}   // namespace

TEST_CASE("OCR 讲义精读 P2: 亮字暗底按 bright 读，与原图按 dark 读逐字一致（手动 / 自动两档、MLP / CNN 两族）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);

    // ---- 手动档：点阵喷码图 ----
    const QString strDot = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strDot), strDot.toStdString());
    HImage hoDark; hoDark.ReadImage(strDot.toStdString().c_str());
    const HImage hoBright = hoDark.InvertImage();  // 反色：暗字亮底 → 亮字暗底
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoDark.Height() - 1)}, {"c2", static_cast<double>(hoDark.Width() - 1)}});
    ps.set("closeWidth", 7); ps.set("closeHeight", 7);   // 点阵要闭运算把点粘成字（同上面的用例）
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    ps.set("confidenceMin", 0.0);
    // 20260929 ZJH 两族字体各读一遍：dark@128 读原图 vs bright@127 读反色图
    for (const char* szFont : {"DotPrint_0-9A-Z_Rej.omc", "Universal_0-9A-Z_Rej.occ"}) {
        ps.set("font", QString::fromLatin1(szFont));
        ps.set("polarity", QStringLiteral("dark"));
        ps.set("threshold", 128.0);
        const OcrRead rDark = runOcrOnce(pTool.get(), hoDark, ps);
        ps.set("polarity", QStringLiteral("bright"));
        ps.set("threshold", 127.0);   // 反色后 g' = 255 − g：g ≤ 128 ⇔ g' ≥ 127，分割出的区域逐像素相同
        const OcrRead rBright = runOcrOnce(pTool.get(), hoBright, ps);
        INFO(szFont, "：暗字读「", rDark.strText.toStdString(), "」置信度 ", rDark.dConfidence,
             "；亮字读「", rBright.strText.toStdString(), "」置信度 ", rBright.dConfidence);
        CHECK(rBright.dCharCount == doctest::Approx(rDark.dCharCount));   // 分割一致（证明阈值对称取对了）
        CHECK(rBright.strText == rDark.strText);                          // 识别一致——修复前这里错
        CHECK(rBright.dConfidence == doctest::Approx(rDark.dConfidence).epsilon(0.01));
    }

    // ---- 自动档（find_text）：多行标签图 ----
    const QString strLabel = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/article_label_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strLabel), strLabel.toStdString());
    HImage hoLabel; hoLabel.ReadImage(strLabel.toStdString().c_str());
    const HImage hoLabelBright = hoLabel.InvertImage();
    ParamSet pa;
    pa.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoLabel.Height() - 1)}, {"c2", static_cast<double>(hoLabel.Width() - 1)}});
    pa.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    pa.set("segMode", QStringLiteral("auto"));
    pa.set("autoMinCharHeight", 12);
    pa.set("ignoreReject", false);
    pa.set("charCountMin", 1.0);
    pa.set("confidenceMin", 0.0);
    pa.set("polarity", QStringLiteral("dark"));
    const OcrRead rLabelDark = runOcrOnce(pTool.get(), hoLabel, pa);
    pa.set("polarity", QStringLiteral("bright"));
    const OcrRead rLabelBright = runOcrOnce(pTool.get(), hoLabelBright, pa);
    INFO("自动档：暗字读「", rLabelDark.strText.toStdString(), "」；亮字读「", rLabelBright.strText.toStdString(), "」");
    REQUIRE(rLabelDark.dCharCount > 0.0);
    CHECK(rLabelBright.strText == rLabelDark.strText);
}

// 20260929 ZJH 讲义精读 P2：自动档 find_text 的单帧上限（set_operator_timeout，find_text 文档写明支持取消式超时）。
// 字符数下限设 0：超时若被当成「分不出字 = 0 个字符」，这一配方会**判合格**——这正是要防的
TEST_CASE("OCR 讲义精读 P2: 自动档找文本超时判 NG 并写明原因——不是 Failed，也不是「0 个字符」合格") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    const QString strLabel = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/article_label_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strLabel), strLabel.toStdString());
    HImage hoLabel; hoLabel.ReadImage(strLabel.toStdString().c_str());
    const HImage hoBig = hoLabel.ZoomImageFactor(3.0, 3.0, "constant");   // 放大 3 倍：find_text 远超 1 ms
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoBig.Height() - 1)}, {"c2", static_cast<double>(hoBig.Width() - 1)}});
    ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    ps.set("segMode", QStringLiteral("auto"));
    ps.set("autoMinCharHeight", 36);
    ps.set("polarity", QStringLiteral("dark"));
    ps.set("charCountMin", 0.0);
    ps.set("confidenceMin", 0.0);
    ps.set("timeoutMs", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage("图像源", "image", hoBig);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                // 业务 NG，不是 Failed
    const QVariantList lstCount = table.scalar("识别.charCount");
    const QVariantList lstOk = table.scalar("识别.ok");
    REQUIRE(lstCount.size() == 1);
    REQUIRE(lstOk.size() == 1);
    CHECK(std::isnan(lstCount[0].toDouble()));                 // 没量到，不是 0
    CHECK_FALSE(lstOk[0].toBool());
    const QVector<CheckItem> vecItems = checkItemsFromList(table.scalar("识别.items"));
    REQUIRE_FALSE(vecItems.isEmpty());
    CHECK(vecItems[0].strName == QStringLiteral("字符数"));
    CHECK(vecItems[0].strNote.contains(QStringLiteral("超时")));

    // 20260929 ZJH 对照：0 = 自动（10 秒兜底）时照常读出字符
    ps.set("timeoutMs", 0);
    const OcrRead rOk = runOcrOnce(pTool.get(), hoBig, ps);
    CHECK(rOk.dCharCount > 0.0);
}

// 20261027 ZJH A1-a1b（设计 docs/superpowers/specs/2026-10-27-quartz-a1-ai-ocr-design.md 裁定 A1-4…A1-7）：深度 OCR
namespace {
// 20261027 ZJH 跑一帧、交回状态
ToolStatus runOcrOn(ITool* pTool, ResultTable& table, const HImage& img) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("识别");
    return pTool->run(ctx);
}
QStringList linesOf(const ResultTable& t) {
    QStringList lst;
    for (const QVariant& v : t.scalar(QStringLiteral("识别.lines"))) lst << v.toString();
    return lst;
}
}   // namespace

TEST_CASE("A1-a1b deep OCR: no engine key = classic; on CPU it reads chip_01 as two lines D4053G / 9738EM into the same fields; a wrong pattern is NG; JSON round trip") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/chip_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON example image missing: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QJsonObject o0;
    pTool->save(o0);
    CHECK(o0.value(QStringLiteral("engine")).toString() == QStringLiteral("classic"));   // 20261027 ZJH 旧方案没有这个键 = 传统字体
    // 20261027 ZJH 传统专用的键在深度下藏起来；已经跟着别的键显隐的（自动分割、字模比对那几个）不动；深度的两个键只在深度下露
    for (const ParamSpec& s : pTool->paramSpecs()) {
        INFO(s.strKey.toStdString());
        if (s.strKey == QStringLiteral("ocvMode")) {
            CHECK(s.strDependKey.isEmpty());   // 20261027 ZJH 评审重要 1：深度下开着它是配置错，得看得见才关得掉
        } else if (s.strKey == QStringLiteral("font") || s.strKey == QStringLiteral("threshold")) {
            CHECK(s.strDependKey == QStringLiteral("engine"));
            CHECK(s.lstShowWhen == QVariantList{QStringLiteral("classic")});
        } else if (s.strKey == QStringLiteral("autoMinCharHeight")) {
            CHECK(s.strDependKey == QStringLiteral("segMode"));
        } else if (s.strKey == QStringLiteral("deepModel") || s.strKey == QStringLiteral("device")) {
            CHECK(s.strDependKey == QStringLiteral("engine"));
            CHECK(s.lstShowWhen == QVariantList{QStringLiteral("deep")});
        } else if (s.strKey == QStringLiteral("pattern") || s.strKey == QStringLiteral("confidenceMin")) {
            CHECK(s.strDependKey.isEmpty());   // 20261027 ZJH 判定两种共用
        }
    }
    HImage img;
    img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 190.0}, {"c1", 455.0}, {"r2", 305.0}, {"c2", 690.0}});   // 20261027 ZJH 上面那颗芯片的两行字
    ps.set("engine", QStringLiteral("deep"));
    ps.set("device", QStringLiteral("cpu"));
    ps.set("pattern", QStringLiteral("D\\d{4}G\\d{4}EM"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t1;
    QElapsedTimer tm;
    tm.start();
    REQUIRE(runOcrOn(pTool.get(), t1, img) == ToolStatus::Ok);
    const qint64 nFirstMs = tm.elapsed();
    tm.restart();
    ResultTable t;
    REQUIRE(runOcrOn(pTool.get(), t, img) == ToolStatus::Ok);
    const qint64 nSteadyMs = tm.elapsed();
    MESSAGE("deep OCR (compact, CPU): first frame " << nFirstMs << " ms (model load included), next frame " << nSteadyMs << " ms");
    INFO("text " << t.scalar(QStringLiteral("识别.text"))[0].toString().toStdString() << " lines " << linesOf(t).join(QLatin1Char('|')).toStdString()
         << " codes " << [&] { QString c; for (const QChar ch : t.scalar(QStringLiteral("识别.text"))[0].toString()) c += QString::number(ch.unicode()) + QLatin1Char(' '); return c.toStdString(); }());
    CHECK(t.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("D4053G9738EM"));
    CHECK(linesOf(t) == QStringList{QStringLiteral("D4053G"), QStringLiteral("9738EM")});
    CHECK(t.scalar(QStringLiteral("识别.charCount"))[0].toDouble() == doctest::Approx(12.0));
    CHECK(t.scalar(QStringLiteral("识别.lineCount"))[0].toDouble() == doctest::Approx(2.0));
    CHECK(t.scalar(QStringLiteral("识别.rejectCount"))[0].toDouble() == doctest::Approx(0.0));
    const double dConf = t.scalar(QStringLiteral("识别.confidence"))[0].toDouble();
    MESSAGE("deep OCR chip_01 confidence (min over characters) " << dConf);
    CHECK(dConf > 0.5);
    CHECK(dConf <= 1.0);
    CHECK(t.scalar(QStringLiteral("识别.ok"))[0].toBool());
    CHECK(overlaysFromList(t.scalar(QStringLiteral("识别.overlay"))).size() >= 3);   // 20261027 ZJH 识别区域 + 两个词框
    // 20261027 ZJH 12 位图（uint2、灰度 ×16）：先按区域最小 / 最大拉到 0–255 再进模型，照样读对
    {
        const HImage deep = img.ConvertImageType("uint2").ScaleImage(16.0, 0.0);
        ResultTable tDeep;
        REQUIRE(runOcrOn(pTool.get(), tDeep, deep) == ToolStatus::Ok);
        CHECK(tDeep.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("D4053G9738EM"));
    }
    // 20261027 ZJH 正则不合格判 NG（字符正则那一项红）
    ParamSet psBad = ps;
    psBad.set("pattern", QStringLiteral("X\\d+"));
    REQUIRE(pTool->applyParams(psBad, &strErr));
    ResultTable tBad;
    REQUIRE(runOcrOn(pTool.get(), tBad, img) == ToolStatus::Ok);
    CHECK_FALSE(tBad.scalar(QStringLiteral("识别.ok"))[0].toBool());
    bool bPatternRed = false;
    for (const CheckItem& it : checkItemsFromList(tBad.scalar(QStringLiteral("识别.items")))) {
        if (it.strName == QStringLiteral("字符正则")) bPatternRed = !it.bOk;
    }
    CHECK(bPatternRed);
    // 20261027 ZJH 深度下开字模比对 = 配置错（是一条判定，不悄悄不比）
    ParamSet psOcv = ps;
    psOcv.set("ocvMode", true);
    REQUIRE(pTool->applyParams(psOcv, &strErr));
    ResultTable tOcv;
    CHECK(runOcrOn(pTool.get(), tOcv, img) == ToolStatus::ConfigError);
    CHECK_FALSE(tOcv.scalar(QStringLiteral("识别.ok"))[0].toBool());
    // 20261027 ZJH JSON 往返（三个新键）
    ParamSet psRt = ps;
    psRt.set("deepModel", QStringLiteral("default"));
    REQUIRE(pTool->applyParams(psRt, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("engine")).toString() == QStringLiteral("deep"));
    CHECK(o.value(QStringLiteral("deepModel")).toString() == QStringLiteral("default"));
    CHECK(o.value(QStringLiteral("device")).toString() == QStringLiteral("cpu"));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Ocr"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o == o2);
    // 20261027 ZJH 标准模型同一张图照样读对
    ResultTable tStd;
    tm.restart();
    REQUIRE(runOcrOn(pTool.get(), tStd, img) == ToolStatus::Ok);
    MESSAGE("deep OCR (default, CPU): first frame " << tm.elapsed() << " ms (model load included)");
    CHECK(tStd.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("D4053G9738EM"));
}

TEST_CASE("A1-a1b deep OCR: vertical text (industrial_text_01, GERMANY) is read by the model's own orientation; the region follows the base") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/industrial_text_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON example image missing: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    HImage img;
    img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 100.0}, {"c1", 400.0}, {"r2", 1100.0}, {"c2", 700.0}});   // 20261027 ZJH 竖着刻的一行
    ps.set("engine", QStringLiteral("deep"));
    ps.set("device", QStringLiteral("cpu"));
    ps.set("expectText", QStringLiteral("GERMANY"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t;
    REQUIRE(runOcrOn(pTool.get(), t, img) == ToolStatus::Ok);
    INFO("text " << t.scalar(QStringLiteral("识别.text"))[0].toString().toStdString());
    CHECK(t.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("GERMANY"));
    CHECK(t.scalar(QStringLiteral("识别.ok"))[0].toBool());
    // 20261027 ZJH 区域跟基准走：整张图平移 (40, −60)，基准同样平移——照样读到
    HHomMat2D hoT;
    hoT.HomMat2dIdentity();
    hoT = hoT.HomMat2dTranslate(40.0, -60.0);
    const HImage moved = img.AffineTransImage(hoT, "constant", "false");
    ResultTable tm;
    tm.setImage(QStringLiteral("图像源"), QStringLiteral("image"), moved);
    RunContext rc; rc.pTable = &tm;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("识别");
    ctx.hoBase = hoT;
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(tm.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("GERMANY"));
}

// 20261027 ZJH A1 评审补测（没字 / 词框位置 / GPU 不可用）
namespace {
// 20261027 ZJH 叠加里的词框（闭合折线 5 点）中心
QVector<QPointF> wordBoxCenters(const ResultTable& t) {
    QVector<QPointF> vec;
    for (const OverlayItem& it : overlaysFromList(t.scalar(QStringLiteral("识别.overlay")))) {
        if (it.kind != OverlayKind::Polyline || it.pts.size() != 5) continue;
        vec << QPointF((it.pts[0].x() + it.pts[1].x() + it.pts[2].x() + it.pts[3].x()) / 4.0, (it.pts[0].y() + it.pts[1].y() + it.pts[2].y() + it.pts[3].y()) / 4.0);
    }
    return vec;
}
}   // namespace

// 20261027 ZJH A1 评审补测：没字 / 词框位置 / GPU 不可用
TEST_CASE("A1-a1b deep OCR review: an empty region gives zero characters (not a failure); word boxes sit in the region and follow the base; GPU missing is a config error that is not retried every frame") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/chip_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON example image missing: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QString strErr;
    // 20261027 ZJH 一张平的灰图：没字——状态 Ok、字数 0；缺省字符数下限 1 判 NG，下限 0 判合格
    HImage flat;
    flat.GenImageConst("byte", 320, 240);
    flat = flat.ScaleImage(0.0, 128.0);
    ParamSet psFlat;
    psFlat.set("roi", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 200.0}, {"c2", 280.0}});
    psFlat.set("engine", QStringLiteral("deep"));
    psFlat.set("device", QStringLiteral("cpu"));
    REQUIRE(pTool->applyParams(psFlat, &strErr));
    ResultTable tFlat;
    REQUIRE(runOcrOn(pTool.get(), tFlat, flat) == ToolStatus::Ok);
    CHECK(tFlat.scalar(QStringLiteral("识别.charCount"))[0].toDouble() == doctest::Approx(0.0));
    CHECK(tFlat.scalar(QStringLiteral("识别.text"))[0].toString().isEmpty());
    CHECK_FALSE(tFlat.scalar(QStringLiteral("识别.ok"))[0].toBool());
    psFlat.set("charCountMin", 0.0);
    REQUIRE(pTool->applyParams(psFlat, &strErr));
    ResultTable tFlat0;
    REQUIRE(runOcrOn(pTool.get(), tFlat0, flat) == ToolStatus::Ok);
    CHECK(tFlat0.scalar(QStringLiteral("识别.ok"))[0].toBool());
    // 20261027 ZJH 词框落在识别区域里；整张图平移、基准跟着平移——词框跟着走
    HImage img;
    img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 190.0}, {"c1", 455.0}, {"r2", 305.0}, {"c2", 690.0}});
    ps.set("engine", QStringLiteral("deep"));
    ps.set("device", QStringLiteral("cpu"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t0;
    REQUIRE(runOcrOn(pTool.get(), t0, img) == ToolStatus::Ok);
    const QVector<QPointF> vec0 = wordBoxCenters(t0);
    REQUIRE(vec0.size() == 2);
    for (const QPointF& c : vec0) {
        INFO(c.x() << ", " << c.y());
        CHECK(c.x() > 455.0);
        CHECK(c.x() < 690.0);
        CHECK(c.y() > 190.0);
        CHECK(c.y() < 305.0);
    }
    CHECK(vec0[0].y() < vec0[1].y());   // 20261027 ZJH 第一行在上
    HHomMat2D hoT;
    hoT.HomMat2dIdentity();
    hoT = hoT.HomMat2dTranslate(25.0, -30.0);
    const HImage moved = img.AffineTransImage(hoT, "constant", "false");
    ResultTable t1;
    t1.setImage(QStringLiteral("图像源"), QStringLiteral("image"), moved);
    RunContext rc; rc.pTable = &t1;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("识别");
    ctx.hoBase = hoT;
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t1.scalar(QStringLiteral("识别.text"))[0].toString() == QStringLiteral("D4053G9738EM"));
    const QVector<QPointF> vec1 = wordBoxCenters(t1);
    REQUIRE(vec1.size() == 2);
    for (int k = 0; k < 2; ++k) {
        INFO(k << ": " << vec1[k].x() - vec0[k].x() << ", " << vec1[k].y() - vec0[k].y());
        CHECK(std::abs((vec1[k].y() - vec0[k].y()) - 25.0) < 2.0);
        CHECK(std::abs((vec1[k].x() - vec0[k].x()) + 30.0) < 2.0);
    }
    // 20261027 ZJH 选了 GPU、本机没有可用的：配置错、说原因；第二帧不再重读模型（失败缓存：远快于读一次模型）
    HTuple hvGpus;
    QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);
    if (hvGpus.Length() == 0) {
        ParamSet psGpu = ps;
        psGpu.set("device", QStringLiteral("gpu"));
        REQUIRE(pTool->applyParams(psGpu, &strErr));
        ResultTable tg;
        CHECK(runOcrOn(pTool.get(), tg, img) == ToolStatus::ConfigError);
        QElapsedTimer tm;
        tm.start();
        ResultTable tg2;
        CHECK(runOcrOn(pTool.get(), tg2, img) == ToolStatus::ConfigError);
        CHECK(tm.elapsed() < 300);
    } else {
        MESSAGE("this machine has a usable GPU: the no-GPU config error path is not exercised here");
    }
}
