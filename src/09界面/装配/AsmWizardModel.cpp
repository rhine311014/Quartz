// 20261011 ZJH Q2e-T5 新建装配工位向导的模型（见头文件）
#include "AsmWizardModel.h"

#include "AsmCalibCore.h"   // 20261014 ZJH Q10b-T6 asmCalibSourceIndex：标定来源（与走位同一规则）
#include <QCoreApplication>   // QCoreApplication::translate：文字在产生处翻译
#include <QDateTime>          // 标定时刻
#include <QRegularExpression>  // 20261013 ZJH Q9b 评审 B-I4：认缺省位置名
#include <algorithm>          // std::clamp、std::any_of、std::max
#include <cmath>              // std::abs

namespace quartz::ui {

namespace {

// 20261011 ZJH 失败出口：写原因、返回 false
bool fail(QString* pWhy, const QString& strWhy) {
    if (pWhy) *pWhy = strWhy;   // 20261011 ZJH 调用方要原因才写
    return false;               // 20261011 ZJH 统一返回失败
}

// 20261011 ZJH 用途的显示词
QString roleWord(assembly::AsmRole eRole) {
    if (eRole == assembly::AsmRole::Part) return QCoreApplication::translate("AsmWizardModel", "料");   // 20261013 ZJH Q9c-T6
    // 20261031 ZJH 其余：目标或对象
    return eRole == assembly::AsmRole::Target ? QCoreApplication::translate("AsmWizardModel", "目标") : QCoreApplication::translate("AsmWizardModel", "对象");
}

// 20261012 ZJH Q9b-T3 这台相机标定用哪个位置：标定点优先，其次点号最小的对象位置（同 assembly::asmCalibTargets；没有返回 nullptr）
// 20261014 ZJH Q10b-T6 直接用标定核心的同一规则（随动相机：标定点 > 目标 > 料）
const assembly::AsmPosition* calibSourceOf(const assembly::AssemblyDef& def, const QString& strCam) {
    const int nIdx = assembly::asmCalibSourceIndex(def, strCam);   // 20261014 ZJH 来源下标
    return nIdx >= 0 ? &def.vecPositions.at(nIdx) : nullptr;        // 20261014 ZJH 没有 = nullptr
}

// 20261014 ZJH Q10b-T6 位置 p 换到 strCam 时跟那台相机已有位置的安装方式（下标 nSkip 那一行不算；表里没有这台相机就不改）
// 20261014 ZJH Q10b 评审 B-I1：交回找到没有（没找到时调用方再到收起的行里找）
bool adoptCameraMount(const QVector<assembly::AsmPosition>& vec, int nSkip, assembly::AsmPosition* p) {
    for (int i = 0; i < vec.size(); ++i) {  // 20261031 ZJH 逐行找同一台相机
        if (i == nSkip || vec.at(i).strCamera != p->strCamera) continue;   // 20261014 ZJH 自己 / 别的相机
        p->eMount = vec.at(i).eMount;                                     // 20261014 ZJH 跟它
        return true;                                                      // 20261014 ZJH 找到
    }
    return false;   // 20261014 ZJH 表里没有这台相机
}

// 20261012 ZJH Q9b-T3 把这台相机标定用的位置及其基准位填进一行
void fillBase(const assembly::AssemblyDef& def, const QString& strCam, AsmWizardCalibRow* pRow) {
    pRow->strCamera = strCam;  // 20261031 ZJH 这一行管的相机
    const assembly::AsmPosition* pSrc = calibSourceOf(def, strCam);   // 20261012 ZJH 标定用的位置
    if (!pSrc) return;                                                 // 20261012 ZJH 标不了：不管基准位
    pRow->strBasePosition = pSrc->strName;  // 20261031 ZJH 标定用的位置名
    pRow->bBase = pSrc->bCalibBase;         // 20261031 ZJH 那个位置设了基准位没有
    pRow->axisBase = pSrc->axisCalibBase;   // 20261031 ZJH 基准位的轴位
}

// 20261011 ZJH 按键找一个选项（没有返回 nullptr）
// 20261014 ZJH Q11a 评审 B-m2：运动通道记忆的键——PLC 与周期交换都用字读写通道，共用一份（从 PLC2 换到周期交换还是 PLC2）；
// 机械手用文本通道另记；仿真不用通道（键就是它自己，不与谁共用）
QString motionChannelKey(const QString& strId) {
    if (strId == QStringLiteral("plc") || strId == QStringLiteral("cyclic")) return QStringLiteral("word");   // 20261014 ZJH 字读写通道
    return strId;                                                                                              // 20261014 ZJH robot / sim / plugin（各自一类）
}

// 20261031 ZJH 在目录里按键找一个选项，没有交回空指针
const assembly::AsmChoice* findChoice(const QVector<assembly::AsmChoice>& vec, const QString& strId) {
    for (const assembly::AsmChoice& c : vec) {  // 20261031 ZJH 逐项比键
        if (c.strId == strId) return &c;   // 20261011 ZJH 找到
    }
    return nullptr;   // 20261011 ZJH 没有
}

// 20261011 ZJH 已标定的一句：「已标定：最大残差 3.2 µm，10-11 16:40」（Q1 的旧标定没有残差与时刻，只说已标定）
QString doneText(const AsmWizardCalibKey& k) {
    QStringList lst;   // 20261011 ZJH 逐项
    if (k.dMaxResidualMm > 0.0) lst << QCoreApplication::translate("AsmWizardModel", "最大残差 %1 µm").arg(k.dMaxResidualMm * 1000.0, 0, 'f', 1);   // 20261011 ZJH mm → µm
    if (k.nTsMs > 0) lst << QDateTime::fromMSecsSinceEpoch(k.nTsMs).toString(QStringLiteral("MM-dd HH:mm"));   // 20261011 ZJH 本地时刻
    // 20261031 ZJH 没有残差与时刻只说已标定，有就跟在后面
    return lst.isEmpty() ? QCoreApplication::translate("AsmWizardModel", "已标定") : QCoreApplication::translate("AsmWizardModel", "已标定：%1").arg(lst.join(QCoreApplication::translate("AsmWizardModel", "，")));
}

}   // namespace

// 20261031 ZJH 把试跑记录汇总成次数、通过数、不过的原因、平均用时与三项最大偏差
AsmTrialSummary asmTrialSummary(const QVector<AsmTrialRun>& vecRuns) {
    AsmTrialSummary s;                                // 20261011 ZJH 交回的汇总
    s.nRuns = static_cast<int>(vecRuns.size());       // 20261011 ZJH 次数
    double dSumMs = 0.0;                              // 20261011 ZJH 用时累计
    // 20261011 ZJH 逐次：通过计数、不过的记原因（第几次从 1 数）、偏差取绝对值的最大
    for (int i = 0; i < s.nRuns; ++i) {
        const AsmTrialRun& r = vecRuns.at(i);   // 20261011 ZJH 第 i 次
        if (r.bOk) {       // 20261031 ZJH 这次通过
            ++s.nPassed;   // 20261011 ZJH 过了
        } else {           // 20261031 ZJH 这次没过
            const QString strWhy = r.strErr.isEmpty() ? QCoreApplication::translate("AsmWizardModel", "没给原因") : r.strErr;   // 20261011 ZJH 不过的原因
            // 20261031 ZJH 记一句：第几次、原因
            s.lstFailures << QCoreApplication::translate("AsmWizardModel", "第 %1 次：%2").arg(i + 1).arg(strWhy);
        }
        dSumMs += r.dMs;   // 20261011 ZJH 用时
        if (r.bHasDev) {   // 20261031 ZJH 有产品偏差才算进最大偏差
            s.dMaxAbsX = std::max(s.dMaxAbsX, std::abs(r.dev.dX));        // 20261011 ZJH X
            s.dMaxAbsY = std::max(s.dMaxAbsY, std::abs(r.dev.dY));        // 20261011 ZJH Y
            s.dMaxAbsDeg = std::max(s.dMaxAbsDeg, std::abs(r.dev.dDeg));  // 20261011 ZJH 角度
        }
    }
    s.dAvgMs = s.nRuns > 0 ? dSumMs / s.nRuns : 0.0;   // 20261011 ZJH 平均（没跑过 = 0）
    return s;   // 20261011 ZJH 交回
}

// 20261031 ZJH 试跑汇总的一句话，不过的逐行接在后面
QString asmTrialSummaryText(const AsmTrialSummary& s) {
    if (s.nRuns == 0) return QCoreApplication::translate("AsmWizardModel", "还没试跑");   // 20261011 ZJH 没跑过
    // 20261031 ZJH 次数、通过数、平均用时与三项最大偏差
    QString str = QCoreApplication::translate("AsmWizardModel", "试跑 %1 次，通过 %2 次；平均 %3 ms；最大偏差 X %4 mm、Y %5 mm、角度 %6°")
                      .arg(s.nRuns)
                      .arg(s.nPassed)
                      .arg(s.dAvgMs, 0, 'f', 1)
                      .arg(s.dMaxAbsX, 0, 'f', 4)
                      .arg(s.dMaxAbsY, 0, 'f', 4)
                      .arg(s.dMaxAbsDeg, 0, 'f', 3);
    if (!s.lstFailures.isEmpty()) str += QLatin1Char('\n') + s.lstFailures.join(QLatin1Char('\n'));   // 20261011 ZJH 不过的逐行
    return str;   // 20261011 ZJH 交回
}

// 20261031 ZJH 开一张空白新建（见头文件）：草稿、记忆、步骤、试跑全部回缺省
void AsmWizardModel::reset(const QStringList& lstStations, const QStringList& lstCameras, const QStringList& lstChannels) {
    m_lstStations = lstStations;                                            // 20261011 ZJH 方案里的工位名
    m_lstCameras = lstCameras;                                              // 20261011 ZJH 相机名
    m_lstChannels = lstChannels;                                            // 20261011 ZJH 通道名
    m_strName = assembly::nextAssemblyName(lstStations);                    // 20261011 ZJH 缺省名「装配N」
    m_strCreated.clear();                                                   // 20261011 ZJH 还没建
    m_def = assembly::defaultAssemblyDef(lstCameras, lstChannels);          // 20261011 ZJH 缺省定义
    m_vecCoreMemo.clear();                                                  // 20261013 ZJH Q9c-T6 行记忆随新建清空
    m_vecPartMemo.clear();  // 20261031 ZJH 料行记忆也清空
    m_signXyd = m_def.platform.sign;                                        // 20261011 ZJH Q4-T6 记下 XYθ 轴向
    m_uvwMemo = align::uvwDefaultParam(align::UvwLayout::X1X2Y);            // 20261012 ZJH Q4 评审 B-6：开新工位，UVW 记忆回 BV 缺省
    m_dxyMemo = align::AxisSign{};                                          // 20261012 ZJH θXY 记忆回出厂口径
    m_robotMemo = align::RobotParam{};                                      // 20261012 ZJH Q9a 机械手记忆回缺省
    m_robotMotionMemo = assembly::AsmRobotMotionDef{};                      // 20261012 ZJH Q9a-T3 机械手协议记忆回缺省
    m_robotReqMemo = assembly::AsmRobotReqDef{};                            // 20261012 ZJH Q9a-T4 机器人请求记忆回缺省
    m_ioMemo = assembly::AsmIoDef{};                                        // 20261018 ZJH Q13e-T5 数字 I/O 记忆回缺省
    m_syncMemo = assembly::AsmSyncDef{};                                    // 20261014 ZJH Q10a 评审 B-I3 同步线记忆回缺省
    m_cyclicMemo = assembly::AsmCyclicDef{};                                // 20261014 ZJH Q11a-T5 周期交换映射记忆回缺省
    m_mapMotionChannel.clear();                                             // 20261012 ZJH Q9a 评审 B-M1：运动通道记忆清空
    rememberMotionChannel();                                                // 20261012 ZJH 缺省定义的运动通道记下（缺省有通道时走 PLC）
    m_nStep = 1;                                                            // 20261011 ZJH 回第 1 步
    m_nReached = 1;  // 20261031 ZJH 走到过的最远步也回第 1 步
    m_vecTrial.clear();                                                     // 20261011 ZJH 试跑清空
}

// 20261031 ZJH 方案变了只换候选名单，草稿、步骤、名字不动
void AsmWizardModel::setContext(const QStringList& lstStations, const QStringList& lstCameras, const QStringList& lstChannels) {
    m_lstStations = lstStations;   // 20261011 ZJH 方案里的工位名
    m_lstCameras = lstCameras;     // 20261011 ZJH 相机名
    m_lstChannels = lstChannels;   // 20261011 ZJH 通道名
    if (created() && !m_lstStations.contains(m_strCreated)) m_lstStations << m_strCreated;   // 20261011 ZJH 已建的名字算在里面
}

// 20261031 ZJH 改草稿里的工位名
void AsmWizardModel::setName(const QString& strName) {
    if (created()) return;             // 20261011 ZJH 建过之后不改名（Q2e-R8：名字进了位置工位名、标定目录、审计）
    m_strName = strName.trimmed();     // 20261011 ZJH 去掉首尾空白
}

// 20261031 ZJH 宿主从方案读回的定义设成草稿，各种记忆按读回的更新或用来还原
void AsmWizardModel::setDef(const assembly::AssemblyDef& def) {
    m_def = def;   // 20261011 ZJH 以方案为准（带位置工位名）
    if (m_def.motion.eKind == assembly::AsmMotionKind::Robot) m_robotMotionMemo = m_def.motion.robot;   // 20261012 ZJH Q9a-T3 读回的协议记下（别的输出不存协议，不动记忆）
    // 20261014 ZJH Q11a-T5 读回周期交换就记下映射；读回别的输出（方案里不存映射）就用记忆还原（不然切走、停手生效、再切回来，四格回缺省）
    if (m_def.motion.eKind == assembly::AsmMotionKind::Cyclic) m_cyclicMemo = m_def.motion.cyclic;
    else m_def.motion.cyclic = m_cyclicMemo;   // 20261014 ZJH 读回别的输出：用记忆还原
    if (m_def.robotReq.bEnabled) m_robotReqMemo = m_def.robotReq;   // 20261012 ZJH Q9a-T4 读回的机器人请求设置记下（关着时不存，不动记忆）
    if (m_def.io.bEnabled) m_ioMemo = m_def.io;                     // 20261018 ZJH Q13e-T5 读回的数字 I/O 设置记下（关着时方案里不存，不动记忆）
    // 20261014 ZJH Q10a 评审 B-I3：读回硬触发同步就记下同步线；读回软触发（方案里不存同步线）就用记忆把三格还原——
    // 不然「切到软触发、停手生效、再切回」三格回缺省，0.8 s 后脉冲打在错的线上。软触发时这三项不进「设置相同」的比较（AsmCreate）
    if (m_def.sync.bIo) {
        m_syncMemo = m_def.sync;   // 20261014 ZJH 记下
    } else {                       // 20261031 ZJH 读回软触发
        m_def.sync.strDevice = m_syncMemo.strDevice;   // 20261014 ZJH 还原（bIo 仍假）
        m_def.sync.nLine = m_syncMemo.nLine;           // 20261031 ZJH 线号还原
        m_def.sync.nPulseMs = m_syncMemo.nPulseMs;     // 20261031 ZJH 脉宽还原
    }
    rememberMotionChannel();                                        // 20261012 ZJH Q9a 评审 B-M1：读回的运动通道按种类记下（别的种类的记忆不动）
    // 20261011 ZJH Q4-T6 记下读回的这种平台的参数。20261012 ZJH Q4 评审 B-5：别的平台的记忆不动——读回的是同一工位
    // （向导自己停手生效写进方案的那份），原来读回 UVW / θXY 就把 XYθ 轴向清成出厂，换回 XYθ 时 Y 轴向静默反号；开新工位走 reset
    rememberPlatform();
}

// 20261031 ZJH 把草稿当前这种运动输出的通道记进对应的记忆
void AsmWizardModel::rememberMotionChannel() {
    // 20261012 ZJH Q9a 评审 B-M1：PLC 与机械手共用 motion.strChannel 一个字段——按种类各记一份，换回来时用自己那份。
    // 20261014 ZJH Q11a 评审 B-m2：按通道的种类记（PLC 与周期交换共用字读写通道那一份）
    const QString strId = motionId();                                       // 20261014 ZJH 现在这种输出
    if (strId == QStringLiteral("sim")) return;                            // 20261014 ZJH 仿真不用通道
    // 20261014 ZJH 记下（Q11b-T4 运动插件记的是运动设备名）
    m_mapMotionChannel.insert(motionChannelKey(strId), strId == QStringLiteral("plugin") ? m_def.motion.strDevice : m_def.motion.strChannel);
}

// 20261031 ZJH 换到 strId 这种运动输出时优先用的通道（见头文件）
QString AsmWizardModel::motionChannelMemo(const QString& strId) const {
    // 20261012 ZJH 就是现在这种（20261014 ZJH 评审 B-m2：或与现在这种共用一类通道）：草稿里的
    if (motionId() != QStringLiteral("sim") && motionChannelKey(motionId()) == motionChannelKey(strId)) {
        return motionId() == QStringLiteral("plugin") ? m_def.motion.strDevice : m_def.motion.strChannel;   // 20261014 ZJH Q11b-T4 运动插件：设备名
    }
    return m_mapMotionChannel.value(motionChannelKey(strId));   // 20261012 ZJH 别的种类：记下的那条（没记过 = 空）
}

// 20261031 ZJH 把草稿当前这种平台的参数记进对应的记忆
void AsmWizardModel::rememberPlatform() {
    switch (m_def.stage.eKind) {  // 20261031 ZJH 按平台构型
    case align::StageKind::Xyd: m_signXyd = m_def.platform.sign; break;   // 20261012 ZJH XYθ 的逻辑轴向
    case align::StageKind::Uvw: m_uvwMemo = m_def.stage.uvw; break;       // 20261012 ZJH UVW 构型、滑块、连接点、σ、允许转角、门限
    case align::StageKind::Dxy: m_dxyMemo = m_def.stage.dxySign; break;   // 20261012 ZJH θXY 的物理轴向
    case align::StageKind::Robot: m_robotMemo = m_def.stage.robot; break;  // 20261012 ZJH Q9a 机械手轴向、基座、工作范围
    }
}

// 20261031 ZJH 改位置行数（见头文件）
void AsmWizardModel::setPositionCount(int n) {
    const int nWant = std::clamp(n, 1, assembly::kAsmMaxPositions);   // 20261011 ZJH 夹到 1–16
    // 20261011 ZJH 减：从尾部减（前面填好的行不动）。20261013 ZJH Q9c 评审 B-M8：料行不减（料在表尾，原来先被减掉；料由「拾取」芯片管）——
    // 从尾部往前减目标 / 对象 / 标定点，全是料才减料
    while (positionCount() > nWant) {
        int nDrop = positionCount() - 1;   // 20261013 ZJH 要减的那一行
        // 20261031 ZJH 跳过表尾的料行往前找
        while (nDrop > 0 && m_def.vecPositions.at(nDrop).eRole == assembly::AsmRole::Part) --nDrop;
        if (m_def.vecPositions.at(nDrop).eRole == assembly::AsmRole::Part) nDrop = positionCount() - 1;   // 20261013 ZJH 全是料：减最后一行
        m_def.vecPositions.removeAt(nDrop);  // 20261031 ZJH 减掉这一行
    }
    // 20261011 ZJH 加：按规则起新行（20261014 ZJH Q10b-T6 安装方式跟它那台相机）
    while (positionCount() < nWant) {
        assembly::AsmPosition p = newRow(positionCount());  // 20261031 ZJH 按规则起一行缺省
        adoptCameraMount(m_def.vecPositions, -1, &p);       // 20261031 ZJH 安装方式跟表里同相机的
        m_def.vecPositions.push_back(p);                    // 20261031 ZJH 加在表尾
    }
}

// 20261031 ZJH 改第 nRow 行（越界忽略），换相机时安装方式与标定点跟着调
void AsmWizardModel::setPosition(int nRow, const assembly::AsmPosition& pos) {
    if (nRow < 0 || nRow >= positionCount()) return;   // 20261011 ZJH 越界忽略
    assembly::AsmPosition p = pos;                      // 20261014 ZJH Q10b-T6 拷一份（换了相机要跟那台相机的安装方式）
    const QString strOldCam = m_def.vecPositions.at(nRow).strCamera;   // 20261026 ZJH P2-f2a 换之前的相机
    if (p.strCamera != strOldCam) adoptCameraMount(m_def.vecPositions, nRow, &p);  // 20261031 ZJH 换了相机：安装方式跟新相机
    m_def.vecPositions[nRow] = p;                       // 20261011 ZJH 换掉这一行
    // 20261026 ZJH P2-f2a 评审重要 3（裁定 P2f2-1「换相机跟着」）：生产行换走后原相机只剩标定点——新相机还没有标定点就把它带过去（安装跟新相机），
    // 有了就删掉它（只剩标定点的相机校验不过）。换的是标定点自己：照用户的
    if (p.strCamera != strOldCam && p.eRole != assembly::AsmRole::Calib) {
        // 20261031 ZJH 这台相机上有没有生产行（标定点以外的）
        auto prodOn = [this](const QString& strCam) {
            // 20261031 ZJH 找相机相同、不是标定点的行
            return std::any_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(),
                               [&strCam](const assembly::AsmPosition& q) { return q.strCamera == strCam && q.eRole != assembly::AsmRole::Calib; });
        };
        // 20261031 ZJH 这台相机上有没有标定点
        auto calibOn = [this](const QString& strCam) {
            // 20261031 ZJH 找相机相同、是标定点的行
            return std::any_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(),
                               [&strCam](const assembly::AsmPosition& q) { return q.strCamera == strCam && q.eRole == assembly::AsmRole::Calib; });
        };
        if (!prodOn(strOldCam)) {  // 20261031 ZJH 原相机只剩标定点了
            // 20261031 ZJH 从表尾往前逐行，删行不影响还没看的下标
            for (int i = static_cast<int>(m_def.vecPositions.size()) - 1; i >= 0; --i) {
                assembly::AsmPosition& c = m_def.vecPositions[i];  // 20261031 ZJH 这一行
                if (c.strCamera != strOldCam || c.eRole != assembly::AsmRole::Calib) continue;  // 20261031 ZJH 不是原相机的标定点：跳过
                if (!calibOn(p.strCamera)) {     // 20261031 ZJH 新相机还没有标定点
                    c.strCamera = p.strCamera;   // 20261026 ZJH 跟到新相机
                    c.eMount = p.eMount;         // 20261031 ZJH 安装方式跟新相机
                } else {  // 20261031 ZJH 新相机已有标定点
                    m_def.vecPositions.removeAt(i);   // 20261026 ZJH 新相机已有标定点：这个多余
                }
            }
        }
    }
}

