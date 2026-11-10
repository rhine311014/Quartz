#pragma once
// ============================================================================
// 20261024 ZJH P2-a2 「新建方案」框（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2、§2 P2a-8；原型 v13 projectDialog）。
// 第 2 级窗口（从主窗口开，框里不再弹任何窗口：拒绝原因写在框里的红字上，改了再点「新建」）。
// 填：方案名、第一个配方名、工位表（加减行；每行 检测 / 对位、名字；检测填相机——20261026 ZJH P2-c4：多台用顿号隔开、每台一个图像源；
// 对位填拍照位置数（2–16 的偶数），相机按点自动分空闲的，建好后在拍照位置表里逐行改）。
// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 14）：检测行的相机改成
// 「小签 +「＋ 加相机 ▾」」——每台一个小签（带 × 去掉），下拉列相机目录里的相机与「空着（之后再接）」，也能直接打新名字回车；台数 = 小签个数（1–8，替代原来的台数框）。
// 「新建」= buildNewSolution 搭（拒了写红字）+ 交给开框的人落盘（fnCreate：再核权限与产线、写两份文件；拒了同样写红字），落了盘才关框；
// 切过去由开框的人做（recipePath()）。回车不等于「新建」（新建会停线切方案，误按代价大）
// 20261102 ZJH P4-2：例外一处——「图像来源」选图片文件夹 / 单张图片时当场弹系统的选目录 / 选文件框（用户 11-01 要的「当场选路径」）
// ============================================================================
#include <QDialog>
#include <QJsonObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class QComboBox;  // 20261031 ZJH 前置声明：下拉框
class QFrame;     // 20261104 ZJH 前置声明：相机小签
class QLabel;     // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QScrollArea;  // 20261031 ZJH 前置声明：滚动区
class QSpinBox;     // 20261031 ZJH 前置声明：整数调整框
class QToolButton;  // 20261104 ZJH 前置声明：小签上的 ×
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
    // 20261104 ZJH P4：原来的 rowCamera（可输入的相机格）与 rowCameraCount（台数框）随相机小签撤掉——台数由小签个数定，打新名字在「＋ 加相机 ▾」里
    // 20261107 ZJH S1：对位行的「拍照位置数」换成对位方式 + Mark 数 + 相机台数（rowPositions 撤了）
    QComboBox*   rowAlignMode(int nRow) const;   // 20261107 ZJH 对位行的对位方式（数据 = ref / fixture / other）
    QSpinBox*    rowMarks(int nRow) const;       // 20261107 ZJH 对位行的 Mark 数（1–这种方式的上限）
    QSpinBox*    rowAlignCameraCount(int nRow) const;   // 20261107 ZJH 对位行的相机台数（1–Mark 数；没改过时跟着 Mark 数）
    QLabel*      rowAlignCameras(int nRow) const;   // 20261024 ZJH 对位行「相机：……」那一句（20261107 ZJH S1 Mark 按相机轮流分）
    QPushButton* rowRemove(int nRow) const;      // 20261024 ZJH 去掉这一行
    QComboBox*   rowAddCamera(int nRow) const;             // 20261104 ZJH P4：检测行的「＋ 加相机 ▾」（列相机目录与「空着（之后再接）」，可直接打新名字回车）
    int          rowChipCount(int nRow) const;             // 20261104 ZJH P4：这一行几个相机小签（= 检测工位几台相机）
    QStringList  rowChipCameras(int nRow) const;           // 20261104 ZJH P4：各小签此刻代表的相机名（「空着」的给出起好的新名字）——检测行「新建」时就交这几台
    QString      rowChipText(int nRow, int nChip) const;   // 20261104 ZJH P4：第 nChip 个小签（0 起）上的字；越界交空
    QToolButton* rowChipRemove(int nRow, int nChip) const; // 20261104 ZJH P4：第 nChip 个小签的 ×；越界交空指针
    // 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条「相机缺省 Sim1 没说是什么、没有先用图片文件夹调的选项」）：
    // 「图像来源」三选一（0 相机 / 1 图片文件夹 / 2 单张图片），选文件夹或图片当场弹选择框；建好的检测工位图像源带上 source 与 imageFile
    QComboBox*   sourceCombo() const { return m_pSource; }          // 20261102 ZJH 用例：「图像来源」下拉
    QLabel*      sourcePathLabel() const { return m_pSourcePath; }  // 20261102 ZJH 用例：选好的路径（相机来源时藏着）
    QPushButton* sourcePickButton() const { return m_pSourcePick; } // 20261102 ZJH 用例：「选…」（重选文件夹 / 图片）
    // 20261102 ZJH 缺省来源：本机真相机插件枚举到设备 = 相机，否则 = 图片文件夹（开框的人现问；用户已经亲手选过就不动）
    void setCameraFound(bool bFound);
    // 20261102 ZJH 选路径的口子：bFolder = 选目录（否则选图片文件），strNow = 此刻的路径；交回空 = 没选。空口子 = 真弹系统选择框（用例注入免弹）
    using PickPathFn = std::function<QString(bool bFolder, const QString& strNow)>;
    void setPathPicker(PickPathFn fn) { m_fnPickPath = std::move(fn); }

