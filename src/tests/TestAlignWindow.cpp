// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位窗口逻辑层 AlignPageModel 的用例（替身钩子驱动）。
//
// 测试进程只有 QCoreApplication，不能建 QWidget——窗口的判断、写回、审计、重装全在 AlignPageModel，这里直接驱动它：
//   · 内存版方案（Solution::makeDefault + 手写 align / comm 段）、临时目录里的 AlignDataStore（真落盘）；
//   · 替身钩子记下调了几次重装、起停、导入，按用例要求成功或失败；审计写法换成收集器（不往真 audit.log 写）。
// 压舱的几条：
//   ① 结构项改动停手 1.5 s 才写回方案并只重装一次（连着改两项也只一次）；没到点方案一个字不动；
//   ② 结构非法值整批退回、标红、方案不动、不重装、不记审计；改了又改回去什么都不写；
//   ③ 品种项即时写运行数据并落盘（另开一个实例从盘上读回同值）；补偿上限、次数 1..50、品种名规矩在写之前拦；
//   ④ 切当前品种只在对位停着时；导入钩子失败方案与数据都不动，报告照样带回；
//   ⑤ 一切改动要「对位设置」权限，停手期间注销则到点退回。
#include <doctest/doctest.h>
#include "AlignConfig.h"      // quartz::align::AlignConfig：造 align 段
#include "AlignDataStore.h"   // quartz::align::AlignDataStore：品种表的真实读写方
#include "AlignFieldSpec.h"   // alignOffsetPath 等路径
#include "AlignPageModel.h"   // 被测
#include "UndoSession.h"      // 20261025 ZJH P2-b5b：方案会话的撤销栈
#include "PermGuard.h"        // 登录工程师 / 注销
#include "Solution.h"         // 内存版方案

#include <QDir>               // 造坏数据目录
#include <QElapsedTimer>      // 停手时长
#include <QFile>              // 写坏的 products.json
#include <QJsonArray>         // 读写 align 段
#include <QSignalSpy>         // 数信号
#include <QTemporaryDir>      // 一次性数据目录
#include <QTest>              // QTest::qWait：推进事件循环让停手计时器到点
#include <functional>         // 替身钩子
#include <memory>             // unique_ptr
#include <string>             // INFO 打印 QString（doctest 把 const char* 打成地址）
#include <utility>            // 20261007 ZJH P2-5b std::pair（投出去的示教步）
#include <vector>             // 20261007 ZJH P2-5b 收集

using namespace quartz::ui;
namespace qa = quartz::align;
namespace qv = quartz::vision;

namespace {

// 20261005 ZJH 用例期间登录成工程师（有「对位设置」），结束注销回操作员
struct EngineerSession {
    EngineerSession() { PermGuard::instance().login(QStringLiteral("test-eng"), Role::Engineer); }   // 20261005 ZJH 登录
    ~EngineerSession() { PermGuard::instance().logout(); }                                          // 20261005 ZJH 注销
};

// 20261005 ZJH 推进事件循环直到条件成立或超时；返回条件最后是否成立
bool waitFor(const std::function<bool()>& fn, int nTimeoutMs) {
    QElapsedTimer t;           // 20261005 ZJH 计时
    t.start();                 // 20261005 ZJH 开始
    while (!fn() && t.elapsed() < nTimeoutMs) {   // 20261005 ZJH 没成立且没超时
        QTest::qWait(20);      // 20261005 ZJH 处理事件（计时器在这里到点）
    }
    return fn();               // 20261005 ZJH 返回最终结果
}

// 20261005 ZJH 方案 align 段里某工位的某路径（工位按下标）
QJsonValue alignAt(const qv::Solution& sol, int nWs, const QString& strPath) {
    const QJsonObject oWs = sol.align.value(QStringLiteral("workstations")).toArray().at(nWs).toObject();   // 20261005 ZJH 工位对象
    return alignJsonGet(oWs, strPath);   // 20261005 ZJH 按路径取
}

// 20261005 ZJH 一套替身：方案、运行数据、钩子、模型
struct Rig {
    QTemporaryDir tmp;                                 // 20261005 ZJH recipes 根（运行数据目录在 align/WS0）
    qv::Solution sol;                                  // 20261005 ZJH 内存版方案
    std::unique_ptr<qa::AlignDataStore> pStore;        // 20261005 ZJH WS0 的运行数据
    bool bStoreAvailable = true;                       // 20261005 ZJH 钩子给不给运行数据
    int nRebuild = 0;                                  // 20261005 ZJH 重装钩子被调次数
    bool bLastRunAfter = false;                        // 20261005 ZJH 最近一次重装的 bRunAfter
    bool bRebuildOk = true;                            // 20261005 ZJH 重装钩子成败
    bool bRunning = false;                             // 20261005 ZJH 对位引擎在不在跑
    int nStartStop = 0;                                // 20261005 ZJH 起停钩子被调次数
    int nImport = 0;                                   // 20261005 ZJH 导入钩子被调次数
    QStringList lstReload;                             // 20261007 ZJH P2-3 评审 M1：对位工具重载钩子收到的工位名（按调用顺序）
    QVector<AlignStationStatus> vecStatus;             // 20261005 ZJH 状态钩子给的数据
    std::function<bool(const QString&, const AlignImportChoice&, AlignImportOutcome*)> fnImport;   // 20261007 ZJH P2-5b 选项改成结构   // 20261005 ZJH 导入替身（用例自定）
    QStringList lstAudit;                              // 20261005 ZJH 收集的审计「what|from|to」
    QVector<QPair<QString, AlignTone>> vecStructStatus;   // 20261005 ZJH 结构页状态行历史
    QVector<QPair<QString, AlignTone>> vecProductStatus;  // 20261005 ZJH 品种页状态行历史
    std::function<void()> fnOnRebuild;                 // 20261025 ZJH P2-b5b：重装时顺带做的事（模拟重装按新的品种数补品种）
    std::unique_ptr<AlignPageModel> pModel;            // 20261005 ZJH 被测（最后声明、最先析构）

