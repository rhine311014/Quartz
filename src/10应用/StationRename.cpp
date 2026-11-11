// 20261024 ZJH P2-a5 工位改名的盘上那一层（见头文件）
#include "StationRename.h"

#include "AtomicFile.h"          // foundation::writeFileAtomic：文件原子写、留 .bak
#include "CalibWizardLogic.h"    // ui::calibFileFor：标定文件名（与标定向导存盘同一口径）
#include "LayoutSet.h"           // ui::LayoutSet::pathForRecipe：每份配方的界面布局文件
#include "Logger.h"              // QZ_LOGW：退回时某一步没退成
#include "TemplateVersions.h"    // vision::versionStoreSegment：版本库目录名
#include "TreeNoFollow.h"        // 20261029 ZJH 审核 A6-2：收回源不钻联接点（removeTreeNoFollow）、拷 / 比对前核链接（firstLinkInTree）；20261031 ZJH 审核 P3e：已下沉到 00工程底座（foundation::）
#include "TriggerStationTool.h"  // vision::kTriggerStationType：触发工位节点

#include <QCoreApplication>   // 界面文字翻译
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QUuid>

#include <algorithm>

namespace quartz::app {

namespace {

// 20261024 ZJH 写原因、交回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261024 ZJH 写出原因
    return false;               // 20261024 ZJH 失败
}

// 20261024 ZJH 相对路径规整：去空白、去结尾斜杠（空 = 空）
QString normalizedRel(QString p) {
    p = p.trimmed();  // 20261031 ZJH 去首尾空白
    while (p.endsWith(QLatin1Char('/')) || p.endsWith(QLatin1Char('\\'))) p.chop(1);  // 20261031 ZJH 去掉结尾的正反斜杠
    return p;         // 20261031 ZJH 交回规整后的相对路径
}

// 20261024 ZJH 一条路径归哪个前缀：s 以「前缀/」开头的里面最长的那个（没有交回空）。
// 必须取最长：配方「工位1」的资产前缀 assets/工位1 下面别的工位的路径 assets/工位1/工位2/…，按短前缀 assets 看会被误当成工位1 的
QString owningPrefix(const QString& s, const QStringList& lstPrefixes) {
    QString strBest;   // 20261024 ZJH 目前最长的
    // 20261031 ZJH 在全部前缀里挑最长的匹配
    for (const QString& p : lstPrefixes) {
        if (p.size() > strBest.size() && s.startsWith(p + QLatin1Char('/'))) strBest = p;  // 20261031 ZJH 比当前更长且 s 以「前缀/」开头才换
    }
    return strBest;  // 20261031 ZJH 交回最长前缀，没有就是空
}

// 20261024 ZJH 值是不是一串 JSON（以 [ 或 { 开头且解得开）：解开交回，否则交回 undefined
QJsonValue parseJsonText(const QString& s) {
    const QByteArray raw = s.trimmed().toUtf8();  // 20261031 ZJH 去空白后转 UTF-8，再看开头字符
    if (raw.isEmpty() || (raw.front() != '[' && raw.front() != '{')) return QJsonValue(QJsonValue::Undefined);   // 20261024 ZJH 不像 JSON
    QJsonParseError err{};                        // 20261031 ZJH 解析错误信息
    const QJsonDocument jd = QJsonDocument::fromJson(raw, &err);  // 20261031 ZJH 试着解析
    if (err.error != QJsonParseError::NoError) return QJsonValue(QJsonValue::Undefined);   // 20261024 ZJH 解不开：普通文本
    return jd.isArray() ? QJsonValue(jd.array()) : QJsonValue(jd.object());                // 20261031 ZJH 交回数组或对象
}

// 20261024 ZJH JSON 值写回成紧凑文本（同 serializeTemplates 的写法：换成 Indented 会让方案文件里凭空多一大段换行）
QString compactText(const QJsonValue& v) {
    // 20261031 ZJH 按数组或对象写成紧凑文本
    return QString::fromUtf8((v.isArray() ? QJsonDocument(v.toArray()) : QJsonDocument(v.toObject())).toJson(QJsonDocument::Compact));
}

// 20261024 ZJH 读一个 JSON 对象文件；读不了 / 不是对象交回假
bool readJsonObject(const QString& strPath, QJsonObject* pOut, QString* pErr) {
    QFile f(strPath);  // 20261031 ZJH 要读的文件
    // 20261031 ZJH 打不开：拒并点名
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, QCoreApplication::translate("StationRename", "打不开 %1").arg(strPath));
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument jd = QJsonDocument::fromJson(f.readAll(), &err);  // 20261031 ZJH 整份读进来解析
    // 20261031 ZJH 解不开或顶层不是对象
    if (err.error != QJsonParseError::NoError || !jd.isObject()) {
        // 20261031 ZJH 点名文件与解析错误
        return fail(pErr, QCoreApplication::translate("StationRename", "%1 不是有效的 JSON（%2）").arg(strPath, err.errorString()));
    }
    *pOut = jd.object();  // 20261031 ZJH 回填解析出的对象
    return true;          // 20261031 ZJH 读成
}

