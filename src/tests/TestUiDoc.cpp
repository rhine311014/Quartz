// 20261019 ZJH Q14a 操作员界面设计器的文档模型（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md R3 / R4 / R11 / R12）。
// 钉死的是四件事：① 旧布局（12 × 8 格的两套画面 / 09-14 的单份）换算成像素视图：一格 100 px、相邻各缩 2 px、贴边不缩（与旧网格显示差 1–2 px，见评审 C-1）；
// ② version 2 往返不丢东西，比本版新的种类与属性键原样写回；③ 读坏文件能修就修、修了什么说出来，不整视图回落；
// ④ 没被人改过的出厂随方案类型换、改过的不动。种类表的尺寸 / 单例 / 属性收拾也在这里钉（UiCatalog 是这四件事的地基）
#include <doctest/doctest.h>

#include "UiCatalog.h"
#include "UiDoc.h"
#include "UiI18n.h"   // 20261019 ZJH Q14g：视图名译文、控件译文

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <algorithm>   // 20261019 ZJH std::reverse（倒过来的先后也认出厂）
#include <cmath>       // 20261019 ZJH Q14e：std::nan（小数属性收拾）

using namespace quartz::ui;

namespace {

// 20261019 ZJH 按编号取视图里的控件矩形（没有返回空矩形——REQUIRE 前先判在不在）
QRect rectOf(const UiView& v, const char* szId) {
    const UiWidget* w = v.find(QLatin1String(szId));   // 20261019 ZJH 找控件
    return w ? w->rc : QRect();                         // 20261019 ZJH 返回它的设计矩形
}

// 20261019 ZJH 一套旧布局的 JSON（只写给出的几块；ScreenLayout::fromJson 会把出厂里有、这里没有的补成隐藏）
QJsonObject legacyScreen(const QJsonArray& arrPanels) {
    QJsonObject o;
    o.insert(QStringLiteral("cols"), kLayoutCols);
    o.insert(QStringLiteral("rows"), kLayoutRows);
    o.insert(QStringLiteral("panels"), arrPanels);
    return o;   // 20261019 ZJH 返回旧格式的一套
}

QJsonObject legacyPanel(const char* szId, int nCol, int nRow, int nColSpan, int nRowSpan, const QVariantMap& cfg = {}) {
    QJsonObject o;   // 20261019 ZJH 旧格式的一块
    o.insert(QStringLiteral("id"), QLatin1String(szId));
    o.insert(QStringLiteral("col"), nCol);
    o.insert(QStringLiteral("row"), nRow);
    o.insert(QStringLiteral("colSpan"), nColSpan);
    o.insert(QStringLiteral("rowSpan"), nRowSpan);
    o.insert(QStringLiteral("visible"), true);
    if (!cfg.isEmpty()) o.insert(QStringLiteral("config"), QJsonObject::fromVariantMap(cfg));
    return o;
}

QJsonObject v2Widget(const char* szId, const char* szKind, int nX, int nY, int nW, int nH, const QVariantMap& props = {}) {
    QJsonObject o;   // 20261019 ZJH version 2 的一个控件
    o.insert(QStringLiteral("id"), QLatin1String(szId));
    o.insert(QStringLiteral("kind"), QLatin1String(szKind));
    o.insert(QStringLiteral("x"), nX);
    o.insert(QStringLiteral("y"), nY);
    o.insert(QStringLiteral("w"), nW);
    o.insert(QStringLiteral("h"), nH);
    if (!props.isEmpty()) o.insert(QStringLiteral("props"), QJsonObject::fromVariantMap(props));
    return o;
}

QJsonObject v2Doc(const QJsonArray& arrViews, const QJsonObject& oRun = {}) {
    QJsonObject o;   // 20261019 ZJH version 2 的整份
    o.insert(QStringLiteral("version"), 2);
    o.insert(QStringLiteral("views"), arrViews);
    if (!oRun.isEmpty()) o.insert(QStringLiteral("runViews"), oRun);
    return o;
}

QJsonObject v2View(const char* szId, const char* szName, int nW, int nH, const QJsonArray& arrWidgets) {
    QJsonObject o;   // 20261019 ZJH version 2 的一个视图
    o.insert(QStringLiteral("id"), QLatin1String(szId));
    o.insert(QStringLiteral("name"), QString::fromUtf8(szName));
    o.insert(QStringLiteral("width"), nW);
    o.insert(QStringLiteral("height"), nH);
    o.insert(QStringLiteral("widgets"), arrWidgets);
    return o;
}

}   // namespace

TEST_CASE("Q14a UiCatalog: kinds have sane sizes, built-ins are singletons, image kinds are the two HALCON ones, categories in library order") {
    for (const UiKindSpec& k : uiKinds()) {
        INFO(k.strKind.toStdString());
        CHECK(k.szMin.width() >= 1);
        CHECK(k.szMin.height() >= 1);
        CHECK(k.szDefault.width() >= k.szMin.width());     // 20261019 ZJH 缺省不小于下限（插进来就违规不行）
        CHECK(k.szDefault.height() >= k.szMin.height());
        CHECK(k.szDefault.width() <= kUiDefaultViewW);     // 20261019 ZJH 缺省放得进缺省工作区
        CHECK(k.szDefault.height() <= kUiDefaultViewH);
        CHECK(k.bSingleton == (k.eCategory == UiCategory::Panels));   // 20261019 ZJH 运行面板一类全是单例，别的类全是实例
        CHECK(k.bImage == (k.strKind == QLatin1String(PanelId::kImage) || k.strKind == QLatin1String(PanelId::kView)));   // 20261019 ZJH 原生窗口只在这两种里
        CHECK(uiKindSpec(k.strKind) == &k);
        for (const UiPropSpec& p : k.vecProps) CHECK(uiPropSpec(k.strKind, QLatin1String(p.szKey)) == &p);
    }
    const UiKindSpec* pCpk = uiKindSpec(QStringLiteral("cpk"));   // 20261109 ZJH CPK 统计 P1：内建面板「CPK」
    REQUIRE(pCpk != nullptr);
    CHECK(pCpk->bSingleton);
    CHECK(uiKindTitle(QStringLiteral("cpk")) == QStringLiteral("CPK"));
    CHECK(uiKinds().size() == 35);   // 20261109 ZJH CPK 统计 P1：内建再加过程能力表（34 → 35）；20261102 ZJH 删 BV：内建少了对位面板（35 → 34）；20261022 ZJH 界面 P1-b 再加右栏页签（内建）；20261019 ZJH Q14g 再加语言选择；Q14f 再加滑动条 / 单选按钮组 / 文本框；Q14e 表格 / 函数图 / 图片框；Q14d 对话框按钮 / 选项卡视图；13 块内建 + 数值 / 正常异常 / 图像显示 / 标签 / 按钮 / 矩形 + Q14b 执行控制 / 执行状态 / 接管 + Q14c 数字调整框 / 复选框 / 组合框
    CHECK(uiKindSpec(QStringLiteral("gauge")) == nullptr);
    CHECK(uiKindTitle(QStringLiteral("gauge")) == QStringLiteral("gauge"));   // 20261019 ZJH 认不出：显示键本身
    // 20261019 ZJH Q14b 设计 R1：系统排第一（同 MERLIC），枚举值追加在末尾、顺序在 uiCategories 里另定
    CHECK(uiCategories() == QVector<UiCategory>{UiCategory::System, UiCategory::Panels, UiCategory::DataViz, UiCategory::Interact, UiCategory::ViewSelect, UiCategory::Style});   // 20261019 ZJH Q14d：视图选择在交互之后
    CHECK(uiCategoryTitle(UiCategory::ViewSelect) == QStringLiteral("视图选择"));
    CHECK(uiCategoryTitle(UiCategory::Panels) == QStringLiteral("运行面板"));
    CHECK(uiCategoryTitle(UiCategory::System) == QStringLiteral("系统"));
    CHECK(uiKindTitle(QLatin1String(PanelId::kIndicator)) == QStringLiteral("正常 / 异常"));   // 20261019 ZJH MERLIC 的叫法
    CHECK(uiKindTitle(QLatin1String(PanelId::kView)) == QStringLiteral("图像显示"));
}

TEST_CASE("Q14a UiCatalog: props are normalized by type and unknown keys survive") {
    const UiPropSpec* pFont = uiPropSpec(QStringLiteral("label"), QStringLiteral("fontPt"));
    REQUIRE(pFont);
    CHECK(uiNormalizeProp(*pFont, 200).toInt() == 72);        // 20261019 ZJH 钳到上限
    CHECK(uiNormalizeProp(*pFont, 1).toInt() == 6);           // 20261019 ZJH 钳到下限
    CHECK(uiNormalizeProp(*pFont, 9.6).toInt() == 10);        // 20261019 ZJH JSON 读回的 double 四舍五入
    CHECK(uiNormalizeProp(*pFont, QStringLiteral("14")).toInt() == 12);   // 20261019 ZJH 字符串不当数：取缺省
    const UiPropSpec* pBold = uiPropSpec(QStringLiteral("label"), QStringLiteral("bold"));
    REQUIRE(pBold);
    CHECK(uiNormalizeProp(*pBold, QStringLiteral("true")).toBool() == false);   // 20261019 ZJH 字符串不当布尔
    CHECK(uiNormalizeProp(*pBold, true).toBool() == true);
    const UiPropSpec* pColor = uiPropSpec(QStringLiteral("label"), QStringLiteral("color"));
    REQUIRE(pColor);
    CHECK(uiNormalizeProp(*pColor, QStringLiteral(" #ABCDEF ")).toString() == QStringLiteral("#abcdef"));   // 20261019 ZJH 去空白、统一小写
    CHECK(uiNormalizeProp(*pColor, QStringLiteral("red")).toString().isEmpty());    // 20261019 ZJH 不是 #rrggbb：跟主题
    CHECK(uiNormalizeProp(*pColor, QStringLiteral("#12345")).toString().isEmpty());
    const UiPropSpec* pAlign = uiPropSpec(QStringLiteral("label"), QStringLiteral("align"));
    REQUIRE(pAlign);
    CHECK(uiNormalizeProp(*pAlign, QStringLiteral("middle")).toString() == QStringLiteral("left"));   // 20261019 ZJH 不在枚举表里：缺省
    CHECK(uiNormalizeProp(*pAlign, QStringLiteral("right")).toString() == QStringLiteral("right"));
    CHECK(uiEnumTitle(*pAlign, 1) == QStringLiteral("居中"));
    CHECK(uiEnumTitle(*pAlign, 3).isEmpty());
    const UiPropSpec* pAction = uiPropSpec(QLatin1String(PanelId::kButton), QStringLiteral("action"));
    REQUIRE(pAction);
    CHECK(uiNormalizeProp(*pAction, QStringLiteral("explode")).toString() == QStringLiteral("toggleRun"));   // 20261019 ZJH 认不出的动作：缺省启停
    CHECK(uiNormalizeProp(*pAction, QStringLiteral("ackAlarms")).toString() == QStringLiteral("ackAlarms"));

    const QVariantMap mapIn{{QStringLiteral("text"), QStringLiteral("直径")}, {QStringLiteral("future"), 7}};
    const QVariantMap mapOut = uiNormalizeProps(QStringLiteral("label"), mapIn);
    CHECK(mapOut.value(QStringLiteral("text")).toString() == QStringLiteral("直径"));
    CHECK(mapOut.value(QStringLiteral("future")).toInt() == 7);            // 20261019 ZJH 规格外的键原样保留
    CHECK(mapOut.value(QStringLiteral("fontPt")).toInt() == 12);           // 20261019 ZJH 缺的补缺省
    CHECK(mapOut.value(QStringLiteral("align")).toString() == QStringLiteral("left"));
    CHECK(uiNormalizeProps(QStringLiteral("gauge"), mapIn) == mapIn);     // 20261019 ZJH 未知种类整份原样
    CHECK(uiDefaultProps(QLatin1String(PanelId::kVerdict)).isEmpty());    // 20261019 ZJH 内建面板没有种类属性
    CHECK(uiDefaultProps(QStringLiteral("label")).value(QStringLiteral("text")).toString() == QStringLiteral("标签"));
}

