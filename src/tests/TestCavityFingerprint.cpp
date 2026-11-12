// 20261112 ZJH 走查三（穴位「模型改过」误报）：穴位示教时存的模型指纹（cavityFp）只该反映「决定件位置的内容」——
// 每份模板的参考图、模型区、原点；模板的名字、改名、启停、单模板 / 清单两种写法之间的等价转换都不该让它变。
// 原算法把整串 templates 参数（名字、启停、写法都在里面）算进去，所以单模板加第二份 / 改名 / 启停之后已示教的穴位被误报。
// 本文件钉：① 新算法下这些「不改内容的操作」指纹不变；② 真改了模型（换参考图、改模型区、原点变、多训一份、重训计数）指纹照变（报警没修没）；
// ③ 老指纹（10-29 之前的 v0、10-29 起的 v1）在内容没变时仍认，内容变了不认；④ 装载时把 v0 / v1 换成新算法的值
#include <doctest/doctest.h>
#include "InstanceRegions.h"
#include "ParamSet.h"
#include "PluginHost.h"          // 访问层用例要真注册表（规格缺省）
#include "Solution.h"
#include "TemplateAccess.h"      // 新增 / 删除 / 改名 / 启停模板时顺带换穴位指纹
#include "TemplateEntries.h"
#include "TemplateList.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

using namespace quartz::abi;
using namespace quartz::vision;

namespace {

// 20261112 ZJH 模型框 {r1,c1,r2,c2}
QVariantMap fpRoi(double r1, double c1, double r2, double c2) {
    return QVariantMap{{QStringLiteral("r1"), r1}, {QStringLiteral("c1"), c1}, {QStringLiteral("r2"), r2}, {QStringLiteral("c2"), c2}};
}

// 20261112 ZJH 清单里的一份（TemplateList 的写法：name / on / refImage / modelRoi，可选 origin）
QJsonObject fpSlot(const QString& strName, bool bOn, const QString& strRef, const QVariantMap& roi, bool bOrigin = false, double dRow = 0.0, double dCol = 0.0) {
    QJsonObject o;
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("on"), bOn);
    o.insert(QStringLiteral("refImage"), strRef);
    o.insert(QStringLiteral("modelRoi"), QJsonObject::fromVariantMap(roi));
    if (bOrigin) o.insert(QStringLiteral("origin"), QJsonObject{{QStringLiteral("row"), dRow}, {QStringLiteral("col"), dCol}});
    return o;
}
// 20261112 ZJH 清单串（Compact）
QString fpList(const QVector<QJsonObject>& vecSlots) {
    QJsonArray arr;
    for (const QJsonObject& o : vecSlots) arr.push_back(o);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

// 20261112 ZJH 形状匹配的一份参数：节点级平键 + 清单 + 节点级原点偏移（键一律显式写，不依赖规格缺省）
ParamSet fpShape(const QString& strRef, const QVariantMap& roi, const QString& strTemplates = QString(), double dOriginRow = 0.0, double dOriginCol = 0.0, int nTrainRequest = 1) {
    ParamSet ps;
    ps.set(QStringLiteral("refImage"), strRef);
    ps.set(QStringLiteral("modelFile"), QString());
    ps.set(QStringLiteral("modelRoi"), roi);
    ps.set(QStringLiteral("trainRequest"), nTrainRequest);
    ps.set(QStringLiteral("templates"), strTemplates);
    ps.set(QStringLiteral("originRow"), dOriginRow);
    ps.set(QStringLiteral("originCol"), dOriginCol);
    return ps;
}

// 20261112 ZJH 指纹本体，**逐字复刻**旧两种算法（不调生产代码，钉的就是「老指纹还认」这条契约）：
// 键 = 值，0x1F 连接，MD5 前 16 位；bLegacy 真 = 10-29 之前（复合值取空串）；假 = 10-29 起（复合值取紧凑 JSON）
QString fpOld(const QString& strType, const ParamSet& ps, bool bLegacy) {
    QStringList lstKeys = {QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("trainRequest")};
    if (strType == QLatin1String("ShapeMatch")) lstKeys << QStringLiteral("templates") << QStringLiteral("originRow") << QStringLiteral("originCol");
    QStringList lstVals;
    for (const QString& k : lstKeys) {
        const QVariant v = ps.value(k);
        QString s;
        if (v.typeId() == QMetaType::QVariantMap && !bLegacy) s = QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
        else if (v.typeId() == QMetaType::QVariantMap) s = QString();
        else s = v.toString();
        lstVals << k + QLatin1Char('=') + s;
    }
    return QString::fromLatin1(QCryptographicHash::hash(lstVals.join(QLatin1Char('\x1f')).toUtf8(), QCryptographicHash::Md5).toHex().left(16));
}

const QString kShape = QStringLiteral("ShapeMatch");
QString fpNow(const ParamSet& ps) { return cavityModelFingerprint(kShape, ps, nullptr); }

}   // namespace

