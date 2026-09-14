#pragma once
// 20260914 ZJH M1-T5（学基恩士 K5「判定页」）：节点设置窗口里专门管"合不合格怎么判"的那一页。
// 一张表：检查项 / 当前值 / 下限 / 上限 / 灯，每行一颗「±」——按当前值生成上下限，操作员不必手填两个数。
//
// 分层与全项目一致：±公差怎么算、上下限存在哪两个参数键，都在 JudgeMath（纯函数，有用例）；
// 本类不认识 Solution 也不认识 ToolRegistry——参数规格由窗口喂进来，写回参数经注入的回调。
// 这样"改了公差之后 setParam 被拒"这类事在本类里就是一句提示，不牵扯任何内核类型。
//
// 与「设定」页的分工：设定页从此**不再显示 Judge 档参数**（PropertyPanel::setHiddenTiers），
// 上下限只在这一页改——两处都能改同一个数，用户改了一处看另一处没变，就会以为软件坏了
#include "CheckItem.h"
#include "ParamSpec.h"

#include <QString>
#include <QVariant>
#include <QVector>
#include <QWidget>
#include <functional>

class QTableWidget;
class QLabel;

namespace quartz::ui {

class JudgePage : public QWidget {
    Q_OBJECT
public:
    // 20260914 ZJH 写回一个参数。返回成不成，失败原因写进 pErr（Solution::setParam 的口径）。
    // 由窗口注入——它才知道当前工位/节点与 registry
    using SetParamFn = std::function<bool(const QString& strKey, const QVariant& value, QString* pErr)>;

    explicit JudgePage(QWidget* pParent = nullptr);

    void setSetParamFn(SetParamFn fn) { m_fnSetParam = std::move(fn); }
    // 20260914 ZJH 当前节点的参数规格（判定限的键名从这里解析）。换节点时窗口重新喂
    void setSpecs(const QVector<abi::ParamSpec>& vecSpecs);
    // 20260914 ZJH 这一轮的检查项（当前值/上下限/灯都从这里来）。**只收本节点的**——窗口按节点名过滤后再给。
    // 每次给的是全量快照，与 CheckItemTable::setContent 同一约定
    void setItems(const QVector<abi::CheckItem>& vecItems);

signals:
    // 20260914 ZJH 有一条限值写回成功了。窗口据此重跑一次本地（M1-T4 的"改参自动运行到此"）并刷新设定页
    void limitChanged(const QString& strKey);

private:
    void rebuild();
    void onTolerance(int nRow);   // 「±」被点：弹窗问公差 → JudgeMath 算 → 写回两个键

    QTableWidget*              m_pTable = nullptr;
    QLabel*                    m_pHint = nullptr;
    QVector<abi::ParamSpec>    m_vecSpecs;
    QVector<abi::CheckItem>    m_vecItems;
    SetParamFn                 m_fnSetParam;
};

}