// 20261031 ZJH 第 nRow 行那台相机的全部位置换成这种安装方式，交回改了几行
int AsmWizardModel::setCameraMount(int nRow, assembly::AsmMount eMount) {
    if (nRow < 0 || nRow >= positionCount()) return 0;                 // 20261014 ZJH 越界
    const QString strCam = m_def.vecPositions.at(nRow).strCamera;      // 20261014 ZJH 这一行的相机
    int nChanged = 0;                                                  // 20261014 ZJH 改了几行
    for (assembly::AsmPosition& p : m_def.vecPositions) {              // 20261031 ZJH 逐行找同相机的
        if (p.strCamera != strCam || p.eMount == eMount) continue;     // 20261014 ZJH 别的相机 / 已经是
        p.eMount = eMount;  // 20261031 ZJH 换成新的安装方式
        ++nChanged;         // 20261031 ZJH 数一行
    }
    // 20261014 ZJH Q10b 评审 B-I1：换模板 / 开关拾取时收起的行也跟着换（还回来时不和表上的打架；不算进「改了几行」）
    for (QVector<assembly::AsmPosition>* pMemo : {&m_vecCoreMemo, &m_vecPartMemo}) {
        for (assembly::AsmPosition& p : *pMemo) {  // 20261031 ZJH 收起的行逐个看
            if (p.strCamera == strCam) p.eMount = eMount;  // 20261031 ZJH 同相机的跟着换
        }
    }
    return nChanged;   // 20261014 ZJH 交回
}

// 20261018 ZJH 复检段开关（Q13e-T5 起拆成多行：改完按工段校正数字 I/O 的动作）
void AsmWizardModel::setRecheck(bool bOn) {
    m_def.sections.bRecheck = bOn;   // 20261011 ZJH 复检段
    fitIoAction();                   // 20261018 ZJH Q13e-T5 数字 I/O 的动作跟着工段
}

// 20261031 ZJH 现在的工艺模板：guide / place / pick
QString AsmWizardModel::templateId() const {
    if (m_def.strTemplate == assembly::kAsmTemplatePlace) return QStringLiteral("place");   // 20261013 ZJH 贴装
    if (m_def.strTemplate == assembly::kAsmTemplatePick) return QStringLiteral("pick");     // 20261013 ZJH 只拾取
    return QStringLiteral("guide");                                                         // 20261013 ZJH 引导对位（含读进来的老方案）
}

// 20261031 ZJH 换工艺模板（引导对位 / 贴装 / 只拾取）：认不出拒并说原因，位置行与数字 I/O 的动作跟着调
bool AsmWizardModel::setTemplate(const QString& strId, QString* pWhy) {
    QString strTpl;   // 20261013 ZJH 方案里的写法
    if (strId == QStringLiteral("guide")) strTpl = assembly::kAsmTemplateGuide;  // 20261031 ZJH 引导对位
    else if (strId == QStringLiteral("place")) strTpl = assembly::kAsmTemplatePlace;  // 20261031 ZJH 贴装
    else if (strId == QStringLiteral("pick")) strTpl = assembly::kAsmTemplatePick;    // 20261031 ZJH 只拾取
    else return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "工艺模板「%1」不认识").arg(strId));  // 20261031 ZJH 认不出：拒
    m_def.strTemplate = strTpl;  // 20261031 ZJH 写进草稿
    if (strTpl == assembly::kAsmTemplatePick) m_def.sections.bPick = true;   // 20261013 ZJH 只拾取：开关也记成开（换回引导 / 贴装时拾取还按着）
    adaptRows();     // 20261031 ZJH 行跟着模板调
    fitIoAction();   // 20261018 ZJH Q13e-T5 数字 I/O 的动作跟着模板（贴装没有全流程、只拾取只有拾取）
    return true;     // 20261031 ZJH 换成了
}

// 20261031 ZJH 草稿此刻是不是上料定位（见头文件）
bool AsmWizardModel::isFeed() const {
    if (m_def.strTemplate != assembly::kAsmTemplateGuide) return false;   // 20261026 ZJH 只在引导对位上
    bool bRef = false;                                                     // 20261026 ZJH 有目标+对象
    for (const assembly::AsmPosition& p : m_def.vecPositions) {            // 20261031 ZJH 逐行看用途
        if (p.eRole == assembly::AsmRole::Target || p.eRole == assembly::AsmRole::Object) return false;   // 20261026 ZJH 有目标 / 对象行：不是
        if (p.eRole == assembly::AsmRole::TargetRef) bRef = true;          // 20261031 ZJH 有目标+对象行
    }
    return bRef;  // 20261031 ZJH 只有目标+对象、没有目标 / 对象行才算
}

// 20261031 ZJH 上料定位预设开关（见头文件）：开时目标 / 对象行收起换成一行目标+对象，关时还回来
void AsmWizardModel::setFeed(bool bOn) {
    QVector<assembly::AsmPosition>& vec = m_def.vecPositions;   // 20261026 ZJH 草稿的位置表
    if (bOn) {                  // 20261031 ZJH 开预设
        if (isFeed()) return;   // 20261026 ZJH 已经是
        QString strCam = m_lstCameras.value(0);                  // 20261026 ZJH 相机：原来第一行目标 / 对象的，没有取方案第一台
        bool bCamSet = false;                                     // 20261026 ZJH 取到了第一行的相机
        QVector<assembly::AsmPosition> keep;                     // 20261026 ZJH 留下的（标定点、料）
        // 20261027 ZJH 评审重要 2c：从只拾取按进来——目标 / 对象早收在记忆里：留着、相机取记忆里第一行的；否则记忆换成此刻的目标 / 对象行
        if (!m_def.hasCore() && !m_vecCoreMemo.isEmpty()) {
            strCam = m_vecCoreMemo.first().strCamera;            // 20261031 ZJH 相机取记忆里第一行的
            bCamSet = true;  // 20261031 ZJH 相机定了
        } else {             // 20261031 ZJH 不是从只拾取按进来
            m_vecCoreMemo.clear();  // 20261031 ZJH 旧记忆作废，下面换成此刻的目标 / 对象行
        }
        // 20261031 ZJH 目标 / 对象行收进记忆，其余留下
        for (const assembly::AsmPosition& p : vec) {
            if (p.eRole == assembly::AsmRole::Target || p.eRole == assembly::AsmRole::Object) {  // 20261031 ZJH 目标 / 对象行
                if (!bCamSet) {  // 20261031 ZJH 相机还没定
                    strCam = p.strCamera;                         // 20261026 ZJH 第一行的相机
                    bCamSet = true;  // 20261031 ZJH 相机定了
                }
                m_vecCoreMemo.push_back(p);                       // 20261026 ZJH 收进记忆（关预设时还回来）
            } else {                 // 20261031 ZJH 标定点、料
                keep.push_back(p);  // 20261031 ZJH 留下
            }
        }
        for (assembly::AsmPosition& p : keep) {                   // 20261031 ZJH 逐行看留下的行
            if (p.strCamera == strCam) p.eMount = assembly::AsmMount::Fixed;   // 20261026 ZJH 目标+对象只许固定：这台相机的别的行（标定点）跟着
        }
        assembly::AsmPosition r;                                  // 20261026 ZJH 一行目标+对象
        r.strName = QStringLiteral("上料1");                      // i18n: skip（位置名是数据）
        r.strCamera = strCam;  // 20261031 ZJH 相机跟原来第一行
        r.eRole = assembly::AsmRole::TargetRef;                   // 20261031 ZJH 用途：目标+对象
        r.nPoint = 1;          // 20261031 ZJH 点号 1
        r.eMount = assembly::AsmMount::Fixed;                     // 20261026 ZJH 只许固定安装
        // 20261027 ZJH 评审重要 2b：别的相机上的标定点（那台相机的目标 / 对象行收起了、只剩它）随核心行收进记忆，关预设时一起还回来
        QVector<assembly::AsmPosition> keepCalib;
        // 20261031 ZJH 别的相机上落单的标定点收进记忆，其余留下
        for (const assembly::AsmPosition& p : keep) {
            // 20261031 ZJH 标定点不在这台相机上，且它那台相机已没有生产行
            const bool bOrphan = p.eRole == assembly::AsmRole::Calib && p.strCamera != strCam
                                 && std::none_of(keep.cbegin(), keep.cend(), [&p](const assembly::AsmPosition& q) { return q.strCamera == p.strCamera && q.eRole != assembly::AsmRole::Calib; });
            if (bOrphan) m_vecCoreMemo.push_back(p);  // 20261031 ZJH 落单：收进记忆
            else keepCalib.push_back(p);              // 20261031 ZJH 留下
        }
        vec = QVector<assembly::AsmPosition>{r} + keepCalib;      // 20261031 ZJH 目标+对象放第一行，后面跟留下的
        m_def.strTemplate = assembly::kAsmTemplateGuide;          // 20261026 ZJH 复用引导对位核心
        m_def.sections.bLoop = false;                             // 20261026 ZJH 上料一次拍、开环
        m_def.sections.bRecheck = false;  // 20261031 ZJH 复检段关
        m_def.sections.bPick = false;     // 20261031 ZJH 拾取段关
        // 20261027 ZJH 评审重要 2a：关了拾取——料行（与料盘相机的标定点）收进记忆。adaptRows 见到核心行（目标+对象也算）会清核心记忆：先存后还
        const QVector<assembly::AsmPosition> vecCoreKeep = m_vecCoreMemo;
        adaptRows();                      // 20261031 ZJH 料行收进料的记忆
        m_vecCoreMemo = vecCoreKeep;      // 20261031 ZJH 核心记忆还原
        fitIoAction();                                            // 20261026 ZJH 数字 I/O 的动作跟着工段
        return;              // 20261031 ZJH 开好了
    }
    if (!isFeed()) return;   // 20261026 ZJH 本来就不是
    QVector<assembly::AsmPosition> keep;   // 20261026 ZJH 去掉目标+对象行
    for (const assembly::AsmPosition& p : vec) {  // 20261031 ZJH 逐行看
        if (p.eRole != assembly::AsmRole::TargetRef) keep.push_back(p);  // 20261031 ZJH 留下不是目标+对象的行
    }
    vec = keep;                       // 20261031 ZJH 换上去掉后的表
    m_def.sections.bLoop = true;      // 20261026 ZJH 引导对位缺省两段都开
    m_def.sections.bRecheck = true;   // 20261031 ZJH 复检也开
    adaptRows();                      // 20261026 ZJH 核心行：先还记忆里的，没有按缺省一对
    fitIoAction();                    // 20261031 ZJH 数字 I/O 的动作跟着工段
}

