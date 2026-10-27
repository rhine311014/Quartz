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
    QString s = str;
    s.replace(QRegularExpression(QStringLiteral(R"re([\\/:*?"<>|\s])re")), QStringLiteral("_"));
    return s.isEmpty() ? QStringLiteral("_") : s;   // 20261027 ZJH 全被换掉也留一个字
}

// 20261027 ZJH 输出里「前缀：路径」那一行的路径（姊妹项目按这两句报作业目录与包目录）
QString pathAfter(const QString& strLine, const QString& strPrefix) {
    const qsizetype n = strLine.indexOf(strPrefix);
    if (n < 0) return QString();   // 20261027 ZJH 不是这一行
    return QDir::cleanPath(strLine.mid(n + strPrefix.size()).trimmed());
}

// 20261027 ZJH 不要逐行输出时的空回调
ISisterCli::LineFn lineFnNone() { return [](const QString&) {}; }

// 20261027 ZJH 输出的最后一行有字的（失败时给人看）
QString lastLineOf(const QString& strAll) {
    const QStringList lst = strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (qsizetype i = lst.size() - 1; i >= 0; --i) {
        const QString s = lst.at(i).trimmed();
        if (!s.isEmpty()) return s;   // 20261027 ZJH 最后一行有字的
    }
    return QString();
}

// 20261027 ZJH 工程「训练」目录里最新（作业号最大）且有 status.json 的作业目录；没有 = 空。在后台线程上也能调（只碰参数）
QString newestJobDirOf(const QString& strProject) {
    const QDir dTrain(strProject + QStringLiteral("/训练"));   // i18n: skip（姊妹项目的目录名）
    for (const QString& strSub : dTrain.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        if (QFileInfo::exists(dTrain.filePath(strSub) + QStringLiteral("/status.json"))) return QDir::cleanPath(dTrain.filePath(strSub));
    }
    return QString();
}

}   // namespace

// ============================================================================
// ProcessSisterCli
// ============================================================================

ProcessSisterCli::ProcessSisterCli(const QString& strExe, QObject* pParent) : QObject(pParent), m_strExe(strExe) {}

ProcessSisterCli::~ProcessSisterCli() {
    if (m_pProc) {   // 20261027 ZJH 退出时还在跑：断开回调、杀掉（训练机那种不在这里跑）
        m_pProc->disconnect(this);
        m_pProc->kill();
        m_pProc->waitForFinished(2000);
        delete m_pProc;
    }
}

QString ProcessSisterCli::decodeLine(const QByteArray& ba) {
    const QString strUtf8 = QString::fromUtf8(ba);
    if (!strUtf8.contains(QChar::ReplacementCharacter)) return strUtf8;   // 20261027 ZJH 姊妹项目的 printf 是 UTF-8
    return QString::fromLocal8Bit(ba);   // 20261027 ZJH Qt 的错误输出走 ANSI 码页
}

bool ProcessSisterCli::start(const QStringList& lstArgs, LineFn fnLine, DoneFn fnDone, QString* pWhy) {
    if (m_pProc) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "姊妹项目的命令还在跑");
        return false;   // 20261027 ZJH 一次一条
    }
    if (!QFileInfo(m_strExe).isFile()) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "找不到姊妹项目：%1").arg(m_strExe);
        return false;   // 20261027 ZJH 没装 / 路径填错
    }
    m_fnLine = std::move(fnLine);
    m_fnDone = std::move(fnDone);
    m_baPending.clear();
    m_strAll.clear();
    m_pProc = new QProcess(this);
    m_pProc->setProcessChannelMode(QProcess::MergedChannels);   // 20261027 ZJH 错误输出也按行收（失败原因多在那边）
    m_pProc->setWorkingDirectory(QFileInfo(m_strExe).absolutePath());
    connect(m_pProc, &QProcess::readyRead, this, [this] {
        m_baPending += m_pProc->readAll();
        for (;;) {   // 20261027 ZJH 凑够一行交一行
            const qsizetype n = m_baPending.indexOf('\n');
            if (n < 0) break;
            const QString strLine = decodeLine(m_baPending.left(n)).trimmed();
            m_baPending.remove(0, n + 1);
            m_strAll += strLine + QLatin1Char('\n');
            if (m_fnLine) m_fnLine(strLine);
        }
    });
    connect(m_pProc, &QProcess::finished, this, [this](int nCode, QProcess::ExitStatus eStatus) {
        if (!m_baPending.isEmpty()) {   // 20261027 ZJH 最后一行没换行
            const QString strLine = decodeLine(m_baPending).trimmed();
            m_baPending.clear();
            m_strAll += strLine + QLatin1Char('\n');
            if (m_fnLine) m_fnLine(strLine);
        }
        QProcess* pDone = m_pProc;
        m_pProc = nullptr;            // 20261027 ZJH 先清：回调里可能起下一条
        pDone->deleteLater();
        const DoneFn fn = std::move(m_fnDone);
        const QString strAll = m_strAll;   // 20261027 ZJH 评审次要项：交一份拷贝（回调里起下一条会清 m_strAll）
        if (fn) fn(eStatus == QProcess::NormalExit ? nCode : -1, strAll);   // 20261027 ZJH 崩了 / 被杀 = -1
    });
    connect(m_pProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError eErr) {
        if (eErr != QProcess::FailedToStart || !m_pProc) return;   // 20261027 ZJH 只管起不来（别的错 finished 照样来）
        QProcess* pDone = m_pProc;
        m_pProc = nullptr;
        pDone->deleteLater();
        const DoneFn fn = std::move(m_fnDone);
        if (fn) fn(-2, QCoreApplication::translate("TrainRunner", "姊妹项目起不来：%1").arg(m_strExe));
    });
    m_pProc->start(m_strExe, lstArgs);
    return true;   // 20261027 ZJH 起了（起不来也经回调说）
}

