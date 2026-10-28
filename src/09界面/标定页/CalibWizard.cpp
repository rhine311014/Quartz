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
constexpr int kSteps = 5;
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
    pm.fill(t.colorPanel);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(t.colorAccent, 2.0));
    if (mode == CalibWizardMode::Scale) {
        p.drawLine(20, 45, 140, 45);
        p.drawLine(20, 35, 20, 55); p.drawLine(140, 35, 140, 55);
        p.setPen(t.colorText); p.drawText(QRect(0, 55, 160, 30), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "已知长度 → mm/px"));
    } else if (mode == CalibWizardMode::NPoint) {
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) p.drawEllipse(QPointF(40 + c * 40, 20 + r * 22), 4, 4);
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "像素点 ↔ 机械坐标"));
    } else if (mode == CalibWizardMode::CodedBoard) {
        // 20260929 ZJH 编码棋盘格：黑白相间的格子，中间一格画成小方码示意「码自带格坐标」
        p.setPen(Qt::NoPen);
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 7; ++c) {
            if ((r + c) % 2 == 0) { p.setBrush(t.colorAccent); p.drawRect(QRectF(24 + c * 16, 6 + r * 14, 16, 14)); }
        }
        p.setBrush(t.colorPanel); p.setPen(QPen(t.colorText, 1.0)); p.drawRect(QRectF(72, 20, 16, 14));
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "码自带坐标 → 可拍不全"));
    } else {
        p.setPen(QPen(t.colorAccent, 1.5));
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 6; ++c) p.drawEllipse(QPointF(25 + c * 22, 15 + r * 16), 3, 3);
        p.setPen(t.colorText); p.drawText(QRect(0, 66, 160, 22), Qt::AlignCenter, QCoreApplication::translate("quartz::ui::CalibWizard", "多姿态板图 → 内参+畸变"));
    }
    return pm;
}

CalibWizard::CalibWizard(const QString& strStation, const abi::FramePtr& pFrame, const QString& strExistingCalib, QWidget* pParent)
    : QDialog(pParent), m_strStation(strStation), m_pFrame(pFrame), m_strExisting(strExistingCalib) {
    setWindowTitle(tr("标定向导 · %1").arg(strStation));
    resize(1180, 720);
    auto* pRoot = new QVBoxLayout(this);
    m_pStepTitle = new QLabel(this);
    applyFontRole(m_pStepTitle, FontRole::Subtitle);   // 20261028 ZJH P3-a（审核 V1）：原来正文 +2 磅加粗，改报角色「小标题」（11 pt 粗）
    pRoot->addWidget(m_pStepTitle);

    auto* pBody = new QHBoxLayout;
    m_pSteps = new QStackedWidget(this);
    m_pSteps->addWidget(buildModePage());
    m_pSteps->addWidget(buildInputPage());
    m_pSteps->addWidget(buildSolvePage());
    m_pSteps->addWidget(buildVerifyPage());
    m_pSteps->addWidget(buildSavePage());
    pBody->addWidget(m_pSteps, 3);
    // 20260915 ZJH 右侧常驻一张图：点两点/点九点/实物校验都在它上面点。没有帧就显示一句话
    m_pView = new HalconView(this);
    m_pView->setMinimumWidth(420);
    connect(m_pView, &HalconView::pixelClicked, this, &CalibWizard::onPixelClicked);
    pBody->addWidget(m_pView, 4);
    pRoot->addLayout(pBody, 1);

    m_pHint = new QLabel(this);
    m_pHint->setWordWrap(true);
    pRoot->addWidget(m_pHint);
    auto* pNav = new QHBoxLayout;
    m_pPrev = new QPushButton(tr("上一步"), this);
    m_pNext = new QPushButton(tr("下一步"), this);
    auto* pCancel = new QPushButton(tr("取消"), this);
    pNav->addStretch(1);
    pNav->addWidget(m_pPrev); pNav->addWidget(m_pNext); pNav->addWidget(pCancel);
    pRoot->addLayout(pNav);
    connect(m_pPrev, &QPushButton::clicked, this, [this] { goTo(m_pSteps->currentIndex() - 1); });
    connect(m_pNext, &QPushButton::clicked, this, [this] {
        const int n = m_pSteps->currentIndex();
        if (n == 1) { QString strErr; if (!collectInput(&strErr)) { m_pHint->setText(strErr); return; } }
        if (n == 2 && !m_bSolved) { m_pHint->setText(tr("先点「开始计算」，算成了才能往下走")); return; }
        if (n == kSteps - 1) { doSave(); return; }
        goTo(n + 1);
    });
    connect(pCancel, &QPushButton::clicked, this, &QDialog::reject);
    goTo(0);
}

