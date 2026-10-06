// 20261005 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（粗定位 / BvRoughLocate），对位 P1-5a 改写为 BV 粗定位的参数类
#include "BvRoughLocateParams.h"
#include "ToolHelpers.h"        // 20261005 ZJH spec() / dbl() / validateParams 的唯一出处
#include <QCoreApplication>     // 20261005 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QVariantMap>

namespace quartz::tools {

namespace {

using T = abi::ParamTier;   // 20261005 ZJH 层级简写
using P = abi::ParamType;   // 20261005 ZJH 类型简写

// 20261005 ZJH 整数规格的构造糖（spec() 之上补量程与提示）
abi::ParamSpec integer(const char* szKey, const char* szLabel, T tier, const char* szGroup, int nDef, int nMin, int nMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, P::Int, nDef);   // 20261005 ZJH 前六项
    s.varMin = nMin;                                                       // 20261005 ZJH 下界
    s.varMax = nMax;                                                       // 20261005 ZJH 上界
    s.strTip = QString::fromUtf8(szTip);                                   // 20261005 ZJH 提示
    return s;                                                              // 20261005 ZJH 交回
}

// 20261005 ZJH 枚举规格的构造糖：值与显示文字一一对应（TestParamSpecInvariants 查长度相等、缺省在表内）
abi::ParamSpec enumeration(const char* szKey, const char* szLabel, T tier, const char* szGroup, const char* szDef,
                           const QStringList& lstValues, const QStringList& lstTexts, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, P::Enum, QString::fromUtf8(szDef));   // 20261005 ZJH 前六项
    for (const QString& v : lstValues) s.lstEnumValue << v;                // 20261005 ZJH 进方案 JSON 的值
    s.lstEnumText = lstTexts;                                              // 20261005 ZJH 显示文字
    s.strTip = QString::fromUtf8(szTip);                                   // 20261005 ZJH 提示
    return s;                                                              // 20261005 ZJH 交回
}

// 20261005 ZJH 只在依赖键取某些值时才显示（界面的可见性规则；不影响校验与保存）
abi::ParamSpec when(abi::ParamSpec s, const char* szDependKey, const QVariantList& lstShowWhen) {
    s.strDependKey = QLatin1String(szDependKey);   // 20261005 ZJH 依赖键
    s.lstShowWhen = lstShowWhen;                   // 20261005 ZJH 取这些值时显示
    return s;                                      // 20261005 ZJH 交回
}

