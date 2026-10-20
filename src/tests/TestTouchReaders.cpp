// 20261021 ZJH Q16b 取样：一维码、二维码、OCR 的算法用例 + 合同用例（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §1.4–§1.6）。
// 图用 HALCON 自带例图（同 TestBarCode / TestDataCode / TestOcr：码文 / 字符是那几份用例实测钉死的）
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include "TouchSample.h"   // 被测
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QFileInfo>
#include <QVariantMap>
#include <cmath>
#include <memory>
#include <string>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::vision::touch;

namespace {

// 20261021 ZJH ${HALCONEXAMPLES} 下的例图（同 TestBarCode）
HalconCpp::HImage readExample(const char* szRel) {
    const QString strImg = QString::fromLocal8Bit(qgetenv("HALCONEXAMPLES")) + QStringLiteral("/images/") + QString::fromLatin1(szRel);
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    HalconCpp::HImage img;
    img.ReadImage(strImg.toStdString().c_str());
    return img;
}

// 20261021 ZJH 取样选项：拾取半径 6、窗口半宽 160，工具当前参数 mapCur
TouchOptions opts(const QVariantMap& mapCur) {
    TouchOptions o;
    o.dPickRadiusPx = 6.0;
    o.dSearchHalfPx = 160.0;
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

// 20261021 ZJH 把建议写进工具（叠在 base 上）、在图上跑一次，结果表交回（节点名 T）
bool applyAndRun(ITool& tool, const TouchProposal& p, ParamSet base, const HalconCpp::HImage& img, ResultTable* pTable, QString* pErr) {
    if (!p.strRoiKey.isEmpty()) base.set(p.strRoiKey, p.roi);
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) base.set(it.key(), it.value());
    if (!tool.applyParams(base, pErr)) return false;
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = pTable;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("T");
    const bool bOk = tool.run(ctx) == ToolStatus::Ok;
    if (!bOk && pErr) *pErr = ctx.strError;
    return bOk;
}

// 20261021 ZJH 结果表里一个标量的第一个值（缺键空）
QVariant first(const ResultTable& t, const char* szKey) {
    const QVariantList lst = t.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? QVariant() : lst.first();
}

}   // namespace

