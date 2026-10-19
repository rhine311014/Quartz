// 20261019 ZJH Q14g-T1：用户在设计页里写的界面文字的多语言（设计 docs/superpowers/specs/2026-10-19-quartz-q14g-translate-zoom-design.md R1–R5、R10、R11）。
// 可翻的键、套译文、设 / 清译文、视图名、收拾、导出 / 导入 .ts
#include <doctest/doctest.h>
#include "UiI18n.h"         // 被测
#include "UiCatalog.h"      // 种类收拾（i18n 跟着收拾）
#include "DataVizModel.h"   // 表格单元格属性

#include <QXmlStreamReader>

#include <string>

using namespace quartz::ui;

namespace {

// 20261019 ZJH 造一个控件（属性按种类收拾过：同设计页 / 读盘之后的样子）
UiWidget widget(const char* szId, const char* szKind, QVariantMap mapProps) {
    UiWidget w;
    w.strId = QString::fromUtf8(szId);
    w.strKind = QString::fromUtf8(szKind);
    w.rc = QRect(0, 0, 100, 40);
    w.mapProps = uiNormalizeProps(w.strKind, mapProps);
    return w;
}

// 20261019 ZJH 一格表格单元格属性
QVariantMap cell(int nRow, int nCol, const char* szText) {
    return QVariantMap{{QStringLiteral("r"), nRow}, {QStringLiteral("c"), nCol}, {QStringLiteral("text"), QString::fromUtf8(szText)}};
}

// 20261019 ZJH 两个视图的文档：view1「主画面」有标签与表格，view2「参数」有组合框与对话框按钮
UiDoc twoViewDoc() {
    UiDoc doc;
    doc.vecViews.clear();
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("主画面");
    v1.vecWidgets << widget("label#1", "label", {{QStringLiteral("text"), QStringLiteral("良率")}});
    v1.vecWidgets << widget("table#1", "table", {{QStringLiteral("rows"), 2}, {QStringLiteral("cols"), 2},
                                                 {QStringLiteral("cells"), QVariantList{cell(0, 0, "长度"), cell(1, 0, "宽度")}}});
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("参数");
    v2.vecWidgets << widget("paramCombo#1", "paramCombo", {{QStringLiteral("items"), QStringLiteral("快;慢")}});
    v2.vecWidgets << widget("dialogButton#1", "dialogButton", {{QStringLiteral("text"), QStringLiteral("关闭")}});
    doc.vecViews << v1 << v2;
    return doc;
}

// 20261019 ZJH .ts 里的（comment → (source, translation, unfinished)）：失败时看得清
struct TsMsg { QString strSource; QString strTr; bool bUnfinished = false; };
QHash<QString, TsMsg> readTs(const QString& strXml) {
    QHash<QString, TsMsg> hash;
    QXmlStreamReader r(strXml);
    TsMsg m;
    QString strComment;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement() && r.name() == QLatin1String("message")) { m = TsMsg(); strComment.clear(); }
        else if (r.isStartElement() && r.name() == QLatin1String("source")) m.strSource = r.readElementText();
        else if (r.isStartElement() && r.name() == QLatin1String("comment")) strComment = r.readElementText();
        else if (r.isStartElement() && r.name() == QLatin1String("translation")) {
            m.bUnfinished = r.attributes().value(QLatin1String("type")) == QLatin1String("unfinished");
            m.strTr = r.readElementText();
        } else if (r.isEndElement() && r.name() == QLatin1String("message")) hash.insert(strComment, m);
    }
    return hash;
}

}  // namespace

