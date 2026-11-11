#include "ImageSourceParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处
namespace quartz::tools {
namespace {
// 20260908 ZJH 枚举键 → Source：只认 file/folder，其余（含缺键、老方案）一律相机采集
ImageSourceParams::Source sourceFromKey(const QString& strKey) {
    if (strKey == QStringLiteral("file")) return ImageSourceParams::Source::File;  // 20261031 ZJH 单张图片
    if (strKey == QStringLiteral("folder")) return ImageSourceParams::Source::Folder;  // 20261031 ZJH 图片文件夹
    return ImageSourceParams::Source::Camera;  // 20261031 ZJH 其余（含缺键、老方案）按相机采集
}
// 20261031 ZJH 来源枚举换回存盘用的英文键
QString keyFromSource(ImageSourceParams::Source src) {
    switch (src) {  // 20261031 ZJH 按来源分派
    case ImageSourceParams::Source::File: return QStringLiteral("file");  // 20261031 ZJH 单张图片
    case ImageSourceParams::Source::Folder: return QStringLiteral("folder");  // 20261031 ZJH 图片文件夹
    case ImageSourceParams::Source::Camera: break;                        // 20261031 ZJH 相机：走到下面的缺省键
    }
    return QStringLiteral("camera");  // 20261031 ZJH 相机采集的键
}
}
// 20261031 ZJH 图像源的参数规格表，进程内只建一次
const QVector<abi::ParamSpec>& ImageSourceParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时由下面的 lambda 构造，之后复用
        abi::ParamSpec gray;  // 20261031 ZJH 「转灰度」参数
        gray.strKey = QStringLiteral("toGray");             // 20261031 ZJH 参数键
        gray.strLabel = QStringLiteral("转灰度");              // 20261031 ZJH 界面显示名
        gray.tier = abi::ParamTier::Field;                  // 20261031 ZJH 现场档
        gray.strGroup = QStringLiteral("采集");               // 20261031 ZJH 归在「采集」组
        gray.type = abi::ParamType::Bool;                   // 20261031 ZJH 开关
        gray.varDefault = true;  // 20261031 ZJH 缺省转灰度
        gray.strTip = QStringLiteral("多通道相机图转单通道灰度；S1 的四个算子都只吃灰度");  // 20261031 ZJH 悬停说明
        // 20260908 ZJH 来源：枚举值是英文键（进方案 JSON），显示文字中文；缺省相机采集，与老方案行为一致
        abi::ParamSpec src;
        src.strKey = QStringLiteral("source");                       // 20261031 ZJH 参数键
        src.strLabel = QStringLiteral("图像来源");                       // 20261031 ZJH 界面显示名
        src.tier = abi::ParamTier::Field;  // 20261031 ZJH 现场档
        src.strGroup = QStringLiteral("采集");  // 20261031 ZJH 归在「采集」组
        src.type = abi::ParamType::Enum;      // 20261031 ZJH 三选一
        // 20261031 ZJH 界面显示文字，次序与下一行的取值一一对应
        src.lstEnumText = {QStringLiteral("相机采集"), QStringLiteral("单张图片"), QStringLiteral("图片文件夹")};
        // 20261031 ZJH 存盘取值（英文键）
        src.lstEnumValue = {QStringLiteral("camera"), QStringLiteral("file"), QStringLiteral("folder")};
        src.varDefault = QStringLiteral("camera");  // 20261031 ZJH 缺省相机采集，与老方案一致
        // 20261031 ZJH 悬停说明：三种来源各自取什么图
        src.strTip = QStringLiteral("相机采集：用相机（或模拟相机）送来的帧；单张图片：每轮都用下面那张盘上的图；图片文件夹：扫目录里的图逐张回放、每轮进一张、放完循环。后两种忽略相机帧像素，改完立即生效不重装");
        // 20260908 ZJH 图片路径：只在单张图片下显示（PropertyModel::isVisible 按 strDependKey/lstShowWhen 判）；
        // 原样存字符串、读图时才展开 ${VAR}，方案文件里可以写 ${HALCONEXAMPLES}/... 这种可搬机器的路径
        abi::ParamSpec file;
        file.strKey = QStringLiteral("imageFile");  // 20261031 ZJH 参数键
        file.strLabel = QStringLiteral("图片路径");     // 20261031 ZJH 界面显示名
        file.tier = abi::ParamTier::Field;          // 20261031 ZJH 现场档
        file.strGroup = QStringLiteral("采集");       // 20261031 ZJH 归在「采集」组
        // 20260918 ZJH P2（用户 09-18 对照 XXVision）：路径参数改 File 型——属性表给「文本框 + 浏览…」。
        // **单张图片选文件、图片文件夹选目录**这件事由 PropertyModel::reload 按本节点的 source 现改成 Folder
        // （ParamSpec 是算子的静态声明，同一个键的类型不能随另一个参数的取值变，那会让主从两端的参数签名对不上）。
        // 原来那个叫 pickImage 的 Button 特例（界面层按键名弹文件框）随之删除：路径参数自带浏览按钮了
        file.type = abi::ParamType::File;
        // 20261031 ZJH 浏览文件框的过滤器：常见图像格式，另给「所有文件」
        file.strFileFilter = QStringLiteral("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)");
        file.varDefault = QString();  // 20261031 ZJH 缺省空路径
        file.strDependKey = QStringLiteral("source");  // 20261031 ZJH 显隐跟着「图像来源」走
        file.lstShowWhen = {QStringLiteral("file"), QStringLiteral("folder")};   // 20260908 ZJH 单张图片=文件路径，图片文件夹=目录路径
        // 20261031 ZJH 悬停说明：两种来源各填什么、可以写环境变量
        file.strTip = QStringLiteral("单张图片：图片文件（png/bmp/jpg/tif）；图片文件夹：目录路径。支持 ${HALCONEXAMPLES} 这类环境变量；用「浏览…」直接选");
        // 20260918 ZJH P2：原 pickImage 按钮已删（用户 09-18 对照 XXVision）——「图片路径」本身是 File/Folder 型，
        // 属性表会给它一个「浏览…」，不必再单列一个只为弹文件框而存在的假参数
        // 20260909 ZJH U1-e A（设计 §3.2）：帧率。文件/文件夹来源的工位不开相机（用户 09-09 决策），节拍改由
        // 工位内部的 FrameClock 给，出帧频率就是这一项。与 imageFile/pickImage 同一条显示规则（strDependKey=source，
        // 只在 file/folder 下显示）——相机来源下节拍来自相机，这一项摆出来只会让人以为能改相机帧率。
        // 范围 0.1–200：下界不取 0，0 fps 等于工位永不出帧（安静地不工作，spec §2 原则 3 的红线）；
        // 上界 200 是一个远高于任何现场回放需求、又能挡住手滑输入 100000 的数量级闸门。1 位小数：0.5 fps
        // 这类慢放需求要表达得出来，再细就没有现场意义了
        abi::ParamSpec fps;
        fps.strKey = QStringLiteral("fps");  // 20261031 ZJH 参数键
        fps.strLabel = QStringLiteral("帧率");  // 20261031 ZJH 界面显示名
        fps.tier = abi::ParamTier::Field;     // 20261031 ZJH 现场档
        fps.strGroup = QStringLiteral("采集");  // 20261031 ZJH 归在「采集」组
        fps.type = abi::ParamType::Double;    // 20261031 ZJH 小数
        fps.varDefault = 10.0;                // 20261031 ZJH 缺省 10 fps
        fps.varMin = 0.1;                     // 20261031 ZJH 下限 0.1（不取 0，免得工位永不出帧）
        fps.varMax = 200.0;                   // 20261031 ZJH 上限 200，挡住手滑输入的大数
        fps.nDecimals = 1;                    // 20261031 ZJH 一位小数
        fps.strSuffix = QStringLiteral("fps");  // 20261031 ZJH 单位后缀
        fps.strDependKey = QStringLiteral("source");  // 20261031 ZJH 显隐跟着「图像来源」走
        fps.lstShowWhen = {QStringLiteral("file"), QStringLiteral("folder")};  // 20261031 ZJH 只在文件 / 文件夹来源下显示
        fps.strTip = QStringLiteral("文件/文件夹来源时工位内部节拍器的出帧频率（连续模式）；软触发模式忽略");    // 20261031 ZJH 悬停说明
        // 20260929 ZJH M9 C6c：帧序号。多帧采集工位一次触发拍一组（N 帧合成一个多通道帧），这里挑第几帧（0 起）；-1 = 整组多通道
        // （给要多通道输入的节点）。普通工位保持 0；> 0 放在单帧工位上会报错说清。只在相机来源下显示（文件 / 文件夹来源没有帧组）
        abi::ParamSpec idx;
        idx.strKey = QStringLiteral("frameIndex");  // 20261031 ZJH 参数键
        idx.strLabel = QStringLiteral("帧序号");       // 20261031 ZJH 界面显示名
        idx.tier = abi::ParamTier::Field;           // 20261031 ZJH 现场档
        idx.strGroup = QStringLiteral("采集");        // 20261031 ZJH 归在「采集」组
        idx.type = abi::ParamType::Int;             // 20261031 ZJH 整数
        idx.varDefault = 0;  // 20261031 ZJH 缺省第一帧
        idx.varMin = -1;     // 20261031 ZJH 下限 −1 = 整组多通道
        idx.varMax = 63;     // 20261031 ZJH 上限 63
        idx.strDependKey = QStringLiteral("source");  // 20261031 ZJH 显隐跟着「图像来源」走
        idx.lstShowWhen = {QStringLiteral("camera")};  // 20261031 ZJH 只在相机来源下显示
        idx.strTip = QStringLiteral("多帧采集工位：取这一组里的第几帧（0 起，-1 = 整组多通道）；普通工位保持 0");  // 20261031 ZJH 悬停说明
        // 20261026 ZJH P2-c1（裁定 P2c-4）：相机——多相机工位里这个图像源读哪台的帧（工位相机之一）；空 = 工位第一台。只在相机来源下显示
        abi::ParamSpec cam;
        cam.strKey = QStringLiteral("camera");                // 20261026 ZJH 方案 JSON 里的键
        cam.strLabel = QStringLiteral("相机");                 // 20261026 ZJH 属性表上的名字
        cam.tier = abi::ParamTier::Field;                     // 20261026 ZJH 现场层就看得见
        cam.strGroup = QStringLiteral("采集");                 // 20261026 ZJH 与来源、帧序号同一组
        cam.type = abi::ParamType::Text;                      // 20261026 ZJH 相机名（P2-c3 图像源页给下拉）
        cam.varDefault = QString();                           // 20261026 ZJH 空 = 工位第一台
        cam.strDependKey = QStringLiteral("source");          // 20261026 ZJH 显隐跟着「图像来源」走
        // 20261111 ZJH P4 评审 I2：读文件 / 文件夹时也要能填——多相机工位里「这些图是哪台相机拍的」决定用哪台相机的标定换算毫米（不填就无法换算，不借主相机的）
        cam.lstShowWhen = {QStringLiteral("camera"), QStringLiteral("file"), QStringLiteral("folder")};
        cam.strTip = QStringLiteral("多相机工位：相机来源 = 读哪台相机的图（工位相机之一），空 = 工位第一台；读文件 / 文件夹 = 这些图是哪台相机拍的"
                                    "（决定用哪台相机的标定换算毫米，不填就无法换算）。单相机工位留空");  // 20261031 ZJH 悬停说明（20261111 ZJH P4 评审 I2：读盘也要填）
        // 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：调机图——编辑器调机时钉住的那张图，
        // 编辑器的换图按钮（上一张 / 下一张 / 从文件打开 / 用最新一帧）写它，记进配方（换型跟着换）。**算子与产线都不读它**（applyParams 只存值）。
        // 盘上的图存绝对路径；相机帧存成配方资产、这里存 assets/… 相对路径（另存配方按 assets/ 前缀拷走）。
        // Hidden：属性表与工作区不摆（由按钮写）；File 型：粘贴参数时按文件类不跨节点粘。追加在末尾（既有规格的次序不动）
        abi::ParamSpec setup;
        setup.strKey = QStringLiteral("setupImage");     // 20261102 ZJH 参数键
        setup.strLabel = QStringLiteral("调机图");          // 20261102 ZJH 显示名（配方对比里用）
        setup.tier = abi::ParamTier::Hidden;             // 20261102 ZJH 不上属性表
        setup.strGroup = QStringLiteral("采集");           // 20261102 ZJH 归在「采集」组
        setup.type = abi::ParamType::File;               // 20261102 ZJH 路径（文件类）
        setup.varDefault = QString();                    // 20261102 ZJH 缺省空：没钉过
        // 20261102 ZJH 悬停说明（配方对比等处会显示）
        setup.strTip = QStringLiteral("调机时钉住的那张图：编辑器的换图按钮写，产线运行不读。盘上的图存绝对路径，相机帧存成配方资产 assets/…");
        return QVector<abi::ParamSpec>{gray, src, file, fps, idx, cam, setup};   // 20261102 ZJH 七条规格按界面显示顺序（调机图追加在末尾）
    }();
    return s_vecSpecs;  // 20261031 ZJH 交回静态规格表
}
// 20261031 ZJH 校验并读进成员，校验不过时成员一个都不改
bool ImageSourceParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;  // 20261031 ZJH 校验会钳位、填缺省，在副本上做
    if (!validateParams(specs(), checked, pErr, "ImageSource")) return false;   // 20260908 ZJH validate 已保证 source 在枚举表内、缺键填缺省
    m_bToGray = checked.value(QStringLiteral("toGray")).toBool();               // 20261031 ZJH 转灰度开关
    m_source = sourceFromKey(checked.value(QStringLiteral("source")).toString());  // 20261031 ZJH 来源键换成枚举
    m_strImageFile = checked.value(QStringLiteral("imageFile")).toString();        // 20261031 ZJH 图片路径（原样，不展开）
    m_dFps = checked.value(QStringLiteral("fps")).toDouble();   // 20260909 ZJH validate 已按 [0.1,200] 钳过、缺键已填缺省 10
    m_nFrameIndex = checked.value(QStringLiteral("frameIndex")).toInt();   // 20260929 ZJH M9 C6c：validate 已钳到 [-1,63]、缺键填 0
    m_strCamera = checked.value(QStringLiteral("camera")).toString().trimmed();   // 20261026 ZJH P2-c1：缺键填空（= 主帧）
    m_strSetupImage = checked.value(QStringLiteral("setupImage")).toString();      // 20261102 ZJH 钉图 P1：缺键填空（没钉过）；只存值，跑图不读
    return true;  // 20261031 ZJH 校验通过并已读入
}
// 20261031 ZJH 成员写回 JSON，键与规格一致
void ImageSourceParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("toGray"), m_bToGray);  // 20261031 ZJH 转灰度开关
    o.insert(QStringLiteral("source"), keyFromSource(m_source));  // 20261031 ZJH 来源写回英文键
    o.insert(QStringLiteral("imageFile"), m_strImageFile);        // 20261031 ZJH 图片路径（原样）
    o.insert(QStringLiteral("fps"), m_dFps);                 // 20261031 ZJH 帧率
    o.insert(QStringLiteral("frameIndex"), m_nFrameIndex);   // 20260929 ZJH M9 C6c
    if (!m_strCamera.isEmpty()) o.insert(QStringLiteral("camera"), m_strCamera);   // 20261026 ZJH P2-c1：没设不写（老方案存盘逐字节不变）
    if (!m_strSetupImage.isEmpty()) o.insert(QStringLiteral("setupImage"), m_strSetupImage);   // 20261102 ZJH 钉图 P1：没钉过不写（老方案存盘逐字节不变）
}
// 20261031 ZJH 从 JSON 读回成员，缺键按缺省
void ImageSourceParams::fromJson(const QJsonObject& o) {
    m_bToGray = o.value(QStringLiteral("toGray")).toBool(true);                    // 20261031 ZJH 缺键按开
    // 20260908 ZJH 老方案没有这两个键：缺省相机采集 + 空路径，与加功能前完全一致
    m_source = sourceFromKey(o.value(QStringLiteral("source")).toString());
    m_strImageFile = o.value(QStringLiteral("imageFile")).toString();              // 20261031 ZJH 缺键为空路径
    // 20260909 ZJH 老方案没有 fps 键：回到缺省 10，与加这个参数之前的行为一致（那时装配器也是按 10 fps 之外的
    // 相机节拍在跑，这里只保证"缺键不会变成 0 fps"这条底线）
    m_dFps = o.value(QStringLiteral("fps")).toDouble(10.0);
    m_nFrameIndex = o.value(QStringLiteral("frameIndex")).toInt(0);   // 20260929 ZJH M9 C6c：老方案没有这个键 = 第一帧（单帧工位就是那一帧）
    m_strCamera = o.value(QStringLiteral("camera")).toString().trimmed();   // 20261026 ZJH P2-c1：老方案没有这个键 = 主帧
    m_strSetupImage = o.value(QStringLiteral("setupImage")).toString();     // 20261102 ZJH 钉图 P1：老方案没有这个键 = 没钉过
}
}
