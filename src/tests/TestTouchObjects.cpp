// 20261021 ZJH Q16b 取样：斑点与三个匹配的算法用例 + 合同用例（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §1.2 / §1.3 / §1.7）。
// 合成图：底色上画抗锯齿的圆盘 / 十字（4 × 4 子采样求覆盖率），固定种子加噪；合同用例装真插件，把建议写进工具跑一次
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20261021 ZJH rect1 跟随基准的换算对照工具运行时（placeRect1Roi）
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolHelpers.h"     // 20261021 ZJH placeRect1Roi：工具把参考系的轴对齐框摆成旋转框的那一份
#include "ToolRegistry.h"
#include "TouchSample.h"     // 被测
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QVariantMap>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::vision::touch;

namespace {

// 20261021 ZJH 一个圆盘（行、列、半径）
struct Disc {
    double dRow, dCol, dRadius;
};

// 20261021 ZJH 按「点在不在件里」的判别函数画图：4 × 4 子采样求覆盖率，件灰度 dFg、底 dBg，固定种子高斯噪声
HalconCpp::HImage paint(int nW, int nH, double dBg, double dFg, const std::function<bool(double, double)>& fnInside, double dNoise = 1.5, unsigned nSeed = 7) {
    constexpr int nSub = 4;   // 20261021 ZJH 每像元 4 × 4 子采样
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            int nIn = 0;   // 20261021 ZJH 落在件里的子采样点数
            for (int i = 0; i < nSub; ++i) {
                for (int j = 0; j < nSub; ++j) nIn += fnInside(r + (i + 0.5) / nSub - 0.5, c + (j + 0.5) / nSub - 0.5) ? 1 : 0;
            }
            double dV = dBg + (dFg - dBg) * nIn / (nSub * nSub);
            if (dNoise > 0.0) dV += nd(rng);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] = static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261021 ZJH 几个圆盘
HalconCpp::HImage discs(int nW, int nH, double dBg, double dFg, const std::vector<Disc>& vec, double dNoise = 1.5) {
    return paint(nW, nH, dBg, dFg, [&vec](double r, double c) {
        for (const Disc& d : vec) {
            if ((r - d.dRow) * (r - d.dRow) + (c - d.dCol) * (c - d.dCol) <= d.dRadius * d.dRadius) return true;
        }
        return false;
    }, dNoise);
}

// 20261021 ZJH 十字件：中心 (dRow, dCol)，两臂长 2 × dArm、宽 2 × dHalfW
HalconCpp::HImage cross(int nW, int nH, double dBg, double dFg, double dRow, double dCol, double dArm, double dHalfW) {
    return paint(nW, nH, dBg, dFg, [=](double r, double c) {
        const bool bH = std::abs(r - dRow) <= dHalfW && std::abs(c - dCol) <= dArm;   // 20261021 ZJH 横臂
        const bool bV = std::abs(c - dCol) <= dHalfW && std::abs(r - dRow) <= dArm;   // 20261021 ZJH 竖臂
        return bH || bV;
    });
}

// 20261021 ZJH 取样选项：窗口半宽 80（窗 160–320）、拾取半径 6，工具当前参数 mapCur
TouchOptions opts(const QVariantMap& mapCur) {
    TouchOptions o;
    o.dPickRadiusPx = 6.0;
    o.dSearchHalfPx = 80.0;
    o.mapCur = mapCur;
    return o;
}

double rv(const QVariantMap& m, const char* szKey) { return m.value(QString::fromLatin1(szKey)).toDouble(); }   // 20261021 ZJH 取数
QString sv(const QVariantMap& m, const char* szKey) { return m.value(QString::fromLatin1(szKey)).toString(); }  // 20261021 ZJH 取串

// 20261021 ZJH 装插件并建一个工具（同 TestTouchContract）
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}

// 20261021 ZJH 建议里的键都在工具的 paramSpecs 里
bool keysKnown(const ITool& tool, const TouchProposal& p, QString* pMissing) {
    QStringList lstKeys = p.params.keys();
    if (!p.strRoiKey.isEmpty()) lstKeys << p.strRoiKey;
    for (const QString& k : lstKeys) {
        bool bFound = false;
        for (const ParamSpec& s : tool.paramSpecs()) bFound = bFound || s.strKey == k;
        if (!bFound) {
            *pMissing = k;
            return false;
        }
    }
    return true;
}

