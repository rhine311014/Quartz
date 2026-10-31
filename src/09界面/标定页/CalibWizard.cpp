// 20260915 ZJH M5-T2：标定向导（见 CalibWizard.h 头注）
#include "CalibWizard.h"
#include "HalconView.h"
#include "ImageSet.h"
#include "Logger.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "Paths.h"
#include "Theme.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：模式说明收进 ⓘ（withInfoTip）

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QtMath>   // 20261028 ZJH P3-z：qCeil（示意图按缩放比算物理像素）
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
constexpr int kSteps = 5;  // 20261031 ZJH 向导一共五步
// 20260930 ZJH P6f：只给 lupdate 打标记、存的仍是中文原文；显示处 tr() 按当时的界面语言译（上下文同本类）
const char* kStepTitles[kSteps] = {QT_TRANSLATE_NOOP("quartz::ui::CalibWizard", "选模式"), QT_TRANSLATE_NOOP("quartz::ui::CalibWizard", "输入"),
                                   QT_TRANSLATE_NOOP("quartz::ui::CalibWizard", "计算"), QT_TRANSLATE_NOOP("quartz::ui::CalibWizard", "校验"),
                                   QT_TRANSLATE_NOOP("quartz::ui::CalibWizard", "保存")};

}   // 20261028 ZJH namespace

// 20260915 ZJH 每种模式一张示意图：代码画，不引资源文件（三张简笔画比一段字更快说明"这模式量的是什么"）
// 20261028 ZJH P3-z（设计 §2，审核 V15 高分屏糊图）：原来建 160×90 的 1 倍位图，150% 屏上被放大发糊——改按 dDpr 建物理像素位图并记下缩放比，
// 下面仍按 160×90 的逻辑坐标画（Qt 自动换算到物理像素）。挪出匿名命名空间、头文件里声明，用例直接调
QPixmap calibModeSketch(CalibWizardMode mode, const ThemeTokens& t, qreal dDpr) {
    const qreal dScale = dDpr > 0.0 ? dDpr : 1.0;                         // 20261028 ZJH 缩放比非法时按 1 倍
    QPixmap pm(qCeil(160 * dScale), qCeil(90 * dScale));                   // 20261028 ZJH 物理像素 = 逻辑 160×90 × 缩放比
    pm.setDevicePixelRatio(dScale);                                        // 20261028 ZJH 记下缩放比：标签按逻辑尺寸摆，画家按逻辑坐标画
    pm.fill(t.colorPanel);  // 20261031 ZJH 先铺面板色当底
    QPainter p(&pm);        // 20261031 ZJH 在位图上画
    p.setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，圆与斜线不起毛
    p.setPen(QPen(t.colorAccent, 2.0));             // 20261031 ZJH 线条用强调色，2 px 粗
    // 20261031 ZJH 比例模式：画一段两头带竖挡的线段，下面写说明
    if (mode == CalibWizardMode::Scale) {
        p.drawLine(20, 45, 140, 45);                // 20261031 ZJH 横线：那段已知长度
        p.drawLine(20, 35, 20, 55); p.drawLine(140, 35, 140, 55);  // 20261031 ZJH 两端各一道竖挡
        // 20261031 ZJH 说明文字换正文色，写在线段下方
        p.setPen(t.colorText); p.drawText(QRect(0, 55, 160, 30), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "已知长度 → mm/px"));
    } else if (mode == CalibWizardMode::NPoint) {                  // 20261031 ZJH 九点模式：画三行三列的点阵
        // 20261031 ZJH 三行三列的小圆，代表九个标定点
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) p.drawEllipse(QPointF(40 + c * 40, 20 + r * 22), 4, 4);
        // 20261031 ZJH 说明写在点阵下方
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "像素点 ↔ 机械坐标"));
    } else if (mode == CalibWizardMode::CodedBoard) {  // 20261031 ZJH 编码棋盘格模式
        // 20260929 ZJH 编码棋盘格：黑白相间的格子，中间一格画成小方码示意「码自带格坐标」
        p.setPen(Qt::NoPen);
        // 20261031 ZJH 4 行 7 列的格子逐格看
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 7; ++c) {
            // 20261031 ZJH 行列和为偶数的格子涂成强调色，形成黑白相间
            if ((r + c) % 2 == 0) { p.setBrush(t.colorAccent); p.drawRect(QRectF(24 + c * 16, 6 + r * 14, 16, 14)); }
        }
        // 20261031 ZJH 中间一格画成空心小方块，示意格上的码
        p.setBrush(t.colorPanel); p.setPen(QPen(t.colorText, 1.0)); p.drawRect(QRectF(72, 20, 16, 14));
        // 20261031 ZJH 说明写在格子下方
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "码自带坐标 → 可拍不全"));
    } else {  // 20261031 ZJH 其余（标定板模式）：画圆点阵
        p.setPen(QPen(t.colorAccent, 1.5));  // 20261031 ZJH 圆点用细一些的强调色线
        // 20261031 ZJH 4 行 6 列的小圆点，代表标定板上的标志点
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 6; ++c) p.drawEllipse(QPointF(25 + c * 22, 15 + r * 16), 3, 3);
        // 20261031 ZJH 说明写在点阵下方
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "多姿态板图 → 内参+畸变"));
    }
    return pm;  // 20261031 ZJH 交回画好的示意图
}

