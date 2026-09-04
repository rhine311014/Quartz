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
