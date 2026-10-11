// 20261011 ZJH Q2c-T1：形状匹配「产线换参先读盘」——模板制作页的候选在离线实例里先训好模型（写在候选自己的主干名下），
// 生效时产线实例换上候选参数（参考图路径 + 模型框同时变）应当直接读盘上那份，而不是在产线线程上再训一遍（20 MP 要 4–26 秒）。
// 三条用例各钉一面：
//   ① 来源与建模输入同变、盘上有配套模型 → 读盘（把候选参考图删掉，若还去重训必然失败）；
//   ② 来源与建模输入同变、盘上那份摘要不配套 → 照旧重训（不许拿错的模型凑数）；
//   ③ 只改建模输入（参考图路径不变）→ 照旧重训（老语义一个字不变）。
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
// 20261011 ZJH 从插件目录装一个形状匹配实例（与 TestShapeMatch.cpp 同一种装法；每次新注册表，实例互不相干）
std::unique_ptr<ITool> newShapeMatch(ToolRegistry& registry) {
    PluginHost host;   // 20261011 ZJH 插件宿主（装完即弃，注册表里留工厂）
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ShapeMatch"));   // 20261011 ZJH 按类型名造实例
}
// 20261011 ZJH 用例结束删临时目录
struct ReuseDirGuard {
    QString strDir;
    ~ReuseDirGuard() { QDir(strDir).removeRecursively(); }
};
// 20261011 ZJH 带标签的临时目录
QString reuseTempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_smreuse_") + QLatin1String(szTag) + QLatin1Char('_')
                           + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);   // 20261011 ZJH 建出来
    return strDir;           // 20261011 ZJH 交回路径
}
// 20261011 ZJH 合成零件：200×200 暗底，中央 60×40 亮矩形 + 右上角亮圆（打破旋转对称）
HImage reusePart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);   // 20261011 ZJH 底色 30
    HRegion rect;
    rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;
    dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;   // 20261011 ZJH 交回合成图
}
QVariantMap reuseRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 在给定图上跑一次，交回（找到没有、行、列）
struct ReuseRun {
    bool bFound = false;
    double dRow = 0.0;
    double dCol = 0.0;
};
ReuseRun runOn(ITool* pTool, const HImage& img) {
    auto pFrame = std::make_shared<Frame>();   // 20261011 ZJH 这一轮的帧
    pFrame->hoImage = img;
    ResultTable table;                          // 20261011 ZJH 结果表
    table.setImage("图像源", "image", img);
    RunContext rc;
    rc.frame = pFrame;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = "形状匹配";
    ReuseRun r;
    if (pTool->run(ctx) != ToolStatus::Ok) return r;   // 20261011 ZJH 没跑成：当没找到
    r.bFound = table.scalar("形状匹配.found")[0].toBool();
    r.dRow = table.scalar("形状匹配.row")[0].toDouble();
    r.dCol = table.scalar("形状匹配.col")[0].toDouble();
    return r;   // 20261011 ZJH 交回
}
// 20261011 ZJH 一组「参考图 + 模型框」参数（查找阈值放低一点，合成图上稳定找得到）
ParamSet reuseParams(const QString& strRef, const QVariantMap& roi) {
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi);
    ps.set("minScore", 0.6);
    return ps;
}
}   // namespace

