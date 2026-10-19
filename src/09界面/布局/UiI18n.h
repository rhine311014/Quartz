#pragma once
// ============================================================================
// 20261019 ZJH Q14g-T1：用户在设计页里写的界面文字的多语言（设计 docs/superpowers/specs/2026-10-19-quartz-q14g-translate-zoom-design.md R1–R5、R9–R11，照 MERLIC）。
//   控件的译文放在属性里规格外的键 "i18n"：{"en": {"<属性键>": "…", "cells:<行>,<列>": "…"}}；视图名的译文在 UiView::mapNames。
//   源语言是中文（设计页里直接写的那一份 = i18n::languageCodes() 的第一个）；运行画面按此刻的语言套译文，没有译文用源文字。
//   导出 / 导入 Qt 的 .ts（上下文 = 视图名，comment = 「视图编号/控件编号/键」，视图名是「视图编号//name」），可用 Qt Linguist 翻。
// 都不碰部件：QCoreApplication 用例直接核（TestUiI18n）
// ============================================================================
#include "UiDoc.h"   // 20261019 ZJH 画面文档（视图、控件）

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace quartz::ui {

inline constexpr const char* kUiI18nKey = "i18n";   // 20261019 ZJH 控件属性里放译文的键（规格外：种类表收拾时另行收拾）

// 20261019 ZJH 源语言（设计页直接写的那一份）："zh"
QString uiSourceLanguage();
// 20261019 ZJH 可翻的键：种类规格里「文字」类型的属性键（按规格顺序），表格再加有固定文字的单元格「cells:<行>,<列>」
QStringList uiTranslatableKeys(const QString& strKind, const QVariantMap& mapProps);
// 20261019 ZJH 某键在某语言的译文（没有返回空）
QString uiTranslation(const QVariantMap& mapProps, const QString& strLang, const QString& strKey);
// 20261019 ZJH 设一个译文（去空白后空 = 去掉；一种语言一条都没有了就去掉那种语言；一条都没有了去掉 i18n 键），返回新属性
QVariantMap uiWithTranslation(const QVariantMap& mapProps, const QString& strLang, const QString& strKey, const QString& strText);
// 20261019 ZJH 套译文：语言是源语言 / 空 → 原样；否则可翻的属性与单元格文字有非空译文的换成译文。返回的属性去掉 i18n 键（控件用不着）
QVariantMap uiTranslatedProps(const QString& strKind, const QVariantMap& mapProps, const QString& strLang);
// 20261019 ZJH 收拾 i18n：只留认得的非源语言、字符串值、此刻可翻的键；空的去掉（种类表收拾控件属性时调）
QVariantMap uiNormalizeI18n(const QString& strKind, const QVariantMap& mapProps);
// 20261019 ZJH 视图名：有那种语言的非空译文用译文，否则用名字
QString uiViewName(const UiView& view, const QString& strLang);
// 20261019 ZJH 收拾视图名译文：只留认得的非源语言、去空白后非空的（读盘修复时调）
QMap<QString, QString> uiNormalizeViewNames(const QMap<QString, QString>& mapNames);

// 20261019 ZJH 导出某种语言的 .ts（整份文档里可翻的文字；已有译文带上、没有的标 unfinished）
QString uiExportTs(const UiDoc& doc, const QString& strLang);
// 20261019 ZJH 导入：按 comment 对上号把非空译文写进文档（空的不动）；*pnApplied 写进的条数、*pnUnmatched 对不上的条数（视图 / 控件没了、键不可翻）、
// *pnStale 源文字变了的条数（导出之后改过字：旧译文不套，评审 A-I1）。读不出（不是 .ts）/ 文件是别的语言的：返回原文档、计数 0、*pWhy 说原因。
// 按字节的那一个让 XML 自己认编码声明与 BOM（评审 A-M4）；按字的那一个给用例与已经解好的字
UiDoc uiImportTs(const UiDoc& doc, const QByteArray& baXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy = nullptr, int* pnStale = nullptr);
UiDoc uiImportTs(const UiDoc& doc, const QString& strXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy = nullptr, int* pnStale = nullptr);

}  // namespace quartz::ui
