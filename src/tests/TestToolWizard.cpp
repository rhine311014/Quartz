// 20260916 ZJH M8-T5（U-05 工具向导）：每个"检测类"目的都有一条以图像源开头、判定收尾的链；按装了的算子过滤，剩不到两个就不给；
// 逻辑 / 输出没有链；链的中文文案用目录里的名字
#include <doctest/doctest.h>

#include "ToolWizard.h"

using namespace quartz::ui;

TEST_CASE("ToolWizard: 检测类目的都有链，图像源开头判定收尾；逻辑与输出没有") {
    for (ToolPurpose p : {ToolPurpose::Presence, ToolPurpose::Position, ToolPurpose::Dimension, ToolPurpose::Defect,
                          ToolPurpose::Code, ToolPurpose::Text, ToolPurpose::Color}) {
        const QStringList lst = wizardChain(p);
        REQUIRE(lst.size() >= 3);
        CHECK(lst.first() == "ImageSource");
        CHECK(lst.last() == "Judge");
    }
    CHECK(wizardChain(ToolPurpose::Logic).isEmpty());
    CHECK(wizardChain(ToolPurpose::Output).isEmpty());
    CHECK(wizardChain(ToolPurpose::Dimension).contains(QStringLiteral("Caliper")));
    // 20261103 ZJH 用户 11-03「位置修正整个删掉」：哪条骨架里都不再有位置修正；要定位的都由轮廓匹配打头（它自己发基准）
    for (ToolPurpose p : {ToolPurpose::Presence, ToolPurpose::Position, ToolPurpose::Dimension, ToolPurpose::Defect, ToolPurpose::Color}) {
        const QStringList lst = wizardChain(p);
        CHECK_FALSE(lst.contains(QStringLiteral("Fixture")));
        REQUIRE(lst.size() >= 2);
        CHECK(lst.at(1) == QStringLiteral("ShapeMatch"));
    }
}

TEST_CASE("ToolWizard: 按装了的算子过滤，剩不到两个不算骨架") {
    const QStringList lstAll = {"ImageSource", "ShapeMatch", "Caliper", "Judge", "Blob"};   // 20261103 ZJH 位置修正已删
    CHECK(wizardChainAvailable(ToolPurpose::Dimension, lstAll).size() == 4);   // 20261103 ZJH 图像源 → 轮廓匹配 → 卡尺 → 判定（原 5 个含位置修正）
    CHECK(wizardChainAvailable(ToolPurpose::Dimension, {"ImageSource", "Judge"}) == QStringList({"ImageSource", "Judge"}));
    CHECK(wizardChainAvailable(ToolPurpose::Dimension, {"ImageSource"}).isEmpty());
    CHECK(wizardChainAvailable(ToolPurpose::Code, lstAll) == QStringList({"ImageSource", "Judge"}));   // 没装读码：只剩两头
    CHECK(wizardChainAvailable(ToolPurpose::Logic, lstAll).isEmpty());
}

TEST_CASE("ToolWizard: 链的文案用目录中文名，箭头相连") {
    const QString strText = wizardChainText({"ImageSource", "Judge"});
    CHECK(strText.contains(QStringLiteral(" → ")));
    CHECK_FALSE(strText.contains(QStringLiteral("ImageSource")));   // 是中文名不是类型名
    CHECK(strText.contains(ToolCatalog::info(QStringLiteral("Judge")).strDisplay));
}
