#include "ImageSourceParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处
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
        // 20260909 ZJH U1-e A（设计 §3.2）：帧率。文件/文件夹来源的工位不开相机（用户 09-09 决策），节拍改由
        // 工位内部的 FrameClock 给，出帧频率就是这一项。与 imageFile/pickImage 同一条显示规则（strDependKey=source，
        // 只在 file/folder 下显示）——相机来源下节拍来自相机，这一项摆出来只会让人以为能改相机帧率。
        // 范围 0.1–200：下界不取 0，0 fps 等于工位永不出帧（安静地不工作，spec §2 原则 3 的红线）；
        // 上界 200 是一个远高于任何现场回放需求、又能挡住手滑输入 100000 的数量级闸门。1 位小数：0.5 fps
        // 这类慢放需求要表达得出来，再细就没有现场意义了
        abi::ParamSpec fps;
        fps.strKey = QStringLiteral("fps");
        fps.strLabel = QStringLiteral("帧率");
        fps.tier = abi::ParamTier::Field;
        fps.strGroup = QStringLiteral("采集");
        fps.type = abi::ParamType::Double;
        fps.varDefault = 10.0;
        fps.varMin = 0.1;
        fps.varMax = 200.0;
        fps.nDecimals = 1;
        fps.strSuffix = QStringLiteral("fps");
        fps.strDependKey = QStringLiteral("source");
        fps.lstShowWhen = {QStringLiteral("file"), QStringLiteral("folder")};
        fps.strTip = QStringLiteral("文件/文件夹来源时工位内部节拍器的出帧频率（连续模式）；软触发模式忽略");
        return QVector<abi::ParamSpec>{gray, src, file, pick, fps};
    }();
    return s_vecSpecs;
}
bool ImageSourceParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!validateParams(specs(), checked, pErr, "ImageSource")) return false;   // 20260908 ZJH validate 已保证 source 在枚举表内、缺键填缺省
    m_bToGray = checked.value(QStringLiteral("toGray")).toBool();
    m_source = sourceFromKey(checked.value(QStringLiteral("source")).toString());
    m_strImageFile = checked.value(QStringLiteral("imageFile")).toString();
    m_dFps = checked.value(QStringLiteral("fps")).toDouble();   // 20260909 ZJH validate 已按 [0.1,200] 钳过、缺键已填缺省 10
    return true;
}
void ImageSourceParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("toGray"), m_bToGray);
    o.insert(QStringLiteral("source"), keyFromSource(m_source));
    o.insert(QStringLiteral("imageFile"), m_strImageFile);
    o.insert(QStringLiteral("fps"), m_dFps);
}
void ImageSourceParams::fromJson(const QJsonObject& o) {
    m_bToGray = o.value(QStringLiteral("toGray")).toBool(true);
    // 20260908 ZJH 老方案没有这两个键：缺省相机采集 + 空路径，与加功能前完全一致
    m_source = sourceFromKey(o.value(QStringLiteral("source")).toString());
    m_strImageFile = o.value(QStringLiteral("imageFile")).toString();
    // 20260909 ZJH 老方案没有 fps 键：回到缺省 10，与加这个参数之前的行为一致（那时装配器也是按 10 fps 之外的
    // 相机节拍在跑，这里只保证"缺键不会变成 0 fps"这条底线）
    m_dFps = o.value(QStringLiteral("fps")).toDouble(10.0);
}
}