TEST_CASE("Q14b UiCatalog: run control, line state and take-over specs, defaults and normalization") {
    // 20261019 ZJH 执行控制：系统类、180 × 80 / 50 × 20、排列缺省水平、缺省显示运行一次、背景空（跟主题）
    const UiKindSpec* pRun = uiKindSpec(QStringLiteral("runControl"));
    REQUIRE(pRun);
    CHECK(pRun->eCategory == UiCategory::System);
    CHECK(pRun->szDefault == QSize(180, 80));
    CHECK(pRun->szMin == QSize(50, 20));
    CHECK_FALSE(pRun->bSingleton);
    CHECK_FALSE(pRun->bImage);
    CHECK_FALSE(pRun->bData);   // 20261019 ZJH 不评遮挡（设计 §3）
    const QVariantMap mapRun = uiDefaultProps(QStringLiteral("runControl"));
    CHECK(mapRun.value(QStringLiteral("layout")).toString() == QStringLiteral("horizontal"));
    CHECK(mapRun.value(QStringLiteral("showSingle")).toBool() == true);
    CHECK(mapRun.value(QStringLiteral("background")).toString().isEmpty());
    const UiPropSpec* pLayout = uiPropSpec(QStringLiteral("runControl"), QStringLiteral("layout"));
    REQUIRE(pLayout);
    CHECK(uiNormalizeProp(*pLayout, QStringLiteral("vertical")).toString() == QStringLiteral("vertical"));
    CHECK(uiNormalizeProp(*pLayout, QStringLiteral("diagonal")).toString() == QStringLiteral("horizontal"));   // 20261019 ZJH 不在表里：缺省水平
    CHECK(uiEnumTitle(*pLayout, 1) == QStringLiteral("垂直"));
    CHECK(uiKindTitle(QStringLiteral("runControl")) == QStringLiteral("执行控制"));
    CHECK(uiWidgetTitle(QStringLiteral("runControl"), mapRun) == QStringLiteral("执行控制"));   // 20261019 ZJH 没有绑定：只叫种类名

    // 20261019 ZJH 执行状态：系统类、180 × 55 / 60 × 40、MERLIC 的缺省色与字号、对齐缺省居中
    const UiKindSpec* pState = uiKindSpec(QStringLiteral("lineState"));
    REQUIRE(pState);
    CHECK(pState->eCategory == UiCategory::System);
    CHECK(pState->szDefault == QSize(180, 55));
    CHECK(pState->szMin == QSize(60, 40));
    const QVariantMap mapState = uiDefaultProps(QStringLiteral("lineState"));
    CHECK(mapState.value(QStringLiteral("textRunning")).toString().isEmpty());   // 20261019 ZJH 空 = 用状态字
    CHECK(mapState.value(QStringLiteral("textStopped")).toString().isEmpty());
    // 20261028 ZJH P3-e（审核 V8）：缺省色不再写死 MERLIC 的绿 / 灰，空 = 跟主题（运行 OK 色、停止面板色）
    CHECK(mapState.value(QStringLiteral("bgRunning")).toString().isEmpty());
    CHECK(mapState.value(QStringLiteral("bgStopped")).toString().isEmpty());
    CHECK(mapState.value(QStringLiteral("color")).toString().isEmpty());          // 20261019 ZJH 空 = 跟底色
    CHECK(mapState.value(QStringLiteral("fontPt")).toInt() == 20);
    CHECK(mapState.value(QStringLiteral("bold")).toBool() == false);
    CHECK(mapState.value(QStringLiteral("align")).toString() == QStringLiteral("center"));
    CHECK(mapState.value(QStringLiteral("valign")).toString() == QStringLiteral("center"));
    const UiPropSpec* pValign = uiPropSpec(QStringLiteral("lineState"), QStringLiteral("valign"));
    REQUIRE(pValign);
    CHECK(pValign->lstEnumKeys == QStringList{QStringLiteral("top"), QStringLiteral("center"), QStringLiteral("bottom")});
    CHECK(uiNormalizeProp(*pValign, QStringLiteral("bottom")).toString() == QStringLiteral("bottom"));
    CHECK(uiNormalizeProp(*pValign, QStringLiteral("middle")).toString() == QStringLiteral("center"));   // 20261019 ZJH 不在表里：缺省居中
    CHECK(uiEnumTitle(*pValign, 0) == QStringLiteral("靠上"));
    const UiPropSpec* pAlign = uiPropSpec(QStringLiteral("lineState"), QStringLiteral("align"));
    REQUIRE(pAlign);
    CHECK(uiNormalizeProp(*pAlign, QStringLiteral("top")).toString() == QStringLiteral("center"));   // 20261019 ZJH 垂直的键不算水平对齐
    const UiPropSpec* pBgRun = uiPropSpec(QStringLiteral("lineState"), QStringLiteral("bgRunning"));
    REQUIRE(pBgRun);
    CHECK(uiNormalizeProp(*pBgRun, QString()).toString().isEmpty());                                    // 20261019 ZJH 清空 = 跟主题（不回落成绿）
    CHECK(uiNormalizeProp(*pBgRun, QStringLiteral("green")).toString().isEmpty());   // 20261019 ZJH 写坏：取缺省（20261028 ZJH P3-e：缺省是空 = 跟主题）
    CHECK(uiNormalizeProp(*pBgRun, QVariant()).toString().isEmpty());               // 20261019 ZJH 缺键：取缺省（20261028 ZJH P3-e：同上）
    CHECK(uiNormalizeProp(*pBgRun, QStringLiteral("#008000")).toString() == QStringLiteral("#008000"));   // 20261028 ZJH P3-e：配了的颜色照存
    const UiPropSpec* pFont = uiPropSpec(QStringLiteral("lineState"), QStringLiteral("fontPt"));
    REQUIRE(pFont);
    CHECK(uiNormalizeProp(*pFont, 100).toInt() == 72);   // 20261019 ZJH 钳到上限
    CHECK(uiNormalizeProp(*pFont, 2).toInt() == 6);      // 20261019 ZJH 钳到下限

    // 20261019 ZJH 接管开关：交互类、80 × 40 / 40 × 20、MERLIC 的三个缺省色（20261028 ZJH P3-e：三个缺省色改成空 = 跟主题）
    const UiKindSpec* pTake = uiKindSpec(QStringLiteral("takeOver"));
    REQUIRE(pTake);
    CHECK(pTake->eCategory == UiCategory::Interact);
    CHECK(pTake->szDefault == QSize(80, 40));
    CHECK(pTake->szMin == QSize(40, 20));
    // 20261019 ZJH 评审 B-T12：三种都是普通的可多实例控件——不是单例、不是图像类、不是数据类（遮挡提示不评它们，设计 §3）
    for (const UiKindSpec* pK : {pRun, pState, pTake}) {
        INFO(pK->strKind.toStdString());
        CHECK_FALSE(pK->bSingleton);
        CHECK_FALSE(pK->bImage);
        CHECK_FALSE(pK->bData);
    }
    // 20261019 ZJH 评审 B-T12：对齐的显示名（水平靠左 / 居中 / 靠右，垂直靠上 / 居中 / 靠下）
    CHECK(uiEnumTitle(*pAlign, 0) == QStringLiteral("靠左"));
    CHECK(uiEnumTitle(*pAlign, 1) == QStringLiteral("居中"));
    CHECK(uiEnumTitle(*pAlign, 2) == QStringLiteral("靠右"));
    CHECK(uiEnumTitle(*pValign, 2) == QStringLiteral("靠下"));
    const QVariantMap mapTake = uiDefaultProps(QStringLiteral("takeOver"));
    CHECK(mapTake.value(QStringLiteral("bgOn")).toString().isEmpty());     // 20261028 ZJH P3-e：空 = 主题 OK 色
    CHECK(mapTake.value(QStringLiteral("bgOff")).toString().isEmpty());    // 20261028 ZJH P3-e：空 = 主题次要字色
    CHECK(mapTake.value(QStringLiteral("handle")).toString().isEmpty());   // 20261028 ZJH P3-e：空 = 彩底白字
    CHECK(uiKindTitle(QStringLiteral("takeOver")) == QStringLiteral("接管"));
}

TEST_CASE("Q14b UiCatalog: the button gains the golden patrol action and a patrol station; old buttons read the same") {
    const UiPropSpec* pAction = uiPropSpec(QLatin1String(PanelId::kButton), QStringLiteral("action"));
    REQUIRE(pAction);
    CHECK(uiNormalizeProp(*pAction, QStringLiteral("goldenPatrol")).toString() == QStringLiteral("goldenPatrol"));   // 20261019 ZJH 新动作认得
    const UiPropSpec* pStation = uiPropSpec(QLatin1String(PanelId::kButton), QStringLiteral("station"));
    REQUIRE(pStation);
    CHECK(pStation->eType == UiPropType::Station);
    CHECK(uiPropTitle(*pStation) == QStringLiteral("巡检工位"));   // 20261019 ZJH 写明只给巡检用
    CHECK(uiDefaultProps(QLatin1String(PanelId::kButton)).value(QStringLiteral("station")).toString().isEmpty());   // 20261019 ZJH 缺省空 = 第一个工位
    // 20261019 ZJH 旧文件里的按钮（只有动作与标题）：照读，补一个空的巡检工位，动作与标题不动
    const QVariantMap mapOld{{QStringLiteral("action"), QStringLiteral("ackAlarms")}, {QStringLiteral("label"), QStringLiteral("确认")}};
    const QVariantMap mapNorm = uiNormalizeProps(QLatin1String(PanelId::kButton), mapOld);
    CHECK(mapNorm.value(QStringLiteral("action")).toString() == QStringLiteral("ackAlarms"));
    CHECK(mapNorm.value(QStringLiteral("label")).toString() == QStringLiteral("确认"));
    CHECK(mapNorm.contains(QStringLiteral("station")));
    CHECK(mapNorm.value(QStringLiteral("station")).toString().isEmpty());
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kButton), {{QStringLiteral("action"), QStringLiteral("goldenPatrol")}, {QStringLiteral("station"), QStringLiteral("S1")}})
          == QStringLiteral("按钮 · 金标巡检"));   // 20261019 ZJH 按钮照旧按动作起名
    // 20261019 ZJH 新种类在文档里往返不丢属性
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("view1");
    v.strName = QStringLiteral("画面");
    QVariantMap mapRun = uiDefaultProps(QStringLiteral("runControl"));
    mapRun.insert(QStringLiteral("layout"), QStringLiteral("vertical"));
    mapRun.insert(QStringLiteral("showSingle"), false);
    v.vecWidgets << UiWidget{QStringLiteral("runControl#1"), QStringLiteral("runControl"), QRect(10, 10, 180, 80), mapRun};
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
    QString strErr;
    const UiDoc back = UiDoc::fromJson(doc.toJson(), &strErr);
    INFO(strErr.toStdString());
    REQUIRE(back.vecViews.size() == 1);
    const UiWidget* pW = back.vecViews.first().find(QStringLiteral("runControl#1"));
    REQUIRE(pW);
    CHECK(pW->strKind == QStringLiteral("runControl"));
    CHECK(pW->mapProps.value(QStringLiteral("layout")).toString() == QStringLiteral("vertical"));
    CHECK(pW->mapProps.value(QStringLiteral("showSingle")).toBool() == false);
}

TEST_CASE("Q14c UiCatalog: param spin, check and combo specs; label and indicator gain an expose; the expose prop is text-like; titles use the expose name") {
    struct KindRow { const char* szKind; QSize szDef; QSize szMin; const char* szTitle; };
    const KindRow rows[] = {
        {"paramSpin", QSize(200, 50), QSize(80, 40), "数字调整框"},   // 20261019 ZJH 同 MERLIC
        {"paramCheck", QSize(180, 40), QSize(32, 32), "复选框"},
        {"paramCombo", QSize(180, 50), QSize(80, 40), "组合框"},
    };
    for (const KindRow& r : rows) {
        const UiKindSpec* pK = uiKindSpec(QLatin1String(r.szKind));
        INFO(std::string(r.szKind));
        REQUIRE(pK);
        CHECK(pK->eCategory == UiCategory::Interact);
        CHECK(pK->szDefault == r.szDef);
        CHECK(pK->szMin == r.szMin);
        CHECK_FALSE(pK->bSingleton);
        CHECK_FALSE(pK->bImage);
        CHECK_FALSE(pK->bData);
        CHECK(uiKindTitle(QLatin1String(r.szKind)) == QString::fromUtf8(r.szTitle));
        const UiPropSpec* pExpose = uiPropSpec(QLatin1String(r.szKind), QStringLiteral("expose"));
        REQUIRE(pExpose);
        CHECK(pExpose->eType == UiPropType::Expose);
        CHECK(uiPropTitle(*pExpose) == QStringLiteral("开放项"));
        CHECK(uiPropGroupTitle(*pExpose) == QStringLiteral("绑定"));
        CHECK(uiDefaultProps(QLatin1String(r.szKind)).value(QStringLiteral("expose")).toString().isEmpty());   // 20261019 ZJH 缺省不连
    }
    const QVariantMap mapSpin = uiDefaultProps(QStringLiteral("paramSpin"));
    CHECK(mapSpin.value(QStringLiteral("decimals")).toInt() == 4);
    CHECK(mapSpin.value(QStringLiteral("fontPt")).toInt() == 14);
    CHECK(mapSpin.value(QStringLiteral("color")).toString().isEmpty());
    CHECK(mapSpin.value(QStringLiteral("background")).toString().isEmpty());
    const UiPropSpec* pDec = uiPropSpec(QStringLiteral("paramSpin"), QStringLiteral("decimals"));
    REQUIRE(pDec);
    CHECK(uiNormalizeProp(*pDec, 12).toInt() == 8);   // 20261019 ZJH 钳到 8
    CHECK(uiNormalizeProp(*pDec, -1).toInt() == 0);
    const QVariantMap mapCheck = uiDefaultProps(QStringLiteral("paramCheck"));
    CHECK(mapCheck.value(QStringLiteral("text")).toString().isEmpty());   // 20261019 ZJH 空 = 开放项名
    CHECK(mapCheck.value(QStringLiteral("fontPt")).toInt() == 12);
    const QVariantMap mapCombo = uiDefaultProps(QStringLiteral("paramCombo"));
    CHECK(mapCombo.value(QStringLiteral("items")).toString().isEmpty());   // 20261019 ZJH 空 = 参数的选项表
    CHECK(mapCombo.value(QStringLiteral("readOnly")).toBool() == false);
    CHECK(mapCombo.value(QStringLiteral("fontPt")).toInt() == 12);
    // 20261019 ZJH 标签加开放项与小数位数；灯加开放项（工位 / 结果键照旧）
    const QVariantMap mapLabel = uiDefaultProps(QStringLiteral("label"));
    CHECK(mapLabel.value(QStringLiteral("expose")).toString().isEmpty());
    CHECK(mapLabel.value(QStringLiteral("decimals")).toInt() == 3);
    CHECK(uiDefaultProps(QLatin1String(PanelId::kIndicator)).contains(QStringLiteral("expose")));
    CHECK(uiDefaultProps(QLatin1String(PanelId::kIndicator)).contains(QStringLiteral("station")));
    CHECK_FALSE(uiDefaultProps(QLatin1String(PanelId::kNumeric)).contains(QStringLiteral("expose")));   // 20261019 ZJH 数值不连（本段不做）
    // 20261019 ZJH 开放项属性同文字收拾：字符串原样（手填的名字也收）、不是字符串取缺省
    const UiPropSpec* pExpose = uiPropSpec(QStringLiteral("label"), QStringLiteral("expose"));
    REQUIRE(pExpose);
    CHECK(uiNormalizeProp(*pExpose, QStringLiteral(" 计数 ")).toString() == QStringLiteral(" 计数 "));
    CHECK(uiNormalizeProp(*pExpose, 7).toString().isEmpty());
    // 20261019 ZJH 老文件里的标签 / 灯（没有开放项）：照读，补空的开放项
    const QVariantMap mapOld = uiNormalizeProps(QStringLiteral("label"), {{QStringLiteral("text"), QStringLiteral("一号线")}});
    CHECK(mapOld.value(QStringLiteral("text")).toString() == QStringLiteral("一号线"));
    CHECK(mapOld.value(QStringLiteral("expose")).toString().isEmpty());
    // 20261019 ZJH 显示名：连了开放项用开放项名（标签连了不再用文字；灯有标题照旧用标题）
    CHECK(uiWidgetTitle(QStringLiteral("paramSpin"), {{QStringLiteral("expose"), QStringLiteral("计数")}}) == QStringLiteral("数字调整框 · 计数"));
    CHECK(uiWidgetTitle(QStringLiteral("paramSpin"), {}) == QStringLiteral("数字调整框"));
    CHECK(uiWidgetTitle(QStringLiteral("label"), {{QStringLiteral("text"), QStringLiteral("标签")}, {QStringLiteral("expose"), QStringLiteral("分数")}}) == QStringLiteral("标签 · 分数"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kIndicator), {{QStringLiteral("label"), QStringLiteral("好坏")}, {QStringLiteral("expose"), QStringLiteral("合格")}}) == QStringLiteral("正常 / 异常 · 好坏"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kIndicator), {{QStringLiteral("station"), QStringLiteral("S1")}, {QStringLiteral("expose"), QStringLiteral("合格")}}) == QStringLiteral("正常 / 异常 · 合格"));
}

