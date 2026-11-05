// 20261027 ZJH P2-h2：存储与存图——系统设置页里的一节（见头文件；由 StorageSettingsDialog 改来）
#include "StorageSettingsPanel.h"
#include "PermGuard.h"       // 20261027 ZJH 评审 1：提交前再核「系统设置」能力
#include "PersistFooter.h"   // 20260927 ZJH storageBytesText：状态页与底栏同一个字节写法
#include "Theme.h"
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（InfoTip / withInfoTip / addTabInfoTip）
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>   // 20261021 ZJH HC13-P5：导出完成时窗口还在不在
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260927 ZJH 格式下拉：数据值是 ImageWriter 的格式名；文字带上本机实测（真 20 MP 图写 E 盘，bench20mp），选的人一眼知道代价
void fillFormats(QComboBox* p) {
    // 20261031 ZJH BMP：无损、写得最快、文件最大
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "BMP（无损、最快：20 MP 约 41 ms / 19 MB）"), QStringLiteral("bmp"));
    // 20261031 ZJH TIFF LZW：无损压缩，慢一些、文件小
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "TIFF LZW（无损压缩：约 132 ms / 4.5 MB）"), QStringLiteral("tiff lzw"));
    // 20261031 ZJH TIFF 不压缩：快、文件大
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "TIFF（不压缩：约 44 ms / 19 MB）"), QStringLiteral("tiff"));
    // 20261031 ZJH PNG：无损、最慢
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "PNG（无损、慢：约 425 ms / 5 MB）"), QStringLiteral("png"));
    // 20261031 ZJH JPEG：有损、文件最小，质量由「JPEG 质量」定
    p->addItem(QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "JPEG（有损、小：约 40 ms / 3.8 MB）"), QStringLiteral("jpeg"));
}

// 20260930 ZJH P6f：存图方式的界面文字按枚举另译一份——vision::imageSaveModeLabel 是中文原文，它还进存储设置的审计摘要与落盘日志（留中文，裁定 P6-g）
QString imageSaveModeText(vision::ImageSaveMode m) {
    switch (m) {  // 20261031 ZJH 按枚举逐个给译文
    // 20261031 ZJH 不存图
    case vision::ImageSaveMode::Off:    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "不存图");
    // 20261031 ZJH 全部存
    case vision::ImageSaveMode::All:    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "全部存");
    // 20261031 ZJH 只存 NG
    case vision::ImageSaveMode::NgOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "只存 NG");
    // 20261031 ZJH 只存 OK
    case vision::ImageSaveMode::OkOnly: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "只存 OK");
    // 20261031 ZJH 抽样存
    case vision::ImageSaveMode::Sample: return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "抽样");
    }
    return QString();  // 20261031 ZJH 枚举值之外：空串
}

// 20261031 ZJH 存图条件下拉：五种方式按固定顺序加，数据是英文名
void fillModes(QComboBox* p) {
    // 20261031 ZJH 逐个存图方式，顺序就是下拉里的顺序
    for (vision::ImageSaveMode m : {vision::ImageSaveMode::Off, vision::ImageSaveMode::All, vision::ImageSaveMode::NgOnly,
                                    vision::ImageSaveMode::OkOnly, vision::ImageSaveMode::Sample}) {
        p->addItem(imageSaveModeText(m), QString::fromLatin1(vision::imageSaveModeName(m)));   // 数据是英文名，文字只上屏
    }
}

// 20261031 ZJH 下拉按数据选中，找不到就落第 0 项
void selectData(QComboBox* p, const QString& strData) {
    const int n = p->findData(strData);  // 20261031 ZJH 数据对应的下标，找不到为负
    p->setCurrentIndex(n >= 0 ? n : 0);  // 20261031 ZJH 找不到时落第 0 项
}

// 20261028 ZJH P3-h（设计 §8，审核 V13）：原来这里的 dimLabel（次要色折行说明、换主题重新上色）去掉了——四段常驻说明都收进
// 紧跟在所解释那一项后面的 ⓘ（原字原样 tr），ⓘ 自己跟主题

// 20261027 ZJH 评审 1：数据根这一格打了字没回车就走开（点别处、切窗口）——退回已生效的值，结果行说一句
QString rootNotCommittedText() {
    return QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "数据根目录没改：输完按回车（或用「浏览…」选）才算数");  // 20261031 ZJH 数据根打了字没回车就走开时，结果行用的这句
}

constexpr int kColStation = 0;  // 20261031 ZJH 覆盖表第 0 列：工位名
constexpr int kColMode = 1;     // 20261031 ZJH 覆盖表第 1 列：存图条件
constexpr int kColFmtNg = 2;    // 20261031 ZJH 覆盖表第 2 列：NG 格式
constexpr int kColFmtOk = 3;    // 20261031 ZJH 覆盖表第 3 列：OK 格式

}

