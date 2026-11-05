// 20260918 ZJH P1「连线即数据」（用户 09-18 对照参考软件 XXVision）：连线时把下游的「输入图键」自动绑到
// 上游那条链出的图上。这一份用例钉的是那条翻译规则本身（纯函数，不碰任何部件）。
//
// 为什么这条规则值得单独一份用例：现场最容易踩的坑是"在 图像源→找圆 中间插一个预处理，找圆仍然读原图"——
// 线画对了、结果是错的、而且**不报任何错**。规则写歪一点（比如停在第一跳、或者给不出图的节点也造一个
// image 键）都会把这个静默错误换个方式重现，只有逐条钉死才拦得住
#include <doctest/doctest.h>

#include "FlowReorder.h"   // 20260927 ZJH P4：换位计划
#include "ImageBinding.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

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

FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

QString imageFromOf(const Flow& f, const QString& strName) {
    const FlowNode* p = f.node(strName);
    return p ? p->params.value(QStringLiteral("imageFrom")).toString() : QString();
}

}   // namespace

TEST_CASE("ImageBinding 09-18: 谁吃图、谁出图——按算子规格判，不按类型名硬编码") {
    // 20260918 ZJH 吃图的（规格里有 imageFrom）：22 个算子；出图的只有四个。两张名单都按规格问，
    // 将来新加的算子只要声明了对应的键/字段就自动纳入，不必回来改这里
    CHECK(nodeTakesImageInput(reg(), QStringLiteral("FindCircle")));
    CHECK(nodeTakesImageInput(reg(), QStringLiteral("Preprocess")));
    CHECK_FALSE(nodeTakesImageInput(reg(), QStringLiteral("Judge")));        // 判定只读结果表里的标量
    CHECK_FALSE(nodeTakesImageInput(reg(), QStringLiteral("没有这个类型")));  // 未知类型：空表 → 假，不崩

    CHECK(nodeEmitsImage(reg(), QStringLiteral("ImageSource")));
    CHECK(nodeEmitsImage(reg(), QStringLiteral("Preprocess")));
    CHECK(nodeEmitsImage(reg(), QStringLiteral("Rectify")));
    CHECK_FALSE(nodeEmitsImage(reg(), QStringLiteral("FindCircle")));        // 找圆出的是圆心半径，不是图
    CHECK_FALSE(nodeEmitsImage(reg(), QStringLiteral("Judge")));
}

TEST_CASE("ImageBinding 09-18: 上游出图就接它；不出图就继承它读的那张（不能停在第一跳）") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")),
               mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch")),
               mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))};
    f.edges = {{QStringLiteral("图像源"), QStringLiteral("形状匹配")},
               {QStringLiteral("形状匹配"), QStringLiteral("卡尺")}};

    // 上游自己出图：直接接它
    CHECK(imageKeyForUpstream(f, reg(), QStringLiteral("图像源")) == QStringLiteral("图像源.image"));

    // 20260918 ZJH 上游**不出图**（形状匹配出的是位姿）：必须继承它读的那张，不能给出一个
    // 「形状匹配.image」——那个键根本不存在，算子会报"没有输入图"，而用户只是画了一根再正常不过的线
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    CHECK(imageKeyForUpstream(f, reg(), QStringLiteral("形状匹配")) == QStringLiteral("图像源.image"));

    // 它自己也没设 imageFrom：沿首前驱继续往上溯，直到找到出图的那个
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("imageFrom"), QString());
    CHECK(imageKeyForUpstream(f, reg(), QStringLiteral("形状匹配")) == QStringLiteral("图像源.image"));

    // 整条链上一张图都出不来：空串，调用方据此保持原值（让算子照常报错，比悄悄换一张图诚实）
    Flow bare;
    bare.nodes = {mk(QStringLiteral("判定"), QStringLiteral("Judge"))};
    CHECK(imageKeyForUpstream(bare, reg(), QStringLiteral("判定")).isEmpty());
    CHECK(imageKeyForUpstream(bare, reg(), QStringLiteral("不存在的节点")).isEmpty());
}

