// 20261111 ZJH S3：模板页右栏的「更多」区部件（见 TemplateExtrasPanel.h 头注）
#include "TemplateExtrasPanel.h"

#include "IconNames.h"      // 开合箭头的图标名
#include "Icons.h"          // themedIcon
#include "UiMetrics.h"      // 边距 / 间隔取刻度令牌
#include "WheelGuard.h"     // 20261112 ZJH 走查修复二项 3：金字塔滑块没焦点不吃滚轮

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStringList>
#include <QVBoxLayout>
#include <algorithm>

namespace quartz::ui {

// 20261111 ZJH 构造：竖排「开关 + 区块」，区块里是两排按钮、原因行、金字塔层一行；缺省收起
TemplateExtrasPanel::TemplateExtrasPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);   // 20261111 ZJH 整个部件竖排
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261111 ZJH 左右各 4（同右栏内容），上下不留
    pLay->setSpacing(uiTokens().nSpace1);                         // 20261111 ZJH 开关与区块之间的缝
    m_pToggle = new QPushButton(tr("更多：模板包 · 标准形状 · 金字塔层"), this);   // 20261111 ZJH 开合开关（像一行可点的小节标题）
    // 20261111 ZJH 开关的字不许撑宽右栏（右栏最窄 = 内容最窄，见 TemplatePage::syncSideWidth；TestAsmUi 的窗口最小宽 1600 卡着）：横向不参与布局的最小宽，字放不下就被裁，全文在悬停里
    m_pToggle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261111 ZJH 横向不参与布局最小宽（见上一行说明）
    m_pToggle->setObjectName(QStringLiteral("tplExtrasToggle"));   // 20261111 ZJH 用例按名字找
    m_pToggle->setFlat(true);                                       // 20261111 ZJH 扁平按钮
    QFont fontToggle = m_pToggle->font();                           // 20261111 ZJH 在现有字体上改，只动粗细（同小节标题）
    fontToggle.setBold(true);   // 20261111 ZJH 只加粗
    m_pToggle->setFont(fontToggle);   // 20261111 ZJH 把加粗后的字体设回去
    m_pToggle->setLayoutDirection(Qt::RightToLeft);                 // 20261111 ZJH 箭头摆在字后面（同「高级」开关）
    m_pToggle->setToolTip(tr("不常用的几样：把这个模板存成模板包 / 装一个模板包进来、用标准形状（圆 / 方 / 十字 / 圆环）建模、按金字塔层看模型轮廓"));
    pLay->addWidget(m_pToggle);   // 20261111 ZJH 开关放进竖排最上面

    m_pBody = new QWidget(this);   // 20261111 ZJH 区块
    m_pBody->setObjectName(QStringLiteral("tplExtrasBox"));   // 20261111 ZJH 用例按名字找
    auto* pBodyLay = new QVBoxLayout(m_pBody);                 // 20261111 ZJH 区块竖排
    pBodyLay->setContentsMargins(0, 0, 0, 0);   // 20261111 ZJH 区块贴边
    pBodyLay->setSpacing(uiTokens().nSpace1);   // 20261111 ZJH 区块内行距
    auto* pRow1 = new QHBoxLayout();   // 20261111 ZJH 第一排：存 / 装模板包
    pRow1->setContentsMargins(0, 0, 0, 0);   // 20261111 ZJH 这一排贴边
    pRow1->setSpacing(uiTokens().nSpace1);   // 20261111 ZJH 两颗按钮的间隔
    m_pBtnExport = new QPushButton(tr("存模板包…"), m_pBody);   // 20261111 ZJH 存模板包按钮（悬停说明在 setView 里按能不能存换）
    m_pBtnExport->setObjectName(QStringLiteral("tplBundleExport"));   // 20261111 ZJH 用例按名字找
    m_pBtnImport = new QPushButton(tr("装模板包…"), m_pBody);   // 20261111 ZJH 装模板包按钮
    m_pBtnImport->setObjectName(QStringLiteral("tplBundleImport"));   // 20261111 ZJH 用例按名字找
    pRow1->addWidget(m_pBtnExport);   // 20261111 ZJH 存放第一颗
    pRow1->addWidget(m_pBtnImport);   // 20261111 ZJH 装放第二颗
    pRow1->addStretch(1);   // 20261111 ZJH 右边留白，按钮不被拉宽
    pBodyLay->addLayout(pRow1);   // 20261111 ZJH 第一排放进区块
    auto* pRow2 = new QHBoxLayout();   // 20261111 ZJH 第二排：标准形状
    pRow2->setContentsMargins(0, 0, 0, 0);   // 20261111 ZJH 第二排贴边
    m_pBtnShape = new QPushButton(tr("标准形状…"), m_pBody);   // 20261111 ZJH 标准形状按钮
    m_pBtnShape->setObjectName(QStringLiteral("tplStdShape"));   // 20261111 ZJH 用例按名字找
    m_pBtnShape->setToolTip(tr("手边没有样品时：按理想形状（圆 / 方 / 十字 / 圆环）合成一张图当训练图、框好模型并训练。只适合基准标记这类标准件"));
    pRow2->addWidget(m_pBtnShape);   // 20261111 ZJH 标准形状放进第二排
    pRow2->addStretch(1);   // 20261111 ZJH 右边留白
    pBodyLay->addLayout(pRow2);   // 20261111 ZJH 第二排放进区块
    m_pWhy = new QLabel(m_pBody);   // 20261111 ZJH 原因行：灰着的按钮为什么灰
    m_pWhy->setObjectName(QStringLiteral("tplExtrasWhy"));   // 20261111 ZJH 用例按名字找
    m_pWhy->setWordWrap(true);                  // 20261111 ZJH 长句折行（不撑宽右栏）
    m_pWhy->setProperty("level", 2);            // 20261111 ZJH 主题按级别上色（警告色）
    m_pWhy->hide();                             // 20261111 ZJH 没有灰的按钮就不露
    pBodyLay->addWidget(m_pWhy);   // 20261111 ZJH 原因行放进区块
    m_pLevelLabel = new QLabel(tr("金字塔层次：全部"), m_pBody);   // 20261111 ZJH 金字塔层说明（灰着时就是原因）
    m_pLevelLabel->setObjectName(QStringLiteral("tplLevelLabel"));   // 20261111 ZJH 用例按名字找
    m_pLevelLabel->setWordWrap(true);   // 20261111 ZJH 说明长句折行
    m_pLevelSlider = new QSlider(Qt::Horizontal, m_pBody);   // 20261111 ZJH 金字塔层滑块
    m_pLevelSlider->setObjectName(QStringLiteral("tplLevelSlider"));   // 20261111 ZJH 用例按名字找
    // 20261112 ZJH 走查修复二项 3：滑块在右栏的滚动区里，滚右栏经过它时不该被滚轮拖走（还会换画面）：没焦点把滚轮让给外层滚动区，点进去有焦点后照常
    m_pLevelSlider->setFocusPolicy(Qt::StrongFocus);                   // 20261112 ZJH 缺省 WheelFocus 时 QApplication 在过滤器之前就把焦点给了它，守卫拦不住
    m_pLevelSlider->installEventFilter(new quartz::ui::WheelGuard(m_pLevelSlider));   // 20261112 ZJH 守卫以滑块为父对象，随滑块销毁
    m_pLevelSlider->setMinimum(0);    // 20261111 ZJH 0 = 全部
    m_pLevelSlider->setMaximum(0);    // 20261111 ZJH 上限等喂内容再设
    m_pLevelSlider->setPageStep(1);   // 20261111 ZJH 翻页一次只走一层
    m_pLevelSlider->setEnabled(false);   // 20261111 ZJH 没模型先灰着
    m_pLevelSlider->setToolTip(tr("拖它看模型在每一层金字塔上长什么样。顶层只剩零星几个点，说明层数建多了——找得快但容易丢件。只是查看，不改参数"));
    pBodyLay->addWidget(m_pLevelLabel);   // 20261111 ZJH 说明在上
    pBodyLay->addWidget(m_pLevelSlider);   // 20261111 ZJH 滑块在下
    pLay->addWidget(m_pBody);   // 20261111 ZJH 区块放进整个部件

    connect(m_pToggle, &QPushButton::clicked, this, [this] { m_bOpen = !m_bOpen; syncOpen(); emit expandedChanged(m_bOpen); });   // 20261111 ZJH 点开关：展开 / 收起，并告诉页面
    connect(m_pBtnExport, &QPushButton::clicked, this, &TemplateExtrasPanel::exportRequested);       // 20261111 ZJH 转给页面
    connect(m_pBtnImport, &QPushButton::clicked, this, &TemplateExtrasPanel::importRequested);   // 20261111 ZJH 转给页面
    connect(m_pBtnShape, &QPushButton::clicked, this, &TemplateExtrasPanel::standardShapeRequested);   // 20261111 ZJH 转给页面
    // 20261111 ZJH 拖滑块：说明跟着换，再转给页面（页面换画面）
    connect(m_pLevelSlider, &QSlider::valueChanged, this, [this](int nValue) {
        syncLevelLabel();   // 20261111 ZJH 拖了之后说明跟着换
        emit levelChanged(nValue);   // 20261111 ZJH 告诉页面换哪一层的画面
    });
    syncOpen();   // 20261111 ZJH 缺省收起
}

