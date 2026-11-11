// 20260919 ZJH 模板存/装载（用户 09-19 点名看创科后定的第一优先；创科的模板列表、奥普特的模板编辑页、
// 大恒 QShapeModelTeachWidget 三家都有，我们此前没有）。这一组用例钉四件事：
//   ① **往返**：存出去再读回来（主界面装包走的 readTemplateBundle），建模参数一个不少地带过去；
//   ② **该带的带、不该带的不带**——查找参数（最低分数、角度范围）与判定上下限**不跟着走**。
//      这一条是本组最要紧的：模板跑到另一条产线上，把人家调好的现场设置覆盖掉，是那种
//      "装上之后一切看着正常、只是结果不对"的错；
//   ③ 路径键（参考图 / 掩模 / 模型文件）不跟着走：包里的图读成内存内容，资产由训练按带版本号的新名落盘；
//   ④ 算子类型对不上当场拒绝，版本对不上当场拒绝。
// 20261111 ZJH S5：节点设置窗口撤了，原来调的原地覆盖版 importTemplate 已删除，③「资产按目的地节点命名拷进 assets」与
// 「资产落到配方自己的目录」两条随它消失——主界面装包的资产落盘由模板页控制器的训练负责（TestTemplatePageController / TestTemplateExtrasUi 的装包用例钉着，含配方资产目录）。
#include <doctest/doctest.h>

#include "HalconEngine.h"   // 20261111 ZJH S5：读包要把参考图读成内存图，先确认 HALCON 起来了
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

// 20260919 ZJH 把 Paths 的根换到临时目录再跑：exportTemplate 要从 <root>/recipes/assets 读参考图（造图也写在那），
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

TEST_CASE("TemplateBundle 09-19: 存出去再读回来——建模参数跟着走，查找参数与路径键不跟着走") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261111 ZJH S5：读包用 HALCON 读参考图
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
    // 20260919 ZJH 顺手把两个**不该跟着走**的也改掉，下面要验它们不在读回来的内容里
    REQUIRE(s.setParam(strStation, QStringLiteral("甲"), QStringLiteral("minScore"), 0.88, reg(), &strErr, &lstFixes));

    const QString strPkg = tmp.path() + QStringLiteral("/pkg");
    REQUIRE_MESSAGE(exportTemplate(s, reg(), strStation, QStringLiteral("甲"), strPkg, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strPkg + QStringLiteral("/template.json")));
    CHECK(QFile::exists(strPkg + QStringLiteral("/ref.png")));

    // 读回来：主界面装包走的就是这一步（读成内存内容，不碰方案、不写任何文件）
    BundleContent c;
    strErr.clear();
    REQUIRE_MESSAGE(readTemplateBundle(reg(), QStringLiteral("ShapeMatch"), strPkg, &c, &strErr), strErr.toStdString());
    // ① 建模参数带过来了
    CHECK(c.mapParams.value(QStringLiteral("contrast")).toInt() == 77);
    CHECK(c.roiModel.value(QStringLiteral("r1")).toDouble() == doctest::Approx(5.0));
    CHECK(c.roiModel.value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));
    // ② 20260919 ZJH 本组最要紧的一条：查找参数**不在**读回来的内容里。
    // 模板跑到另一条产线上把人家调好的最低分数覆盖掉，是"装上之后一切看着正常、只是结果不对"的错
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("minScore")));
    // ③ 路径键不跟着走：参考图读成了内存图，参考图 / 掩模 / 模型文件三个路径键都不在参数里（资产由训练按新名落盘）
    CHECK(c.hoRef.IsInitialized());
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("refImage")));
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("maskFile")));
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("modelFile")));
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

    // ③ 装到类型不同的节点上（目的地算子类型是 Judge）：拒绝，并把两边类型都点名
    BundleContent cBad;   // 20261111 ZJH S5：读包的出参（拒绝时不会被动）
    CHECK_FALSE(readTemplateBundle(reg(), QStringLiteral("Judge"), strPkg, &cBad, &strErr));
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
    CHECK_FALSE(readTemplateBundle(reg(), QStringLiteral("ShapeMatch"), strPkg, &cBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("版本")));

    // ⑤ 随便一个目录不是模板包：说人话，不是一句 false
    CHECK_FALSE(readTemplateBundle(reg(), QStringLiteral("ShapeMatch"), tmp.path(), &cBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("template.json")));
    CHECK_FALSE(cBad.hoRef.IsInitialized());   // 20261111 ZJH S5：拒绝时出参一个字没动（不交出半截内容）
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

// 20260920 ZJH 上一条钉的是那张表，这一条钉的是**后果**：真走一遍存→读，确认源节点的多模板清单没有被带进包、
// 读回来的参数里也没有它。表对了但搬运代码换了写法（比如哪天改成按键名白名单）时，只有这一条会亮。
// 20261111 ZJH S5：原来这条还验「装到目的地节点后它的三份清单原封不动」——那是原地覆盖版 importTemplate 的后果，函数已删；
// 主界面装包是把内容放进模板页某一条的草稿（不碰节点上的清单），那一侧由 TestTemplateExtrasUi / TestTemplatePageController 的装包用例钉着
TEST_CASE("TemplateBundle 09-20: 存模板包不会把源节点的多模板清单带进包，读回来的参数里也没有它") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261111 ZJH S5：读包用 HALCON 读参考图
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
    // 要害：源的那张清单没有被写进包里（写进去了就说明它进了搬运范围——装到别的节点会把人家的整张清单连同源机器的路径盖掉）
    QFile f(strPkg + QStringLiteral("/template.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK_FALSE(QString::fromUtf8(f.readAll()).contains(QStringLiteral("源上的那一个")));
    f.close();
    // 读回来的参数里同样没有 templates 键；目的地乙的清单这一路根本没被碰（读包不带方案）
    BundleContent c;
    strErr.clear();
    REQUIRE_MESSAGE(readTemplateBundle(reg(), QStringLiteral("ShapeMatch"), strPkg, &c, &strErr), strErr.toStdString());
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("templates")));
    const FlowNode* pB = s.station(strStation)->flow.node(QStringLiteral("乙"));
    REQUIRE(pB);
    CHECK(pB->params.value(QStringLiteral("templates")).toString() == strDstTpl);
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

// 20261111 ZJH S5：原来这里还有两条 09-22「资产分层」用例（装包后资产落到当前配方自己的目录、没有配方的老方案照旧写共享目录），钉的都是原地覆盖版
// importTemplate 的落盘位置，函数随节点设置窗口一起删除，两条随之消失。主界面装包的资产由训练按带版本号的新名落进配方自己的资产目录，
// 对应用例：TestTemplatePageController（配方 assetDir 那条）与 TestTemplateExtrasUi（装包 nAssetMode 两种口径）。
