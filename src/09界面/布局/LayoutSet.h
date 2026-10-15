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
#include "Role.h"
#include "ScreenLayout.h"

#include <QJsonObject>
#include <QString>

namespace quartz::ui {

enum class Screen { Operator, Engineer };

Screen  screenForRole(Role role);   // 操作员 → Operator；工程师 / 管理员 → Engineer
QString screenTitle(Screen s);      // 「操作员画面」「工程师画面」

class LayoutSet {
public:
    LayoutSet();   // 两套都是出厂布局

    const ScreenLayout& layoutFor(Screen s) const;
    void setLayout(Screen s, const ScreenLayout& layout);

    QJsonObject toJson() const;   // {"version":1, "operator":{…}, "engineer":{…}}
    // 20260915 ZJH 读回来。单份旧格式（顶层有 "panels"）两套都取它；缺 "engineer" 键时工程师屏取操作员屏；
    // 某一套坏了（越界 / 重叠 …）那一套回落出厂并在 pErr 说明，另一套不受牵连
    static LayoutSet fromJson(const QJsonObject& obj, QString* pErr = nullptr);

    // 20260915 ZJH 「<方案>.layout.json」：去掉方案路径末尾的 .json（不分大小写）再接 .layout.json；
    // 没有 .json 后缀就直接接；空路径返回空串（= 用全局那份）
    static QString pathForRecipe(const QString& strRecipePath);

    // 20260915 ZJH 文件不存在返回假且 pErr 为空（不是错误：这份方案还没自己的画面）；存在但读坏了返回假且 pErr 说明
    bool load(const QString& strPath, QString* pErr);
    bool save(const QString& strPath, QString* pErr) const;

private:
    ScreenLayout m_op;
    ScreenLayout m_eng;
};

// 20261011 ZJH Q3-T3「界面跟着方案变」（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.4，裁定 Q3-R5）：
// 两套画面各自看——与检测出厂一模一样（面板顺序不论）且方案有装配工位 → 换成装配出厂；与装配出厂一模一样且方案没有装配工位 →
// 换回检测出厂；人改过的（挪过、改过显隐、加过控件）原样。纯函数，不落盘（用户在「界面」里点确定才存）
LayoutSet adaptLayoutSetToSolution(const LayoutSet& set, bool bAssembly);

}
