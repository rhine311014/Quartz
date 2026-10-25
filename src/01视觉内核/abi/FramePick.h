#pragma once
// 20261026 ZJH P2-c1（设计 2026-10-26-quartz-p2c-multicam-design 裁定 P2c-4）：这一轮里某台相机的帧——图像源算子与编辑区取样共用这一处判法
// （评审 I2：取样原来不认图像源的「相机」，没试跑时取到主相机的像素）。只读帧的公开字段、内联：算子插件照样能用，不碰布局
#include "Frame.h"
#include <QString>

namespace quartz::abi {

// 20261026 ZJH strCamera 那台的帧：空 = 主帧；先看主帧、再看同组的（Frame::vecPeers）。来源不明的单帧（没有相机名、没有同组：
// 编辑区拿盘上的图试跑）照用主帧；都对不上交回空（配错了相机要看得见，不悄悄拿别的相机的图）
inline const Frame* frameOfCamera(const Frame* pMain, const QString& strCamera) {
    if (!pMain) return nullptr;   // 20261026 ZJH 没帧
    if (strCamera.isEmpty() || pMain->strCamera == strCamera) return pMain;   // 20261026 ZJH 空 / 主帧就是它
    for (const auto& pPeer : pMain->vecPeers) {
        if (pPeer && pPeer->strCamera == strCamera) return pPeer.get();   // 20261026 ZJH 同组里那台
    }
    if (pMain->vecPeers.empty() && pMain->strCamera.isEmpty()) return pMain;   // 20261026 ZJH 来源不明的单帧
    return nullptr;   // 20261026 ZJH 这一轮没有它的图
}

}   // namespace quartz::abi
