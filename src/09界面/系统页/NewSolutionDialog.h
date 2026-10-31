#pragma once
// ============================================================================
// 20261024 ZJH P2-a2 「新建方案」框（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2、§2 P2a-8；原型 v13 projectDialog）。
// 第 2 级窗口（从主窗口开，框里不再弹任何窗口：拒绝原因写在框里的红字上，改了再点「新建」）。
// 填：方案名、第一个配方名、工位表（加减行；每行 检测 / 对位、名字；检测填相机——20261026 ZJH P2-c4：多台用顿号隔开、每台一个图像源；
// 对位填拍照位置数（2–16 的偶数），相机按点自动分空闲的，建好后在拍照位置表里逐行改）。
// 「新建」= buildNewSolution 搭（拒了写红字）+ 交给开框的人落盘（fnCreate：再核权限与产线、写两份文件；拒了同样写红字），落了盘才关框；
// 切过去由开框的人做（recipePath()）。回车不等于「新建」（新建会停线切方案，误按代价大）
// ============================================================================
#include <QDialog>
#include <QJsonObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class QComboBox;  // 20261031 ZJH 前置声明：下拉框
class QLabel;     // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QScrollArea;  // 20261031 ZJH 前置声明：滚动区
class QSpinBox;     // 20261031 ZJH 前置声明：整数调整框
class QVBoxLayout;  // 20261031 ZJH 前置声明：竖排布局

namespace quartz::vision {
class Solution;     // 20261031 ZJH 前置声明：内核的方案，交给落盘回调时只用引用
}

namespace quartz::ui {

// 20261031 ZJH 「新建方案」框：填方案名、第一个配方名和工位表，搭好交给开框的人落盘，落了盘才关框
class NewSolutionDialog : public QDialog {
    Q_OBJECT
public:
    // 20261024 ZJH 评审 A-5：落盘交给开框的人（RunWindow 在这里再核权限与产线闸——框开着时可能已经闲置登出；P2-b 撤销也要在它那一侧记）。
    // 交回真 = 两份文件已落盘，*pRecipePath 是第一个配方；假 = *pErr 写原因（框里显示成红字、框不关）
    using CreateFn = std::function<bool(const vision::Solution& sol, const QString& strRecipe, QString* pRecipePath, QString* pErr)>;

    // 20261024 ZJH oCameraCatalog = 相机目录（当前方案的 cameras 段：检测行的下拉、对位行分相机都从这里挑；目录里没有的名字落成模拟相机）；
    // strRecipeDir = 配方目录（缺省名字避开已有的方案 / 配方）；fnCreate 空 = 直接 writeNewSolution 到 strRecipeDir（用例用）
    NewSolutionDialog(const QJsonObject& oCameraCatalog, const QString& strRecipeDir, CreateFn fnCreate = CreateFn(), QWidget* pParent = nullptr);

    QString recipePath() const { return m_strRecipePath; }   // 20261024 ZJH 建成后第一个配方文件的路径（没建成为空）
    void setLineRunning(bool bRunning);                        // 20261024 ZJH 产线在跑：框里提醒一句「新建后会停线切过去」