private:
    // 20261104 ZJH P4：检测行的一个相机小签（控件都挂在 pChip 上）
    struct Chip {
        QString      strCamera;            // 20261104 ZJH 写了名字的相机（目录里的或打的新名字）；空 = 「空着（之后再接）」，名字到 syncRows 再起
        QFrame*      pChip = nullptr;      // 20261104 ZJH 小签本身
        QLabel*      pText = nullptr;      // 20261104 ZJH 小签上的字
        QToolButton* pRemove = nullptr;    // 20261104 ZJH ×（去掉这一台）
    };
    // 20261024 ZJH 工位表的一行（控件都挂在 pRow 上）
    struct Row {
        QWidget*     pRow = nullptr;         // 20261024 ZJH 整行
        QComboBox*   pKind = nullptr;        // 20261024 ZJH 检测 / 对位
        QLineEdit*   pName = nullptr;        // 20261024 ZJH 工位名
        QWidget*     pCams = nullptr;        // 20261104 ZJH P4 检测：相机区（换行排布：各小签 +「＋ 加相机 ▾」）；替代原来的相机格与台数框
        QComboBox*   pAddCam = nullptr;      // 20261104 ZJH P4 检测：「＋ 加相机 ▾」
        QVector<Chip> vecChips;              // 20261104 ZJH P4 检测：各小签（界面顺序；个数 = 台数）
        QComboBox*   pAlignMode = nullptr;   // 20261107 ZJH S1 对位：对位方式（替代原来的拍照位置数）
        QSpinBox*    pMarks = nullptr;       // 20261107 ZJH S1 对位：Mark 数
        QSpinBox*    pAlignCamCount = nullptr;   // 20261107 ZJH S1 对位：相机台数（没改过跟着 Mark 数；改过的记在它的「camTouched」属性上）
        QLabel*      pAlignCams = nullptr;   // 20261024 ZJH 对位：按点分到的相机
        QPushButton* pRemove = nullptr;      // 20261024 ZJH 去掉
        QString      strAutoName;            // 20261024 ZJH 给的缺省名（用户没改过时，换类型跟着换成新类型的缺省名）
    };

    void addRow();                           // 20261024 ZJH 加一行（缺省检测、名字与相机取空着的）
    void removeRow(QWidget* pRowWidget);     // 20261024 ZJH 去掉 pRowWidget 那一行（至少留一行）
    void onKindChanged(QWidget* pRowWidget);  // 20261024 ZJH 换类型：切相机 / 对位方式格，缺省名跟着换
    void syncRows();                         // 20261024 ZJH 各行按类型显隐、对位行重分相机、「去掉」只剩一行时禁用、Tab 顺序
    QStringList rowNames(const QWidget* pExcept) const;   // 20261024 ZJH 别的行的名字（缺省名避开）
    QStringList inspectionCameras() const;                // 20261024 ZJH 检测行占的相机（对位行避开）
    QStringList inspectionCamerasOfRow(int nRow) const;   // 20261103 ZJH 第 nRow 个检测行的全部相机（20261104 ZJH P4：= 各小签，空着的按界面顺序起新名字、避开各行明写的与前面行起好的）
    QStringList alignCamerasOf(int nRow) const;           // 20261024 ZJH 第 nRow 个对位行分到的相机（20261107 ZJH S1 按相机台数；避开检测行与前面的对位行）
    void onCreate();                         // 20261024 ZJH 「新建」：搭 + 落盘，成了关框、不成写红字
    void syncSource();                       // 20261102 ZJH P4-2：按来源显隐路径与「选…」、路径写进标签
    void pickSourcePath();                   // 20261102 ZJH P4-2：弹选目录 / 选图片框（口子注入时交给口子），选了记下
    QString cameraLabel(const QString& strName) const;   // 20261102 ZJH P4-2：相机下拉里显示的字（模拟相机写「模拟相机（名字）」）
    // 20261104 ZJH P4：相机小签
    Row* rowOf(const QWidget* pRowWidget);                // 20261104 ZJH 按整行部件找表里那一行（行会删、下标会变）；找不到交空
    void addChip(Row* pRow, const QString& strCamera);    // 20261104 ZJH 给这一行加一个小签（空名 = 空着），插在「＋ 加相机 ▾」前面；不重排（调用方接着 syncRows）
    void removeChip(QWidget* pChipWidget);                // 20261104 ZJH 去掉这个小签（至少留一台），剩下的重排
    void onAddPicked(QWidget* pRowWidget, int nIndex);    // 20261104 ZJH 「＋ 加相机 ▾」里点了一项：加一台（满 8 台 / 本行已有的不加；20261104 ZJH 评审修复第 6 条：不加时框里说一句）
    void onAddTyped(QWidget* pRowWidget);                 // 20261104 ZJH 「＋ 加相机 ▾」里打了名字回车：按名字加（可一次写几台，切法同 splitCameraNames；没打字不做事）
    // 20261104 ZJH P4 评审修复第 2、6 条：上面两个的身子——加了能加的，交回没加上的那句话（本行已有 / 满 8 台截掉；空 = 都加上了）。onCreate 收框里没回车的字也走它
    QString addPicked(Row* pRow, int nIndex);
    QString addTyped(Row* pRow);                          // 20261104 ZJH 按框里打的字加（框里是空的交回空）
    void showAddNote(const QString& strNote);             // 20261104 ZJH 加相机那句话写进红字行（空 = 原来说的是加相机的那句就收起；别的拒绝原因不动）
    void resetAddBox(QComboBox* pAdd);                    // 20261104 ZJH 下拉回到提示字（不选中任何一项、清掉打的字）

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
    bool         m_bAddNote = false;         // 20261104 ZJH P4 评审修复第 6 条：红字行此刻说的是加相机没加上的那句（下一次加成了就收起；「新建」的拒绝原因不收）
    QPushButton* m_pCancel = nullptr;        // 20261024 ZJH 「取消」
    QPushButton* m_pCreate = nullptr;        // 20261024 ZJH 「新建」
    QVector<Row> m_vecRows;                  // 20261024 ZJH 工位表（界面顺序）
    QComboBox*   m_pSource = nullptr;        // 20261102 ZJH P4-2：「图像来源」（相机 / 图片文件夹 / 单张图片）
    QLabel*      m_pSourcePath = nullptr;    // 20261102 ZJH P4-2：选好的路径
    QPushButton* m_pSourcePick = nullptr;    // 20261102 ZJH P4-2：「选…」
    QString      m_strSourcePath;            // 20261102 ZJH P4-2：选好的路径（全文；标签上可能省略）
    PickPathFn   m_fnPickPath;               // 20261102 ZJH P4-2：选路径的口子（空 = 真弹系统选择框）
    bool         m_bSourceTouched = false;   // 20261102 ZJH P4-2：用户亲手选过来源（之后开框的人再报相机找没找到不改它）
};

}  // namespace quartz::ui