TEST_CASE("ImageBinding 09-18: 插一个预处理进去，下游自动改读它——这正是现场最容易错的那一步") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")),
               mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")),
               mk(QStringLiteral("找圆"), QStringLiteral("FindCircle")),
               mk(QStringLiteral("判定"), QStringLiteral("Judge"))};

    // ① 图像源 → 找圆：找圆读原图
    REQUIRE(bindImageInput(f, reg(), QStringLiteral("图像源"), QStringLiteral("找圆")));
    CHECK(imageFromOf(f, QStringLiteral("找圆")) == QStringLiteral("图像源.image"));

    // ② 改接到预处理：找圆改读预处理的输出。**无条件覆盖**——用户刚画的这根线就是他的意图，
    // 比参数表里上一次留下的字符串更能代表"现在想要什么"
    REQUIRE(bindImageInput(f, reg(), QStringLiteral("预处理"), QStringLiteral("找圆")));
    CHECK(imageFromOf(f, QStringLiteral("找圆")) == QStringLiteral("预处理.image"));

    // ③ 再绑一次同样的值：返回假（没改），调用方据此不记撤销命令——否则撤销栈里会堆一串空命令
    CHECK_FALSE(bindImageInput(f, reg(), QStringLiteral("预处理"), QStringLiteral("找圆")));

    // ④ 不吃图的节点（判定）：一个字都不写，连键都不该凭空多出来
    CHECK_FALSE(bindImageInput(f, reg(), QStringLiteral("预处理"), QStringLiteral("判定")));
    CHECK(imageFromOf(f, QStringLiteral("判定")).isEmpty());

    // ⑤ 上游出不了图：保持原值不动（此前绑的「预处理.image」还在）
    CHECK_FALSE(bindImageInput(f, reg(), QStringLiteral("判定"), QStringLiteral("找圆")));
    CHECK(imageFromOf(f, QStringLiteral("找圆")) == QStringLiteral("预处理.image"));

    // ⑥ 目标节点不存在：安静返回假，不崩
    CHECK_FALSE(bindImageInput(f, reg(), QStringLiteral("图像源"), QStringLiteral("没有这个节点")));
}

TEST_CASE("ImageBinding 09-18: 成环的草稿不会把界面线程转死") {
    // 20260918 ZJH 正常路径下 FlowCanvasModel::connect 挡住了成环，但本函数也会被"正在编辑、还没提交"的
    // 草稿调用。环保护缺了就是界面线程死循环——比算错一个键严重得多，单独钉一条
    Flow f;
    f.nodes = {mk(QStringLiteral("A"), QStringLiteral("FindCircle")),
               mk(QStringLiteral("B"), QStringLiteral("FindCircle"))};
    f.edges = {{QStringLiteral("A"), QStringLiteral("B")}, {QStringLiteral("B"), QStringLiteral("A")}};
    CHECK(imageKeyForUpstream(f, reg(), QStringLiteral("A")).isEmpty());   // 转一圈回到起点就停，返回空串
}

TEST_CASE("ImageBinding 09-18: 继承来的键指向一个不存在的节点时不认它，不把假键往下游传染") {
    // 20260918 ZJH 为什么会出现这种键：FlowCanvasModel::addNode 给新节点填的是**规格缺省值**，
    // 而 22 个吃图算子的缺省都是「图像源.image」。用户把采集节点命名成「相机A」时，一个刚拖进来、
    // 还没连线的找圆，imageFrom 就指着一个流程里根本没有的「图像源」——照抄它就等于把这个假键传染下去，
    // 下游运行期报"没有输入图：图像源.image"，而用户从头到尾没见过叫这个名字的节点
    Flow f;
    f.nodes = {mk(QStringLiteral("相机A"), QStringLiteral("ImageSource")),
               mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch")),
               mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))};
    f.edges = {{QStringLiteral("相机A"), QStringLiteral("形状匹配")}};
    // 形状匹配还带着规格缺省的那个假键
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    // 从它往上溯：假键不认，继续沿前驱找到真正出图的「相机A」
    CHECK(imageKeyForUpstream(f, reg(), QStringLiteral("形状匹配")) == QStringLiteral("相机A.image"));
    // 于是连 形状匹配→卡尺 时，卡尺拿到的是真键
    REQUIRE(bindImageInput(f, reg(), QStringLiteral("形状匹配"), QStringLiteral("卡尺")));
    CHECK(imageFromOf(f, QStringLiteral("卡尺")) == QStringLiteral("相机A.image"));
}

