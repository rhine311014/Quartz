#pragma once
// 20260925 ZJH B2 第二段：「选…」弹出的那个窗（阿丘「变量链接」blbc3.png 的做法，补上它缺的搜索框）。
// 候选与格式由 FieldPicker（纯逻辑，有用例）算好传进来，本窗只摆与收。
#include "FieldPicker.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

class QWidget;

namespace quartz::ui {

// 20260925 ZJH 弹窗选引用。返回真 = 点了确定，*pOut 是要写回参数框的新文本。
//   nFormat    —— vision::NodeRefFormat 的整数值（pickerFormatOf 给的）：
//                 BareName 单选一个节点；NameList 勾选若干节点（分号相连）；
//                 FieldRef 单选一个「节点.字段」；Template 在原文末尾追加一个 {节点.字段}
//   lstNodes   —— 上游节点（upstreamNodes）
//   vecFields  —— 候选字段（fieldCandidates）
//   fnValue    —— 「节点.字段」→ 上一次试跑的值预览；空函数 = 不显示值列
//   strCurrent —— 参数框当前的文本（预选中用；NameList 里不在候选中的名字原样保留，不静默删掉）
bool pickNodeRef(QWidget* pParent, const QString& strLabel, int nFormat, const QStringList& lstNodes,
                 const QVector<FieldCand>& vecFields, const std::function<QString(const QString&)>& fnValue,
                 const QString& strCurrent, QString* pOut, const QString& strFootHint = QString());   // 20260928 ZJH ⑤a P4：底部提示（空 = 不显示）

}
