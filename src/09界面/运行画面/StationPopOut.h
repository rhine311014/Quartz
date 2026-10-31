#pragma once
// 20260915 ZJH M8-T3 第二刀（缺口存档 U-15「工位独立弹窗 / 多显示器」）：把一个工位弹成独立的顶层窗口。
// 现场常见的用法是第二块显示器挂在产线另一头，专门盯某一个工位——把那一格拖过去放大就行，主画面照旧。
// 内容就是一个 StationTile（顶部条 + 画面 + 迷你判定 + 件号），与网格里那一格同一个部件类，喂的也是同一份数据
// （RunWindow::feedTile 顺手喂一遍）。窗口关了就没了（WA_DeleteOnClose），RunWindow 收 closed 把它从表里摘掉；
// 父对象是主窗口：主窗口关了它们一起关，不会留一个孤零零的弹窗把进程吊着
#include <QString>
#include <QWidget>

class QCloseEvent;  // 20261031 ZJH 前向声明：关窗事件

namespace quartz::ui {

class StationTile;  // 20261031 ZJH 前向声明：弹窗里的那一格

// 20261031 ZJH 单个工位的独立顶层窗口，内容是一个工位格
class StationPopOut : public QWidget {
    Q_OBJECT
public:
    StationPopOut(const QString& strStation, const QString& strTriggerText, QWidget* pParent);  // 20261031 ZJH 构造：工位名、触发模式文字、父窗口（主窗口）
    StationTile* tile() { return m_pTile; }  // 20261031 ZJH 弹窗里的那一格，运行窗口往里喂数据
    const QString& station() const { return m_strStation; }  // 20261031 ZJH 这个弹窗对应的工位名

signals:
    void closed(const QString& strStation);   // 用户关了这个弹窗（之后对象即销毁，别再碰指针）

protected:
    void closeEvent(QCloseEvent* pEvent) override;  // 20261031 ZJH 关窗时先报 closed 再走基类

private:
    QString      m_strStation;                      // 20261031 ZJH 对应的工位名
    StationTile* m_pTile = nullptr;                 // 20261031 ZJH 内嵌的工位格，父对象是本窗口
};

}
