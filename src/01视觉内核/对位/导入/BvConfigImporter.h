#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器——把 BV 的 VSConfig 目录导入成
//   ① 一份 AlignConfig（方案 align 段：BV 工位、平台、位置、PLC 形态、平台选项）；
//   ② 每个 BV 工位一套运行数据（品种表 / 标定 / SearchData，交 AlignDataStore 落盘到 recipes/align/<WS>/）；
//   ③ 一份方案 comm 段 JSON（{"channels":[…]}，装配期交 04 通信的 CommConfig；01 不含 04 的头，这里只出 JSON）；
//   ④ 一份报告（导入了什么、缺省补了什么、假缺省、P1 不执行的、P1 不支持的、告警）。
// 规格：07 章全章（五层配置字段、缺省、XML 结构、加载顺序、§10 样例、§12 R-01…R-42）、10 章 §1.2–§1.3、§2 C-01、
// §3.16 S-CFG、§4.7；计划 P1-3「导入器」。
//
// 读哪些文件（07 §1.1）：Config.xml；UserCustomPlatformInfo.xml（没有则 DefaultPlatformInfo.xml，再没有用 BV 内置的 M2 定制表）；
// 每个工位 WS<g>/WorkStationConfig.xml、Jobs/Jobs.xml、Jobs/NNN/{Job.xml, Camera.xml, SearchData.xml}、
// JobCalibs/JobCalibs.xml、JobCalibs/NNN/{JobCalib.xml, CalibMoveImagePos.xml}；模板目录（只记录 Model.xml / Model.bmp 路径与
// 工具类型 ToolType，P1-5 用 HALCON 重训；Model.pts 是第三方私有格式，不用）。
//
// 规则：
//   · XML 按名查找、与顺序无关（C-01）；缺键按 BV 的三套缺省复现，「假缺省」照 07 §2.4 取 BV 先赋的值并在报告里提示（X-96）；
//     数值按读到的 6 位小数原样（S-CFG-04）；
//   · BV 必需键缺失、文件坏、值越界：报错点名（BV 文件 + 元素路径），不导入（BV 会静默重建，X-15，有意偏离）；
//   · P1 不支持的功能开关（畸变校正启用、非 XYD 平台、虚拟模式、虚拟对象、双通信口、ZF/ZR 区、发送延时…）：
//     报「不支持」并点名，**缺省拒绝导入**；选项 bAllowUnsupported 放行时照样导入、只标记，标识写进对应层 extra["bvUnsupported"]，
//     引擎装配 / 切品种时据此拒绝（S-CAL-13、S-CFG-09、10 章 §1.3）；
//     20261006 ZJH P2-2a 起放开：多标定扩展、3v3 / 4v4 / 5v5、多目标、居中基准、八字、目标固定补偿、分区域补偿、2v2 的对角补偿；
//     自选点 / 产品尺寸 / 对角模式 / 八字 / 分区域 / 扩展通信协议类型读成有类型字段，SearchData 的扩展槽与多目标槽也读进来；
//   · P2+ 才用的字段原样导入保留（各层 extra），开着的记「P1 不执行」（20261006 ZJH 单字模式 RegiterType=0 自 P2-2c 起执行，照导为单字、不再标记）；
//   · 协议号映射：65→tcpClient+pcLinkBv、62→serial+pcLinkBv+openLinkOnE1、34/64→tcpClient+mc3e(D)、36→udp+mc3e(D)，其余不支持；
//     通道一律 keepLinkOnTimeout=true、reconnectIntervalMs=1500、requestTimeoutMs=800（P1-2 的 BV 口径，D-018）。
//   · 通道形态缺省与 BV 一致（PLC 看得到的行为缺省兼容，10 章 §4.1 第 4 条）：BV 每个工位各开一条连接、各自收发，
//     所以缺省每个工位一条通道；平台表 ShareCommEnable=1 的同组工位在 BV 里共用一条连接，导入成一条通道。
//     「同一 PLC 端点合为一条通道、事务串行」是 Quartz 的可选形态（bMergeSameEndpoint），PLC 能看到连接数与收发时序的差别。
//     寄存器区重叠告警（QZ-14）一律按物理端点比，与通道合没合无关。
//
// 用法：importDir 只读 BV 目录、全在内存里组装并自检（不写任何文件）；界面先用 existingStores 列出「将替换的现有对位数据」请人确认，
// 确认后 commit 落盘运行数据。
// 落盘（全在 recipes/align/ 里，与工位目录同一个卷，目录改名才原子）：
//   ⓪ 上次中断的导入先整批回滚（recoverInterruptedCommit）；
//   ① 正式目录是链接 / 联接点、或里面任一 *.json 是更新版本程序存的：拒绝，一个都不动；
//   ② 全部工位写进旁路 align/.bvimport.staging/<WS>，任何一个失败删旁路，正式目录一个字节都没动；
//   ③ 写对换日志 align/.bvimport.journal.json（列出这一批每个工位、原来有没有数据）；
//   ④ 逐个对换：正式目录改名进备份 align/.bvimport.backup/<时间戳>/<WS>，旁路改名为正式目录；任何一步失败整批回滚
//      （新目录先整个挪开、再把备份改回、最后删挪开的新目录，每一步查返回值，回滚不完整如实报旧数据在哪、日志留着下次再回滚）；
//      进程中途死掉时日志还在：AlignDataStore::load 拒绝加载这一批工位，recoverInterruptedCommit（或下一次 commit）整批回滚；
//   ⑤ 删日志、删旁路；被替换的旧整套**不删**，留在备份里（最近 kBvImportBackupKeep 份），误导入可以手工找回。
//   删除一律不跟随链接（alignRemoveTree）。
// 线程：全部是无状态的静态函数，可在任意线程调；commit 前调用方必须先停掉使用这些目录的引擎，写完再让各 AlignDataStore 重新 load
// （不重新 load 的旧实例写时会被指纹比对拒绝，不会拿旧快照盖掉刚导入的数据）。
// ============================================================================
#include "AlignConfig.h"      // AlignConfig：方案 align 段
#include "AlignDataStore.h"   // AlignStoreData：一个工位的整套运行数据
#include "BvImportReport.h"   // BvImportReport：导入报告
#include <QJsonObject>        // comm 段与模板记录
#include <QString>            // 路径与报错
#include <QStringList>        // 落盘结果的工位名表与告警
#include <QVector>            // 工位数据与模板表

