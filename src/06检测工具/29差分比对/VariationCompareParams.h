#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6c 差分比对（缺口存档 A-22）。多张 OK 图训练出逐像素的均值/方差模型，
// 再拿被检图与它比，差异超出「均值 ± max(绝对阈值, 方差倍数×标准差)」的像素就是缺陷。
//
// 三个检测节点的判据来源由弱到强依赖先验：轮廓缺陷靠几何（什么都不用教）、
// 斑点的局部对比度档靠邻域（调一个尺度）、本节点靠**样本**（要示教）。现场按这个顺序挑。
//
// 与斑点/轮廓缺陷的分工：那两个回答「这一处本身对不对」，本节点回答「与标准件比，哪儿不一样」。
// 印刷、字符、复杂纹理这类"说不出规则、但一眼看得出不对"的场合只有它能干。
class VariationCompareParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString modelFile() const { return m_strModelFile; }
    QString trainFolder() const { return m_strTrainFolder; }
    // 20260913 ZJH 四个**递增计数器**，不是 Button：界面点一次加一，算子靠「与上次不同」检测点击。
    // 与形状匹配的 trainRequest 同一套机制（那里已经验证过它在属性表/本地执行器两条路径下都工作）
    int     trainRequest() const { return m_nTrainRequest; }
    int     finishRequest() const { return m_nFinishRequest; }
    int     clearRequest() const { return m_nClearRequest; }
    int     folderTrainRequest() const { return m_nFolderTrainRequest; }

    double  absThreshold() const { return m_dAbsThreshold; }
    double  varThreshold() const { return m_dVarThreshold; }
    bool    alignByBase() const { return m_bAlignByBase; }
    double  openRadius() const { return m_dOpenRadius; }
    double  areaMin() const { return m_dAreaMin; }
    double  areaMax() const { return m_dAreaMax; }
    int     maxOverlay() const { return m_nMaxOverlay; }

    double  countMax() const { return m_dCountMax; }
    double  areaMaxLimit() const { return m_dAreaMaxLimit; }
    double  areaSumMax() const { return m_dAreaSumMax; }
    double  areaRatioMax() const { return m_dAreaRatioMax; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strModelFile;
    QString m_strTrainFolder;
    int     m_nTrainRequest = 0, m_nFinishRequest = 0, m_nClearRequest = 0, m_nFolderTrainRequest = 0;
    double  m_dAbsThreshold = 20.0, m_dVarThreshold = 2.0;
    bool    m_bAlignByBase = true;
    double  m_dOpenRadius = 1.0, m_dAreaMin = 20.0, m_dAreaMax = 1e9;
    int     m_nMaxOverlay = 100;
    // 20260913 ZJH 哨兵纪律：varDefault 是 1e9 时 varMin/varMax 必须原样等于哨兵
    double  m_dCountMax = 1e9, m_dAreaMaxLimit = 1e9, m_dAreaSumMax = 1e9, m_dAreaRatioMax = 1e9;
};

}   // namespace quartz::tools
