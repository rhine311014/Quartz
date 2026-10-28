// 20261027 ZJH P2-h6：生产画面里打开的视图层（见头文件）
#include "ViewLayer.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "IconNames.h"   // 20261028 ZJH P3-b：返回按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>

namespace quartz::ui {

namespace {
// 20261027 ZJH 标题行下面那块：改尺寸时叫一声（层把宿主重新居中、缩放）
class LayerBody : public QWidget {
public:
    LayerBody(QWidget* pParent, std::function<void()> fnResized) : QWidget(pParent), m_fnResized(std::move(fnResized)) {}
protected:
    void resizeEvent(QResizeEvent* pEvent) override {
        QWidget::resizeEvent(pEvent);
        if (m_fnResized) m_fnResized();
    }
private:
    std::function<void()> m_fnResized;
};
}

ViewLayer::ViewLayer(const QString& strViewId, const QString& strTitle, const QSize& szView, QWidget* pParent)
    : QWidget(pParent), m_strViewId(strViewId), m_szView(szView) {
    setObjectName(QStringLiteral("viewLayer:") + strViewId);   // 20261027 ZJH 认得出（用例）
    auto* pRoot = new QVBoxLayout(this);
    pRoot->setContentsMargins(0, 0, 0, 0);
    pRoot->setSpacing(0);
    // ---- 顶上一行：‹ 返回 + 视图名 ----
    auto* pTop = new QHBoxLayout();
    pTop->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 4, 8, 4)
    m_pBtnBack = new QPushButton(tr("返回"), this);                               // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("viewLayerBack"));
    m_pTitle = new QLabel(strTitle, this);
    m_pTitle->setObjectName(QStringLiteral("viewLayerTitle"));
    QFont fTitle = m_pTitle->font();
    fTitle.setBold(true);
    m_pTitle->setFont(fTitle);
    pTop->addWidget(m_pBtnBack);
    pTop->addWidget(m_pTitle);
    pTop->addStretch(1);
    pRoot->addLayout(pTop);
    connect(m_pBtnBack, &QPushButton::clicked, this, &ViewLayer::backRequested);
    // 20261028 ZJH P2-h6 评审 5：Esc = 返回（原来的对话框按 Esc 关）；只在这一层里有焦点时响
    auto* pEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    pEsc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(pEsc, &QShortcut::activated, this, &ViewLayer::backRequested);
    // ---- 下面：宿主（按设计尺寸居中）----
    m_pBody = new LayerBody(this, [this] { if (m_pHost) placeHost(); });
    m_pBody->setMinimumSize(1, 1);   // 20261027 ZJH 不按里面控件的建议尺寸撑
    pRoot->addWidget(m_pBody, 1);
    m_pHost = new QWidget(m_pBody);   // 20261027 ZJH 宿主：第一次露面之前就定了父（里面的原生视图不换父）
    m_pHost->setObjectName(QStringLiteral("dialogHost:") + strViewId);   // 20261027 ZJH 同原来对话框（用例按这个名字找）
    m_pHost->setMinimumSize(1, 1);
    placeHost();
}

QString ViewLayer::title() const { return m_pTitle->text(); }

QSize ViewLayer::fitInto(const QSize& szView, const QSize& szArea) {
    if (szView.isEmpty() || szArea.isEmpty()) return szView;   // 20261027 ZJH 拿不到尺寸：原样（不缩成 0 × 0）
    if (szView.width() <= szArea.width() && szView.height() <= szArea.height()) return szView;   // 20261027 ZJH 放得下：原样
    const double dScale = std::min(static_cast<double>(szArea.width()) / szView.width(), static_cast<double>(szArea.height()) / szView.height());   // 20261027 ZJH 同一个比例缩
    return QSize(std::max(1, static_cast<int>(std::lround(szView.width() * dScale))), std::max(1, static_cast<int>(std::lround(szView.height() * dScale))));
}

void ViewLayer::placeHost() {
    const QSize szArea = m_pBody->size();
    const QSize sz = fitInto(m_szView, szArea);   // 20261027 ZJH 设计尺寸放进这块地方
    m_pHost->setGeometry((szArea.width() - sz.width()) / 2, (szArea.height() - sz.height()) / 2, sz.width(), sz.height());   // 20261027 ZJH 居中
}

}
