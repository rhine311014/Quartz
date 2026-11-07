// 20261024 ZJH P2-a2 「新建方案」框（见头文件）
#include "NewSolutionDialog.h"

#include "NewSolution.h"   // buildNewSolution / writeNewSolution / nextFreeName / autoAlignCameras
#include "AsmCreate.h"     // 20261107 ZJH S1 对位方式的目录、上限、悬停说明
#include "RecipeDoc.h"     // vision::flowDirOf：缺省方案名避开已有的流程
#include "Solution.h"      // vision::Solution：搭出来的方案
#include "Theme.h"         // 红字、次要色、提醒色
#include "IconNames.h"     // 20261028 ZJH P3-b：按钮图标名（加一行、去掉一行）
#include "Icons.h"         // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"  // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）
#include "UiMetrics.h"      // 20261104 ZJH P4：小签的边距 / 间隔取刻度令牌
#include "WrapLayout.h"     // 20261104 ZJH P4：小签一排排不下就折行

#include <QComboBox>
#include <QDir>
#include <QFrame>               // 20261104 ZJH P4：相机小签
#include <QStandardItemModel>   // 20261104 ZJH P4：「＋ 加相机 ▾」列表里本行已有的那项灰掉
#include <QToolButton>          // 20261104 ZJH P4：小签上的 ×
#include <QSignalBlocker>   // 20261102 ZJH P4-2：程序化设缺省来源不发信号
#include <algorithm>        // 20261102 ZJH P4-2：std::clamp
#include <QFileDialog>   // 20261102 ZJH P4-2：选图片文件夹 / 选图片
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

constexpr int kKindWidth = 96;    // 20261024 ZJH 「类型」列宽（表头与各行对齐）
constexpr int kNameWidth = 170;   // 20261024 ZJH 「名字」列宽
constexpr int kMinCameras = 1;    // 20261104 ZJH P4：检测工位至少一台相机（同原来台数框的下限）
constexpr int kMaxCameras = 8;    // 20261104 ZJH P4：最多 8 台（同原来台数框的上限）
constexpr int kRoleEmptySlot = Qt::UserRole + 1;   // 20261104 ZJH P4：「＋ 加相机 ▾」里「空着（之后再接）」那一项的标记（UserRole 放相机名）

// 20261024 ZJH 目录里某种后缀的文件名去掉后缀（缺省名字避开已有的方案 / 配方；目录不在交回空）
QStringList stemsIn(const QString& strDir, const QString& strSuffix) {
    QStringList lstStems;   // 20261024 ZJH 结果
    for (const QString& strFile : QDir(strDir).entryList({QStringLiteral("*") + strSuffix}, QDir::Files)) {   // 20261024 ZJH 逐个文件
        lstStems << strFile.left(strFile.size() - strSuffix.size());   // 20261024 ZJH 去后缀
    }
    return lstStems;   // 20261024 ZJH 交回
}

// 20261024 ZJH 一行文字标签：纯文本、自动折行、给了颜色就上色（说明用次要色、提醒用警示色、拒绝用红）
QLabel* makeNote(const QString& strText, const QColor& color, QWidget* pParent) {
    auto* pLabel = new QLabel(strText, pParent);   // 20261024 ZJH 标签
    pLabel->setTextFormat(Qt::PlainText);          // 20261024 ZJH 名字来自用户输入：不当富文本解析
    pLabel->setWordWrap(true);                     // 20261024 ZJH 长句折行（框不被撑宽）
    if (color.isValid()) pLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));   // i18n: skip（样式）
    return pLabel;   // 20261024 ZJH 交回
}

// 20261107 ZJH S1 对位行的方式下拉：三种方式（数据 = 键、悬停 = 各自生成什么），缺省对治具上的固定 Mark（主控 11-07 定）
void fillAlignModeCombo(QComboBox* pCombo) {
    for (const assembly::AsmChoice& c : assembly::asmAlignModeChoices()) {   // 20261107 ZJH 目录里的三种
        assembly::AsmAlignMode e = assembly::AsmAlignMode::Custom;          // 20261107 ZJH 这一项的方式
        assembly::asmAlignModeFromKey(c.strId, &e);                         // 20261107 ZJH 键 → 方式
        pCombo->addItem(c.strLabel, c.strId);                               // 20261107 ZJH 显示名 + 键
        pCombo->setItemData(pCombo->count() - 1, assembly::asmAlignModeTip(e), Qt::ToolTipRole);   // 20261107 ZJH 展开时悬停看各自生成什么
    }
    pCombo->setCurrentIndex(pCombo->findData(QStringLiteral("fixture")));   // 20261107 ZJH 缺省对治具上的固定 Mark
    pCombo->setToolTip(pCombo->currentData(Qt::ToolTipRole).toString());   // 20261107 ZJH 收着时悬停看当前这种
}

// 20261107 ZJH 下拉此刻选的对位方式（认不得按自定义：newStationRowProblem 会拒）
assembly::AsmAlignMode alignModeOf(const QComboBox* pCombo) {
    assembly::AsmAlignMode e = assembly::AsmAlignMode::Custom;           // 20261107 ZJH 缺省自定义
    assembly::asmAlignModeFromKey(pCombo->currentData().toString(), &e);   // 20261107 ZJH 键 → 方式
    return e;   // 20261107 ZJH 交回
}

}  // namespace

