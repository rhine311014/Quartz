#pragma once
// 20260925 ZJH B2 第二段（阿丘「变量链接」窗口 blbc3.png：左边模块、右边类型/名称/值）：
// **跨节点引用改成「选」**。判定的 useNodes 与规则左右字段、几何运算的 nodeA/nodeB、发送模板里的 {名.字段}——
// 原先全靠手敲：得先知道上游节点叫什么、它有哪些输出字段、字段名怎么拼，敲错一个字就读一个不存在的键，不报错。
//
// 本文件是不含部件的那一半：候选从哪来、怎么排、哪些参数要给「选…」。选择窗在 FieldPickerDialog。
// 候选只在界面上现算，不改 ParamSpec、不进参数签名。
#include "FieldDesc.h"   // 20260925 ZJH B2：结果页按算子的输出声明列行
#include "Flow.h"
#include "NodeRefCheck.h"   // 20260928 ZJH ⑤a：RefNeed（候选按「这个参数要什么」收，与体检同一判据）
#include "ToolRegistry.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

// 20260925 ZJH 一个候选字段
struct FieldCand {
    QString strNode;      // 节点名
    QString strField;     // 字段名（写进参数的就是「节点名.字段名」）
    QString strDisplay;   // 字段的中文显示名（算子 outputFields 给的）
    QString strUnit;      // 单位
    int     nType = 0;    // QMetaType::Type
    bool    bNumeric = false;   // 数值类（判定只收这一类）
    int     nElemType = 0;      // 20260928 ZJH ⑤a：列表字段的元素类型（FieldDesc::nElemType，类型列写「多值·小数」用）
};

// 20260925 ZJH **全部上游节点**：沿入边往回做广度优先，所有祖先都算，不只沿第一个前驱那一条链——
// 判定常常同时吃两条支路的结果。按流程拓扑序排（成环时退回存放顺序）。不含自己
QStringList upstreamNodes(const vision::Flow& flow, const QString& strNode);

// 20260925 ZJH 上游每个节点的输出字段（造一个临时实例问 outputFields，与「输出」页同一个做法）。
// bNumericOnly：只留数值类（判定规则比的是数）。按上游节点的拓扑序、每个节点内按算子声明的顺序
// 20260927 ZJH ④：bNoImages——不列图像与坐标系（条件源要的是标量：真假 / 数 / 文字，模板名是文字，不能按「只留数值」滤掉）
QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, bool bNumericOnly, bool bNoImages = false);
// 20260928 ZJH ⑤a：按「这个参数要什么」收候选（vision::refNeedOf 给出、vision::fieldFits 判），与引用体检同一判据——
// 模板不再列多值 / 图，判定 / PLC 写只列数值标量，条件源列数值 / 文字（含列表）但不列检查项这类结构
QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, vision::RefNeed need);

// 20260928 ZJH ⑤a P4：判定规则（只收单值）选字段时，上游另有多值字段的话给选择窗底部的一句话（产品评审第 4 条：多值不在候选里，
// 不说的话用户找不到「多值取法」）。vecWithLists = 按「一个数或数值列表」收的候选；没有多值字段返回空串
// 20261011 ZJH Q2b-T2：同上一个（按「这个参数要什么」收），但候选工具由调用方给——工作区的「连接自…」列不在下游的全部工具，不只是已连上的上游
QVector<FieldCand> fieldCandidatesFrom(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QString& strNode, vision::RefNeed need, const QStringList& lstSources);
QString multiValueHint(const QVector<FieldCand>& vecWithLists);  // 20261031 ZJH 上游另有多值字段时给选择窗底部的提示，没有返回空串

// 20260925 ZJH 这个参数要不要给「选…」、选什么。返回 NodeRefFormat 的整数值；-1 = 不给。
// 输入图键（imageFrom / imageFromB）不在此列——它们已经有下拉与多键选择器；PLC 写表是整张表，另有表格编辑器的计划
int pickerFormatOf(const QString& strType, const QString& strKey);

