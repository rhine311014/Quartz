#pragma once
// 20260914 ZJH M1-T4（学基恩士 K11「勾选输出」）：节点设置窗口的「输出」页——这个节点产出的字段里，
// 勾哪几个送给上位机 / PLC。
//
// 勾选结果存进方案里该节点的 extra["outputs"]（一个字段名数组）。存 extra 而不是 params：
// 它不是算子的参数（算子对"谁要看我的结果"一无所知，也不该知道），是**输出分配**——总体计划把它的
// 消费方定在 M4 的输出分配表。今天 SendResult 是把所有 `*.ok` 一律发出去；等 M4 接上这个键，
// 发什么就由这一页说了算。**本页只写不读发送逻辑**，所以它现在改了什么也不会影响正在跑的通信——
// 这一点在页面提示里明说，免得现场以为勾了就生效。
//
// 分层：字段表由窗口喂（它才有 registry），写回经注入回调（同 JudgePage 的做法），本类不认识 Solution
#include "FieldDesc.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>

class QListWidget;
class QLabel;

namespace quartz::ui {

class OutputPage : public QWidget {
    Q_OBJECT
public:
    // 20260914 ZJH 把勾选结果写回方案。返回成不成，失败原因写进 pErr
    using SaveFn = std::function<bool(const QStringList& lstSelected, QString* pErr)>;

    explicit OutputPage(QWidget* pParent = nullptr);

    void setSaveFn(SaveFn fn) { m_fnSave = std::move(fn); }
    // 20260914 ZJH 换节点时窗口喂：这个节点能产出哪些字段 + 方案里已经勾了哪些。
    // bMultiRow 的字段（一次产出多行，比如斑点的每一块）也列出来但标注——上位机那边收多行要另有约定
    // 20260928 ZJH ⑤b：strRegion 非空 = 这个节点在该源的逐个检测区里——逐个结果不对外发（裁定 2），整页置灰、提示行说为什么；
    // 已勾的照旧显示（方案里存的那份不动，出了区自然恢复）
    void setFields(const QVector<abi::FieldDesc>& vecFields, const QStringList& lstSelected, const QString& strRegion = QString());
    QStringList selectedFields() const;

private:
    void onToggled();

    QListWidget* m_pList = nullptr;
    QLabel*      m_pHint = nullptr;
    SaveFn       m_fnSave;
    bool         m_bLoading = false;   // 20260914 ZJH setFields 灌表时挡住 itemChanged，免得灌一半就写回
};

}
