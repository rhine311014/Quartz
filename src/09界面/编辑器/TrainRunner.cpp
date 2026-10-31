// 20261027 ZJH A4-a4b 送去训练的执行器（见头文件）
#include "TrainRunner.h"
#include "BackgroundIo.h"   // 拷图、建目录、读作业状态挪出界面线程
#include "Logger.h"

#include <QCoreApplication>   // QCoreApplication::translate
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPair>
#include <QProcess>
#include <QRegularExpression>

namespace quartz::ui {

namespace {

// 20261027 ZJH 文件名里不能有的字符换成下划线（工位 / 节点 / 配方名都是人起的）
QString safeName(const QString& str) {
    QString s = str;  // 20261031 ZJH 拷一份，下面就地替换
    // 20261031 ZJH 把正反斜杠、冒号、问号星号、引号、尖括号、竖线与空白都换成下划线
    s.replace(QRegularExpression(QStringLiteral(R"re([\\/:*?"<>|\s])re")), QStringLiteral("_"));
    return s.isEmpty() ? QStringLiteral("_") : s;   // 20261027 ZJH 全被换掉也留一个字
}

// 20261027 ZJH 输出里「前缀：路径」那一行的路径（姊妹项目按这两句报作业目录与包目录）
QString pathAfter(const QString& strLine, const QString& strPrefix) {
    const qsizetype n = strLine.indexOf(strPrefix);  // 20261031 ZJH 前缀在这一行里的位置
    if (n < 0) return QString();   // 20261027 ZJH 不是这一行
    return QDir::cleanPath(strLine.mid(n + strPrefix.size()).trimmed());  // 20261031 ZJH 取前缀之后的路径，去空白并规整
}

// 20261027 ZJH 不要逐行输出时的空回调
ISisterCli::LineFn lineFnNone() { return [](const QString&) {}; }

// 20261027 ZJH 输出的最后一行有字的（失败时给人看）
QString lastLineOf(const QString& strAll) {
    const QStringList lst = strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts);  // 20261031 ZJH 按行切开，跳过空行
    for (qsizetype i = lst.size() - 1; i >= 0; --i) {  // 20261031 ZJH 从最后一行往前找
        const QString s = lst.at(i).trimmed();         // 20261031 ZJH 这一行去掉首尾空白
        if (!s.isEmpty()) return s;   // 20261027 ZJH 最后一行有字的
    }
    return QString();                 // 20261031 ZJH 全是空白：没有可给人看的
}

// 20261027 ZJH 工程「训练」目录里最新（作业号最大）且有 status.json 的作业目录；没有 = 空。在后台线程上也能调（只碰参数）
QString newestJobDirOf(const QString& strProject) {
    const QDir dTrain(strProject + QStringLiteral("/训练"));   // i18n: skip（姊妹项目的目录名）
    // 20261031 ZJH 按作业号从大到小逐个看「训练」目录下的子目录
    for (const QString& strSub : dTrain.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        // 20261031 ZJH 有状态文件的就是作业目录，返回规整后的路径
        if (QFileInfo::exists(dTrain.filePath(strSub) + QStringLiteral("/status.json"))) return QDir::cleanPath(dTrain.filePath(strSub));
    }
    return QString();  // 20261031 ZJH 一个作业目录都没有
}

}   // namespace

// ============================================================================
// ProcessSisterCli
// ============================================================================

ProcessSisterCli::ProcessSisterCli(const QString& strExe, QObject* pParent) : QObject(pParent), m_strExe(strExe) {}

// 20261031 ZJH 析构：命令还在跑就断开回调并杀掉
ProcessSisterCli::~ProcessSisterCli() {
    if (m_pProc) {   // 20261027 ZJH 退出时还在跑：断开回调、杀掉（训练机那种不在这里跑）
        m_pProc->disconnect(this);  // 20261031 ZJH 断开本对象的连接，免得析构途中再回调
        m_pProc->kill();            // 20261031 ZJH 杀掉进程
        m_pProc->waitForFinished(2000);  // 20261031 ZJH 最多等 2 秒让它退
        delete m_pProc;                  // 20261031 ZJH 释放进程对象
    }
}

// 20261031 ZJH 把一行原始字节解成文字：先按 UTF-8，解出替换字符再按本地码页
QString ProcessSisterCli::decodeLine(const QByteArray& ba) {
    const QString strUtf8 = QString::fromUtf8(ba);                        // 20261031 ZJH 先按 UTF-8 解
    if (!strUtf8.contains(QChar::ReplacementCharacter)) return strUtf8;   // 20261027 ZJH 姊妹项目的 printf 是 UTF-8
    return QString::fromLocal8Bit(ba);   // 20261027 ZJH Qt 的错误输出走 ANSI 码页
}

// 20261031 ZJH 起一条命令：已有在跑或找不到程序就交回假，否则接好逐行与结束回调后启动
bool ProcessSisterCli::start(const QStringList& lstArgs, LineFn fnLine, DoneFn fnDone, QString* pWhy) {
    if (m_pProc) {      // 20261031 ZJH 已有一条在跑
        // 20261031 ZJH 说明还在跑
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "姊妹项目的命令还在跑");
        return false;   // 20261027 ZJH 一次一条
    }
    if (!QFileInfo(m_strExe).isFile()) {  // 20261031 ZJH 程序文件不存在
        // 20261031 ZJH 说明找不到程序
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "找不到姊妹项目：%1").arg(m_strExe);
        return false;   // 20261027 ZJH 没装 / 路径填错
    }
    m_fnLine = std::move(fnLine);  // 20261031 ZJH 记下逐行回调
    m_fnDone = std::move(fnDone);  // 20261031 ZJH 记下结束回调
    m_baPending.clear();           // 20261031 ZJH 清掉上一条没凑成行的残余
    m_strAll.clear();              // 20261031 ZJH 清掉上一条的全部输出
    m_pProc = new QProcess(this);  // 20261031 ZJH 新建进程对象，挂在本对象下
    m_pProc->setProcessChannelMode(QProcess::MergedChannels);   // 20261027 ZJH 错误输出也按行收（失败原因多在那边）
    m_pProc->setWorkingDirectory(QFileInfo(m_strExe).absolutePath());  // 20261031 ZJH 工作目录设成程序所在目录
    // 20261031 ZJH 有输出可读：凑够一行就解码、累计并交给逐行回调
    connect(m_pProc, &QProcess::readyRead, this, [this] {
        m_baPending += m_pProc->readAll();                      // 20261031 ZJH 新到的字节接到待处理缓冲后面
        for (;;) {   // 20261027 ZJH 凑够一行交一行
            const qsizetype n = m_baPending.indexOf('\n');      // 20261031 ZJH 找第一个换行
            if (n < 0) break;  // 20261031 ZJH 还没凑成一行，等下次
            const QString strLine = decodeLine(m_baPending.left(n)).trimmed();  // 20261031 ZJH 解出这一行并去掉首尾空白
            m_baPending.remove(0, n + 1);                       // 20261031 ZJH 这一行连同换行从缓冲里删掉
            m_strAll += strLine + QLatin1Char('\n');            // 20261031 ZJH 累计到全部输出
            if (m_fnLine) m_fnLine(strLine);                    // 20261031 ZJH 有逐行回调就交这一行
        }
    });
    // 20261031 ZJH 进程结束：交出残余的最后一行，清掉进程指针，再回调结束
    connect(m_pProc, &QProcess::finished, this, [this](int nCode, QProcess::ExitStatus eStatus) {
        if (!m_baPending.isEmpty()) {   // 20261027 ZJH 最后一行没换行
            const QString strLine = decodeLine(m_baPending).trimmed();  // 20261031 ZJH 解出残余的最后一行
            m_baPending.clear();        // 20261031 ZJH 清空缓冲
            m_strAll += strLine + QLatin1Char('\n');                    // 20261031 ZJH 累计到全部输出
            if (m_fnLine) m_fnLine(strLine);  // 20261031 ZJH 有逐行回调就交这一行
        }
        QProcess* pDone = m_pProc;    // 20261031 ZJH 暂存进程指针，下面延后删除
        m_pProc = nullptr;            // 20261027 ZJH 先清：回调里可能起下一条
        pDone->deleteLater();         // 20261031 ZJH 延后删除，不在它自己的信号里删
        const DoneFn fn = std::move(m_fnDone);  // 20261031 ZJH 取走结束回调，防止重复调用
        const QString strAll = m_strAll;   // 20261027 ZJH 评审次要项：交一份拷贝（回调里起下一条会清 m_strAll）
        if (fn) fn(eStatus == QProcess::NormalExit ? nCode : -1, strAll);   // 20261027 ZJH 崩了 / 被杀 = -1
    });
    // 20261031 ZJH 进程出错：只处理起不来这一种，其余错误等结束信号
    connect(m_pProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError eErr) {
        if (eErr != QProcess::FailedToStart || !m_pProc) return;   // 20261027 ZJH 只管起不来（别的错 finished 照样来）
        QProcess* pDone = m_pProc;  // 20261031 ZJH 暂存进程指针
        m_pProc = nullptr;          // 20261031 ZJH 清空，表示没有在跑的了
        pDone->deleteLater();       // 20261031 ZJH 延后删除
        const DoneFn fn = std::move(m_fnDone);  // 20261031 ZJH 取走结束回调
        // 20261031 ZJH 以退出码 -2 回调，说明起不来
        if (fn) fn(-2, QCoreApplication::translate("TrainRunner", "姊妹项目起不来：%1").arg(m_strExe));
    });
    m_pProc->start(m_strExe, lstArgs);          // 20261031 ZJH 按参数启动程序
    return true;   // 20261027 ZJH 起了（起不来也经回调说）
}

