// 20260913 ZJH H2 P1：SPC 存储。三条最要紧的判据——**每件都进**（这条钉住设计 D-1 选的接入点）、
// **基线冻结后限线逐位不变**（钉住 D-2）、**规格一变即重置**（钉住 D-6）。
#include <doctest/doctest.h>
#include "SpcStore.h"
#include "DisplayPack.h"
#include <QSignalSpy>
#include <QVector>
#include <cmath>
#include <limits>   // 20260913 ZJH std::numeric_limits<double>::quiet_NaN()
#include <memory>

using namespace quartz::ui;

namespace {
// 20260913 ZJH 造一条只带检查项、不带帧的记录。SPC 只吃 pDisplay->items，帧是空指针无妨
// （桥在在途超限时送来的正是这种"只有计数与显示包、没有像素"的记录）
RecordView makeRecord(const QString& strStation, const QString& strNode, const QString& strItem,
                      double dValue, double dLsl, double dUsl, quint64 nPartNo) {
    auto pPack = std::make_shared<quartz::vision::DisplayPack>();
    quartz::abi::CheckItem item;
    item.strNode = strNode;
    item.strName = strItem;
    item.dValue = dValue;
    item.dMin = dLsl;
    item.dMax = dUsl;
    item.bOk = quartz::abi::CheckItem::inRange(dValue, dLsl, dUsl);
    pPack->items.push_back(item);
    RecordView v;
    v.strStation = strStation;
    v.nRunSeq = nPartNo;
    v.bOk = item.bOk;
    v.pDisplay = pPack;
    return v;
}
const SpcKey kKey{QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径")};
}   // namespace

TEST_CASE("SpcStore: 每一件都进缓冲，不丢件") {
    // 20260913 ZJH 这条是设计 D-1 的判据：若将来有人把接入点改回 DisplayThrottle::flushed
    // （每工位只留最新一条、100 ms 刷一次），这里的 500 会变成个位数
    SpcStore store(50, 2000);
    for (int i = 0; i < 500; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    CHECK(pSeries->vecPoints.size() == 500);
    CHECK(pSeries->vecPoints.first().nPartNo == 1);
    CHECK(pSeries->vecPoints.last().nPartNo == 500);
}

TEST_CASE("SpcStore: 基线冻结后限线不再变") {
    SpcStore store(50, 2000);
    // 20260913 ZJH 前 50 件在 10.0 附近小幅波动
    for (int i = 0; i < 50; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, dV, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    REQUIRE(pSeries->bFrozen);
    const SpcLimits frozen = pSeries->limits;
    REQUIRE(frozen.bValid);

    // 20260913 ZJH 之后 200 件一路漂到 12.0。若限线跟着重算，UCL 会被漂移抬上去、
    // 点永远落在限内——那正是设计 D-2 要防的"漂移被自己的限线吸收"
    for (int i = 0; i < 200; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0 + i * 0.01, 9.0, 11.0,
                                  static_cast<quint64>(51 + i)));
    }
    const SpcSeries* pAfter = store.series(kKey);
    REQUIRE(pAfter != nullptr);
    CHECK(pAfter->limits.dCenter == doctest::Approx(frozen.dCenter));
    CHECK(pAfter->limits.dUclI == doctest::Approx(frozen.dUclI));
    CHECK(pAfter->limits.dLclI == doctest::Approx(frozen.dLclI));
    CHECK(pAfter->vecPoints.size() == 250);

    // 20260913 ZJH 「重算基线」按钮：拿最近的点重新算，限线必须变（否则按钮是死的）
    store.recomputeBaseline(kKey);
    const SpcSeries* pRecomputed = store.series(kKey);
    REQUIRE(pRecomputed != nullptr);
    REQUIRE(pRecomputed->limits.bValid);
    CHECK(pRecomputed->limits.dCenter != doctest::Approx(frozen.dCenter));
}

TEST_CASE("SpcStore: NaN 不进缓冲但计无效点；规格一变即重置；环形缓冲满后丢最旧") {
    SpcStore store(50, 100);   // 20260913 ZJH 容量取 100 便于验环形
    for (int i = 0; i < 10; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    // 20260913 ZJH NaN（卡尺量不到边、拟合失败）不能当 0 处理——那会把中心线拉走
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem,
                              std::numeric_limits<double>::quiet_NaN(), 9.0, 11.0, 11));
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    CHECK(pSeries->vecPoints.size() == 10);
    CHECK(pSeries->nInvalid == 1);

