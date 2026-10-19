// 20261019 ZJH Q14g-T1：见 UiI18n.h 头注
#include "UiI18n.h"
#include "UiCatalog.h"      // 20261019 ZJH 种类规格（哪些属性是文字）
#include "DataVizModel.h"   // 20261019 ZJH 表格单元格属性（uiTableCellsFromProp / ToProp）
#include "I18n.h"           // 20261019 ZJH 认得的语言代码

#include <QCoreApplication>
#include <QXmlStreamReader>

#include <algorithm>   // 20261019 ZJH std::find_if
#include <QXmlStreamWriter>

namespace quartz::ui {

namespace {

// 20261019 ZJH 单元格的译文键「cells:<行>,<列>」
QString cellKey(int nRow, int nCol) {
    return QStringLiteral("cells:%1,%2").arg(nRow).arg(nCol);   // 20261019 ZJH 键
}

// 20261019 ZJH 文字类属性里不翻的键：组合框 / 单选组的值清单是写进参数的值（翻了写进去的就是英文值），是数据不是给人读的字
bool isValueKey(const char* szKey) {
    return qstrcmp(szKey, "items") == 0;   // 20261019 ZJH 值清单
}

// 20261019 ZJH 可翻的文字：（键, 源文字）按规格顺序；文字类属性都算（源文字空也算：先填译文后写源文字照样能用），单元格只算有固定文字的
QVector<QPair<QString, QString>> translatableTexts(const QString& strKind, const QVariantMap& mapProps) {
    QVector<QPair<QString, QString>> vec;   // 20261019 ZJH 结果
    const UiKindSpec* pKind = uiKindSpec(strKind);   // 20261019 ZJH 种类规格
    if (!pKind) return vec;   // 20261019 ZJH 认不出的种类：没有
    for (const UiPropSpec& p : pKind->vecProps) {   // 20261019 ZJH 按规格顺序
        if (p.eType == UiPropType::Text && !isValueKey(p.szKey))   // 20261019 ZJH 文字类属性（值清单除外）
            vec.append({QLatin1String(p.szKey), mapProps.value(QLatin1String(p.szKey)).toString()});   // 20261019 ZJH 键与源文字
        if (p.eType == UiPropType::Cells) {   // 20261019 ZJH 表格单元格：有固定文字的格
            const int nRows = mapProps.value(QStringLiteral("rows"), 1).toInt();   // 20261019 ZJH 行数
            const int nCols = mapProps.value(QStringLiteral("cols"), 1).toInt();   // 20261019 ZJH 列数
            for (const UiTableCell& c : uiTableCellsFromProp(mapProps.value(QLatin1String(p.szKey)), nRows, nCols)) {   // 20261019 ZJH 每个非空格
                // 20261019 ZJH 有文字才可翻；评审 B-D1：连了开放项的格运行时显示值（文字被盖住），不可翻
                if (!c.strText.isEmpty() && c.strExpose.isEmpty()) vec.append({cellKey(c.nRow, c.nCol), c.strText});
            }
        }
    }
    return vec;   // 20261019 ZJH 交回
}

// 20261019 ZJH 认得的非源语言（导入 / 收拾按它）
QStringList targetLanguages() {
    QStringList lst = i18n::languageCodes();   // 20261019 ZJH zh / en
    lst.removeAll(uiSourceLanguage());   // 20261019 ZJH 去掉源语言
    return lst;   // 20261019 ZJH 交回
}

}  // namespace

// 20261019 ZJH 源语言（见头文件）
QString uiSourceLanguage() {
    return i18n::languageCodes().value(0, QStringLiteral("zh"));   // 20261019 ZJH 第一个是缺省（中文）
}

// 20261019 ZJH 可翻的键（见头文件）
QStringList uiTranslatableKeys(const QString& strKind, const QVariantMap& mapProps) {
    QStringList lst;   // 20261019 ZJH 结果
    for (const auto& pr : translatableTexts(strKind, mapProps)) lst << pr.first;   // 20261019 ZJH 只要键
    return lst;   // 20261019 ZJH 交回
}

// 20261019 ZJH 某键在某语言的译文（见头文件）
QString uiTranslation(const QVariantMap& mapProps, const QString& strLang, const QString& strKey) {
    return mapProps.value(QLatin1String(kUiI18nKey)).toMap().value(strLang).toMap().value(strKey).toString();   // 20261019 ZJH 一层层取（缺哪层都是空）
}

// 20261019 ZJH 设一个译文（见头文件）
QVariantMap uiWithTranslation(const QVariantMap& mapProps, const QString& strLang, const QString& strKey, const QString& strText) {
    QVariantMap out = mapProps;   // 20261019 ZJH 拷一份
    QVariantMap mapAll = out.value(QLatin1String(kUiI18nKey)).toMap();   // 20261019 ZJH 全部语言
    QVariantMap mapLang = mapAll.value(strLang).toMap();   // 20261019 ZJH 这种语言
    const QString str = strText.trimmed();   // 20261019 ZJH 去空白
    if (str.isEmpty()) mapLang.remove(strKey);   // 20261019 ZJH 空 = 去掉
    else mapLang.insert(strKey, str);   // 20261019 ZJH 设
    if (mapLang.isEmpty()) mapAll.remove(strLang);   // 20261019 ZJH 这种语言一条都没有了：去掉
    else mapAll.insert(strLang, mapLang);   // 20261019 ZJH 写回
    if (mapAll.isEmpty()) out.remove(QLatin1String(kUiI18nKey));   // 20261019 ZJH 一条都没有了：去掉整个键
    else out.insert(QLatin1String(kUiI18nKey), mapAll);   // 20261019 ZJH 写回
    return out;   // 20261019 ZJH 交回
}

// 20261019 ZJH 套译文（见头文件）
QVariantMap uiTranslatedProps(const QString& strKind, const QVariantMap& mapProps, const QString& strLang) {
    QVariantMap out = mapProps;   // 20261019 ZJH 拷一份
    out.remove(QLatin1String(kUiI18nKey));   // 20261019 ZJH 控件用不着
    if (strLang.isEmpty() || strLang == uiSourceLanguage()) return out;   // 20261019 ZJH 源语言：原样
    const QVariantMap mapLang = mapProps.value(QLatin1String(kUiI18nKey)).toMap().value(strLang).toMap();   // 20261019 ZJH 这种语言的译文
    if (mapLang.isEmpty()) return out;   // 20261019 ZJH 一条都没有：原样
    const UiKindSpec* pKind = uiKindSpec(strKind);   // 20261019 ZJH 种类规格
    if (!pKind) return out;   // 20261019 ZJH 认不出的种类：原样
    for (const UiPropSpec& p : pKind->vecProps) {   // 20261019 ZJH 每个属性
        const QString strKey = QLatin1String(p.szKey);   // 20261019 ZJH 键
        if (p.eType == UiPropType::Text && !isValueKey(p.szKey)) {   // 20261019 ZJH 文字类（值清单除外）：有非空译文就换
            const QString str = mapLang.value(strKey).toString();   // 20261019 ZJH 译文
            if (!str.isEmpty()) out.insert(strKey, str);   // 20261019 ZJH 换
        } else if (p.eType == UiPropType::Cells) {   // 20261019 ZJH 单元格：逐格换文字
            const int nRows = mapProps.value(QStringLiteral("rows"), 1).toInt();   // 20261019 ZJH 行数
            const int nCols = mapProps.value(QStringLiteral("cols"), 1).toInt();   // 20261019 ZJH 列数
            QVector<UiTableCell> vec = uiTableCellsFromProp(mapProps.value(strKey), nRows, nCols);   // 20261019 ZJH 单元格
            for (UiTableCell& c : vec) {   // 20261019 ZJH 每格
                const QString str = mapLang.value(cellKey(c.nRow, c.nCol)).toString();   // 20261019 ZJH 这格的译文
                if (!str.isEmpty() && !c.strText.isEmpty()) c.strText = str;   // 20261019 ZJH 有固定文字、有译文：换
            }
            out.insert(strKey, uiTableCellsToProp(vec));   // 20261019 ZJH 写回
        }
    }
    return out;   // 20261019 ZJH 交回
}

// 20261019 ZJH 收拾 i18n（见头文件）
QVariantMap uiNormalizeI18n(const QString& strKind, const QVariantMap& mapProps) {
    QVariantMap out = mapProps;   // 20261019 ZJH 拷一份
    if (!out.contains(QLatin1String(kUiI18nKey))) return out;   // 20261019 ZJH 没有：原样
    const QStringList lstKeys = uiTranslatableKeys(strKind, mapProps);   // 20261019 ZJH 此刻可翻的键
    const QVariantMap mapAll = out.value(QLatin1String(kUiI18nKey)).toMap();   // 20261019 ZJH 全部语言（不是对象 = 空）
    QVariantMap mapKeep;   // 20261019 ZJH 收拾好的
    for (const QString& strLang : targetLanguages()) {   // 20261019 ZJH 认得的非源语言
        const QVariantMap mapLang = mapAll.value(strLang).toMap();   // 20261019 ZJH 这种语言
        QVariantMap mapLangKeep;   // 20261019 ZJH 收拾好的这种语言
        for (auto it = mapLang.constBegin(); it != mapLang.constEnd(); ++it) {   // 20261019 ZJH 每条
            if (it.value().typeId() != QMetaType::QString) continue;   // 20261019 ZJH 不是字符串：丢
            const QString str = it.value().toString().trimmed();   // 20261019 ZJH 去空白
            if (str.isEmpty() || !lstKeys.contains(it.key())) continue;   // 20261019 ZJH 空 / 不可翻（属性没了、单元格没了）：丢
            mapLangKeep.insert(it.key(), str);   // 20261019 ZJH 收下
        }
        if (!mapLangKeep.isEmpty()) mapKeep.insert(strLang, mapLangKeep);   // 20261019 ZJH 有才收
    }
    if (mapKeep.isEmpty()) out.remove(QLatin1String(kUiI18nKey));   // 20261019 ZJH 一条都没有：去掉
    else out.insert(QLatin1String(kUiI18nKey), mapKeep);   // 20261019 ZJH 写回
    return out;   // 20261019 ZJH 交回
}

// 20261019 ZJH 视图名（见头文件）
QString uiViewName(const UiView& view, const QString& strLang) {
    if (strLang.isEmpty() || strLang == uiSourceLanguage()) return view.strName;   // 20261019 ZJH 源语言
    const QString str = view.mapNames.value(strLang).trimmed();   // 20261019 ZJH 译文
    return str.isEmpty() ? view.strName : str;   // 20261019 ZJH 没有译文用名字
}

// 20261019 ZJH 收拾视图名译文（见头文件）
QMap<QString, QString> uiNormalizeViewNames(const QMap<QString, QString>& mapNames) {
    QMap<QString, QString> out;   // 20261019 ZJH 收拾好的
    for (const QString& strLang : targetLanguages()) {   // 20261019 ZJH 认得的非源语言
        const QString str = mapNames.value(strLang).trimmed();   // 20261019 ZJH 去空白
        if (!str.isEmpty()) out.insert(strLang, str);   // 20261019 ZJH 非空才收
    }
    return out;   // 20261019 ZJH 交回
}

// 20261019 ZJH 导出 .ts（见头文件）
QString uiExportTs(const UiDoc& doc, const QString& strLang) {
    QString strXml;   // 20261019 ZJH 结果
    QXmlStreamWriter w(&strXml);   // 20261019 ZJH 写 XML
    w.setAutoFormatting(true);   // 20261019 ZJH 缩进（好读、好比对）
    w.writeStartDocument();   // 20261019 ZJH <?xml …?>
    w.writeDTD(QStringLiteral("<!DOCTYPE TS>"));   // 20261019 ZJH Qt 的 .ts
    w.writeStartElement(QStringLiteral("TS"));   // 20261019 ZJH 根
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("2.1"));   // 20261019 ZJH 版本
    w.writeAttribute(QStringLiteral("sourcelanguage"), uiSourceLanguage());   // 20261019 ZJH 评审 B-D9：源语言（不写 Linguist 当成 POSIX / 英语）
    w.writeAttribute(QStringLiteral("language"), strLang);   // 20261019 ZJH 目标语言
    const auto message = [&w](const QString& strSource, const QString& strComment, const QString& strTr) {   // 20261019 ZJH 写一条
        w.writeStartElement(QStringLiteral("message"));   // 20261019 ZJH <message>
        w.writeTextElement(QStringLiteral("source"), strSource);   // 20261019 ZJH 源文字
        w.writeTextElement(QStringLiteral("comment"), strComment);   // 20261019 ZJH 对号用
        w.writeStartElement(QStringLiteral("translation"));   // 20261019 ZJH <translation>
        if (strTr.isEmpty()) w.writeAttribute(QStringLiteral("type"), QStringLiteral("unfinished"));   // 20261019 ZJH 没译：标未完成
        w.writeCharacters(strTr);   // 20261019 ZJH 译文
        w.writeEndElement();   // 20261019 ZJH </translation>
        w.writeEndElement();   // 20261019 ZJH </message>
    };
    for (const UiView& v : doc.vecViews) {   // 20261019 ZJH 每个视图一个上下文
        w.writeStartElement(QStringLiteral("context"));   // 20261019 ZJH <context>
        w.writeTextElement(QStringLiteral("name"), v.strName);   // 20261019 ZJH 上下文 = 视图名
        message(v.strName, v.strId + QStringLiteral("//name"), v.mapNames.value(strLang));   // 20261019 ZJH 视图名本身
        for (const UiWidget& wd : v.vecWidgets) {   // 20261019 ZJH 每个控件
            for (const auto& pr : translatableTexts(wd.strKind, wd.mapProps)) {   // 20261019 ZJH 每条可翻的文字（键, 源文字）
                if (pr.second.trimmed().isEmpty()) continue;   // 20261019 ZJH 空文字不用翻
                message(pr.second, v.strId + QLatin1Char('/') + wd.strId + QLatin1Char('/') + pr.first, uiTranslation(wd.mapProps, strLang, pr.first));   // 20261019 ZJH 一条
            }
        }
        w.writeEndElement();   // 20261019 ZJH </context>
    }
    w.writeEndElement();   // 20261019 ZJH </TS>
    w.writeEndDocument();   // 20261019 ZJH 收尾
    return strXml;   // 20261019 ZJH 交回
}

