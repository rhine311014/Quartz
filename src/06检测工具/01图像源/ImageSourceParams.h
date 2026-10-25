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
// （FlowEditController 弹文件框后把路径写进 imageFile），算子本身不消费它。缺省相机采集：老方案 JSON 没有这两个键时行为与从前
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
    // 20260909 ZJH U1-e A（设计 §3.2）：文件/文件夹来源时**工位内部节拍器**的出帧频率。算子自己一个字节都不用它——
    // 消费者是装配层（SolutionAssembler 经 frameSourceOf 读出来建 FrameClock）。放在算子参数里而不是工位配置里，
    // 是因为「来源」本身就长在这个节点上：改成文件来源的那一刻，"多久出一帧"就是同一处该回答的问题，
    // 让用户在两个不同的界面各配一半才是真的反直觉
    double  fps() const { return m_dFps; }
    // 20260929 ZJH M9 C6c：帧序号——多帧采集工位的组帧里取第几帧（0 起）；-1 = 整组多通道
    int     frameIndex() const { return m_nFrameIndex; }
    // 20261026 ZJH P2-c1（裁定 P2c-4）：多相机工位里这个图像源读哪台相机的帧；空 = 主帧（工位第一台）
    QString camera() const { return m_strCamera; }
private:
    bool    m_bToGray = true;
    Source  m_source = Source::Camera;
    QString m_strImageFile;
    double  m_dFps = 10.0;
    int     m_nFrameIndex = 0;   // 20260929 ZJH M9 C6c
    QString m_strCamera;         // 20261026 ZJH P2-c1：读哪台相机（空 = 主帧）
};
}
