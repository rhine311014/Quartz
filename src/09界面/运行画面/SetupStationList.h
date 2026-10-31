#pragma once
// ============================================================================
// 20261024 ZJH P2-a3 调机态左栏常驻的工位列表（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a3；原型 v13 leftCol）。
// 标题「工位（N 个，现场自己加减）」+「＋ 加工位」、一行一个工位（名字 + 一句「检测 · C1 / 对位 · 4 个位置 · C2+C3」）、「改名… / 删除工位」。
// 20261024 ZJH P2-a5：「改名…」与双击一行都报改名（运行窗口开「改工位名」小框）
// 只摆、只报「点了」：切工位、加、删都由运行窗口做（过权限与产线闸、组合根重装、重铺）。
// 列的是顶层工位（装配工位生成的位置 / 记录工位不列——它们跟着装配工位走，单独删不了）
// ============================================================================
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前向声明：标题字标签
class QListWidget;  // 20261031 ZJH 前向声明：工位列表
class QListWidgetItem;  // 20261031 ZJH 前向声明：列表的一行
class QPushButton;      // 20261031 ZJH 前向声明：加 / 改名 / 删除按钮

namespace quartz::ui { class RegionHeader; }   // 20261028 ZJH P3-i：区块标题条

namespace quartz::ui {

// 20261024 ZJH 列表的一行
struct SetupStationEntry {
    QString strName;       // 20261024 ZJH 工位名
    QString strSubtitle;   // 20261024 ZJH 一句说明（类型 · 相机 / 位置数）
};

// 20261031 ZJH 调机态左栏工位列表：只摆和报「点了」，切换与增删由运行窗口做
class SetupStationList : public QWidget {
    Q_OBJECT
public:
    explicit SetupStationList(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建标题条、列表与按钮，起始为空表

    // 20261024 ZJH 整表重灌并选中 strCurrent（程序化，不发 stationClicked）；strCurrent 不在表里 = 不选
    void setStations(const QVector<SetupStationEntry>& vecEntries, const QString& strCurrent);
    QString currentStation() const;   // 20261024 ZJH 选中的那一行（没有 = 空）

    // 20261024 ZJH 用例入口
    QListWidget* listWidget() const { return m_pList; }
    QPushButton* addButton() const { return m_pAdd; }         // 20261031 ZJH 用例入口：「加工位」按钮
    QPushButton* removeButton() const { return m_pRemove; }   // 20261031 ZJH 用例入口：「删除工位」按钮
    QPushButton* renameButton() const { return m_pRename; }   // 20261024 ZJH P2-a5
    QLabel*      titleLabel() const { return m_pTitle; }       // 20261031 ZJH 用例入口：标题条上的字标签
    RegionHeader* regionHeader() const { return m_pHeader; }   // 20261028 ZJH P3-i：顶上的区块标题条（用例看）

signals:
    void stationClicked(const QString& strName);   // 20261024 ZJH 用户点了一行（切到这个工位）
    void addClicked();                             // 20261024 ZJH 点了「＋ 加工位」
    void removeClicked(const QString& strName);    // 20261024 ZJH 点了「删除工位」（选中的那一行）
    void renameClicked(const QString& strName);    // 20261024 ZJH P2-a5：点了「改名…」或双击了一行（那个工位）

private:
    void syncRemoveEnabled();   // 20261024 ZJH 没选中不能删

    QLabel*      m_pTitle = nullptr;    // 20261024 ZJH 「工位（N 个……）」（20261028 ZJH P3-i：标题条上的字标签）
    RegionHeader* m_pHeader = nullptr;  // 20261028 ZJH P3-i：区块标题条（图标 + 「工位（N 个）」+ 右侧「加工位」）
    QPushButton* m_pAdd = nullptr;      // 20261024 ZJH 「＋ 加工位」
    QListWidget* m_pList = nullptr;     // 20261024 ZJH 工位行
    QPushButton* m_pRemove = nullptr;   // 20261024 ZJH 「删除工位」
    QPushButton* m_pRename = nullptr;   // 20261024 ZJH P2-a5「改名…」
};

}  // namespace quartz::ui