void ProcessSisterCli::kill() {
    if (m_pProc) m_pProc->kill();   // 20261027 ZJH finished 照样回调
}

bool ProcessSisterCli::running() const { return m_pProc != nullptr; }

// ============================================================================
// TrainRunner
// ============================================================================

TrainRunner::TrainRunner(const QString& strJobsDir, const QString& strPackageRoot, QObject* pParent)
    : QObject(pParent), m_store(strJobsDir), m_strPackageRoot(strPackageRoot), m_pIo(std::make_unique<BackgroundIo>(QStringLiteral("train-io"))) {
    m_timer.setInterval(2000);   // 20261027 ZJH 每 2 s 读一次作业状态
    connect(&m_timer, &QTimer::timeout, this, &TrainRunner::pollNow);
    resumeOnStart();
}

TrainRunner::~TrainRunner() {
    m_timer.stop();
    m_pIo.reset();   // 20261027 ZJH 先停后台线程（限时；收尾不再投回来）
}

const QVector<TrainJobRecord>& TrainRunner::cachedList() const {
    if (!m_bCacheValid) {   // 20261027 ZJH 改过记录才重读
        m_vecCache = m_store.list();
        m_bCacheValid = true;
    }
    return m_vecCache;
}

bool TrainRunner::ioIdle() const { return !m_bPollInFlight && !m_bCopyInFlight && (!m_pIo || m_pIo->idle()); }

void TrainRunner::resumeOnStart() {
    // 20261027 ZJH 上次退出时没收尾的单。训练机的：那边照跑，接着盯。本机的：Quartz 崩了而姊妹进程还在训（评审 I5）——
    // 作业目录里心跳还新鲜就接着盯（盯的时候照样拦启动），否则判中断
    for (TrainJobRecord r : m_store.list()) {
        if (!trainJobActive(r.eState)) continue;
        bool bWatch = r.eWhere == TrainWhere::Shared;   // 20261027 ZJH 要不要接着盯
        if (r.eWhere == TrainWhere::Local) {
            const SisterStatus st = r.strJobDir.isEmpty() ? SisterStatus() : readSisterStatus(r.strJobDir);
            const bool bAlive = st.bReadable && (st.strState == QLatin1String("running") || st.strState == QLatin1String("probing"))
                                && st.nHeartbeatMs > 0 && now() - st.nHeartbeatMs < 60000;
            bWatch = bAlive;
        }
        if (!bWatch || m_bActive) {   // 20261027 ZJH 不盯了 / 已经在盯一单（只盯最新那单：list 新到旧）
            if (r.eWhere == TrainWhere::Local || m_bActive) {
                r.eState = TrainJobState::Failed;
                r.strMessage = QCoreApplication::translate("TrainRunner", "程序重启了，这单本机训练中断");
                r.nUpdatedMs = now();
                m_store.save(r, nullptr);
            }
            continue;
        }
        m_rec = r;
        m_req = Request();
        m_req.strStation = r.strStation;
        m_req.strNode = r.strNode;
        m_req.strRecipe = r.strRecipe;
        m_req.strToolType = r.strToolType;
        m_req.eWhere = r.eWhere;
        m_req.strPackageRoot = !r.strPackageRoot.isEmpty() ? r.strPackageRoot : m_strPackageRoot;   // 20261027 ZJH 评审 C3：打包要有包根
        m_bActive = true;
        m_eStep = Step::WaitShared;   // 20261027 ZJH 本机的孤儿进程也按「盯作业目录」走（进程不归我们管，只读它的状态）
        ++m_nGen;
        m_timer.start();
    }
    invalidateCache();
}

