# 20260903 ZJH 主程序自己用的内核（spec §3、§12）：01 其余、02引擎、03相机 都在这一个静态库里；算子看不见它
set(QZ_ENGINE_DIR "${CMAKE_SOURCE_DIR}/src/02引擎")
set(QZ_CAMERA_DIR "${CMAKE_SOURCE_DIR}/src/03相机")
add_library(quartz_vision STATIC
    ToolRegistry.h
    ToolRegistry.cpp
    PluginHost.h
    PluginHost.cpp
    Flow.h
    Flow.cpp
    FlowEngine.h
    FlowEngine.cpp
    LogThrottle.h
    Station.h
    Station.cpp
    # 20260909 ZJH U1-e A：工位取图来源的唯一判定（装配器与运行画面共用）+ 文件来源工位的内部节拍器
    StationFrameSource.h
    StationFrameSource.cpp
    FrameClock.h
    FrameClock.cpp
    DisplayPack.h
    DisplayPack.cpp
    RunRecord.h
    StationRunner.h
    StationRunner.cpp
    RuntimeStats.h
    Solution.h
    Solution.cpp
    # 20260913 ZJH M5：标定与物理单位（A-19）。CalibTable 是 abi::ICalibView 的唯一实现，
    # 也是 <工位>.calib.json 的唯一读写方，运行期每个工位注入一个；求解在 CalibSolver 里，只在向导与单测跑
    CalibTable.h
    CalibTable.cpp
    # 20260913 ZJH M5 P2：标定求解器。与承载分家——求解只在向导与单测跑（一年几次），
    # 却要拖进标定板检测与多姿态非线性优化，不该出现在每个工位都要 new 一份的生产路径上
    CalibSolver.h
    CalibSolver.cpp
    # 20260913 ZJH M5-T2 Q1：标定质量评估。回答「这套标定能保证多少微米」，
    # 与求解器给的重投影残差（「拟合得多好」）不是一回事
    CalibQuality.h
    CalibQuality.cpp
    # 20260913 ZJH M5-T2 Q3：采点会话。存在的理由只有一条——**指得出是哪一个点采错了**
    #（留一法：逐个拿掉重解，看总残差改善多少）。界面归 UI 会话，本类只出模型与诊断
    CalibPointSession.h
    CalibPointSession.cpp
    # 20260913 ZJH M5-T2 Q4：DataMatrix 编码棋盘格检测。码给绝对身份（板拍不全/转 90° 也不含糊），
    # 鞍点给亚像素精度，两者合成「像素 ↔ 板坐标」点对喂 HALCON 的自定义标定物
    CalibCodedBoard.h
    CalibCodedBoard.cpp
    ${QZ_ENGINE_DIR}/HalconEngine.h
    ${QZ_ENGINE_DIR}/HalconEngine.cpp
    ${QZ_CAMERA_DIR}/ICamera.h
    ${QZ_CAMERA_DIR}/FrameQueue.h
    ${QZ_CAMERA_DIR}/FrameBuilder.h
    ${QZ_CAMERA_DIR}/FrameBuilder.cpp
    ${QZ_CAMERA_DIR}/SimCamera.h
    ${QZ_CAMERA_DIR}/SimCamera.cpp
    ${QZ_CAMERA_DIR}/CameraPluginHost.h
    ${QZ_CAMERA_DIR}/CameraPluginHost.cpp
    ${QZ_CAMERA_DIR}/CameraSpec.h
    ${QZ_CAMERA_DIR}/CameraSpec.cpp
    ${QZ_CAMERA_DIR}/PluginCamera.h
    ${QZ_CAMERA_DIR}/PluginCamera.cpp
    ${QZ_CAMERA_DIR}/AcquisitionWorker.h
    ${QZ_CAMERA_DIR}/AcquisitionWorker.cpp
    ${QZ_CAMERA_DIR}/CameraSupervisor.h
    ${QZ_CAMERA_DIR}/CameraSupervisor.cpp
)
target_include_directories(quartz_vision PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${QZ_ENGINE_DIR} ${QZ_CAMERA_DIR})
target_link_libraries(quartz_vision PUBLIC quartz_abi Qt6::Core)
