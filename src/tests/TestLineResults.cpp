// 20261015 ZJH Q13d-T2 产线结果汇集器的用例（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R1、R6、R7）：
// 单次运行一单一条（各参与工位并一条、判定取与、状态取最差、缺席按补的状态算）；连续运行参与工位每条记录一条结果；不参与的工位不出结果；
// 结果号递增；值按结果区清单排（别的工位的项标志 0）；收件人先没了不崩；清单热换；结果区清单去掉核对有问题的项
#include <doctest/doctest.h>
#include "LineResults.h"         // 被测
#include "PluginHost.h"
#include "Solution.h"
#include "SolutionInterface.h"   // writeNodeExposes
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMutex>
#include <QThread>   // 20261020 ZJH Q15f-P1：单次运行计时用例里等一会儿

#include <thread>

using namespace quartz::vision;  // 20261015 ZJH 被测类型都在视觉内核命名空间里，用例里直接写短名

namespace {  // 20261015 ZJH 本文件私有的辅助函数，放匿名命名空间免得和别的用例文件撞名

// 20261015 ZJH 一项结果开放（带工位与节点，同 collectExposes 交出来的样子）
ExposeItem resItem(const char* szStation, const char* szNode, const char* szRef, const char* szName, ExposeType eType, int nSlot) {
    ExposeItem it;  // 20261015 ZJH 要拼出来的那一项
    it.eKind = ExposeKind::Result;  // 20261015 ZJH 种类固定为结果（结果区只收结果）
    it.strStation = QString::fromUtf8(szStation);  // 20261015 ZJH 所属工位名（源码里是 UTF-8 字面量）
    it.strNode = QString::fromUtf8(szNode);  // 20261015 ZJH 所属节点名
    it.strRef = QString::fromUtf8(szRef);  // 20261015 ZJH 节点里的结果键
    it.strName = QString::fromUtf8(szName);  // 20261015 ZJH 对外显示的名字
    it.eType = eType;  // 20261015 ZJH 对外的数据类型（DINT / BOOL / REAL 等）
    it.nSlot = nSlot;  // 20261015 ZJH 该类型里的位号
    return it;  // 20261015 ZJH 返回拼好的一项结果开放
}

// 20261015 ZJH 一个有效的开放结果值
ExposedValue val(const char* szNode, const char* szRef, const QVariant& v) {
    ExposedValue out;  // 20261015 ZJH 要拼出来的结果值
    out.strNode = QString::fromUtf8(szNode);  // 20261015 ZJH 出自哪个节点
    out.strRef = QString::fromUtf8(szRef);  // 20261015 ZJH 节点里的结果键（与清单项对上才会被填进去）
    out.value = v;  // 20261015 ZJH 值本身
    out.nFlags = exposeflag::kValid | exposeflag::kComputed;  // 20261015 ZJH 标成有效且本轮算过，模拟正常跑完的节点
    return out;  // 20261015 ZJH 返回这个有效值
}

// 20261015 ZJH 一条有帧、跑完的记录
RunRecord record(const char* szStation, bool bOk, const QVector<ExposedValue>& vec) {
    RunRecord rec;  // 20261015 ZJH 模拟工位跑完一轮交出的记录
    rec.strStation = QString::fromUtf8(szStation);  // 20261015 ZJH 哪个工位交的
    rec.bHasFrame = true;  // 20261015 ZJH 有帧（不是等帧超时）
    rec.bOk = bOk;  // 20261015 ZJH 工位判定 OK / NG
    rec.vecExposed = vec;  // 20261015 ZJH 这一轮的开放结果值
    return rec;  // 20261015 ZJH 返回造好的记录
}

// 20261015 ZJH 收件箱：记下收到的结果
struct Inbox : LineResultInbox {
    QVector<LineResultRecord> vec;  // 20261015 ZJH 按进箱顺序存收到的结果（单线程用例用，不加锁）
    void deliver(const LineResultRecord& rec) override { vec.push_back(rec); }  // 20261015 ZJH 收到一条就追加
};

// 20261015 ZJH 三项清单：甲.宽度（DINT 0）、乙.通过（BOOL 0）、丙.分（REAL 0，丙不参与）
QVector<ExposeItem> threeItems() {
    // 20261015 ZJH 返回三项结果区清单，顺序即结果里值的顺序
    return {resItem("甲", "测", "width", "宽度", ExposeType::DInt, 0), resItem("乙", "判", "ok", "通过", ExposeType::Bool, 0),
            resItem("丙", "算", "score", "分", ExposeType::Real, 0)};
}

// 20261015 ZJH 插件注册表（按进程只加载一次）
ToolRegistry& resultsRegistry() {
    static ToolRegistry s_registry;  // 20261015 ZJH 进程内共用的工具注册表
    static bool s_bLoaded = false;  // 20261015 ZJH 是否已加载过插件
    // 20261015 ZJH 第一次用才加载插件，之后直接复用
    if (!s_bLoaded) {
        PluginHost host;  // 20261015 ZJH 插件宿主，只负责把工具插件登记进注册表
        // 20261015 ZJH 从程序目录下 plugins/tools 加载全部工具插件（结果区清单核对要用 Template 的结果定义）
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;  // 20261015 ZJH 记下已加载，免得重复加载
    }
    return s_registry;  // 20261015 ZJH 返回已加载好的注册表
}

}   // namespace

