#include "ToolCatalog.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include "CheckItem.h"   // 20260927 ZJH ④：保留字段名常量
#include "TriggerModeText.h"   // 20260907 ZJH U1-b Task 4：触发模式中文映射的用例（+1），与 ToolCatalog 用例合放一个文件——简报原文：四行映射不值得单独开一个测试文件
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QSet>      // 20261028 ZJH P3-z：类别图标互不相同
#include "Icons.h"   // 20261028 ZJH P3-z：iconExists（类别图标资源里真有）

using namespace quartz;
using namespace quartz::ui;

TEST_CASE("目录覆盖全部已加载算子且中文名非空") {
    vision::ToolRegistry registry;
    vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QStringList lstTypes = registry.typeNames();
    REQUIRE(lstTypes.size() >= 12);
    for (const QString& strType : lstTypes) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category != ToolCategory::Other, strType.toStdString());   // 每个已登记类型都要归类
        CHECK_FALSE(ti.strDisplay.isEmpty());
        CHECK(ti.strDisplay != strType);                                              // 中文名不是回退值
    }
}

// 20260927 ZJH ④ 条件跳过：两个保留字段名（CheckItem.h 的 kFieldSkipped / kFieldBranch）。引擎往结果表写 <节点>.skipped 标记不适用、
// 读 <条件>.branch 定分支——哪个算子要是也输出同名字段，判定会把它当「不适用」静默排除，或者被错当成门。遍历全部已登记算子拦住
TEST_CASE("④ 保留字段名：没有算子输出 skipped；只有条件节点输出 branch") {
    vision::ToolRegistry registry;
    vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QStringList lstTypes = registry.typeNames();
    REQUIRE(lstTypes.size() >= 12);
    for (const QString& strType : lstTypes) {
        const auto pTool = registry.create(strType);
        REQUIRE(pTool);
        for (const abi::FieldDesc& fd : pTool->outputFields()) {
            CHECK_MESSAGE(fd.strName != QLatin1String(abi::kFieldSkipped), strType.toStdString());
            if (strType != QStringLiteral("Condition")) CHECK_MESSAGE(fd.strName != QLatin1String(abi::kFieldBranch), strType.toStdString());
            // 20260928 ZJH ⑤b：逐个检测写回时引擎另写的三种保留名（oks、payloadInst、seg_<轴>）——算子输出同名字段会被写回覆盖或读错
            CHECK_MESSAGE(fd.strName != QLatin1String(abi::kFieldOks), strType.toStdString());
            CHECK_MESSAGE(fd.strName != QLatin1String(abi::kFieldPayloadInst), strType.toStdString());
            CHECK_MESSAGE(!fd.strName.startsWith(QLatin1String(abi::kFieldSegPrefix)), strType.toStdString());
        }
    }
}

TEST_CASE("未知类型回退为其它加类型名") {
    const ToolInfo ti = ToolCatalog::info(QStringLiteral("NoSuchTool"));
    CHECK(ti.category == ToolCategory::Other);
    CHECK(ti.strDisplay == QStringLiteral("NoSuchTool"));
    CHECK(ti.strType == QStringLiteral("NoSuchTool"));
}

TEST_CASE("类别名与类别色") {
    CHECK(ToolCatalog::categoryName(ToolCategory::Locate) == QStringLiteral("定位"));
    CHECK(ToolCatalog::categoryColor(ToolCategory::Judge, darkTokens()) == darkTokens().colorNodeJudge);
    CHECK(ToolCatalog::info(QStringLiteral("Template")).bHiddenByDefault);
    CHECK_FALSE(ToolCatalog::info(QStringLiteral("Judge")).bHiddenByDefault);
}

TEST_CASE("triggerModeText: 四种模式中文且未知回退") {
    using quartz::vision::TriggerMode;
    CHECK(quartz::ui::triggerModeText(TriggerMode::Continuous) == QStringLiteral("连续"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Hardware) == QStringLiteral("硬触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Software) == QStringLiteral("软触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Comm) == QStringLiteral("通信"));
    CHECK_FALSE(quartz::ui::triggerModeText(static_cast<TriggerMode>(99)).isEmpty());
}

