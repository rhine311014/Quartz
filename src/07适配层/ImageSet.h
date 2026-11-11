#pragma once
// 20260915 ZJH M3-T3（图集 / 模拟运行 O-05，学基恩士 K9）：图集 = 一个目录里的图片（png/bmp/jpg/tif），可选 index.json
// 记原判定与件号。原判定的三个来源按优先级：index.json > 上级子目录名 OK/NG > 文件名前缀 OK_/NG_（大小写不敏感）；
// 都没有就"不知道"。纯函数，QCoreApplication 下可测。计划把它放 01视觉内核，本线先落在适配层——它只认目录与 JSON，
// 不碰内核类型；存图（M3-T1）落地后 index.json 的写方在那边，读方在这里，格式：
//   {"items":[{"file":"a.png","ok":true,"partNo":123}, ...]}
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 图集里的一张图
struct ImageSetEntry {
    QString strPath;    // 绝对路径
    QString strName;    // 相对图集目录的名字（子目录带前缀，如 "NG/b.png"）
    int     nHint = -1;  // 原判定：-1 不知道，0 NG，1 OK
    quint64 nPartNo = 0;  // 20261031 ZJH 件号（index.json 给的，没有为 0）
};

// 20261031 ZJH 一个图集：目录加目录下的图
struct ImageSet {
    QString                 strDir;       // 20261031 ZJH 图集目录
    QVector<ImageSetEntry>  vecEntries;   // 按相对名字排序
    int                     nSkippedPeers = 0;   // 20261111 ZJH 评审 G1：扫描时跳过的同组帧（_C<n>）张数，汇总里告诉用户
};

// 20260915 ZJH 扫目录（本层 + 一层子目录）；目录不存在返回 false 并写 pErr。空目录不算错（返回 true、空表）
bool scanImageSet(const QString& strDir, ImageSet* pSet, QString* pErr);
// 20260915 ZJH 只按路径判原判定（子目录名 / 文件名前缀），不看 index.json
int verdictHintOf(const QString& strRelativeName);
// 20260915 ZJH 目录下有 index.json 就用它覆盖 nHint/nPartNo（按 file 相对名匹配）；没有文件返回 true 不动；坏 JSON 返回 false
bool applyIndexJson(ImageSet* pSet, QString* pErr);
QStringList imageSetExtensions();   // 认的扩展名（小写，不带点）

}
