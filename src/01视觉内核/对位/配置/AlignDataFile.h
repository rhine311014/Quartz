#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位运行数据文件（recipes/align/<BV工位>/ 下的 products.json、
// calib/NNN.json、search/NNN.json）的公共约定——文件头（格式版本 + 文件种类）与原子读写。
//
// 版本规矩照 01视觉内核/FileFormat（方案 / 流程 / 配方文件同一套）：文件里的 version **比本程序认得的新**才拒绝，
// 缺键按 1；写之前看一眼盘上那份，是更新版本的程序存的就拒绝覆盖。**不照搬 CalibTable 的 `!= 1`**——那样程序升到 2
// 以后会把全部旧文件一起拒掉。本模块（quartz_align）不链 quartz_vision，所以版本常量与判断在这里自备一份同口径的。
//
// 文件种类 kind：防止把标定文件当品种表读（目录手工拷错时，字段大多缺省也能「读成功」，比读失败更糟）。
//
// 原子写：QSaveFile 写临时文件、commit 时原子替换，失败什么都不动（照 CalibTable::save）。Windows 上目标文件正被别的进程
// （杀毒、诊断包拷贝）打开时替换会失败，所以整次写入最多重试 3 次、间隔 20 ms；仍失败如实报错，旧文件不动。
// ============================================================================
#include "AlignJsonUtil.h"   // AlignJsonIn
#include <QByteArray>        // 文件指纹
#include <QJsonObject>       // 文件内容
#include <QString>           // 路径与报错

namespace quartz::align {

// 20261005 ZJH 运行数据文件的格式版本：只在旧程序会误读 / 误丢字段时手动 +1，发版不升
inline constexpr int kAlignDataFormatVersion = 1;

// 20261005 ZJH 运行数据目录里各文件的形状（由结构配置 AlignWorkstationConfig::storeShape() 给出；
// AlignDataStore 据此校验标定参数组数、标定结果槽数、SearchData 槽数——形状对不上说明位置数改过而数据是旧的，必须报错不能凑合用）
struct AlignStoreShape {
    int nPositionNum = 2;    // 20261005 ZJH 位置数 N（SearchData 目标 / 对象槽各 N 个，标定参数 N 组）
    int nExtensionNum = 0;   // 20261005 ZJH 多标定扩展数（标定结果槽 = N ×（1 + 扩展数））
    // 20261005 ZJH 标定结果槽数（S-CFG-15）
    int calibSlotCount() const { return nPositionNum * (1 + nExtensionNum); }
};

// 20261005 ZJH 文件种类（写进 kind 键）
inline constexpr const char* kAlignKindProducts = "quartz.align.products";   // 20261005 ZJH 品种表 products.json
inline constexpr const char* kAlignKindCalib = "quartz.align.calib";         // 20261005 ZJH 标定 calib/NNN.json
inline constexpr const char* kAlignKindSearch = "quartz.align.search";       // 20261005 ZJH SearchData search/NNN.json

// 20261005 ZJH 读文件头：version（缺键按 1、比本程序新则拒绝）与 kind（必须等于 szKind）。读到的版本写进 *pnVersion（可空）
bool alignReadEnvelope(AlignJsonIn& in, const char* szKind, int* pnVersion, QString* pErr);
// 20261005 ZJH 写文件头：version 写本程序的格式版本，kind 写 szKind
void alignWriteEnvelope(QJsonObject* po, const char* szKind);

// 20261005 ZJH 盘上这个文件的格式版本：文件不在 / 读不了 / 不是 JSON 对象 = 0；没写 version = 1
int alignFileVersionOf(const QString& strPath);

// 20261005 ZJH 读一个 JSON 对象文件。文件不存在：*pbExists=false、返回真（「没有文件」由调用方按缺省处理）；
// 存在但读不了 / 不是合法 JSON 对象：返回假并点名路径
bool alignReadJsonFile(const QString& strPath, QJsonObject* pOut, bool* pbExists, QString* pErr);

// 20261005 ZJH 原子写一个 JSON 对象文件（缩进格式）：建父目录 → 查盘上版本（更新则拒绝）→ 查非有限数（有则拒绝）→ QSaveFile 写入提交。
// 失败时盘上原文件不动
bool alignWriteJsonFile(const QString& strPath, const QJsonObject& o, QString* pErr);

// 20261005 ZJH 品种号 → 三位补零的文件主名（品种下标 0 → "001"，与 BV 的 Jobs\NNN 目录同口径，07 §2.5）
QString alignProductFileStem(int nProductIndex);

// ---------------------------------------------------------------------------
// 20261005 ZJH 目录级的安全操作（整套写、BV 导入落盘、回滚共用）
// ---------------------------------------------------------------------------

// 20261005 ZJH BV 导入落盘在 recipes/align/ 下用的保留名。工位名不许以「.」开头（AlignConfig 校验），所以与工位目录不会撞；
// 放在 align/ 里面（不放 recipes 根下），保证与工位目录同在一个卷上，目录改名才是原子的
inline constexpr const char* kAlignImportStagingName = ".bvimport.staging";        // 20261005 ZJH 新整套先写在这里
inline constexpr const char* kAlignImportBackupName = ".bvimport.backup";          // 20261005 ZJH 被替换的旧整套按时间戳留在这里
inline constexpr const char* kAlignImportJournalName = ".bvimport.journal.json";   // 20261005 ZJH 对换日志：列出这一批要换的工位
inline constexpr const char* kAlignKindImportJournal = "quartz.align.bvimport.journal";   // 20261005 ZJH 对换日志的文件种类
inline constexpr const char* kAlignJournalStateSwapping = "swapping";              // 20261005 ZJH 日志状态：对换进行中（中断要整批回滚）
inline constexpr const char* kAlignJournalStateCommitted = "committed";            // 20261005 ZJH 日志状态：已全部换好（只剩清理）

// 20261005 ZJH 路径本身是不是链接（符号链接或 Windows 联接点 mklink /J）。整套替换与删除都不能顺着链接走：
// 顺着走会删掉链接指向的目录（可能是别的机器共享的数据），改名还会把数据悄悄搬回本机
bool alignIsLink(const QString& strPath);

// 20261005 ZJH 删除一棵目录树，**不跟随链接**：遇到符号链接 / 联接点只删链接本身，不碰它指向的内容
// （QDir::removeRecursively 会钻进联接点把目标删光）。strPath 本身是链接时只删链接；是普通文件时删文件；不存在算成功。
// 失败返回假并点名删不掉的那一项（常见原因：文件被别的程序打开）
bool alignRemoveTree(const QString& strPath, QString* pErr);

// 20261005 ZJH 目录里（递归、不跟随链接）全部 *.json 文件的最高格式版本；*pstrFile（可空）= 版本最高的那个文件。
// 目录不在或没有可读的 JSON = 0。整套替换前用它查「盘上有没有更新版本程序存的文件」——只看 products.json 会漏掉单独存过的标定
int alignNewestVersionIn(const QString& strDir, QString* pstrFile);

// 20261005 ZJH 文件指纹（大小 + 修改时间 + 内容哈希）；文件不在返回空。AlignDataStore 写之前拿它比对 products.json，
// 对不上说明目录被外部整套替换过（如 BV 导入），手里的旧快照不能再拿去覆盖
QByteArray alignFileFingerprint(const QString& strPath);

}  // namespace quartz::align