bool TrainRunner::busy() const { return m_bActive; }

QString TrainRunner::activeKey() const { return m_bActive ? m_rec.strStation + QLatin1Char('/') + m_rec.strNode : QString(); }

bool TrainRunner::blocksProduction(QString* pWhy) const {
    // 20261027 ZJH 本机在训（含放弃后姊妹进程还没退、重启后接着盯的孤儿进程）：一切启动都拒（裁定 A4-4，原型原话）。起标注工程不拦
    const bool bLocal = (m_bActive && m_req.eWhere == TrainWhere::Local) || (!m_bLabelBusy && m_pCli && m_pCli->running() && m_req.eWhere == TrainWhere::Local);
    if (!bLocal) return false;
    if (pWhy) {
        *pWhy = QCoreApplication::translate("TrainRunner", "本机正在训练 %1/%2，训完之前不能启动生产（急着开线就放弃这单、改送训练机）")
                    .arg(m_req.strStation, m_req.strNode);
    }
    return true;   // 20261027 ZJH 拦
}

bool TrainRunner::currentFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const {
    if (!m_rec.strId.isEmpty() && m_rec.strStation == strStation && m_rec.strNode == strNode) {
        *pOut = m_rec;
        return true;   // 20261027 ZJH 在途 / 刚收尾的那单
    }
    for (const TrainJobRecord& r : cachedList()) {
        if (r.strStation == strStation && r.strNode == strNode) {
            *pOut = r;
            return true;   // 20261027 ZJH 盘上这个节点最新那单
        }
    }
    return false;
}

bool TrainRunner::setState(TrainJobState eTo, const QString& strMessage) {
    if (!trainJobTransitionAllowed(m_rec.eState, eTo)) {
        QZ_LOGE("训练", QStringLiteral("作业 %1：%2 → %3 不合法，没改").arg(m_rec.strId, trainJobStateKey(m_rec.eState), trainJobStateKey(eTo)));
        return false;   // 20261027 ZJH 非法跳转：不改
    }
    m_rec.eState = eTo;
    if (!strMessage.isEmpty() || eTo == TrainJobState::Running) m_rec.strMessage = strMessage;
    persist();
    return true;
}

void TrainRunner::persist() {
    m_rec.nUpdatedMs = now();
    QString strErr;
    if (!m_store.save(m_rec, &strErr)) QZ_LOGE("训练", QStringLiteral("作业 %1 记录写不进去：%2").arg(m_rec.strId, strErr));
    invalidateCache();
}

void TrainRunner::copySamplesThen(const QString& strWorkRoot, const QVector<QPair<QString, QString>>& vecPairs, bool bShared,
                                  std::function<void(bool bOk, const QString& strWhy)> fnThen) {
    m_bCopyInFlight = true;
    TrainRunner* pSelf = this;   // 20261027 ZJH 收尾才用（BackgroundIo：本对象析构之后收尾一律不跑）
    const QString strUnreach = bShared ? QCoreApplication::translate("TrainRunner", "训练机断开（共享目录 %1 不可达）").arg(strWorkRoot)
                                       : QCoreApplication::translate("TrainRunner", "建不了训练工程目录：%1").arg(strWorkRoot);
    const QString strCopyFail = QCoreApplication::translate("TrainRunner", "样本图拷不进训练工程：%1");
    // 20261027 ZJH 活里只碰按值抓进去的东西（共享目录断了建目录会卡十几秒）
    m_pIo->post([strWorkRoot, vecPairs, strUnreach, strCopyFail, pSelf, fnThen](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
        bool bOk = true;
        QString strWhy;
        if (strWorkRoot.isEmpty() || !QDir().mkpath(strWorkRoot)) {
            bOk = false;
            strWhy = strUnreach;
        }
        for (const QPair<QString, QString>& pr : vecPairs) {
            if (!bOk || bCancel) break;
            if (!QDir().mkpath(pr.second)) {
                bOk = false;
                strWhy = strCopyFail.arg(pr.second);
                break;
            }
            const QDir dSrc(pr.first);
            for (const QString& strName : dSrc.entryList(QDir::Files)) {   // 20261027 ZJH 只拷这一层的图（OK/、NG/ 下就是图）
                const QString strDst = pr.second + QLatin1Char('/') + strName;
                if (QFileInfo::exists(strDst)) continue;   // 20261027 ZJH 重来一次：已经拷过的不拷
                if (!QFile::copy(dSrc.filePath(strName), strDst)) {
                    bOk = false;
                    strWhy = strCopyFail.arg(strDst);
                    break;
                }
            }
        }
        return [pSelf, fnThen, bOk, strWhy] {
            pSelf->m_bCopyInFlight = false;
            fnThen(bOk, strWhy);
        };
    }, [pSelf, fnThen](const QString& strWhy) {
        pSelf->m_bCopyInFlight = false;
        fnThen(false, strWhy);
    });
}

