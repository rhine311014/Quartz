#include "StationGrid.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "GridShape.h"
#include "ImageViewPort.h"   // 20260913 ZJH H1 P3：格内视图的窄接口（不再需要 HalconView 的完整类型）
#include "Logger.h"      // 20260907 ZJH 评审修复轮 1 M1：重复工位名警告用 QZ_LOGW，写法同 HalconView.cpp 各处
#include "StationPager.h"   // 20260915 ZJH M8-T3 第二刀：分页判据
#include "StationTile.h"
#include "ElidedChip.h"   // 20261007 ZJH P2-5b 过滤条的文字
#include "IconNames.h"   // 20261028 ZJH P3-b：翻页按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include <QGridLayout>
#include <QHBoxLayout>   // 20260915 ZJH 翻页条
#include <QLabel>
#include <QPushButton>
#include <QToolButton>   // 20261011 ZJH Q3-T6：格子上的「改模板」（用例按它）
#include <QVBoxLayout>
#include <QTimer>   // 20260907 ZJH 终审 F1：放大/还原后的重适配要等布局真正重排完才做，靠 singleShot(0) 排到事件循环下一轮，见 applyZoomVisibility 末尾
#include <algorithm>

namespace quartz::ui {

// 20261031 ZJH 构造：外层竖排依次是过滤条、翻页条、格子宿主，过滤条与翻页条缺省藏着
StationGrid::StationGrid(QWidget* pParent) : QWidget(pParent) {
    // 20260915 ZJH M8-T3 第二刀（U-15）：外层竖排 = 翻页条（>1 页才显示）+ 格子宿主。网格布局挂在宿主上，仍只 new 一次
    // （QWidget::setLayout 只能调一次，再调 Qt 会警告 "already has a layout"），翻页/重建只清空、重填它的内容
    auto* pOuter = new QVBoxLayout(this);
    m_pOuter = pOuter;   // 20261007 ZJH P2-5b 记下：挂提示条时插到最上面
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 外层不留边
    pOuter->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    // 20261007 ZJH P2-5b FCPI 过滤条：「只显示 WS1（PLC 切换显示）」+「显示全部」（滤着才显示）
    m_pFilterBar = new QWidget(this);
    auto* pFilterLay = new QHBoxLayout(m_pFilterBar);                   // 20261031 ZJH 过滤条横排：说明文字 + 「显示全部」
    pFilterLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    m_pLblFilter = new ElidedChip(m_pFilterBar);                        // 20261031 ZJH 「只显示 …」说明，会让路
    auto* pBtnShowAll = new QPushButton(tr("显示全部"), m_pFilterBar);      // 20261031 ZJH 清过滤的按钮
    pFilterLay->addWidget(m_pLblFilter, 1);  // 20261031 ZJH 说明占满剩余宽度
    pFilterLay->addWidget(pBtnShowAll);      // 20261031 ZJH 按钮贴右
    m_pFilterBar->hide();                    // 20261031 ZJH 不滤着时藏起
    pOuter->addWidget(m_pFilterBar);         // 20261031 ZJH 过滤条在外层最上面（提示条之下）
    // 20261007 ZJH 点「显示全部」：清过滤并告诉外层（FCPI 的当前索引回 0）
    connect(pBtnShowAll, &QPushButton::clicked, this, [this] {
        setDisplayFilter({}, QString());     // 20261031 ZJH 清掉过滤，所有工位重新铺
        emit showAllRequested();             // 20261031 ZJH 告诉外层用户要看全部
    });
    m_pPagerBar = new QWidget(this);         // 20261031 ZJH 翻页条，超过一页才显示
    auto* pPagerLay = new QHBoxLayout(m_pPagerBar);                    // 20261031 ZJH 翻页条横排：上一页、页码、下一页
    pPagerLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    m_pBtnPrev = new QPushButton(tr("上一页"), m_pPagerBar);                       // 20261028 ZJH P3-b：字里去掉了 ◀
    m_pBtnPrev->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));    // 20261028 ZJH P3-b：左箭头图标（原字前的 ◀）
    m_pBtnNext = new QPushButton(tr("下一页"), m_pPagerBar);                       // 20261028 ZJH P3-b：字里去掉了 ▶
    m_pBtnNext->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));   // 20261028 ZJH P3-b：右箭头图标（原字后的 ▶）
    m_pBtnNext->setLayoutDirection(Qt::RightToLeft);                              // 20261028 ZJH 图标摆在字右边（同原来 ▶ 在字后）
    m_pLblPage = new QLabel(m_pPagerBar);  // 20261031 ZJH 页码「第 N / M 页」
    m_pLblPage->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示
    pPagerLay->addWidget(m_pBtnPrev);          // 20261031 ZJH 上一页贴左
    pPagerLay->addStretch(1);                  // 20261031 ZJH 弹簧把页码推到中间
    pPagerLay->addWidget(m_pLblPage);          // 20261031 ZJH 页码居中
    pPagerLay->addStretch(1);                  // 20261031 ZJH 弹簧把下一页推到右边
    pPagerLay->addWidget(m_pBtnNext);          // 20261031 ZJH 下一页贴右
    m_pPagerBar->hide();                       // 20261031 ZJH 只有一页时藏着
    pOuter->addWidget(m_pPagerBar);            // 20261031 ZJH 翻页条放在过滤条下面
    auto* pHost = new QWidget(this);           // 20261031 ZJH 格子宿主，网格布局挂在它上面
    m_pGridLayout = new QGridLayout(pHost);    // 20261031 ZJH 网格布局只建这一次，之后只清空重填
    // 20260907 ZJH 评审修复轮 1 M6 订正出处：格间距 4 是设计 §2.1 给定的数字，简报 Step 2 只是转引，不是本任务凭空定的
    m_pGridLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pOuter->addWidget(pHost, 1);                     // 20261031 ZJH 宿主吃掉其余全部高度
    connect(m_pBtnPrev, &QPushButton::clicked, this, [this] { setPage(m_nPage - 1); });  // 20261031 ZJH 上一页：页号减一（越界由 setPage 夹住）
    connect(m_pBtnNext, &QPushButton::clicked, this, [this] { setPage(m_nPage + 1); });  // 20261031 ZJH 下一页：页号加一（越界由 setPage 夹住）
}

