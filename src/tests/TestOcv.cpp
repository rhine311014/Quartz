// 20260930 ZJH P8b（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-d / P8-d′ / P8-e）：OCR 的字模比对（OCV）。
// 合成字 T / L / O（定量好控：缺一笔多大、糊一块多大都知道），走真插件：
// 没示教报配置错；计数器加一示教、原图与挪位图（整数、半像素）合格；竖笔缺一截、洞里糊一块不合格；少印一个字「字模字数」不合格；
// 落盘后新实例直接读文件、首次装参数（配方里计数器不为 0）不示教、别的实例重新示教后按修改时间重读；位深变了说清要重教
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "JudgeMath.h"
#include "Overlay.h"
#include "ParamSpec.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

std::unique_ptr<ITool> loadOcr(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Ocr"));
}

// 20260930 ZJH 跑一次：图放进结果表（图像源.image），节点名「识别」
struct Run {
    ResultTable table;
    RunContext rc;
    ToolContext ctx{rc};
    explicit Run(const HalconCpp::HImage& img) {
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        rc.pTable = &table;
        ctx.strNode = QStringLiteral("识别");
    }
    QVariantList list(const char* szField) const { return table.scalar(QStringLiteral("识别.") + QLatin1String(szField)); }
    QVariant v(const char* szField) const { const QVariantList l = list(szField); return l.isEmpty() ? QVariant() : l.first(); }
    // 按名字取一条检查项；没有返回 false
    bool item(const char* szName, CheckItem* pOut) const {
        for (const CheckItem& it : checkItemsFromList(list("items")))
            if (it.strName == QString::fromUtf8(szName)) { *pOut = it; return true; }
        return false;
    }
    std::vector<double> diffs() const {
        std::vector<double> v;
        for (const QVariant& x : list("ocvDiffs")) v.push_back(x.toDouble());
        return v;
    }
};

// 20260930 ZJH 合成字：320×120，底 220、字 30（暗字）；T / L / O 各宽 40、高 60，列间隔 30。
// 缺陷都不改外接框、也不把字断成两块（断开了分割出的字数就变，那是「字模字数」管的事）：
// T 的竖笔左半边缺一截（行 50..75、列 56..60，右边留 3 px 连着）、O 的洞里靠右内壁糊一块墨（连着字）；少印就是 L 整个不画。
// 画完 3×3 高斯平一下（真印刷的边都有两三个像素的过渡），给了平移再用双线性整幅挪（亚像素挪位）
struct Glyphs {
    bool bStemGap = false;   // T 的竖笔缺一截：5 × 26 px 的笔画没了
    bool bInkInO = false;    // O 的洞里糊一块：14 × 20 px 的墨
    bool bNoL = false;       // L 没印
    // 好件沾了小点、连着字：T 竖笔底下 2 × 3 px、L 竖笔顶上 2 × 3 px——外接框各长 3 px（按外接框中心对位会差 1~2 px，T 实测报出 44 px 假差异），
    // 重心几乎不动。点本身只有几个像素，该合格
    bool bSpecks = false;
    // T 的竖笔左边缘啃掉一条：2 px 宽、24 px 长（行 55..78、列 56..57），贴着边——容差图若膨胀一圈就整条落进边上的容差带，查不出
    bool bEdgeNotch = false;
};
HalconCpp::HImage glyphImage(const Glyphs& g = Glyphs(), double dShiftRow = 0.0, double dShiftCol = 0.0) {
    using namespace HalconCpp;
    HImage img;
    img.GenImageConst("byte", 320, 120);
    HRegion all;
    all.GenRectangle1(0.0, 0.0, 119.0, 319.0);
    img = all.PaintRegion(img, 220.0, "fill");
    auto ink = [&](double r1, double c1, double r2, double c2, double dGray) {
        HRegion r;
        r.GenRectangle1(r1, c1, r2, c2);
        img = r.PaintRegion(img, dGray, "fill");
    };
    ink(30, 40, 37, 79, 30);    // T 的横
    ink(38, 56, 89, 63, 30);    // T 的竖
    if (g.bStemGap) ink(50, 56, 75, 60, 220);
    if (!g.bNoL) {
        ink(30, 110, 89, 117, 30);   // L 的竖
        ink(82, 118, 89, 149, 30);   // L 的横
    }
    ink(30, 180, 89, 219, 30);   // O：先整块涂黑……
    ink(38, 188, 81, 211, 220);  // ……再挖洞（环宽 8）
    if (g.bInkInO) ink(50, 198, 69, 211, 30);
    if (g.bSpecks) {
        ink(90, 59, 92, 60, 30);     // T 竖笔底下
        ink(27, 110, 29, 111, 30);   // L 竖笔顶上
    }
    if (g.bEdgeNotch) ink(55, 56, 78, 57, 220);
    img = img.GaussFilter(3);
    if (dShiftRow != 0.0 || dShiftCol != 0.0) {
        HHomMat2D hom;
        hom = hom.HomMat2dTranslate(dShiftRow, dShiftCol);   // hom_mat2d 的 x 是行
        img = img.AffineTransImage(hom, "bilinear", "false").FullDomain();
    }
    return img;
}

