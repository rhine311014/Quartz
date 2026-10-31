#include "CaliperTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QVariantList>
#include <cmath>
#include <limits>
#include <string>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260904 ZJH 终审 I2：量测框被基准系推出图外时，判「业务 NG」而不是交给 HALCON 抛异常。
// 终审实测（HALCON 26.05，200×200 图）：矩形中心在图内、哪怕框已经探出图边，measure_pairs 都正常返回 0 对边；
// 中心一旦落到图外（如 (100,400)、(-500,-500)）就抛 #3022 "Wrong size of filter for Gauss"。
// 所以判据只要「中心是否出图」这一条，交给公共助手 abi 侧的 centerOutsideImage。
// 20260913 ZJH A4-T1（Ruling 7b 收口）：这里原先在中心检查之后还算了一遍四角包围盒与 [0,H)×[0,W) 的相交，
// 注释说它「盖住框整个飞走」——那段是**死代码**，可以直接证明：中心检查放行后 dRow ∈ [0,H)，于是
// dR2 = dRow+|ay|+|by| ≥ dRow ≥ 0 恒真（`dR2 < 0` 恒假）、dR1 = dRow−|ay|−|by| ≤ dRow < H 恒真
// （`dR1 >= H` 恒假），列同理，四个比较全假。「框整个飞走但中心还在图内」这种情形不存在
// （矩形必然包含自己的中心）。拟合直线/斑点/浓淡三处早就只留中心检查并写明了这条推导，卡尺这份是最后一处。
// 20261031 ZJH 画一条边的标记：过边点、垂直于量测方向、全长 2×len2 的短线，颜色由调用方按判定给
abi::OverlayItem edgeOverlay(double dRow, double dCol, double dPhi, double dLen2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;  // 20261031 ZJH 折线叠加，颜色按参数
    const double bx = dLen2 * std::sin(dPhi), by = dLen2 * std::cos(dPhi);        // 20261031 ZJH 垂直于量测方向的半段（列、行分量）
    it.pts = {QPointF(dCol - bx, dRow - by), QPointF(dCol + bx, dRow + by)};      // 20261031 ZJH 两端点（x 为列、y 为行），横跨整个框宽
    return it;  // 20261031 ZJH 交出这条边标记
}
}
// 20261031 ZJH 声明本节点写进结果表的全部输出字段：名字、显示名、类型、单位与列表的轴
QVector<abi::FieldDesc> CaliperTool::outputFields() const {
    // 20260910 ZJH T2 P1：value 在边对模式是宽度、在单边模式是「边相对框中心的有符号位置」，所以显示名取中性的「量测值」；
    // amplitude 只有单边模式写，count/distances 只有边对模式写——下游（判定、清单、外发）按键名取，取不到的按缺字段处理
    // 20260910 ZJH 终审修复波 Minor：distances 一次量测可能有多对边、bMultiRow=true，nType 应为 QVariantList
    // 才与 texts/types/items 等其它多行字段一致；原先写成 Double 是笔误
    return {field("value", "量测值", QMetaType::Double, "px"), field("edge1Row", "边1行", QMetaType::Double, "px"), field("edge1Col", "边1列", QMetaType::Double, "px"),
            field("edge2Row", "边2行", QMetaType::Double, "px"), field("edge2Col", "边2列", QMetaType::Double, "px"),
            field("amplitude", "边幅值", QMetaType::Double), field("count", "边对数", QMetaType::Int), listField("distances", "全部边对宽度", QMetaType::Double, "px", "pair"),
            // 20260913 ZJH M6b / U-06 调参辅助：三个列表只在「输出幅值曲线」打开时才写，缺省是空表。
            // x 轴口径统一成**剖面下标**——候选位置与剖面用同一套坐标，界面才能把阈值线、剖面曲线、
            // 候选点画在同一张图上；若候选给的是图像坐标，界面还得自己换算一遍，换算口径一分岔就对不齐
            listField("profile", "灰度剖面", QMetaType::Double, "", ""),
            listField("edgePos", "边候选位置", QMetaType::Double, "", ""),
            listField("edgeAmp", "边候选幅值", QMetaType::Double, "", ""),
            // 20261021 ZJH Q16a-P2（设计 R2，MERLIC Measure Row Spacing）：一排等距物的间隙宽与中心距，同轴 gap（比边对少一个）；
            // 拿到两对以上（取对 = 最宽 / 全部）才有，否则空表与 NaN
            listField("gaps", "间隙宽", QMetaType::Double, "px", "gap"),
            listField("pitches", "中心距", QMetaType::Double, "px", "gap"),
            field("pitchMean", "平均节距", QMetaType::Double, "px"), field("pitchMin", "最小节距", QMetaType::Double, "px"),
            field("pitchMax", "最大节距", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 跑一帧卡尺：先把输出清成缺省，再量边、判上下限、写结果与叠加。量不到边是业务 NG（状态 Ok），HALCON 异常才记 Failed
abi::ToolStatus CaliperTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的数值占位
    // 20261031 ZJH 每轮开头先把全部输出写成缺省，早退时下游读不到上一帧的值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先记不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});        // 20261031 ZJH 量测值先记 NaN
    // 20260910 ZJH T2 P1 在场性：count/distances/amplitude 每轮先写成「没量到」的样子再让分支去覆盖。
    // 不先写的话，上一帧或上一次换模式留下的旧值会一直挂在结果表里被下游当成本帧的数——这类串帧最难查
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("distances"), {});  // 20261031 ZJH 全部边对宽度清空
    // 20260913 ZJH U-06 三个列表同样预写成空表：关掉这个开关时下游读到的就是"没有"，
    // 而不是上一帧调参时留下的那一条曲线
    for (const char* szKey : {"profile", "edgePos", "edgeAmp"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {dNaN});  // 20261031 ZJH 单边幅值先记 NaN
    // 20260910 ZJH 修复轮 1 在场性对称：四个边坐标也一起预写 NaN。原来它们只在量到边时才写，于是
    // 「边对模式量到 → 切单边模式（不写 edge2*）」或「上一帧量到、这一帧量不到」时，旧坐标会一直留在
    // 结果表里被下游当成本帧的边——比 value 残留更隐蔽，因为 value/ok 看着都对，只有边坐标是上一帧的
    table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {dNaN});
    // 20261031 ZJH 第二条边的行列也先记 NaN
    table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {dNaN});
    // 20261021 ZJH Q16a-P2：行间距每轮开头同样预写成「没有」（空表 / NaN），不留上一帧的节距
    table.setScalar(ctx.strNode, QStringLiteral("gaps"), {});
    table.setScalar(ctx.strNode, QStringLiteral("pitches"), {});  // 20261031 ZJH 中心距清空
    // 20261031 ZJH 平均 / 最小 / 最大节距先记 NaN
    for (const char* szKey : {"pitchMean", "pitchMin", "pitchMax"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    const bool bPos = m_params.mode() == QStringLiteral("pos");   // 20260910 ZJH 单边找位（measure_pos）还是边对量宽（measure_pairs）
    // 20261031 ZJH 表里没有输入图：接线错误，报 BadInput 并点名是哪个键
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("CaliperTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全包在里面，异常转成 Failed
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取本帧输入图
        const Rect2 roi = m_params.roi();  // 20261031 ZJH 参考图坐标下的量测矩形
        // 20260903 ZJH ROI 定义在参考图坐标：中心经基准系变换，方向角加上基准系旋转
        // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
        // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
        // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dRow = ptBase.dRow;  // 20261031 ZJH 本帧量测框中心行
        const double dCol = ptBase.dCol;  // 20261031 ZJH 本帧量测框中心列
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 方向角加上基准系的旋转
        // 20260912 ZJH A1-T4：量测框的两个半长也要跟着基准系的**尺度**走。此前只有中心过了基准系
        //（transformBasePoint 套的是整个矩阵，含尺度，所以中心一直是对的）、方向角加了基准系旋转，
        // 半长原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
        // 零件大了一圈而量测框还是原来那么大，边可能整个落到框外，现场看到的是「定位明明对着，却量不到边」。
        // lengthScaleOfBase 传的是**参考图坐标里的** roi.dPhi（不是上面已经加过基准系旋转的 dPhi）：
        // 助手要的是「参考系里这两个方向」，旋转由它内部的矩阵自己带。刚体基准系下两个倍数恒为 1，
        // 既有的纯平移/纯旋转方案一个数都不变（判据见 TestBaseTransform.cpp 的 A1 用例第 ① 段）
        const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dLen1 = roi.dLen1 * scBase.dAlongLen1;  // 20261031 ZJH 沿量测方向的半长按基准系尺度缩放
        const double dLen2 = roi.dLen2 * scBase.dAlongLen2;  // 20261031 ZJH 垂直方向的半长同样缩放
        // 20260904 ZJH 终审 I2：量测框先做出图预检。零件缺失、来料偏位、形状匹配定位到别处，都会让变换后的框飞出图外——
        // 这是**正常业务情形**，不是设备故障。原来这条路径直接撞进 HALCON 的 #3022，被下面的 catch 记成 Failed：
        // 现场看到的是一串英文错误码而不是「框超出图像」，S1-b 的 RailBar 会画成故障色而不是 NG 色，notOk 统计也串味。
        // 预检不成立时按业务 NG 走：value=NaN、ok=false、状态 Ok，并**照常画出量测框**——现场一眼看得见框飞哪去了
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const bool bOutside = centerOutsideImage(dRow, dCol, dWidth, dHeight);  // 20261031 ZJH 中心出图即框被推出图外，按业务 NG 走
        QVector<abi::OverlayItem> ov{rectOverlay(dRow, dCol, dPhi, dLen1, dLen2)};  // 20261031 ZJH 叠加先放量测框本身，出图时也照画
        // 20260910 ZJH r1/c1/a1 两个模式共用（单边＝那条边，边对＝第一条边）；r2/c2/a2/intra/inter 只有边对模式写，
        // posDist 是 measure_pos 的 Distance 出参（相邻边间距），本算子不用它，但 HALCON 要求给个接收处
        HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter, posDist;
        double dValue = dNaN;                        // 20261031 ZJH 本帧量测值，没量到保持 NaN
        double dPitchMin = dNaN, dPitchMax = dNaN;   // 20261021 ZJH Q16a-P2：节距最小 / 最大（不足两对 NaN）
        Hlong nPick = -1;  // 20261031 ZJH 选中的边或边对的下标，-1 = 没量到
        if (!bOutside) {   // 20261031 ZJH 框中心在图内才量，出图时跳过量测直接判 NG
            // 20260910 ZJH T2 P1：插值档位改成参数（原来写死 nearest_neighbor）。量测框一带旋转角，取样点就落在
            // 像素之间，最近邻会把亚像素信息抹平；bilinear/bicubic 更准但更慢，交给现场按精度需求选
            // 20260912 ZJH A2-T2：句柄**缓存复用**，只在框的形状/图幅/插值档变了时才重建；中心随基准系
            // 每帧漂移这一维交给 translate_measure。耗时对比见 CaliperTool.h 的表——换成双线性之后
            // 建句柄要 65 μs 而量测本身只要 6 μs，不复用的话 A2-T3 换缺省值等于把节拍拖慢一个数量级。
            // translate_measure 的边界行为已由官方文档确认（translate_measure.html）：
            //「若平移后的量测对象仍完整落在图像内就高效平移，**否则按建句柄时的参数在新参考点重新生成**」，
            // 也就是说探出图边时它自己会退化成重建，不会抛异常，我们不需要为此另写分支。
            const QString strInterpQ = m_params.interpolation();
            const Hlong nImgW = img.Width(), nImgH = img.Height();  // 20261031 ZJH 图幅，句柄按它裁边界
            // 20261031 ZJH 能复用 = 已建好且框形状、图幅、插值档逐位相同（中心不比）
            const bool bShapeSame = m_cache.bReady && m_cache.dPhi == dPhi && m_cache.dLen1 == dLen1 && m_cache.dLen2 == dLen2
                                    && m_cache.nWidth == nImgW && m_cache.nHeight == nImgH && m_cache.strInterp == strInterpQ;
            if (!bShapeSame) {  // 20261031 ZJH 有一项变了：按当前几何重建句柄
                const std::string strInterp = strInterpQ.toStdString();  // 20261031 ZJH HALCON 要 C 字符串
                // 20261031 ZJH 即 gen_measure_rectangle2：按框中心、角度、两个半长、图幅与插值档建句柄
                m_measure = HalconCpp::HMeasure(dRow, dCol, dPhi, dLen1, dLen2, nImgW, nImgH, strInterp.c_str());
                m_cache.bReady = true;  // 20261031 ZJH 记下缓存已就绪
                m_cache.dPhi = dPhi; m_cache.dLen1 = dLen1; m_cache.dLen2 = dLen2;  // 20261031 ZJH 记下框形状
                m_cache.dRow = dRow; m_cache.dCol = dCol;  // 20261031 ZJH 记下句柄当前的参考点
                m_cache.nWidth = nImgW; m_cache.nHeight = nImgH;                    // 20261031 ZJH 记下图幅
                m_cache.strInterp = strInterpQ;            // 20261031 ZJH 记下插值档
            } else if (m_cache.dRow != dRow || m_cache.dCol != dCol) {              // 20261031 ZJH 形状没变、只是中心挪了：平移句柄即可
                m_measure.TranslateMeasure(dRow, dCol);    // 20261031 ZJH translate_measure：句柄平移到新中心
                m_cache.dRow = dRow; m_cache.dCol = dCol;  // 20261031 ZJH 记下新的参考点
            }
            // 20260912 ZJH A2-T2：下面沿用 measure 这个名字指向缓存的句柄，避免把同一段量测代码改两遍；
            // HMeasure 是引用计数句柄，这里是**引用**不是拷贝像素，代价可忽略
            const HalconCpp::HMeasure& measure = m_measure;
            const std::string strTransition = m_params.transition().toStdString();  // 20261031 ZJH 边极性，转成 HALCON 要的 C 字符串
            if (bPos) {  // 20261031 ZJH 单边找位模式
                // 20260910 ZJH 单边找位：只有「一条边」，量的是它相对量测框中心的有符号位置。
                // 「最强」HALCON 的 Select 里没有这一档，所以先用 all 把全部边取回来，再按 |Amplitude| 自己挑
                const bool bStrongest = m_params.edgeSelect() == QStringLiteral("strongest");
                // 20261031 ZJH 传给 HALCON 的 Select：最强档先取全部，其余照参数取首边或末边
                const char* szSelect = bStrongest ? "all" : (m_params.edgeSelect() == QStringLiteral("last") ? "last" : "first");
                // 20261031 ZJH measure_pos：沿量测方向找边，出边点行列、幅值与相邻边间距
                measure.MeasurePos(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &posDist);
                if (a1.Length() > 0) {  // 20261031 ZJH 至少找到一条边
                    nPick = 0;          // 20261031 ZJH 先取第一条（首边 / 末边档 HALCON 只回一条）
                    // 20260910 ZJH 严格大于：并列时保留先出现的那条（HALCON 沿量测方向出边，先出现＝更靠近框起点）
                    if (bStrongest) { for (Hlong i = 1; i < a1.Length(); ++i) if (std::abs(a1[i].D()) > std::abs(a1[nPick].D())) nPick = i; }
                    // 20260910 ZJH 有符号位置：把「框中心→边」这个向量投影到量测方向（dPhi 已含基准系旋转）。
                    // 正号＝沿量测方向在框中心之后，负号＝之前；只取投影而不取欧氏距离，才分得出前后、才好设上下限。
                    // 20260913 ZJH M6b 修复：行分量的符号原来写成 `+sin`，**反了**。
                    // rect2 的主轴方向是 (−sinφ, cosφ)——gen_rectangle2 的角点就是这么算的，扫描也从
                    // t=−Length1 走到 +Length1——所以投影是 Δcol·cosφ **−** Δrow·sinφ。
                    // 为什么一直没被照出来：既有的有符号用例只有一条，用的是 φ=0 的水平框，那时 sinφ=0、
                    // 行分量根本不参与，两种写法给出完全相同的数。写卡尺阵列（A-15）推导量测方向时才发现。
                    // 回归保护见 TestCaliper.cpp「单边找位在带角度的框上符号正确」那条用例（φ=90°，行分量是全部）
                    dValue = (c1[nPick].D() - dCol) * std::cos(dPhi) - (r1[nPick].D() - dRow) * std::sin(dPhi);
                }
            } else {  // 20261031 ZJH 边对量宽模式
                // 20261031 ZJH 传给 HALCON 的 Select：首对 / 末对照传，最宽与全部都取回全部边对
                const char* szSelect = m_params.pairSelect() == QStringLiteral("first") ? "first" : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
                // 20261031 ZJH measure_pairs：出每对两条边的行列与幅值、对内宽度 intra、相邻对间隙 inter
                measure.MeasurePairs(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
                // 20260910 ZJH T2 P1 全部边对输出：value 只报选中的那一对，count/distances 把 HALCON 原样返回的
                // 全部边对交出去（顺序即 HALCON 顺序，沿量测方向）。栅格/齿距这类「一次量一排」的活靠它，不必开 N 个卡尺
                QVariantList lstDistances;
                for (Hlong i = 0; i < intra.Length(); ++i) lstDistances.push_back(intra[i].D());  // 20261031 ZJH 全部边对的宽度原样收集
                // 20261031 ZJH 边对数写进结果表
                table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(intra.Length())});
                table.setScalar(ctx.strNode, QStringLiteral("distances"), lstDistances);          // 20261031 ZJH 全部边对宽度写进结果表
                if (intra.Length() > 0) {  // 20261031 ZJH 至少量到一对边
                    nPick = 0;             // 20261031 ZJH 先选第一对（首对 / 末对档只回一对）
                    if (m_params.pairSelect() == QStringLiteral("widest")) { for (Hlong i = 1; i < intra.Length(); ++i) if (intra[i].D() > intra[nPick].D()) nPick = i; }   // 20260903 ZJH 「最宽」HALCON 没有，从 all 里挑
                    dValue = intra[nPick].D();  // 20261031 ZJH 量测值 = 选中那一对的宽度
                    if (m_params.pairSelect() == QStringLiteral("all")) {   // 20261021 ZJH Q16a-P2（取舍 A-d）：「全部」的量测值 = 全部宽度的均值（边坐标仍报第一对）
                        double dSum = 0.0;      // 20261031 ZJH 全部宽度之和
                        for (Hlong i = 0; i < intra.Length(); ++i) dSum += intra[i].D();  // 20261031 ZJH 累加每一对的宽度
                        dValue = dSum / static_cast<double>(intra.Length());              // 20261031 ZJH 取均值作量测值
                    }
                }
                // 20261021 ZJH Q16a-P2（设计 R2）：两对以上出行间距——间隙宽 = HALCON 的 InterDistance（第 i 对第二条边到第 i+1 对第一条边），
                // 中心距 = 相邻两对中点沿量测方向的投影差（与单边找位同一条投影公式：Δcol·cosφ − Δrow·sinφ）
                if (intra.Length() >= 2) {
                    QVariantList lstGaps, lstPitches;   // 20261021 ZJH 同轴 gap，比边对少一个
                    double dSum = 0.0;                  // 20261021 ZJH 节距之和（求均值）
                    for (Hlong i = 0; i + 1 < intra.Length(); ++i) {               // 20261031 ZJH 逐个相邻对：第 i 对与第 i+1 对
                        if (i < inter.Length()) lstGaps.push_back(inter[i].D());   // 20261021 ZJH HALCON 给的就是 N−1 个
                        const double dRowA = 0.5 * (r1[i].D() + r2[i].D()), dColA = 0.5 * (c1[i].D() + c2[i].D());           // 20261021 ZJH 第 i 对中点
                        const double dRowB = 0.5 * (r1[i + 1].D() + r2[i + 1].D()), dColB = 0.5 * (c1[i + 1].D() + c2[i + 1].D());   // 20261021 ZJH 第 i+1 对中点
                        const double dPitch = (dColB - dColA) * std::cos(dPhi) - (dRowB - dRowA) * std::sin(dPhi);   // 20261021 ZJH 沿量测方向（HALCON 按量测方向出对，为正）
                        lstPitches.push_back(dPitch);  // 20261031 ZJH 收进中心距列表
                        dSum += dPitch;                // 20261031 ZJH 累加，后面求均值
                        dPitchMin = std::isnan(dPitchMin) ? dPitch : std::min(dPitchMin, dPitch);                    // 20261031 ZJH 更新最小节距，第一个直接取
                        dPitchMax = std::isnan(dPitchMax) ? dPitch : std::max(dPitchMax, dPitch);                    // 20261031 ZJH 更新最大节距，第一个直接取
                    }
                    table.setScalar(ctx.strNode, QStringLiteral("gaps"), lstGaps);  // 20261031 ZJH 间隙宽写进结果表
                    table.setScalar(ctx.strNode, QStringLiteral("pitches"), lstPitches);  // 20261031 ZJH 中心距写进结果表
                    // 20261031 ZJH 平均节距 = 节距之和除以个数
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMean"), {dSum / static_cast<double>(lstPitches.size())});
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMin"), {dPitchMin});  // 20261031 ZJH 最小节距
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMax"), {dPitchMax});  // 20261031 ZJH 最大节距
                }
            }
            // 20260913 ZJH M6b / U-06 调参辅助：灰度剖面 + 全部边候选。只在开关打开时算——
            // measure_projection 要把整个量测框重采样一遍（与一次量测同量级的开销），
            // 候选列表还要再跑一次 measure_pos，产线上白花这份钱没有意义
            if (m_params.outputProfile()) {
                const HalconCpp::HTuple htProfile = measure.MeasureProjection(img);  // 20261031 ZJH measure_projection：沿量测方向的灰度剖面
                const Hlong nProf = htProfile.Length();  // 20261031 ZJH 剖面采样数
                QVariantList lstProfile;                 // 20261031 ZJH 剖面搬成列表进结果表
                lstProfile.reserve(static_cast<int>(nProf));  // 20261031 ZJH 预留容量，免得逐个扩容
                for (Hlong i = 0; i < nProf; ++i) lstProfile.push_back(htProfile[i].D());  // 20261031 ZJH 逐点搬过去
                table.setScalar(ctx.strNode, QStringLiteral("profile"), lstProfile);       // 20261031 ZJH 写进结果表
                // 候选按**极低阈值**取（1.0，不是用户设的 threshold）：界面拖阈值线时靠这张全量表
                // 即时重画，不必每拖一格重跑算子。极性也固定用 all——阈值线两侧都要看得见
                HalconCpp::HTuple pr, pc, pa, pd;
                // 20261031 ZJH 同一句柄再跑一次 measure_pos：阈值 1.0、两种极性、全部边
                measure.MeasurePos(img, m_params.sigma(), 1.0, "all", "all", &pr, &pc, &pa, &pd);
                QVariantList lstPos, lstAmp;  // 20261031 ZJH 候选位置（剖面下标）与幅值
                lstPos.reserve(static_cast<int>(pa.Length()));  // 20261031 ZJH 按候选个数预留，免得边加边扩容
                lstAmp.reserve(static_cast<int>(pa.Length()));  // 20261031 ZJH 幅值列表同样按候选个数预留
                // 位置换算成**剖面下标**，与曲线共用一套 x 轴。做法与量测方向的投影同一条公式：
                // t = Δcol·cosφ − Δrow·sinφ ∈ [−Length1, +Length1]，再线性映到 [0, N−1]。
                // 用 N−1 而不是 N 做分母，是因为剖面的首末两个采样正好落在框的两端，
                // 不必去猜 HALCON 究竟取了 2·Length1 个还是 2·Length1+1 个采样
                const double dSpan = (nProf > 1) ? (2.0 * dLen1) : 0.0;
                for (Hlong i = 0; i < pa.Length(); ++i) {  // 20261031 ZJH 逐个边候选
                    // 20261031 ZJH 边点相对框中心沿量测方向的有符号位置
                    const double t = (pc[i].D() - dCol) * std::cos(dPhi) - (pr[i].D() - dRow) * std::sin(dPhi);
                    // 20261031 ZJH 映到剖面下标，剖面不足两个采样时一律记 0
                    lstPos.push_back(dSpan > 0.0 ? (t + dLen1) / dSpan * static_cast<double>(nProf - 1) : 0.0);
                    lstAmp.push_back(pa[i].D());           // 20261031 ZJH 幅值带符号原样收
                }
                table.setScalar(ctx.strNode, QStringLiteral("edgePos"), lstPos);  // 20261031 ZJH 候选位置写进结果表
                table.setScalar(ctx.strNode, QStringLiteral("edgeAmp"), lstAmp);  // 20261031 ZJH 候选幅值写进结果表
            }
        }
        const bool bValueOk = abi::CheckItem::inRange(dValue, m_params.min(), m_params.max());   // 20261021 ZJH 量测值那一项
        // 20261021 ZJH Q16a-P2（取舍 A-c）：节距两项——没有节距（不足两对）时缺省范围判过、设了范围才判不过
        const bool bLowOk = std::isnan(dPitchMin) ? m_params.pitchMinMin() <= -1e9 : dPitchMin >= m_params.pitchMinMin();
        // 20261031 ZJH 最大节距一侧，口径与下限一侧相同
        const bool bHighOk = std::isnan(dPitchMax) ? m_params.pitchMaxMax() >= 1e9 : dPitchMax <= m_params.pitchMaxMax();
        // 20261021 ZJH Q16a 评审 A-A12 / B-M3：首对 / 末对只拿一对、没有节距，节距两个参数在这两档藏起来了——藏起来就不判
        //   （原先照样判：在「全部」档设了节距限再切「首对」，每帧 NG、参数却看不见）
        const bool bPitchJudged = !bPos && (m_params.pairSelect() == QStringLiteral("widest") || m_params.pairSelect() == QStringLiteral("all"));
        const bool bOk = bValueOk && (!bPitchJudged || (bLowOk && bHighOk));   // 20261021 ZJH 单边模式、首对 / 末对没有节距
        if (nPick >= 0) {  // 20261031 ZJH 量到了边或边对：写边坐标、画边标记
            const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 边标记按判定上色
            // 20261031 ZJH 第一条边（单边模式就是那条边）的行列
            table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {r1[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {c1[nPick].D()});
            ov.push_back(edgeOverlay(r1[nPick].D(), c1[nPick].D(), dPhi, dLen2, color));          // 20261031 ZJH 画第一条边
            if (bPos) {  // 20261031 ZJH 单边模式
                // 20260910 ZJH 单边模式只有一条边：写它的幅值，edge2* 一个字都不写（写了下游会以为还有第二条边）。
                // 幅值带符号——正＝暗到亮，负＝亮到暗，现场据此确认量到的是不是自己想要的那条边
                table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {a1[nPick].D()});
            } else {  // 20261031 ZJH 边对模式：再写第二条边
                // 20261031 ZJH 第二条边的行列
                table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {r2[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {c2[nPick].D()});
                ov.push_back(edgeOverlay(r2[nPick].D(), c2[nPick].D(), dPhi, dLen2, color));  // 20261031 ZJH 画第二条边
                // 20261021 ZJH Q16a 评审 A-A12 / B-M4：「全部」档测的是一排——其余各对的边也画出来（最多 200 对），节距判 NG 时一眼看出是哪两对；
                //「最宽」档照旧只画选中的那一对（老配方的叠加不变）
                if (m_params.pairSelect() == QStringLiteral("all")) {
                    for (Hlong i = 1; i < intra.Length() && i < 200; ++i) {   // 20261021 ZJH 第 0 对上面画过了
                        ov.push_back(edgeOverlay(r1[i].D(), c1[i].D(), dPhi, dLen2, color));  // 20261031 ZJH 第 i 对的第一条边
                        ov.push_back(edgeOverlay(r2[i].D(), c2[i].D(), dPhi, dLen2, color));  // 20261031 ZJH 第 i 对的第二条边
                    }
                }
            }
        } else if (bOutside) {  // 20261031 ZJH 没量到且框出图：报出图
            // 20260904 ZJH 报文点名中心坐标与图幅：现场据此判断是「零件没来」还是「定位跑飞了」，不用再去翻日志里的错误码
            ctx.strError = QCoreApplication::translate("CaliperTool", "量测框超出图像（定位是否失败？）中心 (%1, %2)，图 %3×%4")
                               .arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(static_cast<qlonglong>(img.Width())).arg(static_cast<qlonglong>(img.Height()));
        } else {  // 20261031 ZJH 框在图内却量不到边
            // 20260910 ZJH 报文分模式：单边模式下说「边对」会让现场以为参数配错了模式，白排查一轮
            ctx.strError = bPos ? QCoreApplication::translate("CaliperTool", "量不到边（threshold=%1）").arg(m_params.threshold())
                                : QCoreApplication::translate("CaliperTool", "量不到边对（threshold=%1）").arg(m_params.threshold());
        }
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});  // 20261031 ZJH 量测值写进结果表（没量到是 NaN）
        abi::CheckItem item;  // 20261031 ZJH 量测值那一条检查项
        // 20260910 ZJH 检查项名跟着模式走：单边量的是位置不是宽度，清单/报表上必须一眼看出量的是哪一种
        item.strName = bPos ? QStringLiteral("边位置") : QStringLiteral("宽度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        // 20261031 ZJH 量测值、上下限、单位与这一项的判定
        item.dValue = dValue; item.dMin = m_params.min(); item.dMax = m_params.max(); item.strUnit = QStringLiteral("px"); item.bOk = bValueOk;
        QVector<abi::CheckItem> vecItems{item};   // 20261021 ZJH 检查项
        // 20261021 ZJH Q16a-P2（取舍 A-c）：边对模式且设了节距范围才追加这两条（追加在「宽度」之后）——老配方的检查清单一行不变，
        // 设了的配方行数与顺序也稳定（范围是配方参数）
        if (bPitchJudged && (m_params.pitchMinMin() > -1e9 || m_params.pitchMaxMax() < 1e9)) {
            abi::CheckItem itLow;  // 20261031 ZJH 最小节距那一项
            // 20261031 ZJH 名称与来源字段
            itLow.strName = QStringLiteral("最小节距"); itLow.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("pitchMin"));
            // 20261031 ZJH 只设下限，上限放开
            itLow.dValue = dPitchMin; itLow.dMin = m_params.pitchMinMin(); itLow.dMax = 1e9; itLow.strUnit = QStringLiteral("px"); itLow.bOk = bLowOk;
            abi::CheckItem itHigh;  // 20261031 ZJH 最大节距那一项
            // 20261031 ZJH 名称与来源字段
            itHigh.strName = QStringLiteral("最大节距"); itHigh.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("pitchMax"));
            // 20261031 ZJH 只设上限，下限放开
            itHigh.dValue = dPitchMax; itHigh.dMin = -1e9; itHigh.dMax = m_params.pitchMaxMax(); itHigh.strUnit = QStringLiteral("px"); itHigh.bOk = bHighOk;
            // 20261021 ZJH Q16a 评审 B-M5：不足两对时节距是 NaN——判过（这一侧没设限）也写清是「未判」，免得界面上「红值 + 通过」看不懂
            for (abi::CheckItem* pIt : {&itLow, &itHigh}) {
                if (!std::isnan(pIt->dValue)) continue;  // 20261031 ZJH 有节距的不用补说明
                // 20261031 ZJH 补说明：判过的写「未判」，判不过的写不足两对
                pIt->strNote = pIt->bOk ? QCoreApplication::translate("CaliperTool", "未判：不足两对，没有节距（这一侧没设限）")
                                        : QCoreApplication::translate("CaliperTool", "不足两对，没有节距");
            }
            vecItems << itLow << itHigh;  // 20261031 ZJH 追加在量测值那一项之后
        }
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;   // 20260903 ZJH 量不到是业务结果：ok=false、value=NaN、状态 Ok
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 抛异常：记 Failed
        // 20260912 ZJH A2-T2：句柄状态不明就作废缓存，下一轮重建（与找圆/拟合直线 catch 里
        // `m_bModelReady = false` 同一条纪律）。异常可能恰好发生在 translate_measure 改写句柄的中途，
        // 继续拿它当"形状还是原来那个"来复用是不安全的
        m_cache.bReady = false;
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 状态记故障，原因已写进错误串
    }
}
}
