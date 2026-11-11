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
#include "Thumbnail.h"       // 20261107 ZJH 板图缩略图（HImage → 小 QImage 的唯一换算口子）
#include "CalibPlateFiles.h" // 20261108 ZJH T3：内置板描述文件（下拉列的 22 个、写法规整、一句人话）

#include <QApplication>
#include <QDateTime>         // 20261107 ZJH 采来的板图文件名带时刻
#include <QDir>              // 20261107 ZJH 标定图文件夹
#include <QFile>             // 20261107 ZJH 删采来的板图文件
#include <QFileInfo>         // 20261107 ZJH 路径规整、文件在不在
#include <QIcon>             // 20261107 ZJH 缩略图项的图标
#include <QJsonDocument>     // 20261108 ZJH T3：打开已有标定时读标定文件还原板型
#include <QListWidget>       // 20261107 ZJH 板图缩略图条
#include <QMessageBox>        // 20261111 ZJH P2：清除某一层前的确认框
#include <QInputDialog>        // 20261111 ZJH P4：选从哪台相机复制
#include <QPointer>          // 20261107 ZJH 取帧回来时向导可能已关
#include <QSignalBlocker>    // 20261107 ZJH 重排缩略图不发「换了选中」
#include <QStyle>            // 20261107 ZJH 横向滚动条的高度（缩略图条定高）
#include <algorithm>         // 20261107 ZJH std::sort / std::unique / std::min / std::max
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
constexpr int kThumbSide = 96;   // 20261107 ZJH 板图缩略图的长边（逻辑像素）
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
    // 20261111 ZJH P2：工位已有标定先读进来（第 ① 步要说已有哪几层、求解从它出发只换自己那一层）；读不出就当没有（原因进日志）
    if (!m_strExisting.isEmpty()) {
        QString strLoadErr;   // 20261111 ZJH 读文件失败的原因
        if (!m_tableBase.load(m_strExisting, &strLoadErr)) {
            QZ_LOGW("CalibWizard", QStringLiteral("工位 %1 已有的标定文件读不出：%2").arg(strStation, strLoadErr));   // 20261111 ZJH 进日志
            m_tableBase = vision::CalibTable();   // 20261111 ZJH 读失败时 load 不改原状态，这里显式清成空表
            // 20261111 ZJH 评审 I3：文件**在**却读不出（版本太新 / 手改坏）≠ 没有标定——不能当成「新建」静默覆盖；明说，保存前要确认。文件根本不在 = 没有标定，照旧
            if (QFileInfo::exists(abi::resolveRecipePath(m_strExisting))) m_strExistingErr = strLoadErr;
        }
    }
    resize(1180, 720);  // 20261031 ZJH 初始窗口大小，左右两栏都放得下
    auto* pRoot = new QVBoxLayout(this);               // 20261031 ZJH 自上而下的总布局
    m_pStepTitle = new QLabel(this);                   // 20261031 ZJH 顶部步骤标题
    m_pStepTitle->setObjectName(QStringLiteral("calibStepTitle"));   // 20261107 ZJH 对象名（用例按名找）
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
    // 20261107 ZJH 右侧改成一列：图在上（吃掉余高），两种板的第 ② 步图下面多一条板图缩略图
    auto* pRight = new QVBoxLayout;                    // 20261107 ZJH 右侧一列（部件父仍是本对话框：HalconView 不换父）
    m_pView = new HalconView(this);
    m_pView->setMinimumWidth(420);                     // 20261031 ZJH 图至少 420 宽，点像素才看得清
    connect(m_pView, &HalconView::pixelClicked, this, &CalibWizard::onPixelClicked);  // 20261031 ZJH 图上点一下，交给点选处理（行、列像素坐标）
    pRight->addWidget(m_pView, 1);                     // 20261107 ZJH 图吃掉右侧余高
    m_pShotStrip = buildShotStrip();                   // 20261107 ZJH 板图缩略图条（缺省藏着）
    pRight->addWidget(m_pShotStrip);                   // 20261107 ZJH 摆在图下面
    pBody->addLayout(pRight, 4);                       // 20261031 ZJH 图像占 4 份宽
    pRoot->addLayout(pBody, 1);                        // 20261031 ZJH 中间这一行吃掉多余的高度

    m_pHint = new QLabel(this);                        // 20261031 ZJH 底部提示行
    m_pHint->setObjectName(QStringLiteral("calibHint"));   // 20261107 ZJH 对象名（用例按名找）
    m_pHint->setWordWrap(true);                        // 20261031 ZJH 长提示自动折行
    pRoot->addWidget(m_pHint);  // 20261031 ZJH 提示行摆在中间区下方
    auto* pNav = new QHBoxLayout;                      // 20261031 ZJH 底部导航按钮一行
    m_pPrev = new QPushButton(tr("上一步"), this);        // 20261031 ZJH 回上一步
    m_pNext = new QPushButton(tr("下一步"), this);        // 20261031 ZJH 去下一步（最后一步变成保存）
    m_pPrev->setObjectName(QStringLiteral("calibPrev"));   // 20261107 ZJH 对象名（用例按名找）
    m_pNext->setObjectName(QStringLiteral("calibNext"));   // 20261107 ZJH 对象名（用例按名找）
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
    updateGrabRow();  // 20261107 ZJH 还没交钩子：采图那一行先藏起（旧调用方不交就一直藏着）
    restoreFromExisting();   // 20261108 ZJH T3：工位已有标定 → 照它记的模式与板型还原（不被新缺省「棋盘格」冲掉）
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
    if (m_pRadPlate->isChecked()) return calibModeForBoard(boardChoice());   // 20261107 ZJH 标定板：按板型下拉分到 Plate / CodedBoard / GridBoard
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
            tr("最快：量一段已知长度占多少像素，或直接填已知的像素当量（横向、纵向可以分开填）。适合镜头正对、畸变可忽略的场合。"));   // 20261111 ZJH P1：加手填像素当量
    // 20261031 ZJH 九点标定卡
    addCard(m_pRadNPoint, CalibWizardMode::NPoint, tr("九点标定"),
            tr("像素点与机械坐标一一对应（至少 3 对，投影模式 4 对）。适合机械手抓取、有视角倾斜的场合。"));
    // 20261031 ZJH 标定板标定卡
    // 20261107 ZJH 原「标定板」与「编码棋盘格」两张卡合成这一张（用户 11-07「要支持 AlignSim 所有的标定板」）：板型到第 ② 步的下拉里选
    addCard(m_pRadPlate, CalibWizardMode::Plate, tr("标定板（多姿态，求内参与畸变）"),
            tr("多张不同姿态的标定板图 → 内参与畸变。唯一能纠正镜头畸变与像面倾斜的一条路，精密测量选它。"
               "下一步选板型：棋盘格、对称 / 非对称圆点、Halcon 风格圆点板、DM 码棋盘格（同 AlignSim「图案」）或 HALCON 官方标定板。"));   // 20261108 ZJH T3 照新下拉的顺序
    m_pRadScale->setChecked(true);  // 20261031 ZJH 缺省选比例
    m_pRadPlate->setObjectName(QStringLiteral("calibModePlate"));   // 20261107 ZJH 对象名（用例按名找）
    m_pRadScale->setObjectName(QStringLiteral("calibModeScale"));   // 20261111 ZJH P2 对象名（用例按名找）
    m_pRadNPoint->setObjectName(QStringLiteral("calibModeNPoint")); // 20261111 ZJH P2 对象名（用例按名找）
    // 20261111 ZJH P2（用户 11-11「内参标定和九点标定比例标定都是共存关系，不应该选了其他的就替换掉内参标定」）：
    // 原来这里是「这个工位已有标定：xxx（做完本向导会覆盖）」——现在两层各存各的，改成说清已有哪几层、这次选的模式替换哪层保留哪层，
    // 并给每一层一个单独清除的入口（要确认；清除后的标定走保存同一条宿主通路，一步可撤销）
    m_pLayerInfo = new QLabel(pPage);                                       // 20261111 ZJH 已有的层与这次的处置
    m_pLayerInfo->setObjectName(QStringLiteral("calibLayerInfo"));          // 20261111 ZJH 对象名（用例按名找）
    m_pLayerInfo->setWordWrap(true);                                        // 20261111 ZJH 长句自动折行
    m_pLayerInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);       // 20261111 ZJH 允许选中复制（路径 / 型号）
    pLayout->addWidget(m_pLayerInfo);                                       // 20261111 ZJH 摆在模式卡下面
    auto* pClearRow = new QHBoxLayout;                                      // 20261111 ZJH 两颗清除按钮一行
    m_pClearIntr = new QPushButton(tr("清除内参层…"), pPage);               // 20261111 ZJH 清内参层
    m_pClearIntr->setObjectName(QStringLiteral("calibClearIntr"));          // 20261111 ZJH 对象名（用例按名找）
    m_pClearMap = new QPushButton(tr("清除映射层…"), pPage);                // 20261111 ZJH 清映射层
    m_pClearMap->setObjectName(QStringLiteral("calibClearMap"));            // 20261111 ZJH 对象名（用例按名找）
    connect(m_pClearIntr, &QPushButton::clicked, this, [this] { onClearLayerClicked(vision::CalibLayer::Intrinsics); });   // 20261111 ZJH 点了先确认
    connect(m_pClearMap, &QPushButton::clicked, this, [this] { onClearLayerClicked(vision::CalibLayer::Mapping); });       // 20261111 ZJH 点了先确认
    m_pCopyFrom = new QPushButton(tr("从其它相机复制标定…"), pPage);   // 20261111 ZJH P4：手动复制（用户 11-11「增加手动复制功能方便测试」）
    m_pCopyFrom->setObjectName(QStringLiteral("calibCopyFrom"));      // 20261111 ZJH 对象名（用例按名找）
    m_pCopyFrom->setToolTip(tr("把另一台相机已做好的标定（内参层 + 映射层）整份复制给这一路，方便测试；复制来的会标明来源，不是真标定"));   // 20261111 ZJH 悬停说明
    m_pCopyFrom->setVisible(false);                                   // 20261111 ZJH 没有可复制的相机时藏起（setCopySources 再露）
    connect(m_pCopyFrom, &QPushButton::clicked, this, [this] { onCopyClicked(); });   // 20261111 ZJH 点了选相机并确认
    pClearRow->addWidget(m_pClearIntr); pClearRow->addWidget(m_pClearMap); pClearRow->addWidget(m_pCopyFrom); pClearRow->addStretch(1);   // 20261111 ZJH 靠左，余宽留空
    pLayout->addLayout(pClearRow);                                          // 20261111 ZJH 摆在说明下面
    // 20261111 ZJH 选了别的模式，「这次会替换哪层」那句跟着变
    for (QRadioButton* pRad : {m_pRadScale, m_pRadNPoint, m_pRadPlate}) connect(pRad, &QRadioButton::toggled, this, [this] { updateLayerInfo(); });
    updateLayerInfo();                                                      // 20261111 ZJH 先刷一次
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
        m_pScaleForm = pForm;                   // 20261111 ZJH P1：输入方式切换时按它藏 / 露行
        // 20261111 ZJH P1（用户 11-11「更新一个手动输入像素当量功能」）：比例标定两种输入方式——量已知长度（原来的做法，量出一个值、X = Y）/ 直接填像素当量（X、Y 分开）
        m_pScaleMethod = new QComboBox(pW);     // 20261111 ZJH 输入方式下拉
        m_pScaleMethod->setObjectName(QStringLiteral("calibScaleMethod"));   // 20261111 ZJH 对象名（用例按名找）
        m_pScaleMethod->addItem(tr("量已知长度"), 0);       // 20261111 ZJH 项数据 0 = 量长度（缺省，同原来）
        m_pScaleMethod->addItem(tr("直接填像素当量"), 1);   // 20261111 ZJH 项数据 1 = 手填 X / Y
        m_pScaleMethod->setToolTip(tr("量已知长度：在图上点一段已知长度的两端，量出一个比例（横竖相同）。"
                                      "直接填像素当量：已经知道每个像素是多少毫米（例如像元尺寸 ÷ 放大倍率），横向、纵向分开填"));   // 20261111 ZJH 悬停说明两种方式
        pForm->addRow(tr("输入方式"), m_pScaleMethod);      // 20261111 ZJH 第一行
        // 20261031 ZJH 已知长度：0.0001 到 100000 mm，4 位小数，缺省 10 mm
        m_pKnownMm = new QDoubleSpinBox(pW); m_pKnownMm->setRange(0.0001, 100000.0); m_pKnownMm->setDecimals(4); m_pKnownMm->setValue(10.0); m_pKnownMm->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 像素长度：0 到 1e7 px，2 位小数（点两点会自动填）
        m_pPixelLen = new QDoubleSpinBox(pW); m_pPixelLen->setRange(0.0, 1e7); m_pPixelLen->setDecimals(2); m_pPixelLen->setSuffix(QStringLiteral(" px"));
        m_pKnownMm->setObjectName(QStringLiteral("calibScaleKnown"));    // 20261111 ZJH 对象名（用例按名找）
        m_pPixelLen->setObjectName(QStringLiteral("calibScalePixel"));   // 20261111 ZJH 对象名（用例按名找）
        auto* pPick = new QPushButton(tr("在图上点两点"), pW);  // 20261031 ZJH 进入点选两点
        m_pScalePts = new QLabel(tr("还没点"), pW);          // 20261031 ZJH 回显点的两点与长度
        // 20261031 ZJH 点选目标 1 = 比例，从起点开始点
        connect(pPick, &QPushButton::clicked, this, [this] { m_nPickTarget = 1; m_nPickIndex = 0; m_pHint->setText(tr("在右图上点已知长度的起点")); });
        pForm->addRow(tr("已知长度"), m_pKnownMm);            // 20261031 ZJH 已知长度一行
        pForm->addRow(tr("像素长度"), m_pPixelLen);           // 20261031 ZJH 像素长度一行
        pForm->addRow(pPick, m_pScalePts);                // 20261031 ZJH 点选按钮与回显一行
        // 20261111 评审 m5：手敲 / 手改像素长度后，原来「点两点」的回显（含「已按内参去畸变」）作废——数不再是点出来的
        connect(m_pPixelLen, &QDoubleSpinBox::valueChanged, this, [this] { if (!m_bSettingPixelLen) m_pScalePts->setText(tr("还没点")); });
        // 20261111 ZJH 裁定 2：有内参层（且去得了畸变）时，手填的像素长度 / 像素当量按「去畸变后的像素」理解——在输入框旁说清（没有内参层不露）
        m_pUndistHintLen = new QLabel(tr("已有内参层：这里的像素长度按「去畸变后的像素」理解（在图上点两点会自动去畸变；手敲的数请用去畸变后的量）"), pW);
        m_pUndistHintLen->setObjectName(QStringLiteral("calibUndistHintLen"));   // 20261111 ZJH 对象名（用例按名找）
        m_pUndistHintLen->setWordWrap(true);
        pForm->addRow(QString(), m_pUndistHintLen);
        // 20261111 ZJH P1：直接填像素当量——X（横向、沿列）/ Y（纵向、沿行）两个框，都 > 0。范围 1e-6 ~ 1000 mm/px（1 nm/px 到 1 m/px，覆盖显微到大视场），
        // 8 位小数：像素当量常是 0.0001725 这种（3.45 µm ÷ 20 倍），6 位小数会丢掉第 4 位有效数字、读数偏 0.3%
        auto fnMakeEq = [pW](const char* szName) {
            auto* pSpin = new QDoubleSpinBox(pW);                      // 20261111 ZJH 一个像素当量框
            pSpin->setRange(0.000001, 1000.0);                         // 20261111 ZJH 下限 > 0：0 会让所有读数变成 0
            pSpin->setDecimals(8);                                     // 20261111 ZJH 8 位小数
            pSpin->setSingleStep(0.0001);                              // 20261111 ZJH 步长 0.1 µm/px
            pSpin->setValue(0.01);                                     // 20261111 ZJH 缺省 10 µm/px（只是个起点，现场要改）
            pSpin->setSuffix(QStringLiteral(" mm/px"));                // 20261111 ZJH 单位
            pSpin->setObjectName(QString::fromLatin1(szName));         // 20261111 ZJH 对象名（用例按名找）
            return pSpin;                                              // 20261111 ZJH 交回
        };
        m_pPixelEqX = fnMakeEq("calibPixelEqX");   // 20261111 ZJH X 方向（横向，沿列）
        m_pPixelEqY = fnMakeEq("calibPixelEqY");   // 20261111 ZJH Y 方向（纵向，沿行）
        m_pPixelEqX->setToolTip(tr("图像横向（沿列）每个像素对应多少毫米"));   // 20261111 ZJH 悬停说明
        m_pPixelEqY->setToolTip(tr("图像纵向（沿行）每个像素对应多少毫米"));   // 20261111 ZJH 悬停说明
        m_pPixelEqSame = new QCheckBox(tr("X、Y 相同（只填 X）"), pW);          // 20261111 ZJH 方便只填一个
        m_pPixelEqSame->setObjectName(QStringLiteral("calibPixelEqSame"));      // 20261111 ZJH 对象名（用例按名找）
        m_pPixelEqHint = new QLabel(pW);                                       // 20261111 ZJH 换成 µm/px 的回显，防单位看错
        m_pPixelEqHint->setObjectName(QStringLiteral("calibPixelEqHint"));      // 20261111 ZJH 对象名（用例按名找）
        pForm->addRow(tr("X 方向（横向，列）"), m_pPixelEqX);   // 20261111 ZJH X 一行
        pForm->addRow(tr("Y 方向（纵向，行）"), m_pPixelEqY);   // 20261111 ZJH Y 一行
        pForm->addRow(QString(), m_pPixelEqSame);               // 20261111 ZJH 相同勾选一行
        pForm->addRow(QString(), m_pPixelEqHint);               // 20261111 ZJH 回显一行
        m_pUndistHintEq = new QLabel(tr("已有内参层：这里的像素当量按「去畸变后的像素」理解（例如像元尺寸 ÷ 放大倍率，不含镜头畸变）"), pW);   // 20261111 ZJH 裁定 2
        m_pUndistHintEq->setObjectName(QStringLiteral("calibUndistHintEq"));   // 20261111 ZJH 对象名（用例按名找）
        m_pUndistHintEq->setWordWrap(true);
        pForm->addRow(QString(), m_pUndistHintEq);
        // 20261111 ZJH 回显与「X、Y 相同」联动：勾上时 Y 框灰着并跟着 X；每次变动都刷新回显
        auto fnSyncEq = [this] {
            const bool bSame = m_pPixelEqSame->isChecked();     // 20261111 ZJH 是否只填 X
            m_pPixelEqY->setEnabled(!bSame);                    // 20261111 ZJH 相同时 Y 灰着
            if (bSame && m_pPixelEqY->value() != m_pPixelEqX->value()) m_pPixelEqY->setValue(m_pPixelEqX->value());   // 20261111 ZJH 跟着 X（相等不写，免得递归发信号）
            // 20261111 ZJH 回显：µm/px，横竖各一个
            m_pPixelEqHint->setText(tr("= X %1 µm/px，Y %2 µm/px").arg(m_pPixelEqX->value() * 1000.0, 0, 'g', 6).arg(m_pPixelEqY->value() * 1000.0, 0, 'g', 6));
        };
        connect(m_pPixelEqX, &QDoubleSpinBox::valueChanged, this, fnSyncEq);   // 20261111 ZJH X 变了
        connect(m_pPixelEqY, &QDoubleSpinBox::valueChanged, this, fnSyncEq);   // 20261111 ZJH Y 变了
        connect(m_pPixelEqSame, &QCheckBox::toggled, this, fnSyncEq);          // 20261111 ZJH 勾选变了
        // 20261111 ZJH 输入方式切换：量长度露「已知长度 / 像素长度 / 点两点」，直接填露「X / Y / 相同 / 回显」；换了就作废旧的求解结果
        connect(m_pScaleMethod, &QComboBox::currentIndexChanged, this, [this] { updateScaleMethodRows(); m_bSolved = false; });
        fnSyncEq();                      // 20261111 ZJH 先刷一次回显
        updateScaleMethodRows();         // 20261111 ZJH 缺省方式（量长度）：藏起手填那几行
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
        // 20261107 ZJH 第一行「板型」：照手上的板选（项数据 = CalibBoardChoice，顺序即枚举顺序）
        m_pBoardType = new QComboBox(pW);   // 20261107 ZJH 板型下拉
        m_pBoardType->setObjectName(QStringLiteral("calibBoardType"));   // 20261107 ZJH 对象名（用例按名找）
        // 20261108 ZJH T3（用户 11-08 21:13 截了 AlignSim 的「图案」下拉，说「没有你说的标准版」）：前五项顺序与字照 AlignSim
        //（src/sim/CalibBoard.h BoardType 同序、界面字照 src/gui/CalibBoardPage.cpp），第一项棋盘格 = 新开向导的缺省（同 AlignSim 缺省）；
        // HALCON 官方标定板（买来的 MVTec 实物板 + 板描述文件）AlignSim 里没有，挪到最后。下拉一律按项数据找项、不按序号（标定文件里也不记序号）
        m_pBoardType->addItem(tr("棋盘格"), static_cast<int>(CalibBoardChoice::Chessboard));                         // 20261107 ZJH 棋盘格（AlignSim 缺省）
        m_pBoardType->addItem(tr("对称圆点"), static_cast<int>(CalibBoardChoice::CircleSymmetric));                  // 20261107 ZJH 对称圆点阵列
        m_pBoardType->addItem(tr("非对称圆点"), static_cast<int>(CalibBoardChoice::CircleAsymmetric));               // 20261107 ZJH 非对称圆点阵列
        m_pBoardType->addItem(tr("Halcon 风格圆点板"), static_cast<int>(CalibBoardChoice::HalconCircle));   // 20261107 ZJH T2 接上（AlignSim 的 Halcon 风格圆点板）
        // 20261107 ZJH T2：悬停说明怎么找的（先按 gen_caltab 参数用 HALCON 找，找不到再按圆点网格 + 定向三角）
        m_pBoardType->setItemData(m_pBoardType->count() - 1,
                                  tr("AlignSim 的 Halcon 风格圆点板（圆点阵列 + 外框 + 左上角定向三角）：先按 gen_caltab(列数, 行数, 圆心距, 直径比) 生成板描述用 HALCON 找，"
                                     "找不到（外框尺寸不同、反色等）再按圆点网格 + 定向三角找"),
                                  Qt::ToolTipRole);
        m_pBoardType->addItem(tr("DM 码棋盘格"), static_cast<int>(CalibBoardChoice::DmChessboard));                  // 20261107 ZJH 原「编码棋盘格」
        // 20261108 ZJH T3：原「HALCON 标准板（.descr / .cpd）」改名分清（两个名字都带 Halcon，现场分不清），挪到最后
        m_pBoardType->addItem(tr("HALCON 官方标定板（实物板 + .descr / .cpd）"), static_cast<int>(CalibBoardChoice::HalconPlate));
        m_pBoardType->setItemData(m_pBoardType->count() - 1,
                                  tr("买来的 MVTec 实物标定板（黑外框 + 定向三角 + 圆点，或六边形点阵），配它的板描述文件（.descr / .cpd）找。"
                                     "AlignSim 里没有这一种：AlignSim 画的「Halcon 风格圆点板」选上面那一项"),
                                  Qt::ToolTipRole);
        // 20261108 ZJH T3 悬停说明：AlignSim「内参标定板」页「图案」下拉里的名字 → 这里选哪一项（前五项同名同序）
        m_pBoardType->setToolTip(tr("照手上的板选。AlignSim「内参标定板」页「图案」选的是什么，这里就选同名的那一项："
                                    "棋盘格 → 棋盘格；对称圆点 → 对称圆点；非对称圆点 → 非对称圆点；Halcon 风格圆点板 → Halcon 风格圆点板；DM 码棋盘格 → DM 码棋盘格。"
                                    "最后一项「HALCON 官方标定板」是买来的 MVTec 实物板，AlignSim 里没有。"
                                    "选错了也不要紧：采一张没找到板时会认一下是哪种板，前面还没有找到板的图就直接改好"));
        pForm->addRow(tr("板型"), m_pBoardType);   // 20261107 ZJH 表单第一行
        auto* pDirRow = new QHBoxLayout;    // 20261031 ZJH 图集目录一行：路径框、选目录、张数
        m_pImageDir = new QLineEdit(pW); m_pImageDir->setReadOnly(true);  // 20261031 ZJH 路径框只读，只能经「选目录」填
        auto* pPickDir = new QPushButton(tr("选目录…"), pW);                 // 20261031 ZJH 弹出选目录框
        m_pImageCount = new QLabel(tr("0 张"), pW);                        // 20261031 ZJH 扫到几张图
        m_pImageCount->setObjectName(QStringLiteral("calibImageCount"));   // 20261107 ZJH 对象名（用例按名找）
        // 20261031 ZJH 路径框吃掉余宽，按钮与张数靠右
        pDirRow->addWidget(m_pImageDir, 1); pDirRow->addWidget(pPickDir); pDirRow->addWidget(m_pImageCount);
        // 20261031 ZJH 选目录：扫出图集，填路径并记下每张图的路径
        // 20261107 ZJH 改成并进板图列表（与采来的混用、按路径去重），扫与并都在 addImageDirectory 里
        connect(pPickDir, &QPushButton::clicked, this, [this] {
            // 20261107 ZJH 从哪起：选过目录从它起，没选过而本工位采过图从标定图文件夹起，都没有从 recipes 起
            QString strStart = m_pImageDir->text();
            if (strStart.isEmpty()) strStart = QFileInfo::exists(calibImageDir()) ? calibImageDir() : foundation::Paths::recipes();
            // 20261031 ZJH 弹系统选目录框
            const QString strDir = QFileDialog::getExistingDirectory(this, tr("选标定板图集目录"), strStart);
            if (strDir.isEmpty()) return;  // 20261031 ZJH 取消了就什么都不改
            QString strErr;  // 20261031 ZJH 扫不出图的原因
            if (!addImageDirectory(strDir, &strErr)) m_pHint->setText(strErr);  // 20261031 ZJH 扫不出来：提示原因
        });
        pForm->addRow(tr("多姿态板图"), pDirRow);  // 20261031 ZJH 图集目录这一行
        // 20261107 ZJH 从相机采一张：下拉选相机（一台时藏起）+ 按钮；宿主没交钩子时整行藏起（updateGrabRow）
        auto* pGrabRow = new QHBoxLayout;                  // 20261107 ZJH 采图一行
        m_pGrabCamera = new QComboBox(pW);                 // 20261107 ZJH 从哪台相机采
        m_pGrabCamera->setObjectName(QStringLiteral("calibGrabCamera"));   // 20261107 ZJH 对象名（用例按名找）
        m_pGrabCamera->setToolTip(tr("从哪台相机采（对位工位列出位置表里用到的相机）"));   // 20261107 ZJH 悬停说明候选从哪来
        m_pGrab = new QPushButton(tr("从相机采一张"), pW);   // 20261107 ZJH 抓一帧、存盘、当场找板
        m_pGrab->setObjectName(QStringLiteral("calibGrab"));   // 20261107 ZJH 对象名（用例按名找）
        connect(m_pGrab, &QPushButton::clicked, this, &CalibWizard::onGrabClicked);   // 20261107 ZJH 点了交宿主抓一帧
        pGrabRow->addWidget(m_pGrabCamera); pGrabRow->addWidget(m_pGrab); pGrabRow->addStretch(1);   // 20261107 ZJH 下拉、按钮靠左，余宽留空
        pForm->addRow(tr("从相机采"), pGrabRow);           // 20261107 ZJH 紧跟在「多姿态板图」下面
        m_pGrabRow = pGrabRow;                             // 20261107 ZJH 记下这一行（按有没有钩子藏）
        auto* pDescrRow = new QHBoxLayout;    // 20261031 ZJH 板描述文件一行（20261108 ZJH T3 改成下拉，占满整行）
        // 20261108 ZJH T3（用户 11-08 21:10「这个描述文件你怎么还在加载 halcon 文件夹下面的，应该是软件内置」）：原来是路径框 + 浏览、缺省填
        // ${HALCONROOT}/calib/caltab_100mm.descr——现场只装 HALCON 运行时多半没有那个目录。改成下拉：内置的 22 个逐个列出（项数据 = ${APPDIR}/calib/<名>），
        // 字 = 文件名（一句人话，从文件内容读），最后一项「其它文件…」才弹浏览；缺省 caltab_100mm（同原来）
        m_pDescr = new QComboBox(pW);
        for (const QString& strName : vision::calibBuiltinPlateNames()) {   // 20261108 ZJH 逐个内置板描述文件
            const QString strSummary = vision::calibPlateDescrSummary(vision::calibBuiltinPlateDir() + QLatin1Char('/') + strName);   // 20261108 ZJH 一句人话（读不出为空）
            // 20261108 ZJH 字：「caltab_100mm.descr（7×7 圆点、圆心距 12.5 mm、板 100×100 mm、黑点白底）」，读不出只写文件名
            m_pDescr->addItem(strSummary.isEmpty() ? strName : tr("%1（%2）").arg(strName, strSummary), vision::calibBuiltinPlateRef(strName));
        }
        m_pDescr->addItem(tr("其它文件…"), QString());   // 20261108 ZJH 最后一项：弹浏览（项数据空 = 不是一块板）
        m_pDescr->setCurrentIndex(m_pDescr->findData(vision::calibDefaultPlateRef()));   // 20261108 ZJH 缺省 caltab_100mm（同原来的缺省板）
        m_nDescrIndex = m_pDescr->currentIndex();          // 20261108 ZJH 记下（选「其它文件…」又取消时退回它）
        m_pDescr->setToolTip(tr("软件自带 HALCON 官方标定板的 22 个板描述文件（随软件装在程序目录的 calib 里，不用装 HALCON 安装目录）；"
                                "手上的板不在里面选「其它文件…」"));   // 20261108 ZJH 悬停说明
        // 20261108 ZJH 选了「其它文件…」：弹浏览，选了就加一项选上，取消退回原来那项（activated 只在人点选时发，程序设下标不弹框）
        connect(m_pDescr, &QComboBox::activated, this, [this](int nIdx) {
            if (nIdx != m_pDescr->count() - 1) { m_nDescrIndex = nIdx; return; }   // 20261108 ZJH 选的是一块板：记下
            // 20261031 ZJH 弹系统选文件框，过滤器先列 descr 与 cpd 两种板描述文件，也可切到所有文件（20261108 ZJH 从内置目录起）
            const QString strFile = QFileDialog::getOpenFileName(this, tr("选板描述文件"), vision::calibBuiltinPlateDir(), tr("标定板 (*.descr *.cpd);;所有文件 (*)"));
            if (strFile.isEmpty()) { m_pDescr->setCurrentIndex(m_nDescrIndex); return; }   // 20261031 ZJH 取消：退回原来那项
            selectPlateRef(strFile);   // 20261108 ZJH 选了：内置的选内置那项，别的加一项选上
        });
        pDescrRow->addWidget(m_pDescr, 1);   // 20261108 ZJH 下拉吃掉整行
        pForm->addRow(tr("板描述文件"), pDescrRow);                   // 20261031 ZJH 板描述文件这一行
        m_pDescrRow = pDescrRow;  // 20260929 ZJH 编码棋盘格不要板描述文件，这一行要能藏
        // 20261107 ZJH 列数 / 行数（棋盘格与圆点板；字照 AlignSim「列数 / 行数」，缺省对上 AlignSim 缺省 10 × 7）
        m_pCols = new QSpinBox(pW); m_pCols->setRange(3, 200); m_pCols->setValue(10);   // 20261107 ZJH 列数：3 起（内部方格 / 排格要 3 起）
        m_pCols->setObjectName(QStringLiteral("calibCols"));                           // 20261107 ZJH 对象名（用例按名找）
        m_pCols->setToolTip(tr("每行几个：棋盘格填方格数，圆点填每行圆数（与 AlignSim「列数」相同）"));   // 20261107 ZJH 悬停说明
        pForm->addRow(tr("列数"), m_pCols);                                            // 20261107 ZJH 列数一行
        m_pRows = new QSpinBox(pW); m_pRows->setRange(3, 200); m_pRows->setValue(7);   // 20261107 ZJH 行数
        m_pRows->setObjectName(QStringLiteral("calibRows"));                           // 20261107 ZJH 对象名（用例按名找）
        m_pRows->setToolTip(tr("几行：棋盘格填方格行数，圆点填圆的行数（与 AlignSim「行数」相同）"));     // 20261107 ZJH 悬停说明
        pForm->addRow(tr("行数"), m_pRows);                                            // 20261107 ZJH 行数一行
        // 20260929 ZJH 编码棋盘格的格距：码里的数字是「格」，乘格距才是毫米
        // 20261107 ZJH 棋盘格 / 圆点板共用这一格（标签按板型换「格距」/「圆心距」，悬停说明也换，见 updateBoardRows）
        m_pCellPitch = new QDoubleSpinBox(pW); m_pCellPitch->setRange(0.001, 1000.0); m_pCellPitch->setDecimals(4); m_pCellPitch->setValue(1.0); m_pCellPitch->setSuffix(QStringLiteral(" mm"));
        // 20261031 ZJH 悬停说明格距怎么填
        m_pCellPitch->setToolTip(tr("相邻两个角点的间距，看板上印的标称（BH-CF240 是 1 mm）"));
        pForm->addRow(tr("格距"), m_pCellPitch);  // 20261031 ZJH 格距这一行
        // 20261107 ZJH 直径比（圆点板）：只作检测参考，求解按图上实测的圆大小算（圆心透视校正用实测的）
        m_pCircleRatio = new QDoubleSpinBox(pW); m_pCircleRatio->setRange(0.1, 0.9); m_pCircleRatio->setDecimals(2); m_pCircleRatio->setSingleStep(0.05); m_pCircleRatio->setValue(0.5);
        m_pCircleRatio->setObjectName(QStringLiteral("calibCircleRatio"));   // 20261107 ZJH 对象名（用例按名找）
        m_pCircleRatio->setToolTip(tr("圆直径 / 格距（AlignSim「直径比」）：只作检测参考，求解按图上实测的圆大小算"));   // 20261107 ZJH 悬停说明
        pForm->addRow(tr("直径比"), m_pCircleRatio);   // 20261107 ZJH 直径比一行
        // 20261107 ZJH 反色（棋盘格与圆点板）
        m_pInvert = new QCheckBox(tr("反色（白点黑底 / 左上角是白格）"), pW);
        m_pInvert->setObjectName(QStringLiteral("calibInvert"));   // 20261107 ZJH 对象名（用例按名找）
        m_pInvert->setToolTip(tr("AlignSim「反色」勾了就勾：圆点板按它分黑白，棋盘格按它认左上角方格"));   // 20261107 ZJH 悬停说明
        pForm->addRow(QString(), m_pInvert);   // 20261107 ZJH 反色一行（勾选框自带字）
        // 20261107 ZJH 方向说明：对称板转 180° 与自己重合，原点怎么定写在页上（updateBoardRows 按板型写字）
        m_pBoardNote = new QLabel(pW);
        m_pBoardNote->setObjectName(QStringLiteral("calibBoardNote"));   // 20261107 ZJH 对象名（用例按名找）
        m_pBoardNote->setWordWrap(true);                                 // 20261107 ZJH 长句折行
        pForm->addRow(tr("方向"), m_pBoardNote);                         // 20261107 ZJH 方向一行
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
        // 20261107 ZJH 对象名（用例按名找）
        m_pDescr->setObjectName(QStringLiteral("calibDescr"));            // 20261107 ZJH 板描述文件框
        m_pCellPitch->setObjectName(QStringLiteral("calibCellPitch"));    // 20261107 ZJH 格距框
        m_pCamType->setObjectName(QStringLiteral("calibCamType"));        // 20261107 ZJH 镜头型号下拉
        m_pFocus->setObjectName(QStringLiteral("calibFocus"));            // 20261107 ZJH 焦距框
        m_pPixelUm->setObjectName(QStringLiteral("calibPixelUm"));        // 20261107 ZJH 像元尺寸框
        m_pRefPose->setObjectName(QStringLiteral("calibRefPose"));        // 20261107 ZJH 哪一张当工件平面
        // 20261107 ZJH 找板参数一变，缩略图的标记跟着变（按旧参数找的算「未检」，改回去标记回来）——改了就生效，不要「重找」按钮
        connect(m_pDescr, &QComboBox::currentIndexChanged, this, [this] { refreshShotList(); });         // 20261107 ZJH 换板描述文件（20261108 ZJH T3 改成下拉）
        connect(m_pCellPitch, &QDoubleSpinBox::valueChanged, this, [this] { refreshShotList(); });       // 20261107 ZJH 改格距
        connect(m_pCamType, &QComboBox::currentIndexChanged, this, [this] { refreshShotList(); });       // 20261107 ZJH 换镜头型号
        connect(m_pFocus, &QDoubleSpinBox::valueChanged, this, [this] { refreshShotList(); });           // 20261107 ZJH 改焦距
        connect(m_pMagnification, &QDoubleSpinBox::valueChanged, this, [this] { refreshShotList(); });   // 20261107 ZJH 改放大倍率
        connect(m_pPixelUm, &QDoubleSpinBox::valueChanged, this, [this] { refreshShotList(); });         // 20261107 ZJH 改像元尺寸
        // 20261107 ZJH 换板型：表单行跟着露 / 藏，缩略图标记按新口径（换回原板型标记回来）
        connect(m_pBoardType, &QComboBox::currentIndexChanged, this, [this] { updateBoardRows(); refreshShotList(); });
        connect(m_pCols, &QSpinBox::valueChanged, this, [this] { refreshShotList(); });                 // 20261107 ZJH 改列数
        connect(m_pRows, &QSpinBox::valueChanged, this, [this] { refreshShotList(); });                 // 20261107 ZJH 改行数
        connect(m_pCircleRatio, &QDoubleSpinBox::valueChanged, this, [this] { refreshShotList(); });    // 20261107 ZJH 改直径比
        connect(m_pInvert, &QCheckBox::toggled, this, [this] { refreshShotList(); });                   // 20261107 ZJH 改反色
        updateBoardRows();   // 20261107 ZJH 缺省板型先按它露行（20261108 ZJH T3 缺省改成棋盘格，同 AlignSim）
    }
    pLayout->addWidget(m_pInputStack, 1);             // 20261031 ZJH 叠放吃掉整页高度
    return pPage;  // 20261031 ZJH 交回输入页
}

