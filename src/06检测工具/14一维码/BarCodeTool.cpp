#include "BarCodeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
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
// 20260910 ZJH T2 P1：codeTypes 非空时覆盖单选的 codeType，FindBarCode 的 CodeType 参数接 HTuple 多值——
// HBarCode.h 确认重载 (const HImage&, const HTuple& CodeType, HTuple* DecodedDataStrings)；const char* 单值
// 会隐式转成单元素 HTuple，命中同一个重载，所以单选/多选走的是同一条调用路径，不用分支
HalconCpp::HTuple codeTypeTuple(const BarCodeParams& params) {
    const QStringList lstCodeTypes = params.codeTypeList();
    HalconCpp::HTuple ht;
    if (lstCodeTypes.isEmpty()) {
        ht.Append(params.codeType().toStdString().c_str());   // 空清单：沿用原有单选 codeType（含 "auto"）
    } else {
        for (const QString& strType : lstCodeTypes) ht.Append(strType.toStdString().c_str());
    }
    return ht;
}
}
QVector<abi::FieldDesc> BarCodeTool::outputFields() const {
    // 20260910 ZJH T2 P1：types（全部码制）与 texts 按下标一一对应——多码制清单场景下每个候选符号的实际
    // 解码码制可能不同（EAN-13、Code 128 混合出现），单一的 codeType 标量字段不够用，加一个多行列表
    return {field("text", "码文", QMetaType::QString), field("texts", "全部码文", QMetaType::QVariantList, "", true),
            field("codeType", "码制", QMetaType::QString), field("types", "全部码制", QMetaType::QVariantList, "", true), field("count", "个数", QMetaType::Double),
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
    // 20260910 ZJH T2 P1：types 每次 run 开头先置空列表（在场性——字段先存在，跑完覆盖成真值或保持空）
    table.setScalar(ctx.strNode, QStringLiteral("types"), {});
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
        QVariantList lstTypes;                // 20260910 ZJH T2 P1：全部候选的实际解码码制，与 lstTexts 按下标一一对应
        bool bCountOk = false;                // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bTextOk = true;                  // expectText 为空时不参与判定，视为通过
        if (!bOutside) {
            // 20260905 ZJH 句柄只建一次：CreateBarCodeModel 的开销远大于 SetBarCodeParam，参数每轮可能被属性表热改，
            // 所以模型缓存在成员里、参数每轮下发（与 04找圆 的 HMetrologyModel 缓存同一手法）
            if (!m_bModelReady) {
                m_model.CreateBarCodeModel(HalconCpp::HTuple(), HalconCpp::HTuple());
                m_bModelReady = true;
                m_bParamsSent = false;   // 20260912 ZJH A3-T2：新句柄上什么都没设过，这一轮必须把参数全发一遍
            }
            // 20260912 ZJH A3-T2：参数只在**变过**之后才下发。原实现每帧无条件发七个 SetBarCodeParam，
            // 而参数在两帧之间几乎从不变化——每一次都要跨 C++/C 边界并在 HALCON 侧重新校验。
            // 判据不是算摘要而是一个标记位：参数只能经 applyParams / load 改，句柄只在上面那处重建，
            // 三处都把标记清掉，所以「标记为真」精确等价于「当前句柄上已经是这套参数」
            if (!m_bParamsSent) {
                // 20260905 ZJH HALCON 偏差（HBarCode.h 确认）：SetBarCodeParam 除通用的 (HTuple,HTuple) 名值对重载外，
                // 数值标量只有 (const char*, double) 一个重载，没有单独的 Hlong 重载——brief 建议的 static_cast<Hlong> 会先转
                // 成 Hlong 再隐式转回 double，多绕一圈；'timeout'（ms）与 'element_size_min' 都直接走这个 double 重载
                // 20260912 ZJH A1-T2：element_size_min / element_size_max 必须**同一次调用**下发（HBarCode.h:235 的
                // (HTuple,HTuple) 名值对重载）。官方文档 set_bar_code_param.html 的 Attention 段原文：「the consistency
                // of the parameters 'element_size_min' and 'element_size_max' is verified. Both parameters should be
                // set in the same call.」分两次写时，先写进去的新 min 要跟**还停在旧值**的 max 凑一对：把区间整体
                // 上移（例如缺省 [1.5, 8] → [10, 20]，这一对本身完全合法）时中间那一瞬就是 min=10 > max=8，HALCON
                // 当场抛异常、整个节点记 Failed（故障色）。参数层的 min ≤ max 跨键校验挡不住它——那校验比的是
                // 「新的一对」，这里撞的是「新 min 对旧 max」。RED 实测 run() 返回 Failed，见 TestBarCode.cpp 的 A1 用例
                HalconCpp::HTuple htElemNames, htElemValues;
                htElemNames.Append("element_size_min");
                htElemValues.Append(m_params.elementSizeMin());
                htElemNames.Append("element_size_max");
                htElemValues.Append(m_params.elementSizeMax());
                m_model.SetBarCodeParam(htElemNames, htElemValues);
                m_model.SetBarCodeParam("timeout", static_cast<double>(m_params.timeoutMs()));
                // 20260910 ZJH T2 P1 的四个解码参数与上面两个同处下发。
                // 20260912 ZJH A3-T2 订正：原注释写「每轮都下发」，那是本次修改之前的行为；现在是「参数变过才发」，
                // 热改仍然即时生效——applyParams 会把 m_bParamsSent 清掉，下一帧就走进这个分支
                m_model.SetBarCodeParam("orientation", m_params.orientation());
                m_model.SetBarCodeParam("orientation_tol", m_params.orientationTol());
                m_model.SetBarCodeParam("meas_thresh", m_params.measThresh());
                // 20260912 ZJH A1-T2：stop_after_result_num 改成**无条件下发**。原来只在 > 0 时下发，理由是
                // 「不猜测字面值 0 在 HALCON 内部如何解释」——这个顾虑现已由官方文档消除：set_bar_code_param.html
                // 原文「Number of successfully decoded bar codes after which the decoding will stop. If this
                // parameter is not set (has a value of 0), all bar code candidates are decoded.」0 本来就是
                // HALCON 自己表示「解全部」的取值，与本项目的哨兵**恰好同义**。
                // 不下发的真实后果：模型句柄缓存在成员里不重建，这一轮没写的键保持上一轮的值——用户把提前停止
                // 从 N 改回「不限」后，模型永久停在 N，现场表现是「明明关掉了提前停止，能读到的码数一直少一个，
                // 重启软件才恢复」。RED 实测改回 0 后 count 仍是 1，见 TestBarCode.cpp 的 A1 用例
                m_model.SetBarCodeParam("stop_after_result_num", static_cast<double>(m_params.stopAfterResultNum()));
                m_bParamsSent = true;   // 20260912 ZJH A3-T2：全部发完才置位；中途抛异常时标记留假，下一轮重发
            }
            const HalconCpp::HRegion reg = roiRegion(p);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            HalconCpp::HTuple htDecoded;
            // 20260905 ZJH HALCON 偏差（HBarCode.h + find_bar_code.html 双重确认）：FindBarCode 的返回值（SymbolRegions）
            // 是 HRegion，不是 HXLDCont——brief 原稿把它写成 HXLDCont 是错的，find_bar_code 算子文档明确 SymbolRegions
            // 的类型是 region，取轮廓要用 HRegion::GetRegionContour（与 BlobTool 处理连通域轮廓同一手法），不是
            // HXLDCont::GetContourXld。DecodedDataStrings 用 HTuple* 出参（不用 HString* 的单值重载）：codeType 一次
            // 可能读出多个码，HString* 那个重载只接受单值结果，多码场景会在运行期报错
            // 20260910 ZJH T2 P1：CodeType 参数改传 codeTypeTuple()——codeTypes 清单非空时是多值 HTuple，
            // 空清单退化成 m_params.codeType() 的单值 HTuple，两种情况都命中 FindBarCode(HTuple,HTuple*) 那个重载
            const HalconCpp::HRegion symbols = m_model.FindBarCode(roiImg, codeTypeTuple(m_params), &htDecoded);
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
                // 20260910 ZJH T2 P1：types 输出——CandidateHandle="all" 一次性取回全部候选的 decoded_types，
                // 候选号从 0 起、顺序与 FindBarCode 输出的 DecodedDataStrings（htDecoded/lstTexts）一致
                // （HALCON get_bar_code_result.html 确认），下标天然与 texts 对应，不用额外拼下标
                const HalconCpp::HTuple htTypesAll = m_model.GetBarCodeResult("all", "decoded_types");
                for (Hlong i = 0; i < htTypesAll.Length(); ++i) lstTypes.push_back(QString::fromUtf8(htTypesAll[i].S().Text()));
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
                // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档里标 real 的出参也可能把恰好整数的值存成 int）。
                // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                // reserve 这一半没有这个前提，是纯收益，予以保留
                const Hlong nPts = htContourRow.Length();
                contour.pts.reserve(static_cast<int>(nPts));
                for (Hlong j = 0; j < nPts; ++j) contour.pts.push_back(QPointF(htContourCol[j].D(), htContourRow[j].D()));
                if (contour.pts.size() >= 2) ov.push_back(contour);
            }
        }
        const bool bOk = bCountOk && bTextOk;
        table.setScalar(ctx.strNode, QStringLiteral("text"), {strText});
        table.setScalar(ctx.strNode, QStringLiteral("texts"), lstTexts);
        table.setScalar(ctx.strNode, QStringLiteral("codeType"), {strCodeType});
        table.setScalar(ctx.strNode, QStringLiteral("types"), lstTypes);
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
        m_bParamsSent = false;   // 20260912 ZJH A3-T2：句柄要重建，参数自然也要重发
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
