#pragma once
// 20261027 ZJH A4-a4b（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md 裁定 A4-2…A4-4、§3 实做记录）：送去训练的执行器。
// 只用姊妹项目（QuartzDLTool.exe）现有的命令行（裁定 A4-1，不改它）：
//   --init-project <工程目录>/images <工程目录> <名> --task anomaly_detection   起工程（异常检测只用良品，不要标注）
//   --train-new <工程目录> --backend halcon --name <名>                    建作业并同步训完（输出「训练作业已建立：<作业目录>」）
//   --evaluate <作业目录>                                                   评估（评估/<子目录>/report.json）
//   --deploy <作业目录> <输出目录> --name <包名>                             打交付包（输出「交付包已生成：<包目录>」）
// 起工程之前先把样本图拷进工程目录的 images/（评审 C1：姊妹项目记的是图像目录的绝对路径，图不在工程里，训练机上就找不到；
// 拷一份也挡住训练中途撤掉加样本）。拷图、建目录、读作业状态都走后台线程（训练机共享目录断了会卡十几秒）。
// 本机：拷图 → 起工程 → 训练（边跑边读作业目录的 status.json 报进度）→ 评估 → 打包；训练机（共享目录）：本机只拷图、起工程（工程建在共享根下），
// 训练机上开着姊妹项目、打开这个工程训（没有守护进程）；本机盯着工程的「训练」目录，出现作业就跟它的进度，训完本机评估、打包。
// 一次只跑一单（一张卡一单，同姊妹项目）。命令行经 ISisterCli 这道缝起：真实现是 QProcess，用例换假的（写约定的文件、回约定的输出）
#include "TrainJob.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <functional>
#include <memory>

class QProcess;  // 20261031 ZJH 真实现里起进程用，头文件只用指针

namespace quartz::ui {

class BackgroundIo;   // 20261027 ZJH 拷图、建目录、读作业状态挪出界面线程

// 20261027 ZJH 姊妹项目命令行的缝：同一时刻只起一条；回调都在界面线程上
class ISisterCli {
public:
    using LineFn = std::function<void(const QString& strLine)>;              // 20261027 ZJH 每一行输出（标准输出与错误输出合并）
    using DoneFn = std::function<void(int nExitCode, const QString& strAll)>;   // 20261027 ZJH 结束：退出码（起不来 / 被杀 = 负数）与全部输出
    virtual ~ISisterCli() = default;      // 20261031 ZJH 虚析构：经接口指针删除时也能走到实现类
    virtual bool start(const QStringList& lstArgs, LineFn fnLine, DoneFn fnDone, QString* pWhy) = 0;   // 20261027 ZJH 起不来交回假
    virtual void kill() = 0;              // 20261027 ZJH 杀掉在跑的那条（DoneFn 照样回一次，退出码负数）
    virtual bool running() const = 0;     // 20261027 ZJH 有一条在跑
};

// 20261027 ZJH 真实现：QProcess 起 exe（工作目录 = exe 所在目录；输出按 UTF-8 解，解出替换字符时退回本地码页——Qt 的错误输出走 ANSI 码页）
class ProcessSisterCli : public QObject, public ISisterCli {
    Q_OBJECT
public:
    explicit ProcessSisterCli(const QString& strExe, QObject* pParent = nullptr);  // 20261031 ZJH 构造：记下姊妹项目程序的路径
    ~ProcessSisterCli() override;  // 20261031 ZJH 析构：还在跑就断开回调并杀掉
    bool start(const QStringList& lstArgs, LineFn fnLine, DoneFn fnDone, QString* pWhy) override;  // 20261031 ZJH 起一条命令，接好逐行与结束回调
    void kill() override;          // 20261031 ZJH 杀掉在跑的那条
    bool running() const override;                     // 20261031 ZJH 有一条在跑
    static QString decodeLine(const QByteArray& ba);   // 20261027 ZJH 评审 I9：UTF-8 解出替换字符时按本地码页再解一次

private:
    QString   m_strExe;              // exe 路径
    QProcess* m_pProc = nullptr;     // 在跑的那条（结束即删）
    QByteArray m_baPending;          // 还没凑成一行的输出
    QString   m_strAll;              // 全部输出
    LineFn    m_fnLine;              // 20261031 ZJH 逐行回调
    DoneFn    m_fnDone;              // 20261031 ZJH 结束回调
};

// 20261031 ZJH 送去训练的执行器：拷图、起工程、训练、评估、打包，一次只跑一单
class TrainRunner : public QObject {
    Q_OBJECT
public:
    // 20261027 ZJH 送去训练的一单
    struct Request {
        QString    strStation;      // 工位
        QString    strNode;         // 节点（方案名）
        QString    strRecipe;       // 配方名
        QString    strToolType;     // 工具类型（只收 DlAnomaly：分类 / 分割要在姊妹项目里标，见裁定 A4-2）
        TrainWhere eWhere = TrainWhere::Local;   // 训练在哪
        QString    strSampleOkDir;  // 样本库的 OK/ 目录（异常检测工程只用良品）
        QString    strSampleDir;    // 样本库目录（标注工程：OK/ 与 NG/ 都进）
        QString    strWorkRoot;     // 工程放哪：本机 = <程序根>/train/projects；训练机 = 共享根
        QString    strPackageRoot;  // 交付包打到哪（<程序根>/train/packages；部署时再拷进配方）
        int        nOk = 0;         // 用了几张 OK
        int        nNg = 0;         // 库里几张 NG（只记，不训）
    };
    using ClockFn = std::function<qint64()>;   // 20261027 ZJH 墙钟毫秒（用例换假钟：心跳超时）

