// 20261011 ZJH Q2c-T9：装配主干拍照时按当前品种取 Mark 模板（设计 §10）。假位置端口记下收到的请求：
// 拍照请求带的品种号 = 装配定义里的当前品种（Q1 写死 −1，「品种模板在 Q2」）；换了品种下一拍跟着换。
// 不分品种的 Mark 节点收到品种号也无妨——BvRoughLocateTool 只在节点有品种模板时才按品种取（hasProductSets），否则用顶层。
#include <doctest/doctest.h>
#include "AsmRuntime.h"
#include "AsmStepCore.h"
#include "AssemblyDef.h"
#include "IPositionPort.h"

#include <QDir>
#include <QTemporaryDir>
#include <atomic>

using namespace quartz;
using namespace quartz::assembly;

namespace {
// 20261011 ZJH 假位置端口：记下请求，每个位置都回「定位成了」
class RecordingPort : public align::IPositionPort {
public:
    QVector<align::PosRequest> vecSeen;   // 收到的请求（最后一次）
    bool isReady(const QString&, const std::atomic<bool>&, QString*) override { return true; }
    bool snapAndSearch(const QVector<align::PosRequest>& vecReq, QVector<align::PosResult>* pOut, const std::atomic<bool>&, int, QString*) override {
        vecSeen = vecReq;
        if (pOut) {
            pOut->clear();
            for (const align::PosRequest& q : vecReq) {
                align::PosResult r;
                r.nPosition = q.nPosition;
                r.eSnap = align::PosSnapStatus::Ok;
                r.bOk = true;
                r.dScore = 0.9;
                pOut->push_back(r);
            }
        }
        return true;
    }
    bool setExposure(const align::PosExposure&, const std::atomic<bool>&, QString*) override { return true; }
    bool imageSize(const QString&, int* pW, int* pH, const std::atomic<bool>&, QString*) override {
        if (pW) *pW = 640;
        if (pH) *pH = 480;
        return true;
    }
    bool hasProductTemplate(const QString&, const QString&, int, const std::atomic<bool>&, QString*) override { return true; }
};
// 20261011 ZJH 两个品种（A、B）、当前 B；一个目标位置、一个对象位置
AssemblyDef productDef() {
    AssemblyDef d;
    d.lstProducts = QStringList{QStringLiteral("A"), QStringLiteral("B")};
    d.nProduct = 1;
    for (bool bTarget : {true, false}) {
        AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
        pos.strCamera = QStringLiteral("相机1");
        pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
        pos.nPoint = 1;
        pos.strStation = bTarget ? QStringLiteral("装配1·左目标") : QStringLiteral("装配1·左对象");
        d.vecPositions.push_back(pos);
    }
    return d;
}
}   // namespace

TEST_CASE("Q2c-T9 装配主干：拍照请求带当前品种（按品种的 Mark 取那一品种的模板），换品种下一拍跟着换") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AssemblyDef def = productDef();
    AsmRuntime rt(QStringLiteral("装配1"), def, tmp.path());
    RecordingPort port;
    rt.setPositionPort(&port);
    std::atomic_bool bStop{false};
    AsmCaptureResult res;
    REQUIRE(capturePositions(rt, def.vecPositions, AsmShot::Target, 1000, bStop, &res));
    REQUIRE(port.vecSeen.size() == 2);
    CHECK(port.vecSeen[0].nProduct == 1);   // 20261011 ZJH 当前品种 B（下标 1）
    CHECK(port.vecSeen[1].nProduct == 1);
    // 20261011 ZJH 换到品种 A：下一拍请求跟着带 0
    AssemblyDef defA = def;
    defA.nProduct = 0;
    rt.setDef(defA);
    REQUIRE(capturePositions(rt, def.vecPositions, AsmShot::Object, 1000, bStop, &res));
    REQUIRE(port.vecSeen.size() == 2);
    CHECK(port.vecSeen[0].nProduct == 0);
}
