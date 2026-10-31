// 20261005 ZJH BetterVision 对位复刻 P1-6a：标定页要显示的行（说明见 AlignCalibRows.h）
#include "AlignCalibRows.h"

#include "AlignCalib.h"          // evaluateCalibXyd / diagnoseCalibXyd / calibEvaluationAllOk：评价与诊断
#include "AlignCalibRecord.h"    // AlignCalibRecord / AlignCalibSlot / AlignCalibPosition
#include <QCoreApplication>      // QCoreApplication::translate：行文字的翻译
#include <cmath>                 // std::isfinite / std::abs

namespace quartz::ui {

namespace {

// 20261005 ZJH 造一行（带判定）
AlignInfoRow row(const QString& strItem, const QString& strValue, bool bHasVerdict, bool bOk) {
    AlignInfoRow r;                   // 20261005 ZJH 结果
    r.strItem = strItem;              // 20261005 ZJH 项名
    r.strValue = strValue;            // 20261005 ZJH 值
    if (bHasVerdict) {                // 20261005 ZJH 这一行要判定
        r.strVerdict = bOk ? QStringLiteral("OK") : QStringLiteral("NG");   // 20261005 ZJH OK / NG
        r.eTone = bOk ? AlignTone::Ok : AlignTone::Ng;                      // 20261005 ZJH 绿 / 红
    }
    return r;   // 20261005 ZJH 返回
}

// 20261005 ZJH 造一行（不判定，只显示）
AlignInfoRow plainRow(const QString& strItem, const QString& strValue) {
    return row(strItem, strValue, false, false);   // 20261005 ZJH 返回不带判定的行
}

// 20261005 ZJH 造一行分节标题
AlignInfoRow sectionRow(const QString& strTitle) {
    AlignInfoRow r;         // 20261005 ZJH 结果
    r.strItem = strTitle;   // 20261005 ZJH 标题
    r.bSection = true;      // 20261005 ZJH 分节
    return r;               // 20261005 ZJH 返回
}

// 20261005 ZJH 一个点 (x, y) 的文本
QString pairText(double dX, double dY, int nDecimals) {
    return QStringLiteral("(%1, %2)").arg(alignNumberText(dX, nDecimals), alignNumberText(dY, nDecimals));   // 20261005 ZJH 返回 (x, y)
}

// 20261005 ZJH H 的一行（三个元素，行主序 h[3r..3r+2]）
QString hRowText(const quartz::align::Homography& h, int nRow) {
    const std::size_t nBase = static_cast<std::size_t>(nRow) * 3;   // 20261005 ZJH 这一行第一个元素的下标
    // 20261031 ZJH 三个元素各保留 8 位小数，空格隔开
    return QStringLiteral("%1   %2   %3").arg(alignNumberText(h.arrH[nBase], 8), alignNumberText(h.arrH[nBase + 1], 8),
                                              alignNumberText(h.arrH[nBase + 2], 8));   // 20261005 ZJH 返回三个元素
}

// 20261005 ZJH 评价表的行（02 §2.3.13(a)：带判定的 0–7、9、13；只显示的 8、14、15、16）
void appendEvaluationRows(const quartz::align::CalibEvaluation& e, QVector<AlignInfoRow>* pRows) {
    // 20261031 ZJH 行 0：九宫格走位方向，按叉积 z 判
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "0 九宫格方向"),
                         QStringLiteral("z = %1").arg(alignNumberText(e.dGridCross, 2)), true, e.bGridOk));   // 20261005 ZJH 行 0：z<0 OK
    // 20261031 ZJH 行 1：旋转先顺后逆，按叉积 z 判
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "1 角度先顺后逆"),
                         QStringLiteral("z = %1").arg(alignNumberText(e.dRotateCross, 2)), true, e.bRotateOk));   // 20261005 ZJH 行 1：z>0 OK
    // 20261031 ZJH 行 2：X 方向各步长的最小到最大
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "2 X 步长一致"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "%1 ~ %2 px")
                             .arg(alignNumberText(e.dXStepMin, 3), alignNumberText(e.dXStepMax, 3)), true, e.bXStepOk));   // 20261005 ZJH 行 2：极差 ≤ 20 px
    // 20261031 ZJH 行 3：Y 方向各步长的最小到最大
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "3 Y 步长一致"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "%1 ~ %2 px")
                             .arg(alignNumberText(e.dYStepMin, 3), alignNumberText(e.dYStepMax, 3)), true, e.bYStepOk));   // 20261005 ZJH 行 3
    // 20261031 ZJH 行 4：对角距离的最小到最大
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "4 对角距离"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "%1 ~ %2 px")
                             .arg(alignNumberText(e.dDiagMin, 3), alignNumberText(e.dDiagMax, 3)), true, e.bDiagOk));   // 20261005 ZJH 行 4
    // 20261005 ZJH 行 5：极差超限或点重合时弦夹角没算，照实说
    const QString strChord = e.bDChordChecked ? QCoreApplication::translate("quartz::ui::AlignCalibRows", "弦夹角 %1°").arg(alignNumberText(e.dDChordDeg, 3))
                                              : QCoreApplication::translate("quartz::ui::AlignCalibRows", "弦夹角没算");
    // 20261031 ZJH 行 5：D 走位的极差与弦夹角
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "5 D 走位"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "极差 %1 px；%2").arg(alignNumberText(e.dDMoveRange, 3), strChord),
                         true, e.bDMoveOk));
    // 20261031 ZJH 行 6：起点与终点的横纵差
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "6 起终点"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "|Δx| %1、|Δy| %2 px").arg(alignNumberText(e.dStartEndDx, 3), alignNumberText(e.dStartEndDy, 3)),
                         true, e.bStartEndOk));   // 20261005 ZJH 行 6：均 < 20 px
    // 20261005 ZJH 行 7：|P1P2| = 0 或 Δy = 0 时算不出比值（数学库判 NG），值显示「—」
    const QString strRatio = e.bRatioValid
                                 ? QCoreApplication::translate("quartz::ui::AlignCalibRows", "图像 %1 对 步长 %2")
                                       .arg(alignNumberText(e.dImageRatio, 4), alignNumberText(e.dStepRatio, 4))
                                 : QCoreApplication::translate("quartz::ui::AlignCalibRows", "算不出（—）");
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "7 XY 步长比"), strRatio, true, e.bRatioOk));   // 20261005 ZJH 行 7：差 ≤ 0.05（算不出 NG）
    // 20261031 ZJH 行 8：走位覆盖的像素范围，只显示
    pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "8 像素范围"),
                              QStringLiteral("%1 × %2 px").arg(alignNumberText(e.dRangeX, 1), alignNumberText(e.dRangeY, 1))));   // 20261005 ZJH 行 8：只显示
    // 20261031 ZJH 行 9：h0 与 h4 之比
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "9 比例 h0/h4"), alignNumberText(e.dH0OverH4, 4),
                         true, e.bScaleOk));   // 20261005 ZJH 行 9：∈ [0.95, 1.05]
    // 20261031 ZJH 行 13：旋转中心求精后的误差
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "13 旋转中心误差"),
                         pairText(e.vRefineOffset.dX, e.vRefineOffset.dY, 4) + QStringLiteral(" mm"), true, e.bRefineOk));   // 20261005 ZJH 行 13
    // 20261031 ZJH 行 14：每像素对应多少毫米，只显示
    pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "14 像素分辨率"),
                              alignNumberText(e.dResolution, 6) + QStringLiteral(" mm/px")));   // 20261005 ZJH 行 14：只显示
    // 20261031 ZJH 行 15：两轴夹角，只显示
    pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "15 轴夹角"),
                              QCoreApplication::translate("quartz::ui::AlignCalibRows", "%1 rad（理想 1.5708）").arg(alignNumberText(e.dAxisAngleRad, 4))));   // 20261005 ZJH 行 15
    // 20261005 ZJH 行 16：给了图像尺寸才算视野
    const QString strFov = e.bHasFov ? QStringLiteral("%1 × %2 mm").arg(alignNumberText(e.dFovX, 3), alignNumberText(e.dFovY, 3))
                                     : QCoreApplication::translate("quartz::ui::AlignCalibRows", "没有图像尺寸，不算");
    pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "16 视野"), strFov));   // 20261005 ZJH 行 16：只显示
}

