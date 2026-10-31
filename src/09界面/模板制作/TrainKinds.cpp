// 20261011 ZJH Q2c-T2：训练能力表。规则的出处见 TrainKinds.h；每一组键都抄自插件里「建模输入」与「查找期」的判据
// （ShapeMatchParams::modelBuildInputsDiffer / NccMatchParams.h / DeformableMatchParams.h / BvRoughLocateTool::digestOf），
// TestTrainKinds 逐键对着真实规格核。
#include "TrainKinds.h"

#include <QCoreApplication>   // 显示名翻译
#include <QSet>

namespace quartz::ui {

namespace {

// 20261011 ZJH 规格里有没有某个键
bool hasKey(const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    for (const abi::ParamSpec& s : specs) {    // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return true;   // 20261011 ZJH 找到
    }
    return false;   // 20261011 ZJH 没有
}
// 20261011 ZJH 规格里有没有某个键、而且是这个类型
bool hasKeyOfType(const QVector<abi::ParamSpec>& specs, const QString& strKey, abi::ParamType eType) {
    for (const abi::ParamSpec& s : specs) {               // 20261031 ZJH 逐条看规格
        if (s.strKey == strKey) return s.type == eType;   // 20261011 ZJH 找到：类型对才算
    }
    return false;   // 20261011 ZJH 没有
}
// 20261011 ZJH 只留规格里真有的键（表是按插件写的，插件少了某个键时不让界面去写一个不存在的参数）
QStringList keep(const QVector<abi::ParamSpec>& specs, const QStringList& lst) {
    QStringList out;                      // 20261031 ZJH 交回的键表
    for (const QString& s : lst) {        // 20261031 ZJH 按给定顺序逐个核
        if (hasKey(specs, s)) out << s;   // 20261011 ZJH 在就留
    }
    return out;   // 20261011 ZJH 交回交集
}
// 20261011 ZJH 单个键：规格里有才给，没有给空串
QString keepOne(const QVector<abi::ParamSpec>& specs, const QString& strKey) { return hasKey(specs, strKey) ? strKey : QString(); }

// 20261011 ZJH 形状匹配的建模键 = 模型来源（refImage / modelFile）+ modelBuildInputsDiffer 比的全部键（templates 另由多模板逻辑管，不进单份快照）。
// trainRequest 是计数器：不进快照（撤回只能把它往上加，写回旧值会被当成又点了一次训练）
const QStringList& shapeModelKeys() {
    // 20261031 ZJH 形状匹配建模键全表，函数内静态只建一次
    static const QStringList s_lst{
        // 20261031 ZJH 依次是模型来源与框、掩模负区域、缩放、金字塔与对比度、极性形变原点、负区域参数、纹理与平滑、从轮廓建模的筛边参数
        QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("maskFile"), QStringLiteral("clutterFile"),
        QStringLiteral("scaleMode"), QStringLiteral("isoScaleMin"), QStringLiteral("isoScaleMax"), QStringLiteral("scaleRowMin"), QStringLiteral("scaleRowMax"),
        QStringLiteral("scaleColMin"), QStringLiteral("scaleColMax"), QStringLiteral("numLevels"), QStringLiteral("contrast"), QStringLiteral("contrastLow"),
        QStringLiteral("minContrast"), QStringLiteral("polarity"), QStringLiteral("maxDeformation"), QStringLiteral("originRow"), QStringLiteral("originCol"),
        QStringLiteral("clutterContrast"), QStringLiteral("maxClutter"), QStringLiteral("textureMode"), QStringLiteral("templateSmooth"), QStringLiteral("minSize"),
        QStringLiteral("modelSource"), QStringLiteral("edgeAlpha"), QStringLiteral("edgeLow"), QStringLiteral("edgeHigh"), QStringLiteral("minContourLen"),
        QStringLiteral("keepLongest"), QStringLiteral("minContourMag")};
    return s_lst;   // 20261011 ZJH 交回静态表
}
// 20261011 ZJH 灰度匹配：NccMatchParams::modelBuildInputsDiffer（ROI + 层数 + 角度起止与步长 + 极性）加模型来源——**角度窗是建模输入**
const QStringList& nccModelKeys() {
    // 20261031 ZJH 灰度匹配建模键表：模型来源、模型框、层数、角度起止与步长、度量方式
    static const QStringList s_lst{QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("numLevels"),
                                   QStringLiteral("angleStart"), QStringLiteral("angleExtent"), QStringLiteral("angleStep"), QStringLiteral("metric")};
    return s_lst;  // 20261031 ZJH 交回静态表
}
// 20261011 ZJH 形变匹配：DeformableMatchParams::modelBuildInputsDiffer（方式、ROI、层数、角度步长、两个缩放下限、对比度、检测器）加模型来源——角度窗是查找期
const QStringList& deformModelKeys() {
    // 20261031 ZJH 形变匹配建模键表：模型来源、方式、模型框、层数、角度步长、缩放下限、对比度、检测器
    static const QStringList s_lst{QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("mode"), QStringLiteral("modelRoi"),
                                   QStringLiteral("numLevels"), QStringLiteral("angleStep"), QStringLiteral("scaleMin"), QStringLiteral("scaleColMin"),
                                   QStringLiteral("contrast"), QStringLiteral("minContrast"), QStringLiteral("detector")};
    return s_lst;  // 20261031 ZJH 交回静态表
}
// 20261011 ZJH BV 粗定位：BvRoughLocateTool::digestOf 的输入（方式、训练图、转灰通道、区域框 / 掩模 / 层数 / 训练角，几何框 / 灰度 / 噪声 / 长度）。
// 模型点不在摘要里（查找后才用）——是查找期键，原点改了就生效
const QStringList& bvModelKeys() {
    // 20261031 ZJH BV 粗定位建模键表：方式、训练图、通道、区域框与掩模、粗缩放、训练角、几何框与灰度噪声长度阈
    static const QStringList s_lst{QStringLiteral("mode"), QStringLiteral("refImage"), QStringLiteral("imageChannel"), QStringLiteral("modelRoi"),
                                   QStringLiteral("maskFile"), QStringLiteral("coarseScale"), QStringLiteral("trainAngleLow"), QStringLiteral("trainAngleHigh"),
                                   QStringLiteral("geoRoi"), QStringLiteral("geoSkew"), QStringLiteral("grau"), QStringLiteral("noiseThre"),
                                   QStringLiteral("lengthThre")};
    return s_lst;  // 20261031 ZJH 交回静态表
}

}   // namespace

// 20261031 ZJH 按工具类型与参数规格判这个节点属于哪一类训练
TrainKind trainKindOf(const QString& strType, const QVector<abi::ParamSpec>& specs) {
    // 20261011 ZJH 已知类型查表（与插件 staticTypeName 逐字相同）
    if (strType == QLatin1String("BvRoughLocate")) return TrainKind::BvSlot;
    // 20261031 ZJH 形状、灰度、形变三种匹配都是模板类
    if (strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch")) return TrainKind::Template;
    if (strType == QLatin1String("VariationCompare")) return TrainKind::Counter;  // 20261031 ZJH 差分比对是训练集类
    // 20261031 ZJH 三种深度学习工具是交付包类
    if (strType == QLatin1String("DlClassify") || strType == QLatin1String("DlAnomaly") || strType == QLatin1String("DlSegment")) return TrainKind::Package;
    // 20261011 ZJH 没登记的类型按规格推：有参考图（文件）的是模板类
    if (hasKeyOfType(specs, QStringLiteral("refImage"), abi::ParamType::File)) return TrainKind::Template;
    // 20261011 ZJH 有训练文件夹 + 完成计数的是训练集类
    if (hasKeyOfType(specs, QStringLiteral("trainFolder"), abi::ParamType::Folder) && hasKey(specs, QStringLiteral("finishRequest"))) return TrainKind::Counter;
    // 20261011 ZJH 有交付包目录的是交付包类
    if (hasKeyOfType(specs, QStringLiteral("modelDir"), abi::ParamType::Folder)) return TrainKind::Package;
    return TrainKind::None;   // 20261011 ZJH 其余：不进模板清单
}

// 20261031 ZJH 按工具类型给出模板页要用的键集：建模键、查找期键、门限、框与掩模等
TrainKeys trainKeysOf(const QString& strType, const QVector<abi::ParamSpec>& specs) {
    TrainKeys k;   // 20261011 ZJH 交回的键集
    const TrainKind eKind = trainKindOf(strType, specs);  // 20261031 ZJH 先判训练类别
    switch (eKind) {  // 20261031 ZJH 按类别分别取键
    case TrainKind::None:  // 20261031 ZJH 不需要训练的节点
        return k;   // 20261011 ZJH 不需要训练：空表
    case TrainKind::Counter:  // 20261031 ZJH 训练集类
        // 20261011 ZJH 差分比对：加一帧、文件夹训练、完成、清空四个计数器 + 训练文件夹
        k.lstCounters = keep(specs, {QStringLiteral("trainRequest"), QStringLiteral("folderTrainRequest"), QStringLiteral("finishRequest"),
                                     QStringLiteral("clearRequest")});
        k.strFolderKey = keepOne(specs, QStringLiteral("trainFolder"));  // 20261031 ZJH 训练文件夹
        k.strModelFileKey = keepOne(specs, QStringLiteral("modelFile"));  // 20261031 ZJH 模型文件
        return k;  // 20261031 ZJH 训练集类到此为止
    case TrainKind::Package:  // 20261031 ZJH 交付包类
        k.strFolderKey = keepOne(specs, QStringLiteral("modelDir"));   // 20261011 ZJH 交付包目录
        return k;             // 20261031 ZJH 交付包只认目录
    case TrainKind::BvSlot:   // 20261031 ZJH BV 粗定位槽
        // 20261011 ZJH BV：门限 acceptScore；查找期 = 门限 + 搜索角；模型点（原点）查找期；区域 / 几何两种训练框
        // 20261011 ZJH Q2c-T8：参考点（模型点 modelPointMode / X 列 / Y 行）也是查找期——模板页「原点」单击直接改它
        k.lstLive = keep(specs, {QStringLiteral("acceptScore"), QStringLiteral("searchAngleLow"), QStringLiteral("searchAngleHigh"),
                                 QStringLiteral("modelPointMode"), QStringLiteral("modelPointX"), QStringLiteral("modelPointY")});
        k.lstModel = keep(specs, bvModelKeys());  // 20261031 ZJH 建模键：只留规格里真有的
        k.lstThreshold = keep(specs, {QStringLiteral("acceptScore")});  // 20261031 ZJH 门限只有接受分数
        k.strScore = QStringLiteral("score");     // 20261031 ZJH 结果表里单实例时的分数字段
        k.strScores = QStringLiteral("scores");   // 20261031 ZJH 结果表里多实例时的分数字段
        k.strRoiKey = keepOne(specs, QStringLiteral("modelRoi"));       // 20261031 ZJH 区域方式的训练框
        k.strRoiKeyAlt = keepOne(specs, QStringLiteral("geoRoi"));      // 20261031 ZJH 几何方式的训练框
        k.strMaskKey = keepOne(specs, QStringLiteral("maskFile"));      // 20261031 ZJH 掩模文件
        k.strRefKey = keepOne(specs, QStringLiteral("refImage"));       // 20261031 ZJH 训练图
        k.bOrigin = hasKey(specs, QStringLiteral("modelPointX")) && hasKey(specs, QStringLiteral("modelPointY"));  // 20261031 ZJH 规格里有模型点 X 和 Y 才支持原点
        k.bOriginLive = k.bOrigin;   // 20261011 ZJH 模型点不进 digestOf：改了就生效
        return k;                    // 20261031 ZJH BV 到此为止
    case TrainKind::Template:        // 20261031 ZJH 模板类：走下面的公共部分
        break;   // 20261011 ZJH 下面按类型细分
    }
    // 20261011 ZJH 模板类公共部分：参考图、模型框、模型文件、门限（查找阈值与判定下限取大者）、分数字段
    k.strRefKey = keepOne(specs, QStringLiteral("refImage"));
    k.strRoiKey = keepOne(specs, QStringLiteral("modelRoi"));  // 20261031 ZJH 模型框
    k.strModelFileKey = keepOne(specs, QStringLiteral("modelFile"));  // 20261031 ZJH 模型文件
    k.lstThreshold = keep(specs, {QStringLiteral("minScore"), QStringLiteral("scoreMin")});  // 20261031 ZJH 门限：查找阈值与判定下限
    k.strScore = QStringLiteral("score");                      // 20261031 ZJH 结果里的分数字段
    if (strType == QLatin1String("ShapeMatch")) {              // 20261031 ZJH 形状匹配
        // 20261011 ZJH 形状匹配：角度窗是查找期（ShapeMatchTool 摘要注释：minScore / angleStart / greediness 改了不需要重训）
        k.lstLive = keep(specs, {QStringLiteral("minScore"), QStringLiteral("scoreMin"), QStringLiteral("angleStart"), QStringLiteral("angleExtent")});
        k.lstModel = keep(specs, shapeModelKeys());                        // 20261031 ZJH 建模键：只留规格里真有的
        k.strScores = QStringLiteral("scores");  // 20261031 ZJH 结果表里多实例时的分数字段
        k.strMaskKey = keepOne(specs, QStringLiteral("maskFile"));         // 20261031 ZJH 掩模文件
        k.strClutterKey = keepOne(specs, QStringLiteral("clutterFile"));   // 20261011 ZJH Q2c-T10 负区域（进建模：改了要训练）
        k.bOrigin = true;          // 20261011 ZJH 单模板 = 节点级原点偏移，多模板 = 每份的原点十字
        k.bOriginLive = false;     // 20261011 ZJH 原点进摘要：改了要训练
        return k;                  // 20261031 ZJH 形状匹配到此为止
    }
    if (strType == QLatin1String("NccMatch")) {  // 20261031 ZJH 灰度匹配
        k.lstLive = keep(specs, {QStringLiteral("minScore"), QStringLiteral("scoreMin")});   // 20261011 ZJH 角度窗是建模输入，不在这里
        k.lstModel = keep(specs, nccModelKeys());  // 20261031 ZJH 建模键含角度窗
        return k;  // 20261031 ZJH 灰度匹配到此为止
    }
    if (strType == QLatin1String("DeformableMatch")) {  // 20261031 ZJH 形变匹配：角度窗是查找期
        k.lstLive = keep(specs, {QStringLiteral("minScore"), QStringLiteral("scoreMin"), QStringLiteral("angleStart"), QStringLiteral("angleExtent")});  // 20261031 ZJH 查找期键：门限与角度窗
        k.lstModel = keep(specs, deformModelKeys());    // 20261031 ZJH 建模键
        return k;  // 20261031 ZJH 形变匹配到此为止
    }
    // 20261011 ZJH 没登记的模板类：保守——查找期只认两个门限键，建模键只认通用的五个
    k.lstLive = keep(specs, {QStringLiteral("minScore"), QStringLiteral("scoreMin")});
    // 20261031 ZJH 建模键只认通用的五个：参考图、模型文件、模型框、掩模、负区域
    k.lstModel = keep(specs, {QStringLiteral("refImage"), QStringLiteral("modelFile"), QStringLiteral("modelRoi"), QStringLiteral("maskFile"),
                              QStringLiteral("clutterFile")});
    k.strMaskKey = keepOne(specs, QStringLiteral("maskFile"));         // 20261031 ZJH 掩模文件
    k.strClutterKey = keepOne(specs, QStringLiteral("clutterFile"));   // 20261011 ZJH Q2c-T10 规格里有就认（同在建模键里）
    return k;  // 20261031 ZJH 交回保守的键集
}

// 20261031 ZJH 训练类按钮要不要转到模板页的哪个图上工具，不转返回空
std::optional<TplTool> templateToolForButton(const QString& strKey, TrainKind eKind, bool bTransferLocked) {
    // 20261011 ZJH 只有模板类与 BV 的三颗按钮转；BV 开了取图变换留在工作台（R-119：训练图存变换后的图，那边会）
    if ((eKind != TrainKind::Template && eKind != TrainKind::BvSlot) || bTransferLocked) return std::nullopt;
    if (strKey == QLatin1String("train")) return TplTool::Box;            // 20261011 ZJH 训练 → 模型框（改框、换图、训练都在那页）
    if (strKey == QLatin1String("editMask")) return TplTool::Mask;        // 20261011 ZJH 编辑掩模 → 掩模
    if (strKey == QLatin1String("editClutter")) return TplTool::Clutter;  // 20261011 ZJH 编辑负区域 → 负区域
    return std::nullopt;                                                  // 20261011 ZJH 别的键：不转
}

// 20261031 ZJH 双击卡片时要不要转到模板页，没训练过才转，转就从模型框开始
std::optional<TplTool> templateToolForCard(TrainKind eKind, bool bTrained, bool bTransferLocked) {
    if (bTrained || bTransferLocked) return std::nullopt;   // 20261011 ZJH 训练过 / 开了变换：工作台照旧（说一句去哪改）
    switch (eKind) {            // 20261031 ZJH 按训练类别分
    case TrainKind::Template:   // 20261011 ZJH 没训练的模板：去模板页拖模型框
    case TrainKind::BvSlot:     // 20261031 ZJH 没训练的 BV：同样去模板页拖框
    case TrainKind::Counter:    // 20261011 ZJH 没训练的训练集：去模板页加图 / 训练（工具不论）
        return TplTool::Box;    // 20261031 ZJH 从模型框工具开始
    case TrainKind::None:       // 20261031 ZJH 不需要训练：不转
    case TrainKind::Package:    // 20261011 ZJH 交付包外部训练，模板页也只是看
        return std::nullopt;    // 20261031 ZJH 不转
    }
    return std::nullopt;        // 20261031 ZJH 未列出的类别：不转
}

// 20261031 ZJH 工作台框选条不再列的训练框键，这些框改在模板页画
QStringList templatePageRoiKeys(TrainKind eKind, const TrainKeys& keys, bool bTransferLocked) {
    QStringList lst;   // 20261011 ZJH 不再列的键
    if ((eKind != TrainKind::Template && eKind != TrainKind::BvSlot) || bTransferLocked) return lst;   // 20261011 ZJH 不转的节点：照旧全列
    if (!keys.strRoiKey.isEmpty()) lst << keys.strRoiKey;         // 20261011 ZJH 模型框（区域方式）
    if (!keys.strRoiKeyAlt.isEmpty()) lst << keys.strRoiKeyAlt;   // 20261011 ZJH BV 几何方式的训练框
    return lst;  // 20261031 ZJH 交回这些键
}

// 20261031 ZJH 训练类别的中文显示名
QString trainKindText(TrainKind eKind) {
    switch (eKind) {  // 20261031 ZJH 按类别给名字
    case TrainKind::Template: return QCoreApplication::translate("quartz::ui::TrainKinds", "模板");  // 20261031 ZJH 模板类
    case TrainKind::BvSlot: return QCoreApplication::translate("quartz::ui::TrainKinds", "BV 模板");  // 20261031 ZJH BV 槽
    case TrainKind::Counter: return QCoreApplication::translate("quartz::ui::TrainKinds", "训练集");   // 20261031 ZJH 训练集类
    case TrainKind::Package: return QCoreApplication::translate("quartz::ui::TrainKinds", "交付包");   // 20261031 ZJH 交付包类
    case TrainKind::None: break;  // 20261031 ZJH 不需要训练：落到下面交空串
    }
    return QString();   // 20261011 ZJH 不需要训练：空串
}

}   // namespace quartz::ui
