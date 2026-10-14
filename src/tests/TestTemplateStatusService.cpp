// 20261015 ZJH Q12c-T3 模板状态服务（设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §2，裁定 Q12c-R2）。
//
// 为什么非测不可：
//   · 读盘挪到后台之后，「合并请求」「作废」「宿主没了不投结果」任何一样错了，面板要么一直停在旧行、要么显示别的方案的行、要么退出时崩；
//   · 清单缓存认错一次「没变」，面板就一直显示旧版本号——操作员以为新模板没生效（或反过来以为生效了）；
//   · 后台线程卡在网络盘上时，退出不能跟着卡死（限时放手），放手之后它的结果也绝不能再投给已经没了的宿主。
#include <doctest/doctest.h>

#include "BackgroundIo.h"            // 被测：后台读写线程
#include "PluginHost.h"              // 真插件（规格决定哪些节点要训练）
#include "RecipeDoc.h"               // vision::assetPrefixOf
#include "Solution.h"                // 方案
#include "TemplateAccess.h"          // readEntryModel
#include "TemplateEntries.h"         // templateEntries
#include "TemplateStatus.h"          // 被测：快照 / 读盘 / 清单缓存
#include "TemplateStatusService.h"   // 被测：服务
#include "TemplateVersions.h"        // 版本库
#include "ToolRegistry.h"            // 注册表

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QTemporaryDir>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX               // 20261015 ZJH windows.h 不定义 min / max 宏
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN    // 20261015 ZJH windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>           // 20261015 ZJH Q12c 评审 B-I1：不共享地独占打开清单（造「戳不变而打不开」）
#endif

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261015 ZJH 真实插件注册表（规格决定哪些节点要训练；整个文件只装一次）
ToolRegistry& svcReg() {
    static ToolRegistry s;        // 20261015 ZJH 注册表
    static bool bLoaded = false;  // 20261015 ZJH 装过没有
    if (!bLoaded) {               // 20261015 ZJH 第一次用：装全部工具插件
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;   // 20261015 ZJH 交回
}

// 20261015 ZJH 一个流程节点
FlowNode svcNode(const QString& strName, const QString& strType) {
    FlowNode n;           // 20261015 ZJH 节点
    n.strName = strName;  // 20261015 ZJH 名字
    n.strType = strType;  // 20261015 ZJH 工具类型
    return n;             // 20261015 ZJH 交回
}

// 20261015 ZJH 检测工位「工位1」：图像源 → 形状匹配若干（全部训过：参考图非空）
Solution svcSolution(const QStringList& lstNodes = {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D"), QStringLiteral("E")}) {
    Solution sol = Solution::makeEmpty(QStringLiteral("模板状态服务"));   // 20261015 ZJH 空方案
    StationDef st;                                                       // 20261015 ZJH 工位
    st.strName = QStringLiteral("工位1");
    st.flow.nodes << svcNode(QStringLiteral("图像源"), QStringLiteral("ImageSource"));
    for (const QString& strNode : lstNodes) {   // 20261015 ZJH 逐个形状匹配：参考图写上 = 训过
        FlowNode n = svcNode(strNode, QStringLiteral("ShapeMatch"));
        n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/%1.ref.png").arg(strNode));
        st.flow.nodes << n;
        st.flow.edges << FlowEdge{QStringLiteral("图像源"), strNode};
    }
    sol.stations.push_back(st);
    return sol;   // 20261015 ZJH 交回
}

// 20261015 ZJH 按节点找一条清单条目（没有就停：不能对空取值）
TemplateEntry svcEntry(const Solution& sol, const QString& strNode) {
    const TemplateEntryList lst = templateEntries(sol, svcReg(), -1);   // 20261015 ZJH 清单
    const auto it = std::find_if(lst.vecEntries.cbegin(), lst.vecEntries.cend(), [&](const TemplateEntry& e) { return e.strNode == strNode; });
    REQUIRE_MESSAGE(it != lst.vecEntries.cend(), "no entry for " << strNode.toStdString());
    return *it;   // 20261015 ZJH 交回
}

// 20261015 ZJH 一行的全部字段连起来（两份行逐字段比）
std::string rowSig(const TemplateStatusRow& r) {
    return QStringList{r.strStation, r.strNode, r.strGroupKey, r.strGroup, r.strLabel, r.strVersion, r.strBacktest, QString::number(r.nOnline),
                       QString::number(r.bBacktestFailed), QString::number(r.bProblem), QString::number(r.nFailStreak)}
        .join(QLatin1Char('|'))
        .toStdString();
}

// 20261015 ZJH 把文件的修改时间拨到指定时刻（造「老文件」或「戳不变」）；拨完核一次
void setMtime(const QString& strPath, const QDateTime& dt) {
    QFile f(strPath);                        // 20261015 ZJH 只开不写：内容不变
    REQUIRE(f.open(QIODevice::ReadWrite));
    REQUIRE(f.setFileTime(dt, QFileDevice::FileModificationTime));
    f.close();
    REQUIRE(QFileInfo(strPath).lastModified().toMSecsSinceEpoch() == dt.toMSecsSinceEpoch());   // 20261015 ZJH 真拨上了
}

// 20261015 ZJH 直接写清单文件（不经版本库：模拟别的进程 / 别的机器写的，本进程写序号不动）
void writeRaw(const QString& strPath, const QByteArray& ba) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261015 ZJH 建目录
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    REQUIRE(f.write(ba) == ba.size());
    f.close();
}

// 20261015 ZJH 一份最小的清单：没有版本、最近一次回测的摘要是 strSummary（等长的摘要 = 等长的文件）
QByteArray rawManifest(const char* pszSummary) {
    return QByteArray(R"({"entry":"x","versions":[],"lastBacktest":{"summary":")") + pszSummary + QByteArray(R"("}})");
}

// 20261015 ZJH 转事件循环直到条件成立或超时（收尾经 qApp 排队回本线程；服务的请求下一拍才发）
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;   // 20261015 ZJH 计时
    t.start();
    while (!fn()) {    // 20261015 ZJH 条件没成立就接着转
        if (t.elapsed() > nMaxMs) return false;   // 20261015 ZJH 超时
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;   // 20261015 ZJH 成立
}

// 20261015 ZJH 转事件循环一段时间
void pumpFor(int nMs) {
    QElapsedTimer t;   // 20261015 ZJH 计时
    t.start();
    while (t.elapsed() < nMs) {   // 20261015 ZJH 到点为止
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

}   // namespace

TEST_CASE("Q12c-T3 template status: snapshot plus read gives the same rows as the one-shot function, with and without the manifest cache") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution();
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    QString strErr;
    // 20261015 ZJH A：登记一版、最近回测没过；C：清单坏了；E：最近回测被停止；B、D 没登记
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    TemplateVersion v;
    v.params = readEntryModel(sol, svcReg(), eA);   // 20261015 ZJH 快照 = 方案此刻的建模键 → 线上 v1
    v.strKind = QStringLiteral("train");
    REQUIRE_MESSAGE(store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr), strErr.toStdString());
    REQUIRE(store.setLastBacktest(eA.strStation, eA.fileKey(), eA.key(), QJsonObject{{QStringLiteral("pass"), false}, {QStringLiteral("summary"), QStringLiteral("两张退步")}}, &strErr));
    const TemplateEntry eC = svcEntry(sol, QStringLiteral("C"));
    writeRaw(store.manifestPath(eC.strStation, eC.fileKey()), "{not json");
    const TemplateEntry eE = svcEntry(sol, QStringLiteral("E"));
    REQUIRE(store.setLastBacktest(eE.strStation, eE.fileKey(), eE.key(), QJsonObject{{QStringLiteral("pass"), false}, {QStringLiteral("stopped"), true}}, &strErr));

    const QVector<TemplateStatusRow> vecRowsOne = templateStatusRows(sol, svcReg(), tmp.path(), -1);   // 20261015 ZJH 一次到底（基准）
    const TemplateStatusSnapshot snap = templateStatusSnapshot(sol, svcReg(), tmp.path(), -1);         // 20261015 ZJH 拆开：先拍快照
    CHECK(snap.strRecipesDir == tmp.path());
    CHECK(snap.strAssetPrefix == assetPrefixOf(sol));
    REQUIRE(snap.vecItems.size() == 5);
    for (const TemplateStatusItem& item : snap.vecItems) {   // 20261015 ZJH 五条都要读版本库，快照里带着建模键与文件键
        CHECK(item.bReadStore);
        CHECK_FALSE(item.model.isEmpty());
        CHECK_FALSE(item.strFileKey.isEmpty());
        CHECK(item.row.strVersion.isEmpty());   // 20261015 ZJH 版本列留给读盘那一段
    }
    TemplateManifestCache cache;
    const QVector<TemplateStatusRow> vecRowsPlain = templateStatusRead(snap, nullptr);    // 20261015 ZJH 不带缓存
    const QVector<TemplateStatusRow> vecRowsCached1 = templateStatusRead(snap, &cache);   // 20261015 ZJH 带缓存（第一轮全读）
    const QVector<TemplateStatusRow> vecRowsCached2 = templateStatusRead(snap, &cache);   // 20261015 ZJH 带缓存（第二轮）
    REQUIRE(vecRowsOne.size() == 5);
    REQUIRE(vecRowsPlain.size() == vecRowsOne.size());
    REQUIRE(vecRowsCached1.size() == vecRowsOne.size());
    REQUIRE(vecRowsCached2.size() == vecRowsOne.size());
    for (int i = 0; i < vecRowsOne.size(); ++i) {   // 20261015 ZJH 逐行逐字段相同
        INFO("row " << i << " = " << rowSig(vecRowsOne.at(i)));
        CHECK(rowSig(vecRowsPlain.at(i)) == rowSig(vecRowsOne.at(i)));
        CHECK(rowSig(vecRowsCached1.at(i)) == rowSig(vecRowsOne.at(i)));
        CHECK(rowSig(vecRowsCached2.at(i)) == rowSig(vecRowsOne.at(i)));
    }
    CHECK(vecRowsOne.at(0).strVersion == QStringLiteral("v1"));   // 20261015 ZJH 基准本身对（防两边一起错）
    CHECK(vecRowsOne.at(0).bBacktestFailed);
    CHECK(vecRowsOne.at(2).strVersion.contains(QStringLiteral("读不出")));
    CHECK(cache.size() == 5);   // 20261015 ZJH 五份清单路径都记着（不在的也记）
}