// 20261031 ZJH 一个工位一格地重建（setTiles 的特例）
void StationGrid::setStations(const QStringList& lstStations, const QStringList& lstTriggerText) {
    // 20260907 ZJH 两表理论上应一一对应（简报硬约定）；防御性地取较短者为界，不越界访问，也不因为调用方
    // 传错就整个拒绝服务——宁可少画几格触发模式文本，也不要整个界面崩掉
    const int nCount = static_cast<int>(std::min(lstStations.size(), lstTriggerText.size()));
    QVector<GridTile> vecTiles;   // 20261026 ZJH P2-e2：一个工位一格（键 = 工位名）
    for (int i = 0; i < nCount; ++i) vecTiles.push_back(GridTile{lstStations.at(i), lstStations.at(i), QString(), lstTriggerText.at(i)});   // 20261026 ZJH 键 = 工位、画主帧
    setTiles(vecTiles);   // 20261026 ZJH 同一条建格子的路
}

// 20261031 ZJH 按格子规划重建全部格子：删旧格、建新格、收别名，回到第一页
void StationGrid::setTiles(const QVector<GridTile>& vecTiles) {
    // 20260907 ZJH qDeleteAll 旧格：QLayout 在其管理的 widget 析构时会自动把对应 item 从布局里摘掉，不需要 takeAt 循环。
    // 这是唯一销毁格子的地方，调用方（换方案）在此之前已把工位停掉——没有实况在画的视图，销毁是安全的
    qDeleteAll(m_mapTiles);
    m_mapTiles.clear();  // 20261031 ZJH 格子表随之清空
    // 20260907 ZJH 旧选中工位名可能已经不在新表里，清空避免 selected() 报一个查不到 view() 的幽灵工位名；
    // 外层如需保留选中，重建后自己重新调 setSelected
    m_strSelected.clear();
    m_lstStations.clear();      // 20261031 ZJH 工位表重来
    m_lstTrigger.clear();       // 20261031 ZJH 触发模式表重来
    m_mapTileStation.clear();   // 20261026 ZJH P2-e2 格子归属也重来
    m_mapAlias.clear();         // 20261026 ZJH P2-e2b 别名也重来
    m_mapTileAliases.clear();   // 20261031 ZJH 合格格的别名表也重来
    // 20260915 ZJH M8-T3 第二刀：每个工位各建一格常驻（跨页），翻页只重排显隐。重名工位先到先得，后面重名的跳过并记警告
    // （评审修复轮 1 M1：QMap::insert 对已存在的 key 会静默覆盖，覆盖前那格再也没有指针能找到它）
    for (qsizetype i = 0; i < vecTiles.size(); ++i) {
        const GridTile& tile = vecTiles.at(i);   // 20261026 ZJH P2-e2 这一格
        const QString& strName = tile.strKey;    // 20261026 ZJH 格子键
        if (m_mapTiles.contains(strName)) {      // 20261031 ZJH 这个键已经有一格：重名
            QZ_LOGW("StationGrid", QStringLiteral("重复工位名「%1」（第 %2 个），跳过，仅保留先出现的那一格").arg(strName).arg(i));  // 20261031 ZJH 记警告，后到的这一格不建
            continue;
        }
        auto* pTile = new StationTile(strName, this);                    // 20261031 ZJH 建这一格，父对象是本网格
        if (tile.strTitle.isEmpty()) pTile->setHeader(tile.strHeader);   // 20261026 ZJH 「键 · 触发」
        else pTile->setTitle(tile.strTitle);                               // 20261026 ZJH P2-e2b 合格格：整句
        pTile->hide();   // 摆进网格时再显示
        connect(pTile, &StationTile::clicked, this, &StationGrid::tileClicked);                   // 20261031 ZJH 单击转发
        connect(pTile, &StationTile::doubleClicked, this, &StationGrid::tileDoubleClicked);       // 20261031 ZJH 双击转发
        connect(pTile, &StationTile::popOutRequested, this, &StationGrid::tilePopOutRequested);   // 20260915 ZJH M8-T3 第二刀
        connect(pTile, &StationTile::templateEditRequested, this, &StationGrid::tileTemplateEditRequested);   // 20261011 ZJH Q3-T6
        m_mapTiles.insert(strName, pTile);   // 20261026 ZJH 「改模板」露不露在下面别名收齐之后按格子连同别名摆（评审 M10：原来这里先摆一遍是白摆）
        m_lstStations << strName;            // 20261031 ZJH 记进全部工位表（跨页）
        m_lstTrigger << tile.strHeader;      // 20261031 ZJH 记下这一格的触发模式文字
        if (!tile.strStation.isEmpty() && tile.strStation != strName) m_mapTileStation.insert(strName, tile.strStation);   // 20261026 ZJH P2-e2 副格记归属
        // 20261026 ZJH P2-e2b 别名（已经是别的格子键的、已归别处的不收）
        for (const QString& strAlias : tile.lstAlias) {
            if (strAlias == strName || m_mapAlias.contains(strAlias)) continue;   // 20261026 ZJH 是自己 / 已归别格
            m_mapAlias.insert(strAlias, strName);    // 20261026 ZJH 别名 → 格子键
            m_mapTileAliases[strName] << strAlias;   // 20261026 ZJH 格子键 → 别名
        }
    }
    // 20261026 ZJH P2-e2b 别名正好也是一格的键（方案里同名的怪情况）：格子优先，别名作废
    for (auto it = m_mapAlias.begin(); it != m_mapAlias.end();) {
        if (m_mapTiles.contains(it.key())) {                     // 20261026 ZJH 它自己有一格
            m_mapTileAliases[it.value()].removeAll(it.key());    // 20261026 ZJH 从合格格的别名里摘掉
            it = m_mapAlias.erase(it);                           // 20261026 ZJH 别名作废
        } else {    // 20261031 ZJH 别名不是格子键：留着看下一个
            ++it;   // 20261026 ZJH 留着
        }
    }
    for (auto it = m_mapTiles.cbegin(); it != m_mapTiles.cend(); ++it) it.value()->setTemplateButtonVisible(templateShownFor(it.key()));   // 20261026 ZJH P2-e2b「改模板」按格子连同别名摆
    m_nPage = 0;  // 20261031 ZJH 重建后从第一页铺
    layoutPage();  // 20261031 ZJH 把第一页摆进网格
}

