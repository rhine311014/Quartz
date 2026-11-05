#pragma once
#include <QCoreApplication>   // 20260930 ZJH P6h：instanceTagText 的穴位写法按界面语言
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <cmath>
#include <limits>   // 20260928 ZJH ⑤b：位置缺省 NaN

namespace quartz::abi {

// 20260903 ZJH 结果表键名约定（S1 设计 §2.1）：所有算子共用这四个字段名，清单/判定/界面按它们找，不猜
inline constexpr const char* kFieldOk      = "ok";        // bool ×1：本节点判定
inline constexpr const char* kFieldItems   = "items";     // CheckItem 列表
inline constexpr const char* kFieldOverlay = "overlay";   // OverlayItem 列表
inline constexpr const char* kFieldBase    = "base";      // HHomMat2D：基准坐标系（S0-b3 已定）
// 20260927 ZJH ④ 条件跳过：两个**保留字段名**（别的算子不许输出同名字段，TestToolCatalog 遍历全部已登记算子拦）。
// header-only 常量，不进导出表也不动任何结构布局，kAbiVersion 不动
inline constexpr const char* kFieldSkipped = "skipped";   // 引擎给「不适用」（条件没放行）的节点写的标记，值 "branch"；判定 / 通信节点据此当它不参与
inline constexpr const char* kFieldBranch  = "branch";    // bool ×1：条件节点的放行结论，引擎读它决定下游走不走
// 20260928 ZJH ⑤b 逐个检测（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R6 / R7）：skipped 标记的两种值。
// 第一个元素是原因；noinstance 另带第二个元素 = 源节点名（判定点名用）。单跑播种「不适用」只认 branch（noinstance 不是分支没走）
inline constexpr const char* kSkipBranch     = "branch";       // 条件没放行，这一支本件不适用（④）
inline constexpr const char* kSkipNoInstance = "noinstance";   // 逐个检测的源这一件一个都没有（没跑成 / 一个都没找到）——区内「没有可测」
// 20260928 ZJH ⑤b 引擎写回区内节点时另写的**保留字段名**（别的算子不许输出同名字段，TestToolCatalog 遍历拦）
inline constexpr const char* kFieldOks         = "oks";           // Bool 列表（each 轴）：逐个的结论；ok 仍是单值 = 全部个的与（Ruling ⑤b-h）
inline constexpr const char* kFieldPayloadInst = "payloadInst";   // Int ×1：无轴载荷（剖面、边候选…）留的是第几个（0 起）
inline constexpr const char* kFieldSegPrefix   = "seg_";          // <节点>.seg_<轴>：各个在该轴上的段长（Ruling ⑤b-v：字段名不能带点，键按最后一个点切节点名）
inline constexpr const char* kAxisEach         = "each";          // 写回后的逐个列表的轴名（独立轴名，不与区内二级匹配自己的 instance 轴混）
// 20260928 ZJH ⑤b 检查项 QVariantMap 上引擎盖的键（写回时直接改 map；界面经 CheckItem 的同名字段读，P3a）
inline constexpr const char* kItemInst   = "inst";   // 这一项属于第几个（0 起）；没有 = 不是逐个的
inline constexpr const char* kItemNote   = "note";   // 这一项的原因（引擎补的 NaN 项写这一个为什么没量）
inline constexpr const char* kItemCavity = "cav";    // 序号是穴位号（固定穴位模式，P5 盖）
inline constexpr const char* kItemRow    = "r";      // 这一个的位置（源给的件位置：行），事后对得回是料盘上哪一件
inline constexpr const char* kItemCol    = "c";      // 这一个的位置：列
// 20260929 ZJH P5d（表达式判定 裁定 P5-l）：这一项是「提示」——越限 / 算不出，但它是只提示的规则（计算节点的提示级）：检查项仍合格、不进节点结论。
// 只在为真时写键：老插件照旧写出的项、合格 / 不合格的项与今天逐字相同
inline constexpr const char* kItemWarn   = "warn";
// 20260928 ZJH ⑤b P5a（R9）：固定穴位模式下源出的「各穴有没有料」（instance 轴 Bool，长度 = 穴位数）。表里有它且非空 = 穴位模式：
// 引擎据此判空穴（空穴那一个区内不跑、不补项、不标号，空穴的 NG 由源那一行报——裁定 1），不靠 NaN 猜
inline constexpr const char* kFieldCavityFilled = "cavityFilled";

// 20260928 ZJH ⑤b R1：「第几个」的写法——变长模式「#k」、固定穴位模式「k 号穴」（k = nInst + 1，nInst 0 起）。
// 原因、判定、导出、图上标签、界面都用这一个，写法只在这里定义。header-only 内联，不进导出表、不动布局，kAbiVersion 不变
// 20260930 ZJH P6h：穴位写法分两份——界面 / 原因 / 图上标签随界面语言；导出（CSV，裁定 P6-g）传 bForExport = true 留中文原文。
// 「#k」不分语言。translate 对 bCavity 的整句查表（上下文 CheckItem），没装译文时与原来逐字相同
inline QString instanceTagText(int nInst, bool bCavity, bool bForExport = false) {
    if (!bCavity) return QStringLiteral("#%1").arg(nInst + 1);                           // 变长模式：#k，各语言通用
    if (bForExport) return QStringLiteral("%1 号穴").arg(nInst + 1);                      // 导出：中文原文（i18n: skip）
    return QCoreApplication::translate("CheckItem", "%1 号穴").arg(nInst + 1);            // 界面：按当前界面语言
}

// 20260929 ZJH 规范审查 P2-a：「不限」哨兵的具名常量。±1e9 这个魔数在全仓 130 个文件里写了约 450 处（参数缺省、量程、判定），
// 各写各的字面量，改一次口径要改几百处、漏一处就是一个只在极端值下现形的错判。先把常量立在这里、本文件自己改用它；
// 其余各处的替换排在 P2-b（改动面大、与设备线高度交叠，按用户 09-29 裁定等设备线合进 main 后一次做完）。
// header-only constexpr，不进导出表、不动任何结构布局，kAbiVersion 不变
inline constexpr double kUnlimited = 1e9;   // 限值 >= kUnlimited 或 <= -kUnlimited 视为不限

// 20260903 ZJH 检查项：一条「实测值对限值」的判定，算子产出、判定算子汇总、界面列表显示。header-only，
// 不进 abi 的导出表与结构布局（kAbiVersion 不动）。存进 ResultTable 时用 toVariant() 变成 QVariantMap，
// 键名固定，两边都不手写字符串
struct CheckItem {
    QString strNode;        // 打包时由工位线程填，算子留空
    QString strName;        // 显示名，如「直径」
    QString strSource;      // 节点.字段，如「找圆.diameter」
    double  dValue = 0.0;         // 20261031 ZJH 实测值，量不到时是 NaN
    double  dMin = -kUnlimited;   // 20260903 ZJH ±1e9 视为不限：Double 参数没有「空」，用哨兵而不是另加一个 bool
    double  dMax = kUnlimited;    // 20260929 ZJH 规范审查 P2-a：字面量换成 kUnlimited，数值不变
    QString strUnit;              // 20261031 ZJH 单位文字
    bool    bOk = false;          // 20261031 ZJH 本项是否合格
    // 20260928 ZJH ⑤b（设计修订 v2 R1 / R13）：逐个检测的检查项由引擎写回时盖戳，算子不用管。**尾部追加**；toVariant 只在有值时写键，
    // 插件照旧写出的 map 没有这些键 → fromVariant 取缺省。不升 kAbiVersion：跨 DLL 走的是 QVariantMap，不是这个结构体
    int     nInstance = -1;                                           // 第几个（0 起）；-1 = 不是逐个的
    bool    bCavity = false;                                          // 序号是穴位号（固定穴位模式，界面写「k 号穴」而不是「#k」）
    QString strNote;                                                  // 原因（引擎给没跑成的个补的 NaN 项写这一个为什么没量）
    double  dInstRow = std::numeric_limits<double>::quiet_NaN();      // 这一个的位置（源给的件位置），没有 = NaN
    double  dInstCol = std::numeric_limits<double>::quiet_NaN();      // 20261031 ZJH 这一个的位置：列，没有 = NaN
    // 20260929 ZJH P5d（裁定 P5-l）：提示 = bOk 为真且 bWarn 为真——bOk 仍为真，老的读者（宿主接口、SPC、报警、判定汇总）一律当合格，提示不改变任何结论；
    // bOk 为假时不看 bWarn（NG 压过提示）。**尾部追加**，toVariant 只在为真时写键，不升 kAbiVersion（跨 DLL 走的是 QVariantMap）
    bool    bWarn = false;

