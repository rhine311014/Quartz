#pragma once
#include "CheckItem.h"
#include "ToolStatus.h"   // 20260929 ZJH 一个根因一行红：NodeError 带节点状态（跑成了 / 真失败）
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH P5d（表达式判定 裁定 P5-o）：Warn = 提示（合格且标了提示）——琥珀底、判定写「提示」；追加在末尾
enum class CheckRowState { Ok, Ng, Missing, Warn };

// 20260906 ZJH 检查项表的一行（U1 设计 §5）：五列文本 + 行状态，纯数据，表格控件只负责上色
struct CheckItemRow {
    QString strIndex, strName, strValue, strRange, strVerdict;  // 20261031 ZJH 五列显示文字：序号、检查项、实测、合格范围、判定
    CheckRowState state = CheckRowState::Ok;                    // 20261031 ZJH 行状态，表格据此画色条与胶囊
    // 20260915 ZJH M8-T2（U-17）：这一行对应 checkItemRows 输入表里的第几项（按过滤前的原始下标）。表格双击某行
    // 要找回那条检查项去改上下限——按行号回查不行，节点过滤会让行号与原始下标错开。失败节点行是 -1：没有检查项可改
    int nItemIndex = -1;
    // 20260928 ZJH ⑤b P3b：给「检查项」列的悬停提示多补一句（引擎给没跑成的个补的 NaN 项写这一个为什么没量）；空 = 没有要补的
    QString strTip;
    // 20261028 ZJH P3 终审（规范轴）：这一行是「未判」（判定停用 / 没有判定参与）——检查项表画红描边胶囊靠它认，不再按翻译后的判定字比对
    bool bNotJudged = false;
};

// nodeFilter 空 = 全部；序号从 1 起；值 NaN → strValue "—" 且 Missing；±1e9 视为不限：范围显示「≥min」「≤max」「—」
// 20260928 ZJH ⑤b P3b（设计修订 v2 R12）：逐个检测的同一项（同节点、同来源、同名，N 个）折叠——全部合格折成一行「宽度（6 个全部合格）11.9 ~ 12.4」；
// 不合格 / 缺值的逐个展开「#3 宽度 12.9 NG」，其余合格的折成「宽度（其余 5 个合格）」。序号只作显示前缀，不改 strName（SPC 键与改限键不受影响）
// 20260929 ZJH P5d（裁定 P5-o）：提示项（合格且标了提示）→ Warn、判定「提示」（算不出的 NaN 提示项也是，不是缺值 NG）；逐个的提示项同不合格一样逐个展开
QVector<CheckItemRow> checkItemRows(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);
QString formatRange(double dMin, double dMax, const QString& strUnit);   // 20260906 ZJH 单独暴露便于测试与复用

// 20260928 ZJH ⑤b P3b：同一条检查项在各个上的 N 次实测成一组（按（节点, 来源, 名称）；读码 / OCR 的「码文比对」「码文正则」来源同为 .text，只按来源会并错）。
// 检查项表、预览条、绑定控件、判定页 / 总表共用这一个分组，「最差的是哪个」只有一种挑法。不是逐个的项（nInstance < 0）各自一组、不并
struct CheckItemGroup {
    QString      strNode, strSource, strName;   // 组键
    QVector<int> vecIndex;                      // 组内各项在输入表里的原始下标（按出现顺序）
    bool         bPerInstance = false;          // 逐个的（组内的项带序号）
    int          nOk = 0;                       // 合格的个数（值不是 NaN 且判合格；20260929 ZJH P5d 起提示项也算——提示不改结论，裁定 P5-l）
    int          nWorst = -1;                   // 最差那一项的原始下标：缺值优先、其次超出限值最多；都合格 = -1
    double       dLo = 0.0, dHi = 0.0;          // 合格项实测的最小 / 最大（nOk > 0 时才有意义；20260929 ZJH P5d：不含提示项，nOk > nWarn 时才有意义）
    int          nWarn = 0;                     // 20260929 ZJH P5d：其中提示的个数（提示也算合格——不改结论；不进实测范围、不当最差）
};
QVector<CheckItemGroup> groupCheckItems(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);  // 20261031 ZJH 按节点过滤后把检查项分组，组内记合格数、最差项与实测范围
// 20260928 ZJH ⑤b P3b：一项的序号写法——逐个的「#k」、穴位「k 号穴」（R1）；不是逐个的空串
QString instanceTag(const quartz::abi::CheckItem& ci);
// 20260928 ZJH ⑤b P3c：一项在本件里的同组实测范围（同节点、同来源、同名的逐个项）——改限小窗「本件 6 个 11.9 ~ 12.8」。
// 不是逐个的只有它自己（n = 1）。缺值不进范围
struct ItemSpread {
    int    n = 1;               // 组里几个（共用这对限值的个数）
    int    nValid = 0;          // 其中有值的（不是 NaN）
    double dLo = 0.0, dHi = 0.0;   // 有值的最小 / 最大（nValid > 0 时才有意义）
    double dMedian = 0.0;       // 20260928 ZJH ⑤b P3d：有值的中位数（偶数个取中间两个的平均）——判定页「±」的基准
};
ItemSpread itemSpread(const QVector<quartz::abi::CheckItem>& vecItems, const quartz::abi::CheckItem& ci);  // 20261031 ZJH 求某一项在本件里同组逐个项的个数、有值数、范围与中位数
// 20260928 ZJH ⑤b P3b：预览条摘要（R12），每组一段、用 · 连：不是逐个的「名 值 判定」；逐个都合格「宽度（6 个）11.9 ~ 12.4 mm OK」；
// 有不合格「宽度（6 个）最差 #3 12.9 mm NG」。没有检查项返回空串
QString checkItemSummary(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);

