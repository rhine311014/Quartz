#include "OcrTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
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
    // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
    // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
    // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, dRow0, dCol0);
    p.dRow = ptBase.dRow;
    p.dCol = ptBase.dCol;
    // 20260912 ZJH A1-T4：ROI 的两个半长也要跟着基准系的**尺度**走。此前只有中心过了基准系
    // （transformBasePoint 套的是整个矩阵、含尺度，所以中心一直是对的）、方向角加了基准系旋转，
    // 半长原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
    // 零件大了一圈而 ROI 还是原来那么大，会把零件边缘切在框外。本 ROI 是 rect1（参考图坐标里方向角为 0），
    // 所以按 phi=0 查两个方向的缩放：dAlongLen1 沿列、dAlongLen2 沿行，与上面「列差配 Len1、行差配 Len2」
    // 的折算约定一致。刚体基准系下两个倍数恒为 1，既有方案一个数都不变
    const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, 0.0);
    p.dLen1 *= scBase.dAlongLen1;
    p.dLen2 *= scBase.dAlongLen2;
    p.dPhi = abi::rotationOfBase(hoBase);
    return p;
}
HalconCpp::HRegion roiRegion(const PlacedRoi& p) {
    HalconCpp::HRegion reg;
    reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
    return reg;
}
}
QVector<abi::FieldDesc> OcrTool::outputFields() const {
    // 20260905 ZJH 修复轮 1（Ruling 32）：rejectCount 是诊断字段（多少段被判成拒识），不接判定参数——
    // 现场靠它排查"识别文本比预期短"是不是拒识吃掉了字符，但它本身不该是一条 CheckItem（YAGNI）
    return {field("text", "识别文本", QMetaType::QString), field("confidence", "置信度", QMetaType::Double), field("charCount", "字符数", QMetaType::Double),
            field("rejectCount", "拒识段数", QMetaType::Double),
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
    // 20260905 ZJH 修复轮 1（Ruling 32）：rejectCount 与 charCount/confidence 同一套两态语义——
    // 出图（没扫）留 NaN，扫了就是真实值（含 0：没有任何段被判成拒识）
    table.setScalar(ctx.strNode, QStringLiteral("rejectCount"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260905 ZJH 出图预检在生成区域、读字体之前：ROI 完全在图外时直接判业务 NG，不进 HALCON 分割/识别调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCharCount = dNaN, dConfidence = dNaN, dRejectCount = dNaN;   // 出图时留 NaN（没扫）；扫了就落成真实值（含 0/NaN 两态见上）
        QString strText;
        bool bCountOk = false;   // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bConfOk = false;
        bool bTextOk = true;     // expectText 为空时不参与判定，视为通过
        if (!bOutside) {
            // 20260905 ZJH .omc 是 MLP 分类器、.occ 是 CNN 分类器，两套算子不通用，按扩展名分派——不做成独立 engine
            // 参数：用户选字体已隐含分类器，再给一个开关只会让两者不一致时行为不可预测（brief Step 5 同一取舍）
            const bool bCnn = m_params.font().endsWith(QStringLiteral(".occ"), Qt::CaseInsensitive);
            // 20260905 ZJH 读字体（缓存，字体名变了才重读）
            // 20260905 ZJH HALCON 偏差（HOCRMlp.h 确认）：HOCRMlp.h:141/HOCRCnn.h:139 也声明了 ReadOcrClassMlp/Cnn
            // 非静态成员函数重载（原地改写句柄），构造函数写法同样合法；按裁定用后者（构造函数+整体赋值）
            if (!m_bFontReady || m_strLoadedFont != m_params.font()) {
                const QString strFont = m_params.font();
                const std::string strFontStd = strFont.toStdString();
                // 20260905 ZJH 修复轮 1（Ruling 34 Minor）：裸文件名直接命中（实测确认），删掉 HALCONROOT/ocr/<name>
                // 绝对路径退路——若裸名找不到，HALCON 内部同样要靠 HALCONROOT 环境变量定位该目录，退路会同样失败，
                // 是一条零覆盖的死代码分支
                // 20260912 ZJH A1-T3：读进新族的同时**释放另一族**那个句柄。两族各有一个成员（m_mlp / m_cnn），
                // 原实现只给新族赋值，切过来之后旧族的分类器一直挂着——CNN 字体（.occ）动辄几十到上百 MB，
                // 现场在几个字体间来回试的时候两份同时驻留，白占内存到进程结束。赋一个默认构造的句柄
                // （HOCRMlp.h:22 / HOCRCnn.h:22 都有 `HOCRMlp():HHandle() {}` 形式的默认构造）即可让引用计数
                // 归零、HALCON 侧释放。顺序上先释放旧族再读新族：两者是不同的成员，互不影响，而万一读新字体
                // 抛异常（字体文件缺失/损坏），旧族那份**本来也已经不该再用了**（m_bFontReady 在异常路径不会
                // 被置真，下一轮还会重读），先释放不会留下"以为还能用"的错觉
                if (bCnn) {
                    m_mlp = HalconCpp::HOCRMlp();
                    m_cnn = HalconCpp::HOCRCnn(strFontStd.c_str());
                } else {
                    m_cnn = HalconCpp::HOCRCnn();
                    m_mlp = HalconCpp::HOCRMlp(strFontStd.c_str());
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
            // 20260905 ZJH 修复轮 1（Ruling 32）：拒识段判据——HALCON 文档 create_ocr_class_mlp.html 原文
            // "The rejection class is by convention an additional symbol chr(26)"，逐字符比较类别字符串本身是否
            // 恰好等于这个控制字符，不猜长度或编码
            static const QChar skRejectChar(0x1A);
            Hlong nReject = 0;
            QString strRaw;    // 全量拼接（含拒识占位符），ignoreReject=false 时用它做 text
            QString strKept;   // 剔除拒识段后的拼接，ignoreReject=true（默认）时用它做 text
            double dMinConfAll = 1.0, dMinConfKept = 1.0;
            bool bHasKept = false;
            if (nChars > 0) {
                HalconCpp::HTuple htConfidence;
                // 20260905 ZJH DoOcrMultiClassMlp/Cnn 签名（控制方已核实块，HOCRMlp.h:185 / HOCRCnn.h:93 确认）：
                // (Character region, Image, Confidence*) → 返回 Class（HTuple of string），逐字符置信度走 Confidence 出参
                const HalconCpp::HTuple htClass = bCnn ? m_cnn.DoOcrMultiClassCnn(regionChars, roiImg, &htConfidence)
                                                        : m_mlp.DoOcrMultiClassMlp(regionChars, roiImg, &htConfidence);
                // 20260905 ZJH confidence 取最小值，不是平均——一个字识错就该拉低整体，平均值会把它稀释掉。
                // 拆两套 min：dMinConfAll 含拒识段（ignoreReject=false 用）、dMinConfKept 只算保留下来的真字符
                // （ignoreReject=true 用，默认）——拒识段的置信度本就没有意义，不该拉低"真正识别到的字符"的置信度
                for (Hlong i = 0; i < htClass.Length(); ++i) {
                    const QString strCh = QString::fromUtf8(htClass[i].S().Text());
                    const double dC = htConfidence[i].D();
                    strRaw += strCh;
                    if (i == 0 || dC < dMinConfAll) dMinConfAll = dC;
                    if (strCh.size() == 1 && strCh.at(0) == skRejectChar) {
                        ++nReject;
                    } else {
                        strKept += strCh;
                        if (!bHasKept || dC < dMinConfKept) dMinConfKept = dC;
                        bHasKept = true;
                    }
                }
            }
            dRejectCount = static_cast<double>(nReject);   // 两态：扫了是真实值（含 0），出图分支在外层保持 NaN
            if (m_params.ignoreReject()) {
                dCharCount = static_cast<double>(nChars - nReject);
                strText = strKept;
                // 20260905 ZJH 全部字符都被拒识（或本来就没有字符）时没有"保留下来的字符"可量，confidence 留 NaN——
                // 与「没有数据」同一套两态语义，不是「量出来是 0」
                dConfidence = bHasKept ? dMinConfKept : dNaN;
            } else {
                dCharCount = static_cast<double>(nChars);   // 分割不到字符时真实值是 0，不是 NaN（两态之一）
                strText = strRaw;
                dConfidence = (nChars > 0) ? dMinConfAll : dNaN;
            }
            bCountOk = abi::CheckItem::inRange(dCharCount, m_params.charCountMin(), m_params.charCountMax());
            // 20260906 ZJH Ruling 35：charCount==0（真实的 0，扫了但没有字符，不是出图的 NaN）时"没有字符可谈
            // 置信度"，不适用不是失败——判定交给字符数窗口（countMin=0 是合法配置，如刹车盘这类无字图案；
            // 一维码/二维码的 countMin=0 已经能过，OCR 之前默认 ignoreReject=true 下 confidence 恒为 NaN、
            // inRange 对 NaN 恒 false，导致这条合法配置永远过不了，三个追溯算子行为不一致）。
            // confidence 字段本身仍输出 NaN（不伪造成 0/1），只是不参与这条判定
            bConfOk = (dCharCount == 0.0) ? true : abi::CheckItem::inRange(dConfidence, m_params.confidenceMin(), 1e9);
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
        table.setScalar(ctx.strNode, QStringLiteral("rejectCount"), {dRejectCount});
        QVector<abi::CheckItem> items;
        abi::CheckItem itCount;
        itCount.strName = QStringLiteral("字符数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("charCount"));
        itCount.dValue = dCharCount; itCount.dMin = m_params.charCountMin(); itCount.dMax = m_params.charCountMax(); itCount.bOk = bCountOk;
        items.push_back(itCount);
        // 20260906 ZJH Ruling 35：charCount==0 时不发置信度这条 CheckItem，而不是发一条 dValue=NaN、bOk=true 的——
        // CheckItemRows.cpp 的防御规则 `strVerdict = (bOk && !bMissing) ? OK : NG`（U1-a Task 4 起接手，逻辑与
        // 旧版面板的 `bRowFail = !item.bOk || bNanValue` 等价）对 NaN 值一律标红，若这里带着
        // bOk=true 硬发一条 NaN 值的项，会被面板标红却又跟整体 ok=true 打架，看着自相矛盾。没有字符就没有这一行，
        // 面板只显示字符数与文本比对两项，语义上更准确（置信度本来就无从谈起，不是"有一条不合格的度量"）
        if (dCharCount != 0.0) {
            abi::CheckItem itConf;
            itConf.strName = QStringLiteral("置信度"); itConf.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("confidence"));
            itConf.dValue = dConfidence; itConf.dMin = m_params.confidenceMin(); itConf.dMax = 1e9; itConf.bOk = bConfOk;
            items.push_back(itConf);
        }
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
