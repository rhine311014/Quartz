# 20260905 ZJH SDK 路径允许用 -DQUARTZ_MVS_ROOT 覆盖；找不到就跳过整个目标，
# 不让一台没装 MVS 的机器构建失败——相机插件本来就是可插拔的
set(QUARTZ_MVS_ROOT "E:/DevelopmentTools/HIKMV/MVS/Development" CACHE PATH "海康 MVS SDK 根目录")
if(NOT EXISTS "${QUARTZ_MVS_ROOT}/Includes/MvCameraControl.h")
    message(STATUS "未找到海康 MVS SDK（${QUARTZ_MVS_ROOT}），跳过 quartz_cam_hik")
    return()
endif()
quartz_add_camera_plugin(quartz_cam_hik
    SOURCES  HikCamera.cpp
    INCLUDES "${QUARTZ_MVS_ROOT}/Includes"
    LIBS     "${QUARTZ_MVS_ROOT}/Libraries/win64/MvCameraControl.lib")
# 20260905 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录（陷阱⑤，见 quartz_cam_hik.json 里
# runtimeDirs 第一项——本机 MVS x64 运行时的真实路径）
add_custom_command(TARGET quartz_cam_hik POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_hik.json"
        "$<TARGET_FILE_DIR:quartz_cam_hik>/quartz_cam_hik.json")