    static bool unlimited(double d) { return d <= -kUnlimited || d >= kUnlimited; }   // 20260929 ZJH 规范审查 P2-a：同上
    // 20260903 ZJH NaN 永远不在范围内：卡尺量不到边、找圆拟合失败时 value 是 NaN，必须判不合格而不是「没有限值就合格」
    static bool inRange(double dValue, double dMin, double dMax) {
        if (std::isnan(dValue)) return false;  // 20261031 ZJH NaN 一律不合格
        if (!unlimited(dMin) && dValue < dMin) return false;  // 20261031 ZJH 有下限且低于下限，不合格
        if (!unlimited(dMax) && dValue > dMax) return false;  // 20261031 ZJH 有上限且高于上限，不合格
        return true;  // 20261031 ZJH 在范围内
    }
    // 20261031 ZJH 转成 QVariantMap 存进结果表，键名固定
    QVariantMap toVariant() const {
        QVariantMap m;  // 20261031 ZJH 输出的键值表
        m.insert(QStringLiteral("name"), strName);  // 20261031 ZJH 显示名
        m.insert(QStringLiteral("source"), strSource);  // 20261031 ZJH 来源「节点.字段」
        m.insert(QStringLiteral("value"), dValue);      // 20261031 ZJH 实测值
        m.insert(QStringLiteral("min"), dMin);          // 20261031 ZJH 下限
        m.insert(QStringLiteral("max"), dMax);          // 20261031 ZJH 上限
        m.insert(QStringLiteral("unit"), strUnit);      // 20261031 ZJH 单位
        m.insert(QStringLiteral("ok"), bOk);            // 20261031 ZJH 是否合格
        // 20260928 ZJH ⑤b：只在有值时写——不是逐个的项与今天逐字相同（记录库 / 宿主接口看到的 map 不变）
        if (nInstance >= 0) m.insert(QLatin1String(kItemInst), nInstance);
        if (bCavity) m.insert(QLatin1String(kItemCavity), true);  // 20261031 ZJH 穴位模式才写
        if (!strNote.isEmpty()) m.insert(QLatin1String(kItemNote), strNote);  // 20261031 ZJH 有原因才写
        if (!std::isnan(dInstRow)) m.insert(QLatin1String(kItemRow), dInstRow);  // 20261031 ZJH 有位置才写行
        if (!std::isnan(dInstCol)) m.insert(QLatin1String(kItemCol), dInstCol);  // 20261031 ZJH 有位置才写列
        if (bWarn) m.insert(QLatin1String(kItemWarn), true);   // 20260929 ZJH P5d：只在提示时写
        return m;  // 20261031 ZJH 返回打包好的表
    }
    // 20261031 ZJH 从 QVariantMap 还原一个检查项，缺键取缺省
    static CheckItem fromVariant(const QVariantMap& m) {
        CheckItem it;  // 20261031 ZJH 还原出的检查项
        it.strName = m.value(QStringLiteral("name")).toString();            // 20261031 ZJH 显示名
        it.strSource = m.value(QStringLiteral("source")).toString();        // 20261031 ZJH 来源「节点.字段」
        it.dValue = m.value(QStringLiteral("value"), 0.0).toDouble();       // 20261031 ZJH 实测值，缺键当 0
        it.dMin = m.value(QStringLiteral("min"), -kUnlimited).toDouble();   // 20260929 ZJH 规范审查 P2-a：缺键 = 不限
        it.dMax = m.value(QStringLiteral("max"), kUnlimited).toDouble();    // 20261031 ZJH 缺键 = 不限
        it.strUnit = m.value(QStringLiteral("unit")).toString();            // 20261031 ZJH 单位
        it.bOk = m.value(QStringLiteral("ok"), false).toBool();             // 20261031 ZJH 是否合格，缺键当不合格
        // 20260928 ZJH ⑤b：缺键取缺省（不是逐个的项、插件照旧写出的项）
        it.nInstance = m.value(QLatin1String(kItemInst), -1).toInt();
        it.bCavity = m.value(QLatin1String(kItemCavity), false).toBool();   // 20261031 ZJH 缺键 = 不是穴位模式
        it.strNote = m.value(QLatin1String(kItemNote)).toString();          // 20261031 ZJH 原因，缺键为空
        it.dInstRow = m.value(QLatin1String(kItemRow), std::numeric_limits<double>::quiet_NaN()).toDouble();  // 20261031 ZJH 位置行，缺键 = NaN
        it.dInstCol = m.value(QLatin1String(kItemCol), std::numeric_limits<double>::quiet_NaN()).toDouble();  // 20261031 ZJH 位置列，缺键 = NaN
        it.bWarn = m.value(QLatin1String(kItemWarn), false).toBool();   // 20260929 ZJH P5d：缺键 = 不是提示
        return it;  // 20261031 ZJH 返回还原好的检查项
    }
};

// 20261031 ZJH 一组检查项打包成列表，存结果表的 items 字段
inline QVariantList checkItemsToList(const QVector<CheckItem>& vec) {
    QVariantList lst;  // 20261031 ZJH 输出列表
    for (const CheckItem& it : vec) lst.push_back(it.toVariant());  // 20261031 ZJH 逐项转成表压入
    return lst;        // 20261031 ZJH 返回列表
}
// 20261031 ZJH 从结果表里的列表还原一组检查项
inline QVector<CheckItem> checkItemsFromList(const QVariantList& lst) {
    QVector<CheckItem> vec;  // 20261031 ZJH 输出的检查项组
    for (const QVariant& v : lst) vec.push_back(CheckItem::fromVariant(v.toMap()));  // 20261031 ZJH 逐个元素当表还原
    return vec;              // 20261031 ZJH 返回还原好的检查项组
}

}
