#include "StationGrid.h"
#include "GridShape.h"
#include "ImageViewPort.h"   // 20260913 ZJH H1 P3：格内视图的窄接口（不再需要 HalconView 的完整类型）
#include "Logger.h"      // 20260907 ZJH 评审修复轮 1 M1：重复工位名警告用 QZ_LOGW，写法同 HalconView.cpp 各处
#include "StationTile.h"
#include <QGridLayout>
#include <QTimer>   // 20260907 ZJH 终审 F1：放大/还原后的重适配要等布局真正重排完才做，靠 singleShot(0) 排到事件循环下一轮，见 applyZoomVisibility 末尾
#include <algorithm>

namespace quartz::ui {

StationGrid::StationGrid(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH 网格布局只 new 一次、常驻本类生命周期：QWidget::setLayout 只能调一次（再调第二次 Qt 会警告
    // "already has a layout"），setStations 重建格子时只清空/重填这一个既有 QGridLayout 的内容，不整个换新的
    m_pGridLayout = new QGridLayout(this);
    // 20260907 ZJH 评审修复轮 1 M6 订正出处：格间距 4 是设计 §2.1 给定的数字，简报 Step 2 只是转引，不是
    // 本任务凭空定的
    m_pGridLayout->setSpacing(4);
}

void StationGrid::setStations(const QStringList& lstStations, const QStringList& lstTriggerText) {
    // 20260907 ZJH 两表理论上应一一对应（简报硬约定）；防御性地取较短者为界，不越界访问，也不因为调用方
    // 传错就整个拒绝服务——同 TestParamSpecInvariants.cpp 一类"参数不变量"防御思路，宁可少画几格触发模式
    // 文本，也不要整个界面崩掉
    // 20260907 ZJH 评审修复轮 1 M7：QStringList::size() 返回 qsizetype，std::min 的结果隐式收窄进 int nCount——
    // 项目全局关了 C4244 所以不报警，但显式 static_cast 是全项目一致的风格（同类写法见 07适配层/09界面各处）
    const int nCount = static_cast<int>(std::min(lstStations.size(), lstTriggerText.size()));

    // 20260907 ZJH qDeleteAll 旧格：Qt 的 QLayout 在其管理的 widget 析构时会自动把对应 item 从布局里摘掉，
    // 不需要额外的 takeAt 循环——StationTile 析构，m_pGridLayout 里对应格子的占位也就一并没了
    qDeleteAll(m_mapTiles);
    m_mapTiles.clear();
    // 20260907 ZJH 旧选中工位名可能已经不在新表里（甚至指向一个刚被 qDeleteAll 掉的悬空指针的 key），清空
    // 避免 selected() 报一个查不到 view() 的幽灵工位名；外层如需保留选中，重建后自己重新调 setSelected
    m_strSelected.clear();

    const GridShape shape = gridShape(nCount);
    const int nPlaced = std::min(nCount, 9);   // 20260907 ZJH 简报硬指标：超过 9 个只铺前 9 个，其余不处理分页/滚动
    // 20260907 ZJH 终审 M-1：**落位下标**与遍历下标分开。原来两者是同一个 i，重名工位被下面那条 continue
    // 跳过之后，它占掉的那个网格位置就再也没人补上——4 个工位里第 2、3 重名时，实际只画 3 格却按 i=0/2/3
    // 摆，2×2 网格的右上角凭空空着一块，看起来像"有个工位没起来"。分开之后 nSlot 只在真的放进一格时才 ++，
    // 剩下的格子紧凑地往前挪，空洞消失。shape 仍按 nCount（去重**前**的工位数）算：重名是配方的输入错误，
    // 排布不该因为这个错误而在 2×2 与 1×2 之间跳来跳去，保持"方案里写了几个工位就按几个工位排布"更可预期
    int nSlot = 0;
    for (int i = 0; i < nPlaced; ++i) {
        const QString& strName = lstStations.at(i);
        // 20260907 ZJH 评审修复轮 1 M1：重复工位名——QMap::insert 对已存在的 key 会静默覆盖旧 value，覆盖前
        // 那个 StationTile 已经被 addWidget 进网格布局却再也没有指针能找到它（不会内存泄漏，qDeleteAll 时
        // 仍在 m_mapTiles.values() 之外的 QObject 子对象树里、随 StationGrid 析构一起收，但会平白占一个
        // 网格位置画一个"访问不到"的幽灵格子）。正确做法是跳过后来者：先到先得，第一个同名格子留着，
        // 后面重名的直接跳过并记一条警告，方便定位是哪份配方给出了重复工位名这种不该出现的输入
        if (m_mapTiles.contains(strName)) {
            QZ_LOGW("StationGrid", QStringLiteral("重复工位名「%1」（第 %2 个），跳过，仅保留先出现的那一格").arg(strName).arg(i));
            continue;
        }
        auto* pTile = new StationTile(strName, this);
        pTile->setHeader(lstTriggerText.at(i));
        connect(pTile, &StationTile::clicked, this, &StationGrid::tileClicked);
        connect(pTile, &StationTile::doubleClicked, this, &StationGrid::tileDoubleClicked);
        m_mapTiles.insert(strName, pTile);
        // 20260907 ZJH 终审 M-1：按 nSlot（真正落位的第几格）算行列，不是按 i（遍历到第几个名字）——见循环
        // 开头那段。shape.nCols 恒 ≥ 1（GridShape 最小 1×1），不会除零
        m_pGridLayout->addWidget(pTile, nSlot / shape.nCols, nSlot % shape.nCols);
        ++nSlot;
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

ImageViewPort* StationGrid::view(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(strStation, nullptr);
    return pTile ? pTile->view() : nullptr;
}

void StationGrid::applyZoomVisibility() {
    StationTile* pSelected = m_mapTiles.value(m_strSelected, nullptr);
    // 20260907 ZJH 评审修复轮 1 I1：可见性判据与 stretch 判据必须共用同一个布尔——原版可见性只看 m_bZoomed
    // （`!m_bZoomed || key==m_strSelected`），stretch 分支却额外判了 pSelected 是否存在，两处不一致：放大态
    // 但没有合法选中（比如 setStations 重建后 m_strSelected 已清空、外层还没来得及重新调 setSelected）时，
    // 可见性那条判据会把"没有任何一格的 key 等于空串"算成"全部不可见"，界面突然一片空白；stretch 那条判据
    // 则正确识别出没有选中、退回等分——两条判据各判各的，各自"正确"，合起来却让用户看见空白网格却摸不着
    // 头脑。收窄成一个共享判据：没有合法选中时，放大态退化成"看起来和非放大态一样"（全部可见 + 等分
    // stretch），而不是格子集体消失，直到外层真正调用 setSelected 才收窄到一格
    const bool bHideOthers = m_bZoomed && pSelected;
    for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {
        it.value()->setVisible(!bHideOthers || it.key() == m_strSelected);
    }

    if (bHideOthers) {
        // 20260907 ZJH "放大"不该只是"其余格看不见、选中格还窝在原来那个小格子里"——把选中格所在的那一行/
        // 那一列 stretch 拉满、其余行列清零：其余格已经隐藏，空行列没有可见 widget 撑着，天然收缩到 0 大小，
        // 选中格所在的一行一列就会吃掉全部可用空间，观感上等价于"这一格被放大铺满了"，不需要另起
        // QStackedLayout 或把 widget 挪出网格重新 addWidget，纯靠 stretch 就能做到，代价最小
        const int nIdx = m_pGridLayout->indexOf(pSelected);
        // 20260907 ZJH 评审修复轮 1 M2：indexOf 理论上不该返回 -1（pSelected 来自 m_mapTiles，本类唯一的
        // 插入路径 setStations 里每个 tile 都紧跟着 addWidget 进同一个 m_pGridLayout），但"理论上不该"不等于
        // "写死可以不判"——getItemPosition 对 -1 的行为是未文档化的越界查询，防御性地判一下，异常时退回等分
        // 兜底，好过带着一个无效行列号继续往下算出更离谱的 stretch
        if (nIdx < 0) { applyEqualStretch(); return; }
        int nRow = -1, nCol = -1, nRowSpan = 1, nColSpan = 1;
        m_pGridLayout->getItemPosition(nIdx, &nRow, &nCol, &nRowSpan, &nColSpan);
        for (int i = 0; i < 3; ++i) {
            m_pGridLayout->setRowStretch(i, i == nRow ? 1 : 0);
            m_pGridLayout->setColumnStretch(i, i == nCol ? 1 : 0);
        }
    } else {
        // 20260907 ZJH 非放大态，或放大态但没有合法选中（上面 bHideOthers 已收窄判据）：恢复按 gridShape
        // 等分的缺省 stretch
        applyEqualStretch();
    }

    // 20260907 ZJH 终审 F1（双击放大后图像被拉伸变形）：格子的**宽高比**在放大/还原这一刻会变（1×2 的一格
    // 是扁的，铺满整个网格区之后接近正方；2×3 更明显），而 HalconView 的 resizeEvent 在 m_bPartValid 为真时
    // 走的是"保持用户在意的可视矩形不变、只换显示尺寸"那一支（HalconView.cpp resizeEvent 内注释原文），
    // 它会原样保留放大之前那个按旧宽高比 fit 出来的 part —— 同一块图像范围被塞进一个宽高比不同的窗口里，
    // 看起来就是横向或纵向被拉长。HalconView::mouseDoubleClickEvent 里那句 fitToWindow() 帮不上忙：双击是
    // 先于布局重排发生的，它拿的还是旧几何。
    // 正确的时机只能是"布局真的重排完之后"——setVisible / setRowStretch 都只是向 Qt 投一个 LayoutRequest，
    // 本函数返回时格子的 geometry 一个都还没变。singleShot(0) 把重适配排到事件循环下一轮，那时 resizeEvent
    // 已经跑过、控件是新尺寸了，再 fitToWindow() 就是按新宽高比重新居中，不再变形。
    // 上下文对象传 this：本控件先于定时器析构时 Qt 自动断开，不会回调到悬空指针上。
    // 放大态只适配可见的那一格（其余格已 setVisible(false)，此刻 fit 到的是一个尚未生效的尺寸，白做且可能
    // 按 0 尺寸算出无意义的 part）；还原态所有格都要适配——它们全都从"独占整块"缩回各自的小格子
    const bool bZoomedNow = bHideOthers;
    QTimer::singleShot(0, this, [this, bZoomedNow] {
        for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {
            if (bZoomedNow && it.key() != m_strSelected) continue;   // 放大态：跳过被隐藏的格
            it.value()->view()->fitToWindow();   // 20260907 ZJH 按此刻的真实控件尺寸重新居中适配；无帧时它自己会在开头返回，无副作用
        }
    });
}

void StationGrid::applyEqualStretch() {
    // 20260907 ZJH 行列 stretch 等分：GridShape 封顶 3×3（GridShape.h 文档），先把 0..2 全部清零，再只给
    // 当前工位数对应的行列数补 1——否则上一轮若是 9 格(3×3)、这一轮缩到 4 格(2×2)，第 3 行/列在 QGridLayout
    // 内部记的旧 stretch=1 会残留（空行列的 stretch 不会因为没有 item 就自动清零），凭空多出一条空白行/列，
    // 吃掉本该分给前两行两列的空间；这一逻辑同时也是 applyZoomVisibility() 从"放大态"切回来时的复位手段
    // 20260907 ZJH 评审修复轮 1 M7：QMap::size() 同样返回 qsizetype，显式收窄，风格同上面 setStations 的 nCount
    const GridShape shape = gridShape(static_cast<int>(m_mapTiles.size()));
    for (int i = 0; i < 3; ++i) {
        m_pGridLayout->setRowStretch(i, 0);
        m_pGridLayout->setColumnStretch(i, 0);
    }
    for (int r = 0; r < shape.nRows; ++r) m_pGridLayout->setRowStretch(r, 1);
    for (int c = 0; c < shape.nCols; ++c) m_pGridLayout->setColumnStretch(c, 1);
}

}
