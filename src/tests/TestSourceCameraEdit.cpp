// 20261026 ZJH P2-c3「图像源」页就地改相机的写口（SourceCameraEdit）：假钩子 + 内存方案 + 真撤销会话
#include <doctest/doctest.h>

#include "Solution.h"
#include "SourceCameraEdit.h"
#include "UndoSession.h"

#include <QHash>
#include <QJsonObject>
#include <QStringList>

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

// 20261026 ZJH 一份只有 cameras 段的方案：CamA 曝光 8000（数）
qv::Solution camSolution() {
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("相机"));   // 20261026 ZJH 空方案
    QJsonObject feat;                                                       // 20261026 ZJH 方案里的相机参数
    feat.insert(QStringLiteral("ExposureTime"), 8000);
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    cam.insert(QStringLiteral("features"), feat);
    sol.cameras.insert(QStringLiteral("CamA"), cam);
    return sol;   // 20261026 ZJH 交回
}

// 20261026 ZJH 方案里 CamA 的某个键
QJsonValue planOf(const qv::Solution& sol, const QString& strKey) {
    return sol.cameras.value(QStringLiteral("CamA")).toObject().value(QStringLiteral("features")).toObject().value(strKey);
}

}   // namespace

TEST_CASE("P2-c3 source camera edit: refuses a camera missing from the solution and a missing camera hook; without a session it just applies; when the camera cannot be read back the undo sends the solution's old value; after an undo the after-put hook fires") {
    qv::Solution sol = camSolution();
    QStringList lstSent;   // 20261026 ZJH 下发记录
    int nAfterPut = 0;     // 20261026 ZJH 撤 / 重做后叫了几次
    SourceCameraHooks hooks;
    hooks.fnApplyLive = [&lstSent](const QString& strCam, const QString& strKey, const QString& strValue, QString*) {
        lstSent << strCam + QLatin1Char('/') + strKey + QLatin1Char('=') + strValue;
        return true;
    };
    hooks.fnAfterPut = [&nAfterPut](const QString&) { ++nAfterPut; };
    QString strMsg;
    // 20261026 ZJH 方案里没有这台相机：拒、说清
    CHECK_FALSE(writeSourceCameraFeature(sol, nullptr, hooks, QStringLiteral("CamZ"), QStringLiteral("ExposureTime"), QStringLiteral("5000"), QStringLiteral("曝光"), &strMsg));
    CHECK(strMsg.contains(QStringLiteral("CamZ")));
    CHECK(lstSent.isEmpty());
    // 20261026 ZJH 没接相机：拒
    SourceCameraHooks noCam;
    CHECK_FALSE(writeSourceCameraFeature(sol, nullptr, noCam, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("5000"), QStringLiteral("曝光"), &strMsg));
    CHECK(planOf(sol, QStringLiteral("ExposureTime")).toDouble() == 8000.0);
    // 20261026 ZJH 没会话：照写，不登记
    UndoSession session(sol);
    REQUIRE(writeSourceCameraFeature(sol, nullptr, hooks, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("6000"), QStringLiteral("曝光"), &strMsg));
    CHECK(planOf(sol, QStringLiteral("ExposureTime")).toVariant().toString() == QStringLiteral("6000"));
    CHECK(session.stack()->count() == 0);
    // 20261026 ZJH 相机读不回（没给 fnFeatureInfo）：撤销下发方案里的原值
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("7000"), QStringLiteral("曝光"), &strMsg));
    REQUIRE(session.stack()->count() == 1);
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(lstSent.last() == QStringLiteral("CamA/ExposureTime=6000"));   // 20261026 ZJH 方案原值
    CHECK(planOf(sol, QStringLiteral("ExposureTime")).toVariant().toString() == QStringLiteral("6000"));
    CHECK(nAfterPut == 1);
    // 20261026 ZJH 写同一个值：不登记（没变）
    REQUIRE(session.stack()->index() == 0);   // 20261026 ZJH 撤完回到栈底
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("6000"), QStringLiteral("曝光"), &strMsg));
    CHECK(session.stack()->index() == 0);     // 20261026 ZJH 没压新的一步
    CHECK(session.canRedo());                 // 20261026 ZJH 重做尾巴也没被截掉
}