// 20261111 ZJH 区块按展开状态露 / 藏，开关箭头跟着换
void TemplateExtrasPanel::syncOpen() {
    m_pBody->setVisible(m_bOpen);   // 20261111 ZJH 区块露 / 藏
    m_pToggle->setIcon(themedIcon(QString::fromLatin1(m_bOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261111 ZJH 展开朝下、收起朝右
}

// 20261111 ZJH 滑块说明：灰着说原因；0 = 全部（共 N 层）；n = 第 n 层 + 点数
void TemplateExtrasPanel::syncLevelLabel() {
    if (m_view.nLevels < 2) {   // 20261111 ZJH 没模型 / 只有一层：说原因
        m_pLevelLabel->setText(tr("金字塔层次：%1").arg(m_view.strLevelWhy.isEmpty() ? tr("没有模型") : m_view.strLevelWhy));
        return;   // 20261111 ZJH 没有层次可看：说明已是原因，不再往下
    }
    const int nValue = m_pLevelSlider->value();   // 20261111 ZJH 此刻的层
    if (nValue <= 0) {   // 20261111 ZJH 全部
        m_pLevelLabel->setText(tr("金字塔层次：全部（共 %1 层）").arg(m_view.nLevels));   // 20261111 ZJH 0 = 全部：说共几层
    } else {             // 20261111 ZJH 某一层：说点数
        m_pLevelLabel->setText(tr("第 %1 层：%2 点").arg(nValue).arg(m_view.vecLevelPts.value(nValue - 1)));   // 20261111 ZJH 某一层：说这一层的点数
    }
}

// 20261111 ZJH 喂内容：按钮亮灭与悬停、原因行、滑块上限与说明。程序化改控件期间不发信号（滑块值被夹回时用 level() 让页面自己对）
void TemplateExtrasPanel::setView(const ExtrasView& view) {
    m_view = view;   // 20261111 ZJH 记下（说明按它写）
    // 20261111 ZJH 三颗写类按钮：在途时一律灰；灰着悬停说原因，亮着悬停是平常的说明
    const bool bBusy = view.bBusy;   // 20261111 ZJH 训练 / 回测在途（写类按钮一律灰）
    m_pBtnExport->setEnabled(view.bExportOk);   // 20261111 ZJH 存只读方案，在途也能存，不受 bBusy 管
    m_pBtnImport->setEnabled(view.bImportOk && !bBusy);   // 20261111 ZJH 装包：能装且不在途才亮
    m_pBtnShape->setEnabled(view.bShapeOk && !bBusy);   // 20261111 ZJH 标准形状：能做且不在途才亮
    m_pBtnExport->setToolTip(view.bExportOk ? tr("把这个模板（参考图、掩模、建模参数）存到一个文件夹，换条线 / 换个方案能直接装上") : view.strExportWhy);
    m_pBtnImport->setToolTip(view.bImportOk ? tr("从一个模板文件夹装进来：包里的框 / 掩模 / 建模参数进草稿，参考图当训练图并自动训练（新文件名落盘，不覆盖现有文件），可撤销") : view.strImportWhy);
    if (!view.bShapeOk) m_pBtnShape->setToolTip(view.strShapeWhy);   // 20261111 ZJH 亮着时保持构造里那句平常说明
    else m_pBtnShape->setToolTip(tr("手边没有样品时：按理想形状（圆 / 方 / 十字 / 圆环）合成一张图当训练图、框好模型并训练。只适合基准标记这类标准件"));
    // 20261111 ZJH 原因行：每颗灰着的按钮一行（在途的灰另说）
    QStringList lstWhy;
    if (!view.bExportOk && !view.strExportWhy.isEmpty()) lstWhy << tr("存模板包：%1").arg(view.strExportWhy);
    if (!view.bImportOk && !view.strImportWhy.isEmpty()) lstWhy << tr("装模板包：%1").arg(view.strImportWhy);
    if (!view.bShapeOk && !view.strShapeWhy.isEmpty()) lstWhy << tr("标准形状：%1").arg(view.strShapeWhy);
    m_pWhy->setText(lstWhy.join(QLatin1Char('\n')));   // 20261111 ZJH 每颗灰着的按钮一行原因
    m_pWhy->setVisible(!lstWhy.isEmpty());   // 20261111 ZJH 没有灰的就不露
    // 20261111 ZJH 金字塔层滑块：不足两层灰着（值拉回 0），否则上限 = 层数、值夹进范围
    {
        const QSignalBlocker block(m_pLevelSlider);   // 20261111 ZJH 程序化改不当成用户拖
        if (view.nLevels >= 2) {
            m_pLevelSlider->setMaximum(view.nLevels);   // 20261111 ZJH 上限 = 模型层数
            if (m_pLevelSlider->value() > view.nLevels) m_pLevelSlider->setValue(0);   // 20261111 ZJH 层数变少了：值拉回 0（全部）
            m_pLevelSlider->setEnabled(true);   // 20261111 ZJH 有层次可看：亮
        } else {
            m_pLevelSlider->setValue(0);   // 20261111 ZJH 不足两层 / 复位：值拉回 0
            m_pLevelSlider->setMaximum(0);   // 20261111 ZJH 上限回 0
            m_pLevelSlider->setEnabled(false);   // 20261111 ZJH 没层次可看：灰
        }
    }
    syncLevelLabel();   // 20261111 ZJH 说明跟上
}

// 20261111 ZJH 滑块此刻的值
int TemplateExtrasPanel::level() const { return m_pLevelSlider->value(); }

// 20261111 ZJH 拉回 0（不发信号：页面自己处理画面）
void TemplateExtrasPanel::resetLevel() {
    const QSignalBlocker block(m_pLevelSlider);   // 20261111 ZJH 程序化改滑块不当成用户拖
    m_pLevelSlider->setValue(0);   // 20261111 ZJH 拉回 0 = 全部
    syncLevelLabel();   // 20261111 ZJH 说明跟上
}

}   // namespace quartz::ui
