// 20260916 ZJH M6e P2 划痕（lines_gauss，书 10.2.3 / 16.2）。判据：
//   ① 一条已知长度与宽度的合成划痕 + 随机噪点 + 几个孤立小点：条数恰 1、长度误差 < 3%、线宽误差 < 1 px，
//      噪点与小点一条都不误报（靠 minLength）；
//   ② 同图高斯模糊后**仍**检出（划痕在失焦图上更常见，lines_gauss 靠二阶导对糊的线仍敏感）；
//   ③ 极性选反了一条都找不到——这是现场最常见的配置错，用例钉住它的表现是「零条」而不是异常；
//   ④ 判定四条、量宽关着时 maxWidth 为 NaN 且挂上限判 NG、出图、跨键校验、JSON 往返。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include "ToolHelpers.h"   // 20260929 ZJH ScopedOperatorTimeout 的单测（守卫本身是 header-only，算子 DLL 各自内联一份）
#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <random>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadSl(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ScratchLines"));
}
// 底 150 + 均匀噪声 ±8；一条从 (100,100) 到 (241,241) 的暗划痕（灰 60，宽 3 px，用点到线段的距离画）；
// 三个孤立暗点（直径 5）当干扰
HImage scratchImage(bool bWithScratch) {
    const int W = 400, H = 400;
    std::vector<unsigned char> px(static_cast<size_t>(W) * H);
    std::mt19937 rng(11); std::uniform_int_distribution<int> noise(-8, 8);
    const double x1 = 100, y1 = 100, x2 = 241, y2 = 241;
    const double dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
    for (int r = 0; r < H; ++r) for (int c = 0; c < W; ++c) {
        double v = 150.0 + noise(rng);
        if (bWithScratch) {
            const double t = std::clamp(((c - x1) * dx + (r - y1) * dy) / len2, 0.0, 1.0);
            const double px_ = x1 + t * dx, py_ = y1 + t * dy;
            const double d = std::hypot(c - px_, r - py_);
            if (d <= 1.5) v = 60.0;
        }
        for (const auto& [cr, cc] : {std::pair{60, 320}, std::pair{330, 80}, std::pair{300, 330}})
            if (std::hypot(r - cr, c - cc) <= 2.5) v = 60.0;
        px[static_cast<size_t>(r) * W + c] = static_cast<unsigned char>(std::clamp(v, 0.0, 255.0));
    }
    return HImage("byte", W, H, px.data());
}
double res(ResultTable& t, const char* k) {
    const QVariantList l = t.scalar(QStringLiteral("划痕.") + QLatin1String(k));
    return l.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : l[0].toDouble();
}
void runOn(ITool* pTool, const HImage& img, ResultTable& tab) {
    tab.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &tab;
    ToolContext ctx(rc); ctx.strNode = "划痕";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
}
ParamSet baseParams() {
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 389.0}, {"c2", 389.0}});
    ps.set("lightDark", QStringLiteral("dark"));
    ps.set("sigma", 1.8); ps.set("lowThresh", 2.0); ps.set("highThresh", 6.0);
    ps.set("extractWidth", true); ps.set("minLength", 30.0);
    return ps;
}
}   // namespace

