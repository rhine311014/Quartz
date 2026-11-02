#pragma once
// 20261010 ZJH Q1-3 引擎变量（CONTEXT.md「引擎变量」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.2、裁定 Q1-g / Q1-h）。
// 跨轮保存的数据按「工位 × 品种」各存一份：recipes/assembly/<工位>/<品种>.vars.json。
// 20261102 ZJH 第 2 刀 P2（U1：品种并进配方；用户 11-02 拍 D1）：改成按「工位 × 配方」各存一份——
// recipes/<配方的资产前缀>/assembly/<工位>/vars.json（随配方的资产目录走：换配方就换基准 / 补偿 / EWMA / 拾取示教；
// 另存为新配方由组合根按 D2 拷一份）。旧的按品种的文件第一次读新位置时复制过来（asmMigrateLegacyVars，不移动）
// 拍目标存下的 Mark 要等拍对象、计算时才用（一次触发只跑一个动作，ADR 0004），所以不能放在只活一轮的结果表里。
// 线程：工位线程 update / save，界面线程 snapshot；全部在一把锁里，快照永远是某一次 update 之后的完整状态
#include "AlignTypes.h"   // align::Axis3、Pose、OffsetEntry
#include "AsmEwma.h"      // 20261012 ZJH Q7：EWMA 偏置的状态（按工位 × 品种存；20261102 ZJH 第 2 刀起按工位 × 配方）
#include "AsmPick.h"      // 20261013 ZJH Q9c-T3 示教槽（AsmPickTeach、kAsmPickSlots）
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QString>
#include <QVector>
#include <atomic>
#include <functional>

namespace quartz::assembly {

// 20261011 ZJH Q2a-T2 补偿表组数（BV 口径 25 组；补偿节点的参数 group 选其中一组）
inline constexpr int kAsmOffsetGroups = 25;
// 20261011 ZJH Q2a 评审 I3：改补偿量时的特殊行号（组号 0–24 之外）：基础补偿、目标补偿
inline constexpr int kAsmOffsetRowBase = -1;
inline constexpr int kAsmOffsetRowTarget = -2;

// 20261010 ZJH 一个点在一次拍照里的 Mark
struct AsmMark {
    bool         bValid = false;   // 这一次定位成功
    double       dX = 0.0;         // 像素 x（列）
    double       dY = 0.0;         // 像素 y（行）
    double       dAngle = 0.0;     // 角度（度，对位库口径）
    double       dScore = 0.0;     // 分数
    align::Axis3 axis;             // 拍照时的轴位（像素 → 平台要用）
    qint64       nTsMs = 0;        // 拍照时刻（墙钟毫秒）
    QString      strPosition;      // 拍照位置名
    // 20261027 ZJH A2 评审重要 7：拍这一拍时这个位置的定位方式（空 = Mark 模板、corner = 找顶点）：读进来与此刻对不上就作废。JSON 键 locator，只在非空时写
    QString      strLocator;
    // 20261026 ZJH P2-g2 用过了（对象每次对位后作废 / 每次拍的目标做完一件）：位姿照留（机台示意与看板照画），计算不再用它。JSON 键 spent，只在真时写
    bool         bSpent = false;
};

// 20261013 ZJH Q9c-T3 拾取段的引擎变量（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3.4–§3.5）：
// 4 槽示教、记下的抓取位、最近一次拾取。JSON 键 pick，全空不写（没开拾取的工位文件逐字节不变）
struct AsmPickVars {
    QVector<AsmPickTeach> vecSlots = QVector<AsmPickTeach>(kAsmPickSlots);   // 各槽示教（不分槽时只用 0 槽）
    bool         bHasGrip = false;   // 记下了抓取位（示教用掉就清，裁定 Q9c-R5）
    align::Axis3 axisGrip;           // 记下的抓取位（虚拟 XYD 轴位）
    qint64       nGripMs = 0;        // 记下的时刻（墙钟毫秒）
    bool         bHasLast = false;   // 拾取过
    align::Axis3 axisLast;           // 最近一次的抓取位姿（虚拟 XYD）
    align::Pose  poseLastDev;        // 最近一次料相对示教的偏差（平台坐标）
    int          nLastSlot = 0;      // 最近一次用的槽
    qint64       nLastMs = 0;        // 最近一次的时刻
    // 20261013 ZJH 全空：没示教、没记抓取位、没拾取过（JSON 不写 pick 键）
    bool isEmpty() const;
};

// 20261027 ZJH P2-g1 评审重要 1：一个目标+对象位置的基准——图像位姿 + 设基准时这个位置的相机（此刻换了相机 = 没设：像素对不上了）
struct AsmRefPose {
    double  dX = 0.0;     // 像素列
    double  dY = 0.0;     // 像素行
    double  dDeg = 0.0;   // 角度（度，对位库口径）
    QString strCamera;    // 设基准时的相机
    QString strLocator;   // 20261027 ZJH A2-a2b 设基准时的定位方式（Mark 模板 = 空、找顶点 = corner）：换了 = 没设（位姿口径不同）
};

// 20261010 ZJH 一个工位 × 品种的引擎变量（20261102 ZJH 第 2 刀起：一个工位 × 配方）
struct AsmVarsData {
    QMap<int, AsmMark> mapTargets;      // 点号 → 目标 Mark
    QMap<int, AsmMark> mapObjects;      // 点号 → 对象 Mark
    QMap<int, AsmMark> mapParts;        // 20261013 ZJH Q9c-T3 料 Mark 序号 → 料 Mark（JSON 键 parts，空不写）
    // 20261026 ZJH P2-g1（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-3）：目标+对象位置的基准；
    // 按「工位 × 品种」存（换品种换基准；20261102 ZJH 第 2 刀起按工位 × 配方：换配方换基准）。JSON 键 refs，空不写。
    // 20261027 ZJH 评审重要 1：键 = 位置工位名（改名时不变：改名不丢、两个位置互换名字不串），值带相机（换了相机 = 没设）
    QMap<QString, AsmRefPose> mapRefs;
    // 20261011 ZJH Q2a-T2：补偿表（下标 = 组号，缺省 25 组全零）、基础补偿、目标补偿（原 Q1 的单个 offset 读进来当第 0 组）
    QVector<align::OffsetEntry> vecOffsetGroups = QVector<align::OffsetEntry>(kAsmOffsetGroups);   // 补偿表（mm / 度）
    align::OffsetEntry          baseOffset;     // 基础补偿（与组号无关，叠加）
    align::OffsetEntry          targetOffset;   // 目标补偿（平台坐标系 dX / dY；dD 不用）
    bool               bHasOutput = false;   // 算过输出
    align::Axis3       axisOutput;      // 最近一次的目标轴位 A
    align::Pose        poseProduct;     // 最近一次的产品偏差 P
    bool               bHasResidual = false;   // 复检过
    align::Pose        poseResidual;    // 最近一次的复检残差
    align::Axis3       axisCurrent;     // 当前轴位（最近一次读到 / 下发到位的）
    // 20261012 ZJH Q7 贴后复检闭环的 EWMA 偏置（B、件数、最近一次 E、时刻）。JSON 键 ewma，全零时不写（关着的工位文件逐字节不变，裁定 Q7-R4）
    AsmEwmaState       ewma;
    AsmPickVars        pick;            // 20261013 ZJH Q9c-T3 拾取段（示教槽、记下的抓取位、最近一次拾取）
    QJsonObject        extra;           // 不认识的键（往返不丢）

