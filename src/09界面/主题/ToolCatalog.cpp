#include "ToolCatalog.h"

namespace quartz::ui {

namespace {

// 20260906 ZJH 静态目录表（U1 设计 §8）：16 条（20260913 M2-T1 位置修正、M6a 预处理与几何校正），类型名以各插件 staticTypeName() 为准、逐条核对过
// （src/06检测工具 下的子目录各暴露一个 staticTypeName，另外 3 个子目录——PLC读/PLC写/存图——
// 不实现 ITool、不进 ToolRegistry，不在此表里）。声明顺序即「工具箱顺序」：采集 → 定位 → 测量 → 读码识别 → 判定 → 模板，
// all() 直接原样返回，不再另排序。函数内 static 只构造一次，QVector<ToolInfo> 用聚合初始化（ToolInfo 是聚合类型）
const QVector<ToolInfo>& catalogTable() {
    static const QVector<ToolInfo> table = {
        { QStringLiteral("ImageSource"), QStringLiteral("图像源"),   ToolCategory::Acquire,  false,
          {ToolPurpose::Presence}, QStringLiteral("从相机或文件取一张图，是每条流程的第一步"), {QStringLiteral("取图"), QStringLiteral("相机"), QStringLiteral("图像")} },
        // 20260913 ZJH M6a：预处理。归「采集」类——与图像源同处链条最前端、产出的是图而不是测量读数
        { QStringLiteral("Preprocess"),  QStringLiteral("预处理"),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Color}, QStringLiteral("先把图滤一滤：去噪、增强对比、帧平均"), {QStringLiteral("滤波"), QStringLiteral("去噪"), QStringLiteral("增强")} },
        { QStringLiteral("Rectify"),     QStringLiteral("几何校正"), ToolCategory::Acquire,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral("把镜头畸变或斜拍的图拉直，量尺寸前先做"), {QStringLiteral("畸变"), QStringLiteral("拉直"), QStringLiteral("校正")} },
        // 20260916 ZJH M6e P1：表面纹理。与预处理同列——主产物是一张图；区别是它专治「背景把缺陷淹了」
        { QStringLiteral("SurfaceTexture"), QStringLiteral("表面纹理"), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Color}, QStringLiteral("压掉周期纹理/渐变照明让缺陷凸出来，顺带量表面花不花"), {QStringLiteral("纹理"), QStringLiteral("傅里叶"), QStringLiteral("带通"), QStringLiteral("顶帽"), QStringLiteral("共生矩阵"), QStringLiteral("网纹")} },
        // 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision）：五个通用图像节点。都归「采集」——
        // 主产物是一张图、处在链条前端，与预处理/几何校正/表面纹理同列
        { QStringLiteral("Binarize"),    QStringLiteral("二值化"),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral("按阈值把图分成黑白两块，顺带给出前景占多少"), {QStringLiteral("阈值"), QStringLiteral("分割"), QStringLiteral("大津"), QStringLiteral("黑白"), QStringLiteral("覆盖率")} },
        { QStringLiteral("ImageMath"),   QStringLiteral("图像运算"), ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral("两张图相减/相加/相乘：有无检测、异物比对、按掩模只留一块"), {QStringLiteral("相减"), QStringLiteral("差分"), QStringLiteral("掩模"), QStringLiteral("有无"), QStringLiteral("两张图")} },
        { QStringLiteral("ImageTransform"), QStringLiteral("图像变换"), ToolCategory::Acquire, false,
          {ToolPurpose::Position, ToolPurpose::Dimension}, QStringLiteral("相机装歪了转回来、装反了镜像回来、整幅缩小提速、梯形拉成矩形"), {QStringLiteral("旋转"), QStringLiteral("镜像"), QStringLiteral("翻转"), QStringLiteral("缩放"), QStringLiteral("透视"), QStringLiteral("拉正")} },
        { QStringLiteral("EdgeImage"),   QStringLiteral("边缘图"),   ToolCategory::Acquire,  false,
          {ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral("把图变成边缘图给下游用，边缘占比还能直接判表面花没花"), {QStringLiteral("边缘"), QStringLiteral("Sobel"), QStringLiteral("Canny"), QStringLiteral("梯度"), QStringLiteral("轮廓")} },
        { QStringLiteral("ColorExtract"), QStringLiteral("颜色提取"), ToolCategory::Acquire, false,
          {ToolPurpose::Color, ToolPurpose::Presence}, QStringLiteral("彩色图专用：取一个通道，或按参考色挑出某个颜色的区域"), {QStringLiteral("颜色"), QStringLiteral("彩色"), QStringLiteral("色差"), QStringLiteral("饱和度"), QStringLiteral("HSV"), QStringLiteral("线序"), QStringLiteral("混料")} },
        // 20260923 ZJH 用户 09-22 点名的两个：现场工件有高低差，直接拍会一边亮一边暗、
        // 或者一部分清晰一部分糊，阈值怎么调都顾此失彼。这两个算法各治一头，都归「采集」——
        // 主产物是**一张拉平了的图**，下游把自己的输入图键指过来接着检测
        { QStringLiteral("PhotometricStereo"), QStringLiteral("光度立体"), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral("换几个方向的光各拍一张，算出表面法线；反照率图把高低差造成的明暗整片抹平，只剩材质与缺陷"), {QStringLiteral("光度"), QStringLiteral("立体"), QStringLiteral("法线"), QStringLiteral("反照率"), QStringLiteral("高低差"), QStringLiteral("压痕"), QStringLiteral("凹凸"), QStringLiteral("多光源")} },
        { QStringLiteral("DepthOfFieldFusion"), QStringLiteral("景深融合"), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral("不同对焦距离各拍一张，逐像素挑最清晰的那层拼成处处清晰的图，顺带给一张深度图"), {QStringLiteral("景深"), QStringLiteral("融合"), QStringLiteral("对焦"), QStringLiteral("清晰"), QStringLiteral("EDOF"), QStringLiteral("高低差"), QStringLiteral("Z扫描"), QStringLiteral("深度")} },
        // 20260923 ZJH 与景深融合摆在一起，因为**用户最容易把两者搞混**（09-23 就问了）：
        // 这个是单张图上的锐化/反卷积，那个要多张不同对焦面。说明里把这条界线写死
        { QStringLiteral("Deblur"), QStringLiteral("去模糊"), ToolCategory::Acquire, false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral("单张图上锐化或反卷积：能救整张有点发软的图；救不了「这块清楚那块糊」，那要景深融合"), {QStringLiteral("去模糊"), QStringLiteral("锐化"), QStringLiteral("反卷积"), QStringLiteral("维纳"), QStringLiteral("清晰"), QStringLiteral("发软"), QStringLiteral("运动模糊"), QStringLiteral("拖影"), QStringLiteral("散焦")} },
        // 20260920 ZJH 用户 09-20：显示名从「形状匹配」改成「轮廓匹配」。本算子调的是
        // create/train/find_generic_shape_model，HALCON 官方归在 Matching / Shape-Based，匹的是**边缘梯度轮廓**。
        // 国产两家（创科 CKVisionBuilder、奥普特 Smart3）都叫「轮廓匹配」，海康叫「模板匹配（轮廓匹配）」——
        // 从那边转过来的工程师在工具箱里搜「轮廓」找不到东西。**类型键 ShapeMatch 一个字都不改**：
        // 它进方案文件、进主从参数签名，改了老方案全部失效。
        // 关键词把「形状」「轮廓」「PatMax」「shape」都收进去：搜哪个词都能找到同一个工具
        // 20260923 ZJH 三个匹配算子归到「匹配」分类并排（用户 09-22 建议②）。
        // **说明一律改成"什么时候选它"而不是"它是什么"**——用户站在三个都叫"匹配"的工具前面时，
        // 要做的决定是"该用哪个"，而"按模板轮廓找零件"这种话三个都能套，等于没说。
        { QStringLiteral("ShapeMatch"),  QStringLiteral("轮廓匹配"), ToolCategory::Match,   false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral("三个匹配里的首选：按边缘轮廓找，抗光照变化、能缩放、件被挡住一部分也找得到"), {QStringLiteral("轮廓"), QStringLiteral("形状"), QStringLiteral("模板"), QStringLiteral("匹配"), QStringLiteral("定位"), QStringLiteral("有无"), QStringLiteral("角度"), QStringLiteral("PatMax"), QStringLiteral("shape")} },
        // 20260916 ZJH M6e P4：NCC 灰度匹配。与形状匹配并列——书表 11.1：失焦、轻微形变、纹理件选它；会缩放、有遮挡选形状匹配
        { QStringLiteral("NccMatch"),    QStringLiteral("灰度匹配"), ToolCategory::Match,   false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral("图失焦发糊、或表面是纹理没有清晰边缘时改用它；代价是不抗遮挡、不抗大幅缩放"), {QStringLiteral("NCC"), QStringLiteral("相关"), QStringLiteral("灰度"), QStringLiteral("模板"), QStringLiteral("失焦"), QStringLiteral("纹理"), QStringLiteral("模糊")} },
        // 20260916 ZJH M6e P5：形变匹配。件会弯/胀选局部形变（带变形轮廓），平面斜看选透视形变（单应），纹理件要快选描述符
        { QStringLiteral("DeformableMatch"), QStringLiteral("形变匹配"), ToolCategory::Match, false,
          {ToolPurpose::Presence, ToolPurpose::Position}, QStringLiteral("件本身会弯会胀（软包、皮革、薄膜），或相机斜着看平面时才用它；比前两个慢不少"), {QStringLiteral("形变"), QStringLiteral("透视"), QStringLiteral("描述符"), QStringLiteral("单应"), QStringLiteral("弯曲"), QStringLiteral("软包"), QStringLiteral("皮革")} },
        { QStringLiteral("FitLine"),     QStringLiteral("拟合直线"), ToolCategory::Locate,   false,
          // 20260918 ZJH 用户按康耐视的叫法找「找线 / FindLine」找不到这个节点（它叫拟合直线、归定位）：别名补上，搜索框输 找线/找直线/FindLine 都能命中
          {ToolPurpose::Position, ToolPurpose::Dimension}, QStringLiteral("沿边缘找一条直线（多卡尺 + 拟合），得到位置、角度与直线度"), {QStringLiteral("直线"), QStringLiteral("找线"), QStringLiteral("找直线"), QStringLiteral("FindLine"), QStringLiteral("边"), QStringLiteral("角度"), QStringLiteral("直线度")} },
        // 20260913 ZJH M2-T1：位置修正。归「定位」类——与形状匹配/拟合直线同样是「产出位置信息供别人用」
        { QStringLiteral("Fixture"),     QStringLiteral("位置修正"), ToolCategory::Locate,   false,
          {ToolPurpose::Logic, ToolPurpose::Position}, QStringLiteral("零件偏了就把后面所有测量框一起挪过去"), {QStringLiteral("修正"), QStringLiteral("跟随"), QStringLiteral("基准")} },
        { QStringLiteral("Caliper"),     QStringLiteral("卡尺"),     ToolCategory::Measure,  false,
          {ToolPurpose::Dimension}, QStringLiteral("量两条边之间的距离：宽度、间距、台阶"), {QStringLiteral("宽度"), QStringLiteral("间距"), QStringLiteral("距离"), QStringLiteral("边距")} },
        // 20260913 ZJH M6b：卡尺阵列。紧挨单卡尺排——两者是「这一处是多少」与「这一条上均匀不均匀」的分工
        { QStringLiteral("CaliperArray"),QStringLiteral("卡尺阵列"), ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Defect}, QStringLiteral("沿一圈或一段量很多处壁厚/间距，看均不均匀"), {QStringLiteral("壁厚"), QStringLiteral("均匀"), QStringLiteral("阵列")} },
        { QStringLiteral("FindCircle"),  QStringLiteral("找圆"),     ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral("量圆的直径与圆心，也能判圆度"), {QStringLiteral("直径"), QStringLiteral("圆心"), QStringLiteral("圆度"), QStringLiteral("半径"), QStringLiteral("圆")} },
        // 20260913 ZJH M6b：找椭圆/找矩形/找顶点（A-11），紧挨找圆排——四个都是「按期望几何去量一个形状」
        { QStringLiteral("FindEllipse"), QStringLiteral("找椭圆"),   ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral("量椭圆的长短轴与中心"), {QStringLiteral("椭圆"), QStringLiteral("长轴"), QStringLiteral("短轴")} },
        { QStringLiteral("FindRect"),    QStringLiteral("找矩形"),   ToolCategory::Measure,  false,
          {ToolPurpose::Dimension, ToolPurpose::Position}, QStringLiteral("量矩形的长宽与中心、角度"), {QStringLiteral("矩形"), QStringLiteral("长宽"), QStringLiteral("方")} },
        { QStringLiteral("FindCorner"),  QStringLiteral("找顶点"),   ToolCategory::Measure,  false,
          {ToolPurpose::Position}, QStringLiteral("两条边求交点，定一个角的位置与夹角"), {QStringLiteral("顶点"), QStringLiteral("角点"), QStringLiteral("交点"), QStringLiteral("夹角")} },
        { QStringLiteral("Blob"),        QStringLiteral("斑点"),     ToolCategory::Measure,  false,
          {ToolPurpose::Presence, ToolPurpose::Defect, ToolPurpose::Dimension}, QStringLiteral("数亮斑/暗斑：有几个、多大、在哪"), {QStringLiteral("斑点"), QStringLiteral("连通域"), QStringLiteral("面积"), QStringLiteral("个数"), QStringLiteral("污点")} },
        { QStringLiteral("Gray"),        QStringLiteral("浓淡检测"), ToolCategory::Measure,  false,
          {ToolPurpose::Color, ToolPurpose::Presence}, QStringLiteral("看一块区域的平均亮度，判有没有、够不够亮"), {QStringLiteral("灰度"), QStringLiteral("亮度"), QStringLiteral("浓淡"), QStringLiteral("均值")} },
        // 20260913 ZJH M6c：轮廓缺陷（A-17）。紧挨斑点/浓淡排——三者都是「这一片对不对」而不是「这是多少」
        { QStringLiteral("ContourDefect"),QStringLiteral("轮廓缺陷"), ToolCategory::Measure,  false,
          {ToolPurpose::Defect}, QStringLiteral("实测轮廓与理想线/圆/椭圆的偏差：崩边、毛刺、缺口各在哪、多深"), {QStringLiteral("轮廓"), QStringLiteral("崩边"), QStringLiteral("毛刺"), QStringLiteral("缺口"), QStringLiteral("缺陷")} },
        // 20260913 ZJH M6c：差分比对（A-22）。排在轮廓缺陷之后——三档判据来源依次是
        // 几何（轮廓缺陷）、邻域（斑点的局部对比度档）、样本（本节点），由弱到强依赖先验
        { QStringLiteral("VariationCompare"),QStringLiteral("差分比对"), ToolCategory::Measure,  false,
          {ToolPurpose::Defect, ToolPurpose::Presence}, QStringLiteral("教几张好图建方差模型，逐像素比出印刷/图案上哪里不一样"), {QStringLiteral("差分"), QStringLiteral("比对"), QStringLiteral("印刷"), QStringLiteral("图案"), QStringLiteral("示教")} },
        // 20260914 ZJH A-46：成像质量闸门。放在检测类里但它判的是「这一帧能不能用」：削顶/压黑/清晰度/对比度
        // 20260916 ZJH M6e P2：划痕。与轮廓缺陷/斑点并列——第三种缺陷形状：细长
        { QStringLiteral("ScratchLines"),QStringLiteral("划痕"), ToolCategory::Measure,  false,
          {ToolPurpose::Defect}, QStringLiteral("找细长的划痕/裂纹/拉丝：几条、多长、多宽"), {QStringLiteral("划痕"), QStringLiteral("裂纹"), QStringLiteral("拉丝"), QStringLiteral("线状"), QStringLiteral("跳线")} },
        { QStringLiteral("ImageQuality"),QStringLiteral("成像质量"), ToolCategory::Measure,  false,
          {ToolPurpose::Presence, ToolPurpose::Color}, QStringLiteral("这一帧拍得能不能用：过曝削顶、欠曝压黑、离焦、对比度"), {QStringLiteral("成像"), QStringLiteral("曝光"), QStringLiteral("过曝"), QStringLiteral("离焦"), QStringLiteral("清晰度"), QStringLiteral("对比度")} },
        { QStringLiteral("GeoCalc"),     QStringLiteral("几何运算"), ToolCategory::Measure,  false,
          {ToolPurpose::Logic, ToolPurpose::Dimension}, QStringLiteral("拿前面测出的点线圆再算：距离、角度、平行度"), {QStringLiteral("几何"), QStringLiteral("距离"), QStringLiteral("角度"), QStringLiteral("平行"), QStringLiteral("垂直"), QStringLiteral("中点")} },
        // 20260913 ZJH M5-T3：像素转物理（A-19）。归「测量」类——它产出的是一个带单位的读数并按物理单位判上下限，
        // 与卡尺/找圆同类；归「输出」不合适，输出类是把结果送出去（PLC、存图）
        { QStringLiteral("PixelToPhysical"), QStringLiteral("像素转物理"), ToolCategory::Measure, false,
          {ToolPurpose::Dimension}, QStringLiteral("把像素读数换成毫米，按物理单位判上下限"), {QStringLiteral("毫米"), QStringLiteral("单位"), QStringLiteral("标定"), QStringLiteral("物理")} },
        { QStringLiteral("BarCode"),     QStringLiteral("一维码"),   ToolCategory::Code,     false,
          {ToolPurpose::Code}, QStringLiteral("读一维条码"), {QStringLiteral("条码"), QStringLiteral("一维码"), QStringLiteral("条形码")} },
        { QStringLiteral("DataCode"),    QStringLiteral("二维码"),   ToolCategory::Code,     false,
          {ToolPurpose::Code}, QStringLiteral("读二维码（QR / DataMatrix）"), {QStringLiteral("二维码"), QStringLiteral("QR"), QStringLiteral("DM"), QStringLiteral("DataMatrix")} },
        { QStringLiteral("Ocr"),         QStringLiteral("OCR"),      ToolCategory::Code,     false,
          {ToolPurpose::Text}, QStringLiteral("识别印刷字符"), {QStringLiteral("字符"), QStringLiteral("文字"), QStringLiteral("OCR"), QStringLiteral("识别")} },
        { QStringLiteral("Judge"),       QStringLiteral("判定"),     ToolCategory::Judge,    false,
          {ToolPurpose::Logic}, QStringLiteral("把前面各项结果合成一个总判定 OK/NG"), {QStringLiteral("判定"), QStringLiteral("合格"), QStringLiteral("总判")} },
        // 20260927 ZJH ④ 条件跳过：说明里写明「连在它后面的都归它管」——门的管辖范围是连线定的，新人不知道这一点就会把整条链关掉
        { QStringLiteral("Condition"),   QStringLiteral("条件"),     ToolCategory::Logic,    false,
          {ToolPurpose::Logic}, QStringLiteral("按上游结果决定后面那一支跑不跑：连在它后面的都归它管，不放行时整支记「不适用」，不算 NG"),
          {QStringLiteral("条件"), QStringLiteral("分支"), QStringLiteral("跳过"), QStringLiteral("如果"), QStringLiteral("正反面"), QStringLiteral("型号")} },
        // 20260929 ZJH P5b：计算节点——按表达式算上游的值、判上下限。归「判定」类（同判定节点）；说明里写明引用的写法，新人第一次写就能写对
        { QStringLiteral("Calc"),        QStringLiteral("计算"),     ToolCategory::Judge,    false,
          {ToolPurpose::Logic, ToolPurpose::Dimension}, QStringLiteral("按表达式算上游的值并判上下限：两点间距、比值、多项合判……引用写成 {节点.字段}"),
          {QStringLiteral("计算"), QStringLiteral("表达式"), QStringLiteral("公式"), QStringLiteral("规则"), QStringLiteral("间距"), QStringLiteral("比值")} },
        // 20260913 ZJH M4-P5：三个通信节点（O-02 / A-42）。排在判定之后——它们是「把判定结果送出去」的一环
        { QStringLiteral("PlcRead"),     QStringLiteral("PLC读"),    ToolCategory::Comm,     false,
          {ToolPurpose::Output, ToolPurpose::Logic}, QStringLiteral("从 PLC 寄存器读一个值进来"), {QStringLiteral("PLC"), QStringLiteral("寄存器"), QStringLiteral("读取")} },
        { QStringLiteral("PlcWrite"),    QStringLiteral("PLC写"),    ToolCategory::Comm,     false,
          {ToolPurpose::Output}, QStringLiteral("把结果写到 PLC 寄存器"), {QStringLiteral("PLC"), QStringLiteral("寄存器"), QStringLiteral("写入")} },
        { QStringLiteral("SendResult"),  QStringLiteral("发送结果"), ToolCategory::Comm,     false,
          {ToolPurpose::Output}, QStringLiteral("把结果按协议发给上位机"), {QStringLiteral("上位机"), QStringLiteral("发送"), QStringLiteral("TCP"), QStringLiteral("通信")} },
        // 20260906 ZJH Template 缺省隐藏：模板算子给「录制模板」这类内部流程用，不进正常工具箱面板
        { QStringLiteral("Template"),    QStringLiteral("模板"),     ToolCategory::Template, true,
          {}, QStringLiteral("内部用的示例算子，一般不用"), {QStringLiteral("示例"), QStringLiteral("demo")} },
    };
    return table;
}

}   // namespace

