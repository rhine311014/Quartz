#pragma once
// 20261027 ZJH A4-a4a（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md 裁定 A4-1…A4-6）：AI 工具的训练作业——
// Quartz 这一侧的作业状态机、作业记录（不随配方：<数据根>/train/jobs/<作业号>.json）、姊妹项目（QuartzDLTool）作业目录的读回
//（status.json → 状态与进度；评估 report.json + ckpt/best.anomaly.json → 漏检 / 误判 / 推荐线）、交付包的轻量核对（清单种类与工具相符）。
// 全是纯函数 / 读文件，不起进程（起进程在 TrainRunner）
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261027 ZJH 作业在 Quartz 这一侧的状态（裁定 A4-3：训练机那边的细状态 queued / probing / running 都算「进行」）
enum class TrainJobState {
    Submitted,   // 投递了（工程与作业目录建好，还没跑起来 / 训练机还没拉起）
    Running,     // 进行中（姊妹那边在训、或训完了在评估 / 打包）
    Done,        // 训完、评估过、包打好了，待部署
    Failed,      // 失败（姊妹报错、命令行退出码不对、心跳停了被判死）
    Abandoned,   // 放弃（人点的；本机在训时写 stop 文件）
    Deployed,    // 部署到配方了
};
QString trainJobStateKey(TrainJobState eState);                        // 20261027 ZJH 存盘的键（submitted / running / …）
TrainJobState trainJobStateFromKey(const QString& strKey, bool* pOk);  // 20261027 ZJH 反过来；不认识 *pOk = 假、交回 Failed
// 20261027 ZJH 合法跳转（非法的拒）：投递 → 进行 → 完成 → 部署；投递 / 进行 → 失败；投递 / 进行 / 完成 → 放弃。终态（失败 / 放弃 / 部署）不再动
bool trainJobTransitionAllowed(TrainJobState eFrom, TrainJobState eTo);
bool trainJobActive(TrainJobState eState);   // 20261027 ZJH 在途（投递 / 进行）：同一个节点在途时不能再送

// 20261027 ZJH 训练在哪（裁定 A4-3 / A4-4）
enum class TrainWhere { Local, Shared };
QString trainWhereKey(TrainWhere eWhere);   // 20261027 ZJH local / shared

// 20261027 ZJH 评估一句（异常检测：漏检 = escape、误判 = overkill、推荐线；分类 / 分割本片不自动训，留空）
struct TrainEval {
    bool   bHas = false;           // 读到了评估报告
    int    nMiss = -1;             // 漏检张数（-1 = 报告里没有）
    int    nOverkill = -1;         // 误判张数
    bool   bHasThreshold = false;  // 有推荐线
    double dThreshold = 0.0;       // 推荐线（异常分数）
    double dAuc = -1.0;            // AUC（-1 = 没有）
    int    nOkImages = -1;         // 20261027 ZJH 评审 I7：评估里几张 OK、几张 NG（-1 = 报告里没有）——没有 NG 时漏检无从谈起
    int    nNgImages = -1;         // 20261031 ZJH 评估里几张 NG（-1 = 报告里没有）
};

// 20261027 ZJH 一单作业的记录（不随配方，换配方不丢在途作业；部署时核配方 / 工位 / 节点对不对得上，裁定 A4-6）
struct TrainJobRecord {
    QString       strId;           // 作业号（yyyyMMdd-HHmmss[-n]，同姊妹项目的口径）
    QString       strStation;      // 工位
    QString       strNode;         // 节点（方案名）
    QString       strRecipe;       // 配方名
    QString       strToolType;     // DlAnomaly / DlClassify / DlSegment
    TrainWhere    eWhere = TrainWhere::Local;   // 训练在哪
    QString       strProjectDir;   // 姊妹工程目录
    QString       strJobDir;       // 作业目录（<工程>/训练/<作业号>）
    QString       strPackageDir;   // 打出来的交付包（完成后）
    QString       strPackageRoot;  // 20261027 ZJH 评审 C3：包打到哪个目录（重启后接着盯的单打包要用）
    QString       strDeployedRel;  // 20261027 ZJH 评审 I8：部署到配方里的哪一份（相对配方目录；撤销部署后能再部署回来）
    TrainJobState eState = TrainJobState::Submitted;   // 状态
    int           nOk = 0;         // 用了几张 OK 样本
    int           nNg = 0;         // 用了几张 NG 样本
    TrainEval     eval;            // 评估
    QString       strMessage;      // 失败 / 放弃 / 断开的原因（给人看）
    qint64        nCreatedMs = 0;  // 投递时刻（墙钟毫秒）
    qint64        nUpdatedMs = 0;  // 最后一次改记录的时刻