TEST_CASE("工具目录：通信档与三个通信节点") {
    // 20260913 ZJH M4-P5：ToolCategory 原本只有七档、没有通信，而既有的「每个已登记类型都要归类」
    // 那条会因此红——三个新算子会落到「其它」。这里补的是通信档自身的名称与配色
    CHECK(ToolCatalog::categoryName(ToolCategory::Comm) == QStringLiteral("通信"));
    // 20260913 ZJH ThemeTokens 只有 6 个节点色，没有通信专属色，与模板类别一样映射到「其它」色。
    // **有意不动 ThemeTokens**：那是界面线的地盘，为一个新类别加令牌不值得
    CHECK(ToolCatalog::categoryColor(ToolCategory::Comm, darkTokens()) == darkTokens().colorNodeOther);
    for (const QString& strType : {QStringLiteral("PlcRead"), QStringLiteral("PlcWrite"),
                                   QStringLiteral("SendResult")}) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category == ToolCategory::Comm, strType.toStdString());
        CHECK_FALSE(ti.bHiddenByDefault);
        CHECK(ti.strDisplay != strType);   // 有中文名，不是回退值
    }
}

// 20260914 ZJH M1-T3（学基恩士 K3「按目的选工具」）。总体计划给的验收口径：**每个可见算子至少一个目的**，
// 以及新人测试「不看文档能找到量圆直径」——后者在这里用搜索函数钉住
TEST_CASE("工具目录：每个可见算子至少归一个目的，且有一句人话提示") {
    for (const ToolInfo& ti : ToolCatalog::all()) {
        if (ti.bHiddenByDefault) continue;   // 隐藏的（模板）允许没有目的：它不是给人选的
        CHECK_MESSAGE(!ti.lstPurposes.isEmpty(), ti.strType.toStdString());
        CHECK_MESSAGE(!ti.strHint.isEmpty(), ti.strType.toStdString());
    }
    // 九个目的每个至少有一个工具，否则那一栏点进去是空的，新人会以为软件不会做这件事
    for (ToolPurpose p : ToolCatalog::allPurposes()) {
        CHECK_MESSAGE(!ToolCatalog::byPurpose(p).isEmpty(), ToolCatalog::purposeName(p).toStdString());
    }
}

TEST_CASE("工具目录：新人问法能搜到——「直径」「圆心」找到找圆，「多大」这一栏里有找圆") {
    auto has = [](const QVector<ToolInfo>& v, const char* szType) {
        for (const ToolInfo& ti : v) if (ti.strType == QLatin1String(szType)) return true;
        return false;
    };
    // 20260914 ZJH 这三条是"不看文档能找到量圆直径"的三条路：搜别名、搜整句、按目的翻
    CHECK(has(ToolCatalog::search(QStringLiteral("直径")), "FindCircle"));
    CHECK(has(ToolCatalog::search(QStringLiteral("圆心")), "FindCircle"));
    CHECK(has(ToolCatalog::search(QStringLiteral("量圆直径")), "FindCircle"));   // 整句：别名"直径"反向包含
    CHECK(has(ToolCatalog::byPurpose(ToolPurpose::Dimension), "FindCircle"));
    // 现场叫法与算子名对不上的几个
    CHECK(has(ToolCatalog::search(QStringLiteral("壁厚")), "CaliperArray"));
    CHECK(has(ToolCatalog::search(QStringLiteral("污点")), "Blob"));
    CHECK(has(ToolCatalog::search(QStringLiteral("PLC")), "PlcWrite"));
    // 20260925 ZJH A8：工具箱搜索改用本函数时，阿丘对照报告里点名搜不到的两个（原先只比中文名）
    CHECK(has(ToolCatalog::search(QStringLiteral("ncc")), "NccMatch"));        // 大小写不敏感
    CHECK(has(ToolCatalog::search(QStringLiteral("FindLine")), "FitLine"));   // 康耐视的叫法
    // 按目的名搜也行：「送出去」
    CHECK(has(ToolCatalog::search(QStringLiteral("送出去")), "SendResult"));
    // 20261021 ZJH Q16a 评审 B-M8c：Q16 新登记的工具与并进现有插件的 MERLIC 能力都搜得到（中文叫法与 MERLIC 英文名）
    CHECK(has(ToolCatalog::search(QStringLiteral("PCD")), "FitPoints"));
    CHECK(has(ToolCatalog::search(QStringLiteral("SPC")), "DataHistory"));
    CHECK(has(ToolCatalog::search(QStringLiteral("线序")), "ColorRecognize"));
    CHECK(has(ToolCatalog::search(QStringLiteral("反相")), "Preprocess"));
    CHECK(has(ToolCatalog::search(QStringLiteral("Scale Gray Range")), "Preprocess"));
    CHECK(has(ToolCatalog::search(QStringLiteral("去畸变")), "Rectify"));
    CHECK(has(ToolCatalog::search(QStringLiteral("拼接")), "ImageTransform"));
    CHECK(has(ToolCatalog::search(QStringLiteral("Get Color Channels")), "ColorExtract"));
    // 20260914 ZJH 隐藏工具**搜得到**（与工具箱树有意不同：树是浏览，隐藏防误拖；打出「模板」的人就是要它）
    CHECK(has(ToolCatalog::search(QStringLiteral("模板")), "Template"));
    CHECK_FALSE(has(ToolCatalog::byPurpose(ToolPurpose::Presence), "Template"));   // 按目的翻仍不露隐藏的
    CHECK(ToolCatalog::search(QString()).isEmpty());   // 空查询不返回全表——那会让"输入前"看起来像搜到了所有东西
}