// 20261024 ZJH 递归拷目录（拷出来的就是普通目录）
// 20261029 ZJH 审核 A6-2：源里（含根）有链接 / 联接点就整步拒、什么都不建——原来 QDirIterator 跟进联接点，把链接指向的内容（可能在别的盘）拷成一份普通目录，
// 20261029 ZJH 之后撤销这次改名时按那份比对得上就去收回源，删到链接指向的地方
bool copyDirRecursive(const QString& strFrom, const QString& strTo, QString* pErr) {
    const QString strLink = foundation::firstLinkInTree(strFrom);   // 20261029 ZJH 源里第一个链接 / 联接点（空 = 没有）
    if (!strLink.isEmpty()) {   // 20261029 ZJH 有：拒并点名
        // 20261031 ZJH 点名链接所在的路径
        return fail(pErr, QCoreApplication::translate("StationRename", "「%1」是链接 / 联接点：不跟进去拷（拷出来会变成一份普通目录，以后收回时会删到它指向的地方），先把它换成普通目录")
                              .arg(QDir::toNativeSeparators(strLink)));
    }
    // 20261031 ZJH 建不了目标根目录：拒
    if (!QDir().mkpath(strTo)) return fail(pErr, QCoreApplication::translate("StationRename", "建不了目录 %1").arg(strTo));
    // 20261031 ZJH 遍历源里全部条目（含隐藏、系统），递归子目录
    QDirIterator it(strFrom, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    const QDir dirFrom(strFrom);  // 20261031 ZJH 算相对路径用的源根
    while (it.hasNext()) {   // 20261024 ZJH 逐个条目
        const QString strSrc = it.next();  // 20261031 ZJH 下一个源条目
        const QString strDst = strTo + QLatin1Char('/') + dirFrom.relativeFilePath(strSrc);   // 20261024 ZJH 对应的目标
        // 20261031 ZJH 子目录：在目标里建同名目录
        if (it.fileInfo().isDir()) {
            // 20261031 ZJH 建不了：拒并点名
            if (!QDir().mkpath(strDst)) return fail(pErr, QCoreApplication::translate("StationRename", "建不了目录 %1").arg(strDst));
        } else if (!QFile::copy(strSrc, strDst)) {  // 20261031 ZJH 文件：拷过去，拷不了就拒
            // 20261031 ZJH 点名拷不了的源文件
            return fail(pErr, QCoreApplication::translate("StationRename", "拷不了 %1").arg(strSrc));
        }
    }
    return true;  // 20261031 ZJH 整棵拷完
}

// 20261024 ZJH 搬目录 / 文件；只改大小写的（Windows 上两边是同一个）经临时名分两步
bool moveEntry(const QString& strFrom, const QString& strTo) {
    if (strFrom.compare(strTo, Qt::CaseInsensitive) != 0) return QDir().rename(strFrom, strTo);   // 20261024 ZJH 普通的：一步
    const QString strTmp = strTo + QStringLiteral(".rename-") + QUuid::createUuid().toString(QUuid::Id128);   // 20261024 ZJH 临时名
    if (!QDir().rename(strFrom, strTmp)) return false;  // 20261031 ZJH 第一步：搬到临时名，不成就失败
    if (QDir().rename(strTmp, strTo)) return true;      // 20261031 ZJH 第二步：临时名搬到目标，成了交回真
    QDir().rename(strTmp, strFrom);   // 20261024 ZJH 第二步没成：搬回原名
    return false;                     // 20261031 ZJH 已退回原名，报失败
}

// 20261024 ZJH 一个参数值里换资产路径（整个值是路径 / 结构化 / 一串 JSON / 列表）；交回改后的值，改过置 *pChanged
QVariant renamedVariant(const QVariant& var, const StationRenameNames& names, bool* pChanged) {
    if (var.typeId() == QMetaType::QVariantMap || var.typeId() == QMetaType::QVariantList) {   // 20261024 ZJH 结构化参数（区域之类）
        bool b = false;  // 20261031 ZJH 改过没有
        // 20261031 ZJH 转成 JSON 值递归换路径
        const QJsonValue out = renamedAssetPaths(QJsonValue::fromVariant(var), names, &b);
        if (!b) return var;  // 20261031 ZJH 没改：原值交回
        *pChanged = true;    // 20261031 ZJH 告诉调用方改过了
        return out.toVariant();  // 20261031 ZJH 转回 QVariant 交回
    }
    if (var.typeId() != QMetaType::QString) return var;   // 20261024 ZJH 数、布尔：没有路径
    const QString s = var.toString();         // 20261031 ZJH 文本值
    const QJsonValue jv = parseJsonText(s);   // 20261024 ZJH 值本身是一串 JSON（多模板清单）
    // 20261031 ZJH 是一串 JSON：递归换后再写回紧凑文本
    if (!jv.isUndefined()) {
        bool b = false;                       // 20261031 ZJH 改过没有
        const QJsonValue out = renamedAssetPaths(jv, names, &b);  // 20261031 ZJH 递归换路径
        if (!b) return var;                   // 20261031 ZJH 没改：原值交回
        *pChanged = true;                     // 20261031 ZJH 告诉调用方改过了
        return compactText(out);              // 20261031 ZJH 写回紧凑文本
    }
    const QString strNew = renamedAssetPath(s, names);   // 20261024 ZJH 整个值是一条路径
    if (strNew == s) return var;              // 20261031 ZJH 不是本工位的路径：原值交回
    *pChanged = true;  // 20261031 ZJH 告诉调用方改过了
    return strNew;     // 20261031 ZJH 交回新路径
}

}  // namespace

// 20261031 ZJH 按新旧名、资产前缀与受保护根造一份改名对照
StationRenameNames makeRenameNames(const QString& strOld, const QString& strNew, const QStringList& lstPrefixes, const QStringList& lstProtected) {
    StationRenameNames n;   // 20261024 ZJH 结果
    n.strOld = strOld;      // 20261031 ZJH 旧名
    n.strNew = strNew;      // 20261031 ZJH 新名
    n.strOldSafe = vision::versionStoreSegment(strOld);   // 20261024 ZJH 版本库目录名（与清单路径同一套净化）
    n.strNewSafe = vision::versionStoreSegment(strNew);   // 20261031 ZJH 新名的版本库目录名
    for (const QString& p : lstPrefixes) {   // 20261024 ZJH 去空白、去结尾斜杠、去重
        const QString q = normalizedRel(p);  // 20261031 ZJH 规整后的前缀
        if (!q.isEmpty() && !n.lstPrefixes.contains(q)) n.lstPrefixes << q;  // 20261031 ZJH 非空且没收过才收
    }
    std::sort(n.lstPrefixes.begin(), n.lstPrefixes.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });   // 20261024 ZJH 长的在前
    for (const QString& p : lstProtected) {   // 20261024 ZJH 受保护的根同样规整、去重
        const QString q = normalizedRel(p);   // 20261031 ZJH 规整后的根
        if (!q.isEmpty() && !n.lstProtected.contains(q)) n.lstProtected << q;  // 20261031 ZJH 非空且没收过才收
    }
    return n;  // 20261031 ZJH 交回对照
}

// 20261031 ZJH 一个相对路径是不是受保护的配方资产根（或其上级）
bool isProtectedAssetDir(const QString& strRel, const StationRenameNames& names) {
    // 20261031 ZJH 逐个受保护的根
    for (const QString& r : names.lstProtected) {
        if (r == strRel || r.startsWith(strRel + QLatin1Char('/'))) return true;   // 20261024 ZJH 就是那个根、或是它的上级
    }
    return false;  // 20261031 ZJH 都不是
}

// 20261031 ZJH 一条路径按改名对照换：只换归改名工位的资产目录与版本库，别的原样
QString renamedAssetPath(const QString& strPath, const StationRenameNames& names) {
    const QString strPrefix = owningPrefix(strPath, names.lstPrefixes);   // 20261024 ZJH 它归哪个前缀
    if (strPrefix.isEmpty()) return strPath;                               // 20261024 ZJH 不是资产路径：原样
    const QString strRest = strPath.mid(strPrefix.size() + 1);            // 20261024 ZJH 前缀之后的部分：<工位>/…
    const qsizetype nSlash = strRest.indexOf(QLatin1Char('/'));           // 20261031 ZJH 第一个斜杠的位置（没有为 -1）
    const QString strSeg = nSlash < 0 ? strRest : strRest.left(nSlash);   // 20261024 ZJH 第一段（工位目录名）
    const QString strTail = nSlash < 0 ? QString() : strRest.mid(nSlash);  // 20261024 ZJH 之后的（含开头的 /）
    if (strSeg != names.strOld && strSeg != names.strOldSafe) return strPath;   // 20261024 ZJH 别的工位的
    if (isProtectedAssetDir(strPrefix + QLatin1Char('/') + strSeg, names)) return strPath;   // 20261024 ZJH 评审 6：那是一整棵配方资产树，不动
    // 20261024 ZJH 版本库在 <净化名>/versions 下：原名与净化名相同时只看这一段分不清，看下一段是不是 versions（评审 1：新名带空格时它要去新净化名下）
    const bool bVersions = strSeg == names.strOldSafe && (strTail == QStringLiteral("/versions") || strTail.startsWith(QStringLiteral("/versions/")));
    if (bVersions) return strPrefix + QLatin1Char('/') + names.strNewSafe + strTail;              // 20261024 ZJH 版本库（净化名）
    if (strSeg == names.strOld) return strPrefix + QLatin1Char('/') + names.strNew + strTail;    // 20261024 ZJH 资产目录（原名）
    // 20261024 ZJH 净化名目录下 versions 以外的东西：只有 versions 搬走，它们原地不动，路径也不改（变异 R21b 查出：原来换成新净化名会指空）
    return strPath;
}

