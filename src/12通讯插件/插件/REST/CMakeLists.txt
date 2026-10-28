# 20261020 ZJH Q15e：出厂通讯插件「REST」（插件名 rest，监视 + 控制）。内嵌最小 HTTP/1.1 服务端，Winsock，不链 Qt（取舍 E-a）；产物落 plugins/comm
quartz_add_comm_plugin(quartz_comm_rest SOURCES Rest.cpp RestHttp.h RestStore.h RestApi.h RestAssets.h LIBS ws2_32)
