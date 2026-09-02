# 20260903 ZJH 界面静态库（spec §12：07 到 09 都进 quartz_ui）；AUTOMOC 顶层已开，Q_OBJECT 类自动 moc
add_library(quartz_ui STATIC
    运行画面/MainWindow.h
    运行画面/MainWindow.cpp
)
target_include_directories(quartz_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/运行画面)
target_link_libraries(quartz_ui PUBLIC quartz_vision Qt6::Widgets)
