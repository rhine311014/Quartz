// 20260923 ZJH **多键图输入**（景深融合 / 光度立体的「输入图键」）。
//
// 这一份用例钉的是一个真发生过的事故，值得把经过写下来：
//   用户 09-23 在画布上把 图像源 连到 景深融合。界面做了两件事——
//   ① 把该节点的三键缺省 `焦1.image,焦2.image,焦3.image` **无条件覆盖**成单个 `图像源.image`；
//   ② 回了一句成功语气的提示「「景深融合」的输入图已接到 图像源.image」。
//   而景深融合硬要求 ≥2 层，这条校验在 applyParams 里，FlowEngine::instantiate 遇到
//   applyParams 失败就整份 return false —— **整个工位起不来、一帧不采，试跑与单节点运行一并被挡**
//   （实测无头退出码 4）。用户当时还以为是算法有问题。
//
//   更要命的是属性面板：它把 imageFrom 一律渲染成**单选下拉**，一次只放得下一个键。
//   也就是说这两个算子**在界面上根本配不出合法状态**，只能手改方案 json。
//
// 当时全量 1088 条用例、五道闸门，一条都没响。原因不是用例写得不够多，是**没有一条在问
// "界面配得出合法状态吗"**——所有用例都在各自那一层里自证清白：算子的校验是对的，
// 面板的下拉是对的，连线的覆盖也是对的，只有把它们接起来才是错的。
// 所以这一份故意**横跨三层**（算子规格 / 属性面板 / 画布连线）写在一个文件里。
#include <doctest/doctest.h>

#include "ImageBinding.h"
#include "ParamSet.h"
#include "PluginHost.h"
#include "PropertyModel.h"
#include "Solution.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;
using namespace quartz::abi;

namespace {

ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20260923 ZJH 两个多键算子与一个单键算子并排跑：改动是加分支不是换实现，
// 单键那条路一个字都不许受影响，所以每条断言都要有对照组
const QLatin1String kEdof("DepthOfFieldFusion");
const QLatin1String kPhoto("PhotometricStereo");
const QLatin1String kShape("ShapeMatch");

FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20260923 ZJH **返回副本，不返回指针**：ToolRegistry::paramSpecs 的签名是
// `QVector<abi::ParamSpec> paramSpecs(...) const` —— **按值返回**，那个 QVector 是临时对象。
// 第一版这里写的是 `const ParamSpec* imageFromSpec(...)`，返回 `&s` 指进了那个临时容器，
// 函数一返回就成了悬垂指针：表现是 type 读出 -572662307（0xDDDDDDDD，MSVC 的已释放堆填充值）、
// bMultiKey 读出随机真值，再往后直接 SIGSEGV。
// 值得记的是它**骗过了"看起来对"的那一关**——CHECK_FALSE(pShape->bMultiKey) 报的是 true，
// 看上去像"规格没声明对"，差点让我去改算子而不是改这个用例
bool imageFromSpec(const QString& strType, ParamSpec* pOut) {
    for (const ParamSpec& s : reg().paramSpecs(strType)) {   // 范围 for 的临时对象有生命期延长，循环内安全
        if (s.strKey == QLatin1String("imageFrom")) { *pOut = s; return true; }   // 拷出来再用
    }
    return false;
}

}   // namespace

TEST_CASE("多键输入 09-23: 两个多键算子自己声明 bMultiKey，其余算子一律为假") {
    ParamSpec specEdof, specPhoto, specShape;
    REQUIRE(imageFromSpec(kEdof, &specEdof));
    REQUIRE(imageFromSpec(kPhoto, &specPhoto));
    REQUIRE(imageFromSpec(kShape, &specShape));
    CHECK(specEdof.bMultiKey);
    CHECK(specPhoto.bMultiKey);
    CHECK_FALSE(specShape.bMultiKey);
    // 三者的类型都仍是 Text —— 多键**不是**一种新的 ParamType。
    // 这一条要钉死：imageFrom 的 type 一旦改动就会改变参数签名，主从两端当场判不一致、停线
    CHECK(specEdof.type == ParamType::Text);
    CHECK(specPhoto.type == ParamType::Text);
    CHECK(specShape.type == ParamType::Text);

    // 20260923 ZJH 顺带把「全项目到底有几个多键参数」钉住：将来谁再加一个，这条会提醒他
    // 顺便去看一眼界面那两处分支（属性面板的渲染、画布连线的跳过）有没有覆盖到
    int nMulti = 0;
    for (const QString& strType : reg().typeNames()) {
        for (const ParamSpec& s : reg().paramSpecs(strType)) {
            if (s.bMultiKey) ++nMulti;
        }
    }
    CHECK(nMulti == 2);
}

