#include "SolutionAssembler.h"
#include <doctest/doctest.h>

using namespace quartz;
using namespace quartz::app;
using quartz::vision::TriggerMode;

static int indexOf(const QVector<QPair<QString, QString>>& vec, const QString& strKey) {
    for (int i = 0; i < vec.size(); ++i) if (vec[i].first == strKey) return i;
    return -1;
}

TEST_CASE("连续模式关掉触发") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Continuous, QStringLiteral("Line0"));
    REQUIRE(indexOf(vec, QStringLiteral("TriggerMode")) >= 0);
    CHECK(vec[indexOf(vec, QStringLiteral("TriggerMode"))].second == QStringLiteral("Off"));
    CHECK(indexOf(vec, QStringLiteral("TriggerSource")) < 0);
}

TEST_CASE("软触发把触发源设成 Software") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Software, QStringLiteral("Line0"));
    const int nMode = indexOf(vec, QStringLiteral("TriggerMode"));
    const int nSrc  = indexOf(vec, QStringLiteral("TriggerSource"));
    REQUIRE(nMode >= 0);
    REQUIRE(nSrc >= 0);
    CHECK(vec[nMode].second == QStringLiteral("On"));
    CHECK(vec[nSrc].second == QStringLiteral("Software"));
    CHECK(nMode < nSrc);
}

TEST_CASE("硬触发用配置里的那条线，且沿型排在开触发之后") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Hardware, QStringLiteral("Line2"));
    const int nMode = indexOf(vec, QStringLiteral("TriggerMode"));
    const int nSrc  = indexOf(vec, QStringLiteral("TriggerSource"));
    const int nAct  = indexOf(vec, QStringLiteral("TriggerActivation"));
    REQUIRE(nMode >= 0); REQUIRE(nSrc >= 0); REQUIRE(nAct >= 0);
    CHECK(vec[nMode].second == QStringLiteral("On"));
    CHECK(vec[nSrc].second == QStringLiteral("Line2"));
    CHECK(vec[nAct].second == QStringLiteral("RisingEdge"));
    // 20260904 ZJH 实测约束：TriggerActivation 在 TriggerMode=Off 时返回 0x80000106 不可访问，
    // 所以它必须排在 TriggerMode=On 之后。顺序错了在假相机上看不出来，在真机上必然失败
    CHECK(nMode < nAct);
}

TEST_CASE("通信触发与软触发下发同一套配置") {
    const auto vecComm = SolutionAssembler::triggerFeatureSequence(TriggerMode::Comm, QStringLiteral("Line0"));
    const auto vecSoft = SolutionAssembler::triggerFeatureSequence(TriggerMode::Software, QStringLiteral("Line0"));
    CHECK(vecComm == vecSoft);
}

// 20261013 ZJH Q10a-T4：硬触发同步在相机侧与硬触发下发同一套（开触发、触发源 = 相机的触发线、边沿排在后面）
TEST_CASE("Q10a-T4 hardware sync configures the camera exactly like hardware trigger") {
    const auto vecSync = SolutionAssembler::triggerFeatureSequence(TriggerMode::HwSync, QStringLiteral("Line2"), QStringLiteral("FallingEdge"), 30);
    const auto vecHard = SolutionAssembler::triggerFeatureSequence(TriggerMode::Hardware, QStringLiteral("Line2"), QStringLiteral("FallingEdge"), 30);
    CHECK(vecSync == vecHard);
    CHECK(indexOf(vecSync, QStringLiteral("TriggerSource")) >= 0);
    CHECK(vecSync[indexOf(vecSync, QStringLiteral("TriggerSource"))].second == QStringLiteral("Line2"));
}