TEST_CASE("Q2c-T1 形状匹配：参考图路径与模型框同变、盘上有候选建好的配套模型 → 产线实例读盘不重训") {
    const QString strDir = reuseTempDir("hit");
    ReuseDirGuard guard{strDir};
    const QString strRefA = strDir + QStringLiteral("/Mark.v1.ref.png");   // 20261011 ZJH 线上版本的参考图
    const QString strRefB = strDir + QStringLiteral("/Mark.v2.ref.png");   // 20261011 ZJH 候选的参考图（新主干名）
    reusePart().WriteImage("png", 0, strRefA.toStdString().c_str());
    reusePart().WriteImage("png", 0, strRefB.toStdString().c_str());
    // 20261011 ZJH 产线实例：按线上参数训好
    ToolRegistry regLine;
    std::unique_ptr<ITool> pLine = newShapeMatch(regLine);
    REQUIRE(pLine);
    QString strErr;
    REQUIRE_MESSAGE(pLine->applyParams(reuseParams(strRefA, reuseRoi(60, 60, 140, 160)), &strErr), strErr.toStdString());
    const ReuseRun r0 = runOn(pLine.get(), reusePart());
    REQUIRE(r0.bFound);
    CHECK(r0.dCol == doctest::Approx(110.0).epsilon(0.02));   // 20261011 ZJH 线上模型框中心列 110
    // 20261011 ZJH 候选实例（模板制作页的离线执行器）：按候选参数训好，模型写在候选主干下
    const ParamSet psCand = reuseParams(strRefB, reuseRoi(60, 60, 140, 170));   // 20261011 ZJH 候选模型框中心列 115
    {
        ToolRegistry regCand;
        std::unique_ptr<ITool> pCand = newShapeMatch(regCand);
        REQUIRE(pCand);
        REQUIRE_MESSAGE(pCand->applyParams(psCand, &strErr), strErr.toStdString());
    }
    REQUIRE(QFile::exists(strDir + QStringLiteral("/Mark.v2.ref.gshm")));   // 20261011 ZJH 候选模型在盘上
    // 20261011 ZJH 删掉候选参考图：产线实例若还去重训，读不到参考图必然失败——成功只能是读了盘
    REQUIRE(QFile::remove(strRefB));
    INFO("产线换上候选参数应直接读盘：", strErr.toStdString());
    CHECK(pLine->applyParams(psCand, &strErr));
    const ReuseRun r1 = runOn(pLine.get(), reusePart());
    CHECK(r1.bFound);
    CHECK(r1.dCol == doctest::Approx(115.0).epsilon(0.02));   // 20261011 ZJH 用的是候选模型（中心列 115）
}

TEST_CASE("Q2c-T1 形状匹配：参考图路径与模型框同变、盘上那份摘要不配套 → 照旧重训") {
    const QString strDir = reuseTempDir("miss");
    ReuseDirGuard guard{strDir};
    const QString strRefA = strDir + QStringLiteral("/Mark.v1.ref.png");
    const QString strRefB = strDir + QStringLiteral("/Mark.v2.ref.png");
    reusePart().WriteImage("png", 0, strRefA.toStdString().c_str());
    reusePart().WriteImage("png", 0, strRefB.toStdString().c_str());
    ToolRegistry regLine;
    std::unique_ptr<ITool> pLine = newShapeMatch(regLine);
    REQUIRE(pLine);
    QString strErr;
    REQUIRE(pLine->applyParams(reuseParams(strRefA, reuseRoi(60, 60, 140, 160)), &strErr));
    {
        // 20261011 ZJH 候选实例按模型框 (60,60)-(140,170) 训——与产线要换上的框不一样
        ToolRegistry regCand;
        std::unique_ptr<ITool> pCand = newShapeMatch(regCand);
        REQUIRE(pCand);
        REQUIRE(pCand->applyParams(reuseParams(strRefB, reuseRoi(60, 60, 140, 170)), &strErr));
    }
    // 20261011 ZJH 产线换上 (60,50)-(140,170)（中心列 110）：盘上 Mark.v2 那份摘要对不上 → 必须重训（参考图还在，训得成）
    CHECK(pLine->applyParams(reuseParams(strRefB, reuseRoi(60, 50, 140, 170)), &strErr));
    const ReuseRun r = runOn(pLine.get(), reusePart());
    CHECK(r.bFound);
    CHECK(r.dCol == doctest::Approx(110.0).epsilon(0.02));   // 20261011 ZJH 用的是按新框重训的模型
}

TEST_CASE("Q2c-T1 形状匹配：只改模型框（参考图路径不变）照旧重训，不读盘") {
    const QString strDir = reuseTempDir("same");
    ReuseDirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/Mark.ref.png");
    reusePart().WriteImage("png", 0, strRef.toStdString().c_str());
    ToolRegistry reg;
    std::unique_ptr<ITool> pTool = newShapeMatch(reg);
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(reuseParams(strRef, reuseRoi(60, 60, 140, 160)), &strErr));
    // 20261011 ZJH 删掉参考图再改框：路径没变 → 走老路重训 → 读不到参考图报错（证明没有改走读盘）
    REQUIRE(QFile::remove(strRef));
    CHECK_FALSE(pTool->applyParams(reuseParams(strRef, reuseRoi(60, 60, 140, 170)), &strErr));
}