// 20260926 ZJH D1-R1/R2：删线之后下游的输入图该改读哪张。复查撞过的两处：剩下的线里明明还有谁供着原来那张图也被改绑走；
// 首个剩下的前驱出不了图就放弃、不看后面能出图的
TEST_CASE("D1-R2: rebindKeyAfterDisconnect——还有谁供着就不动；改读第一条出得了图的链") {
    Flow f;
    FlowNode src = mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"));
    FlowNode pre = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    pre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode loc = mk(QStringLiteral("定位"), QStringLiteral("ShapeMatch"));   // 不出图：沿自己的输入图键继承
    loc.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    FlowNode jud = mk(QStringLiteral("判定"), QStringLiteral("Judge"));        // 不出图也不吃图、没有前驱：一张图都给不出
    FlowNode cal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    f.nodes << src << pre << loc << jud << cal;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("定位")}
            << FlowEdge{QStringLiteral("判定"), QStringLiteral("卡尺")} << FlowEdge{QStringLiteral("定位"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("预处理"), QStringLiteral("卡尺")} << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")};
    REQUIRE(imageKeyForUpstream(f, reg(), QStringLiteral("判定")).isEmpty());   // 夹具前提：判定一张图都给不出
    // 删「定位→卡尺」：卡尺读的 预处理.image 仍由「预处理→卡尺」直接供着 → 不动（复查场景）
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("定位"), QStringLiteral("卡尺"),
                                   {QStringLiteral("判定"), QStringLiteral("预处理"), QStringLiteral("图像源")}).isEmpty());
    // 复查原场景：排在前面的前驱给的是**别的**图（图像源.image），后面的「预处理」才供着原来那张 → 仍然不动，不能改读前面那张
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("定位"), QStringLiteral("卡尺"),
                                   {QStringLiteral("图像源"), QStringLiteral("预处理")}).isEmpty());
    // 删「预处理→卡尺」：定位经同一条链仍给出 预处理.image → 不动
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("预处理"), QStringLiteral("卡尺"),
                                   {QStringLiteral("判定"), QStringLiteral("定位"), QStringLiteral("图像源")}).isEmpty());
    // 定位、预处理两条都断了（同一批），剩判定（出不了图，跳过）与图像源 → 改读 图像源.image
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("预处理"), QStringLiteral("卡尺"),
                                   {QStringLiteral("判定"), QStringLiteral("图像源")}) == QStringLiteral("图像源.image"));
    // 剩下的一张图都出不了 → 不动（让算子照常报错，不悄悄换一张不相干的）
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("预处理"), QStringLiteral("卡尺"), {QStringLiteral("判定")}).isEmpty());
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("预处理"), QStringLiteral("卡尺"), {}).isEmpty());
    // 20260926 ZJH D1-R3：下面三条原先是空断言（复查指出：删掉它们声称钉住的判据照样过），改成剩下的前驱**出得了别的图**的场景——
    // 判据一删就会改绑，断言才咬得住
    // 下游手工指到了一个不在前驱里的相机：读的不是这条线的图 → 不动（不能因为删了一根不相干的线就被改读图像源）
    Flow f2 = f;
    f2.nodes << mk(QStringLiteral("相机B"), QStringLiteral("ImageSource"));
    f2.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机B.image"));
    CHECK(rebindKeyAfterDisconnect(f2, reg(), QStringLiteral("定位"), QStringLiteral("卡尺"), {QStringLiteral("图像源")}).isEmpty());
    // 多键节点（光度立体）：一个字都不碰——改成单键就是 09-23 那种整个工位起不来
    Flow f3 = f;
    FlowNode photo = mk(QStringLiteral("光度"), QStringLiteral("PhotometricStereo"));
    photo.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    f3.nodes << photo;
    f3.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("光度")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("光度")};
    CHECK(rebindKeyAfterDisconnect(f3, reg(), QStringLiteral("图像源"), QStringLiteral("光度"), {QStringLiteral("预处理")}).isEmpty());
    // 不吃图的节点（判定）哪怕参数里带着一个 imageFrom：不动
    Flow f4 = f;
    f4.node(QStringLiteral("判定"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    f4.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("判定")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("判定")};
    CHECK(rebindKeyAfterDisconnect(f4, reg(), QStringLiteral("图像源"), QStringLiteral("判定"), {QStringLiteral("预处理")}).isEmpty());
}

