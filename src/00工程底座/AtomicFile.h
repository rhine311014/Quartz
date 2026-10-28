#pragma once
// 20261021 ZJH HC13-P1（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R1-1）：配置 / 方案文件的原子写。
// 原来几处出口用 QFile + Truncate 直接覆盖：写到一半断电、磁盘满、U 盘拔掉，目标文件就成了半截——流程文件被所有配方共用，坏一份全挂。
// 这里用 QSaveFile：先写同目录的临时文件，commit 时才原子替换目标；任何一步失败目标一字不动。
// 无状态的纯函数（同 ProcMemory）：留在静态库里，exe 与各 DLL 各链一份没有单例对不上的问题
#include <QByteArray>
#include <QString>
#include <functional>

namespace quartz::foundation {

// 20261021 ZJH 备份文件名：<目标>.bak（与目标同目录、同名加后缀；读坏了退它）
QString backupPathOf(const QString& strPath);

// 20261021 ZJH 原子写一个文件。bKeepBak 真且目标已在：替换之前先把目标**复制**成 <目标>.bak（先复制到临时名、再换名盖掉旧 bak；
// 复制失败只记警告、旧 bak 不动、不挡保存——备份是锦上添花，为它存不了盘得不偿失）。目录不存在先建。
// 20261021 ZJH 评审 A-I4 / B-m3：fnTargetOk 非空时先问它「目标现在的内容还像样吗」——不像样（这一次正是从 bak 恢复后的修复性存盘）就**不刷新** bak，
// 否则好备份会被坏文件盖掉，这一次 commit 再失败就两份都坏。
// 返回真 = 新内容已整份落盘；假 = 目标保持原样，*pErr 写原因（界面语言）
bool writeFileAtomic(const QString& strPath, const QByteArray& bytes, bool bKeepBak, QString* pErr,
                     const std::function<bool(const QByteArray&)>& fnTargetOk = nullptr);

// 20261021 ZJH 评审 A-I4：JSON 文件的「像样」判据（能解析成对象）——给 Solution / RecipeDoc 的存盘用
bool looksLikeJsonObject(const QByteArray& bytes);

}
