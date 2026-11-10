// 20260903 ZJH 形状匹配：合成参考图训练（applyParams 里的唯一重活）→ 平移旋转后的图上找到并给出位姿/基准系；
// 20260907 ZJH SM Task 3 修复轮 1：模型落盘后缀由 .shm 改为 .gshm——.gshm 落盘后第二个实例只靠 modelFile 就能用；无模型 ConfigError；load(save()) 恒等
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20261029 ZJH 全仓审核 P3a：transformBasePoint（row/col 改发实际像素位置，按像素口径核 base）
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>   // 20260920 ZJH 增量重训用例靠文件时间戳判「有没有重训」，两次写之间要拉开分辨率
#include <QJsonDocument>   // 20260909 ZJH U1-d 终审 C1/C2：新用例要读回 <stem>.model.json 核对摘要与重心
#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <thread>          // 20260909 ZJH U1-d 终审 C1：两个工具实例在两个线程里并发训练同一组资产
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
// 20260907 ZJH C1：带标签的临时目录，四个新用例各自隔离；旧用例内联 QDir::tempPath()+UUID 的写法原样保留不动
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 20260903 ZJH 合成零件：200×200 暗底，中央一块 60×40 亮矩形 + 右上角一个亮圆（打破旋转对称，角度才唯一）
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
// 20260907 ZJH C1：绕 (100,100) 转 dAngleDeg、按 dScale 缩放、再平移 (dRow, dCol)；dScale 缺省 1.0，
// 沿用原 3 参版本对旧用例（不传 dScale）的行为，HomMat2dTranslate(Tx,Ty) 的 Tx 对应行（本文件已证）
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg, double dScale = 1.0) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dScale(dScale, dScale, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20260907 ZJH C1：一套「训练完可跑」的上下文——表 + 帧 + 上下文，节点名固定「形状匹配」，四个新用例共用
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
TEST_CASE("形状匹配: 训练 → 位姿与基准系正确 → .gshm 落盘 → 第二个实例直接读模型；无模型 ConfigError") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "定位");
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_shapematch_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));                          // 没参考图也没模型：允许，run 时 ConfigError
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage = synthPart();
    ResultTable table;
    table.setImage("图像源", "image", pFrame->hoImage);
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "形状匹配";
    CHECK(pTool->run(ctx) == ToolStatus::ConfigError);
    CHECK(ctx.strError.contains("未训练"));
    // 20260903 ZJH 训练：refImage + ROI + trainRequest 变化
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strDir + QStringLiteral("/model.contours.hobj")));
    CHECK(QFile::exists(strDir + QStringLiteral("/model.model.json")));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                          // 原图上找：位姿 (100,100,0)
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(110.0).epsilon(0.02));   // ROI 几何中心 (100,110)
    CHECK(std::abs(table.scalar("形状匹配.angle")[0].toDouble()) < 1.0);
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.9);
    CHECK(table.scalar("形状匹配.ok")[0].toBool());
    // 20260907 ZJH SM Task 3 修复：brief 原文把这三条新断言排在训练之后、本轮 run() 之前——但 count/scaleRow/clutterScore
    // 是 run() 的输出字段，训练本身不碰结果表，那个位置读到的仍是文件顶部 ConfigError 早退时写的默认值（count=0/NaN），
    // 跟实现对不对无关，恒定失败。挪到本轮 run() 成功之后再读，才是这三个字段第一次有意义的取值
    CHECK(table.scalar("形状匹配.count")[0].toInt() == 1);
    CHECK(table.scalar("形状匹配.scaleRow")[0].toDouble() == doctest::Approx(1.0).epsilon(0.01));
    CHECK(std::isnan(table.scalar("形状匹配.clutterScore")[0].toDouble()));   // 未启用负区域 = NaN
    REQUIRE(table.hasFrameMat("形状匹配.base"));
    // 20260903 ZJH 平移 (20,15) 旋转 10°：位姿跟着走，base 把参考图上的点映射到当前图
    HImage img2 = moved(synthPart(), 20.0, 15.0, 10.0);
    table.setImage("图像源", "image", img2);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.8);
    const HHomMat2D base = table.frameMat("形状匹配.base");
    // 20260903 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载是 double AffineTransPoint2d(double Px, double Py, double* Qy) const——
    // 只带一个出参 Qy，变换后的第一个坐标由返回值给出，不是原计划的 (Px,Py,*Qx,*Qy) 四参数形式。Px/Py 仍按本项目一贯的 row/col
    // 顺序传入（base 由 VectorAngleToRigid(Row,Column,...) 构造），故返回值对应 RowTrans、*Qy 对应 ColTrans
    double dCol = 0;
    const double dRow = base.AffineTransPoint2d(100.0, 100.0, &dCol);      // 旋转中心 (100,100) 只平移
    CHECK(dRow == doctest::Approx(120.0).epsilon(0.02));
    CHECK(dCol == doctest::Approx(115.0).epsilon(0.02));
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("形状匹配.overlay"));
    REQUIRE(!ov.isEmpty());
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].color == OverlayColor::Ok);
    CHECK(ov[0].pts.size() >= 20);
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("形状匹配.items"));
    // 20260907 ZJH SM Task 3 修复：countMin 缺省是 1（Task 2 既定默认，不是本任务改的），run() 只要 countMin>0
    // 就会多出一条「个数」检查项（brief Step 3 原文如此），这里之前只找到 1 个实例、countMin=1 恰好通过，
    // 老断言的 1 项改成 2 项——不是放宽判定，是老断言没跟上 Task 2 引入的 countMin 缺省值
    REQUIRE(items.size() == 2);
    CHECK(items[0].strName == "分数");
    CHECK(items[0].bOk);
    CHECK(items[1].strName == "个数");
    CHECK(items[1].bOk);
    // 20260903 ZJH 找不到：空白图 → found=false、ok=false、状态仍 Ok（业务结果）、轮廓红色画在上一次位姿? 不——不画
    HImage blank; blank.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", blank);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("形状匹配.found")[0].toBool());
    CHECK_FALSE(table.scalar("形状匹配.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("形状匹配.overlay")).isEmpty());
    // 20260907 ZJH SM Task 3 修复轮 1：第二个实例只给 modelFile 与 modelRoi，不给 refImage，直接读 .gshm——
    // 重建 base 用的参考原点这次是从 <stem>.model.json 里的训练域重心读回来的（loadModel/readModelJson），
    // 不是拿 modelRoi 现算
    // 20260909 ZJH C1/C2 修复轮 1（评审 A，措辞订正）：上一句原先还写着「modelRoi 只用来满足 ParamSpec 校验，
    // 取值是否等于训练时的 ROI 不影响 base」——U1-d 终审 C2 之后这话不成立了：ROI 四角是 paramDigest 的一部分，
    // 消费侧的 modelRoi **必须与训练时一致**，否则 loadModel 判摘要不匹配、直接拒绝复用。改正为：
    // modelRoi 必须与训练时一致（进 paramDigest），而 base 的参考原点仍旧从 .model.json 的重心读回，不拿 ROI 现算
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    ps2.set("minScore", 0.6);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    table.setImage("图像源", "image", img2);
    ToolContext ctx2(rc); ctx2.strNode = "形状匹配";
    CHECK(pOther->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
    // 20260907 ZJH 修复轮 1（评审 Important 1）：loadModel() 是生产路径（每次方案重载都走它），也是本任务改动最大的
    // 地方——原点从 .model.json 里的训练域重心读回来，不再是 ROI 中心。此前只查 found/angle，即便 readModelJson
    // 读到 0,0 这套断言也照样绿；补上与第一个实例同款的 base 断言（第一个实例也没有直接断言 row/col 原始字段——
    // "row"/"col" 字段是模型原点 hom(0,0) 的像位置，不等于 (120,115)；(120,115) 是 base 把参考图点 (100,100)
    // [相对原点偏移 (0,-10)] 映到当前图的结果，只能靠 base.AffineTransPoint2d 验，钉死加载路径重建的原点是对的
    const HHomMat2D base2 = table.frameMat("形状匹配.base");
    double dCol2 = 0;
    const double dRow2 = base2.AffineTransPoint2d(100.0, 100.0, &dCol2);      // 旋转中心 (100,100) 只平移
    CHECK(dRow2 == doctest::Approx(120.0).epsilon(0.02));
    CHECK(dCol2 == doctest::Approx(115.0).epsilon(0.02));
}
// 20260904 ZJH 终审 C1 回归：base 的参考原点必须**跟着当前这份模型走**。旧实现里，只改 modelRoi 而不递增 trainRequest 时，
// applyParams 会把按**旧区域**训出来的 .shm 原样读回来，run() 却拿**新区域**中心当参考原点算 base ——
// 找得到、分数正常、一条错都不报，但 base 平白多出两个区域中心之差的常量平移，下游卡尺/找圆的 ROI 全体偏移。
// 本用例钉死两条允许的出路：有参考图就当场重训；没有参考图就作废模型报 ConfigError。「旧模型 + 新原点」一条也不许留
TEST_CASE("形状匹配: 改 modelRoi 不重训——有参考图当场重训、无参考图 ConfigError，绝不复用旧模型") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_shapematch_roi_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260904 ZJH 区域 A：外接矩形 (60,60)-(140,160)，中心 (100,110) —— HALCON 把模型原点放在这里，找到的 row/col 就是它
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage = synthPart();
    ResultTable table;
    table.setImage("图像源", "image", pFrame->hoImage);
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "形状匹配";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(110.0).epsilon(0.02));   // 原点 = 区域 A 中心
    // 20260904 ZJH 区域 B：外接矩形 (60,50)-(140,160)，中心 (100,105) —— 只改 modelRoi，trainRequest 一动不动。
    // 参考图还在，所以正确行为是「当场按区域 B 重训」，找到的原点随之变成 105
    ps.set("modelRoi", roi(60, 50, 140, 160));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(105.0).epsilon(0.02));   // 旧实现这里仍是 110
    // 20260904 ZJH 决定性断言：参考图与当前图是同一张，模型又是按当前区域训的，所以 base 必须是单位阵。
    // 旧实现的 base = VectorAngleToRigid(区域B中心, 找到的旧模型原点) = 列方向 +5 的平移，这条会当场炸
    const HHomMat2D base = table.frameMat("形状匹配.base");
    double dColOut = 0;
    const double dRowOut = base.AffineTransPoint2d(30.0, 40.0, &dColOut);
    CHECK(dRowOut == doctest::Approx(30.0).epsilon(0.01));
    CHECK(dColOut == doctest::Approx(40.0).epsilon(0.01));
    // 20260904 ZJH 另一半：没有参考图可重训时必须作废模型。第二个实例只给 modelFile + 区域 B（与盘上那份 .shm 配套），
    // 先跑通一轮证明模型读得动；再把区域改回 A 而不递增 trainRequest —— 这时只能报 ConfigError，绝不许静默复用
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 50, 140, 160));
    ps2.set("minScore", 0.6);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    ToolContext ctx2(rc); ctx2.strNode = "形状匹配";
    REQUIRE(pOther->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(105.0).epsilon(0.02));
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());   // 参数本身合法，applyParams 不算失败
    CHECK(pOther->run(ctx2) == ToolStatus::ConfigError);                        // 不合格的是「当前没有可用模型」这个状态
    CHECK(ctx2.strError.contains("模型区域"));
    CHECK_FALSE(table.scalar("形状匹配.ok")[0].toBool());                        // 提前 return 也留下显式的 ok=false
    CHECK_FALSE(table.scalar("形状匹配.found")[0].toBool());
}
TEST_CASE("形状匹配: 参数分层与 load(save()) 恒等；坏参考图路径报错但不崩") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    int nField = 0, nExpert = 0, nJudge = 0;
    bool bRoiShape = false;
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.tier == ParamTier::Field) ++nField; else if (s.tier == ParamTier::Expert) ++nExpert; else if (s.tier == ParamTier::Judge) ++nJudge;
        // 20261109 ZJH R1（用户 11-09「这个矩形不能旋转」）：模型框规格 rect1 → rect2（能转；老四键值读作转角 0，见 TestModelBoxRotate）
        if (s.strKey == "modelRoi") { CHECK(s.type == ParamType::Roi); bRoiShape = !s.lstEnumText.isEmpty() && s.lstEnumText[0] == "rect2"; }
        CHECK_FALSE(s.strGroup.isEmpty());
    }
    // 20260912 ZJH A3-T1：查找组新增 searchMode / searchRoi（可选搜索区域，缺省 full 与加它们之前逐位一致），现场层 18 → 20
    // 20260917 ZJH 用户 09-17「像基恩士一样干净」：editMask / editClutter / maxOverlap / sortBy / 缩放 7 项共 11 行挪专家档，现场 20 → 9、专家 22 → 33
    // 20260920 ZJH 用户 09-20「取消检视」：现场档 9 → 8。检视是一个独占视图的会话态，
    // 一开就把顶栏的换图/抓帧/试跑/运行到此四颗键一起灰掉，与「一张接一张地测」直接冲突
    // 20260921 ZJH 用户 09-21「金字塔要开放出来」：金字塔层数放回现场档，8 -> 9
    // 20260921 ZJH 用户 09-21 拿华睿 VisionPLUS 的 demo 对照之后（「他画好 ROI 直接就能提取到边缘轮廓
    // 十分稳定迅速，反观你写的要各种调参」）：**轮廓提取这一组当天下午被我误藏进 Hidden，现在放回来**，
    // 并新增「幅值和下限」。现场档 9 → 12：颗粒度（edgeAlpha，原「轮廓平滑」）、
    // 最短轮廓长度（从专家档提上来）、幅值和下限（新增）。
    // 为什么这三项配得上现场档：实测同一张 20 MP 点阵图，光把颗粒度从 1.5 调到 4，
    // 首层模型点数就从 322626 掉到 11062（29 倍）、训练从 25.7 s 掉到 4.3 s——
    // 它们决定这个工具在一张图上能不能用，而不是"精调"
    // 20261103 ZJH 用户 11-03「轮廓匹配杂点太多还要人工优化」：「模板提取」（modelSource，加了「自动」档）从专家档升去现场档，现场 12 → 13、专家 17 → 16
    CHECK(nField == 13);   // 模型2 + 查找6 + 建模2(numLevels modelSource) + 轮廓提取3(edgeAlpha minContourLen minContourMag)
    // 20260920 ZJH 用户 09-20「从轮廓建模」：专家档 33 → 39（建模方式 + Canny 四参 + 只留最长几条）
    // 20260921 ZJH 用户 09-21「减少参数」：23 个移进 Hidden 档（不渲染，但键与值都留着），专家 40 → 11。
    // 为什么是"移"而不是"删"：删键会让 link::toolSpecsCompatible 的键集合对不上 → 从机没同步升就停线；
    // 也会让 buildInputsJson 的摘要失配 → 现场模型全量重训。移档两样都不碰（tier 不进 ParamSignature）
    // 本条数的是**规格**，比 TestPropertyModel 多一个「输入图键」：那边数的是 PropertyModel 的行，
    // 而 reload 里有一条 09-18 的硬覆盖把它算进现场档
    // 20260921 ZJH 同上那一轮：edgeLow / edgeHigh / keepLongest / templateSmooth / minSize 五项
    // 从 Hidden 放回专家档（它们和颗粒度是同一条流水线上的），minContourLen 则升去现场档，
    // 专家 12 → 16
    // 20260928 ZJH ⑤b：专家档 16 → 17，加「逐个检测」perInstance（引擎读的键，不进建模摘要 buildInputsJson，老资产不重训；
    // 放专家档不放现场档：现场档是用户 09-17 精选的，Ruling ⑤b-u）
    CHECK(nExpert == 16);  // 原 12 + 放回的 5（edgeLow edgeHigh keepLongest templateSmooth minSize）− 升去现场档的 1（minContourLen）+ perInstance − 升去现场档的 modelSource（11-03）
    CHECK(nJudge == 2);    // scoreMin countMin
    CHECK(bRoiShape);
    ParamSet ps;
    ps.set("minScore", 5.0);                                            // 钳到 1
    ps.set("angleExtent", 360.0);
    ps.set("subpixel", "least_squares");
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("minScore").toDouble() == doctest::Approx(1.0));
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    ps.set("refImage", "Z:/nope/nothing.png");
    ps.set("modelRoi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 50.0}, {"c2", 50.0}});
    ps.set("trainRequest", 7);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));                       // 读不到参考图：applyParams 报错，不抛
    CHECK(strErr.contains("nothing.png"));
    // 20260907 ZJH SM Task 2：两键区间关系 validate 管不了，fromSet 自己补；文案要点名键
    ParamSet psBad;
    psBad.set("scaleMode", "iso"); psBad.set("isoScaleMin", 1.2); psBad.set("isoScaleMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains("isoScaleMin"));
    ParamSet psBad2;
    psBad2.set("contrastLow", 50); psBad2.set("contrast", 20);
    CHECK_FALSE(pTool->applyParams(psBad2, &strErr));
    CHECK(strErr.contains("contrastLow"));
    // 20260907 ZJH 修复轮 1（终审 Important）：fromJson 没有返回值通道给调用方，fromSet 拒绝时必须原地保留旧参数，
    // 不能在成员被逐个覆盖到一半时就地报废。先记一份"坏值加载之前"的快照：contrast/contrastLow 走到这里都还没
    // 被显式设过，仍是缺省值 0——先坐实这一点，后面的相等断言才不是巧合
    QJsonObject oBeforeBadLoad; pTool->save(oBeforeBadLoad);
    const int nContrastBefore = oBeforeBadLoad.value("contrast").toInt();
    const int nContrastLowBefore = oBeforeBadLoad.value("contrastLow").toInt();
    // 20260921 ZJH 对比度缺省由用户 09-21 定成 20（原 0 = auto）；contrastLow 仍是 0
    CHECK(nContrastBefore == 20);
    CHECK(nContrastLowBefore == 0);
    QJsonObject badJson = oBeforeBadLoad;
    // 20260921 ZJH 坏值必须与**当前值**不同，否则下面那句「被拒之后保留旧值」会变成恒真。
    // 原先写的是 contrast=20，而 20 正好成了新缺省 —— 缺省一改，这条用例就悄悄测不到东西了
    badJson["contrastLow"] = 90; badJson["contrast"] = 40;   // 违反 contrastLow ≤ contrast，且两者都不等于当前值
    pTool->load(badJson);                                     // load() 没有返回值通道，坏值只能被拒绝并原地保留旧参数
    QJsonObject o3; pTool->save(o3);
    CHECK(o3.value("contrast").toInt() == nContrastBefore);
    CHECK(o3.value("contrastLow").toInt() == nContrastLowBefore);
    CHECK(o3.value("contrast").toInt() == 20);    // 20260921 ZJH 新缺省
    CHECK(o3.value("contrastLow").toInt() == 0);
    // 20260907 ZJH 修复轮 1：补齐此前没测到的两条区间关系——aniso 的行/列缩放范围、clutterContrast≥minContrast
    // 20260921 ZJH 各向异性已证实是训练期的组合爆炸源（用户 09-21 当场卡住，抓栈坐实在
    // TrainGenericShapeModel 里，烧掉 415 秒 CPU；五家参考软件一个都没有这个能力）。
    // 我一度把这一档删掉、随后撤回——删枚举值救不了老方案（validate 在 fromSet 之前就拒值），
    // 而且砍现有能力是产品决定。这条用例因此原样保留；真要删得连迁移一起做
    ParamSet psBad3;
    psBad3.set("scaleMode", "aniso"); psBad3.set("scaleRowMin", 1.2); psBad3.set("scaleRowMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad3, &strErr));
    CHECK(strErr.contains("scaleRowMin"));
    ParamSet psBad4;
    psBad4.set("scaleMode", "aniso"); psBad4.set("scaleColMin", 1.2); psBad4.set("scaleColMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad4, &strErr));
    CHECK(strErr.contains("scaleColMin"));
    ParamSet psBad5;
    psBad5.set("clutterContrast", 10); psBad5.set("minContrast", 20);
    CHECK_FALSE(pTool->applyParams(psBad5, &strErr));
    CHECK(strErr.contains("clutterContrast"));
    // 20260917 ZJH 大图训练失败复盘（红外同轴光 AA 区 20 MP 图）：现场把最小对比度设成 30、低阈 10，HALCON 训练时抛
    // #8675「Neither contrast_low nor contrast_high can be smaller than min_contrast」，用户看到的是一句英文。原来只拦了
    // 「低阈 ≤ 高阈」与「杂波 ≥ 最小对比度」，漏了「最小对比度 ≤ 低阈」；低阈为 0（auto）时算子把低阈设成高阈，所以要与高阈比
    ParamSet psBad6;
    psBad6.set("contrastLow", 10); psBad6.set("contrast", 50); psBad6.set("minContrast", 30);
    CHECK_FALSE(pTool->applyParams(psBad6, &strErr));
    CHECK(strErr.contains("minContrast"));
    ParamSet psBad7;   // 低阈 auto、高阈 20、最小对比度 30：等效低阈 = 高阈 20 < 30，同样拒绝
    psBad7.set("contrast", 20); psBad7.set("minContrast", 30);
    CHECK_FALSE(pTool->applyParams(psBad7, &strErr));
    CHECK(strErr.contains("minContrast"));
    {   // 相等允许；最小对比度给了而两个阈值都是 auto 也允许（HALCON 自己估阈值时会照顾 min_contrast）
        std::unique_ptr<ITool> pEq = registry.create("ShapeMatch");
        REQUIRE(pEq);
        ParamSet psEq; psEq.set("contrastLow", 30); psEq.set("contrast", 50); psEq.set("minContrast", 30);
        CHECK_MESSAGE(pEq->applyParams(psEq, &strErr), strErr.toStdString());
        // 20260921 ZJH 显式给 contrast=0（自动）：本子用例测的就是"高阈交给自动"那条路。
        // 缺省改成 20 之后不写这一句的话，minContrast 30 > 高阈 20 会被跨键校验拒掉，
        // 红的原因就从"自动路径不通"变成"缺省变了"，完全不是一回事
        ParamSet psAuto; psAuto.set("contrast", 0); psAuto.set("minContrast", 30);
        CHECK_MESSAGE(pEq->applyParams(psAuto, &strErr), strErr.toStdString());
    }
    // 20260907 ZJH 修复轮 1：拒绝之后紧跟一次合法调用必须照常成功——证明局部对象没有把工具卡在半成品状态。
    // 用一个全新工具实例单独验证（不复用 pTool），避免与本用例前面 refImage/trainRequest 的历史状态互相干扰
    // （pTool 此刻 trainRequest 还停在上面「读不到参考图」那次失败训练遗留的 7，若在它上面接一个没写 trainRequest 的
    // ParamSet，validate() 会把 trainRequest 填回缺省 0，被 applyParams 误判成"trainRequest 变了"而触发重训，
    // 这是与本次修复无关的既有调用惯例，不是 fromSet 半成品的证据，所以换一个从未成功过的干净实例来测）
    std::unique_ptr<ITool> pClean = registry.create("ShapeMatch");
    ParamSet psCleanBad;
    psCleanBad.set("scaleMode", "iso"); psCleanBad.set("isoScaleMin", 1.2); psCleanBad.set("isoScaleMax", 0.8);
    CHECK_FALSE(pClean->applyParams(psCleanBad, &strErr));
    ParamSet psGood;
    psGood.set("minScore", 0.6);
    CHECK(pClean->applyParams(psGood, &strErr));
}
TEST_CASE("形状匹配: 各向同性缩放——scaleRow 反映真值、base 含尺度且 scale=1 时与刚体公式一致") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("scale");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1);
    // 20260921 ZJH 用户 09-21 把四个缺省定成了他产线的值（起始角 0 / 角度范围 5 / 最短轮廓 20 / 对比度 20）。
    // 本用例要测的是**匹配本身**，不是产品缺省，所以把它依赖的条件显式写出来 ——
    // 不写的话，缺省一改这条就红，而红的原因与它想钉的事毫无关系（这正是 09-21 这一轮踩到的）
    ps.set("angleStart", -25.0); ps.set("angleExtent", 50.0);   // 这条合成的是转 15° 的件
    ps.set("minScore", 0.5); ps.set("scaleMode", "iso"); ps.set("isoScaleMin", 0.8); ps.set("isoScaleMax", 1.4);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(moved(synthPart(), 5.0, -8.0, 15.0, 1.2));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    CHECK(rig.d("scaleRow") == doctest::Approx(1.2).epsilon(0.02));
    CHECK(rig.d("scaleCol") == doctest::Approx(1.2).epsilon(0.02));
    CHECK(rig.d("angle") == doctest::Approx(15.0).epsilon(0.02));
    // 20260907 ZJH 真值：参考图点 (100,110)（训练域重心）经同一变换应落到哪——用 HALCON 自己的矩阵算，不手推三角函数
    HHomMat2D truth; truth.HomMat2dIdentity();
    truth = truth.HomMat2dRotate(15.0 * 3.14159265358979 / 180.0, 100.0, 100.0);
    truth = truth.HomMat2dScale(1.2, 1.2, 100.0, 100.0);
    truth = truth.HomMat2dTranslate(5.0, -8.0);
    double dTc = 0; const double dTr = truth.AffineTransPoint2d(100.0, 110.0, &dTc);
    const HHomMat2D base = rig.table.frameMat("形状匹配.base");
    double dBc = 0; const double dBr = base.AffineTransPoint2d(100.0, 110.0, &dBc);
    CHECK(dBr == doctest::Approx(dTr).epsilon(0.003));   // 约 0.3 px
    CHECK(dBc == doctest::Approx(dTc).epsilon(0.003));
    // 尺度 1 时 base 与旧刚体公式逐元素相等
    ps.set("scaleMode", "none");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 建模输入变了：当场重训
    rig.setImage(moved(synthPart(), 20.0, 15.0, 10.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const HHomMat2D base2 = rig.table.frameMat("形状匹配.base");
    // 20261029 ZJH 全仓审核 P3a：row/col 改发参考点的实际像素位置后，「旧刚体公式」要按像素口径建（两端各 +0.5，与位置修正同一口径）——
    // base 本身逐元素不变才是这条要钉的事；原来直接拿 row/col 建是因为那时 row/col 就是 HALCON 位姿原值
    HHomMat2D rigid; rigid.VectorAngleToRigid(100.5, 110.5, 0.0, rig.d("row") + 0.5, rig.d("col") + 0.5, rig.d("angle") * 3.14159265358979 / 180.0);
    const HTuple htA = base2.ConvertToTuple(), htB = rigid.ConvertToTuple();
    REQUIRE(htA.Length() == 6);
    for (Hlong i = 0; i < 6; ++i) CHECK(htA[i].D() == doctest::Approx(htB[i].D()).epsilon(1e-6));
}
TEST_CASE("形状匹配: 原点偏移——row/col 相对无偏移恰好移动 R(θ)·(10,20)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("origin");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    // 20260921 ZJH 这条合成的是转 30° 的件，显式给角度窗：用户 09-21 把 angleExtent 缺省定成 5°，
    // 靠缺省的全圆搜索来覆盖旋转的写法从此不成立（那也不该是本用例要依赖的东西）
    ps.set("angleStart", -45.0); ps.set("angleExtent", 90.0);
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(moved(synthPart(), 20.0, 15.0, 30.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double dRow0 = rig.d("row"), dCol0 = rig.d("col"), dAngle = rig.d("angle") * 3.14159265358979 / 180.0;
    ps.set("originRow", 10.0); ps.set("originCol", 20.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    // 20260907 ZJH 原点在模型坐标系里向 (+10 行, +20 列) 偏移，找到的原点位置 = 无偏移位置 + R(θ)·(10,20)。
    // HALCON 行列系的旋转：row' = row·cosθ − col·sinθ，col' = row·sinθ + col·cosθ（与 hom_mat2d_rotate 一致，角度正向 = 逆时针）
    const double dExpRow = dRow0 + 10.0 * std::cos(dAngle) - 20.0 * std::sin(dAngle);
    const double dExpCol = dCol0 + 10.0 * std::sin(dAngle) + 20.0 * std::cos(dAngle);
    CHECK(rig.d("row") == doctest::Approx(dExpRow).epsilon(0.001));
    CHECK(rig.d("col") == doctest::Approx(dExpCol).epsilon(0.001));
    // 同一张图，base 把参考图上「偏移后的原点」(110,130) 映到找到的 row/col
    // 20261029 ZJH 全仓审核 P3a：row/col 是实际像素位置，按下游消费 base 的像素口径（transformBasePoint）映；原来用 point_2d 口径映到 HALCON 位姿原值
    const HHomMat2D base = rig.table.frameMat("形状匹配.base");
    const BasePoint ptB = transformBasePoint(base, 110.0, 130.0);   // 20261029 ZJH 像素口径落点
    const double dBr = ptB.dRow, dBc = ptB.dCol;                    // 20261029 ZJH 拆成行列，下面两条断言原样
    CHECK(dBr == doctest::Approx(rig.d("row")).epsilon(0.001));
    CHECK(dBc == doctest::Approx(rig.d("col")).epsilon(0.001));
}
TEST_CASE("形状匹配: 旧版 .shm——有参考图自动重训成 .gshm，无参考图 ConfigError 含「旧版」") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("legacy");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 真做一份经典 .shm，模拟升级前留下的文件
    HImage ref; ref.ReadImage(strRef.toStdString().c_str());
    HRegion r; r.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel old; old.CreateShapeModel(ref.ReduceDomain(r), HTuple("auto"), -3.14, 6.28, HTuple("auto"), HTuple("auto"), "use_polarity", HTuple("auto"), HTuple("auto"));
    const QString strOld = strDir + QStringLiteral("/model.shm");
    old.WriteShapeModel(strOld.toStdString().c_str());
    ParamSet ps;
    ps.set("modelFile", strOld); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));   // 参数合法；没有可用模型是状态，run 报
    Rig rig(synthPart());
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("旧版"));
    ps.set("refImage", strRef);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strDir + QStringLiteral("/model.gshm")));
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
TEST_CASE("形状匹配: 只改查找期键不重训但必须生效——minScore 提到 0.99 就找不到，降回来又找到") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("search");
    DirGuard guard{strDir};
    // 20260907 ZJH 修复轮 1（Minor）：参考图故意起双扩展名 part.ref.png，钉死 C3「只去最后一层扩展名」的规则——
    // stem 应该是 .../part.ref，资产是 part.ref.gshm，不是把 .ref.png 一起当扩展名去掉变成 part.gshm
    const QString strRef = strDir + QStringLiteral("/part.ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    // 20260921 ZJH 用户 09-21 把四个缺省定成了他产线的值（起始角 0 / 角度范围 5 / 最短轮廓 20 / 对比度 20）。
    // 本用例要测的是**匹配本身**，不是产品缺省，所以把它依赖的条件显式写出来 ——
    // 不写的话，缺省一改这条就红，而红的原因与它想钉的事毫无关系（这正是 09-21 这一轮踩到的）
    // 这条还依赖"加噪之后分数落在 0.5 与 0.99 之间"。对比度缺省从 0（自动）变成固定 20 会改变
    // 模型点集、进而改变分数，于是"抬到 0.99 就该找不到"可能不再成立 —— 显式给回自动
    ps.set("angleStart", -15.0); ps.set("angleExtent", 30.0); ps.set("contrast", 0);
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const QFileInfo fi(strDir + QStringLiteral("/part.ref.gshm"));
    REQUIRE(fi.exists());
    const QDateTime tTrained = fi.lastModified();
    Rig rig(moved(synthPart(), 3.0, 3.0, 5.0).AddNoiseWhite(40.0));   // 加噪让分数明显低于 0.99
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    ps.set("minScore", 0.99);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(QFileInfo(strDir + QStringLiteral("/part.ref.gshm")).lastModified() == tTrained);   // 没重训
    ps.set("minScore", 0.5);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
// 20260908 ZJH SM 后续波 W1-3：三份资产的事务提交。train() 先把 `.gshm` / `.contours.hobj` / `.model.json` 三份
// 全部写成 `.tmp`，全写成功后才按 contours → gshm → model.json 的顺序提交；任一提交失败时，已经改名成功的那几份
// **保留**（改不回去，硬删只会把上一次训练的成果也一并毁掉），但正式的 `.model.json` **必须删掉**——读侧
// （本文件 loadModel/readModelJson，以及编辑器主线程的「检视」）都拿 json 当门：留着一份与新 `.gshm`/`.contours`
// 错配的旧 json，读侧会拿**旧重心**去配**新模型**，位姿静默偏掉且一条错都不报；删掉它，读侧走的是「尚未训练」
// 这条明明白白报错的路。停线好过错判，这是本条裁定的全部理由。
// 20260908 ZJH 失败注入手法选「把 <stem>.contours.hobj 事先做成一个同名目录」：Windows 上 QFile::remove 删不掉
// 目录、QFile::rename 也覆盖不了目录，commitTmpFile 的两步必然失败，且不需要改文件/目录权限（改 ACL 在不同
// 机器与账户下行为不一致，做不到稳定复现）。挑 contours 而不是 json，是因为它排在提交顺序的第一位——正式 json
// 这时还没被换过，能直接钉住「失败时把旧 json 删掉」这条新行为（旧实现会把旧 json 原样留在盘上）
TEST_CASE("形状匹配: 三份资产事务提交——提交失败保留已改名的、删掉正式 model.json、无 .tmp 残留") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("commit");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/model.gshm");            // 模型本体
    const QString strCont  = strDir + QStringLiteral("/model.contours.hobj");   // 模型轮廓（叠加用）
    const QString strJson  = strDir + QStringLiteral("/model.model.json");      // 训练摘要（读侧的门）
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelFile", strModel); ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 20260908 ZJH 正常训练：三份齐全，且一个 `.tmp` 都不剩——提交完就该改名走了，留下来的只会是排查时的噪声
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strCont));
    CHECK(QFile::exists(strJson));
    CHECK(QDir(strDir).entryList({QStringLiteral("*.tmp.*")}, QDir::Files).isEmpty());
    // 20260908 ZJH 注入失败：删掉轮廓文件、原地建一个同名目录。下一次训练写 `model.contours.tmp.hobj` 照常成功
    // （那是另一个路径），提交这一份时才失败——正是「三份 .tmp 都写好了、提交到一半崩掉」这个要收口的现场
    REQUIRE(QFile::remove(strCont));
    REQUIRE(QDir().mkpath(strCont));
    ps.set("trainRequest", 2);   // 递增 trainRequest：applyParams 走 bTrainRequested 分支，强制重训一次
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("model.contours.hobj")));   // 文案必须点名失败的是哪一份，否则现场无从下手
    CHECK(QDir(strDir).entryList({QStringLiteral("*.tmp.*")}, QDir::Files).isEmpty());   // 三份 .tmp 全清干净
    CHECK_FALSE(QFileInfo(strJson).exists());   // 正式 json 删掉 ⇒ 读侧走「尚未训练」，而不是拿旧摘要配新模型
    CHECK(QFile::exists(strModel));             // 已经改名成功的保留：这里是上一轮训好的 .gshm，没被这次失败牵连删掉
    // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 3）：文案里的「已删除 <json>」原先是**无条件**写死的，可
    // `QFile::remove` 明明会失败（json 被别的进程占着、只读、或像这里一样根本不是个文件）。删不掉时读侧那份旧
    // 摘要还在盘上，用户照着「已重新训练即可」的提示去做，第二次训练要是又失败，仍然是拿旧重心配新模型——
    // 正是本波要堵的那个静默错位。改成按实际删除结果分叉：删不掉就明说「请手动删除」。
    // 注入手法与上面同款——在正式 json 的路径上建一个同名目录：`QFile::exists` 对目录返回 true、`QFile::remove`
    // 删不掉目录，于是走到「该删而删不掉」这一支；`model.contours.hobj` 那个目录还在，提交照旧从第一份就失败
    REQUIRE(QDir().mkpath(strJson));
    ps.set("trainRequest", 3);   // 再递增一次，强制第三次训练
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("无法删除")));              // 不能再说「已删除」——那是一句假话
    CHECK(strErr.contains(QStringLiteral("model.model.json")));      // 点名要用户手动删的是哪一份
    CHECK(QDir(strDir).entryList({QStringLiteral("*.tmp.*")}, QDir::Files).isEmpty());   // .tmp 仍然清干净
}
namespace {
// 20260909 ZJH U1-d 终审 C1/C2 共用：把 <stem>.model.json 整个读回来。读不到（文件不在/不是合法 JSON）返回空对象，
// 由调用处的断言点名——两条新用例都要反复检查这份"训练摘要"，写成一个函数免得每处重复六行 QFile/QJsonDocument
QJsonObject readModelJsonFile(const QString& strJson) {
    QFile f(strJson);                                       // 读侧的"门"：它在，才认为盘上那套资产是训练好的
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();  // 打不开 = 没训练成 / 被失败提交删掉了
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();   // 半份文件 fromJson 会返回空对象
    f.close();                                              // 立刻关掉句柄：Windows 上占着文件会让下一轮训练的改名失败
    return o;
}
// 20260909 ZJH U1-d 终审 C2：摘要串（建模输入的 MD5）。缺键时返回空串，调用处按"视为不匹配"断言
QString digestOf(const QString& strJson) { return readModelJsonFile(strJson).value(QStringLiteral("paramDigest")).toString(); }
}
// 20260909 ZJH U1-d 终审 C1 回归：**同一组资产被两个线程同时写**。新场景是节点设置窗口点「训练」把 refImage/trainRequest
// 推给工位线程（applyPendingParams → applyParams → train()），而本地执行器（LocalFlowRunner 的工作线程）此刻正好对同一个
// 节点 instantiate + applyParams，也会走进 train()/loadModel()——两条线程、两个 ShapeMatchTool 实例、同一个 assetStem()。
// 旧实现下两边会同时 WriteShapeModel 到同一个 <stem>.tmp.gshm、同时 commitTmpFile（remove 旧 + rename .tmp）：
//   · 一方 rename 失败 → commitAssets 的失败分支把正式 .model.json 删掉 → 工位下一轮 loadModel 读不到 → ConfigError「未训练」
//   · 或者 A 训练中途抛异常，catch 里的 dropTmpFiles 把 B 刚写好、还没提交的 .tmp 一起删掉 → B 的提交必然失败
// 本用例重复 5 轮拉高撞车概率（单轮很可能侥幸不撞，这是竞态用例的常态）；每轮钉死四件事：两边 applyParams 都成功、
// 没有 .tmp 残留、正式 model.json 还在且解析得出摘要与重心、最后两个实例都能用各自内存里的模型找到目标
TEST_CASE("形状匹配: 两实例并发训练同一组资产——都成功、无 .tmp 残留、model.json 完好、两边都能找到") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pA = loadShapeMatch(registry);
    REQUIRE(pA);
    std::unique_ptr<ITool> pB = registry.create("ShapeMatch");   // 第二个实例：与 A 同类不同对象，模型各自在内存里
    REQUIRE(pB);
    const QString strDir = tempDir("race");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    const QString strJson = strDir + QStringLiteral("/model.model.json");
    for (int nRound = 1; nRound <= 5; ++nRound) {   // 5 轮：竞态用例靠重复次数换命中率，单轮绿说明不了问题
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelFile", strModel);              // 两边同一个 modelFile ⇒ 同一个 assetStem ⇒ 同一组资产路径
        ps.set("modelRoi", roi(60, 60, 140, 160));
        ps.set("minScore", 0.5);
        ps.set("trainRequest", nRound);             // 每轮递增：applyParams 走 bTrainRequested 分支，强制两边都真训练
        // 20260909 ZJH 线程体里**不打 doctest 断言**：REQUIRE 靠抛异常实现，异常逃出 std::thread 的线程体会直接
        // std::terminate，整个测试进程当场没了（还看不出是哪条断言）。只把返回值与错误文案记进局部变量，join
        // 回到主线程再统一断言。ps 两边只读不写，QVariantMap 的隐式共享是原子引用计数，并发拷贝是安全的
        bool bOkA = false, bOkB = false;
        QString strErrA, strErrB;
        std::thread thA([&] { bOkA = pA->applyParams(ps, &strErrA); });
        std::thread thB([&] { bOkB = pB->applyParams(ps, &strErrB); });
        thA.join();
        thB.join();
        CHECK_MESSAGE(bOkA, strErrA.toStdString());   // 谁失败就把它的原文打出来（多半是「提交模型资产失败」）
        CHECK_MESSAGE(bOkB, strErrB.toStdString());
        CHECK(QDir(strDir).entryList({QStringLiteral("*.tmp.*")}, QDir::Files).isEmpty());   // 谁都不许留下孤儿 .tmp
        const QJsonObject o = readModelJsonFile(strJson);
        CHECK_FALSE(o.isEmpty());                                              // 正式 json 还在（没被失败分支删掉）
        CHECK(o.contains(QStringLiteral("domainCentroidRow")));                // 且是完整的一份，不是半截文件
        CHECK_FALSE(o.value(QStringLiteral("paramDigest")).toString().isEmpty());
    }
    // 20260909 ZJH 并发之后两个实例都该持有一份能用的模型（各自内存里的 m_model，与盘上无关）：同一张图上都要找得到
    Rig rig(moved(synthPart(), 20.0, 15.0, 10.0));
    CHECK(pA->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(pB->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
// 20260909 ZJH U1-d 终审 C2 回归：**新实例首次验证读到的必须是按当前建模参数训的模型**。applyParams 里
// bTrainRequested/bSourceChanged/bBuildInputsChanged 都带 m_bParamsEverSet &&，首次调用三者全为 false，于是新实例
// 只走 loadModel()——本地执行器恰好没有缓存实例时，读到的就是盘上按**另一组建模参数**训的旧模型，跑完还提示
// 「全部正常」，而用户以为的那次训练根本没发生。修法是让 loadModel 比对 <stem>.model.json 里的 paramDigest
// （建模输入的 MD5，键集与 ShapeMatchParams::modelBuildInputsDiffer 一致）：对不上就不认这份模型
TEST_CASE("形状匹配: 盘上模型按另一组建模参数训练——摘要不匹配拒绝复用，重训后摘要更新、缺摘要键同样拒绝") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("digest");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    const QString strJson = strDir + QStringLiteral("/model.model.json");
    // 参数集 P1：建模键全用缺省（contrast = 0 = auto）
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const QString strDigest1 = digestOf(strJson);
    CHECK_FALSE(strDigest1.isEmpty());   // 摘要必须真写进去了，后面两条比较才有意义
    // 20260909 ZJH 实例 B = 本地执行器新建的那个实例：只给 modelFile + 同 ROI（模型来源、区域都对得上），但建模键
    // contrast 换成 40（参数集 P2），且没有 refImage 可重训。首次 applyParams 三个标志全 false，旧实现会把 P1 训的模型
    // 原样读回来当好用的；正确行为是摘要对不上 → 不认这份模型 → applyParams 仍返回 true（参数本身合法），run() 报 ConfigError
    std::unique_ptr<ITool> pB = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    ps2.set("minScore", 0.5);
    ps2.set("contrast", 40);
    REQUIRE_MESSAGE(pB->applyParams(ps2, &strErr), strErr.toStdString());
    Rig rig(synthPart());
    CHECK(pB->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains(QStringLiteral("摘要不匹配")));   // 文案要说清是「按另一组建模参数训的」，不是笼统的未训练
    CHECK_FALSE(rig.b("found"));
    // 20260909 ZJH 实例 C = 同一组 P2 但带参考图：applyParams 里 loadModel 失败后当场重训，盘上的摘要换成 P2 的
    std::unique_ptr<ITool> pC = registry.create("ShapeMatch");
    ParamSet ps3 = ps2;
    ps3.set("refImage", strRef);
    REQUIRE_MESSAGE(pC->applyParams(ps3, &strErr), strErr.toStdString());
    const QString strDigest2 = digestOf(strJson);
    CHECK_FALSE(strDigest2.isEmpty());
    CHECK(strDigest2 != strDigest1);   // 建模参数变了，摘要必须跟着变，否则这道闸形同虚设
    CHECK(pC->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    // 20260909 ZJH 实例 D = P2 + 只给 modelFile：现在摘要对得上，读盘复用是**允许**的（这道闸只拦不匹配的，
    // 不能把「第二个实例只靠 modelFile 就能用」这条既有能力一起拦掉）
    std::unique_ptr<ITool> pD = registry.create("ShapeMatch");
    REQUIRE_MESSAGE(pD->applyParams(ps2, &strErr), strErr.toStdString());
    CHECK(pD->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    // 20260909 ZJH 缺 paramDigest 键（升级前训的老资产）同样按不匹配处理：无从证明它是按当前参数训的，宁可要求重训
    QJsonObject oNoDigest = readModelJsonFile(strJson);
    REQUIRE_FALSE(oNoDigest.isEmpty());
    oNoDigest.remove(QStringLiteral("paramDigest"));
    QFile fw(strJson);
    REQUIRE(fw.open(QIODevice::WriteOnly | QIODevice::Truncate));
    fw.write(QJsonDocument(oNoDigest).toJson(QJsonDocument::Indented));
    fw.close();
    std::unique_ptr<ITool> pE = registry.create("ShapeMatch");
    REQUIRE_MESSAGE(pE->applyParams(ps2, &strErr), strErr.toStdString());
    // 20260909 ZJH C1/C2 修复轮 1（Minor 5）：断言文案之前先把 ctx.strError 清空。`ToolContext` 是本用例一路复用的
    // 同一个对象，上面 pB 那次 ConfigError 往里写过同样一句「摘要不匹配」——不清空的话，即便 pE 这次**什么都没写**，
    // 下面那条 contains 也会因为上一次的残留而变绿，是一条自己骗自己的断言
    rig.ctx.strError.clear();
    CHECK(pE->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains(QStringLiteral("摘要不匹配")));
}
// 20260909 ZJH C1/C2 修复轮 1（Important 1）回归：**换了参考图**也不许静默复用盘上那份模型。摘要
// （buildInputsJson）里故意不含 refImage —— 它是「模型来源」而不是建模输入，含进去会把「第一个实例训、第二个
// 实例只给 modelFile 读盘复用」这条既有能力废掉。于是漏了这条路：新实例首次 applyParams 时 bSourceChanged 恒为
// false（带 m_bParamsEverSet &&），老实例即便判出来也只是路由到 loadModel()，而 loadModel 从前只看摘要——
// 摘要又不含 refImage，于是「换了参考图、建模参数一字没动」时照旧读回按**旧参考图**训的模型，一条错都不报。
// 修法是 loadModel 在**当前 refImage 非空**时要求它与摘要里记的那张是同一个文件；refImage 为空时跳过检查。
// 本用例三段分别钉死：A 用 ref1 训练 → B 只换参考图（ref2，ROI 与全部建模参数一字不改）必须**当场重训**
// （盘上的 refImage 跟着变成 ref2）→ C 只给 modelFile（refImage 空）仍然允许复用
TEST_CASE("形状匹配: 换了参考图不许复用旧模型——当场重训并改写摘要；只给 modelFile 的复用路径不受影响") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pA = loadShapeMatch(registry);
    REQUIRE(pA);
    const QString strDir = tempDir("refimg");
    DirGuard guard{strDir};
    const QString strRef1 = strDir + QStringLiteral("/ref1.png");
    const QString strRef2 = strDir + QStringLiteral("/ref2.png");
    // 20260909 ZJH 两张参考图**内容相同、路径不同**：这样重训出来的模型照样找得到目标，用例判的就纯是
    // 「路径变了要不要重训」这一件事，不掺进「换了图所以分数变了」的干扰
    synthPart().WriteImage("png", 0, strRef1.toStdString().c_str());
    synthPart().WriteImage("png", 0, strRef2.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    const QString strJson = strDir + QStringLiteral("/model.model.json");
    ParamSet ps;
    ps.set("refImage", strRef1);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pA->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(readModelJsonFile(strJson).value(QStringLiteral("refImage")).toString() == strRef1);
    const QString strDigest1 = digestOf(strJson);
    // 20260909 ZJH 实例 B：只把 refImage 换成 ref2，ROI/建模参数一字不改（摘要必然相同），也不递增 trainRequest。
    // 旧实现在这里读回按 ref1 训的模型就完事；正确行为是判出参考图不同 → 作废 → 有参考图 → 当场按 ref2 重训
    std::unique_ptr<ITool> pB = registry.create("ShapeMatch");
    ParamSet ps2 = ps;
    ps2.set("refImage", strRef2);
    REQUIRE_MESSAGE(pB->applyParams(ps2, &strErr), strErr.toStdString());
    CHECK(readModelJsonFile(strJson).value(QStringLiteral("refImage")).toString() == strRef2);   // 真重训了才会变成 ref2
    CHECK(digestOf(strJson) == strDigest1);   // 建模参数没动，摘要照旧相同——参考图这道闸独立于摘要那道
    Rig rig(moved(synthPart(), 20.0, 15.0, 10.0));
    CHECK(pB->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    // 20260909 ZJH 实例 C：只给 modelFile（refImage 为空）—— 参考图这道闸必须整条跳过，
    // 「一个实例训、另一个实例直接读盘复用」这条既有能力一点都不能被误伤
    std::unique_ptr<ITool> pC = registry.create("ShapeMatch");
    ParamSet ps3;
    ps3.set("modelFile", strModel);
    ps3.set("modelRoi", roi(60, 60, 140, 160));
    ps3.set("minScore", 0.5);
    REQUIRE_MESSAGE(pC->applyParams(ps3, &strErr), strErr.toStdString());
    CHECK(pC->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(readModelJsonFile(strJson).value(QStringLiteral("refImage")).toString() == strRef2);   // C 没有重训，盘上还是 ref2
}
// 20260909 ZJH C1/C2 修复轮 2：参考图闸的**另一半**——同一张图换个写法**不许**被判成「换了参考图」。上一条用例钉的是
// 「换了图必须重训」，这条钉的是它的对偶「没换图就一次都不许白重训」：两条合起来才说明这道闸卡在正确的位置上。
// 三种等价写法都要认（实现见 06检测工具/00公共/AssetLock.h 的 normalizePathKey，09-29 由形状匹配挪过去供四个训练型算子共用）：`dir/./ref1.png`（QDir::cleanPath 消掉 `/./`）、
// 反斜杠分隔（cleanPath 统一成 '/'）、目录名大小写不同（Windows 的 NTFS 大小写不敏感，同一个文件）。
// 判据用「有没有重训」而不是「applyParams 返不返 true」——两条路都返 true（重训成功也是 true），只有盘上那份
// 训练摘要动没动才分得出「复用了」还是「白训了一次」
TEST_CASE("形状匹配: 参考图路径的等价写法不触发重训——./、反斜杠、目录大小写都认成同一张图") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("patheq");
    DirGuard guard{strDir};
    const QString strRef1 = strDir + QStringLiteral("/ref1.png");
    synthPart().WriteImage("png", 0, strRef1.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/model.gshm");
    const QString strJson = strDir + QStringLiteral("/model.model.json");
    ParamSet ps;
    ps.set("refImage", strRef1);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 20260909 ZJH 训练摘要里的 trainedAt 是这次训练的时间戳，重训必换；但它只精确到**秒**（Qt::ISODate），
    // 同一秒内的重训会写出一模一样的字符串，单靠它会漏判。再钉一条 model.json 的落盘时间（毫秒级，重训必然改名重写），
    // 两条一起才是「确实没有重新写过盘」的硬证据。
    // 20260909 ZJH 这不是纸上推演：RED 实测（临时把 normalizePathKey 摘成原样返回）时两个变体都真重训了，而 trainedAt
    // 因为落在同一秒里**一字未变**、断言照样绿，抓住它的只有下面那条落盘时间——这条 mtime 断言不是冗余，是主判据
    const QString strTrainedAt = readModelJsonFile(strJson).value(QStringLiteral("trainedAt")).toString();
    REQUIRE_FALSE(strTrainedAt.isEmpty());
    const QDateTime tJsonWritten = QFileInfo(strJson).lastModified();
    Rig rig(moved(synthPart(), 20.0, 15.0, 10.0));
    // 20260909 ZJH 等价写法 1：`dir/./ref1.png`。新实例（首次 applyParams，三个变化标志全 false）只走 loadModel，
    // 参考图闸必须放行 → 直接复用盘上那份模型，一次都不重训
    std::unique_ptr<ITool> pDot = registry.create("ShapeMatch");
    ParamSet psDot = ps;
    psDot.set("refImage", strDir + QStringLiteral("/./ref1.png"));
    REQUIRE_MESSAGE(pDot->applyParams(psDot, &strErr), strErr.toStdString());
    CHECK(readModelJsonFile(strJson).value(QStringLiteral("trainedAt")).toString() == strTrainedAt);   // 没重训
    CHECK(QFileInfo(strJson).lastModified() == tJsonWritten);                                          // 盘上那份一个字节都没动
    CHECK(pDot->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));                                                                             // 复用的是真能用的模型
#ifdef Q_OS_WIN
    // 20260909 ZJH 等价写法 2（仅 Windows）：反斜杠分隔 + 目录部分全大写。NTFS 大小写不敏感，这与上面是同一个文件；
    // 类 Unix 文件系统大小写敏感，`REF1.PNG` 确实是另一个文件，故本段只在 Windows 上编译（与 normalizePathKey 的
    // `#ifdef Q_OS_WIN` 同一个口径）。文件名部分保持原样，只把目录名换成大写——大写的目录 + 原名的文件最像现场
    // 手敲出来的路径
    QString strWinVariant = strRef1;
    strWinVariant.replace(QLatin1Char('/'), QLatin1Char('\\'));
    const qsizetype nLastSep = strWinVariant.lastIndexOf(QLatin1Char('\\'));   // 20260929 ZJH 最后一个反斜杠
    REQUIRE(nLastSep > 0);
    strWinVariant = strWinVariant.left(nLastSep).toUpper() + strWinVariant.mid(nLastSep);
    std::unique_ptr<ITool> pWin = registry.create("ShapeMatch");
    ParamSet psWin = ps;
    psWin.set("refImage", strWinVariant);
    REQUIRE_MESSAGE(pWin->applyParams(psWin, &strErr), strErr.toStdString());
    CHECK(readModelJsonFile(strJson).value(QStringLiteral("trainedAt")).toString() == strTrainedAt);   // 仍然没重训
    CHECK(QFileInfo(strJson).lastModified() == tJsonWritten);
    CHECK(pWin->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
#endif
}
// 20260917 ZJH 大图训练失败复盘的另一半：09-13 那次是 #8510「Number of shape model points too small」——20 MP 图左侧三分之一
// 是纯黑（灰度 0），模板缺省 ROI (170,200)–(380,420) 正落在黑角上，全自动对比度也提不出一个点。用户看到的同样是英文原文。
// 本用例钉住两件事：训练区里没有边缘时 applyParams 返回 false 且文案说的是「边缘」与该怎么办；工具不留半成品模型（run 报 ConfigError）
TEST_CASE("形状匹配: 训练区没有边缘（全黑）——#8510 译成中文并指出该怎么办；不留半成品模型") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("black");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/black.png");
    HImage black; black.GenImageConst("byte", 400, 300);   // 全 0
    black.WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(20, 20, 200, 300)); ps.set("trainRequest", 1);
    QString strErr;
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    INFO(strErr.toStdString());
    CHECK(strErr.contains("8510"));
    CHECK(strErr.contains("边缘"));
    CHECK_FALSE(strErr.contains("Number of shape model points"));   // 不是裸英文
    Rig rig(black);
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
}
// 20260917 ZJH 用户现场复盘（23:00）：缺省方案的参考图是 640×512 的 brake_disk，工作图换成 20 MP 相机图后在图上画模型区域，
// 属性表一提交就按旧参考图当场重训，区域整个落在 640×512 之外，HALCON 报「#3111 At least one input object has an empty region」——
// 用户看到的是一句与他的操作毫无关系的英文。钉住：区域完全落在参考图之外时文案要说清参考图尺寸、区域范围、以及该怎么办（先点「训练」）
TEST_CASE("形状匹配: 模型区域完全落在参考图之外——文案报参考图尺寸并指向「训练」，不再是 #3111 英文") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("outside");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());   // 200×200
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 画到 20 MP 图的坐标上：区域 (743..2829, 2310..4447) 与 200×200 的参考图不相交
    ps.set("modelRoi", roi(743, 2310, 2829, 4447));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    INFO(strErr.toStdString());
    CHECK(strErr.contains("参考图"));
    CHECK(strErr.contains("200×200"));
    CHECK(strErr.contains("训练"));
    CHECK_FALSE(strErr.contains("3111"));
    Rig rig(synthPart());
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);   // 不留旧模型
    // 部分出界：裁到图内继续训（HALCON reduce_domain 本来就会裁），不报错
    ps.set("modelRoi", roi(60, 60, 260, 260));
    CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
}