// 20260927 ZJH P4：稀疏配方里没写 imageFrom 的节点按规格缺省（图像源.image）在读——删线改绑要把它当成「跟着线走的」
TEST_CASE("P4: rebindKeyAfterDisconnect——没写输入图键按规格缺省算") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"))
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));   // 卡尺没写 imageFrom：实际读 图像源.image
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("预处理"), QStringLiteral("卡尺")};
    // 删「图像源→卡尺」：剩下的预处理给的是别的图 → 改读 预处理.image（原先当空串，从不改绑）
    CHECK(rebindKeyAfterDisconnect(f, reg(), QStringLiteral("图像源"), QStringLiteral("卡尺"), {QStringLiteral("预处理")})
          == QStringLiteral("预处理.image"));
}

// 20260927 ZJH P4：清单里上移 / 下移之后输入图跟着换——原先只换线不换参数，线画的是新顺序、各节点读的还是旧上游
TEST_CASE("P4: rebindAfterReorder——跟着线走的改读新上游；手工指的、不吃图的不动") {
    // 图像源 → 预处理1（没写 imageFrom，按缺省读图像源）→ 预处理2 → 卡尺；把预处理2 上移到预处理1 之前
    Flow f;
    FlowNode pre2 = mk(QStringLiteral("预处理2"), QStringLiteral("Preprocess"));
    pre2.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理1.image"));
    FlowNode cal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理2.image"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("预处理1"), QStringLiteral("Preprocess")) << pre2 << cal;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理1")} << FlowEdge{QStringLiteral("预处理1"), QStringLiteral("预处理2")}
            << FlowEdge{QStringLiteral("预处理2"), QStringLiteral("卡尺")};
    ReorderPlan plan;
    REQUIRE(planSwapInChain(f, QStringLiteral("预处理2"), true, &plan, nullptr));
    const QVector<QPair<QString, QString>> vec = rebindAfterReorder(f, reg(), plan.vecRemove, plan.vecAdd);
    const QVector<QPair<QString, QString>> vecWant = {{QStringLiteral("预处理2"), QStringLiteral("图像源.image")},
                                                      {QStringLiteral("预处理1"), QStringLiteral("预处理2.image")},   // 稀疏也认
                                                      {QStringLiteral("卡尺"), QStringLiteral("预处理1.image")}};
    CHECK(vec == vecWant);

    // 不出图的节点居中：图像源 → 定位 → 预处理 → 卡尺，预处理上移。定位改读预处理；卡尺经定位继承的仍是预处理.image——
    // 必须按**改后**的定位继承，不然卡尺会被改回原图
    Flow g;
    FlowNode loc = mk(QStringLiteral("定位"), QStringLiteral("ShapeMatch"));
    loc.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode pre = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    pre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode cal2 = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    cal2.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    g.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << loc << pre << cal2;
    g.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位")} << FlowEdge{QStringLiteral("定位"), QStringLiteral("预处理")}
            << FlowEdge{QStringLiteral("预处理"), QStringLiteral("卡尺")};
    ReorderPlan planG;
    REQUIRE(planSwapInChain(g, QStringLiteral("预处理"), true, &planG, nullptr));
    const QVector<QPair<QString, QString>> vecG = rebindAfterReorder(g, reg(), planG.vecRemove, planG.vecAdd);
    CHECK(vecG == QVector<QPair<QString, QString>>{{QStringLiteral("定位"), QStringLiteral("预处理.image")}});

    // 卡尺手工指着相机B，上移越过预处理2：图像源 → 预处理1 → 卡尺 → 预处理2 → 判定。
    // 卡尺没在跟线走：不动（不能被改读预处理1）；预处理2 跟着线走，新上游卡尺不出图、读的是相机B → 接着读相机B（与当场连这根线同一规则）；
    // 判定不吃图：不动
    Flow h = f;
    h.nodes << mk(QStringLiteral("相机B"), QStringLiteral("ImageSource")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    h.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("相机B.image"));
    h.node(QStringLiteral("预处理1"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    h.edges << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("判定")};
    ReorderPlan planH;
    REQUIRE(planSwapInChain(h, QStringLiteral("卡尺"), true, &planH, nullptr));
    const QVector<QPair<QString, QString>> vecH = rebindAfterReorder(h, reg(), planH.vecRemove, planH.vecAdd);
    CHECK(vecH == QVector<QPair<QString, QString>>{{QStringLiteral("预处理2"), QStringLiteral("相机B.image")}});

    // 被越过的节点有两个前驱：换上来的节点接手两条加边，只按首前驱判一次（不能被第二条加边盖成相机B）
    Flow k;
    FlowNode preK = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    preK.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode calK = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    calK.params.set(QStringLiteral("imageFrom"), QStringLiteral("锐化.image"));
    FlowNode sharpK = mk(QStringLiteral("锐化"), QStringLiteral("Preprocess"));
    sharpK.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    k.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("相机B"), QStringLiteral("ImageSource")) << preK
            << sharpK << calK;
    k.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("相机B"), QStringLiteral("预处理")}
            << FlowEdge{QStringLiteral("预处理"), QStringLiteral("锐化")} << FlowEdge{QStringLiteral("锐化"), QStringLiteral("卡尺")};
    ReorderPlan planK;
    REQUIRE(planSwapInChain(k, QStringLiteral("锐化"), true, &planK, nullptr));
    const QVector<QPair<QString, QString>> vecK = rebindAfterReorder(k, reg(), planK.vecRemove, planK.vecAdd);
    // 锐化 → 图像源（首前驱）；预处理 → 锐化；卡尺 → 预处理（其余不变）
    const QVector<QPair<QString, QString>> vecWantK = {{QStringLiteral("锐化"), QStringLiteral("图像源.image")},
                                                       {QStringLiteral("预处理"), QStringLiteral("锐化.image")},
                                                       {QStringLiteral("卡尺"), QStringLiteral("预处理.image")}};
    CHECK(vecK == vecWantK);
}

