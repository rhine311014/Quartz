#include "CalibCodedBoard.h"
#include "CalibGridBoard.h"   // 20261107 ZJH T2：严格档复用棋盘格角点细化（calibRefineChessCorners）
#include "CalibTable.h"
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

// 20260913 ZJH 一次最多收多少个码。**这是本文件最容易栽的一个坑**：
// find_data_code_2d 的 stop_after_result_num 默认是 **1**——找到一个就收工。
// 实测那张图有 4 个码，不设这个参数只会回来 1 个，而且每次参数一变回来的还是**不同的**那一个，
// 看着像「检测不稳定」，实则是它压根没打算找第二个
constexpr Hlong kMaxCodes = 100;

// 20260913 ZJH 棋盘格角点在板坐标里的落点周期。相邻两格的公共角点每 1 格出现一次，
// 所以投回板坐标后应当落在整数格点上（差一个固定的半格偏置，由 ③ 自己量出来）
constexpr double kGridPeriodCell = 1.0;
// 20260913 ZJH 格距自检的两个门槛，**都是在四张真图上量出来的，不是拍的**：
//   · 加密一倍的收成比 = 半格格点数 / 整格格点数。填对时实测 1.21 / 1.24 / 1.34，
//     填大一倍时 2.62 / 3.50 / 3.70。取 2.0，两边各留 1.5 倍余量；
//   · 放粗一倍的收成比 = 双格格点数 / 整格格点数。填对时实测 0.23 / 0.26 / 0.29，
//     填小一倍时 0.74。取 0.5，同样两边有余量。
// 正方点阵加密一倍格点数应当变 4 倍、放粗一倍应当变 1/4，实测离这两个理想值有距离，
// 是因为视场边缘的点收不全、码内部的点又会混进来一些——所以门槛按实测取，不按理论取
constexpr double kHalfPeriodGain   = 2.0;
constexpr double kDoublePeriodKeep = 0.5;  // 20261031 ZJH 放粗一倍的收成比门槛
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率，算圆均值用
// 20261107 ZJH T2 码坐标口径判定的相对容差：码值差 / 格数与 1、与格距比，差在 4% 以内算「≈」。
// 合成图实测比值偏差 ≤ 0.4%（AlignSim 格坐标板 1.000–1.004、毫米板 2.49–2.51，含 28° 透视、σ2 噪声），4% 留十倍余量；
// 再宽就会把 1.05 mm 这类近 1 的格距也当成「判不出」（读数差 5%），再窄现场离焦 / 只解出 2 个码时会判不出
constexpr double kCodeRatioTol = 0.04;
// 20261107 ZJH 码符号边长约合几格：AlignSim 码块 2 格 = 符号 S 模块 + 两侧各 1 模块黑边，符号 = 2S/(S+2) 格（S = 10–22 → 1.67–1.83）；
// 现场两块真板实测 1.77 / 1.81。只用来定去重半径与码块排除半径（不进任何读数），差一成无妨
constexpr double kSymbolCells = 1.75;
// 20261107 ZJH 鞍点核验：四个象限最亮与最暗至少差这么多灰度级才信（再低就是没对比、看不出，按不是鞍点算）
constexpr double kSaddleMinContrast = 10.0;
// 20261107 ZJH 严格档的吸附残差上限（格）：AlignSim 合成图正常板实测 0.011–0.013 格（含 28° 透视、κ 到 −6000）；码间距 4 的密码板码块外只剩
// 隔两格的稀疏角点、映射拟不准，实测 0.097 格且有角点认错一格。0.06 格离两边都有约 2 倍余量：超了就不交结果，说清是码太密 / 角点太少
constexpr double kStrictMaxSnapRms = 0.06;

struct Vec2 { double x = 0.0, y = 0.0; };       // 20261031 ZJH 二维向量：装格坐标时是 X、Y，装像素坐标时 x 放 row、y 放 col

// 20260913 ZJH 解析码文本 → 板坐标。两种格式都要认（实测两块板各用一种）：
//   简式 `"80,10"`                 —— 只有一对数，单位是**格**
//   全式 `"75,95 V1 P2 MM"`        —— `X,Y` 之后跟 `V<版本>`、`P<符号跨几格>`、`<单位>`；
//                                     有单位字段时那对数**本身就是物理量**，不再乘格距
// 解析失败返回 false——**不猜**：码文本对不上约定时多半是拿错了板，
// 硬猜会得到一套看着能用的错标定，那是最难查的一种错
bool parseCodeText(const QString& strText, const QString& strSep, CalibBoardCode* pOut) {
    // 20261029 ZJH 审核 P3b1：入口先把本函数负责的解析出参复位成缺省。原先 bUnitFromCode 只在认出单位时置真、从不复位——
    // 同一个对象先解「… MM」再解简式码，单位标志与单位串沿用上一次的，简式格号被当毫米再除格距（0.5 mm 格距下 80 格 → 160 格）。
    // strText / dRow / dCol 不动：检测器把 code.strText 本身当 strText 传进来（同一个对象），码中心由调用方另填
    pOut->nCellX = 0;              // 20261029 ZJH 取整格号 X
    pOut->nCellY = 0;              // 20261029 ZJH 取整格号 Y
    pOut->dCodeX = 0.0;            // 20261029 ZJH 原值 X
    pOut->dCodeY = 0.0;            // 20261029 ZJH 原值 Y
    pOut->bUnitFromCode = false;   // 20261029 ZJH 缺省：没有单位字段
    pOut->strUnit.clear();         // 20261029 ZJH 缺省：单位串为空
    pOut->bHasP = false;           // 20261107 ZJH 缺省：没有 P 字段（同上，复用出参对象时不沿用上一个码的）
    pOut->dCodeP = 0.0;            // 20261107 ZJH 缺省：P 值 0
    const QStringList lstComma = strText.trimmed().split(strSep);  // 20261031 ZJH 按分隔符切开：前段是 X，后段是 Y 加附加字段
    if (lstComma.size() != 2) return false;                        // 20261031 ZJH 不是恰好两段：不认
    bool bOkX = false;             // 20261031 ZJH X 是否解析成功
    const double dX = lstComma[0].trimmed().toDouble(&bOkX);       // 20261031 ZJH X 的数值
    if (!bOkX) return false;       // 20261031 ZJH X 不是数：不认
    // 逗号之后可能还跟着 " V1 P2 MM"，按空白切开，第一段是 Y，其余是附加字段
    const QStringList lstTail = lstComma[1].trimmed().split(QRegularExpression(QStringLiteral(R"re(\s+)re")),
                                                            Qt::SkipEmptyParts);
    if (lstTail.isEmpty()) return false;  // 20261031 ZJH 分隔符后面是空的：不认
    bool bOkY = false;                    // 20261031 ZJH Y 是否解析成功
    const double dY = lstTail[0].toDouble(&bOkY);  // 20261031 ZJH Y 的数值
    if (!bOkY) return false;                       // 20261031 ZJH Y 不是数：不认
    pOut->nCellX = static_cast<int>(std::lround(dX));  // 20261031 ZJH 取整的 X：给界面显示，简式码也直接当格号用
    pOut->nCellY = static_cast<int>(std::lround(dY));  // 20261031 ZJH 取整的 Y：用途同上
    pOut->dCodeX = dX;   // 20261029 ZJH 全仓审核 A2-17：原值留着（带单位时先除格距再用，不先按整毫米取整）
    pOut->dCodeY = dY;   // 20261029 ZJH 同上
    // 附加字段里找单位：不是 V…/P… 开头、且不是纯数字的那一段就是单位（实测是 "MM"）
    for (int i = 1; i < lstTail.size(); ++i) {
        const QString t = lstTail[i];  // 20261031 ZJH 当前附加字段
        // 20261107 ZJH P 字段记下数值（真板口径 = 符号跨几格，AlignSim 口径 = 格距；用哪种由 calibJudgeCodeUnits 定），只认第一个
        if (!pOut->bHasP && t.size() > 1 && t.startsWith(QLatin1Char('P'), Qt::CaseInsensitive)) {
            bool bOkP = false;                                // 20261107 ZJH P 后面是不是数
            const double dP = t.mid(1).toDouble(&bOkP);       // 20261107 ZJH P 后面的数
            if (bOkP) { pOut->bHasP = true; pOut->dCodeP = dP; }   // 20261107 ZJH 是数才记（"PX" 之类不算）
        }
        // 20261031 ZJH V 开头是格式版本、P 开头是符号跨几格，都不是单位
        if (t.startsWith(QLatin1Char('V'), Qt::CaseInsensitive)
            || t.startsWith(QLatin1Char('P'), Qt::CaseInsensitive)) continue;
        bool bNum = false;             // 20261031 ZJH 是否纯数字
        t.toDouble(&bNum);             // 20261031 ZJH 试着按数字解析
        if (bNum) continue;            // 20261031 ZJH 纯数字不是单位
        pOut->strUnit = t.toUpper();   // 20261031 ZJH 单位统一成大写
        pOut->bUnitFromCode = true;    // 20261031 ZJH 标记码内容带单位
        break;  // 20261031 ZJH 只认第一个单位字段
    }
    return true;                       // 20261031 ZJH 解析成功
}

// 20260913 ZJH 板→像素的近似映射。**必须支持投影而不能只做仿射**：板是斜着拍的，
// 相机对一个倾斜平面成的像带透视，仿射装不下那一项。实测只用仿射时吸附残差 0.119 格（约 6 px），
// 换成投影 + 用已认的角点迭代重拟之后降到百分之几格
struct BoardMap {
    HHomMat2D hoMat;  // 20261031 ZJH 板到像素（或反向）的二维变换矩阵
    bool      bProjective = false;  // 20261031 ZJH 真为投影矩阵，假为仿射矩阵
    // 20261107 ZJH T2：三次多项式一档（严格档用）。投影只装得下「针孔看平面」，装不下镜头畸变——视场角上 2% 的桶形畸变（合成图 κ = −1500）
    // 在板边让预测格点偏出 0.25 格以上、挑错候选。二元三次多项式（10 项）在板所在的那一片里把畸变吃到百分之一格量级
    bool      bPoly = false;        // 20261107 ZJH 真 = 用下面的多项式
    double    arrPolyA[10] = {};    // 20261107 ZJH 第一个输出（row 或板 X）的系数
    double    arrPolyB[10] = {};    // 20261107 ZJH 第二个输出（col 或板 Y）的系数
    double    dInCx = 0.0, dInCy = 0.0, dInS = 1.0;   // 20261107 ZJH 输入归一化：(x − cx) / s、(y − cy) / s（条件数）

