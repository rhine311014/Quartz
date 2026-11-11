// 20260904 ZJH 属性表模型：参数规格 → 行（层/分组/编辑器类型/当前值），依赖键控制可见性，提交走 Solution::setParam 并回显修正
#include <doctest/doctest.h>
#include "PropertyModel.h"
#include "BuiltinTools.h"   // 20261011 ZJH Q2d-T8：内置的触发工位
#include "ToolCatalog.h"   // 20261011 ZJH Q2d-T8：工具库条目
#include "PermGuard.h"   // 20260925 ZJH A2：提交要「改参数」能力
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QVariantMap>
using namespace quartz::ui;
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
// 20260925 ZJH A2 之后，提交要「改参数」能力（PropertyModel::commit 的第二道闸）。
// 用 RAII 登一个工程师、出作用域退回操作员：PermGuard 是进程级单例，身份漏到别的用例里
// 会让那边的结论取决于用例执行顺序——中途 REQUIRE 失败也照样还原
struct EngineerSession {
    EngineerSession() { PermGuard::instance().login(QStringLiteral("test-eng"), Role::Engineer); }
    ~EngineerSession() { PermGuard::instance().logout(); }
};
ToolRegistry& toolRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20260904 ZJH 一个带形状匹配节点的方案：它的参数覆盖了 Roi/Button/Enum/Double/Int/Text 六种类型与三个层
Solution shapeSolution() {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode node;
    node.strName = QStringLiteral("形状匹配");
    node.strType = QStringLiteral("ShapeMatch");
    pDef->flow.nodes.push_back(node);
    return s;
}
}
TEST_CASE("PropertyModel: 行按层与分组产出，类型与范围齐全，Roi 带形状") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVector<PropertyRow> rows = model.rows();
    // 20260912 ZJH A3-T1：形状匹配新增 searchMode / searchRoi 两个现场层参数（可选搜索区域，缺省 full 不改行为），
    // 现场层 18 → 20，总数 39 → 41
    // 20260917 ZJH 纹理模板：形状匹配专家层新增 textureMode / templateSmooth / minSize 三个建模参数，专家 19 → 22，总数 41 → 44
    // 20260917 ZJH 用户 09-17「像基恩士一样干净」：掩模 / 负区域 / 最大重叠 / 排序 / 缩放（1+6）共 11 行挪专家档，现场 20 → 9、专家 22 → 33，总数不变
    // 20260920 ZJH 用户 09-20「从轮廓建模」：专家档新增 6 项（建模方式 + Canny 四参 + 只留最长几条），
    // 44 → 50、专家 33 → 39。现场档与判定档一个没动——新参数全在专家档，且只在轮廓档才显示
    // 20260920 ZJH 用户 09-20「取消检视」：现场档的「检视」按钮删掉，51 → 50、现场 9 → 8。
    // 删它不丢信息——模板浏览窗读的是同一份 loadTemplateArtifacts（见 ShapeMatchParams.cpp 那段注释）
    // 20260921 ZJH 用户 09-21 看了华睿 VisionPLUS 的 demo 之后：新增「幅值和下限」一键，50 → 51。
    // 这条断言数的是**总行数**，它的作用是"哪天有人真删键，立刻红"——加键也会红，是刻意的
    // 20260928 ZJH ⑤b：加「逐个检测」perInstance（专家档，Ruling ⑤b-u），51 → 52——加键本就该让这里红一次、写明为什么加
    // 20260928 ZJH ⑤b P5b：加固定穴位三键 cavities / cavityTol / cavityFp（Hidden 档，由「穴位」页写），52 → 55。
    // 键集合变了：主从两端的形状匹配规格要同一版本才兼容（link::toolSpecsCompatible 比键集合），升级时两端一起换
    REQUIRE(rows.size() == 55);   // 20260907 ZJH SM Task 2 参数集：轮廓匹配现场 8 + 专家 40 + 判定 2
    int nField = 0, nExpert = 0, nJudge = 0, nHidden = 0;   // 20260921 ZJH nHidden：移出属性表的那一批
    bool bFoundRoi = false, bFoundButton = false, bFoundEnum = false;
    for (const PropertyRow& r : rows) {
        CHECK_FALSE(r.strGroup.isEmpty());
        CHECK_FALSE(r.strLabel.isEmpty());
        if (r.tier == ParamTier::Field) ++nField; else if (r.tier == ParamTier::Expert) ++nExpert; else if (r.tier == ParamTier::Judge) ++nJudge; else if (r.tier == ParamTier::Hidden) ++nHidden;
        // 20261109 ZJH R1：模型框按 rect2 编辑（能转）；缺省值仍是老四键（等价转角 0，新建节点与改前逐字相同）
        if (r.strKey == QStringLiteral("modelRoi")) { bFoundRoi = true; CHECK(r.type == ParamType::Roi); CHECK(r.strRoiShape == QStringLiteral("rect2")); CHECK(r.varValue.toMap().contains(QStringLiteral("r1"))); }
        if (r.strKey == QStringLiteral("train")) { bFoundButton = true; CHECK(r.type == ParamType::Button); }
        if (r.strKey == QStringLiteral("subpixel")) { bFoundEnum = true; CHECK(r.lstEnumText.size() == r.lstEnumValue.size()); CHECK(r.lstEnumText.size() >= 3); }
        if (r.strKey == QStringLiteral("minScore")) { CHECK(r.type == ParamType::Double); CHECK(r.varMin.toDouble() == doctest::Approx(0.1)); CHECK(r.varMax.toDouble() == doctest::Approx(1.0)); }
    }
    // 20260912 ZJH A3-T1：查找组新增 searchMode / searchRoi，现场层 18 → 20（缺省 full，不改既有行为）
    // 20260918 ZJH P1「连线即数据」：「输入图键」从专家档提到现场档（PropertyModel::reload 里现改），现场 9 → 10、专家 33 → 32。
    // 它现在是下拉框而不是要手敲的文本框，本来就该摆在现场档——连线会替用户绑好，这个下拉只是"我就想读别的那张"的出口
    // 20260921 ZJH 用户 09-21「金字塔要开放出来」：金字塔层数从 Hidden 放回现场档，9 -> 10
    // 20261103 ZJH 用户 11-03「轮廓匹配杂点太多」：「模板提取」（加了「自动」档）从专家档升去现场档，现场 13 → 14、专家 16 → 15
    CHECK(nField == 14)   /* 20260921 ZJH 轮廓提取组放回现场档：颗粒度 + 最短轮廓长度 + 幅值和下限；20261103 ZJH + 模板提取 */;   // 20260917 ZJH 现场档：模型区域 / 训练 / 检视 / 最低分数 / 起始角 / 角度范围 / 查找个数 / 搜索范围 / 搜索区域 + 20260918 输入图键
    // 20260921 ZJH 用户 09-21「不是加什么，你应该是减少参数，人家界面上就没几个参数」：
    // 23 个参数移进**新加的 Hidden 档**，专家 39 → 11。设定页现在露出 现场 9 + 专家 11 = 20 行，
    // 与参考软件同量级（VisionBOX 17、创科 14~15、奥普特 14）。
    // 移进去的是两类：① 路径与管道（参考图/模型文件/掩模/负区域/输入图键/训练计数），由按钮与连线写，
    // 它们的提示里本来就写着「一般不用手填」；② 算法旋钮（金字塔层数/贪婪度/亚像素/超时/最大重叠/
    // 最大形变/纹理三件套/杂波两个/对比度低阈与最小对比度/轮廓四件/缩放六件），正确值只有一个、
    // 填错就是事故 —— 用户现场手填的「金字塔层数 = 2」让查找从 13.7 ms 变 11652 ms，分数一模一样。
    CHECK(nExpert == 15)  /* 20260921 ZJH 放回 edgeLow/edgeHigh/keepLongest/templateSmooth/minSize 五项，减去升现场档的 minContourLen；20260928 ZJH ⑤b +perInstance；20261103 ZJH − 升现场档的 modelSource */;
    // 20260921 ZJH **这一条是整次改动的安全凭据**：总行数一个没少。
    // Hidden 只是不渲染，键仍在规格里、值仍在方案里、算子照读 —— 于是
    // ① link::toolSpecsCompatible 比的键集合不变 → 主从不会因为这次改动停线；
    // ② buildInputsJson 的摘要不变 → 现场已训练的模型一份都不用重训。
    // 哪天有人把某个键真的删掉，上面那句 rows.size() == 50 会立刻红，提醒他这两条代价
    // 实际 28 = 单行声明的 22 + scaleRange 建的 6（缩放上下限/行/列各两个）。
    // 「输入图键」不在其中：用户 09-18「连线即数据」点名把它提到现场档，PropertyModel::reload 还有一条硬覆盖，
    // 推翻那次决定不在本轮范围内
    CHECK(nHidden == 24)  /* 20260921 ZJH 上面那六项从 Hidden 放回来了；20260928 ZJH ⑤b P5b +穴位三键 */;   // 20260921 ZJH 金字塔层数放回现场档，28 -> 27
    CHECK(nJudge == 2);    // 20260907 ZJH SM Task 2 参数集：形状匹配判定层计数
    CHECK(bFoundRoi);
    CHECK(bFoundButton);
    CHECK(bFoundEnum);
    // 20260904 ZJH 未知节点/未知工位：空表，不崩
    PropertyModel empty;
    empty.setNode(s, toolRegistry(), QStringLiteral("没有这个工位"), QStringLiteral("x"));
    CHECK(empty.rows().isEmpty());
    empty.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("没有这个节点"));
    CHECK(empty.rows().isEmpty());
}
TEST_CASE("PropertyModel: 提交走 Solution::setParam，钳制回显、拒绝不改值、置脏") {
    EngineerSession eng;   // 20260925 ZJH A2：提交要「改参数」能力
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(s.isDirty());
    QString strErr;
    QStringList lstFixes;
    // 20260904 ZJH 越上界：validate 钳到 1.0 并回显，模型里的值跟着变成钳后的
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("minScore"), 5.0, &strErr, &lstFixes));
    CHECK_FALSE(lstFixes.isEmpty());
    CHECK(model.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.isDirty());
    // 20260904 ZJH 未知键：拒绝且不动方案
    s.clearDirty();
    CHECK_FALSE(model.commit(s, toolRegistry(), QStringLiteral("nope"), 1.0, &strErr, &lstFixes));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(s.isDirty());
    // 20260904 ZJH Roi 提交：整个 QVariantMap 原样进方案
    const QVariantMap roi{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}};
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("modelRoi"), roi, &strErr, &lstFixes));
    CHECK(model.value(QStringLiteral("modelRoi")).toMap().value(QStringLiteral("c2")).toDouble() == doctest::Approx(4.0));
    // 20260904 ZJH 依赖键可见性：没有 strDependKey 的行永远可见；有的按当前值判断
    for (const PropertyRow& r : model.rows()) if (r.strKey == QStringLiteral("minScore")) CHECK(model.isVisible(r));
    PropertyRow fake;
    fake.strKey = QStringLiteral("fake");
    fake.strDependKey = QStringLiteral("subpixel");
    fake.lstShowWhen = {QStringLiteral("least_squares_high")};   // 20260907 ZJH SM Task 2 参数集：subpixel 缺省改为 least_squares_high
    CHECK(model.isVisible(fake));                                  // 当前值就是 least_squares_high
    fake.lstShowWhen = {QStringLiteral("none")};
    CHECK_FALSE(model.isVisible(fake));
    fake.strDependKey = QStringLiteral("不存在的键");
    CHECK(model.isVisible(fake));                                  // 20260904 ZJH 依赖键不存在时显示，别把参数藏没了
}
// 20260904 ZJH 终审 I5：属性抽屉在提交前用 sameAsRowValue 判「这次编辑器交上来的值到底变没变」。
// 变了才提交，没变就不走内核——否则 Tab 穿过抽屉（编辑器失焦无条件 emit editingFinished）就会置脏，
// 关窗自动存于是每次都重写方案文件。这条规则是纯逻辑，在这里钉住；抽屉那一侧的接线只能靠代码复核
TEST_CASE("PropertyModel: 无变化不提交——按 ParamType 归一化比较编辑器值与当前值") {
    PropertyRow row;
    // 20260904 ZJH Double：spin box 产出 double，方案里存的可能是任何数值底层类型，归一化后比数值
    row.type = ParamType::Double;
    row.varValue = 0.5;
    CHECK(sameAsRowValue(row, 0.5));
    CHECK(sameAsRowValue(row, QVariant(QStringLiteral("0.5"))));   // 同一个数的另一种底层类型，仍算没变
    CHECK_FALSE(sameAsRowValue(row, 0.6));
    // 20260904 ZJH Int：spin box 产出 int，而方案 JSON 里读出来常是 qint64/double——直接拿 QVariant 比会
    // 判不等，等于这个守卫没加，所以必须先归一化成整数再比
    row.type = ParamType::Int;
    row.varValue = QVariant(static_cast<qint64>(7));
    CHECK(sameAsRowValue(row, 7));
    CHECK(sameAsRowValue(row, QVariant(7.0)));
    CHECK_FALSE(sameAsRowValue(row, 8));
    // 20260904 ZJH Text / Bool：按各自的产出类型比
    row.type = ParamType::Text;
    row.varValue = QStringLiteral("a.png");
    CHECK(sameAsRowValue(row, QStringLiteral("a.png")));
    CHECK_FALSE(sameAsRowValue(row, QStringLiteral("b.png")));
    row.type = ParamType::Bool;
    row.varValue = true;
    CHECK(sameAsRowValue(row, true));
    CHECK_FALSE(sameAsRowValue(row, false));
    // 20260904 ZJH Roi：整张表逐键比，任一字段变了就是变了（ROI 编辑的提交也走同一条通路）
    row.type = ParamType::Roi;
    row.varValue = QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}};
    CHECK(sameAsRowValue(row, QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}}));
    CHECK_FALSE(sameAsRowValue(row, QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 9.0}}));
    CHECK_FALSE(sameAsRowValue(row, QVariantMap()));   // 空表≠原值：I4 之外的第二道防线，空 ROI 不会被当成"没变"而静默吞掉
    // 20260904 ZJH 行还没有值（模型里查不到这个键）：不能当成"没变"，否则真编辑会被吞掉
    PropertyRow blank;
    blank.type = ParamType::Double;
    CHECK_FALSE(sameAsRowValue(blank, 1.0));
    // 20260904 ZJH Button 不提交值，恒判"不相等"（走不到，兜底不吞事件）
    row.type = ParamType::Button;
    row.varValue = QStringLiteral("train");
    CHECK_FALSE(sameAsRowValue(row, QStringLiteral("train")));
}

