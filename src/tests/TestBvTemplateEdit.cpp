// 20261007 ZJH BetterVision 对位复刻 P2-5a：按品种编辑模板的逻辑层（09界面/对位页/BvTemplateEdit）与组合根钩子（10应用/BvTemplateWiring）。
//
// 测试进程只有 QCoreApplication，界面部件不在这里测；逻辑层直接驱动内存版方案（Solution::setParam 走真规格，插件从 plugins/tools 装）。
// 压舱的几条：
//   ① 键名、模板级键表与缺省值与插件规格逐字一致（两边各写一份的契约）；
//   ② 选品种 / 槽 → 缓冲载入（只写不同的键）→ 改缓冲 → 写回品种模板的那一份，别的品种逐字不变；editSlot 记账；
//   ③ 缓冲与它记的那一份对不上：按品种模板重载缓冲，绝不反向；
//   ④ 提交闸与写回都按插件同一份跨键规则拒，精定位越界点名到 fine.lines[0].caliperNum；坏缓冲不写回、产线那份不变；
//   ⑤ 新建（拷当前 / 缺省）、清候补、删品种；
//   ⑥ 端到端：写回之后节点只让变了的那一份懒训练缓存失效（训练序号），别的品种的模型不动。
#include <doctest/doctest.h>
#include "AlignConfig.h"         // quartz::align::AlignConfig：造 align 段（节点 → BV 工位）
#include "AlignDataStore.h"      // quartz::align::AlignDataStore：品种名与当前品种
#include "BvTemplateEdit.h"      // 被测：逻辑层
#include "BvTemplateWiring.h"    // 被测：组合根钩子
#include "Frame.h"
#include "Logger.h"              // 20261007 ZJH P2-5a 复审 Minor 2：收审计行
#include "ParamSnapshots.h"      // 20261007 ZJH P2-5a 评审 M3：模板设置窗口的「撤回」
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "Solution.h"
#include "ToolContext.h"
#include "ToolRegistry.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>                 // 20261007 ZJH P2-5a 复审 Minor 5：补训练图
#include <QMutex>                // 20261007 ZJH P2-5a 复审 Minor 2：审计收集器的锁
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

using namespace quartz::ui;
namespace qv = quartz::vision;
namespace qa = quartz::align;
namespace qabi = quartz::abi;

namespace {

std::string s8(const QString& s) { return s.toStdString(); }   // 20261007 ZJH doctest 打印用（const char* 会被打成地址）

// 20261007 ZJH 插件注册表（进程内只加载一次）
qv::ToolRegistry& reg() {
    static qv::ToolRegistry s_registry;                                                  // 20261007 ZJH 注册表
    static bool s_bLoaded = false;                                                       // 20261007 ZJH 加载过没有
    if (!s_bLoaded) {
        qv::PluginHost host;                                                             // 20261007 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);   // 20261007 ZJH 装
        s_bLoaded = true;                                                                // 20261007 ZJH 记下
    }
    return s_registry;                                                                   // 20261007 ZJH 交回
}

// 20261007 ZJH 一个区域模板对象（品种模板里的一项）：训练图、训练框、相似度；其余键缺省
QJsonObject tplOf(const QString& strRef, double r1, double c1, double r2, double c2, double dScore = 0.6) {
    QJsonObject o;                                                                       // 20261007 ZJH 输出
    o.insert("mode", "region");                                                          // 20261007 ZJH 区域方式
    o.insert("refImage", strRef);                                                        // 20261007 ZJH 训练图
    o.insert("modelRoi", QJsonObject{{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}});   // 20261007 ZJH 训练框
    o.insert("acceptScore", dScore);                                                     // 20261007 ZJH 相似度
    return o;                                                                            // 20261007 ZJH 交回
}

// 20261007 ZJH 紧凑 JSON 文本
QString compact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// 20261007 ZJH 一个最小方案：工位「S1」里一个 BV 粗定位节点「目标」，顶层 = 品种 0 的模板 0（与导入一致），品种模板 0 / 1
struct Rig {
    qv::Solution sol;                                    // 20261007 ZJH 内存版方案
    std::unique_ptr<BvTemplateEditor> pEd;               // 20261007 ZJH 被测
    QString strSt = QStringLiteral("S1");                // 20261007 ZJH 工位
    QString strNd = QStringLiteral("目标");              // 20261007 ZJH 节点
    QJsonObject oP0, oP1;                                // 20261007 ZJH 两个品种的模板集（初值）

    explicit Rig(const QString& strRef0 = QStringLiteral("a.png"), const QString& strRef1 = QStringLiteral("b.png")) {
        oP0 = tplOf(strRef0, 50, 60, 150, 200);                                          // 20261007 ZJH 品种 0 模板 0
        oP0.insert("candidates", QJsonArray{tplOf(QStringLiteral("a1.png"), 40, 40, 120, 160), QJsonValue()});   // 20261007 ZJH 候补 1 有、候补 2 空
        oP1 = tplOf(strRef1, 70, 80, 170, 220, 0.75);                                    // 20261007 ZJH 品种 1 模板 0（没有候补）
        qv::StationDef st;                                                               // 20261007 ZJH 工位
        st.strName = strSt;
        qv::FlowNode node;                                                               // 20261007 ZJH BV 节点
        node.strName = strNd;
        node.strType = QStringLiteral("BvRoughLocate");
        const QVariantMap mTop = oP0.toVariantMap();                                     // 20261007 ZJH 顶层 = 品种 0 模板 0（导入口径）
        for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) {
            if (it.key() != QStringLiteral("candidates")) node.params.set(it.key(), it.value());   // 20261007 ZJH 模板级键铺顶层
        }
        node.params.set("products", compact(QJsonObject{{"0", oP0}, {"1", oP1}}));       // 20261007 ZJH 品种模板
        st.flow.nodes.push_back(node);
        sol.stations.push_back(st);
        pEd = std::make_unique<BvTemplateEditor>(sol, reg());                            // 20261007 ZJH 被测
        pEd->setHooks(quartz::app::makeBvTemplateHooks(nullptr));                        // 20261007 ZJH 组合根钩子（没有对位运行数据）
    }
    QVariant param(const char* szKey) const {   // 20261007 ZJH 节点参数（写过的）
        return sol.station(strSt)->flow.node(strNd)->params.value(QString::fromUtf8(szKey));
    }
    bool set(const char* szKey, const QVariant& v) {   // 20261007 ZJH 模拟属性面板直写方案（不经编辑器）
        QString strErr;
        return sol.setParam(strSt, strNd, QString::fromUtf8(szKey), v, reg(), &strErr);
    }
    BvProductSets sets() const { return pEd->productSets(strSt, strNd); }   // 20261007 ZJH 品种模板（解析）
};

// 20261007 ZJH 区域训练框取出来比四个角
QVariantMap roiOf(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
bool sameRoi(const QVariant& a, const QVariantMap& b) {
    const QVariantMap m = a.toMap();                                                     // 20261007 ZJH 实际
    for (const QString& k : {QStringLiteral("r1"), QStringLiteral("c1"), QStringLiteral("r2"), QStringLiteral("c2")}) {
        if (std::abs(m.value(k).toDouble() - b.value(k).toDouble()) > 1e-9) return false;   // 20261007 ZJH 有一角不同
    }
    return true;                                                                         // 20261007 ZJH 四角都相同
}

}  // namespace

TEST_CASE("P2-5a R-120 键名与插件规格逐字一致：类型名、products / editSlot / fine / toolType 与新加的 train / editMask / showCalipers 都在规格里；"
          "钩子给的模板级键都是规格键、缺省值逐键相同，节点级键一个不混进来") {
    const QVector<qabi::ParamSpec> vecSpecs = reg().paramSpecs(bvRoughLocateType());     // 20261007 ZJH 插件规格
    REQUIRE_FALSE(vecSpecs.isEmpty());
    QHash<QString, qabi::ParamSpec> mapSpec;                                             // 20261007 ZJH 键 → 规格
    for (const qabi::ParamSpec& s : vecSpecs) mapSpec.insert(s.strKey, s);
    for (const QString& k : {bvKeyProducts(), bvKeyEditSlot(), bvKeyFine(), bvKeyToolType(), QStringLiteral("train"), QStringLiteral("editMask"),
                             QStringLiteral("showCalipers")}) {
        INFO(s8(k));
        CHECK(mapSpec.contains(k));                                                      // 20261007 ZJH 键在规格里
    }
    CHECK(mapSpec.value(QStringLiteral("train")).type == qabi::ParamType::Button);       // 20261007 ZJH 训练是按钮（主界面就地训练按键名认它）
    CHECK(mapSpec.value(QStringLiteral("editMask")).type == qabi::ParamType::Button);    // 20261007 ZJH 编辑掩模是按钮
    CHECK(mapSpec.value(QStringLiteral("showCalipers")).varDefault.toBool() == false);   // 20261007 ZJH 产线缺省不画卡尺
    CHECK(mapSpec.value(bvKeyEditSlot()).tier == qabi::ParamTier::Hidden);               // 20261007 ZJH 记账键不上属性面板
    const BvTemplateHooks h = quartz::app::makeBvTemplateHooks(nullptr);                 // 20261007 ZJH 组合根钩子
    REQUIRE(h.fnDefaultTemplate);
    REQUIRE(h.fnCheckTemplate);
    REQUIRE(h.fnNormalizeFine);
    const QVariantMap mDef = h.fnDefaultTemplate();                                      // 20261007 ZJH 模板级缺省
    CHECK(mDef.size() == 40);                                                            // 20261007 ZJH 模板级 40 个键（P2-4a 之后）
    for (auto it = mDef.cbegin(); it != mDef.cend(); ++it) {
        INFO(s8(it.key()));
        REQUIRE(mapSpec.contains(it.key()));                                             // 20261007 ZJH 都是规格键
        // 20261007 ZJH 缺省值相同（数按值、区域按 JSON 对象比）
        CHECK(QJsonValue::fromVariant(mapSpec.value(it.key()).varDefault) == QJsonValue::fromVariant(it.value()));
    }
    for (const QString& k : {bvKeyProducts(), bvKeyEditSlot(), QStringLiteral("candidates"), QStringLiteral("product"), QStringLiteral("train"),
                             QStringLiteral("showCalipers"), QStringLiteral("rotation"), QStringLiteral("gamma"), QStringLiteral("trainRequest")}) {
        INFO(s8(k));
        CHECK_FALSE(mDef.contains(k));                                                   // 20261007 ZJH 节点级键不混进来
    }
    Rig rig;                                                                             // 20261007 ZJH 编辑器认的模板级键 = 钩子给的
    CHECK(rig.pEd->hooksReady());
    CHECK(rig.pEd->templateKeys().size() == 40);
    CHECK(rig.pEd->isTemplateKey(QStringLiteral("modelRoi")));
    CHECK_FALSE(rig.pEd->isTemplateKey(QStringLiteral("products")));
}

