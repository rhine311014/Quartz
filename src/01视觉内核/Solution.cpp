#include "Solution.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：setParam / replaceFlow 记审计（谁把什么从 A 改成 B）
#include "AtomicFile.h"   // 20261021 ZJH HC13-P1：方案原子写与备份
#include "Logger.h"       // 20261021 ZJH HC13-P1：退回备份时记日志
#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本比本程序新就拒绝
#include "FlowDiff.h"     // 20260927 ZJH ④：replaceFlow 审计写逐项差异
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6：穴位改动的审计摘要
#include "NodeRefs.h"          // 20261024 ZJH P2-a5：连线键（只改连线不撤「尚未设定」）
#include "Paths.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T2：setNodeExposes 的读写、核对与清单
#include "StationFrameSource.h"   // 20260929 ZJH M9 C4：绑定校验要知道工位的图像来源（文件来源不开相机）
#include "TriggerStationTool.h"   // 20261011 ZJH Q2d：触发工位的类型名（方案检查）
#include "FlowGroups.h"           // 20261011 ZJH Q2d：版面同步连群组一起抄
#include <functional>             // 20261011 ZJH Q2d：查环的递归
#include <QMap>                   // 20260929 ZJH M9 C4：绑定校验按相机分组
#include <QSet>                   // 20260929 ZJH M9 C4：绑定相机查重
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <algorithm>          // 20261007 ZJH P2-5a 评审 M5：std::sort / std::max（品种模板审计摘要）

namespace quartz::vision {

// 20260930 ZJH 见头文件
QString auditValueText(const QVariant& value) {
    const int nType = value.typeId();   // 按实际装的类型分：只有复合值要换写法
    // 20261031 ZJH 表、列表、哈希这类复合值：转紧凑 JSON
    if (nType == QMetaType::QVariantMap || nType == QMetaType::QVariantList || nType == QMetaType::QVariantHash) {
        // QJsonDocument 的对象按键名排序输出——改前改后两栏逐字可比；紧凑格式，一行审计不被换行拆开
        return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
    }
    return value.toString();   // 标量（数、文本、布尔）照原样
}

namespace {

constexpr int kProductsAuditMaxItems = 6;    // 20261007 ZJH P2-5a 评审 M5：一条审计最多列几处差异（其余报「等共 N 处」）
constexpr int kProductsAuditMaxValue = 48;   // 20261007 ZJH 一个值最多显示几个字（超出截断加省略号）

// 20261007 ZJH 一个 JSON 值的审计文字（紧凑、截断）
QString productsValueText(const QJsonValue& v) {
    QString s;                                                                           // 20261007 ZJH 输出
    if (v.isUndefined() || v.isNull()) s = QStringLiteral("（无）");                       // 20261007 ZJH 没有这一项 i18n: skip
    else if (v.isString()) s = v.toString();                                             // 20261007 ZJH 文本照原样
    else if (v.isObject()) s = QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));   // 20261007 ZJH 对象：紧凑 JSON
    else if (v.isArray()) s = QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));     // 20261007 ZJH 数组：紧凑 JSON
    else s = v.toVariant().toString();                                                   // 20261007 ZJH 数 / 布尔
    if (s.size() > kProductsAuditMaxValue) s = s.left(kProductsAuditMaxValue) + QStringLiteral("…");   // 20261007 ZJH 截断（一行审计不被长文本撑爆）
    return s;                                                                            // 20261007 ZJH 交回
}

// 20261007 ZJH 文本里装的 JSON 对象（精定位 fine 是 JSON 文本）；不是对象交回空对象、*pbOk 假
QJsonObject jsonObjectOfText(const QString& strText, bool* pbOk) {
    const QJsonDocument doc = QJsonDocument::fromJson(strText.trimmed().toUtf8());      // 20261007 ZJH 解析
    *pbOk = strText.trimmed().isEmpty() || doc.isObject();                               // 20261007 ZJH 空文本也算（= 空对象）
    return doc.isObject() ? doc.object() : QJsonObject();                                // 20261007 ZJH 交回
}

// 20261007 ZJH 两个 JSON 值逐叶比，差异记进 pOut（「路径 旧→新」）。对象按键并集、数组按下标并集；叶子按值比（805 与 805.0 同）
void diffJsonLeaves(const QString& strPath, const QJsonValue& a, const QJsonValue& b, QStringList* pOut) {
    if (a.isObject() && b.isObject()) {   // 20261007 ZJH 对象：逐键
        const QJsonObject oa = a.toObject(), ob = b.toObject();                          // 20261007 ZJH 两边
        QStringList lstKeys = oa.keys();                                                 // 20261007 ZJH 键并集
        for (const QString& k : ob.keys()) if (!lstKeys.contains(k)) lstKeys << k;       // 20261007 ZJH 补上新键
        lstKeys.sort();                                                                  // 20261007 ZJH 固定顺序（同一份输入恒得同一条审计）
        for (const QString& k : lstKeys) diffJsonLeaves(strPath.isEmpty() ? k : strPath + QLatin1Char('.') + k, oa.value(k), ob.value(k), pOut);   // 20261007 ZJH 往下
        return;                                                                          // 20261007 ZJH 完
    }
    if (a.isArray() && b.isArray()) {   // 20261007 ZJH 数组：逐项
        const QJsonArray aa = a.toArray(), ab = b.toArray();                             // 20261007 ZJH 两边
        const qsizetype n = std::max(aa.size(), ab.size());                              // 20261007 ZJH 项数并集
        for (qsizetype i = 0; i < n; ++i) {                                              // 20261007 ZJH 逐项
            const QJsonValue va = i < aa.size() ? aa.at(i) : QJsonValue(QJsonValue::Undefined);   // 20261007 ZJH 左
            const QJsonValue vb = i < ab.size() ? ab.at(i) : QJsonValue(QJsonValue::Undefined);   // 20261007 ZJH 右
            diffJsonLeaves(QStringLiteral("%1[%2]").arg(strPath).arg(i), va, vb, pOut);  // 20261007 ZJH 往下
        }
        return;                                                                          // 20261007 ZJH 完
    }
    const bool bSame = (a.isDouble() && b.isDouble()) ? a.toDouble() == b.toDouble() : a == b;   // 20261007 ZJH 叶子：数按值
    if (!bSame) pOut->push_back(QStringLiteral("%1 %2→%3").arg(strPath, productsValueText(a), productsValueText(b)));   // 20261007 ZJH 记一处
}

// 20261007 ZJH 一份模板（品种的模板 0 / 某个候补）前后逐键比：精定位 fine 是 JSON 文本，按里面的路径比（fine.lines[0].caliperNum）
void diffTemplate(const QString& strWhere, const QJsonObject& a, const QJsonObject& b, QStringList* pOut) {
    QStringList lstKeys = a.keys();                                                      // 20261007 ZJH 键并集
    for (const QString& k : b.keys()) if (!lstKeys.contains(k)) lstKeys << k;            // 20261007 ZJH 补上新键
    lstKeys.sort();                                                                      // 20261007 ZJH 固定顺序
    QStringList lstDiff;                                                                 // 20261007 ZJH 这一份的差异
    for (const QString& k : lstKeys) {                                                   // 20261007 ZJH 逐键
        if (k == QLatin1String("candidates")) continue;                                  // 20261007 ZJH 候补由调用方逐个比
        const QJsonValue va = a.value(k), vb = b.value(k);                               // 20261007 ZJH 两边
        if (k == QLatin1String("fine") && (va.isString() || vb.isString())) {            // 20261007 ZJH 精定位文本：按里面的路径比
            bool bOkA = false, bOkB = false;                                             // 20261007 ZJH 两边能不能解析
            const QJsonObject fa = jsonObjectOfText(va.toString(), &bOkA);               // 20261007 ZJH 左
            const QJsonObject fb = jsonObjectOfText(vb.toString(), &bOkB);               // 20261007 ZJH 右
            if (bOkA && bOkB) { diffJsonLeaves(k, fa, fb, &lstDiff); continue; }         // 20261007 ZJH 都能解析：逐叶
        }
        diffJsonLeaves(k, va, vb, &lstDiff);                                             // 20261007 ZJH 普通键（训练框是对象：逐角）
    }
    for (const QString& s : lstDiff) pOut->push_back(strWhere + QStringLiteral("：") + s);   // 20261007 ZJH 带上是哪一份 i18n: skip
}

}  // namespace

// 20261031 ZJH 品种模板改动的审计摘要：改前说规模，改后逐处列差异
ProductsChange productsChangeSummary(const QString& strOldJson, const QString& strNewJson) {
    ProductsChange out;                                                                  // 20261007 ZJH 输出
    bool bOkOld = false, bOkNew = false;                                                 // 20261007 ZJH 两边能不能解析
    const QJsonObject oOld = jsonObjectOfText(strOldJson, &bOkOld);                      // 20261007 ZJH 改前
    const QJsonObject oNew = jsonObjectOfText(strNewJson, &bOkNew);                      // 20261007 ZJH 改后
    out.strFrom = QStringLiteral("%1 个品种的模板").arg(oOld.size());                    // 20261007 ZJH 改前一栏只说规模 i18n: skip
    if (!bOkOld || !bOkNew) {   // 20261007 ZJH 有一边不是 JSON 对象：只说字数（不把整段原文塞进审计）
        out.strTo = QStringLiteral("品种模板文本（%1 字，不是 JSON 对象）").arg(strNewJson.size());   // 20261007 ZJH 说清楚 i18n: skip
        return out;                                                                      // 20261007 ZJH 交回
    }
    QList<int> lstProducts;                                                              // 20261007 ZJH 品种下标并集
    for (const QJsonObject* p : {&oOld, &oNew}) {                                        // 20261007 ZJH 两边
        for (const QString& k : p->keys()) {                                             // 20261007 ZJH 逐个键
            bool bNum = false;                                                           // 20261007 ZJH 是不是下标
            const int n = k.toInt(&bNum);                                                // 20261007 ZJH 下标
            if (bNum && !lstProducts.contains(n)) lstProducts << n;                      // 20261007 ZJH 收下
        }
    }
    std::sort(lstProducts.begin(), lstProducts.end());                                   // 20261007 ZJH 按下标
    QStringList lstItems;                                                                // 20261007 ZJH 差异条目
    for (int n : lstProducts) {                                                          // 20261007 ZJH 逐个品种
        const QString strKey = QString::number(n);                                       // 20261007 ZJH 键
        const bool bInOld = oOld.contains(strKey), bInNew = oNew.contains(strKey);       // 20261007 ZJH 两边在不在
        if (!bInOld) { lstItems << QStringLiteral("新建品种 %1 的模板").arg(n + 1); continue; }   // 20261007 ZJH 新建 i18n: skip
        if (!bInNew) { lstItems << QStringLiteral("删除品种 %1 的模板").arg(n + 1); continue; }   // 20261007 ZJH 删除 i18n: skip
        const QJsonObject a = oOld.value(strKey).toObject(), b = oNew.value(strKey).toObject();   // 20261007 ZJH 两边的模板集
        diffTemplate(QStringLiteral("品种 %1·模板 0").arg(n + 1), a, b, &lstItems);      // 20261007 ZJH 模板 0 i18n: skip
        const QJsonArray ca = a.value(QStringLiteral("candidates")).toArray();           // 20261007 ZJH 改前的候补
        const QJsonArray cb = b.value(QStringLiteral("candidates")).toArray();           // 20261007 ZJH 改后的候补
        for (qsizetype i = 0; i < std::max(ca.size(), cb.size()); ++i) {                 // 20261007 ZJH 逐个候补
            const bool bA = i < ca.size() && ca.at(i).isObject();                        // 20261007 ZJH 改前配置了
            const bool bB = i < cb.size() && cb.at(i).isObject();                        // 20261007 ZJH 改后配置了
            const QString strWhere = QStringLiteral("品种 %1·候补 %2").arg(n + 1).arg(i + 1);   // 20261007 ZJH 哪一份 i18n: skip
            if (!bA && !bB) continue;                                                    // 20261007 ZJH 两边都空
            if (!bA) { lstItems << strWhere + QStringLiteral("：新建"); continue; }      // 20261007 ZJH 新建候补 i18n: skip
            if (!bB) { lstItems << strWhere + QStringLiteral("：清掉"); continue; }      // 20261007 ZJH 清掉候补 i18n: skip
            diffTemplate(strWhere, ca.at(i).toObject(), cb.at(i).toObject(), &lstItems);  // 20261007 ZJH 逐键
        }
    }
    if (lstItems.isEmpty()) {   // 20261007 ZJH 文本变了、内容没变（键序 / 数的写法）
        out.strTo = QStringLiteral("内容没变（只是写法不同）");                          // 20261007 ZJH 说清楚 i18n: skip
        return out;                                                                      // 20261007 ZJH 交回
    }
    const qsizetype nTotal = lstItems.size();                                            // 20261007 ZJH 总处数
    if (nTotal > kProductsAuditMaxItems) {   // 20261007 ZJH 太多：列前几处、报总数（长度有上界）
        lstItems = lstItems.mid(0, kProductsAuditMaxItems);                              // 20261007 ZJH 前几处
        lstItems << QStringLiteral("等共 %1 处").arg(nTotal);                             // 20261007 ZJH 总数 i18n: skip
    }
    out.strTo = lstItems.join(QStringLiteral("；"));                                     // 20261007 ZJH 一行 i18n: skip
    return out;                                                                          // 20261007 ZJH 交回
}

namespace {
// 20261031 ZJH 认识的顶层键，其余原样进 extra
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("stations"), QStringLiteral("cameras"), QStringLiteral("comm"), QStringLiteral("link"), QStringLiteral("assets"),
                           QStringLiteral("io"),    // 20260929 ZJH M9 C6b
                           QStringLiteral("align"),   // 20261005 ZJH BV 对位 P1-3：对位结构配置段
                           QStringLiteral("acquisition"),   // 20261014 ZJH Q10c-T1：采集序列段
                           QStringLiteral("motion")};   // 20261014 ZJH Q11b-T2：运动设备段
}

// 20261031 ZJH 从 JSON 读方案：已知段逐个取，未知键进 extra，读完清脏
bool Solution::fromJson(const QJsonObject& o, QString* pErr) {
    // 20260927 ZJH ②-V1：更新版本的程序存的文件不打开——不认识的新语义会被塞进 extra 静默丢掉照跑（见 FileFormat.h）
    if (formatTooNew(o, QCoreApplication::translate("Solution", "方案 / 流程文件"), pErr)) return false;
    nVersion = o.value(QStringLiteral("version")).toInt(1);  // 20261031 ZJH 读进来时的格式版本，没写按 1
    strName = o.value(QStringLiteral("name")).toString();    // 20261031 ZJH 方案名
    stations.clear();  // 20261031 ZJH 先清空工位表
    const QJsonArray arr = o.value(QStringLiteral("stations")).toArray();  // 20261031 ZJH 工位段
    for (int i = 0; i < arr.size(); ++i) {                   // 20261031 ZJH 逐个工位
        StationDef def;  // 20261031 ZJH 这个工位
        QString strErr;  // 20261031 ZJH 读不成的原因
        // 20261031 ZJH 工位读不成：带上下标与原因拒绝
        if (!def.fromJson(arr.at(i).toObject(), &strErr)) { if (pErr) *pErr = QStringLiteral("stations[%1]: %2").arg(i).arg(strErr); return false; }
        for (const StationDef& other : stations) {  // 20261031 ZJH 与已收的工位比名字
            // 20261031 ZJH 工位重名：拒
            if (other.strName == def.strName) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位名重复：%1").arg(def.strName); return false; }
        }
        stations.push_back(def);                    // 20261031 ZJH 收下这个工位
    }
    cameras = o.value(QStringLiteral("cameras")).toObject();  // 20261031 ZJH 相机段原样取
    comm = o.value(QStringLiteral("comm")).toObject();        // 20261031 ZJH 通信段原样取
    link = o.value(QStringLiteral("link")).toObject();        // 20261031 ZJH 主从链路段原样取
    io = o.value(QStringLiteral("io")).toObject();   // 20260929 ZJH M9 C6b
    align = o.value(QStringLiteral("align")).toObject();   // 20261005 ZJH BV 对位 P1-3：原样取，解释交给 AlignConfig::fromJson
    acquisition = o.value(QStringLiteral("acquisition")).toObject();   // 20261014 ZJH Q10c-T1：原样取，解释交给 AcqSequence
    motion = o.value(QStringLiteral("motion")).toObject();   // 20261014 ZJH Q11b-T2：原样取，解释交给装配器
    assets = o.value(QStringLiteral("assets")).toObject();   // 20261031 ZJH 资产段原样取
    extra = QJsonObject();  // 20261031 ZJH 未知键表先清空
    // 20261031 ZJH 不认识的顶层键原样存进 extra
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());
    m_bDirty = false;       // 20261031 ZJH 刚读进来：没有未存的改动
    return true;            // 20261031 ZJH 读成
}