// 20261031 ZJH 构造：上面步骤标题，中间步骤页加右侧图像，下面提示行与导航按钮，停在第 ① 步
CalibWizard::CalibWizard(const QString& strStation, const abi::FramePtr& pFrame, const QString& strExistingCalib, QWidget* pParent)
    : QDialog(pParent), m_strStation(strStation), m_pFrame(pFrame), m_strExisting(strExistingCalib) {
    setWindowTitle(tr("标定向导 · %1").arg(strStation));  // 20261031 ZJH 窗口标题带上工位名
    resize(1180, 720);  // 20261031 ZJH 初始窗口大小，左右两栏都放得下
    auto* pRoot = new QVBoxLayout(this);               // 20261031 ZJH 自上而下的总布局
    m_pStepTitle = new QLabel(this);                   // 20261031 ZJH 顶部步骤标题
    applyFontRole(m_pStepTitle, FontRole::Subtitle);   // 20261028 ZJH P3-a（审核 V1）：原来正文 +2 磅加粗，改报角色「小标题」（11 pt 粗）
    pRoot->addWidget(m_pStepTitle);                    // 20261031 ZJH 标题放最上面

    auto* pBody = new QHBoxLayout;                     // 20261031 ZJH 中间一行：左边步骤页，右边图像
    m_pSteps = new QStackedWidget(this);               // 20261031 ZJH 五步页叠放，一次只显示一步
    m_pSteps->addWidget(buildModePage());              // 20261031 ZJH 下标 0：选模式
    m_pSteps->addWidget(buildInputPage());             // 20261031 ZJH 下标 1：输入
    m_pSteps->addWidget(buildSolvePage());             // 20261031 ZJH 下标 2：计算
    m_pSteps->addWidget(buildVerifyPage());            // 20261031 ZJH 下标 3：校验
    m_pSteps->addWidget(buildSavePage());              // 20261031 ZJH 下标 4：保存
    pBody->addWidget(m_pSteps, 3);                     // 20261031 ZJH 步骤页占 3 份宽
    // 20260915 ZJH 右侧常驻一张图：点两点/点九点/实物校验都在它上面点。没有帧就显示一句话
    m_pView = new HalconView(this);
    m_pView->setMinimumWidth(420);                     // 20261031 ZJH 图至少 420 宽，点像素才看得清
    connect(m_pView, &HalconView::pixelClicked, this, &CalibWizard::onPixelClicked);  // 20261031 ZJH 图上点一下，交给点选处理（行、列像素坐标）
    pBody->addWidget(m_pView, 4);                      // 20261031 ZJH 图像占 4 份宽
    pRoot->addLayout(pBody, 1);                        // 20261031 ZJH 中间这一行吃掉多余的高度

    m_pHint = new QLabel(this);                        // 20261031 ZJH 底部提示行
    m_pHint->setWordWrap(true);                        // 20261031 ZJH 长提示自动折行
    pRoot->addWidget(m_pHint);  // 20261031 ZJH 提示行摆在中间区下方
    auto* pNav = new QHBoxLayout;                      // 20261031 ZJH 底部导航按钮一行
    m_pPrev = new QPushButton(tr("上一步"), this);        // 20261031 ZJH 回上一步
    m_pNext = new QPushButton(tr("下一步"), this);        // 20261031 ZJH 去下一步（最后一步变成保存）
    auto* pCancel = new QPushButton(tr("取消"), this);   // 20261031 ZJH 取消：关掉对话框，不保存
    pNav->addStretch(1);  // 20261031 ZJH 弹簧把按钮推到右边
    pNav->addWidget(m_pPrev); pNav->addWidget(m_pNext); pNav->addWidget(pCancel);  // 20261031 ZJH 三颗按钮依次排
    pRoot->addLayout(pNav);  // 20261031 ZJH 导航行放最底下
    connect(m_pPrev, &QPushButton::clicked, this, [this] { goTo(m_pSteps->currentIndex() - 1); });  // 20261031 ZJH 上一步：退回前一页
    // 20261031 ZJH 下一步：先做当前页的检查，过了才往下走
    connect(m_pNext, &QPushButton::clicked, this, [this] {
        const int n = m_pSteps->currentIndex();  // 20261031 ZJH 当前在第几步（0 起）
        // 20261031 ZJH 在输入页：收集输入，不合法就在提示行说原因并停住
        if (n == 1) { QString strErr; if (!collectInput(&strErr)) { m_pHint->setText(strErr); return; } }
        // 20261031 ZJH 在计算页：没算成不放行
        if (n == 2 && !m_bSolved) { m_pHint->setText(tr("先点「开始计算」，算成了才能往下走")); return; }
        if (n == kSteps - 1) { doSave(); return; }  // 20261031 ZJH 在保存页：这颗按钮就是「保存并应用」
        goTo(n + 1);  // 20261031 ZJH 检查都过了，去下一页
    });
    connect(pCancel, &QPushButton::clicked, this, &QDialog::reject);  // 20261031 ZJH 取消按钮 = 拒绝关闭
    goTo(0);          // 20261031 ZJH 打开时停在第 ① 步
}

// 20261031 ZJH 显示时把工位那一帧设成静态底图（每次显示都会走这里，不只第一次）
void CalibWizard::showEvent(QShowEvent* pEvent) {
    QDialog::showEvent(pEvent);  // 20261031 ZJH 先让基类把窗口显示出来
    // 20260915 ZJH HalconView 的 HWindow 要到第一次显示才建得出来，静态底图只能在这之后设
    if (m_pFrame && m_pFrame->hoImage.IsInitialized()) m_pView->beginStaticImage(m_pFrame->hoImage);
}

// 20261031 ZJH 看哪颗单选钮选中，交回当前模式
CalibWizardMode CalibWizard::mode() const {
    if (m_pRadNPoint->isChecked()) return CalibWizardMode::NPoint;     // 20261031 ZJH 九点
    if (m_pRadPlate->isChecked()) return CalibWizardMode::Plate;       // 20261031 ZJH 标定板
    if (m_pRadCoded->isChecked()) return CalibWizardMode::CodedBoard;  // 20260929 ZJH 新增
    return CalibWizardMode::Scale;  // 20261031 ZJH 都没选中时按比例（缺省就选着比例）
}

