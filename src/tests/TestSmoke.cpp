#include <doctest/doctest.h>
#include "Foundation.h"
#include <cstring>

TEST_CASE("Smoke: 测试框架与底座库能链接") {
    CHECK(quartz::foundation::kVersionMajor == 0);
    CHECK(std::strcmp(quartz::foundation::versionString(), "0.1") == 0);
}