// 20261031 ZJH 把当前页的格子按行列摆进网格，其余摘出并隐藏，刷新翻页条
void StationGrid::layoutPage() {
    // 20260915 ZJH M8-T3 第二刀：先把所有格子从网格里摘出并隐藏，再把这一页的按行列摆回去。removeWidget 只摘布局项，
    // 部件与它的 HALCON 窗口原地不动——这正是不销毁的意义
    for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {
        m_pGridLayout->removeWidget(it.value());  // 20261031 ZJH 只摘布局项，部件不销毁
        it.value()->hide();                       // 20261031 ZJH 先一律藏起，摆回本页时再按放大态显示
    }
    const QStringList lstPage = stationsOnPage(visibleStations(), m_nPage);   // 20261007 ZJH P2-5b 按过滤之后的工位分页
    // 20260915 ZJH 行列按**这一页**的工位数算：最后一页只剩 3 个就排 2×2，不留 6 个空格
    const GridShape shape = gridShape(static_cast<int>(lstPage.size()));
    int nSlot = 0;              // 20261031 ZJH 当前摆到第几个位置
    for (const QString& strName : lstPage) {  // 20261031 ZJH 逐个本页的格子
        StationTile* pTile = m_mapTiles.value(strName, nullptr);                     // 20261031 ZJH 按键找格子
        if (!pTile) continue;   // 重名被跳过的那个
        m_pGridLayout->addWidget(pTile, nSlot / shape.nCols, nSlot % shape.nCols);   // shape.nCols 恒 ≥ 1，不会除零
        pTile->setSelected(strName == m_strSelected);  // 20261031 ZJH 选中的那一格画选中外框
        ++nSlot;                // 20261031 ZJH 下一个位置
    }
    // 20260907 ZJH 按当前放大态校准可见性 + 行列 stretch（本页的格子在这里 show；选中格不在本页时落到等分兜底分支）
    applyZoomVisibility();
    const int nPages = pageCount();  // 20261031 ZJH 过滤之后的总页数
    m_pPagerBar->setVisible(nPages > 1);  // 20261031 ZJH 超过一页才显示翻页条
    m_pLblPage->setText(pageLabel(m_nPage, nPages));  // 20261031 ZJH 页码文字
    m_pBtnPrev->setEnabled(m_nPage > 0);              // 20261031 ZJH 不在第一页才能往前翻
    m_pBtnNext->setEnabled(m_nPage < nPages - 1);     // 20261031 ZJH 不在最后一页才能往后翻
    emit pageChanged(m_nPage, nPages);                // 20261031 ZJH 通知外层这一页重建完了（外层据此回放缓存）
}

