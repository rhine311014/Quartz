#pragma once
// 20261020 ZJH Q15b-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R1 / R2）：设备窗口「通讯」页的界面侧类型与钩子。
// 09 不能包含 10 / 12 的头（源码规则），所以通讯插件宿主（10应用/CommPluginHost）的插件记录、参数声明、实例、校验结论在这里各有一份界面侧镜像；
// 组合根的 installCommHooks（10应用/DeviceCommHooks）负责转换、调宿主、存盘、记审计。只依赖 Qt Core
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::ui {

// 20261020 ZJH 访问等级的位（同 CommAbi.h：监视 1、控制 2）
inline constexpr quint32 kCommUiMonitor = 0x1u;   // 20261020 ZJH 收事件、查询
inline constexpr quint32 kCommUiControl = 0x2u;   // 20261020 ZJH 在监视之上还能发动作

// 20261020 ZJH 一个通讯插件 DLL（「添加插件实例」菜单、右栏插件信息）
struct CommUiPlugin {
    QString strName;              // 20261020 ZJH 插件名（加载失败时可能为空）
    QString strVersion;           // 20261020 ZJH 插件自己的版本
    QString strDescription;       // 20261020 ZJH 一句话说明
    QString strFile;              // 20261020 ZJH DLL 全路径
    quint32 nCapabilities = 0;    // 20261020 ZJH 能做什么（监视 / 控制位）
    bool    bLoaded = false;      // 20261020 ZJH 加载成没成
    QString strReason;            // 20261020 ZJH 没加载的原因
};

// 20261020 ZJH 参数类型（同宿主的声明式参数）
enum class CommUiParamType { Int, Real, Bool, Text, Password, Enum };

// 20261020 ZJH 枚举参数的一个选项
struct CommUiItem {
    QJsonValue value;      // 20261020 ZJH 存进配置的值（字符串或数字）
    QString    strTitle;   // 20261020 ZJH 显示的文字（空 = 显示值本身）
};

// 20261020 ZJH 一项参数声明
struct CommUiParamSpec {
    QString                strKey;                          // 20261020 ZJH 键
    QString                strTitle;                        // 20261020 ZJH 显示名（空 = 键）
    QString                strCategory;                     // 20261020 ZJH 类别（空 = 「常规」）
    CommUiParamType        eType = CommUiParamType::Text;   // 20261020 ZJH 类型
    QJsonValue             defVal;                          // 20261020 ZJH 缺省值
    bool                   bHasMin = false;                 // 20261020 ZJH 有下限
    bool                   bHasMax = false;                 // 20261020 ZJH 有上限
    double                 dMin = 0.0;                      // 20261020 ZJH 下限
    double                 dMax = 0.0;                      // 20261020 ZJH 上限
    double                 dStep = 0.0;                     // 20261020 ZJH 步长（0 = 控件缺省）
    QVector<CommUiItem>    vecItems;                        // 20261020 ZJH 枚举的选项
    QString                strSuffix;                       // 20261020 ZJH 单位后缀
    QString                strHint;                         // 20261020 ZJH 提示
    QString                strWidget;                       // 20261020 ZJH Q15f 评审 B-I3：控件提示（"directory" / "file" = 输入框尾部加选择按钮；空 = 普通输入框）
};

// 20261020 ZJH 实例的运行状态
enum class CommUiState { Stopped, Running, Failed };

// 20261020 ZJH 一个插件实例（配置 + 此刻的样子）
struct CommUiInstance {
    int         nId = 0;                               // 20261020 ZJH 编号
    QString     strPlugin;                             // 20261020 ZJH 插件名
    QString     strName;                               // 20261020 ZJH 实例名
    bool        bEnabled = false;                      // 20261020 ZJH 开机启动
    quint32     nAccess = kCommUiMonitor;              // 20261020 ZJH 要的访问等级
    QString     strLogLevel = QStringLiteral("info");  // 20261020 ZJH 日志级别：debug / info / warning / error
    QJsonObject objParams;                             // 20261020 ZJH 插件参数
    CommUiState eState = CommUiState::Stopped;         // 20261020 ZJH 运行状态
    QString     strError;                              // 20261020 ZJH 出错原因
    quint32     nGranted = 0;                          // 20261020 ZJH 实际授予（运行中）
    int         nQueued = 0;                           // 20261020 ZJH 事件在排
    quint64     nDropped = 0;                          // 20261020 ZJH 这一次运行丢了几个事件
    bool        bPluginMissing = false;                // 20261020 ZJH 插件没加载
    bool        bPoisoned = false;                     // 20261020 ZJH 插件异常过（重启程序前不能再起）
};

// 20261020 ZJH 一条校验消息
struct CommUiMessage {
    QString strLevel;   // 20261020 ZJH info / warning / error
    QString strText;    // 20261020 ZJH 插件或宿主写的话
};

// 20261020 ZJH 校验结论（插件 validate + 宿主按声明收拾时的提醒）
struct CommUiValidation {
    QVector<CommUiMessage>  vecMessages;      // 20261020 ZJH 整体消息
    QHash<QString, QString> mapFields;        // 20261020 ZJH 单项级别（键 → info / warning / error）
    QStringList             lstDisabled;      // 20261020 ZJH 当前配置下不起作用的键（压灰）
    QStringList             lstTidyWarnings;  // 20261020 ZJH 宿主按声明收拾时的提醒
    bool hasError() const;                    // 20261020 ZJH 有 error（整体或单项）
};

// 20261020 ZJH 一条内置条目（产线控制块、IO 控制线：只读，配置在各自的文件里）
struct CommUiBuiltin {
    QString strTitle;        // 20261020 ZJH 名字（「产线控制块」「IO 控制线」）
    bool    bEnabled = false;   // 20261020 ZJH 启用了
    bool    bLinkOk = false;    // 20261020 ZJH 最近一拍读写成没成
    QString strSummary;      // 20261020 ZJH 一句话（通道 / 设备）
    QString strProblem;      // 20261020 ZJH 读写失败原文 / 配置坏了 / 起不来的原因
    QString strConfigPath;   // 20261020 ZJH 配置文件（改了重启生效）
};

// 20261020 ZJH 组合根给的钩子（10应用/DeviceCommHooks 装）。任何一个为空 = 对应功能做不了、如实提示、不崩。
// 写类（增 / 改 / 删 / 起 / 停）在钩子里存盘、记审计；失败写原因（界面语言）返回假 / 0
struct CommHooks {
    std::function<QVector<CommUiPlugin>()> fnPlugins;                                   // 20261020 ZJH 插件清单（含没加载的与原因）
    std::function<void()> fnRescan;                                                     // 20261020 ZJH 再扫插件目录（新放进去的插件）
    std::function<QVector<CommUiInstance>()> fnInstances;                               // 20261020 ZJH 实例（按编号）
    std::function<QVector<CommUiParamSpec>(const QString& strPlugin)> fnParamSpecs;     // 20261020 ZJH 插件声明的参数
    std::function<CommUiValidation(const CommUiInstance& inst)> fnValidate;             // 20261020 ZJH 校验一份实例配置（不起）
    std::function<int(const QString& strPlugin, QString* pErr)> fnAdd;                 // 20261020 ZJH 加一个实例（参数取缺省）→ 编号；失败 0
    std::function<bool(const CommUiInstance& inst, QString* pErr)> fnUpdate;            // 20261020 ZJH 改名字 / 等级 / 级别 / 参数（运行中的重起）
    std::function<bool(int nId, QString* pErr)> fnRemove;                               // 20261020 ZJH 删
    // 20261025 ZJH P2-b3b 撤销用：按原编号、原配置（含开机启动）加回一个实例，不起；编号占着 / 重名拒
    std::function<bool(const CommUiInstance& inst, QString* pErr)> fnRestore;
    std::function<bool(int nId, QString* pErr)> fnStart;                                // 20261020 ZJH 起（并记开机启动）
    std::function<bool(int nId, QString* pErr)> fnStop;                                 // 20261020 ZJH 停（并记开机不起）
    std::function<QStringList(int nId)> fnLog;                                          // 20261020 ZJH 实例日志（旧的在前）
    std::function<QVector<CommUiBuiltin>()> fnBuiltins;                                 // 20261020 ZJH 内置条目
    std::function<QString()> fnConfigNote;                                              // 20261020 ZJH Q15b 评审 B-I4：配置文件读坏过的提示（没有 = 空）
};

}   // namespace quartz::ui
