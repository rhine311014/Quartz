#pragma once
#include "PluginHost.h"
#include <QMainWindow>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20260903 ZJH 空运行画面（spec §14 S0）：三块占位——左侧工位列表（S0-b3 填）、中央判定区（S1 填）、底部插件面板（本切片就是真的）。
// 面板把 PluginHost 的结论原样列出：哪个 DLL、加载与否、原因是哪个指纹字段
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, QWidget* pParent = nullptr);
};

}