TEST_CASE("Q12c-T3 template status read stops at once when the cancel flag is already set and hands back an incomplete list") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution();
    const TemplateStatusSnapshot snap = templateStatusSnapshot(sol, svcReg(), tmp.path(), -1);
    REQUIRE(snap.vecItems.size() == 5);
    std::atomic_bool bCancel{true};   // 20261015 ZJH 宿主在停（服务析构置的那个标志）
    TemplateManifestCache cache;
    const QVector<TemplateStatusRow> vecRows = templateStatusRead(snap, &cache, &bCancel);
    CHECK(vecRows.size() < snap.vecItems.size());   // 20261015 ZJH 收了手：不完整（调用方丢掉）
    CHECK(cache.parseCount() == 0);                 // 20261015 ZJH 一份都没读
    std::atomic_bool bGo{false};
    CHECK(templateStatusRead(snap, &cache, &bGo).size() == snap.vecItems.size());   // 20261015 ZJH 没置位：读全
}

TEST_CASE("Q12c-T3 manifest cache: an old unchanged manifest is parsed once; an in-process write is seen even when its size and modification time stay the same") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    QString strErr;
    TemplateVersion v;
    v.params = readEntryModel(sol, svcReg(), eA);
    REQUIRE(store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr));
    REQUIRE(store.setLastBacktest(eA.strStation, eA.fileKey(), eA.key(), QJsonObject{{QStringLiteral("summary"), QStringLiteral("AAAA")}}, &strErr));
    const QDateTime dtOld = QDateTime::currentDateTimeUtc().addSecs(-120);   // 20261015 ZJH 两分钟前：远超「太近不信」的门限
    setMtime(strPath, dtOld);
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 1);
    CHECK(vec.size() == 1);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("AAAA"));
    // 20261015 ZJH 没变：命中，不再解析，结果相同
    vec.clear();
    last = QJsonObject();
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 1);
    CHECK(vec.size() == 1);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("AAAA"));
    // 20261015 ZJH 本进程经版本库写一次：内容变了、长度相同（AAAA → BBBB），修改时间再拨回原值——戳一模一样，只有写序号变了
    const qint64 nSizeBefore = QFileInfo(strPath).size();
    REQUIRE(store.setLastBacktest(eA.strStation, eA.fileKey(), eA.key(), QJsonObject{{QStringLiteral("summary"), QStringLiteral("BBBB")}}, &strErr));
    setMtime(strPath, dtOld);
    REQUIRE(QFileInfo(strPath).size() == nSizeBefore);   // 20261015 ZJH 前提：大小没变（否则测的不是写序号）
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 2);   // 20261015 ZJH 认出来了：重读
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("BBBB"));
    // 20261015 ZJH 又没变了：命中
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 2);
}

