// 20260929 ZJH P6a（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6a、裁定 P6-a / P6-b / P6-h / P6-i，先红后绿）：界面语言——
// 语言设置缺省中文、往返、认不出的回落中文；中文不装译文（翻译调用原样返回中文，现有用例一处不动）；英文装上后界面字是英文、卸掉回中文；
// 译文文件里没有没译完的条目
#include <doctest/doctest.h>
#include "AppSettings.h"
#include "I18n.h"
#include "LimitSheet.h"   // 20260930 ZJH P6b：改限格子的「不限」既是显示也是输入
#include "CalcRulesTable.h"   // 20260930 ZJH P6c：规则缺省名是检查项的键
#include "CavityTeach.h"      // 20260930 ZJH P6c：示教临时流程里的节点名
#include "Flow.h"
#include "TemplateBundle.h"   // 20260930 ZJH P6c：模板参数分组与插件原文比对
#include "TemplateList.h"     // 20260930 ZJH P6c：新模板的缺省名随界面语言
#include "EditorKeys.h"       // 20260930 ZJH P6d：按钮悬停提示后面挂的快捷键（头文件里的自由函数）
#include "NodeAlign.h"        // 20260930 ZJH P6d：对齐方式的名字（菜单项 / 撤销名 / 提示共用）
#include "ToolCatalog.h"      // 20260930 ZJH P6e：工具目录的显示名 / 别名按当时界面语言译，搜索中英都认
#include "Capability.h"       // 20260930 ZJH P6f：能力名（登录框「需要「X」权限」）
#include "Role.h"             // 20260930 ZJH P6f：角色名分审计（中文原名）与上屏两份
#include "TrialComm.h"        // 20260930 ZJH P6f：试跑报文超长后缀分审计与上屏两份
#include <QKeySequence>
#include "ITool.h"            // 20260930 ZJH P6g：导出插件显示串（平时跳过的那一例）
#include "AsmToolRegistry.h"  // 20261011 ZJH Q2a-T12（Q1 M6）：装配内置工步的显示串一起导出
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "PropertyModel.h"    // 20260930 ZJH P6g：属性表上屏的标签 / 枚举文字按界面语言，键与枚举值不动
#include "Solution.h"
#include "CheckItemRows.h"    // 20260930 ZJH P6g：检查项表的项名 / 单位上屏译，分组键不动
#include "InstanceRegions.h"  // 20260930 ZJH P6h：逐个检测的问题句子（面板 / 运行期两份）
#include "NodeRefCheck.h"     // 20260930 ZJH P6h：体检问题句子与参数名
#include "LinkConfig.h"       // 20260930 ZJH P6h：主从配置的报错
#include "ToolText.h"         // 20260930 ZJH P6h：abi::toolText
#include "CavityAssign.h"     // 20260930 ZJH P6h：「未找到」一句一个出处（节点原因与分数说明同源同译）
#include <cmath>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QXmlStreamReader>

using namespace quartz::ui;

namespace {
// 20260929 ZJH 同 TestAppSettings：QSettings::setPath 登记的自定义路径是进程级、无法撤销，目录必须活到进程退出
QTemporaryDir s_tmpI18nSettings;
}   // namespace

TEST_CASE("P6a 语言设置：缺省中文、往返；认得的代码与名字；认不出的回落中文") {
    REQUIRE(s_tmpI18nSettings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpI18nSettings.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("I18nCase"));
    CHECK(AppSettings::language() == QStringLiteral("zh"));   // 缺键 → 中文
    AppSettings::setLanguage(QStringLiteral("en"));
    CHECK(AppSettings::language() == QStringLiteral("en"));
    AppSettings::setLanguage(QStringLiteral("zh"));
    CHECK(AppSettings::language() == QStringLiteral("zh"));
    CHECK(i18n::languageCodes() == QStringList{QStringLiteral("zh"), QStringLiteral("en")});
    CHECK(i18n::languageName(QStringLiteral("zh")) == QStringLiteral("中文"));
    CHECK(i18n::languageName(QStringLiteral("en")) == QStringLiteral("English"));
    CHECK(i18n::normalized(QStringLiteral("en")) == QStringLiteral("en"));
    CHECK(i18n::normalized(QStringLiteral("fr")) == QStringLiteral("zh"));   // 认不出 → 缺省
    CHECK(i18n::normalized(QString()) == QStringLiteral("zh"));
}

