// 20261104 ZJH P5-2 一排 Mark 卡（见头文件）
#include "AsmMarkCards.h"

#include "AsmLocatorUi.h"  // 20261105 ZJH P6-1 定位方式下拉的共用填法、显示名
#include "AssemblyDef.h"   // assembly::asmLocatorTrained：匹配类要训练
#include "ElidedChip.h"    // 用途一行：会让路
#include "Theme.h"         // 主题色令牌
#include "ThemedStyle.h"   // 跟主题的行内样式
#include "UiMetrics.h"     // 边距 / 间隔刻度令牌
#include "WheelGuard.h"    // 没焦点的下拉不吃滚轮（横着滚卡片时指针扫过不换定位方式）

#include <QApplication>   // 20261104 ZJH P5-5 focusWidget：变忙前放掉卡上的焦点
#include <QComboBox>
#include <QCoreApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>   // 20261107 ZJH S2 std::max：最小高取最高的那张卡

namespace quartz::ui {

namespace {

constexpr int kCardWidth = 236;    // 20261104 ZJH 卡宽（四张一排约 1000 px：中间九列放得下）
constexpr int kThumbW = 216;       // 20261104 ZJH 小图宽
constexpr int kThumbH = 140;       // 20261104 ZJH 小图高

}  // namespace

// 20261104 ZJH 一张 Mark 卡：顶行「位置名 相机 …… 状态」、用途一行、小图、定位方式、「拍」「训练」/「收起」（20261104 ZJH P5-4 加「拍」）
class AsmMarkCardFrame : public QFrame {
public:
    // 20261104 ZJH 构造：建各行；点按钮、换定位方式交给 Mark 卡排
    // 20261104 ZJH P5-5 加两个：来源下拉选了一项、点了「选…」
    AsmMarkCardFrame(std::function<void()> fnTrain, std::function<void()> fnGrab, std::function<void(const QString&)> fnLocator,
                     std::function<void(const QString&)> fnSource, std::function<void()> fnBrowse, QWidget* pParent)
        : QFrame(pParent), m_fnTrain(std::move(fnTrain)), m_fnGrab(std::move(fnGrab)), m_fnLocator(std::move(fnLocator)),
          m_fnSource(std::move(fnSource)), m_fnBrowse(std::move(fnBrowse)) {
        setObjectName(QStringLiteral("asmMarkCard"));   // 20261104 ZJH 样式表按名字选中（裸类名选择器不命中）
        setFixedWidth(kCardWidth);                       // 20261104 ZJH 定宽：一排横着滚
        auto* pV = new QVBoxLayout(this);                // 20261104 ZJH 竖排
        pV->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261104 ZJH 内边距
        pV->setSpacing(uiTokens().nSpace1);              // 20261104 ZJH 行距
        auto* pTop = new QHBoxLayout();                  // 20261104 ZJH 顶行
        m_pName = new QLabel(this);                      // 20261104 ZJH 位置名
        QFont f = m_pName->font();                       // 20261104 ZJH 位置名加粗
        f.setBold(true);                                 // 20261104 ZJH 加粗
        m_pName->setFont(f);                             // 20261104 ZJH 设回去
        pTop->addWidget(m_pName);                        // 20261104 ZJH 顶行左边
        m_pCam = new QLabel(this);                       // 20261104 ZJH 相机
        pTop->addWidget(m_pCam);                         // 20261104 ZJH 跟在位置名后面
        pTop->addStretch(1);                             // 20261104 ZJH 状态靠右
        m_pStatus = new QLabel(this);                    // 20261104 ZJH 训没训
        m_pStatus->setObjectName(QStringLiteral("asmMarkStatus"));   // 20261104 ZJH 用例按名字找
        pTop->addWidget(m_pStatus);                      // 20261104 ZJH 顶行右边
        pV->addLayout(pTop);                             // 20261104 ZJH 顶行进卡
        m_pSub = new ElidedChip(this);                   // 20261104 ZJH 用途 · 看哪个 Mark（放不下省略，悬停看全文）
        pV->addWidget(m_pSub);                           // 20261104 ZJH 第二行
        // 20261107 ZJH S2 组卡：逐个位置一行（名字 · 用途 · 训没训）与一行说明（同一张图里找几个 Mark 怎么做）——不是组卡就藏着（不加卡高）
        m_pMembers = new QLabel(this);                   // 20261107 ZJH 逐个位置
        m_pMembers->setObjectName(QStringLiteral("asmShotMembers"));   // 20261107 ZJH 用例 / 截图按名字找
        m_pMembers->setWordWrap(true);                   // 20261107 ZJH 卡定宽：长了折行
        m_pMembers->hide();                              // 20261107 ZJH 组卡才露
        pV->addWidget(m_pMembers);
        m_pNote = new ElidedChip(this);                  // 20261107 ZJH 说明（固定的一句：不占常驻折行预算，至多两行、放不下省略、悬停看全文）
        m_pNote->setObjectName(QStringLiteral("asmShotNote"));         // 20261107 ZJH 用例 / 截图按名字找
        m_pNote->setMaxLines(2);                         // 20261107 ZJH 卡定宽：一行放不下折成两行
        m_pNote->hide();                                 // 20261107 ZJH 组卡才露
        bindThemedStyle(m_pNote, [](const ThemeTokens& tk) {   // 20261107 ZJH 提醒色（一张图里几个一样的 Mark 整图搜只报一个、还随机）
            return QStringLiteral("color:%1;").arg(tk.colorWarnText.name());   // i18n: skip（样式）
        });
        pV->addWidget(m_pNote);
        m_pThumb = new QLabel(this);                     // 20261104 ZJH 最近一帧小图
        m_pThumb->setFixedSize(kThumbW, kThumbH);        // 20261104 ZJH 定尺寸：没图时也占着位置（卡片对齐）
        m_pThumb->setAlignment(Qt::AlignCenter);         // 20261104 ZJH 图与占位字居中
        pV->addWidget(m_pThumb);                         // 20261104 ZJH 第三行
        m_pLocator = new QComboBox(this);                // 20261104 ZJH 定位方式
        m_pLocator->setObjectName(QStringLiteral("asmMarkLocator"));   // 20261105 ZJH 用例按名字找
        // 20261105 ZJH P6-1 七种定位方式（同 ① 位置表那一列：共用填法与每项悬停说明；标定卡在 setRow 里收成三种匹配）
        syncAsmLocatorCombo(m_pLocator, false, QString(), false);
        m_pLocator->setFocusPolicy(Qt::StrongFocus);     // 20261104 ZJH 滚轮不给焦点
        m_pLocator->installEventFilter(new WheelGuard(m_pLocator));   // 20261104 ZJH 没焦点不吃滚轮
        connect(m_pLocator, qOverload<int>(&QComboBox::activated), this, [this] {   // 20261104 ZJH 用户选了一项才发（程序化选不发）
            if (m_fnLocator) m_fnLocator(m_pLocator->currentData().toString());   // 20261104 ZJH 报给卡排
        });
        pV->addWidget(m_pLocator);                       // 20261104 ZJH 第四行
        // 20261104 ZJH P5-5 ① 的卡：图像来源（相机 / 图片文件夹 / 单张图片）+「选…」——同检测图像源（定位方式那一行在 ① 的卡上不露，不加卡高）
        auto* pSrcRow = new QHBoxLayout();               // 20261104 ZJH 来源一行
        pSrcRow->setSpacing(uiTokens().nSpace1);         // 20261104 ZJH 下拉与按钮之间
        m_pSource = new QComboBox(this);                 // 20261104 ZJH 来源下拉
        m_pSource->setObjectName(QStringLiteral("asmShotSource"));   // 20261104 ZJH 用例按名字找
        m_pSource->addItem(QCoreApplication::translate("AsmMarkCards", "相机"), QStringLiteral("camera"));        // 20261104 ZJH 存盘取值同图像源
        m_pSource->addItem(QCoreApplication::translate("AsmMarkCards", "图片文件夹"), QStringLiteral("folder"));  // 20261104 ZJH 按名字排一张张读
        m_pSource->addItem(QCoreApplication::translate("AsmMarkCards", "单张图片"), QStringLiteral("file"));      // 20261104 ZJH 一直读这一张
        m_pSource->setFocusPolicy(Qt::StrongFocus);      // 20261104 ZJH 滚轮不给焦点
        m_pSource->installEventFilter(new WheelGuard(m_pSource));   // 20261104 ZJH 没焦点不吃滚轮
        connect(m_pSource, qOverload<int>(&QComboBox::activated), this, [this] {   // 20261104 ZJH 用户选了一项才发（程序化选不发）
            const QString strPicked = m_pSource->currentData().toString();          // 20261104 ZJH 选的那一项
            selectSource(m_row.strSource);               // 20261104 ZJH 先退回方案里那一项：宿主写成了会按方案刷回来（取消选文件 / 被拒时不留假象）
            if (m_fnSource && strPicked != m_row.strSource) m_fnSource(strPicked);   // 20261104 ZJH 真换了才报
        });
        pSrcRow->addWidget(m_pSource, 1);                // 20261104 ZJH 下拉占余下的宽
        m_pBrowse = new QPushButton(QCoreApplication::translate("AsmMarkCards", "选…"), this);   // 20261104 ZJH 重选文件夹 / 图片
        m_pBrowse->setObjectName(QStringLiteral("asmShotBrowse"));   // 20261104 ZJH 用例按名字找
        connect(m_pBrowse, &QPushButton::clicked, this, [this] {   // 20261104 ZJH 点了交给卡排
            if (m_fnBrowse) m_fnBrowse();
        });
        pSrcRow->addWidget(m_pBrowse);                   // 20261104 ZJH 靠右
        pV->addLayout(pSrcRow);                          // 20261104 ZJH 第五行（只 ① 的卡露）
        auto* pBtns = new QHBoxLayout();                 // 20261104 ZJH P5-4 最后一行：「拍」与「训练」并排（不加卡高）
        pBtns->setSpacing(uiTokens().nSpace1);           // 20261104 ZJH 两颗之间
        m_pGrab = new QPushButton(QCoreApplication::translate("AsmMarkCards", "拍"), this);   // 20261104 ZJH P5-4 取这个位置一帧
        m_pGrab->setObjectName(QStringLiteral("asmMarkGrab"));     // 20261104 ZJH 用例按名字找
        connect(m_pGrab, &QPushButton::clicked, this, [this] {     // 20261104 ZJH 点了交给卡排
            if (m_fnGrab) m_fnGrab();
        });
        pBtns->addWidget(m_pGrab, 1);                    // 20261104 ZJH 左边
        m_pTrain = new QPushButton(this);                // 20261104 ZJH 训练 / 收起（字在 syncButton 里写）
        m_pTrain->setObjectName(QStringLiteral("asmMarkTrain"));   // 20261104 ZJH 用例按名字找
        connect(m_pTrain, &QPushButton::clicked, this, [this] {    // 20261104 ZJH 点了交给卡排
            if (m_fnTrain) m_fnTrain();
        });
        pBtns->addWidget(m_pTrain, 1);                   // 20261104 ZJH 右边
        pV->addLayout(pBtns);                            // 20261104 ZJH 最后一行
        syncButton();                                    // 20261104 ZJH 按钮字与可用
        restyle();                                       // 20261104 ZJH 外框按主题
    }
    // 20261104 ZJH 换内容（忙不忙、「拍」露不露一起给）
    void setRow(const AsmMarkCardRow& r, bool bBusy, const QString& strBusyWhy, bool bGrab) {
        m_row = r;                                       // 20261104 ZJH 记下
        m_bBusy = bBusy;                                 // 20261104 ZJH 忙
        m_strBusyWhy = strBusyWhy;                       // 20261104 ZJH 忙的原因
        m_bGrabOn = bGrab;                               // 20261104 ZJH P5-4 「拍」露不露
        m_pName->setText(r.strTitle.isEmpty() ? r.strPosition : r.strTitle);   // 20261104 ZJH 位置名（20261107 ZJH S2 组卡写组里几个位置）
        m_pCam->setText(r.strCamera);                    // 20261104 ZJH 相机
        m_pSub->setChipText(r.strSub);                   // 20261104 ZJH 用途一行
        m_pMembers->setText(r.strMembers);               // 20261107 ZJH S2 组卡逐个位置
        m_pMembers->setVisible(!r.strMembers.isEmpty()); // 20261107 ZJH 有才露
        m_pNote->setChipText(r.strNote);                 // 20261107 ZJH S2 组卡说明（记住全文）
        m_pNote->setVisible(!r.strNote.isEmpty());       // 20261107 ZJH 有才露
        // 20261104 ZJH 悬停带位置工位（现场对位置工位名对得上流程画布）
        m_pSub->setToolTip(r.strSub + QLatin1Char('\n') + QCoreApplication::translate("AsmMarkCards", "位置工位：%1").arg(r.strStation));
        // 20261104 ZJH 对到这一张的定位方式（程序化选不发）；20261105 ZJH P6-1 标定卡只给三种匹配，此刻那种不在清单里也照实显示
        syncAsmLocatorCombo(m_pLocator, r.bCalibLocator, r.strLocator, r.bCalibLocator);
        m_pLocator->setVisible(r.bLocatorEditable && r.bTrainable);   // 20261104 ZJH 标定来源不露（标定只认 Mark）；20261104 ZJH P5-4 ① 的卡不露
        m_pTrain->setVisible(r.bTrainable);              // 20261104 ZJH P5-4 ① 的卡不训
        m_pGrab->setVisible(m_bGrabOn);                  // 20261104 ZJH P5-4 接上了取帧才露
        // 20261104 ZJH P5-5 来源：① 的卡、宿主接上了才露；「选…」只在读盘来源时露
        const bool bSrc = r.bSourceEditable && !r.bTrainable;   // 20261104 ZJH 露不露来源一行
        const bool bDisk = r.strSource == QLatin1String("folder") || r.strSource == QLatin1String("file");   // 20261104 ZJH 读盘来源
        m_pSource->setVisible(bSrc);
        m_pBrowse->setVisible(bSrc && bDisk);
        selectSource(r.strSource);                       // 20261104 ZJH 对到方案里那一项（程序化选不发）
        // 20261104 ZJH 悬停：读盘的写路径全文；相机写读哪台
        m_pSource->setToolTip(diskWithoutPath() ? QCoreApplication::translate("AsmMarkCards", "还没选路径：点「选…」选图片文件夹 / 图片")
                              : bDisk ? QCoreApplication::translate("AsmMarkCards", "读：%1（「选…」重选；改回「相机」从 %2 取图）").arg(r.strSourcePath, r.strCamera)
                                    : QCoreApplication::translate("AsmMarkCards", "从相机 %1 取图；选「图片文件夹」/「单张图片」用自己的图调（不用开相机）").arg(r.strCamera));
        m_pBrowse->setToolTip(r.strSourcePath);          // 20261104 ZJH 「选…」悬停看此刻读的路径
        syncStatus();                                    // 20261104 ZJH 状态字与颜色
        syncButton();                                    // 20261104 ZJH 按钮跟上
    }
    // 20261104 ZJH 状态字与颜色：能训的卡写训没训；20261104 ZJH P5-4 ① 的卡写拍没拍到（按画上图没有）
    void syncStatus() {
        const AsmMarkCardRow& r = m_row;                 // 20261104 ZJH 此刻的内容
        if (!r.bTrainable) {                             // 20261104 ZJH P5-4 ① 拍照位置的卡
            m_pStatus->setText(m_bThumb ? QCoreApplication::translate("AsmMarkCards", "拍到了") : QCoreApplication::translate("AsmMarkCards", "没拍"));
            const bool bShot = m_bThumb;                 // 20261104 ZJH 按值捕获
            bindThemedStyle(m_pStatus, [bShot](const ThemeTokens& tk) {   // 20261104 ZJH 拍到了绿、没拍次要色
                return QStringLiteral("color:%1;").arg((bShot ? tk.colorOkText : tk.colorTextDim).name());   // i18n: skip（样式）
            });
            return;
        }
        QString strStatus;                               // 20261104 ZJH 状态字
        if (!isTrainedLocator()) {                       // 20261104 ZJH 找顶点不用训；20261105 ZJH P6-1 几何类都不用训：写定位方式（标定卡上说标定会丢）
            strStatus = r.bCalibLocator ? QCoreApplication::translate("AsmMarkCards", "%1 · 标定会丢").arg(asmLocatorText(r.strLocator)) : asmLocatorText(r.strLocator);
        } else if (r.nTrained > 0) {                     // 20261104 ZJH 训过
            strStatus = QCoreApplication::translate("AsmMarkCards", "已训练");
        } else if (r.nTrained == 0) {                    // 20261104 ZJH 没训
            strStatus = QCoreApplication::translate("AsmMarkCards", "没训练");
        } else {                                         // 20261104 ZJH 钩子没接上
            strStatus = QCoreApplication::translate("AsmMarkCards", "训没训看不到");
        }
        m_pStatus->setText(strStatus);                   // 20261104 ZJH 写上
        // 20261104 ZJH 状态色：训过绿、没训黄、看不到 / 几何类次要色、标定卡上的几何类黄（按值捕获：切主题时按语义重取）
        const int nTrained = r.nTrained;                 // 20261104 ZJH 训没训
        const bool bGeo = !isTrainedLocator();           // 20261105 ZJH P6-1 几何类（不用训）
        const bool bCalibGeo = bGeo && r.bCalibLocator;  // 20261105 ZJH 标定卡上的几何类（标定会丢）
        bindThemedStyle(m_pStatus, [nTrained, bGeo, bCalibGeo](const ThemeTokens& tk) {
            const QColor col = bCalibGeo ? tk.colorWarnText : bGeo ? tk.colorTextDim : nTrained > 0 ? tk.colorOkText : nTrained == 0 ? tk.colorWarnText : tk.colorTextDim;   // 20261104 ZJH 同上面的判法
            return QStringLiteral("color:%1;").arg(col.name());   // i18n: skip（样式）
        });
    }
    // 20261104 ZJH 换小图（空图 = 「还没拍过」）
    void setThumb(const QImage& img) {
        m_bThumb = !img.isNull();                        // 20261104 ZJH 有没有图
        if (m_bThumb) {                                  // 20261104 ZJH 有：等比缩进框里
            m_pThumb->setPixmap(QPixmap::fromImage(img.scaled(kThumbW, kThumbH, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } else {                                         // 20261104 ZJH 没有：清图写占位字
            m_pThumb->setPixmap(QPixmap());
            // 20261104 ZJH P5-4：露着「拍」时说点它（不用开线）
            // 20261104 ZJH P5-5 评审 M3：读盘来源还没选路径（新建框里选了图片文件夹却没选目录）——说去点「选…」
            if (diskWithoutPath()) m_pThumb->setText(QCoreApplication::translate("AsmMarkCards", "还没选图片：点「选…」"));
            else m_pThumb->setText(m_bGrabOn ? QCoreApplication::translate("AsmMarkCards", "还没拍过：点「拍」取一张") : QCoreApplication::translate("AsmMarkCards", "还没拍过"));
        }
        if (!m_row.bTrainable) syncStatus();             // 20261104 ZJH P5-4 ① 的卡：拍没拍到跟着图
    }
    bool hasThumb() const { return m_bThumb; }           // 20261104 ZJH 画上小图没有
    QString statusText() const { return m_pStatus->text(); }   // 20261104 ZJH 状态那一行
    QString titleText() const { return m_pName->text(); }      // 20261107 ZJH S2 顶行名字
    QString subText() const { return m_pSub->chipText(); }     // 20261107 ZJH S2 用途一行
    QString membersText() const { return m_pMembers->isHidden() ? QString() : m_pMembers->text(); }   // 20261107 ZJH S2 逐个位置（没露 = 空）
    QString noteText() const { return m_pNote->isHidden() ? QString() : m_pNote->chipText(); }        // 20261107 ZJH S2 说明（全文；没露 = 空）
    QPushButton* trainButton() const { return m_pTrain; }      // 20261104 ZJH 「训练」/「收起」
    QPushButton* grabButton() const { return m_pGrab; }        // 20261104 ZJH P5-4 「拍」
    QComboBox* locatorCombo() const { return m_pLocator; }     // 20261104 ZJH 定位方式
    QComboBox* sourceCombo() const { return m_pSource; }       // 20261104 ZJH P5-5 图像来源
    QPushButton* browseButton() const { return m_pBrowse; }    // 20261104 ZJH P5-5 「选…」
    // 20261104 ZJH 模板开着没有：框与按钮字跟上
    void setOpen(bool bOn) {
        if (m_bOpen == bOn) return;   // 20261104 ZJH 没变
        m_bOpen = bOn;                // 20261104 ZJH 记下
        syncButton();                 // 20261104 ZJH 按钮字
        restyle();                    // 20261104 ZJH 外框
    }

private:
    bool isTrainedLocator() const { return assembly::asmLocatorTrained(m_row.strLocator); }   // 20261105 ZJH P6-1 匹配类要训练（找圆 / 找矩形 / 找顶点 / Blob 不用）
    bool isDisk() const { return m_row.strSource == QLatin1String("folder") || m_row.strSource == QLatin1String("file"); }   // 20261104 ZJH P5-5 读盘来源
    bool diskWithoutPath() const { return m_row.bSourceEditable && isDisk() && m_row.strSourcePath.trimmed().isEmpty(); }   // 20261104 ZJH P5-5 读盘却没选路径
    // 20261104 ZJH P5-5 来源下拉对到某一项（程序化选不发：activated 只在用户选时发）；认不得的值按相机（同 frameSourceOf）
    void selectSource(const QString& strSource) {
        const int nIdx = m_pSource->findData(strSource);   // 20261104 ZJH 第几项
        m_pSource->setCurrentIndex(nIdx >= 0 ? nIdx : 0);  // 20261104 ZJH 没有 = 相机
    }
    // 20261104 ZJH 按钮：开着写「收起」（随时能点）；否则「训练」，找顶点不用训、忙时灰，悬停说原因或去哪做
    void syncButton() {
        m_pSource->setEnabled(!m_bBusy);   // 20261104 ZJH P5-5 来源：忙时灰（拍着 / 标定 / 试跑时换来源要重装运行）
        m_pBrowse->setEnabled(!m_bBusy);   // 20261104 ZJH P5-5 「选…」同上
        m_pGrab->setEnabled(!m_bBusy);   // 20261104 ZJH P5-4 「拍」：忙时灰（相机在被标定 / 试跑用，或上一张还没拍回来）
        // 20261104 ZJH P5-5 悬停按来源说「拍」做什么（评审 L7：读盘的不是取相机）
        m_pGrab->setToolTip(m_bBusy ? m_strBusyWhy
                            : m_row.strSource == QLatin1String("folder")
                                ? QCoreApplication::translate("AsmMarkCards", "图片文件夹：换到下一张（按名字排，到头回第一张），钉成调机图：下面训练、图上框 Mark 都用这一张")
                            : m_row.strSource == QLatin1String("file")
                                ? QCoreApplication::translate("AsmMarkCards", "单张图片：重读这一张（盘上换了图也跟上）")
                                : QCoreApplication::translate("AsmMarkCards", "从这个位置的相机取一帧（不用开线），钉成它的调机图：下面训练、图上框 Mark 都用这一张"));
        if (m_bOpen) {                // 20261104 ZJH 下面开着这一条的模板
            m_pTrain->setText(QCoreApplication::translate("AsmMarkCards", "收起"));
            m_pTrain->setEnabled(true);   // 20261104 ZJH 收起不受忙限制
            m_pTrain->setToolTip(QCoreApplication::translate("AsmMarkCards", "收起下面的模板页"));
            return;
        }
        // 20261104 ZJH 没开：匹配类写「训练」；20261105 ZJH P6-1 几何类写「设置」（不用训练：框与参数在下面就地调，改了就生效）
        const bool bTrain = isTrainedLocator();          // 20261105 ZJH 匹配类
        m_pTrain->setText(bTrain ? QCoreApplication::translate("AsmMarkCards", "训练") : QCoreApplication::translate("AsmMarkCards", "设置"));
        m_pTrain->setEnabled(!m_bBusy);                  // 20261104 ZJH 忙：灰（20261105 ZJH P6-1 找顶点也能点：就地调两个框）
        // 20261104 ZJH 悬停：忙说原因、否则说就地做什么
        m_pTrain->setToolTip(m_bBusy  ? m_strBusyWhy
                             : bTrain ? QCoreApplication::translate("AsmMarkCards", "在下面就地做这个 Mark 的模板：框选、训练、回测通过就生效；参数在模板图右边，改了就生效")
                                      : QCoreApplication::translate("AsmMarkCards", "在下面就地调「%1」的框与参数（不用训练）：改了就生效，找到的画在图上").arg(asmLocatorText(m_row.strLocator)));
    }
    // 20261104 ZJH 外框：开着 2 px 强调色、否则 1 px 边框色（登记成跟主题的：切主题按同一个函数重设）
    void restyle() {
        const bool bOpen = m_bOpen;   // 20261104 ZJH 按值捕获此刻开没开
        bindThemedStyle(this, [bOpen](const ThemeTokens& t) {
            return QStringLiteral("#asmMarkCard{border:%1px solid %2;border-radius:%3px;background:%4;}")   // i18n: skip（样式）
                .arg(bOpen ? 2 : 1)
                .arg((bOpen ? t.colorAccent : t.colorBorder).name())
                .arg(t.nRadiusPx)
                .arg(t.colorPanel.name());
        });
    }

    std::function<void()> m_fnTrain;                  // 20261104 ZJH 点了按钮
    std::function<void()> m_fnGrab;                   // 20261104 ZJH P5-4 点了「拍」
    std::function<void(const QString&)> m_fnLocator;  // 20261104 ZJH 换了定位方式
    std::function<void(const QString&)> m_fnSource;   // 20261104 ZJH P5-5 来源下拉选了一项
    std::function<void()> m_fnBrowse;                 // 20261104 ZJH P5-5 点了「选…」
    AsmMarkCardRow m_row;                             // 20261104 ZJH 此刻的内容
    bool m_bOpen = false;                             // 20261104 ZJH 下面开着这一条的模板
    bool m_bBusy = false;                             // 20261104 ZJH 忙
    QString m_strBusyWhy;                             // 20261104 ZJH 忙的原因
    bool m_bThumb = false;                            // 20261104 ZJH 画上小图没有
    bool m_bGrabOn = false;                           // 20261104 ZJH P5-4 「拍」露不露
    QLabel* m_pName = nullptr;                        // 20261104 ZJH 位置名
    QLabel* m_pCam = nullptr;                         // 20261104 ZJH 相机
    QLabel* m_pStatus = nullptr;                      // 20261104 ZJH 训没训
    ElidedChip* m_pSub = nullptr;                     // 20261104 ZJH 用途一行
    QLabel* m_pMembers = nullptr;                     // 20261107 ZJH S2 组卡逐个位置
    ElidedChip* m_pNote = nullptr;                    // 20261107 ZJH S2 组卡说明
    QLabel* m_pThumb = nullptr;                       // 20261104 ZJH 小图
    QComboBox* m_pLocator = nullptr;                  // 20261104 ZJH 定位方式
    QPushButton* m_pTrain = nullptr;                  // 20261104 ZJH 训练 / 收起
    QPushButton* m_pGrab = nullptr;                   // 20261104 ZJH P5-4 拍
    QComboBox* m_pSource = nullptr;                   // 20261104 ZJH P5-5 图像来源
    QPushButton* m_pBrowse = nullptr;                 // 20261104 ZJH P5-5 选…
};

// 20261104 ZJH 建滚动区与横排（卡片多了横着滚，不撑宽窗口）
AsmMarkCards::AsmMarkCards(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("asmMarkCards"));   // 20261104 ZJH 用例 / 截图按名字找
    auto* pV = new QVBoxLayout(this);                // 20261104 ZJH 只放滚动区
    pV->setContentsMargins(0, 0, 0, 0);              // 20261104 ZJH 不留边
    auto* pScroll = new QScrollArea(this);           // 20261104 ZJH 横着滚
    pScroll->setWidgetResizable(true);               // 20261104 ZJH 内容跟视口高
    pScroll->setFrameShape(QFrame::NoFrame);         // 20261104 ZJH 不要框
    pScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // 20261104 ZJH 只横着滚
    auto* pInner = new QWidget(pScroll);             // 20261104 ZJH 卡片的容器
    m_pLay = new QHBoxLayout(pInner);                // 20261104 ZJH 横排
    m_pLay->setContentsMargins(0, 0, 0, 0);          // 20261104 ZJH 不留边
    m_pLay->setSpacing(uiTokens().nSpace2);          // 20261104 ZJH 卡片之间
    m_pLay->addStretch(1);                           // 20261104 ZJH 卡片靠左（新卡插在弹簧之前）
    pScroll->setWidget(pInner);                      // 20261104 ZJH 交给滚动区
    pV->addWidget(pScroll);                          // 20261104 ZJH 滚动区占满本部件
}

AsmMarkCards::~AsmMarkCards() = default;   // 20261104 ZJH 卡片挂在本部件下，随它一起删

// 20261104 ZJH 全量刷（见头文件）
void AsmMarkCards::setCards(const QVector<AsmMarkCardRow>& vecCards) {
    bool bSame = vecCards.size() == m_vecRows.size();   // 20261104 ZJH 张数一样
    // 20261104 ZJH 逐张比身份：位置名与位置工位（评审：同名位置换了工位时小图要重取）
    for (qsizetype i = 0; bSame && i < vecCards.size(); ++i) {
        bSame = vecCards.at(i).strPosition == m_vecRows.at(i).strPosition && vecCards.at(i).strStation == m_vecRows.at(i).strStation;
    }
    if (!bSame) {                                       // 20261104 ZJH 变了：整排重建
        for (AsmMarkCardFrame* p : m_vecFrames) {       // 20261104 ZJH 旧卡逐张摘掉
            m_pLay->removeWidget(p);                    // 20261104 ZJH 先从布局里摘
            p->hide();                                  // 20261104 ZJH 藏起
            p->deleteLater();                           // 20261104 ZJH 推到下一拍删（可能正处在它自己的按钮回调里）
        }
        m_vecFrames.clear();                            // 20261104 ZJH 清账
        for (qsizetype i = 0; i < vecCards.size(); ++i) {   // 20261104 ZJH 逐张建
            const int nIndex = static_cast<int>(i);         // 20261104 ZJH 第几张
            const QString strPos = vecCards.at(i).strPosition;   // 20261104 ZJH 位置名（下拉回调按它报）
            auto* p = new AsmMarkCardFrame([this, nIndex] { onTrain(nIndex); },
                                           [this, strPos] { emit grabRequested(strPos); },   // 20261104 ZJH P5-4 点了「拍」：报位置名
                                           [this, strPos](const QString& strLoc) { emit locatorPicked(strPos, strLoc); },
                                           [this, strPos](const QString& strSrc) { emit sourcePicked(strPos, strSrc); },   // 20261104 ZJH P5-5 换了来源
                                           [this, strPos] { emit browseRequested(strPos); },                               // 20261104 ZJH P5-5 点了「选…」
                                           m_pLay->parentWidget());
            m_pLay->insertWidget(m_pLay->count() - 1, p);   // 20261104 ZJH 插在弹簧之前
            m_vecFrames << p;                               // 20261104 ZJH 记下
        }
    }
    m_vecRows = vecCards;                               // 20261104 ZJH 记下内容
    for (qsizetype i = 0; i < vecCards.size(); ++i) m_vecFrames.at(i)->setRow(vecCards.at(i), m_bBusy, m_strBusyWhy, m_bGrab);   // 20261104 ZJH 逐张换内容
    if (!bSame) refreshThumbs();                        // 20261104 ZJH 新卡取一次小图
    syncMinHeight();                                    // 20261104 ZJH 最小高跟上（20261104 ZJH P5-5 来源一行露 / 藏会改卡高：每次都算）
    if (indexOf(m_strOpen) < 0) m_strOpen.clear();      // 20261104 ZJH 开着的那张没了
    syncOpen();                                         // 20261104 ZJH 框与按钮字跟上
}

// 20261104 ZJH 重取小图
void AsmMarkCards::refreshThumbs() {
    for (qsizetype i = 0; i < m_vecFrames.size(); ++i) {   // 20261104 ZJH 逐张
        m_vecFrames.at(i)->setThumb(m_fnThumb ? m_fnThumb(m_vecRows.at(i).strStation) : QImage());   // 20261104 ZJH 没给取法 = 没图
    }
}

// 20261104 ZJH 程序化标出开着的那张（没有这张 = 谁都不开）
void AsmMarkCards::setOpen(const QString& strPosition) {
    m_strOpen = indexOf(strPosition) >= 0 ? strPosition : QString();   // 20261104 ZJH 有这张才算
    syncOpen();                                                         // 20261104 ZJH 框与按钮字跟上
}

// 20261104 ZJH 忙：各张「训练」跟上
void AsmMarkCards::setBusy(bool bBusy, const QString& strWhy) {
    if (m_bBusy == bBusy && m_strBusyWhy == strWhy) return;   // 20261104 ZJH 没变
    // 20261104 ZJH P5-5 真软件走查：变忙要把各张卡的按钮 / 下拉一张张灰掉——焦点在卡上时，Qt 每灰掉一个有焦点的就把焦点挪到后面还亮着的那个，
    // 滚动区跟着焦点一路滚到最后一张（点了第 2 张的「拍」，整排滚到头，看不见它换了图）：先把卡上的焦点放掉
    if (bBusy) {
        QWidget* pFocus = QApplication::focusWidget();          // 20261104 ZJH 此刻的焦点
        if (pFocus && isAncestorOf(pFocus)) pFocus->clearFocus();   // 20261104 ZJH 在卡上：放掉（不挪到别处）
    }
    m_bBusy = bBusy;                                          // 20261104 ZJH 记下
    m_strBusyWhy = strWhy;                                    // 20261104 ZJH 原因
    for (qsizetype i = 0; i < m_vecFrames.size(); ++i) m_vecFrames.at(i)->setRow(m_vecRows.at(i), m_bBusy, m_strBusyWhy, m_bGrab);   // 20261104 ZJH 逐张重设
}

// 20261104 ZJH P5-4 「拍」露不露：各张跟上（占位字一起换：露着时说点「拍」）
void AsmMarkCards::setGrabAvailable(bool bOn) {
    if (m_bGrab == bOn) return;   // 20261104 ZJH 没变
    m_bGrab = bOn;                // 20261104 ZJH 记下
    for (qsizetype i = 0; i < m_vecFrames.size(); ++i) m_vecFrames.at(i)->setRow(m_vecRows.at(i), m_bBusy, m_strBusyWhy, m_bGrab);   // 20261104 ZJH 逐张重设
    refreshThumbs();              // 20261104 ZJH 占位字跟上
}

// 20261104 ZJH 第 nIndex 张点了按钮：开着的点 = 收起，别的点 = 开它
void AsmMarkCards::onTrain(int nIndex) {
    if (nIndex < 0 || nIndex >= m_vecRows.size()) return;      // 20261104 ZJH 越界（重建中途）
    const QString strPos = m_vecRows.at(nIndex).strPosition;   // 20261104 ZJH 拷一份（发信号时宿主可能重刷）
    // 20261104 ZJH 评审：不先自己标开没开（宿主可能拒、可能走整页）——开着的请收起，别的请开；框与按钮字等宿主 setOpen
    if (strPos == m_strOpen) emit closeRequested();            // 20261104 ZJH 点的是开着的那张
    else emit trainRequested(strPos);                          // 20261104 ZJH 点的是别的
}

// 20261104 ZJH 最小高（见头文件）：没卡 = 0
void AsmMarkCards::syncMinHeight() {
    int nCardH = 0;                                                                            // 20261104 ZJH 一张卡要的高
    // 20261107 ZJH S2：组卡多了逐个位置与说明几行、比别的卡高——取最高的那张（原来取第一张：第一张不是组卡时组卡被压扁）
    for (const AsmMarkCardFrame* p : m_vecFrames) nCardH = std::max(nCardH, p->sizeHint().height());
    const int nBar = style()->pixelMetric(QStyle::PM_ScrollBarExtent);                         // 20261104 ZJH 横向滚动条的高
    setMinimumHeight(nCardH > 0 ? nCardH + nBar + uiTokens().nSpace1 : 0);                     // 20261104 ZJH 卡 + 滚动条 + 一点余量
}

// 20261104 ZJH 框与按钮字跟 m_strOpen
void AsmMarkCards::syncOpen() {
    for (qsizetype i = 0; i < m_vecFrames.size(); ++i) m_vecFrames.at(i)->setOpen(!m_strOpen.isEmpty() && m_vecRows.at(i).strPosition == m_strOpen);
}

// 20261104 ZJH 这张卡在第几（没有 = -1）
int AsmMarkCards::indexOf(const QString& strPosition) const {
    for (qsizetype i = 0; i < m_vecRows.size(); ++i) {                         // 20261104 ZJH 逐张比
        if (m_vecRows.at(i).strPosition == strPosition) return static_cast<int>(i);   // 20261104 ZJH 找到
    }
    return -1;   // 20261104 ZJH 没有
}

// 20261104 ZJH 用例口子：各卡的位置名
QStringList AsmMarkCards::positions() const {
    QStringList lst;                                                      // 20261104 ZJH 结果
    for (const AsmMarkCardRow& r : m_vecRows) lst << r.strPosition;       // 20261104 ZJH 按显示顺序
    return lst;                                                           // 20261104 ZJH 交回
}

// 20261104 ZJH 用例口子：那张卡的状态字（没有 = 空）
QString AsmMarkCards::cardStatus(const QString& strPosition) const {
    const int n = indexOf(strPosition);                              // 20261104 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->statusText() : QString();     // 20261104 ZJH 交回状态字
}

// 20261104 ZJH 用例口子：那张卡按钮上的字（没有 = 空）
QString AsmMarkCards::trainText(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->trainButton()->text() : QString();   // 20261104 ZJH 交回按钮字
}

// 20261104 ZJH 用例口子：那张卡的按钮能不能点
bool AsmMarkCards::trainEnabled(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                // 20261104 ZJH 第几张
    return n >= 0 && m_vecFrames.at(n)->trainButton()->isEnabled();    // 20261104 ZJH 有这张且按钮亮着
}

// 20261104 ZJH 用例口子：点那张卡的按钮
bool AsmMarkCards::pressTrain(const QString& strPosition) {
    const int n = indexOf(strPosition);                                               // 20261104 ZJH 第几张
    if (n < 0 || !m_vecFrames.at(n)->trainButton()->isEnabled()) return false;        // 20261104 ZJH 没有 / 灰着
    m_vecFrames.at(n)->trainButton()->click();   // 20261104 ZJH 与用户点同一条路
    return true;                                 // 20261104 ZJH 点到了
}

// 20261104 ZJH 用例口子：那张卡的定位方式下拉选一项
bool AsmMarkCards::pickLocator(const QString& strPosition, const QString& strLocator) {
    const int n = indexOf(strPosition);                               // 20261104 ZJH 第几张
    if (n < 0 || !m_vecRows.at(n).bLocatorEditable) return false;     // 20261104 ZJH 没有 / 不能换
    QComboBox* p = m_vecFrames.at(n)->locatorCombo();                 // 20261104 ZJH 它的下拉
    const int nIdx = p->findData(strLocator);                         // 20261104 ZJH 要选的那一项
    if (nIdx < 0) return false;                                       // 20261104 ZJH 不认识
    p->setCurrentIndex(nIdx);   // 20261104 ZJH 选上
    emit p->activated(nIdx);    // 20261104 ZJH 与用户选同一条路（程序化 setCurrentIndex 不发 activated）
    return true;                // 20261104 ZJH 选到了
}

// 20261105 ZJH P6-1 用例口子：那张卡定位方式下拉里的各项
QStringList AsmMarkCards::locatorChoices(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                            // 20261105 ZJH 第几张
    if (n < 0 || !m_vecRows.at(n).bLocatorEditable || !m_vecRows.at(n).bTrainable) return {};   // 20261105 ZJH 没有 / 不露下拉
    QStringList lst;                                                               // 20261105 ZJH 交回的数据键
    const QComboBox* p = m_vecFrames.at(n)->locatorCombo();                        // 20261105 ZJH 它的下拉
    for (int i = 0; i < p->count(); ++i) lst << p->itemData(i).toString();        // 20261105 ZJH 逐项
    return lst;
}

// 20261104 ZJH 用例口子：那张卡画上小图没有
bool AsmMarkCards::hasThumb(const QString& strPosition) const {
    const int n = indexOf(strPosition);              // 20261104 ZJH 第几张
    return n >= 0 && m_vecFrames.at(n)->hasThumb();  // 20261104 ZJH 有这张且画上了
}

// 20261104 ZJH P5-4 用例口子：那张卡的「拍」露着且能点（isHidden 不看祖先：页没露时也能问）
bool AsmMarkCards::grabEnabled(const QString& strPosition) const {
    const int n = indexOf(strPosition);                     // 20261104 ZJH 第几张
    if (n < 0) return false;                                // 20261104 ZJH 没有这张
    QPushButton* p = m_vecFrames.at(n)->grabButton();       // 20261104 ZJH 它的「拍」
    return !p->isHidden() && p->isEnabled();                // 20261104 ZJH 露着且亮着
}

// 20261104 ZJH P5-4 用例口子：点那张卡的「拍」
bool AsmMarkCards::pressGrab(const QString& strPosition) {
    if (!grabEnabled(strPosition)) return false;            // 20261104 ZJH 没有 / 藏着 / 灰着
    m_vecFrames.at(indexOf(strPosition))->grabButton()->click();   // 20261104 ZJH 与用户点同一条路
    return true;                                            // 20261104 ZJH 点到了
}

// 20261104 ZJH P5-4 用例口子：那张卡露不露「训练」
bool AsmMarkCards::trainVisible(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    return n >= 0 && !m_vecFrames.at(n)->trainButton()->isHidden();      // 20261104 ZJH 有这张且没藏
}

// 20261104 ZJH P5-5 那张卡的位置工位
QString AsmMarkCards::stationOf(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    return n >= 0 ? m_vecRows.at(n).strStation : QString();              // 20261104 ZJH 没有这张 = 空
}

// 20261104 ZJH P5-5 用例口子：那张卡来源下拉此刻选的
QString AsmMarkCards::sourceShown(const QString& strPosition) const {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    if (n < 0 || m_vecFrames.at(n)->sourceCombo()->isHidden()) return QString();   // 20261104 ZJH 没有 / 没露
    return m_vecFrames.at(n)->sourceCombo()->currentData().toString();   // 20261104 ZJH 选的那一项
}

// 20261104 ZJH P5-5 用例口子：来源下拉选一项（与用户选同一条路）
bool AsmMarkCards::pickSource(const QString& strPosition, const QString& strSource) {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    if (n < 0) return false;                                             // 20261104 ZJH 没有这张
    QComboBox* p = m_vecFrames.at(n)->sourceCombo();                     // 20261104 ZJH 它的下拉
    if (p->isHidden() || !p->isEnabled()) return false;                  // 20261104 ZJH 没露 / 灰着
    const int nIdx = p->findData(strSource);                             // 20261104 ZJH 要选的那一项
    if (nIdx < 0) return false;                                          // 20261104 ZJH 不认识
    p->setCurrentIndex(nIdx);   // 20261104 ZJH 选上
    emit p->activated(nIdx);    // 20261104 ZJH 程序化 setCurrentIndex 不发 activated
    return true;                // 20261104 ZJH 选到了
}

// 20261104 ZJH P5-5 用例口子：点「选…」
bool AsmMarkCards::pressBrowse(const QString& strPosition) {
    const int n = indexOf(strPosition);                                  // 20261104 ZJH 第几张
    if (n < 0) return false;                                             // 20261104 ZJH 没有这张
    QPushButton* p = m_vecFrames.at(n)->browseButton();                  // 20261104 ZJH 它的按钮
    if (p->isHidden() || !p->isEnabled()) return false;                  // 20261104 ZJH 藏着 / 灰着
    p->click();                 // 20261104 ZJH 与用户点同一条路
    return true;                // 20261104 ZJH 点到了
}

// 20261107 ZJH S2 用例口子：哪张卡上有这个位置（组卡按成员认）
QString AsmMarkCards::cardOf(const QString& strPosition) const {
    for (const AsmMarkCardRow& r : m_vecRows) {                          // 20261107 ZJH 逐张
        if (r.strPosition == strPosition || r.lstMembers.contains(strPosition)) return r.strPosition;   // 20261107 ZJH 是它自己或它的成员
    }
    return QString();                                                    // 20261107 ZJH 没有
}

// 20261107 ZJH S2 用例口子：那张卡上的位置
QStringList AsmMarkCards::members(const QString& strCard) const {
    const int n = indexOf(strCard);                                      // 20261107 ZJH 第几张
    if (n < 0) return {};                                                // 20261107 ZJH 没有这张
    const AsmMarkCardRow& r = m_vecRows.at(n);                           // 20261107 ZJH 它的内容
    return r.lstMembers.isEmpty() ? QStringList{r.strPosition} : r.lstMembers;   // 20261107 ZJH 不是组卡 = 只有它自己
}

// 20261107 ZJH S2 用例口子：那张卡顶行的名字
QString AsmMarkCards::cardTitle(const QString& strCard) const {
    const int n = indexOf(strCard);                                      // 20261107 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->titleText() : QString();          // 20261107 ZJH 没有这张 = 空
}

// 20261107 ZJH S2 用例口子：那张卡用途一行
QString AsmMarkCards::cardSub(const QString& strCard) const {
    const int n = indexOf(strCard);                                      // 20261107 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->subText() : QString();            // 20261107 ZJH 没有这张 = 空
}

// 20261107 ZJH S2 用例口子：那张卡逐个位置那几行
QString AsmMarkCards::memberText(const QString& strCard) const {
    const int n = indexOf(strCard);                                      // 20261107 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->membersText() : QString();        // 20261107 ZJH 没露 / 没有这张 = 空
}

// 20261107 ZJH S2 用例口子：那张卡说明一行
QString AsmMarkCards::cardNote(const QString& strCard) const {
    const int n = indexOf(strCard);                                      // 20261107 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->noteText() : QString();           // 20261107 ZJH 没露 / 没有这张 = 空
}

}  // namespace quartz::ui
