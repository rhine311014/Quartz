#pragma once
#include "ModelBox.h"   // 20261109 ZJH R1：模型框的两种存法（老四键 / rect2 五键），口径只此一份
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 形状匹配参数（S1 设计 §3.2）。ROI rect1 存成四个 double；角度对外是度
struct Rect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; double centerRow() const { return (dR1 + dR2) / 2.0; } double centerCol() const { return (dC1 + dC2) / 2.0; } };
// 20260907 ZJH SM 升级（设计 §4）：旧键一个不改、语义不改（contrast 定为 contrast_high，与经典单值 Contrast 的高阈一致）；
// 新键缺省 = 旧行为（不缩放、找 1 个、无掩模/负区域、原点不偏移、用极性）。唯一例外 subpixel 缺省提到 least_squares_high
// 20260920 ZJH 多模板（用户 09-20「把多模板一起做进来」）：一个节点挂多个模板，每个有名字、可勾选启用、
// 各自的参考图/模型区/掩模/负区域。查找时把**启用的那些一起**丢给 find_generic_shape_model
// （它的 ModelID 参数类型是 shape_model(-array)），靠 'model_identifier' 把实例归回是谁匹到的。
//
// 存储用一个 Text 型参数 `templates` 存 JSON 数组，**不给 ParamType 加 List 一档**：
// 那要动 abi 的类型枚举、ParamSignature 的类型名表、属性表的渲染——为一个算子的需求改全局类型系统不划算。
// 空串（缺省）= 单模板 = 今天的行为一个字不变。
struct TemplateEntry {
    QString strName;         // = HALCON 的 model_identifier，**必须非空且互不相同**（文档：否则抛异常）
    bool    bOn = true;      // 勾选：不启用的不参与训练也不参与查找
    QString strRefImage;     // 20261031 ZJH 这份模板的参考图路径
    abi::ModelBox roi;       // 20261031 ZJH 参考图上的模型区域（20261109 ZJH R1：老四键 rect1 或可转的 rect2 五键，见 ModelBox.h）
    QString strMaskFile;     // 20261031 ZJH 掩模文件（训练时要忽略的区域）
    QString strClutterFile;  // 20261031 ZJH 负区域文件（不该出现东西的区域）
    // 20260920 ZJH 原点十字（用户 09-20：「增加一个可以拖动的十字架，定位成功了输出十字架的坐标就好了，
    // 这样不管几个模板只要定位成功都能输出同一个像素坐标」）。
    // 存的是**这份模板自己参考图里的绝对像素坐标**，不是相对质心的偏移——用户拖的就是绝对位置，
    // 存绝对值才能在界面上原样摆回去；换算成 HALCON 要的「相对训练域质心的偏移」在训练时现做。
    // 没拖过（bHasOrigin=false）时一切照旧：原点 = 质心 + 节点级 originRow/Col，老方案一个字不变
    bool   bHasOrigin = false;
    double dOriginRow = 0.0;  // 20261031 ZJH 原点十字的行（参考图绝对像素）
    double dOriginCol = 0.0;  // 20261031 ZJH 原点十字的列（参考图绝对像素）
};

