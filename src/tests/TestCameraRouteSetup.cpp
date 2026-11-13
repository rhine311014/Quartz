// 20261111 ZJH 相机路各自的调机图（B4）：标定向导取底图那一段 calibBaseFrame——先看编辑器给的「这台相机所在那一路的调机图」，空才退回
// calibFrameOfCamera（老办法）并按老逻辑置回退标志。编辑器那头（setupFrameOfCamera）的场景在 TestToolFlowUi（camiface）
#include <doctest/doctest.h>
#include "CalibWizardLogic.h"
#include <QString>
using namespace quartz::ui;

namespace {
// 20261111 ZJH 一帧（只有相机名；不带像素：本用例只比句柄）
quartz::abi::FramePtr camFrame(const QString& strCam) {
    auto p = std::make_shared<quartz::abi::Frame>();   // 20261111 ZJH 新帧
    p->strCamera = strCam;                             // 20261111 ZJH 相机名
    return p;                                          // 20261111 ZJH 交回（非 const 隐式转只读）
}
}   // namespace

TEST_CASE("calibBaseFrame: a pinned frame of the camera's route wins and never raises the fallback note; otherwise the old calibFrameOfCamera rules (and its note) apply") {
    const QString strA = QStringLiteral("CamA"), strB = QStringLiteral("CamB");   // 20261111 ZJH 两台相机
    const quartz::abi::FramePtr pPinA = camFrame(strA);    // 20261111 ZJH 第一路那台钉的帧
    const quartz::abi::FramePtr pPinB = camFrame(strB);    // 20261111 ZJH 第 2 路那台钉的帧
    // 20261111 ZJH 站里的帧：主帧 CamA，同组挂 CamB
    auto pMain = std::make_shared<quartz::abi::Frame>();
    pMain->strCamera = strA;
    const quartz::abi::FramePtr pPeerB = camFrame(strB);
    pMain->vecPeers.push_back(pPeerB);
    const quartz::abi::FramePtr pGroup = pMain;
    bool bFb = true;
    // 20261111 ZJH ① 标第一路那台相机：接口给了它那一路的帧 → 用它、不提示
    CHECK(calibBaseFrame(pPinA, pGroup, strA, &bFb) == pPinA);
    CHECK_FALSE(bFb);
    // 20261111 ZJH ② 标其它相机、那一路有钉住的帧 → 用它、不提示（站里的帧是什么都不看）
    bFb = true;
    CHECK(calibBaseFrame(pPinB, pGroup, strB, &bFb) == pPinB);
    CHECK_FALSE(bFb);
    bFb = false;
    CHECK(calibBaseFrame(pPinB, camFrame(QString()), strB, &bFb) == pPinB);   // 站里的是来源不明的无名单帧也一样：用钉住的
    CHECK_FALSE(bFb);
    // 20261111 ZJH ③ 标其它相机、那一路没钉到帧：退回老办法——站里的同组帧里挑得到就用它（不提示）
    bFb = true;
    CHECK(calibBaseFrame(quartz::abi::FramePtr(), pGroup, strB, &bFb) == pPeerB);
    CHECK_FALSE(bFb);
    // 20261111 ZJH ④ 标其它相机、那一路没钉到帧、站里的帧也没有它：用站里的帧并置回退标志（「这一轮没有它的图」）
    const quartz::abi::FramePtr pOnlyA = camFrame(strA);
    bFb = false;
    CHECK(calibBaseFrame(quartz::abi::FramePtr(), pOnlyA, strB, &bFb) == pOnlyA);
    CHECK(bFb);
    // 20261111 ZJH ⑤ 来源不明的无名单帧：照旧置回退标志
    const quartz::abi::FramePtr pNameless = camFrame(QString());
    bFb = false;
    CHECK(calibBaseFrame(quartz::abi::FramePtr(), pNameless, strB, &bFb) == pNameless);
    CHECK(bFb);
    // 20261111 ZJH ⑥ 没指定相机（单相机工位）：原样交站里的帧、不置，不看接口给的帧
    bFb = true;
    CHECK(calibBaseFrame(pPinB, pNameless, QString(), &bFb) == pNameless);
    CHECK_FALSE(bFb);
    // 20261111 ZJH ⑦ 两边都没有：空、不置
    bFb = true;
    CHECK(calibBaseFrame(quartz::abi::FramePtr(), quartz::abi::FramePtr(), strB, &bFb) == nullptr);
    CHECK_FALSE(bFb);
}