// 20261021 ZJH 把建议写进工具（叠在 base 上）、在图上跑一次，结果表交回
bool applyAndRun(ITool& tool, const TouchProposal& p, ParamSet base, const HalconCpp::HImage& img, ResultTable* pTable, QString* pErr) {
    if (!p.strRoiKey.isEmpty()) base.set(p.strRoiKey, p.roi);
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) base.set(it.key(), it.value());
    if (!tool.applyParams(base, pErr)) return false;
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = pTable;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("T");
    return tool.run(ctx) == ToolStatus::Ok;
}

// 20261021 ZJH 结果表里一个标量（缺键 NaN）
double num(const ResultTable& t, const char* szKey) {
    const QVariantList lst = t.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? std::nan("") : lst.first().toDouble();
}

// 20261021 ZJH 一个 rect1 的四个值
struct R1 {
    double dR1, dC1, dR2, dC2;
};
R1 r1Of(const QVariantMap& m) { return R1{rv(m, "r1"), rv(m, "c1"), rv(m, "r2"), rv(m, "c2")}; }

}   // namespace

TEST_CASE("Q16b-P1 blob touch: fixed mode light and dark parts give gray range by Otsu, area 0.5-1.5x, no ROI written") {
    // 20261021 ZJH ① 暗底亮件：三个半径 15 的圆盘（面积约 707），光标停在第一个上
    const HalconCpp::HImage img = discs(400, 300, 40.0, 200.0, {{100.0, 100.0, 15.0}, {100.0, 200.0, 15.0}, {200.0, 150.0, 15.0}});
    TouchProposal p = touchPropose(img, TouchTool::Blob, 100.0, 100.0, opts({{QStringLiteral("segMode"), QStringLiteral("fixed")}}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.eTool == TouchTool::Blob);
    CHECK(p.strRoiKey.isEmpty());                       // 20261021 ZJH 取舍 B-d：区域不动
    CHECK(p.roi.isEmpty());
    CHECK(p.nPolarity == 1);                            // 20261021 ZJH 亮件
    CHECK(rv(p.params, "grayMin") > 41.0);              // 20261021 ZJH 大津阈值落在两类之间
    CHECK(rv(p.params, "grayMin") < 200.0);
    CHECK(rv(p.params, "grayMax") == doctest::Approx(255.0));
    CHECK(rv(p.params, "areaMin") > 300.0);             // 20261021 ZJH 0.5 × 约 707
    CHECK(rv(p.params, "areaMin") < 400.0);
    CHECK(rv(p.params, "areaMax") > 950.0);             // 20261021 ZJH 1.5 × 约 707
    CHECK(rv(p.params, "areaMax") < 1150.0);
    CHECK_FALSE(p.params.contains(QStringLiteral("polarity")));   // 20261021 ZJH fixed 档不写极性
    REQUIRE(p.vecPreview.size() == 1);                  // 20261021 ZJH 预览：件的轮廓
    CHECK(p.vecPreview.first().pts.size() > 20);
    CHECK(p.strSummary.contains(QStringLiteral("亮斑")));
    // 20261021 ZJH ② 亮底暗件：灰度区间 [0, t]
    const HalconCpp::HImage dark = discs(400, 300, 200.0, 50.0, {{150.0, 200.0, 20.0}});
    p = touchPropose(dark, TouchTool::Blob, 150.0, 200.0, opts({}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.nPolarity == -1);
    CHECK(rv(p.params, "grayMin") == doctest::Approx(0.0));
    CHECK(rv(p.params, "grayMax") > 50.0);
    CHECK(rv(p.params, "grayMax") < 200.0);
}

TEST_CASE("Q16b-P1 blob touch: cursor beside a part picks it within pick radius; background, flat and 16-bit images refuse") {
    const HalconCpp::HImage img = discs(400, 300, 40.0, 200.0, {{100.0, 100.0, 15.0}});
    // 20261021 ZJH 光标在圆盘外 3 px（背景上）：拾取半径 6 内有件，改取它
    TouchProposal p = touchPropose(img, TouchTool::Blob, 100.0, 118.0, opts({}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.nPolarity == 1);
    CHECK(rv(p.params, "areaMin") > 300.0);
    CHECK(rv(p.params, "areaMin") < 400.0);   // 20261021 ZJH Q16b 变异 O06：取的是圆盘（约 707 的一半），不是光标所在的背景
    // 20261021 ZJH 光标在远处背景上：背景连通域挨着窗边、半径内没有件
    p = touchPropose(img, TouchTool::Blob, 250.0, 330.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("件")));
    // 20261021 ZJH 平图：分不出两类
    const HalconCpp::HImage flat = discs(200, 200, 120.0, 120.0, {}, 1.0);
    p = touchPropose(flat, TouchTool::Blob, 100.0, 100.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("太平")));
    // 20261021 ZJH 16 位图：灰度区间对不上，拒绝
    p = touchPropose(img.ConvertImageType("uint2"), TouchTool::Blob, 100.0, 100.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("8 位")));
    // 20261021 ZJH Q16b 评审 A-1：件比取样窗（半宽 160）大——窗口放大四倍再取一次，取得到（半径 250 的大盘）
    const HalconCpp::HImage big = discs(1200, 1000, 40.0, 200.0, {{500.0, 600.0, 250.0}}, 1.0);
    p = touchPropose(big, TouchTool::Blob, 500.0, 600.0, opts({}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(rv(p.params, "areaMin") > 90000.0);   // 20261021 ZJH 0.5 × π × 250²
    // 20261021 ZJH 件贴着图边：放大也没用，说贴图边
    const HalconCpp::HImage edge = discs(400, 300, 40.0, 200.0, {{150.0, 5.0, 30.0}}, 1.0);
    p = touchPropose(edge, TouchTool::Blob, 150.0, 10.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("图边")));
    // 20261021 ZJH Q16b 评审 A-5：整窗饱和（全 255）：说太平，不漏 HALCON 原话
    const HalconCpp::HImage sat = discs(200, 200, 255.0, 255.0, {}, 0.0);
    p = touchPropose(sat, TouchTool::Blob, 100.0, 100.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("太平")));
}