    Rig() {
        REQUIRE(tmp.isValid());                              // 20261005 ZJH 临时目录可用
        sol = qv::Solution::makeDefault();                   // 20261005 ZJH 工位「工位1」+ 节点「模板」
        QJsonObject oCh;                                     // 20261005 ZJH 一条 PLC 通道（只认名字）
        oCh.insert(QStringLiteral("name"), QStringLiteral("bv_plc1"));   // 20261005 ZJH 通道名
        QJsonObject oComm;                                   // 20261005 ZJH comm 段
        oComm.insert(QStringLiteral("channels"), QJsonArray{oCh});   // 20261005 ZJH 通道表
        sol.comm = oComm;   // 20261005 ZJH 写进方案
        qa::AlignWorkstationConfig ws;                       // 20261005 ZJH 一个 BV 工位
        ws.strName = QStringLiteral("WS0");   // 20261005 ZJH 工位标识
        ws.strDisplayName = QStringLiteral("预对位");   // 20261005 ZJH 显示名
        ws.nPositionNum = 2;                                 // 20261005 ZJH 2 个位置不分离（1v1）
        ws.comm.strChannel = QStringLiteral("bv_plc1");   // 20261005 ZJH 引用通道
        ws.comm.nRegAddress = 100;                           // 20261005 ZJH 基址 B
        ws.comm.areas.nTempAddr = 200;                       // 20261005 ZJH 临时区 T
        qa::AlignPositionConfig p0;                          // 20261005 ZJH 位置 0
        p0.nIndex = 0;   // 20261005 ZJH 位置号
        p0.strStation = QStringLiteral("工位1");   // 20261005 ZJH Quartz 工位
        p0.target.strNode = QStringLiteral("模板");   // 20261005 ZJH 目标 Mark 节点
        qa::AlignPositionConfig p1;                          // 20261005 ZJH 位置 1
        p1.nIndex = 1;   // 20261005 ZJH 位置号
        p1.strStation = QStringLiteral("工位1");   // 20261005 ZJH Quartz 工位
        p1.object.strNode = QStringLiteral("模板");   // 20261005 ZJH 对象 Mark 节点
        ws.vecPositions = {p0, p1};   // 20261005 ZJH 两个位置都映射
        qa::AlignConfig cfg;                                 // 20261005 ZJH align 段
        cfg.vecWorkstations.push_back(ws);   // 20261005 ZJH 一个工位
        sol.align = cfg.toJson();                            // 20261005 ZJH 写进方案
        sol.clearDirty();                                    // 20261005 ZJH 起点不脏
        QString strErr;                                      // 20261005 ZJH 原因
        pStore = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), ws.storeShape());   // 20261005 ZJH 临时目录里的真实读写方
        REQUIRE(pStore->load(&strErr));                      // 20261005 ZJH 空目录 = 空表
        REQUIRE(pStore->ensureProductCount(3, &strErr));     // 20261005 ZJH 3 个品种（落盘）
        AlignHooks h;                                        // 20261005 ZJH 替身钩子
        h.fnSolution = [this] { return &sol; };   // 20261005 ZJH 内存版方案
        h.fnStore = [this](const QString& strWs) -> qa::AlignDataStore* {   // 20261005 ZJH 工位名 → 运行数据
            return (bStoreAvailable && strWs == QStringLiteral("WS0")) ? pStore.get() : nullptr;   // 20261005 ZJH 只有 WS0 有数据
        };
        h.fnRebuild = [this](bool bRunAfter, QString* pErr) {   // 20261005 ZJH 重装替身
            ++nRebuild;                                      // 20261005 ZJH 计数
            if (fnOnRebuild) fnOnRebuild();                  // 20261025 ZJH P2-b5b：用例要的顺带
            bLastRunAfter = bRunAfter;                       // 20261005 ZJH 记下
            if (!bRebuildOk && pErr) *pErr = QStringLiteral("替身：装配被拒");   // 20261005 ZJH 失败原因
            return bRebuildOk;   // 20261005 ZJH 按用例要求成败
        };
        h.fnImport = [this](const QString& strDir, const AlignImportChoice& bAllow, AlignImportOutcome* pOut) {   // 20261005 ZJH 导入替身
            ++nImport;                                       // 20261005 ZJH 计数
            return fnImport ? fnImport(strDir, bAllow, pOut) : false;   // 20261005 ZJH 用例自定，没定就失败
        };
        h.fnStatus = [this] { return vecStatus; };   // 20261005 ZJH 状态替身
        h.fnStartStop = [this](bool bStart, QString*) {   // 20261005 ZJH 起停替身
            ++nStartStop;                                    // 20261005 ZJH 计数
            bRunning = bStart;                               // 20261005 ZJH 起停
            return true;   // 20261005 ZJH 总成功
        };
        h.fnRunning = [this] { return bRunning; };   // 20261005 ZJH 在不在跑
        h.fnReloadToolParams = [this](const QString& strWs) { lstReload << strWs; };   // 20261007 ZJH P2-3 评审 M1：记下每次重载请求
        pModel = std::make_unique<AlignPageModel>(h);        // 20261005 ZJH 被测
        pModel->setAuditFn([this](const QString& w, const QString& f, const QString& t) {   // 20261005 ZJH 审计收集器（不写真 audit.log）
            lstAudit << QStringLiteral("%1|%2|%3").arg(w, f, t);   // 20261005 ZJH 收集审计
        });
        QObject::connect(pModel.get(), &AlignPageModel::structureStatus, [this](const QString& s, AlignTone e) { vecStructStatus.push_back({s, e}); });
        QObject::connect(pModel.get(), &AlignPageModel::productStatus, [this](const QString& s, AlignTone e) { vecProductStatus.push_back({s, e}); });
        pModel->reload();                                    // 20261005 ZJH 读方案
    }

    // 20261005 ZJH 最近一条结构状态的语气（没有返回 Normal）
    AlignTone lastStructTone() const { return vecStructStatus.isEmpty() ? AlignTone::Normal : vecStructStatus.last().second; }
    // 20261005 ZJH 最近一条结构状态的文字
    QString lastStructText() const { return vecStructStatus.isEmpty() ? QString() : vecStructStatus.last().first; }
    // 20261005 ZJH 最近一条品种状态的语气
    AlignTone lastProductTone() const { return vecProductStatus.isEmpty() ? AlignTone::Normal : vecProductStatus.last().second; }
    // 20261005 ZJH 审计里有没有以 strWhat 开头的一条（返回整条，没有空串）
    QString auditOf(const QString& strWhat) const {
        for (const QString& s : lstAudit) if (s.startsWith(strWhat + QLatin1Char('|'))) return s;   // 20261005 ZJH 命中
        return QString();
    }
};

}  // namespace

TEST_CASE("AlignPageModel P1-6a 结构项：停手 1.5 s 才写回方案、连改两项只重装一次、按原运行态重起、逐项审计") {
    EngineerSession eng;   // 20261005 ZJH 工程师
    Rig rig;               // 20261005 ZJH 替身
    rig.bRunning = true;   // 20261005 ZJH 对位原来在跑：重装后要重新起
    REQUIRE(rig.pModel->configValid());
    REQUIRE(rig.pModel->workstationCount() == 1);
    CHECK(rig.pModel->workstationTitle(0) == QStringLiteral("WS0 预对位"));
    CHECK(rig.pModel->structureDelayMs() == 1500);   // 20261005 ZJH 同设备窗口工位页
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
    CHECK(rig.pModel->hasPendingStructure());
    QTest::qWait(300);   // 20261005 ZJH 停手 0.3 s 又改一项：计时重来
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.tempRegAddress"), QJsonValue(300)));
    QElapsedTimer t;     // 20261005 ZJH 从第二次改动起算
    t.start();
    QTest::qWait(1000);  // 20261005 ZJH 还没停够 1.5 s
    CHECK(rig.nRebuild == 0);
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 100);   // 20261005 ZJH 方案一个字没动
    CHECK_FALSE(rig.sol.isDirty());
    REQUIRE(waitFor([&] { return rig.nRebuild > 0; }, 4000));   // 20261005 ZJH 到点
    CHECK(t.elapsed() >= 1400);   // 20261005 ZJH 确实是停手 1.5 s 之后（计时器精度留 100 ms）
    QTest::qWait(200);            // 20261005 ZJH 再等一会：不能有第二次
    CHECK(rig.nRebuild == 1);     // 20261005 ZJH 两项改动只重装一次
    CHECK(rig.bLastRunAfter);     // 20261005 ZJH 原来在跑：重装后重新起
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150);
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.tempRegAddress")).toInt() == 300);
    CHECK(rig.sol.isDirty());     // 20261005 ZJH 置脏：关窗 / 换型时落盘
    CHECK_FALSE(rig.pModel->hasPendingStructure());
    INFO("audit=", rig.lstAudit.join(QStringLiteral(" ; ")).toStdString());
    CHECK(rig.auditOf(QStringLiteral("对位 WS0.comm.regAddress")) == QStringLiteral("对位 WS0.comm.regAddress|100|150"));
    CHECK(rig.auditOf(QStringLiteral("对位 WS0.comm.tempRegAddress")) == QStringLiteral("对位 WS0.comm.tempRegAddress|200|300"));
    CHECK(rig.lstAudit.size() == 2);   // 20261005 ZJH 只记改了的两处
    CHECK(rig.lastStructTone() == AlignTone::Ok);   // 20261005 ZJH 写入并重装生效：绿
}

