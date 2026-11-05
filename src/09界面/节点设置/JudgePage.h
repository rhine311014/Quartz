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
#include "ImageSetStats.h"   // 20260915 ZJH M3-T3：「按图集」要的统计
#include "JudgeMath.h"       // 20260915 ZJH writeLimits 的 LimitKeys
#include "ParamSpec.h"

#include <QString>
#include <QVariant>
#include <QVector>
#include <QWidget>
#include <functional>

class QTableWidget;  // 20261031 ZJH 判定表格，头文件里只用指针
class QLabel;        // 20261031 ZJH 底部提示行

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口的「判定」页：一张表管上下限，每行一颗「±」与「按图集」
class JudgePage : public QWidget {
    Q_OBJECT
public:
    // 20260914 ZJH 写回一个参数。返回成不成，失败原因写进 pErr（Solution::setParam 的口径）。
    // 由窗口注入——它才知道当前工位/节点与 registry
    using SetParamFn = std::function<bool(const QString& strKey, const QVariant& value, QString* pErr)>;

    explicit JudgePage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建表格与提示行，并订阅主题切换

    void setSetParamFn(SetParamFn fn) { m_fnSetParam = std::move(fn); }  // 20261031 ZJH 注入写回参数的回调
    // 20260914 ZJH 当前节点的参数规格（判定限的键名从这里解析）。换节点时窗口重新喂
    void setSpecs(const QVector<abi::ParamSpec>& vecSpecs);
    // 20260929 ZJH P5e-4：当前节点的类型（计算节点的项改的是规则原文那一条，见 limitKeysOf）。换节点时窗口重新喂
    void setNodeType(const QString& strType) { m_strType = strType; }
    // 20260929 ZJH P5e-4：读当前节点某个参数在方案里的现值（计算节点改限要拿 rules 原文）。由窗口注入
    using ParamValueFn = std::function<QVariant(const QString& strKey)>;
    void setParamValueFn(ParamValueFn fn) { m_fnParamValue = std::move(fn); }  // 20261031 ZJH 注入读参数现值的回调
    // 20260914 ZJH 这一轮的检查项（当前值/上下限/灯都从这里来）。**只收本节点的**——窗口按节点名过滤后再给。
    // 每次给的是全量快照，与 CheckItemTable::setContent 同一约定
    void setItems(const QVector<abi::CheckItem>& vecItems);
    // 20260915 ZJH M3-T3 第四项：图集批跑的统计（只给本节点的，窗口按工位/节点过滤后喂）。有了它「图集」列显示
    // "n=20 396~404"，「按图集」按钮按"极值 ± 边距%"生成上下限；没有就显示「—」、按钮灰
    void setImageSetStats(const QVector<ItemStats>& vecStats);

signals:
    // 20260914 ZJH 有一条限值写回成功了。窗口据此重跑一次本地（M1-T4 的"改参自动运行到此"）并刷新设定页
    void limitChanged(const QString& strKey);

private:
    void rebuild();               // 20261031 ZJH 按当前检查项、规格与图集统计重建整张表
    void onTolerance(int nRow);   // 「±」被点：弹窗问公差 → JudgeMath 算 → 写回两个键
    void onFromImageSet(int nRow);   // 20260915 ZJH 「按图集」被点：弹窗问边距% → ImageSetStats 算 → 写回两个键
    // 20260915 ZJH 两条路共用的写回：先下限后上限，第一个失败就停（只写一半比不写更糟）；成功后提示并发 limitChanged
    bool writeLimits(const abi::CheckItem& ci, const LimitKeys& keys, double dMin, double dMax);
    const ItemStats* statsFor(const abi::CheckItem& ci) const;  // 20261031 ZJH 找这一项检查项的图集统计，没有返回空指针

    QTableWidget*              m_pTable = nullptr;              // 20261031 ZJH 判定表格：检查项、当前值、上下限、判定、公差、图集
    QLabel*                    m_pHint = nullptr;               // 20261031 ZJH 底部提示行，写回成败都在这里说
    QVector<abi::ParamSpec>    m_vecSpecs;                      // 20261031 ZJH 当前节点的参数规格，判定限键名从这里解析
    QVector<abi::CheckItem>    m_vecItems;                      // 20261031 ZJH 本节点这一轮的检查项（全量快照）
    // 20260928 ZJH ⑤b P3d（R12）：表格一行一组——逐个检测的同一项 N 条合成一行（groupCheckItems），第 i 行 = 第 i 组
    QVector<CheckItemGroup>    m_vecGroups;
    QVector<ItemStats>         m_vecStats;   // 20260915 ZJH 本节点的图集统计（可空）
    SetParamFn                 m_fnSetParam;       // 20261031 ZJH 写回参数的回调，由窗口注入
    QString                    m_strType;          // 20260929 ZJH P5e-4：当前节点的类型
    ParamValueFn               m_fnParamValue;     // 20260929 ZJH P5e-4：读参数现值
};

}
