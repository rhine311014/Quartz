// 20260919 ZJH 模板存/装载（用户 09-19 点名看创科后定的第一优先；创科的模板列表、奥普特的模板编辑页、
// 大恒 QShapeModelTeachWidget 三家都有，我们此前没有）。这一组用例钉四件事：
//   ① **往返**：存出去再装回另一个节点，建模参数一个不少地跟过去；
//   ② **该带的带、不该带的不带**——查找参数（最低分数、角度范围）与判定上下限**不跟着走**。
//      这一条是本组最要紧的：模板跑到另一条产线上，把人家调好的现场设置覆盖掉，是那种
//      "装上之后一切看着正常、只是结果不对"的错；
//   ③ 资产按**目的地节点**命名拷进本方案的 assets，不留指向来源的路径；
//   ④ 算子类型对不上当场拒绝，版本对不上当场拒绝。
#include <doctest/doctest.h>

#include "Paths.h"
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateBundle.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {

// 20260919 ZJH 把 Paths 的根换到临时目录再跑：importTemplate 会往 <root>/recipes/assets 写文件，
// 用真实的 recipes 目录跑测试会污染用户的方案目录（现场那份方案就在 exe 旁边）
struct RootGuard {
    QString strOld;
    explicit RootGuard(const QString& strNew) : strOld(foundation::Paths::root()) {
        foundation::Paths::setRoot(strNew);
    }
    ~RootGuard() { foundation::Paths::setRoot(strOld); }
};

ToolRegistry& reg() {
    static ToolRegistry s_reg;
    static bool s_bInit = false;
    if (!s_bInit) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        s_bInit = true;
    }
    return s_reg;
}

// 造一个有两个形状匹配节点的方案：甲用来存，乙用来装
Solution twoShapeNodes() {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    for (const char* szName : {"甲", "乙"}) {
        FlowNode n;
        n.strName = QString::fromUtf8(szName);
        n.strType = QStringLiteral("ShapeMatch");
        pDef->flow.nodes.push_back(n);
    }
    // 20260919 ZJH 再加一个**非模板类**节点：下面要验"这个算子没有模板可存"与"类型对不上"两条。
    // 默认方案里只有一个 Template 节点，不含判定——用例第一版就是假定它在，结果两条断言撞的是
    // "节点不在方案里"这句完全不同的话
    FlowNode j;
    j.strName = QStringLiteral("判定");
    j.strType = QStringLiteral("Judge");
    pDef->flow.nodes.push_back(j);
    return s;
}

// 在 <root>/recipes 下造一张参考图，返回相对路径
QString makeRefImage(const QString& strStation, const QString& strNode) {
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(strStation, strNode);
    const QString strFull = foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strFull).absolutePath());
    QImage img(64, 48, QImage::Format_Grayscale8);
    img.fill(90);
    REQUIRE(img.save(strFull));
    return strRel;
}

}   // namespace

TEST_CASE("TemplateBundle 09-19: 存出去再装回来——建模参数跟着走") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");
    QString strErr;
    QStringList lstFixes;

    // 甲：建好一份模板（参考图 + 模型区 + 两个建模参数）
    const QString strRefRel = makeRefImage(strStation, QStringLiteral("甲"));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("refImage"), strRefRel, reg(), &strErr, &lstFixes));
    const QVariantMap roi{{QStringLiteral("r1"), 5.0}, {QStringLiteral("c1"), 6.0},
                          {QStringLiteral("r2"), 40.0}, {QStringLiteral("c2"), 50.0}};
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("modelRoi"), roi, reg(), &strErr, &lstFixes));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("contrast"), 77, reg(), &strErr, &lstFixes));
    // 20260919 ZJH 顺手把两个**不该跟着走**的也改掉，下面要验它们留在原地
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("minScore"), 0.88, reg(), &strErr, &lstFixes));

    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE_MESSAGE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strPkg + QStringLiteral("/template.json")));
    CHECK(QFile::exists(strPkg + QStringLiteral("/ref.png")));

    // 乙：装上
    // 先把乙的最低分数调成另一个值，验证装载**不会**覆盖它
    REQUIRE(s.setParam(strStation, QStringLiteral("乙"), QStringLiteral("minScore"), 0.55, reg(), &strErr, &lstFixes));
    strErr.clear();
    REQUIRE_MESSAGE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), strPkg, &strErr), strErr.toStdString());

    const FlowNode* pB = s.station(strStation)->flow.node(QStringLiteral("乙"));
    REQUIRE(pB);
    // ① 建模参数跟过来了
    CHECK(pB->params.value(QStringLiteral("contrast")).toInt() == 77);
    const QVariantMap roiB = pB->params.value(QStringLiteral("modelRoi")).toMap();
    CHECK(roiB.value(QStringLiteral("r1")).toDouble() == doctest::Approx(5.0));
    CHECK(roiB.value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));
    // ② 20260919 ZJH 本组最要紧的一条：查找参数**留在原地**。
    // 模板跑到另一条产线上把人家调好的最低分数覆盖掉，是"装上之后一切看着正常、只是结果不对"的错
    CHECK(pB->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.55));
    // ③ 资产按目的地节点命名，且文件真的在
    const QString strRefB = pB->params.value(QStringLiteral("refImage")).toString();
    CHECK(strRefB.contains(QStringLiteral("乙")));
    CHECK_FALSE(strRefB.contains(QStringLiteral("甲")));
    CHECK(QFile::exists(foundation::Paths::recipes() + QLatin1Char('/') + strRefB));
    // modelFile 被清空：它是训练产物的落脚点，指着来源节点没有意义
    CHECK(pB->params.value(QStringLiteral("modelFile")).toString().isEmpty());
}

