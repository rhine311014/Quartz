#include "PrecisionCheck.h"

#include <QCoreApplication>   // 20261012 ZJH 界面文字的翻译（上下文 PrecisionCheck）
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>   // 20261021 ZJH HC13-P5：CSV 防公式注入判普通数字
#include <QSaveFile>
#include <cmath>

namespace quartz::vision::precision {

namespace {

// 20261012 ZJH 阈值在 JSON 里的键（与 PrecisionThresholds 的成员一一对应）
struct ThresholdKey {
    const char* szKey;                        // 20261012 ZJH JSON 键
    double PrecisionThresholds::*pMember;     // 20261012 ZJH 成员
};
const ThresholdKey kThresholdKeys[] = {
    {"odsPeakChangePct", &PrecisionThresholds::dOdsPeakChangePct},
    {"odsGrayDropDn", &PrecisionThresholds::dOdsGrayDropDn},
    {"repeat3SigmaPx", &PrecisionThresholds::dRepeat3SigmaPx},
    {"fitRmsPx", &PrecisionThresholds::dFitRmsPx},
    {"settleJumpUm", &PrecisionThresholds::dSettleJumpUm},
    {"reprojRmsPx", &PrecisionThresholds::dReprojRmsPx},
    {"handEyeUm", &PrecisionThresholds::dHandEyeUm},
    {"eccentricityUm", &PrecisionThresholds::dEccentricityUm},
    {"linearityPct", &PrecisionThresholds::dLinearityPct},
    {"deadZoneUm", &PrecisionThresholds::dDeadZoneUm},
    {"placementJumpUm", &PrecisionThresholds::dPlacementJumpUm},
};

// 20261012 ZJH 测值按单位给小数位（px 三位、其余两位；没有测值写「—」）
QString formatValue(double dValue, const QString& strUnit) {
    if (!std::isfinite(dValue)) return QStringLiteral("—");   // i18n: skip（符号）
    const int nDecimals = strUnit == QLatin1String("px") ? 3 : 2;   // 20261012 ZJH 像素量到千分之一
    return QString::number(dValue, 'f', nDecimals) + (strUnit.isEmpty() ? QString() : QStringLiteral(" ") + strUnit);
}

// 20261012 ZJH Markdown 表格单元：竖线转义、换行并成空格（不然表格被切成多列 / 多行）
QString mdCell(const QString& s) {
    QString t = s;
    t.replace(QLatin1Char('|'), QStringLiteral("\\|"));
    t.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    t.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return t;
}

// 20261012 ZJH CSV 字段：带逗号、引号、换行的整格包进引号，引号双写（RFC 4180）
QString csvCell(const QString& s) {
    // 20261021 ZJH HC13-P5（评审 B-m7）：防公式注入——对象名、说明、测量人都是现场文字；以 = + - @ 制表符 回车开头又不是普通数字的格，
    // 前面加 ' 并加引号（同 RecordExport::csvField 的口径，负数照常是数字）
    static const QRegularExpression s_reNumber(QStringLiteral(R"re(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)re"));   // 20261021 ZJH 普通数字
    bool bFormula = false;   // 20261021 ZJH 像不像公式
    if (!s.isEmpty()) {
        const QChar c0 = s.front();   // 20261021 ZJH 首字符
        bFormula = (c0 == QLatin1Char('=') || c0 == QLatin1Char('+') || c0 == QLatin1Char('-') || c0 == QLatin1Char('@') || c0 == QLatin1Char('\t') || c0 == QLatin1Char('\r'))
                   && !s_reNumber.match(s).hasMatch();
    }
    if (!bFormula && !s.contains(QLatin1Char(',')) && !s.contains(QLatin1Char('"')) && !s.contains(QLatin1Char('\n')) && !s.contains(QLatin1Char('\r'))) return s;
    QString t = s;
    t.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    if (bFormula) t.prepend(QLatin1Char('\''));   // 20261021 ZJH 公式：前面加 '
    return QLatin1Char('"') + t + QLatin1Char('"');
}

// 20261012 ZJH 阈值那一格：「≤ 0.050 px」（没有阈值的——不适用、手工、没测成——写「—」）
QString limitText(const PrecisionResult& r) {
    if (r.eStatus == PrecisionStatus::NotApplicable || !(r.dLimit > 0.0)) return QStringLiteral("—");   // i18n: skip（符号）
    return QStringLiteral("≤ ") + formatValue(r.dLimit, r.strUnit);   // i18n: skip（符号）
}

}   // 20261012 ZJH namespace

QVector<PrecisionStep> allPrecisionSteps() {
    QVector<PrecisionStep> vec;   // 20261012 ZJH 1–9
    for (int i = 1; i <= 9; ++i) vec << static_cast<PrecisionStep>(i);
    return vec;
}

QString precisionLayerName(PrecisionLayer eLayer) {
    switch (eLayer) {
    case PrecisionLayer::Imaging: return QCoreApplication::translate("PrecisionCheck", "成像层");
    case PrecisionLayer::Feature: return QCoreApplication::translate("PrecisionCheck", "特征层");
    case PrecisionLayer::Calibration: return QCoreApplication::translate("PrecisionCheck", "标定层");
    case PrecisionLayer::Alignment: return QCoreApplication::translate("PrecisionCheck", "对位层");
    case PrecisionLayer::Placement: return QCoreApplication::translate("PrecisionCheck", "贴合层");
    }
    return QString();   // 20261012 ZJH 不会走到（枚举全列了）
}

PrecisionStepInfo precisionStepInfo(PrecisionStep eStep) {
    PrecisionStepInfo info;   // 20261012 ZJH 交回
    info.eStep = eStep;
    switch (eStep) {
    case PrecisionStep::Ods:
        info.eLayer = PrecisionLayer::Imaging;
        info.strName = QCoreApplication::translate("PrecisionCheck", "光学成像一致性（对金样）");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "拍一张，与金样比梯度峰值、边缘梯度宽度与灰度");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "光源衰减、镜头散焦、保护镜脏污");
        info.bPureVision = true;
        break;
    case PrecisionStep::StaticRepeat:
        info.eLayer = PrecisionLayer::Imaging;
        info.strName = QCoreApplication::translate("PrecisionCheck", "机构静止成像重复性");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "机构不动，连拍若干张（缺省 50），统计特征坐标的 3σ");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "地面振动、没有隔振、网线 / 接地噪声");
        info.bPureVision = true;
        break;
    case PrecisionStep::FeatureFit:
        info.eLayer = PrecisionLayer::Feature;
        info.strName = QCoreApplication::translate("PrecisionCheck", "亚像素特征提取鲁棒性");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "跑一轮，看拟合直线 / 找圆的拟合残差 RMS（内点到拟合线 / 圆的距离）");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "卡尺核偏小、光打在倒角斜面上、来料表面干扰");
        info.bPureVision = true;
        break;
    case PrecisionStep::MotionSettle:
        info.eLayer = PrecisionLayer::Feature;
        info.strName = QCoreApplication::translate("PrecisionCheck", "动 / 静态触发同步与残影");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "走到同一处，到位即拍与停稳 500 ms 再拍，比两次的物理坐标");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "曝光过长、到位稳定延时不足");
        info.bNeedsMotion = true;
        break;
    case PrecisionStep::Intrinsics:
        info.eLayer = PrecisionLayer::Calibration;
        info.strName = QCoreApplication::translate("PrecisionCheck", "镜头畸变与单相机内参");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "放满视野的标定板拍一张，按已有内参算网格节点的重投影 RMS");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "边缘切向畸变大、镜头装歪");
        info.bNeedsPlate = true;
        info.bPureVision = true;
        break;
    case PrecisionStep::HandEye:
        info.eLayer = PrecisionLayer::Calibration;
        info.strName = QCoreApplication::translate("PrecisionCheck", "手眼映射残差");
        // 20261012 ZJH Q9b-T5 装配位置能走位：九宫格反向验证（设计 §1.4、裁定 Q9b-R7）；检测工位照旧读残差
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "装配：九宫格走位反向验证——平台走 8 点，跟着平台走的 Mark 在平台坐标里应不动，看最大偏差；"
                                                                       "检测工位：读上次标定记录的残差");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "标定板没贴平作业面、机械轴不正交、H 的比例 / 斜切标错、平台重复性差");
        info.bNeedsMotion = true;   // 20261012 ZJH Q9b-T5 装配位置要走平台
        break;
    case PrecisionStep::RotationCenter:
        info.eLayer = PrecisionLayer::Alignment;
        info.strName = QCoreApplication::translate("PrecisionCheck", "旋转中心偏心");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "绕旋转轴转 −θ / 0 / +θ（每个角度拍几张取平均），按已知转角求旋转中心，与标定的旋转中心比");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "换吸嘴后没重标、平台偏心");
        info.bNeedsMotion = true;
        break;
    case PrecisionStep::StepLinearity:
        info.eLayer = PrecisionLayer::Alignment;
        info.strName = QCoreApplication::translate("PrecisionCheck", "运动当量与小行程响应");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "X、Y 各按小步长（缺省 20 µm）往返走，测线性误差与反向死区");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "丝杠反向间隙、非正交、编码器");
        info.bNeedsMotion = true;
        break;
    case PrecisionStep::Placement:
        info.eLayer = PrecisionLayer::Placement;
        info.strName = QCoreApplication::translate("PrecisionCheck", "贴合接触与吸嘴释放扰动");
        info.strMethod = QCoreApplication::translate("PrecisionCheck", "高帧率看贴合与破真空瞬间的位姿跳动（先手工录入）");
        info.strCauses = QCoreApplication::translate("PrecisionCheck", "吹气压力大、治具导柱侧倾、压合形变");
        info.bManual = true;
        break;
    }
    return info;
}