// 20261005 ZJH 诊断的行（02 §2.3.13(b) ①–⑤）
void appendDiagnosisRows(const quartz::align::CalibDiagnosis& d, QVector<AlignInfoRow>* pRows) {
    // 20261005 ZJH ① 起步方向：P1 与 P0 重合时没有方向（算一项异常）
    const QString strDir = d.bHasStartDirection ? QStringLiteral("θ0 = %1°").arg(alignNumberText(d.dStartDirectionDeg, 2))
                                                : QCoreApplication::translate("quartz::ui::AlignCalibRows", "没有标定信息");
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "① 九宫格起步方向"), strDir, true, !d.bStartDirectionErr));   // 20261005 ZJH ① 判定
    if (d.bRangeChecked) {   // 20261005 ZJH ② 给了训练图尺寸才查
        // 20261031 ZJH ② 走位范围占视野的比例，太小判 NG
        pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "② 走位范围占视野"),
                             QCoreApplication::translate("quartz::ui::AlignCalibRows", "X %1%、Y %2%").arg(alignNumberText(d.dRangeRatioX * 100.0, 1), alignNumberText(d.dRangeRatioY * 100.0, 1)),
                             true, !d.bRangeTooSmall));
    } else {                 // 20261005 ZJH 没有尺寸：不查，照实说
        // 20261031 ZJH ② 没有图像尺寸时只说不查
        pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "② 走位范围占视野"),
                                  QCoreApplication::translate("quartz::ui::AlignCalibRows", "没有图像尺寸，不查")));
    }
    if (d.bStartEndChecked) {   // 20261005 ZJH ③ 首尾点距离
        // 20261031 ZJH ③ 首尾点距离，过大判 NG
        pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "③ 首尾点距离"),
                             alignNumberText(d.dStartEndDist, 3) + QStringLiteral(" px"), true, !d.bStartEndErr));
    } else {                    // 20261005 ZJH 拾取 + 共享 XY：不查
        // 20261031 ZJH ③ 这种标定方式不查
        pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "③ 首尾点距离"),
                                  QCoreApplication::translate("quartz::ui::AlignCalibRows", "不查")));
    }
    // 20261031 ZJH ④ 九宫格步长的横纵极差
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "④ 九宫格步长一致"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "X %1、Y %2 px").arg(alignNumberText(d.dXStepSpread, 3), alignNumberText(d.dYStepSpread, 3)),
                         true, !d.bStepErr));   // 20261005 ZJH ④ 极差 ≤ 3 px
    if (d.bRotateChecked) {   // 20261005 ZJH ⑤ 三点外接圆存在才查
        QString strRot = QCoreApplication::translate("quartz::ui::AlignCalibRows", "a1 %1°、a2 %2°").arg(alignNumberText(d.dAngle1Deg, 3), alignNumberText(d.dAngle2Deg, 3));   // 20261005 ZJH 两个角
        if (d.bRotateDirectionErr) {   // 20261005 ZJH 方向错
            strRot += QCoreApplication::translate("quartz::ui::AlignCalibRows", "（旋转方向错）");   // 20261005 ZJH 追加原因
        } else if (d.bRotateAngleErr) {   // 20261005 ZJH 角度与参数差超过 0.2°
            strRot += QCoreApplication::translate("quartz::ui::AlignCalibRows", "（与标定参数差超过 0.2°）");   // 20261005 ZJH 追加原因
        }
        // 20261031 ZJH ⑤ 旋转：方向与角度都对才 OK
        pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "⑤ 旋转"), strRot, true,
                             !d.bRotateDirectionErr && !d.bRotateAngleErr));
    } else {                  // 20261005 ZJH 三点共线：不查
        // 20261031 ZJH ⑤ 三个旋转点共线时只说不查
        pRows->push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "⑤ 旋转"),
                                  QCoreApplication::translate("quartz::ui::AlignCalibRows", "三个旋转点共线，不查")));
    }
    // 20261031 ZJH 诊断结论：没有异常项才 OK
    pRows->push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "诊断结论"),
                         QCoreApplication::translate("quartz::ui::AlignCalibRows", "共发现 %1 项异常").arg(d.nKeyProblems), true, d.nKeyProblems == 0));
}

}  // namespace