TEST_CASE("AlignPageModel P1-6a 结构项：非法值整批退回、标红点名、方案不动、不重装、不记审计") {
    EngineerSession eng;   // 20261005 ZJH 工程师
    Rig rig;               // 20261005 ZJH 替身
    QSignalSpy spyReload(rig.pModel.get(), &AlignPageModel::structureReloaded);   // 20261005 ZJH 退回要让界面重建
    const QJsonObject joBefore = rig.sol.align;   // 20261005 ZJH 原样
    SUBCASE("防撞上限不大于下限（fromJson 点名 axisMoveMaxX）") {
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));   // 20261005 ZJH 同一批里一项合法
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("options.axisMoveMaxX"), QJsonValue(-10.0)));   // 20261005 ZJH 一项非法
        rig.pModel->flushStructure();   // 20261005 ZJH 当场写（同关窗）
        CHECK(rig.lastStructText().contains(QStringLiteral("axisMoveMaxX")));
    }
    SUBCASE("平台轴方向 0（只认 ±1）") {
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("platform.dirX"), QJsonValue(0)));
        rig.pModel->flushStructure();
        CHECK(rig.lastStructText().contains(QStringLiteral("dirX")));
    }
    SUBCASE("分离但位置数 2（组合约束）") {
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("targetObjectSeparate"), QJsonValue(true)));
        rig.pModel->flushStructure();
        CHECK(rig.lastStructText().contains(QStringLiteral("WS0")));
    }
    CHECK(rig.lastStructTone() == AlignTone::Ng);          // 20261005 ZJH 标红
    CHECK(rig.sol.align == joBefore);                      // 20261005 ZJH 方案不动（合法那项也一起退回）
    CHECK_FALSE(rig.sol.isDirty());
    CHECK(rig.nRebuild == 0);                              // 20261005 ZJH 不重装
    CHECK(rig.lstAudit.isEmpty());                         // 20261005 ZJH 不记审计
    CHECK(spyReload.count() >= 1);                         // 20261005 ZJH 界面把编辑器的值退回去
    CHECK(alignJsonGet(rig.pModel->draftWorkstation(0), QStringLiteral("comm.regAddress")).toInt() == 100);   // 20261005 ZJH 草稿也退回了
    CHECK_FALSE(rig.pModel->hasPendingStructure());
}

TEST_CASE("AlignPageModel P1-6a 结构项：改了又改回去不写方案；值没变不计时；工位名与 BV 序号不让改") {
    EngineerSession eng;
    Rig rig;
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(100)));   // 20261005 ZJH 改回去
    rig.pModel->flushStructure();
    CHECK_FALSE(rig.sol.isDirty());    // 20261005 ZJH 没写
    CHECK(rig.nRebuild == 0);          // 20261005 ZJH 没重装
    CHECK(rig.lstAudit.isEmpty());     // 20261005 ZJH 没审计
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(100)));   // 20261005 ZJH 值没变
    CHECK_FALSE(rig.pModel->hasPendingStructure());   // 20261005 ZJH 不计时
    QString strErr;
    CHECK_FALSE(rig.pModel->setWorkstationValue(0, QStringLiteral("name"), QJsonValue(QStringLiteral("WS9")), &strErr));   // 20261005 ZJH 数据目录名
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(rig.pModel->setWorkstationValue(0, QStringLiteral("bvIndex"), QJsonValue(3)));
    CHECK_FALSE(rig.pModel->setWorkstationValue(5, QStringLiteral("comm.regAddress"), QJsonValue(1)));   // 20261005 ZJH 工位越界
    CHECK_FALSE(rig.pModel->hasPendingStructure());
}

TEST_CASE("AlignPageModel P1-6a 位置映射：新位置自动建缺省并按位置号排；位置数调小删多余映射；相机数调小改指最后一台") {
    EngineerSession eng;
    Rig rig;
    // 20261005 ZJH 位置数 2 → 3：位置 2 还没映射，改它的工位时自动建
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("posNum"), QJsonValue(3)));
    REQUIRE(rig.pModel->setPositionValue(0, 2, QStringLiteral("station"), QJsonValue(QStringLiteral("工位1"))));
    REQUIRE(rig.pModel->setPositionValue(0, 2, QStringLiteral("calib.node"), QJsonValue(QStringLiteral("模板"))));
    CHECK_FALSE(rig.pModel->setPositionValue(0, 3, QStringLiteral("station"), QJsonValue(QStringLiteral("工位1"))));   // 20261005 ZJH 位置越界
    CHECK_FALSE(rig.pModel->setPositionValue(0, 0, QStringLiteral("index"), QJsonValue(1)));                         // 20261005 ZJH 位置号不能改
    rig.pModel->flushStructure();
    REQUIRE(rig.nRebuild == 1);
    QJsonArray arrPos = rig.sol.align.value(QStringLiteral("workstations")).toArray().at(0).toObject().value(QStringLiteral("positions")).toArray();
    REQUIRE(arrPos.size() == 3);
    CHECK(arrPos.at(2).toObject().value(QStringLiteral("index")).toInt() == 2);              // 20261005 ZJH 按位置号排
    CHECK(alignJsonGet(arrPos.at(2).toObject(), QStringLiteral("calib.node")).toString() == QStringLiteral("模板"));
    CHECK(arrPos.at(2).toObject().value(QStringLiteral("enabled")).toBool());                // 20261005 ZJH 缺省使能
    // 20261005 ZJH 位置数 3 → 1：位置 1、2 的映射一并删掉（不删 fromJson 会拒「位置号越界」，调小永远调不下去）
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("posNum"), QJsonValue(1)));
    rig.pModel->flushStructure();
    REQUIRE(rig.nRebuild == 2);
    arrPos = rig.sol.align.value(QStringLiteral("workstations")).toArray().at(0).toObject().value(QStringLiteral("positions")).toArray();
    REQUIRE(arrPos.size() == 1);
    CHECK(arrPos.at(0).toObject().value(QStringLiteral("index")).toInt() == 0);
    // 20261005 ZJH 位置数 1 → 2、相机数 1 → 2、位置 1 用相机 1；再把相机数调回 1：位置 1 改指相机 0
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("posNum"), QJsonValue(2)));
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("camNum"), QJsonValue(2)));
    REQUIRE(rig.pModel->setPositionValue(0, 1, QStringLiteral("camIndex"), QJsonValue(1)));
    rig.pModel->flushStructure();
    REQUIRE(rig.nRebuild == 3);
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("camNum"), QJsonValue(1)));
    rig.pModel->flushStructure();
    REQUIRE(rig.nRebuild == 4);
    CHECK(alignJsonGet(rig.pModel->draftPosition(0, 1), QStringLiteral("camIndex")).toInt() == 0);
}

TEST_CASE("AlignPageModel P1-6a 结构项：P1 不支持 / 引用对不上只告警（琥珀）照写；重装失败标红但已写进方案；没接重装钩子提示下次生效") {
    EngineerSession eng;
    Rig rig;
    SUBCASE("引用了工位里没有的节点：写进方案、重装、琥珀告警点名") {
        REQUIRE(rig.pModel->setPositionValue(0, 0, QStringLiteral("target.node"), QJsonValue(QStringLiteral("不存在的节点"))));
        rig.pModel->flushStructure();
        CHECK(rig.nRebuild == 1);
        CHECK(rig.lastStructTone() == AlignTone::Warn);
        CHECK(rig.lastStructText().contains(QStringLiteral("不存在的节点")));
        CHECK_FALSE(rig.pModel->structureWarnings().isEmpty());
    }
    SUBCASE("位置数 6 不分离（每侧 6 点，没有 6v6；20261006 ZJH P2-2a 起 3v3–5v5 放行，改用 6）：照写、告警") {
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("posNum"), QJsonValue(6)));
        rig.pModel->flushStructure();
        CHECK(alignAt(rig.sol, 0, QStringLiteral("posNum")).toInt() == 6);
        CHECK(rig.lastStructTone() == AlignTone::Warn);
    }
    SUBCASE("重装失败：方案已改、标红带原因") {
        rig.bRebuildOk = false;
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(400)));
        rig.pModel->flushStructure();
        CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 400);
        CHECK(rig.lastStructTone() == AlignTone::Ng);
        CHECK(rig.lastStructText().contains(QStringLiteral("替身：装配被拒")));
        CHECK_FALSE(rig.bLastRunAfter);   // 20261005 ZJH 原来停着：重装后不替人起
    }
}