// 20261031 ZJH 递归换一个 JSON 值里的资产路径，改过置 *pChanged
QJsonValue renamedAssetPaths(const QJsonValue& v, const StationRenameNames& names, bool* pChanged) {
    // 20261031 ZJH 字符串：可能是路径，也可能套着一串 JSON
    if (v.isString()) {
        const QString s = v.toString();           // 20261031 ZJH 字符串内容
        const QJsonValue jv = parseJsonText(s);   // 20261024 ZJH 字符串里套着一串 JSON（清单快照里的多模板参数）
        // 20261031 ZJH 套着 JSON：递归换后写回紧凑文本
        if (!jv.isUndefined()) {
            bool b = false;                       // 20261031 ZJH 改过没有
            const QJsonValue out = renamedAssetPaths(jv, names, &b);  // 20261031 ZJH 递归换路径
            if (!b) return v;                     // 20261031 ZJH 没改：原值交回
            *pChanged = true;                     // 20261031 ZJH 告诉调用方改过了
            return compactText(out);              // 20261031 ZJH 写回紧凑文本
        }
        const QString strNew = renamedAssetPath(s, names);  // 20261031 ZJH 当成一条路径换
        if (strNew == s) return v;                // 20261031 ZJH 没改：原值交回
        *pChanged = true;  // 20261031 ZJH 告诉调用方改过了
        return strNew;     // 20261031 ZJH 交回新路径
    }
    // 20261031 ZJH 数组：逐个元素递归
    if (v.isArray()) {
        QJsonArray arr = v.toArray();  // 20261031 ZJH 可改的拷贝
        for (int i = 0; i < arr.size(); ++i) arr.replace(i, renamedAssetPaths(arr.at(i), names, pChanged));  // 20261031 ZJH 逐个元素换回去
        return arr;                    // 20261031 ZJH 交回改后的数组
    }
    // 20261031 ZJH 对象：逐个值递归
    if (v.isObject()) {
        QJsonObject o = v.toObject();  // 20261031 ZJH 可改的拷贝
        for (const QString& k : o.keys()) o.insert(k, renamedAssetPaths(o.value(k), names, pChanged));  // 20261031 ZJH 逐个键的值换回去
        return o;                      // 20261031 ZJH 交回改后的对象
    }
    return v;   // 20261024 ZJH 数、布尔、空
}

// 20261031 ZJH 换一组节点参数里的资产路径，交回改没改
bool renameAssetPathsIn(abi::ParamSet& params, const StationRenameNames& names) {
    bool bAny = false;   // 20261024 ZJH 改过没有
    // 20261031 ZJH 逐个参数键
    for (const QString& strKey : params.keys()) {
        bool b = false;  // 20261031 ZJH 这个键改过没有
        const QVariant out = renamedVariant(params.value(strKey), names, &b);  // 20261031 ZJH 按值的种类换路径
        if (!b) continue;          // 20261031 ZJH 没改：看下一个
        params.set(strKey, out);   // 20261024 ZJH 只改改到的键
        bAny = true;               // 20261031 ZJH 记下改过
    }
    return bAny;                   // 20261031 ZJH 交回改没改
}

// 20261031 ZJH 改一份配方：本工位的键换名、值里的资产路径与触发目标换，交回改没改
bool renameStationInRecipe(vision::RecipeDoc& doc, const vision::Solution& solAfter, const StationRenameNames& names) {
    bool bChanged = false;           // 20261024 ZJH 这份改没改
    decltype(doc.mapParams) mapOut;  // 20261024 ZJH 改后的参数表（同类型）
    QVector<QPair<QString, abi::ParamSet>> vecRenamed;   // 20261024 ZJH 评审 11：换了名的键最后放（撞上旧的「新名/节点」时它胜出，与遍历序无关）
    // 20261031 ZJH 逐个「工位/节点」键
    for (auto it = doc.mapParams.cbegin(); it != doc.mapParams.cend(); ++it) {
        const qsizetype nSlash = it.key().lastIndexOf(QLatin1Char('/'));   // 20261024 ZJH 工位 = 最后一个 / 之前（节点名不含 /，同 purgeStationKeys）
        QString strStation = it.key().left(nSlash);                        // 20261031 ZJH 工位名（可能要换）
        const QString strNode = it.key().mid(nSlash + 1);                 // 20261031 ZJH 节点名
        const bool bRenamed = nSlash > 0 && strStation == names.strOld;   // 20261024 ZJH 这个工位的：键换名
        // 20261031 ZJH 本工位的键：工位段换新名
        if (bRenamed) {
            strStation = names.strNew;  // 20261031 ZJH 换成新名
            bChanged = true;            // 20261031 ZJH 记下改过
        }
        abi::ParamSet ps = it.value();                        // 20261031 ZJH 这个键的参数（拷一份改）
        if (renameAssetPathsIn(ps, names)) bChanged = true;   // 20261024 ZJH 值里的资产路径
        // 20261024 ZJH 触发工位节点的目标（不是连线键，配方里也存着一份）：节点类型按改名后的方案认
        const vision::StationDef* pSt = solAfter.station(strStation);
        const vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;  // 20261031 ZJH 那个节点（工位不在则为空）
        // 20261031 ZJH 是触发工位节点、目标正是旧名
        if (pNode && pNode->strType == QLatin1String(vision::kTriggerStationType) && ps.contains(QStringLiteral("target"))
            && ps.value(QStringLiteral("target")).toString().trimmed() == names.strOld) {
            ps.set(QStringLiteral("target"), names.strNew);                       // 20261031 ZJH 目标换新名
            bChanged = true;  // 20261031 ZJH 记下改过
        }
        // 20261031 ZJH 新键：有工位段就拼新名，否则原键
        const QString strKey = nSlash > 0 ? strStation + QLatin1Char('/') + strNode : it.key();
        if (bRenamed) vecRenamed.push_back({strKey, ps});                    // 20261031 ZJH 换了名的先攒着，最后盖上去
        else mapOut.insert(strKey, ps);  // 20261031 ZJH 其余的直接放
    }
    for (const auto& [strKey, ps] : vecRenamed) mapOut.insert(strKey, ps);   // 20261024 ZJH 换了名的盖上去
    if (bChanged) doc.mapParams = mapOut;  // 20261031 ZJH 改过才换整张表
    return bChanged;                       // 20261031 ZJH 交回改没改
}

// 20261031 ZJH 递归改布局 JSON 里「station」绑的工位名，交回改没改
bool renameStationInLayout(QJsonObject& o, const StationRenameNames& names) {
    bool bChanged = false;   // 20261024 ZJH 改没改
    // 20261031 ZJH 逐个键
    for (const QString& k : o.keys()) {
        QJsonValue v = o.value(k);  // 20261031 ZJH 这个键的值
        if (k == QLatin1String("station") && v.isString() && v.toString() == names.strOld) {   // 20261024 ZJH 控件绑的工位
            o.insert(k, names.strNew);  // 20261031 ZJH 换成新名
            bChanged = true;            // 20261031 ZJH 记下改过
            continue;
        }
        // 20261031 ZJH 子对象：递归，改了写回
        if (v.isObject()) {
            QJsonObject sub = v.toObject();  // 20261031 ZJH 可改的拷贝
            if (renameStationInLayout(sub, names)) { o.insert(k, sub); bChanged = true; }  // 20261031 ZJH 改了就写回并记下
        } else if (v.isArray()) {            // 20261031 ZJH 数组：逐个对象元素递归
            QJsonArray arr = v.toArray();    // 20261031 ZJH 可改的拷贝
            bool bArr = false;   // 20261024 ZJH 数组里改没改
            // 20261031 ZJH 逐个元素
            for (int i = 0; i < arr.size(); ++i) {
                if (!arr.at(i).isObject()) continue;  // 20261031 ZJH 不是对象：跳过
                QJsonObject sub = arr.at(i).toObject();  // 20261031 ZJH 可改的拷贝
                if (renameStationInLayout(sub, names)) { arr.replace(i, sub); bArr = true; }  // 20261031 ZJH 改了就换回并记下
            }
            if (bArr) { o.insert(k, arr); bChanged = true; }  // 20261031 ZJH 数组里改过才写回
        }
    }
    return bChanged;  // 20261031 ZJH 交回改没改
}

