// 20261031 ZJH 审核 P3e 复核：00工程底座 TreeNoFollow 的直接用例。
// 20261031 ZJH removeTreeNoFollow 在 P3e 里替换了 09界面 三处 QDir::removeRecursively（部署模型拷了一半 / 换不上时删目标、模板页析构删离线评估临时目录），
// 20261031 ZJH 替换不能丢掉原来那个函数的语义：Windows 上只读属性挡删除，removeRecursively 遇到删不掉的只读文件会先补上写权限再删一次
#include "TreeNoFollow.h"

#include <doctest/doctest.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

// 20261031 ZJH 审核 P3e 复核：目录树里有只读文件（交付包从只读介质拷来，QFile::copy 把只读属性一并拷过去）——
// 20261031 ZJH 修复前 removeTreeNoFollow 只调一次 QFile::remove，只读文件删不掉，连同它所在的整串目录都留下、返回假；removeRecursively 是删得掉的
TEST_CASE("Audit P3e review: removeTreeNoFollow deletes read-only files the way QDir::removeRecursively did") {
    QTemporaryDir tmp;                                                    // 20261031 ZJH 临时根（收尾由它删：它内部用 removeRecursively，只读也删得掉）
    REQUIRE(tmp.isValid());                                               // 20261031 ZJH 前提：临时目录建成了
    const QString strRoot = tmp.path() + QStringLiteral("/model");       // 20261031 ZJH 要删的目录树（模拟拷进配方的模型目录）
    const QString strFile = strRoot + QStringLiteral("/sub/weights.bin");   // 20261031 ZJH 子目录里的一份只读文件（顺带走一层递归）
    REQUIRE(QDir().mkpath(QFileInfo(strFile).absolutePath()));            // 20261031 ZJH 先建它所在的目录
    {
        QFile f(strFile);                                                 // 20261031 ZJH 写进一点内容
        REQUIRE(f.open(QIODevice::WriteOnly));                            // 20261031 ZJH 前提：写得进
        f.write("w");                                                     // 20261031 ZJH 内容随便
    }
    // 20261031 ZJH 去掉写权限：Windows 上即打上只读属性
    REQUIRE(QFile::setPermissions(strFile, QFileDevice::ReadOwner | QFileDevice::ReadUser));
    REQUIRE_FALSE(QFileInfo(strFile).isWritable());                       // 20261031 ZJH 前提：确实是只读了
    CHECK(quartz::foundation::removeTreeNoFollow(strRoot));               // 20261031 ZJH 整棵删掉了（修复前：返回假）
    CHECK_FALSE(QFileInfo::exists(strFile));                              // 20261031 ZJH 只读文件也删了（修复前：还在）
    CHECK_FALSE(QFileInfo::exists(strRoot));                              // 20261031 ZJH 目录本身也没了（修复前：被只读文件挡着删不掉）
}