// 20260930 ZJH 字模比对开着的一组参数。ROI 往里收 5 px：整幅挪位后图边空出的那一条不进分割。
// 字数下限 0、置信度下限 0——这里只验字模比对，OCR 自己把合成字认成什么、认得多有把握不管
ParamSet ocvParams(const QString& strFile, int nTeach) {
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 5.0}, {"c1", 5.0}, {"r2", 114.0}, {"c2", 314.0}});
    ps.set("font", QStringLiteral("Industrial_0-9A-Z_Rej.omc"));
    ps.set("polarity", QStringLiteral("dark"));
    ps.set("threshold", 128.0);
    ps.set("charCountMin", 0.0);
    ps.set("confidenceMin", 0.0);
    ps.set("ocvMode", true);
    ps.set("ocvFile", strFile);
    ps.set("ocvTeachRequest", nTeach);
    return ps;
}

}   // namespace

TEST_CASE("OCV 参数：缺省关着、键与档位、判定键改得了限、JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    auto find = [&](const char* szKey) -> const ParamSpec* {
        for (const ParamSpec& s : specs) if (s.strKey == QLatin1String(szKey)) return &s;
        return nullptr;
    };
    const ParamSpec* pMode = find("ocvMode");
    REQUIRE(pMode);
    CHECK(pMode->type == ParamType::Bool);
    CHECK(pMode->varDefault.toBool() == false);   // 老配方一个字不变：缺省不比字模
    const ParamSpec* pFile = find("ocvFile");
    REQUIRE(pFile);
    CHECK(pFile->type == ParamType::File);
    CHECK(pFile->strDependKey == QStringLiteral("ocvMode"));
    const ParamSpec* pTeach = find("ocvTeachRequest");
    REQUIRE(pTeach);
    CHECK(pTeach->tier == ParamTier::Expert);   // 示教链路的接口，不是日常要调的参数（同差分比对的计数器）
    const ParamSpec* pAbs = find("ocvAbsThreshold");
    REQUIRE(pAbs);
    CHECK(pAbs->varDefault.toDouble() == doctest::Approx(30.0));
    const ParamSpec* pVar = find("ocvVarThreshold");
    REQUIRE(pVar);
    CHECK(pVar->varDefault.toDouble() == doctest::Approx(1.0));
    const ParamSpec* pMax = find("ocvDiffMax");
    REQUIRE(pMax);
    CHECK(pMax->tier == ParamTier::Judge);
    // 改限找得到：检查项「字模差异」的来源字段 ocvDiff → 判定键 ocvDiffMax
    CHECK(quartz::ui::limitKeysFor(specs, QStringLiteral("ocvDiff")).strMaxKey == QStringLiteral("ocvDiffMax"));

    // JSON 往返：新键原样回来
    QTemporaryDir tmp;
    ParamSet ps = ocvParams(tmp.filePath(QStringLiteral("a.hobj")), 7);
    ps.set("ocvAbsThreshold", 45.0);
    ps.set("ocvVarThreshold", 1.5);
    ps.set("ocvDiffMax", 12.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("ocvMode")).toBool());
    CHECK(o.value(QStringLiteral("ocvTeachRequest")).toInt() == 7);
    CHECK(o.value(QStringLiteral("ocvAbsThreshold")).toDouble() == doctest::Approx(45.0));
    CHECK(o.value(QStringLiteral("ocvVarThreshold")).toDouble() == doctest::Approx(1.5));
    CHECK(o.value(QStringLiteral("ocvDiffMax")).toDouble() == doctest::Approx(12.0));
    std::unique_ptr<ITool> pTool2 = registry.create(QStringLiteral("Ocr"));
    REQUIRE(pTool2);
    pTool2->load(o);
    QJsonObject o2;
    pTool2->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("OCV 关着：字模字段留空、不出字模检查项") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QTemporaryDir tmp;
    ParamSet ps = ocvParams(tmp.filePath(QStringLiteral("off.hobj")), 0);
    ps.set("ocvMode", false);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    Run r(glyphImage());
    REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
    CHECK(r.v("charCount").toDouble() == doctest::Approx(3.0));   // OCR 照常：三个字都分割出来
    CHECK(std::isnan(r.v("ocvDiff").toDouble()));
    CHECK(r.list("ocvDiffs").isEmpty());
    CHECK(r.v("ocvTemplates").toInt() == 0);
    CheckItem it;
    CHECK_FALSE(r.item("字模差异", &it));
    CHECK_FALSE(r.item("字模字数", &it));
    CHECK_FALSE(QFileInfo::exists(tmp.filePath(QStringLiteral("off.hobj"))));   // 关着就不示教、不落盘
}

