#include "DataCodeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260905 ZJH FindDataCode2d 的 stop_after_result_num 搜索上限（评审 Minor：裸字面量改具名常量）：
// find_data_code_2d.html 明确「不指定 stop_after_result_num 时找到第 1 个即停」，本任务要求的多码 texts 用例
// 靠它才能读全图上的符号。这是搜索预算的上限，不是判定阈值——特意不跟 countMax 挂钩：countMax=1 时如果把它也
// 设成 1，搜索会真的提前停在 1 个，"countMax=1 时 count 仍是 2" 这条用例就会失真（判定阈值与物理计数混为一谈）。
// 1000 是一个远超现实产线单画面符号数的固定上限，慢下来的兜底仍是 timeoutMs
// 20260910 ZJH T2 P1 Task 7：这个常量的角色从「写死的搜索上限」变成「stopAfterResultNum=0（不限）时的兜底上限」。
// 用户填了非 0 就照他给的数下发（见 run() 里的三元表达式），填 0 仍是这个远超现实产线单画面符号数的固定值
constexpr Hlong kMaxSearchSymbols = 1000;   // 上限不是判定阈值，0=不限时的兜底
// 20260910 ZJH T2 P1 Task 7：把一个参数下发给模型，HALCON 拒绝就转成一句点名参数与码制的中文报错。
// HALCON 侧两类拒绝都靠这一层兜住：#8831 Unknown parameter name（这个码制根本没有这个参数）与
// #8834 Invalid symbol size / #8857 Invalid value（参数有、取值对这个码制非法）。不接住的话异常会一路
// 冒到 run() 的 catch 变成 Failed（故障色），现场看到的是「设备坏了」，真实原因却是「参数填在了不支持它的码制上」。
// model 传 const 引用即可：SetDataCode2dParam 在 HDataCode2D 上声明为 const 成员（改的是句柄指向的模型状态）
bool sendParam(const HalconCpp::HDataCode2D& model, const char* szParam, const HalconCpp::HTuple& htValue,
               const QString& strCodeType, QString* pErr) {
    try {  // 20261031 ZJH HALCON 拒绝时转成中文报错
        model.SetDataCode2dParam(HalconCpp::HTuple(szParam), htValue);  // 20261031 ZJH 下发这一个参数
        return true;  // 20261031 ZJH 下发成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 这个码制不认这个参数或取值
        // 20261031 ZJH 文案点名参数、码制与 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("DataCodeTool", "参数 %1 对码制 %2 不可用：%3").arg(QLatin1String(szParam), strCodeType, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 下发失败
    }
}
// 20260910 ZJH T2 P1 Task 7：把整套参数下发给一个模型句柄，任一条被拒就整体失败并带上原因。
// 下发顺序是有讲究的：default_parameters 必须最先（set_data_code_2d_param.html 明确：与其它参数一起设置时
// 它必须在最前面——它会把模型全部参数复位到该档位的默认值，包括 polarity 与本任务这七个可选参数），
// 之后才是 polarity/timeout 与七个可选参数。可选参数一律「0 / preset 就不下发」：交给档位的隐式默认，
// 这样老配方（八个键全缺 → 全落缺省）的解码行为与 Task 6 逐字节一致。
// applyParams 与 run() 共用这一个函数，保证「试下发时验过的那套」与「真正跑的时候下发的那套」不会走岔
bool configureModel(const HalconCpp::HDataCode2D& model, const DataCodeParams& params,
                    const QString& strCodeType, QString* pErr) {
    // 20260913 ZJH M6d / A-28：类型改由调用方显式传。多类型清单下每个模型的类型各不相同，
    // 再从 params.codeType() 取就会在报错里点错码制名——那种错误信息比没有还糟
    if (!sendParam(model, "default_parameters", HalconCpp::HTuple(params.preset().toStdString().c_str()), strCodeType, pErr)) return false;
    // 20260905 ZJH polarity 无条件下发（不是「非 any 才下发」）：default_parameters 复位后 polarity 的隐式默认
    // 按档位而不同——standard 档是 'dark_on_light'、enhanced/maximum 档才是 'any'，跳过下发会让界面上选的 "any"
    // 被悄悄复位成 dark_on_light，面板显示与实际解码行为不一致，
    // 现场表现是"极性选了不限但深底浅码的符号读不出来"（原注释措辞原样保留，未在本任务内改动其结论）
    if (!sendParam(model, "polarity", HalconCpp::HTuple(params.polarity().toStdString().c_str()), strCodeType, pErr)) return false;
    // 20260905 ZJH HALCON 偏差：SetDataCode2dParam 的 char* 重载是 (const char*, const char*) 字符串对，
    // 没有数值重载；'timeout'（毫秒）这类整数取值必须走 HTuple 重载
    if (!sendParam(model, "timeout", HalconCpp::HTuple(static_cast<Hlong>(params.timeoutMs())), strCodeType, pErr)) return false;
    // 20260910 ZJH 以下七个是 T2 P1 新增的可选参数，全部「非 0 / 非 preset 才下发」。
    // 顺序与属性表一致（模块尺寸 → 符号尺寸 → 对比度 → 对比度容差 → 形变容差），报错时用户能对着面板从上往下找
    if (params.moduleSizeMin() > 0 && !sendParam(model, "module_size_min", HalconCpp::HTuple(static_cast<Hlong>(params.moduleSizeMin())), strCodeType, pErr)) return false;
    // 20261031 ZJH 模块尺寸上限：非 0 才下发
    if (params.moduleSizeMax() > 0 && !sendParam(model, "module_size_max", HalconCpp::HTuple(static_cast<Hlong>(params.moduleSizeMax())), strCodeType, pErr)) return false;
    // 20261031 ZJH 符号尺寸下限：非 0 才下发
    if (params.symbolSizeMin() > 0 && !sendParam(model, "symbol_size_min", HalconCpp::HTuple(static_cast<Hlong>(params.symbolSizeMin())), strCodeType, pErr)) return false;
    // 20261031 ZJH 符号尺寸上限：非 0 才下发
    if (params.symbolSizeMax() > 0 && !sendParam(model, "symbol_size_max", HalconCpp::HTuple(static_cast<Hlong>(params.symbolSizeMax())), strCodeType, pErr)) return false;
    // 20261031 ZJH 最小对比度：非 0 才下发
    if (params.contrastMin() > 0 && !sendParam(model, "contrast_min", HalconCpp::HTuple(static_cast<Hlong>(params.contrastMin())), strCodeType, pErr)) return false;
    // 20261031 ZJH 对比度容差：不是「按预设」才下发
    if (params.contrastTolerance() != QLatin1String(kDataCodePreset)
        && !sendParam(model, "contrast_tolerance", HalconCpp::HTuple(params.contrastTolerance().toStdString().c_str()), strCodeType, pErr)) return false;
    // 20261031 ZJH 形变容差：不是「按预设」才下发
    if (params.deformationTolerance() != QLatin1String(kDataCodePreset)
        && !sendParam(model, "deformation_tolerance", HalconCpp::HTuple(params.deformationTolerance().toStdString().c_str()), strCodeType, pErr)) return false;
    // 20260913 ZJH M6d / A-28：镜像只在**非缺省**时下发（HALCON 自己的缺省就是 'any'）。
    // 与上面七个可选参数同一条纪律：不下发 = 交给档位隐式默认，老配方的解码行为逐字节不变
    if (params.mirrored() != QLatin1String("any")
        && !sendParam(model, "mirrored", HalconCpp::HTuple(params.mirrored().toStdString().c_str()), strCodeType, pErr)) return false;
    // 20260913 ZJH M6d / A-28：分级的前置条件。**关掉时也要显式写 0**——理由与一维码那条一模一样：
    // 模型句柄缓存在成员里，只在开启时写的话 persistence 会永久留在 1，现场表现是「分级关了节拍却下不来」。
    // 必须排在 default_parameters 之后（它会把一切复位），所以放在整个下发序列的末尾最稳
    if (!sendParam(model, "persistence", HalconCpp::HTuple(static_cast<Hlong>(params.gradeIso15415() ? 1 : 0)), strCodeType, pErr)) return false;
    return true;  // 20261031 ZJH 整套下发成功
}
// 20260913 ZJH M6d / A-28：本轮真正要建哪几个模型。多类型清单非空就按清单，否则退化成单选那一个——
// 单选时清单长度为 1，与改造前的单模型路径逐字等价，老配方一个字不用改
QStringList activeTypes(const DataCodeParams& params) {
    // 20261031 ZJH 清单为空就只用单选类型
    return params.codeTypeList().isEmpty() ? QStringList{params.codeType()} : params.codeTypeList();
}
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（仅轴对齐矩形一种来源）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedRect;
// 20261031 ZJH 薄包装：读码框过上游基准，算出这一帧的中心、角度与半长
inline PlacedRoi placeRoi(const DataCodeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeRect1Roi(roi, hoBase); }
}
// 20261031 ZJH 声明输出字段：码文、类型、个数、ISO 15415 等级与分项、搜索中止，以及通过、检查项、叠加
QVector<abi::FieldDesc> DataCodeTool::outputFields() const {
    // 20261031 ZJH 交回字段表：码文、类型、个数、分级、搜索中止，末尾是通过、检查项、叠加
    return {field("text", "码文", QMetaType::QString), listField("texts", "全部码文", QMetaType::QString, "", "code"),
            field("codeType", "类型", QMetaType::QString), field("count", "个数", QMetaType::Double),
            // 20260913 ZJH M6d / A-28：ISO 15415 分级。grade 是最差符号的总评；分项名 / 分项得分
            // 让现场看得出到底是对比度、轴向不均匀还是网格不对——总分只说「不行」
            field("grade", "质量等级", QMetaType::Double), listField("grades", "全部等级", QMetaType::Double, "", "code"),
            listField("gradeLabels", "分项名", QMetaType::QString, "", ""), listField("gradeDetail", "分项得分", QMetaType::Double, "", ""),
            // 20260929 ZJH 讲义精读 P2：搜索是否中止（get_data_code_2d_results 'general' 'aborted'：0 完成 / 1 超时 / 2 被中止）。
            // 超时不报错、只返回中止前读到的码——不输出它，「没读完」与「图里没码」看起来一模一样
            field("aborted", "搜索中止", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20260910 ZJH T2 P1 Task 7：解析 → 在**临时模型**上试下发 → 全通过才提交到成员。
// 「拒绝时不得让成员处于半改状态」这条裁定在这里是这么落的（本算子的做法，与 ShapeMatchTool 就地重训不同）：
//   ① 参数先解析进局部 paramsNew，DataCodeParams::fromSet 内部的跨键校验也在写它自己的成员之前完成；
//   ② 模型建在局部 modelNew 上，七个可选参数逐个下发给它——任何一条被 HALCON 拒，直接 return false，
//      此时 m_params / m_model / m_strModelType / m_bModelReady 四个成员一个都没动过，工具继续按上一套参数正常跑；
//   ③ 全部通过才整体提交。提交顺序无所谓：HDataCode2D 是引用计数句柄（HDataCode2D.h 确认有 operator=），
//      赋值只是换指向，旧模型的引用计数归零后自动释放
bool DataCodeTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    DataCodeParams paramsNew;                       // 局部副本：验完才覆盖 m_params
    if (!paramsNew.fromSet(params, pErr)) return false;  // 20261031 ZJH 解析或跨键校验不过：成员不动
    // 20260913 ZJH M6d / A-28：清单里每个类型各建一个模型、各试一遍下发。**全部通过才提交**——
    // 「拒绝 = 成员一个字都没改」这条裁定在多模型下同样成立（局部 vector 建完才整体换过去）。
    // 代价是点一次确定要建 N 个模型；换来的是「这套参数在这 N 个类型上到底能不能用」当场就有答案，
    // 而不是等到产线上某一帧走到第 3 个类型才炸
    const QStringList lstTypes = activeTypes(paramsNew);
    QVector<HalconCpp::HDataCode2D> vecNew;  // 20261031 ZJH 新建的模型串
    vecNew.reserve(lstTypes.size());         // 20261031 ZJH 按类型个数预留
    for (const QString& strType : lstTypes) {  // 20261031 ZJH 每个类型建一个模型并试下发
        HalconCpp::HDataCode2D modelNew;       // 20261031 ZJH 这个类型的临时模型
        try {  // 20261031 ZJH 建模失败转成中文报错
            // 20260905 ZJH create_data_code_2d_model 建模时就定死符号类型，运行时 SetDataCode2dParam 换不了
            modelNew.CreateDataCode2dModel(strType.toStdString().c_str(), HalconCpp::HTuple(), HalconCpp::HTuple());
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建模被 HALCON 拒绝
            // 20261031 ZJH 文案点名类型与 HALCON 原文
            if (pErr) *pErr = QCoreApplication::translate("DataCodeTool", "建立 %1 模型失败：%2").arg(strType, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;  // 20261031 ZJH 成员一个都不改
        }
        if (!configureModel(modelNew, paramsNew, strType, pErr)) return false;   // pErr 已点名参数与码制
        vecNew.push_back(modelNew);  // 20261031 ZJH 验过的模型收进新串
    }
    m_params = paramsNew;            // 20261031 ZJH 全部通过：整体提交参数
    m_vecModels = vecNew;            // 20261031 ZJH 换上新模型串
    m_lstModelTypes = lstTypes;      // 20261031 ZJH 记下各模型的类型
    m_bModelReady = true;            // 20261031 ZJH 标记模型可用
    // 20260912 ZJH A3-T2：置**真**而不是假。上面那行 configureModel(modelNew, paramsNew, …) 已经把整套参数
    // 下发到了 modelNew 上，而 m_model 现在指的就是它、m_params 也正是 paramsNew —— 「当前句柄上已经是这套
    // 参数」这个断言在此刻成立，run() 不必再发一遍。这正是本算子「验完才提交」那套写法顺带买到的好处：
    // 验证用的临时模型就是最终要用的模型，验证本身已经完成了下发
    m_bParamsSent = true;
    return true;  // 20261031 ZJH 参数已接受
}
// 20261031 ZJH 每帧执行：读码框过基准，按类型清单逐个试读、剔掉框外的码，再判个数、码文、正则与等级
abi::ToolStatus DataCodeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先清成缺省：未通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("text"), {QString()});    // 20261031 ZJH 码文清成空串
    table.setScalar(ctx.strNode, QStringLiteral("texts"), {});            // 20261031 ZJH 全部码文清空
    table.setScalar(ctx.strNode, QStringLiteral("codeType"), {QString()});  // 20261031 ZJH 类型清成空串
    // 20260905 ZJH count 的语义不是「有没有数据」而是「个数」：读不到码时真实值是 0，不是 NaN；
    // 只有 ROI 出图（根本没扫）时才是 NaN。此处先置 NaN 是「还没跑」的初值，跑完后按分支落成 0 或 NaN
    table.setScalar(ctx.strNode, QStringLiteral("count"), {dNaN});
    // 20260913 ZJH M6d / A-28：分级四个字段一并预写。grade 用 NaN 不用 0——0 在 ISO 15415 里是
    // 「最差等级」这个有意义的读数，拿它表示「没评级」会被读成「评了级，很烂」
    table.setScalar(ctx.strNode, QStringLiteral("grade"), {dNaN});
    // 20261031 ZJH 各码等级、分项名、分项得分三个列表清空
    for (const char* szKey : {"grades", "gradeLabels", "gradeDetail"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("aborted"), {dNaN});   // 20260929 ZJH 没搜（出图 / 没输入）= NaN
    // 20261031 ZJH 没有输入图（上游没出图或键名写错）：报输入错误
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("DataCodeTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全部兜住，异常时作废模型
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 输入图
        // 20261031 ZJH 图幅，出图预检要用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);         // 20261031 ZJH 读码框跟随上游基准落到这一帧上
        // 20260905 ZJH 出图预检在生成区域、建模型之前：ROI 完全在图外时直接判业务 NG，不进 HDataCode2D 调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;         // 20261031 ZJH 叠加列表
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));  // 20261031 ZJH 先放读码框
        double dCount = dNaN;                 // 出图时留 NaN（没扫）；扫了就落成真实个数（含 0）
        QString strText;                      // 20261031 ZJH 首个码的码文
        // 20260905 ZJH codeType 没有 auto：符号类型在建模时就定死，不存在「判别出的实际类型」这回事
        // （brief 顶部核实块已对着 get_data_code_2d_results.html 核实：结果名里没有 symbol_type）。
        // 所以此处不像一维码那样区分「扫了/没扫」两条回填路径——不管扫没扫、读没读到，codeType 输出都是参数值本身，
        // 这是正确语义而非退化：出图分支也直接回填，保持字段「本轮用的是哪个符号类型」这个含义不变
        // 20260913 ZJH M6d / A-28：不再是常量——多类型清单下要回填**实际命中的那一个**。
        // 出图（根本没扫）时保留这个初值，与一维码「没扫也回填参数值」的口径一致
        QString strCodeType = m_params.codeType();
        QVariantList lstTexts;  // 20261031 ZJH 全部码文
        // 20260913 ZJH M6d / A-28
        double dGrade = dNaN;
        QVariantList lstGrades, lstGradeLabels, lstGradeDetail;  // 20261031 ZJH 各码等级、最差那个的分项名与分项得分
        bool bPatternOk = true;               // pattern 为空时不参与判定
        bool bGradeOk = true;                 // 分级没打开时不参与判定
        bool bCountOk = false;                // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bTextOk = true;                  // expectText 为空时不参与判定，视为通过
        double dAborted = dNaN;               // 20260929 ZJH 试过的模型里中止码的最大值（0 完成 / 1 超时 / 2 被中止）；没搜 = NaN
        int nUngradable = 0;                  // 20260929 ZJH 读出来但评不了级（HALCON 返回 -1）的码个数
        int nOutsideDropped = 0;              // 20260929 ZJH 读出来但码中心在读码区域外、被剔除的码个数（B5 更正）
        if (!bOutside) {                      // 20261031 ZJH 读码框中心在图内才读
            // 20260905 ZJH 类型变了必须重建：create_data_code_2d_model 建模时定死类型，运行时 SetDataCode2dParam
            // 换不了（与一维码 HBarCode 的关键差异——HBarCode 的码制在 FindBarCode 调用时临时传，运行时可切）。
            // 不重建的表现是「参数改回去了但就是读不出来」：第二次调用会拿着上一次的模型类型去读现在的图
            // 20260913 ZJH M6d / A-28：判据从「单个类型变了」升级成「整张清单变了」。
            // 清单一样就复用现有这一串模型；差一个字就整体重建——按下标逐个比对再增量重建，
            // 省下的那点时间换来的是一套「哪几个模型现在是新的」的状态，不值
            const QStringList lstWant = activeTypes(m_params);
            if (!m_bModelReady || m_lstModelTypes != lstWant) {  // 20261031 ZJH 第一次跑、作废过、或清单变了：整体重建
                QVector<HalconCpp::HDataCode2D> vecNew;          // 20261031 ZJH 新的模型串
                vecNew.reserve(lstWant.size());                  // 20261031 ZJH 按类型个数预留
                for (const QString& strType : lstWant) {         // 20261031 ZJH 每个类型建一个模型
                    HalconCpp::HDataCode2D modelNew;             // 20261031 ZJH 这个类型的模型
                    // 20261031 ZJH 按类型建模，其余参数留缺省
                    modelNew.CreateDataCode2dModel(strType.toStdString().c_str(), HalconCpp::HTuple(), HalconCpp::HTuple());
                    vecNew.push_back(modelNew);                  // 20261031 ZJH 收进新串
                }
                m_vecModels = vecNew;    // 20261031 ZJH 换上新模型串
                m_lstModelTypes = lstWant;                       // 20261031 ZJH 记下各模型的类型
                m_bModelReady = true;    // 20261031 ZJH 标记模型可用
                m_bParamsSent = false;   // 20260912 ZJH A3-T2：新句柄上什么都没设过，这一轮必须把整套参数发一遍
            }
            // 20260910 ZJH T2 P1 Task 7：原来在这里手写的 default_parameters / polarity / timeout 三行，
            // 连同新增的七个可选参数，一起挪进了本文件顶部的 configureModel()——applyParams 的「临时模型试下发」
            // 与这里的「真正下发」必须是同一份代码，否则「验的那套」与「跑的那套」会走岔（各自的取舍与
            // HALCON 偏差说明都搬到了 configureModel 与 sendParam 的注释里）。
            // 整套参数每轮重新下发，不是只在重建模型时下发一次，两个理由：
            //   ① load() 走的是 m_params.fromJson()，**不经过 applyParams**，模型上还留着上一套值；
            //   ② configureModel 第一步的 default_parameters 会把模型全部参数复位到档位默认，
            //      polarity/timeout 与七个可选参数必须跟在它后面重下发，缺一个就被复位掉。
            // 走 applyParams 进来的参数已经在临时模型上验过一遍，这里几乎不可能失败；真失败（只可能来自
            // load() 那条不经 HALCON 校验的路径）就转成 Failed 并带上点名参数与码制的报错，比闷头跑出错误结果强
            // 20260912 ZJH A3-T2：整套参数只在**变过**之后才下发。下面这段注释里「整套参数每轮重新下发」
            // 描述的是本次修改之前的行为，两条理由（load 不过 applyParams、default_parameters 会复位一切）
            // 现在由 m_bParamsSent 这一个标记同时满足：load 把它清掉，重建句柄也把它清掉，
            // 所以「标记为真」精确等价于「当前句柄上已经是这套参数、且 default_parameters 之后的都补齐了」。
            // 省下来的是每帧一次 default_parameters（这一族里最贵的调用）加 3–10 次 SetDataCode2dParam
            QString strConfigErr;
            if (!m_bParamsSent) {                     // 20261031 ZJH 参数变过或句柄新建过才下发
                for (int i = 0; i < m_vecModels.size(); ++i) {  // 20261031 ZJH 逐个模型下发整套参数
                    // 20261031 ZJH 下发被拒：作废模型并报运行失败
                    if (!configureModel(m_vecModels[i], m_params, m_lstModelTypes.value(i), &strConfigErr)) {
                        m_bModelReady = false;        // 20260910 ZJH 下发到一半失败，模型状态不明，下一轮重建
                        ctx.strError = strConfigErr;  // 20261031 ZJH 报文点名参数与码制
                        return abi::ToolStatus::Failed;  // 20261031 ZJH 按运行失败返回
                    }
                }
                m_bParamsSent = true;   // 20260912 ZJH A3-T2：整套发完才置位；上面失败时留假，下一轮连同句柄一起重来
            }
            const HalconCpp::HRegion roiReg = roiRegion(p);   // 20260929 ZJH 读码区域：裁域与「码中心在不在框内」共用这一份
            HalconCpp::HImage roiImg = img.ReduceDomain(roiReg);  // 20261031 ZJH 只在读码框内找码（非 const，后面可能转 8 位）
            // 20260929 ZJH 16 位图：find_data_code_2d 只收 byte（文档），16 位图原来在这里抛 HALCON #9001、整节点 Failed（16 位守护扫描扫出来的）。
            // 非 byte 图按 ROI 内「最小..最大拉到 0..255」转成 8 位再读（码只看相对明暗）；ISO 15415 分级也就在这份 8 位副本上算——
            // 对比度一档因此是相对值（uint2 里装的是 10 / 12 / 16 位不可知，没有「真实位深」可按）
            if (QString::fromUtf8(roiImg.GetImageType()[0].S().Text()) != QLatin1String("byte"))
                roiImg = roiImg.ScaleImageMax().ConvertImageType("byte");
            HalconCpp::HTuple htHandles, htDecoded;  // 20261031 ZJH 命中模型给的结果句柄与码文
            // 20260905 ZJH HALCON 偏差（HDataCode2D.h + find_data_code_2d.html 双重确认，brief 顶部核实块同款）：
            // FindDataCode2d 的 (HTuple,HTuple,HTuple*,HTuple*) 重载返回 HXLDCont（不是一维码 FindBarCode 的 HRegion）——
            // 文档明确"for every successfully decoded symbol"才返回一条 XLD 轮廓，即 SymbolXLDs 的对象数与
            // DecodedDataStrings 的元素数一一对应，不含解码失败的候选，取轮廓要用 HXLDCont::GetContourXld，
            // 不是 HRegion::GetRegionContour
            //
            // 20260905 ZJH 与 brief 示意代码的实测确认偏差（Step 2 多码 texts 用例暴露）：brief Step 5 给的写法用
            // 空 GenParamName/GenParamValue 调 FindDataCode2d，会让搜索在找到第 1 个符号后就停（依据与取值见上方
            // kMaxSearchSymbols 定义处的注释），与 brief 自己要求的「count==2、texts 长度 2」多码用例矛盾
            const HalconCpp::HTuple htFindParamName("stop_after_result_num");
            // 20260910 ZJH T2 P1 Task 7：提前停止个数。用户填了非 0 就照他给的数——「一个画面上只关心第 1 个码」
            // 是产线常见诉求，解到就停能省掉后面所有搜索通道的时间；填 0（缺省）沿用 kMaxSearchSymbols 的兜底上限，
            // 与 Task 6 行为一致。这个键**不能**跟 countMax 挂钩：countMax 是判定阈值，stop 是搜索预算，
            // 混为一谈会让「countMax=1 时 count 仍是 2」那条既有用例失真（判定与物理计数是两回事）
            const HalconCpp::HTuple htFindParamValue(m_params.stopAfterResultNum() > 0
                                                     ? static_cast<Hlong>(m_params.stopAfterResultNum())
                                                     : kMaxSearchSymbols);
            // 20260913 ZJH M6d / A-28：按清单顺序试，**第一个读到就收手**，不把各类型的结果并起来。
            // 并起来会重复计数：GS1 DataMatrix 与 Data Matrix ECC 200 读的是同一个物理符号
            // （码文还不一样——GS1 那档会按应用标识符拆开），并集里它会变成两个码，count 判定当场失真。
            // 「第一个读到就收手」也让节拍有上界可算：命中越靠前越快，最坏是清单长度遍
            // 20260913 ZJH **默认构造的 HXLDCont 不是「空对象」而是未初始化句柄**，后面 CountObj() 会当场抛异常。
            // 与 M6c 斑点那次 HRegion 的坑同源（那边的解法是 GenEmptyRegion），这里用 GenEmptyObj。
            // 一个码都没读到是产线常态，绝不能变成一次 Failed（故障色）
            HalconCpp::HXLDCont symbols;
            symbols.GenEmptyObj();  // 20261031 ZJH 零个对象起步
            int nHitModel = -1;     // 20261031 ZJH 命中的模型下标，-1 表示还没读到
            // 20261031 ZJH 按清单顺序逐个模型试读，第一个读到就收手
            for (int i = 0; i < m_vecModels.size(); ++i) {
                HalconCpp::HTuple htH, htD;  // 20261031 ZJH 这个模型的结果句柄与码文
                // 20261031 ZJH 在读码框内找码，搜索上限按提前停止个数
                const HalconCpp::HXLDCont sym = m_vecModels[i].FindDataCode2d(roiImg, htFindParamName, htFindParamValue, &htH, &htD);
                // 20260929 ZJH 讲义精读 P2：每试一个模型都问一句中止没有（文档：超时只返回中止前读到的码、不报错）。
                // 多类型清单下取最大值——任何一个类型没搜完，「没读到」就可能只是没来得及
                double dAb = 0.0;  // 这个模型的中止码；取不到按「完成」算
                try {              // 20261031 ZJH 问一句这次搜索有没有中止
                    // 20261031 ZJH 取「general」组的「aborted」结果
                    const HalconCpp::HTuple htAb = m_vecModels[i].GetDataCode2dResults(HalconCpp::HTuple("general"), HalconCpp::HTuple("aborted"));
                    if (htAb.Length() > 0) dAb = htAb[0].D();  // 20261031 ZJH 有结果才取
                } catch (HalconCpp::HException&) {             // 20261031 ZJH 问不到就按完成算
                    // 20260929 ZJH 这只是一项辅助说明，问不到不能让整个节点 Failed（读码本身已经完成）
                }
                dAborted = std::isnan(dAborted) ? dAb : std::max(dAborted, dAb);  // 20261031 ZJH 多个模型取最大的中止码
                // 20260929 ZJH 讲义精读 P5 更正（B5）：文档「In rare cases, 2D codes may be found outside the domain」，
                // hrun 实测框只罩码左边 30–50% 时整个码照样读出、码中心在框外——挨着放的两个框会读到隔壁的码。
                // 按**码中心落在读码区域内**过滤；过滤完一个都不剩的类型不算「读到」，接着试清单里的下一个类型
                if (htD.Length() > 0) {
                    HalconCpp::HTuple htRc, htCc;  // 每个码轮廓的重心
                    sym.AreaCenterPointsXld(&htRc, &htCc);  // 20261031 ZJH 求各码轮廓的重心
                    HalconCpp::HTuple htKeepH, htKeepD;  // 留下来的结果句柄与码文
                    HalconCpp::HXLDCont keepSym;         // 留下来的码轮廓
                    keepSym.GenEmptyObj();               // 零个对象起步（默认构造是未初始化句柄）
                    bool bFirstKeep = true;              // 20261031 ZJH 下一个留下的码是不是第一个
                    int nOutsideHere = 0;                // 这个类型剔掉几个
                    // 20260929 ZJH 逐个码判中心（轮廓数与码文数一一对应，文档：每个解出的码一条轮廓）
                    for (Hlong k = 0; k < htD.Length(); ++k) {
                        // 20261031 ZJH 码中心落在读码区域内才留
                        const bool bInside = k < htRc.Length()
                            && roiReg.TestRegionPoint(HalconCpp::HTuple(htRc[k].D()), HalconCpp::HTuple(htCc[k].D())) == 1;
                        if (!bInside) { ++nOutsideHere; continue; }             // 20261031 ZJH 框外的码：计数后跳过
                        htKeepH.Append(htH[k]);  // 20261031 ZJH 留下它的结果句柄
                        htKeepD.Append(htD[k]);  // 20261031 ZJH 留下它的码文
                        const HalconCpp::HXLDCont one = sym.SelectObj(k + 1);   // SelectObj 从 1 起
                        // 20261031 ZJH 第一个直接用，之后逐个拼接
                        keepSym = bFirstKeep ? one : HalconCpp::HXLDCont(keepSym.ConcatObj(one));
                        bFirstKeep = false;      // 20261031 ZJH 已经留过一个了
                    }
                    nOutsideDropped += nOutsideHere;  // 20261031 ZJH 累计框外剔掉的个数
                    // 20261031 ZJH 过滤后还剩码：这个类型算读到，记下结果并收手
                    if (htKeepD.Length() > 0) { symbols = keepSym; htHandles = htKeepH; htDecoded = htKeepD; nHitModel = i; break; }
                }
            }
            // 一个都没读到时，符号轮廓与句柄留空，类型回填**清单里的第一个**（现场至少知道它试的是什么）
            if (nHitModel < 0) nHitModel = 0;
            strCodeType = m_lstModelTypes.value(nHitModel, m_params.codeType());  // 20261031 ZJH 回填命中（或清单第一个）的类型
            dCount = static_cast<double>(htDecoded.Length());                     // 20261031 ZJH 读到的码数
            // 20261031 ZJH 码文逐个转成 QString
            for (Hlong i = 0; i < htDecoded.Length(); ++i) lstTexts.push_back(QString::fromUtf8(htDecoded[i].S().Text()));
            strText = lstTexts.isEmpty() ? QString() : lstTexts.front().toString();  // 20261031 ZJH 首个码文，一个都没有就是空串
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());  // 20261031 ZJH 个数判定
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());    // 20261031 ZJH 填了比对文本才比，首个码文须逐字相同
            // 20260913 ZJH M6d / A-28：码文正则（已在 fromSet 里包成锚定式并编译好）。
            // 一个码都没读到时 strText 是空串，空串不该被任何正则判为合格，所以先看 dCount
            if (!m_params.pattern().isEmpty())
                bPatternOk = (dCount >= 1.0) && m_params.patternRe().match(strText).hasMatch();
            // 20260913 ZJH M6d / A-28：ISO 15415 分级。CandidateHandle 用的是 FindDataCode2d 出参给的
            // **结果句柄**（htHandles），不是下标——与一维码 get_bar_code_result 吃候选号那套不同
            if (m_params.gradeIso15415() && dCount >= 1.0) {
                Hlong nWorst = -1;  // 20261031 ZJH 最差那个码的下标，-1 表示一个都没评出来
                for (Hlong i = 0; i < htHandles.Length(); ++i) {  // 20261031 ZJH 逐个结果句柄取总评
                    double dOne = dNaN;  // 20261031 ZJH 这个码的总评，评不了留 NaN
                    try {                // 20261031 ZJH 单个码评不了只影响它自己
                        // 20261031 ZJH 用结果句柄向命中的模型取 ISO 15415 等级元组
                        const HalconCpp::HTuple htQ = m_vecModels[nHitModel].GetDataCode2dResults(
                            HalconCpp::HTuple(htHandles[i]), HalconCpp::HTuple("quality_isoiec15415"));
                        if (htQ.Length() > 0) dOne = htQ[0].D();   // 第一元恒为总评
                        // 20260929 ZJH 讲义精读 P2：文档——符号连同静区不全在图内时（参考算法下模块 < 4 px 时也是）
                        // 等级返回 -1.0。它不是「比 0 还差的等级」而是「评不了」：按 NaN 处理，与评级抛异常同一口径，
                        // 不进最差符号的选择、不进 SPC；计数留给检查项说明原因
                        if (dOne < 0.0) { dOne = dNaN; ++nUngradable; }
                    } catch (HalconCpp::HException&) {  // 20261031 ZJH 评不了级
                        // 评不了级（类型不支持、或这一个符号没进 persistence 缓存）**不让整个节点失败**：
                        // 读码本身成功了，失败的只是一项辅助评估。等级留 NaN，挂了下限自然判 NG
                        dOne = dNaN;
                    }
                    lstGrades.push_back(dOne);  // 20261031 ZJH 记下这个码的总评
                    // 20261031 ZJH 有效且更差就记成最差
                    if (!std::isnan(dOne) && (std::isnan(dGrade) || dOne < dGrade)) { dGrade = dOne; nWorst = i; }
                }
                if (nWorst >= 0) {              // 20261031 ZJH 至少评出一个才取分项
                    try {                       // 20261031 ZJH 分项取不到就留空
                        // 20261031 ZJH 最差那个码的分项名
                        const HalconCpp::HTuple htLabels = m_vecModels[nHitModel].GetDataCode2dResults(
                            HalconCpp::HTuple(htHandles[nWorst]), HalconCpp::HTuple("quality_isoiec15415_labels"));
                        // 20261031 ZJH 同一个码的分项得分（首项是总评）
                        const HalconCpp::HTuple htVals = m_vecModels[nHitModel].GetDataCode2dResults(
                            HalconCpp::HTuple(htHandles[nWorst]), HalconCpp::HTuple("quality_isoiec15415"));
                        // 20261031 ZJH 分项名逐个拷进列表
                        for (Hlong i = 0; i < htLabels.Length(); ++i) lstGradeLabels.push_back(QString::fromUtf8(htLabels[i].S().Text()));
                        // 20261031 ZJH 分项得分逐个拷进列表
                        for (Hlong i = 0; i < htVals.Length(); ++i) lstGradeDetail.push_back(htVals[i].D());
                    } catch (HalconCpp::HException&) { }  // 20261031 ZJH 取不到分项就留空
                }
                bGradeOk = abi::CheckItem::inRange(dGrade, m_params.gradeMin(), 1e9);  // 20261031 ZJH 等级下限判定，NaN 判不合格
            } else if (m_params.gradeIso15415()) {  // 20261031 ZJH 开了分级但一个码都没读到
                bGradeOk = false;   // 开了分级却一个码都没读到：等级是 NaN，这一条不该判过
            }
            // 20260905 ZJH 叠加每个解码符号的轮廓：颜色跟着「本轮整体判定」走，不按符号单独分色——
            // 通过/不通过是 count/码文比对判定项的事，不是单个符号自己的事（与一维码同一取舍）
            const bool bSymbolOk = bCountOk && bTextOk && bPatternOk && bGradeOk;
            const Hlong nSymbols = symbols.CountObj();  // 20261031 ZJH 符号轮廓个数
            for (Hlong i = 0; i < nSymbols; ++i) {      // 20261031 ZJH 逐个符号画轮廓
                // 20260905 ZJH HALCON 偏差（HXLDCont.h 确认，与 BlobTool/BarCodeTool 同款）：SelectObj 的单对象重载是
                // Hlong 下标，HALCON 对象数组从 1 起（select_obj 算子文档），循环变量要 i+1
                const HalconCpp::HXLDCont single = symbols.SelectObj(i + 1);
                HalconCpp::HTuple htContourRow, htContourCol;  // 20261031 ZJH 轮廓点的行列
                single.GetContourXld(&htContourRow, &htContourCol);  // 20261031 ZJH 取 XLD 轮廓点
                // 20261031 ZJH 轮廓折线，按整体判定取色
                abi::OverlayItem contour; contour.kind = abi::OverlayKind::Polyline; contour.color = bSymbolOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档里标 real 的出参也可能把恰好整数的值存成 int）。
                // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                // reserve 这一半没有这个前提，是纯收益，予以保留
                const Hlong nPts = htContourRow.Length();
                contour.pts.reserve(static_cast<int>(nPts));  // 20261031 ZJH 先按点数预留
                // 20261031 ZJH 轮廓点逐个拷进叠加（列为 x、行为 y）
                for (Hlong j = 0; j < nPts; ++j) contour.pts.push_back(QPointF(htContourCol[j].D(), htContourRow[j].D()));
                if (contour.pts.size() >= 2) ov.push_back(contour);  // 20261031 ZJH 至少两点才画
            }
        }
        const bool bOk = bCountOk && bTextOk && bPatternOk && bGradeOk;  // 20261031 ZJH 四条判定都过才合格
        table.setScalar(ctx.strNode, QStringLiteral("grade"), {dGrade});  // 20261031 ZJH 发布最差总评
        table.setScalar(ctx.strNode, QStringLiteral("grades"), lstGrades);  // 20261031 ZJH 发布各码等级
        table.setScalar(ctx.strNode, QStringLiteral("gradeLabels"), lstGradeLabels);  // 20261031 ZJH 发布分项名
        table.setScalar(ctx.strNode, QStringLiteral("gradeDetail"), lstGradeDetail);  // 20261031 ZJH 发布分项得分
        table.setScalar(ctx.strNode, QStringLiteral("text"), {strText});              // 20261031 ZJH 发布首个码文
        table.setScalar(ctx.strNode, QStringLiteral("texts"), lstTexts);              // 20261031 ZJH 发布全部码文
        table.setScalar(ctx.strNode, QStringLiteral("codeType"), {strCodeType});      // 20261031 ZJH 发布类型：读到时是命中的那个，没读到是清单第一个，没扫是单选值
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});       // 20261031 ZJH 发布个数
        table.setScalar(ctx.strNode, QStringLiteral("aborted"), {dAborted});   // 20260929 ZJH 0 完成 / 1 超时 / 2 被中止；没搜 NaN
        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项列表，按开关追加
        abi::CheckItem itCount;         // 20261031 ZJH 检查项一：个数（恒出）
        // 20261031 ZJH 名称与来源字段
        itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        // 20261031 ZJH 读数、上下限与是否合格
        itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
        // 20260929 ZJH 讲义精读 P2：个数不达标而搜索中止过——点明是「没搜完」不是「图里没有」。
        // 个数达标时不提：缺省 stop_after_result_num 很大，读到要的码之后还会接着找，超时在那时是无害的
        if (!bCountOk && dAborted > 0.0) {
            // 20261031 ZJH 中止码 2 是被外部中止，否则是超时，各给一句说明
            itCount.strNote = dAborted >= 2.0
                ? QCoreApplication::translate("DataCodeTool", "搜索被外部中止，读到的只是中止前的部分结果")
                : QCoreApplication::translate("DataCodeTool", "搜索超时中止（解码超时 %1 ms 用完），读到的只是中止前的部分结果："
                                 "调大「解码超时」、缩小读码区域，或降一档识别档位").arg(m_params.timeoutMs());
        }
        // 20260929 ZJH B5 更正：剔掉过框外的码就说一声——现场看到「个数 0」，得知道是框没罩住码心，不是图里没码
        if (nOutsideDropped > 0) {
            // 20261031 ZJH 说明框外读到几个码、怎么办
            const QString strOutside = QStringLiteral("框外还读到 %1 个码（码中心不在读码区域内，已剔除）：要读它就把区域挪过去罩住码心")
                                           .arg(nOutsideDropped);
            // 20261031 ZJH 已有说明就接在后面
            itCount.strNote = itCount.strNote.isEmpty() ? strOutside : itCount.strNote + QCoreApplication::translate("DataCodeTool", "；") + strOutside;
        }
        items.push_back(itCount);  // 20261031 ZJH 加进列表
        // 20260905 ZJH 比对文本只在 expectText 非空时加这一项：留空表示不比对，不该产出一条恒真的判定项占地方
        if (!m_params.expectText().isEmpty()) {
            abi::CheckItem itText;  // 20261031 ZJH 检查项：码文比对
            // 20261031 ZJH 名称与来源字段（码文）
            itText.strName = QStringLiteral("码文比对"); itText.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20260905 ZJH dMin=1.0、dMax=1e9（一维码评审 Ruling 29 修复后的编码，Task 6 沿用）：这里只是「相等与否」
            // 的 0/1 标记，不是真的有上限；dMax=dMin=1 会在面板显示成「1.000 / 1.000–1.000」，看着像精密度量容差区间，
            // 不可读。dMax=1e9 让 CheckItem::unlimited(1e9) 为真，面板对上限显示「—」，整行读作「码文比对 1.000 ≥1 ✓」
            itText.dValue = bTextOk ? 1.0 : 0.0; itText.dMin = 1.0; itText.dMax = 1e9; itText.bOk = bTextOk;
            items.push_back(itText);  // 20261031 ZJH 加进列表
        }
        // 20260913 ZJH M6d / A-28：两条都只在开启时出现（与「比对文本留空就不出项」同一条口径），
        // 且追加在既有两条之后——检查项的行序在配方之间要稳定
        if (!m_params.pattern().isEmpty()) {
            abi::CheckItem itPat;  // 20261031 ZJH 检查项：码文正则
            // 20261031 ZJH 名称与来源字段（码文）
            itPat.strName = QStringLiteral("码文正则"); itPat.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20261031 ZJH 0 与 1 的标记，下限 1、上限取哨兵
            itPat.dValue = bPatternOk ? 1.0 : 0.0; itPat.dMin = 1.0; itPat.dMax = 1e9; itPat.bOk = bPatternOk;
            items.push_back(itPat);  // 20261031 ZJH 加进列表
        }
        if (m_params.gradeIso15415()) {  // 20261031 ZJH 开了分级才出等级这一条
            abi::CheckItem itGrade;      // 20261031 ZJH 检查项：质量等级
            // 20261031 ZJH 名称与来源字段（最差总评）
            itGrade.strName = QStringLiteral("质量等级"); itGrade.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("grade"));
            // 20261031 ZJH 读数与下限，上限取哨兵
            itGrade.dValue = dGrade; itGrade.dMin = m_params.gradeMin(); itGrade.dMax = 1e9; itGrade.bOk = bGradeOk;
            // 20260929 ZJH 讲义精读 P2：有码评不了级时说清原因（HALCON 返回 -1 的两种情形都写上）
            if (nUngradable > 0) {
                // 20261031 ZJH 说明不可分级的个数与两种原因
                itGrade.strNote = QCoreApplication::translate("DataCodeTool", "%1 个码不可分级：HALCON 返回 -1（符号连同静区不全在图内，或模块小于 4 px）——"
                                                 "读码区域与图像边缘都要给静区留余量").arg(nUngradable);
            }
            items.push_back(itGrade);  // 20261031 ZJH 加进列表
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 发布检查项
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 发布叠加：读码框与符号轮廓
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 发布判定结果
        return abi::ToolStatus::Ok;          // 20261031 ZJH 本帧读码完成
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常
        m_bModelReady = false;   // 20260905 ZJH 模型状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按运行失败返回
    }
}
}
