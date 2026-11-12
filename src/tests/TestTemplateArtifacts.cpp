// 20260909 ZJH U1-e B（设计 §4.4）：loadTemplateArtifacts 的纯逻辑用例——它是模板资产读取的**唯一**实现
// （「检视」链与模板浏览窗两个消费者共用），所以它读到什么、读不到时说什么，都要有用例钉住。
//
// 20260909 ZJH 本用例不构造任何部件：测试进程只有 QCoreApplication（见 TestMain.cpp），而 TemplateArtifacts
// 的硬约束就是"不依赖 QWidget"——这份用例本身即是那条约束的回归保护（哪天有人在里面 include 一个部件头
// 并真去构造，本文件会在链接期/运行期当场翻车）。
//
// 20260909 ZJH 为什么把 Paths::setRoot 换到临时目录：方案里的 modelFile/maskFile 存的是相对 recipes 的路径，
// resolveRecipePath 拿 Paths::recipes() 去拼；不换根就会读写真实构建目录、污染冒烟与手工验收。用完必须还原
// （RootGuard 析构里 setRoot("")），Paths 是**进程级**单例，后面跑到的用例会拿着一个已被删掉的目录当根
#include <doctest/doctest.h>

#include "ModelBox.h"   // 20261109 ZJH R1：转框的四个角（与读侧同一份几何）
#include "Overlay.h"
#include "PathExpand.h"
#include "Paths.h"
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateArtifacts.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>   // 20261112 ZJH 走查 A：改写摘要造「老模型」
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <HalconCpp.h>
#include <memory>   // 20260909 ZJH registry.create 返回 std::unique_ptr<abi::ITool>
#include <cmath>    // 20261109 ZJH R1：std::abs(double)（斜框四角逐个对）

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;
using namespace HalconCpp;

