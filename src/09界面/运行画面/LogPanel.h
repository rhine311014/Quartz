#pragma once
// 20260915 ZJH M3-T5（面板 U-12）：日志面板——RingSink 快照的只读视图。上面一行：级别筛选 / 关键字 / 刷新；
// 下面等宽文本。只在面板可见时每 2 秒自动刷新一次（看不见的面板不白拉快照）。
// 快照怎么拿由组合根注入（std::function），本类不认识 Logger——界面层不该反向依赖工程底座的单例细节
#include "LogFilter.h"

#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;  // 20261031 ZJH 前置声明：级别筛选下拉
class QLineEdit;  // 20261031 ZJH 前置声明：关键字框
class QPlainTextEdit;  // 20261031 ZJH 前置声明：日志正文
class QLabel;          // 20261031 ZJH 前置声明：行数说明
class QTimer;          // 20261031 ZJH 前置声明：自动刷新定时器

namespace quartz::ui {

// 20261031 ZJH 日志面板：日志环形缓冲快照的只读视图，带级别与关键字筛选
class LogPanel : public QWidget {
    Q_OBJECT
public:
    using SnapshotFn = std::function<QStringList()>;  // 20261031 ZJH 取日志快照的函数，由组合根注入
    explicit LogPanel(QWidget* pParent = nullptr);    // 20261031 ZJH 建筛选行与正文，父对象管释放

    void setSnapshotFn(SnapshotFn fn);   // 注入后立刻刷一次
    void refresh();                      // 拉快照 → 筛 → 显示（保持滚动到底部，除非用户往上翻了）

protected:
    void showEvent(QShowEvent* pEvent) override;  // 20261031 ZJH 面板露出来：开始每 2 秒刷新并立刻刷一次
    void hideEvent(QHideEvent* pEvent) override;  // 20261031 ZJH 面板藏起来：停掉自动刷新

private:
    QComboBox*      m_pLevel = nullptr;           // 20261031 ZJH 级别筛选：全部 / 警告及以上 / 只看错误
    QLineEdit*      m_pSearch = nullptr;          // 20261031 ZJH 关键字（不分大小写）
    QPlainTextEdit* m_pText = nullptr;            // 20261031 ZJH 等宽只读正文
    QLabel*         m_pCount = nullptr;           // 20261031 ZJH 「显示几行 / 共几行」
    QTimer*         m_pTimer = nullptr;           // 20261031 ZJH 每 2 秒一次的自动刷新
    SnapshotFn      m_fnSnapshot;                 // 20261031 ZJH 注入的取快照函数，空 = 还没接
};

}