TEST_CASE("多键输入 09-23: 算子出厂的多键缺省**本身就得是合法的**——这是事故的最底层保险") {
    // 如果连缺省值都过不了算子自己的校验，那就是"新拖一个节点进来，流程立刻起不来"。
    // 逐个算子真跑一遍 validate + applyParams，不看返回值以外的任何东西
    for (const QString& strType : {QString(kEdof), QString(kPhoto)}) {
        CAPTURE(strType.toStdString());
        std::unique_ptr<abi::ITool> pTool = reg().create(strType);
        REQUIRE(pTool);
        ParamSet ps;
        QString strErr;
        // validate 会把缺键补成规格缺省——正是新建节点走的那条路
        REQUIRE_MESSAGE(ParamSet::validate(pTool->paramSpecs(), ps, &strErr), strErr.toStdString());
        CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }
}

TEST_CASE("多键输入 09-23: 连线**不碰**多键算子的参数——层序有语义，连线顺序给不了这个保证") {
    Flow f;
    f.nodes.push_back(mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")));
    f.nodes.push_back(mk(QStringLiteral("景深融合"), kEdof));
    f.nodes.push_back(mk(QStringLiteral("形状匹配"), kShape));

    // 先把两个节点的 imageFrom 摆成各自的出厂缺省（addNode 就是这么填的）
    FlowNode* pEdof = f.node(QStringLiteral("景深融合"));
    FlowNode* pShape = f.node(QStringLiteral("形状匹配"));
    REQUIRE(pEdof);
    REQUIRE(pShape);
    ParamSpec specEdof;
    REQUIRE(imageFromSpec(kEdof, &specEdof));
    pEdof->params.set(QStringLiteral("imageFrom"), specEdof.varDefault);
    pShape->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    const QString strEdofBefore = pEdof->params.value(QStringLiteral("imageFrom")).toString();
    REQUIRE(strEdofBefore.count(QLatin1Char(',')) == 2);   // 三个键

    CHECK(imageInputIsMultiKey(reg(), kEdof));
    CHECK(imageInputIsMultiKey(reg(), kPhoto));
    CHECK_FALSE(imageInputIsMultiKey(reg(), kShape));
    CHECK_FALSE(imageInputIsMultiKey(reg(), QStringLiteral("Judge")));   // 根本不吃图的算子

    // **事故的正面复现**：连线之后，那三个键必须原封不动
    CHECK_FALSE(bindImageInput(f, reg(), QStringLiteral("图像源"), QStringLiteral("景深融合")));
    CHECK(pEdof->params.value(QStringLiteral("imageFrom")).toString() == strEdofBefore);

    // 对照组：单键的算子照旧被绑（这一层的价值不能因为多键而丢掉）。
    // 用一个"当前值指向别处"的起点，才验得到它真的写了
    pShape->params.set(QStringLiteral("imageFrom"), QStringLiteral("别的.image"));
    CHECK(bindImageInput(f, reg(), QStringLiteral("图像源"), QStringLiteral("形状匹配")));
    CHECK(pShape->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
}

TEST_CASE("多键输入 09-23: 连线之后那个节点**仍然跑得起来**——直接拿算子验，不靠人推理") {
    // 上一条验的是"串没变"，这一条验的是"所以它还合法"。两条都要：
    // 串没变不等于合法（万一出厂缺省本身就不合法），合法也不等于串没变（万一被换成了另一个合法串）
    Flow f;
    f.nodes.push_back(mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")));
    f.nodes.push_back(mk(QStringLiteral("景深融合"), kEdof));
    FlowNode* pEdof = f.node(QStringLiteral("景深融合"));
    REQUIRE(pEdof);
    ParamSpec specEdof;
    REQUIRE(imageFromSpec(kEdof, &specEdof));
    pEdof->params.set(QStringLiteral("imageFrom"), specEdof.varDefault);

    bindImageInput(f, reg(), QStringLiteral("图像源"), QStringLiteral("景深融合"));

    std::unique_ptr<abi::ITool> pTool = reg().create(kEdof);
    REQUIRE(pTool);
    ParamSet ps = pEdof->params;
    QString strErr;
    REQUIRE_MESSAGE(ParamSet::validate(pTool->paramSpecs(), ps, &strErr), strErr.toStdString());
    // 09-23 事故前，这一行会失败并报「景深融合至少要 2 个对焦层，现在只列了 1 个图键」，
    // 而 FlowEngine::instantiate 遇到它就整份 return false —— 工位起不来
    CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
}

TEST_CASE("多键输入 09-23: 属性面板不把多键渲染成单选下拉——一次只放得下一个键，等于配不出合法状态") {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    pDef->flow.nodes.push_back(mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")));
    pDef->flow.nodes.push_back(mk(QStringLiteral("景深融合"), kEdof));
    pDef->flow.nodes.push_back(mk(QStringLiteral("形状匹配"), kShape));

    auto rowOf = [&](const QString& strNode, const QString& strKey, PropertyRow* pOut) {
        PropertyModel model;
        model.setNode(s, reg(), QStringLiteral("工位1"), strNode);
        // 20260923 ZJH rows() 返回值副本，必须先存进局部变量再取引用——
        // 直接 `for (const PropertyRow& r : model.rows())` 里记下的地址在循环结束就悬垂了
        const QVector<PropertyRow> vecRows = model.rows();
        for (const PropertyRow& r : vecRows) {
            if (r.strKey == strKey) { *pOut = r; return true; }
        }
        return false;
    };

    PropertyRow rowEdof;
    REQUIRE(rowOf(QStringLiteral("景深融合"), QStringLiteral("imageFrom"), &rowEdof));
    CHECK(rowEdof.bMultiKey);                    // 规格里的声明搬到了行上
    CHECK(rowEdof.type == ParamType::Text);      // **不是 Enum**：这一条就是事故的直接原因
    CHECK(rowEdof.tier == ParamTier::Field);     // 仍在现场档，不用勾专家参数才看得见
    // 候选照样现算好交给选择器用（多键这一档借 lstEnumValue 搬候选）
    CHECK(rowEdof.lstEnumValue.contains(QStringLiteral("图像源.image")));
    // 当前值是整串，且**整串不会被塞进候选**变成「焦1.image,焦2.image,焦3.image（当前值，已不在流程里）」那种怪条目
    CHECK(rowEdof.varValue.toString().count(QLatin1Char(',')) == 2);
    CHECK_FALSE(rowEdof.lstEnumValue.contains(rowEdof.varValue.toString()));

    // 对照组：单键算子仍是下拉，一个字没变
    PropertyRow rowShape;
    REQUIRE(rowOf(QStringLiteral("形状匹配"), QStringLiteral("imageFrom"), &rowShape));
    CHECK_FALSE(rowShape.bMultiKey);
    CHECK(rowShape.type == ParamType::Enum);
    CHECK(rowShape.lstEnumValue.contains(QStringLiteral("图像源.image")));
}

TEST_CASE("多键输入 09-23: 拆分与算子侧 splitList 同口径，且**绝不重排顺序**") {
    const QStringList lstCand = {QStringLiteral("焦1.image"), QStringLiteral("焦2.image"),
                                 QStringLiteral("焦3.image"), QStringLiteral("图像源.image")};

    // ① 顺序原样保留。层序有语义（对焦距离单调 / 与光源角度逐项对应）——
    //    界面按候选顺序或字母序重排一下，深度图就悄悄失去意义了，而且不报任何错
    QStringList lstRest;
    const QStringList lstSel = splitMultiKeys(QStringLiteral("焦3.image,焦1.image,焦2.image"), lstCand, &lstRest);
    REQUIRE(lstSel.size() == 3);
    CHECK(lstSel[0] == QStringLiteral("焦3.image"));
    CHECK(lstSel[1] == QStringLiteral("焦1.image"));
    CHECK(lstSel[2] == QStringLiteral("焦2.image"));
    REQUIRE(lstRest.size() == 1);
    CHECK(lstRest[0] == QStringLiteral("图像源.image"));   // 没选中的按候选顺序排在后面

    // ② trim + 丢空项：与 EdofParams.cpp 的 splitList 一字不差。差一点点，
    //    用户在选择器里看到的就不是算子实际拿到的那几个键——这种不一致两边各自看都"对"
    QStringList lstRest2;
    const QStringList lstSel2 = splitMultiKeys(QStringLiteral(" 焦1.image , 焦2.image ,,"), lstCand, &lstRest2);
    REQUIRE(lstSel2.size() == 2);
    CHECK(lstSel2[0] == QStringLiteral("焦1.image"));
    CHECK(lstSel2[1] == QStringLiteral("焦2.image"));

    // ③ 去重：同一个键列两遍，景深融合会多出一层假的对焦面、光度立体会让方程组多一条重复行
    QStringList lstRest3;
    CHECK(splitMultiKeys(QStringLiteral("焦1.image,焦1.image"), lstCand, &lstRest3).size() == 1);

    // ④ 候选里没有的键**要留着**（指向已删节点的那种）：悄悄抹掉等于替用户改了参数
    QStringList lstRest4;
    const QStringList lstSel4 = splitMultiKeys(QStringLiteral("已删掉的节点.image,焦1.image"), lstCand, &lstRest4);
    REQUIRE(lstSel4.size() == 2);
    CHECK(lstSel4[0] == QStringLiteral("已删掉的节点.image"));
    CHECK_FALSE(lstRest4.contains(QStringLiteral("焦1.image")));   // 已选中的不会又出现在"未选"里

    // ⑤ 空串：一个键都没有，候选全在"未选"里
    QStringList lstRest5;
    CHECK(splitMultiKeys(QString(), lstCand, &lstRest5).isEmpty());
    CHECK(lstRest5.size() == lstCand.size());
}