// 20261031 ZJH 拾取段开关：只拾取时关不掉，行跟着调
void AsmWizardModel::setPick(bool bOn) {
    if (!bOn && m_def.strTemplate == assembly::kAsmTemplatePick) return;   // 20261013 ZJH 只拾取时拾取段关不掉
    m_def.sections.bPick = bOn;  // 20261031 ZJH 拾取段
    adaptRows();     // 20261031 ZJH 料行跟着补上或收起
    fitIoAction();   // 20261018 ZJH Q13e-T5 数字 I/O 的动作跟着工段
}

// 20261031 ZJH 行随模板与拾取段调整（见头文件）
void AsmWizardModel::adaptRows() {
    // 20261026 ZJH P2-g3 目标+对象也是核心行（只拾取时一起收起）
    auto isCore = [](const assembly::AsmPosition& p) { return p.eRole == assembly::AsmRole::Target || assembly::asmObjectSide(p.eRole); };
    // 20261031 ZJH 是不是料行
    auto isPart = [](const assembly::AsmPosition& p) { return p.eRole == assembly::AsmRole::Part; };
    QVector<assembly::AsmPosition>& vec = m_def.vecPositions;   // 20261013 ZJH 草稿的位置表
    if (!m_def.hasCore()) {  // 20261031 ZJH 没有核心段：只拾取
        // 20261013 ZJH 只拾取：目标 / 对象行收进记忆（只拾取不许有它们）
        QVector<assembly::AsmPosition> keep;
        for (const assembly::AsmPosition& p : vec) {  // 20261031 ZJH 逐行分开
            if (isCore(p)) m_vecCoreMemo.push_back(p);  // 20261031 ZJH 核心行收进记忆
            else keep.push_back(p);                     // 20261031 ZJH 别的留下
        }
        vec = keep;              // 20261031 ZJH 换上留下的
    } else if (std::any_of(vec.cbegin(), vec.cend(), isCore)) {  // 20261031 ZJH 有核心段、表里也有核心行
        m_vecCoreMemo.clear();   // 20261013 ZJH Q9c 评审 B-M8：表里已有目标 / 对象（用户自己加了），记忆作废——不然下次收起时叠成两份
    } else {                     // 20261031 ZJH 有核心段、表里一行核心都没有
        // 20261013 ZJH 有核心段却一行目标 / 对象都没有：先还记忆里的，没有记忆按缺省加「目标1 / 对象1」（放在最前）
        QVector<assembly::AsmPosition> core = m_vecCoreMemo;
        m_vecCoreMemo.clear();  // 20261031 ZJH 记忆用掉了
        if (core.isEmpty()) {   // 20261031 ZJH 没有记忆：按缺省一对
            const assembly::AssemblyDef d = assembly::defaultAssemblyDef(m_lstCameras, {});   // 20261013 ZJH 缺省那一对（名字、相机、点号）
            core = d.vecPositions;  // 20261031 ZJH 取缺省那一对
            // 20261014 ZJH Q10b 评审 B-I1：缺省那一对跟它那台相机已有的安装方式（表里、收起的料行里）
            for (assembly::AsmPosition& p : core) {
                // 20261031 ZJH 先跟表里同相机的，没有再看收起的料行
                if (!adoptCameraMount(vec, -1, &p)) adoptCameraMount(m_vecPartMemo, -1, &p);
            }
        }
        vec = core + vec;  // 20261031 ZJH 核心行放在最前
    }
    if (m_def.hasPick()) {  // 20261031 ZJH 有拾取段
        // 20261013 ZJH 拾取段：没有料先还记忆里的，没有记忆加「料1」
        if (std::none_of(vec.cbegin(), vec.cend(), isPart)) {
            if (!m_vecPartMemo.isEmpty()) {  // 20261031 ZJH 记忆里有料行：还回来
                vec += m_vecPartMemo;        // 20261031 ZJH 接在表尾
                m_vecPartMemo.clear();       // 20261031 ZJH 记忆用掉了
            } else {  // 20261031 ZJH 没有记忆：新加「料1」
                // 20261014 ZJH Q10b 评审 B-I1：新料行跟它那台相机的安装方式（表里没有就看收起的目标 / 对象行）
                assembly::AsmPosition p = partRow(1);
                // 20261031 ZJH 先跟表里同相机的，没有再看收起的核心行
                if (!adoptCameraMount(vec, -1, &p)) adoptCameraMount(m_vecCoreMemo, -1, &p);
                vec.push_back(p);  // 20261031 ZJH 接在表尾
            }
        }
    } else {                       // 20261031 ZJH 没有拾取段
        // 20261013 ZJH 没有拾取段：料行收进记忆（料只在拾取段拍）
        QVector<assembly::AsmPosition> keep;
        for (const assembly::AsmPosition& p : vec) {  // 20261031 ZJH 逐行分开
            if (isPart(p)) m_vecPartMemo.push_back(p);  // 20261031 ZJH 料行收进记忆
            else keep.push_back(p);                     // 20261031 ZJH 别的留下
        }
        vec = keep;  // 20261031 ZJH 换上留下的
    }
    // 20261026 ZJH P2-f2a：生产行都收起了的相机，它的标定点一起收（只剩标定点的相机校验不过、模板 / 拾取切不过去）——
    // 在料行补完之后判（评审次要 7：先判会把料盘相机的标定点也收走）；只拾取收进核心记忆、关拾取收进料的记忆，随那些行一起还回来
    QVector<assembly::AsmPosition>& memo = !m_def.hasCore() ? m_vecCoreMemo : m_vecPartMemo;
    QVector<assembly::AsmPosition> keepCalib;  // 20261031 ZJH 留下的行
    for (const assembly::AsmPosition& p : vec) {  // 20261031 ZJH 逐行看标定点是否落单
        // 20261031 ZJH 标定点所在相机已没有生产行：算落单
        const bool bOrphan = p.eRole == assembly::AsmRole::Calib && std::none_of(vec.cbegin(), vec.cend(), [&p](const assembly::AsmPosition& q) {
                                 return q.strCamera == p.strCamera && q.eRole != assembly::AsmRole::Calib;  // 20261031 ZJH 同相机、不是标定点：生产行
                             });
        if (bOrphan) memo.push_back(p);   // 20261026 ZJH 这台相机只剩它：收起
        else keepCalib.push_back(p);      // 20261031 ZJH 留下
    }
    vec = keepCalib;                      // 20261031 ZJH 换上留下的
    while (vec.size() > assembly::kAsmMaxPositions) vec.removeLast();   // 20261013 ZJH 位置数上限（还回来的行太多时极少见）
}

// 20261031 ZJH 一行料（见头文件）
assembly::AsmPosition AsmWizardModel::partRow(int nMark) const {
    assembly::AsmPosition p;   // 20261013 ZJH 一行料
    p.eRole = assembly::AsmRole::Part;  // 20261031 ZJH 用途：料
    p.nPoint = std::clamp(nMark, 1, assembly::kAsmMaxPartMarks);  // 20261031 ZJH Mark 序号夹到 1 至上限
    // 20261031 ZJH 名字被表里的行占了没有
    auto taken = [this](const QString& str) {
        // 20261031 ZJH 表里有同名的行
        return std::any_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(), [&str](const assembly::AsmPosition& q) { return q.strName == str; });
    };
    QString strName = QStringLiteral("料%1").arg(p.nPoint);   // i18n: skip（位置名是数据）
    for (int k = 1; taken(strName); ++k) strName = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据）
    p.strName = strName;  // 20261031 ZJH 定下名字
    // 20261013 ZJH Q9c 评审 B-M8：表里已经有料就跟它同一台（料的两个 Mark 在同一台料盘相机里；原来挑别的相机，第 3 步那台标不了）
    for (const assembly::AsmPosition& q : m_def.vecPositions) {
        if (q.eRole == assembly::AsmRole::Part && !q.strCamera.isEmpty()) {  // 20261031 ZJH 已有一行料且有相机
            p.strCamera = q.strCamera;  // 20261031 ZJH 跟它同一台
            return p;                   // 20261031 ZJH 交回料行
        }
    }
    // 20261013 ZJH 相机：先挑一台表里还没用的（料盘相机多半单独一台），都用了取第一台
    for (const QString& strCam : m_lstCameras) {
        // 20261031 ZJH 这台相机表里还没用过
        if (std::none_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(), [&strCam](const assembly::AsmPosition& q) { return q.strCamera == strCam; })) {
            p.strCamera = strCam;  // 20261031 ZJH 就用它
            break;
        }
    }
    if (p.strCamera.isEmpty() && !m_lstCameras.isEmpty()) p.strCamera = m_lstCameras.first();  // 20261031 ZJH 都用过了：取第一台
    return p;  // 20261031 ZJH 交回料行
}
// 20261018 ZJH 闭环段开关（Q13e-T5 起拆成多行：改完按工段校正数字 I/O 的动作）
void AsmWizardModel::setLoop(bool bOn) {
    m_def.sections.bLoop = bOn;   // 20261011 ZJH 闭环段
    fitIoAction();                // 20261018 ZJH Q13e-T5 关了闭环：全流程发不了，数字 I/O 的动作换成计算
}

// 20261031 ZJH 设平台轴向：nAxis 0 X / 1 Y / 2 D，nSign 非负按 +1、负数按 -1
void AsmWizardModel::setSign(int nAxis, int nSign) {
    const int nS = nSign >= 0 ? 1 : -1;   // 20261011 ZJH 只收 ±1
    // 20261011 ZJH Q4-T6 改哪一份轴向：XYθ 改逻辑轴向；θXY 改物理轴向（逻辑轴向固定 +1）；UVW 的方向在每根实轴的 σ 里，这里不理
    align::AxisSign* pSign = nullptr;
    switch (m_def.stage.eKind) {          // 20261031 ZJH 按平台构型挑要改的那份
    case align::StageKind::Xyd: pSign = &m_def.platform.sign; break;        // 20261031 ZJH XYθ：逻辑轴向
    case align::StageKind::Dxy: pSign = &m_def.stage.dxySign; break;        // 20261031 ZJH θXY：物理轴向
    case align::StageKind::Robot: pSign = &m_def.stage.robot.sign; break;   // 20261012 ZJH Q9a 控制器 X / Y / Rz 的方向（逻辑轴向固定 +1）
    case align::StageKind::Uvw: return;  // 20261031 ZJH UVW：方向在各轴 σ 里，不理
    }
    if (!pSign) return;                  // 20261031 ZJH 没挑到：不改
    // 20261011 ZJH 按轴写
    switch (nAxis) {
    case 0: pSign->nX = nS; break;   // 20261011 ZJH X
    case 1: pSign->nY = nS; break;   // 20261011 ZJH Y
    case 2: pSign->nD = nS; break;   // 20261011 ZJH D / θ
    default: break;                  // 20261011 ZJH 别的轴忽略
    }
    if (m_def.stage.eKind == align::StageKind::Xyd) m_signXyd = m_def.platform.sign;   // 20261011 ZJH 记下 XYθ 轴向
}

// 20261031 ZJH 轴向按钮显示的那份（见头文件）
align::AxisSign AsmWizardModel::shownSign() const {
    // 20261012 ZJH Q9a 轴向按钮显示哪一份：θXY / 机械手是物理轴向，其余（XYθ、UVW）是逻辑轴向
    switch (m_def.stage.eKind) {
    case align::StageKind::Dxy: return m_def.stage.dxySign;  // 20261031 ZJH θXY：物理轴向
    case align::StageKind::Robot: return m_def.stage.robot.sign;  // 20261031 ZJH 机械手：控制器的方向
    case align::StageKind::Xyd:   // 20261031 ZJH XYθ 与 UVW
    case align::StageKind::Uvw: break;                       // 20261031 ZJH 都显示逻辑轴向
    }
    return m_def.platform.sign;   // 20261012 ZJH 逻辑轴向
}

// 20261031 ZJH 现在的运控平台：xyd / uvw / dxy / robot
QString AsmWizardModel::platformId() const {
    switch (m_def.stage.eKind) {  // 20261031 ZJH 按平台构型
    case align::StageKind::Uvw: return QStringLiteral("uvw");       // 20261031 ZJH UVW
    case align::StageKind::Dxy: return QStringLiteral("dxy");       // 20261031 ZJH θXY
    case align::StageKind::Robot: return QStringLiteral("robot");   // 20261012 ZJH Q9a
    case align::StageKind::Xyd: break;  // 20261031 ZJH XYθ：落到下面
    }
    return QStringLiteral("xyd");       // 20261031 ZJH XYθ
}

// 20261031 ZJH 换运控平台构型：不认识或不可用的拒并说原因，各构型参数按记忆还原
bool AsmWizardModel::setPlatform(const QString& strId, QString* pWhy) {
    const QVector<assembly::AsmChoice> vec = platformChoices();   // 20261011 ZJH 目录（带能不能选）
    // 20261031 ZJH 在目录里找这个选项
    const auto it = std::find_if(vec.cbegin(), vec.cend(), [&strId](const assembly::AsmChoice& c) { return c.strId == strId; });
    // 20261031 ZJH 目录里没有：拒
    if (it == vec.cend()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "不认识的运控平台「%1」").arg(strId));
    if (!it->bAvailable) return fail(pWhy, it->strWhyNot);   // 20261011 ZJH 不可用：说出处（机械手 Q9）
    if (strId == platformId()) return true;                   // 20261011 ZJH 没变
    // 20261012 ZJH Q4 评审 B-8：只认认得的几种（目录里以后放开的新平台不能落进 θXY 那一支）；20261012 ZJH Q9a 加机械手
    if (strId != QStringLiteral("xyd") && strId != QStringLiteral("uvw") && strId != QStringLiteral("dxy") && strId != QStringLiteral("robot")) {
        // 20261031 ZJH 拒：点名不认识的平台
        return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "不认识的运控平台「%1」").arg(strId));
    }
    rememberPlatform();   // 20261011 ZJH 离开前记下这种平台的参数（20261012 ZJH 四种都记：XYθ、UVW、θXY、机械手，评审 B-6）
    // 20261012 ZJH Q9a-T3 离开机械手：机械手文本协议发的是控制器 X / Y / Rz，别的平台用不了（定义校验也拒），运动输出跟着换成仿真——界面上看到的就是生效的
    auto dropRobotMotion = [this] {
        // 20261031 ZJH 已不是机械手平台、运动输出却还走机械手
        if (m_def.stage.eKind != align::StageKind::Robot && m_def.motion.eKind == assembly::AsmMotionKind::Robot) {
            m_robotMotionMemo = m_def.motion.robot;              // 20261012 ZJH 协议记下（换回机械手、再选机械手输出时找回）
            m_def.motion.eKind = assembly::AsmMotionKind::Sim;   // 20261031 ZJH 回仿真
        }
    };
    if (strId == QStringLiteral("xyd")) {                      // 20261031 ZJH 换回 XYθ
        m_def.stage.eKind = align::StageKind::Xyd;             // 20261031 ZJH 构型
        m_def.platform.sign = m_signXyd;                       // 20261011 ZJH 恢复记下的 XYθ 轴向
        dropRobotMotion();  // 20261031 ZJH 运动输出不再走机械手
        return true;        // 20261031 ZJH 换成了
    }
    if (strId == QStringLiteral("uvw")) {                      // 20261031 ZJH 换成 UVW
        m_def.stage.eKind = align::StageKind::Uvw;             // 20261031 ZJH 构型
        m_def.stage.uvw = m_uvwMemo;                           // 20261012 ZJH 记下的 UVW 参数（没设过 = BV 缺省几何 X1X2Y 固定滑块）
    } else if (strId == QStringLiteral("robot")) {             // 20261031 ZJH 换成机械手
        m_def.stage.eKind = align::StageKind::Robot;           // 20261012 ZJH Q9a 机械手
        m_def.stage.robot = m_robotMemo;                       // 20261012 ZJH 记下的机械手参数（没设过 = 缺省：轴向 (+1, −1, −1)、基座原点、0–600 mm）
    } else {  // 20261031 ZJH 换成 θXY
        m_def.stage.eKind = align::StageKind::Dxy;             // 20261031 ZJH 构型
        m_def.stage.dxySign = m_dxyMemo;                       // 20261012 ZJH 记下的 θXY 物理轴向（没设过 = XYθ 出厂口径）
    }
    m_def.platform.sign = align::AxisSign{1, 1, 1};            // 20261011 ZJH 逻辑轴向 +1（物理方向在 stage，裁定 Q4-R2）
    m_def.platform.eDDrive = align::DDriveType::Direct;        // 20261011 ZJH 直线驱动只对 XYθ 有意义
    // 20261012 ZJH Q4 评审 A-10：UVW / θXY 要有运动输出（定义校验拒「无」）。向导的运动输出下拉里没有「无」（老工位读回的「无」显示成仿真），
    // 这里跟着换成仿真——界面上看到的就是生效的
    if (m_def.motion.eKind == assembly::AsmMotionKind::None) m_def.motion.eKind = assembly::AsmMotionKind::Sim;
    dropRobotMotion();  // 20261031 ZJH 离开机械手时运动输出回仿真
    return true;        // 20261031 ZJH 换成了
}

