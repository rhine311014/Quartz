#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R10）的属性面板：名称 / 值两列、分组（MERLIC 属性面板）。
//   - 没选中：当前视图的工作区（名称、宽、高、背景色）+ 文档级「运行视图」（操作员 / 工程师 / 管理员各选一个视图）；
//   - 选中一个：控件（种类、编号，只读）+ 位置（X / Y / 宽 / 高 / Z 顺序）+ 该种类的属性（按 UiCatalog 规格建编辑器）；
//   - 选中多个：选了几个（对齐用工具条）。
// 改值即生效（用户 10-04「不要应用按钮」）：编辑器的值一变就交编辑会话（判据、钳位、撤销都在会话里），发 changed 让设计页刷其余部分。
// **值变原地刷、结构变推迟一拍重建**（Q2c F2：编辑器自己的信号里重建面板会把发信号的那个编辑器删掉）：结构键 = 视图 + 选中 + 种类 +（结果键下拉要的）工位。
// 有焦点的文字框不被刷新覆盖（正在打的字不被拖动之类的改动冲掉）。
#include "ExposeBinding.h"   // 20261019 ZJH Q14c：开放项下拉的项（UiExposeEntry）与按种类过滤

#include <QHash>
#include <functional>   // 20261019 ZJH Q14e：用例的选图钩子
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QTreeWidget;   // 20261031 ZJH 前置声明：两列属性表
class QListWidget;   // 20261019 ZJH Q14d：视图清单编辑器
class QTreeWidgetItem;  // 20261031 ZJH 前置声明：属性表的一行

namespace quartz::ui {

class UiEditSession;  // 20261031 ZJH 前置声明：编辑会话，本类不持有
struct UiPropSpec;    // 20261031 ZJH 前置声明：一条属性的规格，按它建编辑器

// 20261031 ZJH 设计页的属性面板：按选中情况列属性，值一变就交编辑会话
class UiPropertyPanel : public QWidget {
    Q_OBJECT
public:
    explicit UiPropertyPanel(QWidget* pParent = nullptr);   // 20261019 ZJH 建两列属性表

    void setSession(UiEditSession* pSession);   // 20261019 ZJH 接上编辑会话（不持有）
    // 20261019 ZJH 工位与结果键目录（组合根给：本机工位 + 各工位见过的结果键；下拉都可手填）。
    // 20261019 ZJH Q14c：再给本机工位的开放项（开放项下拉按控件种类过滤）
    void setCatalog(const QStringList& lstStations, const QHash<QString, QStringList>& mapSources,
                    const QVector<UiExposeEntry>& vecExposes = QVector<UiExposeEntry>());   // 20261019 ZJH Q14c：开放项目录（缺省空）
    // 20261019 ZJH 会话变了：结构没变原地刷值；结构变了推迟一拍重建
    void syncFromSession();
    // 20261019 ZJH Q14e：方案资产前缀（选图时拷到 <recipes 根>/<前缀>/ui/；空 = assets）
    void setAssetPrefix(const QString& strPrefix) { m_strAssetPrefix = strPrefix; }
    // 20261019 ZJH Q14e：只给用例——「选图…」不弹文件框，改调它拿源文件路径（空函数 = 恢复弹框）
    static void setImagePickerForTests(std::function<QString(QWidget*)> fn);