// ============================================================================ ③ 计算
QWidget* CalibWizard::buildSolvePage() {
    auto* pPage = new QWidget(this);  // 20261031 ZJH 计算页本体
    auto* pLayout = new QVBoxLayout(pPage);  // 20261031 ZJH 自上而下：按钮、结果
    auto* pRun = new QPushButton(tr("开始计算"), pPage);  // 20261031 ZJH 开始计算按钮
    pRun->setObjectName(QStringLiteral("calibSolve"));    // 20261107 ZJH 对象名（用例按名找）
    connect(pRun, &QPushButton::clicked, this, &CalibWizard::runSolve);  // 20261031 ZJH 点了就求解
    pLayout->addWidget(pRun);                // 20261031 ZJH 按钮摆最上面
    m_pSolveText = new QPlainTextEdit(pPage);         // 20261031 ZJH 求解结果文本区
    m_pSolveText->setReadOnly(true);                  // 20261031 ZJH 只读，只给人看
    m_pSolveText->setObjectName(QStringLiteral("calibSolveText"));   // 20261107 ZJH 对象名（用例按名找）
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
        // 20261107 ZJH 几种板（HALCON 标准板 / DM 码棋盘格 / 无码规则板）都翻到下标 2 那张，其余按枚举值对页
        m_pInputStack->setCurrentIndex(isBoardMode() ? static_cast<int>(CalibWizardMode::Plate) : static_cast<int>(m));
        // 20260929 ZJH 标定板要板描述文件、编码棋盘格要格距，各藏对方那一行（Qt 6.4 起 QFormLayout 能整行藏）
        updateBoardRows();   // 20261107 ZJH 按板型露 / 藏（板描述文件、列数 / 行数、格距、直径比、反色、方向）
    }
    // 20261031 ZJH 进保存页：写明会写到哪、写进方案哪里，并附上求解摘要
    if (nStep == 4) {
        // 20261031 ZJH 说明文字：文件名、工位名与摘要各占一个占位
        m_pSaveText->setText(tr("将写入 recipes/%1，并写进方案里工位「%2」的标定字段。\n保存后重装工位使之生效（标定不是热更新对象）。\n\n%3")
                                 .arg(savedTarget(), m_strStation, m_outcome.lstSummary.join(QLatin1Char('\n'))));
    }
    m_pSteps->setCurrentIndex(nStep);  // 20261031 ZJH 翻到这一步
    // 20261031 ZJH 标题「第 n 步 / 5：步名」，步名按当时界面语言翻译
    m_pStepTitle->setText(tr("第 %1 步 / %2：%3").arg(nStep + 1).arg(kSteps).arg(tr(kStepTitles[nStep])));
    m_pPrev->setEnabled(nStep > 0);    // 20261031 ZJH 第 ① 步没有上一步
    m_pNext->setText(nStep == kSteps - 1 ? tr("保存并应用") : tr("下一步"));  // 20261031 ZJH 最后一步按钮变「保存并应用」
    // 20261107 ZJH 两种板的输入页：缩略图标记按当前模式重排、右侧换回选中的那张板图；别的页：缩略图条藏起、右侧换回工位底图
    const bool bBoardInput = (nStep == 1 && isBoardMode());
    if (bBoardInput) {
        refreshShotList();   // 20261107 ZJH 标记跟当前模式与参数（换过模式的按新口径算未检）
        // 20261107 ZJH 有板图：右侧显示选中的那张（没选中显示最后一张）
        if (!m_vecShots.isEmpty()) showShot(m_pShotList->currentRow() >= 0 ? m_pShotList->currentRow() : static_cast<int>(m_vecShots.size()) - 1);
    } else {
        updateShotStrip();   // 20261107 ZJH 藏缩略图条、换回工位底图
    }
    // 20261107 ZJH 两种板的输入页：没图时说怎么采，有图时说还差几张（够了不说）
    if (bBoardInput) {
        m_pHint->setText(m_vecShots.isEmpty() ? tr("板每换一个姿态采一张（或「选目录…」），找到板的至少要 3 张") : shotsShortfall());
        return;   // 20261107 ZJH 板图输入不用点像素，下面那句不适用
    }
    // 20261031 ZJH 输入页且工位没有画面：提示像素只能手填，其余清空提示
    m_pHint->setText(nStep == 1 && !(m_pFrame && m_pFrame->hoImage.IsInitialized())
                         ? tr("这个工位现在没有画面，像素点只能手填（先让工位出一帧再开向导可在图上点）")
                         : (nStep == 1 ? m_strBaseNote : QString()));   // 20261111 ZJH 评审 I4：底图不是这台相机的图时，点选的这一步再提醒一遍
}

