# 20260913 ZJH Network 组件只有本库与测试目标需要，单独在这里找，不逼主程序的 find_package 行背上它。
# Qt6 的 find_package 允许对同一个包分次要不同组件，多次调用会合并——src/tests/CMakeLists.txt 对
# Qt6::Test 用的就是同一手法。CLAUDE.md #9 的 vcpkg 子集陷阱在这里不适用：CMAKE_PREFIX_PATH 指向
# 系统 Qt 安装（E:/DevelopmentTools/QT/6.10.1/msvc2022_64），Qt6Network 的 cmake 配置与 DLL 都在那里
find_package(Qt6 REQUIRED COMPONENTS Network SerialPort)

# 20260913 ZJH M4 通信层（架构设计 §7.2）。静态库，链 Qt6::Network。
# 算子**看不见**本库——它们只经 abi::ICommAccess 访问通信，所以本库绝不进算子 DLL 的链接表
add_library(quartz_comm STATIC
    ITransport.h
    ITransport.cpp
    TcpClientTransport.h
    TcpClientTransport.cpp
    TcpServerTransport.h
    TcpServerTransport.cpp
    CommMonitor.h
    CommMonitor.cpp
    IProtocol.h
    ICommChannel.h
    MasterChannel.h
    MasterChannel.cpp
    协议/ModbusTcp.h
    协议/ModbusTcp.cpp
    协议/MitsubishiMc3e.h
    协议/MitsubishiMc3e.cpp
    协议/KeyencePcLink.h
    协议/KeyencePcLink.cpp
    协议/AsciiTemplate.h
    协议/AsciiTemplate.cpp
    RegisterImage.h
    RegisterImage.cpp
    SlaveChannel.h
    SlaveChannel.cpp
    CommConfig.h
    CommConfig.cpp
    CommPool.h
    CommPool.cpp
    # 20260927 ZJH ③ P2：本地试跑用的「只校验、不发送」通道表（从站持不启动的真通道、主站持同一张表造的协议对象）
    CommDryRun.h
    CommDryRun.cpp
    SerialTransport.h
    SerialTransport.cpp
    协议/ModbusRtu.h
    协议/ModbusRtu.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段）：读写失败分类、UDP 传输（35 / 36）
    # 20261102 ZJH 第 3 刀 P3（D2）：基恩士上位链路 BV 口径方言（KeyencePcLinkBv）随 BV 删了
    CommErrorKind.h
    UdpTransport.h
    UdpTransport.cpp
    # 20261012 ZJH Q9a：机械手控制器的通用 TCP 文本协议（一行一问一答 + 对端主动来的行）
    TextTerminator.h
    TextChannel.h
    TextChannel.cpp
    # 20261110 ZJH 三菱 MELSEC 板卡传输（CC-Link IE 控制网 / MELSECNET/H，经 MdFunc32.dll 运行期加载，桥接 MC 3E 帧）
    MdFuncTransport.h
    MdFuncTransport.cpp
)
target_include_directories(quartz_comm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_comm PUBLIC quartz_abi quartz_foundation Qt6::Core Qt6::Network Qt6::SerialPort)