// 20260918 ZJH P1「连线即数据」（用户 09-18 对照 XXVision）：「输入图键」在属性表里从专家档的裸文本框
// 变成现场档的**下拉框**，候选是这个工位里所有出图的节点。
// 为什么值得一条用例：候选是**按流程现算**的（不进 ParamSpec——那是算子的静态声明，塞进流程相关的东西
// 会让同一个算子在不同工位有不同规格，主从两端的参数签名当场对不上）。这条规则只存在于 PropertyModel::reload
// 里，没有别的地方钉得住它
TEST_CASE("PropertyModel 09-18: 输入图键是现场档下拉框，候选为本工位出图的节点，当前值不在候选里也列出来") {
    Solution s = shapeSolution();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    // 20260918 ZJH 两个出图的节点都要**真的加进流程**。第一版这里只加了预处理，却断言候选里有
    // 「图像源.image」——它当时确实为真，但走的是下面那条"当前值不在候选里也列出来"的兜底
    // （imageFrom 的缺省值正是「图像源.image」），也就是说这条断言**通过了，却没在验候选枚举**。
    // 把图像源真的加进来，断言才名副其实
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    pDef->flow.nodes.push_back(src);
    FlowNode pre;
    pre.strName = QStringLiteral("预处理");
    pre.strType = QStringLiteral("Preprocess");
    pDef->flow.nodes.push_back(pre);

    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    // 20260918 ZJH **先把表存进局部变量**：PropertyModel::rows() 返回的是值副本，
    // `for (const PropertyRow& r : model.rows())` 里那个临时 QVector 在循环结束就析构了，
    // 循环里记下的 &r 立刻成为悬垂指针——本用例第一版正是这么写的，表现是 Qt 的 QList 越界断言
    // 弹出模态框把测试进程静静吊住十几分钟（看上去像死循环，其实在等一个没人点的确定按钮）
    const QVector<PropertyRow> vecRows = model.rows();
    const PropertyRow* pRow = nullptr;
    for (const PropertyRow& r : vecRows) {
        if (r.strKey == QStringLiteral("imageFrom")) { pRow = &r; break; }
    }
    REQUIRE(pRow);
    CHECK(pRow->tier == ParamTier::Field);        // 提到现场档：它不再是"专家才该碰"的东西
    CHECK(pRow->type == ParamType::Enum);         // 下拉而不是裸文本框：手敲字符串打错一个字就是运行期报错
    CHECK(pRow->lstEnumText.size() == pRow->lstEnumValue.size());
    // 候选里有出图的两个节点，没有不出图的（形状匹配自己、判定之类）
    CHECK(pRow->lstEnumValue.contains(QStringLiteral("图像源.image")));
    CHECK(pRow->lstEnumValue.contains(QStringLiteral("预处理.image")));
    CHECK_FALSE(pRow->lstEnumValue.contains(QStringLiteral("形状匹配.image")));   // 自己的输出：还没算出来，不能读
    // 缺省值「图像源.image」在候选里，下拉能选中它（findData 找得到）
    CHECK(pRow->lstEnumValue.contains(pRow->varValue.toString()));

    // 20260918 ZJH 当前值指向一个已经不在流程里的节点：照样列出来并能选中——否则下拉显示空白，
    // 用户以为"没设"，一点别的就把原来那个值悄悄改掉了
    QString strErr;
    QStringList lstFixes;
    REQUIRE(s.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("imageFrom"),
                       QStringLiteral("早就删了的节点.image"), toolRegistry(), &strErr, &lstFixes));
    PropertyModel model2;
    model2.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVector<PropertyRow> vecRows2 = model2.rows();   // 同上：不能对着临时副本取地址
    const PropertyRow* pRow2 = nullptr;
    for (const PropertyRow& r : vecRows2) {
        if (r.strKey == QStringLiteral("imageFrom")) { pRow2 = &r; break; }
    }
    REQUIRE(pRow2);
    CHECK(pRow2->lstEnumValue.contains(QStringLiteral("早就删了的节点.image")));
    CHECK(pRow2->lstEnumText.join(QLatin1Char('|')).contains(QStringLiteral("已不在流程里")));
}

