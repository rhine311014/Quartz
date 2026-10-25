// 20261020 ZJH Q15b-P1 设备窗口「通讯」页的钩子（见头文件）
// 20261020 ZJH Q15b 评审 A-I1 / B-I5：写类一律按宿主**实际**改没改决定存盘与审计——宿主已经改了（运行中的再起不来、存盘没成）也照样审计、照样存，
// 返回值说「宿主拒了」（假、没改）还是「已生效」（真；有问题写进原因，页面按「已生效，但…」说）
#include "DeviceCommHooks.h"
#include "Audit.h"                // 20261020 ZJH 写类记审计（中文）
#include "CommPageModel.h"        // 20261020 ZJH 改动摘要（密码打码）、缺省访问等级
#include "CommPluginHost.h"       // 20261020 ZJH 通讯插件宿主
#include "LineControlService.h"   // 20261020 ZJH 产线控制块的配置文件位置
#include "LineIoService.h"        // 20261020 ZJH IO 控制线的配置文件位置

#include <QCoreApplication>   // 20261020 ZJH 界面文字（translate）

namespace quartz::app {

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 宿主的参数类型 → 界面侧
ui::CommUiParamType uiTypeOf(CommParamType e) {
    switch (e) {
        case CommParamType::Int:      return ui::CommUiParamType::Int;
        case CommParamType::Real:     return ui::CommUiParamType::Real;
        case CommParamType::Bool:     return ui::CommUiParamType::Bool;
        case CommParamType::Text:     return ui::CommUiParamType::Text;
        case CommParamType::Password: return ui::CommUiParamType::Password;
        case CommParamType::Enum:     return ui::CommUiParamType::Enum;
    }
    return ui::CommUiParamType::Text;   // 20261020 ZJH 兜底
}

// 20261020 ZJH 参数声明 → 界面侧
QVector<ui::CommUiParamSpec> uiSpecsOf(const QVector<CommParamSpec>& vec) {
    QVector<ui::CommUiParamSpec> out;   // 20261020 ZJH 结果
    for (const CommParamSpec& s : vec) {
        ui::CommUiParamSpec u;   // 20261020 ZJH 一项
        u.strKey = s.strKey;
        u.strTitle = s.strTitle;
        u.strCategory = s.strCategory;
        u.eType = uiTypeOf(s.eType);
        u.defVal = s.defVal;
        u.bHasMin = s.bHasMin;
        u.bHasMax = s.bHasMax;
        u.dMin = s.dMin;
        u.dMax = s.dMax;
        u.dStep = s.dStep;
        for (const CommParamItem& it : s.vecItems) u.vecItems.push_back(ui::CommUiItem{it.value, it.strTitle});   // 20261020 ZJH 枚举选项
        u.strSuffix = s.strSuffix;
        u.strHint = s.strHint;
        u.strWidget = s.strWidget;   // 20261020 ZJH Q15f 评审 B-I3：控件提示
        out.push_back(u);
    }
    return out;
}

// 20261020 ZJH 宿主的实例 → 界面侧
ui::CommUiInstance uiInstanceOf(const CommInstanceInfo& i) {
    ui::CommUiInstance u;   // 20261020 ZJH 结果
    u.nId = i.cfg.nId;
    u.strPlugin = i.cfg.strPlugin;
    u.strName = i.cfg.strName;
    u.bEnabled = i.cfg.bEnabled;
    u.nAccess = i.cfg.nAccess;
    u.strLogLevel = i.cfg.strLogLevel;
    u.objParams = i.cfg.objParams;
    u.eState = i.eState == CommInstanceState::Running ? ui::CommUiState::Running
             : (i.eState == CommInstanceState::Failed ? ui::CommUiState::Failed : ui::CommUiState::Stopped);
    u.strError = i.strError;
    u.nGranted = i.nGranted;
    u.nQueued = i.nQueued;
    u.nDropped = i.nDropped;
    u.bPluginMissing = i.bPluginMissing;
    u.bPoisoned = i.bPoisoned;
    return u;
}

// 20261020 ZJH 界面侧的实例 → 宿主的配置（只取配置那几项）
CommInstanceConfig cfgOf(const ui::CommUiInstance& u) {
    CommInstanceConfig c;   // 20261020 ZJH 结果
    c.nId = u.nId;
    c.strPlugin = u.strPlugin;
    c.strName = u.strName;
    c.bEnabled = u.bEnabled;
    c.nAccess = u.nAccess;
    c.strLogLevel = u.strLogLevel;
    c.objParams = u.objParams;
    return c;
}

// 20261020 ZJH 两份配置一不一样（名字、访问等级、日志级别、参数；开机启动不算）
bool sameCfg(const CommInstanceConfig& a, const CommInstanceConfig& b) {
    return a.strName == b.strName && a.nAccess == b.nAccess && a.strLogLevel == b.strLogLevel && a.objParams == b.objParams;
}

// 20261020 ZJH 按编号找宿主里的实例（没有 = 假）
bool findInfo(CommPluginHost* pHost, int nId, CommInstanceInfo* pOut) {
    for (const CommInstanceInfo& i : pHost->instances()) {
        if (i.cfg.nId == nId) {
            *pOut = i;     // 20261020 ZJH 找到
            return true;
        }
    }
    return false;   // 20261020 ZJH 没有
}

// 20261020 ZJH 存盘；失败返回原因（成了 = 空）
QString save(CommPluginHost* pHost) {
    QString strErr;   // 20261020 ZJH 宿主给的原因
    if (pHost->saveConfig(&strErr)) return QString();   // 20261020 ZJH 写成了
    return QCoreApplication::translate("quartz::app::DeviceCommHooks", "存盘没成：%1").arg(strErr);
}

// 20261020 ZJH 实例的审计称呼：「名字（插件 #编号）」
QString auditName(const CommInstanceConfig& c) {
    return QStringLiteral("%1（%2 #%3）").arg(c.strName, c.strPlugin).arg(c.nId);   // i18n: skip（审计）
}

// 20261020 ZJH 把两段原因接起来（空的不要）
QString joinWhy(const QString& a, const QString& b) {
    if (a.isEmpty()) return b;
    if (b.isEmpty()) return a;
    return a + QStringLiteral("；") + b;   // i18n: skip（原因的分隔）
}

}   // namespace

