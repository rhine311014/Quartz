// 20261112 ZJH 走查 D（单模板节点加第二份模板后，原模板的版本记录看不见）的纯逻辑用例：
//   · 版本表的改动（applyConvertForward / Back）：旧版本标「单模板时期」、登记一版作为线上版本、回测绑定改绑、撤销时逐字还原、转换之后做的版本标多模板时期；
//   · 访问层的回退拒绝（versionRevertRefusal）：带时期标记的版本撤回不回去；
//   · 版本库迁移（moveEntryEdited）：整步要么成要么不动——目标已存在 / 改表失败 / 旧清单删不掉都不留半截；没有旧清单且改完也没内容不造空清单；
//   · 迁移一次（convertVersionsMove）：目标位置遗留的清单先收走、失败放回、对头一步放回；
//   · 时期标记的存取：空不写键，老清单逐字不变。
// 界面主线（点「新增模板」→ 线上版本 / 撤销 / 重做）在 TestTemplateExtrasUi 的 tpxconvert 场景里。
#include <doctest/doctest.h>
#include "TemplateAccess.h"
#include "TemplateConvert.h"
#include "TemplateEntries.h"
#include "TemplateVersions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

// 20261112 ZJH 一条建模键快照（单模板：整套里取几个有代表性的键；清单里的一份只有 refImage / modelRoi / maskFile / clutterFile）
QVariantMap singleParams(const QString& strRef) {
    return QVariantMap{{QStringLiteral("refImage"), strRef}, {QStringLiteral("modelFile"), QString()},
                       {QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 120.0}}},
                       {QStringLiteral("numLevels"), 4}};
}
QVariantMap slotParams(const QString& strRef) {
    return QVariantMap{{QStringLiteral("refImage"), strRef}, {QStringLiteral("maskFile"), QString()}, {QStringLiteral("clutterFile"), QString()},
                       {QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 120.0}}}};
}
// 20261112 ZJH 一个版本
qv::TemplateVersion mkVersion(int nVer, const QString& strKind, const QVariantMap& params, const QString& strNote = QString()) {
    qv::TemplateVersion v;
    v.nVersion = nVer;
    v.nTimeMs = 1000 + nVer;
    v.strUser = QStringLiteral("u");
    v.strNote = strNote.isEmpty() ? QStringLiteral("note%1").arg(nVer) : strNote;
    v.strKind = strKind;
    v.params = params;
    v.files = {qv::TemplateFileRef{params.value(QStringLiteral("refImage")).toString(), QStringLiteral("md5-%1").arg(nVer)}};
    return v;
}
// 20261112 ZJH 转换前的一份版本表：v1 原有、v2 / v3 训练；线上 = v3（建模键 = singleParams("r3.png")）；最近一次回测绑着 v3
void fixtureBefore(QVector<qv::TemplateVersion>* pVec, QJsonObject* pLast) {
    pVec->clear();
    pVec->push_back(mkVersion(1, QStringLiteral("legacy"), singleParams(QStringLiteral("r1.png"))));
    pVec->push_back(mkVersion(2, QStringLiteral("train"), singleParams(QStringLiteral("r2.png"))));
    qv::TemplateVersion v3 = mkVersion(3, QStringLiteral("train"), singleParams(QStringLiteral("r3.png")));
    v3.backtest = QJsonObject{{QStringLiteral("pass"), true}, {QStringLiteral("version"), 3}, {QStringLiteral("summary"), QStringLiteral("ok")}};
    pVec->push_back(v3);
    *pLast = v3.backtest;
}
ConvertAuto autoFor(bool bRegister) {
    ConvertAuto a;
    a.bRegister = bRegister;
    a.strUser = QStringLiteral("convert-user");
    a.nTimeMs = 5000;
    a.strNote = QStringLiteral("转为多模板时自动登记");
    a.paramsBefore = singleParams(QStringLiteral("r3.png"));
    a.params = slotParams(QStringLiteral("r3.png"));
    a.files = {qv::TemplateFileRef{QStringLiteral("r3.png"), QStringLiteral("md5-3")}};
    return a;
}
// 20261112 ZJH 版本表整体序列化成串（逐字比较「内容与转换前一致」）
QByteArray dumpAll(const QVector<qv::TemplateVersion>& vec, const QJsonObject& last) {
    QJsonArray arr;
    for (const qv::TemplateVersion& v : vec) arr.push_back(v.toJson());
    return QJsonDocument(QJsonObject{{QStringLiteral("versions"), arr}, {QStringLiteral("last"), last}}).toJson(QJsonDocument::Compact);
}
const QString kSt = QStringLiteral("工位");

