#pragma once
// 20260909 ZJH U1-e B（设计 §4.1）：模板资产读取的**唯一**实现——把参考图、训练摘要（.model.json）、模型轮廓
// （.contours.hobj）、掩模（maskFile）、负区域（clutterFile）读成一份"可以直接画的东西"。
//
// 为什么要从 NodeSetupController::beginInspect 里搬出来：这段逻辑原来只服务「检视」那一条链（进检视模式 →
// 叠到大图上 → 关掉），而 U1-e 要让模板制作界面**常驻**显示同一份东西（用户 12:02 原话「制作模板界面增加一个
// 浏览窗显示提取到的模板图片和轮廓掩模」）。两个消费者、同一份资产，读文件那一段就必须只有一份——它里面全是
// 「stem 规则要与算子逐字一致」「缺键校验不能省」「读完立刻关句柄否则算子重训写不进去」这类踩过坑才写对的
// 细节（见 .cpp 内逐条注释），复制一份必然分叉成"检视看到的"与"浏览窗看到的"不是同一个模型。
//
// 20260909 ZJH **本文件不得依赖任何 QWidget**（硬约束）：单元测试进程只有 QCoreApplication（见 TestMain.cpp），
// 构造部件会直接断言退出。所以这里既不弹框也不碰视图——失败原因写进 strError 交给调用方（控制器照旧弹它那个
// QMessageBox，浏览窗则把同一句话写进信息行），两个消费者对"为什么没有模板"说的是**同一句人话**。
#include "Overlay.h"
#include "Solution.h"

#include <HalconCpp.h>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260909 ZJH 一个节点的模板资产快照。bValid 为假时除 strError 外的字段一律没有意义（不要去读 hoRef）
struct TemplateArtifacts {
    bool    bValid = false;   // 真 = 参考图与训练摘要都读到了，overlays/strInfo 可用
    QString strError;         // bValid 为假时的人话原因（文案与原「检视」弹框逐字一致）

    HalconCpp::HImage         hoRef;       // 参考图（灰度；彩色会转灰度，理由见 loadNodeRefImage）
    QVector<abi::OverlayItem> overlays;    // ROI 框(Info) + 模型轮廓(Ok) + 负区域边界(Ng) + 原点十字(Ok)

    // 20260909 ZJH 掩模不进 overlays：它是**面**不是线，视图那边走 setEditRegion 的半透明填充通道
    // （与区域编辑会话同一种表示），与折线/矩形不是一类图元
    bool                bHasMask = false;
    HalconCpp::HRegion  hoMask;

    QString strInfo;       // 「对比度 低/高/最小 = a/b/c · 层数 N · 训练于 T」
    QString strRefPath;    // 参考图的绝对路径（调用方要点名到文件时用）
    QString strModelStem;  // 资产主干名（绝对路径去扩展名）：<stem>.model.json / <stem>.contours.hobj
};

// 20260909 ZJH 读方案里某节点的一个参数，缺省空串。只读不校验——调用方各自决定"读到空串"该怎么办。
// 从 NodeSetupController::nodeParam 提出来，控制器改为转调本函数（两处同一份实现，不留副本）
QString nodeParamOf(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                    const QString& strKey);

// 20260909 ZJH 读某节点的参考图（refImage，方案里存的是相对 recipes 的路径）。失败时 pErr 写人话原因。
// 从 NodeSetupController::loadRefImage 提出来，理由同上
bool loadNodeRefImage(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                      HalconCpp::HImage* pOut, QString* pErr);

// 20260909 ZJH 读齐一个节点的模板资产。任何一步失败都返回 bValid=false 的结果并把原因写进 strError，
// **不抛异常、不弹框、不打印**——HALCON 异常在内部就地转成文案（调用方多半跑在 Qt 事件循环里，异常穿出去会崩进程）
TemplateArtifacts loadTemplateArtifacts(const vision::Solution& solution, const QString& strStation,
                                        const QString& strNode);

}   // namespace quartz::ui