    // 20261019 ZJH 用例：按键拿编辑器。键："geom:x/y/w/h/z"、"prop:<属性键>"、"view:name/w/h/bg"、"run:operator/engineer/admin"；
    // Q14g："tr:<语言>:<文字类属性键>"（控件译文；单元格的在单元格编辑器的 cellTr:<语言> 框里）、"viewtr:<语言>"（视图名译文）
    QWidget* editorFor(const QString& strKey) const { return m_mapEditors.value(strKey, nullptr); }
    QTreeWidget* tree() const { return m_pTree; }   // 20261019 ZJH 属性表（用例看）
    void rebuildNow();   // 20261019 ZJH 用例与设计页：立刻重建（不等那一拍）
    // 20261019 ZJH 有编辑器拿着焦点、打了没交的字：清焦点让它交给此刻的目标（设计页在换视图 / 改选中之前调，评审 A-I3）
    void commitPending();

signals:
    void changed();                               // 20261019 ZJH 改了会话（设计页刷画布 / 页签 / 控件库、排存盘）
    void statusMessage(const QString& strText);   // 20261019 ZJH 被拒原因（重名、颜色格式不对…）

private:
    QString structureKey() const;      // 20261019 ZJH 决定要不要重建的那几样
    void rebuild();                    // 20261019 ZJH 按此刻的选中整棵重建
    void refreshValues();              // 20261019 ZJH 结构不变：只把值写回编辑器（挡信号；有焦点的不冲掉）
    // 20261019 ZJH 会话里此刻的值写回一个编辑器（挡信号）；bForce = 有焦点也写（被拒时把框里没生效的字换回来，评审 A-M9）
    void writeBack(const QString& strKey, QWidget* pEd, bool bForce);
    QTreeWidgetItem* addGroup(const QString& strTitle);   // 20261019 ZJH 加一个分组行
    void addRow(QTreeWidgetItem* pGroup, const QString& strTitle, const QString& strKey, QWidget* pEditor);   // 20261019 ZJH 加一行：名称 + 编辑器（键非空时记进编辑器表）
    QWidget* makeEditor(const QString& strKey, const UiPropSpec* pSpec, const QString& strKind);   // 20261019 ZJH 按类型建编辑器并接信号
    QWidget* makeIntEditor(const QString& strKey, int nMin, int nMax);   // 20261019 ZJH 整数编辑器（数值框，不按键跟踪、滚轮守卫）
    QWidget* makeColorEditor(const QString& strKey);   // 20261019 ZJH 颜色编辑器（文字框 +「…」取色 +「×」回到跟主题）
    // 20261019 ZJH Q14d（设计 R6）：视图清单编辑器——勾选列表（别的视图）+ 上移 / 下移；勾的先后 = 选项卡的先后，改了就交
    QWidget* makeViewListEditor(const QString& strKey);
    // 20261019 ZJH Q14e：小数编辑器（数字框，范围与小数位按规格）
    QWidget* makeRealEditor(const QString& strKey, const UiPropSpec& spec);
    // 20261019 ZJH Q14e：图片编辑器（文件名 +「选图…」拷进方案资产目录 +「×」去掉）；键 prop:<属性> 或 view:bgImage
    QWidget* makeImageEditor(const QString& strKey);
    QWidget* makeTrEditor(const QString& strKey);   // 20261019 ZJH Q14g：译文编辑器（tr:<语言>:<键> / viewtr:<语言>；占位字 = 源文字）
    QString trSourceText(const QString& strKey) const;   // 20261019 ZJH Q14g：译文行的源文字
    QString trRowTitle(const QString& strKind, const QString& strTrKey, const QString& strLang) const;   // 20261019 ZJH Q14g：译文行的名字
    // 20261019 ZJH Q14e：表格单元格编辑器（行 × 列的小表 + 选中格的「文字」「开放项」；Q14g：再加每种非源语言一行「文字（English）」）
    QWidget* makeCellsEditor(const QString& strKey, const QString& strKind);
    void fillCellsEditor(QWidget* pBox, const QString& strKey, bool bForce);   // 20261019 ZJH Q14e：按此刻的行列与单元格重填（挡着信号；有焦点的编辑框不冲掉）
    void fillViewList(QListWidget* pList, const QStringList& lstSelected);   // 20261019 ZJH Q14d：按选定的（先、勾上）+ 其余（后、不勾）重填
    QVariant currentValue(const QString& strKey) const;   // 20261019 ZJH 会话里此刻的值
    void apply(const QString& strKey, const QVariant& v);  // 20261019 ZJH 交会话；改成了发 changed
    void scheduleRebuild();   // 20261019 ZJH 推迟一拍重建（排着就不重复排）

    UiEditSession*               m_pSession = nullptr;   // 20261019 ZJH 编辑会话（不持有）
    QStringList                  m_lstStations;   // 20261019 ZJH 工位下拉的候选
    QHash<QString, QStringList>  m_mapSources;   // 20261019 ZJH 工位 → 结果键候选
    QVector<UiExposeEntry>       m_vecExposes;   // 20261019 ZJH Q14c：开放项候选（本机工位的，工位顺序）
    QString                      m_strAssetPrefix;   // 20261019 ZJH Q14e：方案资产前缀（选的图拷到 <recipes>/<前缀>/ui/）
    QTreeWidget*                 m_pTree = nullptr;   // 20261019 ZJH 属性表
    QHash<QString, QWidget*>     m_mapEditors;   // 20261019 ZJH 键 → 编辑器
    QHash<QString, QString>      m_mapKind;      // 20261019 ZJH 「prop:…」键 → 那个属性的种类（取规格用）
    QString                      m_strBuiltKey;  // 20261019 ZJH 上一次重建时的结构键
    bool                         m_bRebuildQueued = false;   // 20261019 ZJH 重建已排着
};

}