// 20260918 ZJH P3：图像运算有**第二张**输入图（imageFromB），走的是与 imageFrom 同一套下拉。
// 值得单独一条用例的理由：这个键的缺省是**空串**（必须由用户指定，猜一个会让两张同样的图相减、结果恒为全黑），
// 所以它比 imageFrom 多一条规矩——候选最前面要有一个「（未指定）」。没有它，下拉一打开就默认选中第一个节点，
// 用户还没做选择就被替他决定了，而这个"决定"在图上看不出来（相减出的全黑图看着就像"没有差异"）
TEST_CASE("PropertyModel 09-18: 图像 B 也是下拉框，且候选里留着「（未指定）」这一档") {
    Solution s = shapeSolution();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    pDef->flow.nodes.push_back(src);
    FlowNode math;
    math.strName = QStringLiteral("图像运算");
    math.strType = QStringLiteral("ImageMath");
    pDef->flow.nodes.push_back(math);

    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("图像运算"));
    const QVector<PropertyRow> vecRows = model.rows();   // 值副本，不能对临时对象取地址（见上一条用例的注释）
    const PropertyRow* pRow = nullptr;
    for (const PropertyRow& r : vecRows) {
        if (r.strKey == QStringLiteral("imageFromB")) { pRow = &r; break; }
    }
    REQUIRE(pRow);
    CHECK(pRow->type == ParamType::Enum);
    CHECK(pRow->lstEnumText.size() == pRow->lstEnumValue.size());
    CHECK(pRow->lstEnumValue.first().toString().isEmpty());                       // 第一档是「（未指定）」
    CHECK(pRow->lstEnumText.first().contains(QStringLiteral("未指定")));
    CHECK(pRow->lstEnumValue.contains(QStringLiteral("图像源.image")));
    CHECK_FALSE(pRow->lstEnumValue.contains(QStringLiteral("图像运算.image")));   // 不能读自己的输出
    CHECK(pRow->varValue.toString().isEmpty());                                   // 缺省就是"未指定"
}

