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

namespace quartz::abi { class ResultTable; struct ToolContext; }  // 20261031 ZJH 前置声明：模板展开只用到它们的引用

namespace quartz::tools {

enum class SendTerminator { None, Cr, Lf, CrLf };  // 20261031 ZJH 报文结束符：无 / CR / LF / CRLF
enum class SendOnMissing  { Fail, Empty };         // 20261031 ZJH 占位符取不到值时：整条失败 / 替成空串

// 20261031 ZJH 发送结果的参数：通道、模板、数值格式、结束符、缺字段策略
class SendResultParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 装参数（不做校验，恒接受）
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成方案文件的 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 装回

    const QString& channel() const { return m_strChannel; }  // 20261031 ZJH 通道名（方案 comm 段里定义的）
    const QString& templateText() const { return m_strTemplate; }  // 20261031 ZJH 报文模板原文
    const QString& numberFormat() const { return m_strNumberFormat; }  // 20261031 ZJH 数值的 printf 格式
    SendTerminator terminator() const { return m_terminator; }         // 20261031 ZJH 结束符
    SendOnMissing  onMissing() const { return m_onMissing; }           // 20261031 ZJH 缺字段时怎么办

    QByteArray terminatorBytes() const;  // 20261031 ZJH 结束符对应的字节

private:
    QString        m_strChannel;         // 20261031 ZJH 通道名，缺省空
    QString        m_strTemplate;        // 20261031 ZJH 报文模板，缺省空
    QString        m_strNumberFormat = QStringLiteral("%.3f");  // 20261031 ZJH 数值格式缺省三位小数
    SendTerminator m_terminator = SendTerminator::Cr;           // 20261031 ZJH 结束符缺省 CR
    SendOnMissing  m_onMissing = SendOnMissing::Fail;           // 20261031 ZJH 缺字段缺省整条失败
};

// 20260913 ZJH 模板展开，抽成自由函数便于单测（不必造 socket 就能钉住占位符规则）。
// 失败时 pErr 说明是哪个占位符出的问题
bool expandSendTemplate(const QString& strTemplate, const abi::ToolContext& ctx,
                        const QString& strNumberFormat, SendOnMissing onMissing,
                        QString* pOut, QString* pErr);

}   // namespace quartz::tools
