#include "BarCodeTool.h"
#include <QRegularExpression>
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
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（仅轴对齐矩形一种来源）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedRect;
// 20261031 ZJH 薄包装：读码框过上游基准，算出这一帧的中心、角度与半长
inline PlacedRoi placeRoi(const BarCodeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeRect1Roi(roi, hoBase); }
// 20260910 ZJH T2 P1：codeTypes 非空时覆盖单选的 codeType，FindBarCode 的 CodeType 参数接 HTuple 多值——
// HBarCode.h 确认重载 (const HImage&, const HTuple& CodeType, HTuple* DecodedDataStrings)；const char* 单值
// 会隐式转成单元素 HTuple，命中同一个重载，所以单选/多选走的是同一条调用路径，不用分支
HalconCpp::HTuple codeTypeTuple(const BarCodeParams& params) {
    const QStringList lstCodeTypes = params.codeTypeList();   // 20261031 ZJH 多码制清单
    HalconCpp::HTuple ht;  // 20261031 ZJH 交给 find_bar_code 的码制元组
    if (lstCodeTypes.isEmpty()) {  // 20261031 ZJH 没填清单
        ht.Append(params.codeType().toStdString().c_str());   // 空清单：沿用原有单选 codeType（含 "auto"）
    } else {                       // 20261031 ZJH 填了清单：逐项追加
        for (const QString& strType : lstCodeTypes) ht.Append(strType.toStdString().c_str());  // 20261031 ZJH 每个码制一项
    }
    return ht;  // 20261031 ZJH 交回码制元组
}
}
// 20261031 ZJH 声明输出字段：码文、码制、个数、ISO 15416 等级与分项，以及通过、检查项、叠加
QVector<abi::FieldDesc> BarCodeTool::outputFields() const {
    // 20260910 ZJH T2 P1：types（全部码制）与 texts 按下标一一对应——多码制清单场景下每个候选符号的实际
    // 解码码制可能不同（EAN-13、Code 128 混合出现），单一的 codeType 标量字段不够用，加一个多行列表
    return {field("text", "码文", QMetaType::QString), listField("texts", "全部码文", QMetaType::QString, "", "code"),
            field("codeType", "码制", QMetaType::QString), listField("types", "全部码制", QMetaType::QString, "", "code"), field("count", "个数", QMetaType::Double),
            // 20260913 ZJH M6d / A-27：ISO 15416 分级。grade 是**最差那个符号**的总评（0–4）；
            // gradeLabels/gradeDetail 是那个符号的分项名与分项得分——一个总分只告诉你「不行」，
            // 分项才告诉你该去修打印头、换标签料还是调光
            field("grade", "质量等级", QMetaType::Double), listField("grades", "全部等级", QMetaType::Double, "", "code"),
            listField("gradeLabels", "分项名", QMetaType::QString, "", ""), listField("gradeDetail", "分项得分", QMetaType::Double, "", ""),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 每帧执行：读码框过基准，在框内读码，再判个数、码文比对、正则与质量等级
abi::ToolStatus BarCodeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先清成缺省：未通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("text"), {QString()});    // 20261031 ZJH 码文清成空串
    table.setScalar(ctx.strNode, QStringLiteral("texts"), {});            // 20261031 ZJH 全部码文清空
    table.setScalar(ctx.strNode, QStringLiteral("codeType"), {QString()});  // 20261031 ZJH 码制清成空串
    // 20260910 ZJH T2 P1：types 每次 run 开头先置空列表（在场性——字段先存在，跑完覆盖成真值或保持空）
    table.setScalar(ctx.strNode, QStringLiteral("types"), {});
    // 20260905 ZJH count 的语义不是「有没有数据」而是「个数」：读不到码时真实值是 0，不是 NaN；
    // 只有 ROI 出图（根本没扫）时才是 NaN。此处先置 NaN 是「还没跑」的初值，跑完后按分支落成 0 或 NaN
    table.setScalar(ctx.strNode, QStringLiteral("count"), {dNaN});
    // 20260913 ZJH M6d / A-27：分级四个字段一并纳入在场性预写。grade 用 NaN 而不是 0——
    // 0 在 ISO 15416 里是「最差等级」这个**有意义的读数**，拿它表示「没评级」会被误读成「评了级，很烂」
    table.setScalar(ctx.strNode, QStringLiteral("grade"), {dNaN});
    // 20261031 ZJH 各码等级、分项名、分项得分三个列表清空
    for (const char* szKey : {"grades", "gradeLabels", "gradeDetail"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    // 20261031 ZJH 没有输入图（上游没出图或键名写错）：报输入错误
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("BarCodeTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全部兜住，异常时作废模型
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 输入图
        // 20261031 ZJH 图幅，出图预检要用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);         // 20261031 ZJH 读码框跟随上游基准落到这一帧上
        // 20260905 ZJH 出图预检在生成区域、建模型之前：ROI 完全在图外时直接判业务 NG，不进 HBarCode 调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;         // 20261031 ZJH 叠加列表
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));  // 20261031 ZJH 先放读码框
        double dCount = dNaN;                 // 出图时留 NaN（没扫）；扫了就落成真实个数（含 0）
        QString strText;                      // 20261031 ZJH 首个码的码文
        // 20260906 ZJH Minor 1：codeType 默认回填参数值（auto 时就是字面的 "auto"）——修复前只在
        // 「扫了但没读到码」这半条路径回填（见下面 dCount<1.0 分支），出图（bOutside，根本没扫）分支原来
        // 落空串，与 DataCodeTool::run 里 strCodeType 初值的口径（那一处本就是"不管扫没扫、读没读到都回填参数值"）不一致，
        // BarCodeTool 自己的注释也写着"没读到码时回填参数值"却漏了出图这一半。声明时就填好默认值，
        // 出图分支不进 if(!bOutside) 那段逻辑，自然保留这个默认值，两个算子口径统一
        QString strCodeType = m_params.codeType();
        QVariantList lstTexts;                // 20261031 ZJH 全部码文
        QVariantList lstTypes;                // 20260910 ZJH T2 P1：全部候选的实际解码码制，与 lstTexts 按下标一一对应
        bool bCountOk = false;                // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bTextOk = true;                  // expectText 为空时不参与判定，视为通过
        // 20260913 ZJH M6d / A-27
        double dGrade = dNaN;                 // 最差符号的 ISO 15416 总评
        QVariantList lstGrades, lstGradeLabels, lstGradeDetail;  // 20261031 ZJH 各码等级、最差那个的分项名与分项得分
        bool bPatternOk = true;               // pattern 为空时不参与判定
        bool bGradeOk = true;                 // 分级没打开时不参与判定
        if (!bOutside) {                      // 20261031 ZJH 读码框中心在图内才读
            // 20260905 ZJH 句柄只建一次：CreateBarCodeModel 的开销远大于 SetBarCodeParam，参数每轮可能被属性表热改，
            // 所以模型缓存在成员里、参数每轮下发（与 04找圆 的 HMetrologyModel 缓存同一手法）
            if (!m_bModelReady) {
                m_model.CreateBarCodeModel(HalconCpp::HTuple(), HalconCpp::HTuple());  // 20261031 ZJH 建一个缺省参数的一维码模型
                m_bModelReady = true;    // 20261031 ZJH 标记已建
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
                htElemNames.Append("element_size_min");  // 20261031 ZJH 最小模块宽
                htElemValues.Append(m_params.elementSizeMin());  // 20261031 ZJH 取参数里的最小模块宽（像素）
                htElemNames.Append("element_size_max");          // 20261031 ZJH 最大模块宽
                htElemValues.Append(m_params.elementSizeMax());  // 20261031 ZJH 取参数里的最大模块宽（像素）
                m_model.SetBarCodeParam(htElemNames, htElemValues);  // 20261031 ZJH 两个一起下发
                m_model.SetBarCodeParam("timeout", static_cast<double>(m_params.timeoutMs()));  // 20261031 ZJH 解码超时（毫秒）
                // 20260910 ZJH T2 P1 的四个解码参数与上面两个同处下发。
                // 20260912 ZJH A3-T2 订正：原注释写「每轮都下发」，那是本次修改之前的行为；现在是「参数变过才发」，
                // 热改仍然即时生效——applyParams 会把 m_bParamsSent 清掉，下一帧就走进这个分支
                m_model.SetBarCodeParam("orientation", m_params.orientation());
                m_model.SetBarCodeParam("orientation_tol", m_params.orientationTol());  // 20261031 ZJH 方向容差
                m_model.SetBarCodeParam("meas_thresh", m_params.measThresh());          // 20261031 ZJH 量测阈值
                // 20260912 ZJH A1-T2：stop_after_result_num 改成**无条件下发**。原来只在 > 0 时下发，理由是
                // 「不猜测字面值 0 在 HALCON 内部如何解释」——这个顾虑现已由官方文档消除：set_bar_code_param.html
                // 原文「Number of successfully decoded bar codes after which the decoding will stop. If this
                // parameter is not set (has a value of 0), all bar code candidates are decoded.」0 本来就是
                // HALCON 自己表示「解全部」的取值，与本项目的哨兵**恰好同义**。
                // 不下发的真实后果：模型句柄缓存在成员里不重建，这一轮没写的键保持上一轮的值——用户把提前停止
                // 从 N 改回「不限」后，模型永久停在 N，现场表现是「明明关掉了提前停止，能读到的码数一直少一个，
                // 重启软件才恢复」。RED 实测改回 0 后 count 仍是 1，见 TestBarCode.cpp 的 A1 用例
                m_model.SetBarCodeParam("stop_after_result_num", static_cast<double>(m_params.stopAfterResultNum()));
                // 20260913 ZJH M6d / A-27：评级的前置条件。set_bar_code_param.html 原文——persistence 置 1 才会
                // 「store some intermediate results during bar code decoding. These results are required if the
                // bar code print quality has to be assessed」。**关掉时必须显式写 0**，不能只在开启时写：
                // 句柄缓存在成员里不重建，上一轮开过评级、这一轮关掉却不下发的话，persistence 会永久留在 1，
                // 现场表现是「分级开关关了，节拍却一直下不来」——与 stop_after_result_num 那条是同一个坑
                m_model.SetBarCodeParam("persistence", m_params.gradeIso15416() ? 1.0 : 0.0);
                if (m_params.gradeIso15416())  // 20261031 ZJH 开了分级才下发白参考
                    m_model.SetBarCodeParam("quality_isoiec15416_reflectance_reference",
                                            static_cast<double>(m_params.reflectanceRef()));
                m_bParamsSent = true;   // 20260912 ZJH A3-T2：全部发完才置位；中途抛异常时标记留假，下一轮重发
            }
            const HalconCpp::HRegion reg = roiRegion(p);  // 20261031 ZJH 按这一帧的位姿生成读码区域
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);  // 20261031 ZJH 只在读码框内找码
            HalconCpp::HTuple htDecoded;                  // 20261031 ZJH 解出的码文
            // 20260905 ZJH HALCON 偏差（HBarCode.h + find_bar_code.html 双重确认）：FindBarCode 的返回值（SymbolRegions）
            // 是 HRegion，不是 HXLDCont——brief 原稿把它写成 HXLDCont 是错的，find_bar_code 算子文档明确 SymbolRegions
            // 的类型是 region，取轮廓要用 HRegion::GetRegionContour（与 BlobTool 处理连通域轮廓同一手法），不是
            // HXLDCont::GetContourXld。DecodedDataStrings 用 HTuple* 出参（不用 HString* 的单值重载）：codeType 一次
            // 可能读出多个码，HString* 那个重载只接受单值结果，多码场景会在运行期报错
            // 20260910 ZJH T2 P1：CodeType 参数改传 codeTypeTuple()——codeTypes 清单非空时是多值 HTuple，
            // 空清单退化成 m_params.codeType() 的单值 HTuple，两种情况都命中 FindBarCode(HTuple,HTuple*) 那个重载
            const HalconCpp::HRegion symbols = m_model.FindBarCode(roiImg, codeTypeTuple(m_params), &htDecoded);
            dCount = static_cast<double>(htDecoded.Length());  // 20261031 ZJH 读到的码数
            // 20261031 ZJH 码文逐个转成 QString
            for (Hlong i = 0; i < htDecoded.Length(); ++i) lstTexts.push_back(QString::fromUtf8(htDecoded[i].S().Text()));
            strText = lstTexts.isEmpty() ? QString() : lstTexts.front().toString();  // 20261031 ZJH 首个码文，一个都没有就是空串
            if (dCount >= 1.0) {  // 20261031 ZJH 至少读到一个码
                // 20260905 ZJH codeType=auto 时回填实际码制：get_bar_code_result 的 ResultName 支持 'decoded_types'
                // （HALCON 文档 get_bar_code_result.html 确认，专为 autodiscrimination 场景设计，返回解码结果的实际
                // 码制字符串），比回填参数值（永远是 'auto'，对现场没有信息量）更有用；候选号 0 对应首个解码符号，
                // 与 text 只取首个码文的口径一致
                const HalconCpp::HTuple htTypes = m_model.GetBarCodeResult(HalconCpp::HTuple(static_cast<Hlong>(0)), "decoded_types");
                // 20261031 ZJH 首个码的实际码制，取不到就回填参数值
                strCodeType = htTypes.Length() > 0 ? QString::fromUtf8(htTypes[0].S().Text()) : m_params.codeType();
                // 20260910 ZJH T2 P1：types 输出——CandidateHandle="all" 一次性取回全部候选的 decoded_types，
                // 候选号从 0 起、顺序与 FindBarCode 输出的 DecodedDataStrings（htDecoded/lstTexts）一致
                // （HALCON get_bar_code_result.html 确认），下标天然与 texts 对应，不用额外拼下标
                const HalconCpp::HTuple htTypesAll = m_model.GetBarCodeResult("all", "decoded_types");
                // 20261031 ZJH 全部候选的实际码制，与码文按下标对应
                for (Hlong i = 0; i < htTypesAll.Length(); ++i) lstTypes.push_back(QString::fromUtf8(htTypesAll[i].S().Text()));
                if (m_params.gradeIso15416()) {  // 20261031 ZJH 开了分级才评
                    // 20260913 ZJH M6d / A-27：逐个候选取总评，取**最差**的那个作为 grade——
                    // 「这个件上每一个码都得能读」才是现场要的保证，取平均或取第一个都会把一个坏码藏起来。
                    // 用 float_grades 不用整数档：get_bar_code_result.html 原文，它「returns the grades in
                    // accordance with the standard with one decimal place」，判定阈值要的是 3.5 这种分辨率，
                    // 整数档会把 3.4 和 3.0 都报成 3
                    Hlong nWorst = -1;
                    for (Hlong i = 0; i < htDecoded.Length(); ++i) {  // 20261031 ZJH 逐个码取总评
                        double dOne = dNaN;  // 20261031 ZJH 这个码的总评，评不了留 NaN
                        try {                // 20261031 ZJH 单个码评不了只影响它自己
                            // 20261031 ZJH 第 i 个候选的一位小数等级元组
                            const HalconCpp::HTuple htQ = m_model.GetBarCodeResult(
                                HalconCpp::HTuple(i), "quality_isoiec15416_float_grades");
                            // 元组第一元恒为总评（get_bar_code_result.html：「The first tuple element always
                            // contains the overall print quality of the symbol」），其余是分项
                            if (htQ.Length() > 0) dOne = htQ[0].D();
                        } catch (HalconCpp::HException&) {  // 20261031 ZJH 评不了级
                            // 20260913 ZJH 评不了级（码制不支持、或这一个符号没进 persistence 缓存）**不让整个节点失败**：
                            // 读码本身是成功的，失败的只是一项辅助评估。等级留 NaN，挂了下限自然判 NG——
                            // 「你要的保证给不出来就不该说 OK」，但也不该把产线停在一个故障色上
                            dOne = dNaN;
                        }
                        lstGrades.push_back(dOne);  // 20261031 ZJH 记下这个码的总评
                        // 20261031 ZJH 有效且更差就记成最差
                        if (!std::isnan(dOne) && (std::isnan(dGrade) || dOne < dGrade)) { dGrade = dOne; nWorst = i; }
                    }
                    // 20260913 ZJH 只有**存在可评的符号**时才取分项：nWorst 留 -1 说明一个都没评出来，
                    // 此时拿任意候选去问分项名只会再抛一次异常
                    if (nWorst >= 0) {
                        try {  // 20261031 ZJH 分项取不到就留空，不影响判定
                            // 20261031 ZJH 最差那个码的分项名
                            const HalconCpp::HTuple htLabels = m_model.GetBarCodeResult(
                                HalconCpp::HTuple(nWorst), "quality_isoiec15416_labels");
                            // 20261031 ZJH 同一个码的分项得分（首项是总评）
                            const HalconCpp::HTuple htVals = m_model.GetBarCodeResult(
                                HalconCpp::HTuple(nWorst), "quality_isoiec15416_float_grades");
                            // 20261031 ZJH 分项名逐个拷进列表
                            for (Hlong i = 0; i < htLabels.Length(); ++i) lstGradeLabels.push_back(QString::fromUtf8(htLabels[i].S().Text()));
                            // 20261031 ZJH 分项得分逐个拷进列表
                            for (Hlong i = 0; i < htVals.Length(); ++i) lstGradeDetail.push_back(htVals[i].D());
                        } catch (HalconCpp::HException&) { }  // 20261031 ZJH 取不到分项就留空
                    }
                }
            } else {  // 20261031 ZJH 一个码都没读到
                strCodeType = m_params.codeType();   // 没读到码时无「实际码制」可言，回填参数值
            }
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());  // 20261031 ZJH 个数判定
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());    // 20261031 ZJH 填了比对文本才比，首个码文须逐字相同
            // 20260913 ZJH M6d / A-27：正则是**整串匹配**不是找子串——「整个码文就是这个格式」。
            // 一个码都没读到时 strText 是空串，空串不该被任何正则判为合格，所以先看 dCount
            if (!m_params.pattern().isEmpty()) {
                // 正则已在 fromSet 里包成锚定式并编译好（见 BarCodeParams.cpp 的注释），这里直接匹配
                bPatternOk = (dCount >= 1.0) && m_params.patternRe().match(strText).hasMatch();
            }
            // 20261031 ZJH 开了分级才判等级下限，NaN 判不合格
            if (m_params.gradeIso15416()) bGradeOk = abi::CheckItem::inRange(dGrade, m_params.gradeMin(), 1e9);
            // 20260905 ZJH 叠加每个解码符号的轮廓：颜色跟着「本轮整体判定」走，不按符号单独分色——
            // 通过/不通过是 count/码文比对判定项的事，不是单个符号自己的事
            const bool bSymbolOk = bCountOk && bTextOk && bPatternOk && bGradeOk;
            const Hlong nSymbols = symbols.CountObj();  // 20261031 ZJH 符号区域个数
            for (Hlong i = 0; i < nSymbols; ++i) {      // 20261031 ZJH 逐个符号画轮廓
                // 20260905 ZJH HALCON 偏差（HRegion.h 确认，与 BlobTool 同款）：SelectObj 的单对象重载是 Hlong 下标，
                // HALCON 对象数组从 1 起（select_obj 算子文档），循环变量要 i+1
                const HalconCpp::HRegion single = symbols.SelectObj(i + 1);
                HalconCpp::HTuple htContourRow, htContourCol;  // 20261031 ZJH 轮廓点的行列
                single.GetRegionContour(&htContourRow, &htContourCol);  // 20261031 ZJH 取区域轮廓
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
        table.setScalar(ctx.strNode, QStringLiteral("codeType"), {strCodeType});      // 20261031 ZJH 发布码制
        table.setScalar(ctx.strNode, QStringLiteral("types"), lstTypes);              // 20261031 ZJH 发布全部码制
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});              // 20261031 ZJH 发布个数
        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项列表，按开关追加
        abi::CheckItem itCount;         // 20261031 ZJH 检查项一：个数（恒出）
        // 20261031 ZJH 名称与来源字段
        itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        // 20261031 ZJH 读数、上下限与是否合格
        itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
        items.push_back(itCount);       // 20261031 ZJH 加进列表
        // 20260905 ZJH 比对文本只在 expectText 非空时加这一项：留空表示不比对，不该产出一条恒真的判定项占地方
        if (!m_params.expectText().isEmpty()) {
            abi::CheckItem itText;      // 20261031 ZJH 检查项：码文比对
            // 20261031 ZJH 名称与来源字段（码文）
            itText.strName = QStringLiteral("码文比对"); itText.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20260905 ZJH 修复轮 1（评审 Ruling 29，并入 Minor）：dMin=dMax=1 时面板显示成「1.000 / 1.000–1.000」，
            // 看着像个精密度量的容差区间，不可读——这里只是「相等与否」的 0/1 标记，不是真的有上限。
            // 改成 dMax=1e9（CheckItem::unlimited(1e9) 为真，面板对上限显示「—」），整行读作「码文比对 1.000 ≥1 ✓」
            itText.dValue = bTextOk ? 1.0 : 0.0; itText.dMin = 1.0; itText.dMax = 1e9; itText.bOk = bTextOk;
            items.push_back(itText);  // 20261031 ZJH 加进列表
        }
        // 20260913 ZJH M6d / A-27：正则与等级两条**都只在开启时出现**（与上面「比对文本留空就不出项」同一条口径）。
        // 追加在既有两条之后，既有行的位置与名字一个不动——检查项的行序在配方之间要稳定，
        // 插在中间会让现场看板与外发报文错行
        if (!m_params.pattern().isEmpty()) {
            abi::CheckItem itPat;  // 20261031 ZJH 检查项：码文正则
            // 20261031 ZJH 名称与来源字段（码文）
            itPat.strName = QStringLiteral("码文正则"); itPat.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20261031 ZJH 0 与 1 的标记，下限 1、上限取哨兵
            itPat.dValue = bPatternOk ? 1.0 : 0.0; itPat.dMin = 1.0; itPat.dMax = 1e9; itPat.bOk = bPatternOk;
            items.push_back(itPat);  // 20261031 ZJH 加进列表
        }
        if (m_params.gradeIso15416()) {  // 20261031 ZJH 开了分级才出等级这一条
            abi::CheckItem itGrade;      // 20261031 ZJH 检查项：质量等级
            // 20261031 ZJH 名称与来源字段（最差总评）
            itGrade.strName = QStringLiteral("质量等级"); itGrade.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("grade"));
            // 20261031 ZJH 读数与下限，上限取哨兵
            itGrade.dValue = dGrade; itGrade.dMin = m_params.gradeMin(); itGrade.dMax = 1e9; itGrade.bOk = bGradeOk;
            items.push_back(itGrade);    // 20261031 ZJH 加进列表
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 发布检查项
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 发布叠加：读码框与符号轮廓
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 发布判定结果
        return abi::ToolStatus::Ok;  // 20261031 ZJH 本帧读码完成
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常
        m_bModelReady = false;   // 20260905 ZJH 模型状态不明就重建
        m_bParamsSent = false;   // 20260912 ZJH A3-T2：句柄要重建，参数自然也要重发
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按运行失败返回
    }
}
}
