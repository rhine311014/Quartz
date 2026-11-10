#pragma once
#include "ModelBox.h"   // 20261109 ZJH R1：模型框的两种存法（老四键 / rect2 五键），口径只此一份
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct NccRect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; };  // 20261031 ZJH 轴对齐矩形：r1、c1 为左上，r2、c2 为右下
// 20260916 ZJH M6e P4 灰度相关匹配（书 11.1.2 / 11.4.2，缺口存档 A-07）。
// 与形状匹配的分野（书表 11.1 说得最准）：形状匹配靠边缘梯度，**失焦、轻微形变、纹理复杂**的件上边缘一糊就没了；
// NCC 拿整块灰度做归一化互相关，对线性光照变化不敏感、对糊的图仍能找到。代价是不抗尺度缩放、不抗遮挡、不抗大旋转。
// 书的经验：尺寸会缩放选形状匹配；尺寸几乎不变但形状会轻微改变、或图容易糊，选 NCC。
//
// 训练/资产链路与差分比对同一套（递增计数器 + <stem>.ncm/<stem>.model.json + 先写 .tmp 再改名），不照抄形状匹配那套
// 带摘要与三份资产的重版本：NCC 模型只有一个文件、建模参数四个，摘要那层在这里是空转。
class NccMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，进程内只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写进成员，被拒时成员一个不动
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 把当前参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，走同一套校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键（节点.字段）
    QString  refImage() const { return m_strRefImage; }        // 20261031 ZJH 参考图路径（训练用）
    QString  modelFile() const { return m_strModelFile; }      // 20261031 ZJH 模型文件路径，空 = 只在内存里
    int      trainRequest() const { return m_nTrainRequest; }  // 20261031 ZJH 训练计数（递增一次 = 重训一次）
    abi::ModelBox modelRoi() const { return m_roi; }           // 20261031 ZJH 模型区域（参考图上的轴对齐矩形；20261109 ZJH R1：能转，见 ModelBox.h）
    int      numLevels() const { return m_nNumLevels; }        // 20261031 ZJH 金字塔层数，0 = 自动
    double   angleStartDeg() const { return m_dAngleStart; }   // 20261031 ZJH 起始角（度）
    double   angleExtentDeg() const { return m_dAngleExtent; }  // 20261031 ZJH 角度范围（度）
    double   angleStepDeg() const { return m_dAngleStep; }      // 20261031 ZJH 角度步长（度），0 = 自动
    QString  metric() const { return m_strMetric; }             // 20261031 ZJH 极性：用极性或忽略整体极性
    double   minScore() const { return m_dMinScore; }           // 20261031 ZJH 最低分数，低于它的候选不报
    int      numMatches() const { return m_nNumMatches; }     // 20261031 ZJH 查找个数，0 = 找全部
    bool     perInstance() const { return m_bPerInstance; }   // 20260928 ZJH ⑤b 逐个检测（引擎读参数展开区；算子自己据此在只找到一个时也标序号「#1」，P3a）
    // 20260928 ZJH ⑤b P5b 固定穴位（设计修订 v2 R9 / R11）：示教的穴位（JSON [{r,c}]，参考系坐标；空 = 变长模式）、
    // 容差（参考系像素，0 = 自动 = 相邻穴最小间距的一半）、示教时的模型指纹（模型改过时体检提醒重新示教）。三个都藏着，由「穴位」页写
    QString  cavities() const { return m_strCavities; }
    double   cavityTol() const { return m_dCavityTol; }  // 20261031 ZJH 穴位容差（参考系像素，0 = 自动）
    QString  cavityFp() const { return m_strCavityFp; }  // 20261031 ZJH 示教时的模型指纹
    double   maxOverlap() const { return m_dMaxOverlap; }  // 20261031 ZJH 两个匹配结果允许的最大重叠比例（0 到 1）
    QString  subpixel() const { return m_strSubpixel; }    // 20261031 ZJH 亚像素：字符串 true 或 false
    double   scoreMin() const { return m_dScoreMin; }      // 20261031 ZJH 分数下限（判定）
    int      countMin() const { return m_nCountMin; }      // 20261031 ZJH 个数下限（判定）
    // 20260928 ZJH HALCON 优化段 2：三个查找期参数（都不是建模输入，改了不用重训）
    QString  searchMode() const { return m_strSearchMode; }   // full = 整幅；roi = 只在 searchRoi 内找
    NccRect1 searchRoi() const { return m_searchRoi; }        // 搜索区域（参考图坐标，运行时跟随上游基准系）
    int      timeoutMs() const { return m_nTimeoutMs; }       // 单帧查找上限（毫秒）；0 = 自动（10 s 兜底）
    // 建模输入（ROI + 四个建模参数）变了 = 磁盘上的模型已过期；查找期参数变了不需要重训
    bool modelBuildInputsDiffer(const NccMatchParams& o) const {
        // 20261031 ZJH 模型区域四个坐标、层数、三个角度参数、极性，任一不同就为真
        return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
            // 20261109 ZJH R1：转角与旋转框的中心 / 半长也是建模输入（只转不挪时摆正后的四角可能一个都不变）
            || m_roi.dPhi != o.m_roi.dPhi || m_roi.dRow != o.m_roi.dRow || m_roi.dCol != o.m_roi.dCol || m_roi.dLen1 != o.m_roi.dLen1 || m_roi.dLen2 != o.m_roi.dLen2
            || m_nNumLevels != o.m_nNumLevels || m_dAngleStart != o.m_dAngleStart || m_dAngleExtent != o.m_dAngleExtent
            || m_dAngleStep != o.m_dAngleStep || m_strMetric != o.m_strMetric;
    }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");  // 20261031 ZJH 输入图键，缺省接图像源
    QString  m_strRefImage, m_strModelFile;                 // 20261031 ZJH 参考图与模型文件路径，缺省空
    int      m_nTrainRequest = 0;              // 20261031 ZJH 训练计数缺省 0
    abi::ModelBox m_roi;  // 20261031 ZJH 模型区域，缺省左上 (0, 0) 右下 (100, 100)（20261109 ZJH R1：能转）
    int      m_nNumLevels = 0;                 // 0 = auto
    double   m_dAngleStart = -30.0, m_dAngleExtent = 60.0, m_dAngleStep = 0.0;   // 度；step 0 = auto
    QString  m_strMetric = QStringLiteral("use_polarity");                       // 20261031 ZJH 缺省用极性
    double   m_dMinScore = 0.5, m_dMaxOverlap = 0.5;  // 20261031 ZJH 最低分数与最大重叠缺省都是 0.5
    int      m_nNumMatches = 1;        // 20261031 ZJH 缺省只找一个
    bool     m_bPerInstance = false;   // 20260928 ZJH ⑤b 逐个检测
    QString  m_strCavities;            // 20260928 ZJH ⑤b P5b：示教的穴位（空 = 变长模式）
    double   m_dCavityTol = 0.0;       // 穴位容差（0 = 自动）
    QString  m_strCavityFp;            // 示教时的模型指纹
    QString  m_strSubpixel = QStringLiteral("true");     // 20261031 ZJH 缺省开亚像素
    double   m_dScoreMin = 0.7;        // 20261031 ZJH 分数下限缺省 0.7
    int      m_nCountMin = 1;          // 20261031 ZJH 个数下限缺省 1
    QString  m_strSearchMode = QStringLiteral("full");   // 20260928 ZJH 段 2：缺省整幅 = 老配方缺键时的行为逐位不变
    NccRect1 m_searchRoi;                                 // 20260928 ZJH 段 2：缺省 (0,0)-(100,100)，与参数规格缺省一致
    int      m_nTimeoutMs = 0;                            // 20260928 ZJH 段 2：0 = 自动，查找侧按 10 s 兜底下发
};
}   // namespace quartz::tools
