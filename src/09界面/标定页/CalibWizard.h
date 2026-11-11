#pragma once
// 20260915 ZJH M5-T2（标定页向导 O-10，学基恩士"标定是向导里的一步，不是要填内参的对话框"）：五步——
//   ① 选模式（比例 / 九点 / 标定板 / 编码棋盘格〔20260929 加〕，各配一张示意图与一句话）
//   ② 输入（比例：已知长度 + 在图上点两点；九点：像素↔世界点对表，像素可在图上点；标定板：图集目录 + 板描述 + 镜头几个数）
//   ③ 计算（CalibSolver，报比例/残差/质量结论）
//   ④ 校验（标定板：留出法；所有模式：实物校验——在图上点一段已知长度看偏差）
//   ⑤ 保存（<工位>.calib.json 相对 recipes/，宿主再把路径写进方案并重装工位）
// 非界面部分在 CalibWizardLogic（有用例）。像素点选走 HalconView 的 pixelClicked（本轮加的信号）
// 20261107 ZJH 第 ② 步两种板加「从相机采一张」（用户 11-07「这个内参标定不能直接相机采图做标定」）：宿主经 setGrabHooks 交候选相机与取帧函数，
// 每点一次抓一帧存进 recipes/<工位>.calibimages/、当场找一遍板；右侧显示刚采的那张（带找板结果），下面一条缩略图标「找到 / 没找到」、可删
// 20261107 ZJH 用户 11-07「要支持 AlignSim 所有的标定板，这些都是现场用到的」：① 的「标定板」与「编码棋盘格」两张卡合成一张「标定板（多姿态）」，
// ② 第一行「板型」下拉（HALCON 标准板 / 棋盘格 / 对称圆点 / 非对称圆点 / DM 码棋盘格 / Halcon 风格圆点板〔下一版，灰着〕），按板型只露它要的参数
// 20261108 ZJH T3：下拉改成 AlignSim「图案」同序同名（棋盘格 / 对称圆点 / 非对称圆点 / Halcon 风格圆点板 / DM 码棋盘格）+ 最后「HALCON 官方标定板」，缺省棋盘格；
// 单张找板没找到时认板型（CalibSolver::recognizeBoard），前面没有找到的图就直接改好；板描述文件改成内置 22 个的下拉；打开已有标定按标定文件还原
#include "CalibWizardLogic.h"
#include "Frame.h"

#include <QDialog>
#include <QImage>      // 20261107 ZJH 板图的缩略图（BoardShot::imgThumb）
#include <QString>
#include <QVector>     // 20261107 ZJH 板图列表、候选相机
#include <functional>  // 20261107 ZJH 取帧钩子

class QComboBox;  // 20261031 ZJH 前置声明：镜头型号下拉
class QDoubleSpinBox;  // 20261031 ZJH 前置声明：长度、焦距等小数框
class QFormLayout;     // 20261031 ZJH 前置声明：两种板共用的输入表单
class QLayout;         // 20261031 ZJH 前置声明：表单里按模式藏起的那一行
class QLabel;          // 20261031 ZJH 前置声明：标题、提示与读数标签
class QLineEdit;       // 20261031 ZJH 前置声明：图集目录与板描述文件的路径框
class QPushButton;     // 20261031 ZJH 前置声明：上一步、下一步等按钮
class QRadioButton;    // 20261031 ZJH 前置声明：四种模式的单选钮
class QSpinBox;        // 20261031 ZJH 前置声明：参考姿态序号框
class QStackedWidget;  // 20261031 ZJH 前置声明：五步页与输入页的叠放
class QTableWidget;    // 20261031 ZJH 前置声明：九点的点对表
class QCheckBox;       // 20261031 ZJH 前置声明：投影模式勾选框
class QPlainTextEdit;  // 20261031 ZJH 前置声明：计算与校验结果的文本区
class QListWidget;     // 20261107 ZJH 前置声明：板图缩略图条