// 20261015 ZJH 单次：两工位齐了并一条（判定取与、值按清单排、不参与的工位不算、齐了之后迟到的不再出）
TEST_CASE("Q13d-T2 result hub: a single job merges one record per participant into one result") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261015 ZJH 收件箱（汇集器只弱持有，这里持有强引用）
    hub.addInbox(pInbox);  // 20261015 ZJH 登记收件人
    hub.addInbox(pInbox);   // 20261015 ZJH 同一个加两次只记一次
    QVector<LineResultRecord> vecDone;   // 20261015 ZJH 完成回调收到的
    // 20261015 ZJH 挂单次完成回调，把收到的结果记下来核对回调确实只调一次
    hub.setSingleDone([&vecDone](const LineResultRecord& r) { vecDone.push_back(r); });
    // 20261015 ZJH 开一单单次运行：作业号 7、配方号 3、参与工位甲和乙
    hub.beginSingle(7, 3, {QStringLiteral("甲"), QStringLiteral("乙")});
    // 20261015 ZJH 开单后作业号立即可查，且处于等记录状态
    CHECK(hub.runningJobId() == 7);
    CHECK(hub.singlePending());
    hub.onRecord(record("甲", true, {val("测", "width", 5)}));  // 20261015 ZJH 甲先交：OK，宽度 5
    hub.onRecord(record("别的", true, {}));   // 20261015 ZJH 不参与：不管
    CHECK(pInbox->vec.isEmpty());             // 20261015 ZJH 乙还没到
    hub.onRecord(record("乙", false, {val("判", "ok", false)}));  // 20261015 ZJH 乙交：NG，齐了应出一条
    // 20261015 ZJH 齐了：收件箱和完成回调各收到恰好一条
    REQUIRE(pInbox->vec.size() == 1);
    REQUIRE(vecDone.size() == 1);
    const LineResultRecord& r = pInbox->vec[0];  // 20261015 ZJH 合并出来的那条结果
    // 20261015 ZJH 核对结果号、作业号、配方号、状态与判定
    CHECK(r.nResultId == 1);
    CHECK(r.nJobId == 7);
    CHECK(r.nRecipeNo == 3);
    CHECK(r.eState == LineResultState::Completed);
    CHECK(r.nJudge == linejudge::kNg);   // 20261015 ZJH 乙 NG：与
    CHECK(r.strStation.isEmpty());       // 20261015 ZJH 单次并了几个工位
    // 20261015 ZJH 值按清单三项排：甲的宽度有效、乙的通过有效、丙不在这一单
    REQUIRE(r.vecValues.size() == 3);
    CHECK(r.vecValues[0].strName == QStringLiteral("宽度"));
    CHECK(r.vecValues[0].value.toInt() == 5);
    CHECK((r.vecValues[0].nFlags & exposeflag::kValid) != 0);
    CHECK(r.vecValues[1].nSlot == 0);
    CHECK((r.vecValues[1].nFlags & exposeflag::kValid) != 0);
    CHECK(r.vecValues[2].nFlags == 0);   // 20261015 ZJH 丙不在这一单
    CHECK_FALSE(hub.singlePending());  // 20261015 ZJH 出过结果后不再等记录
    CHECK(hub.runningJobId() == 0);      // 20261015 ZJH 出过结果：作业结束
    hub.onRecord(record("甲", true, {val("测", "width", 6)}));   // 20261015 ZJH 迟到的：不再出
    // 20261015 ZJH 迟到的记录没多出结果，最近结果号仍是 1
    CHECK(pInbox->vec.size() == 1);
    CHECK(hub.lastResultId() == 1);
}

// 20261015 ZJH 单次：超时记录 = 失败；没齐时中止补一条（已到的值照填，没到的按补的状态算）；没有在等的单次时补不了
TEST_CASE("Q13d-T2 result hub: timeouts fail a single job; abortSingle hands in what arrived") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261015 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261015 ZJH 登记收件人
    // 20261015 ZJH 第 1 单：甲交来超时记录、乙正常交 → 整单失败
    hub.beginSingle(1, 0, {QStringLiteral("甲"), QStringLiteral("乙")});
    RunRecord t = record("甲", false, {});  // 20261015 ZJH 先造一条甲的记录，下一行改成超时
    t.bHasFrame = false;   // 20261015 ZJH 等帧超时的记录
    hub.onRecord(t);  // 20261015 ZJH 交入超时记录
    hub.onRecord(record("乙", true, {val("判", "ok", true)}));  // 20261015 ZJH 乙正常交，齐了出一条
    // 20261015 ZJH 出了一条，状态是失败
    REQUIRE(pInbox->vec.size() == 1);
    CHECK(pInbox->vec[0].eState == LineResultState::Failed);
    CHECK(pInbox->vec[0].nJudge == linejudge::kUnknown);   // 20261015 ZJH 没都跑完：没有判定
    // 20261015 ZJH 第 2 单：只到了甲就按中止补一条
    hub.beginSingle(2, 0, {QStringLiteral("甲"), QStringLiteral("乙")});
    hub.onRecord(record("甲", true, {val("测", "width", 9)}));  // 20261015 ZJH 甲交来宽度 9
    REQUIRE(hub.abortSingle(LineResultState::Aborted));  // 20261015 ZJH 乙没到就中止：应补出一条已中止
    // 20261015 ZJH 补出的是第 2 条结果，状态已中止
    REQUIRE(pInbox->vec.size() == 2);
    CHECK(pInbox->vec[1].nResultId == 2);
    CHECK(pInbox->vec[1].eState == LineResultState::Aborted);
    CHECK(pInbox->vec[1].vecValues[0].value.toInt() == 9);   // 20261015 ZJH 已到的值照填
    CHECK(pInbox->vec[1].vecValues[1].nFlags == 0);          // 20261015 ZJH 乙没到
    CHECK_FALSE(hub.abortSingle(LineResultState::Failed));   // 20261015 ZJH 已出过：没有在等的
    // 20261015 ZJH 第 3 单：唯一参与工位交来跑到一半被中止的记录 → 结果已中止
    hub.beginSingle(3, 0, {QStringLiteral("甲")});
    RunRecord ab = record("甲", true, {});  // 20261015 ZJH 先造一条甲的记录，下一行标成中止
    ab.report.bAborted = true;   // 20261015 ZJH 跑到一半被中止的一轮
    hub.onRecord(ab);  // 20261015 ZJH 交入，齐了出一条
    // 20261015 ZJH 出了第 3 条，状态已中止
    REQUIRE(pInbox->vec.size() == 3);
    CHECK(pInbox->vec[2].eState == LineResultState::Aborted);
    // 20261015 ZJH 第 4 单：一条记录都没到就按失败补
    hub.beginSingle(4, 0, {QStringLiteral("甲")});
    REQUIRE(hub.abortSingle(LineResultState::Failed));   // 20261015 ZJH 作业超时：一个都没到
    CHECK(pInbox->vec[3].eState == LineResultState::Failed);
}

