// 20261024 ZJH P2-a3 「加工位」小框（见头文件）
#include "AddStationDialog.h"

#include "AsmCreate.h"   // 20261103 ZJH P5 工艺模板 / 运控平台的选项目录（同六步页）
#include "Theme.h"   // 红字、次要色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QComboBox>
#include <QFileDialog>          // 20261104 ZJH P5-5 选图片文件夹 / 单张图片
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>   // 20261103 ZJH P5 灰掉这个版本不支持的平台
#include <QVBoxLayout>
#include <algorithm>            // 20261104 ZJH P5-5 std::clamp

namespace quartz::ui {

// 20261031 ZJH 构造：摆表单（类型、名字、相机或拍照位置）、红字行与按钮行，起始按检测工位显示
AddStationDialog::AddStationDialog(const QJsonObject& oCameraCatalog, const QStringList& lstTakenNames, const QStringList& lstTakenCameras, CreateFn fnCreate,
                                   QWidget* pParent)
    : QDialog(pParent), m_lstKnownCameras(oCameraCatalog.keys()), m_lstTakenNames(lstTakenNames), m_lstTakenCameras(lstTakenCameras), m_fnCreate(std::move(fnCreate)) {
    setWindowTitle(tr("加工位"));                          // 20261024 ZJH 标题
    const ThemeTokens& t = Theme::instance().tokens();     // 20261024 ZJH 红字、次要色
    auto* pOuter = new QVBoxLayout(this);                  // 20261024 ZJH 自上而下：表单 → 说明 → 红字 → 按钮
    auto* pForm = new QFormLayout();                       // 20261024 ZJH 表单
    m_pForm = pForm;                                       // 20261103 ZJH 记下（多台那一行整行显隐）
    m_pKind = new QComboBox(this);                         // 20261024 ZJH 类型
    m_pKind->addItems({tr("检测工位"), tr("对位工位")});    // 20261024 ZJH 0 检测 / 1 对位
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：两种工位各生成什么的说明收进字段名「类型」后面的 ⓘ（原来是表单下面一段常驻小字，原字原样）
    pForm->addRow(withInfoTip(buddyLabel(tr("类型"), m_pKind, this),   // 20261028 ZJH P3-h 评审 3：字段名带伙伴（同原来 addRow(字串, 字段)）
                              tr("新检测工位每台相机带一个「图像源」（连续采集），工具在工具流程里加；对位工位的主干、位置工位一起生成。"
                                 "方案里没有的相机名先记成模拟相机。"), this),
                  m_pKind);
    m_strAutoName = nextFreeName(tr("工位"), m_lstTakenNames);   // 20261024 ZJH 缺省名：工位N 里没被占的
    m_pName = new QLineEdit(m_strAutoName, this);                // 20261024 ZJH 名字
    pForm->addRow(tr("名字"), m_pName);                    // 20261031 ZJH 名字一行
    m_pCameraLabel = new QLabel(tr("相机"), this);         // 20261024 ZJH 检测：相机
    m_pCamera = new QComboBox(this);                       // 20261031 ZJH 相机下拉框（检测工位才露）
    m_pCamera->setEditable(true);                          // 20261024 ZJH 可以直接输新名字（落成模拟相机）
    m_pCamera->setInsertPolicy(QComboBox::NoInsert);       // 20261024 ZJH 键入的名字回车不塞进列表
    m_pCamera->addItems(m_lstKnownCameras);                // 20261024 ZJH 可选的 = 方案里的相机
    QString strCam;                                        // 20261024 ZJH 缺省相机：方案里还没被用着的第一台，没有就起个新名字
    for (const QString& strKnown : m_lstKnownCameras) {    // 20261024 ZJH 按目录顺序找
        if (!m_lstTakenCameras.contains(strKnown)) { strCam = strKnown; break; }   // 20261024 ZJH 空着的：就它
    }
    if (strCam.isEmpty()) strCam = nextFreeName(tr("相机"), m_lstTakenCameras + m_lstKnownCameras);   // 20261024 ZJH 都占了：新名字
    m_pCamera->setCurrentText(strCam);                  // 20261031 ZJH 摆上缺省相机
    m_pCamera->setToolTip(tr("这个检测工位的第一台相机（主帧）；方案里没有的名字先记成模拟相机。要几台在右边「台数」里选"));   // 20261103 ZJH 多台改由台数选（顿号隔开照样认）
    // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：台数原来只能在相机格里用顿号隔开写（只在悬停说明里提了一句）——加一个台数框，补的相机自动起名
    m_pCamCount = new QSpinBox(this);                   // 20261103 ZJH 台数
    m_pCamCount->setRange(1, 8);                        // 20261103 ZJH 1–8 台（一次触发每台各拍一张；再多凑组就慢了）
    m_pCamCount->setValue(1);                           // 20261103 ZJH 缺省一台
    m_pCamCount->setSuffix(tr(" 台"));                  // 20261103 ZJH 数字后面带单位
    m_pCamCount->setToolTip(tr("这个工位用几台相机：一次触发每台各拍一张，每台一个图像源；补的相机先挑方案里空着的，不够起新名字（先记成模拟相机，在顶栏「设备」里接真相机）"));  // 20261103 ZJH 悬停说清补的相机从哪来
    auto* pCamBox = new QWidget(this);                  // 20261103 ZJH 相机格 + 台数并排
    auto* pCamLay = new QHBoxLayout(pCamBox);           // 20261103 ZJH 横排
    pCamLay->setContentsMargins(0, 0, 0, 0);            // 20261103 ZJH 贴边（与别的行对齐）
    pCamLay->addWidget(m_pCamera, 1);                   // 20261103 ZJH 相机格占余下的宽
    pCamLay->addWidget(m_pCamCount);                    // 20261103 ZJH 台数靠右
    m_pCameraBox = pCamBox;                             // 20261103 ZJH 记下（对位时整块藏）
    pForm->addRow(m_pCameraLabel, pCamBox);             // 20261031 ZJH 相机一行
    m_pInspectCams = new QLabel(this);                  // 20261103 ZJH 多台时列出全部相机
    m_pInspectCams->setTextFormat(Qt::PlainText);       // 20261103 ZJH 相机名可能带任意字符，按纯文本显示
    m_pInspectCams->setWordWrap(true);                  // 20261103 ZJH 相机多时折行显示
    pForm->addRow(QString(), m_pInspectCams);           // 20261103 ZJH 不带字段名，挂在相机下面
    // 20261107 ZJH S1（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：对位的「拍照位置数」
    // 换成「对位方式」下拉 +「Mark 数」+ 相机台数。缺省对治具上的固定 Mark、2 个 Mark（主控定）；相机台数缺省跟着 Mark 数（一个点一台，同原来按点分），
    // 用户改过就不再跟（1 台 = 几个 Mark 一次拍完：现场相机数现场选）
    m_pAlignMode = new QComboBox(this);                    // 20261107 ZJH 对位方式
    for (const assembly::AsmChoice& c : assembly::asmAlignModeChoices()) {   // 20261107 ZJH 目录里的三种
        assembly::AsmAlignMode e = assembly::AsmAlignMode::Custom;          // 20261107 ZJH 这一项的方式
        assembly::asmAlignModeFromKey(c.strId, &e);                         // 20261107 ZJH 键 → 方式
        m_pAlignMode->addItem(c.strLabel, c.strId);                         // 20261107 ZJH 显示名 + 键
        m_pAlignMode->setItemData(m_pAlignMode->count() - 1, assembly::asmAlignModeTip(e), Qt::ToolTipRole);   // 20261107 ZJH 展开时悬停看各自生成什么
    }
    m_pAlignMode->setCurrentIndex(m_pAlignMode->findData(QStringLiteral("fixture")));   // 20261107 ZJH 缺省对治具上的固定 Mark
    m_pAlignMode->setToolTip(m_pAlignMode->currentData(Qt::ToolTipRole).toString());   // 20261107 ZJH 收着时悬停看当前这种
    pForm->addRow(tr("对位方式"), m_pAlignMode);           // 20261107 ZJH 对位方式一行
    m_pMarks = new QSpinBox(this);                         // 20261107 ZJH Mark 数
    m_pMarks->setRange(1, assembly::asmAlignMaxMarks(assembly::AsmAlignMode::Fixture));   // 20261107 ZJH 1–这种方式的上限
    m_pMarks->setValue(2);                                 // 20261107 ZJH 缺省 2 个 Mark
    m_pMarks->setSuffix(tr(" 个 Mark"));                   // 20261107 ZJH 数字后面带单位
    m_pMarks->setToolTip(tr("产品上有几个 Mark：一个 Mark 一个点（对基准一行「目标+对象」，另两种一行目标 + 一行对象）"));   // 20261107 ZJH 悬停说一个 Mark 生成几行
    m_pAlignCamCount = new QSpinBox(this);                 // 20261107 ZJH 相机台数
    m_pAlignCamCount->setRange(1, m_pMarks->value());      // 20261107 ZJH 1–Mark 数（多了用不上）
    m_pAlignCamCount->setValue(m_pMarks->value());         // 20261107 ZJH 缺省一个点一台（同原来按点分）
    m_pAlignCamCount->setSuffix(tr(" 台相机"));            // 20261107 ZJH 数字后面带单位
    m_pAlignCamCount->setToolTip(tr("这个工位用几台相机：Mark 按相机轮流分（1 台 = 几个 Mark 一次拍完）；先挑方案里空着的，不够起新名字（先记成模拟相机）"));   // 20261107 ZJH 悬停说怎么分、从哪挑
    m_pMarkBox = new QWidget(this);                        // 20261107 ZJH Mark 数 + 相机台数并排
    auto* pMarkLay = new QHBoxLayout(m_pMarkBox);          // 20261107 ZJH 横排
    pMarkLay->setContentsMargins(0, 0, 0, 0);              // 20261107 ZJH 贴边（与别的行对齐）
    pMarkLay->addWidget(m_pMarks);                         // 20261107 ZJH Mark 数
    pMarkLay->addWidget(m_pAlignCamCount);                 // 20261107 ZJH 相机台数
    pMarkLay->addStretch(1);                               // 20261107 ZJH 靠左
    pForm->addRow(tr("Mark 数"), m_pMarkBox);              // 20261107 ZJH Mark 数一行
    m_pAlignCams = new QLabel(this);                       // 20261024 ZJH 对位：按点分到的相机
    m_pAlignCams->setTextFormat(Qt::PlainText);            // 20261031 ZJH 相机名可能带任意字符，按纯文本显示
    m_pAlignCams->setWordWrap(true);                       // 20261031 ZJH 相机多时折行显示
    pForm->addRow(QString(), m_pAlignCams);                // 20261031 ZJH 不带字段名，挂在拍照位置下面
    // 20261103 ZJH P5（原型 stationDialog）：对位的工艺模板与运控平台——建好后在六步页「① 拍照位置」「② 标定」里照样能改
    m_pTemplate = new QComboBox(this);                     // 20261103 ZJH 工艺模板
    for (const assembly::AsmChoice& c : assembly::asmTemplateChoices()) {   // 20261103 ZJH 目录里的三种核心模板（复检是叠加的段，不在这里选）
        if (c.strId == QLatin1String("guide") || c.strId == QLatin1String("place") || c.strId == QLatin1String("pick")) m_pTemplate->addItem(c.strLabel, c.strId);
    }
    // 20261103 ZJH 悬停说三种的区别（20261107 ZJH S1：对位方式只对引导对位 / 贴装生效，选对基准照上料定位建；只拾取不论方式都建成料位置）
    m_pTemplate->setToolTip(tr("引导对位：拍目标 → 拍对象 → 算偏差 → 走平台（可闭环、可复检）；贴装：放下后上看相机拍不到它（开环）；只拾取：拍料求抓取位姿（对位方式不生效，建成一个料位置）。"
                               "对位方式选对基准时照上料定位建（引导对位、开环）"));
    pForm->addRow(tr("工艺模板"), m_pTemplate);             // 20261103 ZJH 工艺模板一行
    m_pPlatform = new QComboBox(this);                     // 20261103 ZJH 运控平台
    for (const assembly::AsmChoice& c : assembly::asmPlatformChoices()) m_pPlatform->addItem(c.strLabel, c.strId);   // 20261103 ZJH 四种平台
    if (auto* pItems = qobject_cast<QStandardItemModel*>(m_pPlatform->model())) {   // 20261103 ZJH 标准项模型才能把单项灰掉
        const QVector<assembly::AsmChoice> vecPlat = assembly::asmPlatformChoices();   // 20261103 ZJH 同一份目录
        for (int i = 0; i < vecPlat.size() && i < m_pPlatform->count(); ++i) {     // 20261103 ZJH 逐项
            if (vecPlat.at(i).bAvailable) continue;                                // 20261103 ZJH 能选的不动
            pItems->item(i)->setEnabled(false);                                    // 20261103 ZJH 灰掉
            pItems->item(i)->setToolTip(vecPlat.at(i).strWhyNot);                  // 20261103 ZJH 悬停说出处
        }
    }
    m_pPlatform->setToolTip(tr("平台的轴向、UVW 连接点、机械手基座在「② 标定」里设（标定走位与运动输出按它换算）"));   // 20261103 ZJH 悬停说在哪设细节
    pForm->addRow(tr("运控平台"), m_pPlatform);             // 20261103 ZJH 运控平台一行
    // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：图像来源一行（同新建方案框）——
    // 相机 / 图片文件夹 / 单张图片；选文件夹或图片当场弹选择框，路径写在后面。检测写进它的图像源、对位写进名下每个位置工位；缺省相机（往已有方案里加）
    auto* pSrcBox = new QWidget(this);                     // 20261104 ZJH 下拉 + 路径 + 选… 并排
    auto* pSrcLay = new QHBoxLayout(pSrcBox);              // 20261104 ZJH 横排
    pSrcLay->setContentsMargins(0, 0, 0, 0);               // 20261104 ZJH 贴边（与别的行对齐）
    m_pSource = new QComboBox(pSrcBox);                    // 20261104 ZJH 来源下拉
    m_pSource->addItems({tr("相机"), tr("图片文件夹"), tr("单张图片")});   // 20261104 ZJH 0 相机 / 1 图片文件夹 / 2 单张图片（次序与 onCreate 的取值一一对应）
    m_pSource->setToolTip(tr("这个工位先从哪儿取图：相机；或者先用图片文件夹 / 单张图片调（不用开相机）。对位工位每个拍照位置都读它；建好后检测在图像源里、对位在「① 拍照位置」的卡上随时改"));
    pSrcLay->addWidget(m_pSource);                         // 20261104 ZJH 下拉
    m_pSourcePath = new QLabel(pSrcBox);                   // 20261104 ZJH 选好的路径
    m_pSourcePath->setTextFormat(Qt::PlainText);           // 20261104 ZJH 路径按纯文本显示
    m_pSourcePath->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));   // i18n: skip（样式）
    pSrcLay->addWidget(m_pSourcePath, 1);                  // 20261104 ZJH 路径占余下的宽
    m_pSourcePick = new QPushButton(tr("选…"), pSrcBox);   // 20261104 ZJH 重选文件夹 / 图片
    m_pSourcePick->setAutoDefault(false);                  // 20261104 ZJH 回车不点它
    pSrcLay->addWidget(m_pSourcePick);                     // 20261104 ZJH 放在最右
    pForm->addRow(buddyLabel(tr("图像来源"), m_pSource, this), pSrcBox);   // 20261104 ZJH 图像来源一行
    // 20261104 ZJH 用户换了来源：选文件夹 / 图片当场弹选择框
    connect(m_pSource, &QComboBox::currentIndexChanged, this, [this](int nIndex) {
        // 20261104 ZJH 评审 M3：换了种类先丢掉原来的路径（不然文件夹换成单张图片再取消，建出来 source=file、imageFile=目录）
        m_strSourcePath.clear();
        syncSourcePath();                     // 20261104 ZJH 先按新来源显隐
        if (nIndex != 0) pickSourcePath();    // 20261104 ZJH 文件夹 / 图片：当场选路径
    });
    connect(m_pSourcePick, &QPushButton::clicked, this, [this] { pickSourcePath(); });   // 20261104 ZJH 点「选…」：重选
    syncSourcePath();                                      // 20261104 ZJH 按缺省（相机）摆一遍
    pOuter->addLayout(pForm);  // 20261031 ZJH 表单放进外层竖排
    // 20261024 ZJH 说明（20261026 ZJH P2-c4：多相机每台一个图像源）——20261028 ZJH P3-h：挪进上面「类型」后面的 ⓘ
    m_pError = new QLabel(this);                           // 20261024 ZJH 拒绝原因
    m_pError->setTextFormat(Qt::PlainText);                // 20261031 ZJH 原因来自方案层，按纯文本显示
    m_pError->setWordWrap(true);  // 20261031 ZJH 原因长时折行
    m_pError->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorNgText.name()));   // i18n: skip（样式）
    m_pError->hide();                                      // 20261024 ZJH 拒了才露
    pOuter->addWidget(m_pError);  // 20261031 ZJH 红字行放在表单下面
    auto* pButtons = new QHBoxLayout();                    // 20261024 ZJH 按钮行（靠右；不设默认按钮：回车不等于「加工位」）
    pButtons->addStretch(1);      // 20261031 ZJH 弹簧把按钮顶到右边
    m_pCancel = new QPushButton(tr("取消"), this);           // 20261031 ZJH 「取消」按钮
    m_pCancel->setAutoDefault(false);                      // 20261031 ZJH 不做自动默认按钮，回车不会误触
    connect(m_pCancel, &QPushButton::clicked, this, &QDialog::reject);   // 20261024 ZJH 取消：什么都不改
    pButtons->addWidget(m_pCancel);                        // 20261031 ZJH 「取消」放进按钮行
    m_pCreate = new QPushButton(tr("加工位"), this);          // 20261031 ZJH 「加工位」按钮
    m_pCreate->setAutoDefault(false);                      // 20261031 ZJH 同样不做自动默认按钮：回车不等于「加工位」
    connect(m_pCreate, &QPushButton::clicked, this, [this] { onCreate(); });   // 20261024 ZJH 加
    pButtons->addWidget(m_pCreate);                        // 20261031 ZJH 「加工位」放在最右
    pOuter->addLayout(pButtons);  // 20261031 ZJH 按钮行放到最下面
    connect(m_pKind, &QComboBox::currentIndexChanged, this, [this] { onKindChanged(); });   // 20261024 ZJH 换类型
    // 20261107 ZJH S1 三个控件的联动：方式换了 Mark 数上限跟着；Mark 数换了相机台数上限跟着、没改过的台数也跟着；台数换了重分相机
    connect(m_pAlignMode, &QComboBox::currentIndexChanged, this, [this] {
        m_pAlignMode->setToolTip(m_pAlignMode->currentData(Qt::ToolTipRole).toString());   // 20261107 ZJH 悬停换成这一种的说明
        assembly::AsmAlignMode e = assembly::AsmAlignMode::Custom;                         // 20261107 ZJH 此刻的方式
        assembly::asmAlignModeFromKey(m_pAlignMode->currentData().toString(), &e);
        m_pMarks->setMaximum(std::max(1, assembly::asmAlignMaxMarks(e)));                  // 20261107 ZJH 上限跟着方式（超了 QSpinBox 自己钳）
        syncAlign();                                                                       // 20261107 ZJH 重分相机
    });
    connect(m_pMarks, &QSpinBox::valueChanged, this, [this](int n) {   // 20261107 ZJH 换了 Mark 数
        m_bCamSyncing = true;                                          // 20261107 ZJH 下面是程序化改台数：不算用户改过
        m_pAlignCamCount->setMaximum(n);                               // 20261107 ZJH 台数上限 = Mark 数
        if (!m_bCamTouched) m_pAlignCamCount->setValue(n);             // 20261107 ZJH 没改过：跟着（一个点一台）
        m_bCamSyncing = false;
        syncAlign();                                                   // 20261107 ZJH 重分相机
    });
    connect(m_pAlignCamCount, &QSpinBox::valueChanged, this, [this] {   // 20261107 ZJH 换了台数
        if (!m_bCamSyncing) m_bCamTouched = true;                       // 20261107 ZJH 用户亲手改的：之后不再跟 Mark 数
        syncAlign();                                                    // 20261107 ZJH 重分相机
    });
    connect(m_pCamCount, &QSpinBox::valueChanged, this, [this] { syncInspect(); });         // 20261103 ZJH 台数变了：重列相机
    connect(m_pCamera, &QComboBox::currentTextChanged, this, [this] { syncInspect(); });    // 20261103 ZJH 第一台换了：补的那几台跟着避开
    onKindChanged();   // 20261024 ZJH 起始：检测（藏对位那几格）
}