// 20261111 ZJH 评审 I4：宿主告知底图不是正在标的这台相机的图（来源不明 / 这一轮没有它的图）——在第 ① 步与点选的那一步明说，不拦
void CalibWizard::setBaseFrameNote(const QString& strNote) {
    m_strBaseNote = strNote;   // 20261111 ZJH 记下
    updateLayerInfo();         // 20261111 ZJH 第 ① 步跟上
}

// 20261111 ZJH P4：这次标哪台相机、存哪个文件
void CalibWizard::setCameraTarget(const QString& strCamera, const QString& strSaveRel) {
    m_strCamera = strCamera;       // 20261111 ZJH 相机名
    m_strSaveRel = strSaveRel;     // 20261111 ZJH 存到哪个文件
    if (!m_strCamera.isEmpty()) setWindowTitle(tr("标定向导 · %1 · 相机 %2").arg(m_strStation, m_strCamera));   // 20261111 ZJH 标题带上相机
    selectGrabCamera();            // 20261111 ZJH 从相机采图缺省选这台
    updateLayerInfo();             // 20261111 ZJH 第 ① 步写明在标哪台相机
}

// 20261111 ZJH P4：保存 / 清除 / 复制要写的文件
QString CalibWizard::savedTarget() const { return m_strSaveRel.isEmpty() ? calibFileFor(m_strStation) : m_strSaveRel; }