TEST_CASE("Q14d UiCatalog: dialog button and tab view specs; View and ViewList props are normalized") {
    const UiKindSpec* pDlg = uiKindSpec(QStringLiteral("dialogButton"));
    REQUIRE(pDlg);
    CHECK(pDlg->eCategory == UiCategory::ViewSelect);
    CHECK(pDlg->szDefault == QSize(150, 50));
    CHECK(pDlg->szMin == QSize(20, 20));
    CHECK_FALSE(pDlg->bSingleton);
    CHECK_FALSE(pDlg->bData);
    const QVariantMap mapDlg = uiDefaultProps(QStringLiteral("dialogButton"));
    CHECK(mapDlg.value(QStringLiteral("text")).toString() == QStringLiteral("对话框"));
    CHECK(mapDlg.value(QStringLiteral("target")).toString().isEmpty());   // 20261019 ZJH 空 = 关闭本对话框
    CHECK(mapDlg.value(QStringLiteral("modal")).toBool() == true);
    CHECK(mapDlg.value(QStringLiteral("fontPt")).toInt() == 14);
    const UiPropSpec* pTarget = uiPropSpec(QStringLiteral("dialogButton"), QStringLiteral("target"));
    REQUIRE(pTarget);
    CHECK(pTarget->eType == UiPropType::View);
    CHECK(uiNormalizeProp(*pTarget, QStringLiteral("view2")).toString() == QStringLiteral("view2"));
    CHECK(uiNormalizeProp(*pTarget, 3).toString().isEmpty());
    CHECK(uiWidgetTitle(QStringLiteral("dialogButton"), mapDlg) == QStringLiteral("对话框按钮 · 对话框"));
    const UiKindSpec* pTab = uiKindSpec(QStringLiteral("tabView"));
    REQUIRE(pTab);
    CHECK(pTab->eCategory == UiCategory::ViewSelect);
    CHECK(pTab->szDefault == QSize(600, 400));
    CHECK(pTab->szMin == QSize(60, 20));
    const QVariantMap mapTab = uiDefaultProps(QStringLiteral("tabView"));
    CHECK(mapTab.value(QStringLiteral("views")).toStringList().isEmpty());
    CHECK(mapTab.value(QStringLiteral("fontPt")).toInt() == 12);
    CHECK(mapTab.value(QStringLiteral("activeColor")).toString().isEmpty());
    const UiPropSpec* pViews = uiPropSpec(QStringLiteral("tabView"), QStringLiteral("views"));
    REQUIRE(pViews);
    CHECK(pViews->eType == UiPropType::ViewList);
    // 20261019 ZJH 收拾：JSON 读回来是 QVariantList；去空白、去空、去重、丢非字符串，先后不动
    const QVariant vRaw = QVariantList{QStringLiteral(" view2 "), QString(), 7, QStringLiteral("view3"), QStringLiteral("view2")};
    CHECK(uiNormalizeProp(*pViews, vRaw).toStringList() == QStringList({QStringLiteral("view2"), QStringLiteral("view3")}));
    CHECK(uiNormalizeProp(*pViews, QStringLiteral("view2")).toStringList().isEmpty());   // 20261019 ZJH 不是列表：缺省
    // 20261019 ZJH 文档往返：视图清单写成 JSON 数组、读回来照样
    UiDoc doc;
    UiView v = doc.vecViews.first();
    QVariantMap mapT = uiDefaultProps(QStringLiteral("tabView"));
    mapT.insert(QStringLiteral("views"), QStringList({QStringLiteral("view2"), QStringLiteral("view1")}));
    v.vecWidgets = {UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(0, 0, 600, 400), mapT}};
    doc.vecViews[0] = v;
    QString strErr;
    const UiDoc back = UiDoc::fromJson(doc.toJson(), &strErr);
    INFO(strErr.toStdString());
    REQUIRE(back.vecViews.size() == doc.vecViews.size());
    const UiWidget* pW = back.vecViews.first().find(QStringLiteral("tabView#1"));
    REQUIRE(pW);
    CHECK(pW->mapProps.value(QStringLiteral("views")).toStringList() == QStringList({QStringLiteral("view2"), QStringLiteral("view1")}));
}

TEST_CASE("Q14d UiDoc: view access per role round-trips, defaults to write, repairs bad keys and a run view its role cannot access") {
    UiDoc doc = UiDoc::factoryDoc(false);   // 20261019 ZJH view1（操作员）、view2（工程师、管理员）
    for (const UiView& v : doc.vecViews) {
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) CHECK(v.access(r) == UiAccess::Write);   // 20261019 ZJH 缺省读写
    }
    doc.vecViews[1].arrAccess = {UiAccess::None, UiAccess::Read, UiAccess::Write};
    const QJsonObject js = doc.toJson();
    QString strErr;
    const UiDoc back = UiDoc::fromJson(js, &strErr);
    CHECK(strErr.isEmpty());
    CHECK(back == doc);
    CHECK(back.vecViews[1].access(Role::Operator) == UiAccess::None);
    CHECK(back.vecViews[1].access(Role::Engineer) == UiAccess::Read);
    CHECK(js.value(QStringLiteral("views")).toArray().at(1).toObject().value(QStringLiteral("access")).toObject().value(QStringLiteral("operator")).toString() == QStringLiteral("none"));
    // 20261019 ZJH 老文件（没有 access 键）：都读写、不说
    QJsonObject jsOld = js;
    QJsonArray arrViews = jsOld.value(QStringLiteral("views")).toArray();
    QJsonObject ov = arrViews.at(1).toObject();
    ov.remove(QStringLiteral("access"));
    arrViews[1] = ov;
    jsOld.insert(QStringLiteral("views"), arrViews);
    const UiDoc old = UiDoc::fromJson(jsOld, &strErr);
    CHECK(strErr.isEmpty());
    CHECK(old.vecViews[1].access(Role::Operator) == UiAccess::Write);
    // 20261019 ZJH 认不出的键：读写 + 说明
    QJsonObject oAcc = ov;
    oAcc.insert(QStringLiteral("access"), QJsonObject{{QStringLiteral("operator"), QStringLiteral("maybe")}});
    arrViews[1] = oAcc;
    jsOld.insert(QStringLiteral("views"), arrViews);
    const UiDoc bad = UiDoc::fromJson(jsOld, &strErr);
    CHECK(bad.vecViews[1].access(Role::Operator) == UiAccess::Write);
    CHECK(strErr.contains(QStringLiteral("认不出")));
    // 20261019 ZJH 运行视图对自己不能访问（手改文件）：改成读写 + 说明
    UiDoc lock = UiDoc::factoryDoc(false);
    lock.vecViews[0].arrAccess[0] = UiAccess::None;   // 20261019 ZJH 操作员的运行视图 view1
    const UiDoc fixed = UiDoc::fromJson(lock.toJson(), &strErr);
    CHECK(fixed.vecViews[0].access(Role::Operator) == UiAccess::Write);
    CHECK(strErr.contains(QStringLiteral("运行视图")));
    CHECK(uiAccessKey(UiAccess::Read) == QStringLiteral("read"));
    UiAccess a = UiAccess::None;
    CHECK(uiAccessFromKey(QStringLiteral("write"), &a));
    CHECK(a == UiAccess::Write);
    CHECK_FALSE(uiAccessFromKey(QStringLiteral("Write"), &a));
    CHECK(uiAccessTitle(UiAccess::None) == QStringLiteral("不能访问"));
}

TEST_CASE("Q14d UiDoc: tab pages skip missing, duplicate, own and inaccessible views; dialog buttons know close, missing, no access and open") {
    UiDoc doc = UiDoc::factoryDoc(false);   // 20261019 ZJH view1、view2
    UiView v3;
    v3.strId = QStringLiteral("view3");
    v3.strName = QStringLiteral("阈值");
    v3.arrAccess = {UiAccess::None, UiAccess::Read, UiAccess::Write};
    doc.vecViews << v3;
    const QStringList lstSel{QStringLiteral("view3"), QStringLiteral("nope"), QStringLiteral("view1"), QStringLiteral("view3"), QStringLiteral("view2")};
    CHECK(uiTabViews(doc, lstSel, Role::Admin, QStringLiteral("view1")) == QStringList({QStringLiteral("view3"), QStringLiteral("view2")}));
    CHECK(uiTabViews(doc, lstSel, Role::Operator, QStringLiteral("view1")) == QStringList({QStringLiteral("view2")}));   // 20261019 ZJH 操作员看不到 view3
    CHECK(uiTabViews(doc, lstSel, Role::Engineer, QString()) == QStringList({QStringLiteral("view3"), QStringLiteral("view1"), QStringLiteral("view2")}));
    CHECK(uiViewAccess(doc, QStringLiteral("nope"), Role::Admin) == UiAccess::None);
    CHECK(uiViewAccess(doc, QStringLiteral("view3"), Role::Engineer) == UiAccess::Read);

    UiDialogTarget t = uiDialogTargetOf(doc, QString(), Role::Admin, true);
    CHECK(t.bClose);
    CHECK(t.bEnabled);
    CHECK(t.strTip == QStringLiteral("关闭这个对话框"));
    t = uiDialogTargetOf(doc, QStringLiteral("  "), Role::Admin, false);
    CHECK(t.bClose);
    CHECK_FALSE(t.bEnabled);
    CHECK(t.strTip == QStringLiteral("这个按钮关闭它所在的对话框：放在主画面里不起作用"));
    t = uiDialogTargetOf(doc, QStringLiteral("nope"), Role::Admin, false);
    CHECK_FALSE(t.bEnabled);
    CHECK_FALSE(t.bClose);
    CHECK(t.strTip == QStringLiteral("找不到视图「nope」"));
    t = uiDialogTargetOf(doc, QStringLiteral("view3"), Role::Operator, false);
    CHECK_FALSE(t.bEnabled);
    CHECK(t.strTip == QStringLiteral("没有权限打开「阈值」"));
    t = uiDialogTargetOf(doc, QStringLiteral(" view3 "), Role::Engineer, true);   // 20261019 ZJH 只读也能开（看）
    CHECK(t.bEnabled);
    CHECK(t.strViewId == QStringLiteral("view3"));
    CHECK(t.strTip == QStringLiteral("打开「阈值」"));
}

TEST_CASE("Q14d UiDoc review: view ids with key separators get new ids; non-object or non-text access is noted; the fallback run view is made accessible") {
    QString strErr;
    for (const char* sz : {"a|b", "a/b", "a#1", "dlg:x"}) {   // 20261019 ZJH 运行画面的实例键按 | / # : 切（评审 A-M4）
        INFO(std::string(sz));
        UiDoc d = UiDoc::factoryDoc(false);
        d.vecViews[1].strId = QString::fromLatin1(sz);
        d.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
        const UiDoc back = UiDoc::fromJson(d.toJson(), &strErr);
        CHECK(back.vecViews[1].strId == QStringLiteral("view2"));
        CHECK(strErr.contains(QString::fromLatin1(sz)));
    }
    QJsonObject js = UiDoc::factoryDoc(false).toJson();
    QJsonArray arr = js.value(QStringLiteral("views")).toArray();
    QJsonObject ov = arr.at(1).toObject();
    ov.insert(QStringLiteral("access"), QStringLiteral("none"));   // 20261019 ZJH 不是对象
    arr[1] = ov;
    js.insert(QStringLiteral("views"), arr);
    UiDoc d2 = UiDoc::fromJson(js, &strErr);
    CHECK(d2.vecViews[1].access(Role::Operator) == UiAccess::Write);
    CHECK(strErr.contains(QStringLiteral("不是对象")));
    ov.insert(QStringLiteral("access"), QJsonObject{{QStringLiteral("engineer"), 3}});   // 20261019 ZJH 值不是文字
    arr[1] = ov;
    js.insert(QStringLiteral("views"), arr);
    d2 = UiDoc::fromJson(js, &strErr);
    CHECK(d2.vecViews[1].access(Role::Engineer) == UiAccess::Write);
    CHECK(strErr.contains(QStringLiteral("认不出")));
    // 20261019 ZJH 运行视图指向不存在的视图、退回的主视图对该角色又不能访问：主视图改成读写
    UiDoc lock = UiDoc::factoryDoc(false);
    lock.vecViews[0].arrAccess[1] = UiAccess::None;   // 20261019 ZJH 工程师不能访问主视图
    lock.arrRunViews[1] = QStringLiteral("gone");
    const UiDoc fixed = UiDoc::fromJson(lock.toJson(), &strErr);
    CHECK(fixed.runViewId(Role::Engineer) == QStringLiteral("view1"));
    CHECK(fixed.vecViews[0].access(Role::Engineer) == UiAccess::Write);
    CHECK(uiAccessTitle(UiAccess::Read) == QStringLiteral("只读"));
    CHECK(uiAccessTitle(UiAccess::Write) == QStringLiteral("读写"));
}

