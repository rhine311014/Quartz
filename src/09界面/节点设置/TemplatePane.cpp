#include "TemplatePane.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "HalconView.h"
#include "RegionEditSession.h"   // 20260909 ZJH 掩模的半透明填充色 fillColor(Kind::Mask)——与区域编辑会话画的是同一种黄
#include "TemplateArtifacts.h"

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QLabel>
#include <QSlider>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260909 ZJH 窗格最小高度（设计 §4.2 硬指标）：再矮下去，一张常见的 640×480 参考图被压到不足 150 px，
// 轮廓与原点十字糊成一团，这个窗格就失去存在意义了。右栏那个上下分割器允许用户往下拖到这个下限为止
constexpr int kPaneMinHeight = 240;
// 20260909 ZJH 视图自身的下限：比窗格小一截（标题行 + 信息行 + 三处边距要占掉约 60 px），两者不冲突
constexpr int kViewMinHeight = 160;
}   // namespace

// 20261031 ZJH 构造：竖排标题、视图、信息行与层次滑块一行，缺省滑块隐藏
TemplatePane::TemplatePane(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 整个窗格竖排
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    m_pTitle = new QLabel(tr("模板"), this);     // 20261031 ZJH 标题「模板」
    // 20260909 ZJH 固定文案也统一按 PlainText 走（同 PreviewStrip 三处标签的既有防御）：将来若有人给标题
    // 拼上节点名（内容来自配方，不完全可控），不会因为忘了改这一行而突然被当富文本解析
    m_pTitle->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pTitle, 0);  // 20261031 ZJH 标题不随高度伸缩

    m_pView = new HalconView(this);   // 20261031 ZJH 显示参考图与叠加的视图
    m_pView->setMinimumHeight(kViewMinHeight);  // 20261031 ZJH 视图不能矮过下限，否则轮廓糊成一团
    pLayout->addWidget(m_pView, 1);   // 20260909 ZJH 唯一"越大越有用"的部分，吃掉全部高度增减

    m_pInfo = new QLabel(this);       // 20261031 ZJH 信息行
    // 20260909 ZJH 信息行的内容有两种来源：训练摘要（含 trainedAt 时间串）与失败原因（含 HALCON 自己写的
    // 错误串、磁盘路径），两者都不完全可控——强制 PlainText
    m_pInfo->setTextFormat(Qt::PlainText);
    m_pInfo->setWordWrap(true);   // 20260909 ZJH 失败原因里带绝对路径，右栏又窄，不换行就会被截断成看不懂的半句
    m_pInfo->setObjectName(QStringLiteral("templatePaneInfo"));   // 一次性界面驱动程序靠它 findChild 做断言
    pLayout->addWidget(m_pInfo, 0);  // 20261031 ZJH 信息行不随高度伸缩

    // ---- 金字塔层次滑块（对标创科 CKVisionBuilder 模板设置对话框底部那条）----
    // 20260919 ZJH 缺省整行隐藏：没有模型、或读不到逐层轮廓时它没有意义。
    // setLevelContours 拿到非空表才显出来
    m_pLevelRow = new QWidget(this);        // 20261031 ZJH 滑块那一行的容器
    auto* pRow = new QHBoxLayout(m_pLevelRow);  // 20261031 ZJH 这一行横排
    pRow->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 四周不留边
    pRow->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pLevelLabel = new QLabel(tr("金字塔层次：全部"), m_pLevelRow);  // 20261031 ZJH 层次说明，初始为「全部」
    m_pLevelLabel->setTextFormat(Qt::PlainText);              // 20261031 ZJH 按纯文本显示
    m_pLevelSlider = new QSlider(Qt::Horizontal, m_pLevelRow);  // 20261031 ZJH 横向的层次滑块
    m_pLevelSlider->setMinimum(0);   // 0 = 全部（连 ROI 框、原点、负区域一起显示，即本窗格的常态）
    m_pLevelSlider->setMaximum(0);   // 20261031 ZJH 上限先为 0，拿到逐层轮廓后再设
    m_pLevelSlider->setPageStep(1);  // 20261031 ZJH 翻页一次只走一层
    // 20261031 ZJH 悬停说明：拖它看每层的模型，顶层点太少说明层数建多了
    m_pLevelSlider->setToolTip(tr("拖它看模型在每一层金字塔上长什么样。"
                                              "顶层只剩零星几个点，说明层数建多了——找得快但容易丢件"));
    connect(m_pLevelSlider, &QSlider::valueChanged, this, &TemplatePane::applyLevel);  // 20261031 ZJH 拖动滑块：换画全部或某一层
    pRow->addWidget(m_pLevelLabel, 0);  // 20261031 ZJH 说明放左边，不伸缩
    pRow->addWidget(m_pLevelSlider, 1);  // 20261031 ZJH 滑块吃掉剩余宽度
    m_pLevelRow->setVisible(false);      // 20261031 ZJH 缺省整行隐藏
    pLayout->addWidget(m_pLevelRow, 0);  // 20261031 ZJH 这一行放在窗格最底下

    setMinimumHeight(kPaneMinHeight);    // 20261031 ZJH 窗格整体的最小高度
}

