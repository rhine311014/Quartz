#pragma once
// 20260915 ZJH M5-T2（标定页向导 O-10，学基恩士"标定是向导里的一步，不是要填内参的对话框"）：五步——
//   ① 选模式（比例 / 九点 / 标定板 / 编码棋盘格〔20260929 加〕，各配一张示意图与一句话）
//   ② 输入（比例：已知长度 + 在图上点两点；九点：像素↔世界点对表，像素可在图上点；标定板：图集目录 + 板描述 + 镜头几个数）
//   ③ 计算（CalibSolver，报比例/残差/质量结论）
//   ④ 校验（标定板：留出法；所有模式：实物校验——在图上点一段已知长度看偏差）
//   ⑤ 保存（<工位>.calib.json 相对 recipes/，宿主再把路径写进方案并重装工位）
// 非界面部分在 CalibWizardLogic（有用例）。像素点选走 HalconView 的 pixelClicked（本轮加的信号）
#include "CalibWizardLogic.h"
#include "Frame.h"

#include <QDialog>
#include <QString>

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

class QPixmap;   // 20261028 ZJH P3-z：calibModeSketch 的返回类型

namespace quartz::ui {

class HalconView;     // 20261031 ZJH 右侧点选像素用的图像视图（前置声明）
struct ThemeTokens;   // 20261028 ZJH P3-z：calibModeSketch 的形参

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

protected:
    void showEvent(QShowEvent* pEvent) override;                   // 20261031 ZJH 首次显示之后才能给图像视图设静态底图

private:
    QWidget* buildModePage();  // 20261031 ZJH 建第 ① 步：选模式页（每种模式一张示意卡）
    QWidget* buildInputPage();  // 20261031 ZJH 建第 ② 步：输入页（两种板共用一张）
    QWidget* buildSolvePage();  // 20261031 ZJH 建第 ③ 步：开始计算按钮与结果文本
    QWidget* buildVerifyPage();  // 20261031 ZJH 建第 ④ 步：留出法与实物校验
    QWidget* buildSavePage();    // 20261031 ZJH 建第 ⑤ 步：保存说明
    void     goTo(int nStep);    // 20261031 ZJH 切到第 nStep 步（0 起），刷新标题、按钮与提示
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
    QString         m_strSavedPath;        // 20261031 ZJH 保存成功后的相对路径，宿主读去写进方案
    CalibWizardInput      m_input;         // 20261031 ZJH 各输入页收集来的输入
    vision::CalibTable    m_table;         // 20261031 ZJH 求解出的标定表，保存时写盘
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
    QRadioButton *m_pRadCoded = nullptr;   // 20260929 ZJH 编码棋盘格（与标定板共用输入页）
    // ② 输入
    QStackedWidget* m_pInputStack = nullptr;
    QDoubleSpinBox* m_pKnownMm = nullptr;  // 20261031 ZJH 比例：已知长度（mm）
    QDoubleSpinBox* m_pPixelLen = nullptr;  // 20261031 ZJH 比例：像素长度，可手填或点两点得出
    QLabel*         m_pScalePts = nullptr;  // 20261031 ZJH 比例：点的两点坐标与长度回显
    QTableWidget*   m_pPoints = nullptr;    // 20261031 ZJH 九点：像素与世界坐标的点对表
    QCheckBox*      m_pProjective = nullptr;  // 20261031 ZJH 九点：投影模式勾选
    QLineEdit*      m_pImageDir = nullptr;    // 20261031 ZJH 板：图集目录（只读，经「选目录」填）
    QLabel*         m_pImageCount = nullptr;  // 20261031 ZJH 板：目录里扫到几张图
    QLineEdit*      m_pDescr = nullptr;       // 20261031 ZJH 标定板：板描述文件路径
    QComboBox*      m_pCamType = nullptr;     // 20261031 ZJH 板：镜头型号
    QDoubleSpinBox* m_pFocus = nullptr;       // 20261031 ZJH 板：焦距（投影型号用）
    QDoubleSpinBox* m_pMagnification = nullptr;  // 20261031 ZJH 板：放大倍率（远心型号用）
    QDoubleSpinBox* m_pPixelUm = nullptr;        // 20261031 ZJH 板：像元尺寸（µm）
    QSpinBox*       m_pRefPose = nullptr;        // 20261031 ZJH 板：第几张当工件平面（从 1 数）
    QDoubleSpinBox* m_pOriginDx = nullptr;       // 20261031 ZJH 板：世界原点相对板原点 X（mm）
    QDoubleSpinBox* m_pOriginDy = nullptr;       // 20261031 ZJH 板：世界原点相对板原点 Y（mm）
    // 20260929 ZJH 标定板 / 编码棋盘格共用的那张表单：按模式藏「板描述文件」或「格距」那一行
    QFormLayout*    m_pBoardForm = nullptr;
    QLayout*        m_pDescrRow = nullptr;      // 板描述文件那一行（只标定板用）
    QDoubleSpinBox* m_pCellPitch = nullptr;     // 格距（只编码棋盘格用）
    QDoubleSpinBox* m_pPlateThick = nullptr;    // 板厚（两种板都用，测量面高度补偿）
    QDoubleSpinBox* m_pPartHeight = nullptr;    // 工件被测面高度（同上）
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