// 20260918 ZJH P2「路径参数」（用户 09-18 对照 XXVision）：refImage / modelFile / maskFile / clutterFile 从裸文本框
// 改成 File 型，属性表据此给「文本框 + 浏览…」。这一条钉的是**规格到行**的搬运：类型与过滤器都要原样到位，
// 少搬一个过滤器的表现是文件框把所有文件都列出来（用户在一堆 .gshm/.hobj 里找那张 .png）
TEST_CASE("PropertyModel 09-18: 路径参数是 File 型并带文件框过滤器") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVector<PropertyRow> vecRows = model.rows();   // 20260918 ZJH 值副本要先存下来，不能对临时对象取地址
    int nFileRows = 0;
    for (const PropertyRow& r : vecRows) {
        if (r.strKey == QStringLiteral("refImage")) {
            ++nFileRows;
            CHECK(r.type == ParamType::File);
            CHECK(r.strFileFilter.contains(QStringLiteral("*.png")));     // 参考图是图，过滤器就该是图
        }
        if (r.strKey == QStringLiteral("maskFile")) {
            ++nFileRows;
            CHECK(r.type == ParamType::File);
            CHECK(r.strFileFilter.contains(QStringLiteral("*.hobj")));    // 掩模是 HALCON 区域文件
        }
        if (r.strKey == QStringLiteral("modelFile")) {
            ++nFileRows;
            CHECK(r.type == ParamType::File);
        }
    }
    CHECK(nFileRows == 3);   // 三个都在，没有被漏掉或改错键名
}

