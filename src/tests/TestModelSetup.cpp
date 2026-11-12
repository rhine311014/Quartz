// 20260919 ZJH 建模相关的规格查询（用户 09-19「制作模板的过程有点反人类了」）：判「是不是模板类节点」看的是 refImage 在不在规格里，不是类型名，
// 将来新加的模板类算子自动就认。
// 20261111 ZJH S5 评审 S1：原来这里还有「默认框按图幅现算 / 只在没画过时才塞 / 五步主线 / 完成建模判据」五条用例，钉的是节点设置窗口建模页
// （ModelPage）用的 centeredRoi / fullRoi / roiIsUntouched / modelSteps / canCommitModel——窗口撤了、这些函数无调用者，随之删除（(c) 随窗口消失；
// 主界面建模主线在模板页里，对应用例在 TestTemplatePageController / TestTemplateExtrasUi）。下面只钉还在被主界面用的三个查询与键名。
#include <doctest/doctest.h>

#include "ModelSetup.h"

#include <QVariantMap>

using namespace quartz::ui;
using namespace quartz::abi;

namespace {

// 20261111 ZJH 造一条文字型规格
ParamSpec textSpec(const QString& strKey, const QString& strDefault = QString()) {
    ParamSpec s;                      // 20261111 ZJH 一条规格
    s.strKey = strKey;                // 20261111 ZJH 键名
    s.strLabel = strKey;              // 20261111 ZJH 显示名用键名凑
    s.type = ParamType::Text;         // 20261111 ZJH 文字型
    s.varDefault = strDefault;        // 20261111 ZJH 缺省值
    return s;                         // 20261111 ZJH 交回
}

}   // namespace

TEST_CASE("ModelSetup: 要不要建模看规格里有没有 refImage，不看类型名；键名是既定约定") {
    // 20261111 ZJH 键名逐字是三个模板类算子都用的那两个
    CHECK(keyRefImage() == QStringLiteral("refImage"));
    CHECK(keyModelRoi() == QStringLiteral("modelRoi"));
    const QVector<ParamSpec> vecTpl{textSpec(keyRefImage()), textSpec(keyModelRoi())};   // 20261111 ZJH 模板类算子的规格（有参考图、有模型区）
    CHECK(needsModeling(vecTpl));                                                         // 20261111 ZJH 有 refImage：要建模
    // 20261111 ZJH 没有 refImage 的算子（斑点、卡尺……）根本不需要建模
    CHECK_FALSE(needsModeling({textSpec(QStringLiteral("roi"))}));
    CHECK_FALSE(needsModeling({}));                                                       // 20261111 ZJH 空规格也不要
}

TEST_CASE("ModelSetup: hasSpec 按键名找，specDefault 取规格缺省值，键不在规格里给空值") {
    const QVector<ParamSpec> vec{textSpec(QStringLiteral("a"), QStringLiteral("x")), textSpec(QStringLiteral("b"))};   // 20261111 ZJH 两条规格
    CHECK(hasSpec(vec, QStringLiteral("a")));                          // 20261111 ZJH 有 a
    CHECK_FALSE(hasSpec(vec, QStringLiteral("c")));                    // 20261111 ZJH 没有 c
    CHECK(specDefault(vec, QStringLiteral("a")).toString() == QStringLiteral("x"));   // 20261111 ZJH a 的缺省值
    CHECK(specDefault(vec, QStringLiteral("b")).toString().isEmpty());                // 20261111 ZJH b 的缺省值是空串
    CHECK_FALSE(specDefault(vec, QStringLiteral("c")).isValid());      // 20261111 ZJH 键不在规格里：无效 QVariant
}
