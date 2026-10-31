// 20260919 ZJH P3「自动建议」：见 ModelSuggest.h 头注
#include "ModelSuggest.h"

#include <QtGlobal>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260919 ZJH 猜框只需要"大致在哪"，不需要像素精度：大图先缩到长边 512。
// 2000 万像素图上做一次连通域要好几秒，而建模页是用户**打开就要看到**建议的地方，卡一下就前功尽弃
constexpr Hlong kMaxSide = 512;
// 前景占比的可信区间。超过上界 = 整幅图都是"前景"（背景比零件还暗/亮，分错了极性或者根本没有零件）；
// 低于下界 = 只剩零星噪点。两头都不是一个"零件"该有的样子，宁可说猜不出来
constexpr double kRatioMax = 0.60;
constexpr double kRatioMin = 0.002;  // 20261031 ZJH 前景占比下限 0.2%，低于它只剩噪点
// 建议框在最大连通域的外接框上再外扩多少（占框自身尺寸的比例）。
// 20260919 ZJH 要外扩的理由：二值化切出来的是**前景那一块**，而模型该带一圈边界梯度——
// 形状匹配匹的就是梯度，贴着前景边缘切会把最有用的那一圈切掉一半
constexpr double kPadFrac = 0.05;
// 图小于这个尺寸就不猜了：连通域与开运算在这个尺度上都没有意义
constexpr Hlong kMinSide = 32;

// 20261031 ZJH 一种极性下猜出来的候选框，坐标在缩图上
struct Candidate {
    bool   bOk = false;  // 20261031 ZJH 这种极性猜成功没有
    double dArea = 0.0;  // 20261031 ZJH 最大连通域的面积，两种极性都成时比大小用
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 缩图坐标系
    QString strPolarity;  // 20261031 ZJH 极性名「light」或「dark」，拼说明文字用
};

// 20260919 ZJH 在缩图上按一种极性找"最像一个零件"的那一块。
// 失败（分不出、太大、太小、算子抛异常）一律返回 bOk=false，由调用方换另一种极性再试
Candidate tryPolarity(const HalconCpp::HImage& imgSmall, const char* szLightDark, double dImageArea) {
    Candidate c;  // 20261031 ZJH 缺省就是失败，各处提前返回都带着它
    c.strPolarity = QString::fromUtf8(szLightDark);  // 20261031 ZJH 记下这次试的极性
    try {         // 20261031 ZJH HALCON 算子出错会抛异常，下面统一接住
        HalconCpp::HTuple htUsed;                    // 20261031 ZJH 自动阈值实际用的阈值，只为满足算子签名
        // 20261031 ZJH 自动找最能分开前景背景的阈值，按指定极性取前景
        HalconCpp::HRegion reg = imgSmall.BinaryThreshold(HalconCpp::HTuple("max_separability"),
                                                          HalconCpp::HTuple(szLightDark), &htUsed);
        // 20260919 ZJH 先判面积再往下走。HALCON 的"空"有三种语义（见 memory halcon-empty-object-semantics）：
        // 阈值分出来的可能是**一个零面积的区域**（CountObj=1 而 Area=0），只判 CountObj 会让它一路漏到
        // SmallestRectangle1 那里才炸
        const HalconCpp::HTuple htA0 = reg.Area();
        if (htA0.Length() == 0 || htA0[0].D() <= 0.0) return c;  // 20261031 ZJH 一点前景都没分出来，这种极性不行
        // 开运算半径 3：在长边 512 的缩图上，这个半径吃掉的是几像素的椒盐噪点，
        // 而任何值得当模板的零件都比它大得多
        reg = reg.OpeningCircle(3.0);
        const HalconCpp::HTuple htA1 = reg.Area();  // 20261031 ZJH 开运算后再量一次面积
        if (htA1.Length() == 0 || htA1[0].D() <= 0.0) return c;  // 20261031 ZJH 噪点去掉后什么都不剩，这种极性不行

        const HalconCpp::HRegion conn = reg.Connection();        // 20261031 ZJH 把前景拆成各自独立的连通块
        if (conn.CountObj() == 0) return c;                      // 20261031 ZJH 没有任何连通块，这种极性不行
        // 20260919 ZJH 取**最大**连通域而不是全部：一张图里通常只有一个主体，
        // 把所有前景的外接框并起来会得到一个几乎等于整幅图的框（工位边角的杂散亮带就够毁掉它）。
        // 这与 09-18 记在 06检测工具/README 里"粗定位用斑点取最大连通域"是同一条经验
        const HalconCpp::HRegion biggest = conn.SelectShapeStd(HalconCpp::HString("max_area"), 0.0);
        const HalconCpp::HTuple htArea = biggest.Area();  // 20261031 ZJH 最大那一块的面积
        if (htArea.Length() == 0) return c;               // 20261031 ZJH 量不出面积就当失败
        const double dArea = htArea[0].D();               // 20261031 ZJH 最大块的像素面积
        const double dRatio = dArea / dImageArea;         // 20261031 ZJH 占整幅缩图的比例
        if (dRatio > kRatioMax || dRatio < kRatioMin) return c;  // 20261031 ZJH 太大像背景、太小像噪点，都不收

        HalconCpp::HTuple htR1, htC1, htR2, htC2;                // 20261031 ZJH 外接框左上与右下的行列
        biggest.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);  // 20261031 ZJH 求最大块的轴对齐外接矩形
        if (htR1.Length() == 0) return c;                        // 20261031 ZJH 求不出外接框就当失败
        c.dR1 = htR1[0].D(); c.dC1 = htC1[0].D();                // 20261031 ZJH 记左上角行列
        c.dR2 = htR2[0].D(); c.dC2 = htC2[0].D();                // 20261031 ZJH 记右下角行列
        c.dArea = dArea;  // 20261031 ZJH 留着面积，调用方两极性都成时比大小
        c.bOk = true;     // 20261031 ZJH 走到这里才算这种极性猜成功
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 算子抛异常按猜不出处理
        // 20260919 ZJH 吞掉异常而不上抛：这是一个**建议**，猜不出来是完全正常的结果，
        // 不该让一张古怪的图把建模页整个打断。调用方看到 bValid=false 会退回居中默认框
        c.bOk = false;
    }
    return c;  // 20261031 ZJH 返回这种极性的候选，失败时 bOk 为假
}

}   // namespace