bool TrainRunner::submit(const Request& req, QString* pWhy) {
    if (m_bActive || m_bLabelBusy || (m_pCli && m_pCli->running())) {
        if (pWhy) *pWhy = m_bActive ? QCoreApplication::translate("TrainRunner", "已经有一单在训（%1/%2）：一次只训一单").arg(m_req.strStation, m_req.strNode)
                                    : QCoreApplication::translate("TrainRunner", "已经有一单在训：一次只训一单");
        return false;
    }
    if (!m_pCli) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）");
        return false;
    }
    if (req.strToolType != QLatin1String("DlAnomaly")) {   // 20261027 ZJH 裁定 A4-2：分类 / 分割的类别与掩模要在姊妹项目里标
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "分类 / 分割要先在姊妹项目里标注再训练（用「送去标注」）");
        return false;
    }
    m_req = req;
    if (m_req.strPackageRoot.isEmpty()) m_req.strPackageRoot = m_strPackageRoot;
    m_rec = TrainJobRecord();
    QStringList lstTaken;   // 20261027 ZJH 缓存里的作业号也算撞（同一秒连投两单）
    for (const TrainJobRecord& r : cachedList()) lstTaken << r.strId;
    m_rec.strId = m_store.newJobId(now(), lstTaken);
    m_rec.strStation = req.strStation;
    m_rec.strNode = req.strNode;
    m_rec.strRecipe = req.strRecipe;
    m_rec.strToolType = req.strToolType;
    m_rec.eWhere = req.eWhere;
    m_rec.strProjectDir = QDir::cleanPath(req.strWorkRoot + QLatin1Char('/') + safeName(req.strStation + QLatin1Char('_') + req.strNode) + QLatin1Char('_') + m_rec.strId);
    m_rec.strPackageRoot = m_req.strPackageRoot;
    m_rec.nOk = req.nOk;
    m_rec.nNg = req.nNg;
    m_rec.nCreatedMs = now();
    m_rec.eState = TrainJobState::Submitted;
    m_strProgress = QCoreApplication::translate("TrainRunner", "拷样本图…");
    m_nPercent = -1;
    m_bActive = true;
    ++m_nGen;
    persist();
    runStep(Step::CopyImages);
    emit changed();
    return true;   // 20261027 ZJH 投了（拷图 / 起工程失败经 changed 报，作业转失败）
}

bool TrainRunner::startLabelProject(const Request& req, QString* pWhy) {
    if (m_bActive || m_bLabelBusy || (m_pCli && m_pCli->running())) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "已经有一单在训：一次只训一单");
        return false;
    }
    if (!m_pCli) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）");
        return false;
    }
    const QString strTask = sisterTaskOfTool(req.strToolType);
    if (strTask.isEmpty()) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "这个工具不用训练");
        return false;
    }
    QStringList lstTaken;
    for (const TrainJobRecord& r : cachedList()) lstTaken << r.strId;
    const QString strId = m_store.newJobId(now(), lstTaken);   // 20261027 ZJH 借作业号的口径起工程名（不存作业记录）
    const QString strProject = QDir::cleanPath(req.strWorkRoot + QLatin1Char('/') + safeName(req.strStation + QLatin1Char('_') + req.strNode) + QStringLiteral("_label_") + strId);
    const QString strName = safeName(req.strRecipe + QLatin1Char('_') + req.strNode);
    m_bLabelBusy = true;
    m_strLabelKey = req.strStation + QLatin1Char('/') + req.strNode;
    m_strLabelMsg = QCoreApplication::translate("TrainRunner", "正在起标注工程…");
    const QString strTaskCopy = strTask;
    // 20261027 ZJH 评审 C1：OK/、NG/ 两档都拷进工程（训练机上才看得到），再对工程里那份起工程
    const QVector<QPair<QString, QString>> vecPairs{{req.strSampleDir + QStringLiteral("/OK"), strProject + QStringLiteral("/images/OK")},
                                                    {req.strSampleDir + QStringLiteral("/NG"), strProject + QStringLiteral("/images/NG")}};
    copySamplesThen(req.strWorkRoot, vecPairs, req.eWhere == TrainWhere::Shared, [this, strProject, strName, strTaskCopy](bool bOk, const QString& strWhy) {
        const auto fnEnd = [this](const QString& strMsg) {
            m_bLabelBusy = false;
            m_strLabelMsg = strMsg;
            emit changed();
        };
        if (!bOk) {
            fnEnd(strWhy);
            return;
        }
        if (!m_pCli) {
            fnEnd(QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）"));
            return;
        }
        const QStringList lstArgs{QStringLiteral("--init-project"), strProject + QStringLiteral("/images"), strProject, strName, QStringLiteral("--task"), strTaskCopy};
        QString strStartWhy;
        const bool bStarted = m_pCli->start(lstArgs, lineFnNone(), [fnEnd, strProject](int nRc, const QString& strAll) {
            fnEnd(nRc == 0 ? QCoreApplication::translate("TrainRunner", "标注工程建好了：%1（在姊妹项目里打开它，标注类别 / 缺陷、训练、导出交付包，再点「导入交付包…」）").arg(QDir::toNativeSeparators(strProject))
                           : QCoreApplication::translate("TrainRunner", "起标注工程失败（退出码 %1）：%2").arg(nRc).arg(lastLineOf(strAll)));
        }, &strStartWhy);
        if (!bStarted) fnEnd(strStartWhy);
    });
    emit changed();
    return true;   // 20261027 ZJH 起了
}