namespace {

// 20260909 ZJH 文件级 static（同 TestNodeSetupController.cpp 顶部那条注释的理由）：局部 QTemporaryDir 在用例
// 函数体结束时就把目录删了，而 Paths 的根是进程级状态；让目录活到测试进程退出，两者生命期才对得上
static QTemporaryDir s_tmpRootDir;

// 20260909 ZJH 进出用例成对切换 Paths 根。用 RAII 而不是在用例末尾写一行还原——REQUIRE 失败会直接抛出，
// 写在末尾的还原会被跳过，后面的用例就拿着一个错误的根跑
struct RootGuard {
    RootGuard() { foundation::Paths::setRoot(s_tmpRootDir.path()); }
    ~RootGuard() { foundation::Paths::setRoot(QString()); }
};

// 20260909 ZJH 算子注册表：插件目录**显式**用 applicationDirPath()+"/plugins/tools"，不能用 Paths::pluginsTools()——
// 后者跟着上面被换掉的根走，临时目录里没有插件 DLL，registry 会是空的，create("ShapeMatch") 直接返回空指针
ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20260909 ZJH 合成零件（与 TestShapeMatch.cpp 的 synthPart 同一张图）：200×200 暗底 + 中央亮矩形 + 右上亮圆，
// 圆打破旋转对称，训练出的轮廓点数足够多（用例要断言"至少有一条点数 > 2 的轮廓"）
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

QVariantMap roiOf(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }

// 20260909 ZJH 方案取构建目录里那份 default.json（含 工位1/形状匹配 这个 ShapeMatch 节点）——与
// TestNodeSetupController.cpp 同一个理由：断言的是"产品真正会加载的那份配方"，节点名/类型对不上时当场失败
bool loadDefaultSolution(Solution* pOut) {
    QString strErr;
    // 20260921 ZJH 取**仓库里那份原件**，不取 exe 旁的。exe 旁的 recipes/ 同时担着"种子"与
    // "用户在界面里配好的现场版"两个角色（见 cmake/QuartzSeedRecipes.cmake 的头注）——
    // 用户 09-20 在软件里给工位加了节点，本文件的用例当场全红而代码一个字没改。
    // 一个"用户本来就该编辑的文件"不能当测试基准
    return pOut->load(QStringLiteral(QUARTZ_REPO_RECIPES) + QStringLiteral("/default.json"), &strErr);
}

// 20260909 ZJH 真训练一份模型资产（不是手工伪造 .model.json）：写参考图 → registry.create("ShapeMatch") →
// applyParams(refImage + modelFile + modelRoi + trainRequest) 触发建模并落盘 <stem>.gshm/.contours.hobj/.model.json。
// 为什么必须真训：loadTemplateArtifacts 的 stem 规则、轮廓平移公式、缺键清单全都要与**算子实际写出来的东西**
// 对得上，伪造的摘要只能证明"我读得懂我自己写的 JSON"
// 返回：真 = 训练成功；strRef/strModel 回传两个绝对路径
// 20260922 ZJH 真训一个**灰度匹配（NCC）**模型，用来钉「写侧与读侧的契约」。
// 为什么不手写一份 .model.json 糊弄过去：那样只测了读侧对我自己编的格式的理解，
// 哪天算子改了写法，用例照样绿——而那正是要拦的事故。
bool trainNccInto(const QString& strDir, QString* pRef, QString* pModel) {
    if (!QDir().mkpath(strDir)) return false;
    const QString strRef = strDir + QStringLiteral("/ncc_ref.png");
    const QString strModel = strDir + QStringLiteral("/ncc_model.ncm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    std::unique_ptr<abi::ITool> pTool = reg().create(QStringLiteral("NccMatch"));
    if (!pTool) return false;
    abi::ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roiOf(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    QString strErr;
    if (!pTool->applyParams(ps, &strErr)) return false;
    *pRef = strRef;
    *pModel = strModel;
    return true;
}

bool trainInto(const QString& strDir, QString* pRef, QString* pModel) {
    if (!QDir().mkpath(strDir)) return false;
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260909 ZJH ITool/ParamSet 都在 quartz::abi 下，显式限定而不是 `using namespace quartz::abi`——
    // 本文件同时用着 abi::OverlayKind 这类限定名，两种写法混用只会让"这个名字到底从哪来"更难认
    std::unique_ptr<abi::ITool> pTool = reg().create(QStringLiteral("ShapeMatch"));
    if (!pTool) return false;
    abi::ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roiOf(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    QString strErr;
    if (!pTool->applyParams(ps, &strErr)) return false;
    *pRef = strRef;
    *pModel = strModel;
    return true;
}

// 20260909 ZJH 把方案里 工位1/形状匹配 的一个键改掉，走 Solution::setParam（真校验，与产品同一条路），
// 失败当场把原因摆出来——用 REQUIRE 会让"参数没设进去"伪装成"读资产失败"，那是最难查的一类假阴性
void setNodeParam(Solution& sol, const QString& strKey, const QVariant& value) {
    QString strErr;
    REQUIRE_MESSAGE(sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), strKey, value, reg(), &strErr),
                    strErr.toStdString());
}

// 20260909 ZJH 数一数某种图元有几个：用例对"叠加里到底有什么"下断言，靠计数而不是靠下标——图元的**顺序**
// 是实现细节（ROI 框、轮廓、负区域、原点十字的先后随实现走），种类与数量才是契约
int countKind(const QVector<abi::OverlayItem>& vec, abi::OverlayKind kind, abi::OverlayColor color) {
    int n = 0;
    for (const abi::OverlayItem& it : vec) {
        if (it.kind == kind && it.color == color) ++n;
    }
    return n;
}

}   // namespace

TEST_CASE("TemplateArtifacts: 未训练两种情形都不成立，原因说人话") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    REQUIRE(sol.station(QStringLiteral("工位1")) != nullptr);
    REQUIRE(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配")) != nullptr);

    // ---- ① 连参考图都没有（refImage 为空）：从没训练过的节点就是这副样子 ----
    // 20260909 ZJH 显式清空而不是依赖 default.json 里那一行：default.json 的 refImage 指向 ${HALCONEXAMPLES}，
    // 那张图在开发机上**存在**，不清空的话本用例走的就不是"没有参考图"这一支，换台没装示例图的机器结论还会翻转
    setNodeParam(sol, QStringLiteral("refImage"), QString());
    const TemplateArtifacts none = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(none.bValid);
    CHECK(none.strError.contains(QStringLiteral("尚未训练")));

    // ---- ② 有参考图但没有 .model.json：训练过旧版本 / 建模从没成功 ----
    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/untrained");
    REQUIRE(QDir().mkpath(strDir));
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    setNodeParam(sol, QStringLiteral("refImage"), strRef);
    setNodeParam(sol, QStringLiteral("modelFile"), strDir + QStringLiteral("/model.gshm"));
    const TemplateArtifacts stale = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(stale.bValid);
    CHECK(stale.strError.contains(QStringLiteral("尚未训练或模型为旧版")));
    CHECK(stale.strError.contains(QStringLiteral("model.model.json")));   // 缺哪个文件必须点名，用户才知道该重训
}

TEST_CASE("TemplateArtifacts: 训练后读齐参考图/ROI框/轮廓/原点十字/摘要，掩模按 maskFile 出现") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/trained");
    QString strRef, strModel;
    REQUIRE(trainInto(strDir, &strRef, &strModel));
    // 算子确实把三份资产都写出来了（stem = modelFile 去扩展名）——下面读的就是这三份
    REQUIRE(QFile::exists(strDir + QStringLiteral("/model.model.json")));
    REQUIRE(QFile::exists(strDir + QStringLiteral("/model.contours.hobj")));
    setNodeParam(sol, QStringLiteral("refImage"), strRef);
    setNodeParam(sol, QStringLiteral("modelFile"), strModel);