// 20261031 ZJH 换 UVW 构型：连接点回这个构型的缺省，其余保留
void AsmWizardModel::setUvwLayout(align::UvwLayout eLayout) {
    if (m_def.stage.eKind != align::StageKind::Uvw) return;    // 20261011 ZJH 不是 UVW：不理
    const align::UvwParam old = m_def.stage.uvw;               // 20261011 ZJH 保留滑块、允许转角、四轴门限
    m_def.stage.uvw = align::uvwDefaultParam(eLayout);         // 20261011 ZJH 连接点回这个构型的 BV 缺省（轴序与个数都变了）
    m_def.stage.uvw.eSlider = old.eSlider;                     // 20261031 ZJH 保留滑块
    m_def.stage.uvw.dMaxDeg = old.dMaxDeg;                     // 20261031 ZJH 保留允许转角
    m_def.stage.uvw.dAgreeMm = old.dAgreeMm;                   // 20261031 ZJH 保留四轴门限
}

// 20261031 ZJH UVW 滑块：只在 UVW 时写
void AsmWizardModel::setUvwSlider(align::UvwSlider eSlider) {
    if (m_def.stage.eKind == align::StageKind::Uvw) m_def.stage.uvw.eSlider = eSlider;   // 20261011 ZJH 只 UVW 有
}

// 20261031 ZJH UVW 第 nAxis 根轴的连接点与方向 σ
void AsmWizardModel::setUvwAxis(int nAxis, double dX, double dY, int nSigma) {
    if (m_def.stage.eKind != align::StageKind::Uvw) return;                 // 20261031 ZJH 不是 UVW：不理
    if (nAxis < 0 || nAxis >= align::stageAxisCount(m_def.stage)) return;   // 20261011 ZJH 越界忽略
    align::UvwAxis& a = m_def.stage.uvw.arrAxis[static_cast<std::size_t>(nAxis)];  // 20261031 ZJH 这根轴的参数
    a.vLink = align::Vec2{dX, dY};                              // 20261011 ZJH 连接点（mm，Y 向上）
    a.nSigma = nSigma >= 0 ? 1 : -1;                            // 20261011 ZJH 方向只收 ±1
}

// 20261031 ZJH UVW 允许转角（度）
void AsmWizardModel::setUvwMaxDeg(double dMaxDeg) {
    if (m_def.stage.eKind == align::StageKind::Uvw) m_def.stage.uvw.dMaxDeg = dMaxDeg;   // 20261011 ZJH 合法与否交给第 1 步的校验
}

// 20261031 ZJH 机械手基座在控制器坐标里的位置（mm）
void AsmWizardModel::setRobotBase(double dX, double dY) {
    if (m_def.stage.eKind == align::StageKind::Robot) m_def.stage.robot.vBase = align::Vec2{dX, dY};   // 20261012 ZJH Q9a 只机械手有
}

// 20261031 ZJH 机械手工作范围：TCP 到基座平面距离的内外限（mm）
void AsmWizardModel::setRobotRange(double dRMin, double dRMax) {
    if (m_def.stage.eKind != align::StageKind::Robot) return;   // 20261012 ZJH Q9a 只机械手有
    m_def.stage.robot.dRMin = dRMin;                           // 20261012 ZJH 合法与否交给第 1 步的校验（内 < 外、≤ 5000）
    m_def.stage.robot.dRMax = dRMax;  // 20261031 ZJH 外限
}

void AsmWizardModel::setTextChannels(const QStringList& lst) { m_lstTextChannels = lst; }   // 20261012 ZJH Q9a-T3 文本通道名
void AsmWizardModel::setIoDevices(const QStringList& lst) { m_lstIoDevices = lst; }           // 20261013 ZJH Q10a-T6 IO 设备名
void AsmWizardModel::setMotionDevices(const QStringList& lst) { m_lstMotionDevices = lst; }   // 20261014 ZJH Q11b-T4 运动设备名

QString AsmWizardModel::syncId() const { return m_def.sync.bIo ? QStringLiteral("io") : QStringLiteral("soft"); }   // 20261013 ZJH Q10a-T6

// 20261031 ZJH 相机同步：soft 软触发并行、io 硬触发同步，不合法的拒并说原因
bool AsmWizardModel::setSync(const QString& strId, const QString& strDevice, int nLine, int nPulseMs, QString* pWhy) {
    const QVector<assembly::AsmChoice> vec = syncChoices();     // 20261013 ZJH 目录（带能不能选）
    const assembly::AsmChoice* pC = findChoice(vec, strId);      // 20261013 ZJH 这个选项
    // 20261031 ZJH 目录里没有这种：拒
    if (!pC) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "没有这种相机同步：%1").arg(strId));
    if (!pC->bAvailable) return fail(pWhy, pC->strWhyNot);       // 20261013 ZJH 灰着的：说出处
    if (strId == QStringLiteral("soft")) {                       // 20261031 ZJH 软触发并行
        m_def.sync.bIo = false;   // 20261013 ZJH 软触发并行（设备、线号、脉宽留着：换回来还在）
        return true;              // 20261031 ZJH 切成了
    }
    // 20261014 ZJH Q10c-T4（裁定 Q10c-R7）：用着采集序列时不切硬触发同步（装配定义校验会拒，停手生效时整线装不上）。
    // 20261014 ZJH 评审 B-I2：只看现有的拍照阶段（关掉的工段留下的那一项不挡），并点名是哪几个阶段
    const QMap<int, QString> mapLive = m_def.liveAcqSequences();
    if (!mapLive.isEmpty()) {   // 20261014 ZJH 有阶段用着序列：不切
        QStringList lstShots;   // 20261014 ZJH 用着序列的阶段
        for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) lstShots << assembly::shotText(static_cast<assembly::AsmShot>(it.key()));   // 20261014 ZJH 收下阶段名（拍目标、复检 …）
        return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "%1用着采集序列：先在「采集序列」一行把它们改回基本，再切硬触发同步")   // 20261014 ZJH 点名阶段、说清先做什么
                              .arg(lstShots.join(QCoreApplication::translate("AsmWizardModel", "、"))));   // 20261014 ZJH 分隔号也译
    }
    // 20261031 ZJH IO 设备要在方案里
    if (!m_lstIoDevices.contains(strDevice)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "IO 设备「%1」不在方案里").arg(strDevice));
    // 20261031 ZJH 输出线必须接，不收负数
    if (nLine < 0) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输出线号不得为负"));
    // 20261014 ZJH Q10a 评审 B-S1：知道这块 IO 卡有几路输出时当场核线号（不然停手生效时装配失败、全部工位停）
    const int nOut = ioOutputCount(strDevice);   // 20261014 ZJH −1 = 不知道
    if (nOut >= 0 && nLine >= nOut) {            // 20261031 ZJH 知道路数且超出
        // 20261031 ZJH 拒：点名线号、设备与路数
        return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输出线 %1 超出 IO 设备「%2」的输出路数 %3（线号从 0 起）").arg(nLine).arg(strDevice).arg(nOut));
    }
    // 20261031 ZJH 脉宽只收 1–1000 ms
    if (nPulseMs < 1 || nPulseMs > 1000) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "脉宽要在 1–1000 ms"));
    m_def.sync.bIo = true;  // 20261031 ZJH 硬触发同步
    m_def.sync.strDevice = strDevice;  // 20261031 ZJH 打脉冲的 IO 设备
    m_def.sync.nLine = nLine;          // 20261031 ZJH 输出线号
    m_def.sync.nPulseMs = nPulseMs;    // 20261031 ZJH 脉宽
    m_syncMemo = m_def.sync;   // 20261014 ZJH Q10a 评审 B-I3 记下这一组
    return true;               // 20261031 ZJH 切成了
}

// 20261031 ZJH 机械手运动输出的 MOVE 模板
void AsmWizardModel::setRobotMove(const QString& strTemplate) {
    m_def.motion.robot.strMove = strTemplate.trimmed();   // 20261012 ZJH Q9a-T3 占位认不认得交给第 1 步的校验（原因行点名）
}

void AsmWizardModel::setRobotWaitDone(bool bWaitDone) { m_def.motion.robot.bWaitDone = bWaitDone; }   // 20261012 ZJH Q9a-T3 等到位行 / 轮询位姿

// 20261031 ZJH 机械手运动输出里恒定的 Z / Rx / Ry
void AsmWizardModel::setRobotConst(double dZ, double dRx, double dRy) {
    m_def.motion.robot.dZ = dZ;     // 20261012 ZJH Q9a-T3 恒定 Z（mm）
    m_def.motion.robot.dRx = dRx;   // 20261012 ZJH 恒定 Rx（度）
    m_def.motion.robot.dRy = dRy;   // 20261012 ZJH 恒定 Ry（度）
}

// 20261031 ZJH 触发来源：manual / plc / robot / io 四选一，不合法的拒并说原因
bool AsmWizardModel::setTrigger(const QString& strId, const QString& strChannel, QString* pWhy) {
    const QVector<assembly::AsmChoice> vec = triggerChoices();   // 20261011 ZJH 目录（带能不能选）
    const assembly::AsmChoice* pC = findChoice(vec, strId);       // 20261011 ZJH 这个选项
    // 20261031 ZJH 目录里没有这种：拒
    if (!pC) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "没有这个触发来源：%1").arg(strId));
    if (!pC->bAvailable) return fail(pWhy, pC->strWhyNot);       // 20261011 ZJH 灰着的：说出处
    // 20261011 ZJH PLC 通用映射：要方案里有的通道
    if (strId == QStringLiteral("plc")) {
        // 20261031 ZJH 通道不在方案里：拒并点名
        if (!m_lstChannels.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "通道「%1」不在方案里").arg(strChannel));
        m_def.plc.bEnabled = true;          // 20261011 ZJH 开
        m_def.plc.strChannel = strChannel;  // 20261011 ZJH 通道
        m_def.robotReq.bEnabled = false;    // 20261012 ZJH Q9a-T4 向导里一个来源
        m_def.io.bEnabled = false;          // 20261018 ZJH Q13e-T5 数字 I/O 也关
        return true;                        // 20261031 ZJH 切成了
    }
    // 20261012 ZJH Q9a-T4 机器人请求：要方案里的文本通道（与机械手运动输出同一条由定义校验拒，第 1 步原因行点名）
    if (strId == QStringLiteral("robot")) {
        // 20261031 ZJH 文本通道不在方案里：拒并点名
        if (!m_lstTextChannels.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "文本通道「%1」不在方案里").arg(strChannel));
        m_def.robotReq = m_robotReqMemo;           // 20261012 ZJH 关键字、回复模板从记忆里取（没设过 = 缺省口径）
        m_def.robotReq.bEnabled = true;            // 20261012 ZJH 开
        m_def.robotReq.strChannel = strChannel;    // 20261012 ZJH 文本通道
        m_def.plc.bEnabled = false;                // 20261012 ZJH 向导里一个来源
        m_def.io.bEnabled = false;                 // 20261018 ZJH Q13e-T5 数字 I/O 也关（线号留在记忆里）
        return true;                               // 20261018 ZJH 成功
    }
    // 20261018 ZJH Q13e-T5 数字 I/O（设计 R11）：要方案里的 IO 设备；线号从记忆里取，没设过 = 缺省（输入 0 → 按工段的缺省动作，
    // 输出 1 / 2 / 3 / 4 = 忙 / 完成 / OK / NG：输入输出不同号，假 IO 回环时不自己触发自己）
    if (strId == QStringLiteral("io")) {
        // 20261018 ZJH 选的设备不在方案 io.devices 里：拒并点名
        if (!m_lstIoDevices.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "IO 设备「%1」不在方案里").arg(strChannel));
        m_def.io = m_ioMemo;                       // 20261018 ZJH 上次的线号（没设过 = 缺省构造）
        m_def.io.bEnabled = true;                  // 20261018 ZJH 开
        m_def.io.strDevice = strChannel;           // 20261018 ZJH IO 设备
        if (m_def.io.vecActions.isEmpty()) m_def.io.vecActions = {assembly::AsmIoAction{assembly::asmIoDefaultAction(m_def), 0}};   // 20261018 ZJH 缺省动作线
        if (m_def.io.nBusy < 0 && m_def.io.nDone < 0 && m_def.io.nOk < 0 && m_def.io.nNg < 0) {   // 20261018 ZJH 一根都没接过：缺省握手线
            m_def.io.nBusy = 1;   // 20261018 ZJH 忙 = 输出 1
            m_def.io.nDone = 2;   // 20261018 ZJH 完成 = 输出 2
            m_def.io.nOk = 3;     // 20261018 ZJH OK = 输出 3
            m_def.io.nNg = 4;     // 20261018 ZJH NG = 输出 4（出错线缺省不接）
            // 20261018 ZJH Q13e 评审 A-I6：知道这块卡的输出路数时，超出路数的缺省线不接（小卡上不造出第 1 步走不下去的草稿）；
            // 忙、完成都不接了就把完成放在输出 0（PLC 总得有一根知道做完了）
            const int nOutCount = ioOutputCount(strChannel);   // 20261018 ZJH −1 = 不知道：缺省照旧
            if (nOutCount >= 0) {   // 20261018 ZJH 知道路数
                for (int* pLine : {&m_def.io.nBusy, &m_def.io.nDone, &m_def.io.nOk, &m_def.io.nNg}) {   // 20261018 ZJH 四根缺省线逐根看
                    if (*pLine >= nOutCount) *pLine = -1;   // 20261018 ZJH 超出路数：不接
                }
                // 20261018 ZJH 忙、完成都不接了、卡上至少有 1 路：完成用输出 0
                if (m_def.io.nBusy < 0 && m_def.io.nDone < 0 && nOutCount >= 1) m_def.io.nDone = 0;
            }
        }
        fitIoAction();                             // 20261018 ZJH 记忆里的动作这一版发不了就换
        m_ioMemo = m_def.io;                       // 20261018 ZJH 记下
        m_def.plc.bEnabled = false;                // 20261018 ZJH 向导里一个来源
        m_def.robotReq.bEnabled = false;           // 20261018 ZJH 机器人请求也关
        return true;                               // 20261018 ZJH 成功
    }
    m_def.plc.bEnabled = false;        // 20261011 ZJH 手动：PLC 命令字关（通道名留着，换回来还在）
    m_def.robotReq.bEnabled = false;   // 20261012 ZJH Q9a-T4 机器人请求也关
    m_def.io.bEnabled = false;         // 20261018 ZJH Q13e-T5 数字 I/O 也关（线号留在记忆里）
    return true;                       // 20261011 ZJH 成功
}

