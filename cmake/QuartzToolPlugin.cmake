# 20260903 ZJH 算子 DLL 的统一写法（spec §5.7、§12、§17）：产物落 plugins/tools/，无 lib 前缀，
# 只链 abi（经它传递 foundation、QtCore、HALCON）；不许链 quartz_vision。宏由顶层统一下发，这里不动
function(quartz_add_tool_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_link_libraries(${NAME} PRIVATE quartz_abi)
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/tools")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
    target_compile_definitions(${NAME} PRIVATE QUARTZ_PLUGIN_NAME="${NAME}")
endfunction()
