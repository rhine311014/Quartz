#include <doctest/doctest.h>
#include "BoundedQueue.h"
#include <QThread>
#include <atomic>
#include <thread>

using namespace quartz::foundation;

// 20260902 ZJH 用「假时钟」控制年龄：元素值就是它的采集时刻，年龄 = g_nNow - 值
static qint64 g_nNow = 0;
static BoundedQueue<qint64>::AgeFn ageByFakeClock() { return [](const qint64& nTs) { return g_nNow - nTs; }; }

TEST_CASE("BoundedQueue: DropOldest 满了丢最旧，保最新") {
    BoundedQueue<qint64> q(2, DropPolicy::DropOldest, 0, ageByFakeClock());
    CHECK(q.push(1)); CHECK(q.push(2)); CHECK(q.push(3));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK(q.pop(n, 0)); CHECK(n == 3);
    CHECK_FALSE(q.pop(n, 0));
    const QueueStats st = q.stats();
    CHECK(st.nPushed == 3); CHECK(st.nPopped == 2); CHECK(st.nDropped == 1); CHECK(st.nPeak == 2);
}

TEST_CASE("BoundedQueue: DropNewest 满了拒绝新来的") {
    BoundedQueue<qint64> q(2, DropPolicy::DropNewest, 0, ageByFakeClock());
    CHECK(q.push(1)); CHECK(q.push(2));
    CHECK_FALSE(q.push(3));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1);
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK(q.stats().nDropped == 1);
}

TEST_CASE("BoundedQueue: Block 策略生产者等到有空位") {
    BoundedQueue<qint64> q(1, DropPolicy::Block, 0, ageByFakeClock());
    CHECK(q.push(1));
    std::atomic<bool> bSecondDone{false};
    std::thread producer([&] { q.push(2); bSecondDone = true; });   // 满，会阻塞
    QThread::msleep(50);
    CHECK_FALSE(bSecondDone.load());
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1);
    producer.join();
    CHECK(bSecondDone.load());
    CHECK(q.pop(n, 0)); CHECK(n == 2);
}

TEST_CASE("BoundedQueue: 超过帧龄上限的项在 push 时被清除") {
    g_nNow = 0;
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 500, ageByFakeClock());
    CHECK(q.push(0));            // 采集于 0
    g_nNow = 1000;               // 现在 1000，第一项年龄 1000 > 500
    CHECK(q.push(1000));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1000);
    CHECK_FALSE(q.pop(n, 0));
    CHECK(q.stats().nExpired == 1);
    CHECK(q.stats().nLastAgeUs == 0);   // 取出时 1000 - 1000
}

TEST_CASE("BoundedQueue: pop 超时返回 false，stop 唤醒无限等待的消费者") {
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 0, ageByFakeClock());
    qint64 n = 0;
    CHECK_FALSE(q.pop(n, 20));   // 空队列等 20ms 超时
    std::atomic<bool> bReturned{false};
    std::atomic<bool> bResult{true};
    std::thread consumer([&] { bResult = q.pop(n, -1); bReturned = true; });   // 无限等
    QThread::msleep(30);
    CHECK_FALSE(bReturned.load());
    q.stop();
    consumer.join();
    CHECK(bReturned.load());
    CHECK_FALSE(bResult.load());
    q.restart();
    CHECK(q.push(9));
    CHECK(q.pop(n, 0)); CHECK(n == 9);
}

TEST_CASE("BoundedQueue: clear 清空但保留统计") {
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 0, ageByFakeClock());
    q.push(1); q.push(2);
    q.clear();
    CHECK(q.size() == 0);
    CHECK(q.stats().nPushed == 2);
    CHECK(q.stats().nDropped == 2);   // 20260902 ZJH F1：清掉的项按丢弃计数
}

TEST_CASE("BoundedQueue: clear 唤醒 Block 策略下阻塞的生产者") {
    BoundedQueue<qint64> q(1, DropPolicy::Block, 0, ageByFakeClock());
    CHECK(q.push(1));
    std::atomic<bool> bDone{false};
    std::thread producer([&] { q.push(2); bDone = true; });   // 满，会阻塞
    QThread::msleep(30);
    CHECK_FALSE(bDone.load());
    q.clear();
    producer.join();
    CHECK(bDone.load());
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK(q.stats().nDropped == 1);
}

TEST_CASE("BoundedQueue: stop 后 push 拒绝、pop 取完剩余再返回 false、restart 恢复") {
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 0, ageByFakeClock());
    CHECK(q.push(1)); CHECK(q.push(2));
    q.stop();
    CHECK_FALSE(q.push(3));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1);
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK_FALSE(q.pop(n, 0));
    q.restart();
    CHECK(q.push(9));
    CHECK(q.pop(n, 0)); CHECK(n == 9);
}

TEST_CASE("BoundedQueue: stop 唤醒 Block 策略下阻塞在 push 的生产者") {
    BoundedQueue<qint64> q(1, DropPolicy::Block, 0, ageByFakeClock());
    CHECK(q.push(1));
    std::atomic<bool> bResult{true};
    std::thread producer([&] { bResult = q.push(2); });   // 满，会阻塞
    QThread::msleep(30);
    q.stop();
    producer.join();
    CHECK_FALSE(bResult.load());
}