// 20261015 ZJH 连续：参与工位每条记录一条结果（别的工位的项标志 0、带工位名）；结束作业之后的记录不出结果
TEST_CASE("Q13d-T2 result hub: a continuous job turns every participant record into one result") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261015 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261015 ZJH 登记收件人
    // 20261015 ZJH 开连续作业：作业号 9、配方号 5、参与工位甲和乙
    hub.beginContinuous(9, 5, {QStringLiteral("甲"), QStringLiteral("乙")});
    // 20261015 ZJH 连续作业有作业号，但不算在等的单次
    CHECK(hub.runningJobId() == 9);
    CHECK_FALSE(hub.singlePending());
    hub.onRecord(record("甲", true, {val("测", "width", 1)}));  // 20261015 ZJH 甲第一条：OK，宽度 1
    hub.onRecord(record("甲", false, {val("测", "width", 2)}));  // 20261015 ZJH 甲第二条：NG，宽度 2
    hub.onRecord(record("丙", true, {val("算", "score", 1.5f)}));   // 20261015 ZJH 不参与
    hub.onRecord(record("乙", true, {val("判", "ok", true)}));  // 20261015 ZJH 乙一条：OK
    // 20261015 ZJH 参与工位三条记录出三条结果，号递增、带作业号与工位名、判定逐条
    REQUIRE(pInbox->vec.size() == 3);
    CHECK(pInbox->vec[0].nResultId == 1);
    CHECK(pInbox->vec[2].nResultId == 3);
    CHECK(pInbox->vec[0].nJobId == 9);
    CHECK(pInbox->vec[0].strStation == QStringLiteral("甲"));
    CHECK(pInbox->vec[0].nJudge == linejudge::kOk);
    CHECK(pInbox->vec[1].nJudge == linejudge::kNg);
    CHECK(pInbox->vec[1].vecValues[0].value.toInt() == 2);
    CHECK(pInbox->vec[1].vecValues[1].nFlags == 0);   // 20261015 ZJH 乙的项不在这条
    CHECK(pInbox->vec[2].vecValues[0].nFlags == 0);   // 20261015 ZJH 甲的项不在乙那条
    hub.endJob();  // 20261015 ZJH 结束连续作业
    CHECK(hub.runningJobId() == 0);  // 20261015 ZJH 作业号清零
    hub.onRecord(record("甲", true, {}));  // 20261015 ZJH 结束之后再来的记录
    CHECK(pInbox->vec.size() == 3);  // 20261015 ZJH 不再出结果
}

// 20261015 ZJH 收件人先没了：不崩、清掉；清单热换：下一条按新清单排
TEST_CASE("Q13d-T2 result hub: a vanished inbox is skipped and a swapped layout applies to the next result") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 先装三项清单
    auto pKeep = std::make_shared<Inbox>();  // 20261015 ZJH 一直活着的收件人
    hub.addInbox(pKeep);  // 20261015 ZJH 登记它
    // 20261015 ZJH 作用域块：登记一个收件人后让它出块即析构，汇集器手里只剩失效的弱引用
    {
        auto pGone = std::make_shared<Inbox>();  // 20261015 ZJH 马上要没的收件人
        hub.addInbox(pGone);  // 20261015 ZJH 登记它
    }   // 20261015 ZJH 这个收件人没了
    hub.beginContinuous(1, 0, {QStringLiteral("甲")});  // 20261015 ZJH 开连续作业，只有甲参与
    hub.onRecord(record("甲", true, {val("测", "width", 3)}));  // 20261015 ZJH 投一条：不能因失效收件人崩
    // 20261015 ZJH 活着的收件人照收，值按旧的三项清单排
    REQUIRE(pKeep->vec.size() == 1);
    CHECK(pKeep->vec[0].vecValues.size() == 3);
    hub.setLayout({resItem("甲", "测", "width", "宽度", ExposeType::DInt, 4)});   // 20261015 ZJH 热换：只剩一项、位号改 4
    hub.onRecord(record("甲", true, {val("测", "width", 3)}));  // 20261015 ZJH 换清单后再投一条
    // 20261015 ZJH 新一条按新清单排：只有一项、位号 4
    REQUIRE(pKeep->vec.size() == 2);
    REQUIRE(pKeep->vec[1].vecValues.size() == 1);
    CHECK(pKeep->vec[1].vecValues[0].nSlot == 4);
}

// 20261015 ZJH 结果区清单：只要结果、去掉核对有问题的（手改文件留下的撞位）并说出原因；参数不进
TEST_CASE("Q13d-T2 result layout: only problem-free results of the solution go into the result area") {
    REQUIRE(resultsRegistry().has(QStringLiteral("Template")));  // 20261015 ZJH 前提：Template 插件已加载（没加载后面核对无从谈起）
    Solution sol = Solution::makeEmpty(QStringLiteral("结果区"));  // 20261015 ZJH 空方案
    StationDef def;  // 20261015 ZJH 一个工位
    def.strName = QStringLiteral("甲");  // 20261015 ZJH 工位名甲
    for (const char* szNode : {"模板", "模板2"}) {   // 20261015 ZJH 两个模板节点
        FlowNode node;  // 20261015 ZJH 一个流程节点
        node.strName = QString::fromUtf8(szNode);  // 20261015 ZJH 节点名
        node.strType = QStringLiteral("Template");  // 20261015 ZJH 节点类型：模板匹配
        def.flow.nodes.push_back(node);  // 20261015 ZJH 加进工位流程
    }
    sol.stations.push_back(def);  // 20261015 ZJH 工位加进方案
    ExposeItem p;   // 20261015 ZJH 一项参数（不进结果区）
    p.eKind = ExposeKind::Param;  // 20261015 ZJH 种类：参数
    p.strRef = QStringLiteral("delayMs");  // 20261015 ZJH 节点参数键
    p.strName = QStringLiteral("延时");  // 20261015 ZJH 对外名字
    p.eType = ExposeType::DInt;  // 20261015 ZJH 对外类型 DINT
    // 20261015 ZJH 「模板」节点开放一项参数 + 一项结果宽一（DINT 第 0 位）
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("模板")),
                     {p, resItem("", "", "width", "宽一", ExposeType::DInt, 0)});
    // 20261015 ZJH 「模板2」节点开放宽二（与宽一撞位，模拟手改文件）和通过
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("模板2")),
                     {resItem("", "", "width", "宽二", ExposeType::DInt, 0), resItem("", "", "ok", "通过", ExposeType::Bool, 0)});   // 20261015 ZJH 宽二撞 DINT 第 0 位
    QStringList lstDropped;  // 20261015 ZJH 收被去掉的项及原因
    const QVector<ExposeItem> vec = resultLayoutOf(sol, resultsRegistry(), &lstDropped);  // 20261015 ZJH 算出结果区清单
    // 20261015 ZJH 只剩宽一和通过两项（参数不进、撞位的宽二被去掉并说出原因）
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strName == QStringLiteral("宽一"));
    CHECK(vec[0].strStation == QStringLiteral("甲"));
    CHECK(vec[1].strName == QStringLiteral("通过"));
    REQUIRE(lstDropped.size() == 1);
    CHECK(lstDropped[0].startsWith(QStringLiteral("宽二")));
}