// 20261031 ZJH 数值转定点小数文字，非有限值显示横线
QString alignNumberText(double dValue, int nDecimals) {
    if (!std::isfinite(dValue)) {        // 20261005 ZJH NaN / Inf：不显示 nan / inf
        return QStringLiteral("—");      // 20261005 ZJH 返回占位
    }
    return QString::number(dValue, 'f', nDecimals);   // 20261005 ZJH 返回定点小数
}

// 20261031 ZJH 标定槽的标题：位置号，有扩展号时一并说
QString alignCalibSlotTitle(int nSlot, int nPosNum) {
    if (nPosNum <= 0) {   // 20261005 ZJH 防御：位置数非法，只能按槽号说
        return QCoreApplication::translate("quartz::ui::AlignCalibRows", "槽 %1").arg(nSlot);   // 20261005 ZJH 返回说明
    }
    const int nPos = nSlot % nPosNum;   // 20261005 ZJH 位置号 i（c = i + N·e）
    const int nExt = nSlot / nPosNum;   // 20261005 ZJH 扩展号 e
    if (nExt == 0) {                    // 20261005 ZJH 没有扩展：只说位置
        return QCoreApplication::translate("quartz::ui::AlignCalibRows", "位置 %1").arg(nPos + 1);   // 20261005 ZJH 返回说明
    }
    return QCoreApplication::translate("quartz::ui::AlignCalibRows", "位置 %1（扩展 %2）").arg(nPos + 1).arg(nExt);   // 20261005 ZJH 返回带扩展号的标题
}