    // 20261027 ZJH strPackageRoot：重启后接着盯的单、老记录没记包根时打包用（评审 C3）
    explicit TrainRunner(const QString& strJobsDir, const QString& strPackageRoot = QString(), QObject* pParent = nullptr);
    ~TrainRunner() override;  // 20261031 ZJH 析构：停定时器与后台线程
    void setCli(std::shared_ptr<ISisterCli> pCli) { m_pCli = std::move(pCli); }   // 20261027 ZJH 空 = 没配姊妹项目；有单在跑时别换（界面挡着）
    bool hasCli() const { return m_pCli != nullptr; }       // 20261031 ZJH 配了姊妹项目
    void setClock(ClockFn fn) { m_fnClock = std::move(fn); }     // 20261031 ZJH 换墙钟，用例用假钟
    void setPollMs(int nMs) { m_timer.setInterval(nMs); }   // 20261027 ZJH 读作业状态的间隔（缺省 2 s）
    void setAbandonKillMs(int nMs) { m_nAbandonKillMs = nMs; }   // 20261027 ZJH 放弃后多久还不退就杀（缺省 60 s；用例压短）

    bool submit(const Request& req, QString* pWhy);   // 20261027 ZJH 投一单；忙 / 没配 / 不是异常检测交回假（拷图、起工程失败经 changed 报）
    // 20261027 ZJH 裁定 A4-2：分类 / 分割只起一个标注工程（类别 / 掩模在姊妹项目里标、训、导出交付包，再「导入交付包…」）；不进作业记录
    bool startLabelProject(const Request& req, QString* pWhy);
    bool labelBusy() const { return m_bLabelBusy; }          // 20261031 ZJH 正在起标注工程
    QString labelMessage() const { return m_strLabelMsg; }   // 20261027 ZJH 最近一次起标注工程的结果一句
    QString labelKey() const { return m_strLabelKey; }       // 20261027 ZJH 那一句是哪个「工位/节点」的
    // 20261027 ZJH 评审 C2：放弃作业号 strId 那一单（在途：停；训完待部署：放弃这一版；盘上的记录照样改）
    bool abandon(const QString& strId, QString* pWhy);
    // 20261027 ZJH 部署成功后记一笔：作业转「部署」、记下部署到配方里的哪一份（相对配方目录）。再部署（撤销部署之后）也调它：只更新那一份
    bool markDeployed(const QString& strId, const QString& strDeployedRel, QString* pWhy);
    bool busy() const;                                 // 20261027 ZJH 有一单在途
    // 20261027 ZJH 启动闸（裁定 A4-4）：本机正在训练时交回真、*pWhy 是原型那句拒因
    bool blocksProduction(QString* pWhy) const;
    bool currentFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const;   // 20261027 ZJH 这个节点最近一单（在途优先）
    QString activeKey() const;                         // 20261027 ZJH 在途那单是哪个「工位/节点」的（没有 = 空）
    QString progressText() const { return m_strProgress; }   // 20261027 ZJH 在途那单的进度一句
    int progressPercent() const { return m_nPercent; }       // 20261027 ZJH -1 = 说不出
    void pollNow();                                    // 20261027 ZJH 读一次作业状态（后台读、界面线程收尾；上一次还没回来就不再排）
    bool pollIdle() const { return !m_bPollInFlight; }  // 20261027 ZJH 用例：读回来了
    bool ioIdle() const;                               // 20261027 ZJH 用例：后台的拷图 / 读状态都收尾了
    TrainJobStore& store() { return m_store; }         // 20261031 ZJH 作业记录存储

signals:
    void changed();   // 20261027 ZJH 在途那单的状态 / 进度变了（界面刷新）

private:
    enum class Step { None, CopyImages, InitProject, Train, WaitShared, Evaluate, Deploy };  // 20261031 ZJH 训练流水线的步骤
    void runStep(Step eStep);  // 20261031 ZJH 跑某一步
    void onStepDone(Step eStep, int nExitCode, const QString& strAll);                       // 20261031 ZJH 某一步的命令结束了
    void onLine(Step eStep, const QString& strLine);  // 20261031 ZJH 某一步的命令输出了一行
    void fail(const QString& strWhy);                 // 20261031 ZJH 这一单失败
    void finishOk();  // 20261031 ZJH 这一单训好了
    bool setState(TrainJobState eTo, const QString& strMessage = QString());  // 20261031 ZJH 改作业状态，跳转不合法就拒绝
    void persist();   // 20261031 ZJH 把在途那单写盘
    void invalidateCache() const { m_bCacheValid = false; }                   // 20261031 ZJH 作废作业记录缓存
    const QVector<TrainJobRecord>& cachedList() const;   // 20261027 ZJH 评审 I6：作业记录读一次缓存住（页面每次刷新都问）
    // 20261027 ZJH 后台拷图：vecPairs = （源目录, 目标目录）；先建 strWorkRoot（不可达 = 训练机断开）。完了在界面线程上调 fnThen(成没成, 原因)
    void copySamplesThen(const QString& strWorkRoot, const QVector<QPair<QString, QString>>& vecPairs, bool bShared,
                         std::function<void(bool bOk, const QString& strWhy)> fnThen);
    qint64 now() const { return m_fnClock ? m_fnClock() : QDateTime::currentMSecsSinceEpoch(); }  // 20261031 ZJH 墙钟毫秒：有假钟用假钟
    void applyPoll(quint64 nGen, const QString& strFoundJobDir, const SisterStatus& st, bool bProjectReachable);  // 20261031 ZJH 收一次读作业状态的结果
    void resumeOnStart();                  // 构造时：上次没收尾的单（本机的：进程还在跑就接着盯，不在了判中断；训练机的接着盯）

