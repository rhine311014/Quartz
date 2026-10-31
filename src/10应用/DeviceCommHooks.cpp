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
    // 20261031 ZJH 按宿主的类型逐个对上界面侧同名类型
    switch (e) {
        case CommParamType::Int:      return ui::CommUiParamType::Int;  // 20261031 ZJH 整数
        case CommParamType::Real:     return ui::CommUiParamType::Real;  // 20261031 ZJH 实数
        case CommParamType::Bool:     return ui::CommUiParamType::Bool;  // 20261031 ZJH 开关
        case CommParamType::Text:     return ui::CommUiParamType::Text;  // 20261031 ZJH 文本
        case CommParamType::Password: return ui::CommUiParamType::Password;  // 20261031 ZJH 密码，界面打码显示
        case CommParamType::Enum:     return ui::CommUiParamType::Enum;      // 20261031 ZJH 下拉枚举
    }
    return ui::CommUiParamType::Text;   // 20261020 ZJH 兜底
}

// 20261020 ZJH 参数声明 → 界面侧
QVector<ui::CommUiParamSpec> uiSpecsOf(const QVector<CommParamSpec>& vec) {
    QVector<ui::CommUiParamSpec> out;   // 20261020 ZJH 结果
    // 20261031 ZJH 逐项把宿主声明的字段搬到界面侧
    for (const CommParamSpec& s : vec) {
        ui::CommUiParamSpec u;   // 20261020 ZJH 一项
        u.strKey = s.strKey;     // 20261031 ZJH 参数键，存进配置用
        u.strTitle = s.strTitle;  // 20261031 ZJH 显示名
        u.strCategory = s.strCategory;  // 20261031 ZJH 分组名
        u.eType = uiTypeOf(s.eType);    // 20261031 ZJH 类型换成界面侧的
        u.defVal = s.defVal;            // 20261031 ZJH 缺省值
        u.bHasMin = s.bHasMin;          // 20261031 ZJH 有没有下限
        u.bHasMax = s.bHasMax;          // 20261031 ZJH 有没有上限
        u.dMin = s.dMin;                // 20261031 ZJH 下限
        u.dMax = s.dMax;                // 20261031 ZJH 上限
        u.dStep = s.dStep;              // 20261031 ZJH 步长
        for (const CommParamItem& it : s.vecItems) u.vecItems.push_back(ui::CommUiItem{it.value, it.strTitle});   // 20261020 ZJH 枚举选项
        u.strSuffix = s.strSuffix;   // 20261031 ZJH 单位后缀
        u.strHint = s.strHint;       // 20261031 ZJH 悬停提示
        u.strWidget = s.strWidget;   // 20261020 ZJH Q15f 评审 B-I3：控件提示
        out.push_back(u);            // 20261031 ZJH 收下这一项
    }
    return out;                      // 20261031 ZJH 界面侧的整份声明
}

// 20261020 ZJH 宿主的实例 → 界面侧
ui::CommUiInstance uiInstanceOf(const CommInstanceInfo& i) {
    ui::CommUiInstance u;   // 20261020 ZJH 结果
    u.nId = i.cfg.nId;      // 20261031 ZJH 实例编号
    u.strPlugin = i.cfg.strPlugin;  // 20261031 ZJH 用的哪个插件
    u.strName = i.cfg.strName;      // 20261031 ZJH 实例名
    u.bEnabled = i.cfg.bEnabled;    // 20261031 ZJH 开机启动
    u.nAccess = i.cfg.nAccess;      // 20261031 ZJH 访问等级
    u.strLogLevel = i.cfg.strLogLevel;  // 20261031 ZJH 实例日志级别
    u.objParams = i.cfg.objParams;      // 20261031 ZJH 插件参数原样搬
    // 20261031 ZJH 运行状态：在跑、出错，其余都算停着
    u.eState = i.eState == CommInstanceState::Running ? ui::CommUiState::Running
             : (i.eState == CommInstanceState::Failed ? ui::CommUiState::Failed : ui::CommUiState::Stopped);
    u.strError = i.strError;            // 20261031 ZJH 出错原因
    u.nGranted = i.nGranted;            // 20261031 ZJH 实际授予的访问等级，运行中有效
    u.nQueued = i.nQueued;              // 20261031 ZJH 在排的事件个数
    u.nDropped = i.nDropped;            // 20261031 ZJH 本次运行累计丢掉的事件数
    u.bPluginMissing = i.bPluginMissing;  // 20261031 ZJH 插件文件没加载上
    u.bPoisoned = i.bPoisoned;            // 20261031 ZJH 插件崩过被拉黑
    return u;  // 20261031 ZJH 界面侧的实例
}