// 20261031 ZJH 改一份版本清单：entry 前缀换新名，其余值里的资产路径照换
bool renameStationInManifest(QJsonObject& o, const StationRenameNames& names) {
    bool bChanged = false;   // 20261024 ZJH 改没改
    const QString strEntry = o.value(QStringLiteral("entry")).toString();   // 20261024 ZJH 条目逻辑键「工位/节点…」
    // 20261031 ZJH entry 以「旧名/」开头
    if (strEntry.startsWith(names.strOld + QLatin1Char('/'))) {
        o.insert(QStringLiteral("entry"), names.strNew + strEntry.mid(names.strOld.size()));  // 20261031 ZJH 换成「新名/…」
        bChanged = true;                  // 20261031 ZJH 记下改过
    }
    for (const QString& k : o.keys()) {   // 20261024 ZJH 其余：快照参数与 files[].path 里的资产路径
        if (k == QLatin1String("entry")) continue;  // 20261031 ZJH entry 已经处理过
        bool b = false;                   // 20261031 ZJH 这个键改过没有
        const QJsonValue out = renamedAssetPaths(o.value(k), names, &b);  // 20261031 ZJH 递归换路径
        if (!b) continue;                 // 20261031 ZJH 没改：看下一个
        o.insert(k, out);                 // 20261031 ZJH 写回
        bChanged = true;                  // 20261031 ZJH 记下改过
    }
    return bChanged;                      // 20261031 ZJH 交回改没改
}

// 20261031 ZJH 别的流程文件里有没有同名工位，读不了的算有
bool otherFlowsHaveStation(const QString& strFlowDir, const QString& strCurrentFlow, const QString& strStation) {
    const QString strMine = vision::RecipeDoc::flowFileName(strCurrentFlow);   // 20261024 ZJH 当前流程的文件名
    const QStringList lst = QDir(strFlowDir).entryList({QStringLiteral("*.flow.json")}, QDir::Files);  // 20261031 ZJH 流程目录里全部流程文件
    // 20261031 ZJH 逐个流程文件
    for (const QString& strFile : lst) {
        if (strFile.compare(strMine, Qt::CaseInsensitive) == 0) continue;   // 20261024 ZJH 当前这条
        QJsonObject o;  // 20261031 ZJH 这个流程文件的内容
        if (!readJsonObject(QDir(strFlowDir).filePath(strFile), &o, nullptr)) return true;   // 20261024 ZJH 读不了：算有（宁可多留）
        // 20261031 ZJH 逐个工位
        for (const QJsonValue& v : o.value(QStringLiteral("stations")).toArray()) {
            // 20261024 ZJH 评审 5：不分大小写（Windows 目录不分）
            if (v.toObject().value(QStringLiteral("name")).toString().compare(strStation, Qt::CaseInsensitive) == 0) return true;
        }
    }
    return false;  // 20261031 ZJH 别的流程都没有
}

namespace {
// 20261025 ZJH P2-b2 评审 1：源目录里的每个文件目标里都有、内容相同（版本清单 versions/*.json 按改名改写后相同）——
// 撤销「拷出去的改名」时，新名下那份正是当初从旧名拷来的；之后新名下有人改过（训练了模板）就对不上，不收回（会丢改动）
// 20261029 ZJH 审核 A6-2：源里（含根）有链接 / 联接点——不比（QDirIterator 会跟进去，比的是链接指向的地方，比上了随后就去删），交回假并在 *pLinkWhy 写原因
bool treeMatches(const QString& strSrc, const QString& strDst, const StationRenameNames& names, QString* pLinkWhy) {
    const QString strLink = foundation::firstLinkInTree(strSrc);   // 20261029 ZJH 源里第一个链接 / 联接点（空 = 没有）
    if (!strLink.isEmpty()) {   // 20261029 ZJH 有：不比、说清
        if (pLinkWhy) {         // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 点名链接与要收回的源目录
            *pLinkWhy = QCoreApplication::translate("StationRename", "「%1」是链接 / 联接点：收回「%2」会删到它指向的地方，先把它换成普通目录")
                            .arg(QDir::toNativeSeparators(strLink), QDir::toNativeSeparators(strSrc));
        }
        return false;   // 20261029 ZJH 不算对得上
    }
    const QDir dirSrc(strSrc);   // 20261025 ZJH 源
    // 20261031 ZJH 遍历源里全部文件（含隐藏、系统），递归子目录
    QDirIterator it(strSrc, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {       // 20261025 ZJH 逐个文件
        const QString strFile = it.next();  // 20261031 ZJH 下一个源文件
        const QString strRel = dirSrc.relativeFilePath(strFile);  // 20261031 ZJH 相对源根的路径
        // 20261025 ZJH 改名改写版本清单时留的备份（<清单>.bak）：只在源里有，不算源里的新东西（收回时跟着源一起删）
        if (strRel.endsWith(QStringLiteral(".bak"), Qt::CaseInsensitive)) continue;
        const QString strOther = QDir(strDst).filePath(strRel);   // 20261031 ZJH 目标里对应的文件
        if (!QFileInfo(strOther).isFile()) return false;   // 20261025 ZJH 目标里没有：源里有新东西
        // 20261031 ZJH 是不是版本清单：versions 目录下的 .json
        const bool bManifest = strRel.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
                               && QDir::cleanPath(strRel).split(QLatin1Char('/')).contains(QStringLiteral("versions"));
        if (bManifest) {         // 20261025 ZJH 版本清单：按改名改写后比
            QJsonObject oSrc, oDst;  // 20261031 ZJH 两边的清单内容
            // 20261031 ZJH 任一边读不了：算对不上
            if (!readJsonObject(strFile, &oSrc, nullptr) || !readJsonObject(strOther, &oDst, nullptr)) return false;
            renameStationInManifest(oSrc, names);  // 20261031 ZJH 源那份按改名改写后再比
            if (oSrc != oDst) return false;        // 20261031 ZJH 改写后仍不同：对不上
            continue;
        }
        QFile fa(strFile), fb(strOther);           // 20261031 ZJH 普通文件逐字节比
        if (!fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly) || fa.readAll() != fb.readAll()) return false;   // 20261025 ZJH 字节不同
    }
    return true;   // 20261025 ZJH 都对上了
}

// 20261025 ZJH 两个文件字节相同（读不了算不同）
bool sameFileBytes(const QString& strA, const QString& strB) {
    QFile fa(strA), fb(strB);  // 20261031 ZJH 两个要比的文件
    // 20261031 ZJH 两边都打得开且内容相同才为真
    return fa.open(QIODevice::ReadOnly) && fb.open(QIODevice::ReadOnly) && fa.readAll() == fb.readAll();
}
}  // namespace