// 20261031 ZJH 构造：总开关、数据根、结果行，加四个页签，再接改一项就提交的连接与状态刷新定时器
StorageSettingsPanel::StorageSettingsPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("storageSettingsPanel"));  // 20261031 ZJH 对象名，供样式表与用例找
    auto* pLayout = new QVBoxLayout(this);                  // 20261031 ZJH 自上而下的竖排

    // ---- 总体（标签页之上：总开关与数据根是「全都管」的两项）----
    m_pChkEnabled = new QCheckBox(tr("落盘：检测记录写进记录库，按下面的条件存图"), this);
    pLayout->addWidget(m_pChkEnabled);  // 20261031 ZJH 总开关放在最上面
    auto* pRowRoot = new QHBoxLayout;   // 20261031 ZJH 数据根一行
    pRowRoot->addWidget(new QLabel(tr("数据根目录"), this));  // 20261031 ZJH 字段名
    // 20261028 ZJH P3-h：数据根的说明收进字段名后面的 ⓘ（原来是这一行下面一段常驻小字）
    pRowRoot->addWidget(new InfoTip(tr("图放在 <数据根>/images/日期/工位/OK|NG，记录库是 <数据根>/db/records.sqlite。"
                                       "建议放独立的数据盘：与系统盘、文件夹回放读盘同盘会抢带宽。不能是盘根、不能是网络路径。改数据根重启后生效。"), this), 0, Qt::AlignVCenter);
    m_pEditRoot = new QLineEdit(this);  // 20261031 ZJH 数据根输入框
    m_pEditRoot->setObjectName(QStringLiteral("storageRoot"));  // 20261031 ZJH 用例找它
    m_pEditRoot->setPlaceholderText(tr("空 = 程序目录下的 data"));     // 20261031 ZJH 空着时的灰字提示
    pRowRoot->addWidget(m_pEditRoot, 1);                        // 20261031 ZJH 输入框占满本行余下的宽
    auto* pBtnBrowse = new QPushButton(tr("浏览…"), this);        // 20261031 ZJH 「浏览…」按钮
    // 20261031 ZJH 点「浏览…」：弹选目录框，选定就填进去并当场提交数据根
    connect(pBtnBrowse, &QPushButton::clicked, this, [this] {
        // 20261027 ZJH 选文件框从页上弹（2 级）；选定即提交（同在框里改完）
        const QString strDir = QFileDialog::getExistingDirectory(this, tr("选数据根目录（建议独立的数据盘）"), m_pEditRoot->text());
        if (strDir.isEmpty()) return;  // 20261031 ZJH 用户取消：不改
        m_pEditRoot->setText(QDir::toNativeSeparators(strDir));  // 20261031 ZJH 按本机分隔符填进输入框
        m_bRootCommit = true;   // 20261027 ZJH 选定 = 交数据根
        commitFromUi();         // 20261031 ZJH 走提交
        m_bRootCommit = false;  // 20261031 ZJH 交完复位
    });
    pRowRoot->addWidget(pBtnBrowse);  // 20261031 ZJH 「浏览…」放在最右
    pLayout->addLayout(pRowRoot);     // 20261031 ZJH 数据根一行放进竖排
    // 20261027 ZJH 一行结果：改动生效了 / 被拒的原因（原来是确定时弹告警框）
    m_pNote = new QLabel(this);
    m_pNote->setObjectName(QStringLiteral("storageNote"));  // 20261031 ZJH 用例找它
    m_pNote->setTextFormat(Qt::PlainText);                  // 20261031 ZJH 原因来自外部，按纯文本显示
    m_pNote->setWordWrap(true);  // 20261031 ZJH 原因长时折行
    pLayout->addWidget(m_pNote);  // 20261031 ZJH 结果行放在数据根下面

    auto* pTabs = new QTabWidget(this);  // 20261031 ZJH 四个页签
    pLayout->addWidget(pTabs, 1);        // 20261031 ZJH 页签占掉竖向的剩余空间

    // ================= 存图 =================
    {
        auto* pPage = new QWidget(pTabs);  // 20261031 ZJH 「存图」页
        auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 页内竖排
        auto* pForm = new QFormLayout;      // 20261031 ZJH 上面的表单
        m_pCmbMode = new QComboBox(pPage);  // 20261031 ZJH 存图条件下拉
        fillModes(m_pCmbMode);              // 20261031 ZJH 填五种存图方式
        // 20261028 ZJH P3-h：存图的说明收进字段名「存图条件」后面的 ⓘ（原来是表单下面一段常驻小字）
        pForm->addRow(withInfoTip(buddyLabel(tr("存图条件"), m_pCmbMode, pPage),   // 20261028 ZJH P3-h 评审 3：字段名带伙伴（同原来 addRow(字串, 字段)）
                                  tr("NG = 工位判不合格（停线 / 换型打断的那一轮只写记录不存图）。一条写图线程每秒约写 25 张 20 MP 的 BMP 或 JPEG——"
                                     "高节拍下「全部存」写不过来的会被拒，底栏「存图」格里有张数。立即生效。"), pPage),
                      m_pCmbMode);
        auto* pRowSample = new QHBoxLayout;  // 20261031 ZJH 抽样一行：间隔与 NG 全存
        m_pSpinSample = new QSpinBox(pPage);  // 20261031 ZJH 抽样间隔
        m_pSpinSample->setRange(1, 1000000);  // 20261031 ZJH 至少每 1 件存 1 件
        m_pSpinSample->setPrefix(tr("每 "));   // 20261031 ZJH 前缀「每 」
        m_pSpinSample->setSuffix(tr(" 件存 1 件"));  // 20261031 ZJH 后缀「 件存 1 件」
        m_pChkKeepNg = new QCheckBox(tr("NG 仍然全存"), pPage);  // 20261031 ZJH 抽样时 NG 仍然全存
        pRowSample->addWidget(m_pSpinSample);                // 20261031 ZJH 间隔在左
        pRowSample->addWidget(m_pChkKeepNg);                 // 20261031 ZJH 勾选框在右
        pRowSample->addStretch(1);  // 20261031 ZJH 弹簧把两项靠左
        pForm->addRow(tr("抽样"), pRowSample);                 // 20261031 ZJH 抽样一行
        m_pCmbFmtNg = new QComboBox(pPage);                  // 20261031 ZJH NG 图格式下拉
        fillFormats(m_pCmbFmtNg);   // 20261031 ZJH 填五种格式
        pForm->addRow(tr("NG 图格式"), m_pCmbFmtNg);            // 20261031 ZJH NG 图格式一行
        m_pCmbFmtOk = new QComboBox(pPage);                  // 20261031 ZJH OK 图格式下拉
        fillFormats(m_pCmbFmtOk);   // 20261031 ZJH 填五种格式
        pForm->addRow(tr("OK 图格式"), m_pCmbFmtOk);            // 20261031 ZJH OK 图格式一行
        m_pSpinQuality = new QSpinBox(pPage);                // 20261031 ZJH JPEG 质量
        m_pSpinQuality->setRange(1, 100);                    // 20261031 ZJH 1 到 100
        pForm->addRow(tr("JPEG 质量"), m_pSpinQuality);        // 20261031 ZJH JPEG 质量一行
        pV->addLayout(pForm);  // 20261031 ZJH 表单放进页内竖排
        pV->addWidget(new QLabel(tr("按工位覆盖（按工位名，对所有方案里同名的工位都生效）"), pPage));  // 20261031 ZJH 覆盖表的说明
        m_pTblOverrides = new QTableWidget(pPage);           // 20261031 ZJH 按工位覆盖表
        m_pTblOverrides->setColumnCount(4);                  // 20261031 ZJH 四列：工位、存图条件、NG 格式、OK 格式
        m_pTblOverrides->setHorizontalHeaderLabels({tr("工位"), tr("存图条件"), tr("NG 格式"), tr("OK 格式")});  // 20261031 ZJH 列头文字
        m_pTblOverrides->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20260927 ZJH 不用 ResizeToContents（记忆：逐项 setItem 时 O(n²) 卡死）
        m_pTblOverrides->horizontalHeader()->setStretchLastSection(true);   // 20260927 ZJH 截图复核：末列铺满，表头右端不留一截空白
        m_pTblOverrides->verticalHeader()->hide();  // 20261031 ZJH 不要行号列
        pV->addWidget(m_pTblOverrides, 1);          // 20261031 ZJH 覆盖表占掉页内余下的高
        pTabs->addTab(pPage, tr("存图"));             // 20261031 ZJH 挂成「存图」页签
    }

    // ================= 磁盘与清理 =================
    {
        auto* pPage = new QWidget(pTabs);  // 20261031 ZJH 「磁盘与清理」页
        auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 页内竖排
        auto* pForm = new QFormLayout;      // 20261031 ZJH 表单
        m_pSpinMaxGB = new QDoubleSpinBox(pPage);  // 20261031 ZJH 图占用上限
        m_pSpinMaxGB->setRange(0.0, 1.0e6);        // 20261031 ZJH 0 到一百万 GB
        m_pSpinMaxGB->setDecimals(1);              // 20261031 ZJH 一位小数
        m_pSpinMaxGB->setSuffix(QStringLiteral(" GB"));  // 20261031 ZJH 单位 GB
        m_pSpinMaxGB->setSpecialValueText(tr("不限"));     // 20261031 ZJH 0 时显示「不限」
        pForm->addRow(tr("图占用上限"), m_pSpinMaxGB);        // 20261031 ZJH 图占用上限一行
        m_pSpinMinFreeGB = new QDoubleSpinBox(pPage);    // 20261031 ZJH 数据盘至少留
        m_pSpinMinFreeGB->setRange(0.0, 1.0e5);          // 20261031 ZJH 0 到十万 GB
        m_pSpinMinFreeGB->setDecimals(1);                // 20261031 ZJH 一位小数
        m_pSpinMinFreeGB->setSuffix(QStringLiteral(" GB"));  // 20261031 ZJH 单位 GB
        m_pSpinMinFreeGB->setSpecialValueText(tr("不查"));     // 20261031 ZJH 0 时显示「不查」
        pForm->addRow(tr("数据盘至少留"), m_pSpinMinFreeGB);       // 20261031 ZJH 数据盘至少留一行
        // 20261031 ZJH 造一个天数框：0 到 3650 天，0 显示「不按天删」
        const auto daySpin = [pPage]() {
            auto* p = new QSpinBox(pPage);                   // 20261031 ZJH 天数框
            p->setRange(0, 3650);  // 20261031 ZJH 0 到 3650 天
            p->setSuffix(tr(" 天"));  // 20261031 ZJH 单位「天」
            p->setSpecialValueText(tr("不按天删"));              // 20261031 ZJH 0 时的显示
            return p;                // 20261031 ZJH 交回造好的框
        };
        m_pSpinOkDays = daySpin();   // 20261031 ZJH OK 图保留天数
        m_pSpinOkDays->setObjectName(QStringLiteral("storageOkDays"));  // 20261031 ZJH 用例找它
        pForm->addRow(tr("OK 图留"), m_pSpinOkDays);                      // 20261031 ZJH OK 图保留一行
        m_pSpinNgDays = daySpin();   // 20261031 ZJH NG 图保留天数
        m_pSpinNgDays->setObjectName(QStringLiteral("storageNgDays"));  // 20261031 ZJH 用例找它
        pForm->addRow(tr("NG 图留"), m_pSpinNgDays);                      // 20261031 ZJH NG 图保留一行
        m_pSpinNgKeepMin = daySpin();  // 20261031 ZJH NG 至少保留天数
        m_pSpinNgKeepMin->setSpecialValueText(tr("不保底"));               // 20261031 ZJH 0 时改显示「不保底」
        pForm->addRow(tr("NG 至少留（按容量删也不越过）"), m_pSpinNgKeepMin);        // 20261031 ZJH NG 至少保留一行
        auto* pRowFull = new QHBoxLayout;  // 20261031 ZJH 满了时怎么办一行
        m_pRadRoll = new QRadioButton(tr("滚动删最旧的（先删回放与 OK，再删够老的 NG）"), pPage);  // 20261031 ZJH 滚动删最旧的
        m_pRadStop = new QRadioButton(tr("停止存图并报警"), pPage);                    // 20261031 ZJH 停止存图并报警
        auto* pGroup = new QButtonGroup(pPage);  // 20261031 ZJH 两颗单选互斥
        pGroup->addButton(m_pRadRoll);           // 20261031 ZJH 滚动删入组
        pGroup->addButton(m_pRadStop);           // 20261031 ZJH 停存入组
        m_pRadRoll->setChecked(true);            // 20261031 ZJH 缺省滚动删
        pRowFull->addWidget(m_pRadRoll);         // 20261031 ZJH 滚动删在左
        pRowFull->addWidget(m_pRadStop);         // 20261031 ZJH 停存在右
        pRowFull->addStretch(1);                 // 20261031 ZJH 弹簧把两项靠左
        pForm->addRow(tr("到上限或剩余不足时"), pRowFull);  // 20261031 ZJH 满了时一行
        pV->addLayout(pForm);                      // 20261031 ZJH 表单放进页内竖排
        m_pChkSimulated = new QCheckBox(tr("模拟相机 / 文件夹回放 / 文件来源的工位也落盘（图进 images_replay，容量不够时最先删）"), pPage);  // 20261031 ZJH 模拟与回放来源的工位也落盘
        pV->addWidget(m_pChkSimulated);            // 20261031 ZJH 勾选框放在表单下面
        auto* pRowK = new QHBoxLayout;             // 20261031 ZJH 在写张数一行
        pRowK->addWidget(new QLabel(tr("每台相机最多同时在写"), pPage));  // 20261031 ZJH 前面的说明字
        m_pSpinInFlight = new QSpinBox(pPage);                  // 20261031 ZJH 每台相机最多同时在写的张数
        m_pSpinInFlight->setRange(1, 16);                       // 20261031 ZJH 1 到 16 张
        m_pSpinInFlight->setSuffix(tr(" 张"));                   // 20261031 ZJH 单位「张」
        pRowK->addWidget(m_pSpinInFlight);                      // 20261031 ZJH 调整框跟在说明后面
        pRowK->addStretch(1);  // 20261031 ZJH 弹簧把两项靠左
        pV->addLayout(pRowK);  // 20261031 ZJH 在写张数一行放进竖排
        pV->addStretch(1);     // 20261031 ZJH 页底弹簧，内容靠上
        // 20261028 ZJH P3-h：这一页的说明（管好几项：按天删、剩余不足、在写张数）收进页签「磁盘与清理」上的 ⓘ（原来是页底一段常驻小字）
        addTabInfoTip(pTabs, pTabs->addTab(pPage, tr("磁盘与清理")),
                      tr("按天删：「留 N 天」= 今天与之前的 N-1 天。剩余不足时绝不删 NG——剩余可能是别的程序占的，不拿证据去换；"
                         "删完仍不够就停止存图并报警。系统日期可疑（比上次见到的晚很多天）时按天清理自动暂停，到「状态」页确认后恢复。"
                         "每台相机在写的张数会从相机的像素池里扣块，改了要重启软件才生效；其余立即生效。"));
    }

    // ================= 记录与导出 =================
    {
        auto* pPage = new QWidget(pTabs);  // 20261031 ZJH 「记录与导出」页
        auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 页内竖排
        auto* pRowRec = new QHBoxLayout;    // 20261031 ZJH 记录库一行
        m_pChkRecords = new QCheckBox(tr("写记录库，保留"), pPage);  // 20261031 ZJH 写记录库的勾选框
        m_pSpinRecordDays = new QSpinBox(pPage);              // 20261031 ZJH 记录库保留天数
        m_pSpinRecordDays->setRange(0, 3650);                 // 20261031 ZJH 0 到 3650 天
        m_pSpinRecordDays->setSuffix(tr(" 天"));               // 20261031 ZJH 单位「天」
        m_pSpinRecordDays->setSpecialValueText(tr("一直留"));    // 20261031 ZJH 0 时显示「一直留」
        pRowRec->addWidget(m_pChkRecords);                    // 20261031 ZJH 勾选框在左
        pRowRec->addWidget(m_pSpinRecordDays);                // 20261031 ZJH 天数紧跟在后
        // 20261028 ZJH P3-h：记录库的说明收进「写记录库，保留 N 天」后面的 ⓘ（原来是这一行下面一段常驻小字）
        pRowRec->addWidget(new InfoTip(tr("每次检测一行：时刻、工位、方案、件号、判定、耗时、图路径与图的去向（已存 / 被拒 / 写失败 / 已清理 / 停存）、"
                                          "全部检查项与没通过的节点及原因。每行约 1 KB，10 件/秒一天约 0.9 GB（不算进图的上限）。立即生效。"), pPage), 0, Qt::AlignVCenter);
        pRowRec->addStretch(1);  // 20261031 ZJH 弹簧把几项靠左
        pV->addLayout(pRowRec);  // 20261031 ZJH 记录库一行放进竖排
        auto* pRowExp = new QHBoxLayout;  // 20261031 ZJH 导出一行：从、到、工位、按钮
        m_pDateFrom = new QDateEdit(QDate::currentDate(), pPage);  // 20261031 ZJH 起始日期，缺省今天
        m_pDateFrom->setCalendarPopup(true);                       // 20261031 ZJH 点开有日历
        m_pDateFrom->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 年-月-日
        m_pDateTo = new QDateEdit(QDate::currentDate(), pPage);       // 20261031 ZJH 结束日期，缺省今天
        m_pDateTo->setCalendarPopup(true);  // 20261031 ZJH 点开有日历
        m_pDateTo->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));    // 20261031 ZJH 年-月-日
        m_pCmbExportStation = new QComboBox(pPage);                   // 20261031 ZJH 导出哪个工位，打开这一节时填
        m_pBtnExport = new QPushButton(tr("导出 CSV…"), pPage);         // 20261031 ZJH 「导出 CSV…」按钮
        m_pBtnExport->hide();   // 20260927 ZJH 组合根注入了导出函数才显示
        pRowExp->addWidget(new QLabel(tr("从"), pPage));               // 20261031 ZJH 「从」
        pRowExp->addWidget(m_pDateFrom);  // 20261031 ZJH 起始日期
        pRowExp->addWidget(new QLabel(tr("到"), pPage));               // 20261031 ZJH 「到」
        pRowExp->addWidget(m_pDateTo);    // 20261031 ZJH 结束日期
        pRowExp->addWidget(m_pCmbExportStation);                      // 20261031 ZJH 工位下拉
        pRowExp->addWidget(m_pBtnExport);  // 20261031 ZJH 导出按钮
        pRowExp->addStretch(1);            // 20261031 ZJH 弹簧把几项靠左
        pV->addLayout(pRowExp);            // 20261031 ZJH 导出一行放进竖排
        m_pLblExport = new QLabel(pPage);  // 20261031 ZJH 导出结果行
        m_pLblExport->setTextFormat(Qt::PlainText);  // 20261031 ZJH 文件路径按纯文本显示
        m_pLblExport->setWordWrap(true);             // 20261031 ZJH 长路径折行
        m_pLblExport->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 允许鼠标选中复制路径
        pV->addWidget(m_pLblExport);                 // 20261031 ZJH 结果行放在导出一行下面
        // 20261031 ZJH 点「导出 CSV…」：核日期、给缺省文件名、弹另存框，选定后在后台导出
        connect(m_pBtnExport, &QPushButton::clicked, this, [this] {
            if (!m_fnExport) return;                 // 20261031 ZJH 没接导出函数：不做
            const QDate dFrom = m_pDateFrom->date();  // 20261031 ZJH 起始日期
            const QDate dTo = m_pDateTo->date();      // 20261031 ZJH 结束日期
            if (dFrom > dTo) {                        // 20261031 ZJH 起始晚于结束：不导
                m_pLblExport->setText(tr("起始日期晚于结束日期"));  // 20261031 ZJH 结果行说原因
                return;  // 20261031 ZJH 不导
            }
            const QString strStation = m_pCmbExportStation->currentData().toString();  // 20261031 ZJH 选的工位，空 = 全部
            // 20261031 ZJH 缺省文件名放在用户目录下：日期区间加工位名
            const QString strDefault = QDir::home().filePath(QStringLiteral("quartz_records_%1_%2%3.csv")
                                                                 .arg(dFrom.toString(QStringLiteral("yyyyMMdd")), dTo.toString(QStringLiteral("yyyyMMdd")),
                                                                      strStation.isEmpty() ? QString() : QLatin1Char('_') + strStation));
            const QString strFile = QFileDialog::getSaveFileName(this, tr("导出检测记录"), strDefault, QStringLiteral("CSV (*.csv)"));  // 20261031 ZJH 弹另存框，过滤 CSV
            if (strFile.isEmpty()) return;                  // 20261031 ZJH 用户取消：不导
            startExport(dFrom, dTo, strStation, strFile);   // 20261021 ZJH HC13-P5：后台导出（原来在这里同步做、窗口卡住）
        });
        pV->addStretch(1);  // 20261031 ZJH 页底弹簧，内容靠上
        pTabs->addTab(pPage, tr("记录与导出"));                  // 20261031 ZJH 挂成「记录与导出」页签
    }

    // ================= 状态 =================
    {
        auto* pPage = new QWidget(pTabs);  // 20261031 ZJH 「状态」页
        auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 页内竖排
        m_pLblStatus = new QLabel(tr("（出口没有接上）"), pPage);  // 20261031 ZJH 状态文字，接上状态函数前显示没接上
        m_pLblStatus->setTextFormat(Qt::PlainText);        // 20261031 ZJH 按纯文本显示
        m_pLblStatus->setWordWrap(true);                   // 20261031 ZJH 长句折行
        m_pLblStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 允许鼠标选中复制
        m_pLblStatus->setAlignment(Qt::AlignTop | Qt::AlignLeft);          // 20261031 ZJH 靠左上排
        pV->addWidget(m_pLblStatus, 1);                    // 20261031 ZJH 状态文字占掉页内余下的高
        auto* pRowBtn = new QHBoxLayout;                   // 20261031 ZJH 按钮行
        m_pBtnOpenDir = new QPushButton(tr("打开存图目录"), pPage);              // 20261031 ZJH 「打开存图目录」
        // 20261031 ZJH 打开存图目录：有 images 子目录就开它，否则开数据根
        connect(m_pBtnOpenDir, &QPushButton::clicked, this, [this] {
            if (m_strStatusRoot.isEmpty()) return;         // 20261031 ZJH 状态里还没有数据根：不开
            const QString strImages = m_strStatusRoot + QStringLiteral("/images");  // 20261031 ZJH 存图子目录
            QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(strImages).exists() ? strImages : m_strStatusRoot));  // 20261031 ZJH 用系统的文件管理器打开
        });
        m_pBtnResume = new QPushButton(tr("确认日期无误，恢复按天清理"), pPage);                 // 20261031 ZJH 恢复按天清理
        m_pBtnResume->hide();  // 20261031 ZJH 只在按天清理被暂停时才露
        // 20261031 ZJH 点恢复按天清理：先问日期对不对，确认了才恢复并刷新状态
        connect(m_pBtnResume, &QPushButton::clicked, this, [this] {
            if (!m_fnResume) return;  // 20261031 ZJH 没接恢复函数：不做
            // 20261031 ZJH 问一句，缺省选「否」
            const auto btn = QMessageBox::question(this, tr("恢复按天清理"),
                                                   tr("按天清理是因为系统日期可疑才暂停的。确认电脑的日期时间正确吗？\n"
                                                                  "恢复后，早于保留天数的图与记录会在下一轮被删掉。"),
                                                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (btn != QMessageBox::Yes) return;  // 20261031 ZJH 没点「是」：不恢复
            m_fnResume();  // 20261031 ZJH 交组合根恢复
            refreshStatus();                      // 20261031 ZJH 立刻刷新状态
        });
        pRowBtn->addWidget(m_pBtnOpenDir);        // 20261031 ZJH 「打开存图目录」在左
        pRowBtn->addWidget(m_pBtnResume);         // 20261031 ZJH 恢复按钮跟在后面
        pRowBtn->addStretch(1);                   // 20261031 ZJH 弹簧把按钮靠左
        pV->addLayout(pRowBtn);                   // 20261031 ZJH 按钮行放进竖排
        pTabs->addTab(pPage, tr("状态"));           // 20261031 ZJH 挂成「状态」页签
    }

    // 20261027 ZJH P2-h2：改一项就提交。数字框关掉逐键跟踪——打「30」不会先按「3」提交一次（回车 / 离开才算改完）；
    // 评审 2：上下箭头 / 长按每步都发改动——停手 0.4 s 才交（回车 / 离开当场交），连按七下只交一次、只问一次
    m_pSpinTimer = new QTimer(this);
    m_pSpinTimer->setSingleShot(true);  // 20261031 ZJH 只触发一次
    m_pSpinTimer->setInterval(400);     // 20261031 ZJH 停手 0.4 秒
    connect(m_pSpinTimer, &QTimer::timeout, this, [this] { commitFromUi(); });  // 20261031 ZJH 到点就提交
    const auto flushSpin = [this] {   // 20261027 ZJH 回车 / 离开：排着的当场交
        if (!m_pSpinTimer->isActive()) return;  // 20261031 ZJH 没有排着的：不做
        m_pSpinTimer->stop();                   // 20261031 ZJH 停掉计时
        commitFromUi();               // 20261031 ZJH 当场提交
    };
    // 20261031 ZJH 七个整数框：关逐键跟踪、值变了排去抖、改完当场交、装滚轮防护
    for (QSpinBox* p : {m_pSpinInFlight, m_pSpinSample, m_pSpinQuality, m_pSpinOkDays, m_pSpinNgDays, m_pSpinNgKeepMin, m_pSpinRecordDays}) {
        p->setKeyboardTracking(false);  // 20261031 ZJH 打字过程中不发值变化
        // 20261031 ZJH 值变了（不是程序在填）：重排 0.4 秒去抖
        connect(p, qOverload<int>(&QSpinBox::valueChanged), this, [this] { if (!m_bFilling) m_pSpinTimer->start(); });
        connect(p, &QSpinBox::editingFinished, this, flushSpin);  // 20261031 ZJH 回车或离开：排着的当场交
        guardWheel(p);                  // 20261031 ZJH 滚轮防护
    }
    // 20261031 ZJH 两个小数框：同上
    for (QDoubleSpinBox* p : {m_pSpinMaxGB, m_pSpinMinFreeGB}) {
        p->setKeyboardTracking(false);  // 20261031 ZJH 打字过程中不发值变化
        // 20261031 ZJH 值变了（不是程序在填）：重排 0.4 秒去抖
        connect(p, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { if (!m_bFilling) m_pSpinTimer->start(); });
        connect(p, &QDoubleSpinBox::editingFinished, this, flushSpin);  // 20261031 ZJH 回车或离开：排着的当场交
        guardWheel(p);                  // 20261031 ZJH 滚轮防护
    }
    for (QCheckBox* p : {m_pChkEnabled, m_pChkSimulated, m_pChkKeepNg, m_pChkRecords}) {  // 20261031 ZJH 四个勾选框：一勾就提交
        connect(p, &QCheckBox::toggled, this, [this] { commitFromUi(); });                // 20261031 ZJH 勾选变了就提交
    }
    for (QComboBox* p : {m_pCmbMode, m_pCmbFmtNg, m_pCmbFmtOk}) {  // 20261031 ZJH 三个下拉：一选就提交
        connect(p, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });  // 20261031 ZJH 选别的项就提交
        guardWheel(p);  // 20261031 ZJH 滚轮防护
    }
    connect(m_pRadStop, &QRadioButton::toggled, this, [this] { commitFromUi(); });   // 20261027 ZJH 两颗互斥：只接一颗（另一颗跟着翻）
    // 20261027 ZJH 评审 1：数据根回车才交（浏览选定也算）；打了字没回车就走开 = 不算（失焦、切窗口、页被收起都会发 editingFinished）
    // 20261031 ZJH 数据根回车：当场交
    connect(m_pEditRoot, &QLineEdit::returnPressed, this, [this] {
        m_bRootCommit = true;  // 20261031 ZJH 标记这次要交数据根
        commitFromUi();        // 20261031 ZJH 走提交
        m_bRootCommit = false;  // 20261031 ZJH 交完复位
    });
    // 20261031 ZJH 数据根编辑完（失焦、切窗口）：没回车就退回生效值并说一句
    connect(m_pEditRoot, &QLineEdit::editingFinished, this, [this] {
        if (m_bFilling || QDir::fromNativeSeparators(m_pEditRoot->text().trimmed()) == m_cfgApplied.strDataRoot) return;   // 20261027 ZJH 回车交过了 / 没动
        const QSignalBlocker block(m_pEditRoot);  // 20261031 ZJH 退回时不再发信号
        m_pEditRoot->setText(QDir::toNativeSeparators(m_cfgApplied.strDataRoot));  // 20261031 ZJH 退回生效的数据根
        setNote(rootNotCommittedText(), false);   // 20261031 ZJH 结果行说没改，不算坏消息
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { restyle(); });   // 20261027 ZJH 评审 3：常驻页要跟主题
    m_pTimer = new QTimer(this);                  // 20261031 ZJH 状态页每秒刷新的定时器
    m_pTimer->setInterval(1000);                  // 20261031 ZJH 1 秒
    connect(m_pTimer, &QTimer::timeout, this, &StorageSettingsPanel::refreshStatus);  // 20261031 ZJH 到点刷新状态页
    fill(m_cfgApplied);   // 20261027 ZJH 没接来源之前按缺省配置摆着
}