// 20260920 ZJH 用户 09-20「从轮廓建模」：轮廓匹配新增 modelSource = image | contour。
// contour 档先 edges_sub_pix('canny') 提亚像素 XLD、按长度扔掉碎段，再把剩下的直接喂
// train_generic_shape_model（HALCON 的 Template 既收图也收 XLD，不必先画到二值图再训——
// 那条常见做法会丢亚像素精度、要再提一次边缘、还把真实极性换成合成图的假极性）。
//
// 本组的要害是第一条：**必须真的少掉一大批点**。只验"能训出模型"的话，
// 一个把 modelSource 整个忽略掉的实现照样通过——所以两档都训一遍，读训练落盘的
// <stem>.contours.hobj 数点，拿两个数直接比。
TEST_CASE("轮廓匹配 09-20: 从轮廓建模——碎纹理真的被扔掉，主轮廓留下且仍找得到") {
    const QString strDir = tempDir("contour");
    DirGuard guard{strDir};

    // 20260920 ZJH 在合成件上加一层**点阵纹理**：亮矩形里每 4 px 打一个暗点。
    // 这是 09-17 现场那种图的合成版（当时真图训出 549243 点 / 89610 条轮廓）
    HImage img = synthPart();
    {
        HRegion dots;
        dots.GenEmptyRegion();
        for (Hlong r = 84; r < 114; r += 8) {
            for (Hlong c = 74; c < 124; c += 8) {
                HRegion one;
                one.GenRectangle1(static_cast<double>(r), static_cast<double>(c),
                                  static_cast<double>(r + 3), static_cast<double>(c + 3));
                dots = dots.Union2(one);
            }
        }
        img = img.PaintRegion(dots, 60.0, "fill");
    }

    // 数一份训练落盘的轮廓有多少点。stem = refImage 去掉最后一个扩展名（与算子 assetStem 同一条规则）
    const auto countPts = [](const QString& strStem) {
        HXLDCont cont;
        cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        Hlong nTotal = 0;
        for (Hlong i = 1; i <= cont.CountObj(); ++i) {
            HTuple htRow, htCol;
            cont.SelectObj(i).GetContourXld(&htRow, &htCol);
            nTotal += htRow.Length();
        }
        return nTotal;
    };

    ToolRegistry registry;
    QString strErr;
    const QVariantMap roiModel = roi(78.0, 68.0, 121.0, 131.0);

    // ---- image 档（老行为）：纹理也会进模型 ----
    const QString strRefA = strDir + QStringLiteral("/a.png");
    img.WriteImage("png", 0, strRefA.toStdString().c_str());
    Hlong nPtsImage = 0;
    {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRefA);
        ps.set("modelRoi", roiModel);
        ps.set("modelSource", "image");
        ps.set("textureMode", "off");   // 关掉自动纹理抑制
        // 20260920 ZJH 两档必须用**同样的边缘灵敏度**，比出来的才是「长度筛」这一个机制的效果。
        // 用例第一版让两档都走自动对比度，结果 HALCON 自己就把点阵滤掉了（193 点 = 矩形周长），
        // 两档一样多、这条断言证明不了任何事。显式压低对比度、关掉最小段长，让点阵确实进模型
        ps.set("contrast", 20);
        ps.set("contrastLow", 10);
        ps.set("minSize", 1);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        nPtsImage = countPts(strDir + QStringLiteral("/a"));
        CHECK(nPtsImage > 0);
    }

    // ---- contour 档：碎段被长度筛扔掉 ----
    const QString strRefB = strDir + QStringLiteral("/b.png");
    img.WriteImage("png", 0, strRefB.toStdString().c_str());
    Hlong nPtsContour = 0;
    {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRefB);
        ps.set("modelRoi", roiModel);
        ps.set("modelSource", "contour");
        ps.set("edgeAlpha", 1.0);
        ps.set("edgeLow", 20.0);
        ps.set("edgeHigh", 40.0);
        ps.set("minContourLen", 40.0);  // 点阵那些 4×4 方块的轮廓约 16 px，40 把它们全扔掉；矩形的边有 40~60 px，留得住
        ps.set("textureMode", "off");
        ps.set("contrast", 20);         // 与上面那一档同样的边缘灵敏度
        ps.set("contrastLow", 10);
        ps.set("minSize", 1);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        nPtsContour = countPts(strDir + QStringLiteral("/b"));
        // ② 扔掉纹理之后**还找得到**——筛得太狠把主轮廓也扔了，同样是失败
        CHECK(rig.b("found"));
        CHECK(rig.d("score") > 0.5);
        CHECK(nPtsContour > 0);
    }

    // ① 本组的要害：轮廓档的点数必须**明显少于**图像档。
    // 两个数都打进消息里——将来这条翻了，一眼看得出是少太多（筛狠了）还是没少（modelSource 没生效）
    INFO("image 档点数 = " << nPtsImage << "，contour 档点数 = " << nPtsContour);
    // 20260920 ZJH 不只判"更少"，要判**少掉一大截**：点阵占了模型点数的大半，
    // 真的把它们扔掉之后该剩下矩形那一圈。判 70% 而不是某个具体数——
    // 具体数会随 HALCON 版本的边缘提取实现漂
    CHECK(nPtsContour < nPtsImage * 0.7);
}