TEST_CASE("Q14d UiDoc review: hints for built-in panels in a view opened as a dialog or tab page, or read-only for a role") {
    UiDoc h;
    UiView a;
    a.strId = QStringLiteral("view1");
    a.strName = QStringLiteral("主");
    a.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 200, 40), uiDefaultProps(QStringLiteral("label"))};
    UiView b;
    b.strId = QStringLiteral("view2");
    b.strName = QStringLiteral("详情");
    b.vecWidgets << UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(0, 0, 300, 200), {}};
    h.vecViews = {a, b};
    CHECK(uiViewHints(h, QStringLiteral("view2")).isEmpty());   // 20261019 ZJH 有内建面板，但没人引用、没有只读
    CHECK(uiViewHints(h, QStringLiteral("view1")).isEmpty());   // 20261019 ZJH 没有内建面板
    h.vecViews[0].arrAccess[0] = UiAccess::Read;
    CHECK(uiViewHints(h, QStringLiteral("view1")).isEmpty());   // 20261019 ZJH 只读但没有内建面板：也不说
    h.vecViews[0].arrAccess[0] = UiAccess::Write;
    CHECK(uiViewHints(h, QStringLiteral("nope")).isEmpty());
    QVariantMap mBtn = uiDefaultProps(QStringLiteral("dialogButton"));
    mBtn.insert(QStringLiteral("target"), QStringLiteral(" view2 "));
    h.vecViews[0].vecWidgets << UiWidget{QStringLiteral("dialogButton#1"), QStringLiteral("dialogButton"), QRect(0, 100, 150, 50), mBtn};
    QStringList lst = uiViewHints(h, QStringLiteral("view2"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first() == QStringLiteral("「详情」在对话框 / 选项卡里打开时不显示内建面板（判定块）：内建面板只在主窗口"));
    h.vecViews[1].arrAccess[0] = UiAccess::Read;   // 20261019 ZJH 操作员只读
    lst = uiViewHints(h, QStringLiteral("view2"));
    REQUIRE(lst.size() == 2);
    CHECK(lst.at(1) == QStringLiteral("内建面板（判定块）不受只读限制：它们的改动入口按角色权限把关"));
    h.vecViews[0].vecWidgets.removeLast();   // 20261019 ZJH 去掉对话框按钮
    h.vecViews[1].arrAccess[0] = UiAccess::Write;
    QVariantMap mTab = uiDefaultProps(QStringLiteral("tabView"));
    mTab.insert(QStringLiteral("views"), QStringList{QStringLiteral("view2")});
    h.vecViews[1].vecWidgets << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(300, 0, 600, 400), mTab};
    CHECK(uiViewHints(h, QStringLiteral("view2")).isEmpty());   // 20261019 ZJH 自己的选项卡放自己：不展开、不算
    h.vecViews[0].vecWidgets << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(0, 100, 600, 400), mTab};
    CHECK(uiViewHints(h, QStringLiteral("view2")).size() == 1);   // 20261019 ZJH 别的视图的选项卡放它
}

TEST_CASE("Q14f UiCatalog: slider, radio group and text box specs in the interact category with MERLIC sizes and defaults") {
    const UiKindSpec* pSlider = uiKindSpec(QStringLiteral("paramSlider"));
    const UiKindSpec* pRadio = uiKindSpec(QStringLiteral("paramRadio"));
    const UiKindSpec* pText = uiKindSpec(QStringLiteral("paramText"));
    REQUIRE(pSlider);
    REQUIRE(pRadio);
    REQUIRE(pText);
    CHECK(pSlider->eCategory == UiCategory::Interact);
    CHECK(pRadio->eCategory == UiCategory::Interact);
    CHECK(pText->eCategory == UiCategory::Interact);
    CHECK(pSlider->szDefault == QSize(240, 28));
    CHECK(pSlider->szMin == QSize(40, 20));
    CHECK(pRadio->szDefault == QSize(200, 78));
    CHECK(pRadio->szMin == QSize(38, 38));
    CHECK(pText->szDefault == QSize(200, 40));
    CHECK(pText->szMin == QSize(30, 30));
    const QVariantMap mapR = uiDefaultProps(QStringLiteral("paramRadio"));
    CHECK(mapR.value(QStringLiteral("rowPx")).toInt() == 30);
    CHECK(mapR.value(QStringLiteral("gapPx")).toInt() == 10);
    CHECK(mapR.value(QStringLiteral("align")).toString() == QStringLiteral("left"));
    const QVariantMap mapT = uiDefaultProps(QStringLiteral("paramText"));
    CHECK(mapT.value(QStringLiteral("decimals")).toInt() == 4);
    CHECK(mapT.contains(QStringLiteral("activeBackground")));
    CHECK(uiDefaultProps(QStringLiteral("paramSlider")).contains(QStringLiteral("handleColor")));
    CHECK(uiKindTitle(QStringLiteral("paramRadio")) == QStringLiteral("单选按钮组"));
    // 20261019 ZJH 评审 B-G9 / D9：显示名、几个键；交互类里的先后同 MERLIC（单选组在滑动条前，文本框在后）
    CHECK(uiKindTitle(QStringLiteral("paramSlider")) == QStringLiteral("滑动条"));
    CHECK(uiKindTitle(QStringLiteral("paramText")) == QStringLiteral("文本框"));
    CHECK(uiDefaultProps(QStringLiteral("paramSlider")).contains(QStringLiteral("background")));
    CHECK(mapT.contains(QStringLiteral("background")));
    CHECK(mapT.value(QStringLiteral("fontPt")).toInt() == 12);
    CHECK(mapR.value(QStringLiteral("fontPt")).toInt() == 12);
    int nRadio = -1;   // 20261019 ZJH 种类表里的下标
    int nSlider = -1;
    int nText = -1;
    for (int i = 0; i < uiKinds().size(); ++i) {
        if (uiKinds().at(i).strKind == QLatin1String("paramRadio")) nRadio = i;
        if (uiKinds().at(i).strKind == QLatin1String("paramSlider")) nSlider = i;
        if (uiKinds().at(i).strKind == QLatin1String("paramText")) nText = i;
    }
    CHECK(nRadio >= 0);
    CHECK(nRadio < nSlider);
    CHECK(nSlider < nText);
}

TEST_CASE("Q14e UiCatalog: table, function plot and picture box specs; Real, Image and Cells props are normalized") {
    const UiKindSpec* pTable = uiKindSpec(QStringLiteral("table"));
    const UiKindSpec* pPlot = uiKindSpec(QStringLiteral("functionPlot"));
    const UiKindSpec* pPic = uiKindSpec(QStringLiteral("pictureBox"));
    REQUIRE(pTable);
    REQUIRE(pPlot);
    REQUIRE(pPic);
    CHECK(pTable->eCategory == UiCategory::DataViz);
    CHECK(pPlot->eCategory == UiCategory::DataViz);
    CHECK(pPic->eCategory == UiCategory::Style);   // 20261019 ZJH 同 MERLIC：图片框是样式类
    CHECK(pTable->szDefault == QSize(360, 100));
    CHECK(pTable->szMin == QSize(60, 20));
    CHECK(pPlot->szDefault == QSize(500, 250));
    CHECK(pPlot->szMin == QSize(280, 180));
    CHECK(pPic->szDefault == QSize(150, 150));
    CHECK(pPic->szMin == QSize(1, 1));
    CHECK(uiKindTitle(QStringLiteral("functionPlot")) == QStringLiteral("函数图"));
    const QVariantMap mapT = uiDefaultProps(QStringLiteral("table"));
    CHECK(mapT.value(QStringLiteral("rows")).toInt() == 2);
    CHECK(mapT.value(QStringLiteral("cols")).toInt() == 3);
    CHECK(mapT.value(QStringLiteral("decimals")).toInt() == 2);
    CHECK(mapT.value(QStringLiteral("header")).toBool());
    CHECK(mapT.value(QStringLiteral("align")).toString() == QStringLiteral("left"));
    CHECK(mapT.value(QStringLiteral("orientation")).toString() == QStringLiteral("horizontal"));
    CHECK(mapT.value(QStringLiteral("cells")).toList().isEmpty());
    const QVariantMap mapP = uiDefaultProps(QStringLiteral("functionPlot"));
    CHECK(mapP.value(QStringLiteral("source")).toString() == QStringLiteral("history"));
    CHECK(mapP.value(QStringLiteral("count")).toInt() == 100);
    CHECK(mapP.value(QStringLiteral("autoY")).toBool());
    CHECK_FALSE(mapP.value(QStringLiteral("limits")).toBool());
    CHECK(mapP.value(QStringLiteral("yMax")).toDouble() == 100.0);
    CHECK(uiDefaultProps(QStringLiteral("pictureBox")).value(QStringLiteral("fit")).toString() == QStringLiteral("keep"));
    // 20261019 ZJH Real：数才收、钳进范围、文字 / NaN 回缺省
    const UiPropSpec* pYMin = uiPropSpec(QStringLiteral("functionPlot"), QStringLiteral("yMin"));
    REQUIRE(pYMin);
    CHECK(pYMin->eType == UiPropType::Real);
    CHECK(uiNormalizeProp(*pYMin, 2.5).toDouble() == 2.5);
    CHECK(uiNormalizeProp(*pYMin, 7).toDouble() == 7.0);
    CHECK(uiNormalizeProp(*pYMin, 1e12).toDouble() == 1e9);
    CHECK(uiNormalizeProp(*pYMin, QStringLiteral("3")).toDouble() == 0.0);
    CHECK(uiNormalizeProp(*pYMin, std::nan("")).toDouble() == 0.0);
    CHECK(uiNormalizeProp(*pYMin, QVariant(static_cast<qlonglong>(7))).toDouble() == 7.0);   // 20261019 ZJH JSON 读回的整数是 qlonglong
    // 20261019 ZJH 评审 A-I5 / B-D1：函数图的标题——没有「/history」；有标题用标题、没有用第一条曲线
    QVariantMap mapPlot = uiDefaultProps(QStringLiteral("functionPlot"));
    CHECK(uiWidgetTitle(QStringLiteral("functionPlot"), mapPlot) == QStringLiteral("函数图"));
    mapPlot.insert(QStringLiteral("curve1"), QStringLiteral("分数"));
    CHECK(uiWidgetTitle(QStringLiteral("functionPlot"), mapPlot) == QStringLiteral("函数图 · 分数"));
    mapPlot.insert(QStringLiteral("title"), QStringLiteral("趋势"));
    CHECK(uiWidgetTitle(QStringLiteral("functionPlot"), mapPlot) == QStringLiteral("函数图 · 趋势"));
    // 20261019 ZJH Image：字符串、去空白、正斜杠
    const UiPropSpec* pImg = uiPropSpec(QStringLiteral("pictureBox"), QStringLiteral("image"));
    REQUIRE(pImg);
    CHECK(uiNormalizeProp(*pImg, QStringLiteral(" assets\\ui\\a.png ")).toString() == QStringLiteral("assets/ui/a.png"));
    CHECK(uiNormalizeProp(*pImg, 5).toString().isEmpty());
    // 20261019 ZJH Cells：按同一控件的行列丢出界的
    QVariantMap m;
    m.insert(QStringLiteral("rows"), 2);
    m.insert(QStringLiteral("cols"), 2);
    m.insert(QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 1}, {QStringLiteral("text"), QStringLiteral("a")}},
                                                   QVariantMap{{QStringLiteral("r"), 3}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("出界")}}});
    const QVariantMap mN = uiNormalizeProps(QStringLiteral("table"), m);
    CHECK(mN.value(QStringLiteral("cells")).toList().size() == 1);
    m.insert(QStringLiteral("cells"), QStringLiteral("不是列表"));
    CHECK(uiNormalizeProps(QStringLiteral("table"), m).value(QStringLiteral("cells")).toList().isEmpty());
    m.insert(QStringLiteral("rows"), 99);   // 20261019 ZJH 行数钳到 50
    CHECK(uiNormalizeProps(QStringLiteral("table"), m).value(QStringLiteral("rows")).toInt() == 50);
}

TEST_CASE("Q14e UiDoc: the view background image and offset round-trip, are omitted when unset, and the offset is clamped on load") {
    UiDoc doc = UiDoc::factoryDoc(false);
    CHECK(doc.toJson().value(QStringLiteral("views")).toArray().at(0).toObject().contains(QStringLiteral("backgroundImage")) == false);   // 20261019 ZJH 没设不写
    doc.vecViews[0].strBgImage = QStringLiteral("assets/ui/abc.png");
    doc.vecViews[0].ptBgOffset = QPoint(10, -20);
    QString strErr;
    const UiDoc back = UiDoc::fromJson(doc.toJson(), &strErr);
    CHECK(strErr.isEmpty());
    CHECK(back == doc);
    CHECK(back.vecViews[0].strBgImage == QStringLiteral("assets/ui/abc.png"));
    CHECK(back.vecViews[0].ptBgOffset == QPoint(10, -20));
    UiDoc zero = doc;   // 20261019 ZJH 评审 B-G20：偏移 (0, 0) 不写；反斜杠统一；负的超界钳
    zero.vecViews[0].ptBgOffset = QPoint(0, 0);
    CHECK_FALSE(zero.toJson().value(QStringLiteral("views")).toArray().at(0).toObject().contains(QStringLiteral("backgroundX")));
    QJsonObject jsSlash = doc.toJson();
    QJsonArray arrS = jsSlash.value(QStringLiteral("views")).toArray();
    QJsonObject ovS = arrS.at(0).toObject();
    ovS.insert(QStringLiteral("backgroundImage"), QStringLiteral(" assets\\ui\\b.png "));
    ovS.insert(QStringLiteral("backgroundY"), -999999);
    arrS[0] = ovS;
    jsSlash.insert(QStringLiteral("views"), arrS);
    const UiDoc slash = UiDoc::fromJson(jsSlash, &strErr);
    CHECK(slash.vecViews[0].strBgImage == QStringLiteral("assets/ui/b.png"));
    CHECK(slash.vecViews[0].ptBgOffset.y() == -kUiViewMaxH);
    UiDoc moved = doc;
    moved.vecViews[0].ptBgOffset = QPoint(999999, 0);
    const UiDoc fixed = UiDoc::fromJson(moved.toJson(), &strErr);
    CHECK(fixed.vecViews[0].ptBgOffset.x() == kUiViewMaxW);
    CHECK(strErr.contains(QStringLiteral("背景图偏移")));
    UiDoc other = doc;
    other.vecViews[0].strBgImage = QStringLiteral("assets/ui/x.png");
    CHECK_FALSE(other == doc);   // 20261019 ZJH 背景图也是内容（撤销判没变用它）
    other = doc;
    other.vecViews[0].ptBgOffset = QPoint(0, 0);
    CHECK_FALSE(other == doc);
}

