#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：一个 BV 工位的对位运行数据（品种表 / 标定 / SearchData）的唯一读写方。
//
// 目录（recipes/align/<BV工位>/，归本类独占；模板资产不放这里，放 assets/align/<BV工位>/）：
//   products.json        品种表（AlignProductTable）
//   calib/NNN.json       品种 NNN 的标定（AlignCalibRecord；没有文件 = 还没标定）
//   search/NNN.json      品种 NNN 的上次搜索结果（AlignSearchData；没有文件 = 空缓存）
// NNN = 品种下标 + 1、三位补零（与 BV Jobs\NNN 同口径）。读写类的工程做法仿 CalibTable：QSaveFile 原子写、格式版本、
// load(save()) 恒等（同一份数据写出的字节逐字相同）、失败不留半套。
//
// ── 线程契约（写时复制）──────────────────────────────────────────────────────
//   · **任意线程可读、可写**。典型用法：引擎线程写（FOFS 改补偿、FSPC 切品种、FCLB 出标定结果、拍照落 SearchData），
//     界面线程读（显示品种、补偿表、标定结果）。
//   · 读：products() / calib(i) / searchData(i) / view() 返回 **shared_ptr<const T> 快照**。快照不可变——拿到之后
//     别的线程再怎么写，手里这份都不会变，也不会被撕裂（不会读到一半新一半旧）。读只在一把短锁里拷一下指针，**不碰磁盘**，
//     所以界面读永远不会因为引擎在写盘而卡住。
//   · 写：所有写入串行化（一把写锁，含 load）。步骤固定为「拷当前快照 → 改 → 校验（toJson 再 fromJson，能写出的就一定读得回）
//     → 原子落盘 → 落盘成功才发布新快照」。**落盘失败则内存与磁盘都不变**，返回假并给原因——不会出现「内存改了、盘上没改」，
//     重启后看到的永远是最后一次成功发布的那份（S-RT-11「重启可恢复」）。
//   · 写锁里会做磁盘 IO（几 ms 到几十 ms），所以写不要放在界面线程的热路径里频繁调；读不受影响。
//   · 回调与审计不在本类：谁写谁负责通知界面（P1-6 的 AlignBridge 投回主线程）与记审计（Audit 归界面 / 组合根）。
//
// ── 只有「已成功加载」才能写（S-CFG-17 / X-15 的写入口）────────────────────────
//   · 构造后是「未加载」，load() 失败后是「上次加载失败」：这两种状态下全部写接口一律拒绝，报错带上次失败的原因。
//     否则以内存里的空表为底调一次 ensureProductCount，就会用缺省品种把盘上完好的 products.json 整份盖掉——
//     那正是 BV 「加载失败后静默重建」（X-15）换了个入口。
//   · 每次写之前比对 products.json 的指纹（大小 + 修改时间 + 内容哈希）与本实例上次加载 / 上次写入时的是否一致：
//     对不上说明目录被外部整套替换过（BV 导入 commit、手工拷贝），手里是旧快照，拒绝写，必须先 load()。
//   · 一个目录只该有一个实例（唯一读写方）；指纹比对是兜底，不是让多个实例并发写的许可。
//
// ── 失败不留半套 ─────────────────────────────────────────────────────────────
//   · 单文件写：QSaveFile 写临时文件再原子替换，失败原文件不动。
//   · 整套写（writeAll）：先在旁边的 <目录>.staging 里写全，再「旧目录改名为 .old → staging 改名为正式 → 删 .old」。
//     任何一步失败都回滚并检查回滚本身是否成功，正式目录要么是旧的整套、要么是新的整套；回滚失败如实报出旧数据在哪。
//     进程恰好死在两次改名之间时，下次 load() 发现正式目录不在（或是空目录）而 .old 在，就把 .old 改回来并给一条告警；
//     正式目录缺 products.json 却有别的文件、旁边又有 .old，说明回滚没做完，load() 报错点名两处，不猜。
//     正式目录是符号链接 / 联接点时拒绝整套替换（会删到链接目标）；删除旁路与 .old 一律不跟随链接（alignRemoveTree）。
//     盘上任一 *.json（不只 products.json）是更新版本的程序存的，整套写拒绝。
//   · BV 导入（BvConfigImporter::commit）一批换多个工位：对换前在 recipes/align/ 写对换日志，进程中途死掉时，
//     load() 看到日志里有本工位就拒绝加载（数据可能新旧混合），由导入器的恢复整批回滚后再加载。
//   · 读失败（S-CFG-17）：products.json 或任一 calib/NNN.json 坏了 → load() 报错并保留原文件，**不静默重建**（BV 会用缺省覆盖，
//     那是 X-15，有意偏离）；products.json 不在但 calib/ 或 search/ 里有数据，同样按损坏报错，不当空表；
//     search/NNN.json 只是缓存，坏了给告警、按空缓存起（文件下次拍照时覆盖）。
// ============================================================================
#include "AlignCalibRecord.h"   // AlignCalibRecord
#include "AlignDataFile.h"      // AlignStoreShape、文件头与原子写
#include "AlignProduct.h"       // AlignProductTable
#include "AlignSearchData.h"    // AlignSearchData
#include <QByteArray>           // products.json 指纹
#include <QString>              // 路径与报错
#include <QStringList>          // 告警
#include <QVector>              // 每品种一份的标定 / SearchData
#include <atomic>               // std::atomic：加载状态的无锁镜像
#include <functional>           // std::function：品种表编辑回调
#include <memory>               // std::shared_ptr：不可变快照
#include <mutex>                // std::mutex：状态锁与写锁
#include <utility>              // 20261029 ZJH std::move：用例钩子的移交