void installCommHooks(ui::CommHooks* pHooks, CommPluginHost* pHost, std::function<ui::LineControlInfo()> fnLineInfo, const QString& strPluginDir) {
    if (!pHooks || !pHost) return;   // 20261020 ZJH 没有宿主：钩子都留空（页面如实说做不了）
    // 20261020 ZJH 插件清单
    pHooks->fnPlugins = [pHost] {
        QVector<ui::CommUiPlugin> vec;   // 20261020 ZJH 结果
        for (const CommPluginRecord& r : pHost->plugins()) {
            vec.push_back(ui::CommUiPlugin{r.strName, r.strVersion, r.strDescription, r.strFile, r.nCapabilities, r.bLoaded, r.strReason});
        }
        return vec;
    };
    // 20261020 ZJH 刷新：再扫插件目录（同文件不加载两次）
    pHooks->fnRescan = [pHost, strPluginDir] {
        if (!strPluginDir.isEmpty()) pHost->loadAll(strPluginDir);
    };
    // 20261020 ZJH 实例
    pHooks->fnInstances = [pHost] {
        QVector<ui::CommUiInstance> vec;   // 20261020 ZJH 结果
        for (const CommInstanceInfo& i : pHost->instances()) vec.push_back(uiInstanceOf(i));
        return vec;
    };
    // 20261020 ZJH 参数声明
    pHooks->fnParamSpecs = [pHost](const QString& strPlugin) { return uiSpecsOf(pHost->paramSpecsOf(strPlugin)); };
    // 20261020 ZJH 校验（不起）
    pHooks->fnValidate = [pHost](const ui::CommUiInstance& inst) {
        ui::CommUiValidation out;   // 20261020 ZJH 结果
        QStringList lstTidy;        // 20261020 ZJH 宿主收拾时的提醒
        const CommValidation v = pHost->validateInstance(cfgOf(inst), &lstTidy);
        for (const CommValidateMessage& m : v.vecMessages) out.vecMessages.push_back(ui::CommUiMessage{m.strLevel, m.strText});
        out.mapFields = v.mapFields;
        out.lstDisabled = v.lstDisabled;
        out.lstTidyWarnings = lstTidy;
        return out;
    };
    // 20261020 ZJH 添加（R5）
    pHooks->fnAdd = [pHost](const QString& strPlugin, QString* pErr) {
        quint32 nCaps = 0;     // 20261020 ZJH 插件能做什么
        bool bLoaded = false;  // 20261020 ZJH 插件加载了没有（宿主本身不核：实例可以先于插件存在）
        for (const CommPluginRecord& r : pHost->plugins()) {
            if (r.bLoaded && r.strName == strPlugin) {
                nCaps = r.nCapabilities;
                bLoaded = true;
            }
        }
        // 20261020 ZJH 没加载的插件不让加（参数不知道怎么声明）
        if (!bLoaded) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "插件「%1」没加载").arg(strPlugin);
            return 0;
        }
        bool bCrashed = false;   // 20261020 ZJH 取声明时插件崩没崩
        const QVector<CommParamSpec> specs = pHost->paramSpecsOf(strPlugin, nullptr, &bCrashed);
        // 20261020 ZJH 声明都取不出来：不加（参数没法取缺省）
        if (bCrashed) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "取参数声明时插件异常");
            return 0;
        }
        CommInstanceConfig c;   // 20261020 ZJH 新实例（编号 0 = 自动、名字空 = 「插件 编号」）
        c.strPlugin = strPlugin;
        c.bEnabled = false;                                     // 20261020 ZJH 加了不起（「启动」才记开机启动）
        c.nAccess = ui::commDefaultAccess(nCaps);               // 20261020 ZJH 缺省监视（取舍 B-f）
        c.strLogLevel = QStringLiteral("info");
        c.objParams = tidyCommParams(specs, QJsonObject(), nullptr);   // 20261020 ZJH 参数取声明的缺省
        const int nId = pHost->addInstance(c, pErr);            // 20261020 ZJH 宿主收下
        if (nId <= 0) return 0;                                  // 20261020 ZJH 拒了（原因已写）
        CommInstanceInfo info;   // 20261020 ZJH 宿主补好名字之后的样子
        if (findInfo(pHost, nId, &info)) foundation::Audit::record(QStringLiteral("通讯实例添加"), QString(), auditName(info.cfg));   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);   // 20261020 ZJH 存盘（没成：已加上，编号照回、原因交给页面）
        if (pErr) *pErr = strSaveErr;
        return nId;
    };
    // 20261020 ZJH 改（R10：加载了的插件存收拾过的参数；没加载的原样保留）
    pHooks->fnUpdate = [pHost](const ui::CommUiInstance& inst, QString* pErr) {
        CommInstanceInfo old;   // 20261020 ZJH 改之前
        if (!findInfo(pHost, inst.nId, &old)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(inst.nId);
            return false;
        }
        CommInstanceConfig c = cfgOf(inst);   // 20261020 ZJH 新配置
        c.bEnabled = old.cfg.bEnabled;          // 20261020 ZJH 开机启动只由启停改（取舍 B-d）
        bool bCrashed = false;                  // 20261020 ZJH 取声明时插件崩没崩
        QStringList lstSpecWarn;                // 20261020 ZJH 声明写坏的提醒
        const QVector<CommParamSpec> specs = pHost->paramSpecsOf(c.strPlugin, &lstSpecWarn, &bCrashed);   // 20261020 ZJH 声明
        // 20261020 ZJH Q15b 评审 A-I3：声明崩了：不改（收拾会把参数清空）
        if (bCrashed) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "取参数声明时插件异常：没改");
            return false;
        }
        // 20261020 ZJH 插件没加载、或声明整份读不出（有提醒却一项没有）：参数不动，只改名字 / 等级 / 级别
        if (old.bPluginMissing || (specs.isEmpty() && !lstSpecWarn.isEmpty())) c.objParams = old.cfg.objParams;
        else c.objParams = tidyCommParams(specs, c.objParams, nullptr);   // 20261020 ZJH 存收拾过的那一份
        QString strHostErr;   // 20261020 ZJH 宿主的原因（拒了 / 再起不来）
        const bool bHostOk = pHost->updateInstance(c, &strHostErr);
        CommInstanceInfo now;   // 20261020 ZJH 宿主实际的样子
        const bool bHave = findInfo(pHost, inst.nId, &now);
        // 20261020 ZJH 宿主一点没改（拒了）：不存、不审计
        if (!bHave || sameCfg(now.cfg, old.cfg)) {
            if (pErr) *pErr = strHostErr;
            return bHostOk;
        }
        // 20261020 ZJH 宿主改了（含运行中的再起不来）：审计按实际的样子记、存盘
        const QString strSettings = ui::commSettingsDiff(uiInstanceOf(old), uiInstanceOf(now));
        if (!strSettings.isEmpty()) foundation::Audit::record(QStringLiteral("通讯实例改设置"), auditName(old.cfg), strSettings);   // i18n: skip（审计）
        const QString strParams = ui::commParamsDiff(uiSpecsOf(specs), old.cfg.objParams, now.cfg.objParams);
        if (!strParams.isEmpty()) foundation::Audit::record(QStringLiteral("通讯实例改参数"), auditName(now.cfg), strParams);   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);
        // 20261020 ZJH 已生效：有问题（再起不来、存盘没成）写进原因，返回真
        if (pErr) *pErr = joinWhy(bHostOk ? QString() : QCoreApplication::translate("quartz::app::DeviceCommHooks", "已改，但按新参数起不来：%1").arg(strHostErr), strSaveErr);
        return true;
    };
    // 20261020 ZJH 删
    pHooks->fnRemove = [pHost](int nId, QString* pErr) {
        CommInstanceInfo old;   // 20261020 ZJH 删之前（审计用）
        const bool bHad = findInfo(pHost, nId, &old);
        if (!pHost->removeInstance(nId, pErr)) return false;   // 20261020 ZJH 宿主拒了：没删
        if (bHad) foundation::Audit::record(QStringLiteral("通讯实例删除"), auditName(old.cfg), QString());   // i18n: skip（审计）
        if (pErr) *pErr = save(pHost);   // 20261020 ZJH 已删；存盘没成写进原因
        return true;
    };
    // 20261025 ZJH P2-b3b 撤销用：按原编号、原配置（含开机启动）加回（撤销删除 / 重做添加）；不起（原来在跑的由调用方再起）
    pHooks->fnRestore = [pHost](const ui::CommUiInstance& inst, QString* pErr) {
        if (inst.nId <= 0) {   // 20261025 ZJH 没编号：认不出是哪一个
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号：加不回来");
            return false;
        }
        const CommInstanceConfig c = cfgOf(inst);   // 20261025 ZJH 编号、插件、名字、开机启动、等级、级别、参数照原样
        if (pHost->addInstance(c, pErr) <= 0) return false;   // 20261025 ZJH 宿主拒了（编号占着、重名……原因已写）
        CommInstanceInfo info;   // 20261025 ZJH 宿主收下之后的样子
        if (findInfo(pHost, inst.nId, &info)) foundation::Audit::record(QStringLiteral("通讯实例恢复"), QString(), auditName(info.cfg));   // i18n: skip（审计）
        if (pErr) *pErr = save(pHost);   // 20261025 ZJH 已加回；存盘没成写进原因
        return true;
    };
    // 20261020 ZJH 启动 = 起 + 记开机启动（取舍 B-d：起不来也记，多半是对端暂时不在）
    pHooks->fnStart = [pHost](int nId, QString* pErr) {
        CommInstanceInfo info;   // 20261020 ZJH 此刻
        if (!findInfo(pHost, nId, &info)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(nId);
            return false;
        }
        pHost->setInstanceEnabled(nId, true);   // 20261020 ZJH 先记开机启动（只改这一项、不停不起）
        QString strErr;   // 20261020 ZJH 起不来的原因
        const bool bOk = pHost->startInstance(nId, &strErr);
        foundation::Audit::record(QStringLiteral("通讯实例启动"), auditName(info.cfg), bOk ? QStringLiteral("运行中") : QStringLiteral("起不来：%1").arg(strErr));   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);   // 20261020 ZJH 开机启动落盘
        // 20261020 ZJH 起不来：假 + 原因；起来了：真，存盘没成写进原因（页面说「已启动，但…」）
        if (pErr) *pErr = bOk ? strSaveErr : joinWhy(strErr, strSaveErr);
        return bOk;
    };
    // 20261020 ZJH 停止 = 停 + 记开机不起（没在跑的也行：清开机启动，评审 A-I4 / B-I1）
    pHooks->fnStop = [pHost](int nId, QString* pErr) {
        CommInstanceInfo info;   // 20261020 ZJH 此刻
        if (!findInfo(pHost, nId, &info)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(nId);
            return false;
        }
        pHost->stopInstance(nId);                   // 20261020 ZJH 停（没在跑什么都不做）
        pHost->setInstanceEnabled(nId, false);      // 20261020 ZJH 记开机不起
        CommInstanceInfo now;   // 20261020 ZJH 停完的样子（停的时候插件崩了 = 出错、拉黑）
        const bool bHave = findInfo(pHost, nId, &now);
        const bool bCrashed = bHave && now.eState == CommInstanceState::Failed && now.bPoisoned && !info.bPoisoned;
        foundation::Audit::record(QStringLiteral("通讯实例停止"), auditName(info.cfg),
                                  bCrashed ? QStringLiteral("插件异常：%1").arg(now.strError) : QStringLiteral("停着，开机不起"));   // i18n: skip（审计）
        if (pErr) *pErr = joinWhy(bCrashed ? now.strError : QString(), save(pHost));   // 20261020 ZJH 停时崩了 / 存盘没成写进原因
        return true;
    };
    // 20261020 ZJH 实例日志
    pHooks->fnLog = [pHost](int nId) { return pHost->instanceLog(nId); };
    // 20261020 ZJH Q15b 评审 B-I4：配置文件读坏过——第一次存盘前会把原文件备份成 .bad（界面要说）
    pHooks->fnConfigNote = [pHost] {
        const QString strProblem = pHost->configProblem();
        if (strProblem.isEmpty()) return QString();
        return QCoreApplication::translate("quartz::app::DeviceCommHooks", "通讯插件配置 %1 读坏了（%2）：下一次改动存盘前会把原文件备份成 .bad").arg(pHost->configPath(), strProblem);
    };
    // 20261020 ZJH 内置条目（产线控制块、IO 控制线）
    if (fnLineInfo) {
        pHooks->fnBuiltins = [fnLineInfo] {
            const ui::LineControlInfo li = fnLineInfo();   // 20261020 ZJH 此刻
            QVector<ui::CommUiBuiltin> vec;   // 20261020 ZJH 两条
            ui::CommUiBuiltin ctl;   // 20261020 ZJH 产线控制块
            ctl.strTitle = QCoreApplication::translate("quartz::app::DeviceCommHooks", "产线控制块");
            ctl.bEnabled = !li.strSummary.isEmpty();
            ctl.bLinkOk = li.bLinkOk;
            ctl.strSummary = li.strSummary;
            ctl.strProblem = ctl.bEnabled ? li.strLinkError : li.strProblem;
            ctl.strConfigPath = lineControlConfigPath();
            vec.push_back(ctl);
            ui::CommUiBuiltin io;    // 20261020 ZJH IO 控制线
            io.strTitle = QCoreApplication::translate("quartz::app::DeviceCommHooks", "IO 控制线");
            io.bEnabled = !li.strIoSummary.isEmpty();
            io.bLinkOk = li.bIoLinkOk;
            io.strSummary = li.strIoSummary;
            io.strProblem = io.bEnabled ? li.strIoLinkError : li.strIoProblem;
            io.strConfigPath = lineIoConfigPath();
            vec.push_back(io);
            return vec;
        };
    }
}

}   // namespace quartz::app