TemplateEntry singleEntry() {
    TemplateEntry e;
    e.strStation = kSt;
    e.strNode = QStringLiteral("节点");
    e.strToolType = QStringLiteral("ShapeMatch");
    e.eKind = TrainKind::Template;
    return e;
}
TemplateEntry slotEntry(const QString& strName) {
    TemplateEntry e = singleEntry();
    e.nTemplate = 0;
    e.strTemplate = strName;
    return e;
}

}   // namespace

TEST_CASE("walkfix3 D applyConvertForward: old versions are marked single-era, one version is registered as the online one, the last backtest follows it; applyConvertBack restores the table byte for byte") {
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    const QByteArray baOrig = dumpAll(vec, last);
    ConvertTrace trace;
    REQUIRE(applyConvertForward(&vec, &last, autoFor(true), &trace));
    REQUIRE(vec.size() == 4);
    for (int i = 0; i < 3; ++i) CHECK(vec[i].strEra == eraSingleTag());   // 20261112 ZJH 旧版本：单模板时期
    CHECK(vec[3].strEra.isEmpty());                                       // 20261112 ZJH 登记的这一版：与第 0 份同一时期
    CHECK(vec[3].nVersion == 4);
    CHECK(vec[3].strKind == convertKindTag());
    CHECK(vec[3].strUser == QStringLiteral("convert-user"));
    CHECK(vec[3].strNote.contains(QStringLiteral("自动登记")));
    CHECK(trace.nAutoVersion == 4);
    CHECK(trace.nOldOnline == 3);
    // ---- 登记的那一版与「第 0 份此刻的建模键」逐键相同：线上版本就是它（不再显示未登记）----
    CHECK(qv::onlineVersion(vec, slotParams(QStringLiteral("r3.png"))) == 4);
    // ---- 回测跟着走：最近一次回测改绑到登记的那一版，那一版也带着它 ----
    CHECK(last.value(QStringLiteral("version")).toInt() == 4);
    CHECK(vec[3].backtest.value(QStringLiteral("version")).toInt() == 4);
    CHECK(vec[3].backtest.value(QStringLiteral("pass")).toBool());
    // ---- 撤销：逐字还原 ----
    REQUIRE(applyConvertBack(&vec, &last, trace));
    CHECK(dumpAll(vec, last) == baOrig);
}

TEST_CASE("walkfix3 D applyConvertForward: an untrained original (nothing to register) only gets its old versions marked; a last backtest bound to another version is left alone; back restores") {
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    last.insert(QStringLiteral("version"), 2);   // 20261112 ZJH 回测绑着旧的 v2（不是转换前线上那一版）
    const QByteArray baOrig = dumpAll(vec, last);
    ConvertTrace trace;
    REQUIRE(applyConvertForward(&vec, &last, autoFor(false), &trace));
    CHECK(vec.size() == 3);                       // 20261112 ZJH 不造版本
    CHECK(trace.nAutoVersion == 0);
    CHECK(last.value(QStringLiteral("version")).toInt() == 2);
    for (const qv::TemplateVersion& v : vec) CHECK(v.strEra == eraSingleTag());
    REQUIRE(applyConvertBack(&vec, &last, trace));
    CHECK(dumpAll(vec, last) == baOrig);
    // ---- 登记了、但回测绑的不是转换前线上那一版：回测不改绑 ----
    REQUIRE(applyConvertForward(&vec, &last, autoFor(true), &trace));
    CHECK(last.value(QStringLiteral("version")).toInt() == 2);
    CHECK(vec.last().backtest.isEmpty());
    REQUIRE(applyConvertBack(&vec, &last, trace));
    CHECK(dumpAll(vec, last) == baOrig);
}

