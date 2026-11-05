// 20261014 ZJH Q10c-T2 采集序列执行器（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §3–§4，裁定 Q10c-R2 / R3 / R4 / R8）：
// 假设备记下每次写参 / 设光源 / 戳 / 上膛的时刻，核：屏障先后（光源先亮后拍）、延时下限、逆序回滚与排除回滚、参数集、回滚值退方案值、
// 一条通道失败放开另一条的屏障、停止放开长延时、整次截止、陈帧不收、基本相机补一张、上膛回调在戳之前、通道并行与线程池按通道数加、屏障第 k 次配第 k 次
#include <doctest/doctest.h>
#include "AcqSequenceRunner.h"   // 被测
#include "Clock.h"               // foundation::nowUs
#include "Solution.h"            // 20261014 ZJH 执行模板取自方案
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QThread>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

using namespace quartz::app;
using namespace quartz::vision;

namespace {

// 20261014 ZJH 一条事件：文字 + 时刻
struct FakeEvent {
    QString strText;   // 「w Cam1 ExposureTime=800」「light IO1 0=800」「trig Cam1」「arm Cam1 A」
    qint64  nUs = 0;   // 主机单调时钟
};

// 20261014 ZJH 假设备：参数表、光源表、帧表；全部操作进锁并记事件
class FakeAcqDevices : public IAcqDevices {
public:
    std::mutex                              mutex;            // 护下面全部
    QMap<QString, QMap<QString, QString>>   mapParams;        // 相机 → 参数 → 值
    QMap<QString, QMap<int, int>>           mapLights;        // 设备 → 通道 → 亮度
    QMap<QString, QVector<qint64>>          mapFrames;        // 相机 → 已到主机的帧时刻
    QMap<QString, qint64>                   mapFrameDelayUs;  // 相机 → 戳后多久出帧（缺省 0）
    QSet<QString>                           setFailTrigger;   // 戳就失败的相机
    QSet<QString>                           setNoFrame;       // 戳了不出帧的相机
    QSet<QString>                           setFailRead;      // 读参失败的相机
    QSet<QString>                           setFailReadLight;  // 20261014 ZJH 评审 B-m1：读光源失败的设备
    QSet<QString>                           setFailWriteValue;   // 20261014 ZJH 评审 B-m1 / A-M4：写这个值就失败（「相机|参数=值」）
    std::atomic<bool>                       bBusyNow{false};  // 20261014 ZJH 评审 A-I2：控制锁被占——写参数要等，停止标志一置就失败
    QMap<QString, int>                      mapWriteDelayMs;  // 相机 → 写参前先睡多久（慢写参）
    QVector<FakeEvent>                      vecEvents;        // 事件

    // 20261014 ZJH 记一条事件（调用方已持锁）
    void note(const QString& strText) { vecEvents << FakeEvent{strText, quartz::foundation::nowUs()}; }

    // 20261014 ZJH 第一条含某段文字的事件时刻（没有 = -1）
    qint64 firstUs(const QString& strText) {
        std::lock_guard<std::mutex> lk(mutex);
        for (const FakeEvent& e : vecEvents) {
            if (e.strText == strText) return e.nUs;
        }
        return -1;
    }
    // 20261014 ZJH 全部事件文字（按发生顺序）
    QStringList texts() {
        std::lock_guard<std::mutex> lk(mutex);
        QStringList lst;
        for (const FakeEvent& e : vecEvents) lst << e.strText;
        return lst;
    }
    // 20261014 ZJH 某条事件出现几次
    int countOf(const QString& strText) { return static_cast<int>(texts().count(strText)); }

