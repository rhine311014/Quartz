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
#include <QJsonObject>   // 20261026 ZJH P2-t1：readModelJsonOf 的返回类型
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
    HalconCpp::HRegion  hoMask;  // 20261031 ZJH 掩模区域，bHasMask 为真时才有意义

    QString strInfo;       // 「对比度 低/高/最小 = a/b/c · 层数 N · 训练于 T」
    QString strRefPath;    // 参考图的绝对路径（调用方要点名到文件时用）
    QString strModelStem;  // 资产主干名（绝对路径去扩展名）：<stem>.model.json / <stem>.contours.hobj
};

// 20261026 ZJH P2-t1：模型资产主干名 = 资产文件（modelFile 非空用它、否则 refImage）的绝对路径去掉最后一个扩展名。
// 规则必须与算子 ShapeMatchTool::assetStem 逐字一致（两处算出同一个 stem 才找得到同一份资产）；本函数只管去扩展名（认 '/' 与 '' 两种分隔符）
QString stripLastExtension(const QString& strPath);
// 20261026 ZJH P2-t1：读 <stem>.model.json（读完立刻关句柄：工位线程那边的重训要能改名替换它）；没有 / 读不了 / 不是对象交回空对象
QJsonObject readModelSummary(const QString& strStem);
// 20261026 ZJH P2-t2：只读模型轮廓（.contours.hobj）摆到参考图上（训练域重心 + 原点偏移，同 loadTemplateArtifacts），颜色 eColor；
// 不读参考图（20 MP 图整张读进来太贵）。读不到 / 不是轮廓方言交回空
QVector<abi::OverlayItem> loadReferenceContours(const QString& strStem, abi::OverlayColor eColor);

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

// 20260919 ZJH 用户 09-19 点名看创科：创科 CKVisionBuilder 的模板设置对话框底部有一条**金字塔层次滑块**，
// 拖它就能看模型在每一层长什么样。这件事对本项目格外要紧——09-17 现场栽的那个坑
// （HALCON 自动层数在 20 MP 点阵图上只建 2 层，而用户以为建了 5 层）正是靠"逐层看轮廓"才诊断出来的，
// 当时只能靠临时脚本。本函数把它变成界面里能拖的东西。
//
// 读 `<stem>.gshm` 并逐层取轮廓。**一次读完全部层再放手**，不是每拖一格读一次：
//   · ReadShapeModel 会把整份模型载进内存（09-17 那个 549243 点的模型不小），每格读一次会卡手；
//   · 更要紧的是文件句柄——本文件顶部那条纪律（收尾波 C2）说得很清楚：读侧攥着句柄不放，
//     工位线程那边的重训就写不进去，用户会看到一句莫名其妙的「写训练摘要失败」。
// 失败（没有模型 / 正在重训 / 版本不符）返回空表并把原因写进 pErr——调用方据此把滑块整个藏掉，
// 不报错、不弹框：没有逐层轮廓看只是少一个诊断工具，不影响建模本身
// 20261112 ZJH 走查 A：交回的每一层都已摆到**参考图坐标系**（模型原点 = 训练域重心 + 原点偏移，同 loadReferenceContours；高层轮廓按那一层的分辨率给，
// 先放大 2^(n-1) 倍回到第 1 层的尺度）——原来原样交回模型坐标系，画到参考图上整体落在图外。训练摘要里没有重心键（老模型）时返回空表、pErr 说原因
QVector<QVector<abi::OverlayItem>> loadModelContoursByLevel(const QString& strStem, QString* pErr);

// 20260917 ZJH 「画区域即训练」（用户 09-17 对照基恩士：画完搜索对象就出轮廓，没有"先点训练"这一步）。提交模型区域前先问：
// 这个节点的参考图还能不能当底图——没填 / 文件不在 / 图幅与当前工作图不同，三种情形都该先把当前工作图存成参考图再提交区域
// （#3111 的现场就是第三种：参考图还是 640×512 的示例图，区域却画在 20 MP 工作图上，算子按旧参考图重训、区域整个出界）。
// 图幅相同就不动它：用户特意留的金样参考图不能被顺手换掉，要换走「训练」按钮
enum class RefRefresh { None, NoRef, Missing, SizeMismatch };
// 20261031 ZJH 参考图能不能当底图的检查结果
struct RefCheck {
    RefRefresh why = RefRefresh::None;  // 20261031 ZJH 要不要先把工作图存成参考图，以及原因（None = 不用）
    QString    strText;   // why != None 时的人话：「参考图未设」「参考图文件不存在：…」「参考图 640×512 与当前工作图 5472×3648 图幅不同」
};
// hoWork 未初始化（当前没有图）时一律 None：没有东西可换，照旧提交。图幅只读图头（QImageReader::size），不把 20 MP 参考图整张读进来
RefCheck checkReferenceImage(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                             const HalconCpp::HImage& hoWork);

}   // namespace quartz::ui
