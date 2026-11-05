#pragma once
// 20261029 ZJH 审核 A6-2：不跟随链接 / 联接点的目录树操作——10应用 里删、拷、比现场目录的地方共用（AlignImport 清旁路、StationRename 收回源与拷 / 比对前核）。
// 20261029 ZJH QDir::removeRecursively 与 QDirIterator(Subdirectories) 在 Windows 上会钻进联接点（mklink /J）：删的、拷的、比的是链接指向的别处
// 20261029 ZJH （现场常把大目录挪到别的盘再链回来）。Qt 的 isSymLink / NoSymLinks 认不出联接点，必须另问 isJunction（DiskJanitor.h、存储设计 R20 同一条）
// 20261031 ZJH 审核 P3e：从 10应用 下沉到 00工程底座——09界面 也要删目录树（部署模型拷了一半 / 换不上时删目标、模板页析构删离线评估临时目录），
// 20261031 ZJH 而 09界面 依赖不到 10应用（组合根）；只此一份，10应用 改调这里。命名空间随之从 quartz::app 改成 quartz::foundation。
// 20261031 ZJH 无状态的纯函数（同 AtomicFile / ProcMemory）：留在静态库里，exe 与各 DLL 各链一份没有单例对不上的问题
#include <QString>

namespace quartz::foundation {

// 20261006 ZJH 删掉一棵目录树，不钻链接 / 联接点：链接与联接点只删它自己（根本身是链接也只删链接）。返回整棵删掉没有
// 20261029 ZJH 审核 A6-2：原在 AlignImport.cpp 的匿名命名空间里，挪到这里给 StationRename 共用
// 20261031 ZJH 审核 P3e 复核：只读的普通文件先补写权限再删（与 QDir::removeRecursively 一致，替换它不丢这条语义）
bool removeTreeNoFollow(const QString& strDir);

// 20261029 ZJH 审核 A6-2：树里（含根本身）第一个符号链接 / 联接点的绝对路径；没有 = 空。只看不跟：不进链接里去找。
// 20261029 ZJH 认链接用 isSymbolicLink（不用 isSymLink：那个把 .lnk 快捷方式也算进去，快捷方式只是个普通文件）
QString firstLinkInTree(const QString& strDir);

}   // namespace quartz::foundation
