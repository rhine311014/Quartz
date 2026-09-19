quartz_add_tool_plugin(quartz_tool_imagesource
    SOURCES ImageSourceParams.h ImageSourceParams.cpp ImageSourceTool.h ImageSourceTool.cpp
            # 20260919 ZJH 8 位灰度 BMP 快路径：20 MP 上 4.8 ms 对 read_image 的 17.2 ms（用户 09-19「压到 ms 级」）
            FastBmpRead.h FastBmpRead.cpp Plugin.cpp)