// 20261031 ZJH 构造：方案名与配方名表单、工位表（标题、表头、滚动行区）、提醒与红字、按钮行，起始带一行检测工位
NewSolutionDialog::NewSolutionDialog(const QJsonObject& oCameraCatalog, const QString& strRecipeDir, CreateFn fnCreate, QWidget* pParent)
    : QDialog(pParent), m_oCameraCatalog(oCameraCatalog), m_lstKnownCameras(oCameraCatalog.keys()), m_strRecipeDir(strRecipeDir), m_fnCreate(std::move(fnCreate)) {
    setWindowTitle(tr("新建方案"));                       // 20261024 ZJH 标题
    resize(760, 500);                                      // 20261024 ZJH 工位表要宽一点（类型 + 名字 + 相机 / 对位方式）
    const ThemeTokens& t = Theme::instance().tokens();     // 20261024 ZJH 红字、次要色、提醒色
    auto* pOuter = new QVBoxLayout(this);                  // 20261024 ZJH 自上而下：名字 → 工位表 → 说明 → 按钮

    // 20261024 ZJH ① 方案名、第一个配方名：缺省给「方案N」「配方N」里第一个没被占的（重名一点「新建」就会被拒）
    auto* pForm = new QFormLayout();   // 20261024 ZJH 两行表单
    m_pSolution = new QLineEdit(nextFreeName(tr("方案"), stemsIn(vision::flowDirOf(strRecipeDir), QStringLiteral(".flow.json"))), this);   // 20261024 ZJH 方案名
    m_pSolution->setToolTip(tr("方案 = 工位 + 工具流程 + 相机 + 标定 + PLC，一个项目一份；名字就是流程文件名"));  // 20261031 ZJH 悬停说明方案包含什么、名字就是流程文件名
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：方案 / 配方两层的说明收进字段名「方案名」后面的 ⓘ（原来是工位表下面一段常驻小字，原字原样）
    pForm->addRow(withInfoTip(buddyLabel(tr("方案名"), m_pSolution, this),   // 20261028 ZJH P3-h 评审 3：字段名带伙伴（同原来 addRow(字串, 字段)）
                              tr("方案 = 工位 + 工具流程 + 相机 + 标定 + PLC：一个项目建一次。以后来新尺寸不用再建方案，在顶栏配方下拉里点「新建配方…」就行。"
                                 "目录里没有的相机名先记成模拟相机，到图像源里再选真相机。"), this),
                  m_pSolution);
    m_pRecipe = new QLineEdit(nextFreeName(tr("配方"), stemsIn(strRecipeDir, QStringLiteral(".recipe.json"))), this);   // 20261024 ZJH 第一个配方名
    m_pRecipe->setToolTip(tr("配方 = 一个产品尺寸的全部参数与模板；来新尺寸时在顶栏配方下拉里点「新建配方…」"));  // 20261031 ZJH 悬停说明配方是什么（20261102 ZJH 第 1 刀 P1d：「配方…」按钮早只剩图标）
    pForm->addRow(tr("第一个配方"), m_pRecipe);  // 20261031 ZJH 第一个配方名一行
    pOuter->addLayout(pForm);               // 20261031 ZJH 两行表单放到最上面

    // 20261024 ZJH ② 工位表：标题 + 「再加一个」、表头、各行（行多了滚动）
    auto* pTitleRow = new QHBoxLayout();                            // 20261024 ZJH 标题行
    m_pRowsTitle = makeNote(QString(), QColor(), this);             // 20261024 ZJH 「工位（N 个……）」，syncRows 填
    pTitleRow->addWidget(m_pRowsTitle, 1);                    // 20261031 ZJH 标题占满左边，把按钮挤到右边
    m_pAddRow = new QPushButton(tr("再加一个工位"), this);          // 20261024 ZJH 加一行；20261028 ZJH P3-b：字里去掉了 ＋
    m_pAddRow->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    m_pAddRow->setAutoDefault(false);                               // 20261024 ZJH 回车不点它
    connect(m_pAddRow, &QPushButton::clicked, this, [this] { addRow(); });   // 20261024 ZJH 点了：加一行
    pTitleRow->addWidget(m_pAddRow);                       // 20261031 ZJH 「再加一个工位」放在标题行右端
    pOuter->addLayout(pTitleRow);                        // 20261031 ZJH 标题行放进外层竖排
    auto* pHead = new QHBoxLayout();                       // 20261024 ZJH 表头（列宽与各行一致）
    auto* pHeadKind = new QLabel(tr("类型"), this);        // 20261024 ZJH 第 1 列
    pHeadKind->setFixedWidth(kKindWidth);                // 20261031 ZJH 定宽，与各行的类型列对齐
    auto* pHeadName = new QLabel(tr("名字"), this);        // 20261024 ZJH 第 2 列
    pHeadName->setFixedWidth(kNameWidth);                // 20261031 ZJH 定宽，与各行的名字列对齐
    pHead->addWidget(pHeadKind);  // 20261031 ZJH 表头第 1 列
    pHead->addWidget(pHeadName);  // 20261031 ZJH 表头第 2 列
    pHead->addWidget(new QLabel(tr("相机 / 对位方式"), this), 1);   // 20261024 ZJH 第 3 列（占余下的宽；20261107 ZJH S1 对位行是对位方式 + Mark 数）
    pOuter->addLayout(pHead);     // 20261031 ZJH 表头放进外层竖排
    m_pScroll = new QScrollArea(this);                     // 20261024 ZJH 行多了滚动（setWidget 只调这一次）
    m_pScroll->setWidgetResizable(true);                   // 20261024 ZJH 行区随框宽
    m_pScroll->setFrameShape(QFrame::NoFrame);             // 20261024 ZJH 不要框线
    auto* pRowsHost = new QWidget(m_pScroll);              // 20261024 ZJH 各行的宿主
    m_pRowsLay = new QVBoxLayout(pRowsHost);               // 20261031 ZJH 行区的竖排，各行挂在它上面
    m_pRowsLay->setContentsMargins(0, 0, 0, 0);            // 20261031 ZJH 行区贴边，不留外边距
    m_pRowsLay->addStretch(1);                             // 20261024 ZJH 行插在弹簧之前（行少时靠上）
    m_pScroll->setWidget(pRowsHost);                       // 20261031 ZJH 行区交给滚动区
    pOuter->addWidget(m_pScroll, 1);                       // 20261031 ZJH 工位表占掉竖向的剩余空间
    // 20261024 ZJH 加了行、滚动范围变了：滚到刚加的那一行（删了行目标就清掉，不跟着滚）
    connect(m_pScroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this] {
        if (m_pScrollTarget) m_pScroll->ensureWidgetVisible(m_pScrollTarget);   // 20261024 ZJH 还在：滚到它
    });

    // 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条「没有先用图片文件夹调的选项」）：② 之后一行「图像来源」——相机 / 图片文件夹 / 单张图片；
    // 选文件夹或图片当场弹选择框，路径写在后面；建好的检测工位图像源带上来源与路径
    // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件」）：对位工位名下每个位置工位也带上（原来对位不受影响、一律相机）
    auto* pSrcRow = new QHBoxLayout();                       // 20261102 ZJH 横排：字段名 | 下拉 | 路径 | 选…
    m_pSource = new QComboBox(this);                         // 20261102 ZJH 来源下拉
    m_pSource->addItems({tr("相机"), tr("图片文件夹"), tr("单张图片")});   // 20261102 ZJH 0 相机 / 1 图片文件夹 / 2 单张图片（次序与 onCreate 的取值一一对应）
    m_pSource->setCurrentIndex(1);                           // 20261102 ZJH 缺省图片文件夹（开框的人报找到真相机再改成相机：setCameraFound）
    // 20261104 ZJH P5-5：悬停与 ⓘ 改说对位也生效
    m_pSource->setToolTip(tr("工位先从哪儿取图：相机；或者先用图片文件夹 / 单张图片调（不用开相机）。建好后检测在图像源里、对位在「① 拍照位置」的卡上随时改"));   // 20261102 ZJH 悬停说明
    pSrcRow->addWidget(withInfoTip(buddyLabel(tr("图像来源"), m_pSource, this),
                                   tr("对表里每个工位生效：检测工位的每个图像源、对位工位的每个拍照位置都按这里取图。"
                                      "相机下拉里的「模拟相机」是没有真相机时先占位的，到图像源里再选真相机。"), this));   // 20261102 ZJH 字段名后面的 ⓘ
    pSrcRow->addWidget(m_pSource);                           // 20261102 ZJH 下拉
    m_pSourcePath = makeNote(QString(), t.colorTextDim, this);   // 20261102 ZJH 选好的路径（次要色；syncSource 填）
    m_pSourcePath->setWordWrap(false);                       // 20261102 ZJH 一行（长路径中间省略，全文在悬停里）
    pSrcRow->addWidget(m_pSourcePath, 1);                    // 20261102 ZJH 路径占余下的宽
    m_pSourcePick = new QPushButton(tr("选…"), this);        // 20261102 ZJH 重选文件夹 / 图片
    m_pSourcePick->setAutoDefault(false);                    // 20261102 ZJH 回车不点它
    pSrcRow->addWidget(m_pSourcePick);                       // 20261102 ZJH 放在最右
    pOuter->addLayout(pSrcRow);                              // 20261102 ZJH 来源一行放在工位表下面
    // 20261102 ZJH 用户换了来源：记下亲手选过；选文件夹 / 图片当场弹选择框（程序化的缺省设置挡了信号，不会走到这里）
    connect(m_pSource, &QComboBox::currentIndexChanged, this, [this](int nIndex) {
        m_bSourceTouched = true;              // 20261102 ZJH 亲手选过
        // 20261104 ZJH P5-5 评审 M3：换了种类先丢掉原来的路径（文件夹换成单张图片再取消，建出来 source=file、imageFile=目录——对位位置工位也吃它了）
        m_strSourcePath.clear();
        syncSource();                         // 20261102 ZJH 先按新来源显隐
        if (nIndex != 0) pickSourcePath();    // 20261102 ZJH 文件夹 / 图片：当场选路径
    });
    connect(m_pSourcePick, &QPushButton::clicked, this, [this] { pickSourcePath(); });   // 20261102 ZJH 点「选…」：重选
    syncSource();                                            // 20261102 ZJH 按缺省来源摆一遍

    // 20261024 ZJH ③ 说明、产线在跑的提醒、拒绝原因（红字）——20261028 ZJH P3-h：说明挪进上面「方案名」后面的 ⓘ
    m_pRunning = makeNote(tr("产线正在跑：点「新建」后会停线，切到新方案。"), t.colorWarnText, this);   // 20261024 ZJH 在跑的提醒
    m_pRunning->hide();                                    // 20261024 ZJH 开框的人说在跑才露
    pOuter->addWidget(m_pRunning);  // 20261031 ZJH 在跑提醒放在工位表下面
    m_pError = makeNote(QString(), t.colorNgText, this);   // 20261024 ZJH 拒绝原因
    m_pError->hide();                                      // 20261024 ZJH 拒了才露
    pOuter->addWidget(m_pError);          // 20261031 ZJH 红字行放在提醒下面

    // 20261024 ZJH ④ 取消 / 新建。评审次要：不设默认按钮——在名字格里敲回车不该写盘、停线切方案
    auto* pButtons = new QHBoxLayout();   // 20261024 ZJH 按钮行（靠右）
    pButtons->addStretch(1);              // 20261031 ZJH 弹簧把按钮顶到右边
    m_pCancel = new QPushButton(tr("取消"), this);  // 20261031 ZJH 「取消」按钮
    m_pCancel->setAutoDefault(false);                                     // 20261024 ZJH 回车不点它
    connect(m_pCancel, &QPushButton::clicked, this, &QDialog::reject);    // 20261024 ZJH 取消：什么都不写
    pButtons->addWidget(m_pCancel);               // 20261031 ZJH 「取消」放进按钮行
    m_pCreate = new QPushButton(tr("新建"), this);  // 20261031 ZJH 「新建」按钮
    m_pCreate->setAutoDefault(false);                                     // 20261024 ZJH 回车不点它（只认点）
    connect(m_pCreate, &QPushButton::clicked, this, [this] { onCreate(); });   // 20261024 ZJH 新建：搭 + 落盘
    pButtons->addWidget(m_pCreate);               // 20261031 ZJH 「新建」放在最右
    pOuter->addLayout(pButtons);                  // 20261031 ZJH 按钮行放到最下面

    addRow();   // 20261024 ZJH 至少一行（缺省一个检测工位）
}