// 20261015 ZJH Q13d 评审 A-I1：两个工位线程同时出记录——收件箱里的结果号必须按序（原来分号在锁内、进箱在锁外，交叉时 6 号先进箱、5 号后进）
TEST_CASE("Q13d review result hub: concurrent stations deliver results in result-id order") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 装上三项结果区清单
    struct SafeInbox : LineResultInbox {   // 20261015 ZJH 线程安全的收件箱：只记进箱顺序里的号
        QMutex mutex;  // 20261015 ZJH 保护 vecIds（两个工位线程会同时投）
        QVector<quint32> vecIds;  // 20261015 ZJH 按进箱顺序记下的结果号
        void deliver(const LineResultRecord& rec) override {  // 20261015 ZJH 汇集器投结果时调（可能在任一工位线程上）
            QMutexLocker l(&mutex);  // 20261015 ZJH 加锁后再追加
            vecIds.push_back(rec.nResultId);  // 20261015 ZJH 只记结果号
        }
    };
    auto pInbox = std::make_shared<SafeInbox>();  // 20261015 ZJH 线程安全收件箱
    hub.addInbox(pInbox);  // 20261015 ZJH 登记它
    hub.beginContinuous(1, 1, {QStringLiteral("甲"), QStringLiteral("乙")});  // 20261015 ZJH 连续作业：每条记录出一条结果，便于压并发
    constexpr int kEach = 2000;   // 20261015 ZJH 每个线程投几条
    const auto feed = [&hub](const char* szStation) {   // 20261015 ZJH 一个工位线程
        // 20261015 ZJH 连续投 kEach 条 OK 记录
        for (int i = 0; i < kEach; ++i) hub.onRecord(record(szStation, true, {}));
    };
    std::thread t1(feed, "甲");  // 20261015 ZJH 甲工位线程
    std::thread t2(feed, "乙");  // 20261015 ZJH 乙工位线程，与甲同时投
    t1.join();  // 20261015 ZJH 等甲投完
    t2.join();  // 20261015 ZJH 等乙投完
    REQUIRE(pInbox->vecIds.size() == 2 * kEach);  // 20261015 ZJH 一条不少
    bool bOrdered = true;   // 20261015 ZJH 进箱顺序就是号的顺序
    // 20261015 ZJH 从第二个起逐个看：每个号必须比前一个正好大 1
    for (int i = 1; i < pInbox->vecIds.size(); ++i) {
        // 20261015 ZJH 一旦出现跳号或倒序就记为乱序
        if (pInbox->vecIds[i] != pInbox->vecIds[i - 1] + 1) bOrdered = false;
    }
    CHECK(bOrdered);
}