namespace quartz::align {

// 20261005 ZJH 同一时刻三类数据的一致快照（界面一次刷新整页时用，免得品种表与标定来自不同时刻）
struct AlignStoreView {
    std::shared_ptr<const AlignProductTable> pProducts;            // 20261005 ZJH 品种表
    QVector<std::shared_ptr<const AlignCalibRecord>> vecCalib;     // 20261005 ZJH 每个品种的标定（下标 = 品种号）
    QVector<std::shared_ptr<const AlignSearchData>> vecSearch;     // 20261005 ZJH 每个品种的 SearchData（下标 = 品种号）
};

// 20261005 ZJH 整套写（writeAll）的输入：BV 导入的产物
struct AlignStoreData {
    AlignProductTable products;          // 20261005 ZJH 品种表
    QVector<AlignCalibRecord> vecCalib;  // 20261005 ZJH 每个品种一份标定（长度 = 品种数；没标定的给 makeDefault）
    QVector<AlignSearchData> vecSearch;  // 20261005 ZJH 每个品种一份 SearchData（长度 = 品种数）
};

class AlignDataStore {
public:
    // 20261005 ZJH strRootDir - 这个 BV 工位的数据目录（一般由 dirFor 算）；shape - 工位形状（位置数、扩展数，来自结构配置）。
    // 构造不碰磁盘；没 load 之前是空表（0 个品种）
    AlignDataStore(const QString& strRootDir, const AlignStoreShape& shape);
    AlignDataStore(const AlignDataStore&) = delete;              // 20261005 ZJH 唯一读写方：不可拷贝
    AlignDataStore& operator=(const AlignDataStore&) = delete;   // 20261005 ZJH 不可赋值

    // 20261005 ZJH <recipes>/align/<工位>（工位名就是 AlignWorkstationConfig::strName，已保证能当目录名）
    static QString dirFor(const QString& strRecipesDir, const QString& strWorkstation);
    const QString& rootDir() const { return m_strRootDir; }      // 20261005 ZJH 数据目录
    const AlignStoreShape& shape() const { return m_shape; }     // 20261005 ZJH 工位形状
    QString productsPath() const;                                // 20261005 ZJH products.json 的路径
    QString calibPath(int nProduct) const;                       // 20261005 ZJH calib/NNN.json 的路径
    QString searchPath(int nProduct) const;                      // 20261005 ZJH search/NNN.json 的路径