TEST_CASE("walkfix3 指纹：单模板与「只有第 0 份且内容相同的清单」算出同一个值；名字、改名、启停不改指纹；加一份没训练的空模板不改指纹") {
    const QVariantMap roi = fpRoi(10, 20, 110, 120);
    const QString strSingle = fpNow(fpShape(QStringLiteral("a.png"), roi));
    // ---- 单模板 → 清单（平键照旧留着当编辑缓冲）----
    const ParamSet psOneSlot = fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi)}));
    CHECK(fpNow(psOneSlot) == strSingle);
    // ---- 改名 ----
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("另一个名字"), true, QStringLiteral("a.png"), roi)}))) == strSingle);
    // ---- 停用这一份 ----
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), false, QStringLiteral("a.png"), roi)}))) == strSingle);
    // ---- 单模板加第二份（新增的是停用、没有参考图的空模板）----
    const QString strTwo = fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi), fpSlot(QStringLiteral("模板2"), false, QString(), fpRoi(0, 0, 50, 50))});
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, strTwo)) == strSingle);
    // ---- 单模板没训练过（没有参考图）：加第二份之后仍同值 ----
    const QString strBlank = fpNow(fpShape(QString(), fpRoi(0, 0, 0, 0)));
    const QString strBlankTwo = fpList({fpSlot(QStringLiteral("模板"), false, QString(), fpRoi(0, 0, 0, 0)), fpSlot(QStringLiteral("模板2"), false, QString(), fpRoi(0, 0, 50, 50))});
    CHECK(fpNow(fpShape(QString(), fpRoi(0, 0, 0, 0), strBlankTwo)) == strBlank);
    // ---- 平键里的整数 / 小数写法不同不算改过 ----
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), QVariantMap{{QStringLiteral("r1"), 10}, {QStringLiteral("c1"), 20}, {QStringLiteral("r2"), 110}, {QStringLiteral("c2"), 120}})) == strSingle);
}

TEST_CASE("walkfix3 指纹：真改了模型照样变——换参考图、改模型区、原点变（节点级 / 这一份自己的）、多训一份、重训计数、模型文件") {
    const QVariantMap roi = fpRoi(10, 20, 110, 120);
    const QString strBase = fpNow(fpShape(QStringLiteral("a.png"), roi));
    CHECK(fpNow(fpShape(QStringLiteral("b.png"), roi)) != strBase);                                  // 换参考图（重训每次都换路径）
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), fpRoi(30, 20, 130, 120))) != strBase);              // 改模型区
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, QString(), 3.0, 0.0)) != strBase);             // 节点级原点偏移变
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, QString(), 0.0, -2.5)) != strBase);
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, QString(), 0.0, 0.0, 2)) != strBase);          // 重训计数
    ParamSet psFile = fpShape(QStringLiteral("a.png"), roi);
    psFile.set(QStringLiteral("modelFile"), QStringLiteral("别处训好的.shm"));
    CHECK(fpNow(psFile) != strBase);                                                                  // 换了模型文件
    // ---- 清单写法下同样要报 ----
    const QString strOne = fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi)});
    const QString strOneNow = fpNow(fpShape(QStringLiteral("a.png"), roi, strOne));
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("b.png"), roi)}))) != strOneNow);                        // 这一份换了参考图
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), fpRoi(11, 20, 110, 120))}))) != strOneNow);   // 这一份改了模型区
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 60.0)}))) != strOneNow);       // 这一份设了自己的原点
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 60.0)})))
          != fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 61.0)}))));            // 自己的原点又挪了
    // 多训出第二份（有参考图）= 件的找法变了：要报
    const QString strTrainedTwo = fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi), fpSlot(QStringLiteral("模板2"), true, QStringLiteral("c.png"), roi)});
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, strTrainedTwo)) != strOneNow);
    // 第二份换了参考图 / 改了框，也要报
    const QString strTrainedTwoB = fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi), fpSlot(QStringLiteral("模板2"), true, QStringLiteral("d.png"), roi)});
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, strTrainedTwoB)) != fpNow(fpShape(QStringLiteral("a.png"), roi, strTrainedTwo)));
    // 这一份自己的原点是参考图上的绝对位置，节点级偏移是相对重心的量：同一对数字写在两处不是同一件事，不能混成一个值
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 60.0)}), 0.0, 0.0))
          != fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi)}), 50.0, 60.0)));
    // 第 0 份有自己的原点时，节点级原点偏移不再影响它（它不用）：不报
    CHECK(fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 60.0)}), 7.0, 8.0))
          == fpNow(fpShape(QStringLiteral("a.png"), roi, fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi, true, 50.0, 60.0)}), 0.0, 0.0)));
}

