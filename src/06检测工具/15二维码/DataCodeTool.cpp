#include "DataCodeTool.h"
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
// 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认，与既有 BlobTool/BarCodeTool 同款）：HomMat2dToAffinePar 实际只有 5 个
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
// circle/rect2 分支，与一维码 BarCodeTool 同款）：基准系带旋转时轴对齐矩形会变成旋转矩形，
// 按 r1c1r2c2 直接生成会画错方向
struct PlacedRoi { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
PlacedRoi placeRoi(const DataCodeRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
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
QVector<abi::FieldDesc> DataCodeTool::outputFields() const {
    return {field("text", "码文", QMetaType::QString), field("texts", "全部码文", QMetaType::QVariantList, "", true),
            field("codeType", "类型", QMetaType::QString), field("count", "个数", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus DataCodeTool::run(abi::ToolContext& ctx) {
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
        // 20260905 ZJH 出图预检在生成区域、建模型之前：ROI 完全在图外时直接判业务 NG，不进 HDataCode2D 调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCount = dNaN;                 // 出图时留 NaN（没扫）；扫了就落成真实个数（含 0）
        QString strText;
        // 20260905 ZJH codeType 没有 auto：符号类型在建模时就定死，不存在「判别出的实际类型」这回事
        // （brief 顶部核实块已对着 get_data_code_2d_results.html 核实：结果名里没有 symbol_type）。
        // 所以此处不像一维码那样区分「扫了/没扫」两条回填路径——不管扫没扫、读没读到，codeType 输出都是参数值本身，
        // 这是正确语义而非退化：出图分支也直接回填，保持字段「本轮用的是哪个符号类型」这个含义不变
        const QString strCodeType = m_params.codeType();
        QVariantList lstTexts;
        bool bCountOk = false;                // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bTextOk = true;                  // expectText 为空时不参与判定，视为通过
        if (!bOutside) {
            // 20260905 ZJH 类型变了必须重建：create_data_code_2d_model 建模时定死类型，运行时 SetDataCode2dParam
            // 换不了（与一维码 HBarCode 的关键差异——HBarCode 的码制在 FindBarCode 调用时临时传，运行时可切）。
            // 不重建的表现是「参数改回去了但就是读不出来」：第二次调用会拿着上一次的模型类型去读现在的图
            if (!m_bModelReady || m_strModelType != m_params.codeType()) {
                m_model.CreateDataCode2dModel(m_params.codeType().toStdString().c_str(), HalconCpp::HTuple(), HalconCpp::HTuple());
                m_strModelType = m_params.codeType();
                m_bModelReady = true;
            }
            // 20260905 ZJH HALCON 偏差（HDataCode2D.h 确认，brief 顶部核实块同款）：SetDataCode2dParam 的 char*
            // 重载是 (const char*, const char*) 字符串对，没有数值重载；'timeout'（毫秒）必须走 HTuple 重载，
            // 直接传 static_cast<Hlong> 给 char* 重载编不过。'default_parameters'/'polarity' 都是字符串取值，走
            // char* 重载即可。default_parameters 必须先下发（set_data_code_2d_param.html 明确：与其它参数一起设置时，
            // 这个参数必须在最前面——它会把模型所有参数复位到该档位的默认值，包括 polarity），再覆盖 polarity
            m_model.SetDataCode2dParam("default_parameters", m_params.preset().toStdString().c_str());
            // 20260905 ZJH 与 brief 示意代码的偏差：brief 给的是 `if (polarity != "any") SetDataCode2dParam(...)`，
            // 即取值为 "any"（本算子 polarity 参数的默认值）时跳过不下发。经查文档：default_parameters 复位后
            // polarity 的隐式默认值按档位而不同——standard 档是 'dark_on_light'、enhanced/maximum 档才是 'any'
            // （set_data_code_2d_param.html 'polarity' 一节："Default: 'dark_on_light' (enhanced: 'any')"）。
            // 若照抄 brief 的跳过逻辑，用户在界面上选好的 "any"（默认识别档 standard 下）会被 default_parameters
            // 复位成 'dark_on_light'、且因为跳过而永远不会被纠正回 'any'——面板显示与实际解码行为不一致，
            // 现场表现是"极性选了不限但深底浅码的符号读不出来"。这里改成无条件下发，保证参数值与实际生效值一致
            m_model.SetDataCode2dParam("polarity", m_params.polarity().toStdString().c_str());
            m_model.SetDataCode2dParam(HalconCpp::HTuple("timeout"), HalconCpp::HTuple(static_cast<Hlong>(m_params.timeoutMs())));
            const HalconCpp::HImage roiImg = img.ReduceDomain(roiRegion(p));
            HalconCpp::HTuple htHandles, htDecoded;
            // 20260905 ZJH HALCON 偏差（HDataCode2D.h + find_data_code_2d.html 双重确认，brief 顶部核实块同款）：
            // FindDataCode2d 的 (HTuple,HTuple,HTuple*,HTuple*) 重载返回 HXLDCont（不是一维码 FindBarCode 的 HRegion）——
            // 文档明确"for every successfully decoded symbol"才返回一条 XLD 轮廓，即 SymbolXLDs 的对象数与
            // DecodedDataStrings 的元素数一一对应，不含解码失败的候选，取轮廓要用 HXLDCont::GetContourXld，
            // 不是 HRegion::GetRegionContour
            //
            // 20260905 ZJH 与 brief 示意代码的实测确认偏差（Step 2 多码 texts 用例暴露）：brief Step 5 给的写法用
            // 空 GenParamName/GenParamValue 调 FindDataCode2d。find_data_code_2d.html「Functionality of the symbol
            // search」一节原文："Without specifying this number [stop_after_result_num] the search stops as soon as
            // one symbol could be decoded."——即默认只找 1 个，不像一维码 find_bar_code 那样默认找全部。照抄 brief
            // 会让本文件的双码用例 count 恒为 1（本机实测：双码拼接图在空参数下确实只读到 1 个，见 TDD RED 记录），
            // 与 brief 自己在 Step 2 里要求的「count==2、texts 长度 2」矛盾，是经文档 + 实测双重确认的 brief 缺陷。
            // 修复：显式传 stop_after_result_num，让搜索不在找到第 1 个后就停。取值特意不跟 countMax 挂钩——
            // countMax 是判定阈值不是搜索预算，若把 stop_after_result_num 设成 countMax，"countMax=1 时 count 仍是
            // 2"这条用例会失真（countMax=1 会让搜索真的提前停在 1 个，个数判定与物理计数就分不清谁在起作用了）。
            // kMaxSearchSymbols 是与判定阈值无关的固定搜索上限，只保证「找全图上的符号」，慢下来的兜底仍是 timeoutMs
            const Hlong kMaxSearchSymbols = 1000;
            const HalconCpp::HTuple htFindParamName("stop_after_result_num");
            const HalconCpp::HTuple htFindParamValue(kMaxSearchSymbols);
            const HalconCpp::HXLDCont symbols = m_model.FindDataCode2d(roiImg, htFindParamName, htFindParamValue, &htHandles, &htDecoded);
            dCount = static_cast<double>(htDecoded.Length());
            for (Hlong i = 0; i < htDecoded.Length(); ++i) lstTexts.push_back(QString::fromUtf8(htDecoded[i].S().Text()));
            strText = lstTexts.isEmpty() ? QString() : lstTexts.front().toString();
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());
            // 20260905 ZJH 叠加每个解码符号的轮廓：颜色跟着「本轮整体判定」走，不按符号单独分色——
            // 通过/不通过是 count/码文比对判定项的事，不是单个符号自己的事（与一维码同一取舍）
            const bool bSymbolOk = bCountOk && bTextOk;
            const Hlong nSymbols = symbols.CountObj();
            for (Hlong i = 0; i < nSymbols; ++i) {
                // 20260905 ZJH HALCON 偏差（HXLDCont.h 确认，与 BlobTool/BarCodeTool 同款）：SelectObj 的单对象重载是
                // Hlong 下标，HALCON 对象数组从 1 起（select_obj 算子文档），循环变量要 i+1
                const HalconCpp::HXLDCont single = symbols.SelectObj(i + 1);
                HalconCpp::HTuple htContourRow, htContourCol;
                single.GetContourXld(&htContourRow, &htContourCol);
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
            // 20260905 ZJH dMin=1.0、dMax=1e9（一维码评审 Ruling 29 修复后的编码，Task 6 沿用）：这里只是「相等与否」
            // 的 0/1 标记，不是真的有上限；dMax=dMin=1 会在面板显示成「1.000 / 1.000–1.000」，看着像精密度量容差区间，
            // 不可读。dMax=1e9 让 CheckItem::unlimited(1e9) 为真，面板对上限显示「—」，整行读作「码文比对 1.000 ≥1 ✓」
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
