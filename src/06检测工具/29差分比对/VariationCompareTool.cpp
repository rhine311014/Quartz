#include "VariationCompareTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include "AssetLock.h"     // 20260929 ZJH 规范审查 P2-a：assetLockFor（四个训练型算子共用）
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 输出字段声明：界面、判定和下游节点按这些名字取值
QVector<abi::FieldDesc> VariationCompareTool::outputFields() const {
    // 20261031 ZJH 差异统计、最大差异的位置、占比、训练张数，加上通过、检查项、叠加三个保留字段
    return {field("count", "差异个数", QMetaType::Int),
            field("areaSum", "差异总面积", QMetaType::Double, "px2"),
            field("areaMax", "最大差异面积", QMetaType::Double, "px2"),
            field("row", "最大差异行", QMetaType::Double, "px"), field("col", "最大差异列", QMetaType::Double, "px"),
            field("areaRatio", "差异占比", QMetaType::Double),
            // 20260913 ZJH 模型是用几张图训的——现场判断「这个模型靠不靠谱」的第一手依据。
            // 训练张数太少，方差估不准，要么满屏误报要么什么都检不出
            field("trainCount", "训练张数", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 作废模型：句柄换成空的，训练态、张数、图幅清零
void VariationCompareTool::resetModel() {
    // 20260913 ZJH HVariationModel 是引用计数句柄，直接赋一个新的空句柄即可；
    // 不调 ClearVariationModel——那是清内容不是释放，且对未 create 的句柄会抛异常
    m_model = HalconCpp::HVariationModel();
    m_bTraining = false;  // 20261031 ZJH 不在累加
    m_bReady = false;     // 20261031 ZJH 不可比对
    m_nTrainCount = 0;    // 20261031 ZJH 训练张数归零
    m_nModelW = 0;        // 20261031 ZJH 模型图幅宽清零
    m_nModelH = 0;                 // 20261031 ZJH 模型图幅高清零
    m_bPreparedKeyValid = false;   // 20260928 ZJH 段 8：模型没了，记下的阈值键随之作废
}

// 20260928 ZJH HALCON 优化段 8：当前参数对应的阈值键。不分开时过暗两项归零——
// 那两项此时不参与 prepare，改了也不该触发一次重新 prepare
VariationCompareTool::ThresholdKey VariationCompareTool::currentThresholdKey() const {
    ThresholdKey k;  // 20261031 ZJH 待填的键
    k.dAbs = m_params.absThreshold();  // 20261031 ZJH 过亮绝对阈值
    k.dVar = m_params.varThreshold();  // 20261031 ZJH 过亮方差倍数
    k.bSplit = m_params.splitDark();   // 20261031 ZJH 是否亮暗分开
    if (k.bSplit) {                    // 20261031 ZJH 分开时才填过暗两项
        k.dAbsDark = m_params.absThresholdDark();  // 20261031 ZJH 过暗绝对阈值
        k.dVarDark = m_params.varThresholdDark();  // 20261031 ZJH 过暗方差倍数
    }
    return k;  // 20261031 ZJH 返回按当前参数算出的键
}

// 20260928 ZJH HALCON 优化段 8：按当前参数 prepare。分开时两个阈值都传两值元组 [过亮, 过暗]
// （prepare_variation_model 文档：AbsThreshold / VarThreshold 各 1 或 2 个值，[0] 管过亮、[1] 管过暗）；
// 先 prepare 成功再记键——抛异常时键保持原状，下一帧会再试
void VariationCompareTool::prepareThresholds() {
    const ThresholdKey key = currentThresholdKey();       // 20261031 ZJH 当前参数对应的键
    HalconCpp::HTuple htAbs(key.dAbs), htVar(key.dVar);   // 过亮（不分开时两个方向共用）
    if (key.bSplit) {  // 20261031 ZJH 亮暗分开：两个阈值都变成两值元组
        htAbs.Append(key.dAbsDark);                        // 第二个元素 = 过暗
        htVar.Append(key.dVarDark);                        // 20261031 ZJH 方差倍数的第二个元素 = 过暗
    }
    m_model.PrepareVariationModel(htAbs, htVar);           // 20261031 ZJH 按这套阈值 prepare，抛异常就不记键
    m_preparedKey = key;  // 20261031 ZJH prepare 成功才记下这套键
    m_bPreparedKeyValid = true;  // 20261031 ZJH 键有效
}

// 20261031 ZJH 收参数：校验通过后比对四个计数器，变了就记成待处理请求
bool VariationCompareTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    VariationCompareParams next;  // 20261031 ZJH 先校验到临时对象，被拒时不动当前参数
    if (!next.fromSet(params, pErr)) return false;  // 20261031 ZJH 被拒：原参数与请求标志都不动
    if (m_bParamsEverSet) {       // 20261031 ZJH 收到过参数之后，计数器变了才算点击
        // 20260913 ZJH 只**记下**有人点了按钮，模型操作一律留给 run()（理由见 .h 的类注释）。
        // 用 ||= 而不是 =：两次 applyParams 之间没跑过 run 时，先前的请求不能被后一次冲掉
        m_bPendingTrain  = m_bPendingTrain  || next.trainRequest() != m_nLastTrain;
        m_bPendingFinish = m_bPendingFinish || next.finishRequest() != m_nLastFinish;  // 20261031 ZJH 完成训练请求
        m_bPendingClear  = m_bPendingClear  || next.clearRequest() != m_nLastClear;    // 20261031 ZJH 清空请求
        m_bPendingFolder = m_bPendingFolder || next.folderTrainRequest() != m_nLastFolder;  // 20261031 ZJH 文件夹训练请求
    }
    m_nLastTrain = next.trainRequest();  // 20261031 ZJH 记下逐帧训练计数，下次与它比
    m_nLastFinish = next.finishRequest();     // 20261031 ZJH 记下完成训练计数
    m_nLastClear = next.clearRequest();       // 20261031 ZJH 记下清空计数
    m_nLastFolder = next.folderTrainRequest();  // 20261031 ZJH 记下文件夹训练计数
    const QString strOldStem = assetStem();   // 20261029 ZJH 改参前的资产基名（此刻 m_params 还是旧的）
    m_params = next;  // 20261031 ZJH 换上新参数
    // 20261029 ZJH 全仓审核 A5 第 4 条：同一实例热改 modelFile（属性表改参 → StationRunner::setParam → 原实例 applyParams，不重建实例）。
    // run() 里的装载条件以 !m_bReady 打头，内存里已有模型时「基名变了才重试」永远到不了——界面显示新路径，节点照旧拿上一份模型比。
    // 基名变了就作废当前模型（含没完成的训练态：类注释「中途换参数就没了」）并忘掉装载记录，下一帧按新基名走装载
    // （与灰度匹配 / 形变匹配 applyParams 的 bSourceChanged 同一条裁定）。第一次 apply 时还没有模型，不必作废
    if (m_bParamsEverSet && assetStem() != strOldStem) {
        resetModel();               // 20261029 ZJH 旧模型作废：m_bReady / m_bTraining 都回到假
        m_strLoadedFrom.clear();    // 20261029 ZJH 忘掉「已试过哪个基名」，下一帧必定按新基名试装
        m_strLoadError.clear();     // 20261029 ZJH 旧基名的装载失败原因不再适用（新基名为空时报「尚未示教」）
    }
    m_bParamsEverSet = true;        // 20261031 ZJH 此后的计数器变化才算点击
    return true;                    // 20261031 ZJH 接受
}

namespace {
// 20260913 ZJH 按 assetStem 的互斥，照形状匹配 U1-d 终审 C1 那一套：
// 节点设置窗口点「训练」走**工位线程**，而本地执行器的工作线程此刻可能正好 instantiate + 装载
// 同一个节点——两条线程、两个实例、同一组文件。不加锁会撞出「写了一半的 .vam 被读走」。
// **按基名而不是全局一把锁**：不同节点/不同产品的模型文件互不相干，全局锁会让 A 工位的训练
// 平白等 B 工位训完
// 20260929 ZJH 规范审查 P2-a：assetLockFor 挪到 06检测工具/00公共/AssetLock.h，四个训练型算子共用一份。原来这里照抄的那份
// 没有把键规范化（形状匹配那份有：反斜杠 / 大小写 / a/./x 算同一个文件），同一份资产换种写法会拿到两把锁；合并后一并补上
}   // namespace

// 20261031 ZJH 资产基名：模型文件路径按配方目录解析后去掉扩展名
QString VariationCompareTool::assetStem() const {
    const QString strBase = abi::resolveRecipePath(m_params.modelFile());  // 20261031 ZJH 相对路径按配方目录解
    if (strBase.isEmpty()) return QString();  // 20261031 ZJH 没填路径：没有基名
    // 20260913 ZJH 分隔符 '/' 与反斜杠都要认：只找 '/' 会在反斜杠路径下把 nSlash 算小，
    // 反斜杠之后、真正文件名之前的 '.' 被误当成扩展名分界点（形状匹配在这里修过一次）
    const qsizetype nSlash = qMax(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strBase.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return nDot > nSlash ? strBase.left(nDot) : strBase;            // 20261031 ZJH 点在最后一个分隔符之后才是扩展名
}

// 20261031 ZJH 落盘：写 .vam 与 .model.json，先写临时文件再整体改名
bool VariationCompareTool::saveAssets(QString* pErr) const {
    const QString strStem = assetStem();  // 20261031 ZJH 资产基名
    if (strStem.isEmpty()) return true;   // 没给路径 = 只在内存里训练，不是错误
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);  // 20261031 ZJH 同一基名共用一把锁
    std::lock_guard<std::mutex> guard(*pLock);                        // 20261031 ZJH 整个落盘过程持锁
    const QString strVam = strStem + QStringLiteral(".vam");          // 20261031 ZJH 正式模型文件
    const QString strJson = strStem + QStringLiteral(".model.json");  // 20261031 ZJH 正式元数据
    const QString strTmpVam = strStem + QStringLiteral(".tmp.vam");   // 20261031 ZJH 临时模型文件
    const QString strTmpJson = strStem + QStringLiteral(".tmp.model.json");  // 20261031 ZJH 临时元数据
    QDir().mkpath(QFileInfo(strVam).absolutePath());                  // 20261031 ZJH 目录不存在就建
    // 20260913 ZJH 先写两份 .tmp 再整体改名提交：中途失败只会留下 .tmp，绝不会在盘上留下
    // 「新模型 + 旧元数据」这种错配组合——那种组合读回来是一个**看着能用但训练张数是假的**模型
    auto cleanupTmp = [&] { QFile::remove(strTmpVam); QFile::remove(strTmpJson); };
    try {  // 20261031 ZJH 写模型的 HALCON 异常就地接住
        m_model.WriteVariationModel(strTmpVam.toStdString().c_str());  // 20261031 ZJH 先写临时模型
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 写模型失败
        cleanupTmp();  // 20261031 ZJH 删掉写了一半的临时文件
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "写模型失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 落盘失败
    }
    QJsonObject meta;  // 20261031 ZJH 元数据
    meta.insert(QStringLiteral("trainCount"), m_nTrainCount);  // 20261031 ZJH 训练张数
    meta.insert(QStringLiteral("width"), static_cast<double>(m_nModelW));  // 20261031 ZJH 模型图幅宽
    meta.insert(QStringLiteral("height"), static_cast<double>(m_nModelH));  // 20261031 ZJH 模型图幅高
    meta.insert(QStringLiteral("absThreshold"), m_params.absThreshold());   // 20261031 ZJH 训练时的绝对阈值（只作记录，装载不读）
    meta.insert(QStringLiteral("varThreshold"), m_params.varThreshold());   // 20261031 ZJH 训练时的方差倍数（只作记录，装载不读）
    meta.insert(QStringLiteral("alignByBase"), m_params.alignByBase());     // 20261031 ZJH 训练时的摆正开关，装载时核对
    meta.insert(QStringLiteral("trainedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));  // 20261031 ZJH 训练时间
    QFile fJson(strTmpJson);  // 20261031 ZJH 临时元数据文件
    // 20261031 ZJH 打不开或写失败
    if (!fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || fJson.write(QJsonDocument(meta).toJson(QJsonDocument::Indented)) < 0) {
        cleanupTmp();         // 20261031 ZJH 删掉临时文件
        // 20261031 ZJH 报出临时元数据路径
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "写元数据失败：%1").arg(strTmpJson);
        return false;         // 20261031 ZJH 落盘失败
    }
    fJson.close();            // 20261031 ZJH 关闭临时元数据
    QFile::remove(strVam); QFile::remove(strJson);  // 20261031 ZJH 先删旧的正式文件，改名才不会撞名
    if (!QFile::rename(strTmpVam, strVam) || !QFile::rename(strTmpJson, strJson)) {  // 20261031 ZJH 两份临时文件改成正式名
        cleanupTmp();         // 20261031 ZJH 删掉残留的临时文件
        // 20261031 ZJH 报出正式模型路径
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "提交模型文件失败：%1").arg(strVam);
        return false;         // 20261031 ZJH 落盘失败
    }
    return true;              // 20261031 ZJH 落盘成功
}

// 20261031 ZJH 装载：读回模型与元数据，摆正开关与当前设置不一致就拒绝
bool VariationCompareTool::loadAssets(QString* pErr) {
    const QString strStem = assetStem();  // 20261031 ZJH 资产基名
    if (strStem.isEmpty()) return false;  // 20261031 ZJH 没填路径：无从装载
    const std::shared_ptr<std::mutex> pLock = assetLockFor(strStem);  // 20261031 ZJH 同一基名共用一把锁
    std::lock_guard<std::mutex> guard(*pLock);                        // 20261031 ZJH 装载期间持锁
    const QString strVam = strStem + QStringLiteral(".vam");          // 20261031 ZJH 模型文件
    const QString strJson = strStem + QStringLiteral(".model.json");  // 20261031 ZJH 元数据文件
    if (!QFile::exists(strVam)) {  // 20261031 ZJH 模型文件不在：还没示教过
        // 20261031 ZJH 报出缺的模型路径
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "模型文件不存在：%1（请先示教）").arg(strVam);
        return false;              // 20261031 ZJH 装载失败
    }
    QFile fJson(strJson);          // 20261031 ZJH 元数据
    if (!fJson.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 元数据打不开
        // 20261031 ZJH 报出缺的元数据路径
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "元数据不存在：%1（模型与它是一对，缺一不可）").arg(strJson);
        return false;                        // 20261031 ZJH 装载失败
    }
    const QJsonObject meta = QJsonDocument::fromJson(fJson.readAll()).object();  // 20261031 ZJH 解析元数据
    fJson.close();  // 20261031 ZJH 读完即关
    const bool bSavedAlign = meta.value(QStringLiteral("alignByBase")).toBool();  // 20261031 ZJH 训练时的摆正开关
    // 20260913 ZJH 训练与比对必须在**同一个坐标系**里。落盘时开着摆正、现在关着（或反过来），
    // 模型与被检图就对不上——而表现出来是「零件到处都不一样」，现场根本想不到是这个开关。
    // 所以宁可拒绝装载，也不让它带着一个说不清的坐标系跑下去
    if (bSavedAlign != m_params.alignByBase()) {
        // 20261031 ZJH 报出训练时与当前的开关
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "模型是在「按基准摆正 = %1」下训练的，当前设置是 %2："
                                         "训练与比对必须在同一个坐标系里，请改回来或重新示教")
                              .arg(bSavedAlign ? QCoreApplication::translate("VariationCompareTool", "开") : QCoreApplication::translate("VariationCompareTool", "关"),
                                   m_params.alignByBase() ? QCoreApplication::translate("VariationCompareTool", "开") : QCoreApplication::translate("VariationCompareTool", "关"));
        return false;  // 20261031 ZJH 拒绝装载
    }
    try {              // 20261031 ZJH 读模型的 HALCON 异常就地接住
        m_model.ReadVariationModel(strVam.toStdString().c_str());  // 20261031 ZJH 读回方差模型
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读模型失败
        // 20261031 ZJH 报出 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "读模型失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 装载失败
    }
    m_nTrainCount = meta.value(QStringLiteral("trainCount")).toInt();  // 20261031 ZJH 训练张数
    m_nModelW = static_cast<Hlong>(meta.value(QStringLiteral("width")).toDouble());  // 20261031 ZJH 模型图幅宽
    m_nModelH = static_cast<Hlong>(meta.value(QStringLiteral("height")).toDouble());  // 20261031 ZJH 模型图幅高
    m_bModelAlignByBase = bSavedAlign;  // 20261031 ZJH 记下模型的摆正开关，每帧比对前再核
    m_bTraining = false;                // 20261031 ZJH 装载的是完成态，不在累加
    m_bReady = true;                    // 20261031 ZJH 可以比对
    // 20260928 ZJH 段 8：.vam 里烤的是**训练当时**的阈值；作废记下的键，下一次比对前按当前配方的阈值重新 prepare
    // （会话基准 B6：装载后的模型重新 prepare 立即生效）。不作废的话，若上一个模型记下的键恰好等于当前参数，就会漏掉这一次
    m_bPreparedKeyValid = false;
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 文件夹训练：清空后按文件名顺序把目录里的图一次训完并 prepare
bool VariationCompareTool::trainFromFolder(QString* pErr) {
    // 20260913 ZJH **先清空**当前累加的训练态。不允许两种来源混进同一个模型——
    // 攒了一半又混一批，模型里到底有什么就说不清了，而这种模型出的误判在现场根本查不出原因。
    // 这一条写在参数提示里，用例 ④ 专门照它
    resetModel();
    QDir dir(abi::resolveRecipePath(m_params.trainFolder()));  // 20261031 ZJH 训练目录，相对路径按配方目录解
    // 20261031 ZJH 只认常见图片后缀，按文件名排序
    const QStringList lstFiles = dir.entryList(
        QStringList{QStringLiteral("*.png"), QStringLiteral("*.bmp"), QStringLiteral("*.jpg"),
                    QStringLiteral("*.jpeg"), QStringLiteral("*.tif"), QStringLiteral("*.tiff")},
        QDir::Files, QDir::Name);
    if (lstFiles.isEmpty()) {  // 20261031 ZJH 一张图都没有
        // 20261031 ZJH 报出目录
        if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "训练文件夹里没有图片：%1").arg(dir.absolutePath());
        return false;          // 20261031 ZJH 训练失败
    }
    for (const QString& strName : lstFiles) {  // 20261031 ZJH 逐张训练
        const std::string strPath = dir.absoluteFilePath(strName).toStdString();  // 20261031 ZJH 图片绝对路径
        HalconCpp::HImage img;                 // 20261031 ZJH 本张图
        img.ReadImage(strPath.c_str());        // 20261031 ZJH 读图
        const Hlong nW = img.Width(), nH = img.Height();  // 20261031 ZJH 本张图幅
        if (!m_bTraining) {                    // 20261031 ZJH 第一张：按它的图幅建模型
            m_model.CreateVariationModel(nW, nH, "byte", "standard");  // 20261031 ZJH 宽在前、byte 型、标准模式
            m_nModelW = nW; m_nModelH = nH;    // 20261031 ZJH 记下模型图幅
            m_bTraining = true;                // 20261031 ZJH 进入累加态
        } else if (nW != m_nModelW || nH != m_nModelH) {               // 20261031 ZJH 后面的图幅与第一张不一致
            // 一张对不上就整体失败并说清是哪一张：训到一半的模型比没有模型更难查
            const Hlong nExpW = m_nModelW, nExpH = m_nModelH;
            resetModel();  // 20261031 ZJH 作废训到一半的模型
            // 20261031 ZJH 报出哪一张、各是多大
            if (pErr) *pErr = QCoreApplication::translate("VariationCompareTool", "文件夹里的图尺寸不一致：%1 是 %2×%3，前面的是 %4×%5")
                                  .arg(strName).arg(nW).arg(nH).arg(nExpW).arg(nExpH);
            return false;  // 20261031 ZJH 训练失败
        }
        m_model.TrainVariationModel(img);  // 20261031 ZJH 并进这一张
        ++m_nTrainCount;                   // 20261031 ZJH 训练张数加一
    }
    prepareThresholds();   // 20260928 ZJH 段 8：统一出口（含亮暗分开），并记下这套阈值
    m_bModelAlignByBase = m_params.alignByBase();  // 20261031 ZJH 记下训练时的摆正开关
    m_bReady = true;       // 20261031 ZJH 可以比对
    return true;           // 20261031 ZJH 训练成功
}