    const TemplateArtifacts art = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    REQUIRE_MESSAGE(art.bValid, art.strError.toStdString());
    CHECK(art.strRefPath == strRef);
    CHECK(art.strModelStem == strDir + QStringLiteral("/model"));
    // 参考图真的读进来了（合成零件是 200×200）
    CHECK(static_cast<int>(art.hoRef.Width().L()) == 200);
    CHECK(static_cast<int>(art.hoRef.Height().L()) == 200);

    // ---- 叠加：ROI 框（Info 矩形）恰一个 ----
    CHECK(countKind(art.overlays, abi::OverlayKind::Rect, abi::OverlayColor::Info) == 1);
    // ---- 叠加：模型轮廓（Ok 折线，点数 > 2）至少一条；原点十字是两条**恰好 2 点**的 Ok 折线 ----
    int nContour = 0, nCross = 0;
    for (const abi::OverlayItem& it : art.overlays) {
        if (it.kind != abi::OverlayKind::Polyline || it.color != abi::OverlayColor::Ok) continue;
        if (it.pts.size() == 2) ++nCross; else if (it.pts.size() > 2) ++nContour;
    }
    CHECK(nContour >= 1);
    CHECK(nCross == 2);   // 原点十字：一横一竖，各 2 点（originCross 的形状契约）
    // 20260909 ZJH 十字必须落在**图内**：轮廓与十字都按 .model.json 的训练域重心平移，缺键校验若失效
    // （fromJson 对残缺输入返回空对象、重心静默变 0）它们会全部挤到左上角 (0,0)——这条断言正是那条闸的回归
    for (const abi::OverlayItem& it : art.overlays) {
        if (it.kind == abi::OverlayKind::Polyline && it.color == abi::OverlayColor::Ok && it.pts.size() == 2) {
            CHECK(it.pts.first().x() > 1.0);
            CHECK(it.pts.first().y() > 1.0);
        }
    }

    // ---- 信息行 ----
    CHECK(art.strInfo.contains(QStringLiteral("层数")));
    CHECK(art.strInfo.contains(QStringLiteral("对比度")));