TEST_CASE("轮廓匹配 09-20: 高低阈写反当场拒绝（且只在轮廓档拒绝）；load(save()) 恒等；缺省仍是图像档") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    // ① 20260920 ZJH 高低阈写反：滞后阈值接不上断头的轮廓，表现是「提出来全是碎段、
    // 怎么调最短长度都筛不出主轮廓」——跑得通但结果悄悄变差，当场拒绝
    {
        ParamSet ps;
        ps.set("modelSource", "contour");
        ps.set("edgeLow", 80.0);
        ps.set("edgeHigh", 40.0);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("低阈")));
    }
    // 20260920 ZJH 同样的高低阈在**图像档不拒绝**：那两个参数在这一档根本不参与，
    // 为它拒绝整份配方是误伤——用户可能只是以前试过轮廓档、留下了这两个数
    {
        ParamSet ps;
        ps.set("modelSource", "image");
        ps.set("edgeLow", 80.0);
        ps.set("edgeHigh", 40.0);
        CHECK(pTool->applyParams(ps, &strErr));
    }
    // ② load(save()) 恒等
    {
        ParamSet ps;
        ps.set("modelSource", "contour");
        ps.set("edgeAlpha", 2.5);
        ps.set("edgeLow", 15.0);
        ps.set("edgeHigh", 45.0);
        ps.set("minContourLen", 123.0);
        ps.set("keepLongest", 3);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QJsonObject o;
        pTool->save(o);
        CHECK(o.value("modelSource").toString() == QStringLiteral("contour"));
        CHECK(o.value("edgeAlpha").toDouble() == doctest::Approx(2.5));
        CHECK(o.value("minContourLen").toDouble() == doctest::Approx(123.0));
        CHECK(o.value("keepLongest").toInt() == 3);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ShapeMatch"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2;
        pOther->save(o2);
        CHECK(o2 == o);
    }
    // ③ 20260920 ZJH 缺省仍是 image：老方案读进来一个字不变（validate 对缺键填 varDefault）
    {
        std::unique_ptr<ITool> pFresh = registry.create(QStringLiteral("ShapeMatch"));
        REQUIRE(pFresh);
        QJsonObject o;
        pFresh->save(o);
        CHECK(o.value("modelSource").toString() == QStringLiteral("image"));
    }
}

