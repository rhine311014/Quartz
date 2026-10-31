#pragma once
// 20261007 ZJH 对位 P2-4a：BetterVision「粗定位 + 卡尺精定位」五种工具（102 线 / 103 角 / 104 圆 / 105 矩形 / 302 角圆组合）的配置模型。
// 规格（唯一权威）：docs/reference/bettervision/06-搜索工具.md §1.9–§1.13、§3.1–§3.5、§8、§10 C–E；10-复刻规格与缺陷清单.md S-TL-12/15/16。
//
// 设计（P2-4a 裁定，差异登记表 R-108）：不另建节点，扩展「BV 粗定位」节点——每个模板（顶层 / 候补 / 品种模板里的每一份）多两个参数：
//   · toolType：101 / 102 / 103 / 104 / 105 / 302（BV Model.xml 的 ToolType 原值）；
//   · fine：精定位段的 JSON 文本（空 = 该工具类型的 BV 新建缺省）。键表见下面 fineToJson 的注释，P2-5 的「按品种编辑模板」界面按它读写。
// 这样位置工位的生成方式、按品种切模板、候补循环、懒训练缓存全部不变，只在粗定位每个候选之后多跑一段精定位。
//
// 本头文件只用 QtCore（与 BvRoughModel.h 相同），给三类调用方共用：节点插件（48粗定位）、组合根的 BV 导入（10应用/AlignImport）、
// 对位装配期的辅助点核对（10应用/AlignAssembler，按「这个品种的模板实际能出哪些 aux」放行，P1-收尾 B3、D-058 / R-029 / D-125）。
// 它由 BvRoughModel.h 在**末尾**包含（那里的 templateFromParams / parseModelXml 先声明后调用这里的 parseFineText / parseFineSections）；
// 单独包含它也行（先展开 BvRoughModel.h，#pragma once 防重入）。
#include "BvCaliper.h"      // 20261007 ZJH 卡尺内核（找线 / 找圆规格结构与极性枚举）
#include "BvRoughModel.h"   // 20261007 ZJH 粗定位模板、几何小件、BV XML 读取器
#include <QCoreApplication>  // 20261007 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <array>
#include <cmath>
#include <memory>