// 20261031 ZJH 运动输出：sim / plc / cyclic / plugin / robot，不合法的拒并说原因
bool AsmWizardModel::setMotion(const QString& strId, const QString& strChannel, QString* pWhy) {
    const QVector<assembly::AsmChoice> vec = motionChoices();   // 20261011 ZJH 目录
    const assembly::AsmChoice* pC = findChoice(vec, strId);      // 20261011 ZJH 这个选项
    // 20261031 ZJH 目录里没有这种：拒
    if (!pC) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "没有这个运动输出：%1").arg(strId));
    if (!pC->bAvailable) return fail(pWhy, pC->strWhyNot);      // 20261011 ZJH 灰着的：说原因
    if (m_def.motion.eKind == assembly::AsmMotionKind::Robot) m_robotMotionMemo = m_def.motion.robot;   // 20261012 ZJH Q9a-T3 离开（或重选）前记下协议
    rememberMotionChannel();   // 20261012 ZJH Q9a 评审 B-M1：离开前记下这种输出的通道
    // 20261011 ZJH PLC：要方案里有的通道
    if (strId == QStringLiteral("plc")) {
        // 20261031 ZJH 通道不在方案里：拒并点名
        if (!m_lstChannels.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "通道「%1」不在方案里").arg(strChannel));
        m_def.motion.eKind = assembly::AsmMotionKind::Plc;   // 20261011 ZJH PLC 通用映射
        m_def.motion.strChannel = strChannel;                // 20261011 ZJH 通道
        return true;  // 20261031 ZJH 切成了
    }
    // 20261014 ZJH Q11a-T5 周期交换：要方案里的字读写通道（同 PLC）；映射从记忆里取（没设过 = 缺省：输出 200、输入 220、32 位浮点、低字在前）
    if (strId == QStringLiteral("cyclic")) {
        // 20261014 ZJH 通道要在方案里
        if (!m_lstChannels.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "通道「%1」不在方案里").arg(strChannel));
        m_def.motion.eKind = assembly::AsmMotionKind::Cyclic;   // 20261014 ZJH 周期交换
        m_def.motion.strChannel = strChannel;                   // 20261014 ZJH 字读写通道
        m_def.motion.cyclic = m_cyclicMemo;                     // 20261014 ZJH 映射
        return true;   // 20261014 ZJH 选上了
    }
    // 20261014 ZJH Q11b-T4 运动插件：要方案里的运动设备；轴映射不在向导里改（方案 motion.axisMap，裁定 Q11b-R8）
    if (strId == QStringLiteral("plugin")) {
        // 20261031 ZJH 运动设备不在方案里：拒并点名
        if (!m_lstMotionDevices.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "运动设备「%1」不在方案里").arg(strChannel));
        m_def.motion.eKind = assembly::AsmMotionKind::Plugin;   // 20261014 ZJH 运动插件
        m_def.motion.strDevice = strChannel;                    // 20261014 ZJH 运动设备
        return true;  // 20261031 ZJH 切成了
    }
    // 20261012 ZJH Q9a-T3 机械手：要方案里的文本通道（平台是机械手由选项目录把关）
    if (strId == QStringLiteral("robot")) {
        // 20261031 ZJH 文本通道不在方案里：拒并点名
        if (!m_lstTextChannels.contains(strChannel)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "文本通道「%1」不在方案里").arg(strChannel));
        m_def.motion.eKind = assembly::AsmMotionKind::Robot;   // 20261012 ZJH 机械手文本协议
        m_def.motion.strChannel = strChannel;                  // 20261012 ZJH 文本通道
        m_def.motion.robot = m_robotMotionMemo;                // 20261012 ZJH 协议从记忆里取（没设过 = 缺省口径）
        return true;  // 20261031 ZJH 切成了
    }
    m_def.motion.eKind = assembly::AsmMotionKind::Sim;   // 20261011 ZJH 仿真
    return true;                                          // 20261011 ZJH 成功
}

// 20261018 ZJH Q13e-T5 数字 I/O 一行写进草稿（见头文件）：先全部核过，有一处不对就拒、草稿不动
bool AsmWizardModel::setIoLines(int nInLine, int nAction, int nBusy, int nDone, int nOk, int nNg, QString* pWhy) {
    if (!m_def.io.bEnabled) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "触发来源不是数字 I/O"));   // 20261018 ZJH 没选数字 I/O：线号无处可写
    if (nInLine < 0) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输入线号不得为负"));   // 20261018 ZJH 输入线必须接（不收 -1）
    const int nInCount = ioInputCount(m_def.io.strDevice);   // 20261018 ZJH Q13e 评审 B-M9：这块卡几路输入（−1 = 不知道，不核）
    if (nInCount >= 0 && nInLine >= nInCount) {   // 20261018 ZJH 知道路数、且超出
        // 20261018 ZJH 拒：点名线号、设备与路数
        return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输入线 %1 超出 IO 设备「%2」的输入路数 %3（线号从 0 起）")
                              .arg(QString::number(nInLine), m_def.io.strDevice, QString::number(nInCount)));
    }
    assembly::AsmAction eAction = assembly::AsmAction::None;   // 20261018 ZJH 要的动作
    // 20261018 ZJH 动作码不在 1–8：拒
    if (!assembly::actionFromInt(nAction, &eAction)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "动作码 %1 不认（1–%2）").arg(nAction).arg(assembly::kAsmMaxAction));
    QString strNa;   // 20261018 ZJH 发不了的原因
    if (!assembly::actionAvailable(m_def, eAction, &strNa)) return fail(pWhy, strNa);   // 20261018 ZJH 工段没生成：说怎么办
    // 20261018 ZJH 方案 io.actions 里别的动作线（向导不显示它们）不能与这根撞号
    for (int i = 1; i < m_def.io.vecActions.size(); ++i) {
        if (m_def.io.vecActions.at(i).nLine == nInLine) {   // 20261018 ZJH 撞号
            // 20261018 ZJH 拒并点名线号
            return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输入线 %1 已经分给了方案 io.actions 里的另一个动作").arg(nInLine));
        }
    }
    const int nOutCount = ioOutputCount(m_def.io.strDevice);   // 20261018 ZJH 这台卡几路输出（−1 = 不知道，不核）
    const QVector<QPair<QString, int>> vecOuts = {   // 20261018 ZJH 握手输出（名字只用于报错）
        // 20261031 ZJH 忙 / 完成 / OK / NG 用传入的线号，出错线取方案里现有的一起核
        {QCoreApplication::translate("AsmWizardModel", "忙"), nBusy}, {QCoreApplication::translate("AsmWizardModel", "完成"), nDone},
        {QStringLiteral("OK"), nOk}, {QStringLiteral("NG"), nNg}, {QCoreApplication::translate("AsmWizardModel", "出错"), m_def.io.nError}};
    QHash<int, QString> hashOut;   // 20261018 ZJH 已用的输出线 → 信号
    for (const auto& pr : vecOuts) {   // 20261018 ZJH 逐根核：不小于 -1、不超路数、不撞号（出错线取方案里的一起核）
        // 20261018 ZJH 小于 -1：不合法，拒
        if (pr.second < -1) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "「%1」的输出线 %2 不合法（-1 = 不接）").arg(pr.first).arg(pr.second));
        if (pr.second < 0) continue;   // 20261018 ZJH 不接
        if (nOutCount >= 0 && pr.second >= nOutCount) {   // 20261018 ZJH 知道路数、且超出
            // 20261018 ZJH 拒：点名线号、设备与路数
            return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输出线 %1 超出 IO 设备「%2」的输出路数 %3（线号从 0 起）").arg(pr.second).arg(m_def.io.strDevice).arg(nOutCount));
        }
        if (hashOut.contains(pr.second)) {   // 20261018 ZJH 这根已分给前面的信号
            // 20261018 ZJH 拒：点名线号与两个信号
            return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "输出线 %1 同时分给了「%2」和「%3」").arg(pr.second).arg(hashOut.value(pr.second), pr.first));
        }
        hashOut.insert(pr.second, pr.first);   // 20261018 ZJH 记下占用
    }
    // 20261018 ZJH 忙与完成都不接：PLC 没法知道这一单做完了，拒
    if (nBusy < 0 && nDone < 0) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "「忙」与「完成」至少要接一根：PLC 靠它们知道这一单做完了"));
    const assembly::AsmIoAction first{nAction, nInLine};   // 20261018 ZJH 第一根动作线
    if (m_def.io.vecActions.isEmpty()) m_def.io.vecActions.append(first);   // 20261018 ZJH 还没有：加成第一根
    else m_def.io.vecActions[0] = first;   // 20261018 ZJH 已有：只换第一根（别的动作线留着）
    m_def.io.nBusy = nBusy;   // 20261018 ZJH 握手输出
    m_def.io.nDone = nDone;   // 20261018 ZJH 完成
    m_def.io.nOk = nOk;       // 20261018 ZJH OK
    m_def.io.nNg = nNg;       // 20261018 ZJH NG
    m_ioMemo = m_def.io;      // 20261018 ZJH 记忆跟上
    return true;              // 20261018 ZJH 写进草稿了
}

// 20261018 ZJH Q13e-T5 第一根动作线能选的动作（见头文件）
QVector<assembly::AsmChoice> AsmWizardModel::ioActionChoices() const {
    QVector<assembly::AsmChoice> vec;   // 20261018 ZJH 1–8 按草稿的工段
    for (int n = static_cast<int>(assembly::AsmAction::Target); n <= assembly::kAsmMaxAction; ++n) {   // 20261018 ZJH 从拍目标（1）到上限（8）逐个列
        const auto e = static_cast<assembly::AsmAction>(n);   // 20261018 ZJH 这个动作
        QString strWhy;   // 20261018 ZJH 发不了的原因
        const bool bOk = assembly::actionAvailable(m_def, e, &strWhy);   // 20261018 ZJH 这一版草稿发不发得了
        vec << assembly::AsmChoice{QString::number(n), assembly::actionText(e), bOk, bOk ? QString() : strWhy};   // 20261018 ZJH 发不了的灰着、提示写原因
    }
    return vec;   // 20261018 ZJH 下拉的选项
}

// 20261018 ZJH Q13e-T5 换了模板 / 工段：第一根动作线的动作这一版发不了就换成缺省动作（见头文件）
void AsmWizardModel::fitIoAction() {
    if (m_def.io.vecActions.isEmpty()) return;   // 20261018 ZJH 没有动作线：不管
    assembly::AsmAction e = assembly::AsmAction::None;   // 20261018 ZJH 第一根的动作
    // 20261018 ZJH 认得、这一版发得了：不动（用户选的留着）
    if (assembly::actionFromInt(m_def.io.vecActions.at(0).nAction, &e) && assembly::actionAvailable(m_def, e, nullptr)) return;
    m_def.io.vecActions[0].nAction = assembly::asmIoDefaultAction(m_def);   // 20261018 ZJH 换成按工段的缺省动作
    if (m_def.io.bEnabled) m_ioMemo = m_def.io;   // 20261018 ZJH 开着时记忆跟上
}

// 20261031 ZJH 现在的触发来源：plc / robot / io / manual
QString AsmWizardModel::triggerId() const {
    if (m_def.plc.bEnabled) return QStringLiteral("plc");          // 20261011 ZJH PLC 命令字
    if (m_def.robotReq.bEnabled) return QStringLiteral("robot");   // 20261012 ZJH Q9a-T4 机器人请求
    if (m_def.io.bEnabled) return QStringLiteral("io");            // 20261018 ZJH Q13e-T5 数字 I/O
    return QStringLiteral("manual");                                // 20261011 ZJH 手动
}
// 20261014 ZJH Q11a-T5 整份写周期交换映射，记忆跟上
void AsmWizardModel::setCyclic(int nOutBase, int nInBase, assembly::AsmWordFormat eFormat, assembly::AsmWordOrder eOrder) {
    assembly::AsmCyclicDef& c = m_def.motion.cyclic;   // 20261014 ZJH Q11a-T5 草稿里的映射
    c.nOutBase = nOutBase;                             // 20261014 ZJH 输出块基址
    c.nInBase = nInBase;                               // 20261014 ZJH 输入块基址
    c.eFormat = eFormat;                               // 20261014 ZJH 数值格式
    c.eOrder = eOrder;                                 // 20261014 ZJH 字序
    m_cyclicMemo = c;                                  // 20261014 ZJH 记忆跟上（换走再换回来还在）
}

// 20261031 ZJH 现在的运动输出：plc / robot / cyclic / plugin / sim
QString AsmWizardModel::motionId() const {
    switch (m_def.motion.eKind) {  // 20261031 ZJH 按运动输出的种类
    case assembly::AsmMotionKind::Plc: return QStringLiteral("plc");       // 20261031 ZJH PLC 通用映射
    case assembly::AsmMotionKind::Robot: return QStringLiteral("robot");   // 20261012 ZJH Q9a-T3
    case assembly::AsmMotionKind::Cyclic: return QStringLiteral("cyclic");   // 20261014 ZJH Q11a 周期交换
    case assembly::AsmMotionKind::Plugin: return QStringLiteral("plugin");   // 20261014 ZJH Q11b 运动插件
    case assembly::AsmMotionKind::None:  // 20261031 ZJH 老定义读进来的「无」
    case assembly::AsmMotionKind::Sim: break;  // 20261031 ZJH 仿真：落到下面一起交回
    }
    return QStringLiteral("sim");   // 20261011 ZJH 仿真（读进来的「无」也按仿真显示）
}

// 20261031 ZJH 工艺模板与工段芯片的目录：只拾取时复检灰
QVector<assembly::AsmChoice> AsmWizardModel::templateChoices() const {
    QVector<assembly::AsmChoice> vec = assembly::asmTemplateChoices();   // 20261013 ZJH 四个都能选
    for (assembly::AsmChoice& c : vec) {  // 20261031 ZJH 逐项看
        // 20261013 ZJH Q9c-T6 只拾取时复检不可选（复检是贴完再拍对象）
        if (c.strId == QStringLiteral("recheck") && !m_def.hasCore()) {
            c.bAvailable = false;         // 20261031 ZJH 灰掉
            // 20261031 ZJH 说原因与出路
            c.strWhyNot = QCoreApplication::translate("AsmWizardModel", "只拾取没有复检段（复检是贴完再拍对象：先按引导对位或贴装）");
        }
    }
    return vec;  // 20261031 ZJH 交回目录
}
// 20261031 ZJH 运控平台目录：照搬装配层的
QVector<assembly::AsmChoice> AsmWizardModel::platformChoices() const { return assembly::asmPlatformChoices(); }
// 20261031 ZJH 安装方式目录：照搬装配层的
QVector<assembly::AsmChoice> AsmWizardModel::mountChoices() const { return assembly::asmMountChoices(); }
// 20261031 ZJH 触发来源目录：按方案里有没有字读写通道、文本通道、IO 设备灰掉
QVector<assembly::AsmChoice> AsmWizardModel::triggerChoices() const {
    // 20261012 ZJH Q9a-T4 机器人请求要文本通道；20261018 ZJH Q13e-T5 数字 I/O 要方案里有 IO 设备
    return assembly::asmTriggerChoices(!m_lstChannels.isEmpty(), !m_lstTextChannels.isEmpty(), !m_lstIoDevices.isEmpty());
}
QVector<assembly::AsmChoice> AsmWizardModel::syncChoices() const { return assembly::asmSyncChoices(!m_lstIoDevices.isEmpty()); }   // 20261013 ZJH Q10a-T6

// 20261014 ZJH Q10c-T4 采集序列的目录、阶段、读写
QVector<assembly::AsmChoice> AsmWizardModel::acqSequenceChoices() const {
    QVector<assembly::AsmChoice> vec = assembly::asmAcqSequenceChoices(m_mapAcqSeq, m_def.sync.bIo);   // 20261014 ZJH 基本 + 方案里的
    // 20261014 ZJH 评审 B-m5：草稿里用着、方案里已经没有的照实列出来（灰、说没有）——不然下拉显示「基本」、汇总却写着那条序列
    const QMap<int, QString> mapLive = m_def.liveAcqSequences();
    for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) {   // 20261014 ZJH 逐个现有阶段用的序列
        if (m_mapAcqSeq.contains(it.value())) continue;            // 20261014 ZJH 方案里有
        bool bListed = false;                                      // 20261014 ZJH 已经补过（两个阶段用同一条）
        for (const assembly::AsmChoice& c : vec) bListed = bListed || c.strId == it.value();   // 20261014 ZJH 目录里已有这一项
        if (!bListed) vec << assembly::AsmChoice{it.value(), it.value(), false, QCoreApplication::translate("AsmWizardModel", "方案里没有采集序列「%1」：在设备窗口「采集序列」页导入，或改回基本").arg(it.value())};   // 20261014 ZJH 补一项：灰、说方案里没有、给出路
    }
    return vec;   // 20261014 ZJH 交回
}
// 20261031 ZJH 草稿里有的拍照阶段
QVector<assembly::AsmShot> AsmWizardModel::acqShots() const { return assembly::asmAcqShots(m_def); }
// 20261031 ZJH 这个阶段用的采集序列，空 = 基本
QString AsmWizardModel::acqSequenceId(assembly::AsmShot eShot) const { return m_def.acqSequenceOf(eShot); }

