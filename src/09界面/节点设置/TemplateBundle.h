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

#include <HalconCpp.h>   // 20261111 ZJH S3 修：BundleContent 里的参考图 / 掩模
#include <QString>
#include <QStringList>

namespace quartz::ui {

// 20260919 ZJH 跟着模板走的参数组。改这张表等于改"什么算模板的一部分"，改之前先想清楚
// 装到另一条产线上会不会把人家的现场设置盖掉
QStringList templateParamGroups();

// 20260919 ZJH 这个节点能不能导出模板：规格里有 refImage（模板类算子）且参考图文件真的在
// 20261111 ZJH S3 修（评审 I4c）：strRecipesDir 非空 = 参考图 / 掩模的相对路径按它解析（主界面用控制器钩子里的 recipes 目录）；空 = 全局 Paths::recipes（窗口的老用法）
bool canExportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                       const QString& strStation, const QString& strNode, QString* pWhyNot, const QString& strRecipesDir = QString());

// 导出到 strDir（目录，不存在就建）。目录里已有同名文件一律覆盖——用户选的就是这个目录
bool exportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr, const QString& strRecipesDir = QString());

// 20260919 ZJH 从 strDir 装回这个节点。资产**拷进本方案的 assets 目录**再指过去，不直接引用包里的路径——
// 包可能在 U 盘上、可能被挪走，而方案要能独立跑。拷过去的文件按节点命名，与训练链写出来的那一份同名，
// 于是下一次重训会原地覆盖，不会留下两份对不上的资产。
// 算子类型对不上（拿灰度匹配的模板往形状匹配上装）当场拒绝：两者的建模参数根本不是一回事
bool importTemplate(vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr);

// ---- 20261111 ZJH S3 修（评审 B1 / I4 / I10）：主界面装模板包不再走 importTemplate（它把包里的图原地覆盖进固定名 <节点>.ref.png / .mask.hobj，撤销回不去）。
// 装包 = 先把包读成内存里的一份「包内容」（本组纯函数，不碰方案、不写任何文件），再由模板页控制器放进这一条的草稿、换图、自动训练——
// 资产由训练按带版本号的新名落盘，不覆盖任何现有文件。存包同样补上「多模板里的某一份」。包格式不变（version 1），单份存的包能装进多模板的某一份，反之亦然 ----

// 20261111 ZJH 一个包读进内存的内容
struct BundleContent {
    QString            strToolType;       // 包里记的算子类型
    HalconCpp::HImage  hoRef;             // 参考图（ref.png 读成的内存图）
    QVariantMap        roiModel;          // 模型框（params 里的 modelRoi；包里没有 = 空）
    QVariantMap        mapParams;         // 其余模板参数组里的键（建模 / 负区域 / 原点偏移……；路径键、按钮键、modelRoi 不在里面）
    QStringList        lstSkipped;        // 包里有、但这个算子不认（规格里没有 / 不在模板参数组里）而跳过的键
    bool               bHasMask = false;  // 包里有掩模
    HalconCpp::HRegion hoMask;            // 掩模区域（bHasMask 时有效）
    bool               bHasClutter = false;   // 包里有负区域
    HalconCpp::HRegion hoClutter;         // 负区域（bHasClutter 时有效）
};

// 20261111 ZJH 把 strDir 里的模板包读成内容。核包版本、算子类型（须等于 strToolType）、参考图在且读得出、掩模 / 负区域（有才读）读得出——拒绝的文案沿用 importTemplate 那几句。
// 参数按算子规格过滤：只收模板参数组里、非路径、非按钮的键；不认的键进 lstSkipped。失败交回假、*pErr 说原因，*pOut 不动
bool readTemplateBundle(const vision::ToolRegistry& registry, const QString& strToolType, const QString& strDir, BundleContent* pOut, QString* pErr);

// 20261111 ZJH 多模板里第 nTemplate 份能不能存包（节点在、清单解析得出、份号在、这份的参考图文件在）；不能时 *pWhyNot 说原因（参考图路径填着而文件不在也说对）
bool canExportTemplateItem(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                           int nTemplate, QString* pWhyNot, const QString& strRecipesDir = QString());
// 20261111 ZJH 把多模板里第 nTemplate 份存成包：参考图 / 掩模 / 负区域取这一份自己的文件，模型框取这一份的，原点（这一份设过才有）换算成相对训练域重心的偏移写进 originRow / originCol
// （与单份存的包同一种写法），其余建模参数取节点级。包格式与单份存的相同
bool exportTemplateItem(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                        int nTemplate, const QString& strDir, QString* pErr, const QString& strRecipesDir = QString());

}   // namespace quartz::ui
