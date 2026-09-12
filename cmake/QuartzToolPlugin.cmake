# 20260903 ZJH 算子 DLL 的统一写法（spec §5.7、§12、§17）：产物落 plugins/tools/，无 lib 前缀，
# 只链 abi（经它传递 foundation、QtCore、HALCON）；不许链 quartz_vision。宏由顶层统一下发，这里不动
function(quartz_add_tool_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_link_libraries(${NAME} PRIVATE quartz_abi)
    # 20260913 ZJH A4-T1：算子共用的小助手（src/06检测工具/00公共/ToolHelpers.h）。header-only、
    # 全 inline、不进导出表、不改 ABI——与 abi 的 BaseTransform.h 同样的定位，所以只加搜索路径、
    # 不建 target。放在这个函数里而不是逐个子目录加：新算子照着现有目录建一个就自动有了
    target_include_directories(${NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src/06检测工具/00公共")
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/tools")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
    target_compile_definitions(${NAME} PRIVATE QUARTZ_PLUGIN_NAME="${NAME}")
endfunction()
