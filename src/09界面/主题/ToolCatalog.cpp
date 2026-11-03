#include "ToolCatalog.h"
#include "IconNames.h"        // 20261028 ZJH P3-z：类别图标名（kCat* 等）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260906 ZJH 静态目录表（U1 设计 §8）：16 条（20260913 M2-T1 位置修正、M6a 预处理与几何校正），类型名以各插件 staticTypeName() 为准、逐条核对过
// （src/06检测工具 下的子目录各暴露一个 staticTypeName，另外 3 个子目录——PLC读/PLC写/存图——
// 不实现 ITool、不进 ToolRegistry，不在此表里）。声明顺序即「工具箱顺序」：采集 → 定位 → 测量 → 读码识别 → 判定 → 模板，
// all() 直接原样返回，不再另排序。函数内 static 只构造一次，QVector<ToolInfo> 用聚合初始化（ToolInfo 是聚合类型）
const QVector<ToolInfo>& catalogTable() {
    static const QVector<ToolInfo> table = {  // 20261031 ZJH 函数内静态表，只在第一次调用时构造
        // 20261031 ZJH 每条依次是：注册名、显示名、类别、缺省隐藏、目的表、一句说明、搜索别名
        { QStringLiteral("ImageSource"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图像源")),   ToolCategory::Acquire,  false,
          {ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "从相机或文件取一张图，是每条流程的第一步")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "取图")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "相机")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图像"))} },
        // 20260913 ZJH M6a：预处理。归「采集」类——与图像源同处链条最前端、产出的是图而不是测量读数
        { QStringLiteral("Preprocess"),  QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "预处理")),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Color}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "先把图滤一滤：去噪、增强对比、帧平均")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "滤波")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "去噪")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "增强")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "反相")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "增益")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "偏移")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "转8位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "灰度区间")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Invert")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Brightness")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Convert Pixel Type")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Scale Gray Range")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Adapt Brightness"))} },
        { QStringLiteral("Rectify"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "几何校正")), ToolCategory::Acquire,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把镜头畸变或斜拍的图拉直，量尺寸前先做")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "畸变")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拉直")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "校正")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "标定校正")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "去畸变")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "校正图像")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Rectify Image"))} },
        // 20260916 ZJH M6e P1：表面纹理。与预处理同列——主产物是一张图；区别是它专治「背景把缺陷淹了」
        { QStringLiteral("SurfaceTexture"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "表面纹理")), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Color}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "压掉周期纹理/渐变照明让缺陷凸出来，顺带量表面花不花")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "纹理")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "傅里叶")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "带通")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "顶帽")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "共生矩阵")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "网纹"))} },
        // 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision）：五个通用图像节点。都归「采集」——
        // 主产物是一张图、处在链条前端，与预处理/几何校正/表面纹理同列
        { QStringLiteral("Binarize"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "二值化")),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "按阈值把图分成黑白两块，顺带给出前景占多少")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "阈值")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "分割")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "大津")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "黑白")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "覆盖率"))} },
        { QStringLiteral("ImageMath"),   QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图像运算")), ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "两张图相减/相加/相乘：有无检测、异物比对、按掩模只留一块")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "相减")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "差分")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "掩模")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "有无")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "两张图"))} },
        { QStringLiteral("ImageTransform"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图像变换")), ToolCategory::Acquire, false,
          {ToolPurpose::Position, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "相机装歪了转回来、装反了镜像回来、整幅缩小提速、梯形拉成矩形")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "旋转")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "镜像")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "翻转")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "缩放")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "透视")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拉正")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拼接")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拼图")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Tile"))} },
        { QStringLiteral("EdgeImage"),   QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "边缘图")),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把图变成边缘图给下游用，边缘占比还能直接判表面花没花")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "边缘")), QStringLiteral("Sobel"), QStringLiteral("Canny"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "梯度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "轮廓"))} },
        { QStringLiteral("ColorExtract"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "颜色提取")), ToolCategory::Acquire, false,
          {ToolPurpose::Color, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "彩色图专用：取一个通道，或按参考色挑出某个颜色的区域")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "颜色")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "彩色")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "色差")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "饱和度")), QStringLiteral("HSV"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "线序")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "混料")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拆通道")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "三通道")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "转灰度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "RGB")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Get Color Channels")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Grayscale"))} },
        // 20260923 ZJH 用户 09-22 点名的两个：现场工件有高低差，直接拍会一边亮一边暗、
        // 或者一部分清晰一部分糊，阈值怎么调都顾此失彼。这两个算法各治一头，都归「采集」——
        // 主产物是**一张拉平了的图**，下游把自己的输入图键指过来接着检测
        { QStringLiteral("PhotometricStereo"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "光度立体")), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "换几个方向的光各拍一张，算出表面法线；反照率图把高低差造成的明暗整片抹平，只剩材质与缺陷")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "光度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "立体")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "法线")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "反照率")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "高低差")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "压痕")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "凹凸")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "多光源"))} },
        { QStringLiteral("DepthOfFieldFusion"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "景深融合")), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "不同对焦距离各拍一张，逐像素挑最清晰的那层拼成处处清晰的图，顺带给一张深度图")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "景深")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "融合")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "对焦")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "清晰")), QStringLiteral("EDOF"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "高低差")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Z扫描")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "深度"))} },
        // 20260923 ZJH 与景深融合摆在一起，因为**用户最容易把两者搞混**（09-23 就问了）：
        // 这个是单张图上的锐化/反卷积，那个要多张不同对焦面。说明里把这条界线写死
        { QStringLiteral("Deblur"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "去模糊")), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "单张图上锐化或反卷积：能救整张有点发软的图；救不了「这块清楚那块糊」，那要景深融合")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "去模糊")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "锐化")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "反卷积")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "维纳")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "清晰")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "发软")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "运动模糊")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拖影")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "散焦"))} },
        // 20260920 ZJH 用户 09-20：显示名从「形状匹配」改成「轮廓匹配」。本算子调的是
        // create/train/find_generic_shape_model，HALCON 官方归在 Matching / Shape-Based，匹的是**边缘梯度轮廓**。
        // 国产两家（创科 CKVisionBuilder、奥普特 Smart3）都叫「轮廓匹配」，海康叫「模板匹配（轮廓匹配）」——
        // 从那边转过来的工程师在工具箱里搜「轮廓」找不到东西。**类型键 ShapeMatch 一个字都不改**：
        // 它进方案文件、进主从参数签名，改了老方案全部失效。
        // 关键词把「形状」「轮廓」「PatMax」「shape」都收进去：搜哪个词都能找到同一个工具
        // 20260923 ZJH 三个匹配算子归到「匹配」分类并排（用户 09-22 建议②）。
        // **说明一律改成"什么时候选它"而不是"它是什么"**——用户站在三个都叫"匹配"的工具前面时，
        // 要做的决定是"该用哪个"，而"按模板轮廓找零件"这种话三个都能套，等于没说。
        { QStringLiteral("ShapeMatch"),  QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "轮廓匹配")), ToolCategory::Match,   false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "三个匹配里的首选：按边缘轮廓找，抗光照变化、能缩放、件被挡住一部分也找得到")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "轮廓")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "形状")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "模板")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "匹配")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "定位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "有无")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "角度")), QStringLiteral("PatMax"), QStringLiteral("shape")} },
        // 20260916 ZJH M6e P4：NCC 灰度匹配。与形状匹配并列——书表 11.1：失焦、轻微形变、纹理件选它；会缩放、有遮挡选形状匹配
        { QStringLiteral("NccMatch"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "灰度匹配")), ToolCategory::Match,   false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图失焦发糊、或表面是纹理没有清晰边缘时改用它；代价是不抗遮挡、不抗大幅缩放")), {QStringLiteral("NCC"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "相关")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "灰度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "模板")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "失焦")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "纹理")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "模糊"))} },
        // 20260916 ZJH M6e P5：形变匹配。件会弯/胀选局部形变（带变形轮廓），平面斜看选透视形变（单应），纹理件要快选描述符
        { QStringLiteral("DeformableMatch"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "形变匹配")), ToolCategory::Match, false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "件本身会弯会胀（软包、皮革、薄膜），或相机斜着看平面时才用它；比前两个慢不少")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "形变")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "透视")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "描述符")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "单应")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "弯曲")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "软包")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "皮革"))} },
        { QStringLiteral("FitLine"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拟合直线")), ToolCategory::Locate,   false,
          // 20260918 ZJH 用户按康耐视的叫法找「找线 / FindLine」找不到这个节点（它叫拟合直线、归定位）：别名补上，搜索框输 找线/找直线/FindLine 都能命中
          {ToolPurpose::Position, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "沿边缘找一条直线（多卡尺 + 拟合），得到位置、角度与直线度")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "直线")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找线")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找直线")), QStringLiteral("FindLine"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "边")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "角度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "直线度"))} },
        // 20260913 ZJH M2-T1：位置修正。归「定位」类——与形状匹配/拟合直线同样是「产出位置信息供别人用」
        { QStringLiteral("Fixture"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "位置修正")), ToolCategory::Locate,   false,
          {ToolPurpose::Logic, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "零件偏了就把后面所有测量框一起挪过去")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "修正")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "跟随")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "基准"))} },
        { QStringLiteral("Caliper"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "卡尺")),     ToolCategory::Measure,  false,
          {ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "量两条边之间的距离：宽度、间距、台阶")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "宽度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "间距")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "距离")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "边距"))} },
        // 20260913 ZJH M6b：卡尺阵列。紧挨单卡尺排——两者是「这一处是多少」与「这一条上均匀不均匀」的分工
        { QStringLiteral("CaliperArray"),QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "卡尺阵列")), ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Defect}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "沿一圈或一段量很多处壁厚/间距，看均不均匀")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "壁厚")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "均匀")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "阵列"))} },
        { QStringLiteral("FindCircle"),  QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找圆")),     ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "量圆的直径与圆心，也能判圆度")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "直径")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "圆心")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "圆度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "半径")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "圆"))} },
        // 20260913 ZJH M6b：找椭圆/找矩形/找顶点（A-11），紧挨找圆排——四个都是「按期望几何去量一个形状」
        { QStringLiteral("FindEllipse"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找椭圆")),   ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "量椭圆的长短轴与中心")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "椭圆")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "长轴")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "短轴"))} },
        { QStringLiteral("FindRect"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找矩形")),   ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "量矩形的长宽与中心、角度")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "矩形")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "长宽")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "方"))} },
        { QStringLiteral("FindCorner"),  QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找顶点")),   ToolCategory::Measure,  false,
          {ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "两条边求交点，定一个角的位置与夹角")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "顶点")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "角点")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "交点")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "夹角"))} },
        { QStringLiteral("Blob"),        QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "斑点")),     ToolCategory::Measure,  false,
          {ToolPurpose::Presence, ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "数亮斑/暗斑：有几个、多大、在哪")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "斑点")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "连通域")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "面积")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "个数")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "污点"))} },
        { QStringLiteral("Gray"),        QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "浓淡检测")), ToolCategory::Measure,  false,
          {ToolPurpose::Color, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "看一块区域的平均亮度，判有没有、够不够亮")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "灰度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "亮度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "浓淡")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "均值"))} },
        // 20260913 ZJH M6c：轮廓缺陷（A-17）。紧挨斑点/浓淡排——三者都是「这一片对不对」而不是「这是多少」
        { QStringLiteral("ContourDefect"),QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "轮廓缺陷")), ToolCategory::Measure,  false,
          {ToolPurpose::Defect}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "实测轮廓与理想线/圆/椭圆的偏差：崩边、毛刺、缺口各在哪、多深")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "轮廓")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "崩边")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "毛刺")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "缺口")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "缺陷"))} },
        // 20260913 ZJH M6c：差分比对（A-22）。排在轮廓缺陷之后——三档判据来源依次是
        // 几何（轮廓缺陷）、邻域（斑点的局部对比度档）、样本（本节点），由弱到强依赖先验
        { QStringLiteral("VariationCompare"),QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "差分比对")), ToolCategory::Measure,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "教几张好图建方差模型，逐像素比出印刷/图案上哪里不一样")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "差分")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "比对")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "印刷")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "图案")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "示教"))} },
        // 20260914 ZJH A-46：成像质量闸门。放在检测类里但它判的是「这一帧能不能用」：削顶/压黑/清晰度/对比度
        // 20260916 ZJH M6e P2：划痕。与轮廓缺陷/斑点并列——第三种缺陷形状：细长
        { QStringLiteral("ScratchLines"),QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "划痕")), ToolCategory::Measure,  false,
          {ToolPurpose::Defect}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "找细长的划痕/裂纹/拉丝：几条、多长、多宽")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "划痕")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "裂纹")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拉丝")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "线状")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "跳线"))} },
        { QStringLiteral("ImageQuality"),QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "成像质量")), ToolCategory::Measure,  false,
          {ToolPurpose::Presence, ToolPurpose::Color}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "这一帧拍得能不能用：过曝削顶、欠曝压黑、离焦、对比度")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "成像")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "曝光")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "过曝")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "离焦")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "清晰度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "对比度"))} },
        { QStringLiteral("GeoCalc"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "几何运算")), ToolCategory::Measure,  false,
          {ToolPurpose::Logic, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拿前面测出的点线圆再算：距离、角度、平行度")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "几何")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "距离")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "角度")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "平行")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "垂直")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "中点"))} },
        // 20260913 ZJH M5-T3：像素转物理（A-19）。归「测量」类——它产出的是一个带单位的读数并按物理单位判上下限，
        // 与卡尺/找圆同类；归「输出」不合适，输出类是把结果送出去（PLC、存图）
        { QStringLiteral("PixelToPhysical"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "像素转物理")), ToolCategory::Measure, false,
          {ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把像素读数换成毫米，按物理单位判上下限")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "毫米")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "单位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "标定")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "物理"))} },
        { QStringLiteral("BarCode"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "一维码")),   ToolCategory::Code,     false,
          {ToolPurpose::Code}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "读一维条码")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "条码")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "一维码")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "条形码"))} },
        { QStringLiteral("DataCode"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "二维码")),   ToolCategory::Code,     false,
          {ToolPurpose::Code}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "读二维码（QR / DataMatrix）")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "二维码")), QStringLiteral("QR"), QStringLiteral("DM"), QStringLiteral("DataMatrix")} },
        // 20261027 ZJH A1：OCR 归「AI」类（深度 OCR 是它的一个引擎；传统字体照旧）
        { QStringLiteral("Ocr"),         QStringLiteral("OCR"),      ToolCategory::Ai,       false,
          // 20260930 ZJH P8b：OCV 是 OCR 的一个开关（裁定 P8-d），说明与别名里写上，搜「OCV / 字模 / 印刷质量」找得到它
          // 20261027 ZJH A1：说明与别名加「深度 OCR」（搜「AI / 深度」找得到它）
          {ToolPurpose::Text}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "识别印刷字符（传统字体，或免训练的深度 OCR）；开「字模比对」再逐字查印刷质量（缺笔、多墨、糊字）")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "字符")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "文字")), QStringLiteral("OCR"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "识别")),
                                QStringLiteral("OCV"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "字模")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "印刷质量")),
                                QStringLiteral("AI"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "深度")), QStringLiteral("Deep OCR")} },
        { QStringLiteral("Judge"),       QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "判定")),     ToolCategory::Judge,    false,
          {ToolPurpose::Logic}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把前面各项结果合成一个总判定 OK/NG")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "判定")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "合格")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "总判"))} },
        // 20260927 ZJH ④ 条件跳过：说明里写明「连在它后面的都归它管」——门的管辖范围是连线定的，新人不知道这一点就会把整条链关掉
        { QStringLiteral("Condition"),   QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "条件")),     ToolCategory::Logic,    false,
          {ToolPurpose::Logic}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "按上游结果决定后面那一支跑不跑：连在它后面的都归它管，不放行时整支记「不适用」，不算 NG")),
          {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "条件")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "分支")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "跳过")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "如果")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "正反面")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "型号"))} },
        // 20260929 ZJH P5b：计算节点——按表达式算上游的值、判上下限。归「判定」类（同判定节点）；说明里写明引用的写法，新人第一次写就能写对
        { QStringLiteral("Calc"),        QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "计算")),     ToolCategory::Judge,    false,
          {ToolPurpose::Logic, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "按表达式算上游的值并判上下限：两点间距、比值、多项合判……引用写成 {节点.字段}")),
          {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "计算")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "表达式")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "公式")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "规则")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "间距")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "比值"))} },
        // 20260913 ZJH M4-P5：三个通信节点（O-02 / A-42）。排在判定之后——它们是「把判定结果送出去」的一环
        { QStringLiteral("PlcRead"),     QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "PLC读")),    ToolCategory::Comm,     false,
          {ToolPurpose::Output, ToolPurpose::Logic}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "从 PLC 寄存器读一个值进来")), {QStringLiteral("PLC"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "寄存器")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "读取"))} },
        { QStringLiteral("PlcWrite"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "PLC写")),    ToolCategory::Comm,     false,
          {ToolPurpose::Output}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把结果写到 PLC 寄存器")), {QStringLiteral("PLC"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "寄存器")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "写入"))} },
        { QStringLiteral("SendResult"),  QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "发送结果")), ToolCategory::Comm,     false,
          {ToolPurpose::Output}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把结果按协议发给上位机")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "上位机")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "发送")), QStringLiteral("TCP"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "通信"))} },
        // 20261011 ZJH Q2d：内置工具「触发工位」（内核自带，不是插件）——与条件同在「逻辑」类：它管的是流程什么时候跑
        { QStringLiteral("TriggerStation"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "触发工位")), ToolCategory::Logic, false,
          {ToolPurpose::Logic}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "这一件跑到这里时，按同一件号让本机另一个软触发工位跑一轮")),
          {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "触发")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "工位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "联动"))} },
        // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分类（DlClassify）
        // 20261027 ZJH A1：归「AI」类，显示名改「AI 分类」（typeName 不动；已建节点的名字是数据、不改）
        { QStringLiteral("DlClassify"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI 分类")), ToolCategory::Ai, false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "用姊妹项目导出的分类交付包判「这是哪一类」：良品 / 各类次品")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "深度学习")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "分类")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "DL"))} },
        // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习异常检测（DlAnomaly）
        { QStringLiteral("DlAnomaly"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI 缺陷检测")), ToolCategory::Ai, false,   // 20261027 ZJH A1
          {ToolPurpose::Defect}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "只用良品训练的模型给一个异常分数：分数超过阈值就是没见过的样子")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "深度学习")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "异常")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "DL"))} },
        // 20260930 ZJH scripts/new_tool.ps1 登记：深度学习分割（DlSegment）
        { QStringLiteral("DlSegment"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI 缺陷分割")), ToolCategory::Ai, false,   // 20261027 ZJH A1
          {ToolPurpose::Defect}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "模型逐像素判类别，量每类缺陷的面积：划伤、亮点各有多大")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "深度学习")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "AI")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "分割")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "DL"))} },
        // 20260930 ZJH scripts/new_tool.ps1 登记：趋势边缘（TrendEdge）
        { QStringLiteral("TrendEdge"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "趋势边缘")), ToolCategory::Measure, false,
          {ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "沿一条边逐点找边位置，看它的走势：哪一段缺了 / 鼓了、哪里突然跳了（缺口、毛刺、崩边）")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "趋势")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "边缘")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "缺口")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "毛刺")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "崩边"))} },
        // 20261005 ZJH scripts/new_tool.ps1 登记：BV 粗定位（BvRoughLocate；脚手架按「粗定位」起目录 48粗定位，显示名再改成「BV 粗定位」——显示名带空格会让目录名带空格、父 CMake 的 add_subdirectory 拆成两个参数）
        { QStringLiteral("BvRoughLocate"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "BV 粗定位")), ToolCategory::Locate, false,
          {ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "复刻 BetterVision 基础粗定位工具（101）：区域 / 几何 / 固定点三选一，带第二参考点与候补模板，给对位用")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "BV")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "BetterVision")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "基础粗定位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "对位")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Mark"))} },
        // 20261021 ZJH scripts/new_tool.ps1 登记：点集拟合（FitPoints）
        { QStringLiteral("FitPoints"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "点集拟合")), ToolCategory::Measure, false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "把上游的一组点（斑点 / 匹配 / 卡尺阵列的各点行列）拟合成圆或直线：孔位分布圆、多点定基准")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拟合圆")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "拟合直线")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "PCD")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "多点拟合"))} },
        // 20261021 ZJH scripts/new_tool.ps1 登记：数据历史（DataHistory）
        { QStringLiteral("DataHistory"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "数据历史")), ToolCategory::Judge, false,
          {ToolPurpose::Logic}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "对一个上游数值做滑窗统计：均值 / 中位 / 最值 / 标准差 / 良率，看漂移、按趋势报警")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "滑窗统计")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "历史")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "趋势")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "SPC"))} },
        // 20261021 ZJH scripts/new_tool.ps1 登记：颜色识别（ColorRecognize）
        { QStringLiteral("ColorRecognize"), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "颜色识别")), ToolCategory::Measure, false,
          {ToolPurpose::Color}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "按教过的颜色判框里每一格的颜色（线序、色环、零件颜色防错）")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "颜色")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "线序")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "色环")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "识别颜色")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Recognize")), QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "Color"))} },
        // 20260906 ZJH Template 缺省隐藏：模板算子给「录制模板」这类内部流程用，不进正常工具箱面板
        { QStringLiteral("Template"),    QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "模板")),     ToolCategory::Template, true,
          {}, QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "内部用的示例算子，一般不用")), {QStringLiteral(QT_TRANSLATE_NOOP("quartz::ui::ToolCatalog", "示例")), QStringLiteral("demo")} },
    };
    return table;  // 20261031 ZJH 交回整张目录表
}