TEST_CASE("P6a 装译文：中文不装（翻译调用原样返回中文）；英文装上后界面字是英文；卸掉回中文") {
    QString strErr;
    REQUIRE(i18n::install(QStringLiteral("zh"), &strErr));
    CHECK(i18n::current() == QStringLiteral("zh"));
    CHECK(QCoreApplication::translate("quartz::ui::GeneralSettingsPanel", "界面语言") == QStringLiteral("界面语言"));   // 20261027 ZJH P2-h2：系统设置对话框改成页（常规一节）
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(i18n::current() == QStringLiteral("en"));
    CHECK(QCoreApplication::translate("quartz::ui::GeneralSettingsPanel", "界面语言") == QStringLiteral("Language"));
    CHECK(QCoreApplication::translate("quartz::ui::SystemSettingsPage", "系统设置") == QStringLiteral("System Settings"));
    i18n::reset();   // 翻译器是进程级的：卸掉，后面的用例看到的还是中文
    CHECK(i18n::current() == QStringLiteral("zh"));
    CHECK(QCoreApplication::translate("quartz::ui::GeneralSettingsPanel", "界面语言") == QStringLiteral("界面语言"));
    // 认不出的代码按中文装（不装任何译文）
    REQUIRE(i18n::install(QStringLiteral("fr"), &strErr));
    CHECK(i18n::current() == QStringLiteral("zh"));
}

// 20260930 ZJH P6g：两份译文都查——quartz_en.ts（界面，lupdate 管）与 tools_en.ts（插件显示串，tools-update 生成）
TEST_CASE("P6a 译文完整：quartz_en.ts 与 tools_en.ts 里每一条都有译文（没有「未完成」、没有空译文）") {
  for (const char* szTs : {"/quartz_en.ts", "/tools_en.ts"}) {
    CAPTURE(std::string(szTs));
    QFile f(QStringLiteral(QUARTZ_REPO_I18N) + QString::fromLatin1(szTs));
    REQUIRE(f.open(QIODevice::ReadOnly));
    QXmlStreamReader xml(&f);
    int nMessages = 0;
    QStringList lstUnfinished;   // 没译完的（上下文 / 原文）
    QString strContext;
    QString strSource;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        if (xml.name() == QLatin1String("name")) {
            strContext = xml.readElementText();
        } else if (xml.name() == QLatin1String("source")) {
            strSource = xml.readElementText();
            ++nMessages;
        } else if (xml.name() == QLatin1String("translation")) {
            const bool bUnfinished = xml.attributes().value(QLatin1String("type")) == QLatin1String("unfinished");
            const QString strText = xml.readElementText();
            if (bUnfinished || strText.trimmed().isEmpty()) lstUnfinished << strContext + QStringLiteral(" / ") + strSource;
        }
    }
    REQUIRE_FALSE(xml.hasError());
    CHECK(nMessages > 0);
    CHECK_MESSAGE(lstUnfinished.isEmpty(), lstUnfinished.join(QStringLiteral("；")).toStdString());
  }
}

// 20260930 ZJH P6b（设计 §3 第 1 条）：改限格子里的「不限」是显示也是输入——英文界面显示 Unlimited，
// 用户照着敲回来（大小写随意）要认；中文原文「不限」在英文界面下也照认；卸掉译文回中文
TEST_CASE("P6b 改限格子的不限：英文界面显示 Unlimited，Unlimited / unlimited / 中文原文都认成放开这一边") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(limitCellText(1e9, true, 2) == QStringLiteral("Unlimited"));   // 有键、值是哨兵
    double d = 0.0;   // 解析出的值
    CHECK(parseLimitCell(QStringLiteral("Unlimited"), false, &d));
    CHECK(d == 1e9);   // 上限放开
    d = 0.0;
    CHECK(parseLimitCell(QStringLiteral(" unlimited "), true, &d));
    CHECK(d == -1e9);  // 下限放开（前后空白、大小写不论）
    d = 0.0;
    CHECK(parseLimitCell(QStringLiteral("不限"), true, &d));
    CHECK(d == -1e9);  // 中文原文在英文界面下照认
    CHECK_FALSE(parseLimitCell(QStringLiteral("Unlimitedx"), true, &d));   // 多一个字就不是
    i18n::reset();     // 翻译器是进程级的：卸掉，后面的用例看到的还是中文
    CHECK(limitCellText(1e9, true, 2) == QStringLiteral("不限"));
}