double precisionWalkUncertaintyUm(double dSpreadMm, int nShots) {
    if (nShots < 2) return -1.0;   // 20261013 ZJH 每点 1 张：估不出
    return std::sqrt(2.0) * dSpreadMm / std::sqrt(static_cast<double>(nShots)) * 1000.0;   // 20261013 ZJH √2·σ/√n，mm → µm
}

bool precisionHandEyeWalks(const PrecisionContext& ctx) {
    // 20261012 ZJH Q9b-T5 同走位三步的门槛：装配、有运动输出、有标定、Mark 跟着平台走、收单次请求
    return ctx.eKind == PrecisionStationKind::Assembly && ctx.bHasMotion && ctx.bHasCalib && ctx.bMarkMoves && ctx.bRequestable;
}

bool precisionApplicable(PrecisionStep eStep, const PrecisionContext& ctx, QString* pWhy) {
    auto fnNo = [pWhy](const QString& strWhy) {
        if (pWhy) *pWhy = strWhy;
        return false;   // 20261012 ZJH 不适用
    };
    const bool bAsm = ctx.eKind == PrecisionStationKind::Assembly;   // 20261012 ZJH 装配工位
    // 20261012 ZJH 要现拍的帧（诊断 / 只取帧请求）：连续、硬触发、多帧采集的工位不收（Q6-R1）
    const QString strNoRequest = QCoreApplication::translate("PrecisionCheck", "要现拍：%1").arg(ctx.strTriggerWhy.isEmpty() ? QCoreApplication::translate("PrecisionCheck", "这个工位不收单次请求") : ctx.strTriggerWhy);
    switch (eStep) {
    case PrecisionStep::Ods:
    case PrecisionStep::StaticRepeat:
    case PrecisionStep::FeatureFit:
        if (!ctx.bRequestable) return fnNo(strNoRequest);
        return true;   // 20261012 ZJH 纯视觉：两类工位都适用
    case PrecisionStep::MotionSettle:
    case PrecisionStep::RotationCenter:
    case PrecisionStep::StepLinearity:
        if (!bAsm) return fnNo(QCoreApplication::translate("PrecisionCheck", "要平台走位：纯检测工位没有运动机构"));
        if (!ctx.bHasMotion) return fnNo(QCoreApplication::translate("PrecisionCheck", "要平台走位：这个装配工位的运动输出是「无」"));
        if (!ctx.bHasCalib) return fnNo(QCoreApplication::translate("PrecisionCheck", "要把像素换成物理坐标：先完成标定"));
        // 20261012 ZJH 评审 B-S1：目标不随平台走——转台时目标像素不动，第 7 步恒读出 0 偏心、第 8 步恒读出 100% 线性误差
        // 20261014 ZJH Q10b 评审 B-M6：随动相机的对象位置也不行——说「固定相机的」
        if (!ctx.bMarkMoves) return fnNo(QCoreApplication::translate("PrecisionCheck", "这个位置的 Mark 不随平台走（目标位置，或相机随动）：走位三步请选固定相机的对象位置或标定点"));
        if (!ctx.bRequestable) return fnNo(strNoRequest);
        return true;
    case PrecisionStep::Intrinsics:
        if (bAsm) return fnNo(QCoreApplication::translate("PrecisionCheck", "要标定板：装配用九点标定，不用板"));   // 20261012 ZJH Q6-R3
        if (!ctx.bHasCalib || !ctx.bPlateCalib) return fnNo(QCoreApplication::translate("PrecisionCheck", "要标定板：这个工位不是用标定板标定的（先在标定页用标定板标一次）"));
        // 20261012 ZJH 评审 A-M7：编码棋盘格的标定——单图重投影用 find_calib_object，只认 HALCON 自家的板
        if (!ctx.bPlateHalcon) return fnNo(QCoreApplication::translate("PrecisionCheck", "编码棋盘格标定的工位：单图重投影只认 HALCON 的标定板"));
        if (!ctx.bRequestable) return fnNo(strNoRequest);
        return true;
    case PrecisionStep::HandEye:
        if (precisionHandEyeWalks(ctx)) return true;   // 20261012 ZJH Q9b-T5 走位反向验证：不要求标定存了残差
        if (!ctx.bHasCalib) return fnNo(QCoreApplication::translate("PrecisionCheck", "还没有标定记录：先完成标定"));   // 20261012 ZJH Q6-R4：读上次标定的残差
        // 20261012 ZJH 评审 A-M7：比例标定只有一个比例、Q1 旧装配标定没存残差——没有可读的
        if (!ctx.bCalibResidual) return fnNo(QCoreApplication::translate("PrecisionCheck", "这份标定没有存残差（比例标定只有一个比例；旧版装配标定重标一次才有）"));
        return true;
    case PrecisionStep::Placement:
        if (!bAsm) return fnNo(QCoreApplication::translate("PrecisionCheck", "纯检测没有贴合动作"));
        return true;   // 20261012 ZJH 手工录入：不要现拍
    }
    return fnNo(QCoreApplication::translate("PrecisionCheck", "不认识的步"));
}