void CalibWizard::showEvent(QShowEvent* pEvent) {
    QDialog::showEvent(pEvent);
    // 20260915 ZJH HalconView 的 HWindow 要到第一次显示才建得出来，静态底图只能在这之后设
    if (m_pFrame && m_pFrame->hoImage.IsInitialized()) m_pView->beginStaticImage(m_pFrame->hoImage);
}

CalibWizardMode CalibWizard::mode() const {
    if (m_pRadNPoint->isChecked()) return CalibWizardMode::NPoint;
    if (m_pRadPlate->isChecked()) return CalibWizardMode::Plate;
    if (m_pRadCoded->isChecked()) return CalibWizardMode::CodedBoard;  // 20260929 ZJH 新增
    return CalibWizardMode::Scale;
}

// ============================================================================ ① 模式
QWidget* CalibWizard::buildModePage() {
    auto* pPage = new QWidget(this);
    auto* pLayout = new QVBoxLayout(pPage);
    const ThemeTokens& t = Theme::instance().tokens();
    auto addCard = [&](QRadioButton*& pRad, CalibWizardMode m, const QString& strTitle, const QString& strText) {
        auto* pRow = new QHBoxLayout;
        auto* pPic = new QLabel(pPage);
        pPic->setPixmap(calibModeSketch(m, t, devicePixelRatioF()));   // 20261028 ZJH P3-z：按本窗口所在屏幕的缩放比建示意图（高分屏不糊）
        pRad = new QRadioButton(strTitle, pPage);
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：每种模式的说明收进单选钮后面的 ⓘ（原来是单选钮下面一段常驻折行字，原字原样）
        // 20261028 ZJH 用横排布局（不用 withInfoTip 的容器）：单选钮得留在 pPage 下，四个才是同一组、互斥
        auto* pRadRow = new QHBoxLayout;                       // 20261028 ZJH 一行：单选钮 + ⓘ
        pRadRow->addWidget(pRad);                              // 20261028 ZJH 单选钮（父仍是 pPage）
        pRadRow->addWidget(new InfoTip(strText, pPage), 0, Qt::AlignVCenter);       // 20261028 ZJH 这种模式的说明
        pRadRow->addStretch(1);                                // 20261028 ZJH 余宽放右边
        auto* pCol = new QVBoxLayout;
        pCol->addLayout(pRadRow);   // 20261028 ZJH 单选钮 + ⓘ 一行摆进这一列
        pRow->addWidget(pPic); pRow->addLayout(pCol, 1);
        pLayout->addLayout(pRow);
    };
    addCard(m_pRadScale, CalibWizardMode::Scale, tr("比例标定"),
            tr("最快：量一段已知长度占多少像素。适合镜头正对、畸变可忽略的场合。"));
    addCard(m_pRadNPoint, CalibWizardMode::NPoint, tr("九点标定"),
            tr("像素点与机械坐标一一对应（至少 3 对，投影模式 4 对）。适合机械手抓取、有视角倾斜的场合。"));
    addCard(m_pRadPlate, CalibWizardMode::Plate, tr("标定板标定"),
            tr("多张不同姿态的标定板图 → 内参与畸变。唯一能纠正镜头畸变与像面倾斜的一条路，精密测量选它。"));
    // 20260929 ZJH 编码棋盘格：求解器 09-13 就有，向导一直没入口；生产板 BH-CF240 就是这种
    addCard(m_pRadCoded, CalibWizardMode::CodedBoard, tr("编码棋盘格标定"),
            tr("DataMatrix 编码棋盘格（如 BH-CF240）：每个码自带格坐标，板可以拍不全、不要板描述文件，填格距即可。"
                           "其余与标定板标定相同，同样纠正畸变。"));
    m_pRadScale->setChecked(true);
    if (!m_strExisting.isEmpty()) {
        auto* pOld = new QLabel(tr("这个工位已有标定：%1（做完本向导会覆盖）").arg(m_strExisting), pPage);
        pOld->setWordWrap(true);
        pLayout->addWidget(pOld);
    }
    pLayout->addStretch(1);
    return pPage;
}