    // ---- 掩模：没设 maskFile 时没有；设上就有 ----
    CHECK_FALSE(art.bHasMask);
    const QString strMask = strDir + QStringLiteral("/mask.hobj");
    HRegion mask;
    mask.GenRectangle1(70.0, 60.0, 130.0, 140.0);
    mask.WriteRegion(strMask.toStdString().c_str());
    setNodeParam(sol, QStringLiteral("maskFile"), strMask);
    const TemplateArtifacts masked = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    REQUIRE_MESSAGE(masked.bValid, masked.strError.toStdString());
    CHECK(masked.bHasMask);
    double dRow = 0.0, dCol = 0.0;
    CHECK(masked.hoMask.AreaCenter(&dRow, &dCol) > 0);   // 读进来的是一块真有面积的区域，不是空对象
}

// 20260917 ZJH 「画区域即训练」（用户 09-17）：提交模型区域前核参考图的四种结论。这一层不碰控制器、不碰视图，只看方案 + 工作图
TEST_CASE("TemplateArtifacts 09-17: 画区域前核参考图——未设 / 文件不在 / 图幅不同要换，图幅相同不动，没有工作图不判") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    const QString strStation = QStringLiteral("工位1");
    const QString strNode = QStringLiteral("形状匹配");
    HImage work;
    work.GenImageConst("byte", 64, 48);

    // 没有工作图：一律 None（没有东西可换，照旧提交）
    CHECK(checkReferenceImage(sol, strStation, strNode, HImage()).why == RefRefresh::None);

    // 未设
    setNodeParam(sol, QStringLiteral("refImage"), QString());
    RefCheck c = checkReferenceImage(sol, strStation, strNode, work);
    CHECK(c.why == RefRefresh::NoRef);
    CHECK(c.strText.contains(QStringLiteral("未设")));

    // 文件不在：相对 recipes 的路径在临时根下还没有这张图
    const QString strRel = QStringLiteral("assets/工位1/形状匹配.ref.png");
    setNodeParam(sol, QStringLiteral("refImage"), strRel);
    c = checkReferenceImage(sol, strStation, strNode, work);
    CHECK(c.why == RefRefresh::Missing);
    CHECK(c.strText.contains(QStringLiteral("不存在")));

    // 图幅不同：盘上放一张 200×200，工作图是 64×48
    const QString strDir = foundation::Paths::recipes() + QStringLiteral("/assets/工位1");
    REQUIRE(QDir().mkpath(strDir));
    const QString strPath = strDir + QStringLiteral("/形状匹配.ref.png");
    synthPart().WriteImage("png", 0, strPath.toStdString().c_str());
    c = checkReferenceImage(sol, strStation, strNode, work);
    CHECK(c.why == RefRefresh::SizeMismatch);
    CHECK(c.strText.contains(QStringLiteral("200×200")));
    CHECK(c.strText.contains(QStringLiteral("64×48")));

    // 图幅相同：不动（用户特意留的金样参考图不能被顺手换掉）
    work.WriteImage("png", 0, strPath.toStdString().c_str());
    c = checkReferenceImage(sol, strStation, strNode, work);
    CHECK(c.why == RefRefresh::None);
    CHECK(c.strText.isEmpty());
}

