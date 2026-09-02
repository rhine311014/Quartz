#include <doctest/doctest.h>
#include "Foundation.h"
#include <cstring>

TEST_CASE("Smoke: 测试框架与底座库能链接") {
    CHECK(quartz::foundation::kVersionMajor == 0);
    CHECK(quartz::foundation::kVersionMinor == 1);   // 20260902 ZJH M9：版本号只有一处真值，这里锁定期望
    CHECK(std::strcmp(quartz::foundation::versionString(), "0.1") == 0);
}