// 20261103 ZJH 检测工位的全部相机：相机格（可填多台）按台数补齐
QStringList AddStationDialog::inspectionCameras() const {
    return inspectionCamerasOf(m_pCamera->currentText(), m_pCamCount->value(), m_lstKnownCameras, m_lstTakenCameras, tr("相机"));   // 20261103 ZJH 同新建方案框
}

// 20261103 ZJH 多台时把全部相机列成一行（一台不列：相机格里看得见）
void AddStationDialog::syncInspect() {
    const QStringList lst = inspectionCameras();   // 20261103 ZJH 此刻会建的相机
    m_pInspectCams->setText(tr("共 %1 台：%2（每台一个图像源；建好后在图像源页里改读哪台、加 / 移除相机）").arg(lst.size()).arg(lst.join(tr("、"))));   // 20261103 ZJH 分隔符也译
    if (m_pForm) m_pForm->setRowVisible(m_pInspectCams, m_pKind->currentIndex() == 0 && lst.size() > 1);   // 20261103 ZJH 检测且多台才露（整行藏：不留空行）
}

// 20261031 ZJH 切检测或对位：没改过的缺省名换成新类型的，相机格与拍照位置格互换显隐
void AddStationDialog::onKindChanged() {
    const bool bAlign = m_pKind->currentIndex() == 1;   // 20261024 ZJH 对位
    if (m_pName->text() == m_strAutoName) {             // 20261024 ZJH 名字没改过：换成新类型的缺省名
        m_strAutoName = nextFreeName(bAlign ? tr("对位") : tr("工位"), m_lstTakenNames);  // 20261031 ZJH 按新类型重算一个没被占的缺省名
        m_pName->setText(m_strAutoName);   // 20261031 ZJH 写进名字框，并记作新的缺省名
    }
    m_pCameraLabel->setVisible(!bAlign);   // 20261024 ZJH 检测：相机
    m_pCameraBox->setVisible(!bAlign);     // 20261103 ZJH 检测才露相机下拉框与台数
    if (m_pForm) m_pForm->setRowVisible(m_pAlignMode, bAlign);   // 20261107 ZJH S1 对位才露对位方式（整行藏：不留空行）
    if (m_pForm) m_pForm->setRowVisible(m_pMarkBox, bAlign);     // 20261107 ZJH S1 对位才露 Mark 数 + 相机台数
    m_pAlignCams->setVisible(bAlign);      // 20261031 ZJH 对位才露分到的相机
    if (m_pForm) m_pForm->setRowVisible(m_pTemplate, bAlign);   // 20261103 ZJH P5 对位才露工艺模板（整行藏：不留空行）
    if (m_pForm) m_pForm->setRowVisible(m_pPlatform, bAlign);   // 20261103 ZJH P5 对位才露运控平台
    syncAlign();    // 20261031 ZJH 刷新按点分到的相机那行字
    syncInspect();  // 20261103 ZJH 刷新检测的全部相机那行字（对位时藏起）
}

