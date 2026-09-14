#pragma once
// 20260914 ZJH M1-T7c：向导视图的「上移 / 下移」——在**直线段**里把一个节点与它的前驱/后继换位。
// Quartz 的流程是 DAG，执行顺序由边决定（Flow::topoOrder 同层按名字排，nodes 的存放顺序不影响执行），所以
// "上移"不能像线性列表那样改一下存放顺序就完事——它必须改边：X→A→B→Y 里把 B 上移 = X→B→A→Y。
// 只在有唯一含义时做：被换的两个节点之间恰有一条边，且被越过的那个节点在链上只有这一条进/出边；
// 分叉/汇合处（B 有两个前驱、或 A 有两个后继）"上移"没有唯一含义，拒绝并说明。
// 纯函数：只算出"删哪些边、加哪些边"，真正执行由画布用命令（一步宏）落地，可撤销
#include "Flow.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

struct ReorderPlan {
    QString                   strOther;    // 被换位的另一个节点
    QVector<vision::FlowEdge> vecRemove;   // 先删这些边
    QVector<vision::FlowEdge> vecAdd;      // 再加这些边（顺序：进入边、两者之间、离开边）
};

// 20260914 ZJH bUp=true：strName 与它的唯一前驱换位；bUp=false：与它的唯一后继换位。不能换返回 false 并写 pErr
bool planSwapInChain(const vision::Flow& flow, const QString& strName, bool bUp, ReorderPlan* pPlan, QString* pErr);

}