// 20261111 ZJH P4：从相机采图的下拉缺省选这台相机
void CalibWizard::selectGrabCamera() {
    if (!m_pGrabCamera || m_strCamera.isEmpty()) return;   // 20261111 ZJH 没建 / 没指定
    for (int i = 0; i < m_grabHooks.vecSources.size(); ++i) {   // 20261111 ZJH 候选与下拉同序
        if (m_grabHooks.vecSources.at(i).strCamera == m_strCamera) { m_pGrabCamera->setCurrentIndex(i); return; }
    }
}

// 20261111 ZJH P4：可复制的相机
void CalibWizard::setCopySources(const QVector<CopySource>& vecSources) {
    m_vecCopySources = vecSources;   // 20261111 ZJH 记下
    updateLayerInfo();               // 20261111 ZJH 露 / 藏按钮
}

// 20261111 ZJH P4：点了「从其它相机复制标定…」：选相机 → 确认（缺省「否」）→ 复制
void CalibWizard::onCopyClicked() {
    if (m_vecCopySources.isEmpty()) return;   // 20261111 ZJH 没有可复制的
    QStringList lstNames;                     // 20261111 ZJH 候选相机名
    for (const CopySource& s : m_vecCopySources) lstNames << s.strCamera;
    bool bOk = false;                         // 20261111 ZJH 选了没有
    const QString strSrc = QInputDialog::getItem(this, tr("从其它相机复制标定"), tr("复制哪台相机的标定（内参层 + 映射层整份）："), lstNames, 0, false, &bOk);
    if (!bOk || strSrc.isEmpty()) return;     // 20261111 ZJH 取消
    const QMessageBox::StandardButton eBtn = QMessageBox::question(this, tr("复制标定"),
        tr("把相机「%1」的标定整份复制给这一路（相机「%2」）？\n这一路原来的标定会被替换；复制来的标定会标明「复制自 %1」，不是这台相机真标的结果。\n复制后直接保存并关闭向导，运行画面可以撤销（Ctrl+Z）恢复。")
            .arg(strSrc, m_strCamera.isEmpty() ? tr("本路") : m_strCamera),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);   // 20261111 ZJH 缺省「否」，Esc 也是「否」
    if (eBtn != QMessageBox::Yes) return;     // 20261111 ZJH 没确认
    QString strErr;                           // 20261111 ZJH 失败原因
    if (!copyFrom(strSrc, &strErr)) m_pHint->setText(tr("复制失败：%1").arg(strErr));   // 20261111 ZJH 失败：提示行说原因，不关对话框
}

// 20261111 ZJH P4：把某台相机的标定整份复制成这一路的并保存、关闭
bool CalibWizard::copyFrom(const QString& strSourceCamera, QString* pErr) {
    QString strFile;                          // 20261111 ZJH 源相机的标定文件
    for (const CopySource& s : m_vecCopySources) if (s.strCamera == strSourceCamera) strFile = s.strFile;
    if (strFile.isEmpty()) { if (pErr) *pErr = tr("相机「%1」没有可复制的标定").arg(strSourceCamera); return false; }
    if (strSourceCamera == m_strCamera) { if (pErr) *pErr = tr("不能从自己复制"); return false; }
    vision::CalibTable tblSrc;                // 20261111 ZJH 源标定
    if (!tblSrc.load(strFile, pErr)) return false;   // 20261111 ZJH 读不了：原因已写好
    if (!tblSrc.hasIntrinsics() && !tblSrc.hasMapping()) { if (pErr) *pErr = tr("相机「%1」的标定是空的").arg(strSourceCamera); return false; }
    tblSrc.setCopiedFrom(strSourceCamera, vision::CalibTable::isoNow());   // 20261111 ZJH 标明来源与时刻
    const QString strRel = savedTarget();     // 20261111 ZJH 这一路的标定文件
    if (!tblSrc.save(strRel, pErr)) return false;     // 20261111 ZJH 写盘失败：原因已写好
    m_strSavedPath = strRel;                  // 20261111 ZJH 记下相对路径，宿主读去写进方案
    m_strCopiedFrom = strSourceCamera;        // 20261111 ZJH 宿主据此记审计
    QZ_LOGI("CalibWizard", QStringLiteral("工位 %1 相机「%2」标定复制自相机「%3」：%4").arg(m_strStation, m_strCamera, strSourceCamera, strRel));   // i18n: skip
    accept();                                 // 20261111 ZJH 以接受关闭，宿主写方案、重装、登记撤销
    return true;
}

// 20261111 ZJH P2：刷新第 ① 步的已有层说明与清除按钮
void CalibWizard::updateLayerInfo() {
    if (!m_pLayerInfo) return;   // 20261111 ZJH 构造途中（还没建）：不做
    QStringList lstText;         // 20261111 ZJH 说明的几段
    if (!m_strBaseNote.isEmpty()) lstText << m_strBaseNote;   // 20261111 ZJH 评审 I4：底图不是这台相机的图——排在最前
    if (!m_strCamera.isEmpty()) lstText << tr("正在标定：相机「%1」（每台相机各自一份标定）").arg(m_strCamera);   // 20261111 ZJH P4：这一份是哪台相机的
    if (!m_strExistingErr.isEmpty()) {   // 20261111 ZJH 评审 I3：已有文件读不出——明说，不当成「新建」
        lstText << tr("已有标定文件读不出：%1。在这里保存会覆盖它（原文件内容会丢失；运行画面可撤销）").arg(m_strExistingErr);
    } else {
        if (m_tableBase.hasIntrinsics() || m_tableBase.hasMapping()) {   // 20261111 ZJH 有已有标定：先列层
            lstText << tr("这个工位已有标定：%1").arg(m_strExisting);   // 20261111 ZJH 文件名
            for (const QString& strLine : calibLayerLines(m_tableBase)) lstText << QStringLiteral("  ") + strLine;   // 20261111 ZJH 每层一行（缩进两格）
            if (!m_tableBase.copiedFromCamera().isEmpty()) lstText << QStringLiteral("  ") + m_tableBase.statusNote();   // 20261111 ZJH P4：复制来的标明来源
        }
        lstText << calibPlanText(m_tableBase, mode());   // 20261111 ZJH 这次选的模式会替换哪层、保留哪层
    }
    m_pLayerInfo->setText(lstText.join(QLatin1Char('\n')));   // 20261111 ZJH 一并显示
    m_pClearIntr->setEnabled(m_strExistingErr.isEmpty() && m_tableBase.hasIntrinsics());   // 20261111 ZJH 没有这一层就没得清；读不出的文件不清
    m_pClearMap->setEnabled(m_strExistingErr.isEmpty() && m_tableBase.hasMapping());       // 20261111 ZJH 同上
    if (m_pCopyFrom) m_pCopyFrom->setVisible(!m_vecCopySources.isEmpty());   // 20261111 ZJH P4：有别的相机已标定才露复制
}

// 20261111 ZJH P2：点了「清除某一层」：先弹确认（缺省「否」），确认了才清并关掉向导
void CalibWizard::onClearLayerClicked(vision::CalibLayer eLayer) {
    const bool bIntr = (eLayer == vision::CalibLayer::Intrinsics);   // 20261111 ZJH 清的是不是内参层
    // 20261111 ZJH 说清清了会怎样：内参层——几何校正与去畸变都没了、基于它去畸变后做的映射也不可用；映射层——像素转物理没有换算了
    const QString strText = bIntr
        ? tr("清除内参层？\n几何校正与去畸变都用不了；若映射层是按它去畸变后做的，映射也会跟着不可用（要重做）。\n清除后会直接保存并关闭向导，运行画面可以撤销（Ctrl+Z）恢复。")
        : tr("清除映射层？\n像素转物理没有换算了（若还有内参层，退回只用内参层）。\n清除后会直接保存并关闭向导，运行画面可以撤销（Ctrl+Z）恢复。");
    const QMessageBox::StandardButton eBtn = QMessageBox::question(this, bIntr ? tr("清除内参层") : tr("清除映射层"), strText,
                                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);   // 20261111 ZJH 缺省「否」，Esc 也是「否」
    if (eBtn != QMessageBox::Yes) return;   // 20261111 ZJH 没确认：什么都不做
    QString strErr;   // 20261111 ZJH 写盘失败的原因
    if (!clearLayer(eLayer, &strErr)) m_pHint->setText(tr("清除失败：%1").arg(strErr));   // 20261111 ZJH 失败：提示行说原因，不关对话框
}

// 20261111 ZJH P2：把去掉某一层的标定写成工位的标定文件并关闭（宿主据此写方案、重装、登记撤销）
bool CalibWizard::clearLayer(vision::CalibLayer eLayer, QString* pErr) {
    vision::CalibTable tblNew = m_tableBase;   // 20261111 ZJH 从已有标定出发
    if (eLayer == vision::CalibLayer::Intrinsics) tblNew.clearIntrinsics();   // 20261111 ZJH 去掉内参层
    else tblNew.clearMapping();                                              // 20261111 ZJH 去掉映射层
    const QString strRel = savedTarget();   // 20261111 ZJH 标定文件的相对路径（P4：这台相机那一份）
    if (!tblNew.save(strRel, pErr)) return false;        // 20261111 ZJH 写盘失败：原因已写好
    // 20261111 ZJH 评审 m3：清掉最后一层 = 这一路没有标定了——文件照写（撤销要靠字节变化登记），但不再把工位指到一份空标定上：交回空路径，宿主清掉方案里的引用
    m_strSavedPath = (tblNew.hasIntrinsics() || tblNew.hasMapping()) ? strRel : QString();   // 20261111 ZJH 记下相对路径，宿主读去写进方案（空 = 清引用）
    // 20261111 ZJH 记一行日志：工位、文件与清了哪一层
    QZ_LOGI("CalibWizard", QStringLiteral("工位 %1 标定已清除一层并保存：%2（%3）").arg(m_strStation, strRel, eLayer == vision::CalibLayer::Intrinsics ? QStringLiteral("内参层") : QStringLiteral("映射层")));   // i18n: skip
    accept();   // 20261111 ZJH 以接受关闭，宿主据此写方案并重装工位、登记撤销
    return true;
}

// 20261111 ZJH P1：按输入方式藏 / 露比例页的行——量已知长度：已知长度、像素长度、点两点；直接填：X、Y、相同勾选、回显
void CalibWizard::updateScaleMethodRows() {
    const bool bDirect = (m_pScaleMethod->currentData().toInt() == 1);   // 20261111 ZJH 是不是直接填
    m_pScaleForm->setRowVisible(m_pKnownMm, !bDirect);    // 20261111 ZJH 已知长度：量长度才用
    m_pScaleForm->setRowVisible(m_pPixelLen, !bDirect);   // 20261111 ZJH 像素长度：量长度才用
    m_pScaleForm->setRowVisible(m_pScalePts, !bDirect);   // 20261111 ZJH 「在图上点两点」与回显那一行：量长度才用
    m_pScaleForm->setRowVisible(m_pPixelEqX, bDirect);    // 20261111 ZJH X：直接填才用
    m_pScaleForm->setRowVisible(m_pPixelEqY, bDirect);    // 20261111 ZJH Y：直接填才用
    m_pScaleForm->setRowVisible(m_pPixelEqSame, bDirect); // 20261111 ZJH 相同勾选：直接填才用
    m_pScaleForm->setRowVisible(m_pPixelEqHint, bDirect); // 20261111 ZJH µm/px 回显：直接填才用
    const bool bUndist = m_tableBase.canUndistort();      // 20261111 ZJH 裁定 2：有内参层且去得了畸变才露说明
    if (m_pUndistHintLen) m_pScaleForm->setRowVisible(m_pUndistHintLen, !bDirect && bUndist);
    if (m_pUndistHintEq) m_pScaleForm->setRowVisible(m_pUndistHintEq, bDirect && bUndist);
}