TEST_CASE("Q12c-T3 manifest cache: a manifest rewritten by someone else within the same size and timestamp is still re-read because a fresh timestamp is not trusted") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    writeRaw(strPath, rawManifest("AAAA"));   // 20261015 ZJH 别的进程写的（不经本进程的版本库：写序号不动）
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 1);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("AAAA"));
    // 20261015 ZJH 同一个时钟跳内又被写一次：大小相同、修改时间拨成一模一样
    const QDateTime dtStamp = QFileInfo(strPath).lastModified();
    writeRaw(strPath, rawManifest("BBBB"));
    setMtime(strPath, dtStamp);
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 2);   // 20261015 ZJH 上次记下时戳太新（不可信）：照读
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("BBBB"));
    // 20261015 ZJH 放老了：读一次之后就可信、再读命中
    setMtime(strPath, QDateTime::currentDateTimeUtc().addSecs(-120));
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 3);
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 3);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("BBBB"));
}

TEST_CASE("Q12c-T3 manifest cache: someone else's rewrite of a trusted manifest is seen by its modification time alone and by its size alone") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    const QDateTime dtTwoMinAgo = QDateTime::currentDateTimeUtc().addSecs(-120);   // 20261015 ZJH 老时刻（可信）
    writeRaw(strPath, rawManifest("AAAA"));
    setMtime(strPath, dtTwoMinAgo);
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    REQUIRE(cache.parseCount() == 1);   // 20261015 ZJH 前提：可信、命中
    // 20261015 ZJH ① 别人写了等长的新内容、修改时间是另一个老时刻：只有修改时间变了 → 重读
    writeRaw(strPath, rawManifest("BBBB"));
    setMtime(strPath, QDateTime::currentDateTimeUtc().addSecs(-60));
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 2);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("BBBB"));
    // 20261015 ZJH ② 别人写了不等长的新内容、修改时间拨回同一个老时刻：只有大小变了 → 重读
    const QDateTime dtNow = QFileInfo(strPath).lastModified();   // 20261015 ZJH 上一次记下的修改时间
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));   // 20261015 ZJH 先确认这一份已可信（命中）
    REQUIRE(cache.parseCount() == 2);
    writeRaw(strPath, rawManifest("CCCCCC"));
    setMtime(strPath, dtNow);
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    CHECK(cache.parseCount() == 3);
    CHECK(last.value(QStringLiteral("summary")).toString() == QStringLiteral("CCCCCC"));
}