    bool readParam(const QString& strCamera, const QString& strKey, QString* pValue, const std::atomic<bool>&, QString* pErr) override {
        std::lock_guard<std::mutex> lk(mutex);
        if (setFailRead.contains(strCamera)) { if (pErr) *pErr = QStringLiteral("read refused"); return false; }
        *pValue = mapParams.value(strCamera).value(strKey);
        return true;
    }
    bool writeParam(const QString& strCamera, const QString& strKey, const QString& strValue, const std::atomic<bool>& bStop, QString* pErr) override {
        // 20261014 ZJH 评审 A-I2：锁被占时照产线设备访问的口径——停止标志为真就只试一片、失败；否则最多等 1 s 才拿到锁
        if (bBusyNow.load()) {
            QElapsedTimer t;
            t.start();
            while (bBusyNow.load() && t.elapsed() < 1000) {
                if (bStop.load()) { if (pErr) *pErr = QStringLiteral("lock busy"); return false; }
                QThread::msleep(5);
            }
        }
        {
            std::lock_guard<std::mutex> lk(mutex);   // 20261014 ZJH 评审 B-m1：指定的值写不进
            if (setFailWriteValue.contains(QStringLiteral("%1|%2=%3").arg(strCamera, strKey, strValue))) { if (pErr) *pErr = QStringLiteral("write refused"); return false; }
        }
        int nDelayMs = 0;                                                    // 20261014 ZJH 慢写参（锁外睡）
        {
            std::lock_guard<std::mutex> lk(mutex);
            nDelayMs = mapWriteDelayMs.value(strCamera, 0);
        }
        if (nDelayMs > 0) QThread::msleep(static_cast<unsigned long>(nDelayMs));
        std::lock_guard<std::mutex> lk(mutex);
        mapParams[strCamera][strKey] = strValue;
        note(QStringLiteral("w %1 %2=%3").arg(strCamera, strKey, strValue));
        return true;
    }
    bool trigger(const QString& strCamera, const std::atomic<bool>&, qint64* pnTrigUs, QString* pErr) override {
        std::lock_guard<std::mutex> lk(mutex);
        if (setFailTrigger.contains(strCamera)) { if (pErr) *pErr = QStringLiteral("trigger refused"); return false; }
        *pnTrigUs = quartz::foundation::nowUs();
        note(QStringLiteral("trig %1").arg(strCamera));
        if (!setNoFrame.contains(strCamera)) mapFrames[strCamera] << (*pnTrigUs + mapFrameDelayUs.value(strCamera, 0));   // 20261014 ZJH 出帧时刻
        return true;
    }
    bool waitFrame(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>& bStop, qint64* pnFrameUs, QString* pErr) override {
        const qint64 nUntilUs = quartz::foundation::nowUs() + static_cast<qint64>(nTimeoutMs) * 1000;   // 20261014 ZJH 截止
        while (quartz::foundation::nowUs() < nUntilUs && !bStop.load()) {
            {
                std::lock_guard<std::mutex> lk(mutex);
                for (qint64 nTs : mapFrames.value(strCamera)) {                      // 20261014 ZJH 已到主机（时刻已过）且不早于 since 的第一帧
                    if (nTs >= nSinceUs && nTs <= quartz::foundation::nowUs()) { *pnFrameUs = nTs; return true; }
                }
            }
            QThread::msleep(1);
        }
        if (pErr) *pErr = bStop.load() ? QStringLiteral("released") : QStringLiteral("no frame");
        return false;
    }
    bool readLight(const QString& strDevice, int nChannel, int* pLevel, QString* pErr) override {
        std::lock_guard<std::mutex> lk(mutex);
        if (setFailReadLight.contains(strDevice)) { if (pErr) *pErr = QStringLiteral("light read refused"); return false; }   // 20261014 ZJH 评审 B-m1
        *pLevel = mapLights.value(strDevice).value(nChannel, 0);
        return true;
    }
    bool writeLight(const QString& strDevice, int nChannel, int nLevel, QString*) override {
        std::lock_guard<std::mutex> lk(mutex);
        mapLights[strDevice][nChannel] = nLevel;
        note(QStringLiteral("light %1 %2=%3").arg(strDevice).arg(nChannel).arg(nLevel));
        return true;
    }
};

// 20261014 ZJH 文本 → 序列（必须读得进）
AcqSequence seqOf(const char* pszJson) {
    AcqSequence seq;                                                                 // 20261014 ZJH 输出
    QString strErr;                                                                  // 20261014 ZJH 错误
    const bool bOk = acqSequenceFromJson(QStringLiteral("seq"), QJsonDocument::fromJson(QByteArray(pszJson)).object(), &seq, &strErr);
    INFO(strErr.toStdString());
    REQUIRE(bOk);
    return seq;
}

// 20261014 ZJH 输入（缺省整次 5 s、单张 1 s）
AcqRunInput inputOf(const AcqSequence& seq) {
    AcqRunInput in;                    // 20261014 ZJH 输入
    in.seq = seq;
    in.nImageTimeoutMs = 1000;
    in.nTotalTimeoutMs = 5000;
    return in;
}

const std::atomic<bool> s_bNoStop{false};   // 20261014 ZJH 不停

}   // namespace