TEST_CASE("OCV 示教与比对：没示教报配置错，示教后原图与挪位合格，缺笔、糊墨、少字不合格") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QTemporaryDir tmp;
    // 中文目录名：配方目录现场多半带中文，字模文件的读写路径要经得起
    const QString strFile = tmp.filePath(QStringLiteral("字模/产品A.hobj"));
    QString strErr;
    REQUIRE(pTool->applyParams(ocvParams(strFile, 0), &strErr));

    // ① 开着但没示教：配置错，说清怎么示教；OCR 的输出照写（设置时先看得到分割对不对）
    {
        Run r(glyphImage());
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("示教")));
        CHECK(r.v("charCount").toDouble() == doctest::Approx(3.0));
        CHECK_FALSE(r.v("ok").toBool());
    }
    // ② 计数器加一 → 这一帧示教：三张字模、落了盘，同一帧接着比，逐字差异 0
    REQUIRE(pTool->applyParams(ocvParams(strFile, 1), &strErr));
    {
        Run r(glyphImage());
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvTemplates").toInt() == 3);
        CHECK(QFileInfo::exists(strFile));
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(d[0] == 0.0);
        CHECK(d[1] == 0.0);
        CHECK(d[2] == 0.0);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
        CHECK(r.v("ocvCount").toDouble() == doctest::Approx(3.0));
        CHECK(r.v("ok").toBool());
        CheckItem it;
        REQUIRE(r.item("字模差异", &it));
        CHECK(it.bOk);
        CHECK(it.strSource == QStringLiteral("识别.ocvDiff"));
        REQUIRE(r.item("字模字数", &it));
        CHECK(it.bOk);
        CHECK(it.dValue == doctest::Approx(3.0));
        CHECK(it.dMin == doctest::Approx(3.0));
        CHECK(it.dMax == doctest::Approx(3.0));
        CHECK(overlaysFromList(r.list("overlay")).size() == 4);   // ROI + 三个字框，没有差异轮廓
    }
    // ③ 以下各帧计数器都没变：不再示教（缺陷帧若被当成字模存进去，就再也查不出来了，⑨ 照它）
    // ④ 整数挪位（3 行、-5 列）与半像素挪位：好件照样合格（按重心对位，取整剩的半个像素在边上的容差里）
    for (const auto& shift : {std::pair<double, double>{3.0, -5.0}, std::pair<double, double>{0.5, 0.5}, std::pair<double, double>{-0.5, 0.3}}) {
        INFO("shift = " << shift.first << ", " << shift.second);
        Run r(glyphImage(Glyphs(), shift.first, shift.second));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(*std::max_element(d.begin(), d.end()) <= 20.0);   // 缺省上限 20 px
        CHECK(r.v("ok").toBool());
    }
    // ⑤ T 的竖笔缺一截（外接框不变）：T 的差异远超上限，另两个字不受牵连
    {
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(d[0] >= 60.0);
        CHECK(d[1] == 0.0);
        CHECK(d[2] == 0.0);
        CHECK(r.v("ocvDiff").toDouble() == doctest::Approx(d[0]));
        CHECK_FALSE(r.v("ok").toBool());
        CheckItem it;
        REQUIRE(r.item("字模差异", &it));
        CHECK_FALSE(it.bOk);
        REQUIRE(r.item("字模字数", &it));
        CHECK(it.bOk);   // 字数没错：一个根因只红一行
        CHECK(overlaysFromList(r.list("overlay")).size() > 4);   // ROI + 三个字框 + 差异轮廓
    }
    // ⑥ O 的洞里糊一块墨（连着字、外接框不变）
    {
        Glyphs g;
        g.bInkInO = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(d[0] == 0.0);
        CHECK(d[1] == 0.0);
        CHECK(d[2] >= 60.0);
        CHECK_FALSE(r.v("ok").toBool());
    }
    // ⑦ 上限放宽到盖过缺陷就合格：判的是「逐字差异的最大值 ≤ 上限」
    {
        ParamSet ps = ocvParams(strFile, 1);
        ps.set("ocvDiffMax", 1e6);
        REQUIRE(pTool->applyParams(ps, &strErr));
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
        REQUIRE(pTool->applyParams(ocvParams(strFile, 1), &strErr));   // 改回缺省上限（计数器仍是 1：不示教）
    }
    // ⑧ L 没印：字数 2 对字模 3，「字模字数」不合格；字数对不上就不逐字比（按顺序对应，不猜哪个字缺了），也就没有「字模差异」那一行——一个根因一行红
    {
        Glyphs g;
        g.bNoL = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvCount").toDouble() == doctest::Approx(2.0));
        CHECK(r.diffs().empty());
        CHECK(std::isnan(r.v("ocvDiff").toDouble()));
        CheckItem it;
        REQUIRE(r.item("字模字数", &it));
        CHECK_FALSE(it.bOk);
        CHECK(it.dValue == doctest::Approx(2.0));
        CHECK(it.dMax == doctest::Approx(3.0));
        CHECK_FALSE(r.item("字模差异", &it));
        CHECK_FALSE(r.v("ok").toBool());
    }
    // ⑨ 字模仍是示教那一帧的：再跑原图照样全 0（上面几帧一张也没被存进去）
    {
        Run r(glyphImage());
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
        CHECK(r.v("ok").toBool());
    }
    // ⑩ 好件沾了小点、外接框变了：重心几乎不动，对位照样准，差异只剩点本身那几个像素
    {
        Glyphs g;
        g.bSpecks = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(d[0] <= 20.0);
        CHECK(d[1] <= 20.0);
        CHECK(d[2] == 0.0);
        CHECK(r.v("ok").toBool());
    }
    // ⑩′ 贴着边啃掉一条 2 px 宽的细缺口：容差图不膨胀（裁定 P8-d′）才查得出——边上的容差只罩边那一两个像素，缺口里面那列逃不掉
    {
        Glyphs g;
        g.bEdgeNotch = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        const std::vector<double> d = r.diffs();
        REQUIRE(d.size() == 3);
        CHECK(d[0] >= 25.0);
        CHECK(d[1] == 0.0);
        CHECK(d[2] == 0.0);
        CHECK_FALSE(r.v("ok").toBool());
    }
    // ⑪ 改阈值即时生效、不必重教：灰度容差抬到 250 盖过缺笔的灰度差（190），缺笔图就不再报；改回来又报
    {
        ParamSet ps = ocvParams(strFile, 1);
        ps.set("ocvAbsThreshold", 250.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
        REQUIRE(pTool->applyParams(ocvParams(strFile, 1), &strErr));
        Run r2(glyphImage(g));
        REQUIRE(pTool->run(r2.ctx) == ToolStatus::Ok);
        CHECK(r2.v("ocvDiff").toDouble() >= 60.0);
    }
    // ⑫ 点了示教、这一帧识别区域却在图外：说清没教成；示教只认那一帧，下一帧（区域放回来）不补教
    {
        ParamSet ps = ocvParams(strFile, 2);
        ps.set("roi", QVariantMap{{"r1", 500.0}, {"c1", 500.0}, {"r2", 600.0}, {"c2", 600.0}});
        REQUIRE(pTool->applyParams(ps, &strErr));
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("图外")));
        REQUIRE(pTool->applyParams(ocvParams(strFile, 2), &strErr));   // 区域放回来，计数器不变
        Run r2(glyphImage(g));
        REQUIRE(pTool->run(r2.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r2.v("ok").toBool());   // 仍按原图的字模判：缺笔图没被教进去
    }
}