// 20260930 ZJH P6c（设计 §3）：节点设置里是数据的中文，英文界面下照旧中文——规则缺省名（检查项名是 SPC / 改限的键，
// 与计算节点起的名逐字相同）、模板参数分组（与插件 ParamSpec::strGroup 原文比对）、示教临时流程的节点名（结果表键）；
// 新建模板的缺省名按当时的界面语言起（裁定 P6-f），建好之后是方案数据
TEST_CASE("P6c 节点设置的数据面：规则缺省名、模板参数分组、示教节点名不随界面语言变；新模板缺省名随界面语言") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(ruleItemName(RuleRow{}, 0) == QStringLiteral("规则1"));
    CHECK(templateParamGroups() == QStringList{QStringLiteral("模型"), QStringLiteral("建模"), QStringLiteral("负区域"), QStringLiteral("原点")});
    quartz::vision::Flow flow;   // 只有一个要示教的节点
    quartz::vision::FlowNode me;
    me.strName = QStringLiteral("找件");
    me.strType = QStringLiteral("ShapeMatch");
    flow.nodes = {me};
    const quartz::vision::Flow f = cavityTeachFlow(flow, QStringLiteral("找件"), {});
    REQUIRE(f.nodes.size() == 2);
    CHECK(f.nodes[0].strName == QStringLiteral("示教参考图"));
    const QVector<TemplateItem> vecEn = addTemplate({}, TemplateItem{}, {});   // 单模板收进清单 + 新加一份
    REQUIRE(vecEn.size() == 2);
    CHECK(vecEn[0].strName == QStringLiteral("Template"));
    CHECK(vecEn[1].strName == QStringLiteral("Template2"));
    i18n::reset();     // 卸掉译文：回到中文
    const QVector<TemplateItem> vecZh = addTemplate({}, TemplateItem{}, {});
    REQUIRE(vecZh.size() == 2);
    CHECK(vecZh[0].strName == QStringLiteral("模板"));
    CHECK(vecZh[1].strName == QStringLiteral("模板2"));
}

// 20260930 ZJH P6d（设计 §3）：编辑器头文件里的自由函数也走翻译——悬停提示的快捷键后缀在英文界面下是半角括号
//（节点设置顶栏的两个按钮也用它），对齐方式的名字是英文；卸掉译文回中文
TEST_CASE("P6d 编辑器的自由函数：快捷键提示后缀与对齐方式名随界面语言") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(keys::tipText(QStringLiteral("Run"), QKeySequence(Qt::Key_F5)) == QStringLiteral("Run (F5)"));
    CHECK(nodeAlignName(NodeAlignMode::Left) == QStringLiteral("Align Left"));
    i18n::reset();     // 卸掉译文：回到中文
    CHECK(keys::tipText(QStringLiteral("跑"), QKeySequence(Qt::Key_F5)) == QStringLiteral("跑（F5）"));
    CHECK(nodeAlignName(NodeAlignMode::Left) == QStringLiteral("左对齐"));
}

// 20260930 ZJH P6e（设计 §3）：工具目录的表存中文原文，交出去时按当时的界面语言译——
// 函数内 static 不钉语言（先装英文后卸，拿到的又是中文）；英文界面下搜英文名 / 英文别名 / 中文原词都能搜到
namespace {
bool hasType(const QVector<ToolInfo>& vec, const QString& strType) {
    for (const ToolInfo& ti : vec) if (ti.strType == strType) return true;
    return false;
}
}   // namespace

TEST_CASE("P6e 工具目录：显示名随界面语言、不钉住第一次的语言；搜索中英都认") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(ToolCatalog::info(QStringLiteral("FindCircle")).strDisplay == QStringLiteral("Find Circle"));
    CHECK(ToolCatalog::categoryName(ToolCategory::Measure) == QStringLiteral("Measure"));
    CHECK(hasType(ToolCatalog::search(QStringLiteral("diameter")), QStringLiteral("FindCircle")));   // 英文别名
    CHECK(hasType(ToolCatalog::search(QStringLiteral("Find Circle")), QStringLiteral("FindCircle")));   // 英文名
    CHECK(hasType(ToolCatalog::search(QStringLiteral("直径")), QStringLiteral("FindCircle")));       // 中文原词照样认
    bool bAllEnglish = true;   // all() 交出去的每一条都是英文名（没有漏译的）
    for (const ToolInfo& ti : ToolCatalog::all()) {
        for (QChar c : ti.strDisplay) if (c.unicode() >= 0x4E00 && c.unicode() <= 0x9FFF) bAllEnglish = false;
    }
    CHECK(bAllEnglish);
    i18n::reset();     // 卸掉译文：同一个进程里再取就是中文（表里没有钉住英文）
    CHECK(ToolCatalog::info(QStringLiteral("FindCircle")).strDisplay == QStringLiteral("找圆"));
    CHECK(hasType(ToolCatalog::search(QStringLiteral("直径")), QStringLiteral("FindCircle")));
}