TEST_CASE("TemplateBundle 09-19: 没建过模不给存；类型对不上、版本对不上都当场拒绝") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");
    QString strWhyNot;

    // ① 还没建过模：不给存，并说清原因
    CHECK_FALSE(canExportTemplate(s, reg(), strStation, QStringLiteral("甲"), &strWhyNot));
    CHECK(strWhyNot.contains(QStringLiteral("还没建过模")));

    // ② 不是模板类算子（判定节点没有 refImage）：也不给存，但说的是另一句话
    CHECK_FALSE(canExportTemplate(s, reg(), strStation, QStringLiteral("判定"), &strWhyNot));
    CHECK(strWhyNot.contains(QStringLiteral("没有模板")));

    // 建一份能导出的
    QString strErr;
    QStringList lstFixes;
    const QString strRefRel = makeRefImage(strStation, QStringLiteral("甲"));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("refImage"), strRefRel, reg(), &strErr, &lstFixes));
    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr));

    // ③ 装到类型不同的节点上：拒绝，并把两边类型都点名
    CHECK_FALSE(importTemplate(s, reg(), strStation, QStringLiteral("判定"), strPkg, &strErr));
    CHECK(strErr.contains(QStringLiteral("ShapeMatch")));
    CHECK(strErr.contains(QStringLiteral("Judge")));

    // ④ 版本改坏：拒绝
    {
        QFile f(strPkg + QStringLiteral("/template.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        o.insert(QStringLiteral("version"), 99);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(QJsonDocument(o).toJson());
        f.close();
    }
    CHECK_FALSE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), strPkg, &strErr));
    CHECK(strErr.contains(QStringLiteral("版本")));

    // ⑤ 随便一个目录不是模板包：说人话，不是一句 false
    CHECK_FALSE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), tmp.path(), &strErr));
    CHECK(strErr.contains(QStringLiteral("template.json")));
}

TEST_CASE("TemplateBundle 09-19: 跟着走的参数组是明面上的一张表") {
    // 20260919 ZJH 这张表等于"什么算模板的一部分"的定义。改它之前要想清楚装到另一条产线上
    // 会不会盖掉人家的现场设置——用例把它钉住，改动会在这里显形
    const QStringList lst = templateParamGroups();
    CHECK(lst.contains(QStringLiteral("模型")));
    CHECK(lst.contains(QStringLiteral("建模")));
    CHECK(lst.contains(QStringLiteral("负区域")));
    CHECK(lst.contains(QStringLiteral("原点")));
    CHECK_FALSE(lst.contains(QStringLiteral("查找")));   // 在哪用、用多严：工位的事
    CHECK_FALSE(lst.contains(QStringLiteral("判定")));
    CHECK_FALSE(lst.contains(QStringLiteral("输入")));
    // 20260920 ZJH **「多模板」组绝不能进这张表**。轮廓匹配的 templates 参数（一个节点挂几份模板的那张清单）
    // 住在这个组里。模板包是按组**整组搬运**的，所以它一旦进表：装一个单模板包，就会把目的地节点的
    // 整张清单连同里面指向源节点资产的路径一起覆盖掉——本来配了三个模板的工位，装完只剩人家那一个，
    // 而且那一个指向的参考图在本机根本不存在。这条断言拦的就是"顺手把 templates 挪回「模型」组"
    CHECK_FALSE(lst.contains(QStringLiteral("多模板")));
}