TEST_CASE("P2-5a 品种模板读写：解析 / 写出往返；模板 0 恒配置、候补看是不是对象；写模板 0 给新品种 = 新建；写候补 3 时数组补 null；"
          "清候补；模板 0 不能清；键不是品种下标点名；空表写成空串") {
    BvProductSets sets;                                                                  // 20261007 ZJH 解析结果
    QString strErr;                                                                      // 20261007 ZJH 原因
    QJsonObject oP0 = tplOf(QStringLiteral("a.png"), 1, 2, 30, 40);                      // 20261007 ZJH 品种 0
    oP0.insert("candidates", QJsonArray{tplOf(QStringLiteral("a1.png"), 1, 1, 20, 20)});   // 20261007 ZJH 候补 1
    const QString strText = compact(QJsonObject{{"0", oP0}, {"2", tplOf(QStringLiteral("c.png"), 5, 5, 50, 50)}});
    REQUIRE_MESSAGE(bvParseProducts(strText, &sets, &strErr), s8(strErr));
    CHECK(sets.keys() == QList<int>{0, 2});                                              // 20261007 ZJH 两个品种
    CHECK(bvProductsText(sets) == strText);                                              // 20261007 ZJH 往返逐字（紧凑、键序同 Qt）
    CHECK(bvSlotConfigured(sets, BvSlotRef{0, 0}));                                      // 20261007 ZJH 模板 0 恒配置
    CHECK(bvSlotConfigured(sets, BvSlotRef{0, 1}));                                      // 20261007 ZJH 候补 1 是对象
    CHECK_FALSE(bvSlotConfigured(sets, BvSlotRef{0, 2}));                                // 20261007 ZJH 候补 2 数组里没有
    CHECK_FALSE(bvSlotConfigured(sets, BvSlotRef{1, 0}));                                // 20261007 ZJH 品种 1 没有
    CHECK(bvSlotTemplate(sets, BvSlotRef{0, 1}).value("refImage").toString() == QStringLiteral("a1.png"));
    CHECK_FALSE(bvSlotTemplate(sets, BvSlotRef{0, 0}).contains(bvKeyCandidates()));      // 20261007 ZJH 模板 0 不带候补数组
    // 20261007 ZJH 写模板 0 给新品种 1 = 新建（没有候补）
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 0}, tplOf(QStringLiteral("b.png"), 2, 2, 30, 30), &strErr));
    CHECK(bvSlotConfigured(sets, BvSlotRef{1, 0}));
    // 20261007 ZJH 写候补 3：数组补到 3 项（中间 null）
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{0, 3}, tplOf(QStringLiteral("a3.png"), 3, 3, 33, 33), &strErr));
    const QJsonArray arr = sets.value(0).value(bvKeyCandidates()).toArray();             // 20261007 ZJH 品种 0 的候补数组
    REQUIRE(arr.size() == 3);
    CHECK(arr.at(1).isNull());                                                           // 20261007 ZJH 候补 2 补 null（位置即候补号）
    CHECK(arr.at(2).toObject().value("refImage").toString() == QStringLiteral("a3.png"));
    CHECK(sets.value(0).value("refImage").toString() == QStringLiteral("a.png"));        // 20261007 ZJH 模板 0 不动
    // 20261007 ZJH 候补要求品种已在；槽号越界拒
    CHECK_FALSE(bvSetSlotTemplate(&sets, BvSlotRef{5, 1}, tplOf(QStringLiteral("x.png"), 1, 1, 9, 9), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(bvSetSlotTemplate(&sets, BvSlotRef{0, 5}, tplOf(QStringLiteral("x.png"), 1, 1, 9, 9), &strErr));
    // 20261007 ZJH 清候补 1；模板 0 不能清
    REQUIRE(bvClearSlot(&sets, BvSlotRef{0, 1}, &strErr));
    CHECK_FALSE(bvSlotConfigured(sets, BvSlotRef{0, 1}));
    CHECK(bvSlotConfigured(sets, BvSlotRef{0, 3}));                                      // 20261007 ZJH 别的候补不动
    CHECK_FALSE(bvClearSlot(&sets, BvSlotRef{0, 0}, &strErr));
    // 20261007 ZJH 坏文本点名；空串 = 空表
    CHECK_FALSE(bvParseProducts(QStringLiteral("{\"01\":{}}"), &sets, &strErr));         // 20261007 ZJH "01" 不是规范下标
    CHECK(strErr.contains(QStringLiteral("01")));
    CHECK_FALSE(bvParseProducts(QStringLiteral("[1,2]"), &sets, &strErr));               // 20261007 ZJH 不是对象
    REQUIRE(bvParseProducts(QString(), &sets, &strErr));
    CHECK(sets.isEmpty());
    CHECK(bvProductsText(BvProductSets()).isEmpty());                                    // 20261007 ZJH 空表写空串（节点按「不分品种」）
}

TEST_CASE("P2-5a editSlot 记账：「2/1」往返；坏格式 / 槽号越界拒；资产文件名片段 p2c1、顶层空串（老文件名一字不变）；槽名") {
    BvSlotRef r;                                                                         // 20261007 ZJH 解析结果
    REQUIRE(bvSlotFromText(QStringLiteral("2/1"), &r));
    CHECK(r == BvSlotRef{2, 1});
    CHECK(bvSlotText(BvSlotRef{2, 1}) == QStringLiteral("2/1"));
    CHECK(bvSlotText(BvSlotRef{-1, 0}) == QStringLiteral("-1/0"));
    CHECK_FALSE(bvSlotFromText(QStringLiteral("2"), &r));                                // 20261007 ZJH 少一段
    CHECK_FALSE(bvSlotFromText(QStringLiteral("a/1"), &r));                              // 20261007 ZJH 不是数
    CHECK_FALSE(bvSlotFromText(QStringLiteral("2/5"), &r));                              // 20261007 ZJH 槽号越界（0..4）
    CHECK_FALSE(bvSlotFromText(QStringLiteral("-3/0"), &r));                             // 20261007 ZJH 品种越界
    CHECK_FALSE(bvSlotFromText(QString(), &r));                                          // 20261007 ZJH 空 = 没记过
    CHECK(bvSlotFileTag(BvSlotRef{2, 1}) == QStringLiteral("p2c1"));
    CHECK(bvSlotFileTag(BvSlotRef{-1, 0}).isEmpty());
    CHECK(bvSlotLabel(0) == QStringLiteral("模板 0"));
    CHECK(bvSlotLabel(3) == QStringLiteral("候补 3"));
}

TEST_CASE("P2-5a 06-F1 选品种 / 槽 → 缓冲载入（只写不同的键）→ 改缓冲 → 写回品种模板那一份，别的品种逐字不变；editSlot 记账；没配置的槽拒选") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    QString strErr;                                                                      // 20261007 ZJH 原因
    CHECK(rig.pEd->isBvNode(rig.strSt, rig.strNd));
    CHECK(rig.pEd->perProduct(rig.strSt, rig.strNd));
    // 20261007 ZJH 没记过、没有对位运行数据：缺省目标 = 下标最小的品种的模板 0；缓冲本来就是它（导入口径），对齐不改缓冲
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{0, 0});
    CHECK_FALSE(rig.pEd->writeTarget(rig.strSt, rig.strNd, nullptr));                   // 20261007 ZJH 评审 C1：没记过账 = 没有写回目标
    bool bReloaded = false;                                                              // 20261007 ZJH 写过没有
    QStringList lstDropped{QStringLiteral("x")};                                         // 20261007 ZJH 被盖掉的缓冲键（先放一个，看被清空）
    REQUIRE_MESSAGE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr, &lstDropped), s8(strErr));
    // 20261007 ZJH 订正（评审 C1）：原来「只是看看：一个字不写」——现在对齐即记账（editSlot = 载入的那一份），缓冲的键一个没动
    CHECK(bReloaded);
    CHECK(lstDropped.isEmpty());
    CHECK(rig.param("editSlot").toString() == QStringLiteral("0/0"));
    BvSlotRef rWrite;                                                                    // 20261007 ZJH 写回目标
    CHECK(rig.pEd->writeTarget(rig.strSt, rig.strNd, &rWrite));
    CHECK(rWrite == BvSlotRef{0, 0});
    const QString strP0Before = compact(rig.sets().value(0));                            // 20261007 ZJH 品种 0 的原文（之后核对不动）
    // 20261007 ZJH 选品种 1 模板 0：缓冲换成它，editSlot 记下
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr), s8(strErr));
    CHECK(rig.param("refImage").toString() == QStringLiteral("b.png"));
    CHECK(sameRoi(rig.param("modelRoi"), roiOf(70, 80, 170, 220)));
    CHECK(rig.param("acceptScore").toDouble() == doctest::Approx(0.75));
    CHECK(rig.param("editSlot").toString() == QStringLiteral("1/0"));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{1, 0});
    // 20261007 ZJH 属性面板改缓冲的训练框 → 写回：品种 1 那一份变了，品种 0 逐字不变
    REQUIRE(rig.set("modelRoi", roiOf(72, 82, 172, 222)));
    bool bWrote = false;                                                                 // 20261007 ZJH 写了没有
    REQUIRE_MESSAGE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr), s8(strErr));
    CHECK(bWrote);
    CHECK(sameRoi(rig.sets().value(1).value("modelRoi").toObject().toVariantMap(), roiOf(72, 82, 172, 222)));
    CHECK(compact(rig.sets().value(0)) == strP0Before);
    // 20261007 ZJH 再写回一次：没变不写
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr));
    CHECK_FALSE(bWrote);
    // 20261007 ZJH 选品种 0 候补 1：缓冲换成候补那一份；品种 1 留着改过的
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 1}, &strErr), s8(strErr));
    CHECK(rig.param("refImage").toString() == QStringLiteral("a1.png"));
    CHECK(rig.param("editSlot").toString() == QStringLiteral("0/1"));
    REQUIRE(rig.set("acceptScore", 0.66));                                               // 20261007 ZJH 改候补 1 的相似度
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr));
    CHECK(bWrote);
    const BvProductSets sets = rig.sets();                                               // 20261007 ZJH 写回之后
    CHECK(sets.value(0).value(bvKeyCandidates()).toArray().at(0).toObject().value("acceptScore").toDouble() == doctest::Approx(0.66));
    CHECK(sets.value(0).value("acceptScore").toDouble() == doctest::Approx(0.6));        // 20261007 ZJH 品种 0 模板 0 不动
    CHECK(sets.value(0).value(bvKeyCandidates()).toArray().at(1).isNull());              // 20261007 ZJH 候补 2 仍空
    // 20261007 ZJH 选回品种 1：缓冲 = 改过的那份
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    CHECK(sameRoi(rig.param("modelRoi"), roiOf(72, 82, 172, 222)));
    // 20261007 ZJH 没配置的槽 / 没有的品种：拒选，缓冲不动
    CHECK_FALSE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 2}, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{7, 0}, &strErr));
    CHECK(rig.param("editSlot").toString() == QStringLiteral("1/0"));
    // 20261007 ZJH 选择项：没有对位运行数据时只列节点里有模板的品种，1 起编号
    const QVector<BvTemplateEditor::ProductChoice> vecChoices = rig.pEd->productChoices(rig.strSt, rig.strNd);
    REQUIRE(vecChoices.size() == 2);
    CHECK(vecChoices[0].nProduct == 0);
    CHECK(vecChoices[0].strLabel.contains(QStringLiteral("品种 1")));
    CHECK(vecChoices[1].bHasTemplates);
}