namespace quartz::tools::bv {

// ============================================================================
// 20261007 ZJH 一、配置结构（缺省 = BV「经界面新建」的事实缺省，06 §9 裁定 7、09 §9.7.3、各工具头文件的构造缺省）
// ============================================================================

// 20261007 ZJH 一条找线工具（LineTrainData_i + LineTrainGUI_i；训练结果里的线段端点只存档、搜索不用，不导入，06 §1.10 末段）
struct BvLineTool {
    int            nCaliperNum = 20;                          // 20261007 ZJH 卡尺个数
    double         dStartX = 200.0;                           // 20261007 ZJH 起点 x（训练图坐标；第 i 条新建缺省 200+50i）
    double         dStartY = 300.0;                           // 20261007 ZJH 起点 y（300+50i）
    double         dEndX = 200.0;                             // 20261007 ZJH 终点 x（200+50i）
    double         dEndY = 150.0;                             // 20261007 ZJH 终点 y（150+50i）
    double         dSearchLen = 50.0;                         // 20261007 ZJH 卡尺搜索长（像素）
    double         dProjectLen = 5.0;                         // 20261007 ZJH 卡尺投影长（像素）
    double         dSearchRotation = kBvPi / 2.0;             // 20261007 ZJH 搜索方向相对线方向（弧度，BV 正向）
    double         dContrast = 10.0;                          // 20261007 ZJH 对比度阈值
    int            nFilterHalfWidth = 1;                      // 20261007 ZJH 差分半宽
    int            nOutPointNum = 10;                         // 20261007 ZJH 剔除局外点个数
    BvEdgePolarity polarity = BvEdgePolarity::LightToDark;    // 20261007 ZJH 极性（界面新建缺省亮→暗，C-05）
    bool           bSortByScore = true;                       // 20261007 ZJH 按分数排序
    bool           bDualEdge = false;                         // 20261007 ZJH 双边缘
    int            nFitPointIndex = 0;                        // 20261007 ZJH 拟合点序号
    QVector<bool>  vecMask;                                   // 20261007 ZJH 逐卡尺掩模（EnableMaskData%d）
    BvJudgeGray    judge;                                     // 20261007 ZJH 灰度管控（只有 103 写入与生效）
};

// 20261007 ZJH 找圆工具（CircleTrainData_0 + CircleTrainGUI_0）
struct BvCircleTool {
    int            nCaliperNum = 20;                          // 20261007 ZJH 卡尺个数
    double         dCenterX = 350.0;                          // 20261007 ZJH 圆心 x（训练图坐标）
    double         dCenterY = 240.0;                          // 20261007 ZJH 圆心 y
    double         dRadius = 100.0;                           // 20261007 ZJH 半径
    double         dArcStart = 0.0;                           // 20261007 ZJH 起始角（弧度，BV 正向）
    double         dArcSpan = 2.0 * kBvPi;                    // 20261007 ZJH 张角（弧度）
    double         dSearchLen = 50.0;                         // 20261007 ZJH 卡尺搜索长
    double         dProjectLen = 20.0;                        // 20261007 ZJH 卡尺投影长
    bool           bOutward = false;                          // 20261007 ZJH 离心（假 = 向心 eInward，CircleCaliperInwardMode 0）
    double         dContrast = 10.0;                          // 20261007 ZJH 对比度阈值
    int            nFilterHalfWidth = 1;                      // 20261007 ZJH 差分半宽
    int            nOutPointNum = 10;                         // 20261007 ZJH 剔除局外点个数（104 键 CircleOutPointNum、302 键 CircleOutLineNum）
    BvEdgePolarity polarity = BvEdgePolarity::LightToDark;    // 20261007 ZJH 极性
    bool           bSortByScore = true;                       // 20261007 ZJH 按分数排序
    bool           bDualEdge = false;                         // 20261007 ZJH 双边缘
    QVector<bool>  vecMask;                                   // 20261007 ZJH 逐卡尺掩模
};

// 20261007 ZJH 103 定位结果页：夹角检测 / 修正与返回角来源（SearchDataParam，BaseRoughCornerSearchTool.h:248-253）
struct BvCornerOpt {
    bool   bAngleCheck = false;   // 20261007 ZJH 启用夹角检测（CornerAngle）
    double dAngleReal = 0.0;      // 20261007 ZJH 夹角真值（度，CornerAngleReal）
    double dAngleRange = 0.0;     // 20261007 ZJH 波动范围（度，CornerAngleRange；0 开启即必失败）
    int    nAngleMode = 0;        // 20261007 ZJH 0 判定 / 1 修正线 0 / 2 修正线 1（LineAngleMode）
    int    nSearchAngle = 0;      // 20261007 ZJH 返回角：0 粗定位角 / 1 线 0 方向 / 2 线 1 方向（CornerSearchAngle）
};

// 20261007 ZJH 103 灰度检测（只用格 [0][0]，BaseRoughCornerSearchTool.cpp:5158-5291）
struct BvGrayInspect {
    bool         bEnable = false;                                      // 20261007 ZJH 启用（EnableGray）
    BvAffineRect rect{500.0, 500.0, 300.0, 200.0, 0.0, 0.0};          // 20261007 ZJH 检测框（训练图坐标，GrayRect_00 缺省 (500,500) 300×200）
    bool         bMeanRange = true;                                    // 20261007 ZJH 均值上下限开关（缺省开）
    double       dMinMean = 0.0;                                       // 20261007 ZJH 均值下限
    double       dMaxMean = 255.0;                                     // 20261007 ZJH 均值上限
    bool         bStdRange = true;                                     // 20261007 ZJH 标准差上下限开关（缺省开）
    double       dMinStd = 0.0;                                        // 20261007 ZJH 标准差下限
    double       dMaxStd = 255.0;                                      // 20261007 ZJH 标准差上限
};

// 20261007 ZJH 103 找线前的形态学预处理（FilterEnable / FilterMode / FilterHalfWidth）
struct BvPreFilter {
    bool bEnable = false;   // 20261007 ZJH 启用
    int  nMode = 0;         // 20261007 ZJH 0 最大值（灰度膨胀）/ 1 最小值（灰度腐蚀）/ 2 最大减最小
    int  nHalfWidth = 1;    // 20261007 ZJH 半宽 h（窗口 2h+1）
};

// 20261007 ZJH 104 定位结果页（SearchDataParam，BaseRoughCircleSearchTool.h:202-216）
struct BvCircleOpt {
    int    nResult = 0;            // 20261007 ZJH 0 圆心 / 1 水平直径 / 2 竖直直径
    bool   bOffset = false;        // 20261007 ZJH 圆心偏移开关
    int    nCoordMode = 0;         // 20261007 ZJH 0 直角 / 1 极坐标
    int    nMoveMode = 0;          // 20261007 ZJH 直角时：0 像素偏移 / 1 半径倍偏移
    double dLengthX = 0.0;         // 20261007 ZJH 像素偏移 x
    double dLengthY = 0.0;         // 20261007 ZJH 像素偏移 y
    double dRadiusX = 0.0;         // 20261007 ZJH 半径倍偏移 x
    double dRadiusY = 0.0;         // 20261007 ZJH 半径倍偏移 y
    double dAngle = 0.0;           // 20261007 ZJH 极坐标角（度，y 向下 α>0 屏幕顺时针）
    double dRadius = 0.0;          // 20261007 ZJH 极坐标半径倍
    bool   bRadiusInspect = false;  // 20261007 ZJH 半径检测开关
    double dRadiusMin = 0.0;       // 20261007 ZJH 半径下限（像素）
    double dRadiusMax = 0.0;       // 20261007 ZJH 半径上限（像素；Min = Max = 0 开启必 NG，照抄）
};

// 20261007 ZJH 105 粗定位检查工具（第二模板防呆，带 1 后缀的整套键；在同一张训练图上另训一个模型）
struct BvCheckTool {
    bool         bEnable = false;                       // 20261007 ZJH 启用（RoughCheckTool1）
    BvRoughMode  mode = BvRoughMode::Fixed;             // 20261007 ZJH 检查方式（BaseRoughSearchToolIndex1：0 几何 / 1 区域 / 2 无，构造缺省 2）
    BvRect       patternRect{0.0, 0.0, 100.0, 100.0};   // 20261007 ZJH 区域训练框（PatternTrainRect1）
    BvAffineRect quickRect;                             // 20261007 ZJH 几何训练框（QuickTrainAffineRect1）
    double       dModelX = 0.0;                         // 20261007 ZJH 参考点 x（TrainResult ModelX1；检查只看成败，不用位置）
    double       dModelY = 0.0;                         // 20261007 ZJH 参考点 y
    int          nCoarseScale = 5;                      // 20261007 ZJH 区域最粗层
    int          nAccuracy = 2;                         // 20261007 ZJH 区域精度 1/2/4
    double       dTrainAngleLow = -5.0;                 // 20261007 ZJH 区域训练角下限（度）
    double       dTrainAngleHigh = 5.0;                 // 20261007 ZJH 区域训练角上限（度）
    int          nCycleNumber = 1;                      // 20261007 ZJH 区域对称周期
    double       dGrau = 4.0;                           // 20261007 ZJH 几何颗粒度
    int          nNoiseThre = 10;                       // 20261007 ZJH 几何对比度阈值
    int          nLengthThre = 20;                      // 20261007 ZJH 几何最短轮廓
    int          nSearchNum = 1;                        // 20261007 ZJH 个数（只看第 1 个）
    double       dAcceptScore = 0.8;                    // 20261007 ZJH 相似度
    double       dSearchAngleLow = -5.0;                // 20261007 ZJH 几何搜索角下限（度）
    double       dSearchAngleHigh = 5.0;                // 20261007 ZJH 几何搜索角上限（度）
    double       dSizeLow = 1.0;                        // 20261007 ZJH 几何缩放下限
    double       dSizeHigh = 1.0;                       // 20261007 ZJH 几何缩放上限
    bool         bSharpEnable = false;                  // 20261007 ZJH 清晰度复核
    double       dSharpThre = 0.5;                      // 20261007 ZJH 清晰度阈值
};

// 20261007 ZJH 一个模板的精定位段（哪些部分有效由工具类型决定）
struct BvFineConfig {
    QVector<BvLineTool> vecLines;   // 20261007 ZJH 找线（102: 1 条、103 / 302: 2 条、105: 4 条）
    BvCircleTool        circle;     // 20261007 ZJH 找圆（104 / 302）
    int                 nLineAngleType = 0;   // 20261007 ZJH 102 角度类型 0 任意 / 1 水平 / 2 垂直（线 0 的 LineAngleType）
    BvCornerOpt         corner;     // 20261007 ZJH 103 夹角与返回角
    BvGrayInspect       gray;       // 20261007 ZJH 103 灰度检测
    BvPreFilter         filter;     // 20261007 ZJH 103 预处理滤波
    BvCircleOpt         circleOpt;  // 20261007 ZJH 104 输出模式、圆心偏移、半径检测
    int                 nCornerResult = 0;    // 20261007 ZJH 105 输出模式 0..10
    BvCheckTool         check;      // 20261007 ZJH 105 检查工具
};

// 20261007 ZJH 工具类型的找线条数（BASE_LINE_TOOL_NUM=1、BASE_CORNER_LINE_TOOL_NUM=2、BASE_RECT_LINE_TOOL_NUM=4）
inline int fineLineCount(int nToolType) {
    if (nToolType == kBvToolType102) return 1;                                   // 20261007 ZJH 102：1 条
    if (nToolType == kBvToolType103 || nToolType == kBvToolType302) return 2;    // 20261007 ZJH 103 / 302：2 条
    if (nToolType == kBvToolType105) return 4;                                   // 20261007 ZJH 105：4 条
    return 0;                                                                    // 20261007 ZJH 其余没有找线
}
// 20261007 ZJH 工具类型有没有找圆（BASE_CIRCLE_TOOL_NUM=1）
inline bool fineHasCircle(int nToolType) { return nToolType == kBvToolType104 || nToolType == kBvToolType302; }

// 20261007 ZJH 某工具类型的新建缺省（第 i 条线：(200+50i, 300+50i) → (200+50i, 150+50i)，09 §9.7.3）
inline BvFineConfig defaultFine(int nToolType) {
    BvFineConfig f;                                                              // 20261007 ZJH 结构缺省
    const int nLines = fineLineCount(nToolType);                                 // 20261007 ZJH 线数
    for (int i = 0; i < nLines; ++i) {   // 20261007 ZJH 逐条按新建缺省布线
        BvLineTool l;                                                            // 20261007 ZJH 一条线
        l.dStartX = 200.0 + 50.0 * i; l.dStartY = 300.0 + 50.0 * i;              // 20261007 ZJH 起点
        l.dEndX = 200.0 + 50.0 * i;   l.dEndY = 150.0 + 50.0 * i;                // 20261007 ZJH 终点
        f.vecLines.push_back(l);                                                 // 20261007 ZJH 收下
    }
    return f;                                                                    // 20261007 ZJH 交回
}

// 20261007 ZJH 模板的精定位配置：解析过就用解析结果，否则给该工具类型的新建缺省（各类型一份静态缺省，只建一次）
inline const BvFineConfig& fineOf(const BvRoughTemplate& t) {
    if (t.pFine) return *t.pFine;                                                // 20261007 ZJH 解析过
    static const BvFineConfig s_102 = defaultFine(kBvToolType102);               // 20261007 ZJH 各类型缺省
    static const BvFineConfig s_103 = defaultFine(kBvToolType103);   // 20261007 ZJH 103 缺省
    static const BvFineConfig s_104 = defaultFine(kBvToolType104);   // 20261007 ZJH 104 缺省
    static const BvFineConfig s_105 = defaultFine(kBvToolType105);   // 20261007 ZJH 105 缺省
    static const BvFineConfig s_302 = defaultFine(kBvToolType302);   // 20261007 ZJH 302 缺省
    static const BvFineConfig s_none;                                            // 20261007 ZJH 101 等：空
    switch (t.nToolType) {   // 20261007 ZJH 按工具类型取缺省
    case kBvToolType102: return s_102;   // 20261007 ZJH 102
    case kBvToolType103: return s_103;   // 20261007 ZJH 103
    case kBvToolType104: return s_104;   // 20261007 ZJH 104
    case kBvToolType105: return s_105;   // 20261007 ZJH 105
    case kBvToolType302: return s_302;   // 20261007 ZJH 302
    default: break;                      // 20261007 ZJH 整数开关：其余走下面
    }
    return s_none;                                                               // 20261007 ZJH 没有精定位段
}

// ============================================================================
// 20261007 ZJH 二、JSON 互转（节点参数 fine 的文本）。键表（数值单位：像素、角度弧度——BV GUI 参数口径；夹角 / 偏移角为度）：
//   lines[i]  = {caliperNum, startX, startY, endX, endY, searchLen, projectLen, searchRotation, contrast, filterHalfWidth,
//                outPointNum, polarity(0 暗→亮/1 亮→暗/2 不关心), sortByScore, dualEdge, fitPointIndex, mask[bool…],
//                judgeGray{enable, low, high, start, length}（只 103）}
//   circle    = {caliperNum, centerX, centerY, radius, arcStart, arcSpan, searchLen, projectLen, outward, contrast,
//                filterHalfWidth, outPointNum, polarity, sortByScore, dualEdge, mask[…]}
//   102：lineAngleType；103：corner{angleCheck, angleReal, angleRange, angleMode, searchAngle}、
//        gray{enable, centerX, centerY, xLength, yLength, xRotation, skew, meanRange, minMean, maxMean, stdRange, minStd, maxStd}、
//        filter{enable, mode, halfWidth}；
//   104：circleResult、centerOffset{enable, coordMode, moveMode, lengthX, lengthY, radiusX, radiusY, angle, radius}、radiusInspect{enable, min, max}；
//   105：cornerResult、check{enable, mode(0 几何/1 区域/2 无), patternRect{x, y, w, h}, quickRect{centerX, centerY, xLength, yLength, xRotation, skew},
//        modelX, modelY, coarseScale, accuracy, trainAngleLow, trainAngleHigh, cycleNumber, grau, noiseThre, lengthThre,
//        searchNum, acceptScore, searchAngleLow, searchAngleHigh, sizeLow, sizeHigh, sharpEnable, sharpThre}。
// 读：缺键取缺省（同 ParamSet 口径）；类型不对 / 越界点名拒绝；与工具类型无关的段忽略
// ============================================================================

// 20261007 ZJH 逐卡尺掩模 → JSON 数组
inline QJsonArray maskToJson(const QVector<bool>& vecMask) {
    QJsonArray a;                                     // 20261007 ZJH 输出
    for (bool b : vecMask) a.append(b);               // 20261007 ZJH 逐个
    return a;                                         // 20261007 ZJH 交回
}

// 20261007 ZJH 仿射框 → JSON（中心、两边全长、旋转与斜切弧度）
inline QJsonObject affineToJson(const BvAffineRect& r) {
    return QJsonObject{{QStringLiteral("centerX"), r.dCenterX}, {QStringLiteral("centerY"), r.dCenterY},   // 20261007 ZJH 仿射框六个量
                       {QStringLiteral("xLength"), r.dXLength}, {QStringLiteral("yLength"), r.dYLength},
                       {QStringLiteral("xRotation"), r.dXRotation}, {QStringLiteral("skew"), r.dSkew}};   // 20261007 ZJH 六个键
}

// 20261007 ZJH 一条找线 → JSON（bWithJudge：103 才写灰度管控）
inline QJsonObject lineToJson(const BvLineTool& l, bool bWithJudge) {
    QJsonObject o{{QStringLiteral("caliperNum"), l.nCaliperNum}, {QStringLiteral("startX"), l.dStartX}, {QStringLiteral("startY"), l.dStartY},   // 20261007 ZJH 找线的公共键
                  {QStringLiteral("endX"), l.dEndX}, {QStringLiteral("endY"), l.dEndY}, {QStringLiteral("searchLen"), l.dSearchLen},
                  {QStringLiteral("projectLen"), l.dProjectLen}, {QStringLiteral("searchRotation"), l.dSearchRotation},
                  {QStringLiteral("contrast"), l.dContrast}, {QStringLiteral("filterHalfWidth"), l.nFilterHalfWidth},
                  {QStringLiteral("outPointNum"), l.nOutPointNum}, {QStringLiteral("polarity"), static_cast<int>(l.polarity)},
                  {QStringLiteral("sortByScore"), l.bSortByScore}, {QStringLiteral("dualEdge"), l.bDualEdge},
                  {QStringLiteral("fitPointIndex"), l.nFitPointIndex}, {QStringLiteral("mask"), maskToJson(l.vecMask)}};   // 20261007 ZJH 公共键
    // 20261007 ZJH 103 的灰度管控
    if (bWithJudge) {
        o.insert(QStringLiteral("judgeGray"), QJsonObject{{QStringLiteral("enable"), l.judge.bEnable}, {QStringLiteral("low"), l.judge.nLow},   // 20261007 ZJH 103 才写灰度管控
                                                          {QStringLiteral("high"), l.judge.nHigh}, {QStringLiteral("start"), l.judge.nStart},
                                                          {QStringLiteral("length"), l.judge.nLength}});
    }
    return o;   // 20261007 ZJH 交回
}

// 20261007 ZJH 找圆 → JSON
inline QJsonObject circleToJson(const BvCircleTool& c) {
    return QJsonObject{{QStringLiteral("caliperNum"), c.nCaliperNum}, {QStringLiteral("centerX"), c.dCenterX}, {QStringLiteral("centerY"), c.dCenterY},   // 20261007 ZJH 找圆的全部键
                       {QStringLiteral("radius"), c.dRadius}, {QStringLiteral("arcStart"), c.dArcStart}, {QStringLiteral("arcSpan"), c.dArcSpan},
                       {QStringLiteral("searchLen"), c.dSearchLen}, {QStringLiteral("projectLen"), c.dProjectLen}, {QStringLiteral("outward"), c.bOutward},
                       {QStringLiteral("contrast"), c.dContrast}, {QStringLiteral("filterHalfWidth"), c.nFilterHalfWidth},
                       {QStringLiteral("outPointNum"), c.nOutPointNum}, {QStringLiteral("polarity"), static_cast<int>(c.polarity)},
                       {QStringLiteral("sortByScore"), c.bSortByScore}, {QStringLiteral("dualEdge"), c.bDualEdge},
                       {QStringLiteral("mask"), maskToJson(c.vecMask)}};   // 20261007 ZJH 全部键
}

// 20261007 ZJH 105 检查工具 → JSON
inline QJsonObject checkToJson(const BvCheckTool& k) {
    return QJsonObject{{QStringLiteral("enable"), k.bEnable}, {QStringLiteral("mode"), static_cast<int>(k.mode)},   // 20261007 ZJH 检查工具的全部键
                       {QStringLiteral("patternRect"), QJsonObject{{QStringLiteral("x"), k.patternRect.dX}, {QStringLiteral("y"), k.patternRect.dY},
                                                                   {QStringLiteral("w"), k.patternRect.dW}, {QStringLiteral("h"), k.patternRect.dH}}},
                       {QStringLiteral("quickRect"), affineToJson(k.quickRect)}, {QStringLiteral("modelX"), k.dModelX}, {QStringLiteral("modelY"), k.dModelY},
                       {QStringLiteral("coarseScale"), k.nCoarseScale}, {QStringLiteral("accuracy"), k.nAccuracy},
                       {QStringLiteral("trainAngleLow"), k.dTrainAngleLow}, {QStringLiteral("trainAngleHigh"), k.dTrainAngleHigh},
                       {QStringLiteral("cycleNumber"), k.nCycleNumber}, {QStringLiteral("grau"), k.dGrau}, {QStringLiteral("noiseThre"), k.nNoiseThre},
                       {QStringLiteral("lengthThre"), k.nLengthThre}, {QStringLiteral("searchNum"), k.nSearchNum}, {QStringLiteral("acceptScore"), k.dAcceptScore},
                       {QStringLiteral("searchAngleLow"), k.dSearchAngleLow}, {QStringLiteral("searchAngleHigh"), k.dSearchAngleHigh},
                       {QStringLiteral("sizeLow"), k.dSizeLow}, {QStringLiteral("sizeHigh"), k.dSizeHigh},
                       {QStringLiteral("sharpEnable"), k.bSharpEnable}, {QStringLiteral("sharpThre"), k.dSharpThre}};   // 20261007 ZJH 全部键
}

// 20261007 ZJH 精定位配置 → JSON（只写这个工具类型用得到的段）
inline QJsonObject fineToJson(const BvFineConfig& f, int nToolType) {
    QJsonObject o;                                                                          // 20261007 ZJH 输出
    // 20261007 ZJH 找线
    if (fineLineCount(nToolType) > 0) {
        QJsonArray a;                                                                       // 20261007 ZJH 线数组
        for (const BvLineTool& l : f.vecLines) a.append(lineToJson(l, nToolType == kBvToolType103));   // 20261007 ZJH 逐条
        o.insert(QStringLiteral("lines"), a);                                               // 20261007 ZJH 写入
    }
    if (fineHasCircle(nToolType)) o.insert(QStringLiteral("circle"), circleToJson(f.circle));   // 20261007 ZJH 找圆
    // 20261007 ZJH 各工具自己的段
    if (nToolType == kBvToolType102) o.insert(QStringLiteral("lineAngleType"), f.nLineAngleType);
    if (nToolType == kBvToolType103) {   // 20261007 ZJH 103：夹角、灰度检测、预处理
        o.insert(QStringLiteral("corner"), QJsonObject{{QStringLiteral("angleCheck"), f.corner.bAngleCheck}, {QStringLiteral("angleReal"), f.corner.dAngleReal},   // 20261007 ZJH 夹角与返回角
                                                       {QStringLiteral("angleRange"), f.corner.dAngleRange}, {QStringLiteral("angleMode"), f.corner.nAngleMode},
                                                       {QStringLiteral("searchAngle"), f.corner.nSearchAngle}});   // 20261007 ZJH 夹角与返回角
        QJsonObject g = affineToJson(f.gray.rect);                                          // 20261007 ZJH 灰度框
        g.insert(QStringLiteral("enable"), f.gray.bEnable);                                 // 20261007 ZJH 灰度开关
        g.insert(QStringLiteral("meanRange"), f.gray.bMeanRange);                           // 20261007 ZJH 均值开关
        g.insert(QStringLiteral("minMean"), f.gray.dMinMean);                               // 20261007 ZJH 均值下限
        g.insert(QStringLiteral("maxMean"), f.gray.dMaxMean);                               // 20261007 ZJH 均值上限
        g.insert(QStringLiteral("stdRange"), f.gray.bStdRange);                             // 20261007 ZJH 标准差开关
        g.insert(QStringLiteral("minStd"), f.gray.dMinStd);                                 // 20261007 ZJH 标准差下限
        g.insert(QStringLiteral("maxStd"), f.gray.dMaxStd);                                 // 20261007 ZJH 标准差上限
        o.insert(QStringLiteral("gray"), g);                                                // 20261007 ZJH 灰度检测
        o.insert(QStringLiteral("filter"), QJsonObject{{QStringLiteral("enable"), f.filter.bEnable}, {QStringLiteral("mode"), f.filter.nMode},   // 20261007 ZJH 预处理滤波
                                                       {QStringLiteral("halfWidth"), f.filter.nHalfWidth}});   // 20261007 ZJH 预处理
    }
    if (nToolType == kBvToolType104) {   // 20261007 ZJH 104：输出模式、圆心偏移、半径检测
        const BvCircleOpt& c = f.circleOpt;                                                 // 20261007 ZJH 104 选项
        o.insert(QStringLiteral("circleResult"), c.nResult);                                // 20261007 ZJH 输出模式
        o.insert(QStringLiteral("centerOffset"), QJsonObject{{QStringLiteral("enable"), c.bOffset}, {QStringLiteral("coordMode"), c.nCoordMode},   // 20261007 ZJH 圆心偏移
                                                             {QStringLiteral("moveMode"), c.nMoveMode}, {QStringLiteral("lengthX"), c.dLengthX},
                                                             {QStringLiteral("lengthY"), c.dLengthY}, {QStringLiteral("radiusX"), c.dRadiusX},
                                                             {QStringLiteral("radiusY"), c.dRadiusY}, {QStringLiteral("angle"), c.dAngle},
                                                             {QStringLiteral("radius"), c.dRadius}});   // 20261007 ZJH 圆心偏移
        o.insert(QStringLiteral("radiusInspect"), QJsonObject{{QStringLiteral("enable"), c.bRadiusInspect}, {QStringLiteral("min"), c.dRadiusMin},   // 20261007 ZJH 半径检测
                                                              {QStringLiteral("max"), c.dRadiusMax}});   // 20261007 ZJH 半径检测
    }
    if (nToolType == kBvToolType105) {   // 20261007 ZJH 105：输出模式与检查工具
        o.insert(QStringLiteral("cornerResult"), f.nCornerResult);                          // 20261007 ZJH 输出模式
        o.insert(QStringLiteral("check"), checkToJson(f.check));                            // 20261007 ZJH 检查工具
    }
    return o;                                                                               // 20261007 ZJH 交回
}

// 20261007 ZJH 精定位配置 → 紧凑 JSON 文本（节点参数 fine 的值）
inline QString fineToText(const BvFineConfig& f, int nToolType) {
    return QString::fromUtf8(QJsonDocument(fineToJson(f, nToolType)).toJson(QJsonDocument::Compact));   // 20261007 ZJH 紧凑文本
}

// 20261007 ZJH 模板换上一份精定位配置：文本与解析结果一起写（两者始终同源）
inline void setFine(BvRoughTemplate* pT, const BvFineConfig& f) {
    pT->strFine = fineToText(f, pT->nToolType);                                             // 20261007 ZJH 文本
    pT->pFine = std::make_shared<const BvFineConfig>(f);                                    // 20261007 ZJH 解析结果
}

// 20261007 ZJH JSON 逐键读取器：缺键给缺省；类型不对记一条（带 fine.… 路径），读完一次性报全
class BvJsonIn {
public:
    QStringList lstErr;   // 20261007 ZJH 攒下的错误
    // 20261007 ZJH 浮点键
    double real(const QJsonObject& o, const char* szKey, double dDef, const QString& strPath) {
        const QJsonValue v = o.value(QLatin1String(szKey));                                  // 20261007 ZJH 取值
        if (v.isUndefined() || v.isNull()) return dDef;                                      // 20261007 ZJH 缺键：缺省
        // 20261007 ZJH 不是有限数
        if (!v.isDouble() || !std::isfinite(v.toDouble())) {
            lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1.%2 不是有限数值").arg(strPath, QLatin1String(szKey));   // 20261007 ZJH 类型不对：记错
            return dDef;                                                                     // 20261007 ZJH 记过错
        }
        return v.toDouble();                                                                 // 20261007 ZJH 交回
    }
    // 20261007 ZJH 整数键（JSON 数值且是整数值）
    int integer(const QJsonObject& o, const char* szKey, int nDef, const QString& strPath) {
        const QJsonValue v = o.value(QLatin1String(szKey));                                  // 20261007 ZJH 取值
        if (v.isUndefined() || v.isNull()) return nDef;                                      // 20261007 ZJH 缺键：缺省
        const double d = v.toDouble();                                                       // 20261007 ZJH 数值
        // 20261007 ZJH 不是整数值或超出 int（先在 double 上判范围，免得转换未定义）
        if (!v.isDouble() || !std::isfinite(d) || d != std::floor(d) || d > 2147483647.0 || d < -2147483648.0) {
            lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1.%2 不是整数").arg(strPath, QLatin1String(szKey));   // 20261007 ZJH 不是整数：记错
            return nDef;                                                                     // 20261007 ZJH 记过错
        }
        return static_cast<int>(d);                                                          // 20261007 ZJH 交回
    }
    // 20261007 ZJH 真假键（JSON 布尔，或数值 0 / 非 0）
    bool boolean(const QJsonObject& o, const char* szKey, bool bDef, const QString& strPath) {
        const QJsonValue v = o.value(QLatin1String(szKey));                                  // 20261007 ZJH 取值
        if (v.isUndefined() || v.isNull()) return bDef;                                      // 20261007 ZJH 缺键：缺省
        if (v.isBool()) return v.toBool();                                                   // 20261007 ZJH 布尔
        if (v.isDouble()) return v.toDouble() != 0.0;                                        // 20261007 ZJH 数值
        lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1.%2 不是真假值").arg(strPath, QLatin1String(szKey));   // 20261007 ZJH 不是真假值：记错
        return bDef;                                                                         // 20261007 ZJH 记过错
    }
    // 20261007 ZJH 子对象（缺 = 空对象，各键取缺省；不是对象记错）
    QJsonObject object(const QJsonObject& o, const char* szKey, const QString& strPath) {
        const QJsonValue v = o.value(QLatin1String(szKey));                                  // 20261007 ZJH 取值
        if (v.isUndefined() || v.isNull()) return QJsonObject();                             // 20261007 ZJH 缺：空
        if (!v.isObject()) lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1.%2 不是 JSON 对象").arg(strPath, QLatin1String(szKey));   // 20261007 ZJH 不是对象：记错
        return v.toObject();                                                                 // 20261007 ZJH 交回（不是对象时为空）
    }
    // 20261007 ZJH 逐卡尺掩模（缺 = 不改；元素是布尔或数值）
    void mask(const QJsonObject& o, const QString& strPath, QVector<bool>* pVec) {
        const QJsonValue v = o.value(QStringLiteral("mask"));                                // 20261007 ZJH 取值
        if (v.isUndefined() || v.isNull()) return;                                           // 20261007 ZJH 缺：不改
        // 20261007 ZJH 不是数组
        if (!v.isArray()) {
            lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1.mask 不是 JSON 数组").arg(strPath);   // 20261007 ZJH 不是数组：记错
            return;                                                                          // 20261007 ZJH 记过错
        }
        pVec->clear();                                                                       // 20261007 ZJH 重填
        for (const QJsonValue& e : v.toArray()) pVec->push_back(e.isBool() ? e.toBool() : e.toDouble() != 0.0);   // 20261007 ZJH 逐个
    }
    // 20261007 ZJH 仿射框（缺的键保留 *pR 原值）
    void affine(const QJsonObject& o, const QString& strPath, BvAffineRect* pR) {
        pR->dCenterX = real(o, "centerX", pR->dCenterX, strPath);                            // 20261007 ZJH 中心 x
        pR->dCenterY = real(o, "centerY", pR->dCenterY, strPath);                            // 20261007 ZJH 中心 y
        pR->dXLength = real(o, "xLength", pR->dXLength, strPath);                            // 20261007 ZJH x 全长
        pR->dYLength = real(o, "yLength", pR->dYLength, strPath);                            // 20261007 ZJH y 全长
        pR->dXRotation = real(o, "xRotation", pR->dXRotation, strPath);                      // 20261007 ZJH 旋转
        pR->dSkew = real(o, "skew", pR->dSkew, strPath);                                     // 20261007 ZJH 斜切
    }
};

// 20261007 ZJH 极性整数 → 枚举（越界的由 validateFine 报，这里先按不关心放着）
inline BvEdgePolarity polarityOf(int n) {
    if (n == 0) return BvEdgePolarity::DarkToLight;   // 20261007 ZJH 0 暗→亮
    if (n == 1) return BvEdgePolarity::LightToDark;   // 20261007 ZJH 1 亮→暗
    return BvEdgePolarity::DontCare;                  // 20261007 ZJH 2（及越界）不关心
}

// 20261007 ZJH 读一条找线（键缺的保留 *pL 原值 = 缺省）。nPolRaw 交回极性原值（越界检查用）
inline void lineFromJson(BvJsonIn& in, const QJsonObject& o, const QString& strPath, bool bWithJudge, BvLineTool* pL, int* pnPolRaw) {
    pL->nCaliperNum = in.integer(o, "caliperNum", pL->nCaliperNum, strPath);                 // 20261007 ZJH 卡尺数
    pL->dStartX = in.real(o, "startX", pL->dStartX, strPath);                                // 20261007 ZJH 起点 x
    pL->dStartY = in.real(o, "startY", pL->dStartY, strPath);                                // 20261007 ZJH 起点 y
    pL->dEndX = in.real(o, "endX", pL->dEndX, strPath);                                      // 20261007 ZJH 终点 x
    pL->dEndY = in.real(o, "endY", pL->dEndY, strPath);                                      // 20261007 ZJH 终点 y
    pL->dSearchLen = in.real(o, "searchLen", pL->dSearchLen, strPath);                       // 20261007 ZJH 搜索长
    pL->dProjectLen = in.real(o, "projectLen", pL->dProjectLen, strPath);                    // 20261007 ZJH 投影长
    pL->dSearchRotation = in.real(o, "searchRotation", pL->dSearchRotation, strPath);        // 20261007 ZJH 搜索方向
    pL->dContrast = in.real(o, "contrast", pL->dContrast, strPath);                          // 20261007 ZJH 对比度
    pL->nFilterHalfWidth = in.integer(o, "filterHalfWidth", pL->nFilterHalfWidth, strPath);  // 20261007 ZJH 半宽
    pL->nOutPointNum = in.integer(o, "outPointNum", pL->nOutPointNum, strPath);              // 20261007 ZJH 局外点
    *pnPolRaw = in.integer(o, "polarity", static_cast<int>(pL->polarity), strPath);          // 20261007 ZJH 极性原值
    pL->polarity = polarityOf(*pnPolRaw);                                                    // 20261007 ZJH 极性
    pL->bSortByScore = in.boolean(o, "sortByScore", pL->bSortByScore, strPath);              // 20261007 ZJH 按分数排序
    pL->bDualEdge = in.boolean(o, "dualEdge", pL->bDualEdge, strPath);                       // 20261007 ZJH 双边缘
    pL->nFitPointIndex = in.integer(o, "fitPointIndex", pL->nFitPointIndex, strPath);        // 20261007 ZJH 拟合点序号
    in.mask(o, strPath, &pL->vecMask);                                                       // 20261007 ZJH 掩模
    // 20261007 ZJH 103 的灰度管控
    if (bWithJudge) {
        const QString strJ = strPath + QStringLiteral(".judgeGray");                         // 20261007 ZJH 路径
        const QJsonObject j = in.object(o, "judgeGray", strPath);                            // 20261007 ZJH 子对象
        pL->judge.bEnable = in.boolean(j, "enable", pL->judge.bEnable, strJ);                // 20261007 ZJH 开关
        pL->judge.nLow = in.integer(j, "low", pL->judge.nLow, strJ);                         // 20261007 ZJH 下限
        pL->judge.nHigh = in.integer(j, "high", pL->judge.nHigh, strJ);                      // 20261007 ZJH 上限
        pL->judge.nStart = in.integer(j, "start", pL->judge.nStart, strJ);                   // 20261007 ZJH 起始
        pL->judge.nLength = in.integer(j, "length", pL->judge.nLength, strJ);                // 20261007 ZJH 跨度
    }
}

// 20261007 ZJH 精定位配置校验（JSON 与 Model.xml 两条路共用）：越界 / 组合不合法逐条记进 *pErrs。
// 范围取 BV 界面的意图值（06 §7.6：BV 的界面校验不生效，Quartz 真校验；导入越界旧值报出来、不静默改，F4 / X-80）。
// 例外：局外点个数大于「卡尺数 − 2」不拒（BV 意图 [0, n−2] 不生效），运行时最多剔到剩 2 点（找圆剩 3 点），导入时提示
inline void validateFine(const BvFineConfig& f, int nToolType, const QVector<int>& vecPolRaw, int nCirclePolRaw, QStringList* pErrs) {
    // 20261007 ZJH 范围检查小件：越界记一条
    auto fnRange = [pErrs](double dV, double dMin, double dMax, const QString& strKey) {
        if (!(dV >= dMin && dV <= dMax))   // 20261007 ZJH 越界才记
            *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数越界：%1 = %2，应在 [%3, %4]").arg(strKey).arg(dV).arg(dMin).arg(dMax);   // 20261007 ZJH 记一条越界
    };
    const int nLines = fineLineCount(nToolType);                                            // 20261007 ZJH 线数
    // 20261007 ZJH 线数对不上（JSON 里给错了条数）
    if (f.vecLines.size() != nLines) {
        *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数 fine.lines 应有 %1 条，给了 %2 条").arg(nLines).arg(f.vecLines.size());   // 20261007 ZJH 线数不对：记错
        return;                                                                             // 20261007 ZJH 不往下查
    }
    for (int i = 0; i < nLines; ++i) {   // 20261007 ZJH 逐条线查
        const BvLineTool& l = f.vecLines[i];                                                // 20261007 ZJH 一条线
        const QString strP = QStringLiteral("fine.lines[%1]").arg(i);                       // 20261007 ZJH 路径
        fnRange(l.nCaliperNum, 2, 1000, strP + QStringLiteral(".caliperNum"));              // 20261007 ZJH 卡尺数 [2,1000]（编辑框只在这个范围提交）
        fnRange(l.dSearchLen, 1.0, 100000.0, strP + QStringLiteral(".searchLen"));          // 20261007 ZJH 搜索长 ≥1
        fnRange(l.dProjectLen, 1.0, 100000.0, strP + QStringLiteral(".projectLen"));        // 20261007 ZJH 投影长 ≥1
        fnRange(l.dContrast, 0.0, 65535.0, strP + QStringLiteral(".contrast"));             // 20261007 ZJH 对比度 ≥0
        fnRange(l.nFilterHalfWidth, 1, 100, strP + QStringLiteral(".filterHalfWidth"));     // 20261007 ZJH 半宽 ≥1
        fnRange(l.nOutPointNum, 0, 100000, strP + QStringLiteral(".outPointNum"));          // 20261007 ZJH 局外点 ≥0
        fnRange(l.nFitPointIndex, 0, 1000, strP + QStringLiteral(".fitPointIndex"));        // 20261007 ZJH 拟合点序号 ≥0
        if (i < vecPolRaw.size()) fnRange(vecPolRaw[i], 0, 2, strP + QStringLiteral(".polarity"));   // 20261007 ZJH 极性 0..2
        // 20261007 ZJH 起止点重合：线方向无定义，卡尺没法布
        if (std::hypot(l.dEndX - l.dStartX, l.dEndY - l.dStartY) < 1e-6)
            *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数 %1：起点与终点重合").arg(strP);   // 20261007 ZJH 起止重合：记错
        // 20261007 ZJH 103 灰度管控：上下限 0..65535、下限不大于上限、跨度 ≥0
        if (nToolType == kBvToolType103 && l.judge.bEnable) {
            fnRange(l.judge.nLow, 0, 65535, strP + QStringLiteral(".judgeGray.low"));       // 20261007 ZJH 下限
            fnRange(l.judge.nHigh, l.judge.nLow, 65535, strP + QStringLiteral(".judgeGray.high"));   // 20261007 ZJH 上限 ≥ 下限
            fnRange(l.judge.nLength, 0, 100000, strP + QStringLiteral(".judgeGray.length"));  // 20261007 ZJH 跨度
        }
    }
    // 20261007 ZJH 找圆
    if (fineHasCircle(nToolType)) {
        const BvCircleTool& c = f.circle;                                                   // 20261007 ZJH 圆
        const QString strP = QStringLiteral("fine.circle");                                 // 20261007 ZJH 路径
        fnRange(c.nCaliperNum, 2, 1000, strP + QStringLiteral(".caliperNum"));              // 20261007 ZJH 卡尺数
        fnRange(c.dRadius, 1e-6, 1e7, strP + QStringLiteral(".radius"));                    // 20261007 ZJH 半径 >0
        fnRange(std::abs(c.dArcSpan), 1e-6, 2.0 * kBvPi + 1e-6, strP + QStringLiteral(".arcSpan"));   // 20261007 ZJH 张角 (0, 2π]
        fnRange(c.dSearchLen, 1.0, 100000.0, strP + QStringLiteral(".searchLen"));          // 20261007 ZJH 搜索长
        fnRange(c.dProjectLen, 1.0, 100000.0, strP + QStringLiteral(".projectLen"));        // 20261007 ZJH 投影长
        fnRange(c.dContrast, 0.0, 65535.0, strP + QStringLiteral(".contrast"));             // 20261007 ZJH 对比度
        fnRange(c.nFilterHalfWidth, 1, 100, strP + QStringLiteral(".filterHalfWidth"));     // 20261007 ZJH 半宽
        fnRange(c.nOutPointNum, 0, 100000, strP + QStringLiteral(".outPointNum"));          // 20261007 ZJH 局外点
        fnRange(nCirclePolRaw, 0, 2, strP + QStringLiteral(".polarity"));                   // 20261007 ZJH 极性
    }
    // 20261007 ZJH 各工具自己的段。P2-4a 评审 m6：口径统一为「功能开着才查范围」——开关关着的段 BV 运行时不用（同 105 检查工具、103 灰度管控），
    // 关着时的越界旧值照导、不拒；开着照样点名拒绝
    if (nToolType == kBvToolType102) fnRange(f.nLineAngleType, 0, 2, QStringLiteral("fine.lineAngleType"));   // 20261007 ZJH 102 角度类型 0..2
    if (nToolType == kBvToolType103) {   // 20261007 ZJH 103 自己的段
        fnRange(f.corner.nSearchAngle, 0, 2, QStringLiteral("fine.corner.searchAngle"));    // 20261007 ZJH 返回角来源 0..2（恒生效，恒查）
        // 20261007 ZJH 夹角检测开着才查修正模式与波动范围
        if (f.corner.bAngleCheck) {
            fnRange(f.corner.nAngleMode, 0, 2, QStringLiteral("fine.corner.angleMode"));    // 20261007 ZJH 夹角模式 0..2
            fnRange(f.corner.dAngleRange, 0.0, 360.0, QStringLiteral("fine.corner.angleRange"));   // 20261007 ZJH 波动范围 ≥0
        }
        // 20261007 ZJH 预处理开着才查方式与半宽
        if (f.filter.bEnable) {
            fnRange(f.filter.nMode, 0, 2, QStringLiteral("fine.filter.mode"));              // 20261007 ZJH 滤波方式 0..2
            fnRange(f.filter.nHalfWidth, 1, 49, QStringLiteral("fine.filter.halfWidth"));   // 20261007 ZJH 滤波半宽 1..49（界面限）
        }
        // 20261007 ZJH 灰度检测开着才查检测框
        if (f.gray.bEnable) {
            fnRange(f.gray.rect.dXLength, 1e-6, 1e7, QStringLiteral("fine.gray.xLength"));  // 20261007 ZJH 灰度框宽 >0
            fnRange(f.gray.rect.dYLength, 1e-6, 1e7, QStringLiteral("fine.gray.yLength"));  // 20261007 ZJH 灰度框高 >0
        }
    }
    if (nToolType == kBvToolType104) {   // 20261007 ZJH 104 自己的段
        fnRange(f.circleOpt.nResult, 0, 2, QStringLiteral("fine.circleResult"));            // 20261007 ZJH 输出模式 0..2（恒生效；BV 其它值推一个全 0 结果报成功，Quartz 拒，D-179）
        // 20261007 ZJH 圆心偏移开着才查坐标系与偏移方式
        if (f.circleOpt.bOffset) {
            fnRange(f.circleOpt.nCoordMode, 0, 1, QStringLiteral("fine.centerOffset.coordMode"));   // 20261007 ZJH 坐标系 0..1
            fnRange(f.circleOpt.nMoveMode, 0, 1, QStringLiteral("fine.centerOffset.moveMode"));     // 20261007 ZJH 偏移方式 0..1
        }
    }
    if (nToolType == kBvToolType105) {   // 20261007 ZJH 105 自己的段
        fnRange(f.nCornerResult, 0, 10, QStringLiteral("fine.cornerResult"));               // 20261007 ZJH 输出模式 0..10（≥11 BV 推全 0 结果报成功，Quartz 拒，D-179）
        const BvCheckTool& k = f.check;                                                     // 20261007 ZJH 检查工具
        // 20261007 ZJH 检查工具开着才查它的训练 / 搜索参数（关着时 BV 也不用）
        if (k.bEnable) {
            const QString strP = QStringLiteral("fine.check");                              // 20261007 ZJH 路径
            fnRange(static_cast<int>(k.mode), 0, 2, strP + QStringLiteral(".mode"));        // 20261007 ZJH 方式 0..2
            fnRange(k.nCoarseScale, 1, 6, strP + QStringLiteral(".coarseScale"));           // 20261007 ZJH 最粗层 1..6
            if (k.nAccuracy != 1 && k.nAccuracy != 2 && k.nAccuracy != 4)   // 20261007 ZJH 精度只认 1 / 2 / 4
                *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数越界：%1 = %2，应为 1 / 2 / 4").arg(strP + QStringLiteral(".accuracy")).arg(k.nAccuracy);   // 20261007 ZJH 精度越界：记错
            fnRange(k.dTrainAngleLow, -180.0, k.dTrainAngleHigh, strP + QStringLiteral(".trainAngleLow"));   // 20261007 ZJH 训练角下限 ≤ 上限
            fnRange(k.dTrainAngleHigh, -180.0, 180.0, strP + QStringLiteral(".trainAngleHigh"));            // 20261007 ZJH 训练角上限
            fnRange(k.nCycleNumber, 1, 8, strP + QStringLiteral(".cycleNumber"));           // 20261007 ZJH 周期 1..8
            fnRange(k.dGrau, 1.0, 19.0, strP + QStringLiteral(".grau"));                    // 20261007 ZJH 颗粒度 1..19
            fnRange(k.nNoiseThre, 1, 255, strP + QStringLiteral(".noiseThre"));             // 20261007 ZJH 噪声 1..255
            fnRange(k.nLengthThre, 0, 10000, strP + QStringLiteral(".lengthThre"));         // 20261007 ZJH 链长 ≥0
            fnRange(k.nSearchNum, 1, 1000, strP + QStringLiteral(".searchNum"));            // 20261007 ZJH 个数 ≥1
            fnRange(k.dAcceptScore, 0.0, 1.0, strP + QStringLiteral(".acceptScore"));       // 20261007 ZJH 相似度 0..1
            fnRange(k.dSearchAngleLow, -180.0, k.dSearchAngleHigh, strP + QStringLiteral(".searchAngleLow"));   // 20261007 ZJH 搜索角下限 ≤ 上限
            fnRange(k.dSearchAngleHigh, -180.0, 180.0, strP + QStringLiteral(".searchAngleHigh"));              // 20261007 ZJH 搜索角上限
            fnRange(k.dSizeLow, 0.8, k.dSizeHigh, strP + QStringLiteral(".sizeLow"));       // 20261007 ZJH 缩放下限 ≤ 上限
            fnRange(k.dSizeHigh, 0.8, 1.2, strP + QStringLiteral(".sizeHigh"));             // 20261007 ZJH 缩放上限
            fnRange(k.dSharpThre, 0.0, 1.0, strP + QStringLiteral(".sharpThre"));           // 20261007 ZJH 清晰度阈值 0..1
            // 20261007 ZJH 训练框至少 4×4（同主模板，HALCON 建不起更小的模板）
            if (k.mode == BvRoughMode::Region && (pixelize(k.patternRect).width() < 4 || pixelize(k.patternRect).height() < 4))
                *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数 %1.patternRect 太小：至少 4×4 像素").arg(strP);   // 20261007 ZJH 区域框太小：记错
            if (k.mode == BvRoughMode::Geometry && (k.quickRect.dXLength < 4.0 || k.quickRect.dYLength < 4.0))   // 20261007 ZJH 几何框太小
                *pErrs << QCoreApplication::translate("BvFineModel", "精定位参数 %1.quickRect 太小：至少 4×4 像素").arg(strP);   // 20261007 ZJH 几何框太小：记错
        }
    }
}

// 20261007 ZJH JSON → 精定位配置（缺键取缺省、校验不过点名拒绝）
inline bool fineFromJson(const QJsonObject& o, int nToolType, BvFineConfig* pOut, QString* pErr) {
    BvFineConfig f = defaultFine(nToolType);                                                // 20261007 ZJH 从缺省起
    BvJsonIn in;                                                                            // 20261007 ZJH 读取器
    QVector<int> vecPolRaw;                                                                 // 20261007 ZJH 各线极性原值
    for (const BvLineTool& l : f.vecLines) vecPolRaw.push_back(static_cast<int>(l.polarity));   // 20261007 ZJH 先按缺省
    const int nLines = fineLineCount(nToolType);                                            // 20261007 ZJH 线数
    // 20261007 ZJH 找线：有 lines 就逐条读（条数不对由校验报）
    if (nLines > 0 && o.contains(QStringLiteral("lines"))) {
        const QJsonValue v = o.value(QStringLiteral("lines"));                              // 20261007 ZJH 线数组
        if (!v.isArray()) {   // 20261007 ZJH lines 不是数组
            in.lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 fine.lines 不是 JSON 数组");   // 20261007 ZJH 记错
        } else {
            const QJsonArray a = v.toArray();                                               // 20261007 ZJH 数组
            f.vecLines.resize(a.size());                                                    // 20261007 ZJH 条数照给的
            vecPolRaw.resize(a.size());                                                     // 20261007 ZJH 同步
            for (int i = 0; i < a.size(); ++i) {   // 20261007 ZJH 逐条线读
                const QString strP = QStringLiteral("fine.lines[%1]").arg(i);               // 20261007 ZJH 路径
                // 20261007 ZJH 新增的条（缺省里没有的）先填第 i 条的新建缺省几何
                if (i >= nLines) f.vecLines[i] = BvLineTool();
                if (!a.at(i).isObject()) {   // 20261007 ZJH 这一项不是对象
                    in.lstErr << QCoreApplication::translate("BvFineModel", "精定位参数 %1 不是 JSON 对象").arg(strP);   // 20261007 ZJH 记错
                    continue;                                                               // 20261007 ZJH 下一条
                }
                lineFromJson(in, a.at(i).toObject(), strP, nToolType == kBvToolType103, &f.vecLines[i], &vecPolRaw[i]);   // 20261007 ZJH 读一条
            }
        }
    }
    int nCirclePol = static_cast<int>(f.circle.polarity);                                   // 20261007 ZJH 圆极性原值
    // 20261007 ZJH 找圆
    if (fineHasCircle(nToolType)) {
        const QString strP = QStringLiteral("fine.circle");                                 // 20261007 ZJH 路径
        const QJsonObject c = in.object(o, "circle", QStringLiteral("fine"));               // 20261007 ZJH 子对象
        BvCircleTool& t = f.circle;                                                         // 20261007 ZJH 圆
        t.nCaliperNum = in.integer(c, "caliperNum", t.nCaliperNum, strP);                   // 20261007 ZJH 卡尺数
        t.dCenterX = in.real(c, "centerX", t.dCenterX, strP);                               // 20261007 ZJH 圆心 x
        t.dCenterY = in.real(c, "centerY", t.dCenterY, strP);                               // 20261007 ZJH 圆心 y
        t.dRadius = in.real(c, "radius", t.dRadius, strP);                                  // 20261007 ZJH 半径
        t.dArcStart = in.real(c, "arcStart", t.dArcStart, strP);                            // 20261007 ZJH 起始角
        t.dArcSpan = in.real(c, "arcSpan", t.dArcSpan, strP);                               // 20261007 ZJH 张角
        t.dSearchLen = in.real(c, "searchLen", t.dSearchLen, strP);                         // 20261007 ZJH 搜索长
        t.dProjectLen = in.real(c, "projectLen", t.dProjectLen, strP);                      // 20261007 ZJH 投影长
        t.bOutward = in.boolean(c, "outward", t.bOutward, strP);                            // 20261007 ZJH 离心
        t.dContrast = in.real(c, "contrast", t.dContrast, strP);                            // 20261007 ZJH 对比度
        t.nFilterHalfWidth = in.integer(c, "filterHalfWidth", t.nFilterHalfWidth, strP);    // 20261007 ZJH 半宽
        t.nOutPointNum = in.integer(c, "outPointNum", t.nOutPointNum, strP);                // 20261007 ZJH 局外点
        nCirclePol = in.integer(c, "polarity", nCirclePol, strP);                           // 20261007 ZJH 极性原值
        t.polarity = polarityOf(nCirclePol);                                                // 20261007 ZJH 极性
        t.bSortByScore = in.boolean(c, "sortByScore", t.bSortByScore, strP);                // 20261007 ZJH 按分数排序
        t.bDualEdge = in.boolean(c, "dualEdge", t.bDualEdge, strP);                         // 20261007 ZJH 双边缘
        in.mask(c, strP, &t.vecMask);                                                       // 20261007 ZJH 掩模
    }
    // 20261007 ZJH 102
    if (nToolType == kBvToolType102) f.nLineAngleType = in.integer(o, "lineAngleType", f.nLineAngleType, QStringLiteral("fine"));
    // 20261007 ZJH 103
    if (nToolType == kBvToolType103) {
        const QJsonObject c = in.object(o, "corner", QStringLiteral("fine"));               // 20261007 ZJH 夹角
        const QString strC = QStringLiteral("fine.corner");                                 // 20261007 ZJH 路径
        f.corner.bAngleCheck = in.boolean(c, "angleCheck", f.corner.bAngleCheck, strC);     // 20261007 ZJH 开关
        f.corner.dAngleReal = in.real(c, "angleReal", f.corner.dAngleReal, strC);           // 20261007 ZJH 真值
        f.corner.dAngleRange = in.real(c, "angleRange", f.corner.dAngleRange, strC);        // 20261007 ZJH 范围
        f.corner.nAngleMode = in.integer(c, "angleMode", f.corner.nAngleMode, strC);        // 20261007 ZJH 模式
        f.corner.nSearchAngle = in.integer(c, "searchAngle", f.corner.nSearchAngle, strC);  // 20261007 ZJH 返回角来源
        const QJsonObject g = in.object(o, "gray", QStringLiteral("fine"));                 // 20261007 ZJH 灰度
        const QString strG = QStringLiteral("fine.gray");                                   // 20261007 ZJH 路径
        f.gray.bEnable = in.boolean(g, "enable", f.gray.bEnable, strG);                     // 20261007 ZJH 开关
        in.affine(g, strG, &f.gray.rect);                                                   // 20261007 ZJH 检测框
        f.gray.bMeanRange = in.boolean(g, "meanRange", f.gray.bMeanRange, strG);            // 20261007 ZJH 均值开关
        f.gray.dMinMean = in.real(g, "minMean", f.gray.dMinMean, strG);                     // 20261007 ZJH 均值下限
        f.gray.dMaxMean = in.real(g, "maxMean", f.gray.dMaxMean, strG);                     // 20261007 ZJH 均值上限
        f.gray.bStdRange = in.boolean(g, "stdRange", f.gray.bStdRange, strG);               // 20261007 ZJH 标准差开关
        f.gray.dMinStd = in.real(g, "minStd", f.gray.dMinStd, strG);                        // 20261007 ZJH 标准差下限
        f.gray.dMaxStd = in.real(g, "maxStd", f.gray.dMaxStd, strG);                        // 20261007 ZJH 标准差上限
        const QJsonObject fl = in.object(o, "filter", QStringLiteral("fine"));              // 20261007 ZJH 预处理
        const QString strF = QStringLiteral("fine.filter");                                 // 20261007 ZJH 路径
        f.filter.bEnable = in.boolean(fl, "enable", f.filter.bEnable, strF);                // 20261007 ZJH 开关
        f.filter.nMode = in.integer(fl, "mode", f.filter.nMode, strF);                      // 20261007 ZJH 方式
        f.filter.nHalfWidth = in.integer(fl, "halfWidth", f.filter.nHalfWidth, strF);       // 20261007 ZJH 半宽
    }
    // 20261007 ZJH 104
    if (nToolType == kBvToolType104) {
        BvCircleOpt& c = f.circleOpt;                                                       // 20261007 ZJH 选项
        c.nResult = in.integer(o, "circleResult", c.nResult, QStringLiteral("fine"));       // 20261007 ZJH 输出模式
        const QJsonObject off = in.object(o, "centerOffset", QStringLiteral("fine"));       // 20261007 ZJH 偏移
        const QString strO = QStringLiteral("fine.centerOffset");                           // 20261007 ZJH 路径
        c.bOffset = in.boolean(off, "enable", c.bOffset, strO);                             // 20261007 ZJH 开关
        c.nCoordMode = in.integer(off, "coordMode", c.nCoordMode, strO);                    // 20261007 ZJH 坐标系
        c.nMoveMode = in.integer(off, "moveMode", c.nMoveMode, strO);                       // 20261007 ZJH 偏移方式
        c.dLengthX = in.real(off, "lengthX", c.dLengthX, strO);                             // 20261007 ZJH 像素偏移 x
        c.dLengthY = in.real(off, "lengthY", c.dLengthY, strO);                             // 20261007 ZJH 像素偏移 y
        c.dRadiusX = in.real(off, "radiusX", c.dRadiusX, strO);                             // 20261007 ZJH 半径倍 x
        c.dRadiusY = in.real(off, "radiusY", c.dRadiusY, strO);                             // 20261007 ZJH 半径倍 y
        c.dAngle = in.real(off, "angle", c.dAngle, strO);                                   // 20261007 ZJH 极坐标角
        c.dRadius = in.real(off, "radius", c.dRadius, strO);                                // 20261007 ZJH 极坐标半径倍
        const QJsonObject ri = in.object(o, "radiusInspect", QStringLiteral("fine"));       // 20261007 ZJH 半径检测
        const QString strR = QStringLiteral("fine.radiusInspect");                          // 20261007 ZJH 路径
        c.bRadiusInspect = in.boolean(ri, "enable", c.bRadiusInspect, strR);                // 20261007 ZJH 开关
        c.dRadiusMin = in.real(ri, "min", c.dRadiusMin, strR);                              // 20261007 ZJH 下限
        c.dRadiusMax = in.real(ri, "max", c.dRadiusMax, strR);                              // 20261007 ZJH 上限
    }
    // 20261007 ZJH 105
    if (nToolType == kBvToolType105) {
        f.nCornerResult = in.integer(o, "cornerResult", f.nCornerResult, QStringLiteral("fine"));   // 20261007 ZJH 输出模式
        const QJsonObject k = in.object(o, "check", QStringLiteral("fine"));                // 20261007 ZJH 检查工具
        const QString strK = QStringLiteral("fine.check");                                  // 20261007 ZJH 路径
        BvCheckTool& c = f.check;                                                           // 20261007 ZJH 检查工具
        c.bEnable = in.boolean(k, "enable", c.bEnable, strK);                               // 20261007 ZJH 开关
        const int nMode = in.integer(k, "mode", static_cast<int>(c.mode), strK);            // 20261007 ZJH 方式原值
        c.mode = (nMode == 0) ? BvRoughMode::Geometry : (nMode == 1) ? BvRoughMode::Region : BvRoughMode::Fixed;   // 20261007 ZJH 越界按「无」
        // 20261007 ZJH 方式越界：校验时点名（开着才报）
        if (c.bEnable && (nMode < 0 || nMode > 2))
            in.lstErr << QCoreApplication::translate("BvFineModel", "精定位参数越界：%1 = %2，应在 [0, 2]").arg(strK + QStringLiteral(".mode")).arg(nMode);   // 20261007 ZJH 检查方式越界：记错
        const QJsonObject pr = in.object(k, "patternRect", strK);                           // 20261007 ZJH 区域框
        const QString strPr = strK + QStringLiteral(".patternRect");                        // 20261007 ZJH 路径
        c.patternRect.dX = in.real(pr, "x", c.patternRect.dX, strPr);                       // 20261007 ZJH 左
        c.patternRect.dY = in.real(pr, "y", c.patternRect.dY, strPr);                       // 20261007 ZJH 上
        c.patternRect.dW = in.real(pr, "w", c.patternRect.dW, strPr);                       // 20261007 ZJH 宽
        c.patternRect.dH = in.real(pr, "h", c.patternRect.dH, strPr);                       // 20261007 ZJH 高
        in.affine(in.object(k, "quickRect", strK), strK + QStringLiteral(".quickRect"), &c.quickRect);   // 20261007 ZJH 几何框
        c.dModelX = in.real(k, "modelX", c.dModelX, strK);                                  // 20261007 ZJH 参考点 x
        c.dModelY = in.real(k, "modelY", c.dModelY, strK);                                  // 20261007 ZJH 参考点 y
        c.nCoarseScale = in.integer(k, "coarseScale", c.nCoarseScale, strK);                // 20261007 ZJH 最粗层
        c.nAccuracy = in.integer(k, "accuracy", c.nAccuracy, strK);                         // 20261007 ZJH 精度
        c.dTrainAngleLow = in.real(k, "trainAngleLow", c.dTrainAngleLow, strK);             // 20261007 ZJH 训练角下限
        c.dTrainAngleHigh = in.real(k, "trainAngleHigh", c.dTrainAngleHigh, strK);          // 20261007 ZJH 训练角上限
        c.nCycleNumber = in.integer(k, "cycleNumber", c.nCycleNumber, strK);                // 20261007 ZJH 周期
        c.dGrau = in.real(k, "grau", c.dGrau, strK);                                        // 20261007 ZJH 颗粒度
        c.nNoiseThre = in.integer(k, "noiseThre", c.nNoiseThre, strK);                      // 20261007 ZJH 噪声
        c.nLengthThre = in.integer(k, "lengthThre", c.nLengthThre, strK);                   // 20261007 ZJH 链长
        c.nSearchNum = in.integer(k, "searchNum", c.nSearchNum, strK);                      // 20261007 ZJH 个数
        c.dAcceptScore = in.real(k, "acceptScore", c.dAcceptScore, strK);                   // 20261007 ZJH 相似度
        c.dSearchAngleLow = in.real(k, "searchAngleLow", c.dSearchAngleLow, strK);          // 20261007 ZJH 搜索角下限
        c.dSearchAngleHigh = in.real(k, "searchAngleHigh", c.dSearchAngleHigh, strK);       // 20261007 ZJH 搜索角上限
        c.dSizeLow = in.real(k, "sizeLow", c.dSizeLow, strK);                               // 20261007 ZJH 缩放下限
        c.dSizeHigh = in.real(k, "sizeHigh", c.dSizeHigh, strK);                            // 20261007 ZJH 缩放上限
        c.bSharpEnable = in.boolean(k, "sharpEnable", c.bSharpEnable, strK);                // 20261007 ZJH 清晰度开关
        c.dSharpThre = in.real(k, "sharpThre", c.dSharpThre, strK);                         // 20261007 ZJH 清晰度阈值
    }
    // 20261007 ZJH 类型错误先报（越界检查建立在读对了的值上）
    if (in.lstErr.isEmpty()) validateFine(f, nToolType, vecPolRaw, nCirclePol, &in.lstErr);
    // 20261007 ZJH 有任何一条：一次全部报出
    if (!in.lstErr.isEmpty()) {
        if (pErr) *pErr = in.lstErr.join(QCoreApplication::translate("BvFineModel", "；"));   // 20261007 ZJH 有错：拼起来交出
        return false;                                                                       // 20261007 ZJH 拒绝
    }
    *pOut = f;                                                                              // 20261007 ZJH 交出
    return true;                                                                            // 20261007 ZJH 成功
}

// 20261007 ZJH BvRoughModel.h 里声明过的：精定位文本 → 解析校验过的配置
inline bool parseFineText(int nToolType, const QString& strText, std::shared_ptr<const BvFineConfig>* pOut, QString* pErr) {
    // 20261007 ZJH 101（及其它没有精定位段的类型）：不看文本
    if (!isFineToolType(nToolType)) {
        pOut->reset();                                                                      // 20261007 ZJH 空指针
        return true;                                                                        // 20261007 ZJH 成功
    }
    QJsonObject o;                                                                          // 20261007 ZJH 文本的 JSON（空文本 = 空对象 = 全缺省）
    const QString strT = strText.trimmed();                                                 // 20261007 ZJH 去空白
    if (!strT.isEmpty()) {   // 20261007 ZJH 非空才解析
        QJsonParseError jerr;                                                               // 20261007 ZJH 语法错误
        const QJsonDocument doc = QJsonDocument::fromJson(strT.toUtf8(), &jerr);            // 20261007 ZJH 解析
        // 20261007 ZJH 必须是对象
        if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (pErr) *pErr = QCoreApplication::translate("BvFineModel", "精定位参数 fine 不是 JSON 对象：%1").arg(jerr.errorString());   // 20261007 ZJH 不是 JSON 对象：交出原因
            return false;                                                                   // 20261007 ZJH 拒绝
        }
        o = doc.object();                                                                   // 20261007 ZJH 对象
    }
    BvFineConfig f;                                                                         // 20261007 ZJH 结果
    if (!fineFromJson(o, nToolType, &f, pErr)) return false;                                // 20261007 ZJH 逐项校验
    *pOut = std::make_shared<const BvFineConfig>(f);                                        // 20261007 ZJH 交出（随模板共享，只读）
    return true;                                                                            // 20261007 ZJH 成功
}

