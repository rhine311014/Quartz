// 20260915 ZJH M8-T3 第二刀：见 StationPopOut.h 头注
#include "StationPopOut.h"
#include "StationTile.h"

#include <QCloseEvent>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：带父对象的顶层窗口，主窗口关了它跟着关
StationPopOut::StationPopOut(const QString& strStation, const QString& strTriggerText, QWidget* pParent)
    : QWidget(pParent, Qt::Window), m_strStation(strStation) {
    setWindowTitle(tr("%1 · 独立窗口").arg(strStation));  // 20261031 ZJH 窗口标题「工位名 · 独立窗口」
    setAttribute(Qt::WA_DeleteOnClose);               // 20261031 ZJH 关了就删，运行窗口收 closed 后从表里摘掉
    resize(800, 600);  // 20261031 ZJH 初始大小，之后由用户拖
    auto* pLayout = new QVBoxLayout(this);            // 20261031 ZJH 竖排布局，只放一个工位格
    pLayout->setContentsMargins(0, 0, 0, 0);          // 20261031 ZJH 不留边，画面贴满窗口
    m_pTile = new StationTile(strStation, this);      // 20261031 ZJH 建工位格，父对象是本窗口
    m_pTile->setHeader(strTriggerText);               // 20261031 ZJH 顶部条写上触发模式
    // 20260915 ZJH 弹窗里的格子不需要网格那个 120×90 的缩略下限之外的约束；放大交给用户拖窗口
    pLayout->addWidget(m_pTile, 1);
}

// 20261031 ZJH 关窗：告诉运行窗口这个工位的弹窗没了
void StationPopOut::closeEvent(QCloseEvent* pEvent) {
    emit closed(m_strStation);  // 20261031 ZJH 带上工位名，之后本对象即被删除
    QWidget::closeEvent(pEvent);  // 20261031 ZJH 交给基类完成关窗
}

}
