#include "CalibCodedBoard.h"
#include "CalibTable.h"
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;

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
constexpr double kDoublePeriodKeep = 0.5;
constexpr double kPi = 3.14159265358979323846;

struct Vec2 { double x = 0.0, y = 0.0; };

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
    const QStringList lstComma = strText.trimmed().split(strSep);
    if (lstComma.size() != 2) return false;
    bool bOkX = false;
    const double dX = lstComma[0].trimmed().toDouble(&bOkX);
    if (!bOkX) return false;
    // 逗号之后可能还跟着 " V1 P2 MM"，按空白切开，第一段是 Y，其余是附加字段
    const QStringList lstTail = lstComma[1].trimmed().split(QRegularExpression(QStringLiteral(R"re(\s+)re")),
                                                            Qt::SkipEmptyParts);
    if (lstTail.isEmpty()) return false;
    bool bOkY = false;
    const double dY = lstTail[0].toDouble(&bOkY);
    if (!bOkY) return false;
    pOut->nCellX = static_cast<int>(std::lround(dX));
    pOut->nCellY = static_cast<int>(std::lround(dY));
    pOut->dCodeX = dX;   // 20261029 ZJH 全仓审核 A2-17：原值留着（带单位时先除格距再用，不先按整毫米取整）
    pOut->dCodeY = dY;   // 20261029 ZJH 同上
    // 附加字段里找单位：不是 V…/P… 开头、且不是纯数字的那一段就是单位（实测是 "MM"）
    for (int i = 1; i < lstTail.size(); ++i) {
        const QString t = lstTail[i];
        if (t.startsWith(QLatin1Char('V'), Qt::CaseInsensitive)
            || t.startsWith(QLatin1Char('P'), Qt::CaseInsensitive)) continue;
        bool bNum = false;
        t.toDouble(&bNum);
        if (bNum) continue;
        pOut->strUnit = t.toUpper();
        pOut->bUnitFromCode = true;
        break;
    }
    return true;
}

// 20260913 ZJH 板→像素的近似映射。**必须支持投影而不能只做仿射**：板是斜着拍的，
// 相机对一个倾斜平面成的像带透视，仿射装不下那一项。实测只用仿射时吸附残差 0.119 格（约 6 px），
// 换成投影 + 用已认的角点迭代重拟之后降到百分之几格
struct BoardMap {
    HHomMat2D hoMat;
    bool      bProjective = false;

    bool toPixel(double dBx, double dBy, double* pRow, double* pCol) const {
        try {
            if (!bProjective) { *pRow = hoMat.AffineTransPoint2d(dBx, dBy, pCol); return true; }
            double dQy = 0.0, dQw = 0.0;
            const double dQx = hoMat.ProjectiveTransPoint2d(dBx, dBy, 1.0, &dQy, &dQw);
            if (!(std::fabs(dQw) > 1e-12)) return false;
            *pRow = dQx / dQw; *pCol = dQy / dQw;
            return true;
        } catch (HException&) { return false; }
    }
};