    // 20261011 ZJH Q2a-T2 按组号取补偿：越界（含 −1）给零补偿
    align::OffsetEntry offsetGroup(int nGroup) const;

    // 20261010 ZJH 写：非有限数时返回 false 并点名字段（JSON 存不下 NaN，静默变 0 会让下一轮对错位置）
    bool toJson(QJsonObject* pOut, QString* pErr) const;
    // 20261010 ZJH 读：字段类型不对返回 false 并点名。
    // 20261012 ZJH Q7 评审 A-M8：EWMA 段读坏只丢这一段（可再学的软数据，不连坐补偿表与 Mark），原因写进 *pWarn（可空）
    static bool fromJson(const QJsonObject& o, AsmVarsData* pOut, QString* pErr, QString* pWarn = nullptr);
};

// 20261010 ZJH 引擎变量的存取（一个装配工位一个实例，当前品种一份）
// 20261102 ZJH 第 2 刀 P2（U1）：一个实例管一个文件（这个工位在当前配方下那一份）；不再在运行中换品种——换配方是整份重装，运行时连同它一起换新
class AsmVarsStore {
public:
    // 20261102 ZJH strFile = 这份引擎变量的文件；strOwner = 它是谁的（配方的资产前缀，例如 assets/φ12_大件；老整份方案是 assets）。
    // 界面改动时带上它在锁里核对：换过配方（运行时是新的一个、owner 不同）就拒，不会把旧界面上的改动写进新配方
    AsmVarsStore(const QString& strFile, const QString& strOwner);

