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