    // 20260913 ZJH 修复项 4：±inf 同样不能进缓冲。之前只拦 NaN，inf 一旦落进基线窗口会让
    // computeLimits 算出一组 NaN 限线、却仍然 bValid=true，此后所有判异规则静默不报且不可恢复——
    // 这两条断言钉住 `!std::isfinite(...)` 这条判据，谁把它改回 `std::isnan(...)` 单独判就会失败
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem,
                              std::numeric_limits<double>::infinity(), 9.0, 11.0, 901));
    CHECK(pSeries->vecPoints.size() == 10);   // 20260913 ZJH +inf 不进缓冲，长度不变
    CHECK(pSeries->nInvalid == 2);
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem,
                              -std::numeric_limits<double>::infinity(), 9.0, 11.0, 902));
    CHECK(pSeries->vecPoints.size() == 10);   // 20260913 ZJH −inf 同样不进缓冲
    CHECK(pSeries->nInvalid == 3);

    // 20260913 ZJH 规格限变了 = 换了一把尺，旧数据对新规格没有意义（设计 D-6）
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.5, 10.5, 12));
    const SpcSeries* pReset = store.series(kKey);
    REQUIRE(pReset != nullptr);
    CHECK(pReset->vecPoints.size() == 1);
    CHECK(pReset->nInvalid == 0);
    CHECK(pReset->dLsl == doctest::Approx(9.5));
    CHECK(pReset->dUsl == doctest::Approx(10.5));

    // 20260913 ZJH 环形：喂满 100 之后长度不再增长，最旧的被丢掉
    for (int i = 0; i < 200; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.5, 10.5,
                                  static_cast<quint64>(100 + i)));
    }
    const SpcSeries* pFull = store.series(kKey);
    REQUIRE(pFull != nullptr);
    CHECK(pFull->vecPoints.size() == 100);
    CHECK(pFull->vecPoints.last().nPartNo == 299);
}

TEST_CASE("SpcStore: nTotalAppended 单调递增不受环形裁剪影响，规格一变即归零") {
    // 20260913 ZJH H2 Critical 修复的回归用例：SpcPanel 的标红增量扫描改用这个全局序号做稳定键，
    // 根因是 nPartNo 真相机恒为 0（见 src/03相机/ICamera.h 的 RawFrame::nPartNo、PluginCamera::onFrame 里的 raw.nPartNo = 0），
    // 下标又会随环形淘汰漂移——这条用例钉住 nTotalAppended 的两条关键性质
    SpcStore store(50, 100);   // 20260913 ZJH 容量 100，便于验证环形淘汰不影响这个计数
    for (int i = 0; i < 150; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    // 20260913 ZJH 缓冲被环形裁剪封顶在 100，但历来追加过 150 个点——两者必须分得开，
    // 否则下标 i 无法换算出"这个点在真实历史里排第几"
    CHECK(pSeries->vecPoints.size() == 100);
    CHECK(pSeries->nTotalAppended == 150);

    // 20260913 ZJH NaN 不进缓冲，也不该计入 nTotalAppended——它统计的是"成功追加的点"，
    // 不是"收到的记录数"
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem,
                              std::numeric_limits<double>::quiet_NaN(), 9.0, 11.0, 151));
    CHECK(pSeries->nTotalAppended == 150);

    // 20260913 ZJH 规格限一变，序列被清空重置（设计 D-6），nTotalAppended 要跟 vecPoints 一起归零——
    // 不归零的话，SpcPanel 会把旧序列的全局序号当成新序列的用，下标换算越界或标错点
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.5, 10.5, 152));
    const SpcSeries* pReset = store.series(kKey);
    REQUIRE(pReset != nullptr);
    CHECK(pReset->vecPoints.size() == 1);
    CHECK(pReset->nTotalAppended == 1);
}

