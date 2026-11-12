#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T5：模板候选（设计 §6.1）。把「草稿（模型框 / 掩模 / 原点 / 草稿里的建模键）+ 训练图」变成一套候选建模键，
// 并写出候选用到的新文件。**从不覆盖已有文件**：
//   · 模板类：参考图 / 掩模用带标签的新名 <节点>[.<模板>].v<N>-<yyyyMMddThhmmss>.ref.png / .mask.hobj；同名已在就报错。
//     形状匹配的模型文件随参考图主干名（modelFile 置空）；灰度 / 形变匹配 modelFile 给带标签的新名（.ncm / .dfm），
//     离线实例训出的模型就落在候选自己的主干下，产线那份一个字节都不碰。
// 候选没通过 / 被停止：discardCandidate 删掉这次新写的文件，连同离线训练在候选主干下派生的模型文件；别的一个不碰。
// 原点：单模板形状匹配是相对训练域重心的偏移（originRow / originCol，进建模）；多模板写那一份的 origin {row, col}。
// 20261102 ZJH U2 删 BV：BV 按内容命名的那一路（同一内容同一个文件、已在沿用）随 BV 一起删了。
// ============================================================================
#include "TemplateEntries.h"   // TemplateEntry
#include "TrainKinds.h"        // TrainKeys

#include <HalconCpp.h>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace quartz::ui {

// 20261011 ZJH 模板制作页的草稿：改了、还没训练的东西
struct TemplateDraft {
    bool               bRoi = false;          // 改了模型框
    QVariantMap        roi;                   // 新模型框（与节点 ROI 参数同构）
    bool               bMask = false;         // 画了新掩模
    bool               bMaskCleared = false;  // 清空了掩模
    HalconCpp::HRegion hoMask;                // 新掩模区域（bMask 时有效）
    bool               bClutter = false;         // 20261011 ZJH Q2c-T10 画了新负区域
    bool               bClutterCleared = false;  // 20261011 ZJH Q2c-T10 清空了负区域
    HalconCpp::HRegion hoClutter;                // 20261011 ZJH Q2c-T10 新负区域（bClutter 时有效）
    bool               bOrigin = false;       // 设了新原点
    double             dOriginRow = 0.0;      // 新原点行（参考图坐标）
    double             dOriginCol = 0.0;      // 新原点列
    QVariantMap        modelParams;           // 草稿里改了的其它建模键（灰度匹配的角度窗等）
    bool               bOriginCleared = false;   // 20261111 ZJH S3c（评审 N3）：撤掉原点（多模板那一份装了没设原点的包：训练时写空原点，不沿用旧参考图坐标上的旧原点）
    // 20261111 ZJH S3c（评审 N6）：这份草稿是按「合成 / 装入的图」（模板包参考图、标准形状图）做的——框 / 掩模 / 原点都在那张图的坐标系里，
    // 眼前的图不是它时拒绝训练（原来换条目再回来图已退回训练图 / 调机图，草稿还在，点训练就把包图坐标系的框训在别的图上）。不算「没训练的改动」
    bool               bFromGenerated = false;
    // 20261112 ZJH 带 bFromGenerated 的草稿是按第几张合成 / 装入图做的（控制器每放一张新的就加一）：撤销 / 重做放回这种草稿时，眼前不是那一张图就不放（坐标系对不上）
    int                nGenSerial = 0;
    // 20261011 ZJH 有没有没训练的改动（Q2c-T10 加负区域）
    bool dirty() const { return bRoi || bMask || bMaskCleared || bClutter || bClutterCleared || bOrigin || bOriginCleared || !modelParams.isEmpty(); }
};

// 20261011 ZJH 训练图：当前显示的那张（训练图 / 当前帧 / 最近一张 NG 图）
struct CandidateImage {
    HalconCpp::HImage hoImage;        // 图本身
    QString           strSourceFile;  // 来自盘上哪个文件（空 = 内存里的帧）；是 png 时直接拷文件
    QString           strLabel;       // 给人看的来源（「当前帧」「最近一张 NG 图 #1271」……）
};

// 20261011 ZJH 一次候选的产物
struct CandidateBuild {
    QVariantMap model;        // 候选建模键（交给 writeEntryModel 的那一套；多模板 = 那一份的键）
    QStringList lstWritten;   // 这次新写的文件（相对 recipes 的路径；丢弃时删它们）
    QString     strTag;       // 这次的标签（v<N>-<时间>；空 = 没造过候选）
    QString     strRefRel;    // 候选参考图（相对 recipes）
};

// 20261011 ZJH 标签：v<N>-<yyyyMMddThhmmss>
QString candidateTag(int nVersion, const QDateTime& now);
// 20261011 ZJH 造候选：写新文件、给出候选建模键。nVersion = 生效后会是第几版（用在标签里）。失败时已写的文件删掉、*pErr 说原因
// 20261104 ZJH P5-6b：strTag 非空 = 用它当文件标签（涂抹预览按序号起名「p3-…」——秒级的版本标签一秒里预览两次会撞名）；空 = candidateTag(nVersion, now)
bool buildCandidate(const TemplateEntry& e, const TrainKeys& keys, const QVariantMap& onlineModel, const TemplateDraft& draft, const CandidateImage& img,
                    const QString& strRecipesDir, const QString& strAssetPrefix, int nVersion, const QDateTime& now, CandidateBuild* pOut,
                    QString* pErr, const QString& strTag = QString());
// 20261011 ZJH 丢弃候选：删这次新写的文件与候选主干下派生的模型文件
void discardCandidate(const CandidateBuild& build, const QString& strRecipesDir);
// 20261104 ZJH P5-6b：删 recipes 下涂抹预览的临时文件（文件名带「.p<序号>-<yyyyMMddTHHmmsszzz>.」）里最后修改早于 nOlderThanMs 的；交回删了几个。任意线程可调
int sweepStalePreviewFiles(const QString& strRecipesDir, qint64 nOlderThanMs);
// 20261011 ZJH 单模板形状匹配的原点：点 (dRow, dCol) 相对训练域（模型框减掩模）重心的偏移。训练域为空返回假
// 20261109 ZJH R1：转了的模型框（rect2 五键、转角不为 0）相对**框中心**——同算子 ShapeMatchTool::train 钉在框中心的原点基准
bool originOffset(const QVariantMap& roi, const HalconCpp::HRegion* pMask, double dRow, double dCol, double* pRowOff, double* pColOff);

}   // namespace quartz::ui