// 20261031 ZJH 页在打开这一节时用这两个来源函数取此刻生效的配置与工位名
void StorageSettingsPanel::setSourceFn(std::function<vision::StorageConfig()> fnConfig, std::function<QStringList()> fnStations) {
    m_fnConfig = std::move(fnConfig);  // 20261031 ZJH 记下取配置的函数
    m_fnStations = std::move(fnStations);  // 20261031 ZJH 记下取工位名的函数
}

void StorageSettingsPanel::setCommitFn(CommitFn fn) { m_fnCommit = std::move(fn); }  // 20261031 ZJH 记下组合根给的提交函数（保存、审计、生效）

// 20261031 ZJH 滚轮过滤：没拿焦点的数字框与下拉吃不到滚轮，鼠标扫过页面不会改值
bool StorageSettingsPanel::eventFilter(QObject* pObj, QEvent* pEvent) {
    // 20261027 ZJH 评审 2：数字框 / 下拉缺省吃滚轮——鼠标在页上滚过就改了值、当场落盘。没拿焦点的不吃（点进去之后滚轮照旧能调）
    if (pEvent->type() == QEvent::Wheel) {
        if (auto* pW = qobject_cast<QWidget*>(pObj); pW && !pW->hasFocus()) {  // 20261031 ZJH 是控件且没拿焦点：吞掉这次滚轮
            pEvent->ignore();  // 20261031 ZJH 不让控件处理，交给外层（页面照常滚动）
            return true;       // 20261031 ZJH 拦下：控件本身收不到这次滚轮
        }
    }
    return QWidget::eventFilter(pObj, pEvent);  // 20261031 ZJH 别的事件照常走基类
}

