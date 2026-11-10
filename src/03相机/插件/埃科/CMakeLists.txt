# 20261110 ZJH 埃科 IKapLibrary（IKapC SDK）路径：缺省取 SDK 安装时登记的环境变量 IKAPC_ROOT（装了 IKapLibrary 的机器都有），
# 没有就看 E:/DevelopmentTools/IKapLibrary（开发机上只放头文件与库的那一份）；可用 -DQUARTZ_IKAP_ROOT 覆盖。
# 找不到就跳过整个目标，不让一台没装它的机器构建失败
set(_quartz_ikap_default "E:/DevelopmentTools/IKapLibrary")
if(DEFINED ENV{IKAPC_ROOT})
    file(TO_CMAKE_PATH "$ENV{IKAPC_ROOT}" _quartz_ikap_default)
endif()
set(QUARTZ_IKAP_ROOT "${_quartz_ikap_default}" CACHE PATH "埃科 IKapLibrary 根目录（含 Include 与 Lib/x64）")
if(NOT EXISTS "${QUARTZ_IKAP_ROOT}/Include/IKapC.h")
    message(STATUS "未找到埃科 IKapLibrary（${QUARTZ_IKAP_ROOT}），跳过 quartz_cam_itek")
    return()
endif()
quartz_add_camera_plugin(quartz_cam_itek
    SOURCES  ItekCamera.cpp
    INCLUDES "${QUARTZ_IKAP_ROOT}/Include"
    LIBS     "${QUARTZ_IKAP_ROOT}/Lib/x64/IKapC.lib")
# 20261110 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录（IKapC.dll 不在插件目录里，也不在 PATH 上）
add_custom_command(TARGET quartz_cam_itek POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_itek.json"
        "$<TARGET_FILE_DIR:quartz_cam_itek>/quartz_cam_itek.json")