// 20261102 ZJH P4-2：缺省来源（见头文件）
void NewSolutionDialog::setCameraFound(bool bFound) {
    if (m_bSourceTouched) return;                 // 20261102 ZJH 用户亲手选过：不动
    const QSignalBlocker block(m_pSource);        // 20261102 ZJH 程序化设缺省：不算用户选、不弹选择框
    m_pSource->setCurrentIndex(bFound ? 0 : 1);   // 20261102 ZJH 找到真相机 = 相机，否则 = 图片文件夹
    syncSource();                                 // 20261102 ZJH 按新来源显隐
}

// 20261102 ZJH P4-2：按来源显隐路径与「选…」，路径写进标签（长路径中间省略、全文进悬停；没选写一句去哪儿还能选）
void NewSolutionDialog::syncSource() {
    const bool bCamera = m_pSource->currentIndex() == 0;   // 20261102 ZJH 相机来源
    m_pSourcePath->setVisible(!bCamera);                   // 20261102 ZJH 相机不要路径
    m_pSourcePick->setVisible(!bCamera);                   // 20261102 ZJH 相机不要「选…」
    if (m_strSourcePath.isEmpty()) {                       // 20261102 ZJH 还没选
        m_pSourcePath->setText(tr("（还没选：点「选…」，建好后也能在图像源里选）"));   // 20261102 ZJH 说去哪儿选
        m_pSourcePath->setToolTip(QString());              // 20261102 ZJH 没有全文可看
        return;                                            // 20261102 ZJH 摆完
    }
    m_pSourcePath->setText(m_pSourcePath->fontMetrics().elidedText(m_strSourcePath, Qt::ElideMiddle, 360));   // 20261102 ZJH 长路径中间省略（框不被撑宽）
    m_pSourcePath->setToolTip(m_strSourcePath);            // 20261102 ZJH 全文
}