// 20260927 ZJH P4 复查（wf_f98c4cab-110）：换位只判加边终点漏掉的两类
TEST_CASE("P4-R1: rebindAfterReorder——经不出图节点继承的更下游跟着改；被越过者读第二个前驱时按它跟的那条") {
    // 逐根连线：图像源→预处理1→预处理2→定位（不出图）→卡尺。卡尺连线时抄的是定位读的 预处理2.image（显式）。
    // 预处理2 上移后定位改读 预处理1.image——卡尺必须跟着改，不然定位与卡尺读成两张图
    Flow f;
    FlowNode pre1 = mk(QStringLiteral("预处理1"), QStringLiteral("Preprocess"));
    pre1.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode pre2 = mk(QStringLiteral("预处理2"), QStringLiteral("Preprocess"));
    pre2.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理1.image"));
    FlowNode loc = mk(QStringLiteral("定位"), QStringLiteral("ShapeMatch"));
    loc.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理2.image"));
    FlowNode cal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理2.image"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << pre1 << pre2 << loc << cal;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理1")} << FlowEdge{QStringLiteral("预处理1"), QStringLiteral("预处理2")}
            << FlowEdge{QStringLiteral("预处理2"), QStringLiteral("定位")} << FlowEdge{QStringLiteral("定位"), QStringLiteral("卡尺")};
    REQUIRE(imageKeyForUpstream(f, reg(), QStringLiteral("定位")) == QStringLiteral("预处理2.image"));   // 夹具前提：卡尺是跟着线走的
    ReorderPlan plan;
    REQUIRE(planSwapInChain(f, QStringLiteral("预处理2"), true, &plan, nullptr));
    const QVector<QPair<QString, QString>> vecWant = {{QStringLiteral("预处理2"), QStringLiteral("图像源.image")},
                                                      {QStringLiteral("预处理1"), QStringLiteral("预处理2.image")},
                                                      {QStringLiteral("定位"), QStringLiteral("预处理1.image")},
                                                      {QStringLiteral("卡尺"), QStringLiteral("预处理1.image")}};
    CHECK(rebindAfterReorder(f, reg(), plan.vecRemove, plan.vecAdd) == vecWant);

    // 被越过的预处理有两个前驱、读的是后连的相机B：锐化上移后接手这个位置，读相机B；预处理改读锐化
    Flow g;
    FlowNode preG = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    preG.params.set(QStringLiteral("imageFrom"), QStringLiteral("相机B.image"));
    FlowNode sharpG = mk(QStringLiteral("锐化"), QStringLiteral("Preprocess"));
    sharpG.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    g.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("相机B"), QStringLiteral("ImageSource")) << preG << sharpG;
    g.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("相机B"), QStringLiteral("预处理")}
            << FlowEdge{QStringLiteral("预处理"), QStringLiteral("锐化")};
    ReorderPlan planG;
    REQUIRE(planSwapInChain(g, QStringLiteral("锐化"), true, &planG, nullptr));
    const QVector<QPair<QString, QString>> vecWantG = {{QStringLiteral("锐化"), QStringLiteral("相机B.image")},
                                                       {QStringLiteral("预处理"), QStringLiteral("锐化.image")}};
    CHECK(rebindAfterReorder(g, reg(), planG.vecRemove, planG.vecAdd) == vecWantG);

    // 不相干的旁支（图像源→找圆，读 图像源.image）：拓扑序走到它也不动
    Flow h = f;
    FlowNode circle = mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    circle.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    h.nodes << circle;
    h.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("找圆")};
    ReorderPlan planH;
    REQUIRE(planSwapInChain(h, QStringLiteral("预处理2"), true, &planH, nullptr));
    CHECK(rebindAfterReorder(h, reg(), planH.vecRemove, planH.vecAdd) == vecWant);
}