// 20261031 ZJH 杀掉在跑的那条
void ProcessSisterCli::kill() {
    if (m_pProc) m_pProc->kill();   // 20261027 ZJH finished 照样回调
}

bool ProcessSisterCli::running() const { return m_pProc != nullptr; }  // 20261031 ZJH 有进程对象就是在跑

// ============================================================================
// TrainRunner
// ============================================================================

TrainRunner::TrainRunner(const QString& strJobsDir, const QString& strPackageRoot, QObject* pParent)
    : QObject(pParent), m_store(strJobsDir), m_strPackageRoot(strPackageRoot), m_pIo(std::make_unique<BackgroundIo>(QStringLiteral("train-io"))) {
    m_timer.setInterval(2000);   // 20261027 ZJH 每 2 s 读一次作业状态
    connect(&m_timer, &QTimer::timeout, this, &TrainRunner::pollNow);  // 20261031 ZJH 定时读作业状态
    resumeOnStart();             // 20261031 ZJH 接上次没收尾的单
}

// 20261031 ZJH 析构：先停定时器，再停后台线程
TrainRunner::~TrainRunner() {
    m_timer.stop();  // 20261031 ZJH 停掉读状态的定时器
    m_pIo.reset();   // 20261027 ZJH 先停后台线程（限时；收尾不再投回来）
}

// 20261031 ZJH 作业记录列表：改过才重读，否则用缓存
const QVector<TrainJobRecord>& TrainRunner::cachedList() const {
    if (!m_bCacheValid) {   // 20261027 ZJH 改过记录才重读
        m_vecCache = m_store.list();  // 20261031 ZJH 从盘上重读
        m_bCacheValid = true;         // 20261031 ZJH 缓存有效
    }
    return m_vecCache;                // 20261031 ZJH 返回缓存的列表
}

// 20261031 ZJH 后台的读状态、拷图都收尾了，后台线程也空闲
bool TrainRunner::ioIdle() const { return !m_bPollInFlight && !m_bCopyInFlight && (!m_pIo || m_pIo->idle()); }

// 20261031 ZJH 启动时接手上次没收尾的单
void TrainRunner::resumeOnStart() {
    // 20261027 ZJH 上次退出时没收尾的单。训练机的：那边照跑，接着盯。本机的：Quartz 崩了而姊妹进程还在训（评审 I5）——
    // 作业目录里心跳还新鲜就接着盯（盯的时候照样拦启动），否则判中断
    for (TrainJobRecord r : m_store.list()) {
        if (!trainJobActive(r.eState)) continue;        // 20261031 ZJH 不在途的跳过
        bool bWatch = r.eWhere == TrainWhere::Shared;   // 20261027 ZJH 要不要接着盯
        if (r.eWhere == TrainWhere::Local) {            // 20261031 ZJH 本机训练的单：看进程是否还活着
            const SisterStatus st = r.strJobDir.isEmpty() ? SisterStatus() : readSisterStatus(r.strJobDir);  // 20261031 ZJH 有作业目录就读它的状态
            // 20261031 ZJH 状态为运行或探测中，且心跳在 60 秒内，才算还活着
            const bool bAlive = st.bReadable && (st.strState == QLatin1String("running") || st.strState == QLatin1String("probing"))
                                && st.nHeartbeatMs > 0 && now() - st.nHeartbeatMs < 60000;
            bWatch = bAlive;          // 20261031 ZJH 活着就接着盯
        }
        if (!bWatch || m_bActive) {   // 20261027 ZJH 不盯了 / 已经在盯一单（只盯最新那单：list 新到旧）
            if (r.eWhere == TrainWhere::Local || m_bActive) {  // 20261031 ZJH 本机的单或已在盯别的：判中断
                r.eState = TrainJobState::Failed;              // 20261031 ZJH 状态改成失败
                // 20261031 ZJH 说明程序重启，训练中断
                r.strMessage = QCoreApplication::translate("TrainRunner", "程序重启了，这单本机训练中断");
                r.nUpdatedMs = now();  // 20261031 ZJH 记下更新时间
                m_store.save(r, nullptr);                      // 20261031 ZJH 写回盘上
            }
            continue;
        }
        m_rec = r;  // 20261031 ZJH 接手这一单
        m_req = Request();  // 20261031 ZJH 请求从头填
        m_req.strStation = r.strStation;  // 20261031 ZJH 工位
        m_req.strNode = r.strNode;        // 20261031 ZJH 节点
        m_req.strRecipe = r.strRecipe;    // 20261031 ZJH 配方
        m_req.strToolType = r.strToolType;  // 20261031 ZJH 工具类型
        m_req.eWhere = r.eWhere;            // 20261031 ZJH 训练在哪
        m_req.strPackageRoot = !r.strPackageRoot.isEmpty() ? r.strPackageRoot : m_strPackageRoot;   // 20261027 ZJH 评审 C3：打包要有包根
        m_bActive = true;             // 20261031 ZJH 有一单在途
        m_eStep = Step::WaitShared;   // 20261027 ZJH 本机的孤儿进程也按「盯作业目录」走（进程不归我们管，只读它的状态）
        ++m_nGen;                     // 20261031 ZJH 换代号，旧回调不再认
        m_timer.start();              // 20261031 ZJH 开始定时读作业状态
    }
    invalidateCache();                // 20261031 ZJH 记录改过，作废缓存
}

