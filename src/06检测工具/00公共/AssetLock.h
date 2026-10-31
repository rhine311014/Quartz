#pragma once
// 20260929 ZJH 规范审查 P2-a：训练资产（模型 / 轮廓 / 摘要等文件）按主干名互斥，四个会训练并落盘的算子共用——
// 形状匹配、差分比对、灰度匹配、形变匹配。原来四个 .cpp 各抄一份，只有形状匹配那份带「键先规范化」
//（下面 C1/C2 修复轮 1 Minor 3 那一段），另外三份照抄时漏了：同一个文件换一种写法（反斜杠、大小写、a/./x）
// 就拿到两把锁，互斥形同虚设。合并到这里之后四个算子一律规范化。
// 与 ToolHelpers.h 同样的定位：header-only、全部 inline，不进任何导出表、不改 ABI。inline 函数里的局部静态量在
// 每个算子 DLL 里各有一份——与原来各文件匿名命名空间里的静态量一样，每个算子一张登记表（不同算子的资产文件本就不相交）。
//
// 20260909 ZJH U1-d 终审 C1（并发写同一组模型资产）：新场景是**节点设置窗口点「训练」**把 refImage/trainRequest 推给
// 工位线程（Solution::setParam → applyPendingParams → applyParams → train()），而**本地执行器**（LocalFlowRunner 的
// 工作线程）此刻正好对同一个节点 instantiate + applyParams，也会走进 train()/loadModel()——两条线程、两个
// ShapeMatchTool 实例、同一个 assetStem()。撞车的后果有两种，都是静默的：
//   · 两边同时 WriteShapeModel 到同一个 <stem>.tmp.gshm、同时 commitTmpFile（remove 旧 + rename .tmp）；一方 rename
//     失败 → commitAssets 的失败分支把正式 .model.json 删掉 → 工位下一轮 loadModel 读不到 → ConfigError「未训练」
//   · A 训练中途抛异常，catch 里的 dropTmpFiles 把 B 刚写好、还没提交的 .tmp 一并删掉 → B 的提交必然失败
// 危险**全部在文件系统这一层**：HShapeModel 对象是各实例私有的，HALCON 算子本身线程安全（两条线程写的是不同的
// HShapeModel、只是落到同一批文件），所以一把管住文件读写的锁就够了，绝不能把锁扩到 FindGenericShapeModel——
// 那是每帧都跑的查找，锁在那儿等于把两个工位串成一条流水线。
// 按 assetStem 而不是全局一把锁：不同节点/不同产品的模型文件互不相干，全局锁会让 A 工位的训练平白等 B 工位训完，
// 而按 stem 分锁恰好覆盖「同一批文件」这个真正的共享资源。登记表本身用 s_mtxRegistry 保护；返回 shared_ptr 而不是
// 裸指针/引用，将来若要清理长期不用的表项，已经取到锁对象的线程仍然握着一份有效所有权，不会踩到悬垂引用
// （当前实现只增不删：表项数量等于进程里出现过的模型路径数，有界，不值得为回收再引入一轮生命周期问题）
// 20260909 ZJH C1/C2 修复轮 1（Minor 3）：把路径压成「同一份资产 → 同一把钥匙」的规范形式。下面三组写法指的
// 其实是同一个文件，不规范化就会给同一批文件发出两把不同的锁，互斥当场形同虚设：
//   · `a/./x` 与 `a/x`、`a//x` 与 `a/x` —— QDir::cleanPath 消掉 `.`/`..` 与重复分隔符
//   · `a\x` 与 `a/x` —— Windows 的反斜杠，cleanPath 一并统一成 '/'（recipe 里手写的路径两种都有）
//   · `A/X.gshm` 与 `a/x.gshm` —— NTFS 大小写不敏感，是同一个文件；类 Unix 文件系统则大小写敏感，绝不能压平
// loadModel 比对参考图路径用的也是这一个函数（同一张图换个写法不该被判成「换了参考图」而白重训一次）
// 20260909 ZJH 修复轮 2（边界，务必知道它**不做**什么）：这里只做纯字符串意义上的归一，**不**解析符号链接/junction、
// 不还原 8.3 短名（`PROGRA~1` vs `Program Files`）、不还原 `subst` 出来的虚拟盘符、也不把 UNC（`\\srv\share\x`）
// 与映射盘符（`Z:\x`）认成同一个。这几种写法指的确实是同一个文件，却会拿到**两把**不同的锁、参考图比较也会判成
// 「换了参考图」。可接受的理由：并发的两条线程（工位线程与本地执行器）读的是**同一个节点的同一份参数**，
// 路径串逐字相同，压根产生不出这种分裂；真要收口得走 QFileInfo::canonicalFilePath()，它每次都打一次盘（还会在
// 文件不存在时返回空串），代价压在每一次 applyParams 上，不值
#include <QDir>
#include <QString>
#include <QtGlobal>
#include <map>      // 主干名 → 互斥量的登记表
#include <memory>   // 登记表存 shared_ptr<std::mutex>，取出后锁对象一定还活着
#include <mutex>    // 按主干名互斥读写资产文件

namespace quartz::tools {

// 20260909 ZJH 路径的规范形式（见文件头 Minor 3 与修复轮 2）：同一份资产的不同写法压成同一个键
inline QString normalizePathKey(const QString& strPath) {
    const QString strClean = QDir::cleanPath(strPath);   // 归一 `.`/`..`/重复分隔符，并把 '\\' 统一成 '/'
#ifdef Q_OS_WIN                  // 20261031 ZJH 编译条件：Windows 平台，NTFS 大小写不敏感
    return strClean.toLower();   // Windows：文件系统大小写不敏感，键也必须大小写不敏感
#else  // 20261031 ZJH 其余平台：类 Unix 文件系统大小写敏感
    return strClean;             // 类 Unix：大小写敏感，原样返回
#endif
}

// 20260909 ZJH 取主干名对应的那把锁（见文件头 C1）；调用方拿去 lock_guard，读写同一批资产文件期间一直持有
inline std::shared_ptr<std::mutex> assetLockFor(const QString& strStem) {
    static std::mutex s_mtxRegistry;                                          // 只保护登记表的查找/插入，不是资产锁本身
    static std::map<QString, std::shared_ptr<std::mutex>> s_mapStemLocks;    // 规范化后的主干名 → 它的锁
    // 20260909 ZJH C1/C2 修复轮 1（Minor 3）：键一律走规范化，调用方不必记得自己先归一
    const QString strKey = normalizePathKey(strStem);
    const std::lock_guard<std::mutex> guard(s_mtxRegistry);   // 只保护登记表的查找/插入，不是资产锁本身
    std::shared_ptr<std::mutex>& pLock = s_mapStemLocks[strKey];   // 不存在则默认构造一个空 shared_ptr
    if (!pLock) pLock = std::make_shared<std::mutex>();             // 首次见到这个 stem：建它的锁
    return pLock;   // 调用方拿去 lock_guard；引用计数保证表项即便被别人清掉，这把锁也还活着
}

}   // namespace quartz::tools
