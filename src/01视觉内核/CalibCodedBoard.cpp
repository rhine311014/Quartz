#include "CalibCodedBoard.h"
#include "CalibTable.h"
#include <QHash>
#include <algorithm>
#include <cmath>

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
constexpr double kPi = 3.14159265358979323846;

struct Vec2 { double x = 0.0, y = 0.0; };

// 20260913 ZJH 解析 "80,10" → 格坐标。解析失败返回 false——**不猜**：
// 码文本对不上约定时，多半是拿错了板，硬猜会得到一套看着能用的错标定
bool parseCodeText(const QString& strText, const QString& strSep, int* pX, int* pY) {
    const QStringList lst = strText.split(strSep);
    if (lst.size() != 2) return false;
    bool bOkX = false, bOkY = false;
    const double dX = lst[0].trimmed().toDouble(&bOkX);
    const double dY = lst[1].trimmed().toDouble(&bOkY);
    if (!bOkX || !bOkY) return false;
    *pX = static_cast<int>(std::lround(dX));
    *pY = static_cast<int>(std::lround(dY));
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
    const int n = vecCell.size();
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

}   // namespace

CalibBoardDetection CalibCodedBoardDetector::detect(const HImage& hoImage, const CalibCodedBoardSpec& spec) {
    CalibBoardDetection out;
    if (!(spec.dCellPitchMm > 0.0)) {
        out.strError = QStringLiteral("格距必须是正数，收到 %1 mm").arg(spec.dCellPitchMm);
        return out;
    }

    try {
        // ---------------- ① 码 → 身份 ----------------
        HDataCode2D hoModel;
        HTuple htCreateName, htCreateVal;
        htCreateName.Append(HTuple("default_parameters"));
        htCreateVal.Append(HTuple("maximum_recognition"));
        hoModel.CreateDataCode2dModel(HString("Data Matrix ECC 200"), htCreateName, htCreateVal);
        // 20260913 ZJH 见 kMaxCodes 的注释：不给这个参数只会回来一个码
        HTuple htFindName, htFindVal;
        htFindName.Append(HTuple("stop_after_result_num"));
        htFindVal.Append(HTuple(kMaxCodes));
        HTuple htHandles, htStrings;
        const HXLDCont hoSymbols = hoModel.FindDataCode2d(hoImage, htFindName, htFindVal, &htHandles, &htStrings);

        QVector<Vec2> vecCodeCell, vecCodePx;
        for (Hlong i = 0; i < htStrings.Length(); ++i) {
            CalibBoardCode code;
            code.strText = QString::fromUtf8(htStrings[i].S().Text());
            if (!parseCodeText(code.strText, spec.strCodeSeparator, &code.nCellX, &code.nCellY)) continue;
            HTuple htR, htC;
            hoSymbols.SelectObj(i + 1).GetContourXld(&htR, &htC);
            if (htR.Length() < 1) continue;
            double dR = 0.0, dC = 0.0;
            for (Hlong k = 0; k < htR.Length(); ++k) { dR += htR[k].D(); dC += htC[k].D(); }
            code.dRow = dR / htR.Length();
            code.dCol = dC / htR.Length();
            out.vecCodes.push_back(code);
            vecCodeCell.push_back(Vec2{static_cast<double>(code.nCellX), static_cast<double>(code.nCellY)});
            vecCodePx.push_back(Vec2{code.dRow, code.dCol});
        }
        if (out.vecCodes.size() < 2) {
            out.strError = QStringLiteral("只解出 %1 个码（至少要 2 个才定得出板的姿态）："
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
            out.strError = QStringLiteral("%1 个码拟不出板的姿态（多半是码全挤在一条线上）")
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
            out.strError = QStringLiteral("只找到 %1 个角点：图可能离焦、过曝，或者根本不是棋盘格")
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
            out.strError = QStringLiteral("%1 个角点没有一个落在格点上：码与棋盘格对不上，"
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
        out.strHint = QStringLiteral("解出 %1 个码、%2 个角点（原始 %3 个），实测格距 %4 px，"
                                     "吸附残差 %5 格")
                          .arg(out.vecCodes.size()).arg(out.vecCorners.size()).arg(out.nRawCorners)
                          .arg(out.dCellPitchPx, 0, 'f', 2).arg(out.dSnapRmsCell, 0, 'g', 3);
        return out;
    } catch (HException& e) {
        out.strError = QStringLiteral("编码板检测失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return out;
    }
}

}   // namespace quartz::vision