bool TrainRunner::busy() const { return m_bActive; }  // 20261031 ZJH 有一单在途

// 20261031 ZJH 在途那单的「工位/节点」，没有给空
QString TrainRunner::activeKey() const { return m_bActive ? m_rec.strStation + QLatin1Char('/') + m_rec.strNode : QString(); }

// 20261031 ZJH 启动闸：本机在训时拒绝启动生产
bool TrainRunner::blocksProduction(QString* pWhy) const {
    // 20261027 ZJH 本机在训（含放弃后姊妹进程还没退、重启后接着盯的孤儿进程）：一切启动都拒（裁定 A4-4，原型原话）。起标注工程不拦
    const bool bLocal = (m_bActive && m_req.eWhere == TrainWhere::Local) || (!m_bLabelBusy && m_pCli && m_pCli->running() && m_req.eWhere == TrainWhere::Local);
    if (!bLocal) return false;  // 20261031 ZJH 不是本机在训就不拦
    if (pWhy) {                 // 20261031 ZJH 调用方要原因才写
        // 20261031 ZJH 说明本机在训，训完前不能启动生产
        *pWhy = QCoreApplication::translate("TrainRunner", "本机正在训练 %1/%2，训完之前不能启动生产（急着开线就放弃这单、改送训练机）")
                    .arg(m_req.strStation, m_req.strNode);
    }
    return true;   // 20261027 ZJH 拦
}

// 20261031 ZJH 这个节点最近一单：在途的优先，否则取盘上最新那单
bool TrainRunner::currentFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const {
    if (!m_rec.strId.isEmpty() && m_rec.strStation == strStation && m_rec.strNode == strNode) {  // 20261031 ZJH 内存里那单就是这个节点的
        *pOut = m_rec;  // 20261031 ZJH 交出内存里那单
        return true;   // 20261027 ZJH 在途 / 刚收尾的那单
    }
    for (const TrainJobRecord& r : cachedList()) {  // 20261031 ZJH 盘上的记录按新到旧找
        if (r.strStation == strStation && r.strNode == strNode) {  // 20261031 ZJH 是这个节点的
            *pOut = r;     // 20261031 ZJH 交出这一单
            return true;   // 20261027 ZJH 盘上这个节点最新那单
        }
    }
    return false;          // 20261031 ZJH 这个节点没有过作业
}

// 20261031 ZJH 改作业状态：跳转不合法就记日志并拒绝，合法就改并写盘
bool TrainRunner::setState(TrainJobState eTo, const QString& strMessage) {
    if (!trainJobTransitionAllowed(m_rec.eState, eTo)) {  // 20261031 ZJH 跳转不在允许表里
        // 20261031 ZJH 记一条错误日志
        QZ_LOGE("训练", QStringLiteral("作业 %1：%2 → %3 不合法，没改").arg(m_rec.strId, trainJobStateKey(m_rec.eState), trainJobStateKey(eTo)));
        return false;   // 20261027 ZJH 非法跳转：不改
    }
    m_rec.eState = eTo;  // 20261031 ZJH 改成新状态
    if (!strMessage.isEmpty() || eTo == TrainJobState::Running) m_rec.strMessage = strMessage;  // 20261031 ZJH 有新说明就写，转运行态时一律用新说明盖掉旧的（空就清掉）
    persist();           // 20261031 ZJH 写盘
    return true;         // 20261031 ZJH 改成功
}

// 20261031 ZJH 把在途那单写盘，记下更新时间并作废缓存
void TrainRunner::persist() {
    m_rec.nUpdatedMs = now();  // 20261031 ZJH 更新时间
    QString strErr;            // 20261031 ZJH 写盘的错误说明
    // 20261031 ZJH 写不进去就记错误日志
    if (!m_store.save(m_rec, &strErr)) QZ_LOGE("训练", QStringLiteral("作业 %1 记录写不进去：%2").arg(m_rec.strId, strErr));
    invalidateCache();         // 20261031 ZJH 记录改过，作废缓存
}

// 20261031 ZJH 后台拷样本图：先建工程根，再逐对建目录、拷图，完了在界面线程上回调
void TrainRunner::copySamplesThen(const QString& strWorkRoot, const QVector<QPair<QString, QString>>& vecPairs, bool bShared,
                                  std::function<void(bool bOk, const QString& strWhy)> fnThen) {
    m_bCopyInFlight = true;      // 20261031 ZJH 标记有一次拷图在途
    TrainRunner* pSelf = this;   // 20261027 ZJH 收尾才用（BackgroundIo：本对象析构之后收尾一律不跑）
    // 20261031 ZJH 工程根建不了时的说法：训练机说断开，本机说建不了
    const QString strUnreach = bShared ? QCoreApplication::translate("TrainRunner", "训练机断开（共享目录 %1 不可达）").arg(strWorkRoot)
                                       : QCoreApplication::translate("TrainRunner", "建不了训练工程目录：%1").arg(strWorkRoot);
    const QString strCopyFail = QCoreApplication::translate("TrainRunner", "样本图拷不进训练工程：%1");  // 20261031 ZJH 拷图失败时的说法模板
    // 20261027 ZJH 活里只碰按值抓进去的东西（共享目录断了建目录会卡十几秒）
    m_pIo->post([strWorkRoot, vecPairs, strUnreach, strCopyFail, pSelf, fnThen](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
        bool bOk = true;  // 20261031 ZJH 拷图是否成功
        QString strWhy;   // 20261031 ZJH 失败原因
        if (strWorkRoot.isEmpty() || !QDir().mkpath(strWorkRoot)) {  // 20261031 ZJH 工程根为空或建不了
            bOk = false;  // 20261031 ZJH 失败
            strWhy = strUnreach;  // 20261031 ZJH 用建不了根的说法
        }
        for (const QPair<QString, QString>& pr : vecPairs) {  // 20261031 ZJH 逐对拷：源目录到目标目录
            if (!bOk || bCancel) break;                       // 20261031 ZJH 已失败或被取消就停
            if (!QDir().mkpath(pr.second)) {                  // 20261031 ZJH 目标目录建不了
                bOk = false;  // 20261031 ZJH 失败
                strWhy = strCopyFail.arg(pr.second);          // 20261031 ZJH 说明哪个目录建不了
                break;
            }
            const QDir dSrc(pr.first);                     // 20261031 ZJH 源目录
            for (const QString& strName : dSrc.entryList(QDir::Files)) {   // 20261027 ZJH 只拷这一层的图（OK/、NG/ 下就是图）
                const QString strDst = pr.second + QLatin1Char('/') + strName;  // 20261031 ZJH 目标文件路径
                if (QFileInfo::exists(strDst)) continue;   // 20261027 ZJH 重来一次：已经拷过的不拷
                if (!QFile::copy(dSrc.filePath(strName), strDst)) {             // 20261031 ZJH 拷不过去
                    bOk = false;  // 20261031 ZJH 失败
                    strWhy = strCopyFail.arg(strDst);      // 20261031 ZJH 说明哪个文件拷不进去
                    break;
                }
            }
        }
        // 20261031 ZJH 回到界面线程：清在途标记，交出成败与原因
        return [pSelf, fnThen, bOk, strWhy] {
            pSelf->m_bCopyInFlight = false;  // 20261031 ZJH 拷图收尾
            fnThen(bOk, strWhy);             // 20261031 ZJH 交给调用方的后续
        };
    }, [pSelf, fnThen](const QString& strWhy) {  // 20261031 ZJH 后台活出错：清在途标记，按失败交给后续
        pSelf->m_bCopyInFlight = false;      // 20261031 ZJH 拷图收尾
        fnThen(false, strWhy);               // 20261031 ZJH 按失败交给后续
    });
}

