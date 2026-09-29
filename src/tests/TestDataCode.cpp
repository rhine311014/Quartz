// 20260905 ZJH 二维码：HALCON 自带 Data Matrix ECC 200 示例图 → 至少读到 1 个码、码文非空、codeType 正确；
// 比对文本不符判 NG；空白图读不到码判 NG（状态仍 Ok）；无输入图 BadInput；load(save()) 恒等；
// 额外覆盖任务 6 独有的核心行为：codeType 切到 QR Code 再切回 Data Matrix ECC 200 必须重建句柄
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
std::unique_ptr<ITool> loadDataCode(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DataCode"));
}
}
TEST_CASE("二维码: 示例图解码、比对文本、读不到码判 NG、无输入图 BadInput、load(save()) 恒等") {
    // 20260905 ZJH 示例图缺失要响亮地失败，不能静默跳过——静默跳过等于这条用例常年不跑却一直显示绿
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_cpu_001.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "DataCode");
    CHECK(pTool->category() == "追溯");
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("countMin", 1.0); ps.set("countMax", 1e9);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
    const QString strDecoded = table.scalar("读码.text")[0].toString();
    // 20260905 ZJH 精确断言比非空断言更强——防的是「读成了别的码文」，非空断言只能防「完全没读到」。
    // 实测 HALCON 自带 ecc200_cpu_001.png 解码值固定是 "T249A601\r\n1082"（字符码 84,50,52,57,65,54,48,49,13,10,
    // 49,48,56,50——中间是一个 CR+LF，不是普通空格，Step 6 跑通后钉死）
    CHECK(strDecoded == "T249A601\r\n1082");
    CHECK(table.scalar("读码.codeType")[0].toString() == "Data Matrix ECC 200");
    CHECK(table.scalar("读码.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("读码.overlay")).size() >= 1);
    // 20260910 ZJH 终审修复波 Minor：极性中文描述订正——dark_on_light=浅底深码（深色码在浅底上）、light_on_dark=深底浅码，原注释两个词写反了，只改文字不改断言
    // 20260905 ZJH 评审前补（Ruling 30）：反相图验证 polarity 真的被下发。示例图本身是浅底深码，polarity="any"
    // 与 "dark_on_light" 在它上面结果一样，测不出 brief 缺陷①（polarity="any" 时跳过下发 SetDataCode2dParam）
    // 的修复。把图反相（HImage::InvertImage，无参成员函数，HImage.h 确认返回 HImage）变成深底浅码，"any"/
    // "light_on_dark" 应该仍读得到、"dark_on_light"（浅底深码专用）应该读不到——这才是对该修复有区分力的用例：
    // 若实现退化回「any 时跳过下发」，standard 档隐式默认恰好是 dark_on_light，"any" 这一步会被悄悄当成
    // dark_on_light 下发，在反相图上读不到码，下面 count>=1 的断言就会失败
    {
        const HImage imgInv = img.InvertImage();
        table.setImage("图像源", "image", imgInv);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(imgInv.Height() - 1)}, {"c2", static_cast<double>(imgInv.Width() - 1)}});
        ps.set("polarity", QStringLiteral("any"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
        CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");   // 反相不改码文内容，钉死值不变
        CHECK(table.scalar("读码.ok")[0].toBool());
        // 20260905 ZJH 浅底深码模式在深底浅码图上必须读不到——直接证明 polarity 真的下发且生效，不是摆设参数
        ps.set("polarity", QStringLiteral("dark_on_light"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
        CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
        // 20260905 ZJH 正向确认取值名对：light_on_dark 是深底浅码专用，在反相图上应该读得到
        ps.set("polarity", QStringLiteral("light_on_dark"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
        // 20260905 ZJH 复位：polarity 回到参数默认值 any、table 换回正相原图、roi 换回覆盖整幅，
        // 不然后续类型切换/多码用例会跟着乱掉
        ps.set("polarity", QStringLiteral("any"));
        table.setImage("图像源", "image", img);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);   // 复位后重新解一次原图，保证后续用例状态正确
    }
    // 20260905 ZJH 本任务独有的核心用例：create_data_code_2d_model 的类型是建模时定死的，运行时换不了。
    // 把类型切到 QR Code 再切回来，都必须能正常工作——句柄没重建的话第二次会拿着 QR 模型去读 DataMatrix，
    // 表现为「参数改回去了但就是读不出来」，是最难查的一类现场问题
    ps.set("codeType", QStringLiteral("QR Code"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));   // DataMatrix 图上读不到 QR
    CHECK(table.scalar("读码.codeType")[0].toString() == "QR Code");           // 没有 auto，codeType 直接回显参数
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);                    // 切回来必须又能读到
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
    CHECK(table.scalar("读码.codeType")[0].toString() == "Data Matrix ECC 200");
    // 20260905 ZJH texts（全部码文）字段专门覆盖：用 TileImagesOffset 把同一张图上下拼接（留 20px 空白防止两个
    // 符号的静区粘连）造一张双码图，验证 count==2、texts 长度 2 且两条都是钉死的码文、countMax=1 时个数判定确实在起作用
    {
        const Hlong nGap = 20;
        const HImage twoUp = img.ConcatObj(img);   // 20260905 ZJH ConcatObj 把两个对象接成一个 2 元素的图像元组
        HTuple htOffsetRow, htOffsetCol;
        htOffsetRow.Append(static_cast<Hlong>(0));
        htOffsetRow.Append(static_cast<Hlong>(img.Height() + nGap));   // 第二张图从「第一张高度+间隔」处起贴
        htOffsetCol.Append(static_cast<Hlong>(0));
        htOffsetCol.Append(static_cast<Hlong>(0));
        // 20260905 ZJH HALCON 偏差（实测确认，与 TestBarCode.cpp 同一坑，HImage.h 的 TileImagesOffset 签名本身不体现
        // 这条约束）：Row1/Col1/Row2/Col2 传单元素 HTuple(-1) 想让它广播到两张图，报 HALCON error #1403「Wrong number
        // of values of control parameter 3」——tile_images_offset 不像大多数算子那样把标量参数自动广播到多个输入对象，
        // 长度必须与 Images 的对象数（这里是 2）一一对应，-1 仍是「整幅拷贝」的合法值，只是要填够两份
        HTuple htWhole; htWhole.Append(static_cast<Hlong>(-1)); htWhole.Append(static_cast<Hlong>(-1));
        const Hlong nTiledW = img.Width();
        const Hlong nTiledH = img.Height() * 2 + nGap;
        const HImage tiled = twoUp.TileImagesOffset(htOffsetRow, htOffsetCol, htWhole, htWhole, htWhole, htWhole, nTiledW, nTiledH);
        table.setImage("图像源", "image", tiled);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(nTiledH - 1)}, {"c2", static_cast<double>(nTiledW - 1)}});
        ps.set("countMin", 2.0); ps.set("countMax", 2.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
        const QVariantList lstTexts = table.scalar("读码.texts");
        REQUIRE(lstTexts.size() == 2);
        CHECK(lstTexts[0].toString() == "T249A601\r\n1082");
        CHECK(lstTexts[1].toString() == "T249A601\r\n1082");
        CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");   // 首个码文口径不变
        CHECK(table.scalar("读码.codeType")[0].toString() == "Data Matrix ECC 200");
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
    // 20260905 ZJH 基准系平移证明 hoBase 生效（继承 T1-T4 纪律；brief Step 2 给的字面用例没覆盖这条，不强制旋转）：
    // 从刚解出的符号轮廓算出符号真实质心，构造一个故意偏移 (dOff,dOff) 的窄 ROI，
    // 再用同样 (dOff,dOff) 的平移基准系把它推回符号上——如果 hoBase 没真正落到 placeRoi() 里，
    // 这个偏移过的窄框覆盖不到符号，读不到码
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
    REQUIRE(dCenterRow >= 0.0);   // 20260905 ZJH 拿到符号轮廓质心才能继续，否则下面的平移用例无意义
    // 20260905 ZJH 窄框半径按实测轮廓包围盒 + 20px 余量算，不猜一个固定值
    const double dHalfRow = (dMaxRow - dMinRow) * 0.5 + 20.0, dHalfCol = (dMaxCol - dMinCol) * 0.5 + 20.0;
    const double dOff = 300.0;
    ps.set("roi", QVariantMap{{"r1", dCenterRow - dOff - dHalfRow}, {"c1", dCenterCol - dOff - dHalfCol}, {"r2", dCenterRow - dOff + dHalfRow}, {"c2", dCenterCol - dOff + dHalfCol}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(dOff, dOff);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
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
    // 20260905 ZJH 复位基准系与 ROI：后续比对文本/空白图用例都假定 identity + 覆盖整幅
    ctx.hoBase.HomMat2dIdentity();
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260905 ZJH 比对文本给一个必然不符的值：判不合格，但状态仍是 Ok
    ps.set("expectText", QStringLiteral("__绝不可能的码文__"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    // 20260905 ZJH 空白图：读不到码 → count=0、text 空、不通过，状态仍是 Ok（业务 NG 不是设备故障）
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
    // 20260905 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "读码";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("DataCode");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260910 ZJH T2 P1 Task 7：二维码提前停止 / 模块尺寸 / 符号尺寸 / 对比度 / 对比度容差 / 形变容差。
// 全部八个新键的缺省都是「不下发」（Int=0、Enum="preset"），所以第一段先钉死「老配方行为不变」；
// 后面每个键都配一条**有区分力**的用例（把限值调到符号真实尺寸之外必须读不到），只断言 applyParams 返回 true
// 等于什么都没测——参数下没下发看不出来。适用码制按本机 26.05 文档 set_data_code_2d_param.html 的分组标题：
//   module_size_min/max          → All 2D code types except PDF417
//   symbol_size_min/max          → DM ECC200 / QR / Micro QR / Aztec（PDF417 用的是 symbol_cols/rows_*，没有这两个键）
//   contrast_min                 → All 2D code types **except** Data Matrix ECC 200, QR Code, Micro QR Code, and DotCode
//   contrast_tolerance           → Data Matrix ECC 200, Micro QR Code, and QR Code
//   deformation_tolerance        → Data Matrix ECC 200 **and** QR Code（不是 QR 专属！brief 的假设与文档不符）
// 实测钉死值（本文件 Step 2 探针跑出来的，不是猜的）：ecc200_cpu_001.png 模块 ≈5.09px、符号 18×18；
// qr_generated.png 模块 ≈12.11px、符号 29×29（version 3）
TEST_CASE("二维码 P1: 提前停止/模块尺寸/符号尺寸/对比度容差/形变容差下发生效、码制不支持时拒绝、跨键校验、往返") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_cpu_001.png"));
    const QString strQrImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/qrcode/qr_generated.png"));
    // 20260910 ZJH 两张例图缺失都要响亮地失败（与本文件既有用例同一纪律）：静默跳过等于这条用例常年显示绿
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    REQUIRE_MESSAGE(QFileInfo::exists(strQrImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strQrImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("countMin", 1.0); ps.set("countMax", 1e9);
    QString strErr;
    // 20260910 ZJH A) 老配方兼容：八个新键一个都不给，ParamSet::validate 会填 specs() 的缺省（0/preset），
    // 实现必须一个都不下发，解码结果与 Task 6 完全一致——这条是「新参数不许改变老行为」的地基
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
    // 20260910 ZJH B) DM ECC200 支持的六个键一起下发，仍必须解得出来：module 2..30 把实测 5.09px 包在里面；
    // symbol 10..144 是 DM 的合法方形尺寸（偶数，见文档 symbol_shape 限制表 cols/rows ≥10、≤144），把实测 18×18 包在里面
    ps.set("stopAfterResultNum", 1);
    ps.set("moduleSizeMin", 2); ps.set("moduleSizeMax", 30);
    ps.set("symbolSizeMin", 10); ps.set("symbolSizeMax", 144);
    ps.set("contrastTolerance", QStringLiteral("any"));
    ps.set("deformationTolerance", QStringLiteral("curved"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
    // 20260910 ZJH C) module_size_min 真的下发（有区分力）：实测模块 ≈5.09px，下限抬到 20 就必须读不到。
    // 探针实测的两条边界，写在这里省得后人再踩：① module_size_max 是**软上限**——压到 3（远小于实测 5.09）
    // 仍能读出来，用它做区分力用例会假绿；压到 2 则直接被 HALCON 以 #8835 Invalid module size 拒掉
    // （它小于 standard 档 module_size_min 的隐式默认 6）。② module_size_min 也不是硬门限，8/12 都还读得出来，
    // 要拉到 20 才真的搜不到。所以「证明参数确实下发」只能用 min 侧且要拉够开
    ps.set("moduleSizeMin", 20);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
    ps.set("moduleSizeMin", 2);                                   // 复位：后续用例假定模块尺寸区间够宽
    // 20260910 ZJH D) symbol_size_min 真的下发：实测符号 18×18，下限抬到 20（DM 合法偶数尺寸）就必须读不到
    ps.set("symbolSizeMin", 20);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
    ps.set("symbolSizeMin", 10);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));   // 放回去必须又能读到
    // 20260910 ZJH E) stopAfterResultNum 真的下发：双码图上 0（不限，内部沿用 1000）应读到 2 个、1 应只读到 1 个。
    // 单码图测不出这条——find_data_code_2d 不给 stop_after_result_num 时本来就是「解出 1 个即停」，
    // 必须造一张双码图才有区分力（拼接手法与本文件既有 texts 用例同款）
    {
        const Hlong nGap = 20;
        const HImage twoUp = img.ConcatObj(img);
        HTuple htOffsetRow, htOffsetCol;
        htOffsetRow.Append(static_cast<Hlong>(0));
        htOffsetRow.Append(static_cast<Hlong>(img.Height() + nGap));
        htOffsetCol.Append(static_cast<Hlong>(0));
        htOffsetCol.Append(static_cast<Hlong>(0));
        // 20260910 ZJH tile_images_offset 不广播标量：Row1/Col1/Row2/Col2 的长度必须与输入对象数一致（本文件既有注释同款坑）
        HTuple htWhole; htWhole.Append(static_cast<Hlong>(-1)); htWhole.Append(static_cast<Hlong>(-1));
        const Hlong nTiledW = img.Width();
        const Hlong nTiledH = img.Height() * 2 + nGap;
        const HImage tiled = twoUp.TileImagesOffset(htOffsetRow, htOffsetCol, htWhole, htWhole, htWhole, htWhole, nTiledW, nTiledH);
        table.setImage("图像源", "image", tiled);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(nTiledH - 1)}, {"c2", static_cast<double>(nTiledW - 1)}});
        ps.set("countMin", 1.0); ps.set("countMax", 1e9);         // 个数判定放开，本段只看物理计数
        ps.set("stopAfterResultNum", 0);                          // 0=不限：两个都要读到
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(2.0));
        CHECK(table.scalar("读码.texts").size() == 2);
        ps.set("stopAfterResultNum", 1);                          // 1=解出 1 个即停
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
        CHECK(table.scalar("读码.texts").size() == 1);
        // 20260910 ZJH F) 跨键校验必须在写成员**之前**拒绝（与 BarCodeParams/CaliperParams 同一纪律）：
        // max<min 会让 SetDataCode2dParam 或 FindDataCode2d 在别的地方莫名其妙地失败，现场看到的是一次
        // 说不清原因的 NG。这里当场拒绝并点名，且拒绝后 run() 的行为必须完全等于上一次被接受的那套参数
        ps.set("moduleSizeMin", 10); ps.set("moduleSizeMax", 5);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("module_size")));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));   // 仍是上一次的 stopAfterResultNum=1
        ps.set("moduleSizeMin", 2); ps.set("moduleSizeMax", 30);
        ps.set("symbolSizeMin", 100); ps.set("symbolSizeMax", 20);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("symbol_size")));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
        ps.set("symbolSizeMin", 10); ps.set("symbolSizeMax", 144);
        // 20260910 ZJH 复位到单码图：后面的「码制不支持」用例要靠「拒绝后仍能读到原来那个码」证明成员没被改
        table.setImage("图像源", "image", img);
        ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    }
    // 20260910 ZJH G1) 码制不支持 → applyParams 拒绝并点名参数与码制：contrast_min 的适用码制是
    // 「All 2D code types except Data Matrix ECC 200, QR Code, Micro QR Code, and DotCode」，
    // 对 DM ECC200 下发实测抛 HALCON error #8831 Unknown parameter name。不接住的话现场看到的是一次 Failed（故障色），
    // 而真正的原因是参数填在了不支持它的码制上
    ps.set("contrastMin", 5);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("contrast_min")));
    CHECK(strErr.contains(QStringLiteral("Data Matrix ECC 200")));
    // 20260910 ZJH 拒绝 = 一个字都没改：紧接着 run() 必须仍按上一次被接受的参数正常解码
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
    ps.set("contrastMin", 0);
    // 20260910 ZJH G2) deformation_tolerance 的适用码制是「Data Matrix ECC 200 and QR Code」——**不是** QR 专属
    // （brief 的假设与本机 26.05 文档不符，取值也不是 'high' 而是 'low'/'curved'，实测 'high' 抛 #8857）。
    // 拿真正不支持它的 Micro QR Code 来证明拒绝路径。注意先把 symbolSize 收回 0：Micro QR 的合法符号尺寸是
    // [11..17]，10/144 会先一步在 symbol_size 上被拒，错误信息就点不到 deformation_tolerance 头上了
    ps.set("symbolSizeMin", 0); ps.set("symbolSizeMax", 0);
    ps.set("codeType", QStringLiteral("Micro QR Code"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("deformation_tolerance")));
    CHECK(strErr.contains(QStringLiteral("Micro QR Code")));
    // 20260910 ZJH 关键：码制这种「必须重建模型」的键被拒绝后，工具仍必须停在旧码制上正常工作
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    CHECK(table.scalar("读码.codeType")[0].toString() == "Data Matrix ECC 200");
    // 20260910 ZJH H) QR 例图：换码制 + QR 自己的合法符号尺寸区间 [21..177]（DM 的 10/144 在 QR 上非法），
    // 形变容差 curved 在 QR 上同样支持，六个键一起下发仍必须解得出来
    HImage qrImg; qrImg.ReadImage(strQrImg.toStdString().c_str());
    table.setImage("图像源", "image", qrImg);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(qrImg.Height() - 1)}, {"c2", static_cast<double>(qrImg.Width() - 1)}});
    ps.set("codeType", QStringLiteral("QR Code"));
    ps.set("symbolSizeMin", 21); ps.set("symbolSizeMax", 177);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(1.0));
    CHECK(table.scalar("读码.codeType")[0].toString() == "QR Code");
    // 20260910 ZJH 实测钉死（与本文件 ecc200 码文同一纪律）：qr_generated.png 解出来就是这个串，
    // 精确断言能防住「读成了别的码文」，非空断言只能防住「完全没读到」
    CHECK(table.scalar("读码.text")[0].toString() == "MVTec Software GmbH");
    // 20260910 ZJH I) 往返：八个新键都要落盘，load(save()) 恒等
    QJsonObject o; pTool->save(o);
    CHECK(o.value(QStringLiteral("stopAfterResultNum")).toInt() == 1);
    CHECK(o.value(QStringLiteral("moduleSizeMin")).toInt() == 2);
    CHECK(o.value(QStringLiteral("moduleSizeMax")).toInt() == 30);
    CHECK(o.value(QStringLiteral("symbolSizeMin")).toInt() == 21);
    CHECK(o.value(QStringLiteral("symbolSizeMax")).toInt() == 177);
    CHECK(o.value(QStringLiteral("contrastMin")).toInt() == 0);
    CHECK(o.value(QStringLiteral("contrastTolerance")).toString() == "any");
    CHECK(o.value(QStringLiteral("deformationTolerance")).toString() == "curved");
    std::unique_ptr<ITool> pOther = registry.create("DataCode");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    // 20260910 ZJH J) 老配方缺键回落缺省：把八个新键从 JSON 里删掉再 load，必须落回 0/preset（=不下发）
    QJsonObject oOld = o;
    for (const char* szKey : {"stopAfterResultNum", "moduleSizeMin", "moduleSizeMax", "symbolSizeMin",
                              "symbolSizeMax", "contrastMin", "contrastTolerance", "deformationTolerance"}) {
        oOld.remove(QLatin1String(szKey));
    }
    std::unique_ptr<ITool> pOld = registry.create("DataCode");
    pOld->load(oOld);
    QJsonObject o3; pOld->save(o3);
    CHECK(o3.value(QStringLiteral("stopAfterResultNum")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("moduleSizeMin")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("moduleSizeMax")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("symbolSizeMin")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("symbolSizeMax")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("contrastMin")).toInt() == 0);
    CHECK(o3.value(QStringLiteral("contrastTolerance")).toString() == "preset");
    CHECK(o3.value(QStringLiteral("deformationTolerance")).toString() == "preset");
}

