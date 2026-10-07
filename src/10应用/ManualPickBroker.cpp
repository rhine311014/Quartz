// 20261007 ZJH BetterVision 对位复刻 P2-5b：手动选点端口的组合根实现（设计见头文件）
#include "ManualPickBroker.h"

#include "Logger.h"            // 20261007 ZJH P2-5b 评审 M1：QZ_LOGW（拒收点在别的帧上的回答留痕）

#include <QCoreApplication>   // QCoreApplication::translate：失败原因在产生处翻译
#include <QMetaObject>        // invokeMethod：投递到主线程

namespace quartz::app {

// ----------------------------------------------------------------------------
// 20261007 ZJH 一个 BV 工位的端口：三个方法都转回经纪人，带上自己的工位名
// ----------------------------------------------------------------------------
class ManualPickBroker::Port final : public align::IManualPickPort {
public:
    Port(ManualPickBroker* pOwner, const QString& strWs) : m_pOwner(pOwner), m_strWs(strWs) {}   // 20261007 ZJH 记下经纪人与工位名
    bool beginPick(const align::ManualPickRequest& req, QString* pErr) override { return m_pOwner->begin(m_strWs, req, pErr); }   // 20261007 ZJH 发起
    align::ManualPickState pollPick(quint64 nRequestId, align::ManualPickResult* pOut) override { return m_pOwner->poll(m_strWs, nRequestId, pOut); }   // 20261007 ZJH 查
    void cancelPick(quint64 nRequestId) override { m_pOwner->cancel(m_strWs, nRequestId); }   // 20261007 ZJH 撤销

private:
    ManualPickBroker* m_pOwner;   // 20261007 ZJH 经纪人（活得比端口久：端口归它持有）
    QString m_strWs;              // 20261007 ZJH BV 工位名
};

ManualPickBroker::ManualPickBroker() = default;    // 20261007 ZJH m_ctx 随本对象建在当前（主）线程

ManualPickBroker::~ManualPickBroker() = default;   // 20261007 ZJH 投递到 m_ctx 还没执行的闭包随它析构被 Qt 清掉

void ManualPickBroker::setUiSink(std::function<void(const ui::AlignManualPickPrompt&)> fnBegin, std::function<void(quint64)> fnWithdraw) {
    m_fnBegin = std::move(fnBegin);         // 20261007 ZJH 来请求
    m_fnWithdraw = std::move(fnWithdraw);   // 20261007 ZJH 撤销
}

align::IManualPickPort* ManualPickBroker::portFor(const QString& strWorkstation) {
    std::lock_guard<std::mutex> lock(m_mutex);                             // 20261007 ZJH 端口表与请求表共用一把锁（建端口很少发生）
    std::shared_ptr<align::IManualPickPort>& p = m_mapPorts[strWorkstation];   // 20261007 ZJH 没有就占位
    // 20261007 ZJH 第一次要：建（之后同一个工位一直用它，引擎换了也不变）
    if (!p) {
        p = std::make_shared<Port>(this, strWorkstation);
    }
    return p.get();   // 20261007 ZJH 交回（本对象持有）
}

QString ManualPickBroker::key(const QString& strWs, quint64 nEngineId) {
    return strWs + QLatin1Char('#') + QString::number(nEngineId);   // 20261007 ZJH "WS0#3"
}

bool ManualPickBroker::begin(const QString& strWs, const align::ManualPickRequest& req, QString* pErr) {
    // 20261007 ZJH 界面不在（没有主窗口 / 正在关 / 没接入口）：直接失败，引擎按「界面不可用」回失败
    if (!m_bAvailable.load()) {
        if (pErr != nullptr) *pErr = QCoreApplication::translate("quartz::app::ManualPickBroker", "运行画面不在（没有主窗口或正在退出）");
        return false;
    }
    ui::AlignManualPickPrompt prompt;   // 20261007 ZJH 给界面的一份
    {
        std::lock_guard<std::mutex> lock(m_mutex);   // 20261007 ZJH 登记
        const quint64 nId = ++m_nNextId;             // 20261007 ZJH 界面号（全进程唯一）
        Entry e;                                     // 20261007 ZJH 记录
        e.strWorkstation = strWs;                    // 20261007 ZJH 工位
        e.nEngineId = req.nRequestId;                // 20261007 ZJH 引擎号
        e.strStation = req.strStation;               // 20261007 ZJH 位置工位
        e.strNode = req.strMarkNode;                 // 20261007 ZJH 定位节点
        e.nFrameTsUs = req.nFrameTsUs;               // 20261007 ZJH P2-5b 评审 M1：失败那一帧（回答时核对）
        m_mapEntries.insert(nId, e);                 // 20261007 ZJH 收下
        m_mapByEngine.insert(key(strWs, req.nRequestId), nId);   // 20261007 ZJH 端口侧对号
        prompt.nId = nId;                            // 20261007 ZJH 界面号
    }
    prompt.strWorkstation = strWs;                   // 20261007 ZJH BV 工位
    prompt.nMarkType = req.nMarkType;                // 20261007 ZJH 目标 / 对象
    prompt.nPosition = req.nPosition;                // 20261007 ZJH 位置
    prompt.strStation = req.strStation;              // 20261007 ZJH 位置工位
    prompt.strNode = req.strMarkNode;                // 20261007 ZJH 定位节点
    prompt.nProduct = req.nProduct;                  // 20261007 ZJH 品种
    prompt.nFrameTsUs = req.nFrameTsUs;              // 20261007 ZJH 失败那一帧
    prompt.nImageWidth = req.nImageWidth;            // 20261007 ZJH 定位节点坐标系图幅
    prompt.nImageHeight = req.nImageHeight;          // 20261007 ZJH 同上
    prompt.nTimeoutMs = req.nTimeoutMs;              // 20261007 ZJH 倒计时
    // 20261007 ZJH 投递到主线程交给界面（不等；界面没接入口时在那边当场按放弃回答）
    QMetaObject::invokeMethod(&m_ctx, [this, prompt] {
        // 20261007 ZJH 没接界面入口：当场放弃（引擎下一次查就拿到 Cancelled）
        if (!m_fnBegin) {
            ui::AlignManualPickAnswer a;   // 20261007 ZJH 放弃
            a.nId = prompt.nId;
            answer(a);
            return;
        }
        m_fnBegin(prompt);   // 20261007 ZJH 交给运行画面
    }, Qt::QueuedConnection);
    return true;   // 20261007 ZJH 已发起
}

align::ManualPickState ManualPickBroker::poll(const QString& strWs, quint64 nEngineId, align::ManualPickResult* pOut) {
    std::lock_guard<std::mutex> lock(m_mutex);                        // 20261007 ZJH 查表
    const auto itKey = m_mapByEngine.constFind(key(strWs, nEngineId));   // 20261007 ZJH 端口侧对号
    // 20261007 ZJH 不认识的号（撤销过、取走过）：按 Cancelled（端口约定）
    if (itKey == m_mapByEngine.constEnd()) {
        return align::ManualPickState::Cancelled;
    }
    const quint64 nId = itKey.value();                                // 20261007 ZJH 界面号
    const auto it = m_mapEntries.constFind(nId);                      // 20261007 ZJH 记录
    // 20261007 ZJH 防御：两张表对不上按取消
    if (it == m_mapEntries.constEnd()) {
        m_mapByEngine.remove(key(strWs, nEngineId));
        return align::ManualPickState::Cancelled;
    }
    const align::ManualPickState eState = it->eState;                 // 20261007 ZJH 状态
    // 20261007 ZJH 还在等：原样报
    if (eState == align::ManualPickState::Pending) {
        return eState;
    }
    // 20261007 ZJH 有结果了：交出并销账（引擎拿到终态就不再查、也不撤销）
    if (eState == align::ManualPickState::Picked && pOut != nullptr) {
        *pOut = it->result;
    }
    m_mapEntries.remove(nId);                                         // 20261007 ZJH 销账
    m_mapByEngine.remove(key(strWs, nEngineId));
    return eState;                                                    // 20261007 ZJH 终态
}

void ManualPickBroker::cancel(const QString& strWs, quint64 nEngineId) {
    quint64 nId = 0;   // 20261007 ZJH 要撤的界面号（0 = 本来就没有）
    {
        std::lock_guard<std::mutex> lock(m_mutex);                    // 20261007 ZJH 销账
        const auto itKey = m_mapByEngine.constFind(key(strWs, nEngineId));
        // 20261007 ZJH 不认识：什么都不做
        if (itKey == m_mapByEngine.constEnd()) {
            return;
        }
        nId = itKey.value();                                          // 20261007 ZJH 界面号
        m_mapByEngine.remove(key(strWs, nEngineId));                  // 20261007 ZJH 端口侧销账
        m_mapEntries.remove(nId);                                     // 20261007 ZJH 记录销账（之后界面的回答被忽略）
    }
    // 20261007 ZJH 投递到主线程让界面收起提示条（不等）
    QMetaObject::invokeMethod(&m_ctx, [this, nId] {
        if (m_fnWithdraw) m_fnWithdraw(nId);   // 20261007 ZJH 界面收起
    }, Qt::QueuedConnection);
}

void ManualPickBroker::answer(const ui::AlignManualPickAnswer& a) {
    QString strStation;   // 20261007 ZJH 换算用：位置工位
    QString strNode;      // 20261007 ZJH 换算用：定位节点
    bool bPicked = a.bPicked;   // 20261007 ZJH P2-5b 评审 M1：核对帧时刻之后的「点好了」
    {
        std::lock_guard<std::mutex> lock(m_mutex);      // 20261007 ZJH 查记录
        const auto it = m_mapEntries.constFind(a.nId);
        // 20261007 ZJH 不认识（撤销过）或已经回答过：忽略
        if (it == m_mapEntries.constEnd() || it->eState != align::ManualPickState::Pending) {
            return;
        }
        strStation = it->strStation;                    // 20261007 ZJH 记下（锁外换算：换算读方案，不能拿着锁）
        strNode = it->strNode;
        // 20261007 ZJH P2-5b 评审 M1：点在别的帧上（上一件 / 下一件的图）——拒收、按没选成（绝不按成功回 PLC）。引擎没给帧时刻（0）不核
        if (bPicked && it->nFrameTsUs != 0 && a.nFrameTsUs != it->nFrameTsUs) {
            bPicked = false;   // 20261007 ZJH 当作没选成
            QZ_LOGW("ManualPickBroker", QStringLiteral("手动选点回答被拒收：%1 位置工位 %2 点在帧 %3 上，定位失败的是帧 %4（按没选成回复）")
                                            .arg(it->strWorkstation, it->strStation).arg(a.nFrameTsUs).arg(it->nFrameTsUs));   // i18n: skip
        }
    }
    align::ManualPickResult res;   // 20261007 ZJH 结果（角度、辅助点界面给不出：保持 0，引擎照写进结果槽，B:53729-53730）
    // 20261007 ZJH 确认：原图上的点按定位节点的取图变换换算（R-119 ④）
    if (bPicked) {
        const QPointF ptRaw(a.dX, a.dY);   // 20261007 ZJH 原图上的点
        const QPointF pt = m_fnMap ? m_fnMap(strStation, strNode, a.nFrameWidth, a.nFrameHeight, ptRaw) : ptRaw;   // 20261007 ZJH 换算（没给换算原样）
        res.dX = pt.x();                    // 20261007 ZJH 主点 x
        res.dY = pt.y();                    // 20261007 ZJH 主点 y
    }
    std::lock_guard<std::mutex> lock(m_mutex);   // 20261007 ZJH 写状态
    const auto it = m_mapEntries.find(a.nId);    // 20261007 ZJH 再找一次（锁外这段时间引擎可能撤销了）
    // 20261007 ZJH 撤销了：作罢
    if (it == m_mapEntries.end() || it->eState != align::ManualPickState::Pending) {
        return;
    }
    it->eState = bPicked ? align::ManualPickState::Picked : align::ManualPickState::Cancelled;   // 20261007 ZJH 终态（帧对不上按没选成）
    it->result = res;                                                                               // 20261007 ZJH 结果
}

int ManualPickBroker::pendingCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);           // 20261007 ZJH 查表
    int n = 0;                                           // 20261007 ZJH 计数
    // 20261007 ZJH 逐条数还在等的
    for (const Entry& e : m_mapEntries) {
        if (e.eState == align::ManualPickState::Pending) ++n;
    }
    return n;                                            // 20261007 ZJH 交回
}

}  // namespace quartz::app