// 20261102 ZJH P4-2：弹选择框——图片文件夹选目录、单张图片选文件；口子注入时交给口子（用例免弹）。没选（取消）不动原来的
void NewSolutionDialog::pickSourcePath() {
    const int nIndex = m_pSource->currentIndex();   // 20261102 ZJH 此刻的来源
    if (nIndex == 0) return;                         // 20261102 ZJH 相机来源不选路径
    const bool bFolder = nIndex == 1;                // 20261102 ZJH 图片文件夹 = 选目录
    QString strPicked;                               // 20261102 ZJH 选到的
    if (m_fnPickPath) {                              // 20261102 ZJH 用例口子
        strPicked = m_fnPickPath(bFolder, m_strSourcePath);   // 20261102 ZJH 口子替真框
    } else if (bFolder) {                            // 20261102 ZJH 真弹：选目录框
        strPicked = QFileDialog::getExistingDirectory(this, tr("选图片文件夹"), m_strSourcePath);   // 20261102 ZJH 从此刻的路径起选
    } else {                                         // 20261102 ZJH 真弹：选图片文件框（过滤器同图像源的「图片路径」）
        strPicked = QFileDialog::getOpenFileName(this, tr("选图片"), m_strSourcePath, tr("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));   // 20261102 ZJH 常见图像格式
    }
    if (!strPicked.isEmpty()) m_strSourcePath = strPicked;   // 20261102 ZJH 选了才换（取消留着原来的）
    syncSource();                                            // 20261102 ZJH 路径写进标签
}

// 20261102 ZJH P4-2：相机下拉里显示的字——目录里品牌是 Sim 的写「模拟相机（名字）」（原来只写 Sim1，现场不知道是什么），其余写名字
QString NewSolutionDialog::cameraLabel(const QString& strName) const {
    const QString strBrand = m_oCameraCatalog.value(strName).toObject().value(QStringLiteral("brand")).toString();   // 20261102 ZJH 目录里的品牌
    if (strBrand.compare(QStringLiteral("Sim"), Qt::CaseInsensitive) == 0) return tr("模拟相机（%1）").arg(strName);   // 20261102 ZJH 模拟相机
    return strName;   // 20261102 ZJH 真相机：名字
}

// 20261031 ZJH 开框的人告诉本框产线在不在跑，决定露不露提醒
void NewSolutionDialog::setLineRunning(bool bRunning) {
    m_pRunning->setVisible(bRunning);   // 20261024 ZJH 在跑才提醒
}

// 20261024 ZJH 用例入口：越界交回空指针
QComboBox* NewSolutionDialog::rowKind(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pKind : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QLineEdit* NewSolutionDialog::rowName(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pName : nullptr; }
// 20261104 ZJH P4 用例入口：越界交回空指针
QComboBox* NewSolutionDialog::rowAddCamera(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pAddCam : nullptr; }
// 20261104 ZJH P4 用例入口：越界交回 0
int NewSolutionDialog::rowChipCount(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? static_cast<int>(m_vecRows.at(nRow).vecChips.size()) : 0; }
// 20261104 ZJH P4 用例入口：检测行 = 「新建」时交的那几台；对位行（小签藏着）按本行单独起名；越界交空
QStringList NewSolutionDialog::rowChipCameras(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return {};                         // 20261104 ZJH 越界
    if (m_vecRows.at(nRow).pKind->currentIndex() != 1) return inspectionCamerasOfRow(nRow);   // 20261104 ZJH 检测行：与「新建」同一条路
    QStringList lstSlots;                                                         // 20261104 ZJH 对位行藏着的小签
    for (const Chip& chip : m_vecRows.at(nRow).vecChips) lstSlots << chip.strCamera;   // 20261104 ZJH 逐个
    return slotCamerasOf(lstSlots, m_lstKnownCameras, {}, tr("相机"));            // 20261104 ZJH 单独起名（换回检测时 syncRows 照全表重起）
}
// 20261104 ZJH P4 用例入口：越界交空
QString NewSolutionDialog::rowChipText(int nRow, int nChip) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return {};                           // 20261104 ZJH 行越界
    const QVector<Chip>& vec = m_vecRows.at(nRow).vecChips;                          // 20261104 ZJH 这一行的小签
    return (nChip >= 0 && nChip < vec.size()) ? vec.at(nChip).pText->text() : QString();   // 20261104 ZJH 小签上的字
}
// 20261104 ZJH P4 用例入口：越界交空指针
QToolButton* NewSolutionDialog::rowChipRemove(int nRow, int nChip) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return nullptr;                      // 20261104 ZJH 行越界
    const QVector<Chip>& vec = m_vecRows.at(nRow).vecChips;                          // 20261104 ZJH 这一行的小签
    return (nChip >= 0 && nChip < vec.size()) ? vec.at(nChip).pRemove : nullptr;    // 20261104 ZJH ×
}
// 20261031 ZJH 用例入口：越界交回空指针
QComboBox* NewSolutionDialog::rowAlignMode(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pAlignMode : nullptr; }   // 20261107 ZJH S1
// 20261107 ZJH S1 用例入口：越界交回空指针
QSpinBox* NewSolutionDialog::rowMarks(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pMarks : nullptr; }
// 20261107 ZJH S1 用例入口：越界交回空指针
QSpinBox* NewSolutionDialog::rowAlignCameraCount(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pAlignCamCount : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QLabel* NewSolutionDialog::rowAlignCameras(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pAlignCams : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QPushButton* NewSolutionDialog::rowRemove(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pRemove : nullptr; }

// 20261031 ZJH 工位表加一行：类型、名字、相机或拍照位置、去掉按钮，缺省检测、名字与相机取没被占的
void NewSolutionDialog::addRow() {
    Row row;                                         // 20261024 ZJH 新的一行
    row.pRow = new QWidget(this);                    // 20261024 ZJH 整行（插进行区时换父）
    auto* pLay = new QHBoxLayout(row.pRow);          // 20261024 ZJH 横排：类型 | 名字 | 相机或位置 | 去掉
    pLay->setContentsMargins(0, 0, 0, 0);            // 20261031 ZJH 行内贴边，与表头对齐
    row.pKind = new QComboBox(row.pRow);             // 20261024 ZJH 类型
    row.pKind->addItems({tr("检测"), tr("对位")});   // 20261024 ZJH 0 检测 / 1 对位
    row.pKind->setFixedWidth(kKindWidth);        // 20261031 ZJH 定宽，与表头类型列对齐
    pLay->addWidget(row.pKind);                  // 20261031 ZJH 类型放在最左
    row.strAutoName = nextFreeName(tr("工位"), rowNames(nullptr));   // 20261024 ZJH 缺省名：工位N 里没被占的
    row.pName = new QLineEdit(row.strAutoName, row.pRow);             // 20261024 ZJH 名字
    row.pName->setFixedWidth(kNameWidth);            // 20261031 ZJH 定宽，与表头名字列对齐
    pLay->addWidget(row.pName);                      // 20261031 ZJH 名字放在类型右边
    // 20261104 ZJH 调机界面重排 P4（设计 §4 P4，原型对照块 14）：检测的相机区 = 一排小签 +「＋ 加相机 ▾」（换行排布：台数多了折到下一排，不把框撑宽）。
    // 替代原来的「相机格（可输入、顿号隔开多台）+ 台数框」：台数 = 小签个数；补的相机不再自动起名，要几台就加几个（选目录里的、或「空着」先占位）
    row.pCams = new QWidget(row.pRow);                         // 20261104 ZJH 相机区
    row.pCams->setObjectName(QStringLiteral("newSolCameras"));  // 20261104 ZJH 用例 / 样式按名字找
    auto* pWrap = new WrapLayout(row.pCams, uiTokens().nSpace1, uiTokens().nSpace1);   // 20261104 ZJH 小签与小签横竖都隔 4（刻度令牌）
    pWrap->setContentsMargins(0, 0, 0, 0);                     // 20261104 ZJH 贴边，与左边的名字格对齐
    row.pAddCam = new QComboBox(row.pCams);                    // 20261104 ZJH 「＋ 加相机 ▾」
    row.pAddCam->setObjectName(QStringLiteral("newSolAddCamera"));   // 20261104 ZJH 用例按名字找
    row.pAddCam->setEditable(true);                            // 20261104 ZJH 可编辑：目录里没有的名字直接打（原来相机格能打新名字，这条路留着）
    row.pAddCam->setInsertPolicy(QComboBox::NoInsert);         // 20261104 ZJH 打的名字回车不塞进列表（列表只放目录里的与「空着」）
    row.pAddCam->setCompleter(nullptr);                        // 20261104 ZJH 不自动补全（打「C」不该被补成「C1」再回车就加成 C1）
    row.pAddCam->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261104 ZJH 宽按最小字数算（长相机名不把行撑宽）
    row.pAddCam->setMinimumContentsLength(10);                 // 20261104 ZJH 约 10 个字宽（「模拟相机（Sim1）」放得下）
    for (const QString& strKnown : m_lstKnownCameras) row.pAddCam->addItem(cameraLabel(strKnown), strKnown);   // 20261104 ZJH 可选的 = 相机目录（显示标签、数据存名字，同 P4-2）
    row.pAddCam->addItem(tr("空着（之后再接）"));               // 20261104 ZJH 先占一个位：建成模拟相机，之后在图像源里接真相机
    row.pAddCam->setItemData(row.pAddCam->count() - 1, true, kRoleEmptySlot);   // 20261104 ZJH 标记这一项是「空着」（它没有相机名）
    // 20261104 ZJH 没选、没打字时显示的提示（原型「＋ 加相机 ▾」）：字里不放符号（P3-b：图标走 Icons.h），「＋」挂成编辑框左边的加号图标，「▾」就是下拉自己的箭头
    row.pAddCam->lineEdit()->setPlaceholderText(tr("加相机"));
    row.pAddCam->lineEdit()->addAction(themedIcon(QString::fromLatin1(icons::kAdd)), QLineEdit::LeadingPosition);   // 20261104 ZJH 左边的加号（只是标识，点它不做事）
    resetAddBox(row.pAddCam);                                  // 20261104 ZJH 起始不选中任何一项（显示提示字）
    pWrap->addWidget(row.pAddCam);                             // 20261104 ZJH 下拉排在各小签后面（小签插在它前面）
    pLay->addWidget(row.pCams, 1);                             // 20261104 ZJH 相机区占掉本行余下的宽
    // 20261107 ZJH S1（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：对位行把「拍照位置数」
    // 换成「对位方式」下拉 +「Mark 数」+ 相机台数。缺省对治具上的固定 Mark、2 个 Mark（主控定）；相机台数缺省跟着 Mark 数（一个点一台，同原来按点分），
    // 用户改过就不再跟（1 台 = 几个 Mark 一次拍完：现场相机数现场选）
    row.pAlignMode = new QComboBox(row.pRow);        // 20261107 ZJH 对位方式
    fillAlignModeCombo(row.pAlignMode);              // 20261107 ZJH 三种方式、缺省对治具
    pLay->addWidget(row.pAlignMode);                 // 20261107 ZJH 放在名字右边（与相机二选一显示）
    row.pMarks = new QSpinBox(row.pRow);             // 20261107 ZJH Mark 数
    row.pMarks->setRange(1, assembly::asmAlignMaxMarks(assembly::AsmAlignMode::Fixture));   // 20261107 ZJH 1–这种方式的上限
    row.pMarks->setValue(2);                         // 20261107 ZJH 缺省 2 个 Mark（用户的产品就是两个 Mark）
    row.pMarks->setSuffix(tr(" 个 Mark"));           // 20261107 ZJH 数字后面带单位
    row.pMarks->setToolTip(tr("产品上有几个 Mark：一个 Mark 一个点（对基准一行「目标+对象」，另两种一行目标 + 一行对象）"));   // 20261107 ZJH 悬停说一个 Mark 生成几行
    pLay->addWidget(row.pMarks);                     // 20261107 ZJH Mark 数
    row.pAlignCamCount = new QSpinBox(row.pRow);     // 20261107 ZJH 相机台数
    row.pAlignCamCount->setRange(1, row.pMarks->value());   // 20261107 ZJH 1–Mark 数（多了用不上）
    row.pAlignCamCount->setValue(row.pMarks->value());      // 20261107 ZJH 缺省一个点一台（同原来按点分）
    row.pAlignCamCount->setSuffix(tr(" 台相机"));    // 20261107 ZJH 数字后面带单位
    row.pAlignCamCount->setToolTip(tr("这个工位用几台相机：Mark 按相机轮流分（1 台 = 几个 Mark 一次拍完）；先挑目录里空着的，不够起新名字（先记成模拟相机）"));   // 20261107 ZJH 悬停说怎么分、从哪挑
    pLay->addWidget(row.pAlignCamCount);             // 20261107 ZJH 相机台数
    {   // 20261107 ZJH 三个控件的联动：方式换了 Mark 数上限跟着；Mark 数换了相机台数上限跟着、没改过的台数也跟着
        QComboBox* pMode = row.pAlignMode;           // 20261107 ZJH 拷指针给槽里用（不捕获整行：行会删、下标会变）
        QSpinBox* pMarks = row.pMarks;
        QSpinBox* pCams = row.pAlignCamCount;
        connect(pMode, &QComboBox::currentIndexChanged, this, [this, pMode, pMarks] {   // 20261107 ZJH 换了方式
            pMode->setToolTip(pMode->currentData(Qt::ToolTipRole).toString());           // 20261107 ZJH 悬停换成这一种的说明
            pMarks->setMaximum(std::max(1, assembly::asmAlignMaxMarks(alignModeOf(pMode))));   // 20261107 ZJH 上限跟着方式（超了 QSpinBox 自己钳）
            syncRows();                                                                  // 20261107 ZJH 重分相机
        });
        connect(pMarks, &QSpinBox::valueChanged, this, [this, pCams](int n) {           // 20261107 ZJH 换了 Mark 数
            pCams->setProperty("syncing", true);                                         // 20261107 ZJH 下面是程序化改台数：不算用户改过
            pCams->setMaximum(n);                                                        // 20261107 ZJH 台数上限 = Mark 数
            if (!pCams->property("camTouched").toBool()) pCams->setValue(n);             // 20261107 ZJH 没改过：跟着（一个点一台）
            pCams->setProperty("syncing", false);
            syncRows();                                                                  // 20261107 ZJH 重分相机
        });
        connect(pCams, &QSpinBox::valueChanged, this, [this, pCams] {                   // 20261107 ZJH 换了台数
            if (!pCams->property("syncing").toBool()) pCams->setProperty("camTouched", true);   // 20261107 ZJH 用户亲手改的：之后不再跟 Mark 数
            syncRows();                                                                  // 20261107 ZJH 重分相机
        });
    }
    row.pAlignCams = makeNote(QString(), QColor(), row.pRow);   // 20261024 ZJH 对位：按点分到的相机（syncRows 填）
    pLay->addWidget(row.pAlignCams, 1);  // 20261031 ZJH 按点分到的相机占掉本行余下的宽
    row.pRemove = new QPushButton(row.pRow);                         // 20261028 ZJH P3-b：只有图标（原 ✕ 字）
    row.pRemove->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-b：关闭 / 移除图标
    row.pRemove->setIconSize(QSize(16, 16));                                 // 20261028 ZJH 16 逻辑像素
    row.pRemove->setToolTip(tr("去掉这个工位"));           // 20261031 ZJH 悬停说明这颗按钮做什么
    row.pRemove->setAccessibleName(row.pRemove->toolTip());                  // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    row.pRemove->setAutoDefault(false);              // 20261024 ZJH 回车不点它
    row.pRemove->setFixedWidth(32);                  // 20261031 ZJH 定宽小按钮
    pLay->addWidget(row.pRemove);                    // 20261031 ZJH 「去掉」放在最右
    QWidget* pRowWidget = row.pRow;                  // 20261024 ZJH 信号里按整行认（行会被删、下标会变）
    connect(row.pKind, &QComboBox::currentIndexChanged, this, [this, pRowWidget] { onKindChanged(pRowWidget); });   // 20261024 ZJH 换类型
    // 20261104 ZJH P4：「＋ 加相机 ▾」里点了一项 / 打了名字回车（Qt 自己的回车处理先接：打的字正好是列表里一项时它先发 activated，到这里字已清空）
    connect(row.pAddCam, &QComboBox::activated, this, [this, pRowWidget](int nIndex) { onAddPicked(pRowWidget, nIndex); });
    connect(row.pAddCam->lineEdit(), &QLineEdit::returnPressed, this, [this, pRowWidget] { onAddTyped(pRowWidget); });
    connect(row.pRemove, &QPushButton::clicked, this, [this, pRowWidget] { removeRow(pRowWidget); });   // 20261024 ZJH 去掉这一行
    // 20261104 ZJH P4：缺省一个小签——目录里还没被检测行占的第一台（同原来缺省相机的挑法）；都占了（或目录是空的）就「空着」，名字 syncRows 起（同原来起的新名字）
    QString strCam;                                       // 20261024 ZJH 缺省相机（空 = 空着）
    const QStringList lstTaken = inspectionCameras();     // 20261024 ZJH 已有检测行占的（本行还没进表）
    for (const QString& strKnown : m_lstKnownCameras) {   // 20261024 ZJH 按目录顺序找
        if (!lstTaken.contains(strKnown)) { strCam = strKnown; break; }   // 20261024 ZJH 空着的：就它
    }
    m_pRowsLay->insertWidget(m_pRowsLay->count() - 1, row.pRow);   // 20261024 ZJH 插在弹簧之前
    m_vecRows << row;   // 20261024 ZJH 记下
    addChip(&m_vecRows.last(), strCam);   // 20261104 ZJH P4：缺省那一台（加在表里那一份上，不加在局部拷贝上）
    syncRows();         // 20261024 ZJH 显隐、对位分相机、「去掉」可用、Tab 顺序
    // 20261024 ZJH 评审次要：行多了滚到新行。此刻行区还没按新行重新排版，滚动范围要过几拍才变——
    // 记下目标，等滚动条范围变了再滚（构造函数里接的 rangeChanged）；排一拍的 singleShot 实测滚不动（范围还是旧的）
    m_pScrollTarget = pRowWidget;
}

// 20261031 ZJH 去掉一行：至少留一行，找到后先藏再晚一拍删，剩下的行重排
void NewSolutionDialog::removeRow(QWidget* pRowWidget) {
    if (m_vecRows.size() <= 1) return;   // 20261024 ZJH 至少留一行（按钮也灰着；这里再挡程序化调用——变异存活的防御性判断，见取舍 P2a-8）
    m_pScrollTarget = nullptr;           // 20261024 ZJH 删了行：不再追着上次加的那一行滚
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261024 ZJH 找这一行
        if (m_vecRows.at(i).pRow != pRowWidget) continue;   // 20261024 ZJH 不是
        m_vecRows.removeAt(i);       // 20261024 ZJH 从表里拿掉
        pRowWidget->hide();          // 20261024 ZJH 先藏
        pRowWidget->deleteLater();   // 20261024 ZJH 晚一拍删（此刻还在它的「去掉」按钮的点击信号里）
        break;                       // 20261024 ZJH 找到了
    }
    syncRows();   // 20261024 ZJH 剩下的行重排
}

// 20261031 ZJH 某行换了类型：名字没改过就换成新类型的缺省名，再重排各行
void NewSolutionDialog::onKindChanged(QWidget* pRowWidget) {
    for (Row& row : m_vecRows) {   // 20261024 ZJH 找这一行
        if (row.pRow != pRowWidget) continue;   // 20261024 ZJH 不是
        // 20261024 ZJH 名字还是给的缺省名（没改过）：换成新类型的缺省名（检测「工位N」、对位「对位N」）
        if (row.pName->text() == row.strAutoName) {
            row.strAutoName = nextFreeName(row.pKind->currentIndex() == 1 ? tr("对位") : tr("工位"), rowNames(pRowWidget));   // 20261024 ZJH 避开别的行
            row.pName->setText(row.strAutoName);   // 20261024 ZJH 换上
        }
        break;   // 20261024 ZJH 找到了
    }
    syncRows();   // 20261024 ZJH 切格子、重分相机
}

// 20261031 ZJH 按当前各行刷新：标题个数、按类型显隐、对位行重分相机、「去掉」可用性与 Tab 顺序
void NewSolutionDialog::syncRows() {
    m_pRowsTitle->setText(tr("工位（%1 个，现场自己定；建好后也能再加减）").arg(m_vecRows.size()));   // 20261024 ZJH 标题带个数
    QWidget* pPrev = m_pRecipe;   // 20261024 ZJH 评审次要：Tab 顺序 = 方案名 → 配方 → 各行（类型、名字、相机或位置、去掉）→ 加行 → 取消 → 新建
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261024 ZJH 逐行
        const Row& row = m_vecRows.at(i);                    // 20261024 ZJH 第 i 行
        const bool bAlign = row.pKind->currentIndex() == 1;  // 20261024 ZJH 对位行
        row.pCams->setVisible(!bAlign);         // 20261104 ZJH P4 检测：相机小签 +「＋ 加相机 ▾」（对位行的小签藏着留着：换回检测时还在）
        row.pAlignMode->setVisible(bAlign);     // 20261107 ZJH S1 对位：对位方式
        row.pMarks->setVisible(bAlign);         // 20261107 ZJH S1 对位：Mark 数
        row.pAlignCamCount->setVisible(bAlign); // 20261107 ZJH S1 对位：相机台数
        row.pAlignCams->setVisible(bAlign);     // 20261024 ZJH 对位：分到的相机（20261104 ZJH P4：检测多台不再列这一句，小签就是那几台）
        if (bAlign) row.pAlignCams->setText(tr("相机：%1（Mark 按相机轮流分；建好后在「① 拍照位置」表里逐行改）").arg(alignCamerasOf(i).join(tr("、"))));   // 20261024 ZJH 分隔符也译（英文用逗号）
        if (!bAlign) {   // 20261104 ZJH P4：检测行——小签上的字、× 与下拉能不能点
            const QStringList lstCams = inspectionCamerasOfRow(i);   // 20261104 ZJH 各小签此刻代表的相机（空着的已起好名字；与小签一一对应）
            const bool bCanRemove = row.vecChips.size() > kMinCameras;   // 20261104 ZJH 不止一台才能去掉
            for (int k = 0; k < row.vecChips.size(); ++k) {   // 20261104 ZJH 逐个小签
                const Chip& chip = row.vecChips.at(k);           // 20261104 ZJH 第 k 个
                const QString strName = lstCams.value(k);        // 20261104 ZJH 它代表的相机
                if (chip.strCamera.isEmpty()) {                  // 20261104 ZJH 空着的：字上写明，悬停说之后怎么接
                    chip.pText->setText(tr("%1（空着）").arg(strName));
                    chip.pChip->setToolTip(tr("这一台先空着：建好后先记成模拟相机「%1」，之后在图像源里接真相机").arg(strName));
                } else if (m_lstKnownCameras.contains(chip.strCamera)) {   // 20261104 ZJH 目录里的：按标签写（模拟相机写「模拟相机（名字）」）
                    chip.pText->setText(cameraLabel(chip.strCamera));
                    chip.pChip->setToolTip(QString());           // 20261104 ZJH 字已说清
                } else {                                         // 20261104 ZJH 打的新名字：原样，悬停说先记成模拟相机
                    chip.pText->setText(chip.strCamera);
                    chip.pChip->setToolTip(tr("相机目录里没有「%1」：先记成模拟相机，到图像源里再选真相机").arg(chip.strCamera));
                }
                chip.pRemove->setEnabled(bCanRemove);            // 20261104 ZJH 只剩一台：× 灰着
                chip.pRemove->setToolTip(bCanRemove ? tr("去掉这一台（%1）").arg(strName)
                                                    : tr("检测工位至少要一台相机：先加一台，再去掉这一台"));   // 20261104 ZJH 灰着时说为什么、怎么办
                chip.pRemove->setAccessibleName(tr("去掉这一台（%1）").arg(strName));   // 20261104 ZJH 只有图标：读屏说去掉哪一台
            }
            const bool bFull = row.vecChips.size() >= kMaxCameras;   // 20261104 ZJH 满 8 台
            row.pAddCam->setEnabled(!bFull);                         // 20261104 ZJH 满了下拉灰着
            row.pAddCam->setToolTip(bFull ? tr("一个检测工位最多 %1 台相机：先去掉一台再加").arg(kMaxCameras)
                                          : tr("加一台相机：选相机目录里的，或「空着（之后再接）」先占一个位；也可以直接打一个新名字回车（先记成模拟相机）。"
                                               "一次触发每台各拍一张，每台一个图像源"));
            if (auto* pModel = qobject_cast<QStandardItemModel*>(row.pAddCam->model())) {   // 20261104 ZJH 列表里本行已有的那几台灰掉（同一台不加两次）
                for (int n = 0; n < pModel->rowCount(); ++n) {   // 20261104 ZJH 逐项
                    QStandardItem* pItem = pModel->item(n);      // 20261104 ZJH 这一项
                    if (!pItem || row.pAddCam->itemData(n, kRoleEmptySlot).toBool()) continue;   // 20261104 ZJH 「空着」永远能加
                    const QString strItemCam = row.pAddCam->itemData(n).toString();   // 20261104 ZJH 这一项的相机名
                    bool bOnRow = false;                         // 20261104 ZJH 本行有没有它
                    for (const Chip& chip : row.vecChips) bOnRow = bOnRow || chip.strCamera == strItemCam;   // 20261104 ZJH 按写了的名字比
                    pItem->setEnabled(!bOnRow);                  // 20261104 ZJH 有了就灰
                }
            }
        }
        row.pRemove->setEnabled(m_vecRows.size() > 1);   // 20261024 ZJH 只剩一行不能去掉
        // 20261024 ZJH 本行按从左到右；20261103 ZJH 检测行的台数接在相机格后面（对位行没有这一格）
        QList<QWidget*> lstTab{row.pKind, row.pName};   // 20261103 ZJH 类型、名字
        if (bAlign) lstTab << row.pAlignMode << row.pMarks << row.pAlignCamCount;   // 20261107 ZJH S1 对位：方式、Mark 数、相机台数
        else {                                          // 20261104 ZJH P4 检测：各小签的 ×、「＋ 加相机 ▾」
            for (const Chip& chip : row.vecChips) lstTab << chip.pRemove;   // 20261104 ZJH 从左到右
            lstTab << row.pAddCam;                                           // 20261104 ZJH 最后是下拉
        }
        lstTab << row.pRemove;                          // 20261103 ZJH 最后是去掉
        for (QWidget* pNext : lstTab) {
            setTabOrder(pPrev, pNext);   // 20261024 ZJH 接在上一个后面
            pPrev = pNext;               // 20261024 ZJH 往下接
        }
    }
    setTabOrder(pPrev, m_pAddRow);       // 20261024 ZJH 表后：加行
    setTabOrder(m_pAddRow, m_pSource);   // 20261102 ZJH P4-2：图像来源
    setTabOrder(m_pSource, m_pSourcePick);   // 20261102 ZJH 「选…」
    setTabOrder(m_pSourcePick, m_pCancel);   // 20261024 ZJH 取消
    setTabOrder(m_pCancel, m_pCreate);   // 20261024 ZJH 新建
}

// 20261031 ZJH 除 pExcept 那行以外各行的名字（去首尾空白），给缺省名避开用
QStringList NewSolutionDialog::rowNames(const QWidget* pExcept) const {
    QStringList lst;   // 20261024 ZJH 结果
    for (const Row& row : m_vecRows) {   // 20261024 ZJH 逐行
        if (row.pRow != pExcept) lst << row.pName->text().trimmed();   // 20261024 ZJH 除了自己
    }
    return lst;   // 20261024 ZJH 交回
}

// 20261031 ZJH 各检测行占着的相机（一格可填多台），对位行分相机时避开
QStringList NewSolutionDialog::inspectionCameras() const {
    QStringList lst;   // 20261024 ZJH 结果
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261024 ZJH 逐行
        if (m_vecRows.at(i).pKind->currentIndex() == 1) continue;   // 20261024 ZJH 对位行不算
        lst << inspectionCamerasOfRow(i);   // 20261024 ZJH 这一行的相机（20261026 ZJH P2-c4：一格可填多台；20261103 ZJH 按台数补齐）
    }
    return lst;   // 20261024 ZJH 交回
}

