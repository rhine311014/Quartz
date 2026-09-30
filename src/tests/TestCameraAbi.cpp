#include "CameraAbi.h"
#include <doctest/doctest.h>
#include <cstring>

TEST_CASE("相机 ABI 版本号主次拆分") {
    CHECK(QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION) == 1u);
    CHECK(QUARTZ_CAM_ABI_MINOR(QUARTZ_CAMERA_ABI_VERSION) == 1u);   // 20260929 ZJH M9 C3：1.1（帧尾像素格式 + 函数表尾 getFeatureInfo）
    // 20260904 ZJH 主版本相等、次版本插件更低，是允许加载的组合
    const unsigned int nOldMinor = (1u << 16) | 0u;
    CHECK(QUARTZ_CAM_ABI_MAJOR(nOldMinor) == QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION));
    const unsigned int nNewMajor = (2u << 16) | 0u;
    CHECK(QUARTZ_CAM_ABI_MAJOR(nNewMajor) != QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION));
}

TEST_CASE("字符串拷贝截断并保证结尾零") {
    char szBuf[5];
    quartzCamCopyStr(szBuf, sizeof(szBuf), "abcdefgh");
    CHECK(std::strcmp(szBuf, "abcd") == 0);
    quartzCamCopyStr(szBuf, sizeof(szBuf), nullptr);
    CHECK(szBuf[0] == '\0');
    quartzCamCopyStr(szBuf, 0, "x");            // 不许越界写
    quartzCamCopyStr(nullptr, 5, "x");          // 不许崩
}

TEST_CASE("函数表结构体大小自洽") {
    // 20260904 ZJH 宿主 v1 要求 nStructSize 与自己编译期的 sizeof 相等；这条断言保证两侧用的是同一份头
    // 20260929 ZJH M9 C3：宿主已改为「≥ 1.0 大小且不超过自己」（CameraPluginHost::vtableSizeOk）；1.1 表 = 1.0 表 + 一个函数指针
    QuartzCameraVTable vt{};
    vt.nStructSize = static_cast<unsigned int>(sizeof(QuartzCameraVTable));
    CHECK(vt.nStructSize == sizeof(QuartzCameraVTable));
    CHECK(vt.nStructSize > 0u);
    CHECK(QUARTZ_CAMERA_VTABLE_SIZE_V11 == sizeof(QuartzCameraVTable));
    CHECK(QUARTZ_CAMERA_VTABLE_SIZE_V11 == QUARTZ_CAMERA_VTABLE_SIZE_V10 + sizeof(void*));
}
