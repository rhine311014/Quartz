#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260928 ZJH HALCON 优化段 9：检测区域（轴对齐矩形，标准件坐标）。与 NccRect1 同形，各节点各定义一份（同 ToolHelpers.h 的模板约定）
struct VcRect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; };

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
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，进程内只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写进成员，被拒时成员一个不动
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 把当前参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，走同一套校验

    QString imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键（节点.字段）
    QString modelFile() const { return m_strModelFile; }  // 20261031 ZJH 模型文件路径，空 = 只在内存里训练
    QString trainFolder() const { return m_strTrainFolder; }  // 20261031 ZJH 批量训练用的图目录
    // 20260913 ZJH 四个**递增计数器**，不是 Button：界面点一次加一，算子靠「与上次不同」检测点击。
    // 与形状匹配的 trainRequest 同一套机制（那里已经验证过它在属性表/本地执行器两条路径下都工作）
    int     trainRequest() const { return m_nTrainRequest; }
    int     finishRequest() const { return m_nFinishRequest; }  // 20261031 ZJH 完成训练计数
    int     clearRequest() const { return m_nClearRequest; }    // 20261031 ZJH 清空训练计数
    int     folderTrainRequest() const { return m_nFolderTrainRequest; }  // 20261031 ZJH 文件夹训练计数

    double  absThreshold() const { return m_dAbsThreshold; }              // 20261031 ZJH 绝对阈值：灰度差的噪声地板
    double  varThreshold() const { return m_dVarThreshold; }              // 20261031 ZJH 方差倍数：乘该像素的标准差
    // 20260928 ZJH HALCON 优化段 8：亮暗分开设阈值。关（缺省）= 过暗方向跟随上面两个值，老配方逐位不变；
    // 开 = prepare_variation_model 的两个阈值都传两值元组 [过亮, 过暗]（26.05 文档：[0] 管过亮、[1] 管过暗）
    bool    splitDark() const { return m_bSplitDark; }
    double  absThresholdDark() const { return m_dAbsThresholdDark; }  // 20261031 ZJH 过暗方向的绝对阈值
    double  varThresholdDark() const { return m_dVarThresholdDark; }  // 20261031 ZJH 过暗方向的方差倍数
    bool    alignByBase() const { return m_bAlignByBase; }            // 20261031 ZJH 比对前是否按基准把图摆正
    // 20260928 ZJH HALCON 优化段 9：可选检测区（缺省 full = 整幅，老行为）。只作用于**比对**，不作用于训练
    QString inspectMode() const { return m_strInspectMode; }
    VcRect1 inspectRoi() const { return m_inspectRoi; }               // 20261031 ZJH 检测区域（标准件坐标的轴对齐矩形）
    double  openRadius() const { return m_dOpenRadius; }              // 20261031 ZJH 开运算半径，0 = 不做
    double  areaMin() const { return m_dAreaMin; }                    // 20261031 ZJH 差异面积下限，更小的不算
    double  areaMax() const { return m_dAreaMax; }                    // 20261031 ZJH 差异面积上限，更大的不算
    int     maxOverlay() const { return m_nMaxOverlay; }              // 20261031 ZJH 叠加里最多画几处差异

    double  countMax() const { return m_dCountMax; }                  // 20261031 ZJH 差异个数上限（判定）
    double  areaMaxLimit() const { return m_dAreaMaxLimit; }          // 20261031 ZJH 最大差异面积上限（判定）
    double  areaSumMax() const { return m_dAreaSumMax; }              // 20261031 ZJH 差异总面积上限（判定）
    double  areaRatioMax() const { return m_dAreaRatioMax; }          // 20261031 ZJH 差异占比上限（判定）

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");             // 20261031 ZJH 输入图键，缺省接图像源
    QString m_strModelFile;  // 20261031 ZJH 模型文件路径
    QString m_strTrainFolder;  // 20261031 ZJH 训练文件夹
    // 20261031 ZJH 四个点击计数器，缺省都是 0
    int     m_nTrainRequest = 0, m_nFinishRequest = 0, m_nClearRequest = 0, m_nFolderTrainRequest = 0;
    double  m_dAbsThreshold = 20.0, m_dVarThreshold = 2.0;            // 20261031 ZJH 绝对阈值与方差倍数的缺省
    bool    m_bSplitDark = false;                                     // 20260928 ZJH 段 8：缺省不分开
    double  m_dAbsThresholdDark = 20.0, m_dVarThresholdDark = 2.0;    // 20260928 ZJH 段 8：缺省与过亮同值
    bool    m_bAlignByBase = true;  // 20261031 ZJH 缺省按基准摆正
    QString m_strInspectMode = QStringLiteral("full");                // 20260928 ZJH 段 9：缺省整幅
    VcRect1 m_inspectRoi;                                             // 20260928 ZJH 段 9：缺省 (0,0)-(100,100)，与规格一致
    double  m_dOpenRadius = 1.0, m_dAreaMin = 20.0, m_dAreaMax = 1e9;  // 20261031 ZJH 后处理缺省：开运算 1、面积下限 20、上限不限
    int     m_nMaxOverlay = 100;  // 20261031 ZJH 叠加上限缺省 100
    // 20260913 ZJH 哨兵纪律：varDefault 是 1e9 时 varMin/varMax 必须原样等于哨兵
    double  m_dCountMax = 1e9, m_dAreaMaxLimit = 1e9, m_dAreaSumMax = 1e9, m_dAreaRatioMax = 1e9;
};

}   // namespace quartz::tools