// 20261005 ZJH 模板级规格（BV 一个 101 工具的全部配置）。缺省 = BV 新建缺省（bv::BvRoughTemplate 的成员初值），两处必须一致——
// 用例「缺省参数 = 缺省模板」钉住它
QVector<abi::ParamSpec> buildTemplateSpecs() {
    QVector<abi::ParamSpec> v;                                             // 20261005 ZJH 输出
    const QVariantList lstRegion{QStringLiteral("region")};                // 20261005 ZJH 只在区域方式显示
    const QVariantList lstGeometry{QStringLiteral("geometry")};            // 20261005 ZJH 只在几何方式显示
    const QVariantList lstFixed{QStringLiteral("fixed")};                  // 20261005 ZJH 只在固定点方式显示
    const QVariantList lstTrue{QStringLiteral("true")};                    // 20261005 ZJH 开关打开时显示
    // ---- 20261007 ZJH P2-4a 工具类型（BV Model.xml 的 ToolType）：101 只有粗定位；其余在粗定位每个候选之后多跑一段卡尺精定位 ----
    v.push_back(enumeration("toolType", "工具类型", T::Field, "模型", "101",
                            {QStringLiteral("101"), QStringLiteral("102"), QStringLiteral("103"), QStringLiteral("104"), QStringLiteral("105"), QStringLiteral("302")},
                            {QStringLiteral("101 基础粗定位"), QStringLiteral("102 线定位"), QStringLiteral("103 角定位"), QStringLiteral("104 圆定位"),
                             QStringLiteral("105 矩形定位"), QStringLiteral("302 角圆组合定位")},
                            "BV 的定位工具类型。101 = 只有粗定位（主点 = 参考点）；102 找 1 条线（主点 = 线上首末参与点的中点）；103 找 2 条线求交（角点）；"
                            "104 找圆（圆心或直径端点）；105 找 4 条线（11 种角点 / 中点输出，可加检查模板）；302 两线交点 + 找圆。"
                            "精定位的找线 / 找圆参数在「精定位参数」里（一般由 BV 配置导入生成）"));
    // ---- 20261005 ZJH 模型 ----
    v.push_back(enumeration("mode", "粗定位方式", T::Field, "模型", "region",
                            {QStringLiteral("region"), QStringLiteral("geometry"), QStringLiteral("fixed")},
                            {QStringLiteral("区域（灰度相关）"), QStringLiteral("几何（边缘，近似）"), QStringLiteral("固定点")},
                            "BV 101 的三选一。区域 = 归一化灰度相关（现场模板全是它）；几何 = 边缘形状匹配（HALCON 形状模型近似，须现场图回归）；"
                            "固定点 = 不匹配，主点取图像中心或参考点、角度 0、分数 1"));
    abi::ParamSpec ri = spec("refImage", "训练图", T::Field, "模型", P::File, QString());   // 20261005 ZJH BV 的 Model.bmp
    ri.strFileFilter = QStringLiteral("图像文件 (*.bmp *.png *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)");
    ri.strTip = QStringLiteral("整幅训练图（BV 的 Model.bmp）。三种方式都要它：区域 / 几何从它建模，固定点按它确认已训练。"
                               "模型不落盘，加载与改了训练输入时都由这张图重训");
    v.push_back(ri);
    abi::ParamSpec mr = spec("modelRoi", "区域训练框", T::Field, "模型", P::Roi,
                             QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});   // 20261005 ZJH 与其它匹配节点同一缺省（建模页据此判「没画过」）
    mr.lstEnumText = {QStringLiteral("rect1")};                            // 20261005 ZJH 轴对齐矩形（BV PatternTrainRect）
    mr.strTip = QStringLiteral("区域方式的模板 = 训练图上这块灰度（BV PatternTrainRect，按 scRect 规则取整到像素）；"
                               "参考点选「训练框中心」时固定点方式也取它的中心");
    v.push_back(when(mr, "mode", {QStringLiteral("region"), QStringLiteral("fixed")}));
    abi::ParamSpec gr = spec("geoRoi", "几何训练框", T::Field, "模型", P::Roi,
                             QVariantMap{{"row", 50.0}, {"col", 50.0}, {"phi", 0.0}, {"len1", 50.0}, {"len2", 50.0}});   // 20261005 ZJH 旋转矩形
    gr.lstEnumText = {QStringLiteral("rect2")};                            // 20261005 ZJH BV QuickTrainAffineRect（斜切另存）
    gr.strTip = QStringLiteral("几何方式的模板区域（BV QuickTrainAffineRect；角度按 HALCON 逆时针为正存，BV 的 XRotation 取反）");
    v.push_back(when(gr, "mode", lstGeometry));
    v.push_back(dbl("geoSkew", "几何框斜切", T::Hidden, "模型", 0.0, -3.14159265, 3.14159265,
                    "BV 仿射框的斜切（弧度）。P1 按 0 近似，只原样保存"));
    abi::ParamSpec mk = spec("maskFile", "掩模文件", T::Hidden, "模型", P::File, QString());   // 20261005 ZJH 与形状匹配同键（框选编辑器写它）
    mk.strFileFilter = QStringLiteral("HALCON 区域 (*.hobj);;所有文件 (*)");
    mk.strTip = QStringLiteral("训练图上要忽略的区域（.hobj）。用「编辑掩模」按钮在图上画，一般不用手填");
    v.push_back(mk);
    v.push_back(enumeration("imageChannel", "彩色转灰通道", T::Expert, "模型", "gray",
                            {QStringLiteral("gray"), QStringLiteral("r"), QStringLiteral("g"), QStringLiteral("b")},
                            {QStringLiteral("灰度 (R+2G+B)/4"), QStringLiteral("R"), QStringLiteral("G"), QStringLiteral("B")},
                            "只对彩色图起作用（黑白图原样用）：灰度 = ⌊(R+2G+B)/4⌋，或单取一个通道。训练与搜索用同一种"));
    // ---- 20261005 ZJH 参考点 ----
    v.push_back(enumeration("modelPointMode", "参考点", T::Field, "参考点", "center",
                            {QStringLiteral("center"), QStringLiteral("custom")},
                            {QStringLiteral("训练框中心"), QStringLiteral("指定点")},
                            "输出位置 = 这个点在当前图上的位置（BV ModelPoint = 模板原点）。改它不用重训"));
    v.push_back(when(dbl("modelPointX", "参考点 X", T::Field, "参考点", 0.0, -100000.0, 100000.0, "训练图上的列坐标（像素）"),
                     "modelPointMode", {QStringLiteral("custom")}));
    v.push_back(when(dbl("modelPointY", "参考点 Y", T::Field, "参考点", 0.0, -100000.0, 100000.0, "训练图上的行坐标（像素）"),
                     "modelPointMode", {QStringLiteral("custom")}));
    abi::ParamSpec sp = spec("secondPoint", "第二参考点", T::Field, "参考点", P::Bool, false);   // 20261005 ZJH m_bAux0ModelPointVisible
    sp.strTip = QStringLiteral("打开后多输出一个点（aux0x / aux0y）= 训练图上的第二点随定位结果刚体搬过来（不乘尺度），角度恒 0；"
                               "关着时 aux0 输出 0（与 BV 一致）。一个视野两个 Mark 的对位用它");
    v.push_back(sp);
    v.push_back(when(dbl("secondPointX", "第二点 X", T::Field, "参考点", 0.0, -100000.0, 100000.0, "训练图上的列坐标（像素）"),
                     "secondPoint", lstTrue));
    v.push_back(when(dbl("secondPointY", "第二点 Y", T::Field, "参考点", 0.0, -100000.0, 100000.0, "训练图上的行坐标（像素）"),
                     "secondPoint", lstTrue));
    // ---- 20261005 ZJH 固定点 ----
    const QStringList lstFixVal{QStringLiteral("center"), QStringLiteral("point")};   // 20261005 ZJH 固定点两种取值
    const QStringList lstFixText{QStringLiteral("图像中心"), QStringLiteral("任意点")};   // 20261005 ZJH 显示文字
    v.push_back(when(enumeration("fixedPosMode", "固定点模式", T::Field, "固定点", "point", lstFixVal, lstFixText,
                                 "图像中心 = 当前图的 (⌊宽/2⌋, ⌊高/2⌋)；任意点 = 参考点"), "mode", lstFixed));
    v.push_back(when(enumeration("fixedPosMode2", "第二点固定点模式", T::Field, "固定点", "point", lstFixVal, lstFixText,
                                 "第二参考点打开时：图像中心或第二点"), "mode", lstFixed));
    // ---- 20261005 ZJH 区域训练参数（改了要重训，自动进行）----
    v.push_back(when(integer("coarseScale", "最粗金字塔层", T::Field, "区域", 5, 1, 6,
                             "BV 速度档：1 = 原图 … 6 = 1/32。映射为 HALCON NCC 的金字塔层数（模板太小时 HALCON 自动减层）"),
                     "mode", lstRegion));
    v.push_back(when(enumeration("accuracy", "精度", T::Field, "区域", "fine",
                                 {QStringLiteral("veryFine"), QStringLiteral("fine"), QStringLiteral("coarse")},
                                 {QStringLiteral("精细"), QStringLiteral("标准"), QStringLiteral("粗略")},
                                 "精细 / 标准 = 亚像素（位置与角度插值）；粗略 = 整像素、角度取步长格点（近似映射）"),
                     "mode", lstRegion));
    v.push_back(when(dbl("trainAngleLow", "训练角下限", T::Field, "区域", -5.0, -180.0, 180.0,
                         "度，屏幕顺时针为正。区域方式的角度范围在训练时固化——搜索角对区域无效（BV 同）"),
                     "mode", lstRegion));
    v.push_back(when(dbl("trainAngleHigh", "训练角上限", T::Field, "区域", 5.0, -180.0, 180.0, "度；下限 = 上限即单角度"),
                     "mode", lstRegion));
    v.push_back(when(integer("cycleNumber", "旋转对称周期", T::Expert, "区域", 1, 1, 8,
                             "n 重旋转对称件填 n：结果角折叠到训练角中点 ±180/n 内（HALCON 无对应项，近似）"),
                     "mode", lstRegion));
    // ---- 20261005 ZJH 几何训练参数（HShapeModel 近似映射）----
    v.push_back(when(dbl("grau", "颗粒度", T::Expert, "几何", 4.0, 1.0, 19.0,
                         "BV Granularity。HALCON 形状模型不直接对应：金字塔层数取自动（近似，只原样保存）"),
                     "mode", lstGeometry));
    v.push_back(when(integer("noiseThre", "对比度阈值", T::Field, "几何", 10, 1, 255,
                             "BV NoiseThre（灰度级）→ HALCON Contrast；MinContrast 取它的一半（近似映射）"),
                     "mode", lstGeometry));
    v.push_back(when(integer("lengthThre", "最短轮廓长度", T::Expert, "几何", 20, 0, 10000,
                             "BV LengthThre（像素）→ HALCON Contrast 的第三项 min_size（近似映射）"),
                     "mode", lstGeometry));
    // ---- 20261005 ZJH 搜索参数（改了立即生效，不重训）----
    v.push_back(enumeration("searchMode", "搜索范围", T::Field, "搜索", "full",
                            {QStringLiteral("full"), QStringLiteral("roi")},
                            {QStringLiteral("整幅图"), QStringLiteral("指定区域")},
                            "BV 的 SearchRect。指定区域时只在框内找（判据是训练框的重心落在框内；BV 的判据闭源，框要留余量）"));
    abi::ParamSpec sr = spec("searchRoi", "搜索区域", T::Field, "搜索", P::Roi,
                             QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});   // 20261005 ZJH 与其它匹配节点同一缺省
    sr.lstEnumText = {QStringLiteral("rect1")};                            // 20261005 ZJH 轴对齐矩形
    sr.strTip = QStringLiteral("只在这个框内找（按 scRect 规则取整到像素）；不跟随上游基准（BV 的搜索框是绝对坐标）");
    v.push_back(when(sr, "searchMode", {QStringLiteral("roi")}));
    v.push_back(integer("searchNum", "个数", T::Field, "搜索", 1, 1, 1000,
                        "最多找几个；结果最多 50 个（BV MAXRESNUM）。多个时 x / y / angle / score 是排第 1 的，全部的在列表字段里"));
    v.push_back(dbl("acceptScore", "相似度", T::Field, "搜索", 0.8, 0.0, 1.0,
                    "BV AcceptScore。区域方式实际门槛 = 0.9 × 相似度（BV 库内规则）；几何方式 = 相似度"));
    v.push_back(when(dbl("searchAngleLow", "搜索角下限", T::Field, "几何", -5.0, -180.0, 180.0, "度，屏幕顺时针为正；只对几何方式有效"),
                     "mode", lstGeometry));
    v.push_back(when(dbl("searchAngleHigh", "搜索角上限", T::Field, "几何", 5.0, -180.0, 180.0, "度"), "mode", lstGeometry));
    v.push_back(when(dbl("sizeLow", "缩放下限", T::Expert, "几何", 1.0, 0.8, 1.2, "只对几何方式有效；第二点随动不乘尺度"),
                     "mode", lstGeometry));
    v.push_back(when(dbl("sizeHigh", "缩放上限", T::Expert, "几何", 1.0, 0.8, 1.2, ""), "mode", lstGeometry));
    abi::ParamSpec se = spec("sharpEnable", "清晰度复核", T::Expert, "搜索", P::Bool, false);   // 20261005 ZJH 缺省关（S-TL-08）
    se.strTip = QStringLiteral("打开后：候选框内清晰度 / 训练框清晰度 < 阈值的候选被丢掉。清晰度是 Quartz 自写的量（Sobel 均值），"
                               "与 BV 的数值不同，阈值要按现场图重标");
    v.push_back(se);
    v.push_back(when(dbl("sharpThre", "清晰度阈值", T::Expert, "搜索", 0.5, 0.0, 1.0, "比值"), "sharpEnable", lstTrue));
    abi::ParamSpec so = spec("sortEnable", "坐标排序", T::Expert, "排序", P::Bool, false);   // 20261005 ZJH BV CoordSortEnable
    so.strTip = QStringLiteral("多个结果按坐标排序（不开 = 按分数从高到低）；排序决定谁是第 1 个");
    v.push_back(so);
    v.push_back(when(enumeration("sortMethod", "排序方法", T::Expert, "排序", "x",
                                 {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("xy"), QStringLiteral("yx")},
                                 {QStringLiteral("仅 X"), QStringLiteral("仅 Y"), QStringLiteral("先 X 后 Y"), QStringLiteral("先 Y 后 X")},
                                 "先 Y 后 X = 先按 y 聚成行（与行首 |Δy| < 间隔 算同一行），行内按 x 排；聚类规则 BV 闭源，按推断实现"),
                     "sortEnable", lstTrue));
    const QStringList lstOrdVal{QStringLiteral("desc"), QStringLiteral("asc")};   // 20261005 ZJH 排序方向取值
    const QStringList lstOrdText{QStringLiteral("降序"), QStringLiteral("升序")};  // 20261005 ZJH 显示文字
    v.push_back(when(enumeration("sortOrderX", "X 方向", T::Expert, "排序", "desc", lstOrdVal, lstOrdText), "sortEnable", lstTrue));
    v.push_back(when(enumeration("sortOrderY", "Y 方向", T::Expert, "排序", "desc", lstOrdVal, lstOrdText), "sortEnable", lstTrue));
    v.push_back(when(dbl("sortGap", "同行间隔", T::Expert, "排序", 64.0, 0.0, 100000.0, "像素：坐标差小于它算同一行 / 同一列"),
                     "sortEnable", lstTrue));
    // ---- 20261007 ZJH P2-4a 精定位参数（工具类型 102 / 103 / 104 / 105 / 302 才用）----
    abi::ParamSpec fn = spec("fine", "精定位参数", T::Expert, "精定位", P::Text, QString());   // 20261007 ZJH JSON 文本
    fn.strTip = QStringLiteral("JSON 对象：找线 lines[]（起止点、卡尺数、搜索 / 投影长、搜索方向、对比度、半宽、局外点、极性、按分数排序、双边缘、拟合点序号、逐卡尺掩模）、"
                               "找圆 circle、各工具的输出与检测参数（102 lineAngleType；103 corner / gray / filter；104 circleResult / centerOffset / radiusInspect；"
                               "105 cornerResult / check）。坐标是训练图坐标，随粗定位结果刚体搬到当前图；空 = BV 新建缺省。一般由 BV 配置导入生成，不用手填");
    v.push_back(when(fn, "toolType", {QStringLiteral("102"), QStringLiteral("103"), QStringLiteral("104"), QStringLiteral("105"), QStringLiteral("302")}));   // 20261007 ZJH 只在精定位工具类型下显示
    return v;                                                              // 20261005 ZJH 交回
}

