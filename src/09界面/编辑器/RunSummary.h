#pragma once
// 20260925 ZJH A6（阿丘 AQVision 对照：模块对话框底栏左侧常驻「执行 · OK/NG · 耗时」）：
// 一次本地试跑之后，**两个常驻位置**该写什么——
//   · 节点设置窗口左下角的「本节点」胶囊：本节点这一轮的结论 + 本节点耗时（+ 整条/到此的总耗时）；
//   · 编辑器流程清单底部那一行：这次本地试跑的整条合计（对应阿丘流程栏底部的「流程总耗时」）。
//
// 为什么要有：原先试跑结论只写在一行会被二十多处其它提示覆盖的提示里，而且只报总耗时——
// 本节点自己的耗时在节点设置窗口里哪儿都看不到，可调金字塔层数、ROI 大小时要看的恰恰是它。
//
// 三条口径（复查时定下的，每条都挡着一句假话）：
//   ① 状态与耗时出自**同一条** NodeBrief——阿丘那边出过「OK 配 NA」的不同步，两个数从两处取就会有这一天；
//   ② 用词复用 FlowListRows（flowRowResultText / flowRowTimeText / flowRowResultTone），与清单、卡片逐字一致；
//   ③ 改参后 0.3 s 的自动运行是「只跑本节点、上游沿用上轮」，这时总耗时≈本节点耗时，
//      写「到此 xx ms」就是假话——只写「（上游沿用上轮）」。
//      20260928 ZJH ⑤b P4（R14）：单跑的目标在逐个检测区里时区内上游是按个重跑的，写「（区内上游按个重跑）」；
//      只跑了第 k 个（「看 #3」时的改参自动单跑）写「（只跑了 #3）」——照引擎真做了什么说（report.nOnlyInstance），不照请求
// 纯函数，不含 QWidget：TestRunSummary.cpp 在测试进程里直接跑
#include "FlowListRows.h"
#include "LocalFlowRunner.h"
#include "ThemeTokens.h"

#include <QColor>
#include <QString>

namespace quartz::ui {

// 20260925 ZJH 节点设置窗口「本节点」胶囊的内容
struct NodePill {
    QString    strText;                  // 胶囊上的字；空串 = 还没有结论（界面显示「--」）
    QString    strTip;                   // 悬停提示：全文 + 出错原因（胶囊限宽会省略，全文只在这里）
    ResultTone tone = ResultTone::Dim;   // 字色档位，与清单结果列同一套
};

// 20260925 ZJH 按一次本地试跑的结果算胶囊。
//   strNode      —— 本窗口的目标节点
//   strStopAt    —— 这次请求的截断节点（空 = 整条）；决定写「整条」还是「到此」
//   bNodeEnabled —— 方案里这个节点是否启用；停用时引擎整个跳过它，写「已停用」而不是按 bOk 写成 OK
NodePill nodeRunPill(const LocalRunResult& result, const QString& strNode, const QString& strStopAt, bool bNodeEnabled);

// 20260925 ZJH 编辑器流程清单底部那一行
struct FlowFooter {
    QString    strText;                  // 空串 = 不显示
    ResultTone tone = ResultTone::Dim;   // 20261031 ZJH 底部那一行的字色档位
};

// 20260925 ZJH 按一次**成功**的本地试跑算清单底部那一行（没跑成的那次不改它：画布也保持上一次的样子）。
// 整条才写 OK/NG（工位判定口径）；「运行到此」与单跑只报事实——与 localRunHint 的 Ruling 6 同一条分野
FlowFooter flowRunFooter(const LocalRunResult& result, const QString& strStopAt);

// 20260928 ZJH ⑤b P4（R14）：节点设置窗口「看第几个」的选项文字——「看 #1」…，不合格的补「 · NG」（lstOks 里有值且为假的；
// 占位与缺位不算）。nCount = 源这一轮找到几个；≤ 0 返回空（收起选择）
// 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式写「看 3 号穴」；lstFilled = 源的 cavityFilled（明确为假的标「 · 空」，优先于 NG）
QStringList instanceChoiceLabels(int nCount, const QVariantList& lstOks, bool bCavity = false, const QVariantList& lstFilled = {});
// 20260928 ZJH 选中哪一个：用户在这个窗口里亲手选过（nPicked ≥ 0）且还在范围里 → 照旧；否则第一个不合格的；都合格 / 不知道 → #1（0）。
// nCount ≤ 0 返回 -1（没有可选的）
// 20260928 ZJH ⑤b P5a：都合格时退到第一个**有料**的（lstFilled 明确为假的是空穴，区内不跑，看它什么都没有）
int instanceChoiceDefault(int nCount, const QVariantList& lstOks, int nPicked, const QVariantList& lstFilled = {});

// 20260925 ZJH 档位 → 字色。清单结果列、清单底部、节点设置胶囊共用，不在三处各写一个 switch
inline QColor resultToneColor(ResultTone tone, const ThemeTokens& t) {
    switch (tone) {  // 20261031 ZJH 逐档取色
    case ResultTone::Ok:   return t.colorOkText;  // 20261031 ZJH 合格：绿字
    case ResultTone::Ng:   return t.colorNgText;  // 20261031 ZJH 要人管：红字
    case ResultTone::Warn: return t.colorWarnText;  // 20261031 ZJH 超时：琥珀字
    case ResultTone::Dim:  return t.colorTextDim;   // 20261031 ZJH 没有新结论：次要色
    }
    return t.colorTextDim;   // 兜底：四个档位上面已全覆盖，这行只为消掉"不是所有路径都返回值"
}

}
