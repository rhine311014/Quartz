# 20261020 ZJH Q15f：出厂通讯插件「存结果」（插件名 saveresults，只监视）。每条结果写一行 CSV（照 MERLIC save-results），不链 Qt；产物落 plugins/comm
quartz_add_comm_plugin(quartz_comm_saveresults SOURCES SaveResults.cpp SaveResultsCsv.h)