// 20261031 ZJH 对位工位分到的相机：先挑方案里空着的（20261107 ZJH S1 按相机台数挑，原来一个点一台）
QStringList AddStationDialog::alignCameras() const {
    return autoAlignCameras(m_pAlignCamCount->value(), m_lstKnownCameras, m_lstTakenCameras, tr("相机"));   // 20261107 ZJH 跳过别的工位用着的、不够起新名字
}

// 20261031 ZJH 把分到的相机写成一行说明
void AddStationDialog::syncAlign() {
    m_pAlignCams->setText(tr("相机：%1（Mark 按相机轮流分；建好后在「① 拍照位置」表里逐行改）").arg(alignCameras().join(tr("、"))));   // 20261024 ZJH 分隔符也译
}

// 20261031 ZJH 点「加工位」：拼好一行交给开框的人，拒了写红字不关框，成了记下告警再关框
void AddStationDialog::onCreate() {
    NewStationRow row;                                  // 20261024 ZJH 交出去的一行
    row.bAlign = m_pKind->currentIndex() == 1;          // 20261024 ZJH 对位？
    row.strName = m_pName->text();                      // 20261024 ZJH 名字（方案去空白、查重名）
    assembly::asmAlignModeFromKey(m_pAlignMode->currentData().toString(), &row.eAlignMode);   // 20261107 ZJH S1 对位方式（检测行不看）
    row.nMarks = m_pMarks->value();                     // 20261107 ZJH S1 Mark 数（检测行不看）
    row.lstCameras = row.bAlign ? alignCameras() : inspectionCameras();   // 20261024 ZJH 相机（20261026 ZJH P2-c4：一格可填多台；目录名不切；20261103 ZJH 按台数补齐）
    if (row.bAlign) {                                   // 20261103 ZJH P5 对位：工艺模板与运控平台
        row.strTemplate = m_pTemplate->currentData().toString();   // 20261103 ZJH guide / place / pick
        row.strPlatform = m_pPlatform->currentData().toString();   // 20261103 ZJH xyd / uvw / dxy / robot
    }
    // 20261104 ZJH P5-5 图像来源与路径（相机来源不写路径；读盘没选路径照样建，图像源会说去哪儿填，同新建方案框）
    static const char* const s_szSources[] = {"camera", "folder", "file"};   // 20261104 ZJH 与图像源「图像来源」的存盘取值一致
    const int nSource = std::clamp(m_pSource->currentIndex(), 0, 2);           // 20261104 ZJH 防御：越界按相机
    row.strImageSource = QString::fromLatin1(s_szSources[nSource]);           // 20261104 ZJH 来源
    row.strImageFile = nSource == 0 ? QString() : m_strSourcePath;            // 20261104 ZJH 路径
    QString strErr;                                     // 20261024 ZJH 拒绝原因 / 告警
    if (!m_fnCreate || !m_fnCreate(row, &strErr)) {     // 20261024 ZJH 拒了（没给落盘的也算拒）：写红字、框不关
        m_pError->setText(strErr.isEmpty() ? tr("加不了这个工位") : strErr);  // 20261031 ZJH 没给原因时给一句通用的
        m_pError->show();    // 20261031 ZJH 露出红字行
        return;              // 20261031 ZJH 拒了：框不关，等用户改了再点
    }
    m_strWarning = strErr;   // 20261024 ZJH 加成了：告警（重装没成）交给开框的人
    accept();                // 20261024 ZJH 关框
}