TEST_CASE("SpcStore: 同名检查项分节点各走各的，pDisplay 为空整条跳过") {
    SpcStore store(50, 2000);
    // 20260913 ZJH 「直径」在找圆与找椭圆上各有一个，绝不能混进同一张图（设计 D-8）
    store.onRecord(makeRecord(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 10.0, 9.0, 11.0, 1));
    store.onRecord(makeRecord(QStringLiteral("工位1"), QStringLiteral("找椭圆"), QStringLiteral("直径"), 20.0, 19.0, 21.0, 1));
    CHECK(store.keys().size() == 2);
    const SpcSeries* pCircle = store.series({QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径")});
    REQUIRE(pCircle != nullptr);
    REQUIRE(pCircle->vecPoints.size() == 1);
    CHECK(pCircle->vecPoints.first().dValue == doctest::Approx(10.0));

    // 20260913 ZJH pDisplay 为空（异常路径）：整条跳过，不崩、不计无效点
    RecordView vEmpty;
    vEmpty.strStation = QStringLiteral("工位1");
    store.onRecord(vEmpty);
    CHECK(store.keys().size() == 2);
}

TEST_CASE("SpcStore: 判异信号只在未命中→命中的跳变时发一次") {
    SpcStore store(50, 2000);
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");
    QSignalSpy spy(&store, &SpcStore::violation);

    // 20260913 ZJH 前 50 件在中心线两侧交替，基线算出一个对称的限线
    for (int i = 0; i < 50; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, dV, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    REQUIRE(spy.count() == 0);   // 20260913 ZJH 基线期不报

    // 20260913 ZJH 第 51 件起连续 12 点都在中心线上方（+0.1，绝不超 3σ，只会触发规则 ②）。
    // 第 9 个同侧点时成立一次，第 10、11、12 点仍成立但**不再发**——这就是 D-10
    for (int i = 0; i < 12; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.1, 9.0, 11.0,
                                  static_cast<quint64>(51 + i)));
    }
    REQUIRE(spy.count() == 1);
    const QList<QVariant> args = spy.at(0);
    REQUIRE(args.size() == 3);
    CHECK(args.at(1).toInt() == static_cast<int>(SpcRule::R2NineSameSide));

    // 20260913 ZJH 回到另一侧打断连续，再凑满 9 点才发第二次
    for (int i = 0; i < 9; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 9.9, 9.0, 11.0,
                                  static_cast<quint64>(63 + i)));
    }
    CHECK(spy.count() == 2);
}

// ============================================================================
// 20260928 ZJH ⑤b P7（R13 + Ruling ⑤b-aa）：穴位模式按穴分序列；变长逐个（#k 会换号）合并；点带记录号（同一件同号）；判异键带穴位
// ============================================================================
namespace {
// 20260928 ZJH 一件 N 个样本：vecVals[k] 是第 k 个（NaN = 空穴不出项，模拟引擎对空穴不补项）；bCavity 真 = 穴位模式
RecordView makeInstRecord(const QVector<double>& vecVals, bool bCavity) {
    auto pPack = std::make_shared<quartz::vision::DisplayPack>();
    for (int k = 0; k < vecVals.size(); ++k) {
        if (std::isnan(vecVals[k])) continue;
        quartz::abi::CheckItem item;
        item.strNode = kKey.strNode;
        item.strName = kKey.strItem;
        item.dValue = vecVals[k];
        item.dMin = 9.0;
        item.dMax = 11.0;
        item.bOk = quartz::abi::CheckItem::inRange(item.dValue, 9.0, 11.0);
        item.nInstance = k;
        item.bCavity = bCavity;
        pPack->items.push_back(item);
    }
    RecordView v;
    v.strStation = kKey.strStation;
    v.pDisplay = pPack;
    return v;
}
SpcKey cavKey(int nCavity) { return SpcKey{kKey.strStation, kKey.strNode, kKey.strItem, nCavity}; }
}   // namespace

