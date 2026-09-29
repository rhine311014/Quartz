#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20260928 ZJH ⑤a P5：homFromTuple / homToTuple
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>      // 20260928 ZJH ⑤b P5b：穴位 JSON
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadShapeMatch(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ShapeMatch"));
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 20260907 ZJH 合成零件（与 TestShapeMatch.cpp 同一份）：200×200 暗底（30），中央 60×40 亮矩形 + 右上角亮圆打破旋转对称
HImage synthPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}
// 20260907 ZJH 绕 (100,100) 转 dAngleDeg、按 dScale 缩放、再平移 (dRow, dCol)。HomMat2dTranslate(Tx,Ty) 的 Tx 对应行（TestShapeMatch.cpp 已证）
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg, double dScale = 1.0) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dScale(dScale, dScale, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20260907 ZJH 一套「训练完可跑」的上下文：表 + 帧 + 上下文，节点名固定「形状匹配」
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    RunContext rc;
    ToolContext ctx;
    explicit Rig(const HImage& img) : ctx(rc) {
        pFrame->hoImage = img;
        table.setImage("图像源", "image", img);
        rc.frame = pFrame; rc.pTable = &table;
        ctx.strNode = "形状匹配";
    }
    void setImage(const HImage& img) { table.setImage("图像源", "image", img); }
    double d(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toDouble(); }
    bool b(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toBool(); }
    int n(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toInt(); }
    QVariantList lst(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField)); }
};
}
namespace {
// 20260907 ZJH 三个零件：原点（训练域重心）分别在 (100,110)、(250,110)、(100,260)——行相同的两个靠列区分，列相同的靠行区分，三种排序结果都唯一
HImage threeParts() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 30.0);
    const double offs[3][2] = {{0.0, 0.0}, {150.0, 0.0}, {0.0, 150.0}};
    for (const auto& o : offs) {
        HRegion rect; rect.GenRectangle1(80.0 + o[0], 70.0 + o[1], 119.0 + o[0], 129.0 + o[1]);
        HRegion dot;  dot.GenCircle(70.0 + o[0], 140.0 + o[1], 8.0);
        img = img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
    }
    return img;
}
std::unique_ptr<ITool> trained(ToolRegistry& registry, const QString& strDir, ParamSet* pPs) {
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    pPs->set("refImage", strRef); pPs->set("modelRoi", roi(60, 60, 140, 160)); pPs->set("trainRequest", 1); pPs->set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(*pPs, &strErr), strErr.toStdString());
    return pTool;
}
void checkPositions(const Rig& rig, const double exp[3][2]) {
    const QVariantList rows = rig.lst("rows"), cols = rig.lst("cols");
    REQUIRE(rows.size() == 3);
    REQUIRE(cols.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(rows[i].toDouble() == doctest::Approx(exp[i][0]).epsilon(0.005));   // 0.5 px
        CHECK(cols[i].toDouble() == doctest::Approx(exp[i][1]).epsilon(0.005));
    }
    CHECK(rig.d("row") == doctest::Approx(rows[0].toDouble()));   // 标量 = 列表第 1 个
    CHECK(rig.d("col") == doctest::Approx(cols[0].toDouble()));
}
}
TEST_CASE("形状匹配 多实例: 找到 3 个、三种排序顺序精确、numMatches 截断") {
    ToolRegistry registry;
    const QString strDir = tempDir("multi");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 3);
    CHECK(rig.lst("scores").size() == 3);
    CHECK(rig.lst("angles").size() == 3);
    // 20260928 ZJH ⑤a：多值约定（架构 spec §5.3）——instance 轴上的列表全部等长 = 个数，元素类型与声明（nElemType）一致
    // 20260928 ZJH ⑤b P5b：固定穴位的「各穴有料」（cavityFilled）只在示教了穴位时写，变长模式为空（§5.3「同轴等长或为空」）；
    // 穴位模式的口径（长度 = 穴位数）见「⑤b P5b 形状匹配·穴位」用例
    int nAxis = 0;
    for (const FieldDesc& fd : pTool->outputFields()) {
        if (fd.strAxis != QLatin1String("instance")) continue;
        const QVariantList lstVals = rig.lst(fd.strName.toUtf8().constData());
        if (fd.strName == QLatin1String(kFieldCavityFilled)) {
            CHECK(lstVals.isEmpty());   // 变长模式：空
            continue;
        }
        ++nAxis;
        CHECK_MESSAGE(lstVals.size() == 3, fd.strName.toStdString());
        for (const QVariant& v : lstVals) CHECK_MESSAGE(v.typeId() == fd.nElemType, fd.strName.toStdString());
    }
    CHECK(nAxis >= 9);   // templateNames rows cols angles scores scaleRows scaleCols bases clutterScores（20260928 ZJH ⑤b 补）
    // 20260928 ZJH ⑤a P5：bases——bases[0] 与 base 逐元素相同；每个 bases[i] 把参考点（base 把它映到第 1 个实例的位置）映到第 i 个实例的位置
    const QVariantList bases = rig.lst("bases");
    REQUIRE(bases.size() == 3);
    const QVariantList base0 = homToTuple(rig.table.frameMat(QStringLiteral("形状匹配.base")));
    const QVariantList b0 = bases[0].toList();
    REQUIRE(b0.size() == 6);
    for (int k = 0; k < 6; ++k) CHECK(b0[k].toDouble() == doctest::Approx(base0[k].toDouble()));
    double dRefRow = 0, dRefCol = 0;
    dRefRow = rig.table.frameMat(QStringLiteral("形状匹配.base")).HomMat2dInvert().AffineTransPoint2d(rig.lst("rows")[0].toDouble(), rig.lst("cols")[0].toDouble(), &dRefCol);
    for (int i = 0; i < 3; ++i) {
        double dCol = 0;
        const double dRow = homFromTuple(bases[i].toList()).AffineTransPoint2d(dRefRow, dRefCol, &dCol);
        CHECK(dRow == doctest::Approx(rig.lst("rows")[i].toDouble()));
        CHECK(dCol == doctest::Approx(rig.lst("cols")[i].toDouble()));
    }
    ps.set("sortBy", "row");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byRow[3][2] = {{100.0, 110.0}, {100.0, 260.0}, {250.0, 110.0}};
    checkPositions(rig, byRow);
    ps.set("sortBy", "col");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byCol[3][2] = {{100.0, 110.0}, {250.0, 110.0}, {100.0, 260.0}};
    checkPositions(rig, byCol);
    ps.set("sortBy", "score");
    ps.set("numMatches", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 2);
    CHECK(rig.lst("rows").size() == 2);
    // 叠加：2 个实例各一组轮廓 + 原点十字 2 条；20260928 ZJH ⑤a P3：找多个时每个轮廓按自己的分数着色（原先第 1 个 Ok、其余一律 Info 色），
    // 并标序号 1、2（与结果页悬停、「每个都在限内」点名的第几个对上）
    const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
    REQUIRE(ov.size() >= 4);
    CHECK(ov.front().color == OverlayColor::Ok);
    int nInfo = 0; for (const OverlayItem& it : ov) if (it.color == OverlayColor::Info) ++nInfo;
    CHECK(nInfo == 0);
    QStringList lstTags;
    for (const OverlayItem& it : ov) if (it.kind == OverlayKind::Text) lstTags << it.strText;
    CHECK(lstTags == QStringList{QStringLiteral("#1"), QStringLiteral("#2")});   // 20260928 ZJH ⑤b P3a：图上标签与原因、判定、导出同一记法 #k（R1）
    // 20260928 ZJH ⑤b P3a：开了逐个检测只找到一个也标「#1」（R1）；没开时只找到一个不标（与 ⑤a 同）
    ps.set("numMatches", 1);
    ps.set("perInstance", true);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    QStringList lstOne;
    for (const OverlayItem& it : overlaysFromList(rig.lst("overlay"))) if (it.kind == OverlayKind::Text) lstOne << it.strText;
    CHECK(lstOne == QStringList{QStringLiteral("#1")});
    ps.set("perInstance", false);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    int nOff = 0;
    for (const OverlayItem& it : overlaysFromList(rig.lst("overlay"))) if (it.kind == OverlayKind::Text) ++nOff;
    CHECK(nOff == 0);
}