namespace quartz::align {

// 20261005 ZJH 通道级的 BV 口径参数（P1-2 裁定 D-018 / S-FRM-05：读超时不断链、1500 ms 心跳重连；单笔超时 800 ms）
inline constexpr int kBvChannelRequestTimeoutMs = 800;      // 20261005 ZJH 单笔请求超时（ms）
inline constexpr int kBvChannelReconnectIntervalMs = 1500;  // 20261005 ZJH 固定重连间隔（ms，= BV 心跳周期 HEART_BEAT_CYCLE_TIME）
// 20261005 ZJH BV 导入落盘保留最近几份被替换的旧整套（align/.bvimport.backup/<时间戳>/）
inline constexpr int kBvImportBackupKeep = 5;

// 20261005 ZJH 导入选项
struct BvImportOptions {
    bool bAllowUnsupported = false;    // 20261005 ZJH 假（缺省）= 有任何「不支持」项就拒绝导入；真 = 照样导入、只标记（迁移预演用）
    bool bMergeSameEndpoint = false;   // 20261005 ZJH 假（缺省）= 与 BV 一致：每个工位一条通道（BV 每工位各开一条连接、并行收发），
                                       //              只有平台表 ShareCommEnable 同组的工位合为一条；
                                       //              真 = Quartz 形态：同一 PLC 端点（同传输、同地址、同协议、同区）的工位合用一条通道、事务串行
                                       //              （PLC 看到的连接数与收发时序与 BV 不同，报告里会提示）
    QString strChannelPrefix = QStringLiteral("bv_plc");   // 20261005 ZJH 生成的通道名前缀（bv_plc1、bv_plc2…）
};

// 20261005 ZJH 盘上已有的一个工位数据目录（commit 前交界面列出「将替换的现有对位数据」请人确认）
struct BvExistingStore {
    QString strWorkstation;   // 20261005 ZJH 工位名（WS<g>）
    QString strDir;           // 20261005 ZJH 正式目录（绝对路径）
    bool bExists = false;     // 20261005 ZJH 目录在不在（不在 = 新建，不替换任何东西）
    bool bLink = false;       // 20261005 ZJH 是符号链接 / 联接点（commit 会拒绝整套替换）
    int nProducts = -1;       // 20261005 ZJH products.json 里的品种数（没有或读不了为 −1）
    int nCalibFiles = 0;      // 20261005 ZJH calib/ 下的标定文件数（有文件 = 标定过或改过标定参数）
    int nSearchFiles = 0;     // 20261005 ZJH search/ 下的 SearchData 文件数
    int nNewestVersion = 0;   // 20261005 ZJH 目录里文件的最高格式版本（> 本程序则 commit 拒绝）
};

// 20261005 ZJH 一次落盘的结果
struct BvCommitOutcome {
    QStringList lstReplaced;   // 20261005 ZJH 被替换掉的现有工位目录（工位名）
    QStringList lstCreated;    // 20261005 ZJH 新建的工位目录（原来没有）
    QString strBackupDir;      // 20261005 ZJH 被替换的旧整套搬去的目录（空 = 没有旧数据被替换）
    QStringList lstWarnings;   // 20261005 ZJH 非致命的问题（回滚了上次中断的导入、旧备份清不掉…）
};

// 20261005 ZJH 一个模板的记录（只记位置与工具类型，P1-5 据此用 HALCON 重训；不拷贝文件）
struct BvTemplateRef {
    QString strWorkstation;    // 20261005 ZJH 工位名（WS<g>）
    int nProduct = 0;          // 20261005 ZJH 品种下标（标定模板为标定方案下标，同号）
    QString strKind;           // 20261005 ZJH 模板类：Target / Object / VirtualObject / CalibTarget / Inspect / Calib
    int nPos = 0;              // 20261005 ZJH 位置号 k（Pos<k>）
    int nCandidate = 0;        // 20261005 ZJH 候补号 j（M<j>，0 = 基准）
    int nToolType = -1;        // 20261005 ZJH Model.xml 的 ToolType（101 基础粗定位、301 组合粗定位…；读不出为 −1）
    QString strModelXml;       // 20261005 ZJH Model.xml 相对 VSConfig 根的路径（「/」分隔）
    QString strModelImage;     // 20261005 ZJH Model.bmp 相对路径（文件不在为空）