// 20261015 ZJH Q13d 评审 B-M9：状态取最差（已中止的一条 + 缺席按失败算 → 失败，不是已中止）；判定取与（NG 在第一个工位也要 NG）
TEST_CASE("Q13d review result hub: the worst state wins and the judgement is an AND whichever station is NG") {
    LineResultHub hub;  // 20261015 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261015 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261015 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261015 ZJH 登记收件人
    // 20261015 ZJH 甲交来跑到一半被中止的一条，乙没来、按超时（失败）补
    hub.beginSingle(1, 1, {QStringLiteral("甲"), QStringLiteral("乙")});
    RunRecord rAborted = record("甲", true, {});  // 20261015 ZJH 甲的记录，下一行标成中止
    rAborted.report.bAborted = true;  // 20261015 ZJH 这一轮跑到一半被中止
    hub.onRecord(rAborted);  // 20261015 ZJH 交入（乙未到，还不出结果）
    REQUIRE(hub.abortSingle(LineResultState::Failed));  // 20261015 ZJH 乙缺席按失败补出一条
    REQUIRE(pInbox->vec.size() == 1);  // 20261015 ZJH 出了一条
    CHECK(pInbox->vec[0].eState == LineResultState::Failed);   // 20261015 ZJH 失败 > 已中止
    // 20261015 ZJH 甲交来已完成，乙没来、按中止补 → 已中止
    hub.beginSingle(2, 1, {QStringLiteral("甲"), QStringLiteral("乙")});
    hub.onRecord(record("甲", true, {}));  // 20261015 ZJH 甲正常完成
    REQUIRE(hub.abortSingle(LineResultState::Aborted));  // 20261015 ZJH 乙缺席按中止补
    CHECK(pInbox->vec[1].eState == LineResultState::Aborted);   // 20261015 ZJH 已中止 > 已完成
    // 20261015 ZJH 都做完：NG 在第一个工位（甲）
    hub.beginSingle(3, 1, {QStringLiteral("甲"), QStringLiteral("乙")});
    hub.onRecord(record("甲", false, {}));  // 20261015 ZJH 甲 NG
    hub.onRecord(record("乙", true, {}));  // 20261015 ZJH 乙 OK，齐了出一条
    // 20261015 ZJH 已完成，但判定取与仍是 NG
    REQUIRE(pInbox->vec.size() == 3);
    CHECK(pInbox->vec[2].eState == LineResultState::Completed);
    CHECK(pInbox->vec[2].nJudge == linejudge::kNg);
    quint32 nId = 0;   // 20261015 ZJH 最近一单的号与状态（Q13d 评审 A-M1 运行时收尾用）
    CHECK(hub.lastSingle(&nId) == LineResultState::Completed);
    CHECK(nId == pInbox->vec[2].nResultId);
}
// 20261015 ZJH Q13d 变异 H05 / H09 / H10：单次里同一工位的第二条不收（连续来源的第二帧）；连续运行的超时记录不给判定；值按「节点 + 引用」认
TEST_CASE("Q13d review result hub: the first record per station wins, a timeout record has no judgement, and values are matched by node and reference") {
    LineResultHub hub;
    auto pInbox = std::make_shared<Inbox>();
    hub.addInbox(pInbox);
    // 20261015 ZJH 甲有两个节点都开放了 width（DINT#0 / DINT#1）
    hub.setLayout({resItem("甲", "测", "width", "宽度", ExposeType::DInt, 0), resItem("甲", "测2", "width", "宽度2", ExposeType::DInt, 1)});
    hub.beginSingle(1, 1, {QStringLiteral("甲"), QStringLiteral("乙")});
    hub.onRecord(record("甲", true, {val("测", "width", 1), val("测2", "width", 2)}));
    hub.onRecord(record("甲", true, {val("测", "width", 9), val("测2", "width", 9)}));   // 20261015 ZJH 甲的第二帧：不收
    hub.onRecord(record("乙", true, {}));
    REQUIRE(pInbox->vec.size() == 1);
    REQUIRE(pInbox->vec[0].vecValues.size() == 2);
    CHECK(pInbox->vec[0].vecValues[0].value.toInt() == 1);   // 20261015 ZJH H05：第一条胜出
    CHECK(pInbox->vec[0].vecValues[1].value.toInt() == 2);   // 20261015 ZJH H10：测2 的 width 不被测的盖掉
    // 20261015 ZJH 连续运行：一条没帧的超时记录 → 失败、判定「不知道」
    hub.beginContinuous(2, 1, {QStringLiteral("甲")});
    RunRecord rTimeout = record("甲", false, {});
    rTimeout.bHasFrame = false;
    hub.onRecord(rTimeout);
    REQUIRE(pInbox->vec.size() == 2);
    CHECK(pInbox->vec[1].eState == LineResultState::Failed);
    CHECK(pInbox->vec[1].nJudge == linejudge::kUnknown);   // 20261015 ZJH H09：不是 NG
}

// =====================================================================================
// 20261020 ZJH Q15a-T1 作业标签（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R7，照 MERLIC MEAS_ID / PART_ID；作业开始墙钟是作业级的）
// =====================================================================================
TEST_CASE("Q15a-T1 result hub: the job tag and the job start wall clock travel with every result of a single job, including an aborted one") {
    LineResultHub hub;  // 20261020 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261020 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261020 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261020 ZJH 登记收件人
    const qint64 nBefore = QDateTime::currentMSecsSinceEpoch();   // 20261020 ZJH 开单之前的墙钟
    // 20261020 ZJH 第 1 单带测量号 / 零件号：两工位齐了并一条
    hub.beginSingle(1, 3, {QStringLiteral("甲"), QStringLiteral("乙")}, LineJobTag{QStringLiteral("M-1"), QStringLiteral("P-9")});
    const qint64 nAfter = QDateTime::currentMSecsSinceEpoch();    // 20261020 ZJH 开单之后的墙钟
    CHECK(hub.runningJobTag().strMeasId == QStringLiteral("M-1"));   // 20261020 ZJH 作业进行中：标签可查（通讯插件的 JobStarted 用）
    CHECK(hub.runningJobTag().strPartId == QStringLiteral("P-9"));
    hub.onRecord(record("甲", true, {val("测", "width", 5)}));  // 20261020 ZJH 甲交
    hub.onRecord(record("乙", true, {val("判", "ok", true)}));  // 20261020 ZJH 乙交：齐了
    REQUIRE(pInbox->vec.size() == 1);
    CHECK(hub.runningJobTag().strMeasId.isEmpty());   // 20261020 ZJH 出过结果、作业结束：没有标签
    const LineResultRecord& r = pInbox->vec[0];  // 20261020 ZJH 并出来的那条
    CHECK(r.strMeasId == QStringLiteral("M-1"));
    CHECK(r.strPartId == QStringLiteral("P-9"));
    // 20261020 ZJH 作业开始的墙钟取在开单那一刻（不是出结果那一刻）
    CHECK(r.nJobStartMs >= nBefore);
    CHECK(r.nJobStartMs <= nAfter);
    CHECK(r.nJobStartMs <= r.nWallMs);
    // 20261020 ZJH 第 2 单换了标签、没齐就中止：补的那条也带这一单的标签
    hub.beginSingle(2, 3, {QStringLiteral("甲"), QStringLiteral("乙")}, LineJobTag{QStringLiteral("M-2"), QString()});
    hub.onRecord(record("甲", true, {}));  // 20261020 ZJH 只到甲
    REQUIRE(hub.abortSingle(LineResultState::Aborted));
    REQUIRE(pInbox->vec.size() == 2);
    CHECK(pInbox->vec[1].strMeasId == QStringLiteral("M-2"));
    CHECK(pInbox->vec[1].strPartId.isEmpty());
    CHECK(pInbox->vec[1].nJobStartMs >= r.nJobStartMs);
    // 20261020 ZJH 第 3 单不带标签：上一单的号不残留
    hub.beginSingle(3, 3, {QStringLiteral("甲")});
    hub.onRecord(record("甲", true, {}));
    REQUIRE(pInbox->vec.size() == 3);
    CHECK(pInbox->vec[2].strMeasId.isEmpty());
    CHECK(pInbox->vec[2].strPartId.isEmpty());
    CHECK(pInbox->vec[2].nJobStartMs > 0);   // 20261020 ZJH 不带标签也有作业开始的墙钟
}