TEST_CASE("Q12c-T3 manifest cache: a failed read is never trusted, so a manifest that could not be opened recovers on the next round") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    QString strErr;
    TemplateVersion v;
    v.params = readEntryModel(sol, svcReg(), eA);
    REQUIRE(store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr));
    setMtime(strPath, QDateTime::currentDateTimeUtc().addSecs(-120));   // 20261015 ZJH 老文件：戳可信
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    // 20261015 ZJH 别的程序（杀毒 / 备份）不共享地独占着这份清单：戳照样取得到，打不开
    HANDLE hHold = CreateFileW(reinterpret_cast<LPCWSTR>(strPath.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(hHold != INVALID_HANDLE_VALUE);
    QString strErr1;
    CHECK_FALSE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr1));
    CHECK_FALSE(strErr1.isEmpty());
    CloseHandle(hHold);   // 20261015 ZJH 放开
    QString strErr2;
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr2));   // 20261015 ZJH 下一轮照读：好了
    CHECK(vec.size() == 1);
    CHECK(strErr2.isEmpty());
    CHECK(cache.parseCount() == 2);
}

TEST_CASE("Q12c-T3 manifest cache: a corrupt manifest keeps failing with its reason (re-read each round), a deleted one reads as empty, and entries gone from the solution are dropped") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A"), QStringLiteral("D")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    writeRaw(strPath, "{not json");
    setMtime(strPath, QDateTime::currentDateTimeUtc().addSecs(-120));
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    QString strErr1;
    QString strErr2;
    CHECK_FALSE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr1));
    CHECK_FALSE(strErr1.isEmpty());
    CHECK_FALSE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr2));   // 20261015 ZJH 读失败不信：照读，照样交回假与原因
    CHECK(strErr2 == strErr1);
    CHECK(cache.parseCount() == 2);
    // 20261015 ZJH 删掉：不在 = 空表、返回真
    REQUIRE(QFile::remove(strPath));
    QString strErr3;
    CHECK(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr3));
    CHECK(vec.isEmpty());
    CHECK(cache.parseCount() == 3);
    // 20261015 ZJH 一轮读完丢掉方案里已经没有的条目：两条 → 删掉 D → 一条
    TemplateManifestCache cache2;
    templateStatusRead(templateStatusSnapshot(sol, svcReg(), tmp.path(), -1), &cache2);
    CHECK(cache2.size() == 2);
    const Solution solOnlyA = svcSolution({QStringLiteral("A")});
    templateStatusRead(templateStatusSnapshot(solOnlyA, svcReg(), tmp.path(), -1), &cache2);
    CHECK(cache2.size() == 1);
}

