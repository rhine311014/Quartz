# 20260929 ZJH 规范审查 P2-a：原来把「PLC 读」目录里的 PlcReadParams.cpp 一起编进来复用 PLC 字编解码（插件之间互相依赖）；
# 编解码已挪到 06检测工具/00公共/PlcWordCodec.h（header-only，00公共 的搜索路径由 quartz_add_tool_plugin 统一加）
quartz_add_tool_plugin(quartz_tool_plcwrite
    SOURCES PlcWriteParams.h PlcWriteParams.cpp PlcWriteTool.h PlcWriteTool.cpp Plugin.cpp)