// 20261031 ZJH 过滤之后要铺的格子键（保持原顺序）
QStringList StationGrid::visibleStations() const {
    if (m_lstFilter.isEmpty()) return m_lstStations;   // 20261007 ZJH 没过滤：全部
    QStringList lst;                                   // 20261007 ZJH 按原顺序留下过滤里的
    for (const QString& s : m_lstStations) {                   // 20261031 ZJH 逐个格子
        bool bKeep = m_lstFilter.contains(stationOfTile(s));   // 20261026 ZJH P2-e2 按格子归属的工位滤（一个工位的几格一起留）
        for (const QString& strAlias : m_mapTileAliases.value(s)) bKeep = bKeep || m_lstFilter.contains(strAlias);   // 20261026 ZJH P2-e2b 合格格：滤着它的别名也留
        if (bKeep) lst << s;  // 20261031 ZJH 留下的才加
    }
    return lst;                                        // 20261007 ZJH 交回
}

// 20261031 ZJH 格子归哪个工位
QString StationGrid::stationOfTile(const QString& strKey) const {
    return m_mapTileStation.value(strKey, strKey);   // 20261026 ZJH 副格交它的工位；其余键就是工位名
}

// 20261031 ZJH 名字换成格子键
QString StationGrid::tileOfStation(const QString& strName) const {
    if (m_mapTiles.contains(strName)) return strName;   // 20261026 ZJH 就是格子键
    return m_mapAlias.value(strName, strName);          // 20261026 ZJH 别名 → 合格格；不认得的原样
}

// 20261031 ZJH 换某一格标题条的整句
void StationGrid::setTileTitle(const QString& strKey, const QString& strTitle) {
    if (StationTile* pTile = m_mapTiles.value(tileOfStation(strKey), nullptr)) pTile->setTitle(strTitle);   // 20261026 ZJH 未知静默忽略
}