// ============================================================================ ① 模式
QWidget* CalibWizard::buildModePage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 选模式页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下摆模式卡
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题令牌，画示意图用
    // 20261031 ZJH 加一张模式卡：左边示意图，右边单选钮加说明图标
    auto addCard = [&](QRadioButton*& pRad, CalibWizardMode m, const QString& strTitle, const QString& strText) {
        auto* pRow = new QHBoxLayout;                   // 20261031 ZJH 一张卡一行
        auto* pPic = new QLabel(pPage);                 // 20261031 ZJH 示意图标签
        pPic->setPixmap(calibModeSketch(m, t, devicePixelRatioF()));   // 20261028 ZJH P3-z：按本窗口所在屏幕的缩放比建示意图（高分屏不糊）
        pRad = new QRadioButton(strTitle, pPage);                      // 20261031 ZJH 这种模式的单选钮（父是本页，四颗才互斥）
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：每种模式的说明收进单选钮后面的 ⓘ（原来是单选钮下面一段常驻折行字，原字原样）
        // 20261028 ZJH 用横排布局（不用 withInfoTip 的容器）：单选钮得留在 pPage 下，四个才是同一组、互斥
        auto* pRadRow = new QHBoxLayout;                       // 20261028 ZJH 一行：单选钮 + ⓘ
        pRadRow->addWidget(pRad);                              // 20261028 ZJH 单选钮（父仍是 pPage）
        pRadRow->addWidget(new InfoTip(strText, pPage), 0, Qt::AlignVCenter);       // 20261028 ZJH 这种模式的说明
        pRadRow->addStretch(1);                                // 20261028 ZJH 余宽放右边
        auto* pCol = new QVBoxLayout;  // 20261031 ZJH 右边一列
        pCol->addLayout(pRadRow);   // 20261028 ZJH 单选钮 + ⓘ 一行摆进这一列
        pRow->addWidget(pPic); pRow->addLayout(pCol, 1);       // 20261031 ZJH 左图右列，右列吃掉余宽
        pLayout->addLayout(pRow);   // 20261031 ZJH 这张卡加进页面
    };
    // 20261031 ZJH 比例标定卡
    addCard(m_pRadScale, CalibWizardMode::Scale, tr("比例标定"),
            tr("最快：量一段已知长度占多少像素。适合镜头正对、畸变可忽略的场合。"));
    // 20261031 ZJH 九点标定卡
    addCard(m_pRadNPoint, CalibWizardMode::NPoint, tr("九点标定"),
            tr("像素点与机械坐标一一对应（至少 3 对，投影模式 4 对）。适合机械手抓取、有视角倾斜的场合。"));
    // 20261031 ZJH 标定板标定卡
    addCard(m_pRadPlate, CalibWizardMode::Plate, tr("标定板标定"),
            tr("多张不同姿态的标定板图 → 内参与畸变。唯一能纠正镜头畸变与像面倾斜的一条路，精密测量选它。"));
    // 20260929 ZJH 编码棋盘格：求解器 09-13 就有，向导一直没入口；生产板 BH-CF240 就是这种
    addCard(m_pRadCoded, CalibWizardMode::CodedBoard, tr("编码棋盘格标定"),
            tr("DataMatrix 编码棋盘格（如 BH-CF240）：每个码自带格坐标，板可以拍不全、不要板描述文件，填格距即可。"
                           "其余与标定板标定相同，同样纠正畸变。"));
    m_pRadScale->setChecked(true);  // 20261031 ZJH 缺省选比例
    // 20261031 ZJH 工位已有标定：提示做完本向导会覆盖
    if (!m_strExisting.isEmpty()) {
        // 20261031 ZJH 已有的标定文件名写进提示
        auto* pOld = new QLabel(tr("这个工位已有标定：%1（做完本向导会覆盖）").arg(m_strExisting), pPage);
        pOld->setWordWrap(true);    // 20261031 ZJH 长路径自动折行
        pLayout->addWidget(pOld);   // 20261031 ZJH 提示摆在模式卡下面
    }
    pLayout->addStretch(1);         // 20261031 ZJH 弹簧把内容顶到上面
    return pPage;                   // 20261031 ZJH 交回选模式页
}