// 20261031 ZJH 按当前模式从输入页收集输入，不合法时写原因交回假
bool CalibWizard::collectInput(QString* pErr) {
    m_input.mode = mode();  // 20261031 ZJH 记下当前模式
    // 20261031 ZJH 按模式收不同的一组字段
    switch (m_input.mode) {
    case CalibWizardMode::Scale:  // 20261031 ZJH 比例模式
        // 20261111 ZJH P1：直接填像素当量——X、Y 取两个框（勾了「X、Y 相同」Y 取 X）；框的范围下限 > 0，求解器还会再校验一遍
        m_input.bScaleDirect = (m_pScaleMethod->currentData().toInt() == 1);
        if (m_input.bScaleDirect) {
            m_input.dPixelEqXMm = m_pPixelEqX->value();                                                  // 20261111 ZJH X 方向
            m_input.dPixelEqYMm = m_pPixelEqSame->isChecked() ? m_pPixelEqX->value() : m_pPixelEqY->value();   // 20261111 ZJH Y 方向（相同时取 X）
            break;   // 20261111 ZJH 直接填不看已知长度 / 像素长度
        }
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
    case CalibWizardMode::CodedBoard:    // 20261031 ZJH 编码棋盘格：同下
    case CalibWizardMode::GridBoard: {   // 20261107 ZJH 无码规则板：几种板共用这一组输入；各自专用的那一项都收，求解时各取所需
        fillBoardInput(&m_input);        // 20261107 ZJH 板描述 / 格距 / 板厚 / 工件高 / 镜头起始参数（与单张找板同一组，抽成一处）
        m_input.nRefPose = m_pRefPose->value() - 1;                // 20261031 ZJH 界面从 1 数，求解用下标，减 1
        m_input.dOriginDxMm = m_pOriginDx->value();                // 20261031 ZJH 原点 X 平移
        m_input.dOriginDyMm = m_pOriginDy->value();                // 20261031 ZJH 原点 Y 平移
        syncImagePaths();                // 20261107 ZJH 板图列表（采来的 + 选目录来的）→ 求解用的路径
        // 20261107 ZJH 无码规则板：规格（行列数、格距、直径比）当场查，别等到求解才说
        if (m_input.mode == CalibWizardMode::GridBoard) {
            const QString strSpec = vision::calibGridBoardSpecProblem(m_input.gridBoard);   // 20261107 ZJH 规格问题
            if (!strSpec.isEmpty()) { if (pErr) *pErr = strSpec; return false; }           // 20261107 ZJH 拦下
        }
        // 20261031 ZJH 图少于 3 张：不够求解下限
        if (m_input.lstImagePaths.size() < 3) { if (pErr) *pErr = tr("标定板至少要 3 张图（现在 %1 张）").arg(m_input.lstImagePaths.size()); return false; }
        // 20261107 ZJH 能用的（找到板的 + 还没找过的）不够 3 张：说还差几张（已知没找到板的不算）
        const QString strShort = shotsShortfall();
        if (!strShort.isEmpty()) { if (pErr) *pErr = strShort; return false; }
        // 20261031 ZJH 参考姿态超出图的张数
        if (m_input.nRefPose >= m_input.lstImagePaths.size()) { if (pErr) *pErr = tr("「哪一张当工件平面」超出了图的张数"); return false; }
        // 20261107 ZJH 当工件平面的那张已知没找到板：求解必失败，当场说
        if (m_input.nRefPose >= 0 && shotState(m_vecShots.at(m_input.nRefPose)) == 2) {
            if (pErr) *pErr = tr("第 %1 张没找到板，当不了工件平面：「哪一张当工件平面」换一张").arg(m_input.nRefPose + 1);
            return false;   // 20261107 ZJH 拦下
        }
        break;
    }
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
    double dLen = pixelDistance(m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1]);  // 20261031 ZJH 两点之间的像素距离
    // 20261111 ZJH P3（两层共存）：量比例的两点，工位已有内参层（且去得了畸变）时，新比例会建立在「去畸变后的像素」上，
    // 所以这段像素长度也要按去畸变后的两点量（画面边缘的畸变让原始像素距离偏大 / 偏小）；校验（目标 3）走合成映射，不用改
    bool bUndistorted = false;   // 20261111 ZJH 这次量长度有没有按内参去过畸变
    if (m_nPickTarget == 1 && m_tableBase.canUndistort()) {
        double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;   // 20261111 ZJH 两点去畸变后的行列
        if (m_tableBase.undistortPixel(m_dPick[0][0], m_dPick[0][1], &dRow1, &dCol1) && m_tableBase.undistortPixel(m_dPick[1][0], m_dPick[1][1], &dRow2, &dCol2)) {
            dLen = pixelDistance(dRow1, dCol1, dRow2, dCol2);   // 20261111 ZJH 换成去畸变后的距离
            bUndistorted = true;                                  // 20261111 ZJH 回显里注明
        }
    }
    // 20261031 ZJH 回显文字：两点坐标与长度
    QString strPts = QStringLiteral("A(%1, %2) B(%3, %4) = %5 px")
                         .arg(m_dPick[0][0], 0, 'f', 1).arg(m_dPick[0][1], 0, 'f', 1).arg(m_dPick[1][0], 0, 'f', 1).arg(m_dPick[1][1], 0, 'f', 1).arg(dLen, 0, 'f', 2);
    if (bUndistorted) strPts += tr("（已按内参去畸变）");   // 20261111 ZJH 注明这个像素长度是去畸变后的
    if (m_nPickTarget == 1) { m_bSettingPixelLen = true; m_pPixelLen->setValue(dLen); m_bSettingPixelLen = false; m_pScalePts->setText(strPts); }          // 20261031 ZJH 比例：像素长度填进数值框并回显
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
    m_table = m_tableBase;                            // 20261111 ZJH P2：从已有标定出发求解——只换这次做的那一层，另一层原样保留（求解失败时 m_table 也不变）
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
    // 20261107 ZJH 无码规则板同样走自定义标定物（不走 find_calib_object）：说清楚
    if (m_input.mode == CalibWizardMode::GridBoard) { m_pVerifyText->appendPlainText(tr("棋盘格 / 圆点阵列暂不支持留出法：请用下面的实物校验")); return; }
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
    // 20261111 ZJH 评审 I4：板模式校的是**刚解出的内参层**（m_table 里可能还留着旧映射——基于原始像素会校成旧比例，基于去畸变像素又会因内参已换而报「没有标定」）；
    // 比例 / 九点校的是合成后的运行时标定（m_table，映射叠用内参）。结果后补一句运行时实际按什么算
    vision::CalibTable tblFocus;   // 20261111 ZJH 板模式只含内参层的校验用表
    const bool bBoardNow = isBoardMode();   // 20261111 ZJH 当前是不是板模式
    if (bBoardNow) tblFocus.replaceLayerFrom(vision::CalibLayer::Intrinsics, m_table, nullptr);
    const vision::CalibTable& tblVerify = bBoardNow ? tblFocus : m_table;   // 20261111 ZJH 校验用的表
    const vision::CalibLengthCheck c = vision::CalibSolver::verifyKnownLength(tblVerify, m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1], m_pNominalMm->value());
    if (!c.bOk) { m_pVerifyText->appendPlainText(tr("实物校验失败：%1").arg(c.strError)); return; }  // 20261031 ZJH 校验失败：报原因
    m_pVerifyText->appendPlainText(tr("实物校验：标称 %1 mm，实测 %2 mm，偏差 %3 mm（%4%）")                 // 20261031 ZJH 写出标称、实测、偏差与相对偏差
                                       .arg(QString::number(c.dNominalMm, 'g', 6), QString::number(c.dMeasuredMm, 'g', 6),
                                            QString::number(c.dDeviationMm, 'g', 4), QString::number(c.dRelative * 100.0, 'g', 3)));
    // 20261111 ZJH 评审 I4：板模式时说明运行时实际按什么算（已有映射层：校验的是这次的内参层，运行时还要叠映射）
    if (bBoardNow && m_table.hasMapping()) {
        const QString strRun = m_table.statusNote().isEmpty() ? m_table.layerNote() : m_table.statusNote();
        m_pVerifyText->appendPlainText(tr("  以上校验的是这次解出的内参层；运行时实际按：%1").arg(strRun.isEmpty() ? tr("内参层 + 映射层") : strRun));
    }
}

// 20261031 ZJH 第 ⑤ 步：写标定文件，记下相对路径并关掉对话框
void CalibWizard::doSave() {
    if (!m_bSolved) { m_pHint->setText(tr("还没算出标定，回第 ③ 步")); return; }  // 20261031 ZJH 没算出标定不让保存
    // 20261111 ZJH 评审 I3：已有文件读不出时，保存会覆盖它——先问一句（缺省「否」）
    if (!m_strExistingErr.isEmpty()) {
        const QMessageBox::StandardButton eAsk = QMessageBox::question(this, tr("覆盖读不出的标定文件？"),
            tr("这个工位已有的标定文件读不出（%1）。\n继续保存会把它覆盖掉，原来的内容会丢失（运行画面可以撤销）。确定覆盖？").arg(m_strExistingErr),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (eAsk != QMessageBox::Yes) return;   // 20261111 ZJH 没确认：不存
    }
    const QString strRel = savedTarget();                  // 20261031 ZJH 标定文件的相对路径（20261111 ZJH P4：这台相机那一份）
    QString strErr;  // 20261031 ZJH 写盘失败的原因
    // 20261031 ZJH 写盘失败：在提示行说原因，不关对话框
    if (!m_table.save(strRel, &strErr)) { m_pHint->setText(tr("写文件失败：%1").arg(strErr)); return; }
    m_strSavedPath = strRel;  // 20261031 ZJH 记下相对路径，宿主读去写进方案
    // 20261031 ZJH 记一行日志：工位、文件与模式
    QZ_LOGI("CalibWizard", QStringLiteral("工位 %1 标定已保存：%2（%3）").arg(m_strStation, strRel, calibWizardModeName(m_input.mode)));
    accept();                 // 20261031 ZJH 以接受关闭，宿主据此写方案并重装工位
}

// ============================================================================ ② 板图：从相机采 / 选目录 / 缩略图
// 20261107 ZJH 用户 11-07「这个内参标定不能直接相机采图做标定」：两种板的第 ② 步加「从相机采一张」

// 20261107 ZJH 建右侧图下面那条板图缩略图：横排一行缩略图（每张标找到 / 没找到 / 未检）+ 右边「删所选」
QWidget* CalibWizard::buildShotStrip() {
    auto* pStrip = new QWidget(this);                  // 20261107 ZJH 缩略图条本体
    auto* pRow = new QHBoxLayout(pStrip);              // 20261107 ZJH 左列表、右按钮
    pRow->setContentsMargins(0, 0, 0, 0);              // 20261107 ZJH 贴着图，不另留边
    m_pShotList = new QListWidget(pStrip);             // 20261107 ZJH 缩略图列表
    m_pShotList->setObjectName(QStringLiteral("calibShots"));   // 20261107 ZJH 对象名（用例按名找）
    m_pShotList->setViewMode(QListView::IconMode);     // 20261107 ZJH 图标模式：缩略图在上、字在下
    m_pShotList->setFlow(QListView::LeftToRight);      // 20261107 ZJH 从左往右排
    m_pShotList->setWrapping(false);                   // 20261107 ZJH 只排一行，多了横向滚
    m_pShotList->setMovement(QListView::Static);       // 20261107 ZJH 不许拖动换序（序号就是「第几张」）
    m_pShotList->setSelectionMode(QAbstractItemView::ExtendedSelection);   // 20261107 ZJH 可多选一起删
    m_pShotList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);       // 20261107 ZJH 一行不用竖向滚动条
    const QSize szIcon(kThumbSide, kThumbSide * 3 / 4);                    // 20261107 ZJH 缩略图 4:3
    m_pShotList->setIconSize(szIcon);                  // 20261107 ZJH 图标尺寸
    const int nLineH = m_pShotList->fontMetrics().height();   // 20261107 ZJH 一行字高
    const QSize szGrid(kThumbSide + uiTokens().nSpace4, szIcon.height() + nLineH * 2 + uiTokens().nSpace3);   // 20261107 ZJH 每格：图 + 两行字 + 间隙
    m_pShotList->setGridSize(szGrid);                  // 20261107 ZJH 格子尺寸（两行字放得下）
    // 20261107 ZJH 高度刚好一行格子 + 横向滚动条 + 边框
    m_pShotList->setFixedHeight(szGrid.height() + m_pShotList->style()->pixelMetric(QStyle::PM_ScrollBarExtent) + m_pShotList->frameWidth() * 2);
    pRow->addWidget(m_pShotList, 1);                   // 20261107 ZJH 列表吃掉余宽
    m_pShotDelete = new QPushButton(tr("删所选"), pStrip);   // 20261107 ZJH 删选中的板图
    m_pShotDelete->setObjectName(QStringLiteral("calibShotDelete"));   // 20261107 ZJH 对象名（用例按名找）
    m_pShotDelete->setToolTip(tr("从列表去掉选中的图：采来的连文件一起删；选目录来的不删你的文件"));   // 20261107 ZJH 悬停说清删的是什么
    pRow->addWidget(m_pShotDelete, 0, Qt::AlignTop);   // 20261107 ZJH 按钮靠上
    // 20261107 ZJH 点一张缩略图：右侧显示它（参数变过就当场重找）
    connect(m_pShotList, &QListWidget::currentRowChanged, this, [this](int nRow) { if (nRow >= 0) showShot(nRow); });
    connect(m_pShotDelete, &QPushButton::clicked, this, &CalibWizard::deleteSelectedShots);   // 20261107 ZJH 删所选
    pStrip->setVisible(false);                         // 20261107 ZJH 缺省藏着（只在两种板的第 ② 步、有图时露）
    return pStrip;                                     // 20261107 ZJH 交回缩略图条
}

// 20261107 ZJH 宿主交候选相机与取帧函数
void CalibWizard::setGrabHooks(const CalibGrabHooks& hooks) {
    m_grabHooks = hooks;                               // 20261107 ZJH 记下
    QSignalBlocker block(m_pGrabCamera);               // 20261107 ZJH 填下拉不发信号
    m_pGrabCamera->clear();                            // 20261107 ZJH 先清空
    for (const CalibGrabSource& src : m_grabHooks.vecSources) m_pGrabCamera->addItem(src.strCamera);   // 20261107 ZJH 每台候选相机一项（与 vecSources 同序）
    selectGrabCamera();                                // 20261111 ZJH P4：缺省选这一路的相机
    updateGrabRow();                                   // 20261107 ZJH 采图那一行跟上（露不露、下拉藏不藏、按钮灰不灰）
}

// 20261107 ZJH 采图那一行：有没有钩子、几台相机、在不在采
void CalibWizard::updateGrabRow() {
    const bool bHooks = static_cast<bool>(m_grabHooks.fnGrab);       // 20261107 ZJH 宿主接没接取帧
    const bool bAny = !m_grabHooks.vecSources.isEmpty();             // 20261107 ZJH 有没有能采图的相机
    m_pBoardForm->setRowVisible(m_pGrabRow, bHooks);                 // 20261107 ZJH 没接（旧调用方）：整行藏起
    m_pGrabCamera->setVisible(m_grabHooks.vecSources.size() > 1);    // 20261107 ZJH 一台相机：下拉藏起、直接用它
    m_pGrab->setEnabled(bAny && !m_bGrabbing);                       // 20261107 ZJH 没相机或在等帧：灰着
    m_pGrab->setText(m_bGrabbing ? tr("在采…") : tr("从相机采一张"));   // 20261107 ZJH 在等帧时字换掉
    // 20261107 ZJH 悬停说明：有相机说存到哪、当场找板；没有说为什么、怎么办
    m_pGrab->setToolTip(bAny ? tr("抓一帧存进 recipes/%1，当场找一遍板").arg(calibImageDirFor(m_strStation))
                             : tr("这个工位没有能采图的相机（没配相机，或图像源读的是图片文件）：用「选目录…」"));
}

// 20261107 ZJH 当前是两种板之一
bool CalibWizard::isBoardMode() const {
    const CalibWizardMode m = mode();   // 20261107 ZJH 当前模式
    return m == CalibWizardMode::Plate || m == CalibWizardMode::CodedBoard || m == CalibWizardMode::GridBoard;   // 20261107 ZJH 几种板之一
}

// 20261107 ZJH 板型下拉当前选的板型（项数据）
CalibBoardChoice CalibWizard::boardChoice() const {
    return static_cast<CalibBoardChoice>(m_pBoardType->currentData().toInt());   // 20261107 ZJH 项数据就是枚举值
}