// 20261031 ZJH 写成 JSON：未知键垫底，再写已知段，link 等几段空着时不写
QJsonObject Solution::toJson() const {
    QJsonObject o = extra;  // 20261031 ZJH 先铺未知键，已知键随后覆盖
    // 20260927 ZJH ②-V1：写出的就是本程序的格式。
    // 20261011 ZJH Q2d：版本号写**内容要的最低版本**（全部工位取最大）——没有默认支写 1，旧程序照旧能开；有默认支写 2，旧程序拒开
    int nWriteVersion = std::max(1, nMinWriteVersion);   // 要写的格式版本（20261024 ZJH P2-a5：流程文件至少 3）
    // 20261031 ZJH 全部工位取内容要的最高版本
    for (const StationDef& def : stations) nWriteVersion = std::max(nWriteVersion, requiredFormatVersion(def.flow));
    o.insert(QStringLiteral("version"), nWriteVersion);  // 20261031 ZJH 格式版本
    o.insert(QStringLiteral("name"), strName);           // 20261031 ZJH 方案名
    QJsonArray arr;  // 20261031 ZJH 工位段
    for (const StationDef& def : stations) arr.push_back(def.toJson());  // 20261031 ZJH 逐个工位写出
    o.insert(QStringLiteral("stations"), arr);           // 20261031 ZJH 工位段挂到顶层
    o.insert(QStringLiteral("cameras"), cameras);        // 20261031 ZJH 相机段
    o.insert(QStringLiteral("comm"), comm);              // 20261031 ZJH 通信段
    // 20260914 ZJH HC7：link 段**只在非空时写出**，与上面几个无条件写的不一样。
    // 无条件写的话，每一个既有方案文件下次保存都会凭空多出一个 "link": {}——
    // 出货方案的 diff 里多一行没有任何含义的噪声，而单机方案本来就不该有这个段
    if (!link.isEmpty()) o.insert(QStringLiteral("link"), link);
    if (!io.isEmpty()) o.insert(QStringLiteral("io"), io);   // 20260929 ZJH M9 C6b：同 link，空段不写
    if (!align.isEmpty()) o.insert(QStringLiteral("align"), align);   // 20261005 ZJH BV 对位 P1-3：同 link，空段不写（老方案存盘逐字不变）
    if (!acquisition.isEmpty()) o.insert(QStringLiteral("acquisition"), acquisition);   // 20261014 ZJH Q10c-T1：同 link，空段不写
    if (!motion.isEmpty()) o.insert(QStringLiteral("motion"), motion);   // 20261014 ZJH Q11b-T2：同 link，空段不写（老方案存盘逐字不变）
    o.insert(QStringLiteral("assets"), assets);                       // 20261031 ZJH 资产段
    return o;  // 20261031 ZJH 交回整份 JSON
}

// 20261031 ZJH 从文件读方案：打不开、JSON 坏、结构错都返回假并给原因
bool Solution::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);  // 20261031 ZJH 方案文件
    // 20261031 ZJH 打不开：说清路径与原因
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "打不开方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    QJsonParseError parseErr;  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);  // 20261031 ZJH 整份读进来解析
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {        // 20261031 ZJH JSON 坏或顶层不是对象
        // 20261031 ZJH 说清错误与偏移
        if (pErr) *pErr = QCoreApplication::translate("Solution", "方案 JSON 无效：%1 @%2").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;  // 20261031 ZJH 读不成
    }
    return fromJson(doc.object(), pErr);  // 20261031 ZJH 按 JSON 读方案
}

// 20261031 ZJH 原子写方案文件，替换前留一份备份，成功才清脏
bool Solution::save(const QString& strPath, QString* pErr) {
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：盘上是更新版本存的，不盖（所有写方案 / 流程的出口一次守住）
    // 20261031 ZJH 父目录不在就建
    if (!foundation::Paths::ensureDir(QFileInfo(strPath).absolutePath(), pErr)) return false;
    // 20261031 ZJH 缩进写出的字节
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    // 20260903 ZJH 终审 M12：write() 只是把字节交给写缓冲，磁盘满、网络盘断开、U 盘拔掉这类错误往往要到 flush/close 才现形——
    // 用户以为存上了、文件其实半截，脏标记一清关窗时连「要不要保存」都不会再问。
    // 20261021 ZJH HC13-P1（设计 R1-1 / R1-2）：原来 QFile + Truncate 直接覆盖，写到一半断电目标就是半截（流程文件被所有配方共用，坏一份全挂）。
    // 改成原子写：先写同目录临时文件、commit（刷盘 + 原子替换）才动目标，任何一步失败目标一字不动；替换前把上一版留成 .bak（读坏了退它）。
    // commit 的返回值同时兜住了原来 flush / close 之后查 error 的那两种失败
    // 20261021 ZJH 评审 A-I4：目标现在的内容解析不了（从 bak 恢复后的修复性存盘）就不刷新 bak
    if (!foundation::writeFileAtomic(strPath, bytes, /*bKeepBak*/true, pErr, &foundation::looksLikeJsonObject)) {
        return false;   // 20260903 ZJH 失败不清脏标记：内存里的改动还没安全落盘，方案就还是脏的
    }
    m_bDirty = false;   // 20261021 ZJH 整份落盘了才清脏
    return true;        // 20261021 ZJH 存好了
}

// 20261031 ZJH 读方案，主文件内容坏了时退回备份（打不开、格式太新不退）
bool Solution::loadWithBackup(const QString& strPath, bool* pbUsedBak, QString* pErr) {
    if (pbUsedBak) *pbUsedBak = false;   // 20261021 ZJH 缺省：没用备份
    QString strMainErr;                  // 20261021 ZJH 主文件读不了的原因
    if (load(strPath, &strMainErr)) return true;   // 20261021 ZJH 主文件好好的：照旧
    // 20261021 ZJH 评审 A-I3：只有「内容坏了」（JSON 解析不了、结构不认）才退 bak。不存在 / 打不开（被占用、权限）不是损坏——
    // 退了就是悄悄跑上一次存的旧参数（同开机「悄悄换一份就是跑错配方」那条原则），照原样报错
    QFile fMain(strPath);   // 20261021 ZJH 再读一次判「是不是内容坏」与格式版本
    if (!fMain.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开：不是内容坏
        if (pErr) *pErr = strMainErr;   // 20261021 ZJH 不存在 / 打不开：主文件的原因
        return false;                   // 20261031 ZJH 不退备份
    }
    {
        const QJsonDocument docMain = QJsonDocument::fromJson(fMain.readAll());   // 20261021 ZJH JSON 坏时为空文档
        // 20261021 ZJH 格式太新不退 bak（设计 R1-3）：主文件没坏，是用旧程序开新版本存的文件——退回旧备份会静默丢掉新内容
        if (docMain.isObject() && formatTooNew(docMain.object(), QString(), nullptr)) {
            if (pErr) *pErr = strMainErr;   // 20261021 ZJH 「更新版本的程序存的」那句原因
            return false;                   // 20261031 ZJH 不退备份
        }
    }
    const QString strBak = foundation::backupPathOf(strPath);   // 20261021 ZJH 备份路径
    // 20261021 ZJH 没有备份：只能报主文件的原因（新装的现场、从没存过盘）
    if (!QFileInfo::exists(strBak)) {
        if (pErr) *pErr = strMainErr;  // 20261031 ZJH 报主文件的原因
        return false;                  // 20261031 ZJH 读不成
    }
    QString strBakErr;   // 20261021 ZJH 备份读不了的原因（只进日志：给人看的是主文件坏的原因）
    if (!load(strBak, &strBakErr)) {    // 20261031 ZJH 备份也读不了
        QZ_LOGE("Solution", QStringLiteral("方案 %1 读不了（%2），备份也读不了（%3）").arg(strPath, strMainErr, strBakErr));   // 20261021 ZJH 两份都坏：日志点名两个原因
        if (pErr) *pErr = strMainErr;   // 20261021 ZJH 调用方报主文件的原因
        return false;                   // 20261031 ZJH 读不成
    }
    m_bDirty = true;                     // 20261021 ZJH 置脏：下次存盘把主文件修好（load 清过脏，这里再置上）
    if (pbUsedBak) *pbUsedBak = true;    // 20261021 ZJH 告诉调用方用了备份（报警、审计）
    if (pErr) *pErr = strMainErr;        // 20261021 ZJH 主文件坏的原因（调用方报警用）
    QZ_LOGW("Solution", QStringLiteral("方案 %1 读不了（%2），已从备份 %3 载入").arg(strPath, strMainErr, strBak));   // 20261021 ZJH 现场追查
    return true;   // 20261021 ZJH 用备份载入了
}

// 20261031 ZJH 按名字找工位，找不到为空
StationDef* Solution::station(const QString& strStation) {
    for (StationDef& d : stations) if (d.strName == strStation) return &d;  // 20261031 ZJH 逐个工位比名字
    return nullptr;  // 20261031 ZJH 没有这个工位
}

// 20261031 ZJH 只读版本
const StationDef* Solution::station(const QString& strStation) const {
    for (const StationDef& d : stations) if (d.strName == strStation) return &d;  // 20261031 ZJH 逐个工位比名字
    return nullptr;  // 20261031 ZJH 没有这个工位
}

namespace {
// 20261011 ZJH Q2d：触发工位的方案检查（定义在 Solution::stationTriggerProblem 旁边）——改流程 / 改目标的预演在前面先用到
QString stationTriggerProblemOf(const QVector<StationDef>& stations);
QString newStationTriggerProblem(const QVector<StationDef>& before, const QVector<StationDef>& after);  // 20261031 ZJH 改动带进来的新触发问题（定义在后面）
}   // namespace

// 20261031 ZJH 改一个节点参数：校验修正、预演触发工位、写入、置脏、撤标记、审计、回调
bool Solution::setParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value,
                        const ToolRegistry& registry, QString* pErr, QStringList* pCorrections) {
    StationDef* pStation = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pStation) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    FlowNode* pNode = pStation->flow.node(strNode);  // 20261031 ZJH 节点
    // 20261031 ZJH 节点不存在：拒
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位 %1 没有节点 %2").arg(strStation, strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这个类型的参数规格
    if (vecSpecs.isEmpty()) {                        // 20261031 ZJH 没有规格：插件没加载，或本来就没有参数
        // 20260903 ZJH 终审 M12：「插件没加载」与「这个算子本来就没有参数」是两种完全不同的处境——前者要去插件面板
        // 看指纹为什么不符，后者是用户点错了节点。合成一句「未登记或没有参数」等于把排查方向留给读的人猜
        if (pErr) *pErr = registry.has(pNode->strType) ? QCoreApplication::translate("Solution", "类型 %1 没有任何参数").arg(pNode->strType)
                                                       : QCoreApplication::translate("Solution", "类型 %1 未登记：算子插件没加载（看插件面板的跳过原因）").arg(pNode->strType);
        return false;  // 20261031 ZJH 拒
    }
    bool bKnown = false;  // 20261031 ZJH 这个键在不在规格里
    // 20261031 ZJH 在规格里找这个键
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnown = true; break; }
    // 20261031 ZJH 不认识的键：拒
    if (!bKnown) { if (pErr) *pErr = QCoreApplication::translate("Solution", "节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    // 20261010 ZJH Q1 评审 C2：锁定的参数是流程结构的一部分（如装配主干门的条件、拍照工步的用途），拒改、方案不动
    if (pNode->paramLocked(strKey)) {
        // 20261031 ZJH 说明这个键锁定
        if (pErr) *pErr = QCoreApplication::translate("Solution", "节点 %1 的参数 %2 锁定：它是流程结构的一部分，不能改").arg(strNode, strKey);
        return false;  // 20261031 ZJH 拒
    }
    const QVariant varOld = pNode->params.value(strKey);   // 20260915 ZJH 审计要"从 A"，改之前先记下
    abi::ParamSet params = pNode->params;                  // 20261031 ZJH 在副本上改
    params.set(strKey, value);  // 20261031 ZJH 换上新值
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 20260903 ZJH 拒绝时方案不变（validate 保证 io 不动）
    if (!triggerParamsAcceptable(strStation, strNode, params, pErr)) return false;     // 20261011 ZJH Q2d：触发工位改目标——预演
    pNode->params = params;     // 20261031 ZJH 落地
    m_bDirty = true;            // 20261031 ZJH 置脏
    // 20260925 ZJH A3c：**用户动过这个节点的参数 = 确认过它在本配方里的设定**，撤掉「本配方尚未设定」标记。
    // 标记是换型合成时打的（流程后来加的节点、旧配方里没有它 → 按缺省补齐）。只有这里撤：
    // 存盘时 extractRecipe 会跳过仍带标记的节点，缺省值不会被当成"这份配方的设定"写回去
    // 20261024 ZJH P2-a5（评审重要 2）：**连线除外**——连线归方案、所有配方共用，接一条线不等于审过这份配方里这个节点的参数值；
    // 撤了标记，下次存盘就把一整套没人看过的缺省值当成这份配方的设定写进去（连线照样随流程文件存下）
    // 20261024 ZJH 评审第二轮重要 2：接了线 = 流程里这份连线有人定过，撤「重置出来的缺省」标记
    if (!connectionKeysFor(pNode->strType).contains(strKey)) pNode->extra.remove(QStringLiteral("recipeUnset"));
    else pNode->extra.remove(QLatin1String(kConnResetKey));  // 20261031 ZJH 只改了连线：撤「重置出来的缺省」标记
    // 20260915 ZJH M8-T1：审计——谁在何时把哪个参数从 A 改成 B（用户名由 Audit 上下文补）。记的是修正后的值
    // 20260928 ZJH ⑤b P6（R11）：穴位是一整段 JSON，照原样记看不懂——记摘要「6 个穴」→「5 个穴（删 3 号）」
    if (strKey == QLatin1String("cavities")) {
        const CavityChange chg = cavityChangeSummary(varOld.toString(), params.value(strKey).toString());  // 20261031 ZJH 穴位改动的摘要
        // 20261031 ZJH 审计：穴位摘要
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), chg.strFrom, chg.strTo);
    } else if (strKey == QLatin1String("products")) {  // 20261031 ZJH 品种模板
        // 20261007 ZJH P2-5a 评审 M5：BV 粗定位的品种模板是一整段 JSON（几十个品种 × 五个模板），原样前后各记一次审计又长又看不出改了什么——
        // 同穴位的做法记摘要：「品种 2·候补 1：modelRoi.r1 50→52；fine.lines[0].caliperNum 20→30」（最多列几处，其余报总数）
        const ProductsChange chg = productsChangeSummary(varOld.toString(), params.value(strKey).toString());
        // 20261031 ZJH 审计：品种模板摘要
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), chg.strFrom, chg.strTo);
    } else {  // 20261031 ZJH 其余参数：前后的值文本
        // 20260930 ZJH 值文本改走 auditValueText：ROI 这类 QVariantMap 原先 toString 得空串，框挪到哪审计里看不出来
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), auditValueText(varOld), auditValueText(params.value(strKey)));
    }
    if (m_paramChanged) m_paramChanged(strStation, strNode, strKey, params.value(strKey));   // 回调拿到的是修正后的值
    return true;  // 20261031 ZJH 改成
}