TEST_CASE("OCV 落盘与重载：新实例读文件、首次装参数不示教、别的实例重教后按修改时间重读、一个字都没有时不覆盖") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pA = loadOcr(registry);
    REQUIRE(pA);
    std::unique_ptr<ITool> pB = registry.create(QStringLiteral("Ocr"));
    REQUIRE(pB);
    QTemporaryDir tmp;
    const QString strFile = tmp.filePath(QStringLiteral("tpl.hobj"));
    QString strErr;
    // A 示教原图
    REQUIRE(pA->applyParams(ocvParams(strFile, 0), &strErr));
    REQUIRE(pA->applyParams(ocvParams(strFile, 1), &strErr));
    {
        Run r(glyphImage());
        REQUIRE(pA->run(r.ctx) == ToolStatus::Ok);
        REQUIRE(QFileInfo::exists(strFile));
    }
    // B 是「打开配方」：计数器存的是 5，第一次装参数不算点了示教——拿缺笔图跑，必须按文件里的字模判 NG（若示教了就会全 0 合格）
    REQUIRE(pB->applyParams(ocvParams(strFile, 5), &strErr));
    {
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pB->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvTemplates").toInt() == 3);
        CHECK(r.diffs().size() == 3);
        CHECK_FALSE(r.v("ok").toBool());
    }
    // A 改成示教缺笔图（计数器 1 → 2），文件被覆盖；把修改时间往后拨 2 s，免得落在同一个时间刻度里
    REQUIRE(pA->applyParams(ocvParams(strFile, 2), &strErr));
    {
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pA->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
    }
    {
        QFile f(strFile);
        REQUIRE(f.open(QIODevice::ReadWrite));
        CHECK(f.setFileTime(QFileInfo(strFile).lastModified().addSecs(2), QFileDevice::FileModificationTime));
    }
    // B 没点示教，但文件变了：下一帧重读，缺笔图如今合格、原图反而 NG
    {
        Glyphs g;
        g.bStemGap = true;
        Run r(glyphImage(g));
        REQUIRE(pB->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
        CHECK(r.v("ok").toBool());
    }
    {
        Run r(glyphImage());
        REQUIRE(pB->run(r.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r.v("ok").toBool());
    }
    // 空白图上点示教：一个字都分割不出来 → 配置错说清，文件不动（B 仍按缺笔字模判）
    const QDateTime tBefore = QFileInfo(strFile).lastModified();
    REQUIRE(pA->applyParams(ocvParams(strFile, 3), &strErr));
    {
        HalconCpp::HImage blank;
        blank.GenImageConst("byte", 320, 120);
        HalconCpp::HRegion all;
        all.GenRectangle1(0.0, 0.0, 119.0, 319.0);
        blank = all.PaintRegion(blank, 220.0, "fill");
        Run r(blank);
        CHECK(pA->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("一个字也没分割出来")));
    }
    CHECK(QFileInfo(strFile).lastModified() == tBefore);
    // 示教失败不留到下一帧：A 接着跑原图，计数器没变——不补教，仍按缺笔字模判 NG
    {
        Run r(glyphImage());
        REQUIRE(pA->run(r.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r.v("ok").toBool());
    }
    // 两次装参数之间没跑：先点示教（3 → 4）、再改个上限（计数器仍 4）——那一下不能被后一次冲掉，下一帧照样示教原图
    REQUIRE(pA->applyParams(ocvParams(strFile, 4), &strErr));
    {
        ParamSet ps = ocvParams(strFile, 4);
        ps.set("ocvDiffMax", 25.0);
        REQUIRE(pA->applyParams(ps, &strErr));
        Run r(glyphImage());
        REQUIRE(pA->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvDiff").toDouble() == 0.0);
        CHECK(r.v("ok").toBool());
    }
    // 提交不了（目标名被一个同名目录占着）：说清，不留临时文件，原文件不动
    {
        const QString strBusy = tmp.filePath(QStringLiteral("busy.hobj"));
        REQUIRE(QDir().mkpath(strBusy));
        REQUIRE(pA->applyParams(ocvParams(strBusy, 5), &strErr));
        Run r(glyphImage());
        CHECK(pA->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("提交不了")));
        CHECK_FALSE(QFileInfo::exists(tmp.filePath(QStringLiteral("busy.tmp.hobj"))));
        CHECK(QFileInfo(strBusy).isDir());
    }
    // 文件删了：B 说清文件不存在（不拿内存里的旧字模装作能比）
    REQUIRE(QFile::remove(strFile));
    {
        Run r(glyphImage());
        CHECK(pB->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("不存在")));
    }
}

TEST_CASE("OCV 位深：8 位图示教的字模碰上 16 位帧，配置错说清要重教") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadOcr(registry);
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(ocvParams(QString(), 0), &strErr));   // 不落盘：只在内存里
    REQUIRE(pTool->applyParams(ocvParams(QString(), 1), &strErr));
    {
        Run r(glyphImage());
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ocvTemplates").toInt() == 3);
    }
    const HalconCpp::HImage img16 = glyphImage().ConvertImageType("uint2").ScaleImage(16.0, 0.0);
    Run r(img16);
    CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
    CHECK(r.ctx.strError.contains(QStringLiteral("位深")));
}