// 20261031 ZJH 给一个拍照阶段选采集序列：空 = 基本，灰着的或没有的拒
bool AsmWizardModel::setAcqSequence(assembly::AsmShot eShot, const QString& strId, QString* pWhy) {
    const QVector<assembly::AsmChoice> vec = acqSequenceChoices();   // 20261014 ZJH 目录（带能不能选）
    const assembly::AsmChoice* pC = findChoice(vec, strId);           // 20261014 ZJH 这个选项
    // 20261031 ZJH 目录里没有：拒并点名
    if (!pC) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "方案里没有采集序列「%1」").arg(strId));
    if (!pC->bAvailable) return fail(pWhy, pC->strWhyNot);            // 20261014 ZJH 灰着的：说出处
    if (strId.isEmpty()) m_def.mapAcqSequences.remove(static_cast<int>(eShot));   // 20261014 ZJH 基本 = 不设
    else m_def.mapAcqSequences.insert(static_cast<int>(eShot), strId);            // 20261031 ZJH 记下这个阶段用的序列
    return true;  // 20261031 ZJH 选上了
}

// 20261031 ZJH 运动输出目录：按方案里的通道、运动设备与平台灰掉
QVector<assembly::AsmChoice> AsmWizardModel::motionChoices() const {
    // 20261012 ZJH Q9a-T3 机械手要平台是机械手、方案里有文本通道
    // 20261014 ZJH Q11b-T4 运动插件要方案里有运动设备
    return assembly::asmMotionChoices(!m_lstChannels.isEmpty(), !m_lstTextChannels.isEmpty(), m_def.stage.eKind == align::StageKind::Robot, !m_lstMotionDevices.isEmpty());
}

// 20261031 ZJH 「一键调优」按钮的状态：能不能用、为什么灰、能用时调哪几个
assembly::AsmChoice AsmWizardModel::autoTuneChoice(const QStringList& lstTunable, bool bHooked) const {
    assembly::AsmChoice c;                                                    // 20261011 ZJH 一键调优
    c.strId = QStringLiteral("autotune");  // 20261031 ZJH 选项键
    c.strLabel = QCoreApplication::translate("AsmWizardModel", "一键调优");       // 20261031 ZJH 按钮上的字
    c.bAvailable = false;                                                     // 20261012 ZJH Q5-T7：下面三种情况灰
    if (!bHooked) {   // 20261012 ZJH 组合根没给钩子（无界面的启动方式、用例）
        // 20261031 ZJH 说没接上的原因
        c.strWhyNot = QCoreApplication::translate("AsmWizardModel", "一键调优没接上：这种启动方式不带运行画面（拿不到各工位最近一帧）");
        return c;       // 20261031 ZJH 灰着交回
    }
    if (!created()) {   // 20261012 ZJH 还没建：位置工位都还没有
        c.strWhyNot = QCoreApplication::translate("AsmWizardModel", "先在第 1 步生成主干");  // 20261031 ZJH 指去第 1 步
        return c;                 // 20261031 ZJH 灰着交回
    }
    if (lstTunable.isEmpty()) {   // 20261012 ZJH 位置 / 记录工位里一个卡尺、找圆、拟合直线都没有
        // 20261031 ZJH 说没有可调的工具
        c.strWhyNot = QCoreApplication::translate("AsmWizardModel", "位置工位与记录工位里没有卡尺、找圆、拟合直线，没有可调的（Mark 点下面「去训练」）");
        return c;          // 20261031 ZJH 灰着交回
    }
    c.bAvailable = true;   // 20261012 ZJH 能调
    const QStringList lstShown = lstTunable.mid(0, 3);   // 20261012 ZJH 点名前三个，多的写「…」
    // 20261031 ZJH 说调几个、点名前三个，多的加省略号，并说调什么不调什么
    c.strWhyNot = QCoreApplication::translate("AsmWizardModel", "调 %1 个工具（%2%3）：按各工位最近一帧估阈值、极性、最小分数，ROI 不动；没拍过的工位跳过")
                      .arg(lstTunable.size())
                      .arg(lstShown.join(QCoreApplication::translate("AsmWizardModel", "、")),
                           lstTunable.size() > lstShown.size() ? QStringLiteral("…") : QString());   // i18n: skip（省略号）
    return c;  // 20261031 ZJH 交回能用的选项
}

// 20261031 ZJH 建成之后记下已建的名字并锁住
void AsmWizardModel::markCreated(const QString& strName) {
    m_strCreated = strName.trimmed();   // 20261011 ZJH 已建的名字
    m_strName = m_strCreated;           // 20261011 ZJH 名字锁住
    if (!m_lstStations.contains(m_strCreated)) m_lstStations << m_strCreated;   // 20261011 ZJH 方案里有它了
}

// 20261031 ZJH 从第 nStep 步往下走行不行，不行时写原因
bool AsmWizardModel::canAdvance(int nStep, QString* pWhy) const {
    // 20261011 ZJH 按步骤判
    switch (nStep) {
    case 1: {  // 20261031 ZJH 第 1 步：能不能生成主干
        // 20261011 ZJH 没相机：整步说「先加相机」
        if (m_lstCameras.isEmpty()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "方案里还没有相机：先在顶栏「设备」里加相机"));
        // 20261011 ZJH 名字（建过之后锁住，不再查）
        if (!created()) {
            // 20261031 ZJH 名字不能空
            if (m_strName.isEmpty()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "工位名不能为空"));
            for (const QString& strSt : m_lstStations) {  // 20261031 ZJH 逐个方案工位查撞名
                // 20261011 ZJH 同名
                if (strSt == m_strName) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "方案里已有工位「%1」：换个名字").arg(m_strName));
                // 20261011 ZJH 派生名撞：位置工位名「<名>·<位置>」会撞上它
                if (strSt.startsWith(m_strName + QStringLiteral("·"))) {
                    // 20261031 ZJH 拒：点名撞上的工位
                    return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "方案里已有工位「%1」：用「%2」建，位置工位名会撞——换个名字").arg(strSt, m_strName));
                }
            }
        }
        // 20261011 ZJH 定义：位置工位名按规则补上再校验（真建时 applyPositionTable 也这么补）
        const QString strAsm = created() ? m_strCreated : m_strName;   // 20261011 ZJH 工位名
        assembly::AssemblyDef d = m_def;                                // 20261011 ZJH 校验用副本
        for (assembly::AsmPosition& p : d.vecPositions) {               // 20261031 ZJH 逐个位置补位置工位名
            // 20261031 ZJH 没填的按「装配名·位置名」补上
            if (p.strStation.trimmed().isEmpty()) p.strStation = assembly::positionStationName(strAsm, p.strName);
        }
        if (!d.validate(pWhy)) return false;   // 20261011 ZJH 原因 validate 已写（点名位置或点号）
        // 20261011 ZJH 相机要在方案里
        for (const assembly::AsmPosition& p : m_def.vecPositions) {
            // 20261031 ZJH 拒：点名位置与相机
            if (!m_lstCameras.contains(p.strCamera)) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "拍照位置「%1」的相机「%2」不在方案里").arg(p.strName, p.strCamera));
        }
        // 20261012 ZJH Q9a 评审 B-M14：用到的通道要在方案里（原来通道从通信段删了，下拉照实显示、原因行仍说「改了就生效」，到装配时才报）
        auto missing = [pWhy](const QString& strWhat, const QString& strChannel) {
            // 20261031 ZJH 拒：点名哪一项的通道，指去通信段配上或换一条
            return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "%1的通道「%2」不在方案里：在方案通信段配上，或换一条").arg(strWhat, strChannel));
        };
        // 20261031 ZJH PLC 运动输出的通道不在方案里
        if (m_def.motion.eKind == assembly::AsmMotionKind::Plc && !m_lstChannels.contains(m_def.motion.strChannel)) {
            // 20261031 ZJH 点名运动输出
            return missing(QCoreApplication::translate("AsmWizardModel", "运动输出"), m_def.motion.strChannel);
        }
        // 20261031 ZJH 机械手运动输出的文本通道不在方案里
        if (m_def.motion.eKind == assembly::AsmMotionKind::Robot && !m_lstTextChannels.contains(m_def.motion.strChannel)) {
            // 20261031 ZJH 点名机械手运动输出
            return missing(QCoreApplication::translate("AsmWizardModel", "机械手运动输出"), m_def.motion.strChannel);
        }
        // 20261014 ZJH Q11a-T5 周期交换走字读写通道（同 PLC）
        if (m_def.motion.eKind == assembly::AsmMotionKind::Cyclic && !m_lstChannels.contains(m_def.motion.strChannel)) {
            // 20261014 ZJH 周期交换的通道不在方案里：点名
            return missing(QCoreApplication::translate("AsmWizardModel", "周期交换运动输出"), m_def.motion.strChannel);
        }
        // 20261014 ZJH Q11b-T4 运动插件的设备要在方案里（停手生效时装配才不会失败）
        if (m_def.motion.eKind == assembly::AsmMotionKind::Plugin && !m_lstMotionDevices.contains(m_def.motion.strDevice)) {
            // 20261031 ZJH 拒：点名运动设备，指去 motion.devices 配上或换一台
            return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "运动输出的运动设备「%1」不在方案里：在方案的 motion.devices 里配上，或换一台")
                                  .arg(m_def.motion.strDevice));
        }
        // 20261031 ZJH PLC 命令字的通道不在方案里
        if (m_def.plc.bEnabled && !m_lstChannels.contains(m_def.plc.strChannel)) {
            // 20261031 ZJH 点名 PLC 命令字
            return missing(QCoreApplication::translate("AsmWizardModel", "PLC 命令字"), m_def.plc.strChannel);
        }
        // 20261031 ZJH 机器人请求的文本通道不在方案里
        if (m_def.robotReq.bEnabled && !m_lstTextChannels.contains(m_def.robotReq.strChannel)) {
            // 20261031 ZJH 点名机器人请求
            return missing(QCoreApplication::translate("AsmWizardModel", "机器人请求"), m_def.robotReq.strChannel);
        }
        // 20261014 ZJH Q10c 评审 B-I2：现有拍照阶段用的采集序列要在方案里且没问题——停手生效时装配才不会失败（同上：失败会让全部工位停）
        {
            const QMap<int, QString> mapLive = m_def.liveAcqSequences();   // 20261014 ZJH 现有阶段用的序列
            for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) {   // 20261014 ZJH 逐个核
                const QString strShot = assembly::shotText(static_cast<assembly::AsmShot>(it.key()));   // 20261014 ZJH 阶段
                if (!m_mapAcqSeq.contains(it.value())) {   // 20261014 ZJH 方案里没有这条
                    return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "%1用的采集序列「%2」不在方案里：在设备窗口「采集序列」页导入，或改回基本").arg(strShot, it.value()));   // 20261014 ZJH 点名阶段与序列、给出路
                }
                const QStringList lstProb = m_mapAcqSeq.value(it.value());   // 20261014 ZJH 它的问题
                if (!lstProb.isEmpty()) {   // 20261014 ZJH 有问题
                    return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "%1用的采集序列「%2」有问题：%3").arg(strShot, it.value(), lstProb.first()));   // 20261014 ZJH 点名阶段、序列与第一条问题
                }
            }
        }
        // 20261014 ZJH Q10a 评审 B-S1：硬触发同步的设备要在方案里、线号要在这块 IO 卡的输出路数内——停手生效时装配才不会失败（失败会让全部工位停）
        if (m_def.sync.bIo) {
            if (!m_lstIoDevices.contains(m_def.sync.strDevice)) {   // 20261031 ZJH 同步设备不在方案的 IO 设备里
                // 20261031 ZJH 拒：点名设备，指去方案 io 段配上或换一台
                return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "硬触发同步的 IO 设备「%1」不在方案里：在方案 io 段配上，或换一台").arg(m_def.sync.strDevice));
            }
            const int nOut = ioOutputCount(m_def.sync.strDevice);   // 20261014 ZJH −1 = 不知道（没装配上）：不核
            if (nOut >= 0 && m_def.sync.nLine >= nOut) {            // 20261031 ZJH 知道路数且线号超出
                // 20261031 ZJH 拒：点名线号、设备与路数
                return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "硬触发同步的输出线 %1 超出 IO 设备「%2」的输出路数 %3（线号从 0 起）")
                                      .arg(m_def.sync.nLine).arg(m_def.sync.strDevice).arg(nOut));
            }
        }
        // 20261018 ZJH Q13e 评审 A-I6：数字 I/O 的设备要在方案里、线号要在这块卡的路数内——方案里读回的草稿可能是别处改过的；
        // 停手生效时装配才不会失败（失败会让全部工位停）
        if (m_def.io.bEnabled) {
            if (!m_lstIoDevices.contains(m_def.io.strDevice)) {   // 20261018 ZJH 设备不在方案里
                // 20261031 ZJH 拒：点名设备，指去方案 io 段配上或换一台
                return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "数字 I/O 的 IO 设备「%1」不在方案里：在方案 io 段配上，或换一台").arg(m_def.io.strDevice));
            }
            const int nIn = ioInputCount(m_def.io.strDevice);   // 20261018 ZJH −1 = 不知道（没装配上）：不核
            for (const assembly::AsmIoAction& a : m_def.io.vecActions) {   // 20261018 ZJH 每根动作线（方案里多的那几根也核）
                if (nIn >= 0 && a.nLine >= nIn) {   // 20261018 ZJH 超出输入路数
                    // 20261018 ZJH 拒：点名线号、设备与路数
                    return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "数字 I/O 的输入线 %1 超出 IO 设备「%2」的输入路数 %3（线号从 0 起）")
                                          .arg(QString::number(a.nLine), m_def.io.strDevice, QString::number(nIn)));
                }
            }
            const int nOut = ioOutputCount(m_def.io.strDevice);   // 20261018 ZJH −1 = 不知道：不核
            for (const int nLine : {m_def.io.nBusy, m_def.io.nDone, m_def.io.nOk, m_def.io.nNg, m_def.io.nError}) {   // 20261018 ZJH 五根握手线（-1 = 不接，自然不超）
                if (nOut >= 0 && nLine >= nOut) {   // 20261018 ZJH 超出输出路数
                    // 20261018 ZJH 拒：点名线号、设备与路数
                    return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "数字 I/O 的输出线 %1 超出 IO 设备「%2」的输出路数 %3（线号从 0 起）")
                                          .arg(QString::number(nLine), m_def.io.strDevice, QString::number(nOut)));
                }
            }
        }
        return true;   // 20261011 ZJH 可以生成主干
    }
    case 2:   // 20261031 ZJH 第 2 步：与下面两步同一条判据
    case 3:   // 20261031 ZJH 第 3 步（标定）：没标完也能往下走
    case 4:   // 20261026 ZJH P2-f2c：第 4 步（产品 Mark）同样——Mark 没训完也能去试跑那一步（试跑门会点名）
        // 20261011 ZJH 第 2、3 步：建了就能往下走（标定没做完也能往下走，第 3 步页面提示一句）
        if (!created()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "先按「下一步：生成主干」把工位建出来"));
        return true;  // 20261031 ZJH 已建：能往下走
    default:          // 20261031 ZJH 第 5 步及不认识的步号
        return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "已经是最后一步"));   // 20261011 ZJH 第 5 步之后没有了
    }
}

// 20261031 ZJH 去第 nStep 步：走到过的随时去，往前只许一步、上一步要放行且已建，去成交回真
bool AsmWizardModel::goTo(int nStep) {
    if (nStep < 1 || nStep > kSteps) return false;   // 20261011 ZJH 越界
    // 20261011 ZJH 走到过的：随时去
    if (nStep <= m_nReached) {
        m_nStep = nStep;  // 20261031 ZJH 只换当前步，最远步不变
        return true;      // 20261031 ZJH 去成了
    }
    // 20261011 ZJH 往前一步：上一步要能往下走，且第 2 步起要已经建了
    if (nStep != m_nReached + 1) return false;        // 20261011 ZJH 不能跳步
    if (!canAdvance(nStep - 1, nullptr)) return false;  // 20261031 ZJH 上一步还走不下去
    if (!created()) return false;                       // 20261031 ZJH 还没建：第 2 步起都不让去
    m_nStep = nStep;     // 20261011 ZJH 到了
    m_nReached = nStep;  // 20261011 ZJH 走到过的最远
    return true;         // 20261031 ZJH 走成了
}

QVector<AsmBoardColumn> AsmWizardModel::previewColumns() const { return asmBoardColumns(m_def); }   // 20261011 ZJH 与阶段板同一套列