TEST_CASE("AlignPageModel P1-6a 加删工位：名字取没用过的 WS<g>、写进方案并审计；系统级字段也走同一条路") {
    EngineerSession eng;
    Rig rig;
    QSignalSpy spyReload(rig.pModel.get(), &AlignPageModel::structureReloaded);
    REQUIRE(rig.pModel->addWorkstation());
    CHECK(spyReload.count() == 1);                               // 20261005 ZJH 工位表变了：界面重建
    REQUIRE(rig.pModel->workstationCount() == 2);
    CHECK(rig.pModel->workstationName(1) == QStringLiteral("WS1"));
    CHECK(alignJsonGet(rig.pModel->draftWorkstation(1), QStringLiteral("comm.channel")).toString() == QStringLiteral("bv_plc1"));   // 20261005 ZJH 指第一条通道
    REQUIRE(rig.pModel->setSystemValue(QStringLiteral("commXYUnitExp"), QJsonValue(3)));
    rig.pModel->flushStructure();
    CHECK(rig.nRebuild == 1);
    CHECK(rig.sol.align.value(QStringLiteral("workstations")).toArray().size() == 2);
    CHECK(rig.sol.align.value(QStringLiteral("system")).toObject().value(QStringLiteral("commXYUnitExp")).toInt() == 3);
    CHECK_FALSE(rig.auditOf(QStringLiteral("对位 添加工位 WS1")).isEmpty());
    CHECK_FALSE(rig.auditOf(QStringLiteral("对位 system.commXYUnitExp")).isEmpty());
    REQUIRE(rig.pModel->removeWorkstation(1));
    rig.pModel->flushStructure();
    CHECK(rig.sol.align.value(QStringLiteral("workstations")).toArray().size() == 1);
    CHECK_FALSE(rig.auditOf(QStringLiteral("对位 删除工位 WS1")).isEmpty());
    CHECK_FALSE(rig.pModel->removeWorkstation(7));   // 20261005 ZJH 越界
}

TEST_CASE("AlignPageModel P1-6a 权限：没有「对位设置」一切改动被拒；停手期间注销则到点整批退回") {
    SUBCASE("操作员：结构 / 品种 / 切品种 / 起停 / 导入全拒") {
        PermGuard::instance().logout();   // 20261005 ZJH 操作员
        Rig rig;
        REQUIRE_FALSE(rig.pModel->canEdit());
        CHECK_FALSE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
        CHECK(rig.lastStructTone() == AlignTone::Ng);
        CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(5)));
        CHECK_FALSE(rig.pModel->setCurrentProduct(0, 1));
        CHECK_FALSE(rig.pModel->startStop(true));
        CHECK(rig.nStartStop == 0);
        AlignImportOutcome out;
        CHECK_FALSE(rig.pModel->runImport(rig.tmp.path(), AlignImportChoice{}, &out));
        CHECK(rig.nImport == 0);
        CHECK_FALSE(rig.pModel->hasPendingStructure());
        CHECK(rig.lstAudit.isEmpty());
    }
    SUBCASE("工程师改了一项、停手期间注销：到点退回不写") {
        PermGuard::instance().login(QStringLiteral("test-eng"), Role::Engineer);
        Rig rig;
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
        PermGuard::instance().logout();   // 20261005 ZJH 停手期间换成操作员
        rig.pModel->flushStructure();
        CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 100);
        CHECK(rig.lastStructTone() == AlignTone::Ng);
        CHECK(rig.nRebuild == 0);
    }
}

TEST_CASE("AlignPageModel P1-6a 品种项：即时写运行数据并落盘、审计旧 → 新、值没变不写") {
    EngineerSession eng;
    Rig rig;
    QSignalSpy spyChanged(rig.pModel.get(), &AlignPageModel::productsChanged);
    REQUIRE(rig.pModel->storeProblem(0).isEmpty());
    REQUIRE(rig.pModel->products(0));
    CHECK(rig.pModel->products(0)->vecProducts.size() == 3);
    QString strErr;
    REQUIRE(rig.pModel->setProductValue(0, 1, QStringLiteral("precision[0]"), QJsonValue(0.02), &strErr));   // 20261005 ZJH 品种 002 精度 X
    CHECK(strErr.isEmpty());
    CHECK(rig.pStore->products()->vecProducts.at(1).precision.dX == doctest::Approx(0.02));   // 20261005 ZJH 内存快照（引擎下一条指令读到的）
    CHECK(spyChanged.count() == 1);
    CHECK(rig.auditOf(QStringLiteral("对位品种 WS0/002.precision[0]")) == QStringLiteral("对位品种 WS0/002.precision[0]|0.01|0.02"));
    CHECK(rig.lastProductTone() == AlignTone::Ok);
    // 20261005 ZJH 落盘：另开一个实例从盘上读回同值
    qa::AlignDataStore other(rig.pStore->rootDir(), rig.pStore->shape());
    REQUIRE(other.load(&strErr));
    CHECK(other.products()->vecProducts.at(1).precision.dX == doctest::Approx(0.02));
    // 20261005 ZJH 补偿 4（下标 3）Y、下料补偿、目标补偿、候补开关、品种名、最多次数
    REQUIRE(rig.pModel->setProductValue(0, 0, alignOffsetPath(AlignOffsetTable::Offset, 3, 1), QJsonValue(0.5)));
    CHECK(rig.pStore->products()->vecProducts.at(0).arrOffset[3].dY == doctest::Approx(0.5));
    REQUIRE(rig.pModel->setProductValue(0, 0, alignOffsetPath(AlignOffsetTable::Bench, 24, 2), QJsonValue(5.0)));   // 20261005 ZJH 下料补偿不受补偿上限约束
    CHECK(rig.pStore->products()->vecProducts.at(0).arrBenchOffset[24].dD == doctest::Approx(5.0));
    REQUIRE(rig.pModel->setProductValue(0, 0, QStringLiteral("targetOffset[1]"), QJsonValue(-0.25)));
    REQUIRE(rig.pModel->setProductValue(0, 0, QStringLiteral("target.candidateEnable"), QJsonValue(true)));
    CHECK(rig.pStore->products()->vecProducts.at(0).target.bCandidateEnable);
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("name"), QJsonValue(QStringLiteral("A 型"))));
    CHECK(rig.pStore->products()->vecProducts.at(2).strName == QStringLiteral("A 型"));
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("maxTimes"), QJsonValue(7)));
    CHECK(rig.pStore->products()->vecProducts.at(2).precision.nMaxTimes == 7);
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("offsetTips[0]"), QJsonValue(QStringLiteral("左偏"))));
    // 20261005 ZJH 值没变：不写、不审计、不发信号
    const int nAuditBefore = static_cast<int>(rig.lstAudit.size());
    const int nChangedBefore = static_cast<int>(spyChanged.count());
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("maxTimes"), QJsonValue(7)));
    CHECK(rig.lstAudit.size() == nAuditBefore);
    CHECK(spyChanged.count() == nChangedBefore);
}