// 20261031 ZJH 一次写一个节点的多个键：整批校验，一个不过一个字不写
bool Solution::setParams(const QString& strStation, const QString& strNode, const QVariantMap& values, const ToolRegistry& registry, QString* pErr,
                         const QString& strAuditFrom, const QString& strAuditTo) {
    if (values.isEmpty()) return true;                                                   // 20261007 ZJH 没有要写的：什么都不做
    StationDef* pStation = station(strStation);                                          // 20261007 ZJH 工位
    if (!pStation) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }   // 20261007 ZJH 不在：拒
    FlowNode* pNode = pStation->flow.node(strNode);                                      // 20261007 ZJH 节点
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位 %1 没有节点 %2").arg(strStation, strNode); return false; }   // 20261007 ZJH 不在：拒
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);         // 20261007 ZJH 规格
    // 20261007 ZJH 每个键都得是规格里的（同 setParam 的口径，一个不认识就整批不写）
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        bool bKnown = false;                                                             // 20261007 ZJH 认不认识
        for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == it.key()) { bKnown = true; break; }   // 20261007 ZJH 查规格
        if (!bKnown) { if (pErr) *pErr = QCoreApplication::translate("Solution", "节点 %1 没有参数 %2").arg(strNode, it.key()); return false; }   // 20261007 ZJH 拒
        // 20261010 ZJH Q1 评审 C2：同 setParam——有一个锁定的键整批不写
        if (pNode->paramLocked(it.key())) {
            // 20261031 ZJH 说明这个键锁定
            if (pErr) *pErr = QCoreApplication::translate("Solution", "节点 %1 的参数 %2 锁定：它是流程结构的一部分，不能改").arg(strNode, it.key());
            return false;  // 20261031 ZJH 整批拒
        }
    }
    QVariantMap mapOld;                                                                  // 20261007 ZJH 改前的值（逐键审计用）
    abi::ParamSet params = pNode->params;                                                // 20261007 ZJH 在副本上改
    for (auto it = values.cbegin(); it != values.cend(); ++it) {                         // 20261007 ZJH 逐键放进去
        mapOld.insert(it.key(), params.value(it.key()));                                 // 20261007 ZJH 记旧值
        params.set(it.key(), it.value());                                                // 20261007 ZJH 换新值
    }
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, nullptr)) return false;         // 20261007 ZJH 整批校验：不过方案一个字不动
    if (!triggerParamsAcceptable(strStation, strNode, params, pErr)) return false;       // 20261011 ZJH Q2d：触发工位改目标——预演
    pNode->params = params;                                                              // 20261007 ZJH 落地
    m_bDirty = true;                                                                     // 20261007 ZJH 置脏
    // 20261007 ZJH 同 setParam：动过 = 确认过本配方的设定（20261024 ZJH P2-a5：只改了连线的不算，见 setParam）
    const QStringList lstConn = connectionKeysFor(pNode->strType);                       // 20261024 ZJH 这个节点的连线键
    bool bValueTouched = false;                                                          // 20261024 ZJH 有没有改到连线以外的键
    bool bConnTouched = false;                                                           // 20261024 ZJH 有没有改到连线
    for (auto it = values.cbegin(); it != values.cend(); ++it) {                         // 20261024 ZJH 逐键看
        if (lstConn.contains(it.key())) bConnTouched = true;                             // 20261024 ZJH 改到连线了
        else bValueTouched = true;                                                       // 20261024 ZJH 改到参数值了
    }
    if (bValueTouched) pNode->extra.remove(QStringLiteral("recipeUnset"));               // 20261024 ZJH 改到值才撤
    if (bConnTouched) pNode->extra.remove(QLatin1String(kConnResetKey));                 // 20261024 ZJH 评审第二轮重要 2：接了线撤重置标记
    if (!strAuditTo.isEmpty()) {   // 20261007 ZJH 调用方给了合并说法（如「编辑目标切到 品种 2·候补 1」）：整批一条
        // 20261031 ZJH 整批记一条审计
        foundation::Audit::record(QStringLiteral("参数 %1/%2").arg(strStation, strNode), strAuditFrom, strAuditTo);
    } else {   // 20261007 ZJH 没给：逐键记（与 setParam 同一个写法）
        for (auto it = values.cbegin(); it != values.cend(); ++it) {  // 20261031 ZJH 逐键
            const QString strWhat = QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, it.key());   // 20261007 ZJH 记什么
            if (it.key() == QLatin1String("products")) {   // 20261007 ZJH 品种模板：摘要
                // 20261031 ZJH 品种模板的改动摘要
                const ProductsChange chg = productsChangeSummary(mapOld.value(it.key()).toString(), params.value(it.key()).toString());
                foundation::Audit::record(strWhat, chg.strFrom, chg.strTo);  // 20261031 ZJH 记摘要
            } else {                                       // 20261007 ZJH 其余：值文本
                // 20261031 ZJH 前后的值文本
                foundation::Audit::record(strWhat, auditValueText(mapOld.value(it.key())), auditValueText(params.value(it.key())));
            }
        }
    }
    QVariantMap mapNew;                                                                  // 20261007 ZJH 修正后的值（交给回调）
    for (auto it = values.cbegin(); it != values.cend(); ++it) mapNew.insert(it.key(), params.value(it.key()));   // 20261007 ZJH 逐键取
    if (m_paramsChanged) {                                                               // 20261007 ZJH 有批量回调：一次交出去（工位只入队一份参数）
        m_paramsChanged(strStation, strNode, mapNew);  // 20261031 ZJH 批量热更新
    } else if (m_paramChanged) {                                                         // 20261007 ZJH 只有逐键回调：逐键交（老接法照样工作）
        // 20261031 ZJH 逐键热更新
        for (auto it = mapNew.cbegin(); it != mapNew.cend(); ++it) m_paramChanged(strStation, strNode, it.key(), it.value());
    }
    return true;                                                                         // 20261007 ZJH 成功
}

// 20261031 ZJH 写工位的标定文件路径并置脏
bool Solution::setStationCalibration(const QString& strStation, const QString& strCalibPath, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    pDef->strCalibration = strCalibPath;     // 20261031 ZJH 记下标定文件路径
    m_bDirty = true;   // 关窗自动存要带上它，否则下次开机标定又没了
    return true;       // 20261031 ZJH 写成
}

// 20261031 ZJH 往节点附加键里写一个键，工位或节点不存在就拒
bool Solution::setNodeExtra(const QString& strStation, const QString& strNode, const QString& strKey, const QJsonValue& value, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 20260914 ZJH 按名字在 nodes 里找，不新建：拼错名字不该凭空多出一个节点
    for (FlowNode& node : pDef->flow.nodes) {
        if (node.strName != strNode) continue;  // 20261031 ZJH 不是这个节点
        node.extra.insert(strKey, value);       // 20261031 ZJH 写附加键
        m_bDirty = true;   // 不置脏的话关窗自动存会跳过，用户勾了半天下次开机全没了
        return true;       // 20261031 ZJH 写成
    }
    if (pErr) *pErr = QCoreApplication::translate("Solution", "节点不存在：%1").arg(strNode);  // 20261031 ZJH 节点不存在
    return false;          // 20261031 ZJH 拒
}

// 20261021 ZJH Q17-P1：写节点上工具面板加出来的页签（附加键 wsTabs）；变了才置脏，不审计、不回调
bool Solution::setNodeWsTabs(const QString& strStation, const QString& strNode, const QStringList& lstParams, const QStringList& lstResults, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20261021 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    FlowNode* pNode = pDef->flow.node(strNode);   // 20261021 ZJH 节点：不新建
    // 20261031 ZJH 节点不存在：拒
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("Solution", "节点不存在：%1").arg(strNode); return false; }
    const QJsonValue jsonBefore = pNode->extra.value(QLatin1String(kWsTabsKey));   // 20261021 ZJH 改前
    writeNodeWsTabs(*pNode, lstParams, lstResults);  // 20261031 ZJH 写两组页签（都空就删键）
    if (pNode->extra.value(QLatin1String(kWsTabsKey)) != jsonBefore) m_bDirty = true;   // 20261021 ZJH 变了才置脏（关窗自动存才存它）
    return true;  // 20261031 ZJH 写成
}

// 20261015 ZJH 整份替换某节点的开放标记（节点附加键 expose）：规范化 → 副本预演核对 → 写入 + 置脏 + 审计 + 通知装配器
// 参数: strStation/strNode - 目标工位与节点; vecItems - 改后的全部开放项; pRegistry - 工具登记表（核对类型用，可空）; pErr - 失败原因
// 返回: true = 写成或本来就一样; false = 被拒，方案不动
bool Solution::setNodeExposes(const QString& strStation, const QString& strNode, const QVector<ExposeItem>& vecItems,
                              const ToolRegistry* pRegistry, QString* pErr) {  // 20261015 ZJH 续行：登记表与出错原因出参
    StationDef* pDef = station(strStation);   // 20261015 ZJH 工位
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }  // 20261015 ZJH 工位不存在：报名字后拒绝
    FlowNode* pNode = pDef->flow.node(strNode);   // 20261015 ZJH 节点：按名字找，不新建（拼错名字不该凭空多出一个节点）
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("Solution", "节点不存在：%1").arg(strNode); return false; }  // 20261015 ZJH 节点不存在：报名字后拒绝
    QVector<ExposeItem> vecNew;   // 20261015 ZJH 规范化之后要写的
    for (ExposeItem item : vecItems) {   // 20261015 ZJH 逐项：去首尾空白、查必填与位号范围
        item.strName = item.strName.trimmed();   // 20261015 ZJH 名字两头的空白不算（PLC 文档里看不出来）
        item.strRef = item.strRef.trimmed();     // 20261015 ZJH 引用同理
        if (item.strName.isEmpty() || item.strRef.isEmpty()) {   // 20261015 ZJH 坏项：读回来会被跳过，不能让它静默丢
            if (pErr) *pErr = QCoreApplication::translate("Solution", "开放项的名字与引用不能为空");  // 20261015 ZJH 告诉调用方哪条规则没过
            return false;  // 20261015 ZJH 整批拒绝，一项都不写
        }
        if (item.nSlot < 0 || item.nSlot > kExposeMaxSlot) {   // 20261015 ZJH Q13c 评审 A-Q5：位号 0–255（负数读回来会被跳过；太大撑大 PLC 地址区）
            if (pErr) *pErr = QCoreApplication::translate("Solution", "「%1」的位号要在 0–%2 之间").arg(item.strName, QString::number(kExposeMaxSlot));  // 20261015 ZJH 点名是哪一项、给出允许范围
            return false;  // 20261015 ZJH 整批拒绝
        }
        vecNew.push_back(item);  // 20261015 ZJH 规范化好的一项收进待写清单（工位、节点不写进文件：就是挂在这个节点上）
    }
    const QVector<ExposeItem> vecOld = readNodeExposes(*pNode);   // 20261015 ZJH 改前
    if (exposesToJson(vecOld) == exposesToJson(vecNew)) return true;   // 20261015 ZJH 没变：不置脏、不记审计、不回调
    // 20261015 ZJH 方案副本上预演，只拦这次改动带进来的问题。Q13c 评审 A-I1 / B-I1：按「类别 + 身份 / 分组人数」比，不按原因文字——
    // 原因文字里带着名字与撞上的那一项，改名、删掉同组里的一项都会改掉**别的项**的原因文字，按文字比会把只删不加的改动误拒
    Solution preview = *this;   // 20261015 ZJH 副本（隐式共享，只有改到的那个工位真拷）
    writeNodeExposes(*preview.station(strStation)->flow.node(strNode), vecNew);   // 20261015 ZJH 副本上换上新的
    const QVector<ExposeItem> vecAllBefore = collectExposes(*this);     // 20261015 ZJH 改前全方案
    const QVector<ExposeItem> vecAllAfter = collectExposes(preview);    // 20261015 ZJH 改后全方案
    const QVector<ExposeProblem> vecNewProblems = newExposeProblems(vecAllBefore, checkExposes(*this, vecAllBefore, pRegistry),  // 20261015 ZJH 改前：全方案清单 + 核对结果
                                                                    vecAllAfter, checkExposes(preview, vecAllAfter, pRegistry));   // 20261015 ZJH 改后多出来的
    if (!vecNewProblems.isEmpty()) {   // 20261015 ZJH 这次改动带进来的问题：报第一条（核对顺序，结果稳定）
        if (pErr) *pErr = vecNewProblems.first().strWhy;  // 20261015 ZJH 交出第一条新问题的原因文字
        return false;   // 20261015 ZJH 方案一个字节都不动
    }
    const QString strBefore = exposesAuditText(vecOld);   // 20261015 ZJH 审计改前一栏
    writeNodeExposes(*pNode, vecNew);   // 20261015 ZJH 写节点附加键（空 = 删键，老方案逐字节不变）
    m_bDirty = true;   // 20261015 ZJH 置脏：关窗自动存才会存它
    foundation::Audit::record(QStringLiteral("开放 %1/%2").arg(strStation, strNode), strBefore, exposesAuditText(vecNew));  // 20261015 ZJH 记审计：谁改了哪个节点的开放项、改前改后
    if (m_exposesChanged) m_exposesChanged(strStation, stationResultExposes(*this, strStation));   // 20261015 ZJH 通知装配器热换清单（调用线程同步执行）
    return true;   // 20261015 ZJH 写成了
}

// 20261031 ZJH 整段替换工位流程：校验结构、预演触发工位，通过才替换、置脏、审计、回调
bool Solution::replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20260907 ZJH 未知工位：不是编辑器正常能走到的路径，拒绝并说明
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 20260907 ZJH 先校验后替换：validate 失败时 pDef->flow 一个字节都没动，调用方可以放心继续编辑草稿
    if (!Flow::validate(flow, &registry, pErr)) return false;
    // 20261011 ZJH Q2d：换上之后的「触发工位」——在工位表副本上预演，**这次改动带进来的**问题（成环、目标不对）拒、方案不动。
    // 只拦新问题：方案原来就有的（手改坏的文件）不挡别的修改，否则人连修都修不了
    {
        QVector<StationDef> vecPreview = stations;   // 工位表副本
        for (StationDef& d : vecPreview) {           // 20261031 ZJH 逐个工位副本
            if (d.strName == strStation) d.flow = flow;  // 20261031 ZJH 换上新流程
        }
        const QString strNew = newStationTriggerProblem(stations, vecPreview);   // 20261011 ZJH Q2d 评审 A-I1：按身份键比新旧
        if (!strNew.isEmpty()) {  // 20261031 ZJH 有这次带进来的新问题
            if (pErr) *pErr = strNew;  // 20261031 ZJH 说明问题
            return false;              // 20261031 ZJH 拒，方案不动
        }
    }
    // 20261031 ZJH 改前的规模（审计的「从」）
    const QString strBefore = QStringLiteral("%1 节点 / %2 边").arg(pDef->flow.nodes.size()).arg(pDef->flow.edges.size());
    // 20260927 ZJH ④（用户 09-27「跳过状态必须纳入审计」）：改后一栏带逐项差异——停用 / 启用、新增条件节点、改名同步改写的引用、
    // 远程推流程，节点数与边数都可能不变，原先只记数量等于什么都没记。差异在替换**之前**算（要拿旧流程比）
    const QString strDiff = flowAuditText(pDef->flow, flow, &registry);
    const QVector<ExposeItem> vecLost = exposesLostBy(pDef->flow, flow);   // 20261015 ZJH Q13c 评审 B-I4：删掉的节点带走的开放项（替换前算）
    pDef->flow = flow;  // 20261031 ZJH 换上新流程
    m_bDirty = true;    // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：改前规模到改后规模与差异
    foundation::Audit::record(QStringLiteral("流程 %1").arg(strStation), strBefore,
                              QStringLiteral("%1 节点 / %2 边：%3").arg(flow.nodes.size()).arg(flow.edges.size()).arg(strDiff));   // 20260915 ZJH M8-T1
    // 20261015 ZJH Q13c 评审 B-I4：开放项随节点一起没了也要留痕——PLC 地址表上那几个位号从此空出来，不能只在流程差异里一笔带过
    if (!vecLost.isEmpty()) foundation::Audit::record(QStringLiteral("开放 %1").arg(strStation), exposesAuditText(vecLost), QStringLiteral("（节点删了，随之取消）"));
    if (m_flowChanged) m_flowChanged(strStation);   // 20260907 ZJH 回调在调用线程同步执行（界面线程）
    return true;  // 20261031 ZJH 换成
}

// 20261031 ZJH 只同步节点坐标与群组，不审计、不回调
bool Solution::replaceLayout(const QString& strStation, const Flow& flow, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20261004 ZJH 未知工位：同 replaceFlow，拒绝并说明
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    bool bChanged = false;   // 真有坐标变了才置脏（拖出去又拖回原位不算改动）
    for (const FlowNode& src : flow.nodes) {              // 20261031 ZJH 逐个草稿节点
        FlowNode* pNode = pDef->flow.node(src.strName);   // 按名字对：方案里没有的节点是结构改动，归 replaceFlow，这里略过
        if (!pNode) continue;       // 20261031 ZJH 方案里没有：略过
        if (pNode->dPosX == src.dPosX && pNode->dPosY == src.dPosY) continue;   // 没挪：不动
        pNode->dPosX = src.dPosX;   // 只抄坐标：参数、边、启用、extra 一概不碰
        pNode->dPosY = src.dPosY;   // 20261031 ZJH 纵坐标
        bChanged = true;            // 20261031 ZJH 记下有改动
    }
    // 20261011 ZJH Q2d：群组跟着版面走——只改群组不算结构变（编辑器的结构比对摘掉了它），同步走这里；它也不参与运行
    const QJsonValue vGroups = flow.extra.value(QLatin1String(kGroupsKey));
    if (pDef->flow.extra.value(QLatin1String(kGroupsKey)) != vGroups) {  // 20261031 ZJH 群组变了
        if (vGroups.isUndefined()) pDef->flow.extra.remove(QLatin1String(kGroupsKey));  // 20261031 ZJH 草稿没有群组：去掉
        else pDef->flow.extra.insert(QLatin1String(kGroupsKey), vGroups);               // 20261031 ZJH 有：换上
        bChanged = true;  // 20261031 ZJH 记下有改动
    }
    // 置脏让关窗照常存盘；不记审计、不发 flowChanged（坐标不参与运行，见头文件）
    if (bChanged) m_bDirty = true;
    return true;  // 20261031 ZJH 同步完成
}

