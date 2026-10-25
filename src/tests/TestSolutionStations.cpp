// 20261023 ZJH P2-a1 新增 / 删除普通（检测）工位（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-1 / P2a-3、§3）。
//
// 为什么非测不可：
//   · 「从零」入口（新建方案的工位表、左栏「＋ 加工位 / 删除」）都落到这两个方法——失败时方案要一个字节不动，否则拒了一半的方案会被存盘；
//   · 删除交回的工位与下标是 P2-b 撤销的底：按原位放回必须等于原方案；
//   · 装配工位的零件（位置 / 记录工位）单独删会让装配工位指着不存在的工位——内核要认得它们，又不能依赖装配库（键名用例对账）。
#include <doctest/doctest.h>
#include "AsmSlots.h"            // 对账：assembly::kRecordOwnerKey
#include "AsmTrunk.h"            // 对账：assembly::kPositionOwnerKey
#include "Logger.h"              // 20261024 ZJH P2-a5：审计收进内存
#include "Solution.h"            // 被测
#include "TriggerStationTool.h"  // kTriggerStationType：触发工位
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QUuid>

#include <memory>

using namespace quartz::vision;

namespace {

// 20261023 ZJH 方案整份的 JSON 文本（逐字节比对用）
QByteArray dump(const Solution& s) { return QJsonDocument(s.toJson()).toJson(QJsonDocument::Compact); }

// 20261023 ZJH 两个检测工位「工位1」（相机 C1）、「工位2」（相机 C2）的方案
Solution twoStations() {
    Solution s = Solution::makeEmpty(QStringLiteral("产线"));
    s.stations << Solution::makeInspectionStation(QStringLiteral("工位1"), {QStringLiteral("C1")})
               << Solution::makeInspectionStation(QStringLiteral("工位2"), {QStringLiteral("C2")});
    s.clearDirty();   // 20261023 ZJH 从干净开始（用例看操作有没有置脏）
    return s;
}

// 20261023 ZJH 名字列表（看顺序）
QStringList names(const Solution& s) { QStringList lst; for (const StationDef& d : s.stations) lst << d.strName; return lst; }

}   // namespace

TEST_CASE("P2-a1 makeInspectionStation: an image source per camera (the first one blank = the first camera, the others name theirs), the cameras, continuous trigger, local") {
    const StationDef d = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("C1")});   // 20261026 ZJH 重名的只算一台
    CHECK(d.strName == QStringLiteral("工位3"));
    CHECK(d.lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("C1")}));
    CHECK(d.trigger == TriggerMode::Continuous);
    CHECK(d.strExecutor == QStringLiteral("local"));
    REQUIRE(d.flow.nodes.size() == 2);   // 20261026 ZJH P2-c4：每台一个（重名的不另建）
    CHECK(d.flow.nodes.first().strType == QStringLiteral("ImageSource"));
    CHECK(d.flow.nodes.first().strName == QStringLiteral("图像源"));
    CHECK(d.flow.nodes.first().params.keys().isEmpty());   // 20261023 ZJH 参数留空 = 规格缺省（相机采集、第一台）
    CHECK(d.flow.nodes.at(1).strName == QStringLiteral("图像源 2"));                                  // 20261026 ZJH 同编辑器去重的写法（带空格）
    CHECK(d.flow.nodes.at(1).strType == QStringLiteral("ImageSource"));                                // 20261026 ZJH 也是图像源
    CHECK(d.flow.nodes.at(1).params.value(QStringLiteral("camera")).toString() == QStringLiteral("C2"));   // 20261026 ZJH 读第二台
    CHECK(Solution::makeInspectionStation(QStringLiteral("工位4"), {QStringLiteral("C1")}).flow.nodes.size() == 1);   // 20261026 ZJH 单相机照旧一个
    // 20261026 ZJH 评审：重名在前、空白名、两头空白、三台——按去过空白、去过重的先后编号（图像源 2、图像源 3）
    const StationDef d3 = Solution::makeInspectionStation(QStringLiteral("工位5"), {QStringLiteral("C1"), QStringLiteral(" C1 "), QString(), QStringLiteral(" C2"), QStringLiteral("C3")});
    REQUIRE(d3.flow.nodes.size() == 3);                                                                     // 20261026 ZJH 三台三个
    CHECK(d3.flow.nodes.at(1).strName == QStringLiteral("图像源 2"));
    CHECK(d3.flow.nodes.at(1).params.value(QStringLiteral("camera")).toString() == QStringLiteral("C2"));   // 20261026 ZJH 去过空白
    CHECK(d3.flow.nodes.at(2).strName == QStringLiteral("图像源 3"));
    CHECK(d3.flow.nodes.at(2).params.value(QStringLiteral("camera")).toString() == QStringLiteral("C3"));
    CHECK_FALSE(isAssemblyStation(d));
}