    // 20261031 ZJH 把一个点按映射变换过去：板格坐标进、像素 row/col 出（反向映射则相反），失败返回假
    bool toPixel(double dBx, double dBy, double* pRow, double* pCol) const {
        if (bPoly) {                // 20261107 ZJH T2：多项式档
            const double x = (dBx - dInCx) / dInS, y = (dBy - dInCy) / dInS;   // 20261107 ZJH 归一化输入
            const double arrT[10] = {1.0, x, y, x * x, x * y, y * y, x * x * x, x * x * y, x * y * y, y * y * y};   // 20261107 ZJH 基函数
            double a = 0.0, b = 0.0;   // 20261107 ZJH 两个输出
            for (int k = 0; k < 10; ++k) { a += arrPolyA[k] * arrT[k]; b += arrPolyB[k] * arrT[k]; }
            *pRow = a; *pCol = b;      // 20261107 ZJH 交回
            return std::isfinite(a) && std::isfinite(b);   // 20261107 ZJH 数值正常才算成
        }
        try {                       // 20261031 ZJH HALCON 运算可能抛异常
            if (!bProjective) { *pRow = hoMat.AffineTransPoint2d(dBx, dBy, pCol); return true; }  // 20261031 ZJH 仿射：直接变换
            double dQy = 0.0, dQw = 0.0;  // 20261031 ZJH 齐次坐标的另外两个分量
            const double dQx = hoMat.ProjectiveTransPoint2d(dBx, dBy, 1.0, &dQy, &dQw);           // 20261031 ZJH 投影：按齐次坐标变换
            if (!(std::fabs(dQw) > 1e-12)) return false;  // 20261031 ZJH 齐次分量接近 0：点在无穷远，变换失败
            *pRow = dQx / dQw; *pCol = dQy / dQw;         // 20261031 ZJH 齐次坐标除回普通坐标
            return true;  // 20261031 ZJH 变换成功
        } catch (HException&) { return false; }           // 20261031 ZJH HALCON 抛异常时按失败处理
    }
};

// 20260913 ZJH 拟映射。点够多就走投影（4 点起），否则退回仿射（3 点起）。
// 同时把反向映射也拟出来——投影矩阵没法用 hom_mat2d_invert（那个只认 6 元仿射），
// 把点对反过来再拟一次是既正确又最省事的办法（与 CalibTable 里同一条做法）
bool fitBoardMap(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx,
                 BoardMap* pFwd, BoardMap* pInv) {
    const qsizetype n = vecCell.size();   // 20260929 ZJH 点对个数；与容器的 size() 同型，不做收窄
    if (n < 3 || n != vecPx.size()) return false;  // 20261031 ZJH 点不够或两组点数不一致：拟不了
    try {  // 20261031 ZJH HALCON 拟合可能抛异常
        HTuple htCx, htCy, htPr, htPc, htOne;      // 20261031 ZJH 板格 X、板格 Y、像素 row、像素 col、齐次分量 1
        for (int i = 0; i < n; ++i) {              // 20261031 ZJH 逐对装进 HTuple
            htCx.Append(HTuple(vecCell[i].x));     // 20261031 ZJH 板格 X
            htCy.Append(HTuple(vecCell[i].y));    // 20261031 ZJH 板格 Y
            htPr.Append(HTuple(vecPx[i].x));      // 像素 row 放第一槽（与仓库其余部分同口径）
            htPc.Append(HTuple(vecPx[i].y));      // 20261031 ZJH 像素 col
            htOne.Append(HTuple(1.0));            // 20261031 ZJH 齐次分量恒为 1
        }
        const bool bProj = (n >= 4);              // 20261031 ZJH 4 对及以上走投影，否则仿射
        pFwd->bProjective = bProj;                // 20261031 ZJH 正向映射的类型
        pInv->bProjective = bProj;                // 20261031 ZJH 反向映射的类型
        if (bProj) {  // 20261031 ZJH 投影：正反两个方向各用 DLT 拟一次
            pFwd->hoMat.HomVectorToProjHomMat2d(htCx, htCy, htOne, htPr, htPc, htOne, "normalized_dlt");  // 20261031 ZJH 正向：板格到像素
            pInv->hoMat.HomVectorToProjHomMat2d(htPr, htPc, htOne, htCx, htCy, htOne, "normalized_dlt");  // 20261031 ZJH 反向：像素到板格
        } else {      // 20261031 ZJH 仿射：正反两个方向各拟一次
            pFwd->hoMat.VectorToHomMat2d(htCx, htCy, htPr, htPc);  // 20261031 ZJH 正向：板格到像素
            pInv->hoMat.VectorToHomMat2d(htPr, htPc, htCx, htCy);  // 20261031 ZJH 反向：像素到板格
        }
        return true;  // 20261031 ZJH 拟合成功
    } catch (HException&) {  // 20261031 ZJH HALCON 拟合失败
        return false;  // 20261031 ZJH 拟合失败返回假
    }
}

// 20261107 ZJH T2：最小二乘拟一个方向的二元三次多项式（in → out），交回成没成。10×10 正规方程、列主元高斯消元；点太少或退化交回假
bool fitPolyOneWay(const QVector<Vec2>& vecIn, const QVector<Vec2>& vecOut, BoardMap* pMap) {
    const qsizetype n = vecIn.size();                  // 20261107 ZJH 点数
    if (n < 30 || vecOut.size() != n) return false;    // 20261107 ZJH 至少 3 倍于未知数才拟
    double dCx = 0.0, dCy = 0.0;                       // 20261107 ZJH 输入重心
    for (const Vec2& v : vecIn) { dCx += v.x; dCy += v.y; }
    dCx /= static_cast<double>(n); dCy /= static_cast<double>(n);
    double dS = 0.0;                                   // 20261107 ZJH 输入尺度（到重心的均方根距离）
    for (const Vec2& v : vecIn) dS += (v.x - dCx) * (v.x - dCx) + (v.y - dCy) * (v.y - dCy);
    dS = std::sqrt(dS / static_cast<double>(n));
    if (!(dS > 1e-9)) return false;                    // 20261107 ZJH 点挤成一团：拟不了
    double arrM[10][12] = {};                          // 20261107 ZJH 增广正规方程 [AᵀA | Aᵀa | Aᵀb]
    for (qsizetype i = 0; i < n; ++i) {                // 20261107 ZJH 逐点累加
        const double x = (vecIn[i].x - dCx) / dS, y = (vecIn[i].y - dCy) / dS;   // 20261107 ZJH 归一化输入
        const double arrT[10] = {1.0, x, y, x * x, x * y, y * y, x * x * x, x * x * y, x * y * y, y * y * y};
        for (int r = 0; r < 10; ++r) {
            for (int c = 0; c < 10; ++c) arrM[r][c] += arrT[r] * arrT[c];
            arrM[r][10] += arrT[r] * vecOut[i].x;
            arrM[r][11] += arrT[r] * vecOut[i].y;
        }
    }
    for (int c = 0; c < 10; ++c) {                     // 20261107 ZJH 列主元消元
        int nPiv = c;                                  // 20261107 ZJH 主元行
        for (int r = c + 1; r < 10; ++r) if (std::fabs(arrM[r][c]) > std::fabs(arrM[nPiv][c])) nPiv = r;
        if (!(std::fabs(arrM[nPiv][c]) > 1e-12)) return false;   // 20261107 ZJH 奇异：点排成一条线之类
        if (nPiv != c) for (int k = 0; k < 12; ++k) std::swap(arrM[c][k], arrM[nPiv][k]);
        for (int r = 0; r < 10; ++r) {                 // 20261107 ZJH 消去其余行
            if (r == c) continue;
            const double f = arrM[r][c] / arrM[c][c];
            for (int k = c; k < 12; ++k) arrM[r][k] -= f * arrM[c][k];
        }
    }
    for (int k = 0; k < 10; ++k) { pMap->arrPolyA[k] = arrM[k][10] / arrM[k][k]; pMap->arrPolyB[k] = arrM[k][11] / arrM[k][k]; }   // 20261107 ZJH 解
    pMap->dInCx = dCx; pMap->dInCy = dCy; pMap->dInS = dS;   // 20261107 ZJH 归一化参数
    pMap->bPoly = true;                                      // 20261107 ZJH 用多项式
    return true;                                             // 20261107 ZJH 拟成
}

// 20261107 ZJH T2：正反两个方向都拟成三次多项式（板格 ↔ 像素）
bool fitBoardPoly(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx, BoardMap* pFwd, BoardMap* pInv) {
    BoardMap f, i;   // 20261107 ZJH 先拟到临时量，两个都成才替换
    if (!fitPolyOneWay(vecCell, vecPx, &f) || !fitPolyOneWay(vecPx, vecCell, &i)) return false;
    *pFwd = f; *pInv = i;   // 20261107 ZJH 替换
    return true;            // 20261107 ZJH 拟成
}

// 20260913 ZJH 两个码就能定姿态（相似变换：平移+旋转+尺度），够用来起步。
// 三个以上走仿射，能一并吃掉板的轻微透视
bool fitFromTwoCodes(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx, BoardMap* pOut) {
    if (vecCell.size() < 2) return false;  // 20261031 ZJH 不足两个码：定不了姿态
    const double dDCellX = vecCell[1].x - vecCell[0].x, dDCellY = vecCell[1].y - vecCell[0].y;  // 20261031 ZJH 两个码在板格里的差向量
    const double dDPxR = vecPx[1].x - vecPx[0].x, dDPxC = vecPx[1].y - vecPx[0].y;              // 20261031 ZJH 两个码在像素里的差向量（row、col）
    const double dCellLen = std::hypot(dDCellX, dDCellY);  // 20261031 ZJH 两码在板格里的距离
    if (!(dCellLen > 1e-9)) return false;                  // 20261031 ZJH 两码板坐标重合：定不了尺度
    const double dScale = std::hypot(dDPxR, dDPxC) / dCellLen;  // 20261031 ZJH 尺度：像素距离除以板格距离
    const double dAng = std::atan2(dDPxR, dDPxC) - std::atan2(dDCellY, dDCellX);  // 20261031 ZJH 旋转角：像素方向角减去板格方向角
    const double c = std::cos(dAng) * dScale, s = std::sin(dAng) * dScale;        // 20261031 ZJH 带尺度的余弦与正弦
    // 板 (x, y) → 像素 (row, col)：row = s·x + c·y + tr，col = c·x − s·y + tc
    const double dTr = vecPx[0].x - (s * vecCell[0].x + c * vecCell[0].y);        // 20261031 ZJH row 方向的平移
    const double dTc = vecPx[0].y - (c * vecCell[0].x - s * vecCell[0].y);        // 20261031 ZJH col 方向的平移
    const double arr[6] = {s, c, dTr, c, -s, dTc};  // 20261031 ZJH 拼成 2 行 3 列的仿射矩阵
    try {  // 20261031 ZJH 构造矩阵可能抛异常
        pOut->hoMat = HHomMat2D(HTuple(arr, 6));    // 20261031 ZJH 用 6 个元素构造仿射矩阵
        pOut->bProjective = false;                  // 20261031 ZJH 相似变换是仿射
        return true;  // 20261031 ZJH 起步映射拟好了
    } catch (HException&) {  // 20261031 ZJH 构造失败
        return false;  // 20261031 ZJH 返回失败
    }
}