// 20260930 ZJH P6e：表里存的是中文原文（QT_TRANSLATE_NOOP 只给 lupdate 打标记），交出去之前按当时的界面语言译——
// 函数内 static 若直接存译文，会把第一次调用时的语言钉住（用例里装 / 卸英文译文会串）
QString trCatalog(const QString& strSource) {
    return QCoreApplication::translate("quartz::ui::ToolCatalog", strSource.toUtf8().constData());  // 20261031 ZJH 按界面语言把表里的中文原文译出来
}

// 20261031 ZJH 把一条目录项的显示名、说明、别名按界面语言译过再交出去
ToolInfo localized(ToolInfo ti) {
    ti.strDisplay = trCatalog(ti.strDisplay);   // 显示名（也是新建节点的缺省名，裁定 P6-f）
    ti.strHint = trCatalog(ti.strHint);         // 卡片上那一句
    for (QString& strAlias : ti.lstAliases) strAlias = trCatalog(strAlias);   // 搜索别名（英文界面下按英文别名搜）
    return ti;  // 20261031 ZJH 交回译好的副本，表里原文不动
}

}   // namespace

// 20261103 ZJH 新建节点覆盖规格缺省的键（为什么分两处见头文件）
abi::ParamSet ToolCatalog::newNodeParams(const QString& strType) {
    abi::ParamSet ps;   // 20261103 ZJH 要覆盖的键值
    // 20261103 ZJH 轮廓匹配：模板提取缺省自动（碎点多就改从轮廓），用户 11-03 拍板
    if (strType == QLatin1String("ShapeMatch")) ps.set(QStringLiteral("modelSource"), QStringLiteral("auto"));
    return ps;          // 20261103 ZJH 交回（别的类型为空集）
}

