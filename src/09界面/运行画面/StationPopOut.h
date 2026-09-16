#pragma once
// 20260915 ZJH M8-T3 第二刀（缺口存档 U-15「工位独立弹窗 / 多显示器」）：把一个工位弹成独立的顶层窗口。
// 现场常见的用法是第二块显示器挂在产线另一头，专门盯某一个工位——把那一格拖过去放大就行，主画面照旧。
// 内容就是一个 StationTile（顶部条 + 画面 + 迷你判定 + 件号），与网格里那一格同一个部件类，喂的也是同一份数据
// （RunWindow::feedTile 顺手喂一遍）。窗口关了就没了（WA_DeleteOnClose），RunWindow 收 closed 把它从表里摘掉；
// 父对象是主窗口：主窗口关了它们一起关，不会留一个孤零零的弹窗把进程吊着
#include <QString>
#include <QWidget>

class QCloseEvent;

namespace quartz::ui {

class StationTile;

class StationPopOut : public QWidget {
    Q_OBJECT
public:
    StationPopOut(const QString& strStation, const QString& strTriggerText, QWidget* pParent);
    StationTile* tile() { return m_pTile; }
    const QString& station() const { return m_strStation; }

signals:
    void closed(const QString& strStation);   // 用户关了这个弹窗（之后对象即销毁，别再碰指针）

protected:
    void closeEvent(QCloseEvent* pEvent) override;

private:
    QString      m_strStation;
    StationTile* m_pTile = nullptr;
};

}