// ============================================================================ ② 输入
QWidget* CalibWizard::buildInputPage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 输入页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下的布局
    m_pInputStack = new QStackedWidget(pPage);  // 20261031 ZJH 三张输入页叠放（下标依次是比例、九点、板）
    // ---- 比例 ----
    {
        auto* pW = new QWidget(pPage);          // 20261031 ZJH 比例输入页
        auto* pForm = new QFormLayout(pW);      // 20261031 ZJH 表单：一行一项
        // 20261031 ZJH 已知长度：0.0001 到 100000 mm，4 位小数，缺省 10 mm
        m_pKnownMm = new QDoubleSpinBox(pW); m_pKnownMm->setRange(0.0001, 100000.0); m_pKnownMm->setDecimals(4); m_pKnownMm->setValue(10.0); m_pKnownMm->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 像素长度：0 到 1e7 px，2 位小数（点两点会自动填）
        m_pPixelLen = new QDoubleSpinBox(pW); m_pPixelLen->setRange(0.0, 1e7); m_pPixelLen->setDecimals(2); m_pPixelLen->setSuffix(QStringLiteral(" px"));
        auto* pPick = new QPushButton(tr("在图上点两点"), pW);  // 20261031 ZJH 进入点选两点
        m_pScalePts = new QLabel(tr("还没点"), pW);          // 20261031 ZJH 回显点的两点与长度
        // 20261031 ZJH 点选目标 1 = 比例，从起点开始点
        connect(pPick, &QPushButton::clicked, this, [this] { m_nPickTarget = 1; m_nPickIndex = 0; m_pHint->setText(tr("在右图上点已知长度的起点")); });
        pForm->addRow(tr("已知长度"), m_pKnownMm);            // 20261031 ZJH 已知长度一行
        pForm->addRow(tr("像素长度"), m_pPixelLen);           // 20261031 ZJH 像素长度一行
        pForm->addRow(pPick, m_pScalePts);                // 20261031 ZJH 点选按钮与回显一行
        m_pInputStack->addWidget(pW);                     // 20261031 ZJH 比例页放进叠放（下标 0）
    }
    // ---- 九点 ----
    {
        auto* pW = new QWidget(pPage);  // 20261031 ZJH 九点输入页
        auto* pV = new QVBoxLayout(pW);  // 20261031 ZJH 自上而下：表、按钮行、投影勾选
        m_pPoints = new QTableWidget(0, 4, pW);  // 20261031 ZJH 0 行 4 列：像素行、像素列、X、Y
        // 20261031 ZJH 列标题：像素行列与世界坐标（mm）
        m_pPoints->setHorizontalHeaderLabels({tr("像素行"), tr("像素列"), QStringLiteral("X (mm)"), QStringLiteral("Y (mm)")});
        m_pPoints->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);  // 20261031 ZJH 四列平分宽度
        m_pPoints->setSelectionBehavior(QAbstractItemView::SelectRows);             // 20261031 ZJH 整行选中，「填所选行」按行认
        pV->addWidget(m_pPoints, 1);  // 20261031 ZJH 表格吃掉多余高度
        auto* pBtns = new QHBoxLayout;  // 20261031 ZJH 表下面一行按钮
        auto* pAdd = new QPushButton(tr("加一行"), pW);  // 20261031 ZJH 在末尾加一行
        auto* pDel = new QPushButton(tr("删所选"), pW);  // 20261031 ZJH 删掉当前行
        auto* pPick = new QPushButton(tr("在图上点：填所选行的像素"), pW);  // 20261031 ZJH 进入点选，给当前行填像素
        m_pProjective = new QCheckBox(tr("投影模式（视角倾斜时选，≥4 对）"), pW);  // 20261031 ZJH 投影模式勾选框
        // 20261031 ZJH 三颗按钮靠左排，右边留弹簧
        pBtns->addWidget(pAdd); pBtns->addWidget(pDel); pBtns->addWidget(pPick); pBtns->addStretch(1);
        pV->addLayout(pBtns);  // 20261031 ZJH 按钮行放在表下面
        pV->addWidget(m_pProjective);  // 20261031 ZJH 投影勾选放最下面
        // 20261031 ZJH 在表末尾加一行全 0 的点对并选中它
        auto addRow = [this] {
            const int r = m_pPoints->rowCount();  // 20261031 ZJH 新行的下标
            m_pPoints->insertRow(r);              // 20261031 ZJH 在末尾插入一行
            // 20261031 ZJH 四格都先填 0
            for (int c = 0; c < 4; ++c) m_pPoints->setItem(r, c, new QTableWidgetItem(QStringLiteral("0")));
            m_pPoints->selectRow(r);            // 20261031 ZJH 选中新行，点选时直接填它
        };
        for (int i = 0; i < 9; ++i) addRow();   // 缺省九行——名字就叫九点
        connect(pAdd, &QPushButton::clicked, this, [addRow] { addRow(); });  // 20261031 ZJH 加一行按钮
        // 20261031 ZJH 删所选：有当前行才删
        connect(pDel, &QPushButton::clicked, this, [this] { const int r = m_pPoints->currentRow(); if (r >= 0) m_pPoints->removeRow(r); });
        // 20261031 ZJH 点选填所选行：先要选了行
        connect(pPick, &QPushButton::clicked, this, [this] {
            if (m_pPoints->currentRow() < 0) { m_pHint->setText(tr("先在表里选一行")); return; }  // 20261031 ZJH 没选行就提示，不进点选
            m_nPickTarget = 2;  // 20261031 ZJH 点选目标 2 = 九点表当前行
            m_pHint->setText(tr("在右图上点第 %1 行对应的那个点").arg(m_pPoints->currentRow() + 1));    // 20261031 ZJH 提示点第几行对应的点（从 1 数）
        });
        m_pInputStack->addWidget(pW);  // 20261031 ZJH 九点页放进叠放（下标 1）
    }
    // ---- 标定板 ----
    {
        auto* pW = new QWidget(pPage);  // 20261031 ZJH 板输入页（标定板与编码棋盘格共用）
        auto* pForm = new QFormLayout(pW);  // 20261031 ZJH 表单：一行一项
        m_pBoardForm = pForm;  // 20260929 ZJH 编码棋盘格共用这张表单，goTo 里按模式藏行
        auto* pDirRow = new QHBoxLayout;    // 20261031 ZJH 图集目录一行：路径框、选目录、张数
        m_pImageDir = new QLineEdit(pW); m_pImageDir->setReadOnly(true);  // 20261031 ZJH 路径框只读，只能经「选目录」填
        auto* pPickDir = new QPushButton(tr("选目录…"), pW);                 // 20261031 ZJH 弹出选目录框
        m_pImageCount = new QLabel(tr("0 张"), pW);                        // 20261031 ZJH 扫到几张图
        // 20261031 ZJH 路径框吃掉余宽，按钮与张数靠右
        pDirRow->addWidget(m_pImageDir, 1); pDirRow->addWidget(pPickDir); pDirRow->addWidget(m_pImageCount);
        // 20261031 ZJH 选目录：扫出图集，填路径并记下每张图的路径
        connect(pPickDir, &QPushButton::clicked, this, [this] {
            // 20261031 ZJH 弹系统选目录框，从当前路径起
            const QString strDir = QFileDialog::getExistingDirectory(this, tr("选标定板图集目录"), m_pImageDir->text());
            if (strDir.isEmpty()) return;  // 20261031 ZJH 取消了就什么都不改
            ImageSet set; QString strErr;  // 20261031 ZJH 扫出来的图集与失败原因
            if (!scanImageSet(strDir, &set, &strErr)) { m_pHint->setText(strErr); return; }  // 20261031 ZJH 扫不出来：提示原因并停住
            m_pImageDir->setText(set.strDir);  // 20261031 ZJH 回显扫到的目录
            m_input.lstImagePaths.clear();     // 20261031 ZJH 换目录先清掉旧的图路径
            for (const ImageSetEntry& e : set.vecEntries) m_input.lstImagePaths << e.strPath;  // 20261031 ZJH 每张图的路径记进输入
            m_pImageCount->setText(tr("%1 张").arg(set.vecEntries.size()));                     // 20261031 ZJH 回显张数
        });
        pForm->addRow(tr("多姿态板图"), pDirRow);  // 20261031 ZJH 图集目录这一行
        auto* pDescrRow = new QHBoxLayout;    // 20261031 ZJH 板描述文件一行：路径框加浏览
        m_pDescr = new QLineEdit(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr"), pW);  // 20261031 ZJH 缺省填 HALCON 自带的 100 mm 板描述文件
        auto* pPickDescr = new QPushButton(tr("浏览…"), pW);  // 20261031 ZJH 弹出选文件框
        // 20261031 ZJH 浏览：从 HALCON 自带的标定目录起选板描述文件
        connect(pPickDescr, &QPushButton::clicked, this, [this] {
            // 20261031 ZJH 弹系统选文件框，过滤器先列 descr 与 cpd 两种板描述文件，也可切到所有文件
            const QString strFile = QFileDialog::getOpenFileName(this, tr("选板描述文件"), abi::expandEnv(QStringLiteral("${HALCONROOT}/calib")),
                                                                 tr("标定板 (*.descr *.cpd);;所有文件 (*)"));
            if (!strFile.isEmpty()) m_pDescr->setText(strFile);  // 20261031 ZJH 选了才填，取消不改
        });
        pDescrRow->addWidget(m_pDescr, 1); pDescrRow->addWidget(pPickDescr);  // 20261031 ZJH 路径框吃掉余宽，浏览按钮在右
        pForm->addRow(tr("板描述文件"), pDescrRow);                   // 20261031 ZJH 板描述文件这一行
        m_pDescrRow = pDescrRow;  // 20260929 ZJH 编码棋盘格不要板描述文件，这一行要能藏
        // 20260929 ZJH 编码棋盘格的格距：码里的数字是「格」，乘格距才是毫米
        m_pCellPitch = new QDoubleSpinBox(pW); m_pCellPitch->setRange(0.001, 1000.0); m_pCellPitch->setDecimals(4); m_pCellPitch->setValue(1.0); m_pCellPitch->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 悬停说明格距怎么填
        m_pCellPitch->setToolTip(tr("相邻两个角点的间距，看板上印的标称（BH-CF240 是 1 mm）"));
        pForm->addRow(tr("格距（编码棋盘格）"), m_pCellPitch);  // 20261031 ZJH 格距这一行
        m_pCamType = new QComboBox(pW);                // 20261031 ZJH 镜头型号下拉
        m_pCamType->addItems(vision::calibCameraTypes());  // 20261031 ZJH 型号清单取自求解器支持的相机模型
        pForm->addRow(tr("镜头型号"), m_pCamType);             // 20261031 ZJH 镜头型号这一行
        // 20261031 ZJH 焦距：0.1 到 1000 mm，缺省 8 mm
        m_pFocus = new QDoubleSpinBox(pW); m_pFocus->setRange(0.1, 1000.0); m_pFocus->setDecimals(3); m_pFocus->setValue(8.0); m_pFocus->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 放大倍率：0.001 到 100，缺省 1 倍
        m_pMagnification = new QDoubleSpinBox(pW); m_pMagnification->setRange(0.001, 100.0); m_pMagnification->setDecimals(4); m_pMagnification->setValue(1.0);
        // 20261031 ZJH 像元尺寸：0.1 到 100 µm，缺省 3.45 µm
        m_pPixelUm = new QDoubleSpinBox(pW); m_pPixelUm->setRange(0.1, 100.0); m_pPixelUm->setDecimals(3); m_pPixelUm->setValue(3.45); m_pPixelUm->setSuffix(QStringLiteral(" µm"));
        pForm->addRow(tr("焦距（投影型号）"), m_pFocus);  // 20261031 ZJH 焦距一行
        pForm->addRow(tr("放大倍率（远心型号）"), m_pMagnification);  // 20261031 ZJH 放大倍率一行
        pForm->addRow(tr("像元尺寸"), m_pPixelUm);              // 20261031 ZJH 像元尺寸一行
        m_pRefPose = new QSpinBox(pW); m_pRefPose->setRange(1, 999); m_pRefPose->setValue(1);  // 20261031 ZJH 参考姿态从 1 数（收集时减 1 成下标），缺省第 1 张
        pForm->addRow(tr("哪一张当工件平面（第几张）"), m_pRefPose);     // 20261031 ZJH 参考姿态这一行
        // 20261031 ZJH 原点 X 平移：正负 1 万 mm，3 位小数
        m_pOriginDx = new QDoubleSpinBox(pW); m_pOriginDx->setRange(-1e4, 1e4); m_pOriginDx->setDecimals(3); m_pOriginDx->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 原点 Y 平移：同上
        m_pOriginDy = new QDoubleSpinBox(pW); m_pOriginDy->setRange(-1e4, 1e4); m_pOriginDy->setDecimals(3); m_pOriginDy->setSuffix(QStringLiteral(" mm"));
        pForm->addRow(tr("世界原点相对板原点 X"), m_pOriginDx);      // 20261031 ZJH 原点 X 一行
        pForm->addRow(tr("世界原点相对板原点 Y"), m_pOriginDy);      // 20261031 ZJH 原点 Y 一行
        // 20260929 ZJH 测量面高度补偿：标定解出的是板面，生产量的是工件被测面；板与工件平放在同一个面上时差「工件高 − 板厚」。
        // 不补这一段，透视镜头下量出的尺寸整体偏大（被测面更近、像更大）
        m_pPlateThick = new QDoubleSpinBox(pW); m_pPlateThick->setRange(0.0, 1000.0); m_pPlateThick->setDecimals(3); m_pPlateThick->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 悬停说明板厚怎么量
        m_pPlateThick->setToolTip(tr("从放置面量到标志点所在板面（含基材）。两项都填 0 = 就在板面上量"));
        // 20261031 ZJH 工件被测面高度：正负 1000 mm，可为负
        m_pPartHeight = new QDoubleSpinBox(pW); m_pPartHeight->setRange(-1000.0, 1000.0); m_pPartHeight->setDecimals(3); m_pPartHeight->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 悬停说明被测面高度怎么量
        m_pPartHeight->setToolTip(tr("从同一放置面量到工件被测面；被测面低于放置面（如凹槽底）填负数"));
        pForm->addRow(tr("标定板厚度"), m_pPlateThick);  // 20261031 ZJH 板厚一行
        pForm->addRow(tr("工件被测面高度"), m_pPartHeight);  // 20261031 ZJH 被测面高度一行
        m_pInputStack->addWidget(pW);                 // 20261031 ZJH 板输入页放进叠放（下标 2）
    }
    pLayout->addWidget(m_pInputStack, 1);             // 20261031 ZJH 叠放吃掉整页高度
    return pPage;  // 20261031 ZJH 交回输入页
}