TEST_CASE("AlignPageModel P2-3 评审 M1 品种项写成功一次就请求一次对位工具重载（钩子收到工位名，在审计之后、刷新信号之前）；"
          "值没变、被拒、没权限都不请求；不是当前品种也请求（重载按当前品种取）") {
    EngineerSession eng;   // 20261007 ZJH 工程师
    Rig rig;               // 20261007 ZJH 替身
    rig.bRunning = true;   // 20261007 ZJH 引擎在跑（品种项照样即时写）
    QStringList lstAtSignal;   // 20261007 ZJH productsChanged 发出时重载请求已有几条（验先后）
    QObject::connect(rig.pModel.get(), &AlignPageModel::productsChanged, [&](int) { lstAtSignal << QString::number(rig.lstReload.size()); });   // 20261007 ZJH 记下发信号那一刻
    REQUIRE(rig.pModel->setProductValue(0, 0, QStringLiteral("productSize.f1"), QJsonValue(2.0)));   // 20261007 ZJH 产品尺寸 F1（引擎锁存的那一项）
    CHECK(rig.lstReload == QStringList{QStringLiteral("WS0")});                         // 20261007 ZJH 请求一次、带工位名
    CHECK(rig.pStore->products()->vecProducts.at(0).size.dF1 == doctest::Approx(2.0));  // 20261007 ZJH 先写进了运行数据
    REQUIRE(lstAtSignal.size() == 1);                                                   // 20261007 ZJH 刷新信号一次
    CHECK(lstAtSignal.at(0) == QStringLiteral("1"));   // 20261007 ZJH 请求在刷新信号之前
    REQUIRE(rig.pModel->setProductValue(0, 0, QStringLiteral("virtualObjectEnable"), QJsonValue(true)));   // 20261007 ZJH 虚拟对象使能
    CHECK(rig.lstReload.size() == 2);                                                   // 20261007 ZJH 又一次
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("maxTimes"), QJsonValue(9)));   // 20261007 ZJH 别的品种、别的项也请求
    CHECK(rig.lstReload.size() == 3);                                                   // 20261007 ZJH 又一次
    // 20261007 ZJH 值没变 / 被拒：不请求
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("maxTimes"), QJsonValue(9)));          // 20261007 ZJH 值没变
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(0)));      // 20261007 ZJH 界面口径拒
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("noSuchKey"), QJsonValue(1)));     // 20261007 ZJH 路径写错
    CHECK(rig.lstReload.size() == 3);                                                   // 20261007 ZJH 都没请求
    // 20261007 ZJH 没权限：拒绝、不请求
    PermGuard::instance().logout();                                                     // 20261007 ZJH 注销回操作员
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("productSize.f2"), QJsonValue(1.0)));   // 20261007 ZJH 拒
    CHECK(rig.lstReload.size() == 3);                                                   // 20261007 ZJH 没请求
}

TEST_CASE("AlignPageModel P1-6a 品种项：补偿超上限、次数 0、品种名空、精度为负、路径写错一律拒绝且运行数据不动") {
    EngineerSession eng;
    Rig rig;
    const QJsonObject joBefore = rig.pModel->productJson(0, 0);   // 20261005 ZJH 原样
    QString strErr;
    // 20261005 ZJH 平台选项补偿上限缺省 X 1 / Y 1 / D 0.5（S-CFG-12）
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, alignOffsetPath(AlignOffsetTable::Offset, 0, 0), QJsonValue(1.5), &strErr));
    CHECK(strErr.contains(QStringLiteral("补偿上限")));
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, alignBaseOffsetPath(2), QJsonValue(-0.6)));   // 20261005 ZJH 基础补偿 θ 超 0.5
    CHECK(rig.pModel->setProductValue(0, 0, alignBaseOffsetPath(2), QJsonValue(-0.5)));         // 20261005 ZJH 等于上限可以（|v| ≤ 上限）
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(0)));   // 20261005 ZJH 界面只收 1..50
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(51)));  // 20261005 ZJH fromJson 拒（上限 50）
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("name"), QJsonValue(QStringLiteral("   "))));   // 20261005 ZJH 空名
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("precision[1]"), QJsonValue(-0.01), &strErr));   // 20261005 ZJH 精度只收非负
    CHECK(strErr.contains(QStringLiteral("precision")));
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("noSuchKey"), QJsonValue(1)));   // 20261005 ZJH 路径写错
    CHECK_FALSE(rig.pModel->setProductValue(0, 9, QStringLiteral("maxTimes"), QJsonValue(3)));    // 20261005 ZJH 品种越界
    CHECK(rig.lastProductTone() == AlignTone::Ng);
    QJsonObject joExpect = joBefore;   // 20261005 ZJH 只有那一处合法改动
    REQUIRE(alignJsonSet(&joExpect, alignBaseOffsetPath(2), QJsonValue(-0.5), nullptr));
    CHECK(rig.pModel->productJson(0, 0) == joExpect);
}

TEST_CASE("AlignPageModel P1-6a 切当前品种：只在对位停着时（S-UI-06）、落盘、审计；运行数据不能用时只读并说明") {
    EngineerSession eng;
    Rig rig;
    QString strErr;
    rig.bRunning = true;
    CHECK_FALSE(rig.pModel->setCurrentProduct(0, 2, &strErr));
    CHECK(strErr.contains(QStringLiteral("停止")));
    CHECK(rig.pStore->currentIndex() == 0);
    rig.bRunning = false;
    REQUIRE(rig.pModel->setCurrentProduct(0, 2, &strErr));
    CHECK(rig.pStore->currentIndex() == 2);
    CHECK(rig.auditOf(QStringLiteral("对位品种切换 WS0")) == QStringLiteral("对位品种切换 WS0|001|003"));
    CHECK_FALSE(rig.pModel->setCurrentProduct(0, 3));   // 20261005 ZJH 越界
    rig.bStoreAvailable = false;   // 20261005 ZJH 组合根还没有这个工位的数据
    CHECK_FALSE(rig.pModel->storeProblem(0).isEmpty());
    CHECK_FALSE(rig.pModel->products(0));
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(3)));
    CHECK_FALSE(rig.pModel->calib(0, 0));
}

TEST_CASE("AlignPageModel P1-6a 运行数据加载失败：品种页只读（不能用空表盖掉盘上的坏文件）") {
    EngineerSession eng;
    Rig rig;
    QDir().mkpath(rig.tmp.path() + QStringLiteral("/bad"));   // 20261005 ZJH 另一个工位目录：products.json 是坏的
    QFile f(rig.tmp.path() + QStringLiteral("/bad/products.json"));
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("{ not json");
    f.close();
    qa::AlignDataStore bad(rig.tmp.path() + QStringLiteral("/bad"), qa::AlignStoreShape{2, 0});
    QString strErr;
    REQUIRE_FALSE(bad.load(&strErr));   // 20261005 ZJH 加载失败
    rig.pStore.reset(new qa::AlignDataStore(rig.tmp.path() + QStringLiteral("/bad"), qa::AlignStoreShape{2, 0}));   // 20261005 ZJH 钩子给出的就是这个
    REQUIRE_FALSE(rig.pStore->load(&strErr));
    CHECK(rig.pModel->storeProblem(0).contains(QStringLiteral("没加载成功")));
    CHECK_FALSE(rig.pModel->setProductValue(0, 0, QStringLiteral("maxTimes"), QJsonValue(3)));
}