// ============================================================================ ② 输入
QWidget* CalibWizard::buildInputPage() {
    auto* pPage = new QWidget(this);
    auto* pLayout = new QVBoxLayout(pPage);
    m_pInputStack = new QStackedWidget(pPage);
    // ---- 比例 ----
    {
        auto* pW = new QWidget(pPage);
        auto* pForm = new QFormLayout(pW);
        m_pKnownMm = new QDoubleSpinBox(pW); m_pKnownMm->setRange(0.0001, 100000.0); m_pKnownMm->setDecimals(4); m_pKnownMm->setValue(10.0); m_pKnownMm->setSuffix(QStringLiteral(" mm"));
        m_pPixelLen = new QDoubleSpinBox(pW); m_pPixelLen->setRange(0.0, 1e7); m_pPixelLen->setDecimals(2); m_pPixelLen->setSuffix(QStringLiteral(" px"));
        auto* pPick = new QPushButton(tr("在图上点两点"), pW);
        m_pScalePts = new QLabel(tr("还没点"), pW);
        connect(pPick, &QPushButton::clicked, this, [this] { m_nPickTarget = 1; m_nPickIndex = 0; m_pHint->setText(tr("在右图上点已知长度的起点")); });
        pForm->addRow(tr("已知长度"), m_pKnownMm);
        pForm->addRow(tr("像素长度"), m_pPixelLen);
        pForm->addRow(pPick, m_pScalePts);
        m_pInputStack->addWidget(pW);
    }
    // ---- 九点 ----
    {
        auto* pW = new QWidget(pPage);
        auto* pV = new QVBoxLayout(pW);
        m_pPoints = new QTableWidget(0, 4, pW);
        m_pPoints->setHorizontalHeaderLabels({tr("像素行"), tr("像素列"), QStringLiteral("X (mm)"), QStringLiteral("Y (mm)")});
        m_pPoints->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        m_pPoints->setSelectionBehavior(QAbstractItemView::SelectRows);
        pV->addWidget(m_pPoints, 1);
        auto* pBtns = new QHBoxLayout;
        auto* pAdd = new QPushButton(tr("加一行"), pW);
        auto* pDel = new QPushButton(tr("删所选"), pW);
        auto* pPick = new QPushButton(tr("在图上点：填所选行的像素"), pW);
        m_pProjective = new QCheckBox(tr("投影模式（视角倾斜时选，≥4 对）"), pW);
        pBtns->addWidget(pAdd); pBtns->addWidget(pDel); pBtns->addWidget(pPick); pBtns->addStretch(1);
        pV->addLayout(pBtns);
        pV->addWidget(m_pProjective);
        auto addRow = [this] {
            const int r = m_pPoints->rowCount();
            m_pPoints->insertRow(r);
            for (int c = 0; c < 4; ++c) m_pPoints->setItem(r, c, new QTableWidgetItem(QStringLiteral("0")));
            m_pPoints->selectRow(r);
        };
        for (int i = 0; i < 9; ++i) addRow();   // 缺省九行——名字就叫九点
        connect(pAdd, &QPushButton::clicked, this, [addRow] { addRow(); });
        connect(pDel, &QPushButton::clicked, this, [this] { const int r = m_pPoints->currentRow(); if (r >= 0) m_pPoints->removeRow(r); });
        connect(pPick, &QPushButton::clicked, this, [this] {
            if (m_pPoints->currentRow() < 0) { m_pHint->setText(tr("先在表里选一行")); return; }
            m_nPickTarget = 2;
            m_pHint->setText(tr("在右图上点第 %1 行对应的那个点").arg(m_pPoints->currentRow() + 1));
        });
        m_pInputStack->addWidget(pW);
    }
    // ---- 标定板 ----
    {
        auto* pW = new QWidget(pPage);
        auto* pForm = new QFormLayout(pW);
        m_pBoardForm = pForm;  // 20260929 ZJH 编码棋盘格共用这张表单，goTo 里按模式藏行
        auto* pDirRow = new QHBoxLayout;
        m_pImageDir = new QLineEdit(pW); m_pImageDir->setReadOnly(true);
        auto* pPickDir = new QPushButton(tr("选目录…"), pW);
        m_pImageCount = new QLabel(tr("0 张"), pW);
        pDirRow->addWidget(m_pImageDir, 1); pDirRow->addWidget(pPickDir); pDirRow->addWidget(m_pImageCount);
        connect(pPickDir, &QPushButton::clicked, this, [this] {
            const QString strDir = QFileDialog::getExistingDirectory(this, tr("选标定板图集目录"), m_pImageDir->text());
            if (strDir.isEmpty()) return;
            ImageSet set; QString strErr;
            if (!scanImageSet(strDir, &set, &strErr)) { m_pHint->setText(strErr); return; }
            m_pImageDir->setText(set.strDir);
            m_input.lstImagePaths.clear();
            for (const ImageSetEntry& e : set.vecEntries) m_input.lstImagePaths << e.strPath;
            m_pImageCount->setText(tr("%1 张").arg(set.vecEntries.size()));
        });
        pForm->addRow(tr("多姿态板图"), pDirRow);
        auto* pDescrRow = new QHBoxLayout;
        m_pDescr = new QLineEdit(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr"), pW);
        auto* pPickDescr = new QPushButton(tr("浏览…"), pW);
        connect(pPickDescr, &QPushButton::clicked, this, [this] {
            const QString strFile = QFileDialog::getOpenFileName(this, tr("选板描述文件"), abi::expandEnv(QStringLiteral("${HALCONROOT}/calib")),
                                                                 tr("标定板 (*.descr *.cpd);;所有文件 (*)"));
            if (!strFile.isEmpty()) m_pDescr->setText(strFile);
        });
        pDescrRow->addWidget(m_pDescr, 1); pDescrRow->addWidget(pPickDescr);
        pForm->addRow(tr("板描述文件"), pDescrRow);
        m_pDescrRow = pDescrRow;  // 20260929 ZJH 编码棋盘格不要板描述文件，这一行要能藏
        // 20260929 ZJH 编码棋盘格的格距：码里的数字是「格」，乘格距才是毫米
        m_pCellPitch = new QDoubleSpinBox(pW); m_pCellPitch->setRange(0.001, 1000.0); m_pCellPitch->setDecimals(4); m_pCellPitch->setValue(1.0); m_pCellPitch->setSuffix(QStringLiteral(" mm"));
        m_pCellPitch->setToolTip(tr("相邻两个角点的间距，看板上印的标称（BH-CF240 是 1 mm）"));
        pForm->addRow(tr("格距（编码棋盘格）"), m_pCellPitch);
        m_pCamType = new QComboBox(pW);
        m_pCamType->addItems(vision::calibCameraTypes());
        pForm->addRow(tr("镜头型号"), m_pCamType);
        m_pFocus = new QDoubleSpinBox(pW); m_pFocus->setRange(0.1, 1000.0); m_pFocus->setDecimals(3); m_pFocus->setValue(8.0); m_pFocus->setSuffix(QStringLiteral(" mm"));
        m_pMagnification = new QDoubleSpinBox(pW); m_pMagnification->setRange(0.001, 100.0); m_pMagnification->setDecimals(4); m_pMagnification->setValue(1.0);
        m_pPixelUm = new QDoubleSpinBox(pW); m_pPixelUm->setRange(0.1, 100.0); m_pPixelUm->setDecimals(3); m_pPixelUm->setValue(3.45); m_pPixelUm->setSuffix(QStringLiteral(" µm"));
        pForm->addRow(tr("焦距（投影型号）"), m_pFocus);
        pForm->addRow(tr("放大倍率（远心型号）"), m_pMagnification);
        pForm->addRow(tr("像元尺寸"), m_pPixelUm);
        m_pRefPose = new QSpinBox(pW); m_pRefPose->setRange(1, 999); m_pRefPose->setValue(1);
        pForm->addRow(tr("哪一张当工件平面（第几张）"), m_pRefPose);
        m_pOriginDx = new QDoubleSpinBox(pW); m_pOriginDx->setRange(-1e4, 1e4); m_pOriginDx->setDecimals(3); m_pOriginDx->setSuffix(QStringLiteral(" mm"));
        m_pOriginDy = new QDoubleSpinBox(pW); m_pOriginDy->setRange(-1e4, 1e4); m_pOriginDy->setDecimals(3); m_pOriginDy->setSuffix(QStringLiteral(" mm"));
        pForm->addRow(tr("世界原点相对板原点 X"), m_pOriginDx);
        pForm->addRow(tr("世界原点相对板原点 Y"), m_pOriginDy);
        // 20260929 ZJH 测量面高度补偿：标定解出的是板面，生产量的是工件被测面；板与工件平放在同一个面上时差「工件高 − 板厚」。
        // 不补这一段，透视镜头下量出的尺寸整体偏大（被测面更近、像更大）
        m_pPlateThick = new QDoubleSpinBox(pW); m_pPlateThick->setRange(0.0, 1000.0); m_pPlateThick->setDecimals(3); m_pPlateThick->setSuffix(QStringLiteral(" mm"));
        m_pPlateThick->setToolTip(tr("从放置面量到标志点所在板面（含基材）。两项都填 0 = 就在板面上量"));
        m_pPartHeight = new QDoubleSpinBox(pW); m_pPartHeight->setRange(-1000.0, 1000.0); m_pPartHeight->setDecimals(3); m_pPartHeight->setSuffix(QStringLiteral(" mm"));
        m_pPartHeight->setToolTip(tr("从同一放置面量到工件被测面；被测面低于放置面（如凹槽底）填负数"));
        pForm->addRow(tr("标定板厚度"), m_pPlateThick);
        pForm->addRow(tr("工件被测面高度"), m_pPartHeight);
        m_pInputStack->addWidget(pW);
    }
    pLayout->addWidget(m_pInputStack, 1);
    return pPage;
}

// ============================================================================ ③ 计算
QWidget* CalibWizard::buildSolvePage() {
    auto* pPage = new QWidget(this);
    auto* pLayout = new QVBoxLayout(pPage);
    auto* pRun = new QPushButton(tr("开始计算"), pPage);
    connect(pRun, &QPushButton::clicked, this, &CalibWizard::runSolve);
    pLayout->addWidget(pRun);
    m_pSolveText = new QPlainTextEdit(pPage);
    m_pSolveText->setReadOnly(true);
    pLayout->addWidget(m_pSolveText, 1);
    return pPage;
}

// ============================================================================ ④ 校验
QWidget* CalibWizard::buildVerifyPage() {
    auto* pPage = new QWidget(this);
    auto* pLayout = new QVBoxLayout(pPage);
    auto* pHoldout = new QPushButton(tr("留出法校验（标定板：拿没参与解算的图去量）"), pPage);
    connect(pHoldout, &QPushButton::clicked, this, &CalibWizard::runHoldout);
    pLayout->addWidget(pHoldout);
    auto* pRow = new QHBoxLayout;
    m_pNominalMm = new QDoubleSpinBox(pPage); m_pNominalMm->setRange(0.0001, 100000.0); m_pNominalMm->setDecimals(4); m_pNominalMm->setValue(10.0); m_pNominalMm->setSuffix(QStringLiteral(" mm"));
    auto* pPick = new QPushButton(tr("实物校验：在图上点一段已知长度的两端"), pPage);
    m_pCheckPts = new QLabel(tr("还没点"), pPage);
    connect(pPick, &QPushButton::clicked, this, [this] { m_nPickTarget = 3; m_nPickIndex = 0; m_pHint->setText(tr("在右图上点已知长度的起点")); });
    pRow->addWidget(new QLabel(tr("标称长度"), pPage)); pRow->addWidget(m_pNominalMm); pRow->addWidget(pPick); pRow->addWidget(m_pCheckPts, 1);
    pLayout->addLayout(pRow);
    m_pVerifyText = new QPlainTextEdit(pPage);
    m_pVerifyText->setReadOnly(true);
    pLayout->addWidget(m_pVerifyText, 1);
    return pPage;
}

// ============================================================================ ⑤ 保存
QWidget* CalibWizard::buildSavePage() {
    auto* pPage = new QWidget(this);
    auto* pLayout = new QVBoxLayout(pPage);
    m_pSaveText = new QLabel(pPage);
    m_pSaveText->setWordWrap(true);
    pLayout->addWidget(m_pSaveText);
    pLayout->addStretch(1);
    return pPage;
}

void CalibWizard::goTo(int nStep) {
    if (nStep < 0 || nStep >= kSteps) return;
    m_nPickTarget = 0;
    if (nStep == 1) {
        const CalibWizardMode m = mode();  // 当前选的模式
        // 20260929 ZJH 编码棋盘格与标定板共用第 3 张输入页（下标 2）；其余模式按枚举值对页
        const bool bCoded = (m == CalibWizardMode::CodedBoard);
        m_pInputStack->setCurrentIndex(bCoded ? static_cast<int>(CalibWizardMode::Plate) : static_cast<int>(m));
        // 20260929 ZJH 标定板要板描述文件、编码棋盘格要格距，各藏对方那一行（Qt 6.4 起 QFormLayout 能整行藏）
        m_pBoardForm->setRowVisible(m_pDescrRow, !bCoded);
        m_pBoardForm->setRowVisible(m_pCellPitch, bCoded);
    }
    if (nStep == 4) {
        m_pSaveText->setText(tr("将写入 recipes/%1，并写进方案里工位「%2」的标定字段。\n保存后重装工位使之生效（标定不是热更新对象）。\n\n%3")
                                 .arg(calibFileFor(m_strStation), m_strStation, m_outcome.lstSummary.join(QLatin1Char('\n'))));
    }
    m_pSteps->setCurrentIndex(nStep);
    m_pStepTitle->setText(tr("第 %1 步 / %2：%3").arg(nStep + 1).arg(kSteps).arg(tr(kStepTitles[nStep])));
    m_pPrev->setEnabled(nStep > 0);
    m_pNext->setText(nStep == kSteps - 1 ? tr("保存并应用") : tr("下一步"));
    m_pHint->setText(nStep == 1 && !(m_pFrame && m_pFrame->hoImage.IsInitialized())
                         ? tr("这个工位现在没有画面，像素点只能手填（先让工位出一帧再开向导可在图上点）")
                         : QString());
}

bool CalibWizard::collectInput(QString* pErr) {
    m_input.mode = mode();
    switch (m_input.mode) {
    case CalibWizardMode::Scale:
        m_input.dKnownLengthMm = m_pKnownMm->value();
        m_input.dPixelLength = m_pPixelLen->value();
        if (!(m_input.dPixelLength > 0.0)) { if (pErr) *pErr = tr("像素长度还是 0：在图上点两点，或直接填"); return false; }
        break;
    case CalibWizardMode::NPoint: {
        m_input.vecPoints.clear();
        for (int r = 0; r < m_pPoints->rowCount(); ++r) {
            vision::CalibPointPair pr;
            bool bOk[4] = {false, false, false, false};
            pr.dRow = m_pPoints->item(r, 0) ? m_pPoints->item(r, 0)->text().toDouble(&bOk[0]) : 0.0;
            pr.dCol = m_pPoints->item(r, 1) ? m_pPoints->item(r, 1)->text().toDouble(&bOk[1]) : 0.0;
            pr.dXMm = m_pPoints->item(r, 2) ? m_pPoints->item(r, 2)->text().toDouble(&bOk[2]) : 0.0;
            pr.dYMm = m_pPoints->item(r, 3) ? m_pPoints->item(r, 3)->text().toDouble(&bOk[3]) : 0.0;
            if (!(bOk[0] && bOk[1] && bOk[2] && bOk[3])) { if (pErr) *pErr = tr("第 %1 行有不是数字的格子").arg(r + 1); return false; }
            m_input.vecPoints.push_back(pr);
        }
        m_input.bProjective = m_pProjective->isChecked();
        break;
    }
    case CalibWizardMode::Plate:
    case CalibWizardMode::CodedBoard:  // 20260929 ZJH 两种板共用这一组输入；各自专用的那一项两个都收，求解时各取所需
        m_input.strPlateDescr = m_pDescr->text().trimmed();
        m_input.dCellPitchMm = m_pCellPitch->value();
        m_input.dPlateThicknessMm = m_pPlateThick->value();
        m_input.dPartHeightMm = m_pPartHeight->value();
        m_input.setup.strCameraType = m_pCamType->currentText();
        m_input.setup.dFocusMm = m_pFocus->value();
        m_input.setup.dMagnification = m_pMagnification->value();
        m_input.setup.dPixelSizeUm = m_pPixelUm->value();
        m_input.nRefPose = m_pRefPose->value() - 1;
        m_input.dOriginDxMm = m_pOriginDx->value();
        m_input.dOriginDyMm = m_pOriginDy->value();
        if (m_input.lstImagePaths.size() < 3) { if (pErr) *pErr = tr("标定板至少要 3 张图（现在 %1 张）").arg(m_input.lstImagePaths.size()); return false; }
        if (m_input.nRefPose >= m_input.lstImagePaths.size()) { if (pErr) *pErr = tr("「哪一张当工件平面」超出了图的张数"); return false; }
        break;
    }
    m_bSolved = false;
    return true;
}

void CalibWizard::onPixelClicked(double dRow, double dCol) {
    if (m_nPickTarget == 0) return;
    if (m_nPickTarget == 2) {
        const int r = m_pPoints->currentRow();
        if (r >= 0) {
            m_pPoints->item(r, 0)->setText(QString::number(dRow, 'f', 2));
            m_pPoints->item(r, 1)->setText(QString::number(dCol, 'f', 2));
            m_pHint->setText(tr("第 %1 行像素已填 (%2, %3)；选下一行再点").arg(r + 1).arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1));
        }
        m_nPickTarget = 0;
        return;
    }
    m_dPick[m_nPickIndex][0] = dRow;
    m_dPick[m_nPickIndex][1] = dCol;
    if (m_nPickIndex == 0) { m_nPickIndex = 1; m_pHint->setText(tr("再点终点")); return; }
    const double dLen = pixelDistance(m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1]);
    const QString strPts = QStringLiteral("A(%1, %2) B(%3, %4) = %5 px")
                               .arg(m_dPick[0][0], 0, 'f', 1).arg(m_dPick[0][1], 0, 'f', 1).arg(m_dPick[1][0], 0, 'f', 1).arg(m_dPick[1][1], 0, 'f', 1).arg(dLen, 0, 'f', 2);
    if (m_nPickTarget == 1) { m_pPixelLen->setValue(dLen); m_pScalePts->setText(strPts); }
    else { m_pCheckPts->setText(strPts); runLengthCheck(); }
    m_nPickTarget = 0;
    m_pHint->clear();
}

