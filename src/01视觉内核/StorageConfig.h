#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §3）：机器级落盘配置。
//
// 放**机器级**（config/storage.json）而不是配方（StationDef）里，三条理由：
//   ① 主推从只推 flow（LinkMessage 的 PushFlowMsg 只有 flowJson），工位级设置本来就到不了从机——放配方里「跟着配方走」在主从下不成立；
//   ② 界面、无头、宿主三个入口都读得到 Paths::config() 下的 JSON，而 AppSettings（注册表）只有界面进程读；
//   ③ 存什么、存多少是产线阶段与磁盘的决定（爬坡期全存、量产只存 NG），不是产品型号的属性；也就不进流程指纹，
//      两台机存图设置不同不会被判「方案不一致」而停线。
// 可按工位名覆盖（只覆盖 images 段里写了的键）。本头不碰 HALCON、不碰线程——界面对话框与用例直接用
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20260927 ZJH 存图条件。NG = 工位结果 bOk 为假（含中止）；超时记录没有帧，只写库不存图
// 20260927 ZJH 评审 v2（R2）：中止（停线 / 换型打断的那一轮）只写库、不存图——见 PersistPolicy.h 的 decideImage
enum class ImageSaveMode { Off, All, NgOnly, OkOnly, Sample };
const char* imageSaveModeName(ImageSaveMode mode);                            // off / all / ng / ok / sample
bool        imageSaveModeFromName(const QString& strName, ImageSaveMode* pOut);  // 20261031 ZJH 名字 → 存图模式，不认识返回假
QString     imageSaveModeLabel(ImageSaveMode mode);                           // 界面与审计摘要用的中文名

// 20260927 ZJH 磁盘到配额或剩余不足时怎么办：滚动删最旧的（缺省，先删 OK 再删 NG），还是停止存图并报警（基恩士的做法）
enum class DiskFullAction { Roll, Stop };

// 20260927 ZJH 存图策略（缺省段与按工位覆盖段同一个形状）
struct ImagePolicy {
    ImageSaveMode mode = ImageSaveMode::NgOnly;     // 20261031 ZJH 存图模式，缺省只存 NG
    int     nSampleEvery = 10;          // 抽样：每 N 件存 1 件（1–1000000）
    bool    bSampleKeepNg = true;       // 抽样时 NG 仍然全存——抽样把 NG 证据也抽掉几乎从来不是想要的
    QString strFormatNg = QStringLiteral("bmp");    // NG 缺省无损
    QString strFormatOk = QStringLiteral("jpeg");   // OK 缺省 JPEG（量大）
    int     nJpegQuality = 90;          // 1–100
};

// 20261031 ZJH 磁盘策略：容量上限、最低剩余、各类图留几天、满了怎么办
struct DiskPolicy {
    double         dMaxGB = 50.0;       // 图目录容量上限；0 = 不限
    double         dMinFreeGB = 20.0;   // 数据盘最低剩余；0 = 不查
    int            nOkDays = 7;         // OK 图留几天；0 = 不按天删
    int            nNgDays = 30;        // NG 图留几天；0 = 不按天删
    // 20260927 ZJH 评审 v2（R16）：按容量删 NG 时绝不越过的最少保留天数——容量压力下必须丢数据时先丢 OK，NG 至少留这么多天
    int            nNgKeepMinDays = 7;
    DiskFullAction whenFull = DiskFullAction::Roll;  // 20261031 ZJH 满了怎么办，缺省滚动删最旧
};

// 20261031 ZJH 机器级落盘配置（config/storage.json）
struct StorageConfig {
    bool        bEnabled = true;             // 总开关：关了就一行不写、一张不存
    QString     strDataRoot;                 // 空 = <程序目录>/data；相对路径按程序目录解析
    bool        bRecords = true;             // 写库
    int         nRecordDays = 30;            // 库里的行留几天；0 = 不删（20260927 评审 v2 R3：每行约 1 KB，10 件/秒一天约 0.9 GB，缺省 30 天）
    // 20260927 ZJH 模拟相机（含文件夹回放）与文件 / 文件夹来源的工位缺省**不落盘**：开发与演示时的回放会把正式库和图目录搅乱，
    // 而记录本身分不出真假（RunRecord 没有来源标记）。开了之后行里 origin 列写 sim / file，照样分得开
    // 20260927 ZJH 评审 v2（R1）：改为缺省**落盘**，但这类工位的图写进独立子树 images_replay/（行里 origin 写 sim / file），
    // 与生产图分开、容量删时最先删——本机的方案全是回放，缺省不落盘等于整个功能看不见。关掉 = 这类工位一行不写、一张不存
    bool        bIncludeSimulated = true;
    // 20260927 ZJH 每台相机最多几张图在写（1–16）；每张扣一块相机池块，装配时计入帧账。评审 v2（R6）：缺省 2，
    // 只要装了出口就给每台本地相机预留（不看模式与开关，模式现改现生效才不撞池）；改这个值要重新装配才生效
    int         nInFlightPerCamera = 2;
    ImagePolicy images;                      // 缺省存图策略
    QMap<QString, QJsonObject> stationOverrides;   // 工位名 → images 段的覆盖（只含写了的键）
    DiskPolicy  disk;                        // 20261031 ZJH 磁盘策略
    QJsonObject extra;                       // 不认识的顶层键原样保留（新版写的文件被旧版改一下再存，不丢新键）

    // 20260927 ZJH 读：缺的键用缺省；越界钳位、认不出的枚举与格式退回缺省，每一处都在 pWarnings 里说一句（不拒收整份）
    static StorageConfig fromJson(const QJsonObject& o, QStringList* pWarnings = nullptr);
    QJsonObject toJson() const;  // 20261031 ZJH 写回 JSON，不认识的键一并写出

    // 20260927 ZJH 这个工位实际生效的存图策略 = 缺省段叠上该工位覆盖里写了的键
    ImagePolicy policyFor(const QString& strStation) const;

    // 20260927 ZJH 数据根目录解析：空 → <strAppRoot>/data；相对 → 按 strAppRoot 解析。返回绝对路径（正斜杠）
    QString resolvedDataRoot(const QString& strAppRoot) const;
    // 20260927 ZJH 盘根（D:/）不许当数据根——清盘只动 images/ 下自己命名的文件，但盘根下建 images/ db/ 两个目录本身就是意外
    static bool validateDataRoot(const QString& strResolved, QString* pErr);

    // 20260927 ZJH 缺省文件位置：Paths::config()/storage.json
    static QString defaultFilePath();
    // 20260927 ZJH 文件不存在 → 缺省值、返回 true；文件坏（读不了 / 不是 JSON 对象）→ 缺省值、返回 false 并给原因
    static bool load(const QString& strPath, StorageConfig* pOut, QString* pErr, QStringList* pWarnings = nullptr);
    bool        save(const QString& strPath, QString* pErr) const;   // 原子写（QSaveFile），建父目录

    // 20260927 ZJH 一行人话摘要：审计「从 A 改成 B」与状态面板用
    QString summary() const;

    // 20260927 ZJH ① 评审 v2（R19）：从 from 改到 to，哪些改动会让清理**删得更多**（缩短保留天数、调小配额、调大最低剩余、
    // 降低 NG 保底、停存改滚动）。对话框据此先摆出预估再二次确认——删掉的图找不回来。返回人话清单，空 = 没有更激进的
    static QStringList moreAggressiveChanges(const StorageConfig& from, const StorageConfig& to);
};

}
