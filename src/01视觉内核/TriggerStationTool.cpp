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

const QVector<abi::ParamSpec>& TriggerStationTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {
        abi::ParamSpec s;   // 20261011 ZJH 唯一的参数：目标工位名
        s.strKey = QStringLiteral("target");
        s.strLabel = QStringLiteral("目标工位");
        s.tier = abi::ParamTier::Field;
        s.strGroup = QStringLiteral("目标");
        s.type = abi::ParamType::Text;
        s.varDefault = QString();
        s.strTip = QStringLiteral("本方案里另一个软触发工位的名字：这一件跑到这里时，按同一件号让它跑一轮");
        return QVector<abi::ParamSpec>{s};
    }();
    return s_vec;
}

QVector<abi::FieldDesc> TriggerStationTool::outputFields() const {
    abi::FieldDesc ok;   // 20261011 ZJH 触发出去了没有
    ok.strName = QStringLiteral("ok");
    ok.strDisplay = QStringLiteral("通过");
    ok.nType = QMetaType::Bool;
    abi::FieldDesc target;   // 20261011 ZJH 触发的是谁（结果页 / 记录里看得见）
    target.strName = QStringLiteral("target");
    target.strDisplay = QStringLiteral("目标工位");
    target.nType = QMetaType::QString;
    return {ok, target};
}

bool TriggerStationTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 按规格补缺省、钳位
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_strTarget = checked.value(QStringLiteral("target")).toString().trimmed();   // 20261011 ZJH 空也收（跑起来报配置错，方案检查也会拦）
    return true;
}

abi::ToolStatus TriggerStationTool::run(abi::ToolContext& ctx) {
    if (m_strTarget.isEmpty()) {
        ctx.strError = QCoreApplication::translate("quartz::vision::TriggerStationTool", "没填目标工位");
        return abi::ToolStatus::ConfigError;   // 20261011 ZJH 配置错：方案检查本该拦住，防御
    }
    abi::ICommAccess* pComm = ctx.pRun ? ctx.pRun->pComm : nullptr;   // 20261011 ZJH 宿主服务（产线 / 试跑各注入各的）
    if (!pComm) {
        ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {false});
        ctx.strError = QCoreApplication::translate("quartz::vision::TriggerStationTool", "这个运行环境不能触发工位（没有宿主服务）");
        return abi::ToolStatus::Failed;
    }
    // 20261011 ZJH 本件件号（在帧上；没有帧 = 0，未知）：目标工位按同一件号跑，两边的记录对得上
    const quint64 nPartNo = ctx.pRun->frame ? ctx.pRun->frame->nPartNo : 0;
    QString strErr;
    const bool bOk = pComm->triggerStation(m_strTarget, nPartNo, &strErr);
    ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {bOk});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("target"), {m_strTarget});
    if (!bOk) {
        ctx.strError = strErr;   // 20261011 ZJH 原因原样（宿主已点名目标）
        return abi::ToolStatus::Failed;
    }
    return abi::ToolStatus::Ok;
}

void TriggerStationTool::save(QJsonObject& o) const { o.insert(QStringLiteral("target"), m_strTarget); }

void TriggerStationTool::load(const QJsonObject& o) { m_strTarget = o.value(QStringLiteral("target")).toString().trimmed(); }

}   // namespace quartz::vision
