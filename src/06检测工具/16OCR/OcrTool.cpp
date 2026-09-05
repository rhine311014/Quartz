#include "OcrTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <string>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260905 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认，与既有 BarCodeTool/DataCodeTool 同款）：HomMat2dToAffinePar 实际只有 5 个
// 出参指针（Sy/Phi/Theta/Tx/Ty），第一个输出 Sx 由返回值给出；本函数只要 Phi，sx 拿到即弃
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    [[maybe_unused]] const double sx = mat.HomMat2dToAffinePar(&sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260905 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260905 ZJH 每个字符的外接框叠加（轴对齐，来自 SmallestRectangle1，不需要旋转分量）：左上、右上、右下、左下
abi::OverlayItem charRectOverlay(double dRow1, double dCol1, double dRow2, double dCol2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = color;
    it.pts = {QPointF(dCol1, dRow1), QPointF(dCol2, dRow1), QPointF(dCol2, dRow2), QPointF(dCol1, dRow2)};
    return it;
}
// 20260905 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位、定位到别处），
// 判业务 NG 而不是让 HALCON 抛异常记 Failed。判据只有「中心是否出图」，理由见 C3 定稿注释
// （矩形必含自身中心，中心在图内已蕴含 ROI 与图必有交集）
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
// 20260905 ZJH rect1 折成「中心 + 方向 + 两个半长」再过基准系（C4 placeRoi 的 else 分支，去掉了本任务用不到的
// circle/rect2 分支，与一维码/二维码同款）：基准系带旋转时轴对齐矩形会变成旋转矩形，
// 按 r1c1r2c2 直接生成会画错方向
struct PlacedRoi { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
PlacedRoi placeRoi(const OcrRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedRoi p;
    const double dRow0 = (roi.dR1 + roi.dR2) * 0.5, dCol0 = (roi.dC1 + roi.dC2) * 0.5;
    // 20260905 ZJH gen_rectangle2 的 Length1 是沿 phi 的半长、Length2 是垂直方向半宽；phi=0 时 Length1 沿列（x）、
    // Length2 沿行（y），列差配 Len1、行差配 Len2，别写反（与 C4 同一坑）
    p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5;
    p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;
    // 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认，与既有算子同款）：double 重载 AffineTransPoint2d(Px,Py,*Qy) 只带
    // 一个出参，变换后的第一个坐标由返回值给出，不是四参数形式
    p.dRow = hoBase.AffineTransPoint2d(dRow0, dCol0, &p.dCol);
    p.dPhi = rotationOf(hoBase);
    return p;
}
HalconCpp::HRegion roiRegion(const PlacedRoi& p) {
    HalconCpp::HRegion reg;
    reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
    return reg;
}
}
QVector<abi::FieldDesc> OcrTool::outputFields() const {
    return {field("text", "识别文本", QMetaType::QString), field("confidence", "置信度", QMetaType::Double), field("charCount", "字符数", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus OcrTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("text"), {QString()});
    // 20260905 ZJH confidence/charCount 的语义不是「有没有数据」而是各自的度量值：分割不到字符时是真实值 0（confidence
    // 是「没有字符可量」留 NaN），只有 ROI 出图（根本没扫）时两者才都是 NaN。此处先置 NaN 是「还没跑」的初值，
    // 跑完后按分支落成真实值或 NaN
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("charCount"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260905 ZJH 出图预检在生成区域、读字体之前：ROI 完全在图外时直接判业务 NG，不进 HALCON 分割/识别调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCharCount = dNaN, dConfidence = dNaN;   // 出图时留 NaN（没扫）；扫了就落成真实值（含 0/NaN 两态见上）
        QString strText;
        bool bCountOk = false;   // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bConfOk = false;
        bool bTextOk = true;     // expectText 为空时不参与判定，视为通过
        if (!bOutside) {
            // 20260905 ZJH .omc 是 MLP 分类器、.occ 是 CNN 分类器，两套算子不通用，按扩展名分派——不做成独立 engine
            // 参数：用户选字体已隐含分类器，再给一个开关只会让两者不一致时行为不可预测（brief Step 5 同一取舍）
            const bool bCnn = m_params.font().endsWith(QStringLiteral(".occ"), Qt::CaseInsensitive);
            // 20260905 ZJH 读字体（缓存，字体名变了才重读）：控制方已核实块裁定用构造函数+重新赋值，不用成员函数
            // ReadOcrClassMlp/Cnn——虽然 HOCRMlp.h:141/HOCRCnn.h:139 实际也声明了这两个非静态成员重载（与已核实块
            // 「成员写法在类 API 里不存在」的说法有偏差，此处按头文件如实记录），但两种写法都能把新读的分类器换到
            // m_mlp/m_cnn 里，构造函数写法更符合"新对象整体替换"的直觉、也是控制方裁定的写法，故遵照裁定实现
            if (!m_bFontReady || m_strLoadedFont != m_params.font()) {
                const QString strFont = m_params.font();
                const std::string strFontStd = strFont.toStdString();
                try {
                    // 20260905 ZJH 先试裸文件名：read_ocr_class_mlp/_cnn 文档候选值全是裸名，暗示 HALCON 会自己到
                    // 安装目录的 ocr/ 下找（控制方已核实块）
                    if (bCnn) m_cnn = HalconCpp::HOCRCnn(strFontStd.c_str());
                    else      m_mlp = HalconCpp::HOCRMlp(strFontStd.c_str());
                } catch (HalconCpp::HException&) {
                    // 20260905 ZJH 裸名找不到的退路：拼 HALCONROOT/ocr/<name> 绝对路径（控制方已核实块），
                    // 复用 abi::expandEnv 而不是自己再实现一遍 ${VAR} 展开
                    const QString strAbs = abi::expandEnv(QStringLiteral("${HALCONROOT}/ocr/") + strFont);
                    const std::string strAbsStd = strAbs.toStdString();
                    if (bCnn) m_cnn = HalconCpp::HOCRCnn(strAbsStd.c_str());
                    else      m_mlp = HalconCpp::HOCRMlp(strAbsStd.c_str());
                }
                m_strLoadedFont = strFont;
                m_bFontReady = true;
            }
            const HalconCpp::HImage roiImg = img.ReduceDomain(roiRegion(p));
            // 20260905 ZJH polarity==dark 取暗字（低灰度）[0,threshold]；bright 取亮字（高灰度）[threshold,255]
            const bool bDark = (m_params.polarity() == QStringLiteral("dark"));
            const double dLo = bDark ? 0.0 : m_params.threshold();
            const double dHi = bDark ? m_params.threshold() : 255.0;
            const HalconCpp::HRegion regionBin = roiImg.Threshold(dLo, dHi);
            HalconCpp::HTuple htFeatures; htFeatures.Append("width"); htFeatures.Append("height");
            HalconCpp::HTuple htMin; htMin.Append(m_params.charWidthMin()); htMin.Append(m_params.charHeightMin());
            HalconCpp::HTuple htMax; htMax.Append(m_params.charWidthMax()); htMax.Append(m_params.charHeightMax());
            // 20260905 ZJH TDD 实测确认（RED 记录，task-7-report.md）：不做形态学闭运算直接 Connection 时，
            // dot_print_01.png 的 DotPrint 字体路径 charCount=136——点阵喷码的字符由离散的点组成，Connection
            // 把每个点各自切成一个区域。ClosingRectangle1 把 closeWidth×closeHeight 的核做闭运算，
            // 先把同一字符内的点粘合成一体再 Connection，核大小暴露成参数供现场按点距调整
            HalconCpp::HRegion regionChars = regionBin.ClosingRectangle1(static_cast<Hlong>(m_params.closeWidth()), static_cast<Hlong>(m_params.closeHeight()))
                                                  .Connection().SelectShape(htFeatures, "and", htMin, htMax);
            regionChars = regionChars.SortRegion("character", "true", "row");
            const Hlong nChars = regionChars.CountObj();
            dCharCount = static_cast<double>(nChars);   // 分割不到字符时真实值是 0，不是 NaN（两态之一）
            if (nChars > 0) {
                HalconCpp::HTuple htConfidence;
                // 20260905 ZJH DoOcrMultiClassMlp/Cnn 签名（控制方已核实块，HOCRMlp.h:185 / HOCRCnn.h:93 确认）：
                // (Character region, Image, Confidence*) → 返回 Class（HTuple of string），逐字符置信度走 Confidence 出参
                const HalconCpp::HTuple htClass = bCnn ? m_cnn.DoOcrMultiClassCnn(regionChars, roiImg, &htConfidence)
                                                        : m_mlp.DoOcrMultiClassMlp(regionChars, roiImg, &htConfidence);
                QString strBuilt;
                double dMinConf = 1.0;
                // 20260905 ZJH confidence 取全字符最小值，不是平均——一个字识错就该拉低整体，平均值会把它稀释掉
                for (Hlong i = 0; i < htClass.Length(); ++i) {
                    strBuilt += QString::fromUtf8(htClass[i].S().Text());
                    const double dC = htConfidence[i].D();
                    if (i == 0 || dC < dMinConf) dMinConf = dC;
                }
                strText = strBuilt;
                dConfidence = dMinConf;
            }
            bCountOk = abi::CheckItem::inRange(dCharCount, m_params.charCountMin(), m_params.charCountMax());
            bConfOk = abi::CheckItem::inRange(dConfidence, m_params.confidenceMin(), 1e9);
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());
            // 20260905 ZJH 叠加每个字符外接框：颜色跟着「本轮整体判定」走，不按字符单独分色——
            // 通过/不通过是字符数/置信度/文本比对判定项的事，不是单个字符自己的事（与一维码/二维码同一取舍）
            const bool bSymbolOk = bCountOk && bConfOk && bTextOk;
            if (nChars > 0) {
                HalconCpp::HTuple htR1, htC1, htR2, htC2;
                // 20260905 ZJH HALCON 偏差（HRegion.h 确认）：SmallestRectangle1 对多对象区域一次调用即返回 N 个对象
                // 各自的外接框（4 个等长 HTuple），不需要逐个 SelectObj 再调用
                regionChars.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
                for (Hlong i = 0; i < htR1.Length(); ++i) {
                    ov.push_back(charRectOverlay(htR1[i].D(), htC1[i].D(), htR2[i].D(), htC2[i].D(), bSymbolOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng));
                }
            }
        }
        const bool bOk = bCountOk && bConfOk && bTextOk;
        table.setScalar(ctx.strNode, QStringLiteral("text"), {strText});
        table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dConfidence});
        table.setScalar(ctx.strNode, QStringLiteral("charCount"), {dCharCount});
        QVector<abi::CheckItem> items;
        abi::CheckItem itCount;
        itCount.strName = QStringLiteral("字符数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("charCount"));
        itCount.dValue = dCharCount; itCount.dMin = m_params.charCountMin(); itCount.dMax = m_params.charCountMax(); itCount.bOk = bCountOk;
        items.push_back(itCount);
        abi::CheckItem itConf;
        itConf.strName = QStringLiteral("置信度"); itConf.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("confidence"));
        itConf.dValue = dConfidence; itConf.dMin = m_params.confidenceMin(); itConf.dMax = 1e9; itConf.bOk = bConfOk;
        items.push_back(itConf);
        // 20260905 ZJH 字符比对只在 expectText 非空时加这一项：留空表示不比对，不该产出一条恒真的判定项占地方
        if (!m_params.expectText().isEmpty()) {
            abi::CheckItem itText;
            itText.strName = QStringLiteral("字符比对"); itText.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20260905 ZJH dMin=1.0、dMax=1e9（Ruling 29，一维码/二维码同款编码）：这里只是「相等与否」的 0/1 标记，
            // 不是真的有上限；dMax=dMin=1 会在面板显示成「1.000 / 1.000–1.000」，看着像精密度量容差区间，不可读。
            // dMax=1e9 让 CheckItem::unlimited(1e9) 为真，面板对上限显示「—」
            itText.dValue = bTextOk ? 1.0 : 0.0; itText.dMin = 1.0; itText.dMax = 1e9; itText.bOk = bTextOk;
            items.push_back(itText);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bFontReady = false;   // 20260905 ZJH 字体句柄状态不明就重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