TEST_CASE("P2-c3 review: the merge key is per camera and parameter (exposure then gain is two steps, CamA and CamB never merge, the same one within 1 s merges); an undo the camera refuses still puts the solution back with a warning; a camera already at the new value with a different solution value is recorded; 8000.0000 equals 8000") {
    qv::Solution sol = camSolution();
    QJsonObject camB = sol.cameras.value(QStringLiteral("CamA")).toObject();   // 20261026 ZJH 第二台同样的
    sol.cameras.insert(QStringLiteral("CamB"), camB);
    QHash<QString, QString> mapCam{{QStringLiteral("CamA/ExposureTime"), QStringLiteral("8000")}, {QStringLiteral("CamB/ExposureTime"), QStringLiteral("8000")},
                                   {QStringLiteral("CamA/Gain"), QStringLiteral("2")}};   // 20261026 ZJH 相机此刻
    bool bReject = false;   // 20261026 ZJH 相机此刻拒收
    SourceCameraHooks hooks;   // 20261026 ZJH 假相机
    hooks.fnFeatureInfo = [&mapCam](const QString& strCam, const QString& strKey, qv::FeatureInfo* pOut, QString*) {
        const QString k = strCam + QLatin1Char('/') + strKey;   // 20261026 ZJH 键
        if (!mapCam.contains(k)) return false;
        pOut->strValue = mapCam.value(k);   // 20261026 ZJH 此刻的值
        return true;
    };
    hooks.fnApplyLive = [&mapCam, &bReject](const QString& strCam, const QString& strKey, const QString& strValue, QString* pErr) {
        if (bReject) {   // 20261026 ZJH 掉线了
            if (pErr) *pErr = QStringLiteral("offline");
            return false;
        }
        mapCam.insert(strCam + QLatin1Char('/') + strKey, strValue);   // 20261026 ZJH 收下
        return true;
    };
    UndoSession session(sol);
    qint64 nNowMs = 10000;   // 20261026 ZJH 假钟（毫秒）
    session.setClockFn([&nNowMs] { return nNowMs; });
    QString strMsg;
    QString strWhy;
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("5000"), QStringLiteral("曝光"), &strMsg));
    nNowMs += 200;
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamA"), QStringLiteral("Gain"), QStringLiteral("3"), QStringLiteral("增益"), &strMsg));
    CHECK(session.stack()->count() == 2);   // 20261026 ZJH 曝光与增益各一步
    nNowMs += 200;
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamB"), QStringLiteral("ExposureTime"), QStringLiteral("5000"), QStringLiteral("曝光"), &strMsg));
    CHECK(session.stack()->count() == 3);   // 20261026 ZJH 另一台相机不合进来
    nNowMs += 200;
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamB"), QStringLiteral("ExposureTime"), QStringLiteral("5200"), QStringLiteral("曝光"), &strMsg));
    CHECK(session.stack()->count() == 3);   // 20261026 ZJH 同一台同一个参数 1 s 内：合进上一步
    // 20261026 ZJH 撤销时相机掉线：方案照样放回（以方案为准）、交回告警、栈照常往下撤
    bReject = true;
    REQUIRE(session.undo(&strWhy));
    CHECK(planOf(sol, QStringLiteral("ExposureTime")).toVariant().toString() == QStringLiteral("5000"));   // 20261026 ZJH CamA 没动（撤的是 CamB 那一步）
    CHECK(sol.cameras.value(QStringLiteral("CamB")).toObject().value(QStringLiteral("features")).toObject().value(QStringLiteral("ExposureTime")).toDouble() == 8000.0);   // 20261026 ZJH CamB 方案放回
    CHECK(session.stack()->index() == 2);   // 20261026 ZJH 撤成了
    bReject = false;
    // 20261026 ZJH 相机已经是新值（别处刚下发过）、方案还是旧的：也登记（方案变了）
    mapCam.insert(QStringLiteral("CamA/ExposureTime"), QStringLiteral("6000"));
    nNowMs += 5000;
    const int nIdx = session.stack()->index();
    REQUIRE(writeSourceCameraFeature(sol, &session, hooks, QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("6000"), QStringLiteral("曝光"), &strMsg));
    CHECK(session.stack()->index() == nIdx + 1);
    // 20261026 ZJH 数按数比
    CHECK(sameFeatureValue(QStringLiteral("8000.0000"), QStringLiteral("8000")));
    CHECK_FALSE(sameFeatureValue(QStringLiteral("8000.5"), QStringLiteral("8000")));
    CHECK(sameFeatureValue(QStringLiteral("Mono8"), QStringLiteral("Mono8")));
}