// 20261031 ZJH 第 2 步的两个可选工段开关：闭环与复检
QVector<AsmWizardSection> AsmWizardModel::sections() const {
    AsmWizardSection loop;                                     // 20261011 ZJH 闭环段：这里能开关（20261013 ZJH Q9c-T6 只有引导对位能开关）
    loop.eSection = assembly::AsmSection::Loop;                // 20261031 ZJH 闭环段
    loop.strLabel = QCoreApplication::translate("AsmWizardModel", "闭环对位");  // 20261031 ZJH 开关上的字
    loop.bOn = m_def.hasLoop();  // 20261031 ZJH 草稿里闭环段生成没有
    loop.bEditable = m_def.strTemplate == assembly::kAsmTemplateGuide;      // 20261031 ZJH 只有引导对位能开关
    // 20261031 ZJH 说明按模板：贴装与只拾取说为什么没有，引导对位说关掉的后果
    loop.strNote = m_def.strTemplate == assembly::kAsmTemplatePlace ? QCoreApplication::translate("AsmWizardModel", "贴装不生成闭环段：零件放下后上看相机拍不到它")
                   : m_def.strTemplate == assembly::kAsmTemplatePick ? QCoreApplication::translate("AsmWizardModel", "只拾取没有闭环段")
                                                                     : QCoreApplication::translate("AsmWizardModel", "关掉：「全流程」发不了，PLC 用「计算」自己走位");
    AsmWizardSection recheck;                                  // 20261011 ZJH 复检段：随第 1 步的勾选
    recheck.eSection = assembly::AsmSection::Recheck;          // 20261031 ZJH 复检段
    recheck.strLabel = QCoreApplication::translate("AsmWizardModel", "复检");  // 20261031 ZJH 开关上的字
    recheck.bOn = m_def.hasRecheck();  // 20261031 ZJH 草稿里复检段生成没有
    recheck.bEditable = false;         // 20261031 ZJH 这里只显示，开关在第 1 步
    // 20261031 ZJH 说明：有核心段指去第 1 步勾，只拾取说没有复检段
    recheck.strNote = m_def.hasCore() ? QCoreApplication::translate("AsmWizardModel", "在第 1 步勾「复检」")
                                      : QCoreApplication::translate("AsmWizardModel", "只拾取没有复检段");
    return {loop, recheck};   // 20261011 ZJH 交回
}

// 20261031 ZJH 按草稿出第 3 步标定表
QVector<AsmWizardCalibRow> AsmWizardModel::calibRows(const QVector<AsmWizardCalibKey>& vecHave) const { return calibRowsOf(m_def, vecHave); }

// 20261031 ZJH 按给定定义与已有标定出第 3 步标定表：每台相机的用途行、旋转中心、手眼标定
QVector<AsmWizardCalibRow> AsmWizardModel::calibRowsOf(const assembly::AssemblyDef& def, const QVector<AsmWizardCalibKey>& vecHave) {
    // 20261011 ZJH 某台相机某个用途有没有标定
    // 20261014 ZJH Q10b 评审 B-S1 / A-I2：还要安装方式对得上（标定记录带安装方式，对不上 = 没标——同运行时 calibFor）
    auto have = [&vecHave, &def](const QString& strCam, assembly::AsmRole eRole) -> const AsmWizardCalibKey* {
        const assembly::AsmMount eMount = assembly::asmCameraMount(def, strCam);   // 20261014 ZJH 这台相机此刻的安装方式
        const QString strFp = assembly::asmCalibFingerprint(def, strCam);          // 20261026 ZJH P2-f2b：此刻的指纹
        for (const AsmWizardCalibKey& k : vecHave) {  // 20261031 ZJH 逐份已有标定找
            // 20261031 ZJH 相机、用途、安装方式都对上，且指纹没记或相同，才算标过
            if (k.strCamera == strCam && k.eRole == eRole && k.eMount == eMount && (k.strFp.isEmpty() || k.strFp == strFp)) return &k;
        }
        return nullptr;  // 20261031 ZJH 没有对得上的
    };
    // 20261014 ZJH Q10b 评审 B-S1：没标过的行，有一份按别的安装方式标的（安装方式改了）——说要重标
    auto noteStale = [&vecHave, &def](const QString& strCam, assembly::AsmRole eKey, AsmWizardCalibRow* pRow) {
        if (pRow->bDone) return;   // 20261014 ZJH 标过了
        const assembly::AsmMount eMount = assembly::asmCameraMount(def, strCam);  // 20261031 ZJH 这台相机此刻的安装方式
        const QString strFp = assembly::asmCalibFingerprint(def, strCam);   // 20261026 ZJH P2-f2b：此刻的指纹
        for (const AsmWizardCalibKey& k : vecHave) {                        // 20261031 ZJH 逐份已有标定找同相机同用途的
            if (k.strCamera != strCam || k.eRole != eKey) continue;         // 20261031 ZJH 别的相机或别的用途
            if (k.eMount != eMount) {  // 20261031 ZJH 安装方式对不上
                // 20261031 ZJH 状态前加一句要重标，点名旧的安装方式
                pRow->strStatus = QCoreApplication::translate("AsmWizardModel", "要重标：现有那份是按「%1」安装标的（安装方式改了，对不上）——%2")
                                      .arg(assembly::mountText(k.eMount), pRow->strStatus);
                return;                // 20261031 ZJH 说过了
            }
            if (!k.strFp.isEmpty() && k.strFp != strFp) {   // 20261026 ZJH P2-f2b：平台 / 标定方式改过
                // 20261031 ZJH 状态前加一句要重标
                pRow->strStatus = QCoreApplication::translate("AsmWizardModel", "要重标：运控平台或标定方式改过，现有那份对不上——%1").arg(pRow->strStatus);
                return;  // 20261031 ZJH 说过了
            }
        }
    };
    // 20261011 ZJH 这台相机有没有这个用途的位置
    auto hasRole = [&def](const QString& strCam, assembly::AsmRole eRole) {
        // 20261026 ZJH P2-g3 目标+对象按对象标（对象那份标定）
        return std::any_of(def.vecPositions.cbegin(), def.vecPositions.cend(), [&](const assembly::AsmPosition& p) {
            // 20261031 ZJH 这台相机有该用途的位置，问对象时目标+对象位置也算
            return p.strCamera == strCam && (p.eRole == eRole || (eRole == assembly::AsmRole::Object && p.eRole == assembly::AsmRole::TargetRef));
        });
    };
    QStringList lstCams;   // 20261011 ZJH 相机（位置表顺序、去重）
    for (const assembly::AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 按位置表顺序收相机
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 去重
    }
    QVector<AsmWizardCalibRow> rows;   // 20261011 ZJH 交回的行
    QStringList lstRotCams;            // 20261014 ZJH Q10b 评审 B-M3：眼在手上的相机（位置表顺序）
    bool bRotAllDone = true;           // 20261014 ZJH 它们的行都标过了
    bool bAnyObject = false;           // 20261011 ZJH 有管对象的相机（20261012 ZJH Q9b-T3 含用标定点标的只拍目标的相机）
    bool bAllObjectDone = true;        // 20261011 ZJH 管对象的相机都标过了（20261012 ZJH 同上：能标的相机都标过了）
    // 20261011 ZJH 每台相机：目标一行、对象一行（有这个用途的位置才有）
    for (const QString& strCam : lstCams) {
        const bool bHasObject = hasRole(strCam, assembly::AsmRole::Object);   // 20261011 ZJH 管对象
        const bool bHasCalibPos = hasRole(strCam, assembly::AsmRole::Calib);  // 20261012 ZJH Q9b-T3 有标定点
        // 20261014 ZJH Q10b-T6 随动 / 眼在手上的相机：标定看世界里固定的 Mark（标定点 > 目标 > 料），随 XY 的 D± 另看对象——每个生产用途一行，同一个说法
        const assembly::AsmMount eMount = assembly::asmCameraMount(def, strCam);
        if (eMount != assembly::AsmMount::Fixed) {          // 20261031 ZJH 随动或眼在手上的相机：另一套说法
            const assembly::AsmPosition* pSrc = calibSourceOf(def, strCam);   // 20261014 ZJH 九宫格看的
            const int nD = eMount == assembly::AsmMount::Follow ? assembly::asmCalibSourceDIndex(def, strCam) : 0;   // 20261014 ZJH 随 XY 的 D± 看的
            const bool bCan = pSrc != nullptr && nD >= 0;   // 20261014 ZJH 标得了
            QString strHow;   // 20261014 ZJH 没标过时的说法
            if (!pSrc) {      // 20261031 ZJH 没有世界里固定的 Mark：标不了
                // 20261031 ZJH 说要先加一个标定点，或给它一个目标 / 料位置
                strHow = QCoreApplication::translate("AsmWizardModel", "不能这样标：%1安装要一个世界里固定的 Mark——在第 1 步加一个标定点（桌面上固定的 Mark），或给它一个目标 / 料位置")
                             .arg(assembly::mountText(eMount));
            } else if (nD < 0) {  // 20261031 ZJH 随动缺随平台走的对象位置：D± 标不了
                // 20261031 ZJH 说还缺一个随平台走的对象位置
                strHow = QCoreApplication::translate("AsmWizardModel", "不能这样标：随动（只随 XY 平移）标 D± 还要一个随平台走的对象位置");
            } else if (eMount == assembly::AsmMount::Follow) {  // 20261031 ZJH 随动：九宫格与 D± 各用一个位置
                // 20261031 ZJH 点名九宫格与 D± 各用哪个位置
                strHow = QCoreApplication::translate("AsmWizardModel", "未做（随动：九宫格用「%1」、D± 用「%2」标）").arg(pSrc->strName, def.vecPositions.at(nD).strName);
            } else {  // 20261031 ZJH 眼在手上
                // 20261031 ZJH 点名标定用的位置
                strHow = QCoreApplication::translate("AsmWizardModel", "未做（眼在手上：用「%1」标）").arg(pSrc->strName);
            }
            // 20261014 ZJH 生产用途：有对象写对象、有目标写目标；只拍料的写料（读目标那份）
            QVector<assembly::AsmRole> vecUse;
            if (hasRole(strCam, assembly::AsmRole::Target)) vecUse << assembly::AsmRole::Target;   // 20261031 ZJH 有目标位置：出目标行
            if (bHasObject) vecUse << assembly::AsmRole::Object;  // 20261031 ZJH 管对象：出对象行
            const bool bPartOnly = vecUse.isEmpty() && hasRole(strCam, assembly::AsmRole::Part);   // 20261014 ZJH 只拍料
            if (bPartOnly) vecUse << assembly::AsmRole::Part;     // 20261031 ZJH 只拍料：出一行料
            // 20261031 ZJH 每个生产用途出一行，说法相同
            for (const assembly::AsmRole eUse : vecUse) {
                AsmWizardCalibRow r;   // 20261014 ZJH 这一行
                // 20261031 ZJH 标题：相机 · 用途
                r.strTitle = QCoreApplication::translate("AsmWizardModel", "%1 · %2").arg(strCam, roleWord(eUse));
                const AsmWizardCalibKey* pK = have(strCam, eUse == assembly::AsmRole::Part ? assembly::AsmRole::Target : eUse);   // 20261014 ZJH 料读目标那份
                r.bDone = pK != nullptr;  // 20261031 ZJH 找到对得上的标定就算标过
                r.bCanCalib = bCan;       // 20261031 ZJH 标不标得了跟这台相机走
                r.strStatus = pK ? doneText(*pK) : strHow;  // 20261031 ZJH 标过写残差与时刻，没标写说法
                if (bCan) {               // 20261031 ZJH 标得了的才算进旋转中心的统计
                    bAnyObject = true;    // 20261031 ZJH 有一台能标的相机
                    bAllObjectDone = bAllObjectDone && r.bDone;  // 20261031 ZJH 全都标过才算
                    fillBase(def, strCam, &r);   // 20261014 ZJH 基准位挂在九宫格看的那个位置上
                }
                noteStale(strCam, eUse == assembly::AsmRole::Part ? assembly::AsmRole::Target : eUse, &r);   // 20261014 ZJH Q10b 评审 B-S1
                if (eMount == assembly::AsmMount::FollowRot) {   // 20261014 ZJH Q10b 评审 B-M3：眼在手上的相机记下（手眼标定那一行用）
                    if (!lstRotCams.contains(strCam)) lstRotCams << strCam;  // 20261031 ZJH 记下这台眼在手上的相机
                    bRotAllDone = bRotAllDone && r.bDone;                    // 20261031 ZJH 手眼标定行要它们全标过
                }
                rows.push_back(r);  // 20261031 ZJH 收下这一行
            }
            continue;   // 20261014 ZJH 固定相机的说法不适用
        }
        if (hasRole(strCam, assembly::AsmRole::Target)) {  // 20261031 ZJH 固定相机拍目标：出目标行
            AsmWizardCalibRow r;                                                     // 20261011 ZJH 目标行
            // 20261031 ZJH 标题：相机 · 目标
            r.strTitle = QCoreApplication::translate("AsmWizardModel", "%1 · %2").arg(strCam, roleWord(assembly::AsmRole::Target));
            const AsmWizardCalibKey* pK = have(strCam, assembly::AsmRole::Target);   // 20261011 ZJH 标过没有
            if (!bHasObject && bHasCalibPos) {  // 20261031 ZJH 只拍目标、有标定点
                // 20261012 ZJH Q9b-T3 只拍目标、有标定点：动作 6 走位让平台 / 机械手带标定点的 Mark 进视野标它（存成目标那份）
                bAnyObject = true;
                r.bDone = pK != nullptr;     // 20261031 ZJH 找到对得上的标定就算标过
                // 20261031 ZJH 标过写残差与时刻，没标说用标定点标
                r.strStatus = pK ? doneText(*pK) : QCoreApplication::translate("AsmWizardModel", "未做（用标定点标：平台 / 机械手带 Mark 进这台相机的视野）");
                bAllObjectDone = bAllObjectDone && r.bDone;  // 20261031 ZJH 全都标过才算
                fillBase(def, strCam, &r);   // 20261012 ZJH 基准位挂在标定点上
            } else if (!bHasObject) {        // 20261031 ZJH 只拍目标、没有标定点
                // 20261011 ZJH 只拍目标：动作 6 走位看的是对象 Mark，这台相机看不到。20261012 ZJH Q9b-T3 改说加标定点
                r.bCanCalib = false;
                r.bDone = pK != nullptr;   // 20261011 ZJH 以前别的办法标过就照实说
                // 20261031 ZJH 标过照实写，没标说要先加标定点
                r.strStatus = pK ? doneText(*pK) : QCoreApplication::translate("AsmWizardModel", "不能这样标：这台相机只拍目标——在第 1 步加一个标定点（平台 / 机械手带一个 Mark 进这台相机的视野）");
            } else if (pK) {               // 20261031 ZJH 也管对象、已经标过
                r.bDone = true;            // 20261011 ZJH 随对象标过
                r.strStatus = doneText(*pK);  // 20261031 ZJH 写残差与时刻
            } else {                       // 20261031 ZJH 也管对象、还没标
                r.strStatus = QCoreApplication::translate("AsmWizardModel", "未做（随对象一起标）");  // 20261031 ZJH 目标那份随对象一起标
            }
            noteStale(strCam, assembly::AsmRole::Target, &r);   // 20261014 ZJH Q10b 评审 B-S1
            rows.push_back(r);  // 20261031 ZJH 收下目标行
        }
        // 20261013 ZJH Q9c-T6 只拍料（没有目标 / 对象位置）的相机：一行「料」——标定点标（存目标那份，料读它）；没有标定点标不了
        if (hasRole(strCam, assembly::AsmRole::Part) && !bHasObject && !hasRole(strCam, assembly::AsmRole::Target)) {
            AsmWizardCalibRow r;   // 20261013 ZJH 料行
            // 20261031 ZJH 标题：相机 · 料
            r.strTitle = QCoreApplication::translate("AsmWizardModel", "%1 · %2").arg(strCam, roleWord(assembly::AsmRole::Part));
            const AsmWizardCalibKey* pK = have(strCam, assembly::AsmRole::Target);   // 20261013 ZJH 料读目标那份
            r.bDone = pK != nullptr;  // 20261031 ZJH 找到对得上的标定就算标过
            if (bHasCalibPos) {       // 20261031 ZJH 有标定点：能标
                bAnyObject = true;    // 20261031 ZJH 算进旋转中心的统计
                // 20261031 ZJH 标过写残差与时刻，没标说用标定点标
                r.strStatus = pK ? doneText(*pK) : QCoreApplication::translate("AsmWizardModel", "未做（用标定点标：平台 / 机械手带 Mark 进这台相机的视野）");
                bAllObjectDone = bAllObjectDone && r.bDone;  // 20261031 ZJH 全都标过才算
                fillBase(def, strCam, &r);   // 20261013 ZJH 基准位挂在标定点上
            } else {  // 20261031 ZJH 没有标定点：标不了
                r.bCanCalib = false;         // 20261031 ZJH 「全部开始」不标它
                // 20261031 ZJH 标过照实写，没标说要先加标定点
                r.strStatus = pK ? doneText(*pK)
                                 : QCoreApplication::translate("AsmWizardModel", "不能这样标：这台相机只拍料——在第 1 步加一个标定点（平台 / 机械手带一个 Mark 进这台相机的视野）");
            }
            noteStale(strCam, assembly::AsmRole::Target, &r);   // 20261014 ZJH Q10b 评审 B-S1
            rows.push_back(r);  // 20261031 ZJH 收下料行
        }
        if (bHasObject) {       // 20261031 ZJH 管对象：出对象行
            bAnyObject = true;  // 20261031 ZJH 有管对象的相机
            AsmWizardCalibRow r;                                                     // 20261011 ZJH 对象行
            // 20261031 ZJH 标题：相机 · 对象
            r.strTitle = QCoreApplication::translate("AsmWizardModel", "%1 · %2").arg(strCam, roleWord(assembly::AsmRole::Object));
            const AsmWizardCalibKey* pK = have(strCam, assembly::AsmRole::Object);   // 20261011 ZJH 标过没有
            r.bDone = pK != nullptr;  // 20261031 ZJH 找到对得上的标定就算标过
            // 20261031 ZJH 标过写残差与时刻，没标写未做
            r.strStatus = pK ? doneText(*pK) : QCoreApplication::translate("AsmWizardModel", "未做");
            // 20261013 ZJH Q9b 评审 B-I3：这台相机有标定点时，标定来源静默换成了它——写明（对象位置的 Mark 不参与）
            if (const assembly::AsmPosition* pSrc = calibSourceOf(def, strCam); pSrc && pSrc->eRole == assembly::AsmRole::Calib) {
                // 20261031 ZJH 状态后补一句用的是哪个标定点
                r.strStatus += QCoreApplication::translate("AsmWizardModel", "（用标定点「%1」标）").arg(pSrc->strName);
            } else if (pSrc) {  // 20261031 ZJH 没有标定点：借的是产品 Mark
                // 20261026 ZJH P2-f2a（裁定 P2f2-1）：没有标定点（老方案 / 删了）——标定借产品 Mark：重训产品 Mark、换品种都可能挡住重标；写明并指去加标定点
                // 20261026 ZJH 评审次要 8：表满（16 个）时说先删一行
                r.strStatus += def.vecPositions.size() >= assembly::kAsmMaxPositions
                                   ? QCoreApplication::translate("AsmWizardModel", "（借用产品 Mark「%1」标：位置表已满 16 个，删一行再给这台相机加标定点，标定就与产品 Mark 无关）").arg(pSrc->strName)
                                   : QCoreApplication::translate("AsmWizardModel", "（借用产品 Mark「%1」标：在第 1 步给这台相机加一个标定点，标定就与产品 Mark 无关）").arg(pSrc->strName);
            }
            bAllObjectDone = bAllObjectDone && r.bDone;         // 20261031 ZJH 全都标过才算
            fillBase(def, strCam, &r);   // 20261012 ZJH Q9b-T3 基准位挂在标定用的位置上（标定点优先）
            noteStale(strCam, assembly::AsmRole::Object, &r);   // 20261014 ZJH Q10b 评审 B-S1
            rows.push_back(r);           // 20261031 ZJH 收下对象行
        }
    }
    // 20261011 ZJH 旋转中心：随平台标定一起出（管对象的相机都标过 = 出了）
    AsmWizardCalibRow rot;
    rot.strTitle = QCoreApplication::translate("AsmWizardModel", "旋转中心");  // 20261031 ZJH 行标题
    rot.bDone = bAnyObject && bAllObjectDone;  // 20261031 ZJH 有能标的相机且都标过才算出了
    // 20261031 ZJH 状态：已出或未做
    rot.strStatus = rot.bDone ? QCoreApplication::translate("AsmWizardModel", "已出（随平台标定）") : QCoreApplication::translate("AsmWizardModel", "未做（随平台标定一起出）");
    rows.push_back(rot);                       // 20261031 ZJH 收下旋转中心行
    // 20261011 ZJH 手眼标定。20261012 ZJH Q9a 评审 B-M8：Q9a 之后平台可以就是机械手，原来「机械手平台才有」自相矛盾——改说 Q9b 提供
    AsmWizardCalibRow he;
    he.strTitle = QCoreApplication::translate("AsmWizardModel", "手眼标定");  // 20261031 ZJH 行标题
    he.bCanCalib = false;  // 20261031 ZJH 这一行不单独标
    // 20261012 ZJH Q9b-T3 眼在手外的手眼标定就是上面的平台标定（机械手平台用读回轴位拟合）；眼在手上在 Q10（裁定 Q9b-R1）。
    // 20261013 ZJH Q9b 评审 B-M6：给现场看的字不写路线代号
    // 20261014 ZJH Q10b-T6 眼在手上已能标：第 1 步把那台相机的安装方式选「眼在手上」
    // 20261014 ZJH Q10b 评审 B-M3：有眼在手上的相机时点名它们（它们那几行就是手眼标定，标过算做了）；没有时说怎么选
    if (!lstRotCams.isEmpty()) {
        he.bDone = bRotAllDone;  // 20261031 ZJH 眼在手上的相机都标过才算做了
        // 20261031 ZJH 点名眼在手上的相机，说上面这几行就是手眼标定
        he.strStatus = QCoreApplication::translate("AsmWizardModel", "眼在手上（%1）：上面这几台相机的标定就是手眼标定（手眼偏置 = 标定里的 B，按世界里固定的 Mark 标）；"
                                                                     "眼在手外的相机：上面的标定就是手眼标定")
                           .arg(lstRotCams.join(QCoreApplication::translate("AsmWizardModel", "、")));
    } else {  // 20261031 ZJH 没有眼在手上的相机
        // 20261031 ZJH 说眼在手外怎么算、眼在手上怎么选
        he.strStatus = QCoreApplication::translate("AsmWizardModel", "眼在手外：上面的标定就是手眼标定（机械手平台用读回轴位拟合）；眼在手上：第 1 步把那台相机的安装选「眼在手上」，上面的标定看世界里固定的 Mark");
    }
    rows.push_back(he);  // 20261031 ZJH 收下手眼标定行
    return rows;   // 20261011 ZJH 交回
}