// ===========================================================================
// 20260922 ZJH 模板窗格通用化：`.model.json` 有**两种方言**，本函数两种都要认。
//   · 轮廓方言（轮廓匹配）：domainCentroidRow/Col + roi{} + 对比度/层数，另有 .contours.hobj
//   · 参考点方言（灰度匹配 / 形变匹配）：refRow/refCol + refLen1/refLen2（模型区半宽/半高），无轮廓文件
// 改之前只认第一种，而且轮廓文件是**无条件**读的：灰度/形变匹配训完之后，读轮廓一路抛到 catch、
// 整份资产作废，于是它们的模板窗格永远空着——建模页给了、训练也能训，唯独看不见自己训出了什么。
// 与之配套，NodeSetupWindow::refreshTemplatePane 的闸也从「类型名 == ShapeMatch」改成了
// needsModeling(规格里有没有 refImage)，与同文件 refreshModelPage 09-19 就在用的那条口径统一。
// ===========================================================================
TEST_CASE("TemplateArtifacts 09-22: 参考点方言（灰度匹配）也读得出来——框/原点十字有，轮廓没有") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/ncc");
    QString strRef, strModel;
    REQUIRE(trainNccInto(strDir, &strRef, &strModel));

    // 写侧的事实：有 .model.json、有 .ncm，**没有** .contours.hobj（那是轮廓匹配独有的）
    REQUIRE(QFile::exists(strDir + QStringLiteral("/ncc_model.model.json")));
    REQUIRE(QFile::exists(strDir + QStringLiteral("/ncc_model.ncm")));
    REQUIRE_FALSE(QFile::exists(strDir + QStringLiteral("/ncc_model.contours.hobj")));

    // loadTemplateArtifacts 只读 refImage/modelFile 这些**参数**、不看节点类型，
    // 所以复用同一个节点、把 modelFile 指到 NCC 那份 stem 上即可
    setNodeParam(sol, QStringLiteral("refImage"), strRef);
    setNodeParam(sol, QStringLiteral("modelFile"), strModel);

    const TemplateArtifacts art = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    REQUIRE_MESSAGE(art.bValid, art.strError.toStdString());   // 改之前这里是 false，错误是「读模型资产失败」
    CHECK(art.strModelStem == strDir + QStringLiteral("/ncc_model"));
    CHECK(static_cast<int>(art.hoRef.Width().L()) == 200);

    // ---- 模型区框：恰一个 Info 矩形，且四角要对得上训练时框的 (60,60)-(140,160) ----
    int nRect = 0;
    for (const abi::OverlayItem& it : art.overlays) {
        if (it.kind != abi::OverlayKind::Rect || it.color != abi::OverlayColor::Info) continue;
        ++nRect;
        REQUIRE(it.pts.size() == 4);
        // pts 是 (x=列, y=行)；参考点方言由 refRow/refCol ± refLen2/refLen1 反推，
        // 应当还原出训练时那个框（允许半个像素的往返误差）
        double dMinX = it.pts[0].x(), dMaxX = it.pts[0].x(), dMinY = it.pts[0].y(), dMaxY = it.pts[0].y();
        for (const QPointF& pt : it.pts) {
            dMinX = qMin(dMinX, pt.x()); dMaxX = qMax(dMaxX, pt.x());
            dMinY = qMin(dMinY, pt.y()); dMaxY = qMax(dMaxY, pt.y());
        }
        INFO("框还原成 行[" << dMinY << "," << dMaxY << "] 列[" << dMinX << "," << dMaxX << "]");
        CHECK(dMinY == doctest::Approx(60.0).epsilon(0.02));
        CHECK(dMaxY == doctest::Approx(140.0).epsilon(0.02));
        CHECK(dMinX == doctest::Approx(60.0).epsilon(0.02));
        CHECK(dMaxX == doctest::Approx(160.0).epsilon(0.02));
    }
    CHECK(nRect == 1);

    // ---- 原点十字在、模型轮廓不在 ----
    int nContour = 0, nCross = 0;
    for (const abi::OverlayItem& it : art.overlays) {
        if (it.kind != abi::OverlayKind::Polyline || it.color != abi::OverlayColor::Ok) continue;
        if (it.pts.size() == 2) ++nCross; else if (it.pts.size() > 2) ++nContour;
    }
    CHECK(nCross == 2);       // 一横一竖
    CHECK(nContour == 0);     // 没有 .contours.hobj，就不该凭空画出轮廓来

    // 十字必须落在图内：缺键校验若失效（fromJson 对残缺输入返回空对象），参考点会静默变 0、十字挤到左上角。
    // 与轮廓方言那条用例同一条闸
    for (const abi::OverlayItem& it : art.overlays) {
        if (it.kind == abi::OverlayKind::Polyline && it.color == abi::OverlayColor::Ok && it.pts.size() == 2) {
            CHECK(it.pts.first().x() > 1.0);
            CHECK(it.pts.first().y() > 1.0);
        }
    }

    // ---- 信息行：说得出模型区，且**不该**冒出轮廓方言才有的「层数/对比度」 ----
    INFO("信息行 = " << art.strInfo.toStdString());
    CHECK(art.strInfo.contains(QStringLiteral("模型区")));
    CHECK(art.strInfo.contains(QStringLiteral("参考点")));
    CHECK_FALSE(art.strInfo.contains(QStringLiteral("层数")));
    CHECK_FALSE(art.strInfo.contains(QStringLiteral("对比度")));
}

