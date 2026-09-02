#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>

namespace quartz::tools {

// 20260903 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class TemplateParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    int  delayMs() const { return m_nDelayMs; }
    bool simulateFail() const { return m_bSimulateFail; }
private:
    int  m_nDelayMs = 0;
    bool m_bSimulateFail = false;
};

}