// ============================================================================
// 20261007 ZJH 三、辅助点能力（06 §8、§3.1–3.5 的 Aux 列；对位装配期与运行期按它放行 / 拒绝，P1-收尾 B3、D-058）
// ============================================================================

// 20261007 ZJH 这个模板的结果实际带哪些辅助点（第 k 位 = aux k）：
//   101：aux0（第二参考点；开关关时 BV 也给 0——沿用 D-058 的口径，节点「声明」了 aux0。20261007 ZJH P2-4a 评审 m5：这是装配期口径；
//        运行期节点的 auxMask 按开关给，关着报 0，端口据此拒，R-111）；
//   102 / 103：aux0 | aux1（线首末点 / 两条线的中点）；
//   104：模式 1 / 2 有 aux0（直径另一端），模式 0 没有；
//   105：模式 0 有 aux0（P2），模式 1 有 aux0..aux3（四角），其余没有；
//   302：aux0 | aux1，几何粗定位时另有 aux2（圆心）——区域 / 无粗定位版 BV 不写 aux2（X-72【兼】），修正开关 fix302Aux2 打开时都写
inline int auxCapabilityOf(int nToolType, BvRoughMode mode, const BvFineConfig& f, bool bFix302Aux2) {
    switch (nToolType) {   // 20261007 ZJH 按工具类型给能力
    case kBvToolType101: return 0x1;                                                        // 20261007 ZJH 101：aux0
    case kBvToolType102:   // 20261007 ZJH 102 与 103 同
    case kBvToolType103: return 0x3;                                                        // 20261007 ZJH 102 / 103：aux0 | aux1
    case kBvToolType104: return (f.circleOpt.nResult == 1 || f.circleOpt.nResult == 2) ? 0x1 : 0x0;   // 20261007 ZJH 104：直径模式才有 aux0
    case kBvToolType105: return f.nCornerResult == 0 ? 0x1 : (f.nCornerResult == 1 ? 0xF : 0x0);      // 20261007 ZJH 105：模式 0 / 1
    case kBvToolType302: return 0x3 | ((mode == BvRoughMode::Geometry || bFix302Aux2) ? 0x4 : 0x0);   // 20261007 ZJH 302：+ 圆心
    default: break;                                                                         // 20261007 ZJH 整数开关：其余走下面
    }
    return 0x0;                                                                             // 20261007 ZJH 不认识：没有
}