TEST_CASE("Q15a-T1 result hub: every result of a continuous job carries the job tag and one start wall clock; the next job starts clean") {
    LineResultHub hub;  // 20261020 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261020 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261020 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261020 ZJH 登记收件人
    // 20261020 ZJH 带标签的连续作业：每条记录一条结果、都带同一个标签与同一个开始墙钟
    hub.beginContinuous(9, 5, {QStringLiteral("甲"), QStringLiteral("乙")}, LineJobTag{QStringLiteral("LOT-7"), QStringLiteral("SN-1")});
    hub.onRecord(record("甲", true, {}));
    hub.onRecord(record("乙", false, {}));
    REQUIRE(pInbox->vec.size() == 2);
    CHECK(pInbox->vec[0].strMeasId == QStringLiteral("LOT-7"));
    CHECK(pInbox->vec[1].strMeasId == QStringLiteral("LOT-7"));
    CHECK(pInbox->vec[0].strPartId == QStringLiteral("SN-1"));
    CHECK(pInbox->vec[1].strPartId == QStringLiteral("SN-1"));
    CHECK(pInbox->vec[0].nJobStartMs > 0);
    CHECK(pInbox->vec[0].nJobStartMs == pInbox->vec[1].nJobStartMs);   // 20261020 ZJH 同一个作业：开始墙钟一样
    hub.endJob();  // 20261020 ZJH 结束
    // 20261020 ZJH 下一个连续作业不带标签：干净
    hub.beginContinuous(10, 5, {QStringLiteral("甲")});
    hub.onRecord(record("甲", true, {}));
    REQUIRE(pInbox->vec.size() == 3);
    CHECK(pInbox->vec[2].strMeasId.isEmpty());
    CHECK(pInbox->vec[2].strPartId.isEmpty());
    CHECK(pInbox->vec[2].nJobStartMs >= pInbox->vec[0].nJobStartMs);
}

namespace {  // 20261020 ZJH Q15f-P1 用例私有的辅助函数

// 20261020 ZJH 一条带时刻的记录：帧到达 nFrameUs、跑完 nDoneUs（同一单调钟，微秒）、流程总耗时 nTotalUs；nWallMs = 工位线程跑完时盖的墙钟（0 = 没盖）
RunRecord timedRecord(const char* szStation, qint64 nFrameUs, qint64 nDoneUs, qint64 nTotalUs, qint64 nWallMs = 0) {
    RunRecord rec = record(szStation, true, {});  // 20261020 ZJH 有帧、OK、没有开放值
    rec.nFrameTsUs = nFrameUs;  // 20261020 ZJH 帧到达的时刻
    rec.nDoneTsUs = nDoneUs;  // 20261020 ZJH 跑完的时刻
    rec.report.nTotalUs = nTotalUs;  // 20261020 ZJH 流程总耗时
    rec.nWallMs = nWallMs;  // 20261020 ZJH 跑完时的墙钟
    return rec;  // 20261020 ZJH 交回
}

// 20261020 ZJH 一个有效的计时（合并用例用；处理耗时按微秒）
LineTiming timing(qint64 nStartMs, qint64 nEndMs, qint64 nProcUs) {
    LineTiming t;  // 20261020 ZJH 要拼的计时
    t.bValid = true;  // 20261020 ZJH 有效
    t.nStartMs = nStartMs;  // 20261020 ZJH 开始
    t.nEndMs = nEndMs;  // 20261020 ZJH 结束
    t.nProcUs = nProcUs;  // 20261020 ZJH 处理耗时
    t.nAcqUs = (nEndMs - nStartMs) * 1000 - nProcUs;  // 20261020 ZJH 采集耗时（合并多个时不看它）
    return t;  // 20261020 ZJH 交回
}

}  // namespace

TEST_CASE("Q15f-P1 result timing: one record gives start, end, acquisition and processing; untrusted clocks fall back to the processing time; no frame means no timing") {
    // 20261020 ZJH 帧到 → 跑完 105.368 ms，流程 105 ms：采集（排队）368 µs，开始 = 结束 − 105 ms（毫秒四舍五入）；没盖墙钟：锚在交来那一刻
    LineTiming t = timingOfRecord(timedRecord("甲", 1000000, 1105368, 105000), 50000);
    CHECK(t.bValid);
    CHECK(t.nEndMs == 50000);
    CHECK(t.nStartMs == 50000 - 105);
    CHECK(t.nProcUs == 105000);
    CHECK(t.nAcqUs == 368);
    // 20261020 ZJH 跨度的毫秒四舍五入：1.5 ms 进位、1.499 ms 舍去
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1001500, 0), 50000).nStartMs == 50000 - 2);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1001499, 0), 50000).nStartMs == 50000 - 1);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1001500, 0), 50000).nAcqUs == 1500);   // 20261020 ZJH 流程耗时 0：全算采集
    // 20261020 ZJH 时刻不可信：倒退、比流程耗时还短、超过 1 小时、帧时刻没有、帧时刻是负数 → 开始 = 结束 − 处理、采集 0
    const RunRecord arrBad[] = {timedRecord("甲", 2000000, 1000000, 30000), timedRecord("甲", 1000000, 1010000, 30000),
                                timedRecord("甲", 1000000, 1000000 + 3600000001LL, 30000), timedRecord("甲", 0, 5000000, 30000),
                                timedRecord("甲", -9000000000000000000LL, 5000000, 30000)};
    for (const RunRecord& r : arrBad) {   // 20261020 ZJH 逐个看兜底
        const LineTiming tb = timingOfRecord(r, 80000);  // 20261020 ZJH 这一条的计时
        CHECK(tb.bValid);
        CHECK(tb.nStartMs == 80000 - 30);
        CHECK(tb.nAcqUs == 0);
        CHECK(tb.nProcUs == 30000);
    }
    // 20261020 ZJH 恰好 1 小时还算可信（边界）
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1000000 + 3600000000LL, 0), 4000000).nStartMs == 4000000 - 3600000);
    // 20261020 ZJH 流程耗时是负的（不该有）按 0；超过 1 小时（坏数据）不带计时；开始算出来不是正数（墙钟坏了）不带计时
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1002000, -5), 9000).nProcUs == 0);
    CHECK_FALSE(timingOfRecord(timedRecord("甲", 1000000, 1002000, 3600000001LL), 9000000).bValid);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1002000, 3600000000LL), 9000000).bValid);
    CHECK_FALSE(timingOfRecord(timedRecord("甲", 1000000, 1005000, 0), 5).bValid);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1005000, 0), 6).bValid);   // 20261020 ZJH 开始 = 1：还是正数
    // 20261020 ZJH 评审 A-M4：盖了墙钟就锚在它上面——开始 = 跑完那一刻 − 跨度，交来之前的发布链（这里 7 ms）算采集
    t = timingOfRecord(timedRecord("甲", 1000000, 1012000, 9000, 70000), 70007);
    CHECK(t.nEndMs == 70007);
    CHECK(t.nStartMs == 70000 - 12);
    CHECK(t.nProcUs == 9000);
    CHECK(t.nAcqUs == 3000 + 7000);
    // 20261020 ZJH 墙钟比交来时还晚（跳变）、早了一小时以上：不用它，锚在交来那一刻
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1012000, 9000, 70008), 70007).nStartMs == 70007 - 12);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1012000, 9000, 1000), 1000 + 3600001).nStartMs == 1000 + 3600001 - 12);
    CHECK(timingOfRecord(timedRecord("甲", 1000000, 1012000, 9000, 1000), 1000 + 3600000).nStartMs == 1000 - 12);   // 20261020 ZJH 恰好一小时还用
    // 20261020 ZJH 没有帧（等帧超时的记录）：没有计时
    RunRecord rNoFrame = timedRecord("甲", 1000000, 1002000, 1000);  // 20261020 ZJH 先造一条有时刻的
    rNoFrame.bHasFrame = false;  // 20261020 ZJH 再改成没有帧
    CHECK_FALSE(timingOfRecord(rNoFrame, 9000).bValid);
}

