// 20260904 ZJH 一维码：HALCON 自带 Code 128 示例图 → 至少读到 1 个码、码文非空、codeType 正确；
// 比对文本不符判 NG；空白图读不到码判 NG（状态仍 Ok）；无输入图 BadInput；load(save()) 恒等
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
#include <QRegularExpression>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadBarCode(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("BarCode"));
}
// 20260910 ZJH 修复轮 1（评审 Minor 1）：「单码图上下拼接成两码图」这套构造此前在本文件出现两次、逐字相同——
// 抽成 helper 避免两份手抄代码将来改一处忘改另一处（比如 nGap 取值、TileImagesOffset 的调用方式）。
// 返回值自带 Width()/Height()，调用方直接拿它们建 ROI，不用再各自重算一遍拼接后的尺寸
HImage makeTwoUpTiled(const HImage& img) {
    const Hlong nGap = 20;                      // 20260905 ZJH 静区间隔：防止两个符号的静区粘连
    const HImage twoUp = img.ConcatObj(img);     // ConcatObj 把两个对象接成一个 2 元素的图像元组
    HTuple htOffsetRow, htOffsetCol;
    htOffsetRow.Append(static_cast<Hlong>(0));
    htOffsetRow.Append(static_cast<Hlong>(img.Height() + nGap));   // 第二张图从「第一张高度+间隔」处起贴
    htOffsetCol.Append(static_cast<Hlong>(0));
    htOffsetCol.Append(static_cast<Hlong>(0));
    // 20260905 ZJH HALCON 偏差（实测确认，HImage.h 的 TileImagesOffset 签名本身不体现这条约束）：
    // Row1/Col1/Row2/Col2 传单元素 HTuple(-1) 想让它广播到两张图，报 HALCON error #1403「Wrong number
    // of values of control parameter 3」——tile_images_offset 不像大多数算子那样把标量参数自动广播到
    // 多个输入对象，长度必须与 Images 的对象数（这里是 2）一一对应，-1 仍是「整幅拷贝」的合法值，只是要填够两份
    HTuple htWhole; htWhole.Append(static_cast<Hlong>(-1)); htWhole.Append(static_cast<Hlong>(-1));
    const Hlong nTiledW = img.Width();
    const Hlong nTiledH = img.Height() * 2 + nGap;
    return twoUp.TileImagesOffset(htOffsetRow, htOffsetCol, htWhole, htWhole, htWhole, htWhole, nTiledW, nTiledH);
}
}
TEST_CASE("一维码: 示例图解码、比对文本、读不到码判 NG、无输入图 BadInput、load(save()) 恒等") {
    // 20260904 ZJH 示例图缺失要响亮地失败，不能静默跳过——静默跳过等于这条用例常年不跑却一直显示绿
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "BarCode");
    CHECK(pTool->category() == "追溯");
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Code 128"));
    ps.set("countMin", 1.0); ps.set("countMax", 1e9);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
    const QString strDecoded = table.scalar("读码.text")[0].toString();
    // 20260905 ZJH 测试强化（GREEN 之后钉死）：HALCON 自带 code12801.png 实测解码值固定是 "MVTec Software GmbH"，
    // 精确断言比非空断言更强——防的是「读成了别的码文」，非空断言只能防「完全没读到」
    CHECK(strDecoded == "MVTec Software GmbH");
    CHECK(table.scalar("读码.codeType")[0].toString() == "Code 128");
    CHECK(table.scalar("读码.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("读码.overlay")).size() >= 1);
    // 20260905 ZJH 修复轮 1（评审 Important）：codeType="auto" 时必须真的走 decoded_types 查询路径。
    // 上面几条 codeType=="Code 128" 断言全是在参数本身就是 "Code 128" 时跑的——就算实现退化成"原样回显参数值"
    // 也照样全绿，对 decoded_types 那条路径零区分力。这里专门把参数设成 "auto"，断言输出精确等于真实检出的
    // "Code 128"（不是回显参数值 "auto"），才是对这条路径有效的覆盖
    ps.set("codeType", QStringLiteral("auto"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    CHECK(table.scalar("读码.codeType")[0].toString() == "Code 128");
    // 20260905 ZJH 复位回显式码制："Code 128"：后续多码/基准系平移用例都假定这个值
    ps.set("codeType", QStringLiteral("Code 128"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260905 ZJH Ruling 28（评审前补，concern 1）：texts（全部码文）字段此前没有专门覆盖——示例图只有
    // 单码。用 TileImagesOffset 把同一张图上下拼接（留 20px 空白防止两个符号的静区粘连）造一张双码图，
    // 验证 count==2、texts 长度 2 且两条都是钉死的码文、countMax=1 时个数判定确实在起作用
    {
        const HImage tiled = makeTwoUpTiled(img);
        table.setImage("图像源", "image", tiled);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(tiled.Height() - 1)}, {"c2", static_cast<double>(tiled.Width() - 1)}});
        ps.set("countMin", 2.0); ps.set("countMax", 2.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
        const QVariantList lstTexts = table.scalar("读码.texts");
        REQUIRE(lstTexts.size() == 2);
        CHECK(lstTexts[0].toString() == "MVTec Software GmbH");
        CHECK(lstTexts[1].toString() == "MVTec Software GmbH");
        CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");   // 首个码文口径不变
        CHECK(table.scalar("读码.codeType")[0].toString() == "Code 128");
        CHECK(table.scalar("读码.ok")[0].toBool());
        // 20260905 ZJH 反向：countMax=1 时 count 仍是 2（个数没变），但撞上限判不合格——证明这条判定真的在起作用
        ps.set("countMax", 1.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
        CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
        // 20260905 ZJH 复位：table 换回单码图，ps 的 roi/countMin/countMax 换回后续用例假定的值，
        // 不然下面的基准系平移用例（算质心用的就是单码图上的符号轮廓）会跟着乱掉
        table.setImage("图像源", "image", img);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
        ps.set("countMin", 1.0); ps.set("countMax", 1e9);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);   // 复位后重新解一次单码图，保证后面读轮廓质心时状态正确
    }
    // 20260905 ZJH 基准系平移证明 hoBase 生效（继承 T1-T4 纪律；brief Step 2 给的字面用例没覆盖这条）：
    // 从刚解出的符号轮廓算出条码真实质心，构造一个故意偏移 (dOff,dOff) 的窄 ROI，
    // 再用同样 (dOff,dOff) 的平移基准系把它推回条码上——如果 hoBase 没真正落到 placeRoi() 里，
    // 这个偏移过的窄框覆盖不到条码，读不到码
    double dCenterRow = -1.0, dCenterCol = -1.0;
    double dMinRow = 1e18, dMaxRow = -1e18, dMinCol = 1e18, dMaxCol = -1e18;
    for (const OverlayItem& it : overlaysFromList(table.scalar("读码.overlay"))) {
        if (it.kind == OverlayKind::Polyline && it.color == OverlayColor::Ok && !it.pts.isEmpty()) {
            double dSumRow = 0.0, dSumCol = 0.0;
            for (const QPointF& pt : it.pts) { dSumRow += pt.y(); dSumCol += pt.x(); dMinRow = std::min(dMinRow, pt.y()); dMaxRow = std::max(dMaxRow, pt.y()); dMinCol = std::min(dMinCol, pt.x()); dMaxCol = std::max(dMaxCol, pt.x()); }
            dCenterRow = dSumRow / it.pts.size(); dCenterCol = dSumCol / it.pts.size();
            break;
        }
    }
    REQUIRE(dCenterRow >= 0.0);   // 20260905 ZJH 拿到条码轮廓质心才能继续，否则下面的平移用例无意义
    // 20260905 ZJH 窄框半径按实测轮廓包围盒 + 20px 余量算，不猜一个固定值——code12801.png 的条码本身
    // 是个扁长矩形（约 181x518px），猜小了窄框会漏，猜大了就失去「窄」的意义
    const double dHalfRow = (dMaxRow - dMinRow) * 0.5 + 20.0, dHalfCol = (dMaxCol - dMinCol) * 0.5 + 20.0;
    const double dOff = 300.0;
    ps.set("roi", QVariantMap{{"r1", dCenterRow - dOff - dHalfRow}, {"c1", dCenterCol - dOff - dHalfCol}, {"r2", dCenterRow - dOff + dHalfRow}, {"c2", dCenterCol - dOff + dHalfCol}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(dOff, dOff);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    CHECK(table.scalar("读码.ok")[0].toBool());
    // 20260905 ZJH 反过来：巨大平移把 ROI 推出图外——业务 NG（状态仍是 Ok），count 这里真正留 NaN（没扫），
    // 与下面「读不到码→count=0」的分支要分清：出图是「没扫」，读不到码是「扫了但没找到」，两种不同语义
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("读码.count")[0].toDouble()));
    CHECK(table.scalar("读码.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("读码.overlay")).size() >= 1);   // ROI 框仍照画，只是没有符号轮廓
    // 20260906 ZJH Minor 1：出图分支也要回填参数值——修复前 codeType 在这个分支落空串，与 DataCodeTool::run 里 strCodeType 初值
    // 「不管扫没扫都回填参数值」的口径不一致。codeType 参数此时是 "Code 128"（上面多码用例复位后最后一次
    // set 的值，本用例期间没再改过）
    CHECK(table.scalar("读码.codeType")[0].toString() == "Code 128");
    // 20260905 ZJH 复位基准系与 ROI：后续比对文本/空白图用例都假定 identity + 覆盖整幅
    ctx.hoBase.HomMat2dIdentity();
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260904 ZJH 比对文本给一个必然不符的值：判不合格，但状态仍是 Ok
    ps.set("expectText", QStringLiteral("__绝不可能的码文__"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    // 20260904 ZJH 空白图：读不到码 → count=0、text 空、不通过，状态仍是 Ok（业务 NG 不是设备故障）
    ps.set("expectText", QString());
    REQUIRE(pTool->applyParams(ps, &strErr));
    HImage blank; blank.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", blank);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK(table.scalar("读码.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "读码";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("BarCode");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260910 ZJH T2 P1 Task 6：多码制清单（codeTypes 覆盖单选 codeType）、types 输出（与 texts 按下标对应）、
// 未知码制名拒绝（且拒绝要等于一个字都没改）、stopAfterResultNum 提前停止（两码图只解出一个）、
// elementSizeMax/orientation/orientationTol/measThresh 四个新解码参数往返、老配方缺新键回落缺省
TEST_CASE("一维码 P1: 多码制清单、types 输出、未知码制拒绝、stopAfterResultNum、新参数往返") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    QString strErr;
    // 20260910 ZJH 多码制清单：逗号+空格都要认；EAN-13 陪跑（图上真实码制是 Code 128）证明清单不互相干扰，
    // types[0] 精确等于实际检出的码制（不是回显参数），与 texts[0] 按下标一一对应
    // 20260910 ZJH 修复轮 1（评审 Minor 2）：本用例全程没有显式 ps.set("codeType", ...)，此处 codeType
    // 缺省为 "auto"——「codeType 缺省 auto + 非空 codeTypes」这个组合已经被这一段顺带覆盖：codeTypeTuple()
    // 只要 codeTypeList() 非空就用清单，单选的 codeType 是什么值都不影响这条路径的结果
    ps.set("codeTypes", QStringLiteral("EAN-13, Code 128"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    // 20260910 ZJH 终审修复波 Minor：code12801.png 只有一个码，用精确断言而不是 >=1——防的是「多解出/少解出」
    // 都被 >= 放过去的问题，与本文件其它「count==N」断言的钉死风格一致
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    const QVariantList lstTypes = table.scalar("读码.types");
    REQUIRE(lstTypes.size() == 1);
    CHECK(lstTypes[0].toString() == "Code 128");
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    // 20260910 ZJH 未知码制名：applyParams 必须拒绝且文案指名是哪个词；拒绝要等于"一个字都没改"——
    // 紧接着用同一个 ctx 再跑一次 run，验证上一轮（"EAN-13, Code 128"）参数原样保留，没被半改
    ps.set("codeTypes", QStringLiteral("EAN-13, Foo"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("Foo")));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    // 20260910 ZJH 修复轮 1（评审 Important I1）：element_size_max < element_size_min 时 applyParams
    // 必须拒绝、文案要能看到两个具体数值；HALCON set_bar_code_param.html 原文写明这两个参数的一致性会被
    // 校验，不在这里挡住就会等到 run() 里才炸成 Failed（故障色），现场看到的是「莫名其妙的失败」而不是
    // 「参数填错了」。先清掉 ps 里上一步留下的无效 codeTypes="EAN-13, Foo"，隔离出只有这一条校验在起作用
    ps.set("codeTypes", QString());
    ps.set("elementSizeMin", 10.0);
    ps.set("elementSizeMax", 2.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("2")));
    CHECK(strErr.contains(QStringLiteral("10")));
    // 20260910 ZJH 拒绝要等于「一个字都没改」：紧接着再跑一次 run，验证上一轮（"EAN-13, Code 128"）
    // 的解码结果原样保留——如果 elementSizeMin/Max 被半改写进了成员，这里的 text 会跟着不对
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    // 20260910 ZJH 复位成一组合法值：下面两码拼接块与新参数往返块都要 applyParams 成功，
    // 不复位的话这里留在 ps 里的 10.0/2.0（max<min）会让后续所有 applyParams 跟着一起拒绝
    ps.set("elementSizeMin", 1.5); ps.set("elementSizeMax", 8.0);
    // 20260910 ZJH 提前停止：两码拼接图（手法与本文件上面的 texts 用例相同，已抽成 makeTwoUpTiled）+
    // stopAfterResultNum=1 → 视野里两个码只解出 1 个，证明 stop_after_result_num 真的下发生效，不是摆设
    {
        const HImage tiled = makeTwoUpTiled(img);
        table.setImage("图像源", "image", tiled);
        ps.set("codeTypes", QString());                  // 复位回单选：codeTypeList() 空转 codeType()
        ps.set("codeType", QStringLiteral("Code 128"));  // 与本文件既有两码用例同一口径，避免 auto 检出顺序引入不确定性
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(tiled.Height() - 1)}, {"c2", static_cast<double>(tiled.Width() - 1)}});
        ps.set("countMin", 0.0); ps.set("countMax", 1e9);
        ps.set("stopAfterResultNum", 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
        table.setImage("图像源", "image", img);           // 复位回单码图，后续用例假定这张图
    }
    // 20260910 ZJH 新参数往返：elementSizeMax/orientationTol/measThresh 改非默认值后单码图仍能正常解出，
    // 且 save()/load() 逐位一致
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeTypes", QString());
    ps.set("stopAfterResultNum", 1);
    ps.set("elementSizeMax", 12.0);
    ps.set("orientationTol", 45.0);
    ps.set("measThresh", 0.1);
    ps.set("countMin", 1.0); ps.set("countMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("elementSizeMax").toDouble() == doctest::Approx(12.0));
    CHECK(o.value("orientation").toDouble() == doctest::Approx(0.0));
    CHECK(o.value("orientationTol").toDouble() == doctest::Approx(45.0));
    CHECK(o.value("measThresh").toDouble() == doctest::Approx(0.1));
    CHECK(o.value("stopAfterResultNum").toInt() == 1);
    CHECK(o.value("codeTypes").toString().isEmpty());
    std::unique_ptr<ITool> pOther = registry.create("BarCode");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    // 20260910 ZJH 老配方兼容：JSON 删掉六个新键（模拟老配方）后 load，新键必须落回 specs() 缺省值——
    // 这些缺省与 HALCON 自身缺省一致（elementSizeMax=8.0/orientation=0/orientationTol=90/measThresh=0.05），
    // stopAfterResultNum=0 不下发，老配方的解码结果逐位不变
    QJsonObject oOld = o;
    oOld.remove(QStringLiteral("elementSizeMax")); oOld.remove(QStringLiteral("orientation"));
    oOld.remove(QStringLiteral("orientationTol")); oOld.remove(QStringLiteral("measThresh"));
    oOld.remove(QStringLiteral("stopAfterResultNum")); oOld.remove(QStringLiteral("codeTypes"));
    std::unique_ptr<ITool> pOld = registry.create("BarCode");
    pOld->load(oOld);
    QJsonObject oOldSaved; pOld->save(oOldSaved);
    CHECK(oOldSaved.value("elementSizeMax").toDouble() == doctest::Approx(8.0));
    CHECK(oOldSaved.value("orientation").toDouble() == doctest::Approx(0.0));
    CHECK(oOldSaved.value("orientationTol").toDouble() == doctest::Approx(90.0));
    CHECK(oOldSaved.value("measThresh").toDouble() == doctest::Approx(0.05));
    CHECK(oOldSaved.value("stopAfterResultNum").toInt() == 0);
    CHECK(oOldSaved.value("codeTypes").toString().isEmpty());
}
// 20260912 ZJH A1-T2：两条下发口径的缺陷，都只在**同一个模型句柄被连续复用**时才现形——句柄缓存在成员里
// 不重建（BarCodeTool.cpp 的 m_bModelReady），参数每轮往同一个句柄上写，于是「这一轮没写的键」保持上一轮的值。
//   ① stopAfterResultNum 从 N 改回 0（本项目的「不限」哨兵）时原实现**不下发**，模型永久停在 N。
//      官方文档 set_bar_code_param.html 原文：「Number of successfully decoded bar codes after which the
//      decoding will stop. If this parameter is not set (has a value of 0), all bar code candidates are
//      decoded.」——0 本来就是 HALCON 自己的「解全部」取值，与本项目哨兵**恰好同义**，无条件下发即可，
//      不存在「猜字面 0 在 HALCON 内部如何解释」的问题（原注释当时的顾虑）。
//   ② element_size_min / element_size_max 分两次调用下发。同一文档的 Attention 段原文：「the consistency
//      of the parameters 'element_size_min' and 'element_size_max' is verified. Both parameters should be
//      set in the same call.」把新的 min 单独写进一个 max 还停在旧值的模型里，中间那一瞬是 min > max 的
//      非法组合。参数层的 min≤max 跨键校验（本文件上一条用例已覆盖）挡不住它——那校验比的是**新的一对**，
//      而这里撞的是「新 min 对旧 max」。
// 判据都走可观测的解码行为，不去断言 HALCON 内部状态
TEST_CASE("一维码 A1: stopAfterResultNum 改回不限要生效、element_size 两键同一次下发") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    const HImage tiled = makeTwoUpTiled(img);   // 上下两个 Code 128，共 2 个可解码符号
    ResultTable table;
    table.setImage("图像源", "image", tiled);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(tiled.Height() - 1)}, {"c2", static_cast<double>(tiled.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Code 128"));
    ps.set("countMin", 0.0); ps.set("countMax", 1e9);
    QString strErr;

    // ---- ① 不限 → 限 1 → 再改回不限 ----
    // 先在「不限」下确认这张图确实有两个码（基准读数，后面两步都拿它比）
    ps.set("stopAfterResultNum", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
    // 限 1：只解出一个（这一步原实现就是对的，它会下发）
    ps.set("stopAfterResultNum", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    // 改回不限：**必须**重新解出两个。原实现在这里不下发任何值，同一个模型句柄仍停在 1，
    // 现场表现是「把提前停止关掉了，可读到的码数一直少一个，重启软件才恢复」
    ps.set("stopAfterResultNum", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));

    // ---- ② 新 min 高过旧 max ----
    // 当前模型里的一对是缺省 [1.5, 8.0]。整体上移到 [10, 20]：**这一对本身完全合法**（min ≤ max），
    // 参数层不会拒绝；分两次下发时先写进去的 min=10 会与还停在 8.0 的旧 max 组成非法组合。
    // 判据取「节点不因此变成 Failed（故障色）」——参数合法就不该出现设备故障，读不到码是业务结果
    ps.set("elementSizeMin", 10.0);
    ps.set("elementSizeMax", 20.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 再整体移回来，确认句柄没被这一轮搞坏：回到缺省区间应当又能读出两个码
    ps.set("elementSizeMin", 1.5);
    ps.set("elementSizeMax", 8.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
}

// 20260913 ZJH M6d / A-27 三组用例。
//
// 分级那一组的判别力自证：只断言「评出来 3.2 分」说明不了什么——任何返回常数的实现都能过。
// 必须证明**它跟着印刷质量走**：同一张码图把对比度压掉（ScaleImage 把动态范围压到三成），
// 符号对比度这一项必然掉档，总评必须跟着掉。这正是 ISO 15416 里 Symbol Contrast 量的东西。
TEST_CASE("一维码: M6d 码制补齐——GS1-128 与 MSI 用示例图真的读得出来") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    QString strErr;
    // 20260913 ZJH 两个码制都是本轮新加的（原来的 8 项枚举里没有），各自用 HALCON 自带示例图验一次。
    // 挑这两个是因为它们代表两类：GS1-128 是 Code 128 的 GS1 应用标识子集（名字里带横杠与数字，
    // 最容易抄错），MSI 是独立码制。**码制名必须与 HALCON 逐字一致**，错一个空格就是「未知码制」
    struct Case { const char* szDir; const char* szFile; const char* szType; };
    const Case cases[] = {
        {"gs1_128", "gs1_128_generated_01.png", "GS1-128"},
        {"msi", "msi_01.png", "MSI"},
    };
    for (const Case& c : cases) {
        const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/%1/%2")
                                             .arg(QLatin1String(c.szDir), QLatin1String(c.szFile)));
        REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
        HImage img; img.ReadImage(strImg.toStdString().c_str());
        ResultTable table;
        table.setImage("图像源", "image", img);
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "读码";
        ParamSet ps;
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                                  {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
        ps.set("codeType", QString::fromLatin1(c.szType));
        ps.set("timeoutMs", 2000);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        INFO(c.szType << " 读到 " << table.scalar("读码.count")[0].toDouble() << " 个，码文 "
                      << table.scalar("读码.text")[0].toString().toStdString());
        CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
        CHECK_FALSE(table.scalar("读码.text")[0].toString().isEmpty());
        CHECK(table.scalar("读码.codeType")[0].toString() == QString::fromLatin1(c.szType));
    }
    // 未知码制仍然要被参数层挡住（补齐枚举不等于放开自由文本）
    ParamSet psBad;
    psBad.set("codeTypes", QStringLiteral("Code 128, 不存在的码制"));
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("未知码制")));
}

TEST_CASE("一维码: M6d ISO 15416 分级——缺省关；打开后等级跟着印刷质量走") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Code 128"));
    ps.set("timeoutMs", 2000);

    auto runWith = [&](const HImage& im, ResultTable& tab) {
        tab.setImage("图像源", "image", im);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = "读码";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    };

    // ---- 缺省关：等级是 NaN，分项表为空，检查项里没有「质量等级」这一条 ----
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tOff; runWith(img, tOff);
    REQUIRE(tOff.scalar("读码.count")[0].toDouble() >= 1.0);
    CHECK(std::isnan(tOff.scalar("读码.grade")[0].toDouble()));
    CHECK(tOff.scalar("读码.gradeDetail").isEmpty());
    const QVector<CheckItem> itemsOff = checkItemsFromList(tOff.scalar("读码.items"));
    for (const CheckItem& it : itemsOff) CHECK(it.strName != QStringLiteral("质量等级"));

    // ---- 打开：等级落在 0–4，分项名与分项得分等长且非空 ----
    ps.set("gradeIso15416", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tOn; runWith(img, tOn);
    const double dGradeGood = tOn.scalar("读码.grade")[0].toDouble();
    INFO("原图等级 " << dGradeGood);
    REQUIRE_FALSE(std::isnan(dGradeGood));
    CHECK(dGradeGood >= 0.0);
    CHECK(dGradeGood <= 4.0);
    const QVariantList lstLabels = tOn.scalar("读码.gradeLabels");
    const QVariantList lstDetail = tOn.scalar("读码.gradeDetail");
    REQUIRE(lstLabels.size() >= 2);
    CHECK(lstDetail.size() == lstLabels.size());
    // 分项第一元恒为总评（HALCON 文档明说），与 grade 必须一致——这一条钉住「取的是同一个符号」
    CHECK(lstDetail[0].toDouble() == doctest::Approx(dGradeGood));
    const QVector<CheckItem> itemsOn = checkItemsFromList(tOn.scalar("读码.items"));
    bool bHasGrade = false;
    for (const CheckItem& it : itemsOn) if (it.strName == QStringLiteral("质量等级")) bHasGrade = true;
    CHECK(bHasGrade);

    // ---- 判别力自证：把对比度压到三成，符号对比度必然掉档，总评必须跟着掉 ----
    // 只断言「评出来一个数」说不明问题：返回常数的实现也能过上面那几条
    const HImage imgLowContrast = img.ScaleImage(0.3, 90.0);
    ResultTable tLow; runWith(imgLowContrast, tLow);
    const double dGradeLow = tLow.scalar("读码.grade")[0].toDouble();
    INFO("原图等级 " << dGradeGood << "，压对比度后 " << dGradeLow
                     << "（读到 " << tLow.scalar("读码.count")[0].toDouble() << " 个）");
    REQUIRE(tLow.scalar("读码.count")[0].toDouble() >= 1.0);   // 还得读得出来，否则比的不是同一件事
    REQUIRE_FALSE(std::isnan(dGradeLow));
    CHECK(dGradeLow < dGradeGood);

    // ---- 等级下限判定：挂 4.5（不可能达到）必判 NG ----
    ps.set("gradeMin", 4.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tNg; runWith(img, tNg);
    CHECK_FALSE(tNg.scalar("读码.ok")[0].toBool());

    // ---- 关回去：persistence 必须被显式写 0，等级回到 NaN ----
    ps.set("gradeIso15416", false); ps.set("gradeMin", -1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tBack; runWith(img, tBack);
    CHECK(std::isnan(tBack.scalar("读码.grade")[0].toDouble()));
    CHECK(tBack.scalar("读码.ok")[0].toBool());
}

TEST_CASE("一维码: M6d 码文正则——整串匹配、非法正则在参数层就拒、留空不出检查项") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Code 128"));
    ps.set("timeoutMs", 2000);
    auto runWith = [&](ResultTable& tab) {
        tab.setImage("图像源", "image", img);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = "读码";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    };
    // 先把真实码文拿到手，再据它构造「一定匹配」与「一定不匹配」两条正则——
    // 写死期望码文会让用例绑死在某一版示例图上
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t0; runWith(t0);
    const QString strText = t0.scalar("读码.text")[0].toString();
    REQUIRE_FALSE(strText.isEmpty());
    INFO("示例图码文 " << strText.toStdString());
    // 留空时不出检查项
    for (const CheckItem& it : checkItemsFromList(t0.scalar("读码.items"))) CHECK(it.strName != QStringLiteral("码文正则"));

    // 匹配：整串都是可打印字符
    ps.set("pattern", QStringLiteral("[ -~]+"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tOk; runWith(tOk);
    CHECK(tOk.scalar("读码.ok")[0].toBool());
    bool bHasPat = false;
    for (const CheckItem& it : checkItemsFromList(tOk.scalar("读码.items"))) if (it.strName == QStringLiteral("码文正则")) bHasPat = true;
    CHECK(bHasPat);

    // **整串匹配不是找子串**：只写码文的第一个字符，找子串会通过，整串匹配必须不通过。
    // 这一条就是 AnchoredMatchOption + capturedLength 那两行的判据
    ps.set("pattern", QRegularExpression::escape(strText.left(1)));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tSub; runWith(tSub);
    INFO("只写首字符做正则，整串匹配必须判不过");
    CHECK_FALSE(tSub.scalar("读码.ok")[0].toBool());

    // 全串转义后必然匹配
    ps.set("pattern", QRegularExpression::escape(strText));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tFull; runWith(tFull);
    CHECK(tFull.scalar("读码.ok")[0].toBool());

    // 非法正则在**参数层**就被拒（不是留到 run() 里静默永不匹配）
    ps.set("pattern", QStringLiteral("[A-Z"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("正则")));

    // JSON 往返带上四个新键
    ps.set("pattern", QStringLiteral("[ -~]+"));
    ps.set("gradeIso15416", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("pattern").toString() == QStringLiteral("[ -~]+"));
    CHECK(o.value("gradeIso15416").toBool());
    CHECK(o.value("reflectanceRef").toInt() == 255);
}
