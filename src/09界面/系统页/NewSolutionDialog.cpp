// 20261024 ZJH P2-a2 「新建方案」框（见头文件）
#include "NewSolutionDialog.h"

#include "NewSolution.h"   // buildNewSolution / writeNewSolution / nextFreeName / autoAlignCameras
#include "RecipeDoc.h"     // vision::flowDirOf：缺省方案名避开已有的流程
#include "Solution.h"      // vision::Solution：搭出来的方案
#include "Theme.h"         // 红字、次要色、提醒色
#include "IconNames.h"     // 20261028 ZJH P3-b：按钮图标名（加一行、去掉一行）
#include "Icons.h"         // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"  // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QComboBox>
#include <QDir>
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

}  // namespace

// 20261031 ZJH 构造：方案名与配方名表单、工位表（标题、表头、滚动行区）、提醒与红字、按钮行，起始带一行检测工位
NewSolutionDialog::NewSolutionDialog(const QJsonObject& oCameraCatalog, const QString& strRecipeDir, CreateFn fnCreate, QWidget* pParent)
    : QDialog(pParent), m_oCameraCatalog(oCameraCatalog), m_lstKnownCameras(oCameraCatalog.keys()), m_strRecipeDir(strRecipeDir), m_fnCreate(std::move(fnCreate)) {
    setWindowTitle(tr("新建方案"));                       // 20261024 ZJH 标题
    resize(760, 500);                                      // 20261024 ZJH 工位表要宽一点（类型 + 名字 + 相机 / 拍照位置）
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
    pHead->addWidget(new QLabel(tr("相机 / 拍照位置"), this), 1);   // 20261024 ZJH 第 3 列（占余下的宽）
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

// 20261102 ZJH P4-2：相机格的字还原成相机名——正好是列表里某一项的字就换回那一项的名字（标签不进方案），否则（手打的、一格多台）原样
QString NewSolutionDialog::cameraTextOf(const QComboBox* pCombo) const {
    const QString strText = pCombo->currentText().trimmed();   // 20261102 ZJH 格里的字
    const int nIdx = pCombo->findText(strText);                 // 20261102 ZJH 是不是列表里的一项
    if (nIdx >= 0) return pCombo->itemData(nIdx).toString();   // 20261102 ZJH 是：换回那一项的相机名
    return pCombo->currentText();                              // 20261102 ZJH 不是：原样（splitCameraNames 再切）
}

// 20261031 ZJH 开框的人告诉本框产线在不在跑，决定露不露提醒
void NewSolutionDialog::setLineRunning(bool bRunning) {
    m_pRunning->setVisible(bRunning);   // 20261024 ZJH 在跑才提醒
}

// 20261024 ZJH 用例入口：越界交回空指针
QComboBox* NewSolutionDialog::rowKind(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pKind : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QLineEdit* NewSolutionDialog::rowName(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pName : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QComboBox* NewSolutionDialog::rowCamera(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pCamera : nullptr; }
// 20261103 ZJH 用例入口：越界交回空指针
QSpinBox* NewSolutionDialog::rowCameraCount(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pCamCount : nullptr; }
// 20261031 ZJH 用例入口：越界交回空指针
QSpinBox* NewSolutionDialog::rowPositions(int nRow) const { return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).pPositions : nullptr; }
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
    row.pCamera = new QComboBox(row.pRow);           // 20261024 ZJH 检测：相机，可以直接输新名字（20261026 ZJH P2-c4：多台用顿号隔开）
    row.pCamera->setEditable(true);                      // 20261031 ZJH 可编辑：能直接输目录里没有的新名字
    row.pCamera->setInsertPolicy(QComboBox::NoInsert);   // 20261024 ZJH 评审次要：键入的名字回车不塞进列表（列表只放目录里的）
    for (const QString& strKnown : m_lstKnownCameras) row.pCamera->addItem(cameraLabel(strKnown), strKnown);   // 20261024 ZJH 可选的 = 相机目录（20261102 ZJH P4-2：显示标签、数据存名字）
    QString strCam;                                       // 20261024 ZJH 缺省相机：目录里还没被检测行占的第一台，没有就起个新名字
    const QStringList lstTaken = inspectionCameras();     // 20261024 ZJH 已有检测行占的
    for (const QString& strKnown : m_lstKnownCameras) {   // 20261024 ZJH 按目录顺序找
        if (!lstTaken.contains(strKnown)) { strCam = strKnown; break; }   // 20261024 ZJH 空着的：就它
    }
    if (strCam.isEmpty()) strCam = nextFreeName(tr("相机"), lstTaken);   // 20261024 ZJH 都占了（或目录是空的）：新名字（走到这里目录里的都在 lstTaken 里）
    row.pCamera->setCurrentText(m_lstKnownCameras.contains(strCam) ? cameraLabel(strCam) : strCam);   // 20261031 ZJH 摆上缺省相机（20261102 ZJH P4-2：目录里的按标签摆）
    row.pCamera->setToolTip(tr("这个检测工位的第一台相机（主帧）；目录里没有的名字先记成模拟相机。要几台在右边「台数」里选"));   // 20261103 ZJH 多台改由台数选（顿号隔开照样认）
    pLay->addWidget(row.pCamera, 1);                 // 20261031 ZJH 相机占掉本行余下的宽
    // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：同加工位框，加台数框（补的相机自动起名）
    row.pCamCount = new QSpinBox(row.pRow);          // 20261103 ZJH 检测：台数
    row.pCamCount->setRange(1, 8);                   // 20261103 ZJH 1–8 台
    row.pCamCount->setValue(1);                      // 20261103 ZJH 缺省一台
    row.pCamCount->setSuffix(tr(" 台"));             // 20261103 ZJH 数字后面带单位
    row.pCamCount->setToolTip(tr("这个工位用几台相机：一次触发每台各拍一张，每台一个图像源；补的相机先挑目录里空着的，不够起新名字（先记成模拟相机）"));  // 20261103 ZJH 悬停说清补的相机从哪来
    pLay->addWidget(row.pCamCount);                  // 20261103 ZJH 台数紧挨相机格
    row.pPositions = new QSpinBox(row.pRow);         // 20261024 ZJH 对位：拍照位置数（一个点 = 目标 + 对象，所以步进 2）
    row.pPositions->setRange(1, 16);   // 20261027 ZJH P2-g4：1 = 上料定位（一行目标+对象）                 // 20261024 ZJH 2–16（奇数能键入，「新建」时红字拒）
    row.pPositions->setSingleStep(2);                // 20261031 ZJH 一个点两个位置，所以每次加减 2
    row.pPositions->setValue(4);                     // 20261024 ZJH 缺省两个点
    row.pPositions->setSuffix(tr(" 个拍照位置"));         // 20261031 ZJH 数字后面带单位说明
    row.pPositions->setToolTip(tr("1 = 上料定位（固定相机一次拍、目标是设好的基准）；2–16 的偶数 = 每个点目标 + 对象两个位置"));  // 20261031 ZJH 悬停说明 1 与偶数两种取值各是什么
    {   // 20261027 ZJH P2-g4：步进 2 从 1 往上会到 3（奇数）——落到奇数（1 以外）时往离开的方向补齐成偶数
        QSpinBox* pSpin = row.pPositions;                        // 20261031 ZJH 拷一份指针给槽里用，不捕获整行
        pSpin->setProperty("prev", pSpin->value());              // 20261031 ZJH 记下起始值，第一次变化时才有上一次可比
        // 20261031 ZJH 值变了：落到 1 以外的奇数就往离开的方向补成偶数
        connect(pSpin, qOverload<int>(&QSpinBox::valueChanged), pSpin, [pSpin](int n) {
            const int nPrev = pSpin->property("prev").toInt();   // 20261027 ZJH 上一次的值
            pSpin->setProperty("prev", n);                       // 20261031 ZJH 记下这次的值，供下次判断方向
            if (n > 1 && n % 2 != 0) pSpin->setValue(n > nPrev ? n - 1 : n + 1);  // 20261031 ZJH 往上走就退一，往下走就进一，补成偶数
        });
    }
    pLay->addWidget(row.pPositions);  // 20261031 ZJH 拍照位置数放在名字右边（与相机二选一显示）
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
    connect(row.pCamera, &QComboBox::currentTextChanged, this, [this] { syncRows(); });   // 20261024 ZJH 检测相机变了：对位行重分
    connect(row.pCamCount, &QSpinBox::valueChanged, this, [this] { syncRows(); });        // 20261103 ZJH 台数变了：本行重列、对位行重分
    connect(row.pPositions, &QSpinBox::valueChanged, this, [this] { syncRows(); });       // 20261024 ZJH 位置数变了：重分
    connect(row.pRemove, &QPushButton::clicked, this, [this, pRowWidget] { removeRow(pRowWidget); });   // 20261024 ZJH 去掉这一行
    m_pRowsLay->insertWidget(m_pRowsLay->count() - 1, row.pRow);   // 20261024 ZJH 插在弹簧之前
    m_vecRows << row;   // 20261024 ZJH 记下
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
        row.pCamera->setVisible(!bAlign);       // 20261024 ZJH 检测：相机
        row.pCamCount->setVisible(!bAlign);     // 20261103 ZJH 检测：台数
        row.pPositions->setVisible(bAlign);     // 20261024 ZJH 对位：拍照位置数
        const QStringList lstInspect = bAlign ? QStringList() : inspectionCamerasOfRow(i);   // 20261103 ZJH 检测行此刻会建的相机
        row.pAlignCams->setVisible(bAlign || lstInspect.size() > 1);   // 20261024 ZJH 对位：分到的相机；20261103 ZJH 检测多台：列出全部
        if (bAlign) row.pAlignCams->setText(tr("相机按点分：%1（建好后在拍照位置表里逐行改）").arg(alignCamerasOf(i).join(tr("、"))));   // 20261024 ZJH 分隔符也译（英文用逗号）
        else if (lstInspect.size() > 1) row.pAlignCams->setText(tr("共 %1 台：%2").arg(lstInspect.size()).arg(lstInspect.join(tr("、"))));   // 20261103 ZJH 检测多台
        row.pRemove->setEnabled(m_vecRows.size() > 1);   // 20261024 ZJH 只剩一行不能去掉
        // 20261024 ZJH 本行按从左到右；20261103 ZJH 检测行的台数接在相机格后面（对位行没有这一格）
        QList<QWidget*> lstTab{row.pKind, row.pName};   // 20261103 ZJH 类型、名字
        if (bAlign) lstTab << row.pPositions;           // 20261103 ZJH 对位：拍照位置数
        else lstTab << row.pCamera << row.pCamCount;    // 20261103 ZJH 检测：相机、台数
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
QStringList NewSolutionDialog::inspectionCamerasOfRow(int nRow) const {
    QStringList lstTaken;   // 20261103 ZJH 已占的：各检测行格里明写的
    for (const Row& row : m_vecRows) {   // 20261103 ZJH 逐行收明写的
        if (row.pKind->currentIndex() != 1) lstTaken << splitCameraNames(cameraTextOf(row.pCamera), m_lstKnownCameras);   // 20261103 ZJH 检测行（目录名不切；标签换回名字）
    }
    for (int j = 0; j < m_vecRows.size() && j <= nRow; ++j) {   // 20261103 ZJH 按界面顺序补（前面的先挑）
        const Row& row = m_vecRows.at(j);                       // 20261103 ZJH 第 j 行
        if (row.pKind->currentIndex() == 1) continue;           // 20261103 ZJH 对位行跳过
        const QStringList lst = inspectionCamerasOf(cameraTextOf(row.pCamera), row.pCamCount->value(), m_lstKnownCameras, lstTaken, tr("相机"));   // 20261103 ZJH 本行
        if (j == nRow) return lst;   // 20261103 ZJH 就是要的那一行
        for (const QString& strCam : lst) {   // 20261103 ZJH 后面的避开本行补的
            if (!lstTaken.contains(strCam)) lstTaken << strCam;   // 20261103 ZJH 没收过才收
        }
    }
    return QStringList();   // 20261103 ZJH 不是检测行
}

// 20261031 ZJH 第 nRow 行（对位行）按点分到的相机：按界面顺序先分前面的对位行，避开检测行与前面已分的
QStringList NewSolutionDialog::alignCamerasOf(int nRow) const {
    QStringList lstTaken = inspectionCameras();   // 20261024 ZJH 检测行占的
    for (int j = 0; j < m_vecRows.size() && j <= nRow; ++j) {   // 20261024 ZJH 按界面顺序给对位行分（前面的先挑）
        const Row& row = m_vecRows.at(j);                       // 20261024 ZJH 第 j 行
        if (row.pKind->currentIndex() != 1) continue;           // 20261024 ZJH 检测行跳过
        const QStringList lstCams = autoAlignCameras(std::max(1, row.pPositions->value() / 2), m_lstKnownCameras, lstTaken, tr("相机"));   // 20261024 ZJH 一个点一台（20261027 ZJH 上料定位也要一台）
        if (j == nRow) return lstCams;   // 20261024 ZJH 就是要的那一行
        lstTaken += lstCams;             // 20261024 ZJH 后面的避开
    }
    return QStringList();   // 20261024 ZJH 不是对位行
}

// 20261031 ZJH 点「新建」：收齐框里的表，先在内存里搭，再落盘，拒了写红字不关框，成了记下配方路径再关框
void NewSolutionDialog::onCreate() {
    NewSolutionSpec spec;                          // 20261024 ZJH 框里填的全部
    spec.strSolution = m_pSolution->text();        // 20261024 ZJH 方案名（buildNewSolution 去空白、查文件名）
    spec.strRecipe = m_pRecipe->text();            // 20261024 ZJH 第一个配方名
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261024 ZJH 逐行
        const Row& row = m_vecRows.at(i);          // 20261024 ZJH 第 i 行
        NewStationRow rowSpec;                     // 20261024 ZJH 这一行交给内核的样子
        rowSpec.bAlign = row.pKind->currentIndex() == 1;  // 20261031 ZJH 类型下拉第 2 项是对位
        rowSpec.strName = row.pName->text();       // 20261031 ZJH 名字原样交出，内核去空白、查重
        if (rowSpec.bAlign) {                      // 20261024 ZJH 对位：位置数 + 按点分的相机
            rowSpec.nPositions = row.pPositions->value();  // 20261031 ZJH 拍照位置数
            rowSpec.lstCameras = alignCamerasOf(i);        // 20261031 ZJH 按点分到的相机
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
        return;   // 20261024 ZJH 框留着
    }
    m_strRecipePath = strPath;   // 20261024 ZJH 交给开框的人切过去
    accept();                    // 20261024 ZJH 两份都落了盘：关框
}

}  // namespace quartz::ui
