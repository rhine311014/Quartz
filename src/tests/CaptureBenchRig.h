#pragma once
// ============================================================================
// 20261014 ZJH Q12a-T1 采集基准的共用件（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §2，裁定 Q12a-R3）：
// 原在 TestIoAssembly.cpp 的匿名命名空间里（Q10a-T5 满载基准），挪到这里给 Q12a 的延迟基准与探针用例共用——两份基准的方案、统计口径一致，数可以直接比。
// 只有方案构造与统计，不持有任何宿主（相机 / IO / 算子宿主各用例文件照旧自己建）。
// ============================================================================
#include "Solution.h"            // 20261014 ZJH 方案
#include "Station.h"             // 20261014 ZJH 工位定义与触发模式
#include <doctest/doctest.h>     // 20261014 ZJH 方案 JSON 解析失败当场报
#include <QJsonDocument>         // 20261014 ZJH 方案骨架
#include <QJsonObject>           // 20261014 ZJH 相机段
#include <QString>               // 20261014 ZJH 名字
#include <QtGlobal>              // 20261014 ZJH qint64
#include <algorithm>             // 20261014 ZJH std::sort / std::min
#include <cmath>                 // 20261014 ZJH std::ceil（P99 下标）
#include <cstddef>               // 20261014 ZJH std::size_t
#include <vector>                // 20261014 ZJH 样本

namespace quartz::testrig {

// 20261013 ZJH Q10a-T5 一组耗时样本（微秒）的均值与 P99（毫秒）
struct BenchStat {
    double dMeanMs = 0.0;   // 20261013 ZJH 均值
    double dP99Ms  = 0.0;   // 20261013 ZJH P99 = 从小到大第 ceil(0.99 n) 个
};

// 20261013 ZJH Q10a-T5 求均值与 P99（样本按值传：要排序）；空样本两项都是 0
inline BenchStat benchStatOf(std::vector<qint64> v) {
    BenchStat s;   // 20261013 ZJH 结果
    if (v.empty()) return s;   // 20261013 ZJH 没有样本
    double dSum = 0.0;   // 20261013 ZJH 总和
    for (qint64 n : v) dSum += static_cast<double>(n);   // 20261013 ZJH 累加
    s.dMeanMs = dSum / static_cast<double>(v.size()) / 1000.0;   // 20261013 ZJH 微秒 → 毫秒
    std::sort(v.begin(), v.end());   // 20261013 ZJH 排序取分位
    const std::size_t nIdx = std::min(v.size() - 1, static_cast<std::size_t>(std::ceil(0.99 * static_cast<double>(v.size()))) - 1);   // 20261013 ZJH P99 下标
    s.dP99Ms = static_cast<double>(v[nIdx]) / 1000.0;   // 20261013 ZJH 微秒 → 毫秒
    return s;   // 20261013 ZJH 均值与 P99
}

// 20261013 ZJH Q10a-T5 基准用的方案：nCams 台假相机（nW×nH Mono8、触发调用 1 ms、曝光传输 nDelayUs），各一个位置工位「位置k」（流程只有「模板」桩）；
// bSync = 硬触发同步（IO1 输出 1，触发调用记 0：一个脉冲同时到所有相机）。
// 20261014 ZJH Q12a：strWaitMode 非空时给每台假相机设 SimWaitMode（spin / timer，设计 §3）；空 = 不设（假相机缺省 spin，Q10a 行为不变）。
// 20261014 ZJH Q12a 评审 B-I5：nStubDelayMs > 0 时「模板」桩每轮先睡这么久（流程段有可辨认的长度，用例据此核各段归属）；0 = 原样
inline vision::Solution benchSolution(int nCams, bool bSync, int nW, int nH, int nDelayUs, const QString& strWaitMode = QString(), int nStubDelayMs = 0) {
    vision::Solution sol;   // 20261013 ZJH 方案
    QString strErr;         // 20261013 ZJH 解析失败的原因
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "采集基准", "cameras": {},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}}, "stations": []})").object(), &strErr), strErr.toStdString());
    // 20261013 ZJH 每台相机：假相机、8 块池、帧尺寸与时间模型；配一个位置工位
    for (int k = 1; k <= nCams; ++k) {
        QJsonObject cam;   // 20261013 ZJH 相机段
        cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        cam.insert(QStringLiteral("poolBlocks"), 8);
        QJsonObject feats;   // 20261013 ZJH 特征
        feats.insert(QStringLiteral("Width"), QString::number(nW));
        feats.insert(QStringLiteral("Height"), QString::number(nH));
        // 20261013 ZJH 硬触发同步：电平沿同一刻到线上所有相机，没有逐台的触发调用——假线戳的时候不计调用耗时（不然量的是「逐台软触发」、跟串行一样）
        feats.insert(QStringLiteral("SimTriggerCallUs"), bSync ? QStringLiteral("0") : QStringLiteral("1000"));
        feats.insert(QStringLiteral("SimFrameDelayUs"), QString::number(nDelayUs));
        if (!strWaitMode.isEmpty()) feats.insert(QStringLiteral("SimWaitMode"), strWaitMode);   // 20261014 ZJH Q12a：等待方式（设计 §3）
        cam.insert(QStringLiteral("features"), feats);
        sol.cameras.insert(QStringLiteral("Cam%1").arg(k), cam);
        vision::StationDef st;   // 20261013 ZJH 位置工位
        REQUIRE_MESSAGE(st.fromJson(QJsonDocument::fromJson(R"({"name": "x", "cameras": ["Cam1"], "trigger": {"mode": "Software", "timeoutMs": 2000},
            "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})").object(), &strErr), strErr.toStdString());
        st.strName = QStringLiteral("位置%1").arg(k);
        st.lstCameras = QStringList{QStringLiteral("Cam%1").arg(k)};
        if (nStubDelayMs > 0) st.flow.nodes[0].params.set(QStringLiteral("delayMs"), nStubDelayMs);   // 20261014 ZJH Q12a 评审 B-I5：桩睡一会儿
        // 20261013 ZJH 硬触发同步：工位挂 IO1 的输出 1
        if (bSync) {
            st.trigger = vision::TriggerMode::HwSync;
            st.strSyncDevice = QStringLiteral("IO1");
            st.nSyncLine = 1;
        }
        sol.stations.push_back(st);
    }
    return sol;   // 20261013 ZJH 基准方案
}

}   // namespace quartz::testrig
