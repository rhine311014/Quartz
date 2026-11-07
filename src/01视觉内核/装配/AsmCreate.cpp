// 20261011 ZJH Q2e-T3 新建 / 删除装配工位与向导的选项目录（见头文件）
#include "AsmCreate.h"
#include <algorithm>   // 20261026 ZJH P2-f2a std::any_of / none_of（评审次要 10：不靠 Qt 头传递包含）

#include "AsmSlots.h"   // kRecordOwnerKey：记录工位的归属
#include "Audit.h"      // 新建 / 删除记审计
#include "Solution.h"
#include "Station.h"    // isAssemblyStation
#include "TowerLight.h"   // 20261018 ZJH Q13e 评审 B-I4：塔灯的线（IO 线占用核对）
#include <QCoreApplication>
#include <QHash>        // 20261012 ZJH Q9a 评审 A-I2：文本通道 → 占用方
#include <QRegularExpression>   // 20261107 ZJH S1 认缺省位置名（重排时缺省名跟着用途换）
#include <QSet>         // 20261107 ZJH S1 重排：已占的位置名 / 位置工位名、用到的相机

namespace quartz::assembly {

namespace {

// 20261011 ZJH 失败出口：写原因、返回 false
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261011 ZJH 调用方要原因才写
    return false;               // 20261011 ZJH 统一返回失败
}

// 20261011 ZJH 一个选项（能选的不带原因）
AsmChoice choice(const QString& strId, const QString& strLabel, bool bAvailable, const QString& strWhyNot) {
    AsmChoice c;                 // 20261011 ZJH 交回的选项
    c.strId = strId;             // 20261011 ZJH 键
    c.strLabel = strLabel;       // 20261011 ZJH 显示名
    c.bAvailable = bAvailable;   // 20261011 ZJH 能不能选
    c.strWhyNot = bAvailable ? QString() : strWhyNot;   // 20261011 ZJH 能选的不留原因
    return c;                    // 20261011 ZJH 交回
}

// 20261011 ZJH 「后续段提供」的原因文字（灰掉的选项统一这么说）
QString laterText(const QString& strWhat, const QString& strStage) {
    return QCoreApplication::translate("AsmCreate", "%1在 %2 提供").arg(strWhat, strStage);  // 20261031 ZJH 拼出「某功能在某阶段提供」
}

// 20261011 ZJH 没有通信通道时 PLC 类选项的原因（通道只能在方案的通信段里配，界面上没有入口——照实说）
// 20261107 ZJH 用户 11-07「这里改不了」：⑤ 页两个下拉末尾有了「新建 PLC 通道…」——原因改成指那里（不再叫人去改方案文件）
QString noChannelText() {
    return QCoreApplication::translate("AsmCreate", "方案里还没有 PLC 通道：选下拉末尾的「新建 PLC 通道…」建一条");  // 20261107 ZJH 返回原因文字
}

// 20261012 ZJH Q9a-T3 没有文本通道时「机械手」运动输出的原因（同上：通道只能在方案的通信段里配）
QString noTextChannelText() {
    // 20261031 ZJH 返回原因文字
    return QCoreApplication::translate("AsmCreate", "方案里还没有文本通道：先在方案的通信段（comm）里配一条 protocol.type = text 的通道（连机械手控制器）");
}

// 20261011 ZJH 拍照位置表的一句话（审计用，照旧中文）：「目标1(相机1)、对象1(相机1)」
QString positionsText(const AssemblyDef& def) {
    QStringList lst;   // 20261011 ZJH 每行一段
    for (const AsmPosition& p : def.vecPositions) lst << QStringLiteral("%1(%2)").arg(p.strName, p.strCamera);   // i18n: skip（审计照旧中文）
    return lst.join(QStringLiteral("、"));   // i18n: skip（审计照旧中文）
}

// 20261011 ZJH Q4-T6 平台的一句话（审计用，照旧中文）：XYθ「X+ Y− D−」；UVW「UVW(X1X2Y 固定滑块 允许 ±10°)」；θXY「θXY X+ Y− θ−」
QString platformText(const AssemblyDef& def) {
    auto sign = [](int n) { return n > 0 ? QStringLiteral("+") : QStringLiteral("−"); };   // 20261011 ZJH 轴向写成 + / −
    switch (def.stage.eKind) {  // 20261031 ZJH 按平台种类写
    case align::StageKind::Xyd:  // 20261031 ZJH XYθ 平台：三根轴的轴向
        return QStringLiteral("X%1 Y%2 D%3").arg(sign(def.platform.sign.nX), sign(def.platform.sign.nY), sign(def.platform.sign.nD));   // i18n: skip（审计照旧中文）
    case align::StageKind::Dxy:  // 20261031 ZJH θXY 平台：三根轴的轴向
        return QStringLiteral("θXY X%1 Y%2 θ%3").arg(sign(def.stage.dxySign.nX), sign(def.stage.dxySign.nY), sign(def.stage.dxySign.nD));   // i18n: skip（审计照旧中文）
    case align::StageKind::Robot: {  // 20261031 ZJH 机械手
        // 20261012 ZJH Q9a 机械手：「机械手 X+ Y− Rz− 基座(x, y) 范围 a–b mm」（数按 10 位有效数字写，改一点也看得出）
        const align::RobotParam& r = def.stage.robot;                                   // 20261012 ZJH 机械手参数
        auto num10 = [](double d) { return QString::number(d, 'g', 10); };             // 20261012 ZJH 数的写法
        return QStringLiteral("机械手 X%1 Y%2 Rz%3 基座(%4, %5) 范围 %6–%7 mm")   // i18n: skip（审计照旧中文）
            .arg(sign(r.sign.nX), sign(r.sign.nY), sign(r.sign.nD), num10(r.vBase.dX), num10(r.vBase.dY), num10(r.dRMin), num10(r.dRMax));
    }
    case align::StageKind::Uvw:                 // 20261031 ZJH UVW 平台写在下面
        break;
    }
    const align::UvwParam& u = def.stage.uvw;   // 20261011 ZJH UVW
    // 20261031 ZJH UVW 构型名
    const QString strLayout = u.eLayout == align::UvwLayout::XY1Y2 ? QStringLiteral("XY1Y2")
                              : (u.eLayout == align::UvwLayout::X1X2Y1Y2 ? QStringLiteral("X1X2Y1Y2") : QStringLiteral("X1X2Y"));
    const QString strSlider = u.eSlider == align::UvwSlider::Moving ? QStringLiteral("移动滑块") : QStringLiteral("固定滑块");   // i18n: skip（审计照旧中文）
    // 20261012 ZJH Q4 评审 B-4：各轴「名(x, y, ±)」与四轴门限都写进去——比较认得出的改动（连接点、σ、门限），审计也要记得下来；
    // 数按 10 位有效数字写（只改 0.0001 mm 也看得出）
    auto num = [](double d) { return QString::number(d, 'g', 10); };
    const int nAxes = align::stageAxisCount(def.stage);   // 20261012 ZJH 实轴根数
    QStringList lstAxes;                                   // 20261012 ZJH 每根一段
    for (int i = 0; i < nAxes; ++i) {                      // 20261031 ZJH 逐根实轴，边界为轴数
        const align::UvwAxis& a = u.arrAxis[static_cast<std::size_t>(i)];  // 20261031 ZJH 这根轴的参数
        lstAxes << QStringLiteral("%1(%2, %3, %4)").arg(QString::fromStdString(align::stageAxisName(def.stage, i)), num(a.vLink.dX), num(a.vLink.dY), sign(a.nSigma));   // i18n: skip（审计照旧中文）
    }
    QString str = QStringLiteral("UVW(%1 %2 允许 ±%3° %4").arg(strLayout, strSlider, num(u.dMaxDeg), lstAxes.join(QLatin1Char(' ')));   // i18n: skip（审计照旧中文）
    if (nAxes == 4) str += QStringLiteral(" 四轴门限 %1 mm").arg(num(u.dAgreeMm));   // i18n: skip（审计照旧中文）
    return str + QLatin1Char(')');  // 20261031 ZJH 补上右括号
}

// 20261012 ZJH Q9a 评审 B-I3：机械手文本协议的摘要（审计用，照旧中文）——模板原文、到位方式、恒定 Z / Rx / Ry 与其余协议字段，数按 10 位有效数字写。
// 原来只写「机械手(arm1)」：只改协议（模板、Z、到位方式）时改前改后一模一样，整份重装了、真机按新姿态走，审计却一条没有
QString robotMotionText(const AsmRobotMotionDef& r) {
    auto num10 = [](double d) { return QString::number(d, 'g', 10); };   // 20261012 ZJH 数的写法
    // 20261012 ZJH 逐段拼（不链式 arg：模板是用户写的，里面带「%1」一类会被后面的 arg 串改，同 Q8 评审 A-M7）
    QStringList lst;   // 20261012 ZJH 一段一项
    lst << QStringLiteral("模板「") + r.strMove + QStringLiteral("」")                                               // i18n: skip（审计照旧中文）
        << (r.bWaitDone ? QStringLiteral("等到位行") : QStringLiteral("轮询到位"))                                    // i18n: skip（审计照旧中文）
        << QStringLiteral("Z ") + num10(r.dZ) << QStringLiteral("Rx ") + num10(r.dRx) << QStringLiteral("Ry ") + num10(r.dRy)
        << QStringLiteral("关键字 ") + QStringList{r.strAck, r.strError, r.strDone, r.strGetPos, r.strPos}.join(QLatin1Char('/'))   // i18n: skip（审计照旧中文）
        << QStringLiteral("字段 ") + r.strPosFields                                                                    // i18n: skip（审计照旧中文）
        << QStringLiteral("小数 ") + QString::number(r.nDecimals)                                                       // i18n: skip（审计照旧中文）
        << QStringLiteral("门限 ") + num10(r.dInPosMm) + QStringLiteral(" mm ") + num10(r.dInPosDeg) + QStringLiteral("°")   // i18n: skip（审计照旧中文）
        << QStringLiteral("应答 ") + QString::number(r.nAckTimeoutMs) + QStringLiteral(" ms 轮询 ") + QString::number(r.nPollMs) + QStringLiteral(" ms");   // i18n: skip（审计照旧中文）
    return lst.join(QLatin1Char(' '));   // 20261012 ZJH 空格连起来
}

// 20261012 ZJH Q9a 评审 B-I3：机器人请求的摘要（关键字与两个回复模板；逐段拼，理由同上）
QString robotReqText(const AsmRobotReqDef& r) {
    return QStringLiteral("关键字「") + r.strRequest + QStringLiteral("」 成功「") + r.strOk + QStringLiteral("」 NG「") + r.strNg   // i18n: skip（审计照旧中文）
           + QStringLiteral("」 小数 ") + QString::number(r.nDecimals);                                                          // i18n: skip（审计照旧中文）
}

// 20261012 ZJH Q9a 评审 B-M3：向导管的机械手协议字段只有这几项（MOVE 模板、到位方式、恒定 Z / Rx / Ry）；
// 应答 / 拒绝 / 到位 / 读位姿关键字、位姿字段、小数位、门限、时限只在方案里改
void takeWizardRobotFields(AsmRobotMotionDef* pDst, const AsmRobotMotionDef& src) {
    pDst->strMove = src.strMove;       // 20261012 ZJH MOVE 模板
    pDst->bWaitDone = src.bWaitDone;   // 20261012 ZJH 等到位行 / 轮询到位
    pDst->dZ = src.dZ;                 // 20261012 ZJH 恒定 Z
    pDst->dRx = src.dRx;               // 20261012 ZJH 恒定 Rx
    pDst->dRy = src.dRy;               // 20261012 ZJH 恒定 Ry
}

// 20261012 ZJH Q9a 评审 B-M3：向导管的那几项一样不一样（同上）
bool sameWizardRobotFields(const AsmRobotMotionDef& a, const AsmRobotMotionDef& b) {
    return a.strMove == b.strMove && a.bWaitDone == b.bWaitDone && a.dZ == b.dZ && a.dRx == b.dRx && a.dRy == b.dRy;  // 20261031 ZJH 五项全相同才算一样
}

// 20261018 ZJH Q13e-T5 数字 I/O 触发的一句（审计）：动作线与握手输出线
QString ioText(const AsmIoDef& io) {
    QStringList lst;   // 20261018 ZJH 各段
    // 20261018 ZJH 每条动作线一段「输入线→动作码」
    for (const AsmIoAction& a : io.vecActions) lst << QStringLiteral("输入%1→%2").arg(a.nLine).arg(a.nAction);   // i18n: skip（审计照旧中文）
    // 20261018 ZJH 最后一段：五根握手输出的线号（-1 = 不接）
    lst << QStringLiteral("忙%1 完成%2 OK%3 NG%4 出错%5").arg(io.nBusy).arg(io.nDone).arg(io.nOk).arg(io.nNg).arg(io.nError);   // i18n: skip（审计照旧中文）
    return lst.join(QLatin1Char(' '));   // 20261018 ZJH 空格连成一句
}

// 20261018 ZJH Q13e-T5 数字 I/O 触发里向导管的那几项：开关、设备、第一根动作线（动作 + 线号）、忙 / 完成 / OK / NG。
// 轮询周期、出错线、别的动作线在方案 io 段里改（向导不显示它们，合并时以方案为准）
void takeWizardIoFields(AsmIoDef* pDst, const AsmIoDef& src) {
    pDst->bEnabled = src.bEnabled;     // 20261018 ZJH 开关
    pDst->strDevice = src.strDevice;   // 20261018 ZJH 设备
    if (!src.vecActions.isEmpty()) {   // 20261018 ZJH 第一根动作线
        if (pDst->vecActions.isEmpty()) pDst->vecActions.append(src.vecActions.first());   // 20261018 ZJH 方案里还没有：加成第一根
        else pDst->vecActions[0] = src.vecActions.first();   // 20261018 ZJH 已有：只换第一根（别的动作线以方案为准）
    }
    pDst->nBusy = src.nBusy;   // 20261018 ZJH 握手输出
    pDst->nDone = src.nDone;   // 20261018 ZJH 完成
    pDst->nOk = src.nOk;       // 20261018 ZJH OK
    pDst->nNg = src.nNg;       // 20261018 ZJH NG（出错线向导不管，以方案为准）
}

// 20261018 ZJH Q13e-T5 向导管的那几项一样不一样（与 takeWizardIoFields 一一对应）
bool sameWizardIoFields(const AsmIoDef& a, const AsmIoDef& b) {
    const AsmIoAction a0 = a.vecActions.value(0);   // 20261018 ZJH 没有 = 缺省值（两边都没有时相等）
    const AsmIoAction b0 = b.vecActions.value(0);   // 20261018 ZJH 同上（b 的第一根）
    // 20261018 ZJH 返回真 = 开关、设备、有没有动作线、第一根动作线、四根握手输出全一样
    return a.bEnabled == b.bEnabled && a.strDevice == b.strDevice && a.vecActions.isEmpty() == b.vecActions.isEmpty() && a0 == b0
           && a.nBusy == b.nBusy && a.nDone == b.nDone && a.nOk == b.nOk && a.nNg == b.nNg;
}

// 20261011 ZJH Q2e-T4 设置的一句话（审计用，照旧中文）：「平台 X+ Y− D−；运动 仿真；触发 手动；闭环段 生成、复检段 生成」
QString settingsText(const AssemblyDef& def) {
    QString strMotion;   // 20261011 ZJH 运动输出
    switch (def.motion.eKind) {  // 20261031 ZJH 按运动输出种类写
    case AsmMotionKind::None: strMotion = QStringLiteral("无"); break;                                       // i18n: skip（审计照旧中文）
    case AsmMotionKind::Sim: strMotion = QStringLiteral("仿真"); break;                                      // i18n: skip（审计照旧中文）
    case AsmMotionKind::Plc: strMotion = QStringLiteral("PLC(%1)").arg(def.motion.strChannel); break;       // 20261011 ZJH 带通道名
    case AsmMotionKind::Robot:   // 20261012 ZJH Q9a 文本通道名；20261012 ZJH Q9a 评审 B-I3 带上协议摘要
        strMotion = QStringLiteral("机械手(%1：%2)").arg(def.motion.strChannel, robotMotionText(def.motion.robot));   // i18n: skip（审计照旧中文）
        break;
    case AsmMotionKind::Cyclic:   // 20261014 ZJH Q11a 通道名与映射（输出块、输入块、格式、字序）
        strMotion = QStringLiteral("周期交换(%1：输出 %2 输入 %3 %4 %5)")   // i18n: skip（审计照旧中文）
                        .arg(def.motion.strChannel, QString::number(def.motion.cyclic.nOutBase), QString::number(def.motion.cyclic.nInBase),
                             asmWordFormatKey(def.motion.cyclic.eFormat), asmWordOrderKey(def.motion.cyclic.eOrder));   // 20261014 ZJH 评审 B-m5：一次多参数替换
        break;
    case AsmMotionKind::Plugin: {   // 20261014 ZJH Q11b 运动设备与实际用的轴
        QStringList lstAxes;        // 20261014 ZJH 设备轴号
        for (const int n : asmPluginAxisMap(def)) lstAxes << QString::number(n);  // 20261031 ZJH 逐个设备轴号
        strMotion = QStringLiteral("运动插件(%1：轴 %2)").arg(def.motion.strDevice, lstAxes.join(QLatin1Char(',')));   // i18n: skip（审计照旧中文）
        break;
    }
    }
    // 20261012 ZJH Q9a-T4 加机器人请求（文本通道名）
    // 20261012 ZJH Q9a 评审 B-3：两种都开着就两个都写（向导里单选，手改方案可以两个都开、组合根也会两个都起）
    QStringList lstTrigger;   // 20261012 ZJH 开着的触发来源
    if (def.plc.bEnabled) lstTrigger << QStringLiteral("PLC(%1)").arg(def.plc.strChannel);                         // i18n: skip（审计照旧中文）
    if (def.robotReq.bEnabled) lstTrigger << QStringLiteral("机器人请求(%1：%2)").arg(def.robotReq.strChannel, robotReqText(def.robotReq));   // 20261012 ZJH Q9a 评审 B-I3   // i18n: skip（审计照旧中文）
    // 20261018 ZJH 数字 I/O 开着：触发来源里记上设备与线号（只改线号也进得了审计）
    if (def.io.bEnabled) lstTrigger << QStringLiteral("数字 I/O(%1：%2)").arg(def.io.strDevice, ioText(def.io));   // 20261018 ZJH Q13e-T5   // i18n: skip（审计照旧中文）
    const QString strTrigger = lstTrigger.isEmpty() ? QStringLiteral("手动") : lstTrigger.join(QLatin1Char('+'));   // i18n: skip（审计照旧中文）
    auto gen = [](bool b) { return b ? QStringLiteral("生成") : QStringLiteral("不生成"); };   // i18n: skip（审计照旧中文）
    // 20261014 ZJH Q10a 评审 A-I5 / B-I7：带相机同步（改了才记得进审计；原来只切同步时前后文字一样，一条都不记）
    const QString strSync = def.sync.bIo ? QStringLiteral("IO 硬触发同步(%1 输出%2 %3ms)").arg(def.sync.strDevice).arg(def.sync.nLine).arg(def.sync.nPulseMs)   // i18n: skip（审计照旧中文）
                                         : QStringLiteral("并行软触发");   // i18n: skip（审计照旧中文）
    // 20261014 ZJH Q10c 评审 B-S1：带各阶段的采集序列（选了 / 换了 / 改回基本才进审计）
    QStringList lstSeq;   // 20261014 ZJH 现有阶段里设了的
    const QMap<int, QString> mapLive = def.liveAcqSequences();   // 20261014 ZJH 现有拍照阶段里设了的（关掉的工段留下的不算）
    for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) lstSeq << QStringLiteral("%1=%2").arg(asmShotKey(static_cast<AsmShot>(it.key())), it.value());   // i18n: skip（审计照旧中文）
    const QString strSeq = lstSeq.isEmpty() ? QStringLiteral("基本") : lstSeq.join(QLatin1Char(' '));   // i18n: skip（审计照旧中文）
    // 20261013 ZJH Q9c-T6 带模板；各段按模板问生成没有（贴装 / 只拾取的开关不作数），加拾取段
    return QStringLiteral("模板 %1；平台 %2；运动 %3；触发 %4；闭环段 %5、复检段 %6、拾取段 %7；相机同步 %8；采集序列 %9")   // i18n: skip（审计照旧中文）
        .arg(def.strTemplate, platformText(def), strMotion, strTrigger, gen(def.hasLoop()), gen(def.hasRecheck()), gen(def.hasPick()))
        .arg(strSync, strSeq);   // 20261014 ZJH %8 相机同步、%9 采集序列
}

}   // namespace

