#include "ImageSourceParams.h"
namespace quartz::tools {
namespace {
// 20260908 ZJH 枚举键 → Source：只认 file/folder，其余（含缺键、老方案）一律相机采集
ImageSourceParams::Source sourceFromKey(const QString& strKey) {
    if (strKey == QStringLiteral("file")) return ImageSourceParams::Source::File;
    if (strKey == QStringLiteral("folder")) return ImageSourceParams::Source::Folder;
    return ImageSourceParams::Source::Camera;
}
QString keyFromSource(ImageSourceParams::Source src) {
    switch (src) {
    case ImageSourceParams::Source::File: return QStringLiteral("file");
    case ImageSourceParams::Source::Folder: return QStringLiteral("folder");
    case ImageSourceParams::Source::Camera: break;
    }
    return QStringLiteral("camera");
}
}
const QVector<abi::ParamSpec>& ImageSourceParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec gray;
        gray.strKey = QStringLiteral("toGray");
        gray.strLabel = QStringLiteral("转灰度");
        gray.tier = abi::ParamTier::Field;
        gray.strGroup = QStringLiteral("采集");
        gray.type = abi::ParamType::Bool;
        gray.varDefault = true;
        gray.strTip = QStringLiteral("多通道相机图转单通道灰度；S1 的四个算子都只吃灰度");
        // 20260908 ZJH 来源：枚举值是英文键（进方案 JSON），显示文字中文；缺省相机采集，与老方案行为一致
        abi::ParamSpec src;
        src.strKey = QStringLiteral("source");
        src.strLabel = QStringLiteral("图像来源");
        src.tier = abi::ParamTier::Field;
        src.strGroup = QStringLiteral("采集");
        src.type = abi::ParamType::Enum;
        src.lstEnumText = {QStringLiteral("相机采集"), QStringLiteral("单张图片"), QStringLiteral("图片文件夹")};
        src.lstEnumValue = {QStringLiteral("camera"), QStringLiteral("file"), QStringLiteral("folder")};
        src.varDefault = QStringLiteral("camera");
        src.strTip = QStringLiteral("相机采集：用相机（或模拟相机）送来的帧；单张图片：每轮都用下面那张盘上的图；图片文件夹：扫目录里的图逐张回放、每轮进一张、放完循环。后两种忽略相机帧像素，改完立即生效不重装");
        // 20260908 ZJH 图片路径：只在单张图片下显示（PropertyModel::isVisible 按 strDependKey/lstShowWhen 判）；
        // 原样存字符串、读图时才展开 ${VAR}，方案文件里可以写 ${HALCONEXAMPLES}/... 这种可搬机器的路径
        abi::ParamSpec file;
        file.strKey = QStringLiteral("imageFile");
        file.strLabel = QStringLiteral("图片路径");
        file.tier = abi::ParamTier::Field;
        file.strGroup = QStringLiteral("采集");
        file.type = abi::ParamType::Text;
        file.varDefault = QString();
        file.strDependKey = QStringLiteral("source");
        file.lstShowWhen = {QStringLiteral("file"), QStringLiteral("folder")};   // 20260908 ZJH 单张图片=文件路径，图片文件夹=目录路径
        file.strTip = QStringLiteral("单张图片：图片文件（png/bmp/jpg/tif）；图片文件夹：目录路径。支持 ${HALCONEXAMPLES} 这类环境变量；用「浏览…」直接选");
        // 20260908 ZJH 浏览按钮：Button 类型不带值，界面层（EditorWindow::onPropButton）按键名 pickImage 弹文件框，
        // 选中后经 setParam 写进 imageFile——与「训练」按钮同一套机制，算子这边只是把它声明出来让面板显示
        abi::ParamSpec pick;
        pick.strKey = QStringLiteral("pickImage");
        pick.strLabel = QStringLiteral("浏览…");
        pick.tier = abi::ParamTier::Field;
        pick.strGroup = QStringLiteral("采集");
        pick.type = abi::ParamType::Button;
        pick.strDependKey = QStringLiteral("source");
        pick.lstShowWhen = {QStringLiteral("file"), QStringLiteral("folder")};
        pick.strTip = QStringLiteral("弹出选择框（单张图片选文件、文件夹选目录），选中的路径写入「图片路径」");
        return QVector<abi::ParamSpec>{gray, src, file, pick};
    }();
    return s_vecSpecs;
}
bool ImageSourceParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(specs(), checked, pErr)) return false;   // 20260908 ZJH validate 已保证 source 在枚举表内、缺键填缺省
    m_bToGray = checked.value(QStringLiteral("toGray")).toBool();
    m_source = sourceFromKey(checked.value(QStringLiteral("source")).toString());
    m_strImageFile = checked.value(QStringLiteral("imageFile")).toString();
    return true;
}
void ImageSourceParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("toGray"), m_bToGray);
    o.insert(QStringLiteral("source"), keyFromSource(m_source));
    o.insert(QStringLiteral("imageFile"), m_strImageFile);
}
void ImageSourceParams::fromJson(const QJsonObject& o) {
    m_bToGray = o.value(QStringLiteral("toGray")).toBool(true);
    // 20260908 ZJH 老方案没有这两个键：缺省相机采集 + 空路径，与加功能前完全一致
    m_source = sourceFromKey(o.value(QStringLiteral("source")).toString());
    m_strImageFile = o.value(QStringLiteral("imageFile")).toString();
}
}
