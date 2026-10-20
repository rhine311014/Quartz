# 20261020 ZJH Q15d：出厂通讯插件「MQTT」（插件名 mqtt，监视 + 控制）。自写 MQTT 3.1.1 客户端，Winsock，不链 Qt（取舍 D-a）；产物落 plugins/comm
quartz_add_comm_plugin(quartz_comm_mqtt SOURCES Mqtt.cpp MqttCodec.h MqttProtocol.h LIBS ws2_32)
