#include "ShapeMatchTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QStringList>   // 20260908 ZJH SM 后续波 W1-3：commitAssets/dropTmpFiles 用 QStringList 传三份资产路径
#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr Herror kErrTimeout = 9400;   // 20260907 ZJH H_ERR_TIMEOUT（HErrorDef.h:2929）：查找超时按业务未找到处理
constexpr Herror kErrClutterTooNear = 8515;   // 20260907 ZJH 裁定 T4-2：H_ERR_SM_CL_CONT（HErrorDef.h:2426）"Shape model contour too near to clutter region"
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260907 ZJH 0 = auto 的整型参数：HALCON 这些参数既收整数也收字符串 'auto'，两种类型只能在 HTuple 这层合流
HalconCpp::HTuple autoOr(int n) { return n > 0 ? HalconCpp::HTuple(static_cast<Hlong>(n)) : HalconCpp::HTuple("auto"); }
void setParam(const HalconCpp::HShapeModel& model, const char* szName, const HalconCpp::HTuple& htValue) { model.SetGenericShapeModelParam(HalconCpp::HTuple(szName), htValue); }
// 20260907 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀（沿用旧实现）
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;
    const Hlong nObj = cont.CountObj();
    for (Hlong i = 1; i <= nObj; ++i) {
        HalconCpp::HTuple rows, cols;
        cont.SelectObj(i).GetContourXld(&rows, &cols);
        const Hlong n = rows.Length();
        if (n < 2) continue;
        const Hlong nStep = n > 500 ? n / 500 : 1;
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));
        vec.push_back(item);
    }
    return vec;
}
// 20260908 ZJH 终审 I2（写侧的一半）：`.gshm` / `.contours.hobj` / `.model.json` 三份资产由**工位线程**在 train() 里写，
// 而编辑器的「检视」在**主线程**读同一批文件（EditorWindow.cpp beginInspect）。直接往目标路径写会留下一个毫秒级窗口：
// 用户点完「训练」（或区域会话「完成」，那条路径还会连着触发两次重训）随即点「检视」，就可能读到半份文件——
// `.contours.hobj` 读半截会抛异常、落进 catch 弹框（可接受），但 `.model.json` 读半截时 QJsonDocument::fromJson 返回
// 空对象、重心静默变 0，轮廓被画到图像左上角而**一条错都不报**。统一改成「先写 <path>.tmp、再改名覆盖」。
// 20260908 ZJH 收尾波 C3（措辞订正）：这**不是**真正的原子替换，早先的注释说过头了。Windows 的 QFile::rename
// 不覆盖已存在的目标，commitTmpFile 只能走 remove(旧) + rename(.tmp) 两步，两步之间存在一个「正式文件根本
// 不存在」的窗口，进程若恰在此刻被杀还会留下「只剩 .tmp、没有正式文件」的现场。它真正买到的是**读侧再也
// 读不到半份文件**：原来的暴露窗口是「写一份大文件的整个耗时」，现在只剩两次目录项操作，且窗口内读到的是
// 「文件不存在」（读侧会明明白白报错）而不是「半份内容」（读侧静默算错位置）。残余风险由读侧的缺键校验兜底
// ——EditorWindow::beginInspect 与本文件 readModelJson 各有一份
// 20260908 ZJH 已知限制（本波不做，见 docs/验收记录-SM.md §7.1）：三份资产各自提交、**不构成一个事务**。
// 中途失败会留下「新 .gshm + 旧 .model.json」这类错配组合；真要收口得写进同一个临时目录再整体改名，
// 或在 .model.json 里记一份三资产的版本号由读侧核对，代价都远大于本波的范围
// 20260908 ZJH SM 后续波 W1-3（上面这条限制的收口）：改法既不是「临时目录整体改名」也不是「版本号核对」，
// 而是「三份先全写成 .tmp、再集中改名，中途失败就把正式 json 删掉」——见下方 commitAssets 的整段说明。
// 仍然**不是**真正的原子事务（改名到一半崩掉，盘上还是新旧混装）。
// 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 2：上一句「错配组合不再对读侧可见」写绝对了，此处订正为分路径的
// 准确说法）——错配窗口按提交是否走完分成两种，**只有失败路径是完全不可见的**：
//   · 成功路径：窗口从「写一份大文件的整个耗时」缩到了 contours → gshm → json **三次改名之间**的两个瞬间。
//     读侧若恰在此刻读，看到的是「新 .contours + 旧 .gshm + 旧 .model.json」这类组合——毫秒级、但确实存在，
//     不能说不可见。兜底靠 json 排最后：json 换成新的时，前两份必定已经就位，反过来的错配（json 新、模型旧）
//     不会出现，而那才是会让读侧静默算错位姿的方向
//   · 失败路径：正式 json 被删掉（删不掉时文案要求用户手动删，见 commitAssets 的 pJsonRemoved），读侧一律走
//     「训练摘要不存在」→「尚未训练」的明确报错路，**不会**拿旧重心配新模型——这一半才是真正完全不可见的
// 20260908 ZJH 临时名把 `.tmp` 插在**最后一个扩展名之前**（x.contours.hobj → x.contours.tmp.hobj），不是简单地
// 追加在末尾。原因是实测踩到的 HALCON 行为：`WriteObject` 的文件名若不以 `.hobj` 结尾，它会**自己补上** `.hobj`
// ——写 `x.contours.hobj.tmp` 实际落盘的是 `x.contours.hobj.tmp.hobj`，随后的改名必然失败（源文件根本不存在）。
// 保留原扩展名对另外两份资产也无害（.json 与 .gshm 都只按路径原样读写），因此三处统一用这一种命名
QString tmpPathOf(const QString& strPath) {
    const int nSlash = qMax(strPath.lastIndexOf(QLatin1Char('/')), strPath.lastIndexOf(QLatin1Char('\\')));
    const int nDot = strPath.lastIndexOf(QLatin1Char('.'));
    if (nDot <= nSlash) return strPath + QStringLiteral(".tmp");   // 没有扩展名可插：退回「末尾追加」
    return strPath.left(nDot) + QStringLiteral(".tmp") + strPath.mid(nDot);
}
// 20260908 ZJH 把临时文件提交为正式文件：Windows 的 QFile::rename 不覆盖已存在的目标，必须先删旧的；
// 任何一步失败都把 .tmp 删干净再返回 false，不在磁盘上留下半截垃圾让下一次训练更难查
// 20260908 ZJH 收尾波 C3：不要把这两步读成「原子提交」——remove 与 rename 之间正式文件是缺席的（详见
// tmpPathOf 上方那段）。这里保证的只是「不留半份内容」，不是「任一时刻都能读到一份完整文件」
bool commitTmpFile(const QString& strTmp, const QString& strFinal) {
    if (QFile::exists(strFinal) && !QFile::remove(strFinal)) { QFile::remove(strTmp); return false; }
    if (!QFile::rename(strTmp, strFinal)) { QFile::remove(strTmp); return false; }
    return true;
}
// 20260908 ZJH SM 后续波 W1-3：把一批正式路径对应的 `.tmp` 逐个删掉；不存在就跳过，remove 失败也不报——
// 清理永远是尽力而为，绝不该反过来盖掉真正的失败原因。strAsset 为空串（assetStem 拿不到路径）时 tmpPathOf
// 会算出裸 ".tmp"，那是进程当前目录下的一个无关文件名，必须先挡掉
void dropTmpFiles(const QStringList& lstFinal) {
    for (const QString& strAsset : lstFinal) {
        if (strAsset.isEmpty()) continue;
        const QString strTmp = tmpPathOf(strAsset);
        if (QFile::exists(strTmp)) QFile::remove(strTmp);
    }
}
// 20260908 ZJH SM 后续波 W1-3（验收记录 §7.1 遗留项收口）：三份资产的**事务式**提交。原先是「写一份、提交一份」，
// 中途失败会在盘上留下「新 .gshm + 旧 .model.json」这类错配组合；现在改成 train() 先把三份都写成 `.tmp`，
// 一份都不提交，全部写成功后才调本函数集中改名。
// 提交顺序固定 contours → gshm → model.json，**json 排最后**：读侧（本文件 loadModel/readModelJson 与编辑器
// 主线程的「检视」）都拿 json 当门——json 在，才认为「训练好了」；把它排最后，前两份就一定是先就位的，
// 读侧不会遇到「json 说有模型、模型文件还没换过来」。
// 任一提交失败时做两件事：① 把**还没提交**的那几份 `.tmp` 删掉（失败的那一份 commitTmpFile 自己已经删过，
// 对不存在的文件再 remove 一次是无害的 no-op）；② 把**正式的 `.model.json` 删掉**——已经改名成功的那几份没法
// 改回去（硬删只会连上一次训练的成果一起毁掉），于是盘上必然是「新旧混装」，而旧 json 里的训练域重心配新模型
// 会让读侧静默算出偏掉的位姿、一条错都不报。删掉 json，读侧走的是「训练摘要不存在」→「尚未训练」这条明明白白
// 报错的路：停线好过错判。
// 注：commitTmpFile 的失败可能发生在 remove(旧) 之前（盘上其实还是完整的旧三份）或 rename 之前（旧文件已经没了），
// 从返回值区分不出来，所以一律按「已经破坏」处理——代价是偶尔白扔一份其实还能用的旧模型，方向是安全的那一侧。
// lstFinal 必须按提交顺序给，且**最后一个**必须是 `<stem>.model.json`（失败时要删的就是它）
// 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 3）：新增出参 pJsonRemoved——返回 false 时告诉调用方「正式 json
// 现在是不是真的不在盘上了」。原先调用方的文案无条件写「已删除 <json>」，可 QFile::remove 明明会失败（被别的
// 进程占着、只读、路径上是个目录…），删不掉时那句话就是假的：用户以为读侧已经失效，其实旧摘要还在，下一次
// 训练再失败仍旧是「旧重心配新模型」。语义取「**已不在盘上**」而不是「remove 返回了 true」——首次训练时正式
// json 本来就不存在，那已经是期望状态，不该报成一次删除失败
bool commitAssets(const QStringList& lstFinal, QString* pFailedPath, bool* pJsonRemoved) {
    // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 4）：把「最后一个必须是 .model.json」这条契约从注释升级成断言。
    // 失败分支删的是 lstFinal.back()，调用方哪天调换了顺序（比如为了先提交 json），删掉的就会是 .gshm 或
    // .contours.hobj——而 json 原样留着，正好是本函数极力要避免的那种错配，且不报任何错。Debug 下当场炸出来
    Q_ASSERT(!lstFinal.isEmpty() && lstFinal.back().endsWith(QLatin1String(".model.json")));
    for (int i = 0; i < lstFinal.size(); ++i) {
        if (commitTmpFile(tmpPathOf(lstFinal[i]), lstFinal[i])) continue;   // 这一份提交成功，继续下一份
        if (pFailedPath) *pFailedPath = lstFinal[i];   // 点名失败的是哪一份，文案里要用
        dropTmpFiles(lstFinal.mid(i));                 // 第 i 份起都还没提交，.tmp 一律清掉
        const QString strJson = lstFinal.back();
        // 正式 json 删掉（理由见上方）；删不掉时如实回报，由调用方改文案要求用户手动删
        const bool bGone = !QFile::exists(strJson) || QFile::remove(strJson);
        if (pJsonRemoved) *pJsonRemoved = bGone;
        return false;
    }
    return true;
}
// 20260907 ZJH 原点十字：两条 12 px 折线
QVector<abi::OverlayItem> originCross(double dRow, double dCol, abi::OverlayColor color) {
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color; h.pts = {QPointF(dCol - 6, dRow), QPointF(dCol + 6, dRow)};
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color; v.pts = {QPointF(dCol, dRow - 6), QPointF(dCol, dRow + 6)};
    return {h, v};
}
}
QVector<abi::FieldDesc> ShapeMatchTool::outputFields() const {
    return {field("base", "基准坐标系", QMetaType::UnknownType),
            field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"), field("angle", "角度", QMetaType::Double, "°"),
            field("score", "分数", QMetaType::Double), field("scaleRow", "行尺度", QMetaType::Double), field("scaleCol", "列尺度", QMetaType::Double),
            field("clutterScore", "杂波分数", QMetaType::Double), field("count", "个数", QMetaType::Int), field("found", "找到", QMetaType::Bool),
            field("rows", "行（全部）", QMetaType::QVariantList, "px", true), field("cols", "列（全部）", QMetaType::QVariantList, "px", true),
            field("angles", "角度（全部）", QMetaType::QVariantList, "°", true), field("scores", "分数（全部）", QMetaType::QVariantList, "", true),
            field("scaleRows", "行尺度（全部）", QMetaType::QVariantList, "", true), field("scaleCols", "列尺度（全部）", QMetaType::QVariantList, "", true),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
bool ShapeMatchTool::isLegacyModelFile() const { return m_params.modelFile().endsWith(QStringLiteral(".shm"), Qt::CaseInsensitive); }
QString ShapeMatchTool::assetStem() const {
    const QString strBase = !m_params.modelFile().isEmpty() ? abi::resolveRecipePath(m_params.modelFile()) : abi::resolveRecipePath(m_params.refImage());
    if (strBase.isEmpty()) return QString();
    // 20260907 ZJH 修复轮 1（Minor）：Windows 路径分隔符可能是 '\\'，只找 '/' 会在反斜杠路径下把 nSlash 算小，
    // 反斜杠之后、真正文件名之前的 '.' 被误当成扩展名分界点——用 qMax 兼容两种分隔符
    const int nSlash = qMax(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));
    const int nDot = strBase.lastIndexOf(QLatin1Char('.'));
    return nDot > nSlash ? strBase.left(nDot) : strBase;
}
bool ShapeMatchTool::loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const {
    const QString strPath = abi::resolveRecipePath(strRel);
    if (!QFile::exists(strPath)) { if (pErr) *pErr = QStringLiteral("%1文件不存在：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    pOut->ReadRegion(strPath.toStdString().c_str());
    double dR = 0, dC = 0;
    if (pOut->AreaCenter(&dR, &dC) <= 0) { if (pErr) *pErr = QStringLiteral("%1为空：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    // 20260907 ZJH 区域必须整个落在参考图内：与全图矩形做差，剩下面积 > 0 就是画到图外了
    HalconCpp::HRegion full;
    full.GenRectangle1(0.0, 0.0, static_cast<double>(ref.Height().L() - 1), static_cast<double>(ref.Width().L() - 1));
    if (pOut->Difference(full).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QStringLiteral("%1超出参考图：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    return true;
}
void ShapeMatchTool::applyTrainParams(const HalconCpp::HShapeModel& model) const {
    setParam(model, "num_levels", autoOr(m_params.numLevels()));
    setParam(model, "optimization", HalconCpp::HTuple("auto"));
    setParam(model, "metric", HalconCpp::HTuple(m_params.polarity().toUtf8().constData()));
    // 20260907 ZJH 经典单值 Contrast 等于「低阈 = 高阈」；旧方案只有 contrast 时沿用这个语义，别让低阈悄悄变成 auto
    const int nLow = m_params.contrastLow() > 0 ? m_params.contrastLow() : m_params.contrast();
    setParam(model, "contrast_high", autoOr(m_params.contrast()));
    setParam(model, "contrast_low", autoOr(nLow));
    setParam(model, "min_contrast", autoOr(m_params.minContrast()));
    if (m_params.scaleMode() == QStringLiteral("iso")) {
        setParam(model, "iso_scale_min", HalconCpp::HTuple(m_params.isoScaleMin()));
        setParam(model, "iso_scale_max", HalconCpp::HTuple(m_params.isoScaleMax()));
    } else if (m_params.scaleMode() == QStringLiteral("aniso")) {
        setParam(model, "scale_row_min", HalconCpp::HTuple(m_params.scaleRowMin()));
        setParam(model, "scale_row_max", HalconCpp::HTuple(m_params.scaleRowMax()));
        setParam(model, "scale_column_min", HalconCpp::HTuple(m_params.scaleColMin()));
        setParam(model, "scale_column_max", HalconCpp::HTuple(m_params.scaleColMax()));
    }
    setParam(model, "max_deformation", HalconCpp::HTuple(static_cast<Hlong>(m_params.maxDeformation())));
}
void ShapeMatchTool::applySearchParams() const {
    const double dStart = m_params.angleStartDeg() * kPi / 180.0;
    setParam(m_model, "angle_start", HalconCpp::HTuple(dStart));
    setParam(m_model, "angle_end", HalconCpp::HTuple(dStart + m_params.angleExtentDeg() * kPi / 180.0));   // 通用 API 叫 angle_end，不是 extent
    setParam(m_model, "min_score", HalconCpp::HTuple(m_params.minScore()));
    setParam(m_model, "num_matches", HalconCpp::HTuple(static_cast<Hlong>(m_params.numMatches())));
    setParam(m_model, "max_overlap", HalconCpp::HTuple(m_params.maxOverlap()));
    setParam(m_model, "greediness", HalconCpp::HTuple(m_params.greediness()));
    setParam(m_model, "subpixel", HalconCpp::HTuple(m_params.subpixel().toUtf8().constData()));
    setParam(m_model, "timeout", m_params.timeoutMs() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.timeoutMs())) : HalconCpp::HTuple("false"));
}
bool ShapeMatchTool::writeModelJsonTmp(double dCentRow, double dCentCol, QString* pErr) const {
    const Rect1 r = m_params.modelRoi();
    QJsonObject o;
    o.insert(QStringLiteral("refImage"), m_params.refImage());
    o.insert(QStringLiteral("maskFile"), m_params.maskFile());
    o.insert(QStringLiteral("clutterFile"), m_params.clutterFile());
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", r.dR1}, {"c1", r.dC1}, {"r2", r.dR2}, {"c2", r.dC2}});
    o.insert(QStringLiteral("domainCentroidRow"), dCentRow);
    o.insert(QStringLiteral("domainCentroidCol"), dCentCol);
    o.insert(QStringLiteral("originRow"), m_params.originRow());
    o.insert(QStringLiteral("originCol"), m_params.originCol());
    // 20260907 ZJH 裁定 R3：训练后读回的是估计值（'auto' 已被替换成数）
    o.insert(QStringLiteral("contrastLow"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_low"))[0].D());
    o.insert(QStringLiteral("contrastHigh"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_high"))[0].D());
    o.insert(QStringLiteral("minContrast"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("min_contrast"))[0].D());
    o.insert(QStringLiteral("numLevels"), static_cast<qint64>(m_model.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L()));
    o.insert(QStringLiteral("trainedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    QJsonObject build; m_params.toJson(build);
    o.insert(QStringLiteral("paramDigest"), QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(build).toJson(QJsonDocument::Compact), QCryptographicHash::Md5).toHex()));
    // 20260908 ZJH 终审 I2：写 <path>.tmp 而不是直接写目标——失败文案里仍然点名**正式路径**（用户关心的是那个文件，
    // 不是内部的临时名），所以下面三处消息统一用 strFinal 而不是 f.fileName()
    // 20260908 ZJH SM 后续波 W1-3：本函数只负责**写 .tmp**，改名交给 train() 里的 commitAssets 与另外两份一起做
    // （函数名也从 writeModelJson 改成 writeModelJsonTmp，免得读的人以为正式文件在这里就已经落定了）
    const QString strFinal = modelJsonPath();
    QFile f(tmpPathOf(strFinal));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QStringLiteral("写训练摘要失败：%1").arg(strFinal); return false; }
    // 20260907 ZJH 修复轮 1（Minor）：磁盘满/权限被收回等情况下 write() 可能只写一部分而不报错（返回值 < 待写字节数），
    // 不查返回值会把半份 JSON 当成功——之后 loadModel() 再读到的是截断文件，报错会很远、很难查到这里。flush() 逼落盘再确认
    const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Indented);
    const qint64 nWritten = f.write(ba);
    if (nWritten != ba.size() || !f.flush()) { f.close(); QFile::remove(f.fileName()); if (pErr) *pErr = QStringLiteral("写训练摘要失败（磁盘空间或权限）：%1").arg(strFinal); return false; }
    f.close();   // 20260908 ZJH 必须先关掉句柄再改名：Windows 上文件被本进程打开着 rename 会失败（改名在 commitAssets 里做）
    return true;
}
bool ShapeMatchTool::readModelJson(double* pCentRow, double* pCentCol, QString* pErr) const {
    QFile f(modelJsonPath());
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("训练摘要不存在：%1").arg(f.fileName()); return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (!o.contains(QStringLiteral("domainCentroidRow")) || !o.contains(QStringLiteral("domainCentroidCol"))) { if (pErr) *pErr = QStringLiteral("训练摘要缺重心：%1").arg(f.fileName()); return false; }
    *pCentRow = o.value(QStringLiteral("domainCentroidRow")).toDouble();
    *pCentCol = o.value(QStringLiteral("domainCentroidCol")).toDouble();
    return true;
}
bool ShapeMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("refImage 为空，无法训练"); return false; }
    try {
        HalconCpp::HImage ref;
        ref.ReadImage(strRef.toStdString().c_str());
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();
        // 20260903 ZJH 偏差：ShapeMatchParams.h 里 Rect1 是命名空间级结构体（quartz::tools::Rect1），不是嵌套在
        // ShapeMatchParams 里的成员类型，写成 ShapeMatchParams::Rect1 编译不过（C2039）；同一命名空间下直接用 Rect1
        const Rect1 r = m_params.modelRoi();
        HalconCpp::HRegion roi;
        roi.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);
        HalconCpp::HRegion domain = roi;
        if (!m_params.maskFile().isEmpty()) {
            HalconCpp::HRegion mask;
            if (!loadRegionFile(m_params.maskFile(), ref, "掩模", &mask, pErr)) { m_bHasModel = false; return false; }
            domain = roi.Difference(mask);   // 20260907 ZJH 训练域 = ROI − 掩模：HALCON 以模板图的 domain 为模型 ROI，掩模不需要别的 API
        }
        double dCentRow = 0, dCentCol = 0;
        if (domain.AreaCenter(&dCentRow, &dCentCol) <= 0) { if (pErr) *pErr = QStringLiteral("训练区为空（被掩模全部遮住或区域尺寸为 0）"); m_bHasModel = false; return false; }
        HalconCpp::HRegion clutter;
        m_bClutter = !m_params.clutterFile().isEmpty();
        if (m_bClutter && !loadRegionFile(m_params.clutterFile(), ref, "负区域", &clutter, pErr)) { m_bHasModel = false; return false; }
        HalconCpp::HShapeModel model;
        model.CreateGenericShapeModel();
        applyTrainParams(model);
        if (m_bClutter) {
            // 20260907 ZJH 训练前设负区域：文档保证此时按模板坐标给、变换自动估计；训练后再设就得自己给 clutter_hom_mat_2d
            model.SetGenericShapeModelObject(clutter, HalconCpp::HTuple("clutter_region"));
            setParam(model, "clutter_contrast", autoOr(m_params.clutterContrast()));
            setParam(model, "max_clutter", HalconCpp::HTuple(m_params.maxClutter()));
        }
        model.TrainGenericShapeModel(ref.ReduceDomain(domain));
        setParam(model, "origin_row", HalconCpp::HTuple(m_params.originRow()));
        setParam(model, "origin_column", HalconCpp::HTuple(m_params.originCol()));
        const HalconCpp::HXLDCont contours = model.GetShapeModelContours(1);   // 裁定 R8：设完原点再取
        const double dRefRow = dCentRow + m_params.originRow(), dRefCol = dCentCol + m_params.originCol();
        if (m_bClutter) {
            // 20260907 ZJH 文档：负区域不得与最终模型轮廓相交。轮廓从模型坐标系搬回参考图（平移到原点位置），转区域后与负区域求交
            HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
            const HalconCpp::HRegion contReg = contours.AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
            double dR = 0, dC = 0;
            if (contReg.Intersection(clutter).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QStringLiteral("负区域与模型轮廓相交，请把负区域画在轮廓之外"); m_bHasModel = false; return false; }
        }
        m_model = model;
        m_contours = contours;
        applySearchParams();
        const QString strModel = modelPath();
        if (!strModel.isEmpty()) {
            const int nSlash = strModel.lastIndexOf(QLatin1Char('/'));
            if (nSlash > 0) QDir().mkpath(strModel.left(nSlash));
            // 20260908 ZJH 终审 I2：模型与轮廓也走「先写 .tmp 再改名」——理由同 tmpPathOf 处的注释（主线程「检视」
            // 可能正好读到工位线程写了一半的文件）。WriteShapeModel/WriteObject 自身失败仍按老路抛 HException，
            // 由本函数末尾的 catch 统一译成「训练失败（...）」；这里只额外接住「改名替换不成功」这一种新失败
            // 20260908 ZJH SM 后续波 W1-3：第一阶段——三份**只写 .tmp，一份都不提交**。写到一半抛 HException 时
            // 盘上的正式三份还是完整的旧版本（一个都没动过），catch 里清掉孤儿 .tmp 就完事，读侧看到的仍是上一次
            // 训练的那一套配套资产，不会出现新旧混装
            const QString strCont = contoursPath();
            const QString strJson = modelJsonPath();
            const QString strTmpModel = tmpPathOf(strModel);
            const QString strTmpCont = tmpPathOf(strCont);
            m_model.WriteShapeModel(strTmpModel.toStdString().c_str());
            m_contours.WriteObject(strTmpCont.toStdString().c_str());
            if (!writeModelJsonTmp(dCentRow, dCentCol, pErr)) {
                // 20260908 ZJH 摘要 .tmp 都没写成（磁盘满/权限），此时一份都还没提交——把前两份 .tmp 清掉即可，
                // **不**动正式 json：盘上那套旧资产此刻仍然是自洽的，删它等于白毁一份还能用的模型
                dropTmpFiles({strModel, strCont, strJson});
                m_bHasModel = false;
                return false;
            }
            // 20260908 ZJH SM 后续波 W1-3：第二阶段——按 contours → gshm → model.json 集中提交（顺序与失败处理
            // 的全部理由见 commitAssets 上方）。失败文案点名的是**正式路径**，用户在资产目录里能直接对上号
            QString strFailed;
            // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 3）：文案按 json 是否真的从盘上消失分两支。删成功
            // （或本来就不存在）＝读侧已经失效，用户重训一次即可；删失败＝盘上还留着一份会让读侧静默算错位姿的
            // 旧摘要，必须让用户先手动删掉，绝不能像原先那样一律写「已删除」
            bool bJsonRemoved = false;
            if (!commitAssets({strCont, strModel, strJson}, &strFailed, &bJsonRemoved)) {
                if (pErr) *pErr = bJsonRemoved
                    ? QStringLiteral("提交模型资产失败（无法替换旧文件）：%1；已删除 %2，请重新训练").arg(strFailed, strJson)
                    : QStringLiteral("提交模型资产失败（无法替换旧文件）：%1；无法删除 %2，请手动删除后重新训练").arg(strFailed, strJson);
                m_bHasModel = false;
                return false;
            }
        }
        m_dRefRow = dRefRow;
        m_dRefCol = dRefCol;
        m_strNoModelReason.clear();
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        // 20260908 ZJH 收尾波 C3：训练中途抛异常时，把可能已经落盘的三份 `.tmp` 清掉。走到这里的典型情形是
        // 「.gshm 的 .tmp 写成功、.contours 的 .tmp 写到一半抛了」——commitTmpFile 自己那条失败路径早就清过 .tmp，
        // 但「还没走到 commit 就抛了」这一半原先没人管，会在资产目录里留下孤儿 `.tmp` 文件：它不会被任何读路径
        // 用到（读的永远是正式名），却一直占着盘，还让下一个人排查资产目录时多一份看不懂的噪声。
        // 用正式路径反推临时名（tmpPathOf 与写侧同一个函数，不会算出不同的名字）；不存在就跳过，remove 失败也
        // 不改变本函数的返回值——训练已经失败了，清理是尽力而为，不该反过来盖掉真正的失败原因
        // 20260908 ZJH SM 后续波 W1-3：原先这里内联一个 dropTmp lambda，与提交路径要用的清理逻辑一模一样；
        // 提成文件级的 dropTmpFiles 后两边共用一份（含 assetStem 为空时三条路径都是空串、没有 .tmp 可清的判断）。
        // 三份临时名分别是 <stem>.tmp.gshm、<stem>.contours.tmp.hobj、<stem>.model.tmp.json
        dropTmpFiles({modelPath(), contoursPath(), modelJsonPath()});
        // 20260907 ZJH 裁定 T4-2：负区域离最终轮廓太近/相交时，HALCON 自己在 TrainGenericShapeModel 内部就先抛
        // H_ERR_SM_CL_CONT（8515），根本走不到本函数下面那段训练后的 contours∩clutter 后置检查（那段检查因此退化成
        // 纵深防御，兜住 HALCON 内部校验万一比预期宽松的情形）——把这条路径的中文文案直接落在这里翻译，而不是让用户
        // 看着一句「训练失败（...）：HALCON error #8515: Shape model contour too near to clutter region」猜原因
        if (e.ErrorCode() == kErrClutterTooNear) { if (pErr) *pErr = QStringLiteral("负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外"); return false; }
        if (pErr) *pErr = QStringLiteral("训练失败（%1）：%2").arg(strRef, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::loadModel(QString* pErr) {
    if (isLegacyModelFile()) return false;   // 裁定 R1：旧 .shm 不读
    const QString strModel = modelPath();
    if (strModel.isEmpty() || !QFile::exists(strModel)) return false;
    try {
        double dCentRow = 0, dCentCol = 0;
        if (!readModelJson(&dCentRow, &dCentCol, pErr)) return false;   // 没有摘要就不知道原点在参考图哪里，不能拿 ROI 中心冒充
        m_model.ReadShapeModel(strModel.toStdString().c_str());
        // 20260907 ZJH 修复轮 1（Minor）：m_bClutter 是「这份模型训练时是否带了负区域」的事实位，应该问模型本身（use_clutter），
        // 不能只从当前 clutterFile 是否非空推断——旧写法在 clutterFile 为空但模型其实带了负区域时会把 m_bClutter 错记成 false，
        // run() 就会跳过 clutter_score 读取、把它当成 NaN 输出，实际上模型里这个字段是有意义的
        const HalconCpp::HTuple htUseClutter = m_model.GetGenericShapeModelParam(HalconCpp::HTuple("use_clutter"));
        m_bClutter = QString::fromUtf8(htUseClutter[0].S().Text()) == QStringLiteral("true");
        if (!m_params.clutterFile().isEmpty() && !m_bClutter) {
            // 20260907 ZJH V1 兜底（spec §5.4）：读回的模型若没带负区域，宁可重训也不能带着「以为有负区域」的模型跑
            if (pErr) *pErr = QStringLiteral("模型文件未保存负区域，请重新训练");
            return false;
        }
        setParam(m_model, "origin_row", HalconCpp::HTuple(m_params.originRow()));
        setParam(m_model, "origin_column", HalconCpp::HTuple(m_params.originCol()));
        m_contours = m_model.GetShapeModelContours(1);
        applySearchParams();
        m_dRefRow = dCentRow + m_params.originRow();
        m_dRefCol = dCentCol + m_params.originCol();
        m_strNoModelReason.clear();
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("读模型失败（%1）：%2").arg(strModel, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    ShapeMatchParams next;
    if (!next.fromSet(params, pErr)) return false;
    const bool bTrainRequested = m_bParamsEverSet && next.trainRequest() != m_params.trainRequest();
    const bool bSourceChanged = m_bParamsEverSet && next.modelSourceDiffers(m_params);
    const bool bBuildInputsChanged = m_bParamsEverSet && next.modelBuildInputsDiffer(m_params);
    m_params = next;
    m_bParamsEverSet = true;
    QString strErr;
    if (bTrainRequested) {
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
        return true;
    }
    if (bBuildInputsChanged) {
        // 20260907 ZJH 终审 C1 的正题（随 SM Task 3 扩到掩模/负区域/缩放/原点等全部训练期键）：建模输入改了，磁盘上那份模型是按
        // **旧输入**训的，读回来必错。有参考图就当场重训（属性表拖 ROI/改建模参数的默认路径，用户不必再记得点「训练」）；
        // 没有参考图就让模型作废，让 run() 明明白白报 ConfigError —— 宁可停线，也绝不能带着一个「像个数」的系统偏移继续判合格
        m_bHasModel = false;
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        m_strNoModelReason = QStringLiteral("未训练：模型区域/建模参数已改，而磁盘上的模型是按旧输入训的（不能复用），又没有参考图可重训 —— 请填 refImage 或递增 trainRequest 重训");
        return true;   // 20260904 ZJH 参数本身合法，applyParams 不算失败；不合格的是「当前没有可用模型」这个状态，由 run() 报
    }
    if (!m_bHasModel || bSourceChanged) {
        m_bHasModel = false;
        if (loadModel(&strErr)) return true;
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        if (isLegacyModelFile()) m_strNoModelReason = QStringLiteral("未训练：模型文件 %1 是旧版经典模型（.shm），本版本不再读取，请填 refImage 并点「训练」重建").arg(m_params.modelFile());
        else if (!strErr.isEmpty()) m_strNoModelReason = QStringLiteral("未训练：%1").arg(strErr);
        return true;
    }
    // 20260907 ZJH 只改了查找期键：经典 API 每次 find 传参，通用 API 的参数住在模型里，不写进去等于没改
    try {
        applySearchParams();
    } catch (HalconCpp::HException& e) {
        // 20260907 ZJH 修复轮 1（Minor）：这条路径不重训、不过 train()/loadModel() 的 try/catch，`SetGenericShapeModelParam`
        // 本身也可能因为非法取值（如 angle_start>angle_end）抛异常；不接住会直接终止进程，必须转成 applyParams 失败返回
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
    return true;
}
abi::ToolStatus ShapeMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});
    for (const char* szKey : {"row", "col", "angle", "scaleRow", "scaleCol", "clutterScore"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    for (const char* szKey : {"rows", "cols", "angles", "scores", "scaleRows", "scaleCols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!m_bHasModel) {
        ctx.strError = m_strNoModelReason.isEmpty() ? QStringLiteral("未训练：没有模型文件也没有参考图") : m_strNoModelReason;
        return abi::ToolStatus::ConfigError;
    }
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        Hlong nCount = 0;
        const HalconCpp::HGenericShapeModelResult res = m_model.FindGenericShapeModel(img, &nCount);
        if (nCount <= 0) {
            ctx.strError = QStringLiteral("未找到（minScore=%1）").arg(m_params.minScore());
            return abi::ToolStatus::Ok;   // 找不到是业务结果
        }
        struct Inst { double dRow, dCol, dAngle, dSr, dSc, dScore, dClutter; HalconCpp::HHomMat2D hoHom; };
        QVector<Inst> vec;
        for (Hlong i = 0; i < nCount; ++i) {
            const HalconCpp::HTuple sel(i);   // 裁定 R7：0 起下标
            Inst in;
            in.dRow = res.GetGenericShapeModelResult(sel, "row")[0].D();
            in.dCol = res.GetGenericShapeModelResult(sel, "column")[0].D();
            in.dAngle = res.GetGenericShapeModelResult(sel, "angle")[0].D();
            in.dSr = res.GetGenericShapeModelResult(sel, "scale_row")[0].D();
            in.dSc = res.GetGenericShapeModelResult(sel, "scale_column")[0].D();
            in.dScore = res.GetGenericShapeModelResult(sel, "score")[0].D();
            in.dClutter = m_bClutter ? res.GetGenericShapeModelResult(sel, "clutter_score")[0].D() : dNaN;
            in.hoHom = HalconCpp::HHomMat2D(res.GetGenericShapeModelResult(sel, "hom_mat_2d"));
            vec.push_back(in);
        }
        // 20260907 ZJH 排序：score 保持 HALCON 顺序（分数降序）；row/col 按位置，stable 保证并列时仍按分数
        if (m_params.sortBy() == QStringLiteral("row")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dRow != b.dRow ? a.dRow < b.dRow : a.dCol < b.dCol; });
        else if (m_params.sortBy() == QStringLiteral("col")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dCol != b.dCol ? a.dCol < b.dCol : a.dRow < b.dRow; });
        const Inst& first = vec.front();
        // 20260907 ZJH base：参考图坐标 → 当前图坐标 = 先把参考图点平移到模型坐标系（原点在 refRow/refCol），再套 HALCON 的 hom_mat_2d（含尺度）
        HalconCpp::HHomMat2D toModel; toModel.HomMat2dIdentity(); toModel = toModel.HomMat2dTranslate(-m_dRefRow, -m_dRefCol);
        const HalconCpp::HHomMat2D base = first.hoHom.HomMat2dCompose(toModel);
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);
        QVariantList rows, cols, angles, scores, srs, scs;
        for (const Inst& in : vec) { rows << in.dRow; cols << in.dCol; angles << in.dAngle * 180.0 / kPi; scores << in.dScore; srs << in.dSr; scs << in.dSc; }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {first.dRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {first.dCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {first.dAngle * 180.0 / kPi});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {first.dScore});
        table.setScalar(ctx.strNode, QStringLiteral("scaleRow"), {first.dSr});
        table.setScalar(ctx.strNode, QStringLiteral("scaleCol"), {first.dSc});
        table.setScalar(ctx.strNode, QStringLiteral("clutterScore"), {first.dClutter});
        table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nCount)});
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});
        table.setScalar(ctx.strNode, QStringLiteral("rows"), rows); table.setScalar(ctx.strNode, QStringLiteral("cols"), cols);
        table.setScalar(ctx.strNode, QStringLiteral("angles"), angles); table.setScalar(ctx.strNode, QStringLiteral("scores"), scores);
        table.setScalar(ctx.strNode, QStringLiteral("scaleRows"), srs); table.setScalar(ctx.strNode, QStringLiteral("scaleCols"), scs);
        const bool bScoreOk = abi::CheckItem::inRange(first.dScore, m_params.scoreMin(), 1e9);
        const bool bCountOk = m_params.countMin() <= 0 || nCount >= m_params.countMin();
        const bool bOk = bScoreOk && bCountOk;
        QVector<abi::CheckItem> items;
        abi::CheckItem itScore; itScore.strName = QStringLiteral("分数"); itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));
        itScore.dValue = first.dScore; itScore.dMin = m_params.scoreMin(); itScore.bOk = bScoreOk; items.push_back(itScore);
        if (m_params.countMin() > 0) {
            abi::CheckItem itCount; itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
            itCount.dValue = static_cast<double>(nCount); itCount.dMin = m_params.countMin(); itCount.strUnit = QStringLiteral("个"); itCount.bOk = bCountOk; items.push_back(itCount);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        QVector<abi::OverlayItem> ov;
        for (int i = 0; i < vec.size(); ++i) {
            const abi::OverlayColor color = i == 0 ? (bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng) : abi::OverlayColor::Info;
            ov += contoursToOverlay(m_contours.AffineTransContourXld(vec[i].hoHom), color);
        }
        ov += originCross(first.dRow, first.dCol, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        if (e.ErrorCode() == kErrTimeout) {
            // 20260907 ZJH 裁定 R4：超时是业务「未找到」，不是设备故障；表里的缺省值（found=false、count=0）已经在函数头写好
            ctx.strError = QStringLiteral("超时（timeoutMs=%1）").arg(m_params.timeoutMs());
            return abi::ToolStatus::Ok;
        }
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