// 20261031 ZJH 按注册名查一条目录项，查不到回退成「其它类别 + 类型名」
ToolInfo ToolCatalog::info(const QString& strType) {
    // 20260906 ZJH 13 条数据线性查找足够快，不必为这点数据量另建 QHash 索引
    for (const ToolInfo& ti : catalogTable()) {
        if (ti.strType == strType) return localized(ti);   // 命中：表里那条，按界面语言译过（P6e）
    }
    // 20260906 ZJH 未查到 = 未登记类型（新插件还没来得及录入目录，或调用方传错了名字）：
    // 回退成「其它类别 + 中文名退化为类型名本身」，strDisplay==strType 这一点可供调用方识别出是回退值
    return ToolInfo{ strType, strType, ToolCategory::Other, false };
}

// 20261031 ZJH 整张目录，按工具箱顺序，已按界面语言译过
QVector<ToolInfo> ToolCatalog::all() {
    // 20260906 ZJH 顺序即目录声明顺序 = 工具箱顺序，调用方不需要再排序
    QVector<ToolInfo> vec;
    for (const ToolInfo& ti : catalogTable()) vec.push_back(localized(ti));   // 20260930 ZJH P6e：按界面语言译过再交出去
    return vec;  // 20261031 ZJH 交回全部条目
}

