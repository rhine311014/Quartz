# 20260929 ZJH M9 C6a：假 IO / 光源插件。借相机插件宏（同样是 C 边界、不链 Qt / HALCON），产物落 plugins/io/
quartz_add_camera_plugin(quartz_io_fake SOURCES FakeIo.cpp OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/io")
# 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_io_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_io_fake.json"
        "$<TARGET_FILE_DIR:quartz_io_fake>/quartz_io_fake.json")

# 20260929 ZJH 宿主核验用的三个变体（同一份源码）：主版本 2（该拒）、次版本比宿主高（该拒）、同品牌第二个（该拒并点名谁先登记）。
# 文件名排在 quartz_io_fake.dll 之后（'.' < '_'），合格的那个总是先登记
# 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条）：三个变体只给用例用，改落 testroot/plugins/io（同 tests/plugins 里假通讯插件的做法）；
# 程序目录 plugins/io 只留演示与缺省方案要用的 quartz_io_fake（原来这几个 quartz.exe 启动时逐个加载、刷一屏 WARN）。
# 用例先加载 plugins/io（合格的先登记）再加载 testroot/plugins/io，「同品牌第二个点名谁先登记」照旧成立
set(QZ_IO_TEST_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/io")   # 20261102 ZJH 用例目录
quartz_add_camera_plugin(quartz_io_fake_major2 SOURCES FakeIo.cpp OUTPUT_DIR "${QZ_IO_TEST_DIR}")
target_compile_definitions(quartz_io_fake_major2 PRIVATE "QUARTZ_FAKE_IO_VERSION=((2u << 16) | 0u)")
quartz_add_camera_plugin(quartz_io_fake_minor9 SOURCES FakeIo.cpp OUTPUT_DIR "${QZ_IO_TEST_DIR}")
target_compile_definitions(quartz_io_fake_minor9 PRIVATE "QUARTZ_FAKE_IO_VERSION=((1u << 16) | 9u)")
quartz_add_camera_plugin(quartz_io_fake_dup SOURCES FakeIo.cpp OUTPUT_DIR "${QZ_IO_TEST_DIR}")
# 20261102 ZJH 老构建目录里旧位置的副本：构建后顺手删掉
foreach(_qzTarget quartz_io_fake_major2 quartz_io_fake_minor9 quartz_io_fake_dup)
    quartz_remove_stale_plugin(${_qzTarget} "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/io")
endforeach()