// 20261103 ZJH 第 nRow 个检测行的全部相机：按界面顺序，前面的行先补；补的避开各行格里明写的（后面行明写的也不抢）
// 20261104 ZJH P4：改成按小签——写了名字的原样，「空着」的按界面顺序起新名字（slotCamerasOf：避开目录、各行明写的、前面行起好的）
QStringList NewSolutionDialog::inspectionCamerasOfRow(int nRow) const {
    QStringList lstTaken;   // 20261103 ZJH 已占的：各检测行明写的
    for (const Row& row : m_vecRows) {   // 20261103 ZJH 逐行收明写的
        if (row.pKind->currentIndex() == 1) continue;   // 20261104 ZJH 对位行不算
        for (const Chip& chip : row.vecChips) {          // 20261104 ZJH 这一行的小签
            if (!chip.strCamera.isEmpty() && !lstTaken.contains(chip.strCamera)) lstTaken << chip.strCamera;   // 20261104 ZJH 写了名字的收下（不重收）
        }
    }
    for (int j = 0; j < m_vecRows.size() && j <= nRow; ++j) {   // 20261103 ZJH 按界面顺序补（前面的先挑）
        const Row& row = m_vecRows.at(j);                       // 20261103 ZJH 第 j 行
        if (row.pKind->currentIndex() == 1) continue;           // 20261103 ZJH 对位行跳过
        QStringList lstSlots;                                   // 20261104 ZJH 这一行的小签（空 = 空着）
        for (const Chip& chip : row.vecChips) lstSlots << chip.strCamera;   // 20261104 ZJH 按界面顺序
        const QStringList lst = slotCamerasOf(lstSlots, m_lstKnownCameras, lstTaken, tr("相机"));   // 20261104 ZJH 本行（与小签一一对应）
        if (j == nRow) return lst;   // 20261103 ZJH 就是要的那一行
        for (const QString& strCam : lst) {   // 20261103 ZJH 后面的避开本行起的
            if (!lstTaken.contains(strCam)) lstTaken << strCam;   // 20261103 ZJH 没收过才收
        }
    }
    return QStringList();   // 20261103 ZJH 不是检测行
}