ToolInfo ToolCatalog::info(const QString& strType) {
    // 20260906 ZJH 13 条数据线性查找足够快，不必为这点数据量另建 QHash 索引
    for (const ToolInfo& ti : catalogTable()) {
        if (ti.strType == strType) return ti;   // 命中：原样返回表里那条
    }
    // 20260906 ZJH 未查到 = 未登记类型（新插件还没来得及录入目录，或调用方传错了名字）：
    // 回退成「其它类别 + 中文名退化为类型名本身」，strDisplay==strType 这一点可供调用方识别出是回退值
    return ToolInfo{ strType, strType, ToolCategory::Other, false };
}

QVector<ToolInfo> ToolCatalog::all() {
    return catalogTable();   // 20260906 ZJH 顺序即目录声明顺序 = 工具箱顺序，调用方不需要再排序
}

QString ToolCatalog::categoryName(ToolCategory c) {
    switch (c) {
        case ToolCategory::Acquire:  return QStringLiteral("采集");
        case ToolCategory::Match:    return QStringLiteral("匹配");
        case ToolCategory::Locate:   return QStringLiteral("定位");
        case ToolCategory::Measure:  return QStringLiteral("测量");
        case ToolCategory::Code:     return QStringLiteral("读码识别");
        case ToolCategory::Judge:    return QStringLiteral("判定");
        case ToolCategory::Comm:     return QStringLiteral("通信");
        case ToolCategory::Template: return QStringLiteral("模板");
        case ToolCategory::Other:    return QStringLiteral("其它");
        case ToolCategory::Logic:    return QStringLiteral("逻辑");   // 20260927 ZJH ④ 条件节点
    }
    return QStringLiteral("其它");   // 20260906 ZJH 兜底：枚举 7 个值上面已全覆盖，这行只为消掉 /W4 的“不是所有路径都返回值”
}