// 20261031 ZJH 给一个控件装滚轮防护：强焦点，加本对象的事件过滤
void StorageSettingsPanel::guardWheel(QWidget* p) {
    p->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 滚轮不再给焦点
    p->installEventFilter(this);          // 20261031 ZJH 滚轮事件先过本对象的过滤
}

// 20261031 ZJH 换主题后按新颜色重画结果行
void StorageSettingsPanel::restyle() {
    // 20261028 ZJH P3-h：原来先给常驻说明字重新上次要色——说明收进 ⓘ 后没有了，只剩结果行按新主题重上色
    setNote(m_pNote->text(), m_bNoteBad);
}

// 20261031 ZJH 页被收起时：排着的改动作废、界面退回已生效的那一份
void StorageSettingsPanel::discardPending() {
    if (m_bCommitting) return;   // 20261027 ZJH 确认框开着：那一次自己收尾（不确认 = 退回；降权时上面的框被收掉也是不确认）
    m_pSpinTimer->stop();        // 20261027 ZJH 排着的数字不交
    revertUi();                  // 20261027 ZJH 界面回已生效的那一份——之后收页那一下的失焦就没东西可交
}

// 20261031 ZJH 整节重填：重取生效配置与工位名，刷新导出下拉，不在导出时重置日期，填控件、清结果行、刷状态
void StorageSettingsPanel::reload() {
    if (m_bCommitting) return;   // 20261027 ZJH 确认框开着时别重填（提交完会按结果填）
    m_pSpinTimer->stop();        // 20261027 ZJH 重填：排着的数字作废（重读的就是此刻生效的）
    m_cfgApplied = m_fnConfig ? m_fnConfig() : vision::StorageConfig();   // 20261027 ZJH 此刻生效的那一份
    m_lstStations = m_fnStations ? m_fnStations() : QStringList();         // 20261027 ZJH 当前方案的工位（方案可能换过）
    {
        const QSignalBlocker block(m_pCmbExportStation);                   // 20261031 ZJH 重填导出下拉期间不发信号
        const QString strKeep = m_pCmbExportStation->currentData().toString();   // 20261027 ZJH 导出选的工位尽量留着
        m_pCmbExportStation->clear();  // 20261031 ZJH 清掉旧的工位项
        m_pCmbExportStation->addItem(tr("全部工位"), QString());                     // 20261031 ZJH 第一项「全部工位」，数据为空
        for (const QString& strSt : m_lstStations) m_pCmbExportStation->addItem(strSt, strSt);  // 20261031 ZJH 当前方案的每个工位一项，数据是工位名
        selectData(m_pCmbExportStation, strKeep);  // 20261031 ZJH 尽量选回原来那个工位，没有就落第一项
    }
    if (!m_bExporting) {  // 20261031 ZJH 不在导出时：日期回到今天、清掉上次结果
        // 20261027 ZJH 评审 3：常驻页开机就建好——导出的起止日期每次打开回到今天、上一次的导出结果不留（7×24 开着一周，缺省区间还是开机那天）
        m_pDateFrom->setDate(QDate::currentDate());
        m_pDateTo->setDate(QDate::currentDate());  // 20261031 ZJH 结束日期回到今天
        m_pLblExport->clear();                     // 20261031 ZJH 清掉上次的导出结果
    }
    fill(m_cfgApplied);  // 20261031 ZJH 按生效配置填控件
    setNote(QString(), false);                     // 20261031 ZJH 清掉结果行
    refreshStatus();     // 20261031 ZJH 立刻刷一次状态页
}