// 20261031 ZJH 对外入口：在工作图上猜一个建模框，猜不出时说明原因
RoiSuggestion suggestModelRoi(const HalconCpp::HImage& hoImage) {
    RoiSuggestion out;  // 20261031 ZJH 缺省 bValid 为假，各处提前返回都带着它
    if (!hoImage.IsInitialized()) {  // 20261031 ZJH 没有工作图就没法猜
        out.strWhy = QCoreApplication::translate("quartz::ui::ModelSuggest", "还没有工作图");  // 20261031 ZJH 告诉用户原因
        return out;                  // 20261031 ZJH 返回无效建议
    }
    try {  // 20261031 ZJH 下面的 HALCON 算子出错统一在末尾接住
        HalconCpp::HImage img = hoImage;  // 20261031 ZJH 拷一份句柄，后面可能换成灰度图
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();  // 20261031 ZJH 彩色图先转灰度，阈值只在单通道上做
        const Hlong nW = img.Width().L(), nH = img.Height().L();  // 20261031 ZJH 原图宽高，最后把框放回原图时要用
        if (nW < kMinSide || nH < kMinSide) {                     // 20261031 ZJH 图太小，连通域与开运算都没意义
            out.strWhy = QCoreApplication::translate("quartz::ui::ModelSuggest", "图太小（%1×%2），没法猜").arg(static_cast<qint64>(nW)).arg(static_cast<qint64>(nH));  // 20261031 ZJH 说明图幅太小
            return out;  // 20261031 ZJH 返回无效建议
        }
        // 缩图。比例取长边，两边同比例缩，框放回去时除以同一个数即可
        const double dScale = qMin(1.0, static_cast<double>(kMaxSide) / static_cast<double>(qMax(nW, nH)));
        HalconCpp::HImage imgSmall = img;  // 20261031 ZJH 缺省直接用原图
        if (dScale < 1.0) {                // 20261031 ZJH 长边超过上限才缩
            const Hlong nSW = qMax<Hlong>(kMinSide, static_cast<Hlong>(std::lround(nW * dScale)));  // 20261031 ZJH 缩后宽，至少保留最小边长
            const Hlong nSH = qMax<Hlong>(kMinSide, static_cast<Hlong>(std::lround(nH * dScale)));  // 20261031 ZJH 缩后高，至少保留最小边长
            // 'weighted' 而不是 'bilinear'：大幅缩小时前者抗锯齿，细线不会被采样漏掉
            // （与 09-18 图像变换节点里那句插值提示同一条理由）
            imgSmall = img.ZoomImageSize(nSW, nSH, HalconCpp::HString("weighted"));
        }
        const double dSW = static_cast<double>(imgSmall.Width().L());  // 20261031 ZJH 实际缩图宽
        const double dSH = static_cast<double>(imgSmall.Height().L());  // 20261031 ZJH 实际缩图高
        const double dImageArea = dSW * dSH;  // 20261031 ZJH 缩图面积，算前景占比的分母

        // 20260919 ZJH **两个极性都试**。现场既有"亮件暗底"也有"暗件亮底"，
        // 只试一种的话有一半的图会得到一个罩住背景的建议——而那正是"错的建议比没有建议更糟"的情形
        const Candidate cLight = tryPolarity(imgSmall, "light", dImageArea);
        const Candidate cDark  = tryPolarity(imgSmall, "dark", dImageArea);  // 20261031 ZJH 再按暗前景试一次
        const Candidate* pBest = nullptr;  // 20261031 ZJH 两种极性里选中的那个，空表示都不行
        if (cLight.bOk && cDark.bOk) {     // 20261031 ZJH 两种极性都猜成功
            // 两边都像样：取**面积大**的那个。一个零件的主体通常比它内部的花纹/字符大得多
            pBest = (cLight.dArea >= cDark.dArea) ? &cLight : &cDark;
        } else if (cLight.bOk) {           // 20261031 ZJH 只有亮前景成了
            pBest = &cLight;  // 20261031 ZJH 就用亮前景
        } else if (cDark.bOk) {  // 20261031 ZJH 只有暗前景成了
            pBest = &cDark;   // 20261031 ZJH 就用暗前景
        }
        if (!pBest) {         // 20261031 ZJH 两种都失败
            // 20261031 ZJH 说明分不出目标，请用户手动框
            out.strWhy = QCoreApplication::translate("quartz::ui::ModelSuggest", "这张图上分不出一个明显的目标——可能整幅都差不多亮，"
                                        "或者目标太小。手动框一下");
            return out;       // 20261031 ZJH 返回无效建议
        }

        // 放回原图坐标：缩图坐标 ÷ 缩放比
        const double dInv = (dScale > 0.0) ? (1.0 / dScale) : 1.0;
        double dR1 = pBest->dR1 * dInv, dC1 = pBest->dC1 * dInv;  // 20261031 ZJH 左上角放回原图坐标
        double dR2 = pBest->dR2 * dInv, dC2 = pBest->dC2 * dInv;  // 20261031 ZJH 右下角放回原图坐标
        // 外扩一圈，把边界梯度带进来
        const double dPadR = kPadFrac * (dR2 - dR1), dPadC = kPadFrac * (dC2 - dC1);
        dR1 -= dPadR; dR2 += dPadR;  // 20261031 ZJH 上下各外扩一圈
        dC1 -= dPadC; dC2 += dPadC;  // 20261031 ZJH 左右各外扩一圈
        // 钳进图内。四个数是**闭区间像素下标**，上界取 H−1 / W−1
        dR1 = qBound(0.0, dR1, static_cast<double>(nH - 1));
        dR2 = qBound(0.0, dR2, static_cast<double>(nH - 1));  // 20261031 ZJH 下边钳进图内
        dC1 = qBound(0.0, dC1, static_cast<double>(nW - 1));  // 20261031 ZJH 左边钳进图内
        dC2 = qBound(0.0, dC2, static_cast<double>(nW - 1));  // 20261031 ZJH 右边钳进图内

        out.bValid = true;  // 20261031 ZJH 走到这里建议有效
        // 20261031 ZJH 按矩形 ROI 的四个键装好框
        out.roi = QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1},
                              {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
        out.dCoverage = ((dR2 - dR1) * (dC2 - dC1)) / (static_cast<double>(nW) * static_cast<double>(nH));  // 20261031 ZJH 框占整幅原图的比例，说明文字里报给用户
        // 20261031 ZJH 说明按哪种极性猜的、框住多大，提示可直接拖改
        out.strWhy = QCoreApplication::translate("quartz::ui::ModelSuggest", "按%1的那一块猜的，框住约 %2%。不对就直接拖动改")
                         .arg(pBest->strPolarity == QLatin1String("light") ? QCoreApplication::translate("quartz::ui::ModelSuggest", "较亮")
                                                                           : QCoreApplication::translate("quartz::ui::ModelSuggest", "较暗"))
                         .arg(qRound(out.dCoverage * 100.0));
        return out;  // 20261031 ZJH 返回有效建议
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 算子抛异常按猜不出处理
        out.bValid = false;  // 20261031 ZJH 标记建议无效
        out.strWhy = QCoreApplication::translate("quartz::ui::ModelSuggest", "猜不出来：%1。手动框一下").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 把 HALCON 的错误信息带给用户
        return out;          // 20261031 ZJH 返回无效建议
    }
}

}   // namespace quartz::ui