TEST_CASE("TemplateArtifacts 09-22: 两种方言都对不上时仍然拒绝，不静默画到左上角") {
    // 20260922 ZJH 放宽必需键校验是这次改动最危险的一处：从"必须有轮廓方言那三个键"变成"两种方言认其一"。
    // 放宽得过头就会让半份 JSON 通过，参考点静默变 0、框与十字全挤到 (0,0)，一条错都不报却全是错的。
    // 这条钉的就是那道闸还在
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/broken");
    REQUIRE(QDir().mkpath(strDir));
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());

    // 一份**两种方言都不是**的摘要：有 refImage，但既没有 domainCentroid*/roi，也没有 refRow/refLen*
    QFile f(strDir + QStringLiteral("/ref.model.json"));
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("{\"refImage\":\"x.png\",\"trainedAt\":\"2026-09-22T00:00:00\"}");
    f.close();

    setNodeParam(sol, QStringLiteral("refImage"), strRef);
    setNodeParam(sol, QStringLiteral("modelFile"), QString());   // stem 退回 refImage
    const TemplateArtifacts art = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(art.bValid);
    INFO("错误文案 = " << art.strError.toStdString());
    CHECK(art.strError.contains(QStringLiteral("不完整")));
}

// 20261109 ZJH R1（用户 11-09「这个矩形不能旋转」）：模型框能转之后，模板窗格的模型区框要按四个斜角画——
// 轮廓方言读摘要 roi 的 rect2 五键（ShapeMatchTool::writeModelJsonTmp），参考点方言读 refPhi（灰度 / 形变匹配的 saveAssets）。
// 同样真训（同上面两条用例的理由：钉写侧与读侧的契约，不手写摘要）
TEST_CASE("R1 模板窗格：转框训完，模型区框是四个斜角（轮廓匹配 / 灰度匹配两种方言）") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    const QVariantMap roiRot{{"row", 100.0}, {"col", 100.0}, {"phi", 0.5}, {"len1", 45.0}, {"len2", 22.0}};   // 20261109 ZJH 转 0.5 rad 的框（罩住亮矩形的一部分边）
    double dRows[4], dCols[4];                                                                                  // 20261109 ZJH 参考图上的四个斜角（真值）
    abi::modelBoxCorners(abi::modelBoxOf(roiRot), dRows, dCols);                                               // 20261109 ZJH 算
    // 20261109 ZJH 两种方言各训一份
    for (const QString strType : {QStringLiteral("ShapeMatch"), QStringLiteral("NccMatch")}) {
        const QString strDir = s_tmpRootDir.path() + QStringLiteral("/rot_") + strType;                       // 20261109 ZJH 各自的目录
        REQUIRE(QDir().mkpath(strDir));
        const QString strRef = strDir + QStringLiteral("/ref.png");                                             // 20261109 ZJH 参考图
        const QString strModel = strDir + (strType == QStringLiteral("ShapeMatch") ? QStringLiteral("/m.gshm") : QStringLiteral("/m.ncm"));   // 20261109 ZJH 模型文件
        synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
        std::unique_ptr<abi::ITool> pTool = reg().create(strType);                                              // 20261109 ZJH 真算子
        REQUIRE(pTool);
        abi::ParamSet ps;                                                                                       // 20261109 ZJH 训练参数
        ps.set("refImage", strRef);
        ps.set("modelFile", strModel);
        ps.set("modelRoi", roiRot);
        ps.set("trainRequest", 1);
        QString strErr;                                                                                         // 20261109 ZJH 训不成的原因
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        setNodeParam(sol, QStringLiteral("refImage"), strRef);                                                  // 20261109 ZJH 读侧按这两个参数找资产
        setNodeParam(sol, QStringLiteral("modelFile"), strModel);
        const TemplateArtifacts art = loadTemplateArtifacts(sol, QStringLiteral("工位1"), QStringLiteral("形状匹配"));
        REQUIRE_MESSAGE(art.bValid, art.strError.toStdString());
        int nRect = 0;                                                                                          // 20261109 ZJH 模型区框个数
        for (const abi::OverlayItem& it : art.overlays) {
            if (it.kind != abi::OverlayKind::Rect || it.color != abi::OverlayColor::Info) continue;            // 20261109 ZJH 只看模型区框
            ++nRect;
            REQUIRE(it.pts.size() == 4);
            // 20261109 ZJH 四个角逐个对（pts 是 (x = 列, y = 行)；写读两侧同一份几何，逐位相等）
            for (int k = 0; k < 4; ++k) {
                INFO(strType.toStdString() << " 角 " << k << "：(" << it.pts[k].y() << ", " << it.pts[k].x() << ") 应为 (" << dRows[k] << ", " << dCols[k] << ")");
                CHECK(std::abs(it.pts[k].x() - dCols[k]) < 1e-6);
                CHECK(std::abs(it.pts[k].y() - dRows[k]) < 1e-6);
            }
        }
        CHECK(nRect == 1);
    }
}