// 20261020 ZJH 界面侧的实例 → 宿主的配置（只取配置那几项）
CommInstanceConfig cfgOf(const ui::CommUiInstance& u) {
    CommInstanceConfig c;   // 20261020 ZJH 结果
    c.nId = u.nId;          // 20261031 ZJH 编号
    c.strPlugin = u.strPlugin;  // 20261031 ZJH 插件名
    c.strName = u.strName;      // 20261031 ZJH 实例名
    c.bEnabled = u.bEnabled;    // 20261031 ZJH 开机启动
    c.nAccess = u.nAccess;      // 20261031 ZJH 访问等级
    c.strLogLevel = u.strLogLevel;  // 20261031 ZJH 日志级别
    c.objParams = u.objParams;      // 20261031 ZJH 插件参数
    return c;                       // 20261031 ZJH 宿主侧的配置
}

// 20261020 ZJH 两份配置一不一样（名字、访问等级、日志级别、参数；开机启动不算）
bool sameCfg(const CommInstanceConfig& a, const CommInstanceConfig& b) {
    return a.strName == b.strName && a.nAccess == b.nAccess && a.strLogLevel == b.strLogLevel && a.objParams == b.objParams;  // 20261031 ZJH 四项都相同才算一样
}

// 20261020 ZJH 按编号找宿主里的实例（没有 = 假）
bool findInfo(CommPluginHost* pHost, int nId, CommInstanceInfo* pOut) {
    // 20261031 ZJH 在宿主当前的实例清单里逐个比编号
    for (const CommInstanceInfo& i : pHost->instances()) {
        if (i.cfg.nId == nId) {  // 20261031 ZJH 编号对上了
            *pOut = i;     // 20261020 ZJH 找到
            return true;   // 20261031 ZJH 找到了
        }
    }
    return false;   // 20261020 ZJH 没有
}

// 20261020 ZJH 存盘；失败返回原因（成了 = 空）
QString save(CommPluginHost* pHost) {
    QString strErr;   // 20261020 ZJH 宿主给的原因
    if (pHost->saveConfig(&strErr)) return QString();   // 20261020 ZJH 写成了
    return QCoreApplication::translate("quartz::app::DeviceCommHooks", "存盘没成：%1").arg(strErr);  // 20261031 ZJH 没成：带上宿主的原因
}

// 20261020 ZJH 实例的审计称呼：「名字（插件 #编号）」
QString auditName(const CommInstanceConfig& c) {
    return QStringLiteral("%1（%2 #%3）").arg(c.strName, c.strPlugin).arg(c.nId);   // i18n: skip（审计）
}

// 20261020 ZJH 把两段原因接起来（空的不要）
QString joinWhy(const QString& a, const QString& b) {
    if (a.isEmpty()) return b;            // 20261031 ZJH 前段空就只要后段
    if (b.isEmpty()) return a;            // 20261031 ZJH 后段空就只要前段
    return a + QStringLiteral("；") + b;   // i18n: skip（原因的分隔）
}

}   // namespace