// 20260920 ZJH 上一条钉的是那张表，这一条钉的是**后果**：真走一遍存→装，确认目的地节点的模板清单
// 没有被源节点的覆盖。表对了但搬运代码换了写法（比如哪天改成按键名白名单）时，只有这一条会亮
TEST_CASE("TemplateBundle 09-20: 装模板包不会动目的地节点的多模板清单") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");
    QString strErr;
    QStringList lstFixes;

    // 甲（源）挂一个模板，乙（目的地）挂三个，两张清单的内容**完全不同**
    const QString strSrcTpl = QStringLiteral(R"([{"name":"源上的那一个","refImage":"D:/源机器/a.png"}])");
    const QString strDstTpl = QStringLiteral(R"([{"name":"甲件","refImage":"E:/本机/1.png"},)"
                                             R"({"name":"乙件","refImage":"E:/本机/2.png"},)"
                                             R"({"name":"丙件","refImage":"E:/本机/3.png"}])");
    // 20260920 ZJH 直接写进 node.params：走 setParam 会触发 fromSet 的跨键校验（参考图得真存在），
    // 而本条要验的是**搬运**这一步，不是参数校验那一步——造真图会把用例的重点搅浑
    s.station(strStation)->flow.node(QStringLiteral("甲"))->params.set(QStringLiteral("templates"), strSrcTpl);
    s.station(strStation)->flow.node(QStringLiteral("乙"))->params.set(QStringLiteral("templates"), strDstTpl);

    // 甲还得有一份正常的单模板资产，否则"没建过模不给存"那条会先把导出拦下来
    const QString strRefRel = makeRefImage(strStation, QStringLiteral("甲"));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("refImage"), strRefRel, reg(), &strErr, &lstFixes));
    const QVariantMap roi{{QStringLiteral("r1"), 5.0}, {QStringLiteral("c1"), 6.0},
                          {QStringLiteral("r2"), 40.0}, {QStringLiteral("c2"), 50.0}};
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("modelRoi"), roi, reg(), &strErr, &lstFixes));

    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE_MESSAGE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr), strErr.toStdString());
    strErr.clear();
    REQUIRE_MESSAGE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), strPkg, &strErr), strErr.toStdString());

    // 要害：乙的清单**原封不动**。它跟着走了的话，这台机器上三个模板的工位会只剩一个，
    // 且那一个指向 D:/源机器/a.png —— 本机没有这个文件
    const FlowNode* pB = s.station(strStation)->flow.node(QStringLiteral("乙"));
    REQUIRE(pB);
    CHECK(pB->params.value(QStringLiteral("templates")).toString() == strDstTpl);
    // 顺带钉住反面：源的那张清单没有被写进包里（写进去了就说明它进了搬运范围）
    QFile f(strPkg + QStringLiteral("/template.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK_FALSE(QString::fromUtf8(f.readAll()).contains(QStringLiteral("源上的那一个")));
}

// 20260922 ZJH 措辞的诚实性：配了模板清单的节点，参考图与资产都在清单的每一条里、节点级那几个键本来就是空的。
// 对这种节点说「还没建过模」是**假话**——它明明有 N 份模型，用户会去点「训练」然后发现什么都没变。
// 本条只钉**措辞**：判据一个字没改（节点级 refImage 非空时照旧可导出，那是 09-20 那条用例钉住的既有行为）。
TEST_CASE("TemplateBundle 09-22: 多模板节点不给存时，要说对是哪一种「没有」") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");

    // ① 什么都没配：还是老措辞
    QString strWhy;
    CHECK_FALSE(canExportTemplate(s, reg(), strStation, QStringLiteral("甲"), &strWhy));
    INFO("空节点的措辞 = " << strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("还没建过模")));

    // ② 配了模板清单、节点级参考图仍为空：必须说清是"多模板"而不是"没建过模"
    s.station(strStation)->flow.node(QStringLiteral("甲"))->params.set(
        QStringLiteral("templates"),
        QStringLiteral(R"([{"name":"甲件","refImage":"E:/x/1.png"},{"name":"乙件","refImage":"E:/x/2.png"}])"));
    strWhy.clear();
    CHECK_FALSE(canExportTemplate(s, reg(), strStation, QStringLiteral("甲"), &strWhy));
    INFO("多模板节点的措辞 = " << strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("多模板")));
    CHECK_FALSE(strWhy.contains(QStringLiteral("还没建过模")));   // 这句对它是假话
}