    // 20261005 ZJH 从盘上整套读进来。目录不存在、或目录里什么数据都没有 = 空表（0 个品种，合法，之后 ensureProductCount 建满）。
    // 任何必需文件坏了（含 products.json 不在而 calib/ search/ 有数据）返回假并点名，内存保持原样、盘上文件不动，
    // 本实例进入「上次加载失败」状态、拒绝一切写，直到下一次 load 成功；SearchData 坏了进 pWarn（可空）、按空缓存起
    bool load(QString* pErr, QStringList* pWarn = nullptr);
    // 20261005 ZJH 是否处于「已成功加载」状态（只有这时写接口才放行）
    bool isLoaded() const;

    // ---------------- 读（任意线程；只拷指针，不碰磁盘）----------------
    std::shared_ptr<const AlignProductTable> products() const;          // 20261005 ZJH 品种表快照（永不为空指针）
    std::shared_ptr<const AlignCalibRecord> calib(int nProduct) const;  // 20261005 ZJH 某品种的标定快照；越界返回空指针
    std::shared_ptr<const AlignSearchData> searchData(int nProduct) const;   // 20261005 ZJH 某品种的 SearchData 快照；越界返回空指针
    AlignStoreView view() const;                                        // 20261005 ZJH 三类数据同一时刻的快照
    int productCount() const;                                           // 20261005 ZJH 品种数
    int currentIndex() const;                                           // 20261005 ZJH 当前品种号

    // ---------------- 写（任意线程；串行化；先落盘成功再发布）----------------
    // 20261005 ZJH 品种表编辑回调：在当前品种表的**副本**上改；返回假（并写原因）则整次放弃。
    // 回调在写锁里执行：里面可以调读接口，**不能再调本类的任何写接口或 load**（写锁不可重入，会自锁）
    using ProductEditFn = std::function<bool(AlignProductTable* pTable, QString* pErr)>;
    // 20261005 ZJH 通用编辑：拷 → 改 → 校验 → 写 products.json → 发布。品种只补不删（S-CFG-08）：改后品种数变少直接拒绝
    bool editProducts(const ProductEditFn& fnEdit, QString* pErr);
    // 20261005 ZJH 切当前品种（FSPC / 界面）。品种与标定同号（S-CFG-16）：标定跟着这个号走，不另存
    bool setCurrentIndex(int nIndex, QString* pErr);
    // 20261005 ZJH 改一组补偿（FOFS）：nGroup ∈ [0, 25)
    bool setOffset(int nProduct, int nGroup, const OffsetEntry& entry, QString* pErr);
    // 20261005 ZJH 品种数补齐（S-CFG-08：只补不删）；新品种的标定与 SearchData 是缺省（不写文件：没有文件就是缺省）
    bool ensureProductCount(int nCount, QString* pErr);
    // 20261005 ZJH 存一个品种的标定（FCLB 完成、界面改标定参数）：形状必须与工位一致
    bool saveCalib(int nProduct, const AlignCalibRecord& rec, QString* pErr);
    // 20261005 ZJH 存一个品种的 SearchData（拍照指令后、对位成功清状态后）：形状必须与工位一致
    bool saveSearchData(int nProduct, const AlignSearchData& data, QString* pErr);

    // 20261005 ZJH 整套写：先写到 <目录>.staging，全部成功再与正式目录对换；任何一步失败正式目录保持原样。
    // 正式目录是链接、盘上任一文件是更新版本、上次中断还没恢复（.old 在而正式目录不在）都拒绝。
    // 调用方负责先停掉使用这个目录的引擎，写完再对已有的 AlignDataStore 调 load()（不 load 的旧实例写会被指纹比对拒绝）
    static bool writeAll(const QString& strRootDir, const AlignStoreShape& shape, const AlignStoreData& data, QString* pErr);

