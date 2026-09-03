#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 图像源参数：只有一个「转灰度」；参数声明与映射与算法文件分开（06检测工具 README 的分工）
class ImageSourceParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    bool toGray() const { return m_bToGray; }
private:
    bool m_bToGray = true;
};
}