TEST_CASE("AlignPageModel P1-6a 导入：钩子失败时方案与运行数据都不动、报告带回、标红；成功时重读方案、审计、发信号") {
    EngineerSession eng;
    Rig rig;
    QSignalSpy spyEdited(rig.pModel.get(), &AlignPageModel::solutionEdited);
    const QJsonObject joBefore = rig.sol.align;   // 20261005 ZJH 原样
    const QJsonObject joProductsBefore = rig.pStore->products()->toJson();
    SUBCASE("钩子失败（P1 不支持被拒）") {
        rig.fnImport = [](const QString&, const AlignImportChoice&, AlignImportOutcome* pOut) {
            pOut->strError = QStringLiteral("有 1 项 P1 不支持");
            pOut->report.add(qa::BvImportItemKind::Unsupported, QStringLiteral("WS0/WorkStationConfig.xml#PlatformInfo/PlatformType"),
                             QStringLiteral("平台类型 1 不在 P1 范围"), QStringLiteral("PlatformType"));
            return false;
        };
        AlignImportOutcome out;
        CHECK_FALSE(rig.pModel->runImport(rig.tmp.path(), AlignImportChoice{}, &out));
        CHECK(rig.nImport == 1);
        CHECK_FALSE(out.bOk);
        CHECK(out.strError == QStringLiteral("有 1 项 P1 不支持"));
        CHECK(out.report.count(qa::BvImportItemKind::Unsupported) == 1);   // 20261005 ZJH 报告照样带回（界面列全原因）
        CHECK(out.report.toText().contains(QStringLiteral("PlatformType")));
        CHECK(rig.sol.align == joBefore);
        CHECK_FALSE(rig.sol.isDirty());
        CHECK(rig.pStore->products()->toJson() == joProductsBefore);
        CHECK(rig.lastStructTone() == AlignTone::Ng);
        CHECK(spyEdited.count() == 0);
        CHECK(rig.auditOf(QStringLiteral("导入 BetterVision")).isEmpty());
    }
    SUBCASE("目录不存在：钩子都不调") {
        AlignImportOutcome out;
        CHECK_FALSE(rig.pModel->runImport(rig.tmp.path() + QStringLiteral("/nope"), AlignImportChoice{}, &out));
        CHECK(rig.nImport == 0);
        CHECK_FALSE(out.strError.isEmpty());
        CHECK(rig.sol.align == joBefore);
    }
    SUBCASE("成功：攒着的结构改动先写掉，再重读导入后的方案") {
        REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));   // 20261005 ZJH 攒着一项
        bool bSawPendingWritten = false;   // 20261005 ZJH 钩子被调时攒着的改动已经写进方案了没有
        rig.fnImport = [&rig, &bSawPendingWritten](const QString&, const AlignImportChoice& choice, AlignImportOutcome* pOut) {
            bSawPendingWritten = alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150;
            CHECK(choice.bAllowUnsupported);               // 20261005 ZJH 预演开关透传
            CHECK(choice.bOwnPosTransfer);                 // 20261007 ZJH P2-5b 取图变换修正开关透传（R-127）
            qa::AlignConfig cfg;                           // 20261005 ZJH 导入产物：两个工位
            qa::AlignWorkstationConfig ws0;
            ws0.strName = QStringLiteral("WS0");
            ws0.comm.strChannel = QStringLiteral("bv_plc1");
            qa::AlignWorkstationConfig ws1 = ws0;
            ws1.strName = QStringLiteral("WS1");
            ws1.nBvIndex = 1;
            ws1.comm.nRegAddress = 200;
            cfg.vecWorkstations = {ws0, ws1};
            rig.sol.align = cfg.toJson();                  // 20261005 ZJH 组合根写方案
            rig.sol.markDirty();
            pOut->lstWorkstations = {QStringLiteral("WS0"), QStringLiteral("WS1")};
            pOut->lstStations = {QStringLiteral("WS0-位置1"), QStringLiteral("WS0-位置2")};   // 20261006 ZJH 评审 m7：生成的位置工位  // i18n: skip
            pOut->nTemplates = 3;                                                              // 20261006 ZJH 评审 m7：装进节点的模板份数
            pOut->report.add(qa::BvImportItemKind::Imported, QStringLiteral("WS0"), QStringLiteral("导入 2 个位置"));
            return true;
        };
        AlignImportOutcome out;
        REQUIRE(rig.pModel->runImport(rig.tmp.path(), AlignImportChoice{true, true}, &out));   // 20261007 ZJH P2-5b 两个勾选都勾
        CHECK(bSawPendingWritten);
        CHECK(out.bOk);
        CHECK(rig.pModel->workstationCount() == 2);   // 20261005 ZJH 重读了
        CHECK(rig.pModel->workstationName(1) == QStringLiteral("WS1"));
        CHECK(spyEdited.count() >= 1);
        // 20261006 ZJH 评审 m7：一次导入只记这一条审计（组合根不再另记），信息不少于原来两条之和：目录、BV 工位、位置工位数、模板份数
        CHECK(rig.auditOf(QStringLiteral("导入 BetterVision")) == QStringLiteral("导入 BetterVision|%1|WS0, WS1（位置工位 2 个、模板 3 份）").arg(rig.tmp.path()));   // i18n: skip
        CHECK(rig.lstAudit.size() == 2);   // 20261006 ZJH 攒着的那一项结构改动 + 导入
        CHECK(rig.lastStructTone() == AlignTone::Ok);
    }
}

TEST_CASE("AlignPageModel P1-6a 运行：状态钩子原样给出；起停调钩子并审计，已是那个状态不调") {
    EngineerSession eng;
    Rig rig;
    AlignStationStatus s;   // 20261005 ZJH 一个工位的状态
    s.strWorkstation = QStringLiteral("WS0");
    s.strLastCommand = QStringLiteral("FACO");
    s.nRound = 2;
    rig.vecStatus = {s};
    const QVector<AlignStationStatus> vec = rig.pModel->status();
    REQUIRE(vec.size() == 1);
    CHECK(vec.at(0).strLastCommand == QStringLiteral("FACO"));
    CHECK(vec.at(0).nRound == 2);
    QSignalSpy spyEngine(rig.pModel.get(), &AlignPageModel::engineStateChanged);
    REQUIRE(rig.pModel->startStop(true));
    CHECK(rig.bRunning);
    CHECK(rig.nStartStop == 1);
    CHECK(spyEngine.count() == 1);
    CHECK(rig.auditOf(QStringLiteral("对位引擎")) == QStringLiteral("对位引擎|停止|运行"));
    REQUIRE(rig.pModel->startStop(true));   // 20261005 ZJH 已经在跑
    CHECK(rig.nStartStop == 1);
    REQUIRE(rig.pModel->startStop(false));
    CHECK_FALSE(rig.bRunning);
    CHECK(rig.nStartStop == 2);
}

TEST_CASE("AlignPageModel P1-6a 方案的 align 段坏了：结构只读并标红，不在坏数据上改") {
    EngineerSession eng;
    Rig rig;
    QJsonObject joBad = rig.sol.align;   // 20261005 ZJH 造一个坏段：基址是字符串
    QJsonArray arrWs = joBad.value(QStringLiteral("workstations")).toArray();
    QJsonObject oWs = arrWs.at(0).toObject();
    REQUIRE(alignJsonSet(&oWs, QStringLiteral("comm.regAddress"), QJsonValue(QStringLiteral("abc")), nullptr));
    arrWs.replace(0, oWs);
    joBad.insert(QStringLiteral("workstations"), arrWs);
    rig.sol.align = joBad;
    rig.pModel->reload();
    CHECK_FALSE(rig.pModel->configValid());
    CHECK(rig.pModel->configError().contains(QStringLiteral("regAddress")));
    CHECK(rig.lastStructTone() == AlignTone::Ng);
    CHECK_FALSE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.tempRegAddress"), QJsonValue(1)));
    CHECK_FALSE(rig.pModel->addWorkstation());
    CHECK(rig.sol.align == joBad);   // 20261005 ZJH 原样留着
    CHECK(rig.pModel->workstationCount() == 1);   // 20261005 ZJH 只读显示照样有
}

TEST_CASE("AlignPageModel P1-6a 没有对位段的方案：系统字段显示结构缺省；加第一个工位写出完整段") {
    EngineerSession eng;
    Rig rig;
    rig.sol.align = QJsonObject();   // 20261005 ZJH 老方案：没有 align 段
    rig.pModel->reload();
    REQUIRE(rig.pModel->configValid());
    CHECK(rig.pModel->workstationCount() == 0);
    CHECK(rig.pModel->draftSystem().contains(QStringLiteral("commXYUnitExp")));   // 20261005 ZJH 显示得出缺省值
    REQUIRE(rig.pModel->addWorkstation());
    CHECK(rig.pModel->workstationName(0) == QStringLiteral("WS0"));
    rig.pModel->flushStructure();
    CHECK(rig.sol.align.value(QStringLiteral("version")).toInt() == qa::kAlignConfigVersion);
    CHECK(rig.sol.align.value(QStringLiteral("workstations")).toArray().size() == 1);
}

// ============================================================================
// 20261006 ZJH P1-5b / P1-6b 评审修正
// ============================================================================