class QPixmap;   // 20261028 ZJH P3-z：calibModeSketch 的返回类型

namespace HalconCpp { class HImage; }   // 20261107 ZJH 前置声明：采来 / 读进来的板图

namespace quartz::ui {

class HalconView;     // 20261031 ZJH 右侧点选像素用的图像视图（前置声明）
struct ThemeTokens;   // 20261028 ZJH P3-z：calibModeSketch 的形参

// 20261107 ZJH 标定向导「从相机采一张」的钩子：宿主（组合根）交进来；不交 = 没有这一行（同旧样子）
struct CalibGrabHooks {
    QVector<CalibGrabSource> vecSources;   // 20261107 ZJH 候选相机（calibGrabSources 算：普通工位 = 自己的相机，对位工位 = 位置表用到的相机）；一台时下拉藏起
    // 20261107 ZJH 抓一帧：src = 哪台相机与替它取图的工位；fnDone(帧, 没出图的原因, 是不是产线最近一帧) 在界面线程上回（可能在本次调用之后）；
    // 交回假 = 没开始，*pErr 说原因。宿主走 fnGrabCameraFrame 那条路：产线在跑给该工位最近一帧，停着开预览单抓一帧
    std::function<bool(const CalibGrabSource& src, std::function<void(const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine)> fnDone,
                       QString* pErr)> fnGrab;
};

// 20261028 ZJH P3-z（设计 §2，审核 V15）：「选模式」页每种模式的示意图（逻辑 160×90），按 dDpr 建物理像素位图并记下缩放比——高分屏不糊。
// 纯绘制函数（只读令牌），用例直接调
QPixmap calibModeSketch(CalibWizardMode mode, const ThemeTokens& t, qreal dDpr);

// 20261031 ZJH 标定向导对话框：五步走完，把标定写成工位的标定文件
class CalibWizard : public QDialog {
    Q_OBJECT
public:
    // 20260915 ZJH pFrame：在图上点点用的底图（工位当前那一帧，可空 = 只能手填）；strExisting：方案里已有的标定文件（可空）
    CalibWizard(const QString& strStation, const abi::FramePtr& pFrame, const QString& strExistingCalib, QWidget* pParent = nullptr);
    QString savedRelativePath() const { return m_strSavedPath; }   // accept() 之后：写进方案的相对路径
    // 20261107 ZJH 交「从相机采一张」的候选相机与取帧函数（exec 之前调；不调 = 没有这一行）
    void setGrabHooks(const CalibGrabHooks& hooks);
    // 20261107 ZJH 选目录：把目录里的图并进板图列表（保序、按路径去重；「选目录…」按钮与用例都走它）。交回假 = 目录扫不出图（*pErr 说原因）
    bool addImageDirectory(const QString& strDir, QString* pErr);
    QStringList imagePaths() const;   // 20261107 ZJH 板图列表（求解按这个顺序；用例读）
    QString calibImageDir() const;    // 20261107 ZJH 采来的图放哪：recipes/<工位>.calibimages 的绝对路径
    // 20261111 ZJH P2（两层共存）：单独清除已有标定的一层——把「去掉这一层」的标定写成工位的标定文件、记下路径、关掉对话框（Accepted），
    // 宿主据此写方案、重装工位并登记撤销（同保存向导：标定文件字节变了就是一步可撤销）。界面按钮点了先弹确认再调它；用例直接调。失败时写原因交回假
    bool clearLayer(vision::CalibLayer eLayer, QString* pErr);
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：这次标的是哪台相机、存到哪个文件（相对 recipes/；空 = <工位>.calib.json）。exec 之前调；
    // 标题与第 ① 步写明在标哪台相机，从相机采图缺省选这台
    void setCameraTarget(const QString& strCamera, const QString& strSaveRel);
    QString savedTarget() const;   // 20261111 ZJH 保存 / 清除 / 复制要写的文件（相对 recipes/）
    // 20261111 ZJH P4 手动复制：别的相机已标定的文件（相机名 + 相对路径）；非空时第 ① 步露「从其它相机复制标定…」。exec 之前调
    struct CopySource { QString strCamera; QString strFile; };
    void setCopySources(const QVector<CopySource>& vecSources);
    // 20261111 ZJH P4：把某台相机的标定（两层）整份复制成这一路的并保存、关闭向导（Accepted）；标明「复制自 相机X（时间）」。按钮点了先弹确认再调它；用例直接调。失败写原因交回假
    bool copyFrom(const QString& strSourceCamera, QString* pErr);
    QString copiedFromCamera() const { return m_strCopiedFrom; }   // 20261111 ZJH P4：accept() 之后：这次是复制来的（宿主记审计）；空 = 不是
    // 20261111 ZJH 评审 I4：底图不是正在标的这台相机的图（来源不明的盘上图 / 这一轮没有它的图）时，宿主交一句话进来，向导第 ① 步与点选那一步明说（不拦）
    void setBaseFrameNote(const QString& strNote);
    QString baseFrameNote() const { return m_strBaseNote; }
    // 20261111 ZJH 评审 I3：打开时已有标定文件读不出的原因（空 = 读得出 / 没有文件）
    QString existingError() const { return m_strExistingErr; }

protected:
    void showEvent(QShowEvent* pEvent) override;                   // 20261031 ZJH 首次显示之后才能给图像视图设静态底图

private:
    // 20261107 ZJH 板图列表里的一张：采来的或选目录来的
    struct BoardShot {
        QString strPath;            // 20261107 ZJH 图的绝对路径
        bool    bGrabbed = false;   // 20261107 ZJH 采来的（删 = 连文件一起删）；选目录来的只从列表去掉
        QString strCheckKey;        // 20261107 ZJH 按哪套找板参数找的（boardCheckKey；空 = 没找过）——参数变了这张算「未检」
        bool    bFound = false;     // 20261107 ZJH 找到板（strCheckKey 对得上时才作数）
        QString strNote;            // 20261107 ZJH 找板结果一句话（找到 N 点 / 没找到：原因）
        QVector<abi::OverlayItem> vecOverlays;   // 20261107 ZJH 画在图上的找板结果
        QImage  imgThumb;           // 20261107 ZJH 缩略图（采来的当场有；选目录来的点开过才有）
    };
    QWidget* buildShotStrip();  // 20261107 ZJH 建右侧图下面那条板图缩略图（列表 + 删所选）
    void     onGrabClicked();   // 20261107 ZJH 「从相机采一张」：交宿主抓一帧
    // 20261107 ZJH 抓到（或没抓到）一帧：存盘、当场找板、进列表、右侧显示
    void     onGrabbed(const CalibGrabSource& src, const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine);
    void     updateGrabRow();   // 20261107 ZJH 采图那一行：有没有钩子、几台相机、在不在采
    bool     isBoardMode() const;          // 20261107 ZJH 当前是几种板之一（标定板卡选中）
    QString  boardCheckKey() const;        // 20261107 ZJH 当前找板参数的口径（模式 + 板描述文件 / 格距 / 板型参数 + 镜头起始参数）
    CalibBoardChoice boardChoice() const;  // 20261107 ZJH 板型下拉当前选的板型
    void     updateBoardRows();            // 20261107 ZJH 按板型露 / 藏表单行、换格距标签与悬停、写方向说明
    void     fillBoardInput(CalibWizardInput* pIn) const;   // 20261107 ZJH 从表单收两种板共用的那组输入（求解与单张找板同一组）
    int      shotState(const BoardShot& s) const;   // 20261107 ZJH 0 = 未检（没找过或参数变了）、1 = 找到、2 = 没找到
    void     checkShot(int nIdx, const HalconCpp::HImage& hoImage);   // 20261107 ZJH 按当前参数找一遍板，结果写进那一张
    // 20261108 ZJH T3：一次找板结果写进第 nIdx 张（口径 = 此刻的找板参数；checkShot 与认板型共用）
    void     storeShotResult(int nIdx, const CalibWizardInput& in, const vision::CalibBoardFindResult& r, int nImageWidth);
    // 20261108 ZJH T3 认板型：第 nIdx 张按当前板型没找到时认一下是哪种板——前面没有按当前板型找到的图就改好板型 / 列数 / 行数（反色、DM 格距）
    // 并把全部板图按新板型重找一遍；已有找到的图只提示不改。交回给提示行的那句（没认出交回空）
    QString  recognizeShot(int nIdx, const HalconCpp::HImage& hoImage);
    void     selectPlateRef(const QString& strRef);   // 20261108 ZJH T3：板描述文件下拉选中这个写法（内置的选那一项，别的加一项）
    void     restoreFromExisting();                   // 20261108 ZJH T3：打开已有标定时照标定文件还原模式与板型（不被新缺省「棋盘格」冲掉）
    void     refreshShotList();            // 20261107 ZJH 重排缩略图（标记跟当前参数）、张数、求解用的路径
    void     updateShotStrip();            // 20261107 ZJH 缩略图条只在两种板的第 ② 步、有图时露；不露时右侧换回工位底图
    void     showShot(int nIdx);           // 20261107 ZJH 点了缩略图：读盘、参数变过就重找、右侧显示
    void     displayShot(int nIdx, const HalconCpp::HImage& hoImage);   // 20261107 ZJH 右侧显示这一张与它的找板结果
    void     restoreStationFrame();        // 20261107 ZJH 右侧换回工位那一帧（离开板图输入时）
    void     deleteSelectedShots();        // 20261107 ZJH 删所选：从列表去掉，采来的连文件一起删
    QString  shotsShortfall() const;       // 20261107 ZJH 能用的板图不够 3 张时那句话（够了交回空）
    void     syncImagePaths();             // 20261107 ZJH 板图列表 → 求解输入的路径
    bool     hasShotPath(const QString& strPath) const;   // 20261107 ZJH 这个路径已在列表里（Windows 不分大小写）
    QWidget* buildModePage();  // 20261031 ZJH 建第 ① 步：选模式页（每种模式一张示意卡）
    QWidget* buildInputPage();  // 20261031 ZJH 建第 ② 步：输入页（两种板共用一张）
    QWidget* buildSolvePage();  // 20261031 ZJH 建第 ③ 步：开始计算按钮与结果文本
    QWidget* buildVerifyPage();  // 20261031 ZJH 建第 ④ 步：留出法与实物校验
    QWidget* buildSavePage();    // 20261031 ZJH 建第 ⑤ 步：保存说明
    void     goTo(int nStep);    // 20261031 ZJH 切到第 nStep 步（0 起），刷新标题、按钮与提示
    void     updateScaleMethodRows();      // 20261111 ZJH P1：按输入方式藏 / 露比例页的行
    void     updateLayerInfo();            // 20261111 ZJH P2：刷新第 ① 步的已有层说明与按钮可用性
    void     onCopyClicked();              // 20261111 ZJH P4：点了「从其它相机复制标定…」：选相机、弹确认，确认了才调 copyFrom
    void     selectGrabCamera();           // 20261111 ZJH P4：从相机采图的下拉缺省选这台相机
    void     onClearLayerClicked(vision::CalibLayer eLayer);   // 20261111 ZJH P2：点了「清除某一层」：弹确认，确认了才调 clearLayer
    bool     collectInput(QString* pErr);  // 20261031 ZJH 从输入页收集输入，不合法时写原因交回假
    void     onPixelClicked(double dRow, double dCol);  // 20261031 ZJH 图上点了一下：按点选状态填像素或量长度
    void     runSolve();                   // 20261031 ZJH 第 ③ 步：收集输入并求解
    void     runHoldout();                 // 20261031 ZJH 第 ④ 步：留出法校验（只对圆点标定板）
    void     runLengthCheck();             // 20261031 ZJH 第 ④ 步：拿点的两点按标称长度做实物校验
    void     doSave();                     // 20261031 ZJH 第 ⑤ 步：写标定文件并关掉对话框
    CalibWizardMode mode() const;          // 20261031 ZJH 看哪个单选钮选中，交回当前模式

