#pragma once
// ============================================================================
// 20261011 ZJH Q3-T2 模板状态（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §1.2；纯函数，见 TestTemplateStatus.cpp）。
// A 面「模板状态」面板与装配看板「当前品种的模板」共用一份：清单照模板制作页的列法（templateEntries），
// 版本号照模板制作页的口径（读版本库 + 当前建模键 → onlineVersion），最近一次回测取版本库里的 lastBacktest。
// 连续定位失败由 TemplateFailTracker 按每件记录数（只数模板条目里的节点），页面把它的数合进行里。
// 20261015 ZJH Q12c-T3（设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §2）：拆成两段——
// templateStatusSnapshot 在界面线程从方案里抄出读盘要的东西（不碰盘），templateStatusRead 照快照读版本库出行（任意线程，可带缓存）；
// templateStatusRows 仍是两段连着调（生产里已没有调用方，留给用例：拆分前后同一判法）。后台那一段由 TemplateStatusService 跑。
// ============================================================================
#include "DisplayPack.h"        // vision::NodeBrief
#include "TemplateVersions.h"   // 20261015 ZJH Q12c-T3 vision::TemplateVersion / TemplateVersionStore（清单缓存记读出的版本表）

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <atomic>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：方案（拍快照时只读）
class ToolRegistry;  // 20261031 ZJH 前置声明：工具注册表（列清单时查规格）
}

