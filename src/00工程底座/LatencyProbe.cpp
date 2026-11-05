#include "LatencyProbe.h"
#include "Clock.h"      // 20261014 ZJH foundation::nowUs（单调时钟，与帧时刻同源）
#include <array>        // 20261014 ZJH 定长槽
#include <atomic>       // 20261014 ZJH 开关、表指针、槽
#include <memory>       // 20261014 ZJH 表的所有权（留到进程结束）
#include <mutex>        // 20261014 ZJH begin / end 串行
#include <vector>       // 20261014 ZJH 全部表
#include <QHash>        // 20261014 ZJH 键 → 下标（建好后只读）
#ifndef NOMINMAX        // 20261031 ZJH 构建系统没定义时才补上
#define NOMINMAX        // 20261014 ZJH 别让 windows.h 的 min / max 宏撞 std::min
#endif
#ifndef WIN32_LEAN_AND_MEAN   // 20261031 ZJH 构建系统没定义时才补上
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>    // 20261014 ZJH GetCurrentProcessorNumber

namespace quartz::foundation {

namespace {

constexpr int kStageCount = static_cast<int>(LatencyProbe::Stage::Count);   // 20261014 ZJH 段数

// 20261014 ZJH 一个点的原子存放：时刻与处理器号分开存（各自原子；读到「时刻新、处理器号旧」只是这一笔的处理器号对不上，不撕裂内存）
struct Slot {
    std::atomic<qint64> nUs{0};    // 20261014 ZJH 0 = 没打
    std::atomic<int>    nCpu{-1};  // 20261014 ZJH -1 = 没打
    // 20261031 ZJH 清成「没打」：时刻 0、处理器号 -1
    void reset() {
        nUs.store(0, std::memory_order_relaxed);  // 20261031 ZJH 时刻归零 = 没打
        nCpu.store(-1, std::memory_order_relaxed);  // 20261031 ZJH 处理器号 -1 = 没打
    }
};

// 20261014 ZJH 一份键表：键 → 下标在 begin 里建好之后只读（多线程并发 constFind 安全）；槽是原子量
struct Table {
    QHash<QString, int> mapIndex;   // 20261014 ZJH 键 → 下标
    QStringList         lstKeys;    // 20261014 ZJH 按给的顺序、去重、截到上限
    std::array<std::array<Slot, kStageCount>, LatencyProbe::kMaxKeys> arrSlots;   // 20261014 ZJH 每个键每一段一个点
    std::array<Slot, kStageCount> arrShot;   // 20261014 ZJH 不分相机的点
};

std::atomic<bool>   s_bOn{false};          // 20261014 ZJH 开关
std::atomic<Table*> s_pTable{nullptr};     // 20261014 ZJH 当前表（原子发布：先建好再换上）
std::mutex          s_mutexLife;           // 20261014 ZJH begin / end 串行（打点从不取它）

// 20261014 ZJH 全部表：旧表不释放，留到进程结束——打点线程可能还拿着旧指针（裁定 Q12a-R2；基准一次只开几十次，一份几十 KB）
std::vector<std::unique_ptr<Table>>& allTables() {
    static std::vector<std::unique_ptr<Table>> s_vec;   // 20261014 ZJH 只在 s_mutexLife 里改
    return s_vec;  // 20261031 ZJH 返回进程内唯一的表集合
}

// 20261014 ZJH 段越界判定（含负数）
bool stageOk(LatencyProbe::Stage eStage) {
    const int n = static_cast<int>(eStage);   // 20261014 ZJH 段号
    return n >= 0 && n < kStageCount;         // 20261014 ZJH [0, 段数)
}

// 20261014 ZJH 写一个点：时刻 + 此刻的逻辑处理器号
void writeSlot(Slot& slot, qint64 nUs) {
    slot.nUs.store(nUs, std::memory_order_relaxed);  // 20261031 ZJH 写时刻（relaxed：只求这一笔自己不撕裂）
    // 20261031 ZJH 再写此刻所在的逻辑处理器号，看落在大核还是小核
    slot.nCpu.store(static_cast<int>(GetCurrentProcessorNumber()), std::memory_order_relaxed);
}

// 20261014 ZJH 读一个点
LatencyProbe::Point readSlot(const Slot& slot) {
    LatencyProbe::Point p;   // 20261014 ZJH 结果
    p.nUs = slot.nUs.load(std::memory_order_relaxed);  // 20261031 ZJH 读时刻
    p.nCpu = slot.nCpu.load(std::memory_order_relaxed);  // 20261031 ZJH 读处理器号
    return p;   // 20261014 ZJH 时刻与处理器号
}

// 20261014 ZJH 关着返回空：打点的快路径（关着时只有这一次 relaxed 读）
Table* liveTable() {
    if (!s_bOn.load(std::memory_order_relaxed)) return nullptr;   // 20261014 ZJH 关着
    return s_pTable.load(std::memory_order_acquire);              // 20261014 ZJH 与 begin 的 release 配对：看得见建好的表
}

// 20261014 ZJH 键 → 槽行（关着、键不在表里返回空）
std::array<Slot, kStageCount>* rowOf(Table* pTable, const QString& strKey) {
    if (!pTable) return nullptr;   // 20261014 ZJH 关着
    const auto it = pTable->mapIndex.constFind(strKey);   // 20261014 ZJH 只读查找
    if (it == pTable->mapIndex.cend()) return nullptr;    // 20261014 ZJH 不在表里
    return &pTable->arrSlots[static_cast<std::size_t>(it.value())];   // 20261014 ZJH 这个键的一行
}

}   // namespace

bool LatencyProbe::on() { return s_bOn.load(std::memory_order_relaxed); }  // 20261031 ZJH 开着没有，一次 relaxed 原子读

// 20261031 ZJH 换一份新键表并打开探针：新表先建好再原子发布
void LatencyProbe::begin(const QStringList& lstKeys) {
    auto pNew = std::make_unique<Table>();   // 20261014 ZJH 新表（槽缺省就是空点）
    for (const QString& strKey : lstKeys) {   // 20261014 ZJH 按给的顺序、去重、截到上限
        if (pNew->lstKeys.size() >= kMaxKeys) break;   // 20261014 ZJH 到上限：后面的丢掉
        if (pNew->mapIndex.contains(strKey)) continue;   // 20261014 ZJH 重复：只留第一个
        pNew->mapIndex.insert(strKey, static_cast<int>(pNew->lstKeys.size()));  // 20261031 ZJH 键 → 它在键表里的下标
        pNew->lstKeys << strKey;                   // 20261031 ZJH 按给的顺序记下键
    }
    std::lock_guard<std::mutex> lk(s_mutexLife);   // 20261014 ZJH 与别的 begin / end 串行
    Table* pRaw = pNew.get();                      // 20261014 ZJH 要发布的指针
    allTables().push_back(std::move(pNew));        // 20261014 ZJH 所有权留到进程结束
    s_pTable.store(pRaw, std::memory_order_release);   // 20261014 ZJH 先发布表
    s_bOn.store(true, std::memory_order_release);      // 20261014 ZJH 再打开
}

// 20261031 ZJH 关掉探针，键表与已打的点都留着
void LatencyProbe::end() {
    std::lock_guard<std::mutex> lk(s_mutexLife);   // 20261014 ZJH 与 begin 串行
    s_bOn.store(false, std::memory_order_release);   // 20261014 ZJH 只关开关：表留着，读得出最后一拍
}

// 20261031 ZJH 清零当前键表的全部点，键表与开关不变
void LatencyProbe::clear() {
    Table* pTable = s_pTable.load(std::memory_order_acquire);   // 20261014 ZJH 当前表（关着也清：读的是它）
    if (!pTable) return;   // 20261014 ZJH 从没 begin 过
    for (auto& row : pTable->arrSlots) {   // 20261014 ZJH 每个键每一段
        for (Slot& slot : row) slot.reset();           // 20261031 ZJH 这一行的每一段都清成没打
    }
    for (Slot& slot : pTable->arrShot) slot.reset();   // 20261014 ZJH 不分相机的点
}

// 20261031 ZJH 按相机名打点，时刻取此刻
void LatencyProbe::mark(const QString& strKey, Stage eStage) {
    Table* pTable = liveTable();   // 20261014 ZJH 关着 = 空
    if (!pTable || !stageOk(eStage)) return;   // 20261014 ZJH 关着 / 段越界
    std::array<Slot, kStageCount>* pRow = rowOf(pTable, strKey);   // 20261014 ZJH 这个键的一行
    if (!pRow) return;   // 20261014 ZJH 不在表里
    writeSlot((*pRow)[static_cast<std::size_t>(eStage)], nowUs());   // 20261014 ZJH 此刻
}

// 20261031 ZJH 按相机名打点，时刻用调用方给的
void LatencyProbe::markAt(const QString& strKey, Stage eStage, qint64 nUs) {
    Table* pTable = liveTable();   // 20261014 ZJH 关着 = 空
    if (!pTable || !stageOk(eStage)) return;   // 20261014 ZJH 关着 / 段越界
    std::array<Slot, kStageCount>* pRow = rowOf(pTable, strKey);   // 20261014 ZJH 这个键的一行
    if (!pRow) return;   // 20261014 ZJH 不在表里
    writeSlot((*pRow)[static_cast<std::size_t>(eStage)], nUs);   // 20261014 ZJH 调用方给的时刻
}

// 20261031 ZJH 打一个不分相机的点（端口两段），时刻取此刻
void LatencyProbe::markShot(Stage eStage) {
    Table* pTable = liveTable();   // 20261014 ZJH 关着 = 空
    if (!pTable || !stageOk(eStage)) return;   // 20261014 ZJH 关着 / 段越界
    writeSlot(pTable->arrShot[static_cast<std::size_t>(eStage)], nowUs());   // 20261014 ZJH 此刻
}

// 20261031 ZJH 读当前键表的拷贝
QStringList LatencyProbe::keys() {
    std::lock_guard<std::mutex> lk(s_mutexLife);   // 20261014 ZJH 读表的键（与 begin 串行：拷一份）
    Table* pTable = s_pTable.load(std::memory_order_acquire);   // 20261014 ZJH 当前表
    return pTable ? pTable->lstKeys : QStringList();   // 20261014 ZJH 从没 begin 过 = 空
}

// 20261031 ZJH 读某个键某一段的点，越界返回空点
LatencyProbe::Point LatencyProbe::point(int nKey, Stage eStage) {
    Table* pTable = s_pTable.load(std::memory_order_acquire);   // 20261014 ZJH 当前表（关着也读得出）
    if (!pTable || !stageOk(eStage) || nKey < 0 || nKey >= static_cast<int>(pTable->lstKeys.size())) return Point();   // 20261014 ZJH 越界 = 空点
    return readSlot(pTable->arrSlots[static_cast<std::size_t>(nKey)][static_cast<std::size_t>(eStage)]);   // 20261014 ZJH 读
}

// 20261031 ZJH 读一个不分相机的点，越界返回空点
LatencyProbe::Point LatencyProbe::shotPoint(Stage eStage) {
    Table* pTable = s_pTable.load(std::memory_order_acquire);   // 20261014 ZJH 当前表
    if (!pTable || !stageOk(eStage)) return Point();   // 20261014 ZJH 越界 = 空点
    return readSlot(pTable->arrShot[static_cast<std::size_t>(eStage)]);   // 20261014 ZJH 读
}

}   // namespace quartz::foundation
