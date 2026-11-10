#pragma once
// ============================================================================
// 20261109 ZJH 对位 Mark 工具链条（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md §3.4，用户 11-09 拍板「摆法 A」）：
// ③ 产品 Mark / ② 标定页里，开着的那张卡下面一条——
//   第一行：链上的工具芯片（① Mark · 形状匹配 → ② 找圆1 ×  → … → Mark 取数）+「+ 加工具 ▾」，点芯片 = 下面的就地模板页调它；
//   第二行（有链才露）：Mark 取数——点（按点选一个工具 / 按坐标 X、Y 各选一个输出）、角度（不要 / 某工具的角度 / 两点连线）；
//   第三行（选中的是几何运算才露）：它的两个元素与算法（两线交点 / 两点中点）。
// 本类不判断业务：内容由页面按方案里的流程算好递进来（AsmChainView），这里只画与发请求；写没写成由宿主说了算，写成后页面按方案刷回来
// ============================================================================
#include "ParamSet.h"   // abi::ParamSet：取数的五个引用键

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QComboBox;
class QHBoxLayout;
class QLabel;
class QToolButton;

namespace quartz::ui {

// 20261109 ZJH 链上的一个工具
struct AsmChainTool {
    QString strName;   // 节点名（Mark、找圆1……）
    QString strType;   // 节点类型
};

// 20261109 ZJH 一条链要显示的全部（页面按方案算好）
struct AsmChainView {
    QString strPosition;                 // 位置名（标题）
    QString strStation;                  // 位置工位
    QString strMark;                     // 链头（定位节点名）
    QVector<AsmChainTool> vecTools;      // 链上的工具，Mark 打头、按执行顺序
    bool bPick = false;                  // 有没有取数节点（= 有没有链）
    abi::ParamSet psPick;                // 取数的五个引用键
    QHash<QString, QStringList> mapGeo;  // 链上的几何运算 → {元素 A, 元素 B, 算法}
    QString strSelected;                 // 模板页此刻对着的节点（芯片按下）
    bool bCanAdd = true;                 // 能不能加工具（标定卡链头不是匹配时不能）
    QString strCantAdd;                  // 不能加的原因（悬停说）
};

// 20261109 ZJH Mark 工具链条
class AsmMarkChainBar : public QWidget {
    Q_OBJECT
public:
    explicit AsmMarkChainBar(QWidget* pParent = nullptr);   // 20261109 ZJH 建三行
    void setView(const AsmChainView& view);                 // 20261109 ZJH 全量刷（工具没变不重建芯片：展开着的下拉不收）
    const AsmChainView& view() const { return m_view; }     // 20261109 ZJH 此刻显示的

    // ---- 20261109 ZJH 用例口子（与用户点同一条路）----
    QStringList chips() const;                               // 芯片上的节点名（按顺序；取数节点也算一颗）
    QString chipText(const QString& strNode) const;          // 那颗芯片上的字
    bool pressChip(const QString& strNode);                  // 点芯片（没有 = 假）
    bool pressRemove(const QString& strNode);                // 点芯片旁的 ×（没有 / 不能删 = 假）
    QStringList addChoices() const;                          // 「+ 加工具」菜单里各项的键
    bool pickAdd(const QString& strKey);                     // 选菜单一项（没有 / 灰着 = 假）
    bool addEnabled() const;                                 // 「+ 加工具」能不能点
    bool pickRowVisible() const;                             // 取数那一行露没露
    QStringList pointChoices() const;                        // 点下拉各项的数据（p:工具 / xy）
    bool choosePoint(const QString& strData);                // 点下拉选一项
    QStringList coordChoices() const;                        // 按坐标 X / Y 下拉各项的数据（工具.字段）
    bool chooseXY(const QString& strX, const QString& strY); // 按坐标选 X、Y
    QStringList angleChoices() const;                        // 角度下拉各项的数据（"" / a:工具.字段 / line）
    bool chooseAngle(const QString& strData);                // 角度下拉选一项
    bool chooseLine(const QString& strA, const QString& strB);   // 两点连线选 A、B
    bool geoRowVisible() const;                              // 几何运算那一行露没露
    bool chooseGeo(const QString& strA, const QString& strB, const QString& strMeasure);   // 几何运算选元素与算法

signals:
    void toolSelected(const QString& strNode);                    // 20261109 ZJH 点了芯片：请模板页调它
    void addRequested(const QString& strKey);                     // 20261109 ZJH 选了「加工具」一项（键见 assembly::asmMarkChainKinds）
    void removeRequested(const QString& strNode);                 // 20261109 ZJH 点了 ×
    void pickChanged(const quartz::abi::ParamSet& psRefs);        // 20261109 ZJH 改了取数（整份五个键）
    void geoChanged(const QString& strNode, const QString& strA, const QString& strB, const QString& strMeasure);   // 20261109 ZJH 改了几何运算

private:
    void rebuildChips();      // 20261109 ZJH 工具变了：芯片整排重建
    void syncChips();         // 20261109 ZJH 只改按下 / 字
    void syncPickRow();       // 20261109 ZJH 取数一行按 m_view 摆
    void syncGeoRow();        // 20261109 ZJH 几何运算一行按选中的摆
    void emitPick();          // 20261109 ZJH 按此刻几个下拉拼出取数、发出去
    void emitGeo();           // 20261109 ZJH 按几何运算三个下拉发出去
    QString typeOf(const QString& strNode) const;   // 20261109 ZJH 链上节点的类型（没有 = 空）

    AsmChainView m_view;                     // 20261109 ZJH 此刻的内容
    QStringList m_lstChipNodes;              // 20261109 ZJH 芯片对应的节点（重建判据）
    QLabel* m_pTitle = nullptr;              // 20261109 ZJH 「对象1 的 Mark 工具」
    QHBoxLayout* m_pChipRow = nullptr;       // 20261109 ZJH 芯片一排
    QWidget* m_pChipHost = nullptr;          // 20261109 ZJH 芯片的容器（整排重建）
    QToolButton* m_pAdd = nullptr;           // 20261109 ZJH 「+ 加工具 ▾」
    QWidget* m_pPickRow = nullptr;           // 20261109 ZJH 取数一行
    QComboBox* m_pPoint = nullptr;           // 20261109 ZJH 点：按点的工具 / 按坐标
    QComboBox* m_pX = nullptr;               // 20261109 ZJH 按坐标 X
    QComboBox* m_pY = nullptr;               // 20261109 ZJH 按坐标 Y
    QComboBox* m_pAngle = nullptr;           // 20261109 ZJH 角度
    QComboBox* m_pLineA = nullptr;           // 20261109 ZJH 两点连线的起点
    QComboBox* m_pLineB = nullptr;           // 20261109 ZJH 两点连线的终点
    QWidget* m_pGeoRow = nullptr;            // 20261109 ZJH 几何运算一行
    QLabel* m_pGeoName = nullptr;            // 20261109 ZJH 「交点1：」
    QComboBox* m_pGeoA = nullptr;            // 20261109 ZJH 元素 A
    QComboBox* m_pGeoB = nullptr;            // 20261109 ZJH 元素 B
    QComboBox* m_pGeoMeasure = nullptr;      // 20261109 ZJH 算法
    bool m_bSyncing = false;                 // 20261109 ZJH 程序化摆下拉时不发
};

}  // namespace quartz::ui
