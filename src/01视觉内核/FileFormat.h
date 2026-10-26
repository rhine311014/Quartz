#pragma once
// 20260927 ZJH ②-V1（对照猫头鹰「工程文件比程序新就拒绝」）：方案 / 流程 / 配方文件的**格式版本**。
//
// 为什么要有：旧程序打开新程序存的文件时，不认识的键一律原样塞进 extra（Solution / Flow / ParamSet 都是这个做法），
// 新语义（将来的条件跳过、逐实例声明……）被静默丢掉、照旧跑；而主从流程指纹又不算 extra——两台机「一致」地跑错，没人报错。
// 规则：文件里的 version **比本程序认得的新**才拒绝；缺键按 1（有版本号之前的文件）；比本程序旧的照常打开
//（将来要迁移旧格式时，迁移写在读的同一处）。
// **不照搬 CalibTable 的 `!= 1`**：那样程序升到 2 以后会连全部旧文件一起拒掉。
// 名字叫「文件格式版本」，与主从 HC10 的「方案版本戳」（内容指纹 nFlowVersion）区分——两者毫无关系
#include <QJsonObject>
#include <QString>

namespace quartz::vision {

// 20260927 ZJH 本程序写出的、也是认得的最高格式版本。**只在 JSON 格式语义变化时手动 +1**
//（加了一个旧程序会误读、误丢的字段），发版不升
// 20261011 ZJH Q2d 升到 2：边上加了 branch（默认支）。旧程序读到会把默认支当成普通门边——语义正好反过来，必须拒开。
// **写出时按内容要的最低版本写**（requiredFormatVersion）：没有默认支的方案照旧写 1，旧程序照旧能开（ADR 0010）
// 20261024 ZJH P2-a5 升到 3：配方里不再写连线（连线归方案，设计 P2a-11）。认到 2 的旧程序读新配方会照老规则拿配方整份盖节点参数，
// 连线全丢、照跑——必须拒开。老的整份方案照旧按 requiredFormatVersion 写 1 或 2；流程文件至少写 3（见 kConnInFlowVersion）
// 20261026 ZJH P2-g1（设计 2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-1）：装配定义里新用途 targetRef（目标+对象）**不升**这个版本——
// 装配定义自己点名拒（AssemblyDef 读位置时「用途不认识」），老程序打不开的只是那个装配工位，不是整份方案；同 Q10b 加安装方式 followRot
inline constexpr int kFileFormatVersion = 3;

// 20261011 ZJH Q2d：配方文件不含边，格式自有版本号以来没变过——一律写 1（旧程序照旧能开新程序存的配方）
// 20261024 ZJH P2-a5：改写 3——配方不再带连线，旧程序（认到 2）必须拒开，见上
inline constexpr int kRecipeFormatVersion = 3;

// 20261024 ZJH P2-a5：从这一版起连线归方案、配方不带连线。读到比它旧的配方 = 老程序存的，连线随配方存过：
// 合成时流程里那份连线靠不住（老程序重置过 / 没写）就沿用配方的，不丢（composeSolution）。
// 本程序写的**流程文件**也至少写这一版（flowDocOf）：认到 2 的旧程序打开老配方再存盘，会拿那份配方的连线
// 连「尚未设定」标记一起盖掉共用的流程——必须拒开、拒写（回退旧程序要先还原备份）
inline constexpr int kConnInFlowVersion = 3;

// 20260927 ZJH o 的格式版本比本程序新：返回 true 并写好报错。strWhat 说是哪种文件，如「方案 / 流程文件」「配方文件」
bool formatTooNew(const QJsonObject& o, const QString& strWhat, QString* pErr);

// 20260927 ZJH 盘上这个文件的格式版本：文件不在 / 读不了 / 不是 JSON 对象 = 0；没写 version = 1。
// 给「覆盖之前先看一眼」用：打开之后文件被更新版本的程序改写过，就不能拿本程序的格式把它盖掉
int fileFormatVersionOf(const QString& strPath);

// 20260927 ZJH ② 复查 C15：写 strPath 之前查一眼——盘上那份是更新版本的程序存的就拒绝（返回 true 并写好报错）。
// 收进 Solution::save / RecipeDoc::save 本身：原先只守在 saveSolutionFile，「另存为新配方」自己调 Solution::save 写流程文件，
// 照样把新版本的流程盖成旧格式——而拒绝提示恰好把人引到那条路上
bool refuseOverwriteNewer(const QString& strPath, QString* pErr);

class Flow;
// 20261011 ZJH Q2d：这条流程写盘要的最低格式版本——有默认支 2，否则 1。方案 / 流程文件按全部工位取最大写出
int requiredFormatVersion(const Flow& flow);

}   // namespace quartz::vision
