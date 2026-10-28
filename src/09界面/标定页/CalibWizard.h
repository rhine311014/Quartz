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

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QCheckBox;
class QPlainTextEdit;

class QPixmap;   // 20261028 ZJH P3-z：calibModeSketch 的返回类型

namespace quartz::ui {

class HalconView;
struct ThemeTokens;   // 20261028 ZJH P3-z：calibModeSketch 的形参

// 20261028 ZJH P3-z（设计 §2，审核 V15）：「选模式」页每种模式的示意图（逻辑 160×90），按 dDpr 建物理像素位图并记下缩放比——高分屏不糊。
// 纯绘制函数（只读令牌），用例直接调
QPixmap calibModeSketch(CalibWizardMode mode, const ThemeTokens& t, qreal dDpr);

class CalibWizard : public QDialog {
    Q_OBJECT
public:
    // 20260915 ZJH pFrame：在图上点点用的底图（工位当前那一帧，可空 = 只能手填）；strExisting：方案里已有的标定文件（可空）
    CalibWizard(const QString& strStation, const abi::FramePtr& pFrame, const QString& strExistingCalib, QWidget* pParent = nullptr);
    QString savedRelativePath() const { return m_strSavedPath; }   // accept() 之后：写进方案的相对路径

protected:
    void showEvent(QShowEvent* pEvent) override;

private:
    QWidget* buildModePage();
    QWidget* buildInputPage();
    QWidget* buildSolvePage();
    QWidget* buildVerifyPage();
    QWidget* buildSavePage();
    void     goTo(int nStep);
    bool     collectInput(QString* pErr);
    void     onPixelClicked(double dRow, double dCol);
    void     runSolve();
    void     runHoldout();
    void     runLengthCheck();
    void     doSave();
    CalibWizardMode mode() const;

    QString         m_strStation;
    abi::FramePtr   m_pFrame;
    QString         m_strExisting;
    QString         m_strSavedPath;
    CalibWizardInput      m_input;
    vision::CalibTable    m_table;
    CalibWizardOutcome    m_outcome;
    bool                  m_bSolved = false;

    QStackedWidget* m_pSteps = nullptr;
    QLabel*         m_pStepTitle = nullptr;
    QLabel*         m_pHint = nullptr;
    QPushButton*    m_pPrev = nullptr;
    QPushButton*    m_pNext = nullptr;
    HalconView*     m_pView = nullptr;
    // ① 模式
    QRadioButton *m_pRadScale = nullptr, *m_pRadNPoint = nullptr, *m_pRadPlate = nullptr;
    QRadioButton *m_pRadCoded = nullptr;   // 20260929 ZJH 编码棋盘格（与标定板共用输入页）
    // ② 输入
    QStackedWidget* m_pInputStack = nullptr;
    QDoubleSpinBox* m_pKnownMm = nullptr;
    QDoubleSpinBox* m_pPixelLen = nullptr;
    QLabel*         m_pScalePts = nullptr;
    QTableWidget*   m_pPoints = nullptr;
    QCheckBox*      m_pProjective = nullptr;
    QLineEdit*      m_pImageDir = nullptr;
    QLabel*         m_pImageCount = nullptr;
    QLineEdit*      m_pDescr = nullptr;
    QComboBox*      m_pCamType = nullptr;
    QDoubleSpinBox* m_pFocus = nullptr;
    QDoubleSpinBox* m_pMagnification = nullptr;
    QDoubleSpinBox* m_pPixelUm = nullptr;
    QSpinBox*       m_pRefPose = nullptr;
    QDoubleSpinBox* m_pOriginDx = nullptr;
    QDoubleSpinBox* m_pOriginDy = nullptr;
    // 20260929 ZJH 标定板 / 编码棋盘格共用的那张表单：按模式藏「板描述文件」或「格距」那一行
    QFormLayout*    m_pBoardForm = nullptr;
    QLayout*        m_pDescrRow = nullptr;      // 板描述文件那一行（只标定板用）
    QDoubleSpinBox* m_pCellPitch = nullptr;     // 格距（只编码棋盘格用）
    QDoubleSpinBox* m_pPlateThick = nullptr;    // 板厚（两种板都用，测量面高度补偿）
    QDoubleSpinBox* m_pPartHeight = nullptr;    // 工件被测面高度（同上）
    // ③ 计算 / ④ 校验 / ⑤ 保存
    QPlainTextEdit* m_pSolveText = nullptr;
    QPlainTextEdit* m_pVerifyText = nullptr;
    QDoubleSpinBox* m_pNominalMm = nullptr;
    QLabel*         m_pCheckPts = nullptr;
    QLabel*         m_pSaveText = nullptr;
    // 点选状态
    int    m_nPickTarget = 0;   // 0 = 不在点选；1 = 比例 A/B；2 = 九点表选中行；3 = 实物校验 A/B
    int    m_nPickIndex = 0;    // 比例/实物校验：下一次点的是 A(0) 还是 B(1)
    double m_dPick[2][2] = {{0, 0}, {0, 0}};
};

}