// 20260918 ZJH P2：图像源的「图片路径」**按 source 在选文件/选目录之间切换**。
// 09-16 修过一次"文件夹来源却弹选文件框"的现场缺陷，当时是在两处宿主里各写一遍判断；
// 现在由类型本身承担，这一条就是那个保证的回归锁
TEST_CASE("PropertyModel 09-18: 图像源的图片路径——单张图片是 File、图片文件夹是 Folder") {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode src;
    src.strName = QStringLiteral("取图");
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    pDef->flow.nodes.push_back(src);

    auto typeOfImageFile = [&](const QString& strSource) {
        QString strErr;
        QStringList lstFixes;
        REQUIRE(s.setParam(QStringLiteral("工位1"), QStringLiteral("取图"), QStringLiteral("source"), strSource,
                           toolRegistry(), &strErr, &lstFixes));
        PropertyModel m;
        m.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("取图"));
        const QVector<PropertyRow> vec = m.rows();
        for (const PropertyRow& r : vec) {
            if (r.strKey == QStringLiteral("imageFile")) return r.type;
        }
        return ParamType::Bool;   // 没找到：给一个绝不会与预期相等的值，让断言失败而不是悄悄通过
    };
    CHECK(typeOfImageFile(QStringLiteral("file")) == ParamType::File);       // 单张图片 → 选文件
    CHECK(typeOfImageFile(QStringLiteral("folder")) == ParamType::Folder);   // 图片文件夹 → 选目录
    CHECK(typeOfImageFile(QStringLiteral("camera")) == ParamType::File);     // 相机来源：这一行本就不显示，类型保持缺省
}