TEST_CASE("walkfix3 D convert / undo / redo with versions made after the conversion: they are marked multi-era on undo (kept, not revertible) and the marks are cleared again on redo") {
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    ConvertTrace trace;
    REQUIRE(applyConvertForward(&vec, &last, autoFor(true), &trace));
    vec.push_back(mkVersion(5, QStringLiteral("train"), slotParams(QStringLiteral("r5.png"))));   // 20261112 ZJH 转换之后在多模板里又训练出一版（没有标记）
    REQUIRE(applyConvertBack(&vec, &last, trace));
    REQUIRE(vec.size() == 4);   // 20261112 ZJH 自动登记的去掉了，转换后做的留着
    CHECK(vec[0].strEra.isEmpty());
    CHECK(vec[3].nVersion == 5);
    CHECK(vec[3].strEra == eraMultiTag());
    // ---- 重做（同一份记录）：多模板时期的标记清掉，旧版本再标单模板时期，登记的那一版沿用原来的号（4）、排在转换之后做的 v5 前面 ----
    REQUIRE(applyConvertForward(&vec, &last, autoFor(true), &trace));
    REQUIRE(vec.size() == 5);
    CHECK(vec[3].nVersion == 4);
    CHECK(vec[3].strKind == convertKindTag());
    CHECK(vec[4].nVersion == 5);
    CHECK(vec[4].strEra.isEmpty());
    CHECK(vec[0].strEra == eraSingleTag());
    CHECK(trace.nAutoVersion == 4);
    // ---- 号被占了（撤销之后别处又训练出了 v4）：不沿用，取最大号 + 1 ----
    REQUIRE(applyConvertBack(&vec, &last, trace));
    vec.push_back(mkVersion(4, QStringLiteral("train"), singleParams(QStringLiteral("r4.png"))));
    ConvertTrace traceFresh = trace;
    REQUIRE(applyConvertForward(&vec, &last, autoFor(true), &traceFresh));
    CHECK(traceFresh.nAutoVersion == 6);
}

TEST_CASE("walkfix3 D versionRevertRefusal: era-marked versions are refused with a reason, unmarked ones are not (the access layer's gate, not only a greyed button)") {
    qv::TemplateVersion v = mkVersion(1, QStringLiteral("train"), singleParams(QStringLiteral("r.png")));
    CHECK(versionRevertRefusal(v).isEmpty());
    v.strEra = eraSingleTag();
    CHECK(versionRevertRefusal(v).contains(QStringLiteral("单模板时期")));
    v.strEra = eraMultiTag();
    CHECK(versionRevertRefusal(v).contains(QStringLiteral("多模板时期")));
    CHECK(eraLabelOf(eraSingleTag()) == QStringLiteral("单模板时期"));
    CHECK(eraLabelOf(QString()).isEmpty());
}

TEST_CASE("walkfix3 D TemplateVersion era is stored only when set: an old manifest line (no era key) round-trips byte for byte, a marked one keeps its mark") {
    qv::TemplateVersion v = mkVersion(1, QStringLiteral("train"), singleParams(QStringLiteral("r.png")));
    CHECK_FALSE(v.toJson().contains(QStringLiteral("era")));
    qv::TemplateVersion back;
    QString strErr;
    REQUIRE(qv::TemplateVersion::fromJson(v.toJson(), &back, &strErr));
    CHECK(back.strEra.isEmpty());
    v.strEra = eraSingleTag();
    REQUIRE(qv::TemplateVersion::fromJson(v.toJson(), &back, &strErr));
    CHECK(back.strEra == eraSingleTag());
}

