# 20261110 ZJH OPT SciCam SDK 路径：缺省取 SDK 安装时登记的环境变量 OPTMV_COMMON_ENV（装了 OPT Camera Viewer / OPTMV 开发包的机器都有），
# 可用 -DQUARTZ_OPTMV_ROOT 覆盖；找不到就跳过整个目标，不让一台没装它的机器构建失败——相机插件本来就是可插拔的
set(_quartz_optmv_default "C:/Program Files (x86)/OPTMV/Development/Windows")
if(DEFINED ENV{OPTMV_COMMON_ENV})
    file(TO_CMAKE_PATH "$ENV{OPTMV_COMMON_ENV}" _quartz_optmv_default)
endif()
set(QUARTZ_OPTMV_ROOT "${_quartz_optmv_default}" CACHE PATH "OPT SciCam SDK 根目录（含 Includes 与 Libraries）")
if(NOT EXISTS "${QUARTZ_OPTMV_ROOT}/Includes/SciCam.h")
    message(STATUS "未找到 OPT SciCam SDK（${QUARTZ_OPTMV_ROOT}），跳过 quartz_cam_opt")
    return()
endif()
quartz_add_camera_plugin(quartz_cam_opt
    SOURCES  OptCamera.cpp
    INCLUDES "${QUARTZ_OPTMV_ROOT}/Includes"
    LIBS     "${QUARTZ_OPTMV_ROOT}/Libraries/win64/SciCamSDK.lib")
# 20261110 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录（SciCamSDK.dll 及其依赖不在插件目录里）
add_custom_command(TARGET quartz_cam_opt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_opt.json"
        "$<TARGET_FILE_DIR:quartz_cam_opt>/quartz_cam_opt.json")