// 20261031 ZJH 类别的显示名（按界面语言译过），界面上分组标题用
QString ToolCatalog::categoryName(ToolCategory c) {
    // 20261031 ZJH 按类别分派
    switch (c) {
        case ToolCategory::Acquire:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "采集");  // 20261031 ZJH 采集类
        case ToolCategory::Match:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "匹配");  // 20261031 ZJH 匹配类
        case ToolCategory::Locate:   return QCoreApplication::translate("quartz::ui::ToolCatalog", "定位");  // 20261031 ZJH 定位类
        case ToolCategory::Measure:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "测量");  // 20261031 ZJH 测量类
        case ToolCategory::Code:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "读码识别");  // 20261031 ZJH 读码识别类
        case ToolCategory::Judge:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "判定");    // 20261031 ZJH 判定类
        case ToolCategory::Comm:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "通信");    // 20261031 ZJH 通信类
        case ToolCategory::Template: return QCoreApplication::translate("quartz::ui::ToolCatalog", "模板");    // 20261031 ZJH 模板类
        case ToolCategory::Other:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "其它");   // 20261031 ZJH 其它类
        case ToolCategory::Logic:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "逻辑");   // 20260927 ZJH ④ 条件节点
        case ToolCategory::Ai:       return QCoreApplication::translate("quartz::ui::ToolCatalog", "AI");     // 20261027 ZJH A1
    }
    return QCoreApplication::translate("quartz::ui::ToolCatalog", "其它");   // 20260906 ZJH 兜底：枚举 7 个值上面已全覆盖，这行只为消掉 /W4 的“不是所有路径都返回值”
}

