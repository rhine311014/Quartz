// 20261018 ZJH Q13e-T3 IO 控制线服务（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R1、R6、R7、§3）
#include "LineIoService.h"   // 20261018 ZJH 本服务声明

#include "Logger.h"   // 20261018 ZJH QZ_LOGx
#include "Paths.h"    // 20261018 ZJH 配置目录

#include <QCoreApplication>   // 20261018 ZJH translate：给用户看的原因过翻译
#include <QFile>              // 20261018 ZJH 读配置文件
#include <QHash>              // 20261018 ZJH 线号查重
#include <QJsonArray>         // 20261018 ZJH 号位、结果线是数组
#include <QJsonDocument>      // 20261018 ZJH 解析配置文件
#include <QPair>              // 20261018 ZJH （信号名, 线号）
#include <QSet>               // 20261018 ZJH 各段认得的键
#include <QVector>            // 20261018 ZJH 线号表

#include <algorithm>   // 20261018 ZJH std::clamp

namespace quartz::app {   // 20261018 ZJH 应用层（组合根）命名空间

namespace {   // 20261018 ZJH 本文件内部的工具

constexpr int kMaxRecipeBits = 8;     // 20261018 ZJH 号位最多 8 位（配方号 1–255）
constexpr int kMaxResultLines = 256;  // 20261018 ZJH 结果线最多 256 根（BOOL 位号 0–255）

// 20261018 ZJH 写原因、返回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261018 ZJH 调用方要原因才写
    return false;               // 20261018 ZJH 一律返回假（调用方直接 return fail(...)）
}

// 20261018 ZJH 一段里认不得的键（多半是拼错）照常读其余的，但要说出来
void warnUnknown(const QJsonObject& o, const QString& strSection, const QSet<QString>& setKnown, QStringList* pWarn) {
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261018 ZJH 逐个键看
        if (setKnown.contains(it.key())) continue;   // 20261018 ZJH 认得
        // 20261018 ZJH 顶层不带段名，各段带「段.键」
        const QString strKey = strSection.isEmpty() ? it.key() : QStringLiteral("%1.%2").arg(strSection, it.key());
        // 20261018 ZJH 记一条提醒（组合根写进日志，不拦启用）
        *pWarn << QStringLiteral("认不得的键「%1」（拼错了？）：不理").arg(strKey);   // i18n: skip（日志）
    }
}

// 20261018 ZJH 一根线：没写 / null / -1 = 不接；要是不小于 -1 的整数
bool readLine(const QJsonObject& sec, const QString& strSection, const QString& strKey, int* pLine, QString* pErr) {
    *pLine = -1;   // 20261018 ZJH 缺省不接
    const QJsonValue v = sec.value(strKey);   // 20261018 ZJH 原值
    if (v.isUndefined() || v.isNull()) return true;   // 20261018 ZJH 没写
    if (!v.isDouble() || v.toDouble() != static_cast<double>(v.toInt()) || v.toInt() < -1) {   // 20261018 ZJH 不是数、不是整数、或小于 -1
        // 20261018 ZJH 拒：点名「段.键」
        return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：%1.%2 要是不小于 -1 的整数（-1 = 不接）").arg(strSection, strKey));
    }
    *pLine = v.toInt();   // 20261018 ZJH 线号（-1 = 不接）
    return true;          // 20261018 ZJH 读成了
}