// 20260930 ZJH P6f（设计 §3）：既上屏又进审计的几样拆成两份——英文界面下上屏那份是英文，审计那份照旧中文（裁定 P6-g）；
// 语言下拉里「中文」是语言的自称，英文界面下也写「中文」
TEST_CASE("P6f 角色名、能力名、试跑报文后缀：上屏随界面语言，审计那份照旧中文") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(roleName(Role::Engineer) == QStringLiteral("工程师"));          // 审计用的中文原名
    CHECK(roleDisplayName(Role::Engineer) == QStringLiteral("Engineer"));  // 上屏
    CHECK(roleDisplayName(Role::Admin) == QStringLiteral("Administrator"));
    CHECK(capabilityName(Capability::EditDevice) == QStringLiteral("Device Settings"));
    CHECK(capabilityName(Capability::EditAlign) == QStringLiteral("Alignment Settings"));   // 20261005 ZJH BV 对位 P1-6a：新能力的译文进了 .qm
    CHECK(capabilityName(Capability::EditComm) == QStringLiteral("Communication Settings"));   // 20261020 ZJH Q15b 评审：新能力的译文进了 .qm，大小写同别的能力
    const QVector<quint16> words(20, 1);   // 20 个字，只列前 16 个
    CHECK(trialWordsText(words, 16).endsWith(QStringLiteral("… (20 in total)")));
    CHECK(trialWordsText(words, 16, true).endsWith(QStringLiteral("…（共 20 个）")));
    CHECK(trialBytesText(QByteArray(80, 'a'), 64, true).endsWith(QStringLiteral("…（共 80 字节）")));
    CHECK(i18n::languageName(QStringLiteral("zh")) == QStringLiteral("中文"));
    i18n::reset();     // 卸掉译文：回到中文
    CHECK(roleDisplayName(Role::Engineer) == QStringLiteral("工程师"));
    CHECK(capabilityName(Capability::EditDevice) == QStringLiteral("设备设置"));
}

// 20260930 ZJH P6g（裁定 P6-d）：插件给界面的显示串在显示点按界面语言译——trTool 查 tools_en.ts（上下文 Tools），
// 查不到的（用户起的名、没登记的串）原样返回；「（逐个）」后缀单独译再拼；属性表上屏的标签 / 分组 / 提示 / 枚举文字是英文，
// 键、枚举值、ROI 形状这些数据照旧（ROI 形状取规格原文）；卸掉译文回中文
namespace {
// 20260930 ZJH 串里有没有汉字（上屏该是英文的地方用它兜底：一条漏译就红，并报出是哪一行）
bool hasHan(const QString& str) {
    for (QChar c : str) if (c.unicode() >= 0x4E00 && c.unicode() <= 0x9FFF) return true;
    return false;
}
}   // namespace