// 20261103 ZJH 用户 11-03「轮廓匹配杂点太多还要人工优化」：「模板提取」加「自动」档（新建节点的缺省，见 ToolCatalog::newNodeParams）。
// 先按图像训一次，碎段（短于 20 点的轮廓）占首层点数一半以上就改走「从轮廓」那条（按长度 / 幅值扔碎段）；干净的图照从图像。
// 判据是两条都要：脏图真的改了、点数真的少掉一大截且还找得到；干净图真的没改、点数与从图像档逐点相同——
// 只判一边的话，「自动永远走轮廓」或「自动永远走图像」各有一个能蒙过去
TEST_CASE("轮廓匹配 11-03: 模板提取「自动」——碎点多的图自动改从轮廓，干净的图照从图像") {
    const QString strDir = tempDir("autosrc");
    DirGuard guard{strDir};
    // 20261103 ZJH 训一份、交回训练摘要（<stem>.model.json）与首层轮廓点数。参数里只差 modelSource，其余两档一样
    const auto trainOnce = [&](const HImage& img, const QString& strStem, const QString& strSource, QJsonObject* pJson, bool* pbFound) {
        ToolRegistry registry;
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        const QString strRef = strDir + QLatin1Char('/') + strStem + QStringLiteral(".png");
        img.WriteImage("png", 0, strRef.toStdString().c_str());
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi(78.0, 68.0, 121.0, 131.0));
        ps.set("modelSource", strSource);
        ps.set("textureMode", "off");   // 20261103 ZJH 关掉纹理软办法：本条只量「自动换从轮廓」这一个机制
        ps.set("contrast", 20);         // 20261103 ZJH 压低对比度、关掉最小段长，让点阵确实进图像档的模型（同 09-20 那条）
        ps.set("contrastLow", 10);
        ps.set("minSize", 1);
        ps.set("edgeAlpha", 1.0);       // 20261103 ZJH 从轮廓那条的筛边参数同 09-20 那条：点阵方块约 16 px，40 把它们全扔掉
        ps.set("edgeLow", 20.0);
        ps.set("edgeHigh", 40.0);
        ps.set("minContourLen", 40.0);
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        *pbFound = rig.b("found") && rig.d("score") > 0.5;
        QFile f(strDir + QLatin1Char('/') + strStem + QStringLiteral(".model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        *pJson = QJsonDocument::fromJson(f.readAll()).object();
        return static_cast<qint64>(pJson->value(QStringLiteral("pointsBottom")).toInteger());
    };
    // 20261103 ZJH 脏图：亮矩形里每 8 px 打一个 4×4 暗点（09-20 那条的同一张合成图）
    HImage imgDirty = synthPart();
    {
        HRegion dots;
        dots.GenEmptyRegion();
        for (Hlong r = 84; r < 114; r += 8) {
            for (Hlong c = 74; c < 124; c += 8) {
                HRegion one;
                one.GenRectangle1(static_cast<double>(r), static_cast<double>(c), static_cast<double>(r + 3), static_cast<double>(c + 3));
                dots = dots.Union2(one);
            }
        }
        imgDirty = imgDirty.PaintRegion(dots, 60.0, "fill");
    }
    QJsonObject oImage, oAuto, oCleanImage, oCleanAuto;   // 20261103 ZJH 四次训练的摘要
    bool bFound = false;
    const qint64 nDirtyImage = trainOnce(imgDirty, QStringLiteral("dirty_image"), QStringLiteral("image"), &oImage, &bFound);
    const qint64 nDirtyAuto = trainOnce(imgDirty, QStringLiteral("dirty_auto"), QStringLiteral("auto"), &oAuto, &bFound);
    INFO("脏图 从图像 = " << nDirtyImage << " 点，自动 = " << nDirtyAuto << " 点，碎段占比 = " << oAuto.value(QStringLiteral("autoShortPct")).toDouble() << "%");
    CHECK(oAuto.value(QStringLiteral("modelSourceApplied")).toString() == QStringLiteral("contour"));   // ① 脏图改走从轮廓
    CHECK(nDirtyAuto < nDirtyImage * 0.7);   // ② 点阵真的被扔掉（同 09-20 那条的 70% 线）
    CHECK(bFound);                           // ③ 扔掉之后还找得到
    // 20261103 ZJH 干净图：同一套参数，没有点阵
    const qint64 nCleanImage = trainOnce(synthPart(), QStringLiteral("clean_image"), QStringLiteral("image"), &oCleanImage, &bFound);
    const qint64 nCleanAuto = trainOnce(synthPart(), QStringLiteral("clean_auto"), QStringLiteral("auto"), &oCleanAuto, &bFound);
    INFO("干净图 从图像 = " << nCleanImage << " 点，自动 = " << nCleanAuto << " 点");
    CHECK(oCleanAuto.value(QStringLiteral("modelSourceApplied")).toString() == QStringLiteral("image"));   // ④ 干净图不改
    CHECK(nCleanAuto == nCleanImage);        // ⑤ 模型与从图像档逐点相同
    CHECK(bFound);
    CHECK_FALSE(oCleanImage.contains(QStringLiteral("modelSourceApplied")));   // ⑥ 非自动档的摘要不多写这个键（老资产摘要不变）
}

// 20261103 ZJH 真界面走查发现：用户那份配方把模板提取换成「自动」（碎点多改走从轮廓）后，同一张调机图上匹配的行 / 列跳了约 75 px。
// 根因：HALCON 对两种 Template 的缺省参考点不同（train_generic_shape_model 文档）——从图像 = 训练域重心；从轮廓 = 轮廓外接轴向矩形的中心。
// 原点偏移原来一律按「相对训练域重心」下发，从轮廓建模时参考点就偏到了外接矩形中心那边，基准跟着偏，下游框整体挪走（09-20 起的从轮廓档就有，
// 自动档让老节点一选就踩到）。判据：同一张参考图、同一个模型框，从轮廓与从图像报的参考点相同、基准在参考图上是单位阵；落盘读回的第二个实例也一样
TEST_CASE("轮廓匹配 11-03: 从轮廓建模的参考点与从图像相同——基准在参考图上是单位阵，落盘读回也一样") {
    const QString strDir = tempDir("xldorigin");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20261103 ZJH 模型框 (60,60)–(140,160)：训练域重心 (100,110)；里面的轮廓是矩形（行 80–119）加右上的圆（行 62–78），外接矩形中心偏上
    const auto fnParams = [&](const char* szSource, const QString& strModel) {
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelFile", strModel);
        ps.set("modelRoi", roi(60, 60, 140, 160));
        ps.set("trainRequest", 1);
        ps.set("minScore", 0.6);
        ps.set("modelSource", QString::fromLatin1(szSource));
        ps.set("textureMode", "off");
        ps.set("edgeAlpha", 1.0);          // 20261103 ZJH 合成件边缘陡，小颗粒度保住圆
        ps.set("minContourLen", 10.0);     // 20261103 ZJH 圆的周长约 50 px，留得住
        return ps;
    };
    // 20261103 ZJH 训一份、在参考图上跑一次，交回行列与参考点经基准映过去的落点
    struct Got { double dRow = 0, dCol = 0; BasePoint pt; };
    const auto fnRun = [&](const ParamSet& ps) {
        ToolRegistry registry;
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(synthPart());
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.b("found"));
        REQUIRE(rig.table.hasFrameMat("形状匹配.base"));
        Got g;
        g.dRow = rig.d("row");
        g.dCol = rig.d("col");
        g.pt = transformBasePoint(rig.table.frameMat("形状匹配.base"), 100.0, 110.0);   // 20261103 ZJH 参考系里的训练域重心映到这一帧
        return g;
    };
    const Got gImage = fnRun(fnParams("image", strDir + QStringLiteral("/img.gshm")));
    const Got gXld = fnRun(fnParams("contour", strDir + QStringLiteral("/xld.gshm")));
    INFO("从图像 行列 (" << gImage.dRow << ", " << gImage.dCol << ")，从轮廓 行列 (" << gXld.dRow << ", " << gXld.dCol
                        << ")，从轮廓基准映重心 (" << gXld.pt.dRow << ", " << gXld.pt.dCol << ")");
    CHECK(std::abs(gXld.dRow - gImage.dRow) < 0.2);   // ① 两种建模报的参考点相同
    CHECK(std::abs(gXld.dCol - gImage.dCol) < 0.2);
    CHECK(std::abs(gXld.pt.dRow - 100.0) < 0.2);      // ② 参考图上基准是单位阵：重心映回重心
    CHECK(std::abs(gXld.pt.dCol - 110.0) < 0.2);
    // ③ 第二个实例不训练、直接读盘上那份从轮廓的模型（同参数、同模型文件）：参考点一样
    const Got gXldLoad = fnRun(fnParams("contour", strDir + QStringLiteral("/xld.gshm")));
    INFO("读回 行列 (" << gXldLoad.dRow << ", " << gXldLoad.dCol << ")");
    CHECK(std::abs(gXldLoad.dRow - gImage.dRow) < 0.2);
    CHECK(std::abs(gXldLoad.dCol - gImage.dCol) < 0.2);
    CHECK(std::abs(gXldLoad.pt.dRow - 100.0) < 0.2);
    CHECK(std::abs(gXldLoad.pt.dCol - 110.0) < 0.2);
}

