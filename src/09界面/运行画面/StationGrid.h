#pragma once
#include "RecordView.h"     // 20260907 ZJH showRecord() 的引用参数（同 HalconView.h 的既有做法：轻量结构，直接 include 而非前置声明）
#include "VerdictBlock.h"   // 20260907 ZJH 只借用 VerdictBlock::Verdict 枚举
#include <QMap>
#include <QString>
#include <QStringList>
#include <QWidget>

class QGridLayout;

namespace quartz::ui {

class StationTile;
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
    explicit StationGrid(QWidget* pParent = nullptr);

    // 20260907 ZJH 重建全部格子：qDeleteAll 旧格、按 gridShape(lstStations.size()) 排入 QGridLayout；
    // 两表长度不一致时取较短者为界（防御性处理，不整段拒绝）；超过 9 个只铺前 9 个并 emit overflow 一次；
    // 重复工位名只留第一个，后面的跳过并记警告日志（评审修复轮 1 M1）。
    // 20260907 ZJH 评审修复轮 1 M4 补两条契约：① 调用后，此前 view(name) 拿到的所有指针立即失效——旧
    // StationTile/HalconView 已随 qDeleteAll 销毁，继续持有旧指针解引用是未定义行为；② selected() 会被
    // 清空（旧选中工位名可能已不在新表里），需要保留选中状态的调用方必须在 setStations 之后自己重新调
    // setSelected，本类不会替调用方"记住"上一轮选的是谁
    void setStations(const QStringList& lstStations, const QStringList& lstTriggerText);
    void showRecord(const QString& strStation, const RecordView& v);           // 喂对应格；未知工位静默忽略
    void setVerdict(const QString& strStation, VerdictBlock::Verdict verdict);
    void setPartNo(const QString& strStation, quint64 nPartNo);
    void setSelected(const QString& strStation);          // 外框；放大态下同时切换可见格
    QString selected() const { return m_strSelected; }
    void setFrozen(const QString& strStation, bool bFrozen);
    bool frozen(const QString& strStation) const;
    void clearStation(const QString& strStation);          // HalconView::clear + 判定块 None + 件号「—」
    void setZoomed(bool bZoomed);                          // 放大态：只显示选中格（其余格 setVisible(false)，不 delete）
    bool zoomed() const { return m_bZoomed; }
    ImageViewPort* view(const QString& strStation);          // 无该工位返回 nullptr

signals:
    void tileClicked(const QString& strStation);
    void tileDoubleClicked(const QString& strStation);
    void overflow(int nStations);   // 超过 9 个工位时，一次 setStations 调用只发一次

private:
    // 20260907 ZJH 按 (m_bZoomed, m_strSelected) 重新计算每格可见性 + 行列 stretch，setSelected/setZoomed/
    // setStations 都要调。"放大"不只是"其余格隐藏"，还要让选中格看起来真正占满网格区域——隐藏格所在的
    // 行/列 stretch 清零，选中格所在那一行/那一列 stretch 拉满，QGridLayout 会把全部可用空间倒给它，
    // 不需要另起 QStackedLayout 或把 widget 挪出网格重新排布
    void applyZoomVisibility();
    void applyEqualStretch();   // 非放大态（或放大但暂无合法选中）：按 gridShape 等分行列 stretch，setStations 与 applyZoomVisibility 共用

    QGridLayout*                 m_pGridLayout = nullptr;
    QMap<QString, StationTile*>  m_mapTiles;
    QString                      m_strSelected;   // 20260907 ZJH 空串 = 当前没有选中任何格（setStations 重建后会清空）
    bool                         m_bZoomed = false;
};

}