TEST_CASE("P6g 插件显示串：trTool / trToolField 随界面语言；属性表上屏是英文、数据照旧") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(trTool(QStringLiteral("直径")) == QStringLiteral("Diameter"));   // 字段显示名 / 检查项名
    CHECK(trTool(QStringLiteral("个")) == QStringLiteral("pcs"));          // 单位
    CHECK(trTool(QString()).isEmpty());                                     // 空串不查表
    CHECK(trTool(QStringLiteral("我的检查项")) == QStringLiteral("我的检查项"));   // 用户起的名：查不到，原样
    CHECK(trToolField(QStringLiteral("直径（逐个）")) == QStringLiteral("Diameter (per instance)"));
    CHECK(trToolField(QStringLiteral("我的检查项（逐个）")) == QStringLiteral("我的检查项 (per instance)"));   // 名字原样、后缀照译
    CHECK(trToolField(QStringLiteral("直径")) == QStringLiteral("Diameter"));   // 不带后缀：同 trTool

    // 20260930 ZJH 属性表：找圆节点。插件从 exe 目录的 plugins/tools 装（同 TestPropertyModel）
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    quartz::vision::Solution solution = quartz::vision::Solution::makeDefault();
    quartz::vision::StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    quartz::vision::FlowNode node;   // 节点名是方案数据，照旧中文
    node.strName = QStringLiteral("找圆");
    node.strType = QStringLiteral("FindCircle");
    pDef->flow.nodes.push_back(node);
    PropertyModel model;
    model.setNode(solution, registry, QStringLiteral("工位1"), QStringLiteral("找圆"));
    const QVector<PropertyRow> rows = model.rows();
    REQUIRE(rows.size() >= 10);   // 找圆的参数都出来了（插件没装上时是空表）
    const QVector<quartz::abi::ParamSpec> vecSpecs = registry.paramSpecs(QStringLiteral("FindCircle"));
    bool bSawTransition = false, bSawRoi = false, bSawDiameterMin = false;
    for (const PropertyRow& r : rows) {
        CAPTURE(r.strKey.toStdString());
        CHECK_FALSE(hasHan(r.strLabel));   // 标签 / 分组 / 提示全是英文（一条漏译就红）
        CHECK_FALSE(hasHan(r.strGroup));
        CHECK_FALSE(hasHan(r.strTip));
        CHECK_FALSE(hasHan(r.strSuffix));
        // 输入图键的候选是现算的「节点名（算子名）」，节点名是方案数据：不查它的枚举文字
        if (r.strKey != QLatin1String("imageFrom")) CHECK_FALSE(hasHan(r.lstEnumText.join(QLatin1Char('|'))));
        if (r.strKey == QLatin1String("transition")) {
            bSawTransition = true;
            CHECK(r.strLabel == QStringLiteral("Edge polarity"));
            CHECK(r.strGroup == QStringLiteral("Edge Extraction"));
            CHECK(r.lstEnumText == QStringList{QStringLiteral("All"), QStringLiteral("Dark to light"), QStringLiteral("Light to dark")});
            for (const quartz::abi::ParamSpec& s : vecSpecs) {
                if (s.strKey == r.strKey) CHECK(r.lstEnumValue == s.lstEnumValue);   // 枚举值是数据：与规格逐个相同
            }
        }
        if (r.strKey == QLatin1String("circleRoi")) {
            bSawRoi = true;
            CHECK(r.strRoiShape == QStringLiteral("circle"));   // ROI 形状取规格原文，不经翻译
        }
        if (r.strKey == QLatin1String("diameterMin")) {
            bSawDiameterMin = true;
            CHECK(r.strLabel == QStringLiteral("Min diameter"));
            CHECK(r.strSuffix == QStringLiteral("px"));
        }
    }
    CHECK(bSawTransition);
    CHECK(bSawRoi);
    CHECK(bSawDiameterMin);

    i18n::reset();     // 卸掉译文：回到中文
    CHECK(trTool(QStringLiteral("直径")) == QStringLiteral("直径"));
    CHECK(trToolField(QStringLiteral("直径（逐个）")) == QStringLiteral("直径（逐个）"));
    model.setNode(solution, registry, QStringLiteral("工位1"), QStringLiteral("找圆"));
    bool bZh = false;   // 同一个模型重取：标签回中文
    for (const PropertyRow& r : model.rows()) if (r.strKey == QLatin1String("transition")) bZh = (r.strLabel == QStringLiteral("边极性"));
    CHECK(bZh);
}