TEST_CASE("划痕: 一条已知划痕 + 噪点——条数恰 1、长度与线宽准、噪点零误报；糊了仍检出；极性反了零条") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSl(registry); REQUIRE(pTool);
    CHECK(pTool->category() == "检测");
    QString strErr;
    ParamSet ps = baseParams();
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const HImage img = scratchImage(true);
    ResultTable t; runOn(pTool.get(), img, t);
    const double dTrueLen = std::hypot(141.0, 141.0);   // 199.4
    INFO("条数 " << res(t, "count") << "，最长 " << res(t, "maxLength") << "（真值 " << dTrueLen << "），最宽 " << res(t, "maxWidth") << "（真值 3）");
    CHECK(res(t, "count") == doctest::Approx(1.0));
    CHECK(res(t, "maxLength") == doctest::Approx(dTrueLen).epsilon(0.03));
    CHECK(res(t, "totalLength") == doctest::Approx(res(t, "maxLength")));
    CHECK(res(t, "maxWidth") == doctest::Approx(3.0).epsilon(0.34));   // ±1 px
    REQUIRE(t.scalar("划痕.rows").size() == 1);
    CHECK(t.scalar("划痕.rows")[0].toDouble() == doctest::Approx(170.5).epsilon(0.03));   // 中点 (170.5,170.5)
    CHECK(t.scalar("划痕.cols")[0].toDouble() == doctest::Approx(170.5).epsilon(0.03));
    // 叠加：ROI 框 + 1 条线
    CHECK(t.scalar("划痕.overlay").size() == 2);

    // 无划痕图：零条不是 NaN（缺陷类语义），判 OK
    ResultTable t0; runOn(pTool.get(), scratchImage(false), t0);
    CHECK(res(t0, "count") == doctest::Approx(0.0));
    CHECK(res(t0, "totalLength") == doctest::Approx(0.0));
    CHECK(std::isnan(res(t0, "maxLength")));
    CHECK(t0.scalar("划痕.ok")[0].toBool());

    // 糊了仍检出（划痕常在失焦图上；lines_gauss 用二阶导，对糊的线仍敏感）
    ResultTable tB; runOn(pTool.get(), img.GaussFilter(7), tB);
    INFO("高斯 7 模糊后：条数 " << res(tB, "count") << "，最长 " << res(tB, "maxLength"));
    CHECK(res(tB, "count") == doctest::Approx(1.0));
    CHECK(res(tB, "maxLength") == doctest::Approx(dTrueLen).epsilon(0.06));

    // 极性反了：一条都找不到，状态仍 Ok（是配置问题，不是设备故障）
    ps.set("lightDark", QStringLiteral("light"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tP; runOn(pTool.get(), img, tP);
    CHECK(res(tP, "count") == doctest::Approx(0.0));
}

TEST_CASE("划痕: 判定四条、量宽关着的 NaN 语义、出图、跨键校验、JSON 往返") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSl(registry); REQUIRE(pTool);
    QString strErr;
    const HImage img = scratchImage(true);
    ParamSet ps = baseParams();
    // countMax = 0：有一条就 NG
    ps.set("countMax", 0.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tN; runOn(pTool.get(), img, tN);
    const QVector<CheckItem> items = checkItemsFromList(tN.scalar("划痕.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == QStringLiteral("条数"));
    CHECK(items[1].strName == QStringLiteral("最长划痕"));
    CHECK(items[2].strName == QStringLiteral("总长度"));
    CHECK(items[3].strName == QStringLiteral("最宽划痕"));
    CHECK_FALSE(items[0].bOk);
    CHECK_FALSE(tN.scalar("划痕.ok")[0].toBool());
    // 长度上限 100：199 px 的划痕 NG；1000 则 OK
    ps.set("countMax", 1e9); ps.set("lengthMax", 100.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tL; runOn(pTool.get(), img, tL);
    CHECK_FALSE(tL.scalar("划痕.ok")[0].toBool());
    ps.set("lengthMax", 1000.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tL2; runOn(pTool.get(), img, tL2);
    CHECK(tL2.scalar("划痕.ok")[0].toBool());
    // 量宽关着：maxWidth 是 NaN；不挂上限判 OK，挂了上限判 NG（提示里写明了）
    ps.set("extractWidth", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tW; runOn(pTool.get(), img, tW);
    CHECK(std::isnan(res(tW, "maxWidth")));
    CHECK(tW.scalar("划痕.ok")[0].toBool());
    ps.set("widthMax", 5.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tW2; runOn(pTool.get(), img, tW2);
    CHECK_FALSE(tW2.scalar("划痕.ok")[0].toBool());
    ps.set("widthMax", 1e9); ps.set("extractWidth", true);
    // 出图：全 NaN、NG
    ps.set("roiRect1", QVariantMap{{"r1", 900.0}, {"c1", 900.0}, {"r2", 950.0}, {"c2", 950.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tO; runOn(pTool.get(), img, tO);
    CHECK(std::isnan(res(tO, "count")));
    CHECK_FALSE(tO.scalar("划痕.ok")[0].toBool());
    // 跨键：高阈值 < 低阈值拒；最短 > 最长拒
    ps.set("roiRect1", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 389.0}, {"c2", 389.0}});
    ps.set("highThresh", 1.0); ps.set("lowThresh", 5.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("高阈值")));
    ps.set("highThresh", 6.0); ps.set("lowThresh", 2.0); ps.set("minLength", 500.0); ps.set("maxLength", 100.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    ps.set("minLength", 30.0); ps.set("maxLength", 1e9);
    // 无输入图
    { ResultTable t3; RunContext rc; rc.pTable = &t3; ToolContext ctx(rc); ctx.strNode = "划痕"; CHECK(pTool->run(ctx) == ToolStatus::BadInput); }
    // JSON 往返
    ps.set("lineModel", QStringLiteral("gaussian"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("lineModel").toString() == QStringLiteral("gaussian"));
    CHECK(o.value("sigma").toDouble() == doctest::Approx(1.8));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ScratchLines"));
    REQUIRE(pOther); pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2：单帧上限（set_operator_timeout）
// ============================================================================
// 两件事分开钉：
//   ① 守卫本身：设了就生效（1 ms 必抛 #9400），**出作用域就清**——set_operator_timeout 是本线程持久状态，
//      不清的话同一工位线程上后面调同一算子的节点会莫名继承这个上限；
//   ② 节点：超时是业务 NG（Ok + 不合格 + 原因），不是 Failed；更不能是「0 条」——条数上限不限时那是**合格**读数
namespace {
// 20260929 ZJH 2000×2000 噪声大图：lines_gauss 在上面找出成片的伪脊线，远超 1 ms
HImage bigNoiseImage() {
    HImage img;
    img.GenImageConst("byte", 2000, 2000);
    img = img.ScaleImage(0.0, 128.0);
    HSystem::SetSystem(HTuple("seed_rand"), HTuple(static_cast<Hlong>(7)));   // 固定种子，可复现
    return img.AddNoiseWhite(60.0);
}
}   // namespace

TEST_CASE("划痕 讲义精读 P2: ScopedOperatorTimeout 设了就生效、出作用域就清（不漏给同线程后面的调用）") {
    const HImage img = bigNoiseImage();
    // 20260929 ZJH 同一组 lines_gauss 参数，前后调两次
    auto runLines = [&img] { return img.LinesGauss(1.5, 3.0, 8.0, "dark", "true", "bar-shaped", "true"); };
    int nCode = 0;  // 守卫内那次的错误码
    {
        const quartz::tools::ScopedOperatorTimeout guard("lines_gauss", 1);
        try { (void)runLines(); } catch (HException& e) { nCode = static_cast<int>(e.ErrorCode()); }
    }
    CHECK(nCode == quartz::tools::kErrOperatorTimeout);   // 设了就生效
    bool bThrew = false;  // 出作用域后再调有没有抛
    int nLater = 0;       // 抛了的话是几号
    try { (void)runLines(); } catch (HException& e) { bThrew = true; nLater = static_cast<int>(e.ErrorCode()); }
    INFO("出作用域后再调 lines_gauss：", std::string(bThrew ? "抛了 #" : "没抛 "), nLater);
    CHECK_FALSE(bThrew);                                  // 出作用域就清：不再超时
    // 20260929 ZJH 0 / 负数 = 自动 10 秒兜底，正数原样
    CHECK(quartz::tools::ScopedOperatorTimeout::effectiveMs(0) == 10000);
    CHECK(quartz::tools::ScopedOperatorTimeout::effectiveMs(-5) == 10000);
    CHECK(quartz::tools::ScopedOperatorTimeout::effectiveMs(250) == 250);
}

// 20260929 ZJH 讲义精读 P3：ToolHelpers 的两个错误小助手（30 个算子的 catch 都改用它，这里钉住行为）
TEST_CASE("ToolHelpers 讲义精读 P3: halconErrorText 在原文后补出错的算子名；授权错按码判") {
    // 20260929 ZJH 真触发一次 HALCON 错：负尺寸建图，出错的算子是 gen_image_const
    QString strText;   // 转出来的文本
    int nCode = 0;     // 原始错误码
    try {
        HImage img;
        img.GenImageConst("byte", -1, -1);
    } catch (HException& e) {
        strText = quartz::tools::halconErrorText(e);
        nCode = static_cast<int>(e.ErrorCode());
        CHECK_FALSE(quartz::tools::isHalconLicenseError(e));   // 参数错不是授权错
    }
    INFO("转出来：", strText.toStdString());
    REQUIRE(nCode != 0);
    CHECK(strText.contains(QString::number(nCode)));             // 原文里的错误码还在
    CHECK(strText.contains(QStringLiteral("gen_image_const")));  // 补上的算子名
    // 20260929 ZJH 授权族：#2006「这个算子不在授权里」、#2042 过期都算；#2000–2002（参数 / 初始化）不算
    CHECK(quartz::tools::isHalconLicenseError(HException("photometric_stereo", quartz::tools::kErrNoLicenseForOperator)));
    CHECK(quartz::tools::isHalconLicenseError(HException("depth_from_focus", 2042)));
    CHECK_FALSE(quartz::tools::isHalconLicenseError(HException("x", 2000)));
    CHECK_FALSE(quartz::tools::isHalconLicenseError(HException("x", 9400)));
    CHECK_FALSE(quartz::tools::isHalconLicenseError(HException("x", 2100)));   // 2100–2299 是对象下标之类的错
    CHECK(quartz::tools::isHalconLicenseError(HException("x", 2379)));          // 没装 CodeMeter Runtime
    // 20260929 ZJH P5：逐条对本机 SDK 的 HErrorDef.h——凡是 H_ERR_LIC_* 都必须判成授权错（P3 当初漏了 23xx 那一段）
    QFile fileHdr(QString::fromLocal8Bit(qgetenv("HALCONROOT")) + QStringLiteral("/include/HErrorDef.h"));
    REQUIRE_MESSAGE(fileHdr.open(QIODevice::ReadOnly), "读不到 HErrorDef.h");
    const QString strHdr = QString::fromLatin1(fileHdr.readAll());
    const QRegularExpression reLic(QStringLiteral("#define\\s+H_ERR_LIC_\\w+\\s+(\\d+)"));
    int nLic = 0;  // 核过几个授权码
    // 20260929 ZJH 逐个授权码核
    for (auto it = reLic.globalMatch(strHdr); it.hasNext();) {
        const int nLicCode = it.next().captured(1).toInt();
        ++nLic;
        INFO("H_ERR_LIC_* 码 ", nLicCode);
        CHECK(quartz::tools::isHalconLicenseError(HException("x", static_cast<Herror>(nLicCode))));
    }
    CHECK(nLic >= 40);   // 26.05 有 50 个
    // 20260929 ZJH P5：反方向也逐条核——授权族以外的 H_ERR_* 一个都不许判成授权错。上面那一轮只保证「不漏」，
    // 这一轮保证「不吞」：哪天有人把两段「简化」成一大段、或新版 SDK 往段里空着的号（2092–2099 / 2385–2399）放了别的错，
    // 这里就红。2003 / 2005 / 2006 在头文件里用的是不带 LIC_ 的老名字（NO_LICENSE / NO_MODULES / NO_LIC_OPER），
    // 含义就是授权错，按名字认出来跳过（26.05 实查：两段里除这三个外全是 LIC_*，段外紧邻的是 2002、2100、2222、2400）
    const QRegularExpression reAll(QStringLiteral("#define\\s+H_ERR_(\\w+)\\s+(\\d+)"));
    int nOther = 0;  // 核过几个非授权码
    // 20260929 ZJH 逐个非授权码核
    for (auto it = reAll.globalMatch(strHdr); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const QString strName = m.captured(1);  // 去掉 H_ERR_ 前缀的名字
        // 20260929 ZJH 授权族（新名 LIC_* 与三个老名）跳过：上面那一轮已经核过
        if (strName.startsWith(QStringLiteral("LIC_")) || strName == QStringLiteral("NO_LICENSE") ||
            strName == QStringLiteral("NO_MODULES") || strName == QStringLiteral("NO_LIC_OPER")) {
            continue;
        }
        ++nOther;
        const int nOtherCode = m.captured(2).toInt();  // 这个非授权码的数值
        INFO("非授权码 H_ERR_", strName.toStdString(), " = ", nOtherCode);
        CHECK_FALSE(quartz::tools::isHalconLicenseError(HException("x", static_cast<Herror>(nOtherCode))));
    }
    CHECK(nOther >= 1000);   // 26.05 有 1737 个
    // 20260929 ZJH 没有算子名时原样返回（不补一个空括号）
    const HException eNoProc("", "plain message", 1234);
    CHECK_FALSE(quartz::tools::halconErrorText(eNoProc).contains(QStringLiteral("算子")));
}

TEST_CASE("划痕 讲义精读 P2: 提线超时判 NG 并写明原因——不是 Failed，也不是「0 条」合格") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadSl(registry);
    REQUIRE(pTool);
    const HImage img = bigNoiseImage();
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 1999.0}, {"c2", 1999.0}});
    ps.set("lightDark", QStringLiteral("dark"));
    ps.set("countMax", 1e9);   // 条数不限：超时若被当成「0 条」就会判合格——这正是要防的
    ps.set("timeoutMs", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tab;
    runOn(pTool.get(), img, tab);   // 内部 REQUIRE 状态是 Ok（不是 Failed）
    CHECK(std::isnan(res(tab, "count")));
    const QVariantList lstOk = tab.scalar("划痕.ok");
    REQUIRE(lstOk.size() == 1);
    CHECK_FALSE(lstOk[0].toBool());
    const QVector<CheckItem> vecItems = checkItemsFromList(tab.scalar("划痕.items"));
    REQUIRE_FALSE(vecItems.isEmpty());
    CHECK(vecItems[0].strName == QStringLiteral("条数"));
    CHECK(vecItems[0].strNote.contains(QStringLiteral("超时")));

    // 20260929 ZJH 对照：0 = 自动（10 秒兜底）时正常扫完，条数是个真数、合格
    ps.set("timeoutMs", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tabOk;
    runOn(pTool.get(), img, tabOk);
    CHECK(std::isfinite(res(tabOk, "count")));
    const QVariantList lstOk2 = tabOk.scalar("划痕.ok");
    REQUIRE(lstOk2.size() == 1);
    CHECK(lstOk2[0].toBool());
}