TEST_CASE("walkfix3 指纹：灰度匹配 / 形变匹配的指纹算法不变（与 10-29 起的 v1 逐字一致）") {
    ParamSet ps;
    ps.set(QStringLiteral("refImage"), QStringLiteral("a.png"));
    ps.set(QStringLiteral("modelFile"), QString());
    ps.set(QStringLiteral("modelRoi"), fpRoi(10, 20, 110, 120));
    ps.set(QStringLiteral("trainRequest"), 1);
    CHECK(cavityModelFingerprint(QStringLiteral("NccMatch"), ps, nullptr) == fpOld(QStringLiteral("NccMatch"), ps, false));
    ParamSet psD = ps;
    psD.set(QStringLiteral("mode"), QStringLiteral("local"));
    // 形变匹配另加模式：这里只核「改了模式指纹变」，不复刻
    ParamSet psD2 = psD;
    psD2.set(QStringLiteral("mode"), QStringLiteral("perspective"));
    CHECK(cavityModelFingerprint(QStringLiteral("DeformableMatch"), psD, nullptr) != cavityModelFingerprint(QStringLiteral("DeformableMatch"), psD2, nullptr));
}

TEST_CASE("walkfix3 指纹兼容：老指纹（v0 / v1）在内容没变时仍认，内容变了不认；两种老指纹按各自的算法对") {
    const QVariantMap roi = fpRoi(10, 20, 110, 120);
    const QString strTwo = fpList({fpSlot(QStringLiteral("模板"), true, QStringLiteral("a.png"), roi), fpSlot(QStringLiteral("模板2"), false, QString(), fpRoi(0, 0, 50, 50))});
    // ---- 单模板、清单两种写法，各存 v0 / v1 / v2 ----
    for (const QString& strTemplates : {QString(), strTwo}) {
        const ParamSet ps = fpShape(QStringLiteral("a.png"), roi, strTemplates, 1.0, 2.0);
        for (const bool bLegacy : {true, false}) {
            INFO("清单写法 " << (strTemplates.isEmpty() ? "单模板" : "清单") << "，" << (bLegacy ? "v0" : "v1"));
            const QString strStored = fpOld(kShape, ps, bLegacy);   // 示教那一刻按老算法存的
            CHECK(cavityFingerprintMatches(strStored, kShape, ps, nullptr));   // 内容没变：认
            CHECK_FALSE(cavityFingerprintMatches(strStored, kShape, fpShape(QStringLiteral("b.png"), roi, strTemplates, 1.0, 2.0), nullptr));          // 换了参考图：不认
            CHECK_FALSE(cavityFingerprintMatches(strStored, kShape, fpShape(QStringLiteral("a.png"), roi, strTemplates, 1.5, 2.0), nullptr));          // 原点变了：不认
            CHECK_FALSE(cavityFingerprintMatches(strStored, kShape, fpShape(QStringLiteral("a.png"), roi, strTemplates, 1.0, 2.0, 2), nullptr));       // 重训过：不认
        }
        CHECK(cavityFingerprintMatches(fpNow(ps), kShape, ps, nullptr));   // 新算法存的：认
    }
}