// 20260913 ZJH 按给定周期把原始角点吸到格点上，返回**去重后**的格点数。
// 只做计数，不产出角点——它是给「格距填错自检」用的对照量：同一批原始角点，
// 网格加密一倍之后能多站住多少个格点。去重是必须的，points_sojka 成簇出点，
// 不去重的话一个格点会被记好几次，两个周期下的数就没法比
int snapCount(const BoardMap& mapInv, const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol,
              double dPeriod, double dTolerance) {
    QSet<qint64> setCell;  // 20261031 ZJH 已吸到的格点编号，去重用
    for (Hlong i = 0; i < htRow.Length(); ++i) {  // 20261031 ZJH 逐个原始角点
        double dBx = 0.0, dBy = 0.0;              // 20261031 ZJH 角点映回的板格坐标
        if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;  // 20261031 ZJH 映射失败的角点跳过
        const double dGx = dBx / dPeriod, dGy = dBy / dPeriod;                  // 20261031 ZJH 按周期归一化
        const double dNx = std::round(dGx), dNy = std::round(dGy);              // 20261031 ZJH 最近的格点编号
        if (std::hypot(dGx - dNx, dGy - dNy) * dPeriod > dTolerance) continue;  // 20261031 ZJH 离格点太远：不算吸到
        // 格点编号做键。加密一倍时编号也翻倍，两套编号互不冲突，正是想要的
        const qint64 nKey = (static_cast<qint64>(std::llround(dNx)) << 32)
                            ^ static_cast<quint32>(static_cast<qint32>(std::llround(dNy)));
        setCell.insert(nKey);  // 20261031 ZJH 记下这个格点
    }
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报数；格子数受标定板行列数所限（百级），显式转换不会越界
    return static_cast<int>(setCell.size());
}

// 20261107 ZJH T2：量「码值差与实测格数之比」——码值空间里角点格的周期（码值单位 / 格）。
// 做法：只用码中心拟「码原值 → 像素」的映射，把原始角点（去掉码块里的、去掉成簇的重复点）投回码值空间：
//   ① 起步值：码符号边长（px）折成格（÷ kSymbolCells）、乘该码处映射的局部尺度（码值单位 / px），各码取中位数——±6% 以内。
//      不用角点最近邻起步：AlignSim 最小码间距 4 时码块几乎铺满板，码块外剩下的角点彼此隔两格，最近邻量出来不是一格（实测比值 0.295）；
//   ② 在起步值 ±20% 里找「格点对齐度」最高的周期：x、y 两向各算 |Σ e^{2πi·u/q}| / N（相位无关），两者之积最大处。
//      ±20% 里不会撞上半周期 / 倍周期（那在 50% / 100% 开外），所以不会认错倍数；对齐度太低（映射拟得太差）交回 0（量不出，按现有口径）
// 参数：vecVal - 码原值（X、Y）；vecPx - 码中心像素（x 放 row、y 放 col）；vecSide - 码符号边长（px）；htRow / htCol - 原始角点。
// 返回：比值（量不出 0）
double measureCodeRatio(const QVector<Vec2>& vecVal, const QVector<Vec2>& vecPx, const QVector<double>& vecSide,
                        const HTuple& htRow, const HTuple& htCol) {
    const qsizetype nCodes = vecVal.size();                       // 20261107 ZJH 码数
    if (nCodes < 2 || vecPx.size() != nCodes || vecSide.size() != nCodes) return 0.0;   // 20261107 ZJH 不足两个码：量不了
    BoardMap mapFwd, mapInv;   // 20261107 ZJH 码原值 ↔ 像素
    bool bFit = false;         // 20261107 ZJH 拟成没有
    if (nCodes >= 3) {         // 20261107 ZJH 三个码起：仿射 / 投影（码共线时拟不出）
        bFit = fitBoardMap(vecVal, vecPx, &mapFwd, &mapInv);
    }
    if (!bFit) {               // 20261107 ZJH 两个码（或三个以上拟不出）：前两个码起相似变换，反向求逆
        bFit = fitFromTwoCodes(vecVal, vecPx, &mapFwd);
        if (bFit) {
            try { mapInv.hoMat = mapFwd.hoMat.HomMat2dInvert(); mapInv.bProjective = false; }   // 20261107 ZJH 仿射求逆
            catch (HException&) { bFit = false; }                                               // 20261107 ZJH 求逆失败
        }
    }
    if (!bFit) return 0.0;     // 20261107 ZJH 拟不出：量不了
    std::vector<double> vecS(vecSide.cbegin(), vecSide.cend());   // 20261107 ZJH 符号边长
    std::nth_element(vecS.begin(), vecS.begin() + static_cast<std::ptrdiff_t>(vecS.size() / 2), vecS.end());
    const double dCellPx = vecS[vecS.size() / 2] / kSymbolCells;  // 20261107 ZJH 估计的格距（px）：符号边长中位数折成格
    if (!(dCellPx > 2.0)) return 0.0;                             // 20261107 ZJH 码小得离谱：量不了
    // 20261107 ZJH 去掉码块里的（码块 2×2 格，内部模块角点离码中心不到 √2 格，留到 1.6 格）、去掉成簇的重复点（同一角点 0.25 格内只留一个）
    const double dMerge = 0.25 * dCellPx;   // 20261107 ZJH 去重半径
    const double dBlock = 1.6 * dCellPx;    // 20261107 ZJH 码块排除半径
    QHash<qint64, QVector<int>> mapBucket;  // 20261107 ZJH 去重用的桶（桶边 = 去重半径）
    QVector<Vec2> vecKept;                  // 20261107 ZJH 留下的角点（x = row、y = col）
    for (Hlong i = 0; i < htRow.Length(); ++i) {   // 20261107 ZJH 逐个原始角点
        const double r = htRow[i].D(), c = htCol[i].D();   // 20261107 ZJH 位置
        bool bSkip = false;                                // 20261107 ZJH 丢不丢
        for (const Vec2& p : vecPx) if (std::hypot(p.x - r, p.y - c) < dBlock) { bSkip = true; break; }   // 20261107 ZJH 在码块里
        if (bSkip) continue;
        const qint64 bx = static_cast<qint64>(std::floor(c / dMerge)), by = static_cast<qint64>(std::floor(r / dMerge));   // 20261107 ZJH 所在桶
        for (qint64 dy = -1; dy <= 1 && !bSkip; ++dy) for (qint64 dx = -1; dx <= 1 && !bSkip; ++dx) {   // 20261107 ZJH 附近 9 个桶
            const auto it = mapBucket.constFind(((bx + dx) << 32) ^ static_cast<quint32>(static_cast<qint32>(by + dy)));
            if (it == mapBucket.constEnd()) continue;
            for (int k : *it) if (std::hypot(vecKept[k].x - r, vecKept[k].y - c) < dMerge) { bSkip = true; break; }   // 20261107 ZJH 已有一个：重复
        }
        if (bSkip) continue;
        mapBucket[(bx << 32) ^ static_cast<quint32>(static_cast<qint32>(by))].push_back(static_cast<int>(vecKept.size()));   // 20261107 ZJH 入桶
        vecKept.push_back(Vec2{r, c});   // 20261107 ZJH 留下
    }
    if (vecKept.size() < 8) return 0.0;   // 20261107 ZJH 角点太少：量不了
    QVector<Vec2> vecVal2;                // 20261107 ZJH 留下的角点投回码值空间
    QVector<int> vecSrc;                  // 20261107 ZJH 对应 vecKept 下标
    for (int k = 0; k < vecKept.size(); ++k) {
        Vec2 v;   // 20261107 ZJH 码值空间坐标
        if (!mapInv.toPixel(vecKept[k].x, vecKept[k].y, &v.x, &v.y)) continue;   // 20261107 ZJH 投不回：跳过
        vecVal2.push_back(v);
        vecSrc.push_back(k);
    }
    if (vecVal2.size() < 8) return 0.0;   // 20261107 ZJH 太少
    // 20261107 ZJH ① 起步值：每个码处映射的局部尺度（码值单位 / px，雅可比行列式开方）× 符号边长折成的格（px），取中位数
    std::vector<double> vecQ0;   // 20261107 ZJH 各码给的起步值
    for (qsizetype i = 0; i < nCodes; ++i) {
        double x0 = 0.0, y0 = 0.0, x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;   // 20261107 ZJH 码中心与行、列各挪 1 px 处的码值
        if (!mapInv.toPixel(vecPx[i].x, vecPx[i].y, &x0, &y0) || !mapInv.toPixel(vecPx[i].x + 1.0, vecPx[i].y, &x1, &y1)
            || !mapInv.toPixel(vecPx[i].x, vecPx[i].y + 1.0, &x2, &y2)) continue;   // 20261107 ZJH 映射失败：这个码不给
        const double dScale = std::sqrt(std::fabs((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)));   // 20261107 ZJH 局部尺度（码值单位 / px）
        if (dScale > 0.0 && vecSide[i] > 0.0) vecQ0.push_back(dScale * vecSide[i] / kSymbolCells);  // 20261107 ZJH 一格合多少码值单位
    }
    if (vecQ0.empty()) return 0.0;   // 20261107 ZJH 一个都给不出
    std::nth_element(vecQ0.begin(), vecQ0.begin() + static_cast<std::ptrdiff_t>(vecQ0.size() / 2), vecQ0.end());
    const double dQ0 = vecQ0[vecQ0.size() / 2];   // 20261107 ZJH 起步周期
    if (!(dQ0 > 0.0) || !std::isfinite(dQ0)) return 0.0;   // 20261107 ZJH 量出来不像话
    // 20261107 ZJH ② 起步值 ±20% 里按 0.2% 一步找格点对齐度最高的周期
    double dBestQ = dQ0, dBestScore = -1.0;   // 20261107 ZJH 最好的周期与对齐度
    for (double dQ = dQ0 * 0.8; dQ <= dQ0 * 1.2; dQ *= 1.002) {
        double sx = 0.0, cx = 0.0, sy = 0.0, cy = 0.0;   // 20261107 ZJH 两向的正弦 / 余弦和
        for (const Vec2& v : vecVal2) {
            sx += std::sin(2.0 * kPi * v.x / dQ); cx += std::cos(2.0 * kPi * v.x / dQ);
            sy += std::sin(2.0 * kPi * v.y / dQ); cy += std::cos(2.0 * kPi * v.y / dQ);
        }
        const double dScore = std::hypot(sx, cx) * std::hypot(sy, cy);   // 20261107 ZJH 对齐度（未归一，只比大小）
        if (dScore > dBestScore) { dBestScore = dScore; dBestQ = dQ; }
    }
    const double n = static_cast<double>(vecVal2.size());   // 20261107 ZJH 点数
    // 20261107 ZJH 对齐度太低（两向结果长度之积不到 0.04，即平均每向不到 0.2）：映射拟得太差，量不出（起步值只准到 ±6%，拿它判口径会误判）。
    // 随机点的结果长度约 1/√N（百来个点时积约 0.01），0.04 在它四倍之上；门槛取 0.09 时最小码间距 4 的格坐标板量不出（码块外只剩隔两格的角点、
    // 其余多是板边杂点），判不出口径后格距自检还误报「大了一倍」——0.04 下实测量出 0.993
    return (dBestScore / (n * n) >= 0.04) ? dBestQ : 0.0;
}

}   // namespace

