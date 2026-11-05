#pragma once
#include "ITool.h"
#include "ImageSourceParams.h"
#include <QString>
#include <QStringList>
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 图像源（S1 设计 §3.1）：每条流程的头节点，把帧交进结果表 image，后面的算子都从它取图
// 20260908 ZJH 「来源」功能：source=file 时忽略相机帧像素，用盘上那张图当底图——读一次缓存在 m_hoFile，只在展开后的
// 路径变了才重读（每轮 read_image 太贵）；读失败也缓存原因，每轮以 Failed + 同一句原因报出来（节点变红），
// 直到路径再变。相机/模拟相机仍在跑，只是充当节拍：有没有帧都不影响文件来源出图
class ImageSourceTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageSource"); }  // 20261031 ZJH 类型名：注册表与方案文件都认它，不能改
    QString typeName() const override { return staticTypeName(); }             // 20261031 ZJH 实例的类型名，同上
    QString displayName() const override { return QStringLiteral("图像源"); }     // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("采集"); }         // 20261031 ZJH 分类串（左栏分组由工具目录定，不看它）
    // 20261031 ZJH 参数规格交给界面渲染
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageSourceParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                     // 20261031 ZJH 自描述的输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;     // 20261031 ZJH 应用参数：来源或展开后的路径变了就作废缓存
    abi::ToolStatus run(abi::ToolContext& ctx) override;                       // 20261031 ZJH 跑一帧：按来源准备图并写进结果表
    void save(QJsonObject& o) const override { m_params.toJson(o); }           // 20261031 ZJH 存盘：参数写进 JSON
    void load(const QJsonObject& o) override;  // 20261031 ZJH 加载：读回参数并作废缓存
private:
    // 20260908 ZJH 按当前来源准备 img：单张图片走 m_hoFile 缓存（路径变才 read_image）；文件夹走 m_lstFolder + m_nFolderIndex
    // 逐张前进（目录变才重扫），出参 strFile 回填当前图的文件名供追溯。命中缓存/扫描失败都不重复撞盘
    bool prepareImage(HalconCpp::HImage* pImg, QString* pFile, QString* pErr);
    void invalidateCache();              // 20260908 ZJH 路径/来源变了：丢掉缓存、文件列表与缓存的错误，下一轮重读/重扫
    ImageSourceParams   m_params;         // 20261031 ZJH 本算子的参数
    HalconCpp::HImage   m_hoFile;         // 单张图片来源的底图缓存（HImage 是引用计数句柄，拷贝很便宜）
    QString             m_strLoadedPath;  // m_hoFile / m_lstFolder 对应的展开后路径（文件或目录）；空 = 没缓存
    // 20260912 ZJH A1-T1：缓存的身份是**（来源类型, 展开后路径）这一对**，不是路径一个。少了这一半，
    // 「路径文本不动、只翻来源下拉框」会被当成缓存仍然有效，两个方向各炸一次（详见 ImageSourceTool.cpp
    // 的 applyParams 注释与 TestImageSource.cpp 的 A1 用例）。记的是**缓存属于哪个来源**，
    // 由 invalidateCache() 在丢缓存时同步成当时的参数值
    ImageSourceParams::Source m_srcLoaded = ImageSourceParams::Source::Camera;
    QString             m_strLoadError;   // 非空 = 上次按 m_strLoadedPath 读图/扫目录失败的原因
    QStringList         m_lstFolder;      // 文件夹来源：目录里的图片绝对路径（自然序）
    int                 m_nFolderIndex = 0;   // 下一张要出的下标（每轮 +1，放完对 size 取模循环）
};
}