TEST_CASE("Q12c-T3 manifest cache: after kMaxHits hits in a row the manifest is read again anyway") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QString strPath = store.manifestPath(eA.strStation, eA.fileKey());
    writeRaw(strPath, rawManifest("AAAA"));
    setMtime(strPath, QDateTime::currentDateTimeUtc().addSecs(-120));   // 20261015 ZJH 老文件：可信
    TemplateManifestCache cache;
    QVector<TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));   // 20261015 ZJH 记下（解析 1 次）
    for (int i = 0; i < TemplateManifestCache::kMaxHits; ++i) {   // 20261015 ZJH 连续命中 kMaxHits 次：都不解析
        REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));
    }
    CHECK(cache.parseCount() == 1);
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));   // 20261015 ZJH 下一次：强制重读（SMB 属性缓存 / 时钟偏差兜底）
    CHECK(cache.parseCount() == 2);
    REQUIRE(cache.load(store, eA.strStation, eA.fileKey(), &vec, &last, &strErr));   // 20261015 ZJH 重读之后重新数：又命中
    CHECK(cache.parseCount() == 2);
}

TEST_CASE("Q12c-T3 template status service: requests in the same turn merge into one read whose snapshot is taken on the next turn") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    QString strTag = QStringLiteral("before");   // 20261015 ZJH 「方案」的状态：拍快照时写进显示文字
    TemplateStatusService svc([&sol, &strTag, strRecipes] {
        TemplateStatusSnapshot s = templateStatusSnapshot(sol, svcReg(), strRecipes, -1);
        if (!s.vecItems.isEmpty()) s.vecItems[0].row.strLabel = strTag;
        return s;
    });
    for (int i = 0; i < 5; ++i) svc.request();   // 20261015 ZJH 同一拍来五次（参数写了、训练结束……）
    CHECK(svc.dispatchedReads() == 0);           // 20261015 ZJH 这一拍不发
    CHECK_FALSE(svc.idle());                     // 20261015 ZJH 有等发的
    strTag = QStringLiteral("after");            // 20261015 ZJH 同一拍里方案又变了（登记版本在通知之后）
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.dispatchedReads() == 1);           // 20261015 ZJH 并成一次
    REQUIRE(svc.rows().size() == 1);
    CHECK(svc.rows().at(0).strLabel == QStringLiteral("after"));   // 20261015 ZJH 快照拍在这一拍之后（评审 A-M2：不会闪「未登记」）
}

TEST_CASE("Q12c-T3 template status service: requests during a slow read coalesce into exactly one follow-up read that takes a fresh snapshot") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    int nSnaps = 0;   // 20261015 ZJH 拍了几次快照（第几次写进行的显示文字，认得出结果出自哪一次）
    TemplateStatusService svc([&sol, &nSnaps, strRecipes] {
        TemplateStatusSnapshot s = templateStatusSnapshot(sol, svcReg(), strRecipes, -1);
        ++nSnaps;
        if (!s.vecItems.isEmpty()) s.vecItems[0].row.strLabel = QStringLiteral("snap%1").arg(nSnaps);
        return s;
    });
    int nReady = 0;   // 20261015 ZJH 收到几次 rowsReady
    QObject::connect(&svc, &TemplateStatusService::rowsReady, [&nReady] { ++nReady; });
    svc.setReadDelayForTest(300);
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.reading(); }, 3000));   // 20261015 ZJH 下一拍发出去了
    for (int i = 0; i < 5; ++i) {   // 20261015 ZJH 在读期间又来五次（分在不同的拍里）
        svc.request();
        QCoreApplication::processEvents();
    }
    CHECK(svc.dispatchedReads() == 1);
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.dispatchedReads() == 2);   // 20261015 ZJH 一次在读 + 补读一次（不是六次）
    CHECK(svc.completedReads() == 2);
    CHECK(svc.droppedReads() == 0);
    CHECK(nReady == 2);
    CHECK(nSnaps == 2);                  // 20261015 ZJH 补读时才拍快照
    REQUIRE(svc.rows().size() == 1);
    CHECK(svc.rows().at(0).strLabel == QStringLiteral("snap2"));   // 20261015 ZJH 手上是补读那一次（最新的）
}

TEST_CASE("Q12c-T3 template status service: invalidate drops the in-flight result of the old snapshot and re-reads, while a plain request never drops one") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    QString strTag = QStringLiteral("old");   // 20261015 ZJH 「方案」的版本：拍快照时写进显示文字
    TemplateStatusService svc([&sol, &strTag, strRecipes] {
        TemplateStatusSnapshot s = templateStatusSnapshot(sol, svcReg(), strRecipes, -1);
        if (!s.vecItems.isEmpty()) s.vecItems[0].row.strLabel = strTag;
        return s;
    });
    QStringList lstSeen;   // 20261015 ZJH 每次 rowsReady 时手上那份的显示文字
    QObject::connect(&svc, &TemplateStatusService::rowsReady, [&svc, &lstSeen] { lstSeen << (svc.rows().isEmpty() ? QString() : svc.rows().at(0).strLabel); });
    svc.setReadDelayForTest(300);
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.reading(); }, 3000));   // 20261015 ZJH 旧方案的快照在读
    strTag = QStringLiteral("new");   // 20261015 ZJH 换型
    svc.invalidate();
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.droppedReads() == 1);    // 20261015 ZJH 旧的那次到了也丢
    CHECK(svc.completedReads() == 1);
    CHECK(lstSeen == QStringList{QStringLiteral("new")});   // 20261015 ZJH 面板从没见过旧方案的行
    // 20261015 ZJH 普通请求：在读那次照交、再补读一次，一次都不丢
    strTag = QStringLiteral("newer");
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.reading(); }, 3000));
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.droppedReads() == 1);
    CHECK(svc.completedReads() == 3);
    CHECK(lstSeen.size() == 3);
    CHECK(lstSeen.last() == QStringLiteral("newer"));
    // 20261015 ZJH 空着时作废：直接读新的（没有可丢的）
    strTag = QStringLiteral("idle");
    svc.invalidate();
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.droppedReads() == 1);
    CHECK(lstSeen.last() == QStringLiteral("idle"));
}