TEST_CASE("AlignPageModel 评审 M1 退出前当场写：攒着的结构改动写进方案（置脏、逐项审计），不重装；之后关窗不写第二次、计时器不再到点") {
    EngineerSession eng;   // 20261006 ZJH 工程师
    Rig rig;               // 20261006 ZJH 替身
    rig.bRunning = true;   // 20261006 ZJH 对位在跑：普通的当场写会重装并重起
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
    REQUIRE(rig.pModel->hasPendingStructure());
    rig.pModel->flushStructureForExit();   // 20261006 ZJH 主窗口存盘之前（组合根接在 RunWindow 的存盘前钩子上）
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150);   // 20261006 ZJH 写进了方案
    CHECK(rig.sol.isDirty());                                                       // 20261006 ZJH 置脏：主窗口接着按脏则存
    CHECK(rig.nRebuild == 0);                                                       // 20261006 ZJH 程序要退出了：不重装对位
    CHECK(rig.auditOf(QStringLiteral("对位 WS0.comm.regAddress")) == QStringLiteral("对位 WS0.comm.regAddress|100|150"));
    CHECK_FALSE(rig.pModel->hasPendingStructure());
    rig.pModel->flushStructure();          // 20261006 ZJH 随后对位窗口关窗（closeEvent 当场写）：没有攒着的，什么都不做
    CHECK(rig.nRebuild == 0);
    CHECK(rig.lstAudit.size() == 1);
    QTest::qWait(1700);                    // 20261006 ZJH 停手计时器也停了，不会到点再写一次
    CHECK(rig.nRebuild == 0);
    CHECK(rig.lstAudit.size() == 1);
}

TEST_CASE("AlignPageModel 评审 m3 换了配方：攒着的结构改动属于旧配方——作废（不写进新配方、不重装、不记审计），按新配方重读；同方案刷新仍先写掉") {
    EngineerSession eng;   // 20261006 ZJH 工程师
    Rig rig;               // 20261006 ZJH 替身
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));   // 20261006 ZJH 旧配方里攒着一项
    // 20261006 ZJH 换型：方案整个换成新配方（同名工位 WS0，基址 300）
    QJsonObject joNew = rig.sol.align;                                                  // 20261006 ZJH 新配方的 align 段
    QJsonArray arrWs = joNew.value(QStringLiteral("workstations")).toArray();           // 20261006 ZJH 工位数组
    QJsonObject oWs = arrWs.at(0).toObject();                                           // 20261006 ZJH WS0
    REQUIRE(alignJsonSet(&oWs, QStringLiteral("comm.regAddress"), QJsonValue(300), nullptr));
    arrWs.replace(0, oWs);                                                              // 20261006 ZJH 写回
    joNew.insert(QStringLiteral("workstations"), arrWs);                                // 20261006 ZJH 写回
    rig.sol.align = joNew;                                                              // 20261006 ZJH 换上
    rig.sol.clearDirty();                                                               // 20261006 ZJH 刚装载：不脏
    rig.pModel->reloadForNewSolution();                                                 // 20261006 ZJH 组合根接 recipeChanged
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 300);       // 20261006 ZJH 旧配方的草稿没写进新配方
    CHECK_FALSE(rig.sol.isDirty());
    CHECK(rig.nRebuild == 0);
    CHECK(rig.lstAudit.isEmpty());
    CHECK_FALSE(rig.pModel->hasPendingStructure());
    CHECK(alignJsonGet(rig.pModel->draftWorkstation(0), QStringLiteral("comm.regAddress")).toInt() == 300);   // 20261006 ZJH 草稿 = 新配方
    CHECK(rig.lastStructText().contains(QStringLiteral("作废")));                       // 20261006 ZJH 说清楚丢了一处改动
    QTest::qWait(1700);                                                                 // 20261006 ZJH 计时器不会到点再写
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 300);
    CHECK(rig.nRebuild == 0);
    // 20261006 ZJH 对照：同方案刷新（开窗、导入后）仍是先写掉攒着的改动
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(400)));
    rig.pModel->reload();
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 400);
}

TEST_CASE("P2-5b UI-34 AlignPageModel 虚拟对象示教：上下文按已写进方案的映射（对象 / 虚拟对象节点）与当前品种的虚拟对象使能；没权限 / 没接钩子不投；"
          "投步经钩子带工位名、交回请求号；「保存」投递时不记审计（评审 m1：引擎回成功后由页调 auditTeachSaved 记一条）；μm 显示读草稿系统级 change2um") {
    Rig rig;   // 20261007 ZJH 替身（位置 0 映射目标、位置 1 映射对象；都没有虚拟对象节点）
    std::vector<std::pair<QString, AlignTeachRequest>> vecPosted;   // 20261007 ZJH 投出去的
    {
        // 20261007 ZJH 没接示教钩子：说没接上
        EngineerSession eng;
        QString strErr;
        CHECK_FALSE(rig.pModel->postTeach(0, AlignTeachRequest(), &strErr));
        CHECK(strErr.contains(QStringLiteral("没接上")));
    }
    // 20261007 ZJH 换一个带示教钩子的模型（同一份方案与运行数据）
    AlignHooks h;
    h.fnSolution = [&rig] { return &rig.sol; };
    h.fnStore = [&rig](const QString& strWs) -> qa::AlignDataStore* { return strWs == QStringLiteral("WS0") ? rig.pStore.get() : nullptr; };
    h.fnRunning = [] { return true; };
    h.fnVirtualTeach = [&vecPosted](const QString& strWs, const AlignTeachRequest& req, quint64* pnId, QString*) {
        vecPosted.push_back({strWs, req});
        if (pnId) *pnId = 41;   // 20261007 ZJH 评审 m3：引擎分配的请求号
        return true;
    };
    h.fnVirtualTeachState = [](const QString&, AlignTeachState* pOut) { pOut->nSeq = 7; return true; };
    AlignPageModel model(h);
    QStringList lstAudit;
    model.setAuditFn([&lstAudit](const QString& w, const QString& f, const QString& t) { lstAudit << QStringLiteral("%1|%2|%3").arg(w, f, t); });
    model.reload();
    // 20261007 ZJH 上下文：2 位置不分离；位置 1 映射了对象节点、位置 0 没有；都没有虚拟对象节点；品种 0 没开虚拟对象
    AlignTeachContext c = model.teachContext(0);
    CHECK(c.bEngineRunning);
    CHECK(c.nPositionNum == 2);
    CHECK_FALSE(c.bSeparate);
    REQUIRE(c.vecObjectNode.size() == 2);
    CHECK_FALSE(c.vecObjectNode.at(0));
    CHECK(c.vecObjectNode.at(1));
    CHECK_FALSE(c.vecVirtualNode.at(1));
    CHECK(c.bProductKnown);
    CHECK_FALSE(c.bProductVirtual);
    // 20261007 ZJH 品种 0 开虚拟对象 → 上下文跟着
    QString strErr;
    REQUIRE(rig.pStore->editProducts([](qa::AlignProductTable* pT, QString*) { pT->vecProducts[0].bVirtualObjectEnable = true; return true; }, &strErr));
    CHECK(model.teachContext(0).bProductVirtual);
    // 20261007 ZJH 没权限：不投
    PermGuard::instance().logout();
    AlignTeachRequest req;
    req.eStep = AlignTeachStep::Save;
    req.nEx = 1;
    req.vecOffsets = {QPointF(-8.2, -8.3), QPointF(0.0, 0.0)};
    CHECK_FALSE(model.postTeach(0, req, &strErr));
    CHECK(vecPosted.empty());
    // 20261007 ZJH 工程师：投出去、带工位名、交回请求号；投递时不记审计（评审 m1）
    EngineerSession eng;
    quint64 nId = 0;
    REQUIRE(model.postTeach(0, req, &strErr, &nId));
    REQUIRE(vecPosted.size() == 1);
    CHECK(vecPosted[0].first == QStringLiteral("WS0"));
    CHECK(vecPosted[0].second.nEx == 1);
    CHECK(nId == 41);
    CHECK(lstAudit.isEmpty());
    model.auditTeachSaved(QStringLiteral("WS0"), req);   // 20261007 ZJH 引擎回成功之后页调它
    REQUIRE(lstAudit.size() == 1);
    CHECK(lstAudit[0].startsWith(QStringLiteral("对位 WS0 虚拟对象偏移（扩展 2）|")));
    CHECK(lstAudit[0].contains(QStringLiteral("-8.200000")));
    AlignTeachState st;
    REQUIRE(model.teachState(0, &st));
    CHECK(st.nSeq == 7);
    // 20261007 ZJH 评审 m4：位置数 / 扩展数取已写进方案的那份——停手中的草稿改动不算（引擎按方案装）
    REQUIRE(model.setWorkstationValue(0, QStringLiteral("calibExtensionNum"), QJsonValue(3)));
    REQUIRE(model.setWorkstationValue(0, QStringLiteral("targetObjectSeparate"), QJsonValue(true)));
    const AlignTeachContext cDraft = model.teachContext(0);
    CHECK(cDraft.nPositionNum == 2);
    CHECK(cDraft.nExtensionNum == 0);
    CHECK_FALSE(cDraft.bSeparate);
    // 20261007 ZJH μm 显示：草稿系统级开关
    CHECK_FALSE(model.umDisplay());
    REQUIRE(model.setSystemValue(QStringLiteral("change2um"), QJsonValue(true)));
    CHECK(model.umDisplay());
}