// 20261031 ZJH 按一份配置填满所有控件，填期间的控件信号不算人改，覆盖表行没变就原地改、变了才重建
void StorageSettingsPanel::fill(const vision::StorageConfig& cfg) {
    m_bFilling = true;   // 20261027 ZJH 下面每个 set 都会发改动信号：这期间不算人改的
    m_pChkEnabled->setChecked(cfg.bEnabled);  // 20261031 ZJH 总开关
    m_pEditRoot->setText(QDir::toNativeSeparators(cfg.strDataRoot));  // 20261031 ZJH 数据根，按本机分隔符显示
    m_pChkSimulated->setChecked(cfg.bIncludeSimulated);               // 20261031 ZJH 模拟来源也落盘
    m_pSpinInFlight->setValue(cfg.nInFlightPerCamera);                // 20261031 ZJH 每台相机在写张数
    selectData(m_pCmbMode, QString::fromLatin1(vision::imageSaveModeName(cfg.images.mode)));  // 20261031 ZJH 存图条件，下拉按英文名选
    m_pSpinSample->setValue(cfg.images.nSampleEvery);                 // 20261031 ZJH 抽样间隔
    m_pChkKeepNg->setChecked(cfg.images.bSampleKeepNg);               // 20261031 ZJH 抽样时 NG 全存
    selectData(m_pCmbFmtNg, cfg.images.strFormatNg);                  // 20261031 ZJH NG 图格式
    selectData(m_pCmbFmtOk, cfg.images.strFormatOk);                  // 20261031 ZJH OK 图格式
    m_pSpinQuality->setValue(cfg.images.nJpegQuality);                // 20261031 ZJH JPEG 质量
    m_pSpinMaxGB->setValue(cfg.disk.dMaxGB);  // 20261031 ZJH 图占用上限
    m_pSpinMinFreeGB->setValue(cfg.disk.dMinFreeGB);                  // 20261031 ZJH 数据盘至少留
    m_pSpinOkDays->setValue(cfg.disk.nOkDays);                        // 20261031 ZJH OK 图保留天数
    m_pSpinNgDays->setValue(cfg.disk.nNgDays);                        // 20261031 ZJH NG 图保留天数
    m_pSpinNgKeepMin->setValue(cfg.disk.nNgKeepMinDays);              // 20261031 ZJH NG 至少保留天数
    (cfg.disk.whenFull == vision::DiskFullAction::Stop ? m_pRadStop : m_pRadRoll)->setChecked(true);  // 20261031 ZJH 满了时停存还是滚动删，勾上对应那颗
    m_pChkRecords->setChecked(cfg.bRecords);  // 20261031 ZJH 写记录库
    m_pSpinRecordDays->setValue(cfg.nRecordDays);                     // 20261031 ZJH 记录库保留天数
    // ---- 按工位覆盖：行 = 当前方案的工位 + 配置里有覆盖的别的工位名 ----
    QStringList lstRows = m_lstStations;
    for (auto it = cfg.stationOverrides.constBegin(); it != cfg.stationOverrides.constEnd(); ++it) {  // 20261031 ZJH 配置里有覆盖的工位逐个看
        if (!lstRows.contains(it.key())) lstRows << it.key();  // 20261031 ZJH 不在当前方案里的也补成一行
    }
    // 20261031 ZJH 行与上次摆的一样：只改格内下拉的选中，不删控件
    if (lstRows == m_lstOvRows) {
        // 20261027 ZJH 行没变（退回、提交后重填多半如此）：格内下拉原地改选中——不能删了重建：退回可能正是某个格内下拉自己的信号引出来的，删发信号的那个会崩
        for (int r = 0; r < lstRows.size(); ++r) {
            const QJsonObject oOv = cfg.stationOverrides.value(lstRows[r]);  // 20261031 ZJH 这个工位的覆盖，没有就是空对象
            const QStringList lstKeys = {QString(), QStringLiteral("mode"), QStringLiteral("formatNg"), QStringLiteral("formatOk")};   // 下标 = 列
            for (int c : {kColMode, kColFmtNg, kColFmtOk}) {                 // 20261031 ZJH 三列下拉逐个改
                if (auto* pCmb = qobject_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, c))) {  // 20261031 ZJH 这一格确实是下拉才改
                    const QSignalBlocker block(pCmb);   // 20261027 ZJH 原地改不发信号
                    selectData(pCmb, oOv.value(lstKeys[c]).toString());      // 20261031 ZJH 按覆盖里的值选中，没有就落「跟随缺省」
                }
            }
        }
        m_bFilling = false;            // 20261031 ZJH 填完了，此后的控件信号算人改
        m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：填完那一刻的读数
        syncEnables();                 // 20261031 ZJH 刷新启用状态
        return;                        // 20261031 ZJH 原地改完，不往下重建
    }
    // 20261031 ZJH 行变了但正在提交：排到下一拍再重建
    if (m_bCommitting) {
        // 20261027 ZJH 行变了、又正处在提交里（某个控件的信号还没返回）：重建排到下一拍（同上：不在发信号的控件底下删它）
        const vision::StorageConfig cfgLater = cfg;
        QTimer::singleShot(0, this, [this, cfgLater] { fill(cfgLater); });  // 20261031 ZJH 下一拍用这份配置重填
        m_bFilling = false;  // 20261031 ZJH 本次不填，放开改动判断
        syncEnables();       // 20261031 ZJH 刷新启用状态
        return;              // 20261031 ZJH 等下一拍那次
    }
    m_lstOvRows = lstRows;              // 20261031 ZJH 记下这次摆了哪些行
    m_pTblOverrides->clearContents();   // 20261027 ZJH 旧的格内下拉随之删掉
    m_pTblOverrides->setRowCount(static_cast<int>(lstRows.size()));   // 20260929 ZJH 表格行数是 int；工位数个位到十位
    for (int r = 0; r < lstRows.size(); ++r) {                        // 20261031 ZJH 逐行建
        const QString& strSt = lstRows[r];  // 20261031 ZJH 这一行的工位名
        auto* pItem = new QTableWidgetItem(strSt);                    // 20261031 ZJH 工位列的格子，显示工位名
        pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);        // 20261031 ZJH 工位名格不可编辑
        if (!m_lstStations.contains(strSt)) pItem->setToolTip(tr("不在当前方案里（别的方案有这个工位名）"));  // 20261031 ZJH 不在当前方案的工位，悬停说明来历
        m_pTblOverrides->setItem(r, kColStation, pItem);              // 20261031 ZJH 放进工位列
        const QJsonObject oOv = cfg.stationOverrides.value(strSt);    // 20261031 ZJH 这个工位的覆盖
        auto* pMode = new QComboBox(m_pTblOverrides);                 // 20261031 ZJH 存图条件下拉
        pMode->addItem(tr("跟随缺省"), QString());                        // 20261031 ZJH 第一项「跟随缺省」，数据为空
        fillModes(pMode);    // 20261031 ZJH 再加五种存图方式
        selectData(pMode, oOv.value(QStringLiteral("mode")).toString());  // 20261031 ZJH 按覆盖选中
        connect(pMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });  // 20261031 ZJH 选别的项就提交
        guardWheel(pMode);   // 20261027 ZJH 评审 2：覆盖表里的下拉被滚轮扫过不改值
        m_pTblOverrides->setCellWidget(r, kColMode, pMode);               // 20261031 ZJH 放进存图条件列
        for (int c : {kColFmtNg, kColFmtOk}) {  // 20261031 ZJH NG 格式与 OK 格式两列
            auto* pFmt = new QComboBox(m_pTblOverrides);                  // 20261031 ZJH 格式下拉
            pFmt->addItem(tr("跟随缺省"), QString());  // 20261031 ZJH 第一项「跟随缺省」，数据为空
            fillFormats(pFmt);                     // 20261031 ZJH 再加五种图格式
            selectData(pFmt, oOv.value(c == kColFmtNg ? QStringLiteral("formatNg") : QStringLiteral("formatOk")).toString());  // 20261031 ZJH 按覆盖里对应的键选中
            connect(pFmt, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { commitFromUi(); });                  // 20261031 ZJH 选别的项就提交
            guardWheel(pFmt);                      // 20261031 ZJH 滚轮防护
            m_pTblOverrides->setCellWidget(r, c, pFmt);  // 20261031 ZJH 放进对应列
        }
    }
    m_pTblOverrides->resizeColumnsToContents();   // 20260927 ZJH 填完量一次（记忆 qt-tablewidget-resize-to-contents-hang 的做法）
    m_bFilling = false;            // 20261031 ZJH 填完了，此后的控件信号算人改
    m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：填完那一刻的读数
    syncEnables();                 // 20261031 ZJH 刷新启用状态
}