TEST_CASE("Q14a UiCatalog: widget titles keep the old naming (kind and binding)") {
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kVerdict), {}) == QStringLiteral("判定块"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kNumeric), {}) == QStringLiteral("数值"));   // 20261019 ZJH 什么都没绑：只叫种类名
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kNumeric), {{QStringLiteral("station"), QStringLiteral("工位1")},
                                                          {QStringLiteral("source"), QStringLiteral("找圆.diameter")}})
          == QStringLiteral("数值 · 工位1/找圆.diameter"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kIndicator), {{QStringLiteral("station"), QStringLiteral("工位1")}}) == QStringLiteral("正常 / 异常 · 工位1"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kButton), {{QStringLiteral("action"), QStringLiteral("toggleRun")}}) == QStringLiteral("按钮 · 启动 / 停止"));
    CHECK(uiWidgetTitle(QStringLiteral("label"), {{QStringLiteral("text"), QStringLiteral("一号线")}}) == QStringLiteral("标签 · 一号线"));
    CHECK(uiWidgetTitle(QLatin1String(PanelId::kNumeric), {{QStringLiteral("label"), QStringLiteral("直径")},
                                                          {QStringLiteral("station"), QStringLiteral("工位1")}}) == QStringLiteral("数值 · 直径"));   // 20261019 ZJH 有标题用标题
    CHECK(uiWidgetTitle(QStringLiteral("gauge"), {}) == QStringLiteral("gauge"));
}

TEST_CASE("Q14a UiDoc: a legacy two-screen file becomes two views with pixel-exact rects and the same run views") {
    QJsonObject legacy;   // 20261019 ZJH M8-T3 的两套画面格式
    legacy.insert(QStringLiteral("version"), 1);
    // 20261104 ZJH P4：那时存下来的是带左栏的检测出厂（新出厂去掉了左栏，老文件不是它）
    legacy.insert(QStringLiteral("operator"), ScreenLayout::railFactoryLayout().toJson());
    const QVariantMap cfg{{QStringLiteral("station"), QStringLiteral("工位1")}, {QStringLiteral("source"), QStringLiteral("找圆.diameter")}};
    legacy.insert(QStringLiteral("engineer"), legacyScreen({legacyPanel("rail", 0, 0, 2, 8), legacyPanel("image", 2, 0, 7, 4),
                                                            legacyPanel("spc", 2, 4, 7, 4), legacyPanel("verdict", 9, 0, 3, 4),
                                                            legacyPanel("numeric#2", 9, 4, 3, 4, cfg)}));
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(legacy, &strErr);
    CHECK(strErr.contains(QStringLiteral("已换算成像素布局")));   // 20261019 ZJH 换算进日志
    REQUIRE(doc.vecViews.size() == 2);
    const UiView& op = doc.vecViews.at(0);
    const UiView& eng = doc.vecViews.at(1);
    CHECK(op.strId == QStringLiteral("view1"));
    CHECK(op.strName == QStringLiteral("操作员画面"));
    CHECK(eng.strId == QStringLiteral("view2"));
    CHECK(eng.strName == QStringLiteral("工程师画面"));
    CHECK(op.sz == QSize(1200, 800));
    // 20261019 ZJH 检测出厂：工位栏 0–1 列通高、画面 2–8 列通高、判定 9–11 列 0–1 行、检查项 2–5 行、模板状态 6–7 行；贴边不缩、相邻各缩 2 px
    CHECK(op.vecWidgets.size() == 5);   // 20261019 ZJH 隐藏的 8 块丢掉
    CHECK(rectOf(op, "rail") == QRect(0, 0, 198, 800));
    CHECK(rectOf(op, "image") == QRect(202, 0, 696, 800));
    CHECK(rectOf(op, "verdict") == QRect(902, 0, 298, 198));
    CHECK(rectOf(op, "checks") == QRect(902, 202, 298, 396));
    CHECK(rectOf(op, "sideTabs") == QRect(902, 602, 298, 198));   // 20261022 ZJH 界面 P1-b：右下由模板状态改成右栏页签（同一格）
    CHECK_FALSE(op.find(QStringLiteral("stats")));   // 20261019 ZJH 隐藏的统计不在
    CHECK(rectOf(eng, "image") == QRect(202, 0, 696, 398));
    CHECK(rectOf(eng, "spc") == QRect(202, 402, 696, 398));
    const UiWidget* pNum = eng.find(QStringLiteral("numeric#2"));
    REQUIRE(pNum);
    CHECK(pNum->strKind == QStringLiteral("numeric"));
    CHECK(pNum->rc == QRect(902, 402, 298, 398));
    CHECK(pNum->mapProps.value(QStringLiteral("station")).toString() == QStringLiteral("工位1"));   // 20261019 ZJH 绑定原样带过来
    CHECK(pNum->mapProps.value(QStringLiteral("source")).toString() == QStringLiteral("找圆.diameter"));
    CHECK(pNum->mapProps.contains(QStringLiteral("label")));   // 20261019 ZJH 规格里的键补齐
    // 20261019 ZJH 运行视图与旧 screenForRole 一致：操作员看第一套，工程师、管理员看第二套
    CHECK(doc.runViewId(Role::Operator) == QStringLiteral("view1"));
    CHECK(doc.runViewId(Role::Engineer) == QStringLiteral("view2"));
    CHECK(doc.runViewId(Role::Admin) == QStringLiteral("view2"));
    CHECK(&doc.runViewFor(Role::Admin) == &doc.vecViews.at(1));
}

TEST_CASE("Q14a UiDoc: the 09-14 single-screen file migrates to identical operator and engineer views") {
    ScreenLayout single = ScreenLayout::railFactoryLayout();   // 20261104 ZJH P4：09-14 的老文件带左栏（新出厂去掉了左栏）
    single.setVisible(QLatin1String(PanelId::kSideTabs), false);   // 20261019 ZJH 关掉一块：两视图都不该有它（20261022 ZJH 界面 P1-b：右下那块现在是右栏页签）
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(single.toJson(), &strErr);   // 20261019 ZJH 顶层直接是 panels
    REQUIRE(doc.vecViews.size() == 2);
    CHECK(doc.vecViews.at(0).vecWidgets == doc.vecViews.at(1).vecWidgets);
    CHECK_FALSE(doc.vecViews.at(0).find(QStringLiteral("sideTabs")));
    CHECK(doc.vecViews.at(0).vecWidgets.size() == 4);
}

TEST_CASE("Q14a UiDoc: version 2 round trip keeps views, widgets, props, z order, run views and grid") {
    UiDoc doc = UiDoc::factoryDoc(false);
    UiView extra;   // 20261019 ZJH 第三个视图：标签叠在矩形上（先矩形后标签 = 标签在上）
    extra.strId = doc.newViewId();
    extra.strName = QStringLiteral("检查页");
    extra.sz = QSize(1600, 900);
    extra.strBg = QStringLiteral("#112233");
    extra.vecWidgets << UiWidget{QStringLiteral("rect#1"), QStringLiteral("rect"), QRect(10, 10, 400, 200), uiDefaultProps(QStringLiteral("rect"))};
    QVariantMap mapLabel = uiDefaultProps(QStringLiteral("label"));
    mapLabel.insert(QStringLiteral("text"), QStringLiteral("一号线"));
    mapLabel.insert(QStringLiteral("bold"), true);
    extra.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(20, 20, 200, 40), mapLabel};
    doc.vecViews << extra;
    doc.setRunView(Role::Admin, extra.strId);
    doc.grid = UiGrid{20, false, true};
    CHECK(extra.strId == QStringLiteral("view3"));

    const QJsonObject js = doc.toJson();
    CHECK(js.value(QStringLiteral("version")).toInt() == 2);
    QString strErr;
    const UiDoc back = UiDoc::fromJson(QJsonDocument::fromJson(QJsonDocument(js).toJson()).object(), &strErr);   // 20261019 ZJH 过一遍文本（数字变 double）
    CHECK(strErr.isEmpty());   // 20261019 ZJH 合法文件：一处不修
    CHECK(back == doc);
    CHECK(back.vecViews.at(2).vecWidgets.at(1).strId == QStringLiteral("label#1"));   // 20261019 ZJH Z 顺序（先后）原样
    CHECK(back.runViewId(Role::Admin) == QStringLiteral("view3"));
}

TEST_CASE("Q14a UiDoc: reading version 2 repairs out-of-bounds, zero-size, duplicate and kindless widgets and says what it fixed") {
    const QJsonArray arrWidgets{
        v2Widget("verdict", "verdict", 0, 0, 300, 200),
        v2Widget("verdict", "verdict", 300, 0, 300, 200),     // 20261019 ZJH 单例重复：丢后来那个
        v2Widget("numeric#1", "numeric", 0, 300, 200, 100),
        v2Widget("numeric#1", "numeric", 0, 400, 200, 100),   // 20261019 ZJH 编号重复：丢后来那个
        v2Widget("rect#1", "rect", 1150, 790, 100, 100),      // 20261019 ZJH 越界：夹回 (1100, 700)
        v2Widget("numeric#3", "numeric", 1100, 0, 0, 0),      // 20261019 ZJH 零尺寸：取缺省 300 × 200 再夹回
        v2Widget("x", "", 0, 0, 10, 10),                      // 20261019 ZJH 没种类：丢掉
        v2Widget("foo", "checks", 0, 600, 300, 100),          // 20261019 ZJH 单例编号对不上：改成 checks
        v2Widget("", "label", 500, 500, 100, 30),             // 20261019 ZJH 实例没编号：补 label#1
        v2Widget("rect#9", "rect", -50, -50, 5000, 5000)};    // 20261019 ZJH 比工作区还大：缩到工作区
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(v2Doc({v2View("view1", "主", 1200, 800, arrWidgets)}), &strErr);
    REQUIRE(doc.vecViews.size() == 1);
    const UiView& v = doc.vecViews.at(0);
    CHECK(v.vecWidgets.size() == 7);
    CHECK(rectOf(v, "verdict") == QRect(0, 0, 300, 200));           // 20261019 ZJH 先来的那个留下
    CHECK(rectOf(v, "numeric#1") == QRect(0, 300, 200, 100));
    CHECK(rectOf(v, "rect#1") == QRect(1100, 700, 100, 100));
    CHECK(rectOf(v, "numeric#3") == QRect(900, 0, 300, 200));
    CHECK(rectOf(v, "checks") == QRect(0, 600, 300, 100));
    CHECK_FALSE(v.find(QStringLiteral("foo")));
    CHECK(rectOf(v, "label#1") == QRect(500, 500, 100, 30));
    CHECK(rectOf(v, "rect#9") == QRect(0, 0, 1200, 800));
    for (const char* szWhat : {"出现了不止一次", "超出工作区", "尺寸 0 × 0 不合", "没写种类", "改成「checks」", "补成「label#1」"}) {
        INFO(szWhat);
        CHECK(strErr.contains(QString::fromUtf8(szWhat)));   // 20261019 ZJH 每一处修都说出来
    }
}

TEST_CASE("Q14a UiDoc: bad run views fall back to the main view, view ids and sizes are fixed, no views means factory") {
    QJsonObject oRun;
    oRun.insert(QStringLiteral("operator"), QStringLiteral("nope"));   // 20261019 ZJH 指空了：改主视图并说
    oRun.insert(QStringLiteral("admin"), QStringLiteral("view1"));     // 20261019 ZJH 合法；工程师没写：静默退主视图
    QJsonObject vBad = v2View("view1", "B", 0, 0, {});                 // 20261019 ZJH 编号重复 + 尺寸没写
    vBad.insert(QStringLiteral("background"), QStringLiteral("blue"));
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(v2Doc({v2View("view1", "A", 100, 9000, {}), vBad, v2View("view7", "", 1200, 800, {})}, oRun), &strErr);
    REQUIRE(doc.vecViews.size() == 3);
    CHECK(doc.vecViews.at(0).sz == QSize(kUiViewMinW, kUiViewMaxH));       // 20261019 ZJH 写了但越界：钳进范围
    CHECK(doc.vecViews.at(1).strId == QStringLiteral("view8"));             // 20261019 ZJH 重复的换新号（最大 + 1，不与 view7 撞）
    CHECK(doc.vecViews.at(1).sz == QSize(kUiDefaultViewW, kUiDefaultViewH));   // 20261019 ZJH 没写：缺省
    CHECK(doc.vecViews.at(1).strBg.isEmpty());                              // 20261019 ZJH 不认得的颜色：跟主题
    CHECK(doc.vecViews.at(2).strName == QStringLiteral("视图 3"));           // 20261019 ZJH 没名字：视图 N
    CHECK(doc.runViewId(Role::Operator) == QStringLiteral("view1"));
    CHECK(doc.runViewId(Role::Engineer) == QStringLiteral("view1"));
    CHECK(doc.runViewId(Role::Admin) == QStringLiteral("view1"));
    CHECK(strErr.contains(QStringLiteral("运行视图「nope」不存在")));
    CHECK(doc.toJson().value(QStringLiteral("runViews")).toObject().value(QStringLiteral("operator")).toString() == QStringLiteral("view1"));   // 20261019 ZJH 存下来的就是改过的（变异 D23）
    CHECK_FALSE(strErr.contains(QStringLiteral("工程师的运行视图")));   // 20261019 ZJH 没写的不报
    CHECK(strErr.contains(QStringLiteral("改成「view8」")));

    QString strErr2;
    CHECK(UiDoc::fromJson(v2Doc({}), &strErr2) == UiDoc());   // 20261019 ZJH 一个视图都没有：整份出厂
    CHECK(strErr2.contains(QStringLiteral("回落出厂")));
    QJsonObject oGrid;
    oGrid.insert(QStringLiteral("size"), 1000);
    QJsonObject withGrid = v2Doc({v2View("view1", "A", 1200, 800, {})});
    withGrid.insert(QStringLiteral("grid"), oGrid);
    CHECK(UiDoc::fromJson(withGrid).grid.nSize == kUiGridMax);   // 20261019 ZJH 网格钳进范围
}