// 20261112 ZJH 走查 A（金字塔层轮廓画在图外）：loadModelContoursByLevel 原来原样交回 GetShapeModelContours(n)——模型坐标系（原点 = 参考点），
// 画到参考图上就整体落在图的左上角外面。要钉的事实：① 第 1 层与 loadReferenceContours（训练时那份、已平移到参考位置）重合；
// ② 每一层的外接框中心都落在参考位置附近、尺度与第 1 层一致（高层的坐标是不是要按 2^(n-1) 放大，用这条用例的实测钉住，不凭推断）；
// ③ 摘要里没有重心键（老模型）时不画，并把原因说出来（不画到图外）
namespace {
// 20261112 ZJH 一组图元的外接框（折线点：x = 列、y = 行）；没有点时 bValid 为假
struct LevelBox {
    bool bValid = false;                                  // 有没有点
    double dMinX = 0, dMaxX = 0, dMinY = 0, dMaxY = 0;    // 外接框四边
    double cx() const { return (dMinX + dMaxX) / 2.0; }   // 中心列
    double cy() const { return (dMinY + dMaxY) / 2.0; }   // 中心行
    double w() const { return dMaxX - dMinX; }            // 宽
    double h() const { return dMaxY - dMinY; }            // 高
};
LevelBox boxOfPolylines(const QVector<abi::OverlayItem>& vec) {
    LevelBox b;   // 20261112 ZJH 结果
    for (const abi::OverlayItem& it : vec) {
        if (it.kind != abi::OverlayKind::Polyline) continue;   // 20261112 ZJH 只看折线
        for (const QPointF& p : it.pts) {
            if (!b.bValid) { b.bValid = true; b.dMinX = b.dMaxX = p.x(); b.dMinY = b.dMaxY = p.y(); continue; }
            b.dMinX = qMin(b.dMinX, p.x()); b.dMaxX = qMax(b.dMaxX, p.x());
            b.dMinY = qMin(b.dMinY, p.y()); b.dMaxY = qMax(b.dMaxY, p.y());
        }
    }
    return b;
}
}   // namespace