// 20261103 ZJH 「自动」档的规格：在常用档（不藏进专家参数）、可选值三个；缺省仍是 image（老方案缺键照旧，新建节点由界面写 auto）；
// 「从轮廓」那组筛边参数只在选了从轮廓时露（自动档选不选它要看图，摆出来可能不起作用）；高低阈写反在自动档不拒绝（那组参数此时看不见）
TEST_CASE("轮廓匹配 11-03: 「自动」档在常用参数里，缺省仍是从图像，自动档不因看不见的高低阈拒绝") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const ParamSpec* pSpec = nullptr;
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.strKey == QStringLiteral("modelSource")) pSpec = &s;
    }
    REQUIRE(pSpec);
    CHECK(pSpec->tier == ParamTier::Field);
    CHECK(pSpec->lstEnumValue == QVariantList{QStringLiteral("auto"), QStringLiteral("image"), QStringLiteral("contour")});
    CHECK(pSpec->varDefault.toString() == QStringLiteral("image"));
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.strDependKey == QStringLiteral("modelSource")) CHECK(s.lstShowWhen == QVariantList{QStringLiteral("contour")});
    }
    ParamSet ps;
    ps.set("modelSource", "auto");
    ps.set("edgeLow", 80.0);
    ps.set("edgeHigh", 40.0);
    QString strErr;
    CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
}