// 20260922 ZJH 用户 09-22：「鼠标挪到对应的参数旁边停留要有提示」。
// 管线那一半（把 tooltip 挂到第二列的控件上）是 QWidget 的事，测试进程只有 QCoreApplication，
// 建部件会当场中止，测不了；**但文案这一半是纯函数，可以真断言**，所以这里只钉文案。
// 要钉的是一条事实：算子没写提示的参数，悬停时也必须有东西可看——而这类参数不是少数，
// 形状匹配「最低分数 / 起始角 / 角度范围」这三个**现场档**（用户最常停的几行）都没写
TEST_CASE("属性表兜底提示: 算子没写提示时，用规格现拼一句") {
    SUBCASE("数值型给出键名、范围与缺省") {
        PropertyRow row;
        row.strKey = QStringLiteral("minScore");
        row.type = ParamType::Double;
        row.varMin = 0.1; row.varMax = 1.0; row.varDefault = 0.5;
        row.nDecimals = 2;
        const QString strTip = fallbackTip(row);
        CHECK(!strTip.isEmpty());                                  // ① 最要紧的一条：不能是空的
        CHECK(strTip.contains(QStringLiteral("minScore")));        // ② 键名要在——查方案 JSON 靠它
        CHECK(strTip.contains(QStringLiteral("0.10")));            // ③ 下界
        CHECK(strTip.contains(QStringLiteral("1.00")));            // ④ 上界：填不进去时第一个想知道的就是它
        CHECK(strTip.contains(QStringLiteral("0.50")));            // ⑤ 缺省：调坏了要能退回去
    }

    SUBCASE("带单位的角度参数，范围与缺省都要带上单位") {
        PropertyRow row;
        row.strKey = QStringLiteral("angleExtent");
        row.type = ParamType::Double;
        row.varMin = 0.0; row.varMax = 360.0; row.varDefault = 5.0;
        row.nDecimals = 1;
        row.strSuffix = QStringLiteral("°");
        const QString strTip = fallbackTip(row);
        CHECK(strTip.contains(QStringLiteral("360.0°")));     // 没有单位的「360」会被当成别的量纲
    }

    SUBCASE("只能取奇数要说出来——偶数会被悄悄改掉") {
        PropertyRow row;
        row.strKey = QStringLiteral("maskSize");
        row.type = ParamType::Int;
        row.varMin = 3; row.varMax = 51; row.varDefault = 7;
        row.bOddOnly = true;
        CHECK(fallbackTip(row).contains(QStringLiteral("奇数")));
    }

    SUBCASE("枚举列出可选项，不用展开下拉就知道有几档") {
        PropertyRow row;
        row.strKey = QStringLiteral("searchMode");
        row.type = ParamType::Enum;
        row.lstEnumText = QStringList{QStringLiteral("整幅图"), QStringLiteral("指定区域")};
        const QString strTip = fallbackTip(row);
        CHECK(strTip.contains(QStringLiteral("整幅图")));
        CHECK(strTip.contains(QStringLiteral("指定区域")));
    }

    SUBCASE("没有范围可说的类型也至少给键名，绝不返回空串") {
        for (ParamType t : {ParamType::Text, ParamType::Button,
                                 ParamType::Roi, ParamType::File, ParamType::Folder}) {
            PropertyRow row;
            row.strKey = QStringLiteral("refImage");
            row.type = t;
            CHECK(!fallbackTip(row).isEmpty());   // 空串 = 悬停没反应 = 这个 bug 又回来了
        }
    }
}