// 20261031 ZJH 定改名的盘上计划：只读不写，读不了或有冲突就拒，盘上一个字节不动
bool planStationRename(const RenamePlanInput& in, const vision::Solution& solAfter, const QString& strOld, const QString& strNew,
                       RenameDiskPlan* pPlan, StationRenameNames* pNames, QString* pErr) {
    RenameDiskPlan plan;                         // 20261024 ZJH 结果
    const QFileInfo fiCurrent(in.strCurrentRecipePath);   // 20261024 ZJH 当前那份（按文件比）
    const QDir dirRecipes(in.strRecipeDir);      // 20261024 ZJH 相对路径的根
    // 20261024 ZJH ① 先读方案库里的配方（读不了就拒：可能正是同一流程的，改名改一半，那份配方里这个工位的参数从此对不上）。
    // 同一流程的改写；别的流程的只拿它的资产目录（受保护的根、共享前缀）
    QVector<QPair<QString, vision::RecipeDoc>> vecDocs;   // 20261024 ZJH 同一流程的：路径与内容
    QStringList lstPrefixes = in.lstPrefixes;             // 20261024 ZJH 改写路径用的前缀：给的 + 「assets」+ 同一流程各配方自己的
    lstPrefixes << QStringLiteral("assets");              // 20261031 ZJH 「assets」总是一个前缀
    QStringList lstProtected = in.lstPrefixes;            // 20261024 ZJH 评审 6：受保护的根 = 全部配方（含别的流程）的资产目录 + 当前的
    QSet<QString> setShared{QStringLiteral("assets")};    // 20261024 ZJH 评审 12：共享前缀（别的方案可能也在用）：「assets」与别的流程配方的资产目录
    // 20261031 ZJH 逐份读方案库里的配方
    for (const QString& strPath : in.lstRecipePaths) {
        if (!in.strCurrentRecipePath.isEmpty() && QFileInfo(strPath) == fiCurrent) continue;   // 20261024 ZJH 当前那份：参数在内存里
        vision::RecipeDoc doc;  // 20261031 ZJH 这一份配方
        QString strErr;         // 20261031 ZJH 读不了的原因
        if (!doc.load(strPath, &strErr)) {  // 20261031 ZJH 读不了：拒（可能是同一流程的）
            // 20261031 ZJH 点名读不了的配方
            return fail(pErr, QCoreApplication::translate("StationRename", "读不了配方 %1（%2）：改名要连它一起改").arg(QFileInfo(strPath).fileName(), strErr));
        }
        if (!doc.strAssetDir.isEmpty()) lstProtected << doc.strAssetDir;  // 20261031 ZJH 每份配方的资产目录都受保护
        if (doc.strFlow != in.strFlow) {   // 20261024 ZJH 别的流程：不碰，只记它的资产目录
            if (!doc.strAssetDir.isEmpty()) setShared.insert(normalizedRel(doc.strAssetDir));  // 20261031 ZJH 记成共享前缀
            continue;
        }
        if (!doc.strAssetDir.isEmpty()) lstPrefixes << doc.strAssetDir;                        // 20261031 ZJH 同一流程配方自己的资产前缀
        vecDocs.push_back({strPath, doc});  // 20261031 ZJH 留着下面改写
    }
    const StationRenameNames names = makeRenameNames(strOld, strNew, lstPrefixes, lstProtected);  // 20261031 ZJH 旧名到新名的对照
    plan.dropNames = makeRenameNames(strNew, strOld, lstPrefixes, lstProtected);   // 20261025 ZJH P2-b2：收回源退回时反方向改写版本清单
    // 20261024 ZJH ② 配方文件：键、值里的资产路径与触发目标
    for (auto& [strPath, doc] : vecDocs) {
        if (!renameStationInRecipe(doc, solAfter, names)) continue;   // 20261024 ZJH 没东西可改：不重写
        plan.vecFiles.push_back({strPath, QJsonDocument(doc.toJson()).toJson(QJsonDocument::Indented)});   // 20261024 ZJH 同 RecipeDoc::save 的写法
        plan.lstTouched << dirRecipes.relativeFilePath(strPath);      // 20261031 ZJH 记进「改了哪些」
    }
    // 20261024 ZJH ③ 同一流程每份配方（含当前那份）的界面布局文件——别的流程的配方不碰（它的布局绑的是那条线上的同名工位）
    QStringList lstLayoutSources;
    for (const auto& [strPath, doc] : vecDocs) lstLayoutSources << strPath;  // 20261031 ZJH 同一流程别的配方
    if (!in.strCurrentRecipePath.isEmpty()) lstLayoutSources << in.strCurrentRecipePath;  // 20261031 ZJH 加上当前那份
    QStringList lstLayoutsSeen;   // 20261024 ZJH 去重
    // 20261031 ZJH 逐份配方找它的布局文件
    for (const QString& strRecipe : lstLayoutSources) {
        const QString strLayout = ui::LayoutSet::pathForRecipe(strRecipe);                // 20261031 ZJH 这份配方对应的布局文件路径
        // 20261031 ZJH 没有、已处理过或不存在：跳过
        if (strLayout.isEmpty() || lstLayoutsSeen.contains(QFileInfo(strLayout).absoluteFilePath()) || !QFileInfo::exists(strLayout)) continue;
        lstLayoutsSeen << QFileInfo(strLayout).absoluteFilePath();                        // 20261031 ZJH 记下已处理
        QJsonObject o;  // 20261031 ZJH 布局内容
        if (!readJsonObject(strLayout, &o, pErr)) return false;   // 20261024 ZJH 读不了：拒
        if (!renameStationInLayout(o, names)) continue;           // 20261031 ZJH 没绑这个工位：不重写
        plan.vecFiles.push_back({strLayout, QJsonDocument(o).toJson(QJsonDocument::Indented)});  // 20261031 ZJH 改后的布局进计划
        plan.lstTouched << dirRecipes.relativeFilePath(strLayout);  // 20261031 ZJH 记进「改了哪些」
    }
    // 20261024 ZJH ④ 各前缀下：工位目录（原名，放模板、金样……）与版本库目录（<净化名>/versions）按角色分别搬——评审 1：
    // 原名与净化名可能一个相同一个不同（「工位1」→「终检 2」、「工位 2」→「终检」），按「两对目录」搬会把版本库落到找不到的地方、或两步撞同一个目标
    const bool bSameOld = names.strOldSafe == names.strOld;   // 20261024 ZJH 原名的两个角色在同一个目录
    const auto fnRel = [&dirRecipes](const QString& strAbs) { return dirRecipes.relativeFilePath(strAbs); };  // 20261031 ZJH 绝对路径转成相对 recipes 的路径（报给人看）
    // 20261031 ZJH 逐个资产前缀（长的在前）
    for (const QString& strPrefix : names.lstPrefixes) {
        const bool bCopy = in.bCopyDirs && setShared.contains(strPrefix);   // 20261024 ZJH 共享前缀且别的方案也有同名工位：拷
        const QString strBase = dirRecipes.filePath(strPrefix);             // 20261024 ZJH 这个前缀的绝对路径
        const QString strRawFrom = strBase + QLatin1Char('/') + names.strOld;                     // 20261031 ZJH 原名工位目录（绝对）
        const QString strRawTo = strBase + QLatin1Char('/') + names.strNew;                       // 20261031 ZJH 新名工位目录（绝对）
        const bool bRawCaseOnly = names.strOld.compare(names.strNew, Qt::CaseInsensitive) == 0;   // 20261024 ZJH 只改大小写：Windows 上是同一个目录
        // 20261031 ZJH 原名工位目录在且不是受保护的配方资产根
        const bool bRawDir = !isProtectedAssetDir(strPrefix + QLatin1Char('/') + names.strOld, names) && QFileInfo(strRawFrom).isDir();
        // 20261024 ZJH 版本库此刻在哪、要去哪
        const QString strVerNow = (bSameOld ? strRawFrom : strBase + QLatin1Char('/') + names.strOldSafe) + QStringLiteral("/versions");
        const QString strVerTo = strBase + QLatin1Char('/') + names.strNewSafe + QStringLiteral("/versions");  // 20261031 ZJH 版本库要去的位置（新净化名下）
        // 20261031 ZJH 版本库此刻的目录在且不受保护
        const bool bVerDir = (bSameOld ? bRawDir : !isProtectedAssetDir(strPrefix + QLatin1Char('/') + names.strOldSafe, names)) && QFileInfo(strVerNow).isDir();
        bool bRawDropped = false;   // 20261025 ZJH P2-b2：这个前缀下的工位目录是收回（目标里已经有这一份）
        if (bRawDir) {   // 20261024 ZJH A：工位目录整个搬到新名（原名与净化名相同时版本库跟着进来）
            if (!bRawCaseOnly && QFileInfo::exists(strRawTo)) {  // 20261031 ZJH 目标已在（只改大小写的除外）
                // 20261025 ZJH P2-b2 评审 1：共享前缀、这次不必拷、源里的东西目标里都有——撤销一次「拷出去的改名」：收回源（目标那份就是原样）
                QString strLinkWhy;   // 20261029 ZJH 审核 A6-2：源里有链接 / 联接点时的原因（比对不做）
                // 20261031 ZJH 不是可收回的情形：非共享前缀、要拷、目标不是目录或内容对不上
                if (!setShared.contains(strPrefix) || bCopy || !QFileInfo(strRawTo).isDir() || !treeMatches(strRawFrom, strRawTo, names, &strLinkWhy)) {
                    if (!strLinkWhy.isEmpty()) return fail(pErr, strLinkWhy);   // 20261029 ZJH 是链接的事：照实说（不说成「盘上已经有」）
                    // 20261031 ZJH 目标被别的占着：拒并点名
                    return fail(pErr, QCoreApplication::translate("StationRename", "盘上已经有「%1」：先把它挪走，或者换个名字").arg(fnRel(strRawTo)));
                }
                bRawDropped = true;  // 20261031 ZJH 记下工位目录是收回
                plan.vecDirs.push_back({strRawFrom, strRawTo, false, false, true});  // 20261031 ZJH 收回源：删源，退回时从目标拷回
                plan.lstTouched << fnRel(strRawFrom) + QStringLiteral(" ✕（") + fnRel(strRawTo) + QStringLiteral(" 已有）");   // i18n: skip（箭头）
            } else {                 // 20261031 ZJH 目标不在或只改大小写：正常搬或拷
                plan.vecDirs.push_back({strRawFrom, strRawTo, bCopy, false});                     // 20261031 ZJH 搬或拷到新名
                plan.lstTouched << fnRel(strRawFrom) + QStringLiteral(" → ") + fnRel(strRawTo);   // i18n: skip（箭头）
            }
        }
        if (!bVerDir) continue;     // 20261031 ZJH 版本库不在：这个前缀做完
        // 20261025 ZJH P2-b2：版本库就在收回的工位目录里（原名两个角色同目录）——一起收回了，目标那边的版本库本来就是对的：这个前缀做完
        if (bRawDropped && bSameOld) continue;
        bool bVerDropped = false;   // 20261025 ZJH 版本库单独收回（目标净化名目录下已经有对得上的那份）
        // 20261024 ZJH B：版本库搬完 A 之后在哪（原名两个角色同目录时它跟着 A 到了新名下）
        const QString strVerFrom = bSameOld ? strRawTo + QStringLiteral("/versions") : strVerNow;
        // 20261031 ZJH 版本库的位置要变
        if (strVerFrom != strVerTo) {
            const bool bVerCaseOnly = strVerFrom.compare(strVerTo, Qt::CaseInsensitive) == 0;  // 20261031 ZJH 只改大小写（Windows 上同一个目录）
            const QString strVerParent = QFileInfo(strVerTo).absolutePath();   // 20261024 ZJH <前缀>/<新净化名>
            // 20261024 ZJH 目标上级：A 刚搬出来的那个（新名 = 新净化名）可以，别的已经在的目录不行（那是别人的）；
            // 落进 A 搬来的目录时，那里原来不能已经有 versions（两处版本库合不到一起）
            // 20261024 ZJH 比路径串（不能用 QFileInfo ==：两个都还不存在时规范路径都是空串，判成相等）；Windows 不分大小写
            const bool bIntoRawTo = bRawDir && QDir::cleanPath(strVerParent).compare(QDir::cleanPath(strRawTo), Qt::CaseInsensitive) == 0;
            // 20261031 ZJH 不是只改大小写时才查目标会不会撞
            if (!bVerCaseOnly) {
                // 20261031 ZJH 落进 A 搬来的目录且源工位目录里原来就有 versions
                if (bIntoRawTo && QFileInfo::exists(strRawFrom + QStringLiteral("/versions"))) {
                    // 20261031 ZJH 两处版本库：拒并点名
                    return fail(pErr, QCoreApplication::translate("StationRename", "「%1」和「%2」里各有一份版本库，合不到一起：先把其中一份挪走")
                                          .arg(fnRel(strRawFrom), fnRel(strBase + QLatin1Char('/') + names.strOldSafe)));
                }
                // 20261031 ZJH 新净化名目录已在且不是 A 搬来的
                if (!bIntoRawTo && QFileInfo::exists(strVerParent)) {
                    // 20261025 ZJH P2-b2 评审 1：同工位目录——撤销一次拷出去的改名时，目标版本库就是原样：收回源
                    const bool bVerCopy = bSameOld ? false : bCopy;
                    QString strLinkWhy;   // 20261029 ZJH 审核 A6-2：源版本库里有链接 / 联接点时的原因（比对不做）
                    // 20261031 ZJH 不能收回的情形：原名同目录、非共享前缀、要拷、目标不是目录或内容对不上
                    if (bSameOld || !setShared.contains(strPrefix) || bVerCopy || !QFileInfo(strVerTo).isDir() || !treeMatches(strVerFrom, strVerTo, names, &strLinkWhy)) {
                        if (!strLinkWhy.isEmpty()) return fail(pErr, strLinkWhy);   // 20261029 ZJH 是链接的事：照实说
                        // 20261031 ZJH 目标被别的占着：拒并点名
                        return fail(pErr, QCoreApplication::translate("StationRename", "盘上已经有「%1」：先把它挪走，或者换个名字").arg(fnRel(strVerParent)));
                    }
                    bVerDropped = true;  // 20261031 ZJH 记下版本库单独收回
                }
            }
            if (bVerDropped) {   // 20261025 ZJH 收回：删源版本库（目标那份已经是对的）
                plan.vecDirs.push_back({strVerFrom, strVerTo, false, false, true});  // 20261031 ZJH 收回源版本库
                plan.lstTouched << fnRel(strVerNow) + QStringLiteral(" ✕（") + fnRel(strVerTo) + QStringLiteral(" 已有）");   // i18n: skip（箭头）
            } else {             // 20261031 ZJH 不收回：搬或拷版本库
                // 20261024 ZJH 版本库在 A 搬来 / 拷来的目录里：是我们自己的了，搬；还在原处：跟 A 同样（共享前缀下拷）
                plan.vecDirs.push_back({strVerFrom, strVerTo, bSameOld ? false : bCopy, false});
                plan.lstTouched << fnRel(strVerNow) + QStringLiteral(" → ") + fnRel(strVerTo);   // i18n: skip（箭头）
            }
        }
        if (bVerDropped) continue;   // 20261025 ZJH 收回了：目标里的清单本来就是对的，不重写
        // 20261024 ZJH 版本清单：从此刻的位置读、按搬完之后的位置写
        const QDir dirVersions(strVerNow);
        // 20261031 ZJH 逐份版本清单
        for (const QString& strFile : dirVersions.entryList({QStringLiteral("*.json")}, QDir::Files)) {
            QJsonObject o;  // 20261031 ZJH 这份清单
            if (!readJsonObject(dirVersions.filePath(strFile), &o, pErr)) return false;   // 20261024 ZJH 读不了：拒
            if (!renameStationInManifest(o, names)) continue;  // 20261031 ZJH 不涉及本工位：不重写
            // 20261031 ZJH 改后的清单按搬完后的位置进计划
            plan.vecFiles.push_back({strVerTo + QLatin1Char('/') + strFile, QJsonDocument(o).toJson(QJsonDocument::Indented)});
        }
    }
    // 20261024 ZJH ⑤ 评审 8：标定文件——工位的 calibration 正是标定向导给它起的 <原名>.calib.json 时跟着改名；
    // 不改的话以后再建一个同名的旧名工位、标定一次，就把改名工位还指着的那份盖掉。别的写法（手工指定的路径）不动
    // 20261111 ZJH P4：每台相机各一份标定——主相机（空键）<原名>.calib.json，其余 <原名>.<相机>.calib.json；逐份判、逐份搬，
    // 不然改名后某台相机的标定文件还留在旧名下，以后再建同名旧名工位就把它盖掉。*pNewPath 写这一份的新路径（没动 = 不写）
    // 20261111 ZJH P4 评审 S1：标定按相机名归属后，一台相机的文件可能是两种写法之一——主相机式 <原名>.calib.json（它曾经是第一台 / 现在是第一台），
    // 或带相机名式 <原名>.<相机>.calib.json——两种都认，换名后保持原来的那种写法
    const auto fnMoveCalib = [&](const QString& strCamName, const QString& strCurPath, QString* pNewPath) -> bool {
        if (strCurPath.isEmpty()) return true;   // 20261111 ZJH 这台相机没有标定文件：没什么可搬
        const QString strCurRel = normalizedRel(strCurPath);   // 20261111 ZJH 当前路径（规整后）
        QString strCalOld, strCalNew;   // 20261111 ZJH 旧 / 新文件名（相对 recipes）
        if (strCurRel == ui::calibFileFor(strOld, QString())) {                                    // 20261111 ZJH 主相机式
            strCalOld = ui::calibFileFor(strOld, QString());
            strCalNew = ui::calibFileFor(strNew, QString());
        } else if (!strCamName.isEmpty() && strCurRel == ui::calibFileFor(strOld, strCamName)) {   // 20261111 ZJH 带相机名式
            strCalOld = ui::calibFileFor(strOld, strCamName);
            strCalNew = ui::calibFileFor(strNew, strCamName);
        } else {
            return true;   // 20261111 ZJH 手工指定的路径：不动
        }
        if (!QFileInfo(dirRecipes.filePath(strCalOld)).isFile()) return true;   // 20261111 ZJH 文件不在：不动（照旧）
        const bool bCaseOnly = strCalOld.compare(strCalNew, Qt::CaseInsensitive) == 0;  // 20261031 ZJH 只改大小写
        // 20261031 ZJH 目标标定文件已在
        if (!bCaseOnly && QFileInfo::exists(dirRecipes.filePath(strCalNew))) {
            // 20261025 ZJH P2-b2 评审 1：撤销一次拷出去的改名——目标那份字节相同：收回源
            if (in.bCopyDirs || !sameFileBytes(dirRecipes.filePath(strCalOld), dirRecipes.filePath(strCalNew))) {
                // 20261031 ZJH 要拷或字节不同：拒并点名
                return fail(pErr, QCoreApplication::translate("StationRename", "盘上已经有「%1」：先把它挪走，或者换个名字").arg(strCalNew));
            }
            // 20261031 ZJH 收回源：删源标定文件
            plan.vecDirs.push_back({dirRecipes.filePath(strCalOld), dirRecipes.filePath(strCalNew), false, true, true});
            plan.lstTouched << strCalOld + QStringLiteral(" ✕（") + strCalNew + QStringLiteral(" 已有）");   // i18n: skip（箭头）
        } else {  // 20261031 ZJH 目标不在或只改大小写：搬，别的方案也用（且不是只改大小写）时拷
            plan.vecDirs.push_back({dirRecipes.filePath(strCalOld), dirRecipes.filePath(strCalNew), in.bCopyDirs && !bCaseOnly, true});   // 20261024 ZJH 别的方案也有同名工位：拷
            plan.lstTouched << strCalOld + QStringLiteral(" → ") + strCalNew;   // i18n: skip（箭头）
        }
        *pNewPath = strCalNew;   // 20261031 ZJH 工位的这一份标定要换成它
        return true;             // 20261111 ZJH 这一份处理完
    };
    QString strNewMain;   // 20261111 ZJH 主相机那一份的新路径
    if (!fnMoveCalib(in.strPrimaryCamera, in.strCalibration, &strNewMain)) return false;   // 20261111 ZJH 主相机：失败（目标被占）整体拒
    plan.strNewCalibration = strNewMain;   // 20261031 ZJH 工位的 calibration 要换成它（空 = 没动）
    // 20261111 ZJH P4：其余相机逐台
    for (auto it = in.mapCameraCalibrations.constBegin(); it != in.mapCameraCalibrations.constEnd(); ++it) {
        QString strNewCam;   // 20261111 ZJH 这台相机那一份的新路径
        if (!fnMoveCalib(it.key(), it.value(), &strNewCam)) return false;   // 20261111 ZJH 失败：整体拒、盘上不动
        if (!strNewCam.isEmpty()) plan.mapNewCameraCalibrations.insert(it.key(), strNewCam);   // 20261111 ZJH 记下
    }
    if (pPlan) *pPlan = plan;                // 20261031 ZJH 回填计划
    if (pNames) *pNames = names;             // 20261031 ZJH 回填新旧名对照
    return true;  // 20261031 ZJH 计划定好
}