// 20260913 ZJH 拟映射。点够多就走投影（4 点起），否则退回仿射（3 点起）。
// 同时把反向映射也拟出来——投影矩阵没法用 hom_mat2d_invert（那个只认 6 元仿射），
// 把点对反过来再拟一次是既正确又最省事的办法（与 CalibTable 里同一条做法）
bool fitBoardMap(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx,
                 BoardMap* pFwd, BoardMap* pInv) {
    const qsizetype n = vecCell.size();   // 20260929 ZJH 点对个数；与容器的 size() 同型，不做收窄
    if (n < 3 || n != vecPx.size()) return false;
    try {
        HTuple htCx, htCy, htPr, htPc, htOne;
        for (int i = 0; i < n; ++i) {
            htCx.Append(HTuple(vecCell[i].x));
            htCy.Append(HTuple(vecCell[i].y));
            htPr.Append(HTuple(vecPx[i].x));      // 像素 row 放第一槽（与仓库其余部分同口径）
            htPc.Append(HTuple(vecPx[i].y));
            htOne.Append(HTuple(1.0));
        }
        const bool bProj = (n >= 4);
        pFwd->bProjective = bProj;
        pInv->bProjective = bProj;
        if (bProj) {
            pFwd->hoMat.HomVectorToProjHomMat2d(htCx, htCy, htOne, htPr, htPc, htOne, "normalized_dlt");
            pInv->hoMat.HomVectorToProjHomMat2d(htPr, htPc, htOne, htCx, htCy, htOne, "normalized_dlt");
        } else {
            pFwd->hoMat.VectorToHomMat2d(htCx, htCy, htPr, htPc);
            pInv->hoMat.VectorToHomMat2d(htPr, htPc, htCx, htCy);
        }
        return true;
    } catch (HException&) {
        return false;
    }
}

// 20260913 ZJH 两个码就能定姿态（相似变换：平移+旋转+尺度），够用来起步。
// 三个以上走仿射，能一并吃掉板的轻微透视
bool fitFromTwoCodes(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx, BoardMap* pOut) {
    if (vecCell.size() < 2) return false;
    const double dDCellX = vecCell[1].x - vecCell[0].x, dDCellY = vecCell[1].y - vecCell[0].y;
    const double dDPxR = vecPx[1].x - vecPx[0].x, dDPxC = vecPx[1].y - vecPx[0].y;
    const double dCellLen = std::hypot(dDCellX, dDCellY);
    if (!(dCellLen > 1e-9)) return false;
    const double dScale = std::hypot(dDPxR, dDPxC) / dCellLen;
    const double dAng = std::atan2(dDPxR, dDPxC) - std::atan2(dDCellY, dDCellX);
    const double c = std::cos(dAng) * dScale, s = std::sin(dAng) * dScale;
    // 板 (x, y) → 像素 (row, col)：row = s·x + c·y + tr，col = c·x − s·y + tc
    const double dTr = vecPx[0].x - (s * vecCell[0].x + c * vecCell[0].y);
    const double dTc = vecPx[0].y - (c * vecCell[0].x - s * vecCell[0].y);
    const double arr[6] = {s, c, dTr, c, -s, dTc};
    try {
        pOut->hoMat = HHomMat2D(HTuple(arr, 6));
        pOut->bProjective = false;
        return true;
    } catch (HException&) {
        return false;
    }
}