TEST_CASE("walkfix3 A 金字塔层轮廓摆在参考位置：第 1 层与参考轮廓重合，每层外接框中心在参考位置附近、尺度与第 1 层一致") {
    RootGuard guard;
    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/levels_placed");
    QString strRef, strModel;
    REQUIRE(trainInto(strDir, &strRef, &strModel));
    const QString strStem = strDir + QStringLiteral("/model");   // 20261112 ZJH 模型资产主干名
    QString strErr;
    const QVector<QVector<abi::OverlayItem>> levels = loadModelContoursByLevel(strStem, &strErr);
    REQUIRE_MESSAGE(levels.size() >= 2, strErr.toStdString());   // 20261112 ZJH 夹具：合成零件训出至少两层
    const QVector<abi::OverlayItem> ref = loadReferenceContours(strStem, abi::OverlayColor::Ok);   // 20261112 ZJH 参考位置上的轮廓（训练时那份）
    const LevelBox bRef = boxOfPolylines(ref);
    REQUIRE(bRef.bValid);
    // ---- 第 1 层与参考轮廓重合 ----
    const LevelBox b1 = boxOfPolylines(levels.first());
    REQUIRE(b1.bValid);
    INFO("参考轮廓 中心(" << bRef.cx() << "," << bRef.cy() << ") 宽高(" << bRef.w() << "," << bRef.h() << ")；第 1 层 中心(" << b1.cx() << "," << b1.cy() << ") 宽高(" << b1.w() << "," << b1.h() << ")");
    CHECK(std::abs(b1.cx() - bRef.cx()) < 2.0);
    CHECK(std::abs(b1.cy() - bRef.cy()) < 2.0);
    CHECK(std::abs(b1.w() - bRef.w()) < 0.1 * bRef.w() + 2.0);
    CHECK(std::abs(b1.h() - bRef.h()) < 0.1 * bRef.h() + 2.0);
    // ---- 每一层：中心落在参考位置附近、尺度与第 1 层一致（高层轮廓点更稀，外接框可略小：留 25% 余量）----
    for (int n = 2; n <= levels.size(); ++n) {
        const LevelBox bn = boxOfPolylines(levels.at(n - 1));
        REQUIRE(bn.bValid);
        INFO("第 " << n << " 层 中心(" << bn.cx() << "," << bn.cy() << ") 宽高(" << bn.w() << "," << bn.h() << ")");
        CHECK(std::abs(bn.cx() - bRef.cx()) < 0.15 * bRef.w() + 3.0);
        CHECK(std::abs(bn.cy() - bRef.cy()) < 0.15 * bRef.h() + 3.0);
        CHECK(bn.w() > 0.75 * bRef.w());
        CHECK(bn.w() < 1.25 * bRef.w());
        CHECK(bn.h() > 0.75 * bRef.h());
        CHECK(bn.h() < 1.25 * bRef.h());
    }
}

TEST_CASE("walkfix3 A 摘要里没有重心 / 参考点键（老模型）：层次轮廓不画，原因说出来，不画到图外") {
    RootGuard guard;
    const QString strDir = s_tmpRootDir.path() + QStringLiteral("/levels_old");
    QString strRef, strModel;
    REQUIRE(trainInto(strDir, &strRef, &strModel));
    const QString strStem = strDir + QStringLiteral("/model");   // 20261112 ZJH 模型资产主干名
    // 20261112 ZJH 把摘要改成「老模型」：去掉重心键（模型文件 .gshm 照旧在）
    QFile f(strStem + QStringLiteral(".model.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    o.remove(QStringLiteral("domainCentroidRow"));
    o.remove(QStringLiteral("domainCentroidCol"));
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(o).toJson());
    f.close();
    QString strErr;
    const QVector<QVector<abi::OverlayItem>> levels = loadModelContoursByLevel(strStem, &strErr);
    CHECK(levels.isEmpty());                              // 20261112 ZJH 不画
    CHECK(strErr.contains(QStringLiteral("重心")));        // 20261112 ZJH 并说原因
}
