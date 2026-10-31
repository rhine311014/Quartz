// 20261011 ZJH Q2d：内置工具「触发工位」——见头文件
#include "TriggerStationTool.h"

#include "ICommAccess.h"
#include "ResultTable.h"
#include "RunContext.h"
#include <QCoreApplication>
#include <QJsonObject>

namespace quartz::vision {

QString TriggerStationTool::typeName() const { return QString::fromLatin1(kTriggerStationType); }   // 20261011 ZJH 类型名

QString TriggerStationTool::displayName() const { return QStringLiteral("触发工位"); }   // 20261011 ZJH 插件原文（界面按工具目录翻译）

QString TriggerStationTool::category() const { return QStringLiteral("输出"); }   // 20261011 ZJH 与 PLC 写 / 发送结果同类

// 20261031 ZJH 参数声明：只造一次，之后返回同一份
const QVector<abi::ParamSpec>& TriggerStationTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {  // 20261031 ZJH 函数内静态，首次调用时用 lambda 建表
        abi::ParamSpec s;   // 20261011 ZJH 唯一的参数：目标工位名
        s.strKey = QStringLiteral("target");           // 20261031 ZJH 参数键
        s.strLabel = QStringLiteral("目标工位");           // 20261031 ZJH 属性表显示名
        s.tier = abi::ParamTier::Field;                // 20261031 ZJH 现场档，属性表直接可见
        s.strGroup = QStringLiteral("目标");             // 20261031 ZJH 属性表分组
        s.type = abi::ParamType::Text;                 // 20261031 ZJH 文本类型，填工位名
        s.varDefault = QString();                      // 20261031 ZJH 缺省为空，要用户自己填
        s.strTip = QStringLiteral("本方案里另一个软触发工位的名字：这一件跑到这里时，按同一件号让它跑一轮");  // 20261031 ZJH 悬停提示
        return QVector<abi::ParamSpec>{s};             // 20261031 ZJH 只有这一个参数
    }();
    return s_vec;  // 20261031 ZJH 返回缓存的参数声明
}

// 20261031 ZJH 输出字段：是否触发成功、触发的目标工位
QVector<abi::FieldDesc> TriggerStationTool::outputFields() const {
    abi::FieldDesc ok;   // 20261011 ZJH 触发出去了没有
    ok.strName = QStringLiteral("ok");  // 20261031 ZJH 字段键
    ok.strDisplay = QStringLiteral("通过");  // 20261031 ZJH 显示名
    ok.nType = QMetaType::Bool;            // 20261031 ZJH 布尔型
    abi::FieldDesc target;   // 20261011 ZJH 触发的是谁（结果页 / 记录里看得见）
    target.strName = QStringLiteral("target");  // 20261031 ZJH 字段键
    target.strDisplay = QStringLiteral("目标工位");  // 20261031 ZJH 显示名
    target.nType = QMetaType::QString;           // 20261031 ZJH 文本型
    return {ok, target};                        // 20261031 ZJH 两个字段
}

// 20261031 ZJH 校验参数后取目标工位名
bool TriggerStationTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 按规格补缺省、钳位
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;      // 20261031 ZJH 校验不过就不改当前设置
    m_strTarget = checked.value(QStringLiteral("target")).toString().trimmed();   // 20261011 ZJH 空也收（跑起来报配置错，方案检查也会拦）
    return true;                      // 20261031 ZJH 参数已生效
}

// 20261031 ZJH 跑一次：按本件件号软触发目标工位
abi::ToolStatus TriggerStationTool::run(abi::ToolContext& ctx) {
    if (m_strTarget.isEmpty()) {               // 20261031 ZJH 没填目标工位
        ctx.strError = QCoreApplication::translate("quartz::vision::TriggerStationTool", "没填目标工位");  // 20261031 ZJH 说明缺什么
        return abi::ToolStatus::ConfigError;   // 20261011 ZJH 配置错：方案检查本该拦住，防御
    }
    abi::ICommAccess* pComm = ctx.pRun ? ctx.pRun->pComm : nullptr;   // 20261011 ZJH 宿主服务（产线 / 试跑各注入各的）
    if (!pComm) {  // 20261031 ZJH 没有宿主服务（如单测里裸跑引擎）
        ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {false});  // 20261031 ZJH 结论写「未通过」
        ctx.strError = QCoreApplication::translate("quartz::vision::TriggerStationTool", "这个运行环境不能触发工位（没有宿主服务）");  // 20261031 ZJH 说清楚失败原因
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败
    }
    // 20261011 ZJH 本件件号（在帧上；没有帧 = 0，未知）：目标工位按同一件号跑，两边的记录对得上
    const quint64 nPartNo = ctx.pRun->frame ? ctx.pRun->frame->nPartNo : 0;
    QString strErr;  // 20261031 ZJH 宿主给的失败原因
    const bool bOk = pComm->triggerStation(m_strTarget, nPartNo, &strErr);  // 20261031 ZJH 按件号触发目标工位
    ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {bOk});        // 20261031 ZJH 写结论
    ctx.table().setScalar(ctx.strNode, QStringLiteral("target"), {m_strTarget});  // 20261031 ZJH 写目标工位名，记录里看得见触发的是谁
    if (!bOk) {                  // 20261031 ZJH 目标没收下（没在跑、上一件没跑完等）
        ctx.strError = strErr;   // 20261011 ZJH 原因原样（宿主已点名目标）
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败
    }
    return abi::ToolStatus::Ok;          // 20261031 ZJH 触发成功
}

void TriggerStationTool::save(QJsonObject& o) const { o.insert(QStringLiteral("target"), m_strTarget); }  // 20261031 ZJH 只存目标工位名

void TriggerStationTool::load(const QJsonObject& o) { m_strTarget = o.value(QStringLiteral("target")).toString().trimmed(); }  // 20261031 ZJH 读回目标工位名，去首尾空白

}   // namespace quartz::vision