TEST_CASE("P2-5a 缓冲与它记的那一份对不上：按品种模板重载缓冲（绝不反向，产线那份不变）；记的那一份没了退回缺省目标") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    const QString strProductsBefore = rig.param("products").toString();                  // 20261007 ZJH 品种模板原文
    REQUIRE(rig.set("modelRoi", roiOf(1, 1, 99, 99)));                                   // 20261007 ZJH 别处直改缓冲（没写回）
    bool bReloaded = false;                                                              // 20261007 ZJH 重载过没有
    REQUIRE_MESSAGE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr), s8(strErr));
    CHECK(bReloaded);
    CHECK(sameRoi(rig.param("modelRoi"), roiOf(70, 80, 170, 220)));                      // 20261007 ZJH 缓冲按品种模板重载
    CHECK(rig.param("products").toString() == strProductsBefore);                        // 20261007 ZJH 品种模板一个字不动
    // 20261007 ZJH 记的那一份没了（别处删了品种 1）：退回缺省目标（品种 0 模板 0）并重载
    REQUIRE(rig.set("products", compact(QJsonObject{{"0", rig.oP0}})));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{0, 0});
    REQUIRE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr));
    CHECK(bReloaded);
    CHECK(rig.param("refImage").toString() == QStringLiteral("a.png"));
    CHECK(rig.param("editSlot").toString() == QStringLiteral("0/0"));                    // 20261007 ZJH 坏账改正
    // 20261007 ZJH 不分品种的节点：目标恒为顶层模板 0，对齐什么都不写
    REQUIRE(rig.set("products", QString()));
    CHECK_FALSE(rig.pEd->perProduct(rig.strSt, rig.strNd));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{-1, 0});
    REQUIRE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr));
    CHECK_FALSE(bReloaded);
    bool bWrote = true;                                                                  // 20261007 ZJH 写回：没有可写的
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr));
    CHECK_FALSE(bWrote);
}

TEST_CASE("P2-5a 06-F4 X-80 D-182 提交闸与写回按插件同一份跨键规则：训练角下限大于上限拒并点名；精定位越界点名到 fine.lines[0].caliperNum；"
          "不是模板级键放行；坏缓冲不写回、产线那份不变") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    // 20261007 ZJH 训练角：上限缺省 5，下限改 20 → 拒
    QString strWhy = rig.pEd->checkFlatEdit(rig.strSt, rig.strNd, QStringLiteral("trainAngleLow"), 20.0);
    CHECK(strWhy.contains(QStringLiteral("训练角")));
    CHECK(rig.pEd->checkFlatEdit(rig.strSt, rig.strNd, QStringLiteral("acceptScore"), 0.5).isEmpty());   // 20261007 ZJH 合法放行
    CHECK(rig.pEd->checkFlatEdit(rig.strSt, rig.strNd, QStringLiteral("timeoutMs"), 99999).isEmpty());   // 20261007 ZJH 节点级键不归这道闸
    CHECK_FALSE(rig.pEd->checkFlatEdit(rig.strSt, rig.strNd, QStringLiteral("mode"), QStringLiteral("nope")).isEmpty());   // 20261007 ZJH 枚举越表
    // 20261007 ZJH 工具类型 102 + 精定位卡尺数 1 → 点名 fine.lines[0].caliperNum
    REQUIRE(rig.set("toolType", QStringLiteral("102")));
    const QString strBadFine = QStringLiteral("{\"lines\":[{\"caliperNum\":1}]}");      // 20261007 ZJH 卡尺数 1 越界（[2,1000]）
    strWhy = rig.pEd->checkFlatEdit(rig.strSt, rig.strNd, QStringLiteral("fine"), strBadFine);
    CHECK(strWhy.contains(QStringLiteral("fine.lines[0].caliperNum")));
    // 20261007 ZJH 坏缓冲（别处直写了 trainAngleLow = 20）：写回拒、点名，品种模板不变
    REQUIRE(rig.set("toolType", QStringLiteral("101")));
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));                   // 20261007 ZJH 先把合法的工具类型写回
    const QString strProductsBefore = rig.param("products").toString();                  // 20261007 ZJH 品种模板原文
    REQUIRE(rig.set("trainAngleLow", 20.0));
    bool bWrote = true;                                                                  // 20261007 ZJH 写了没有
    CHECK_FALSE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr));
    CHECK_FALSE(bWrote);
    CHECK(strErr.contains(QStringLiteral("训练角")));
    CHECK(strErr.contains(QStringLiteral("品种 2")));                                    // 20261007 ZJH 点名品种（1 起）
    CHECK(rig.param("products").toString() == strProductsBefore);
}

TEST_CASE("P2-5a 06 §7.7 新建 / 清候补 / 删品种：新品种拷当前品种整套或 BV 新建缺省（工具类型沿用、精定位空、没有训练图），建好即选中；"
          "新候补拷本品种模板 0；已配置的不能再建；清掉正在编辑的候补退回模板 0；删掉正在编辑的品种退回缺省目标") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr));
    // 20261007 ZJH 新品种 2 = 拷当前品种（0）的整套（模板 0 + 候补）
    REQUIRE_MESSAGE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{2, 0}, BvTemplateEditor::NewFrom::CopyCurrent, &strErr), s8(strErr));
    BvProductSets sets = rig.sets();                                                     // 20261007 ZJH 写之后
    REQUIRE(sets.contains(2));
    CHECK(bvSlotTemplate(sets, BvSlotRef{2, 1}).value("refImage").toString() == QStringLiteral("a1.png"));   // 20261007 ZJH 候补也拷了
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{2, 0});                // 20261007 ZJH 建好即选中
    CHECK(rig.param("editSlot").toString() == QStringLiteral("2/0"));
    // 20261007 ZJH 新品种 3 = 缺省：工具类型沿用当前这份（改成 102 再建）、精定位空、训练图空
    REQUIRE(rig.set("toolType", QStringLiteral("102")));
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));
    REQUIRE_MESSAGE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{3, 0}, BvTemplateEditor::NewFrom::Default, &strErr), s8(strErr));
    sets = rig.sets();
    const QJsonObject o3 = bvSlotTemplate(sets, BvSlotRef{3, 0});                        // 20261007 ZJH 新品种 3 的模板 0
    CHECK(o3.value("toolType").toString() == QStringLiteral("102"));
    CHECK(o3.value("refImage").toString().isEmpty());
    CHECK(o3.value("fine").toString().isEmpty());
    CHECK(rig.param("refImage").toString().isEmpty());                                   // 20261007 ZJH 选中它：缓冲也是空训练图
    // 20261007 ZJH 品种 1 新候补 1 = 拷品种 1 的模板 0
    REQUIRE_MESSAGE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{1, 1}, BvTemplateEditor::NewFrom::CopyCurrent, &strErr), s8(strErr));
    sets = rig.sets();
    CHECK(bvSlotTemplate(sets, BvSlotRef{1, 1}).value("refImage").toString() == QStringLiteral("b.png"));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{1, 1});
    // 20261007 ZJH 已配置的不能再建；没有的品种不能建候补
    CHECK_FALSE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{1, 1}, BvTemplateEditor::NewFrom::Default, &strErr));
    CHECK_FALSE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{9, 2}, BvTemplateEditor::NewFrom::Default, &strErr));
    // 20261007 ZJH 清掉正在编辑的候补 1：退回品种 1 模板 0；模板 0 不能清
    REQUIRE_MESSAGE(rig.pEd->clearSlot(rig.strSt, rig.strNd, BvSlotRef{1, 1}, &strErr), s8(strErr));
    CHECK_FALSE(bvSlotConfigured(rig.sets(), BvSlotRef{1, 1}));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{1, 0});
    CHECK(rig.param("refImage").toString() == QStringLiteral("b.png"));
    CHECK_FALSE(rig.pEd->clearSlot(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    // 20261007 ZJH 删掉正在编辑的品种 1：退回缺省目标（下标最小的品种 0）
    REQUIRE_MESSAGE(rig.pEd->removeProduct(rig.strSt, rig.strNd, 1, &strErr), s8(strErr));
    CHECK_FALSE(rig.sets().contains(1));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{0, 0});
    CHECK(rig.param("refImage").toString() == QStringLiteral("a.png"));
}

