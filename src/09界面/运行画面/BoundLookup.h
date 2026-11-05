#pragma once
// 20260915 ZJH M8-T3 第三刀（缺口存档 U-01「控件库」）的纯逻辑层：数值 / 指示灯控件从一条记录里取自己绑的那一项，
// 按钮控件的动作键与中文名。不含 QWidget，用例直接钉：按来源找、找不到按显示名兜底、NaN 显示破折号、动作键存取往返
#include "CheckItem.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260915 ZJH 先按 strSource（「找圆.diameter」）精确找，找不到再按显示名（「直径」）找——布局文件里存的是来源键，
// 但现场也可能手填一个显示名；两个都没有返回 nullptr（控件显示「—」）
const abi::CheckItem* findCheckItem(const QVector<abi::CheckItem>& vec, const QString& strSource);

// 20260928 ZJH ⑤b P3c（设计修订 v2 R12）：绑定控件取同一项的**全组**——逐个检测时同节点、同来源、同名的 N 条。
// 先照旧定位第一条（findCheckItem：来源优先、显示名兜底），再收齐与它同组的逐个项；不是逐个的只有它自己。
// 原先只取第一条：第 2 个 NG 时指示灯仍是绿的（摸底 A5）
struct BoundGroup {
    QVector<abi::CheckItem> vecItems;   // 这一组（拷贝：记录随时会被下一帧换掉）
    int  nShow = -1;                    // 数值面板显示哪一个（vecItems 下标）：有不合格取最差的，都合格取离限值最近的
    int  nOk = 0;                       // 合格的个数（值不是 NaN 且判合格）
    int  nWarn = 0;                     // 20260929 ZJH P5d：其中提示的个数（提示也算合格——同 groupCheckItems）
    bool bPerInstance = false;          // 逐个的
};
BoundGroup findBoundGroup(const QVector<abi::CheckItem>& vec, const QString& strSource);  // 20261031 ZJH 按来源键定位并收齐同组逐个项，算出显示哪一个与合格数
// 20260928 ZJH ⑤b P3c：指示灯。不是逐个的照旧看那一条的判定；逐个的 = 全组合格 且 节点这一件没有出错的个（bNodeOk）
// 且 项数齐全（不少于节点逐个跑的个数 nNodeInstances；-1 = 不知道，不查）。一条都没有 = None
// 20260929 ZJH P5d（表达式判定 裁定 P5-o）：Warn = 提示（单项合格且标了提示 / 逐个的全组合格且有提示）——琥珀灯；追加在末尾
enum class BoundLight { None, Ok, Ng, Warn };
BoundLight boundLight(const BoundGroup& g, bool bNodeOk, int nNodeInstances);  // 20261031 ZJH 指示灯颜色：按组判定、节点结论与应有个数综合判
// 20260929 ZJH P5d：单项的灯——不合格 Ng（NG 压过提示）、合格且标了提示 Warn、否则 Ok。数值面板的字色与不是逐个的指示灯共用这一条
BoundLight itemLight(const abi::CheckItem& ci);
// 20260928 ZJH ⑤b P3c：灯下小字「5/6 个」——逐个时才有（分母取项数与节点个数里大的）；不是逐个的空串
QString boundCountText(const BoundGroup& g, int nNodeInstances);
// 20260928 ZJH ⑤b P3c：数值面板标题的后缀「 · 最差 #3」（28pt 大字里不塞序号）——逐个且不止一个时才有
QString boundWorstSuffix(const BoundGroup& g);

// 20260915 ZJH 「402.1 mm」；NaN → 「—」（量不到）；无单位不带空格
QString formatBoundValue(const abi::CheckItem& ci);

// 20260915 ZJH 按钮控件能绑的动作。故意只有三个：都是操作员本来就在顶栏点的事，只是现场想把它放大摆到画面里
// 20261019 ZJH Q14b（设计 R6）：追加「金标巡检」（装配看板上本来就有的那颗，纯检测工位也能巡）——只追加在末尾（键存进布局）。
// 上一行「故意只有三个、都是顶栏的事」从 Q14b 起不成立：现在四个，金标巡检原在装配看板
enum class BoundAction { ToggleRun, NextFrame, AckAlarms, GoldenPatrol };

QString actionKey(BoundAction a);                             // 存进布局的键："toggleRun" / "nextFrame" / "ackAlarms" / "goldenPatrol"
bool    actionFromKey(const QString& strKey, BoundAction* pOut);   // 认不出返回假
QString actionTitle(BoundAction a);                           // 按钮缺省文字：「启动 / 停止」「下一帧」「确认全部报警」「金标巡检」
QVector<BoundAction> allActions();  // 20261031 ZJH 全部可绑动作，按枚举顺序（属性面板的动作下拉按它列）

}
