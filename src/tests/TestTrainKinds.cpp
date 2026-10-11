// 20261011 ZJH Q2c-T2：训练能力表的用例（设计 §2）。界面自持的这张表是插件规格的第二份口径——
// 这里逐键对着 build 下真实插件的规格核：表里写的每个键规格里都在、类型对得上；查找期键与建模键不重叠；
// 没登记的类型按规格推。改了插件或表任一边，这里会红。
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "TrainKinds.h"

#include <QCoreApplication>
#include <QSet>
#include <string>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {
// 20261011 ZJH 真实插件注册表（进程内装一次）
ToolRegistry& kindsReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
// 20261011 ZJH 规格里找一个键（没有交回空指针）
const abi::ParamSpec* specOf(const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    for (const abi::ParamSpec& s : specs) {
        if (s.strKey == strKey) return &s;
    }
    return nullptr;
}
// 20261011 ZJH 造一条规格（推断用例用）
abi::ParamSpec fakeSpec(const char* szKey, abi::ParamType eType) {
    abi::ParamSpec s;
    s.strKey = QString::fromLatin1(szKey);
    s.type = eType;
    return s;
}
}   // namespace

TEST_CASE("Q2c-T2 训练能力表：已知类型逐键对着插件规格核") {
    struct Row {
        const char* szType;   // 工具类型
        TrainKind   eKind;    // 应得的训练方式
    };
    const Row rows[] = {
        {"ShapeMatch", TrainKind::Template},    {"NccMatch", TrainKind::Template},   {"DeformableMatch", TrainKind::Template},
        {"BvRoughLocate", TrainKind::BvSlot},    {"VariationCompare", TrainKind::Counter},
        {"DlClassify", TrainKind::Package},      {"DlAnomaly", TrainKind::Package},   {"DlSegment", TrainKind::Package},
    };
    for (const Row& r : rows) {
        const QString strType = QString::fromLatin1(r.szType);
        INFO("类型 ", std::string(r.szType));
        const QVector<abi::ParamSpec> specs = kindsReg().paramSpecs(strType);
        REQUIRE_FALSE(specs.isEmpty());   // 20261011 ZJH 插件装上了
        CHECK(trainKindOf(strType, specs) == r.eKind);
        const TrainKeys k = trainKeysOf(strType, specs);
        // 20261011 ZJH 表里写的每个键规格里都在
        QStringList lstAll = k.lstLive + k.lstModel + k.lstThreshold + k.lstCounters;
        for (const QString& s : {k.strRoiKey, k.strRoiKeyAlt, k.strMaskKey, k.strRefKey, k.strModelFileKey, k.strFolderKey}) {
            if (!s.isEmpty()) lstAll << s;
        }
        for (const QString& strKey : lstAll) {
            INFO("键 ", strKey.toStdString());
            CHECK(specOf(specs, strKey) != nullptr);
        }
        // 20261011 ZJH 查找期键与建模键不重叠（一个键要么改了就生效、要么改了要训练）
        const QSet<QString> setLive(k.lstLive.cbegin(), k.lstLive.cend());
        for (const QString& strKey : k.lstModel) {
            INFO("同时在两边的键 ", strKey.toStdString());
            CHECK_FALSE(setLive.contains(strKey));
        }
        // 20261011 ZJH 类型对得上：模型框是 Roi、掩模 / 参考图 / 模型文件是 File、文件夹是 Folder、计数器是 Int
        if (!k.strRoiKey.isEmpty()) CHECK(specOf(specs, k.strRoiKey)->type == abi::ParamType::Roi);
        if (!k.strRoiKeyAlt.isEmpty()) CHECK(specOf(specs, k.strRoiKeyAlt)->type == abi::ParamType::Roi);
        if (!k.strMaskKey.isEmpty()) CHECK(specOf(specs, k.strMaskKey)->type == abi::ParamType::File);
        if (!k.strRefKey.isEmpty()) CHECK(specOf(specs, k.strRefKey)->type == abi::ParamType::File);
        if (!k.strModelFileKey.isEmpty()) CHECK(specOf(specs, k.strModelFileKey)->type == abi::ParamType::File);
        if (!k.strFolderKey.isEmpty()) CHECK(specOf(specs, k.strFolderKey)->type == abi::ParamType::Folder);
        for (const QString& strKey : k.lstCounters) CHECK(specOf(specs, strKey)->type == abi::ParamType::Int);
        // 20261011 ZJH 模板类与 BV：参考图、模型框、门限、分数字段都得有；参考图键在建模键里
        if (r.eKind == TrainKind::Template || r.eKind == TrainKind::BvSlot) {
            CHECK_FALSE(k.strRefKey.isEmpty());
            CHECK(k.lstModel.contains(k.strRefKey));
            CHECK_FALSE(k.strRoiKey.isEmpty());
            CHECK(k.lstModel.contains(k.strRoiKey));
            CHECK_FALSE(k.lstThreshold.isEmpty());
            CHECK_FALSE(k.strScore.isEmpty());
        }
        if (r.eKind == TrainKind::Counter) CHECK(k.lstCounters.size() == 4);   // 20261011 ZJH 加一帧、文件夹训练、完成、清空
        if (r.eKind == TrainKind::Package) CHECK(k.strFolderKey == QStringLiteral("modelDir"));
    }
}