// 20261031 ZJH 零工位的空方案
Solution Solution::makeEmpty(const QString& strName) {
    Solution s;  // 20261031 ZJH 空方案
    s.strName = strName;  // 20261031 ZJH 名字
    return s;             // 20261031 ZJH 交回
}

// 20261031 ZJH 内建示例方案：一个工位、一台模拟相机、一个模板节点
Solution Solution::makeDefault() {
    Solution s;  // 20261031 ZJH 方案
    s.strName = QStringLiteral("示例线");  // 20261031 ZJH 方案名
    StationDef def;                     // 20261031 ZJH 唯一的工位
    def.strName = QStringLiteral("工位1");  // 20261031 ZJH 工位名
    def.lstCameras << QStringLiteral("Sim1");  // 20261031 ZJH 绑定模拟相机
    def.trigger = TriggerMode::Continuous;     // 20261031 ZJH 连续采集
    FlowNode node;                        // 20261031 ZJH 唯一的节点
    node.strName = QStringLiteral("模板");  // 20261031 ZJH 节点名
    node.strType = QStringLiteral("Template");  // 20261031 ZJH 模板算子
    def.flow.nodes.push_back(node);             // 20261031 ZJH 放进流程
    s.stations.push_back(def);                  // 20261031 ZJH 放进方案
    return s;  // 20261031 ZJH 交回
}

// 20261031 ZJH 缺省方案文件的路径
QString Solution::defaultPath() { return foundation::Paths::recipes() + QStringLiteral("/default.json"); }

}