    // 20261005 ZJH JSON 形式（写进品种 / 标定的 extra["bvTemplates"]）
    QJsonObject toJson() const;
};

// 20261005 ZJH 导入结果
struct BvImportResult {
    QString strSourceDir;                 // 20261005 ZJH 导入的 VSConfig 目录（绝对路径）
    AlignConfig config;                   // 20261005 ZJH 方案 align 段（调用方 toJson() 后写进 Solution::align）
    QVector<AlignStoreData> vecData;      // 20261005 ZJH 每个工位的运行数据（与 config.vecWorkstations 一一对应）
    QJsonObject comm;                     // 20261005 ZJH 方案 comm 段（{"channels":[…]}，装配期交 CommConfig::fromJson）
    QVector<BvTemplateRef> vecTemplates;  // 20261005 ZJH 全部模板记录
    BvImportReport report;                // 20261005 ZJH 报告（失败时也有：便于界面列出全部原因）
};

class BvConfigImporter {
public:
    // 20261005 ZJH 导入（只读 BV 目录，不写任何文件）。成功 *pOut 整体改写；失败返回假并写原因，*pOut 只有 report 有意义
    // （不支持项被拒时 report 里列全全部不支持项，pErr 给摘要）
    static bool importDir(const QString& strVsConfigDir, const BvImportOptions& opt, BvImportResult* pOut, QString* pErr);

    // 20261005 ZJH 盘上已有的、commit 会替换掉的工位数据目录（与 result.config.vecWorkstations 一一对应）。只读不写，界面据此请人确认
    static QVector<BvExistingStore> existingStores(const BvImportResult& result, const QString& strRecipesDir);

    // 20261005 ZJH 落盘运行数据到 <strRecipesDir>/align/<WS>/（工位目录归 AlignDataStore 独占，整个目录换成导入的这套；步骤见文件头）。
    // 任何一步失败整批回滚、正式目录保持原样。被替换的旧整套留在备份里，*pOutcome（可空）说明替换了哪些、备份在哪。
    // 方案的 align / comm 段由调用方写进 Solution（不在这里）
    static bool commit(const BvImportResult& result, const QString& strRecipesDir, QString* pErr, BvCommitOutcome* pOutcome = nullptr);

    // 20261005 ZJH 上次 commit 在对换途中中断（对换日志还在）时整批回滚到导入前；没有日志直接成功。
    // 程序启动加载对位数据前调一次（AlignDataStore::load 遇到日志会拒绝加载）；commit 开头也会自己调。回滚了什么进 *pWarn（可空）
    static bool recoverInterruptedCommit(const QString& strRecipesDir, QStringList* pWarn, QString* pErr);
};

}  // namespace quartz::align