TEST_CASE("AcqSequenceRunner: barrier puts the light before the trigger, delay holds, light rolls back") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.mapLights[QStringLiteral("IO1")][0] = 0;                             // 20261014 ZJH 灯原来灭
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "Lit"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 800}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 30}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "Lit"}}]}]})")), s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    const qint64 nLightUs = dev.firstUs(QStringLiteral("light IO1 0=800"));   // 20261014 ZJH 开灯时刻
    const qint64 nTrigUs = dev.firstUs(QStringLiteral("trig Cam1"));          // 20261014 ZJH 戳的时刻
    REQUIRE(nLightUs > 0);
    REQUIRE(nTrigUs > 0);
    CHECK(nTrigUs - nLightUs >= 30000);                                       // 20261014 ZJH 先亮、等满 30 ms 才戳
    CHECK(dev.mapLights.value(QStringLiteral("IO1")).value(0) == 0);          // 20261014 ZJH 收尾回到原亮度
    CHECK(dev.firstUs(QStringLiteral("light IO1 0=0")) > nTrigUs);            // 20261014 ZJH 回滚在拍完之后
    REQUIRE(res.vecImages.size() == 1);
    CHECK(res.vecImages[0].strImage == QStringLiteral("A"));
    CHECK(res.vecImages[0].nFrameUs >= res.vecImages[0].nTrigUs);
}

TEST_CASE("AcqSequenceRunner: parameters roll back in reverse order, ExcludeFromRollback stays") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("Gain")] = QStringLiteral("1");
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 500}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 4, "ExcludeFromRollback": true}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})")), s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    const QStringList lst = dev.texts();                                     // 20261014 ZJH 事件顺序
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst == QStringList{QStringLiteral("w Cam1 ExposureTime=800"), QStringLiteral("w Cam1 ExposureTime=500"), QStringLiteral("w Cam1 Gain=4"),
                             QStringLiteral("trig Cam1"), QStringLiteral("w Cam1 ExposureTime=800"), QStringLiteral("w Cam1 ExposureTime=1000")});
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("1000"));   // 20261014 ZJH 回到原值
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("Gain")) == QStringLiteral("4"));              // 20261014 ZJH 排除回滚的留着
}

TEST_CASE("AcqSequenceRunner: parameter set is written at lane start and rolled back") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("Gain")] = QStringLiteral("1");
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Back", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})"));
    in.mapParamSets[QStringLiteral("Cam1")][QStringLiteral("Back")] = {{QStringLiteral("ExposureTime"), QStringLiteral("300")}, {QStringLiteral("Gain"), QStringLiteral("2")}};
    const AcqRunResult res = runner.run(in, s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    const QStringList lst = dev.texts();                                     // 20261014 ZJH 事件顺序
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst == QStringList{QStringLiteral("w Cam1 ExposureTime=300"), QStringLiteral("w Cam1 Gain=2"), QStringLiteral("trig Cam1"),
                             QStringLiteral("w Cam1 Gain=1"), QStringLiteral("w Cam1 ExposureTime=1000")});

    in.mapParamSets.clear();                                                 // 20261014 ZJH 集不在（调用方没校验）：按失败报、不戳
    const AcqRunResult res2 = runner.run(in, s_bNoStop);
    CHECK_FALSE(res2.bOk);
    CHECK(res2.strErr.contains(QStringLiteral("Back")));
    CHECK(dev.countOf(QStringLiteral("trig Cam1")) == 1);
}

TEST_CASE("AcqSequenceRunner: rollback value falls back to the solution value; with neither the parameter is not touched") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.setFailRead << QStringLiteral("Cam1");                               // 20261014 ZJH 读不出原值
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})"));
    in.mapSolutionFeatures[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1200");   // 20261014 ZJH 方案值
    const AcqRunResult res = runner.run(in, s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("1200"));   // 20261014 ZJH 回到方案值

    in.mapSolutionFeatures.clear();                                          // 20261014 ZJH 方案里也没有
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    const int nTrigBefore = dev.countOf(QStringLiteral("trig Cam1"));        // 20261014 ZJH 之前戳过几次
    const AcqRunResult res2 = runner.run(in, s_bNoStop);
    CHECK_FALSE(res2.bOk);
    CHECK(res2.strErr.contains(QStringLiteral("ExposureTime")));
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("1000"));   // 20261014 ZJH 没改
    CHECK(dev.countOf(QStringLiteral("trig Cam1")) == nTrigBefore);         // 20261014 ZJH 没戳
}