// 20261031 ZJH 类别对应的节点色，从当前主题令牌里取
QColor ToolCatalog::categoryColor(ToolCategory c, const ThemeTokens& t) {
    // 20261031 ZJH 按类别分派
    switch (c) {
        case ToolCategory::Acquire:  return t.colorNodeAcquire;  // 20261031 ZJH 采集用采集色
        // 20260923 ZJH 匹配沿用定位那一族的颜色：它本来就是定位的一种做法，
        // 为它单独加一个主题令牌会让配色表多一档、深浅两套皮肤都要跟着调，而语义上并不需要区分
        case ToolCategory::Match:    return t.colorNodeLocate;
        case ToolCategory::Locate:   return t.colorNodeLocate;  // 20261031 ZJH 定位用定位色
        case ToolCategory::Measure:  return t.colorNodeMeasure;  // 20261031 ZJH 测量用测量色
        case ToolCategory::Code:     return t.colorNodeCode;     // 20261031 ZJH 读码识别用读码色
        case ToolCategory::Judge:    return t.colorNodeJudge;    // 20261031 ZJH 判定用判定色
        // 20260906 ZJH ThemeTokens 只留了 6 个节点色（没有单独的「模板」节点色），模板类别映射到「其它」色
        // 20260913 ZJH M4-P5：通信类别同理映射到「其它」色——**不动 ThemeTokens**，
        // 那是界面线的地盘，为一个新类别去加一个令牌不值得
        case ToolCategory::Comm:     return t.colorNodeOther;
        case ToolCategory::Template: return t.colorNodeOther;   // 20261031 ZJH 模板没有单独令牌，用其它色
        case ToolCategory::Other:    return t.colorNodeOther;   // 20261031 ZJH 其它用其它色
        case ToolCategory::Logic:    return t.colorNodeOther;   // 20260927 ZJH ④：同通信 / 模板，不为一个类别加主题令牌
        case ToolCategory::Ai:       return t.colorNodeMeasure;  // 20261027 ZJH A1：沿用测量色（三个 DL 原来在测量；同「匹配」沿用定位色，不加令牌）
    }
    return t.colorNodeOther;   // 20260906 ZJH 兜底，理由同 categoryName
}