TEST_CASE("P2-5a 精定位编辑：缓冲的精定位全键（空 = 该类型新建缺省）、改一格校验后写 fine 并写回品种模板；越界拒并点名；"
          "行表顺序稳定、中文标签；一格文字与 JSON 值互换（数 / 布尔 / 逐卡尺掩模）") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    QJsonObject oFine;                                                                   // 20261007 ZJH 精定位
    int nType = 0;                                                                       // 20261007 ZJH 工具类型
    CHECK_FALSE(rig.pEd->fineObject(rig.strSt, rig.strNd, &oFine, &nType, &strErr));     // 20261007 ZJH 101 没有精定位段
    REQUIRE(rig.set("toolType", QStringLiteral("102")));
    REQUIRE_MESSAGE(rig.pEd->fineObject(rig.strSt, rig.strNd, &oFine, &nType, &strErr), s8(strErr));
    CHECK(nType == 102);
    CHECK(bvJsonAt(oFine, QStringLiteral("lines[0].caliperNum")).toInt() == 20);         // 20261007 ZJH 新建缺省 20 把
    CHECK(bvJsonAt(oFine, QStringLiteral("lines[0].startX")).toDouble() == doctest::Approx(200.0));   // 20261007 ZJH 第 0 条缺省几何
    CHECK(bvJsonAt(oFine, QStringLiteral("lines[3].startX")).isUndefined());             // 20261007 ZJH 不在的路径
    // 20261007 ZJH 改卡尺数 → fine 文本变、品种 1 那一份跟着变
    REQUIRE_MESSAGE(rig.pEd->setFineValue(rig.strSt, rig.strNd, QStringLiteral("lines[0].caliperNum"), QJsonValue(12), &strErr), s8(strErr));
    CHECK(rig.param("fine").toString().contains(QStringLiteral("\"caliperNum\":12")));
    const QJsonObject o1 = bvSlotTemplate(rig.sets(), BvSlotRef{1, 0});                  // 20261007 ZJH 品种 1 模板 0
    CHECK(o1.value("toolType").toString() == QStringLiteral("102"));
    CHECK(o1.value("fine").toString().contains(QStringLiteral("\"caliperNum\":12")));
    // 20261007 ZJH 越界：卡尺数 1 → 拒并点名，fine 不变
    const QString strFineBefore = rig.param("fine").toString();                          // 20261007 ZJH 原文
    CHECK_FALSE(rig.pEd->setFineValue(rig.strSt, rig.strNd, QStringLiteral("lines[0].caliperNum"), QJsonValue(1), &strErr));
    CHECK(strErr.contains(QStringLiteral("fine.lines[0].caliperNum")));
    CHECK(rig.param("fine").toString() == strFineBefore);
    CHECK_FALSE(rig.pEd->setFineValue(rig.strSt, rig.strNd, QStringLiteral("lines[0].nope"), QJsonValue(1), &strErr));   // 20261007 ZJH 不认识的路径
    // 20261007 ZJH 行表：同一份输入恒得同一顺序；组行 + 叶子；中文标签
    REQUIRE(rig.pEd->fineObject(rig.strSt, rig.strNd, &oFine, &nType, &strErr));
    const QVector<BvFineRow> vecRows = bvFineRows(oFine);                                // 20261007 ZJH 行表
    const QVector<BvFineRow> vecAgain = bvFineRows(oFine);                               // 20261007 ZJH 再来一遍
    REQUIRE(vecRows.size() == vecAgain.size());
    REQUIRE_FALSE(vecRows.isEmpty());
    bool bGroupLine = false, bCaliper = false;                                           // 20261007 ZJH 找组行与卡尺数一行
    for (int i = 0; i < vecRows.size(); ++i) {
        CHECK(vecRows[i].strPath == vecAgain[i].strPath);                                // 20261007 ZJH 顺序稳定
        if (vecRows[i].bGroup && vecRows[i].strPath == QStringLiteral("lines[0]")) {
            bGroupLine = true;
            CHECK(vecRows[i].strLabel == QStringLiteral("找线 1"));
        }
        if (vecRows[i].strPath == QStringLiteral("lines[0].caliperNum")) {
            bCaliper = true;
            CHECK(vecRows[i].strLabel == QStringLiteral("卡尺数"));
            CHECK(vecRows[i].nDepth == 1);
            CHECK(vecRows[i].value.toInt() == 12);
        }
    }
    CHECK(bGroupLine);
    CHECK(bCaliper);
    // 20261007 ZJH 一格文字 ↔ 值
    QJsonValue v;                                                                        // 20261007 ZJH 解析结果
    REQUIRE(bvFineParseCell(QJsonValue(20), QStringLiteral(" 35 "), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(35.0));
    CHECK_FALSE(bvFineParseCell(QJsonValue(20), QStringLiteral("abc"), &v, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE(bvFineParseCell(QJsonValue(true), QStringLiteral("否"), &v, &strErr));
    CHECK(v.isBool());
    CHECK_FALSE(v.toBool());
    REQUIRE(bvFineParseCell(QJsonValue(false), QStringLiteral("1"), &v, &strErr));
    CHECK(v.toBool());
    REQUIRE(bvFineParseCell(QJsonValue(QJsonArray{false, false}), QStringLiteral("1 0 1"), &v, &strErr));
    CHECK(v.toArray() == QJsonArray{true, false, true});
    CHECK(bvFineCellText(QJsonValue(QJsonArray{true, false})) == QStringLiteral("1 0"));
    CHECK(bvFineCellText(QJsonValue(true)) == QStringLiteral("是"));
    CHECK(bvFineCellText(QJsonValue(2.5)) == QStringLiteral("2.5"));
}

TEST_CASE("P2-5a 缺省 = 对位当前品种：节点映射在 BV 工位 WS0 的位置上、运行数据当前品种 1 → 缺省目标品种 1 的模板 0，"
          "第一次对齐把缓冲换成它；选择项按运行数据的品种数列全、名字带上、没有模板的注明") {
    QTemporaryDir tmp;                                                                   // 20261007 ZJH 运行数据目录
    REQUIRE(tmp.isValid());
    Rig rig;                                                                             // 20261007 ZJH 方案
    qa::AlignWorkstationConfig ws;                                                       // 20261007 ZJH 一个 BV 工位
    ws.strName = QStringLiteral("WS0");
    ws.nPositionNum = 2;
    ws.comm.strChannel = QStringLiteral("plc");
    qa::AlignPositionConfig p0;                                                          // 20261007 ZJH 位置 0：目标 = 本节点
    p0.nIndex = 0;
    p0.strStation = rig.strSt;
    p0.target.strNode = rig.strNd;
    ws.vecPositions = {p0};
    qa::AlignConfig cfg;                                                                 // 20261007 ZJH align 段
    cfg.vecWorkstations.push_back(ws);
    rig.sol.align = cfg.toJson();
    QString strErr;                                                                      // 20261007 ZJH 原因
    qa::AlignDataStore store(qa::AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), ws.storeShape());   // 20261007 ZJH 真读写方
    REQUIRE(store.load(&strErr));
    REQUIRE(store.ensureProductCount(3, &strErr));                                       // 20261007 ZJH 三个品种
    REQUIRE(store.editProducts([](qa::AlignProductTable* pT, QString*) {                 // 20261007 ZJH 品种 1 起个名
        pT->vecProducts[1].strName = QStringLiteral("B款");
        return true;
    }, &strErr));
    REQUIRE(store.setCurrentIndex(1, &strErr));                                          // 20261007 ZJH 当前品种 1
    BvTemplateHooks h = quartz::app::makeBvTemplateHooks([&store](const QString& strWs) -> qa::AlignDataStore* {
        return strWs == QStringLiteral("WS0") ? &store : nullptr;                        // 20261007 ZJH 只有 WS0
    });
    rig.pEd->setHooks(h);
    CHECK(rig.pEd->workstationOf(rig.strSt, rig.strNd) == QStringLiteral("WS0"));
    CHECK(rig.pEd->alignCurrentProduct(rig.strSt, rig.strNd) == 1);
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{1, 0});
    bool bReloaded = false;                                                              // 20261007 ZJH 第一次对齐
    REQUIRE_MESSAGE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr), s8(strErr));
    CHECK(bReloaded);
    CHECK(rig.param("refImage").toString() == QStringLiteral("b.png"));
    const QVector<BvTemplateEditor::ProductChoice> vec = rig.pEd->productChoices(rig.strSt, rig.strNd);
    REQUIRE(vec.size() == 3);                                                            // 20261007 ZJH 运行数据有 3 个品种
    CHECK(vec[1].bCurrent);
    CHECK(vec[1].strLabel.contains(QStringLiteral("B款")));
    CHECK_FALSE(vec[2].bHasTemplates);                                                   // 20261007 ZJH 品种 3 在这个位置没有模板
}

namespace {

// 20261007 ZJH 背景 90 上的伪随机纹理块（行、列、高、宽、种子），两遍高斯平滑（同 TestBvRoughLocate 的场景造法）
struct Block { int nRow, nCol, nH, nW; quint32 nSeed; };
HalconCpp::HImage textureScene(int nW, int nH, const std::vector<Block>& vecBlocks) {
    std::vector<unsigned char> vec(static_cast<size_t>(nW) * static_cast<size_t>(nH), 90);   // 20261007 ZJH 背景 90
    for (const Block& b : vecBlocks) {   // 20261007 ZJH 逐块
        quint32 nState = b.nSeed;                                                        // 20261007 ZJH 线性同余发生器
        for (int r = b.nRow; r < b.nRow + b.nH; ++r) {
            for (int c = b.nCol; c < b.nCol + b.nW; ++c) {
                nState = nState * 1664525u + 1013904223u;                                // 20261007 ZJH 下一个
                const int v = std::clamp(128 + static_cast<int>((nState >> 8) % 241u) - 120, 0, 255);   // 20261007 ZJH 8..248
                vec[static_cast<size_t>(r) * static_cast<size_t>(nW) + static_cast<size_t>(c)] = static_cast<unsigned char>(v);
            }
        }
    }
    HalconCpp::HImage img;                                                               // 20261007 ZJH 图
    img.GenImage1("byte", nW, nH, vec.data());                                           // 20261007 ZJH 拷贝缓冲
    return img.GaussFilter(7).GaussFilter(5);                                            // 20261007 ZJH 带限
}

// 20261007 ZJH 跑一次节点，交回训练序号（−1 = 没出）
qlonglong runSeq(qabi::ITool* pTool, const HalconCpp::HImage& img, bool* pbFound) {
    qabi::ResultTable table;                                                             // 20261007 ZJH 结果表
    auto pFrame = std::make_shared<qabi::Frame>();                                       // 20261007 ZJH 帧
    pFrame->hoImage = img;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);              // 20261007 ZJH 输入图键
    std::atomic_bool bStop{false};                                                       // 20261007 ZJH 急停旗
    qabi::RunContext rc;                                                                 // 20261007 ZJH 运行上下文
    rc.frame = pFrame; rc.pTable = &table; rc.pStop = &bStop;
    qabi::ToolContext ctx(rc);                                                           // 20261007 ZJH 节点上下文
    ctx.strNode = QStringLiteral("目标");
    pTool->run(ctx);                                                                     // 20261007 ZJH 跑
    const QVariantList lstFound = table.scalar(QStringLiteral("目标.found"));            // 20261007 ZJH 找到没有
    *pbFound = !lstFound.isEmpty() && lstFound[0].toBool();
    const QVariantList lstSeq = table.scalar(QStringLiteral("目标.trainSeq"));           // 20261007 ZJH 训练序号
    return lstSeq.isEmpty() ? -1 : lstSeq[0].toLongLong();
}

}  // namespace

TEST_CASE("P2-5a D-102 懒训练缓存失效（端到端）：界面改了品种 0 的训练框并写回 → 节点下一拍品种 0 重训（训练序号变）、品种 1 的模型不动（序号不变）") {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_bvtpl_") + QUuid::createUuid().toString(QUuid::WithoutBraces);   // 20261007 ZJH 临时目录
    QDir().mkpath(strDir);
    struct Guard { QString s; ~Guard() { QDir(s).removeRecursively(); } } guard{strDir};   // 20261007 ZJH 用完即删
    const HalconCpp::HImage img = textureScene(480, 360, {{40, 40, 110, 130, 7}, {200, 260, 110, 150, 99}});   // 20261007 ZJH 两块纹理
    const QString strRef = strDir + QStringLiteral("/ref.png");                          // 20261007 ZJH 训练图
    img.WriteImage("png", 0, strRef.toUtf8().constData());
    Rig rig(strRef, strRef);                                                             // 20261007 ZJH 两个品种同一张训练图
    QString strErr;                                                                      // 20261007 ZJH 原因
    // 20261007 ZJH 品种 0 框第一块纹理、品种 1 框第二块（训练框各不相同 → 各训各的）
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr));
    REQUIRE(rig.set("modelRoi", roiOf(36, 36, 154, 174)));
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    REQUIRE(rig.set("modelRoi", roiOf(196, 256, 314, 414)));
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));
    std::unique_ptr<qabi::ITool> pTool = reg().create(bvRoughLocateType());              // 20261007 ZJH 一个运行实例（产线那份的替身）
    REQUIRE(pTool);
    auto fnApply = [&](int nProduct) {   // 20261007 ZJH 按方案当前参数 + 这一拍的品种下发（对位引擎的样子）
        qabi::ParamSet ps = rig.sol.station(rig.strSt)->flow.node(rig.strNd)->params;   // 20261007 ZJH 方案里的整份
        ps.set("product", nProduct);
        QString strE;
        const bool bOk = pTool->applyParams(ps, &strE);
        INFO(s8(strE));
        return bOk;
    };
    bool bFound = false;                                                                 // 20261007 ZJH 找到没有
    REQUIRE(fnApply(0));
    const qlonglong nSeq0 = runSeq(pTool.get(), img, &bFound);                           // 20261007 ZJH 品种 0 第一次（懒训练）
    CHECK(bFound);
    REQUIRE(fnApply(1));
    const qlonglong nSeq1 = runSeq(pTool.get(), img, &bFound);                           // 20261007 ZJH 品种 1 第一次
    CHECK(bFound);
    REQUIRE(nSeq0 > 0);
    REQUIRE(nSeq1 > 0);
    REQUIRE(nSeq1 != nSeq0);                                                             // 20261007 ZJH 两个品种各一个模型（品种 1 与顶层同摘要，共用顶层装配时训的那个）
    // 20261007 ZJH 界面改品种 0 的训练框（缩一圈）并写回
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr));
    REQUIRE(rig.set("modelRoi", roiOf(40, 40, 150, 170)));
    bool bWrote = false;                                                                 // 20261007 ZJH 写了没有
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr));
    REQUIRE(bWrote);
    // 20261007 ZJH 节点按新参数：品种 0 重训（新序号），品种 1 命中缓存（序号不变）
    REQUIRE(fnApply(0));
    const qlonglong nSeq0b = runSeq(pTool.get(), img, &bFound);
    CHECK(bFound);
    CHECK(nSeq0b > std::max(nSeq0, nSeq1));                                              // 20261007 ZJH 新分配的训练序号 = 真重训了
    REQUIRE(fnApply(1));
    CHECK(runSeq(pTool.get(), img, &bFound) == nSeq1);
    CHECK(bFound);
}