// 20261007 ZJH 工具类型的显示名（进装配期报错与导入报告）
inline QString toolTypeDisplay(int nToolType) {
    switch (nToolType) {   // 20261007 ZJH 按工具类型给显示名
    case kBvToolType101: return QCoreApplication::translate("BvFineModel", "101 基础粗定位");         // 20261007 ZJH 101
    case kBvToolType102: return QCoreApplication::translate("BvFineModel", "102 基础线定位");         // 20261007 ZJH 102
    case kBvToolType103: return QCoreApplication::translate("BvFineModel", "103 基础角定位");         // 20261007 ZJH 103
    case kBvToolType104: return QCoreApplication::translate("BvFineModel", "104 基础圆定位");         // 20261007 ZJH 104
    case kBvToolType105: return QCoreApplication::translate("BvFineModel", "105 基础矩形定位");       // 20261007 ZJH 105
    case kBvToolType302: return QCoreApplication::translate("BvFineModel", "302 基础角圆组合定位");   // 20261007 ZJH 302
    default: break;                                                                         // 20261007 ZJH 整数开关
    }
    return QString::number(nToolType);                                                      // 20261007 ZJH 其余：只给数字
}

// 20261007 ZJH 一个模板参数对象（顶层参数 / 品种模板的一项 / 候补的一项）的工具类型、粗定位方式、精定位配置 → 能出的辅助点。
// 读不出（参数写坏了）按 0（节点自己会拒收这份参数、工位装不起来，这里不重复报）
inline int auxCapabilityOfTemplateMap(const QVariantMap& m, bool bFix302Aux2, int* pToolType) {
    int nType = kBvToolType101;                                                             // 20261007 ZJH 缺键按 101（P2-4a 之前的参数）
    const QString strType = m.value(QStringLiteral("toolType")).toString().trimmed();       // 20261007 ZJH 原文
    if (!strType.isEmpty() && !toolTypeFromText(strType, &nType)) { *pToolType = -1; return 0; }   // 20261007 ZJH 认不出
    *pToolType = nType;                                                                     // 20261007 ZJH 交出类型
    BvRoughMode mode = BvRoughMode::Region;                                                 // 20261007 ZJH 缺键按区域（参数缺省）
    const QString strMode = m.value(QStringLiteral("mode")).toString();                     // 20261007 ZJH 方式原文
    if (!strMode.isEmpty() && !modeFromText(strMode, &mode)) return 0;                      // 20261007 ZJH 认不出
    std::shared_ptr<const BvFineConfig> pF;                                                 // 20261007 ZJH 精定位配置
    QString strErr;                                                                         // 20261007 ZJH 不用
    if (!parseFineText(nType, m.value(QStringLiteral("fine")).toString(), &pF, &strErr)) return 0;   // 20261007 ZJH 写坏了
    BvRoughTemplate t;                                                                      // 20261007 ZJH 借 fineOf 取缺省
    t.nToolType = nType;                                                                    // 20261007 ZJH 类型
    t.pFine = pF;                                                                           // 20261007 ZJH 配置
    return auxCapabilityOf(nType, mode, fineOf(t), bFix302Aux2);                            // 20261007 ZJH 能力
}