// 20261025 ZJH P2-b5b 对位页进撤销栈（设计「b5 细则」）
TEST_CASE("P2-b5b align page undo: a structure edit is one step when it lands and undo puts the align section back; a product value and switching the current product are one step each that undo products.json byte for byte and reload the store; undo while a structure edit is pending lands it first; nothing is recorded while not recording") {
    EngineerSession eng;   // 20261025 ZJH 工程师
    Rig rig;               // 20261025 ZJH 替身
    UndoSession session(rig.sol);
    bool bRecording = true;   // 20261025 ZJH 调机态
    rig.pModel->setUndoSession(&session, [&bRecording] { return bRecording; });
    rig.pModel->setStructureDelayMs(50);
    QString strWhy;
    const QByteArray ba0 = session.currentSnapshot();
    // 20261025 ZJH ① 结构项：停手写进方案那一下是一步；撤销对位段回去、模型按方案重读
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(150)));
    REQUIRE(waitFor([&] { return rig.nRebuild > 0; }, 3000));
    CHECK(session.stack()->count() == 1);
    CHECK(session.undoText().contains(QStringLiteral("对位结构")));
    const QByteArray ba1 = session.currentSnapshot();
    REQUIRE(session.undo(&strWhy));
    CHECK(session.currentSnapshot() == ba0);
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 100);
    CHECK(rig.pModel->draftWorkstation(0).value(QStringLiteral("comm")).toObject().value(QStringLiteral("regAddress")).toInt() == 100);   // 20261025 ZJH 模型按方案重读过（草稿不是撤之前的）
    REQUIRE(session.redo(&strWhy));
    CHECK(session.currentSnapshot() == ba1);
    // 20261025 ZJH ② 品种项：一步；撤销 products.json 逐字节回去、运行数据重读、请对位工具重载
    const auto fnBytes = [&rig] {   // 20261025 ZJH products.json 的字节
        QFile f(rig.pStore->productsPath());
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QByteArray baP0 = fnBytes();
    const int nMaxTimes0 = rig.pModel->productJson(0, 2).value(QStringLiteral("maxTimes")).toInt();   // 20261025 ZJH 原来的值
    rig.lstReload.clear();
    REQUIRE(rig.pModel->setProductValue(0, 2, QStringLiteral("maxTimes"), QJsonValue(7)));
    CHECK(session.stack()->count() == 2);
    CHECK(session.undoText().contains(QStringLiteral("maxTimes")));
    const QByteArray baP1 = fnBytes();
    CHECK(baP1 != baP0);
    rig.lstReload.clear();
    REQUIRE(session.undo(&strWhy));
    CHECK(fnBytes() == baP0);
    CHECK(rig.pModel->productJson(0, 2).value(QStringLiteral("maxTimes")).toInt() == nMaxTimes0);   // 20261025 ZJH 运行数据重读过（模型看到的是撤回去的）
    CHECK(rig.lstReload.contains(QStringLiteral("WS0")));   // 20261025 ZJH 引擎按撤回去的品种参数重载
    REQUIRE(session.redo(&strWhy));
    CHECK(fnBytes() == baP1);
    CHECK(rig.pModel->productJson(0, 2).value(QStringLiteral("maxTimes")).toInt() == 7);
    // 20261025 ZJH ③ 切当前品种：一步；撤销回到原来的当前品种
    const int nCur0 = rig.pStore->currentIndex();
    REQUIRE(rig.pModel->setCurrentProduct(0, nCur0 == 1 ? 2 : 1));
    CHECK(rig.pStore->currentIndex() != nCur0);
    CHECK(session.undoText().contains(QStringLiteral("切到品种")));
    // 20261025 ZJH 评审 2：引擎在跑时撤切品种：拒、说原因；停了再撤
    rig.bRunning = true;
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("先停止")));
    CHECK(rig.pStore->currentIndex() != nCur0);
    rig.bRunning = false;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pStore->currentIndex() == nCur0);
    REQUIRE(session.redo(&strWhy));   // 20261025 ZJH 重做再切过去
    CHECK(rig.pStore->currentIndex() != nCur0);
    REQUIRE(session.undo(&strWhy));
    // 20261025 ZJH ④ 结构项还在停手里按撤销：先落进方案登记上，撤的就是它
    rig.pModel->setStructureDelayMs(10000);
    const int nRebuild0 = rig.nRebuild;
    rig.lstReload.clear();   // 20261025 ZJH 评审：撤结构步不该动品种表（不请工具重载）
    const QByteArray ba4 = session.currentSnapshot();
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(170)));
    REQUIRE(rig.pModel->hasPendingStructure());
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pModel->hasPendingStructure());
    CHECK(rig.nRebuild == nRebuild0 + 1);   // 20261025 ZJH 落了一次（写进方案并重装）
    CHECK(session.currentSnapshot() == ba4);
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150);
    CHECK(session.stack()->canRedo());
    CHECK(rig.lstReload.isEmpty());   // 20261025 ZJH 品种表没变：不重读、不请工具重载
    // 20261025 ZJH ⑤ 栈外写入（方案里多了一台相机）之后结构项落下：先清栈（不并进这一步），撤销只撤结构项
    rig.pModel->setStructureDelayMs(50);
    rig.sol.cameras.insert(QStringLiteral("栈外相机"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}});
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(180)));
    REQUIRE(waitFor([&] { return !rig.pModel->hasPendingStructure() && session.stack()->count() == 1; }, 3000));
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.sol.cameras.contains(QStringLiteral("栈外相机")));
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150);
    // 20261025 ZJH ⑥ 重装按新结构补了品种：撤结构步品种表一起回去（评审 5）
    rig.fnOnRebuild = [&rig] {
        QString strE;
        rig.pStore->ensureProductCount(4, &strE);   // 20261025 ZJH 原来 3 个品种
    };
    REQUIRE(rig.pStore->productCount() == 3);
    REQUIRE(rig.pModel->setWorkstationValue(0, QStringLiteral("comm.regAddress"), QJsonValue(190)));
    REQUIRE(waitFor([&] { return !rig.pModel->hasPendingStructure() && rig.pStore->productCount() == 4; }, 3000));
    rig.fnOnRebuild = nullptr;
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pStore->productCount() == 3);   // 20261025 ZJH 品种表写回、运行数据重读
    CHECK(alignAt(rig.sol, 0, QStringLiteral("comm.regAddress")).toInt() == 150);   // 20261025 ZJH ⑤ 撤掉之后是 150
    // 20261025 ZJH ⑦ 不登记的时候（生产态）：照样写、栈不动
    bRecording = false;
    const int nCount = session.stack()->count();
    const int nIndex = session.stack()->index();
    REQUIRE(rig.pModel->setProductValue(0, 1, QStringLiteral("maxTimes"), QJsonValue(9)));
    CHECK(session.stack()->count() == nCount);
    CHECK(session.stack()->index() == nIndex);
}