// 20261031 ZJH 摆出一份模板资产：换静态底图、掩模走半透明填充、交叠加与信息行，并作废旧的逐层轮廓
void TemplatePane::show(const TemplateArtifacts& art) {
    // 20260909 ZJH 顺序沿用当初控制器进检视时对视图的三步（原 NodeSetupController::beginInspect，09-20 随「检视」一起删了）：
    // 先换静态底图（叠加要画在它上面）→ 掩模走半透明填充通道 → 交叠加。三步都不依赖 HALCON 窗口是否已经
    // 建出来（HalconView 内部对 m_pWindow 为空的情形一律只记状态不画），所以本窗格哪怕此刻还没显示也能先喂数据
    m_pView->beginStaticImage(art.hoRef);  // 20261031 ZJH 参考图作为静态底图
    if (art.bHasMask) {                    // 20261031 ZJH 有掩模
        m_pView->setEditRegion(art.hoMask, RegionEditSession::fillColor(RegionEditSession::Kind::Mask));  // 20261031 ZJH 用区域编辑会话同一种掩模填充色画半透明
    } else {  // 20261031 ZJH 没有掩模
        // 20260909 ZJH 必须显式清：本窗格是**常驻**的，上一次刷新可能画着掩模，而这一次用户刚把 maskFile 清掉——
        // 不清就会一直挂着一块已经不属于这个模型的黄色区域（检视那条链每次都是 begin/end 成对开关，没有这个问题）
        m_pView->clearEditRegion();
    }
    m_pView->setStaticOverlays(art.overlays);  // 20261031 ZJH ROI 框、轮廓、负区域、原点交给视图画
    m_pInfo->setText(art.strInfo);             // 20261031 ZJH 信息行写训练摘要
    // 20260919 ZJH 记下"全部"那一份：滑块拉回 0 要还原成它。每次 show 都重记——
    // 换了节点/重训过之后，上一份叠加属于另一个模型
    m_vecFullOverlays = art.overlays;
    // 20260919 ZJH 换模板了，上一份逐层轮廓作废：调用方紧接着会喂新的（喂不到就保持隐藏）。
    // 不清的表现是拖滑块看到的是**上一个节点**的模型轮廓，而底图已经换了——一条错都不报却全是错的
    setLevelContours({});
}

// 20261031 ZJH 喂逐层轮廓：至少两层才显出滑块，并把滑块复位到「全部」
void TemplatePane::setLevelContours(const QVector<QVector<abi::OverlayItem>>& vecByLevel) {
    m_vecLevels = vecByLevel;  // 20261031 ZJH 记下逐层轮廓
    // 只有一层时也没必要摆滑块：拖不动的滑块只会让人以为界面卡了
    const bool bShow = m_vecLevels.size() >= 2;
    m_pLevelRow->setVisible(bShow);               // 20261031 ZJH 显隐滑块那一行
    if (!bShow) return;  // 20261031 ZJH 不显示就不用再设滑块
    const QSignalBlocker block(m_pLevelSlider);   // setMaximum 会夹当前值并发 valueChanged，此刻不该触发重画
    m_pLevelSlider->setMaximum(static_cast<int>(m_vecLevels.size()));   // 20260929 ZJH 滑块上限是 int；金字塔层数个位数
    m_pLevelSlider->setValue(0);                  // 20261031 ZJH 复位到 0 = 全部
    m_pLevelLabel->setText(tr("金字塔层次：全部（共 %1 层）").arg(m_vecLevels.size()));  // 20261031 ZJH 说明写「全部」与总层数
}

// 20261031 ZJH 滑块值变了：0 画全部叠加，其余只画对应那一层的轮廓并报点数
void TemplatePane::applyLevel(int nValue) {
    if (nValue <= 0) {  // 20261031 ZJH 0 或负数都按「全部」
        // 0 = 全部：还原成 show() 那一份（ROI 框 + 轮廓 + 原点 + 负区域）
        m_pView->setStaticOverlays(m_vecFullOverlays);
        m_pLevelLabel->setText(tr("金字塔层次：全部（共 %1 层）").arg(m_vecLevels.size()));  // 20261031 ZJH 说明写「全部」与总层数
        return;  // 20261031 ZJH 已画全部，结束
    }
    // 20260929 ZJH 规范审查 P1-1：三个界限统一成 int 再夹（层数个位数），否则 qBound 按 qsizetype 算、结果再收窄回 int
    const int nIdx = qBound(1, nValue, static_cast<int>(m_vecLevels.size())) - 1;
    const QVector<abi::OverlayItem>& vec = m_vecLevels.at(nIdx);  // 20261031 ZJH 这一层的轮廓折线
    // 20260919 ZJH 单层时**只画这一层的轮廓**，不掺 ROI 框与原点：这条滑块要回答的问题是
    // "这一层还剩多少点"，多画两样只会干扰判断
    m_pView->setStaticOverlays(vec);
    qsizetype nPts = 0;   // 20260929 ZJH 这一层所有轮廓的点数合计；与容器 size() 同型
    for (const abi::OverlayItem& it : vec) nPts += it.pts.size();  // 20261031 ZJH 累加每条折线的点数
    m_pLevelLabel->setText(tr("第 %1 层：%2 点").arg(nIdx + 1).arg(nPts));  // 20261031 ZJH 说明写第几层、几个点
}

// 20261031 ZJH 没有模板可看：清空画面，信息行写原因，滑块藏掉
void TemplatePane::showEmpty(const QString& strWhy) {
    // 20260909 ZJH 一句 clear() 就够（不必再 endStaticImage()）：它自己就把静态图会话那一组状态
    // （m_bStatic/m_hoStatic/静态叠加/编辑区域）连同帧与图幅一起归零，末尾统一 redraw() 一次把窗口涂成底色
    // ——正是"这个节点现在没有模板"该有的样子。调 endStaticImage() 只会多画一遍：它的语义是"回到最近一帧"，
    // 而本窗格从不接实况帧流、根本没有那一帧
    m_pView->clear();
    m_pInfo->setText(strWhy);  // 20261031 ZJH 信息行写原因（与检视弹框同一句）
    m_vecFullOverlays.clear();  // 20261031 ZJH 清掉「全部」那一份叠加
    setLevelContours({});   // 没有模板就没有层次可看
}

}   // namespace quartz::ui