TEST_CASE("AcqSequenceRunner: a failing lane releases the barrier of the other lane, which still rolls back") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.setFailTrigger << QStringLiteral("Cam1");                            // 20261014 ZJH Cam1 戳就失败
    dev.mapParams[QStringLiteral("Cam2")][QStringLiteral("Gain")] = QStringLiteral("1");
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    QElapsedTimer t;                                                         // 20261014 ZJH 计时
    t.start();
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 3}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})")), s_bNoStop);
    CHECK_FALSE(res.bOk);
    INFO(res.strErr.toStdString());
    CHECK(res.strErr.contains(QStringLiteral("trigger refused")));          // 20261014 ZJH 原因是 Cam1 的戳失败
    CHECK(res.strErr.contains(acqActionLabel(0, seqOf(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})").vecLanes[0], 0)));
    CHECK(t.elapsed() < 1000);                                              // 20261014 ZJH 没等到整次截止（5 s）
    CHECK(dev.countOf(QStringLiteral("trig Cam2")) == 0);                   // 20261014 ZJH Cam2 没拍
    CHECK(dev.mapParams.value(QStringLiteral("Cam2")).value(QStringLiteral("Gain")) == QStringLiteral("1"));   // 20261014 ZJH 照样回滚
}

TEST_CASE("AcqSequenceRunner: stop releases a long delay and the light still rolls back") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    std::atomic<bool> bStop{false};                                          // 20261014 ZJH 停止标志
    std::thread th([&bStop] { QThread::msleep(60); bStop.store(true); });    // 20261014 ZJH 60 ms 后停
    QElapsedTimer t;                                                         // 20261014 ZJH 计时
    t.start();
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 1, "Level": 500}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 5000}}]}]})")), bStop);
    th.join();
    CHECK_FALSE(res.bOk);
    CHECK(res.strErr.contains(QStringLiteral("被停")));
    CHECK(t.elapsed() < 1000);                                              // 20261014 ZJH 没等满 5 s
    CHECK(dev.mapLights.value(QStringLiteral("IO1")).value(1) == 0);        // 20261014 ZJH 灯回到原亮度
}

TEST_CASE("AcqSequenceRunner: total deadline releases the run") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "Delay", "Attributes": {"Milliseconds": 3000}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})"));
    in.nTotalTimeoutMs = 100;                                                // 20261014 ZJH 整次 100 ms
    QElapsedTimer t;                                                         // 20261014 ZJH 计时
    t.start();
    const AcqRunResult res = runner.run(in, s_bNoStop);
    CHECK_FALSE(res.bOk);
    CHECK(res.strErr.contains(QStringLiteral("100")));
    CHECK(t.elapsed() < 1000);
    CHECK(dev.countOf(QStringLiteral("trig Cam1")) == 0);                   // 20261014 ZJH 延时被放开后不再拍
}

TEST_CASE("AcqSequenceRunner: a stale frame from before the trigger is not taken; the delayed frame is, with its latency") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.mapFrames[QStringLiteral("Cam1")] << quartz::foundation::nowUs() - 1000;   // 20261014 ZJH 上一拍晚到的帧
    dev.setNoFrame << QStringLiteral("Cam1");                                // 20261014 ZJH 这一拍不出帧
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})"));
    in.nImageTimeoutMs = 100;                                                // 20261014 ZJH 单张 100 ms
    const AcqRunResult res = runner.run(in, s_bNoStop);
    CHECK_FALSE(res.bOk);                                                    // 20261014 ZJH 陈帧不收
    CHECK(res.strErr.contains(QStringLiteral("no frame")));
    REQUIRE(res.vecImages.size() == 1);
    CHECK_FALSE(res.vecImages[0].bOk);

    dev.setNoFrame.clear();                                                  // 20261014 ZJH 这次戳后 30 ms 出帧
    dev.mapFrameDelayUs[QStringLiteral("Cam1")] = 30000;
    const AcqRunResult res2 = runner.run(in, s_bNoStop);
    INFO(res2.strErr.toStdString());
    REQUIRE(res2.bOk);
    REQUIRE(res2.vecImages.size() == 1);
    CHECK(res2.vecImages[0].nFrameUs - res2.vecImages[0].nTrigUs == 30000);   // 20261014 ZJH 出帧时延是这一帧的
}

