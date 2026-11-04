#pragma once
// 20260915 ZJH M8-T3（缺口存档 U-01「操作员 / 工程师两套画面」+「布局 JSON 随方案存」）的纯逻辑层。
//
// 两套画面：「操作员画面」与「工程师画面」各是一份 ScreenLayout。操作员那屏只留看结果要的几块（判定 / 画面 /
// 检查项），工程师登入后自动换成带统计 / SPC / 参数 / 日志的那屏，注销回操作员屏。谁登着由 PermGuard 说，
// 本类只管"哪一套给哪种人"（screenForRole）。出厂两套一样——差别由现场自己拖出来，软件不替他们决定
// 工程师"该"多看什么。
//
// 随方案存：`<方案>.layout.json` 与方案文件并排（recipes/t1_demo.json → recipes/t1_demo.layout.json），
// **不塞进方案 JSON 里**：方案是"检测什么"，画面是"怎么看"，编辑的人与改动的频率都不同，混在一个文件里
// 改一次画面就让方案文件的时间戳变了，追溯时分不清是改了检测还是改了画面。
// 没有方案文件（内建缺省方案）时退回全局设置那一份（AppSettings::screenLayoutJson，09-14 的老位置）。
//
// 兼容：09-14 那版是单份布局（顶层直接是 ScreenLayout 的 JSON，有 "panels"），fromJson 认得——两套都取它。
//
// 20261019 ZJH Q14a：画面改成画面文档（UiDoc，version 2）；本类**只剩读入**——UiDoc::fromJson 读到 version 1 / 单份旧格式时经它读成两套画面再换算（toJson 还留着，只有用例用它造旧格式文件，评审 C-18）。
// 存盘（save）、读文件（load）、出厂随方案换（adaptLayoutSetToSolution）都挪到 UiDoc（同口径），这里删了
#include "Role.h"
#include "ScreenLayout.h"

#include <QJsonObject>
#include <QString>

namespace quartz::ui {

enum class Screen { Operator, Engineer };  // 20261031 ZJH 两套画面：操作员屏与工程师屏

Screen  screenForRole(Role role);   // 操作员 → Operator；工程师 / 管理员 → Engineer
QString screenTitle(Screen s);      // 「操作员画面」「工程师画面」

// 20261031 ZJH 两套旧格式画面布局的容器，现在只用于把旧文件读进来再换算
class LayoutSet {
public:
    LayoutSet();   // 两套都是出厂布局

    const ScreenLayout& layoutFor(Screen s) const;  // 20261031 ZJH 取某一套画面的布局
    void setLayout(Screen s, const ScreenLayout& layout);  // 20261031 ZJH 整份替换某一套画面的布局

    QJsonObject toJson() const;   // {"version":1, "operator":{…}, "engineer":{…}}
    // 20260915 ZJH 读回来。单份旧格式（顶层有 "panels"）两套都取它；缺 "engineer" 键时工程师屏取操作员屏；
    // 某一套坏了（越界 / 重叠 …）那一套回落出厂并在 pErr 说明，另一套不受牵连
    static LayoutSet fromJson(const QJsonObject& obj, QString* pErr = nullptr);

    // 20260915 ZJH 「<方案>.layout.json」：去掉方案路径末尾的 .json（不分大小写）再接 .layout.json；
    // 没有 .json 后缀就直接接；空路径返回空串（= 用全局那份）
    static QString pathForRecipe(const QString& strRecipePath);

private:
    ScreenLayout m_op;  // 20261031 ZJH 操作员画面的布局
    ScreenLayout m_eng;  // 20261031 ZJH 工程师画面的布局
};

// 20261019 ZJH Q14a：Q3 之前的检测出厂（统计在右下可见、模板状态隐藏）——「没被人改过的出厂」的第三种样子（Q3 评审修正 M-3）。
// 原在本文件匿名命名空间里，Q14a 的 adaptUiDocToSolution（UiDoc.h）也要认它，挪到这里共用
ScreenLayout legacyInspectionFactoryLayout();
// 20261022 ZJH 界面 P1-b：P1 之前（Q3 起）的检测出厂（右下单独一块模板状态、没有右栏页签）——「没被人改过的出厂」的第四种样子
ScreenLayout q3InspectionFactoryLayout();
// 20261102 ZJH 第 1 刀 A9：11-02 之前的装配出厂（装配看板占满右栏、没有右栏页签）——「没被人改过的出厂」的第五种样子，
// adaptUiDocToSolution 认出来后换成现在的装配出厂（看板 + 页签）
ScreenLayout p1AssemblyFactoryLayout();
// 20261104 ZJH 调机界面重排 P4：上面三套都是那时的样子——那时检测出厂带左栏工位节点栏，所以三套都从带左栏的出厂（ScreenLayout::railFactoryLayout）出发，
// 不从 defaultLayout 出发（P4 起它去掉了左栏，从它出发就认不出老现场存下来的文件了）；认出来后换成带左栏那一代（见 adaptUiDocToSolution）

}