// 20261031 ZJH 第 5 步「完成」能不能按：要已建且试跑过
bool AsmWizardModel::canFinish(QString* pWhy) const {
    if (!created()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "先按「下一步：生成主干」把工位建出来"));        // 20261011 ZJH 还没建
    if (m_vecTrial.isEmpty()) return fail(pWhy, QCoreApplication::translate("AsmWizardModel", "先试跑一次（只拍照与计算，不下发运动）"));   // 20261011 ZJH 还没试跑
    return true;   // 20261011 ZJH 可以完成
}

// 20261031 ZJH 按位置名设标定基准位
bool AsmWizardModel::setCalibBase(const QString& strPosition, const align::Axis3& axis) {
    for (assembly::AsmPosition& p : m_def.vecPositions) {  // 20261031 ZJH 逐行找这个位置
        if (p.strName != strPosition) continue;   // 20261012 ZJH 别的位置
        p.bCalibBase = true;                      // 20261012 ZJH 设上
        p.axisCalibBase = axis;                   // 20261031 ZJH 记下基准位的轴位
        return true;                              // 20261012 ZJH 改了
    }
    return false;   // 20261012 ZJH 没有这个位置
}

// 20261031 ZJH 按位置名清标定基准位
bool AsmWizardModel::clearCalibBase(const QString& strPosition) {
    for (assembly::AsmPosition& p : m_def.vecPositions) {  // 20261031 ZJH 逐行找这个位置
        if (p.strName != strPosition) continue;   // 20261012 ZJH 别的位置
        p.bCalibBase = false;                     // 20261012 ZJH 回到共用当前位姿
        p.axisCalibBase = align::Axis3{};         // 20261031 ZJH 轴位回缺省
        return true;                              // 20261012 ZJH 改了
    }
    return false;   // 20261012 ZJH 没有这个位置
}

// 20261031 ZJH 第 nRow 行换成 eRole 后的缺省名：用户起过的名字或名字没变都交回空
QString AsmWizardModel::defaultNameAfterRole(int nRow, assembly::AsmRole eRole, int nPoint) const {
    if (nRow < 0 || nRow >= m_def.vecPositions.size()) return QString();   // 20261013 ZJH 越界
    const QString strNow = m_def.vecPositions.at(nRow).strName;           // 20261013 ZJH 现在的名字
    // 20261013 ZJH 缺省名字的样子（数据，不译）：目标N / 对象N / 标定点k / 位置k；20261013 ZJH Q9c-T6 加料k
    static const QRegularExpression s_reDefault(QStringLiteral("^(目标|对象|标定点|料|上料|位置)\\d+$"));   // i18n: skip（位置名是数据；20261026 ZJH P2-g3 加上料）
    if (!s_reDefault.match(strNow).hasMatch()) return QString();          // 20261013 ZJH 用户起过的名字：不动
    // 20261031 ZJH 名字被别的行占了没有
    auto taken = [this, nRow](const QString& str) {
        for (int i = 0; i < m_def.vecPositions.size(); ++i) {                        // 20261031 ZJH 逐行看，跳过自己这一行
            if (i != nRow && m_def.vecPositions.at(i).strName == str) return true;   // 20261013 ZJH 别的行占着
        }
        return false;  // 20261031 ZJH 没人占
    };
    QString strNew;   // 20261013 ZJH 新名字
    if (eRole == assembly::AsmRole::Calib) {           // 20261031 ZJH 换成标定点
        for (int k = 1;; ++k) {   // 20261013 ZJH 「标定点k」第一个空着的
            strNew = QStringLiteral("标定点%1").arg(k);   // i18n: skip（位置名是数据）
            if (!taken(strNew)) break;                 // 20261031 ZJH 空着：就用它
        }
    } else if (eRole == assembly::AsmRole::TargetRef) {  // 20261031 ZJH 换成目标+对象
        // 20261026 ZJH P2-g3 目标+对象：「上料k」（k = 点号）；占了用「位置k」
        strNew = QStringLiteral("上料%1").arg(nPoint);   // i18n: skip（位置名是数据）
        for (int k = 1; taken(strNew); ++k) strNew = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据）
    } else if (eRole == assembly::AsmRole::Part) {    // 20261031 ZJH 换成料
        // 20261013 ZJH Q9c-T6 料：「料k」（k = Mark 序号）；占了用「位置k」
        strNew = QStringLiteral("料%1").arg(nPoint);   // i18n: skip（位置名是数据）
        for (int k = 1; taken(strNew); ++k) strNew = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据）
    } else {  // 20261031 ZJH 换成目标或对象
        strNew = (eRole == assembly::AsmRole::Target ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(nPoint);   // i18n: skip（位置名是数据）
        for (int k = 1; taken(strNew); ++k) strNew = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据）
    }
    return strNew == strNow ? QString() : strNew;   // 20261013 ZJH 没变：交回空
}

// 20261031 ZJH 第 nIndex 行的缺省：按草稿现有的行推算用途、点号、名字与相机
assembly::AsmPosition AsmWizardModel::newRow(int nIndex) const {
    // 20261012 ZJH Q9b-T3 按现有的目标 / 对象行推算（标定点不配对，不占「两行一个点」的位子）
    (void)nIndex;      // 20261012 ZJH 加在表尾（下标只用来认「第几行」，推算看现有行）
    // 20261013 ZJH Q9c-T6 只拾取：加的是料（下一个空着的 Mark 序号）；两个都有了加标定点（料盘相机要靠它标）
    if (!m_def.hasCore()) {
        const int nMark = assembly::asmPairPoint(m_def, -1, assembly::AsmRole::Part);   // 20261013 ZJH 第一个没用的序号（都用了给 2）
        // 20261031 ZJH 料的 Mark 是不是都有了
        const bool bBoth = std::count_if(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(),
                                         [](const assembly::AsmPosition& q) { return q.eRole == assembly::AsmRole::Part; }) >= assembly::kAsmMaxPartMarks;
        if (!bBoth) return partRow(nMark);      // 20261031 ZJH 还缺 Mark：加一行料
        assembly::AsmPosition c = partRow(1);   // 20261013 ZJH 借料的相机挑法；改成标定点
        c.eRole = assembly::AsmRole::Calib;     // 20261031 ZJH 改成标定点
        c.nPoint = 0;  // 20261031 ZJH 标定点不配对、没有点号
        for (const assembly::AsmPosition& q : m_def.vecPositions) {   // 20261013 ZJH 标定点放在料盘相机上
            if (q.eRole == assembly::AsmRole::Part) { c.strCamera = q.strCamera; break; }  // 20261031 ZJH 跟料行的相机
        }
        for (int k = 1;; ++k) {   // 20261013 ZJH 「标定点k」第一个空着的
            c.strName = QStringLiteral("标定点%1").arg(k);   // i18n: skip（位置名是数据）
            // 20261031 ZJH 这个名字没被占：就用它
            if (std::none_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(), [&c](const assembly::AsmPosition& q) { return q.strName == c.strName; })) break;
        }
        return c;  // 20261031 ZJH 交回标定点行
    }
    // 20261026 ZJH P2-g4 表里有目标+对象（上料定位）：加的也是目标+对象（下一个空着的点号、跟第一行目标+对象的相机）
    for (const assembly::AsmPosition& q : m_def.vecPositions) {
        if (q.eRole != assembly::AsmRole::TargetRef) continue;          // 20261031 ZJH 只看目标+对象行
        assembly::AsmPosition r;                                        // 20261026 ZJH 新的一行
        r.eRole = assembly::AsmRole::TargetRef;  // 20261031 ZJH 目标+对象
        r.nPoint = assembly::asmPairPoint(m_def, -1, assembly::AsmRole::TargetRef);  // 20261031 ZJH 下一个空着的点号
        r.strCamera = q.strCamera;               // 20261031 ZJH 跟这一行的相机
        r.eMount = q.eMount;                     // 20261031 ZJH 安装方式也跟着
        r.strName = QStringLiteral("上料%1").arg(r.nPoint);             // i18n: skip（位置名是数据）
        // 20261031 ZJH 名字被占了就换「位置k」第一个空着的
        for (int k = 1; std::any_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(), [&r](const assembly::AsmPosition& x) { return x.strName == r.strName; }); ++k) {
            r.strName = QStringLiteral("位置%1").arg(k);                // i18n: skip（位置名是数据）
        }
        return r;   // 20261026 ZJH 交回
    }
    int nPaired = 0;   // 20261012 ZJH 目标 / 对象行数（20261013 ZJH Q9c-T6 料也不算：它的点号是 Mark 序号）
    for (const assembly::AsmPosition& q : m_def.vecPositions) {                        // 20261031 ZJH 数目标 / 对象行
        // 20261031 ZJH 目标与对象各算一行，标定点与料不算
        if (q.eRole == assembly::AsmRole::Target || q.eRole == assembly::AsmRole::Object) ++nPaired;
    }
    assembly::AsmPosition p;                                                           // 20261011 ZJH 新行
    p.nPoint = std::min(nPaired / 2 + 1, assembly::kAsmMaxPoints);                      // 20261011 ZJH 两行一个点
    p.eRole = nPaired % 2 == 0 ? assembly::AsmRole::Target : assembly::AsmRole::Object;  // 20261011 ZJH 先目标后对象
    // 20261011 ZJH 名字：「目标N」/「对象N」；表里已有（用户改过名）就用「位置k」第一个空着的
    auto taken = [this](const QString& str) {
        // 20261031 ZJH 表里有同名的行
        return std::any_of(m_def.vecPositions.cbegin(), m_def.vecPositions.cend(), [&str](const assembly::AsmPosition& q) { return q.strName == str; });
    };
    QString strName = (p.eRole == assembly::AsmRole::Target ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p.nPoint);   // i18n: skip（位置名是数据）
    for (int k = 1; taken(strName); ++k) strName = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据）
    p.strName = strName;  // 20261031 ZJH 定下名字
    // 20261011 ZJH 相机：按点号在方案的相机里轮换（点 1 → 第一台、点 2 → 第二台…）
    if (!m_lstCameras.isEmpty()) p.strCamera = m_lstCameras.at((p.nPoint - 1) % m_lstCameras.size());
    return p;   // 20261011 ZJH 交回
}

}  // namespace quartz::ui