// ============================================================================ ③ 计算
QWidget* CalibWizard::buildSolvePage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 计算页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下：按钮、结果
    auto* pRun = new QPushButton(tr("开始计算"), pPage);  // 20261031 ZJH 开始计算按钮
    connect(pRun, &QPushButton::clicked, this, &CalibWizard::runSolve);  // 20261031 ZJH 点了就求解
    pLayout->addWidget(pRun);                // 20261031 ZJH 按钮摆最上面
    m_pSolveText = new QPlainTextEdit(pPage);         // 20261031 ZJH 求解结果文本区
    m_pSolveText->setReadOnly(true);                  // 20261031 ZJH 只读，只给人看
    pLayout->addWidget(m_pSolveText, 1);              // 20261031 ZJH 结果区吃掉余下高度
    return pPage;  // 20261031 ZJH 交回计算页
}

// ============================================================================ ④ 校验
QWidget* CalibWizard::buildVerifyPage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 校验页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下：留出法、实物校验行、结果
    auto* pHoldout = new QPushButton(tr("留出法校验（标定板：拿没参与解算的图去量）"), pPage);  // 20261031 ZJH 留出法按钮
    connect(pHoldout, &QPushButton::clicked, this, &CalibWizard::runHoldout);  // 20261031 ZJH 点了跑留出法
    pLayout->addWidget(pHoldout);            // 20261031 ZJH 留出法按钮摆最上面
    auto* pRow = new QHBoxLayout;            // 20261031 ZJH 实物校验一行
    // 20261031 ZJH 标称长度：0.0001 到 100000 mm，缺省 10 mm
    m_pNominalMm = new QDoubleSpinBox(pPage); m_pNominalMm->setRange(0.0001, 100000.0); m_pNominalMm->setDecimals(4); m_pNominalMm->setValue(10.0); m_pNominalMm->setSuffix(QStringLiteral(" mm"));
    auto* pPick = new QPushButton(tr("实物校验：在图上点一段已知长度的两端"), pPage);  // 20261031 ZJH 进入点选两点做实物校验
    m_pCheckPts = new QLabel(tr("还没点"), pPage);                      // 20261031 ZJH 回显点的两点与长度
    // 20261031 ZJH 点选目标 3 = 实物校验，从起点开始点
    connect(pPick, &QPushButton::clicked, this, [this] { m_nPickTarget = 3; m_nPickIndex = 0; m_pHint->setText(tr("在右图上点已知长度的起点")); });
    // 20261031 ZJH 一行摆：标称长度标签、数值框、点选按钮、回显
    pRow->addWidget(new QLabel(tr("标称长度"), pPage)); pRow->addWidget(m_pNominalMm); pRow->addWidget(pPick); pRow->addWidget(m_pCheckPts, 1);
    pLayout->addLayout(pRow);  // 20261031 ZJH 实物校验行放在留出法下面
    m_pVerifyText = new QPlainTextEdit(pPage);  // 20261031 ZJH 校验结果文本区（逐条追加）
    m_pVerifyText->setReadOnly(true);           // 20261031 ZJH 只读
    pLayout->addWidget(m_pVerifyText, 1);       // 20261031 ZJH 结果区吃掉余下高度
    return pPage;  // 20261031 ZJH 交回校验页
}