TEST_CASE("P2-a1 addStation: appended or at an index, name trimmed, dirty; empty / duplicate names and assembly stations refused with the solution untouched") {
    Solution s = twoStations();
    QString strErr;
    SUBCASE("append, trimmed name") {
        REQUIRE_MESSAGE(s.addStation(Solution::makeInspectionStation(QStringLiteral("  终检 "), {QStringLiteral("C3")}), -1, &strErr), strErr.toStdString());
        CHECK(names(s) == QStringList{QStringLiteral("工位1"), QStringLiteral("工位2"), QStringLiteral("终检")});
        CHECK(s.isDirty());
    }
    SUBCASE("insert at an index; an index past the end appends") {
        REQUIRE(s.addStation(Solution::makeInspectionStation(QStringLiteral("中间"), {QStringLiteral("C3")}), 1, &strErr));
        CHECK(names(s) == QStringList{QStringLiteral("工位1"), QStringLiteral("中间"), QStringLiteral("工位2")});
        REQUIRE(s.addStation(Solution::makeInspectionStation(QStringLiteral("最后"), {QStringLiteral("C4")}), 99, &strErr));
        CHECK(names(s).last() == QStringLiteral("最后"));
    }
    SUBCASE("refusals leave the solution byte for byte") {
        const QByteArray before = dump(s);
        CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral("   "), {}), -1, &strErr));
        CHECK(strErr.contains(QStringLiteral("不能为空")));
        CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral("工位1"), {QStringLiteral("C9")}), -1, &strErr));
        CHECK(strErr.contains(QStringLiteral("已有工位「工位1」")));
        CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral(" 工位1 "), {QStringLiteral("C9")}), -1, &strErr));   // 20261023 ZJH 去空白之后撞名
        CHECK(strErr.contains(QStringLiteral("已有工位「工位1」")));
        StationDef asmSt = Solution::makeInspectionStation(QStringLiteral("装配1"), {});
        asmSt.extra.insert(QLatin1String(kAssemblyKey), QJsonObject());   // 20261023 ZJH 装配工位：走装配向导
        CHECK_FALSE(s.addStation(asmSt, -1, &strErr));
        CHECK(strErr.contains(QStringLiteral("新建装配工位")));
        CHECK(dump(s) == before);
        CHECK_FALSE(s.isDirty());
    }
    SUBCASE("a refusal on an already-dirty solution keeps it dirty") {
        s.markDirty();   // 20261023 ZJH 先脏
        CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral("工位1"), {}), -1, &strErr));
        CHECK(s.isDirty());
    }
}