// 20261107 ZJH 按板型露 / 藏表单行：HALCON 标准板 = 板描述文件；DM 码棋盘格 = 格距；棋盘格 = 列数 / 行数 / 格距 / 反色 / 方向；圆点 = 再加直径比、标签换圆心距
void CalibWizard::updateBoardRows() {
    const CalibBoardChoice e = boardChoice();                                          // 20261107 ZJH 当前板型
    const bool bHalcon = (calibModeForBoard(e) == CalibWizardMode::Plate);            // 20261107 ZJH HALCON 标准板
    const bool bDm = (e == CalibBoardChoice::DmChessboard);                            // 20261107 ZJH DM 码棋盘格
    const bool bGrid = (calibModeForBoard(e) == CalibWizardMode::GridBoard);          // 20261107 ZJH 无码规则板
    const bool bCircle = (e == CalibBoardChoice::CircleSymmetric || e == CalibBoardChoice::CircleAsymmetric || e == CalibBoardChoice::HalconCircle);   // 20261107 ZJH 圆点板（T2 含 Halcon 风格）
    m_pBoardForm->setRowVisible(m_pDescrRow, bHalcon);            // 20261107 ZJH 板描述文件：只 HALCON 标准板
    m_pBoardForm->setRowVisible(m_pCols, bGrid);                  // 20261107 ZJH 列数：无码规则板
    m_pBoardForm->setRowVisible(m_pRows, bGrid);                  // 20261107 ZJH 行数：无码规则板
    m_pBoardForm->setRowVisible(m_pCellPitch, bGrid || bDm);      // 20261107 ZJH 格距 / 圆心距：无码规则板与 DM 码棋盘格
    m_pBoardForm->setRowVisible(m_pCircleRatio, bCircle);         // 20261107 ZJH 直径比：圆点板
    m_pBoardForm->setRowVisible(m_pInvert, bGrid);                // 20261107 ZJH 反色：无码规则板
    m_pBoardForm->setRowVisible(m_pBoardNote, bGrid);             // 20261107 ZJH 方向说明：无码规则板
    // 20261107 ZJH 格距那一行的标签：圆点板叫「圆心距」，棋盘格与 DM 码棋盘格叫「格距」
    if (auto* pLabel = qobject_cast<QLabel*>(m_pBoardForm->labelForField(m_pCellPitch))) pLabel->setText(bCircle ? tr("圆心距") : tr("格距"));
    // 20261107 ZJH 悬停说明与方向说明按板型写
    switch (e) {
    case CalibBoardChoice::Chessboard:   // 20261107 ZJH 棋盘格
        m_pCellPitch->setToolTip(tr("方格边长（AlignSim 的「格距」换成 mm）"));
        m_pBoardNote->setText(tr("原点：左上角黑格（反色时白格）右下角那个内角点，行沿板的 x 方向；"
                                 "行数与列数之和为偶数时板转 180° 认不出，按「图上最靠左上的点为原点、行沿图像 x 增大」定"));
        break;
    case CalibBoardChoice::CircleSymmetric:   // 20261107 ZJH 对称圆点
        m_pCellPitch->setToolTip(tr("相邻圆心距（AlignSim 的「格距」换成 mm）"));
        m_pBoardNote->setText(tr("原点：图上最靠左上的那个圆，行沿图像 x 增大（对称板转 180° 与自己重合，只能这样定；只改板坐标朝向，不影响内参）"));
        break;
    case CalibBoardChoice::CircleAsymmetric:   // 20261107 ZJH 非对称圆点
        m_pCellPitch->setToolTip(tr("AlignSim 的「格距」换成 mm：同行相邻圆心距是它的 2 倍、上下两行错开它 1 倍"));
        m_pBoardNote->setText(tr("原点：第 0 行第 0 个圆，交错排布自带方向（行数为偶数时转 180° 认不出，按图上最靠左上的点定）"));
        break;
    case CalibBoardChoice::HalconCircle:   // 20261107 ZJH T2 Halcon 风格圆点板
        m_pCellPitch->setToolTip(tr("相邻圆心距（AlignSim 的「格距」换成 mm；gen_caltab 的 MarkDist 是它的米数）"));
        m_pBoardNote->setText(tr("原点：定向三角旁边那个圆，行沿板的 x 方向；三角定方向，板转 180° 也认得出（三角被挡住时不猜，说找不到）"));
        break;
    case CalibBoardChoice::HalconPlate:    // 20261107 ZJH HALCON 标准板：格距不露
    case CalibBoardChoice::DmChessboard:   // 20261107 ZJH DM 码棋盘格：原来那句（T2：码里的 X,Y 是格坐标还是毫米自动判）
        m_pCellPitch->setToolTip(tr("相邻两个角点的间距，看板上印的标称（BH-CF240 是 1 mm）。码里的坐标是格坐标（AlignSim）还是毫米（现场真板）按图上量的自动判"));
        m_pBoardNote->clear();
        break;
    }
}

// 20261107 ZJH 当前找板参数的口径：一张图按哪套参数找的板，对得上才作数
QString CalibWizard::boardCheckKey() const {
    // 20261107 ZJH 编码棋盘格只看格距
    if (mode() == CalibWizardMode::CodedBoard) return QStringLiteral("coded|%1").arg(m_pCellPitch->value(), 0, 'g', 12);
    // 20261107 ZJH 无码规则板：板型 + 行列数 + 格距 + 直径比 + 反色（检测只看图与这些，不看镜头参数）
    if (mode() == CalibWizardMode::GridBoard) {
        const QString strGrid = QStringLiteral("grid|%1|%2|%3|%4|%5|%6").arg(static_cast<int>(boardChoice())).arg(m_pCols->value()).arg(m_pRows->value())
            .arg(m_pCellPitch->value(), 0, 'g', 12).arg(m_pCircleRatio->value(), 0, 'g', 12).arg(m_pInvert->isChecked() ? 1 : 0);   // 20261107 ZJH 板型参数
        if (boardChoice() != CalibBoardChoice::HalconCircle) return strGrid;   // 20261107 ZJH 交回口径串
        // 20261107 ZJH T2 Halcon 风格圆点板先用 find_calib_object 找（起始内参来自镜头参数），镜头参数也进口径
        return strGrid + QStringLiteral("|%1|%2|%3|%4").arg(m_pCamType->currentText()).arg(m_pFocus->value(), 0, 'g', 12)
                             .arg(m_pMagnification->value(), 0, 'g', 12).arg(m_pPixelUm->value(), 0, 'g', 12);
    }
    // 20261107 ZJH 标定板：板描述文件 + 镜头起始参数（findPlateOne 用的就是这几项）
    return QStringLiteral("plate|%1|%2|%3|%4|%5")
        .arg(m_pDescr->currentData().toString(), m_pCamType->currentText())   // 20261108 ZJH T3：板描述文件是下拉的项数据
        .arg(m_pFocus->value(), 0, 'g', 12)
        .arg(m_pMagnification->value(), 0, 'g', 12)
        .arg(m_pPixelUm->value(), 0, 'g', 12);   // 20261107 ZJH 交回口径串
}

// 20261107 ZJH 从表单收两种板共用的那组输入（求解 collectInput 与单张找板 checkShot 同一组）
void CalibWizard::fillBoardInput(CalibWizardInput* pIn) const {
    pIn->mode = mode();                                    // 20261107 ZJH 当前模式（两种板之一）
    pIn->strPlateDescr = m_pDescr->currentData().toString().trimmed();   // 20261031 ZJH 板描述文件路径（20261108 ZJH T3 下拉的项数据：内置 = ${APPDIR}/calib/<名>）
    pIn->dCellPitchMm = m_pCellPitch->value();             // 20261031 ZJH 格距（只编码棋盘格用）
    pIn->dPlateThicknessMm = m_pPlateThick->value();       // 20261031 ZJH 板厚（测量面补偿）
    pIn->dPartHeightMm = m_pPartHeight->value();           // 20261031 ZJH 工件被测面高度（测量面补偿）
    pIn->setup.strCameraType = m_pCamType->currentText();  // 20261031 ZJH 镜头型号
    pIn->setup.dFocusMm = m_pFocus->value();               // 20261031 ZJH 焦距（mm）
    pIn->setup.dMagnification = m_pMagnification->value(); // 20261031 ZJH 放大倍率
    pIn->setup.dPixelSizeUm = m_pPixelUm->value();         // 20261031 ZJH 像元尺寸（µm）
    // 20261107 ZJH 无码规则板的规格（只 GridBoard 用；格距与 DM 码棋盘格共用一格）
    pIn->gridBoard.eType = calibGridTypeForBoard(boardChoice());   // 20261107 ZJH 板型
    pIn->gridBoard.nCols = m_pCols->value();                     // 20261107 ZJH 列数
    pIn->gridBoard.nRows = m_pRows->value();                     // 20261107 ZJH 行数
    pIn->gridBoard.dPitchMm = m_pCellPitch->value();             // 20261107 ZJH 格距 / 圆心距
    pIn->gridBoard.dCircleRatio = m_pCircleRatio->value();       // 20261107 ZJH 直径比
    pIn->gridBoard.bInvert = m_pInvert->isChecked();             // 20261107 ZJH 反色
}

// 20261107 ZJH 一张板图此刻的标记
int CalibWizard::shotState(const BoardShot& s) const {
    if (s.strCheckKey.isEmpty() || s.strCheckKey != boardCheckKey()) return 0;   // 20261107 ZJH 没找过 / 参数变了：未检
    return s.bFound ? 1 : 2;   // 20261107 ZJH 找到 1、没找到 2
}

// 20261107 ZJH 按当前参数找一遍板，结果写进第 nIdx 张
void CalibWizard::checkShot(int nIdx, const HalconCpp::HImage& hoImage) {
    if (nIdx < 0 || nIdx >= m_vecShots.size()) return;   // 20261107 ZJH 越界：不做
    CalibWizardInput in;                                  // 20261107 ZJH 找板用的输入
    fillBoardInput(&in);                                  // 20261107 ZJH 与求解同一组参数
    QApplication::setOverrideCursor(Qt::WaitCursor);      // 20261107 ZJH 找板要一会儿（编码板大图几秒）
    const vision::CalibBoardFindResult r = calibFindBoardOne(in, hoImage);   // 20261107 ZJH 找板（与求解同一段）
    QApplication::restoreOverrideCursor();                // 20261107 ZJH 恢复光标
    int nWidth = 0;                                       // 20261107 ZJH 图宽（点的小圆按它放大）
    try { nWidth = static_cast<int>(hoImage.Width().L()); } catch (HalconCpp::HException&) {}   // 20261107 ZJH 读不了按 0（最小半径）
    storeShotResult(nIdx, in, r, nWidth);                 // 20261108 ZJH T3：写结果抽成 storeShotResult（认板型也用）
}

// 20261108 ZJH T3：一次找板结果写进第 nIdx 张（口径 = 此刻的找板参数）
void CalibWizard::storeShotResult(int nIdx, const CalibWizardInput& in, const vision::CalibBoardFindResult& r, int nImageWidth) {
    if (nIdx < 0 || nIdx >= m_vecShots.size()) return;   // 20261108 ZJH 越界：不做
    BoardShot& s = m_vecShots[nIdx];                      // 20261107 ZJH 这一张
    s.strCheckKey = boardCheckKey();                      // 20261107 ZJH 记下按哪套参数找的
    s.bFound = r.bOk;                                     // 20261107 ZJH 找没找到
    s.strNote = calibFindNote(r, in.mode, in.gridBoard.eType);   // 20261107 ZJH 一句话（找到 N 点 / 没找到：原因；无码规则板说圆点或角点）
    s.vecOverlays = calibFindOverlays(r, in.mode, nImageWidth, in.gridBoard.eType);   // 20261107 ZJH 画在图上的结果
}

// 20261108 ZJH T3 认板型（用户 11-08「还是不行」：板型停在官方板、图是 Halcon 风格圆点板 → #8404）。用户拍的：认出来直接改好，不要按钮
QString CalibWizard::recognizeShot(int nIdx, const HalconCpp::HImage& hoImage) {
    if (nIdx < 0 || nIdx >= m_vecShots.size() || !isBoardMode()) return QString();   // 20261108 ZJH 越界 / 不是板模式：不认
    if (shotState(m_vecShots.at(nIdx)) != 2) return QString();                      // 20261108 ZJH 这张按当前板型找到了（或没找过）：不用认
    CalibWizardInput in;                                   // 20261108 ZJH 表单此刻的参数（格距 / 直径比 / 镜头沿用）
    fillBoardInput(&in);
    const CalibBoardChoice eOld = boardChoice();           // 20261108 ZJH 原板型（提示里说）
    QApplication::setOverrideCursor(Qt::WaitCursor);       // 20261108 ZJH 认板型要一会儿（真图约一两秒）
    const vision::CalibBoardRecognition rec = calibRecognizeBoard(in, eOld, hoImage);   // 20261108 ZJH 认（纯函数，找到才算认出）
    QApplication::restoreOverrideCursor();                 // 20261108 ZJH 恢复光标
    if (!rec.bOk) return QString();                        // 20261108 ZJH 认不出（或就是当前板型、行列数填错）：原来的原因照旧
    // 20261108 ZJH 前面已有按当前板型找到的图：那块板是对的，这张多半拍了别的板——不改，问一句
    for (int i = 0; i < m_vecShots.size(); ++i) {
        if (i != nIdx && shotState(m_vecShots.at(i)) == 1) return calibRecognizeHint(eOld, rec, false);   // 20261108 ZJH 交回「不是同一块板？」
    }
    // 20261108 ZJH 前面没有找到的图（全没找到 / 这是第一张）：改好板型、列数、行数（反色、DM 格距）——一次改完，中途不发信号（免得按半截参数刷列表）
    {
        const QSignalBlocker b1(m_pBoardType), b2(m_pCols), b3(m_pRows), b4(m_pInvert), b5(m_pCellPitch);   // 20261108 ZJH 改完统一刷
        m_pBoardType->setCurrentIndex(m_pBoardType->findData(static_cast<int>(rec.eType)));   // 20261108 ZJH 板型（按项数据找项）
        bool bGrid = false;                                                                    // 20261108 ZJH 无码规则板四种之一
        vision::calibGridTypeOf(rec.eType, &bGrid);
        if (bGrid) {                                           // 20261108 ZJH 无码规则板：列数、行数、反色是图上数 / 判出来的
            m_pCols->setValue(rec.grid.nCols);                 // 20261108 ZJH 列数
            m_pRows->setValue(rec.grid.nRows);                 // 20261108 ZJH 行数
            m_pInvert->setChecked(rec.grid.bInvert);           // 20261108 ZJH 反色
        } else if (rec.dCodedPitchMm > 0.0) {                  // 20261108 ZJH DM 码棋盘格：码里写着格距（AlignSim 口径的 P）
            m_pCellPitch->setValue(rec.dCodedPitchMm);         // 20261108 ZJH 格距
        }
    }
    updateBoardRows();                                     // 20261108 ZJH 表单行跟着新板型露 / 藏
    CalibWizardInput inNew;                                // 20261108 ZJH 改好之后的参数
    fillBoardInput(&inNew);
    int nWidth = 0;                                        // 20261108 ZJH 图宽（点的小圆按它放大）
    try { nWidth = static_cast<int>(hoImage.Width().L()); } catch (HalconCpp::HException&) {}
    storeShotResult(nIdx, inNew, rec.find, nWidth);        // 20261108 ZJH 这一张：认板型那次就是按新规格找的，不再找第二遍
    // 20261108 ZJH 已采 / 已载的其余几张按新板型重找一遍（缩略图标记跟着更新）；读不了的留「未检」，点开再说
    for (int i = 0; i < m_vecShots.size(); ++i) {
        if (i == nIdx) continue;                           // 20261108 ZJH 刚写过
        HalconCpp::HImage ho;                              // 20261108 ZJH 读盘
        try { ho.ReadImage(abi::expandEnv(m_vecShots.at(i).strPath).toUtf8().constData()); } catch (HalconCpp::HException&) { continue; }   // 20261108 ZJH 读不了：跳过
        checkShot(i, ho);                                  // 20261108 ZJH 按新板型找（不再认板型：只认用户这一张）
    }
    refreshShotList();                                     // 20261108 ZJH 缩略图、张数、求解路径跟上
    return calibRecognizeHint(eOld, rec, true);            // 20261108 ZJH 交回「已改好」那句
}

