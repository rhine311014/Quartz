// 20260915 ZJH M8-T3 第二刀：见 StationPopOut.h 头注
#include "StationPopOut.h"
#include "StationTile.h"

#include <QCloseEvent>
#include <QVBoxLayout>

namespace quartz::ui {

StationPopOut::StationPopOut(const QString& strStation, const QString& strTriggerText, QWidget* pParent)
    : QWidget(pParent, Qt::Window), m_strStation(strStation) {
    setWindowTitle(QStringLiteral("%1 · 独立窗口").arg(strStation));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(800, 600);
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);
    m_pTile = new StationTile(strStation, this);
    m_pTile->setHeader(strTriggerText);
    // 20260915 ZJH 弹窗里的格子不需要网格那个 120×90 的缩略下限之外的约束；放大交给用户拖窗口
    pLayout->addWidget(m_pTile, 1);
}

void StationPopOut::closeEvent(QCloseEvent* pEvent) {
    emit closed(m_strStation);
    QWidget::closeEvent(pEvent);
}

}