TEST_CASE("Q15f-P1 result timing: merging stations takes the earliest start, the latest end, sums processing and clamps acquisition at zero") {
    // 20261020 ZJH 跨度 200 ms、处理 50 + 40：采集 110 ms
    LineTiming m = mergeTimings({timing(100, 300, 50000), timing(120, 250, 40000)});
    CHECK(m.bValid);
    CHECK(m.nStartMs == 100);
    CHECK(m.nEndMs == 300);
    CHECK(m.nProcUs == 90000);
    CHECK(m.nAcqUs == 110000);
    // 20261020 ZJH 评审 A-M12：最晚的结束在后一个、最早的开始也在后一个
    m = mergeTimings({timing(120, 250, 40000), timing(100, 300, 50000)});
    CHECK(m.nStartMs == 100);
    CHECK(m.nEndMs == 300);
    // 20261020 ZJH 并行跑：处理求和 170 > 跨度 160 → 采集记 0
    m = mergeTimings({timing(150, 260, 90000), timing(100, 200, 80000)});
    CHECK(m.nStartMs == 100);
    CHECK(m.nEndMs == 260);
    CHECK(m.nProcUs == 170000);
    CHECK(m.nAcqUs == 0);
    // 20261020 ZJH 无效的不算；只有一个有效的原样交回（不丢亚毫秒的采集耗时）
    LineTiming one = timing(10, 20, 9500);  // 20261020 ZJH 唯一有效的那个
    one.nAcqUs = 368;  // 20261020 ZJH 亚毫秒的采集耗时
    m = mergeTimings({LineTiming(), one, LineTiming()});
    CHECK(m.bValid);
    CHECK(m.nStartMs == 10);
    CHECK(m.nEndMs == 20);
    CHECK(m.nProcUs == 9500);
    CHECK(m.nAcqUs == 368);
    // 20261020 ZJH 全无效 / 空：没有
    CHECK_FALSE(mergeTimings({LineTiming(), LineTiming()}).bValid);
    CHECK_FALSE(mergeTimings({}).bValid);
}

TEST_CASE("Q15f-P1 result timing: a single job starts at the job start and ends at the result, the extensions counting as acquisition") {
    LineTiming t = timing(1000, 1100, 60000);   // 20261020 ZJH 工位：1000 → 1100 ms，处理 60 ms，采集 40 ms
    // 20261020 ZJH 作业 900 开始、1100 出结果（齐了）：开始提前 100 ms，采集 + 100 ms；结束不变
    LineTiming s = singleJobTiming(t, 900, 1100);
    CHECK(s.nStartMs == 900);
    CHECK(s.nEndMs == 1100);
    CHECK(s.nProcUs == 60000);
    CHECK(s.nAcqUs == 140000);
    // 20261020 ZJH 超时补的那条：1500 才出结果——结束拉到 1500，等缺席工位的 400 ms 也算采集
    s = singleJobTiming(t, 900, 1500);
    CHECK(s.nEndMs == 1500);
    CHECK(s.nAcqUs == 540000);
    CHECK((s.nEndMs - s.nStartMs) * 1000 == s.nAcqUs + s.nProcUs);   // 20261020 ZJH 跨度 = 采集 + 处理
    // 20261020 ZJH 帧比作业还早到（排着的旧帧）、没有作业开始：开始不提前；出结果早于结束（不该有）：结束不缩
    CHECK(singleJobTiming(t, 1050, 1100).nStartMs == 1000);
    CHECK(singleJobTiming(t, 0, 1100).nStartMs == 1000);
    CHECK(singleJobTiming(t, 900, 1050).nEndMs == 1100);
    CHECK(singleJobTiming(t, 1000, 1100).nAcqUs == 40000);   // 20261020 ZJH 同一刻：不变
    // 20261020 ZJH 没有计时：原样
    CHECK_FALSE(singleJobTiming(LineTiming(), 900, 1100).bValid);
}