void StorageSettingsPanel::revertUi() { fill(m_cfgApplied); }  // 20261031 ZJH 界面退回已生效的那一份

QString StorageSettingsPanel::note() const { return m_pNote->text(); }  // 20261031 ZJH 结果行此刻的文字（用例读）

// 20261031 ZJH 写结果行：坏消息红字，空串就藏起
void StorageSettingsPanel::setNote(const QString& strText, bool bBad) {
    m_bNoteBad = bBad;   // 20261027 ZJH 换主题时按它重新上色
    m_pNote->setText(strText);  // 20261031 ZJH 写入文字
    m_pNote->setStyleSheet(bBad ? QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()) : QString());   // 20261027 ZJH 同配方页：坏消息红字
    m_pNote->setVisible(!strText.isEmpty());  // 20261031 ZJH 有字才显示
}

// 20261031 ZJH 有控件改完了：核权限、算出新配置，数据根变了先校验、清理更激进先二次确认，再交组合根，不过就退回
void StorageSettingsPanel::commitFromUi() {
    if (m_bFilling) return;   // 20261027 ZJH 程序在填界面
    if (m_bCommitting) {      // 20261027 ZJH 确认框开着时又有控件改完（失焦）：提交完再看一次
        m_bAgain = true;      // 20261031 ZJH 记下提交完要再看一次
        return;               // 20261031 ZJH 这次先不交
    }
    syncEnables();            // 20261031 ZJH 先刷新启用状态（抽样、记录天数）
    // 20261027 ZJH 评审 1：此刻还得有「系统设置」能力（闲置退回操作员、注销那一拍，控件失焦也会走到这里）——没有就退回、不交
    if (!PermGuard::instance().can(Capability::SystemSettings)) {
        m_pSpinTimer->stop();  // 20261031 ZJH 排着的数字不交
        revertUi();            // 20261031 ZJH 界面退回已生效的那一份
        return;                // 20261031 ZJH 不交
    }
    const vision::StorageConfig c = result();          // 20261031 ZJH 按人改过的项算出新配置
    if (c.toJson() == m_cfgApplied.toJson()) return;   // 20261027 ZJH 没变（例如点了同一项）
    m_bCommitting = true;  // 20261031 ZJH 进入提交：期间的重入只记一笔
    // 20260927 ZJH 数据根先校验（空 = 缺省，交给出口解析；非空要是个合法的本机子目录）。20261027 ZJH 只在它变了时查（别的项改动不被一个老值拦住）
    bool bOk = true;
    if (c.strDataRoot != m_cfgApplied.strDataRoot && !c.strDataRoot.isEmpty()) {  // 20261031 ZJH 数据根改了且不是空：要校验
        QString strErr;  // 20261031 ZJH 校验失败的原因
        if (!vision::StorageConfig::validateDataRoot(QDir::cleanPath(c.strDataRoot), &strErr)) {  // 20261031 ZJH 不是合法的本机子目录
            setNote(tr("数据根目录没改：%1").arg(strErr), true);  // 20261031 ZJH 结果行红字说原因
            bOk = false;  // 20261031 ZJH 不交
        }
    }
    // 20260927 ZJH 更激进的改动（会让下一轮清理删得更多）：先把预估摆出来，二次确认（评审 v2 R19）。20261027 ZJH 确认框从页上弹（2 级）
    if (bOk) {
        const QStringList lstMore = vision::StorageConfig::moreAggressiveChanges(m_cfgApplied, c);  // 20261031 ZJH 新配置比生效的更激进的那几项
        if (!lstMore.isEmpty()) {  // 20261031 ZJH 有更激进的项：要二次确认
            QString strMsg = tr("这些改动会让清理删得更多：\n· %1").arg(lstMore.join(QStringLiteral("\n· ")));   // 20261031 ZJH 列出这几项
            if (m_fnPreview) strMsg += tr("\n\n按新设置，下一轮清理预计：%1").arg(m_fnPreview(c));               // 20261031 ZJH 有预估函数就附上下一轮预计删掉什么
            strMsg += tr("\n\n删掉的图找不回来。确定要改吗？");  // 20261031 ZJH 提醒删了找不回
            const auto btn = QMessageBox::warning(this, tr("确认清理设置"), strMsg, QMessageBox::Yes | QMessageBox::No, QMessageBox::No);  // 20261031 ZJH 警告框，缺省选「否」
            if (btn != QMessageBox::Yes) {        // 20261031 ZJH 没点「是」
                setNote(tr("清理设置没改"), false);     // 20261031 ZJH 结果行说没改
                bOk = false;                      // 20261031 ZJH 不交
            }
        }
    }
    // 20261027 ZJH 交组合根：保存 + 审计 + 生效
    if (bOk && !PermGuard::instance().can(Capability::SystemSettings)) bOk = false;   // 20261027 ZJH 评审 1：确认框开着时换了人（闲置降权）：不交
    if (bOk) {  // 20261031 ZJH 交组合根
        QString strMsg;  // 20261031 ZJH 组合根回的一句话
        if (!m_fnCommit) {  // 20261031 ZJH 没接提交函数
            setNote(tr("没接上存储设置的保存"), true);  // 20261031 ZJH 红字说没接上
            bOk = false;                      // 20261031 ZJH 不算生效
        } else if (!m_fnCommit(c, m_cfgApplied, &strMsg)) {  // 20261031 ZJH 提交被组合根拒了（保存失败等）
            setNote(tr("保存失败：%1").arg(strMsg), true);  // 20261031 ZJH 红字说原因
            bOk = false;        // 20261031 ZJH 不算生效
        } else {                // 20261031 ZJH 生效了
            m_cfgApplied = c;   // 20261027 ZJH 生效了：之后的「更激进」按它比
            m_cfgShown = widgetConfig();   // 20261027 ZJH 评审 5：此刻控件的读数就是「人看见的已生效」
            setNote(strMsg, false);        // 20261031 ZJH 结果行写组合根回的那句
            emit committed(strMsg);        // 20261031 ZJH 通知设置页，它把这句也写到底栏
        }
    }
    if (!bOk) revertUi();   // 20261027 ZJH 没过：界面退回已生效的那一份（不留一个「看着改了、其实没生效」的值）
    m_bCommitting = false;  // 20261031 ZJH 提交结束
    if (m_bAgain) {   // 20261027 ZJH 确认框开着时别的控件改完了：再看一次（被退回的话没变化，直接返回）
        m_bAgain = false;   // 20261031 ZJH 清掉标记
        commitFromUi();     // 20261031 ZJH 再提交一次，没变化会直接返回
    }
}