TEST_CASE("AcqSequenceRunner: basic cameras get one unnamed image; the before-acquire hook runs before each trigger") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})"));
    in.lstBasicCameras = {QStringLiteral("Cam2")};                           // 20261014 ZJH 序列里没有 Cam2 的通道
    in.fnBeforeAcquire = [&dev](const QString& strCam, const QString& strImage, QString*) {   // 20261014 ZJH 上膛：记一条事件
        std::lock_guard<std::mutex> lk(dev.mutex);
        dev.note(QStringLiteral("arm %1 %2").arg(strCam, strImage));
        return true;
    };
    const AcqRunResult res = runner.run(in, s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    REQUIRE(res.vecImages.size() == 3);                                      // 20261014 ZJH 序列两张 + 基本一张（排在后面）
    CHECK(res.vecImages[0].strImage == QStringLiteral("A"));
    CHECK(res.vecImages[1].strImage == QStringLiteral("B"));
    CHECK(res.vecImages[2].strCamera == QStringLiteral("Cam2"));
    CHECK(res.vecImages[2].strImage.isEmpty());
    QStringList lstCam1;                                                     // 20261014 ZJH Cam1 的上膛与戳（按顺序）
    for (const QString& s : dev.texts()) {
        if (s.startsWith(QStringLiteral("arm Cam1")) || s == QStringLiteral("trig Cam1")) lstCam1 << s;
    }
    CHECK(lstCam1 == QStringList{QStringLiteral("arm Cam1 A"), QStringLiteral("trig Cam1"), QStringLiteral("arm Cam1 B"), QStringLiteral("trig Cam1")});
    CHECK(dev.countOf(QStringLiteral("arm Cam2 ")) == 1);                    // 20261014 ZJH 基本相机也上膛一次（图像名空）

    in.fnBeforeAcquire = [](const QString&, const QString& strImage, QString* pErr) {   // 20261014 ZJH B 上膛失败：不戳 B，整次失败点名
        if (strImage == QStringLiteral("B")) { *pErr = QStringLiteral("arm refused"); return false; }
        return true;
    };
    const int nTrigBefore = dev.countOf(QStringLiteral("trig Cam1"));        // 20261014 ZJH 之前戳过几次
    const AcqRunResult res2 = runner.run(in, s_bNoStop);
    CHECK_FALSE(res2.bOk);
    CHECK(res2.strErr.contains(QStringLiteral("arm refused")));
    CHECK(res2.strErr.contains(QStringLiteral("动作 3")));                    // 20261014 ZJH 点名第 3 个动作
    CHECK(dev.countOf(QStringLiteral("trig Cam1")) == nTrigBefore + 1);     // 20261014 ZJH 只戳了 A
}

TEST_CASE("AcqSequenceRunner: lanes run in parallel and six lanes meet at one barrier") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    QElapsedTimer t;                                                         // 20261014 ZJH 计时
    t.start();
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 150}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 150}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})")), s_bNoStop);
    REQUIRE(res.bOk);
    CHECK(t.elapsed() < 280);                                               // 20261014 ZJH 并行：两段 150 ms 不叠加（串行 ≥ 300 ms）

    // 20261014 ZJH 六条通道会合在一个屏障上：线程池起步 4 条，不按通道数加就有两条排队、四条在屏障上等死
    QString strJson = QStringLiteral(R"({"Lanes": [)");
    for (int k = 1; k <= 6; ++k) {
        strJson += QStringLiteral(R"(%1{"DeviceType": "ImageSource", "DeviceId": "Cam%2", "Actions": [{"Type": "Barrier", "Attributes": {"BarrierName": "All"}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "I%2"}}]})")
                       .arg(k == 1 ? QString() : QStringLiteral(",")).arg(k);
    }
    strJson += QStringLiteral("]}");
    AcqRunInput in = inputOf(seqOf(strJson.toUtf8().constData()));
    in.nTotalTimeoutMs = 2000;                                               // 20261014 ZJH 死锁会在 2 s 截止上失败
    const AcqRunResult res6 = runner.run(in, s_bNoStop);
    INFO(res6.strErr.toStdString());
    CHECK(res6.bOk);
    CHECK(res6.vecImages.size() == 6);
}

TEST_CASE("AcqSequenceRunner: the k-th meeting of a barrier pairs with the k-th of the other lane") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    // 20261014 ZJH 通道 2 第二次过 X 要等通道 1 拍完 A 后第二次到 X：B 一定在 A 之后戳
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 50}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})")), s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    const qint64 nA = dev.firstUs(QStringLiteral("trig Cam1"));              // 20261014 ZJH A 的戳
    const qint64 nB = dev.firstUs(QStringLiteral("trig Cam2"));              // 20261014 ZJH B 的戳
    REQUIRE(nA > 0);
    REQUIRE(nB > 0);
    CHECK(nB >= nA);
}

TEST_CASE("AcqSequenceRunner: an external halt condition releases the run like a stop") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 5000}}]}]})"));
    QElapsedTimer t;                                                         // 20261014 ZJH 计时
    t.start();
    in.fnHalt = [&t] { return t.elapsed() > 60; };                           // 20261014 ZJH 60 ms 后「端口在关门」
    const AcqRunResult res = runner.run(in, s_bNoStop);
    CHECK_FALSE(res.bOk);
    CHECK(res.strErr.contains(QStringLiteral("被停")));
    CHECK(t.elapsed() < 1000);
}