// 20261005 ZJH 把一份已校验的参数里的模板级键挑出来，交给 bv::templateFromParams
QVariantMap templateMapOf(const abi::ParamSet& checked) {
    QVariantMap m;                                                         // 20261005 ZJH 输出
    // 20261005 ZJH 只拿模板级的键
    for (const abi::ParamSpec& s : BvRoughLocateParams::templateSpecs()) m.insert(s.strKey, checked.value(s.strKey));
    return m;                                                              // 20261005 ZJH 交回
}

// 20261006 ZJH P1-7 候补 1..4 的 JSON 数组读进模板集（原 fromSet 里的逐项循环搬出来：顶层与每个品种共用）。
// 第 k 项是候补 k+1：null = 没配置；对象 = 一份模板参数（单键校验 + 跨键校验）；其它 = 写错。失败返回假，*pSet 可能改了一半（调用方丢弃）
bool parseCandidates(const QJsonArray& arr, BvTemplateSet* pSet, QString* pErr) {
    // 20261005 ZJH 最多 4 项（候补 1..4）
    if (arr.size() > bv::kBvCandidateCount - 1) {
        if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 1–4 最多 4 项，给了 %1 项").arg(arr.size());
        return false;                                                      // 20261005 ZJH 拒绝
    }
    // 20261005 ZJH 逐项：null = 没配置；对象 = 一份模板参数；其它 = 写错
    for (int k = 0; k < static_cast<int>(arr.size()); ++k) {
        const int j = k + 1;                                               // 20261005 ZJH 候补号
        const QJsonValue jv = arr.at(k);                                   // 20261005 ZJH 这一项
        if (jv.isNull()) continue;                                         // 20261005 ZJH 没配置：留空槽
        // 20261005 ZJH 不是对象
        if (!jv.isObject()) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 %1 既不是对象也不是 null").arg(j);
            return false;                                                  // 20261005 ZJH 拒绝
        }
        abi::ParamSet ps = abi::ParamSet::fromJson(jv.toObject());         // 20261005 ZJH 这一项的参数
        QString strItemErr;                                                // 20261005 ZJH 这一项的错误
        // 20261005 ZJH 单键校验（与顶层同一套规格）
        if (!validateParams(BvRoughLocateParams::templateSpecs(), ps, &strItemErr, "BvRoughLocate")) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 %1：%2").arg(j).arg(strItemErr);
            return false;                                                  // 20261005 ZJH 拒绝
        }
        // 20261005 ZJH 跨键校验
        if (!bv::templateFromParams(ps.toMap(), &pSet->arrSlots[static_cast<size_t>(j)], &strItemErr)) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 %1：%2").arg(j).arg(strItemErr);
            return false;                                                  // 20261005 ZJH 拒绝
        }
        pSet->arrConfigured[static_cast<size_t>(j)] = true;                // 20261005 ZJH 这个候补配置了
    }
    return true;                                                           // 20261006 ZJH 全部通过
}

