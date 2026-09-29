# 20260930 ZJH P7b：「深度学习分类」节点（类型 DlClassify）——接姊妹项目的分类交付包。
# 交付包底座与节点骨架在公共目录（公共目录不是目标，源文件直接编进来：与 18计算 编 Expr.cpp 同一做法）
quartz_add_tool_plugin(quartz_tool_dlclassify
    SOURCES DlClassifyParams.h DlClassifyParams.cpp DlClassifyTool.h DlClassifyTool.cpp Plugin.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/DlPackage.h ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/DlPackage.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/DlNode.h)