void TrainRunner::runStep(Step eStep) {
    m_eStep = eStep;
    const QString strName = safeName(m_rec.strRecipe + QLatin1Char('_') + m_rec.strNode);   // 20261027 ZJH 工程 / 作业 / 包的名字
    const quint64 nGen = m_nGen;   // 20261027 ZJH 回调认这一单
    if (eStep == Step::CopyImages) {
        // 20261027 ZJH 评审 C1：OK 图拷进工程的 images/OK（姊妹项目记图像目录的绝对路径，图不在工程里训练机上就找不到）
        const QVector<QPair<QString, QString>> vecPairs{{m_req.strSampleOkDir, m_rec.strProjectDir + QStringLiteral("/images/OK")}};
        copySamplesThen(m_req.strWorkRoot, vecPairs, m_req.eWhere == TrainWhere::Shared, [this, nGen](bool bOk, const QString& strWhy) {
            if (nGen != m_nGen) return;   // 20261027 ZJH 拷的时候放弃了
            if (!bOk) {
                fail(strWhy);
                return;
            }
            m_strProgress = QCoreApplication::translate("TrainRunner", "起训练工程…");
            runStep(Step::InitProject);
        });
        return;
    }
    QStringList lstArgs;   // 20261027 ZJH 这一步的命令行
    switch (eStep) {
    case Step::InitProject:
        lstArgs = {QStringLiteral("--init-project"), m_rec.strProjectDir + QStringLiteral("/images"), m_rec.strProjectDir, strName, QStringLiteral("--task"), sisterTaskOfTool(m_rec.strToolType)};
        break;
    case Step::Train:
        lstArgs = {QStringLiteral("--train-new"), m_rec.strProjectDir, QStringLiteral("--backend"), QStringLiteral("halcon"), QStringLiteral("--name"), strName};
        m_timer.start();   // 20261027 ZJH 训练那一步边跑边读进度
        break;
    case Step::Evaluate:
        m_strProgress = QCoreApplication::translate("TrainRunner", "评估中…");
        lstArgs = {QStringLiteral("--evaluate"), m_rec.strJobDir};
        break;
    case Step::Deploy:
        if (m_req.strPackageRoot.isEmpty()) {   // 20261027 ZJH 评审 C3：没有包根不往姊妹程序目录里乱打
            fail(QCoreApplication::translate("TrainRunner", "不知道交付包打到哪（没给包目录）"));
            return;
        }
        m_strProgress = QCoreApplication::translate("TrainRunner", "打交付包…");
        lstArgs = {QStringLiteral("--deploy"), m_rec.strJobDir, m_req.strPackageRoot, QStringLiteral("--name"), strName + QLatin1Char('_') + m_rec.strId};
        break;
    case Step::CopyImages:
    case Step::WaitShared:
    case Step::None:
        return;   // 20261027 ZJH 不起命令
    }
    if (!m_pCli) {   // 20261027 ZJH 评审 C3：重启后接着盯的单训完时可能还没配姊妹项目
        fail(QCoreApplication::translate("TrainRunner", "没配姊妹项目（训练设置里填 QuartzDLTool.exe 的路径）"));
        return;
    }
    QString strWhy;
    const bool bStarted = m_pCli->start(
        lstArgs, [this, nGen, eStep](const QString& strLine) { if (nGen == m_nGen) onLine(eStep, strLine); },
        [this, nGen, eStep](int nRc, const QString& strAll) {
            if (nGen == m_nGen) onStepDone(eStep, nRc, strAll);
            else emit changed();   // 20261027 ZJH 放弃了的那单的进程退了：启动闸跟着松（界面刷新）
        },
        &strWhy);
    if (!bStarted) fail(strWhy);
    emit changed();
}

