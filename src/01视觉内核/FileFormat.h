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
inline constexpr int kFileFormatVersion = 1;

// 20260927 ZJH o 的格式版本比本程序新：返回 true 并写好报错。strWhat 说是哪种文件，如「方案 / 流程文件」「配方文件」
bool formatTooNew(const QJsonObject& o, const QString& strWhat, QString* pErr);

// 20260927 ZJH 盘上这个文件的格式版本：文件不在 / 读不了 / 不是 JSON 对象 = 0；没写 version = 1。
// 给「覆盖之前先看一眼」用：打开之后文件被更新版本的程序改写过，就不能拿本程序的格式把它盖掉
int fileFormatVersionOf(const QString& strPath);

// 20260927 ZJH ② 复查 C15：写 strPath 之前查一眼——盘上那份是更新版本的程序存的就拒绝（返回 true 并写好报错）。
// 收进 Solution::save / RecipeDoc::save 本身：原先只守在 saveSolutionFile，「另存为新配方」自己调 Solution::save 写流程文件，
// 照样把新版本的流程盖成旧格式——而拒绝提示恰好把人引到那条路上
bool refuseOverwriteNewer(const QString& strPath, QString* pErr);

}   // namespace quartz::vision