TEST_CASE("Q14g translatable keys: text props in spec order, value lists are not translated, table cells only with fixed text") {
    // 20261019 ZJH 标签：文字
    CHECK(uiTranslatableKeys(QStringLiteral("label"), {}) == QStringList{QStringLiteral("text")});
    // 20261019 ZJH 组合框：值清单是写进参数的值，不翻
    CHECK(uiTranslatableKeys(QStringLiteral("paramCombo"), {{QStringLiteral("items"), QStringLiteral("快;慢")}}).isEmpty());
    // 20261019 ZJH 函数图：标题、两个轴标签、两个边界标签（规格顺序）
    QStringList lstPlot = uiTranslatableKeys(QStringLiteral("functionPlot"), {});
    lstPlot.sort();   // 20261019 ZJH 先后按规格（这里只核是哪几样）
    CHECK(lstPlot == QStringList{QStringLiteral("lowerLabel"), QStringLiteral("title"), QStringLiteral("upperLabel"), QStringLiteral("xLabel"), QStringLiteral("yLabel")});
    // 20261019 ZJH 表格：只有有固定文字的格（连开放项、没文字的格不算）
    const UiWidget t = widget("table#1", "table", {{QStringLiteral("rows"), 2}, {QStringLiteral("cols"), 2},
                                                   {QStringLiteral("cells"), QVariantList{cell(0, 1, "长度"), QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 1}, {QStringLiteral("expose"), QStringLiteral("L")}}}}});
    CHECK(uiTranslatableKeys(t.strKind, t.mapProps) == QStringList{QStringLiteral("cells:0,1")});
    // 20261019 ZJH 认不出的种类 / 没有文字属性的种类：没有
    CHECK(uiTranslatableKeys(QStringLiteral("noSuchKind"), {}).isEmpty());
    CHECK(uiTranslatableKeys(QStringLiteral("rect"), {}).isEmpty());
}