// 20261028 ZJH 类别 → 图标名（工具库类别行的彩底方块图标用）
QString ToolCatalog::categoryIconName(ToolCategory c) {
    // 20261028 ZJH P3-z：设计 §2 的类别图标表（采集 camera、匹配 scan-search、定位 locate、测量 ruler、识别 scan-text、判定 scale、
    // 通讯 radio-tower、AI sparkles、其它 shapes）；表里没有的两类：模板取「模板制作」那个 scan，逻辑（条件节点）取分支 git-branch
    switch (c) {
        case ToolCategory::Acquire:  return QString::fromLatin1(icons::kCatAcquire);   // 20261028 ZJH 采集：相机
        case ToolCategory::Match:    return QString::fromLatin1(icons::kCatMatch);     // 20261028 ZJH 匹配：放大镜扫描框
        case ToolCategory::Locate:   return QString::fromLatin1(icons::kCatLocate);    // 20261028 ZJH 定位：准星
        case ToolCategory::Measure:  return QString::fromLatin1(icons::kCatMeasure);   // 20261028 ZJH 测量：尺子
        case ToolCategory::Code:     return QString::fromLatin1(icons::kCatCode);      // 20261028 ZJH 读码识别：扫字
        case ToolCategory::Judge:    return QString::fromLatin1(icons::kCatJudge);     // 20261028 ZJH 判定：天平
        case ToolCategory::Comm:     return QString::fromLatin1(icons::kCatComm);      // 20261028 ZJH 通信：信号塔
        case ToolCategory::Template: return QString::fromLatin1(icons::kTemplate);     // 20261028 ZJH 模板：同「模板制作」入口
        case ToolCategory::Other:    return QString::fromLatin1(icons::kCatOther);     // 20261028 ZJH 其它：几何形状
        case ToolCategory::Logic:    return QString::fromLatin1(icons::kBranch);       // 20261028 ZJH 逻辑（条件节点）：分支
        case ToolCategory::Ai:       return QString::fromLatin1(icons::kCatAi);        // 20261028 ZJH AI：闪光
    }
    return QString::fromLatin1(icons::kCatOther);   // 20261028 ZJH 兜底（switch 已覆盖全部枚举；只为消掉 /W4 的「不是所有路径都返回值」）
}