// 20261031 ZJH 按当前选择启用或置灰：抽样数与 NG 全存只在抽样模式下可改，记录天数跟着写记录库
void StorageSettingsPanel::syncEnables() {
    const bool bSample = m_pCmbMode->currentData().toString() == QStringLiteral("sample");  // 20261031 ZJH 存图条件是不是抽样
    m_pSpinSample->setEnabled(bSample);  // 20261031 ZJH 抽样间隔
    m_pChkKeepNg->setEnabled(bSample);   // 20261031 ZJH 抽样时 NG 全存
    m_pSpinRecordDays->setEnabled(m_pChkRecords->isChecked());  // 20261031 ZJH 记录库保留天数跟着「写记录库」勾选
}

// 20261031 ZJH 组合根注入状态快照函数：立刻刷一次，露着就开始每秒刷
void StorageSettingsPanel::setStatusFn(std::function<vision::PersistStatus()> fn) {
    m_fnStatus = std::move(fn);  // 20261031 ZJH 记下取落盘状态快照的函数
    refreshStatus();             // 20261031 ZJH 立刻刷一次
    if (m_fnStatus && isVisible()) m_pTimer->start();  // 20261031 ZJH 有函数且这一节露着：开定时器
}

// 20261031 ZJH 露面：先刷一次，再每秒刷
void StorageSettingsPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);          // 20261031 ZJH 基类照常处理
    refreshStatus();                     // 20261031 ZJH 立刻刷一次
    if (m_fnStatus) m_pTimer->start();   // 20261027 ZJH 露着才每秒刷（原来是对话框开着就刷）
}

// 20261031 ZJH 藏起：停掉每秒刷新
void StorageSettingsPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 基类照常处理
    m_pTimer->stop();            // 20261031 ZJH 停刷
}

// 20261031 ZJH 记下预估函数（更激进的改动二次确认时用）
void StorageSettingsPanel::setPreviewFn(std::function<QString(const vision::StorageConfig&)> fn) { m_fnPreview = std::move(fn); }

// 20261031 ZJH 记下恢复按天清理的函数
void StorageSettingsPanel::setResumeRetentionFn(std::function<void()> fn) { m_fnResume = std::move(fn); }

// 20261031 ZJH 析构：导出线程还没收就等它做完
StorageSettingsPanel::~StorageSettingsPanel() {
    // 20261021 ZJH HC13-P5：还在导出（随主窗口一起析构的那种）——等导出线程做完；它的完成回调经 QPointer 投递，本对象没了就不执行
    if (m_threadExport.joinable()) m_threadExport.join();
}

// 20261031 ZJH 开后台线程导出 CSV：按钮置灰、结果行写正在导出，做完投递回界面线程收尾
void StorageSettingsPanel::startExport(const QDate& dFrom, const QDate& dTo, const QString& strStation, const QString& strFile) {
    if (m_bExporting || !m_fnExport) return;      // 20261021 ZJH 已在导出 / 没接
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 上一次的线程（早已做完）收掉
    m_bExporting = true;                          // 20261021 ZJH 导出中
    m_pBtnExport->setEnabled(false);              // 20261021 ZJH 不重复点
    m_pLblExport->setText(tr("正在导出…"));       // 20261021 ZJH 告诉人在做（20261027 ZJH 离开这一页照样导，回来看结果）
    const ExportFn fn = m_fnExport;               // 20261021 ZJH 按值带进线程（导出只读库、写文件，不碰界面对象）
    QPointer<StorageSettingsPanel> pSelf(this);   // 20261021 ZJH 完成时窗口还在不在
    // 20261031 ZJH 后台线程：调导出函数，异常也兜住，做完投递回界面线程
    m_threadExport = std::thread([fn, dFrom, dTo, strStation, strFile, pSelf] {
        QString strErr;   // 20261021 ZJH 失败原因
        int nRows = 0;    // 20261021 ZJH 导出行数
        bool bOk = false;  // 20261021 ZJH 成没成
        try {             // 20261031 ZJH 导出函数可能抛异常，兜住不让线程崩
            bOk = fn(dFrom, dTo, strStation, strFile, &strErr, &nRows);  // 20261031 ZJH 调组合根的导出：读库、写文件
        } catch (...) {   // 20261031 ZJH 任何异常都当失败
            strErr = QCoreApplication::translate("quartz::ui::StorageSettingsPanel", "导出时出了异常");   // 20261021 ZJH 评审 B-m8：上屏的原因要译（translate 工作线程上也能用）
        }
        // 20261021 ZJH 回界面线程收尾（窗口没了就什么都不做：QPointer 在投递那一刻判）
        QMetaObject::invokeMethod(qApp, [pSelf, bOk, strFile, strErr, nRows] {
            if (pSelf) pSelf->finishExport(bOk, strFile, strErr, nRows);  // 20261031 ZJH 窗口还在才收尾
        }, Qt::QueuedConnection);  // 20261031 ZJH 排队投递，在界面线程上执行
    });
}

// 20261031 ZJH 导出收尾（界面线程）：收线程、放开按钮、写结果
void StorageSettingsPanel::finishExport(bool bOk, const QString& strFile, const QString& strErr, int nRows) {
    if (m_threadExport.joinable()) m_threadExport.join();   // 20261021 ZJH 线程此刻已经投递完、在退出
    m_bExporting = false;                        // 20261021 ZJH 导完了
    m_pBtnExport->setEnabled(true);              // 20261031 ZJH 按钮重新可点
    // 20261031 ZJH 成了说导出了几行与文件，没成说原因
    m_pLblExport->setText(bOk ? tr("已导出 %1 行：%2").arg(nRows).arg(QDir::toNativeSeparators(strFile))
                              : tr("导出失败：%1").arg(strErr));
}

// 20261031 ZJH 组合根注入导出函数，注入了才露导出按钮
void StorageSettingsPanel::setExportFn(ExportFn fn) {
    m_fnExport = std::move(fn);  // 20261031 ZJH 记下导出函数，点按钮时放到后台线程调
    m_pBtnExport->setVisible(m_fnExport != nullptr);  // 20261031 ZJH 有函数才露按钮
}

// 20261031 ZJH 刷新状态页：取快照、记下实际数据根，写状态文字，按状态启用打开目录与恢复按钮
void StorageSettingsPanel::refreshStatus() {
    if (!m_fnStatus) return;  // 20261031 ZJH 没接状态函数：不刷
    const vision::PersistStatus st = m_fnStatus();  // 20261031 ZJH 此刻的落盘状态
    m_strStatusRoot = st.strDataRoot;               // 20261031 ZJH 记下实际数据根，打开目录用它
    const PersistChip chip = persistChipOf(st);     // 20261031 ZJH 与底栏同一套状态文字
    m_pLblStatus->setText(chip.strText + QStringLiteral("\n\n") + chip.strTip);  // 20261031 ZJH 一行概要，空一行，再接详细说明
    m_pBtnOpenDir->setEnabled(!m_strStatusRoot.isEmpty());                       // 20261031 ZJH 有数据根才能打开目录
    m_pBtnResume->setVisible(st.bRetentionPaused && m_fnResume != nullptr);      // 20261031 ZJH 按天清理被暂停且接了恢复函数才露恢复按钮
}

