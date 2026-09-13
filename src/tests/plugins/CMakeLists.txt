# 20260903 ZJH 测试插件不落 plugins/tools/（那是主程序的真插件目录），落 testroot/plugins/tools/，
# 测试把 Paths 根指到 testroot 或直接传目录
set(QZ_TESTROOT_TOOLS "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/tools")
quartz_add_tool_plugin(quartz_tool_fakegood
    SOURCES fakegood/FakeTool.h fakegood/FakeTool.cpp fakegood/Plugin.cpp
    OUTPUT_DIR ${QZ_TESTROOT_TOOLS})
quartz_add_tool_plugin(quartz_tool_fakebad
    SOURCES fakebad/Plugin.cpp
    OUTPUT_DIR ${QZ_TESTROOT_TOOLS})
# 20260903 ZJH 只编 quartz_tests 也要把两个插件带上，否则 TestPluginHost 找不到 DLL
add_dependencies(quartz_tests quartz_tool_fakegood quartz_tool_fakebad)
# 20260903 ZJH 模板插件落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_template)
add_dependencies(quartz_tests quartz_tool_imagesource quartz_tool_judge quartz_tool_shapematch)
add_dependencies(quartz_tests quartz_tool_caliper quartz_tool_findcircle)
# 20260904 ZJH 斑点落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_blob)
# 20260905 ZJH 浓淡检测落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_gray)
# 20260905 ZJH 拟合直线落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_fitline)
# 20260905 ZJH 几何运算落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_geocalc)
# 20260905 ZJH 一维码落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_barcode)
# 20260905 ZJH 二维码落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_datacode)
# 20260905 ZJH OCR 落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_ocr)
# 20260913 ZJH M5-T3 像素转物理落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_pixeltophysical)
# 20260913 ZJH M4-P5 三个通信节点落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_plcread quartz_tool_plcwrite quartz_tool_sendresult)