// 20261031 ZJH 每帧执行：先处理示教请求（清空、文件夹训练、逐帧累加、完成），再比对并判定
abi::ToolStatus VariationCompareTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「量不出来」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项先清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加先清空
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 差异个数先写 0
    table.setScalar(ctx.strNode, QStringLiteral("trainCount"), {m_nTrainCount});  // 20261031 ZJH 训练张数照实写
    for (const char* szKey : {"areaSum", "areaMax", "row", "col", "areaRatio"})   // 20261031 ZJH 其余读数先写 NaN
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 上游图不在表里：接线错误
        // 20260913 ZJH 缺图**先于**缺模型：没有图连「要不要比」都谈不上，而且这是接线错误不是配置错误
        ctx.strError = QCoreApplication::translate("VariationCompareTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入缺失按 BadInput 报
    }
    // 20260928 ZJH HALCON 优化段 7：本帧有没有**改动过模型**（文件夹训练 / 逐帧累加 / 完成训练）。
    // 只有改动过，异常才让模型「状态不明」、需要作废；比对阶段（compare_variation_model 只读模型）抛的异常——
    // 例如相机切到 Mono10/12 送来 16 位图报 #9001——模型完好，作废它只会让节点永久停在「尚未示教」
    // （文件装载的模型更糟：m_strLoadedFrom 未变，永远不会再重装）。声明在 try 外：catch 要读它
    bool bModelTouched = false;
    try {  // 20261031 ZJH HALCON 异常统一在末尾接住
        const HalconCpp::HImage imgRaw = table.image(m_params.imageFrom());  // 20261031 ZJH 上游原图
        // 20260913 ZJH 对位：差分比对是**逐像素**比，来料偏一点就满屏差异。缺省按基准把图摆正到
        // 参考系再比（与几何校正 align 模式同一套矩阵与像素口径——affine_trans_image 与
        // transformBasePoint 同属像素口径，直接用矩阵的逆，不需要 ±0.5 换算）。
        // **上游已经串了几何校正摆正时必须关掉它**，否则会校正两次——那是本节点最容易配错的地方，
        // 而且配错的表现（整幅偏移导致的假差异）看上去很像「零件真的不一样」。
        // 训练与比对必须用同一个设置，否则模型与被检图不在同一个坐标系里
        HalconCpp::HImage img = imgRaw;
        if (m_params.alignByBase()) {  // 20261031 ZJH 按基准把图摆正到参考系
            const HalconCpp::HHomMat2D hoInv = ctx.hoBase.HomMat2dInvert();  // 20261031 ZJH 基准的逆：当前图到参考图
            // 20261031 ZJH 双线性插值摆正，图幅不变
            img = imgRaw.AffineTransImage(hoInv, HalconCpp::HString("bilinear"), HalconCpp::HString("false"));
            // 20260913 ZJH **摆正必然在图边空出一条带**（转过去/挪过去之后原来没有像素的地方），
            // affine_trans_image 把它填成 0，而模型在那里是正常的背景灰度——不处理的话
            // 每一帧都会沿图边报出一圈假差异，而且**来料偏得越多带越宽**，现场只会看到
            // 「一动就满屏 NG」。写这条用例时才想到这一层。
            // 做法：把原图矩形过同一个矩阵得到**有效区**，与图幅求交后 reduce_domain——
            // 空出来的那条带就不参与比对了。affine_trans_region 与 affine_trans_image
            // 同属像素口径，两者的边界能对上，不需要 ±0.5 换算
            HalconCpp::HRegion hoFull;
            // 20261031 ZJH 原图的整幅矩形
            hoFull.GenRectangle1(0.0, 0.0, static_cast<double>(imgRaw.Height() - 1),
                                 static_cast<double>(imgRaw.Width() - 1));
            // 20261031 ZJH 整幅矩形过同一个矩阵，得到摆正后的有效区
            const HalconCpp::HRegion hoValid = hoFull.AffineTransRegion(hoInv, HalconCpp::HString("nearest_neighbor"));
            img = img.ReduceDomain(hoValid.Intersection(hoFull));  // 20261031 ZJH 有效区与图幅求交后限域
        }
        // 20260913 ZJH 用 **imgRaw** 的图幅比对模型尺寸，不用 img 的：reduce_domain 之后
        // Width()/Height() 仍是整幅（域变了、图幅没变），但写清楚更不容易被后来的人改错
        const Hlong nImgW = imgRaw.Width(), nImgH = imgRaw.Height();

        // ---- 训练态迁移。顺序有意义：清空 → 文件夹训练 → 逐帧累加 → 完成 ----
        if (m_bPendingClear) { m_bPendingClear = false; resetModel(); }
        if (m_bPendingFolder) {     // 20261031 ZJH 有文件夹训练请求
            m_bPendingFolder = false;  // 20261031 ZJH 消费掉这个请求
            bModelTouched = true;   // 20260928 ZJH 段 7：文件夹训练会重建模型
            if (!trainFromFolder(&ctx.strError) || !saveAssets(&ctx.strError)) {  // 20261031 ZJH 训练或落盘失败：配置错误
                table.setScalar(ctx.strNode, QStringLiteral("trainCount"), {m_nTrainCount});  // 20261031 ZJH 报出已训张数
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
            }
        }
        if (m_bPendingTrain) {      // 20261031 ZJH 有逐帧累加请求
            m_bPendingTrain = false;  // 20261031 ZJH 消费掉这个请求
            bModelTouched = true;   // 20260928 ZJH 段 7：逐帧累加会改模型（create / train_variation_model）
            if (!m_bTraining) {     // 20261031 ZJH 还没开始累加：先建模型
                // 20260913 ZJH 模型与图幅**死绑**：用第一帧的尺寸 create。
                // create_variation_model(Width, Height, Type, Mode) —— 宽在前
                m_model.CreateVariationModel(nImgW, nImgH, "byte", "standard");
                m_nModelW = nImgW; m_nModelH = nImgH;  // 20261031 ZJH 记下模型图幅
                m_bTraining = true; m_bReady = false; m_nTrainCount = 0;  // 20261031 ZJH 进入累加态，清掉旧的完成态与张数
            }
            if (nImgW != m_nModelW || nImgH != m_nModelH) {               // 20261031 ZJH 本帧图幅与模型不一致
                // 20261031 ZJH 报出模型与本帧的图幅
                ctx.strError = QCoreApplication::translate("VariationCompareTool", "训练中途图幅变了（模型 %1×%2，本帧 %3×%4）：请先清空再重训")
                                   .arg(m_nModelW).arg(m_nModelH).arg(nImgW).arg(nImgH);
                return abi::ToolStatus::ConfigError;                      // 20261031 ZJH 配置错误
            }
            m_model.TrainVariationModel(img);  // 20261031 ZJH 把本帧并进模型（开着摆正时用的是摆正后的图）
            ++m_nTrainCount;                   // 20261031 ZJH 训练张数加一
            table.setScalar(ctx.strNode, QStringLiteral("trainCount"), {m_nTrainCount});  // 20261031 ZJH 报出已训张数
        }
        if (m_bPendingFinish) {     // 20261031 ZJH 有完成训练请求
            m_bPendingFinish = false;  // 20261031 ZJH 消费掉这个请求
            bModelTouched = true;   // 20260928 ZJH 段 7：完成训练会改模型（prepare_variation_model）
            if (m_nTrainCount == 0) {  // 20261031 ZJH 一帧都没训过
                // 20261031 ZJH 提示先送 OK 件训练
                ctx.strError = QCoreApplication::translate("VariationCompareTool", "还没有训练过任何一帧，无法完成训练：请先送 OK 件点「训练」");
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
            }
            prepareThresholds();   // 20260928 ZJH 段 8：统一出口（含亮暗分开），并记下这套阈值
            m_bModelAlignByBase = m_params.alignByBase();  // 20261031 ZJH 记下训练时的摆正开关
            m_bReady = true;       // 20261031 ZJH 可以比对
            if (!saveAssets(&ctx.strError)) {              // 20261031 ZJH 落盘失败：配置错误
                table.setScalar(ctx.strNode, QStringLiteral("trainCount"), {m_nTrainCount});  // 20261031 ZJH 报出已训张数
                return abi::ToolStatus::ConfigError;       // 20261031 ZJH 配置错误
            }
        }
        // 20260913 ZJH 没有内存里的模型、又给了模型文件 ⇒ 试着装载。**只试一次**：
        // 失败了每帧重试既慢又刷屏，基名变了才重试（配方换型时正好会变）
        // 20261029 ZJH 全仓审核 A5 第 4 条：内存里已有模型时基名变了，由 applyParams 先作废模型、清掉 m_strLoadedFrom，这里才走得到
        if (!m_bReady && !m_bTraining && !m_params.modelFile().isEmpty() && m_strLoadedFrom != assetStem()) {
            m_strLoadedFrom = assetStem();  // 20261031 ZJH 记下试过的基名，同一基名不再重试
            m_strLoadError.clear();         // 20261031 ZJH 清掉上次的失败原因
            if (!loadAssets(&m_strLoadError)) m_bReady = false;  // 20261031 ZJH 装载失败的原因留在「m_strLoadError」
        }
        table.setScalar(ctx.strNode, QStringLiteral("trainCount"), {m_nTrainCount});  // 20261031 ZJH 报出训练张数（装载后可能变了）

        // ---- 两条「宁可报错不要装作能算」（口径沿用像素转物理：没有标定就报错，绝不退化）----
        if (!m_bReady) {
            // 20261031 ZJH 三种情形分别提示：正在示教、装载失败、尚未示教
            ctx.strError = m_bTraining
                               ? QCoreApplication::translate("VariationCompareTool", "正在示教（已训 %1 帧）：请点「完成训练」").arg(m_nTrainCount)
                           : !m_strLoadError.isEmpty()
                               ? m_strLoadError
                               : QCoreApplication::translate("VariationCompareTool", "尚未示教：请先送 OK 件点「训练」，或填训练文件夹");
            return abi::ToolStatus::ConfigError;  // 20261031 ZJH 不可比对：配置错误
        }
        // 20261029 ZJH 全仓审核 A5 第 5 条：训练与比对必须在同一个坐标系里。loadAssets 只在首装时核这一条，模型就绪之后再切
        // 「按基准摆正」，上面已按新开关处理了输入图、而模型还是旧坐标系里的——满屏假差异或校正两次，表现像「零件真的不一样」。
        // 这里每帧比对前与模型训练 / 落盘时的开关核一次（m_bModelAlignByBase 在完成训练、文件夹训练、装载三处记下），不一致就拒绝；
        // 不作废模型：切回来即可照常比对。文案与 loadAssets 那句逐字相同（同一条译文）
        if (m_bModelAlignByBase != m_params.alignByBase()) {
            // 20261031 ZJH 报出训练时与当前的开关
            ctx.strError = QCoreApplication::translate("VariationCompareTool", "模型是在「按基准摆正 = %1」下训练的，当前设置是 %2："
                                             "训练与比对必须在同一个坐标系里，请改回来或重新示教")
                                   .arg(m_bModelAlignByBase ? QCoreApplication::translate("VariationCompareTool", "开") : QCoreApplication::translate("VariationCompareTool", "关"),
                                        m_params.alignByBase() ? QCoreApplication::translate("VariationCompareTool", "开") : QCoreApplication::translate("VariationCompareTool", "关"));   // 20261029 ZJH 训练时 / 当前的开关
            return abi::ToolStatus::ConfigError;   // 20261029 ZJH 配置问题：不出读数（开头已写好「没量到」与不通过）
        }
        if (nImgW != m_nModelW || nImgH != m_nModelH) {  // 20261031 ZJH 图幅与模型不符
            // 20261031 ZJH 说明为什么不自动缩放
            ctx.strError = QCoreApplication::translate("VariationCompareTool", "图幅与模型不符（模型 %1×%2，本帧 %3×%4）：差分模型与图幅死绑，"
                                          "换相机或加裁剪后必须重训——**不做自动缩放**，"
                                          "缩放后的比对结果量纲对、数值全错，比直接报错危险得多")
                               .arg(m_nModelW).arg(m_nModelH).arg(nImgW).arg(nImgH);
            return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
        }
        // 20260928 ZJH HALCON 优化段 8：阈值与上次 prepare 的不一致（属性表刚调过，或模型刚从文件装载）就重新 prepare——
        // 调阈值即时生效，不必重训。prepare 会改模型：**prepare 途中**抛异常才算模型状态不明（按段 7 作废）；
        // prepare 成功后把标记恢复原值——否则「刚装载、第一帧就是坏帧」会在比对阶段又把完好的模型作废，段 7 的问题换个入口回来
        if (!m_bPreparedKeyValid || !(currentThresholdKey() == m_preparedKey)) {
            const bool bTouchedBefore = bModelTouched;   // 本帧此前是否已动过模型（训练态迁移）
            bModelTouched = true;                        // 20261031 ZJH prepare 途中出异常要作废模型
            prepareThresholds();  // 20261031 ZJH 按当前阈值重新 prepare
            bModelTouched = bTouchedBefore;              // 20261031 ZJH prepare 成功，标记恢复原值
        }
        // 20260928 ZJH HALCON 优化段 9：可选检测区——**只限比对、不限训练**（训练用的是上面的 img，模型照样学整幅）。
        // 框在标准件坐标里：img 已按基准摆正（或上游已校正），框不再过基准系；reduce_domain 的新 domain = 原 domain（摆正后的有效区）∩ 框
        HalconCpp::HImage imgCmp = img;                 // 真正拿去比对的图（限域时 domain 缩到框内）
        const bool bInspectRoi = m_params.inspectMode() == QStringLiteral("roi");  // 20261031 ZJH 是否只比检测区域
        double dInspectArea = 0.0;                      // 限域时实际比对的面积：「面积占比」的分母
        QVector<abi::OverlayItem> ovInspect;            // 检测框叠加（Info 色），追加在缺陷轮廓之后
        if (bInspectRoi) {  // 20261031 ZJH 只比框内
            const VcRect1 r = m_params.inspectRoi();    // 20261031 ZJH 标准件坐标的检测框
            HalconCpp::HRegion regInspect;              // 20261031 ZJH 检测框区域
            regInspect.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);  // 20261031 ZJH 按左上、右下生成
            imgCmp = img.ReduceDomain(regInspect);                 // 20261031 ZJH 比对域 = 原域与框的交集
            double dDomRow = 0.0, dDomCol = 0.0;                   // 20261031 ZJH 重心出参，用不上
            dInspectArea = static_cast<double>(imgCmp.GetDomain().AreaCenter(&dDomRow, &dDomCol));  // 20261031 ZJH 实际比对的面积
            // 20261031 ZJH 画出检测框
            ovInspect.push_back(rectOverlay((r.dR1 + r.dR2) * 0.5, (r.dC1 + r.dC2) * 0.5, 0.0,
                                            std::abs(r.dC2 - r.dC1) * 0.5, std::abs(r.dR2 - r.dR1) * 0.5));
            // 框整个在图外（或只落在摆正后空出的那条带里）：比对域为空，**绝不能悄悄出「0 个缺陷、合格」**——报配置错误并画出框
            if (dInspectArea <= 0.0) {
                // 20261031 ZJH 提示检查检测区域画在哪
                ctx.strError = QCoreApplication::translate("VariationCompareTool", "检测区域在图外或为空：请检查「检测区域」是否画在图上（按标准件坐标画）");
                // 20261031 ZJH 叠加只画检测框
                table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ovInspect));
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
            }
        }

        const HalconCpp::HRegion hoRaw = m_model.CompareVariationModel(imgCmp);  // 20261031 ZJH 逐像素比对，超出阈值的像素合成一个区域
        // ---- 收口：清噪 → 连通域 → 面积筛 → 统计。顺序有意义——开运算必须在 connection 之前，
        // 先删碎点再数个数，才不会把噪点数进来（与斑点同一条约定）。
        // **不与斑点共用一份收口代码**：斑点的检查项名与顺序和这里不同，共用会互相拖累 ----
        HalconCpp::HRegion hoDefects = hoRaw;
        // 20261031 ZJH 先开运算清掉碎点，半径 0 就不做
        if (m_params.openRadius() > 0.0) hoDefects = hoDefects.OpeningCircle(m_params.openRadius());
        // 20261031 ZJH 拆成连通域并按面积筛
        hoDefects = hoDefects.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax());
        HalconCpp::HTuple htRow, htCol;  // 20261031 ZJH 各差异的重心
        const HalconCpp::HTuple htArea = hoDefects.AreaCenter(&htRow, &htCol);  // 20261031 ZJH 各差异的面积
        const Hlong nN = htArea.Length();  // 20261031 ZJH 差异个数
        const int nCount = static_cast<int>(nN);  // 20261031 ZJH 转成整数输出
        double dAreaSum = 0.0, dAreaMax = dNaN, dRowMax = dNaN, dColMax = dNaN;  // 20261031 ZJH 没有差异时最大面积与位置留 NaN
        if (nN > 0) {                      // 20261031 ZJH 有差异才找最大的
            Hlong nMax = 0;                // 20261031 ZJH 最大差异的下标
            for (Hlong i = 0; i < nN; ++i) {  // 20261031 ZJH 累加总面积并找最大
                dAreaSum += htArea[i].D();    // 20261031 ZJH 累加总面积
                if (htArea[i].D() > htArea[nMax].D()) nMax = i;  // 20261031 ZJH 更大就换下标
            }
            dAreaMax = htArea[nMax].D();      // 20261031 ZJH 最大差异面积
            dRowMax = htRow[nMax].D();        // 20261031 ZJH 最大差异的行
            dColMax = htCol[nMax].D();        // 20261031 ZJH 最大差异的列
        }
        // 整幅比时占比的分母就是图幅面积（老口径逐位不变）；
        // 20260928 ZJH 段 9：限域时分母是实际比对的面积——「框内有多大比例不一样」才是用户问的那个数
        const double dAreaRatio = dAreaSum / (bInspectRoi ? dInspectArea
                                                          : static_cast<double>(nImgW) * static_cast<double>(nImgH));

        // 20260913 ZJH **NaN 语义与量测类算子相反**：dAreaMax 是 NaN 表示「一个差异都没有」
        //（最好的结果），不是「量不出来」——挂了上限也判**合格**。别顺手统一成「NaN 判 NG」
        auto le = [](double dValue, double dLimit) {
            return std::isnan(dValue) || dLimit >= 1e9 || dValue <= dLimit;  // 20261031 ZJH NaN（没有差异）或没设上限都判合格
        };
        const bool bCountOk = le(static_cast<double>(nCount), m_params.countMax());  // 20261031 ZJH 差异个数判定
        const bool bAreaMaxOk = le(dAreaMax, m_params.areaMaxLimit());               // 20261031 ZJH 最大差异面积判定
        const bool bAreaSumOk = le(dAreaSum, m_params.areaSumMax());                 // 20261031 ZJH 总面积判定
        const bool bRatioOk = le(dAreaRatio, m_params.areaRatioMax());               // 20261031 ZJH 占比判定
        const bool bOk = bCountOk && bAreaMaxOk && bAreaSumOk && bRatioOk;           // 20261031 ZJH 四项都过才算通过

        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加列表
        {
            const HalconCpp::HRegion hoEach = hoDefects.Connection();  // 20261031 ZJH 拆成逐个差异
            const Hlong nAll = hoEach.CountObj();                      // 20261031 ZJH 差异总数
            // 20261031 ZJH 画几个 = 总数与叠加上限取小，上限为 0 时全画
            const Hlong nDraw = (m_params.maxOverlay() > 0 && nAll > m_params.maxOverlay())
                                    ? m_params.maxOverlay() : nAll;
            for (Hlong i = 1; i <= nDraw; ++i) {                       // 20261031 ZJH HALCON 对象下标从 1 起
                HalconCpp::HTuple htCRow, htCCol;                      // 20261031 ZJH 轮廓点的行列
                // 20260913 ZJH get_region_contour 返回的是**整数**元组（与 get_contour_xld 的 real 不同，
                // A3-T3 踩过一次）。逐元素 .D() 对整数元素同样安全，不要图快改用 DArr()
                hoEach.SelectObj(i).GetRegionContour(&htCRow, &htCCol);
                if (htCRow.Length() < 2) continue;  // 20261031 ZJH 点太少画不成线
                abi::OverlayItem it;                // 20261031 ZJH 一个差异的轮廓
                it.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 折线
                it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 按整体判定着色
                it.pts.reserve(static_cast<int>(htCRow.Length()));               // 20261031 ZJH 预留点数
                for (Hlong k = 0; k < htCRow.Length(); ++k)                      // 20261031 ZJH 逐点搬进叠加（列在前）
                    it.pts.push_back(QPointF(htCCol[k].D(), htCRow[k].D()));
                ov.push_back(it);  // 20261031 ZJH 加进叠加
            }
        }
        ov += ovInspect;   // 20260928 ZJH 段 9：检测框画在缺陷轮廓之后（整幅时为空，叠加层与老版本逐项相同）

        table.setScalar(ctx.strNode, QStringLiteral("count"), {nCount});  // 20261031 ZJH 差异个数
        table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dAreaSum});  // 20261031 ZJH 差异总面积
        table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dAreaMax});  // 20261031 ZJH 最大差异面积
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dRowMax});       // 20261031 ZJH 最大差异的行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dColMax});       // 20261031 ZJH 最大差异的列
        table.setScalar(ctx.strNode, QStringLiteral("areaRatio"), {dAreaRatio});  // 20261031 ZJH 差异占比

        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项列表
        // 20261031 ZJH 追加一条只判上限的检查项，来源指向本节点的字段
        auto addItem = [&](const QString& strName, const char* szField, double dValue,
                           double dMax, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;          // 20261031 ZJH 一条检查项
            it.strName = strName;       // 20261031 ZJH 显示名
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));  // 20261031 ZJH 来源字段键（本节点.字段）
            it.dValue = dValue; it.dMin = -1e9; it.dMax = dMax;  // 20261031 ZJH 读数与上下限，下限给哨兵即只判上限
            it.strUnit = QString::fromUtf8(szUnit);   /* 20260930 ZJH P6g 前置修复：按 UTF-8 转 */ it.bOk = bItemOk;
            items.push_back(it);                      // 20261031 ZJH 追加进列表
        };
        // 20261031 ZJH 依次追加四条检查项：个数、最大面积、总面积、占比
        addItem(QStringLiteral("缺陷个数"), "count", static_cast<double>(nCount), m_params.countMax(), "个", bCountOk);
        // 20261031 ZJH 最大面积
        addItem(QStringLiteral("最大面积"), "areaMax", dAreaMax, m_params.areaMaxLimit(), "px2", bAreaMaxOk);
        // 20261031 ZJH 总面积
        addItem(QStringLiteral("总面积"), "areaSum", dAreaSum, m_params.areaSumMax(), "px2", bAreaSumOk);
        // 20261031 ZJH 面积占比
        addItem(QStringLiteral("面积占比"), "areaRatio", dAreaRatio, m_params.areaRatioMax(), "", bRatioOk);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 最终判定
        if (!bOk) {  // 20261031 ZJH 不通过时给一句汇总
            // 20261031 ZJH 报出个数、总面积与最大面积
            ctx.strError = QCoreApplication::translate("VariationCompareTool", "与标准件有差异：%1 处，总面积 %2、最大 %3")
                               .arg(nCount).arg(dAreaSum, 0, 'f', 0).arg(dAreaMax, 0, 'f', 0);
        }
        return abi::ToolStatus::Ok;  // 20261031 ZJH 判完了（含 NG）都算正常运行
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 异常
        // 模型状态不明就作废，下一轮从头示教——半个模型比没有模型危险。
        // 20260928 ZJH HALCON 优化段 7：只有本帧**改动过模型**才算「状态不明」；比对阶段的异常（坏帧）模型完好，
        // 本帧判 Failed、下一帧照常比对——此前一律作废，文件装载的模型从此永久「尚未示教」
        if (bModelTouched) resetModel();
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 故障按 Failed 报
    }
}

}   // namespace quartz::tools