// 20261031 ZJH 目的的名字，用新人听得懂的说法
QString ToolCatalog::purposeName(ToolPurpose p) {
    // 20260914 ZJH 用新人的词，不用工程师的词：「有没有」而不是「存在性检测」
    switch (p) {
    case ToolPurpose::Presence:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "有没有");  // 20261031 ZJH 存在性检测
    case ToolPurpose::Position:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "在哪里");  // 20261031 ZJH 定位置
    case ToolPurpose::Dimension: return QCoreApplication::translate("quartz::ui::ToolCatalog", "多大");   // 20261031 ZJH 量尺寸
    case ToolPurpose::Defect:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "有没有缺陷");  // 20261031 ZJH 找缺陷
    case ToolPurpose::Code:      return QCoreApplication::translate("quartz::ui::ToolCatalog", "读码");     // 20261031 ZJH 读条码
    case ToolPurpose::Text:      return QCoreApplication::translate("quartz::ui::ToolCatalog", "读字");     // 20261031 ZJH 字符识别
    case ToolPurpose::Color:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "亮度/颜色");  // 20261031 ZJH 亮度与颜色判断
    case ToolPurpose::Logic:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "算一算/判一判");  // 20261031 ZJH 计算与判定
    case ToolPurpose::Output:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "送出去");      // 20261031 ZJH 结果输出给设备
    case ToolPurpose::Count:     break;  // 20261031 ZJH 哨兵值不是真目的，落到下面返回空串
    }
    return QString();   // 堵 /W4 C4715，不用 default（新增目的时编译器照样警告）
}

