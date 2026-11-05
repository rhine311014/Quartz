# 20260904 ZJH 相机插件的统一写法（S2 设计 §3）：产物落 plugins/cameras/，无 lib 前缀。
# 与工具插件宏的关键差别：这里**不链 quartz_abi**——相机插件是 C 边界，链上去就把 Qt 与 HALCON
# 拖进插件，等于要求换驱动时整套同版本重编，正是这个设计要避免的事
function(quartz_add_camera_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES;INCLUDES;LIBS" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_include_directories(${NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src/03相机" ${P_INCLUDES})
    if(P_LIBS)
        target_link_libraries(${NAME} PRIVATE ${P_LIBS})
    endif()
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/cameras")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
    target_compile_definitions(${NAME} PRIVATE QUARTZ_CAM_PLUGIN_NAME="${NAME}")
endfunction()

# 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条「测试用假插件进了程序目录」）：只给用例用的插件改落 testroot/plugins/<种类>/ 之后，
# 老构建目录里 plugins/<种类>/ 下还留着上回编出来的同名 DLL（CMake 不删旧产物），quartz.exe 照样逐个加载、刷 WARN。
# 每次构建这个目标后顺手删掉旧位置的副本（DLL、PDB、清单；没有就什么都不做）。OLD_DIR = 旧位置（含 $<CONFIG>）
function(quartz_remove_stale_plugin NAME OLD_DIR)
    add_custom_command(TARGET ${NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f "${OLD_DIR}/${NAME}.dll" "${OLD_DIR}/${NAME}.pdb" "${OLD_DIR}/${NAME}.json"
        VERBATIM)
endfunction()