TEST_CASE("Q15f-P1 result hub: results carry timing ending at their timestamp; a single job starts at the job start; an aborted one keeps the arrived station; a timeout record has none") {
    LineResultHub hub;  // 20261020 ZJH 被测的结果汇集器
    hub.setLayout(threeItems());  // 20261020 ZJH 装上三项结果区清单
    auto pInbox = std::make_shared<Inbox>();  // 20261020 ZJH 收件箱
    hub.addInbox(pInbox);  // 20261020 ZJH 登记收件人
    // 20261020 ZJH 连续：一条记录一条结果，计时的结束就是出结果的墙钟；工位线程盖的墙钟在 50 ms 前（锚在它上面）
    hub.beginContinuous(1, 3, {QStringLiteral("甲")});
    const qint64 nWall = QDateTime::currentMSecsSinceEpoch() - 50;   // 20261020 ZJH 跑完那一刻（比交来早一点，同一小时里）
    hub.onRecord(timedRecord("甲", 1000000, 1012000, 9000, nWall));  // 20261020 ZJH 帧到 → 跑完 12 ms，流程 9 ms
    REQUIRE(pInbox->vec.size() == 1);
    const LineResultRecord rc = pInbox->vec[0];  // 20261020 ZJH 这条（拷一份：后面再进箱会挪内存）
    CHECK(rc.timing.bValid);
    CHECK(rc.timing.nEndMs == rc.nWallMs);
    CHECK(rc.timing.nStartMs == nWall - 12);
    CHECK(rc.timing.nProcUs == 9000);
    CHECK(rc.timing.nAcqUs == 3000 + (rc.nWallMs - nWall) * 1000);
    // 20261020 ZJH 超时记录（没有帧）：结果照出、没有计时
    RunRecord rTimeout = timedRecord("甲", 1000000, 1012000, 9000);  // 20261020 ZJH 先造一条有时刻的
    rTimeout.bHasFrame = false;  // 20261020 ZJH 再改成等帧超时
    hub.onRecord(rTimeout);
    REQUIRE(pInbox->vec.size() == 2);
    CHECK_FALSE(pInbox->vec[1].timing.bValid);
    hub.endJob();  // 20261020 ZJH 结束连续作业
    // 20261020 ZJH 单次两个工位：处理耗时求和；工位跑完时刻都在作业开始之后，开始 = 作业开始，结束 = 出结果
    const qint64 nT0 = QDateTime::currentMSecsSinceEpoch();   // 20261020 ZJH 开单之前
    hub.beginSingle(2, 3, {QStringLiteral("甲"), QStringLiteral("乙")});
    QThread::msleep(150);   // 20261020 ZJH 让「跑完那一刻」能落在作业开始 100 ms 之后、又不晚于交来那一刻
    hub.onRecord(timedRecord("甲", 1000000, 1001000, 400, nT0 + 100));   // 20261020 ZJH 跨度 1 ms：工位开始 = nT0 + 99 > 作业开始
    hub.onRecord(timedRecord("乙", 1000000, 1001000, 500, nT0 + 100));
    REQUIRE(pInbox->vec.size() == 3);
    const LineResultRecord rs = pInbox->vec[2];  // 20261020 ZJH 并出来的那条（拷一份）
    CHECK(rs.timing.bValid);
    CHECK(rs.timing.nProcUs == 900);
    CHECK(rs.timing.nEndMs == rs.nWallMs);
    CHECK(rs.timing.nStartMs == rs.nJobStartMs);
    CHECK((rs.timing.nEndMs - rs.timing.nStartMs) * 1000 == rs.timing.nAcqUs + rs.timing.nProcUs);   // 20261020 ZJH 跨度 = 采集 + 处理
    // 20261020 ZJH 单次没齐就中止：按已到的那个工位，结束拉到中止那一刻（= Timestamp）
    hub.beginSingle(3, 3, {QStringLiteral("甲"), QStringLiteral("乙")});
    hub.onRecord(timedRecord("甲", 1000000, 1002500, 2000));
    REQUIRE(hub.abortSingle(LineResultState::Aborted));
    REQUIRE(pInbox->vec.size() == 4);
    const LineResultRecord ra = pInbox->vec[3];  // 20261020 ZJH 补的那条（拷一份）
    CHECK(ra.timing.bValid);
    CHECK(ra.timing.nProcUs == 2000);
    CHECK(ra.timing.nEndMs == ra.nWallMs);
    CHECK(ra.timing.nStartMs <= ra.nJobStartMs);   // 20261020 ZJH 作业开始与工位开始取早的那个
    CHECK(ra.timing.nAcqUs >= 500);
    // 20261020 ZJH 单次一个工位都没到就超时补：没有计时
    hub.beginSingle(4, 3, {QStringLiteral("甲")});
    REQUIRE(hub.abortSingle(LineResultState::Failed));
    REQUIRE(pInbox->vec.size() == 5);
    CHECK_FALSE(pInbox->vec[4].timing.bValid);
}

TEST_CASE("Q15g-P1 result hub: several layout listeners coexist with the single one, each sees the new layout, and a removed one is not called") {
    LineResultHub hub;  // 20261020 ZJH 被测的结果汇集器
    int nSingle = 0, nA = 0, nB = 0;   // 20261020 ZJH 各监听被调了几次
    qsizetype nSeenByA = -1;           // 20261020 ZJH 监听 A 回头读到的清单长度
    hub.setLayoutListener([&] { ++nSingle; });   // 20261020 ZJH 原来那一个（产线控制服务）
    const int nTokA = hub.addLayoutListener([&] { ++nA; nSeenByA = hub.layout().size(); });   // 20261020 ZJH 回头读不死锁（锁外调）
    const int nTokB = hub.addLayoutListener([&] { ++nB; });
    CHECK(nTokA != nTokB);
    hub.setLayout(threeItems());
    CHECK(nSingle == 1);
    CHECK(nA == 1);
    CHECK(nB == 1);
    CHECK(nSeenByA == 3);   // 20261020 ZJH 先换清单再调监听
    hub.removeLayoutListener(nTokA);   // 20261020 ZJH 摘 A
    hub.removeLayoutListener(9999);    // 20261020 ZJH 不在的：不算错
    hub.setLayout({});
    CHECK(nSingle == 2);
    CHECK(nA == 1);   // 20261020 ZJH 摘了不再调
    CHECK(nB == 2);
}
