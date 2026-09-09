#include "TemplatePane.h"

#include "HalconView.h"
#include "RegionEditSession.h"   // 20260909 ZJH 掩模的半透明填充色 fillColor(Kind::Mask)——与区域编辑会话画的是同一种黄
#include "TemplateArtifacts.h"

#include <QLabel>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260909 ZJH 窗格最小高度（设计 §4.2 硬指标）：再矮下去，一张常见的 640×480 参考图被压到不足 150 px，
// 轮廓与原点十字糊成一团，这个窗格就失去存在意义了。右栏那个上下分割器允许用户往下拖到这个下限为止
constexpr int kPaneMinHeight = 240;
// 20260909 ZJH 视图自身的下限：比窗格小一截（标题行 + 信息行 + 三处边距要占掉约 60 px），两者不冲突
constexpr int kViewMinHeight = 160;
}   // namespace

TemplatePane::TemplatePane(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(4, 4, 4, 4);
    pLayout->setSpacing(4);

    m_pTitle = new QLabel(QStringLiteral("模板"), this);
    // 20260909 ZJH 固定文案也统一按 PlainText 走（同 PreviewStrip 三处标签的既有防御）：将来若有人给标题
    // 拼上节点名（内容来自配方，不完全可控），不会因为忘了改这一行而突然被当富文本解析
    m_pTitle->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pTitle, 0);

    m_pView = new HalconView(this);
    m_pView->setMinimumHeight(kViewMinHeight);
    pLayout->addWidget(m_pView, 1);   // 20260909 ZJH 唯一"越大越有用"的部分，吃掉全部高度增减

    m_pInfo = new QLabel(this);
    // 20260909 ZJH 信息行的内容有两种来源：训练摘要（含 trainedAt 时间串）与失败原因（含 HALCON 自己写的
    // 错误串、磁盘路径），两者都不完全可控——强制 PlainText
    m_pInfo->setTextFormat(Qt::PlainText);
    m_pInfo->setWordWrap(true);   // 20260909 ZJH 失败原因里带绝对路径，右栏又窄，不换行就会被截断成看不懂的半句
    m_pInfo->setObjectName(QStringLiteral("templatePaneInfo"));   // 一次性界面驱动程序靠它 findChild 做断言
    pLayout->addWidget(m_pInfo, 0);

    setMinimumHeight(kPaneMinHeight);
}

void TemplatePane::show(const TemplateArtifacts& art) {
    // 20260909 ZJH 顺序与控制器进检视时对视图的三步逐字一致（NodeSetupController::beginInspect）：
    // 先换静态底图（叠加要画在它上面）→ 掩模走半透明填充通道 → 交叠加。三步都不依赖 HALCON 窗口是否已经
    // 建出来（HalconView 内部对 m_pWindow 为空的情形一律只记状态不画），所以本窗格哪怕此刻还没显示也能先喂数据
    m_pView->beginStaticImage(art.hoRef);
    if (art.bHasMask) {
        m_pView->setEditRegion(art.hoMask, RegionEditSession::fillColor(RegionEditSession::Kind::Mask));
    } else {
        // 20260909 ZJH 必须显式清：本窗格是**常驻**的，上一次刷新可能画着掩模，而这一次用户刚把 maskFile 清掉——
        // 不清就会一直挂着一块已经不属于这个模型的黄色区域（检视那条链每次都是 begin/end 成对开关，没有这个问题）
        m_pView->clearEditRegion();
    }
    m_pView->setStaticOverlays(art.overlays);
    m_pInfo->setText(art.strInfo);
}

void TemplatePane::showEmpty(const QString& strWhy) {
    // 20260909 ZJH 一句 clear() 就够（不必再 endStaticImage()）：它自己就把静态图会话那一组状态
    // （m_bStatic/m_hoStatic/静态叠加/编辑区域）连同帧与图幅一起归零，末尾统一 redraw() 一次把窗口涂成底色
    // ——正是"这个节点现在没有模板"该有的样子。调 endStaticImage() 只会多画一遍：它的语义是"回到最近一帧"，
    // 而本窗格从不接实况帧流、根本没有那一帧
    m_pView->clear();
    m_pInfo->setText(strWhy);
}

}   // namespace quartz::ui