TEST_CASE("Q12c-T3 template status service: a slow read does not hold the UI thread, nothing is shown until it arrives, and it is reported as slow past the threshold") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    svcReg();   // 20261015 ZJH Q12c 评审 B-M5：先把插件装好（第一次拍快照会装插件，不算进界面线程的计时）
    TemplateStatusService svc([&sol, strRecipes] { return templateStatusSnapshot(sol, svcReg(), strRecipes, -1); });
    int nSlow = 0;   // 20261015 ZJH 收到几次「读得慢」
    QObject::connect(&svc, &TemplateStatusService::readSlow, [&nSlow] { ++nSlow; });
    svc.setReadDelayForTest(1000);
    svc.setSlowReadMsForTest(300);   // 20261015 ZJH 门限压到 300 ms（缺省 15 s）
    QElapsedTimer t;
    t.start();
    svc.request();
    CHECK(t.elapsed() < 100);   // 20261015 ZJH 界面线程上什么都没做（下一拍才拍快照）
    pumpFor(150);
    CHECK(svc.reading());       // 20261015 ZJH 在读，事件循环照转
    CHECK_FALSE(svc.isReadSlow());
    CHECK(nSlow == 0);
    CHECK_FALSE(svc.hasRows());
    REQUIRE(pumpUntil([&nSlow] { return nSlow == 1; }, 3000));   // 20261015 ZJH 过了门限：说一次
    CHECK(svc.isReadSlow());
    CHECK(svc.readingForMs() >= 250);   // 20261015 ZJH 粗定时器可能早到几毫秒（Qt 缺省 CoarseTimer 允许 5%）：留余量
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.hasRows());
    CHECK_FALSE(svc.isReadSlow());   // 20261015 ZJH 回来了：不再慢
    CHECK(svc.readingForMs() == 0);
    CHECK(nSlow == 1);
    REQUIRE(svc.rows().size() == 1);
    CHECK(svc.rows().at(0).strVersion == QStringLiteral("未登记"));
}

TEST_CASE("Q12c-T3 template status service: a read that throws clears the in-flight state and the next request reads again") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    TemplateStatusService svc([&sol, strRecipes] { return templateStatusSnapshot(sol, svcReg(), strRecipes, -1); });
    svc.setReadThrowForTest(true);
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK_FALSE(svc.reading());   // 20261015 ZJH 没卡在「在读」
    CHECK(svc.droppedReads() == 1);
    CHECK_FALSE(svc.hasRows());
    svc.setReadThrowForTest(false);
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));
    CHECK(svc.hasRows());
    CHECK(svc.completedReads() == 1);
}

TEST_CASE("Q12c-T3 template status service: the snapshot source cleared while a read is owed neither crashes nor reads again") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    TemplateStatusService svc([&sol, strRecipes] { return templateStatusSnapshot(sol, svcReg(), strRecipes, -1); });
    svc.setReadDelayForTest(300);
    svc.request();
    REQUIRE(pumpUntil([&svc] { return svc.reading(); }, 3000));   // 20261015 ZJH 在读
    svc.request();
    pumpFor(50);   // 20261015 ZJH 下一拍：记成欠一次
    svc.setSnapshotFn(TemplateStatusService::SnapshotFn());   // 20261015 ZJH 来源没了（作废在读的那次）
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 5000));   // 20261015 ZJH 评审 B-M10：欠的那次不发、不崩
    CHECK(svc.dispatchedReads() == 1);
    CHECK(svc.droppedReads() == 1);   // 20261015 ZJH 在读那次被作废
}

