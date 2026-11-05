#pragma once
// 20261027 ZJH A3-a3a（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-1…A3-3）：AI 工具的样本库——
// 一个节点一个目录 <配方资产前缀>/<工位>/samples/<节点>/：OK/、NG/ 两个子目录放图（工具送进模型的那张裁图），index.json 记来源整图与时刻
//（同图集的格式：图集面板直接打开就能看、能模拟运行）。目录随配方、跟着工位改名搬；新建配方不拷（不被参数引用）。
// 读的时候与盘上对账：索引里有、文件没了的丢掉；OK/、NG/ 里有、索引里没有的（人手拷进来的）补上——「打开样本文件夹」手工删 / 加都认
#include <HalconCpp.h>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261027 ZJH 一张样本
struct SampleItem {
    QString strFile;     // 相对样本目录（「OK/OK_20261027_061200_123.png」）
    bool    bOk = false;  // OK / NG
    QString strSource;   // 来源整图（绝对路径；当前图没有来源时为空）
    qint64  nTsMs = 0;   // 加进来的时刻（墙钟毫秒；人手拷进来的为 0）
};

// 20261027 ZJH 哪种 AI 工具（门槛按它定）
enum class SampleKind { None, Anomaly, Classify, Segment };
SampleKind sampleKindOf(const QString& strToolType);   // DlAnomaly / DlClassify / DlSegment，别的 = None

// 20261027 ZJH 送去训练的门槛（裁定 A3-2，照原型两档计数）：异常 OK ≥ 20；分类 OK ≥ 10 且 NG ≥ 10；分割 NG ≥ 10
struct SampleGate {
    int     nOkNeed = 0;     // 要几张 OK
    int     nNgNeed = 0;     // 要几张 NG
    bool    bReady = false;  // 够了
    QString strText;         // 一句话（「送去训练要 OK ≥ 20（还差 3 张）」/「样本够了」）
};
SampleGate sampleGate(SampleKind eKind, int nOk, int nNg);  // 20261031 ZJH 按工具种类与现有 OK、NG 张数算训练门槛

// 20261027 ZJH 样本目录（绝对路径）：strRecipesDir/strAssetPrefix/工位/samples/节点（前缀空 = assets，同 assetPrefixOf 的退路）
QString sampleDirOf(const QString& strRecipesDir, const QString& strAssetPrefix, const QString& strStation, const QString& strNode);
QString sampleNodeSegment(const QString& strNode);   // 20261027 ZJH 节点名 → 能当目录名的一段（非法字符换下划线、去结尾点与空格、.. 换掉）

// 20261031 ZJH 一个 AI 节点的样本库：OK、NG 两个子目录放图，index.json 记来源与时刻
class SampleLibrary {
public:
    explicit SampleLibrary(const QString& strDir);  // 20261031 ZJH strDir 是这个节点的样本目录（绝对路径）
    QString dir() const { return m_strDir; }        // 20261031 ZJH 样本目录
    QString indexPath() const;   // 20261027 ZJH index.json
    // 20261027 ZJH 读索引并与盘上对账（目录不在 = 空库、不算错）；索引读坏了交回假、*pErr 说原因（库照样按盘上的图交回）。只读不写
    bool load(QString* pErr);
    const QVector<SampleItem>& items() const { return m_vecItems; }  // 20261031 ZJH 库里的全部样本
    int count(bool bOk) const;                        // 20261031 ZJH 数 OK（bOk 为真）或 NG 的张数
    bool hasSource(const QString& strSource) const;   // 20261027 ZJH 这张来源整图已经在库里（从生产里挑时跳过）
    // 20261027 ZJH 下一张的落盘路径（绝对；不撞已有文件与库里的名字）。撤销要在写之前记下改前的样子，所以先给路径
    QString nextPath(bool bOk) const;
    // 20261027 ZJH 加一张：写到 strPath（nextPath 给的；先写到 <库>/.tmp/ 再改名过去，写之前清掉那里上次留下的半截）、记进库（不落索引，批量加完调 save）。
    // byte / uint2 的 1 或 3 通道存 PNG，别的存 TIFF（路径扩展名跟着改，*pPath 交回实际路径）
    bool add(const HalconCpp::HImage& hoImage, bool bOk, const QString& strSource, QString* pPath, QString* pErr);
    bool save(QString* pErr) const;   // 20261027 ZJH index.json（QSaveFile：写完才换）

private:
    QString             m_strDir;     // 20261031 ZJH 样本目录（绝对路径）
    QVector<SampleItem> m_vecItems;   // 20261031 ZJH 库里的样本：load 读入，add 追加
};

}   // namespace quartz::ui