    // 20261024 ZJH 用例入口（界面场景 newsol 直接摆弄控件）
    QLineEdit*   solutionEdit() const { return m_pSolution; }
    QLineEdit*   recipeEdit() const { return m_pRecipe; }  // 20261031 ZJH 第一个配方名输入框
    QPushButton* addRowButton() const { return m_pAddRow; }  // 20261031 ZJH 「再加一个工位」按钮
    QPushButton* cancelButton() const { return m_pCancel; }  // 20261031 ZJH 「取消」按钮
    QPushButton* createButton() const { return m_pCreate; }  // 20261031 ZJH 「新建」按钮
    QLabel*      errorLabel() const { return m_pError; }     // 20261031 ZJH 拒绝原因的红字标签
    QLabel*      runningLabel() const { return m_pRunning; }  // 20261031 ZJH 产线在跑的提醒标签
    int          rowCount() const { return static_cast<int>(m_vecRows.size()); }  // 20261031 ZJH 工位表当前有几行
    QComboBox*   rowKind(int nRow) const;        // 20261024 ZJH 第 nRow 行（0 起）的类型下拉（0 检测 / 1 对位）
    QLineEdit*   rowName(int nRow) const;        // 20261024 ZJH 名字
    QComboBox*   rowCamera(int nRow) const;      // 20261024 ZJH 检测行的相机（可输入新名字）
    QSpinBox*    rowPositions(int nRow) const;   // 20261024 ZJH 对位行的拍照位置数
    QLabel*      rowAlignCameras(int nRow) const;   // 20261024 ZJH 对位行「相机按点分：……」那一句
    QPushButton* rowRemove(int nRow) const;      // 20261024 ZJH 去掉这一行

private:
    // 20261024 ZJH 工位表的一行（控件都挂在 pRow 上）
    struct Row {
        QWidget*     pRow = nullptr;         // 20261024 ZJH 整行
        QComboBox*   pKind = nullptr;        // 20261024 ZJH 检测 / 对位
        QLineEdit*   pName = nullptr;        // 20261024 ZJH 工位名
        QComboBox*   pCamera = nullptr;      // 20261024 ZJH 检测：相机
        QSpinBox*    pPositions = nullptr;   // 20261024 ZJH 对位：拍照位置数
        QLabel*      pAlignCams = nullptr;   // 20261024 ZJH 对位：按点分到的相机
        QPushButton* pRemove = nullptr;      // 20261024 ZJH 去掉
        QString      strAutoName;            // 20261024 ZJH 给的缺省名（用户没改过时，换类型跟着换成新类型的缺省名）
    };

    void addRow();                           // 20261024 ZJH 加一行（缺省检测、名字与相机取空着的）
    void removeRow(QWidget* pRowWidget);     // 20261024 ZJH 去掉 pRowWidget 那一行（至少留一行）
    void onKindChanged(QWidget* pRowWidget);  // 20261024 ZJH 换类型：切相机 / 拍照位置格，缺省名跟着换
    void syncRows();                         // 20261024 ZJH 各行按类型显隐、对位行重分相机、「去掉」只剩一行时禁用、Tab 顺序
    QStringList rowNames(const QWidget* pExcept) const;   // 20261024 ZJH 别的行的名字（缺省名避开）
    QStringList inspectionCameras() const;                // 20261024 ZJH 检测行占的相机（对位行避开）
    QStringList alignCamerasOf(int nRow) const;           // 20261024 ZJH 第 nRow 个对位行按点分到的相机（避开检测行与前面的对位行）
    void onCreate();                         // 20261024 ZJH 「新建」：搭 + 落盘，成了关框、不成写红字

    QJsonObject  m_oCameraCatalog;           // 20261024 ZJH 相机目录
    QStringList  m_lstKnownCameras;          // 20261024 ZJH 目录里的相机名（按名字排）
    QString      m_strRecipeDir;             // 20261024 ZJH 配方目录
    CreateFn     m_fnCreate;                 // 20261024 ZJH 落盘（开框的人给；空 = 直接写到配方目录）
    QString      m_strRecipePath;            // 20261024 ZJH 建成的第一个配方文件
    QLineEdit*   m_pSolution = nullptr;      // 20261024 ZJH 方案名
    QLineEdit*   m_pRecipe = nullptr;        // 20261024 ZJH 第一个配方名
    QScrollArea* m_pScroll = nullptr;        // 20261024 ZJH 工位表的滚动区（加行后滚到新行）
    QPointer<QWidget> m_pScrollTarget;       // 20261024 ZJH 刚加的那一行（滚动范围变了就滚到它；行删了自动变空）
    QVBoxLayout* m_pRowsLay = nullptr;       // 20261024 ZJH 工位表各行
    QPushButton* m_pAddRow = nullptr;        // 20261024 ZJH 「＋ 再加一个工位」
    QLabel*      m_pRowsTitle = nullptr;     // 20261024 ZJH 「工位（N 个……）」
    QLabel*      m_pRunning = nullptr;       // 20261024 ZJH 产线在跑的提醒
    QLabel*      m_pError = nullptr;         // 20261024 ZJH 拒绝原因（红字）
    QPushButton* m_pCancel = nullptr;        // 20261024 ZJH 「取消」
    QPushButton* m_pCreate = nullptr;        // 20261024 ZJH 「新建」
    QVector<Row> m_vecRows;                  // 20261024 ZJH 工位表（界面顺序）
};

}  // namespace quartz::ui
