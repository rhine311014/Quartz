#pragma once
// 20260919 ZJH 模板存/装载（用户 09-19「训练模型还是很麻烦」，点名看创科之后定的第一优先）。
//
// 三家都有、我们此前没有：
//   · 创科 CKVisionBuilder 的**模板列表**对话框底下一排「添加 / 删除 / 装载 / 保存」；
//   · 奥普特 Smart3 的模板编辑页右下角「保存模板 / 打开模板」；
//   · 大恒 GxCtrlSys 的 QShapeModelTeachWidget 里有 `on_btnSaveModel_clicked` 与 `loadShapeModel`。
// 它省掉的是**整个重做过程**：一个 Mark 点的模板做一次，换个节点、换条产线、换个方案直接装上就能用。
//
// ---- 包的形状：一个**目录**，不是一个压缩包 ----
// 目录里是 ref.png（参考图）+ mask.hobj / clutter.hobj（有才写）+ template.json（参数与元信息）。
// 为什么不打成单文件：Qt 没有内置 zip，为这件事引一个压缩库不值当；而 base64 塞进 JSON 会让一张
// 20 MP 参考图膨胀成三十多兆的文本，既存不快也没法看。目录的代价是"拷贝时别只拷一个文件"，
// 收益是**任何人用资源管理器就能看懂里面有什么**，出问题时不必先解包。
//
// ---- 带哪些参数：按**参数组**挑，不列白名单 ----
// 带走的是「模型 / 建模 / 负区域 / 原点」四组——它们描述的是**这个模型本身**长什么样。
// 不带「查找 / 判定 / 输入 / 缩放」：最低分数、角度范围、上下限、输入图键、缩放范围说的是
// "在哪用、用多严"，那是**工位**的事，跟着模板跑过去只会把目的地的现场设置覆盖掉。
// 按组挑而不是列一串键名：将来算子加参数，只要它被放进「建模」组就自动跟着走，不必回来改这里
// （与 RegionRows「不写死键名 shape」同一条思路）。
#include "Solution.h"
#include "ToolRegistry.h"

#include <QString>
#include <QStringList>

namespace quartz::ui {

// 20260919 ZJH 跟着模板走的参数组。改这张表等于改"什么算模板的一部分"，改之前先想清楚
// 装到另一条产线上会不会把人家的现场设置盖掉
QStringList templateParamGroups();

// 20260919 ZJH 这个节点能不能导出模板：规格里有 refImage（模板类算子）且参考图文件真的在
bool canExportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                       const QString& strStation, const QString& strNode, QString* pWhyNot);

// 导出到 strDir（目录，不存在就建）。目录里已有同名文件一律覆盖——用户选的就是这个目录
bool exportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr);

// 20260919 ZJH 从 strDir 装回这个节点。资产**拷进本方案的 assets 目录**再指过去，不直接引用包里的路径——
// 包可能在 U 盘上、可能被挪走，而方案要能独立跑。拷过去的文件按节点命名，与训练链写出来的那一份同名，
// 于是下一次重训会原地覆盖，不会留下两份对不上的资产。
// 算子类型对不上（拿灰度匹配的模板往形状匹配上装）当场拒绝：两者的建模参数根本不是一回事
bool importTemplate(vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr);

}   // namespace quartz::ui