// 20261104 ZJH P4：按整行部件找表里那一行（返回表里那一份的地址，拿到就用，别跨 m_vecRows 的增删留着）
NewSolutionDialog::Row* NewSolutionDialog::rowOf(const QWidget* pRowWidget) {
    for (Row& row : m_vecRows) {                       // 20261104 ZJH 逐行
        if (row.pRow == pRowWidget) return &row;       // 20261104 ZJH 找到
    }
    return nullptr;   // 20261104 ZJH 行已经去掉了
}

// 20261104 ZJH P4：给这一行加一个小签（字、× 与能不能点由 syncRows 摆）
void NewSolutionDialog::addChip(Row* pRow, const QString& strCamera) {
    if (!pRow) return;                                          // 20261104 ZJH 防御：没有这一行
    Chip chip;                                                  // 20261104 ZJH 新小签
    chip.strCamera = strCamera.trimmed();                       // 20261104 ZJH 相机名（空 = 空着）
    chip.pChip = new QFrame(pRow->pCams);                       // 20261104 ZJH 小签本身（挂在相机区上）
    chip.pChip->setObjectName(QStringLiteral("newSolCamChip"));   // 20261104 ZJH 用例按名字找
    chip.pChip->setProperty("camChip", true);                   // 20261104 ZJH 样式表 QFrame[camChip="true"]：凸起底、细边、小圆角
    chip.pChip->setMinimumHeight(pRow->pAddCam->sizeHint().height());   // 20261104 ZJH 与下拉同高（换行排布按顶对齐：不等高就高低不齐）
    auto* pLay = new QHBoxLayout(chip.pChip);                   // 20261104 ZJH 横排：字 | ×
    pLay->setContentsMargins(uiTokens().nSpace2, 0, 0, 0);      // 20261104 ZJH 左边留 8（刻度令牌），× 贴右
    pLay->setSpacing(uiTokens().nSpace1);                       // 20261104 ZJH 字与 × 隔 4
    chip.pText = new QLabel(chip.pChip);                        // 20261104 ZJH 小签上的字
    chip.pText->setTextFormat(Qt::PlainText);                   // 20261104 ZJH 名字来自用户输入：不当富文本解析
    pLay->addWidget(chip.pText);                                // 20261104 ZJH 字在左
    chip.pRemove = new QToolButton(chip.pChip);                 // 20261104 ZJH ×
    chip.pRemove->setObjectName(QStringLiteral("newSolCamChipRemove"));   // 20261104 ZJH 用例按名字找
    chip.pRemove->setAutoRaise(true);                           // 20261104 ZJH 平时透明，悬停才起底
    chip.pRemove->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261104 ZJH 关闭 / 移除图标（同「去掉这个工位」）
    chip.pRemove->setIconSize(QSize(12, 12));                   // 20261104 ZJH 小签上用小图标
    pLay->addWidget(chip.pRemove);                              // 20261104 ZJH × 在右
    QFrame* pChipWidget = chip.pChip;                           // 20261104 ZJH 信号里按小签认（下标会变）
    connect(chip.pRemove, &QToolButton::clicked, this, [this, pChipWidget] { removeChip(pChipWidget); });   // 20261104 ZJH 点 ×：去掉这一台
    auto* pWrap = static_cast<WrapLayout*>(pRow->pCams->layout());   // 20261104 ZJH 相机区的换行排布（addRow 建的就是它）
    pWrap->insertWidget(pWrap->indexOf(pRow->pAddCam), chip.pChip);  // 20261104 ZJH 插在下拉紧前面（= 已有小签之后）
    pRow->vecChips << chip;                                     // 20261104 ZJH 记下（个数 = 台数）
}