TEST_CASE("Q16b-P1 barcode touch: the symbol under the cursor gives a read box with margin; auto code type is pinned to the decoded one, a set type or a type list is left alone") {
    const HalconCpp::HImage img = readExample("barcode/code128/code12801.png");
    // 20261021 ZJH ① 码制 auto：写读码框 + 码制 Code 128；框盖住符号（符号外接约 [400, 125] – [583, 643]，由框反推）并四周留约 0.15 × 长边
    TouchProposal p = touchPropose(img, TouchTool::BarCode, 490.0, 384.0, opts({{QStringLiteral("codeType"), QStringLiteral("auto")}}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("roi"));
    CHECK(rv(p.roi, "r1") < 340.0);   // 20261021 ZJH 符号上沿约 400，留边约 78
    CHECK(rv(p.roi, "r1") > 300.0);
    CHECK(rv(p.roi, "c1") < 80.0);
    CHECK(rv(p.roi, "c1") > 20.0);
    CHECK(rv(p.roi, "r2") > 640.0);
    CHECK(rv(p.roi, "c2") > 690.0);
    CHECK(sv(p.params, "codeType") == QStringLiteral("Code 128"));
    CHECK(p.strSummary.contains(QStringLiteral("MVTec Software GmbH")));
    CHECK(p.vecPreview.size() == 2);   // 20261021 ZJH 符号区域 + 读码框
    // 20261021 ZJH ② 码制已定：不改码制；③ 用了多码制清单：单选被盖着，也不改（取舍 B-f）
    p = touchPropose(img, TouchTool::BarCode, 490.0, 384.0, opts({{QStringLiteral("codeType"), QStringLiteral("Code 128")}}));
    REQUIRE(p.bOk);
    CHECK_FALSE(p.params.contains(QStringLiteral("codeType")));
    p = touchPropose(img, TouchTool::BarCode, 490.0, 384.0, opts({{QStringLiteral("codeType"), QStringLiteral("auto")}, {QStringLiteral("codeTypes"), QStringLiteral("Code 128, EAN-13")}}));
    REQUIRE(p.bOk);
    CHECK_FALSE(p.params.contains(QStringLiteral("codeType")));
    // 20261021 ZJH ④ 码制不对：读不到，说码制
    p = touchPropose(img, TouchTool::BarCode, 490.0, 384.0, opts({{QStringLiteral("codeType"), QStringLiteral("EAN-13")}}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("EAN-13")));
    // 20261021 ZJH ⑤ 光标在左上角空白：窗里只有半截码，读不到
    p = touchPropose(img, TouchTool::BarCode, 40.0, 40.0, opts({}));
    CHECK_FALSE(p.bOk);
    // 20261021 ZJH ⑥ 光标在码下方约 70 px（窗里码读得到，但不在光标下、超出拾取半径）：不算
    p = touchPropose(img, TouchTool::BarCode, 655.0, 384.0, opts({}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("不在")));
}

TEST_CASE("Q16b-P1 data code touch: reads with the tool's current type only, writes the box, polarity and mirroring it saw; a wrong type says so") {
    const HalconCpp::HImage img = readExample("datacode/ecc200/ecc200_cpu_001.png");
    TouchProposal p = touchPropose(img, TouchTool::DataCode, 280.0, 200.0, opts({}));   // 20261021 ZJH 缺省类型 Data Matrix ECC 200
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("roi"));
    CHECK(rv(p.roi, "r1") < 280.0);
    CHECK(rv(p.roi, "r2") > 280.0);
    CHECK(rv(p.roi, "c1") < 200.0);
    CHECK(rv(p.roi, "c2") > 200.0);
    CHECK(p.strSummary.contains(QStringLiteral("T249A601")));
    CHECK((sv(p.params, "polarity") == QStringLiteral("dark_on_light") || sv(p.params, "polarity") == QStringLiteral("light_on_dark")));
    CHECK((sv(p.params, "mirrored") == QStringLiteral("yes") || sv(p.params, "mirrored") == QStringLiteral("no")));
    // 20261021 ZJH 类型选错（取舍 B-e：不自动猜）
    p = touchPropose(img, TouchTool::DataCode, 280.0, 200.0, opts({{QStringLiteral("codeType"), QStringLiteral("QR Code")}}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("QR Code")));
    // 20261021 ZJH 多类型清单：按清单逐个试，读到 DM 就停
    p = touchPropose(img, TouchTool::DataCode, 280.0, 200.0, opts({{QStringLiteral("codeType"), QStringLiteral("QR Code")}, {QStringLiteral("codeTypes"), QStringLiteral("QR Code,Data Matrix ECC 200")}}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strSummary.contains(QStringLiteral("Data Matrix ECC 200")));
}

TEST_CASE("Q16b-P1 OCR touch: the line under the cursor gives the read box, polarity and manual segmentation ranges; auto mode writes min char height") {
    const HalconCpp::HImage img = readExample("ocr/dot_print_01.png");
    const QVariantMap curManual{{QStringLiteral("segMode"), QStringLiteral("manual")}, {QStringLiteral("closeWidth"), 7}, {QStringLiteral("closeHeight"), 7}};
    TouchProposal p = touchPropose(img, TouchTool::Ocr, 200.0, 60.0, opts(curManual));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    MESSAGE(p.strSummary.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("roi"));
    CHECK(p.strSummary.contains(QStringLiteral("9 个字符")));   // 20261021 ZJH 「0649H0306」九个字整行串上（行比取样窗长：列向取整幅）
    CHECK(sv(p.params, "polarity") == QStringLiteral("dark"));
    CHECK(rv(p.params, "threshold") > 0.0);
    CHECK(rv(p.params, "charWidthMax") > 50.0);                 // 20261021 ZJH 上限按最宽的字放 1.5 倍
    CHECK(rv(p.params, "charHeightMax") > 80.0);                // 20261021 ZJH 1.4 × 最高（字高约 64）
    CHECK_FALSE(p.params.contains(QStringLiteral("charWidthMin")));    // 20261021 ZJH 取舍 B-k：工具缺省下限（3 / 5）比整字小，不提
    CHECK_FALSE(p.params.contains(QStringLiteral("charHeightMin")));
    CHECK_FALSE(p.params.contains(QStringLiteral("autoMinCharHeight")));
    // 20261021 ZJH 工具当前下限比整字还大（字全会被滤掉）：降到整字那一档
    QVariantMap curBig = curManual;
    curBig.insert(QStringLiteral("charHeightMin"), 120.0);
    curBig.insert(QStringLiteral("charWidthMin"), 150.0);
    p = touchPropose(img, TouchTool::Ocr, 200.0, 60.0, opts(curBig));
    REQUIRE(p.bOk);
    CHECK(rv(p.params, "charHeightMin") < 40.0);   // 20261021 ZJH Q16b 评审 A-6：降到最矮字高的一半（约 31）
    CHECK(rv(p.params, "charHeightMin") > 25.0);
    CHECK(rv(p.params, "charWidthMin") < 23.0);
    // 20261021 ZJH 当前下限已在整字以下（字高 64 的字、下限 30）：不动
    QVariantMap curMid = curManual;
    curMid.insert(QStringLiteral("charHeightMin"), 30.0);
    p = touchPropose(img, TouchTool::Ocr, 200.0, 60.0, opts(curMid));
    REQUIRE(p.bOk);
    CHECK_FALSE(p.params.contains(QStringLiteral("charHeightMin")));
    // 20261021 ZJH 亮字（Q16b 评审 B-7e）：同一张图反相——极性 bright、九个字照样串上
    p = touchPropose(img.InvertImage(), TouchTool::Ocr, 200.0, 60.0, opts(curManual));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(sv(p.params, "polarity") == QStringLiteral("bright"));
    CHECK(p.strSummary.contains(QStringLiteral("9 个字符")));
    // 20261021 ZJH Q16b 评审 A-4：极性只在取样窗里算——右边接一大片黑（皮带），横条里暗的是多数，字仍判成暗字
    HalconCpp::HImage wide;
    wide.GenImageConst("byte", 2640, 480);   // 20261021 ZJH 全黑
    wide = img.PaintGray(wide);              // 20261021 ZJH 左上角贴原图
    p = touchPropose(wide, TouchTool::Ocr, 200.0, 60.0, opts(curManual));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(sv(p.params, "polarity") == QStringLiteral("dark"));
    CHECK(p.strSummary.contains(QStringLiteral("9 个字符")));
    // 20261021 ZJH 自动档：只写最小字符高（与极性、框），不写手动档的阈值与宽高
    p = touchPropose(img, TouchTool::Ocr, 200.0, 60.0, opts({{QStringLiteral("segMode"), QStringLiteral("auto")}, {QStringLiteral("closeWidth"), 7}, {QStringLiteral("closeHeight"), 7}}));
    REQUIRE(p.bOk);
    CHECK(p.params.value(QStringLiteral("autoMinCharHeight")).toInt() >= 40);   // 20261021 ZJH 0.7 × 中位字高（约 64）
    CHECK(p.params.value(QStringLiteral("autoMinCharHeight")).toInt() <= 48);
    CHECK_FALSE(p.params.contains(QStringLiteral("threshold")));
    CHECK_FALSE(p.params.contains(QStringLiteral("charWidthMin")));
    // 20261021 ZJH Q16b 变异 R14：平的噪声背景（灰 128、±6 均匀噪声）——大津照样分出两类，但两类均值差太小，不当字
    HalconCpp::HImage flat;
    flat.GenImageConst("byte", 400, 300);
    flat = flat.ScaleImage(0.0, 128.0).AddNoiseWhite(6.0);
    p = touchPropose(flat, TouchTool::Ocr, 150.0, 200.0, opts(curManual));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("太平")));
    // 20261021 ZJH 16 位图：阈值对不上，拒绝
    p = touchPropose(img.ConvertImageType("uint2"), TouchTool::Ocr, 200.0, 60.0, opts(curManual));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("8 位")));
}