TEST_CASE("AcqSequenceRunner: the run template from a solution carries param sets and solution features; an unusable sequence is refused") {
    Solution sol;                                                            // 20261014 ZJH 方案
    QString strErr;                                                          // 20261014 ZJH 错误
    REQUIRE(sol.fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "t", "stations": [],
        "cameras": {"Cam1": {"features": {"ExposureTime": 1000}, "paramSets": {"Back": {"ExposureTime": 300}}}, "Cam2": {}},
        "acquisition": {"sequences": {
            "Good": {"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Back",
                                "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]},
            "Bad": {"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "CamX", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]}}}})").object(), &strErr));
    AcqRunInput in;                                                          // 20261014 ZJH 模板
    REQUIRE_MESSAGE(acqRunInputOf(sol, QStringLiteral("Good"), &in, &strErr), strErr.toStdString());
    CHECK(in.seq.strName == QStringLiteral("Good"));
    CHECK(in.mapParamSets.value(QStringLiteral("Cam1")).value(QStringLiteral("Back")).value(QStringLiteral("ExposureTime")) == QStringLiteral("300"));
    CHECK(in.mapSolutionFeatures.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("1000"));
    CHECK_FALSE(in.mapSolutionFeatures.contains(QStringLiteral("Cam2")));   // 20261014 ZJH 没有参数的相机不进表
    CHECK_FALSE(acqRunInputOf(sol, QStringLiteral("Bad"), &in, &strErr));   // 20261014 ZJH 相机不在方案：不可用
    CHECK(strErr.contains(QStringLiteral("CamX")));
    CHECK_FALSE(acqRunInputOf(sol, QStringLiteral("None"), &in, &strErr));  // 20261014 ZJH 没有这条
    CHECK(strErr.contains(QStringLiteral("None")));
}

TEST_CASE("AcqSequenceRunner: a lane busy in a slow write stops before its next action once another lane failed") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 假设备
    dev.setFailTrigger << QStringLiteral("Cam1");                            // 20261014 ZJH Cam1 一戳就失败
    dev.mapWriteDelayMs[QStringLiteral("Cam2")] = 150;                       // 20261014 ZJH Cam2 写参要 150 ms
    dev.mapParams[QStringLiteral("Cam2")][QStringLiteral("Gain")] = QStringLiteral("1");
    AcqSequenceRunner runner(&dev);                                          // 20261014 ZJH 被测
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 3}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})")), s_bNoStop);
    CHECK_FALSE(res.bOk);
    CHECK(dev.countOf(QStringLiteral("trig Cam2")) == 0);                    // 20261014 ZJH 写完看到已放开：不再往下戳
    CHECK(dev.mapParams.value(QStringLiteral("Cam2")).value(QStringLiteral("Gain")) == QStringLiteral("1"));   // 20261014 ZJH 写了的照样回滚
}

TEST_CASE("AcqSequenceRunner: an ExcludeFromRollback write cancels the earlier rollback of the same parameter or light channel") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 B-m2
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("Gain")] = QStringLiteral("1");
    dev.mapLights[QStringLiteral("IO1")][0] = 0;
    AcqSequenceRunner runner(&dev);
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Back", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 500, "ExcludeFromRollback": true}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 6, "ExcludeFromRollback": true}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 500}},
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 700, "ExcludeFromRollback": true}}]}]})"));
    in.mapParamSets[QStringLiteral("Cam1")][QStringLiteral("Back")] = {{QStringLiteral("Gain"), QStringLiteral("2")}};   // 20261014 ZJH 参数集里也写过 Gain
    const AcqRunResult res = runner.run(in, s_bNoStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("500"));   // 20261014 ZJH 留着排除回滚的值
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("Gain")) == QStringLiteral("6"));            // 20261014 ZJH 参数集的回滚项也作废
    CHECK(dev.mapLights.value(QStringLiteral("IO1")).value(0) == 700);                                                  // 20261014 ZJH 光源同理
}

TEST_CASE("AcqSequenceRunner: a light that cannot be read is not written and fails the lane") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 B-m1
    dev.setFailReadLight << QStringLiteral("IO1");
    AcqSequenceRunner runner(&dev);
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [{"Type": "SetLight", "Attributes": {"Channel": 1, "Level": 300}}]}]})")), s_bNoStop);
    CHECK_FALSE(res.bOk);
    CHECK(res.strErr.contains(QStringLiteral("light read refused")));
    CHECK(dev.firstUs(QStringLiteral("light IO1 1=300")) < 0);               // 20261014 ZJH 没写（读不出原值就不改）
}