QColor ToolCatalog::categoryColor(ToolCategory c, const ThemeTokens& t) {
    switch (c) {
        case ToolCategory::Acquire:  return t.colorNodeAcquire;
        // 20260923 ZJH 匹配沿用定位那一族的颜色：它本来就是定位的一种做法，
        // 为它单独加一个主题令牌会让配色表多一档、深浅两套皮肤都要跟着调，而语义上并不需要区分
        case ToolCategory::Match:    return t.colorNodeLocate;
        case ToolCategory::Locate:   return t.colorNodeLocate;
        case ToolCategory::Measure:  return t.colorNodeMeasure;
        case ToolCategory::Code:     return t.colorNodeCode;
        case ToolCategory::Judge:    return t.colorNodeJudge;
        // 20260906 ZJH ThemeTokens 只留了 6 个节点色（没有单独的「模板」节点色），模板类别映射到「其它」色
        // 20260913 ZJH M4-P5：通信类别同理映射到「其它」色——**不动 ThemeTokens**，
        // 那是界面线的地盘，为一个新类别去加一个令牌不值得
        case ToolCategory::Comm:     return t.colorNodeOther;
        case ToolCategory::Template: return t.colorNodeOther;
        case ToolCategory::Other:    return t.colorNodeOther;
        case ToolCategory::Logic:    return t.colorNodeOther;   // 20260927 ZJH ④：同通信 / 模板，不为一个类别加主题令牌
    }
    return t.colorNodeOther;   // 20260906 ZJH 兜底，理由同 categoryName
}


