#pragma once
#include "RecordView.h"     // 20260907 ZJH showRecord() 的引用参数（同 HalconView.h 的既有做法：轻量结构，直接 include 而非前置声明）
#include "VerdictBlock.h"   // 20260907 ZJH 只借用 VerdictBlock::Verdict 枚举
#include "GridTiles.h"      // 20261026 ZJH P2-e2：格子规划（setTiles 的参数）
#include <QMap>
#include <QSet>      // 20261011 ZJH Q3-T6：露「改模板」的工位集合
#include <QString>
#include <QStringList>
#include <QWidget>

class QGridLayout;   // 20261031 ZJH 前向声明：摆格子的网格布局
class QVBoxLayout;   // 20261007 ZJH P2-5b 外层竖排
class QLabel;        // 20260915 ZJH M8-T3 第二刀：翻页条
class QPushButton;   // 20261031 ZJH 前向声明：翻页与「显示全部」按钮

namespace quartz::ui {

class StationTile;  // 20261031 ZJH 前向声明：网格里的一格
class ElidedChip;   // 20261007 ZJH P2-5b 过滤条的文字
// 20260913 ZJH H1 P3：格内视图改由窄接口 ImageViewPort 暴露（背后可能是 HalconView 也可能是 GlImageView，
// 由 AppSettings 的 view/engine 决定）。本头文件只需要前置声明
class ImageViewPort;

// 20260907 ZJH U1-c Task 2（简报 §Produces，设计 §2.1/§6.1）：多工位网格——按 gridShape（Task 1）把工位铺成
// N 格，每格一个 StationTile。本类只管"格子怎么摆、哪格对应哪个工位名"，不认识 Solution/引擎/桥——喂给每格
// 的 RecordView/判定/件号都是外层（Task 3 起的 RunWindow）已经摘好的标量或 07适配层定义好的纯数据结构；
// 点击/双击只转发（tileClicked/tileDoubleClicked），选中态、放大态由外层显式调 setSelected/setZoomed 驱动——
// 本类不会因为收到一次点击就自作主张改选中，窗口驱动格子、格子驱动视图（同 TopBar 冻结按钮的既有分层原则）
class StationGrid : public QWidget {
    Q_OBJECT
public:
    explicit StationGrid(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建外层竖排、网格与翻页条

    // 20260907 ZJH 重建全部格子：qDeleteAll 旧格、按 gridShape(lstStations.size()) 排入 QGridLayout；
    // 两表长度不一致时取较短者为界（防御性处理，不整段拒绝）；超过 9 个只铺前 9 个并 emit overflow 一次；
    // 重复工位名只留第一个，后面的跳过并记警告日志（评审修复轮 1 M1）。
    // 20260907 ZJH 评审修复轮 1 M4 补两条契约：① 调用后，此前 view(name) 拿到的所有指针立即失效——旧
    // StationTile/HalconView 已随 qDeleteAll 销毁，继续持有旧指针解引用是未定义行为；② selected() 会被
    // 清空（旧选中工位名可能已不在新表里），需要保留选中状态的调用方必须在 setStations 之后自己重新调
    // setSelected，本类不会替调用方"记住"上一轮选的是谁
    void setStations(const QStringList& lstStations, const QStringList& lstTriggerText);
    // 20261026 ZJH P2-e2（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）：按格子规划重建（setStations 是「一个工位一格」的特例，契约同它）。
    // 格子键 = GridTile::strKey（下面各个按名字的接口认的都是格子键；单相机工位键 = 工位名）；点格子发的仍是格子键，外层用 stationOfTile 认工位；
    // PLC 切显示按工位滤（一个工位的几格一起留）
    void setTiles(const QVector<GridTile>& vecTiles);
    QString stationOfTile(const QString& strKey) const;            // 20261026 ZJH 格子归哪个工位（不认得的键原样交回）
    QStringList tilesOfStation(const QString& strStation) const;   // 20261026 ZJH 这个工位的几格（网格顺序；没有 = 空）
    // 20261026 ZJH P2-e2b 装配按相机合格：别名工位（同一台相机的其余位置工位）的记录送进合格格。下面各个按名字的接口都先经它认格子
    QString tileOfStation(const QString& strName) const;               // 20261026 ZJH 名字 → 格子键（别名 → 合格格的键；其余原样）
    void setTileTitle(const QString& strKey, const QString& strTitle);  // 20261026 ZJH 换标题条整句
    QString tileTitle(const QString& strKey) const;                    // 20261026 ZJH 标题条全文（用例看）
    // 20261026 ZJH P2-e2b 评审 M1：这一格「改模板」改谁——想改的那个（strPreferred）有模板条目就是它，否则格子键、再否则第一个有条目的别名；都没有交回 strPreferred
    QString templateStationOf(const QString& strKey, const QString& strPreferred) const;
    // 20260915 ZJH M8-T3 第二刀（U-15）：分页。9 格一页（判据在 StationPager）。**翻页不销毁格子**：setStations 给每个工位
    // 各建一格常驻，翻页只把这一页的格子摆进网格、其余隐藏——真机上翻页时销毁 9 个正在显示实况的 HALCON 窗口会把主线程
    // 卡死（销毁原生窗口期间兄弟视图同步重画、在主线程上重入 HALCON），不销毁就没有这条路。于是 view(name) 对不在
    // 当前页的工位照样返回视图（隐藏的视图收到 showRecord 只存不画），翻页后指针不失效。选中一个别页的工位会自动翻过去
    void setPage(int nPage);
    int  page() const { return m_nPage; }                  // 20261031 ZJH 当前页号（从 0 起）
    int  pageCount() const;  // 20261031 ZJH 总页数（按过滤之后的工位数算，恒不小于 1）
    int  pageOfStation(const QString& strStation) const;   // 不在表里返回 -1
    QStringList currentPageStations() const;                 // 20261031 ZJH 当前页上铺的格子键
    QStringList stations() const { return m_lstStations; }   // 20261011 ZJH Q3-T5：全部工位（跨页；用例核生产网格摆了哪些）；20261026 ZJH P2-e2：交的是格子键
    // 20261011 ZJH Q3-T6 现场改模板：这些工位的格子露「改模板」（其余藏）；用例读 / 按
    void setTemplateStations(const QSet<QString>& setStations);
    bool templateButtonShown(const QString& strStation) const;                 // 20261031 ZJH 这一格的「改模板」此刻露没露面
    bool clickTemplateButton(const QString& strStation);                       // 20261031 ZJH 替用户点这一格的「改模板」，按钮藏着返回假
    void showRecord(const QString& strStation, const RecordView& v);           // 喂对应格；未知工位静默忽略
    void setVerdict(const QString& strStation, VerdictBlock::Verdict verdict);  // 20261031 ZJH 设这一格的迷你判定块
    void setPartNo(const QString& strStation, quint64 nPartNo);                 // 20261031 ZJH 设这一格的件号
    void setSelected(const QString& strName);             // 外框；放大态下同时切换可见格（20261026 ZJH P2-e2b：名字可以是别名，落到它的合格格）
    QString selected() const { return m_strSelected; }    // 20261031 ZJH 当前选中的格子键（空 = 没选中）
    void setFrozen(const QString& strStation, bool bFrozen);                    // 20261031 ZJH 冻结 / 解冻这一格的视图（只转发给格内视图）
    bool frozen(const QString& strStation) const;          // 20261031 ZJH 这一格是否冻结（未知工位按未冻结）
    void clearStation(const QString& strStation);          // HalconView::clear + 判定块 None + 件号「—」
    void setZoomed(bool bZoomed);                          // 放大态：只显示选中格（其余格 setVisible(false)，不 delete）
    bool zoomed() const { return m_bZoomed; }                // 20261031 ZJH 此刻是否放大态
    ImageViewPort* view(const QString& strStation);          // 无该工位返回 nullptr
    // 20261007 ZJH P2-5b 网格上方挂一条横条（BV 对位「就地手动选点」的提示条）：插在最上面、翻页条之上；部件的父对象改成本类。只挂一次
    void setTopStrip(QWidget* pStrip);
    // 20261007 ZJH P2-5b PLC 的 FCPI 切显示工位（08 UI-14）：只铺这些工位（空 = 全部）。格子不销毁（同翻页），被滤掉的隐藏；
    // 滤着的时候网格上方出一条「只显示 …（PLC 切换）」+「显示全部」。选中被滤掉的工位不显示它（调用方要显示就先清过滤）
    void setDisplayFilter(const QStringList& lstOnly, const QString& strTitle);
    QStringList displayFilter() const { return m_lstFilter; }   // 20261007 ZJH 当前过滤（空 = 全部）

signals:
    void tileClicked(const QString& strStation);                // 20261031 ZJH 某格被单击时原样转发，带格子键
    void tileDoubleClicked(const QString& strStation);          // 20261031 ZJH 某格被双击时原样转发，带格子键
    // 20260915 ZJH M8-T3 第二刀：这一页重建完了（setStations / setPage / 选中跨页都会发）。外层据此把缓存里的最近一条回放到新格子上。
    // 原来的 overflow（超过 9 个只铺前 9 个）随分页一起删了
    void pageChanged(int nPage, int nPageCount);
    void tilePopOutRequested(const QString& strStation);   // 20260915 ZJH 某格右键「弹出到独立窗口」，原样转发
    void tileTemplateEditRequested(const QString& strStation);   // 20261011 ZJH Q3-T6 某格点了「改模板」，原样转发
    void showAllRequested();   // 20261007 ZJH P2-5b 用户点了过滤条上的「显示全部」（过滤已清；外层据此把 FCPI 的当前索引回 0）

private:
    // 20260907 ZJH 按 (m_bZoomed, m_strSelected) 重新计算每格可见性 + 行列 stretch，setSelected/setZoomed/
    // setStations 都要调。"放大"不只是"其余格隐藏"，还要让选中格看起来真正占满网格区域——隐藏格所在的
    // 行/列 stretch 清零，选中格所在那一行/那一列 stretch 拉满，QGridLayout 会把全部可用空间倒给它，
    // 不需要另起 QStackedLayout 或把 widget 挪出网格重新排布
    void applyZoomVisibility();
    void layoutPage();           // 20260915 ZJH M8-T3 第二刀：按 m_nPage 把这一页的格子摆进网格、其余摘出并隐藏（不销毁）
    bool onCurrentPage(const QString& strStation) const;  // 20261031 ZJH 这一格在不在当前页（被过滤掉的不算）
    void applyEqualStretch();   // 非放大态（或放大但暂无合法选中）：按 gridShape 等分行列 stretch，setStations 与 applyZoomVisibility 共用
    QStringList visibleStations() const;   // 20261007 ZJH P2-5b 过滤之后要铺的工位（保持原顺序；没过滤 = 全部）
    bool templateShownFor(const QString& strKey) const;   // 20261026 ZJH P2-e2b 这一格露不露「改模板」（格子键或它的别名有模板）

    QGridLayout*                 m_pGridLayout = nullptr;  // 20261031 ZJH 摆格子的网格布局
    QMap<QString, StationTile*>  m_mapTiles;      // 20261031 ZJH 格子键到格子的表（全部格子，跨页常驻）
    QString                      m_strSelected;   // 20260907 ZJH 空串 = 当前没有选中任何格（setStations 重建后会清空）
    bool                         m_bZoomed = false;        // 20261031 ZJH 是否放大态（只显示选中格）
    QStringList                  m_lstStations;   // 20260915 ZJH M8-T3 第二刀：全部工位（跨页）；m_mapTiles 也是全部（每工位一格常驻）
    QStringList                  m_lstTrigger;    // 20261031 ZJH 各工位的触发模式文字，与工位表一一对应
    int                          m_nPage = 0;             // 20261031 ZJH 当前页号
    QWidget*                     m_pPagerBar = nullptr;   // >1 页才显示
    QLabel*                      m_pLblPage = nullptr;    // 20261031 ZJH 翻页条上的「第 N / M 页」
    QPushButton*                 m_pBtnPrev = nullptr;    // 20261031 ZJH 上一页按钮
    QPushButton*                 m_pBtnNext = nullptr;     // 20261031 ZJH 下一页按钮
    QStringList                  m_lstFilter;              // 20261007 ZJH P2-5b 只显示这些（空 = 全部）
    QSet<QString>                m_setTplStations;         // 20261011 ZJH Q3-T6 露「改模板」的工位（重建格子时照它摆）
    QHash<QString, QString>      m_mapTileStation;         // 20261026 ZJH P2-e2 格子键 → 工位（键就是工位名的不记）
    QHash<QString, QString>      m_mapAlias;               // 20261026 ZJH P2-e2b 别名工位 → 合格格的键
    QHash<QString, QStringList>  m_mapTileAliases;         // 20261026 ZJH P2-e2b 合格格的键 → 别名工位
    QWidget*                     m_pFilterBar = nullptr;   // 20261007 ZJH P2-5b 过滤条（滤着才显示）
    ElidedChip*                  m_pLblFilter = nullptr;   // 20261007 ZJH P2-5b 「只显示 …」（运行时文字：会让路的标签，不撑宽窗口）
    QVBoxLayout*                 m_pOuter = nullptr;       // 20261007 ZJH P2-5b 外层竖排（挂提示条用）
};

}
