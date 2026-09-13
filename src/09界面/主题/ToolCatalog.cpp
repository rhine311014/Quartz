#include "ToolCatalog.h"

namespace quartz::ui {

namespace {

// 20260906 ZJH 静态目录表（U1 设计 §8）：16 条（20260913 M2-T1 位置修正、M6a 预处理与几何校正），类型名以各插件 staticTypeName() 为准、逐条核对过
// （src/06检测工具 下的子目录各暴露一个 staticTypeName，另外 3 个子目录——PLC读/PLC写/存图——
// 不实现 ITool、不进 ToolRegistry，不在此表里）。声明顺序即「工具箱顺序」：采集 → 定位 → 测量 → 读码识别 → 判定 → 模板，
// all() 直接原样返回，不再另排序。函数内 static 只构造一次，QVector<ToolInfo> 用聚合初始化（ToolInfo 是聚合类型）
const QVector<ToolInfo>& catalogTable() {
    static const QVector<ToolInfo> table = {
        { QStringLiteral("ImageSource"), QStringLiteral("图像源"),   ToolCategory::Acquire,  false },
        // 20260913 ZJH M6a：预处理。归「采集」类——与图像源同处链条最前端、产出的是图而不是测量读数
        { QStringLiteral("Preprocess"),  QStringLiteral("预处理"),   ToolCategory::Acquire,  false },
        { QStringLiteral("Rectify"),     QStringLiteral("几何校正"), ToolCategory::Acquire,  false },
        { QStringLiteral("ShapeMatch"),  QStringLiteral("形状匹配"), ToolCategory::Locate,   false },
        { QStringLiteral("FitLine"),     QStringLiteral("拟合直线"), ToolCategory::Locate,   false },
        // 20260913 ZJH M2-T1：位置修正。归「定位」类——与形状匹配/拟合直线同样是「产出位置信息供别人用」
        { QStringLiteral("Fixture"),     QStringLiteral("位置修正"), ToolCategory::Locate,   false },
        { QStringLiteral("Caliper"),     QStringLiteral("卡尺"),     ToolCategory::Measure,  false },
        // 20260913 ZJH M6b：卡尺阵列。紧挨单卡尺排——两者是「这一处是多少」与「这一条上均匀不均匀」的分工
        { QStringLiteral("CaliperArray"),QStringLiteral("卡尺阵列"), ToolCategory::Measure,  false },
        { QStringLiteral("FindCircle"),  QStringLiteral("找圆"),     ToolCategory::Measure,  false },
        // 20260913 ZJH M6b：找椭圆/找矩形/找顶点（A-11），紧挨找圆排——四个都是「按期望几何去量一个形状」
        { QStringLiteral("FindEllipse"), QStringLiteral("找椭圆"),   ToolCategory::Measure,  false },
        { QStringLiteral("FindRect"),    QStringLiteral("找矩形"),   ToolCategory::Measure,  false },
        { QStringLiteral("FindCorner"),  QStringLiteral("找顶点"),   ToolCategory::Measure,  false },
        { QStringLiteral("Blob"),        QStringLiteral("斑点"),     ToolCategory::Measure,  false },
        { QStringLiteral("Gray"),        QStringLiteral("浓淡检测"), ToolCategory::Measure,  false },
        // 20260913 ZJH M6c：轮廓缺陷（A-17）。紧挨斑点/浓淡排——三者都是「这一片对不对」而不是「这是多少」
        { QStringLiteral("ContourDefect"),QStringLiteral("轮廓缺陷"), ToolCategory::Measure,  false },
        // 20260913 ZJH M6c：差分比对（A-22）。排在轮廓缺陷之后——三档判据来源依次是
        // 几何（轮廓缺陷）、邻域（斑点的局部对比度档）、样本（本节点），由弱到强依赖先验
        { QStringLiteral("VariationCompare"),QStringLiteral("差分比对"), ToolCategory::Measure,  false },
        { QStringLiteral("ImageQuality"),QStringLiteral("成像质量"), ToolCategory::Measure,  false },
        { QStringLiteral("GeoCalc"),     QStringLiteral("几何运算"), ToolCategory::Measure,  false },
        // 20260913 ZJH M5-T3：像素转物理（A-19）。归「测量」类——它产出的是一个带单位的读数并按物理单位判上下限，
        // 与卡尺/找圆同类；归「输出」不合适，输出类是把结果送出去（PLC、存图）
        { QStringLiteral("PixelToPhysical"), QStringLiteral("像素转物理"), ToolCategory::Measure, false },
        { QStringLiteral("BarCode"),     QStringLiteral("一维码"),   ToolCategory::Code,     false },
        { QStringLiteral("DataCode"),    QStringLiteral("二维码"),   ToolCategory::Code,     false },
        { QStringLiteral("Ocr"),         QStringLiteral("OCR"),      ToolCategory::Code,     false },
        { QStringLiteral("Judge"),       QStringLiteral("判定"),     ToolCategory::Judge,    false },
        // 20260913 ZJH M4-P5：三个通信节点（O-02 / A-42）。排在判定之后——它们是「把判定结果送出去」的一环
        { QStringLiteral("PlcRead"),     QStringLiteral("PLC读"),    ToolCategory::Comm,     false },
        { QStringLiteral("PlcWrite"),    QStringLiteral("PLC写"),    ToolCategory::Comm,     false },
        { QStringLiteral("SendResult"),  QStringLiteral("发送结果"), ToolCategory::Comm,     false },
        // 20260906 ZJH Template 缺省隐藏：模板算子给「录制模板」这类内部流程用，不进正常工具箱面板
        { QStringLiteral("Template"),    QStringLiteral("模板"),     ToolCategory::Template, true  },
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
        case ToolCategory::Locate:   return QStringLiteral("定位");
        case ToolCategory::Measure:  return QStringLiteral("测量");
        case ToolCategory::Code:     return QStringLiteral("读码识别");
        case ToolCategory::Judge:    return QStringLiteral("判定");
        case ToolCategory::Comm:     return QStringLiteral("通信");
        case ToolCategory::Template: return QStringLiteral("模板");
        case ToolCategory::Other:    return QStringLiteral("其它");
    }
    return QStringLiteral("其它");   // 20260906 ZJH 兜底：枚举 7 个值上面已全覆盖，这行只为消掉 /W4 的“不是所有路径都返回值”
}

QColor ToolCatalog::categoryColor(ToolCategory c, const ThemeTokens& t) {
    switch (c) {
        case ToolCategory::Acquire:  return t.colorNodeAcquire;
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
    }
    return t.colorNodeOther;   // 20260906 ZJH 兜底，理由同 categoryName
}

}