// 20261027 ZJH A1-a1a（设计 2026-10-27-quartz-a1-ai-ocr-design.md 裁定 A1-1 / A1-2）：三个深度学习工具与 OCR 归「AI」类、新显示名、沿用测量色；别的类不动
TEST_CASE("A1-a1a AI category: the three DL tools and OCR are in AI with their new names; other tools keep their category") {
    const QStringList lstAi = {QStringLiteral("DlClassify"), QStringLiteral("DlAnomaly"), QStringLiteral("DlSegment"), QStringLiteral("Ocr")};
    for (const QString& strType : lstAi) {
        INFO(strType.toStdString());
        CHECK(ToolCatalog::info(strType).category == ToolCategory::Ai);
    }
    CHECK(ToolCatalog::info(QStringLiteral("DlClassify")).strDisplay == QStringLiteral("AI 分类"));
    CHECK(ToolCatalog::info(QStringLiteral("DlAnomaly")).strDisplay == QStringLiteral("AI 缺陷检测"));
    CHECK(ToolCatalog::info(QStringLiteral("DlSegment")).strDisplay == QStringLiteral("AI 缺陷分割"));
    CHECK(ToolCatalog::info(QStringLiteral("Ocr")).strDisplay == QStringLiteral("OCR"));
    CHECK(ToolCatalog::info(QStringLiteral("DataCode")).category == ToolCategory::Code);
    CHECK(ToolCatalog::info(QStringLiteral("TrendEdge")).category == ToolCategory::Measure);
    CHECK(ToolCatalog::categoryName(ToolCategory::Ai) == QStringLiteral("AI"));
    CHECK(ToolCatalog::categoryColor(ToolCategory::Ai, darkTokens()) == darkTokens().colorNodeMeasure);
    // 20261027 ZJH 评审次要：搜「Deep OCR」找得到 OCR
    bool bFound = false;
    for (const ToolInfo& ti : ToolCatalog::search(QStringLiteral("Deep OCR"))) bFound = bFound || ti.strType == QStringLiteral("Ocr");
    CHECK(bFound);
}

// 20261028 ZJH P3-z（设计 §2「工具库每个类别一个图标」）：每个类别一个图标名，资源里有、互不相同；采集是相机、AI 是闪光（照设计的表）
TEST_CASE("P3-z category icons: every category has its own icon that ships in the resources") {
    const ToolCategory arrAll[] = {ToolCategory::Acquire, ToolCategory::Locate, ToolCategory::Measure, ToolCategory::Code, ToolCategory::Judge, ToolCategory::Comm,
                                   ToolCategory::Template, ToolCategory::Other, ToolCategory::Match, ToolCategory::Logic, ToolCategory::Ai};   // 20261028 ZJH 全部枚举值
    QSet<QString> setNames;   // 20261028 ZJH 见过的图标名
    for (const ToolCategory c : arrAll) {
        const QString strIcon = ToolCatalog::categoryIconName(c);   // 20261028 ZJH 这一类的图标
        INFO((ToolCatalog::categoryName(c) + QStringLiteral(" -> ") + strIcon).toStdString());   // 20261028 ZJH 失败时说是哪一类
        CHECK_FALSE(strIcon.isEmpty());
        CHECK(iconExists(strIcon));                                 // 20261028 ZJH 资源里真有
        CHECK_FALSE(setNames.contains(strIcon));                    // 20261028 ZJH 不与别的类别撞
        setNames.insert(strIcon);
    }
    CHECK(ToolCatalog::categoryIconName(ToolCategory::Acquire) == QStringLiteral("camera"));
    CHECK(ToolCatalog::categoryIconName(ToolCategory::Ai) == QStringLiteral("sparkles"));
    CHECK(ToolCatalog::categoryIconName(ToolCategory::Measure) == QStringLiteral("ruler"));
}