TEST_CASE("walkfix3 D moveEntryEdited: moves + edits as a whole; no old manifest and nothing to write makes no empty manifest; a taken target / a failing edit leave everything untouched; the same file is rewritten in place") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    // ---- 造一份旧清单（用 append 写，条目键 = 工位/节点）----
    for (qv::TemplateVersion v : vec) { QString strErr; REQUIRE(store.append(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), &v, &strErr)); }
    QString strErr;
    REQUIRE(store.setLastBacktest(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), last, &strErr));
    const QString strOld = store.manifestPath(kSt, QStringLiteral("节点"));
    const QString strNew = store.manifestPath(kSt, QStringLiteral("节点#模板"));
    REQUIRE(QFile::exists(strOld));
    QFile fOld(strOld);
    REQUIRE(fOld.open(QIODevice::ReadOnly));
    const QByteArray baOld = fOld.readAll();
    fOld.close();
    // ---- 改表失败：什么都不动 ----
    CHECK_FALSE(store.moveEntryEdited(kSt, QStringLiteral("节点"), QStringLiteral("节点#模板"), QStringLiteral("工位/节点#模板"), false,
                                      [](QVector<qv::TemplateVersion>*, QJsonObject*, QString* pErr) { if (pErr) *pErr = QStringLiteral("edit failed"); return false; }, &strErr));
    CHECK(strErr == QStringLiteral("edit failed"));
    CHECK(QFile::exists(strOld));
    CHECK_FALSE(QFile::exists(strNew));
    // ---- 目标位置已有清单：拒绝，旧清单与目标都原样 ----
    REQUIRE(QDir().mkpath(QFileInfo(strNew).absolutePath()));
    { QFile f(strNew); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{\"entry\":\"x\",\"versions\":[]}"); }
    CHECK_FALSE(store.moveEntryEdited(kSt, QStringLiteral("节点"), QStringLiteral("节点#模板"), QStringLiteral("工位/节点#模板"), false, nullptr, &strErr));
    CHECK(QFile::exists(strOld));
    QFile::remove(strNew);
    // ---- 成功：搬过去、条目键改了、旧清单没了、编辑生效 ----
    REQUIRE(store.moveEntryEdited(kSt, QStringLiteral("节点"), QStringLiteral("节点#模板"), QStringLiteral("工位/节点#模板"), false,
                                  [](QVector<qv::TemplateVersion>* pv, QJsonObject*, QString*) { pv->push_back(mkVersion(9, QStringLiteral("convert"), QVariantMap())); return true; }, &strErr));
    CHECK_FALSE(QFile::exists(strOld));
    QVector<qv::TemplateVersion> vecNew;
    QJsonObject lastNew;
    REQUIRE(store.load(kSt, QStringLiteral("节点#模板"), &vecNew, &lastNew, &strErr, QStringLiteral("工位/节点#模板")));   // 20261112 ZJH 带新条目键读：键改对了才读得出
    CHECK(vecNew.size() == 4);
    CHECK(vecNew.last().nVersion == 9);
    CHECK(lastNew.value(QStringLiteral("version")).toInt() == 3);   // 20261112 ZJH 最近一次回测原样搬过去
    // ---- 没有旧清单：不要新造 → 什么都不做；要新造但改完没内容 → 不造空清单；要新造且有内容 → 造 ----
    CHECK(store.moveEntryEdited(kSt, QStringLiteral("没有的"), QStringLiteral("没有的#X"), QStringLiteral("工位/没有的#X"), false, nullptr, &strErr));
    CHECK_FALSE(QFile::exists(store.manifestPath(kSt, QStringLiteral("没有的#X"))));
    CHECK(store.moveEntryEdited(kSt, QStringLiteral("没有的"), QStringLiteral("没有的#X"), QStringLiteral("工位/没有的#X"), true,
                                [](QVector<qv::TemplateVersion>*, QJsonObject*, QString*) { return true; }, &strErr));
    CHECK_FALSE(QFile::exists(store.manifestPath(kSt, QStringLiteral("没有的#X"))));
    CHECK(store.moveEntryEdited(kSt, QStringLiteral("没有的"), QStringLiteral("没有的#X"), QStringLiteral("工位/没有的#X"), true,
                                [](QVector<qv::TemplateVersion>* pv, QJsonObject*, QString*) { pv->push_back(mkVersion(1, QStringLiteral("convert"), QVariantMap())); return true; }, &strErr));
    CHECK(QFile::exists(store.manifestPath(kSt, QStringLiteral("没有的#X"))));
    // ---- 同一个文件（只差大小写，Windows 上）：原地改写条目键与版本表 ----