// 20261031 ZJH 形状匹配的参数：规格声明、校验读入、存取盘，以及两类变化判据
class ShapeMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（界面按它渲染）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并读进成员，事务式：失败时成员一个都不改
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 成员写回 JSON（存盘）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走与校验读入同一条路
    QString imageFrom() const { return m_strImageFrom; }       // 20261031 ZJH 输入图键
    QString refImage() const { return m_strRefImage; }         // 20261031 ZJH 参考图路径
    QString modelFile() const { return m_strModelFile; }       // 20261031 ZJH 模型文件路径，空表示只在内存里
    QString maskFile() const { return m_strMaskFile; }         // 20261031 ZJH 掩模文件
    QString clutterFile() const { return m_strClutterFile; }   // 20261031 ZJH 负区域文件
    int     trainRequest() const { return m_nTrainRequest; }   // 20261031 ZJH 训练计数：值一变就重训
    abi::ModelBox modelRoi() const { return m_roi; }           // 20261031 ZJH 模型区域（20261109 ZJH R1：能转，搜索区域照旧轴向 Rect1）
    // 20260912 ZJH A3-T1：搜索范围 full=整幅图（缺省，老行为）/ roi=只在 searchRoi 内搜
    QString searchMode() const { return m_strSearchMode; }
    Rect1   searchRoi() const { return m_searchRoi; }          // 20261031 ZJH 搜索区域（只在「指定区域」档用）
    double  minScore() const { return m_dMinScore; }           // 20261031 ZJH 查找的最低分数
    double  angleStartDeg() const { return m_dAngleStart; }    // 20261031 ZJH 起始角（度）
    double  angleExtentDeg() const { return m_dAngleExtent; }  // 20261031 ZJH 角度范围（度）
    double  maxOverlap() const { return m_dMaxOverlap; }       // 20261031 ZJH 实例之间的最大重叠
    int     numMatches() const { return m_nNumMatches; }     // 20261031 ZJH 最多找几个
    bool    perInstance() const { return m_bPerInstance; }   // 20260928 ZJH ⑤b 逐个检测（引擎读参数展开区；算子自己据此在只找到一个时也标序号「#1」，P3a）
    // 20260928 ZJH ⑤b P5b 固定穴位（设计修订 v2 R9 / R11）：示教的穴位（JSON [{r,c}]，参考系坐标；空 = 变长模式）、
    // 容差（参考系像素，0 = 自动 = 相邻穴最小间距的一半）、示教时的模型指纹（模型改过时体检提醒重新示教）。三个都藏着，由「穴位」页写
    QString  cavities() const { return m_strCavities; }
    double   cavityTol() const { return m_dCavityTol; }  // 20261031 ZJH 穴位容差（参考系像素，0 = 自动）
    QString  cavityFp() const { return m_strCavityFp; }  // 20261031 ZJH 示教时的模型指纹
    QString sortBy() const { return m_strSortBy; }       // 20261031 ZJH 结果顺序：分数 / 行 / 列
    int     countMin() const { return m_nCountMin; }     // 20261031 ZJH 判定的个数下限，0 = 不判
    QString scaleMode() const { return m_strScaleMode; }  // 20261031 ZJH 缩放模式：不缩放 / 各向同性 / 各向异性
    double  isoScaleMin() const { return m_dIsoScaleMin; }  // 20261031 ZJH 各向同性缩放下限
    double  isoScaleMax() const { return m_dIsoScaleMax; }  // 20261031 ZJH 各向同性缩放上限
    double  scaleRowMin() const { return m_dScaleRowMin; }  // 20261031 ZJH 各向异性：行缩放下限
    double  scaleRowMax() const { return m_dScaleRowMax; }  // 20261031 ZJH 各向异性：行缩放上限
    double  scaleColMin() const { return m_dScaleColMin; }  // 20261031 ZJH 各向异性：列缩放下限
    double  scaleColMax() const { return m_dScaleColMax; }  // 20261031 ZJH 各向异性：列缩放上限
    int     numLevels() const { return m_nNumLevels; }        // 20261031 ZJH 金字塔层数，0 = 按模型区短边推出
    int     contrast() const { return m_nContrast; }          // = contrast_high；0 = auto
    int     contrastLow() const { return m_nContrastLow; }    // 0 = auto
    int     minContrast() const { return m_nMinContrast; }    // 0 = auto
    // 20260917 ZJH 纹理模板三件套（用户 09-17「训练出来干扰太多」）：textureMode auto/off；templateSmooth 0 = 自动（纹理模板时逐级 3→9 试）；
    // minSize 0 = 自动。三者都是建模输入（进 modelBuildInputsDiffer 与摘要）
    QString textureMode() const { return m_strTextureMode; }
    // 20260920 ZJH 用户 09-20「从轮廓建模」：建模方式与 Canny 四参。
    // image = 老行为（HALCON 自己在训练域里提边缘），contour = 先提 XLD 轮廓、按长度筛完再喂
    QString modelSource() const { return m_strModelSource; }
    // 20260920 ZJH 多模板：原始 JSON（存盘与摘要用）与解析好的条目（算子用）。
    // 空串 = 单模板模式，templateList() 返回空表，算子照旧走 currentSpec() 那条路
    QString templates() const { return m_strTemplates; }
    QVector<TemplateEntry> templateList() const;  // 20261031 ZJH 多模板条目，单模板模式为空表
    double  edgeAlpha() const { return m_dEdgeAlpha; }  // 20261031 ZJH 颗粒度（Canny 的高斯 sigma）
    double  edgeLow() const { return m_dEdgeLow; }      // 20261031 ZJH 轮廓低阈（滞后阈值下限）
    double  edgeHigh() const { return m_dEdgeHigh; }    // 20261031 ZJH 轮廓高阈（滞后阈值上限）
    double  minContourLen() const { return m_dMinContourLen; }   // 20261031 ZJH 最短轮廓长度，0 = 自动
    double  minContourMag() const { return m_dMinContourMag; }   // 20260921 ZJH 幅值和下限；0 = 自动
    int     keepLongest() const { return m_nKeepLongest; }       // 20261031 ZJH 只保留最长的几条，0 = 不限
    int     templateSmooth() const { return m_nTemplateSmooth; }  // 20261031 ZJH 模板平滑的高斯尺寸，0 = 自动
    int     minSize() const { return m_nMinSize; }            // 20261031 ZJH 最小段长，0 = 自动
    QString polarity() const { return m_strPolarity; }        // → metric
    int     maxDeformation() const { return m_nMaxDeformation; }  // 20261031 ZJH 最大形变（像素），0 = 不允许
    double  greediness() const { return m_dGreediness; }          // 20261031 ZJH 贪婪度
    QString subpixel() const { return m_strSubpixel; }        // 20261031 ZJH 亚像素档
    int     timeoutMs() const { return m_nTimeoutMs; }        // 0 = 不限
    double  originRow() const { return m_dOriginRow; }        // 20261031 ZJH 原点行偏移（相对训练域重心）
    double  originCol() const { return m_dOriginCol; }               // 20261031 ZJH 原点列偏移（相对训练域重心）
    int     clutterContrast() const { return m_nClutterContrast; }   // 0 = auto
    double  maxClutter() const { return m_dMaxClutter; }             // 20261031 ZJH 杂波上限，负区域文件非空时才生效
    double  scoreMin() const { return m_dScoreMin; }                 // 20261031 ZJH 判定用的相似度下限
    // 20260904 ZJH 终审 C1：两类变化分开判——① 模型来源变了 = 磁盘上换了一份模型，重读是对的；
    // ② 建模输入变了 = 磁盘上那份已过期，只能重训或作废。SM 升级把全部训练期键（Global 13）、掩模/负区域文件与原点并入 ②
    bool modelSourceDiffers(const ShapeMatchParams& other) const;
    bool modelBuildInputsDiffer(const ShapeMatchParams& other) const;  // 20261031 ZJH 建模输入是否变了：变了就得重训或作废
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");              // 20261031 ZJH 输入图键，缺省读图像源节点的图
    QString m_strRefImage, m_strModelFile, m_strMaskFile, m_strClutterFile;  // 20261031 ZJH 参考图、模型、掩模、负区域四个路径
    int     m_nTrainRequest = 0;                        // 20261031 ZJH 训练计数
    abi::ModelBox m_roi;  // 20261031 ZJH 模型区域（20261109 ZJH R1：读法 / 原样写回见 ModelBox.h）
    QString m_strSearchMode = QStringLiteral("full");   // 20260912 ZJH A3-T1
    Rect1   m_searchRoi;                                // 20260912 ZJH A3-T1
    // 20261031 ZJH 查找参数：最低分数、起始角、角度范围、最大重叠（成员初值，读过参数后以规格与配方为准）
    double  m_dMinScore = 0.5, m_dAngleStart = -180.0, m_dAngleExtent = 360.0, m_dMaxOverlap = 0.5;
    int     m_nNumMatches = 1, m_nCountMin = 1;         // 20261031 ZJH 查找个数与判定的个数下限
    bool    m_bPerInstance = false;   // 20260928 ZJH ⑤b 逐个检测
    QString  m_strCavities;            // 20260928 ZJH ⑤b P5b：示教的穴位（空 = 变长模式）
    double   m_dCavityTol = 0.0;       // 穴位容差（0 = 自动）
    QString  m_strCavityFp;            // 示教时的模型指纹
    QString m_strSortBy = QStringLiteral("score");  // 20261031 ZJH 结果顺序，缺省按分数
    QString m_strScaleMode = QStringLiteral("none");     // 20261031 ZJH 缩放模式，缺省不缩放
    // 20261031 ZJH 各向同性与行、列两个方向的缩放上下限
    double  m_dIsoScaleMin = 0.9, m_dIsoScaleMax = 1.1, m_dScaleRowMin = 0.9, m_dScaleRowMax = 1.1, m_dScaleColMin = 0.9, m_dScaleColMax = 1.1;
    // 20261031 ZJH 金字塔层数、高低阈、最小对比度、最大形变、单帧上限、杂波对比度，0 多表示自动或不限
    int     m_nNumLevels = 0, m_nContrast = 0, m_nContrastLow = 0, m_nMinContrast = 0, m_nMaxDeformation = 0, m_nTimeoutMs = 0, m_nClutterContrast = 0;
    QString m_strTextureMode = QStringLiteral("auto");   // 20260917 ZJH 纹理模板
    // 20260920 ZJH 用户 09-20「从轮廓建模」。缺省 image = 老方案逐位不变
    // （validate 对缺键填 varDefault，老配方读进来就是 image）
    QString m_strModelSource = QStringLiteral("image");
    // 20260920 ZJH 多模板的 JSON 数组原文。缺省空串 = 单模板，老方案逐位不变
    QString m_strTemplates;
    double  m_dEdgeAlpha = 1.5;       // 20261031 ZJH 颗粒度（成员初值，规格缺省是 4）
    double  m_dEdgeLow = 20.0;        // 20261031 ZJH 轮廓低阈
    double  m_dEdgeHigh = 40.0;       // 20261031 ZJH 轮廓高阈
    double  m_dMinContourLen = 0.0;   // 0 = 自动按模型区域周长的 1/20
    double  m_dMinContourMag = 0.0;   // 20260921 ZJH 沿轮廓累加梯度幅值的下限；0 = 自动按中位数的 1/4
    int     m_nKeepLongest = 0;       // 0 = 不限
    int     m_nTemplateSmooth = 0, m_nMinSize = 0;         // 20260917 ZJH 0 = 自动
    QString m_strPolarity = QStringLiteral("use_polarity");  // 20261031 ZJH 明暗极性，缺省使用极性
    double  m_dGreediness = 0.9;      // 20261031 ZJH 贪婪度，缺省 0.9（同 HALCON）
    QString m_strSubpixel = QStringLiteral("least_squares_high");  // 20261031 ZJH 亚像素档，缺省最小二乘（高）
    double  m_dOriginRow = 0.0, m_dOriginCol = 0.0, m_dMaxClutter = 0.1;  // 20261031 ZJH 原点行、列偏移与杂波上限
    double  m_dScoreMin = 0.7;        // 20261031 ZJH 判定的相似度下限，缺省 0.7
};
}
