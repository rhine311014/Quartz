#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T2：模板制作页的清单条目（设计 §3）。纯函数，只读方案与注册表，不碰部件、不写方案。
//
// 清单按「顶层工位」分组：
//   · 检测工位：要训练的节点按工具流程顺序；多模板的形状匹配逐份一条；训练集类、交付包类也列（右栏面板不同）；
//   · 装配工位：按拍照位置表列各位置工位里的 Mark（BV 粗定位）——不分品种一条「模板 0」，按品种则在所选品种下列
//     「模板 0」与已配置的候补；挂在位置工位 / 记录工位里的卡槽节点要训练的也列在这一组；
//   · 位置工位、记录工位（extra 里有 assemblyOwner / assemblyRecordOwner）不单独成组——它们是装配工位的零件。
// 条目的 key() 是版本库与界面选中用的逻辑键，fileKey() 是它净化后的文件名片段（版本清单文件名）。
// ============================================================================
#include "TrainKinds.h"   // TrainKind

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
class Solution;       // 方案（只读）
class ToolRegistry;   // 注册表（参数规格）
}

namespace quartz::ui {

// 20261011 ZJH 清单里的一条
struct TemplateEntry {
    TrainKind eKind = TrainKind::None;   // 训练方式
    QString   strStation;                // 节点所在工位（检测工位本身 / 位置工位 / 记录工位）
    QString   strNode;                   // 节点名
    QString   strToolType;               // 工具类型
    int       nTemplate = -1;            // 多模板里的第几份（-1 = 节点只有一份）
    QString   strTemplate;               // 多模板那一份的名字
    int       nProduct = -1;             // BV 按品种：品种下标（-1 = 不分品种）
    int       nSlot = 0;                 // BV：0 = 模板 0，1..4 = 候补 k
    bool      bMissing = false;          // 按品种的节点在所选品种下没有模板（只占一条，右栏提示新建）
    QString   strGroupKey;               // 分组键 = 顶层工位名（检测工位自己 / 装配工位）
    QString   strGroup;                  // 分组标题
    QString   strLabel;                  // 显示文字
    QString key() const;                 // 逻辑键：工位/节点[#模板][@p品种c槽]
    QString fileKey() const;             // 文件名片段：节点[#模板][@p品种c槽]，非法字符换下划线
};

// 20261011 ZJH 整张清单
struct TemplateEntryList {
    QVector<TemplateEntry> vecEntries;      // 条目（按组、组内顺序排好）
    QStringList            lstProducts;     // 品种下拉的名字（下标即品种号；没有按品种的模板时为空）
    int                    nProduct = -1;   // 这张清单按哪个品种列的（-1 = 没有品种维度）
    bool                   bHasProductDim = false;   // 有没有按品种的 BV 模板（品种下拉要不要出现）
};

// 20261011 ZJH 列清单。nProduct = 按品种条目按哪个品种列（-1 = 跟产线当前品种：装配工位定义里的当前品种）
TemplateEntryList templateEntries(const vision::Solution& sol, const vision::ToolRegistry& registry, int nProduct);
// 20261011 ZJH 把一段文字净化成文件名片段（\ / : * ? " < > | 与空白、控制字符换下划线；空串给「_」）
QString templateFileSafe(const QString& strText);

}   // namespace quartz::ui