#ifdef Q_OS_WIN
    qv::TemplateVersion vCase = mkVersion(1, QStringLiteral("train"), QVariantMap());
    REQUIRE(store.append(kSt, QStringLiteral("abc"), QStringLiteral("工位/abc"), &vCase, &strErr));
    CHECK(store.moveEntryEdited(kSt, QStringLiteral("abc"), QStringLiteral("ABC"), QStringLiteral("工位/ABC"), false,
                                [](QVector<qv::TemplateVersion>* pv, QJsonObject*, QString*) { pv->clear(); return true; }, &strErr));
    QVector<qv::TemplateVersion> vecSame;
    CHECK(store.load(kSt, QStringLiteral("ABC"), &vecSame, nullptr, &strErr, QStringLiteral("工位/ABC")));
    CHECK(vecSame.isEmpty());
#endif
}

TEST_CASE("walkfix3 D moveEntryEdited: when the old manifest can not be removed the new one is withdrawn and the call fails as a whole (nothing half done)") {
#ifdef Q_OS_WIN
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    qv::TemplateVersion v = mkVersion(1, QStringLiteral("train"), singleParams(QStringLiteral("r.png")));
    QString strErr;
    REQUIRE(store.append(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), &v, &strErr));
    const QString strOld = store.manifestPath(kSt, QStringLiteral("节点"));
    REQUIRE(QFile::setPermissions(strOld, QFileDevice::ReadOwner));   // 20261112 ZJH 只读：Windows 上 DeleteFile 会被拒
    const bool bMoved = store.moveEntryEdited(kSt, QStringLiteral("节点"), QStringLiteral("节点#模板"), QStringLiteral("工位/节点#模板"), false, nullptr, &strErr);
    QFile::setPermissions(strOld, QFileDevice::ReadOwner | QFileDevice::WriteOwner);   // 20261112 ZJH 先还原权限再断言（临时目录要能清掉）
    CHECK_FALSE(bMoved);
    CHECK(QFile::exists(strOld));
    CHECK_FALSE(QFile::exists(store.manifestPath(kSt, QStringLiteral("节点#模板"))));
    CHECK_FALSE(strErr.isEmpty());
#endif
}