TEST_CASE("P2-5a UI-24 「改模板」入口：BV 工位每个位置映射的目标 / 对象 / 标定 / 虚拟对象节点按位置号列出，没映射的不列；别的工位、坏段都是空表") {
    qa::AlignWorkstationConfig ws;                                                       // 20261007 ZJH 一个 BV 工位
    ws.strName = QStringLiteral("WS0");
    ws.nPositionNum = 2;
    ws.comm.strChannel = QStringLiteral("plc");
    qa::AlignPositionConfig p0;                                                          // 20261007 ZJH 位置 0：目标 + 标定
    p0.nIndex = 0;
    p0.strStation = QStringLiteral("WS0-位置1");
    p0.target.strNode = QStringLiteral("目标1");
    p0.calib.strNode = QStringLiteral("标定1");
    qa::AlignPositionConfig p1;                                                          // 20261007 ZJH 位置 1：对象 + 虚拟对象
    p1.nIndex = 1;
    p1.strStation = QStringLiteral("WS0-位置2");
    p1.object.strNode = QStringLiteral("对象2");
    p1.virtualObject.strNode = QStringLiteral("虚拟2");
    ws.vecPositions = {p1, p0};                                                          // 20261007 ZJH 故意倒序：输出按位置号排
    qa::AlignConfig cfg;                                                                 // 20261007 ZJH align 段
    cfg.vecWorkstations.push_back(ws);
    const QVector<BvTemplateEntry> vec = bvTemplateEntries(cfg.toJson(), QStringLiteral("WS0"));
    REQUIRE(vec.size() == 4);
    CHECK(vec[0].nPosition == 0);
    CHECK(vec[0].strKind == QStringLiteral("目标"));
    CHECK(vec[0].strNode == QStringLiteral("目标1"));
    CHECK(vec[1].strKind == QStringLiteral("标定"));
    CHECK(vec[2].nPosition == 1);
    CHECK(vec[2].strKind == QStringLiteral("对象"));
    CHECK(vec[2].strStation == QStringLiteral("WS0-位置2"));
    CHECK(vec[3].strKind == QStringLiteral("虚拟对象"));
    CHECK(bvTemplateEntryLabel(vec[0]) == QStringLiteral("位置 1 · 目标（目标1）"));
    CHECK(bvTemplateEntries(cfg.toJson(), QStringLiteral("WS9")).isEmpty());             // 20261007 ZJH 别的工位
    CHECK(bvTemplateEntries(QJsonObject{{"workstations", 5}}, QStringLiteral("WS0")).isEmpty());   // 20261007 ZJH 坏段
}

TEST_CASE("P2-5a R-119 取图变换的工作图：旋转 90° 的节点参数 → 变换后宽高互换、原图 (x,y) 落到 (y, W−1−x)；不变换的参数 → 同图幅深拷贝；"
          "Gamma ≠ 1、镜像、形态学都算改动") {
    constexpr int kW = 40, kH = 30;                                                      // 20261007 ZJH 原图尺寸
    std::vector<unsigned char> vec(static_cast<size_t>(kW) * kH);                        // 20261007 ZJH 像素
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) vec[static_cast<size_t>(y) * kW + static_cast<size_t>(x)] = static_cast<unsigned char>((x * 3 + y * 7) % 256);   // 20261007 ZJH 各处不同
    }
    HalconCpp::HImage img;                                                               // 20261007 ZJH 原图
    img.GenImage1("byte", kW, kH, vec.data());
    QString strErr;                                                                      // 20261007 ZJH 原因
    const QVariantMap p90{{"rotation", QStringLiteral("90")}};                           // 20261007 ZJH 逆时针 90°
    CHECK(quartz::app::bvTransferActive(p90));
    HalconCpp::HImage out;                                                               // 20261007 ZJH 变换后
    REQUIRE_MESSAGE(quartz::app::bvTransferWorkImage(p90, img, &out, &strErr), s8(strErr));
    Hlong nW = 0, nH = 0;                                                                // 20261007 ZJH 变换后图幅
    out.GetImageSize(&nW, &nH);
    CHECK(nW == kH);
    CHECK(nH == kW);
    // 20261007 ZJH 原图 (x=5, y=7) → (7, 34)：行 34、列 7
    CHECK(out.GetGrayval(34, 7).L() == img.GetGrayval(7, 5).L());
    const QVariantMap pId{{"rotation", QStringLiteral("0")}, {"mirror", QStringLiteral("none")}, {"gamma", 1.0}};   // 20261007 ZJH 不变换
    CHECK_FALSE(quartz::app::bvTransferActive(pId));
    REQUIRE(quartz::app::bvTransferWorkImage(pId, img, &out, &strErr));
    out.GetImageSize(&nW, &nH);
    CHECK(nW == kW);
    CHECK(nH == kH);
    CHECK(quartz::app::bvTransferActive(QVariantMap{{"gamma", 0.5}}));                   // 20261007 ZJH Gamma
    CHECK(quartz::app::bvTransferActive(QVariantMap{{"mirror", QStringLiteral("h")}}));  // 20261007 ZJH 镜像
    CHECK(quartz::app::bvTransferActive(QVariantMap{{"preProcess", true}}));             // 20261007 ZJH 形态学
    CHECK_FALSE(quartz::app::bvTransferActive(QVariantMap()));                           // 20261007 ZJH 缺键 = 不变换
}

// ============================================================================
// 20261007 ZJH P2-5a 评审修正（C1 / M1 / M4 …）：先对 HEAD 4b35aa1 跑红、再改绿的用例
// ============================================================================
namespace {

// 20261007 ZJH 把 rig 的节点映射到 BV 工位 WS0 的位置 0（目标侧），并给一份装好的运行数据（nProducts 个品种、当前品种 nCurrent）
struct AlignRig {
    QTemporaryDir tmp;                                   // 20261007 ZJH 运行数据目录（用例结束即删）
    std::unique_ptr<qa::AlignDataStore> pStore;          // 20261007 ZJH 真读写方
    qa::AlignWorkstationConfig ws;                       // 20261007 ZJH BV 工位配置
    // 20261007 ZJH 建：工位 WS0（2 位置、目标侧位置 0 = rig 的节点）、品种 nProducts 个、当前 nCurrent；钩子装进 rig 的编辑器
    bool setUp(Rig& rig, int nProducts, int nCurrent, bool bSearchShutter = false) {
        if (!tmp.isValid()) return false;                                                // 20261007 ZJH 临时目录建不出来
        ws.strName = QStringLiteral("WS0");                                              // 20261007 ZJH 工位名
        ws.nPositionNum = 2;                                                             // 20261007 ZJH 两个位置
        ws.comm.strChannel = QStringLiteral("plc");                                      // 20261007 ZJH 通道名（解析要求非空）
        ws.options.bSearchShutter = bSearchShutter;                                      // 20261007 ZJH 按模板切曝光（M6 用）
        qa::AlignPositionConfig p0;                                                      // 20261007 ZJH 位置 0
        p0.nIndex = 0;                                                                   // 20261007 ZJH 位置号
        p0.strStation = rig.strSt;                                                       // 20261007 ZJH Quartz 工位
        p0.target.strNode = rig.strNd;                                                   // 20261007 ZJH 目标 = 本节点
        ws.vecPositions = {p0};                                                          // 20261007 ZJH 只映射位置 0
        qa::AlignConfig cfg;                                                             // 20261007 ZJH align 段
        cfg.vecWorkstations.push_back(ws);                                               // 20261007 ZJH 一个工位
        rig.sol.align = cfg.toJson();                                                    // 20261007 ZJH 写进方案
        QString strErr;                                                                  // 20261007 ZJH 原因（失败时用例自己报）
        pStore = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), ws.storeShape());   // 20261007 ZJH 运行数据
        if (!pStore->load(&strErr)) return false;                                        // 20261007 ZJH 装
        if (!pStore->ensureProductCount(nProducts, &strErr)) return false;               // 20261007 ZJH 品种数
        if (!pStore->setCurrentIndex(nCurrent, &strErr)) return false;                   // 20261007 ZJH 当前品种
        qa::AlignDataStore* pRaw = pStore.get();                                         // 20261007 ZJH 钩子里用的裸指针（store 活得比编辑器的这次使用久）
        rig.pEd->setHooks(quartz::app::makeBvTemplateHooks([pRaw](const QString& strWs) -> qa::AlignDataStore* {
            return strWs == QStringLiteral("WS0") ? pRaw : nullptr;                      // 20261007 ZJH 只有 WS0
        }));
        return true;                                                                     // 20261007 ZJH 成功
    }
};

}  // namespace

TEST_CASE("P2-5a 评审 C1 写回目标不随「对位当前品种」漂移：缓冲按品种 0 对齐之后 PLC 切到品种 1，再改缓冲写回——品种 1 逐字不变、品种 0 拿到改动") {
    Rig rig;                                                                             // 20261007 ZJH 方案（品种 0 / 1）
    AlignRig ar;                                                                         // 20261007 ZJH 对位运行数据
    REQUIRE(ar.setUp(rig, 2, 0));                                                        // 20261007 ZJH 两个品种、当前品种 0
    QString strErr;                                                                      // 20261007 ZJH 原因
    bool bReloaded = false;                                                              // 20261007 ZJH 对齐写过没有
    REQUIRE_MESSAGE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr), s8(strErr));   // 20261007 ZJH 选中节点：缓冲对齐到品种 0
    CHECK(rig.param("refImage").toString() == QStringLiteral("a.png"));                  // 20261007 ZJH 缓冲 = 品种 0 模板 0
    const QString strP1Before = compact(rig.sets().value(1));                            // 20261007 ZJH 品种 1 的原文
    REQUIRE(ar.pStore->setCurrentIndex(1, &strErr));                                     // 20261007 ZJH PLC FSPC 切到品种 1
    REQUIRE(rig.set("modelRoi", roiOf(11, 12, 111, 112)));                               // 20261007 ZJH 用户在大图上拖了训练框（改的是缓冲）
    bool bWrote = false;                                                                 // 20261007 ZJH 写了没有
    const bool bOk = rig.pEd->mirror(rig.strSt, rig.strNd, &bWrote, &strErr);            // 20261007 ZJH 写回
    INFO(s8(strErr));
    CHECK(compact(rig.sets().value(1)) == strP1Before);                                  // 20261007 ZJH 品种 1 一个字不动（原来被「品种 0 模板 + 改动」整套盖掉）
    // 20261007 ZJH 品种 0 拿到改动（写回目标是缓冲载入的那一份）
    CHECK(bOk);
    CHECK(bWrote);
    CHECK(sameRoi(rig.sets().value(0).value("modelRoi").toObject().toVariantMap(), roiOf(11, 12, 111, 112)));
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{0, 0});              // 20261007 ZJH 条上显示的 = 真正的写回目标
}