TEST_CASE("Q16b-P1 blob touch: adaptive modes write polarity, dyn also odd mask about twice the part and offset 0.4x contrast") {
    const HalconCpp::HImage img = discs(400, 300, 40.0, 200.0, {{150.0, 200.0, 15.0}});
    TouchProposal p = touchPropose(img, TouchTool::Blob, 150.0, 200.0, opts({{QStringLiteral("segMode"), QStringLiteral("dyn")}}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(sv(p.params, "polarity") == QStringLiteral("light"));
    CHECK_FALSE(p.params.contains(QStringLiteral("grayMin")));   // 20261021 ZJH 自适应档不写灰度区间
    const int nMask = p.params.value(QStringLiteral("maskSize")).toInt();
    CHECK(nMask % 2 == 1);                              // 20261021 ZJH 奇数
    CHECK(nMask >= 61);                                 // 20261021 ZJH 约 2 × 31 + 1
    CHECK(nMask <= 67);
    CHECK(rv(p.params, "dynOffset") > 50.0);            // 20261021 ZJH 0.4 × 约 160
    CHECK(rv(p.params, "dynOffset") < 70.0);
    // 20261021 ZJH auto 档：只写极性与面积
    p = touchPropose(img, TouchTool::Blob, 150.0, 200.0, opts({{QStringLiteral("segMode"), QStringLiteral("auto")}}));
    REQUIRE(p.bOk);
    CHECK(sv(p.params, "polarity") == QStringLiteral("light"));
    CHECK_FALSE(p.params.contains(QStringLiteral("maskSize")));
    CHECK_FALSE(p.params.contains(QStringLiteral("dynOffset")));
    CHECK(p.params.contains(QStringLiteral("areaMin")));
    // 20261021 ZJH var 档：极性 + 掩码 + 最小灰度差（Q16b 评审 B-5：MERLIC Detect Stain 的对比度），不写偏移
    p = touchPropose(img, TouchTool::Blob, 150.0, 200.0, opts({{QStringLiteral("segMode"), QStringLiteral("var")}}));
    REQUIRE(p.bOk);
    CHECK(p.params.contains(QStringLiteral("maskSize")));
    CHECK_FALSE(p.params.contains(QStringLiteral("dynOffset")));
    CHECK(rv(p.params, "varAbsThreshold") > 50.0);
    CHECK(rv(p.params, "varAbsThreshold") < 70.0);
    // 20261021 ZJH block 档：格子灰度差（同口径），不写掩码
    p = touchPropose(img, TouchTool::Blob, 150.0, 200.0, opts({{QStringLiteral("segMode"), QStringLiteral("block")}}));
    REQUIRE(p.bOk);
    CHECK(rv(p.params, "blockOffset") > 50.0);
    CHECK_FALSE(p.params.contains(QStringLiteral("maskSize")));
    // 20261021 ZJH regionGrow：容差不是对比度口径，只写极性与面积
    p = touchPropose(img, TouchTool::Blob, 150.0, 200.0, opts({{QStringLiteral("segMode"), QStringLiteral("regionGrow")}}));
    REQUIRE(p.bOk);
    CHECK(p.params.size() == 3);
}

TEST_CASE("Q16b-P1 blob widen: Ctrl click unions gray and area ranges, keeps unlimited area max, refuses opposite polarity") {
    // 20261021 ZJH 新件：小圆盘（半径 8、面积约 201）、件灰度 150
    const HalconCpp::HImage img = discs(300, 300, 40.0, 150.0, {{150.0, 150.0, 8.0}});
    const TouchProposal p = touchPropose(img, TouchTool::Blob, 150.0, 150.0, opts({}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    // 20261021 ZJH 当前：亮件口径 [180, 255]、面积 [300, 1100]
    QVariantMap cur{{QStringLiteral("segMode"), QStringLiteral("fixed")}, {QStringLiteral("grayMin"), 180.0}, {QStringLiteral("grayMax"), 255.0},
                    {QStringLiteral("areaMin"), 300.0}, {QStringLiteral("areaMax"), 1100.0}};
    TouchProposal w = touchWiden(p, cur);
    REQUIRE_MESSAGE(w.bOk, w.strWhy.toStdString());
    CHECK(rv(w.params, "grayMin") == doctest::Approx(rv(p.params, "grayMin")));   // 20261021 ZJH 新下限更低：取新的
    CHECK(rv(w.params, "grayMin") < 180.0);
    CHECK(rv(w.params, "grayMax") == doctest::Approx(255.0));
    CHECK(rv(w.params, "areaMin") == doctest::Approx(rv(p.params, "areaMin")));   // 20261021 ZJH 约 100 < 300
    CHECK(rv(w.params, "areaMax") == doctest::Approx(1100.0));                    // 20261021 ZJH 约 302 < 1100：保持
    CHECK(w.strSummary.contains(QStringLiteral("放宽")));
    // 20261021 ZJH 当前面积上限是缺省 1e9（不限）：并集仍不限
    cur.insert(QStringLiteral("areaMax"), 1e9);
    w = touchWiden(p, cur);
    REQUIRE(w.bOk);
    CHECK(rv(w.params, "areaMax") == doctest::Approx(1e9));
    // 20261021 ZJH 当前是暗件口径 [0, 100]，新件是亮件：取舍 B-i 拒绝（并起来就是整幅灰度）
    cur.insert(QStringLiteral("grayMin"), 0.0);
    cur.insert(QStringLiteral("grayMax"), 100.0);
    w = touchWiden(p, cur);
    CHECK_FALSE(w.bOk);
    CHECK(w.strWhy.contains(QStringLiteral("相反")));
    // 20261021 ZJH 自适应档：当前极性 dark、新件 light → 拒绝；同极性 → 掩码取大、偏移取小
    const TouchProposal pd = touchPropose(img, TouchTool::Blob, 150.0, 150.0, opts({{QStringLiteral("segMode"), QStringLiteral("dyn")}}));
    REQUIRE(pd.bOk);
    QVariantMap curDyn{{QStringLiteral("segMode"), QStringLiteral("dyn")}, {QStringLiteral("polarity"), QStringLiteral("dark")},
                       {QStringLiteral("maskSize"), 101}, {QStringLiteral("dynOffset"), 10.0}, {QStringLiteral("areaMin"), 20.0}, {QStringLiteral("areaMax"), 1e9}};
    CHECK_FALSE(touchWiden(pd, curDyn).bOk);
    curDyn.insert(QStringLiteral("polarity"), QStringLiteral("light"));
    w = touchWiden(pd, curDyn);
    REQUIRE(w.bOk);
    CHECK(w.params.value(QStringLiteral("maskSize")).toInt() == 101);   // 20261021 ZJH 当前更大：保持
    CHECK(rv(w.params, "dynOffset") == doctest::Approx(10.0));          // 20261021 ZJH 当前更小：保持
    // 20261021 ZJH 不是斑点的建议：原样交回
    TouchProposal other;
    other.bOk = true;
    other.eTool = TouchTool::Caliper;
    CHECK(touchWiden(other, cur).eTool == TouchTool::Caliper);
}

TEST_CASE("Q16b-P1 match touch: model box is the part bbox plus margin; weak contrast or texture marks the proposal poor") {
    // 20261021 ZJH 十字件：中心 (150, 200)、臂长 2 × 40、臂宽 2 × 8
    const HalconCpp::HImage img = cross(400, 300, 40.0, 200.0, 150.0, 200.0, 40.0, 8.0);
    for (TouchTool eTool : {TouchTool::ShapeMatch, TouchTool::DeformMatch, TouchTool::NccMatch}) {
        const TouchProposal p = touchPropose(img, eTool, 150.0, 200.0, opts({}));
        REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
        CHECK(p.eTool == eTool);
        CHECK(p.strRoiKey == QStringLiteral("modelRoi"));
        const R1 r = r1Of(p.roi);
        CHECK(r.dR1 < 110.0);                           // 20261021 ZJH 件外接 [110, 190] × [160, 240]，外扩约 8
        CHECK(r.dR1 > 95.0);
        CHECK(r.dC1 < 160.0);
        CHECK(r.dR2 > 190.0);
        CHECK(r.dC2 > 240.0);
        CHECK(r.dC2 < 255.0);
        CHECK_FALSE(p.bPoor);                           // 20261021 ZJH 高对比十字：边与纹理都够
        CHECK(p.params.isEmpty());
        CHECK(p.vecPreview.size() == 2);                // 20261021 ZJH 件轮廓 + 模型框
    }
    // 20261021 ZJH 低对比（件 52、底 40）：分得开，但边不够强、纹理太弱
    const HalconCpp::HImage weak = cross(400, 300, 40.0, 52.0, 150.0, 200.0, 40.0, 8.0);
    const TouchProposal ps = touchPropose(weak, TouchTool::ShapeMatch, 150.0, 200.0, opts({}));
    REQUIRE_MESSAGE(ps.bOk, ps.strWhy.toStdString());
    CHECK(ps.bPoor);
    CHECK(ps.strSummary.contains(QStringLiteral("边太少")));
    const TouchProposal pn = touchPropose(weak, TouchTool::NccMatch, 150.0, 200.0, opts({}));
    REQUIRE(pn.bOk);
    CHECK(pn.bPoor);
    CHECK(pn.strSummary.contains(QStringLiteral("纹理")));
    // 20261021 ZJH 太小的件：模型框不到 16 px
    const HalconCpp::HImage tiny = discs(300, 300, 40.0, 200.0, {{150.0, 150.0, 2.5}});
    const TouchProposal pt = touchPropose(tiny, TouchTool::ShapeMatch, 150.0, 150.0, opts({}));
    CHECK_FALSE(pt.bOk);
    CHECK(pt.strWhy.contains(QStringLiteral("太小")));
}

TEST_CASE("Q16b-P1 traits, type mapping, validate and carry for the new categories") {
    // 20261021 ZJH 类型 id ↔ 类别
    CHECK(touchToolOf(QStringLiteral("Blob")) == TouchTool::Blob);
    CHECK(touchToolOf(QStringLiteral("ShapeMatch")) == TouchTool::ShapeMatch);
    CHECK(touchToolOf(QStringLiteral("NccMatch")) == TouchTool::NccMatch);
    CHECK(touchToolOf(QStringLiteral("DeformableMatch")) == TouchTool::DeformMatch);
    CHECK(touchToolOf(QStringLiteral("BarCode")) == TouchTool::BarCode);
    CHECK(touchToolOf(QStringLiteral("DataCode")) == TouchTool::DataCode);
    CHECK(touchToolOf(QStringLiteral("Ocr")) == TouchTool::Ocr);
    CHECK(touchToolOf(QStringLiteral("BvRoughLocate")) == TouchTool::None);   // 20261021 ZJH 设计 §0：不做
    for (TouchTool e : {TouchTool::Blob, TouchTool::ShapeMatch, TouchTool::NccMatch, TouchTool::DeformMatch, TouchTool::BarCode, TouchTool::DataCode, TouchTool::Ocr}) {
        CHECK(touchToolOf(touchToolType(e)) == e);   // 20261021 ZJH 一一对应
    }
    // 20261021 ZJH 特性表（设计 §1.1）
    CHECK(touchTraits(TouchTool::Caliper).bTunable);
    CHECK_FALSE(touchTraits(TouchTool::Blob).bTunable);
    CHECK_FALSE(touchTraits(TouchTool::Ocr).bTunable);
    CHECK(touchTraits(TouchTool::Blob).bCtrlWidens);
    CHECK_FALSE(touchTraits(TouchTool::BarCode).bCtrlWidens);
    CHECK(touchTraits(TouchTool::NccMatch).bModelBox);
    CHECK_FALSE(touchTraits(TouchTool::Blob).bModelBox);
    CHECK_FALSE(touchTraits(TouchTool::Blob).bWritesRoi);
    CHECK(touchTraits(TouchTool::DataCode).bWritesRoi);
    CHECK(touchTraits(TouchTool::Line).bWritesRoi);
    CHECK_FALSE(touchTraits(TouchTool::None).bWritesRoi);
    // 20261021 ZJH ROI 键
    CHECK(touchRoiKey(TouchTool::Blob).isEmpty());
    CHECK(touchRoiKey(TouchTool::DeformMatch) == QStringLiteral("modelRoi"));
    CHECK(touchRoiKey(TouchTool::Ocr) == QStringLiteral("roi"));
    // 20261021 ZJH 一键调优：新几类不支持（取舍 B-c）
    const HalconCpp::HImage img = discs(200, 200, 40.0, 200.0, {{100.0, 100.0, 15.0}});
    const TouchProposal t = touchTune(img, TouchTool::Blob, QVariantMap(), QVariantMap());
    CHECK_FALSE(t.bOk);
    CHECK(t.strWhy.contains(QStringLiteral("一键调优")));
    // 20261021 ZJH 预检：斑点区间倒挂 / 掩码偶数；匹配 / 读码框没面积；OCR 宽高倒挂
    QString strWhy;
    CHECK(touchValidate(TouchTool::Blob, QVariantMap(), {{QStringLiteral("grayMin"), 10.0}, {QStringLiteral("grayMax"), 200.0}}, QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Blob, QVariantMap(), {{QStringLiteral("grayMin"), 210.0}, {QStringLiteral("grayMax"), 200.0}}, QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Blob, QVariantMap(), {{QStringLiteral("areaMin"), 500.0}, {QStringLiteral("areaMax"), 100.0}}, QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Blob, QVariantMap(), {{QStringLiteral("maskSize"), 64}}, QVariantMap(), &strWhy));
    const QVariantMap good{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 10.0}, {QStringLiteral("r2"), 50.0}, {QStringLiteral("c2"), 60.0}};
    const QVariantMap flat{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 10.0}, {QStringLiteral("r2"), 10.0}, {QStringLiteral("c2"), 60.0}};
    CHECK(touchValidate(TouchTool::ShapeMatch, good, QVariantMap(), QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::ShapeMatch, flat, QVariantMap(), QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::BarCode, flat, QVariantMap(), QVariantMap(), &strWhy));
    CHECK(touchValidate(TouchTool::Ocr, good, {{QStringLiteral("charWidthMin"), 3.0}, {QStringLiteral("charWidthMax"), 30.0}}, QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Ocr, good, {{QStringLiteral("charHeightMin"), 40.0}, {QStringLiteral("charHeightMax"), 30.0}}, QVariantMap(), &strWhy));
    // 20261021 ZJH 照抄（Ctrl 追加新工具时）：读码 / OCR 的解码 / 分割口径
    const QVariantMap cur{{QStringLiteral("codeType"), QStringLiteral("Code 128")}, {QStringLiteral("codeTypes"), QString()}, {QStringLiteral("elementSizeMin"), 2.0},
                          {QStringLiteral("elementSizeMax"), 9.0}, {QStringLiteral("preset"), QStringLiteral("enhanced_recognition")},
                          {QStringLiteral("segMode"), QStringLiteral("auto")}, {QStringLiteral("font"), QStringLiteral("Industrial_0-9A-Z_Rej.occ")}, {QStringLiteral("sigma"), 1.0},
                          {QStringLiteral("closeWidth"), 7}, {QStringLiteral("closeHeight"), 5}};
    const QVariantMap cb = touchCarryParams(TouchTool::BarCode, cur);
    CHECK(cb.size() == 4);
    CHECK(sv(cb, "codeType") == QStringLiteral("Code 128"));
    const QVariantMap cd = touchCarryParams(TouchTool::DataCode, cur);
    CHECK(cd.size() == 3);   // 20261021 ZJH Q16b 评审 A-2 / B-1：类型、清单、档位（取样按清单逐个试）
    CHECK(sv(cd, "preset") == QStringLiteral("enhanced_recognition"));
    CHECK(cd.contains(QStringLiteral("codeTypes")));
    const QVariantMap co = touchCarryParams(TouchTool::Ocr, cur);
    CHECK(co.size() == 4);   // 20261021 ZJH Q16b 评审 A-3 / B-2：分割方式、字体、闭运算核（cur 里没有字宽字高下限）
    CHECK(sv(co, "font") == QStringLiteral("Industrial_0-9A-Z_Rej.occ"));
    CHECK(co.value(QStringLiteral("closeWidth")).toInt() == 7);
    CHECK(co.value(QStringLiteral("closeHeight")).toInt() == 5);
    CHECK(touchCarryParams(TouchTool::Blob, cur).isEmpty());        // 20261021 ZJH 斑点不追加（放宽）
    CHECK(touchCarryParams(TouchTool::ShapeMatch, cur).isEmpty());  // 20261021 ZJH 匹配在模板页
}

TEST_CASE("Q16b-P1 rect1 base conversion: the box written back to the reference frame, placed by the tool, covers the box seen in this frame") {
    struct Roi1 {
        double dR1, dC1, dR2, dC2;   // 20261021 ZJH placeRect1Roi 只认这四个成员
    };
    const QVariantMap roiImg{{QStringLiteral("r1"), 120.0}, {QStringLiteral("c1"), 200.0}, {QStringLiteral("r2"), 180.0}, {QStringLiteral("c2"), 320.0}};
    // 20261021 ZJH Q16b 评审 B-7a：三类读码 / OCR 都换（原来只测一维码，删掉另两类的换算变异会存活）
    for (TouchTool eTool : {TouchTool::BarCode, TouchTool::DataCode, TouchTool::Ocr}) {
    for (double dDeg : {0.0, 30.0, -75.0}) {
        INFO("tool " << static_cast<int>(eTool) << " deg " << dDeg);
        // 20261021 ZJH 基准：转 dDeg、平移 (12, −7)
        HalconCpp::HHomMat2D hoBase;
        hoBase.HomMat2dIdentity();
        hoBase = hoBase.HomMat2dRotate(dDeg * 3.14159265358979323846 / 180.0, 150.0, 260.0).HomMat2dTranslate(12.0, -7.0);
        const QVariantMap ref = touchRoiToBase(eTool, roiImg, hoBase);
        const R1 r = r1Of(ref);
        const quartz::tools::PlacedRect placed = quartz::tools::placeRect1Roi(Roi1{r.dR1, r.dC1, r.dR2, r.dC2}, hoBase);
        // 20261021 ZJH 这一帧框的四角都要落在工具摆正后的旋转框里（沿 φ 的投影 ≤ len1、垂直投影 ≤ len2）
        const double dCos = std::cos(placed.dPhi), dSin = std::sin(placed.dPhi);
        for (double dRow : {120.0, 180.0}) {
            for (double dCol : {200.0, 320.0}) {
                const double dU = (dCol - placed.dCol) * dCos - (dRow - placed.dRow) * dSin;   // 20261021 ZJH 沿 φ（同 CaliperTool 口径）
                const double dV = (dCol - placed.dCol) * dSin + (dRow - placed.dRow) * dCos;   // 20261021 ZJH 垂直
                CHECK(std::abs(dU) <= placed.dLen1 + 1e-6);
                CHECK(std::abs(dV) <= placed.dLen2 + 1e-6);
            }
        }
        if (dDeg == 0.0) {   // 20261021 ZJH 不转：往返严格还原
            const R1 back = r1Of(touchRoiFromBase(eTool, ref, hoBase));
            CHECK(back.dR1 == doctest::Approx(120.0));
            CHECK(back.dC2 == doctest::Approx(320.0));
        }
    }
    }
    // 20261021 ZJH 斑点 / 匹配不写跟随基准的框：原样
    HalconCpp::HHomMat2D hoShift;
    hoShift.HomMat2dIdentity();
    hoShift = hoShift.HomMat2dTranslate(30.0, 40.0);
    CHECK(touchRoiToBase(TouchTool::ShapeMatch, roiImg, hoShift) == roiImg);
}

TEST_CASE("Q16b-P1 contract: blob proposal written into the real Blob tool counts the three parts; widened proposal counts both sizes") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Blob"));
    REQUIRE(pTool);
    // 20261021 ZJH 三个大件（半径 15）+ 两个小件（半径 8）
    const HalconCpp::HImage img = discs(400, 300, 40.0, 200.0, {{100.0, 100.0, 15.0}, {100.0, 200.0, 15.0}, {200.0, 150.0, 15.0}, {220.0, 300.0, 8.0}, {60.0, 320.0, 8.0}});
    ParamSet base;   // 20261021 ZJH 区域罩住全图
    base.set(QStringLiteral("roiRect1"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 299.0}, {QStringLiteral("c2"), 399.0}});
    const TouchProposal p = touchPropose(img, TouchTool::Blob, 100.0, 100.0, opts({{QStringLiteral("segMode"), QStringLiteral("fixed")}}));
    REQUIRE(p.bOk);
    QString strErr, strMissing;
    CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
    ResultTable table;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, base, img, &table, &strErr), strErr.toStdString());
    CHECK(num(table, "T.count") == doctest::Approx(3.0));   // 20261021 ZJH 小件被面积下限挡掉
    // 20261021 ZJH Ctrl 放宽：再点一个小件，两种都数进来
    ParamSet cur = base;
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) cur.set(it.key(), it.value());
    QVariantMap mapCur;
    for (const QString& k : cur.keys()) mapCur.insert(k, cur.value(k));
    const TouchProposal small = touchPropose(img, TouchTool::Blob, 220.0, 300.0, opts(mapCur));
    REQUIRE(small.bOk);
    const TouchProposal w = touchWiden(small, mapCur);
    REQUIRE(w.bOk);
    ResultTable table2;
    REQUIRE_MESSAGE(applyAndRun(*pTool, w, cur, img, &table2, &strErr), strErr.toStdString());
    CHECK(num(table2, "T.count") == doctest::Approx(5.0));
    // 20261021 ZJH dyn 档的建议照样写得进、数得对
    ParamSet dyn = base;
    dyn.set(QStringLiteral("segMode"), QStringLiteral("dyn"));
    const TouchProposal pd = touchPropose(img, TouchTool::Blob, 100.0, 100.0, opts({{QStringLiteral("segMode"), QStringLiteral("dyn")}}));
    REQUIRE(pd.bOk);
    CHECK_MESSAGE(keysKnown(*pTool, pd, &strMissing), strMissing.toStdString());
    ResultTable table3;
    REQUIRE_MESSAGE(applyAndRun(*pTool, pd, dyn, img, &table3, &strErr), strErr.toStdString());
    CHECK(num(table3, "T.count") == doctest::Approx(3.0));
}

TEST_CASE("Q16b-P1 contract: match proposal keys exist in the three real matching tools") {
    ToolRegistry registry;
    const HalconCpp::HImage img = cross(400, 300, 40.0, 200.0, 150.0, 200.0, 40.0, 8.0);
    for (const char* szType : {"ShapeMatch", "NccMatch", "DeformableMatch"}) {
        std::unique_ptr<ITool> pTool = loadTool(registry, QString::fromLatin1(szType));
        REQUIRE(pTool);
        const TouchProposal p = touchPropose(img, touchToolOf(QString::fromLatin1(szType)), 150.0, 200.0, opts({}));
        REQUIRE(p.bOk);
        QString strMissing;
        CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), szType << " " << strMissing.toStdString());
    }
}