// 20261007 ZJH P2-4a 评审 M1：一个模板参数对象是不是「占位」——训练图为空（导入时模板 0 不可用而候补可用补的占位 101、
// 或画布上还没取图的模板）。它永远训不成、搜不成功（运行时报未训练），不可能是「成功的那个」，不进交集
inline bool isPlaceholderTemplateMap(const QVariantMap& m) {
    return m.value(QStringLiteral("refImage")).toString().trimmed().isEmpty();             // 20261007 ZJH 没有训练图 = 占位
}

// 20261007 ZJH BV 粗定位节点在品种 nProduct 下能稳定给出的辅助点：该侧**实际可能被试到**的模板的交集（候补循环里谁都可能是成功的那个）。
// 20261007 ZJH P2-4a 评审 M1 订正 R-110：原来取「模板 0 + 全部已配置候补」，误拒 BV 能跑的配置——引擎只在品种开了候补时试候补、
// 有效位假的候补跳过（AlignEngine::searchWithRule / searchOnce），导入又把 M0..M4 全装进节点、不看开关；M0 不可用只有候补可用时
// 导入补的占位模板 0（101、无训练图）永远不会成功，却把能力拉成 aux0。现在只算：
//   · 模板 0，训练图为空的占位除外；
//   · nCandTryMask 置位（位 j = 候补 j，= 品种该侧开了候补且候补 j 有效，align::alignCandidateTryMask）且已配置、非占位的候补 j。
// 返回假 = 不知道、不拦（运行期端口按 auxMask 兜底 3003）：节点参数 products 非空且没有这个品种（拍照时节点报未训练——BV 同样无效，D-103），
// 或者上面一个模板都不剩。pDesc 交回参与交集的各模板的工具类型（点名用）
inline bool auxCapabilityOfNodeParams(const QVariantMap& params, int nProduct, int nCandTryMask, int* pMask, QString* pDesc) {
    const bool bFix302 = params.value(QStringLiteral("fix302Aux2")).toBool();               // 20261007 ZJH 302 的 aux2 修正开关（节点级）
    QVector<QVariantMap> vecTpl;                                                            // 20261007 ZJH 要看的模板
    QVector<int> vecSlot;                                                                   // 20261007 ZJH 它们的模板号
    const QString strProducts = params.value(QStringLiteral("products")).toString().trimmed();   // 20261007 ZJH 品种模板
    QJsonArray arrCand;                                                                     // 20261007 ZJH 候补 1..4
    if (!strProducts.isEmpty()) {   // 20261007 ZJH 有品种模板：只看这个品种的那一套
        const QJsonDocument doc = QJsonDocument::fromJson(strProducts.toUtf8());            // 20261007 ZJH 解析
        // 20261007 ZJH 写坏了：按什么都出不了（节点会拒收，工位装不起来）
        if (!doc.isObject()) { *pMask = 0; if (pDesc) pDesc->clear(); return true; }
        const QJsonValue v = doc.object().value(QString::number(nProduct));                 // 20261007 ZJH 这个品种
        if (!v.isObject()) return false;                                                    // 20261007 ZJH 没有：不知道
        QJsonObject o = v.toObject();                                                       // 20261007 ZJH 模板 0 + candidates
        arrCand = o.take(QStringLiteral("candidates")).toArray();                           // 20261007 ZJH 候补
        vecTpl << o.toVariantMap();                                                         // 20261007 ZJH 模板 0
    } else {
        vecTpl << params;                                                                   // 20261007 ZJH 不分品种：顶层模板 0
        arrCand = QJsonDocument::fromJson(params.value(QStringLiteral("candidates")).toString().trimmed().toUtf8()).array();   // 20261007 ZJH 候补
    }
    vecSlot << 0;                                                                           // 20261007 ZJH 模板 0
    // 20261007 ZJH 已配置的候补（第 k 项是候补 k+1，null = 没配置）；评审 M1：只收引擎可能试到的（品种开了候补且有效位真）
    for (int k = 0; k < arrCand.size() && k + 1 < kBvCandidateCount; ++k) {
        if (!arrCand.at(k).isObject()) continue;                                            // 20261007 ZJH 没配置
        if ((nCandTryMask & (1 << (k + 1))) == 0) continue;                                 // 20261007 ZJH 评审 M1：引擎不会试它（候补关着或无效）
        vecTpl << arrCand.at(k).toObject().toVariantMap();                                  // 20261007 ZJH 收下
        vecSlot << k + 1;                                                                   // 20261007 ZJH 候补号
    }
    int nMask = 0xF;                                                                        // 20261007 ZJH 交集起点
    int nCounted = 0;                                                                       // 20261007 ZJH 评审 M1：真正进了交集的模板数
    QStringList lstDesc;                                                                    // 20261007 ZJH 点名
    for (int i = 0; i < vecTpl.size(); ++i) {   // 20261007 ZJH 逐个模板取能力并求交集
        // 20261007 ZJH 评审 M1：占位模板（训练图为空）永远不会成功，不进交集
        if (isPlaceholderTemplateMap(vecTpl[i])) {
            continue;   // 20261007 ZJH 跳过
        }
        int nType = -1;                                                                     // 20261007 ZJH 工具类型
        nMask &= auxCapabilityOfTemplateMap(vecTpl[i], bFix302, &nType);                    // 20261007 ZJH 交集
        ++nCounted;                                                                         // 20261007 ZJH 计数
        lstDesc << QCoreApplication::translate("BvFineModel", "模板 %1：%2").arg(vecSlot[i]).arg(nType < 0 ? QStringLiteral("?") : toolTypeDisplay(nType));   // 20261007 ZJH 点名这个模板的工具类型
    }
    if (pDesc) *pDesc = lstDesc.join(QCoreApplication::translate("BvFineModel", "；"));   // 20261007 ZJH 交出说明
    // 20261007 ZJH 评审 M1：一个能成功的模板都没有（模板 0 是占位、候补都试不到）——不知道，不拦（这个位置拍照时报未训练，运行期 auxMask 兜底）
    if (nCounted == 0) {
        *pMask = 0;                                                                         // 20261007 ZJH 无从谈起
        return false;                                                                       // 20261007 ZJH 不知道
    }
    *pMask = nMask;                                                                         // 20261007 ZJH 交出能力
    return true;                                                                            // 20261007 ZJH 知道
}

// ============================================================================
// 20261007 ZJH 四、错误号文本（各工具自己一张表，与 101 的不同：101 是「几何工具定位失败」，这几个是「几何定位失败」）
// ============================================================================

// 20261007 ZJH 102 / 103 / 104 / 105 / 302 的说明文字（BV 语言 1 的中文原文；英文界面经 quartz_en.ts 给语言 0 的英文原文）。
// 103 的 −22 在 BV 里缺 break 会拼上 −23 的文字（X-83 同类），Quartz 只给它自己的（Quartz 也不产生 −22）。未知码拼一个空格
inline QString fineErrorTextOf(int nToolType, int nErr) {
    switch (nErr) {   // 20261007 ZJH 各工具共用的码先查
    case -1:  return QCoreApplication::translate("BvFineModel", "几何定位失败");       // 20261007 ZJH −1
    case -2:  return QCoreApplication::translate("BvFineModel", "几何训练未成功");     // 20261007 ZJH −2
    case -11: return QCoreApplication::translate("BvFineModel", "区域定位失败");       // 20261007 ZJH −11
    case -12: return QCoreApplication::translate("BvFineModel", "区域训练未成功");     // 20261007 ZJH −12
    case -21: return QCoreApplication::translate("BvFineModel", "粗定位训练未成功");   // 20261007 ZJH −21
    case -35: return QCoreApplication::translate("BvFineModel", "求交点失败");         // 20261007 ZJH −35
    case -36: return QCoreApplication::translate("BvFineModel", "找线训练未成功");     // 20261007 ZJH −36（104 的文案也是「找线」，BV 原样）
    default: break;                                                                    // 20261007 ZJH 整数开关：其余按工具分
    }
    // 20261007 ZJH −31…−34：104 是找圆、其余是找线
    if (nErr <= -31 && nErr >= -34) {
        return nToolType == kBvToolType104 ? QCoreApplication::translate("BvFineModel", "找圆%1失败").arg(-30 - nErr)   // 20261007 ZJH 104 是找圆、其余是找线
                                           : QCoreApplication::translate("BvFineModel", "找线%1失败").arg(-30 - nErr);
    }
    // 20261007 ZJH −38：102 / 103 / 302 的表里有
    if (nErr == -38 && (nToolType == kBvToolType102 || nToolType == kBvToolType103 || nToolType == kBvToolType302))
        return QCoreApplication::translate("BvFineModel", "两条线夹角超限");   // 20261007 ZJH −38 夹角超限
    // 20261007 ZJH 103 灰度检测
    if (nToolType == kBvToolType103) {
        if (nErr == -22) return QCoreApplication::translate("BvFineModel", "检测工具训练未成功");   // 20261007 ZJH −22
        if (nErr == -23) return QCoreApplication::translate("BvFineModel", "直方图计算失败");       // 20261007 ZJH −23
        if (nErr == -24) return QCoreApplication::translate("BvFineModel", "亮度范围超限");         // 20261007 ZJH −24
        if (nErr == -25) return QCoreApplication::translate("BvFineModel", "均匀度范围超限");       // 20261007 ZJH −25
        if (nErr == -26) return QCoreApplication::translate("BvFineModel", "其它错误");             // 20261007 ZJH −26
    }
    // 20261007 ZJH 105 检查工具
    if (nToolType == kBvToolType105) {
        if (nErr == -41) return QCoreApplication::translate("BvFineModel", "几何检查定位失败");     // 20261007 ZJH −41
        if (nErr == -42) return QCoreApplication::translate("BvFineModel", "几何检查训练未成功");   // 20261007 ZJH −42
        if (nErr == -51) return QCoreApplication::translate("BvFineModel", "区域检查定位失败");     // 20261007 ZJH −51
        if (nErr == -52) return QCoreApplication::translate("BvFineModel", "区域检查训练未成功");   // 20261007 ZJH −52
    }
    // 20261007 ZJH 302 找圆
    if (nToolType == kBvToolType302) {
        if (nErr <= -41 && nErr >= -44) return QCoreApplication::translate("BvFineModel", "找圆%1失败").arg(-40 - nErr);   // 20261007 ZJH −41…−44
        if (nErr == -46) return QCoreApplication::translate("BvFineModel", "找圆训练未成功");       // 20261007 ZJH −46
    }
    return QStringLiteral(" ");   // 20261007 ZJH 未知码（含 0）拼空格，与 BV 相同
}

