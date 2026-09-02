#include <doctest/doctest.h>
#include "ByteBlockPool.h"
#include <QString>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <set>
#include <thread>
#include <vector>

using namespace quartz::foundation;

TEST_CASE("ByteBlockPool: 参数校验，块大小向上取整到 64 的倍数，只能 init 一次") {
    ByteBlockPool pool;
    QString strErr;
    CHECK_FALSE(pool.init(0, 4, &strErr));  CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(pool.init(100, 0, &strErr));
    CHECK(pool.init(100, 4, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(pool.stats().nBlockBytes == 128);
    CHECK(pool.stats().nTotal == 4);
    CHECK(pool.stats().nFree == 4);
    CHECK_FALSE(pool.init(100, 4, &strErr));   // 已初始化
}

TEST_CASE("ByteBlockPool: 借出的块互不重叠、64 字节对齐、都在池内") {
    ByteBlockPool pool;
    REQUIRE(pool.init(1000, 3, nullptr));
    std::set<quint8*> setPtrs;
    for (int i = 0; i < 3; ++i) {
        ByteBlock* p = pool.acquire();
        REQUIRE(p);
        CHECK(p->nBytes == 1024);
        CHECK(reinterpret_cast<std::uintptr_t>(p->pData) % 64 == 0);
        CHECK(pool.owns(p->pData));
        CHECK(setPtrs.insert(p->pData).second);       // 不重复
        std::memset(p->pData, 0xA5 + i, p->nBytes);   // 写满不越界（配合调试堆/ASan 才看得见，这里保证不崩）
    }
    CHECK(pool.acquire() == nullptr);                  // 池空
    CHECK(pool.stats().nFailed == 1);
    CHECK(pool.stats().nPeakUsed == 3);
    int nStack = 0;
    CHECK_FALSE(pool.owns(&nStack));
}

TEST_CASE("ByteBlockPool: 外来块与重复归还被拒绝，归还后可再借") {
    ByteBlockPool pool;
    REQUIRE(pool.init(64, 2, nullptr));
    ByteBlock stranger;
    CHECK_FALSE(pool.release(&stranger));
    CHECK_FALSE(pool.release(nullptr));
    ByteBlock* p = pool.acquire();
    REQUIRE(p);
    CHECK(pool.release(p));
    CHECK_FALSE(pool.release(p));
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.acquire() == p);                        // 后进先出
}

TEST_CASE("ByteBlockPool: RAII 守卫离开作用域自动归还") {
    ByteBlockPool pool;
    REQUIRE(pool.init(64, 1, nullptr));
    {
        ByteBlockGuard guard = acquireGuard(pool);
        REQUIRE(guard);
        CHECK(pool.stats().nUsed == 1);
        guard->pData[0] = 7;
    }
    CHECK(pool.stats().nUsed == 0);
}

TEST_CASE("ByteBlockPool: 四个线程并发借还 5000 次，块不串、最后全回池") {
    ByteBlockPool pool;
    REQUIRE(pool.init(256, 8, nullptr));
    std::atomic<int> nFailures{0};
    std::atomic<int> nCorrupt{0};
    std::vector<std::thread> vecThreads;
    for (int t = 0; t < 4; ++t) {
        vecThreads.emplace_back([&, t] {
            for (int i = 0; i < 5000; ++i) {
                ByteBlock* p = pool.acquire();
                if (!p) { ++nFailures; continue; }
                std::memset(p->pData, t, p->nBytes);              // 写上自己的线程号
                if (p->pData[0] != t || p->pData[p->nBytes - 1] != t) ++nCorrupt;   // 别人同时写了就串
                pool.release(p);
            }
        });
    }
    for (auto& th : vecThreads) th.join();
    CHECK(nFailures.load() == 0);
    CHECK(nCorrupt.load() == 0);
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.stats().nFree == 8);
}