// 20261104 ZJH P4：去掉一个小签——至少留一台；先藏再晚一拍删（此刻还在它自己 × 的点击信号里），剩下的重排
void NewSolutionDialog::removeChip(QWidget* pChipWidget) {
    for (Row& row : m_vecRows) {                                // 20261104 ZJH 找它在哪一行
        for (int k = 0; k < row.vecChips.size(); ++k) {         // 20261104 ZJH 这一行的小签
            if (row.vecChips.at(k).pChip != pChipWidget) continue;   // 20261104 ZJH 不是它
            if (row.vecChips.size() <= kMinCameras) return;     // 20261104 ZJH 只剩一台：不去掉（× 也灰着；这里再挡程序化调用）
            row.vecChips.removeAt(k);                           // 20261104 ZJH 从表里拿掉（台数减一）
            row.pCams->layout()->removeWidget(pChipWidget);     // 20261104 ZJH 当场摘出排布（紧接着再加一台时插的位置按下拉算，不被它挤乱）
            pChipWidget->hide();                                // 20261104 ZJH 先藏
            pChipWidget->deleteLater();                         // 20261104 ZJH 晚一拍删
            syncRows();                                         // 20261104 ZJH 剩下的重排（空着的名字可能跟着变、对位行重分）
            showAddNote(QString());                             // 20261104 ZJH P4 评审修复第 6 条：去掉了一台，加相机没加上的那句不再作数——收起（「新建」的拒绝原因不动）
            return;                                             // 20261104 ZJH 找到了
        }
    }
}

// 20261104 ZJH P4：「＋ 加相机 ▾」里点了一项——目录里的相机加那一台、「空着」加一个空位；满 8 台、本行已有的不加
// 20261104 ZJH P4 评审修复第 6 条：不加的时候框里说一句（原来静默不加）
void NewSolutionDialog::onAddPicked(QWidget* pRowWidget, int nIndex) {
    Row* pRow = rowOf(pRowWidget);               // 20261104 ZJH 哪一行
    if (!pRow) return;                           // 20261104 ZJH 行已经去掉了
    showAddNote(addPicked(pRow, nIndex));        // 20261104 ZJH 加；没加上的那句写进红字行（都加上了：原来那句收起）
}

// 20261104 ZJH P4 评审修复第 2、6 条：点了一项的身子（见头文件）
QString NewSolutionDialog::addPicked(Row* pRow, int nIndex) {
    QComboBox* pAdd = pRow->pAddCam;             // 20261104 ZJH 这一行的下拉
    const bool bEmpty = pAdd->itemData(nIndex, kRoleEmptySlot).toBool();   // 20261104 ZJH 点的是不是「空着」
    const QString strCam = pAdd->itemData(nIndex).toString();              // 20261104 ZJH 点的相机名（「空着」那一项为空）
    const QString strText = pAdd->itemText(nIndex);                         // 20261104 ZJH 那一项的字（说的时候用：模拟相机写「模拟相机（名字）」）
    resetAddBox(pAdd);                           // 20261104 ZJH 下拉回到提示字（点哪一项都只是「加一台」，不留选中）
    if (nIndex < 0 || nIndex >= pAdd->count()) return QString();   // 20261104 ZJH 没点到项：没什么可说
    const QString strName = pRow->pName->text().trimmed();          // 20261104 ZJH 这一行的工位名（说的时候点名哪一行）
    if (pRow->vecChips.size() >= kMaxCameras) {          // 20261104 ZJH 满 8 台（下拉也灰着；这里再挡程序化调用、框里打的字）
        // 20261104 ZJH 说上限、没加上的是哪一台、怎么办（名字是人起的：多参 arg，不让名字里的 %1 被下一次替换）
        return tr("「%1」最多 %2 台相机：%3 没加上，先去掉一台再加").arg(strName, QString::number(kMaxCameras), strText);   // 20261104 ZJH 交回那句话
    }
    if (!bEmpty) {                                       // 20261104 ZJH 目录里的一台
        for (const Chip& chip : pRow->vecChips) {
            if (chip.strCamera == strCam) return tr("「%1」已经有 %2：没有再加").arg(strName, strText);   // 20261104 ZJH 本行已经有它（列表里也灰着；框里打它的字会走到这里）：不加两次，说一句
        }
    }
    addChip(pRow, bEmpty ? QString() : strCam);          // 20261104 ZJH 加一台
    syncRows();                                          // 20261104 ZJH 字、×、下拉、对位行重分
    return QString();                                    // 20261104 ZJH 加上了：没什么可说
}

// 20261104 ZJH P4：「＋ 加相机 ▾」里打了名字回车——正好是列表里一项的字就当点了那一项；否则按名字加（一次可写几台，切法同 splitCameraNames）
void NewSolutionDialog::onAddTyped(QWidget* pRowWidget) {
    Row* pRow = rowOf(pRowWidget);                       // 20261104 ZJH 哪一行
    if (!pRow) return;                                   // 20261104 ZJH 行已经去掉了
    // 20261104 ZJH 没打字（或 Qt 已按列表里那一项处理过、字已清空、那一句已经说过）：什么都不动（不把刚说的那句收掉）
    if (pRow->pAddCam->lineEdit()->text().trimmed().isEmpty()) return;   // 20261104 ZJH 框里没字：不动
    showAddNote(addTyped(pRow));                         // 20261104 ZJH 加；没加上的那句写进红字行
}

// 20261104 ZJH P4 评审修复第 2、6 条：打了名字的身子（见头文件）——本行已有的、满 8 台截掉的都点名说
QString NewSolutionDialog::addTyped(Row* pRow) {
    QComboBox* pAdd = pRow->pAddCam;                     // 20261104 ZJH 这一行的下拉
    const QString strText = pAdd->lineEdit()->text().trimmed();   // 20261104 ZJH 打的字
    if (strText.isEmpty()) return QString();             // 20261104 ZJH 没打字：没什么可加
    const int nIdx = pAdd->findText(strText);            // 20261104 ZJH 是不是列表里一项的字（如「模拟相机（Sim1）」）
    if (nIdx >= 0) return addPicked(pRow, nIdx);         // 20261104 ZJH 是：同点了那一项
    resetAddBox(pAdd);                                   // 20261104 ZJH 下拉回到提示字
    bool bAdded = false;                                 // 20261104 ZJH 加了没有
    QStringList lstDup;                                  // 20261104 ZJH 本行已经有、没再加的
    QStringList lstCut;                                  // 20261104 ZJH 满 8 台截掉的
    for (const QString& strCam : splitCameraNames(strText, m_lstKnownCameras)) {   // 20261104 ZJH 打的每一台（整格正好是目录名不切）
        bool bOnRow = false;                               // 20261104 ZJH 本行有没有它
        for (const Chip& chip : pRow->vecChips) bOnRow = bOnRow || chip.strCamera == strCam;
        if (bOnRow) {                                      // 20261104 ZJH 已经有：不加两次（记下说）
            if (!lstDup.contains(strCam)) lstDup << strCam;   // 20261104 ZJH 同一个名字只记一次
            continue;                                         // 20261104 ZJH 看下一台
        }
        if (pRow->vecChips.size() >= kMaxCameras) {        // 20261104 ZJH 满 8 台：这一台截掉（记下说）
            lstCut << strCam;                                 // 20261104 ZJH 记下没加上的
            continue;                                         // 20261104 ZJH 看下一台（后面的照样记下）
        }
        addChip(pRow, strCam);                             // 20261104 ZJH 加这一台
        bAdded = true;                                     // 20261104 ZJH 记下
    }
    if (bAdded) syncRows();                              // 20261104 ZJH 加了才重排
    const QString strName = pRow->pName->text().trimmed();   // 20261104 ZJH 这一行的工位名
    QStringList lstNotes;                                // 20261104 ZJH 要说的（重名一句、截掉一句）
    if (!lstDup.isEmpty()) lstNotes << tr("「%1」已经有 %2：没有再加").arg(strName, lstDup.join(tr("、")));   // 20261104 ZJH 名字是人起的：多参 arg
    if (!lstCut.isEmpty()) lstNotes << tr("「%1」最多 %2 台相机：%3 没加上，先去掉一台再加").arg(strName, QString::number(kMaxCameras), lstCut.join(tr("、")));   // 20261104 ZJH 说上限与截掉的
    return lstNotes.join(tr("；"));                      // 20261104 ZJH 空 = 都加上了
}

