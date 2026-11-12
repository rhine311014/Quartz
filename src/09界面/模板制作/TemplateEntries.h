#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T2：模板制作页的清单条目（设计 §3）。纯函数，只读方案与注册表，不碰部件、不写方案。
//
// 清单按「顶层工位」分组：
//   · 检测工位：要训练的节点按工具流程顺序；多模板的形状匹配逐份一条；训练集类、交付包类也列（右栏面板不同）；
//   · 装配工位：按拍照位置表列各位置工位里的 Mark；挂在位置工位 / 记录工位里的卡槽节点要训练的也列在这一组；
//   · 位置工位、记录工位（extra 里有 assemblyOwner / assemblyRecordOwner）不单独成组——它们是装配工位的零件。
// 条目的 key() 是版本库与界面选中用的逻辑键，fileKey() 是它净化后的文件名片段（版本清单文件名）。
// 20261102 ZJH U2 删 BV：没有品种维度、没有候补槽——每个节点一条（多模板的形状匹配逐份一条）。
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
    bool      bTemplateOn = true;        // 20261111 ZJH S3：多模板那一份启用着没有（false = 停用：产线不训它、不查它；清单里标「停用」；单份恒为真）
    QString   strGroupKey;               // 分组键 = 顶层工位名（检测工位自己 / 装配工位）
    QString   strGroup;                  // 分组标题
    QString   strLabel;                  // 显示文字
    // 20261105 ZJH P6 评审 10：位置工位的 Mark 换成灰度 / 形变匹配时的类型后缀（版本清单、候选文件名与形状匹配那份分开：
    // 换来换去版本表不混列、撤回不串到别的类型）；形状匹配与别处的节点为空（文件名照旧）
    QString   strFileTag;
    QString key() const;                 // 逻辑键：工位/节点[#模板]
    QString fileKey() const;             // 文件名片段：节点[#模板][~类型]，非法字符换下划线
};

// 20261011 ZJH 整张清单
struct TemplateEntryList {
    QVector<TemplateEntry> vecEntries;      // 条目（按组、组内顺序排好）
};

// 20261011 ZJH 列清单（20261102 ZJH U2 删 BV：没有品种维度，去掉按哪个品种列的参数）
TemplateEntryList templateEntries(const vision::Solution& sol, const vision::ToolRegistry& registry);
// 20261011 ZJH 把一段文字净化成文件名片段（\ / : * ? " < > | 与空白、控制字符换下划线；空串给「_」）
QString templateFileSafe(const QString& strText);

}   // namespace quartz::ui