// 20261112 ZJH 遗留修 1：同一资产目录下别的配方还按原名字看这份版本记录（trace.bKeepOld）——转换是复制：原名字下那份逐字不变；
// 撤销把改好的内容写回原名字（覆盖、不把它当遗留清单收走），新名字下那份没了；重做再复制一次
TEST_CASE("leftover1 convertVersionsMove with a shared manifest: forward copies and leaves the old manifest byte for byte, back overwrites the old key without archiving it, redo copies again") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    QString strErr;
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    for (qv::TemplateVersion v : vec) REQUIRE(store.append(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), &v, &strErr));
    REQUIRE(store.setLastBacktest(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), last, &strErr));
    const TemplateEntry eOld = singleEntry();
    const TemplateEntry eNew = slotEntry(QStringLiteral("模板"));
    const QString strOldPath = store.manifestPath(kSt, eOld.fileKey());
    const QString strNewPath = store.manifestPath(kSt, eNew.fileKey());
    const auto fnBytes = [](const QString& strPath) { QFile f(strPath); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const QByteArray baOldOrig = fnBytes(strOldPath);
    REQUIRE_FALSE(baOldOrig.isEmpty());
    QVector<qv::TemplateVersion> vecOrig;
    QJsonObject lastOrig;
    REQUIRE(store.load(kSt, eOld.fileKey(), &vecOrig, &lastOrig, &strErr));
    const QByteArray baOrig = dumpAll(vecOrig, lastOrig);
    int nArchived = 0;   // 腾位回调真收走过几次（原名字下那份不许被收）
    const SlotClearFn fnClear = [&](const TemplateEntry& eAt, QString* pArchived, QString* pWhy) {
        if (QFile::exists(store.manifestPath(eAt.strStation, eAt.fileKey()))) ++nArchived;
        return store.archiveEntry(eAt.strStation, eAt.fileKey(), pWhy, pArchived);
    };
    ConvertTrace trace;
    trace.bKeepOld = true;   // 有别的配方共用
    // ---- 转换：复制 ----
    REQUIRE_MESSAGE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    CHECK(fnBytes(strOldPath) == baOldOrig);   // 原名字下那份逐字不变（别的配方照旧看得到）
    QVector<qv::TemplateVersion> vecNew;
    QJsonObject lastNew;
    REQUIRE(store.load(kSt, eNew.fileKey(), &vecNew, &lastNew, &strErr, eNew.key()));
    CHECK(vecNew.size() == vecOrig.size() + 1);   // 新名字下：原来的版本 + 自动登记的一版
    // ---- 撤销：写回原名字（覆盖），新名字下没了，原名字那份没被当遗留清单收走 ----
    REQUIRE_MESSAGE(convertVersionsMove(store, eNew, eOld, false, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    CHECK_FALSE(QFile::exists(strNewPath));
    CHECK(nArchived == 0);
    QVector<qv::TemplateVersion> vecBack;
    QJsonObject lastBack;
    REQUIRE(store.load(kSt, eOld.fileKey(), &vecBack, &lastBack, &strErr, eOld.key()));
    CHECK(dumpAll(vecBack, lastBack) == baOrig);   // 内容与转换前一致
    // ---- 重做：再复制一次 ----
    REQUIRE_MESSAGE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strOldPath));
    CHECK(QFile::exists(strNewPath));
    CHECK(nArchived == 0);
}