// 20260927 ZJH P4-R1 复查（wf_c5be58b4-32b）：被换掉的那条线由「替它的新线」接，不在全部前驱里挑；换位后前驱先后不变
TEST_CASE("P4-R2: rebindAfterReorder——汇合节点跟替它的新线；原位换边不改首前驱") {
    // 卡尺有两个前驱：锐化（跟着它）与找圆（旁支，定 ROI 用）。锐化没写 imageFrom（按缺省读原图，没在跟预处理）。
    // 锐化上移后替掉「锐化→卡尺」的是「预处理→卡尺」——卡尺改读预处理（两步都做过的图），不能落到旁支找圆读原图
    Flow f;
    FlowNode circle = mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    circle.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode cal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("锐化.image"));
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"))
            << mk(QStringLiteral("锐化"), QStringLiteral("Preprocess")) << circle << cal;
    // 旁支先连（找圆→卡尺 排在 锐化→卡尺 前面）：换位后卡尺的前驱是 [找圆, 预处理]，「在全部前驱里取第一个」会落到找圆
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("找圆")} << FlowEdge{QStringLiteral("找圆"), QStringLiteral("卡尺")}
            << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("锐化")}
            << FlowEdge{QStringLiteral("锐化"), QStringLiteral("卡尺")};
    ReorderPlan plan;
    REQUIRE(planSwapInChain(f, QStringLiteral("锐化"), true, &plan, nullptr));
    const QVector<QPair<QString, QString>> vecWant = {{QStringLiteral("预处理"), QStringLiteral("锐化.image")},
                                                      {QStringLiteral("卡尺"), QStringLiteral("预处理.image")}};
    CHECK(rebindAfterReorder(f, reg(), plan.vecRemove, plan.vecAdd) == vecWant);

    // 被移的是不吃图的 PLC读：卡尺经它继承的是预处理那张，换位后预处理仍紧挨卡尺——谁都不改（不能落到旁支找圆）
    Flow g;
    FlowNode preG = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));
    preG.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode calG = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    calG.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    g.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << preG << mk(QStringLiteral("PLC读"), QStringLiteral("PlcRead"))
            << circle << calG;
    g.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("找圆")} << FlowEdge{QStringLiteral("找圆"), QStringLiteral("卡尺")}   // 旁支先连
            << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("PLC读")}
            << FlowEdge{QStringLiteral("PLC读"), QStringLiteral("卡尺")};
    REQUIRE(!nodeTakesImageInput(reg(), QStringLiteral("PlcRead")));   // 夹具前提
    ReorderPlan planG;
    REQUIRE(planSwapInChain(g, QStringLiteral("PLC读"), true, &planG, nullptr));
    CHECK(rebindAfterReorder(g, reg(), planG.vecRemove, planG.vecAdd).isEmpty());

    // 两个读同一张图的找圆互换：几何运算（不吃图不出图；20261103 ZJH 原用位置修正，随它删掉换成几何运算）汇合两条，卡尺经它的首前驱继承。换位原位换边，几何运算的首前驱
    // 仍是主链上的找圆——谁都不改（先删后追加会让旁支找圆C 变成首前驱，卡尺被改读原图）
    Flow h;
    FlowNode sharp = mk(QStringLiteral("锐化"), QStringLiteral("Preprocess"));
    sharp.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode ca = mk(QStringLiteral("找圆A"), QStringLiteral("FindCircle"));
    ca.params.set(QStringLiteral("imageFrom"), QStringLiteral("锐化.image"));
    FlowNode cb = mk(QStringLiteral("找圆B"), QStringLiteral("FindCircle"));
    cb.params.set(QStringLiteral("imageFrom"), QStringLiteral("锐化.image"));
    FlowNode cc = mk(QStringLiteral("找圆C"), QStringLiteral("FindCircle"));
    cc.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode calH = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    calH.params.set(QStringLiteral("imageFrom"), QStringLiteral("锐化.image"));
    h.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << sharp << ca << cb << cc
            << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc")) << calH;
    h.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("锐化")} << FlowEdge{QStringLiteral("锐化"), QStringLiteral("找圆A")}
            << FlowEdge{QStringLiteral("找圆A"), QStringLiteral("找圆B")} << FlowEdge{QStringLiteral("找圆B"), QStringLiteral("几何运算")}
            << FlowEdge{QStringLiteral("图像源"), QStringLiteral("找圆C")} << FlowEdge{QStringLiteral("找圆C"), QStringLiteral("几何运算")}
            << FlowEdge{QStringLiteral("几何运算"), QStringLiteral("卡尺")};
    REQUIRE(!nodeTakesImageInput(reg(), QStringLiteral("GeoCalc")));   // 夹具前提：几何运算不吃图，继承沿首前驱上溯
    REQUIRE(imageKeyForUpstream(h, reg(), QStringLiteral("几何运算")) == QStringLiteral("锐化.image"));
    ReorderPlan planH;
    REQUIRE(planSwapInChain(h, QStringLiteral("找圆B"), true, &planH, nullptr));
    CHECK(rebindAfterReorder(h, reg(), planH.vecRemove, planH.vecAdd).isEmpty());
}