// 20261104 ZJH P5-5 来源一行：相机藏路径与「选…」，读盘的写选了什么（长路径中间省略、全文进悬停；没选写一句）
void AddStationDialog::syncSourcePath() {
    const bool bCamera = m_pSource->currentIndex() == 0;   // 20261104 ZJH 相机来源
    m_pSourcePath->setVisible(!bCamera);                   // 20261104 ZJH 相机不要路径
    m_pSourcePick->setVisible(!bCamera);                   // 20261104 ZJH 相机不要「选…」
    if (m_strSourcePath.isEmpty()) {                       // 20261104 ZJH 还没选
        m_pSourcePath->setText(tr("（还没选：点「选…」）"));
        m_pSourcePath->setToolTip(QString());              // 20261104 ZJH 没有全文可看
        return;                                            // 20261104 ZJH 摆完
    }
    m_pSourcePath->setText(m_pSourcePath->fontMetrics().elidedText(m_strSourcePath, Qt::ElideMiddle, 260));   // 20261104 ZJH 长路径中间省略（框不被撑宽）
    m_pSourcePath->setToolTip(m_strSourcePath);            // 20261104 ZJH 全文
}

// 20261104 ZJH P5-5 弹选择框——图片文件夹选目录、单张图片选文件；口子注入时交给口子（用例免弹）。取消不动原来的
void AddStationDialog::pickSourcePath() {
    const int nIndex = m_pSource->currentIndex();   // 20261104 ZJH 此刻的来源
    if (nIndex == 0) return;                         // 20261104 ZJH 相机来源不选路径
    const bool bFolder = nIndex == 1;                // 20261104 ZJH 图片文件夹 = 选目录
    QString strPicked;                               // 20261104 ZJH 选到的
    if (m_fnPickPath) {                              // 20261104 ZJH 用例口子
        strPicked = m_fnPickPath(bFolder, m_strSourcePath);
    } else if (bFolder) {                            // 20261104 ZJH 真弹：选目录框
        strPicked = QFileDialog::getExistingDirectory(this, tr("选图片文件夹"), m_strSourcePath);
    } else {                                         // 20261104 ZJH 真弹：选图片文件框（过滤器同新建方案框）
        strPicked = QFileDialog::getOpenFileName(this, tr("选图片"), m_strSourcePath, tr("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
    }
    if (!strPicked.isEmpty()) m_strSourcePath = strPicked;   // 20261104 ZJH 选了才换（取消留着原来的）
    syncSourcePath();                                        // 20261104 ZJH 路径写进标签
}

}  // namespace quartz::ui