// 20261006 ZJH P1-7 一个品种的模板集对象读进 *pSet：除 candidates 外的键 = 模板 0（缺的取缺省，与顶层同一套规格与跨键校验）；
// candidates = 候补 1..4 的 JSON 数组（缺 / null = 没有候补）
bool parseProductSet(const QJsonObject& o, BvTemplateSet* pSet, QString* pErr) {
    QJsonObject oTpl = o;                                                  // 20261006 ZJH 模板 0 的键
    oTpl.remove(QStringLiteral("candidates"));                             // 20261006 ZJH 候补另读
    abi::ParamSet ps = abi::ParamSet::fromJson(oTpl);                      // 20261006 ZJH 模板 0 的参数
    // 20261006 ZJH 单键校验（钳位、缺键填缺省、枚举越表拒绝）
    if (!validateParams(BvRoughLocateParams::templateSpecs(), ps, pErr, "BvRoughLocate")) return false;
    // 20261006 ZJH 跨键校验
    if (!bv::templateFromParams(ps.toMap(), &pSet->arrSlots[0], pErr)) return false;
    pSet->arrConfigured[0] = true;                                         // 20261006 ZJH 模板 0 恒存在
    const QJsonValue jc = o.value(QStringLiteral("candidates"));           // 20261006 ZJH 候补
    // 20261006 ZJH 没写或 null：只有模板 0
    if (jc.isUndefined() || jc.isNull()) return true;
    // 20261006 ZJH 写了却不是数组
    if (!jc.isArray()) {
        if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 1–4 不是 JSON 数组");
        return false;                                                      // 20261006 ZJH 拒绝
    }
    return parseCandidates(jc.toArray(), pSet, pErr);                      // 20261006 ZJH 逐个候补
}

