// 20260903 ZJH 图像源：帧 → 结果表 image/width/height，多通道转灰度；没帧 BadInput；ok/items/overlay 键齐全
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
}
TEST_CASE("图像源: 灰度直通、RGB 转灰度、无帧 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    CHECK(pTool->category() == "采集");
    CHECK(pTool->paramSpecs().size() == 4);   // 20260908 ZJH 来源功能：toGray + source + imageFile + pickImage
    CHECK(pTool->paramSpecs()[0].strKey == "toGray");
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Field);
    CHECK_FALSE(pTool->paramSpecs()[0].strGroup.isEmpty());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.hasImage("图像源.image"));
    CHECK(table.image("图像源.image").Width() == 64);
    CHECK(table.scalar("图像源.width")[0].toLongLong() == 64);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == 48);
    CHECK(table.scalar("图像源.ok")[0].toBool());
    CHECK(table.hasScalar("图像源.items"));
    CHECK(table.hasScalar("图像源.overlay"));
    // 20260903 ZJH RGB 三通道 → 灰度单通道
    auto pRgb = std::make_shared<Frame>();
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", 32, 32); g.GenImageConst("byte", 32, 32); b.GenImageConst("byte", 32, 32);
    pRgb->hoImage = r.Compose3(g, b);
    rc.frame = pRgb;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 1);
    ps.set("toGray", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 3);
    // 20260903 ZJH 没帧：BadInput，ok=false
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    CHECK_FALSE(ctx.strError.isEmpty());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    CHECK(o.value("toGray").toBool() == false);
}

// 20260908 ZJH 「来源」功能：source=file 时忽略相机帧像素、读盘上的图当底图（缓存，路径变才重读）；无帧也能跑；
// 缺文件报 Failed 且原因非空；切回 camera 恢复用帧；save/load 带上新键。参考图取 HALCON 自带例图，路径走 ${HALCONEXAMPLES}
#include "PathExpand.h"
TEST_CASE("图像源: 单张图片来源读盘上的图代替相机帧，缺文件 Failed，切回相机恢复") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    QStringList lstKeys;
    for (const ParamSpec& s : pTool->paramSpecs()) lstKeys << s.strKey;
    CHECK(lstKeys == QStringList{QStringLiteral("toGray"), QStringLiteral("source"), QStringLiteral("imageFile"), QStringLiteral("pickImage")});
    const ParamSpec& src = pTool->paramSpecs()[1];
    CHECK(src.type == ParamType::Enum);
    CHECK(src.varDefault.toString() == "camera");
    CHECK(src.lstEnumValue.contains(QStringLiteral("file")));
    CHECK(pTool->paramSpecs()[2].strDependKey == "source");   // imageFile 只在 file 下显示
    CHECK(pTool->paramSpecs()[3].type == ParamType::Button);

    const QString strRel = QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png");
    HalconCpp::HImage ref;
    ref.ReadImage(expandEnv(strRel).toStdString().c_str());
    const int nRefW = static_cast<int>(ref.Width().L()), nRefH = static_cast<int>(ref.Height().L());
    REQUIRE(nRefW > 64);   // 与下面 64×48 的假帧明显不同，才能证明读的是文件不是帧

    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("file"));
    ps.set(QStringLiteral("imageFile"), strRel);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == nRefW);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == nRefH);
    CHECK(table.image("图像源.image").CountChannels() == 1);   // toGray 缺省真：例图若是彩色也转成单通道
    CHECK(table.scalar("图像源.ok")[0].toBool());
    // 文件来源不需要帧：只当作节拍
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == nRefW);
    // 缺文件：Failed + 原因非空 + ok=false
    ps.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/no_such_file.png"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK_FALSE(ctx.strError.isEmpty());
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    // 切回相机：又要帧了，且用帧的尺寸
    ps.set(QStringLiteral("source"), QStringLiteral("camera"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    rc.frame = pFrame;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == 64);
    QJsonObject o; pTool->save(o);
    CHECK(o.value("source").toString() == "camera");
    CHECK(o.value("imageFile").toString().contains("no_such_file"));
}