TEST_CASE("walkfix3 指纹兼容：装载升级把 v0 / v1 换成新算法的值；真过期的与没存的不碰；幂等；换成新值之后改名 / 启停不再误报") {
    const QVariantMap roi = fpRoi(10, 20, 110, 120);
    const ParamSet psSingle = fpShape(QStringLiteral("a.png"), roi);
    Flow flow;
    FlowNode nV1;   // 20261112 ZJH 10-29 起存的 v1、没改过
    nV1.strName = QStringLiteral("v1");
    nV1.strType = kShape;
    nV1.params = psSingle;
    nV1.params.set(QStringLiteral("cavityFp"), fpOld(kShape, psSingle, false));
    FlowNode nV0 = nV1;   // 20261112 ZJH 10-29 之前存的 v0、没改过
    nV0.strName = QStringLiteral("v0");
    nV0.params.set(QStringLiteral("cavityFp"), fpOld(kShape, psSingle, true));
    FlowNode nStale = nV1;   // 20261112 ZJH v1 存的、之后重训过：真过期
    nStale.strName = QStringLiteral("stale");
    nStale.params.set(QStringLiteral("trainRequest"), 2);
    FlowNode nNone = nV1;    // 20261112 ZJH 没存
    nNone.strName = QStringLiteral("none");
    nNone.params.set(QStringLiteral("cavityFp"), QString());
    flow.nodes << nV1 << nV0 << nStale << nNone;
    const QString strStaleBefore = flow.nodes[2].params.value(QStringLiteral("cavityFp")).toString();
    CHECK(upgradeLegacyCavityFingerprints(flow, nullptr) == 2);   // 20261112 ZJH 换了两个（v1、v0）
    CHECK(flow.nodes[0].params.value(QStringLiteral("cavityFp")).toString() == fpNow(psSingle));
    CHECK(flow.nodes[1].params.value(QStringLiteral("cavityFp")).toString() == fpNow(psSingle));
    CHECK(flow.nodes[2].params.value(QStringLiteral("cavityFp")).toString() == strStaleBefore);    // 20261112 ZJH 真过期的留着给体检报
    CHECK(flow.nodes[3].params.value(QStringLiteral("cavityFp")).toString().isEmpty());
    CHECK(upgradeLegacyCavityFingerprints(flow, nullptr) == 0);   // 20261112 ZJH 幂等
    // ---- 换成新值之后：单模板加第二份并改名、启停，都不再报 ----
    FlowNode& n = flow.nodes[0];
    n.params.set(QStringLiteral("templates"), fpList({fpSlot(QStringLiteral("改过的名字"), false, QStringLiteral("a.png"), roi), fpSlot(QStringLiteral("模板2"), false, QString(), fpRoi(0, 0, 50, 50))}));
    CHECK(cavityFingerprintMatches(n.params.value(QStringLiteral("cavityFp")).toString(), kShape, n.params, nullptr));
    // ---- 但真换了参考图还是报 ----
    n.params.set(QStringLiteral("refImage"), QStringLiteral("b.png"));
    n.params.set(QStringLiteral("templates"), fpList({fpSlot(QStringLiteral("改过的名字"), false, QStringLiteral("b.png"), roi)}));
    CHECK_FALSE(cavityFingerprintMatches(n.params.value(QStringLiteral("cavityFp")).toString(), kShape, n.params, nullptr));
}