// 20261031 ZJH 投一单训练：忙、没配姊妹项目、不是异常检测都交回假，否则建作业记录并开始拷图
bool TrainRunner::submit(const Request& req, QString* pWhy) {
    if (m_bActive || m_bLabelBusy || (m_pCli && m_pCli->running())) {  // 20261031 ZJH 有单在途、在起标注工程或姊妹命令还没退
        // 20261031 ZJH 说明一次只训一单，在途的写出是哪个节点
        if (pWhy) *pWhy = m_bActive ? QCoreApplication::translate("TrainRunner", "已经有一单在训（%1/%2）：一次只训一单").arg(m_req.strStation, m_req.strNode)
                                    : QCoreApplication::translate("TrainRunner", "已经有一单在训：一次只训一单");
        return false;  // 20261031 ZJH 不投
    }
    if (!m_pCli) {     // 20261031 ZJH 没配姊妹项目
        // 20261031 ZJH 说明要去训练设置里填路径
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）");
        return false;  // 20261031 ZJH 不投
    }
    if (req.strToolType != QLatin1String("DlAnomaly")) {   // 20261027 ZJH 裁定 A4-2：分类 / 分割的类别与掩模要在姊妹项目里标
        // 20261031 ZJH 说明分类与分割要先去标注
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "分类 / 分割要先在姊妹项目里标注再训练（用「送去标注」）");
        return false;  // 20261031 ZJH 不投
    }
    m_req = req;       // 20261031 ZJH 记下这一单的请求
    if (m_req.strPackageRoot.isEmpty()) m_req.strPackageRoot = m_strPackageRoot;  // 20261031 ZJH 没给包根就用构造给的
    m_rec = TrainJobRecord();  // 20261031 ZJH 新的作业记录
    QStringList lstTaken;   // 20261027 ZJH 缓存里的作业号也算撞（同一秒连投两单）
    for (const TrainJobRecord& r : cachedList()) lstTaken << r.strId;             // 20261031 ZJH 已有的作业号都收进来
    m_rec.strId = m_store.newJobId(now(), lstTaken);  // 20261031 ZJH 生成不重复的新作业号
    m_rec.strStation = req.strStation;                // 20261031 ZJH 工位
    m_rec.strNode = req.strNode;                      // 20261031 ZJH 节点
    m_rec.strRecipe = req.strRecipe;                  // 20261031 ZJH 配方
    m_rec.strToolType = req.strToolType;              // 20261031 ZJH 工具类型
    m_rec.eWhere = req.eWhere;                        // 20261031 ZJH 训练在哪
    // 20261031 ZJH 工程目录：工作根下按「工位_节点_作业号」起名
    m_rec.strProjectDir = QDir::cleanPath(req.strWorkRoot + QLatin1Char('/') + safeName(req.strStation + QLatin1Char('_') + req.strNode) + QLatin1Char('_') + m_rec.strId);
    m_rec.strPackageRoot = m_req.strPackageRoot;      // 20261031 ZJH 包根
    m_rec.nOk = req.nOk;  // 20261031 ZJH 用了几张 OK
    m_rec.nNg = req.nNg;  // 20261031 ZJH 库里几张 NG
    m_rec.nCreatedMs = now();  // 20261031 ZJH 建单时间
    m_rec.eState = TrainJobState::Submitted;  // 20261031 ZJH 初始状态：已提交
    m_strProgress = QCoreApplication::translate("TrainRunner", "拷样本图…");  // 20261031 ZJH 进度一句
    m_nPercent = -1;           // 20261031 ZJH 进度百分比说不出
    m_bActive = true;          // 20261031 ZJH 有一单在途
    ++m_nGen;                  // 20261031 ZJH 换代号，旧回调不再认
    persist();                 // 20261031 ZJH 写盘
    runStep(Step::CopyImages);  // 20261031 ZJH 第一步：拷样本图
    emit changed();             // 20261031 ZJH 通知界面刷新
    return true;   // 20261027 ZJH 投了（拷图 / 起工程失败经 changed 报，作业转失败）
}

// 20261031 ZJH 起一个标注工程（分类、分割用）：拷 OK 与 NG 图进工程，再调姊妹项目建工程，不进作业记录
bool TrainRunner::startLabelProject(const Request& req, QString* pWhy) {
    if (m_bActive || m_bLabelBusy || (m_pCli && m_pCli->running())) {  // 20261031 ZJH 有单在途、在起标注工程或姊妹命令还没退
        // 20261031 ZJH 说明一次只训一单
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "已经有一单在训：一次只训一单");
        return false;  // 20261031 ZJH 不起
    }
    if (!m_pCli) {     // 20261031 ZJH 没配姊妹项目
        // 20261031 ZJH 说明要去训练设置里填路径
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）");
        return false;  // 20261031 ZJH 不起
    }
    const QString strTask = sisterTaskOfTool(req.strToolType);  // 20261031 ZJH 这个工具对应的姊妹项目任务名
    if (strTask.isEmpty()) {  // 20261031 ZJH 没有任务名：这个工具不用训练
        // 20261031 ZJH 说明不用训练
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "这个工具不用训练");
        return false;         // 20261031 ZJH 不起
    }
    QStringList lstTaken;     // 20261031 ZJH 已有的作业号
    for (const TrainJobRecord& r : cachedList()) lstTaken << r.strId;  // 20261031 ZJH 收进已有作业号
    const QString strId = m_store.newJobId(now(), lstTaken);   // 20261027 ZJH 借作业号的口径起工程名（不存作业记录）
    // 20261031 ZJH 标注工程目录：「工位_节点_label_作业号」
    const QString strProject = QDir::cleanPath(req.strWorkRoot + QLatin1Char('/') + safeName(req.strStation + QLatin1Char('_') + req.strNode) + QStringLiteral("_label_") + strId);
    const QString strName = safeName(req.strRecipe + QLatin1Char('_') + req.strNode);  // 20261031 ZJH 工程名：配方加节点
    m_bLabelBusy = true;  // 20261031 ZJH 标记正在起标注工程
    m_strLabelKey = req.strStation + QLatin1Char('/') + req.strNode;                   // 20261031 ZJH 记下是哪个「工位/节点」
    m_strLabelMsg = QCoreApplication::translate("TrainRunner", "正在起标注工程…");            // 20261031 ZJH 结果先写「正在起」
    const QString strTaskCopy = strTask;  // 20261031 ZJH 任务名拷一份给回调抓
    // 20261027 ZJH 评审 C1：OK/、NG/ 两档都拷进工程（训练机上才看得到），再对工程里那份起工程
    const QVector<QPair<QString, QString>> vecPairs{{req.strSampleDir + QStringLiteral("/OK"), strProject + QStringLiteral("/images/OK")},
                                                    {req.strSampleDir + QStringLiteral("/NG"), strProject + QStringLiteral("/images/NG")}};
    // 20261031 ZJH 拷完图再起工程，结果写进标注结果一句
    copySamplesThen(req.strWorkRoot, vecPairs, req.eWhere == TrainWhere::Shared, [this, strProject, strName, strTaskCopy](bool bOk, const QString& strWhy) {
        const auto fnEnd = [this](const QString& strMsg) {  // 20261031 ZJH 收尾：清忙标志、记结果、通知界面
            m_bLabelBusy = false;  // 20261031 ZJH 不忙了
            m_strLabelMsg = strMsg;  // 20261031 ZJH 记下结果一句
            emit changed();          // 20261031 ZJH 通知界面刷新
        };
        if (!bOk) {                  // 20261031 ZJH 拷图失败
            fnEnd(strWhy);           // 20261031 ZJH 结果写失败原因
            return;                  // 20261031 ZJH 不起工程
        }
        if (!m_pCli) {               // 20261031 ZJH 拷图期间姊妹项目被撤了
            // 20261031 ZJH 说明没配姊妹项目
            fnEnd(QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）"));
            return;                  // 20261031 ZJH 不起工程
        }
        // 20261031 ZJH 建工程的命令行：图像目录、工程目录、名字与任务
        const QStringList lstArgs{QStringLiteral("--init-project"), strProject + QStringLiteral("/images"), strProject, strName, QStringLiteral("--task"), strTaskCopy};
        QString strStartWhy;         // 20261031 ZJH 起不来时的原因
        // 20261031 ZJH 起建工程命令，不要逐行输出，结束时写结果
        const bool bStarted = m_pCli->start(lstArgs, lineFnNone(), [fnEnd, strProject](int nRc, const QString& strAll) {
            // 20261031 ZJH 成功说工程建在哪、下一步怎么做，失败说退出码与最后一行输出
            fnEnd(nRc == 0 ? QCoreApplication::translate("TrainRunner", "标注工程建好了：%1（在姊妹项目里打开它，标注类别 / 缺陷、训练、导出交付包，再点「导入交付包…」）").arg(QDir::toNativeSeparators(strProject))
                           : QCoreApplication::translate("TrainRunner", "起标注工程失败（退出码 %1）：%2").arg(nRc).arg(lastLineOf(strAll)));
        }, &strStartWhy);  // 20261031 ZJH 起不来时原因写到这里
        if (!bStarted) fnEnd(strStartWhy);  // 20261031 ZJH 起不来就以原因收尾
    });
    emit changed();  // 20261031 ZJH 通知界面刷新
    return true;   // 20261027 ZJH 起了
}