// 20261006 ZJH P1-7 解析整份品种模板文本（空串 = 不分品种 → 空表）。键必须是规范十进制的品种下标 0..kBvMaxProductIndex（"01" 与 "1" 会撞，拒绝），
// 值必须是对象；任何一个品种不过就整份拒绝并点名品种（界面口径 1 起）
bool parseProducts(const QString& strText, std::shared_ptr<const BvProductSets>* pOut, QString* pErr) {
    auto pSets = std::make_shared<BvProductSets>();                        // 20261006 ZJH 输出（全部通过才交出）
    // 20261006 ZJH 空：不分品种
    if (strText.isEmpty()) {
        *pOut = pSets;                                                     // 20261006 ZJH 空表
        return true;                                                       // 20261006 ZJH 成功
    }
    QJsonParseError jerr;                                                  // 20261006 ZJH JSON 语法错误
    const QJsonDocument doc = QJsonDocument::fromJson(strText.toUtf8(), &jerr);   // 20261006 ZJH 解析
    // 20261006 ZJH 必须是对象
    if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "品种模板不是 JSON 对象：%1").arg(jerr.errorString());
        return false;                                                      // 20261006 ZJH 拒绝
    }
    const QJsonObject o = doc.object();                                    // 20261006 ZJH 整份
    // 20261006 ZJH 逐个品种
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        bool bNum = false;                                                 // 20261006 ZJH 键是不是整数
        const int nProduct = it.key().toInt(&bNum);                        // 20261006 ZJH 品种下标
        // 20261006 ZJH 键不是规范的品种下标
        if (!bNum || nProduct < 0 || nProduct > bv::kBvMaxProductIndex || it.key() != QString::number(nProduct)) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "品种模板的键「%1」不是 0..%2 的品种下标").arg(it.key()).arg(bv::kBvMaxProductIndex);
            return false;                                                  // 20261006 ZJH 拒绝
        }
        // 20261006 ZJH 值不是对象
        if (!it.value().isObject()) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "品种 %1 的模板集不是 JSON 对象").arg(nProduct + 1);
            return false;                                                  // 20261006 ZJH 拒绝
        }
        BvTemplateSet set;                                                 // 20261006 ZJH 这个品种的模板集
        QString strSetErr;                                                 // 20261006 ZJH 这个品种的错误
        // 20261006 ZJH 模板 0 + 候补逐项校验
        if (!parseProductSet(it.value().toObject(), &set, &strSetErr)) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "品种 %1：%2").arg(nProduct + 1).arg(strSetErr);
            return false;                                                  // 20261006 ZJH 拒绝
        }
        pSets->insert(nProduct, set);                                      // 20261006 ZJH 收下
    }
    *pOut = pSets;                                                         // 20261006 ZJH 全部通过才交出
    return true;                                                           // 20261006 ZJH 成功
}

// 20261007 ZJH P2-4b 从校验过的参数里取位置的取图变换（枚举顺序与 bv 枚举的数值一一对应）
bv::BvImageTransfer transferOf(const abi::ParamSet& checked) {
    bv::BvImageTransfer t;                                                 // 20261007 ZJH 输出
    t.rotation = static_cast<bv::BvRotation>(bv::paramIndexOf(bv::rotationParamValues(), checked.value(QStringLiteral("rotation")).toString()));   // 20261007 ZJH 0..3
    t.mirror = static_cast<bv::BvMirror>(bv::paramIndexOf(bv::mirrorParamValues(), checked.value(QStringLiteral("mirror")).toString()));           // 20261007 ZJH 0..3
    t.bayer = static_cast<bv::BvBayer>(bv::paramIndexOf(bv::bayerParamValues(), checked.value(QStringLiteral("bayer")).toString()));               // 20261007 ZJH 0..4
    t.bPreProcess = checked.value(QStringLiteral("preProcess")).toBool();  // 20261007 ZJH 预处理开关
    t.morphType = static_cast<bv::BvMorphType>(bv::paramIndexOf(bv::morphTypeParamValues(), checked.value(QStringLiteral("morphType")).toString()));         // 20261007 ZJH 0..7
    t.morphStruct = static_cast<bv::BvMorphStruct>(bv::paramIndexOf(bv::morphStructParamValues(), checked.value(QStringLiteral("morphStruct")).toString()));   // 20261007 ZJH 0..6
    t.nCoreWidth = checked.value(QStringLiteral("customCoreWidth")).toInt();     // 20261007 ZJH 已钳到 [1, 999]
    t.nCoreHeight = checked.value(QStringLiteral("customCoreHeight")).toInt();   // 20261007 ZJH 已钳到 [1, 999]
    return t;                                                              // 20261007 ZJH 交回
}

}   // namespace

BvRoughLocateParams::BvRoughLocateParams() {
    QString strErr;                                                        // 20261005 ZJH 缺省一定合法，错误不会出现
    abi::ParamSet::validate(specs(), m_setChecked, &strErr);               // 20261005 ZJH 空集合 + 填缺省 = 全缺省的一份
}

const QVector<abi::ParamSpec>& BvRoughLocateParams::templateSpecs() {
    static const QVector<abi::ParamSpec> s_vec = buildTemplateSpecs();     // 20261005 ZJH 只建一次
    return s_vec;                                                          // 20261005 ZJH 交回
}