// 20261007 ZJH 按工具类型的 GetResultErrInfo()：101 用它自己的表，其余用上面那张
inline QString errorInfoOfTool(int nToolType, int nErr) {
    if (!isFineToolType(nToolType)) return errorInfoOf(nErr);                               // 20261007 ZJH 101
    return QStringLiteral("Err:%1").arg(nErr) + fineErrorTextOf(nToolType, nErr);           // 20261007 ZJH 前缀 + 说明
}

// ============================================================================
// 20261007 ZJH 五、运行态几何：随动后的找线 / 找圆规格、105 检查窗口、仿射框角点
// ============================================================================

// 20261007 ZJH QPointF ↔ 卡尺内核的点
inline BvPt toBvPt(const QPointF& p) { return BvPt{p.x(), p.y()}; }
inline QPointF toQPoint(const BvPt& p) { return QPointF(p.dX, p.dY); }

// 20261007 ZJH 取边参数（线 / 圆通用）
inline BvEdgeParams edgeParamsOf(double dContrast, int nHalfWidth, BvEdgePolarity pol, bool bDual, bool bSort, int nFitIndex, const BvJudgeGray& judge) {
    BvEdgeParams e;                     // 20261007 ZJH 输出
    e.dContrast = dContrast;            // 20261007 ZJH 对比度
    e.nHalfWidth = nHalfWidth;          // 20261007 ZJH 半宽
    e.polarity = pol;                   // 20261007 ZJH 极性
    e.bDualEdge = bDual;                // 20261007 ZJH 双边缘
    e.bSortByScore = bSort;             // 20261007 ZJH 排序
    e.nFitIndex = nFitIndex;            // 20261007 ZJH 拟合点序号
    e.judge = judge;                    // 20261007 ZJH 灰度管控
    return e;                           // 20261007 ZJH 交回
}

// 20261007 ZJH 找线工具随粗定位刚体搬到当前图（06 §1.9：起止点各自 x' = P + R(θ)(x − O)，卡尺数 / 长度 / 搜索方向不变，不乘尺度）。
// bJudge：103 才带灰度管控
inline BvLineSpec followedLineSpec(const BvLineTool& l, const QPointF& ptP, double dThetaDeg, const QPointF& ptO, bool bJudge) {
    BvLineSpec s;                                                                           // 20261007 ZJH 输出
    s.ptStart = toBvPt(followPoint(ptP, dThetaDeg, ptO, QPointF(l.dStartX, l.dStartY)));    // 20261007 ZJH 起点随动
    s.ptEnd = toBvPt(followPoint(ptP, dThetaDeg, ptO, QPointF(l.dEndX, l.dEndY)));          // 20261007 ZJH 终点随动
    s.nCaliperNum = l.nCaliperNum;                                                          // 20261007 ZJH 卡尺数
    s.dSearchLen = l.dSearchLen;                                                            // 20261007 ZJH 搜索长
    s.dProjectLen = l.dProjectLen;                                                          // 20261007 ZJH 投影长
    s.dSearchRotation = l.dSearchRotation;                                                  // 20261007 ZJH 搜索方向（相对线，不变）
    s.vecMask = std::vector<bool>(l.vecMask.cbegin(), l.vecMask.cend());                    // 20261007 ZJH 掩模
    s.nOutPoints = l.nOutPointNum;                                                          // 20261007 ZJH 局外点
    s.edge = edgeParamsOf(l.dContrast, l.nFilterHalfWidth, l.polarity, l.bDualEdge, l.bSortByScore, l.nFitPointIndex,   // 20261007 ZJH 取边参数（只有 103 带灰度管控）
                          bJudge ? l.judge : BvJudgeGray());                                // 20261007 ZJH 取边参数
    return s;                                                                               // 20261007 ZJH 交回
}

// 20261007 ZJH 找圆工具随动（圆心 c' = P + R(θ)(c − O)、起始角 + θ，半径与张角不变，06 §1.9）
inline BvCircleSpec followedCircleSpec(const BvCircleTool& c, const QPointF& ptP, double dThetaDeg, const QPointF& ptO) {
    BvCircleSpec s;                                                                         // 20261007 ZJH 输出
    s.ptCenter = toBvPt(followPoint(ptP, dThetaDeg, ptO, QPointF(c.dCenterX, c.dCenterY)));  // 20261007 ZJH 圆心随动
    s.dRadius = c.dRadius;                                                                  // 20261007 ZJH 半径
    s.dArcStart = dThetaDeg * kBvPi / 180.0 + c.dArcStart;                                  // 20261007 ZJH 起始角 + θ
    s.dArcSpan = c.dArcSpan;                                                                // 20261007 ZJH 张角
    s.nCaliperNum = c.nCaliperNum;                                                          // 20261007 ZJH 卡尺数
    s.dSearchLen = c.dSearchLen;                                                            // 20261007 ZJH 搜索长
    s.dProjectLen = c.dProjectLen;                                                          // 20261007 ZJH 投影长
    s.bOutward = c.bOutward;                                                                // 20261007 ZJH 方向
    s.vecMask = std::vector<bool>(c.vecMask.cbegin(), c.vecMask.cend());                    // 20261007 ZJH 掩模
    s.nOutPoints = c.nOutPointNum;                                                          // 20261007 ZJH 局外点
    s.edge = edgeParamsOf(c.dContrast, c.nFilterHalfWidth, c.polarity, c.bDualEdge, c.bSortByScore, 0, BvJudgeGray());   // 20261007 ZJH 取边（找圆没有拟合点序号）
    return s;                                                                               // 20261007 ZJH 交回
}

// 20261007 ZJH 仿射框四角（R-040 推断约定：u_x = (cos r, sin r)、u_y = (−sin(r+skew), cos(r+skew))、中心 = Po + (Lx·u_x + Ly·u_y)/2）。
// 顺序 Po、Px、Popp、Py（叠加画闭合折线用）
inline std::array<QPointF, 4> affineCorners(const BvAffineRect& r) {
    const QPointF ux(std::cos(r.dXRotation), std::sin(r.dXRotation));                        // 20261007 ZJH x 边方向
    const QPointF uy(-std::sin(r.dXRotation + r.dSkew), std::cos(r.dXRotation + r.dSkew));  // 20261007 ZJH y 边方向
    const QPointF ptPo = QPointF(r.dCenterX, r.dCenterY) - ux * (r.dXLength * 0.5) - uy * (r.dYLength * 0.5);   // 20261007 ZJH 原点角
    const QPointF ptPx = ptPo + ux * r.dXLength;                                             // 20261007 ZJH x 角
    const QPointF ptPy = ptPo + uy * r.dYLength;                                             // 20261007 ZJH y 角
    return {ptPo, ptPx, ptPx + ptPy - ptPo, ptPy};                                           // 20261007 ZJH 四角
}

// 20261007 ZJH 一组点的轴对齐外接框（scAffineRect::BoundingBox 的等价）
inline BvRect boundingBoxOf(const std::array<QPointF, 4>& pts) {
    double dMinX = pts[0].x(), dMaxX = dMinX, dMinY = pts[0].y(), dMaxY = dMinY;            // 20261007 ZJH 初值
    for (const QPointF& p : pts) {   // 20261007 ZJH 逐点扩外接范围
        dMinX = std::min(dMinX, p.x()); dMaxX = std::max(dMaxX, p.x());                     // 20261007 ZJH x 范围
        dMinY = std::min(dMinY, p.y()); dMaxY = std::max(dMaxY, p.y());                     // 20261007 ZJH y 范围
    }
    return BvRect{dMinX, dMinY, dMaxX - dMinX, dMaxY - dMinY};                              // 20261007 ZJH 左上 + 尺寸
}

// 20261007 ZJH 105 检查工具的推算窗口（ExeRough*ToolCheck，BaseRoughRectSearchTool.cpp:8498-8518 / 8636-8657）：
// 训练框中心 c₁ 按 c' = R(θ)(c₁ − A) + B 搬过来，长宽 ×1.5；几何框旋转 = 训练旋转 + θ、斜切不变，区域框旋转 θ、斜切 0。
// BV 主流程传的是 (A, B) = (P, O)——实参颠倒（X-70【兼】）；bFixWindow 为真时按意图 (A, B) = (O, P)。交回仿射窗口（搜索用它的外接框）
inline BvAffineRect checkWindowOf(const BvCheckTool& k, const QPointF& ptP, const QPointF& ptO, double dThetaDeg, bool bFixWindow) {
    const QPointF ptA = bFixWindow ? ptO : ptP;                                              // 20261007 ZJH 形参 TrainModelPoint
    const QPointF ptB = bFixWindow ? ptP : ptO;                                              // 20261007 ZJH 形参 SearchModelPoint
    const double dRad = dThetaDeg * kBvPi / 180.0;                                           // 20261007 ZJH 弧度
    BvAffineRect w;                                                                          // 20261007 ZJH 窗口
    QPointF ptC1;                                                                            // 20261007 ZJH 训练框中心
    if (k.mode == BvRoughMode::Geometry) {   // 20261007 ZJH 几何检查：训练框中心取仿射框中心
        ptC1 = QPointF(k.quickRect.dCenterX, k.quickRect.dCenterY);                          // 20261007 ZJH 几何：仿射框中心
        w.dXLength = k.quickRect.dXLength * 1.5;                                             // 20261007 ZJH 长 ×1.5
        w.dYLength = k.quickRect.dYLength * 1.5;                                             // 20261007 ZJH 宽 ×1.5
        w.dXRotation = k.quickRect.dXRotation + dRad;                                        // 20261007 ZJH 旋转 + θ
        w.dSkew = k.quickRect.dSkew;                                                         // 20261007 ZJH 斜切不变
    } else {
        ptC1 = QPointF(k.patternRect.dX + k.patternRect.dW * 0.5, k.patternRect.dY + k.patternRect.dH * 0.5);   // 20261007 ZJH 区域：矩形中心
        w.dXLength = k.patternRect.dW * 1.5;                                                 // 20261007 ZJH 宽 ×1.5
        w.dYLength = k.patternRect.dH * 1.5;                                                 // 20261007 ZJH 高 ×1.5
        w.dXRotation = dRad;                                                                 // 20261007 ZJH 旋转 θ
        w.dSkew = 0.0;                                                                       // 20261007 ZJH 斜切 0
    }
    const QPointF ptC = followPoint(ptB, dThetaDeg, ptA, ptC1);                              // 20261007 ZJH R(θ)(c₁ − A) + B
    w.dCenterX = ptC.x();                                                                    // 20261007 ZJH 中心 x
    w.dCenterY = ptC.y();                                                                    // 20261007 ZJH 中心 y
    return w;                                                                                // 20261007 ZJH 交回
}

// 20261007 ZJH BvRoughModel.h 里声明过的（P2-4a 评审 A5）：BV 加载这份模板时还必须读得成的检查模型文件名（105 检查工具开着：
// 几何 "Model1.ptq"、区域 "Model1.pts"；方式「无」BV 走 switch default 什么都不读；其余工具、检查关着：空）
inline QString requiredCheckModelFile(const BvRoughTemplate& t) {
    if (t.nToolType != kBvToolType105) return QString();                                    // 20261007 ZJH 只有 105 有检查工具
    const BvCheckTool& k = fineOf(t).check;                                                 // 20261007 ZJH 检查工具
    if (!k.bEnable) return QString();                                                       // 20261007 ZJH 关着：BV 不读
    if (k.mode == BvRoughMode::Geometry) return QStringLiteral("Model1.ptq");               // 20261007 ZJH 几何
    if (k.mode == BvRoughMode::Region) return QStringLiteral("Model1.pts");                 // 20261007 ZJH 区域
    return QString();                                                                       // 20261007 ZJH 方式「无」：不读
}

// 20261007 ZJH 105 检查工具 → 一个 101 模板（同一张训练图另训的第二个模型；只看第 1 个结果、不排序、没有第二点，搜索框运行时按窗口给）
inline BvRoughTemplate checkTemplateOf(const BvRoughTemplate& main, const BvCheckTool& k) {
    BvRoughTemplate t;                                                                      // 20261007 ZJH 输出
    t.channel = main.channel;                                                               // 20261007 ZJH 转灰通道沿用主工具（BV 用 m_tmpTrainDataParam）
    t.mode = k.mode;                                                                        // 20261007 ZJH 方式
    t.strRefImage = main.strRefImage;                                                       // 20261007 ZJH 同一张训练图
    t.patternRect = k.patternRect;                                                          // 20261007 ZJH 区域框
    t.quickRect = k.quickRect;                                                              // 20261007 ZJH 几何框
    t.bModelPointCustom = true;                                                             // 20261007 ZJH 参考点 = 训练结果
    t.dModelX = k.dModelX;                                                                  // 20261007 ZJH 参考点 x
    t.dModelY = k.dModelY;                                                                  // 20261007 ZJH 参考点 y
    t.nCoarseScale = k.nCoarseScale;                                                        // 20261007 ZJH 最粗层
    t.nAccuracy = k.nAccuracy;                                                              // 20261007 ZJH 精度
    t.dTrainAngleLow = k.dTrainAngleLow;                                                    // 20261007 ZJH 训练角下限
    t.dTrainAngleHigh = k.dTrainAngleHigh;                                                  // 20261007 ZJH 训练角上限
    t.nCycleNumber = k.nCycleNumber;                                                        // 20261007 ZJH 周期
    t.dGrau = k.dGrau;                                                                      // 20261007 ZJH 颗粒度
    t.nNoiseThre = k.nNoiseThre;                                                            // 20261007 ZJH 噪声
    t.nLengthThre = k.nLengthThre;                                                          // 20261007 ZJH 链长
    t.bSearchFull = false;                                                                  // 20261007 ZJH 只在推算窗口里搜
    t.nSearchNum = 1;                                                                       // 20261007 ZJH BV 只看结果 0
    t.dAcceptScore = k.dAcceptScore;                                                        // 20261007 ZJH 相似度
    t.dSearchAngleLow = k.dSearchAngleLow;                                                  // 20261007 ZJH 几何搜索角下限
    t.dSearchAngleHigh = k.dSearchAngleHigh;                                                // 20261007 ZJH 几何搜索角上限
    t.dSizeLow = k.dSizeLow;                                                                // 20261007 ZJH 几何缩放下限
    t.dSizeHigh = k.dSizeHigh;                                                              // 20261007 ZJH 几何缩放上限
    t.bSharpEnable = k.bSharpEnable;                                                        // 20261007 ZJH 清晰度复核开关
    t.dSharpThre = k.dSharpThre;                                                            // 20261007 ZJH 清晰度阈值
    t.bSortEnable = false;                                                                  // 20261007 ZJH 检查不排序（BV 没调 SortByCoordXY）
    t.bSecondVisible = false;                                                               // 20261007 ZJH 没有第二点
    t.nToolType = kBvToolType101;                                                           // 20261007 ZJH 当 101 搜
    return t;                                                                               // 20261007 ZJH 交回
}

// ============================================================================
// 20261007 ZJH 六、读 BV Model.xml 的精定位段（BvRoughModel.h 的 parseModelXml 在读完粗定位段后调它）
// ============================================================================