QJsonObject PrecisionThresholds::toJson() const {
    QJsonObject o;   // 20261012 ZJH 键 → 值
    for (const ThresholdKey& k : kThresholdKeys) o.insert(QLatin1String(k.szKey), this->*(k.pMember));
    return o;
}

PrecisionThresholds PrecisionThresholds::fromJson(const QJsonObject& o) {
    PrecisionThresholds t;   // 20261012 ZJH 缺省垫底
    for (const ThresholdKey& k : kThresholdKeys) {
        const QJsonValue v = o.value(QLatin1String(k.szKey));
        if (!v.isDouble()) continue;   // 20261012 ZJH 缺键 / 非数：留缺省
        const double d = v.toDouble();
        if (!std::isfinite(d) || d <= 0.0) continue;   // 20261012 ZJH 非正：阈值没有意义，留缺省
        t.*(k.pMember) = d;
    }
    return t;
}

bool loadPrecisionThresholds(const QString& strFile, PrecisionThresholds* pOut, QString* pErr) {
    if (!pOut) return false;
    *pOut = PrecisionThresholds();   // 20261012 ZJH 先缺省
    if (!QFileInfo::exists(strFile)) return true;   // 20261012 ZJH 没存过：缺省
    QFile f(strFile);
    if (!f.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheck", "读不了阈值文件 %1：%2").arg(strFile, f.errorString());
        return false;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheck", "阈值文件 %1 坏了：%2").arg(strFile, err.errorString());
        return false;   // 20261012 ZJH 坏文件：交回缺省、说原因（不悄悄当成缺省）
    }
    *pOut = PrecisionThresholds::fromJson(doc.object());
    return true;
}