// 20261031 ZJH 某一格标题条此刻的全文
QString StationGrid::tileTitle(const QString& strKey) const {
    const StationTile* pTile = m_mapTiles.value(tileOfStation(strKey), nullptr);  // 20261031 ZJH 按名字找格子（别名认合格格）
    return pTile ? pTile->title() : QString();   // 20261026 ZJH 没有这一格 = 空
}

// 20261031 ZJH 这一格的「改模板」改谁
QString StationGrid::templateStationOf(const QString& strKey, const QString& strPreferred) const {
    if (m_setTplStations.contains(strPreferred)) return strPreferred;   // 20261026 ZJH 想改的那个有条目
    const QString strTile = tileOfStation(strKey);                     // 20261026 ZJH 格子键
    if (m_setTplStations.contains(strTile)) return strTile;             // 20261026 ZJH 格子键有
    for (const QString& strAlias : m_mapTileAliases.value(strTile)) {   // 20261031 ZJH 再看这一格的别名
        if (m_setTplStations.contains(strAlias)) return strAlias;       // 20261026 ZJH 第一个有条目的别名
    }
    return strPreferred;   // 20261026 ZJH 都没有：照想改的（按钮本来就不该露）
}

// 20261031 ZJH 这一格露不露「改模板」
bool StationGrid::templateShownFor(const QString& strKey) const {
    if (m_setTplStations.contains(strKey)) return true;   // 20261026 ZJH 格子键自己有模板
    for (const QString& strAlias : m_mapTileAliases.value(strKey)) {  // 20261031 ZJH 合格格再看它的别名
        if (m_setTplStations.contains(strAlias)) return true;   // 20261026 ZJH P2-e2b 合格格：别名有模板也露
    }
    return false;  // 20261031 ZJH 都没有模板：不露
}

// 20261031 ZJH 某个工位在网格里的几格（按网格顺序）
QStringList StationGrid::tilesOfStation(const QString& strStation) const {
    if (m_mapAlias.contains(strStation)) return {m_mapAlias.value(strStation)};   // 20261026 ZJH P2-e2b 别名：它的合格格
    QStringList lst;   // 20261026 ZJH 这个工位的几格
    for (const QString& strKey : m_lstStations) {                 // 20261031 ZJH 逐个格子看归属
        if (stationOfTile(strKey) == strStation) lst << strKey;   // 20261026 ZJH 归它的
    }
    return lst;   // 20261026 ZJH 交回（网格顺序）
}

// 20261031 ZJH 在网格上方挂一条横条（只挂一次）
void StationGrid::setTopStrip(QWidget* pStrip) {
    if (!pStrip || !m_pOuter) return;     // 20261007 ZJH 防御
    pStrip->setParent(this);              // 20261007 ZJH 归本类
    m_pOuter->insertWidget(0, pStrip);    // 20261007 ZJH 最上面
}

// 20261031 ZJH 设显示过滤：只铺这些工位，滤着时露出过滤条，回到第一页重排
void StationGrid::setDisplayFilter(const QStringList& lstOnly, const QString& strTitle) {
    m_lstFilter = lstOnly;                                                               // 20261007 ZJH 记下
    m_pFilterBar->setVisible(!lstOnly.isEmpty());                                         // 20261007 ZJH 滤着才显示过滤条
    m_pLblFilter->setChipText(tr("只显示 %1（PLC 切换显示）").arg(strTitle.isEmpty() ? lstOnly.join(tr("、")) : strTitle));   // 20261007 ZJH 说明
    m_nPage = 0;                                                                         // 20261007 ZJH 从第一页铺
    layoutPage();                                                                        // 20261007 ZJH 重排（格子不销毁）
}

// 20261031 ZJH 这一格在不在当前页
bool StationGrid::onCurrentPage(const QString& strStation) const {
    const int nIdx = static_cast<int>(visibleStations().indexOf(strStation));   // 20261007 ZJH P2-5b 过滤之后的下标（被滤掉的 −1 = 不在本页）
    return nIdx >= 0 && pageOfIndex(nIdx) == m_nPage;  // 20261031 ZJH 在过滤后的表里且落在当前页
}

// 20261031 ZJH 翻到某一页（夹进有效范围），页号变了才重排
void StationGrid::setPage(int nPage) {
    const int nClamped = clampPage(nPage, static_cast<int>(visibleStations().size()));   // 20261007 ZJH P2-5b 按过滤之后的工位数
    if (nClamped == m_nPage) return;  // 20261031 ZJH 没变：不重排
    m_nPage = nClamped;               // 20261031 ZJH 记下新页号
    layoutPage();                     // 20261031 ZJH 按新页重排格子
}