// 20261029 ZJH 全仓审核 A2-17：见头文件（原样转给本文件的 parseCodeText，检测器与用例走同一份）
bool calibParseBoardCode(const QString& strText, const QString& strSep, CalibBoardCode* pOut) {
    return parseCodeText(strText, strSep, pOut);   // 20261029 ZJH 解析成没成原样交回
}

// 20261029 ZJH 全仓审核 A2-17：见头文件
void calibBoardCodeCell(const CalibBoardCode& code, double dCellPitchMm, double* pCellX, double* pCellY) {
    // 20260913 ZJH 码内容自带单位（如 MM）时那对数字是**毫米**，要先折成「格」才能与棋盘格对齐；简式内容本来就是格
    if (code.bUnitFromCode) {   // 20261029 ZJH 全仓审核 A2-17：带单位——用不取整的原值除格距（原来先按整毫米取整，0.5 mm 板错一格）
        // 20261029 ZJH 除完不再取整：格距填错时（1 mm 板填 2 mm）商本来就是半格，取整会把几个码拉向不同方向、拟出歪的起步映射，
        // 格距自检（半格 / 双格收成比）就量不准了；填对时商本身就是整数，取不取整一样
        *pCellX = code.dCodeX / dCellPitchMm;   // 20261029 ZJH 格坐标 X
        *pCellY = code.dCodeY / dCellPitchMm;   // 20261029 ZJH 格坐标 Y
        return;                                 // 20261029 ZJH 折好了
    }
    *pCellX = code.nCellX;   // 20261029 ZJH 简式：数字本身就是格（整数格号，与原来同口径）
    *pCellY = code.nCellY;   // 20261029 ZJH 同上
}

// 20261107 ZJH 码坐标口径判定（见头文件的规则 0–6）
CalibCodeUnitsJudgement calibJudgeCodeUnits(bool bUnitFromCode, int nCodes, double dRatio, double dPitchMm, bool bHasP, double dP) {
    CalibCodeUnitsJudgement j;   // 20261107 ZJH 交回值
    if (!bUnitFromCode) {        // 20261107 ZJH 0. 简式码：数字本身就是格（现有口径），不用判
        j.eUnits = CalibCodeUnits::Cells;   // 20261107 ZJH 格坐标
        return j;                           // 20261107 ZJH 交回：不判
    }
    j.eUnits = CalibCodeUnits::Millimeters;   // 20261107 ZJH 带单位全式码的现有口径：毫米（判不出时就按它）
    if (nCodes < 2 || !(dRatio > 0.0) || !std::isfinite(dRatio)) {   // 20261107 ZJH 1. 少于 2 个码 / 比值量不出
        j.strReason = QCoreApplication::translate("CalibCodedBoard", "只有 %1 个码、量不出码值差与格数之比：码坐标口径判不出，按毫米读").arg(nCodes);   // 20261107 ZJH 说清为什么不判
        return j;                                                    // 20261107 ZJH 交回：按现有口径
    }
    const bool bNear1 = std::fabs(dRatio - 1.0) <= kCodeRatioTol;                 // 20261107 ZJH 比值 ≈ 1（格坐标的样子）
    const bool bNearPitch = std::fabs(dRatio - dPitchMm) <= kCodeRatioTol * dPitchMm;   // 20261107 ZJH 比值 ≈ 格距（毫米的样子）
    if (bNear1 && bNearPitch) {   // 20261107 ZJH 2. 格距 ≈ 1：两种读法数值一样
        j.strReason = QCoreApplication::translate("CalibCodedBoard", "格距 %1 mm 与 1 太近，码坐标是格还是毫米读数一样，按毫米读")
                          .arg(dPitchMm, 0, 'g', 6);   // 20261107 ZJH 说清判不出的原因
        return j;                                      // 20261107 ZJH 交回：按现有口径
    }
    if (bNearPitch) {             // 20261107 ZJH 3. 比值 ≈ 格距：码值是毫米（真板口径，P 是码跨几格，不核对）
        j.bJudged = true;         // 20261107 ZJH 判出来了
        j.strReason = QCoreApplication::translate("CalibCodedBoard", "码坐标按毫米读（码值差 / 格数 = %1 ≈ 格距）").arg(dRatio, 0, 'f', 3);   // 20261107 ZJH 判定依据
        return j;                 // 20261107 ZJH 交回：毫米
    }
    if (bNear1) {                 // 20261107 ZJH 比值 ≈ 1、格距 ≉ 1：码值是格（格坐标板），或真板（毫米、格距 1 mm）而格距填错——两者图上一样，看 P
        // 20261107 ZJH P2 是真板「码跨 2 格」的写法，AlignSim 码块也恰好跨 2 格：P2 两种口径都说得通，当不了格距的证据
        const bool bP2 = bHasP && std::fabs(dP - 2.0) < 1e-9;
        if (bHasP && !bP2) {      // 20261107 ZJH 4. 有 P 且不是 P2：只能是 AlignSim 的格距 → 格坐标
            j.eUnits = CalibCodeUnits::Cells;   // 20261107 ZJH 格坐标
            j.bJudged = true;                   // 20261107 ZJH 判出来了
            j.strReason = QCoreApplication::translate("CalibCodedBoard", "码坐标按格坐标读（AlignSim 口径，码值差 / 格数 = %1）").arg(dRatio, 0, 'f', 3);   // 20261107 ZJH 判定依据
            if (std::fabs(dP - dPitchMm) > kCodeRatioTol * dPitchMm) {   // 20261107 ZJH P（板上印的格距）与填的不一致：说一句，按填的读
                j.strNote = QCoreApplication::translate("CalibCodedBoard", "码里写的格距 P%1 与填的 %2 mm 不一致，物理坐标按填的算，请核对")
                                .arg(dP, 0, 'g', 6).arg(dPitchMm, 0, 'g', 6);
            }
            return j;             // 20261107 ZJH 交回：格坐标
        }
        // 20261107 ZJH 5. 没有 P，或 P2：判不出，按现有口径（毫米）——真板格距填错时现有格距自检照旧拦
        j.bAmbiguousP2 = bP2 && std::fabs(dP - dPitchMm) <= kCodeRatioTol * dPitchMm;   // 20261107 ZJH P2 又正好等于填的格距：两义
        j.strReason = bP2 ? QCoreApplication::translate("CalibCodedBoard", "码值差 / 格数 = %1 而格距填 %2 mm，码里 P2 分不出是「码跨 2 格」还是「格距 2 mm」：按毫米读")
                                .arg(dRatio, 0, 'f', 3).arg(dPitchMm, 0, 'g', 6)
                          : QCoreApplication::translate("CalibCodedBoard", "码值差 / 格数 = %1 而格距填 %2 mm，码里没有 P 字段可核对：按毫米读")
                                .arg(dRatio, 0, 'f', 3).arg(dPitchMm, 0, 'g', 6);
        return j;                 // 20261107 ZJH 交回：按现有口径
    }
    // 20261107 ZJH 6. 比值既不 ≈ 1 也不 ≈ 格距：码值只能是毫米、格距应是比值那么多——与填的矛盾，拒
    j.bReject = true;                    // 20261107 ZJH 拒
    j.dMeasuredPitchMm = dRatio;         // 20261107 ZJH 该填多少
    // 20261107 ZJH 只给约数、让照板上的标称填：比值量得准到 0.3% 量级，照抄量到的数（如 2.49）会把这点误差变成整块板的比例误差
    j.strReason = QCoreApplication::translate("CalibCodedBoard", "码值差与实测格数之比是 %1：码坐标若是格坐标这个比应为 1，若是毫米则格距约 %3 mm，"
                                          "与填的 %2 mm 对不上——照板上的标称格距改了再试（或换回对应的板）")
                      .arg(dRatio, 0, 'f', 3).arg(dPitchMm, 0, 'g', 6).arg(dRatio, 0, 'g', 3);
    return j;                            // 20261107 ZJH 交回：拒
}

