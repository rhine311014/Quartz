#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T4：模板版本库（设计 docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md §5）。
//
// 每条模板条目一份清单文件：<recipes>/<资产前缀>/<工位>/versions/<条目文件键>.json，原子写（QSaveFile）。
//   { "entry": "<条目逻辑键>", "versions": [ {v, t, user, note, kind, params, files:[{path, md5}], backtest}, … ], "lastBacktest": {…} }
// 一版 = 一次生效时的「建模键快照 + 用到的文件（相对 recipes 的路径与 MD5）+ 回测摘要」。
// **线上版本不另存指针**：建模键快照与方案当前值相同（数按值比、ROI 键序无关）的最新一版就是线上；
// 程序在「文件已写、方案未存」之间崩了也不会两边对不上——方案存的是哪套参数，哪一版就是线上。
// 版本文件从不覆盖（候选一律新名），所以多版共用同一个没改过的掩模文件是安全的；撤回前核对文件在、指纹对。
// 本层只做清单读写与比较，不认识方案、不写参数；放内核层是因为它与 RecipeDoc 的资产前缀同属「方案文件布局」。
// ============================================================================
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <functional>   // 20261112 ZJH 走查 D：moveEntryEdited 的版本表改动回调

namespace quartz::vision {

// 20261011 ZJH 一版用到的一个文件
struct TemplateFileRef {
    QString strPath;   // 相对 recipes 目录的路径（与方案参数里写的同一种写法）
    QString strMd5;    // 生效那一刻的内容指纹（十六进制）；空 = 当时就读不到
};

// 20261011 ZJH 一版
struct TemplateVersion {
    int                      nVersion = 0;   // 版本号（1 起，清单内递增；本程序从不删版）
    qint64                   nTimeMs = 0;    // 生效时刻（毫秒时间戳）
    QString                  strUser;        // 谁生效的
    QString                  strNote;        // 说明（「调机重训 · 训练图 = 当前帧」「原有（启用版本前）」「从品种 A v3 拷贝」）
    QString                  strKind;        // train / legacy / copy
    QVariantMap              params;         // 建模键快照
    QVector<TemplateFileRef> files;          // 用到的文件
    QJsonObject              backtest;       // 回测摘要（没回测 = 空）
    // 20261112 ZJH 走查 D：这一版是哪个「时期」做的。空 = 与条目现在的写法同一时期（可以撤回到）；
    // "single" = 单模板时期（节点还是单模板写法时的版本：建模键是整套、现在这一份只有 5 个键，撤回不回去）；
    // "multi" = 多模板时期（转成多模板之后做的版本，又撤销了转换、节点回到单模板：同样撤回不回去）。
    // 只在「单模板 ↔ 清单写法」转换时由界面层写，清单里没有这个键的老版本都是空；不靠建模键的键集去猜
    QString                  strEra;
    QJsonObject toJson() const;                                                        // 20261011 ZJH 写成清单里的一项
    static bool fromJson(const QJsonObject& o, TemplateVersion* pOut, QString* pErr);  // 20261011 ZJH 读；版本号缺 / 不是正数报错
};

// 20261024 ZJH P2-a5：版本库目录 / 文件名用的片段净化（Windows 不许的字符、空白、控制字符换下划线；结尾的点换掉；空 = 「_」）。
// 工位改名搬版本库目录要算同一个名字（<前缀>/<净化工位名>/versions/），所以公开出来
QString versionStoreSegment(const QString& strText);

// 20261112 ZJH S3d（评审建议 4）：两个条目键是不是同一个（大小写口径同清单文件名：Windows 不分、其余分；loadUnlocked 与控制器的活条目判定共用）
bool sameEntryKey(const QString& strKeyA, const QString& strKeyB);

// 20261011 ZJH 版本库：管一个资产前缀下全部条目的清单
class TemplateVersionStore {
public:
    TemplateVersionStore(const QString& strRecipesDir, const QString& strAssetPrefix);  // 20261031 ZJH strRecipesDir 是 recipes 目录，strAssetPrefix 是资产前缀
    // 20261011 ZJH 某条目的清单文件（绝对路径）
    QString manifestPath(const QString& strStation, const QString& strFileKey) const;
    // 20261011 ZJH 读清单。文件不在 = 空表、返回真；文件坏了返回假并说原因（**不当空表**——当空会让下一次追加把历史整份冲掉）
    // 20261029 ZJH 全仓审核 A1-6：给了 strEntryKey 就核清单里记的条目键——文件名净化后会撞名（「形状匹配 2」与「形状匹配_2」），
    // 清单记的是别的条目时返回假并说原因（不把别人的版本当自己的列出 / 撤回）。清单没记条目键（更早的格式）照读；不给 = 不核（只看状态的读）
    bool load(const QString& strStation, const QString& strFileKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest, QString* pErr,
              const QString& strEntryKey = QString()) const;
    // 20261011 ZJH 追加一版：号 = 已有最大号 + 1（写进 *pV）；清单坏了拒绝追加。20261029 ZJH A1-6：清单记的是别的条目时同样拒绝
    bool append(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, TemplateVersion* pV, QString* pErr);
    // 20261011 ZJH 记「最近一次回测」（通过与没通过都记）。20261029 ZJH A1-6：清单记的是别的条目时拒绝
    bool setLastBacktest(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, const QJsonObject& o, QString* pErr);
    // 20261111 ZJH S3 修（评审 I7 / 裁定 3）：改名迁移——把 strOldFileKey 的清单迁到 strNewFileKey：版本表与最近一次回测原样搬过去，清单里记的条目键改成 strNewEntryKey，
    // 旧清单删掉（迁完旧名字下不再留文件）。旧清单不存在 = 本来就没有版本，什么都不做交回真；新清单已存在（别人的版本）拒绝、交回假（调用方先 archiveEntry）；
    // 旧新两个文件名只差大小写（Windows 上是同一个文件）：原地改条目键。撤销改名时把两个名字对调再调一次即可
    bool renameEntry(const QString& strStation, const QString& strOldFileKey, const QString& strNewFileKey, const QString& strNewEntryKey, QString* pErr);
    // 20261112 ZJH 走查 D：迁移 + 改版本表——和 renameEntry 一样把 strOldFileKey 的清单搬到 strNewFileKey（条目键改成 strNewEntryKey、旧清单搬完才删、新位置已有清单拒绝），
    // 区别是搬之前让 fnEdit 改一遍版本表与最近一次回测（单模板 ↔ 清单写法转换：给旧版本标时期、登记一版、改回测绑的版本号）。
    // 旧清单不存在：bCreateIfMissing 假 = 什么都不做交回真；真 = 从空表起让 fnEdit 加东西，改完仍是空（没有版本、没有回测）就不造空清单。
    // 整步要么成、要么不动：fnEdit 交回假 / 写新清单失败 / 旧清单删不掉（只读被占用）都交回假，新位置不留文件、旧清单原样。旧新只差大小写（同一个文件）：原地改写
    using VersionEditFn = std::function<bool(QVector<TemplateVersion>* pVersions, QJsonObject* pLastBacktest, QString* pErr)>;
    // 20261112 ZJH 遗留修 1（多个配方共用资产目录）：bKeepOld 真 = 旧清单留着不删（别的配方还按旧名字找它；等于「复制 + 改」）；
    // bOverwriteNew 真 = 新位置已有清单时覆盖它（撤销上面那种复制：改好的内容写回原名字），旧清单删不掉时把被覆盖的原样写回
    bool moveEntryEdited(const QString& strStation, const QString& strOldFileKey, const QString& strNewFileKey, const QString& strNewEntryKey,
                         bool bCreateIfMissing, const VersionEditFn& fnEdit, QString* pErr, bool bKeepOld = false, bool bOverwriteNew = false);
    // 20261111 ZJH S3 修：把 strFileKey 的清单收成同目录下 <文件键>.orphan-<yyyyMMddTHHmmsszzz>.json（不删：用户数据）。目的：删掉模板遗留的版本文件不被同名的新模板「继承」。
    // 清单不存在交回真；*pArchivedTo 非空时写收到哪了
    bool archiveEntry(const QString& strStation, const QString& strFileKey, QString* pErr, QString* pArchivedTo = nullptr);
    // 20261111 ZJH S3c（评审 N1 / N2）：清单里记的条目键（清单不在 / 读不出交回假）；两个文件键是不是同一个清单文件（Windows 上只差大小写 = 同一个）；
    // 把 archiveEntry 收走的文件搬回 strFileKey 的清单位置（那里已有清单 / 收走的文件不在拒绝、交回假，收走的那份不动）
    bool entryKeyOf(const QString& strStation, const QString& strFileKey, QString* pEntryKey) const;
    bool sameManifest(const QString& strStation, const QString& strFileKeyA, const QString& strFileKeyB) const;
    bool restoreArchived(const QString& strArchivedPath, const QString& strStation, const QString& strFileKey, QString* pErr);
    QString recipesDir() const { return m_strRecipesDir; }   // 20261011 ZJH recipes 目录（文件相对它）

private:
    // 20261015 ZJH Q12c-T2（裁定 Q12c-R3）：同一份清单的读与写在本进程里按清单路径互斥——模板状态挪到后台线程读之后，界面线程同时追加会撞上
    // （Windows 上读的一方开着文件，QSaveFile 提交的改名替换就失败）。公开的 load / append / setLastBacktest 各取一次锁，下面两个不取锁、只在锁内调
    // 20261029 ZJH 全仓审核 A1-6：strEntryKey 非空时核清单里记的条目键（见 load）
    bool loadUnlocked(const QString& strPath, const QString& strEntryKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest, QString* pErr) const;
    bool save(const QString& strPath, const QString& strEntryKey, const QVector<TemplateVersion>& vec, const QJsonObject& last, QString* pErr) const;  // 20261031 ZJH 把整份清单原子写回文件（不取锁，只在锁内调）
    QString m_strRecipesDir;    // recipes 目录
    QString m_strAssetPrefix;   // 资产前缀（assetPrefixOf）
};

// 20261015 ZJH Q12c-T3：本进程对一份清单（绝对路径，同 manifestPath）提交过几次写；没写过 = 0。任意线程可调。
// 给模板状态的清单缓存用——修改时间分辨率有限（一个时钟跳内的两次写认不出），本进程的写靠它一次不漏
quint64 manifestWriteSerial(const QString& strManifestPath);
// 20261011 ZJH 两份建模键快照相同：键集相同、每个值相同（数按值比，805 与 805.0 相同；对象逐键递归，键序无关）
bool sameModelParams(const QVariantMap& a, const QVariantMap& b);
// 20261011 ZJH 线上版本号：与 current 相同的最新一版；没有 = 0
int onlineVersion(const QVector<TemplateVersion>& vec, const QVariantMap& current);
// 20261011 ZJH 文件内容 MD5（十六进制）；读不到空串
QString fileMd5(const QString& strAbsPath);
// 20261011 ZJH 一组相对路径 → 文件引用（逐个算指纹；空路径跳过、同一路径只记一次）
// 20261015 ZJH Q12c-T5：pKnownMd5 非空时，表里有的路径直接用表里的指纹（训练时写候选那一步已在后台线程算好），没有的才现算
QVector<TemplateFileRef> templateFileRefs(const QStringList& lstRelPaths, const QString& strRecipesDir, const QHash<QString, QString>* pKnownMd5 = nullptr);
// 20261015 ZJH Q12c-T5：一组相对路径 → 「相对路径 → 指纹」表（任意线程可调；读不到的给空串、同样记下）。给 templateFileRefs 的 pKnownMd5 预先算好
QHash<QString, QString> templateFileMd5s(const QStringList& lstRelPaths, const QString& strRecipesDir);
// 20261011 ZJH 撤回前核对：这一版的文件都在、指纹都对。不对返回假、*pWhy 点名第一个不对的文件
bool verifyVersionFiles(const TemplateVersion& v, const QString& strRecipesDir, QString* pWhy);

}   // namespace quartz::vision