// 20260925 ZJH 试跑值预览：单值直接写，多值写前三个再报个数（「1.2, 3.4, 5.6 …（共 30 个）」）；空 = 「—」
QString scalarPreview(const QVariantList& lst);
// 20260928 ZJH ⑤a：多值逐个带序号列全（「1：0.93\n2：0.88 …」，最多 64 个），给悬停提示用——预览只写前三个，料盘上第 4–6 个原先看不到
QString scalarListing(const QVariantList& lst);

// 20260925 ZJH P3 复查 R7：节点名单（NodeRefFormat::NameList，目前只有判定「参与节点」useNodes）——**空 = 全部上游**。
// 打开选择窗时勾哪些：空值全勾（与实际参与的一致；原先一个都不勾，看到的与事实相反），否则按原值（去首尾空白）
QStringList nameListInitialChecks(const QString& strCurrent, const QStringList& lstNodes);
// 确定时写回什么：原值为空且仍全勾 → 空串（保持「全部上游」，以后新连的上游也自动参与）；
// 其余按上游顺序收勾上的，再把原值里不在候选中的名字原样留在后面（用户没在窗里看见它们，不该被悄悄删掉）
QString nameListResult(const QStringList& lstChecked, const QString& strCurrent, const QStringList& lstNodes);

// 20260925 ZJH 输出字段的类型写成人话（小数 / 整数 / 是否 / 文字；其余退回 Qt 类型名）。选择窗与结果页共用
QString fieldTypeText(int nType);
// 20260928 ZJH ⑤a：按声明写类型——列表写「多值·小数」「多值·文字」，检查项 / 叠加写「检查项」「叠加」，位姿列表写「多值·位姿」，
// 不再显示原始的「QVariantList」（产品评审：技术员看字段类型是在选择窗与结果页）。标量同 fieldTypeText(int)
QString fieldTypeText(const abi::FieldDesc& fd);

// 20260925 ZJH B2 第三段：编辑器右栏「结果」页的一行（阿丘右上常驻的「模块输出」mksc.png）
struct NodeResultRow {
    QString strField;     // 字段名（引用时写「节点.字段」的那个）
    QString strDisplay;   // 中文显示名
    QString strType;      // 类型（人话）
    QString strValue;     // 上一次试跑的值预览；没有 = 「—」
    QString strUnit;      // 单位
    bool    bHasValue = false;  // 20261031 ZJH 有没有上一次试跑的值
    // 20260928 ZJH ⑤a：悬停提示。值列：多值时逐个带序号列全（预览只写前三个）；类型列：同轴字段同序的说明。空 = 用 strValue / 不设
    QString strValueTip;
    QString strTypeTip;         // 20261031 ZJH 类型列的悬停提示，空则不设
};
// 按算子的输出声明逐个列，值从上一次试跑的标量表里按「节点.字段」取
QVector<NodeResultRow> nodeResultRows(const QString& strNode, const QVector<abi::FieldDesc>& vecFields,
                                      const QHash<QString, QVariantList>& mapScalars);
// 20260928 ZJH ⑤a P5：结果页与输出页列不列这个字段——位姿列表（bases，元素是六元组）本期没有消费方、嵌套列表预览也没意义，两处都不列。
// 两处共用这一条判据（输出页是 QWidget，测试进程只起 QCoreApplication 建不了它，判据放这里才有用例守着）
bool listedOnResultPages(const abi::FieldDesc& fd);

// 20260928 ZJH ⑤b R8：结果页与输出页看一个节点的输出——按「区外读者」看（与体检、拾取器同一个 readerFieldsOf；读者名空 = 不在任何区里）。
// 节点在合法的逐个检测区里 → 标量字段是多值·逐个（显示名带「（逐个）」），另多一行「通过（逐个）」；不在区里 / 源自己 → 原声明。
// pstrRegion 非空时带回它所在区的源名（空 = 不在区里），输出页据此整页置灰（裁定 2：对外只要工位总结论）
QVector<abi::FieldDesc> outsideViewFields(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode,
                                          QString* pstrRegion = nullptr);
// 20260928 ZJH ⑤b：输出页整页置灰时提示行与悬停写的那句话（输出页是 QWidget 建不了，文字放这里让用例守着）
QString instanceOutputNote(const QString& strRegion);

}