TEST_CASE("P2-a1 addStation: a problem this addition brings in is refused; a problem the solution already had does not block it") {
    Solution s = twoStations();
    QString strErr;
    SUBCASE("sharing a camera with a different trigger source is refused (bindingProblem)") {
        StationDef d = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});
        d.trigger = TriggerMode::Software;   // 20261023 ZJH 工位1 用 C1 连续采集，这里软触发：同一台相机两种触发源
        const QByteArray before = dump(s);
        CHECK_FALSE(s.addStation(d, -1, &strErr));
        CHECK(strErr.contains(QStringLiteral("C1")));
        CHECK(dump(s) == before);
    }
    SUBCASE("a new clash is caught even when an older, unrelated problem is reported first") {
        s.stations[0].trigger = TriggerMode::Comm;   // 20261023 ZJH 工位1 通信触发：方案原来就有的问题（判定顺序排在共用相机之前）
        REQUIRE_FALSE(s.bindingProblem().isEmpty());
        StationDef d = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C2")});
        d.trigger = TriggerMode::Software;   // 20261023 ZJH 与工位2（C2 连续）触发源不同：这次带进来的新问题
        CHECK_FALSE(s.addStation(d, -1, &strErr));
        CHECK(strErr.contains(QStringLiteral("C2")));
    }
    SUBCASE("the same clash already in the solution: adding an unrelated station still goes through") {
        s.stations[1].lstCameras = {QStringLiteral("C1")};
        s.stations[1].trigger = TriggerMode::Software;   // 20261023 ZJH 方案原来就有 C1 共用冲突
        REQUIRE_FALSE(s.bindingProblem().isEmpty());
        CHECK_MESSAGE(s.addStation(Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C3")}), -1, &strErr), strErr.toStdString());
    }
}

TEST_CASE("P2-a1 removeStation: removes, hands back the station and its index (put back = original byte for byte), dirty; unknown refused") {
    Solution s = twoStations();
    const QByteArray original = dump(s);
    QString strErr;
    StationDef removed;
    int nIndex = -1;
    REQUIRE_MESSAGE(s.removeStation(QStringLiteral("工位1"), &removed, &nIndex, &strErr), strErr.toStdString());
    CHECK(names(s) == QStringList{QStringLiteral("工位2")});
    CHECK(removed.strName == QStringLiteral("工位1"));
    CHECK(nIndex == 0);
    CHECK(s.isDirty());
    REQUIRE(s.addStation(removed, nIndex, &strErr));   // 20261023 ZJH 撤销的底：按原位放回
    CHECK(dump(s) == original);
    REQUIRE(s.addStation(Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C3")}), -1, &strErr));
    const QByteArray three = dump(s);   // 20261023 ZJH 三个工位
    REQUIRE(s.removeStation(QStringLiteral("工位2"), &removed, &nIndex, &strErr));   // 20261023 ZJH 从中间删
    CHECK(nIndex == 1);
    CHECK(names(s) == QStringList{QStringLiteral("工位1"), QStringLiteral("工位3")});
    REQUIRE(s.addStation(removed, nIndex, &strErr));
    CHECK(dump(s) == three);
    CHECK_FALSE(s.removeStation(QStringLiteral("没有这个"), nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有这个")));
}

TEST_CASE("P2-a1 removeStation: assembly stations and the stations they own are refused (naming where to delete them); a station another one triggers is refused naming it") {
    Solution s = twoStations();
    QString strErr;
    SUBCASE("owner keys match the assembly library's constants") {
        StationDef pos = Solution::makeInspectionStation(QStringLiteral("装配1·对象1"), {QStringLiteral("C1")});
        pos.extra.insert(QLatin1String(quartz::assembly::kPositionOwnerKey), QStringLiteral("装配1"));
        CHECK(assemblyOwnerOf(pos) == QStringLiteral("装配1"));
        StationDef rec = Solution::makeInspectionStation(QStringLiteral("装配1·记录"), {});
        rec.extra.insert(QLatin1String(quartz::assembly::kRecordOwnerKey), QStringLiteral("装配1"));
        CHECK(assemblyOwnerOf(rec) == QStringLiteral("装配1"));
        CHECK(assemblyOwnerOf(s.stations.first()).isEmpty());
    }
    SUBCASE("assembly station and its position station refused, solution untouched") {
        StationDef asmSt = Solution::makeInspectionStation(QStringLiteral("装配1"), {});
        asmSt.extra.insert(QLatin1String(kAssemblyKey), QJsonObject());
        StationDef pos = Solution::makeInspectionStation(QStringLiteral("装配1·对象1"), {QStringLiteral("C3")});
        pos.extra.insert(QLatin1String(quartz::assembly::kPositionOwnerKey), QStringLiteral("装配1"));
        s.stations << asmSt << pos;
        const QByteArray before = dump(s);
        CHECK_FALSE(s.removeStation(QStringLiteral("装配1"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("在装配向导里删")));
        CHECK_FALSE(s.removeStation(QStringLiteral("装配1·对象1"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("属于装配工位「装配1」")));
        CHECK(dump(s) == before);
    }
    SUBCASE("an orphaned part (its assembly station is gone) can be removed -- nothing else could delete it") {
        StationDef pos = Solution::makeInspectionStation(QStringLiteral("装配9·对象1"), {QStringLiteral("C3")});
        pos.extra.insert(QLatin1String(quartz::assembly::kPositionOwnerKey), QStringLiteral("装配9"));   // 20261023 ZJH 装配9 不在方案里
        s.stations << pos;
        CHECK_MESSAGE(s.removeStation(QStringLiteral("装配9·对象1"), nullptr, nullptr, &strErr), strErr.toStdString());
    }
    SUBCASE("a station named by the alignment config (align.workstations[].positions[].station) is refused naming the BV station") {
        QJsonObject pos{{QStringLiteral("station"), QStringLiteral("工位2")}};
        QJsonObject ws{{QStringLiteral("name"), QStringLiteral("贴合")}, {QStringLiteral("positions"), QJsonArray{pos}}};
        s.align.insert(QStringLiteral("workstations"), QJsonArray{ws});
        const QByteArray before = dump(s);
        CHECK_FALSE(s.removeStation(QStringLiteral("工位2"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("贴合")));
        CHECK(dump(s) == before);
    }
    SUBCASE("removing does not trip over a camera clash the solution already had (only the first problem's text changes)") {
        StationDef d3 = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});
        d3.trigger = TriggerMode::Software;   // 20261023 ZJH 工位1、工位3 共用 C1 而触发源不同（原有问题）
        s.stations[1].lstCameras = {QStringLiteral("C1")};   // 20261023 ZJH 工位2 也用 C1（连续）
        s.stations << d3;
        REQUIRE_FALSE(s.bindingProblem().isEmpty());
        CHECK_MESSAGE(s.removeStation(QStringLiteral("工位1"), nullptr, nullptr, &strErr), strErr.toStdString());
    }
    SUBCASE("a station targeted by another station's trigger node is refused") {
        s.stations[1].trigger = TriggerMode::Software;   // 20261023 ZJH 工位2 软触发，等工位1 触发它
        FlowNode trig;
        trig.strName = QStringLiteral("触发工位");
        trig.strType = QString::fromLatin1(kTriggerStationType);
        trig.params.set(QStringLiteral("target"), QStringLiteral("工位2"));
        s.stations[0].flow.nodes << trig;
        REQUIRE(s.stationTriggerProblem().isEmpty());
        const QByteArray before = dump(s);
        CHECK_FALSE(s.removeStation(QStringLiteral("工位2"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("工位2")));
        CHECK(strErr.contains(QStringLiteral("工位1")));   // 20261023 ZJH 点名是谁触发它
        CHECK(dump(s) == before);
        CHECK_MESSAGE(s.removeStation(QStringLiteral("工位1"), nullptr, nullptr, &strErr), strErr.toStdString());   // 20261023 ZJH 删发起方可以
    }
}

// ============================================================================
// 20261024 ZJH P2-a5 工位改名（设计 §2 P2a-5 / P2a-13）：方案内存里的那一层——工位名、别的工位触发工位的目标、对位配置的位置工位
// ============================================================================
namespace {

// 20261024 ZJH 审计收进内存（只看「工位改名/」那几条）
struct RenameAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lstLines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lstLines; }
        mutable QMutex mutex;
        QStringList lstLines;
    };
    RenameAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_rename_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~RenameAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261024 ZJH 含 strKey 的审计行
    QStringList lines(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261024 ZJH 工位1 的触发工位节点触发工位2（工位2 软触发）；对位配置「贴合」的拍照位置用着工位2
Solution renameRig() {
    Solution s = twoStations();
    s.stations[1].trigger = TriggerMode::Software;
    FlowNode trig;
    trig.strName = QStringLiteral("触发工位");
    trig.strType = QString::fromLatin1(kTriggerStationType);
    trig.params.set(QStringLiteral("target"), QStringLiteral("工位2"));
    s.stations[0].flow.nodes << trig;
    QJsonObject pos{{QStringLiteral("station"), QStringLiteral("工位2")}, {QStringLiteral("name"), QStringLiteral("位置1")}};
    QJsonObject ws{{QStringLiteral("name"), QStringLiteral("贴合")}, {QStringLiteral("positions"), QJsonArray{pos}}};
    s.align.insert(QStringLiteral("workstations"), QJsonArray{ws});
    s.clearDirty();
    return s;
}

// 20261024 ZJH 对位配置第一个拍照位置的工位名
QString alignStation(const Solution& s) {
    return s.align.value(QStringLiteral("workstations")).toArray().first().toObject().value(QStringLiteral("positions")).toArray().first().toObject().value(QStringLiteral("station")).toString();
}

}   // namespace

TEST_CASE("P2-a5 renameStation: renames the station, the trigger targets pointing at it and the alignment positions; dirty; one audit line old -> new; case-only and same-name") {
    RenameAuditCapture audit;
    Solution s = renameRig();
    QString strErr;
    REQUIRE_MESSAGE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("  终检 "), &strErr), strErr.toStdString());   // 20261024 ZJH 去首尾空白
    CHECK(names(s) == QStringList{QStringLiteral("工位1"), QStringLiteral("终检")});
    CHECK(s.stations[0].flow.node(QStringLiteral("触发工位"))->params.value(QStringLiteral("target")).toString() == QStringLiteral("终检"));
    CHECK(alignStation(s) == QStringLiteral("终检"));
    CHECK(s.isDirty());
    CHECK(s.stationTriggerProblem().isEmpty());   // 20261024 ZJH 触发关系照旧接着
    const QStringList lst = audit.lines(QStringLiteral("工位改名/工位2"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("终检")));
    // 20261024 ZJH 只改大小写：允许（Windows 目录不分大小写，盘上那一层由组合根分两步搬）
    s.stations << Solution::makeInspectionStation(QStringLiteral("Line1"), {QStringLiteral("C3")});
    REQUIRE_MESSAGE(s.renameStation(QStringLiteral("Line1"), QStringLiteral("LINE1"), &strErr), strErr.toStdString());
    CHECK(names(s).last() == QStringLiteral("LINE1"));
    // 20261024 ZJH 名字没变：什么都不做（不置脏、不记审计）
    s.clearDirty();
    REQUIRE(s.renameStation(QStringLiteral("工位1"), QStringLiteral("工位1 "), &strErr));
    CHECK_FALSE(s.isDirty());
    CHECK(audit.lines(QStringLiteral("工位改名/工位1")).isEmpty());
}

TEST_CASE("P2-a5 renameStation: refusals leave the solution byte for byte -- empty, file-name characters, a clash ignoring case, unknown, assembly stations and their parts, slave stations, a name that is already a dangling target") {
    Solution s = renameRig();
    QString strErr;
    const QByteArray before = dump(s);
    CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("   "), &strErr));
    CHECK(strErr.contains(QStringLiteral("不能为空")));
    for (const char* sz : {"a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b", "a>b", "a|b"}) {
        CAPTURE(sz);
        CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QString::fromUtf8(sz), &strErr));
        CHECK(strErr.contains(QStringLiteral("不能含")));
    }
    CHECK(dump(s) == before);
    CHECK_FALSE(s.isDirty());
    s.stations[0].strName = QStringLiteral("Line1");   // 20261024 ZJH 撞名不分大小写
    s.stations[0].flow.node(QStringLiteral("触发工位"))->params.set(QStringLiteral("target"), QStringLiteral("工位2"));
    const QByteArray beforeLine = dump(s);
    CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("line1"), &strErr));
    CHECK(strErr.contains(QStringLiteral("Line1")));
    CHECK(dump(s) == beforeLine);
    s = renameRig();
    CHECK_FALSE(s.renameStation(QStringLiteral("没有这个"), QStringLiteral("新"), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有这个")));
    SUBCASE("assembly station and its parts: names are locked") {
        StationDef asmSt = Solution::makeInspectionStation(QStringLiteral("装配1"), {});
        asmSt.extra.insert(QLatin1String(kAssemblyKey), QJsonObject());
        StationDef pos = Solution::makeInspectionStation(QStringLiteral("装配1·对象1"), {QStringLiteral("C3")});
        pos.extra.insert(QLatin1String(quartz::assembly::kPositionOwnerKey), QStringLiteral("装配1"));
        StationDef rec = Solution::makeInspectionStation(QStringLiteral("装配1·记录"), {});
        rec.extra.insert(QLatin1String(quartz::assembly::kRecordOwnerKey), QStringLiteral("装配1"));
        s.stations << asmSt << pos << rec;
        const QByteArray b = dump(s);
        CHECK_FALSE(s.renameStation(QStringLiteral("装配1"), QStringLiteral("装配2"), &strErr));
        CHECK(strErr.contains(QStringLiteral("装配工位")));
        CHECK_FALSE(s.renameStation(QStringLiteral("装配1·对象1"), QStringLiteral("别的"), &strErr));
        CHECK(strErr.contains(QStringLiteral("装配1")));
        CHECK_FALSE(s.renameStation(QStringLiteral("装配1·记录"), QStringLiteral("别的"), &strErr));
        CHECK(dump(s) == b);
    }
    SUBCASE("a station run by a slave machine: refused (master and slave route by station name)") {
        s.stations[1].strExecutor = QStringLiteral("从机A");
        const QByteArray b = dump(s);
        CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("终检"), &strErr));
        CHECK(strErr.contains(QStringLiteral("从机")));
        CHECK(dump(s) == b);
    }
    SUBCASE("the new name is already a target nobody had (a dangling trigger target / alignment position): renaming would quietly hook it up") {
        StationDef d3 = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C3")});
        FlowNode trig;
        trig.strName = QStringLiteral("触发工位");
        trig.strType = QString::fromLatin1(kTriggerStationType);
        trig.params.set(QStringLiteral("target"), QStringLiteral("后检"));   // 20261024 ZJH 指着一个不在的工位
        d3.flow.nodes << trig;
        s.stations << d3;
        const QByteArray b = dump(s);
        CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("后检"), &strErr));
        CHECK(strErr.contains(QStringLiteral("工位3")));
        CHECK(dump(s) == b);
        QJsonObject pos{{QStringLiteral("station"), QStringLiteral("侧检")}};   // 20261024 ZJH 对位配置指着一个不在的工位
        QJsonObject ws{{QStringLiteral("name"), QStringLiteral("对位2")}, {QStringLiteral("positions"), QJsonArray{pos}}};
        QJsonArray arr = s.align.value(QStringLiteral("workstations")).toArray();
        arr << ws;
        s.align.insert(QStringLiteral("workstations"), arr);
        CHECK_FALSE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("侧检"), &strErr));
        CHECK(strErr.contains(QStringLiteral("对位2")));
    }
}