// 20260925 ZJH A8：写了说明的参数原先**只**显示说明——范围、缺省、键名反倒看不到（兜底那批倒都有）
TEST_CASE("A8 参数提示: 有说明时说明在前、事实另起一行；没说明时只有事实") {
    PropertyRow row;
    row.strKey = QStringLiteral("threshold");
    row.type = ParamType::Double;
    row.varMin = 1.0; row.varMax = 255.0; row.varDefault = 20.0;
    row.nDecimals = 1;
    CHECK(paramTooltip(row) == fallbackTip(row));   // 没说明：只有事实
    row.strTip = QStringLiteral("边缘对比度门槛：调高只留强边，调低会抓到纹理");
    const QString strTip = paramTooltip(row);
    CHECK(strTip.startsWith(row.strTip + QLatin1Char('\n')));   // 说明在前、另起一行
    CHECK(strTip.contains(QStringLiteral("255.0")));             // 修复前：写了说明的看不到范围
    CHECK(strTip.contains(QStringLiteral("缺省 20.0")));
    CHECK(strTip.contains(QStringLiteral("threshold")));
}

// 20260922 ZJH 上一条测的是函数本身；这一条测的是**真实算子的规格里确实有没写提示的参数**——
// 也就是「兜底不是多余的」。若哪天有人把提示补齐了，这条会红，那时删掉它即可（是好消息）。
// 反过来更重要：它挡住「把兜底删掉、理由是反正提示都写了」这种改动
TEST_CASE("属性表兜底提示: 现场档确实存在没写提示的参数，兜底不是多余的") {
    const QVector<ParamSpec> vecSpecs = toolRegistry().paramSpecs(QStringLiteral("ShapeMatch"));
    REQUIRE(!vecSpecs.isEmpty());                 // 先判长度再取值（Debug 版 Qt 越界会弹模态框挂住进程）

    int nFieldNoTip = 0;                          // 现场档里没写提示的个数
    for (const ParamSpec& spec : vecSpecs) {
        if (spec.tier == ParamTier::Field && spec.strTip.isEmpty()) ++nFieldNoTip;
    }
    CHECK(nFieldNoTip > 0);                       // 有就说明兜底在干实事（当前是 minScore / angleStart / angleExtent 等）
}

TEST_CASE("PropertyModel A2: 操作员身份提交被拒，方案一个字不变、也不置脏") {
    // 20260925 ZJH 这是第二道闸。第一道是「身份不够就退出调机态」，这一道挡住第一道没想到的路：
    // 属性面板有好几份（编辑器右栏、节点设置窗口），将来还会有别的入口，只在提交口核一次就全覆盖
    PermGuard::instance().logout();   // 操作员
    REQUIRE_FALSE(PermGuard::instance().can(Capability::EditParams));
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const double dBefore = model.value(QStringLiteral("minScore")).toDouble();
    QString strErr;
    QStringList lstFixes;
    CHECK_FALSE(model.commit(s, toolRegistry(), QStringLiteral("minScore"), 0.123, &strErr, &lstFixes));
    CHECK(strErr.contains(QStringLiteral("登录")));   // 说清楚怎么办，而不是一句"失败"
    CHECK(model.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(dBefore));
    CHECK_FALSE(s.isDirty());   // 没有碰方案：不置脏、不热更新、不记审计

    // 对照：同一个提交，工程师身份就放行
    EngineerSession eng;
    CHECK(model.commit(s, toolRegistry(), QStringLiteral("minScore"), 0.123, &strErr, &lstFixes));
}

TEST_CASE("Q2d-T8 触发工位的目标是下拉：列本方案其它工位（不含自己），当前值不在方案里也留着；工具库里有它") {
    static ToolRegistry s_reg;   // 20261011 ZJH 插件 + 内置流程工具
    if (!s_reg.has(QStringLiteral("TriggerStation"))) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        QString strErr;
        REQUIRE_MESSAGE(registerBuiltinFlowTools(s_reg, &strErr), strErr.toStdString());
    }
    Solution s = Solution::makeDefault();
    StationDef st2;
    st2.strName = QStringLiteral("工位2");
    s.stations.push_back(st2);
    StationDef st3;
    st3.strName = QStringLiteral("工位3");
    s.stations.push_back(st3);
    FlowNode trig;
    trig.strName = QStringLiteral("触发");
    trig.strType = QStringLiteral("TriggerStation");
    trig.params.set(QStringLiteral("target"), QStringLiteral("已删的工位"));
    s.station(QStringLiteral("工位1"))->flow.nodes.push_back(trig);
    PropertyModel m;
    m.setNode(s, s_reg, QStringLiteral("工位1"), QStringLiteral("触发"));
    const PropertyRow* pTarget = nullptr;
    const QVector<PropertyRow> rows = m.rows();
    for (const PropertyRow& r : rows) {
        if (r.strKey == QStringLiteral("target")) pTarget = &r;
    }
    REQUIRE(pTarget != nullptr);
    CHECK(pTarget->type == ParamType::Enum);
    CHECK(pTarget->lstEnumValue.contains(QStringLiteral("工位2")));
    CHECK(pTarget->lstEnumValue.contains(QStringLiteral("工位3")));
    CHECK_FALSE(pTarget->lstEnumValue.contains(QStringLiteral("工位1")));   // 20261011 ZJH 不能触发自己
    CHECK(pTarget->lstEnumValue.contains(QStringLiteral("已删的工位")));      // 20261011 ZJH 当前值留着（看得见它指着谁）
    CHECK(pTarget->lstEnumText.size() == pTarget->lstEnumValue.size());
    CHECK(ToolCatalog::info(QStringLiteral("TriggerStation")).strDisplay == QStringLiteral("触发工位"));
}