// 20261031 ZJH 一个品种标定记录的一句摘要：没记录、没标定或已标定几个槽
QString alignCalibSummary(const quartz::align::AlignCalibRecord* pRec) {
    if (pRec == nullptr) {   // 20261005 ZJH 没有记录（品种号越界、数据没加载）
        return QCoreApplication::translate("quartz::ui::AlignCalibRows", "没有这个品种的标定数据");   // 20261005 ZJH 返回说明
    }
    int nValid = 0;                                                   // 20261005 ZJH 已标定的槽数
    for (const quartz::align::AlignCalibSlot& slot : pRec->vecSlots) {   // 20261005 ZJH 逐槽数，边界 = 槽数
        if (slot.info.bValid) ++nValid;                               // 20261005 ZJH 有效才算
    }
    if (nValid == 0) {   // 20261005 ZJH 一个都没标定
        return QCoreApplication::translate("quartz::ui::AlignCalibRows", "这个品种还没有标定（PLC 发 FCLB 标定完成后，这里显示 H、旋转中心与评价）");   // 20261005 ZJH 返回说明
    }
    return QCoreApplication::translate("quartz::ui::AlignCalibRows", "已标定 %1 / %2 个槽").arg(nValid).arg(pRec->vecSlots.size());   // 20261005 ZJH 返回摘要
}

