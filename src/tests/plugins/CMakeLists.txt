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
# 20260913 ZJH M4-P5 三个通信节点落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_plcread quartz_tool_plcwrite quartz_tool_sendresult)

# 20260913 ZJH M6b/M6c/A-25 的七个算子原先漏在这张依赖表外。run_tests.ps1 只 --target quartz_tests，
# 不列在这里的插件在干净克隆上根本不会被构建，对应的用例会全数假红（找不到 DLL，不是算法错）。
# 现有的 DLL 是此前跑过全量构建留下的，遮住了这个缺口——新起工作树第一次就会踩到
add_dependencies(quartz_tests quartz_tool_findellipse quartz_tool_findrect quartz_tool_findcorner
                              quartz_tool_caliper_array quartz_tool_contourdefect
                              quartz_tool_variationcompare quartz_tool_imagequality)
# 20260916 ZJH M6e：本切片新算子，同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_surfacetexture quartz_tool_scratchlines quartz_tool_nccmatch quartz_tool_deformablematch)

# 20260923 ZJH **补上一直漏在这张表外的九个**（09-23 盘算子骨架时查出来的）。
# 后果与上面 :33-38 那段注释复盘的事故完全一样：run_tests.ps1 只 --target quartz_tests，
# 不列在这里的插件在**干净克隆上根本不会被构建**，对应的用例会全数假红——
# 找不到 DLL，不是算法错。现有环境没炸，只是因为此前跑过全量构建留下了 DLL，把缺口遮住了
add_dependencies(quartz_tests quartz_tool_binarize quartz_tool_imagemath quartz_tool_imagetransform
                              quartz_tool_edgeimage quartz_tool_colorextract quartz_tool_pixeltophysical
                              quartz_tool_preprocess quartz_tool_rectify)   # 20261103 ZJH quartz_tool_fixture 随位置修正删掉

