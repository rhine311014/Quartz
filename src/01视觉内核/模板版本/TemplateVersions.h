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
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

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
    QJsonObject toJson() const;                                                        // 20261011 ZJH 写成清单里的一项
    static bool fromJson(const QJsonObject& o, TemplateVersion* pOut, QString* pErr);  // 20261011 ZJH 读；版本号缺 / 不是正数报错
};

// 20261011 ZJH 版本库：管一个资产前缀下全部条目的清单
class TemplateVersionStore {
public:
    TemplateVersionStore(const QString& strRecipesDir, const QString& strAssetPrefix);
    // 20261011 ZJH 某条目的清单文件（绝对路径）
    QString manifestPath(const QString& strStation, const QString& strFileKey) const;
    // 20261011 ZJH 读清单。文件不在 = 空表、返回真；文件坏了返回假并说原因（**不当空表**——当空会让下一次追加把历史整份冲掉）
    bool load(const QString& strStation, const QString& strFileKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest, QString* pErr) const;
    // 20261011 ZJH 追加一版：号 = 已有最大号 + 1（写进 *pV）；清单坏了拒绝追加
    bool append(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, TemplateVersion* pV, QString* pErr);
    // 20261011 ZJH 记「最近一次回测」（通过与没通过都记）
    bool setLastBacktest(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, const QJsonObject& o, QString* pErr);
    QString recipesDir() const { return m_strRecipesDir; }   // 20261011 ZJH recipes 目录（文件相对它）

private:
    bool save(const QString& strPath, const QString& strEntryKey, const QVector<TemplateVersion>& vec, const QJsonObject& last, QString* pErr) const;
    QString m_strRecipesDir;    // recipes 目录
    QString m_strAssetPrefix;   // 资产前缀（assetPrefixOf）
};

// 20261011 ZJH 两份建模键快照相同：键集相同、每个值相同（数按值比，805 与 805.0 相同；对象逐键递归，键序无关）
bool sameModelParams(const QVariantMap& a, const QVariantMap& b);
// 20261011 ZJH 线上版本号：与 current 相同的最新一版；没有 = 0
int onlineVersion(const QVector<TemplateVersion>& vec, const QVariantMap& current);
// 20261011 ZJH 文件内容 MD5（十六进制）；读不到空串
QString fileMd5(const QString& strAbsPath);
// 20261011 ZJH 一组相对路径 → 文件引用（逐个算指纹；空路径跳过、同一路径只记一次）
QVector<TemplateFileRef> templateFileRefs(const QStringList& lstRelPaths, const QString& strRecipesDir);
// 20261011 ZJH 撤回前核对：这一版的文件都在、指纹都对。不对返回假、*pWhy 点名第一个不对的文件
bool verifyVersionFiles(const TemplateVersion& v, const QString& strRecipesDir, QString* pWhy);

}   // namespace quartz::vision
