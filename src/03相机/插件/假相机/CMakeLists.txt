quartz_add_camera_plugin(quartz_cam_fake SOURCES FakeCamera.cpp)
# 20260904 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_cam_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake>/quartz_cam_fake.json")