// 20260928 ZJH ⑤a P3：料盘上有一件不像（分数高于搜索下限、低于相似度）——原先「分数」项只判第 1 个（缺省按分数排 = 最好的那个），节点照样 OK
TEST_CASE("⑤a 形状匹配: 找多个时「分数」项取全部实例的最低分、不合格的那一个画红；只找一个时照旧只看那一个") {
    ToolRegistry registry;
    const QString strDir = tempDir("minscore");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    HImage img = threeParts();
    HRegion scar; scar.GenRectangle1(80.0, 70.0 + 150.0, 99.0, 99.0 + 150.0);   // 第三件（右上）的矩形抹掉左上一角：分数降下来但仍能找到
    img = img.PaintRegion(scar, 30.0, "fill");
    Rig rig(img);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.n("count") == 3);
    const QVariantList scores = rig.lst("scores");
    REQUIRE(scores.size() == 3);
    double dMin = 1.0, dMax = 0.0;
    for (const QVariant& v : scores) { dMin = std::min(dMin, v.toDouble()); dMax = std::max(dMax, v.toDouble()); }
    REQUIRE(dMax - dMin > 0.05);                       // 真有一件分数明显低
    ps.set("scoreMin", (dMin + dMax) * 0.5);           // 相似度卡在两者之间：最好的过、最差的不过
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE_FALSE(items.isEmpty());
    CHECK(items[0].strName == QStringLiteral("分数"));
    CHECK(items[0].dValue == doctest::Approx(dMin));   // 原先是 dMax（第 1 个 = 最好的那个）
    CHECK_FALSE(items[0].bOk);
    CHECK(items[0].strSource == QStringLiteral("形状匹配.scores"));
    CHECK_FALSE(rig.b("ok"));
    int nNg = 0, nOkTags = 0;
    for (const OverlayItem& it : overlaysFromList(rig.lst("overlay"))) {
        if (it.kind != OverlayKind::Text) continue;
        if (it.color == OverlayColor::Ng) ++nNg; else ++nOkTags;
    }
    CHECK(nNg == 1);       // 不合格的那一个的序号是红的
    CHECK(nOkTags == 2);
    // 只找一个：只找到最好的那一件，照旧按它判（逐字不变）
    ps.set("numMatches", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const QVector<CheckItem> one = checkItemsFromList(rig.lst("items"));
    REQUIRE_FALSE(one.isEmpty());
    CHECK(one[0].dValue == doctest::Approx(dMax));
    CHECK(one[0].bOk);
    CHECK(one[0].strSource == QStringLiteral("形状匹配.score"));
    CHECK(rig.b("ok"));
}
TEST_CASE("形状匹配 个数判定: countMin 决定 ok 与「个数」检查项；countMin=0 不生成该项") {
    ToolRegistry registry;
    const QString strDir = tempDir("count");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5); ps.set("countMin", 3);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK(items[1].strName == "个数");
    CHECK(items[1].dValue == doctest::Approx(3.0));
    CHECK(items[1].bOk);
    ps.set("countMin", 4);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("ok"));
    items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK_FALSE(items[1].bOk);
    ps.set("countMin", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    CHECK(checkItemsFromList(rig.lst("items")).size() == 1);
    // 未找到 + countMin=0 仍然 ok=false（「未找到 = 不通过」的旧契约）
    HImage blank; blank.GenImageConst("byte", 200, 200);
    rig.setImage(blank);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    CHECK(rig.n("count") == 0);
    CHECK(std::isnan(rig.d("row")));
    CHECK(rig.lst("rows").isEmpty());
    CHECK(rig.lst("bases").isEmpty());   // 20260928 ZJH ⑤a P5：找不到时位姿列表也清空，不残留上一帧的
}
TEST_CASE("形状匹配 超时: timeoutMs=1 大图 → 状态 Ok、found=false、文案含「超时」") {
    ToolRegistry registry;
    const QString strDir = tempDir("timeout");
    DirGuard guard{strDir};
    ParamSet ps;
    // 20260907 ZJH 任务偏差（brief 字面代码 vs 「Facts you need」注记二选一时，以后者为准）：trained() 内部在拷贝
    // 调用方 ParamSet 之后会强制把 minScore 覆写成 0.5（供训练期用的默认分数门槛），若像 brief 字面代码那样在调用
    // trained() 之前就把 minScore/greediness/timeoutMs 塞进 ps，trained() 返回时 minScore 早被打回 0.5——Task 1
    // 验证过的「timeoutMs=1、minScore=0.1、greediness=0」这一组在 3000×3000 空白图上触发 HALCON #9400 的组合就凑不齐
    // 了（0.5 的分数门槛会让搜索提前剪枝，够不到超时）。改成先 trained() 拿到默认模型，再把这三个查找期键重新 set
    // 一遍并单独 applyParams 一次——timeoutMs/minScore/greediness 都是查找期键，不会触发重训（见 applyParams 里
    // bBuildInputsChanged 只看 refImage/modelRoi 等建模输入，不含这三个）
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    ps.set("timeoutMs", 1); ps.set("minScore", 0.1); ps.set("greediness", 0.0);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    HImage big; big.GenImageConst("byte", 3000, 3000); big = big.ScaleImage(0.0, 30.0);
    Rig rig(big);
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.ctx.strError.contains("超时"));
    ps.set("timeoutMs", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    rig.setImage(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}

// 20260912 ZJH A3-T1：搜索区域。形状匹配此前对整幅图查找，在超高分辨率相机上（29 MP / 150 MP）纯浪费——
// 零件只占视野一小块，金字塔顶层仍要把整幅扫一遍。功能判据取「区域真的限制了搜索」这个可观测事实，
// 不去测耗时（耗时判据在 CI 上不稳，也容易变成"测机器性能"而不是"测这段代码"）：
// threeParts() 的三个实例原点分别在 (100,110)、(250,110)、(100,260)，把搜索框只罩住其中一个，
// count 必须从 3 降到 1，且留下的正是框内那一个。
// 另外三条：① 缺省 full 时与加这两个键之前逐位一致（老配方兼容）；② 框罩在空白角落时是业务「未找到」
//（状态仍 Ok）且**搜索框照画**——"框画偏了"是最常见的现场情形，看不见框只能猜；③ 两个新键往返
TEST_CASE("形状匹配 A3: 搜索区域限制查找范围、缺省整幅图不变、框外未找到仍画框、往返") {
    ToolRegistry registry;
    const QString strDir = tempDir("searchroi");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    ps.set("countMin", 0);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    // 参数表：两个新键在表内、缺省正确、依赖键正确（界面完全按 paramSpecs 渲染，缺省错了现场第一次打开就跑偏）
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    auto find = [&](const char* k) { for (const ParamSpec& s : specs) if (s.strKey == QLatin1String(k)) return &s; return static_cast<const ParamSpec*>(nullptr); };
    REQUIRE(find("searchMode"));
    CHECK(find("searchMode")->varDefault.toString() == "full");
    REQUIRE(find("searchRoi"));
    CHECK(find("searchRoi")->strDependKey == "searchMode");
    CHECK(find("searchRoi")->lstShowWhen == QVariantList{QStringLiteral("roi")});

    Rig rig(threeParts());
    QString strErr;
    // ---- ① 缺省整幅图：三个实例全找到（与本文件既有用例同一读数）----
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 3);

    // ---- ② 搜索框只罩住 (250,110) 那个：count 降到 1，且留下的就是它 ----
    ps.set("searchMode", QStringLiteral("roi"));
    ps.set("searchRoi", roi(200, 60, 300, 170));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("row") == doctest::Approx(250.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(110.0).epsilon(0.01));

    // ---- ③ 换成罩住 (100,260) 那个：留下的随之改变，证明不是碰巧只找到一个 ----
    ps.set("searchRoi", roi(60, 210, 150, 320));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("row") == doctest::Approx(100.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(260.0).epsilon(0.01));

    // ---- ④ 框罩在空白角落：业务未找到（状态仍 Ok），且搜索框照画 ----
    ps.set("searchRoi", roi(2, 2, 40, 40));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 0);
    CHECK_FALSE(rig.b("found"));
    const QVector<OverlayItem> ovNone = overlaysFromList(rig.lst("overlay"));
    REQUIRE(ovNone.size() == 1);                     // 只剩搜索框，没有实例轮廓
    CHECK(ovNone[0].kind == OverlayKind::Rect);
    CHECK(ovNone[0].color == OverlayColor::Info);

    // ---- ⑤ 切回整幅图：三个又都回来了（证明 ② ③ ④ 的收缩确实来自搜索框而不是别的状态残留）----
    ps.set("searchMode", QStringLiteral("full"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 3);

    // ---- ⑥ 往返：两个新键进 JSON，load(save()) 逐位一致 ----
    ps.set("searchMode", QStringLiteral("roi"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    QJsonObject o; pTool->save(o);
    CHECK(o.value("searchMode").toString() == "roi");
    CHECK(o.value("searchRoi").toObject().value("r1").toDouble() == doctest::Approx(2.0));
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// 20260928 ZJH ⑤b P5b（R9）：形状匹配的固定穴位——穴位取变长模式找到的三件位置再加一个没有件的穴；九个逐个列表都按穴对齐、
// 空穴留位；两项检查不出个数；标量取第一个有料穴；去掉空穴后通过
TEST_CASE("⑤b P5b 形状匹配·穴位: 九个逐个列表都按穴对齐、空穴留位、两项检查不出个数、标量取第一个有料穴") {
    ToolRegistry registry;
    const QString strDir = tempDir("cavity");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    ps.set("sortBy", QStringLiteral("row"));
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rigVar(threeParts());   // 先按变长模式找一遍，拿三件的真实位置（原点口径以算子为准，用例不自己算）
    REQUIRE(pTool->run(rigVar.ctx) == ToolStatus::Ok);
    const QVariantList rows = rigVar.lst("rows");
    const QVariantList cols = rigVar.lst("cols");
    REQUIRE(rows.size() == 3);   // 按行排：(100,110)、(100,260)、(250,110) 附近
    // 穴位顺序故意与找到的顺序不同（1 号穴放第 3 件）：第一个有料穴对应的不是第一个找到的，标量取哪一个才看得出来
    const auto cavJson = [&rows, &cols](bool bWithEmpty) {
        QJsonArray arr;
        for (int i : {2, 0, 1}) arr.append(QJsonObject{{"r", rows[i].toDouble()}, {"c", cols[i].toDouble()}});
        if (bWithEmpty) arr.append(QJsonObject{{"r", rows[2].toDouble()}, {"c", cols[1].toDouble()}});   // (250,260) 附近：没有件
        return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    };
    ps.set("cavities", cavJson(true));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(threeParts());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.lst("cavityFilled") == QVariantList{true, true, true, false});
    CHECK(rig.n("filled") == 3);
    CHECK(rig.n("outside") == 0);
    CHECK(rig.n("count") == 3);
    for (const char* sz : {"rows", "cols", "angles", "scores", "scaleRows", "scaleCols", "templateNames", "clutterScores", "bases"}) {
        INFO(sz);
        const QVariantList lst = rig.lst(sz);
        REQUIRE(lst.size() == 4);          // 按穴对齐：长度 = 穴位数
        CHECK_FALSE(lst[3].isValid());     // 空穴：无效值
    }
    CHECK(rig.d("row") == doctest::Approx(rows[2].toDouble()));   // 标量取第一个有料的穴（1 号穴 = 找到的第 3 件）
    CHECK(rig.d("col") == doctest::Approx(cols[2].toDouble()));
    CHECK(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));   // 4 号穴空
    const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    QStringList lstNames;
    for (const CheckItem& it : items) lstNames << it.strName;
    REQUIRE(lstNames == QStringList{QStringLiteral("分数"), QStringLiteral("有料穴数"), QStringLiteral("穴位外")});   // 不出「个数」
    CHECK(items[1].strNote == QStringLiteral("空：4 号"));
    CHECK(items[0].strNote.isEmpty());   // 分数不是缺值：不带说明
    // 20260929 ZJH 一个根因一行红（先红后绿）：空盘时分数缺值带上与节点提示同一句「未找到」（检查项表据此收进「有料穴数」那一行）
    {
        const HImage img = threeParts();
        HImage blank;
        blank.GenImageConst("byte", img.Width(), img.Height());
        Rig rigBlank(blank.ScaleImage(0.0, 90.0));
        REQUIRE(pTool->run(rigBlank.ctx) == ToolStatus::Ok);
        const QVector<CheckItem> itBlank = checkItemsFromList(rigBlank.lst("items"));
        REQUIRE(itBlank.size() == 3);
        CHECK(std::isnan(itBlank[0].dValue));
        CHECK(itBlank[0].strNote.startsWith(QStringLiteral("未找到（minScore=")));
        CHECK(rigBlank.ctx.strError.contains(itBlank[0].strNote));
    }
    // 20260929 ZJH 一个根因一行红：找到了、但全在穴位外（只示教那个空穴：单穴容差 = 模型区短边一半 40，三件都离它 150 以上）——
    // 分数缺值的说明是它自己那一句，不是「未找到」
    {
        ps.set("cavities", QString::fromUtf8(QJsonDocument(QJsonArray{QJsonObject{{"r", rows[2].toDouble()}, {"c", cols[1].toDouble()}}})
                                                 .toJson(QJsonDocument::Compact)));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rigOut(threeParts());
        REQUIRE(pTool->run(rigOut.ctx) == ToolStatus::Ok);
        CHECK(rigOut.n("filled") == 0);
        CHECK(rigOut.n("outside") == 3);
        const QVector<CheckItem> itOut = checkItemsFromList(rigOut.lst("items"));
        REQUIRE(itOut.size() == 3);
        CHECK(std::isnan(itOut[0].dValue));
        CHECK(itOut[0].strNote == QStringLiteral("穴位里一个件都没有，没有分数可评"));
        CHECK_FALSE(rigOut.ctx.strError.contains(QStringLiteral("未找到")));
    }
    // 去掉空穴：三穴都有料，通过
    ps.set("cavities", cavJson(false));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rigFull(threeParts());
    REQUIRE(pTool->run(rigFull.ctx) == ToolStatus::Ok);
    CHECK(rigFull.lst("cavityFilled") == QVariantList{true, true, true});
    CHECK(rigFull.b("ok"));
}
