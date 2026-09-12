#include "CaliperTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QVariantList>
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
    // 20260903 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260904 ZJH 终审 I2：量测框被基准系推出图外时，是否该判「业务 NG」而不是交给 HALCON 抛异常。
// 终审实测（HALCON 26.05，200×200 图）：矩形中心在图内、哪怕框已经探出图边，measure_pairs 都正常返回 0 对边；
// 中心一旦落到图外（如 (100,400)、(-500,-500)）就抛 #3022 "Wrong size of filter for Gauss"。
// 所以判据是「四角包围盒与图像完全不相交」**或**「中心已经出图」——两条都是确定性的整数/浮点比较，不靠异常：
// 前者盖住「框整个飞走」，后者盖住「框还压着图边但中心出去了」这个 HALCON 真正会抛的形状。
// 二者都不成立时才交给 HALCON，外层 try/catch 仍留着当最后一道网（真出别的异常还是记 Failed）
bool rectOutsideImage(double dRow, double dCol, double dPhi, double dLen1, double dLen2, double dWidth, double dHeight) {
    if (dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth) return true;   // 中心出图：HALCON 必抛
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260904 ZJH 四角与 rectOverlay 同一套几何（长轴沿 phi、短轴垂直），保证「拦下来的框」与「画出来的框」是同一个
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    const double dR1 = dRow - std::abs(ay) - std::abs(by), dR2 = dRow + std::abs(ay) + std::abs(by);
    const double dC1 = dCol - std::abs(ax) - std::abs(bx), dC2 = dCol + std::abs(ax) + std::abs(bx);
    return dR2 < 0.0 || dR1 >= dHeight || dC2 < 0.0 || dC1 >= dWidth;   // 包围盒与 [0,H)×[0,W) 无交集
}
abi::OverlayItem edgeOverlay(double dRow, double dCol, double dPhi, double dLen2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;
    const double bx = dLen2 * std::sin(dPhi), by = dLen2 * std::cos(dPhi);
    it.pts = {QPointF(dCol - bx, dRow - by), QPointF(dCol + bx, dRow + by)};
    return it;
}
}
QVector<abi::FieldDesc> CaliperTool::outputFields() const {
    // 20260910 ZJH T2 P1：value 在边对模式是宽度、在单边模式是「边相对框中心的有符号位置」，所以显示名取中性的「量测值」；
    // amplitude 只有单边模式写，count/distances 只有边对模式写——下游（判定、清单、外发）按键名取，取不到的按缺字段处理
    // 20260910 ZJH 终审修复波 Minor：distances 一次量测可能有多对边、bMultiRow=true，nType 应为 QVariantList
    // 才与 texts/types/items 等其它多行字段一致；原先写成 Double 是笔误
    return {field("value", "量测值", QMetaType::Double, "px"), field("edge1Row", "边1行", QMetaType::Double, "px"), field("edge1Col", "边1列", QMetaType::Double, "px"),
            field("edge2Row", "边2行", QMetaType::Double, "px"), field("edge2Col", "边2列", QMetaType::Double, "px"),
            field("amplitude", "边幅值", QMetaType::Double), field("count", "边对数", QMetaType::Int), field("distances", "全部边对宽度", QMetaType::QVariantList, "px", true),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus CaliperTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    // 20260910 ZJH T2 P1 在场性：count/distances/amplitude 每轮先写成「没量到」的样子再让分支去覆盖。
    // 不先写的话，上一帧或上一次换模式留下的旧值会一直挂在结果表里被下游当成本帧的数——这类串帧最难查
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("distances"), {});
    table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {dNaN});
    // 20260910 ZJH 修复轮 1 在场性对称：四个边坐标也一起预写 NaN。原来它们只在量到边时才写，于是
    // 「边对模式量到 → 切单边模式（不写 edge2*）」或「上一帧量到、这一帧量不到」时，旧坐标会一直留在
    // 结果表里被下游当成本帧的边——比 value 残留更隐蔽，因为 value/ok 看着都对，只有边坐标是上一帧的
    table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {dNaN});
    const bool bPos = m_params.mode() == QStringLiteral("pos");   // 20260910 ZJH 单边找位（measure_pos）还是边对量宽（measure_pairs）
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Rect2 roi = m_params.roi();
        // 20260903 ZJH ROI 定义在参考图坐标：中心经基准系变换，方向角加上基准系旋转
        // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
        // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
        // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dRow = ptBase.dRow;
        const double dCol = ptBase.dCol;
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);
        // 20260912 ZJH A1-T4：量测框的两个半长也要跟着基准系的**尺度**走。此前只有中心过了基准系
        //（transformBasePoint 套的是整个矩阵，含尺度，所以中心一直是对的）、方向角加了基准系旋转，
        // 半长原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
        // 零件大了一圈而量测框还是原来那么大，边可能整个落到框外，现场看到的是「定位明明对着，却量不到边」。
        // lengthScaleOfBase 传的是**参考图坐标里的** roi.dPhi（不是上面已经加过基准系旋转的 dPhi）：
        // 助手要的是「参考系里这两个方向」，旋转由它内部的矩阵自己带。刚体基准系下两个倍数恒为 1，
        // 既有的纯平移/纯旋转方案一个数都不变（判据见 TestBaseTransform.cpp 的 A1 用例第 ① 段）
        const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dLen1 = roi.dLen1 * scBase.dAlongLen1;
        const double dLen2 = roi.dLen2 * scBase.dAlongLen2;
        // 20260904 ZJH 终审 I2：量测框先做出图预检。零件缺失、来料偏位、形状匹配定位到别处，都会让变换后的框飞出图外——
        // 这是**正常业务情形**，不是设备故障。原来这条路径直接撞进 HALCON 的 #3022，被下面的 catch 记成 Failed：
        // 现场看到的是一串英文错误码而不是「框超出图像」，S1-b 的 RailBar 会画成故障色而不是 NG 色，notOk 统计也串味。
        // 预检不成立时按业务 NG 走：value=NaN、ok=false、状态 Ok，并**照常画出量测框**——现场一眼看得见框飞哪去了
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const bool bOutside = rectOutsideImage(dRow, dCol, dPhi, dLen1, dLen2, dWidth, dHeight);
        QVector<abi::OverlayItem> ov{rectOverlay(dRow, dCol, dPhi, dLen1, dLen2)};
        // 20260910 ZJH r1/c1/a1 两个模式共用（单边＝那条边，边对＝第一条边）；r2/c2/a2/intra/inter 只有边对模式写，
        // posDist 是 measure_pos 的 Distance 出参（相邻边间距），本算子不用它，但 HALCON 要求给个接收处
        HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter, posDist;
        double dValue = dNaN;
        Hlong nPick = -1;
        if (!bOutside) {
            // 20260910 ZJH T2 P1：插值档位改成参数（原来写死 nearest_neighbor）。量测框一带旋转角，取样点就落在
            // 像素之间，最近邻会把亚像素信息抹平；bilinear/bicubic 更准但更慢，交给现场按精度需求选
            // 20260912 ZJH A2-T2：句柄**缓存复用**，只在框的形状/图幅/插值档变了时才重建；中心随基准系
            // 每帧漂移这一维交给 translate_measure。耗时对比见 CaliperTool.h 的表——换成双线性之后
            // 建句柄要 65 μs 而量测本身只要 6 μs，不复用的话 A2-T3 换缺省值等于把节拍拖慢一个数量级。
            // translate_measure 的边界行为已由官方文档确认（translate_measure.html）：
            //「若平移后的量测对象仍完整落在图像内就高效平移，**否则按建句柄时的参数在新参考点重新生成**」，
            // 也就是说探出图边时它自己会退化成重建，不会抛异常，我们不需要为此另写分支。
            const QString strInterpQ = m_params.interpolation();
            const Hlong nImgW = img.Width(), nImgH = img.Height();
            const bool bShapeSame = m_cache.bReady && m_cache.dPhi == dPhi && m_cache.dLen1 == dLen1 && m_cache.dLen2 == dLen2
                                    && m_cache.nWidth == nImgW && m_cache.nHeight == nImgH && m_cache.strInterp == strInterpQ;
            if (!bShapeSame) {
                const std::string strInterp = strInterpQ.toStdString();
                m_measure = HalconCpp::HMeasure(dRow, dCol, dPhi, dLen1, dLen2, nImgW, nImgH, strInterp.c_str());
                m_cache.bReady = true;
                m_cache.dPhi = dPhi; m_cache.dLen1 = dLen1; m_cache.dLen2 = dLen2;
                m_cache.dRow = dRow; m_cache.dCol = dCol;
                m_cache.nWidth = nImgW; m_cache.nHeight = nImgH;
                m_cache.strInterp = strInterpQ;
            } else if (m_cache.dRow != dRow || m_cache.dCol != dCol) {
                m_measure.TranslateMeasure(dRow, dCol);
                m_cache.dRow = dRow; m_cache.dCol = dCol;
            }
            // 20260912 ZJH A2-T2：下面沿用 measure 这个名字指向缓存的句柄，避免把同一段量测代码改两遍；
            // HMeasure 是引用计数句柄，这里是**引用**不是拷贝像素，代价可忽略
            const HalconCpp::HMeasure& measure = m_measure;
            const std::string strTransition = m_params.transition().toStdString();
            if (bPos) {
                // 20260910 ZJH 单边找位：只有「一条边」，量的是它相对量测框中心的有符号位置。
                // 「最强」HALCON 的 Select 里没有这一档，所以先用 all 把全部边取回来，再按 |Amplitude| 自己挑
                const bool bStrongest = m_params.edgeSelect() == QStringLiteral("strongest");
                const char* szSelect = bStrongest ? "all" : (m_params.edgeSelect() == QStringLiteral("last") ? "last" : "first");
                measure.MeasurePos(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &posDist);
                if (a1.Length() > 0) {
                    nPick = 0;
                    // 20260910 ZJH 严格大于：并列时保留先出现的那条（HALCON 沿量测方向出边，先出现＝更靠近框起点）
                    if (bStrongest) { for (Hlong i = 1; i < a1.Length(); ++i) if (std::abs(a1[i].D()) > std::abs(a1[nPick].D())) nPick = i; }
                    // 20260910 ZJH 有符号位置：把「框中心→边」这个向量投影到量测方向（dPhi 已含基准系旋转）。
                    // 正号＝沿量测方向在框中心之后，负号＝之前；只取投影而不取欧氏距离，才分得出前后、才好设上下限
                    dValue = (c1[nPick].D() - dCol) * std::cos(dPhi) + (r1[nPick].D() - dRow) * std::sin(dPhi);
                }
            } else {
                const char* szSelect = m_params.pairSelect() == QStringLiteral("first") ? "first" : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
                measure.MeasurePairs(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
                // 20260910 ZJH T2 P1 全部边对输出：value 只报选中的那一对，count/distances 把 HALCON 原样返回的
                // 全部边对交出去（顺序即 HALCON 顺序，沿量测方向）。栅格/齿距这类「一次量一排」的活靠它，不必开 N 个卡尺
                QVariantList lstDistances;
                for (Hlong i = 0; i < intra.Length(); ++i) lstDistances.push_back(intra[i].D());
                table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(intra.Length())});
                table.setScalar(ctx.strNode, QStringLiteral("distances"), lstDistances);
                if (intra.Length() > 0) {
                    nPick = 0;
                    if (m_params.pairSelect() == QStringLiteral("widest")) { for (Hlong i = 1; i < intra.Length(); ++i) if (intra[i].D() > intra[nPick].D()) nPick = i; }   // 20260903 ZJH 「最宽」HALCON 没有，从 all 里挑
                    dValue = intra[nPick].D();
                }
            }
        }
        const bool bOk = abi::CheckItem::inRange(dValue, m_params.min(), m_params.max());
        if (nPick >= 0) {
            const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {r1[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {c1[nPick].D()});
            ov.push_back(edgeOverlay(r1[nPick].D(), c1[nPick].D(), dPhi, dLen2, color));
            if (bPos) {
                // 20260910 ZJH 单边模式只有一条边：写它的幅值，edge2* 一个字都不写（写了下游会以为还有第二条边）。
                // 幅值带符号——正＝暗到亮，负＝亮到暗，现场据此确认量到的是不是自己想要的那条边
                table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {a1[nPick].D()});
            } else {
                table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {r2[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {c2[nPick].D()});
                ov.push_back(edgeOverlay(r2[nPick].D(), c2[nPick].D(), dPhi, dLen2, color));
            }
        } else if (bOutside) {
            // 20260904 ZJH 报文点名中心坐标与图幅：现场据此判断是「零件没来」还是「定位跑飞了」，不用再去翻日志里的错误码
            ctx.strError = QStringLiteral("量测框超出图像（定位是否失败？）中心 (%1, %2)，图 %3×%4")
                               .arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(static_cast<qlonglong>(img.Width())).arg(static_cast<qlonglong>(img.Height()));
        } else {
            // 20260910 ZJH 报文分模式：单边模式下说「边对」会让现场以为参数配错了模式，白排查一轮
            ctx.strError = bPos ? QStringLiteral("量不到边（threshold=%1）").arg(m_params.threshold())
                                : QStringLiteral("量不到边对（threshold=%1）").arg(m_params.threshold());
        }
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
        abi::CheckItem item;
        // 20260910 ZJH 检查项名跟着模式走：单边量的是位置不是宽度，清单/报表上必须一眼看出量的是哪一种
        item.strName = bPos ? QStringLiteral("边位置") : QStringLiteral("宽度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        item.dValue = dValue; item.dMin = m_params.min(); item.dMax = m_params.max(); item.strUnit = QStringLiteral("px"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;   // 20260903 ZJH 量不到是业务结果：ok=false、value=NaN、状态 Ok
    } catch (HalconCpp::HException& e) {
        // 20260912 ZJH A2-T2：句柄状态不明就作废缓存，下一轮重建（与找圆/拟合直线 catch 里
        // `m_bModelReady = false` 同一条纪律）。异常可能恰好发生在 translate_measure 改写句柄的中途，
        // 继续拿它当"形状还是原来那个"来复用是不安全的
        m_cache.bReady = false;
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
