#include "ImageReducer.h"
#include "Clock.h"
#include <QtGlobal>   // 20260913 ZJH qMin/qMax

namespace quartz::ui {

using namespace HalconCpp;  // 20261031 ZJH 下文直接用 HImage、HException 等 HALCON 类型

namespace {

// 20260913 ZJH 第 k 级的尺寸：逐级减半、向上取整（ceil(w / 2^k)）。
// 向上取整而不是向下：向下取整会在奇数宽上丢掉最后一列，连续几级下来累积成明显的偏移
int levelSize(int nSize, int nLevel) {
    for (int i = 0; i < nLevel; ++i) nSize = (nSize + 1) / 2;  // 20261031 ZJH 每降一级宽或高减半，向上取整
    return nSize;  // 20261031 ZJH 交回第 nLevel 级的尺寸
}

}

// 20261031 ZJH 算该降几级：降到不小于上屏尺寸的最小一级，目标比源大时一级都不降
int ImageReducer::levelFor(int nSrcW, int nSrcH, int nDstW, int nDstH) {
    if (nSrcW <= 0 || nSrcH <= 0 || nDstW <= 0 || nDstH <= 0) return 0;   // 坏入参：一级都不降
    // 20260913 ZJH 适口比：宽高两个比例里**小**的那个才是约束轴（大的那个方向会留白）。
    // 判据必须建在「真正上屏的尺寸」上而不是调用方给的目标框——理由见头文件里线扫图那个例子
    const double dFit = qMin(static_cast<double>(nDstW) / nSrcW, static_cast<double>(nDstH) / nSrcH);
    if (dFit >= 1.0) return 0;   // 目标比源大：绝不放大，放大是界面的事
    const int nDispW = qMax(1, static_cast<int>(nSrcW * dFit));   // 上屏尺寸，至少 1 像素
    const int nDispH = qMax(1, static_cast<int>(nSrcH * dFit));   // 20261031 ZJH 上屏高度，至少 1 像素

    int nLevel = 0;  // 20261031 ZJH 从第 0 级（原图）起试
    // 20261031 ZJH 一级一级往下试，再降就欠采样时停
    while (true) {
        const int nNextW = levelSize(nSrcW, nLevel + 1);  // 20261031 ZJH 下一级的宽
        const int nNextH = levelSize(nSrcH, nLevel + 1);  // 20261031 ZJH 下一级的高
        if (nNextW < nDispW || nNextH < nDispH) break;   // 再降就欠采样了，停在当前级
        if (nNextW <= 1 || nNextH <= 1) break;            // 兜底：不降到 1 像素以下
        ++nLevel;  // 20261031 ZJH 这一级还够大，降下去
    }
    return nLevel;  // 20261031 ZJH 交回要降的级数
}

// 20261031 ZJH 把源图缩到目标框以内交回显示图：按 2 的幂逐级减半，失败交回假并写原因
bool ImageReducer::reduceTo(const HImage& hoSrc, int nDstW, int nDstH, DisplayImage* pOut, QString* pErr) {
    // 20261031 ZJH 失败出口：写原因，交回假
    const auto fail = [pErr](const QString& str) {
        if (pErr) *pErr = str;  // 20261031 ZJH 调用方要原因才写
        return false;           // 20261031 ZJH 失败
    };
    if (!pOut) return fail(QStringLiteral("输出指针为空"));   // 20260930 ZJH P6f：只进日志（i18n: skip）
    if (nDstW <= 0 || nDstH <= 0) return fail(QStringLiteral("目标尺寸必须为正，当前 %1×%2").arg(nDstW).arg(nDstH));   // 20260930 ZJH P6f：只进日志（i18n: skip）

    const qint64 nStartUs = foundation::nowUs();        // 20261031 ZJH 开始计时，记降采样耗时
    try {  // 20261031 ZJH HALCON 算子出错会抛异常
        // 20260913 ZJH 先问图幅：未初始化的 HImage 在这里就会抛，比后面缩到一半再抛干净
        const Hlong nSrcW = hoSrc.Width();
        const Hlong nSrcH = hoSrc.Height();  // 20261031 ZJH 源图高
        if (nSrcW <= 0 || nSrcH <= 0) return fail(QStringLiteral("源图为空"));   // 20260930 ZJH P6f：只进日志（i18n: skip）

        // 20261031 ZJH 按源图与目标框算要降几级
        const int nLevel = levelFor(static_cast<int>(nSrcW), static_cast<int>(nSrcH), nDstW, nDstH);

        DisplayImage out;  // 20261031 ZJH 要交回的显示图
        out.nSrcWidth = static_cast<int>(nSrcW);  // 20261031 ZJH 记源图宽（换算回原图坐标时用）
        out.nSrcHeight = static_cast<int>(nSrcH);  // 20261031 ZJH 记源图高
        out.nLevel = nLevel;                       // 20261031 ZJH 记降了几级

        if (nLevel == 0) {  // 20261031 ZJH 不用降
            // 20260913 ZJH 目标不小于源：原样给出去，**不放大**——放大是界面的事（它有插值与
            // GPU，比这里做得又快又好），出口只负责「别把大图原样扔过去」
            out.hoImage = hoSrc;
            out.dScale = 1.0;  // 20261031 ZJH 原尺寸，比例 1
        } else {               // 20261031 ZJH 要降
            HImage hoCur = hoSrc;  // 20261031 ZJH 从源图开始逐级缩（句柄拷贝，不拷像素）
            // 20261031 ZJH 逐级减半到目标级
            for (int i = 0; i < nLevel; ++i) {
                const int nW = levelSize(static_cast<int>(nSrcW), i + 1);  // 20261031 ZJH 这一级的宽
                const int nH = levelSize(static_cast<int>(nSrcH), i + 1);  // 20261031 ZJH 这一级的高
                try {  // 20261031 ZJH 先用加权插值缩
                    hoCur = hoCur.ZoomImageSize(nW, nH, "weighted");       // 20261031 ZJH 按加权插值缩到这一级
                } catch (HException&) {  // 20261031 ZJH 这种图类型不支持加权插值
                    // 20260913 ZJH 回落 "constant"：某些图类型不支持 weighted。与界面线 GlImageView
                    // 的 D-4 同一取舍——宁可画质降一档，也不要因为插值档位不支持就整幅图不上屏
                    hoCur = hoCur.ZoomImageSize(nW, nH, "constant");
                }
            }
            out.hoImage = hoCur;  // 20261031 ZJH 缩好的图
            // 20261031 ZJH 实际缩放比：末级宽除以源宽
            out.dScale = static_cast<double>(levelSize(static_cast<int>(nSrcW), nLevel)) / static_cast<double>(nSrcW);
        }
        out.nReduceUs = foundation::nowUs() - nStartUs;  // 20261031 ZJH 这次降采样的耗时（微秒）
        // 20260913 ZJH 全部算完才写 pOut：中途抛异常时调用方拿到的仍是它原来的值，不会是半截结果
        *pOut = out;
        return true;  // 20261031 ZJH 缩成了
    } catch (HException& e) {  // 20261031 ZJH HALCON 出错：交回失败与错误文字
        return fail(QStringLiteral("降采样失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));   // 20260930 ZJH P6f：只进日志（i18n: skip）
    }
}

}