// 20261031 ZJH 总页数（至少 1）
int StationGrid::pageCount() const {
    return pageCountFor(static_cast<int>(visibleStations().size()));   // 20261007 ZJH P2-5b 按过滤之后的工位数
}

// 20261031 ZJH 某个工位的格子在第几页，不在表里返回 -1
int StationGrid::pageOfStation(const QString& strStation) const {
    const int nIdx = static_cast<int>(visibleStations().indexOf(tileOfStation(strStation)));   // 20261007 ZJH P2-5b 被滤掉的 −1（20261026 ZJH P2-e2b 别名认合格格）
    return nIdx < 0 ? -1 : pageOfIndex(nIdx);  // 20261031 ZJH 没找到交 -1，否则换算成页号
}

// 20261031 ZJH 当前页上的格子键
QStringList StationGrid::currentPageStations() const {
    return stationsOnPage(visibleStations(), m_nPage);   // 20261007 ZJH P2-5b 按过滤之后的工位
}

// 20261031 ZJH 把一条记录喂给对应那一格的视图
void StationGrid::showRecord(const QString& strStation, const RecordView& v) {
    // 20260907 ZJH 未知工位静默忽略（简报原话）：桥/节流器给的工位名如果因为时序问题跑到还没建格子之前
    // （或方案已经换掉、这个工位不再存在），不该让界面崩掉，静默丢弃这一条即可
    if (StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr)) pTile->view()->showRecord(v);   // 20261026 ZJH P2-e2b 别名认合格格
}

// 20261031 ZJH 设某一格的迷你判定块，未知工位静默忽略
void StationGrid::setVerdict(const QString& strStation, VerdictBlock::Verdict verdict) {
    if (StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr)) pTile->setVerdict(verdict);  // 20261031 ZJH 名字先换成格子键
}

// 20261031 ZJH 设某一格的件号，未知工位静默忽略
void StationGrid::setPartNo(const QString& strStation, quint64 nPartNo) {
    if (StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr)) pTile->setPartNo(nPartNo);  // 20261031 ZJH 名字先换成格子键
}

// 20261031 ZJH 选中一格：在别页就先翻过去，再换外框，放大态下换可见格
void StationGrid::setSelected(const QString& strName) {
    const QString strStation = tileOfStation(strName);   // 20261026 ZJH P2-e2b 选别名 = 选它的合格格
    // 20260915 ZJH M8-T3 第二刀：选中的工位在别的页上 → 先翻过去（左栏点第 11 个工位，画面就该翻到第二页）。
    // 这一段放在"值没变就返回"之前：用户按「下一页」看完别的页、再在左栏点一下**当前**这个工位，也该把它那一页翻回来
    // （真机上就是这么点的，早退了就一动不动）。
    // rebuildPage 会给它补上外框、并发 pageChanged 让外层回放缓存
    if (!strStation.isEmpty() && !onCurrentPage(strStation)) {
        const int nPage = pageOfStation(strStation);  // 20261031 ZJH 它在第几页
        if (nPage >= 0) {  // 20261031 ZJH 找得到才翻
            if (StationTile* pOld = m_mapTiles.value(m_strSelected, nullptr)) pOld->setSelected(false);  // 20261031 ZJH 旧选中的那一格去掉外框
            m_strSelected = strStation;               // 20261031 ZJH 记下新选中
            m_nPage = nPage;  // 20261031 ZJH 翻到它那一页
            layoutPage();   // 里面按 m_strSelected 补外框
            return;         // 20261031 ZJH 翻页重排已处理完外框与可见性
        }
    }
    if (m_strSelected == strStation) return;   // 20260907 ZJH 值没变不重复刷新
    if (StationTile* pOld = m_mapTiles.value(m_strSelected, nullptr)) pOld->setSelected(false);  // 20261031 ZJH 旧选中的那一格去掉外框
    m_strSelected = strStation;                // 20261031 ZJH 记下新选中
    if (StationTile* pNew = m_mapTiles.value(m_strSelected, nullptr)) pNew->setSelected(true);   // 20261031 ZJH 新选中的那一格画外框
    applyZoomVisibility();   // 20260907 ZJH 放大态下选中格变了，可见的那一格要跟着换
}