TEST_CASE("Q16a 评审 A-A12 / B-M3 属性面板: 依赖链往上走——卡尺单边模式下「取对」藏了，节距两个参数也藏；边对模式按取对显示") {
    // 20261021 ZJH 节距两参数依赖「取对」（最宽 / 全部显示），「取对」又依赖「量测模式」（边对才显示）
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode node;
    node.strName = QStringLiteral("卡尺");
    node.strType = QStringLiteral("Caliper");
    pDef->flow.nodes.push_back(node);
    auto fnVisible = [&](const QString& strMode, const QString& strSelect, const QString& strKey) {
        pDef->flow.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("mode"), strMode);
        pDef->flow.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("pairSelect"), strSelect);
        PropertyModel model;
        model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("卡尺"));
        for (const PropertyRow& r : model.rows()) {
            if (r.strKey == strKey) return model.isVisible(r);
        }
        FAIL("row not found");
        return false;
    };
    CHECK(fnVisible(QStringLiteral("pairs"), QStringLiteral("widest"), QStringLiteral("pitchMinMin")));
    CHECK(fnVisible(QStringLiteral("pairs"), QStringLiteral("all"), QStringLiteral("pitchMaxMax")));
    CHECK_FALSE(fnVisible(QStringLiteral("pairs"), QStringLiteral("first"), QStringLiteral("pitchMinMin")));
    CHECK_FALSE(fnVisible(QStringLiteral("pos"), QStringLiteral("widest"), QStringLiteral("pitchMinMin")));   // 20261021 ZJH 取对藏着、值是缺省「最宽」
    CHECK_FALSE(fnVisible(QStringLiteral("pos"), QStringLiteral("widest"), QStringLiteral("pairSelect")));
    CHECK(fnVisible(QStringLiteral("pos"), QStringLiteral("widest"), QStringLiteral("edgeSelect")));
}
// 20261111 ZJH 属性表：几何运算「取卡尺的边」所选卡尺是单边模式时，edgeA / edgeB 行的「第二边 / 两边中点」记为不可选，当前值不动
TEST_CASE("PropertyModel GeoCalc edge rows: a single-edge caliper marks second edge and midpoint as off, a pair-mode caliper marks nothing, the stored value stays") {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode caliperPos; caliperPos.strName = QStringLiteral("卡尺单"); caliperPos.strType = QStringLiteral("Caliper");
    caliperPos.params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    FlowNode caliperPair; caliperPair.strName = QStringLiteral("卡尺对"); caliperPair.strType = QStringLiteral("Caliper");
    FlowNode geo; geo.strName = QStringLiteral("几何运算"); geo.strType = QStringLiteral("GeoCalc");
    geo.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺单"));
    geo.params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺对"));
    geo.params.set(QStringLiteral("edgeA"), QStringLiteral("edge2"));   // 20261111 ZJH 当前值已是第二边
    pDef->flow.nodes.push_back(caliperPos);
    pDef->flow.nodes.push_back(caliperPair);
    pDef->flow.nodes.push_back(geo);
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("几何运算"));
    const PropertyRow* pA = nullptr;
    const PropertyRow* pB = nullptr;
    const QVector<PropertyRow> rows = model.rows();
    for (const PropertyRow& r : rows) {
        if (r.strKey == QStringLiteral("edgeA")) pA = &r;
        if (r.strKey == QStringLiteral("edgeB")) pB = &r;
    }
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(pA->lstEnumOff == QStringList({QStringLiteral("edge2"), QStringLiteral("mid")}));
    CHECK_FALSE(pA->strEnumOffWhy.isEmpty());
    CHECK(pA->varValue.toString() == QStringLiteral("edge2"));   // 20261111 ZJH 不自动改值
    CHECK(pB->lstEnumOff.isEmpty());
}