void CalibWizard::runSolve() {
    QString strErr;
    if (!collectInput(&strErr)) { m_pSolveText->setPlainText(strErr); return; }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_pSolveText->setPlainText(tr("正在计算…"));
    QApplication::processEvents();
    m_table = vision::CalibTable();
    m_outcome = solveWizard(m_input, &m_table);
    QApplication::restoreOverrideCursor();
    m_bSolved = m_outcome.bOk;
    m_pSolveText->setPlainText(m_outcome.bOk ? m_outcome.lstSummary.join(QLatin1Char('\n')) : tr("失败：%1").arg(m_outcome.strError));
    m_pHint->setText(m_outcome.bOk ? tr("算成了，下一步可以校验，或直接去保存") : QString());
}

void CalibWizard::runHoldout() {
    // 20260929 ZJH 留出法目前只接圆点标定板（holdoutValidate 走 find_calib_object）；编码棋盘格说清楚，别让人以为按钮坏了
    if (m_input.mode == CalibWizardMode::CodedBoard) { m_pVerifyText->appendPlainText(tr("编码棋盘格暂不支持留出法：请用下面的实物校验")); return; }
    if (m_input.mode != CalibWizardMode::Plate) { m_pVerifyText->appendPlainText(tr("留出法只对标定板模式有意义")); return; }
    if (m_input.lstImagePaths.size() < 4) { m_pVerifyText->appendPlainText(tr("留出法至少要 4 张图（3 张解、1 张量）")); return; }
    vision::CalibPlateInput in;
    in.strPlateDescr = m_input.strPlateDescr; in.setup = m_input.setup; in.nRefPoseIndex = m_input.nRefPose;
    in.dOriginDxMm = m_input.dOriginDxMm; in.dOriginDyMm = m_input.dOriginDyMm;
    // 20260929 ZJH 与第 ③ 步同一套测量面参数（留出法只量内参，这两项不影响它的读数，但输入保持一致）
    in.dPlateThicknessMm = m_input.dPlateThicknessMm; in.dPartHeightMm = m_input.dPartHeightMm;
    try {
        for (const QString& s : m_input.lstImagePaths) { HalconCpp::HImage ho; ho.ReadImage(abi::expandEnv(s).toUtf8().constData()); in.vecImages.push_back(ho); }
    } catch (HalconCpp::HException& e) { m_pVerifyText->appendPlainText(tr("读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()))); return; }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const int nTrain = static_cast<int>(in.vecImages.size()) - std::max(1, static_cast<int>(in.vecImages.size()) / 4);   // 留 1/4（至少 1 张）去量
    const vision::CalibHoldoutResult r = vision::CalibSolver::holdoutValidate(in, nTrain);
    QApplication::restoreOverrideCursor();
    if (!r.bOk) { m_pVerifyText->appendPlainText(tr("留出法失败：%1").arg(r.strError)); return; }
    m_pVerifyText->appendPlainText(tr("留出法：%1 张解、%2 张量（%3 点）——拟合残差 RMS %4 px；留出集 RMS %5 px / 最大 %6 px，RMS %7 mm / 最大 %8 mm。"
                                                  "留出集那个数才是精度；两者差得越远过拟合越重")
                                       .arg(r.nTrainPoses).arg(r.nTestPoses).arg(r.nTestPoints)
                                       .arg(QString::number(r.dFitRmsPx, 'g', 4), QString::number(r.dHoldoutRmsPx, 'g', 4), QString::number(r.dHoldoutMaxPx, 'g', 4),
                                            QString::number(r.dHoldoutRmsMm, 'g', 4), QString::number(r.dHoldoutMaxMm, 'g', 4)));
}

void CalibWizard::runLengthCheck() {
    if (!m_bSolved) { m_pVerifyText->appendPlainText(tr("先在第 ③ 步算出标定")); return; }
    const vision::CalibLengthCheck c = vision::CalibSolver::verifyKnownLength(m_table, m_dPick[0][0], m_dPick[0][1], m_dPick[1][0], m_dPick[1][1], m_pNominalMm->value());
    if (!c.bOk) { m_pVerifyText->appendPlainText(tr("实物校验失败：%1").arg(c.strError)); return; }
    m_pVerifyText->appendPlainText(tr("实物校验：标称 %1 mm，实测 %2 mm，偏差 %3 mm（%4%）")
                                       .arg(QString::number(c.dNominalMm, 'g', 6), QString::number(c.dMeasuredMm, 'g', 6),
                                            QString::number(c.dDeviationMm, 'g', 4), QString::number(c.dRelative * 100.0, 'g', 3)));
}

void CalibWizard::doSave() {
    if (!m_bSolved) { m_pHint->setText(tr("还没算出标定，回第 ③ 步")); return; }
    const QString strRel = calibFileFor(m_strStation);
    QString strErr;
    if (!m_table.save(strRel, &strErr)) { m_pHint->setText(tr("写文件失败：%1").arg(strErr)); return; }
    m_strSavedPath = strRel;
    QZ_LOGI("CalibWizard", QStringLiteral("工位 %1 标定已保存：%2（%3）").arg(m_strStation, strRel, calibWizardModeName(m_input.mode)));
    accept();
}

}