TEST_CASE("Q16b-P1 contract: barcode, data code and OCR proposals written into the real tools read the known texts") {
    ToolRegistry registry;
    QString strErr, strMissing;
    {   // 20261021 ZJH 一维码：auto → 写码制与框，真工具读出码文
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("BarCode"));
        REQUIRE(pTool);
        const HalconCpp::HImage img = readExample("barcode/code128/code12801.png");
        const TouchProposal p = touchPropose(img, TouchTool::BarCode, 490.0, 384.0, opts({{QStringLiteral("codeType"), QStringLiteral("auto")}}));
        REQUIRE(p.bOk);
        CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
        ResultTable table;
        REQUIRE_MESSAGE(applyAndRun(*pTool, p, ParamSet(), img, &table, &strErr), strErr.toStdString());
        CHECK(first(table, "T.text").toString() == QStringLiteral("MVTec Software GmbH"));
        CHECK(first(table, "T.codeType").toString() == QStringLiteral("Code 128"));
    }
    {   // 20261021 ZJH 二维码：写框、极性、镜像，真工具读出码文
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("DataCode"));
        REQUIRE(pTool);
        const HalconCpp::HImage img = readExample("datacode/ecc200/ecc200_cpu_001.png");
        const TouchProposal p = touchPropose(img, TouchTool::DataCode, 280.0, 200.0, opts({}));
        REQUIRE(p.bOk);
        CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
        ResultTable table;
        REQUIRE_MESSAGE(applyAndRun(*pTool, p, ParamSet(), img, &table, &strErr), strErr.toStdString());
        CHECK(first(table, "T.text").toString().startsWith(QStringLiteral("T249A601")));
    }
    {   // 20261021 ZJH OCR：点阵字体、闭运算 7 × 7（同 TestOcr），叠上取样的框与分割参数，读出九个字
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Ocr"));
        REQUIRE(pTool);
        const HalconCpp::HImage img = readExample("ocr/dot_print_01.png");
        const QVariantMap cur{{QStringLiteral("segMode"), QStringLiteral("manual")}, {QStringLiteral("closeWidth"), 7}, {QStringLiteral("closeHeight"), 7}};
        const TouchProposal p = touchPropose(img, TouchTool::Ocr, 200.0, 60.0, opts(cur));
        REQUIRE(p.bOk);
        CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
        ParamSet base;
        base.set(QStringLiteral("font"), QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
        base.set(QStringLiteral("closeWidth"), 7);
        base.set(QStringLiteral("closeHeight"), 7);
        base.set(QStringLiteral("charCountMin"), 1.0);
        ResultTable table;
        REQUIRE_MESSAGE(applyAndRun(*pTool, p, base, img, &table, &strErr), strErr.toStdString());
        INFO("text=" << first(table, "T.text").toString().toStdString() << " count=" << first(table, "T.charCount").toString().toStdString() << " summary=" << p.strSummary.toStdString()
                     << " thr=" << rv(p.params, "threshold") << " w=" << rv(p.params, "charWidthMin") << "-" << rv(p.params, "charWidthMax") << " h=" << rv(p.params, "charHeightMin")
                     << "-" << rv(p.params, "charHeightMax") << " roi=" << rv(p.roi, "r1") << "," << rv(p.roi, "c1") << "," << rv(p.roi, "r2") << "," << rv(p.roi, "c2"));
        CHECK(first(table, "T.text").toString() == QStringLiteral("0649H0306"));
    }
}