// 20261031 ZJH 冻结 / 解冻某一格的视图
void StationGrid::setFrozen(const QString& strStation, bool bFrozen) {
    // 20260907 ZJH 简报原话"冻结由格内 HalconView 处理"：本类只转发，不自己维护一份冻结状态副本
    if (StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr)) pTile->view()->setFrozen(bFrozen);
}

// 20261031 ZJH 某一格是否冻结
bool StationGrid::frozen(const QString& strStation) const {
    StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr);  // 20261031 ZJH 名字先换成格子键
    return pTile ? pTile->view()->frozen() : false;   // 20260907 ZJH 未知工位视为"未冻结"，与 HalconView::m_bFrozen 缺省值一致
}

// 20261031 ZJH 清空某一格：视图清图、判定回到「--」、件号回到「—」
void StationGrid::clearStation(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr);  // 20261031 ZJH 名字先换成格子键
    if (!pTile) return;   // 未知工位静默忽略，同 showRecord 的约定
    pTile->view()->clear();  // 20261031 ZJH 清掉视图里的图与叠加
    // 20260907 ZJH 简报原话"判定块 Idle"：核实 VerdictBlock.h 实际枚举只有 None/Ok/Ng（无 Idle 值），"清空态"
    // 对应到迷你判定块只能是 None（灰底「--」），同 StationTile::refreshVerdictStyle 的既有映射
    pTile->setVerdict(VerdictBlock::Verdict::None);
    pTile->setPartNo(0);   // 0 → StationTile::setPartNo 显示「—」
}

// 20261031 ZJH 切放大态，值变了才重算可见性
void StationGrid::setZoomed(bool bZoomed) {
    if (m_bZoomed == bZoomed) return;  // 20261031 ZJH 没变：不重算
    m_bZoomed = bZoomed;               // 20261031 ZJH 记下放大态
    applyZoomVisibility();             // 20261031 ZJH 按新状态重算可见格与行列比例
}

// 20261031 ZJH 某个工位那一格的视图，没有返回空
ImageViewPort* StationGrid::view(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr);   // 20261026 ZJH P2-e2b 别名认合格格
    return pTile ? pTile->view() : nullptr;  // 20261031 ZJH 有这一格交它的视图
}

// 20261031 ZJH 按放大态与选中重算每格可见性与行列比例，并排一次重适配
void StationGrid::applyZoomVisibility() {
    StationTile* pSelected = m_mapTiles.value(m_strSelected, nullptr);  // 20261031 ZJH 当前选中的格子（没有 = 空）
    // 20260907 ZJH 评审修复轮 1 I1：可见性判据与 stretch 判据必须共用同一个布尔——原版可见性只看 m_bZoomed
    // （`!m_bZoomed || key==m_strSelected`），stretch 分支却额外判了 pSelected 是否存在，两处不一致：放大态
    // 但没有合法选中（比如 setStations 重建后 m_strSelected 已清空、外层还没来得及重新调 setSelected）时，
    // 可见性那条判据会把"没有任何一格的 key 等于空串"算成"全部不可见"，界面突然一片空白；stretch 那条判据
    // 则正确识别出没有选中、退回等分——两条判据各判各的，各自"正确"，合起来却让用户看见空白网格却摸不着
    // 头脑。收窄成一个共享判据：没有合法选中时，放大态退化成"看起来和非放大态一样"（全部可见 + 等分
    // stretch），而不是格子集体消失，直到外层真正调用 setSelected 才收窄到一格
    const bool bHideOthers = m_bZoomed && pSelected;
    // 20260915 ZJH M8-T3 第二刀：不在当前页的格子一律隐藏（它们不在网格里，只是常驻等下一页）
    for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {
        it.value()->setVisible(onCurrentPage(it.key()) && (!bHideOthers || it.key() == m_strSelected));  // 20261031 ZJH 在当前页，且不是放大态或就是选中格，才显示
    }

    // 20261031 ZJH 放大态且有合法选中：选中格所在的行列吃满空间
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
        int nRow = -1, nCol = -1, nRowSpan = 1, nColSpan = 1;  // 20261031 ZJH 选中格所在的行、列与跨度
        m_pGridLayout->getItemPosition(nIdx, &nRow, &nCol, &nRowSpan, &nColSpan);  // 20261031 ZJH 查出选中格在网格里的行列
        for (int i = 0; i < 3; ++i) {  // 20261031 ZJH 网格封顶 3 行 3 列
            m_pGridLayout->setRowStretch(i, i == nRow ? 1 : 0);                    // 20261031 ZJH 只有选中格那一行拉伸
            m_pGridLayout->setColumnStretch(i, i == nCol ? 1 : 0);                 // 20261031 ZJH 只有选中格那一列拉伸
        }
    } else {  // 20261031 ZJH 不放大或没有合法选中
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
    QTimer::singleShot(0, this, [this, bZoomedNow] {  // 20261031 ZJH 排到事件循环下一轮，布局已按新尺寸重排
        for (auto it = m_mapTiles.constBegin(); it != m_mapTiles.constEnd(); ++it) {  // 20261031 ZJH 逐格看要不要重适配
            if (!onCurrentPage(it.key())) continue;   // 20260915 ZJH 不在本页的格子隐藏着，尺寸没意义
            if (bZoomedNow && it.key() != m_strSelected) continue;   // 放大态：跳过被隐藏的格
            it.value()->view()->fitToWindow();   // 20260907 ZJH 按此刻的真实控件尺寸重新居中适配；无帧时它自己会在开头返回，无副作用
        }
    });
}

