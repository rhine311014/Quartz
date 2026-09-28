#pragma once
// 20260927 ZJH ③ P1：试跑通信替身的测试夹具（TestTrialComm / TestLocalFlowRunner 共用）。
// 假校验件按通道名表决定在不在 / 能不能真发 / 校验过不过；假真通道记下收到的每一次调用。
// 只被 quartz_tests 编译，不进生产库
#include "TrialComm.h"

#include <QStringList>

namespace quartz::test {

// 20260927 ZJH 假校验件：plc1 = 能主动去连的主站；s1 = 从站；地址 + 字数超过 100 算越界
class FakeDryRun final : public ui::ICommDryRun {
public:
    bool hasChannel(const QString& strChannel, QString* pErr) const override {
        if (strChannel == QLatin1String("plc1") || strChannel == QLatin1String("s1")) return true;   // 本方案只有这两条
        if (pErr) *pErr = QStringLiteral("通道 %1 不存在，本方案有：plc1、s1").arg(strChannel);   // 与产线 lookup 同句式
        return false;
    }
    bool liveCapable(const QString& strChannel, QString* pWhyNot) const override {
        if (strChannel == QLatin1String("plc1")) return true;   // 主站：能真连
        if (pWhyNot) *pWhyNot = QStringLiteral("从站通道：试跑不开监听");
        return false;
    }
    bool checkWrite(const QString&, int nAddress, const QVector<quint16>& words, QString* pErr) override {
        if (nAddress + words.size() > 100) {   // 越界：照 RegisterImage 的句式
            if (pErr) *pErr = QStringLiteral("写地址 %1 数量 %2 超出映像大小 100").arg(nAddress).arg(words.size());
            return false;
        }
        return true;
    }
    bool checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) override {
        if (strChannel == QLatin1String("s1")) {   // 从站：产线恒失败，与载荷空不空无关
            if (pErr) *pErr = QStringLiteral("从站通道 s1 不发字节：从站只应答主站的请求");
            return false;
        }
        if (pWire) *pWire = data.isEmpty() ? QByteArray() : QByteArray("<") + data + QByteArray(">");   // 假外壳：看得出记的是套壳后的字节
        return true;
    }
    bool checkRead(const QString&, int, int nCount, QString* pErr) override {
        if (nCount <= 0) {   // 照 MasterChannel 的句式
            if (pErr) *pErr = QStringLiteral("读取数量必须为正，收到 %1").arg(nCount);
            return false;
        }
        return true;
    }
};

// 20260927 ZJH 假真通道：记下每一次调用；读回 7、8、9…
class FakeLive final : public abi::ICommAccess {
public:
    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString*) override {
        lstCalls << QStringLiteral("read %1 %2 %3").arg(strChannel).arg(nAddress).arg(nCount);
        pOut->clear();
        for (int i = 0; i < nCount; ++i) pOut->push_back(static_cast<quint16>(7 + i));
        return true;
    }
    bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override {
        lstCalls << QStringLiteral("write %1 %2 %3").arg(strChannel).arg(nAddress).arg(words.size());
        if (bFail && pErr) *pErr = strFail;   // 20260929 ZJH ③ 修复（TRIAL-PA-4）：真调用失败（报文可能已上线）
        return !bFail;
    }
    bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) override {
        lstCalls << QStringLiteral("send %1 %2").arg(strChannel, QString::fromUtf8(data));   // 真通道收到的是载荷（套壳由它自己做）
        if (bFail && pErr) *pErr = strFail;
        return !bFail;
    }
    QStringList lstCalls;   // 收到的调用，按先后
    bool        bFail = false;                                             // 20260929 ZJH 真：写 / 发都失败（读不受影响）
    QString     strFail = QStringLiteral("读应答超时（1000 ms，已收 0 字节）");   // 失败原因（照 MasterChannel 的原话）
};

}   // namespace quartz::test
