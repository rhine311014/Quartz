#include "ProcMemory.h"
#include <doctest/doctest.h>
#include <cstring>
#include <vector>

using quartz::foundation::procMemory;
using quartz::foundation::ProcMemoryInfo;
using quartz::foundation::systemAvailablePhysicalBytes;
using quartz::foundation::systemPhysicalBytes;

TEST_CASE("进程内存：四个字段都拿得到且彼此自洽") {
    const ProcMemoryInfo info = procMemory();
    REQUIRE(info.bValid);
    CHECK(info.nWorkingSetBytes > 0);
    CHECK(info.nPrivateBytes > 0);
    // 20260913 ZJH 峰值不可能小于当前值。这一条专抓「把两个字段取反」「cb 填成基础版大小导致
    // EX 那半截读到未初始化内存」这两类错——两者都不会让 bValid 变假，只会让数字荒谬
    CHECK(info.nPeakWorkingSetBytes >= info.nWorkingSetBytes);
    CHECK(info.nPeakPagefileBytes >= info.nPrivateBytes);
}

TEST_CASE("进程内存：私有提交随实际分配上涨") {
    // 20260913 ZJH 200 MB 必须真写一遍：只 resize 不写的话页可能还没提交，量不到。
    // 判据给宽区间是因为测试进程自己也在动：下界 150 MB 防「根本没涨」（读错字段、单位错），
    // 上界 400 MB 防「读到了别的进程」或「把 KB 当字节」
    const quint64 nBefore = procMemory().nPrivateBytes;
    {
        std::vector<char> vecBallast(200u * 1024u * 1024u);
        std::memset(vecBallast.data(), 0x5A, vecBallast.size());
        const quint64 nAfter = procMemory().nPrivateBytes;
        REQUIRE(nAfter > nBefore);
        const quint64 nDelta = nAfter - nBefore;
        INFO("delta bytes = " << nDelta);
        CHECK(nDelta >= 150u * 1024u * 1024u);
        CHECK(nDelta <= 400u * 1024u * 1024u);
    }
}

TEST_CASE("系统物理内存：总量合理且可用量不超过总量") {
    const quint64 nTotal = systemPhysicalBytes();
    const quint64 nAvail = systemAvailablePhysicalBytes();
    CHECK(nTotal >= 1024ull * 1024ull * 1024ull);   // 至少 1 GB，否则一定是单位或调用错了
    CHECK(nAvail > 0);
    CHECK(nAvail <= nTotal);
}