// 20261031 ZJH 行列比例按本页格子数等分，先把 3 行 3 列全部清零
void StationGrid::applyEqualStretch() {
    // 20260907 ZJH 行列 stretch 等分：GridShape 封顶 3×3（GridShape.h 文档），先把 0..2 全部清零，再只给
    // 当前工位数对应的行列数补 1——否则上一轮若是 9 格(3×3)、这一轮缩到 4 格(2×2)，第 3 行/列在 QGridLayout
    // 内部记的旧 stretch=1 会残留（空行列的 stretch 不会因为没有 item 就自动清零），凭空多出一条空白行/列，
    // 吃掉本该分给前两行两列的空间；这一逻辑同时也是 applyZoomVisibility() 从"放大态"切回来时的复位手段
    // 20260907 ZJH 评审修复轮 1 M7：QMap::size() 同样返回 qsizetype，显式收窄，风格同上面 setStations 的 nCount
    const GridShape shape = gridShape(static_cast<int>(currentPageStations().size()));   // 20260915 ZJH 按本页的格子数等分
    for (int i = 0; i < 3; ++i) {  // 20261031 ZJH 网格封顶 3 行 3 列
        m_pGridLayout->setRowStretch(i, 0);  // 20261031 ZJH 行比例清零
        m_pGridLayout->setColumnStretch(i, 0);  // 20261031 ZJH 列比例清零
    }
    for (int r = 0; r < shape.nRows; ++r) m_pGridLayout->setRowStretch(r, 1);  // 20261031 ZJH 本页用到的行等分
    for (int c = 0; c < shape.nCols; ++c) m_pGridLayout->setColumnStretch(c, 1);  // 20261031 ZJH 本页用到的列等分
}

// 20261011 ZJH Q3-T6「改模板」
void StationGrid::setTemplateStations(const QSet<QString>& setStations) {
    m_setTplStations = setStations;   // 20261011 ZJH 记下（格子重建时照它摆）
    for (auto it = m_mapTiles.cbegin(); it != m_mapTiles.cend(); ++it) it.value()->setTemplateButtonVisible(templateShownFor(it.key()));   // 20261026 ZJH P2-e2b 连同别名
}

// 20261031 ZJH 某一格的「改模板」此刻露没露面
bool StationGrid::templateButtonShown(const QString& strStation) const {
    const StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr);  // 20261031 ZJH 名字先换成格子键
    return pTile && pTile->templateButtonVisible();   // 20261011 ZJH 没有这一格 = 没有
}

// 20261031 ZJH 替用户点某一格的「改模板」，按钮藏着或没有这一格返回假
bool StationGrid::clickTemplateButton(const QString& strStation) {
    StationTile* pTile = m_mapTiles.value(tileOfStation(strStation), nullptr);  // 20261031 ZJH 名字先换成格子键
    if (!pTile || !pTile->templateButtonVisible()) return false;   // 20261011 ZJH 没有这一格 / 按钮藏着
    pTile->templateButton()->click();                              // 20261011 ZJH 与用户点同一条路
    return true;  // 20261031 ZJH 点到了
}

}