// 20260922 ZJH **资产分层**（配方层 P2）。用户 09-22：「保留旧配方增加新配方…切换成旧配方也能
// 生产旧型号」。在此之前资产路径写死 `assets/<工位>/<节点>`，所有配方**共用同一批模型文件**——
// 两份配方的工位名与节点名往往一模一样（本来就是同一条流程），于是在 φ12 上装一个模板包
// 会把 φ8 的同名资产**直接覆盖**，而且两边都不报错，切回 φ8 就生产不了了。
//
// 这两条测的是**真路径**：importTemplate 不是部件，能完整跑起来，所以四个资产站点
// （参考图 / 掩模 / 负区域 / 目录创建）都被真验到，不是只靠代码审计。
TEST_CASE("TemplateBundle 09-22: 资产落到当前配方自己的目录下，不与别的配方抢同一个文件") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");
    QString strErr;
    QStringList lstFixes;

    // 20260922 ZJH 让这份方案「属于某个配方」——合成产物就是这么带着 assetDir 的
    // （composeSolution 把 RecipeDoc::strAssetDir 写进 Solution::extra）
    s.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/φ12_大件"));

    const QString strRefRel = makeRefImage(strStation, QStringLiteral("甲"));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("refImage"), strRefRel, reg(), &strErr, &lstFixes));
    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE_MESSAGE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr), strErr.toStdString());

    strErr.clear();
    REQUIRE_MESSAGE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), strPkg, &strErr), strErr.toStdString());

    const FlowNode* pB = s.station(strStation)->flow.node(QStringLiteral("乙"));
    REQUIRE(pB);
    const QString strRef = pB->params.value(QStringLiteral("refImage")).toString();

    // ① 参数里存的是**带配方前缀**的相对路径
    CHECK(strRef.startsWith(QStringLiteral("assets/φ12_大件/")));
    // ② 文件真的落在那儿了——只检查参数字符串是不够的，参数指向一个不存在的文件同样能过
    CHECK(QFile::exists(quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRef));
    // ③ 共享目录下**没有**被写出同名文件：那一份正是会覆盖别的配方的那个
    CHECK_FALSE(QFile::exists(quartz::foundation::Paths::recipes()
                              + QStringLiteral("/assets/") + strStation + QStringLiteral("/乙.ref.png")));
}

TEST_CASE("TemplateBundle 09-22: 没有配方的老方案照旧写共享目录——零改动") {
    // 这一条护着现场那些还没拆成配方的方案：它们的行为必须与今天**逐字相同**。
    // 没有它的话，「资产分层」这件事会悄悄改掉所有老方案的落盘位置
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RootGuard guard(tmp.path());

    Solution s = twoShapeNodes();
    const QString strStation = QStringLiteral("工位1");
    CHECK_FALSE(s.extra.contains(QStringLiteral("assetDir")));   // 老方案没有这个键

    QString strErr;
    QStringList lstFixes;
    const QString strRefRel = makeRefImage(strStation, QStringLiteral("甲"));
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("refImage"), strRefRel, reg(), &strErr, &lstFixes));
    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE_MESSAGE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr), strErr.toStdString());

    strErr.clear();
    REQUIRE_MESSAGE(importTemplate(s, reg(), strStation, QStringLiteral("乙"), strPkg, &strErr), strErr.toStdString());

    const FlowNode* pB = s.station(strStation)->flow.node(QStringLiteral("乙"));
    REQUIRE(pB);
    CHECK(pB->params.value(QStringLiteral("refImage")).toString()
          == QStringLiteral("assets/%1/乙.ref.png").arg(strStation));
    CHECK(QFile::exists(quartz::foundation::Paths::recipes() + QStringLiteral("/assets/")
                        + strStation + QStringLiteral("/乙.ref.png")));
}