// 20261031 ZJH 按计划执行：先目录后文件，任何一步失败倒着退回已做的
bool applyStationRenamePlan(const RenameDiskPlan& plan, QString* pErr, std::function<void()>* pUndo) {
    QVector<std::function<void()>> vecUndo;   // 20261024 ZJH 已做的每一步怎么退（倒着退）
    // 20261031 ZJH 倒着执行已登记的退回步骤
    const auto fnRollback = [&vecUndo] {
        for (int i = static_cast<int>(vecUndo.size()) - 1; i >= 0; --i) vecUndo[i]();  // 20261031 ZJH 后做的先退
    };
    // 20261024 ZJH ① 目录 / 标定文件：搬或拷（目标上级不在先建）
    for (const RenameDiskPlan::DirStep& d : plan.vecDirs) {
        // 20261024 ZJH 版本库落进新的净化名目录时它可能还不在：先建，退回时（空了才）删掉
        const QString strParent = QFileInfo(d.strTo).absolutePath();
        // 20261031 ZJH 目标上级不在
        if (!QFileInfo::exists(strParent)) {
            QDir().mkpath(strParent);  // 20261031 ZJH 建出来
            vecUndo.push_back([strParent] { QDir().rmdir(strParent); });   // 20261024 ZJH 倒着退：先退了搬进去的那一步，这里才空
        }
        if (d.bDrop) {   // 20261025 ZJH P2-b2：收回源（目标里已经有这一份）
            // 20261029 ZJH 审核 A6-2：目录用 removeTreeNoFollow（链接 / 联接点只删它自己）——原来 QDir::removeRecursively 钻进联接点，删掉链接指向的别的盘上的真文件
            const bool bOk = d.bFile ? QFile::remove(d.strFrom) : foundation::removeTreeNoFollow(d.strFrom);
            // 20261031 ZJH 删不掉：退回已做的并报原因
            if (!bOk) {
                fnRollback();  // 20261031 ZJH 倒着退回已做的
                // 20261031 ZJH 点名收不回的源
                return fail(pErr, QCoreApplication::translate("StationRename", "收不回 %1（可能有文件正被占用），已退回").arg(d.strFrom));
            }
            const QString strFrom = d.strFrom;  // 20261031 ZJH 退回闭包要的值拷贝
            const QString strTo = d.strTo;      // 20261031 ZJH 退回闭包要的值拷贝
            const bool bFile = d.bFile;         // 20261031 ZJH 退回闭包要的值拷贝
            const StationRenameNames back = plan.dropNames;     // 20261031 ZJH 退回时反方向改写清单用的名字
            vecUndo.push_back([strFrom, strTo, bFile, back] {   // 20261025 ZJH 退：从目标拷回来，版本清单改写回源的名字
                QString strErr;                 // 20261031 ZJH 拷回失败的原因
                const bool bOk = bFile ? QFile::copy(strTo, strFrom) : copyDirRecursive(strTo, strFrom, &strErr);  // 20261031 ZJH 文件拷回，目录递归拷回
                if (!bOk) {                     // 20261031 ZJH 没拷回：只记日志
                    QZ_LOGW("StationRename", QStringLiteral("退回时没拷回：%1 → %2 %3").arg(strTo, strFrom, strErr));   // i18n: skip（日志）
                    return;                     // 20261031 ZJH 这一步退不了，接着退别的
                }
                if (bFile) return;       // 20261031 ZJH 文件不用改写清单
                // 20261031 ZJH 遍历拷回来的全部 .json
                QDirIterator it(strFrom, {QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {   // 20261025 ZJH 版本清单
                    const QString strFile = it.next();  // 20261031 ZJH 下一个 json
                    // 20261031 ZJH 不在 versions 目录下的：不是版本清单
                    if (!QDir::cleanPath(QDir(strFrom).relativeFilePath(strFile)).split(QLatin1Char('/')).contains(QStringLiteral("versions"))) continue;
                    QJsonObject o;                      // 20261031 ZJH 这份清单
                    // 20261031 ZJH 读不了或不涉及：跳过
                    if (!readJsonObject(strFile, &o, nullptr) || !renameStationInManifest(o, back)) continue;
                    QString strE;                       // 20261031 ZJH 写回失败的原因（退回时不再报）
                    // 20261031 ZJH 把改写回源名字的清单原子写回
                    foundation::writeFileAtomic(strFile, QJsonDocument(o).toJson(QJsonDocument::Indented), false, &strE);
                }
            });
            continue;
        }
        // 20261031 ZJH 拷：别的方案也有同名工位
        if (d.bCopy) {
            QString strErr;  // 20261031 ZJH 拷失败的原因
            const bool bOk = d.bFile ? QFile::copy(d.strFrom, d.strTo) : copyDirRecursive(d.strFrom, d.strTo, &strErr);  // 20261031 ZJH 文件直接拷，目录递归拷
            if (!bOk) {      // 20261031 ZJH 没拷成
                if (d.bFile) QFile::remove(d.strTo);  // 20261031 ZJH 文件：删掉可能拷了一半的
                // 20261029 ZJH 审核 P3c（P2e 报）：目录改用 removeTreeNoFollow（链接 / 联接点只删它自己），与仓库「不用 removeRecursively」的约定一致
                else foundation::removeTreeNoFollow(d.strTo);   // 20261024 ZJH 拷了一半的删掉
                fnRollback();                       // 20261031 ZJH 倒着退回已做的
                // 20261031 ZJH 告诉调用方没拷成并已退回
                return fail(pErr, QCoreApplication::translate("StationRename", "资产目录没拷成（%1），已退回").arg(strErr.isEmpty() ? d.strFrom : strErr));
            }
            const QString strTo = d.strTo;       // 20261031 ZJH 退回闭包要的值拷贝
            const bool bFile = d.bFile;          // 20261031 ZJH 退回闭包要的值拷贝
            vecUndo.push_back([strTo, bFile] {   // 20261024 ZJH 退：删掉拷出来的
                if (bFile) QFile::remove(strTo);   // 20261029 ZJH 文件：删掉
                else foundation::removeTreeNoFollow(strTo);    // 20261029 ZJH 审核 P3c：目录用 removeTreeNoFollow（同上，不钻链接 / 联接点）
            });
        } else {  // 20261031 ZJH 搬
            // 20261031 ZJH 搬不动（可能被占用）
            if (!moveEntry(d.strFrom, d.strTo)) {
                fnRollback();  // 20261031 ZJH 倒着退回已做的
                // 20261031 ZJH 点名搬不动的源与目标
                return fail(pErr, QCoreApplication::translate("StationRename", "资产目录搬不动（%1 → %2，可能有文件正被占用），已退回").arg(d.strFrom, d.strTo));
            }
            const QString strFrom = d.strFrom;  // 20261031 ZJH 退回闭包要的值拷贝
            const QString strTo = d.strTo;      // 20261031 ZJH 退回闭包要的值拷贝
            // 20261031 ZJH 退：从新名搬回原名
            vecUndo.push_back([strFrom, strTo] {
                if (!moveEntry(strTo, strFrom)) QZ_LOGW("StationRename", QStringLiteral("退回时没搬回：%1 → %2").arg(strTo, strFrom));   // i18n: skip（日志）
            });
        }
    }
    // 20261024 ZJH ② 文件：原子写（留 .bak）；退 = 写回原内容
    for (const RenameDiskPlan::FileStep& f : plan.vecFiles) {
        QByteArray baOld;   // 20261024 ZJH 原内容（目录搬完之后在新位置读）
        {
            QFile fr(f.strPath);  // 20261031 ZJH 要改写的文件（目录已搬完）
            if (fr.open(QIODevice::ReadOnly)) baOld = fr.readAll();  // 20261031 ZJH 读得到就留原内容
        }
        QString strErr;           // 20261031 ZJH 写失败的原因
        if (!foundation::writeFileAtomic(f.strPath, f.baNew, /*bKeepBak*/true, &strErr)) {
            fnRollback();         // 20261031 ZJH 倒着退回已做的
            // 20261031 ZJH 点名写不成的文件
            return fail(pErr, QCoreApplication::translate("StationRename", "%1 写不成（%2），已退回").arg(QFileInfo(f.strPath).fileName(), strErr));
        }
        const QString strPath = f.strPath;                   // 20261031 ZJH 退回闭包要的路径拷贝
        // 20261031 ZJH 退：写回原内容
        vecUndo.push_back([strPath, baOld] {
            QString strE;  // 20261031 ZJH 写回失败的原因
            if (!foundation::writeFileAtomic(strPath, baOld, /*bKeepBak*/false, &strE)) QZ_LOGW("StationRename", QStringLiteral("退回时 %1 没写回：%2").arg(strPath, strE));   // i18n: skip（日志）
        });
    }
    if (pUndo) *pUndo = [vecUndo] { for (int i = static_cast<int>(vecUndo.size()) - 1; i >= 0; --i) vecUndo[i](); };   // 20261024 ZJH 整体退回
    return true;  // 20261031 ZJH 全部做完
}

}  // namespace quartz::app