TEST_CASE("walkfix3 D convertVersionsMove: forward / back move the manifest and apply the edits; a leftover at the target is set aside and put back when the step fails or is reversed") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    QString strErr;
    QVector<qv::TemplateVersion> vec;
    QJsonObject last;
    fixtureBefore(&vec, &last);
    for (qv::TemplateVersion v : vec) REQUIRE(store.append(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), &v, &strErr));
    REQUIRE(store.setLastBacktest(kSt, QStringLiteral("节点"), QStringLiteral("工位/节点"), last, &strErr));
    QVector<qv::TemplateVersion> vecOrig;
    QJsonObject lastOrig;
    REQUIRE(store.load(kSt, QStringLiteral("节点"), &vecOrig, &lastOrig, &strErr));
    const QByteArray baOrig = dumpAll(vecOrig, lastOrig);
    const TemplateEntry eOld = singleEntry();
    const TemplateEntry eNew = slotEntry(QStringLiteral("模板"));
    // 20261112 ZJH 目标位置上先放一份「别的模板遗留」的清单；腾位回调把它收成 .orphan
    const QString strLeftover = store.manifestPath(kSt, eNew.fileKey());
    REQUIRE(QDir().mkpath(QFileInfo(strLeftover).absolutePath()));
    { QFile f(strLeftover); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{\"entry\":\"工位/节点#别人\",\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"别人的\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}"); }
    int nClearCalls = 0;
    bool bClearOk = true;
    const SlotClearFn fnClear = [&](const TemplateEntry& eAt, QString* pArchived, QString* pWhy) {
        ++nClearCalls;
        if (!bClearOk) { if (pWhy) *pWhy = QStringLiteral("occupied by a live entry"); return false; }
        return store.archiveEntry(eAt.strStation, eAt.fileKey(), pWhy, pArchived);
    };
    ConvertTrace trace;
    // ---- 腾位被拒：这一步做不了，什么都不动 ----
    bClearOk = false;
    CHECK_FALSE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr));
    CHECK(strErr.contains(QStringLiteral("occupied")));
    CHECK(QFile::exists(store.manifestPath(kSt, eOld.fileKey())));
    CHECK(QFile::exists(strLeftover));
    bClearOk = true;
    // ---- 腾位成了、迁移却失败（旧清单坏了）：收走的遗留清单放回原位，整步不生效 ----
    {
        const QString strOldPath = store.manifestPath(kSt, eOld.fileKey());
        QFile fOldOrig(strOldPath);
        REQUIRE(fOldOrig.open(QIODevice::ReadOnly));
        const QByteArray baOldOrig = fOldOrig.readAll();
        fOldOrig.close();
        { QFile f(strOldPath); REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write("{ not json"); }   // 20261112 ZJH 旧清单写坏
        QFile fLeft(strLeftover);
        REQUIRE(fLeft.open(QIODevice::ReadOnly));
        const QByteArray baLeft = fLeft.readAll();
        fLeft.close();
        CHECK_FALSE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr));
        CHECK(QFile::exists(strLeftover));   // 20261112 ZJH 遗留清单放回了原位（不留在 .orphan 里）
        QFile fLeft2(strLeftover);
        REQUIRE(fLeft2.open(QIODevice::ReadOnly));
        CHECK(fLeft2.readAll() == baLeft);
        fLeft2.close();
        CHECK(trace.strArchivedAtNew.isEmpty());   // 20261112 ZJH 记录不动
        { QFile f(strOldPath); REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(baOldOrig); }   // 20261112 ZJH 旧清单还原，后面接着用
    }
    // ---- 转换：遗留清单收走，旧清单搬过来，版本表改好 ----
    REQUIRE_MESSAGE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    CHECK_FALSE(QFile::exists(store.manifestPath(kSt, eOld.fileKey())));
    CHECK_FALSE(trace.strArchivedAtNew.isEmpty());
    CHECK(QFile::exists(trace.strArchivedAtNew));
    QVector<qv::TemplateVersion> vecNew;
    QJsonObject lastNew;
    REQUIRE(store.load(kSt, eNew.fileKey(), &vecNew, &lastNew, &strErr, eNew.key()));
    CHECK(vecNew.size() == 4);
    CHECK(qv::onlineVersion(vecNew, slotParams(QStringLiteral("r3.png"))) == 4);
    // ---- 撤销：搬回原键、内容与转换前逐字一致；遗留清单放回新位置 ----
    REQUIRE_MESSAGE(convertVersionsMove(store, eNew, eOld, false, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    QVector<qv::TemplateVersion> vecBack;
    QJsonObject lastBack;
    REQUIRE(store.load(kSt, eOld.fileKey(), &vecBack, &lastBack, &strErr, eOld.key()));
    CHECK(dumpAll(vecBack, lastBack) == baOrig);
    CHECK(QFile::exists(strLeftover));                    // 20261112 ZJH 遗留清单放回了它原来的位置
    CHECK(trace.strArchivedAtNew.isEmpty());
    CHECK(QFile::exists(store.manifestPath(kSt, eOld.fileKey())));   // 20261112 ZJH 原键位置上有清单
    // ---- 重做：再迁过去（遗留清单再收走）----
    REQUIRE_MESSAGE(convertVersionsMove(store, eOld, eNew, true, autoFor(true), &trace, fnClear, &strErr), strErr.toStdString());
    CHECK_FALSE(QFile::exists(store.manifestPath(kSt, eOld.fileKey())));
    CHECK(QFile::exists(store.manifestPath(kSt, eNew.fileKey())));
    CHECK_FALSE(trace.strArchivedAtNew.isEmpty());
}
