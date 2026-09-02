#include <doctest/doctest.h>
#include "SpscRingQueue.h"
#include <atomic>
#include <limits>
#include <memory>
#include <thread>
#include <vector>
#include <QtGlobal>

using namespace quartz::foundation;

TEST_CASE("SpscRingQueue: 容量向上取整为 2 的幂，最小 2") {
    CHECK(roundUpPow2(5) == 8);
    CHECK(roundUpPow2(8) == 8);
    CHECK(roundUpPow2(1) == 1);
    CHECK(roundUpPow2(std::numeric_limits<size_t>::max()) == (size_t{1} << 63));   // 20260902 ZJH M5：超大输入不能死循环，钳到 size_t 里最大的 2 的幂
    CHECK(SpscRingQueue<int>(5).capacity() == 8);
    CHECK(SpscRingQueue<int>(1).capacity() == 2);
}

TEST_CASE("SpscRingQueue: 先进先出，全部槽位可用，满了 push 返回 false 并计数") {
    SpscRingQueue<int> q(4);
    CHECK(q.push(1)); CHECK(q.push(2)); CHECK(q.push(3)); CHECK(q.push(4));
    CHECK(q.size() == 4);
    CHECK_FALSE(q.push(5));            // 满
    CHECK(q.droppedCount() == 1);
    int n = 0;
    CHECK(q.pop(n)); CHECK(n == 1);
    CHECK(q.pop(n)); CHECK(n == 2);
    CHECK(q.push(5));                  // 腾出位置后能进
    CHECK(q.pop(n)); CHECK(n == 3);
    CHECK(q.pop(n)); CHECK(n == 4);
    CHECK(q.pop(n)); CHECK(n == 5);
    CHECK_FALSE(q.pop(n));             // 空
    CHECK(q.size() == 0);
}

TEST_CASE("SpscRingQueue: pop 后槽位释放持有的资源") {
    SpscRingQueue<std::shared_ptr<int>> q(2);
    auto p = std::make_shared<int>(7);
    CHECK(q.push(p));
    CHECK(p.use_count() == 2);         // 队列里还有一份
    std::shared_ptr<int> out;
    CHECK(q.pop(out));
    out.reset();
    CHECK(p.use_count() == 1);         // 槽位已清空，不残留引用
}

TEST_CASE("SpscRingQueue: 一个生产者一个消费者传 100000 个数，顺序与数量都对，丢弃计数等于重试次数") {
    constexpr int kCount = 100000;
    SpscRingQueue<int> q(64);
    std::vector<int> vecGot;
    vecGot.reserve(kCount);
    quint64 nRetries = 0;   // 20260902 ZJH 生产者每次撞满队列都算一次重试；按契约每次失败的 push 都计一次丢弃，两者必须相等
    std::atomic<bool> bDone{false};
    std::atomic<int>  nSizeViolations{0};   // 20260902 ZJH 第三个线程并发读 size()，任何一次超过容量就是回绕
    std::thread producer([&] {
        for (int i = 0; i < kCount; ++i) {
            while (!q.push(i)) { ++nRetries; std::this_thread::yield(); }   // 满了让一让再试，数据一个不丢
        }
    });
    std::thread consumer([&] {
        int n = 0;
        while (static_cast<int>(vecGot.size()) < kCount) {
            if (q.pop(n)) vecGot.push_back(n); else std::this_thread::yield();
        }
    });
    std::thread monitor([&] {
        while (!bDone.load(std::memory_order_relaxed)) {
            if (q.size() > q.capacity()) nSizeViolations.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();   // 20260902 ZJH D4：忙等会占满一个核，让出时间片给生产者/消费者线程
        }
    });
    producer.join();
    consumer.join();
    bDone.store(true, std::memory_order_relaxed);
    monitor.join();
    REQUIRE(static_cast<int>(vecGot.size()) == kCount);
    for (int i = 0; i < kCount; ++i) { if (vecGot[static_cast<size_t>(i)] != i) { FAIL("order broken at " << i); } }
    CHECK(q.droppedCount() == nRetries);   // 20260902 ZJH 计数器在并发下必须精确：既不多算也不漏算
    CHECK(nSizeViolations.load() == 0);    // 20260902 ZJH size() 在并发下绝不能回绕
}
