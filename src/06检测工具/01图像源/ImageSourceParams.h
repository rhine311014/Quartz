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
    enum class Source { Camera, File, Folder };  // 20261031 ZJH 来源：相机采集 / 单张图片 / 图片文件夹
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（界面按它渲染）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并读进成员，失败时写原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 成员写回 JSON（存盘）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回成员（加载）
    bool    toGray() const { return m_bToGray; }    // 20261031 ZJH 多通道图是否转成灰度
    Source  source() const { return m_source; }            // 20261031 ZJH 当前来源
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
    // 20261102 ZJH 钉图 P1：调机图（编辑器调机时钉住的那张图的路径；空 = 没钉过）。只存值：算子跑图不读它，产线也不读
    QString setupImage() const { return m_strSetupImage; }
private:
    bool    m_bToGray = true;  // 20261031 ZJH 转灰度开关，缺省开
    Source  m_source = Source::Camera;  // 20261031 ZJH 来源，缺省相机采集
    QString m_strImageFile;             // 20261031 ZJH 图片路径：单张是文件、文件夹是目录（原样存，读时才展开环境变量）
    double  m_dFps = 10.0;       // 20261031 ZJH 文件 / 文件夹来源的出帧频率，缺省 10
    int     m_nFrameIndex = 0;   // 20260929 ZJH M9 C6c
    QString m_strCamera;         // 20261026 ZJH P2-c1：读哪台相机（空 = 主帧）
    QString m_strSetupImage;     // 20261102 ZJH 钉图 P1：调机图路径（绝对路径或 assets/… 相对路径；空 = 没钉过）
};
}