// 20261031 ZJH 跑训练流水线的一步：拷图走后台，其余按步拼命令行交给姊妹项目
void TrainRunner::runStep(Step eStep) {
    m_eStep = eStep;               // 20261031 ZJH 记下当前步
    const QString strName = safeName(m_rec.strRecipe + QLatin1Char('_') + m_rec.strNode);   // 20261027 ZJH 工程 / 作业 / 包的名字
    const quint64 nGen = m_nGen;   // 20261027 ZJH 回调认这一单
    if (eStep == Step::CopyImages) {  // 20261031 ZJH 第一步：拷样本图
        // 20261027 ZJH 评审 C1：OK 图拷进工程的 images/OK（姊妹项目记图像目录的绝对路径，图不在工程里训练机上就找不到）
        const QVector<QPair<QString, QString>> vecPairs{{m_req.strSampleOkDir, m_rec.strProjectDir + QStringLiteral("/images/OK")}};
        // 20261031 ZJH 拷完：不是这一单了就丢弃，失败就判失败，成功就进起工程
        copySamplesThen(m_req.strWorkRoot, vecPairs, m_req.eWhere == TrainWhere::Shared, [this, nGen](bool bOk, const QString& strWhy) {
            if (nGen != m_nGen) return;   // 20261027 ZJH 拷的时候放弃了
            if (!bOk) {                   // 20261031 ZJH 拷图失败
                fail(strWhy);             // 20261031 ZJH 判这一单失败
                return;                   // 20261031 ZJH 不往下走
            }
            m_strProgress = QCoreApplication::translate("TrainRunner", "起训练工程…");  // 20261031 ZJH 进度一句
            runStep(Step::InitProject);   // 20261031 ZJH 下一步：起工程
        });
        return;            // 20261031 ZJH 拷图走后台，这里不起命令
    }
    QStringList lstArgs;   // 20261027 ZJH 这一步的命令行
    switch (eStep) {       // 20261031 ZJH 按步拼命令行
    case Step::InitProject:  // 20261031 ZJH 起工程
        // 20261031 ZJH 起工程：图像目录、工程目录、名字与任务
        lstArgs = {QStringLiteral("--init-project"), m_rec.strProjectDir + QStringLiteral("/images"), m_rec.strProjectDir, strName, QStringLiteral("--task"), sisterTaskOfTool(m_rec.strToolType)};
        break;
    case Step::Train:      // 20261031 ZJH 训练
        // 20261031 ZJH 新建作业并训练，后端用 HALCON
        lstArgs = {QStringLiteral("--train-new"), m_rec.strProjectDir, QStringLiteral("--backend"), QStringLiteral("halcon"), QStringLiteral("--name"), strName};
        m_timer.start();   // 20261027 ZJH 训练那一步边跑边读进度
        break;
    case Step::Evaluate:   // 20261031 ZJH 评估
        m_strProgress = QCoreApplication::translate("TrainRunner", "评估中…");  // 20261031 ZJH 进度一句
        lstArgs = {QStringLiteral("--evaluate"), m_rec.strJobDir};           // 20261031 ZJH 评估这个作业
        break;
    case Step::Deploy:  // 20261031 ZJH 打交付包
        if (m_req.strPackageRoot.isEmpty()) {   // 20261027 ZJH 评审 C3：没有包根不往姊妹程序目录里乱打
            // 20261031 ZJH 判失败：不知道包打到哪
            fail(QCoreApplication::translate("TrainRunner", "不知道交付包打到哪（没给包目录）"));
            return;     // 20261031 ZJH 不起命令
        }
        m_strProgress = QCoreApplication::translate("TrainRunner", "打交付包…");  // 20261031 ZJH 进度一句
        // 20261031 ZJH 打包到包根，包名带作业号
        lstArgs = {QStringLiteral("--deploy"), m_rec.strJobDir, m_req.strPackageRoot, QStringLiteral("--name"), strName + QLatin1Char('_') + m_rec.strId};
        break;
    case Step::CopyImages:  // 20261031 ZJH 拷图不在这里起命令
    case Step::WaitShared:  // 20261031 ZJH 等训练机不起命令
    case Step::None:        // 20261031 ZJH 空步不起命令
        return;   // 20261027 ZJH 不起命令
    }
    if (!m_pCli) {   // 20261027 ZJH 评审 C3：重启后接着盯的单训完时可能还没配姊妹项目
        // 20261031 ZJH 判失败：没配姊妹项目
        fail(QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）"));
        return;      // 20261031 ZJH 不起命令
    }
    QString strWhy;  // 20261031 ZJH 起不来时的原因
    // 20261031 ZJH 起这一步的命令：逐行与结束回调都先核是不是这一单
    const bool bStarted = m_pCli->start(
        lstArgs, [this, nGen, eStep](const QString& strLine) { if (nGen == m_nGen) onLine(eStep, strLine); },
        [this, nGen, eStep](int nRc, const QString& strAll) {
            if (nGen == m_nGen) onStepDone(eStep, nRc, strAll);  // 20261031 ZJH 是这一单就按步收尾
            else emit changed();   // 20261027 ZJH 放弃了的那单的进程退了：启动闸跟着松（界面刷新）
        },
        &strWhy);
    if (!bStarted) fail(strWhy);   // 20261031 ZJH 起不来就判失败
    emit changed();                // 20261031 ZJH 通知界面刷新
}

// 20261031 ZJH 逐行看命令输出：训练那步抓作业目录，打包那步抓包目录
void TrainRunner::onLine(Step eStep, const QString& strLine) {
    if (eStep == Step::Train) {         // 20261031 ZJH 训练那一步
        const QString strJob = pathAfter(strLine, QStringLiteral("训练作业已建立："));   // i18n: skip（姊妹项目的输出）
        if (!strJob.isEmpty() && strJob != m_rec.strJobDir) {                    // 20261031 ZJH 报了新的作业目录
            m_rec.strJobDir = strJob;   // 20261027 ZJH 作业目录（读进度、放弃写 stop）
            persist();                  // 20261031 ZJH 写盘
        }
    } else if (eStep == Step::Deploy) {  // 20261031 ZJH 打包那一步
        const QString strPkg = pathAfter(strLine, QStringLiteral("交付包已生成："));   // i18n: skip（姊妹项目的输出）
        if (!strPkg.isEmpty()) m_rec.strPackageDir = strPkg;                    // 20261031 ZJH 报了包目录就记下
    }
}

// 20261031 ZJH 一步命令结束：按步判成败，成功就往下一步走
void TrainRunner::onStepDone(Step eStep, int nExitCode, const QString& strAll) {
    const QString strLast = lastLineOf(strAll);   // 20261027 ZJH 失败时给人看
    // 20261027 ZJH 逐行回调漏了（最后一行没换行就结束之类）：从全部输出里再找一次作业目录 / 包目录
    for (const QString& strLine : strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) onLine(eStep, strLine.trimmed());
    switch (eStep) {  // 20261031 ZJH 按步分派
    case Step::InitProject:  // 20261031 ZJH 起工程结束
        if (nExitCode != 0) {  // 20261031 ZJH 起工程失败
            // 20261031 ZJH 判失败，带上退出码与最后一行输出
            fail(QCoreApplication::translate("TrainRunner", "起训练工程失败（退出码 %1）：%2").arg(nExitCode).arg(strLast));
            return;            // 20261031 ZJH 不往下走
        }
        if (m_req.eWhere == TrainWhere::Local) {  // 20261031 ZJH 本机训练
            setState(TrainJobState::Running);     // 20261031 ZJH 转运行态
            m_strProgress = QCoreApplication::translate("TrainRunner", "训练中（准备数据）");  // 20261031 ZJH 进度一句
            runStep(Step::Train);                 // 20261031 ZJH 下一步：训练
        } else {  // 20261031 ZJH 训练机训练
            // 20261027 ZJH 训练机：工程投好了，等那边的姊妹项目打开它训（没有守护进程，裁定 A4-3）
            m_eStep = Step::WaitShared;
            // 20261031 ZJH 进度一句：说明去训练机上打开工程训练
            m_strProgress = QCoreApplication::translate("TrainRunner", "已投到训练机：在训练机上的姊妹项目里打开工程 %1 训练").arg(m_rec.strProjectDir);
            m_timer.start();  // 20261031 ZJH 开始定时盯作业目录
            emit changed();   // 20261031 ZJH 通知界面刷新
        }
        return;               // 20261031 ZJH 起工程这一步收尾
    case Step::Train:         // 20261031 ZJH 训练结束
        // 20261027 ZJH 评审 I9：输出里没报作业目录（姊妹项目改了措辞）时按工程「训练」目录里最新那个认
        if (m_rec.strJobDir.isEmpty()) {
            m_rec.strJobDir = newestJobDirOf(m_rec.strProjectDir);  // 20261031 ZJH 按工程「训练」目录里最新的作业认
            if (!m_rec.strJobDir.isEmpty()) persist();              // 20261031 ZJH 认到了就写盘
        }
        if (nExitCode != 0) {  // 20261031 ZJH 训练失败
            const SisterStatus st = m_rec.strJobDir.isEmpty() ? SisterStatus() : readSisterStatus(m_rec.strJobDir);   // 20261027 ZJH 姊妹项目把原因写在 status.json 里
            // 20261031 ZJH 判失败：优先用状态文件里的原因，没有就用最后一行输出
            fail(QCoreApplication::translate("TrainRunner", "训练失败（退出码 %1）：%2").arg(nExitCode).arg(!st.strMessage.isEmpty() ? st.strMessage : strLast));
            return;            // 20261031 ZJH 不往下走
        }
        if (m_rec.strJobDir.isEmpty()) {  // 20261031 ZJH 还是不知道作业目录
            // 20261031 ZJH 判失败：训完了却没报作业目录
            fail(QCoreApplication::translate("TrainRunner", "训练跑完了，但没报作业目录（姊妹项目版本对不上？）：%1").arg(strLast));
            return;                       // 20261031 ZJH 不往下走
        }
        m_timer.stop();                   // 20261031 ZJH 训完了，不用再读进度
        m_nPercent = 100;                 // 20261031 ZJH 进度满格
        runStep(Step::Evaluate);          // 20261031 ZJH 下一步：评估
        return;  // 20261031 ZJH 训练这一步收尾
    case Step::Evaluate:                  // 20261031 ZJH 评估结束
        // 20261027 ZJH 评估没做成不挡打包（模型是好的，只是少一句评估）：记一句接着打包
        if (nExitCode != 0) m_rec.strMessage = QCoreApplication::translate("TrainRunner", "评估没做成（退出码 %1）：%2").arg(nExitCode).arg(strLast);
        runStep(Step::Deploy);            // 20261031 ZJH 下一步：打包
        return;  // 20261031 ZJH 评估这一步收尾
    case Step::Deploy: {                  // 20261031 ZJH 打包结束
        // 20261027 ZJH 评审 I9：输出里没报包目录时按「包根 / 包名」认
        if (m_rec.strPackageDir.isEmpty()) {
            // 20261031 ZJH 按「包根/配方_节点_作业号」猜包目录
            const QString strGuess = m_req.strPackageRoot + QLatin1Char('/') + safeName(m_rec.strRecipe + QLatin1Char('_') + m_rec.strNode) + QLatin1Char('_') + m_rec.strId;
            // 20261031 ZJH 那里有清单文件就认它
            if (QFileInfo::exists(strGuess + QStringLiteral("/manifest.json"))) m_rec.strPackageDir = QDir::cleanPath(strGuess);
        }
        QString strName, strWhy;  // 20261031 ZJH 包里的名字与看包的错误说明
        // 20261031 ZJH 打包失败、没有包目录或包不对，都判失败
        if (nExitCode != 0 || m_rec.strPackageDir.isEmpty() || !peekPackageFor(m_rec.strPackageDir, m_rec.strToolType, &strName, &strWhy)) {
            // 20261031 ZJH 失败原因：退出码不为零说退出码，否则说包不对在哪
            fail(nExitCode != 0 ? QCoreApplication::translate("TrainRunner", "打交付包失败（退出码 %1）：%2").arg(nExitCode).arg(strLast)
                                : QCoreApplication::translate("TrainRunner", "打出来的交付包不对：%1").arg(strWhy.isEmpty() ? strLast : strWhy));
            return;  // 20261031 ZJH 不往下走
        }
        finishOk();  // 20261031 ZJH 包对了，这一单训好了
        return;      // 20261031 ZJH 打包这一步收尾
    }
    case Step::CopyImages:  // 20261031 ZJH 拷图不经这里收尾
    case Step::WaitShared:  // 20261031 ZJH 等训练机不经这里收尾
    case Step::None:        // 20261031 ZJH 空步不经这里收尾
        return;             // 20261031 ZJH 不处理
    }
}

// 20261031 ZJH 这一单训好了：读评估、转完成态、清在途，等部署
void TrainRunner::finishOk() {
    m_timer.stop();  // 20261031 ZJH 不用再读进度
    m_rec.eval = readSisterEval(m_rec.strJobDir);  // 20261031 ZJH 读评估结果进记录
    if (m_rec.eState == TrainJobState::Submitted) setState(TrainJobState::Running);   // 20261027 ZJH 训练机那种：先补一步「进行」
    const QString strKeep = m_rec.strMessage;   // 20261027 ZJH 评估没做成的那句留着
    setState(TrainJobState::Done, strKeep);     // 20261031 ZJH 转完成态，保留评估那句说明
    m_bActive = false;  // 20261031 ZJH 不在途了
    m_eStep = Step::None;                       // 20261031 ZJH 当前步清空
    m_nPercent = 100;   // 20261031 ZJH 进度满格
    m_strProgress = QCoreApplication::translate("TrainRunner", "训好了，待部署");  // 20261031 ZJH 进度一句
    emit changed();     // 20261031 ZJH 通知界面刷新
}

// 20261031 ZJH 这一单失败：记日志、转失败态、清在途
void TrainRunner::fail(const QString& strWhy) {
    m_timer.stop();  // 20261031 ZJH 不用再读进度
    QZ_LOGW("训练", QStringLiteral("作业 %1 失败：%2").arg(m_rec.strId, strWhy));  // 20261031 ZJH 记一条警告日志
    setState(TrainJobState::Failed, strWhy);  // 20261031 ZJH 转失败态，原因写进记录
    m_bActive = false;                        // 20261031 ZJH 不在途了
    m_eStep = Step::None;                     // 20261031 ZJH 当前步清空
    m_strProgress = strWhy;                   // 20261031 ZJH 进度一句就是失败原因
    emit changed();  // 20261031 ZJH 通知界面刷新
}

// 20261031 ZJH 放弃一单：在途的就停，训好待部署的就放弃这一版，别的读盘改
bool TrainRunner::abandon(const QString& strId, QString* pWhy) {
    if (m_bActive && m_rec.strId == strId) {  // 20261031 ZJH 放弃的是在途那单
        const Step eWas = m_eStep;   // 20261027 ZJH 停在哪一步
        ++m_nGen;   // 20261027 ZJH 之后的回调都不认这一单
        const quint64 nGenAfter = m_nGen;     // 20261031 ZJH 放弃后的代号，延时杀进程时用来认
        m_timer.stop();                       // 20261031 ZJH 不用再读进度
        if (eWas == Step::Train && !m_rec.strJobDir.isEmpty()) {      // 20261031 ZJH 正在训练且知道作业目录
            QFile fStop(m_rec.strJobDir + QStringLiteral("/stop"));   // 20261027 ZJH 姊妹项目每批查它：干净地停（锁、显存都放掉）
            if (fStop.open(QIODevice::WriteOnly)) fStop.close();      // 20261031 ZJH 写一个空的停止文件
        } else if (m_pCli && m_pCli->running()) {                     // 20261031 ZJH 别的步骤有命令在跑
            m_pCli->kill();   // 20261027 ZJH 评审 I4：起工程 / 评估 / 打包不看 stop；训练还没报作业目录——当场杀
        }
        if (m_pCli && m_pCli->running()) {  // 20261031 ZJH 命令还在跑
            // 20261027 ZJH 写了 stop 还不退（卡在一批里，或姊妹项目开跑前把残留的 stop 删了）：到点杀，启动闸别一直关着。
            // 评审 I4：认代号——这之间起了别的单（标注工程之类）就不杀
            const std::weak_ptr<ISisterCli> wCli = m_pCli;
            // 20261031 ZJH 到点还在跑，且没起别的单，就杀掉
            QTimer::singleShot(m_nAbandonKillMs, this, [this, wCli, nGenAfter] {
                const std::shared_ptr<ISisterCli> pCli = wCli.lock();  // 20261031 ZJH 命令执行器还活着才取得到
                // 20261031 ZJH 还在跑且这期间没起新单才杀
                if (pCli && pCli->running() && !m_bActive && !m_bLabelBusy && m_nGen == nGenAfter) pCli->kill();
            });
        }
        // 20261031 ZJH 转放弃态
        setState(TrainJobState::Abandoned, QCoreApplication::translate("TrainRunner", "放弃了"));
        m_bActive = false;  // 20261031 ZJH 不在途了
        m_eStep = Step::None;  // 20261031 ZJH 当前步清空
        m_strProgress = QCoreApplication::translate("TrainRunner", "放弃了");  // 20261031 ZJH 进度一句
        emit changed();        // 20261031 ZJH 通知界面刷新
        return true;   // 20261027 ZJH 放弃了在途那单
    }
    if (!m_bActive && m_rec.strId == strId && m_rec.eState == TrainJobState::Done) {   // 20261027 ZJH 训好了不要：放弃这一版
        // 20261031 ZJH 转放弃态，说明放弃了这一版模型
        setState(TrainJobState::Abandoned, QCoreApplication::translate("TrainRunner", "放弃了这一版模型"));
        m_strProgress = QCoreApplication::translate("TrainRunner", "放弃了这一版模型");        // 20261031 ZJH 进度一句
        emit changed();  // 20261031 ZJH 通知界面刷新
        return true;     // 20261031 ZJH 放弃了这一版
    }
    // 20261027 ZJH 评审 C2：不是内存里那单（别的节点的、重启后的）：读盘改，只认「训好了待部署」
    TrainJobRecord r;
    // 20261031 ZJH 没给作业号、读不到或不是训好待部署的，都不能放弃
    if (strId.isEmpty() || !m_store.load(strId, &r, nullptr) || r.eState != TrainJobState::Done) {
        // 20261031 ZJH 说明没有可放弃的作业
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没有在训或待部署的作业");
        return false;  // 20261031 ZJH 没放弃
    }
    r.eState = TrainJobState::Abandoned;  // 20261031 ZJH 盘上那单转放弃态
    r.strMessage = QCoreApplication::translate("TrainRunner", "放弃了这一版模型");  // 20261031 ZJH 说明放弃了这一版模型
    r.nUpdatedMs = now();                 // 20261031 ZJH 更新时间
    if (!m_store.save(r, pWhy)) return false;  // 20261031 ZJH 写不回盘就交回假
    invalidateCache();                    // 20261031 ZJH 记录改过，作废缓存
    emit changed();                       // 20261031 ZJH 通知界面刷新
    return true;  // 20261031 ZJH 放弃成功
}

// 20261031 ZJH 部署成功后记一笔：作业转部署态，记下部署到配方里的哪一份
bool TrainRunner::markDeployed(const QString& strId, const QString& strDeployedRel, QString* pWhy) {
    // 20261031 ZJH 把一条记录改成部署态：既不是已部署、也跳不到部署态的就拒绝
    const auto fnApply = [&](TrainJobRecord* pRec) -> bool {
        // 20261031 ZJH 不是已部署，也不能从现状态跳到部署态
        if (pRec->eState != TrainJobState::Deployed && !trainJobTransitionAllowed(pRec->eState, TrainJobState::Deployed)) {
            // 20261031 ZJH 说明这单不是训好待部署
            if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "这单不是「训好了待部署」");
            return false;  // 20261031 ZJH 拒绝
        }
        pRec->eState = TrainJobState::Deployed;   // 20261027 ZJH 评审 I8：撤销部署后再部署 = 已是「部署」，只更新去处
        pRec->strDeployedRel = strDeployedRel;    // 20261031 ZJH 记下部署去处（相对配方目录）
        pRec->nUpdatedMs = now();                 // 20261031 ZJH 更新时间
        return true;  // 20261031 ZJH 改成功
    };
    if (m_rec.strId == strId && !m_bActive) {     // 20261031 ZJH 是内存里那单且不在途
        if (!fnApply(&m_rec)) return false;       // 20261031 ZJH 改不了就交回假
        persist();     // 20261031 ZJH 写盘
        m_strProgress.clear();                    // 20261031 ZJH 清掉进度一句
        emit changed();  // 20261031 ZJH 通知界面刷新
        return true;   // 20261027 ZJH 记上了
    }
    TrainJobRecord r;   // 20261027 ZJH 不是内存里那单（重启后）：读盘改
    if (!m_store.load(strId, &r, pWhy)) return false;  // 20261031 ZJH 读不到就交回假
    if (!fnApply(&r)) return false;                    // 20261031 ZJH 改不了就交回假
    const bool bOk = m_store.save(r, pWhy);            // 20261031 ZJH 写回盘
    invalidateCache();  // 20261031 ZJH 记录改过，作废缓存
    emit changed();     // 20261031 ZJH 通知界面刷新
    return bOk;         // 20261031 ZJH 交回写盘成没成
}

