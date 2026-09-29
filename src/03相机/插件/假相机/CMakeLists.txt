quartz_add_camera_plugin(quartz_cam_fake SOURCES FakeCamera.cpp)
# 20260904 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_cam_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake>/quartz_cam_fake.json")

# 20260929 ZJH M9 C3（裁定 M9-b）：同一份源码按 1.0 口径再编一个（品牌 Fake10、函数表按 1.0 大小上报、帧尾两字段填垃圾），
# 验证 1.1 宿主照常加载 1.0 插件、且绝不读它的帧尾——现场换回旧驱动不该让整台相机上不了屏
quartz_add_camera_plugin(quartz_cam_fake10 SOURCES FakeCamera.cpp)
target_compile_definitions(quartz_cam_fake10 PRIVATE QUARTZ_FAKE_ABI_V10)
add_custom_command(TARGET quartz_cam_fake10 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake10.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake10>/quartz_cam_fake10.json")
