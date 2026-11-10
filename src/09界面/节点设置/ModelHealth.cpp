// 20260919 ZJH 模型区体检：见 ModelHealth.h 头注
#include "ModelHealth.h"
#include "ModelBox.h"   // 20261109 ZJH R1：模型框两种存法（转过的框按旋转矩形量）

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
constexpr double kEdgeRatioLow = 0.01;  // 20261031 ZJH 边缘占比下限 1%
constexpr double kEdgeRatioHigh = 0.35;  // 20261031 ZJH 边缘占比上限 35%

// 20261031 ZJH 取元组第 i 个数，元组不够长时给兜底值
double tupleAt(const HalconCpp::HTuple& ht, Hlong i = 0, double dFallback = 0.0) {
    return (ht.Length() > i) ? ht[i].D() : dFallback;  // 20261031 ZJH 够长就取第 i 个，否则返回兜底值
}

}   // namespace

// 20261031 ZJH 按当前工作图与模型框做一次体检：量反差与边缘，给出判词
ModelHealth checkModelRoi(const HalconCpp::HImage& hoImage, const QVariantMap& roi) {
    ModelHealth out;  // 20261031 ZJH 体检结果，缺省「量不出来」
    if (!hoImage.IsInitialized()) {  // 20261031 ZJH 还没有工作图
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "还没有工作图，量不了");  // 20261031 ZJH 说明量不了的原因
        return out;                  // 20261031 ZJH 返回无效结果
    }
    bool bComplete = false;                                           // 20261109 ZJH R1：两种存法有一种键齐
    const abi::ModelBox box = abi::modelBoxOf(roi, &bComplete);       // 20261109 ZJH R1：模型框（老四键 / rect2 五键）
    if (!bComplete) {  // 20261031 ZJH 四个角缺任何一个：还没框（20261109 ZJH R1：rect2 五键齐也算框过）
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "还没框模型区");       // 20261031 ZJH 说明还没框模型区
        return out;  // 20261031 ZJH 返回无效结果
    }
    try {            // 20261031 ZJH 下面的 HALCON 算子出错时统一落到 catch
        HalconCpp::HImage img = hoImage;  // 20261031 ZJH 拷一份图句柄，下面可能换成灰度图
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();  // 20261031 ZJH 彩色图先转灰度
        const Hlong nW = img.Width().L(), nH = img.Height().L();  // 20261031 ZJH 原图宽、高
        if (nW < 8 || nH < 8) {           // 20261031 ZJH 图太小，量不出有意义的数
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "图太小，量不了");  // 20261031 ZJH 说明图太小
            return out;                   // 20261031 ZJH 返回无效结果
        }
        // 缩图。框的四个数要按同一个比例跟着缩，否则量的就不是用户框的那一块了
        const double dScale = qMin(1.0, static_cast<double>(kMaxSide) / static_cast<double>(qMax(nW, nH)));
        HalconCpp::HImage imgSmall = img;  // 20261031 ZJH 缩图结果，缺省就是原图
        if (dScale < 1.0) {                // 20261031 ZJH 长边超过上限才缩
            const Hlong nSW = qMax<Hlong>(8, static_cast<Hlong>(std::lround(nW * dScale)));  // 20261031 ZJH 缩后的宽，至少 8 像素
            const Hlong nSH = qMax<Hlong>(8, static_cast<Hlong>(std::lround(nH * dScale)));  // 20261031 ZJH 缩后的高，至少 8 像素
            imgSmall = img.ZoomImageSize(nSW, nSH, HalconCpp::HString("weighted"));          // 20261031 ZJH 按加权插值缩到目标尺寸
        }
        const double dSW = static_cast<double>(imgSmall.Width().L());                        // 20261031 ZJH 缩图后的宽
        const double dSH = static_cast<double>(imgSmall.Height().L());                       // 20261031 ZJH 缩图后的高

        HalconCpp::HRegion regIn;  // 20261031 ZJH 框内区域
        if (box.rotated()) {       // 20261109 ZJH R1：转过的框——中心与半长按同一比例缩、转角不变，生成旋转矩形后裁进图内
            if (2.0 * box.dLen1 * dScale < 2.0 || 2.0 * box.dLen2 * dScale < 2.0) {   // 20261109 ZJH 缩后不到 2 像素宽或高（同下面轴向框的判据）
                out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框太小了，量不出东西");  // 20261109 ZJH 同一句
                return out;        // 20261109 ZJH 返回无效结果
            }
            regIn.GenRectangle2(box.dRow * dScale, box.dCol * dScale, box.dPhi, box.dLen1 * dScale, box.dLen2 * dScale);   // 20261109 ZJH 缩图上的旋转框
            HalconCpp::HRegion regImg;                                   // 20261109 ZJH 缩图整幅
            regImg.GenRectangle1(0.0, 0.0, dSH - 1.0, dSW - 1.0);        // 20261109 ZJH 生成
            regIn = regIn.Intersection(regImg);                          // 20261109 ZJH 裁进图内（同轴向框的钳位）
        } else {                   // 20261109 ZJH 没转的框：照改前（四个数取自 ModelBox——老四键原样，转角 0 的五键 = 中心 ∓ 半长）
            double dR1 = box.dR1 * dScale;  // 20261031 ZJH 框的上沿按同一比例缩
            double dC1 = box.dC1 * dScale;  // 20261031 ZJH 框的左沿按同一比例缩
            double dR2 = box.dR2 * dScale;  // 20261031 ZJH 框的下沿按同一比例缩
            double dC2 = box.dC2 * dScale;  // 20261031 ZJH 框的右沿按同一比例缩
            if (dR1 > dR2) std::swap(dR1, dR2);               // 20261031 ZJH 上下沿写反了就对调
            if (dC1 > dC2) std::swap(dC1, dC2);               // 20261031 ZJH 左右沿写反了就对调
            dR1 = qBound(0.0, dR1, dSH - 1.0);                // 20261031 ZJH 上沿钳进图内
            dR2 = qBound(0.0, dR2, dSH - 1.0);                // 20261031 ZJH 下沿钳进图内
            dC1 = qBound(0.0, dC1, dSW - 1.0);                // 20261031 ZJH 左沿钳进图内
            dC2 = qBound(0.0, dC2, dSW - 1.0);                // 20261031 ZJH 右沿钳进图内
            if (dR2 - dR1 < 2.0 || dC2 - dC1 < 2.0) {         // 20261031 ZJH 钳完后框不到 2 像素宽或高
                out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框太小了，量不出东西");  // 20261031 ZJH 说明框太小
                return out;  // 20261031 ZJH 返回无效结果
            }
            regIn.GenRectangle1(dR1, dC1, dR2, dC2);  // 20261031 ZJH 按缩后的四个角生成矩形
        }
        // 20260919 ZJH 「区域外」取整幅减去框（大恒那一手的口径）。不取"框周围一圈"：
        // 一圈多宽是个要调的参数，而现场真正在问的是"这块有没有从整个画面里凸出来"
        HalconCpp::HRegion regFull;
        regFull.GenRectangle1(0.0, 0.0, dSH - 1.0, dSW - 1.0);  // 20261031 ZJH 整幅图的矩形
        const HalconCpp::HRegion regOut = regFull.Difference(regIn);  // 20261031 ZJH 区域外 = 整幅减去框

        HalconCpp::HTuple htDevIn, htDevOut;                    // 20261031 ZJH 框内外的灰度标准差（这里只要均值）
        const HalconCpp::HTuple htMeanIn = regIn.Intensity(imgSmall, &htDevIn);  // 20261031 ZJH 框内平均灰度
        const HalconCpp::HTuple htMeanOut = regOut.Intensity(imgSmall, &htDevOut);  // 20261031 ZJH 框外平均灰度
        out.dContrast = std::fabs(tupleAt(htMeanIn) - tupleAt(htMeanOut));          // 20261031 ZJH 反差 = 内外平均灰度差的绝对值

        // 边缘：只在框里量。sum_sqrt 而不是 sum_abs——体检要各方向一视同仁，
        // 而 sum_abs 对 45° 方向会高估约 40%（见 38边缘图 的同名参数说明）
        const HalconCpp::HImage imgAmp = imgSmall.SobelAmp(HalconCpp::HString("sum_sqrt"), 3);
        const HalconCpp::HImage imgAmpIn = imgAmp.ReduceDomain(regIn);  // 20261031 ZJH 幅值图只留框内
        const HalconCpp::HTuple htAreaIn = regIn.Area();                // 20261031 ZJH 框的面积
        const double dAreaIn = tupleAt(htAreaIn, 0, 0.0);               // 20261031 ZJH 面积取成浮点
        if (dAreaIn <= 0.0) {  // 20261031 ZJH 框面积为零：量不出东西
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框是空的，量不出东西");  // 20261031 ZJH 说明框是空的
            return out;        // 20261031 ZJH 返回无效结果
        }
        const HalconCpp::HTuple htEdgeArea = imgAmpIn.Threshold(kEdgeThreshold, 255.0).Area();      // 20261031 ZJH 框内幅值超阈的像素面积
        out.dEdgeRatio = tupleAt(htEdgeArea, 0, 0.0) / dAreaIn;  // 20261031 ZJH 边缘占比 = 超阈面积除以框面积

        // 95 分位：直方图从高灰度往回累到 5% 为止。比直接取最大值稳——
        // 一两个坏点就能把最大值顶到 255，而那说明不了这块整体有没有边缘
        HalconCpp::HTuple htRel;
        const HalconCpp::HTuple htAbs = imgAmp.GrayHisto(regIn, &htRel);  // 20261031 ZJH 框内幅值的直方图，绝对计数
        double dAcc = 0.0;  // 20261031 ZJH 从高往低累加的像素数
        out.dEdgeP95 = 0.0;  // 20261031 ZJH 95 分位缺省 0
        for (Hlong i = 255; i >= 0; --i) {  // 20261031 ZJH 从最高灰度往回扫
            dAcc += tupleAt(htAbs, i, 0.0);  // 20261031 ZJH 累加这一档的像素数
            if (dAcc >= dAreaIn * 0.05) { out.dEdgeP95 = static_cast<double>(i); break; }  // 20261031 ZJH 累到框面积的 5% 就记下这一档并停
        }

        out.bValid = true;  // 20261031 ZJH 量到了，结果有效
        // ---- 判词。顺序有讲究：先说最致命的 ----
        if (out.dEdgeRatio > kEdgeRatioHigh) {
            // 20260919 ZJH 这一条专照 09-17 那个坑：点阵纹理件框进去训出 549243 个模型点，
            // 训练"成功"了、跑起来又慢又不准。它不是"建不出来"，而是"建出来的是一堆纹理"
            out.bWarn = true;
            // 20261031 ZJH 边缘占比过高：多半框进了纹理，说明后果与改法
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框里 %1% 的像素都是边缘——多半框进了纹理或噪点。"
                                            "这样训出来的模型点会非常多、找得慢还不准，"
                                            "换一块轮廓干净的地方，或在专家档把「纹理模板」打开")
                                 .arg(qRound(out.dEdgeRatio * 100.0));
        } else if (out.dEdgeRatio < kEdgeRatioLow && out.dContrast < kContrastLow) {  // 20261031 ZJH 边缘少且反差也低
            out.bWarn = true;  // 20261031 ZJH 标成警告
            // 20261031 ZJH 说明这块既没边缘又不凸出，做不出稳的模型
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "这块既没什么边缘（%1%），跟周围也几乎一样亮（差 %2 灰阶）——"
                                            "做不出稳的模型。换一块有明显轮廓的地方，或者调光")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        } else if (out.dEdgeRatio < kEdgeRatioLow) {  // 20261031 ZJH 只是边缘太少
            out.bWarn = true;  // 20261031 ZJH 标成警告
            // 20261031 ZJH 说明形状匹配要轮廓，把轮廓框进来
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "框里边缘太少（%1%）：形状匹配匹的是轮廓，"
                                            "把要找的那个特征的轮廓边框进来")
                                 .arg(qRound(out.dEdgeRatio * 100.0));
        } else if (out.dContrast < kContrastLow) {  // 20261031 ZJH 有边缘但与背景反差低
            // 20260919 ZJH 有边缘但与背景不分：能建出模型，但整幅找的时候容易在别处误匹。提醒不拦
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "边缘够（%1%），但这块跟周围只差 %2 灰阶——"
                                            "模型能建，整幅找时容易匹到别处，建议缩一下搜索范围")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        } else {  // 20261031 ZJH 两条都过关
            // 20261031 ZJH 说这块可以，报出边缘占比与反差
            out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "这块可以：边缘 %1%、与周围差 %2 灰阶")
                                 .arg(qRound(out.dEdgeRatio * 100.0)).arg(qRound(out.dContrast));
        }
        return out;  // 20261031 ZJH 返回体检结果
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 算子出错
        out.bValid = false;  // 20261031 ZJH 标成无效
        // 20261031 ZJH 把 HALCON 的错误信息写进判词
        out.strVerdict = QCoreApplication::translate("quartz::ui::ModelHealth", "量不了：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return out;          // 20261031 ZJH 返回无效结果
    }
}

}   // namespace quartz::ui
