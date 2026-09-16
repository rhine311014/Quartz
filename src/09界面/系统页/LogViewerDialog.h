#pragma once
// 20260916 ZJH M8-T5（O-15「界面日志查看器」）：系统设置里的「查看日志…」——一个装着 LogPanel 的对话框。日志面板本来就能
// 摆进画面布局，这里是给不想改布局的人一个直达入口。快照函数由组合根注入（Logger 的环形快照），本类不认识 Logger
#include "LogPanel.h"

#include <QDialog>

namespace quartz::ui {

class LogViewerDialog : public QDialog {
    Q_OBJECT
public:
    explicit LogViewerDialog(QWidget* pParent = nullptr);
    void setSnapshotFn(LogPanel::SnapshotFn fn);

private:
    LogPanel* m_pPanel = nullptr;
};

}
