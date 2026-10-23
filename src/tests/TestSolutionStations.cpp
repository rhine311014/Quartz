// 20261023 ZJH P2-a1 新增 / 删除普通（检测）工位（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-1 / P2a-3、§3）。
//
// 为什么非测不可：
//   · 「从零」入口（新建方案的工位表、左栏「＋ 加工位 / 删除」）都落到这两个方法——失败时方案要一个字节不动，否则拒了一半的方案会被存盘；
//   · 删除交回的工位与下标是 P2-b 撤销的底：按原位放回必须等于原方案；
//   · 装配工位的零件（位置 / 记录工位）单独删会让装配工位指着不存在的工位——内核要认得它们，又不能依赖装配库（键名用例对账）。
#include <doctest/doctest.h>
#include "AsmSlots.h"            // 对账：assembly::kRecordOwnerKey
#include "AsmTrunk.h"            // 对账：assembly::kPositionOwnerKey
#include "Solution.h"            // 被测
#include "TriggerStationTool.h"  // kTriggerStationType：触发工位
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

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

TEST_CASE("P2-a1 makeInspectionStation: one image source node (camera capture by default), the cameras, continuous trigger, local") {
    const StationDef d = Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1"), QStringLiteral("C2")});
    CHECK(d.strName == QStringLiteral("工位3"));
    CHECK(d.lstCameras == QStringList{QStringLiteral("C1"), QStringLiteral("C2")});
    CHECK(d.trigger == TriggerMode::Continuous);
    CHECK(d.strExecutor == QStringLiteral("local"));
    REQUIRE(d.flow.nodes.size() == 1);
    CHECK(d.flow.nodes.first().strType == QStringLiteral("ImageSource"));
    CHECK(d.flow.nodes.first().strName == QStringLiteral("图像源"));
    CHECK(d.flow.nodes.first().params.keys().isEmpty());   // 20261023 ZJH 参数留空 = 规格缺省（相机采集）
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