void TrainRunner::onLine(Step eStep, const QString& strLine) {
    if (eStep == Step::Train) {
        const QString strJob = pathAfter(strLine, QStringLiteral("训练作业已建立："));   // i18n: skip（姊妹项目的输出）
        if (!strJob.isEmpty() && strJob != m_rec.strJobDir) {
            m_rec.strJobDir = strJob;   // 20261027 ZJH 作业目录（读进度、放弃写 stop）
            persist();
        }
    } else if (eStep == Step::Deploy) {
        const QString strPkg = pathAfter(strLine, QStringLiteral("交付包已生成："));   // i18n: skip（姊妹项目的输出）
        if (!strPkg.isEmpty()) m_rec.strPackageDir = strPkg;
    }
}

void TrainRunner::onStepDone(Step eStep, int nExitCode, const QString& strAll) {
    const QString strLast = lastLineOf(strAll);   // 20261027 ZJH 失败时给人看
    // 20261027 ZJH 逐行回调漏了（最后一行没换行就结束之类）：从全部输出里再找一次作业目录 / 包目录
    for (const QString& strLine : strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) onLine(eStep, strLine.trimmed());
    switch (eStep) {
    case Step::InitProject:
        if (nExitCode != 0) {
            fail(QCoreApplication::translate("TrainRunner", "起训练工程失败（退出码 %1）：%2").arg(nExitCode).arg(strLast));
            return;
        }
        if (m_req.eWhere == TrainWhere::Local) {
            setState(TrainJobState::Running);
            m_strProgress = QCoreApplication::translate("TrainRunner", "训练中（准备数据）");
            runStep(Step::Train);
        } else {
            // 20261027 ZJH 训练机：工程投好了，等那边的姊妹项目打开它训（没有守护进程，裁定 A4-3）
            m_eStep = Step::WaitShared;
            m_strProgress = QCoreApplication::translate("TrainRunner", "已投到训练机：在训练机上的姊妹项目里打开工程 %1 训练").arg(m_rec.strProjectDir);
            m_timer.start();
            emit changed();
        }
        return;
    case Step::Train:
        // 20261027 ZJH 评审 I9：输出里没报作业目录（姊妹项目改了措辞）时按工程「训练」目录里最新那个认
        if (m_rec.strJobDir.isEmpty()) {
            m_rec.strJobDir = newestJobDirOf(m_rec.strProjectDir);
            if (!m_rec.strJobDir.isEmpty()) persist();
        }
        if (nExitCode != 0) {
            const SisterStatus st = m_rec.strJobDir.isEmpty() ? SisterStatus() : readSisterStatus(m_rec.strJobDir);   // 20261027 ZJH 姊妹项目把原因写在 status.json 里
            fail(QCoreApplication::translate("TrainRunner", "训练失败（退出码 %1）：%2").arg(nExitCode).arg(!st.strMessage.isEmpty() ? st.strMessage : strLast));
            return;
        }
        if (m_rec.strJobDir.isEmpty()) {
            fail(QCoreApplication::translate("TrainRunner", "训练跑完了，但没报作业目录（姊妹项目版本对不上？）：%1").arg(strLast));
            return;
        }
        m_timer.stop();
        m_nPercent = 100;
        runStep(Step::Evaluate);
        return;
    case Step::Evaluate:
        // 20261027 ZJH 评估没做成不挡打包（模型是好的，只是少一句评估）：记一句接着打包
        if (nExitCode != 0) m_rec.strMessage = QCoreApplication::translate("TrainRunner", "评估没做成（退出码 %1）：%2").arg(nExitCode).arg(strLast);
        runStep(Step::Deploy);
        return;
    case Step::Deploy: {
        // 20261027 ZJH 评审 I9：输出里没报包目录时按「包根 / 包名」认
        if (m_rec.strPackageDir.isEmpty()) {
            const QString strGuess = m_req.strPackageRoot + QLatin1Char('/') + safeName(m_rec.strRecipe + QLatin1Char('_') + m_rec.strNode) + QLatin1Char('_') + m_rec.strId;
            if (QFileInfo::exists(strGuess + QStringLiteral("/manifest.json"))) m_rec.strPackageDir = QDir::cleanPath(strGuess);
        }
        QString strName, strWhy;
        if (nExitCode != 0 || m_rec.strPackageDir.isEmpty() || !peekPackageFor(m_rec.strPackageDir, m_rec.strToolType, &strName, &strWhy)) {
            fail(nExitCode != 0 ? QCoreApplication::translate("TrainRunner", "打交付包失败（退出码 %1）：%2").arg(nExitCode).arg(strLast)
                                : QCoreApplication::translate("TrainRunner", "打出来的交付包不对：%1").arg(strWhy.isEmpty() ? strLast : strWhy));
            return;
        }
        finishOk();
        return;
    }
    case Step::CopyImages:
    case Step::WaitShared:
    case Step::None:
        return;
    }
}

