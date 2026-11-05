#include "OcrTool.h"
#include <QRegularExpression>
#include <algorithm>
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <string>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include "DlPackage.h"     // 20261027 ZJH A1-a1b cropRect1：深度 OCR 的识别区域按基准摆正裁出来
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260905 ZJH 每个字符的外接框叠加（轴对齐，来自 SmallestRectangle1，不需要旋转分量）：左上、右上、右下、左下
abi::OverlayItem charRectOverlay(double dRow1, double dCol1, double dRow2, double dCol2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = color;  // 20261031 ZJH 矩形叠加项，颜色由调用方按判定给
    // 20261031 ZJH 四角按左上、右上、右下、左下（x 是列、y 是行）
    it.pts = {QPointF(dCol1, dRow1), QPointF(dCol2, dRow1), QPointF(dCol2, dRow2), QPointF(dCol1, dRow2)};
    return it;  // 20261031 ZJH 交回这个字框
}
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（仅轴对齐矩形一种来源）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedRect;
// 20261031 ZJH ROI 过基准系：转给公共的 rect1 版实现
inline PlacedRoi placeRoi(const OcrRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeRect1Roi(roi, hoBase); }
// 20260930 ZJH P8b：字模差异区域的轮廓（不合格色），分块画、最多 30 块——差异只用来看「哪儿不一样」，碎点多了画出来也看不清
void appendDiffOverlays(const HalconCpp::HRegion& hoDiff, QVector<abi::OverlayItem>* pOv) {
    const HalconCpp::HRegion hoEach = hoDiff.Connection();  // 20261031 ZJH 差异区域拆成各自连通的块
    const Hlong nAll = hoEach.CountObj();                   // 20261031 ZJH 块数
    // 20261031 ZJH 逐块画轮廓，最多 30 块（HALCON 对象下标从 1 起）
    for (Hlong i = 1; i <= nAll && i <= 30; ++i) {
        HalconCpp::HTuple htRow, htCol;     // 20261031 ZJH 这一块的轮廓点
        hoEach.SelectObj(i).GetRegionContour(&htRow, &htCol);  // 20261031 ZJH 取第 i 块的边界轮廓
        if (htRow.Length() < 2) continue;   // 单点区域画不成线
        abi::OverlayItem it;                // 20261031 ZJH 一条折线叠加项
        it.kind = abi::OverlayKind::Polyline;                  // 20261031 ZJH 画成折线
        it.color = abi::OverlayColor::Ng;                      // 20261031 ZJH 不合格色
        fillContourPoints(htRow, htCol, &it.pts);              // 20261031 ZJH 轮廓点搬进叠加项（点太多时等距抽稀）
        pOv->push_back(it);  // 20261031 ZJH 收进叠加列表
    }
}
}
// 20261031 ZJH 装参数：校验通过才整体换上，并记下示教计数器变没变
bool OcrTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    OcrParams next;  // 20261031 ZJH 先装进临时对象，校验通过再替换
    if (!next.fromSet(params, pErr)) return false;   // 拒绝 = 一个字都没改（含示教计数器的记录）
    // 20260930 ZJH P8b：示教计数器与上次不同才算点了示教；第一次装参数（打开配方，计数器可能早就不是 0）不算。
    // 用 || 累积：两次装参数之间没跑过 run() 时，先前那一下不能被后一次冲掉（同差分比对）
    if (m_bParamsEverSet) m_bOcvTeachPending = m_bOcvTeachPending || next.ocvTeachRequest() != m_nLastOcvTeach;
    m_nLastOcvTeach = next.ocvTeachRequest();  // 20261031 ZJH 记下这次的计数，下次装参数时比
    m_params = next;  // 20261031 ZJH 整体换上新参数
    m_bParamsEverSet = true;                   // 20261031 ZJH 装过参数了，之后计数变化才算点了示教
    return true;      // 20261031 ZJH 接受
}
// 20261031 ZJH 声明本节点的输出字段（界面与下游按它列字段）
QVector<abi::FieldDesc> OcrTool::outputFields() const {
    // 20260905 ZJH 修复轮 1（Ruling 32）：rejectCount 是诊断字段（多少段被判成拒识），不接判定参数——
    // 现场靠它排查"识别文本比预期短"是不是拒识吃掉了字符，但它本身不该是一条 CheckItem（YAGNI）
    return {field("text", "识别文本", QMetaType::QString), field("confidence", "置信度", QMetaType::Double), field("charCount", "字符数", QMetaType::Double),
            field("rejectCount", "拒识段数", QMetaType::Double),
            // 20260913 ZJH M6d / A-29：自动分割才有的「行」概念。manual 档下 lineCount 恒为 1
            //（原来那条分割路径本来就是把整幅字符排成一串），lines 只有一个元素——
            // 两档的字段形状保持一致，下游不用分情况写
            field("lineCount", "行数", QMetaType::Double), listField("lines", "逐行文本", QMetaType::QString, "", ""),
            // 20260930 ZJH P8b 字模比对（开着且比成了才有值）：逐字差异按分割顺序（轴 ocvChar），ocvDiff 取差得最多的那个字；
            // ocvCount = 分割出的字数（含拒识段——字模按分割段一一对应），与字模数比
            field("ocvDiff", "字模差异", QMetaType::Double, "px2"), listField("ocvDiffs", "逐字差异", QMetaType::Double, "px2", "ocvChar"),
            field("ocvCount", "分割字数", QMetaType::Double), field("ocvTemplates", "字模数", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 跑一帧：先把输出清成缺省，再按引擎分割识别、比字模、判定，最后写回结果表
abi::ToolStatus OcrTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」用的 NaN
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先置不合格，跑成了再改
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("text"), {QString()});    // 20261031 ZJH 识别文本清空
    // 20260905 ZJH confidence/charCount 的语义不是「有没有数据」而是各自的度量值：分割不到字符时是真实值 0（confidence
    // 是「没有字符可量」留 NaN），只有 ROI 出图（根本没扫）时两者才都是 NaN。此处先置 NaN 是「还没跑」的初值，
    // 跑完后按分支落成真实值或 NaN
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("charCount"), {dNaN});  // 20261031 ZJH 字符数先置「还没跑」
    // 20260905 ZJH 修复轮 1（Ruling 32）：rejectCount 与 charCount/confidence 同一套两态语义——
    // 出图（没扫）留 NaN，扫了就是真实值（含 0：没有任何段被判成拒识）
    table.setScalar(ctx.strNode, QStringLiteral("rejectCount"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("lineCount"), {dNaN});   // 20260913 ZJH M6d / A-29
    table.setScalar(ctx.strNode, QStringLiteral("lines"), {});           // 20261031 ZJH 逐行文本清空
    // 20260930 ZJH P8b 字模比对：没比（关着、出图、没示教）就是 NaN / 空
    table.setScalar(ctx.strNode, QStringLiteral("ocvDiff"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("ocvDiffs"), {});        // 20261031 ZJH 逐字差异清空
    table.setScalar(ctx.strNode, QStringLiteral("ocvCount"), {dNaN});    // 20261031 ZJH 分割字数先置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("ocvTemplates"), {m_ocv.count()});  // 20261031 ZJH 字模数照实写当前张数
    // 20261031 ZJH 没有输入图：接线错误，按坏输入返回
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("OcrTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 异常统一在末尾转成失败
        const HalconCpp::HImage img = table.image(m_params.imageFrom());            // 20261031 ZJH 取输入图
        // 20261031 ZJH 图宽高，出图预检用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);                   // 20261031 ZJH 识别区域过基准系，落到当前图上
        // 20260905 ZJH 出图预检在生成区域、读字体之前：ROI 完全在图外时直接判业务 NG，不进 HALCON 分割/识别调用
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 本帧的叠加
        ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));  // 20261031 ZJH 先画识别区域框
        double dCharCount = dNaN, dConfidence = dNaN, dRejectCount = dNaN;   // 出图时留 NaN（没扫）；扫了就落成真实值（含 0/NaN 两态见上）
        QString strText;         // 20261031 ZJH 识别文本
        bool bCountOk = false;   // NaN 判定天然不合格（CheckItem::inRange 对 NaN 恒 false），出图分支不用另写判定
        bool bConfOk = false;    // 20261031 ZJH 置信度判定结果
        bool bTextOk = true;     // expectText 为空时不参与判定，视为通过
        // 20260913 ZJH M6d / A-29
        bool bPatternOk = true;  // pattern 为空时不参与判定
        double dLineCount = dNaN;     // 20261031 ZJH 行数，先置 NaN
        QVariantList lstLines;        // 20261031 ZJH 逐行文本
        QVector<Hlong> vecLineLens;   // 自动分割时每行的字符数，用来把分类出来的整串切回逐行
        bool bFindTextTimedOut = false;   // 20260929 ZJH 自动档 find_text 超了单帧上限：这一帧没找完
        // 20260930 ZJH P8b 字模比对的结果（开着且比成了才有）
        bool bOcvOk = true;                        // 关着 / 没比：不参与判定
        bool bOcvCountOk = true, bOcvDiffOk = true;  // 20261031 ZJH 字模字数、字模差异两项的判定
        double dOcvDiff = dNaN, dOcvCount = dNaN;    // 20261031 ZJH 最大逐字差异与分割字数
        QVariantList lstOcvDiffs;                  // 20261031 ZJH 逐字差异列表（按分割顺序）
        QString strOcvError;                       // 非空 = 字模比对配置错（没示教、文件读不了、位深变了）：OCR 的输出照写，最后按配置错返回
        HalconCpp::HRegion hoOcvDiff;              // 差异区域（原图坐标），画轮廓用
        hoOcvDiff.GenEmptyRegion();                // 缺省构造的区域是未初始化句柄，没比的时候也得是个能 Connection 的空区域
        const bool bDeep = m_params.engine() == QLatin1String("deep");   // 20261027 ZJH A1-a1b 深度 OCR
        bool bDeepTimedOut = false;                // 20261027 ZJH 深度 OCR 超了单帧上限：这一帧没认完（同 find_text 超时的口径）
        // 20261027 ZJH A1-a1b：字符数 / 置信度 / 比对文本 / 正则四项判定收成一处（原来写在传统分支末尾），两种引擎共用
        auto fnJudge = [&]() {
            // 20261031 ZJH 字符数落在上下限内才合格（NaN 恒不合格）
            bCountOk = abi::CheckItem::inRange(dCharCount, m_params.charCountMin(), m_params.charCountMax());
            // 20260906 ZJH Ruling 35：charCount==0（真实的 0，扫了但没有字符，不是出图的 NaN）时"没有字符可谈
            // 置信度"，不适用不是失败——判定交给字符数窗口（countMin=0 是合法配置，如刹车盘这类无字图案；
            // 一维码/二维码的 countMin=0 已经能过，OCR 之前默认 ignoreReject=true 下 confidence 恒为 NaN、
            // inRange 对 NaN 恒 false，导致这条合法配置永远过不了，三个追溯算子行为不一致）。
            // confidence 字段本身仍输出 NaN（不伪造成 0/1），只是不参与这条判定
            bConfOk = (dCharCount == 0.0) ? true : abi::CheckItem::inRange(dConfidence, m_params.confidenceMin(), 1e9);
            // 20261031 ZJH 填了比对文本才比：全等才合格
            if (!m_params.expectText().isEmpty()) bTextOk = (strText == m_params.expectText());
            // 20260913 ZJH M6d / A-29：正则已在 fromSet 里包成锚定式并编译好。
            // 一个字都没认出来时 strText 是空串，空串不该被任何正则判为合格，所以先看 dCharCount
            if (!m_params.pattern().isEmpty())
                bPatternOk = (dCharCount > 0.0) && m_params.patternRe().match(strText).hasMatch();
        };
        // 20261031 ZJH 区域在图上且选了深度 OCR：走深度引擎
        if (!bOutside && bDeep) {
            // ---- 20261027 ZJH A1-a1b 深度 OCR（裁定 A1-4…A1-7）----
            if (m_params.ocvMode()) {
                // 20261027 ZJH 字模比对按传统分割出的字逐个比：深度下没有那套分割——是一条判定，不悄悄不比
                strOcvError = QCoreApplication::translate("OcrTool", "深度 OCR 不做字模比对（字模比对按传统分割出的字逐个比）：换回传统字体，或关掉「字模比对」");
                m_bOcvTeachPending = false;   // 20261027 ZJH 评审次要：点了示教也作废（不留到切回传统后的第一帧去教）
            } else {  // 20261031 ZJH 没开字模比对：照常识别
                if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }   // 20261027 ZJH 推理慢：开跑前看停止
                // 20261031 ZJH 已过了单帧期限：按超时返回
                if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }
                const OcrRoi roi = m_params.roi();  // 20261031 ZJH 识别区域（参考坐标系）
                dl::DlCrop crop;      // 20261027 ZJH 识别区域按基准摆正裁出来（同 P7 三个 DL 工具）
                QString strWhy;       // 20261027 ZJH 不行的原因
                // 20261031 ZJH 裁不出来：按失败返回，原因照写
                if (!dl::cropRect1(img, roi.dR1, roi.dC1, roi.dR2, roi.dC2, ctx.hoBase, &crop, &strWhy)) {
                    ctx.strError = strWhy;       // 20261031 ZJH 原因交给宿主
                    return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
                }
                QVector<DeepOcrWord> vecWords;   // 20261027 ZJH 认出的词（阅读顺序）
                // 20261031 ZJH 深度识别：模型档、设备、单帧上限都按参数
                const DeepOcrEngine::Status eSt = m_deep.read(HalconCpp::HImage(crop.hoImage), m_params.deepModel(), m_params.device(), m_params.timeoutMs(), &vecWords, &strWhy);
                if (eSt == DeepOcrEngine::Status::ConfigError) {   // 20261027 ZJH 模型读不到 / 设备不可用：配置错、说原因
                    ctx.strError = strWhy;       // 20261031 ZJH 原因交给宿主
                    return abi::ToolStatus::ConfigError;           // 20261031 ZJH 按配置错返回
                }
                // 20261031 ZJH 推理出错：按失败返回
                if (eSt == DeepOcrEngine::Status::Failed) {
                    ctx.strError = strWhy;  // 20261031 ZJH 原因交给宿主
                    return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
                }
                // 20261031 ZJH 超时：读数留 NaN，不当成「0 个字」
                if (eSt == DeepOcrEngine::Status::TimedOut) {
                    bDeepTimedOut = true;   // 20261027 ZJH 读数留「没量到」（NaN），字符数项写明原因
                } else {                    // 20261031 ZJH 认完了：拼文本、数字数、取最小置信度
                    // 20261027 ZJH 裁定 A1-5：同一行的词直接拼、各行串接（同传统：字符串里没有空格）；字数；各字首选置信度取最小
                    int nLastLine = 0;      // 20261027 ZJH 上一个词的行号
                    int nChars = 0;         // 20261027 ZJH 字数
                    double dMinConf = dNaN;  // 20261031 ZJH 各词首选置信度的最小值
                    // 20261031 ZJH 按阅读顺序逐词拼
                    for (const DeepOcrWord& w : vecWords) {
                        // 20261031 ZJH 第一个词或换了行：新起一行
                        if (lstLines.isEmpty() || w.nLine != nLastLine) {
                            lstLines.push_back(QString());  // 20261031 ZJH 新起一行空串
                            nLastLine = w.nLine;            // 20261031 ZJH 记下当前行号
                        }
                        lstLines.last() = lstLines.last().toString() + w.strWord;  // 20261031 ZJH 词拼到当前行末尾
                        strText += w.strWord;               // 20261031 ZJH 词拼进整串（不加空格）
                        nChars += w.nChars;                 // 20261031 ZJH 累计字数
                        // 20261031 ZJH 有字且有置信度的词，取更小的那个
                        if (w.nChars > 0 && !std::isnan(w.dMinConf) && (std::isnan(dMinConf) || w.dMinConf < dMinConf)) dMinConf = w.dMinConf;
                    }
                    dCharCount = static_cast<double>(nChars);  // 20261031 ZJH 字符数
                    dConfidence = nChars > 0 ? dMinConf : dNaN;  // 20261031 ZJH 置信度：有字取最小，没字留 NaN
                    dRejectCount = 0.0;   // 20261027 ZJH 深度 OCR 没有拒识类
                    dLineCount = static_cast<double>(lstLines.size());  // 20261031 ZJH 行数
                }
                fnJudge();                // 20261031 ZJH 四项判定（超时时读数是 NaN，自然不合格）
                // 20261027 ZJH 词框画回原图（过裁剪矩阵；颜色跟整体判定，同传统的字框）
                const bool bWordsOk = bCountOk && bConfOk && bTextOk && bPatternOk;
                const HalconCpp::HHomMat2D hoToImage(crop.hvToImage);               // 20261031 ZJH 裁剪图到原图的矩阵
                // 20261031 ZJH 每个词框画回原图
                for (const DeepOcrWord& w : vecWords) {
                    const double dUr = -std::sin(w.dPhi), dUc = std::cos(w.dPhi);   // 20261027 ZJH 词框长边方向
                    const double dVr = dUc, dVc = -dUr;                             // 20261027 ZJH 短边方向（法向）
                    abi::OverlayItem box;  // 20261031 ZJH 词框叠加项
                    box.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 画成闭合折线
                    box.color = bWordsOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;                  // 20261031 ZJH 颜色跟整体判定
                    static const int s_arrCorner[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};   // 20261027 ZJH 四角再回到第一角（闭合）
                    // 20261031 ZJH 依次取四个角（末尾回到第一角）
                    for (const auto& k : s_arrCorner) {
                        double dR = 0.0, dC = 0.0;                        // 20261031 ZJH 这一角在原图上的坐标
                        const double dCr = w.dRow + k[0] * w.dLen1 * dUr + k[1] * w.dLen2 * dVr;           // 20261031 ZJH 这一角在裁剪图上的行
                        const double dCc = w.dCol + k[0] * w.dLen1 * dUc + k[1] * w.dLen2 * dVc;           // 20261031 ZJH 这一角在裁剪图上的列
                        hoToImage.AffineTransPixel(dCr, dCc, &dR, &dC);   // 20261027 ZJH cropRect1 恒裁剪（不是整图），恒过矩阵
                        box.pts.push_back(QPointF(dC, dR));               // 20261031 ZJH 角点收进折线（x 列、y 行）
                    }
                    ov.push_back(box);  // 20261031 ZJH 词框收进叠加
                }
            }
        } else if (!bOutside) {         // 20261031 ZJH 区域在图上且是传统字体：分割加预训练字体分类
            // 20260905 ZJH .omc 是 MLP 分类器、.occ 是 CNN 分类器，两套算子不通用，按扩展名分派——不做成独立 engine
            // 参数：用户选字体已隐含分类器，再给一个开关只会让两者不一致时行为不可预测（brief Step 5 同一取舍）
            const bool bCnn = m_params.font().endsWith(QStringLiteral(".occ"), Qt::CaseInsensitive);
            // 20260905 ZJH 读字体（缓存，字体名变了才重读）
            // 20260905 ZJH HALCON 偏差（HOCRMlp.h 确认）：HOCRMlp.h:141/HOCRCnn.h:139 也声明了 ReadOcrClassMlp/Cnn
            // 非静态成员函数重载（原地改写句柄），构造函数写法同样合法；按裁定用后者（构造函数+整体赋值）
            if (!m_bFontReady || m_strLoadedFont != m_params.font()) {
                const QString strFont = m_params.font();  // 20261031 ZJH 要读的字体名
                const std::string strFontStd = strFont.toStdString();  // 20261031 ZJH 转成 HALCON 收的窄字符串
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
                    m_mlp = HalconCpp::HOCRMlp();  // 20261031 ZJH 释放 MLP 那族
                    m_cnn = HalconCpp::HOCRCnn(strFontStd.c_str());  // 20261031 ZJH 读 CNN 字体
                } else {  // 20261031 ZJH MLP 字体（.omc）
                    m_cnn = HalconCpp::HOCRCnn();                    // 20261031 ZJH 释放 CNN 那族
                    m_mlp = HalconCpp::HOCRMlp(strFontStd.c_str());  // 20261031 ZJH 读 MLP 字体
                }
                m_strLoadedFont = strFont;  // 20261031 ZJH 记下已读的字体名
                m_bFontReady = true;        // 20261031 ZJH 字体就绪（异常路径走不到这里）
            }
            const HalconCpp::HImage roiImg = img.ReduceDomain(roiRegion(p));  // 20261031 ZJH 原图裁到识别区域，分割在这里做
            // 20260905 ZJH polarity==dark 取暗字（低灰度）[0,threshold]；bright 取亮字（高灰度）[threshold,255]
            const bool bDark = (m_params.polarity() == QStringLiteral("dark"));
            // 20260929 ZJH 讲义精读 P2（TDD）：预训练字体全是「暗字亮底」训出来的（read_ocr_class_mlp / cnn 文档原文
            // 「the pretrained OCR classifiers were trained with symbols that are printed dark on light」）。
            // 极性只管分割，分类仍喂原图的话，亮字在分类器眼里就是一张反色的字——实测点阵图 MLP 从「0649H0306」
            // 读成「1180117」、自动档整串全错。所以亮字时**分类用的图**反色，分割照旧用原图。
            // 反色的是整幅图再裁域：InvertImage 只写域内像素，而分类器取的是字符外接矩形，旋转 ROI 边上的字
            // 其矩形会探出域外——整幅反色才保证那部分像素也是对的
            const HalconCpp::HImage imgClassify = bDark ? roiImg : img.InvertImage().ReduceDomain(roiRegion(p));
            const double dLo = bDark ? 0.0 : m_params.threshold();  // 20261031 ZJH 阈值区间下界：暗字从 0 起，亮字从阈值起
            const double dHi = bDark ? m_params.threshold() : 255.0;  // 20261031 ZJH 阈值区间上界：暗字到阈值，亮字到 255
            HalconCpp::HRegion regionChars;  // 20261031 ZJH 分割出的字符区域（逐字一个对象）
            // 20261031 ZJH 自动分割：find_text 找文本行
            if (m_params.segMode() == QLatin1String("auto")) {
                // ---- 20260913 ZJH M6d / A-29：find_text 自动分割 ----
                // 文本模型**每轮现建**，不像字体那样缓存：它的参数（最小字符高、对比度、极性）会随属性表热改，
                // 而 create_text_model_reader 本身很便宜（分类器由下面的 OCRClassifier 入参共享，不重复读盘）。
                // 缓存它要再维护一套「参数变没变」的标记，为这点开销不值
                HalconCpp::HTextModel textModel;
                // 20261031 ZJH 建文本读取器：auto 模式，分类器用选中的字体
                textModel.CreateTextModelReader(HalconCpp::HString("auto"),
                                                HalconCpp::HTuple(m_params.font().toStdString().c_str()));
                // 20261031 ZJH 最小字符高
                textModel.SetTextModelParam(HalconCpp::HTuple("min_char_height"),
                                            HalconCpp::HTuple(static_cast<Hlong>(m_params.autoMinCharHeight())));
                // 极性两档复用同一个「字符极性」参数，映射到 find_text 的说法。
                // 不另设一个「文本极性」键——同一件事两个键迟早对不上
                textModel.SetTextModelParam(HalconCpp::HTuple("polarity"),
                                            HalconCpp::HTuple(bDark ? "dark_on_light" : "light_on_dark"));
                // 20261031 ZJH 填了最小对比度才下发，0 交给 find_text 自己定
                if (m_params.autoMinContrast() > 0)
                    textModel.SetTextModelParam(HalconCpp::HTuple("min_contrast"),
                                                HalconCpp::HTuple(static_cast<Hlong>(m_params.autoMinContrast())));
                // 20261031 ZJH 是否丢掉贴边区域
                textModel.SetTextModelParam(HalconCpp::HTuple("eliminate_border_blobs"),
                                            HalconCpp::HTuple(m_params.autoEliminateBorderBlobs() ? "true" : "false"));
                // 20260929 ZJH 讲义精读 P2：find_text 套单帧上限（守卫出作用域即清，不漏给同线程的别的节点）。
                // 超时抛 #9400、结果全丢：只接这一个码——留零个字符区域往下走，最后把读数改回「没量到」；
                // 别的错照旧冒到外层判 Failed
                HalconCpp::HTextResult textResult;
                try {  // 20261031 ZJH 只在找文本这一段套单帧上限
                    const ScopedOperatorTimeout guard("find_text", m_params.timeoutMs());  // 20261031 ZJH 单帧上限守卫，出作用域即清
                    textResult = textModel.FindText(roiImg);  // 20261031 ZJH 在识别区域里找文本
                } catch (HalconCpp::HException& e) {          // 20261031 ZJH 找文本抛了异常
                    if (e.ErrorCode() != kErrOperatorTimeout) throw;                       // 20261031 ZJH 不是超时的错照抛给外层
                    bFindTextTimedOut = true;                 // 20261031 ZJH 超时：记下，按没找完处理
                }
                // 20260929 ZJH 超时没有结果句柄可问：行数按 0 走（下面的循环不进）
                const HalconCpp::HTuple htNumLines = bFindTextTimedOut ? HalconCpp::HTuple()
                                                                       : textResult.GetTextResult(HalconCpp::HTuple("num_lines"));
                const Hlong nLines = htNumLines.Length() > 0 ? htNumLines[0].L() : 0;  // 20261031 ZJH 行数：有结果取第一元，否则 0
                dLineCount = static_cast<double>(nLines);  // 20261031 ZJH 行数写进读数
                // 逐行取字符区域再**按行拼起来**，不直接用 'all_lines'：拼的顺序与 vecLineLens 一一对应，
                // 后面才能把分类出来的整串按行切回去。'all_lines' 的顺序虽然也是行序，但行边界拿不到
                // 20260913 ZJH **gen_empty_region 与 gen_empty_obj 不是一回事**，这里必须用后者：
                // gen_empty_region 给的是「**一个**面积为零的区域」，CountObj() 返回 **1**；
                // gen_empty_obj 给的才是「**零个**对象」，CountObj() 返回 0。
                // 用错的后果：一行都没找到时 nChars=1，那个空区域被送去分类、charCount 变成 1，
                // 「分不出字就该判 NG」的配方于是判成了 OK。用例里「最小字符高抬到 400」那条就是照它的
                regionChars.GenEmptyObj();
                bool bFirst = true;  // 20261031 ZJH 还没接过任何一行
                // 20261031 ZJH 逐行取字符区域，按行序接起来
                for (Hlong i = 0; i < nLines; ++i) {
                    // 20261031 ZJH 选择器：第 i 行
                    HalconCpp::HTuple htSel; htSel.Append("line"); htSel.Append(i);
                    // 20261031 ZJH 这一行的字符区域
                    const HalconCpp::HRegion regLine = HalconCpp::HRegion(textResult.GetTextObject(htSel));
                    const Hlong nLineChars = regLine.CountObj();  // 20261031 ZJH 这一行的字数
                    vecLineLens.push_back(nLineChars);            // 20261031 ZJH 记下行长，后面按它切回逐行
                    if (nLineChars == 0) continue;                // 20261031 ZJH 空行不接
                    // ConcatObj 把两个对象元组接成一个：空区域元组直接 concat 会多出一个空对象，所以首行直接赋值
                    regionChars = bFirst ? regLine : HalconCpp::HRegion(regionChars.ConcatObj(regLine));
                    bFirst = false;                      // 20261031 ZJH 之后的行都接在后面
                }
                if (bFirst) regionChars.GenEmptyObj();   // 一行都没找到：留**零个对象**（见上面对两个算子差别的注释）
            } else {  // 20261031 ZJH 手动分割：阈值、闭运算、宽高筛选
            const HalconCpp::HRegion regionBin = roiImg.Threshold(dLo, dHi);  // 20261031 ZJH 按极性取阈值区间
            // 20261031 ZJH 按宽、高两项筛选
            HalconCpp::HTuple htFeatures; htFeatures.Append("width"); htFeatures.Append("height");
            // 20261031 ZJH 两项的下限
            HalconCpp::HTuple htMin; htMin.Append(m_params.charWidthMin()); htMin.Append(m_params.charHeightMin());
            // 20261031 ZJH 两项的上限
            HalconCpp::HTuple htMax; htMax.Append(m_params.charWidthMax()); htMax.Append(m_params.charHeightMax());
            // 20260905 ZJH TDD 实测确认（RED 记录，task-7-report.md）：不做形态学闭运算直接 Connection 时，
            // dot_print_01.png 的 DotPrint 字体路径 charCount=136——点阵喷码的字符由离散的点组成，Connection
            // 把每个点各自切成一个区域。ClosingRectangle1 把 closeWidth×closeHeight 的核做闭运算，
            // 先把同一字符内的点粘合成一体再 Connection，核大小暴露成参数供现场按点距调整
            regionChars = regionBin.ClosingRectangle1(static_cast<Hlong>(m_params.closeWidth()), static_cast<Hlong>(m_params.closeHeight()))
                                                  .Connection().SelectShape(htFeatures, "and", htMin, htMax);
            regionChars = regionChars.SortRegion("character", "true", "row");  // 20261031 ZJH 按字符顺序排：先分行，行内从左到右
            // 20260913 ZJH M6d / A-29：手动档没有「行」的概念，整幅字符就是一串——记 1 行，
            // 让两档的字段形状一致，下游不用分情况写
            dLineCount = 1.0;
            }
            const Hlong nChars = regionChars.CountObj();  // 20261031 ZJH 分割出的段数（含会判成拒识的段）
            // 20260905 ZJH 修复轮 1（Ruling 32）：拒识段判据——HALCON 文档 create_ocr_class_mlp.html 原文
            // "The rejection class is by convention an additional symbol chr(26)"，逐字符比较类别字符串本身是否
            // 恰好等于这个控制字符，不猜长度或编码
            static const QChar skRejectChar(0x1A);
            Hlong nReject = 0;  // 20261031 ZJH 拒识段数
            QString strRaw;    // 全量拼接（含拒识占位符），ignoreReject=false 时用它做 text
            QString strKept;   // 剔除拒识段后的拼接，ignoreReject=true（默认）时用它做 text
            double dMinConfAll = 1.0, dMinConfKept = 1.0;  // 20261031 ZJH 两套最小置信度：含拒识 / 只算保留的字
            bool bHasKept = false;  // 20261031 ZJH 有没有保留下来的真字符
            // 20261031 ZJH 分割出了段才送分类器
            if (nChars > 0) {
                HalconCpp::HTuple htConfidence;            // 20261031 ZJH 逐段置信度
                // 20260905 ZJH DoOcrMultiClassMlp/Cnn 签名（控制方已核实块，HOCRMlp.h:185 / HOCRCnn.h:93 确认）：
                // (Character region, Image, Confidence*) → 返回 Class（HTuple of string），逐字符置信度走 Confidence 出参
                // 20260929 ZJH 分类用 imgClassify（亮字时已反色成暗字亮底，见上）
                const HalconCpp::HTuple htClass = bCnn ? m_cnn.DoOcrMultiClassCnn(regionChars, imgClassify, &htConfidence)
                                                        : m_mlp.DoOcrMultiClassMlp(regionChars, imgClassify, &htConfidence);
                // 20260905 ZJH confidence 取最小值，不是平均——一个字识错就该拉低整体，平均值会把它稀释掉。
                // 拆两套 min：dMinConfAll 含拒识段（ignoreReject=false 用）、dMinConfKept 只算保留下来的真字符
                // （ignoreReject=true 用，默认）——拒识段的置信度本就没有意义，不该拉低"真正识别到的字符"的置信度
                for (Hlong i = 0; i < htClass.Length(); ++i) {
                    // 20261031 ZJH 第 i 段的类别（按 UTF-8 转）
                    const QString strCh = QString::fromUtf8(htClass[i].S().Text());
                    const double dC = htConfidence[i].D();  // 20261031 ZJH 第 i 段的置信度
                    strRaw += strCh;                        // 20261031 ZJH 全量串（含拒识占位符）
                    if (i == 0 || dC < dMinConfAll) dMinConfAll = dC;  // 20261031 ZJH 含拒识的最小置信度
                    // 20261031 ZJH 恰好是拒识字符 chr(26)：计拒识段
                    if (strCh.size() == 1 && strCh.at(0) == skRejectChar) {
                        ++nReject;  // 20261031 ZJH 拒识段数加一
                    } else {        // 20261031 ZJH 真字符
                        strKept += strCh;  // 20261031 ZJH 拼进保留串
                        if (!bHasKept || dC < dMinConfKept) dMinConfKept = dC;  // 20261031 ZJH 只算真字符的最小置信度
                        bHasKept = true;   // 20261031 ZJH 有保留下来的字了
                    }
                }
            }
            // 20260913 ZJH M6d / A-29：把分类出来的整串按行切回去。切的是 strRaw（含拒识占位符）——
            // 它与 regionChars 的下标严格一一对应；strKept 已经删过元素，下标对不上了
            if (m_params.segMode() == QLatin1String("auto")) {
                int nPos = 0;  // 20261031 ZJH 当前切到整串的哪个位置
                // 20261031 ZJH 逐行按行长取一段
                for (const Hlong nLen : vecLineLens) {
                    // 20261031 ZJH 这一行能取的字数（不越过整串末尾）
                    const int nTake = static_cast<int>(std::min<Hlong>(nLen, strRaw.length() - nPos));
                    // 20261031 ZJH 取出这一行，没得取就是空串
                    lstLines.push_back(nTake > 0 ? strRaw.mid(nPos, nTake) : QString());
                    nPos += nTake > 0 ? nTake : 0;  // 20261031 ZJH 往后挪
                }
            } else {  // 20261031 ZJH 手动档：整串就是唯一的一行
                lstLines.push_back(strRaw);                // 20261031 ZJH 一行即整串
            }
            dRejectCount = static_cast<double>(nReject);   // 两态：扫了是真实值（含 0），出图分支在外层保持 NaN
            // 20261031 ZJH 剔除拒识段（缺省）：文本、字数、置信度都只算真字符
            if (m_params.ignoreReject()) {
                dCharCount = static_cast<double>(nChars - nReject);  // 20261031 ZJH 字数扣掉拒识段
                strText = strKept;  // 20261031 ZJH 文本用剔除后的串
                // 20260905 ZJH 全部字符都被拒识（或本来就没有字符）时没有"保留下来的字符"可量，confidence 留 NaN——
                // 与「没有数据」同一套两态语义，不是「量出来是 0」
                dConfidence = bHasKept ? dMinConfKept : dNaN;
            } else {  // 20261031 ZJH 不剔除：拒识段照算
                dCharCount = static_cast<double>(nChars);   // 分割不到字符时真实值是 0，不是 NaN（两态之一）
                strText = strRaw;  // 20261031 ZJH 文本用含占位符的原串
                dConfidence = (nChars > 0) ? dMinConfAll : dNaN;  // 20261031 ZJH 有段取全量最小，没段留 NaN
            }
            // 20260929 ZJH find_text 超时：零个区域会算出「0 个字符」——字符数下限为 0 的配方会把它判成合格，
            // 不能拿来冒充。一律改回「没量到」（NaN），字符数判定因此不合格；字符数项上写明原因
            if (bFindTextTimedOut) {
                dCharCount = dRejectCount = dConfidence = dLineCount = dNaN;  // 20261031 ZJH 读数全改回 NaN
                strText.clear();  // 20261031 ZJH 文本清空
                lstLines.clear();  // 20261031 ZJH 逐行清空
            }
            fnJudge();   // 20261027 ZJH A1-a1b 四项判定（收进上面的 fnJudge，两种引擎共用）
            // ---- 20260930 ZJH P8b 字模比对（裁定 P8-d / P8-d′ / P8-e）：用同一套分割出的字，逐字与字模比灰度 ----
            if (m_params.ocvMode() && bFindTextTimedOut) {
                // 找文本超时：这一帧的字没找完，字数是假的——不示教、不比对（字符数那一行已写明超时，一个根因一行红）；
                // 点了示教的说清没教成，不悄悄留到下一帧
                if (m_bOcvTeachPending) {
                    m_bOcvTeachPending = false;  // 20261031 ZJH 这次示教作废
                    // 20261031 ZJH 说清没教成的原因
                    strOcvError = QCoreApplication::translate("OcrTool", "找文本超时，这一帧的字没找完，没法示教字模：缩小识别区域或调大「单帧找文本上限」后再示教");
                }
            } else if (m_params.ocvMode()) {     // 20261031 ZJH 开着字模比对：示教、装载、核位深，再逐字比
                bool bReady = true;               // 20261031 ZJH 字模可用了没有
                // 20261031 ZJH 点过示教：这一帧的字当字模
                if (m_bOcvTeachPending) {
                    // 点过示教：拿这一帧分割出的字当字模，先于装载——示教成功后同一帧接着比，当场看得到逐字差异全 0
                    m_bOcvTeachPending = false;   // 只认这一帧：失败了不留到下一帧（再点一次就是）
                    bReady = m_ocv.teach(img, regionChars, m_params.ocvFile(), &strOcvError);  // 20261031 ZJH 示教，填了文件就落盘
                }
                if (bReady) bReady = m_ocv.ensureLoaded(m_params.ocvFile(), &strOcvError);     // 20261031 ZJH 按路径装载（文件变了才重读）
                if (bReady) bReady = m_ocv.sameDepth(img, &strOcvError);                       // 20261031 ZJH 图的位深要与字模一致
                // 20261031 ZJH 字模就绪：先比字数，再逐字比
                if (bReady) {
                    dOcvCount = static_cast<double>(nChars);  // 20261031 ZJH 分割字数（含拒识段）
                    bOcvCountOk = (nChars == static_cast<Hlong>(m_ocv.count()));               // 20261031 ZJH 字数与字模数相等才合格
                    // 字数对不上就不逐字比：按顺序对应已经错位，逐字差异没有意义（「字模字数」那一项已经红了——一个根因一行红）
                    if (bOcvCountOk) {
                        std::vector<double> vecDiffs;  // 20261031 ZJH 逐字差异像素数
                        // 20261031 ZJH 逐字与字模比灰度，差异区域另交出来画
                        m_ocv.compare(img, regionChars, m_params.ocvAbsThreshold(), m_params.ocvVarThreshold(), &vecDiffs, &hoOcvDiff);
                        // 20261031 ZJH 收进列表，同时找差得最多的那个字
                        for (const double d : vecDiffs) {
                            lstOcvDiffs.push_back(d);  // 20261031 ZJH 按分割顺序收进列表
                            if (std::isnan(dOcvDiff) || d > dOcvDiff) dOcvDiff = d;   // 取差得最多的那个字来判
                        }
                        // 20261031 ZJH 最大差异不超过上限才合格
                        bOcvDiffOk = abi::CheckItem::inRange(dOcvDiff, -1e9, m_params.ocvDiffMax());
                    }
                    bOcvOk = bOcvCountOk && bOcvDiffOk;  // 20261031 ZJH 字数与差异都过才合格
                }
            }
            // 20260905 ZJH 叠加每个字符外接框：颜色跟着「本轮整体判定」走，不按字符单独分色——
            // 通过/不通过是字符数/置信度/文本比对判定项的事，不是单个字符自己的事（与一维码/二维码同一取舍）
            const bool bSymbolOk = bCountOk && bConfOk && bTextOk && bPatternOk && bOcvOk;   // 20260930 ZJH P8b：字模比对也算进整体
            // 20261031 ZJH 有字才画字框
            if (nChars > 0) {
                HalconCpp::HTuple htR1, htC1, htR2, htC2;  // 20261031 ZJH 各字外接框的左上、右下
                // 20260905 ZJH HALCON 偏差（HRegion.h 确认）：SmallestRectangle1 对多对象区域一次调用即返回 N 个对象
                // 各自的外接框（4 个等长 HTuple），不需要逐个 SelectObj 再调用
                regionChars.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
                // 20261031 ZJH 每个字一个轴对齐框
                for (Hlong i = 0; i < htR1.Length(); ++i) {
                    // 20261031 ZJH 颜色跟整体判定
                    ov.push_back(charRectOverlay(htR1[i].D(), htC1[i].D(), htR2[i].D(), htC2[i].D(), bSymbolOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng));
                }
            }
            appendDiffOverlays(hoOcvDiff, &ov);   // 20260930 ZJH P8b：字模差异画在字框之后（没比、没差异时是空区域，一笔不画）
        } else if (m_params.ocvMode() && m_bOcvTeachPending) {  // 20261031 ZJH 区域在图外又点了示教
            // 20260930 ZJH P8b：点了示教、这一帧识别区域却在图外——示教只认这一帧，说清没教成（不悄悄留到下一帧去教）
            m_bOcvTeachPending = false;
            // 20261031 ZJH 说清没教成的原因
            strOcvError = QCoreApplication::translate("OcrTool", "识别区域在图外，这一帧没法示教字模：把件放好、区域落在图上再示教");
        }
        const bool bOk = bCountOk && bConfOk && bTextOk && bPatternOk && bOcvOk;   // 20260913 ZJH M6d / A-29；20260930 ZJH P8b 字模比对
        table.setScalar(ctx.strNode, QStringLiteral("text"), {strText});           // 20261031 ZJH 写回识别文本
        table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dConfidence});  // 20261031 ZJH 写回置信度
        table.setScalar(ctx.strNode, QStringLiteral("charCount"), {dCharCount});    // 20261031 ZJH 写回字符数
        table.setScalar(ctx.strNode, QStringLiteral("rejectCount"), {dRejectCount});  // 20261031 ZJH 写回拒识段数
        table.setScalar(ctx.strNode, QStringLiteral("lineCount"), {dLineCount});      // 20261031 ZJH 写回行数
        table.setScalar(ctx.strNode, QStringLiteral("lines"), lstLines);              // 20261031 ZJH 写回逐行文本
        // 20260930 ZJH P8b 字模比对的输出
        table.setScalar(ctx.strNode, QStringLiteral("ocvDiff"), {dOcvDiff});
        table.setScalar(ctx.strNode, QStringLiteral("ocvDiffs"), lstOcvDiffs);        // 20261031 ZJH 写回逐字差异
        table.setScalar(ctx.strNode, QStringLiteral("ocvCount"), {dOcvCount});        // 20261031 ZJH 写回分割字数
        table.setScalar(ctx.strNode, QStringLiteral("ocvTemplates"), {m_ocv.count()});  // 20261031 ZJH 写回字模数（示教后可能变了）
        // 20261031 ZJH 字模比对配置错：叠加照写，按配置错返回
        if (!strOcvError.isEmpty()) {
            // 字模比对配置错（同差分比对「宁可报错不要装作能算」）：识别结果与字框照写——示教前先看得到分割对不对——判定不出（ok 留假、检查项留空）
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            ctx.strError = strOcvError;  // 20261031 ZJH 原因交给宿主
            return abi::ToolStatus::ConfigError;  // 20261031 ZJH 按配置错返回（ok 留假）
        }
        QVector<abi::CheckItem> items;            // 20261031 ZJH 本帧检查项
        abi::CheckItem itCount;                   // 20261031 ZJH 字符数这一项
        // 20261031 ZJH 名字与来源字段
        itCount.strName = QStringLiteral("字符数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("charCount"));
        // 20261031 ZJH 读数、上下限与结论
        itCount.dValue = dCharCount; itCount.dMin = m_params.charCountMin(); itCount.dMax = m_params.charCountMax(); itCount.bOk = bCountOk;
        // 20260929 ZJH 超时写明原因与实际上限（0 = 自动时也写出生效的毫秒数）
        if (bFindTextTimedOut) {
            // 20261031 ZJH 说明：超时与生效的上限
            itCount.strNote = QCoreApplication::translate("OcrTool", "找文本超时（find_text 超过 %1 ms）没找完：缩小识别区域、调大最小字符高，或调大「单帧找文本上限」")
                                  .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
        } else if (bDeepTimedOut) {  // 20261031 ZJH 深度 OCR 超时
            // 20261027 ZJH A1-a1b 深度 OCR 超时：同上写明实际上限
            itCount.strNote = QCoreApplication::translate("OcrTool", "深度 OCR 超时（apply_deep_ocr 超过 %1 ms）没认完：缩小识别区域，或换「精简」模型")
                                  .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
        }
        items.push_back(itCount);  // 20261031 ZJH 字符数一项入表
        // 20260906 ZJH Ruling 35：charCount==0 时不发置信度这条 CheckItem，而不是发一条 dValue=NaN、bOk=true 的——
        // CheckItemRows.cpp 的防御规则 `strVerdict = (bOk && !bMissing) ? OK : NG`（U1-a Task 4 起接手，逻辑与
        // 旧版面板的 `bRowFail = !item.bOk || bNanValue` 等价）对 NaN 值一律标红，若这里带着
        // bOk=true 硬发一条 NaN 值的项，会被面板标红却又跟整体 ok=true 打架，看着自相矛盾。没有字符就没有这一行，
        // 面板只显示字符数与文本比对两项，语义上更准确（置信度本来就无从谈起，不是"有一条不合格的度量"）
        if (dCharCount != 0.0) {
            abi::CheckItem itConf;  // 20261031 ZJH 置信度这一项
            // 20261031 ZJH 名字与来源字段
            itConf.strName = QStringLiteral("置信度"); itConf.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("confidence"));
            // 20261031 ZJH 读数、下限、上限不限与结论
            itConf.dValue = dConfidence; itConf.dMin = m_params.confidenceMin(); itConf.dMax = 1e9; itConf.bOk = bConfOk;
            items.push_back(itConf);  // 20261031 ZJH 置信度一项入表
        }
        // 20260905 ZJH 字符比对只在 expectText 非空时加这一项：留空表示不比对，不该产出一条恒真的判定项占地方
        if (!m_params.expectText().isEmpty()) {
            abi::CheckItem itText;  // 20261031 ZJH 字符比对这一项
            // 20261031 ZJH 名字与来源字段（来源是识别文本）
            itText.strName = QStringLiteral("字符比对"); itText.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20260905 ZJH dMin=1.0、dMax=1e9（Ruling 29，一维码/二维码同款编码）：这里只是「相等与否」的 0/1 标记，
            // 不是真的有上限；dMax=dMin=1 会在面板显示成「1.000 / 1.000–1.000」，看着像精密度量容差区间，不可读。
            // dMax=1e9 让 CheckItem::unlimited(1e9) 为真，面板对上限显示「—」
            itText.dValue = bTextOk ? 1.0 : 0.0; itText.dMin = 1.0; itText.dMax = 1e9; itText.bOk = bTextOk;
            items.push_back(itText);  // 20261031 ZJH 字符比对一项入表
        }
        // 20260913 ZJH M6d / A-29：只在正则非空时出这一条（与「比对文本留空就不出项」同一条口径），
        // 追加在既有三条之后——检查项的行序在配方之间要稳定
        if (!m_params.pattern().isEmpty()) {
            abi::CheckItem itPat;  // 20261031 ZJH 字符正则这一项
            // 20261031 ZJH 名字与来源字段
            itPat.strName = QStringLiteral("字符正则"); itPat.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("text"));
            // 20261031 ZJH 0 / 1 标记，下限 1、上限不限
            itPat.dValue = bPatternOk ? 1.0 : 0.0; itPat.dMin = 1.0; itPat.dMax = 1e9; itPat.bOk = bPatternOk;
            items.push_back(itPat);  // 20261031 ZJH 字符正则一项入表
        }
        // 20260930 ZJH P8b：字模比对比成了才出（追加在既有各项之后，行序在配方之间稳定）。「字模差异」只在真逐字比过时出——
        // 字数对不上没比，那时只有「字模字数」一行红（一个根因一行红）
        if (!std::isnan(dOcvCount)) {
            // 20261031 ZJH 真逐字比过才出字模差异这一项
            if (!lstOcvDiffs.isEmpty()) {
                abi::CheckItem itOcv;  // 20261031 ZJH 字模差异这一项
                // 20261031 ZJH 名字与来源字段
                itOcv.strName = QStringLiteral("字模差异"); itOcv.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("ocvDiff"));
                // 20261031 ZJH 读数、下限不限、上限与结论
                itOcv.dValue = dOcvDiff; itOcv.dMin = -1e9; itOcv.dMax = m_params.ocvDiffMax(); itOcv.bOk = bOcvDiffOk;
                items.push_back(itOcv);  // 20261031 ZJH 字模差异一项入表
            }
            abi::CheckItem itTpl;        // 20261031 ZJH 字模字数这一项
            // 20261031 ZJH 名字与来源字段
            itTpl.strName = QStringLiteral("字模字数"); itTpl.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("ocvCount"));
            // 上下限都是字模张数：「3 / 3–3」一眼看出差几个；限由示教定，判定档里没有键可改（改限找不到键 = 不给改，是对的）
            itTpl.dValue = dOcvCount; itTpl.dMin = m_ocv.count(); itTpl.dMax = m_ocv.count(); itTpl.bOk = bOcvCountOk;
            items.push_back(itTpl);  // 20261031 ZJH 字模字数一项入表
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 写回检查项
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 写回叠加
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写回整体判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 跑成了（判定结果在 ok 里）
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛了异常
        m_bFontReady = false;   // 20260905 ZJH 字体句柄状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按失败返回
    }
}
}