// ============================================================================
// 访问层：改模板清单（新增 / 删除 / 改名 / 启停 / 训练某一份）的同一批里，顺带把老算法存的穴位指纹换成现行算法的值——
// 只在「改之前对得上、改之后现行算法的值不变」时才换；真改了模型的（训练出第二份、换了参考图）照旧留着让体检报
// ============================================================================
namespace {

quartz::vision::ToolRegistry& fpRegistry() {
    static quartz::vision::ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20261112 ZJH 一个检测工位、一个单模板形状匹配节点（已训练：有参考图与模型框；示教过穴位：cavityFp 由调用方给）
quartz::vision::Solution fpSolution(const QString& strStoredFp) {
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("指纹"));
    quartz::vision::StationDef st;
    st.strName = QStringLiteral("工位1");
    quartz::vision::FlowNode n;
    n.strName = QStringLiteral("节点");
    n.strType = QStringLiteral("ShapeMatch");
    n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/节点.v1.ref.png"));
    n.params.set(QStringLiteral("modelRoi"), fpRoi(10, 20, 110, 120));
    n.params.set(QStringLiteral("modelFile"), QString());            // 20261112 ZJH 指纹涉及的键一律显式写（老算法按「写了的值」算，注册表的规格缺省不参与对不上）
    n.params.set(QStringLiteral("trainRequest"), 1);
    n.params.set(QStringLiteral("templates"), QString());
    n.params.set(QStringLiteral("originRow"), 0.0);
    n.params.set(QStringLiteral("originCol"), 0.0);
    n.params.set(QStringLiteral("cavities"), QStringLiteral("[{\"r\":50,\"c\":60}]"));
    n.params.set(QStringLiteral("cavityFp"), strStoredFp);
    st.flow.nodes << n;
    sol.stations.push_back(st);
    return sol;
}
const quartz::vision::FlowNode* fpNode(const quartz::vision::Solution& sol) { return sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("节点")); }
bool fpFresh(const quartz::vision::Solution& sol) {   // 20261112 ZJH 存的指纹此刻认不认（体检与穴位页用的就是这个判定）
    const quartz::vision::FlowNode* p = fpNode(sol);
    return cavityFingerprintMatches(p->params.value(QStringLiteral("cavityFp")).toString(), p->strType, p->params, &fpRegistry());
}
quartz::ui::TemplateEntry fpEntry(int nTemplate, const QString& strName) {
    quartz::ui::TemplateEntry e;
    e.strStation = QStringLiteral("工位1");
    e.strNode = QStringLiteral("节点");
    e.strToolType = QStringLiteral("ShapeMatch");
    e.eKind = quartz::ui::TrainKind::Template;
    e.nTemplate = nTemplate;
    e.strTemplate = strName;
    return e;
}

}   // namespace