TEST_CASE("P2-a5 renameStation: a problem the solution already had (even one naming this station) does not block the rename, and is still there under the new name") {
    Solution s = renameRig();
    s.stations[1].trigger = TriggerMode::Continuous;   // 20261024 ZJH 目标不是软触发：原有的触发问题，说的正是工位2
    REQUIRE(s.stationTriggerProblem().contains(QStringLiteral("工位2")));
    QString strErr;
    REQUIRE_MESSAGE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("终检"), &strErr), strErr.toStdString());
    CHECK(s.stationTriggerProblem().contains(QStringLiteral("终检")));
}

TEST_CASE("P2-a5 renameStation: every alignment position naming the station is renamed, in every BV station; other positions are left alone") {
    Solution s = renameRig();
    QJsonObject p1{{QStringLiteral("station"), QStringLiteral("工位1")}};
    QJsonObject p2{{QStringLiteral("station"), QStringLiteral("工位2")}};
    QJsonObject ws1{{QStringLiteral("name"), QStringLiteral("贴合")}, {QStringLiteral("positions"), QJsonArray{p1, p2, p2}}};
    QJsonObject ws2{{QStringLiteral("name"), QStringLiteral("复检")}, {QStringLiteral("positions"), QJsonArray{p2}}, {QStringLiteral("other"), 7}};
    s.align.insert(QStringLiteral("workstations"), QJsonArray{ws1, ws2});
    QString strErr;
    REQUIRE_MESSAGE(s.renameStation(QStringLiteral("工位2"), QStringLiteral("终检"), &strErr), strErr.toStdString());
    const QJsonArray arrWs = s.align.value(QStringLiteral("workstations")).toArray();
    REQUIRE(arrWs.size() == 2);
    const QJsonArray arr1 = arrWs.at(0).toObject().value(QStringLiteral("positions")).toArray();
    CHECK(arr1.at(0).toObject().value(QStringLiteral("station")).toString() == QStringLiteral("工位1"));
    CHECK(arr1.at(1).toObject().value(QStringLiteral("station")).toString() == QStringLiteral("终检"));
    CHECK(arr1.at(2).toObject().value(QStringLiteral("station")).toString() == QStringLiteral("终检"));
    CHECK(arrWs.at(1).toObject().value(QStringLiteral("positions")).toArray().at(0).toObject().value(QStringLiteral("station")).toString() == QStringLiteral("终检"));
    CHECK(arrWs.at(1).toObject().value(QStringLiteral("other")).toInt() == 7);   // 20261024 ZJH 别的键原样
}

TEST_CASE("P2-a5 stationNameProblem and addStation: file-name characters and a clash ignoring case are refused for new stations too") {
    CHECK(Solution::stationNameProblem(QStringLiteral("工位 1")).isEmpty());
    CHECK(Solution::stationNameProblem(QString()).contains(QStringLiteral("不能为空")));
    CHECK(Solution::stationNameProblem(QStringLiteral("A/B")).contains(QStringLiteral("不能含")));
    Solution s = twoStations();
    s.stations << Solution::makeInspectionStation(QStringLiteral("Line1"), {QStringLiteral("C3")});
    QString strErr;
    CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral("line1"), {QStringLiteral("C4")}), -1, &strErr));
    CHECK(strErr.contains(QStringLiteral("Line1")));
    CHECK_FALSE(s.addStation(Solution::makeInspectionStation(QStringLiteral("A:B"), {QStringLiteral("C4")}), -1, &strErr));
    CHECK(strErr.contains(QStringLiteral("不能含")));
}