// 20260914 ZJH M0-T2（缺口存档 U-07）：一个节点这一轮的失败原因。
// 刻意**不**直接吃 vision::NodeBrief——本文件是纯格式化层，只认 abi 的检查项，
// 把内核的显示包类型拖进来会让它跟着内核头文件一起变动；调用方摘两个字符串出来即可
struct NodeError {
    QString strNode;  // 20261031 ZJH 节点名
    QString strError;  // 20261031 ZJH 这一轮的原因文字（空 = 不出行）
    // 20260927 ZJH ④ J1 / J3：这一行不是「节点跑失败了」，而是「本件没有判」（判定停用、一个判定都没参与）。
    // 判定列写「未判」不写「失败」——判定节点根本没跑，说它失败会让人去查一个没毛病的算子
    bool    bNotJudged = false;
    // 20260929 ZJH 一个根因一行红：节点这一轮的状态与结论（**尾部追加**，老写法 {节点, 原因} 照旧可用）。
    // 状态 Ok / NotFound = 跑成了——原因是在解释检查项（未找到、量不到边对、缺字段、提示），不是失败；
    // 其余（缺省 Failed）= 真失败。bNodeOk = 节点自己的结论（ok 标量）：跑成了又没有不合格项时，按它分「NG」与中性「说明」
    abi::ToolStatus status = abi::ToolStatus::Failed;
    bool            bNodeOk = false;  // 20261031 ZJH 节点自己的 ok 结论，跑成了时用来分 NG 与说明
};

// 20260914 ZJH 把失败节点变成接在检查项之后的几行。nFirstIndex 是起始序号（调用方传"检查项行数 + 1"，
// 两段序号连续不重号）；strNodeFilter 空 = 全部；**原因为空的节点不出行**（正常跑完的节点占一行没有信息量）。
//
// 列的分派（这是被表格布局逼出来的，不是随便定的）：「节点名：原因」**合并进第 1 列**，实测与合格范围
// 都给破折号。第 1 列是 CheckItemTable 里唯一 Stretch 的一列，文字放不下会自动省略号收尾；其余四列都是
// ResizeToContents 且表格的横向滚动条是**永久关闭**的，把长度不可控的原因摆进那些列，列宽会被撑到上千像素，
// 把右边的「合格范围」「判定」整个挤出可视区——操作员看到一行红底却看不见判定，比看不到原因更糟。
// 完整原因由调用方挂成该行的 tooltip，省略号截掉的部分鼠标一停就能看全。
//
// 判定列写「失败」而不是「NG」——NG 是"量出来了但超差"，失败是"根本没量出来"，现场处理方式完全不同
QVector<CheckItemRow> nodeErrorRows(const QVector<NodeError>& vecErrors, const QString& strNodeFilter, int nFirstIndex);

// 20260929 ZJH 一个根因一行红（⑤b 验收改进项，用户 09-29 确认）：检查项行 + 节点原因合成一张表——检查项表与历史回看的唯一出行入口。
// 规则见 .cpp 的函数头；序号在合并之后统一重排
QVector<CheckItemRow> checkTableRows(const QVector<quartz::abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors,
                                     const QString& strNodeFilter);

}