TEST_CASE("P2-5a 评审 M4 不分品种的节点「新建」：给对位运行数据品种表里的全部品种都拷一份顶层模板集（当前品种按所选方式），其余品种不变成未训练") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    REQUIRE(rig.set("products", QString()));                                             // 20261007 ZJH 改成不分品种（顶层 = 原品种 0 模板 0）
    // 20261007 ZJH 顶层候补 1
    REQUIRE(rig.set("candidates", QStringLiteral("[{\"mode\":\"region\",\"refImage\":\"top1.png\",\"modelRoi\":{\"r1\":5,\"c1\":5,\"r2\":60,\"c2\":60}}]")));
    AlignRig ar;                                                                         // 20261007 ZJH 对位运行数据
    REQUIRE(ar.setUp(rig, 3, 1));                                                        // 20261007 ZJH 三个品种、当前品种 1
    REQUIRE_FALSE(rig.pEd->perProduct(rig.strSt, rig.strNd));
    const QVariantMap flatBefore = rig.pEd->flatTemplate(rig.strSt, rig.strNd);          // 20261007 ZJH 顶层模板 0（新建前）
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE_MESSAGE(rig.pEd->createSlot(rig.strSt, rig.strNd, BvSlotRef{1, 0}, BvTemplateEditor::NewFrom::CopyCurrent, &strErr), s8(strErr));
    const BvProductSets sets = rig.sets();                                               // 20261007 ZJH 新建之后
    REQUIRE(sets.size() == 3);                                                           // 20261007 ZJH 品种 1..3 都有了（原来只建了当前品种）
    for (int k = 0; k < 3; ++k) {   // 20261007 ZJH 逐个品种：模板 0 与顶层一致、候补 1 也拷了
        INFO(k);
        REQUIRE(sets.contains(k));
        CHECK(bvSameTemplate(bvSlotTemplate(sets, BvSlotRef{k, 0}).toVariantMap(), flatBefore,
                             {QStringLiteral("refImage"), QStringLiteral("modelRoi"), QStringLiteral("acceptScore")}));
        CHECK(bvSlotTemplate(sets, BvSlotRef{k, 1}).value("refImage").toString() == QStringLiteral("top1.png"));
    }
    CHECK(rig.pEd->currentTarget(rig.strSt, rig.strNd) == BvSlotRef{1, 0});              // 20261007 ZJH 建好选中当前品种
}

TEST_CASE("P2-5a 评审 M1 插件：有品种模板时顶层五个槽懒训练——applyParams 只改顶层训练框 / 训练图若干次不训练（训练图不在也不拒），"
          "只在画布试跑（product = −1）时训一次；品种的缓存不动") {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_bvlazy_") + QUuid::createUuid().toString(QUuid::WithoutBraces);   // 20261007 ZJH 临时目录
    QDir().mkpath(strDir);
    struct Guard { QString s; ~Guard() { QDir(s).removeRecursively(); } } guard{strDir};   // 20261007 ZJH 用完即删
    const HalconCpp::HImage img = textureScene(480, 360, {{40, 40, 110, 130, 7}, {200, 260, 110, 150, 99}});   // 20261007 ZJH 两块纹理
    const QString strRef = strDir + QStringLiteral("/ref.png");                          // 20261007 ZJH 训练图
    img.WriteImage("png", 0, strRef.toUtf8().constData());
    const QJsonObject oTpl = tplOf(strRef, 36, 36, 154, 174);                            // 20261007 ZJH 一份模板
    qabi::ParamSet ps;                                                                   // 20261007 ZJH 节点参数
    const QVariantMap mTop = oTpl.toVariantMap();                                        // 20261007 ZJH 顶层 = 品种 0 模板 0
    for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) ps.set(it.key(), it.value());
    ps.set("products", compact(QJsonObject{{"0", oTpl}}));                               // 20261007 ZJH 品种模板
    std::unique_ptr<qabi::ITool> pTool = reg().create(bvRoughLocateType());              // 20261007 ZJH 一个运行实例
    REQUIRE(pTool);
    auto fnApply = [&](int nProduct) {   // 20261007 ZJH 按这一拍的品种下发
        qabi::ParamSet p = ps;                                                           // 20261007 ZJH 拷一份
        p.set("product", nProduct);                                                      // 20261007 ZJH 品种
        QString strE;                                                                    // 20261007 ZJH 原因
        const bool bOk = pTool->applyParams(p, &strE);                                   // 20261007 ZJH 下发
        INFO(s8(strE));
        return bOk;
    };
    bool bFound = false;                                                                 // 20261007 ZJH 找到没有
    REQUIRE(fnApply(0));                                                                 // 20261007 ZJH 装配方
    const qlonglong nSeq0 = runSeq(pTool.get(), img, &bFound);                           // 20261007 ZJH 品种 0 懒训练
    CHECK(bFound);
    REQUIRE(nSeq0 > 0);
    // 20261007 ZJH 界面改缓冲（顶层）三次：每次一份新参数下到工位
    for (int i = 0; i < 3; ++i) {
        ps.set("modelRoi", roiOf(36 + i, 36, 154, 174));                                 // 20261007 ZJH 训练框挪一点
        REQUIRE(fnApply(0));
    }
    ps.set("refImage", strDir + QStringLiteral("/not_there.png"));                       // 20261007 ZJH 缓冲的训练图指到一张不在的图
    CHECK(fnApply(0));                                                                   // 20261007 ZJH 不训练就不会因此拒收整份参数
    CHECK(runSeq(pTool.get(), img, &bFound) == nSeq0);                                   // 20261007 ZJH 品种 0 的缓存不动
    ps.set("refImage", strRef);                                                          // 20261007 ZJH 训练图换回来
    REQUIRE(fnApply(-1));                                                                // 20261007 ZJH 画布试跑：顶层
    CHECK(runSeq(pTool.get(), img, &bFound) == nSeq0 + 1);                               // 20261007 ZJH 顶层只在这时训一次（原来每改一次训一次）
    CHECK(bFound);
}

TEST_CASE("P2-5a 评审 M1 换编辑目标 = 一次批量写：缓冲载入的十几个键与记账走 Solution::setParams，工位那边只收到一份参数（批量回调一次、逐键回调零次）") {
    Rig rig;                                                                             // 20261007 ZJH 方案
    int nBatch = 0, nPerKey = 0;                                                         // 20261007 ZJH 两种回调各被调了几次
    QVariantMap mapLast;                                                                 // 20261007 ZJH 最近一次批量交出的键
    rig.sol.setParamsChanged([&](const QString&, const QString&, const QVariantMap& m) { ++nBatch; mapLast = m; });   // 20261007 ZJH 批量回调（装配器接的那一跳）
    rig.sol.setParamChanged([&](const QString&, const QString&, const QString&, const QVariant&) { ++nPerKey; });       // 20261007 ZJH 逐键回调
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr), s8(strErr));   // 20261007 ZJH 换到品种 1（refImage / modelRoi / acceptScore 都不同）
    CHECK(nBatch == 1);                                                                  // 20261007 ZJH 一次
    CHECK(nPerKey == 0);                                                                 // 20261007 ZJH 原来每个键一次
    CHECK(mapLast.contains(QStringLiteral("refImage")));                                 // 20261007 ZJH 载入的键在这一批里
    CHECK(mapLast.contains(QStringLiteral("modelRoi")));
    CHECK(mapLast.value(bvKeyEditSlot()).toString() == QStringLiteral("1/0"));           // 20261007 ZJH 记账也在同一批
    CHECK(rig.param("refImage").toString() == QStringLiteral("b.png"));                  // 20261007 ZJH 方案里确实写了
    // 20261007 ZJH 整批校验：一个键不认识就整批不写
    CHECK_FALSE(rig.sol.setParams(rig.strSt, rig.strNd, QVariantMap{{"acceptScore", 0.5}, {"noSuchKey", 1}}, reg(), &strErr));
    CHECK(rig.param("acceptScore").toDouble() == doctest::Approx(0.75));                 // 20261007 ZJH 合法的那个也没写
}

TEST_CASE("P2-5a 评审 M5 品种模板的审计摘要：改一个键只记那一处差异（精定位按 fine.lines[0].caliperNum 点名），差异多时报总数、长度有上界；坏文本只报字数") {
    QJsonObject p0 = tplOf(QStringLiteral("a.png"), 50, 60, 150, 200);                   // 20261007 ZJH 品种 0
    p0.insert("fine", QStringLiteral("{\"lines\":[{\"caliperNum\":20}]}"));             // 20261007 ZJH 精定位文本
    QJsonObject p1 = tplOf(QStringLiteral("b.png"), 70, 80, 170, 220);                   // 20261007 ZJH 品种 1
    p1.insert("candidates", QJsonArray{tplOf(QStringLiteral("b1.png"), 1, 1, 30, 30)});   // 20261007 ZJH 候补 1
    const QString strOld = compact(QJsonObject{{"0", p0}, {"1", p1}});                   // 20261007 ZJH 改前
    QJsonObject p1b = p1;                                                                // 20261007 ZJH 品种 1 候补 1 的相似度改了
    QJsonArray arr = p1b.value("candidates").toArray();
    QJsonObject c1 = arr.at(0).toObject();
    c1.insert("acceptScore", 0.42);
    arr[0] = c1;
    p1b.insert("candidates", arr);
    QJsonObject p0b = p0;                                                                // 20261007 ZJH 品种 0 的卡尺数改了
    p0b.insert("fine", QStringLiteral("{\"lines\":[{\"caliperNum\":30}]}"));
    const quartz::vision::ProductsChange chg = quartz::vision::productsChangeSummary(strOld, compact(QJsonObject{{"0", p0b}, {"1", p1b}}));   // 20261007 ZJH 摘要
    INFO(s8(chg.strTo));
    CHECK(chg.strFrom == QStringLiteral("2 个品种的模板"));
    CHECK(chg.strTo.contains(QStringLiteral("品种 1·模板 0：fine.lines[0].caliperNum 20→30")));
    CHECK(chg.strTo.contains(QStringLiteral("品种 2·候补 1：acceptScore 0.6→0.42")));
    CHECK_FALSE(chg.strTo.contains(QStringLiteral("modelRoi")));                         // 20261007 ZJH 没改的键不提
    CHECK(chg.strTo.size() < 200);                                                       // 20261007 ZJH 短
    // 20261007 ZJH 差异很多：只列前 6 处、报总数，长度有上界（不再把整段 JSON 前后各记一次）
    QJsonObject oMany;                                                                   // 20261007 ZJH 30 个品种全换训练图
    for (int k = 0; k < 30; ++k) oMany.insert(QString::number(k), tplOf(QStringLiteral("x%1.png").arg(k), 1, 1, 9, 9));
    QJsonObject oMany2;
    for (int k = 0; k < 30; ++k) oMany2.insert(QString::number(k), tplOf(QStringLiteral("y%1_%2.png").arg(k).arg(QString(200, QLatin1Char('z'))), 1, 1, 9, 9));
    const quartz::vision::ProductsChange chgMany = quartz::vision::productsChangeSummary(compact(oMany), compact(oMany2));
    CHECK(chgMany.strTo.contains(QStringLiteral("等共 30 处")));
    CHECK(chgMany.strTo.size() < 1000);                                                  // 20261007 ZJH 上界（原文是几千字）
    // 20261007 ZJH 新建 / 删除品种
    const quartz::vision::ProductsChange chgAdd = quartz::vision::productsChangeSummary(QString(), strOld);
    CHECK(chgAdd.strTo.contains(QStringLiteral("新建品种 1 的模板")));
    CHECK(quartz::vision::productsChangeSummary(QStringLiteral("{oops"), strOld).strTo.contains(QStringLiteral("不是 JSON 对象")));
}

