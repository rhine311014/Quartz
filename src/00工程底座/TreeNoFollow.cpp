// 20261029 ZJH 审核 A6-2：不跟随链接 / 联接点的目录树操作（见头文件）
// 20261031 ZJH 审核 P3e：从 10应用 原样下沉到 00工程底座（09界面 也要用），只改了命名空间
#include "TreeNoFollow.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace quartz::foundation {

// 20261006 ZJH 评审 m8：删掉一棵目录树，**不钻链接 / 联接点**（QDir::removeRecursively 在 Windows 上会钻进联接点删目标里的东西）：
// 链接与联接点只删它自己。用来清上一次导入崩在半路留下的旁路目录（不是本次建的，不能假定里面干净）。返回整棵删掉没有
// 20261029 ZJH 审核 A6-2：原样从 AlignImport.cpp 挪来（StationRename 收回源也用它）
bool removeTreeNoFollow(const QString& strDir) {
    const QFileInfo fiRoot(strDir);   // 20261006 ZJH 根本身
    // 20261006 ZJH 根就是链接 / 联接点：只删它自己（目录联接点 rmdir、文件链接 remove）
    if (fiRoot.isSymLink() || fiRoot.isJunction()) {
        return QDir().rmdir(strDir) || QFile::remove(strDir);   // 20261006 ZJH 交回删没删掉
    }
    const QFileInfoList lst = QDir(strDir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);   // 20261006 ZJH 子项
    for (const QFileInfo& fi : lst) {   // 20261006 ZJH 逐个子项
        const QString strPath = fi.absoluteFilePath();   // 20261006 ZJH 子项路径
        // 20261006 ZJH 链接 / 联接点：只删它自己
        if (fi.isSymLink() || fi.isJunction()) {
            if (!QDir().rmdir(strPath)) QFile::remove(strPath);   // 20261006 ZJH 目录联接点 rmdir 不掉再当文件链接删
        } else if (fi.isDir()) {           // 20261031 ZJH 普通目录（不是链接）
            removeTreeNoFollow(strPath);   // 20261006 ZJH 普通目录：递归
        } else {  // 20261031 ZJH 其余都按普通文件删
            // 20261031 ZJH 审核 P3e 复核：删不掉再看是不是只读——Windows 上只读属性挡删除，QDir::removeRecursively 会先补写权限再删一次；
            // 20261031 ZJH 这里替换了它（09界面 三处），同样补，不然只读文件（从只读介质拷来的交付包）连同整串目录都留下。链接走上面那支，不进这里
            if (!QFile::remove(strPath)) {   // 20261006 ZJH 普通文件（删不掉才往下补）
                const QFileDevice::Permissions permOld = QFile::permissions(strPath);   // 20261031 ZJH 它现在的权限
                // 20261031 ZJH 没有写权限（只读）：补上写权限再删一次（同 Qt removeRecursively 的做法）
                if (!(permOld & QFileDevice::WriteUser) && QFile::setPermissions(strPath, permOld | QFileDevice::WriteUser)) {
                    QFile::remove(strPath);   // 20261031 ZJH 再删一次（还删不掉就留着，最后 rmdir 失败交回假）
                }
            }
        }
    }
    return QDir().rmdir(strDir);   // 20261006 ZJH 最后删自己（还有删不掉的东西就失败）
}

// 20261031 ZJH 找目录树里第一个链接或联接点（不钻进去），没有就交回空串
QString firstLinkInTree(const QString& strDir) {
    const QFileInfo fiRoot(strDir);   // 20261029 ZJH 根本身
    // 20261029 ZJH 根就是链接 / 联接点：交回它（不进去看）
    if (fiRoot.isSymbolicLink() || fiRoot.isJunction()) return fiRoot.absoluteFilePath();
    const QFileInfoList lst = QDir(strDir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);   // 20261029 ZJH 子项
    for (const QFileInfo& fi : lst) {   // 20261029 ZJH 逐个子项
        // 20261029 ZJH 链接 / 联接点：就是它
        if (fi.isSymbolicLink() || fi.isJunction()) return fi.absoluteFilePath();
        // 20261029 ZJH 普通目录：往下找（找到就交回）
        if (fi.isDir()) {
            const QString strFound = firstLinkInTree(fi.absoluteFilePath());   // 20261029 ZJH 子树里的第一个
            if (!strFound.isEmpty()) return strFound;   // 20261029 ZJH 找到了
        }
    }
    return QString();   // 20261029 ZJH 整棵树里没有链接
}

}   // namespace quartz::foundation