// 20261007 ZJH BvRoughModel.h 里声明过的：读 102 / 103 / 104 / 105 / 302 自己的段。键表与必需性照各工具的 *Param::LoadModelFromFile：
// 必需键缺失即加载失败（点名），只有 BV 自带兜底的键可缺（103 灰度管控 5 键、GrayTrainAffineRect、GrayRectPara、Para_00、Filter 三键，06-A4）。
// 只存档的键（显示开关、训练结果里的线段端点 / 拟合圆、MaskData 偏移值）照样要求在、读了不用
inline void parseFineSections(const BvXmlNode& root, int nToolType, BvXmlReader& rd, BvRoughTemplate* pT, QStringList* pNotes) {
    BvFineConfig f = defaultFine(nToolType);                                                // 20261007 ZJH 从缺省起
    const QString strCfg = QStringLiteral("Config");                                        // 20261007 ZJH 路径前缀
    const QString strTd = strCfg + QStringLiteral("/TrainDataParam");                       // 20261007 ZJH 训练数据
    const QString strTg = strCfg + QStringLiteral("/TrainGuiParam");                        // 20261007 ZJH 训练图元
    const QString strSd = strCfg + QStringLiteral("/SearchDataParam");                      // 20261007 ZJH 搜索数据
    const QString strSg = strCfg + QStringLiteral("/SearchGuiParam");                       // 20261007 ZJH 搜索图元
    const QString strTr = strCfg + QStringLiteral("/TrainResult");                          // 20261007 ZJH 训练结果
    // 20261007 ZJH 各段（缺段时粗定位段已经点过名，这里拿到空指针、need 不再重复记）
    const BvXmlNode* pTd = root.child(QStringLiteral("TrainDataParam"));
    const BvXmlNode* pTg = root.child(QStringLiteral("TrainGuiParam"));   // 20261007 ZJH 训练图元段
    const BvXmlNode* pSd = root.child(QStringLiteral("SearchDataParam"));   // 20261007 ZJH 搜索数据段
    const BvXmlNode* pSg = root.child(QStringLiteral("SearchGuiParam"));   // 20261007 ZJH 搜索图元段
    const BvXmlNode* pTr = root.child(QStringLiteral("TrainResult"));   // 20261007 ZJH 训练结果段
    // 20261007 ZJH 子元素名（运行时拼的，need 收 const char*）
    auto fnName = [](const QString& s) { return s.toLatin1(); };
    // 20261007 ZJH MaskParam{MaskDataNum, MaskData%d…, EnableMaskDataNum, EnableMaskData%d…}：偏移值只存档，逐卡尺布尔进 *pMask
    auto fnMask = [&](const BvXmlNode* pParent, const QString& strPath, QVector<bool>* pMask) {
        const QString strMp = strPath + QStringLiteral("/MaskParam");                       // 20261007 ZJH 路径
        const BvXmlNode* pMp = rd.need(pParent, "MaskParam", strPath);                      // 20261007 ZJH 段
        const int nData = rd.integer(pMp, "MaskDataNum", strMp);                            // 20261007 ZJH 偏移值个数
        rd.range(nData, 0, 10000, strMp + QStringLiteral("/MaskDataNum"));                  // 20261007 ZJH 个数合理
        for (int j = 0; j < std::clamp(nData, 0, 10000); ++j) rd.real(pMp, fnName(QStringLiteral("MaskData%1").arg(j)).constData(), strMp);   // 20261007 ZJH 只存档
        const int nEn = rd.integer(pMp, "EnableMaskDataNum", strMp);                        // 20261007 ZJH 布尔个数
        rd.range(nEn, 0, 10000, strMp + QStringLiteral("/EnableMaskDataNum"));              // 20261007 ZJH 个数合理
        pMask->clear();                                                                     // 20261007 ZJH 重填
        for (int j = 0; j < std::clamp(nEn, 0, 10000); ++j)   // 20261007 ZJH 逐卡尺的掩模布尔
            pMask->push_back(rd.integer(pMp, fnName(QStringLiteral("EnableMaskData%1").arg(j)).constData(), strMp) != 0);   // 20261007 ZJH 逐卡尺
    };
    QVector<int> vecPolRaw;                                                                 // 20261007 ZJH 各线极性原值（越界检查）
    const int nLines = fineLineCount(nToolType);                                            // 20261007 ZJH 线数
    // ---- 20261007 ZJH 找线 ----
    if (nLines > 0) {
        rd.integer(pTd, "LineParaSame", strTd);                                             // 20261007 ZJH 必需，读了不用（103 / 302 恒按 0）
        bool bJudgeNoted = false;                                                           // 20261007 ZJH 103 灰度管控缺键只提示一次
        for (int i = 0; i < nLines; ++i) {   // 20261007 ZJH 逐条线读
            BvLineTool& l = f.vecLines[i];                                                  // 20261007 ZJH 这一条
            // -- 20261007 ZJH TrainDataParam/LineTrainData_i --
            const QByteArray baLd = fnName(QStringLiteral("LineTrainData_%1").arg(i));      // 20261007 ZJH 名字
            const QString strLd = strTd + QLatin1Char('/') + QString::fromLatin1(baLd);     // 20261007 ZJH 路径
            const BvXmlNode* pLd = rd.need(pTd, baLd.constData(), strTd);                   // 20261007 ZJH 段
            l.dContrast = rd.real(pLd, "LineContrastThre", strLd);                          // 20261007 ZJH 对比度
            l.nFilterHalfWidth = rd.integer(pLd, "LineFilterHalfWidth", strLd);             // 20261007 ZJH 半宽
            l.nOutPointNum = rd.integer(pLd, "LineOutPointNum", strLd);                     // 20261007 ZJH 局外点
            vecPolRaw << rd.integer(pLd, "edgePropertyLine", strLd);                        // 20261007 ZJH 极性原值
            l.polarity = polarityOf(vecPolRaw.last());                                      // 20261007 ZJH 极性
            l.bSortByScore = rd.integer(pLd, "LineSortByScore", strLd) != 0;                // 20261007 ZJH 按分数排序
            l.bDualEdge = rd.integer(pLd, "LineEnableDualEdge", strLd) != 0;                // 20261007 ZJH 双边缘
            l.nFitPointIndex = rd.integer(pLd, "LineFitPointIndex", strLd);                 // 20261007 ZJH 拟合点序号
            // 20261007 ZJH 102：角度类型（只用线 0 的）
            if (nToolType == kBvToolType102) f.nLineAngleType = rd.integer(pLd, "LineAngleType", strLd);
            // 20261007 ZJH 103：灰度管控 5 键可缺（BV 读失败不返回，GetElemData 的值闭源，06 §11-1）——缺了取缺省并提示
            if (nToolType == kBvToolType103 && pLd != nullptr) {
                const bool bHave = pLd->child(QStringLiteral("m_bEnableJudgeGrayForward")) != nullptr;   // 20261007 ZJH 新版才有
                if (bHave) {   // 20261007 ZJH 新版模板：读开关与可缺的四个值
                    l.judge.bEnable = rd.integer(pLd, "m_bEnableJudgeGrayForward", strLd) != 0;   // 20261007 ZJH 开关
                    if (pLd->child(QStringLiteral("m_nJudgeGrayForwardLow"))) l.judge.nLow = rd.integer(pLd, "m_nJudgeGrayForwardLow", strLd);      // 20261007 ZJH 下限
                    if (pLd->child(QStringLiteral("m_nJudgeGrayForwardHigh"))) l.judge.nHigh = rd.integer(pLd, "m_nJudgeGrayForwardHigh", strLd);   // 20261007 ZJH 上限
                    if (pLd->child(QStringLiteral("m_nRangeStartForward"))) l.judge.nStart = rd.integer(pLd, "m_nRangeStartForward", strLd);        // 20261007 ZJH 起始
                    if (pLd->child(QStringLiteral("m_nRangeLengthForward"))) l.judge.nLength = rd.integer(pLd, "m_nRangeLengthForward", strLd);     // 20261007 ZJH 跨度
                } else if (!bJudgeNoted && pNotes) {   // 20261007 ZJH 旧版模板：按关闭、只提示一次
                    *pNotes << QCoreApplication::translate("BvFineModel", "103 旧模板没有找线灰度管控键：按关闭导入（BV 读缺键时取到什么值未核实，06 §11-1）");   // 20261007 ZJH 提示
                    bJudgeNoted = true;                                                     // 20261007 ZJH 只提示一次
                }
            }
            // -- 20261007 ZJH TrainGuiParam/LineTrainGUI_i --
            const QByteArray baLg = fnName(QStringLiteral("LineTrainGUI_%1").arg(i));       // 20261007 ZJH 名字
            const QString strLg = strTg + QLatin1Char('/') + QString::fromLatin1(baLg);     // 20261007 ZJH 路径
            const BvXmlNode* pLg = rd.need(pTg, baLg.constData(), strTg);                   // 20261007 ZJH 段
            l.nCaliperNum = rd.integer(pLg, "LineCaliperNum", strLg);                       // 20261007 ZJH 卡尺数
            l.dStartX = rd.real(pLg, "LineStartX", strLg);                                  // 20261007 ZJH 起点 x
            l.dStartY = rd.real(pLg, "LineStartY", strLg);                                  // 20261007 ZJH 起点 y
            l.dEndX = rd.real(pLg, "LineEndX", strLg);                                      // 20261007 ZJH 终点 x
            l.dEndY = rd.real(pLg, "LineEndY", strLg);                                      // 20261007 ZJH 终点 y
            l.dProjectLen = rd.real(pLg, "LineCaliperProjectLen", strLg);                   // 20261007 ZJH 投影长
            l.dSearchLen = rd.real(pLg, "LineCaliperSearchLen", strLg);                     // 20261007 ZJH 搜索长
            l.dSearchRotation = rd.real(pLg, "LineCaliperSearchRotation", strLg);           // 20261007 ZJH 搜索方向（弧度）
            rd.integer(pLg, "LineCaliperVisible", strLg);                                   // 20261007 ZJH 显示开关：必需，不用
            rd.integer(pLg, "LineEnableMask", strLg);                                       // 20261007 ZJH 界面掩模开关：必需，运行态只看逐卡尺布尔
            fnMask(pLg, strLg, &l.vecMask);                                                 // 20261007 ZJH 掩模
            // -- 20261007 ZJH SearchGuiParam/LineSearchGui_i（显示参数，必需、不用）--
            const QByteArray baLs = fnName(QStringLiteral("LineSearchGui_%1").arg(i));      // 20261007 ZJH 名字
            const QString strLs = strSg + QLatin1Char('/') + QString::fromLatin1(baLs);     // 20261007 ZJH 路径
            const BvXmlNode* pLs = rd.need(pSg, baLs.constData(), strSg);                   // 20261007 ZJH 段
            rd.integer(pLs, "LineShowFitPoint", strLs);                                     // 20261007 ZJH 显示拟合点
            rd.integer(pLs, "LineSearchShowMode", strLs);                                   // 20261007 ZJH 直线 / 线段
            // -- 20261007 ZJH TrainResult/LineTrainResult_i（只存档）--
            const QByteArray baLr = fnName(QStringLiteral("LineTrainResult_%1").arg(i));    // 20261007 ZJH 名字
            const QString strLr = strTr + QLatin1Char('/') + QString::fromLatin1(baLr);     // 20261007 ZJH 路径
            const BvXmlNode* pLr = rd.need(pTr, baLr.constData(), strTr);                   // 20261007 ZJH 段
            for (const char* sz : {"LineStartX", "LineStartY", "LineEndX", "LineEndY"}) rd.real(pLr, sz, strLr);   // 20261007 ZJH 四个端点值
            // 20261007 ZJH 局外点比 BV 意图上限（卡尺数 − 2）还多：照导，运行时剔到剩 2 点为止
            if (pNotes && l.nOutPointNum > l.nCaliperNum - 2)
                *pNotes << QCoreApplication::translate("BvFineModel", "找线 %1 的局外点 %2 多于卡尺数 %3 − 2：照导，运行时最多剔到剩 2 点").arg(i + 1).arg(l.nOutPointNum).arg(l.nCaliperNum);   // 20261007 ZJH 提示：照导
        }
    }
    int nCirclePol = static_cast<int>(f.circle.polarity);                                   // 20261007 ZJH 圆极性原值
    // ---- 20261007 ZJH 找圆（104 / 302）----
    if (fineHasCircle(nToolType)) {
        BvCircleTool& c = f.circle;                                                         // 20261007 ZJH 圆
        rd.integer(pTd, "CircleParaSame", strTd);                                           // 20261007 ZJH 必需，不用
        const QString strCd = strTd + QStringLiteral("/CircleTrainData_0");                 // 20261007 ZJH 路径
        const BvXmlNode* pCd = rd.need(pTd, "CircleTrainData_0", strTd);                    // 20261007 ZJH 段
        c.dContrast = rd.real(pCd, "CircleContrastThre", strCd);                            // 20261007 ZJH 对比度
        c.nFilterHalfWidth = rd.integer(pCd, "CircleFilterHalfWidth", strCd);               // 20261007 ZJH 半宽
        // 20261007 ZJH 局外点：104 键名 CircleOutPointNum、302 键名 CircleOutLineNum（06 §3.4）
        c.nOutPointNum = rd.integer(pCd, nToolType == kBvToolType302 ? "CircleOutLineNum" : "CircleOutPointNum", strCd);
        nCirclePol = rd.integer(pCd, "edgePropertyCircle", strCd);                          // 20261007 ZJH 极性原值
        c.polarity = polarityOf(nCirclePol);                                                // 20261007 ZJH 极性
        c.bSortByScore = rd.integer(pCd, "CircleSortByScore", strCd) != 0;                  // 20261007 ZJH 按分数排序
        c.bDualEdge = rd.integer(pCd, "CircleEnableDualEdge", strCd) != 0;                  // 20261007 ZJH 双边缘
        const QString strCg = strTg + QStringLiteral("/CircleTrainGUI_0");                  // 20261007 ZJH 路径
        const BvXmlNode* pCg = rd.need(pTg, "CircleTrainGUI_0", strTg);                     // 20261007 ZJH 段
        const QString strCc = strCg + QStringLiteral("/CircleCenter");                      // 20261007 ZJH 圆心路径
        const BvXmlNode* pCc = rd.need(pCg, "CircleCenter", strCg);                         // 20261007 ZJH 圆心段
        c.dCenterX = rd.real(pCc, "CenterX", strCc);                                        // 20261007 ZJH 圆心 x
        c.dCenterY = rd.real(pCc, "CenterY", strCc);                                        // 20261007 ZJH 圆心 y
        c.dRadius = rd.real(pCg, "CircleRadius", strCg);                                    // 20261007 ZJH 半径
        c.dArcStart = rd.real(pCg, "CircleArcStart", strCg);                                // 20261007 ZJH 起始角（弧度）
        c.dArcSpan = rd.real(pCg, "CircleArcSpan", strCg);                                  // 20261007 ZJH 张角（弧度）
        c.nCaliperNum = rd.integer(pCg, "CircleCaliperNum", strCg);                         // 20261007 ZJH 卡尺数
        c.dProjectLen = rd.real(pCg, "CircleCaliperProjectLen", strCg);                     // 20261007 ZJH 投影长
        c.dSearchLen = rd.real(pCg, "CircleCaliperSearchLen", strCg);                       // 20261007 ZJH 搜索长
        const int nInward = rd.integer(pCg, "CircleCaliperInwardMode", strCg);              // 20261007 ZJH 0 向心 / 1 离心
        rd.range(nInward, 0, 1, strCg + QStringLiteral("/CircleCaliperInwardMode"));        // 20261007 ZJH 只有两值
        c.bOutward = nInward == 1;                                                          // 20261007 ZJH 离心
        rd.integer(pCg, "CircleCaliperVisible", strCg);                                     // 20261007 ZJH 显示开关：必需，不用
        rd.integer(pCg, "CircleCaliperMask", strCg);                                        // 20261007 ZJH 界面掩模开关：必需，不用
        fnMask(pCg, strCg, &c.vecMask);                                                     // 20261007 ZJH 掩模
        const QString strCs = strSg + QStringLiteral("/CircleSearchGui_0");                 // 20261007 ZJH 路径
        rd.integer(rd.need(pSg, "CircleSearchGui_0", strSg), "CircleShowFitPoint", strCs);  // 20261007 ZJH 显示参数：必需，不用
        const QString strCr = strTr + QStringLiteral("/CircleTrainResult_0");               // 20261007 ZJH 路径
        const BvXmlNode* pCr = rd.need(pTr, "CircleTrainResult_0", strTr);                  // 20261007 ZJH 训练拟合圆（只存档）
        for (const char* sz : {"CircleCenterX", "CircleCenterY", "CircleRadius"}) rd.real(pCr, sz, strCr);   // 20261007 ZJH 三个值
        if (pNotes && c.nOutPointNum > c.nCaliperNum - 3)   // 20261007 ZJH 局外点多于意图上限
            *pNotes << QCoreApplication::translate("BvFineModel", "找圆的局外点 %1 多于卡尺数 %2 − 3：照导，运行时最多剔到剩 3 点").arg(c.nOutPointNum).arg(c.nCaliperNum);   // 20261007 ZJH 提示：照导
    }
    // ---- 20261007 ZJH 103：夹角、灰度检测、预处理 ----
    if (nToolType == kBvToolType103) {
        f.corner.bAngleCheck = rd.integer(pSd, "CornerAngle", strSd) != 0;                  // 20261007 ZJH 夹角检测开关
        f.corner.dAngleReal = rd.real(pSd, "CornerAngleReal", strSd);                       // 20261007 ZJH 真值
        f.corner.dAngleRange = rd.real(pSd, "CornerAngleRange", strSd);                     // 20261007 ZJH 范围
        f.corner.nAngleMode = rd.integer(pSd, "LineAngleMode", strSd);                      // 20261007 ZJH 修正模式
        f.corner.nSearchAngle = rd.integer(pSd, "CornerSearchAngle", strSd);                // 20261007 ZJH 返回角来源
        // 20261007 ZJH 灰度框：GrayTrainAffineRect 可缺（缺了用缺省，BaseRoughCornerSearchTool.cpp:777-781）；在了 GrayRect_00 必需
        const BvXmlNode* pGa = pTg != nullptr ? pTg->child(QStringLiteral("GrayTrainAffineRect")) : nullptr;
        if (pGa != nullptr) {   // 20261007 ZJH 有灰度框段才读
            const QString strGa = strTg + QStringLiteral("/GrayTrainAffineRect");           // 20261007 ZJH 路径
            const QString strGr = strGa + QStringLiteral("/GrayRect_00");                   // 20261007 ZJH 格 [0][0]
            const BvXmlNode* pGr = rd.need(pGa, "GrayRect_00", strGa);                      // 20261007 ZJH 段
            f.gray.rect.dCenterX = rd.real(pGr, "CenterX", strGr);                          // 20261007 ZJH 中心 x
            f.gray.rect.dCenterY = rd.real(pGr, "CenterY", strGr);                          // 20261007 ZJH 中心 y
            f.gray.rect.dXLength = rd.real(pGr, "XLength", strGr);                          // 20261007 ZJH x 全长
            f.gray.rect.dYLength = rd.real(pGr, "YLength", strGr);                          // 20261007 ZJH y 全长
            f.gray.rect.dXRotation = rd.real(pGr, "XRotation", strGr);                      // 20261007 ZJH 旋转
            f.gray.rect.dSkew = rd.real(pGr, "Skew", strGr);                                // 20261007 ZJH 斜切
        }
        // 20261007 ZJH 灰度参数：GrayRectPara 可缺（缺了全缺省）；在了前三键必需；Para_00 可缺——缺了 BV 直接返回成功，
        // 后面的 Filter 三键**不读**（取缺省，即使文件里有，BaseRoughCornerSearchTool.cpp:1129-1134），照抄
        const BvXmlNode* pGp = pSd != nullptr ? pSd->child(QStringLiteral("GrayRectPara")) : nullptr;
        if (pGp != nullptr) {   // 20261007 ZJH 有灰度参数段才读
            const QString strGp = strSd + QStringLiteral("/GrayRectPara");                  // 20261007 ZJH 路径
            rd.integer(pGp, "GrayParaSame", strGp);                                         // 20261007 ZJH 必需，不用
            rd.integer(pGp, "LogicIndex", strGp);                                           // 20261007 ZJH 必需，不用（103 只有一格）
            f.gray.bEnable = rd.integer(pGp, "EnableGray", strGp) != 0;                     // 20261007 ZJH 灰度检测开关
            const BvXmlNode* pPa = pGp->child(QStringLiteral("Para_00"));                   // 20261007 ZJH 格 [0][0] 参数
            if (pPa != nullptr) {   // 20261007 ZJH 有格 [0][0] 参数才读
                const QString strPa = strGp + QStringLiteral("/Para_00");                   // 20261007 ZJH 路径
                f.gray.bMeanRange = rd.integer(pPa, "MeanRange", strPa) != 0;               // 20261007 ZJH 均值开关
                rd.integer(pPa, "MeanInvert", strPa);                                       // 20261007 ZJH 存盘不参与判定
                f.gray.dMinMean = rd.real(pPa, "MinMean", strPa);                           // 20261007 ZJH 均值下限
                f.gray.dMaxMean = rd.real(pPa, "MaxMean", strPa);                           // 20261007 ZJH 均值上限
                f.gray.bStdRange = rd.integer(pPa, "StdRange", strPa) != 0;                 // 20261007 ZJH 标准差开关
                rd.integer(pPa, "StdInvert", strPa);                                        // 20261007 ZJH 存盘不参与判定
                f.gray.dMinStd = rd.real(pPa, "MinStd", strPa);                             // 20261007 ZJH 标准差下限
                f.gray.dMaxStd = rd.real(pPa, "MaxStd", strPa);                             // 20261007 ZJH 标准差上限
                // 20261007 ZJH Filter 三键可缺（缺省 0 / 0 / 1）
                if (pGp->child(QStringLiteral("FilterEnable"))) f.filter.bEnable = rd.integer(pGp, "FilterEnable", strGp) != 0;
                if (pGp->child(QStringLiteral("FilterMode"))) f.filter.nMode = rd.integer(pGp, "FilterMode", strGp);   // 20261007 ZJH 滤波方式（可缺）
                if (pGp->child(QStringLiteral("FilterHalfWidth"))) f.filter.nHalfWidth = rd.integer(pGp, "FilterHalfWidth", strGp);   // 20261007 ZJH 滤波半宽（可缺）
            } else if (pNotes && pGp->child(QStringLiteral("FilterEnable")) != nullptr) {   // 20261007 ZJH 缺 Para_00 而有滤波键：BV 不读，提示
                *pNotes << QCoreApplication::translate("BvFineModel", "103 的灰度参数缺 Para_00：BV 此时不读预处理三键，照 BV 按预处理关闭导入");   // 20261007 ZJH 提示
            }
        }
        if (pNotes && f.filter.bEnable)   // 20261007 ZJH 预处理开着：提示与 BV 的差异
            *pNotes << QCoreApplication::translate("BvFineModel", "103 找线前预处理已开：Quartz 用正确的窗口最大 / 最小值（BV 每行前几列读未初始化数据，差异登记表 P2-4a），不写 VSLog 调试图");   // 20261007 ZJH 提示
    }
    // ---- 20261007 ZJH 104：输出模式、圆心偏移、半径检测 ----
    if (nToolType == kBvToolType104) {
        BvCircleOpt& c = f.circleOpt;                                                       // 20261007 ZJH 选项
        c.nResult = rd.integer(pSd, "CircleResult", strSd);                                 // 20261007 ZJH 输出模式
        c.bOffset = rd.integer(pSd, "CircleCenterOffset", strSd) != 0;                      // 20261007 ZJH 偏移开关
        c.nCoordMode = rd.integer(pSd, "CircleCenterCoordMode", strSd);                     // 20261007 ZJH 坐标系
        c.nMoveMode = rd.integer(pSd, "CircleCenterMoveMode", strSd);                       // 20261007 ZJH 偏移方式
        c.dLengthX = rd.real(pSd, "CircleCenterLengthX", strSd);                            // 20261007 ZJH 像素偏移 x
        c.dLengthY = rd.real(pSd, "CircleCenterLengthY", strSd);                            // 20261007 ZJH 像素偏移 y
        c.dRadiusX = rd.real(pSd, "CircleCenterRadiusX", strSd);                            // 20261007 ZJH 半径倍 x
        c.dRadiusY = rd.real(pSd, "CircleCenterRadiusY", strSd);                            // 20261007 ZJH 半径倍 y
        c.dAngle = rd.real(pSd, "CircleCenterAngle", strSd);                                // 20261007 ZJH 极坐标角（度）
        c.dRadius = rd.real(pSd, "CircleCenterRadius", strSd);                              // 20261007 ZJH 极坐标半径倍
        c.bRadiusInspect = rd.integer(pSd, "RadiusInspect", strSd) != 0;                    // 20261007 ZJH 半径检测开关
        c.dRadiusMin = rd.real(pSd, "RadiusMin", strSd);                                    // 20261007 ZJH 下限
        c.dRadiusMax = rd.real(pSd, "RadiusMax", strSd);                                    // 20261007 ZJH 上限
        if (pNotes && c.bRadiusInspect && c.dRadiusMin == 0.0 && c.dRadiusMax == 0.0)   // 20261007 ZJH 半径检测开着而上下限都是 0
            *pNotes << QCoreApplication::translate("BvFineModel", "104 半径检测开着但上下限都是 0：每次都判 NG（BV 同样，照导）");   // 20261007 ZJH 提示：每次都 NG
    }
    // ---- 20261007 ZJH 105：输出模式与检查工具（带 1 后缀的整套键，全部必需）----
    if (nToolType == kBvToolType105) {
        f.nCornerResult = rd.integer(pSd, "CornerResult", strSd);                           // 20261007 ZJH 输出模式
        rd.integer(pSd, "CornerAngle", strSd);                                              // 20261007 ZJH 存而不用（105 不做夹角）
        rd.real(pSd, "CornerAngleReal", strSd);   // 20261007 ZJH 存而不用
        rd.real(pSd, "CornerAngleRange", strSd);   // 20261007 ZJH 存而不用
        rd.integer(pSd, "LineAngleMode", strSd);   // 20261007 ZJH 存而不用
        BvCheckTool& k = f.check;                                                           // 20261007 ZJH 检查工具
        const int nMode1 = rd.integer(pTd, "BaseRoughSearchToolIndex1", strTd);             // 20261007 ZJH 检查方式
        k.mode = nMode1 == 0 ? BvRoughMode::Geometry : (nMode1 == 1 ? BvRoughMode::Region : BvRoughMode::Fixed);   // 20261007 ZJH 越界由下面报
        k.nCoarseScale = rd.integer(pTd, "CoarseScale1", strTd);                            // 20261007 ZJH 最粗层
        k.nAccuracy = rd.integer(pTd, "Accuracy1", strTd);                                  // 20261007 ZJH 精度
        k.dTrainAngleLow = rd.real(pTd, "AngleLow1", strTd);                                // 20261007 ZJH 训练角下限
        k.dTrainAngleHigh = rd.real(pTd, "AngleHigh1", strTd);                              // 20261007 ZJH 训练角上限
        k.nCycleNumber = rd.integer(pTd, "CycleNumber1", strTd);                            // 20261007 ZJH 周期
        k.dGrau = rd.real(pTd, "Grau1", strTd);                                             // 20261007 ZJH 颗粒度
        k.nNoiseThre = rd.integer(pTd, "NoiseThre1", strTd);                                // 20261007 ZJH 噪声
        k.nLengthThre = rd.integer(pTd, "LengthThre1", strTd);                              // 20261007 ZJH 链长
        const int nMask1 = rd.integer(pTd, "MaskEnable1", strTd);                           // 20261007 ZJH 检查掩模
        const QString strPr1 = strTg + QStringLiteral("/PatternTrainRect1");                // 20261007 ZJH 区域框路径
        const BvXmlNode* pPr1 = rd.need(pTg, "PatternTrainRect1", strTg);                   // 20261007 ZJH 段（子键也带 1，06 §3.5）
        k.patternRect.dX = rd.real(pPr1, "OriginX1", strPr1);                               // 20261007 ZJH 左
        k.patternRect.dY = rd.real(pPr1, "OriginY1", strPr1);                               // 20261007 ZJH 上
        k.patternRect.dW = rd.real(pPr1, "SizeX1", strPr1);                                 // 20261007 ZJH 宽
        k.patternRect.dH = rd.real(pPr1, "SizeY1", strPr1);                                 // 20261007 ZJH 高
        const QString strQr1 = strTg + QStringLiteral("/QuickTrainAffineRect1");            // 20261007 ZJH 几何框路径
        const BvXmlNode* pQr1 = rd.need(pTg, "QuickTrainAffineRect1", strTg);               // 20261007 ZJH 段
        k.quickRect.dCenterX = rd.real(pQr1, "CenterX1", strQr1);                           // 20261007 ZJH 中心 x
        k.quickRect.dCenterY = rd.real(pQr1, "CenterY1", strQr1);                           // 20261007 ZJH 中心 y
        k.quickRect.dXLength = rd.real(pQr1, "XLength1", strQr1);                           // 20261007 ZJH x 全长
        k.quickRect.dYLength = rd.real(pQr1, "YLength1", strQr1);                           // 20261007 ZJH y 全长
        k.quickRect.dXRotation = rd.real(pQr1, "XRotation1", strQr1);                       // 20261007 ZJH 旋转
        k.quickRect.dSkew = rd.real(pQr1, "Skew1", strQr1);                                 // 20261007 ZJH 斜切
        const QString strSr1 = strTg + QStringLiteral("/SearchRect1");                      // 20261007 ZJH 检查搜索框（BV 运行时按推算窗口搜，不用它）
        const BvXmlNode* pSr1 = rd.need(pTg, "SearchRect1", strTg);                         // 20261007 ZJH 段
        for (const char* sz : {"OriginX1", "OriginY1", "SizeX1", "SizeY1"}) rd.real(pSr1, sz, strSr1);   // 20261007 ZJH 必需，不用
        const QString strMp1 = strTg + QStringLiteral("/ModelPoint1");                      // 20261007 ZJH 界面参考点
        const BvXmlNode* pMp1 = rd.need(pTg, "ModelPoint1", strTg);                         // 20261007 ZJH 段
        rd.real(pMp1, "CenterX1", strMp1);                                                  // 20261007 ZJH 必需，不用（取训练结果）
        rd.real(pMp1, "CenterY1", strMp1);   // 20261007 ZJH 必需，不用
        rd.integer(pMp1, "ModelPointVisible1", strMp1);   // 20261007 ZJH 必需，不用
        k.bEnable = rd.integer(pSd, "RoughCheckTool1", strSd) != 0;                         // 20261007 ZJH 启用
        k.nSearchNum = rd.integer(pSd, "SearchNum1", strSd);                                // 20261007 ZJH 个数
        k.bSharpEnable = rd.integer(pSd, "EnableSharpScore1", strSd) != 0;                  // 20261007 ZJH 清晰度开关
        k.dSharpThre = rd.real(pSd, "SharpThre1", strSd);                                   // 20261007 ZJH 清晰度阈值
        k.dAcceptScore = rd.real(pSd, "AcceptScore1", strSd);                               // 20261007 ZJH 相似度
        k.dSearchAngleLow = rd.real(pSd, "AngleLow1", strSd);                               // 20261007 ZJH 几何搜索角下限
        k.dSearchAngleHigh = rd.real(pSd, "AngleHigh1", strSd);                             // 20261007 ZJH 几何搜索角上限
        k.dSizeLow = rd.real(pSd, "SizeLow1", strSd);                                       // 20261007 ZJH 缩放下限
        k.dSizeHigh = rd.real(pSd, "SizeHigh1", strSd);                                     // 20261007 ZJH 缩放上限
        for (const char* sz : {"CoordSortEnable1", "CoordSortMethod1", "CoordSortOrderX1", "CoordSortOrderY1"}) rd.integer(pSd, sz, strSd);   // 20261007 ZJH 存而不用（检查不排序）
        rd.real(pSd, "CoordSortGap1", strSd);   // 20261007 ZJH 存而不用
        k.dModelX = rd.real(pTr, "ModelX1", strTr);                                         // 20261007 ZJH 训练结果参考点 x
        k.dModelY = rd.real(pTr, "ModelY1", strTr);                                         // 20261007 ZJH 训练结果参考点 y
        rd.real(pTr, "Sharpness1", strTr);                                                  // 20261007 ZJH BV 清晰度（只存档）
        // 20261007 ZJH 检查方式越界（开着才影响运行；照样报出，不静默改）
        if (k.bEnable) rd.range(nMode1, 0, 2, strTd + QStringLiteral("/BaseRoughSearchToolIndex1"));
        // 20261007 ZJH 检查模板开着且带掩模：同 D-066 拒绝（Mask1.bmp 的取值语义未核实）
        if (k.bEnable && nMask1 != 0)
            rd.lstErr << QCoreApplication::translate("BvFineModel", "105 检查模板带掩模（MaskEnable1=1）暂不支持导入：Mask1.bmp 的取值语义待现场样例核实（QF-08）");   // 20261007 ZJH 检查模板带掩模：拒
        if (pNotes && k.bEnable && k.mode == BvRoughMode::Fixed)   // 20261007 ZJH 检查方式是「无」却开着
            *pNotes << QCoreApplication::translate("BvFineModel", "105 检查工具开着但检查方式是「无」：BV 每次都判检查失败（码 0），照导");   // 20261007 ZJH 提示：照导
    }
    // ---- 20261007 ZJH 校验（越界逐条进 rd，与粗定位段一起报）并交出 ----
    QStringList lstErr;                                                                     // 20261007 ZJH 越界
    validateFine(f, nToolType, vecPolRaw, nCirclePol, &lstErr);                             // 20261007 ZJH 查
    for (const QString& s : lstErr) rd.lstErr << QCoreApplication::translate("BvFineModel", "BV 配置值不合法：%1").arg(s);   // 20261007 ZJH 并进去
    if (pNotes) *pNotes << QCoreApplication::translate("BvFineModel", "%1 的卡尺找线 / 找圆按 Quartz 自写内核近似（卡尺布局、差分核、剔点算法闭源），须用现场图回归（S-TL-14）")   // 20261007 ZJH 近似提示（每份精定位模板都说）
                               .arg(toolTypeDisplay(nToolType));
    pT->nToolType = nToolType;                                                              // 20261007 ZJH 类型
    setFine(pT, f);                                                                         // 20261007 ZJH 文本与解析结果
}

}   // namespace quartz::tools::bv