    // 20261029 ZJH 全仓审核 A1-5：只给用例——editProducts 里品种表落盘成功之后、重算指纹之前调（在写锁里、调用写接口的线程上），
    // 用来模拟「刚写完的那一刻文件被别的程序短暂独占（杀毒软件）」；生产代码不设。不能在里面调本类的写接口或 load（写锁不可重入）
    void setAfterProductsWriteForTest(std::function<void()> fn) { m_fnAfterProductsWriteForTest = std::move(fn); }

private:
    // 20261005 ZJH 加载状态（只在写锁里读写）
    enum class LoadState {
        NotLoaded,   // 20261005 ZJH 构造后还没 load
        Loaded,      // 20261005 ZJH 最近一次 load 成功
        Failed,      // 20261005 ZJH 最近一次 load 失败（原因在 m_strLoadError）
    };

    // 20261005 ZJH 一份完整状态：全是不可变对象的指针，拷贝它只拷指针
    struct State {
        std::shared_ptr<const AlignProductTable> pProducts;          // 20261005 ZJH 品种表
        QVector<std::shared_ptr<const AlignCalibRecord>> vecCalib;   // 20261005 ZJH 每品种标定
        QVector<std::shared_ptr<const AlignSearchData>> vecSearch;   // 20261005 ZJH 每品种 SearchData
    };

    State snapshot() const;   // 20261005 ZJH 在状态锁里拷一份指针表
    // 20261005 ZJH 校验并原子写品种表（不发布）
    bool writeProducts(const AlignProductTable& table, QString* pErr) const;
    // 20261005 ZJH 把标定 / SearchData 指针表补齐到 nCount 个（新增的用缺省；不缩）
    void padRecords(State* pState, int nCount) const;
    // 20261005 ZJH 进程死在整套写的两次改名之间时，把 .old 改回正式目录（load 开头调）；回滚没做完的残局报错不猜
    bool recoverInterruptedSwap(QStringList* pWarn, QString* pErr) const;
    // 20261005 ZJH BV 导入的对换日志里有没有本工位（有 = 上次导入中途中断、数据可能新旧混合，拒绝加载）
    bool checkImportJournal(QString* pErr) const;
    // 20261005 ZJH 写前检查（写锁里调）：必须已成功加载，且 products.json 的指纹与上次加载 / 写入时一致
    bool checkWritable(QString* pErr) const;

    QString m_strRootDir;              // 20261005 ZJH 数据目录（构造后不变，读它不用锁）
    AlignStoreShape m_shape;           // 20261005 ZJH 工位形状（构造后不变）
    mutable std::mutex m_mutexState;   // 20261005 ZJH 状态锁：只护 m_state 指针表的拷贝与替换，临界区里没有磁盘 IO
    std::mutex m_mutexWrite;           // 20261005 ZJH 写锁：串行化全部写与 load，读改写之间不会被别的写插进来
    State m_state;                     // 20261005 ZJH 当前发布的状态
    // 20261005 ZJH 以下三项只在写锁 m_mutexWrite 里读写（load 与全部写接口都持这把锁）
    LoadState m_eLoadState = LoadState::NotLoaded;   // 20261005 ZJH 加载状态
    QString m_strLoadError;                          // 20261005 ZJH 上次加载失败的原因（写接口拒绝时带上它）
    QByteArray m_baProductsPrint;                    // 20261005 ZJH 上次加载 / 写入后 products.json 的指纹（空 = 当时没有文件）
    std::atomic<bool> m_bLoaded{false};              // 20261005 ZJH 「已成功加载」的无锁镜像：isLoaded() 读它，不等写锁里的磁盘 IO
    std::function<void()> m_fnAfterProductsWriteForTest;   // 20261029 ZJH 全仓审核 A1-5：见 setAfterProductsWriteForTest（只给用例，生产为空）
};

}  // namespace quartz::align