const QVector<abi::ParamSpec>& BvRoughLocateParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> v;                                         // 20261005 ZJH 输出
        // ---- 20261005 ZJH 节点级：候补 ----
        v.push_back(integer("candidate", "候补模板", T::Field, "候补", 0, 0, bv::kBvCandidateCount - 1,
                            "这一次用第几个模板找：0 = 基准，1..4 = 候补。全部模板在加载 / 改参数时就训好，切换只选下标、不重训。"
                            "对位时不看它：对位引擎每拍下发候补区间，在同一帧上逐个试（模板 0 永远参与，首个成功即停）"));
        abi::ParamSpec cs = spec("candidates", "候补 1–4", T::Expert, "候补", P::Text, QString());   // 20261005 ZJH 候补配置
        cs.strTip = QStringLiteral("JSON 数组，第 k 项是候补 k+1：一个对象（键与上面的模板参数相同，缺的取缺省）或 null（没配置）。"
                                   "一般由 BV 配置导入生成，不用手填");
        v.push_back(cs);
        // ---- 20261006 ZJH P1-5b 节点级：候补循环（BV 04 §4.3 线程层「区间内逐个试、首个成功即停」，S-TL-13）----
        // 三个键都由对位引擎经位置端口每拍临时下发（跑完按镜像恢复），平时不用手改，所以放 Hidden；画布试跑走上面的 candidate 单选
        v.push_back(integer("candStart", "候补区间起点", T::Hidden, "候补", bv::kBvCandRangeOff, bv::kBvCandIdle, bv::kBvCandidateCount - 1,
                            "对位引擎每拍下发：0..4 = 在同一帧上从这个模板起逐个试、首个成功即停（模板 0 恒参与）；"
                            "−1 = 不走区间，按「候补模板」只用一个；−2 = 待命（这一拍请求的是同一工位的另一个定位节点，本节点不搜）"));
        v.push_back(integer("candEnd", "候补区间终点", T::Hidden, "候补", bv::kBvCandRangeOff, bv::kBvCandRangeOff, bv::kBvCandidateCount - 1,
                            "闭区间终点；小于起点时只试起点那一个"));
        v.push_back(integer("candMask", "候补启用表", T::Hidden, "候补", bv::kBvCandMaskAll, 0, bv::kBvCandMaskAll,
                            "位 j = 模板 j 启用（品种的候补有效位）；区间里没启用的候补跳过，模板 0 不看这一位、恒参与"));
        v.push_back(dbl("gamma", "软件 Gamma", T::Expert, "输入", 1.0, 0.0, 10.0,
                        "BV 的软件 Gamma（取图后、定位前对整幅图做灰度查表）：out = 255·(in/255)^γ，γ<1 提亮、γ>1 压暗；"
                        "1 与 ≤0 不变换。BV 的公式闭源，这是近似（只对 8 位图）。对位引擎按（位置, 候补）开了 Gamma 时每拍临时下发"));
        // ---- 20261007 ZJH P2-4b 节点级：位置的取图变换（BV CamDisp<k> 的 R / MH / MV / UsePreProcessParam / MorphType / MorphStructType /
        // CustomCoreWidth / CustomCoreHeight，与相机的 Bayer 排列）。管线顺序照 BV 源码：Gamma → Bayer → 旋转 → 镜像 → 形态学（R-117）；
        // 结果坐标是变换后图像上的坐标（BV 的标定就在这个坐标系里），叠加回映到相机原图。一般由 BV 配置导入生成 ----
        v.push_back(enumeration("rotation", "图像旋转", T::Expert, "取图变换", "0",
                                bv::rotationParamValues(),
                                {QStringLiteral("不转"), QStringLiteral("90°（逆时针）"), QStringLiteral("180°"), QStringLiteral("270°（逆时针）")},
                                "BV 位置的图像旋转（CamDisp 的 R：0/1/2/3）。90° = 图像逆时针转 90°，转后宽高互换。"
                                "定位结果、标定都在转后的图上——导入的标定只在同一变换下可用"));   // 20261007 ZJH 旋转（CamDisp R）
        v.push_back(enumeration("mirror", "图像镜像", T::Expert, "取图变换", "none",
                                bv::mirrorParamValues(),
                                {QStringLiteral("不镜像"), QStringLiteral("水平（左右）"), QStringLiteral("垂直（上下）"), QStringLiteral("水平 + 垂直")},
                                "BV 位置的图像镜像（CamDisp 的 MH / MV），在旋转之后、按转后的图幅翻"));   // 20261007 ZJH 镜像（CamDisp MH / MV）
        v.push_back(enumeration("bayer", "Bayer 排列", T::Expert, "取图变换", "none",
                                bv::bayerParamValues(),
                                {QStringLiteral("不解"), QStringLiteral("RG"), QStringLiteral("GB"), QStringLiteral("GR"), QStringLiteral("BG")},
                                "相机送来的是未解的 Bayer 原始图（8 位单通道）时，按相机的像素格式（首行前两个像素）选排列，在旋转之前解成彩色"
                                "（双线性，近似 BV）。相机层已出彩色时不起作用；黑白相机选「不解」"));   // 20261007 ZJH Bayer（BV 按相机像素格式自动定）
        abi::ParamSpec pp = spec("preProcess", "形态学预处理", T::Expert, "取图变换", P::Bool, false);   // 20261007 ZJH UsePreProcessParam
        pp.strTip = QStringLiteral("BV 位置的图像预处理（CamDisp 的 UsePreProcessParam）：在旋转镜像之后、定位之前对整幅图做一次灰度形态学。"
                                   "只对 8 位黑白图，彩色图与 16 位图跳过");
        v.push_back(pp);   // 20261007 ZJH 收下
        v.push_back(when(enumeration("morphType", "处理方式", T::Expert, "取图变换", "erode",
                                     bv::morphTypeParamValues(),
                                     {QStringLiteral("腐蚀"), QStringLiteral("膨胀"), QStringLiteral("开运算"), QStringLiteral("闭运算"),
                                      QStringLiteral("白顶帽"), QStringLiteral("黑顶帽"), QStringLiteral("形态梯度"), QStringLiteral("中值滤波")},
                                     "BV MorphType（按代码 0 = 腐蚀 … 7 = 中值）。中值滤波固定 3×3、不看结构元"),
                         "preProcess", {QStringLiteral("true")}));   // 20261007 ZJH 形态学类型（预处理开着才显示）
        v.push_back(when(enumeration("morphStruct", "结构元", T::Expert, "取图变换", "hline",
                                     bv::morphStructParamValues(),
                                     {QStringLiteral("1×3 横线"), QStringLiteral("1×3 竖线"), QStringLiteral("45° 对角线"), QStringLiteral("135° 对角线"),
                                      QStringLiteral("3×3 菱形"), QStringLiteral("3×3 正方形"), QStringLiteral("自定义宽高")},
                                     "BV MorphStructType。自定义宽高只对腐蚀 / 膨胀生效，其余方式按 1×3 横线（与 BV 相同）"),
                         "preProcess", {QStringLiteral("true")}));   // 20261007 ZJH 结构元（预处理开着才显示）
        v.push_back(when(integer("customCoreWidth", "自定义核宽", T::Expert, "取图变换", 1, bv::kBvCoreSizeMin, bv::kBvCoreSizeMax,
                                 "像素。结构元选「自定义宽高」且方式是腐蚀 / 膨胀时用（BV CustomCoreWidth）"),
                         "morphStruct", {QStringLiteral("custom")}));   // 20261007 ZJH 自定义核宽（选自定义结构元才显示）
        v.push_back(when(integer("customCoreHeight", "自定义核高", T::Expert, "取图变换", 1, bv::kBvCoreSizeMin, bv::kBvCoreSizeMax,
                                 "像素（BV CustomCoreHeight）"),
                         "morphStruct", {QStringLiteral("custom")}));   // 20261007 ZJH 自定义核高（同上）
        v.push_back(integer("trainRequest", "训练计数", T::Hidden, "模型", 0, 0, 1000000000,
                            "递增一次 = 用训练图把全部模板重训一次。界面的「训练」按钮改的就是它"));
        v.push_back(integer("timeoutMs", "单帧查找上限", T::Expert, "搜索", 2000, 100, 3000,
                            "毫秒。一次匹配最多跑这么久，超时按「定位失败」；上限 3000 保证急停后 3 秒内停下"));
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // ---- 20261007 ZJH P2-4a 节点级：照抄 BV 怪行为的修正开关（缺省 = 与 BV 一致，10 章 §4.1 第 4 条【兼】）----
        abi::ParamSpec f1 = spec("fix302Aux2", "302 圆心总进 aux2", T::Expert, "兼容", P::Bool, false);   // 20261007 ZJH X-72
        f1.strTip = QStringLiteral("BV 的 302 只有几何粗定位时把圆心写进辅助点 2，区域粗定位与无粗定位不写（X-72）。打开后三种都写");
        v.push_back(f1);   // 20261007 ZJH 收下
        abi::ParamSpec f2 = spec("fixCheckWindow", "105 检查窗口按意图", T::Expert, "兼容", P::Bool, false);   // 20261007 ZJH X-70
        f2.strTip = QStringLiteral("BV 的 105 检查工具推算窗口时把粗定位位置与模板原点传反了（窗口中心 = R(θ)(c−P)+O，X-70），产品偏离训练位置越远窗口偏得越远。"
                                   "打开后按意图 R(θ)(c−O)+P");
        v.push_back(f2);   // 20261007 ZJH 收下
        abi::ParamSpec f3 = spec("fix105AuxAngle", "105 几何版写辅助角", T::Expert, "兼容", P::Bool, false);   // 20261007 ZJH X-73
        f3.strTip = QStringLiteral("BV 的 105 在输出模式 0 下，区域粗定位把粗定位角写进辅助角 0、几何粗定位不写（恒 0，X-73）。打开后几何版也写");
        v.push_back(f3);   // 20261007 ZJH 收下
        // ---- 20261007 ZJH P2-5a 节点级：按品种编辑模板（调机态主界面就地框选 / 训练 / 掩模，差异登记表 P2-5a 节）----
        abi::ParamSpec bt = spec("train", "训练", T::Field, "模型", P::Button, QVariant());   // 20261007 ZJH 与形状匹配同键：主界面就地训练按键名认它
        bt.strTip = QStringLiteral("把大图此刻这一帧（开了旋转 / 镜像等取图变换时是变换后的那张）存成训练图，再把这个节点的全部模板重训一遍。"  // 20261007 ZJH 悬停说明
                                   "按品种编辑时存的是当前选中的那一份模板的训练图");
        v.push_back(bt);   // 20261007 ZJH 收下
        abi::ParamSpec bm = spec("editMask", "编辑掩模", T::Field, "模型", P::Button, QVariant());   // 20261007 ZJH 与形状匹配同键：主界面就地画掩模
        bm.strTip = QStringLiteral("在训练图上画要忽略的区域（BV 的「设置掩模」），画完点编辑条上的「完成」保存并重训");  // 20261007 ZJH 悬停说明
        v.push_back(bm);   // 20261007 ZJH 收下
        abi::ParamSpec sc = spec("showCalipers", "画卡尺框", T::Expert, "精定位", P::Bool, false);   // 20261007 ZJH 卡尺随动预览
        sc.strTip = QStringLiteral("叠加里画出每把卡尺随粗定位结果搬过来之后的位置（青色，被掩模的卡尺红色）。编辑器本地试跑时自动打开；"  // 20261007 ZJH 悬停说明
                                   "产线缺省不画（BV 运行画面只画拟合点与拟合线）");
        v.push_back(sc);   // 20261007 ZJH 收下
        abi::ParamSpec es = spec("editSlot", "编辑中的模板", T::Hidden, "品种", P::Text, QString());   // 20261007 ZJH 编辑缓冲记账
        es.strTip = QStringLiteral("画布上这套模板参数（顶层）此刻属于「品种模板」里的哪一份：\"品种下标/槽号\"（槽 0 = 模板 0，1..4 = 候补）。"  // 20261007 ZJH 悬停说明
                                   "界面「按品种编辑模板」记的，运行不看");
        v.push_back(es);   // 20261007 ZJH 收下
        // ---- 20261006 ZJH P1-7 节点级：按品种切模板（用户 10-06 裁定，D-102）----
        v.push_back(integer("product", "品种", T::Expert, "品种", bv::kBvProductTop, bv::kBvProductTop, bv::kBvMaxProductIndex,
                            "这一次用哪个品种的模板：−1 = 用下面的模板参数（画布上编辑的那一套）；0 起 = 用「品种模板」里这个品种的模板集"
                            "（没有这个品种的模板就报未训练）。「品种模板」为空时不分品种、一律用下面的模板参数。"
                            "对位时不看它：对位引擎每拍按当前品种下发（FSPC 切品种后自然生效）；画布试跑可以手填"));
        abi::ParamSpec pt = spec("products", "品种模板", T::Hidden, "品种", P::Text, QString());   // 20261006 ZJH 品种 → 模板集（JSON 对象）
        pt.strTip = QStringLiteral("JSON 对象：键 = 品种下标（0 起），值 = 该品种的模板 0（键与模板参数相同，缺的取缺省）+ candidates（候补 1–4 的数组，"
                                   "同「候补 1–4」）。由 BV 配置导入生成；某个品种第一次被用到时才训练它的模板，之后留在缓存里");
        v.push_back(pt);
        v.push_back(integer("productCacheMax", "已训练品种上限", T::Expert, "品种", bv::kBvProductCacheDefault, 1, bv::kBvProductCacheMax,
                            "最多同时留几个品种的已训练模型（最近最少用的先淘汰，淘汰的品种再用到时在那一帧里重训一次）。"
                            "缺省 8：常来回切的几个品种都留着、切换不重训。一个模型约几 MB（随训练框与训练角范围变，BV 样例尺寸实测 3–5 MB），"
                            "每个定位节点各留一份，位置、品种、候补越多总量成倍涨——按现场常切的品种数调"));   // 20261006 ZJH P1-7 复核：缺省 16 → 8（差异登记表 R-036）
        // ---- 20261005 ZJH 模板级（模板 0 铺在顶层）----
        v += templateSpecs();
        return v;                                                          // 20261005 ZJH 交回
    }();
    return s_vecSpecs;                                                     // 20261005 ZJH 交回
}