TEST_CASE("AcqSequenceRunner: a failed parameter write is still rolled back; a failed rollback is reported, kept and redone before the next run unless someone changed the value") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 B-m1 / A-M4
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("Gain")] = QStringLiteral("1");
    dev.setFailWriteValue << QStringLiteral("Cam1|Gain=3");                  // 20261014 ZJH 写 3 失败
    AcqSequenceRunner runner(&dev);
    const AcqSequence seqGain = seqOf(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 3}}]}]})");
    const AcqRunResult res = runner.run(inputOf(seqGain), s_bNoStop);
    CHECK_FALSE(res.bOk);
    CHECK(dev.countOf(QStringLiteral("w Cam1 Gain=1")) == 1);                // 20261014 ZJH 写失败的那一项照样回滚一次
    CHECK(res.lstRollbackErrs.isEmpty());

    dev.setFailWriteValue.clear();                                           // 20261014 ZJH 回滚写不进：报、留着
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.setFailWriteValue << QStringLiteral("Cam1|ExposureTime=1000");
    const AcqSequence seqExp = seqOf(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}}]}]})");
    const AcqRunResult res2 = runner.run(inputOf(seqExp), s_bNoStop);
    CHECK(res2.bOk);
    REQUIRE(res2.lstRollbackErrs.size() == 1);
    CHECK(res2.lstRollbackErrs[0].contains(QStringLiteral("ExposureTime")));
    CHECK(runner.pendingUndoCount() == 1);
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("800"));   // 20261014 ZJH 停在序列的值
    dev.setFailWriteValue.clear();                                           // 20261014 ZJH 下一次开跑前补写（还停在 800）
    const AcqRunResult res3 = runner.run(inputOf(seqGain), s_bNoStop);
    CHECK(res3.bOk);
    CHECK(runner.pendingUndoCount() == 0);
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("1000"));

    dev.setFailWriteValue << QStringLiteral("Cam1|ExposureTime=1000");      // 20261014 ZJH 再来一次没回成，但期间有人改成 4000：以人为准，不补
    runner.run(inputOf(seqExp), s_bNoStop);
    CHECK(runner.pendingUndoCount() == 1);
    dev.setFailWriteValue.clear();
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("4000");
    runner.run(inputOf(seqGain), s_bNoStop);
    CHECK(runner.pendingUndoCount() == 0);
    CHECK(dev.mapParams.value(QStringLiteral("Cam1")).value(QStringLiteral("ExposureTime")) == QStringLiteral("4000"));
}

TEST_CASE("AcqSequenceRunner: on stop with the control lock taken, the rollback tries each item once instead of waiting") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 A-I2
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("ExposureTime")] = QStringLiteral("1000");
    dev.mapParams[QStringLiteral("Cam1")][QStringLiteral("Gain")] = QStringLiteral("1");
    AcqSequenceRunner runner(&dev);
    std::atomic<bool> bStop{false};                                          // 20261014 ZJH 停止标志
    std::thread th([&dev, &bStop] { QThread::msleep(100); dev.bBusyNow.store(true); bStop.store(true); });   // 20261014 ZJH 100 ms 后锁被占、按停
    QElapsedTimer t;
    t.start();
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
        {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 3}},
        {"Type": "Delay", "Attributes": {"Milliseconds": 5000}}]}]})")), bStop);
    th.join();
    CHECK_FALSE(res.bOk);
    CHECK(t.elapsed() < 600);                                                // 20261014 ZJH 两项回滚各等满 1 s 就要 2 s 多
    CHECK(res.lstRollbackErrs.size() == 2);                                  // 20261014 ZJH 没回成的点名
    CHECK(runner.pendingUndoCount() == 2);                                   // 20261014 ZJH 留着下一次补
    dev.bBusyNow.store(false);
}

TEST_CASE("AcqSequenceRunner: an image failing because another lane already failed is marked released") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 A-M3
    dev.setFailTrigger << QStringLiteral("Cam1");
    dev.setNoFrame << QStringLiteral("Cam2");
    AcqSequenceRunner runner(&dev);
    AcqRunInput in = inputOf(seqOf(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 60}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})"));
    in.nImageTimeoutMs = 3000;                                               // 20261014 ZJH Cam2 一直等帧，直到被放开
    const AcqRunResult res = runner.run(in, s_bNoStop);
    CHECK_FALSE(res.bOk);
    REQUIRE(res.vecImages.size() == 2);
    CHECK_FALSE(res.vecImages[0].bReleased);                                 // 20261014 ZJH Cam1 自己戳失败
    CHECK(res.vecImages[1].bReleased);                                       // 20261014 ZJH Cam2 是被放开连带的
    CHECK(res.strErr.contains(QStringLiteral("trigger refused")));           // 20261014 ZJH 整次原因是 Cam1 的
}