// ============================================================================ ⑤ 保存
QWidget* CalibWizard::buildSavePage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 保存页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下
    m_pSaveText = new QLabel(pPage);         // 20261031 ZJH 保存说明（进这一页时现填）
    m_pSaveText->setWordWrap(true);          // 20261031 ZJH 说明长，自动折行
    pLayout->addWidget(m_pSaveText);         // 20261031 ZJH 说明摆最上面
    pLayout->addStretch(1);                  // 20261031 ZJH 弹簧把说明顶到上面
    return pPage;  // 20261031 ZJH 交回保存页
}

// 20261031 ZJH 切到第 nStep 步：按步准备页面内容，刷新标题、按钮和提示
void CalibWizard::goTo(int nStep) {
    if (nStep < 0 || nStep >= kSteps) return;  // 20261031 ZJH 越界就不动
    m_nPickTarget = 0;                     // 20261031 ZJH 换页即退出点选
    // 20261031 ZJH 进输入页：按模式翻到对应输入页，并藏掉另一种板的专用行
    if (nStep == 1) {
        const CalibWizardMode m = mode();  // 当前选的模式
        // 20260929 ZJH 编码棋盘格与标定板共用第 3 张输入页（下标 2）；其余模式按枚举值对页
        const bool bCoded = (m == CalibWizardMode::CodedBoard);
        // 20261031 ZJH 两种板都翻到下标 2 那张，其余按枚举值对页
        m_pInputStack->setCurrentIndex(bCoded ? static_cast<int>(CalibWizardMode::Plate) : static_cast<int>(m));
        // 20260929 ZJH 标定板要板描述文件、编码棋盘格要格距，各藏对方那一行（Qt 6.4 起 QFormLayout 能整行藏）
        m_pBoardForm->setRowVisible(m_pDescrRow, !bCoded);
        m_pBoardForm->setRowVisible(m_pCellPitch, bCoded);  // 20261031 ZJH 格距行只在编码棋盘格时显示
    }
    // 20261031 ZJH 进保存页：写明会写到哪、写进方案哪里，并附上求解摘要
    if (nStep == 4) {
        // 20261031 ZJH 说明文字：文件名、工位名与摘要各占一个占位
        m_pSaveText->setText(tr("将写入 recipes/%1，并写进方案里工位「%2」的标定字段。\n保存后重装工位使之生效（标定不是热更新对象）。\n\n%3")
                                 .arg(calibFileFor(m_strStation), m_strStation, m_outcome.lstSummary.join(QLatin1Char('\n'))));
    }
    m_pSteps->setCurrentIndex(nStep);  // 20261031 ZJH 翻到这一步
    // 20261031 ZJH 标题「第 n 步 / 5：步名」，步名按当时界面语言翻译
    m_pStepTitle->setText(tr("第 %1 步 / %2：%3").arg(nStep + 1).arg(kSteps).arg(tr(kStepTitles[nStep])));
    m_pPrev->setEnabled(nStep > 0);    // 20261031 ZJH 第 ① 步没有上一步
    m_pNext->setText(nStep == kSteps - 1 ? tr("保存并应用") : tr("下一步"));  // 20261031 ZJH 最后一步按钮变「保存并应用」
    // 20261031 ZJH 输入页且工位没有画面：提示像素只能手填，其余清空提示
    m_pHint->setText(nStep == 1 && !(m_pFrame && m_pFrame->hoImage.IsInitialized())
                         ? tr("这个工位现在没有画面，像素点只能手填（先让工位出一帧再开向导可在图上点）")
                         : QString());
}