// 20261108 ZJH T3：板描述文件下拉选中这个写法——内置的（含老写法 ${HALCONROOT}/calib/<内置名>）选内置那一项，别的加一项（插在「其它文件…」前面）
void CalibWizard::selectPlateRef(const QString& strRef) {
    const QString strNorm = vision::calibNormalizePlateRef(strRef);   // 20261108 ZJH 内置的规整成 ${APPDIR}/calib/<名>
    if (strNorm.isEmpty()) return;                                   // 20261108 ZJH 空：不动
    int nIdx = m_pDescr->findData(strNorm);                          // 20261108 ZJH 已有这一项
    if (nIdx < 0) {                                                  // 20261108 ZJH 没有：加一项（字 = 文件名 + 一句人话，悬停 = 全路径）
        const QString strSummary = vision::calibPlateDescrSummary(vision::calibResolvePlateDescr(strNorm));   // 20261108 ZJH 一句人话（读不出为空）
        const QString strName = QFileInfo(strNorm).fileName();       // 20261108 ZJH 文件名
        nIdx = m_pDescr->count() - 1;                                // 20261108 ZJH 插在「其它文件…」前面
        m_pDescr->insertItem(nIdx, strSummary.isEmpty() ? strName : tr("%1（%2）").arg(strName, strSummary), strNorm);
        m_pDescr->setItemData(nIdx, strNorm, Qt::ToolTipRole);       // 20261108 ZJH 悬停看全路径
    }
    m_pDescr->setCurrentIndex(nIdx);                                 // 20261108 ZJH 选上
    m_nDescrIndex = nIdx;                                            // 20261108 ZJH 记下
}

// 20261108 ZJH T3：打开已有标定时还原（用户 11-08 21:13：新缺省改成棋盘格，老的 plate 标定打开仍要是官方板）。标定文件里没有下拉序号，按记的模式与板描述还原
void CalibWizard::restoreFromExisting() {
    if (m_strExisting.isEmpty()) return;                              // 20261108 ZJH 没有已有标定：照新缺省
    QFile f(abi::resolveRecipePath(m_strExisting));                   // 20261108 ZJH 标定文件（相对 recipes/）
    if (!f.open(QIODevice::ReadOnly)) return;                         // 20261108 ZJH 打不开：照新缺省
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());   // 20261108 ZJH 只读 JSON，不装模型（模型坏了也照样还原板型）
    if (!doc.isObject()) return;                                      // 20261108 ZJH 不是 JSON 对象：照新缺省
    const CalibRecordedSetup rec = calibRecordedSetup(doc.object());  // 20261108 ZJH 记的模式与板
    if (!rec.bValid) return;                                          // 20261108 ZJH 读不出模式：照新缺省
    // 20261108 ZJH 模式卡：比例 / 九点 / 标定板
    if (rec.mode == CalibWizardMode::Scale) m_pRadScale->setChecked(true);
    else if (rec.mode == CalibWizardMode::NPoint) m_pRadNPoint->setChecked(true);
    else m_pRadPlate->setChecked(true);
    if (!rec.bBoardKnown) return;                                     // 20261108 ZJH 板型认不出：板型照新缺省
    m_pBoardType->setCurrentIndex(m_pBoardType->findData(static_cast<int>(rec.eBoard)));   // 20261108 ZJH 板型（按项数据找项）
    if (!rec.strPlateRef.isEmpty()) selectPlateRef(rec.strPlateRef);  // 20261108 ZJH 官方板：选回那个板描述文件（内置的选内置）
    if (rec.nCols >= m_pCols->minimum()) m_pCols->setValue(rec.nCols);   // 20261108 ZJH 无码规则板：列数（读出了才设）
    if (rec.nRows >= m_pRows->minimum()) m_pRows->setValue(rec.nRows);   // 20261108 ZJH 行数
    if (rec.dPitchMm > 0.0) m_pCellPitch->setValue(rec.dPitchMm);        // 20261108 ZJH 格距 / 圆心距
    if (rec.eBoard != CalibBoardChoice::HalconPlate && rec.eBoard != CalibBoardChoice::DmChessboard) m_pInvert->setChecked(rec.bInvert);   // 20261108 ZJH 无码规则板：反色
    updateBoardRows();                                                // 20261108 ZJH 表单行跟着板型
}

// 20261107 ZJH 能用的板图不够 3 张时那句话
QString CalibWizard::shotsShortfall() const {
    constexpr int kNeed = 3;   // 20261107 ZJH 求解下限（CalibSolver 的 kMinPoses）
    int nNotFound = 0;         // 20261107 ZJH 已知没找到板的张数
    for (const BoardShot& s : m_vecShots) if (shotState(s) == 2) ++nNotFound;   // 20261107 ZJH 逐张数
    const int nUsable = static_cast<int>(m_vecShots.size()) - nNotFound;        // 20261107 ZJH 能用的：找到的 + 还没找过的
    if (nUsable >= kNeed) return QString();   // 20261107 ZJH 够了：不说
    // 20261107 ZJH 说能用几张、几张不算、还差几张
    return tr("能用的板图只有 %1 张（没找到板的 %2 张不算），还差 %3 张：把板换个姿态再采").arg(nUsable).arg(nNotFound).arg(kNeed - nUsable);
}

// 20261107 ZJH 板图列表 → 求解输入的路径（同序）
void CalibWizard::syncImagePaths() {
    m_input.lstImagePaths.clear();                                         // 20261107 ZJH 重来
    for (const BoardShot& s : m_vecShots) m_input.lstImagePaths << s.strPath;   // 20261107 ZJH 逐张收路径
}

// 20261107 ZJH 这个路径已在列表里（按绝对路径比，Windows 不分大小写）
bool CalibWizard::hasShotPath(const QString& strPath) const {
    const QString strAbs = QDir::cleanPath(QFileInfo(strPath).absoluteFilePath());   // 20261107 ZJH 规整成绝对路径
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;   // 20261107 ZJH Windows 文件名不分大小写
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;     // 20261107 ZJH 其它系统分大小写
#endif
    // 20261107 ZJH 逐张比
    for (const BoardShot& s : m_vecShots) {
        if (QDir::cleanPath(QFileInfo(s.strPath).absoluteFilePath()).compare(strAbs, cs) == 0) return true;   // 20261107 ZJH 同一个文件
    }
    return false;   // 20261107 ZJH 不在列表里
}