QString ToolCatalog::purposeName(ToolPurpose p) {
    // 20260914 ZJH 用新人的词，不用工程师的词：「有没有」而不是「存在性检测」
    switch (p) {
    case ToolPurpose::Presence:  return QStringLiteral("有没有");
    case ToolPurpose::Position:  return QStringLiteral("在哪里");
    case ToolPurpose::Dimension: return QStringLiteral("多大");
    case ToolPurpose::Defect:    return QStringLiteral("有没有缺陷");
    case ToolPurpose::Code:      return QStringLiteral("读码");
    case ToolPurpose::Text:      return QStringLiteral("读字");
    case ToolPurpose::Color:     return QStringLiteral("亮度/颜色");
    case ToolPurpose::Logic:     return QStringLiteral("算一算/判一判");
    case ToolPurpose::Output:    return QStringLiteral("送出去");
    case ToolPurpose::Count:     break;
    }
    return QString();   // 堵 /W4 C4715，不用 default（新增目的时编译器照样警告）
}

QString ToolCatalog::purposeHint(ToolPurpose p) {
    switch (p) {
    case ToolPurpose::Presence:  return QStringLiteral("零件在不在、有几个");
    case ToolPurpose::Position:  return QStringLiteral("位置、角度、偏了多少");
    case ToolPurpose::Dimension: return QStringLiteral("长宽高、直径、间距");
    case ToolPurpose::Defect:    return QStringLiteral("划痕、脏污、缺角、气泡");
    case ToolPurpose::Code:      return QStringLiteral("一维码、二维码");
    case ToolPurpose::Text:      return QStringLiteral("印刷字符、批号");
    case ToolPurpose::Color:     return QStringLiteral("够不够亮、颜色对不对");
    case ToolPurpose::Logic:     return QStringLiteral("拿测出来的数再算、合成总判定");
    case ToolPurpose::Output:    return QStringLiteral("写 PLC、发给上位机");
    case ToolPurpose::Count:     break;
    }
    return QString();
}