TEST_CASE("⑤b P7 SpcStore: 穴位模式每穴一条序列、按穴位号列出；变长逐个与普通项合并；点带记录号") {
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    SUBCASE("穴位模式：每穴一条，空穴那件那穴没有点") {
        SpcStore store(50, 2000);
        store.onRecord(makeInstRecord({dNan, 10.2, 10.3}, true));   // 第一件 1 号穴空：2 号穴先进来
        store.onRecord(makeInstRecord({10.1, 10.2, 10.3}, true));
        store.onRecord(makeInstRecord({10.1, 10.2, 10.3}, true));
        CHECK(store.keys().size() == 3);
        CHECK(store.series(kKey) == nullptr);   // 三段键（不分穴）没有这条
        const QVector<SpcKey> vecKeys = store.keysOf(kKey.strStation, kKey.strNode, kKey.strItem);
        REQUIRE(vecKeys.size() == 3);
        CHECK(vecKeys[0].nCavity == 0);         // 按穴位号，不按加入顺序
        CHECK(vecKeys[1].nCavity == 1);
        CHECK(vecKeys[2].nCavity == 2);
        REQUIRE(store.series(cavKey(0)) != nullptr);
        CHECK(store.series(cavKey(0))->vecPoints.size() == 2);   // 空穴那件没有点
        REQUIRE(store.series(cavKey(2)) != nullptr);
        const QVector<SpcPoint>& pts = store.series(cavKey(2))->vecPoints;
        REQUIRE(pts.size() == 3);
        CHECK(pts[0].nRecord == 1);             // 记录号 = 第几条记录，同一件的点同号
        CHECK(pts[1].nRecord == 2);
        CHECK(pts[2].nRecord == 3);
        CHECK(store.series(cavKey(0))->vecPoints[0].nRecord == 2);
        CHECK(store.keysOf(kKey.strStation, kKey.strNode, QStringLiteral("别的")).isEmpty());
    }
    SUBCASE("变长逐个：#k 会换号，照旧并成一条；同一件的点同号") {
        SpcStore store(50, 2000);
        store.onRecord(makeInstRecord({10.1, 10.2, 10.3}, false));
        store.onRecord(makeInstRecord({10.1, 10.2}, false));
        REQUIRE(store.keys().size() == 1);
        CHECK(store.keys()[0].nCavity == -1);
        const SpcSeries* pS = store.series(kKey);
        REQUIRE(pS != nullptr);
        REQUIRE(pS->vecPoints.size() == 5);
        CHECK(pS->vecPoints[0].nRecord == 1);
        CHECK(pS->vecPoints[2].nRecord == 1);
        CHECK(pS->vecPoints[3].nRecord == 2);
        CHECK(store.keysOf(kKey.strStation, kKey.strNode, kKey.strItem).size() == 1);
    }
    SUBCASE("普通项（不是逐个的）：不分穴") {
        SpcStore store(50, 2000);
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0, 1));
        REQUIRE(store.keys().size() == 1);
        CHECK(store.keys()[0] == kKey);
    }
}

TEST_CASE("⑤b P7 SpcStore: 判异键带穴位——只报漂了的那个穴；眼下成立的规则可查；叫法带「k 号穴」") {
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");
    SpcStore store(50, 2000);
    QSignalSpy spy(&store, &SpcStore::violation);
    // 20260928 ZJH 两个穴：前 50 件都在中心线两侧交替（基线）
    for (int i = 0; i < 50; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeInstRecord({dV, dV}, true));
    }
    REQUIRE(spy.count() == 0);
    // 20260928 ZJH 之后 2 号穴连续 12 点偏上（只触发规则 ②），1 号穴照旧交替
    for (int i = 0; i < 12; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeInstRecord({dV, 10.1}, true));
    }
    REQUIRE(spy.count() == 1);
    const SpcKey keyHit = spy.at(0).at(0).value<SpcKey>();
    CHECK(keyHit == cavKey(1));
    CHECK(store.activeRules(cavKey(1)) == spcRuleBit(SpcRule::R2NineSameSide));
    CHECK(store.activeRules(cavKey(0)) == 0);
    CHECK(spcKeyText(keyHit) == QStringLiteral("找圆 · 直径 · 2 号穴"));
    CHECK(spcKeyText(kKey) == QStringLiteral("找圆 · 直径"));
    CHECK_FALSE(cavKey(0) == cavKey(1));   // 相等要看穴位（只看三段的话，撞桶时两个穴的序列会并成一条）
    CHECK_FALSE(cavKey(0) == kKey);
    CHECK(cavKey(1) == cavKey(1));
}