TEST_CASE("Q14a UiDoc: hand-edited fractional numbers are rounded, non-numbers and huge values take the default") {
    QJsonObject w1 = v2Widget("rect#1", "rect", 0, 0, 0, 0);
    w1.insert(QStringLiteral("x"), 10.5);   // 20261019 ZJH 小数：四舍五入成 11（toInt 会给 0）
    w1.insert(QStringLiteral("y"), 20.4);   // 20261019 ZJH 小数：20
    w1.insert(QStringLiteral("w"), 99.6);   // 20261019 ZJH 小数：100
    w1.insert(QStringLiteral("h"), 40.5);   // 20261019 ZJH 小数：41
    QJsonObject w2 = v2Widget("rect#2", "rect", 0, 300, 50, 0);
    w2.insert(QStringLiteral("x"), 1e300);                  // 20261019 ZJH 大得离谱：取 0（不让 qRound 溢出）
    w2.insert(QStringLiteral("h"), QStringLiteral("40"));   // 20261019 ZJH 写成字符串：不当数读，取 0 → 修复时整个取种类缺省尺寸
    QJsonObject v = v2View("view1", "A", 0, 0, {w1, w2});
    v.insert(QStringLiteral("width"), 1000.4);   // 20261019 ZJH 工作区宽 1000
    v.insert(QStringLiteral("height"), 700.6);   // 20261019 ZJH 工作区高 701
    QJsonObject js = v2Doc({v});
    QJsonObject oGrid;
    oGrid.insert(QStringLiteral("size"), 12.5);   // 20261019 ZJH 网格大小小数：13（四舍五入远离 0）
    js.insert(QStringLiteral("grid"), oGrid);
    const UiDoc doc = UiDoc::fromJson(js);
    REQUIRE(doc.vecViews.size() == 1);
    const UiView& view = doc.vecViews.at(0);
    CHECK(view.sz == QSize(1000, 701));
    CHECK(rectOf(view, "rect#1") == QRect(11, 20, 100, 41));
    const UiKindSpec* pSpec = uiKindSpec(QStringLiteral("rect"));
    REQUIRE(pSpec);
    CHECK(rectOf(view, "rect#2") == QRect(QPoint(0, 300), pSpec->szDefault));   // 20261019 ZJH 字符串不当数读
    CHECK(doc.grid.nSize == 13);
}

TEST_CASE("Q14a UiDoc: unknown kinds and unknown prop keys survive a round trip; a newer version is read as version 2") {
    const QVariantMap mapGauge{{QStringLiteral("needle"), 3}};
    const QVariantMap mapLabel{{QStringLiteral("text"), QStringLiteral("x")}, {QStringLiteral("future"), QStringLiteral("y")}};
    QJsonObject js = v2Doc({v2View("view1", "A", 1200, 800, {v2Widget("gauge#1", "gauge", 10, 10, 50, 50, mapGauge),
                                                             v2Widget("label#1", "label", 100, 10, 50, 20, mapLabel)})});
    js.insert(QStringLiteral("version"), 3);
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(js, &strErr);
    CHECK(strErr.contains(QStringLiteral("version 3")));
    REQUIRE(doc.vecViews.at(0).vecWidgets.size() == 2);
    CHECK(doc.vecViews.at(0).vecWidgets.at(0).mapProps == mapGauge);   // 20261019 ZJH 未知种类的属性整份原样
    CHECK(doc.vecViews.at(0).vecWidgets.at(1).mapProps.value(QStringLiteral("future")).toString() == QStringLiteral("y"));
    QString strErr2;
    CHECK(UiDoc::fromJson(doc.toJson(), &strErr2) == doc);   // 20261019 ZJH 写回去再读一样
    CHECK(strErr2.isEmpty());
}

// 20261102 ZJH 决定 U2（删 BV）：对位面板 "align" 退役。存过它的画面文档（version 2）与旧两套画面（version 1）读回来都静默丢掉——
// 不当认不出的种类留着（设计页会显示原始键 "align"）、不记修复说明、不回落出厂；其余控件原样
TEST_CASE("U2 UiDoc: a retired align panel in a saved doc is dropped silently, other widgets stay, no repair note") {
    CHECK(uiKindSpec(QStringLiteral("align")) == nullptr);   // 20261102 ZJH 种类表里没有它了
    const QVariantMap mapLabel{{QStringLiteral("text"), QStringLiteral("x")}};   // 20261102 ZJH 标签的属性
    // 20261102 ZJH version 2：对位面板与工位画面、标签并排（与标签部分重叠也无所谓——像素布局允许重叠）
    const QJsonObject js = v2Doc({v2View("view1", "A", 1200, 800, {v2Widget("image", "image", 0, 0, 600, 500),
                                                                    v2Widget("align", "align", 900, 600, 300, 200),
                                                                    v2Widget("label#1", "label", 950, 650, 50, 20, mapLabel)})});
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(js, &strErr);
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());   // 20261102 ZJH 静默：不记说明
    REQUIRE(doc.vecViews.size() == 1);
    const UiView& v = doc.vecViews.at(0);
    CHECK(v.find(QStringLiteral("align")) == nullptr);       // 20261102 ZJH 丢掉了
    for (const UiWidget& w : v.vecWidgets) CHECK_MESSAGE(w.strKind != QStringLiteral("align"), w.strId.toStdString());   // 20261102 ZJH 换了编号也不留
    REQUIRE(v.vecWidgets.size() == 2);                       // 20261102 ZJH 其余两个都在
    CHECK(rectOf(v, "image") == QRect(0, 0, 600, 500));      // 20261102 ZJH 工位画面原样
    CHECK(rectOf(v, "label#1") == QRect(950, 650, 50, 20));  // 20261102 ZJH 标签原样
    CHECK_FALSE(doc.toJson().value(QStringLiteral("views")).toArray().at(0).toObject().value(QStringLiteral("widgets")).toArray().isEmpty());   // 20261102 ZJH 写回去还有控件
    QString strErr2;
    CHECK(UiDoc::fromJson(doc.toJson(), &strErr2) == doc);   // 20261102 ZJH 存一次再读一样（对位面板不会再回来）
    CHECK(strErr2.isEmpty());
    // 20261102 ZJH version 1（旧两套画面）：上屏的对位面板压在检查项上——静默丢掉，这一套不回落出厂
    QJsonObject legacy;
    legacy.insert(QStringLiteral("version"), 1);
    legacy.insert(QStringLiteral("operator"), legacyScreen({legacyPanel("image", 0, 0, 9, 8), legacyPanel("checks", 9, 0, 3, 8), legacyPanel("align", 9, 6, 3, 2)}));
    QString strErr3;
    const UiDoc docLegacy = UiDoc::fromJson(legacy, &strErr3);
    CHECK_FALSE(strErr3.contains(QStringLiteral("align")));     // 20261102 ZJH 说明里不提它
    CHECK_FALSE(strErr3.contains(QStringLiteral("出厂")));      // 20261102 ZJH 没有因为它回落出厂
    REQUIRE(docLegacy.vecViews.size() == 2);
    for (const UiView& vL : docLegacy.vecViews) {               // 20261102 ZJH 两个视图（工程师那套取操作员那套）
        CHECK(vL.find(QStringLiteral("align")) == nullptr);     // 20261102 ZJH 没有对位面板
        CHECK(rectOf(vL, "checks") == QRect(902, 0, 298, 800)); // 20261102 ZJH 检查项是用户摆的整条右栏（9–12 列、通高；左边与邻居各缩 2 px）
    }
}

