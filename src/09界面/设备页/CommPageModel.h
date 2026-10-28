#pragma once
// 20261020 ZJH Q15b-P1 通讯页的纯模型（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md §2）：不碰部件，用例直接测。
// 状态圆点与文字、访问等级选项与提示、日志级别、参数按类别分组、编辑器值 ↔ JSON、单项级别与消息条、能不能改 / 起 / 停 / 删、审计用的改动摘要（密码打码）、内置条目文字
#include "CommUiTypes.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// ---- 状态 ----
enum class CommDot { Running, Stopped, Failed };   // 20261020 ZJH 实例表状态列的圆点：绿 / 灰 / 红

// 20261020 ZJH 一个实例在表里与右栏顶上的样子
struct CommStatusView {
    CommDot eDot = CommDot::Stopped;   // 20261020 ZJH 圆点
    QString strText;                   // 20261020 ZJH 一句话（运行中 / 停着 / 出错：… / 插件没加载 / 插件异常过）
    QString strTip;                    // 20261020 ZJH 悬停（运行中：在排、丢弃；开机起不起）
};
CommStatusView commStatusOf(const CommUiInstance& inst);

// ---- 访问等级与日志级别 ----
// 20261020 ZJH 一个访问等级选项
struct CommAccessChoice {
    quint32 nAccess = 0;   // 20261020 ZJH 位
    QString strTitle;      // 20261020 ZJH 显示（监视 / 控制 / 监视和控制）
};
// 20261020 ZJH 插件支持的访问等级（能力里有的位才列；两位都有再多一个「监视和控制」）
QVector<CommAccessChoice> commAccessChoices(quint32 nCapabilities);
QString commAccessTitle(quint32 nAccess);     // 20261020 ZJH 显示
// 20261020 ZJH 含控制的等级的常驻提示（取舍 B-f；不含控制 = 空）
QString commAccessWarning(quint32 nAccess);
// 20261020 ZJH 新实例的缺省访问等级：插件能监视 = 监视，只会控制 = 控制（取舍 B-f）
quint32 commDefaultAccess(quint32 nCapabilities);
QStringList commLogLevelKeys();                       // 20261020 ZJH 存盘的写法：debug / info / warning / error
QString commLogLevelTitle(const QString& strKey);     // 20261020 ZJH 显示：调试 / 信息 / 警告 / 错误

// ---- 参数 ----
// 20261020 ZJH 一个类别分组（右栏「用户参数」下的一个可折叠组）
struct CommParamGroup {
    QString      strTitle;   // 20261020 ZJH 类别（空 = 「常规」）
    QVector<int> vecIndex;   // 20261020 ZJH 这一组的参数在声明里的下标（声明顺序）
};
// 20261020 ZJH 按类别分组：组的次序 = 类别在声明里第一次出现的次序
QVector<CommParamGroup> commGroupSpecs(const QVector<CommUiParamSpec>& vecSpecs);
// 20261020 ZJH 编辑器交的值 → 存盘的 JSON（整数 / 实数 / 布尔 / 文本 / 密码 / 枚举：编辑器给下标）；不合类型返回缺省
QJsonValue commJsonFromEditor(const CommUiParamSpec& spec, const QVariant& vEditor);
// 20261020 ZJH 存盘的 JSON → 编辑器的值（缺 / 类型不合 = 缺省；枚举给下标，不在选项里 = 缺省的下标）
QVariant commEditorFromJson(const CommUiParamSpec& spec, const QJsonValue& v);
// 20261020 ZJH 枚举值在选项里的下标（不在 = -1；数字按值比，1 与 1.0 相同）
int commEnumIndexOf(const CommUiParamSpec& spec, const QJsonValue& v);
// 20261020 ZJH 编辑器的悬停：有说明 = 说明 + 换行 + 键名 · 范围 · 缺省；没说明 = 只有事实（同节点参数的 paramTooltip）
QString commParamTooltip(const CommUiParamSpec& spec);

// ---- 校验 ----
// 20261020 ZJH 一项的级别（没有 = 空；有单项级别用它，在压灰集合里不着色）
QString commFieldLevel(const CommUiValidation& v, const QString& strKey);
// 20261020 ZJH 右栏底部的消息条（空 = 不显示）
struct CommBanner {
    QString strLevel;   // 20261020 ZJH error / warning / info（取最严重的）
    QString strText;    // 20261020 ZJH 多行：error 在前、再 warning、再 info；单项 error 没整体消息时补「参数「x」不合」；宿主的收拾提醒算 warning
};
// 20261020 ZJH strApplyError = 写回宿主时被拒的原因（非空时放第一行、算 error）
CommBanner commBannerOf(const CommUiValidation& v, const QString& strApplyError);

// ---- 能不能 ----
struct CommAbility {
    bool    bEdit = false;     // 20261020 ZJH 改名字 / 等级 / 级别 / 参数
    bool    bStart = false;    // 20261020 ZJH 启动
    bool    bStop = false;     // 20261020 ZJH 停止
    bool    bRemove = false;   // 20261020 ZJH 删除
    QString strWhyNot;         // 20261020 ZJH 不能改 / 不能起的原因（页脚说；能做的事都能做 = 空）
};
// 20261020 ZJH bHasPerm = 当前用户有「通讯设置」
CommAbility commAbilityOf(const CommUiInstance& inst, bool bHasPerm);

// ---- 审计用的改动摘要（中文原文，不翻译） ----
// 20261020 ZJH 参数改动：只列改了的键，「键：旧 → 新」用「；」连；密码类写 ****（取舍 B-h）；插件没声明的键只写「（已改）」（评审 A-I3）；没改 = 空
QString commParamsDiff(const QVector<CommUiParamSpec>& vecSpecs, const QJsonObject& objOld, const QJsonObject& objNew);
// 20261020 ZJH 设置改动（名字、访问等级、日志级别）；没改 = 空
QString commSettingsDiff(const CommUiInstance& oldInst, const CommUiInstance& newInst);

// 20261020 ZJH Q15b 评审 A / B：插件没加载时不知道哪项是密码——键名像密码的（pass / pwd / secret / token / apikey）屏幕上也打码
bool commLooksSecret(const QString& strKey);

// ---- 内置条目 ----
CommStatusView commBuiltinStatus(const CommUiBuiltin& b);   // 20261020 ZJH 没启用灰、启用连着绿、断开 / 配置坏了红

}   // namespace quartz::ui
