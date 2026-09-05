#include "BarCodeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260905 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认，与既有 BlobTool/FindCircleTool 同款）：HomMat2dToAffinePar 实际只有 5 个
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
// 20260905 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位），判业务 NG 而不是让 HALCON 抛异常记 Failed。
// 判据只有「中心是否出图」，理由见 C3 定稿注释（矩形必含自身中心，中心在图内已蕴含 ROI 与图必有交集）
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
// 20260905 ZJH rect1 折成「中心 + 方向 + 两个半长」再过基准系（C4 placeRoi 的 else 分支，去掉了本任务用不到的
// circle/rect2 分支）：基准系带旋转时轴对齐矩形会变成旋转矩形，按 r1c1r2c2 直接生成会画错方向
struct PlacedRoi { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
PlacedRoi placeRoi(const BarCodeRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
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
QVector<abi::FieldDesc> BarCodeTool::outputFields() const {
    return {field("text", "码文", QMetaType::QString), field("texts", "全部码文", QMetaType::QVariantList, "", true),
            field("codeType", "码制", QMetaType::QString), field("count", "个数", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus BarCodeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("text"), {QString()});
    table.setScalar(ctx.strNode, QStringLiteral("texts"), {});
    table.setScalar(ctx.strNode, QStringLiteral("codeType"), {QString()});
    // 20260905 ZJH count 的语义不是「有没有数据」而是「个数」：读不到码时真实值是 0，不是 NaN；
    // 只有 ROI 出图（根本没扫）时才是 NaN。此处先置 NaN 是「还没跑」的初值，跑完后按分支落成 0 或 NaN
    table.setScalar(ctx.strNode, QStringLiteral("count"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260905 ZJH 出图预检在生成区域、建模型之前：ROI 完全在图外时直接判业务 NG，不进 HBarCode 调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCount = dNaN;                 // 出图时留 NaN（没扫）；扫了就落成真实个数（含 0）
        QString strText;
        // 20260906 ZJH Minor 1：codeType 默认回填参数值（auto 时就是字面的 "auto"）——修复前只在
        // 「扫了但没读到码」这半条路径回填（见下面 dCount<1.0 分支），出图（bOutside，根本没扫）分支原来
        // 落空串，与 DataCodeTool.cpp:95 的口径（该行本就是"不管扫没扫、读没读到都回填参数值"）不一致，
        // BarCodeTool 自己的注释也写着"没读到码时回填参数值"却漏了出图这一半。声明时就填好默认值，
        // 出图分支不进 if(!bOutside) 那段逻辑，自然保留这个默认值，两个算子口径统一
        QString strCodeType = m_params.codeType();
        QVariantList lstTexts;
        bool bCountOk = false;                // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bTextOk = true;                  // expectText 为空时不参与判定，视为通过
        if (!bOutside) {
            // 20260905 ZJH 句柄只建一次：CreateBarCodeModel 的开销远大于 SetBarCodeParam，参数每轮可能被属性表热改，
            // 所以模型缓存在成员里、参数每轮下发（与 04找圆 的 HMetrologyModel 缓存同一手法）
            if (!m_bModelReady) {
                m_model.CreateBarCodeModel(HalconCpp::HTuple(), HalconCpp::HTuple());
                m_bModelReady = true;
            }
            // 20260905 ZJH HALCON 偏差（HBarCode.h 确认）：SetBarCodeParam 除通用的 (HTuple,HTuple) 名值对重载外，
            // 数值标量只有 (const char*, double) 一个重载，没有单独的 Hlong 重载——brief 建议的 static_cast<Hlong> 会先转
            // 成 Hlong 再隐式转回 double，多绕一圈；'timeout'（ms）与 'element_size_min' 都直接走这个 double 重载
            m_model.SetBarCodeParam("element_size_min", m_params.elementSizeMin());
            m_model.SetBarCodeParam("timeout", static_cast<double>(m_params.timeoutMs()));
            const HalconCpp::HRegion reg = roiRegion(p);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            HalconCpp::HTuple htDecoded;
            // 20260905 ZJH HALCON 偏差（HBarCode.h + find_bar_code.html 双重确认）：FindBarCode 的返回值（SymbolRegions）
            // 是 HRegion，不是 HXLDCont——brief 原稿把它写成 HXLDCont 是错的，find_bar_code 算子文档明确 SymbolRegions
            // 的类型是 region，取轮廓要用 HRegion::GetRegionContour（与 BlobTool 处理连通域轮廓同一手法），不是
            // HXLDCont::GetContourXld。DecodedDataStrings 用 HTuple* 出参（不用 HString* 的单值重载）：codeType 一次
            // 可能读出多个码，HString* 那个重载只接受单值结果，多码场景会在运行期报错
            const HalconCpp::HRegion symbols = m_model.FindBarCode(roiImg, m_params.codeType().toStdString().c_str(), &htDecoded);
            dCount = static_cast<double>(htDecoded.Length());
            for (Hlong i = 0; i < htDecoded.Length(); ++i) lstTexts.push_back(QString::fromUtf8(htDecoded[i].S().Text()));
            strText = lstTexts.isEmpty() ? QString() : lstTexts.front().toString();
            if (dCount >= 1.0) {
                // 20260905 ZJH codeType=auto 时回填实际码制：get_bar_code_result 的 ResultName 支持 'decoded_types'
                // （HALCON 文档 get_bar_code_result.html 确认，专为 autodiscrimination 场景设计，返回解码结果的实际
                // 码制字符串），比回填参数值（永远是 'auto'，对现场没有信息量）更有用；候选号 0 对应首个解码符号，
                // 与 text 只取首个码文的口径一致
                const HalconCpp::HTuple htTypes = m_model.GetBarCodeResult(HalconCpp::HTuple(static_cast<Hlong>(0)), "decoded_types");
                strCodeType = htTypes.Length() > 0 ? QString::fromUtf8(htTypes[0].S().Text()) : m_params.codeType();
            } else {
                strCodeType = m_params.codeType();   // 没读到码时无「实际码制」可言，回填参数值
            }
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());
            // 20260905 ZJH 叠加每个解码符号的轮廓：颜色跟着「本轮整体判定」走，不按符号单独分色——
            // 通过/不通过是 count/码文比对判定项的事，不是单个符号自己的事
            const bool bSymbolOk = bCountOk && bTextOk;
            const Hlong nSymbols = symbols.CountObj();
            for (Hlong i = 0; i < nSymbols; ++i) {
                // 20260905 ZJH HALCON 偏差（HRegion.h 确认，与 BlobTool 同款）：SelectObj 的单对象重载是 Hlong 下标，
                // HALCON 对象数组从 1 起（select_obj 算子文档），循环变量要 i+1
                const HalconCpp::HRegion single = symbols.SelectObj(i + 1);
                HalconCpp::HTuple htContourRow, htContourCol;
                single.GetRegionContour(&htContourRow, &htContourCol);
                abi::OverlayItem contour; contour.kind = abi::OverlayKind::Polyline; contour.color = bSymbolOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                for (Hlong j = 0; j < htContourRow.Length(); ++j) contour.pts.push_back(QPointF(htContourCol[j].D(), htContourRow[j].D()));
                if (contour.pts.size() >= 2) ov.push_back(contour);
            }
        }
        const bool bOk = bCountOk && bTextOk;
        table.setScalar(ctx.strNode, QStringLiteral("text"), {strText});
        table.setScalar(ctx.strNode, QStringLiteral("texts"), lstTexts);
        table.setScalar(ctx.strNode, QStringLiteral("codeType"), {strCodeType});
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});
        QVector<abi::CheckItem> items;
        abi::CheckItem itCount;
        itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
        items.push_back(itCount);
        // 20260905 ZJH 比对文本只在 expectText 非空时加这一项：留空表示不比对，不该产出一条恒真的判定项占地方
        if (!m_params.expectText().isEmpty()) {
            abi::CheckItem itText;
            itText.strName = QStringLiteral("码文比对"); itText.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20260905 ZJH 修复轮 1（评审 Ruling 29，并入 Minor）：dMin=dMax=1 时面板显示成「1.000 / 1.000–1.000」，
            // 看着像个精密度量的容差区间，不可读——这里只是「相等与否」的 0/1 标记，不是真的有上限。
            // 改成 dMax=1e9（CheckItem::unlimited(1e9) 为真，面板对上限显示「—」），整行读作「码文比对 1.000 ≥1 ✓」
            itText.dValue = bTextOk ? 1.0 : 0.0; itText.dMin = 1.0; itText.dMax = 1e9; itText.bOk = bTextOk;
            items.push_back(itText);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 20260905 ZJH 模型状态不明就重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