TEST_CASE("Q2c-T2 训练能力表：几处口径钉死（与插件注释逐条对应）") {
    const QVector<abi::ParamSpec> sm = kindsReg().paramSpecs(QStringLiteral("ShapeMatch"));
    const TrainKeys kSm = trainKeysOf(QStringLiteral("ShapeMatch"), sm);
    // 20261011 ZJH 形状匹配：角度窗是查找期（ShapeMatchTool 摘要注释原话），原点偏移进建模（摘要里有 originRow / originCol）
    CHECK(kSm.lstLive.contains(QStringLiteral("angleStart")));
    CHECK(kSm.lstLive.contains(QStringLiteral("angleExtent")));
    CHECK(kSm.lstModel.contains(QStringLiteral("originRow")));
    CHECK(kSm.bOrigin);
    CHECK_FALSE(kSm.bOriginLive);
    CHECK(kSm.strMaskKey == QStringLiteral("maskFile"));
    CHECK_FALSE(kSm.lstModel.contains(QStringLiteral("trainRequest")));   // 20261011 ZJH 计数器不进快照（撤回不能退计数）
    // 20261011 ZJH 灰度匹配：角度窗是**建模**输入（NccMatchParams::modelBuildInputsDiffer），没有掩模、没有原点
    const QVector<abi::ParamSpec> ncc = kindsReg().paramSpecs(QStringLiteral("NccMatch"));
    const TrainKeys kNcc = trainKeysOf(QStringLiteral("NccMatch"), ncc);
    CHECK(kNcc.lstModel.contains(QStringLiteral("angleStart")));
    CHECK_FALSE(kNcc.lstLive.contains(QStringLiteral("angleStart")));
    CHECK(kNcc.strMaskKey.isEmpty());
    CHECK_FALSE(kNcc.bOrigin);
    // 20261011 ZJH 形变匹配：角度窗是查找期，只有角度步长进建模
    const TrainKeys kDef = trainKeysOf(QStringLiteral("DeformableMatch"), kindsReg().paramSpecs(QStringLiteral("DeformableMatch")));
    CHECK(kDef.lstLive.contains(QStringLiteral("angleStart")));
    CHECK(kDef.lstModel.contains(QStringLiteral("angleStep")));
    // 20261011 ZJH BV：门限是 acceptScore；模型点是查找期（不进 digestOf）；区域 / 几何两种训练框
    const TrainKeys kBv = trainKeysOf(QStringLiteral("BvRoughLocate"), kindsReg().paramSpecs(QStringLiteral("BvRoughLocate")));
    CHECK(kBv.lstThreshold == QStringList{QStringLiteral("acceptScore")});
    CHECK(kBv.bOrigin);
    CHECK(kBv.bOriginLive);
    CHECK(kBv.strRoiKey == QStringLiteral("modelRoi"));
    CHECK(kBv.strRoiKeyAlt == QStringLiteral("geoRoi"));
    // 20261011 ZJH 显示名
    CHECK(trainKindText(TrainKind::Template) == QStringLiteral("模板"));
    CHECK(trainKindText(TrainKind::None).isEmpty());
}

TEST_CASE("Q2c-T2 训练能力表：没登记的类型按规格推，键集取保守交集") {
    using P = abi::ParamType;
    // 20261011 ZJH 有参考图 + 模型框 + 最低分数：模板类，键只取规格里真有的
    const QVector<abi::ParamSpec> tpl{fakeSpec("refImage", P::File), fakeSpec("modelRoi", P::Roi), fakeSpec("minScore", P::Double)};
    CHECK(trainKindOf(QStringLiteral("NewMatcher"), tpl) == TrainKind::Template);
    const TrainKeys k = trainKeysOf(QStringLiteral("NewMatcher"), tpl);
    CHECK(k.lstModel.contains(QStringLiteral("refImage")));
    CHECK(k.lstModel.contains(QStringLiteral("modelRoi")));
    CHECK_FALSE(k.lstModel.contains(QStringLiteral("maskFile")));   // 20261011 ZJH 规格里没有的不列
    CHECK(k.lstThreshold == QStringList{QStringLiteral("minScore")});
    CHECK(k.strScore == QStringLiteral("score"));
    // 20261011 ZJH 训练文件夹 + 完成计数：训练集类；交付包目录：交付包类；什么都没有：None
    CHECK(trainKindOf(QStringLiteral("NewVar"), {fakeSpec("trainFolder", P::Folder), fakeSpec("finishRequest", P::Int)}) == TrainKind::Counter);
    CHECK(trainKindOf(QStringLiteral("NewDl"), {fakeSpec("modelDir", P::Folder)}) == TrainKind::Package);
    CHECK(trainKindOf(QStringLiteral("Blob"), kindsReg().paramSpecs(QStringLiteral("Blob"))) == TrainKind::None);
    CHECK(trainKeysOf(QStringLiteral("Blob"), kindsReg().paramSpecs(QStringLiteral("Blob"))).lstModel.isEmpty());
}
