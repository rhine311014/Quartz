# 20261020 ZJH Q15c-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R5）：通讯插件的统一写法。
# 同相机插件宏的口径（取舍 C-a）：C 边界、**不链 Qt / HALCON / quartz_abi**；带 src/12通讯插件 的头（CommAbi.h、CommPluginKit.h）；
# 产物落 plugins/comm/（quartz.exe 旁，同 Paths::pluginsComm()），无 lib 前缀。LIBS 给系统库（如 ws2_32）
function(quartz_add_comm_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES;INCLUDES;LIBS" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_include_directories(${NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件" ${P_INCLUDES})
    if(P_LIBS)
        target_link_libraries(${NAME} PRIVATE ${P_LIBS})
    endif()
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/comm")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
endfunction()