// 20261031 ZJH 读一次作业状态：后台读，界面线程收尾，上一次没回来就不排
void TrainRunner::pollNow() {
    if (!m_bActive || m_bPollInFlight) return;   // 20261027 ZJH 没在途 / 上一次还没回来
    if (m_eStep != Step::Train && m_eStep != Step::WaitShared) return;   // 20261027 ZJH 只有这两步要读
    m_bPollInFlight = true;                      // 20261031 ZJH 标记有一次读在途
    const quint64 nGen = m_nGen;                 // 20261031 ZJH 记下这一单的代号
    const bool bFind = m_eStep == Step::WaitShared && m_rec.strJobDir.isEmpty();  // 20261031 ZJH 等训练机且还不知道作业目录时，要先去找
    const QString strProject = m_rec.strProjectDir;  // 20261031 ZJH 工程目录拷一份给后台
    const QString strJob = m_rec.strJobDir;          // 20261031 ZJH 作业目录拷一份给后台
    TrainRunner* pSelf = this;   // 20261027 ZJH 收尾才用（BackgroundIo：本对象析构之后收尾一律不跑）
    // 20261027 ZJH 活里只碰按值抓进去的路径（训练机断了，打开共享目录的文件可能卡十几秒，不能在界面线程上读）
    m_pIo->post([bFind, strProject, strJob, nGen, pSelf](const std::atomic_bool&) -> BackgroundIo::Done {
        const QString strFound = bFind ? newestJobDirOf(strProject) : strJob;        // 20261031 ZJH 要找就找最新的作业目录，否则用已知的
        const SisterStatus st = strFound.isEmpty() ? SisterStatus() : readSisterStatus(strFound);  // 20261031 ZJH 有作业目录就读它的状态
        const bool bReach = strProject.isEmpty() || QFileInfo::exists(strProject);   // 20261027 ZJH 工程目录还在不在（训练机断开）
        // 20261031 ZJH 回到界面线程按读到的结果收尾
        return [pSelf, nGen, strFound, st, bReach] { pSelf->applyPoll(nGen, strFound, st, bReach); };
    }, [this](const QString& strWhy) {  // 20261031 ZJH 后台活出错
        m_bPollInFlight = false;  // 20261031 ZJH 读收尾
        QZ_LOGW("训练", QStringLiteral("读作业状态出错：%1").arg(strWhy));  // 20261031 ZJH 记一条警告日志
    });
}

