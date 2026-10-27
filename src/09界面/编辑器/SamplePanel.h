#pragma once
// 20261027 ZJH A3-a3b（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-4 / A3-5）：工作区说明栏「样本」页——
// 选中 AI 工具（DL 分类 / 异常 / 分割）才露：模型一行（没有 = 红字）、样本计数与门槛一句、「当前图加为 OK / NG」「从生产里挑 OK / NG」、「打开样本文件夹」。
// 只摆字与按钮、发信号；做事（存图、挑图、撤销）在编辑器控制器里
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace quartz::ui {

// 20261027 ZJH 「从生产里挑」一次几张（同原型；按钮字与控制器取数同一处，评审次要项：原来两处各写一份）
inline constexpr int kSamplePickOk = 20;   // 挑 OK
inline constexpr int kSamplePickNg = 5;    // 挑 NG

// 20261027 ZJH 这一页此刻该显示什么（控制器算好交过来）
struct SamplePanelState {
    QString strTitle;                 // 「分类 · 样本」
    QString strModel;                 // 「模型：cls_v3」/「本配方还没有模型（采样 → 送去训练 → 部署）」
    bool    bModelMissing = false;    // 没有模型：红字
    QString strCounts;                // 「样本（存在配方「φ8」里）：OK 12 · NG 3」
    QString strGate;                  // 门槛一句
    bool    bGateReady = false;       // 够了：绿字
    bool    bCanAddCurrent = false;   // 「当前图加为 OK / NG」能不能按
    QString strAddWhy;                // 灰的原因（悬停）
    bool    bCanPick = false;         // 「从生产里挑」能不能按
    QString strPickWhy;               // 灰的原因（悬停）
    int     nPickOk = kSamplePickOk;  // 挑 OK 一次几张
    int     nPickNg = kSamplePickNg;  // 挑 NG 一次几张
    bool    bPicking = false;         // 20261027 ZJH A3 评审 I6：正在挑（露「停止挑图」）
    bool    bHasDir = false;          // 「打开样本文件夹」能不能按（目录已经建过）
    QString strMessage;               // 最近一次动作的结果
    // ---- 20261027 ZJH A4-a4c 训练（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）----
    bool    bAnomaly = true;          // 异常检测：「送去训练」；分类 / 分割：「送去标注」（类别 / 掩模在姊妹项目里标，裁定 A4-2）
    int     nWhere = 1;               // 训练在哪：0 = 本机（只在停线时）、1 = 训练机（共享目录，推荐）
    bool    bCanSend = false;         // 「送去训练 / 送去标注」能不能按
    QString strSendWhy;               // 灰的原因
    QString strTrain;                 // 在途 / 最近一单的一句（进度、训好了的评估、失败原因）
    bool    bTrainBad = false;        // 那一句是坏消息（红字）
    bool    bCanDeploy = false;       // 「部署到本配方」
    bool    bCanAbandon = false;      // 「放弃」（在途或训好了待部署）
    bool    bCanRollback = false;     // 「退回上一版」（有上一版）
    QString strRollback;              // 「退回 cls_v2」
    bool    bCanImport = false;       // 「导入交付包…」
    QString strImportWhy;             // 灰的原因
    QString strSisterExe;             // 训练设置：姊妹项目 exe（空 = 没配）
    QString strSharedRoot;            // 训练设置：训练机共享目录（空 = 没配）
    bool    bCanSettings = false;     // 20261027 ZJH 评审 I2：训练设置能不能改（调机态 + 系统设置权限 + 没单在训）
    QString strSettingsWhy;           // 灰的原因
};

class SamplePanel : public QWidget {
    Q_OBJECT
public:
    explicit SamplePanel(QWidget* pParent = nullptr);
    void setState(const SamplePanelState& s);
    const SamplePanelState& state() const { return m_state; }
    // ---- 20261027 ZJH 用例口子（与点按钮同一条路；灰着 = 假）----
    bool pressAddCurrent(bool bOk);
    bool pressPick(bool bOk);
    bool pressCancel();   // 20261027 ZJH 「停止挑图」（没在挑 = 假）
    // ---- 20261027 ZJH A4 用例口子（与点按钮同一条路；灰着 = 假）----
    bool pressSend();
    bool pressDeploy();
    bool pressAbandon();
    bool pressRollback();
    bool pressImport();
    void chooseWhere(int nWhere);   // 20261027 ZJH 选「训练在哪」（同用户选下拉）

signals:
    void addCurrentRequested(bool bOk);   // 20261027 ZJH 点了「当前图加为 OK / NG」
    void pickRequested(bool bOk);         // 20261027 ZJH 点了「从生产里挑 OK / NG」
    void openFolderRequested();           // 20261027 ZJH 点了「打开样本文件夹」
    void cancelRequested();               // 20261027 ZJH A3 评审 I6：点了「停止挑图」（当前这张跑完就停，已存的照收）
    // ---- 20261027 ZJH A4 ----
    void whereChanged(int nWhere);        // 20261027 ZJH 「训练在哪」改了（0 本机 / 1 训练机）
    void sendRequested();                 // 20261027 ZJH 点了「送去训练 / 送去标注」
    void deployRequested();               // 20261027 ZJH 点了「部署到本配方」
    void abandonRequested();              // 20261027 ZJH 点了「放弃」
    void rollbackRequested();             // 20261027 ZJH 点了「退回上一版」
    void importRequested();               // 20261027 ZJH 点了「导入交付包…」
    void sisterExeRequested();            // 20261027 ZJH 点了「姊妹项目…」（选 exe）
    void sharedRootRequested();           // 20261027 ZJH 点了「共享目录…」（选训练机共享目录）

private:
    SamplePanelState m_state;
    QLabel*      m_pTitle = nullptr;
    QLabel*      m_pModel = nullptr;
    QLabel*      m_pCounts = nullptr;
    QLabel*      m_pGate = nullptr;
    QPushButton* m_pAddOk = nullptr;
    QPushButton* m_pAddNg = nullptr;
    QPushButton* m_pPickOk = nullptr;
    QPushButton* m_pPickNg = nullptr;
    QPushButton* m_pOpen = nullptr;
    QPushButton* m_pCancel = nullptr;   // 20261027 ZJH 「停止挑图」（挑的时候才露）
    // ---- 20261027 ZJH A4 训练段 ----
    QLabel*      m_pTrainTitle = nullptr;   // 「训练」小标题
    QComboBox*   m_pWhere = nullptr;        // 训练在哪
    QPushButton* m_pSend = nullptr;         // 送去训练 / 送去标注
    QLabel*      m_pTrain = nullptr;        // 进度 / 评估一句
    QPushButton* m_pDeploy = nullptr;       // 部署到本配方
    QPushButton* m_pAbandon = nullptr;      // 放弃
    QPushButton* m_pRollback = nullptr;     // 退回上一版
    QPushButton* m_pImport = nullptr;       // 导入交付包…
    QPushButton* m_pExe = nullptr;          // 训练设置：姊妹项目…
    QPushButton* m_pShare = nullptr;        // 训练设置：共享目录…
    bool         m_bSyncing = false;        // 正在按状态摆下拉（不发 whereChanged）
    QLabel*      m_pMessage = nullptr;
};

}   // namespace quartz::ui