// 20261031 ZJH 检出一张图上的角点并赋予板坐标：码定身份、鞍点定精度、映射吸附，失败时 strError 写原因
CalibBoardDetection CalibCodedBoardDetector::detect(const HImage& hoImage, const CalibCodedBoardSpec& spec) {
    CalibBoardDetection out;  // 20261031 ZJH 检测结果，缺省为失败
    if (!(spec.dCellPitchMm > 0.0)) {  // 20261031 ZJH 格距不是正数（含 NaN）：拒
        out.strError = QCoreApplication::translate("CalibCodedBoard", "格距必须是正数，收到 %1 mm").arg(spec.dCellPitchMm);  // 20261031 ZJH 报出收到的格距
        return out;                    // 20261031 ZJH 返回失败结果
    }

    try {  // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
        // ---------------- ① 码 → 身份 ----------------
        // 20260913 ZJH 按模块尺寸窗口逐档试，解出 ≥2 个码就停。**不能开一个大范围**：
        // 实测 2–100 在 3648×5472 的真图上一个码都解不出（搜索空间炸了），15–60 立刻解出 13 个
        QVector<Vec2> vecCodeCell, vecCodePx;
        QVector<double> vecCodeSide;   // 20261107 ZJH T2：每个码的符号边长（px），量码值差 / 格数时估格距用
        for (int nWin = 0; nWin < spec.vecModuleWindows.size(); ++nWin) {  // 20261031 ZJH 按模块尺寸窗口逐档试
            const QPair<int, int>& win = spec.vecModuleWindows[nWin];      // 20261031 ZJH 本档的模块尺寸上下限（像素）
            out.vecCodes.clear();  // 20261031 ZJH 每档重来：清掉上一档的码
            vecCodeCell.clear();   // 20261031 ZJH 清掉上一档的码格坐标
            vecCodePx.clear();     // 20261031 ZJH 清掉上一档的码像素坐标
            vecCodeSide.clear();   // 20261107 ZJH 清掉上一档的符号边长
            HDataCode2D hoModel;   // 20261031 ZJH DataMatrix 码模型
            HTuple htCreateName, htCreateVal;  // 20261031 ZJH 建模型的参数名与参数值
            htCreateName.Append(HTuple("default_parameters"));  // 20261031 ZJH 用最大识别率的缺省参数组
            htCreateVal.Append(HTuple("maximum_recognition"));  // 20261031 ZJH 对应的参数值
            htCreateName.Append(HTuple("module_size_min"));     // 20261031 ZJH 模块尺寸下限
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.first)));  // 20261031 ZJH 本档下限值
            htCreateName.Append(HTuple("module_size_max"));             // 20261031 ZJH 模块尺寸上限
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.second)));  // 20261031 ZJH 本档上限值
            hoModel.CreateDataCode2dModel(HString("Data Matrix ECC 200"), htCreateName, htCreateVal);  // 20261031 ZJH 建 DataMatrix ECC200 模型
            // 20260913 ZJH 见 kMaxCodes 的注释：不给这个参数只会回来一个码
            HTuple htFindName, htFindVal;  // 20261031 ZJH 找码的参数名与参数值
            htFindName.Append(HTuple("stop_after_result_num"));  // 20261031 ZJH 找到多少个才停
            htFindVal.Append(HTuple(kMaxCodes));                 // 20261031 ZJH 最多收 kMaxCodes 个
            HTuple htHandles, htStrings;   // 20261031 ZJH 码句柄与解出的文字
            HXLDCont hoSymbols;            // 20261031 ZJH 码的符号轮廓
            try {  // 20261031 ZJH 这一档找码失败时换下一档
                hoSymbols = hoModel.FindDataCode2d(hoImage, htFindName, htFindVal, &htHandles, &htStrings);  // 20261031 ZJH 在整幅图上找码
            } catch (HException&) { continue; }  // 20261031 ZJH 这一档找码出错：试下一档
            for (Hlong i = 0; i < htStrings.Length(); ++i) {  // 20261031 ZJH 逐个解出的码
                CalibBoardCode code;  // 20261031 ZJH 当前码
                code.strText = QString::fromUtf8(htStrings[i].S().Text());  // 20261031 ZJH 码的原文
                if (!parseCodeText(code.strText, spec.strCodeSeparator, &code)) continue;  // 20261031 ZJH 码文对不上约定：不要这个码
                HTuple htR, htC;      // 20261031 ZJH 码轮廓的点列
                hoSymbols.SelectObj(i + 1).GetContourXld(&htR, &htC);                      // 20261031 ZJH 取第 i 个符号的轮廓
                if (htR.Length() < 1) continue;  // 20261031 ZJH 轮廓为空：不要这个码
                double dR = 0.0, dC = 0.0;       // 20261031 ZJH 轮廓点的累加和
                for (Hlong k = 0; k < htR.Length(); ++k) { dR += htR[k].D(); dC += htC[k].D(); }  // 20261031 ZJH 累加轮廓点的行列坐标
                code.dRow = dR / htR.Length();   // 20261031 ZJH 码中心行：轮廓点的平均
                code.dCol = dC / htR.Length();   // 20261031 ZJH 码中心列：轮廓点的平均
                // 20261107 ZJH T2：轮廓点不是等距的（符号轮廓是四个角点外加首尾重复点），点平均会偏向重复的那个角——
                // AlignSim 合成图上实测偏 0.2 格以上，码中心那个格点就被码里的模块角点冒名顶替。改用多边形面积重心（与点的疏密无关），轮廓退化时才用点平均
                {
                    double dA2 = 0.0, dSr = 0.0, dSc = 0.0;   // 20261107 ZJH 有向面积 × 2、重心累加
                    for (Hlong k = 0; k < htR.Length(); ++k) {   // 20261107 ZJH 鞋带公式
                        const Hlong k1 = (k + 1) % htR.Length();                                  // 20261107 ZJH 下一点（首尾相接）
                        const double dCross = htC[k].D() * htR[k1].D() - htC[k1].D() * htR[k].D();  // 20261107 ZJH 叉积
                        dA2 += dCross; dSc += (htC[k].D() + htC[k1].D()) * dCross; dSr += (htR[k].D() + htR[k1].D()) * dCross;
                    }
                    if (std::fabs(dA2) > 1.0) { code.dRow = dSr / (3.0 * dA2); code.dCol = dSc / (3.0 * dA2); }   // 20261107 ZJH 面积够才用重心
                }
                out.vecCodes.push_back(code);    // 20261031 ZJH 收进结果
                // 20261107 ZJH T2：码折成格坐标挪到口径判定之后（带单位的全式码先要判 X,Y 是格还是毫米，见 calibJudgeCodeUnits）
                vecCodePx.push_back(Vec2{code.dRow, code.dCol});                 // 20261031 ZJH 码中心像素坐标
                double dArea2 = 0.0;   // 20261107 ZJH 轮廓围成的面积 × 2（鞋带公式）
                for (Hlong k = 0; k < htR.Length(); ++k) {   // 20261107 ZJH 逐条边
                    const Hlong k1 = (k + 1) % htR.Length();  // 20261107 ZJH 下一个点（首尾相接）
                    dArea2 += htC[k].D() * htR[k1].D() - htC[k1].D() * htR[k].D();
                }
                vecCodeSide.push_back(std::sqrt(0.5 * std::fabs(dArea2)));   // 20261107 ZJH 符号边长 ≈ 面积开方
            }
            if (out.vecCodes.size() >= 2) { out.nModuleWindowUsed = nWin; break; }  // 20261031 ZJH 本档解出至少两个码：记下档位，不再试
        }
        if (out.vecCodes.size() < 2) {  // 20261031 ZJH 所有档都没解出两个码
            // 20261031 ZJH 报出只解出几个码，并提示检查视野、过曝或离焦
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只解出 %1 个码（至少要 2 个才定得出板的姿态）："
                                          "检查码是否在视野内、是否过曝或离焦")
                               .arg(out.vecCodes.size());
            return out;  // 20261031 ZJH 返回失败结果
        }

        // ---------------- ② 鞍点 → 精度 ----------------
        // 20261107 ZJH T2：挪到拟板→像素映射之前——码坐标口径要拿这批角点量「码值差 / 格数」，判完才知道码怎么折成格
        HTuple htRow, htCol;  // 20261031 ZJH 原始角点的行列坐标
        // HALCON 偏差：SigmaW 只准落在 [2.0, 3.0]、SigmaD 只准落在 [0.6, 1.0]，
        // 越界报的是「控制参数 3 取值错误」这种看不出是哪一个的错。这里用文档缺省值组合，
        // 只把两个门槛开成参数（它们才是随现场成像变的）
        hoImage.PointsSojka(9, 2.5, 0.75, spec.dMinGrad, spec.dMinApparentness, 0.5,
                            HString("true"), &htRow, &htCol);
        out.nRawCorners = static_cast<int>(htRow.Length());  // 20261031 ZJH 原始角点数，诊断用
        if (out.nRawCorners < 4) {  // 20261031 ZJH 角点太少：图不对
            // 20261031 ZJH 报出角点数，提示离焦、过曝或不是棋盘格
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只找到 %1 个角点：图可能离焦、过曝，或者根本不是棋盘格")
                               .arg(out.nRawCorners);
            return out;             // 20261031 ZJH 返回失败结果
        }

        // ---------------- ②½ 码坐标口径：X,Y 是格还是毫米（20261107 ZJH T2）----------------
        // 20261107 ZJH 带单位的全式码有两种口径（现场真板 = 毫米、AlignSim = 格坐标），格距 ≠ 1 时读错整块板按格距倍数缩放而检测照样「成功」。
        // 判据是几何：码值差与它们之间实测角点格数之比（≈ 1 格坐标、≈ 格距毫米），规则见 calibJudgeCodeUnits
        CalibCodeUnitsJudgement judge;   // 20261107 ZJH 判定结果（简式码不判：格坐标）
        judge.eUnits = CalibCodeUnits::Cells;
        if (out.vecCodes.first().bUnitFromCode) {   // 20261107 ZJH 带单位的全式码才要判
            QVector<Vec2> vecVal;                   // 20261107 ZJH 码原值
            for (const CalibBoardCode& c : out.vecCodes) vecVal.push_back(Vec2{c.dCodeX, c.dCodeY});
            out.dCodeRatio = measureCodeRatio(vecVal, vecCodePx, vecCodeSide, htRow, htCol);   // 20261107 ZJH 量比值
            const CalibBoardCode& c0 = out.vecCodes.first();   // 20261107 ZJH P 字段（同一块板上各码一样）
            judge = calibJudgeCodeUnits(true, static_cast<int>(out.vecCodes.size()), out.dCodeRatio, spec.dCellPitchMm, c0.bHasP, c0.dCodeP);
            if (judge.bReject) {                    // 20261107 ZJH 与填的格距矛盾：拒，说该填多少，不留角点
                out.dMeasuredPitchMm = judge.dMeasuredPitchMm;
                out.strError = judge.strReason;
                return out;                         // 20261107 ZJH 返回失败结果
            }
        }
        out.eCodeUnits = judge.eUnits;              // 20261107 ZJH 按哪种口径读
        out.bCodeUnitsJudged = judge.bJudged;       // 20261107 ZJH 是不是判出来的
        // 20261107 ZJH 给单张找板结果的一句：判出来的说依据（含 P 不一致），判不出的说原因；简式码不说
        if (out.vecCodes.first().bUnitFromCode) out.strNote = judge.strNote.isEmpty() ? judge.strReason : judge.strReason + QCoreApplication::translate("CalibCodedBoard", "；") + judge.strNote;
        // 20260913 ZJH 码内容自带单位（如 MM）时那对数字是**毫米**，要先折成「格」才能与棋盘格对齐；
        // 简式内容本来就是格。折在这一处，下游的吸附、去重、实测格距、物理坐标就只认一个坐标系
        // 20261029 ZJH 全仓审核 A2-17：折算收进 calibBoardCodeCell（用例同一份）
        // 20261107 ZJH T2：判成格坐标时按「格距 1」折（码值本身就是格），毫米口径照旧除格距
        const double dCodeDivisor = (out.eCodeUnits == CalibCodeUnits::Cells) ? 1.0 : spec.dCellPitchMm;
        for (const CalibBoardCode& c : out.vecCodes) {   // 20261107 ZJH 逐码折成格坐标
            Vec2 cell;   // 20261029 ZJH 这个码的格坐标
            calibBoardCodeCell(c, dCodeDivisor, &cell.x, &cell.y);   // 20261029 ZJH 码坐标 → 格坐标
            vecCodeCell.push_back(cell);   // 20261029 ZJH 收进拟映射用的点对
        }

        BoardMap mapFwd, mapInv;  // 20261031 ZJH 正向（板到像素）与反向映射
        bool bFitted = false;     // 20261031 ZJH 映射是否拟成
        if (out.vecCodes.size() >= 3) {  // 20261031 ZJH 三个码及以上：直接拟正反两个映射
            bFitted = fitBoardMap(vecCodeCell, vecCodePx, &mapFwd, &mapInv);  // 20261031 ZJH 4 个码起拟投影，恰好 3 个时拟仿射
        } else {                  // 20261031 ZJH 只有两个码
            // 20260913 ZJH 只有两个码时先用相似变换起步，反向由正向求逆（此时一定是仿射）
            bFitted = fitFromTwoCodes(vecCodeCell, vecCodePx, &mapFwd);       // 20261031 ZJH 相似变换起步
            if (bFitted) {  // 20261031 ZJH 正向拟成了才求逆
                try { mapInv.hoMat = mapFwd.hoMat.HomMat2dInvert(); mapInv.bProjective = false; }  // 20261031 ZJH 正向仿射求逆当反向映射
                catch (HException&) { bFitted = false; }                      // 20261031 ZJH 求逆失败：映射不成
            }
        }
        if (!bFitted) {  // 20261031 ZJH 映射没拟成
            // 20261031 ZJH 报出码数，提示多半是码排成了一条线
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个码拟不出板的姿态（多半是码全挤在一条线上）")
                               .arg(out.vecCodes.size());
            return out;  // 20261031 ZJH 返回失败结果
        }

        // ---------------- ③ 投回板坐标、吸附到整格，并**迭代重拟** ----------------
        // 20260913 ZJH 起步的映射只由几个码中心拟出来，跨过整幅图就不够准（实测残差 0.119 格 ≈ 6 px，
        // 已经逼近 0.25 格的接受门槛，边缘上随时会错认一格）。认出一批角点之后立刻用它们重拟——
        // 几百个铺满全图的点比四个码中心强得多。迭代两轮即收敛
        double dOffX = 0.0, dOffY = 0.0;
        // 20261107 ZJH T2 严格档：码坐标口径是几何判出来的板（格距 ≠ 1，AlignSim 那一类）。吸附只看位置，L 形角（板外沿、码块边中点：三白一黑）
        // 与码里落到格点附近的模块角点（码中心、码块边上那几个格点）也会被收进来，它们的像素位置是偏的（L 形角偏半个像素量级，模块角点偏到 0.2 格），
        // 进了重拟连映射一起带歪——AlignSim 合成图实测不核验时角点最大偏 17 px、标定重投影 2–3 px。所以每轮重拟前：每个格点只留离预测位置最近的候选，
        // 再核验这个格点是不是真鞍点（格坐标 ±0.3 格处四个象限对角同色、相邻异色），码中心那个格点直接不要（被码块盖住，不可能有棋盘格角点）。
        // 格距 1 mm 的现场真板判不出口径，照旧不核验（原有实测用例的点数含这些点；真板也该核验，记为相邻问题）
        const bool bStrict = out.bCodeUnitsJudged;   // 20261107 ZJH 开不开严格档
        HImage hoGray;                               // 20261107 ZJH 严格档取样用的单通道图
        Hlong nImgW = 0, nImgH = 0;                  // 20261107 ZJH 图幅
        QSet<qint64> setCodeCell;                    // 20261107 ZJH 码中心落在的格点（每轮按偏置重算）
        double dStrictBlockPx = 0.0;                 // 20261107 ZJH 码块排除半径（px，1.6 格：码块里的模块角点离码中心不到 √2 格）
        if (bStrict) {
            hoGray = (hoImage.CountChannels()[0].L() > 1) ? hoImage.AccessChannel(1) : hoImage;   // 20261107 ZJH 多通道取第一通道
            hoGray.GetImageSize(&nImgW, &nImgH);
            std::vector<double> vecS(vecCodeSide.cbegin(), vecCodeSide.cend());   // 20261107 ZJH 符号边长
            std::nth_element(vecS.begin(), vecS.begin() + static_cast<std::ptrdiff_t>(vecS.size() / 2), vecS.end());
            dStrictBlockPx = 1.6 * vecS[vecS.size() / 2] / kSymbolCells;          // 20261107 ZJH 中位符号边长折成格再乘 1.6
        }
        // 20261107 ZJH 一个格点是不是真鞍点：四个象限（左上、右上、左下、右下）取样，对角同色、相邻异色且有对比；取样出图的核验不了，不收——
        // 强畸变大板实测：贴图边那一圈外推出来的格点（板外留白的外角）取样出图、按「算是」收进来就是一个板外的身份（κ −3500 合成图实测 (−1,−1)）
        auto fnSaddleCells = [&](const QVector<qint64>& vecKey, const QVector<QPair<int, int>>& vecCell) {
            QVector<bool> vecOk(vecKey.size(), true);   // 20261107 ZJH 交回值（缺省算是）
            HTuple htSr, htSc;                          // 20261107 ZJH 取样点
            QVector<int> vecWhich;                      // 20261107 ZJH 取样点属于第几个格点（四个一组）
            static const double s_arrQ[4][2] = {{-0.3, -0.3}, {0.3, -0.3}, {-0.3, 0.3}, {0.3, 0.3}};   // 20261107 ZJH 四个象限
            for (int k = 0; k < vecKey.size(); ++k) {   // 20261107 ZJH 逐个格点
                if (setCodeCell.contains(vecKey[k])) { vecOk[k] = false; continue; }   // 20261107 ZJH 码中心：不要
                double arrR[4], arrC[4];   // 20261107 ZJH 四个取样像素
                bool bIn = true;           // 20261107 ZJH 都在图内
                for (int q = 0; q < 4 && bIn; ++q) {
                    if (!mapFwd.toPixel(vecCell[k].first + s_arrQ[q][0], vecCell[k].second + s_arrQ[q][1], &arrR[q], &arrC[q])) bIn = false;
                    else if (arrR[q] < 0.0 || arrC[q] < 0.0 || arrR[q] > nImgH - 1.0 || arrC[q] > nImgW - 1.0) bIn = false;
                }
                if (!bIn) { vecOk[k] = false; continue; }   // 20261107 ZJH 核验不了：不收
                for (int q = 0; q < 4; ++q) { htSr.Append(HTuple(arrR[q])); htSc.Append(HTuple(arrC[q])); }
                vecWhich.push_back(k);
            }
            if (vecWhich.isEmpty()) return vecOk;   // 20261107 ZJH 没有要取样的
            const HTuple htG = hoGray.GetGrayvalInterpolated(htSr, htSc, HString("bilinear")).TupleReal();   // 20261107 ZJH 一次取完
            for (int w = 0; w < vecWhich.size(); ++w) {   // 20261107 ZJH 逐个核验
                const double g0 = htG[4 * w].D(), g1 = htG[4 * w + 1].D(), g2 = htG[4 * w + 2].D(), g3 = htG[4 * w + 3].D();   // 20261107 ZJH 左上、右上、左下、右下
                const double dLo = std::min({g0, g1, g2, g3}), dHi = std::max({g0, g1, g2, g3});   // 20261107 ZJH 最暗、最亮
                const double dMargin = 0.25 * (dHi - dLo);                                         // 20261107 ZJH 对角之间至少拉开这么多
                const bool bA = std::min(g0, g3) - std::max(g1, g2) > dMargin;   // 20261107 ZJH 左上右下亮、右上左下暗
                const bool bB = std::min(g1, g2) - std::max(g0, g3) > dMargin;   // 20261107 ZJH 反过来
                vecOk[vecWhich[w]] = (bA || bB) && dHi - dLo >= kSaddleMinContrast;   // 20261107 ZJH 真鞍点
            }
            return vecOk;   // 20261107 ZJH 交回
        };
        constexpr int nIterMax = 3;                // 20261107 ZJH 轮数（原写死 3；T2 严格档的多项式重拟也是 3 轮够：κ −6000 的大板实测照样铺满）
        for (int nIter = 0; nIter < nIterMax; ++nIter) {  // 20261031 ZJH 最多三轮：吸附、重拟、再吸附
            QVector<Vec2> vecBoard;                // 20261031 ZJH 角点映回的板格坐标
            vecBoard.reserve(out.nRawCorners);     // 20261031 ZJH 按上限预留容量，免得边收边扩容
            QVector<int> vecSrc;                   // 20261031 ZJH 对应的原始角点下标
            vecSrc.reserve(out.nRawCorners);       // 20261031 ZJH 按上限预留容量，免得边收边扩容
            for (Hlong i = 0; i < htRow.Length(); ++i) {  // 20261031 ZJH 逐个原始角点映回板坐标
                double dBx = 0.0, dBy = 0.0;              // 20261031 ZJH 映回的板格坐标
                if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;  // 20261031 ZJH 映射失败：跳过
                vecBoard.push_back(Vec2{dBx, dBy});       // 20261031 ZJH 记下板格坐标
                vecSrc.push_back(static_cast<int>(i));    // 20261031 ZJH 记下原始下标
            }
            if (vecBoard.isEmpty()) break;                // 20261031 ZJH 一个都映不回：不再迭代

            // 20260913 ZJH 棋盘格角点在板坐标里落在整格点上，但**整不整**取决于码内容标的是
            // 格心还是格角——这一点不猜，从数据里量：看小数部分的**圆均值**聚在 0 还是 0.5。
            // 用圆均值而不是算术平均：后者会被 0 与 1 附近的点撕成 0.5
            // 20261107 ZJH T2 严格档：圆均值只用码块外的点——码里成百个模块角点落在 0.1 格的模块格上，会把相位拉偏（AlignSim 合成图实测偏 0.18 格，
            // 离 0.25 格的吸附门槛只差一点，再偏就收不进真角点）
            std::vector<char> vecUse(static_cast<size_t>(vecBoard.size()), 1);   // 20261107 ZJH 参不参与圆均值
            if (bStrict) {
                for (int k = 0; k < vecBoard.size(); ++k) {   // 20261107 ZJH 逐个映回的角点
                    const double r = htRow[vecSrc[k]].D(), c = htCol[vecSrc[k]].D();   // 20261107 ZJH 它的像素
                    for (const Vec2& p : vecCodePx) if (std::hypot(p.x - r, p.y - c) < dStrictBlockPx) { vecUse[static_cast<size_t>(k)] = 0; break; }   // 20261107 ZJH 在码块里：不用
                }
            }
            auto fracOffset = [&vecBoard, &vecUse](bool bUseX) {
                double dSumSin = 0.0, dSumCos = 0.0;  // 20261031 ZJH 小数部分换成角度后的正弦、余弦累加
                for (int k = 0; k < vecBoard.size(); ++k) {   // 20261031 ZJH 逐个映回的角点
                    if (!vecUse[static_cast<size_t>(k)]) continue;   // 20261107 ZJH T2：码块里的不参与
                    const Vec2& b = vecBoard[k];      // 20261107 ZJH 这个角点
                    const double v = (bUseX ? b.x : b.y) / kGridPeriodCell;  // 20261031 ZJH 取 X 或 Y 的格坐标
                    const double a = 2.0 * kPi * (v - std::floor(v));        // 20261031 ZJH 小数部分换成 0 到 2π 的角度
                    dSumSin += std::sin(a);           // 20261031 ZJH 累加正弦
                    dSumCos += std::cos(a);           // 20261031 ZJH 累加余弦
                }
                double dA = std::atan2(dSumSin, dSumCos) / (2.0 * kPi);  // 20261031 ZJH 平均角度换回小数，落在 -0.5 到 0.5
                if (dA < 0.0) dA += 1.0;              // 20261031 ZJH 换到 0 到 1
                return dA * kGridPeriodCell;          // 20261031 ZJH 返回偏置（格）
            };
            dOffX = fracOffset(true);                 // 20261031 ZJH X 向偏置
            dOffY = fracOffset(false);                // 20261031 ZJH Y 向偏置

            QVector<CalibBoardCorner> vecAccept;      // 20261031 ZJH 本轮接受的角点
            QVector<Vec2> vecFitCell, vecFitPx;       // 20261031 ZJH 本轮用于重拟映射的点对
            double dSumSq = 0.0;                      // 20261031 ZJH 吸附残差平方和
            QVector<double> vecErr;                   // 20261107 ZJH T2：每个候选离整格点多远（严格档按它挑最近的）
            for (int k = 0; k < vecBoard.size(); ++k) {  // 20261031 ZJH 逐个映回的角点
                const double dGx = (vecBoard[k].x - dOffX) / kGridPeriodCell;  // 20261031 ZJH 去掉偏置后的格坐标 X
                const double dGy = (vecBoard[k].y - dOffY) / kGridPeriodCell;  // 20261031 ZJH 去掉偏置后的格坐标 Y
                const double dNx = std::round(dGx), dNy = std::round(dGy);     // 20261031 ZJH 最近的整格点
                const double dErr = std::hypot(dGx - dNx, dGy - dNy) * kGridPeriodCell;  // 20261031 ZJH 离整格点的距离（格）
                if (dErr > spec.dSnapToleranceCell) continue;   // 码内部的、噪声的、板外的角点在这里被滤掉
                CalibBoardCorner c;  // 20261031 ZJH 一个被接受的角点
                c.dRow = htRow[vecSrc[k]].D();                  // 20261031 ZJH 原始亚像素行坐标
                c.dCol = htCol[vecSrc[k]].D();                  // 20261031 ZJH 原始亚像素列坐标
                c.nCellX = static_cast<int>(std::lround(dNx * kGridPeriodCell + dOffX));  // 20261031 ZJH 板格坐标 X（含偏置后取整）
                c.nCellY = static_cast<int>(std::lround(dNy * kGridPeriodCell + dOffY));  // 20261031 ZJH 板格坐标 Y
                c.dXMm = c.nCellX * spec.dCellPitchMm;          // 20261031 ZJH 物理坐标 X：格坐标乘格距
                c.dYMm = c.nCellY * spec.dCellPitchMm;          // 20261031 ZJH 物理坐标 Y
                vecAccept.push_back(c);  // 20261031 ZJH 收进本轮结果
                vecFitCell.push_back(Vec2{static_cast<double>(c.nCellX), static_cast<double>(c.nCellY)});  // 20261031 ZJH 重拟用的板格坐标
                vecFitPx.push_back(Vec2{c.dRow, c.dCol});       // 20261031 ZJH 重拟用的像素坐标
                dSumSq += dErr * dErr;   // 20261031 ZJH 累加残差平方
                vecErr.push_back(dErr);  // 20261107 ZJH T2：记下吸附误差
            }
            if (bStrict && !vecAccept.isEmpty()) {   // 20261107 ZJH T2 严格档：每个格点留最近的候选，再核验鞍点（见 bStrict 的注释）
                setCodeCell.clear();                 // 20261107 ZJH 码中心格点按本轮偏置重算
                for (const Vec2& v : vecCodeCell) {  // 20261107 ZJH 码格坐标（与角点同一套：判过口径、折过格距）
                    const double dX = v.x - dOffX, dY = v.y - dOffY;   // 20261107 ZJH 去掉格点偏置
                    if (std::hypot(dX - std::round(dX), dY - std::round(dY)) > 0.3) continue;   // 20261107 ZJH 码中心不在格点上（码标在格心）：没有要剔的
                    // 20261107 ZJH 码块 2×2 格以码中心为中心：中心与四个边中点不是鞍点（被码块盖住 / 三黑一白），四个块角虽是鞍点，
                    // 但一个象限就是码块、细化窗口里全是模块边——象限取样落在随机模块上会让 L 形角蒙混过关、细化也会被模块边带偏。周围 3×3 一律不要
                    const qint64 nX0 = std::llround(std::round(dX) + dOffX), nY0 = std::llround(std::round(dY) + dOffY);   // 20261107 ZJH 码中心那个格点
                    for (qint64 dy = -1; dy <= 1; ++dy) for (qint64 dx = -1; dx <= 1; ++dx) {
                        setCodeCell.insert(((nX0 + dx) << 32) ^ static_cast<quint32>(static_cast<qint32>(nY0 + dy)));   // 20261107 ZJH 码块里外这 9 个格点
                    }
                }
                QHash<qint64, int> mapBest;          // 20261107 ZJH 格点 → 离它最近的候选
                QVector<qint64> vecKey;              // 20261107 ZJH 出现过的格点（保持先后）
                QVector<QPair<int, int>> vecCell;    // 20261107 ZJH 对应的格坐标
                for (int k = 0; k < vecAccept.size(); ++k) {   // 20261107 ZJH 逐个候选
                    const qint64 nKey = (static_cast<qint64>(vecAccept[k].nCellX) << 32) ^ static_cast<quint32>(static_cast<qint32>(vecAccept[k].nCellY));
                    const auto it = mapBest.find(nKey);
                    if (it == mapBest.end()) { mapBest.insert(nKey, k); vecKey.push_back(nKey); vecCell.push_back(qMakePair(vecAccept[k].nCellX, vecAccept[k].nCellY)); }
                    else if (vecErr[k] < vecErr[*it]) *it = k;   // 20261107 ZJH 更近：换它
                }
                const QVector<bool> vecOk = fnSaddleCells(vecKey, vecCell);   // 20261107 ZJH 逐格点核验
                QVector<CalibBoardCorner> vecKeep;   // 20261107 ZJH 留下的
                vecFitCell.clear(); vecFitPx.clear(); dSumSq = 0.0;   // 20261107 ZJH 重拟点对与残差按留下的重算
                for (int k = 0; k < vecKey.size(); ++k) {
                    if (!vecOk[k]) continue;                           // 20261107 ZJH 不是鞍点 / 码中心：不要
                    const int nIdx = mapBest.value(vecKey[k]);         // 20261107 ZJH 这个格点最近的候选
                    vecKeep.push_back(vecAccept[nIdx]);
                    vecFitCell.push_back(Vec2{static_cast<double>(vecAccept[nIdx].nCellX), static_cast<double>(vecAccept[nIdx].nCellY)});
                    vecFitPx.push_back(Vec2{vecAccept[nIdx].dRow, vecAccept[nIdx].dCol});
                    dSumSq += vecErr[nIdx] * vecErr[nIdx];
                }
                vecAccept = vecKeep;                 // 20261107 ZJH 换成核验后的
            }
            if (vecAccept.isEmpty()) break;                     // 20261031 ZJH 一个都没接受：不再迭代
            out.vecCorners = vecAccept;  // 20261031 ZJH 本轮结果覆盖上一轮
            out.dSnapRmsCell = std::sqrt(dSumSq / vecAccept.size());  // 20261031 ZJH 吸附残差均方根（格）
            // 最后一轮不必再重拟（重拟出来也没人用了）
            if (nIter + 1 < nIterMax && vecFitCell.size() >= 4) {
                BoardMap f2, i2;  // 20261031 ZJH 重拟出的正反映射
                // 20261107 ZJH T2：严格档点够（≥ 30）时拟三次多项式扛畸变，不够或拟不成退回投影
                if (bStrict && fitBoardPoly(vecFitCell, vecFitPx, &f2, &i2)) { mapFwd = f2; mapInv = i2; }
                else if (fitBoardMap(vecFitCell, vecFitPx, &f2, &i2)) { mapFwd = f2; mapInv = i2; }  // 20261031 ZJH 重拟成功才替换原映射
            }
        }
        // 20261107 ZJH T2 严格档：吸附残差太大 = 映射没拟准，有角点认错格的风险——不交半套结果，说清
        if (bStrict && !out.vecCorners.isEmpty() && out.dSnapRmsCell > kStrictMaxSnapRms) {
            out.strError = QCoreApplication::translate("CalibCodedBoard", "角点与码定出的格对不齐（吸附残差 %1 格，正常在 0.02 格以内）：码太密或畸变太大，"
                                                       "码块外剩下的角点不够定格——AlignSim 生成板时把码间距放大到 6 以上再拍")
                               .arg(out.dSnapRmsCell, 0, 'f', 3);
            out.vecCorners.clear();   // 20261107 ZJH 不留半套结果
            return out;               // 20261107 ZJH 返回失败结果
        }
        // 20261107 ZJH T2 严格档：认下的角点做亚像素细化（梯度正交法，同棋盘格板）——points_sojka 在合成图上实测中位偏 0.7 px、p90 1 px，
        // 喂给标定重投影就是像素级；细化后与棋盘格板同一量级。码周围 3×3 格点已剔，细化窗口（0.4 格）碰不到码块
        if (bStrict && out.vecCorners.size() >= 2) {
            QVector<QPointF> vecPts;   // 20261107 ZJH 角点（x = 列、y = 行）
            for (const CalibBoardCorner& c : out.vecCorners) vecPts.push_back(QPointF(c.dCol, c.dRow));
            calibRefineChessCorners(hoImage, &vecPts);   // 20261107 ZJH 细化
            for (int k = 0; k < vecPts.size(); ++k) { out.vecCorners[k].dCol = vecPts[k].x(); out.vecCorners[k].dRow = vecPts[k].y(); }   // 20261107 ZJH 写回
        }
        if (out.vecCorners.isEmpty()) {  // 20261031 ZJH 迭代完一个角点都没认出
            // 20261031 ZJH 报出原始角点数与填写的格距，提示多半是格距填错
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个角点没有一个落在格点上：码与棋盘格对不上，"
                                          "多半是格距填错了（现填 %2 mm）")
                               .arg(out.nRawCorners).arg(spec.dCellPitchMm);
            return out;  // 20261031 ZJH 返回失败结果
        }

        // 实测格距：单位格向量在像素里的长度。
        // **必须在角点的质心处量，不能在板原点 (0,0) 处量**——映射是投影的，局部尺度随位置变，
        // 而板原点通常远在画面之外（这张图的原点在 (0,0) 格，实际拍到的是 80–90 格那一片），
        // 在那里取到的是一个没有意义的外插值。第一版就是这么写的，量出来 49.77 px 而实际是 52.49
        {
            double dSumX = 0.0, dSumY = 0.0;  // 20261031 ZJH 认出的角点的格坐标累加和
            for (const CalibBoardCorner& c : out.vecCorners) { dSumX += c.nCellX; dSumY += c.nCellY; }  // 20261031 ZJH 累加格坐标
            const double dCx = dSumX / out.vecCorners.size(), dCy = dSumY / out.vecCorners.size();      // 20261031 ZJH 角点格坐标的质心
            double dR0 = 0.0, dC0 = 0.0, dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;                    // 20261031 ZJH 质心及其横向、纵向各挪一格处的像素坐标
            if (mapFwd.toPixel(dCx, dCy, &dR0, &dC0) && mapFwd.toPixel(dCx + 1.0, dCy, &dR1, &dC1)      // 20261031 ZJH 三点都映射成功才量
                && mapFwd.toPixel(dCx, dCy + 1.0, &dR2, &dC2)) {
                // 两个方向各量一次取平均：板有透视时横竖两向的像素格距本来就不等
                out.dCellPitchPx = 0.5 * (std::hypot(dR1 - dR0, dC1 - dC0) + std::hypot(dR2 - dR0, dC2 - dC0));
            }
        }

        // --------------------------------------------------------------
        // 20260913 ZJH 格距填错的自检：**半格网格是不是能多收一大批点**
        // --------------------------------------------------------------
        // 码内容自带单位（如 MM）时，码给的是板上的毫米，于是「一格几毫米」在图里是有答案的，
        // 那就必须查。不查会怎样——实测过，不是「少收几个点」而已：拿这块 1 mm 的板填 2 mm，
        // 吸附网格变成 2 mm 一格，真实格点有一半落在半格上；相位由圆均值定、落到哪边是随机的，
        // 于是 81 mm 处的角点被判成 82 mm，**读数差整整 1 mm，而检测「成功」、点数看着也合理**。
        // 这是现场最查不出的一类错。
        //
        // 怎么查：把网格加密一倍再吸一次。正方点阵加密一倍，格点数变 4 倍，多出来的 3/4
        // 若被真角点填满，说明原来那个周期漏掉了一多半真格点 —— 也就是格距填大了。
        // 若只是噪声，收成涨不上去。**用这个办法而不是去量最近邻间距**：量过，不行——
        // points_sojka 在强对比处成簇出点，773 个原始角点里一多半挤在几个像素内，
        // 最近邻中位数量出来是 0.0222 格（3.7 px），量到的是簇内间距不是格距。
        //
        // 反过来，简式内容（`"80,10"`）没有单位字段，数字本身就是格，
        // 「一格几毫米」在图里**根本没有答案**——那是板的制造参数，查不了。
        // 这不是偷懒，是信息量的边界；用例 ④ 钉的就是那一档的行为
        // 20261107 ZJH T2：口径是几何判出来的板不跑——码值差 / 格数的比值已经直接量过尺度（这个自检是它的粗版，只认 2 倍 / 0.5 倍）；
        // 而 AlignSim 那类码块 2×2 格的板码一密（最小码间距 4），码里的模块角点会落满半格格点，自检误报「大了一倍」（实测 38 → 80）
        if (!out.vecCodes.isEmpty() && out.vecCodes.first().bUnitFromCode && !out.bCodeUnitsJudged) {
            // 20261107 ZJH 码里 P2 正好等于填的格距时，格距自检拦下的也可能是 AlignSim 的 2 mm 板：拦的话补一句
            const QString strP2 = judge.bAmbiguousP2
                                      ? QCoreApplication::translate("CalibCodedBoard", "（码里 P2 也可能是 AlignSim 口径的「格距 2 mm」——那种板与 1 mm 的真板在图上分不出；"
                                                                    "若手上是 AlignSim 生成的 2 mm 板，换一个格距重新生成）")
                                      : QString();
            const int nAtFull   = snapCount(mapInv, htRow, htCol, kGridPeriodCell, spec.dSnapToleranceCell);  // 20261031 ZJH 按填写格距吸到的格点数
            const int nAtHalf   = snapCount(mapInv, htRow, htCol, 0.5 * kGridPeriodCell,                      // 20261031 ZJH 网格加密一倍吸到的格点数
                                            0.5 * spec.dSnapToleranceCell);
            const int nAtDouble = snapCount(mapInv, htRow, htCol, 2.0 * kGridPeriodCell,                      // 20261031 ZJH 网格放粗一倍吸到的格点数
                                            2.0 * spec.dSnapToleranceCell);
            out.nSnapAtFullPeriod   = nAtFull;  // 20261031 ZJH 三个对照数存进结果，排障时看得到判据
            out.nSnapAtHalfPeriod   = nAtHalf;  // 20261031 ZJH 半格对照数
            out.nSnapAtDoublePeriod = nAtDouble;  // 20261031 ZJH 双格对照数
            if (nAtFull > 0 && nAtHalf >= kHalfPeriodGain * nAtFull) {  // 20261031 ZJH 加密后多收一大批：格距填大了
                // 填大了：真格点有一多半落在半格上，读数会整体偏半格
                out.dMeasuredPitchMm = 0.5 * spec.dCellPitchMm;
                // 20261031 ZJH 报出多收的数量与该改成的格距
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格加密一倍能多收出 %1 个格点（%2 → %3）："
                                              "说明填写的格距 %4 mm 比真实格距至少大了一倍。"
                                              "码内容里带了单位，这个错会让每个读数都偏半格而毫无提示——"
                                              "把格距改成 %5 mm 再试")
                                   .arg(nAtHalf - nAtFull).arg(nAtFull).arg(nAtHalf)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3)
                               + strP2;   // 20261107 ZJH T2：P2 两义时补一句
                out.vecCorners.clear();   // 不留半套结果：这些角点的物理坐标是错的
                return out;               // 20261031 ZJH 返回失败结果
            }
            if (nAtFull > 0 && nAtDouble >= kDoublePeriodKeep * nAtFull) {  // 20261031 ZJH 放粗后仍收得多：格距填小了
                // 填小了：网格比真格点密，多出来的格位会被噪声与码内部的点填上。
                // 这一档读数本身不错（实测同一个角点在 1 mm 与 0.5 mm 下都读 81.000 mm），
                // 但**会往标定里塞进一批凭空捏造的观测**（实测 133 个点里有 34 个是这么来的），
                // 而标定看不出哪些是捏的。所以同样要拦
                out.dMeasuredPitchMm = 2.0 * spec.dCellPitchMm;
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格放粗一倍仍能收到 %1 个格点（整格 %2 个）："  // 20261031 ZJH 报出放粗后的收成与该改成的格距
                                              "说明填写的格距 %3 mm 比真实格距至少小了一倍。"
                                              "这个错不会让读数偏，但会把噪声当成格点收进来——"
                                              "把格距改成 %4 mm 再试")
                                   .arg(nAtDouble).arg(nAtFull)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3)
                               + strP2;   // 20261107 ZJH T2：P2 两义时补一句
                out.vecCorners.clear();  // 20261031 ZJH 不留半套结果
                return out;              // 20261031 ZJH 返回失败结果
            }
        }

        // 20260913 ZJH 同一个格点被两个角点抢到时只留一个：points_sojka 在强对比处偶尔出双点，
        // 留两个会让同一个板坐标对应两个像素坐标，标定那边看到的是自相矛盾的观测
        QHash<qint64, int> mapSeen;
        QVector<CalibBoardCorner> vecUnique;  // 20261031 ZJH 去重后的角点
        vecUnique.reserve(out.vecCorners.size());  // 20261031 ZJH 按上限预留容量，免得边收边扩容
        for (const CalibBoardCorner& c : out.vecCorners) {  // 20261031 ZJH 逐个角点按格坐标去重
            const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);  // 20261031 ZJH 格坐标拼成键
            if (mapSeen.contains(nKey)) continue;           // 20261031 ZJH 这个格点已有角点：丢掉后来的
            mapSeen.insert(nKey, 1);                        // 20261031 ZJH 记下这个格点
            vecUnique.push_back(c);  // 20261031 ZJH 收进去重结果
        }
        out.vecCorners = vecUnique;  // 20261031 ZJH 换成去重后的角点

        out.bOk = true;              // 20261031 ZJH 检测成功
        // 20260913 ZJH 吸附残差折成微米再报——现场看 µm 才有感觉，而这个数正是
        // 「投影模型装不下的那一份」，也就是非线性标定要消掉的量
        out.strHint = QCoreApplication::translate("CalibCodedBoard", "解出 %1 个码、%2 个角点（原始 %3 个），实测格距 %4 px，"
                                     "模块窗口第 %5 档，吸附残差 RMS %6 µm")
                          .arg(out.vecCodes.size()).arg(out.vecCorners.size()).arg(out.nRawCorners)
                          .arg(out.dCellPitchPx, 0, 'f', 2).arg(out.nModuleWindowUsed)
                          .arg(out.dSnapRmsCell * spec.dCellPitchMm * 1000.0, 0, 'f', 1);
        if (out.nSnapAtFullPeriod > 0) {  // 20261031 ZJH 做过格距自检才把三个对照数补进提示
            out.strHint += QCoreApplication::translate("CalibCodedBoard", "；格距自检 整格 %1 / 半格 %2 / 双格 %3")  // 20261031 ZJH 补上整格、半格、双格的收成
                               .arg(out.nSnapAtFullPeriod).arg(out.nSnapAtHalfPeriod)
                               .arg(out.nSnapAtDoublePeriod);
        }
        if (!out.strNote.isEmpty()) out.strHint += QCoreApplication::translate("CalibCodedBoard", "；") + out.strNote;   // 20261107 ZJH T2：码坐标口径的那一句也进诊断
        return out;  // 20261031 ZJH 返回成功结果
    } catch (HException& e) {  // 20261031 ZJH HALCON 运算抛了异常
        out.strError = QCoreApplication::translate("CalibCodedBoard", "编码板检测失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 报出 HALCON 原文
        return out;  // 20261031 ZJH 返回失败结果
    }
}

}   // namespace quartz::vision