// 20260920 ZJH 这一条钉的是一个**我在 09-20 当天引入又当天发现的缺陷**：
// 从轮廓建模的六个新参数（modelSource / edgeAlpha / edgeLow / edgeHigh / minContourLen / keepLongest）
// 一开始没有进 modelBuildInputsDiffer，也没有进 buildInputsJson。
// 漏掉的后果不是报错，而是**静默无效**——applyParams 会走「只改了查找期键」那条快路，
// 把这几个键当成查找参数写进模型（它们根本不是），于是用户把建模方式切到「从轮廓」、
// 或把 Canny 阈值调了一遍，模型纹丝不动、画面毫无变化，人只会以为参数没生效或者软件坏了。
//
// 判据必须是**模型真的变了**，不能只判 applyParams 返回 true——那样漏掉判据照样通过。
// 这里比的是落盘的 .contours.hobj 点数：两档的轮廓来源不同，点数必然不同。
// 20260921 ZJH 「幅值和下限」（minContourMag）——用户 09-21 看过华睿 VisionPLUS 的 QuickSearchDemo 之后批准新增。
// 他把同一张 20 MP 弧边点阵图丢进对方 demo，画个框、缺省参数直接训练就干净地提到了弧边，
// 而我们要他画掩模、调对比度才行。对方训练页那五个数字里，唯一我们没有的就是「幅值和」
// （SetTotalGradMagThre(long)，缺省 500——反汇编 CDlgTrain 成员初始化对死的）。
//
// 它补的是长度筛和低阈筛之间那条缝：长度只问「有多长」、低阈只问「单点够不够亮」，
// 而纹理碎边常常是**又短又弱**，两个弱筛各自放行，乘起来才拦得住。
//
// 下面第三条是**我自己那个 bug 的回归闸**：第一版自动档我写成 `2 × 最短长度 × 低阈`，
// 门槛跟着那个钮等比例缩放，于是「最短轮廓长度」变成哑钮——拖它模型一个点都不变。
// 自动档必须**与长度正交**。
TEST_CASE("轮廓匹配 09-21: 幅值和下限筛掉又短又弱的碎边，且自动档与最短长度正交") {
    const QString strDir = tempDir("contourmag");
    DirGuard guard{strDir};

    // 一个强边（件的外形）+ 一片弱点阵（灰度差很小 → 梯度幅值低，但每点仍过得了低阈）
    HImage img = synthPart();
    {
        HRegion dots;
        dots.GenEmptyRegion();
        for (Hlong r = 84; r < 114; r += 6) {
            for (Hlong c = 74; c < 124; c += 6) {
                HRegion one;
                one.GenRectangle1(static_cast<double>(r), static_cast<double>(c),
                                  static_cast<double>(r + 2), static_cast<double>(c + 2));
                dots = dots.Union2(one);
            }
        }
        // 20260921 ZJH 故意画成**弱**对比：与底色只差一点点，梯度幅值就低——
        // 这正是"能过低阈、过不了幅值和"的那一类，也是纹理在真图上的样子
        img = img.PaintRegion(dots, 96.0, "fill");
    }
    const QString strRef = strDir + QStringLiteral("/ref.png");
    img.WriteImage("png", 0, strRef.toStdString().c_str());

    const auto countPts = [&]() {
        HXLDCont cont;
        cont.ReadObject((strDir + QStringLiteral("/ref.contours.hobj")).toStdString().c_str());
        Hlong nTotal = 0;
        for (Hlong i = 1; i <= cont.CountObj(); ++i) {
            HTuple htRow, htCol;
            cont.SelectObj(i).GetContourXld(&htRow, &htCol);
            nTotal += htRow.Length();
        }
        return nTotal;
    };

    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(78.0, 68.0, 121.0, 131.0));
    ps.set("modelSource", "contour");
    ps.set("textureMode", "off");
    ps.set("minContourLen", 5.0);      // 长度筛几乎不起作用，好让幅值和单独说话
    ps.set("edgeAlpha", 1.5);          // 不靠平滑抹掉纹理——本条要量的就是幅值和自己
    ps.set("minContourMag", 1.0);      // ≈ 不筛（任一条轮廓的幅值和都远大于 1）
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nNoMag = countPts();
    CHECK(nNoMag > 0);

    // ① 显式门槛按**绝对幅值和**理解：调高就该筛掉东西
    ps.set("minContourMag", 4000.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nMag = countPts();
    INFO("不筛 = " << nNoMag << "，幅值和 ≥ 4000 = " << nMag);
    CHECK(nMag < nNoMag);              // 真的筛掉了
    CHECK(nMag > 0);                   // 但没把强边也一起筛没

    // ② 它必须进摘要：否则换了门槛却拿旧模型接着跑，是最难查的一类错
    const auto digest = [&]() {
        QFile f(strDir + QStringLiteral("/ref.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paramDigest")).toString();
    };
    const QString strD1 = digest();
    ps.set("minContourMag", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(digest() != strD1);

    // ③ **自动档与最短长度正交**（回归闸）。
    // 自动档（minContourMag = 0）按「平均幅值 ≥ 1.5 × 低阈」卡，与轮廓有多长无关。
    // 若哪天有人把它改回"按最短长度推"，下面两次的差值会塌成 0 —— 那正是第一版的症状。
    ps.set("minContourMag", 0.0);
    ps.set("minContourLen", 5.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nAutoShort = countPts();
    ps.set("minContourLen", 40.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nAutoLong = countPts();
    INFO("自动档：最短长度 5 → " << nAutoShort << "，40 → " << nAutoLong);
    // 长度筛收紧必然只减不增；而且因为自动档不跟着它缩放，收紧是**真的**会少
    CHECK(nAutoLong <= nAutoShort);
    CHECK(nAutoLong > 0);
}

TEST_CASE("轮廓匹配 09-20: 改建模方式/轮廓阈值必须真的重训（不能走查找期快路静默无效）") {
    const QString strDir = tempDir("rebuild");
    DirGuard guard{strDir};

    // 带点阵纹理的件：两档差别明显，点数才比得出来
    HImage img = synthPart();
    {
        HRegion dots;
        dots.GenEmptyRegion();
        for (Hlong r = 84; r < 114; r += 8) {
            for (Hlong c = 74; c < 124; c += 8) {
                HRegion one;
                one.GenRectangle1(static_cast<double>(r), static_cast<double>(c),
                                  static_cast<double>(r + 3), static_cast<double>(c + 3));
                dots = dots.Union2(one);
            }
        }
        img = img.PaintRegion(dots, 60.0, "fill");
    }
    const QString strRef = strDir + QStringLiteral("/ref.png");
    img.WriteImage("png", 0, strRef.toStdString().c_str());

    const auto countPts = [&]() {
        HXLDCont cont;
        cont.ReadObject((strDir + QStringLiteral("/ref.contours.hobj")).toStdString().c_str());
        Hlong nTotal = 0;
        for (Hlong i = 1; i <= cont.CountObj(); ++i) {
            HTuple htRow, htCol;
            cont.SelectObj(i).GetContourXld(&htRow, &htCol);
            nTotal += htRow.Length();
        }
        return nTotal;
    };

    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    // 同一个实例：先按图像档训一次
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(78.0, 68.0, 121.0, 131.0));
    ps.set("modelSource", "image");
    ps.set("textureMode", "off");
    ps.set("contrast", 20);
    ps.set("contrastLow", 10);
    ps.set("minSize", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nImage = countPts();
    CHECK(nImage > 0);

    // ① **只把建模方式切到轮廓档**，别的一个字不改 → 必须重训
    ps.set("modelSource", "contour");
    // 20260921 ZJH 把**幅值和筛**按住（09-21 新增的第二道轮廓筛）。
    // 本条用例要单独量的是「最短长度」这一个钮的效果，而幅值和是同一批轮廓上的另一道筛，
    // 不按住它，下面 ② 量到的就是两道筛叠加之后的合力——第一版我没按，
    // 结果 40 → 5 两边都是 198 点，看上去像"长度钮失效"，其实是被强度筛挡在前面。
    // 1.0 这个值等于不筛：任何一条轮廓只要有一个点（幅值 ≥ 低阈 20）其和就已经 ≥ 20
    ps.set("minContourMag", 1.0);
    // 20260921 ZJH 把**颗粒度**也钉死。本条用例原先没设它，靠的是旧缺省 1.5；
    // 09-21 缺省改成 4（对齐华睿 VisionPLUS 的同名参数）之后，那批 3×3 px 的合成纹理点
    // 直接被高斯抹平、连轮廓都不成形，于是"放宽最短长度"无东西可放进来，两次都是 198 点。
    // 这与早先那 7 条悄悄依赖 360° 旧缺省的用例是同一类问题：**受控实验必须自己钉住所有输入**，
    // 靠缺省值等于把别人改缺省的自由变成自己的红灯
    ps.set("edgeAlpha", 1.5);
    ps.set("minContourLen", 40.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nContour = countPts();
    INFO("图像档点数 = " << nImage << "，切到轮廓档之后 = " << nContour);
    CHECK(nContour != nImage);          // 模型真的换了
    CHECK(nContour < nImage * 0.7);     // 而且换成了"碎段被扔掉"的那一份

    // ② **只改轮廓筛选阈值**，别的一个字不改 → 同样必须重训
    ps.set("minContourLen", 5.0);       // 放宽到几乎不筛
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const Hlong nLoose = countPts();
    INFO("最短长度 40 → " << nContour << "，放宽到 5 → " << nLoose);
    CHECK(nLoose != nContour);          // 阈值改了，模型必须跟着变
    CHECK(nLoose > nContour);           // 筛得松 → 留下的轮廓更多

    // ③ 建模摘要也要跟着变：否则换台机器只带 .gshm 过去、参数里却是另一套筛选，
    // loadModel 会以为"摘要对得上"而复用一份根本不是按这套参数训的模型
    QString strDigestLoose;
    {
        QFile f(strDir + QStringLiteral("/ref.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        strDigestLoose = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paramDigest")).toString();
    }
    CHECK_FALSE(strDigestLoose.isEmpty());
    ps.set("minContourLen", 40.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QString strDigestTight;
    {
        QFile f(strDir + QStringLiteral("/ref.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        strDigestTight = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paramDigest")).toString();
    }
    CHECK(strDigestTight != strDigestLoose);

    // ④ 20260920 ZJH 反过来也要成立：**图像档下**改那几个轮廓键，摘要**不能**变——
    // 它们在这一档是死参数，让它们进摘要会把盘上一批老资产平白判成失配、全部重训一遍
    ps.set("modelSource", "image");
    REQUIRE(pTool->applyParams(ps, &strErr));
    QString strDigestImgA;
    {
        QFile f(strDir + QStringLiteral("/ref.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        strDigestImgA = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paramDigest")).toString();
    }
    ps.set("edgeAlpha", 3.3);            // 只动轮廓档才用得上的键
    ps.set("minContourLen", 999.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QString strDigestImgB;
    {
        QFile f(strDir + QStringLiteral("/ref.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        strDigestImgB = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("paramDigest")).toString();
    }
    CHECK(strDigestImgB == strDigestImgA);
}

// 20260920 ZJH 多模板的**API 契约用例**（用户 09-20「把多模板一起做进来」）。
// 在动算子之前先把这条路验通：HALCON 的 find_generic_shape_model 的 ModelID 参数类型是
// shape_model(-array)，C++ 绑定里有一个静态重载 HShapeModel::FindGenericShapeModel(img, HShapeModelArray, &n)；
// 每个模型可以 set 'model_identifier'（文档：必须非空、应当唯一），匹到之后能按 'model_identifier'
// 从结果里读回"这一个实例是哪个模型匹到的"。
//
// 这条不成立的话，多模板就只能退化成"逐个模型各查一遍再自己合并"——那不只是慢，
// 还要自己实现跨模型的重叠剔除（HALCON 在数组查找里是一起做的）。所以先钉住它。
TEST_CASE("轮廓匹配 09-20: HALCON 契约——一次传一组模型查找，并读回匹到的是哪一个") {
    // 两个形状差别足够大的件，各自占画面一边
    HImage img;
    img.GenImageConst("byte", 400, 300);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect;  rect.GenRectangle1(100.0, 40.0, 159.0, 139.0);    // 左边：60×100 的矩形
    HRegion circ;  circ.GenCircle(130.0, 280.0, 45.0);               // 右边：半径 45 的圆
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(circ, 220.0, "fill");

    // 各训一个模型，分别打上标识
    const auto trainOne = [&](const HRegion& roiReg, const char* szId) {
        HShapeModel m;
        m.CreateGenericShapeModel();
        m.SetGenericShapeModelParam(HTuple("metric"), HTuple("use_polarity"));
        m.SetGenericShapeModelParam(HTuple("model_identifier"), HTuple(szId));
        m.TrainGenericShapeModel(img.ReduceDomain(roiReg));
        return m;
    };
    HRegion roiRect; roiRect.GenRectangle1(90.0, 30.0, 169.0, 149.0);
    HRegion roiCirc; roiCirc.GenRectangle1(80.0, 230.0, 180.0, 330.0);
    const HShapeModel mRect = trainOne(roiRect, "矩形件");
    const HShapeModel mCirc = trainOne(roiCirc, "圆形件");

    // 20260920 ZJH 读回来确认标识真的写进去了——set 成功但读不回来的话，后面按标识分辨实例就无从谈起
    {
        const HTuple htId = mRect.GetGenericShapeModelParam(HTuple("model_identifier"));
        REQUIRE(htId.Length() > 0);
        CHECK(QString::fromUtf8(htId[0].S().Text()) == QStringLiteral("矩形件"));
    }

    // **一次把两个模型一起丢进去查**
    const HShapeModel arr[2] = {mRect, mCirc};
    const HShapeModelArray models(arr, 2);
    Hlong nCount = 0;
    const HGenericShapeModelResult res = HShapeModel::FindGenericShapeModel(img, models, &nCount);
    INFO("一次查两个模型，找到 " << nCount << " 个实例");
    REQUIRE(nCount >= 2);   // 两个件都在画面里，两个都该找到

    // 逐个实例读回「是哪个模型匹到的」
    QStringList lstIds;
    for (Hlong i = 0; i < nCount; ++i) {
        const HTuple sel(i);
        const HTuple htId = res.GetGenericShapeModelResult(sel, "model_identifier");
        REQUIRE(htId.Length() > 0);
        lstIds << QString::fromUtf8(htId[0].S().Text());
    }
    INFO("匹到的标识：" << lstIds.join(QLatin1Char(',')).toStdString());
    // 20260920 ZJH 两个标识都要出现——只出现一个说明要么没真的一起查，要么标识没跟着实例走
    CHECK(lstIds.contains(QStringLiteral("矩形件")));
    CHECK(lstIds.contains(QStringLiteral("圆形件")));

    // 20260920 ZJH 位置也要对得上：矩形件在左（列 ~90）、圆形件在右（列 ~280）。
    // 只验"标识都出现"是不够的——标识与实例配错了（张冠李戴）同样会通过上面那两条
    for (Hlong i = 0; i < nCount; ++i) {
        const HTuple sel(i);
        const QString strId = QString::fromUtf8(res.GetGenericShapeModelResult(sel, "model_identifier")[0].S().Text());
        const double dCol = res.GetGenericShapeModelResult(sel, "column")[0].D();
        if (strId == QStringLiteral("矩形件")) CHECK(dCol < 200.0);
        if (strId == QStringLiteral("圆形件")) CHECK(dCol > 200.0);
    }
}

// 20260920 ZJH 多模板端到端（用户 09-20「把多模板一起做进来」）。
// 一个节点挂两个模板，各自的参考图与模型区；查找时把启用的一起丢给 HALCON，
// 结果里逐实例带上「是哪个模板匹到的」。
//
// 这一组钉的四件事，每一件都对应一种真会发生的错法：
//   ① 两个模板都找得到，且**模板名与实例的位置对得上**——名字与实例配错（张冠李戴）是最难发现的，
//      因为两个名字都出现了、个数也对，只有位置能照出来；
//   ② 取消勾选一个 → 那个模板的实例**真的消失**（不是仍然找到却不报名字）；
//   ③ 模板名重复 / 为空 **当场拒绝**——HALCON 文档明写标识必须互不相同，否则查找时抛异常；
//   ④ 模板列表留空 = 单模板 = 老行为一个字不变。
TEST_CASE("轮廓匹配 09-20: 多模板——两个模板各自找到、名字与位置对得上、取消勾选就消失") {
    const QString strDir = tempDir("multitpl");
    DirGuard guard{strDir};

    // 左边一个矩形件、右边一个圆形件，各写一张参考图（每个模板的资产按**自己的参考图**命名）
    HImage img;
    img.GenImageConst("byte", 400, 300);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rectReg; rectReg.GenRectangle1(100.0, 40.0, 159.0, 139.0);
    HRegion circReg; circReg.GenCircle(130.0, 280.0, 45.0);
    img = img.PaintRegion(rectReg, 220.0, "fill");
    img = img.PaintRegion(circReg, 220.0, "fill");
    const QString strRefA = strDir + QStringLiteral("/tpl_a.png");
    const QString strRefB = strDir + QStringLiteral("/tpl_b.png");
    img.WriteImage("png", 0, strRefA.toStdString().c_str());
    img.WriteImage("png", 0, strRefB.toStdString().c_str());

    const auto tplJson = [&](bool bCircleOn) {
        return QStringLiteral(R"([{"name":"矩形件","on":true,"refImage":"%1","modelRoi":{"r1":90,"c1":30,"r2":169,"c2":149}},)"
                              R"({"name":"圆形件","on":%2,"refImage":"%3","modelRoi":{"r1":80,"c1":230,"r2":180,"c2":330}}])")
            .arg(strRefA, bCircleOn ? QStringLiteral("true") : QStringLiteral("false"), strRefB);
    };

    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    ParamSet ps;
    ps.set("templates", tplJson(true));
    ps.set("numMatches", 10);
    ps.set("minScore", 0.5);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    Rig rig(img);
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
    CHECK(rig.b("found"));
    const QVariantList lstNames = rig.lst("templateNames");
    const QVariantList lstCols  = rig.lst("cols");
    REQUIRE(lstNames.size() == lstCols.size());
    REQUIRE(lstNames.size() >= 2);

    // ① 两个名字都出现
    QStringList names;
    for (const QVariant& v : lstNames) names << v.toString();
    INFO("匹到的模板名：" << names.join(QLatin1Char(',')).toStdString());
    CHECK(names.contains(QStringLiteral("矩形件")));
    CHECK(names.contains(QStringLiteral("圆形件")));
    // ① 的要害：**名字与位置对得上**。矩形件在左（列 < 200）、圆形件在右（列 > 200）。
    // 少了这一条，名字与实例配错照样通过上面两句
    for (int i = 0; i < lstNames.size(); ++i) {
        const QString strName = lstNames.at(i).toString();
        const double dCol = lstCols.at(i).toDouble();
        if (strName == QStringLiteral("矩形件")) CHECK(dCol < 200.0);
        if (strName == QStringLiteral("圆形件")) CHECK(dCol > 200.0);
    }
    // 标量 templateName = 排序后第一条的模板名，必须是上面那一串里的一个
    CHECK(names.contains(rig.table.scalar(QStringLiteral("形状匹配.templateName"))[0].toString()));

    // ② 取消勾选圆形件 → 它的实例必须真的消失
    ps.set("templates", tplJson(false));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig2(img);
    REQUIRE_MESSAGE(pTool->run(rig2.ctx) == ToolStatus::Ok, rig2.ctx.strError.toStdString());
    QStringList names2;
    for (const QVariant& v : rig2.lst("templateNames")) names2 << v.toString();
    INFO("取消勾选后：" << names2.join(QLatin1Char(',')).toStdString());
    CHECK_FALSE(names2.contains(QStringLiteral("圆形件")));
}

TEST_CASE("轮廓匹配 09-20: 多模板的参数校验与向后兼容") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    // ③ 名字重复 → 当场拒绝。HALCON 文档明写各模型标识必须互不相同，否则查找时抛异常；
    // 拦在参数这一关，比让现场看见一句英文异常好得多
    {
        ParamSet ps;
        ps.set("templates", QStringLiteral(R"([{"name":"甲","refImage":"a.png"},{"name":"甲","refImage":"b.png"}])"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("重复")));
    }
    // 名字为空 → 拒绝：它是 HALCON 区分「这个实例是谁匹到的」的唯一凭据
    {
        ParamSet ps;
        ps.set("templates", QStringLiteral(R"([{"name":"","refImage":"a.png"}])"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("名字")));
    }
    // 不是合法 JSON 数组 → 拒绝，并且话里说清是 JSON 的问题
    {
        ParamSet ps;
        ps.set("templates", QStringLiteral("{不是数组}"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("JSON")));
    }
    // 空数组 → 拒绝，并提示"要么填一个、要么留空"
    {
        ParamSet ps;
        ps.set("templates", QStringLiteral("[]"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("留空")));
    }

    // ④ 20260920 ZJH 向后兼容：缺省是空串 = 单模板 = 老行为。
    // 这一条是整个多模板改动里最要紧的一句话——现场几十份老方案都不带 templates 这个键
    {
        std::unique_ptr<ITool> pFresh = registry.create(QStringLiteral("ShapeMatch"));
        REQUIRE(pFresh);
        QJsonObject o;
        pFresh->save(o);
        CHECK(o.value(QStringLiteral("templates")).toString().isEmpty());
    }
    // load(save()) 恒等（带模板列表时）。
    // 20260920 ZJH 参考图必须是**真存在**的一张：applyParams 在有东西可训时会当场训练，
    // 指向一个不存在的文件会被拒绝——这不是多模板新加的脾气，单模板下填一个坏 refImage 同样被拒
    // （见本文件「坏参考图路径报错但不崩」那条）。用例要顺着既有行为写，不是绕过它
    {
        const QString strDir2 = tempDir("multitpl_io");
        DirGuard guard2{strDir2};
        const QString strRef = strDir2 + QStringLiteral("/one.png");
        synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
        ParamSet ps;
        ps.set("templates", QStringLiteral(R"([{"name":"甲","on":true,"refImage":"%1","modelRoi":{"r1":70,"c1":60,"r2":130,"c2":140}}])").arg(strRef));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        QJsonObject o;
        pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ShapeMatch"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2;
        pOther->save(o2);
        CHECK(o2 == o);
    }
}

// 20260920 ZJH 多模板增量重训。
//
// 起因：modelBuildInputsDiffer 比的是 templates **整串**，所以改一个模板名、取消一个勾选、
// 甚至界面把同一份数组重新序列化一遍，都会判「建模输入变了」→ trainAll。没有增量的话那就是
// N 份全量重训：20 MP 的图上一份几秒，五个模板半分钟起步，而且同步卡在 applyParams 上。
//
// 怎么**证明**某一份没有被重训：看它三件套的**落盘时间**。重训必然重写 .gshm，
// 时间戳不变就等于"这一份是从盘上读回来的"。比对时间戳比比对模型内容可靠——
// 内容相同也可能是重训出了同样的结果，那样就漏掉了真正要钉的事（有没有白花那几秒）。
TEST_CASE("轮廓匹配 09-20: 改一个模板不会把其余模板一起重训") {
    const QString strDir = tempDir("multitpl_incr");
    DirGuard guard{strDir};

    HImage img;
    img.GenImageConst("byte", 400, 300);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rectReg; rectReg.GenRectangle1(100.0, 40.0, 159.0, 139.0);
    HRegion circReg; circReg.GenCircle(130.0, 280.0, 45.0);
    img = img.PaintRegion(rectReg, 220.0, "fill");
    img = img.PaintRegion(circReg, 220.0, "fill");
    const QString strRefA = strDir + QStringLiteral("/incr_a.png");
    const QString strRefB = strDir + QStringLiteral("/incr_b.png");
    img.WriteImage("png", 0, strRefA.toStdString().c_str());
    img.WriteImage("png", 0, strRefB.toStdString().c_str());

    // 甲的资产按 incr_a 命名、乙的按 incr_b —— 主干名不同是多模板的硬要求（fromSet 会拦重名主干）
    const QString strModelA = strDir + QStringLiteral("/incr_a.gshm");
    const QString strModelB = strDir + QStringLiteral("/incr_b.gshm");

    const auto tplJson = [&](const QString& strNameA) {
        return QStringLiteral(R"([{"name":"%1","on":true,"refImage":"%2","modelRoi":{"r1":90,"c1":30,"r2":169,"c2":149}},)"
                              R"({"name":"圆件","on":true,"refImage":"%3","modelRoi":{"r1":80,"c1":230,"r2":180,"c2":330}}])")
            .arg(strNameA, strRefA, strRefB);
    };

    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    ParamSet ps;
    ps.set("templates", tplJson(QStringLiteral("方件")));
    // 20260920 ZJH 查找个数必须显式放大。多模板时 num_matches_global_enable 是打开的，
    // 于是这个数限的是**总数**而不是每个模板各自的数——缺省 1 会让两个模板一共只返回一个实例。
    // 第一版用例就栽在这里：以为改名把模板搞丢了，实际是上限就只给了一个名额
    ps.set("numMatches", 10);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(QFile::exists(strModelA));
    REQUIRE(QFile::exists(strModelB));
    const QDateTime dtA0 = QFileInfo(strModelA).lastModified();
    const QDateTime dtB0 = QFileInfo(strModelB).lastModified();

    // 20260920 ZJH 文件时间戳在 Windows 上的分辨率有限，两次写挨得太近会拿到同一个值。
    // 睡 1.1 秒保证"真重训了"一定能与"没重训"区分开——否则这条用例会变成恒真
    QThread::msleep(1100);

    SUBCASE("只改一个模板的名字：两份都不重训（标识串可以在载入后改，不进摘要）") {
        ps.set("templates", tplJson(QStringLiteral("方件改名了")));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        CHECK(QFileInfo(strModelA).lastModified() == dtA0);
        CHECK(QFileInfo(strModelB).lastModified() == dtB0);
        // 改完名字，查找结果里报的必须是**新名字**——不重训不等于不改名
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        QStringList names;
        for (const QVariant& v : rig.lst("templateNames")) names << v.toString();
        INFO("改名后匹到：" << names.join(QLatin1Char(',')).toStdString());
        CHECK(names.contains(QStringLiteral("方件改名了")));
        CHECK_FALSE(names.contains(QStringLiteral("方件")));
    }

    SUBCASE("只改甲的模型区：甲重训、乙**纹丝不动**") {
        const QString strMoved =
            QStringLiteral(R"([{"name":"方件","on":true,"refImage":"%1","modelRoi":{"r1":92,"c1":32,"r2":167,"c2":147}},)"
                           R"({"name":"圆件","on":true,"refImage":"%2","modelRoi":{"r1":80,"c1":230,"r2":180,"c2":330}}])")
                .arg(strRefA, strRefB);
        ps.set("templates", strMoved);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        CHECK(QFileInfo(strModelA).lastModified() > dtA0);   // 甲的模型区变了 → 必须重训
        CHECK(QFileInfo(strModelB).lastModified() == dtB0);  // 乙一个字没改 → 一秒都不该花
    }
}

// 20260920 ZJH 摘要改成认 spec 之后最要紧的一条：**老资产的指纹一位都不许变**。
// buildInputsJson 原先读 p.modelRoi()/p.maskFile()/p.clutterFile()，现在读 spec 的同名三项；
// 单模板时调用方传的是 currentSpec()，那三项逐字就是节点级那三个——序列化结果必须逐位相同。
// 变了的后果：现场每一份盘上的模型都会被 loadModel 判成"按另一组参数训的"，
// 开机第一次跑全部强制重训，而且一条错都不报（只是慢得莫名其妙）。
TEST_CASE("轮廓匹配 09-20: 单模板的模型可以跨实例复用——摘要口径没被多模板改动改坏") {
    const QString strDir = tempDir("digest_compat");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/compat.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    const QString strModel = strDir + QStringLiteral("/compat.gshm");

    ToolRegistry registry;
    QString strErr;

    // 第一个实例：训练并落盘
    {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", 70.0}, {"c1", 60.0}, {"r2", 130.0}, {"c2", 140.0}});
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }
    REQUIRE(QFile::exists(strModel));
    const QDateTime dt0 = QFileInfo(strModel).lastModified();
    QThread::msleep(1100);

    // 第二个实例：同一组参数 → 必须**读盘复用**，不重训。
    // 这正是摘要存在的意义；口径一偏这里就会看到时间戳变了
    {
        std::unique_ptr<ITool> pOther = loadShapeMatch(registry);
        REQUIRE(pOther);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", 70.0}, {"c1", 60.0}, {"r2", 130.0}, {"c2", 140.0}});
        REQUIRE_MESSAGE(pOther->applyParams(ps, &strErr), strErr.toStdString());
    }
    CHECK(QFileInfo(strModel).lastModified() == dt0);
}

// 20260920 ZJH 多模板共用一个坐标系——靠**每份模板自己的原点十字**（用户 09-20：
// 「增加一个可以拖动的十字架，定位成功了输出十字架的坐标就好了，
//   这样不管几个模板只要定位成功都能输出同一个像素坐标」）。
//
// 这条用例把用户那句话逐字变成断言：**两份模板、两张完全不同的参考图**（零件在两张图里停的位置差很远），
// 十字架各自拖到同一个物理特征上 → 同一张检测图上，不管是谁匹到的，输出的 row/col 必须是同一个点。
//
// 为什么非要靠十字架、而不是"请在每张变体照片上框同一个特征"：
// 记 d_k = 零件在第 k 张参考图里的位置。不设十字架时模型原点 = 训练域质心 ≈ d_k + 框偏，
// 两张照片的 d_k 本来就不同（不同批次重拍、夹具挪过，差几十上百像素是常态），
// 于是两份模板报出来的 row/col 差的正是 (d_1 − d_2) —— 用户框得再准也消不掉。
// 十字架把原点**从"框在哪"改成"用户指定的那个物理点"**，这个差才真正归零。
TEST_CASE("轮廓匹配 09-20: 原点十字让 N 份模板输出同一个像素坐标") {
    const QString strDir = tempDir("origin_cross");
    DirGuard guard{strDir};

    // 20260920 ZJH 两张参考图刻意**不配准**：同一个零件，一张停在左上、一张停在右下，差 (60, 120)。
    // 这正是现场两次拍照的真实样子，也是"只靠框同一个特征"救不回来的那个量
    const double dShiftRow = 60.0, dShiftCol = 120.0;
    const auto makeRef = [&](double dR, double dC) {
        HImage img;
        img.GenImageConst("byte", 400, 300);
        img = img.ScaleImage(0.0, 30.0);
        // 一个带缺口的方块：不是旋转对称的，姿态唯一
        HRegion body; body.GenRectangle1(dR, dC, dR + 59.0, dC + 79.0);
        HRegion notch; notch.GenRectangle1(dR, dC, dR + 19.0, dC + 19.0);
        img = img.PaintRegion(body.Difference(notch), 220.0, "fill");
        return img;
    };
    // 十字架都放在**零件左上角**这个物理特征上（两张图里它的像素坐标不同，但指的是同一个物理点）
    const double dCrossRowA = 100.0, dCrossColA = 60.0;
    const double dCrossRowB = 100.0 + dShiftRow, dCrossColB = 60.0 + dShiftCol;

    const QString strRefA = strDir + QStringLiteral("/cross_a.png");
    const QString strRefB = strDir + QStringLiteral("/cross_b.png");
    makeRef(dCrossRowA, dCrossColA).WriteImage("png", 0, strRefA.toStdString().c_str());
    makeRef(dCrossRowB, dCrossColB).WriteImage("png", 0, strRefB.toStdString().c_str());

    ToolRegistry registry;
    QString strErr;

    // 20260920 ZJH 分两次跑：先只启用模板甲、再只启用模板乙，各自在**同一张检测图**上定位。
    // 两次的输出必须落在同一个像素点上——这就是用户说的「不管几个模板只要定位成功都能输出同一个像素坐标」。
    // 之所以一次只启用一个，是为了让"这一帧是谁匹到的"完全确定，
    // 而不是靠分数高低去猜（两份模板长得一样，一起搜时谁赢是不确定的）
    HImage imgSearch = makeRef(210.0, 170.0);   // 检测图里零件停在第三个位置，与两张参考图都不同

    const auto runWith = [&](bool bUseA, double* pRow, double* pCol) {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("templates",
               QStringLiteral(R"([{"name":"甲","on":%1,"refImage":"%2","modelRoi":{"r1":95,"c1":55,"r2":165,"c2":145},)"
                              R"("origin":{"row":%3,"col":%4}},)"
                              R"({"name":"乙","on":%5,"refImage":"%6","modelRoi":{"r1":155,"c1":175,"r2":225,"c2":265},)"
                              R"("origin":{"row":%7,"col":%8}}])")
                   .arg(bUseA ? QStringLiteral("true") : QStringLiteral("false"), strRefA)
                   .arg(dCrossRowA).arg(dCrossColA)
                   .arg(bUseA ? QStringLiteral("false") : QStringLiteral("true"), strRefB)
                   .arg(dCrossRowB).arg(dCrossColB));
        ps.set("minScore", 0.5);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(imgSearch);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE_MESSAGE(rig.b("found"), (bUseA ? "模板甲没找到" : "模板乙没找到"));
        CHECK(rig.table.scalar(QStringLiteral("形状匹配.templateName"))[0].toString()
              == (bUseA ? QStringLiteral("甲") : QStringLiteral("乙")));
        *pRow = rig.d("row");
        *pCol = rig.d("col");
    };

    double dRowA = 0, dColA = 0, dRowB = 0, dColB = 0;
    runWith(true, &dRowA, &dColA);
    runWith(false, &dRowB, &dColB);

    INFO("模板甲报 (" << dRowA << ", " << dColA << ")；模板乙报 (" << dRowB << ", " << dColB << ")");
    // ==== 用户那句话的字面断言 ====
    CHECK(dRowA == doctest::Approx(dRowB).epsilon(0.01));
    CHECK(dColA == doctest::Approx(dColB).epsilon(0.01));
    // 而且落点就是检测图里那个物理特征（零件左上角）
    CHECK(dRowA == doctest::Approx(210.0).epsilon(0.02));
    CHECK(dColA == doctest::Approx(170.0).epsilon(0.02));

    // 20260920 ZJH 反面：把十字架**摘掉**（回到"原点 = 训练域质心"），两份模板报的坐标就会分家。
    //
    // 差的到底是什么量，这里要说准——第一版我写成"两张参考图里零件停的位置差 (60,120)"，
    // 跑出来两边却完全一致，因为那个量**被约掉了**：模型原点跟着质心走，而 base 一律减第一份的参考点，
    // 残差是 (e_1 − e_k)，也就是「两次**框**得一不一样」，与零件在照片里停在哪无关。
    // 所以反面构造必须是「框法不同」：下面把模板乙的模型区往下/右各多留 60 px（现场两张照片上
    // 各拖一次框，本来就不可能拖得一模一样），质心因此偏约 (30,30)，两份模板报的坐标就差这么多。
    //
    // 十字架的价值正在这里：它把原点**从"框在哪"换成"用户指定的那个物理点"**，
    // 于是框得准不准不再影响输出——而"两张照片上把框拖得逐像素一致"这件事，人手根本做不到。
    // 少了这一句，上面那两条可能只是因为"这个用例恰好把两个框拖得一样"而恒真
    const auto runNoCross = [&](bool bUseA, double* pRow, double* pCol) {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("templates",
               QStringLiteral(R"([{"name":"甲","on":%1,"refImage":"%2","modelRoi":{"r1":95,"c1":55,"r2":165,"c2":145}},)"
                              R"({"name":"乙","on":%3,"refImage":"%4","modelRoi":{"r1":155,"c1":175,"r2":285,"c2":325}}])")
                   .arg(bUseA ? QStringLiteral("true") : QStringLiteral("false"), strRefA)
                   .arg(bUseA ? QStringLiteral("false") : QStringLiteral("true"), strRefB));
        ps.set("minScore", 0.5);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(imgSearch);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.b("found"));
        *pRow = rig.d("row");
        *pCol = rig.d("col");
    };
    double dNoRowA = 0, dNoColA = 0, dNoRowB = 0, dNoColB = 0;
    runNoCross(true, &dNoRowA, &dNoColA);
    runNoCross(false, &dNoRowB, &dNoColB);
    INFO("不设十字架时：甲 (" << dNoRowA << ", " << dNoColA << ")；乙 (" << dNoRowB << ", " << dNoColB << ")");
    // 框偏 60 px → 质心偏约 30 px → 两份模板报的坐标差约 30 px。阈值取 20，留出余量
    CHECK(std::hypot(dNoRowA - dNoRowB, dNoColA - dNoColB) > 20.0);
}

// 20260920 ZJH 原点十字**不会把输出钉死**（用户 09-20 追问：「如果来料2有位置波动还是输出同一个坐标
// 是不是不合理，和固定位置有什么区别」）。
//
// 这个疑问抓得很准，也是「输出同一个坐标」这句话最容易被读错的地方。说清楚：
//   · 「同一个坐标」的作用域是**同一帧里、不同模板之间**——同一件来料，不管这一帧是模板1 还是模板2
//     匹上的，报出来必须是同一个点，不能因为换了个模板就整体偏几十像素；
//   · **不是**「不同来料之间」。十字架标的是零件上的一个**物理点**（孔心、角点……），
//     来料挪了、转了，那个物理点跟着挪、跟着转，输出跟着变——定位功能一点没丢。
//
// 这条用例把两件事同时钉住：零件在视野里走一圈（平移 + 旋转），
//   ① 输出**跟着零件走**（与固定输出的区别：固定输出会恒等于某个常数，这里逐个位置都不同且对得上）；
//   ② 每一个位置上，两份模板报的是**同一个点**（这才是十字架要解决的那件事）。
TEST_CASE("轮廓匹配 09-20: 原点十字跟着来料走——不是把输出钉死") {
    const QString strDir = tempDir("origin_motion");
    DirGuard guard{strDir};

    // 与上一条用例同一套造型：带缺口的方块（不是旋转对称的，姿态唯一）
    const auto makePart = [](double dR, double dC) {
        HImage img;
        img.GenImageConst("byte", 500, 500);
        img = img.ScaleImage(0.0, 30.0);
        HRegion body; body.GenRectangle1(dR, dC, dR + 59.0, dC + 79.0);
        HRegion notch; notch.GenRectangle1(dR, dC, dR + 19.0, dC + 19.0);
        return img.PaintRegion(body.Difference(notch), 220.0, "fill");
    };
    // 两张参考图：同一个零件停在**不同位置**，且两次的框**故意框得不一样**
    // （下/右多留 60 px）——现场两张照片上各拖一次框，本来就不可能拖得一模一样
    const double dCrossRowA = 100.0, dCrossColA = 60.0;    // 十字架 = 零件左上角这个物理点
    const double dCrossRowB = 160.0, dCrossColB = 180.0;
    const QString strRefA = strDir + QStringLiteral("/mot_a.png");
    const QString strRefB = strDir + QStringLiteral("/mot_b.png");
    makePart(dCrossRowA, dCrossColA).WriteImage("png", 0, strRefA.toStdString().c_str());
    makePart(dCrossRowB, dCrossColB).WriteImage("png", 0, strRefB.toStdString().c_str());

    ToolRegistry registry;
    QString strErr;

    const auto tplJson = [&](bool bUseA) {
        return QStringLiteral(R"([{"name":"甲","on":%1,"refImage":"%2","modelRoi":{"r1":95,"c1":55,"r2":165,"c2":145},)"
                              R"("origin":{"row":%3,"col":%4}},)"
                              R"({"name":"乙","on":%5,"refImage":"%6","modelRoi":{"r1":155,"c1":175,"r2":285,"c2":325},)"
                              R"("origin":{"row":%7,"col":%8}}])")
            .arg(bUseA ? QStringLiteral("true") : QStringLiteral("false"), strRefA)
            .arg(dCrossRowA).arg(dCrossColA)
            .arg(bUseA ? QStringLiteral("false") : QStringLiteral("true"), strRefB)
            .arg(dCrossRowB).arg(dCrossColB);
    };

    // 来料在视野里的四个位置：三处平移 + 一处带旋转。
    // 位置**两两不同**是这条用例的前提——全都一样的话，「跟着走」与「钉死」就分不开了
    struct Pose { double dRow, dCol, dDeg; };
    const QVector<Pose> vecPoses{{210.0, 170.0, 0.0}, {120.0, 300.0, 0.0}, {330.0, 90.0, 0.0}, {250.0, 250.0, 12.0}};

    QVector<QPair<double, double>> vecGotA, vecGotB;
    for (const Pose& pose : vecPoses) {
        HImage imgSearch = makePart(pose.dRow, pose.dCol);
        if (pose.dDeg != 0.0) {
            // 绕图心转一下：姿态变了，十字架那个物理点也跟着转到别处去
            HHomMat2D rot; rot.HomMat2dIdentity();
            rot = rot.HomMat2dRotate(pose.dDeg * 3.14159265358979 / 180.0, 250.0, 250.0);
            imgSearch = imgSearch.AffineTransImage(rot, "constant", "false");
        }
        for (int nWhich = 0; nWhich < 2; ++nWhich) {
            const bool bUseA = nWhich == 0;
            std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
            REQUIRE(pTool);
            ParamSet ps;
            ps.set("templates", tplJson(bUseA));
            ps.set("minScore", 0.5);
            // 20260921 ZJH 这里原先写的是 "angleExtentDeg" —— **一个根本不存在的键**（真名是 angleExtent）。
            // 它一直"有效"纯属巧合：那时 angleExtent 的缺省就是 360。用户 09-21 把缺省定成 5 之后立刻露馅。
            // 写错键名不报错、ParamSet::validate 只会把缺失的键补成缺省 —— 这类静默无效是本算子反复踩的坑
            ps.set("angleStart", -180.0); ps.set("angleExtent", 360.0);   // 允许转：不放开的话旋转那一档根本匹不到
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
            Rig rig(imgSearch);
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
            REQUIRE_MESSAGE(rig.b("found"), (bUseA ? "模板甲没找到" : "模板乙没找到"));
            (bUseA ? vecGotA : vecGotB).push_back({rig.d("row"), rig.d("col")});
        }
    }
    REQUIRE(vecGotA.size() == vecPoses.size());
    REQUIRE(vecGotB.size() == vecPoses.size());

    // 20260920 ZJH 实测值常驻在测试输出里：这条用例回答的是一个**概念**问题
    // （「跟着走」还是「钉死」），光看断言通过不够直观，把数字摆出来一眼就看明白
    for (int i = 0; i < vecPoses.size(); ++i) {
        MESSAGE("来料在 (" << vecPoses[i].dRow << "," << vecPoses[i].dCol << ") 转 " << vecPoses[i].dDeg
                << "° → 甲报 (" << vecGotA[i].first << "," << vecGotA[i].second
                << ") 乙报 (" << vecGotB[i].first << "," << vecGotB[i].second << ")");
    }
    for (int i = 0; i < vecPoses.size(); ++i) {
        INFO("位置 " << i << "：甲 (" << vecGotA[i].first << ", " << vecGotA[i].second << ")；乙 ("
                     << vecGotB[i].first << ", " << vecGotB[i].second << ")");
        // ② 同一帧里两份模板报同一个点（十字架要解决的那件事）
        CHECK(vecGotA[i].first == doctest::Approx(vecGotB[i].first).epsilon(0.02));
        CHECK(vecGotA[i].second == doctest::Approx(vecGotB[i].second).epsilon(0.02));
    }

    // ① **跟着来料走**：四个位置报出来的坐标必须两两不同，而且差距与来料实际挪的距离同量级。
    // 这一条就是「和固定位置有什么区别」的答案——固定输出的话下面这些距离全是 0
    for (int i = 1; i < vecPoses.size(); ++i) {
        const double dMoved = std::hypot(vecPoses[i].dRow - vecPoses[0].dRow, vecPoses[i].dCol - vecPoses[0].dCol);
        const double dReported = std::hypot(vecGotA[i].first - vecGotA[0].first, vecGotA[i].second - vecGotA[0].second);
        INFO("第 " << i << " 个位置：来料挪了 " << dMoved << " px，报出来的坐标挪了 " << dReported << " px");
        CHECK(dReported > 30.0);   // 绝不是钉死的
    }
    // 前三档是纯平移，报出来的位移应当与来料的位移**逐分量相等**（旋转那一档另算，
    // 绕图心转会把零件带到别处去，位移不等于 pose 里那两个数）
    for (int i = 1; i <= 2; ++i) {
        CHECK((vecGotA[i].first - vecGotA[0].first) == doctest::Approx(vecPoses[i].dRow - vecPoses[0].dRow).epsilon(0.05));
        CHECK((vecGotA[i].second - vecGotA[0].second) == doctest::Approx(vecPoses[i].dCol - vecPoses[0].dCol).epsilon(0.05));
    }
}

// 20260921 ZJH 金字塔层数改成由**模型区短边**推出的写死公式（用户 09-21「减少参数」+「不能自动」）。
//
// 这一格是本算子最贵的坑，实测过：用户现场手填 2，20 MP 图上查找 **11652 ms/帧**；同一张图、
// 同一块模型区，公式给的 6 层是 **13.7 ms**，分数两边都是 0.9836 —— 850 倍没换到任何精度。
//
// 为什么这是"写死"而不是"自动"（用户明确说不能自动）：公式只看**用户自己画的那个框的短边**，
// 不看图像内容。同一个框在任何机器、任何图上都是同一个数，可预测、可复核，
// 而且用户改框就能改它。HALCON 的 'auto' 才是自动 —— 它按图像内容现猜。
TEST_CASE("轮廓匹配 09-21: 金字塔层数由模型区短边推出，不再交给 auto") {
    const QString strDir = tempDir("levels");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/lv.png");

    // 造一张够大的图，好让大框真能建出 6 层
    HImage img;
    img.GenImageConst("byte", 1200, 1000);
    img = img.ScaleImage(0.0, 30.0);
    HRegion body;  body.GenRectangle1(200.0, 200.0, 799.0, 899.0);
    HRegion notch; notch.GenRectangle1(200.0, 200.0, 349.0, 349.0);
    img = img.PaintRegion(body.Difference(notch), 220.0, "fill");
    img.WriteImage("png", 0, strRef.toStdString().c_str());

    ToolRegistry registry;
    QString strErr;

    // 框的短边 → 期望层数：clamp(floor(log2(短边/16)), 3, 6)
    //   700 px → log2(43.75) = 5.45 → 5
    //   120 px → log2(7.5)   = 2.9  → 钳到 3
    struct Case { double dR1, dC1, dR2, dC2; int nWant; const char* szWhy; };
    const QVector<Case> vecCases{
        {190.0, 190.0, 889.0, 909.0, 5, "短边 700 px 的大框"},
        {300.0, 300.0, 419.0, 519.0, 3, "短边 120 px 的小框，钳到下限 3"},
    };

    for (const Case& c : vecCases) {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", c.dR1}, {"c1", c.dC1}, {"r2", c.dR2}, {"c2", c.dC2}});
        ps.set("numLevels", 0);   // 缺省：走公式
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

        // 层数从**落盘的摘要**里读：那正是 buildInputsJson 记下来的那个数，
        // 也是判"盘上这份模型是不是按当前参数训的"所用的那个数
        const QString strJson = strDir + QStringLiteral("/lv.model.json");
        REQUIRE(QFile::exists(strJson));
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        const int nGot = o.value(QStringLiteral("numLevels")).toInt();
        INFO(c.szWhy << "：摘要里记的层数 = " << nGot << "，期望 " << c.nWant);
        CHECK(nGot == c.nWant);
    }

    // 20260921 ZJH 用户在方案文件里**刻意写过**的值照他的来——控制权没丢，
    // 只是从"随手可填"变成"要刻意去改"（参数已移进 Hidden 档，属性表不再渲染它）
    {
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", QVariantMap{{"r1", 190.0}, {"c1", 190.0}, {"r2", 889.0}, {"c2", 909.0}});
        ps.set("numLevels", 4);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        QFile f(strDir + QStringLiteral("/lv.model.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        CHECK(o.value(QStringLiteral("numLevels")).toInt() == 4);
    }
}

// ===========================================================================
// 20260922 ZJH m_slots 的不变式：**它永远描述当前真正装着的那套模型**。
//
// 评审很早就指出 loadModel() 换掉 m_model 却不动 m_slots，但一直没修。追下来这条路真能走到，
// 而且是一条**静默错**（找得到、分数正常、一条错都不报，用的却是已经不在配置里的模板）：
//   ① 配 2 个模板训一次 → m_slots = 2；
//   ② 清空模板清单，而节点级 refImage 为空（只有 modelFile 的复用型节点）
//      → applyParams 落到「建模输入变了、又没有参考图可重训」那条死路，
//        m_bHasModel = false，而 m_slots 原封不动；
//   ③ 下次只改了查找期参数 → !m_bHasModel → loadModel() 装回单模板模型并 return true，
//      但 applySearchParams 与 run() 都是「槽非空就用槽、否则才用 m_model」，
//      于是刚装进来的那一份被整个晾在一边。
//
// 可观测量取 templateName：多模板命中时是模板名，单模板时是空串。
// ===========================================================================

TEST_CASE("轮廓匹配 09-22: 装回单模板之后，查找期参数必须真的落到那份模型上（m_slots 不变式）") {
    // 20260922 ZJH 评审很早指出 loadModel() 换掉 m_model 却不动 m_slots，一直没修。
    //
    // **机理**（我前两版都推断错了，记在这里）：run() 分支判的是当前参数
    // `!templates().trimmed().isEmpty()`，不是 m_slots 是否为空——所以清空模板之后
    // run() 本来就走单模型路径，陈旧的槽它碰都不碰。真正出事的是 **applySearchParams()**：
    // 它判的恰恰是 m_slots.isEmpty()，而 loadModel 末尾就调了它一次。
    // 于是装回单模板模型之后，相似度/角度窗/个数/重叠/贪婪度/亚像素/超时**全写进那批陈旧的槽**，
    // 刚装进来的 m_model 一个字都没收到，带着训练时烘进去的那套参数在跑——
    // 用户改了参数毫无反应，一条错都不报。
    //
    // 判据取**角度窗**：把窗口挪到 [90°, 95°]，而件在 0°。
    // 参数真落到 m_model 上就找不到；落到旧槽里则 m_model 仍是训练时的 [0°, 5°]，照样找得到。
    // （相似度不适合当判据：合成件的分数接近 1.0，0.5 与 0.99 都能过，区分不开。）
    const QString strDir = tempDir("slotinv");
    DirGuard guard{strDir};

    HImage img;
    img.GenImageConst("byte", 400, 300);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rectReg; rectReg.GenRectangle1(100.0, 40.0, 159.0, 139.0);
    HRegion circReg; circReg.GenCircle(130.0, 280.0, 45.0);
    img = img.PaintRegion(rectReg, 220.0, "fill");
    img = img.PaintRegion(circReg, 220.0, "fill");
    const QString strRefA = strDir + QStringLiteral("/tpl_a.png");
    const QString strRefB = strDir + QStringLiteral("/tpl_b.png");
    img.WriteImage("png", 0, strRefA.toStdString().c_str());
    img.WriteImage("png", 0, strRefB.toStdString().c_str());
    const QString strModelFile = strDir + QStringLiteral("/single.gshm");

    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    QString strErr;

    // ---- ① 先按**单模板**训一次并落盘：第 ④ 步 loadModel 要读的就是这一份。
    //         建模输入必须与第 ③ 步生效的那一组逐位相同，否则摘要对不上、loadModel 直接拒绝
    ParamSet ps;
    ps.set("refImage", strRefA);
    ps.set("modelFile", strModelFile);
    ps.set("modelRoi", roi(90.0, 30.0, 169.0, 149.0));
    ps.set("numMatches", 10);
    ps.set("minScore", 0.5);
    ps.set("angleStart", 0.0);
    ps.set("angleExtent", 5.0);
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(QFile::exists(strModelFile));
    {
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        CHECK(rig.b("found"));   // 前提：0° 窗口下找得到
    }

    // ---- ② 切成两个模板：m_slots 变成 2 份 ----
    ps.set("templates", QStringLiteral(R"([{"name":"矩形件","on":true,"refImage":"%1","modelRoi":{"r1":90,"c1":30,"r2":169,"c2":149}},)"
                                       R"({"name":"圆形件","on":true,"refImage":"%2","modelRoi":{"r1":80,"c1":230,"r2":180,"c2":330}}])")
                            .arg(strRefA, strRefB));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig(img);
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        CHECK_FALSE(rig.table.scalar(QStringLiteral("形状匹配.templateName"))[0].toString().isEmpty());
    }

    // ---- ③ 清空模板清单 + 清空节点级 refImage（refImage 不在 modelBuildInputsDiffer 里，
    //         清它不触发重训、也不改摘要）→ 落到「建模输入变了、又没有参考图可重训」那条死路：
    //         m_bHasModel = false，而 m_slots 原封不动留着那 2 份
    ps.set("templates", QString());
    ps.set("refImage", QString());
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // ---- ④ 只改**查找期**键：把角度窗挪到 [90°, 95°]。
    //         不重训、不改建模输入 → !m_bHasModel → 走 loadModel 装回单模板模型，
    //         并在末尾 applySearchParams() 把这个新角度窗写下去
    ps.set("angleStart", 90.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    Rig rig(img);
    const ToolStatus st = pTool->run(rig.ctx);
    const bool bFound = rig.b("found");
    INFO("角度窗挪到 [90,95] 之后：status = " << static_cast<int>(st)
         << " found = " << bFound << " err = 「" << rig.ctx.strError.toStdString() << "」");
    // **要害**：件在 0°、窗口在 [90°,95°]，找不到才是对的。
    // 槽没清掉的话，这个角度窗写进了那 2 份陈旧的槽，m_model 仍是训练时的 [0°,5°]，照样找得到——
    // 撤掉 ShapeMatchTool 里那三处 m_slots.clear()，这一条会红
    CHECK_FALSE(bFound);
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2 段 2（TDD）：彩色图查找前与训练同样转灰度
// ============================================================================
// 训练端对参考图 CountChannels()>1 就 Rgb1ToGray（亮度），查找端却把三通道图原样交给 HALCON。
// create_shape_model 文档原文：use_polarity / ignore_global_polarity / ignore_local_polarity 三种度量只认单通道，
// 「If a multichannel image is used as the model image or as the search image, only the first channel will be used
// (and no error message will be returned)」——于是查找看的是**红通道**，训练看的是**亮度**，两边不是同一张图。
// 构造：R 通道恒 128（一条边都没有），G / B = 合成零件。训练端亮度 ≈ 38 + 0.70·g，边缘保留七成；
// 修复前查找端只看平的红通道 → 一个都找不到
TEST_CASE("形状匹配 讲义精读 P2: 彩色图查找与训练同样先转灰度——红通道没有对比度也要找得到") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("color");
    DirGuard guard{strDir};
    // 20260929 ZJH 合成彩色零件：红通道平、绿蓝通道是零件
    const HImage hoGray = synthPart();
    HImage hoFlat;
    hoFlat.GenImageConst("byte", 200, 200);
    hoFlat = hoFlat.ScaleImage(0.0, 128.0);   // 恒 128，一条边都没有
    const HImage hoColor = hoFlat.Compose3(hoGray, hoGray);
    REQUIRE(hoColor.CountChannels()[0].L() == 3);
    const QString strRef = strDir + QStringLiteral("/ref.png");
    hoColor.WriteImage("png", 0, strRef.toStdString().c_str());   // 彩色参考图：训练端自己会转灰度

    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strDir + QStringLiteral("/model.gshm"));
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // 20260929 ZJH 同一张彩色图上找：修复前 found=false（查找端只看红通道）
    Rig rig(hoColor);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("score") > 0.9);
    CHECK(rig.d("row") == doctest::Approx(100.0).epsilon(0.02));
    // 20260929 ZJH 平移 + 旋转后的彩色图：位姿照样跟得上
    rig.setImage(moved(hoColor, 20.0, 15.0, 10.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("angle") == doctest::Approx(10.0).epsilon(0.15));
    // 20260929 ZJH 灰度图照旧（转灰度只对多通道生效，单通道一字不动）
    rig.setImage(hoGray);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}

// 20261026 ZJH P2-t1（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-2）：训练摘要补上这次实际用的值——
// 模板页「自动值」读它（原来只显示原始的 0）。角步、首层 / 顶层点数、训练耗时每次都写；从轮廓建模另写最短轮廓与幅值和的实际门槛
TEST_CASE("P2-t1 shape match training summary records what training actually used: angle step, point counts, train time; contour mode adds the min contour length and magnitude") {
    const QString strDir = tempDir("applied");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ap.png");
    HImage img;
    img.GenImageConst("byte", 640, 480);
    img = img.ScaleImage(0.0, 30.0);
    HRegion body;  body.GenRectangle1(120.0, 150.0, 359.0, 489.0);
    HRegion notch; notch.GenRectangle1(120.0, 150.0, 199.0, 229.0);
    img = img.PaintRegion(body.Difference(notch), 220.0, "fill");
    img.WriteImage("png", 0, strRef.toStdString().c_str());
    ToolRegistry registry;
    QString strErr;
    const auto fnJson = [&strDir]() {   // 20261026 ZJH 读落盘的摘要
        QFile f(strDir + QStringLiteral("/ap.model.json"));
        if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
        return QJsonDocument::fromJson(f.readAll()).object();
    };
    const QVariantMap roi{{"r1", 100.0}, {"c1", 130.0}, {"r2", 380.0}, {"c2", 510.0}};   // 20261026 ZJH 周长 2 × (280 + 380) = 1320
    {   // 20261026 ZJH 从图建模：角步 / 点数 / 耗时；没有轮廓筛的两项
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const QJsonObject o = fnJson();
        REQUIRE_FALSE(o.isEmpty());
        CHECK(o.value(QStringLiteral("angleStepApplied")).toDouble() > 0.0);
        CHECK(o.value(QStringLiteral("pointsBottom")).toInteger() > 0);
        CHECK(o.value(QStringLiteral("pointsTop")).toInteger() > 0);
        CHECK(o.value(QStringLiteral("pointsTop")).toInteger() <= o.value(QStringLiteral("pointsBottom")).toInteger());   // 20261026 ZJH 顶层点少
        CHECK(o.contains(QStringLiteral("trainMs")));
        CHECK(o.value(QStringLiteral("trainMs")).toInteger() >= 0);
        CHECK_FALSE(o.contains(QStringLiteral("minContourLenApplied")));
    }
    {   // 20261026 ZJH 从轮廓建模、两项都自动：最短轮廓 = 周长 / 20 = 66；幅值和是每点门槛 1.5 × 轮廓低阈（缺省 20）
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi);
        ps.set("modelSource", QStringLiteral("contour"));
        ps.set("minContourLen", 0.0);
        ps.set("minContourMag", 0.0);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const QJsonObject o = fnJson();
        CHECK(o.value(QStringLiteral("minContourLenApplied")).toDouble() == doctest::Approx(66.0));
        CHECK(o.value(QStringLiteral("minContourMagAuto")).toBool());
        CHECK(o.value(QStringLiteral("minContourMagApplied")).toDouble() == doctest::Approx(30.0));
    }
    {   // 20261026 ZJH 手填的照写：最短轮廓 40、幅值和 900（整条的和，不是每点门槛）
        std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
        REQUIRE(pTool);
        ParamSet ps;
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi);
        ps.set("modelSource", QStringLiteral("contour"));
        ps.set("minContourLen", 40.0);
        ps.set("minContourMag", 900.0);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const QJsonObject o = fnJson();
        CHECK(o.value(QStringLiteral("minContourLenApplied")).toDouble() == doctest::Approx(40.0));
        CHECK_FALSE(o.value(QStringLiteral("minContourMagAuto")).toBool());
        CHECK(o.value(QStringLiteral("minContourMagApplied")).toDouble() == doctest::Approx(900.0));
    }
}

// 20261026 ZJH P2-t1 评审：摘要里的首层点数就是模型轮廓文件的点数；角步是度（0.01–5 之间，不是弧度）
TEST_CASE("P2-t1 shape match summary point count equals the contour file and the angle step is in degrees") {
    const QString strDir = tempDir("applied2");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ap2.png");
    HImage img;
    img.GenImageConst("byte", 640, 480);
    img = img.ScaleImage(0.0, 30.0);
    HRegion body;  body.GenRectangle1(120.0, 150.0, 359.0, 489.0);
    img = img.PaintRegion(body, 220.0, "fill");
    img.WriteImage("png", 0, strRef.toStdString().c_str());
    ToolRegistry registry;
    QString strErr;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelRoi", QVariantMap{{"r1", 100.0}, {"c1", 130.0}, {"r2", 380.0}, {"c2", 510.0}});
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    QFile f(strDir + QStringLiteral("/ap2.model.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    HXLDCont cont;
    cont.ReadObject((strDir + QStringLiteral("/ap2.contours.hobj")).toStdString().c_str());
    qint64 nPts = 0;   // 20261026 ZJH 轮廓文件里的点数
    for (Hlong i = 1; i <= cont.CountObj(); ++i) {
        HTuple htR, htC;
        cont.SelectObj(i).GetContourXld(&htR, &htC);
        nPts += htR.Length();
    }
    CHECK(o.value(QStringLiteral("pointsBottom")).toInteger() == nPts);
    const double dStep = o.value(QStringLiteral("angleStepApplied")).toDouble();
    CHECK(dStep > 0.01);
    CHECK(dStep < 5.0);
}

// 20261102 ZJH 第 1 刀 A5（用户 11-02 选「改成对称 ±5°」，改的是 09-21 那组缺省里的角度两项）：新建节点的角度窗对称——
// 起始角 −5、范围 10 = 查 −5°～+5°；原来 0 / 5 只查正方向，来料往负方向偏一点就找不到。最短轮廓 20、对比度 20 不动
TEST_CASE("Cut 1 A5 shape match: a new node searches a symmetric ±5 degree window by default") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    double dStart = 0.0, dExtent = 0.0;   // 20261102 ZJH 规格里的两个缺省
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.strKey == "angleStart") dStart = s.varDefault.toDouble();
        if (s.strKey == "angleExtent") dExtent = s.varDefault.toDouble();
    }
    CHECK(dStart == doctest::Approx(-5.0));
    CHECK(dExtent == doctest::Approx(10.0));
    // 20261102 ZJH 新节点（什么都没设）落盘也是这组：按缺省补齐后存
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("angleStart").toDouble() == doctest::Approx(-5.0));
    CHECK(o.value("angleExtent").toDouble() == doctest::Approx(10.0));
    CHECK(o.value("contrast").toInt() == 20);   // 20261102 ZJH 09-21 那组里别的不动
}
