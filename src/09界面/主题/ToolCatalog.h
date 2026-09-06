#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include "ThemeTokens.h"

namespace quartz::ui {

enum class ToolCategory { Acquire, Locate, Measure, Code, Judge, Template, Other };

struct ToolInfo {
    QString      strType;         // 注册名，如 "ShapeMatch"
    QString      strDisplay;      // 中文名，如 "形状匹配"
    ToolCategory category = ToolCategory::Other;
    bool         bHiddenByDefault = false;   // Template 缺省隐藏
};

// 20260906 ZJH UI 侧静态目录（U1 设计 §8）：类型名以插件 staticTypeName() 为准，13 个已核对。未知类型回退为「其它 + 类型名」
class ToolCatalog {
public:
    static ToolInfo         info(const QString& strType);
    static QVector<ToolInfo> all();                                   // 目录顺序 = 工具箱顺序
    static QString          categoryName(ToolCategory c);            // 采集 / 定位 / 测量 / 读码识别 / 判定 / 模板 / 其它
    static QColor           categoryColor(ToolCategory c, const ThemeTokens& t);
};

}