namespace quartz::vision {
namespace {
// 20260929 ZJH M9 C4：工位触发的审计摘要（模式与边沿用 JSON 里的英文名，现场对照方案文件看得懂）
QString triggerSummary(TriggerMode mode, const QString& strActivation, int nDelayUs, int nTimeoutMs) {
    // 20261031 ZJH 触发方式、边沿、延时、超时拼成一句
    return QStringLiteral("%1 · %2 · 延时 %3 µs · 超时 %4 ms").arg(QLatin1String(triggerModeName(mode)), strActivation).arg(nDelayUs).arg(nTimeoutMs);
}
}

// 20261031 ZJH 把一个相机参数放回原来的值（撤销用）
bool Solution::restoreCameraFeature(const QString& strCamera, const QString& strKey, const QJsonValue& value, QString* pErr) {
    // 20261031 ZJH 相机不在方案里：拒
    if (!cameras.contains(strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案里没有相机 %1").arg(strCamera); return false; }
    QJsonObject cam = cameras.value(strCamera).toObject();                 // 20261025 ZJH 这台相机
    QJsonObject feats = cam.value(QStringLiteral("features")).toObject();   // 20261025 ZJH 它的参数
    const QJsonValue vOld = feats.value(strKey);                            // 20261025 ZJH 此刻的
    if (vOld == value) return true;                                         // 20261025 ZJH 一样：不置脏、不记审计
    if (value.isUndefined()) feats.remove(strKey);                          // 20261025 ZJH 原来没设：删键
    else feats.insert(strKey, value);                                       // 20261025 ZJH 原样放回
    if (feats.isEmpty()) cam.remove(QStringLiteral("features"));            // 20261025 ZJH 删空了不留空段（原来没设过参数的相机没有这一段）
    else cam.insert(QStringLiteral("features"), feats);                     // 20261031 ZJH 还有参数：写回参数段
    cameras.insert(strCamera, cam);  // 20261031 ZJH 写回相机段
    m_bDirty = true;                 // 20261031 ZJH 置脏
    foundation::Audit::record(QStringLiteral("相机参数 %1.%2").arg(strCamera, strKey),   // i18n: skip（审计照旧中文）
                              vOld.isUndefined() ? QStringLiteral("（未设）") : vOld.toVariant().toString(),
                              value.isUndefined() ? QStringLiteral("（未设）") : value.toVariant().toString());
    return true;  // 20261031 ZJH 放回成功
}

// 20261031 ZJH 写一个相机参数（一律存文本），没变不动
bool Solution::setCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr) {
    // 20261031 ZJH 相机不在方案里：拒
    if (!cameras.contains(strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案里没有相机 %1").arg(strCamera); return false; }
    // 20261031 ZJH 参数名空：拒
    if (strKey.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "参数名为空"); return false; }
    QJsonObject cam = cameras.value(strCamera).toObject();  // 20261031 ZJH 这台相机
    QJsonObject feats = cam.value(QStringLiteral("features")).toObject();    // 20261031 ZJH 它的参数段
    const QJsonValue vOld = feats.value(strKey);            // 20261031 ZJH 此刻的值
    const bool bHad = !vOld.isUndefined();                  // 20261031 ZJH 原来有没有设过
    const QString strOld = bHad ? vOld.toVariant().toString() : QString();   // 方案里可能是数（8000）也可能是文本（"8000"），一律比文本
    if (bHad && strOld == strValue) return true;                             // 没变：不置脏、不记审计
    feats.insert(strKey, strValue);   // 值一律存文本：CameraSpec::fromJson 本来就把数转成文本下发
    cam.insert(QStringLiteral("features"), feats);  // 20261031 ZJH 写回参数段
    cameras.insert(strCamera, cam);                 // 20261031 ZJH 写回相机段
    m_bDirty = true;                  // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("相机参数 %1.%2").arg(strCamera, strKey), bHad ? strOld : QStringLiteral("（未设）"), strValue);
    return true;                      // 20261031 ZJH 写成
}

// 20261031 ZJH 写相机触发线，没变不动
bool Solution::setCameraTriggerLine(const QString& strCamera, const QString& strLine, QString* pErr) {
    // 20261031 ZJH 相机不在方案里：拒
    if (!cameras.contains(strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案里没有相机 %1").arg(strCamera); return false; }
    // 20261031 ZJH 触发线空：拒
    if (strLine.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发线为空"); return false; }
    QJsonObject cam = cameras.value(strCamera).toObject();  // 20261031 ZJH 这台相机
    const QString strOld = cam.value(QStringLiteral("triggerLine")).toString(QStringLiteral("Line0"));   // 缺键 = CameraSpec 的缺省 Line0
    if (strOld == strLine) return true;                     // 20261031 ZJH 没变：不动
    cam.insert(QStringLiteral("triggerLine"), strLine);     // 20261031 ZJH 写触发线
    cameras.insert(strCamera, cam);  // 20261031 ZJH 写回相机段
    m_bDirty = true;                 // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("相机触发线 %1").arg(strCamera), strOld, strLine);
    return true;                     // 20261031 ZJH 写成
}

// 20261031 ZJH 写工位的触发方式、超时、边沿与延时，各项先查合法
bool Solution::setStationTrigger(const QString& strStation, TriggerMode mode, int nTimeoutMs, const QString& strActivation, int nDelayUs, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    if (strActivation != QStringLiteral("RisingEdge") && strActivation != QStringLiteral("FallingEdge")) {  // 20261031 ZJH 边沿只认两种
        // 20261031 ZJH 说清只认哪两种
        if (pErr) *pErr = QCoreApplication::translate("Solution", "触发边沿只认 RisingEdge / FallingEdge（当前 %1）").arg(strActivation);
        return false;  // 20261031 ZJH 拒
    }
    // 20261031 ZJH 延时为负：拒
    if (nDelayUs < 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发延时不得为负（当前 %1 µs）").arg(nDelayUs); return false; }
    // 20261031 ZJH 超时小于 1 ms：拒
    if (nTimeoutMs < 1) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发超时至少 1 ms（当前 %1）").arg(nTimeoutMs); return false; }
    // 20261031 ZJH 旧设置的摘要（审计的「从」）
    const QString strOld = triggerSummary(pDef->trigger, pDef->strTriggerActivation, pDef->nTriggerDelayUs, pDef->nTriggerTimeoutMs);
    const QString strNew = triggerSummary(mode, strActivation, nDelayUs, nTimeoutMs);  // 20261031 ZJH 新设置的摘要（审计的「到」）
    if (strOld == strNew) return true;  // 20261031 ZJH 没变：什么都不做
    pDef->trigger = mode;               // 20261031 ZJH 触发方式
    pDef->nTriggerTimeoutMs = nTimeoutMs;  // 20261031 ZJH 超时
    pDef->strTriggerActivation = strActivation;  // 20261031 ZJH 边沿
    pDef->nTriggerDelayUs = nDelayUs;            // 20261031 ZJH 延时
    m_bDirty = true;                       // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("工位触发 %1").arg(strStation), strOld, strNew);
    return true;  // 20261031 ZJH 改成
}

// 20261031 ZJH 改工位绑定的相机：名字不能空、不能重复，没变不动
bool Solution::setStationCameras(const QString& strStation, const QStringList& lstCameras, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    QSet<QString> setSeen;   // 查重
    for (const QString& strCam : lstCameras) {  // 20261031 ZJH 逐台查名字
        // 20261031 ZJH 名字空：拒
        if (strCam.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名为空"); return false; }
        // 20261031 ZJH 重复：拒
        if (setSeen.contains(strCam)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机 %1 重复").arg(strCam); return false; }
        setSeen.insert(strCam);                 // 20261031 ZJH 记为已见
    }
    // 不要求相机在 cameras 段里：没写进去的相机名装配时按缺省模拟相机建（build 的既有口径）
    if (pDef->lstCameras == lstCameras) return true;
    // 20261031 ZJH 旧绑定的摘要（审计的「从」）
    const QString strOld = pDef->lstCameras.isEmpty() ? QStringLiteral("（无）") : pDef->lstCameras.join(QStringLiteral("、"));
    pDef->lstCameras = lstCameras;  // 20261031 ZJH 换上新绑定
    m_bDirty = true;                // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("工位相机 %1").arg(strStation), strOld,
                              lstCameras.isEmpty() ? QStringLiteral("（无）") : lstCameras.join(QStringLiteral("、")));
    return true;                    // 20261031 ZJH 改成
}

// 20261031 ZJH 把工位第一个图像源节点的来源改成相机，置脏、记审计
bool Solution::useCameraSource(const QString& strStation, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20261004 ZJH 未知工位：同 setStationCameras，拒绝并说明
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 与 frameSourceOf 同一口径：只看**第一个**图像源节点；它说了算
    for (FlowNode& node : pDef->flow.nodes) {
        if (node.strType != QStringLiteral("ImageSource")) continue;                     // 20261031 ZJH 不是图像源：看下一个
        const QString strOld = node.params.value(QStringLiteral("source")).toString();   // 原来的来源（file / folder / camera / 缺键）
        if (strOld != QStringLiteral("file") && strOld != QStringLiteral("folder")) return true;   // 已经按相机采集：不动
        node.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 只改来源；路径、帧率原样留着（改回文件来源时还用得上）
        m_bDirty = true;  // 20261031 ZJH 置脏
        // 审计与参数改动同一格式（「参数 工位/节点.键」），翻审计时能和面板改的混在一起看
        foundation::Audit::record(QStringLiteral("参数 %1/%2.source").arg(strStation, node.strName), strOld, QStringLiteral("camera"));
        return true;      // 20261031 ZJH 改成
    }
    return true;   // 流程里没有图像源节点：本来就按相机采集
}

// 20261031 ZJH 把工位第一个图像源节点的来源写成指定值（只认三种）
bool Solution::setFrameSourceKey(const QString& strStation, const QString& strKey, QString* pErr) {
    // 只认图像源参数声明的三个值（与 ImageSourceParams::sourceFromKey 同一张表）；拼错的值写进去会被 frameSourceOf 当成相机，悄悄换了来源
    if (strKey != QStringLiteral("camera") && strKey != QStringLiteral("file") && strKey != QStringLiteral("folder")) {
        // 20261031 ZJH 说清只认哪三种
        if (pErr) *pErr = QCoreApplication::translate("Solution", "图像来源只能是 camera / file / folder：%1").arg(strKey);
        return false;  // 20261031 ZJH 拒
    }
    StationDef* pDef = station(strStation);   // 未知工位：同 setStationCameras，拒绝并说明
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    for (FlowNode& node : pDef->flow.nodes) {   // 与 frameSourceOf 同一口径：第一个图像源节点
        if (node.strType != QStringLiteral("ImageSource")) continue;                     // 20261031 ZJH 不是图像源：看下一个
        const QString strOld = node.params.value(QStringLiteral("source")).toString();   // 原来的来源
        if (strOld == strKey) return true;                                                // 没变：不动
        node.params.set(QStringLiteral("source"), strKey);  // 20261031 ZJH 写新来源
        m_bDirty = true;  // 20261031 ZJH 置脏
        // 20261031 ZJH 审计：与参数改动同格式
        foundation::Audit::record(QStringLiteral("参数 %1/%2.source").arg(strStation, node.strName), strOld, strKey);
        return true;      // 20261031 ZJH 改成
    }
    return true;   // 流程里没有图像源节点：没有来源可改
}

// 20260929 ZJH M9 C4：见头文件。只看本机装配的工位（executor = local；从机工位 build 本来就跳过）
QStringList Solution::ioDeviceNames() const {
    return io.value(QStringLiteral("devices")).toObject().keys();   // QJsonObject 的键天然有序
}

// 20261031 ZJH 运动设备段里的设备名
QStringList Solution::motionDeviceNames() const {
    return motion.value(QStringLiteral("devices")).toObject().keys();   // 20261014 ZJH Q11b-T2：键天然有序
}

namespace {

// 20261011 ZJH Q2d 评审 A-I1：一处触发问题——身份键（与文案、节点名无关：给出问题的节点改名不算新问题）+ 给人看的话
struct TriggerProblem {
    QString strKey;    // 种类 | 工位 | 目标 …（成环 = 环上工位排序后拼起来）
    QString strText;   // 说明
};

// 20261011 ZJH Q2d：按一张工位表查「触发工位」——全部问题（工位顺序、节点顺序，成环排最后）。
// 只看本机工位里启用的触发工位（从机工位不在本机跑；触发工位在主从里只在主站跑；停用的不跑）
QVector<TriggerProblem> stationTriggerProblemsOf(const QVector<StationDef>& stations) {
    const auto fnStation = [&stations](const QString& strName) -> const StationDef* {   // 20261011 ZJH 按名字找工位
        for (const StationDef& d : stations) {  // 20261031 ZJH 逐个工位
            if (d.strName == strName) return &d;  // 20261031 ZJH 名字相同：交回它
        }
        return nullptr;        // 20261031 ZJH 没有这个工位
    };
    const QChar chSep(0x1f);   // 20261011 ZJH 键的分隔符
    QVector<TriggerProblem> vec;   // 20261011 ZJH 结果
    QSet<QString> setKeys;         // 20261011 ZJH 已收的键（同一工位两个节点同一问题只收一条）
    // 20261031 ZJH 收一条问题，同一身份键只收一次
    auto fnAdd = [&](const QString& strKey, const QString& strText) {
        if (setKeys.contains(strKey)) return;  // 20261031 ZJH 已收过
        setKeys.insert(strKey);                // 20261031 ZJH 记下身份键
        vec.push_back(TriggerProblem{strKey, strText});  // 20261031 ZJH 收进结果
    };
    QMap<QString, QStringList> mapEdges;   // 20261011 ZJH 工位 → 它触发的工位（目标是本机的软触发检测工位才记，下面查环用）
    for (const StationDef& d : stations) {               // 20261031 ZJH 逐个工位
        if (d.strExecutor != QStringLiteral("local")) continue;  // 20261031 ZJH 只看本机执行的
        for (const FlowNode& n : d.flow.nodes) {                 // 20261031 ZJH 逐个节点
            // 20261031 ZJH 只看启用的触发工位节点
            if (n.strType != QLatin1String(kTriggerStationType) || !n.bEnabled) continue;
            const QString strTarget = n.params.value(QStringLiteral("target")).toString().trimmed();   // 20261011 ZJH 目标工位名
            // 20261011 ZJH Q2d-T8：没填目标不算方案级错误——刚从工具库插进来的就是空的，算错误就插不进去（应用被拒、草稿一直脏着）。
            // 它不触发任何工位、不进成环判断；跑到它报配置错，编辑期体检挂一条提醒（NodeRefCheck：TriggerTargetEmpty）
            if (strTarget.isEmpty()) continue;
            if (strTarget == d.strName) {  // 20261031 ZJH 目标就是自己
                // 20261031 ZJH 报：不能触发自己
                fnAdd(QStringLiteral("self") + chSep + d.strName, QCoreApplication::translate("Solution", "工位 %1 的「%2」不能触发自己").arg(d.strName, n.strName));
                continue;
            }
            const StationDef* pTarget = fnStation(strTarget);  // 20261031 ZJH 目标工位
            if (!pTarget) {  // 20261031 ZJH 目标不在方案里
                // 20261031 ZJH 报：目标工位不在方案里
                fnAdd(QStringLiteral("missing") + chSep + d.strName + chSep + strTarget,
                      QCoreApplication::translate("Solution", "工位 %1 的「%2」：目标工位 %3 不在方案里").arg(d.strName, n.strName, strTarget));
                continue;
            }
            if (pTarget->strExecutor != QStringLiteral("local")) {  // 20261031 ZJH 目标由从机执行
                // 20261031 ZJH 报：跨机触发还没做
                fnAdd(QStringLiteral("remote") + chSep + d.strName + chSep + strTarget,
                      QCoreApplication::translate("Solution", "工位 %1 的「%2」：目标工位 %3 不在本机（跨机触发还没有做）").arg(d.strName, n.strName, strTarget));
                continue;
            }
            // 20261011 ZJH 装配工位与它的拍照位置由装配工艺（触发中枢）按工步触发，从别处插一脚会搅乱它的节拍
            if (pTarget->extra.contains(QLatin1String(kAssemblyKey)) || pTarget->extra.contains(QStringLiteral("assemblyOwner"))) {
                // 20261031 ZJH 报：目标是装配工位或它的拍照位置
                fnAdd(QStringLiteral("assembly") + chSep + d.strName + chSep + strTarget,
                      QCoreApplication::translate("Solution", "工位 %1 的「%2」：目标工位 %3 是装配工位或它的拍照位置，由装配工艺触发，不能从别处触发")
                          .arg(d.strName, n.strName, strTarget));
                continue;
            }
            if (pTarget->trigger != TriggerMode::Software) {  // 20261031 ZJH 目标不是软触发
                // 20261031 ZJH 报：目标要是软触发
                fnAdd(QStringLiteral("trigger") + chSep + d.strName + chSep + strTarget,
                      QCoreApplication::translate("Solution", "工位 %1 的「%2」：目标工位 %3 要是软触发（现在是 %4）")
                          .arg(d.strName, n.strName, strTarget, QLatin1String(triggerModeName(pTarget->trigger))));
                continue;
            }
            // 20261011 ZJH Q2d 评审 A-I2：共用相机——目标一被触发就让这台相机再拍一张，帧扇给两个工位：本工位不等帧时不弹队列，
            // 下一件拿到的就是这张旧图（从此慢一帧、画面与件号错位）。要在同一张图上再检一遍，把工具放进本工位的流程
            for (const QString& strCam : d.lstCameras) {
                if (!pTarget->lstCameras.contains(strCam)) continue;  // 20261031 ZJH 不共用这台：看下一台
                // 20261031 ZJH 报：共用相机会让本工位拿到旧图
                fnAdd(QStringLiteral("camera") + chSep + d.strName + chSep + strTarget + chSep + strCam,
                      QCoreApplication::translate("Solution", "工位 %1 的「%2」：目标工位 %3 与本工位共用相机 %4——触发它会让这台相机再拍一张，"
                                                               "本工位下一件会拿到这张旧图；要在同一张图上再检一遍，把工具放进本工位的流程")
                          .arg(d.strName, n.strName, strTarget, strCam));
                break;   // 20261011 ZJH 一个目标报一次
            }
            // 20261031 ZJH 记一条触发边，查环用
            if (!mapEdges[d.strName].contains(strTarget)) mapEdges[d.strName] << strTarget;
        }
    }
    // 20261011 ZJH 成环：按强连通分量各算一处（Q2d 评审 A-I1：原来深搜碰到第一个环就返回——已有一个环时再添一个看不出来）
    QMap<QString, QSet<QString>> mapReach;   // 20261011 ZJH 工位 → 沿触发能走到的工位
    QStringList lstNodes;                    // 20261011 ZJH 出现过的工位（有序）
    for (auto it = mapEdges.cbegin(); it != mapEdges.cend(); ++it) {  // 20261031 ZJH 逐个有触发边的工位
        if (!lstNodes.contains(it.key())) lstNodes << it.key();       // 20261031 ZJH 起点收进来
        for (const QString& t : it.value()) {  // 20261031 ZJH 它触发的每个工位
            if (!lstNodes.contains(t)) lstNodes << t;                 // 20261031 ZJH 终点也收进来
        }
    }
    lstNodes.sort();                    // 20261031 ZJH 排序：结果与遍历顺序无关
    for (const QString& u : lstNodes) {  // 20261031 ZJH 从每个工位出发算可达集
        QSet<QString> setSeen;          // 20261011 ZJH 从 u 走到的
        QStringList lstTodo{u};         // 20261031 ZJH 待走的工位
        while (!lstTodo.isEmpty()) {    // 20261031 ZJH 深度优先，栈空为止
            const QString strCur = lstTodo.takeLast();  // 20261031 ZJH 取出一个
            for (const QString& strNext : mapEdges.value(strCur)) {  // 20261031 ZJH 它触发的每个工位
                if (setSeen.contains(strNext)) continue;             // 20261031 ZJH 走过的不再走
                setSeen.insert(strNext);                // 20261031 ZJH 记为走到
                lstTodo << strNext;                     // 20261031 ZJH 接着往下走
            }
        }
        mapReach.insert(u, setSeen);                    // 20261031 ZJH 记下 u 的可达集
    }
    QSet<QString> setAssigned;   // 20261011 ZJH 已归进某个分量的
    for (const QString& u : lstNodes) {                 // 20261031 ZJH 逐个工位找它所在的环
        if (setAssigned.contains(u) || !mapReach.value(u).contains(u)) continue;   // 20261011 ZJH 走不回自己：不在环上
        QStringList lstComp{u};   // 20261011 ZJH u 所在的强连通分量（互相走得到的）
        for (const QString& v : lstNodes) {             // 20261031 ZJH 逐个工位看是否与 u 互相走得到
            // 20261031 ZJH 互相走得到的就在同一分量里
            if (v != u && mapReach.value(u).contains(v) && mapReach.value(v).contains(u)) lstComp << v;
        }
        for (const QString& v : lstComp) setAssigned.insert(v);  // 20261031 ZJH 分量里的工位都记为已归属
        // 20261011 ZJH 在分量里从 u 找一条回到 u 的路，按触发顺序点名
        const QSet<QString> setComp(lstComp.cbegin(), lstComp.cend());
        QStringList lstPath{u};      // 20261011 ZJH 当前路径
        QSet<QString> setOnPath{u};  // 20261011 ZJH 路径上的
        // 20261031 ZJH 深度优先找一条回到起点的路
        std::function<bool(const QString&)> fnDfs = [&](const QString& strCur) -> bool {
            for (const QString& strNext : mapEdges.value(strCur)) {  // 20261031 ZJH 当前工位触发的每个工位
                if (!setComp.contains(strNext)) continue;            // 20261031 ZJH 不在分量里：不走
                if (strNext == u) {       // 20261031 ZJH 回到起点了
                    lstPath << strNext;   // 20261011 ZJH 回到起点
                    return true;          // 20261031 ZJH 找到环
                }
                if (setOnPath.contains(strNext)) continue;  // 20261031 ZJH 路径上已有：不重复走
                setOnPath.insert(strNext);                  // 20261031 ZJH 记在路径上
                lstPath << strNext;  // 20261031 ZJH 路径加一步
                if (fnDfs(strNext)) return true;            // 20261031 ZJH 往下走找到了就停
                lstPath.removeLast();                       // 20261031 ZJH 走不通：退回一步
            }
            return false;                  // 20261031 ZJH 这一支没找到
        };
        fnDfs(u);  // 20261031 ZJH 从起点找环
        QStringList lstSorted = lstComp;   // 20261011 ZJH 键：环上工位排序后拼起来（从哪个工位开始找都一样）
        lstSorted.sort();                  // 20261031 ZJH 排序后拼键
        // 20261031 ZJH 报：触发工位成环，按触发顺序点名
        fnAdd(QStringLiteral("cycle") + chSep + lstSorted.join(chSep),
              QCoreApplication::translate("Solution", "触发工位成环：%1（这几个工位会互相触发、一直跑下去）").arg(lstPath.join(QStringLiteral(" → "))));   // i18n: skip（箭头）
    }
    return vec;   // 20261011 ZJH 全部问题
}

// 20261011 ZJH 第一处问题（装配、设备窗口报这一条）；没有返回空
QString stationTriggerProblemOf(const QVector<StationDef>& stations) {
    const QVector<TriggerProblem> vec = stationTriggerProblemsOf(stations);  // 20261031 ZJH 全部问题
    return vec.isEmpty() ? QString() : vec.first().strText;                  // 20261031 ZJH 交回第一条，没有为空
}

// 20261011 ZJH Q2d 评审 A-I1：这次改动带进来的新问题——改后有、改前没有的身份键；第一处的说明，没有返回空。
// 原来比「第一条问题的文案」：方案原有一个问题时新成环被放进方案；给出问题的节点改个名，文案变了又把无关的改名拦下
QString newStationTriggerProblem(const QVector<StationDef>& before, const QVector<StationDef>& after) {
    QSet<QString> setBefore;   // 20261011 ZJH 改前已有的
    // 20261031 ZJH 收齐改前的身份键
    for (const TriggerProblem& p : stationTriggerProblemsOf(before)) setBefore.insert(p.strKey);
    for (const TriggerProblem& p : stationTriggerProblemsOf(after)) {  // 20261031 ZJH 逐条改后的问题
        if (!setBefore.contains(p.strKey)) return p.strText;   // 20261011 ZJH 新的
    }
    return QString();  // 20261031 ZJH 没有新问题
}

}   // namespace

// 20261031 ZJH 本方案的触发工位第一处问题
QString Solution::stationTriggerProblem() const { return stationTriggerProblemOf(stations); }

namespace {
// 20261023 ZJH P2-a1 写原因、交回假（新增 / 删除工位的拒绝路径共用）
bool refuse(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261023 ZJH 写出原因
    return false;               // 20261023 ZJH 拒绝
}
// 20261023 ZJH P2-a1 评审 A-4：对位配置里用着这个工位的 BV 工位名（align.workstations[].positions[].station，同 AlignConfig 的读法）；没有交回空
QString alignUserOf(const QJsonObject& align, const QString& strStation) {
    for (const QJsonValue& vWs : align.value(QStringLiteral("workstations")).toArray()) {       // 20261023 ZJH 逐个 BV 工位
        const QJsonObject oWs = vWs.toObject();                                                   // 20261023 ZJH 这个 BV 工位
        for (const QJsonValue& vPos : oWs.value(QStringLiteral("positions")).toArray()) {       // 20261023 ZJH 它的拍照位置
            if (vPos.toObject().value(QStringLiteral("station")).toString() == strStation) return oWs.value(QStringLiteral("name")).toString();   // 20261023 ZJH 用着：交回 BV 工位名
        }
    }
    return QString();   // 20261023 ZJH 没人用
}
// 20261024 ZJH P2-a5：对位配置里拍照位置的工位名 strFrom 换成 strTo（只改等于它的，其余原样）
QJsonObject alignWithStationRenamed(const QJsonObject& align, const QString& strFrom, const QString& strTo) {
    if (!align.contains(QStringLiteral("workstations"))) return align;   // 20261024 ZJH 没有对位配置：原样
    QJsonArray arrWs = align.value(QStringLiteral("workstations")).toArray();   // 20261024 ZJH BV 工位表
    for (int i = 0; i < arrWs.size(); ++i) {                                     // 20261024 ZJH 逐个 BV 工位
        QJsonObject oWs = arrWs.at(i).toObject();                                // 20261024 ZJH 这个 BV 工位
        QJsonArray arrPos = oWs.value(QStringLiteral("positions")).toArray();    // 20261024 ZJH 它的拍照位置
        bool bChanged = false;                                                   // 20261024 ZJH 这个 BV 工位有没有改到
        for (int j = 0; j < arrPos.size(); ++j) {                                // 20261024 ZJH 逐个拍照位置
            QJsonObject oPos = arrPos.at(j).toObject();      // 20261031 ZJH 这个拍照位置
            if (oPos.value(QStringLiteral("station")).toString() != strFrom) continue;   // 20261024 ZJH 不是它
            oPos.insert(QStringLiteral("station"), strTo);   // 20261024 ZJH 换成新名
            arrPos[j] = oPos;  // 20261031 ZJH 写回拍照位置表
            bChanged = true;   // 20261031 ZJH 记下改到了
        }
        if (!bChanged) continue;  // 20261031 ZJH 这个 BV 工位没改到
        oWs.insert(QStringLiteral("positions"), arrPos);   // 20261024 ZJH 写回这个 BV 工位
        arrWs[i] = oWs;           // 20261031 ZJH 写回 BV 工位表
    }
    QJsonObject out = align;                                 // 20261024 ZJH 其余键原样
    out.insert(QStringLiteral("workstations"), arrWs);       // 20261024 ZJH 换上改过的工位表
    return out;                                              // 20261024 ZJH 交回
}
}   // namespace

// 20261023 ZJH P2-a1 工位表换成 vecAfter 会不会带进新问题：触发工位按身份键比新旧（同 replaceFlow），相机绑定比全部问题的差集（原来就有的不挡）。
// 有新问题交回它的说明，没有交回空
QString Solution::stationsChangeProblem(const QVector<StationDef>& vecAfter, bool bCheckBinding) const {
    const QString strTrig = newStationTriggerProblem(stations, vecAfter);   // 20261023 ZJH 触发工位：这次带进来的（按身份键比）
    if (!strTrig.isEmpty()) return strTrig;                                 // 20261023 ZJH 有：交回
    if (!bCheckBinding) return QString();        // 20261023 ZJH 评审 A-3：删工位不会带进绑定问题（只会让第一条的文案变），不比——比了会误拒
    Solution preview = *this;                    // 20261023 ZJH 副本（绑定预检要看 io 段与全部工位）
    preview.stations = vecAfter;                 // 20261023 ZJH 换上改后的工位表
    const QStringList lstBefore = bindingProblems();   // 20261023 ZJH 改前全部
    for (const QString& strP : preview.bindingProblems()) {   // 20261023 ZJH 改后逐条
        if (!lstBefore.contains(strP)) return strP;           // 20261023 ZJH 评审 A-2：改后有、改前没有 = 这次带进来的
    }
    return QString();   // 20261023 ZJH 没有新问题
}

// 20261031 ZJH 新增普通工位：核名字与新带进的问题，成功置脏、记审计
bool Solution::addStation(const StationDef& st, int nIndex, QString* pErr) {
    StationDef d = st;                     // 20261023 ZJH 要放进去的那一份
    d.strName = d.strName.trimmed();       // 20261023 ZJH 名字去首尾空白再用
    // 20261023 ZJH 名字：不能空、不能撞方案里的任何工位（含装配工位与它的位置 / 记录工位）
    // 20261024 ZJH P2-a5（设计 §2 P2a-13）：与改名同一口径——不能含文件名非法字符、撞名不分大小写（Windows 目录不分大小写）
    if (const QString strWhy = stationNameProblem(d.strName); !strWhy.isEmpty()) return refuse(pErr, strWhy);
    for (const StationDef& o : stations) {   // 20261024 ZJH 逐个比（不分大小写）
        // 20261031 ZJH 不分大小写撞名：拒
        if (o.strName.compare(d.strName, Qt::CaseInsensitive) == 0) return refuse(pErr, QCoreApplication::translate("Solution", "方案里已有工位「%1」：换个名字").arg(o.strName));
    }
    // 20261023 ZJH 装配工位（与它的零件）不从这里建：位置工位、主干、卡槽要装配向导一起生成
    if (isAssemblyStation(d) || !assemblyOwnerOf(d).isEmpty()) {   // 20261023 ZJH 装配工位或它的零件
        // 20261031 ZJH 装配工位不从这里建
        return refuse(pErr, QCoreApplication::translate("Solution", "装配工位要在「新建装配工位」向导里建（位置工位、主干要一起生成）"));
    }
    QVector<StationDef> vecAfter = stations;   // 20261023 ZJH 工位表副本
    const int nAt = (nIndex < 0 || nIndex > vecAfter.size()) ? static_cast<int>(vecAfter.size()) : nIndex;   // 20261023 ZJH 越界 = 末尾
    vecAfter.insert(nAt, d);                    // 20261023 ZJH 放进副本
    if (const QString strProblem = stationsChangeProblem(vecAfter, true); !strProblem.isEmpty()) return refuse(pErr, strProblem);   // 20261023 ZJH 带进新问题：拒、方案不动
    stations = vecAfter;   // 20261023 ZJH 生效
    m_bDirty = true;       // 20261023 ZJH 置脏
    // 20261023 ZJH 记审计：新建 = 从无到有，改后写相机与节点数
    foundation::Audit::record(QStringLiteral("新建工位/%1").arg(d.strName), QStringLiteral("无"),   // i18n: skip（审计照旧中文）
                              QStringLiteral("相机 %1 · %2 个节点").arg(d.lstCameras.join(QLatin1Char(',')), QString::number(d.flow.nodes.size())));   // i18n: skip
    return true;   // 20261023 ZJH 成功
}

// 20261031 ZJH 删普通工位：装配相关与被引用的拒，成功交回被删的工位与原下标
bool Solution::removeStation(const QString& strStation, StationDef* pRemoved, int* pIndex, QString* pErr) {
    // 20261023 ZJH 评审 A-1：名字先抄一份——调用方可能传 sol.stations.at(i).strName，换掉工位表之后那个引用就悬空了
    const QString strTarget = strStation;
    int nAt = -1;   // 20261023 ZJH 要删的那个在工位表里的下标
    for (int i = 0; i < stations.size(); ++i) {                    // 20261023 ZJH 按名字找
        if (stations.at(i).strName == strTarget) { nAt = i; break; }  // 20261023 ZJH 找到就停
    }
    if (nAt < 0) return refuse(pErr, QCoreApplication::translate("Solution", "方案里没有工位「%1」").arg(strTarget));   // 20261023 ZJH 没有
    const StationDef& d = stations.at(nAt);   // 20261023 ZJH 要删的工位
    // 20261023 ZJH 装配工位连它的位置 / 记录工位要一起删（装配向导）；零件单独删会让装配工位指着不存在的工位
    if (isAssemblyStation(d)) {   // 20261023 ZJH 装配工位本身
        // 20261031 ZJH 装配工位：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "「%1」是装配工位：在装配向导里删（连它的位置工位一起删）").arg(strTarget));
    }
    const QString strOwner = assemblyOwnerOf(d);   // 20261023 ZJH 所属装配工位（普通工位为空）
    if (!strOwner.isEmpty() && station(strOwner)) {   // 20261023 ZJH 评审 A-5：所属装配工位还在才拒（它已经不在的孤儿零件放行，否则哪里都删不掉）
        // 20261031 ZJH 装配工位的零件：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "「%1」属于装配工位「%2」：在装配向导里改拍照位置表，不单独删").arg(strTarget, strOwner));
    }
    // 20261023 ZJH 评审 A-4：对位配置（align.workstations[].positions[].station）用着它——删了整个对位装配失败
    if (const QString strBv = alignUserOf(align, strTarget); !strBv.isEmpty()) {
        // 20261031 ZJH 对位配置用着它：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "删不了「%1」：对位工位「%2」的拍照位置用着它（先在对位配置里换掉）").arg(strTarget, strBv));
    }
    QVector<StationDef> vecAfter = stations;   // 20261023 ZJH 工位表副本
    vecAfter.removeAt(nAt);                     // 20261023 ZJH 副本上删
    if (const QString strProblem = stationsChangeProblem(vecAfter, false); !strProblem.isEmpty()) {   // 20261023 ZJH 删了带进新问题（触发工位指着它……）
        // 20261031 ZJH 删了会带进新问题：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "删不了「%1」：%2").arg(strTarget, strProblem));
    }
    if (pRemoved) *pRemoved = d;   // 20261023 ZJH 交回被删的工位（撤销按原位放回）
    if (pIndex) *pIndex = nAt;     // 20261023 ZJH 交回原下标
    const QString strCams = d.lstCameras.join(QLatin1Char(','));   // 20261023 ZJH 审计用（d 马上随工位表换掉，先抄出来）
    const int nNodes = static_cast<int>(d.flow.nodes.size());      // 20261023 ZJH 同上
    const QVector<ExposeItem> vecLost = exposesLostBy(d.flow, Flow());   // 20261023 ZJH 评审 A-4：随工位一起没了的开放项（换表前算）
    stations = vecAfter;   // 20261023 ZJH 生效
    m_bDirty = true;       // 20261023 ZJH 置脏
    foundation::Audit::record(QStringLiteral("删除工位/%1").arg(strTarget),   // i18n: skip（审计照旧中文）
                              QStringLiteral("相机 %1 · %2 个节点").arg(strCams, QString::number(nNodes)), QStringLiteral("无"));   // i18n: skip
    // 20261023 ZJH 开放项随工位删了也留痕（同 replaceFlow：PLC 地址表上那几个位号从此空出来）
    if (!vecLost.isEmpty()) foundation::Audit::record(QStringLiteral("开放 %1").arg(strTarget), exposesAuditText(vecLost), QStringLiteral("（工位删了，随之取消）"));   // i18n: skip
    return true;   // 20261023 ZJH 成功
}

namespace {
// 20261025 ZJH P2-b：比「结构」用的方案 JSON——每个节点的参数、附加键里的「本配方尚未设定」与工作区页签抠掉（只差这些 = 只差参数）
QJsonObject structureJsonOf(const Solution& sol) {
    QJsonObject o = sol.toJson();   // 20261025 ZJH 整份
    // 20261031 ZJH 工位段
    QJsonArray arrSt = o.value(QStringLiteral("stations")).toArray();
    for (int i = 0; i < arrSt.size(); ++i) {   // 20261025 ZJH 逐个工位
        QJsonObject oSt = arrSt.at(i).toObject();     // 20261031 ZJH 这个工位
        QJsonObject oFlow = oSt.value(QStringLiteral("flow")).toObject();  // 20261031 ZJH 它的流程
        QJsonArray arrNodes = oFlow.value(QStringLiteral("nodes")).toArray();  // 20261031 ZJH 节点表
        for (int j = 0; j < arrNodes.size(); ++j) {   // 20261025 ZJH 逐个节点
            QJsonObject oNode = arrNodes.at(j).toObject();                     // 20261031 ZJH 这个节点
            oNode.remove(QStringLiteral("params"));   // 20261031 ZJH 抠掉参数
            oNode.remove(QStringLiteral("recipeUnset"));                       // 20261031 ZJH 抠掉「本配方尚未设定」
            oNode.remove(QLatin1String(kWsTabsKey));  // 20261031 ZJH 抠掉工作区页签
            arrNodes[j] = oNode;                      // 20261031 ZJH 写回节点表
        }
        oFlow.insert(QStringLiteral("nodes"), arrNodes);  // 20261031 ZJH 写回流程
        oSt.insert(QStringLiteral("flow"), oFlow);        // 20261031 ZJH 写回工位
        arrSt[i] = oSt;  // 20261031 ZJH 写回工位段
    }
    o.insert(QStringLiteral("stations"), arrSt);          // 20261031 ZJH 工位段放回
    return o;            // 20261031 ZJH 交回结构 JSON
}
}   // namespace

// 20261031 ZJH 套一条撤销 / 重做快照：只差参数时只写改过的键并热更新，否则按工位粒度换内容
bool Solution::applySnapshotStep(const QJsonObject& from, const QJsonObject& to, bool* pbStructural, QString* pErr) {
    Solution solFrom = *this;                        // 20261025 ZJH 这一步的起点（从自己拷：fromJson 只换内容）
    if (!solFrom.fromJson(from, pErr)) return false;  // 20261025 ZJH 快照读不了：方案不动
    Solution solTo = *this;                          // 20261025 ZJH 这一步的终点（回调跟着拷，整份换时也就不丢）
    if (!solTo.fromJson(to, pErr)) return false;     // 20261031 ZJH 终点快照读不了：方案不动
    bool bStructural = structureJsonOf(solFrom) != structureJsonOf(solTo);   // 20261025 ZJH 这一步改了参数以外的东西没有
    // 20261025 ZJH 只差参数时还要核：这一步没有删掉哪个参数键（热更新只会写值、删不掉运行器里的键）
    for (int i = 0; !bStructural && i < solFrom.stations.size(); ++i) {
        const StationDef& st = solFrom.stations.at(i);      // 20261031 ZJH 起点里的这个工位
        const StationDef* pT = solTo.station(st.strName);   // 20261025 ZJH 结构一样：一定在
        for (const FlowNode& n : st.flow.nodes) {           // 20261031 ZJH 逐个节点
            const FlowNode* pTn = pT ? pT->flow.node(n.strName) : nullptr;  // 20261031 ZJH 终点里的同名节点
            if (!pTn) { bStructural = true; break; }                        // 20261031 ZJH 节点没了：算结构改动
            for (const QString& k : n.params.keys()) {                      // 20261031 ZJH 逐个参数键
                if (!pTn->params.contains(k)) { bStructural = true; break; }  // 20261031 ZJH 有键被删：算结构改动
            }
            if (bStructural) break;  // 20261031 ZJH 已判结构改动：不必再看
        }
    }
    if (bStructural) {               // 20261031 ZJH 结构改动：按工位粒度套
        // 20261025 ZJH P2-b2：按工位粒度套差量——顶层段只换这一步改过的，工位按名字认：这一步删的删、加的按 to 里的前后位置插回、改过的整站换成 to 那份，
        // 别的工位不动（不整份换：之前吞进认得的方案里、还没进栈的改动不会被一起撤掉）
        const QJsonObject oFrom = solFrom.toJson();   // 20261025 ZJH 这一步的起点
        const QJsonObject oTo = solTo.toJson();       // 20261025 ZJH 这一步的终点
        QJsonObject oCur = toJson();                  // 20261025 ZJH 此刻
        const QString strStKey = QStringLiteral("stations");   // 20261025 ZJH 工位段的键（单独按工位合）
        QStringList lstTop = oFrom.keys();            // 20261025 ZJH 顶层段（两边的并集）
        for (const QString& k : oTo.keys()) {         // 20261031 ZJH 终点里的顶层段
            if (!lstTop.contains(k)) lstTop << k;     // 20261031 ZJH 起点没有的也收进来
        }
        for (const QString& k : lstTop) {             // 20261025 ZJH 顶层段：这一步改过的才换
            if (k == strStKey || oFrom.value(k) == oTo.value(k)) continue;  // 20261031 ZJH 工位段另合，没变的段不动
            if (oTo.contains(k)) oCur.insert(k, oTo.value(k));   // 20261025 ZJH 这一步之后有：换成那份
            else oCur.remove(k);                                  // 20261025 ZJH 这一步之后没有（空段不写）：去掉
        }
        const auto fnName = [](const QJsonValue& v) { return v.toObject().value(QStringLiteral("name")).toString(); };   // 20261025 ZJH 工位名
        const auto fnIndexOf = [&fnName](const QJsonArray& arr, const QString& strSt) {   // 20261025 ZJH 按名字找下标（-1 = 没有）
            for (qsizetype i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 逐个工位
                // 20261031 ZJH 名字相同：交回下标
                if (fnName(arr.at(i)) == strSt) return static_cast<int>(i);
            }
            return -1;  // 20261031 ZJH 没有这个工位
        };
        const QJsonArray arrFrom = oFrom.value(strStKey).toArray();   // 20261025 ZJH 起点的工位
        const QJsonArray arrTo = oTo.value(strStKey).toArray();       // 20261025 ZJH 终点的工位
        QJsonArray arrCur = oCur.value(strStKey).toArray();           // 20261025 ZJH 此刻的工位（在它上面改）
        for (const QJsonValue& v : arrFrom) {         // 20261025 ZJH 这一步删掉的：此刻还在就删
            const QString strSt = fnName(v);                  // 20261025 ZJH 起点里的这个工位
            if (fnIndexOf(arrTo, strSt) >= 0) continue;        // 20261025 ZJH 终点里还在：不是这一步删的
            const int nCur = fnIndexOf(arrCur, strSt);         // 20261025 ZJH 此刻在哪
            if (nCur >= 0) arrCur.removeAt(nCur);              // 20261025 ZJH 还在就删
        }
        for (int i = 0; i < arrTo.size(); ++i) {      // 20261025 ZJH 这一步改过的换成 to 那份、加的插回
            const QString strSt = fnName(arrTo.at(i));          // 20261025 ZJH 终点里的这个工位
            const int nFrom = fnIndexOf(arrFrom, strSt);         // 20261025 ZJH 起点里有没有
            const int nCur = fnIndexOf(arrCur, strSt);           // 20261025 ZJH 此刻在哪
            if (nFrom >= 0) {                         // 20261025 ZJH 两边都有：变了才换（此刻已经没有就算了）
                // 20261031 ZJH 起点与终点不同、且此刻还在：换成终点那份
                if (arrFrom.at(nFrom) != arrTo.at(i) && nCur >= 0) arrCur[nCur] = arrTo.at(i);
                continue;
            }
            if (nCur >= 0) {                          // 20261025 ZJH 这一步加的、此刻已经有同名的：换成 to 那份
                arrCur[nCur] = arrTo.at(i);           // 20261031 ZJH 换成终点那份
                continue;
            }
            int nInsert = 0;                          // 20261025 ZJH 插在 to 里它前面那个（此刻还在的）工位之后；都不在就插最前
            // 20261031 ZJH 往前找终点里排在它前面、此刻还在的工位
            for (int j = i - 1; j >= 0; --j) {
                const int nPrev = fnIndexOf(arrCur, fnName(arrTo.at(j)));   // 20261025 ZJH 终点里排在它前面的那个，此刻在哪
                if (nPrev >= 0) { nInsert = nPrev + 1; break; }              // 20261025 ZJH 找到了：插在它后面
            }
            arrCur.insert(nInsert, arrTo.at(i));   // 20261025 ZJH 插回
        }
        oCur.insert(strStKey, arrCur);             // 20261025 ZJH 合好的工位段放回去
        Solution target = *this;                      // 20261025 ZJH 从自己拷（回调跟着拷）
        if (!target.fromJson(oCur, pErr)) return false;   // 20261025 ZJH 合不成（不该发生）：方案不动
        // 20261025 ZJH 工作区页签不进栈：换成此刻的（还原旧快照不能把之后加的页签一起撤掉）。
        // 评审 6：此刻没有的工位（撤回删掉的工位）留快照里那份——结构步的快照带页签（stepSnapshot），放回来的工位页签也回来
        for (StationDef& st : target.stations) {
            const StationDef* pCur = station(st.strName);  // 20261031 ZJH 此刻方案里的同名工位
            if (!pCur) continue;  // 20261031 ZJH 此刻没有：留快照里的页签
            for (FlowNode& n : st.flow.nodes) {            // 20261031 ZJH 逐个节点
                // 20261031 ZJH 此刻方案里的同名节点
                const FlowNode* pCurNode = pCur ? pCur->flow.node(n.strName) : nullptr;
                // 20261031 ZJH 此刻的页签，节点不在时为未定义
                const QJsonValue v = pCurNode ? pCurNode->extra.value(QLatin1String(kWsTabsKey)) : QJsonValue(QJsonValue::Undefined);
                if (v.isUndefined()) n.extra.remove(QLatin1String(kWsTabsKey));  // 20261031 ZJH 此刻没有页签：去掉
                else n.extra.insert(QLatin1String(kWsTabsKey), v);               // 20261031 ZJH 此刻有：换成此刻的
            }
        }
        *this = target;   // 20261025 ZJH 换上（回调是 target 从自己拷来的那一份）
    } else {              // 20261031 ZJH 只差参数：逐节点只改这一步改过的键
        for (const StationDef& stTo : solTo.stations) {   // 20261025 ZJH 逐节点：只改这一步改过的键
            // 20261031 ZJH 起点里的同名工位（结构相同时一定在）
            const StationDef* pFromSt = solFrom.station(stTo.strName);
            StationDef* pCurSt = nullptr;   // 20261025 ZJH 此刻方案里的这个工位
            for (StationDef& stCur : stations) {          // 20261031 ZJH 在此刻方案里按名字找
                if (stCur.strName == stTo.strName) { pCurSt = &stCur; break; }  // 20261031 ZJH 找到就记下
            }
            if (!pCurSt) continue;   // 20261025 ZJH 此刻已经没有这个工位：没东西可改
            for (const FlowNode& nTo : stTo.flow.nodes) {                       // 20261031 ZJH 逐个终点节点
                // 20261031 ZJH 起点里的同名节点
                const FlowNode* pFromNode = pFromSt->flow.node(nTo.strName);
                FlowNode* pCurNode = nullptr;   // 20261025 ZJH 此刻方案里的这个节点
                for (FlowNode& nCur : pCurSt->flow.nodes) {                     // 20261031 ZJH 在此刻工位里按名字找
                    if (nCur.strName == nTo.strName) { pCurNode = &nCur; break; }  // 20261031 ZJH 找到就记下
                }
                if (!pCurNode) continue;   // 20261025 ZJH 节点已经不在：跳过
                QVariantMap mapNew;   // 20261025 ZJH 这一步改了的键与要写的值
                for (const QString& k : nTo.params.keys()) {  // 20261031 ZJH 逐个终点参数键
                    // 20261031 ZJH 起点没有或值不同：这一步改过
                    if (!pFromNode->params.contains(k) || pFromNode->params.value(k) != nTo.params.value(k)) mapNew.insert(k, nTo.params.value(k));
                }
                // 20261031 ZJH 改过的键写进此刻的节点
                for (auto it = mapNew.cbegin(); it != mapNew.cend(); ++it) pCurNode->params.set(it.key(), it.value());
                // 20261025 ZJH 附加键（「本配方尚未设定」这类）：这一步改过的跟着走；页签不算
                QStringList lstExtraKeys = nTo.extra.keys();
                for (const QString& k : pFromNode->extra.keys()) {  // 20261031 ZJH 起点的附加键
                    if (!lstExtraKeys.contains(k)) lstExtraKeys << k;  // 20261031 ZJH 终点没有的也收进来
                }
                for (const QString& k : lstExtraKeys) {                // 20261031 ZJH 逐个附加键
                    if (k == QLatin1String(kWsTabsKey)) continue;      // 20261031 ZJH 页签不进栈：不碰
                    const QJsonValue vTo = nTo.extra.value(k);        // 20261031 ZJH 终点里的值
                    if (pFromNode->extra.value(k) == vTo) continue;   // 20261025 ZJH 这一步没碰
                    if (vTo.isUndefined()) pCurNode->extra.remove(k);  // 20261031 ZJH 终点没有：去掉
                    else pCurNode->extra.insert(k, vTo);               // 20261031 ZJH 终点有：换上
                }
                if (mapNew.isEmpty()) continue;                        // 20261031 ZJH 没有参数改动：不必热更新
                if (m_paramsChanged) {  // 20261031 ZJH 接了批量回调
                    m_paramsChanged(pCurSt->strName, pCurNode->strName, mapNew);   // 20261025 ZJH 批量热更新（同 setParams）
                } else if (m_paramChanged) {  // 20261031 ZJH 只接了单键回调：逐键调
                    // 20261031 ZJH 逐键热更新
                    for (auto it = mapNew.cbegin(); it != mapNew.cend(); ++it) m_paramChanged(pCurSt->strName, pCurNode->strName, it.key(), it.value());
                }
            }
        }
    }
    m_bDirty = true;   // 20261025 ZJH 置脏（换回来的内容还没存）
    if (pbStructural) *pbStructural = bStructural;  // 20261031 ZJH 告诉调用方是不是结构改动
    return true;       // 20261031 ZJH 套用成功
}

// 20261031 ZJH 换成另一份方案的内容，回调保留本对象的
void Solution::replaceContent(Solution other) {
    other.m_paramChanged = std::move(m_paramChanged);     // 20261025 ZJH 回调留本对象的
    other.m_paramsChanged = std::move(m_paramsChanged);   // 20261031 ZJH 批量参数回调
    other.m_flowChanged = std::move(m_flowChanged);       // 20261031 ZJH 流程替换回调
    other.m_exposesChanged = std::move(m_exposesChanged);  // 20261031 ZJH 开放标记改动的回调
    *this = std::move(other);                             // 20261025 ZJH 内容（含脏标记）换成那一份
}

// 20261031 ZJH 工位名合不合法：空、非法字符、点结尾、设备保留名都不行
QString Solution::stationNameProblem(const QString& strTrimmedName) {
    if (strTrimmedName.isEmpty()) return QCoreApplication::translate("Solution", "工位名不能为空");   // 20261024 ZJH 空
    static const QString s_strBad = QStringLiteral("/\\:*?\"<>|");   // 20261024 ZJH Windows 文件名非法字符（工位名还要当资产 / 版本库目录名）
    for (const QChar ch : strTrimmedName) {   // 20261024 ZJH 逐字看（控制字符也不行）
        if (s_strBad.contains(ch) || ch.unicode() < 0x20) {          // 20261031 ZJH 非法字符或控制字符
            return QCoreApplication::translate("Solution", "工位名不能含 %1（工位名还要当目录名）").arg(QStringLiteral("/ \\ : * ? \" < > |"));   // i18n: skip（字符表）
        }
    }
    // 20261024 ZJH 评审 7：结尾的点 Windows 会吃掉（「A.」与「A」落进同一个目录）；设备保留名（CON、NUL、COM1……）建不出目录
    if (strTrimmedName.endsWith(QLatin1Char('.'))) return QCoreApplication::translate("Solution", "工位名不能以「.」结尾（工位名还要当目录名）");
    static const QStringList s_lstReserved = {QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),  // 20261031 ZJH Windows 的设备保留名
                                              QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"), QStringLiteral("COM4"), QStringLiteral("COM5"),
                                              QStringLiteral("COM6"), QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"),
                                              QStringLiteral("LPT1"), QStringLiteral("LPT2"), QStringLiteral("LPT3"), QStringLiteral("LPT4"), QStringLiteral("LPT5"),
                                              QStringLiteral("LPT6"), QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")};   // i18n: skip（设备名）
    const QString strStem = strTrimmedName.section(QLatin1Char('.'), 0, 0);   // 20261024 ZJH 「NUL.txt」也是设备名
    for (const QString& r : s_lstReserved) {  // 20261031 ZJH 逐个保留名比（不分大小写）
        // 20261031 ZJH 撞上保留名
        if (strStem.compare(r, Qt::CaseInsensitive) == 0) return QCoreApplication::translate("Solution", "「%1」是 Windows 的设备保留名，不能当工位名").arg(strTrimmedName);
    }
    return QString();   // 20261024 ZJH 合法
}

// 20261031 ZJH 普通工位改名：核名字与占用，一起改触发目标与对位配置
bool Solution::renameStation(const QString& strOld, const QString& strNew, QString* pErr) {
    // 20261024 ZJH 名字先抄一份——调用方可能传 sol.stations.at(i).strName，换掉工位表之后那个引用就悬空了（同 removeStation）
    const QString strFrom = strOld;
    const QString strTo = strNew.trimmed();   // 20261024 ZJH 新名去首尾空白
    int nAt = -1;   // 20261024 ZJH 要改的那个在工位表里的下标
    for (int i = 0; i < stations.size(); ++i) {                      // 20261031 ZJH 逐个工位
        if (stations.at(i).strName == strFrom) { nAt = i; break; }   // 20261024 ZJH 按名字找（读文件时的口径：区分大小写）
    }
    if (nAt < 0) return refuse(pErr, QCoreApplication::translate("Solution", "方案里没有工位「%1」").arg(strFrom));   // 20261024 ZJH 没有
    if (strTo == strFrom) return true;   // 20261024 ZJH 名字没变：什么都不做（不置脏、不记审计）
    if (const QString strWhy = stationNameProblem(strTo); !strWhy.isEmpty()) return refuse(pErr, strWhy);   // 20261024 ZJH 名字不合法
    for (int i = 0; i < stations.size(); ++i) {   // 20261024 ZJH 撞别的工位（不分大小写；只改大小写时撞的是自己，放行）
        if (i != nAt && stations.at(i).strName.compare(strTo, Qt::CaseInsensitive) == 0) {                  // 20261031 ZJH 别的工位不分大小写同名
            // 20261031 ZJH 撞名：拒
            return refuse(pErr, QCoreApplication::translate("Solution", "方案里已有工位「%1」：换个名字").arg(stations.at(i).strName));
        }
    }
    const StationDef& d = stations.at(nAt);   // 20261024 ZJH 要改名的工位
    // 20261024 ZJH 装配工位的名字建好就锁着：位置工位、主干、卡槽都按「装配工位名·位置名」推导再按推导名查找（R8）
    if (isAssemblyStation(d)) {
        // 20261031 ZJH 装配工位：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "「%1」是装配工位：名字建好就定了（它的位置工位、主干都按它推导），不能改").arg(strFrom));
    }
    if (const QString strOwner = assemblyOwnerOf(d); !strOwner.isEmpty()) {   // 20261024 ZJH 装配工位的位置 / 记录工位
        // 20261031 ZJH 装配工位的位置 / 记录工位：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "「%1」属于装配工位「%2」：名字由装配工位推导，不能单独改").arg(strFrom, strOwner));
    }
    // 20261024 ZJH 用户 10-24 拍板「先拒绝」：主从之间按工位名派活，只改主机这边，从机就收不到这个工位的活了
    if (d.strExecutor != QStringLiteral("local")) {
        // 20261031 ZJH 从机执行的工位：拒
        return refuse(pErr, QCoreApplication::translate("Solution", "「%1」由从机「%2」执行：主从之间按工位名派活，先在主从设置里把它收回本机再改名（跨机改名还没做）")
                                .arg(strFrom, d.strExecutor));
    }
    // 20261024 ZJH 新名正被当目标（那个目标原来不在）：改成它会把别人的触发 / 对位悄悄接到这个工位上
    for (const StationDef& o : stations) {
        for (const FlowNode& n : o.flow.nodes) {  // 20261031 ZJH 逐个节点
            // 20261031 ZJH 不是触发工位或目标不是新名：跳过
            if (n.strType != QLatin1String(kTriggerStationType) || n.params.value(QStringLiteral("target")).toString().trimmed() != strTo) continue;
            // 20261031 ZJH 有触发工位已把新名当目标：拒
            return refuse(pErr, QCoreApplication::translate("Solution", "工位「%1」的「%2」已经把「%3」当目标（那个工位原来不在）：改成这个名字会把它悄悄接上——先改掉那个目标")
                                    .arg(o.strName, n.strName, strTo));
        }
    }
    if (const QString strBv = alignUserOf(align, strTo); !strBv.isEmpty()) {  // 20261031 ZJH 对位配置里已有拍照位置指着新名
        // 20261031 ZJH 拒：先改掉对位配置
        return refuse(pErr, QCoreApplication::translate("Solution", "对位工位「%1」的拍照位置已经指着「%2」（那个工位原来不在）：改成这个名字会把它悄悄接上——先在对位配置里改掉")
                                .arg(strBv, strTo));
    }
    // 20261024 ZJH 在副本上换名：工位名、别的工位触发工位节点的目标、对位配置的拍照位置。
    // 改名是一致的换名，方案原有的问题换了名照样在——不跑按身份键的新旧比对（键里含工位名，旧问题会被误判成这次带进来的）
    QVector<StationDef> vecAfter = stations;   // 20261024 ZJH 工位表副本
    vecAfter[nAt].strName = strTo;              // 20261024 ZJH 换名
    int nTargets = 0;                           // 20261024 ZJH 改了几个触发目标（审计用）
    for (StationDef& o : vecAfter) {            // 20261031 ZJH 逐个工位副本
        for (FlowNode& n : o.flow.nodes) {      // 20261031 ZJH 逐个节点
            // 20261031 ZJH 不是指向旧名的触发工位：跳过
            if (n.strType != QLatin1String(kTriggerStationType) || n.params.value(QStringLiteral("target")).toString().trimmed() != strFrom) continue;
            n.params.set(QStringLiteral("target"), strTo);   // 20261024 ZJH 触发目标跟着换
            ++nTargets;  // 20261031 ZJH 记一个改了的目标
        }
    }
    const QJsonObject alignAfter = alignWithStationRenamed(align, strFrom, strTo);   // 20261024 ZJH 对位配置跟着换
    stations = vecAfter;     // 20261024 ZJH 生效
    align = alignAfter;      // 20261031 ZJH 对位配置生效
    m_bDirty = true;         // 20261024 ZJH 置脏
    foundation::Audit::record(QStringLiteral("工位改名/%1").arg(strFrom), strFrom,   // i18n: skip（审计照旧中文）
                              nTargets > 0 ? QStringLiteral("%1（%2 个触发目标跟着改）").arg(strTo, QString::number(nTargets)) : strTo);   // i18n: skip
    return true;   // 20261024 ZJH 成功
}

// 20261031 ZJH 新检测工位的缺省样子：每台相机一个图像源节点、连续触发、本机执行
StationDef Solution::makeInspectionStation(const QString& strName, const QStringList& lstCameras) {
    StationDef d;                                  // 20261023 ZJH P2-a1 新检测工位
    d.strName = strName;                           // 20261023 ZJH 名字（addStation 再去空白、查重）
    d.strExecutor = QStringLiteral("local");       // 20261023 ZJH 本机跑
    d.lstCameras = lstCameras;                     // 20261023 ZJH 绑定的相机（20261026 ZJH P2-c1 起每台都拍：一次触发凑齐每台一帧）
    d.trigger = TriggerMode::Continuous;           // 20261023 ZJH 连续采集（现场先看图，触发方式在图像源里改）
    FlowNode src;                                  // 20261023 ZJH 一个图像源
    src.strName = QStringLiteral("图像源");        // 20261023 ZJH 同工具显示名（编辑器插入时的缺省名）  // i18n: skip（节点名是方案里的键）
    src.strType = QStringLiteral("ImageSource");   // 20261023 ZJH 类型名
    d.flow.nodes.push_back(src);                   // 20261023 ZJH 参数留空 = 规格缺省（相机采集、读第一台）
    // 20261026 ZJH P2-c4（设计 2026-10-26-quartz-p2c-multicam-design「c4」）：第二台起每台再一个图像源（「图像源 2」「图像源 3」…，「相机」= 那一台）——
    // 新建的多相机工位打开就看得见每台的图，不用自己再插图像源、再填相机名。名字带空格：与编辑器插入重名时的去重同一个写法（FlowCanvasModel「%1 %2」）。
    // 相机名去首尾空白、空名与重名只算一台（同 stationTriggerCameras / cleanCameraNames 的口径；lstCameras 原样留着，去重交给运行时那一处）
    QStringList lstSeen;   // 20261026 ZJH 已经有图像源的相机（去过空白）
    for (const QString& strRaw : lstCameras) {   // 20261026 ZJH 按方案里的顺序，边界 = 相机数
        const QString strCam = strRaw.trimmed();   // 20261026 ZJH 去首尾空白（图像源读回参数时同样 trim）
        if (strCam.isEmpty() || lstSeen.contains(strCam)) continue;   // 20261026 ZJH 空名 / 重名不算
        lstSeen << strCam;                                            // 20261026 ZJH 记下
        if (lstSeen.size() == 1) continue;                            // 20261026 ZJH 第一台用上面那个（参数留空 = 第一台）
        FlowNode more;                                                // 20261026 ZJH 这一台的图像源
        more.strName = QStringLiteral("图像源 %1").arg(lstSeen.size());   // 20261026 ZJH 图像源 2、图像源 3…  // i18n: skip（节点名是方案里的键）
        more.strType = QStringLiteral("ImageSource");                 // 20261026 ZJH 类型名
        more.params.set(QStringLiteral("camera"), strCam);            // 20261026 ZJH 读这一台
        d.flow.nodes.push_back(more);                                 // 20261026 ZJH 收进流程
    }
    return d;                                      // 20261023 ZJH 交回
}

// 20261031 ZJH 触发工位换上这组参数后会不会带进新的触发问题
bool Solution::triggerParamsAcceptable(const QString& strStation, const QString& strNode, const abi::ParamSet& params, QString* pErr) const {
    const StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    const FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;                 // 20261031 ZJH 节点，工位不在时为空
    if (!pNode || pNode->strType != QLatin1String(kTriggerStationType)) return true;   // 20261011 ZJH 不是触发工位：不管
    QVector<StationDef> vecPreview = stations;   // 20261011 ZJH 工位表副本上换参数
    for (StationDef& d : vecPreview) {           // 20261031 ZJH 在副本里找到这个工位
        if (d.strName != strStation) continue;   // 20261031 ZJH 不是这个工位
        if (FlowNode* p = d.flow.node(strNode)) p->params = params;          // 20261031 ZJH 找到节点就换上新参数
    }
    const QString strNew = newStationTriggerProblem(stations, vecPreview);   // 20261011 ZJH Q2d 评审 A-I1：按身份键比新旧
    if (strNew.isEmpty()) return true;   // 20261011 ZJH 没带进新问题
    if (pErr) *pErr = strNew;            // 20261031 ZJH 说明带进了什么问题
    return false;                        // 20261031 ZJH 不接受
}

// 20261023 ZJH P2-a1 评审 A-2：收全部问题（原来见第一条就交回）。新增工位要比「改后有、改前没有」——只比第一条，新问题会被排在前面的旧问题盖住
QStringList Solution::bindingProblems() const {
    QStringList lst;   // 20261023 ZJH P2-a1 全部问题（顺序同原来的判定顺序：第一条就是 bindingProblem 交回的那条）
    const QStringList lstIo = ioDeviceNames();   // 20260929 ZJH M9 C6b：IO 触发、结果信号、塔灯都要指到这里有的设备
    // 20261031 ZJH 塔灯指的 IO 设备
    const QString strTower = io.value(QStringLiteral("tower")).toObject().value(QStringLiteral("device")).toString();
    // 20261031 ZJH 塔灯设备不在方案里
    if (!strTower.isEmpty() && !lstIo.contains(strTower)) lst << QCoreApplication::translate("Solution", "塔灯指的 IO 设备 %1 不在方案的 IO 设备里").arg(strTower);
    for (const StationDef& d : stations) {       // 20261031 ZJH 逐个工位
        if (d.strExecutor != QStringLiteral("local")) continue;  // 20261031 ZJH 只看本机执行的
        // 20261013 ZJH Q10a-T4 硬触发同步：同步线的设备要在方案里
        // 20261014 ZJH Q10a 评审 B-I8 / A-M4：文件来源的硬触发同步工位与装配同口径——装配按节拍器出帧（同软触发），不拒（离线调试把位置工位换成文件夹很常见；
        // 原来这里拒、装配不拒，设备窗口改任何一格都被这一条挡住）
        if (d.trigger == TriggerMode::HwSync && !lstIo.contains(d.strSyncDevice))
            lst << QCoreApplication::translate("Solution", "工位 %1：硬触发同步指的 IO 设备 %2 不在方案的 IO 设备里").arg(d.strName, d.strSyncDevice);
        // 20261031 ZJH IO 触发的设备不在方案里
        if (d.trigger == TriggerMode::Io && !lstIo.contains(d.strIoDevice))
            lst << QCoreApplication::translate("Solution", "工位 %1：IO 触发指的 IO 设备 %2 不在方案的 IO 设备里").arg(d.strName, d.strIoDevice);
        // 20261031 ZJH 结果信号的设备不在方案里
        if (!d.strOutputDevice.isEmpty() && !lstIo.contains(d.strOutputDevice))
            lst << QCoreApplication::translate("Solution", "工位 %1：结果信号指的 IO 设备 %2 不在方案的 IO 设备里").arg(d.strName, d.strOutputDevice);
        // 20261031 ZJH 通信触发还没接上
        if (d.trigger == TriggerMode::Comm) lst << QCoreApplication::translate("Solution", "工位 %1：通信触发还没接上（M4-T4），先用软触发或硬触发").arg(d.strName);
        // 20261031 ZJH 文件 / 文件夹来源不能硬触发
        if (d.trigger == TriggerMode::Hardware && frameSourceOf(d).kind != FrameSourceKind::Camera)
            lst << QCoreApplication::translate("Solution", "工位 %1：图像来源是文件 / 文件夹，没有相机，不支持硬触发").arg(d.strName);
    }
    // 20260929 ZJH M9 C6c：多帧采集——一次触发拍一组，只许等外部触发的相机来源工位；这台相机不许别的工位共用（逐帧改参会搅乱它们）；光源设备要在方案里
    for (const StationDef& d : stations) {
        if (d.strExecutor != QStringLiteral("local") || d.vecCaptureSteps.isEmpty()) continue;  // 20261031 ZJH 只看本机、配了多帧采集的
        // 20261031 ZJH 多帧采集只能用在等外部触发的工位
        if (!waitsForTrigger(d.trigger)) lst << QCoreApplication::translate("Solution", "工位 %1：多帧采集只能用在软触发 / IO 触发工位（一次触发拍一组）").arg(d.strName);
        // 20261031 ZJH 文件来源不能多帧采集
        if (frameSourceOf(d).kind != FrameSourceKind::Camera) lst << QCoreApplication::translate("Solution", "工位 %1：图像来源是文件 / 文件夹，不能多帧采集").arg(d.strName);
        for (const StationDef& other : stations) {  // 20261031 ZJH 别的工位
            // 20261031 ZJH 跳过自己、非本机、非相机来源的
            if (&other == &d || other.strExecutor != QStringLiteral("local") || frameSourceOf(other).kind != FrameSourceKind::Camera) continue;
            for (const QString& strCam : d.lstCameras) {  // 20261031 ZJH 本工位的每台相机
                // 20261031 ZJH 被别的工位共用着：报
                if (other.lstCameras.contains(strCam))
                    lst << QCoreApplication::translate("Solution", "工位 %1：多帧采集的相机 %2 还被工位 %3 用着（逐帧改参会搅乱它）").arg(d.strName, strCam, other.strName);
            }
        }
        for (const CaptureStep& step : d.vecCaptureSteps) {  // 20261031 ZJH 逐步
            for (auto it = step.mapLights.constBegin(); it != step.mapLights.constEnd(); ++it) {  // 20261031 ZJH 这一步的每路光源
                // 20261031 ZJH 光源键冒号前面是设备名
                const QString strDev = it.key().left(it.key().lastIndexOf(QLatin1Char(':')));
                // 20261031 ZJH 光源设备不在方案里
                if (!lstIo.contains(strDev)) lst << QCoreApplication::translate("Solution", "工位 %1：多帧采集的光源设备 %2 不在方案的 IO 设备里").arg(d.strName, strDev);
            }
        }
    }
    QMap<QString, const StationDef*> mapFirst;   // 相机名 → 第一个用它的相机来源工位
    for (const StationDef& d : stations) {       // 20261031 ZJH 逐个工位
        if (d.strExecutor != QStringLiteral("local") || frameSourceOf(d).kind != FrameSourceKind::Camera) continue;   // 文件来源工位不开相机
        for (const QString& strCam : d.lstCameras) {  // 20261031 ZJH 这个工位的每台相机
            const StationDef* pFirst = mapFirst.value(strCam, nullptr);             // 20261031 ZJH 第一个用它的工位
            if (!pFirst) { mapFirst.insert(strCam, &d); continue; }                 // 20261031 ZJH 还没有：记下这个工位
            if (triggerSourceOf(pFirst->trigger) != triggerSourceOf(d.trigger)) {   // 与 build 同口径：比触发源
                // 20261031 ZJH 报：触发模式不同的工位共用相机
                lst << QCoreApplication::translate("Solution", "相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5）")
                    .arg(strCam, pFirst->strName, QLatin1String(triggerModeName(pFirst->trigger)), d.strName, QLatin1String(triggerModeName(d.trigger)));
            }
            // build 不拦、但相机只有一份的两项：硬触发的边沿、非连续模式的延时
            // 20261014 ZJH Q10a 评审 B-I9 / A-M3：按触发源判——硬触发同步的相机也在硬触发模式、也下发边沿
            const bool bEdgeDiff = triggerSourceOf(d.trigger) == abi::TriggerSource::Hardware && pFirst->strTriggerActivation != d.strTriggerActivation;
            // 20261031 ZJH 非连续模式时延时不同
            const bool bDelayDiff = d.trigger != TriggerMode::Continuous && pFirst->nTriggerDelayUs != d.nTriggerDelayUs;
            if (bEdgeDiff || bDelayDiff) {  // 20261031 ZJH 边沿或延时不同
                // 20261031 ZJH 报：触发设置不同的工位共用相机
                lst << QCoreApplication::translate("Solution", "相机 %1 被触发边沿 / 延时不同的工位共用（工位 %2 与工位 %3）：相机只有一份触发设置")
                    .arg(strCam, pFirst->strName, d.strName);
            }
        }
    }
    // 20261011 ZJH Q2d：触发工位（设备窗口改了目标工位的触发方式、换了相机……都要再过一遍）
    for (const TriggerProblem& tp : stationTriggerProblemsOf(stations)) lst << tp.strText;   // 20261023 ZJH P2-a1 全部触发工位问题
    return lst;   // 20261023 ZJH P2-a1 交回全部
}

// 20261031 ZJH 绑定的第一条问题，没有问题交回空
QString Solution::bindingProblem() const {
    const QStringList lst = bindingProblems();        // 20261023 ZJH P2-a1 全部问题
    return lst.isEmpty() ? QString() : lst.first();   // 20261023 ZJH 第一条（与原来逐条早退的结果相同）
}
}

namespace quartz::vision {
namespace {
// 20260929 ZJH M9 C4b：这个相机名是否已被占用——cameras 段里有，或被某工位引用着（没写进 cameras 段的名字装配时按缺省模拟相机建，同样是占用）
bool cameraNameTaken(const Solution& sol, const QString& strCamera) {
    if (sol.cameras.contains(strCamera)) return true;  // 20261031 ZJH 相机段里有
    // 20261031 ZJH 被某工位引用着
    for (const StationDef& d : sol.stations) if (d.lstCameras.contains(strCamera)) return true;
    return false;  // 20261031 ZJH 没被占用
}
}

// 20261031 ZJH 往相机段加一台相机，名字空、品牌空或已占用都拒绝
bool Solution::addCamera(const QString& strCamera, const QString& strBrand, const QString& strSerial, QString* pErr) {
    // 20261031 ZJH 名字空：拒
    if (strCamera.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名为空"); return false; }
    // 20261031 ZJH 品牌空：拒
    if (strBrand.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机 %1 缺品牌").arg(strCamera); return false; }
    // 20261031 ZJH 名字已占用：拒
    if (cameraNameTaken(*this, strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名 %1 已被占用").arg(strCamera); return false; }
    QJsonObject cam;  // 20261031 ZJH 这台相机的配置
    cam.insert(QStringLiteral("brand"), strBrand);  // 20261031 ZJH 品牌
    if (!strSerial.isEmpty()) cam.insert(QStringLiteral("serial"), strSerial);   // 序列号空 = 打开时取第一台（插件口径）
    cameras.insert(strCamera, cam);                 // 20261031 ZJH 写进相机段
    m_bDirty = true;  // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：添加相机
    foundation::Audit::record(QStringLiteral("添加相机 %1").arg(strCamera), QStringLiteral("（无）"),
                              strSerial.isEmpty() ? strBrand : QStringLiteral("%1 %2").arg(strBrand, strSerial));
    return true;      // 20261031 ZJH 加成
}

// 20261031 ZJH 起一个没被占用的相机名：前缀加序号
QString Solution::freeCameraName(const QString& strPrefix) const {
    for (int n = 1; n < 10000; ++n) {   // 一台机器上不会有上万台相机：上限只是防死循环
        const QString strCandidate = strPrefix + QString::number(n);   // 候选名
        if (!cameraNameTaken(*this, strCandidate)) return strCandidate;  // 20261031 ZJH 没被占用：就用它
    }
    return QString();  // 20261031 ZJH 都被占了（不会发生）
}
}

namespace quartz::vision {

namespace {
// 20260929 ZJH M9 C6d：审计里的摘要（旧 → 新），给人看的
QString ioTriggerText(const QString& strDevice, int nLine, const QString& strEdge) {
    // 20261031 ZJH 设备、线号与沿拼成一句
    return QStringLiteral("%1 线 %2 %3").arg(strDevice.isEmpty() ? QStringLiteral("（无设备）") : strDevice).arg(nLine)
        .arg(strEdge == QStringLiteral("FallingEdge") ? QStringLiteral("下降沿") : QStringLiteral("上升沿"));
}
// 20261031 ZJH 结果输出设置拼成一句
QString outputsText(const QString& strDevice, int nOkLine, int nNgLine, int nPulseMs) {
    if (strDevice.isEmpty()) return QStringLiteral("（不出结果信号）");  // 20261031 ZJH 没设备：不出结果信号
    // 20261031 ZJH 设备、OK 线、NG 线、脉冲宽度
    return QStringLiteral("%1 OK 线 %2 / NG 线 %3 · %4 ms").arg(strDevice).arg(nOkLine).arg(nNgLine).arg(nPulseMs);
}
}

// 20260929 ZJH M9 C6d：见头文件。三项一起比、一起记一条审计
bool Solution::setStationIoTrigger(const QString& strStation, const QString& strDevice, int nLine, const QString& strEdge, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 20261031 ZJH 线号为负：拒
    if (nLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "IO 输入线不得为负（当前 %1）").arg(nLine); return false; }
    if (strEdge != QStringLiteral("RisingEdge") && strEdge != QStringLiteral("FallingEdge")) {  // 20261031 ZJH 沿只认两种
        // 20261031 ZJH 说清只认哪两种
        if (pErr) *pErr = QCoreApplication::translate("Solution", "IO 触发沿只认 RisingEdge / FallingEdge（当前 %1）").arg(strEdge);
        return false;  // 20261031 ZJH 拒
    }
    if (pDef->strIoDevice == strDevice && pDef->nIoLine == nLine && pDef->strIoEdge == strEdge) return true;   // 没变
    const QString strOld = ioTriggerText(pDef->strIoDevice, pDef->nIoLine, pDef->strIoEdge);                   // 20261031 ZJH 旧设置的摘要（审计的「从」）
    pDef->strIoDevice = strDevice;  // 20261031 ZJH 设备
    pDef->nIoLine = nLine;          // 20261031 ZJH 输入线
    pDef->strIoEdge = strEdge;      // 20261031 ZJH 沿
    m_bDirty = true;                // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("工位 IO 触发 %1").arg(strStation), strOld, ioTriggerText(strDevice, nLine, strEdge));
    return true;                    // 20261031 ZJH 改成
}

// 20260929 ZJH M9 C6d：见头文件。设备为空 = 不出结果信号（存盘不写 outputs 段）；四项一起比、一起记一条审计
bool Solution::setStationOutputs(const QString& strStation, const QString& strDevice, int nOkLine, int nNgLine, int nPulseMs, QString* pErr) {
    StationDef* pDef = station(strStation);  // 20261031 ZJH 工位
    // 20261031 ZJH 工位不存在：拒
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    if (nOkLine < -1 || nNgLine < -1) {      // 20261031 ZJH 线号只认 -1 或非负
        // 20261031 ZJH 说清线号规则
        if (pErr) *pErr = QCoreApplication::translate("Solution", "结果输出线只认 -1（不接）或非负（当前 OK %1 / NG %2）").arg(nOkLine).arg(nNgLine);
        return false;                        // 20261031 ZJH 拒
    }
    // 20261031 ZJH 脉冲宽度必须大于 0
    if (nPulseMs <= 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "结果脉冲宽度要大于 0 ms（当前 %1）").arg(nPulseMs); return false; }
    if (pDef->strOutputDevice == strDevice && pDef->nOkLine == nOkLine && pDef->nNgLine == nNgLine && pDef->nOutputPulseMs == nPulseMs) return true;   // 没变
    // 20261031 ZJH 旧设置的摘要（审计的「从」）
    const QString strOld = outputsText(pDef->strOutputDevice, pDef->nOkLine, pDef->nNgLine, pDef->nOutputPulseMs);
    pDef->strOutputDevice = strDevice;  // 20261031 ZJH 设备
    pDef->nOkLine = nOkLine;            // 20261031 ZJH OK 线
    pDef->nNgLine = nNgLine;            // 20261031 ZJH NG 线
    pDef->nOutputPulseMs = nPulseMs;    // 20261031 ZJH 脉冲宽度
    m_bDirty = true;                    // 20261031 ZJH 置脏
    // 20261031 ZJH 审计：旧到新
    foundation::Audit::record(QStringLiteral("工位结果输出 %1").arg(strStation), strOld, outputsText(strDevice, nOkLine, nNgLine, nPulseMs));
    return true;                        // 20261031 ZJH 改成
}

}
