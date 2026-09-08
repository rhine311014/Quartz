#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 图像源参数：参数声明与映射与算法文件分开（06检测工具 README 的分工）
// 20260908 ZJH 「来源」功能（用户 09-08 决策：节点级参数而非设备页）：source = 相机采集 / 单张图片；imageFile = 单张图片
// 的盘上路径（原样存，支持 ${HALCONEXAMPLES} 这类环境变量，读图时才展开）；pickImage = 「浏览…」按钮，只在界面层有意义
// （EditorWindow 弹文件框后把路径写进 imageFile），算子本身不消费它。缺省相机采集：老方案 JSON 没有这两个键时行为与从前
// 完全一致，无头 pass=20 不受影响
class ImageSourceParams {
public:
    enum class Source { Camera, File, Folder };
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    bool    toGray() const { return m_bToGray; }
    Source  source() const { return m_source; }
    QString imageFile() const { return m_strImageFile; }   // 未展开 ${VAR} 的原样字符串；展开交给读图的一方
private:
    bool    m_bToGray = true;
    Source  m_source = Source::Camera;
    QString m_strImageFile;
};
}