// 20261018 ZJH 一组线（号位 / 结果线）：数组、每个是不小于 0 的整数、最多 nMax 根；没写 = 空
bool readLines(const QJsonObject& sec, const QString& strSection, const QString& strKey, int nMax, QVector<int>* pOut, QString* pErr) {
    pOut->clear();   // 20261018 ZJH 缺省空
    const QJsonValue v = sec.value(strKey);   // 20261018 ZJH 原值
    if (v.isUndefined() || v.isNull()) return true;   // 20261018 ZJH 没写
    // 20261018 ZJH 写了但不是数组：拒
    if (!v.isArray()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：%1.%2 要是线号数组").arg(strSection, strKey));
    const QJsonArray arr = v.toArray();   // 20261018 ZJH 线号数组
    if (arr.size() > nMax) {   // 20261018 ZJH 根数超上限
        // 20261018 ZJH 拒：说上限与写了几根
        return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：%1.%2 最多 %3 根（写了 %4 根）").arg(strSection, strKey).arg(nMax).arg(arr.size()));
    }
    for (int i = 0; i < arr.size(); ++i) {   // 20261018 ZJH 逐个核
        const QJsonValue e = arr.at(i);   // 20261018 ZJH 第 i 个
        if (!e.isDouble() || e.toDouble() != static_cast<double>(e.toInt()) || e.toInt() < 0) {   // 20261018 ZJH 不是不小于 0 的整数
            // 20261018 ZJH 拒：点名「段.键[i]」
            return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：%1.%2[%3] 要是不小于 0 的整数").arg(strSection, strKey).arg(i));
        }
        pOut->append(e.toInt());   // 20261018 ZJH 收下
    }
    return true;   // 20261018 ZJH 读成了
}

// 20261018 ZJH 一组（信号名、线号）里线号不能重复（一根线只能分给一个信号，照 MERLIC）
bool checkUnique(const QVector<QPair<QString, int>>& vec, const QString& strSection, QString* pErr) {
    QHash<int, QString> hashSeen;   // 20261018 ZJH 线号 → 先占它的信号
    for (const auto& pr : vec) {    // 20261018 ZJH 逐个信号看
        if (pr.second < 0) continue;   // 20261018 ZJH 不接
        const auto it = hashSeen.constFind(pr.second);   // 20261018 ZJH 这根线先被谁占了
        if (it != hashSeen.constEnd()) {   // 20261018 ZJH 已被占：撞号
            // 20261018 ZJH 拒：点名线号与两个信号
            return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：%1 的 %2 号线同时分给了「%3」和「%4」").arg(strSection).arg(pr.second).arg(it.value(), pr.first));
        }
        hashSeen.insert(pr.second, pr.first);   // 20261018 ZJH 记下占用
    }
    return true;   // 20261018 ZJH 没有撞号
}

}   // namespace

// 20261018 ZJH 配置文件的位置（见头文件）
QString lineIoConfigPath() {
    return foundation::Paths::config() + QStringLiteral("/line_io.json");   // 20261018 ZJH <root>/config/line_io.json
}