TEST_CASE("Q14a UiDoc: factory docs are the old factory layouts converted; the default doc is the inspection factory") {
    const UiDoc insp = UiDoc::factoryDoc(false);
    const UiDoc asmDoc = UiDoc::factoryDoc(true);
    CHECK(UiDoc() == insp);
    REQUIRE(insp.vecViews.size() == 2);
    CHECK(insp.vecViews.at(0).vecWidgets == uiViewFromLegacy(ScreenLayout::defaultLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets);
    CHECK(insp.vecViews.at(0).vecWidgets == insp.vecViews.at(1).vecWidgets);   // 20261019 ZJH 两个视图出厂一样（同旧两套）
    // 20261104 ZJH P4（原型对照块 13）：检测出厂没有左栏工位节点栏，画面 0–8 列通高（贴左缘不缩、右边与判定块各缩 2 px），右栏不变
    for (const UiView& v : insp.vecViews) {   // 20261104 ZJH 操作员 / 工程师两个视图都是
        CHECK_FALSE(v.find(QStringLiteral("rail")));
        CHECK(rectOf(v, "image") == QRect(0, 0, 898, 800));
        CHECK(rectOf(v, "verdict") == QRect(902, 0, 298, 198));
        CHECK(rectOf(v, "checks") == QRect(902, 202, 298, 396));
        CHECK(rectOf(v, "sideTabs") == QRect(902, 602, 298, 198));
        CHECK(v.vecWidgets.size() == 4);   // 20261104 ZJH 画面、判定块、检查项、右栏页签
    }
    REQUIRE(asmDoc.vecViews.size() == 2);
    const UiView& a = asmDoc.vecViews.at(0);
    // 20261102 ZJH 第 1 刀 A9：看板让出右栏下 2 行给页签（原 800 高占满右栏）
    CHECK(rectOf(a, "asmBoard") == QRect(902, 0, 298, 598));   // 20261019 ZJH 看板占满右栏
    CHECK(rectOf(a, "sideTabs") == QRect(902, 602, 298, 198)); // 20261102 ZJH 页签与检测出厂同一格
    CHECK_FALSE(a.find(QStringLiteral("verdict")));
    CHECK_FALSE(a.find(QStringLiteral("checks")));
    CHECK(rectOf(a, "image") == QRect(202, 0, 696, 800));
    CHECK(rectOf(a, "rail") == QRect(0, 0, 198, 800));   // 20261104 ZJH P4：装配出厂左栏照旧（装配工位在生产网格里没有格子，只能从左栏选）
}

TEST_CASE("Q14a UiDoc: untouched factory views follow the solution type, edited views stay, widget order does not matter") {
    const UiDoc insp = UiDoc::factoryDoc(false);
    const UiDoc asmDoc = UiDoc::factoryDoc(true);
    CHECK(adaptUiDocToSolution(insp, true) == asmDoc);    // 20261019 ZJH 检测出厂 + 有装配工位 → 装配出厂
    // 20261019 ZJH 反过来。20261104 ZJH P4 评审修复第 1 条：装配出厂两代共用，看文档的出厂代号——出厂文档（本版这一代）换回没有左栏的新出厂
    CHECK(adaptUiDocToSolution(asmDoc, false) == insp);
    // 20261104 ZJH 老代号（11-04 之前存的）的装配出厂：属于带左栏那一代——换成带左栏的检测出厂（视图编号、名字、运行视图同出厂）
    UiDoc asmOld = asmDoc;
    asmOld.nFactoryGen = kUiFactoryGenRail;
    UiDoc inspRail = insp;
    inspRail.nFactoryGen = kUiFactoryGenRail;   // 20261104 ZJH 适配不改代号
    for (UiView& v : inspRail.vecViews) v.vecWidgets = uiViewFromLegacy(ScreenLayout::railFactoryLayout(), v.strId, v.strName).vecWidgets;
    CHECK(adaptUiDocToSolution(asmOld, false) == inspRail);
    CHECK(adaptUiDocToSolution(insp, false) == insp);     // 20261019 ZJH 类型没变：不动

    LayoutSet legacySet;   // 20261019 ZJH Q3 之前的检测出厂（统计可见）也认作没改过
    legacySet.setLayout(Screen::Operator, legacyInspectionFactoryLayout());
    legacySet.setLayout(Screen::Engineer, legacyInspectionFactoryLayout());
    const UiDoc legacy = UiDoc::fromLegacy(legacySet);
    CHECK(legacy.vecViews.at(0).find(QStringLiteral("stats")));
    // 20261104 ZJH P4：Q3 之前的老出厂是存过的布局（带左栏），换成带左栏的检测出厂（11-04 之前它就是换成这一屏），不换成新出厂
    const QVector<UiWidget> vecRail = uiViewFromLegacy(ScreenLayout::railFactoryLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets;
    CHECK(adaptUiDocToSolution(legacy, false).vecViews.at(0).vecWidgets == vecRail);

    UiDoc edited = insp;   // 20261019 ZJH 第一个视图挪过一块：留着；第二个视图没动：跟着换
    edited.vecViews[0].vecWidgets[0].rc.translate(10, 0);
    const UiDoc out = adaptUiDocToSolution(edited, true);
    CHECK(out.vecViews.at(0) == edited.vecViews.at(0));
    CHECK(out.vecViews.at(1).vecWidgets == asmDoc.vecViews.at(1).vecWidgets);

    UiDoc reversed = insp;   // 20261019 ZJH 先后倒过来（Z 顺序不同）也认出厂
    std::reverse(reversed.vecViews[0].vecWidgets.begin(), reversed.vecViews[0].vecWidgets.end());
    CHECK(adaptUiDocToSolution(reversed, true).vecViews.at(0).vecWidgets == asmDoc.vecViews.at(0).vecWidgets);
}

// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4「已存过的布局不动」）：
// 出厂分两代——新一代只有不带左栏的检测出厂（没存过布局的走它）；带左栏一代是 11-04 之前的各套出厂与装配出厂（存过的布局都是这一代）。
// 没被人改过的出厂照旧随方案类型换，但只在自己那一代里换：存过的带左栏的那屏换来换去都带左栏，没存过的才是新样子
TEST_CASE("P4 adapt: untouched factory views follow the solution type within their generation - saved rail layouts keep the rail, only the unsaved factory is new") {
    const auto viewOf = [](const ScreenLayout& l) { return uiViewFromLegacy(l, QStringLiteral("t"), QStringLiteral("t")).vecWidgets; };   // 20261104 ZJH 一套旧布局的控件表
    const QVector<UiWidget> vecNew = viewOf(ScreenLayout::defaultLayout());           // 20261104 ZJH 新检测出厂（不带左栏）
    const QVector<UiWidget> vecRail = viewOf(ScreenLayout::railFactoryLayout());      // 20261104 ZJH 带左栏的检测出厂（11-04 之前）
    const QVector<UiWidget> vecAsm = viewOf(ScreenLayout::defaultAssemblyLayout());   // 20261104 ZJH 装配出厂（带左栏）
    REQUIRE(vecNew != vecRail);   // 20261104 ZJH 两代确实不一样
    // 20261104 ZJH 两个视图都是这一套的文档；nGen = 文档的出厂代号（P4 评审修复第 1 条：缺省按 11-04 之前存的老文件）
    const auto docOf = [](const QVector<UiWidget>& vec, int nGen) {
        UiDoc d;
        d.nFactoryGen = nGen;
        for (UiView& v : d.vecViews) v.vecWidgets = vec;
        return d;
    };
    // 20261104 ZJH 适配后第一个视图
    const auto firstAfter = [&docOf](const QVector<UiWidget>& vec, bool bAsm, int nGen = kUiFactoryGenRail) { return adaptUiDocToSolution(docOf(vec, nGen), bAsm).vecViews.at(0).vecWidgets; };
    // 20261104 ZJH 新一代：检测 ↔ 装配（新检测出厂不论文档代号都是新一代：它只在 11-04 起才有）
    for (int nGen : {kUiFactoryGenRail, kUiFactoryGenNoRail}) {
        CHECK(firstAfter(vecNew, false, nGen) == vecNew);
        CHECK(firstAfter(vecNew, true, nGen) == vecAsm);
    }
    // 20261104 ZJH 带左栏一代：存过的老检测出厂在检测方案里原样（左栏还在），有装配工位换装配出厂
    CHECK(firstAfter(vecRail, false) == vecRail);
    CHECK(firstAfter(vecRail, true) == vecAsm);
    // 20261104 ZJH 装配出厂（带左栏）在老文件里回到检测方案：换成带左栏的检测出厂（它属于带左栏这一代，不换成没有左栏的新出厂）
    CHECK(firstAfter(vecAsm, false) == vecRail);
    CHECK(firstAfter(vecAsm, true) == vecAsm);
    // 20261104 ZJH P4 评审修复第 1 条：新代号文档里的装配出厂属于新一代——回检测方案换成没有左栏的新出厂
    CHECK(firstAfter(vecAsm, false, kUiFactoryGenNoRail) == vecNew);
    CHECK(firstAfter(vecAsm, true, kUiFactoryGenNoRail) == vecAsm);
    // 20261104 ZJH 新代号文档里有人把左栏放回、正好摆成带左栏的老出厂：照旧认它是带左栏那一代（随方案换、左栏不丢）
    CHECK(firstAfter(vecRail, false, kUiFactoryGenNoRail) == vecRail);
    CHECK(firstAfter(vecRail, true, kUiFactoryGenNoRail) == vecAsm);
    // 20261104 ZJH 更老的三套（Q3 之前、P1 之前、11-02 之前的装配）照旧认出厂，换成带左栏的那一代（11-04 之前就是这样换的）
    for (const ScreenLayout& old : {legacyInspectionFactoryLayout(), q3InspectionFactoryLayout(), p1AssemblyFactoryLayout()}) {
        const QVector<UiWidget> vecOld = viewOf(old);   // 20261104 ZJH 那一套
        CHECK(vecOld.size() > 0);
        CHECK(std::any_of(vecOld.cbegin(), vecOld.cend(), [](const UiWidget& w) { return w.strKind == QStringLiteral("rail"); }));   // 20261104 ZJH 那时都有左栏
        CHECK(firstAfter(vecOld, false) == vecRail);
        CHECK(firstAfter(vecOld, true) == vecAsm);
    }
    // 20261104 ZJH 带左栏的老出厂被人挪过一块：人改过的，原样
    QVector<UiWidget> vecMoved = vecRail;
    vecMoved[0].rc.translate(0, 10);
    CHECK(firstAfter(vecMoved, true) == vecMoved);
}

// 20261104 ZJH 调机界面重排 P4 评审修复第 1 条：装配出厂两代共用——没存过布局的人在装配方案里「界面」只改了 view1、点完成，
// 文件里 view2 存成装配出厂；原来读回来一律归带左栏那一代（装配工位删光后冒出左栏）。现在存盘带出厂代号（factoryGen）：
// 带新代号的文件里与装配出厂一样的视图归新一代（回不带左栏的新出厂）；没有代号的文件（11-04 之前存的）归带左栏那一代
TEST_CASE("P4 fix: the layout file carries its factory generation; an untouched assembly factory view follows the generation of its file") {
    const auto viewOf = [](const ScreenLayout& l) { return uiViewFromLegacy(l, QStringLiteral("t"), QStringLiteral("t")).vecWidgets; };   // 20261104 ZJH 一套旧布局的控件表
    const QVector<UiWidget> vecNew = viewOf(ScreenLayout::defaultLayout());           // 20261104 ZJH 新检测出厂（不带左栏）
    const QVector<UiWidget> vecRail = viewOf(ScreenLayout::railFactoryLayout());      // 20261104 ZJH 带左栏的检测出厂
    const QVector<UiWidget> vecAsm = viewOf(ScreenLayout::defaultAssemblyLayout());   // 20261104 ZJH 装配出厂（两代共用）
    // 20261104 ZJH ① 没存过布局（出厂文档）存盘写新代号 2
    CHECK(UiDoc().toJson().value(QStringLiteral("factoryGen")).toInt() == 2);
    // 20261104 ZJH ② 没存过布局、方案里有装配工位：两个视图都是装配出厂；「界面」只改 view1 → 存盘（文件带新代号）
    UiDoc docAsm = adaptUiDocToSolution(UiDoc(), true);
    REQUIRE(docAsm.vecViews.size() == 2);
    CHECK(docAsm.vecViews.at(1).vecWidgets == vecAsm);
    docAsm.vecViews[0].vecWidgets[0].rc.translate(10, 0);   // 20261104 ZJH 只改 view1
    const QJsonObject jsSaved = docAsm.toJson();             // 20261104 ZJH 存下来的那份
    CHECK(jsSaved.value(QStringLiteral("factoryGen")).toInt() == 2);
    // 20261104 ZJH 装配工位删光（或重启后在检测方案里读回来）：view2 换成不带左栏的新出厂；人改过的 view1 原样
    const UiDoc backNew = adaptUiDocToSolution(UiDoc::fromJson(jsSaved), false);
    CHECK(backNew.vecViews.at(1).vecWidgets == vecNew);
    CHECK(backNew.vecViews.at(0).vecWidgets == docAsm.vecViews.at(0).vecWidgets);
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(jsSaved), true).vecViews.at(1).vecWidgets == vecAsm);   // 20261104 ZJH 装配工位还在：照旧装配出厂
    // 20261104 ZJH ③ 同样的内容、没有代号（11-04 之前存的）：view2 归带左栏那一代，回检测方案是带左栏的检测出厂（存过的布局不动）
    QJsonObject jsOld = jsSaved;
    jsOld.remove(QStringLiteral("factoryGen"));
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(jsOld), false).vecViews.at(1).vecWidgets == vecRail);
    // 20261104 ZJH ④ 代号原样往返：新文件再存还是新代号；老文件读进来再存还是老一代（不因为本版存过一次就换代）
    CHECK(UiDoc::fromJson(jsSaved).toJson().value(QStringLiteral("factoryGen")).toInt() == 2);
    CHECK(UiDoc::fromJson(jsOld).toJson().value(QStringLiteral("factoryGen")).toInt() == 1);
    CHECK(UiDoc::fromJson(jsSaved) == UiDoc::fromJson(UiDoc::fromJson(jsSaved).toJson()));
    // 20261104 ZJH ⑤ 写坏的代号（不是数 / 小于 1）按老文件读（带左栏那一代）、比本版新的按本版读；都记一条说明
    QJsonObject jsBad = jsSaved;
    jsBad.insert(QStringLiteral("factoryGen"), QStringLiteral("x"));
    QString strErr;   // 20261104 ZJH 读的说明
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(jsBad, &strErr), false).vecViews.at(1).vecWidgets == vecRail);
    CHECK(strErr.contains(QStringLiteral("factoryGen")));
    jsBad.insert(QStringLiteral("factoryGen"), 0);
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(jsBad, &strErr), false).vecViews.at(1).vecWidgets == vecRail);
    CHECK(strErr.contains(QStringLiteral("factoryGen")));
    QJsonObject jsNewer = jsSaved;
    jsNewer.insert(QStringLiteral("factoryGen"), 9);
    CHECK(adaptUiDocToSolution(UiDoc::fromJson(jsNewer, &strErr), false).vecViews.at(1).vecWidgets == vecNew);
    CHECK(strErr.contains(QStringLiteral("factoryGen")));
    UiDoc::fromJson(jsSaved, &strErr);
    CHECK_FALSE(strErr.contains(QStringLiteral("factoryGen")));   // 20261104 ZJH 正常的代号不记说明
    // 20261104 ZJH ⑥ 09-14 / version 1 的老格式：都是 11-04 之前存的，带左栏那一代
    LayoutSet set;   // 20261104 ZJH 两套都是带左栏的检测出厂（老现场没动过）
    set.setLayout(Screen::Operator, ScreenLayout::railFactoryLayout());
    set.setLayout(Screen::Engineer, ScreenLayout::railFactoryLayout());
    CHECK(UiDoc::fromJson(set.toJson()).toJson().value(QStringLiteral("factoryGen")).toInt() == 1);
}

TEST_CASE("Q14a UiDoc: load and save through a file; a missing file is not an error, invalid JSON is") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.filePath(QStringLiteral("sub/t1.layout.json"));
    UiDoc doc = UiDoc::factoryDoc(true);
    doc.vecViews[0].strName = QStringLiteral("主画面");
    QString strErr;
    REQUIRE(doc.save(strPath, &strErr));   // 20261019 ZJH 目录不在也能存
    UiDoc back;
    CHECK(back.load(strPath, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(back == doc);

    UiDoc none;
    CHECK_FALSE(none.load(dir.filePath(QStringLiteral("nope.layout.json")), &strErr));
    CHECK(strErr.isEmpty());   // 20261019 ZJH 文件不存在：不是错误
    const QString strBad = dir.filePath(QStringLiteral("bad.layout.json"));
    {
        QFile f(strBad);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{not json");
    }
    CHECK_FALSE(none.load(strBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("不是合法的 JSON")));
}

TEST_CASE("Q14a UiDoc: run views by role and id allocation takes the largest number plus one") {
    UiDoc doc;
    doc.setRunView(Role::Engineer, QStringLiteral("view1"));
    CHECK(doc.runViewId(Role::Engineer) == QStringLiteral("view1"));
    doc.setRunView(Role::Operator, QStringLiteral("gone"));            // 20261019 ZJH 指向不存在的视图
    CHECK(doc.runViewId(Role::Operator) == QStringLiteral("view1"));   // 20261019 ZJH 退主视图
    doc.vecViews[1].strId = QStringLiteral("view5");
    CHECK(doc.newViewId() == QStringLiteral("view6"));                  // 20261019 ZJH 最大 + 1

    UiView v;
    CHECK(uiNewInstanceId(v, QStringLiteral("numeric")) == QStringLiteral("numeric#1"));
    v.vecWidgets << UiWidget{QStringLiteral("numeric#1"), QStringLiteral("numeric"), QRect(0, 0, 10, 10), {}}
                 << UiWidget{QStringLiteral("numeric#4"), QStringLiteral("numeric"), QRect(0, 0, 10, 10), {}}
                 << UiWidget{QStringLiteral("numeric#x"), QStringLiteral("numeric"), QRect(0, 0, 10, 10), {}}
                 << UiWidget{QStringLiteral("label#9"), QStringLiteral("label"), QRect(0, 0, 10, 10), {}};
    CHECK(uiNewInstanceId(v, QStringLiteral("numeric")) == QStringLiteral("numeric#5"));   // 20261019 ZJH 中间空着的 2、3 不补（最大 + 1）；#x 不算
    CHECK(uiNewInstanceId(v, QStringLiteral("label")) == QStringLiteral("label#10"));
    v.vecWidgets.removeAt(1);   // 20261019 ZJH 删掉最大的 #4：下一个是 #2（最大 + 1 会复用删掉的最大号——见 UiDoc.h 的说明，评审 C-9）
    CHECK(uiNewInstanceId(v, QStringLiteral("numeric")) == QStringLiteral("numeric#2"));
}

TEST_CASE("Q14a UiDoc: a factory view with one widget added is an edited view and keeps its widgets when the solution type changes") {
    UiDoc d = UiDoc::factoryDoc(false);   // 20261019 ZJH 评审 B-1：出厂 + 多一个控件不是出厂
    d.vecViews[0].vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 160, 40), uiDefaultProps(QStringLiteral("label"))};
    const UiDoc out = adaptUiDocToSolution(d, true);
    CHECK(out.vecViews.at(0) == d.vecViews.at(0));   // 20261019 ZJH 加过东西的留着
    CHECK(out.vecViews.at(1).vecWidgets == UiDoc::factoryDoc(true).vecViews.at(1).vecWidgets);   // 20261019 ZJH 没动的那个照样换
    UiDoc fewer = UiDoc::factoryDoc(false);   // 20261019 ZJH 出厂少一个也不是出厂
    fewer.vecViews[0].vecWidgets.removeLast();
    CHECK(adaptUiDocToSolution(fewer, true).vecViews.at(0) == fewer.vecViews.at(0));
}

TEST_CASE("Q14a UiDoc: repair details — sizes with one bad side, background case and spaces, trimmed ids, unknown kinds, non-object views, grid round trip") {
    QJsonArray arrWidgets{
        v2Widget("numeric#1", "numeric", 0, 0, 0, 50),        // 20261019 ZJH 只有宽是 0：整个取缺省 300 × 200（评审 B-19：|| 不是 &&）
        v2Widget("  label#1 ", " label ", 400, 0, 160, 40),   // 20261019 ZJH 编号、种类带空白：去掉
        v2Widget("gauge#1", "gauge", 600, 0, 0, 0)};          // 20261019 ZJH 认不出的种类零尺寸：100 × 100
    QJsonObject v1 = v2View("view1", "A", 0, 800, arrWidgets);   // 20261019 ZJH 工作区只有宽是 0：整个取缺省
    v1.insert(QStringLiteral("background"), QStringLiteral(" #AABBCC "));   // 20261019 ZJH 大写带空白：合法，存成小写去空白
    QJsonArray arrViews{v1, QJsonValue(5)};   // 20261019 ZJH 视图表里塞一个数：丢掉（R11）
    QJsonObject js;
    js.insert(QStringLiteral("version"), 2);
    js.insert(QStringLiteral("views"), arrViews);
    QJsonObject oGrid;
    oGrid.insert(QStringLiteral("size"), 1);       // 20261019 ZJH 钳到下限 4
    oGrid.insert(QStringLiteral("snap"), false);   // 20261019 ZJH 关着的原样
    oGrid.insert(QStringLiteral("show"), false);
    js.insert(QStringLiteral("grid"), oGrid);
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(js, &strErr);
    REQUIRE(doc.vecViews.size() == 1);
    const UiView& v = doc.vecViews.at(0);
    CHECK(v.sz == QSize(kUiDefaultViewW, kUiDefaultViewH));
    CHECK(v.strBg == QStringLiteral("#aabbcc"));
    CHECK(rectOf(v, "numeric#1") == QRect(0, 0, 300, 200));
    REQUIRE(v.find(QStringLiteral("label#1")));
    CHECK(v.find(QStringLiteral("label#1"))->strKind == QStringLiteral("label"));
    CHECK(rectOf(v, "gauge#1") == QRect(600, 0, 100, 100));
    CHECK(strErr.contains(QStringLiteral("不是对象")));
    CHECK(doc.grid == UiGrid{kUiGridMin, false, false});
    CHECK(UiDoc::fromJson(doc.toJson()).grid == UiGrid{kUiGridMin, false, false});   // 20261019 ZJH 关着的开关写回去再读还是关着
}