TEST_CASE("Q12c-T3 template status service: appends on the UI thread never fail while the service keeps reading the same manifest, and the last version shows") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    TemplateVersionStore store(strRecipes, assetPrefixOf(sol));
    const TemplateEntry eA = svcEntry(sol, QStringLiteral("A"));
    const QVariantMap model = readEntryModel(sol, svcReg(), eA);
    TemplateStatusService svc([&sol, strRecipes] { return templateStatusSnapshot(sol, svcReg(), strRecipes, -1); });
    int nFails = 0;          // 20261015 ZJH 追加失败次数
    QString strFirstErr;     // 20261015 ZJH 第一次失败的原因
    for (int i = 0; i < 100; ++i) {   // 20261015 ZJH 一边追加、一边叫服务读（读在后台线程，与追加撞同一份清单）
        TemplateVersion v;
        v.params = model;
        QString strErr;
        if (!store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr)) {
            ++nFails;
            if (strFirstErr.isEmpty()) strFirstErr = strErr;
        }
        svc.request();
        QCoreApplication::processEvents();
    }
    CHECK_MESSAGE(nFails == 0, strFirstErr.toStdString());
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 10000));
    svc.request();   // 20261015 ZJH 追加全写完之后再读一份
    REQUIRE(pumpUntil([&svc] { return svc.idle(); }, 10000));
    REQUIRE(svc.rows().size() == 1);
    CHECK(svc.rows().at(0).strVersion == QStringLiteral("v100"));   // 20261015 ZJH 建模键都相同：线上 = 最新一版
}

TEST_CASE("Q12c-T3 template status service: destroying it while a read is in flight returns promptly and the late result is never delivered") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = svcSolution({QStringLiteral("A")});
    const QString strRecipes = tmp.path();
    auto* pSvc = new TemplateStatusService([&sol, strRecipes] { return templateStatusSnapshot(sol, svcReg(), strRecipes, -1); });
    auto pReady = std::make_shared<int>(0);   // 20261015 ZJH 收到几次 rowsReady（服务删了之后也能读）
    QObject::connect(pSvc, &TemplateStatusService::rowsReady, [pReady] { ++*pReady; });
    pSvc->setReadDelayForTest(3000);
    pSvc->request();
    REQUIRE(pumpUntil([pSvc] { return pSvc->reading(); }, 3000));
    QElapsedTimer t;
    t.start();
    delete pSvc;   // 20261015 ZJH 在读时析构：取消标志让慢读按片收手
    CHECK(t.elapsed() < 1000);
    pumpFor(300);
    CHECK(*pReady == 0);   // 20261015 ZJH 没投给已经没了的服务
}

TEST_CASE("Q12c-T3 background io: work runs off the UI thread, its done step runs on the UI thread, and a throwing work reaches the failed step") {
    BackgroundIo io(QStringLiteral("test"));
    const std::thread::id idMain = std::this_thread::get_id();   // 20261015 ZJH 界面线程（本用例的主线程）
    auto pWorkId = std::make_shared<std::thread::id>();          // 20261015 ZJH 活跑在哪条线程
    auto pDoneId = std::make_shared<std::thread::id>();          // 20261015 ZJH 收尾跑在哪条线程
    io.post([pWorkId, pDoneId](const std::atomic_bool&) -> BackgroundIo::Done {
        *pWorkId = std::this_thread::get_id();
        return [pDoneId] { *pDoneId = std::this_thread::get_id(); };
    });
    REQUIRE(pumpUntil([&io] { return io.idle(); }, 5000));
    CHECK(*pWorkId != idMain);
    CHECK(*pDoneId == idMain);
    auto pWhy = std::make_shared<QString>();   // 20261015 ZJH 出错收尾收到的说明
    io.post([](const std::atomic_bool&) -> BackgroundIo::Done { throw std::runtime_error("boom"); },
            [pWhy](const QString& strWhy) { *pWhy = strWhy; });
    REQUIRE(pumpUntil([&io] { return io.idle(); }, 5000));
    CHECK(pWhy->contains(QStringLiteral("boom")));
    // 20261015 ZJH 抛过之后线程还活着：下一件照跑
    auto pRan = std::make_shared<bool>(false);
    io.post([pRan](const std::atomic_bool&) -> BackgroundIo::Done { return [pRan] { *pRan = true; }; });
    REQUIRE(pumpUntil([&io] { return io.idle(); }, 5000));
    CHECK(*pRan);
}