// 20260928 ZJH ⑤b P7c（R13）：一项全部序列的点并起来——改限小窗与判定总表按全部穴位合并取
TEST_CASE("⑤b P7c SpcStore: 一项全部穴位的点并起来，记录号平行、没量到相加、数得出几个穴位") {
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    SpcStore store(50, 2000);
    store.onRecord(makeInstRecord({10.1, 10.2}, true));
    store.onRecord(makeInstRecord({10.3, 10.4}, true));
    // 20260928 ZJH 2 号穴这一件没量到（NaN 项进 nInvalid，不进缓冲）：造一条 NaN 值的项
    RecordView v = makeInstRecord({10.5, 0.0}, true);
    auto pPack = std::make_shared<quartz::vision::DisplayPack>(*v.pDisplay);
    pPack->items[1].dValue = dNan;
    v.pDisplay = pPack;
    store.onRecord(v);
    const SpcMerged m = store.mergedOf(kKey.strStation, kKey.strNode, kKey.strItem);
    CHECK(m.nCavities == 2);
    CHECK(m.vecValues == QVector<double>{10.1, 10.3, 10.5, 10.2, 10.4});   // 按穴位号一条条接：1 号穴三点、2 号穴两点
    CHECK(m.vecRecords == QVector<quint64>{1, 2, 3, 1, 2});
    CHECK(m.nInvalid == 1);
    CHECK(m.nFirstTsUs > 0);
    // 变长逐个 / 普通项：就一条，不算穴位
    SpcStore plain(50, 2000);
    plain.onRecord(makeInstRecord({10.1, 10.2}, false));
    const SpcMerged mp = plain.mergedOf(kKey.strStation, kKey.strNode, kKey.strItem);
    CHECK(mp.nCavities == 0);
    CHECK(mp.vecValues.size() == 2);
    CHECK(mp.vecRecords == QVector<quint64>{1, 1});
    // 没有这一项：空
    const SpcMerged none = store.mergedOf(kKey.strStation, kKey.strNode, QStringLiteral("别的"));
    CHECK(none.vecValues.isEmpty());
    CHECK(none.nFirstTsUs == 0);
}