    // 20261010 ZJH 读文件：不存在 = 空、不告警；读坏了 = 空 + 告警，坏文件另存 .bad。总返回 true（工位照常能用）
    bool load(QString* pWarn);
    // 20261102 ZJH 这份引擎变量是谁的（构造时定，不变）
    QString owner() const { return m_strOwner; }
    // 20261010 ZJH 快照（拷贝）
    AsmVarsData snapshot() const;
    // 20261010 ZJH 改动计数（界面据此判断要不要刷新）
    quint64 revision() const;
    // 20261010 ZJH 在锁里改
    void update(const std::function<void(AsmVarsData&)>& fn);
    // 20261012 ZJH Q7 评审 A-M4 / B-Q1：当前品种还是 strProduct 才在锁里改；20261102 ZJH 第 2 刀：改成核「是不是这份」（strOwner 对不上 = 界面看的是换配方之前那份）。
    // 不是返回 false、不改
    bool updateForOwner(const QString& strOwner, const std::function<void(AsmVarsData&)>& fn);
    // 20261010 ZJH 落盘（临时文件 + 改名）；非有限数、写不了盘时返回 false，文件不动
    bool save(QString* pErr);
    // 20261010 ZJH 文件路径
    QString filePath() const { return m_strFile; }

private:
    QString               m_strFile;      // 20261102 ZJH 这份引擎变量的文件
    QString               m_strOwner;     // 20261102 ZJH 它是谁的（配方的资产前缀）
    mutable QMutex        m_mutex;        // 保护 m_data
    AsmVarsData           m_data;         // 引擎变量
    std::atomic<quint64>  m_nRevision{0};  // 改动计数
    QMutex                m_saveMutex;    // 20261012 ZJH Q7 评审 B-Q1：落盘一个一个来（拷贝与写盘在同一段里：后拷的后写，盘上不会被旧的一份盖回去）
};

// 20261102 ZJH 第 2 刀 P2（U1 / D1）：一个装配工位在某份配方下的引擎变量文件——<配方根>/<资产前缀>/assembly/<工位（非法字符换全角）>/vars.json。
// 资产前缀空按 assets（同 vision::assetPrefixOf 的退路）
QString asmRecipeVarsFile(const QString& strRecipesRoot, const QString& strAssetPrefix, const QString& strStation);
// 20261102 ZJH 第 2 刀 P2：旧的按品种存的文件（迁移用）——<工位数据目录>/<品种名（非法字符换下划线）>.vars.json，与原来 AsmVarsStore::fileFor 逐字相同
QString asmLegacyProductVarsFile(const QString& strDataDir, const QString& strProduct);
// 20261102 ZJH 第 2 刀 P2：迁移——strFile 还不在、旧的当前品种那份在，就把它复制过来（复制不移动：同一流程的其它配方第一次打开时也要从它迁）。
// 迁了返回真并在 *pNote 写一句（点名从哪来；旧目录里还有别的品种文件也点名，它们没迁）；没迁返回假（*pNote 不动）；复制失败返回假、*pNote 写原因
bool asmMigrateLegacyVars(const QString& strFile, const QString& strDataDir, const QString& strLegacyProduct, QString* pNote);
// 20261102 ZJH 第 2 刀 P3（U1 / D2）：另存为新配方「照抄当前」时新配方那一份引擎变量——照抄基准（refs）、补偿表 / 基础补偿 / 目标补偿、
// 拾取示教槽与不认识的键；清掉 EWMA（学到的偏置要在新尺寸上重学）与每一拍的状态（目标 / 对象 / 料 Mark、最近输出、复检残差、当前轴位、
// 记下的抓取位、最近一次拾取）。纯函数
AsmVarsData asmForkedVars(const AsmVarsData& src);

// 20261010 ZJH 写临时文件再改名（引擎变量与标定共用）；成功返回 true
bool asmWriteJsonAtomic(const QString& strPath, const QJsonObject& o, QString* pErr);
// 20261010 ZJH 读 JSON 对象文件：不存在返回 false 且 *pMissing = true；坏了返回 false 且 pErr 有原因
bool asmReadJsonObject(const QString& strPath, QJsonObject* pOut, bool* pMissing, QString* pErr);
// 20261010 ZJH 坏文件另存一份 .bad（覆盖旧 .bad），原文件留给下一次落盘覆盖
void asmKeepBadFile(const QString& strPath);
// 20261011 ZJH Q2a-T6 工位名 → 能当目录名的名字（Q1 M11）：Windows 非法字符 <>:"/\|?* 换成全角，结尾的点与空格也换成全角
//（Windows 会悄悄去掉它们，「装配.」与「装配」就撞进同一个目录）；空名字给「_」
QString asmSafeDirName(const QString& strName);

}   // namespace quartz::assembly