// 20261031 ZJH 按当前模式从输入页收集输入，不合法时写原因交回假
bool CalibWizard::collectInput(QString* pErr) {
    m_input.mode = mode();  // 20261031 ZJH 记下当前模式
    // 20261031 ZJH 按模式收不同的一组字段
    switch (m_input.mode) {
    case CalibWizardMode::Scale:  // 20261031 ZJH 比例模式
        m_input.dKnownLengthMm = m_pKnownMm->value();  // 20261031 ZJH 已知长度（mm）
        m_input.dPixelLength = m_pPixelLen->value();   // 20261031 ZJH 像素长度
        // 20261031 ZJH 像素长度不是正数：要点两点或手填
        if (!(m_input.dPixelLength > 0.0)) { if (pErr) *pErr = tr("像素长度还是 0：在图上点两点，或直接填"); return false; }
        break;
    case CalibWizardMode::NPoint: {                    // 20261031 ZJH 九点模式（块里有局部变量，单独成块）
        m_input.vecPoints.clear();                     // 20261031 ZJH 重新收集，先清空旧的点对
        // 20261031 ZJH 逐行读表里的点对
        for (int r = 0; r < m_pPoints->rowCount(); ++r) {
            vision::CalibPointPair pr;                 // 20261031 ZJH 这一行的点对
            bool bOk[4] = {false, false, false, false};  // 20261031 ZJH 四格各自能不能转成数
            pr.dRow = m_pPoints->item(r, 0) ? m_pPoints->item(r, 0)->text().toDouble(&bOk[0]) : 0.0;  // 20261031 ZJH 像素行，格子不存在时取 0 且记为不是数字
            pr.dCol = m_pPoints->item(r, 1) ? m_pPoints->item(r, 1)->text().toDouble(&bOk[1]) : 0.0;  // 20261031 ZJH 像素列
            pr.dXMm = m_pPoints->item(r, 2) ? m_pPoints->item(r, 2)->text().toDouble(&bOk[2]) : 0.0;  // 20261031 ZJH 世界 X（mm）
            pr.dYMm = m_pPoints->item(r, 3) ? m_pPoints->item(r, 3)->text().toDouble(&bOk[3]) : 0.0;  // 20261031 ZJH 世界 Y（mm）
            // 20261031 ZJH 有一格不是数字：说明是第几行并失败
            if (!(bOk[0] && bOk[1] && bOk[2] && bOk[3])) { if (pErr) *pErr = tr("第 %1 行有不是数字的格子").arg(r + 1); return false; }
            m_input.vecPoints.push_back(pr);  // 20261031 ZJH 收进点对
        }
        m_input.bProjective = m_pProjective->isChecked();  // 20261031 ZJH 投影模式还是仿射
        break;
    }
    case CalibWizardMode::Plate:       // 20261031 ZJH 标定板：与下一行的编码棋盘格走同一段
    case CalibWizardMode::CodedBoard:  // 20260929 ZJH 两种板共用这一组输入；各自专用的那一项两个都收，求解时各取所需
        m_input.strPlateDescr = m_pDescr->text().trimmed();  // 20261031 ZJH 板描述文件路径（去掉首尾空白）
        m_input.dCellPitchMm = m_pCellPitch->value();        // 20261031 ZJH 格距（只编码棋盘格用）
        m_input.dPlateThicknessMm = m_pPlateThick->value();  // 20261031 ZJH 板厚（测量面补偿）
        m_input.dPartHeightMm = m_pPartHeight->value();      // 20261031 ZJH 工件被测面高度（测量面补偿）
        m_input.setup.strCameraType = m_pCamType->currentText();  // 20261031 ZJH 镜头型号
        m_input.setup.dFocusMm = m_pFocus->value();               // 20261031 ZJH 焦距（mm）
        m_input.setup.dMagnification = m_pMagnification->value();  // 20261031 ZJH 放大倍率
        m_input.setup.dPixelSizeUm = m_pPixelUm->value();          // 20261031 ZJH 像元尺寸（µm）
        m_input.nRefPose = m_pRefPose->value() - 1;                // 20261031 ZJH 界面从 1 数，求解用下标，减 1
        m_input.dOriginDxMm = m_pOriginDx->value();                // 20261031 ZJH 原点 X 平移
        m_input.dOriginDyMm = m_pOriginDy->value();                // 20261031 ZJH 原点 Y 平移
        // 20261031 ZJH 图少于 3 张：不够求解下限
        if (m_input.lstImagePaths.size() < 3) { if (pErr) *pErr = tr("标定板至少要 3 张图（现在 %1 张）").arg(m_input.lstImagePaths.size()); return false; }
        // 20261031 ZJH 参考姿态超出图的张数
        if (m_input.nRefPose >= m_input.lstImagePaths.size()) { if (pErr) *pErr = tr("「哪一张当工件平面」超出了图的张数"); return false; }
        break;
    }
    m_bSolved = false;  // 20261031 ZJH 输入可能变了，旧的求解结果作废
    return true;        // 20261031 ZJH 收集成功
}

// 20261031 ZJH 图上点了一下：按点选目标分派（2 = 九点表填像素，1 和 3 = 量两点长度）
void CalibWizard::onPixelClicked(double dRow, double dCol) {
    if (m_nPickTarget == 0) return;  // 20261031 ZJH 不在点选：忽略
    // 20261031 ZJH 九点：把点的像素填进表的当前行
    if (m_nPickTarget == 2) {
        const int r = m_pPoints->currentRow();  // 20261031 ZJH 当前选中的行
        if (r >= 0) {                // 20261031 ZJH 有选中行才填
            m_pPoints->item(r, 0)->setText(QString::number(dRow, 'f', 2));  // 20261031 ZJH 像素行，两位小数
            m_pPoints->item(r, 1)->setText(QString::number(dCol, 'f', 2));  // 20261031 ZJH 像素列，两位小数
            // 20261031 ZJH 提示已填好，让人选下一行再点
            m_pHint->setText(tr("第 %1 行像素已填 (%2, %3)；选下一行再点").arg(r + 1).arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1));
        }
        m_nPickTarget = 0;  // 20261031 ZJH 一次点选只填一行
        return;             // 20261031 ZJH 九点这一路到此为止
    }
    m_dPick[m_nPickIndex][0] = dRow;  // 20261031 ZJH 记下这一点的行
    m_dPick[m_nPickIndex][1] = dCol;  // 20261031 ZJH 记下这一点的列
    if (m_nPickIndex == 0) { m_nPickIndex = 1; m_pHint->setText(tr("再点终点")); return; }  // 20261031 ZJH 点的是起点：等终点
    const double dLen = pixelDistance(m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1]);  // 20261031 ZJH 两点之间的像素距离
    // 20261031 ZJH 回显文字：两点坐标与长度
    const QString strPts = QStringLiteral("A(%1, %2) B(%3, %4) = %5 px")
                               .arg(m_dPick[0][0], 0, 'f', 1).arg(m_dPick[0][1], 0, 'f', 1).arg(m_dPick[1][0], 0, 'f', 1).arg(m_dPick[1][1], 0, 'f', 1).arg(dLen, 0, 'f', 2);
    if (m_nPickTarget == 1) { m_pPixelLen->setValue(dLen); m_pScalePts->setText(strPts); }          // 20261031 ZJH 比例：像素长度填进数值框并回显
    else { m_pCheckPts->setText(strPts); runLengthCheck(); }  // 20261031 ZJH 实物校验：回显后立刻校验
    m_nPickTarget = 0;  // 20261031 ZJH 两点点完，退出点选
    m_pHint->clear();   // 20261031 ZJH 清掉点选提示
}

// 20261031 ZJH 第 ③ 步：收集输入并求解，结果写进结果区
void CalibWizard::runSolve() {
    QString strErr;  // 20261031 ZJH 收集失败的原因
    if (!collectInput(&strErr)) { m_pSolveText->setPlainText(strErr); return; }  // 20261031 ZJH 输入不合法：原因写进结果区
    QApplication::setOverrideCursor(Qt::WaitCursor);  // 20261031 ZJH 求解可能要几秒，转成等待光标
    m_pSolveText->setPlainText(tr("正在计算…"));          // 20261031 ZJH 先给一句正在计算
    QApplication::processEvents();                    // 20261031 ZJH 让上面那句先画出来再开算
    m_table = vision::CalibTable();                   // 20261031 ZJH 清成空标定表再求解
    m_outcome = solveWizard(m_input, &m_table);       // 20261031 ZJH 求解，标定表写进成员
    QApplication::restoreOverrideCursor();            // 20261031 ZJH 恢复光标
    m_bSolved = m_outcome.bOk;                        // 20261031 ZJH 记下算没算成
    // 20261031 ZJH 成功写摘要，失败写原因
    m_pSolveText->setPlainText(m_outcome.bOk ? m_outcome.lstSummary.join(QLatin1Char('\n')) : tr("失败：%1").arg(m_outcome.strError));
    m_pHint->setText(m_outcome.bOk ? tr("算成了，下一步可以校验，或直接去保存") : QString());  // 20261031 ZJH 成功时提示下一步能做什么
}

