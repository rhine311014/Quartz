// 20260905 ZJH OCR：HALCON 自带点阵喷码示例图 → 分割出若干字符、识别文本非空、置信度过线（RED 阶段：不做形态学
// 闭运算时 Connection 会把喷码的离散点各自切成一个区域，charCount 暴涨——靠 ClosingRectangle1 把点粘成字符修好，
// 详见 DEVLOG/task-7-report 的 RED 记录）；MLP(.omc)/CNN(.occ) 两个分类器分支都真跑，证明分派不是死代码；
// 字符数窗口判 NG；比对文本不符判 NG；空白图 charCount=0 判 NG（状态仍 Ok）；ROI 出图 charCount 留 NaN；
// 平移基准系（Ruling 27）；无输入图 BadInput；load(save()) 恒等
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
TEST_CASE("OCR: 点阵喷码示例图识别、MLP与CNN两分类器分支、字符数窗口、比对文本、空白图判NG、无输入图BadInput、load(save())恒等") {
    // 20260905 ZJH 示例图缺失要响亮地失败，不能静默跳过——静默跳过等于这条用例常年不跑却一直显示绿
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/ocr/dot_print_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Ocr");
    CHECK(pTool->category() == "追溯");
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "识别";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    ps.set("polarity", QStringLiteral("dark"));
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    // 20260905 ZJH 测试强化（GREEN 之后钉死，Step 6）：实测 confidence=0.437748，收紧到 0.3——比 RED 阶段的宽松值
    // 0.1 紧得多，又留了足够余量不会被浮点尾数波动误伤
    ps.set("confidenceMin", 0.3);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const double dCharCountMlp = table.scalar("识别.charCount")[0].toDouble();
    // 20260905 ZJH 精确断言比非空/宽松区间断言更强：RED 阶段闭运算核不够时 charCount 是 136（3×3）／116（3×3 另一次
    // 度量误差）——不做闭运算或核太小都会显著偏离这个数；7×7 时与放大到 9×9 结果一致，稳定收敛在 12
    // （9 个可识别字符 + 3 个字母数字字体无法识别、被 Rej 分类器判为拒识的分隔符/标记，是本图真实的分割结果）
    CHECK(dCharCountMlp == doctest::Approx(12.0));
    const QString strTextMlp = table.scalar("识别.text")[0].toString();
    // 20260905 ZJH 实测钉死：DotPrint_0-9A-Z_Rej.omc 在 dot_print_01.png 上的识别文本是 "06"+拒识+"49H"+拒识+"0306"+拒识
    // （长度 12，与 charCount 一致）。3 个拒识占位符对应 3 个数字/大写字母之外的分隔符/标记被正确拒识，不是 bug。
    // kReject=chr(26)（0x1A）不是我们编的：create_ocr_class_mlp.html 原文写明"The rejection class is by convention
    // an additional symbol chr(26)"——拒识类别本来就是这个控制字符，不是空串，text 字段原样保留（不做静默过滤/丢弃），
    // 保真优先于好看：过滤掉会让"有字符被拒识"这个信息悄悄消失
    const QChar kReject(0x1A);
    const QString strExpectMlp = QStringLiteral("06") + kReject + QStringLiteral("49H") + kReject + QStringLiteral("0306") + kReject;
    CHECK(strTextMlp == strExpectMlp);
    const double dConfidenceMlp = table.scalar("识别.confidence")[0].toDouble();
    CHECK(dConfidenceMlp == doctest::Approx(0.437748).epsilon(0.001));
    CHECK(dConfidenceMlp > 0.0);
    CHECK(dConfidenceMlp <= 1.0);
    CHECK(table.scalar("识别.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("识别.overlay")).size() >= 1);

    // 20260905 ZJH .occ 分类器分支：同一张图换成 CNN 字体，证明 DoOcrMultiClassCnn 分支不是死代码。
    // CNN 用的是通用字体（非点阵专训），对本图的识别结果与 MLP 不同（部分分隔符被误判成字母而不是拒识），
    // 这恰好证明两条分支真的各自跑了各自的分类器，不是共用一份缓存结果
    ps.set("font", QStringLiteral("Universal_0-9A-Z_Rej.occ"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const double dCharCountCnn = table.scalar("识别.charCount")[0].toDouble();
    CHECK(dCharCountCnn == doctest::Approx(12.0));   // 分割逻辑与字体无关，字符数与 MLP 分支相同
    const QString strTextCnn = table.scalar("识别.text")[0].toString();
    // 20260905 ZJH 实测钉死：Universal_0-9A-Z_Rej.occ（通用 CNN，非点阵专训）在同一图上把其中 2 个分隔符误判成
    // 字母 N/W 而不是拒识，只剩 2 个拒识占位符（"06NW"+拒识+"H"+拒识+"0306W"，长度仍是 12）——与 MLP 的识别结果
    // 明显不同，证明两条分支真的各自跑了各自的分类器，不是共用一份缓存结果
    const QString strExpectCnn = QStringLiteral("06NW") + kReject + QStringLiteral("H") + kReject + QStringLiteral("0306W");
    CHECK(strTextCnn == strExpectCnn);
    const double dConfidenceCnn = table.scalar("识别.confidence")[0].toDouble();
    CHECK(dConfidenceCnn == doctest::Approx(0.316585).epsilon(0.001));
    CHECK(dConfidenceCnn > 0.0);
    CHECK(dConfidenceCnn <= 1.0);

    // 20260905 ZJH 切回 MLP 字体：后续窗口/比对文本/基准系用例都假定 DotPrint
    ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 字符数窗口收到 [1,1]：实际字符数 > 1，判不合格，状态仍 Ok
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(12.0));   // 个数没变，仍是 12，只是撞了上限
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 比对文本给一个必然不符的值：判不合格，但状态仍是 Ok
    ps.set("expectText", QStringLiteral("__绝不可能的识别文本__"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    ps.set("expectText", QString());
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
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(12.0));
    CHECK(table.scalar("识别.text")[0].toString() == strExpectMlp);
    CHECK(table.scalar("识别.ok")[0].toBool());

    // 20260905 ZJH 反过来：巨大平移把 ROI 推出图外——业务 NG（状态仍是 Ok），charCount/confidence 这里真正留 NaN
    // （没扫），与上面「空白图→charCount=0」的分支要分清：出图是「没扫」，扫了没找到是「扫了但没有」，语义不同
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("识别.charCount")[0].toDouble()));
    CHECK(std::isnan(table.scalar("识别.confidence")[0].toDouble()));
    CHECK(table.scalar("识别.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("识别.overlay")).size() >= 1);   // ROI 框仍照画，只是没有字符外接框

    // 20260905 ZJH 复位基准系与 ROI：后续空白图用例假定 identity
    ctx.hoBase.HomMat2dIdentity();
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    REQUIRE(pTool->applyParams(ps, &strErr));

    // 20260905 ZJH 空白图：分割不到字符 → charCount=0（真实值，两态之一）、confidence 留 NaN（没有字符可量，
    // "没有数据"而非"量出来是0"）、text 空、不通过，状态仍是 Ok（业务 NG 不是设备故障）。
    // ScaleImage(0.0, 255.0) 用 Mult=0 把 GenImageConst 留下的任意内容强制清成均匀灰度 255——落在默认
    // polarity=dark/threshold=128 的 [0,128] 分割区间之外，不管 GenImageConst 的原始填充值是什么都保证分割不到前景
    HImage blank; blank.GenImageConst("byte", 200, 200); blank = blank.ScaleImage(0.0, 255.0);
    table.setImage("图像源", "image", blank);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("识别.charCount")[0].toDouble() == doctest::Approx(0.0));
    CHECK(std::isnan(table.scalar("识别.confidence")[0].toDouble()));
    CHECK(table.scalar("识别.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("识别.ok")[0].toBool());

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