namespace quartz::ui {

// 20261011 ZJH 一行模板状态
struct TemplateStatusRow {
    QString strStation;             // 节点所在工位（检测工位 / 位置工位 / 记录工位）
    QString strNode;                // 节点名
    QString strGroupKey;            // 分组键（检测工位自己 / 装配工位）
    QString strGroup;               // 分组标题
    QString strLabel;               // 显示文字（同模板制作页清单）
    QString strVersion;             // 「v3」「未登记」「未训练」「没有模板」「训练集」「交付包」「版本库读不出：…」
    QString strBacktest;            // 最近一次回测一句（没回测过为空）
    int nOnline = 0;                // 线上版本号（0 = 没登记 / 不适用）
    bool bBacktestFailed = false;   // 最近一次回测没过（线上仍是旧版本）
    bool bProblem = false;          // 要人看一眼：版本库读不出、没有模板、未训练
    int nFailStreak = 0;            // 连续定位失败件数（页面合并 TemplateFailTracker 的数）
};

// 20261011 ZJH 全方案的模板状态行（顺序同模板制作页清单）。nProduct = 按品种条目按哪个品种列（-1 = 跟产线当前品种）
// 20261015 ZJH Q12c-T3：= templateStatusRead(templateStatusSnapshot(…), nullptr)，在调用线程上读盘
QVector<TemplateStatusRow> templateStatusRows(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct);

// 20261015 ZJH Q12c-T3 快照里的一条：界面线程从方案里抄出来的、读盘那一段要的全部东西（读盘那一段不再碰方案）
struct TemplateStatusItem {
    TemplateStatusRow row;     // 行里不读盘就定的部分（工位 / 节点 / 分组 / 显示文字；训练集、交付包、没有模板已写好版本列）
    bool bReadStore = false;   // 要读版本库（模板类 / BV 槽）；假 = row 已是最终的
    QVariantMap model;         // 方案此刻的建模键（readEntryModel；隐式共享，拷到别的线程只读是安全的）
    QString strFileKey;        // 版本清单文件键（TemplateEntry::fileKey）
    // 20261029 ZJH 全仓审核相邻问题（A1-6 的状态页一侧）：条目逻辑键（TemplateEntry::key）。文件键净化后会撞名（「形状匹配 2」与「形状匹配_2」），
    // 读清单时带上它核清单里记的条目，撞名的清单不当自己的（同模板制作页）
    QString strEntryKey;
};

// 20261015 ZJH Q12c-T3 全方案模板状态的快照（界面线程拍，不碰盘）
struct TemplateStatusSnapshot {
    QString strRecipesDir;                  // recipes 目录（界面线程算好传进来：Paths 的静态量不加锁，不在后台线程现取）
    QString strAssetPrefix;                 // 资产前缀（版本库按它分目录）
    QVector<TemplateStatusItem> vecItems;   // 逐条（顺序同模板制作页清单）
};

// 20261015 ZJH Q12c-T3 界面线程拍快照：清单列法同模板制作页、建模键读方案；不读盘（modelFile 读不读得到、版本库都留给读盘那一段）
TemplateStatusSnapshot templateStatusSnapshot(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct);

// 20261015 ZJH Q12c-T3 版本清单缓存（只给一条线程用，不加锁）：按清单路径记「在不在 + 修改时间 + 大小 + 本进程写序号」与读出的结果，
// 四样都没变就不重新读、不重新解析。修改时间离记下时太近（< kRacyMs，含时钟往回）的不信，下次照读——一个时钟跳内写两次、大小又相同时
// 光看修改时间认不出（git 的 racy-clean 同一个办法）；本进程的写另有写序号兜底，别的进程 / 别的机器写的靠这一条。
// 20261015 ZJH Q12c 评审：读失败的不信（B-I1：网络盘抖一下 / 杀毒短时独占时戳不变而打不开，记下来就一直显示「读不出」，下一轮照读）；
// 命中满 kMaxHits 次也强制重读一次（A-M5：SMB 客户端的属性缓存约 10 s、文件服务器时钟比本机慢时「太新不信」失效——别的机器写的清单最多晚这么久）
class TemplateManifestCache {
public:
    static constexpr qint64 kRacyMs = 3000;   // 修改时间离「现在」多近算不可信（覆盖 FAT 的 2 s 分辨率与小的时钟偏差）
    static constexpr int kMaxHits = 12;       // 20261015 ZJH 连续命中多少次后强制重读一次（面板每 5 s 要一次 → 约 1 分钟）
    // 20261015 ZJH 读一份清单：语义同 TemplateVersionStore::load（不在 = 空表、返回真；坏了返回假并说原因——读失败不记成可信，下一轮照读）
    // 20261029 ZJH 全仓审核相邻问题：strEntryKey 同 TemplateVersionStore::load（给了就核清单记的条目键）。缓存按清单路径记，
    // 命中还要求记下时用的条目键相同——撞名的两个条目共用一个路径，不能拿 A 读成的结果交给 B
    bool load(const vision::TemplateVersionStore& store, const QString& strStation, const QString& strFileKey,
              QVector<vision::TemplateVersion>* pOut, QJsonObject* pLast, QString* pErr, const QString& strEntryKey = QString());
    void retainOnly(const QSet<QString>& setPaths);   // 20261015 ZJH 只留这些清单路径（一轮读完丢掉方案里已经没有的条目）
    int size() const { return static_cast<int>(m_hash.size()); }   // 20261015 ZJH 记着几份（用例读）
    int parseCount() const { return m_nParses; }                   // 20261015 ZJH 累计真读盘解析了几次（命中不加；用例读）

private:
    // 20261015 ZJH 一份清单记下的戳与结果
    struct Item {
        quint64 nSerial = 0;                         // 本进程写序号（manifestWriteSerial）
        bool bExists = false;                        // 文件在不在
        qint64 nSize = -1;                           // 大小（字节；不在 = -1）
        qint64 nMtimeMs = 0;                         // 修改时间（毫秒时间戳；不在 = 0）
        bool bRacy = false;                          // 记下时修改时间离现在太近：下次照读
        bool bOk = true;                             // 读成没有（坏文件 / 打不开 = 假：下次照读）
        int nHits = 0;                               // 20261015 ZJH 记下之后连续命中几次（满 kMaxHits 强制重读）
        QString strEntryKey;                         // 20261029 ZJH 全仓审核：读时核的条目键（命中要求相同）
        QVector<vision::TemplateVersion> vecVersions;  // 读出的版本表
        QJsonObject last;                            // 读出的最近一次回测
        QString strErr;                              // 读坏时的原因
    };
    QHash<QString, Item> m_hash;   // 清单路径 → 记下的
    int m_nParses = 0;             // 累计解析次数
};

// 20261015 ZJH Q12c-T3 照快照读盘出行（任意线程）。pCache 空 = 不缓存；pCancel 非空且被置位 = 读到一半收手（交回的行不完整，调用方丢掉）
QVector<TemplateStatusRow> templateStatusRead(const TemplateStatusSnapshot& snap, TemplateManifestCache* pCache, const std::atomic_bool* pCancel = nullptr);

// 20261011 ZJH 连续定位失败计数：只数关注的节点（模板条目的「工位/节点」）；没成功 +1、成功清零、跳过不动
class TemplateFailTracker {
public:
    static constexpr int kAlarmStreak = 3;   // 门限：连续 3 件（同报警中心「连续 NG 3 件」口径）
    static QString keyOf(const QString& strStation, const QString& strNode);  // 20261031 ZJH 计数键：工位与节点用斜杠连起来
    void setWatched(const QSet<QString>& setKeys);   // 换关注集：不再关注的计数丢掉
    // 一件记录的节点简报。返回真 = 关注节点的计数变了（20261011 ZJH Q3-T5：宿主据此决定要不要叫面板重涂，产线一直好时不被每件叫醒）
    bool onNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes);
    int streak(const QString& strStation, const QString& strNode) const;  // 20261031 ZJH 某节点当前连续没找到的件数，没记过为 0
    void clear();   // 全清（换型）

private:
    QSet<QString> m_setWatched;       // 关注的节点
    QHash<QString, int> m_mapStreak;  // 节点 → 连续失败件数
};

}  // namespace quartz::ui