// 20260913 ZJH M6d / A-28 三组用例。
//
// 多类型判别那一组的判别力自证：不能只验「清单里有 QR 就读得出 QR 图」——把想验的那个排在
// 清单**第二位**、前面放一个读不出来的类型，才真的证明「第一个没读到会继续往下试」。
// 而且要验 codeType 输出回填的是**实际命中的那一个**，不是清单第一个。
// 20260929 ZJH 16 位图（先红后绿，16 位守护扫描扫出来的）：find_data_code_2d 只收 byte（文档），16 位图原来整节点 Failed
// （HALCON #9001）。同一张示例码图转成 16 位（×16 + 100，12 位相机的量程）照样要读出同一串码文
TEST_CASE("二维码 16 位图: 同一张码图的 16 位版照样读出同一串码文，不再 Failed") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_cpu_001.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    HImage img8;
    img8.ReadImage(strImg.toStdString().c_str());
    const HImage img16 = img8.ConvertImageType("uint2").ScaleImage(16.0, 100.0);
    REQUIRE(QString::fromUtf8(img16.GetImageType()[0].S().Text()) == QStringLiteral("uint2"));
    ResultTable table;
    table.setImage("图像源", "image", img16);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img16.Height() - 1)}, {"c2", static_cast<double>(img16.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("countMin", 1.0);
    ps.set("countMax", 1e9);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());   // 缺陷时 Failed（#9001）
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
    CHECK(table.scalar("读码.text")[0].toString() == "T249A601\r\n1082");
    CHECK(table.scalar("读码.ok")[0].toBool());
}