// 20261031 ZJH 要提交的配置：逐项比，人没动过的取生效原值，动过的取控件读数
vision::StorageConfig StorageSettingsPanel::result() const {
    // 20261027 ZJH 评审 5：逐项——控件读数与填完时一样（人没动）就取已生效的原值，动过的取控件的
    const vision::StorageConfig w = widgetConfig();
    const vision::StorageConfig& s = m_cfgShown;  // 20261031 ZJH 填完那一刻的控件读数
    const vision::StorageConfig& a = m_cfgApplied;  // 20261031 ZJH 此刻生效的那一份
    vision::StorageConfig c = a;   // 20260927 ZJH 从已生效的值出发：界面上没有的键（extra、覆盖里的抽样数等）原样带着
    const auto pick = [](const auto& wv, const auto& sv, const auto& av) { return wv == sv ? av : wv; };  // 20261031 ZJH 读数与填完时相同（没动）就取生效值，否则取读数
    c.bEnabled = pick(w.bEnabled, s.bEnabled, a.bEnabled);           // 20261031 ZJH 总开关
    c.strDataRoot = m_bRootCommit ? w.strDataRoot : a.strDataRoot;   // 20261027 ZJH 评审 1：数据根只在回车 / 浏览时交
    c.bIncludeSimulated = pick(w.bIncludeSimulated, s.bIncludeSimulated, a.bIncludeSimulated);            // 20261031 ZJH 模拟来源也落盘
    c.nInFlightPerCamera = pick(w.nInFlightPerCamera, s.nInFlightPerCamera, a.nInFlightPerCamera);        // 20261031 ZJH 每台相机在写张数
    c.images.mode = pick(w.images.mode, s.images.mode, a.images.mode);  // 20261031 ZJH 存图条件
    c.images.nSampleEvery = pick(w.images.nSampleEvery, s.images.nSampleEvery, a.images.nSampleEvery);    // 20261031 ZJH 抽样间隔
    c.images.bSampleKeepNg = pick(w.images.bSampleKeepNg, s.images.bSampleKeepNg, a.images.bSampleKeepNg);  // 20261031 ZJH 抽样时 NG 全存
    c.images.strFormatNg = pick(w.images.strFormatNg, s.images.strFormatNg, a.images.strFormatNg);          // 20261031 ZJH NG 图格式
    c.images.strFormatOk = pick(w.images.strFormatOk, s.images.strFormatOk, a.images.strFormatOk);          // 20261031 ZJH OK 图格式
    c.images.nJpegQuality = pick(w.images.nJpegQuality, s.images.nJpegQuality, a.images.nJpegQuality);      // 20261031 ZJH JPEG 质量
    c.disk.dMaxGB = pick(w.disk.dMaxGB, s.disk.dMaxGB, a.disk.dMaxGB);  // 20261031 ZJH 图占用上限
    c.disk.dMinFreeGB = pick(w.disk.dMinFreeGB, s.disk.dMinFreeGB, a.disk.dMinFreeGB);                      // 20261031 ZJH 数据盘至少留
    c.disk.nOkDays = pick(w.disk.nOkDays, s.disk.nOkDays, a.disk.nOkDays);  // 20261031 ZJH OK 图保留天数
    c.disk.nNgDays = pick(w.disk.nNgDays, s.disk.nNgDays, a.disk.nNgDays);  // 20261031 ZJH NG 图保留天数
    c.disk.nNgKeepMinDays = pick(w.disk.nNgKeepMinDays, s.disk.nNgKeepMinDays, a.disk.nNgKeepMinDays);      // 20261031 ZJH NG 至少保留天数
    c.disk.whenFull = pick(w.disk.whenFull, s.disk.whenFull, a.disk.whenFull);  // 20261031 ZJH 满了时的做法
    c.bRecords = pick(w.bRecords, s.bRecords, a.bRecords);                      // 20261031 ZJH 写记录库
    c.nRecordDays = pick(w.nRecordDays, s.nRecordDays, a.nRecordDays);          // 20261031 ZJH 记录库保留天数
    // 20261027 ZJH 按工位覆盖：每个工位的三个键各比一次（表里只管三列；覆盖里别的键原样留着）
    QStringList lstSt = w.stationOverrides.keys();
    for (const QString& k : s.stationOverrides.keys()) if (!lstSt.contains(k)) lstSt << k;  // 20261031 ZJH 再补上填完时有、现在读数里没有的工位
    for (const QString& strSt : lstSt) {  // 20261031 ZJH 逐个工位合并
        QJsonObject o = a.stationOverrides.value(strSt);  // 20261031 ZJH 从生效的那份覆盖出发
        const QJsonObject ow = w.stationOverrides.value(strSt);   // 20261031 ZJH 控件读数里的覆盖
        const QJsonObject os = s.stationOverrides.value(strSt);   // 20261031 ZJH 填完时的覆盖
        for (const QString& strKey : {QStringLiteral("mode"), QStringLiteral("formatNg"), QStringLiteral("formatOk")}) {  // 20261031 ZJH 只比表里管的三个键
            if (ow.value(strKey) == os.value(strKey)) continue;   // 20261027 ZJH 人没动：原值（含没有）留着
            if (ow.contains(strKey)) o.insert(strKey, ow.value(strKey));  // 20261031 ZJH 动过且读数里有：用读数
            else o.remove(strKey);  // 20261031 ZJH 动过且读数里没有：删掉（回到跟随缺省）
        }
        if (o.isEmpty()) c.stationOverrides.remove(strSt);                // 20261031 ZJH 合完是空的：去掉这个工位的覆盖
        else c.stationOverrides.insert(strSt, o);  // 20261031 ZJH 否则写回
    }
    return c;  // 20261031 ZJH 交回要提交的配置
}

// 20261031 ZJH 控件此刻的原样读数，拼成一份完整配置（界面没有的键从生效那份带着）
vision::StorageConfig StorageSettingsPanel::widgetConfig() const {
    vision::StorageConfig c = m_cfgApplied;   // 20261027 ZJH 控件原样读数（界面上没有的键从已生效的带着，只为凑一份完整的配置）
    c.bEnabled = m_pChkEnabled->isChecked();  // 20261031 ZJH 总开关
    c.strDataRoot = QDir::fromNativeSeparators(m_pEditRoot->text().trimmed());  // 20261031 ZJH 数据根，换回正斜杠、去首尾空白
    c.bIncludeSimulated = m_pChkSimulated->isChecked();  // 20261031 ZJH 模拟来源也落盘
    c.nInFlightPerCamera = m_pSpinInFlight->value();     // 20261031 ZJH 每台相机在写张数
    vision::imageSaveModeFromName(m_pCmbMode->currentData().toString(), &c.images.mode);  // 20261031 ZJH 存图条件：按下拉的英文名换回枚举
    c.images.nSampleEvery = m_pSpinSample->value();      // 20261031 ZJH 抽样间隔
    c.images.bSampleKeepNg = m_pChkKeepNg->isChecked();  // 20261031 ZJH 抽样时 NG 全存
    c.images.strFormatNg = m_pCmbFmtNg->currentData().toString();  // 20261031 ZJH NG 图格式
    c.images.strFormatOk = m_pCmbFmtOk->currentData().toString();  // 20261031 ZJH OK 图格式
    c.images.nJpegQuality = m_pSpinQuality->value();               // 20261031 ZJH JPEG 质量
    for (int r = 0; r < m_pTblOverrides->rowCount(); ++r) {        // 20261031 ZJH 逐行读覆盖表
        const QTableWidgetItem* pSt = m_pTblOverrides->item(r, kColStation);  // 20261031 ZJH 这一行的工位名格
        if (!pSt) continue;   // 20261027 ZJH 重填当中
        const QString strSt = pSt->text();                 // 20261031 ZJH 工位名
        QJsonObject o = c.stationOverrides.value(strSt);   // 20260927 ZJH 表里只管三列；覆盖里别的键（sampleEvery 等）原样留着
        // 20261031 ZJH 写一个键：空值表示跟随缺省，删掉这个键
        const auto setKey = [&o](const QString& strKey, const QString& strVal) {
            if (strVal.isEmpty()) o.remove(strKey);        // 20261031 ZJH 空：删键
            else o.insert(strKey, strVal);                 // 20261031 ZJH 否则写入
        };
        // 20261031 ZJH 取第 nCol 列格内下拉选中项的数据，不是下拉就为空
        const auto cellData = [this, r](int nCol) {
            const auto* pCmb = qobject_cast<QComboBox*>(m_pTblOverrides->cellWidget(r, nCol));  // 20261031 ZJH 这一格的下拉
            return pCmb ? pCmb->currentData().toString() : QString();  // 20261031 ZJH 有下拉就取它的数据
        };
        setKey(QStringLiteral("mode"), cellData(kColMode));            // 20261031 ZJH 存图条件列
        setKey(QStringLiteral("formatNg"), cellData(kColFmtNg));       // 20261031 ZJH NG 格式列
        setKey(QStringLiteral("formatOk"), cellData(kColFmtOk));       // 20261031 ZJH OK 格式列
        if (o.isEmpty()) c.stationOverrides.remove(strSt);             // 20261031 ZJH 没有任何覆盖：去掉这个工位
        else c.stationOverrides.insert(strSt, o);                      // 20261031 ZJH 否则写回
    }
    c.disk.dMaxGB = m_pSpinMaxGB->value();  // 20261031 ZJH 图占用上限
    c.disk.dMinFreeGB = m_pSpinMinFreeGB->value();                     // 20261031 ZJH 数据盘至少留
    c.disk.nOkDays = m_pSpinOkDays->value();  // 20261031 ZJH OK 图保留天数
    c.disk.nNgDays = m_pSpinNgDays->value();  // 20261031 ZJH NG 图保留天数
    c.disk.nNgKeepMinDays = m_pSpinNgKeepMin->value();                 // 20261031 ZJH NG 至少保留天数
    c.disk.whenFull = m_pRadStop->isChecked() ? vision::DiskFullAction::Stop : vision::DiskFullAction::Roll;  // 20261031 ZJH 满了时停存还是滚动删
    c.bRecords = m_pChkRecords->isChecked();  // 20261031 ZJH 写记录库
    c.nRecordDays = m_pSpinRecordDays->value();                        // 20261031 ZJH 记录库保留天数
    return c;  // 20261031 ZJH 交回控件读数拼成的配置
}

}
