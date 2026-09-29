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
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("界面语言"));
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(i18n::current() == QStringLiteral("en"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("Language"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "系统设置") == QStringLiteral("System Settings"));
    i18n::reset();   // 翻译器是进程级的：卸掉，后面的用例看到的还是中文
    CHECK(i18n::current() == QStringLiteral("zh"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("界面语言"));
    // 认不出的代码按中文装（不装任何译文）
    REQUIRE(i18n::install(QStringLiteral("fr"), &strErr));
    CHECK(i18n::current() == QStringLiteral("zh"));
}

TEST_CASE("P6a 译文完整：quartz_en.ts 里每一条都有译文（没有「未完成」、没有空译文）") {
    QFile f(QStringLiteral(QUARTZ_REPO_I18N) + QStringLiteral("/quartz_en.ts"));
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
    const QVector<quint16> words(20, 1);   // 20 个字，只列前 16 个
    CHECK(trialWordsText(words, 16).endsWith(QStringLiteral("… (20 in total)")));
    CHECK(trialWordsText(words, 16, true).endsWith(QStringLiteral("…（共 20 个）")));
    CHECK(trialBytesText(QByteArray(80, 'a'), 64, true).endsWith(QStringLiteral("…（共 80 字节）")));
    CHECK(i18n::languageName(QStringLiteral("zh")) == QStringLiteral("中文"));
    i18n::reset();     // 卸掉译文：回到中文
    CHECK(roleDisplayName(Role::Engineer) == QStringLiteral("工程师"));
    CHECK(capabilityName(Capability::EditDevice) == QStringLiteral("设备设置"));
}