// 20261018 ZJH 解析一段配置（见头文件）：坏了写原因返回假；不拦启用的事记进 lstWarnings
bool parseLineIoConfig(const QJsonObject& o, LineIoConfig* pOut, QString* pErr) {
    if (!pOut) return false;   // 20261018 ZJH 没给出参：调用方接错
    *pOut = LineIoConfig{};    // 20261018 ZJH 先回缺省（不启用）
    // 20261018 ZJH 顶层认不得的键：提醒
    warnUnknown(o, QString(), {QStringLiteral("enabled"), QStringLiteral("device"), QStringLiteral("pollMs"), QStringLiteral("debounceMs"),
                               QStringLiteral("readyLowMs"), QStringLiteral("inputs"), QStringLiteral("outputs")}, &pOut->lstWarnings);
    // 20261018 ZJH enabled：缺省不启用；不启用时其余键不看（留着也不报错，方便现场临时关掉）
    const QJsonValue vEnabled = o.value(QStringLiteral("enabled"));
    // 20261018 ZJH 写了别的键却没写 enabled（多半是忘了）：按不启用，提醒一句
    if (vEnabled.isUndefined() && !o.isEmpty()) pOut->lstWarnings << QStringLiteral("没写 enabled：按不启用处理");   // i18n: skip（日志）
    // 20261018 ZJH 写了但不是布尔：拒
    if (!vEnabled.isUndefined() && !vEnabled.isBool()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：enabled 要是 true / false"));
    pOut->bEnabled = vEnabled.toBool(false);   // 20261018 ZJH 没写 = 假
    if (!pOut->bEnabled) return true;          // 20261018 ZJH 不启用：其余键不看，算解析成了
    // 20261018 ZJH device：品牌 + 设备名（同方案 io.devices 的写法）
    const QJsonValue vDev = o.value(QStringLiteral("device"));
    // 20261018 ZJH 缺 device 段或不是对象：拒
    if (!vDev.isObject()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：缺 device（品牌与设备名）"));
    const QJsonObject dev = vDev.toObject();   // 20261018 ZJH device 段
    // 20261018 ZJH device 段认不得的键：提醒
    warnUnknown(dev, QStringLiteral("device"), {QStringLiteral("brand"), QStringLiteral("device")}, &pOut->lstWarnings);
    pOut->strBrand = dev.value(QStringLiteral("brand")).toString();     // 20261018 ZJH IO 插件品牌
    pOut->strDevice = dev.value(QStringLiteral("device")).toString();   // 20261018 ZJH 插件认的设备名
    // 20261018 ZJH 品牌必须写（按它找 IO 插件）
    if (pOut->strBrand.isEmpty()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：device.brand（IO 插件品牌）没写"));
    // 20261018 ZJH 设备名必须写（按它开设备）
    if (pOut->strDevice.isEmpty()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：device.device（设备名）没写"));
    // 20261018 ZJH 时间参数：钳到范围；类型不对用了缺省、被钳过的都说出来
    const auto readMs = [&o, pOut](const char* szKey, int nDefault, int nMin, int nMax) {
        const QString strKey = QString::fromLatin1(szKey);   // 20261018 ZJH 键名
        const QJsonValue v = o.value(strKey);                // 20261018 ZJH 原值
        if (v.isUndefined()) return nDefault;   // 20261018 ZJH 没写：缺省
        // 20261018 ZJH 写了但不是整数（Q13e 评审 A-M6：Qt 6 的 toInt 对小数、超出 int 的值回 0，原来静默当 0、告警还写成 0）
        if (!v.isDouble() || v.toDouble() != static_cast<double>(v.toInt())) {
            // 20261018 ZJH 提醒：用了缺省
            pOut->lstWarnings << QStringLiteral("%1 不是整数：用缺省 %2 ms").arg(strKey).arg(nDefault);   // i18n: skip（日志）
            return nDefault;   // 20261018 ZJH 用缺省（不拦启用）
        }
        const int nRaw = v.toInt();                          // 20261018 ZJH 写的值
        const int nClamped = std::clamp(nRaw, nMin, nMax);   // 20261018 ZJH 钳到范围
        // 20261018 ZJH 被钳过：提醒原值、范围与实际用的值
        if (nClamped != nRaw) pOut->lstWarnings << QStringLiteral("%1 = %2 超出 [%3, %4]：按 %5 ms").arg(strKey).arg(nRaw).arg(nMin).arg(nMax).arg(nClamped);   // i18n: skip（日志）
        return nClamped;   // 20261018 ZJH 钳过的值
    };
    pOut->opt.nPollMs = readMs("pollMs", 10, 2, 1000);            // 20261018 ZJH 轮询周期：缺省 10、[2, 1000]
    pOut->opt.nDebounceMs = readMs("debounceMs", 0, 0, 1000);     // 20261018 ZJH 去抖：缺省 0、[0, 1000]
    pOut->opt.nReadyLowMs = readMs("readyLowMs", 50, 0, 5000);    // 20261018 ZJH Ready 拉低期：缺省 50、[0, 5000]
    // 20261018 ZJH inputs：至少接一根
    const QJsonValue vIn = o.value(QStringLiteral("inputs"));
    // 20261018 ZJH 缺 inputs 段：拒
    if (!vIn.isObject()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：缺 inputs（输入线）"));
    const QJsonObject in = vIn.toObject();            // 20261018 ZJH inputs 段
    const QString strIn = QStringLiteral("inputs");   // 20261018 ZJH 段名（报错、提醒里用）
    // 20261018 ZJH inputs 段认不得的键：提醒
    warnUnknown(in, strIn, {QStringLiteral("startSingleJob"), QStringLiteral("prepareRecipe"), QStringLiteral("recipeBits"), QStringLiteral("reset"),
                            QStringLiteral("startContinuous"), QStringLiteral("stop")}, &pOut->lstWarnings);
    vision::LineIoMap& m = pOut->map;   // 20261018 ZJH 线号表（下面逐键填）
    if (!readLine(in, strIn, QStringLiteral("startSingleJob"), &m.nStartSingleJob, pErr)) return false;   // 20261018 ZJH 单次运行；坏了返回假（原因已写）
    if (!readLine(in, strIn, QStringLiteral("prepareRecipe"), &m.nPrepareRecipe, pErr)) return false;     // 20261018 ZJH 准备配方
    if (!readLines(in, strIn, QStringLiteral("recipeBits"), kMaxRecipeBits, &m.vecRecipeBits, pErr)) return false;   // 20261018 ZJH 配方号位（最多 8 根）
    if (!readLine(in, strIn, QStringLiteral("reset"), &m.nReset, pErr)) return false;                     // 20261018 ZJH 复位
    if (!readLine(in, strIn, QStringLiteral("startContinuous"), &m.nStartContinuous, pErr)) return false;   // 20261018 ZJH 启动连续运行
    if (!readLine(in, strIn, QStringLiteral("stop"), &m.nStop, pErr)) return false;                       // 20261018 ZJH 停止
    // 20261018 ZJH 五根命令输入一根都没接：控制线什么命令都收不到
    if (m.nStartSingleJob < 0 && m.nPrepareRecipe < 0 && m.nReset < 0 && m.nStartContinuous < 0 && m.nStop < 0) {
        // 20261018 ZJH 拒
        return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：inputs 一根命令输入都没接"));
    }
    // 20261018 ZJH 准备配方要号位；号位没有准备配方就没用
    if (m.nPrepareRecipe >= 0 && m.vecRecipeBits.isEmpty()) {   // 20261018 ZJH 接了准备配方却没有号位
        // 20261018 ZJH 拒：读不出配方号
        return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：接了 inputs.prepareRecipe 却没有 inputs.recipeBits（配方号位）"));
    }
    // 20261018 ZJH 有号位却没接准备配方：不拦，提醒一句
    if (m.nPrepareRecipe < 0 && !m.vecRecipeBits.isEmpty()) pOut->lstWarnings << QStringLiteral("接了 inputs.recipeBits 却没接 inputs.prepareRecipe：号位没用");   // i18n: skip（日志）
    // 20261018 ZJH outputs：Ready / Error 必配
    const QJsonValue vOut = o.value(QStringLiteral("outputs"));
    // 20261018 ZJH 缺 outputs 段：拒
    if (!vOut.isObject()) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：缺 outputs（输出线）"));
    const QJsonObject out = vOut.toObject();            // 20261018 ZJH outputs 段
    const QString strOut = QStringLiteral("outputs");   // 20261018 ZJH 段名（报错、提醒里用）
    // 20261018 ZJH outputs 段认不得的键：提醒
    warnUnknown(out, strOut, {QStringLiteral("ready"), QStringLiteral("error"), QStringLiteral("resultState"), QStringLiteral("ok"),
                              QStringLiteral("results"), QStringLiteral("busy"), QStringLiteral("running")}, &pOut->lstWarnings);
    if (!readLine(out, strOut, QStringLiteral("ready"), &m.nReady, pErr)) return false;                 // 20261018 ZJH Ready；坏了返回假
    if (!readLine(out, strOut, QStringLiteral("error"), &m.nError, pErr)) return false;                 // 20261018 ZJH Error
    if (!readLine(out, strOut, QStringLiteral("resultState"), &m.nResultState, pErr)) return false;     // 20261018 ZJH ResultState
    if (!readLine(out, strOut, QStringLiteral("ok"), &m.nOk, pErr)) return false;                       // 20261018 ZJH OK
    if (!readLines(out, strOut, QStringLiteral("results"), kMaxResultLines, &m.vecResults, pErr)) return false;   // 20261018 ZJH 结果线（最多 256 根）
    if (!readLine(out, strOut, QStringLiteral("busy"), &m.nBusy, pErr)) return false;                   // 20261018 ZJH 忙
    if (!readLine(out, strOut, QStringLiteral("running"), &m.nRunning, pErr)) return false;             // 20261018 ZJH 运行中
    // 20261018 ZJH Ready 没接：拒（PLC 靠它握手）
    if (m.nReady < 0) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：outputs.ready（Ready）必须接"));
    // 20261018 ZJH Error 没接：拒（没做成的命令只靠它让 PLC 知道）
    if (m.nError < 0) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：outputs.error（Error）必须接"));
    // 20261018 ZJH 一根线只能分给一个信号（输入、输出各自一套线号）
    QVector<QPair<QString, int>> vecIn = {{QStringLiteral("startSingleJob"), m.nStartSingleJob}, {QStringLiteral("prepareRecipe"), m.nPrepareRecipe},
                                          {QStringLiteral("reset"), m.nReset}, {QStringLiteral("startContinuous"), m.nStartContinuous},
                                          {QStringLiteral("stop"), m.nStop}};
    // 20261018 ZJH 号位逐根加进去（名字带下标，撞号时好找）
    for (int i = 0; i < m.vecRecipeBits.size(); ++i) vecIn.append({QStringLiteral("recipeBits[%1]").arg(i), m.vecRecipeBits[i]});
    if (!checkUnique(vecIn, strIn, pErr)) return false;   // 20261018 ZJH 输入线撞号：拒
    // 20261018 ZJH 输出线同理（输出另一套线号：与输入同号不算撞）
    QVector<QPair<QString, int>> vecOutLines = {{QStringLiteral("ready"), m.nReady}, {QStringLiteral("error"), m.nError},
                                                {QStringLiteral("resultState"), m.nResultState}, {QStringLiteral("ok"), m.nOk},
                                                {QStringLiteral("busy"), m.nBusy}, {QStringLiteral("running"), m.nRunning}};
    // 20261018 ZJH 结果线逐根加进去（名字带下标）
    for (int i = 0; i < m.vecResults.size(); ++i) vecOutLines.append({QStringLiteral("results[%1]").arg(i), m.vecResults[i]});
    if (!checkUnique(vecOutLines, strOut, pErr)) return false;   // 20261018 ZJH 输出线撞号：拒
    return true;   // 20261018 ZJH 配置合法
}

// 20261018 ZJH 读配置文件（见头文件）：文件不在 = 不启用、返回真；读不了 / 不是 JSON 对象 / 键不对返回假
bool loadLineIoConfig(const QString& strPath, LineIoConfig* pOut, QString* pErr) {
    if (!pOut) return false;   // 20261018 ZJH 没给出参：调用方接错
    *pOut = LineIoConfig{};    // 20261018 ZJH 先回缺省（不启用）
    QFile f(strPath);          // 20261018 ZJH 配置文件
    if (!f.exists()) return true;   // 20261018 ZJH 没有配置文件 = 不启用（今天的行为）
    // 20261018 ZJH 打不开：拒（带系统给的原因）
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置读不了：%1").arg(f.errorString()));
    QJsonParseError je;   // 20261018 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);   // 20261018 ZJH 整份读进来解析
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {   // 20261018 ZJH 不是合法 JSON，或顶层不是对象
        // 20261018 ZJH 拒：带解析器的原因
        return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置不是合法的 JSON 对象：%1").arg(je.errorString()));
    }
    return parseLineIoConfig(doc.object(), pOut, pErr);   // 20261018 ZJH 按键解析、校验
}

// 20261018 ZJH 构造：借运行时与 IO 插件宿主，建断线监视定时器（start 起来才开）
LineIoService::LineIoService(vision::LineRuntime* pRuntime, vision::IoPluginHost* pIoHost, QObject* pParent)
    : QObject(pParent), m_pRuntime(pRuntime), m_pIoHost(pIoHost) {   // 20261018 ZJH 父对象；运行时与插件宿主都是借用
    // 20261018 ZJH 断线监视（界面线程，500 ms 一拍；断开连续 3 s 才报）
    m_pLinkTimer = new QTimer(this);   // 20261018 ZJH 挂在本服务下（随本服务释放）
    m_pLinkTimer->setInterval(500);    // 20261018 ZJH 500 ms 一拍
    connect(m_pLinkTimer, &QTimer::timeout, this, &LineIoService::onLinkTick);   // 20261018 ZJH 每拍看一次通断
}

// 20261018 ZJH 析构 = stop
LineIoService::~LineIoService() {
    stop();   // 20261018 ZJH 轮询线程不能带着关掉的设备跑
}

// 20261018 ZJH 按配置起（见头文件）：函数表 → 开设备 → 核路数 → 建控制线 → 推状态、挂收件箱 → 起线程 → 置受 IO 控制
bool LineIoService::start(const LineIoConfig& cfg, QString* pErr) {
    if (!cfg.bEnabled) return true;   // 20261018 ZJH 不启用：什么都不做
    if (m_pControl) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制线已经在跑"));   // 20261018 ZJH 起过了：不重复起
    // 20261018 ZJH 没给运行时：命令无处可交，拒（组合根接线错，原因只进日志）
    if (!m_pRuntime) return fail(pErr, QStringLiteral("IO 控制线没接上产线运行时"));   // i18n: skip（组合根接线错）
    // 20261018 ZJH ① 函数表：用例给的优先，否则按品牌问插件宿主
    const QuartzIoVTable* pVt = m_pVtForTest;
    if (!pVt) {   // 20261018 ZJH 用例没给：走插件宿主
        // 20261018 ZJH 没有插件宿主：拒
        if (!m_pIoHost) return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制线（品牌 %1）需要 IO 插件，但没有加载 IO 插件宿主").arg(cfg.strBrand));
        pVt = m_pIoHost->vtableOf(cfg.strBrand);   // 20261018 ZJH 按品牌取函数表
        if (!pVt) {   // 20261018 ZJH 这个品牌的插件没加载
            // 20261018 ZJH 拒：列出已加载的品牌（现场好对照拼写）
            return fail(pErr, QCoreApplication::translate("LineIoService", "找不到品牌 %1 的 IO 插件（IO 控制线），已加载的品牌：%2")
                                  .arg(cfg.strBrand, m_pIoHost->brands().join(QStringLiteral(", "))));
        }
    }
    // 20261018 ZJH ② 自己开设备（常驻：停机、卸载、复位、重装、换型都不关）
    auto pDev = std::make_unique<vision::IoDevice>(pVt, QStringLiteral("line_io"));   // 20261018 ZJH 名字记成 line_io（日志里认得出是控制线那台）
    QString strErr;   // 20261018 ZJH 各步的原因
    if (!pDev->open(cfg.strDevice, &strErr)) return fail(pErr, strErr);   // 20261018 ZJH 打不开：拒（带插件的原因）
    // 20261018 ZJH ③ 线号对路数（插件报的输入 / 输出路数）
    const int nIn = pDev->inputCount();     // 20261018 ZJH 输入路数
    const int nOut = pDev->outputCount();   // 20261018 ZJH 输出路数
    const vision::LineIoMap& m = cfg.map;   // 20261018 ZJH 线号表
    // 20261018 ZJH 全部输入线（信号名、线号）
    QVector<QPair<QString, int>> vecIn = {{QStringLiteral("startSingleJob"), m.nStartSingleJob}, {QStringLiteral("prepareRecipe"), m.nPrepareRecipe},
                                          {QStringLiteral("reset"), m.nReset}, {QStringLiteral("startContinuous"), m.nStartContinuous}, {QStringLiteral("stop"), m.nStop}};
    // 20261018 ZJH 号位逐根加进去（名字带下标）
    for (int i = 0; i < m.vecRecipeBits.size(); ++i) vecIn.append({QStringLiteral("recipeBits[%1]").arg(i), m.vecRecipeBits[i]});
    for (const auto& pr : vecIn) {   // 20261018 ZJH 逐根核输入路数
        if (pr.second >= nIn) {      // 20261018 ZJH 超出路数（-1 = 不接，自然不超）
            // 20261018 ZJH 拒：点名信号、线号与路数
            return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：inputs.%1 = %2 超出设备的输入路数 %3").arg(pr.first).arg(pr.second).arg(nIn));
        }
    }
    // 20261018 ZJH 全部输出线（信号名、线号）
    QVector<QPair<QString, int>> vecOutLines = {{QStringLiteral("ready"), m.nReady}, {QStringLiteral("error"), m.nError}, {QStringLiteral("resultState"), m.nResultState},
                                                {QStringLiteral("ok"), m.nOk}, {QStringLiteral("busy"), m.nBusy}, {QStringLiteral("running"), m.nRunning}};
    // 20261018 ZJH 结果线逐根加进去（名字带下标）
    for (int i = 0; i < m.vecResults.size(); ++i) vecOutLines.append({QStringLiteral("results[%1]").arg(i), m.vecResults[i]});
    for (const auto& pr : vecOutLines) {   // 20261018 ZJH 逐根核输出路数
        if (pr.second >= nOut) {           // 20261018 ZJH 超出路数
            // 20261018 ZJH 拒：点名信号、线号与路数
            return fail(pErr, QCoreApplication::translate("LineIoService", "IO 控制配置：outputs.%1 = %2 超出设备的输出路数 %3").arg(pr.first).arg(pr.second).arg(nOut));
        }
    }
    // 20261018 ZJH ④ 控制线：命令投回界面线程交给运行时（来源 IO）。轮询线程上只投递、不碰运行时——投到本服务（界面线程的对象；
    // 轮询线程由 stop() 先收掉），到了界面线程再判运行时还在不在。本服务先没了：Qt 丢掉排着的调用（只在退出时发生）
    const quint64 nGen = ++m_nStartGen;   // 20261018 ZJH Q13e 评审 A-M2：这一次启动的代次
    auto fnExecute = [this, nGen](vision::LineCommand eCmd, const vision::LineArgs& args, vision::LineIoControl::DoneFn fnDone) {
        QMetaObject::invokeMethod(this, [this, nGen, eCmd, args, fnDone] {   // 20261018 ZJH 排队投回界面线程（轮询线程上不碰运行时）
            // 20261018 ZJH Q13e 评审 A-M2：停过 / 重起过——这条是上一代投的：回拒、不交运行时（不然停掉之后排着的命令照样执行）
            if (!m_pControl || nGen != m_nStartGen) {
                fnDone(vision::LineResult{false, vision::linecode::kBusy, QStringLiteral("IO 控制线已停")});   // i18n: skip（停了之后才到）
                return;          // 20261018 ZJH 不交运行时
            }
            if (!m_pRuntime) {   // 20261018 ZJH 运行时已经没了（退出途中）
                // 20261018 ZJH 回控制线一个「没做成」：Error 照常锁存
                fnDone(vision::LineResult{false, vision::linecode::kBusy, QStringLiteral("产线运行时已不在")});   // i18n: skip（退出途中）
                return;          // 20261018 ZJH 不交运行时
            }
            // 20261018 ZJH 以来源 IO 交给运行时（写入权限按 IO 判、审计记「IO」），做完回 fnDone
            m_pRuntime->submit(eCmd, vision::LineCaller{vision::LineSource::Io, QString()}, args, fnDone);
        }, Qt::QueuedConnection);   // 20261018 ZJH 排队调用：到本服务所在的界面线程再跑
    };
    auto pCtl = std::make_unique<vision::LineIoControl>(pDev.get(), cfg.map, cfg.opt, fnExecute);   // 20261018 ZJH 控制线借设备（设备比它先建后拆）
    // 20261018 ZJH 命令没做成：轮询线程上来，投回界面线程再发信号（组合根进报警台账）
    pCtl->setFailedFn([this](vision::LineCommand eCmd, const QString& strWhy) {
        // 20261018 ZJH 报警正文：哪条命令、为什么
        const QString strMsg = QCoreApplication::translate("LineIoService", "IO 控制线的「%1」没做成：%2").arg(vision::lineCommandName(eCmd), strWhy);
        QMetaObject::invokeMethod(this, [this, strMsg] { emit commandFailed(strMsg); }, Qt::QueuedConnection);   // 20261018 ZJH 投回界面线程发信号
    });
    m_pDevice = std::move(pDev);    // 20261018 ZJH 设备归本服务（常驻）
    m_pControl = std::move(pCtl);   // 20261018 ZJH 控制线归本服务
    m_cfg = cfg;                    // 20261018 ZJH 记下配置（核冲突用）
    pushStatus();   // 20261018 ZJH 第一拍就按此刻的状态写
    if (m_pHub) m_pHub->addInbox(m_pControl->resultInbox());   // 20261018 ZJH 结果收件箱挂到汇集器（共享所有权：控制线先没了，晚到的结果只进箱子）
    connect(m_pRuntime, &vision::LineRuntime::stateChanged, this, &LineIoService::pushStatus);   // 20261018 ZJH 状态变了推一次
    if (!m_pControl->start(&strErr)) {   // 20261018 ZJH 轮询线程起不来
        stop();                      // 20261018 ZJH 拆掉已建的（连接、控制线、设备）
        return fail(pErr, strErr);   // 20261018 ZJH 拒（带原因）
    }
    m_pRuntime->setRemoteControlled(vision::LineSource::Io, true);   // 20261018 ZJH 设计 R4：受 IO 控制那一份（界面启停换型要先接管）
    m_downClock.invalidate();   // 20261018 ZJH 当通着算
    m_bLostReported = false;    // 20261018 ZJH 还没报过断线
    m_pLinkTimer->start();      // 20261018 ZJH 断线监视
    // 20261018 ZJH 一句话：品牌 / 设备、输入输出路数（界面 tooltip）
    m_strSummary = QCoreApplication::translate("LineIoService", "IO 控制线：%1 / %2（%3 入 %4 出）").arg(cfg.strBrand, cfg.strDevice).arg(nIn).arg(nOut);
    // 20261018 ZJH 日志记下钳过的时间参数
    QZ_LOGI("IO控制线", QStringLiteral("IO 控制线已起：%1，轮询 %2 ms、去抖 %3 ms、Ready 拉低 %4 ms")
                           .arg(m_strSummary).arg(m_pControl->options().nPollMs).arg(m_pControl->options().nDebounceMs).arg(m_pControl->options().nReadyLowMs));
    return true;   // 20261018 ZJH 起来了
}

// 20261018 ZJH 停（见头文件）：先断状态推送与断线监视，再停控制线、关设备，最后撤受 IO 控制那一份
void LineIoService::stop() {
    if (m_pRuntime) disconnect(m_pRuntime, nullptr, this, nullptr);   // 20261018 ZJH 不再推状态
    if (m_pLinkTimer) m_pLinkTimer->stop();                           // 20261018 ZJH 不再监视断线
    const bool bWasActive = m_pControl != nullptr;   // 20261018 ZJH 停之前在不在跑（决定撤不撤受控、记不记日志）
    if (m_pControl) {   // 20261018 ZJH 有控制线
        m_pControl->stop();   // 20261018 ZJH 全部输出写 0、停线程（借着设备：先拆它）
        m_pControl.reset();   // 20261018 ZJH 拆控制线
    }
    if (m_pDevice) {   // 20261018 ZJH 有设备
        m_pDevice->close();   // 20261018 ZJH 关设备
        m_pDevice.reset();    // 20261018 ZJH 毁插件句柄
    }
    // 20261018 ZJH 设计 R4：只撤 IO 那一份（产线控制块还在就照旧受控、接管照旧）
    if (bWasActive && m_pRuntime) m_pRuntime->setRemoteControlled(vision::LineSource::Io, false);
    if (bWasActive) QZ_LOGI("IO控制线", QStringLiteral("IO 控制线已停"));   // 20261018 ZJH 真停了才记
}

// 20261018 ZJH 最近一拍读写成没成
bool LineIoService::linkOk() const {
    return m_pControl && m_pControl->linkOk();   // 20261018 ZJH 没起 = 不通
}

// 20261018 ZJH 最近一次读写失败的原文
QString LineIoService::linkError() const {
    return m_pControl ? m_pControl->linkError() : QString();   // 20261018 ZJH 没起 = 空
}

// 20261018 ZJH 运行时此刻的状态折成控制线要的几位、推过去（起来时与 stateChanged 时调）
void LineIoService::pushStatus() {
    if (!m_pControl || !m_pRuntime) return;   // 20261018 ZJH 没起 / 运行时没了：不推
    // 20261018 ZJH Q13e 评审 B-I6：换算挪到纯函数 lineIoStatusOf（用例逐个状态核）；A-M5：带上运行中的作业号
    const vision::LineIoStatus st = vision::lineIoStatusOf(m_pRuntime->state(), m_pRuntime->statusBits(), m_pRuntime->takenOver(), m_pRuntime->runningJobId());
    m_pControl->setStatus(st);   // 20261018 ZJH 推给控制线（轮询线程下一拍按它写线）
}

// 20261018 ZJH 核方案 io 段与控制线是不是同一台设备（见头文件）
bool LineIoService::checkIoConflict(const QJsonObject& solutionIo, QString* pErr) const {
    if (!m_pControl) return true;   // 20261018 ZJH 没启用：不核
    const QJsonObject devs = solutionIo.value(QStringLiteral("devices")).toObject();   // 20261018 ZJH 方案的 IO 设备（名字 → 品牌、设备名）
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {   // 20261018 ZJH 逐台看
        const QJsonObject d = it.value().toObject();   // 20261018 ZJH 这一台的品牌、设备名
        // 20261018 ZJH 品牌按插件宿主的口径比（区分大小写）；设备名不分大小写（宁可多拦）
        if (d.value(QStringLiteral("brand")).toString() != m_cfg.strBrand) continue;
        if (d.value(QStringLiteral("device")).toString().compare(m_cfg.strDevice, Qt::CaseInsensitive) != 0) continue;   // 20261018 ZJH 设备名不同：不是同一台
        // 20261018 ZJH 同一台：拒并点名方案里的设备名与那张卡
        return fail(pErr, QCoreApplication::translate("LineIoService", "方案的 IO 设备「%1」与 IO 控制线是同一台（%2 / %3）：一张卡只能给一边用——方案里换一台，或改 line_io.json")
                              .arg(it.key(), m_cfg.strBrand, m_cfg.strDevice));
    }
    return true;   // 20261018 ZJH 没有冲突
}

// 20261018 ZJH 只给用例：换门槛、停掉定时器（用例手动走拍，免得定时器插一拍进来）
void LineIoService::setLinkLostMsForTest(int nMs) {
    m_nLinkLostMs = nMs;   // 20261018 ZJH 新门槛
    if (m_pLinkTimer) m_pLinkTimer->stop();   // 20261018 ZJH 定时器不再走拍
}

// 20261018 ZJH 断线监视一拍：通着清计时（报过断线就报恢复）；断着连续 3 s 报一次
void LineIoService::onLinkTick() {
    if (!m_pControl) return;   // 20261018 ZJH 没起：不看
    if (m_pControl->linkOk()) {   // 20261018 ZJH 最近一拍读写成了
        m_downClock.invalidate();   // 20261018 ZJH 通着
        if (m_bLostReported) {      // 20261018 ZJH 之前报过断线
            m_bLostReported = false;   // 20261018 ZJH 清掉，下次断了再报
            QZ_LOGI("IO控制线", QStringLiteral("IO 控制线读写恢复"));   // 20261018 ZJH 日志记恢复
            emit linkRestored();       // 20261018 ZJH 通知组合根
        }
        return;   // 20261018 ZJH 通着到此为止
    }
    if (!m_downClock.isValid()) m_downClock.start();   // 20261018 ZJH 开始断
    if (!m_bLostReported && m_downClock.elapsed() >= m_nLinkLostMs) {   // 20261018 ZJH 还没报过、已断够 3 s（用例可改门槛）
        m_bLostReported = true;   // 20261018 ZJH 只报一次（恢复前不再报）
        emit linkLost(m_pControl->linkError());   // 20261018 ZJH 带最近一次读写失败的原文
    }
}

}   // namespace quartz::app
