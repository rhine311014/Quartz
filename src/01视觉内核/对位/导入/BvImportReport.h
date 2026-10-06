#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入的报告——导入了什么、缺省补了什么、假缺省、
// 哪些功能开着但 P1 不执行、哪些 P1 不支持、还有哪些要人核对。
//
// 为什么要有一份报告（计划 P1-3「导入器」、10 章 §1.3）：
//   · 「不支持」不能静默忽略——现场切换前必须一条条看到（S-CAL-13、S-CFG-09）；
//   · BV「找不到即缺省」有三套缺省、还有「假缺省」（07 §2.4、X-96），导入时用了哪一个缺省要留痕，
//     否则现场对不上数时无从查起；
//   · P2 才用的字段只原样保留、不执行，开着的要提示。
// 每一条带「出处」（BV 文件相对路径 + 元素路径），现场照着就能在 BV 目录里找到原文。
// 不支持 / 标记类条目另带一个稳定标识 strCode（BV 键名，如 VObjectEnable），引擎与界面据它判断，不解析中文。
// ============================================================================
#include <QJsonObject>   // 报告的 JSON 形式（界面展示、存档）
#include <QString>       // 出处与说明
#include <QVector>       // 条目表

namespace quartz::align {

// 20261005 ZJH 报告条目的种类（整数值写进 JSON，只追加不重排）
enum class BvImportItemKind : int {
    Imported = 0,     // 20261005 ZJH 导入了什么（每个工位的汇总）
    Defaulted = 1,    // 20261005 ZJH 缺键取缺省（与 BV 启动路径同口径，07 §2.4）
    FakeDefault = 2,  // 20261005 ZJH 假缺省：BV 先赋缺省、紧接着无条件读当前元素，实际值未定义（X-96 / Q-01），请对照 BV 核对
    Marked = 3,       // 20261005 ZJH 功能开着、字段原样保留，但 P1 不执行（P2+ 工艺；10 章 §1.3）。20261006 ZJH 单字模式自 P2-2c 起执行，不再记这一类
    Unsupported = 4,  // 20261005 ZJH P1 不支持：缺省拒绝导入；选项放行时只标记（S-CAL-13、S-CFG-09）
    Warning = 5,      // 20261005 ZJH 其它要人核对的情况（同名元素、数量不等、地址重叠、标定参数会被拒…）
};

// 20261005 ZJH 一条报告
struct BvImportItem {
    BvImportItemKind eKind = BvImportItemKind::Imported;   // 20261005 ZJH 种类
    QString strWhere;     // 20261005 ZJH 出处：BV 文件相对路径 + 元素路径（如 WS0/Jobs/001/Job.xml#JobConfig/AlignParam/AlignMaxTime）
    QString strCode;      // 20261005 ZJH 稳定标识（不支持 / 标记类用 BV 键名；其余可空）
    QString strMessage;   // 20261005 ZJH 说明（已翻译）
};

// 20261005 ZJH 整份报告
struct BvImportReport {
    QVector<BvImportItem> vecItems;   // 20261005 ZJH 条目（按产生顺序）

    // 20261005 ZJH 追加一条
    void add(BvImportItemKind eKind, const QString& strWhere, const QString& strMessage, const QString& strCode = QString());
    // 20261005 ZJH 某一类的条数
    int count(BvImportItemKind eKind) const;
    // 20261005 ZJH 某一类的全部条目
    QVector<BvImportItem> items(BvImportItemKind eKind) const;
    // 20261005 ZJH 某一类里有没有这个标识（出处含 strWhereContains 才算；空 = 不限出处）
    bool hasCode(BvImportItemKind eKind, const QString& strCode, const QString& strWhereContains = QString()) const;
    // 20261005 ZJH 人读的整份报告（按种类分节，每条一行「出处：说明」）
    QString toText() const;
    // 20261005 ZJH JSON 形式：{"counts":{种类名:条数}, "items":[{kind, where, code, message}]}（界面展示、存档用）
    QJsonObject toJson() const;
    // 20261005 ZJH 种类的英文键名（JSON 用，不翻译）
    static QString kindKey(BvImportItemKind eKind);
    // 20261005 ZJH 种类的中文标题（toText 用，已翻译）
    static QString kindTitle(BvImportItemKind eKind);
};

}  // namespace quartz::align
