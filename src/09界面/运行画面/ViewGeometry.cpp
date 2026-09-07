#include "ViewGeometry.h"
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌返回颜色串，见该函数注释
#include <algorithm>
#include <cmath>   // 20260907 ZJH 整数倍吸附：snapZoom/alignStart 用 std::floor/ceil/round

namespace quartz::ui {
namespace {
// 20260907 ZJH 整数倍吸附（用户裁定）：缩放档位只允许 1/kMaxShrink … 1/2, 1, 2 … kMaxZoom。上限 32 倍——放大到
// 32×32 的方块已经足够看清单个像素，再大只剩一片色块；下限 1/8——再小整幅图只剩一张缩略图，看不出任何内容
constexpr double kMaxZoom = 32.0;
constexpr double kMaxShrink = 8.0;
// 20260907 ZJH 浮点容差：1584/792 这类刚好整除的比例算出来可能是 1.9999999…，floor/ceil 之前留一点余量，
// 不让"恰好整数倍"因为最后一位二进制误差掉到下一档
constexpr double kEps = 1e-9;

// 20260907 ZJH 视野中心夹进图像像素中心范围 [0, W-1]×[0, H-1]：中心落在图像内，视野至少一半仍盖住图像，
// 一甩就把图甩丢的情况不会发生（图幅未知（≤0）时不夹，交给调用方稍后 fit）
void clampCenter(ViewState* pState, int nImgW, int nImgH) {
    if (nImgW > 0) pState->dCenterCol = std::clamp(pState->dCenterCol, 0.0, nImgW - 1.0);   // 列方向夹紧
    if (nImgH > 0) pState->dCenterRow = std::clamp(pState->dCenterRow, 0.0, nImgH - 1.0);   // 行方向夹紧
}

// 20260907 ZJH 范围起点对齐：起点（连续坐标，像素 k 占 [k-0.5, k+0.5)）与 0.5 的差必须是 1/zoom 的整数倍，
// 这样每条像素边界 (k+0.5) 都落在整数屏幕像素上，每个图像像素在屏幕上才是均匀的 zoom×zoom 方块（缩小档位 1/n
// 时则是每个屏幕像素恰好盖住 n 个整像素）。四舍五入到最近的格，最多挪半个屏幕像素——这半个像素就是 zoomState
// 承诺的锚点误差上限
double alignStart(double dStart, double dZoom) {
    const double dStep = 1.0 / dZoom;   // 一个屏幕像素对应的图像像素数
    return 0.5 + std::round((dStart - 0.5) / dStep) * dStep;   // 返回对齐后的范围起点
}
}   // namespace

double snapZoom(double dZoom) {
    if (!(dZoom > 0.0)) return 1.0;   // 20260907 ZJH 0/负数/NaN 一律回到 1:1（!(x>0) 的写法连 NaN 一起拦住）
    // 20260907 ZJH ≥1：向下取整（2.414→2），封顶 kMaxZoom
    if (dZoom >= 1.0) return std::min(kMaxZoom, std::floor(dZoom + kEps));
    // 20260907 ZJH <1：取 1/n，n = ceil(1/z)，即"每 n 个图像像素取 1 个"里仍能把整幅图放下的最小 n，封底 1/kMaxShrink
    const double dN = std::min(kMaxShrink, std::ceil(1.0 / dZoom - kEps));
    return 1.0 / std::max(1.0, dN);   // 返回 1/n
}

double stepZoom(double dZoom, bool bIn) {
    const double dCur = snapZoom(dZoom);   // 20260907 ZJH 先吸附再走档：非档位输入（历史状态/外部传入）也能走对
    if (dCur >= 1.0) {
        if (bIn) return std::min(kMaxZoom, dCur + 1.0);   // 放大：整数档加一，封顶
        return dCur > 1.0 ? dCur - 1.0 : 1.0 / 2.0;        // 缩小：整数档减一；1 再缩就是 1/2
    }
    const double dN = std::round(1.0 / dCur);   // 当前是 1/n
    if (bIn) return dN <= 2.0 ? 1.0 : 1.0 / (dN - 1.0);   // 放大：1/2→1，1/n→1/(n-1)
    return 1.0 / std::min(kMaxShrink, dN + 1.0);          // 缩小：1/n→1/(n+1)，封底 1/kMaxShrink
}

ViewState fitState(int nImgW, int nImgH, int nViewW, int nViewH) {
    ViewState state;   // 默认：1:1、中心 0
    if (nImgW <= 0 || nImgH <= 0 || nViewW <= 0 || nViewH <= 0) return state;   // 20260907 ZJH 尺寸未知：返回默认，不做除法
    // 20260907 ZJH 原始适配比例 = 两个方向里较小的那个（整幅图都要放得下），再吸附到档位
    const double dFit = std::min(static_cast<double>(nViewW) / nImgW, static_cast<double>(nViewH) / nImgH);
    state.dZoom = snapZoom(dFit);
    state.dCenterRow = (nImgH - 1) / 2.0;   // 像素中心坐标系下的图像中心（640 宽 → 319.5）
    state.dCenterCol = (nImgW - 1) / 2.0;
    return state;
}

ViewRect partOf(const ViewState& state, int nViewW, int nViewH) {
    const double dZoom = snapZoom(state.dZoom);   // 20260907 ZJH 防御：状态里若混入非档位倍率，这里最后一道吸附
    const double dW = nViewW / dZoom, dH = nViewH / dZoom;   // 视野尺寸（图像像素）
    const double dStartCol = alignStart(state.dCenterCol - dW / 2.0, dZoom);   // 范围起点（连续坐标）对齐到格
    const double dStartRow = alignStart(state.dCenterRow - dH / 2.0, dZoom);
    // 20260907 ZJH 连续范围 [start, start+dW) 换成 set_part 含端点的像素坐标：首像素中心 = start + 0.5，
    // 末像素中心 = start + dW - 0.5，于是 col2 - col1 + 1 == dW，HALCON 算出的倍率 = nViewW / dW == dZoom，精确整数倍
    ViewRect part;
    part.dCol1 = dStartCol + 0.5;
    part.dCol2 = dStartCol + dW - 0.5;
    part.dRow1 = dStartRow + 0.5;
    part.dRow2 = dStartRow + dH - 0.5;
    return part;
}

void viewToImage(const ViewState& state, int nViewW, int nViewH, double dX, double dY, double* pRow, double* pCol) {
    // 20260907 ZJH 与 partOf 同源：从同一个对齐后的范围起点出发，每个屏幕像素走 1/zoom 个图像像素
    const ViewRect part = partOf(state, nViewW, nViewH);
    const double dZoom = snapZoom(state.dZoom);
    if (pRow) *pRow = (part.dRow1 - 0.5) + dY / dZoom;   // 范围起点（连续坐标）= 首像素中心 - 0.5
    if (pCol) *pCol = (part.dCol1 - 0.5) + dX / dZoom;
}

ViewState zoomState(const ViewState& state, bool bIn, double dX, double dY, int nViewW, int nViewH, int nImgW, int nImgH) {
    ViewState out = state;
    out.dZoom = snapZoom(state.dZoom);
    const double dNewZoom = stepZoom(out.dZoom, bIn);
    if (dNewZoom == out.dZoom) return out;   // 20260907 ZJH 已在顶/底档：状态原样返回，中心也不动
    double dAnchorRow = 0.0, dAnchorCol = 0.0;
    viewToImage(out, nViewW, nViewH, dX, dY, &dAnchorRow, &dAnchorCol);   // 缩放前光标下的图像点
    // 20260907 ZJH 新倍率下让同一图像点仍落在光标处：新范围起点 = 锚点 - 光标屏幕坐标/新倍率，中心 = 起点 + 半个新视野
    out.dZoom = dNewZoom;
    out.dCenterCol = (dAnchorCol - dX / dNewZoom) + (nViewW / dNewZoom) / 2.0;
    out.dCenterRow = (dAnchorRow - dY / dNewZoom) + (nViewH / dNewZoom) / 2.0;
    clampCenter(&out, nImgW, nImgH);   // 20260907 ZJH 锚点靠边时中心可能被推出图像，夹回来（此时锚点会跟着挪，可接受）
    return out;
}

ViewState panState(const ViewState& state, double dDeltaX, double dDeltaY, int nImgW, int nImgH) {
    ViewState out = state;
    out.dZoom = snapZoom(state.dZoom);
    // 20260907 ZJH 内容跟着鼠标走：鼠标向右拖 dDeltaX 个屏幕像素，视野中心向左挪 dDeltaX/zoom 个图像像素（行同理）
    out.dCenterCol -= dDeltaX / out.dZoom;
    out.dCenterRow -= dDeltaY / out.dZoom;
    clampCenter(&out, nImgW, nImgH);
    return out;
}

const char* overlayColorName(abi::OverlayColor color) {
    // 20260907 ZJH U1-a Task 4 主题接线：语义色不再写死 HALCON 颜色名（green/red/cyan），改按当前令牌算——
    // 令牌是 QColor，HALCON SetColor 认的是字符串；签名必须保持 const char*（调用点 HalconView::drawOverlays
    // 直接把返回值转给 HWindow::SetColor 的 const char* 重载，且这是 doctest 用例已经钉住的公开签名，改了要
    // 同步改调用点与用例——不改签名是本任务的既定约束）。这就要求返回的指针在函数返回后仍然有效：用
    // 函数局部 static QByteArray 当缓冲区，每次调用原地覆盖再返回 constData()。本类/本函数只在主线程用
    // （HalconView 类头注释：整个界面线程之外不碰这些类型），不存在多线程同时改写这个 static 缓冲区的风险；
    // 唯一要注意的是调用方必须"拿到就立刻用掉"，不能存指针留到下一次调用之后再读——HalconView::drawOverlays
    // 的用法（SetColor(overlayColorName(...)) 单条语句内用完）正好满足这一点
    // 20260907 ZJH 评审修复轮 1 M5：原实现三个枚举值共用同一个 static QByteArray，靠"调用方拿到就立刻用掉、
    // 不跨调用存指针"这条纪律维持正确——核对过现有调用点（HalconView::drawOverlays 四处 SetColor(overlayColorName(...))、
    // TestViewGeometry.cpp 三条 CHECK 各自单条语句内用完返回值）确实都遵守了这条纪律，此刻没有触发可见 bug，
    // 但这是一个只靠"调用方自律"而不是"结构本身"保证正确性的脆弱写法：以后任何人写出
    // SetColor(overlayColorName(a))/…/SetColor(overlayColorName(b)) 之间插入别的取色逻辑，或者哪天要在同一
    // 表达式里同时取两种颜色（参数求值顺序 C++ 未规定先后），后一次调用都会原地覆盖同一块缓冲区，让前一次
    // 拿到的指针在真正被读之前就已经指向另一个颜色的字节。枚举值只有三个，改成一个枚举值配一个独立的
    // static QByteArray，从结构上彻底消除这类"共享单缓冲区"的隐患，不再依赖调用方多加小心；constData() 的
    // 生命周期约定（函数返回后仍有效，直到下一次调用同一枚举值）不变，签名也不变
    static QByteArray s_bufOk, s_bufNg, s_bufInfo;
    const ThemeTokens& t = Theme::instance().tokens();
    switch (color) {
    case abi::OverlayColor::Ok:   s_bufOk = t.colorOk.name().toUtf8();     return s_bufOk.constData();
    case abi::OverlayColor::Ng:   s_bufNg = t.colorNg.name().toUtf8();     return s_bufNg.constData();
    case abi::OverlayColor::Info: s_bufInfo = t.colorAccent.name().toUtf8(); return s_bufInfo.constData();
    }
    // 20260904 ZJH 三个 case 已覆盖全部枚举值，这一支纯粹堵 /W4 C4715（不用 switch 里的 default，保留"新增枚举值
    // 忘记加 case 时编译器照样警告"这条既有安全网——同原实现的既定写法，不因为本次改动而放弃这项检查）
    s_bufInfo = t.colorAccent.name().toUtf8();
    return s_bufInfo.constData();
}

QString roiShapeOf(const abi::ParamSpec& spec) {
    return spec.lstEnumText.isEmpty() ? QStringLiteral("rect1") : spec.lstEnumText.first();
}

bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr) {
    static const QVector<QPair<QString, QStringList>> s_vecShapes = {
        {QStringLiteral("rect1"),  {QStringLiteral("r1"), QStringLiteral("c1"), QStringLiteral("r2"), QStringLiteral("c2")}},
        {QStringLiteral("rect2"),  {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("phi"), QStringLiteral("len1"), QStringLiteral("len2")}},
        {QStringLiteral("circle"), {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("radius")}},
    };
    for (const auto& [strName, lstKeys] : s_vecShapes) {
        if (strName != strShape) continue;
        // 20260904 ZJH 先扫一遍收集所有缺的键再一起报，不要看到第一个缺的就退出——手写 ROI 一次性可能缺好几个键，
        // 只报第一个的话，改一个、重跑、又报下一个，来回好几轮才能改完；一次报全，一步到位
        QStringList lstMissing;
        for (const QString& strKey : lstKeys) { if (!roi.contains(strKey)) lstMissing.push_back(strKey); }
        if (!lstMissing.isEmpty()) {
            if (pErr) *pErr = QStringLiteral("ROI 缺键 %1（形状 %2）").arg(lstMissing.join(QStringLiteral(", ")), strShape);
            return false;
        }
        QVector<double> vec;
        for (const QString& strKey : lstKeys) vec.push_back(roi.value(strKey).toDouble());
        if (pOut) *pOut = vec;
        return true;
    }
    if (pErr) *pErr = QStringLiteral("未知 ROI 形状：%1").arg(strShape);
    return false;
}

QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params) {
    QVariantMap out;
    if (strShape == QStringLiteral("rect1") && params.size() >= 4) {
        out.insert(QStringLiteral("r1"), params[0]); out.insert(QStringLiteral("c1"), params[1]);
        out.insert(QStringLiteral("r2"), params[2]); out.insert(QStringLiteral("c2"), params[3]);
    } else if (strShape == QStringLiteral("rect2") && params.size() >= 5) {
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]);
        out.insert(QStringLiteral("phi"), params[2]); out.insert(QStringLiteral("len1"), params[3]); out.insert(QStringLiteral("len2"), params[4]);
    } else if (strShape == QStringLiteral("circle") && params.size() >= 3) {
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]); out.insert(QStringLiteral("radius"), params[2]);
    }
    return out;   // 20260904 ZJH 形状不认识或参数不够：空表，调用方保留原值
}

}
