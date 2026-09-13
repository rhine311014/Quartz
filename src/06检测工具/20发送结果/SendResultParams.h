#pragma once
// 20260913 ZJH M4-P5 Task17：发送结果参数（A-42 数据格式化 / 发送）。
//
// 【职责分界】本算子只产**载荷**。起止符与校验归通道的 ASCII 模板协议加（通道持有协议对象），
// 不归算子加——这样换一种报文外壳不必改任何算子，也不必在每个算子里重复实现 BCC/CRC16。
//
// 占位符 `{节点.字段}` 取结果表标量的第一个值。另有四个内建：
//   {station} 工位名   {seq} 运行序号   {partNo} 件号   {result} OK / NG
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::abi { class ResultTable; struct ToolContext; }

namespace quartz::tools {

enum class SendTerminator { None, Cr, Lf, CrLf };
enum class SendOnMissing  { Fail, Empty };

class SendResultParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    const QString& channel() const { return m_strChannel; }
    const QString& templateText() const { return m_strTemplate; }
    const QString& numberFormat() const { return m_strNumberFormat; }
    SendTerminator terminator() const { return m_terminator; }
    SendOnMissing  onMissing() const { return m_onMissing; }

    QByteArray terminatorBytes() const;

private:
    QString        m_strChannel;
    QString        m_strTemplate;
    QString        m_strNumberFormat = QStringLiteral("%.3f");
    SendTerminator m_terminator = SendTerminator::Cr;
    SendOnMissing  m_onMissing = SendOnMissing::Fail;
};

// 20260913 ZJH 模板展开，抽成自由函数便于单测（不必造 socket 就能钉住占位符规则）。
// 失败时 pErr 说明是哪个占位符出的问题
bool expandSendTemplate(const QString& strTemplate, const abi::ToolContext& ctx,
                        const QString& strNumberFormat, SendOnMissing onMissing,
                        QString* pOut, QString* pErr);

}   // namespace quartz::tools
