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
    // 20260905 ZJH 评审前补（Ruling 30）：反相图验证 polarity 真的被下发。示例图本身是深底浅码，polarity="any"
    // 与 "dark_on_light" 在它上面结果一样，测不出 brief 缺陷①（polarity="any" 时跳过下发 SetDataCode2dParam）
    // 的修复。把图反相（HImage::InvertImage，无参成员函数，HImage.h 确认返回 HImage）变成浅底深码，"any"/
    // "light_on_dark" 应该仍读得到、"dark_on_light"（深底浅码专用）应该读不到——这才是对该修复有区分力的用例：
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
        // 20260905 ZJH 深底浅码模式在浅底深码图上必须读不到——直接证明 polarity 真的下发且生效，不是摆设参数
        ps.set("polarity", QStringLiteral("dark_on_light"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
        CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
        // 20260905 ZJH 正向确认取值名对：light_on_dark 是浅底深码专用，在反相图上应该读得到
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