// 20260913 ZJH 按给定周期把原始角点吸到格点上，返回**去重后**的格点数。
// 只做计数，不产出角点——它是给「格距填错自检」用的对照量：同一批原始角点，
// 网格加密一倍之后能多站住多少个格点。去重是必须的，points_sojka 成簇出点，
// 不去重的话一个格点会被记好几次，两个周期下的数就没法比
int snapCount(const BoardMap& mapInv, const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol,
              double dPeriod, double dTolerance) {
    QSet<qint64> setCell;
    for (Hlong i = 0; i < htRow.Length(); ++i) {
        double dBx = 0.0, dBy = 0.0;
        if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;
        const double dGx = dBx / dPeriod, dGy = dBy / dPeriod;
        const double dNx = std::round(dGx), dNy = std::round(dGy);
        if (std::hypot(dGx - dNx, dGy - dNy) * dPeriod > dTolerance) continue;
        // 格点编号做键。加密一倍时编号也翻倍，两套编号互不冲突，正是想要的
        const qint64 nKey = (static_cast<qint64>(std::llround(dNx)) << 32)
                            ^ static_cast<quint32>(static_cast<qint32>(std::llround(dNy)));
        setCell.insert(nKey);
    }
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报数；格子数受标定板行列数所限（百级），显式转换不会越界
    return static_cast<int>(setCell.size());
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

CalibBoardDetection CalibCodedBoardDetector::detect(const HImage& hoImage, const CalibCodedBoardSpec& spec) {
    CalibBoardDetection out;
    if (!(spec.dCellPitchMm > 0.0)) {
        out.strError = QCoreApplication::translate("CalibCodedBoard", "格距必须是正数，收到 %1 mm").arg(spec.dCellPitchMm);
        return out;
    }

    try {
        // ---------------- ① 码 → 身份 ----------------
        // 20260913 ZJH 按模块尺寸窗口逐档试，解出 ≥2 个码就停。**不能开一个大范围**：
        // 实测 2–100 在 3648×5472 的真图上一个码都解不出（搜索空间炸了），15–60 立刻解出 13 个
        QVector<Vec2> vecCodeCell, vecCodePx;
        for (int nWin = 0; nWin < spec.vecModuleWindows.size(); ++nWin) {
            const QPair<int, int>& win = spec.vecModuleWindows[nWin];
            out.vecCodes.clear();
            vecCodeCell.clear();
            vecCodePx.clear();
            HDataCode2D hoModel;
            HTuple htCreateName, htCreateVal;
            htCreateName.Append(HTuple("default_parameters"));
            htCreateVal.Append(HTuple("maximum_recognition"));
            htCreateName.Append(HTuple("module_size_min"));
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.first)));
            htCreateName.Append(HTuple("module_size_max"));
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.second)));
            hoModel.CreateDataCode2dModel(HString("Data Matrix ECC 200"), htCreateName, htCreateVal);
            // 20260913 ZJH 见 kMaxCodes 的注释：不给这个参数只会回来一个码
            HTuple htFindName, htFindVal;
            htFindName.Append(HTuple("stop_after_result_num"));
            htFindVal.Append(HTuple(kMaxCodes));
            HTuple htHandles, htStrings;
            HXLDCont hoSymbols;
            try {
                hoSymbols = hoModel.FindDataCode2d(hoImage, htFindName, htFindVal, &htHandles, &htStrings);
            } catch (HException&) { continue; }
            for (Hlong i = 0; i < htStrings.Length(); ++i) {
                CalibBoardCode code;
                code.strText = QString::fromUtf8(htStrings[i].S().Text());
                if (!parseCodeText(code.strText, spec.strCodeSeparator, &code)) continue;
                HTuple htR, htC;
                hoSymbols.SelectObj(i + 1).GetContourXld(&htR, &htC);
                if (htR.Length() < 1) continue;
                double dR = 0.0, dC = 0.0;
                for (Hlong k = 0; k < htR.Length(); ++k) { dR += htR[k].D(); dC += htC[k].D(); }
                code.dRow = dR / htR.Length();
                code.dCol = dC / htR.Length();
                out.vecCodes.push_back(code);
                // 20260913 ZJH 码内容自带单位（如 MM）时那对数字是**毫米**，要先折成「格」才能与棋盘格对齐；
                // 简式内容本来就是格。折在这一处，下游的吸附、去重、实测格距、物理坐标就只认一个坐标系
                // 20261029 ZJH 全仓审核 A2-17：折算收进 calibBoardCodeCell（用例同一份）
                Vec2 cell;   // 20261029 ZJH 这个码的格坐标
                calibBoardCodeCell(code, spec.dCellPitchMm, &cell.x, &cell.y);   // 20261029 ZJH 码坐标 → 格坐标
                vecCodeCell.push_back(cell);   // 20261029 ZJH 收进拟映射用的点对
                vecCodePx.push_back(Vec2{code.dRow, code.dCol});
            }
            if (out.vecCodes.size() >= 2) { out.nModuleWindowUsed = nWin; break; }
        }
        if (out.vecCodes.size() < 2) {
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只解出 %1 个码（至少要 2 个才定得出板的姿态）："
                                          "检查码是否在视野内、是否过曝或离焦")
                               .arg(out.vecCodes.size());
            return out;
        }

        BoardMap mapFwd, mapInv;
        bool bFitted = false;
        if (out.vecCodes.size() >= 3) {
            bFitted = fitBoardMap(vecCodeCell, vecCodePx, &mapFwd, &mapInv);
        } else {
            // 20260913 ZJH 只有两个码时先用相似变换起步，反向由正向求逆（此时一定是仿射）
            bFitted = fitFromTwoCodes(vecCodeCell, vecCodePx, &mapFwd);
            if (bFitted) {
                try { mapInv.hoMat = mapFwd.hoMat.HomMat2dInvert(); mapInv.bProjective = false; }
                catch (HException&) { bFitted = false; }
            }
        }
        if (!bFitted) {
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个码拟不出板的姿态（多半是码全挤在一条线上）")
                               .arg(out.vecCodes.size());
            return out;
        }

        // ---------------- ② 鞍点 → 精度 ----------------
        HTuple htRow, htCol;
        // HALCON 偏差：SigmaW 只准落在 [2.0, 3.0]、SigmaD 只准落在 [0.6, 1.0]，
        // 越界报的是「控制参数 3 取值错误」这种看不出是哪一个的错。这里用文档缺省值组合，
        // 只把两个门槛开成参数（它们才是随现场成像变的）
        hoImage.PointsSojka(9, 2.5, 0.75, spec.dMinGrad, spec.dMinApparentness, 0.5,
                            HString("true"), &htRow, &htCol);
        out.nRawCorners = static_cast<int>(htRow.Length());
        if (out.nRawCorners < 4) {
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只找到 %1 个角点：图可能离焦、过曝，或者根本不是棋盘格")
                               .arg(out.nRawCorners);
            return out;
        }

        // ---------------- ③ 投回板坐标、吸附到整格，并**迭代重拟** ----------------
        // 20260913 ZJH 起步的映射只由几个码中心拟出来，跨过整幅图就不够准（实测残差 0.119 格 ≈ 6 px，
        // 已经逼近 0.25 格的接受门槛，边缘上随时会错认一格）。认出一批角点之后立刻用它们重拟——
        // 几百个铺满全图的点比四个码中心强得多。迭代两轮即收敛
        double dOffX = 0.0, dOffY = 0.0;
        for (int nIter = 0; nIter < 3; ++nIter) {
            QVector<Vec2> vecBoard;
            vecBoard.reserve(out.nRawCorners);
            QVector<int> vecSrc;
            vecSrc.reserve(out.nRawCorners);
            for (Hlong i = 0; i < htRow.Length(); ++i) {
                double dBx = 0.0, dBy = 0.0;
                if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;
                vecBoard.push_back(Vec2{dBx, dBy});
                vecSrc.push_back(static_cast<int>(i));
            }
            if (vecBoard.isEmpty()) break;

            // 20260913 ZJH 棋盘格角点在板坐标里落在整格点上，但**整不整**取决于码内容标的是
            // 格心还是格角——这一点不猜，从数据里量：看小数部分的**圆均值**聚在 0 还是 0.5。
            // 用圆均值而不是算术平均：后者会被 0 与 1 附近的点撕成 0.5
            auto fracOffset = [&vecBoard](bool bUseX) {
                double dSumSin = 0.0, dSumCos = 0.0;
                for (const Vec2& b : vecBoard) {
                    const double v = (bUseX ? b.x : b.y) / kGridPeriodCell;
                    const double a = 2.0 * kPi * (v - std::floor(v));
                    dSumSin += std::sin(a);
                    dSumCos += std::cos(a);
                }
                double dA = std::atan2(dSumSin, dSumCos) / (2.0 * kPi);
                if (dA < 0.0) dA += 1.0;
                return dA * kGridPeriodCell;
            };
            dOffX = fracOffset(true);
            dOffY = fracOffset(false);

            QVector<CalibBoardCorner> vecAccept;
            QVector<Vec2> vecFitCell, vecFitPx;
            double dSumSq = 0.0;
            for (int k = 0; k < vecBoard.size(); ++k) {
                const double dGx = (vecBoard[k].x - dOffX) / kGridPeriodCell;
                const double dGy = (vecBoard[k].y - dOffY) / kGridPeriodCell;
                const double dNx = std::round(dGx), dNy = std::round(dGy);
                const double dErr = std::hypot(dGx - dNx, dGy - dNy) * kGridPeriodCell;
                if (dErr > spec.dSnapToleranceCell) continue;   // 码内部的、噪声的、板外的角点在这里被滤掉
                CalibBoardCorner c;
                c.dRow = htRow[vecSrc[k]].D();
                c.dCol = htCol[vecSrc[k]].D();
                c.nCellX = static_cast<int>(std::lround(dNx * kGridPeriodCell + dOffX));
                c.nCellY = static_cast<int>(std::lround(dNy * kGridPeriodCell + dOffY));
                c.dXMm = c.nCellX * spec.dCellPitchMm;
                c.dYMm = c.nCellY * spec.dCellPitchMm;
                vecAccept.push_back(c);
                vecFitCell.push_back(Vec2{static_cast<double>(c.nCellX), static_cast<double>(c.nCellY)});
                vecFitPx.push_back(Vec2{c.dRow, c.dCol});
                dSumSq += dErr * dErr;
            }
            if (vecAccept.isEmpty()) break;
            out.vecCorners = vecAccept;
            out.dSnapRmsCell = std::sqrt(dSumSq / vecAccept.size());
            // 最后一轮不必再重拟（重拟出来也没人用了）
            if (nIter + 1 < 3 && vecFitCell.size() >= 4) {
                BoardMap f2, i2;
                if (fitBoardMap(vecFitCell, vecFitPx, &f2, &i2)) { mapFwd = f2; mapInv = i2; }
            }
        }
        if (out.vecCorners.isEmpty()) {
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个角点没有一个落在格点上：码与棋盘格对不上，"
                                          "多半是格距填错了（现填 %2 mm）")
                               .arg(out.nRawCorners).arg(spec.dCellPitchMm);
            return out;
        }

        // 实测格距：单位格向量在像素里的长度。
        // **必须在角点的质心处量，不能在板原点 (0,0) 处量**——映射是投影的，局部尺度随位置变，
        // 而板原点通常远在画面之外（这张图的原点在 (0,0) 格，实际拍到的是 80–90 格那一片），
        // 在那里取到的是一个没有意义的外插值。第一版就是这么写的，量出来 49.77 px 而实际是 52.49
        {
            double dSumX = 0.0, dSumY = 0.0;
            for (const CalibBoardCorner& c : out.vecCorners) { dSumX += c.nCellX; dSumY += c.nCellY; }
            const double dCx = dSumX / out.vecCorners.size(), dCy = dSumY / out.vecCorners.size();
            double dR0 = 0.0, dC0 = 0.0, dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
            if (mapFwd.toPixel(dCx, dCy, &dR0, &dC0) && mapFwd.toPixel(dCx + 1.0, dCy, &dR1, &dC1)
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
        if (!out.vecCodes.isEmpty() && out.vecCodes.first().bUnitFromCode) {
            const int nAtFull   = snapCount(mapInv, htRow, htCol, kGridPeriodCell, spec.dSnapToleranceCell);
            const int nAtHalf   = snapCount(mapInv, htRow, htCol, 0.5 * kGridPeriodCell,
                                            0.5 * spec.dSnapToleranceCell);
            const int nAtDouble = snapCount(mapInv, htRow, htCol, 2.0 * kGridPeriodCell,
                                            2.0 * spec.dSnapToleranceCell);
            out.nSnapAtFullPeriod   = nAtFull;
            out.nSnapAtHalfPeriod   = nAtHalf;
            out.nSnapAtDoublePeriod = nAtDouble;
            if (nAtFull > 0 && nAtHalf >= kHalfPeriodGain * nAtFull) {
                // 填大了：真格点有一多半落在半格上，读数会整体偏半格
                out.dMeasuredPitchMm = 0.5 * spec.dCellPitchMm;
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格加密一倍能多收出 %1 个格点（%2 → %3）："
                                              "说明填写的格距 %4 mm 比真实格距至少大了一倍。"
                                              "码内容里带了单位，这个错会让每个读数都偏半格而毫无提示——"
                                              "把格距改成 %5 mm 再试")
                                   .arg(nAtHalf - nAtFull).arg(nAtFull).arg(nAtHalf)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3);
                out.vecCorners.clear();   // 不留半套结果：这些角点的物理坐标是错的
                return out;
            }
            if (nAtFull > 0 && nAtDouble >= kDoublePeriodKeep * nAtFull) {
                // 填小了：网格比真格点密，多出来的格位会被噪声与码内部的点填上。
                // 这一档读数本身不错（实测同一个角点在 1 mm 与 0.5 mm 下都读 81.000 mm），
                // 但**会往标定里塞进一批凭空捏造的观测**（实测 133 个点里有 34 个是这么来的），
                // 而标定看不出哪些是捏的。所以同样要拦
                out.dMeasuredPitchMm = 2.0 * spec.dCellPitchMm;
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格放粗一倍仍能收到 %1 个格点（整格 %2 个）："
                                              "说明填写的格距 %3 mm 比真实格距至少小了一倍。"
                                              "这个错不会让读数偏，但会把噪声当成格点收进来——"
                                              "把格距改成 %4 mm 再试")
                                   .arg(nAtDouble).arg(nAtFull)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3);
                out.vecCorners.clear();
                return out;
            }
        }

        // 20260913 ZJH 同一个格点被两个角点抢到时只留一个：points_sojka 在强对比处偶尔出双点，
        // 留两个会让同一个板坐标对应两个像素坐标，标定那边看到的是自相矛盾的观测
        QHash<qint64, int> mapSeen;
        QVector<CalibBoardCorner> vecUnique;
        vecUnique.reserve(out.vecCorners.size());
        for (const CalibBoardCorner& c : out.vecCorners) {
            const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);
            if (mapSeen.contains(nKey)) continue;
            mapSeen.insert(nKey, 1);
            vecUnique.push_back(c);
        }
        out.vecCorners = vecUnique;

        out.bOk = true;
        // 20260913 ZJH 吸附残差折成微米再报——现场看 µm 才有感觉，而这个数正是
        // 「投影模型装不下的那一份」，也就是非线性标定要消掉的量
        out.strHint = QCoreApplication::translate("CalibCodedBoard", "解出 %1 个码、%2 个角点（原始 %3 个），实测格距 %4 px，"
                                     "模块窗口第 %5 档，吸附残差 RMS %6 µm")
                          .arg(out.vecCodes.size()).arg(out.vecCorners.size()).arg(out.nRawCorners)
                          .arg(out.dCellPitchPx, 0, 'f', 2).arg(out.nModuleWindowUsed)
                          .arg(out.dSnapRmsCell * spec.dCellPitchMm * 1000.0, 0, 'f', 1);
        if (out.nSnapAtFullPeriod > 0) {
            out.strHint += QCoreApplication::translate("CalibCodedBoard", "；格距自检 整格 %1 / 半格 %2 / 双格 %3")
                               .arg(out.nSnapAtFullPeriod).arg(out.nSnapAtHalfPeriod)
                               .arg(out.nSnapAtDoublePeriod);
        }
        return out;
    } catch (HException& e) {
        out.strError = QCoreApplication::translate("CalibCodedBoard", "编码板检测失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return out;
    }
}

}   // namespace quartz::vision