// 20260930 ZJH P6g：检查项表——项名、单位、说明上屏是英文；分组键（SPC / 改限按它取数）仍是插件给的原文；
// 用户起的名（计算节点的规则名）查不到就原样；卸掉译文回中文
TEST_CASE("P6g 检查项表：项名单位说明上屏译，分组键照旧原文") {
    auto item = [](const char* szName, double dValue, const char* szUnit, int nInstance = -1) {
        quartz::abi::CheckItem ci;
        ci.strNode = QStringLiteral("找圆");
        ci.strName = QString::fromUtf8(szName);
        ci.dValue = dValue; ci.dMin = 385.0; ci.dMax = 420.0; ci.bOk = true;
        ci.strUnit = QString::fromUtf8(szUnit);
        ci.nInstance = nInstance;
        return ci;
    };
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    const QVector<quartz::abi::CheckItem> vecItems{item("直径", 402.1, "个"), item("我的检查项", 3.0, "")};
    const QVector<CheckItemRow> rows = checkItemRows(vecItems, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == QStringLiteral("Diameter"));
    CHECK(rows[0].strValue == QStringLiteral("402.1 pcs"));
    CHECK(rows[0].strRange == QStringLiteral("385 ~ 420 pcs"));
    CHECK(rows[1].strName == QStringLiteral("我的检查项"));   // 用户起的名：原样
    const QVector<CheckItemGroup> groups = groupCheckItems(vecItems, QString());
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].strName == QStringLiteral("直径"));   // 分组键是数据：原文
    // 逐个的项：一组两个都合格 → 折成一行「Diameter (…)」，名字部分是英文
    const QVector<CheckItemRow> rowsInst = checkItemRows({item("直径", 400.0, "", 0), item("直径", 401.0, "", 1)}, QString());
    REQUIRE(rowsInst.size() == 1);
    CHECK(rowsInst[0].strName.startsWith(QStringLiteral("Diameter")));
    i18n::reset();     // 卸掉译文：回到中文
    const QVector<CheckItemRow> rowsZh = checkItemRows(vecItems, QString());
    REQUIRE(rowsZh.size() == 2);
    CHECK(rowsZh[0].strName == QStringLiteral("直径"));
    CHECK(rowsZh[0].strValue == QStringLiteral("402.1 个"));
}

// 20260930 ZJH P6h（裁定 P6-e / P6-k）：内核 / 通信 / 主从的报错与体检问题在产生处译——英文界面下是英文（节点名是方案数据，照旧）；
// 逐个检测运行期那份不带前缀、主语换持有者名（与面板那份在产生处各拼一次，不再按中文截字）；穴位写法界面随语言、导出留中文；
// 报错里引用的参数名走 abi::toolText（插件显示串那份译文表）；卸掉译文回中文
namespace {
// 20260930 ZJH 去掉方案数据（节点名等）之后还有没有汉字
bool hanBesides(QString str, const QStringList& lstData) {
    for (const QString& s : lstData) str.remove(s);
    return hasHan(str);
}
quartz::vision::FlowNode flowNode(const QString& strName, const QString& strType, const QVariantMap& mapParams = {}) {
    quartz::vision::FlowNode n;
    n.strName = strName;
    n.strType = strType;
    for (auto it = mapParams.cbegin(); it != mapParams.cend(); ++it) n.params.set(it.key(), it.value());
    return n;
}
}   // namespace

