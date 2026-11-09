// 20261109 ZJH CPK 统计 P1：统计项与规格的数据层（见头文件）
#include "CpkConfig.h"
#include "Solution.h"   // 20261109 ZJH 方案与工位定义（extra 的读写、置脏）

#include <QCoreApplication>   // 20261109 ZJH 拒绝原因的翻译
#include <QJsonArray>
#include <QJsonDocument>      // 20261109 ZJH P3：解析撤销快照（cpkOnlyStep）
#include <QJsonValue>
#include <QSet>
#include <QUuid>              // 20261109 ZJH 新统计项 id 的随机串

namespace quartz::vision {

namespace {
// 20261109 ZJH 统计项对象里认识的键（其余进 extra 原样往返）
const QStringList& itemKnownKeys() {
    // 20261109 ZJH 函数内静态：第一次用时建一次
    static const QStringList s_lst{QStringLiteral("id"), QStringLiteral("kind"), QStringLiteral("node"),
                                   QStringLiteral("key"), QStringLiteral("name"), QStringLiteral("unit"),
                                   QStringLiteral("since")};   // 20261109 ZJH P2：加进来的时刻
    return s_lst;   // 20261109 ZJH 交回认识的键
}
// 20261109 ZJH P2：对位键的显示名与单位（显示名只给 lupdate 登记，取的时候按原文翻译）
struct AsmKeyInfo {
    const char* szKey;    // 20261109 ZJH 存盘键
    const char* szName;   // 20261109 ZJH 显示名原文
    const char* szUnit;   // 20261109 ZJH 单位
};
const AsmKeyInfo s_arrAsmKeys[] = {
    {kCpkAsmDx, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 产品偏差 ΔX"), "mm"},       // 20261109 ZJH 产品偏差 P
    {kCpkAsmDy, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 产品偏差 ΔY"), "mm"},
    {kCpkAsmDtheta, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 产品偏差 Δθ"), "°"},
    {kCpkAsmRckDx, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 复检偏差 X"), "mm"},      // 20261109 ZJH 复检偏差（每次复检）
    {kCpkAsmRckDy, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 复检偏差 Y"), "mm"},
    {kCpkAsmRckDd, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 复检偏差 D"), "°"},
    {kCpkAsmResX, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 贴合残差 X（只计 OK 件）"), "mm"},   // 20261109 ZJH 贴合残差（只有判 OK 的件）
    {kCpkAsmResY, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 贴合残差 Y（只计 OK 件）"), "mm"},
    {kCpkAsmResTheta, QT_TRANSLATE_NOOP("quartz::vision::CpkConfig", "对位 · 贴合残差 θ（只计 OK 件）"), "°"},
};
// 20261109 ZJH 按存盘键找对位键（没有 = 空指针）
const AsmKeyInfo* asmKeyInfo(const QString& strKey) {
    for (const AsmKeyInfo& k : s_arrAsmKeys) {   // 20261109 ZJH 逐个比
        if (strKey == QLatin1String(k.szKey)) return &k;   // 20261109 ZJH 对上了
    }
    return nullptr;   // 20261109 ZJH 认不出
}
// 20261109 ZJH 规格对象里认识的键
const QStringList& specKnownKeys() {
    // 20261109 ZJH 函数内静态：第一次用时建一次
    static const QStringList s_lst{QStringLiteral("lsl"), QStringLiteral("usl"), QStringLiteral("target")};
    return s_lst;   // 20261109 ZJH 交回认识的键
}
// 20261109 ZJH 一个值是不是「不限」（落在 ±1e9 以外，同 SpcMath::specUnlimited 的口径；这里不能依赖界面层）
bool unlimitedValue(double d) {
    return d <= -kCpkUnlimited || d >= kCpkUnlimited;   // 20261109 ZJH 哨兵及以外都算不限
}
// 20261109 ZJH 写拒绝原因（调用方给了出口才写），交回假
bool refuseCpk(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261109 ZJH 原因交给调用方
    return false;               // 20261109 ZJH 拒绝
}
}   // namespace

// 20261109 ZJH 种类的存盘键
QString cpkKindKey(CpkKind eKind) {
    switch (eKind) {   // 20261109 ZJH 按种类
    case CpkKind::CheckItem: return QStringLiteral("check");   // 20261109 ZJH 检查项
    case CpkKind::ToolField: return QStringLiteral("field");   // 20261109 ZJH 工具字段
    case CpkKind::Assembly:  return QStringLiteral("asm");     // 20261109 ZJH 对位结果
    }
    return QStringLiteral("check");   // 20261109 ZJH 枚举外的值（不会发生）：按检查项写
}

// 20261109 ZJH 存盘键 → 种类；认不出交回假
bool cpkKindFromKey(const QString& strKey, CpkKind* pKind) {
    CpkKind eKind = CpkKind::CheckItem;   // 20261109 ZJH 结果
    if (strKey == QLatin1String("check")) eKind = CpkKind::CheckItem;        // 20261109 ZJH 检查项
    else if (strKey == QLatin1String("field")) eKind = CpkKind::ToolField;   // 20261109 ZJH 工具字段
    else if (strKey == QLatin1String("asm")) eKind = CpkKind::Assembly;      // 20261109 ZJH 对位结果
    else return false;                                                       // 20261109 ZJH 认不出（新版本的种类）
    if (pKind) *pKind = eKind;   // 20261109 ZJH 交出
    return true;                 // 20261109 ZJH 认出来了
}

// 20261109 ZJH P2：全部对位键（按显示先后）
const QStringList& cpkAsmKeys() {
    // 20261109 ZJH 函数内静态：第一次用时建一次
    static const QStringList s_lst = [] {
        QStringList lst;                                          // 20261109 ZJH 结果
        for (const AsmKeyInfo& k : s_arrAsmKeys) lst << QString::fromLatin1(k.szKey);   // 20261109 ZJH 逐个收
        return lst;                                               // 20261109 ZJH 交回
    }();
    return s_lst;   // 20261109 ZJH 交回
}

// 20261109 ZJH P2：对位键的显示名（按界面语言）
QString cpkAsmKeyName(const QString& strKey) {
    const AsmKeyInfo* p = asmKeyInfo(strKey);   // 20261109 ZJH 找
    return p ? QCoreApplication::translate("quartz::vision::CpkConfig", p->szName) : strKey;   // 20261109 ZJH 认不出：原样（新版本的键）
}

// 20261109 ZJH P2：对位键的单位
QString cpkAsmKeyUnit(const QString& strKey) {
    const AsmKeyInfo* p = asmKeyInfo(strKey);   // 20261109 ZJH 找
    return p ? QString::fromUtf8(p->szUnit) : QString();   // 20261109 ZJH 认不出：空（「°」不是拉丁字符，按 UTF-8 读）
}

// 20261109 ZJH P2：工具字段的存盘键（同结果表的键「节点.字段」）
QString cpkFieldValueKey(const QString& strNode, const QString& strField) {
    return strNode + QLatin1Char('.') + strField;   // 20261109 ZJH 节点.字段
}

// 20261109 ZJH 显示名：起过名用名字，没起按来源拼
QString CpkItem::displayName() const {
    if (!strName.isEmpty()) return strName;                                   // 20261109 ZJH 起过名
    if (eKind == CpkKind::Assembly) return cpkAsmKeyName(strKey);             // 20261109 ZJH P2 对位键：按界面语言取显示名（不存进方案：换语言跟着换）
    if (strNode.isEmpty()) return strKey;                                     // 20261109 ZJH 没有节点：就是键
    return strNode + QStringLiteral(" · ") + strKey;                          // 20261109 ZJH 「节点 · 项」（同 SPC 序列的叫法）
}

// 20261109 ZJH 写成存盘对象：未知键垫底、已知键覆盖；空的名字 / 单位不写
QJsonObject CpkItem::toJson() const {
    QJsonObject o = extra;                                      // 20261109 ZJH 先铺未知键
    o.insert(QStringLiteral("id"), strId);                      // 20261109 ZJH id
    o.insert(QStringLiteral("kind"), cpkKindKey(eKind));        // 20261109 ZJH 种类
    o.insert(QStringLiteral("node"), strNode);                  // 20261109 ZJH 节点
    o.insert(QStringLiteral("key"), strKey);                    // 20261109 ZJH 项 / 字段 / 固定键
    if (!strName.isEmpty()) o.insert(QStringLiteral("name"), strName);   // 20261109 ZJH 起过名才写
    else o.remove(QStringLiteral("name"));                      // 20261109 ZJH 没起名：别让未知键里的同名残留
    if (!strUnit.isEmpty()) o.insert(QStringLiteral("unit"), strUnit);   // 20261109 ZJH 有单位才写
    else o.remove(QStringLiteral("unit"));                      // 20261109 ZJH 没单位：同上
    // 20261109 ZJH P2：加进来的时刻（有才写：P1 加的检查项条目存一次逐字不变）
    if (nSinceMs > 0) o.insert(QStringLiteral("since"), static_cast<double>(nSinceMs));   // 20261109 ZJH 毫秒数在 2^53 以内，按数写不丢精度
    else o.remove(QStringLiteral("since"));                     // 20261109 ZJH 不知道：不写
    return o;                                                   // 20261109 ZJH 交回
}

// 20261109 ZJH 读一条：id 空或种类认不出交回假（调用方原样保留那一条）
bool CpkItem::fromJson(const QJsonObject& o, CpkItem* pOut) {
    CpkItem it;                                                        // 20261109 ZJH 读出来的
    it.strId = o.value(QStringLiteral("id")).toString().trimmed();     // 20261109 ZJH id（去首尾空白）
    if (it.strId.isEmpty()) return false;                              // 20261109 ZJH 没有 id：认不出
    if (!cpkKindFromKey(o.value(QStringLiteral("kind")).toString(), &it.eKind)) return false;   // 20261109 ZJH 种类认不出
    it.strNode = o.value(QStringLiteral("node")).toString();           // 20261109 ZJH 节点
    it.strKey = o.value(QStringLiteral("key")).toString();             // 20261109 ZJH 项 / 字段 / 固定键
    it.strName = o.value(QStringLiteral("name")).toString();           // 20261109 ZJH 显示名
    it.strUnit = o.value(QStringLiteral("unit")).toString();           // 20261109 ZJH 单位
    const QJsonValue vSince = o.value(QStringLiteral("since"));        // 20261109 ZJH P2：加进来的时刻
    if (vSince.isDouble() && vSince.toDouble() > 0.0) it.nSinceMs = static_cast<qint64>(vSince.toDouble());   // 20261109 ZJH 是正数才用（别的当不知道）
    for (auto itKey = o.constBegin(); itKey != o.constEnd(); ++itKey) {   // 20261109 ZJH 逐个键
        if (!itemKnownKeys().contains(itKey.key())) it.extra.insert(itKey.key(), itKey.value());   // 20261109 ZJH 不认识的原样收着
    }
    if (pOut) *pOut = it;   // 20261109 ZJH 交出
    return true;            // 20261109 ZJH 读成
}

// 20261109 ZJH 逐字段比
bool CpkItem::operator==(const CpkItem& o) const {
    return strStation == o.strStation && toJson() == o.toJson();   // 20261109 ZJH 工位 + 存盘对象（含未知键）都一样
}

// 20261109 ZJH 下限填了没有
bool CpkSpec::hasLsl() const { return !unlimitedValue(dLsl); }
// 20261109 ZJH 上限填了没有
bool CpkSpec::hasUsl() const { return !unlimitedValue(dUsl); }
// 20261109 ZJH 至少填了一侧
bool CpkSpec::hasAny() const { return hasLsl() || hasUsl(); }
// 20261109 ZJH 两侧都填时下限要小于上限
bool CpkSpec::valid() const { return !(hasLsl() && hasUsl()) || dLsl < dUsl; }

// 20261109 ZJH 写成存盘对象：未知键垫底；不限的一侧不写；门槛照写
QJsonObject CpkSpec::toJson() const {
    QJsonObject o = extra;                                       // 20261109 ZJH 先铺未知键
    if (hasLsl()) o.insert(QStringLiteral("lsl"), dLsl);         // 20261109 ZJH 填了下限才写
    else o.remove(QStringLiteral("lsl"));                        // 20261109 ZJH 不限：不写
    if (hasUsl()) o.insert(QStringLiteral("usl"), dUsl);         // 20261109 ZJH 填了上限才写
    else o.remove(QStringLiteral("usl"));                        // 20261109 ZJH 不限：不写
    o.insert(QStringLiteral("target"), dTarget);                 // 20261109 ZJH 门槛
    return o;                                                    // 20261109 ZJH 交回
}

// 20261109 ZJH 读一条规格：缺的一侧 = 不限；门槛不是正数 = 缺省
CpkSpec CpkSpec::fromJson(const QJsonObject& o) {
    CpkSpec s;   // 20261109 ZJH 读出来的（缺省两侧不限、门槛 1.33）
    const QJsonValue vLsl = o.value(QStringLiteral("lsl"));   // 20261109 ZJH 下限
    if (vLsl.isDouble()) s.dLsl = vLsl.toDouble();            // 20261109 ZJH 是数才用（null / 文本 = 不限）
    const QJsonValue vUsl = o.value(QStringLiteral("usl"));   // 20261109 ZJH 上限
    if (vUsl.isDouble()) s.dUsl = vUsl.toDouble();            // 20261109 ZJH 是数才用
    const QJsonValue vTarget = o.value(QStringLiteral("target"));   // 20261109 ZJH 门槛
    if (vTarget.isDouble() && vTarget.toDouble() > 0.0) s.dTarget = vTarget.toDouble();   // 20261109 ZJH 正数才用（0 / 负数没有意义）
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261109 ZJH 逐个键
        if (!specKnownKeys().contains(it.key())) s.extra.insert(it.key(), it.value());   // 20261109 ZJH 不认识的原样收着
    }
    return s;   // 20261109 ZJH 交回
}

// 20261109 ZJH 逐字段比
bool CpkSpec::operator==(const CpkSpec& o) const {
    return toJson() == o.toJson();   // 20261109 ZJH 存盘对象一样就一样（哨兵以外的不限值都写成「不写」，比较口径同存盘）
}

// 20261109 ZJH 一个工位的统计项：读不出的条目跳过
QVector<CpkItem> cpkItemsOf(const StationDef& st) {
    QVector<CpkItem> vec;                                                          // 20261109 ZJH 结果
    const QJsonArray arr = st.extra.value(QLatin1String(kCpkItemsKey)).toArray();  // 20261109 ZJH 工位附加键里的数组（没有 = 空）
    for (const QJsonValue& v : arr) {   // 20261109 ZJH 逐条
        CpkItem it;                     // 20261109 ZJH 这一条
        if (!v.isObject() || !CpkItem::fromJson(v.toObject(), &it)) continue;   // 20261109 ZJH 读不出：跳过（写回时原样保留）
        it.strStation = st.strName;     // 20261109 ZJH 工位按所在工位填
        vec.push_back(it);              // 20261109 ZJH 收下
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH 全方案的统计项：按工位先后
QVector<CpkItem> cpkItemsOf(const Solution& sol) {
    QVector<CpkItem> vec;                                    // 20261109 ZJH 结果
    for (const StationDef& st : sol.stations) vec += cpkItemsOf(st);   // 20261109 ZJH 逐个工位接起来
    return vec;                                              // 20261109 ZJH 交回
}

// 20261109 ZJH P2：工具字段类的统计项 → 随件落盘的数（同一个键只留一条：两条统计项选了同一个字段只存一份）
RecordValueSpecs cpkFieldValueSpecs(const QVector<CpkItem>& vecItems) {
    RecordValueSpecs vec;   // 20261109 ZJH 结果
    QSet<QString> setKeys;  // 20261109 ZJH 已收的键
    for (const CpkItem& it : vecItems) {   // 20261109 ZJH 逐条
        if (it.eKind != CpkKind::ToolField) continue;                  // 20261109 ZJH 只要工具字段（检查项走 items、对位键是固定组）
        if (it.strNode.isEmpty() || it.strKey.isEmpty()) continue;     // 20261109 ZJH 坏条目：没法抄
        const QString strKey = cpkFieldValueKey(it.strNode, it.strKey);   // 20261109 ZJH 存盘键
        if (setKeys.contains(strKey)) continue;                        // 20261109 ZJH 收过了
        setKeys.insert(strKey);                                        // 20261109 ZJH 记下
        vec.push_back(RecordValueSpec{strKey, it.strNode, it.strKey, false});   // 20261109 ZJH 每件都抄（不论 OK / NG）
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH P2：取这个工位的统计项再换算
RecordValueSpecs cpkFieldValueSpecs(const StationDef& st) {
    return cpkFieldValueSpecs(cpkItemsOf(st));   // 20261109 ZJH 读不出的条目已跳过
}

// 20261109 ZJH 整组换掉一个工位的统计项（规则见头文件）
bool setCpkItems(Solution& sol, const QString& strStation, const QVector<CpkItem>& vecItems, QString* pErr) {
    StationDef* pSt = sol.station(strStation);   // 20261109 ZJH 要改的工位
    if (!pSt) return refuseCpk(pErr, QCoreApplication::translate("quartz::vision::CpkConfig", "方案里没有工位「%1」").arg(strStation));   // 20261109 ZJH 工位不在
    QSet<QString> setOther;   // 20261109 ZJH 别的工位已用的 id
    for (const StationDef& st : sol.stations) {   // 20261109 ZJH 逐个工位
        if (st.strName == strStation) continue;    // 20261109 ZJH 自己这个工位：整组要换掉，不算
        for (const CpkItem& it : cpkItemsOf(st)) setOther.insert(it.strId);   // 20261109 ZJH 收下别的工位的 id
    }
    QSet<QString> setMine;   // 20261109 ZJH 这一组里已见过的 id
    for (const CpkItem& it : vecItems) {   // 20261109 ZJH 逐条核
        const QString strId = it.strId.trimmed();   // 20261109 ZJH 去首尾空白
        // 20261109 ZJH id 空：拒
        if (strId.isEmpty()) return refuseCpk(pErr, QCoreApplication::translate("quartz::vision::CpkConfig", "统计项「%1」没有 id").arg(it.displayName()));
        // 20261109 ZJH 与本组或别的工位重复：拒（规格按 id 索引，重复了两条会抢同一份规格）
        if (setMine.contains(strId) || setOther.contains(strId)) {
            return refuseCpk(pErr, QCoreApplication::translate("quartz::vision::CpkConfig", "统计项 id「%1」重复").arg(strId));
        }
        setMine.insert(strId);   // 20261109 ZJH 记下
    }
    QJsonArray arrNew;   // 20261109 ZJH 新数组：新的一组 + 读不出的老条目
    for (const CpkItem& it : vecItems) arrNew.append(it.toJson());   // 20261109 ZJH 新的一组（不写工位）
    const QJsonArray arrOld = pSt->extra.value(QLatin1String(kCpkItemsKey)).toArray();   // 20261109 ZJH 原来那一组
    for (const QJsonValue& v : arrOld) {   // 20261109 ZJH 逐条看老的
        CpkItem probe;   // 20261109 ZJH 试读
        if (v.isObject() && CpkItem::fromJson(v.toObject(), &probe)) continue;   // 20261109 ZJH 读得出：已由新的一组代表
        arrNew.append(v);   // 20261109 ZJH 读不出（新版本的种类、坏条目）：原样留在末尾
    }
    const QJsonValue vOld = pSt->extra.value(QLatin1String(kCpkItemsKey));   // 20261109 ZJH 改前的值（比较用）
    if (arrNew.isEmpty()) pSt->extra.remove(QLatin1String(kCpkItemsKey));     // 20261109 ZJH 一条都没有：删键（老方案存一次逐字不变）
    else pSt->extra.insert(QLatin1String(kCpkItemsKey), arrNew);              // 20261109 ZJH 写回
    if (pSt->extra.value(QLatin1String(kCpkItemsKey)) != vOld) {              // 20261109 ZJH 变了
        sol.markDirty();                                                      // 20261109 ZJH 置脏
        sol.notifyCpkItemsChanged(strStation);                                // 20261109 ZJH P2：通知（装配器热换这个工位运行器的选中组；pSt 之后别再用）
    }
    return true;   // 20261109 ZJH 写成
}

// 20261109 ZJH 规格表：值不是对象的条目丢掉
CpkSpecMap cpkSpecsFromJson(const QJsonObject& o) {
    CpkSpecMap map;   // 20261109 ZJH 结果
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261109 ZJH 逐个 id
        if (!it.value().isObject()) continue;                     // 20261109 ZJH 坏条目：没法表示，丢掉
        map.insert(it.key(), CpkSpec::fromJson(it.value().toObject()));   // 20261109 ZJH 收下
    }
    return map;   // 20261109 ZJH 交回
}

// 20261109 ZJH 规格表写成对象
QJsonObject cpkSpecsToJson(const CpkSpecMap& map) {
    QJsonObject o;   // 20261109 ZJH 结果
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) o.insert(it.key(), it.value().toJson());   // 20261109 ZJH 逐个写
    return o;   // 20261109 ZJH 交回
}

// 20261109 ZJH 方案里此刻的规格表
CpkSpecMap cpkSpecsOf(const Solution& sol) {
    return cpkSpecsFromJson(sol.extra.value(QLatin1String(kCpkSpecsKey)).toObject());   // 20261109 ZJH 没有键 = 空表
}

// 20261109 ZJH 整表换掉规格：空表删键；变了才置脏
void setCpkSpecs(Solution& sol, const CpkSpecMap& map) {
    const QJsonValue vOld = sol.extra.value(QLatin1String(kCpkSpecsKey));   // 20261109 ZJH 改前（比较用）
    const QJsonObject oNew = cpkSpecsToJson(map);                           // 20261109 ZJH 新表
    if (oNew.isEmpty()) sol.extra.remove(QLatin1String(kCpkSpecsKey));      // 20261109 ZJH 空表：删键（老配方存一次逐字不变）
    else sol.extra.insert(QLatin1String(kCpkSpecsKey), oNew);               // 20261109 ZJH 写回
    if (sol.extra.value(QLatin1String(kCpkSpecsKey)) != vOld) sol.markDirty();   // 20261109 ZJH 变了才置脏
}

// 20261109 ZJH 新统计项 id：随机串，与方案里已有的统计项、规格键都不撞
QString newCpkItemId(const Solution& sol) {
    QSet<QString> setUsed;   // 20261109 ZJH 已用的
    for (const CpkItem& it : cpkItemsOf(sol)) setUsed.insert(it.strId);   // 20261109 ZJH 统计项的 id
    const CpkSpecMap map = cpkSpecsOf(sol);                               // 20261109 ZJH 规格表
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) setUsed.insert(it.key());   // 20261109 ZJH 规格表的键（删过的统计项留下的也避开）
    // 20261109 ZJH 不用「最大号 + 1」：删掉 c3 再加一条又是 c3，别的配方里给旧 c3 填的规格就会挂到新那一条上；随机串撞上的机会可以忽略，撞了再抽
    while (true) {
        const QString strId = QStringLiteral("c") + QUuid::createUuid().toString(QUuid::Id128).left(8);   // 20261109 ZJH c + 8 位十六进制
        if (!setUsed.contains(strId)) return strId;   // 20261109 ZJH 没撞：交回
    }
}

// 20261109 ZJH 方案 JSON 去掉两个 CPK 键（比结构时不算）
void cpkStripForStructure(QJsonObject* pSolutionJson) {
    if (!pSolutionJson) return;                                    // 20261109 ZJH 没给：不做
    pSolutionJson->remove(QLatin1String(kCpkSpecsKey));            // 20261109 ZJH 顶层规格表（Solution::extra 摊在顶层）
    QJsonArray arrSt = pSolutionJson->value(QStringLiteral("stations")).toArray();   // 20261109 ZJH 工位段
    for (int i = 0; i < arrSt.size(); ++i) {                       // 20261109 ZJH 逐个工位
        QJsonObject oSt = arrSt.at(i).toObject();                  // 20261109 ZJH 这个工位
        if (!oSt.contains(QLatin1String(kCpkItemsKey))) continue;  // 20261109 ZJH 没有统计项：不动
        oSt.remove(QLatin1String(kCpkItemsKey));                   // 20261109 ZJH 去掉（StationDef::extra 摊在工位对象里）
        arrSt[i] = oSt;                                            // 20261109 ZJH 写回
    }
    if (pSolutionJson->contains(QStringLiteral("stations"))) pSolutionJson->insert(QStringLiteral("stations"), arrSt);   // 20261109 ZJH 原来有工位段才放回
}

// 20261109 ZJH 这一步改过的 CPK 键套到此刻的方案上
void applyCpkStep(Solution& cur, const Solution& from, const Solution& to) {
    const QJsonValue vFrom = from.extra.value(QLatin1String(kCpkSpecsKey));   // 20261109 ZJH 这一步之前的规格表
    const QJsonValue vTo = to.extra.value(QLatin1String(kCpkSpecsKey));       // 20261109 ZJH 这一步之后的规格表
    if (vFrom != vTo) {   // 20261109 ZJH 这一步改过规格
        if (vTo.isUndefined()) cur.extra.remove(QLatin1String(kCpkSpecsKey));   // 20261109 ZJH 之后没有：删
        else cur.extra.insert(QLatin1String(kCpkSpecsKey), vTo);                // 20261109 ZJH 之后有：换成那份
    }
    for (const StationDef& stTo : to.stations) {   // 20261109 ZJH 逐个工位（按名字认）
        const StationDef* pFrom = from.station(stTo.strName);   // 20261109 ZJH 这一步之前的同名工位
        StationDef* pCur = cur.station(stTo.strName);           // 20261109 ZJH 此刻的同名工位
        if (!pFrom || !pCur) continue;                          // 20261109 ZJH 之前没有 / 此刻没有：没东西可换
        const QJsonValue vItemsFrom = pFrom->extra.value(QLatin1String(kCpkItemsKey));   // 20261109 ZJH 之前的统计项
        const QJsonValue vItemsTo = stTo.extra.value(QLatin1String(kCpkItemsKey));       // 20261109 ZJH 之后的统计项
        if (vItemsFrom == vItemsTo) continue;                   // 20261109 ZJH 这一步没碰这个工位的统计项
        if (vItemsTo.isUndefined()) pCur->extra.remove(QLatin1String(kCpkItemsKey));   // 20261109 ZJH 之后没有：删
        else pCur->extra.insert(QLatin1String(kCpkItemsKey), vItemsTo);                // 20261109 ZJH 之后有：换成那份
        cur.notifyCpkItemsChanged(stTo.strName);                // 20261109 ZJH P2：通知（撤 / 重做加删工具字段，运行器的选中组跟着换）
    }
}

// 20261109 ZJH P3：一步撤销是不是只差 CPK 两键（见头文件）
bool cpkOnlyStep(const QByteArray& baBefore, const QByteArray& baAfter) {
    if (baBefore == baAfter) return false;                // 20261109 ZJH 没改：不是「只改了 CPK」
    const QJsonDocument docBefore = QJsonDocument::fromJson(baBefore);   // 20261109 ZJH 改前
    const QJsonDocument docAfter = QJsonDocument::fromJson(baAfter);     // 20261109 ZJH 改后
    if (!docBefore.isObject() || !docAfter.isObject()) return false;    // 20261109 ZJH 读不出：不放行
    QJsonObject oBefore = docBefore.object();             // 20261109 ZJH 改前的方案对象
    QJsonObject oAfter = docAfter.object();               // 20261109 ZJH 改后的方案对象
    if (oBefore == oAfter) return false;                  // 20261109 ZJH 内容一样（字节不同）：同上
    cpkStripForStructure(&oBefore);                       // 20261109 ZJH 去掉 CPK 两键
    cpkStripForStructure(&oAfter);                        // 20261109 ZJH 同上
    return oBefore == oAfter;                             // 20261109 ZJH 去掉之后一样 = 只改了 CPK
}

}   // namespace quartz::vision