// 20261031 ZJH 给设备窗口「通讯」页的钩子接上实现，pHost 与 fnLineInfo 都借用
void installCommHooks(ui::CommHooks* pHooks, CommPluginHost* pHost, std::function<ui::LineControlInfo()> fnLineInfo, const QString& strPluginDir) {
    if (!pHooks || !pHost) return;   // 20261020 ZJH 没有宿主：钩子都留空（页面如实说做不了）
    // 20261020 ZJH 插件清单
    pHooks->fnPlugins = [pHost] {
        QVector<ui::CommUiPlugin> vec;   // 20261020 ZJH 结果
        // 20261031 ZJH 逐个插件记录搬成界面侧的一行
        for (const CommPluginRecord& r : pHost->plugins()) {
            vec.push_back(ui::CommUiPlugin{r.strName, r.strVersion, r.strDescription, r.strFile, r.nCapabilities, r.bLoaded, r.strReason});  // 20261031 ZJH 名字、版本、说明、文件、能力位、加载没有、没加载的原因
        }
        return vec;  // 20261031 ZJH 插件清单
    };
    // 20261020 ZJH 刷新：再扫插件目录（同文件不加载两次）
    pHooks->fnRescan = [pHost, strPluginDir] {
        if (!strPluginDir.isEmpty()) pHost->loadAll(strPluginDir);  // 20261031 ZJH 没给插件目录就不扫
    };
    // 20261020 ZJH 实例
    pHooks->fnInstances = [pHost] {
        QVector<ui::CommUiInstance> vec;   // 20261020 ZJH 结果
        for (const CommInstanceInfo& i : pHost->instances()) vec.push_back(uiInstanceOf(i));  // 20261031 ZJH 逐个实例换成界面侧的
        return vec;                        // 20261031 ZJH 实例清单
    };
    // 20261020 ZJH 参数声明
    pHooks->fnParamSpecs = [pHost](const QString& strPlugin) { return uiSpecsOf(pHost->paramSpecsOf(strPlugin)); };
    // 20261020 ZJH 校验（不起）
    pHooks->fnValidate = [pHost](const ui::CommUiInstance& inst) {
        ui::CommUiValidation out;   // 20261020 ZJH 结果
        QStringList lstTidy;        // 20261020 ZJH 宿主收拾时的提醒
        // 20261031 ZJH 按界面上的配置校验一遍，不起实例
        const CommValidation v = pHost->validateInstance(cfgOf(inst), &lstTidy);
        for (const CommValidateMessage& m : v.vecMessages) out.vecMessages.push_back(ui::CommUiMessage{m.strLevel, m.strText});  // 20261031 ZJH 逐条校验消息：级别与文字
        out.mapFields = v.mapFields;  // 20261031 ZJH 各字段的提示
        out.lstDisabled = v.lstDisabled;  // 20261031 ZJH 该置灰的字段
        out.lstTidyWarnings = lstTidy;    // 20261031 ZJH 宿主收拾参数时的提醒
        return out;                       // 20261031 ZJH 校验结果
    };
    // 20261020 ZJH 添加（R5）
    pHooks->fnAdd = [pHost](const QString& strPlugin, QString* pErr) {
        quint32 nCaps = 0;     // 20261020 ZJH 插件能做什么
        bool bLoaded = false;  // 20261020 ZJH 插件加载了没有（宿主本身不核：实例可以先于插件存在）
        // 20261031 ZJH 在已加载的插件里找同名的
        for (const CommPluginRecord& r : pHost->plugins()) {
            if (r.bLoaded && r.strName == strPlugin) {  // 20261031 ZJH 只认加载上的同名插件
                nCaps = r.nCapabilities;                // 20261031 ZJH 记下能力位，定缺省访问等级用
                bLoaded = true;  // 20261031 ZJH 找到了
            }
        }
        // 20261020 ZJH 没加载的插件不让加（参数不知道怎么声明）
        if (!bLoaded) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "插件「%1」没加载").arg(strPlugin);  // 20261031 ZJH 调用方要原因才写
            return 0;            // 20261031 ZJH 0 = 没加
        }
        bool bCrashed = false;   // 20261020 ZJH 取声明时插件崩没崩
        const QVector<CommParamSpec> specs = pHost->paramSpecsOf(strPlugin, nullptr, &bCrashed);  // 20261031 ZJH 取参数声明，顺带看插件崩没崩
        // 20261020 ZJH 声明都取不出来：不加（参数没法取缺省）
        if (bCrashed) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "取参数声明时插件异常");  // 20261031 ZJH 调用方要原因才写
            return 0;           // 20261031 ZJH 0 = 没加
        }
        CommInstanceConfig c;   // 20261020 ZJH 新实例（编号 0 = 自动、名字空 = 「插件 编号」）
        c.strPlugin = strPlugin;  // 20261031 ZJH 用哪个插件
        c.bEnabled = false;                                     // 20261020 ZJH 加了不起（「启动」才记开机启动）
        c.nAccess = ui::commDefaultAccess(nCaps);               // 20261020 ZJH 缺省监视（取舍 B-f）
        c.strLogLevel = QStringLiteral("info");                        // 20261031 ZJH 实例日志缺省 info
        c.objParams = tidyCommParams(specs, QJsonObject(), nullptr);   // 20261020 ZJH 参数取声明的缺省
        const int nId = pHost->addInstance(c, pErr);            // 20261020 ZJH 宿主收下
        if (nId <= 0) return 0;                                  // 20261020 ZJH 拒了（原因已写）
        CommInstanceInfo info;   // 20261020 ZJH 宿主补好名字之后的样子
        if (findInfo(pHost, nId, &info)) foundation::Audit::record(QStringLiteral("通讯实例添加"), QString(), auditName(info.cfg));   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);   // 20261020 ZJH 存盘（没成：已加上，编号照回、原因交给页面）
        if (pErr) *pErr = strSaveErr;             // 20261031 ZJH 交出存盘的原因，成了就是空
        return nId;  // 20261031 ZJH 新实例的编号
    };
    // 20261020 ZJH 改（R10：加载了的插件存收拾过的参数；没加载的原样保留）
    pHooks->fnUpdate = [pHost](const ui::CommUiInstance& inst, QString* pErr) {
        CommInstanceInfo old;   // 20261020 ZJH 改之前
        if (!findInfo(pHost, inst.nId, &old)) {  // 20261031 ZJH 先取改之前的样子，审计与比对用
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(inst.nId);  // 20261031 ZJH 调用方要原因才写
            return false;                     // 20261031 ZJH 没这个实例
        }
        CommInstanceConfig c = cfgOf(inst);   // 20261020 ZJH 新配置
        c.bEnabled = old.cfg.bEnabled;          // 20261020 ZJH 开机启动只由启停改（取舍 B-d）
        bool bCrashed = false;                  // 20261020 ZJH 取声明时插件崩没崩
        QStringList lstSpecWarn;                // 20261020 ZJH 声明写坏的提醒
        const QVector<CommParamSpec> specs = pHost->paramSpecsOf(c.strPlugin, &lstSpecWarn, &bCrashed);   // 20261020 ZJH 声明
        // 20261020 ZJH Q15b 评审 A-I3：声明崩了：不改（收拾会把参数清空）
        if (bCrashed) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "取参数声明时插件异常：没改");  // 20261031 ZJH 调用方要原因才写
            return false;  // 20261031 ZJH 没改
        }
        // 20261020 ZJH 插件没加载、或声明整份读不出（有提醒却一项没有）：参数不动，只改名字 / 等级 / 级别
        if (old.bPluginMissing || (specs.isEmpty() && !lstSpecWarn.isEmpty())) c.objParams = old.cfg.objParams;
        else c.objParams = tidyCommParams(specs, c.objParams, nullptr);   // 20261020 ZJH 存收拾过的那一份
        QString strHostErr;   // 20261020 ZJH 宿主的原因（拒了 / 再起不来）
        const bool bHostOk = pHost->updateInstance(c, &strHostErr);       // 20261031 ZJH 交给宿主改，运行中的会按新参数重起
        CommInstanceInfo now;   // 20261020 ZJH 宿主实际的样子
        const bool bHave = findInfo(pHost, inst.nId, &now);               // 20261031 ZJH 再读一遍宿主实际的样子
        // 20261020 ZJH 宿主一点没改（拒了）：不存、不审计
        if (!bHave || sameCfg(now.cfg, old.cfg)) {
            if (pErr) *pErr = strHostErr;  // 20261031 ZJH 交出宿主拒的原因
            return bHostOk;                // 20261031 ZJH 宿主的原样结论
        }
        // 20261020 ZJH 宿主改了（含运行中的再起不来）：审计按实际的样子记、存盘
        const QString strSettings = ui::commSettingsDiff(uiInstanceOf(old), uiInstanceOf(now));
        if (!strSettings.isEmpty()) foundation::Audit::record(QStringLiteral("通讯实例改设置"), auditName(old.cfg), strSettings);   // i18n: skip（审计）
        const QString strParams = ui::commParamsDiff(uiSpecsOf(specs), old.cfg.objParams, now.cfg.objParams);            // 20261031 ZJH 参数改动摘要，密码打码
        if (!strParams.isEmpty()) foundation::Audit::record(QStringLiteral("通讯实例改参数"), auditName(now.cfg), strParams);   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);  // 20261031 ZJH 存盘，没成的原因下面接上
        // 20261020 ZJH 已生效：有问题（再起不来、存盘没成）写进原因，返回真
        if (pErr) *pErr = joinWhy(bHostOk ? QString() : QCoreApplication::translate("quartz::app::DeviceCommHooks", "已改，但按新参数起不来：%1").arg(strHostErr), strSaveErr);
        return true;  // 20261031 ZJH 已生效
    };
    // 20261020 ZJH 删
    pHooks->fnRemove = [pHost](int nId, QString* pErr) {
        CommInstanceInfo old;   // 20261020 ZJH 删之前（审计用）
        const bool bHad = findInfo(pHost, nId, &old);          // 20261031 ZJH 记下删之前有没有，审计用
        if (!pHost->removeInstance(nId, pErr)) return false;   // 20261020 ZJH 宿主拒了：没删
        if (bHad) foundation::Audit::record(QStringLiteral("通讯实例删除"), auditName(old.cfg), QString());   // i18n: skip（审计）
        if (pErr) *pErr = save(pHost);   // 20261020 ZJH 已删；存盘没成写进原因
        return true;                     // 20261031 ZJH 已删
    };
    // 20261025 ZJH P2-b3b 撤销用：按原编号、原配置（含开机启动）加回（撤销删除 / 重做添加）；不起（原来在跑的由调用方再起）
    pHooks->fnRestore = [pHost](const ui::CommUiInstance& inst, QString* pErr) {
        if (inst.nId <= 0) {   // 20261025 ZJH 没编号：认不出是哪一个
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号：加不回来");  // 20261031 ZJH 调用方要原因才写
            return false;      // 20261031 ZJH 没加回
        }
        const CommInstanceConfig c = cfgOf(inst);   // 20261025 ZJH 编号、插件、名字、开机启动、等级、级别、参数照原样
        if (pHost->addInstance(c, pErr) <= 0) return false;   // 20261025 ZJH 宿主拒了（编号占着、重名……原因已写）
        CommInstanceInfo info;   // 20261025 ZJH 宿主收下之后的样子
        if (findInfo(pHost, inst.nId, &info)) foundation::Audit::record(QStringLiteral("通讯实例恢复"), QString(), auditName(info.cfg));   // i18n: skip（审计）
        if (pErr) *pErr = save(pHost);   // 20261025 ZJH 已加回；存盘没成写进原因
        return true;                     // 20261031 ZJH 已加回
    };
    // 20261020 ZJH 启动 = 起 + 记开机启动（取舍 B-d：起不来也记，多半是对端暂时不在）
    pHooks->fnStart = [pHost](int nId, QString* pErr) {
        CommInstanceInfo info;   // 20261020 ZJH 此刻
        if (!findInfo(pHost, nId, &info)) {  // 20261031 ZJH 先取此刻的样子，审计用
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(nId);  // 20261031 ZJH 调用方要原因才写
            return false;                       // 20261031 ZJH 没这个实例
        }
        pHost->setInstanceEnabled(nId, true);   // 20261020 ZJH 先记开机启动（只改这一项、不停不起）
        QString strErr;   // 20261020 ZJH 起不来的原因
        const bool bOk = pHost->startInstance(nId, &strErr);  // 20261031 ZJH 起实例，起不来原因写进 strErr
        foundation::Audit::record(QStringLiteral("通讯实例启动"), auditName(info.cfg), bOk ? QStringLiteral("运行中") : QStringLiteral("起不来：%1").arg(strErr));   // i18n: skip（审计）
        const QString strSaveErr = save(pHost);   // 20261020 ZJH 开机启动落盘
        // 20261020 ZJH 起不来：假 + 原因；起来了：真，存盘没成写进原因（页面说「已启动，但…」）
        if (pErr) *pErr = bOk ? strSaveErr : joinWhy(strErr, strSaveErr);
        return bOk;  // 20261031 ZJH 真 = 起来了
    };
    // 20261020 ZJH 停止 = 停 + 记开机不起（没在跑的也行：清开机启动，评审 A-I4 / B-I1）
    pHooks->fnStop = [pHost](int nId, QString* pErr) {
        CommInstanceInfo info;   // 20261020 ZJH 此刻
        if (!findInfo(pHost, nId, &info)) {  // 20261031 ZJH 先取此刻的样子，审计用
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceCommHooks", "没有编号 %1 的实例").arg(nId);  // 20261031 ZJH 调用方要原因才写
            return false;                    // 20261031 ZJH 没这个实例
        }
        pHost->stopInstance(nId);                   // 20261020 ZJH 停（没在跑什么都不做）
        pHost->setInstanceEnabled(nId, false);      // 20261020 ZJH 记开机不起
        CommInstanceInfo now;   // 20261020 ZJH 停完的样子（停的时候插件崩了 = 出错、拉黑）
        const bool bHave = findInfo(pHost, nId, &now);  // 20261031 ZJH 再读一遍停完的样子
        const bool bCrashed = bHave && now.eState == CommInstanceState::Failed && now.bPoisoned && !info.bPoisoned;      // 20261031 ZJH 本来没拉黑、停完被拉黑 = 停的时候崩了
        // 20261031 ZJH 记审计：停着开机不起，或停时插件异常
        foundation::Audit::record(QStringLiteral("通讯实例停止"), auditName(info.cfg),
                                  bCrashed ? QStringLiteral("插件异常：%1").arg(now.strError) : QStringLiteral("停着，开机不起"));   // i18n: skip（审计）
        if (pErr) *pErr = joinWhy(bCrashed ? now.strError : QString(), save(pHost));   // 20261020 ZJH 停时崩了 / 存盘没成写进原因
        return true;  // 20261031 ZJH 停止一律算成，崩了或存盘没成只写进原因
    };
    // 20261020 ZJH 实例日志
    pHooks->fnLog = [pHost](int nId) { return pHost->instanceLog(nId); };
    // 20261020 ZJH Q15b 评审 B-I4：配置文件读坏过——第一次存盘前会把原文件备份成 .bad（界面要说）
    pHooks->fnConfigNote = [pHost] {
        const QString strProblem = pHost->configProblem();  // 20261031 ZJH 读坏时的原因，空 = 没读坏
        if (strProblem.isEmpty()) return QString();         // 20261031 ZJH 没读坏就不提示
        return QCoreApplication::translate("quartz::app::DeviceCommHooks", "通讯插件配置 %1 读坏了（%2）：下一次改动存盘前会把原文件备份成 .bad").arg(pHost->configPath(), strProblem);  // 20261031 ZJH 带上配置文件路径与原因
    };
    // 20261020 ZJH 内置条目（产线控制块、IO 控制线）
    if (fnLineInfo) {
        pHooks->fnBuiltins = [fnLineInfo] {                // 20261031 ZJH 每次现取，此刻状态
            const ui::LineControlInfo li = fnLineInfo();   // 20261020 ZJH 此刻
            QVector<ui::CommUiBuiltin> vec;   // 20261020 ZJH 两条
            ui::CommUiBuiltin ctl;   // 20261020 ZJH 产线控制块
            ctl.strTitle = QCoreApplication::translate("quartz::app::DeviceCommHooks", "产线控制块");  // 20261031 ZJH 显示名
            ctl.bEnabled = !li.strSummary.isEmpty();  // 20261031 ZJH 有摘要 = 启用了
            ctl.bLinkOk = li.bLinkOk;                 // 20261031 ZJH 最近一拍读写成没成
            ctl.strSummary = li.strSummary;           // 20261031 ZJH 一句话：通道、地址、基址
            ctl.strProblem = ctl.bEnabled ? li.strLinkError : li.strProblem;  // 20261031 ZJH 启用了报读写错误，没启用报没起来的原因
            ctl.strConfigPath = lineControlConfigPath();                      // 20261031 ZJH 配置文件在哪，页面上指给人看
            vec.push_back(ctl);      // 20261031 ZJH 第一条：产线控制块
            ui::CommUiBuiltin io;    // 20261020 ZJH IO 控制线
            io.strTitle = QCoreApplication::translate("quartz::app::DeviceCommHooks", "IO 控制线");  // 20261031 ZJH 显示名
            io.bEnabled = !li.strIoSummary.isEmpty();  // 20261031 ZJH 有摘要 = 启用了
            io.bLinkOk = li.bIoLinkOk;                 // 20261031 ZJH IO 线最近一次读写成没成
            io.strSummary = li.strIoSummary;           // 20261031 ZJH 一句话摘要
            io.strProblem = io.bEnabled ? li.strIoLinkError : li.strIoProblem;  // 20261031 ZJH 启用了报读写错误，没启用报没起来的原因
            io.strConfigPath = lineIoConfigPath();     // 20261031 ZJH 配置文件在哪
            vec.push_back(io);  // 20261031 ZJH 第二条：IO 控制线
            return vec;         // 20261031 ZJH 两条内置条目
        };
    }
}

}   // namespace quartz::app
