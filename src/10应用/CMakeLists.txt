# 20260903 ZJH 主程序：控制台子系统，无头模式的输出直接进 stdout（S1 切 WIN32 子系统再 AttachConsole）
add_executable(quartz
    main.cpp
    CommandLine.h
    CommandLine.cpp
    HeadlessRunner.h
    HeadlessRunner.cpp
    SolutionAssembler.h
    SolutionAssembler.cpp
)
target_link_libraries(quartz PRIVATE quartz_ui quartz_vision Qt6::Core Qt6::Widgets)
# 20260903 ZJH Qt 的三个 DLL 与平台插件拷到 exe 旁：双击、测试、脚本都不依赖 PATH；插件目标名带配置后缀由 Qt 自己处理
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE:Qt6::Widgets> $<TARGET_FILE_DIR:quartz>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz>/platforms
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::QWindowsIntegrationPlugin> $<TARGET_FILE_DIR:quartz>/platforms
    # 20260903 ZJH S1：仓库里的 recipes/ 拷到 exe 旁（Paths::recipes() 的缺省根），缺省方案随构建走
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/recipes $<TARGET_FILE_DIR:quartz>/recipes)