// 20261031 ZJH 一个标定槽要显示的全部行：参数、结果、评价、诊断
QVector<AlignInfoRow> alignCalibRows(const quartz::align::AlignCalibRecord& rec, int nSlot, int nPosNum) {
    QVector<AlignInfoRow> vecRows;   // 20261005 ZJH 结果
    if (nSlot < 0 || nSlot >= rec.vecSlots.size() || nPosNum <= 0) {   // 20261005 ZJH 槽号越界（形状对不上）
        // 20261031 ZJH 槽号越界时只给一行说明
        vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "槽"),
                                   QCoreApplication::translate("quartz::ui::AlignCalibRows", "没有槽 %1（这份标定共 %2 个槽）").arg(nSlot).arg(rec.vecSlots.size())));
        return vecRows;   // 20261005 ZJH 返回一行说明
    }
    const quartz::align::AlignCalibSlot& slot = rec.vecSlots.at(nSlot);   // 20261005 ZJH 这个槽
    const quartz::align::CalibInfo& info = slot.info;                     // 20261005 ZJH 结果
    const int nPos = nSlot % nPosNum;                                     // 20261005 ZJH 这个槽对应的位置号
    const bool bHasParam = nPos < rec.vecPositions.size();                // 20261005 ZJH 有没有这个位置的标定参数
    quartz::align::AlignCalibPosition posParam;                           // 20261005 ZJH 位置参数（没有就用缺省）
    if (bHasParam) posParam = rec.vecPositions.at(nPos);                  // 20261005 ZJH 有就取
    const quartz::align::Pose& step = posParam.param.poseStep;            // 20261005 ZJH 平台步长
    const bool bHasImageSize = posParam.vImageSize.dX > 0.0 && posParam.vImageSize.dY > 0.0;   // 20261005 ZJH 图像尺寸已知

    // 20261005 ZJH ---- 参数 ----
    vecRows.push_back(sectionRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "标定参数")));   // 20261005 ZJH 分节标题
    // 20261031 ZJH 平台三个方向的步长
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "平台步长"),
                               QCoreApplication::translate("quartz::ui::AlignCalibRows", "Δx %1 mm、Δy %2 mm、Δθ %3°")
                                   .arg(alignNumberText(step.dX, 4), alignNumberText(step.dY, 4), alignNumberText(step.dDeg, 4))));
    // 20261031 ZJH 旋转中心求精的角度与次数
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "旋转中心求精"),
                               QCoreApplication::translate("quartz::ui::AlignCalibRows", "求精角 %1°，%2 次")
                                   .arg(alignNumberText(posParam.param.dRefineMoveDeg, 4)).arg(posParam.param.nRefineTimes)));
    // 20261031 ZJH 标定图的尺寸，未知时照实说
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "图像尺寸"),
                               bHasImageSize ? QStringLiteral("%1 × %2 px").arg(alignNumberText(posParam.vImageSize.dX, 0), alignNumberText(posParam.vImageSize.dY, 0))
                                             : QCoreApplication::translate("quartz::ui::AlignCalibRows", "未知")));

    // 20261005 ZJH ---- 结果 ----
    vecRows.push_back(sectionRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "标定结果")));   // 20261005 ZJH 分节标题
    if (!info.bValid) {   // 20261005 ZJH 这个槽还没标定：只说这一句，不显示缺省的单位阵（那会被误读成「标好了」）
        // 20261031 ZJH 未标定的状态行
        AlignInfoRow r = plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "状态"),
                                  QCoreApplication::translate("quartz::ui::AlignCalibRows", "未标定"));   // 20261005 ZJH 状态行
        r.eTone = AlignTone::Dim;                                                                          // 20261005 ZJH 次要灰
        vecRows.push_back(r);                                                                              // 20261005 ZJH 收下
        return vecRows;                                                                                    // 20261005 ZJH 返回参数 + 状态
    }
    // 20261031 ZJH 已标定的状态行
    AlignInfoRow rState = plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "状态"),
                                   QCoreApplication::translate("quartz::ui::AlignCalibRows", "已标定"));   // 20261005 ZJH 状态行
    rState.eTone = AlignTone::Ok;                                                                          // 20261005 ZJH 绿
    vecRows.push_back(rState);                                                                             // 20261005 ZJH 收下
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "H 第 1 行（h0 h1 h2）"), hRowText(info.h, 0)));   // 20261005 ZJH H 的一行（8 位小数）
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "H 第 2 行（h3 h4 h5）"), hRowText(info.h, 1)));   // 20261005 ZJH H 的一行（8 位小数）
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "H 第 3 行（h6 h7 h8）"), hRowText(info.h, 2)));   // 20261005 ZJH H 的一行（8 位小数）
    // 20261031 ZJH 基准 Mark 相对旋转中心的平台坐标
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "旋转中心 B（基准 Mark 相对旋转中心）"),
                               pairText(info.vBenchPlatform.dX, info.vBenchPlatform.dY, 4) + QStringLiteral(" mm")));
    // 20261031 ZJH 基准 Mark 的图像坐标
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "基准像点 m"),
                               pairText(info.vBenchImage.dX, info.vBenchImage.dY, 3) + QStringLiteral(" px")));
    // 20261031 ZJH 标定时的轴位 X、Y、D
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "标定轴位 Q"),
                               QStringLiteral("X %1  Y %2  D %3").arg(alignNumberText(info.axisBench.dX, 4), alignNumberText(info.axisBench.dY, 4),
                                                                       alignNumberText(info.axisBench.dD, 4))));
    // 20261031 ZJH 图像坐标系到平台坐标系的夹角
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "φ 图像 → 平台夹角"),
                               alignNumberText(info.dImageToPlatformDeg, 4) + QStringLiteral("°")));
    // 20261031 ZJH 旋转中心求精的增量
    vecRows.push_back(plainRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "求精增量 g"),
                               pairText(info.vRefineOffset.dX, info.vRefineOffset.dY, 4) + QStringLiteral(" mm")));

    // 20261005 ZJH ---- 评价：文件里存的优先；导入的 BV 结果没有评价，用 12 个存档像点现算 ----
    quartz::align::CalibEvaluation eval = slot.evaluation;   // 20261005 ZJH 评价表
    bool bEvalOk = slot.bHasEvaluation;                      // 20261005 ZJH 有没有可显示的评价
    if (!bEvalOk) {                                          // 20261005 ZJH 文件里没有：现算
        const quartz::align::Vec2* pSize = bHasImageSize ? &posParam.vImageSize : nullptr;   // 20261005 ZJH 有尺寸才算视野
        bEvalOk = quartz::align::evaluateCalibXyd(info, step, pSize, &eval) == quartz::align::AlignStatus::Ok;   // 20261005 ZJH 算评价
    }
    vecRows.push_back(sectionRow(slot.bHasEvaluation ? QCoreApplication::translate("quartz::ui::AlignCalibRows", "评价（标定时存下）")   // 20261005 ZJH 分节标题
                                                     : QCoreApplication::translate("quartz::ui::AlignCalibRows", "评价（按存档像点现算）")));
    if (bEvalOk) {   // 20261005 ZJH 有评价：逐行
        appendEvaluationRows(eval, &vecRows);   // 20261005 ZJH 0–9、13–16
        // 20261031 ZJH 评价结论：全部通过才 OK，不通过只提示不拦 PLC
        vecRows.push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "评价结论"),
                              quartz::align::calibEvaluationAllOk(eval) ? QCoreApplication::translate("quartz::ui::AlignCalibRows", "全部通过")
                                                                        : QCoreApplication::translate("quartz::ui::AlignCalibRows", "有不通过的项（只提示，不拦 PLC）"),
                              true, quartz::align::calibEvaluationAllOk(eval)));   // 20261005 ZJH 总判定
    } else {         // 20261005 ZJH 算不出（存档像点不全等）
        // 20261031 ZJH 评价算不出时的结论行
        vecRows.push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "评价结论"),
                              QCoreApplication::translate("quartz::ui::AlignCalibRows", "算不出（存档像点不全）"), true, false));
    }

    // 20261005 ZJH ---- 诊断：现算 ----
    vecRows.push_back(sectionRow(QCoreApplication::translate("quartz::ui::AlignCalibRows", "诊断")));   // 20261005 ZJH 分节标题
    quartz::align::CalibDiagnosis diag;   // 20261005 ZJH 诊断结果
    const quartz::align::Vec2* pTrain = bHasImageSize ? &posParam.vImageSize : nullptr;   // 20261005 ZJH 训练图尺寸（用标定图尺寸代）
    if (quartz::align::diagnoseCalibXyd(info, std::abs(step.dDeg), pTrain, false, &diag) == quartz::align::AlignStatus::Ok) {   // 20261005 ZJH 算诊断
        appendDiagnosisRows(diag, &vecRows);   // 20261005 ZJH ①–⑤ + 结论
    } else {                                   // 20261005 ZJH 算不出
        // 20261031 ZJH 诊断算不出时的结论行
        vecRows.push_back(row(QCoreApplication::translate("quartz::ui::AlignCalibRows", "诊断结论"),
                              QCoreApplication::translate("quartz::ui::AlignCalibRows", "算不出"), true, false));
    }
    return vecRows;   // 20261005 ZJH 返回全部行
}

// 20261031 ZJH 标定 12 个走位点的像点坐标，每点一行
QVector<AlignInfoRow> alignCalibPointRows(const quartz::align::CalibInfo& info) {
    QVector<AlignInfoRow> vecRows;   // 20261005 ZJH 结果
    for (int k = 0; k < quartz::align::kCalibMovePointCount; ++k) {   // 20261005 ZJH 12 个走位点，边界 = 12
        const quartz::align::Vec2& p = info.arrObjectImg[static_cast<std::size_t>(k)];   // 20261005 ZJH 第 k 个像点
        vecRows.push_back(plainRow(QStringLiteral("P%1").arg(k), pairText(p.dX, p.dY, 3)));   // 20261005 ZJH 一行：P k (u, v)
    }
    return vecRows;   // 20261005 ZJH 返回 12 行
}

}  // namespace quartz::ui
