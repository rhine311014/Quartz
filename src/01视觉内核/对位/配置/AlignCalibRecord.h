#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：一个品种的平台标定——recipes/align/<BV工位>/calib/NNN.json 的数据模型。
//
// 对应 BV 的 JobCalibs\NNN\JobCalib.xml（标定参数 CalibParam<k> 与结果 CalibedResult<c>）+ CalibMoveImagePos.xml 的图像尺寸。
// 规格 07 §7、10 章 S-CFG-15：标定参数每个位置一组（N 组）；结果槽数 = N ×（1 + 扩展数），槽 c = i + N·e；
// H 行主序 h0..h8、作用在相对基准 Mark 的像素偏移上（C-19）；12 个走位像点存档（CALIBMOVEPOSNUM）在 CalibInfo 里。
// 每个槽另存一份**评价结果**（02 §2.3.13 的评价表，FCLB 完成时算好落盘，界面「标定结果查看」直接显示，不必重算）。
//
// 复用数学库的类型：CalibParam（每位置参数）、CalibInfo（每槽结果）、CalibEvaluation（评价表），不另起一套。
// 派生量（逆矩阵等）不入文件，读回来由用的人现算（照 CalibTable 的工程做法）。
// 品种与标定同号（S-CFG-16）：文件主名 NNN 与品种的 NNN 一致；没有文件 = 这个品种还没标定（全部槽 Valid=false）。
// ============================================================================
#include "AlignCalib.h"      // CalibEvaluation
#include "AlignDataFile.h"   // AlignStoreShape
#include "AlignTypes.h"      // CalibParam、CalibInfo、CalibMarkPatternMode、HomographyDof、Vec2
#include <QJsonObject>       // extra 与 JSON 读写
#include <QString>           // 名字与报错
#include <QVector>           // 位置参数与结果槽

namespace quartz::align {

// 20261005 ZJH 一个位置的标定参数（CalibParam<k>）+ 该位置的图像尺寸（评价表第 16 行视野要用）
struct AlignCalibPosition {
    CalibParam param;   // 20261005 ZJH 步长、求精、延时、畸变参数、标定方式（缺省同 BV 构造缺省 ATP:130-147）
    Vec2 vImageSize;    // 20261005 ZJH CalibMoveImagePos.xml 的 ImageSize_<k>（px；0 = 未知）
    QJsonObject extra;  // 20261005 ZJH 未知键
};

// 20261005 ZJH 一个标定结果槽（CalibedResult<c>）+ 评价
struct AlignCalibSlot {
    CalibInfo info;                 // 20261005 ZJH H、基准 Mark、标定轴位、夹角、12 像点、求精增量、畸变…（PlatTMH 等原拼写键由导入器对照）
    bool bHasEvaluation = false;    // 20261005 ZJH 有没有评价（导入的 BV 结果没有，FCLB 新标的才有）
    CalibEvaluation evaluation;     // 20261005 ZJH 评价表（算不出的比值是 NaN / Inf，写成 null、读回 NaN）
    QJsonObject evaluationExtra;    // 20261005 ZJH 评价子对象的未知键（CalibEvaluation 是数学库类型，自己不带 extra）
    QJsonObject extra;              // 20261005 ZJH 未知键
};

// 20261005 ZJH 一个品种的标定（calib/NNN.json 整个文件）
struct AlignCalibRecord {
    QString strName;                                                       // 20261005 ZJH 标定方案名（JobCalibs.xml 里的名字）
    CalibMarkPatternMode eMarkPattern = CalibMarkPatternMode::Traditional;  // 20261005 ZJH JobCalibConfig.CalibMarkPatternMode（P1 只做 0）
    HomographyDof eDof = HomographyDof::Auto;                              // 20261005 ZJH CalibHomographyDOF
    int nWholeCalibPos = 0;                                                // 20261005 ZJH WholeCalibCacuPos：全局靶标算旋转中心的位置号（P6）
    bool bWholeCalibPosEnable = false;                                     // 20261005 ZJH WholeCalibCacuPosEnable
    QVector<AlignCalibPosition> vecPositions;                              // 20261005 ZJH 每个位置一组参数（N 组）
    QVector<AlignCalibSlot> vecSlots;                                      // 20261005 ZJH 结果槽（N ×（1 + 扩展数））
    QJsonObject extra;                                                     // 20261005 ZJH 顶层未知键

    // 20261005 ZJH 按形状建一份「未标定」的缺省记录（参数按 BV 构造缺省、结果全部 Valid=false）
    static AlignCalibRecord makeDefault(const AlignStoreShape& shape);
    // 20261005 ZJH 解析整个文件（含文件头）。类型 / 范围 / 长度不对点名报错，*pOut 只在成功时改写
    static bool fromJson(const QJsonObject& o, AlignCalibRecord* pOut, QString* pErr);
    // 20261005 ZJH 写出整个文件（含文件头）
    QJsonObject toJson() const;
    // 20261005 ZJH 形状是否与工位一致（参数组数 = N、结果槽数 = N ×（1 + 扩展数））；不一致返回假并说明
    bool matchesShape(const AlignStoreShape& shape, QString* pErr) const;
    // 20261005 ZJH 是否至少有一个槽已标定（Valid=true）
    bool isCalibrated() const;
};

}  // namespace quartz::align