// 20261107 ZJH 重排缩略图：标记按当前参数、张数、求解用的路径
void CalibWizard::refreshShotList() {
    if (!m_pShotList) return;   // 20261107 ZJH 构造途中（缩略图条还没建）：不做
    const ThemeTokens& t = Theme::instance().tokens();   // 20261107 ZJH 标记圆点的颜色取主题令牌
    const int nCur = m_pShotList->currentRow();           // 20261107 ZJH 记下选中的那张
    QList<int> lstSel;                                    // 20261107 ZJH 记下多选的几张
    for (const QListWidgetItem* pItem : m_pShotList->selectedItems()) lstSel << m_pShotList->row(pItem);   // 20261107 ZJH 逐个选中项的行号
    QSignalBlocker block(m_pShotList);                    // 20261107 ZJH 重排不发「换了选中」（不触发找板）
    m_pShotList->clear();                                 // 20261107 ZJH 清空重来（几十张以内，重排很快）
    int nFound = 0, nNotFound = 0;                        // 20261107 ZJH 找到 / 没找到的张数
    // 20261107 ZJH 逐张建一项
    for (int i = 0; i < m_vecShots.size(); ++i) {
        const BoardShot& s = m_vecShots.at(i);            // 20261107 ZJH 这一张
        const int nState = shotState(s);                  // 20261107 ZJH 它此刻的标记
        if (nState == 1) ++nFound;                        // 20261107 ZJH 找到
        if (nState == 2) ++nNotFound;                     // 20261107 ZJH 没找到
        // 20261107 ZJH 字：第几张 + 标记（两行）；选中行忽略字色，所以标记写成字、再在缩略图角上画圆点
        const QString strText = nState == 1 ? tr("第 %1 张\n找到").arg(i + 1) : nState == 2 ? tr("第 %1 张\n没找到").arg(i + 1) : tr("第 %1 张\n未检").arg(i + 1);
        // 20261107 ZJH 缩略图：有就用，没有（选目录来的还没点开）铺一块凹陷底色
        QPixmap pm = s.imgThumb.isNull() ? QPixmap() : QPixmap::fromImage(s.imgThumb.scaled(m_pShotList->iconSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        if (pm.isNull()) { pm = QPixmap(m_pShotList->iconSize()); pm.fill(t.colorSunken); }   // 20261107 ZJH 占位
        {
            QPainter p(&pm);                              // 20261107 ZJH 在缩略图右上角画标记圆点
            p.setRenderHint(QPainter::Antialiasing, true);   // 20261107 ZJH 圆点不起毛
            const int nR = std::max(4, pm.width() / 12);  // 20261107 ZJH 圆点半径
            p.setPen(QPen(t.colorBg, 1.0));               // 20261107 ZJH 底色描一圈，压在亮图上也分得开
            p.setBrush(nState == 1 ? t.colorOkText : nState == 2 ? t.colorNgText : t.colorTextDim);   // 20261107 ZJH 找到绿、没找到红、未检灰
            p.drawEllipse(QPoint(pm.width() - nR - 2, nR + 2), nR, nR);   // 20261107 ZJH 右上角
        }
        auto* pItem = new QListWidgetItem(QIcon(pm), strText, m_pShotList);   // 20261107 ZJH 一项
        pItem->setData(Qt::UserRole, s.strPath);          // 20261107 ZJH 路径（用例读）
        pItem->setData(Qt::UserRole + 1, nState);         // 20261107 ZJH 标记（用例读）
        // 20261107 ZJH 悬停：路径 + 结果（没找过说点开就找）
        pItem->setToolTip(s.strPath + QLatin1Char('\n') + (nState == 0 ? tr("还没按当前参数找过板：点开这张当场找") : s.strNote));
    }
    // 20261107 ZJH 选中照旧（行号越界的丢掉）
    for (int nRow : lstSel) if (QListWidgetItem* pItem = m_pShotList->item(nRow)) pItem->setSelected(true);
    if (nCur >= 0 && nCur < m_pShotList->count()) m_pShotList->setCurrentRow(nCur, QItemSelectionModel::NoUpdate);   // 20261107 ZJH 当前行照旧（不改选中）
    // 20261107 ZJH 张数：找过板的带上找到几张
    m_pImageCount->setText(nFound + nNotFound == 0 ? tr("%1 张").arg(m_vecShots.size()) : tr("%1 张（找到板 %2 张）").arg(m_vecShots.size()).arg(nFound));
    // 20261107 ZJH 右侧正显示的那张按旧参数找的：撤掉图上的旧结果（点它一下按新参数重找）
    if (m_nShownShot >= 0 && m_nShownShot < m_vecShots.size() && shotState(m_vecShots.at(m_nShownShot)) == 0) m_pView->setStaticOverlays({});
    syncImagePaths();    // 20261107 ZJH 求解用的路径跟上
    updateShotStrip();   // 20261107 ZJH 缩略图条露不露
}

// 20261107 ZJH 缩略图条只在两种板的第 ② 步、有图时露；不露且右侧显示的是板图时换回工位底图
void CalibWizard::updateShotStrip() {
    const bool bShow = m_pSteps->currentIndex() == 1 && isBoardMode() && !m_vecShots.isEmpty();   // 20261107 ZJH 该不该露
    m_pShotStrip->setVisible(bShow);                   // 20261107 ZJH 露 / 藏
    if (!bShow && m_nShownShot >= 0) restoreStationFrame();   // 20261107 ZJH 离开板图输入：右侧换回工位那一帧（点像素、实物校验在它上面）
}

// 20261107 ZJH 点了缩略图：读盘、右侧显示（参数变过就当场重找）
void CalibWizard::showShot(int nIdx) {
    if (nIdx < 0 || nIdx >= m_vecShots.size()) return;   // 20261107 ZJH 越界：不做
    const QString strPath = m_vecShots.at(nIdx).strPath;   // 20261107 ZJH 这一张的路径
    HalconCpp::HImage ho;                                // 20261107 ZJH 读进来的图
    try {
        ho.ReadImage(abi::expandEnv(strPath).toUtf8().constData());   // 20261107 ZJH 读图（HALCON 文件名按 UTF-8）
    } catch (HalconCpp::HException& e) {                 // 20261107 ZJH 读不了（文件被挪走、坏了）
        m_pHint->setText(tr("读图失败：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text())));   // 20261107 ZJH 说哪张、为什么
        return;   // 20261107 ZJH 不换右侧
    }
    displayShot(nIdx, ho);   // 20261107 ZJH 右侧显示
}

// 20261107 ZJH 右侧显示第 nIdx 张与它的找板结果（参数变过 / 没找过就当场找）
void CalibWizard::displayShot(int nIdx, const HalconCpp::HImage& hoImage) {
    if (nIdx < 0 || nIdx >= m_vecShots.size()) return;   // 20261107 ZJH 越界：不做
    bool bRefresh = false;                               // 20261107 ZJH 列表要不要重排（标记或缩略图变了）
    QString strRecog;                                    // 20261108 ZJH T3 认板型那句（没认为空）
    if (shotState(m_vecShots.at(nIdx)) == 0) {           // 20261107 ZJH 没找过 / 参数变了：按当前参数找一遍
        // 20261108 ZJH T3：头一回找（选目录载入的图第一次点开）没找到才认板型；参数改过之后的重找不认——那是人刚手动换的板型，不跟人抢
        const bool bFirstCheck = m_vecShots.at(nIdx).strCheckKey.isEmpty();
        checkShot(nIdx, hoImage);                        // 20261107 ZJH 找板
        if (bFirstCheck) strRecog = recognizeShot(nIdx, hoImage);   // 20261108 ZJH 没找到就认一下（认出且前面没有找到的图就改好、全部重找）
        bRefresh = true;                                 // 20261107 ZJH 标记变了
    }
    if (m_vecShots.at(nIdx).imgThumb.isNull()) {         // 20261107 ZJH 还没有缩略图（选目录来的第一次点开）
        m_vecShots[nIdx].imgThumb = thumbnailOf(hoImage, kThumbSide);   // 20261107 ZJH 顺手做一张
        bRefresh = true;                                 // 20261107 ZJH 缩略图变了
    }
    if (bRefresh) refreshShotList();                     // 20261107 ZJH 重排（选中照旧）
    // 20261107 ZJH 帧晚到、人已经翻过第 ② 步了：只进列表，不换右侧（别的步在工位底图上点像素）
    if (m_pSteps->currentIndex() != 1 || !isBoardMode()) return;
    m_nShownShot = nIdx;                                 // 20261107 ZJH 右侧显示的是这一张（refreshShotList 据此撤旧结果）
    m_pView->beginStaticImage(hoImage);                  // 20261107 ZJH 右侧换成这一张
    m_pView->setStaticOverlays(m_vecShots.at(nIdx).vecOverlays);   // 20261107 ZJH 叠上找板结果
    m_pHint->setText(tr("第 %1 张：%2").arg(nIdx + 1).arg(m_vecShots.at(nIdx).strNote)
                     + (strRecog.isEmpty() ? QString() : QLatin1Char('\n') + strRecog));   // 20261107 ZJH 提示行写结果（20261108 ZJH T3 认了板型接一行）
}

// 20261107 ZJH 右侧换回工位那一帧
void CalibWizard::restoreStationFrame() {
    m_nShownShot = -1;                                   // 20261107 ZJH 不再显示板图
    if (m_pFrame && m_pFrame->hoImage.IsInitialized()) m_pView->beginStaticImage(m_pFrame->hoImage);   // 20261107 ZJH 有工位帧：换回它
    m_pView->setStaticOverlays({});                      // 20261107 ZJH 撤掉找板结果
}

// 20261107 ZJH 选目录：并进板图列表（保序、去重）
bool CalibWizard::addImageDirectory(const QString& strDir, QString* pErr) {
    ImageSet set;     // 20261031 ZJH 扫出来的图集
    QString strErr;   // 20261031 ZJH 扫不出来的原因
    if (!scanImageSet(strDir, &set, &strErr)) {   // 20261031 ZJH 扫不出来：交回原因
        if (pErr) *pErr = strErr;
        return false;
    }
    m_pImageDir->setText(set.strDir);   // 20261031 ZJH 回显扫到的目录
    int nAdded = 0;                     // 20261107 ZJH 新并进几张
    // 20261107 ZJH 逐张：已在列表里的跳过
    for (const ImageSetEntry& e : set.vecEntries) {
        if (hasShotPath(e.strPath)) continue;   // 20261107 ZJH 去重
        BoardShot s;                    // 20261107 ZJH 选目录来的一张（还没找板、没缩略图）
        s.strPath = e.strPath;          // 20261107 ZJH 绝对路径
        m_vecShots.push_back(s);        // 20261107 ZJH 接在末尾（序号就是「第几张」）
        ++nAdded;                       // 20261107 ZJH 计数
    }
    refreshShotList();   // 20261107 ZJH 缩略图、张数、求解路径跟上
    // 20261107 ZJH 提示：并进几张、怎么看结果
    m_pHint->setText(tr("从目录并进 %1 张（已在列表里的不重复加）；点缩略图当场找板").arg(nAdded));
    return true;   // 20261107 ZJH 并进了
}

// 20261107 ZJH 板图列表（求解按这个顺序）
QStringList CalibWizard::imagePaths() const {
    QStringList lst;   // 20261107 ZJH 交回的路径
    for (const BoardShot& s : m_vecShots) lst << s.strPath;   // 20261107 ZJH 逐张收
    return lst;        // 20261107 ZJH 交回
}

// 20261107 ZJH 采来的图放哪：recipes/<工位>.calibimages（与 recipes/<工位>.calib.json 同目录）
QString CalibWizard::calibImageDir() const {
    return foundation::Paths::recipes() + QLatin1Char('/') + calibImageDirFor(m_strStation);   // 20261107 ZJH 绝对路径
}

// 20261107 ZJH 「从相机采一张」：交宿主抓一帧（异步，回 onGrabbed）
void CalibWizard::onGrabClicked() {
    if (m_bGrabbing || !m_grabHooks.fnGrab) return;   // 20261107 ZJH 在等帧 / 没接取帧：不叠
    const int nSrc = m_pGrabCamera->currentIndex();    // 20261107 ZJH 选的哪台（一台时下拉藏着，选的就是它）
    if (nSrc < 0 || nSrc >= m_grabHooks.vecSources.size()) {   // 20261107 ZJH 没有候选
        m_pHint->setText(tr("这个工位没有能采图的相机（没配相机，或图像源读的是图片文件）：用「选目录…」"));
        return;   // 20261107 ZJH 不采
    }
    const CalibGrabSource src = m_grabHooks.vecSources.at(nSrc);   // 20261107 ZJH 这台相机与替它取图的工位
    m_bGrabbing = true;                                // 20261107 ZJH 在等帧
    updateGrabRow();                                   // 20261107 ZJH 按钮灰掉、字换成「在采…」
    const QPointer<CalibWizard> pSelf(this);           // 20261107 ZJH 帧晚于本次调用回来：向导先关了就不回
    QString strErr;                                    // 20261107 ZJH 宿主拍不了的原因
    const bool bStarted = m_grabHooks.fnGrab(src, [pSelf, src](const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine) {
        if (pSelf) pSelf->onGrabbed(src, pFrame, strWhyNot, bFromLine);   // 20261107 ZJH 向导还在才处理
    }, &strErr);
    if (!bStarted) {                                   // 20261107 ZJH 宿主拍不了：说原因、按钮恢复
        m_bGrabbing = false;                           // 20261107 ZJH 不等了
        updateGrabRow();                               // 20261107 ZJH 按钮恢复
        m_pHint->setText(strErr.isEmpty() ? tr("相机「%1」拍不了").arg(src.strCamera) : strErr);   // 20261107 ZJH 说原因
        return;   // 20261107 ZJH 收完
    }
    // 20261107 ZJH 还在等（宿主没在调用里就回帧）：提示正在采
    if (m_bGrabbing) m_pHint->setText(tr("正在从相机「%1」采一张…").arg(src.strCamera));
}

// 20261107 ZJH 宿主回帧：存盘、当场找板、进列表、右侧显示
void CalibWizard::onGrabbed(const CalibGrabSource& src, const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine) {
    m_bGrabbing = false;   // 20261107 ZJH 不再等帧
    updateGrabRow();       // 20261107 ZJH 按钮恢复
    if (!pFrame || !pFrame->hoImage.IsInitialized()) {   // 20261107 ZJH 没出图（预览兜底到点）
        m_pHint->setText(strWhyNot.isEmpty() ? tr("相机「%1」没出图").arg(src.strCamera) : strWhyNot);   // 20261107 ZJH 说原因（宿主给的优先）
        return;   // 20261107 ZJH 收完
    }
    // 20261107 ZJH 产线在跑时宿主给最近一帧：产线还没拍新的一帧就是上次那张，同一姿态收两次对标定没用（只会加重那个姿态）
    const QString strFrameKey = QStringLiteral("%1|%2|%3").arg(pFrame->strCamera).arg(pFrame->nFrameId).arg(pFrame->nTsUs);   // 20261107 ZJH 帧身份
    if (bFromLine && strFrameKey == m_strLastLineFrame) {
        m_pHint->setText(tr("产线在跑：「%1」最近一帧还是上一张（同一帧不收两次）——板换个姿态、等产线拍到下一帧再采").arg(src.strCamera));
        return;   // 20261107 ZJH 不收
    }
    // 20261107 ZJH 深拷贝：帧像素可能在相机池块里，留到列表里要自己的一份；多帧采集的帧组取第一帧
    HalconCpp::HImage ho;   // 20261107 ZJH 要存的图
    try {
        ho = pFrame->hoImage.CopyImage();                    // 20261107 ZJH 深拷贝
        const Hlong nCh = ho.CountChannels().L();            // 20261107 ZJH 通道数
        if (nCh != 1 && nCh != 3) ho = ho.AccessChannel(1);  // 20261107 ZJH 帧组（N 通道）取第一帧；灰度与彩色原样
    } catch (HalconCpp::HException& e) {                     // 20261107 ZJH 拷不下来
        m_pHint->setText(tr("板图拷不下来：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));   // 20261107 ZJH 说原因
        return;   // 20261107 ZJH 不收
    }
    // 20261107 ZJH 存进本工位的标定图文件夹（PNG 无损：标定不能用有损格式，同 calibLossyImageAdvice）
    const QString strDir = calibImageDir();   // 20261107 ZJH 标定图文件夹
    QString strDirErr;                        // 20261107 ZJH 建不了的原因
    if (!foundation::Paths::ensureDir(strDir, &strDirErr)) {   // 20261107 ZJH 建不了文件夹
        m_pHint->setText(tr("建不了标定图文件夹：%1").arg(strDirErr));   // 20261107 ZJH 说原因
        return;   // 20261107 ZJH 不收
    }
    const QString strName = nextCalibImageName(strDir, QDateTime::currentDateTime());   // 20261107 ZJH 下一个文件名（序号 + 时刻，不覆盖）
    const QString strAbs = QDir(strDir).filePath(strName);   // 20261107 ZJH 绝对路径
    try {
        ho.WriteImage("png", 0, strAbs.toUtf8().constData());   // 20261107 ZJH 写 PNG（HALCON 文件名按 UTF-8：路径里有中文工位名）
    } catch (HalconCpp::HException& e) {      // 20261107 ZJH 写不下（盘满、没权限）
        m_pHint->setText(tr("板图没存下来：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));   // 20261107 ZJH 说原因
        return;   // 20261107 ZJH 不收
    }
    if (bFromLine) m_strLastLineFrame = strFrameKey;   // 20261107 ZJH 记下收过的产线帧
    BoardShot s;                         // 20261107 ZJH 采来的一张
    s.strPath = strAbs;                  // 20261107 ZJH 存在哪
    s.bGrabbed = true;                   // 20261107 ZJH 采来的（删时连文件删）
    s.imgThumb = thumbnailOf(ho, kThumbSide);   // 20261107 ZJH 缩略图当场做
    m_vecShots.push_back(s);             // 20261107 ZJH 接在末尾
    const int nIdx = static_cast<int>(m_vecShots.size()) - 1;   // 20261107 ZJH 它的序号
    checkShot(nIdx, ho);                 // 20261107 ZJH 当场找一遍板
    const QString strRecog = recognizeShot(nIdx, ho);   // 20261108 ZJH T3：没找到就认板型（认出且前面没有找到的图：改好板型与列行、全部重找）
    refreshShotList();                   // 20261107 ZJH 缩略图、张数、求解路径跟上
    {
        QSignalBlocker block(m_pShotList);   // 20261107 ZJH 选中它不触发读盘重显（下面直接用内存里这张）
        m_pShotList->setCurrentRow(nIdx);    // 20261107 ZJH 选中刚采的
    }
    displayShot(nIdx, ho);               // 20261107 ZJH 右侧显示刚采的那张与找板结果
    // 20261107 ZJH 提示行：产线帧先说明、再说这张的结果、不够 3 张说还差几张
    QString strHint = bFromLine ? tr("产线在跑：采的是「%1」最近一帧（不是现拍）。").arg(src.strCamera) : QString();
    strHint += tr("已采第 %1 张，存在 recipes/%2：%3").arg(nIdx + 1).arg(calibImageDirFor(m_strStation), m_vecShots.at(nIdx).strNote);
    if (!strRecog.isEmpty()) strHint += QLatin1Char('\n') + strRecog;   // 20261108 ZJH T3：认了板型（已改好 / 不是同一块板？）接一行
    const QString strShort = shotsShortfall();   // 20261107 ZJH 还差几张
    if (!strShort.isEmpty()) strHint += QLatin1Char('\n') + strShort;   // 20261107 ZJH 不够就接一行
    m_pHint->setText(strHint);           // 20261107 ZJH 写上
}

// 20261107 ZJH 删所选：从列表去掉；采来的连文件一起删，选目录来的不删用户的文件
void CalibWizard::deleteSelectedShots() {
    QList<int> lstRows;   // 20261107 ZJH 要删的行
    for (const QListWidgetItem* pItem : m_pShotList->selectedItems()) lstRows << m_pShotList->row(pItem);   // 20261107 ZJH 选中的
    if (lstRows.isEmpty() && m_pShotList->currentRow() >= 0) lstRows << m_pShotList->currentRow();   // 20261107 ZJH 没多选：删当前那张
    if (lstRows.isEmpty()) { m_pHint->setText(tr("先在缩略图里选要删的图")); return; }   // 20261107 ZJH 什么都没选
    std::sort(lstRows.begin(), lstRows.end(), std::greater<int>());   // 20261107 ZJH 从后往前删（前面的行号不变）
    lstRows.erase(std::unique(lstRows.begin(), lstRows.end()), lstRows.end());   // 20261107 ZJH 去重
    int nRemoved = 0;          // 20261107 ZJH 删掉几张
    QStringList lstStuck;      // 20261107 ZJH 文件删不掉的（被占用）：留在列表里
    // 20261107 ZJH 逐行删
    for (int nRow : lstRows) {
        if (nRow < 0 || nRow >= m_vecShots.size()) continue;   // 20261107 ZJH 越界：跳过
        const BoardShot& s = m_vecShots.at(nRow);              // 20261107 ZJH 这一张
        // 20261107 ZJH 采来的：先删文件，删不掉就留着这一项（不让列表与盘上对不上）
        if (s.bGrabbed && QFile::exists(s.strPath) && !QFile::remove(s.strPath)) { lstStuck << s.strPath; continue; }
        m_vecShots.removeAt(nRow);   // 20261107 ZJH 从列表去掉
        ++nRemoved;                  // 20261107 ZJH 计数
    }
    m_nShownShot = -1;               // 20261107 ZJH 右侧那张可能刚被删
    m_pShotList->clearSelection();   // 20261107 ZJH 旧的选中行号已对不上（重排时不照旧）
    refreshShotList();               // 20261107 ZJH 重排
    if (!m_vecShots.isEmpty()) {     // 20261107 ZJH 还有图：选中删掉的那一格的位置（越界取最后一张），右侧跟着换
        const int nRow = std::min(lstRows.last(), static_cast<int>(m_vecShots.size()) - 1);   // 20261107 ZJH 要选中的行
        {
            QSignalBlocker block(m_pShotList);   // 20261107 ZJH 行号可能没变（不发信号），下面直接显示
            m_pShotList->setCurrentRow(nRow);    // 20261107 ZJH 选中它
        }
        showShot(nRow);              // 20261107 ZJH 右侧显示它
    } else {
        restoreStationFrame();       // 20261107 ZJH 删光了：右侧换回工位底图
    }
    // 20261107 ZJH 提示：删了几张、删不掉的、还差几张
    QString strHint = tr("删了 %1 张（采来的连文件一起删；选目录来的只从列表去掉）").arg(nRemoved);
    if (!lstStuck.isEmpty()) strHint += QLatin1Char('\n') + tr("这几张的文件删不掉（被占用？），留在列表里：%1").arg(lstStuck.join(tr("、")));
    const QString strShort = shotsShortfall();   // 20261107 ZJH 还差几张
    if (!strShort.isEmpty()) strHint += QLatin1Char('\n') + strShort;   // 20261107 ZJH 不够就接一行
    m_pHint->setText(strHint);       // 20261107 ZJH 写上
}

}