TEST_CASE("Q14a UiDoc: instance ids that take a built-in name or break the kind#n form are reissued and the real built-in stays") {
    const QJsonArray arrWidgets{
        v2Widget("verdict", "numeric", 0, 0, 300, 200),     // 20261019 ZJH 评审 A-M6：实例占了判定块的名字
        v2Widget("verdict", "verdict", 300, 0, 300, 200),   // 20261019 ZJH 真的判定块（不该被当成重复丢掉）
        v2Widget("foo", "label", 0, 300, 160, 40),          // 20261019 ZJH 写法不对
        v2Widget("x#7", "gauge", 0, 400, 50, 50),           // 20261019 ZJH 认不出的种类：编号规则不知道，原样
        v2Widget("checks", "gauge", 0, 500, 50, 50),        // 20261019 ZJH 认不出的种类占了检查项的名字：照样重发（变异 D13：只靠「占名字」那一条）
        v2Widget("checks", "checks", 600, 300, 300, 100)};  // 20261019 ZJH 真的检查项（不该被当成重复丢掉）
    QString strErr;
    const UiDoc doc = UiDoc::fromJson(v2Doc({v2View("view1", "A", 1200, 800, arrWidgets)}), &strErr);
    REQUIRE(doc.vecViews.size() == 1);
    const UiView& v = doc.vecViews.at(0);
    CHECK(v.vecWidgets.size() == 6);
    REQUIRE(v.find(QStringLiteral("checks")));
    CHECK(v.find(QStringLiteral("checks"))->strKind == QStringLiteral("checks"));
    CHECK(v.find(QStringLiteral("gauge#1")));
    REQUIRE(v.find(QStringLiteral("verdict")));
    CHECK(v.find(QStringLiteral("verdict"))->strKind == QStringLiteral("verdict"));
    CHECK(rectOf(v, "verdict") == QRect(300, 0, 300, 200));
    REQUIRE(v.find(QStringLiteral("numeric#1")));
    CHECK(v.find(QStringLiteral("numeric#1"))->rc == QRect(0, 0, 300, 200));
    CHECK(v.find(QStringLiteral("label#1")));
    CHECK(v.find(QStringLiteral("x#7")));
    CHECK(strErr.contains(QStringLiteral("重新发号")));
}

TEST_CASE("Q14a UiDoc: legacy reading rules are kept and migrated views are repaired") {
    // 20261019 ZJH 评审 B-24：version 1 缺 engineer 键 → 工程师一套取操作员那套（LayoutSet 的老规矩，换算后两个视图一样）
    QJsonObject onlyOp;
    onlyOp.insert(QStringLiteral("version"), 1);
    onlyOp.insert(QStringLiteral("operator"), legacyScreen({legacyPanel("image", 0, 0, 9, 8), legacyPanel("verdict", 9, 0, 3, 2)}));
    const UiDoc d1 = UiDoc::fromJson(onlyOp);
    REQUIRE(d1.vecViews.size() == 2);
    CHECK(d1.vecViews.at(0).vecWidgets == d1.vecViews.at(1).vecWidgets);
    // 20261019 ZJH 一套坏了（工程师那套两块重叠）只回落那一套出厂，另一套原样
    QJsonObject badEng;
    badEng.insert(QStringLiteral("version"), 1);
    badEng.insert(QStringLiteral("operator"), legacyScreen({legacyPanel("image", 0, 0, 9, 8), legacyPanel("verdict", 9, 0, 3, 2)}));
    badEng.insert(QStringLiteral("engineer"), legacyScreen({legacyPanel("image", 0, 0, 9, 8), legacyPanel("verdict", 8, 0, 3, 2)}));
    QString strErr;
    const UiDoc d2 = UiDoc::fromJson(badEng, &strErr);
    REQUIRE(d2.vecViews.size() == 2);
    CHECK(d2.vecViews.at(0).vecWidgets == d1.vecViews.at(0).vecWidgets);
    CHECK(d2.vecViews.at(1).vecWidgets == UiDoc::factoryDoc(false).vecViews.at(1).vecWidgets);
    // 20261019 ZJH 评审 A-M5：手改过的旧文件里同一块内建面板出现两次——换算后只留先来的那块
    QJsonObject dup;
    dup.insert(QStringLiteral("version"), 1);
    dup.insert(QStringLiteral("operator"), legacyScreen({legacyPanel("image", 0, 0, 6, 8), legacyPanel("verdict", 6, 0, 3, 2), legacyPanel("verdict", 9, 0, 3, 2)}));
    QString strErr3;
    const UiDoc d3 = UiDoc::fromJson(dup, &strErr3);
    REQUIRE(d3.vecViews.size() == 2);
    int nVerdicts = 0;
    for (const UiWidget& w : d3.vecViews.at(0).vecWidgets) if (w.strKind == QStringLiteral("verdict")) ++nVerdicts;
    CHECK(nVerdicts == 1);
}

TEST_CASE("Q14a UiDoc: loading for a solution prefers the file beside it, falls back to the global copy, and a broken file means factory") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    UiDoc mine = UiDoc::factoryDoc(false);
    mine.vecViews[0].strName = QStringLiteral("方案旁");
    UiDoc global = UiDoc::factoryDoc(false);
    global.vecViews[0].strName = QStringLiteral("全局");
    const QString strGlobal = QString::fromUtf8(QJsonDocument(global.toJson()).toJson(QJsonDocument::Compact));
    const QString strPath = dir.filePath(QStringLiteral("a.layout.json"));
    REQUIRE(mine.save(strPath, nullptr));
    QString strNote;
    CHECK(uiLoadDocFor(strPath, strGlobal, &strNote).vecViews.at(0).strName == QStringLiteral("方案旁"));   // 20261019 ZJH 方案旁那份在：只认它
    CHECK(uiLoadDocFor(dir.filePath(QStringLiteral("none.layout.json")), strGlobal).vecViews.at(0).strName == QStringLiteral("全局"));   // 20261019 ZJH 不在：全局那份
    CHECK(uiLoadDocFor(QString(), strGlobal).vecViews.at(0).strName == QStringLiteral("全局"));   // 20261019 ZJH 内建缺省方案：全局那份
    CHECK(uiLoadDocFor(QString(), QString()) == UiDoc());   // 20261019 ZJH 都没有：出厂
    const QString strBad = dir.filePath(QStringLiteral("bad.layout.json"));
    {
        QFile f(strBad);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{not json");
    }
    CHECK(uiLoadDocFor(strBad, strGlobal, &strNote) == UiDoc());   // 20261019 ZJH 方案旁那份坏了：出厂，不拿全局那份顶替
    CHECK(strNote.contains(QStringLiteral("不是合法的 JSON")));
    CHECK(uiLoadDocFor(QString(), QStringLiteral("{oops"), &strNote) == UiDoc());   // 20261019 ZJH 全局那份坏了：出厂
    CHECK(strNote.contains(QStringLiteral("全局设置")));
}

TEST_CASE("Q14a UiDoc: the saver binds its path when made, reports failures and never falls back to the global copy for a solution file") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    int nGlobal = 0;
    QString strLastGlobal;
    const auto fnGlobal = [&](const QString& strJson) { ++nGlobal; strLastGlobal = strJson; };
    const QString strPathA = dir.filePath(QStringLiteral("a.layout.json"));
    const UiDocSaveFn fnSaveA = uiDocSaverFor(strPathA, fnGlobal);   // 20261019 ZJH 打开时定下 A
    UiDoc doc = UiDoc::factoryDoc(false);
    doc.vecViews[0].strName = QStringLiteral("改过");
    CHECK(fnSaveA(doc, false).isEmpty());
    UiDoc back;
    CHECK(back.load(strPathA, nullptr));
    CHECK(back == doc);
    CHECK(nGlobal == 0);
    // 20261019 ZJH 存不到（目标是个目录）：返回原因、不改存全局设置（评审 A-7）
    const QString strDirPath = dir.filePath(QStringLiteral("adir.layout.json"));
    REQUIRE(QDir().mkpath(strDirPath));
    const QString strErr = uiDocSaverFor(strDirPath, fnGlobal)(doc, true);
    CHECK_FALSE(strErr.isEmpty());
    CHECK(nGlobal == 0);
    // 20261019 ZJH 内建缺省方案（路径空）：存全局设置
    CHECK(uiDocSaverFor(QString(), fnGlobal)(doc, true).isEmpty());
    CHECK(nGlobal == 1);
    CHECK(UiDoc::fromJson(QJsonDocument::fromJson(strLastGlobal.toUtf8()).object()) == doc);
}

TEST_CASE("Q14g UiDoc: view name translations round-trip as names, unknown languages, the source language, blanks and non-strings are repaired away; widget translations survive a save") {
    UiDoc doc = UiDoc::factoryDoc(false);
    doc.vecViews[0].mapNames.insert(QStringLiteral("en"), QStringLiteral("Operator"));
    QVariantMap mLbl = uiDefaultProps(QStringLiteral("label"));
    mLbl.insert(QStringLiteral("text"), QStringLiteral("良率"));
    mLbl = uiWithTranslation(mLbl, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("Yield"));
    doc.vecViews[0].vecWidgets << UiWidget{QStringLiteral("label#9"), QStringLiteral("label"), QRect(0, 0, 200, 40), uiNormalizeProps(QStringLiteral("label"), mLbl)};
    const QJsonObject obj = doc.toJson();
    const QJsonObject ov0 = obj.value(QStringLiteral("views")).toArray().at(0).toObject();
    CHECK(ov0.value(QStringLiteral("names")).toObject().value(QStringLiteral("en")).toString() == QStringLiteral("Operator"));
    CHECK_FALSE(obj.value(QStringLiteral("views")).toArray().at(1).toObject().contains(QStringLiteral("names")));   // 20261019 ZJH 没有不写
    QString strErr;
    const UiDoc back = UiDoc::fromJson(obj, &strErr);
    CHECK(back == doc);
    CHECK(back.vecViews.at(0).mapNames.value(QStringLiteral("en")) == QStringLiteral("Operator"));
    CHECK(uiTranslation(back.vecViews.at(0).find(QStringLiteral("label#9"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield"));
    // 20261019 ZJH 修复：只留认得的非源语言、非空字符串
    QJsonObject bad = obj;
    QJsonArray arr = bad.value(QStringLiteral("views")).toArray();
    QJsonObject ov = arr.at(0).toObject();
    ov.insert(QStringLiteral("names"), QJsonObject{{QStringLiteral("en"), QStringLiteral("  Op  ")}, {QStringLiteral("zh"), QStringLiteral("操作")},
                                                   {QStringLiteral("fr"), QStringLiteral("Opérateur")}, {QStringLiteral("de"), 5}});
    arr.replace(0, ov);
    QJsonObject ov1 = arr.at(1).toObject();
    ov1.insert(QStringLiteral("names"), QStringLiteral("junk"));   // 20261019 ZJH 不是对象：当没有
    arr.replace(1, ov1);
    bad.insert(QStringLiteral("views"), arr);
    const UiDoc fixed = UiDoc::fromJson(bad, &strErr);
    CHECK(fixed.vecViews.at(0).mapNames == QMap<QString, QString>{{QStringLiteral("en"), QStringLiteral("Op")}});
    CHECK(fixed.vecViews.at(1).mapNames.isEmpty());
    // 20261019 ZJH 相等要比译名
    UiDoc other = doc;
    other.vecViews[0].mapNames.insert(QStringLiteral("en"), QStringLiteral("Other"));
    CHECK_FALSE(other == doc);
}

TEST_CASE("Q14g UiCatalog: the language select is a view-select kind with MERLIC sizes and no translatable text") {
    const UiKindSpec* p = uiKindSpec(QStringLiteral("languageSelect"));
    REQUIRE(p != nullptr);
    CHECK(p->eCategory == UiCategory::ViewSelect);
    CHECK(p->szDefault == QSize(180, 50));
    CHECK(p->szMin == QSize(80, 40));
    CHECK(uiDefaultProps(QStringLiteral("languageSelect")).value(QStringLiteral("fontPt")).toInt() == 14);
    CHECK(uiPropSpec(QStringLiteral("languageSelect"), QStringLiteral("align")) == nullptr);   // 20261019 ZJH 取舍 T1-h：不做对齐
    CHECK(uiTranslatableKeys(QStringLiteral("languageSelect"), uiDefaultProps(QStringLiteral("languageSelect"))).isEmpty());
}

TEST_CASE("Q14g review UiDoc: dialog button tips name the view in the screen text language") {
    UiDoc doc = UiDoc::factoryDoc(false);
    doc.vecViews[1].mapNames.insert(QStringLiteral("en"), QStringLiteral("Engineer"));
    const QString strId = doc.vecViews.at(1).strId;
    CHECK(uiDialogTargetOf(doc, strId, Role::Admin, false, QStringLiteral("en")).strTip.contains(QStringLiteral("Engineer")));
    CHECK(uiDialogTargetOf(doc, strId, Role::Admin, false).strTip.contains(doc.vecViews.at(1).strName));   // 20261019 ZJH 缺省源文字
    doc.vecViews[1].arrAccess[static_cast<int>(Role::Operator)] = UiAccess::None;
    CHECK(uiDialogTargetOf(doc, strId, Role::Operator, false, QStringLiteral("en")).strTip.contains(QStringLiteral("Engineer")));
}