void TrainRunner::finishOk() {
    m_timer.stop();
    m_rec.eval = readSisterEval(m_rec.strJobDir);
    if (m_rec.eState == TrainJobState::Submitted) setState(TrainJobState::Running);   // 20261027 ZJH 训练机那种：先补一步「进行」
    const QString strKeep = m_rec.strMessage;   // 20261027 ZJH 评估没做成的那句留着
    setState(TrainJobState::Done, strKeep);
    m_bActive = false;
    m_eStep = Step::None;
    m_nPercent = 100;
    m_strProgress = QCoreApplication::translate("TrainRunner", "训好了，待部署");
    emit changed();
}

void TrainRunner::fail(const QString& strWhy) {
    m_timer.stop();
    QZ_LOGW("训练", QStringLiteral("作业 %1 失败：%2").arg(m_rec.strId, strWhy));
    setState(TrainJobState::Failed, strWhy);
    m_bActive = false;
    m_eStep = Step::None;
    m_strProgress = strWhy;
    emit changed();
}

bool TrainRunner::abandon(const QString& strId, QString* pWhy) {
    if (m_bActive && m_rec.strId == strId) {
        const Step eWas = m_eStep;   // 20261027 ZJH 停在哪一步
        ++m_nGen;   // 20261027 ZJH 之后的回调都不认这一单
        const quint64 nGenAfter = m_nGen;
        m_timer.stop();
        if (eWas == Step::Train && !m_rec.strJobDir.isEmpty()) {
            QFile fStop(m_rec.strJobDir + QStringLiteral("/stop"));   // 20261027 ZJH 姊妹项目每批查它：干净地停（锁、显存都放掉）
            if (fStop.open(QIODevice::WriteOnly)) fStop.close();
        } else if (m_pCli && m_pCli->running()) {
            m_pCli->kill();   // 20261027 ZJH 评审 I4：起工程 / 评估 / 打包不看 stop；训练还没报作业目录——当场杀
        }
        if (m_pCli && m_pCli->running()) {
            // 20261027 ZJH 写了 stop 还不退（卡在一批里，或姊妹项目开跑前把残留的 stop 删了）：到点杀，启动闸别一直关着。
            // 评审 I4：认代号——这之间起了别的单（标注工程之类）就不杀
            const std::weak_ptr<ISisterCli> wCli = m_pCli;
            QTimer::singleShot(m_nAbandonKillMs, this, [this, wCli, nGenAfter] {
                const std::shared_ptr<ISisterCli> pCli = wCli.lock();
                if (pCli && pCli->running() && !m_bActive && !m_bLabelBusy && m_nGen == nGenAfter) pCli->kill();
            });
        }
        setState(TrainJobState::Abandoned, QCoreApplication::translate("TrainRunner", "放弃了"));
        m_bActive = false;
        m_eStep = Step::None;
        m_strProgress = QCoreApplication::translate("TrainRunner", "放弃了");
        emit changed();
        return true;   // 20261027 ZJH 放弃了在途那单
    }
    if (!m_bActive && m_rec.strId == strId && m_rec.eState == TrainJobState::Done) {   // 20261027 ZJH 训好了不要：放弃这一版
        setState(TrainJobState::Abandoned, QCoreApplication::translate("TrainRunner", "放弃了这一版模型"));
        m_strProgress = QCoreApplication::translate("TrainRunner", "放弃了这一版模型");
        emit changed();
        return true;
    }
    // 20261027 ZJH 评审 C2：不是内存里那单（别的节点的、重启后的）：读盘改，只认「训好了待部署」
    TrainJobRecord r;
    if (strId.isEmpty() || !m_store.load(strId, &r, nullptr) || r.eState != TrainJobState::Done) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "没有在训或待部署的作业");
        return false;
    }
    r.eState = TrainJobState::Abandoned;
    r.strMessage = QCoreApplication::translate("TrainRunner", "放弃了这一版模型");
    r.nUpdatedMs = now();
    if (!m_store.save(r, pWhy)) return false;
    invalidateCache();
    emit changed();
    return true;
}

