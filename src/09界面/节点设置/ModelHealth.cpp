// 20260919 ZJH 模型区体检：见 ModelHealth.h 头注
#include "ModelHealth.h"

#include <QtGlobal>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260919 ZJH 体检只要"量级对不对"。长边缩到 1024：拖框时这个函数每次都要重跑，
// 20 MP 上做一次 Sobel 要上百毫秒，手感会明显发黏
constexpr Hlong kMaxSide = 1024;
// 算"边缘占比"时的幅值阈。与 38边缘图 节点的缺省 edgeThreshold 取同一个数——
// 两处说的都是"多亮才算一个边缘像素"，口径不一致会让同一张图在两个地方给出对不上的结论
constexpr double kEdgeThreshold = 30.0;
// 20260919 ZJH 三条判据的阈值。都不是拍脑袋：
//   · 反差 12 —— 8 位图上低于这个数，人眼在屏幕上已经分不出区域边界了，算子更别想；
//   · 边缘占比下限 1% —— 一块 200×200 的框里少于 400 个边缘点，模型点数会少到位姿约束不住；
//   · 边缘占比上限 35% —— 超过这个数基本只有一种情况：框进了纹理/噪点。09-17 那个点阵件就是这样
//     被训出 549243 个模型点的（训练"成功"，跑起来又慢又不准）
constexpr double kContrastLow = 12.0;
constexpr double kEdgeRatioLow = 0.01;
constexpr double kEdgeRatioHigh = 0.35;

double tupleAt(const HalconCpp::HTuple& ht, Hlong i = 0, double dFallback = 0.0) {
    return (ht.Length() > i) ? ht[i].D() : dFallback;
}

}   // namespace