TEST_CASE("P2-5a 评审 M6 训练某槽用该槽自己的相机参数：工位按模板切曝光、品种 1 候补 1 开 Gamma 0.5 → 编辑候补 1 时调机态工作图的 Gamma = 0.5、"
          "训练图经 Gamma 0.5 变换；模板 0 没开照节点；开了模板级曝光就提醒") {
    Rig rig;                                                                             // 20261007 ZJH 方案（品种 0 有候补 1）
    AlignRig ar;                                                                         // 20261007 ZJH 对位运行数据
    REQUIRE(ar.setUp(rig, 2, 0, true));                                                  // 20261007 ZJH 按模板切曝光开着
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(ar.pStore->editProducts([](qa::AlignProductTable* pT, QString*) {            // 20261007 ZJH 品种 0 目标侧位置 0 候补 1：Gamma 0.5、曝光 3 ms
        auto& vec = pT->vecProducts[0].target.vecShutters;
        if (vec.isEmpty()) vec.resize(2);                                                // 20261007 ZJH 防御：表按位置数建
        vec[0][1].bGammaEnable = true;
        vec[0][1].dGamma = 0.5;
        vec[0][1].bShutterEnable = true;
        vec[0][1].dShutterMs = 3.0;
        return true;
    }, &strErr));
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 1}, &strErr), s8(strErr));   // 20261007 ZJH 编辑品种 0 候补 1
    const BvSlotCamera cam = rig.pEd->slotCamera(rig.strSt, rig.strNd, BvSlotRef{0, 1});
    CHECK(cam.bKnown);
    CHECK(cam.bSearchShutter);
    CHECK(cam.bGamma);
    const QVariantMap mWork = rig.pEd->workImageParams(rig.strSt, rig.strNd);            // 20261007 ZJH 调机态工作图的取图变换参数
    CHECK(mWork.value("gamma").toDouble() == doctest::Approx(0.5));                      // 20261007 ZJH 用这一份的 Gamma（原来用节点的 1）
    CHECK(quartz::app::bvTransferActive(mWork));                                         // 20261007 ZJH 会改动图像：训练前要变换
    // 20261007 ZJH 训练图经 Gamma 0.5 变换：与直接按 Gamma 0.5 变换的结果逐像素相同，且与原图不同
    std::vector<unsigned char> vec(40 * 30);                                             // 20261007 ZJH 一张渐变图
    for (size_t i = 0; i < vec.size(); ++i) vec[i] = static_cast<unsigned char>((i * 7) % 256);
    HalconCpp::HImage img;                                                               // 20261007 ZJH 原图
    img.GenImage1("byte", 40, 30, vec.data());
    HalconCpp::HImage out, ref;                                                          // 20261007 ZJH 变换后 / 对照
    REQUIRE(quartz::app::bvTransferWorkImage(mWork, img, &out, &strErr));
    REQUIRE(quartz::app::bvTransferWorkImage(QVariantMap{{"gamma", 0.5}}, img, &ref, &strErr));
    CHECK(out.GetGrayval(10, 10).L() == ref.GetGrayval(10, 10).L());
    CHECK(out.GetGrayval(20, 33).L() == ref.GetGrayval(20, 33).L());
    CHECK(out.GetGrayval(10, 10).L() != img.GetGrayval(10, 10).L());
    CHECK(rig.pEd->cameraHint(rig.strSt, rig.strNd).contains(QStringLiteral("曝光 3000 µs")));   // 20261007 ZJH 模板级曝光：提醒（不切相机）；20261026 ZJH P2-c4：显示 µs
    // 20261007 ZJH 模板 0 没开：照节点（Gamma 缺省 1，不变换）
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr));
    CHECK(rig.pEd->workImageParams(rig.strSt, rig.strNd).value("gamma").toDouble() == doctest::Approx(1.0));
    CHECK(rig.pEd->cameraHint(rig.strSt, rig.strNd).isEmpty());
}

TEST_CASE("P2-5a 评审 m1 改工具类型后辅助点能力就地提示：品种 1 对位方式 2v2 方式 4（位置 1 要 aux0..aux1），模板 101 只出 aux0 → 提示点名；改成 102 → 不再提示") {
    Rig rig;                                                                             // 20261007 ZJH 方案（品种 0 / 1，工具类型缺省 101）
    AlignRig ar;                                                                         // 20261007 ZJH 对位运行数据
    REQUIRE(ar.setUp(rig, 2, 0));
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(ar.pStore->editProducts([](qa::AlignProductTable* pT, QString*) {            // 20261007 ZJH 品种 0：2v2 方式 4（辅助点边 1 + 定位点 2）
        pT->vecProducts[0].solve.e2v2 = qa::Align2v2Mode::AuxL1MainPosP2;
        return true;
    }, &strErr));
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr));
    const QString strWarn = rig.pEd->auxWarning(rig.strSt, rig.strNd);                   // 20261007 ZJH 101 只出 aux0
    INFO(s8(strWarn));
    CHECK(strWarn.contains(QStringLiteral("aux0..aux1")));
    CHECK(strWarn.contains(QStringLiteral("品种 1")));
    REQUIRE(rig.set("toolType", QStringLiteral("102")));                                 // 20261007 ZJH 改成线定位（出 aux0 | aux1）
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));                   // 20261007 ZJH 写回（照写）
    CHECK(rig.pEd->auxWarning(rig.strSt, rig.strNd).isEmpty());                          // 20261007 ZJH 不缺了
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));      // 20261007 ZJH 品种 1 的对位方式缺省：不要辅助点
    CHECK(rig.pEd->auxWarning(rig.strSt, rig.strNd).isEmpty());
}

TEST_CASE("P2-5a 评审 M3 模板设置窗口：按品种 BV 节点的模板级键 / 品种模板 / 记账 / 训练按钮只读、节点级键照常；「撤回」不退这几类键（不把别的目标的值写进当前目标）") {
    Rig rig;                                                                             // 20261007 ZJH 方案（按品种）
    CHECK_FALSE(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("modelRoi")).isEmpty());   // 20261007 ZJH 模板级键：锁
    CHECK_FALSE(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, bvKeyProducts()).isEmpty());             // 20261007 ZJH 品种模板：锁
    CHECK_FALSE(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("train")).isEmpty());     // 20261007 ZJH 训练：锁
    CHECK_FALSE(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("maskFile")).isEmpty());  // 20261007 ZJH 掩模：锁
    CHECK(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("rotation")).isEmpty());        // 20261007 ZJH 取图变换（节点级）：照常
    CHECK(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("fix302Aux2")).isEmpty());      // 20261007 ZJH 兼容开关：照常
    // 20261007 ZJH 开窗记快照 → 主界面「BV 模板」条换到品种 1、改训练框并写回 → 窗口「撤回」（按窗口的锁跳过）
    quartz::ui::ParamSnapshots snaps;                                                    // 20261007 ZJH 窗口的快照
    REQUIRE(snaps.take(rig.sol, rig.strSt, rig.strNd));
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr));
    REQUIRE(rig.set("modelRoi", roiOf(71, 81, 171, 221)));
    REQUIRE(rig.pEd->mirror(rig.strSt, rig.strNd, nullptr, &strErr));
    REQUIRE(rig.set("rotation", QStringLiteral("90")));                                  // 20261007 ZJH 窗口里改的节点级键
    const QString strProducts = rig.param("products").toString();                        // 20261007 ZJH 撤回前的品种模板
    const int nBack = snaps.rollback(rig.sol, reg(), nullptr, [&rig](const QString& s, const QString& n, const QString& k) {
        return !rig.pEd->setupWindowLockReason(s, n, k).isEmpty();                       // 20261007 ZJH 同窗口的跳过规则
    });
    CHECK(nBack == 1);                                                                   // 20261007 ZJH 只退了 rotation
    CHECK(rig.param("rotation").toString() == QStringLiteral("0"));                      // 20261007 ZJH 节点级键退回
    CHECK(rig.param("products").toString() == strProducts);                              // 20261007 ZJH 品种模板不退（条上写回的保住）
    CHECK(rig.param("editSlot").toString() == QStringLiteral("1/0"));                    // 20261007 ZJH 记账不退
    CHECK(rig.param("refImage").toString() == QStringLiteral("b.png"));                  // 20261007 ZJH 缓冲还是品种 1 的（没被退成品种 0 的）
    // 20261007 ZJH 不分品种的 BV 节点：窗口照常改（缓冲就是本体）
    REQUIRE(rig.set("products", QString()));
    CHECK(rig.pEd->setupWindowLockReason(rig.strSt, rig.strNd, QStringLiteral("modelRoi")).isEmpty());
}

TEST_CASE("P2-5a 评审 m5 / m6 / m11 「改模板」入口两道权限都过才切调机态；删除 / 清候补的确认话「品种 N」放句首，删最后一个如实说后果；转按品种点名品种") {
    int nAskSetup = 0, nAskParams = 0;                                                   // 20261007 ZJH 两道各被问了几次
    // 20261007 ZJH 生产态：进调机过了、改参数没过（取消登录）→ 不放行（调用方不切调机态）
    CHECK_FALSE(bvTemplateEditGate(false, [&] { ++nAskSetup; return true; }, [&] { ++nAskParams; return false; }));
    CHECK(nAskSetup == 1);
    CHECK(nAskParams == 1);
    // 20261007 ZJH 生产态：进调机没过 → 不问改参数
    CHECK_FALSE(bvTemplateEditGate(false, [&] { ++nAskSetup; return false; }, [&] { ++nAskParams; return true; }));
    CHECK(nAskParams == 1);
    // 20261007 ZJH 已在调机态：不问进调机
    CHECK(bvTemplateEditGate(true, [&] { ++nAskSetup; return false; }, [&] { return true; }));
    CHECK(nAskSetup == 2);
    // 20261007 ZJH 话术
    CHECK(bvRemoveProductAsk(2, false).startsWith(QStringLiteral("品种 3")));
    CHECK(bvRemoveProductAsk(0, true).startsWith(QStringLiteral("品种 1")));
    CHECK(bvRemoveProductAsk(0, true).contains(QStringLiteral("不分品种")));
    CHECK(bvRemoveProductAsk(0, true).contains(QStringLiteral("所有品种共用")));
    CHECK(bvClearSlotAsk(1, 2).startsWith(QStringLiteral("品种 2 的候补 2")));
    CHECK(bvConvertAsk({0, 1, 2}).contains(QStringLiteral("品种 1、2、3")));
    CHECK(bvConvertAsk({0, 1, 2, 3, 4, 5}).contains(QStringLiteral("品种 1…6")));
}

