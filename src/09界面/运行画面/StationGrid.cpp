#include "StationGrid.h"
#include "GridShape.h"
#include "HalconView.h"
#include "StationTile.h"
#include <QGridLayout>
#include <algorithm>

namespace quartz::ui {

StationGrid::StationGrid(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH 网格布局只 new 一次、常驻本类生命周期：QWidget::setLayout 只能调一次（再调第二次 Qt 会警告
    // "already has a layout"），setStations 重建格子时只清空/重填这一个既有 QGridLayout 的内容，不整个换新的
    m_pGridLayout = new QGridLayout(this);
    m_pGridLayout->setSpacing(4);   // 20260907 ZJH 简报 Step 2 硬指标：格间距 4
}

void StationGrid::setStations(const QStringList& lstStations, const QStringList& lstTriggerText) {
    // 20260907 ZJH 两表理论上应一一对应（简报硬约定）；防御性地取较短者为界，不越界访问，也不因为调用方
    // 传错就整个拒绝服务——同 TestParamSpecInvariants.cpp 一类"参数不变量"防御思路，宁可少画几格触发模式
    // 文本，也不要整个界面崩掉
    const int nCount = std::min(lstStations.size(), lstTriggerText.size());

    // 20260907 ZJH qDeleteAll 旧格：Qt 的 QLayout 在其管理的 widget 析构时会自动把对应 item 从布局里摘掉，
    // 不需要额外的 takeAt 循环——StationTile 析构，m_pGridLayout 里对应格子的占位也就一并没了
    qDeleteAll(m_mapTiles);
    m_mapTiles.clear();
    // 20260907 ZJH 旧选中工位名可能已经不在新表里（甚至指向一个刚被 qDeleteAll 掉的悬空指针的 key），清空
    // 避免 selected() 报一个查不到 view() 的幽灵工位名；外层如需保留选中，重建后自己重新调 setSelected
    m_strSelected.clear();

    const GridShape shape = gridShape(nCount);
    const int nPlaced = std::min(nCount, 9);   // 20260907 ZJH 简报硬指标：超过 9 个只铺前 9 个，其余不处理分页/滚动
    for (int i = 0; i < nPlaced; ++i) {
        auto* pTile = new StationTile(lstStations.at(i), this);
        pTile->setHeader(lstTriggerText.at(i));
        connect(pTile, &StationTile::clicked, this, &StationGrid::tileClicked);
        connect(pTile, &StationTile::doubleClicked, this, &StationGrid::tileDoubleClicked);
        m_mapTiles.insert(lstStations.at(i), pTile);
        m_pGridLayout->addWidget(pTile, i / shape.nCols, i % shape.nCols);
    }

    // 20260907 ZJH 重建后立即按当前放大态重新校准可见性 + 行列 stretch（此时 m_strSelected 已清空，若
    // m_bZoomed 仍是 true 也会因为找不到选中格而落到 applyZoomVisibility 里的等分兜底分支，不会残留上一轮
    // 的 stretch 配置——GridShape 封顶 3×3，两个 stretch 相关方法都只在 0..2 范围内操作，行为详见其实现处注释）
    applyZoomVisibility();

    // 20260907 ZJH 简报：超过 9 个工位时发一次，参数是工位总数（供外层提示"还有 N-9 个工位未显示"），不是超出的差值
    if (nCount > 9) emit overflow(nCount);
}

void StationGrid::showRecord(const QString& strStation, const RecordView& v) {
    // 20260907 ZJH 未知工位静默忽略（简报原话）：桥/节流器给的工位名如果因为时序问题跑到还没建格子之前
    // （或方案已经换掉、这个工位不再存在），不该让界面崩掉，静默丢弃这一条即可
    if (StationTile* pTile = m_mapTiles.value(strStation, nullptr)) pTile->view()->showRecord(v);
}

void StationGrid::setVerdict(const QString& strStation, VerdictBlock::Verdict verdict) {
    if (StationTile* pTile = m_mapTiles.value(strStation, nullptr)) pTile->setVerdict(verdict);
}

void StationGrid::setPartNo(const QString& strStation, quint64 nPartNo) {
    if (StationTile* pTile = m_mapTiles.value(strStation, nullptr)) pTile->setPartNo(nPartNo);
}

void StationGrid::setSelected(const QString& strStation) {
    if (m_strSelected == strStation) return;   // 20260907 ZJH 值没变不重复刷新
    if (StationTile* pOld = m_mapTiles.value(m_strSelected, nullptr)) pOld->setSelected(false);
    m_strSelected = strStation;
    if (StationTile* pNew = m_mapTiles.value(m_strSelected, nullptr)) pNew->setSelected(true);
    applyZoomVisibility();   // 20260907 ZJH 放大态下选中格变了，可见的那一格要跟着换
}

void StationGrid::setFrozen(const QString& strStation, bool bFrozen) {
    // 20260907 ZJH 简报原话"冻结由格内 HalconView 处理"：本类只转发，不自己维护一份冻结状态副本
    if (StationTile* pTile = m_mapTiles.value(strStation, nullptr)) pTile->view()->setFrozen(bFrozen);
}

bool StationGrid::frozen(const QString& strStation) const {
    StationTile* pTile = m_mapTiles.value(strStation, nullptr);
    return pTile ? pTile->view()->frozen() : false;   // 20260907 ZJH 未知工位视为"未冻结"，与 HalconView::m_bFrozen 缺省值一致
}

void StationGrid::clearStation(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(strStation, nullptr);
    if (!pTile) return;   // 未知工位静默忽略，同 showRecord 的约定
    pTile->view()->clear();
    // 20260907 ZJH 简报原话"判定块 Idle"：核实 VerdictBlock.h 实际枚举只有 None/Ok/Ng（无 Idle 值），"清空态"
    // 对应到迷你判定块只能是 None（灰底「--」），同 StationTile::refreshVerdictStyle 的既有映射
    pTile->setVerdict(VerdictBlock::Verdict::None);
    pTile->setPartNo(0);   // 0 → StationTile::setPartNo 显示「—」
}

void StationGrid::setZoomed(bool bZoomed) {
    if (m_bZoomed == bZoomed) return;
    m_bZoomed = bZoomed;
    applyZoomVisibility();
}

HalconView* StationGrid::view(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(strStation, nullptr);
    return pTile ? pTile->view() : nullptr;
}

void StationGrid::applyZoomVisibility() {
    // 20260907 ZJH 放大态：只留选中格可见，其余格 setVisible(false) 但不 delete——数据喂给流程（showRecord/
    // setVerdict 等）继续对隐藏格生效（简报原话"数据流继续"），用户切回非放大态时画面已经是最新的，不会有
    // "刚放大完还是旧帧"的空窗期。非放大态：全部可见，这一分支同时兜底"选中格变了/格子刚重建"两种触发场景
    StationTile* pSelected = m_mapTiles.value(m_strSelected, nullptr);
    for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {
        it.value()->setVisible(!m_bZoomed || it.key() == m_strSelected);
    }

    if (m_bZoomed && pSelected) {
        // 20260907 ZJH "放大"不该只是"其余格看不见、选中格还窝在原来那个小格子里"——把选中格所在的那一行/
        // 那一列 stretch 拉满、其余行列清零：其余格已经隐藏，空行列没有可见 widget 撑着，天然收缩到 0 大小，
        // 选中格所在的一行一列就会吃掉全部可用空间，观感上等价于"这一格被放大铺满了"，不需要另起
        // QStackedLayout 或把 widget 挪出网格重新 addWidget，纯靠 stretch 就能做到，代价最小
        const int nIdx = m_pGridLayout->indexOf(pSelected);
        int nRow = -1, nCol = -1, nRowSpan = 1, nColSpan = 1;
        m_pGridLayout->getItemPosition(nIdx, &nRow, &nCol, &nRowSpan, &nColSpan);
        for (int i = 0; i < 3; ++i) {
            m_pGridLayout->setRowStretch(i, i == nRow ? 1 : 0);
            m_pGridLayout->setColumnStretch(i, i == nCol ? 1 : 0);
        }
    } else {
        // 20260907 ZJH 非放大态，或放大态但暂时没有合法选中（比如 setStations 重建后 m_strSelected 已清空、
        // 外层还没来得及重新调 setSelected）：恢复按 gridShape 等分的缺省 stretch
        applyEqualStretch();
    }
}

void StationGrid::applyEqualStretch() {
    // 20260907 ZJH 行列 stretch 等分：GridShape 封顶 3×3（GridShape.h 文档），先把 0..2 全部清零，再只给
    // 当前工位数对应的行列数补 1——否则上一轮若是 9 格(3×3)、这一轮缩到 4 格(2×2)，第 3 行/列在 QGridLayout
    // 内部记的旧 stretch=1 会残留（空行列的 stretch 不会因为没有 item 就自动清零），凭空多出一条空白行/列，
    // 吃掉本该分给前两行两列的空间；这一逻辑同时也是 applyZoomVisibility() 从"放大态"切回来时的复位手段
    const GridShape shape = gridShape(m_mapTiles.size());
    for (int i = 0; i < 3; ++i) {
        m_pGridLayout->setRowStretch(i, 0);
        m_pGridLayout->setColumnStretch(i, 0);
    }
    for (int r = 0; r < shape.nRows; ++r) m_pGridLayout->setRowStretch(r, 1);
    for (int c = 0; c < shape.nCols; ++c) m_pGridLayout->setColumnStretch(c, 1);
}

}