// 20261104 ZJH P4 评审修复第 6 条：加相机那句话写进红字行（同「新建」拒绝原因那一行）；空 = 原来说的是加相机那句就收起（「新建」的拒绝原因留着，改了再点时还要看）
void NewSolutionDialog::showAddNote(const QString& strNote) {
    if (!strNote.isEmpty()) {          // 20261104 ZJH 有话说
        m_pError->setText(strNote);    // 20261104 ZJH 写上
        m_pError->show();              // 20261104 ZJH 露出红字行
        m_bAddNote = true;             // 20261104 ZJH 记下：这一句是加相机的
        return;                        // 20261104 ZJH 说完
    }
    if (!m_bAddNote) return;           // 20261104 ZJH 红字行说的不是加相机那句（或什么都没说）：不动
    m_pError->clear();                 // 20261104 ZJH 加成了：那句话收起
    m_pError->hide();                  // 20261104 ZJH 藏起红字行
    m_bAddNote = false;                // 20261104 ZJH 不再说着
}

// 20261104 ZJH P4：下拉回到提示字——不选中任何一项、清掉打的字（显示「＋ 加相机 ▾」）
void NewSolutionDialog::resetAddBox(QComboBox* pAdd) {
    const QSignalBlocker block(pAdd);   // 20261104 ZJH 程序化复位不发信号
    pAdd->setCurrentIndex(-1);          // 20261104 ZJH 不选中任何一项
    pAdd->clearEditText();              // 20261104 ZJH 清掉打的字（编辑框显示提示字）
}

// 20261031 ZJH 第 nRow 行（对位行）按点分到的相机：按界面顺序先分前面的对位行，避开检测行与前面已分的
QStringList NewSolutionDialog::alignCamerasOf(int nRow) const {
    QStringList lstTaken = inspectionCameras();   // 20261024 ZJH 检测行占的
    for (int j = 0; j < m_vecRows.size() && j <= nRow; ++j) {   // 20261024 ZJH 按界面顺序给对位行分（前面的先挑）
        const Row& row = m_vecRows.at(j);                       // 20261024 ZJH 第 j 行
        if (row.pKind->currentIndex() != 1) continue;           // 20261024 ZJH 检测行跳过
        const QStringList lstCams = autoAlignCameras(row.pAlignCamCount->value(), m_lstKnownCameras, lstTaken, tr("相机"));   // 20261107 ZJH S1 按相机台数挑（先挑空着的，不够起新名字）
        if (j == nRow) return lstCams;   // 20261024 ZJH 就是要的那一行
        lstTaken += lstCams;             // 20261024 ZJH 后面的避开
    }
    return QStringList();   // 20261024 ZJH 不是对位行
}

// 20261031 ZJH 点「新建」：收齐框里的表，先在内存里搭，再落盘，拒了写红字不关框，成了记下配方路径再关框
void NewSolutionDialog::onCreate() {
    // 20261104 ZJH P4 评审修复第 2 条：各检测行「＋ 加相机 ▾」里打了名字没回车的，先按回车那一套收成小签（原来只读小签，打的名字丢掉、建出缺省那一台）。
    // 收的时候有没加上的（本行已有 / 满 8 台截掉）：框里说、不建——改了再点（框里的拒绝都是这个口径）
    QStringList lstNotes;   // 20261104 ZJH 各行没加上的那几句
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261104 ZJH 逐行（只加小签，不增删行：下标、地址都稳）
        Row* pRow = &m_vecRows[i];                   // 20261104 ZJH 第 i 行
        if (pRow->pKind->currentIndex() == 1) continue;   // 20261104 ZJH 对位行：没有小签（框藏着），打过的字不算
        const QString strNote = addTyped(pRow);      // 20261104 ZJH 框里有字就收（没字什么都不做）
        if (!strNote.isEmpty()) lstNotes << strNote; // 20261104 ZJH 记下没加上的
    }
    if (!lstNotes.isEmpty()) {   // 20261104 ZJH 有没加上的：说、框留着
        showAddNote(lstNotes.join(QLatin1Char('\n')));   // 20261104 ZJH 一行一句
        return;                                           // 20261104 ZJH 不建：改了再点
    }
    NewSolutionSpec spec;                          // 20261024 ZJH 框里填的全部
    spec.strSolution = m_pSolution->text();        // 20261024 ZJH 方案名（buildNewSolution 去空白、查文件名）
    spec.strRecipe = m_pRecipe->text();            // 20261024 ZJH 第一个配方名
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261024 ZJH 逐行
        const Row& row = m_vecRows.at(i);          // 20261024 ZJH 第 i 行
        NewStationRow rowSpec;                     // 20261024 ZJH 这一行交给内核的样子
        rowSpec.bAlign = row.pKind->currentIndex() == 1;  // 20261031 ZJH 类型下拉第 2 项是对位
        rowSpec.strName = row.pName->text();       // 20261031 ZJH 名字原样交出，内核去空白、查重
        if (rowSpec.bAlign) {                      // 20261024 ZJH 对位：方式 + Mark 数 + 分到的相机（20261107 ZJH S1）
            rowSpec.eAlignMode = alignModeOf(row.pAlignMode);   // 20261107 ZJH 对位方式
            rowSpec.nMarks = row.pMarks->value();               // 20261107 ZJH Mark 数
            rowSpec.lstCameras = alignCamerasOf(i);        // 20261031 ZJH 分到的相机（Mark 按它们轮流分）
        } else {                                   // 20261024 ZJH 检测：填的那几台（20261026 ZJH P2-c4：顿号隔开）
            rowSpec.lstCameras = inspectionCamerasOfRow(i);   // 20261026 ZJH 填的那几台（目录名不切；20261102 ZJH P4-2：标签换回名字；20261103 ZJH 按台数补齐）
        }
        spec.vecRows << rowSpec;                   // 20261024 ZJH 收下
    }
    // 20261102 ZJH P4-2：检测工位图像源的来源与路径（下拉次序：0 相机 / 1 图片文件夹 / 2 单张图片；相机不写路径）
    static const char* const s_szSources[] = {"camera", "folder", "file"};   // 20261102 ZJH 与图像源「图像来源」的存盘取值一致
    const int nSource = std::clamp(m_pSource->currentIndex(), 0, 2);           // 20261102 ZJH 防御：越界按相机
    spec.strImageSource = QString::fromLatin1(s_szSources[nSource]);          // 20261102 ZJH 来源
    spec.strImageFile = nSource == 0 ? QString() : m_strSourcePath;           // 20261102 ZJH 路径（相机来源不写）
    vision::Solution sol;   // 20261024 ZJH 搭出来的方案
    QString strErr;         // 20261024 ZJH 拒绝原因
    QString strPath;        // 20261024 ZJH 第一个配方文件
    bool bOk = buildNewSolution(spec, m_oCameraCatalog, &sol, &strErr);   // 20261024 ZJH ① 搭（内存里，不记审计）
    if (bOk) {   // 20261024 ZJH ② 落盘：开框的人给了就交给它（再核权限与产线），没给直接写配方目录
        // 20261031 ZJH 有落盘回调就交给它（再核权限与产线），没有就直接写到配方目录
        bOk = m_fnCreate ? m_fnCreate(sol, spec.strRecipe, &strPath, &strErr) : writeNewSolution(sol, m_strRecipeDir, spec.strRecipe, &strPath, &strErr);
    }
    if (!bOk) {   // 20261024 ZJH 拒了：不弹框（框里只有这一级），写在红字上，改了再点
        m_pError->setText(strErr);  // 20261031 ZJH 原因写在红字上
        m_pError->show();           // 20261031 ZJH 露出红字行
        m_bAddNote = false;         // 20261104 ZJH 红字行此刻说的是「新建」的拒绝原因（再加一台相机不把它收掉）
        return;   // 20261024 ZJH 框留着
    }
    m_strRecipePath = strPath;   // 20261024 ZJH 交给开框的人切过去
    accept();                    // 20261024 ZJH 两份都落了盘：关框
}

}  // namespace quartz::ui