// 20261019 ZJH 导入的本体（按字节 / 按字两种输入共用）：读一份 .ts，按对号写进文档的拷贝
static UiDoc importTsFrom(QXmlStreamReader& r, const UiDoc& doc, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy, int* pnStale) {
    UiDoc out = doc;   // 20261019 ZJH 拷一份改
    int nApplied = 0;   // 20261019 ZJH 写进的条数
    int nUnmatched = 0;   // 20261019 ZJH 对不上的条数
    int nStale = 0;   // 20261019 ZJH 源文字变了的条数
    bool bSawTs = false;   // 20261019 ZJH 见没见到 <TS>
    QString strTsLang;   // 20261019 ZJH <TS language="…">
    QString strComment;   // 20261019 ZJH 当前 message 的 comment
    QString strSource;   // 20261019 ZJH 当前 message 的源文字（导出时的样子）
    QString strTr;   // 20261019 ZJH 当前 message 的译文
    while (!r.atEnd()) {   // 20261019 ZJH 逐个记号
        r.readNext();   // 20261019 ZJH 下一个
        if (r.isStartElement() && r.name() == QLatin1String("TS")) {   // 20261019 ZJH 是 .ts
            bSawTs = true;   // 20261019 ZJH 记下
            strTsLang = r.attributes().value(QLatin1String("language")).toString();   // 20261019 ZJH 文件说自己是哪种语言的
        } else if (r.isStartElement() && r.name() == QLatin1String("message")) { strComment.clear(); strSource.clear(); strTr.clear(); }   // 20261019 ZJH 一条开始
        else if (r.isStartElement() && r.name() == QLatin1String("source")) strSource = r.readElementText();   // 20261019 ZJH 源文字
        else if (r.isStartElement() && r.name() == QLatin1String("comment")) strComment = r.readElementText();   // 20261019 ZJH 对号
        else if (r.isStartElement() && r.name() == QLatin1String("translation"))   // 20261019 ZJH 译文（unfinished 也收：有字就算；评审 A-M4：<numerusform> 等子元素的字也收）
            strTr = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        else if (r.isEndElement() && r.name() == QLatin1String("message")) {   // 20261019 ZJH 一条结束：写进去
            if (strTr.isEmpty()) continue;   // 20261019 ZJH 没译：不动
            const QStringList lst = strComment.split(QLatin1Char('/'));   // 20261019 ZJH 视图编号 / 控件编号 / 键
            const int nView = lst.size() >= 3 ? out.viewIndex(lst.at(0)) : -1;   // 20261019 ZJH 视图
            if (nView < 0) { ++nUnmatched; continue; }   // 20261019 ZJH 没这个视图
            UiView& v = out.vecViews[nView];   // 20261019 ZJH 视图（可写：out 是自己的拷贝）
            if (lst.at(1).isEmpty() && lst.at(2) == QLatin1String("name")) {   // 20261019 ZJH 视图名
                if (strSource != v.strName) { ++nStale; continue; }   // 20261019 ZJH 评审 A-I1：导出之后改了名——旧译文不套
                v.mapNames.insert(strLang, strTr);   // 20261019 ZJH 写
                ++nApplied;   // 20261019 ZJH 记
                continue;   // 20261019 ZJH 下一条
            }
            UiWidget* pW = v.find(lst.at(1));   // 20261019 ZJH 控件
            const QString strKey = lst.mid(2).join(QLatin1Char('/'));   // 20261019 ZJH 键（键里不会有 /，防御）
            if (!pW) { ++nUnmatched; continue; }   // 20261019 ZJH 控件没了
            const QVector<QPair<QString, QString>> vecTexts = translatableTexts(pW->strKind, pW->mapProps);   // 20261019 ZJH 此刻可翻的（键, 源文字）
            const auto it = std::find_if(vecTexts.cbegin(), vecTexts.cend(), [&strKey](const QPair<QString, QString>& pr) { return pr.first == strKey; });   // 20261019 ZJH 这个键
            if (it == vecTexts.cend()) { ++nUnmatched; continue; }   // 20261019 ZJH 键不可翻（值清单、格子没字了）
            if (it->second != strSource) { ++nStale; continue; }   // 20261019 ZJH 评审 A-I1：导出之后改了字——旧译文不套
            pW->mapProps = uiWithTranslation(pW->mapProps, strLang, strKey, strTr);   // 20261019 ZJH 写
            ++nApplied;   // 20261019 ZJH 记
        }
    }
    const auto fail = [&](const QString& strWhy) {   // 20261019 ZJH 整份不收：原文档、计数 0、说原因
        if (pWhy) *pWhy = strWhy;   // 20261019 ZJH 原因
        if (pnApplied) *pnApplied = 0;   // 20261019 ZJH 一条都没写
        if (pnUnmatched) *pnUnmatched = 0;   // 20261019 ZJH 同上
        if (pnStale) *pnStale = 0;   // 20261019 ZJH 同上
        return doc;   // 20261019 ZJH 原文档
    };
    if (r.hasError() || !bSawTs) return fail(QCoreApplication::translate("quartz::ui::UiI18n", "读不出翻译文件（不是 Qt 的 .ts）"));   // 20261019 ZJH 读不出 / 不是 .ts
    // 20261019 ZJH 评审 B-G7：文件说自己是别的语言（en_US 认作 en）——拒（不把法文写成英文）
    const QString strTsBase = strTsLang.section(QLatin1Char('_'), 0, 0).section(QLatin1Char('-'), 0, 0).toLower();   // 20261019 ZJH 语言部分
    if (!strTsBase.isEmpty() && strTsBase != strLang)
        return fail(QCoreApplication::translate("quartz::ui::UiI18n", "这份翻译文件是「%1」的，不是「%2」").arg(strTsLang, strLang));
    if (pnApplied) *pnApplied = nApplied;   // 20261019 ZJH 交回条数
    if (pnUnmatched) *pnUnmatched = nUnmatched;   // 20261019 ZJH 同上
    if (pnStale) *pnStale = nStale;   // 20261019 ZJH 同上
    return out;   // 20261019 ZJH 新文档
}

// 20261019 ZJH 导入 .ts：按字节（见头文件）
UiDoc uiImportTs(const UiDoc& doc, const QByteArray& baXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy, int* pnStale) {
    QXmlStreamReader r(baXml);   // 20261019 ZJH XML 自己认编码声明与 BOM
    return importTsFrom(r, doc, strLang, pnApplied, pnUnmatched, pWhy, pnStale);   // 20261019 ZJH 本体
}

// 20261019 ZJH 导入 .ts：按字（见头文件）
UiDoc uiImportTs(const UiDoc& doc, const QString& strXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy, int* pnStale) {
    QXmlStreamReader r(strXml);   // 20261019 ZJH 已经是字
    return importTsFrom(r, doc, strLang, pnApplied, pnUnmatched, pWhy, pnStale);   // 20261019 ZJH 本体
}

}  // namespace quartz::ui