// 20261031 ZJH 第 ④ 步：留出法校验，留一部分图不参与解算，拿去量精度
void CalibWizard::runHoldout() {
    // 20260929 ZJH 留出法目前只接圆点标定板（holdoutValidate 走 find_calib_object）；编码棋盘格说清楚，别让人以为按钮坏了
    if (m_input.mode == CalibWizardMode::CodedBoard) { m_pVerifyText->appendPlainText(tr("编码棋盘格暂不支持留出法：请用下面的实物校验")); return; }
    // 20261031 ZJH 不是标定板模式：说明并停
    if (m_input.mode != CalibWizardMode::Plate) { m_pVerifyText->appendPlainText(tr("留出法只对标定板模式有意义")); return; }
    // 20261031 ZJH 图少于 4 张：至少 3 张解、1 张量
    if (m_input.lstImagePaths.size() < 4) { m_pVerifyText->appendPlainText(tr("留出法至少要 4 张图（3 张解、1 张量）")); return; }
    vision::CalibPlateInput in;  // 20261031 ZJH 交给求解器的标定板输入
    // 20261031 ZJH 板描述、相机参数与参考姿态照抄第 ③ 步
    in.strPlateDescr = m_input.strPlateDescr; in.setup = m_input.setup; in.nRefPoseIndex = m_input.nRefPose;
    in.dOriginDxMm = m_input.dOriginDxMm; in.dOriginDyMm = m_input.dOriginDyMm;  // 20261031 ZJH 原点平移照抄
    // 20260929 ZJH 与第 ③ 步同一套测量面参数（留出法只量内参，这两项不影响它的读数，但输入保持一致）
    in.dPlateThicknessMm = m_input.dPlateThicknessMm; in.dPartHeightMm = m_input.dPartHeightMm;
    try {  // 20261031 ZJH 读图可能抛 HALCON 异常
        // 20261031 ZJH 逐张读入（路径里的环境变量先展开）
        for (const QString& s : m_input.lstImagePaths) { HalconCpp::HImage ho; ho.ReadImage(abi::expandEnv(s).toUtf8().constData()); in.vecImages.push_back(ho); }
    // 20261031 ZJH 读图失败：报 HALCON 的错误信息并停
    } catch (HalconCpp::HException& e) { m_pVerifyText->appendPlainText(tr("读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()))); return; }
    QApplication::setOverrideCursor(Qt::WaitCursor);  // 20261031 ZJH 留出法要解好几遍，转等待光标
    const int nTrain = static_cast<int>(in.vecImages.size()) - std::max(1, static_cast<int>(in.vecImages.size()) / 4);   // 留 1/4（至少 1 张）去量
    const vision::CalibHoldoutResult r = vision::CalibSolver::holdoutValidate(in, nTrain);  // 20261031 ZJH 用前 nTrain 张求解，其余去量
    QApplication::restoreOverrideCursor();            // 20261031 ZJH 恢复光标
    if (!r.bOk) { m_pVerifyText->appendPlainText(tr("留出法失败：%1").arg(r.strError)); return; }  // 20261031 ZJH 留出法失败：报原因
    // 20261031 ZJH 写出解与量各几张、拟合残差和留出集精度
    m_pVerifyText->appendPlainText(tr("留出法：%1 张解、%2 张量（%3 点）——拟合残差 RMS %4 px；留出集 RMS %5 px / 最大 %6 px，RMS %7 mm / 最大 %8 mm。"
                                                  "留出集那个数才是精度；两者差得越远过拟合越重")
                                       .arg(r.nTrainPoses).arg(r.nTestPoses).arg(r.nTestPoints)
                                       .arg(QString::number(r.dFitRmsPx, 'g', 4), QString::number(r.dHoldoutRmsPx, 'g', 4), QString::number(r.dHoldoutMaxPx, 'g', 4),
                                            QString::number(r.dHoldoutRmsMm, 'g', 4), QString::number(r.dHoldoutMaxMm, 'g', 4)));
}

// 20261031 ZJH 第 ④ 步：拿点的两点做实物校验，报标称、实测与偏差
void CalibWizard::runLengthCheck() {
    if (!m_bSolved) { m_pVerifyText->appendPlainText(tr("先在第 ③ 步算出标定")); return; }  // 20261031 ZJH 没算出标定：先回第 ③ 步
    // 20261031 ZJH 用标定表把两点换成世界长度，跟标称比
    const vision::CalibLengthCheck c = vision::CalibSolver::verifyKnownLength(m_table, m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1], m_pNominalMm->value());
    if (!c.bOk) { m_pVerifyText->appendPlainText(tr("实物校验失败：%1").arg(c.strError)); return; }  // 20261031 ZJH 校验失败：报原因
    m_pVerifyText->appendPlainText(tr("实物校验：标称 %1 mm，实测 %2 mm，偏差 %3 mm（%4%）")                 // 20261031 ZJH 写出标称、实测、偏差与相对偏差
                                       .arg(QString::number(c.dNominalMm, 'g', 6), QString::number(c.dMeasuredMm, 'g', 6),
                                            QString::number(c.dDeviationMm, 'g', 4), QString::number(c.dRelative * 100.0, 'g', 3)));
}

// 20261031 ZJH 第 ⑤ 步：写标定文件，记下相对路径并关掉对话框
void CalibWizard::doSave() {
    if (!m_bSolved) { m_pHint->setText(tr("还没算出标定，回第 ③ 步")); return; }  // 20261031 ZJH 没算出标定不让保存
    const QString strRel = calibFileFor(m_strStation);                  // 20261031 ZJH 标定文件的相对路径（按工位名起名）
    QString strErr;  // 20261031 ZJH 写盘失败的原因
    // 20261031 ZJH 写盘失败：在提示行说原因，不关对话框
    if (!m_table.save(strRel, &strErr)) { m_pHint->setText(tr("写文件失败：%1").arg(strErr)); return; }
    m_strSavedPath = strRel;  // 20261031 ZJH 记下相对路径，宿主读去写进方案
    // 20261031 ZJH 记一行日志：工位、文件与模式
    QZ_LOGI("CalibWizard", QStringLiteral("工位 %1 标定已保存：%2（%3）").arg(m_strStation, strRel, calibWizardModeName(m_input.mode)));
    accept();                 // 20261031 ZJH 以接受关闭，宿主据此写方案并重装工位
}

}