// 20260927 ZJH P4 复查：撤销要写回的「旧有效值」——没写就是规格缺省，不是空串
TEST_CASE("P4-R1: effectiveImageFrom——写了取写的，没写取规格缺省，不吃图的是空串") {
    FlowNode cal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    CHECK(effectiveImageFrom(reg(), cal) == QStringLiteral("图像源.image"));
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    CHECK(effectiveImageFrom(reg(), cal) == QStringLiteral("预处理.image"));
    CHECK(effectiveImageFrom(reg(), mk(QStringLiteral("判定"), QStringLiteral("Judge"))).isEmpty());
}

TEST_CASE("P2-c2 imageCamerasOf: an image source names its camera (empty = the first, trimmed, misspelled source still a camera, file / folder none); tools follow every used image slot (imageFrom with the spec default, multi-key, imageFromB in tile mode) by the last dot; an upstream that does not emit an image or is disabled does not count; a judge, a single-camera station and a cycle give nothing") {
    const QStringList lstCams{QStringLiteral("CamA"), QStringLiteral("CamB")};   // 20261026 ZJH 两台相机的工位
    Flow f;   // 20261026 ZJH 被测流程
    FlowNode nA = mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"));                 // 20261026 ZJH 空相机 = 第一台
    FlowNode nB = mk(QStringLiteral("图像源.右"), QStringLiteral("ImageSource"));             // 20261026 ZJH 带点的名字（最后一个点切）
    nB.params.set(QStringLiteral("camera"), QStringLiteral(" CamB "));                        // 20261026 ZJH 两头空白（trim）
    FlowNode nTypo = mk(QStringLiteral("拼错来源"), QStringLiteral("ImageSource"));           // 20261026 ZJH 拼错的来源当相机（同 frameSourceOf）
    nTypo.params.set(QStringLiteral("source"), QStringLiteral("cam"));
    nTypo.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    FlowNode nFolder = mk(QStringLiteral("文件夹图"), QStringLiteral("ImageSource"));         // 20261026 ZJH 文件夹来源：没有相机
    nFolder.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    FlowNode nDefault = mk(QStringLiteral("卡尺缺省"), QStringLiteral("Caliper"));            // 20261026 ZJH 没写 imageFrom：按规格缺省「图像源.image」
    FlowNode nDot = mk(QStringLiteral("卡尺右"), QStringLiteral("Caliper"));                  // 20261026 ZJH 读带点名字的图像源
    nDot.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.右.image"));
    FlowNode nPre = mk(QStringLiteral("预处理"), QStringLiteral("Preprocess"));               // 20261026 ZJH 预处理读第二台
    nPre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.右.image"));
    FlowNode nCal = mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));                    // 20261026 ZJH 经预处理
    nCal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    FlowNode nTile = mk(QStringLiteral("拼接"), QStringLiteral("ImageTransform"));            // 20261026 ZJH 两张图拼接（imageFromB 只在 tile 下用）
    nTile.params.set(QStringLiteral("mode"), QStringLiteral("tile"));
    nTile.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    nTile.params.set(QStringLiteral("imageFromB"), QStringLiteral("图像源.右.image"));
    FlowNode nRot = mk(QStringLiteral("旋转"), QStringLiteral("ImageTransform"));             // 20261026 ZJH 不是拼接：imageFromB 不用，不算
    nRot.params.set(QStringLiteral("mode"), QStringLiteral("rotate"));
    nRot.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    nRot.params.set(QStringLiteral("imageFromB"), QStringLiteral("图像源.右.image"));
    FlowNode nSame = mk(QStringLiteral("同台拼接"), QStringLiteral("ImageTransform"));        // 20261026 ZJH 两张都来自同一台：只写一次
    nSame.params.set(QStringLiteral("mode"), QStringLiteral("tile"));
    nSame.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    nSame.params.set(QStringLiteral("imageFromB"), QStringLiteral("图像源.image"));
    FlowNode nShape = mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"));            // 20261026 ZJH 不出图的节点
    nShape.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode nBad = mk(QStringLiteral("读不出图"), QStringLiteral("Caliper"));                 // 20261026 ZJH 键指向不出图的节点：运行时读不到，不算
    nBad.params.set(QStringLiteral("imageFrom"), QStringLiteral("形状匹配.image"));
    FlowNode nOff = mk(QStringLiteral("停用预处理"), QStringLiteral("Preprocess"));            // 20261026 ZJH 停用的上游：图转发不下来
    nOff.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    nOff.bEnabled = false;
    FlowNode nAfterOff = mk(QStringLiteral("卡尺停"), QStringLiteral("Caliper"));
    nAfterOff.params.set(QStringLiteral("imageFrom"), QStringLiteral("停用预处理.image"));
    FlowNode nJudge = mk(QStringLiteral("判定"), QStringLiteral("Judge"));                     // 20261026 ZJH 不读图
    f.nodes << nA << nB << nTypo << nFolder << nDefault << nDot << nPre << nCal << nTile << nRot << nSame << nShape << nBad << nOff << nAfterOff << nJudge;
    const QHash<QString, QStringList> m = imageCamerasOf(f, reg(), lstCams);   // 20261026 ZJH 一次算完
    CHECK(m.value(QStringLiteral("图像源")) == QStringList{QStringLiteral("CamA")});
    CHECK(m.value(QStringLiteral("图像源.右")) == QStringList{QStringLiteral("CamB")});
    CHECK(m.value(QStringLiteral("拼错来源")) == QStringList{QStringLiteral("CamB")});
    CHECK_FALSE(m.contains(QStringLiteral("文件夹图")));
    CHECK(m.value(QStringLiteral("卡尺缺省")) == QStringList{QStringLiteral("CamA")});
    CHECK(m.value(QStringLiteral("卡尺右")) == QStringList{QStringLiteral("CamB")});   // 20261026 ZJH 不是「图像源」的 CamA
    CHECK(m.value(QStringLiteral("卡尺")) == QStringList{QStringLiteral("CamB")});
    CHECK(m.value(QStringLiteral("拼接")) == (QStringList{QStringLiteral("CamA"), QStringLiteral("CamB")}));   // 20261026 ZJH 两台都读
    CHECK(m.value(QStringLiteral("旋转")) == QStringList{QStringLiteral("CamA")});
    CHECK(m.value(QStringLiteral("同台拼接")) == QStringList{QStringLiteral("CamA")});   // 20261026 ZJH 去重
    CHECK_FALSE(m.contains(QStringLiteral("读不出图")));
    CHECK_FALSE(m.contains(QStringLiteral("卡尺停")));
    CHECK_FALSE(m.contains(QStringLiteral("判定")));
    CHECK(imageCamerasOf(f, reg(), QStringList{QStringLiteral("CamA")}).isEmpty());   // 20261026 ZJH 单相机工位不写
    Flow fCycle;   // 20261026 ZJH 成环（两个预处理互读）：没有、不转死
    FlowNode p1 = mk(QStringLiteral("P1"), QStringLiteral("Preprocess"));
    p1.params.set(QStringLiteral("imageFrom"), QStringLiteral("P2.image"));
    FlowNode p2 = mk(QStringLiteral("P2"), QStringLiteral("Preprocess"));
    p2.params.set(QStringLiteral("imageFrom"), QStringLiteral("P1.image"));
    fCycle.nodes << p1 << p2;
    CHECK(imageCamerasOf(fCycle, reg(), lstCams).isEmpty());
}
