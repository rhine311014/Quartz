#pragma once
// 20260926 ZJH B7 后半（阿丘「参数导入导出」daochupeizhi.png 的反面教材：整块覆盖、没有差异预览）：
// 把正在跑的配方里**勾选的参数**写进同一流程的其它配方文件。
//
// 价值：多尺寸产品一个尺寸一个配方，光源一动，同一个阈值要改进十几个配方——原先只能逐个换型、逐个节点手改。
// 方向是**一对多往外推**（从当前配方写到没在跑的配方文件），不是把别的配方拉进正在跑的这份：
//   · 只改目标 .recipe.json：读 → 逐键写 → 按规格钳位（与 Solution::setParam 同口径）→ 先备份再原子存 → 逐键记审计；
//   · 绝不碰正在跑的 Solution：没有热更新，不用做「确定 / 取消」回滚，也不涉及从机——
//     目标配方下次换型时由既有的 composeSolution → pushFlowToSlaves 带下去；
//   · 老格式整份方案（没有流程名）不是目标：它们各自一份流程，不存在「同一流程的配方」。
// 哪些键能推由 RecipeDiff 标（bPushable：文件 / 目录 / 区域 / 模板组 / 模板清单一律不推——推了两份配方会共用同一份
// 模板文件，模板走模板包；判定档与从机工位缺省不勾）。
// 规划是纯函数（TestRecipePush.cpp），写盘与审计在 writePush 里
#include "RecipeDoc.h"
#include "ToolRegistry.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// 20260926 ZJH 要推的一项：来自对比表里勾选的行（值 = A，正在跑那份的现值）
struct PushItem {
    QString  strStation, strNode, strType, strKey, strLabel;  // 20261031 ZJH 来源位置、算子类型、参数键与中文名
    QVariant varValue;  // 20261031 ZJH 要写的值，取正在跑那份的现值
};

// 20260926 ZJH 对一份目标配方真正会写的一处改动
struct PushChange {
    QString  strStation, strNode, strKey, strLabel;  // 20261031 ZJH 改在哪个工位、节点、键，及中文名
    QVariant varOld, varNew;   // varOld 无效 = 配方里原先没写这个键（按规格缺省跑）
    QString  strNote;          // 非空 = 超出范围、已按规格钳到 varNew
};

// 20260926 ZJH 一份目标配方的写入计划
struct PushPlan {
    QString             strRecipeName, strPath;  // 20261031 ZJH 目标配方的名字与文件路径
    QVector<PushChange> vecChanges;   // 会改的（原值与新值不同的）
    QStringList         lstSkipped;   // 没写的与原因（配方没设定过这个节点 / 规格拒绝 / 算子未注册）
};

// 20260926 ZJH 规划：把 vecItems 套到 doc 上（改的是 doc 内存里那份），返回会改什么、跳过什么。
// 规则：目标配方没设定过这个节点（recipeUnset，按缺省跑）→ 整节点跳过并说明，不给它凭空造一份稀疏参数；
// 钳位后与原值相同 → 不算改动；只写这一个键，不把整份补齐（文件保持原来的稀疏 / 全量）
PushPlan planPush(vision::RecipeDoc& doc, const QString& strRecipeName, const QString& strPath,
                  const QVector<PushItem>& vecItems, const vision::ToolRegistry& registry);

// 20260926 ZJH 给预览看的一段话：每份配方写几项、每项 old → new（含钳位说明）、跳过的与原因
QString pushPlanText(const QVector<PushPlan>& vecPlans);

// 20260926 ZJH P3 复查 R14：目标配方的称呼「名（文件名）」——目标清单、预览、结果框与审计都用它。
// 只写名分不清：现场手拷一份文件不改里面的 name、或改名改成与另一份相同，都会有两份同名配方（目录不查重名），
// 清单两行一样、审计也说不出改的是哪个文件。一对多推参数不像 setParam 有「当前配方」由换型审计钉住，文件名必须带上
QString pushTargetLabel(const QString& strName, const QString& strPath);

// 20260926 ZJH 备份文件名：<path>.bak-YYYYMMDD-HHMMSS（与用户目录里已有的 .bak-… 同一风格）
QString backupPathFor(const QString& strPath, const QDateTime& now);

// 20260926 ZJH 落盘：先把原文件拷成备份，再 RecipeDoc::save（QSaveFile 原子写），成功后逐键记审计
// 「配方「X」参数 工位/节点.键 | old -> new」（X = plan.strRecipeName，界面传的是 pushTargetLabel，带文件名）。
// 计划里没有改动就什么都不做、返回真
bool writePush(const PushPlan& plan, const vision::RecipeDoc& doc, QString* pErr);

}