// ============================================================================
// 20261007 ZJH P2-5a 第二轮修正（复审）
// ============================================================================

namespace {

// 20261007 ZJH 把日志接到内存里收审计行（同 TestAlignImport 的 AuditCapture；结束时复位日志单例并删目录）
struct BvAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261007 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261007 ZJH 拷一份
        mutable QMutex mutex;   // 20261007 ZJH 护 lines
        QStringList lines;      // 20261007 ZJH 收到的行
    };
    BvAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_bvtpl_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261007 ZJH 日志目录
        quartz::foundation::Logger::instance().resetForTests();       // 20261007 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261007 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261007 ZJH 接上
        quartz::foundation::LoggerConfig c;                           // 20261007 ZJH 配置
        c.strDir = strDir;                                            // 20261007 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261007 ZJH 启动
    }
    ~BvAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();       // 20261007 ZJH 复位
        QDir(strDir).removeRecursively();                             // 20261007 ZJH 删目录
    }
    // 20261007 ZJH 收到的审计行（只要 audit 那一类）
    QStringList auditLines() {
        REQUIRE(quartz::foundation::Logger::instance().flush());      // 20261007 ZJH 等写线程排空
        QStringList lst;                                              // 20261007 ZJH 输出
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit"))) lst << s;        // 20261007 ZJH 审计行
        }
        return lst;                                                   // 20261007 ZJH 交回
    }
    QString strDir;                       // 20261007 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261007 ZJH 收集器
};

}  // namespace

TEST_CASE("P2-5a 复审 Minor 2 只记账（缓冲与那一份已经一致、只写 editSlot）时，审计写「记录编辑目标 品种 k · 槽 j」，不写「载入 0 个模板参数」；真载入照旧报键数") {
    BvAuditCapture cap;                                                                  // 20261007 ZJH 收审计
    Rig rig;                                                                             // 20261007 ZJH 缓冲 = 品种 0 模板 0、没记过账
    bool bReloaded = false;                                                              // 20261007 ZJH 写过没有
    QString strErr;                                                                      // 20261007 ZJH 原因
    REQUIRE_MESSAGE(rig.pEd->syncFlat(rig.strSt, rig.strNd, &bReloaded, &strErr), s8(strErr));   // 20261007 ZJH 对齐：只补记账
    CHECK(rig.param("editSlot").toString() == QStringLiteral("0/0"));                    // 20261007 ZJH 记上了
    const QString strAll = cap.auditLines().join(QLatin1Char('\n'));                    // 20261007 ZJH 全部审计
    INFO(s8(strAll));
    CHECK(strAll.contains(QStringLiteral("记录编辑目标 品种 1 · 模板 0")));            // 20261007 ZJH 说清是记账
    CHECK_FALSE(strAll.contains(QStringLiteral("载入 0 个")));                           // 20261007 ZJH 原来：「载入 0 个模板参数」
    // 20261007 ZJH 真载入（换到品种 1：训练图 / 训练框 / 相似度都不同）照旧报「载入 n 个模板参数」
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr), s8(strErr));
    CHECK(cap.auditLines().join(QLatin1Char('\n')).contains(QStringLiteral("编辑目标切到 品种 2 · 模板 0（载入 3 个模板参数）")));
}

TEST_CASE("P2-5a 复审 Minor 3 / 7 / 8：换目标盖掉没写回的缓冲改动时交出键名；「新建」转按品种的确认话区分拷当前与 BV 缺省；模板级 Gamma 的口径差异条上说") {
    Rig rig;                                                                             // 20261007 ZJH 方案（没记过账）
    QString strErr, strNote;                                                             // 20261007 ZJH 原因 / 附言
    QStringList lstDropped;                                                              // 20261007 ZJH 被盖掉的键
    // 20261007 ZJH 记过账、写回被拒（训练角下限大于上限，跨键不合法）的改动：换目标时被盖掉——点名
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr), s8(strErr));
    REQUIRE(rig.set("trainAngleLow", 30.0));                                             // 20261007 ZJH 下限 30
    REQUIRE(rig.set("trainAngleHigh", 10.0));                                            // 20261007 ZJH 上限 10（不合法：写回被拒）
    REQUIRE_MESSAGE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{1, 0}, &strErr, &strNote, &lstDropped), s8(strErr));
    INFO(s8(lstDropped.join(QLatin1Char(','))));
    CHECK(lstDropped.contains(QStringLiteral("trainAngleLow")));                         // 20261007 ZJH 点名
    CHECK(lstDropped.contains(QStringLiteral("trainAngleHigh")));
    CHECK_FALSE(strNote.isEmpty());                                                      // 20261007 ZJH 附言说丢了
    // 20261007 ZJH 写回成功的正常换目标：没有被盖掉的
    REQUIRE(rig.pEd->selectTarget(rig.strSt, rig.strNd, BvSlotRef{0, 0}, &strErr, &strNote, &lstDropped));
    CHECK(lstDropped.isEmpty());
    // 20261007 ZJH Minor 7：拷当前 / BV 缺省两种话
    CHECK(bvConvertAsk({0, 1, 2}, true, 1).contains(QStringLiteral("各拷一份现在这套")));
    const QString strDef = bvConvertAsk({0, 1, 2}, false, 1);                            // 20261007 ZJH 缺省
    CHECK(strDef.startsWith(QStringLiteral("品种 2 改用 BV 缺省")));                   // 20261007 ZJH 句首点名
    CHECK(strDef.contains(QStringLiteral("报未训练")));
    CHECK(strDef.contains(QStringLiteral("品种 1、2、3")));
    // 20261007 ZJH Minor 8：模板级 Gamma 开着时条上说口径差异（训练按这一份自己的、产线按指令起始候补的并跨指令沿用）
    AlignRig ar;                                                                         // 20261007 ZJH 对位运行数据
    REQUIRE(ar.setUp(rig, 2, 0, true));                                                  // 20261007 ZJH 按模板切曝光开着
    REQUIRE(ar.pStore->editProducts([](qa::AlignProductTable* pT, QString*) {            // 20261007 ZJH 品种 1 目标侧位置 0 模板 0：Gamma 0.7
        auto& vec = pT->vecProducts[0].target.vecShutters;
        if (vec.isEmpty()) vec.resize(2);                                                // 20261007 ZJH 防御：表按位置数建
        vec[0][0].bGammaEnable = true;
        vec[0][0].dGamma = 0.7;
        return true;
    }, &strErr));
    const QString strHint = rig.pEd->cameraHint(rig.strSt, rig.strNd);                   // 20261007 ZJH 编辑品种 1 模板 0
    INFO(s8(strHint));
    CHECK(strHint.contains(QStringLiteral("Gamma 0.7")));
    CHECK(strHint.contains(QStringLiteral("指令起始候补")));
}

TEST_CASE("P2-5a 复审 Minor 5 插件：按品种的节点递增 trainRequest 只让 editSlot 记的那一份「训练失败」的缓存作废重试——别的品种训好的模型原样留着（原来全部品种作废、各自在产线帧里重训）") {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_bvretry_") + QUuid::createUuid().toString(QUuid::WithoutBraces);   // 20261007 ZJH 临时目录
    QDir().mkpath(strDir);
    struct Guard { QString s; ~Guard() { QDir(s).removeRecursively(); } } guard{strDir};   // 20261007 ZJH 用完即删
    const HalconCpp::HImage img = textureScene(480, 360, {{40, 40, 110, 130, 7}, {200, 260, 110, 150, 99}});   // 20261007 ZJH 两块纹理
    const QString strRef = strDir + QStringLiteral("/ref.png");                          // 20261007 ZJH 品种 1 的训练图（在）
    img.WriteImage("png", 0, strRef.toUtf8().constData());
    const QString strLate = strDir + QStringLiteral("/late.png");                        // 20261007 ZJH 品种 0 的训练图（先不在：训练失败被缓存）
    const QJsonObject o0 = tplOf(strLate, 36, 36, 154, 174);                             // 20261007 ZJH 品种 0 模板 0
    const QJsonObject o1 = tplOf(strRef, 196, 256, 314, 414);                            // 20261007 ZJH 品种 1 模板 0
    qabi::ParamSet ps;                                                                   // 20261007 ZJH 节点参数
    const QVariantMap mTop = o0.toVariantMap();                                          // 20261007 ZJH 顶层 = 品种 0 模板 0
    for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) ps.set(it.key(), it.value());
    ps.set("products", compact(QJsonObject{{"0", o0}, {"1", o1}}));                      // 20261007 ZJH 品种模板
    ps.set("editSlot", QStringLiteral("0/0"));                                           // 20261007 ZJH 界面正在编辑品种 0 模板 0
    std::unique_ptr<qabi::ITool> pTool = reg().create(bvRoughLocateType());              // 20261007 ZJH 产线那份的替身
    REQUIRE(pTool);
    auto fnApply = [&](int nProduct) {   // 20261007 ZJH 按这一拍的品种下发
        qabi::ParamSet p = ps;                                                           // 20261007 ZJH 拷一份
        p.set("product", nProduct);                                                      // 20261007 ZJH 品种
        QString strE;                                                                    // 20261007 ZJH 原因
        const bool bOk = pTool->applyParams(p, &strE);                                   // 20261007 ZJH 下发
        INFO(s8(strE));
        return bOk;
    };
    bool bFound = false;                                                                 // 20261007 ZJH 找到没有
    REQUIRE(fnApply(0));                                                                 // 20261007 ZJH 装配方
    runSeq(pTool.get(), img, &bFound);                                                   // 20261007 ZJH 品种 0：训练图不在 → 训练失败（缓存住）
    CHECK_FALSE(bFound);
    REQUIRE(fnApply(1));
    const qlonglong nSeq1 = runSeq(pTool.get(), img, &bFound);                           // 20261007 ZJH 品种 1：训好
    CHECK(bFound);
    REQUIRE(nSeq1 > 0);
    REQUIRE(QFile::copy(strRef, strLate));                                               // 20261007 ZJH 训练图补上了（路径不变 = 摘要不变）
    REQUIRE(fnApply(0));
    runSeq(pTool.get(), img, &bFound);                                                   // 20261007 ZJH 同一份输入：命中失败缓存，不重试
    CHECK_FALSE(bFound);
    ps.set("trainRequest", 1);                                                           // 20261007 ZJH 界面「训练」而输入没变：递增一次
    REQUIRE(fnApply(0));
    runSeq(pTool.get(), img, &bFound);                                                   // 20261007 ZJH 品种 0 那一份重试：这次训成
    CHECK(bFound);
    REQUIRE(fnApply(1));
    CHECK(runSeq(pTool.get(), img, &bFound) == nSeq1);                                   // 20261007 ZJH 品种 1 的模型没被作废（原来全部作废重训，序号会变）
    CHECK(bFound);
}