bool BvRoughLocateParams::fromSet(const abi::ParamSet& params, QString* pErr, const BvRoughLocateParams* pReuse) {
    abi::ParamSet checked = params;                                        // 20261005 ZJH 校验在副本上做
    // 20261005 ZJH 单键：钳位、缺键填缺省、枚举越表拒绝（修正记录落 WARN）
    if (!validateParams(specs(), checked, pErr, "BvRoughLocate")) return false;
    BvTemplateSet top;                                                     // 20261006 ZJH 顶层五个模板（局部，全部通过才落地）
    QString strErr;                                                        // 20261005 ZJH 跨键校验错误
    // 20261005 ZJH 模板 0：顶层的模板级键
    if (!bv::templateFromParams(templateMapOf(checked), &top.arrSlots[0], &strErr)) {
        if (pErr) *pErr = strErr;                                          // 20261005 ZJH 原样交回（点名了键）
        return false;                                                      // 20261005 ZJH 拒绝
    }
    top.arrConfigured[0] = true;                                           // 20261005 ZJH 模板 0 恒存在
    const QString strCandidates = checked.value(QStringLiteral("candidates")).toString().trimmed();   // 20261005 ZJH 候补 JSON 原文
    // 20261005 ZJH 有候补才解析（空串 = 只有模板 0）
    if (!strCandidates.isEmpty()) {
        QJsonParseError jerr;                                              // 20261005 ZJH JSON 语法错误
        const QJsonDocument doc = QJsonDocument::fromJson(strCandidates.toUtf8(), &jerr);   // 20261005 ZJH 解析
        // 20261005 ZJH 必须是数组
        if (jerr.error != QJsonParseError::NoError || !doc.isArray()) {
            if (pErr) *pErr = QCoreApplication::translate("BvRoughLocateParams", "候补 1–4 不是 JSON 数组：%1").arg(jerr.errorString());
            return false;                                                  // 20261005 ZJH 拒绝
        }
        // 20261006 ZJH P1-7 逐项读候补（与品种模板共用一份）
        if (!parseCandidates(doc.array(), &top, pErr)) return false;
    }
    // ---- 20261006 ZJH P1-7 品种模板：文本与上一份生效的相同就沿用它的解析结果（每拍临时参数只改 product / candStart，不重新解析）----
    const QString strProducts = checked.value(QStringLiteral("products")).toString().trimmed();   // 20261006 ZJH 品种模板原文
    std::shared_ptr<const BvProductSets> pProducts;                        // 20261006 ZJH 解析结果
    if (pReuse != nullptr && pReuse->m_pProducts && pReuse->m_strProductsText == strProducts) {
        pProducts = pReuse->m_pProducts;                                   // 20261006 ZJH 没变：共享
    } else if (!parseProducts(strProducts, &pProducts, pErr)) {
        return false;                                                      // 20261006 ZJH 品种模板写错：整份拒绝（原因已点名品种）
    }
    // 20261005 ZJH 全部通过：落地
    m_strImageFrom = checked.value(QStringLiteral("imageFrom")).toString();        // 20261005 ZJH 输入图键
    m_nCandidate = checked.value(QStringLiteral("candidate")).toInt();             // 20261005 ZJH 选中的候补
    m_nTrainRequest = checked.value(QStringLiteral("trainRequest")).toInt();       // 20261005 ZJH 训练计数
    m_nTimeoutMs = checked.value(QStringLiteral("timeoutMs")).toInt();             // 20261005 ZJH 查找上限
    m_nCandStart = checked.value(QStringLiteral("candStart")).toInt();             // 20261006 ZJH 候补区间起点（已钳到 −2..4）
    m_nCandEnd = checked.value(QStringLiteral("candEnd")).toInt();                 // 20261006 ZJH 候补区间终点（已钳到 −1..4）
    m_nCandMask = checked.value(QStringLiteral("candMask")).toInt();               // 20261006 ZJH 候补启用位图（已钳到 0..31）
    m_dGamma = checked.value(QStringLiteral("gamma")).toDouble();                  // 20261006 ZJH 软件 Gamma（已钳到 0..10）
    m_transfer = transferOf(checked);                                               // 20261007 ZJH P2-4b 位置的取图变换
    m_bFix302Aux2 = checked.value(QStringLiteral("fix302Aux2")).toBool();          // 20261007 ZJH P2-4a X-72 修正开关
    m_bFixCheckWindow = checked.value(QStringLiteral("fixCheckWindow")).toBool();  // 20261007 ZJH P2-4a X-70 修正开关
    m_bFix105AuxAngle = checked.value(QStringLiteral("fix105AuxAngle")).toBool();  // 20261007 ZJH P2-4a X-73 修正开关
    m_bShowCalipers = checked.value(QStringLiteral("showCalipers")).toBool();      // 20261007 ZJH P2-5a 画卡尺框
    m_strEditSlot = checked.value(QStringLiteral("editSlot")).toString();          // 20261007 ZJH P2-5a 编辑目标（运行不看，原样留着）
    m_arrSlots = top.arrSlots;                                                     // 20261005 ZJH 五个模板
    m_arrConfigured = top.arrConfigured;                                            // 20261005 ZJH 五个是否配置
    m_nProduct = checked.value(QStringLiteral("product")).toInt();                 // 20261006 ZJH P1-7 这一拍的品种（已钳到 −1..9998）
    m_nProductCacheMax = checked.value(QStringLiteral("productCacheMax")).toInt(); // 20261006 ZJH P1-7 缓存上限（已钳到 1..64）
    m_strProductsText = strProducts;                                                // 20261006 ZJH P1-7 品种模板原文
    m_pProducts = pProducts;                                                        // 20261006 ZJH P1-7 品种模板解析结果
    m_setChecked = checked;                                                         // 20261005 ZJH 校验过的整份
    return true;                                                                    // 20261005 ZJH 成功
}

const BvTemplateSet* BvRoughLocateParams::productSet(int nProduct) const {
    // 20261006 ZJH 没有品种模板：谁都没有
    if (!m_pProducts) return nullptr;
    const auto it = m_pProducts->constFind(nProduct);                                // 20261006 ZJH 找这个品种
    return it == m_pProducts->constEnd() ? nullptr : &it.value();                    // 20261006 ZJH 交回（指向共享的只读表，随本对象存活）
}

void BvRoughLocateParams::toJson(QJsonObject& o) const {
    // 20261005 ZJH 按规格逐键写出：写的就是 fromSet 校验过、模板与之同源的那份——规格加一个键这里自动跟上，
    // 不会出现「界面改得动、存盘再开退回缺省」（检查清单第 8 条）
    for (const abi::ParamSpec& s : specs()) o.insert(s.strKey, QJsonValue::fromVariant(m_setChecked.value(s.strKey)));
}

void BvRoughLocateParams::fromJson(const QJsonObject& o) {
    QString strErr;                                                        // 20261005 ZJH 坏 JSON：保持原值（错误在 applyParams 那条路上报）
    fromSet(abi::ParamSet::fromJson(o), &strErr);                          // 20261005 ZJH 同一条校验路径
}

}   // namespace quartz::tools