// 20261014 ZJH 评审 A-I3：两次执行各三条通道、开头各延时 300 ms 再会合——在途通道数累计加线程上限时两次真并行（各约 300 ms）；
// 变异 F-R9 存活后改：只按本次通道数加上限时上限停在 4，后起的那次有两条通道排在队里、等前一次做完才起，要 600 ms 多（原来只核「不互等到截止」照不出）
TEST_CASE("AcqSequenceRunner: two runs at the same time on one runner, each with lanes meeting at a barrier, both finish") {
    FakeAcqDevices dev;                                                      // 20261014 ZJH 评审 A-I3
    AcqSequenceRunner runner(&dev);
    const char* pszSeq = R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "%1a", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 300}}, {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "%1b", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 300}}, {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "b"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "%1c", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 300}}, {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "c"}}]}]})";
    for (int nRound = 0; nRound < 3; ++nRound) {                             // 20261014 ZJH 多来几轮，起跑时刻错开
        AcqRunInput inA = inputOf(seqOf(QString::fromUtf8(pszSeq).arg(QStringLiteral("A")).toUtf8().constData()));
        AcqRunInput inB = inputOf(seqOf(QString::fromUtf8(pszSeq).arg(QStringLiteral("B")).toUtf8().constData()));
        inA.nTotalTimeoutMs = 3000;
        inB.nTotalTimeoutMs = 3000;
        AcqRunResult resA, resB;                                             // 20261014 ZJH 两次的结果
        std::thread thA([&] { resA = runner.run(inA, s_bNoStop); });
        std::thread thB([&] { resB = runner.run(inB, s_bNoStop); });
        thA.join();
        thB.join();
        INFO("round " << nRound << ": " << resA.strErr.toStdString() << " | " << resB.strErr.toStdString());
        CHECK(resA.bOk);
        CHECK(resB.bOk);
        CHECK(resA.nElapsedUs < 520000);                                     // 20261014 ZJH 两次真并行：各约 300 ms（排队串行时后起的要 600 ms 多）
        CHECK(resB.nElapsedUs < 520000);
    }
}

// 20261014 ZJH 评审 A-I2（变异 F-R2 存活后补）：没按停、控制锁一直被占时，回滚也只花总预算——用完之后剩下的每项只试一片、算没回成并留作补写；
// 没有预算时五项各等满 1 s，要 5 s 多
TEST_CASE("AcqSequenceRunner: with the control lock taken and no stop, the rollback gives up waiting once its budget is spent") {
    FakeAcqDevices dev;
    const QStringList lstKeys = {QStringLiteral("K1"), QStringLiteral("K2"), QStringLiteral("K3"), QStringLiteral("K4"), QStringLiteral("K5")};
    for (const QString& k : lstKeys) dev.mapParams[QStringLiteral("Cam1")][k] = QStringLiteral("1");   // 20261014 ZJH 原值都是 1
    AcqSequenceRunner runner(&dev);
    const std::atomic<bool> bStop{false};                                    // 20261014 ZJH 不按停
    std::thread th([&dev] { QThread::msleep(150); dev.bBusyNow.store(true); });   // 20261014 ZJH 写完之后、回滚之前锁被占
    QElapsedTimer t;
    t.start();
    const AcqRunResult res = runner.run(inputOf(seqOf(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "K1", "ParameterValue": 2}},
        {"Type": "SetParameter", "Attributes": {"ParameterName": "K2", "ParameterValue": 2}},
        {"Type": "SetParameter", "Attributes": {"ParameterName": "K3", "ParameterValue": 2}},
        {"Type": "SetParameter", "Attributes": {"ParameterName": "K4", "ParameterValue": 2}},
        {"Type": "SetParameter", "Attributes": {"ParameterName": "K5", "ParameterValue": 2}},
        {"Type": "Delay", "Attributes": {"Milliseconds": 300}}]}]})")), bStop);
    th.join();
    const qint64 nMs = t.elapsed();                                          // 20261014 ZJH 整次（含回滚）
    INFO(nMs);
    INFO(res.lstRollbackErrs.join(QStringLiteral(" | ")).toStdString());
    CHECK(res.bOk);                                                          // 20261014 ZJH 动作都走完了；回滚没回全另报
    CHECK(nMs < 4300);                                                       // 20261014 ZJH 预算 2 s + 写与延时；没有预算要 5.3 s
    CHECK(res.lstRollbackErrs.size() >= 2);                                  // 20261014 ZJH 预算用完之后的几项没回成
    CHECK(runner.pendingUndoCount() == static_cast<int>(res.lstRollbackErrs.size()));   // 20261014 ZJH 没回成的都留作补写
    dev.bBusyNow.store(false);
}