TEST_CASE("walkfix3 访问层：单模板加第二份 / 改名 / 启停 / 删空模板之后，老算法（v0 / v1）存的穴位指纹换成现行值、体检不再报；已是现行值的原样；本来就过期的不碰；没示教的不凭空写") {
    using namespace quartz;
    QString strErr;
    // 20261112 ZJH 示教那一刻的参数（单模板），三种存法：v1、v0、现行
    const vision::Solution solProbe = fpSolution(QString());
    const abi::ParamSet psTaught = fpNode(solProbe)->params;
    const QString strV1 = fpOld(kShape, psTaught, false);
    const QString strV0 = fpOld(kShape, psTaught, true);
    const QString strNow = cavityModelFingerprint(kShape, psTaught, &fpRegistry());
    for (const QString& strStored : {strV1, strV0}) {
        INFO("存的指纹 ", strStored.toStdString());
        vision::Solution sol = fpSolution(strStored);
        REQUIRE(fpFresh(sol));   // 20261112 ZJH 夹具：加之前认
        // ---- 单模板加第二份（收成清单的第 0 份 + 一份停用的空模板）----
        REQUIRE(ui::addTemplateItem(&sol, fpRegistry(), QStringLiteral("工位1"), QStringLiteral("节点"), &strErr) == 1);
        CHECK(fpFresh(sol));   // 20261112 ZJH 加完不报「模型改过」
        CHECK(fpNode(sol)->params.value(QStringLiteral("cavityFp")).toString() == cavityModelFingerprint(kShape, fpNode(sol)->params, &fpRegistry()));   // 20261112 ZJH 存的就是现行算法的值
        const QVector<ui::TemplateItem> vec = ui::parseTemplates(fpNode(sol)->params.value(ui::keyTemplates()).toString());
        REQUIRE(vec.size() == 2);
        // ---- 改名、启停（停用 → 启用）----
        REQUIRE(ui::renameTemplateItem(&sol, fpRegistry(), fpEntry(0, vec[0].strName), QStringLiteral("另一个名字"), &strErr));
        CHECK(fpFresh(sol));
        REQUIRE(ui::setTemplateEnabled(&sol, fpRegistry(), fpEntry(0, QStringLiteral("另一个名字")), false, &strErr));
        CHECK(fpFresh(sol));
        REQUIRE(ui::setTemplateEnabled(&sol, fpRegistry(), fpEntry(0, QStringLiteral("另一个名字")), true, &strErr));
        CHECK(fpFresh(sol));
        // ---- 删掉没训练过的空模板：件的找法没变，不报 ----
        REQUIRE(ui::removeTemplateItem(&sol, fpRegistry(), fpEntry(1, vec[1].strName), &strErr));
        CHECK(fpFresh(sol));
    }
    // ---- 存的已经是现行值：原样不动 ----
    {
        vision::Solution sol = fpSolution(strNow);
        REQUIRE(ui::addTemplateItem(&sol, fpRegistry(), QStringLiteral("工位1"), QStringLiteral("节点"), &strErr) == 1);
        CHECK(fpNode(sol)->params.value(QStringLiteral("cavityFp")).toString() == strNow);
        CHECK(fpFresh(sol));
    }
    // ---- 本来就过期的（示教之后重训过）：不碰，照旧报 ----
    {
        vision::Solution sol = fpSolution(strV1);
        QString strErr2;
        REQUIRE(sol.setParam(QStringLiteral("工位1"), QStringLiteral("节点"), QStringLiteral("trainRequest"), 5, fpRegistry(), &strErr2));   // 20261112 ZJH 示教之后重训过
        REQUIRE_FALSE(fpFresh(sol));
        REQUIRE(ui::addTemplateItem(&sol, fpRegistry(), QStringLiteral("工位1"), QStringLiteral("节点"), &strErr) == 1);
        CHECK(fpNode(sol)->params.value(QStringLiteral("cavityFp")).toString() == strV1);   // 20261112 ZJH 没被换成「看起来新鲜」的值
        CHECK_FALSE(fpFresh(sol));
    }
    // ---- 没示教（没存指纹）：不凭空写一个 ----
    {
        vision::Solution sol = fpSolution(QString());
        REQUIRE(ui::addTemplateItem(&sol, fpRegistry(), QStringLiteral("工位1"), QStringLiteral("节点"), &strErr) == 1);
        CHECK(fpNode(sol)->params.value(QStringLiteral("cavityFp")).toString().isEmpty());
    }
}

TEST_CASE("walkfix3 访问层：真改了模型照样报——加完之后训练出第二份（有参考图）、第 0 份换了参考图；删回去内容与示教时相同则认") {
    using namespace quartz;
    QString strErr;
    vision::Solution sol = fpSolution(fpOld(kShape, fpNode(fpSolution(QString()))->params, false));
    REQUIRE(ui::addTemplateItem(&sol, fpRegistry(), QStringLiteral("工位1"), QStringLiteral("节点"), &strErr) == 1);
    REQUIRE(fpFresh(sol));
    QVector<ui::TemplateItem> vec = ui::parseTemplates(fpNode(sol)->params.value(ui::keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    // ---- 第二份训练出来（写了参考图、启用）：多了一份能找件的模板，要报 ----
    REQUIRE(ui::writeEntryModel(&sol, fpRegistry(), fpEntry(1, vec[1].strName),
                                QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/节点.模板2.v1.ref.png")}, {QStringLiteral("modelRoi"), fpRoi(5, 6, 70, 80)}, {QStringLiteral("on"), true}},
                                QString(), &strErr));
    CHECK_FALSE(fpFresh(sol));
    // ---- 删掉训练过的第二份：回到一份，内容与示教时相同——认（内容真的一样）----
    vec = ui::parseTemplates(fpNode(sol)->params.value(ui::keyTemplates()).toString());
    REQUIRE(ui::removeTemplateItem(&sol, fpRegistry(), fpEntry(1, vec[1].strName), &strErr));
    CHECK(fpFresh(sol));
    // ---- 第 0 份换了参考图（重训）：要报 ----
    vec = ui::parseTemplates(fpNode(sol)->params.value(ui::keyTemplates()).toString());
    REQUIRE(ui::writeEntryModel(&sol, fpRegistry(), fpEntry(0, vec[0].strName), QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/节点.v2.ref.png")}}, QString(), &strErr));
    CHECK_FALSE(fpFresh(sol));
}