// 20261031 ZJH 收一次读状态的结果：更新作业目录与进度，训完、失败或心跳停了就往下走
void TrainRunner::applyPoll(quint64 nGen, const QString& strFoundJobDir, const SisterStatus& st, bool bProjectReachable) {
    m_bPollInFlight = false;                    // 20261031 ZJH 读收尾
    if (nGen != m_nGen || !m_bActive) return;   // 20261027 ZJH 读的时候放弃了
    const QString strOldText = m_strProgress;   // 20261027 ZJH 评审 I6：变了才通知界面
    const int nOldPercent = m_nPercent;         // 20261031 ZJH 旧的进度百分比
    const TrainJobState eOldState = m_rec.eState;  // 20261031 ZJH 旧的作业状态
    if (m_eStep == Step::WaitShared && m_rec.strJobDir.isEmpty() && !strFoundJobDir.isEmpty()) {  // 20261031 ZJH 等训练机时第一次找到作业目录
        m_rec.strJobDir = strFoundJobDir;   // 20261027 ZJH 训练机拉起了这单
        setState(TrainJobState::Running);   // 20261031 ZJH 转运行态
    }
    const bool bShared = m_req.eWhere == TrainWhere::Shared;  // 20261031 ZJH 是不是训练机训练
    if (m_eStep == Step::WaitShared && !bProjectReachable) {  // 20261031 ZJH 等训练机时工程目录不可达
        // 20261031 ZJH 进度一句：训练机断开，作业还在
        m_strProgress = QCoreApplication::translate("TrainRunner", "训练机断开（共享目录 %1 不可达）：作业还在，连上后接着显示").arg(m_rec.strProjectDir);
        m_nPercent = -1;  // 20261031 ZJH 进度说不出
    } else if (!m_rec.strJobDir.isEmpty()) {                  // 20261031 ZJH 知道作业目录
        const TrainProgressView v = trainProgressOf(st, now(), 60, bShared);  // 20261031 ZJH 按状态文件算进度，心跳 60 秒超时
        m_strProgress = v.strText;  // 20261031 ZJH 进度一句
        m_nPercent = v.nPercent;    // 20261031 ZJH 进度百分比
        if (m_eStep == Step::WaitShared) {  // 20261031 ZJH 在盯作业目录（训练机或重启后的孤儿进程）
            if (v.bFinished) {   // 20261027 ZJH 训练机训完：本机评估、打包（本机孤儿进程训完同样接着做）
                runStep(Step::Evaluate);    // 20261031 ZJH 下一步：评估
                return;                     // 20261031 ZJH 不再往下看
            }
            if (v.bFailed) {                // 20261031 ZJH 训练失败
                fail(v.strText);            // 20261031 ZJH 判这一单失败
                return;                     // 20261031 ZJH 不再往下看
            }
            if (!bShared && v.bStalled) {   // 20261027 ZJH 评审 I5：重启后盯的本机孤儿进程心跳停了 = 进程没了
                fail(v.strText);            // 20261031 ZJH 判这一单失败
                return;                     // 20261031 ZJH 不再往下看
            }
        }
    }
    // 20261031 ZJH 进度、百分比或状态变了才通知界面
    if (m_strProgress != strOldText || m_nPercent != nOldPercent || m_rec.eState != eOldState) emit changed();
}

}   // namespace quartz::ui
