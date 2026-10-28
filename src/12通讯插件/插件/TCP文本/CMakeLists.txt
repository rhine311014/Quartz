# 20261020 ZJH Q15c-P2：出厂通讯插件「TCP 文本」（插件名 tcptext，监视 + 控制）。Winsock，不链 Qt（取舍 C-a）；产物落 plugins/comm
quartz_add_comm_plugin(quartz_comm_tcptext SOURCES TcpText.cpp TcpTextProtocol.h LIBS ws2_32)