// 20261031 ZJH 目的那一栏下面的一行小字说明
QString ToolCatalog::purposeHint(ToolPurpose p) {
    // 20261031 ZJH 按目的分派
    switch (p) {
    case ToolPurpose::Presence:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "零件在不在、有几个");  // 20261031 ZJH 有没有：举例说明
    case ToolPurpose::Position:  return QCoreApplication::translate("quartz::ui::ToolCatalog", "位置、角度、偏了多少");  // 20261031 ZJH 在哪里：举例说明
    case ToolPurpose::Dimension: return QCoreApplication::translate("quartz::ui::ToolCatalog", "长宽高、直径、间距");   // 20261031 ZJH 多大：举例说明
    case ToolPurpose::Defect:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "划痕、脏污、缺角、气泡");  // 20261031 ZJH 有没有缺陷：举例说明
    case ToolPurpose::Code:      return QCoreApplication::translate("quartz::ui::ToolCatalog", "一维码、二维码");      // 20261031 ZJH 读码：举例说明
    case ToolPurpose::Text:      return QCoreApplication::translate("quartz::ui::ToolCatalog", "印刷字符、批号");      // 20261031 ZJH 读字：举例说明
    case ToolPurpose::Color:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "够不够亮、颜色对不对");   // 20261031 ZJH 亮度颜色：举例说明
    case ToolPurpose::Logic:     return QCoreApplication::translate("quartz::ui::ToolCatalog", "拿测出来的数再算、合成总判定");  // 20261031 ZJH 算一算判一判：举例说明
    case ToolPurpose::Output:    return QCoreApplication::translate("quartz::ui::ToolCatalog", "写 PLC、发给上位机");     // 20261031 ZJH 送出去：举例说明
    case ToolPurpose::Count:     break;  // 20261031 ZJH 哨兵值没有说明
    }
    return QString();                    // 20261031 ZJH 哨兵或越界的目的值给空串
}

// 20261031 ZJH 全部目的，按枚举顺序
QVector<ToolPurpose> ToolCatalog::allPurposes() {
    QVector<ToolPurpose> vec;  // 20261031 ZJH 待填的目的表
    for (int i = 0; i < kToolPurposeCount; ++i) vec.push_back(static_cast<ToolPurpose>(i));  // 20261031 ZJH 从第一个目的数到哨兵之前
    return vec;                // 20261031 ZJH 交回全部目的
}

// 20261031 ZJH 某个目的下有哪些工具，按目录顺序，可选是否含缺省隐藏的
QVector<ToolInfo> ToolCatalog::byPurpose(ToolPurpose p, bool bIncludeHidden) {
    QVector<ToolInfo> vec;  // 20261031 ZJH 待填的结果
    // 20261031 ZJH 按目录顺序逐条看
    for (const ToolInfo& ti : catalogTable()) {
        if (ti.bHiddenByDefault && !bIncludeHidden) continue;           // 20261031 ZJH 缺省隐藏的工具且调用方不要隐藏的：跳过
        if (ti.lstPurposes.contains(p)) vec.push_back(localized(ti));   // 20260930 ZJH P6e：按界面语言译过再交出去
    }
    return vec;  // 20261031 ZJH 交回该目的下的工具
}

// 20261031 ZJH 按查询词搜工具：中文名、类型名、别名、目的名任一命中即收，隐藏工具也搜
QVector<ToolInfo> ToolCatalog::search(const QString& strQuery) {
    // 20260914 ZJH 大小写不敏感的子串匹配，四个来源：中文名 / 类型名 / 别名 / 目的名。
    // 「量圆直径」整句不会命中任何一条（"量"是动词），但用户一般输到"直径"就停了；
    // 若真输了整句，下面按**每个字**再试一遍别名——"径"能命中"直径""半径"。
    // 隐藏工具也搜（与工具箱树有意不同，理由见头文件）
    const QString strQ = strQuery.trimmed();
    QVector<ToolInfo> vec;  // 20261031 ZJH 待填的搜索结果
    if (strQ.isEmpty()) return vec;  // 20261031 ZJH 空查询不返回任何工具
    // 20261031 ZJH 判一条目录项是否命中查询
    auto hits = [&strQ](const ToolInfo& ti) {
        if (ti.strDisplay.contains(strQ, Qt::CaseInsensitive)) return true;  // 20261031 ZJH 显示名里含查询词
        if (ti.strType.contains(strQ, Qt::CaseInsensitive)) return true;     // 20261031 ZJH 注册名里含查询词
        // 20261031 ZJH 别名与查询互相包含都算命中，整句输入也能被别名命中
        for (const QString& a : ti.lstAliases) if (a.contains(strQ, Qt::CaseInsensitive) || strQ.contains(a, Qt::CaseInsensitive)) return true;
        for (ToolPurpose p : ti.lstPurposes) if (purposeName(p).contains(strQ, Qt::CaseInsensitive)) return true;  // 20261031 ZJH 某个目的名含查询词也算命中
        return false;  // 20261031 ZJH 四个来源都没命中
    };
    // 20261031 ZJH 按目录顺序逐条判
    for (const ToolInfo& ti : catalogTable()) {
        // 20260930 ZJH P6e：原文与译文都认——英文界面下打英文名 / 英文别名能搜到，打中文照样能搜到
        const ToolInfo tiShown = localized(ti);
        if (hits(ti) || hits(tiShown)) vec.push_back(tiShown);  // 20261031 ZJH 原文或译文任一命中就收译过的那份
    }
    return vec;  // 20261031 ZJH 交回命中的工具，已按界面语言译过
}

}
