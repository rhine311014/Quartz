quartz_add_camera_plugin(quartz_cam_fake SOURCES FakeCamera.cpp)
# 20260904 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_cam_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake>/quartz_cam_fake.json")

# 20260929 ZJH M9 C3（裁定 M9-b）：同一份源码按 1.0 口径再编一个（品牌 Fake10、函数表按 1.0 大小上报、帧尾两字段填垃圾），
# 验证 1.1 宿主照常加载 1.0 插件、且绝不读它的帧尾——现场换回旧驱动不该让整台相机上不了屏
# 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条）：Fake10 只给用例用（TestPluginCamera），改落 testroot/plugins/cameras；
# 程序目录 plugins/cameras 只留演示与缺省方案要用的 quartz_cam_fake（原来 Fake10 作为一个相机品牌出现在设备页的枚举里）
quartz_add_camera_plugin(quartz_cam_fake10 SOURCES FakeCamera.cpp OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/cameras")
quartz_remove_stale_plugin(quartz_cam_fake10 "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/cameras")   # 20261102 ZJH 老构建目录里旧位置的副本：构建后顺手删掉
target_compile_definitions(quartz_cam_fake10 PRIVATE QUARTZ_FAKE_ABI_V10)
add_custom_command(TARGET quartz_cam_fake10 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake10.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake10>/quartz_cam_fake10.json")
