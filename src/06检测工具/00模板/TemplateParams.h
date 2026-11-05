#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>

namespace quartz::tools {

// 20260903 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class TemplateParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（界面按它渲染）
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并读进成员，校验不过时不改成员
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 成员写回 JSON（存盘）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回成员（加载）
    int  delayMs() const { return m_nDelayMs; }     // 20261031 ZJH 模拟耗时（ms）
    bool simulateFail() const { return m_bSimulateFail; }  // 20261031 ZJH 是否模拟失败
private:
    int  m_nDelayMs = 0;  // 20261031 ZJH 模拟耗时（ms），0 表示不睡
    bool m_bSimulateFail = false;  // 20261031 ZJH 模拟失败开关
};

}