TEST_CASE("Q14g set and apply translations: blanks clear, an empty language and key disappear, source language and missing translations keep the source text") {
    QVariantMap p = widget("label#1", "label", {{QStringLiteral("text"), QStringLiteral("良率")}}).mapProps;
    // 20261019 ZJH 设一条
    p = uiWithTranslation(p, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("  Yield "));
    CHECK(uiTranslation(p, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield"));   // 20261019 ZJH 去了空白
    // 20261019 ZJH 套英文：换成译文、i18n 键不给控件
    QVariantMap pEn = uiTranslatedProps(QStringLiteral("label"), p, QStringLiteral("en"));
    CHECK(pEn.value(QStringLiteral("text")).toString() == QStringLiteral("Yield"));
    CHECK_FALSE(pEn.contains(QLatin1String(kUiI18nKey)));
    // 20261019 ZJH 套中文（源语言）/ 空语言：源文字，同样不带 i18n
    QVariantMap pZh = uiTranslatedProps(QStringLiteral("label"), p, QStringLiteral("zh"));
    CHECK(pZh.value(QStringLiteral("text")).toString() == QStringLiteral("良率"));
    CHECK_FALSE(pZh.contains(QLatin1String(kUiI18nKey)));
    CHECK(uiTranslatedProps(QStringLiteral("label"), p, QString()).value(QStringLiteral("text")).toString() == QStringLiteral("良率"));
    // 20261019 ZJH 没有那种语言的译文：源文字
    CHECK(uiTranslatedProps(QStringLiteral("label"), p, QStringLiteral("fr")).value(QStringLiteral("text")).toString() == QStringLiteral("良率"));
    // 20261019 ZJH 清掉（空白也算清）：语言与键都没了
    p = uiWithTranslation(p, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("   "));
    CHECK(uiTranslation(p, QStringLiteral("en"), QStringLiteral("text")).isEmpty());
    CHECK_FALSE(p.contains(QLatin1String(kUiI18nKey)));
    CHECK(uiTranslatedProps(QStringLiteral("label"), p, QStringLiteral("en")).value(QStringLiteral("text")).toString() == QStringLiteral("良率"));
    // 20261019 ZJH 两条里清一条：另一条还在
    p = uiWithTranslation(p, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("Yield"));
    QVariantMap pPlot = uiWithTranslation(uiWithTranslation({}, QStringLiteral("en"), QStringLiteral("title"), QStringLiteral("Length")),
                                          QStringLiteral("en"), QStringLiteral("xLabel"), QStringLiteral("Part"));
    pPlot = uiWithTranslation(pPlot, QStringLiteral("en"), QStringLiteral("title"), QString());
    CHECK(uiTranslation(pPlot, QStringLiteral("en"), QStringLiteral("xLabel")) == QStringLiteral("Part"));
    CHECK(pPlot.contains(QLatin1String(kUiI18nKey)));
}

TEST_CASE("Q14g apply translations to table cells and leave value lists alone") {
    QVariantMap p = widget("table#1", "table", {{QStringLiteral("rows"), 2}, {QStringLiteral("cols"), 2},
                                                {QStringLiteral("cells"), QVariantList{cell(0, 0, "长度"), cell(1, 0, "宽度")}}}).mapProps;
    p = uiWithTranslation(p, QStringLiteral("en"), QStringLiteral("cells:1,0"), QStringLiteral("Width"));
    const QVector<UiTableCell> vec = uiTableCellsFromProp(uiTranslatedProps(QStringLiteral("table"), p, QStringLiteral("en")).value(QStringLiteral("cells")), 2, 2);
    REQUIRE(vec.size() == 2);
    CHECK(vec.at(0).strText == QStringLiteral("长度"));   // 20261019 ZJH 没译文：源文字
    CHECK(vec.at(1).strText == QStringLiteral("Width"));   // 20261019 ZJH 有译文：换
    // 20261019 ZJH 组合框的值清单：就算 i18n 里硬塞了一条也不换（写进参数的是值）
    QVariantMap pc = widget("paramCombo#1", "paramCombo", {{QStringLiteral("items"), QStringLiteral("快;慢")}}).mapProps;
    pc.insert(QLatin1String(kUiI18nKey), QVariantMap{{QStringLiteral("en"), QVariantMap{{QStringLiteral("items"), QStringLiteral("fast;slow")}}}});
    CHECK(uiTranslatedProps(QStringLiteral("paramCombo"), pc, QStringLiteral("en")).value(QStringLiteral("items")).toString() == QStringLiteral("快;慢"));
}

TEST_CASE("Q14g view names: a non-blank translation of that language, otherwise the name") {
    UiView v;
    v.strName = QStringLiteral("主画面");
    CHECK(uiViewName(v, QStringLiteral("en")) == QStringLiteral("主画面"));   // 20261019 ZJH 没译文
    v.mapNames.insert(QStringLiteral("en"), QStringLiteral("  "));
    CHECK(uiViewName(v, QStringLiteral("en")) == QStringLiteral("主画面"));   // 20261019 ZJH 空白不算
    v.mapNames.insert(QStringLiteral("en"), QStringLiteral("Main"));
    CHECK(uiViewName(v, QStringLiteral("en")) == QStringLiteral("Main"));
    CHECK(uiViewName(v, QStringLiteral("zh")) == QStringLiteral("主画面"));   // 20261019 ZJH 源语言
    CHECK(uiViewName(v, QString()) == QStringLiteral("主画面"));
}

TEST_CASE("Q14g normalize i18n: keeps only known target languages, string values and keys that are translatable now") {
    QVariantMap p = widget("table#1", "table", {{QStringLiteral("rows"), 2}, {QStringLiteral("cols"), 2},
                                                {QStringLiteral("cells"), QVariantList{cell(0, 0, "长度")}}}).mapProps;
    p.insert(QLatin1String(kUiI18nKey), QVariantMap{
        {QStringLiteral("en"), QVariantMap{{QStringLiteral("cells:0,0"), QStringLiteral(" Length ")},   // 20261019 ZJH 留（去空白）
                                           {QStringLiteral("cells:1,1"), QStringLiteral("Gone")},       // 20261019 ZJH 这一格没文字：丢
                                           {QStringLiteral("rows"), QStringLiteral("Rows")},            // 20261019 ZJH 不是文字属性：丢
                                           {QStringLiteral("cells:0,1"), 5},                            // 20261019 ZJH 不是字符串：丢
                                           {QStringLiteral("cells:0,0x"), QStringLiteral("x")}}},       // 20261019 ZJH 认不出的键：丢
        {QStringLiteral("zh"), QVariantMap{{QStringLiteral("cells:0,0"), QStringLiteral("长")}}},       // 20261019 ZJH 源语言：丢
        {QStringLiteral("fr"), QVariantMap{{QStringLiteral("cells:0,0"), QStringLiteral("Longueur")}}}});   // 20261019 ZJH 程序不认得的语言：丢
    const QVariantMap n = uiNormalizeI18n(QStringLiteral("table"), p);
    CHECK(n.value(QLatin1String(kUiI18nKey)).toMap() ==
          QVariantMap{{QStringLiteral("en"), QVariantMap{{QStringLiteral("cells:0,0"), QStringLiteral("Length")}}}});
    // 20261019 ZJH 全丢光：整个键去掉；不是对象：去掉
    QVariantMap p2 = p;
    p2.insert(QLatin1String(kUiI18nKey), QVariantMap{{QStringLiteral("en"), QVariantMap{{QStringLiteral("rows"), QStringLiteral("Rows")}}}});
    CHECK_FALSE(uiNormalizeI18n(QStringLiteral("table"), p2).contains(QLatin1String(kUiI18nKey)));
    p2.insert(QLatin1String(kUiI18nKey), QStringLiteral("junk"));
    CHECK_FALSE(uiNormalizeI18n(QStringLiteral("table"), p2).contains(QLatin1String(kUiI18nKey)));
    // 20261019 ZJH 种类收拾时跟着收拾：缩了行列，出界那格的译文跟着丢（R11）
    QVariantMap p3 = uiWithTranslation(widget("table#1", "table", {{QStringLiteral("rows"), 2}, {QStringLiteral("cols"), 2},
                                                                   {QStringLiteral("cells"), QVariantList{cell(0, 0, "长度"), cell(1, 1, "宽度")}}}).mapProps,
                                       QStringLiteral("en"), QStringLiteral("cells:1,1"), QStringLiteral("Width"));
    p3 = uiWithTranslation(p3, QStringLiteral("en"), QStringLiteral("cells:0,0"), QStringLiteral("Length"));
    p3.insert(QStringLiteral("rows"), 1);
    const QVariantMap n3 = uiNormalizeProps(QStringLiteral("table"), p3);
    CHECK(uiTranslation(n3, QStringLiteral("en"), QStringLiteral("cells:0,0")) == QStringLiteral("Length"));
    CHECK(uiTranslation(n3, QStringLiteral("en"), QStringLiteral("cells:1,1")).isEmpty());
}

TEST_CASE("Q14g ts export: one context per view, view names and non-empty texts with comments, existing translations kept, the rest unfinished") {
    UiDoc doc = twoViewDoc();
    doc.vecViews[0].mapNames.insert(QStringLiteral("en"), QStringLiteral("Main"));
    UiWidget& lbl = doc.vecViews[0].vecWidgets[0];
    lbl.mapProps = uiWithTranslation(lbl.mapProps, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("Yield"));
    const QString strXml = uiExportTs(doc, QStringLiteral("en"));
    CHECK(strXml.contains(QLatin1String("<!DOCTYPE TS>")));
    CHECK(strXml.contains(QLatin1String("language=\"en\"")));
    const QHash<QString, TsMsg> hash = readTs(strXml);
    INFO(strXml.toStdString());
    // 20261019 ZJH 视图名两条、标签一条、表格两格、对话框按钮一条；组合框值清单不出
    CHECK(hash.size() == 6);
    CHECK(hash.value(QStringLiteral("view1//name")).strSource == QStringLiteral("主画面"));
    CHECK(hash.value(QStringLiteral("view1//name")).strTr == QStringLiteral("Main"));
    CHECK_FALSE(hash.value(QStringLiteral("view1//name")).bUnfinished);
    CHECK(hash.value(QStringLiteral("view2//name")).bUnfinished);
    CHECK(hash.value(QStringLiteral("view1/label#1/text")).strTr == QStringLiteral("Yield"));
    CHECK(hash.value(QStringLiteral("view1/table#1/cells:1,0")).strSource == QStringLiteral("宽度"));
    CHECK(hash.value(QStringLiteral("view1/table#1/cells:1,0")).bUnfinished);
    CHECK(hash.value(QStringLiteral("view2/dialogButton#1/text")).strSource == QStringLiteral("关闭"));
    CHECK_FALSE(hash.contains(QStringLiteral("view2/paramCombo#1/items")));
}

TEST_CASE("Q14g ts import: writes non-empty translations by comment, counts what does not match, leaves the rest alone; refuses files that are not ts") {
    const UiDoc doc = twoViewDoc();
    // 20261019 ZJH 导出 → 填几条 → 导入（Linguist 的流程）
    QString strXml = uiExportTs(doc, QStringLiteral("en"));
    const auto fill = [&strXml](const char* szComment, const char* szTr) {   // 20261019 ZJH 把那条的 <translation …></translation> 换成有字的
        const QString strNeedle = QStringLiteral("<comment>%1</comment>").arg(QString::fromUtf8(szComment).toHtmlEscaped());
        const qsizetype n = strXml.indexOf(strNeedle);
        REQUIRE(n >= 0);
        const qsizetype nTr = strXml.indexOf(QLatin1String("<translation"), n);
        const qsizetype nEnd = strXml.indexOf(QLatin1String("</translation>"), nTr);
        REQUIRE((nTr > 0 && nEnd > nTr));
        strXml.replace(nTr, nEnd - nTr, QStringLiteral("<translation>%1").arg(QString::fromUtf8(szTr)));
    };
    fill("view1//name", "Main");
    fill("view1/label#1/text", "Yield");
    fill("view1/table#1/cells:0,0", "Length");
    // 20261019 ZJH 对不上的：视图没了、控件没了、键不可翻（值清单）
    strXml.replace(QLatin1String("</TS>"), QLatin1String(
        "<context><name>x</name>"
        "<message><source>a</source><comment>view9//name</comment><translation>A</translation></message>"
        "<message><source>b</source><comment>view1/label#9/text</comment><translation>B</translation></message>"
        "<message><source>c</source><comment>view2/paramCombo#1/items</comment><translation>fast</translation></message>"
        "</context></TS>"));
    int nApplied = -1;
    int nUnmatched = -1;
    const UiDoc out = uiImportTs(doc, strXml, QStringLiteral("en"), &nApplied, &nUnmatched);
    CHECK(nApplied == 3);
    CHECK(nUnmatched == 3);
    CHECK(out.vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    CHECK(out.vecViews.at(1).mapNames.isEmpty());   // 20261019 ZJH 空的不动
    CHECK(uiTranslation(out.vecViews.at(0).vecWidgets.at(0).mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield"));
    CHECK(uiTranslation(out.vecViews.at(0).vecWidgets.at(1).mapProps, QStringLiteral("en"), QStringLiteral("cells:0,0")) == QStringLiteral("Length"));
    CHECK(uiTranslation(out.vecViews.at(0).vecWidgets.at(1).mapProps, QStringLiteral("en"), QStringLiteral("cells:1,0")).isEmpty());
    CHECK_FALSE(out.vecViews.at(1).vecWidgets.at(0).mapProps.contains(QLatin1String(kUiI18nKey)));
    // 20261019 ZJH 导出再导入：原样（往返不丢）
    int nA2 = 0;
    int nU2 = 0;
    CHECK(uiImportTs(out, uiExportTs(out, QStringLiteral("en")), QStringLiteral("en"), &nA2, &nU2) == out);
    CHECK(nA2 == 3);
    CHECK(nU2 == 0);
    // 20261019 ZJH 不是 .ts：原文档、计数 0、说原因
    QString strWhy;
    nApplied = -1;
    CHECK(uiImportTs(out, QStringLiteral("<html><body>x</body></html>"), QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy) == out);
    CHECK(nApplied == 0);
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(uiImportTs(out, QStringLiteral("<TS><context>"), QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy) == out);   // 20261019 ZJH 半截 XML
    CHECK(nApplied == 0);
}

TEST_CASE("Q14g review: an empty source text still takes its translation, other keys keep their source, empty sources are not exported, non-string translations are dropped") {
    // 20261019 ZJH 取舍 T1-c：按钮标题空（缺省按绑定起名）、英文填了 Start——英文下用 Start
    QVariantMap pBtn = widget("button#1", "button", {{QStringLiteral("label"), QString()}}).mapProps;
    pBtn = uiWithTranslation(pBtn, QStringLiteral("en"), QStringLiteral("label"), QStringLiteral("Start"));
    CHECK(uiTranslatedProps(QStringLiteral("button"), pBtn, QStringLiteral("en")).value(QStringLiteral("label")).toString() == QStringLiteral("Start"));
    CHECK(uiTranslatedProps(QStringLiteral("button"), pBtn, QStringLiteral("zh")).value(QStringLiteral("label")).toString().isEmpty());
    // 20261019 ZJH 同一语言里别的键没译文：照源文字（不被清空）
    QVariantMap pPlot = widget("functionPlot#1", "functionPlot", {{QStringLiteral("title"), QStringLiteral("曲线")}, {QStringLiteral("xLabel"), QStringLiteral("件")}}).mapProps;
    pPlot = uiWithTranslation(pPlot, QStringLiteral("en"), QStringLiteral("title"), QStringLiteral("Curve"));
    const QVariantMap pPlotEn = uiTranslatedProps(QStringLiteral("functionPlot"), pPlot, QStringLiteral("en"));
    CHECK(pPlotEn.value(QStringLiteral("title")).toString() == QStringLiteral("Curve"));
    CHECK(pPlotEn.value(QStringLiteral("xLabel")).toString() == QStringLiteral("件"));
    // 20261019 ZJH 导出跳过源文字空的
    UiDoc doc;
    doc.vecViews.clear();
    UiView v;
    v.strId = QStringLiteral("view1");
    v.strName = QStringLiteral("主");
    v.vecWidgets << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(0, 0, 100, 40), pBtn};
    doc.vecViews << v;
    CHECK_FALSE(uiExportTs(doc, QStringLiteral("en")).contains(QStringLiteral("button#1/label")));
    // 20261019 ZJH 评审 B-G6：可翻的键配上非字符串的值——丢
    QVariantMap pLbl = widget("label#1", "label", {{QStringLiteral("text"), QStringLiteral("良率")}}).mapProps;
    pLbl.insert(QLatin1String(kUiI18nKey), QVariantMap{{QStringLiteral("en"), QVariantMap{{QStringLiteral("text"), 5}}}});
    CHECK_FALSE(uiNormalizeI18n(QStringLiteral("label"), pLbl).contains(QLatin1String(kUiI18nKey)));
    // 20261019 ZJH 评审 B-D1：格子连了开放项（运行时显示值）——不可翻
    const UiWidget t = widget("table#1", "table", {{QStringLiteral("rows"), 1}, {QStringLiteral("cols"), 2},
                                                   {QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("长度")}, {QStringLiteral("expose"), QStringLiteral("L")}},
                                                                                         cell(0, 1, "宽度")}}});
    CHECK(uiTranslatableKeys(t.strKind, t.mapProps) == QStringList{QStringLiteral("cells:0,1")});
}

TEST_CASE("Q14g review ts import: stale sources are skipped and counted, other languages and truncated files are refused whole, blank translations keep the old one, BOM, numerus forms and special characters work") {
    UiDoc doc = twoViewDoc();
    QString strXml = uiExportTs(doc, QStringLiteral("en"));
    CHECK(strXml.contains(QLatin1String("sourcelanguage=\"zh\"")));   // 20261019 ZJH 评审 B-D9
    CHECK(strXml.contains(QStringLiteral("<name>主画面</name>")));   // 20261019 ZJH 评审 B-G16：上下文名 = 视图名
    const auto fill = [](QString& str, const char* szComment, const QString& strTr) {   // 20261019 ZJH 把那条的译文换成 strTr（原样塞进 XML）
        const int n = static_cast<int>(str.indexOf(QStringLiteral("<comment>%1</comment>").arg(QString::fromUtf8(szComment))));
        REQUIRE(n >= 0);
        const int nTr = static_cast<int>(str.indexOf(QLatin1String("<translation"), n));
        const int nEnd = static_cast<int>(str.indexOf(QLatin1String("</translation>"), nTr));
        REQUIRE((nTr > 0 && nEnd > nTr));
        str.replace(nTr, nEnd - nTr, QStringLiteral("<translation>") + strTr);
    };
    fill(strXml, "view1/label#1/text", QStringLiteral("Yield"));
    fill(strXml, "view1//name", QStringLiteral("Main"));
    // 20261019 ZJH 评审 A-I1：导出之后标签改了字——旧译文不套、单独计数；视图名没改照套
    UiDoc docEdited = doc;
    docEdited.vecViews[0].vecWidgets[0].mapProps.insert(QStringLiteral("text"), QStringLiteral("不良数"));
    int nApplied = -1;
    int nUnmatched = -1;
    int nStale = -1;
    QString strWhy;
    UiDoc out = uiImportTs(docEdited, strXml, QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy, &nStale);
    CHECK(nApplied == 1);
    CHECK(nStale == 1);
    CHECK(nUnmatched == 0);
    CHECK(strWhy.isEmpty());
    CHECK(uiTranslation(out.vecViews.at(0).vecWidgets.at(0).mapProps, QStringLiteral("en"), QStringLiteral("text")).isEmpty());
    CHECK(out.vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    // 20261019 ZJH Q14g 变异 I01：导出之后视图改了名——视图名译文同样不套、计「原文改过」
    UiDoc docRenamed = doc;
    docRenamed.vecViews[0].strName = QStringLiteral("首页");
    out = uiImportTs(docRenamed, strXml, QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy, &nStale);
    CHECK(out.vecViews.at(0).mapNames.isEmpty());
    CHECK(nStale == 1);
    CHECK(nApplied == 1);   // 20261019 ZJH 标签没改：照套
    // 20261019 ZJH 评审 B-G7：文件说自己是别的语言——整份不收、说原因
    QString strFr = strXml;
    strFr.replace(QLatin1String("language=\"en\""), QLatin1String("language=\"fr_FR\""));
    strWhy.clear();
    CHECK(uiImportTs(doc, strFr, QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy) == doc);
    CHECK(nApplied == 0);
    CHECK(strWhy.contains(QStringLiteral("fr_FR")));
    QString strEnUs = strXml;   // 20261019 ZJH en_US 认作 en
    strEnUs.replace(QLatin1String("language=\"en\""), QLatin1String("language=\"en_US\""));
    CHECK(uiImportTs(doc, strEnUs, QStringLiteral("en"), &nApplied, &nUnmatched).vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    // 20261019 ZJH 评审 B-G7：前面合法、后面截断——整份不收（不写半截）、说原因
    const QString strCut = strXml.left(strXml.indexOf(QLatin1String("</context>")) + 3);
    strWhy.clear();
    CHECK(uiImportTs(doc, strCut, QStringLiteral("en"), &nApplied, &nUnmatched, &strWhy) == doc);
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(nApplied == 0);
    // 20261019 ZJH 只有空白的译文：不清已有的
    UiDoc docHas = doc;
    docHas.vecViews[0].mapNames.insert(QStringLiteral("en"), QStringLiteral("Old"));
    QString strBlank = uiExportTs(doc, QStringLiteral("en"));
    fill(strBlank, "view1//name", QStringLiteral("   "));
    CHECK(uiImportTs(docHas, strBlank, QStringLiteral("en"), &nApplied, &nUnmatched).vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Old"));
    // 20261019 ZJH 评审 A-M4：带 BOM 的 UTF-8 字节、<numerusform>
    QString strNum = uiExportTs(doc, QStringLiteral("en"));
    fill(strNum, "view1//name", QStringLiteral("<numerusform>Main</numerusform>"));
    const QByteArray baBom = QByteArray("\xEF\xBB\xBF") + strNum.toUtf8();
    CHECK(uiImportTs(doc, baBom, QStringLiteral("en"), &nApplied, &nUnmatched).vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Main"));
    CHECK(nApplied == 1);
    // 20261019 ZJH 特殊字往返：源文字与译文里的 & < > 由 XML 转义
    UiDoc docSp = doc;
    docSp.vecViews[0].vecWidgets[0].mapProps.insert(QStringLiteral("text"), QStringLiteral("A&B <x>"));
    UiWidget& wSp = docSp.vecViews[0].vecWidgets[0];
    wSp.mapProps = uiWithTranslation(wSp.mapProps, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("C&D <y>"));
    UiDoc docSpBare = docSp;
    docSpBare.vecViews[0].vecWidgets[0].mapProps.remove(QLatin1String(kUiI18nKey));
    CHECK(uiImportTs(docSpBare, uiExportTs(docSp, QStringLiteral("en")), QStringLiteral("en"), &nApplied, &nUnmatched) == docSp);
}