// 20261011 ZJH Q4-T6 两份物理平台一样不一样（向导管的口径：构型、UVW 构型 / 滑块 / 用到的各轴连接点与 σ / 允许转角 / 四轴门限、θXY 轴向）
bool sameStage(const align::StageParam& a, const align::StageParam& b) {
    if (a.eKind != b.eKind) return false;  // 20261031 ZJH 平台种类不同
    switch (a.eKind) {                     // 20261031 ZJH 按种类比
    case align::StageKind::Xyd:            // 20261031 ZJH XYθ 平台
        return true;   // 20261011 ZJH XYθ 的轴向在逻辑平台里（另比）
    case align::StageKind::Dxy:            // 20261031 ZJH θXY 平台
        // 20261031 ZJH 三根轴的轴向都相同
        return a.dxySign.nX == b.dxySign.nX && a.dxySign.nY == b.dxySign.nY && a.dxySign.nD == b.dxySign.nD;
    case align::StageKind::Robot: {             // 20261031 ZJH 机械手
        const align::RobotParam& r = a.robot;   // 20261012 ZJH Q9a 机械手：轴向、基座、工作范围逐个比
        const align::RobotParam& s = b.robot;   // 20261031 ZJH 另一份的机械手参数
        // 20261031 ZJH 轴向、基座、工作范围逐个比
        return r.sign.nX == s.sign.nX && r.sign.nY == s.sign.nY && r.sign.nD == s.sign.nD && r.vBase == s.vBase && r.dRMin == s.dRMin && r.dRMax == s.dRMax;
    }
    case align::StageKind::Uvw:                 // 20261031 ZJH UVW 平台比下面这些
        break;
    }
    const align::UvwParam& u = a.uvw;           // 20261031 ZJH 一份的 UVW 参数
    const align::UvwParam& v = b.uvw;           // 20261031 ZJH 另一份的 UVW 参数
    // 20261031 ZJH 构型、滑块、允许转角、四轴门限任一不同
    if (u.eLayout != v.eLayout || u.eSlider != v.eSlider || u.dMaxDeg != v.dMaxDeg || u.dAgreeMm != v.dAgreeMm) return false;
    for (int i = 0; i < align::stageAxisCount(a); ++i) {  // 20261031 ZJH 逐根用到的轴，边界为轴数
        const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 轴下标
        // 20261031 ZJH 连接点或轴向不同
        if (u.arrAxis[k].vLink.dX != v.arrAxis[k].vLink.dX || u.arrAxis[k].vLink.dY != v.arrAxis[k].vLink.dY || u.arrAxis[k].nSigma != v.arrAxis[k].nSigma) return false;
    }
    return true;  // 20261031 ZJH 全部相同
}

// ============================================================================
// 20261107 ZJH S1 对位方式（见头文件）
// ============================================================================

namespace {

// 20261107 ZJH 这种方式每个 Mark 占几行：对基准 1 行（目标+对象），另两种 2 行（目标 + 对象）；自定义 0（不生成）
int alignRowsPerMark(AsmAlignMode eMode) {
    switch (eMode) {                   // 20261107 ZJH 按方式
    case AsmAlignMode::Reference:      // 20261107 ZJH 对基准：一行目标+对象
        return 1;
    case AsmAlignMode::Fixture:        // 20261107 ZJH 对治具：目标 + 对象
    case AsmAlignMode::Other:          // 20261107 ZJH 对另一件：目标 + 对象
        return 2;
    case AsmAlignMode::Custom:         // 20261107 ZJH 自定义：只认不生成
        break;
    }
    return 0;   // 20261107 ZJH 不生成
}

// 20261107 ZJH 是不是对位的点上的行（目标 / 对象 / 目标+对象；标定点、料不算）
bool isAlignRow(const AsmPosition& p) {
    return p.eRole == AsmRole::Target || p.eRole == AsmRole::Object || p.eRole == AsmRole::TargetRef;   // 20261107 ZJH 三种用途之一
}

// 20261107 ZJH 位置名是不是缺省的样子（目标N / 对象N / 标定点k / 料k / 上料k / 位置k；同向导 defaultNameAfterRole：缺省的才跟着用途换，起过的名字不动）
bool isDefaultPositionName(const QString& strName) {
    static const QRegularExpression s_reDefault(QStringLiteral("^(目标|对象|标定点|料|上料|位置)\\d+$"));   // i18n: skip（位置名是数据）
    return s_reDefault.match(strName).hasMatch();   // 20261107 ZJH 整个名字对得上才算
}

}   // namespace

// 20261107 ZJH 对位方式的选项目录：三种都能选（自定义只认不选，不在目录里）
QVector<AsmChoice> asmAlignModeChoices() {
    return {
        choice(QStringLiteral("ref"), asmAlignModeText(AsmAlignMode::Reference), true, QString()),       // 20261107 ZJH 对基准
        choice(QStringLiteral("fixture"), asmAlignModeText(AsmAlignMode::Fixture), true, QString()),     // 20261107 ZJH 对治具上的固定 Mark
        choice(QStringLiteral("other"), asmAlignModeText(AsmAlignMode::Other), true, QString()),         // 20261107 ZJH 对另一件
    };
}

// 20261107 ZJH 对位方式的显示名
QString asmAlignModeText(AsmAlignMode eMode) {
    switch (eMode) {                   // 20261107 ZJH 按方式
    case AsmAlignMode::Reference: return QCoreApplication::translate("AsmCreate", "对基准");                 // 20261107 ZJH 产品 Mark 对设好的位置
    case AsmAlignMode::Fixture: return QCoreApplication::translate("AsmCreate", "对治具上的固定 Mark");     // 20261107 ZJH 产品对治具上的固定 Mark
    case AsmAlignMode::Other: return QCoreApplication::translate("AsmCreate", "对另一件");                  // 20261107 ZJH 产品对到另一件上
    case AsmAlignMode::Custom: break;  // 20261107 ZJH 自定义写在下面
    }
    return QCoreApplication::translate("AsmCreate", "自定义");   // 20261107 ZJH 认不出的表
}