    QString         m_strStation;          // 20261031 ZJH 工位名，决定标定文件名
    abi::FramePtr   m_pFrame;              // 20261031 ZJH 点像素用的底图（工位当前那一帧，可空）
    QString         m_strExisting;         // 20261031 ZJH 方案里已有的标定文件（可空，只用来提示会覆盖）
    QString         m_strBaseNote;         // 20261111 ZJH 评审 I4：底图来源提醒（空 = 没问题）
    QString         m_strSavedPath;        // 20261031 ZJH 保存成功后的相对路径，宿主读去写进方案
    CalibWizardInput      m_input;         // 20261031 ZJH 各输入页收集来的输入
    vision::CalibTable    m_table;         // 20261031 ZJH 求解出的标定表，保存时写盘（20261111 ZJH P2：已有标定 + 这次新解的那一层，另一层原样保留）
    vision::CalibTable    m_tableBase;     // 20261111 ZJH P2：打开向导时工位已有的标定（读不出 / 没有 = 空表）；求解从它出发，只换自己那一层
    CalibWizardOutcome    m_outcome;       // 20261031 ZJH 最近一次求解的结果与摘要
    bool                  m_bSolved = false;  // 20261031 ZJH 算成了没有：没算成不让往下走、不让保存

    QStackedWidget* m_pSteps = nullptr;       // 20261031 ZJH 五步页的叠放
    QLabel*         m_pStepTitle = nullptr;   // 20261031 ZJH 顶部「第 n 步」标题
    QLabel*         m_pHint = nullptr;        // 20261031 ZJH 底部提示行（报错与操作提示）
    QPushButton*    m_pPrev = nullptr;        // 20261031 ZJH 上一步按钮
    QPushButton*    m_pNext = nullptr;        // 20261031 ZJH 下一步按钮（最后一步变成「保存并应用」）
    HalconView*     m_pView = nullptr;        // 20261031 ZJH 右侧图像视图，点选像素用
    // ① 模式
    QRadioButton *m_pRadScale = nullptr, *m_pRadNPoint = nullptr, *m_pRadPlate = nullptr;
    // 20261111 ZJH P2：已有标定的两层说明 + 「这次替换哪层、保留哪层」+ 单独清除某一层的按钮
    QLabel*      m_pLayerInfo = nullptr;    // 20261111 ZJH 已有的层与这次的处置（随所选模式刷新）
    QPushButton* m_pClearIntr = nullptr;    // 20261111 ZJH 「清除内参层…」（没有内参层灰着）
    QPushButton* m_pClearMap = nullptr;     // 20261111 ZJH 「清除映射层…」（没有映射层灰着）
    QPushButton* m_pCopyFrom = nullptr;     // 20261111 ZJH P4：「从其它相机复制标定…」（没有可复制的相机藏起）
    QString      m_strCamera;               // 20261111 ZJH P4：这次标的相机名（空 = 单相机工位 / 没指定）
    QString      m_strSaveRel;              // 20261111 ZJH P4：存到哪个文件（空 = <工位>.calib.json）
    QVector<CopySource> m_vecCopySources;   // 20261111 ZJH P4：可复制的相机
    QString      m_strCopiedFrom;           // 20261111 ZJH P4：这次复制自哪台相机（空 = 没复制）
    QString      m_strExistingErr;          // 20261111 ZJH 评审 I3：已有标定文件读不出的原因
    QLabel*      m_pUndistHintLen = nullptr;   // 20261111 ZJH 裁定 2：有内参层时，像素长度框旁的「按去畸变像素理解」
    QLabel*      m_pUndistHintEq = nullptr;    // 20261111 ZJH 裁定 2：同上，像素当量框旁
    bool         m_bSettingPixelLen = false;   // 20261111 ZJH 评审 m5：程序在填像素长度框（点两点）时不清点选回显
    // 20261107 ZJH 原「编码棋盘格」卡（m_pRadCoded）并进「标定板」卡：板型下拉里选 DM 码棋盘格
    // ② 输入
    QStackedWidget* m_pInputStack = nullptr;
    // 20261111 ZJH P1：比例的两种输入方式（量已知长度 / 直接填像素当量 X、Y 分开）
    QFormLayout*    m_pScaleForm = nullptr;     // 20261111 ZJH 比例页的表单（按输入方式藏 / 露行）
    QComboBox*      m_pScaleMethod = nullptr;   // 20261111 ZJH 输入方式下拉（项数据 0 = 量已知长度、1 = 直接填）
    QDoubleSpinBox* m_pPixelEqX = nullptr;      // 20261111 ZJH 直接填：X 方向（横向，沿列）mm/px
    QDoubleSpinBox* m_pPixelEqY = nullptr;      // 20261111 ZJH 直接填：Y 方向（纵向，沿行）mm/px
    QCheckBox*      m_pPixelEqSame = nullptr;   // 20261111 ZJH 直接填：X、Y 相同（只填 X，Y 跟着）
    QLabel*         m_pPixelEqHint = nullptr;   // 20261111 ZJH 直接填：换成 µm/px 的回显
    QDoubleSpinBox* m_pKnownMm = nullptr;  // 20261031 ZJH 比例：已知长度（mm）
    QDoubleSpinBox* m_pPixelLen = nullptr;  // 20261031 ZJH 比例：像素长度，可手填或点两点得出
    QLabel*         m_pScalePts = nullptr;  // 20261031 ZJH 比例：点的两点坐标与长度回显
    QTableWidget*   m_pPoints = nullptr;    // 20261031 ZJH 九点：像素与世界坐标的点对表
    QCheckBox*      m_pProjective = nullptr;  // 20261031 ZJH 九点：投影模式勾选
    QLineEdit*      m_pImageDir = nullptr;    // 20261031 ZJH 板：图集目录（只读，经「选目录」填）
    QLabel*         m_pImageCount = nullptr;  // 20261031 ZJH 板：目录里扫到几张图
    // 20261031 ZJH 标定板：板描述文件（20261108 ZJH T3 改成下拉：内置 22 个 + 「其它文件…」，项数据 = 写法 ${APPDIR}/calib/<名> 或绝对路径）
    QComboBox*      m_pDescr = nullptr;
    int             m_nDescrIndex = 0;        // 20261108 ZJH T3：上一次选中的板（选「其它文件…」又取消时退回它）
    QComboBox*      m_pCamType = nullptr;     // 20261031 ZJH 板：镜头型号
    QDoubleSpinBox* m_pFocus = nullptr;       // 20261031 ZJH 板：焦距（投影型号用）
    QDoubleSpinBox* m_pMagnification = nullptr;  // 20261031 ZJH 板：放大倍率（远心型号用）
    QDoubleSpinBox* m_pPixelUm = nullptr;        // 20261031 ZJH 板：像元尺寸（µm）
    QSpinBox*       m_pRefPose = nullptr;        // 20261031 ZJH 板：第几张当工件平面（从 1 数）
    QDoubleSpinBox* m_pOriginDx = nullptr;       // 20261031 ZJH 板：世界原点相对板原点 X（mm）
    QDoubleSpinBox* m_pOriginDy = nullptr;       // 20261031 ZJH 板：世界原点相对板原点 Y（mm）
    // 20260929 ZJH 标定板 / 编码棋盘格共用的那张表单：按模式藏「板描述文件」或「格距」那一行
    QFormLayout*    m_pBoardForm = nullptr;
    QComboBox*      m_pBoardType = nullptr;     // 20261107 ZJH 第一行「板型」下拉（项数据 = CalibBoardChoice）
    QLayout*        m_pDescrRow = nullptr;      // 板描述文件那一行（只 HALCON 标准板用）
    QSpinBox*       m_pCols = nullptr;          // 20261107 ZJH 列数（棋盘格 = 每行方格数，圆点 = 每行圆数；AlignSim「列数」）
    QSpinBox*       m_pRows = nullptr;          // 20261107 ZJH 行数（AlignSim「行数」）
    QDoubleSpinBox* m_pCellPitch = nullptr;     // 格距（DM 码棋盘格、棋盘格）/ 圆心距（圆点板）
    QDoubleSpinBox* m_pCircleRatio = nullptr;   // 20261107 ZJH 直径比（圆点板，只作检测参考）
    QCheckBox*      m_pInvert = nullptr;        // 20261107 ZJH 反色（白点黑底 / 左上角是白格）
    QLabel*         m_pBoardNote = nullptr;     // 20261107 ZJH 方向规则说明（原点怎么定）
    QDoubleSpinBox* m_pPlateThick = nullptr;    // 板厚（两种板都用，测量面高度补偿）
    QDoubleSpinBox* m_pPartHeight = nullptr;    // 工件被测面高度（同上）
    // 20261107 ZJH 从相机采板图
    CalibGrabHooks      m_grabHooks;              // 20261107 ZJH 宿主交来的候选相机与取帧函数（没交 = 采图那一行藏起）
    QLayout*            m_pGrabRow = nullptr;     // 20261107 ZJH 表单里「从相机采」那一行（按有没有钩子藏）
    QComboBox*          m_pGrabCamera = nullptr;  // 20261107 ZJH 从哪台相机采（一台时藏起）
    QPushButton*        m_pGrab = nullptr;        // 20261107 ZJH 「从相机采一张」
    bool                m_bGrabbing = false;      // 20261107 ZJH 在等宿主回帧（按钮灰着，免得叠两次预览）
    QString             m_strLastLineFrame;       // 20261107 ZJH 上一次收下的产线最近一帧（相机|帧号|时刻）：同一帧不收两次
    QVector<BoardShot>  m_vecShots;               // 20261107 ZJH 板图列表（采来的与选目录来的合在一起，求解按这个顺序）
    int                 m_nShownShot = -1;        // 20261107 ZJH 右侧正显示第几张（-1 = 显示的是工位底图）
    QWidget*            m_pShotStrip = nullptr;   // 20261107 ZJH 右侧图下面的缩略图条
    QListWidget*        m_pShotList = nullptr;    // 20261107 ZJH 缩略图列表（每张标「找到 / 没找到 / 未检」）
    QPushButton*        m_pShotDelete = nullptr;  // 20261107 ZJH 删所选
    // ③ 计算 / ④ 校验 / ⑤ 保存
    QPlainTextEdit* m_pSolveText = nullptr;
    QPlainTextEdit* m_pVerifyText = nullptr;    // 20261031 ZJH 校验结果逐条追加的文本区
    QDoubleSpinBox* m_pNominalMm = nullptr;     // 20261031 ZJH 实物校验的标称长度（mm）
    QLabel*         m_pCheckPts = nullptr;      // 20261031 ZJH 实物校验点的两点回显
    QLabel*         m_pSaveText = nullptr;      // 20261031 ZJH 保存页的说明文字
    // 点选状态
    int    m_nPickTarget = 0;   // 0 = 不在点选；1 = 比例 A/B；2 = 九点表选中行；3 = 实物校验 A/B
    int    m_nPickIndex = 0;    // 比例/实物校验：下一次点的是 A(0) 还是 B(1)
    double m_dPick[2][2] = {{0, 0}, {0, 0}};  // 20261031 ZJH 点选的两点像素坐标（行、列），第一维 0 为起点、1 为终点
};

}
