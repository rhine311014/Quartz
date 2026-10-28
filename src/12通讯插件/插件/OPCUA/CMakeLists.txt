# 20261020 ZJH Q15g：出厂通讯插件「OPC UA」（插件名 opcua，监视 + 控制）。内嵌 open62541 服务器（vcpkg 已装 1.4.14；只有这个插件链它，主程序不链，取舍 G-a）
find_package(open62541 CONFIG QUIET)
if(NOT TARGET open62541::open62541)
    message(STATUS "Quartz: open62541 not found, the OPC UA comm plugin is not built")
    return()
endif()
# 20261020 ZJH vcpkg 工具链缺省会把依赖 DLL 自动拷到产物旁边（applocal）——那就进了 plugins/comm，宿主把它当插件加载、报「缺少导出函数」。
# 这个目录里关掉，依赖由下面自己拷到 exe 旁（变量在 add_library 那一刻读，只影响本目录）
set(VCPKG_APPLOCAL_DEPS OFF)
quartz_add_comm_plugin(quartz_comm_opcua SOURCES OpcUa.cpp OpcUaModel.h OpcUaSpace.h LIBS open62541::open62541)
# 20261020 ZJH open62541.dll 拷到 quartz.exe 旁边（Windows 按程序目录找依赖）；不进 plugins/comm——宿主把那里的 DLL 都当插件加载（取舍 G-a）
add_custom_command(TARGET quartz_comm_opcua POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:open62541::open62541>" "${CMAKE_BINARY_DIR}/$<CONFIG>/"
    VERBATIM)
