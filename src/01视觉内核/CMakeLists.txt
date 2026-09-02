# 20260903 ZJH 主程序自己用的内核（spec §3）：注册表、插件宿主；Task 5 起把 02引擎 与 03相机 的源文件也列进来。算子看不见它
add_library(quartz_vision STATIC
    ToolRegistry.h
    ToolRegistry.cpp
    PluginHost.h
    PluginHost.cpp
)
target_include_directories(quartz_vision PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_vision PUBLIC quartz_abi Qt6::Core)
