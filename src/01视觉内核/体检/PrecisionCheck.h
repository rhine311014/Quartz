#pragma once
// ============================================================================
// 20261012 ZJH Q6 精度体检核心（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §1–§2）：
// 《机器视觉探索》§3 九步精度排查的目录（层、名字、测法、超差常见原因、要不要走位 / 标定板 / 手工录入）、按工位情况给出的适用性、
// 现场可改的阈值、一步的结果与一次体检的报告（Markdown 与 CSV）。纯逻辑：不碰界面、不碰线程、不跑流程。
// ============================================================================
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision::precision {

// 20261012 ZJH 九步（数值即《机器视觉探索》§3 的步号）
enum class PrecisionStep {
    Ods = 1,             // 20261012 ZJH 光学成像一致性（对金样）
    StaticRepeat = 2,    // 20261012 ZJH 机构静止成像重复性
    FeatureFit = 3,      // 20261012 ZJH 亚像素特征提取鲁棒性（拟合残差）
    MotionSettle = 4,    // 20261012 ZJH 动 / 静态触发同步与残影
    Intrinsics = 5,      // 20261012 ZJH 镜头畸变与单相机内参（重投影误差）
    HandEye = 6,         // 20261012 ZJH 手眼映射残差
    RotationCenter = 7,  // 20261012 ZJH 旋转中心偏心
    StepLinearity = 8,   // 20261012 ZJH 运动当量与小行程响应（线性度、反向间隙）
    Placement = 9        // 20261012 ZJH 贴合接触与吸嘴释放扰动
};
QVector<PrecisionStep> allPrecisionSteps();   // 20261012 ZJH 1–9 按步号

// 20261012 ZJH 层（自底向上：成像 → 特征 → 标定 → 对位 → 贴合）
enum class PrecisionLayer { Imaging, Feature, Calibration, Alignment, Placement };
QString precisionLayerName(PrecisionLayer eLayer);  // 20261031 ZJH 层的中文名，用于界面与报告

// 20261012 ZJH 一步的说明
struct PrecisionStepInfo {
    PrecisionStep eStep = PrecisionStep::Ods;  // 20261031 ZJH 这是第几步
    PrecisionLayer eLayer = PrecisionLayer::Imaging;  // 20261031 ZJH 这一步所在的层
    QString strName;            // 20261012 ZJH 名字（界面清单与报告）
    QString strMethod;          // 20261012 ZJH 测法一句话
    QString strCauses;          // 20261012 ZJH 超差常见原因
    bool bNeedsMotion = false;  // 20261012 ZJH 要平台走位（4、7、8；20261012 ZJH Q9b-T5 加 6：装配位置能走位时）
    bool bNeedsPlate = false;   // 20261012 ZJH 要标定板（5）
    bool bManual = false;       // 20261012 ZJH 手工录入（9）
    bool bPureVision = false;   // 20261012 ZJH 「一键测纯视觉项」包含它（1、2、3、5，§9.6）
};
PrecisionStepInfo precisionStepInfo(PrecisionStep eStep);  // 20261031 ZJH 按步号查这一步的说明

// 20261012 ZJH 工位种类
enum class PrecisionStationKind { Assembly, Inspection };

// 20261012 ZJH 工位的情况：适用性按它判
struct PrecisionContext {
    PrecisionStationKind eKind = PrecisionStationKind::Inspection;   // 20261012 ZJH 装配 / 纯检测
    bool bHasMotion = false;      // 20261012 ZJH 装配：运动输出不是「无」
    bool bHasCalib = false;       // 20261012 ZJH 有标定记录（检测：<工位>.calib.json；装配：calib.json 里有）
    bool bPlateCalib = false;     // 20261012 ZJH 检测：标定方式是标定板
    bool bRequestable = true;     // 20261012 ZJH 能收诊断 / 只取帧请求（软触发、IO 触发）；连续、硬触发、多帧采集为假
    QString strTriggerWhy;        // 20261012 ZJH bRequestable 为假时的说法（「连续触发的工位不收单次请求」……）
    // 20261012 ZJH Q6 评审 B-S1：装配位置的 Mark 随平台走（对象位置、相机固定）。目标不随平台：走位三步在它上面量出来的是假数
    bool bMarkMoves = true;
    // 20261012 ZJH Q6 评审 A-M7：板标定用的是 HALCON 自家的板（.descr / .cpd）；编码棋盘格为假——单图重投影只认 HALCON 的板
    bool bPlateHalcon = true;
    // 20261012 ZJH Q6 评审 A-M7：标定存了残差（比例标定只有一个比例、Q1 旧装配标定没存残差 = 假）
    bool bCalibResidual = true;
};
// 20261012 ZJH 这一步对这个工位适不适用；不适用时 *pWhy = 原因（界面灰着时写在旁边、报告里写进说明）
bool precisionApplicable(PrecisionStep eStep, const PrecisionContext& ctx, QString* pWhy);
// 20261013 ZJH Q9b 评审 A-M4：第 6 步的估计不确定度（µm）——偏差是两次平均之差，噪声约 √2·σ / √n（σ = 每点几张的散布，mm）；
// 每点只拍 1 张估不出散布，返回 −1
double precisionWalkUncertaintyUm(double dSpreadMm, int nShots);
// 20261012 ZJH Q9b-T5 第 6 步走不走位：装配位置、有运动输出、有标定、Mark 跟着平台走、收单次请求——九宫格反向验证；否则读上次标定的残差
bool precisionHandEyeWalks(const PrecisionContext& ctx);

// 20261012 ZJH 阈值（缺省照《机器视觉探索》§3；现场可改，按工位存 recipes/assets/<工位>/precision.json）
struct PrecisionThresholds {
    double dOdsPeakChangePct = 2.0;    // 20261012 ZJH 1：梯度峰值变化（%）
    double dOdsGrayDropDn = 3.0;       // 20261012 ZJH 1：灰度衰减（DN）
    double dRepeat3SigmaPx = 0.05;     // 20261012 ZJH 2：特征坐标 3σ（px）
    double dFitRmsPx = 0.1;            // 20261012 ZJH 3：拟合 RMS（px）
    double dSettleJumpUm = 3.0;        // 20261012 ZJH 4：停稳再拍与到位即拍的坐标跳变（µm）
    double dReprojRmsPx = 0.08;        // 20261012 ZJH 5：标定板重投影 RMS（px）
    double dHandEyeUm = 10.0;          // 20261012 ZJH 6：手眼映射残差（µm）
    double dEccentricityUm = 5.0;      // 20261012 ZJH 7：旋转中心偏心（µm）
    double dLinearityPct = 2.0;        // 20261012 ZJH 8：线性误差（%）
    double dDeadZoneUm = 1.0;          // 20261012 ZJH 8：死区（µm）
    double dPlacementJumpUm = 8.0;     // 20261012 ZJH 9：贴合释放跳变（µm）
    QJsonObject toJson() const;        // 20261031 ZJH 阈值写成 JSON，存进 precision.json
    static PrecisionThresholds fromJson(const QJsonObject& o);   // 20261012 ZJH 缺键、非数、非正取缺省
};
bool loadPrecisionThresholds(const QString& strFile, PrecisionThresholds* pOut, QString* pErr);   // 20261012 ZJH 文件不存在 = 缺省、返回真
bool savePrecisionThresholds(const QString& strFile, const PrecisionThresholds& t, QString* pErr);  // 20261031 ZJH 阈值写回文件，失败时写原因

// 20261012 ZJH 一步在一个对象上的结局
enum class PrecisionStatus { NotRun, Pass, Fail, NotApplicable, Error, Manual };
QString precisionStatusText(PrecisionStatus eStatus);  // 20261031 ZJH 结局的中文说法，用于界面与报告

// 20261012 ZJH 一步在一个对象上的结果（一步可对多个对象各一条：装配的每个位置、每台相机 / 用途）
struct PrecisionResult {
    PrecisionStep eStep = PrecisionStep::Ods;   // 20261031 ZJH 这条结果属于第几步
    QString strTarget;                          // 20261012 ZJH 对象：工位 / 位置工位 / 「相机1 · 对象」……
    PrecisionStatus eStatus = PrecisionStatus::NotRun;  // 20261031 ZJH 结局，缺省为还没测
    double dValue = 0.0;                        // 20261012 ZJH 主测值（单位见 strUnit；没有测值时 NaN）
    double dLimit = 0.0;                        // 20261012 ZJH 判定用的阈值（测值 ≤ 它算通过）
    QString strUnit;                            // 20261012 ZJH 「px」「µm」「%」「DN」
    QString strDetail;                          // 20261012 ZJH 说明（不适用 / 没测成的原因、次测值……）
    QStringList lstData;                        // 20261012 ZJH 原始数据摘要（报告附录）
    QDateTime tsWhen;                           // 20261012 ZJH 测的时刻
    QString strOperator;                        // 20261012 ZJH 评审 B-M3：谁测的 / 谁录的（报告每行写；空 = 不知道）
};

// 20261012 ZJH 一次体检（报告的单位）
struct PrecisionSession {
    QString strStation;                      // 20261012 ZJH 工位
    QString strOperator;                     // 20261012 ZJH 导出人（20261012 ZJH 评审 B-M3：每条结果的测量人另记在结果里）
    QDateTime tsStart;                       // 20261012 ZJH 开始时刻（最早一条结果）
    QDateTime tsEnd;                         // 20261012 ZJH 评审 B-M3：最晚一条结果的时刻（无效 = 只写开始）
    PrecisionThresholds thresholds;          // 20261012 ZJH 这一次用的阈值
    QVector<PrecisionResult> vecResults;     // 20261012 ZJH 按测的先后
};
QString precisionReportMarkdown(const PrecisionSession& s);   // 20261012 ZJH 报告正文（Markdown）
QString precisionReportCsv(const PrecisionSession& s);        // 20261012 ZJH 结果表（CSV，开头带 U+FEFF，行尾 \r\n）
// 20261012 ZJH 报告文件名（不含扩展名）：「<工位>_yyyyMMdd_HHmmss」，工位名里文件名不认的字符换成「_」
QString precisionReportBaseName(const QString& strStation, const QDateTime& ts);

}   // 20261012 ZJH namespace quartz::vision::precision