bool savePrecisionThresholds(const QString& strFile, const PrecisionThresholds& t, QString* pErr) {
    QSaveFile f(strFile);   // 20261012 ZJH 写完整再换上（断电不留半截）
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheck", "写不了阈值文件 %1：%2").arg(strFile, f.errorString());
        return false;
    }
    f.write(QJsonDocument(t.toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheck", "阈值文件 %1 没存上：%2").arg(strFile, f.errorString());
        return false;
    }
    return true;
}

QString precisionStatusText(PrecisionStatus eStatus) {
    switch (eStatus) {
    case PrecisionStatus::NotRun: return QCoreApplication::translate("PrecisionCheck", "没测");
    case PrecisionStatus::Pass: return QCoreApplication::translate("PrecisionCheck", "通过");
    case PrecisionStatus::Fail: return QCoreApplication::translate("PrecisionCheck", "超差");
    case PrecisionStatus::NotApplicable: return QCoreApplication::translate("PrecisionCheck", "不适用");
    case PrecisionStatus::Error: return QCoreApplication::translate("PrecisionCheck", "没测成");
    case PrecisionStatus::Manual: return QCoreApplication::translate("PrecisionCheck", "待手工录入");   // 20261012 ZJH 评审 A-M8：还没录（录过的是通过 / 超差）
    }
    return QString();
}