ModelHealth checkModelRoi(const HalconCpp::HImage& hoImage, const QVariantMap& roi) {
    ModelHealth out;
    if (!hoImage.IsInitialized()) {
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "还没有工作图，量不了");
        return out;
    }
    const QLatin1String kR1("r1"), kC1("c1"), kR2("r2"), kC2("c2");
    if (!roi.contains(kR1) || !roi.contains(kC1) || !roi.contains(kR2) || !roi.contains(kC2)) {
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "还没框模型区");
        return out;
    }
    try {
        HalconCpp::HImage img = hoImage;
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        const Hlong nW = img.Width().L(), nH = img.Height().L();
        if (nW < 8 || nH < 8) {
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "图太小，量不了");
            return out;
        }
        // 缩图。框的四个数要按同一个比例跟着缩，否则量的就不是用户框的那一块了
        const double dScale = qMin(1.0, static_cast<double>(kMaxSide) / static_cast<double>(qMax(nW, nH)));
        HalconCpp::HImage imgSmall = img;
        if (dScale < 1.0) {
            const Hlong nSW = qMax<Hlong>(8, static_cast<Hlong>(std::lround(nW * dScale)));
            const Hlong nSH = qMax<Hlong>(8, static_cast<Hlong>(std::lround(nH * dScale)));
            imgSmall = img.ZoomImageSize(nSW, nSH, HalconCpp::HString("weighted"));
        }
        const double dSW = static_cast<double>(imgSmall.Width().L());
        const double dSH = static_cast<double>(imgSmall.Height().L());

        double dR1 = roi.value(kR1).toDouble() * dScale;
        double dC1 = roi.value(kC1).toDouble() * dScale;
        double dR2 = roi.value(kR2).toDouble() * dScale;
        double dC2 = roi.value(kC2).toDouble() * dScale;
        if (dR1 > dR2) std::swap(dR1, dR2);
        if (dC1 > dC2) std::swap(dC1, dC2);
        dR1 = qBound(0.0, dR1, dSH - 1.0);
        dR2 = qBound(0.0, dR2, dSH - 1.0);
        dC1 = qBound(0.0, dC1, dSW - 1.0);
        dC2 = qBound(0.0, dC2, dSW - 1.0);
        if (dR2 - dR1 < 2.0 || dC2 - dC1 < 2.0) {
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框太小了，量不出东西");
            return out;
        }

        HalconCpp::HRegion regIn;
        regIn.GenRectangle1(dR1, dC1, dR2, dC2);
        // 20260919 ZJH 「区域外」取整幅减去框（大恒那一手的口径）。不取"框周围一圈"：
        // 一圈多宽是个要调的参数，而现场真正在问的是"这块有没有从整个画面里凸出来"
        HalconCpp::HRegion regFull;
        regFull.GenRectangle1(0.0, 0.0, dSH - 1.0, dSW - 1.0);
        const HalconCpp::HRegion regOut = regFull.Difference(regIn);

        HalconCpp::HTuple htDevIn, htDevOut;
        const HalconCpp::HTuple htMeanIn = regIn.Intensity(imgSmall, &htDevIn);
        const HalconCpp::HTuple htMeanOut = regOut.Intensity(imgSmall, &htDevOut);
        out.dContrast = std::fabs(tupleAt(htMeanIn) - tupleAt(htMeanOut));

        // 边缘：只在框里量。sum_sqrt 而不是 sum_abs——体检要各方向一视同仁，
        // 而 sum_abs 对 45° 方向会高估约 40%（见 38边缘图 的同名参数说明）
        const HalconCpp::HImage imgAmp = imgSmall.SobelAmp(HalconCpp::HString("sum_sqrt"), 3);
        const HalconCpp::HImage imgAmpIn = imgAmp.ReduceDomain(regIn);
        const HalconCpp::HTuple htAreaIn = regIn.Area();
        const double dAreaIn = tupleAt(htAreaIn, 0, 0.0);
        if (dAreaIn <= 0.0) {
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框是空的，量不出东西");
            return out;
        }
        const HalconCpp::HTuple htEdgeArea = imgAmpIn.Threshold(kEdgeThreshold, 255.0).Area();
        out.dEdgeRatio = tupleAt(htEdgeArea, 0, 0.0) / dAreaIn;

        // 95 分位：直方图从高灰度往回累到 5% 为止。比直接取最大值稳——
        // 一两个坏点就能把最大值顶到 255，而那说明不了这块整体有没有边缘
        HalconCpp::HTuple htRel;
        const HalconCpp::HTuple htAbs = imgAmp.GrayHisto(regIn, &htRel);
        double dAcc = 0.0;
        out.dEdgeP95 = 0.0;
        for (Hlong i = 255; i >= 0; --i) {
            dAcc += tupleAt(htAbs, i, 0.0);
            if (dAcc >= dAreaIn * 0.05) { out.dEdgeP95 = static_cast<double>(i); break; }
        }

        out.bValid = true;
        // ---- 判词。顺序有讲究：先说最致命的 ----
        if (out.dEdgeRatio > kEdgeRatioHigh) {
            // 20260919 ZJH 这一条专照 09-17 那个坑：点阵纹理件框进去训出 549243 个模型点，
            // 训练"成功"了、跑起来又慢又不准。它不是"建不出来"，而是"建出来的是一堆纹理"
            out.bWarn = true;
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框里 %1% 的像素都是边缘——多半框进了纹理或噪点。"
                                            "这样训出来的模型点会非常多、找得慢还不准，"
                                            "换一块轮廓干净的地方，或在专家档把「纹理模板」打开")
                                 .arg(qRound(out.dEdgeRatio * 100.0));
        } else if (out.dEdgeRatio < kEdgeRatioLow && out.dContrast < kContrastLow) {
            out.bWarn = true;
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "这块既没什么边缘（%1%），跟周围也几乎一样亮（差 %2 灰阶）——"
                                            "做不出稳的模型。换一块有明显轮廓的地方，或者调光")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        } else if (out.dEdgeRatio < kEdgeRatioLow) {
            out.bWarn = true;
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框里边缘太少（%1%）：形状匹配匹的是轮廓，"
                                            "把要找的那个特征的轮廓边框进来")
                                 .arg(qRound(out.dEdgeRatio * 100.0));
        } else if (out.dContrast < kContrastLow) {
            // 20260919 ZJH 有边缘但与背景不分：能建出模型，但整幅找的时候容易在别处误匹。提醒不拦
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "边缘够（%1%），但这块跟周围只差 %2 灰阶——"
                                            "模型能建，整幅找时容易匹到别处，建议缩一下搜索范围")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        } else {
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "这块可以：边缘 %1%、与周围差 %2 灰阶")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        }
        return out;
    } catch (HalconCpp::HException& e) {
        out.bValid = false;
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "量不了：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return out;
    }
}

}   // namespace quartz::ui