// 20261107 ZJH 对位方式的悬停说明：各自生成什么；三种方式都补一句「一张图里几个 Mark 各框各的搜索区」（几个一模一样的 Mark 整图搜只会随机报一个）
QString asmAlignModeTip(AsmAlignMode eMode) {
    QString str;   // 20261107 ZJH 前半句：这种方式生成什么
    switch (eMode) {   // 20261107 ZJH 按方式
    case AsmAlignMode::Reference:   // 20261107 ZJH 对基准
        str = QCoreApplication::translate("AsmCreate", "产品上的 Mark 对到事先设好的图像位置（没有实物目标 Mark，基准在「③ 产品 Mark」里设）：每个 Mark 一行「目标+对象」、一次拍完，相机只许固定安装；1 个 Mark 就是原来的上料定位");
        break;
    case AsmAlignMode::Fixture:     // 20261107 ZJH 对治具上的固定 Mark
        str = QCoreApplication::translate("AsmCreate", "产品上的 Mark 对到治具 / 机台上的固定 Mark：每个 Mark 一行目标 + 一行对象，目标拍一次留着（换件不重拍），对象每件都拍");
        break;
    case AsmAlignMode::Other:       // 20261107 ZJH 对另一件
        str = QCoreApplication::translate("AsmCreate", "产品对到另一件工件上（两件都会换）：每个 Mark 一行目标 + 一行对象，目标、对象每件都拍");
        break;
    case AsmAlignMode::Custom:      // 20261107 ZJH 自定义：说清怎么来的、选了会怎样
        return QCoreApplication::translate("AsmCreate", "位置表是逐行手改的，不是三种对位方式之一：用途、点号照旧在表里改；选一种方式会按它重排位置表");
    }
    // 20261107 ZJH 后半句（主控 11-07：一张图里几个一模一样的 Mark 整图搜每次只报一个而且随机）
    return str + QCoreApplication::translate("AsmCreate", "。一台相机看几个 Mark 时，每个 Mark 在模板里框自己的搜索区（几个一模一样的 Mark 整图搜只会随机报其中一个）");
}

// 20261107 ZJH 对位方式的选项键
QString asmAlignModeKey(AsmAlignMode eMode) {
    switch (eMode) {   // 20261107 ZJH 按方式
    case AsmAlignMode::Reference: return QStringLiteral("ref");       // 20261107 ZJH 对基准
    case AsmAlignMode::Fixture: return QStringLiteral("fixture");     // 20261107 ZJH 对治具
    case AsmAlignMode::Other: return QStringLiteral("other");         // 20261107 ZJH 对另一件
    case AsmAlignMode::Custom: break;                                 // 20261107 ZJH 自定义写在下面
    }
    return QStringLiteral("custom");   // 20261107 ZJH 自定义
}

// 20261107 ZJH 选项键 → 对位方式（认不得交回假、不写输出）
bool asmAlignModeFromKey(const QString& strKey, AsmAlignMode* pOut) {
    for (const AsmAlignMode e : {AsmAlignMode::Reference, AsmAlignMode::Fixture, AsmAlignMode::Other, AsmAlignMode::Custom}) {   // 20261107 ZJH 四种逐个比
        if (asmAlignModeKey(e) != strKey) continue;   // 20261107 ZJH 不是这种
        if (pOut) *pOut = e;                          // 20261107 ZJH 认出来了
        return true;
    }
    return false;   // 20261107 ZJH 认不得
}

// 20261107 ZJH 这种方式最多几个 Mark：点数上限与「每个 Mark 的行数 × N ≤ 位置上限」取小
int asmAlignMaxMarks(AsmAlignMode eMode) {
    const int nRows = alignRowsPerMark(eMode);                     // 20261107 ZJH 每个 Mark 占几行
    if (nRows <= 0) return 0;                                       // 20261107 ZJH 自定义：不生成
    return std::min(kAsmMaxPoints, kAsmMaxPositions / nRows);       // 20261107 ZJH 两个上限取小
}

// 20261107 ZJH 方式与 Mark 数合不合规矩（空 = 合）
QString asmAlignMarksProblem(AsmAlignMode eMode, int nMarks) {
    const int nMax = asmAlignMaxMarks(eMode);   // 20261107 ZJH 这种方式的上限
    if (nMax <= 0) return QCoreApplication::translate("AsmCreate", "对位方式要选一种：对基准 / 对治具上的固定 Mark / 对另一件");   // 20261107 ZJH 自定义不生成
    if (nMarks < 1 || nMarks > nMax) {          // 20261107 ZJH 越界：说上限与现在的数（一次多参替换：方式名里不会被当成 %n 再换）
        return QCoreApplication::translate("AsmCreate", "%1的 Mark 数要在 1–%2（现在 %3）").arg(asmAlignModeText(eMode), QString::number(nMax), QString::number(nMarks));
    }
    return QString();   // 20261107 ZJH 合规矩
}