    TrainJobStore m_store;       // 20261031 ZJH 作业记录存储
    QString  m_strPackageRoot;   // 构造给的包根（老记录 / 重启后用）
    std::shared_ptr<ISisterCli> m_pCli;  // 20261031 ZJH 姊妹项目命令行的缝，空表示没配
    ClockFn  m_fnClock;          // 20261031 ZJH 墙钟，空就用系统时间
    QTimer   m_timer;            // 读作业状态
    bool     m_bActive = false;  // 有一单在途
    Step     m_eStep = Step::None;  // 20261031 ZJH 在途那单走到哪一步
    Request  m_req;              // 在途那单的请求
    TrainJobRecord m_rec;        // 在途 / 最近那单
    QString  m_strProgress;      // 进度一句
    int      m_nPercent = -1;    // 进度
    quint64  m_nGen = 0;         // 第几单（放弃后旧命令的回调认得出不是这一单）
    int      m_nAbandonKillMs = 60000;   // 放弃后多久还不退就杀
    std::unique_ptr<BackgroundIo> m_pIo;   // 拷图、读作业状态的后台线程
    bool     m_bLabelBusy = false;         // 正在起标注工程（含拷图）
    QString  m_strLabelMsg;                // 起标注工程的结果一句
    QString  m_strLabelKey;                // 那一句是哪个「工位/节点」的
    bool     m_bPollInFlight = false;      // 一次读还没回来
    bool     m_bCopyInFlight = false;      // 一次拷图还没回来
    mutable QVector<TrainJobRecord> m_vecCache;   // 作业记录缓存（新到旧）
    mutable bool m_bCacheValid = false;           // 20261031 ZJH 缓存是否有效
};

}   // namespace quartz::ui
