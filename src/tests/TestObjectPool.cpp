#include <doctest/doctest.h>
#include "ObjectPool.h"
#include <atomic>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace quartz::foundation;

namespace {
struct Widget {
    int nResetCount = 0;
    int nValue = 0;
};
ObjectPool<Widget>::Factory widgetFactory() { return [] { return std::make_unique<Widget>(); }; }
ObjectPool<Widget>::ResetFn widgetReset()   { return [](Widget& w) { ++w.nResetCount; w.nValue = 0; }; }
}

TEST_CASE("ObjectPool: 后进先出，刚还回来的先被借走") {
    ObjectPool<Widget> pool(4, widgetFactory(), widgetReset());
    Widget* pA = pool.acquire();
    Widget* pB = pool.acquire();
    REQUIRE(pA); REQUIRE(pB); CHECK(pA != pB);
    CHECK(pool.release(pA));
    CHECK(pool.release(pB));
    CHECK(pool.acquire() == pB);     // B 最后归还，最先借出
    CHECK(pool.acquire() == pA);
}

TEST_CASE("ObjectPool: 到上限借不到返回空并计数") {
    ObjectPool<Widget> pool(2, widgetFactory());
    Widget* pA = pool.acquire();
    Widget* pB = pool.acquire();
    REQUIRE(pA); REQUIRE(pB);
    CHECK(pool.acquire() == nullptr);
    const auto st = pool.stats();
    CHECK(st.nTotal == 2); CHECK(st.nUsed == 2); CHECK(st.nFree == 0); CHECK(st.nPeakUsed == 2); CHECK(st.nFailed == 1);
}

TEST_CASE("ObjectPool: 归还时调 reset，脏状态不带给下一个使用者") {
    ObjectPool<Widget> pool(2, widgetFactory(), widgetReset());
    Widget* p = pool.acquire();
    p->nValue = 42;
    CHECK(pool.release(p));
    Widget* pAgain = pool.acquire();
    CHECK(pAgain == p);
    CHECK(pAgain->nValue == 0);
    CHECK(pAgain->nResetCount == 1);
}

TEST_CASE("ObjectPool: preheat 提前创建，外来指针与重复归还都被拒绝") {
    ObjectPool<Widget> pool(3, widgetFactory());
    CHECK(pool.preheat(2) == 2);
    CHECK(pool.stats().nTotal == 2);
    CHECK(pool.stats().nFree == 2);
    Widget stranger;
    CHECK_FALSE(pool.release(&stranger));
    Widget* p = pool.acquire();
    CHECK(pool.release(p));
    CHECK_FALSE(pool.release(p));    // 重复归还
    CHECK(pool.preheat(10) == 1);    // 只补到上限 3
}

TEST_CASE("ObjectPool: RAII 句柄离开作用域自动归还") {
    ObjectPool<Widget> pool(1, widgetFactory());
    {
        PoolHandle<Widget> h = acquireHandle(pool);
        REQUIRE(h);
        CHECK(pool.stats().nUsed == 1);
    }
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.stats().nFree == 1);
}

TEST_CASE("ObjectPool: reset 抛异常对象仍归还可复用") {
    // 20260902 ZJH F3：第一次 reset 抛异常，release 仍必须把对象放回空闲栈而不是让槽位永久丢失
    int nCalls = 0;
    ObjectPool<Widget> pool(2, widgetFactory(), [&](Widget&) {
        ++nCalls;
        if (nCalls == 1) throw std::runtime_error("boom");
    });
    Widget* p = pool.acquire();
    REQUIRE(p);
    CHECK(pool.release(p));
    CHECK(pool.stats().nFree == 1);
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.acquire() == p);   // 归还成功，同一个对象能再借出
}

TEST_CASE("ObjectPool: 四个线程各借还 2000 次，最后全部在池里") {
    ObjectPool<Widget> pool(8, widgetFactory(), widgetReset());
    std::atomic<int> nFailures{0};
    std::vector<std::thread> vecThreads;
    for (int t = 0; t < 4; ++t) {
        vecThreads.emplace_back([&] {
            for (int i = 0; i < 2000; ++i) {
                Widget* p = pool.acquire();
                if (!p) { ++nFailures; continue; }
                p->nValue = i;
                pool.release(p);
            }
        });
    }
    for (auto& th : vecThreads) th.join();
    CHECK(nFailures.load() == 0);            // 8 个槽给 4 个线程，永远够
    const auto st = pool.stats();
    CHECK(st.nUsed == 0);
    CHECK(st.nFree == st.nTotal);
    CHECK(st.nTotal <= 8);
}