    QJsonObject toJson() const;    // 20261031 ZJH 转成存盘的 JSON（可选项没有就不写）
    static bool fromJson(const QJsonObject& o, TrainJobRecord* pOut, QString* pErr);   // 20261027 ZJH 缺键 / 状态不认识交回假
};

// 20261027 ZJH 作业记录的目录（一单一个 json，QSaveFile 写完才换）
class TrainJobStore {
public:
    explicit TrainJobStore(const QString& strDir);  // 20261031 ZJH 作业记录目录（构造时规整路径写法）
    QString dir() const { return m_strDir; }        // 20261031 ZJH 记录所在目录（已规整）
    bool save(const TrainJobRecord& rec, QString* pErr) const;  // 20261031 ZJH 存一单（按作业号命名，写完才换），失败写原因
    bool load(const QString& strId, TrainJobRecord* pOut, QString* pErr) const;  // 20261031 ZJH 按作业号读一单，读不到或不认识交回假
    QVector<TrainJobRecord> list() const;   // 20261027 ZJH 全部（新到旧；读坏的跳过）
    // 20261027 ZJH 这个工位 / 节点最近一单（不论状态；没有 = 交回假）
    bool latestFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const;
    // 20261027 ZJH 新作业号：yyyyMMdd-HHmmss，撞了加 -2、-3…（本目录里已有的与 lstTaken 都算撞）
    QString newJobId(qint64 nNowMs, const QStringList& lstTaken = {}) const;

private:
    QString m_strDir;  // 20261031 ZJH 作业记录目录（规整过的路径）
};

// 20261027 ZJH 姊妹作业目录的 status.json（键见设计 §0；读不到 = bReadable 假，训练机断开或还没建）
struct SisterStatus {
    bool    bReadable = false;   // 读得到、是 JSON 对象
    QString strState;            // pending / queued / probing / running / finished / failed / stopped
    int     nEpoch = 0;          // 当前第几轮
    int     nEpochTotal = 0;     // 一共几轮
    qint64  nHeartbeatMs = 0;    // 最后一次心跳（墙钟毫秒；0 = 没有）
    QString strMessage;          // 失败原因
};
SisterStatus readSisterStatus(const QString& strJobDir);  // 20261031 ZJH 读姊妹作业目录下的 status.json
// 20261027 ZJH 评估读回：<作业>/评估/<子目录>/report.json 里最新那份的 anomaly 段（escape / overkill / auc / threshold）；
// 推荐线以 ckpt/best.anomaly.json 的 threshold 为准（训完按训练 + 验证集算的那条）。都没有 = bHas 假
TrainEval readSisterEval(const QString& strJobDir);

// 20261027 ZJH 进度一句（界面显示）：百分比（-1 = 说不出）、一句话、心跳停了没有
struct TrainProgressView {
    int     nPercent = -1;     // 训练进度
    QString strText;           // 「训练中 35%（第 7 / 20 轮）」/「排队中（训练机上的姊妹项目还没拉起）」/…
    bool    bStalled = false;  // 心跳超过 nHeartbeatTimeoutS 秒没动（训练机上的作业停了）
    bool    bFinished = false;  // 姊妹那边训完了
    bool    bFailed = false;   // 姊妹那边失败 / 被停了（strText 带原因）
};
// 20261027 ZJH 评审次要项：bShared 决定文案（训练机 / 本机）
TrainProgressView trainProgressOf(const SisterStatus& st, qint64 nNowMs, int nHeartbeatTimeoutS = 60, bool bShared = true);

// 20261027 ZJH 交付包的轻量核对（不载模型；真载在工具的准备会话里）：manifest.json 读得到、qdl_version 是 "1"、kind 与工具相符、
// format 是 hdl、类别名不空、输入宽高 > 0、通道 1 / 3、值域上 > 下、权重文件在（同 DlPackage readManifest 的拒收条件，评审 I3）。
// 不过交回假、*pWhy 说原因；过了 *pName 交回包名（目录名）
bool peekPackageFor(const QString& strDir, const QString& strToolType, QString* pName, QString* pWhy);
QString dlKindOfTool(const QString& strToolType);   // 20261027 ZJH DlAnomaly → anomaly、DlClassify → classify、DlSegment → segment，别的空
QString sisterTaskOfTool(const QString& strToolType);   // 20261027 ZJH 姊妹项目的 task 键：anomaly_detection / classification / semantic_segmentation

}   // namespace quartz::ui