QVector<ToolPurpose> ToolCatalog::allPurposes() {
    QVector<ToolPurpose> vec;
    for (int i = 0; i < kToolPurposeCount; ++i) vec.push_back(static_cast<ToolPurpose>(i));
    return vec;
}

QVector<ToolInfo> ToolCatalog::byPurpose(ToolPurpose p, bool bIncludeHidden) {
    QVector<ToolInfo> vec;
    for (const ToolInfo& ti : catalogTable()) {
        if (ti.bHiddenByDefault && !bIncludeHidden) continue;
        if (ti.lstPurposes.contains(p)) vec.push_back(ti);
    }
    return vec;
}

QVector<ToolInfo> ToolCatalog::search(const QString& strQuery) {
    // 20260914 ZJH 大小写不敏感的子串匹配，四个来源：中文名 / 类型名 / 别名 / 目的名。
    // 「量圆直径」整句不会命中任何一条（"量"是动词），但用户一般输到"直径"就停了；
    // 若真输了整句，下面按**每个字**再试一遍别名——"径"能命中"直径""半径"。
    // 隐藏工具也搜（与工具箱树有意不同，理由见头文件）
    const QString strQ = strQuery.trimmed();
    QVector<ToolInfo> vec;
    if (strQ.isEmpty()) return vec;
    auto hits = [&strQ](const ToolInfo& ti) {
        if (ti.strDisplay.contains(strQ, Qt::CaseInsensitive)) return true;
        if (ti.strType.contains(strQ, Qt::CaseInsensitive)) return true;
        for (const QString& a : ti.lstAliases) if (a.contains(strQ, Qt::CaseInsensitive) || strQ.contains(a, Qt::CaseInsensitive)) return true;
        for (ToolPurpose p : ti.lstPurposes) if (purposeName(p).contains(strQ, Qt::CaseInsensitive)) return true;
        return false;
    };
    for (const ToolInfo& ti : catalogTable()) {
        if (hits(ti)) vec.push_back(ti);
    }
    return vec;
}

}