// ============================================================================
// 20261029 ZJH 审核 A7-3：基线全同值（σ̂ = 0）不冻结——冻住的话之后任何偏离 sigmaOffset 都返回 0，八条规则永不报。
// 用户拍板：σ̂ = 0 时继续攒（攒满之后滚动取最近 N 点），等基线里出现波动再算控制限；「重算基线」语义不变（拿最近的点重算，同样不冻同值）
// ============================================================================
TEST_CASE("audit A7-3 SpcStore: a flat baseline (sigma 0) is not frozen; it keeps rolling over the latest N points until variation shows, then the rules fire") {
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");   // 20261029 ZJH 信号带 SpcKey 参数，QSignalSpy 要认得它
    SpcStore store(50, 2000);                                        // 20261029 ZJH 基线 50 点，缓冲 2000
    QSignalSpy spy(&store, &SpcStore::violation);                    // 20261029 ZJH 收判异信号
    // 20261029 ZJH 80 件全同值（计数类读数恒 0、量化读数落同一档的那种）：攒满 50 之后仍然没有波动
    for (int i = 0; i < 80; ++i) {   // 20261029 ZJH 80 件，超过基线 50 件
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0, static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pFlat = store.series(kKey);   // 20261029 ZJH 这条序列
    REQUIRE(pFlat != nullptr);                     // 20261029 ZJH 序列在
    CHECK_FALSE(pFlat->bFrozen);                   // 20261029 ZJH 核心：σ̂ = 0 不冻结（冻住就永远不报）
    CHECK(pFlat->bFlatBaseline);                   // 20261029 ZJH 记下「基线没有波动」（面板写「暂不判异」）
    CHECK_FALSE(pFlat->limits.bValid);             // 20261029 ZJH 不留限线（没冻结 ⇒ 限线无效，面板与判异不用另判）
    CHECK(spy.count() == 0);                       // 20261029 ZJH 同值本身不算违规
    // 20261029 ZJH 第 81 件偏了 0.5（规格内，是一次明显的跳变）：滚动窗口 = 最近 50 点（49 个 10.0 + 这一点）出现波动 → 算限线、冻结、当场判这一点
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.5, 9.0, 11.0, 81));
    const SpcSeries* pNow = store.series(kKey);    // 20261029 ZJH 重取（指针不跨调用缓存，见 series() 头注）
    REQUIRE(pNow != nullptr);                      // 20261029 ZJH 序列在
    CHECK(pNow->bFrozen);                                          // 20261029 ZJH 有波动了：冻结
    CHECK_FALSE(pNow->bFlatBaseline);                              // 20261029 ZJH 「基线没有波动」撤掉
    CHECK(pNow->limits.dSigmaWithin > 0.0);                        // 20261029 ZJH σ̂ 不再是 0
    CHECK(pNow->limits.nPoints == 50);                             // 20261029 ZJH 限线来自 50 点
    CHECK(pNow->limits.dCenter == doctest::Approx(10.01));         // 20261029 ZJH 取的是最近 50 点（49×10.0 + 10.5），不是最早的 50 点（那是全 10.0）
    REQUIRE(spy.count() >= 1);                                     // 20261029 ZJH 偏离被报出来了
    CHECK(spy.at(0).at(1).toInt() == static_cast<int>(SpcRule::R1Beyond3Sigma));   // 20261029 ZJH 报的是 ①超 3σ
}

TEST_CASE("audit A7-3 SpcStore: recompute baseline on a flat buffer does not freeze either; it keeps collecting and freezes once variation shows") {
    SpcStore store(50, 2000);   // 20261029 ZJH 基线 50 点
    // 20261029 ZJH 先正常冻一次（有波动），再来 60 件全同值，点「重算基线」——最近 50 点全同值
    for (int i = 0; i < 50; ++i) {   // 20261029 ZJH 50 件两侧交替
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);   // 20261029 ZJH 两侧交替：有波动
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, dV, 9.0, 11.0, static_cast<quint64>(i + 1)));
    }
    REQUIRE(store.series(kKey) != nullptr);   // 20261029 ZJH 序列在
    REQUIRE(store.series(kKey)->bFrozen);     // 20261029 ZJH 前提：有波动的基线照常冻结
    for (int i = 0; i < 60; ++i) {   // 20261029 ZJH 之后 60 件全同值
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0, static_cast<quint64>(51 + i)));
    }
    store.recomputeBaseline(kKey);   // 20261029 ZJH 「重算基线」：最近 50 点全是 10.0
    const SpcSeries* pS = store.series(kKey);   // 20261029 ZJH 重取
    REQUIRE(pS != nullptr);          // 20261029 ZJH 序列在
    CHECK_FALSE(pS->bFrozen);        // 20261029 ZJH 同值的重算不冻结（冻了就永不报）
    CHECK(pS->bFlatBaseline);        // 20261029 ZJH 记下「基线没有波动」
    // 20261029 ZJH 再来一件偏离：滚动窗口出现波动 → 冻结
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.4, 9.0, 11.0, 111));
    pS = store.series(kKey);                      // 20261029 ZJH 重取
    REQUIRE(pS != nullptr);                       // 20261029 ZJH 序列在
    CHECK(pS->bFrozen);                           // 20261029 ZJH 有波动了：冻结
    CHECK(pS->limits.dSigmaWithin > 0.0);         // 20261029 ZJH σ̂ 不再是 0
}