TEST_CASE("二维码: M6d 类型补齐——DotCode 与 GS1 DataMatrix 用示例图真的读得出来") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    QString strErr;
    struct Case { const char* szDir; const char* szFile; const char* szType; };
    const Case cases[] = {
        {"dotcode", "dotcode_mvtec_01.png", "DotCode"},
        {"gs1datamatrix", "gs1datamatrix_generated_01.png", "GS1 DataMatrix"},
    };
    for (const Case& c : cases) {
        const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/%1/%2")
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
        ps.set("preset", QStringLiteral("maximum_recognition"));
        ps.set("timeoutMs", 5000);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        INFO(c.szType << " 读到 " << table.scalar("读码.count")[0].toDouble() << " 个，码文 "
                      << table.scalar("读码.text")[0].toString().toStdString());
        CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
        CHECK_FALSE(table.scalar("读码.text")[0].toString().isEmpty());
        CHECK(table.scalar("读码.codeType")[0].toString() == QString::fromLatin1(c.szType));
    }
}

TEST_CASE("二维码: M6d 多类型顺序判别——第一个读不到会往下试，codeType 回填实际命中的那个") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/qrcode/qr_generated.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("timeoutMs", 5000);
    auto runWith = [&](ResultTable& tab) {
        tab.setImage("图像源", "image", img);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = "读码";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    };
    // ---- 把 QR 排在**第二位**：第一位 PDF417 在这张图上读不到，必须继续往下试 ----
    // 只把 QR 放清单里是验不出「会往下试」的——那种写法下即使实现只试第一个也能过
    ps.set("codeTypes", QStringLiteral("PDF417, QR Code"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t2; runWith(t2);
    INFO("清单 PDF417,QR Code → 读到 " << t2.scalar("读码.count")[0].toDouble()
                                        << " 个，命中类型 " << t2.scalar("读码.codeType")[0].toString().toStdString());
    CHECK(t2.scalar("读码.count")[0].toDouble() >= 1.0);
    // codeType 必须是**实际命中的** QR Code，不是清单第一个的 PDF417
    CHECK(t2.scalar("读码.codeType")[0].toString() == QStringLiteral("QR Code"));

    // ---- 清单里一个都读不到：count=0、判 NG、状态仍是 Ok（读不到码是产线常态不是设备故障） ----
    ps.set("codeTypes", QStringLiteral("PDF417, Aztec Code"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3; runWith(t3);
    CHECK(t3.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK_FALSE(t3.scalar("读码.ok")[0].toBool());

    // ---- 清单里写错一个字，参数层就拒 ----
    ps.set("codeTypes", QStringLiteral("QR Code, 不存在的类型"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("未知二维码类型")));

    // ---- 清单清空后退回单选，行为与改造前一致 ----
    ps.set("codeTypes", QString());
    ps.set("codeType", QStringLiteral("QR Code"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t4; runWith(t4);
    CHECK(t4.scalar("读码.count")[0].toDouble() >= 1.0);
    CHECK(t4.scalar("读码.codeType")[0].toString() == QStringLiteral("QR Code"));
}

// 20260913 ZJH 选 ecc200_print_quality_01 而不是 ecc200_contrast_variations_01：后者本身就是
// HALCON 给的**劣质对比度**样张，评出来总评已经是 0（等级下限），再压对比度也掉不动了——
// 「压对比度后等级必须更低」这条判据在地板上无法成立。判别力用例要挑一张有余量的样张
TEST_CASE("二维码: M6d ISO 15415 分级与码文正则——缺省关、等级跟着印刷质量走、镜像可定死") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_print_quality_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    QString strErr;
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0},
                              {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("preset", QStringLiteral("maximum_recognition"));
    ps.set("timeoutMs", 5000);
    auto runOn = [&](const HImage& im, ResultTable& tab) {
        tab.setImage("图像源", "image", im);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = "读码";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    };

    // ---- 缺省关：等级 NaN、分项空、检查项里没有「质量等级」 ----
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tOff; runOn(img, tOff);
    REQUIRE(tOff.scalar("读码.count")[0].toDouble() >= 1.0);
    CHECK(std::isnan(tOff.scalar("读码.grade")[0].toDouble()));
    CHECK(tOff.scalar("读码.gradeDetail").isEmpty());
    for (const CheckItem& it : checkItemsFromList(tOff.scalar("读码.items"))) CHECK(it.strName != QStringLiteral("质量等级"));

    // ---- 打开：等级落在 0–4，分项名与得分等长 ----
    ps.set("gradeIso15415", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tOn; runOn(img, tOn);
    const double dGradeGood = tOn.scalar("读码.grade")[0].toDouble();
    INFO("原图等级 " << dGradeGood);
    REQUIRE_FALSE(std::isnan(dGradeGood));
    CHECK(dGradeGood >= 0.0);
    CHECK(dGradeGood <= 4.0);
    const QVariantList lstLabels = tOn.scalar("读码.gradeLabels");
    REQUIRE(lstLabels.size() >= 2);
    CHECK(tOn.scalar("读码.gradeDetail").size() == lstLabels.size());
    CHECK(tOn.scalar("读码.gradeDetail")[0].toDouble() == doctest::Approx(dGradeGood));

    // ---- 判别力自证：压对比度，符号对比度这一项必然掉档，总评跟着掉 ----
    const HImage imgLow = img.ScaleImage(0.35, 90.0);
    ResultTable tLow; runOn(imgLow, tLow);
    INFO("原图等级 " << dGradeGood << "，压对比度后 " << tLow.scalar("读码.grade")[0].toDouble()
                     << "（读到 " << tLow.scalar("读码.count")[0].toDouble() << " 个）");
    REQUIRE(tLow.scalar("读码.count")[0].toDouble() >= 1.0);
    REQUIRE_FALSE(std::isnan(tLow.scalar("读码.grade")[0].toDouble()));
    CHECK(tLow.scalar("读码.grade")[0].toDouble() < dGradeGood);

    // ---- 等级下限：挂 4.5 必判 NG ----
    ps.set("gradeMin", 4.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tNg; runOn(img, tNg);
    CHECK_FALSE(tNg.scalar("读码.ok")[0].toBool());

    // ---- 关回去：persistence 显式写 0，等级回到 NaN ----
    ps.set("gradeIso15415", false); ps.set("gradeMin", -1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tBack; runOn(img, tBack);
    CHECK(std::isnan(tBack.scalar("读码.grade")[0].toDouble()));

    // ---- 码文正则 ----
    ResultTable t0; runOn(img, t0);
    const QString strText = t0.scalar("读码.text")[0].toString();
    REQUIRE_FALSE(strText.isEmpty());
    ps.set("pattern", QRegularExpression::escape(strText));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tPat; runOn(img, tPat);
    CHECK(tPat.scalar("读码.ok")[0].toBool());
    // 只写首字符：找子串会过，整串匹配必须不过
    ps.set("pattern", QRegularExpression::escape(strText.left(1)));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tSub; runOn(img, tSub);
    CHECK_FALSE(tSub.scalar("读码.ok")[0].toBool());
    // 非法正则在参数层就拒
    ps.set("pattern", QStringLiteral("(unclosed"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("正则")));

    // ---- 镜像定死成「不镜像」，正常图仍读得出来（证明这个键真的下发了且没把好图读挂） ----
    ps.set("pattern", QString());
    ps.set("mirrored", QStringLiteral("no"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tMir; runOn(img, tMir);
    CHECK(tMir.scalar("读码.count")[0].toDouble() >= 1.0);

    // ---- JSON 往返带上五个新键 ----
    ps.set("gradeIso15415", true);
    ps.set("codeTypes", QStringLiteral("Data Matrix ECC 200"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("gradeIso15415").toBool());
    CHECK(o.value("mirrored").toString() == QStringLiteral("no"));
    CHECK(o.value("codeTypes").toString() == QStringLiteral("Data Matrix ECC 200"));
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2 段 3（TDD）：等级 -1 与超时中止
// ============================================================================
namespace {
// 20260929 ZJH 跑一次读码，交回结果表的几个读数。列表字段先判长度再取值：
// Debug 版 Qt 容器越界弹模态断言框、测试进程会静默挂住（项目踩过），一律 REQUIRE 在前
struct DcRun {
    double dCount = 0.0;
    double dGrade = 0.0;
    QVariantList lstGrades;
    QVector<CheckItem> vecItems;
    ResultTable table;
};
void runDataCode(ITool* pTool, const HImage& img, const ParamSet& ps, DcRun* pOut) {
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    pOut->table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &pOut->table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const QVariantList lstCount = pOut->table.scalar("读码.count");
    const QVariantList lstGrade = pOut->table.scalar("读码.grade");
    REQUIRE(lstCount.size() == 1);
    REQUIRE(lstGrade.size() == 1);
    pOut->dCount = lstCount[0].toDouble();
    pOut->dGrade = lstGrade[0].toDouble();
    pOut->lstGrades = pOut->table.scalar("读码.grades");
    pOut->vecItems = checkItemsFromList(pOut->table.scalar("读码.items"));
}
const CheckItem* findItem(const QVector<CheckItem>& vec, const QString& strName) {
    // 20260929 ZJH 按显示名找检查项
    for (const CheckItem& it : vec) {
        if (it.strName == strName) return &it;
    }
    return nullptr;  // 没有这一项
}
}   // namespace

// 20260929 ZJH get_data_code_2d_results 文档原文：「The quality grades are only computed when the symbol region
// including the quiet zone is fully in the image, elsewise -1.0 is returned」。修复前 -1 被当成真实等级——
// 比 0（F）还差，进最差符号的选择、进 SPC。09-29 hrun 实测：示例图左边裁到符号左缘外 4–8 px（静区不全）
// 照样读得出、等级全是 -1；留 ≥ 10 px 等级 4
TEST_CASE("二维码 讲义精读 P2: 静区不全时等级 -1 按「不可分级」处理（NaN + 原因），不当成比 0 还差的真实等级") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_print_quality_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    HImage hoFull; hoFull.ReadImage(strImg.toStdString().c_str());
    // 20260929 ZJH 符号外接框左缘在列 124.8（hrun 实测）；从列 118 起裁 = 左侧只留约 6 px，静区不全
    const HImage hoCut = hoFull.CropPart(0, 118, hoFull.Width().L() - 118, hoFull.Height().L());
    ParamSet ps;
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("gradeIso15415", true);
    ps.set("gradeMin", 1.0);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoCut.Height().L() - 1)}, {"c2", static_cast<double>(hoCut.Width().L() - 1)}});
    DcRun r;
    runDataCode(pTool.get(), hoCut, ps, &r);
    INFO("裁过的图：个数 ", r.dCount, "，等级 ", r.dGrade);
    CHECK(r.dCount == doctest::Approx(1.0));      // 码照样读得出来
    CHECK(std::isnan(r.dGrade));                   // 等级：不可分级，不是 -1
    REQUIRE(r.lstGrades.size() == 1);
    CHECK(std::isnan(r.lstGrades[0].toDouble()));
    const CheckItem* pGrade = findItem(r.vecItems, QStringLiteral("质量等级"));
    REQUIRE(pGrade);
    CHECK_FALSE(pGrade->bOk);                       // 开了分级却评不了：这一项不该判过
    CHECK(pGrade->strNote.contains(QStringLiteral("不可分级")));

    // 20260929 ZJH 对照：整图（静区完整）等级照旧是真实值，也不带原因
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoFull.Height().L() - 1)}, {"c2", static_cast<double>(hoFull.Width().L() - 1)}});
    DcRun rFull;
    runDataCode(pTool.get(), hoFull, ps, &rFull);
    CHECK(rFull.dGrade >= 0.0);
    const CheckItem* pGradeFull = findItem(rFull.vecItems, QStringLiteral("质量等级"));
    REQUIRE(pGradeFull);
    CHECK(pGradeFull->strNote.isEmpty());
}

// 20260929 ZJH 讲义精读 P5 更正（B5，TDD）：P2 把「剔除框外的码」判成不成立，是看错了——find_data_code_2d 文档原文：
// 「However, if the 2D code is not fully inside the domain, the 2D code might not be found correctly.
//   In rare cases, 2D codes may be found outside the domain.」
// hrun 实测一点也不罕见：ecc200_cpu_001 的码外接框 (283,169)–(387,272)，读码区域只罩住码左边 30–40%，
// 整个码照样读出来、码中心 (335,220) 落在区域外。两个码各一个框挨着放，这就是「读到了隔壁的码」
TEST_CASE("二维码 讲义精读 P5: 码中心不在读码区域内的码要剔除（HALCON 会读出框外的码）") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_cpu_001.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ParamSet ps;
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("countMin", 0.0);
    // 20260929 ZJH 区域只罩码左边约 35%（外加上下左 20 px 静区）：c2 = 169 + 103 × 0.35 ≈ 205
    ps.set("roi", QVariantMap{{"r1", 263.0}, {"c1", 149.0}, {"r2", 407.0}, {"c2", 205.0}});
    DcRun r;
    runDataCode(pTool.get(), img, ps, &r);
    INFO("框只罩左边 35% 时：个数 ", r.dCount);
    CHECK(r.dCount == doctest::Approx(0.0));                       // 修复前：1（读到了框外的码）
    const CheckItem* pCount = findItem(r.vecItems, QStringLiteral("个数"));
    REQUIRE(pCount);
    CHECK(pCount->strNote.contains(QStringLiteral("框外")));      // 说清剔掉了什么，免得现场以为没读到
    // 20260929 ZJH 对照：区域罩住码中心（左边 60%）照常计入、不带说明
    ps.set("roi", QVariantMap{{"r1", 263.0}, {"c1", 149.0}, {"r2", 407.0}, {"c2", 231.0}});
    DcRun rIn;
    runDataCode(pTool.get(), img, ps, &rIn);
    CHECK(rIn.dCount == doctest::Approx(1.0));
    const CheckItem* pCountIn = findItem(rIn.vecItems, QStringLiteral("个数"));
    REQUIRE(pCountIn);
    CHECK(pCountIn->strNote.isEmpty());
}

// 20260929 ZJH find_data_code_2d 文档：「If find_data_code_2d reaches this timeout, it returns all codes decoded so far」——
// 超时**不报错**，只是结果不全。修复前读到 0 个码与「图里本来没码」一模一样。
// 09-29 hrun 实测：示例图放大 4 倍、最高档位、timeout=1 ms → 读到 0 个、aborted=1；不限时 130 ms 读到 1 个
TEST_CASE("二维码 讲义精读 P2: 超时中止要输出 aborted 并在个数项上点明，不能与「图里没码」混为一谈") {
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_print_quality_01.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDataCode(registry);
    REQUIRE(pTool);
    HImage hoSmall; hoSmall.ReadImage(strImg.toStdString().c_str());
    const HImage hoBig = hoSmall.ZoomImageFactor(4.0, 4.0, "constant");   // 2056×2056：最高档位下远超 1 ms
    ParamSet ps;
    ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
    ps.set("preset", QStringLiteral("maximum_recognition"));
    ps.set("countMin", 1.0);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(hoBig.Height().L() - 1)}, {"c2", static_cast<double>(hoBig.Width().L() - 1)}});
    ps.set("timeoutMs", 1);
    DcRun r;
    runDataCode(pTool.get(), hoBig, ps, &r);
    const QVariantList lstAborted = r.table.scalar("读码.aborted");
    REQUIRE_MESSAGE(lstAborted.size() == 1, "缺 aborted 字段");
    INFO("1 ms 超时：个数 ", r.dCount, "，aborted ", lstAborted[0].toDouble());
    CHECK(r.dCount == doctest::Approx(0.0));
    CHECK(lstAborted[0].toDouble() == doctest::Approx(1.0));   // 1 = 超时中止（文档的取值表）
    const CheckItem* pCount = findItem(r.vecItems, QStringLiteral("个数"));
    REQUIRE(pCount);
    CHECK_FALSE(pCount->bOk);
    CHECK(pCount->strNote.contains(QStringLiteral("超时")));   // 现场要看得出是「没读完」不是「没有码」

    // 20260929 ZJH 对照：给够时间就读得到、aborted=0、个数项不带原因
    ps.set("timeoutMs", 5000);
    DcRun rOk;
    runDataCode(pTool.get(), hoBig, ps, &rOk);
    const QVariantList lstAbortedOk = rOk.table.scalar("读码.aborted");
    REQUIRE(lstAbortedOk.size() == 1);
    CHECK(rOk.dCount == doctest::Approx(1.0));
    CHECK(lstAbortedOk[0].toDouble() == doctest::Approx(0.0));
    const CheckItem* pCountOk = findItem(rOk.vecItems, QStringLiteral("个数"));
    REQUIRE(pCountOk);
    CHECK(pCountOk->bOk);
    CHECK(pCountOk->strNote.isEmpty());
}