# 20260923 ZJH 用户 09-22 点名的两个新算子（光度立体 / 景深融合），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_photometric quartz_tool_edof)
# 20260923 ZJH 单图去模糊，同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_deblur)
# 20260927 ZJH ④ 条件节点：引擎门控用例与 TestCondition 都要真插件，只编 quartz_tests 也得带上（README 检查清单第 4 条）
add_dependencies(quartz_tests quartz_tool_condition)
add_dependencies(quartz_tests quartz_tool_calc)   # 20260929 ZJH P5b：干净克隆上只建测试目标也要有计算节点插件
# 20260929 ZJH M9 C0：相机插件同样只编 quartz_tests 也要带上——TestPluginCamera / TestCameraSupervisor 等整链用例靠假相机插件，
# 干净目录只建测试目标时缺它就是 REQUIRE(pVt) 假红（与上面算子表同一类缺口）；海康插件只在找到 MVS SDK 时才有目标，
# 真机用例（-ts=hik_real --no-skip）要它
add_dependencies(quartz_tests quartz_cam_fake quartz_cam_fake10)   # 20260929 ZJH M9 C3：Fake10 = 按 1.0 口径编的变体
add_dependencies(quartz_tests quartz_motion_fake quartz_motion_fake_major2 quartz_motion_fake_minor9 quartz_motion_fake_dup)   # 20261014 ZJH Q11b-T1：假运动插件及三个核验变体
add_dependencies(quartz_tests quartz_motion_fake_nohalt quartz_motion_fake_noreset quartz_motion_fake_short)   # 20261014 ZJH Q11b 评审：没有中止（该拒）/ 没有复位故障（照收）/ 表太短（该拒）三个核验变体
add_dependencies(quartz_tests quartz_io_fake quartz_io_fake_major2 quartz_io_fake_minor9 quartz_io_fake_dup)   # 20260929 ZJH M9 C6a：假 IO / 光源插件及三个核验变体（干净克隆上只建测试目标也要有它们）
# 20261020 ZJH Q15a-T3：假通讯插件与核验变体（主版本 2、次版本 9、重名、start 里崩；评审 B-I7 加表太短、没名字、不导出、缺 stop）。借相机插件宏（C 边界、不链 Qt）；
# 落 testroot/plugins/comm——主程序的真目录 plugins/comm 只放出厂插件（假插件出现在通讯页里会误导现场）。
# 文件名排序：quartz_comm_fake.dll 排在各变体之前（'.' < '_' < 'c'），合格的那个总是先登记
set(QZ_TESTROOT_COMM "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/comm")
set(QZ_COMM_ABI_DIR "${CMAKE_SOURCE_DIR}/src/12通讯插件")
quartz_add_camera_plugin(quartz_comm_fake SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
quartz_add_camera_plugin(quartz_comm_fake_dup SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
quartz_add_camera_plugin(quartz_comm_fake_major2 SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_major2 PRIVATE "QUARTZ_FAKE_COMM_VERSION=((2u << 16) | 0u)" QUARTZ_FAKE_COMM_NAME="fake_major2")
quartz_add_camera_plugin(quartz_comm_fake_minor9 SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_minor9 PRIVATE "QUARTZ_FAKE_COMM_VERSION=((1u << 16) | 9u)" QUARTZ_FAKE_COMM_NAME="fake_minor9")
# 20261020 ZJH Q15g 评审 B-M7：按 1.1 编的插件（不知道 getLayout、不认 LayoutChanged）照常加载、收到 11 号事件不出事
quartz_add_camera_plugin(quartz_comm_fake_minor1 SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_minor1 PRIVATE "QUARTZ_FAKE_COMM_VERSION=((1u << 16) | 1u)" QUARTZ_FAKE_COMM_NAME="fake_minor1")
quartz_add_camera_plugin(quartz_comm_fakecrash SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fakecrash PRIVATE QUARTZ_FAKE_COMM_CRASH=1 QUARTZ_FAKE_COMM_NAME="fakecrash")
quartz_add_camera_plugin(quartz_comm_fake_short SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_short PRIVATE QUARTZ_FAKE_COMM_SHORT=1 QUARTZ_FAKE_COMM_NAME="fake_short")
quartz_add_camera_plugin(quartz_comm_fake_noname SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_noname PRIVATE QUARTZ_FAKE_COMM_NONAME=1)
quartz_add_camera_plugin(quartz_comm_fake_noexport SOURCES 假通讯/NoExport.cpp OUTPUT_DIR ${QZ_TESTROOT_COMM})
quartz_add_camera_plugin(quartz_comm_fake_nostop SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fake_nostop PRIVATE QUARTZ_FAKE_COMM_NOSTOP=1 QUARTZ_FAKE_COMM_NAME="fake_nostop")
# 20261020 ZJH Q15b：通讯页用例用的参数齐全变体（插件名 fakeui）
quartz_add_camera_plugin(quartz_comm_fakeui SOURCES 假通讯/FakeComm.cpp INCLUDES ${QZ_COMM_ABI_DIR} OUTPUT_DIR ${QZ_TESTROOT_COMM})
target_compile_definitions(quartz_comm_fakeui PRIVATE QUARTZ_FAKE_COMM_UI=1 QUARTZ_FAKE_COMM_NAME="fakeui")
add_dependencies(quartz_tests quartz_comm_fake quartz_comm_fake_dup quartz_comm_fake_major2 quartz_comm_fake_minor9 quartz_comm_fakecrash
                              quartz_comm_fake_short quartz_comm_fake_noname quartz_comm_fake_noexport quartz_comm_fake_nostop quartz_comm_fakeui
                              quartz_comm_fake_minor1)
if(TARGET quartz_cam_hik)
    add_dependencies(quartz_tests quartz_cam_hik)
endif()
# 20260930 ZJH 深度学习分类（DlClassify）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_dlclassify)
# 20260930 ZJH 深度学习异常检测（DlAnomaly）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_dlanomaly)
# 20260930 ZJH 深度学习分割（DlSegment）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_dlsegment)
# 20260930 ZJH 趋势边缘（TrendEdge）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_trendedge)
# 20261102 ZJH 第 3 刀 P3：BV 粗定位（BvRoughLocate）插件删除，这里的依赖随之删掉
# 20261021 ZJH 点集拟合（FitPoints）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_fitpoints)
# 20261021 ZJH 数据历史（DataHistory）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_datahistory)
# 20261021 ZJH 颜色识别（ColorRecognize）：scripts/new_tool.ps1 登记
add_dependencies(quartz_tests quartz_tool_colorrecognize)
# 20261109 ZJH 对位 Mark 取数（MarkPick）
add_dependencies(quartz_tests quartz_tool_markpick)