bool TrainRunner::markDeployed(const QString& strId, const QString& strDeployedRel, QString* pWhy) {
    const auto fnApply = [&](TrainJobRecord* pRec) -> bool {
        if (pRec->eState != TrainJobState::Deployed && !trainJobTransitionAllowed(pRec->eState, TrainJobState::Deployed)) {
            if (pWhy) *pWhy = QCoreApplication::translate("TrainRunner", "这单不是「训好了待部署」");
            return false;
        }
        pRec->eState = TrainJobState::Deployed;   // 20261027 ZJH 评审 I8：撤销部署后再部署 = 已是「部署」，只更新去处
        pRec->strDeployedRel = strDeployedRel;
        pRec->nUpdatedMs = now();
        return true;
    };
    if (m_rec.strId == strId && !m_bActive) {
        if (!fnApply(&m_rec)) return false;
        persist();
        m_strProgress.clear();
        emit changed();
        return true;   // 20261027 ZJH 记上了
    }
    TrainJobRecord r;   // 20261027 ZJH 不是内存里那单（重启后）：读盘改
    if (!m_store.load(strId, &r, pWhy)) return false;
    if (!fnApply(&r)) return false;
    const bool bOk = m_store.save(r, pWhy);
    invalidateCache();
    emit changed();
    return bOk;
}

void TrainRunner::pollNow() {
    if (!m_bActive || m_bPollInFlight) return;   // 20261027 ZJH 没在途 / 上一次还没回来
    if (m_eStep != Step::Train && m_eStep != Step::WaitShared) return;   // 20261027 ZJH 只有这两步要读
    m_bPollInFlight = true;
    const quint64 nGen = m_nGen;
    const bool bFind = m_eStep == Step::WaitShared && m_rec.strJobDir.isEmpty();
    const QString strProject = m_rec.strProjectDir;
    const QString strJob = m_rec.strJobDir;
    TrainRunner* pSelf = this;   // 20261027 ZJH 收尾才用（BackgroundIo：本对象析构之后收尾一律不跑）
    // 20261027 ZJH 活里只碰按值抓进去的路径（训练机断了，打开共享目录的文件可能卡十几秒，不能在界面线程上读）
    m_pIo->post([bFind, strProject, strJob, nGen, pSelf](const std::atomic_bool&) -> BackgroundIo::Done {
        const QString strFound = bFind ? newestJobDirOf(strProject) : strJob;
        const SisterStatus st = strFound.isEmpty() ? SisterStatus() : readSisterStatus(strFound);
        const bool bReach = strProject.isEmpty() || QFileInfo::exists(strProject);   // 20261027 ZJH 工程目录还在不在（训练机断开）
        return [pSelf, nGen, strFound, st, bReach] { pSelf->applyPoll(nGen, strFound, st, bReach); };
    }, [this](const QString& strWhy) {
        m_bPollInFlight = false;
        QZ_LOGW("训练", QStringLiteral("读作业状态出错：%1").arg(strWhy));
    });
}

void TrainRunner::applyPoll(quint64 nGen, const QString& strFoundJobDir, const SisterStatus& st, bool bProjectReachable) {
    m_bPollInFlight = false;
    if (nGen != m_nGen || !m_bActive) return;   // 20261027 ZJH 读的时候放弃了
    const QString strOldText = m_strProgress;   // 20261027 ZJH 评审 I6：变了才通知界面
    const int nOldPercent = m_nPercent;
    const TrainJobState eOldState = m_rec.eState;
    if (m_eStep == Step::WaitShared && m_rec.strJobDir.isEmpty() && !strFoundJobDir.isEmpty()) {
        m_rec.strJobDir = strFoundJobDir;   // 20261027 ZJH 训练机拉起了这单
        setState(TrainJobState::Running);
    }
    const bool bShared = m_req.eWhere == TrainWhere::Shared;
    if (m_eStep == Step::WaitShared && !bProjectReachable) {
        m_strProgress = QCoreApplication::translate("TrainRunner", "训练机断开（共享目录 %1 不可达）：作业还在，连上后接着显示").arg(m_rec.strProjectDir);
        m_nPercent = -1;
    } else if (!m_rec.strJobDir.isEmpty()) {
        const TrainProgressView v = trainProgressOf(st, now(), 60, bShared);
        m_strProgress = v.strText;
        m_nPercent = v.nPercent;
        if (m_eStep == Step::WaitShared) {
            if (v.bFinished) {   // 20261027 ZJH 训练机训完：本机评估、打包（本机孤儿进程训完同样接着做）
                runStep(Step::Evaluate);
                return;
            }
            if (v.bFailed) {
                fail(v.strText);
                return;
            }
            if (!bShared && v.bStalled) {   // 20261027 ZJH 评审 I5：重启后盯的本机孤儿进程心跳停了 = 进程没了
                fail(v.strText);
                return;
            }
        }
    }
    if (m_strProgress != strOldText || m_nPercent != nOldPercent || m_rec.eState != eOldState) emit changed();
}

}   // namespace quartz::ui