TEST_CASE("P6h 内核通信主从的报错：英文界面下是英文；逐个检测运行期那份主语换持有者名；穴位写法导出留中文") {
    using namespace quartz::vision;
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    // 穴位写法：界面英文、导出中文、#k 不分语言；参数名查插件显示串那份表
    CHECK(quartz::abi::instanceTagText(2, true) == QStringLiteral("cavity 3"));
    CHECK(quartz::abi::instanceTagText(2, true, true) == QStringLiteral("3 号穴"));
    CHECK(quartz::abi::instanceTagText(2, false) == QStringLiteral("#3"));
    CHECK(quartz::abi::toolText(QStringLiteral("直径")) == QStringLiteral("Diameter"));
    CHECK(quartz::abi::toolText(QStringLiteral("我的检查项")) == QStringLiteral("我的检查项"));

    ToolRegistry registry;   // 插件从 exe 目录的 plugins/tools 装（同 TestInstanceRegions）
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    // 逐个检测：判定夹在两个区内节点之间（同 TestInstanceRegions「夹在中间」那例）
    Flow f;
    const QVariantMap mapSrc{{QStringLiteral("perInstance"), true}, {QStringLiteral("numMatches"), 6}, {QStringLiteral("sortBy"), QStringLiteral("row")}};
    f.nodes << flowNode(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << flowNode(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), mapSrc)
            << flowNode(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << flowNode(QStringLiteral("判定"), QStringLiteral("Judge"))
            << flowNode(QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")} << FlowEdge{QStringLiteral("形状匹配"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("判定")} << FlowEdge{QStringLiteral("判定"), QStringLiteral("找圆")};
    const QStringList lstNames{QStringLiteral("图像源"), QStringLiteral("形状匹配"), QStringLiteral("卡尺"), QStringLiteral("判定"), QStringLiteral("找圆")};
    const InstanceRegions r = computeInstanceRegions(f, Flow::topoOrder(f, &strErr), instanceTypeInfoFor(registry));
    REQUIRE(r.vecRegions.size() == 1);
    const QString strRun = r.vecRegions.first().strFirstError;   // 运行期由源节点报的那份
    CAPTURE(strRun.toStdString());
    CHECK(strRun.startsWith(QStringLiteral("\"判定\" ")));        // 主语是持有者名（英文引号）
    CHECK_FALSE(hanBesides(strRun, lstNames));                    // 句子是英文
    QString strPanel;   // 面板那份：挂在判定上的「夹在中间」
    for (const InstanceIssue& is : r.vecIssues) if (is.code == InstanceIssueCode::Between && is.strNode == QStringLiteral("判定")) strPanel = is.strText;
    CAPTURE(strPanel.toStdString());
    CHECK(strPanel.startsWith(QStringLiteral("Per-instance: this node ")));
    CHECK_FALSE(hanBesides(strPanel, lstNames));
    // 体检：采集节点改名后卡尺的缺省输入图键悬空——句子英文，问题描述里的参数名是插件显示串的英文
    Flow g;
    g.nodes << flowNode(QStringLiteral("相机A"), QStringLiteral("ImageSource")) << flowNode(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    g.edges << FlowEdge{QStringLiteral("相机A"), QStringLiteral("卡尺")};
    const QVector<RefIssue> vecIssues = checkNodeRefs(g, registry);
    const RefIssue* pIssue = nullptr;
    for (const RefIssue& is : vecIssues) if (is.strNode == QStringLiteral("卡尺") && is.code == RefIssueCode::DefaultPlaceholder) pIssue = &is;
    REQUIRE(pIssue);
    CAPTURE(pIssue->strText.toStdString());
    CHECK_FALSE(hanBesides(pIssue->strText, {QStringLiteral("相机A"), QStringLiteral("卡尺"), QStringLiteral("图像源")}));
    CHECK(describeRefIssue(*pIssue, g, registry).contains(QStringLiteral("Input image keys")));
    // 流程校验与主从配置的报错
    Flow dup;
    dup.nodes << flowNode(QStringLiteral("甲"), QStringLiteral("ImageSource")) << flowNode(QStringLiteral("甲"), QStringLiteral("ImageSource"));
    CHECK_FALSE(Flow::validate(dup, nullptr, &strErr));
    CAPTURE(strErr.toStdString());
    CHECK_FALSE(hanBesides(strErr, {QStringLiteral("甲")}));
    quartz::link::LinkConfig cfg;
    CHECK_FALSE(quartz::link::LinkConfig::fromJson(QJsonObject{{QStringLiteral("role"), QStringLiteral("boss")}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("link.role")));
    CHECK_FALSE(hasHan(strErr));
    // 插件：「未找到」一句一个出处（cavity::notFoundText）——节点原因与分数缺值说明逐字相同，英文下照样；
    // 检查项表按「说明出现在原因里」把分数收进「个数」那一行、不另起一行（CheckItemRows.cpp 的 checkTableRows）
    const QString strNf = quartz::tools::cavity::notFoundText(0.5);
    CHECK(strNf == QStringLiteral("Not found (minScore=0.5)"));
    CHECK(quartz::tools::cavity::scoreNote(std::nan(""), true, 0.5) == strNf);
    quartz::abi::CheckItem sc;   // 分数：缺值，说明就是那一句
    sc.strNode = QStringLiteral("找件"); sc.strName = QStringLiteral("分数");
    sc.dValue = std::nan(""); sc.dMin = 0.5; sc.dMax = 1e9; sc.bOk = false; sc.strNote = strNf;
    quartz::abi::CheckItem cnt;  // 个数：0 个，不合格
    cnt.strNode = QStringLiteral("找件"); cnt.strName = QStringLiteral("个数");
    cnt.dValue = 0; cnt.dMin = 1; cnt.dMax = 1e9; cnt.bOk = false;
    NodeError errNf;             // 节点原因：跑成了、判不合格，原因同一句
    errNf.strNode = QStringLiteral("找件"); errNf.strError = strNf; errNf.status = quartz::abi::ToolStatus::Ok; errNf.bNodeOk = false;
    const QVector<CheckItemRow> rowsNf = checkTableRows({sc, cnt}, {errNf}, QString());
    REQUIRE(rowsNf.size() == 1);
    CHECK(rowsNf[0].strName.startsWith(QStringLiteral("Count")));
    CHECK(rowsNf[0].strName.contains(strNf));

    i18n::reset();     // 卸掉译文：回到中文，与原来逐字相同
    CHECK(quartz::abi::instanceTagText(2, true) == QStringLiteral("3 号穴"));
    const InstanceRegions rZh = computeInstanceRegions(f, Flow::topoOrder(f, &strErr), instanceTypeInfoFor(registry));
    REQUIRE(rZh.vecRegions.size() == 1);
    CHECK(rZh.vecRegions.first().strFirstError.startsWith(QStringLiteral("『判定』不在逐个检测里")));
    CHECK_FALSE(quartz::link::LinkConfig::fromJson(QJsonObject{{QStringLiteral("role"), QStringLiteral("boss")}}, &cfg, &strErr));
    CHECK(strErr.startsWith(QStringLiteral("link.role 只认")));
}

// 20260930 ZJH P6g（裁定 P6-d）：导出插件给界面的显示串——平时跳过；更新 tools_en.ts 前用 --no-skip 显式跑它
//（命令见 scripts/i18n.py 文件头 tools-update），输出路径由环境变量 QUARTZ_TOOLSTR_OUT 给。结构体里的串运行时枚举最准（不靠正则猜 spec(...) 的写法）：
// 每个算子的显示名 / 类别、参数规格的标签 / 分组 / 提示 / 枚举文字 / 后缀 / 文件框过滤器、输出字段的显示名 / 单位
TEST_CASE("P6g_dump_tool_strings" * doctest::skip()) {
    const QString strOut = qEnvironmentVariable("QUARTZ_TOOLSTR_OUT");   // 写到哪
    REQUIRE_FALSE(strOut.isEmpty());
    quartz::vision::ToolRegistry registry;   // 插件装进这里
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    // 20261011 ZJH Q2a-T12（Q1 M6）：装配的内置工步（动作、拍照定位、计算段、闭环、复检、标定段、拍照阶段）的显示串同样进 tools_en.ts——
    // 它们不是插件，原来导不出来，英文界面下属性面板里这些工步的参数名一直是中文
    QString strRegErr;
    REQUIRE_MESSAGE(quartz::assembly::registerAssemblyTools(registry, std::make_shared<quartz::assembly::AsmRuntimeDirectory>(), &strRegErr), strRegErr.toStdString());
    QJsonArray arrTools;   // 一个算子一项
    for (const QString& strType : registry.typeNames()) {
        const std::unique_ptr<quartz::abi::ITool> pTool = registry.create(strType);
        if (!pTool) continue;
        QJsonObject o;
        o.insert(QStringLiteral("type"), strType);
        o.insert(QStringLiteral("display"), pTool->displayName());
        o.insert(QStringLiteral("category"), pTool->category());
        QJsonArray arrSpecs;
        for (const quartz::abi::ParamSpec& s : pTool->paramSpecs()) {
            QJsonObject so;
            so.insert(QStringLiteral("key"), s.strKey);
            so.insert(QStringLiteral("label"), s.strLabel);
            so.insert(QStringLiteral("group"), s.strGroup);
            so.insert(QStringLiteral("tip"), s.strTip);
            so.insert(QStringLiteral("suffix"), s.strSuffix);
            so.insert(QStringLiteral("fileFilter"), s.strFileFilter);
            so.insert(QStringLiteral("enumText"), QJsonArray::fromStringList(s.lstEnumText));
            arrSpecs.append(so);
        }
        o.insert(QStringLiteral("specs"), arrSpecs);
        QJsonArray arrFields;
        for (const quartz::abi::FieldDesc& f : pTool->outputFields()) {
            QJsonObject fo;
            fo.insert(QStringLiteral("name"), f.strName);
            fo.insert(QStringLiteral("display"), f.strDisplay);
            fo.insert(QStringLiteral("unit"), f.strUnit);
            arrFields.append(fo);
        }
        o.insert(QStringLiteral("fields"), arrFields);
        arrTools.append(o);
    }
    CHECK(arrTools.size() > 30);   // 插件都装上了
    QFile f(strOut);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(arrTools).toJson(QJsonDocument::Indented));
}