// 20261107 ZJH 按方式 + Mark 数 + 相机表生成位置表（见头文件）
bool asmAlignPositions(AsmAlignMode eMode, int nMarks, const QStringList& lstCameras, QVector<AsmPosition>* pOut, QString* pErr) {
    if (const QString strWhy = asmAlignMarksProblem(eMode, nMarks); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261107 ZJH 方式 / N 不合规矩
    if (lstCameras.isEmpty()) return fail(pErr, QCoreApplication::translate("AsmCreate", "没有相机：先给这个对位工位选相机"));   // 20261107 ZJH 没相机没法分
    QVector<AsmPosition> vec;                    // 20261107 ZJH 结果
    for (int k = 1; k <= nMarks; ++k) {          // 20261107 ZJH 第 k 个 Mark = 点 k（1 起，边界为 Mark 数）
        const QString strCam = lstCameras.at((k - 1) % lstCameras.size());   // 20261107 ZJH 点按相机表轮流分（单相机 = 全在它上面）
        if (eMode == AsmAlignMode::Reference) {  // 20261107 ZJH 对基准：一行目标+对象（同原来的上料定位）
            AsmPosition r;                       // 20261107 ZJH 这一行
            r.strName = QStringLiteral("上料%1").arg(k);   // i18n: skip（位置名是数据：位置工位名由它派生，沿用全仓「上料k」的叫法）
            r.strCamera = strCam;                // 20261107 ZJH 这个点的相机
            r.eRole = AsmRole::TargetRef;        // 20261107 ZJH 目标是设好的基准
            r.nPoint = k;                        // 20261107 ZJH 自己成一个点
            r.eMount = AsmMount::Fixed;          // 20261107 ZJH 目标+对象只许固定安装
            vec << r;                            // 20261107 ZJH 收下
            continue;                            // 20261107 ZJH 下一个 Mark
        }
        AsmPosition t;                           // 20261107 ZJH 目标行
        t.strName = QStringLiteral("目标%1").arg(k);   // i18n: skip（位置名是数据）
        t.strCamera = strCam;                    // 20261107 ZJH 这个点的相机
        t.eRole = AsmRole::Target;               // 20261107 ZJH 目标
        t.nPoint = k;                            // 20261107 ZJH 点 k
        t.bTargetEvery = eMode == AsmAlignMode::Other;   // 20261107 ZJH 对另一件：目标每次拍；对治具：拍一次留着
        AsmPosition o = t;                       // 20261107 ZJH 对象行（同一台相机、同一个点）
        o.strName = QStringLiteral("对象%1").arg(k);   // i18n: skip（位置名是数据）
        o.eRole = AsmRole::Object;               // 20261107 ZJH 对象
        o.bTargetEvery = false;                  // 20261107 ZJH 「目标从哪来」只给目标行
        vec << t << o;                           // 20261107 ZJH 两行挨着（同原来按位置数生成的顺序）
    }
    if (pOut) *pOut = vec;   // 20261107 ZJH 交回
    return true;             // 20261107 ZJH 生成了
}

// 20261107 ZJH 反查一张位置表像哪种方式、几个 Mark（见头文件）
AsmAlignLayout asmAlignLayoutOf(const QVector<AsmPosition>& vecPositions) {
    AsmAlignLayout lay;          // 20261107 ZJH 缺省 = 自定义、0
    QMap<int, int> mapTarget;    // 20261107 ZJH 点号 → 目标行数
    QMap<int, int> mapObject;    // 20261107 ZJH 点号 → 对象行数
    QMap<int, int> mapRef;       // 20261107 ZJH 点号 → 目标+对象行数
    int nEvery = 0;              // 20261107 ZJH 每次拍的目标行
    int nOnce = 0;               // 20261107 ZJH 拍一次留着的目标行
    for (const AsmPosition& p : vecPositions) {   // 20261107 ZJH 逐行数
        if (p.eRole == AsmRole::Target) {         // 20261107 ZJH 目标
            ++mapTarget[p.nPoint];                // 20261107 ZJH 这个点多一个目标
            if (p.bTargetEvery) ++nEvery;         // 20261107 ZJH 每次拍
            else ++nOnce;                         // 20261107 ZJH 拍一次留着
        } else if (p.eRole == AsmRole::Object) {  // 20261107 ZJH 对象
            ++mapObject[p.nPoint];
        } else if (p.eRole == AsmRole::TargetRef) {   // 20261107 ZJH 目标+对象
            ++mapRef[p.nPoint];
        }                                         // 20261107 ZJH 标定点、料不算
    }
    if (!mapRef.isEmpty()) {                       // 20261107 ZJH 有目标+对象：只能是对基准
        if (!mapTarget.isEmpty() || !mapObject.isEmpty()) return lay;   // 20261107 ZJH 混着目标 / 对象：自定义
        const int n = static_cast<int>(mapRef.size());                  // 20261107 ZJH 用到几个点
        for (int k = 1; k <= n; ++k) {                                  // 20261107 ZJH 点号要正好 1…N、各一行
            if (mapRef.value(k) != 1) return lay;                       // 20261107 ZJH 跳号或重了：自定义
        }
        if (n > asmAlignMaxMarks(AsmAlignMode::Reference)) return lay;  // 20261107 ZJH 超上限（手改的老表）：自定义
        lay.eMode = AsmAlignMode::Reference;       // 20261107 ZJH 认出来了
        lay.nMarks = n;
        return lay;
    }
    QSet<int> setPoints;                           // 20261107 ZJH 目标 / 对象用到的点
    for (auto it = mapTarget.cbegin(); it != mapTarget.cend(); ++it) setPoints.insert(it.key());   // 20261107 ZJH 目标的点
    for (auto it = mapObject.cbegin(); it != mapObject.cend(); ++it) setPoints.insert(it.key());   // 20261107 ZJH 对象的点
    const int n = static_cast<int>(setPoints.size());   // 20261107 ZJH 用到几个点
    if (n == 0) return lay;                        // 20261107 ZJH 一行都没有（只拾取 / 空表）：自定义
    for (int k = 1; k <= n; ++k) {                 // 20261107 ZJH 点 1…N 各恰好一个目标一个对象（点数 = N 且都在 1…N 里 = 没有别的点）
        if (mapTarget.value(k) != 1 || mapObject.value(k) != 1) return lay;   // 20261107 ZJH 缺伴、重了、跳号：自定义
    }
    if (nEvery > 0 && nOnce > 0) return lay;       // 20261107 ZJH 目标有的每次拍有的不：自定义
    const AsmAlignMode e = nEvery > 0 ? AsmAlignMode::Other : AsmAlignMode::Fixture;   // 20261107 ZJH 全每次拍 = 对另一件
    if (n > asmAlignMaxMarks(e)) return lay;       // 20261107 ZJH 超上限：自定义
    lay.eMode = e;                                 // 20261107 ZJH 认出来了
    lay.nMarks = n;
    return lay;
}

// 20261107 ZJH ① 页改对位方式 / Mark 数：按新方式重排位置表（见头文件）
bool asmRelayoutPositions(const AssemblyDef& def, const QString& strAsm, AsmAlignMode eMode, int nMarks, QVector<AsmPosition>* pOut, QString* pErr) {
    // 20261107 ZJH 只拾取没有对位的点：方式不生效（拾取照旧）
    if (!def.hasCore()) return fail(pErr, QCoreApplication::translate("AsmCreate", "只拾取的工位没有对位方式（拾取照旧）：要对位先在「工艺模板」里按下引导对位或贴装"));
    if (const QString strWhy = asmAlignMarksProblem(eMode, nMarks); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261107 ZJH 方式 / N 不合规矩
    // 20261107 ZJH ① 分开：对位的点上的行（要重排）与其余（标定点、料：原样留着）
    QVector<AsmPosition> vecCore;   // 20261107 ZJH 目标 / 对象 / 目标+对象
    QVector<AsmPosition> vecRest;   // 20261107 ZJH 标定点、料（原顺序）
    for (const AsmPosition& p : def.vecPositions) (isAlignRow(p) ? vecCore : vecRest) << p;   // 20261107 ZJH 逐行分开
    // 20261107 ZJH ② 每个点原来的相机：对象那一侧（对象 / 目标+对象）优先，其次目标——换成对基准时上料k 挂对象那台
    QMap<int, QString> mapPointCam;   // 20261107 ZJH 点号 → 相机
    for (const AsmPosition& p : vecCore) {
        if (asmObjectSide(p.eRole) && !p.strCamera.isEmpty() && !mapPointCam.contains(p.nPoint)) mapPointCam.insert(p.nPoint, p.strCamera);   // 20261107 ZJH 对象那一侧
    }
    for (const AsmPosition& p : vecCore) {
        if (p.eRole == AsmRole::Target && !p.strCamera.isEmpty() && !mapPointCam.contains(p.nPoint)) mapPointCam.insert(p.nPoint, p.strCamera);   // 20261107 ZJH 没有对象的点用目标的
    }
    QStringList lstCams;   // 20261107 ZJH 表里用到的相机（按点号先后、去重）：新点按它轮流分（单相机 = 全在它上面；方案里别的相机不碰）
    for (auto it = mapPointCam.cbegin(); it != mapPointCam.cend(); ++it) {
        if (!lstCams.contains(it.value())) lstCams << it.value();   // 20261107 ZJH 没收过才收
    }
    // 20261107 ZJH 防御：对位的行都没选相机（草稿中间态）——用表里随便哪一行的相机
    for (const AsmPosition& p : def.vecPositions) {
        if (lstCams.isEmpty() && !p.strCamera.isEmpty()) lstCams << p.strCamera;
    }
    // 20261107 ZJH ③ 新方式的骨架（用途、点号、缺省名、目标从哪来；相机按表里的轮流）
    QVector<AsmPosition> vecSkel;
    if (!asmAlignPositions(eMode, nMarks, lstCams, &vecSkel, pErr)) return false;   // 20261107 ZJH 没有相机（原因已写）
    // 20261107 ZJH ④ 骨架逐行认领旧行：同点同用途整行留着；对象 ↔ 目标+对象同点就地换用途
    QVector<bool> vecUsed(vecCore.size(), false);   // 20261107 ZJH 旧行认领过没有
    // 20261107 ZJH 找第一行没认领过、用途与点号对得上的旧行（没有 = -1）
    const auto fnFindOld = [&vecCore, &vecUsed](AsmRole eRole, int nPoint) {
        for (int i = 0; i < vecCore.size(); ++i) {   // 20261107 ZJH 逐行，边界为旧行数
            if (!vecUsed.at(i) && vecCore.at(i).eRole == eRole && vecCore.at(i).nPoint == nPoint) return i;   // 20261107 ZJH 对得上
        }
        return -1;   // 20261107 ZJH 没有
    };
    QVector<AsmPosition> vecNew;      // 20261107 ZJH 新的生产行
    QVector<int> vecKind;             // 20261107 ZJH 每行怎么来的：0 整行留着、1 就地换用途想换缺省名、2 新加
    QVector<QString> vecWantName;     // 20261107 ZJH 想用的名字（1 / 2 才用）
    for (const AsmPosition& s : vecSkel) {   // 20261107 ZJH 逐行骨架
        int nOld = fnFindOld(s.eRole, s.nPoint);   // 20261107 ZJH 同点同用途
        bool bSwapped = false;                     // 20261107 ZJH 就地换了用途
        if (nOld < 0 && s.eRole == AsmRole::TargetRef) {   // 20261107 ZJH 要目标+对象、原来是对象：就地换（拍的本来就是对象，位置工位与产品 Mark 留着）
            nOld = fnFindOld(AsmRole::Object, s.nPoint);
            bSwapped = nOld >= 0;
        } else if (nOld < 0 && s.eRole == AsmRole::Object) {   // 20261107 ZJH 要对象、原来是目标+对象：就地换回
            nOld = fnFindOld(AsmRole::TargetRef, s.nPoint);
            bSwapped = nOld >= 0;
        }
        if (nOld >= 0) {                           // 20261107 ZJH 认领到旧行：整行留着（位置工位、相机、安装、看哪个 Mark、定位方式、标定基准位）
            vecUsed[nOld] = true;                  // 20261107 ZJH 认领
            AsmPosition p = vecCore.at(nOld);      // 20261107 ZJH 旧行
            p.eRole = s.eRole;                     // 20261107 ZJH 用途按新方式
            p.bTargetEvery = s.bTargetEvery;       // 20261107 ZJH 目标从哪来按新方式（对另一件 = 每次拍；别的行恒假）
            const bool bRename = bSwapped && isDefaultPositionName(p.strName);   // 20261107 ZJH 换了用途且名字是缺省的：跟着换（对象k ↔ 上料k）
            vecNew << p;
            vecKind << (bRename ? 1 : 0);
            vecWantName << (bRename ? s.strName : p.strName);
            continue;                              // 20261107 ZJH 下一行骨架
        }
        AsmPosition p = s;                         // 20261107 ZJH 新加的行
        if (mapPointCam.contains(s.nPoint)) p.strCamera = mapPointCam.value(s.nPoint);   // 20261107 ZJH 这个点原来有相机：挂它（对基准换回来补的目标挂上料那台）
        for (const AsmPosition& q : def.vecPositions) {   // 20261107 ZJH 安装方式跟表里同一台相机的（一台相机只能一种）
            if (q.strCamera != p.strCamera) continue;
            p.eMount = q.eMount;
            break;
        }
        vecNew << p;
        vecKind << 2;
        vecWantName << s.strName;
    }
    // 20261107 ZJH ⑤ 名字与位置工位名不撞：留名字的先占；换用途的想换缺省名、占了就留原名；新加的缺省名占了 / 派生的位置工位名撞留下的行就用「位置k」
    QSet<QString> setNames;      // 20261107 ZJH 已占的位置名
    QSet<QString> setStations;   // 20261107 ZJH 已占的位置工位名
    const auto fnStationOf = [&strAsm](const AsmPosition& p) { return p.strStation.trimmed().isEmpty() ? positionStationName(strAsm, p.strName) : p.strStation; };   // 20261107 ZJH 写了用它，没写按名字派生
    for (int i = 0; i < vecNew.size(); ++i) {
        if (vecKind.at(i) == 0) setNames.insert(vecNew.at(i).strName);   // 20261107 ZJH 整行留着的
    }
    for (const AsmPosition& p : vecRest) setNames.insert(p.strName);     // 20261107 ZJH 标定点、料
    for (int i = 0; i < vecNew.size(); ++i) {                            // 20261107 ZJH 换用途的
        if (vecKind.at(i) != 1) continue;
        AsmPosition& p = vecNew[i];
        if (!setNames.contains(vecWantName.at(i))) p.strName = vecWantName.at(i);   // 20261107 ZJH 缺省名空着：换上（占了留原名）
        setNames.insert(p.strName);
    }
    for (int i = 0; i < vecNew.size(); ++i) {                            // 20261107 ZJH 留下的行占着的位置工位名
        if (vecKind.at(i) != 2) setStations.insert(fnStationOf(vecNew.at(i)));
    }
    for (const AsmPosition& p : vecRest) setStations.insert(fnStationOf(p));
    for (int i = 0; i < vecNew.size(); ++i) {                            // 20261107 ZJH 新加的
        if (vecKind.at(i) != 2) continue;
        AsmPosition& p = vecNew[i];
        p.strName = vecWantName.at(i);                                    // 20261107 ZJH 先试缺省名
        for (int k = 1; setNames.contains(p.strName) || setStations.contains(fnStationOf(p)); ++k) {
            p.strName = QStringLiteral("位置%1").arg(k);                  // i18n: skip（位置名是数据；同向导 newRow 的退路）
        }
        setNames.insert(p.strName);                                       // 20261107 ZJH 占上
        setStations.insert(fnStationOf(p));
    }
    // 20261107 ZJH ⑥ 合表：新的生产行在前，标定点、料原样接在后面
    QVector<AsmPosition> vecOut = vecNew + vecRest;
    // 20261107 ZJH ⑦ 用到目标+对象的相机整台改固定（目标+对象只许固定，一台相机只能一种安装方式）
    QSet<QString> setRefCams;   // 20261107 ZJH 挂着目标+对象的相机
    for (const AsmPosition& p : vecOut) {
        if (p.eRole == AsmRole::TargetRef) setRefCams.insert(p.strCamera);
    }
    for (AsmPosition& p : vecOut) {
        if (setRefCams.contains(p.strCamera)) p.eMount = AsmMount::Fixed;   // 20261107 ZJH 这台相机的每一行
    }
    // 20261107 ZJH ⑧ 生产行都没了的相机，它的标定点跟着去掉（只剩标定点的相机校验不过）
    QSet<QString> setProdCams;  // 20261107 ZJH 有生产行的相机
    for (const AsmPosition& p : vecOut) {
        if (p.eRole != AsmRole::Calib) setProdCams.insert(p.strCamera);
    }
    vecOut.erase(std::remove_if(vecOut.begin(), vecOut.end(), [&setProdCams](const AsmPosition& p) { return p.eRole == AsmRole::Calib && !setProdCams.contains(p.strCamera); }),
                 vecOut.end());
    // 20261107 ZJH ⑨ 表放不下：说要几行、上限多少、怎么办
    if (vecOut.size() > kAsmMaxPositions) {
        return fail(pErr, QCoreApplication::translate("AsmCreate", "位置表放不下：%1 个 Mark 要 %2 行，加上标定点 / 料共 %3 行，超过 %4 行——少几个 Mark，或删掉用不着的标定点 / 料")
                              .arg(QString::number(nMarks), QString::number(vecNew.size()), QString::number(vecOut.size()), QString::number(kAsmMaxPositions)));
    }
    if (pOut) *pOut = vecOut;   // 20261107 ZJH 交回
    return true;                // 20261107 ZJH 重排了
}

// 20261107 ZJH S2 位置属于哪一侧（见头文件）：与生产拍照阶段同一个分法
int asmShotSide(AsmRole eRole) {
    if (eRole == AsmRole::Target) return 0;   // 20261107 ZJH 目标侧：拍目标那一拍
    if (asmObjectSide(eRole)) return 1;       // 20261107 ZJH 对象侧：目标+对象在拍对象那一拍一起拍（captureRole 裁定 P2g-4）
    if (eRole == AsmRole::Part) return 2;     // 20261107 ZJH 料：拾取那一拍
    return 3;                                 // 20261107 ZJH 标定点：只在标定走位时拍
}

// 20261107 ZJH S2 一拍组（见头文件）
QVector<QStringList> asmShotGroups(const QVector<AsmPosition>& vecPositions, const QHash<QString, QString>& mapSourceKey) {
    QVector<QStringList> vecGroups;   // 20261107 ZJH 交回：每组的位置名
    QHash<QString, int> mapGroupOf;   // 20261107 ZJH 组键 → 第几组
    const QChar chSep(0x1F);          // 20261107 ZJH 组键各段的分隔（单元分隔符：相机名、路径里不会有）
    // 20261107 ZJH 按表序逐行归组
    for (const AsmPosition& p : vecPositions) {
        if (p.strCamera.isEmpty()) {   // 20261107 ZJH 没配相机：不知道与谁同一拍，自己一组
            vecGroups << QStringList{p.strName};
            continue;
        }
        QString strSource = mapSourceKey.value(p.strName);                    // 20261107 ZJH 取图来源键（没给 = 相机）
        if (strSource == QLatin1String("camera")) strSource.clear();          // 20261107 ZJH 写了 camera 与没给一样
        // 20261107 ZJH 组键：相机 + 侧 + 安装 + 来源，四样都一样才同一拍
        const QString strKey = p.strCamera + chSep + QString::number(asmShotSide(p.eRole)) + chSep + QString::number(static_cast<int>(p.eMount)) + chSep + strSource;
        const auto it = mapGroupOf.constFind(strKey);                         // 20261107 ZJH 见过这一组没有
        if (it != mapGroupOf.cend()) {                                        // 20261107 ZJH 见过：进那一组（组内按表序）
            vecGroups[it.value()] << p.strName;
            continue;
        }
        mapGroupOf.insert(strKey, static_cast<int>(vecGroups.size()));        // 20261107 ZJH 没见过：新开一组，记下它是第几组
        vecGroups << QStringList{p.strName};
    }
    return vecGroups;   // 20261107 ZJH 交回
}

// 20261031 ZJH 方案里下一个可用的装配工位名
QString nextAssemblyName(const vision::Solution& sol) {
    QStringList lst;   // 20261011 ZJH 方案里的工位名
    for (const vision::StationDef& st : sol.stations) lst << st.strName;  // 20261031 ZJH 收集全部工位名
    return nextAssemblyName(lst);   // 20261011 ZJH Q2e-T5 规则只写一份
}

// 20261031 ZJH 按工位名表找第一个没被占的「装配N」
QString nextAssemblyName(const QStringList& lstStations) {
    // 20261011 ZJH 从 1 往上找第一个没被占的：同名工位占，「<名>·」起头的工位也占（位置工位 / 记录工位名由它派生，留着的旧工位会撞）
    for (int n = 1;; ++n) {
        const QString strName = QStringLiteral("装配%1").arg(n);   // i18n: skip（工位名是数据）
        const QString strPrefix = strName + QStringLiteral("·");    // i18n: skip（工位名分隔符是数据）
        bool bTaken = false;   // 20261011 ZJH 这个名字被占了没有
        for (const QString& strSt : lstStations) {                  // 20261031 ZJH 逐个已有工位
            // 20261011 ZJH 同名，或是它名下派生的名字：占
            if (strSt == strName || strSt.startsWith(strPrefix)) {
                bTaken = true;  // 20261031 ZJH 记下已占
                break;
            }
        }
        if (!bTaken) return strName;   // 20261011 ZJH 没被占：就用它（工位数有限，循环必然停）
    }
}

// 20261031 ZJH 给有生产位置却没有标定点的相机各补一个标定点，返回补了几个
int addMissingCalibPoints(AssemblyDef* pDef) {
    if (!pDef) return 0;   // 20261026 ZJH 防御
    QStringList lstCams;   // 20261026 ZJH 有生产位置（目标 / 对象 / 料）、还没有标定点的相机（位置表顺序）
    for (const AsmPosition& p : pDef->vecPositions) {  // 20261031 ZJH 逐个拍照位置
        if (p.eRole == AsmRole::Calib || lstCams.contains(p.strCamera)) continue;  // 20261031 ZJH 标定点自己、已列过的相机跳过
        // 20261031 ZJH 这台相机已经有标定点没有
        const bool bHasCalib = std::any_of(pDef->vecPositions.cbegin(), pDef->vecPositions.cend(),
                                           [&p](const AsmPosition& q) { return q.strCamera == p.strCamera && q.eRole == AsmRole::Calib; });
        if (!bHasCalib) lstCams << p.strCamera;  // 20261031 ZJH 没有才列上
    }
    int nAdded = 0;   // 20261026 ZJH 补了几个
    for (const QString& strCam : lstCams) {           // 20261031 ZJH 逐台要补的相机
        if (pDef->vecPositions.size() >= kAsmMaxPositions) break;   // 20261026 ZJH 表满：不补（向导第 ③ 步照旧写借用产品 Mark）
        AsmPosition c;                                // 20261026 ZJH 这台相机的标定点
        c.strCamera = strCam;  // 20261031 ZJH 这台相机
        c.eRole = AsmRole::Calib;                     // 20261031 ZJH 用途为标定点
        c.nPoint = 0;                                 // 20261026 ZJH 标定点不配对
        c.eMount = asmCameraMount(*pDef, strCam);     // 20261026 ZJH 一台相机只能一种安装方式
        for (int k = 1;; ++k) {                       // 20261026 ZJH 「标定点k」第一个空着的（同向导 defaultNameAfterRole）
            c.strName = QStringLiteral("标定点%1").arg(k);   // i18n: skip（位置名是数据：位置工位名由它派生）
            // 20261031 ZJH 没有同名位置就用这个名字
            if (std::none_of(pDef->vecPositions.cbegin(), pDef->vecPositions.cend(), [&c](const AsmPosition& q) { return q.strName == c.strName; })) break;
        }
        pDef->vecPositions.push_back(c);                  // 20261031 ZJH 放进位置表
        ++nAdded;    // 20261031 ZJH 补了的个数加一
    }
    return nAdded;   // 20261026 ZJH 交回
}

// 20261031 ZJH 向导新建装配工位时的缺省定义：第一台相机目标、对象各一行，有通道走 PLC 否则仿真
AssemblyDef defaultAssemblyDef(const QStringList& lstCameras, const QStringList& lstChannels) {
    AssemblyDef d;   // 20261011 ZJH 其余字段取 AssemblyDef 的缺省（引导贴装、XYD、品种1、两段都生成、PLC 命令字关 = 手动触发）
    d.bObjectOnce = true;   // 20261026 ZJH P2-g2（裁定 P2g-6 / Q4）：新工位对象每次对位后作废（BV 缺省）；老方案不写这个键 = 照旧复用
    // 20261011 ZJH 有相机：第一台相机两行（目标1、对象1，点 1）；位置工位名留空，建工位时按工位名起
    if (!lstCameras.isEmpty()) {
        AsmPosition t;                                   // 20261011 ZJH 目标位置
        t.strName = QStringLiteral("目标1");             // i18n: skip（位置名是数据：位置工位名由它派生）
        t.strCamera = lstCameras.first();                // 20261011 ZJH 第一台相机
        t.eRole = AsmRole::Target;                       // 20261011 ZJH 用途：目标
        t.nPoint = 1;                                    // 20261011 ZJH 点 1
        AsmPosition o = t;                               // 20261011 ZJH 对象位置（同一台相机、同一个点）
        o.strName = QStringLiteral("对象1");             // i18n: skip（位置名是数据）
        o.eRole = AsmRole::Object;                       // 20261011 ZJH 用途：对象
        d.vecPositions << t << o;                        // 20261011 ZJH 两行
    }
    // 20261011 ZJH 运动输出：方案里有通道就走 PLC（第一个通道），否则仿真（没有现场也能先试跑）
    if (!lstChannels.isEmpty()) {
        d.motion.eKind = AsmMotionKind::Plc;             // 20261011 ZJH PLC 通用映射
        d.motion.strChannel = lstChannels.first();       // 20261011 ZJH 第一个通道
    } else {    // 20261031 ZJH 方案里没有通道
        d.motion.eKind = AsmMotionKind::Sim;             // 20261011 ZJH 仿真平台
    }
    return d;   // 20261011 ZJH 交回
}

// 20261031 ZJH 新建装配工位：先放一个空位置表的种子，再走改表流程建位置工位与卡槽，失败时方案原样
bool createAssemblyStation(vision::Solution* pSol, const QString& strName, const AssemblyDef& def, AsmTableChange* pChange, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmCreate", "没有方案"));   // 20261011 ZJH 防御
    const QString strAsm = strName.trimmed();   // 20261011 ZJH 工位名去掉首尾空白再用（向导交来的已去过）
    // 20261011 ZJH 名字：不能空、不能撞方案里的任何工位
    if (strAsm.isEmpty()) return fail(pErr, QCoreApplication::translate("AsmCreate", "工位名不能为空"));
    // 20261024 ZJH P2-a5 评审 7：与新增 / 改名同一口径——文件名非法字符、设备保留名拒（Solution::stationNameProblem），撞名不分大小写
    if (const QString strWhy = vision::Solution::stationNameProblem(strAsm); !strWhy.isEmpty()) return fail(pErr, strWhy);
    for (const vision::StationDef& o : pSol->stations) {  // 20261031 ZJH 逐个已有工位查撞名
        // 20261031 ZJH 撞名不分大小写，报出已有的名字
        if (o.strName.compare(strAsm, Qt::CaseInsensitive) == 0) return fail(pErr, QCoreApplication::translate("AsmCreate", "方案里已有工位「%1」：换个名字").arg(o.strName));
    }
    // 20261011 ZJH ① 放一个装配工位：软触发、本机、不带相机。定义先放「同一份定义、但没有位置与卡槽」的种子——
    // 位置表与卡槽交给 applyPositionTable：它按改前的表认卡槽跟哪个位置走，改前没有这个位置名、新表里有，卡槽就照挂；
    // 审计里改前的表也就是空表（新建 = 从无到有）
    AssemblyDef defSeed = def;     // 20261011 ZJH 种子定义
    defSeed.vecPositions.clear();  // 20261011 ZJH 没有位置
    defSeed.vecSlots.clear();      // 20261011 ZJH 没有卡槽
    vision::StationDef st;                           // 20261011 ZJH 装配工位
    st.strName = strAsm;                             // 20261011 ZJH 名字
    st.strExecutor = QStringLiteral("local");        // 20261011 ZJH 本机跑
    st.trigger = vision::TriggerMode::Software;      // 20261011 ZJH 软触发（触发中枢经运行器发）
    storeAssemblyDef(&st, defSeed);                  // 20261011 ZJH 装配定义（装配工位的标志）
    const QVector<vision::StationDef> vecBackup = pSol->stations;   // 20261011 ZJH 还原用
    pSol->stations.push_back(st);                    // 20261011 ZJH 放进方案
    // 20261011 ZJH ② 位置工位、主干、卡槽：定义不合法、相机不在、位置工位名撞了、卡槽挂不上都在这一步拒——
    // applyPositionTable 失败时自己不动方案，这里再把刚放的装配工位拿走：方案原样
    AsmTableChange chg;   // 20261011 ZJH 改动记录
    if (!applyPositionTable(pSol, strAsm, def, &chg, pErr)) {  // 20261031 ZJH 改表失败
        pSol->stations = vecBackup;   // 20261011 ZJH 还原
        return false;                 // 20261011 ZJH 原因 applyPositionTable 已写
    }
    pSol->markDirty();   // 20261011 ZJH 方案改过（applyPositionTable 已置，这里写明）
    // 20261011 ZJH 记审计：新建 = 从无到有，改后写位置表（拍照位置表另有一条，由 applyPositionTable 记）
    // 20261012 ZJH Q4 评审 B-4：改后带上设置一句话（平台的构型、连接点、σ 等初值也留痕）
    foundation::Audit::record(QStringLiteral("新建装配工位/%1").arg(strAsm), QStringLiteral("无"), positionsText(def) + QStringLiteral("；") + settingsText(def));   // i18n: skip（审计照旧中文）
    if (pChange) *pChange = chg;   // 20261011 ZJH 交回改动
    return true;                   // 20261011 ZJH 成功
}

// 20261104 ZJH P5-5 名下位置工位都改读这个图像来源（见头文件）
bool setPositionImageSources(vision::Solution* pSol, const QString& strAsm, const QString& strSource, const QString& strFile, QString* pErr) {
    const QString strSrc = strSource.trimmed();                       // 20261104 ZJH 来源键
    if (strSrc.isEmpty() || strSrc == QLatin1String("camera")) return true;   // 20261104 ZJH 相机：缺省就是，不动
    // 20261104 ZJH 只认图像源声明的两种读盘来源（拼错的会被 frameSourceOf 当相机，悄悄没生效）
    if (strSrc != QLatin1String("folder") && strSrc != QLatin1String("file")) {
        return fail(pErr, QCoreApplication::translate("AsmCreate", "图像来源只能是相机 / 图片文件夹 / 单张图片：%1").arg(strSrc));
    }
    const vision::StationDef* pAsm = pSol ? pSol->station(strAsm) : nullptr;   // 20261104 ZJH 装配工位
    if (!pAsm) return fail(pErr, QCoreApplication::translate("AsmCreate", "方案里没有装配工位「%1」").arg(strAsm));
    AssemblyDef def;                                                  // 20261104 ZJH 它的定义（位置表）
    if (!assemblyDefOf(*pAsm, &def, pErr)) return false;              // 20261104 ZJH 不是装配工位 / 读不出（原因已写）
    for (const AsmPosition& p : def.vecPositions) {                   // 20261104 ZJH 逐个位置
        vision::StationDef* pPos = pSol->station(positionStationOf(strAsm, p));   // 20261104 ZJH 它的位置工位
        if (!pPos) continue;                                          // 20261104 ZJH 防御：applyPositionTable 刚建过
        for (vision::FlowNode& n : pPos->flow.nodes) {                // 20261104 ZJH 同 frameSourceOf：第一个图像源说了算
            if (n.strType != QLatin1String("ImageSource")) continue;  // 20261104 ZJH 不是图像源
            n.params.set(QStringLiteral("source"), strSrc);           // 20261104 ZJH 来源
            n.params.set(QStringLiteral("imageFile"), strFile);       // 20261104 ZJH 路径（没选 = 空，图像源会说去哪儿填）
            break;                                                    // 20261104 ZJH 只改第一个
        }
    }
    pSol->markDirty();   // 20261104 ZJH 方案改过
    return true;         // 20261104 ZJH 改了
}

// 20261031 ZJH 删除装配工位连同它名下的位置工位与记录工位，标定目录不动
bool removeAssemblyStation(vision::Solution* pSol, const QString& strName, QStringList* pRemoved, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmCreate", "没有方案"));   // 20261011 ZJH 防御
    const vision::StationDef* pAsm = pSol->station(strName);   // 20261011 ZJH 要删的工位
    // 20261031 ZJH 报出工位名
    if (!pAsm) return fail(pErr, QCoreApplication::translate("AsmCreate", "方案里没有工位「%1」").arg(strName));
    // 20261011 ZJH 只删装配工位：普通工位走别的路（这里删普通工位会顺手删掉现场做的模板）
    if (!vision::isAssemblyStation(*pAsm)) return fail(pErr, QCoreApplication::translate("AsmCreate", "工位「%1」不是装配工位：这里只删装配工位").arg(strName));
    QStringList lstRemoved;   // 20261011 ZJH 删掉的工位名（按方案里的顺序）
    // 20261011 ZJH 倒着删（下标不乱）：它自己、归它的位置工位、归它的记录工位；别的装配工位与普通工位不碰；标定目录不动
    for (qsizetype i = pSol->stations.size() - 1; i >= 0; --i) {
        const vision::StationDef& st = pSol->stations.at(i);   // 20261011 ZJH 第 i 个工位
        const bool bOwned = st.strName == strName                                                      // 20261011 ZJH 它自己
                            || st.extra.value(QLatin1String(kPositionOwnerKey)).toString() == strName   // 20261011 ZJH 它的位置工位
                            || st.extra.value(QLatin1String(kRecordOwnerKey)).toString() == strName;    // 20261011 ZJH 它的记录工位
        if (!bOwned) continue;            // 20261011 ZJH 不归它：留着
        lstRemoved.prepend(st.strName);   // 20261011 ZJH 记下（保持方案里的顺序）
        pSol->stations.removeAt(i);       // 20261011 ZJH 删
    }
    pSol->markDirty();   // 20261011 ZJH 方案改过
    // 20261011 ZJH 记审计：删了哪些工位
    foundation::Audit::record(QStringLiteral("删除装配工位/%1").arg(strName), lstRemoved.join(QStringLiteral("、")), QStringLiteral("已删除（标定目录留着，重建同名工位时读回）"));   // i18n: skip（审计照旧中文；设计 §2.2）
    if (pRemoved) *pRemoved = lstRemoved;   // 20261011 ZJH 交回删掉的工位名
    return true;                            // 20261011 ZJH 成功
}

// 20261031 ZJH 用向导的设置改装配工位：只取向导管的字段，其余照方案现行那份，走改表流程
bool applyAssemblySettings(vision::Solution* pSol, const QString& strName, const AssemblyDef& def, AsmTableChange* pChange, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmCreate", "没有方案"));   // 20261011 ZJH 防御
    const vision::StationDef* pAsm = pSol->station(strName);   // 20261011 ZJH 要改的装配工位
    // 20261031 ZJH 报出工位名
    if (!pAsm) return fail(pErr, QCoreApplication::translate("AsmCreate", "方案里没有工位「%1」").arg(strName));
    AssemblyDef cur;   // 20261011 ZJH 方案现行那份
    if (!assemblyDefOf(*pAsm, &cur, pErr)) return false;   // 20261011 ZJH 不是装配工位 / 定义读不出（原因 assemblyDefOf 已写）
    // 20261011 ZJH 合并：只有向导管的字段取向导的，其余照方案现行那份（向导手上那份可能是旧的：期间换过品种、挂过卡槽、改过超限）
    AssemblyDef merged = cur;                                  // 20261011 ZJH 从现行那份起
    merged.vecPositions = def.vecPositions;                    // 20261011 ZJH 拍照位置表
    merged.platform.sign = def.platform.sign;                  // 20261011 ZJH 平台轴向（逻辑；UVW / θXY 为 +1）
    merged.stage = def.stage;                                  // 20261011 ZJH Q4-T6 物理平台（构型、UVW 参数、θXY 轴向）
    merged.motion.eKind = def.motion.eKind;                    // 20261011 ZJH 运动输出种类
    merged.motion.strChannel = def.motion.strChannel;          // 20261011 ZJH 运动输出通道
    // 20261012 ZJH Q9a 评审 B-M3：机械手文本协议——方案现行就走机械手时只取向导管的那几项（其余以方案为准：向导手上那份可能是旧的）；
    // 方案现行不走机械手（JSON 里没有这一段）时整段取向导的（向导的记忆里留着上次的关键字等，裁定 Q9a-R13）
    if (cur.motion.eKind == AsmMotionKind::Robot) takeWizardRobotFields(&merged.motion.robot, def.motion.robot);
    else merged.motion.robot = def.motion.robot;               // 20261031 ZJH 方案现行不走机械手：整段取向导的
    merged.motion.cyclic = def.motion.cyclic;                  // 20261014 ZJH Q11a-T5 周期交换的映射（向导设置框四项全管；轮询周期在方案里改，不在这里）
    merged.motion.strDevice = def.motion.strDevice;            // 20261014 ZJH Q11b 运动设备（轴映射在方案 motion.axisMap 里改，不在这里）
    merged.plc.bEnabled = def.plc.bEnabled;                    // 20261011 ZJH PLC 命令字触发开关
    merged.plc.strChannel = def.plc.strChannel;                // 20261011 ZJH PLC 命令字触发通道
    merged.plc.nIntExp = def.plc.nIntExp;                      // 20261106 ZJH 现场简化 P4：PLC 整数倍率（② 页改）
    merged.plc.nBase = def.plc.nBase;                          // 20261106 ZJH 现场简化 P5：命令字基址（⑤ 页改）
    merged.motion.nBase = def.motion.nBase;                    // 20261106 ZJH 现场简化 P5：运动输出基址（⑤ 页改）
    merged.limits = def.limits;                                // 20261106 ZJH 现场简化 P5：超限上下限（④ 页改；原来只能改方案 JSON）
    // 20261012 ZJH Q9a 评审 B-M3：机器人请求——向导管开关与通道；关键字、回复模板方案现行开着时以方案为准，关着（JSON 里没有）时取向导记忆里那份
    if (cur.robotReq.bEnabled) {
        merged.robotReq.bEnabled = def.robotReq.bEnabled;      // 20261012 ZJH 开关
        merged.robotReq.strChannel = def.robotReq.strChannel;  // 20261012 ZJH 文本通道
    } else {  // 20261031 ZJH 方案现行没开机器人请求
        merged.robotReq = def.robotReq;                        // 20261012 ZJH 整段
    }
    // 20261018 ZJH Q13e-T5 数字 I/O 触发——同机器人请求：方案现行开着时只取向导管的那几项（轮询周期、出错线、别的动作线以方案为准）；
    // 关着（JSON 里没有）时整段取向导的（向导记忆里留着上次的线号）
    if (cur.io.bEnabled) takeWizardIoFields(&merged.io, def.io);   // 20261018 ZJH 方案里开着：只取向导管的那几项
    else merged.io = def.io;                                        // 20261018 ZJH 方案里关着：整段取向导的
    merged.sections = def.sections;                            // 20261011 ZJH 可选工段（20261013 ZJH Q9c-T6 含拾取段）
    merged.sync = def.sync;                                    // 20261013 ZJH Q10a-T4 相机同步（向导第 1 步「相机同步」一行）
    merged.strTemplate = def.strTemplate;                      // 20261013 ZJH Q9c-T6 工艺模板（向导第 1 步的芯片；原来取方案现行那份，建好后改模板不生效）
    merged.mapAcqSequences = def.mapAcqSequences;              // 20261014 ZJH Q10c 评审 B-S1：采集序列（向导第 1 步「采集序列」一行；原来漏了，建好之后改序列永远进不了方案）
    // 20261011 ZJH 走改表那条路：校验、位置工位增删、写回定义、主干按工段重生成、卡槽对齐；失败方案原样
    if (!applyPositionTable(pSol, strName, merged, pChange, pErr)) return false;
    // 20261011 ZJH 设置变了另记一条审计（位置表的改动 applyPositionTable 已记）
    const QString strBefore = settingsText(cur);      // 20261011 ZJH 改前
    const QString strAfter = settingsText(merged);    // 20261011 ZJH 改后
    if (strBefore != strAfter) foundation::Audit::record(QStringLiteral("装配工位设置/%1").arg(strName), strBefore, strAfter);   // i18n: skip（审计照旧中文）
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 两份装配定义里向导管的字段是否全一样，与合并清单一一对应
bool sameAssemblySettings(const AssemblyDef& a, const AssemblyDef& b) {
    // 20261011 ZJH 位置表逐行逐字段（位置工位名也比：它认的是同一个位置工位）
    if (a.vecPositions.size() != b.vecPositions.size()) return false;
    for (qsizetype i = 0; i < a.vecPositions.size(); ++i) {  // 20261031 ZJH 逐行比，边界为行数
        const AsmPosition& p = a.vecPositions.at(i);   // 20261011 ZJH 一边
        const AsmPosition& q = b.vecPositions.at(i);   // 20261011 ZJH 另一边
        // 20261026 ZJH P2-g3 加看哪个 Mark、目标从哪来（漏比 = 只改它们的提交当成没改）
        if (p.strName != q.strName || p.strCamera != q.strCamera || p.eRole != q.eRole || p.nPoint != q.nPoint || p.eMount != q.eMount
            || p.strStation != q.strStation || p.strMarkNode != q.strMarkNode || p.strLookAt != q.strLookAt || p.bTargetEvery != q.bTargetEvery
            || p.strLocator != q.strLocator) {   // 20261027 ZJH A2-a2b 定位方式
            return false;                        // 20261031 ZJH 有一项不同
        }
        // 20261012 ZJH Q9b-T3 标定基准位也是向导管的（第 3 步编辑区）：设没设、设了的数（逐位比）
        if (p.bCalibBase != q.bCalibBase) return false;
        // 20261031 ZJH 设了基准位且数不同
        if (p.bCalibBase && (p.axisCalibBase.dX != q.axisCalibBase.dX || p.axisCalibBase.dY != q.axisCalibBase.dY || p.axisCalibBase.dD != q.axisCalibBase.dD)) {
            return false;  // 20261031 ZJH 基准位不同
        }
    }
    // 20261011 ZJH Q4-T6 物理平台：构型、UVW 全部参数（只比构型用到的轴）、θXY 轴向
    if (!sameStage(a.stage, b.stage)) return false;
    // 20261011 ZJH 其余向导管的字段（与 applyAssemblySettings 的合并清单一一对应）
    return a.platform.sign.nX == b.platform.sign.nX && a.platform.sign.nY == b.platform.sign.nY && a.platform.sign.nD == b.platform.sign.nD
           && a.motion.eKind == b.motion.eKind && a.motion.strChannel == b.motion.strChannel
           // 20261012 ZJH Q9a 机械手协议只在走机械手时算；20261012 ZJH Q9a 评审 B-M3 只比向导管的那几项（与合并清单一一对应）
           && (a.motion.eKind != AsmMotionKind::Robot || sameWizardRobotFields(a.motion.robot, b.motion.robot))
           && (a.motion.eKind != AsmMotionKind::Cyclic || a.motion.cyclic == b.motion.cyclic)   // 20261014 ZJH Q11a-T5 周期交换的映射只在走周期交换时算
           && (a.motion.eKind != AsmMotionKind::Plugin || a.motion.strDevice == b.motion.strDevice)   // 20261014 ZJH Q11b 运动设备只在走运动插件时算
           && a.plc.bEnabled == b.plc.bEnabled && a.plc.strChannel == b.plc.strChannel
           && a.plc.nIntExp == b.plc.nIntExp                                           // 20261106 ZJH 现场简化 P4：只改倍率的提交不能当成没改
           && a.plc.nBase == b.plc.nBase && a.motion.nBase == b.motion.nBase           // 20261106 ZJH 现场简化 P5：只改基址也算改
           && a.limits.dMinX == b.limits.dMinX && a.limits.dMaxX == b.limits.dMaxX     // 20261106 ZJH 现场简化 P5：超限上下限
           && a.limits.dMinY == b.limits.dMinY && a.limits.dMaxY == b.limits.dMaxY
           && a.limits.dMinD == b.limits.dMinD && a.limits.dMaxD == b.limits.dMaxD
           // 20261013 ZJH Q10a-T4 相机同步；20261014 ZJH Q10a 评审 B-I2：软触发时只比开关（向导草稿留着的同步线不算改动，不然来回切一下就整份重装）
           && a.sync.bIo == b.sync.bIo && (!a.sync.bIo || a.sync == b.sync)
           && a.robotReq.bEnabled == b.robotReq.bEnabled
           && (!a.robotReq.bEnabled || a.robotReq.strChannel == b.robotReq.strChannel)   // 20261012 ZJH Q9a 评审 B-M3：开着时向导只管通道
           && a.io.bEnabled == b.io.bEnabled && (!a.io.bEnabled || sameWizardIoFields(a.io, b.io))   // 20261018 ZJH Q13e-T5 数字 I/O 只在开着时比向导管的那几项
           && a.sections.bLoop == b.sections.bLoop && a.sections.bRecheck == b.sections.bRecheck
           && a.sections.bPick == b.sections.bPick && a.strTemplate == b.strTemplate    // 20261013 ZJH Q9c-T6 拾取段与模板（只改它们的提交原来会被当成没改）
           && a.mapAcqSequences == b.mapAcqSequences;                                     // 20261014 ZJH Q10c 评审 B-S1：采集序列（只改它的提交原来被当成没改）
}

// 20261031 ZJH 给一行拍照位置挑点号：nSkipRow 是正在改的行，按用途分别挑
int asmPairPoint(const AssemblyDef& def, int nSkipRow, AsmRole eRole) {
    // 20261013 ZJH Q9c-T2 料：点号是料 Mark 的序号——给还没用的那个（1 优先；两个都用了给 2，校验会点名重了）
    if (eRole == AsmRole::Part) {
        bool arrUsed[kAsmMaxPartMarks + 1] = {};   // 20261013 ZJH 序号 1 / 2 用了没有
        for (int i = 0; i < def.vecPositions.size(); ++i) {            // 20261031 ZJH 逐行看，边界为行数
            const AsmPosition& p = def.vecPositions.at(i);             // 20261031 ZJH 这一行
            if (i == nSkipRow || p.eRole != AsmRole::Part) continue;   // 20261013 ZJH 正在换的这一行 / 别的用途
            if (p.nPoint >= 1 && p.nPoint <= kAsmMaxPartMarks) arrUsed[p.nPoint] = true;  // 20261031 ZJH 记下这个序号已用
        }
        for (int n = 1; n <= kAsmMaxPartMarks; ++n) {                  // 20261031 ZJH 从 1 往上找
            if (!arrUsed[n]) return n;   // 20261013 ZJH 第一个没用的
        }
        return kAsmMaxPartMarks;         // 20261031 ZJH 都用了：给最大序号，校验会点名
    }
    // 20261026 ZJH P2-g1：目标+对象自己成一个点——给第一个没被占的点号（目标 / 对象 / 目标+对象都算占）
    if (eRole == AsmRole::TargetRef) {
        bool arrUsed[kAsmMaxPoints + 1] = {};   // 20261026 ZJH 点号 1–8 占了没有
        for (int i = 0; i < def.vecPositions.size(); ++i) {  // 20261031 ZJH 逐行看，边界为行数
            const AsmPosition& p = def.vecPositions.at(i);   // 20261031 ZJH 这一行
            if (i == nSkipRow || p.eRole == AsmRole::Calib || p.eRole == AsmRole::Part) continue;   // 20261026 ZJH 正在换的这一行 / 不配对的用途
            if (p.nPoint >= 1 && p.nPoint <= kAsmMaxPoints) arrUsed[p.nPoint] = true;               // 20261031 ZJH 记下这个点号已占
        }
        for (int n = 1; n <= kAsmMaxPoints; ++n) {  // 20261031 ZJH 从 1 往上找
            if (!arrUsed[n]) return n;   // 20261026 ZJH 第一个空着的
        }
        return kAsmMaxPoints;   // 20261026 ZJH 都占了：校验会点名
    }
    if (eRole != AsmRole::Target && eRole != AsmRole::Object) return 0;   // 20261013 ZJH 标定点不配对
    const AsmRole eOther = eRole == AsmRole::Target ? AsmRole::Object : AsmRole::Target;   // 20261013 ZJH 伴的用途
    int arrThis[kAsmMaxPoints + 1] = {};    // 20261013 ZJH 每个点上这个用途有几行
    int arrOther[kAsmMaxPoints + 1] = {};   // 20261013 ZJH 每个点上伴的用途有几行
    int nMax = 0;                           // 20261013 ZJH 最大点号
    for (int i = 0; i < def.vecPositions.size(); ++i) {  // 20261031 ZJH 逐行数各点上的目标与对象，边界为行数
        if (i == nSkipRow) continue;   // 20261013 ZJH 正在换的这一行不算
        const AsmPosition& p = def.vecPositions.at(i);   // 20261031 ZJH 这一行
        // 20261026 ZJH P2-g1：目标+对象占着自己的点（新的一点不能落在它上面）
        if (p.eRole == AsmRole::TargetRef && p.nPoint >= 1 && p.nPoint <= kAsmMaxPoints) nMax = std::max(nMax, p.nPoint);
        if (p.eRole != AsmRole::Target && p.eRole != AsmRole::Object) continue;   // 20261013 ZJH Q9c-T2 料的点号是 Mark 序号（不算点号）、标定点不配对
        if (p.nPoint < 1 || p.nPoint > kAsmMaxPoints) continue;   // 20261013 ZJH 越界
        if (p.eRole == eRole) ++arrThis[p.nPoint];                // 20261031 ZJH 本用途在这个点上多一行
        else if (p.eRole == eOther) ++arrOther[p.nPoint];         // 20261031 ZJH 伴的用途在这个点上多一行
        nMax = std::max(nMax, p.nPoint);          // 20261031 ZJH 记下最大点号
    }
    for (int n = 1; n <= kAsmMaxPoints; ++n) {    // 20261031 ZJH 找第一个缺伴的点
        if (arrOther[n] > arrThis[n]) return n;   // 20261013 ZJH 这个点缺伴：就它
    }
    return nMax == 0 ? 1 : std::min(nMax + 1, kAsmMaxPoints);   // 20261013 ZJH 都配齐了：新的一点
}

// 20261031 ZJH 向导里工艺模板的选项目录
QVector<AsmChoice> asmTemplateChoices() {
    // 20261011 ZJH 引导对位、复检；20261013 ZJH Q9c-T6 贴装、拾取放开（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、裁定 Q9c-R1）：
    // 引导对位 / 贴装是核心（互斥），拾取、复检叠加；组合规则（只拾取时复检不可选）由向导模型按草稿判
    return {
        choice(QStringLiteral("guide"), QCoreApplication::translate("AsmCreate", "引导对位"), true, QString()),  // 20261031 ZJH 引导对位
        choice(QStringLiteral("place"), QCoreApplication::translate("AsmCreate", "贴装"), true, QString()),
        choice(QStringLiteral("pick"), QCoreApplication::translate("AsmCreate", "拾取"), true, QString()),
        choice(QStringLiteral("recheck"), QCoreApplication::translate("AsmCreate", "复检"), true, QString()),
        // 20261026 ZJH P2-g4（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-9）：上料定位是预设（引导对位 + 1 行目标+对象 + 关闭环 / 复检），不是第四种工艺模板
        choice(QStringLiteral("feed"), QCoreApplication::translate("AsmCreate", "上料定位"), true, QString()),
    };
}

// 20261031 ZJH 工艺模板给界面看的文字：核心那一项再加叠加段
QString asmTemplateText(const AssemblyDef& def) {
    // 20261013 ZJH 核心那一项
    QString str = def.strTemplate == kAsmTemplatePlace  ? QCoreApplication::translate("AsmCreate", "贴装")
                  : def.strTemplate == kAsmTemplatePick ? QCoreApplication::translate("AsmCreate", "只拾取")   // 20261013 ZJH Q9c 评审 B-M7：与设计、术语、芯片悬停同一个叫法
                                                        : QCoreApplication::translate("AsmCreate", "引导对位");
    if (def.hasCore() && def.hasPick()) str += QCoreApplication::translate("AsmCreate", " + 拾取");   // 20261013 ZJH 叠加的拾取段
    if (def.hasRecheck()) str += QCoreApplication::translate("AsmCreate", " + 复检");                 // 20261013 ZJH 叠加的复检段
    return str;  // 20261031 ZJH 返回模板文字
}

// 20261031 ZJH 向导里运控平台的选项目录
QVector<AsmChoice> asmPlatformChoices() {
    // 20261011 ZJH XYθ 模组；20261011 ZJH Q4-T6 UVW 模组、θXY 模组（θ 在下）能用了；20261012 ZJH Q9a 机械手（平面）能用了
    return {
        choice(QStringLiteral("xyd"), QCoreApplication::translate("AsmCreate", "XYθ 模组"), true, QString()),  // 20261031 ZJH XYθ 模组
        choice(QStringLiteral("uvw"), QCoreApplication::translate("AsmCreate", "UVW 模组"), true, QString()),
        choice(QStringLiteral("dxy"), QCoreApplication::translate("AsmCreate", "θXY 模组"), true, QString()),
        choice(QStringLiteral("robot"), QCoreApplication::translate("AsmCreate", "机械手"), true, QString()),
    };
}

// 20261031 ZJH 向导里相机安装方式的选项目录
QVector<AsmChoice> asmMountChoices() {
    // 20261011 ZJH 固定安装现在能用；随动的换算在 Q10
    // 20261014 ZJH Q10b-T6：三种都能选（挂在每个拍照位置上、按相机联动；写法同方案的 mount）
    return {
        choice(QStringLiteral("fixed"), mountText(AsmMount::Fixed), true, QString()),  // 20261031 ZJH 固定安装
        choice(QStringLiteral("follow"), mountText(AsmMount::Follow), true, QString()),
        choice(QStringLiteral("followRot"), mountText(AsmMount::FollowRot), true, QString()),
    };
}

// 20261018 ZJH 触发来源的选项（见头文件）；Q13e-T5 加 bHasIoDevices：方案里有 IO 设备才放开「数字 I/O」
QVector<AsmChoice> asmTriggerChoices(bool bHasChannels, bool bHasTextChannels, bool bHasIoDevices) {
    // 20261102 ZJH 手动（阶段板按钮）总能用；PLC 通用映射要方案里有通道；其余按路线表
    return {
        choice(QStringLiteral("manual"), QCoreApplication::translate("AsmCreate", "手动（阶段板按钮）"), true, QString()),  // 20261031 ZJH 手动总能用
        choice(QStringLiteral("plc"), QCoreApplication::translate("AsmCreate", "PLC · 通用映射"), bHasChannels, noChannelText()),
        // 20261018 ZJH Q13e-T5 数字 I/O：PLC 的输出线接到方案里一台 IO 设备的输入线，握手线接回 PLC——要方案里有 IO 设备
        choice(QStringLiteral("io"), QCoreApplication::translate("AsmCreate", "数字 I/O"), bHasIoDevices,
               QCoreApplication::translate("AsmCreate", "方案里没有 IO 设备：先在方案的 io 段配一台（PLC 的输出线接它的输入线，它的输出线接回 PLC）")),
        // 20261012 ZJH Q9a-T4 机器人请求：机械手经文本通道发「REQ <动作> …」，要方案里有文本通道
        choice(QStringLiteral("robot"), QCoreApplication::translate("AsmCreate", "机器人请求"), bHasTextChannels, noTextChannelText()),
        choice(QStringLiteral("opcua"), QCoreApplication::translate("AsmCreate", "OPC UA"), false,
               laterText(QCoreApplication::translate("AsmCreate", "OPC UA 触发"), QStringLiteral("Q15"))),
    };
}

// 20261018 ZJH Q13e-T5 数字 I/O 第一根动作线的缺省动作码（见头文件）
int asmIoDefaultAction(const AssemblyDef& def) {
    // 20261018 ZJH 按工段挑：全流程（要闭环段）→ 计算（要核心段）→ 拾取（要拾取段）；都没有（不会发生：至少有标定段）给拍目标
    for (const AsmAction e : {AsmAction::Full, AsmAction::Compute, AsmAction::Pick}) {
        if (actionAvailable(def, e, nullptr)) return static_cast<int>(e);   // 20261018 ZJH 这一版发得了：就用它
    }
    return static_cast<int>(AsmAction::Target);   // 20261018 ZJH 兜底：拍目标
}

// 20261031 ZJH 向导里相机同步方式的选项目录，有 IO 设备才放开硬触发
QVector<AsmChoice> asmSyncChoices(bool bHasIoDevices) {
    return {  // 20261031 ZJH 两种同步方式
        // 20261014 ZJH Q10a 评审 B-M8：叫法统一成「并行软触发」（术语表）
        choice(QStringLiteral("soft"), QCoreApplication::translate("AsmCreate", "并行软触发"), true, QString()),   // 20261013 ZJH 一拍的相机同时戳
        // 20261014 ZJH Q10a 评审 B-I1：IO 设备在方案的 io 段里配（设备窗口的 IO 页只看不加），原因照实说
        choice(QStringLiteral("io"), QCoreApplication::translate("AsmCreate", "IO 硬触发同步"), bHasIoDevices,
               QCoreApplication::translate("AsmCreate", "方案里没有 IO 设备：先在方案的 io 段配一台（视觉的输出线接全部相机的触发输入）")),
    };
}

// 20261031 ZJH 向导里采集序列的选项目录：基本一项加方案里每个序列，不能用的带原因
QVector<AsmChoice> asmAcqSequenceChoices(const QMap<QString, QStringList>& mapProblems, bool bHwSync) {
    QVector<AsmChoice> vec;   // 20261014 ZJH 目录
    vec << choice(QString(), QCoreApplication::translate("AsmCreate", "基本"), true, QString());   // 20261014 ZJH 基本：每台相机各拍一张
    for (auto it = mapProblems.constBegin(); it != mapProblems.constEnd(); ++it) {   // 20261014 ZJH 方案里的序列（QMap 按名字升序）
        QString strWhy;                                                            // 20261014 ZJH 灰着的原因
        if (bHwSync) {                                                             // 20261014 ZJH 硬触发同步下不能用
            strWhy = QCoreApplication::translate("AsmCreate", "硬触发同步下不能用采集序列（一个脉冲让线上全部相机曝光，与逐张戳、改参数相冲）");  // 20261031 ZJH 硬触发同步下的原因
        } else if (!it.value().isEmpty()) {                                        // 20261014 ZJH 序列有问题
            strWhy = it.value().join(QCoreApplication::translate("AsmCreate", "；"));                       // 20261031 ZJH 把序列的问题连成一句
        }
        vec << choice(it.key(), it.key(), strWhy.isEmpty(), strWhy);  // 20261031 ZJH 原因为空的才能选
    }
    return vec;   // 20261014 ZJH 交回
}

// 20261031 ZJH 这份定义里实际有的拍照阶段
QVector<AsmShot> asmAcqShots(const AssemblyDef& def) {
    QVector<AsmShot> vec;                                              // 20261014 ZJH 阶段
    // 20261014 ZJH 评审 B-I2：与 AssemblyDef::hasShot 同一口径（顺序：拍目标、拍对象、复检、拾取、标定走位）
    for (AsmShot e : {AsmShot::Target, AsmShot::Object, AsmShot::Recheck, AsmShot::Pick, AsmShot::Calib}) {
        if (def.hasShot(e)) vec << e;                                  // 20261014 ZJH 这个阶段有
    }
    return vec;                                                        // 20261014 ZJH 交回
}

// 20261031 ZJH 核文本通道没有被两个用处同时占，撞了就点名两个用处
bool asmCheckTextChannelClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr) {
    QHash<QString, QString> mapOwner;   // 20261012 ZJH 文本通道名 → 已经占着它的用处
    // 20261012 ZJH 占一条：空名不算（定义校验另管）；已被占就点名两个用处
    auto claim = [&mapOwner, pErr](const QString& strChannel, const QString& strUse) -> bool {
        const QString strCh = strChannel.trimmed();   // 20261012 ZJH 通道名（同 CommConfig 去首尾空白）
        if (strCh.isEmpty()) return true;             // 20261031 ZJH 空名不算
        const auto it = mapOwner.constFind(strCh);    // 20261031 ZJH 查谁已占着它
        if (it != mapOwner.cend()) {                  // 20261031 ZJH 已被占
            // 20261031 ZJH 报出通道名与两个用处
            return fail(pErr, QCoreApplication::translate("AsmCreate", "文本通道「%1」被「%2」与「%3」同时用：一条文本通道只给一个用处"
                                                                       "（一问一答与对端主动来的行会互相抢；机器人程序为每个用处开一个 socket）")
                                  .arg(strCh, it.value(), strUse));
        }
        mapOwner.insert(strCh, strUse);  // 20261031 ZJH 登记占用
        return true;                     // 20261031 ZJH 占成功
    };
    for (const auto& p : vecDefs) {        // 20261031 ZJH 逐个装配工位
        const AssemblyDef& d = p.second;   // 20261012 ZJH 这个装配工位
        if (d.motion.eKind == AsmMotionKind::Robot  // 20261031 ZJH 走机械手运动输出且通道已被占
            && !claim(d.motion.strChannel, QCoreApplication::translate("AsmCreate", "%1 的机械手运动输出").arg(p.first))) {
            return false;                  // 20261031 ZJH 撞了
        }
        if (d.robotReq.bEnabled && !claim(d.robotReq.strChannel, QCoreApplication::translate("AsmCreate", "%1 的机器人请求").arg(p.first))) return false;  // 20261031 ZJH 开着机器人请求且通道已被占
    }
    return true;   // 20261012 ZJH 两两不同
}

namespace {
// 20261018 ZJH 一根线上的一个占用：谁、是不是数字 I/O 的线（只核涉及数字 I/O 的共用：别的共用是老方案里就有的写法）
// 20261029 ZJH 审核 A6-6：从 asmCheckIoLineClaims 里提出来——设备窗口手动写输出前查「这根线被谁占着」用同一套口径（asmIoOutputClaimants）
struct IoLineClaim {
    QString strWho;      // 20261018 ZJH 给人看的占用方
    bool    bIo = false;  // 20261018 ZJH 是数字 I/O 的线
};
using IoLineClaimMap = QHash<QString, QVector<IoLineClaim>>;   // 20261029 ZJH 「设备 + 线号」→ 这根线上的占用
const QChar kIoLineKeySep(0x1F);   // 20261018 ZJH 键里设备名与线号之间的分隔（设备名里不会有）

// 20261029 ZJH 审核 A6-6：一根线的键（设备名 + 分隔 + 线号）
QString ioLineKey(const QString& strDev, int nLine) {
    return strDev + kIoLineKeySep + QString::number(nLine);   // 20261029 ZJH 交回键
}

// 20261029 ZJH 审核 A6-6：收集方案里全部 IO 线占用——输出线的写者进 *pOut、输入线的读者进 *pIn（原 asmCheckIoLineClaims 的①②③，逐字未改）
void collectIoLineClaims(const vision::Solution& sol, const QVector<QPair<QString, AssemblyDef>>& vecDefs, IoLineClaimMap* pOut, IoLineClaimMap* pIn) {
    IoLineClaimMap& mapOut = *pOut;   // 20261018 ZJH 「设备 + 线号」→ 写者（输出线）
    IoLineClaimMap& mapIn = *pIn;     // 20261018 ZJH 「设备 + 线号」→ 读者（输入线）
    // 20261018 ZJH 记一个占用：没有设备 / 线号小于 0（不接）不算
    const auto add = [](IoLineClaimMap* pMap, const QString& strDev, int nLine, const QString& strWho, bool bIo) {
        if (strDev.isEmpty() || nLine < 0) return;   // 20261018 ZJH 没接
        const QString strKey = ioLineKey(strDev, nLine);   // 20261018 ZJH 这根线的键
        (*pMap)[strKey].append(IoLineClaim{strWho, bIo});   // 20261018 ZJH 记下
    };
    // 20261018 ZJH ① 装配工位：数字 I/O 的握手线（写）与动作线（读）、相机同步线（写）
    for (const auto& p : vecDefs) {
        const AssemblyDef& d = p.second;   // 20261018 ZJH 这个装配工位
        if (d.io.bEnabled) {               // 20261018 ZJH 开着数字 I/O
            const QVector<QPair<QString, int>> vecOuts = {   // 20261018 ZJH 五根握手线
                {QCoreApplication::translate("AsmCreate", "忙"), d.io.nBusy}, {QCoreApplication::translate("AsmCreate", "完成"), d.io.nDone},  // 20261031 ZJH 忙、完成两根握手线
                {QStringLiteral("OK"), d.io.nOk}, {QStringLiteral("NG"), d.io.nNg}, {QCoreApplication::translate("AsmCreate", "出错"), d.io.nError}};
            for (const auto& pr : vecOuts) {   // 20261018 ZJH 逐根记写者
                // 20261031 ZJH 记一个握手线写者，名字里带工位与线名
                add(&mapOut, d.io.strDevice, pr.second, QCoreApplication::translate("AsmCreate", "装配工位「%1」的数字 I/O「%2」").arg(p.first, pr.first), true);
            }
            for (const AsmIoAction& a : d.io.vecActions) {   // 20261018 ZJH 逐根记读者
                // 20261031 ZJH 记一个动作线读者，名字里带工位与动作码
                add(&mapIn, d.io.strDevice, a.nLine, QCoreApplication::translate("AsmCreate", "装配工位「%1」的数字 I/O 动作 %2").arg(p.first, QString::number(a.nAction)), true);
            }
        }
        if (d.sync.bIo) add(&mapOut, d.sync.strDevice, d.sync.nLine, QCoreApplication::translate("AsmCreate", "装配工位「%1」的相机同步线").arg(p.first), false);   // 20261018 ZJH 同步脉冲线
    }
    // 20261018 ZJH ② 塔灯的四根线（写）——段坏了由装配器自己报，这里不重复
    vision::TowerLightConfig tower;   // 20261018 ZJH 方案 io.tower
    if (vision::TowerLightConfig::fromJson(sol.io.value(QStringLiteral("tower")).toObject(), &tower, nullptr) && !tower.strDevice.isEmpty()) {  // 20261031 ZJH 塔灯段读得出且接了设备
        const QVector<QPair<QString, int>> vecTower = {   // 20261018 ZJH 绿 / 黄 / 红 / 蜂鸣
            {QCoreApplication::translate("AsmCreate", "绿"), tower.nGreen}, {QCoreApplication::translate("AsmCreate", "黄"), tower.nYellow},                   // 20261031 ZJH 绿、黄两根
            {QCoreApplication::translate("AsmCreate", "红"), tower.nRed}, {QCoreApplication::translate("AsmCreate", "蜂鸣"), tower.nBuzzer}};
        for (const auto& pr : vecTower) add(&mapOut, tower.strDevice, pr.second, QCoreApplication::translate("AsmCreate", "塔灯（%1）").arg(pr.first), false);   // 20261018 ZJH 逐根记写者
    }
    // 20261018 ZJH ③ 普通工位：结果输出线（写）、IO 触发线（读）。装配工位自己的工位触发设成 IO 已在装配期另拒
    for (const vision::StationDef& st : sol.stations) {
        if (!st.strOutputDevice.isEmpty()) {   // 20261018 ZJH 出结果信号
            add(&mapOut, st.strOutputDevice, st.nOkLine, QCoreApplication::translate("AsmCreate", "工位「%1」的 OK 输出").arg(st.strName), false);  // 20261031 ZJH OK 输出线的写者
            add(&mapOut, st.strOutputDevice, st.nNgLine, QCoreApplication::translate("AsmCreate", "工位「%1」的 NG 输出").arg(st.strName), false);  // 20261031 ZJH NG 输出线的写者
        }
        if (st.trigger == vision::TriggerMode::Io) {   // 20261018 ZJH IO 沿触发
            add(&mapIn, st.strIoDevice, st.nIoLine, QCoreApplication::translate("AsmCreate", "工位「%1」的 IO 触发").arg(st.strName), false);       // 20261031 ZJH IO 触发线的读者
        }
    }
}
}   // namespace

// 20261031 ZJH 核 IO 线占用：涉及数字 I/O 的线被两方同时写或同时读时报错
bool asmCheckIoLineClaims(const vision::Solution& sol, const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr) {
    IoLineClaimMap mapOut;   // 20261018 ZJH 「设备 + 线号」→ 写者（输出线）
    IoLineClaimMap mapIn;    // 20261018 ZJH 「设备 + 线号」→ 读者（输入线）
    collectIoLineClaims(sol, vecDefs, &mapOut, &mapIn);   // 20261029 ZJH 审核 A6-6：收集挪进共用函数（口径不变）
    // 20261018 ZJH 核：一根线上有两个以上占用、且其中至少一个是数字 I/O 的——撞，点名设备、线号与两方（按键排序，报哪一处不随哈希顺序变）
    const auto check = [pErr](const IoLineClaimMap& map, bool bOutput) {
        QStringList lstKeys = map.keys();   // 20261018 ZJH 全部线
        lstKeys.sort();                     // 20261018 ZJH 固定顺序
        for (const QString& strKey : lstKeys) {                    // 20261031 ZJH 逐根线
            const QVector<IoLineClaim>& vec = map.value(strKey);   // 20261018 ZJH 这根线上的占用
            if (vec.size() < 2) continue;                     // 20261018 ZJH 只有一方：不撞
            int nIo = -1;                                     // 20261018 ZJH 数字 I/O 那一方
            for (int i = 0; i < vec.size() && nIo < 0; ++i) {  // 20261031 ZJH 找数字 I/O 那一方
                if (vec.at(i).bIo) nIo = i;                    // 20261018 ZJH 找到
            }
            if (nIo < 0) continue;                            // 20261018 ZJH 不涉及数字 I/O：照旧不管
            const int nOther = nIo == 0 ? 1 : 0;              // 20261018 ZJH 另一方
            const QStringList lstPart = strKey.split(kIoLineKeySep);  // 20261018 ZJH 设备名、线号
            const QString strWhy = bOutput                    // 20261031 ZJH 输出线与输入线各一种说法
                ? QCoreApplication::translate("AsmCreate", "IO 设备「%1」的输出线 %2 同时给了「%3」与「%4」：一根输出线只能有一个写者")
                : QCoreApplication::translate("AsmCreate", "IO 设备「%1」的输入线 %2 同时给了「%3」与「%4」：数字 I/O 的动作线只能有一个读者");
            return fail(pErr, strWhy.arg(lstPart.value(0), lstPart.value(1), vec.at(nIo).strWho, vec.at(nOther).strWho));  // 20261031 ZJH 报出设备、线号与两方
        }
        return true;   // 20261018 ZJH 这一类线没有撞的
    };
    return check(mapOut, true) && check(mapIn, false);   // 20261018 ZJH 输出线、输入线都不撞
}

// 20261031 ZJH 某设备某根输出线此刻被谁占着，设备窗口手动写输出前用
QStringList asmIoOutputClaimants(const vision::Solution& sol, const QVector<QPair<QString, AssemblyDef>>& vecDefs, const QString& strDevice, int nLine) {
    IoLineClaimMap mapOut;   // 20261029 ZJH 输出线的写者
    IoLineClaimMap mapIn;    // 20261029 ZJH 输入线的读者（这里用不到，收集函数一起填）
    collectIoLineClaims(sol, vecDefs, &mapOut, &mapIn);   // 20261029 ZJH 与 asmCheckIoLineClaims 同一套口径
    QStringList lst;         // 20261029 ZJH 交回的占用方
    for (const IoLineClaim& c : mapOut.value(ioLineKey(strDevice, nLine))) lst << c.strWho;   // 20261029 ZJH 这根线上的每个写者
    return lst;              // 20261029 ZJH 空 = 没人占
}

// 20261031 ZJH 向导里运动输出的选项目录，不能选的带原因
QVector<AsmChoice> asmMotionChoices(bool bHasChannels, bool bHasTextChannels, bool bRobotStage, bool bHasMotionDevices) {
    // 20261011 ZJH 仿真总能用；PLC 要方案里有通道。20261012 ZJH Q9a-T3 机械手文本协议发的是控制器 X / Y / Rz：平台要是机械手、要有文本通道
    const QString strRobotWhy = !bRobotStage ? QCoreApplication::translate("AsmCreate", "运控平台先选「机械手」：机械手文本协议发的是控制器 X / Y / Rz")
                                             : noTextChannelText();   // 20261012 ZJH 不能选的原因（平台优先说）
    return {  // 20261031 ZJH 运动输出的五种选项
        choice(QStringLiteral("sim"), QCoreApplication::translate("AsmCreate", "仿真"), true, QString()),  // 20261031 ZJH 仿真总能用
        choice(QStringLiteral("plc"), QCoreApplication::translate("AsmCreate", "PLC"), bHasChannels, noChannelText()),
        choice(QStringLiteral("robot"), QCoreApplication::translate("AsmCreate", "机械手（文本协议）"), bRobotStage && bHasTextChannels, strRobotWhy),
        // 20261014 ZJH Q11a-T5 周期交换（现场总线 / 网关式寄存器映射）：要字读写通道（同 PLC），任何平台都能配（物理平台由组合根包换算）
        // 20261014 ZJH 评审 B-m5：写明是 PLC / 网关的寄存器映射（与「机械手（文本协议）」同一口径，现场找得到）
        choice(QStringLiteral("cyclic"), QCoreApplication::translate("AsmCreate", "周期交换（PLC / 网关映射）"), bHasChannels, noChannelText()),
        // 20261014 ZJH Q11b-T4 运动插件（厂商运动控制器经插件）：要方案里有运动设备，任何平台都能配（物理平台由组合根包换算）
        choice(QStringLiteral("plugin"), QCoreApplication::translate("AsmCreate", "运动插件（厂商驱动）"), bHasMotionDevices,
               QCoreApplication::translate("AsmCreate", "方案里没有运动设备：在方案的 motion.devices 里配（设备窗口「运动」页可看）")),
    };
}

}   // namespace quartz::assembly