TEST_CASE("Q12c-T3 background io: a done step already queued on the UI thread before shutdown never runs after it") {
    auto pWorkDone = std::make_shared<std::atomic_bool>(false);   // 20261015 ZJH 活做完了
    auto pDoneRan = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 收尾跑过（不该）
    {
        BackgroundIo io(QStringLiteral("queued"));
        io.post([pWorkDone, pDoneRan](const std::atomic_bool&) -> BackgroundIo::Done {
            pWorkDone->store(true);
            return [pDoneRan] { pDoneRan->store(true); };
        });
        QElapsedTimer t;   // 20261015 ZJH 不推事件循环：等活做完、收尾排进界面线程的队列
        t.start();
        while (!pWorkDone->load() && t.elapsed() < 3000) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        REQUIRE(pWorkDone->load());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));   // 20261015 ZJH 活交回之后的投递也走完
        io.shutdown();   // 20261015 ZJH 宿主析构：关信箱
        CHECK_FALSE(io.detached());
    }
    pumpFor(200);   // 20261015 ZJH 排着的收尾这才派发：信箱关了，不跑
    CHECK_FALSE(pDoneRan->load());
}

TEST_CASE("Q12c-T3 background io: shutdown gives up on a stuck work within its bound, never runs that work's done step, and the thread still finishes on its own") {
    auto pStarted = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 卡住的活开始了
    auto pRelease = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 放行卡住的活
    auto pFinished = std::make_shared<std::atomic_bool>(false);   // 20261015 ZJH 卡住的活做完了
    auto pDoneRan = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 它的收尾跑过（不该）
    auto pQueuedRan = std::make_shared<std::atomic_bool>(false);  // 20261015 ZJH 排在后面的那件跑过（不该）
    {
        BackgroundIo io(QStringLiteral("stuck"));
        // 20261015 ZJH 卡住且不理取消（模拟网络盘上一次读卡死）
        io.post([pStarted, pRelease, pFinished, pDoneRan](const std::atomic_bool&) -> BackgroundIo::Done {
            pStarted->store(true);
            while (!pRelease->load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            pFinished->store(true);
            return [pDoneRan] { pDoneRan->store(true); };
        });
        io.post([pQueuedRan](const std::atomic_bool&) -> BackgroundIo::Done {   // 20261015 ZJH 排在后面、还没开始的那件
            pQueuedRan->store(true);
            return BackgroundIo::Done();
        });
        REQUIRE(pumpUntil([&pStarted] { return pStarted->load(); }, 3000));
        QElapsedTimer t;
        t.start();
        io.shutdown(200);
        CHECK(t.elapsed() < 1000);   // 20261015 ZJH 限时放手，不陪着卡
        CHECK(io.detached());
        io.post([](const std::atomic_bool&) -> BackgroundIo::Done { return BackgroundIo::Done(); });   // 20261015 ZJH 停了之后再排：丢掉，不崩
    }   // 20261015 ZJH 析构：已停过，空操作
    pRelease->store(true);   // 20261015 ZJH 卡住的那件回来了
    REQUIRE(pumpUntil([&pFinished] { return pFinished->load(); }, 3000));
    pumpFor(200);
    CHECK_FALSE(pDoneRan->load());     // 20261015 ZJH 它的收尾不投（宿主早没了）
    CHECK_FALSE(pQueuedRan->load());   // 20261015 ZJH 没开始的那件不跑
}

TEST_CASE("Q12c-T3 background io: going out of scope with a stuck work waits no longer than kStopWaitMs and never runs that work's done step") {
    auto pStarted = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 卡住的活开始了
    auto pRelease = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 放行
    auto pFinished = std::make_shared<std::atomic_bool>(false);   // 20261015 ZJH 做完了
    auto pDoneRan = std::make_shared<std::atomic_bool>(false);    // 20261015 ZJH 收尾跑过（不该）
    qint64 nDtorMs = 0;   // 20261015 ZJH 析构用了多久
    {
        auto pIo = std::make_unique<BackgroundIo>(QStringLiteral("scope"));
        pIo->post([pStarted, pRelease, pFinished, pDoneRan](const std::atomic_bool&) -> BackgroundIo::Done {   // 20261015 ZJH 卡住且不理取消
            pStarted->store(true);
            while (!pRelease->load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            pFinished->store(true);
            return [pDoneRan] { pDoneRan->store(true); };
        });
        REQUIRE(pumpUntil([&pStarted] { return pStarted->load(); }, 3000));
        QElapsedTimer t;
        t.start();
        pIo.reset();   // 20261015 ZJH 评审 B-M1：析构走缺省的限时（不显式 shutdown）
        nDtorMs = t.elapsed();
    }
    CHECK(nDtorMs >= BackgroundIo::kStopWaitMs - 100);   // 20261015 ZJH 等了限时那么久
    CHECK(nDtorMs < BackgroundIo::kStopWaitMs + 1000);   // 20261015 ZJH 没有陪着卡
    pRelease->store(true);
    REQUIRE(pumpUntil([&pFinished] { return pFinished->load(); }, 3000));
    pumpFor(200);
    CHECK_FALSE(pDoneRan->load());   // 20261015 ZJH 收尾不投
}
