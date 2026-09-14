#pragma once
// 20260915 ZJH M3-T5（面板 U-12）：日志面板——RingSink 快照的只读视图。上面一行：级别筛选 / 关键字 / 刷新；
// 下面等宽文本。只在面板可见时每 2 秒自动刷新一次（看不见的面板不白拉快照）。
// 快照怎么拿由组合根注入（std::function），本类不认识 Logger——界面层不该反向依赖工程底座的单例细节
#include "LogFilter.h"

#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QLabel;
class QTimer;

namespace quartz::ui {

class LogPanel : public QWidget {
    Q_OBJECT
public:
    using SnapshotFn = std::function<QStringList()>;
    explicit LogPanel(QWidget* pParent = nullptr);

    void setSnapshotFn(SnapshotFn fn);   // 注入后立刻刷一次
    void refresh();                      // 拉快照 → 筛 → 显示（保持滚动到底部，除非用户往上翻了）

protected:
    void showEvent(QShowEvent* pEvent) override;
    void hideEvent(QHideEvent* pEvent) override;

private:
    QComboBox*      m_pLevel = nullptr;
    QLineEdit*      m_pSearch = nullptr;
    QPlainTextEdit* m_pText = nullptr;
    QLabel*         m_pCount = nullptr;
    QTimer*         m_pTimer = nullptr;
    SnapshotFn      m_fnSnapshot;
};

}
