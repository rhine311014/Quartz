# 20261014 ZJH Q11b-T1：假运动控制器插件。借相机插件宏（同样是 C 边界、不链 Qt / HALCON），产物落 plugins/motion/
quartz_add_camera_plugin(quartz_motion_fake SOURCES FakeMotion.cpp OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/motion")
# 20261014 ZJH Q11b 评审 B-I5：演示插件里多一台用例设备 broken（读位置 / 读状态必失败，核设备窗口「读不出」那条路）；脚手架生成骨架时剥掉
target_compile_definitions(quartz_motion_fake PRIVATE QUARTZ_FAKE_MOTION_TEST_DEVICES)
# 20261014 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_motion_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_motion_fake.json"
        "$<TARGET_FILE_DIR:quartz_motion_fake>/quartz_motion_fake.json")

# 20261014 ZJH 宿主核验用的三个变体（同一份源码）：主版本 2（该拒）、次版本比宿主高（该拒）、同品牌第二个（该拒并点名谁先登记）。
# 文件名排在 quartz_motion_fake.dll 之后（'.' < '_'），合格的那个总是先登记
# 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条）：下面六个变体只给用例用，改落 testroot/plugins/motion；程序目录 plugins/motion 只留演示用的 quartz_motion_fake
#（原来六个都进程序目录：五个启动时刷 WARN，FakeNoReset 还作为一个品牌出现在设备页里）。用例先加载 plugins/motion 再加载 testroot/plugins/motion
set(QZ_MOTION_TEST_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/motion")   # 20261102 ZJH 用例目录
quartz_add_camera_plugin(quartz_motion_fake_major2 SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
target_compile_definitions(quartz_motion_fake_major2 PRIVATE "QUARTZ_FAKE_MOTION_VERSION=((2u << 16) | 0u)")
quartz_add_camera_plugin(quartz_motion_fake_minor9 SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
target_compile_definitions(quartz_motion_fake_minor9 PRIVATE "QUARTZ_FAKE_MOTION_VERSION=((1u << 16) | 9u)")
quartz_add_camera_plugin(quartz_motion_fake_dup SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
# 20261014 ZJH Q11b 评审 A-I4：没有中止的插件（该拒、点名缺 halt）；没有复位故障的插件（复位可空，照收；品牌 FakeNoReset 不与 Fake 撞）
quartz_add_camera_plugin(quartz_motion_fake_nohalt SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
target_compile_definitions(quartz_motion_fake_nohalt PRIVATE QUARTZ_FAKE_MOTION_NO_HALT)
quartz_add_camera_plugin(quartz_motion_fake_noreset SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
target_compile_definitions(quartz_motion_fake_noreset PRIVATE QUARTZ_FAKE_MOTION_NO_RESET)
# 20261014 ZJH Q11b 变异 H03：函数表比 1.0 还短的插件（该拒：表大小不符）
quartz_add_camera_plugin(quartz_motion_fake_short SOURCES FakeMotion.cpp OUTPUT_DIR "${QZ_MOTION_TEST_DIR}")
target_compile_definitions(quartz_motion_fake_short PRIVATE QUARTZ_FAKE_MOTION_SHORT_TABLE)
# 20261102 ZJH 老构建目录里旧位置的副本：构建后顺手删掉
foreach(_qzTarget quartz_motion_fake_major2 quartz_motion_fake_minor9 quartz_motion_fake_dup quartz_motion_fake_nohalt quartz_motion_fake_noreset quartz_motion_fake_short)
    quartz_remove_stale_plugin(${_qzTarget} "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/motion")
endforeach()