QString precisionReportMarkdown(const PrecisionSession& s) {
    QStringList lst;   // 20261012 ZJH 逐行
    lst << QCoreApplication::translate("PrecisionCheck", "# 精度体检报告：%1").arg(s.strStation) << QString();
    // 20261012 ZJH 评审 B-M3：时间写最早到最晚；测量人按结果里记的列出（导出人另写一行）
    const QString strFmt = QStringLiteral("yyyy-MM-dd HH:mm:ss");   // 20261012 ZJH 时刻格式
    if (s.tsEnd.isValid() && s.tsEnd != s.tsStart) {
        lst << QCoreApplication::translate("PrecisionCheck", "- 时间：%1 ～ %2").arg(s.tsStart.toString(strFmt), s.tsEnd.toString(strFmt));
    } else {
        lst << QCoreApplication::translate("PrecisionCheck", "- 时间：%1").arg(s.tsStart.toString(strFmt));
    }
    QStringList lstOps;   // 20261012 ZJH 测量人（去重保序）
    for (const PrecisionResult& r : s.vecResults) {
        if (!r.strOperator.isEmpty() && !lstOps.contains(r.strOperator)) lstOps << r.strOperator;
    }
    lst << QCoreApplication::translate("PrecisionCheck", "- 测量人：%1").arg(lstOps.isEmpty() ? QStringLiteral("—") : lstOps.join(QCoreApplication::translate("PrecisionCheck", "、")));   // i18n: skip（符号）
    lst << QCoreApplication::translate("PrecisionCheck", "- 导出人：%1").arg(s.strOperator.isEmpty() ? QStringLiteral("—") : s.strOperator);   // i18n: skip（符号）
    int nPass = 0, nFail = 0, nOther = 0;   // 20261012 ZJH 汇总
    for (const PrecisionResult& r : s.vecResults) {
        if (r.eStatus == PrecisionStatus::Pass) ++nPass;
        else if (r.eStatus == PrecisionStatus::Fail) ++nFail;
        else ++nOther;
    }
    lst << QCoreApplication::translate("PrecisionCheck", "- 汇总：通过 %1 项、超差 %2 项、其余 %3 项").arg(nPass).arg(nFail).arg(nOther) << QString();
    lst << QCoreApplication::translate("PrecisionCheck", "| 步 | 项目 | 对象 | 结果 | 测值 | 阈值 | 说明 | 时刻 | 测量人 |");
    lst << QStringLiteral("|---|---|---|---|---|---|---|---|---|");   // i18n: skip（表格分隔）
    for (const PrecisionResult& r : s.vecResults) {
        const PrecisionStepInfo info = precisionStepInfo(r.eStep);
        lst << QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 |")   // i18n: skip（表格行）
                   .arg(static_cast<int>(r.eStep))
                   .arg(mdCell(info.strName), mdCell(r.strTarget), mdCell(precisionStatusText(r.eStatus)), mdCell(formatValue(r.dValue, r.strUnit)),
                        mdCell(limitText(r)), mdCell(r.strDetail), mdCell(r.tsWhen.isValid() ? r.tsWhen.toString(strFmt) : QString()),
                        mdCell(r.strOperator));
    }
    // 20261012 ZJH 原始数据附录（有数据的结果各一节）
    bool bAppendix = false;
    for (const PrecisionResult& r : s.vecResults) {
        if (r.lstData.isEmpty()) continue;
        if (!bAppendix) {
            lst << QString() << QCoreApplication::translate("PrecisionCheck", "## 原始数据");
            bAppendix = true;
        }
        lst << QString() << QStringLiteral("### %1 %2 · %3").arg(static_cast<int>(r.eStep)).arg(precisionStepInfo(r.eStep).strName, r.strTarget);   // i18n: skip（标题拼接）
        for (const QString& strLine : r.lstData) lst << QStringLiteral("- ") + strLine;   // i18n: skip（列表符号）
    }
    return lst.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString precisionReportCsv(const PrecisionSession& s) {
    QStringList lstRows;   // 20261012 ZJH 逐行
    lstRows << QCoreApplication::translate("PrecisionCheck", "步,项目,对象,结果,测值,单位,阈值,说明,时刻,测量人");
    for (const PrecisionResult& r : s.vecResults) {
        QStringList lstCells;   // 20261012 ZJH 这一行
        lstCells << QString::number(static_cast<int>(r.eStep)) << csvCell(precisionStepInfo(r.eStep).strName) << csvCell(r.strTarget)
                 << csvCell(precisionStatusText(r.eStatus)) << (std::isfinite(r.dValue) ? QString::number(r.dValue, 'g', 8) : QString())
                 << csvCell(r.strUnit) << (r.dLimit > 0.0 && r.eStatus != PrecisionStatus::NotApplicable ? QString::number(r.dLimit, 'g', 8) : QString())
                 << csvCell(r.strDetail) << (r.tsWhen.isValid() ? r.tsWhen.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QString())
                 << csvCell(r.strOperator);   // 20261012 ZJH 评审 B-M3：测量人
        lstRows << lstCells.join(QLatin1Char(','));
    }
    return QString(QChar(0xFEFF)) + lstRows.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");   // 20261012 ZJH BOM：Excel 认 UTF-8
}

QString precisionReportBaseName(const QString& strStation, const QDateTime& ts) {
    QString strName = strStation;   // 20261012 ZJH 工位名里文件名不认的字符换成「_」
    for (const QChar c : {QLatin1Char('\\'), QLatin1Char('/'), QLatin1Char(':'), QLatin1Char('*'), QLatin1Char('?'), QLatin1Char('"'),
                          QLatin1Char('<'), QLatin1Char('>'), QLatin1Char('|')}) {
        strName.replace(c, QLatin1Char('_'));
    }
    return strName + QLatin1Char('_') + ts.toString(QStringLiteral("yyyyMMdd_HHmmss"));
}

}   // 20261012 ZJH namespace quartz::vision::precision
