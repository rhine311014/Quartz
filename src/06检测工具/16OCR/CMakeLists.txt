quartz_add_tool_plugin(quartz_tool_ocr
    SOURCES OcrParams.h OcrParams.cpp OcrTool.h OcrTool.cpp OcvTemplates.h OcvTemplates.cpp Plugin.cpp
            OcrDeep.h OcrDeep.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/DlPackage.h ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/DlPackage.cpp)   # 20261027 ZJH A1-a1b 深度 OCR（DlPackage：按基准摆正裁剪 cropRect1）
