#pragma once
// 20260909 ZJH 应用级设置（QSettings 持久化）。用户 09-09 反馈「启动后自己运行了」：程序一开机就装配并启动全部工位，
// 调试期容易误点启停、抢相机；用户决定加「启动后自动运行工位」开关（缺省开，无人值守产线断电重启能自恢复）。
// 与 Theme 一样走 QSettings(org, app)，测试用 setSettingsScope 换到临时作用域，不污染用户设置。
// 只放"读/写一个键"的薄函数，不做缓存：设置项极少、读取只在启动与对话框，QSettings 自己够快
#include <QString>
#include <QStringList>   // 20260925 ZJH B6：weakPasswordLaterUsers
namespace quartz::ui {
// 20261031 ZJH 应用级设置：每项一对读写的静态薄函数，经 QSettings 存在用户作用域
class AppSettings {
public:
    static bool autoStart();                 // run/autoStart，缺省 true；值非法（非 bool 可解析）按 true
    static void setAutoStart(bool bEnabled);  // 20261031 ZJH 写启动后自动运行工位开关
    // 20260913 ZJH H1 P3：工位格用哪个图像引擎。view/engine，取值 "halcon"（缺省）/ "gl"。
    // **缺省仍是 halcon**：GL 视图是新路径，要让现场能一键退回久经验证的那条；认不出的值一律回落 halcon。
    // 存字符串而不是枚举序号——序号会在将来插入新引擎时让用户已有的配置整体错位
    static QString viewEngine();
    static void setViewEngine(const QString& strEngine);  // 20261031 ZJH 写工位格用的图像引擎名
    // 20260914 ZJH M1-T1：界面启动该摆成哪一态（app/mode，取值 "run" / "setup"，缺省空串）。
    // 存字符串不存枚举序号——序号会在将来插入新态时让用户已有的配置整体错位（同 viewEngine 的口径）。
    // **本对不做任何回落与压制**，只管存取原值；"autoStart 为真时强制 Run""认不出的值回落 Run"
    // 那两条策略在 AppMode::loadStartupMode() 里，那里才是知道这些规则该怎么排的地方
    static QString startupMode();
    static void setStartupMode(const QString& strMode);  // 20261031 ZJH 写界面启动态原值
    // 20260914 ZJH 用户 09-14 要求的「界面编辑」：生产态那一屏的布局（ui/screenLayout，存 JSON 字符串）。
    // 存全局设置而不是跟方案走：现场那块屏怎么摆是**这台机器**的事（谁在看、屏多大、操作员习惯什么），
    // 换个方案不该把屏幕重排一遍。缺省空串 = 还没自定义过，调用方用出厂布局
    // 20260914 ZJH M1-T4（D3）：节点设置窗口里改一个参数之后要不要自动「运行到此」（setup/autoRunOnChange，缺省 true）。
    // 缺省开是总体计划的裁定：改阈值后 <0.5 s 图上就刷新，这是"调参不必来回点试跑"的全部意义；
    // 给关的理由是大图 + 慢算子时每敲一个数字就跑一遍会卡手，那种现场自己关
    static bool autoRunOnChange();
    static void setAutoRunOnChange(bool bEnabled);  // 20261031 ZJH 写改参后是否自动运行到此
    static QString screenLayoutJson();              // 20261031 ZJH 读生产态屏幕布局 JSON，缺省空串
    static void setScreenLayoutJson(const QString& strJson);  // 20261031 ZJH 写生产态屏幕布局 JSON
    // 20260915 ZJH M3-T3：上一次用的图集目录（imageSet/lastDir，缺省空）。存全局：图集是这台机器上的一个目录，
    // 与方案无关；调机态第 ② 步打开时直接把上次的图集列出来，不必每次重新找
    static QString imageSetDir();
    static void setImageSetDir(const QString& strDir);  // 20261031 ZJH 写上一次用的图集目录
    // 20260916 ZJH M8-T5（U-10）：首次运行的三步引导看过了没（app/firstRunDone，缺省假）。存全局：引导是给这台机器上第一个打开它的人看的
    static bool firstRunDone();
    static void setFirstRunDone(bool bDone);            // 20261031 ZJH 写首次运行引导看过没有
    // 20260925 ZJH B6：闲置自动退回操作员（security/idleLogout，缺省**假**；security/idleMinutes，缺省 15）。
    // Ruling B6：缺省关——开了会误伤盯着实时画面调机的工程师，开不开由现场定。分钟数读出来钳到 1..240
    // （被手改成 0、负数或离谱的大数时，不让它变成「一闲置就踢」或「永远不踢」）。每次检查都现读，改了立即生效
    static bool idleLogoutEnabled();
    static void setIdleLogoutEnabled(bool bEnabled);  // 20261031 ZJH 写闲置自动退回开关
    static int  idleLogoutMinutes();                  // 20261031 ZJH 读闲置分钟数，钳到 1 到 240
    static void setIdleLogoutMinutes(int nMinutes);   // 20261031 ZJH 写闲置分钟数，写前先钳
    // 20260925 ZJH B6：弱口令提示点过「稍后」的用户名单（security/weakPwdLater，字符串列表，缺省空）。
    // 名单里的人再登录只在底栏提醒，不再弹框（Ruling B6）。存一个列表值而不是「每人一个键」：
    // QSettings 键里的「/」会变成注册表子键，用户名里带什么字符不可控
    static QStringList weakPasswordLaterUsers();
    static void setWeakPasswordLaterUsers(const QStringList& lstUsers);  // 20261031 ZJH 写弱口令「稍后」名单
    // 20260929 ZJH P6a：界面语言（ui/language，"zh" / "en"，缺省 "zh"）。**重启生效**（裁定 P6-b）：只在启动时读一次交给 i18n::install；
    // 本对只管存取原值，认不出的值怎么回落在 i18n::normalized（同 startupMode 的口径）
    static QString language();
    static void setLanguage(const QString& strCode);  // 20261031 ZJH 写界面语言代码（重启生效）
    // 20261027 ZJH A4（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）：训练设置，存全局（这台机器上装在哪、连哪台训练机）。
    // train/sisterExe = 姊妹项目 QuartzDLTool.exe 的路径（缺省空 = 没配）；train/sharedRoot = 训练机共享目录（缺省空）；
    // train/where = "local" / "shared"（缺省 "shared"：原型推荐训练机，不占生产机；认不出的值按 shared）
    static QString trainSisterExe();
    static void setTrainSisterExe(const QString& strExe);  // 20261031 ZJH 写姊妹训练程序的路径
    static QString trainSharedRoot();                      // 20261031 ZJH 读训练机共享目录
    static void setTrainSharedRoot(const QString& strDir);                        // 20261031 ZJH 写训练机共享目录
    static QString trainWhere();  // 20261031 ZJH 读训练在哪：local 或 shared
    static void setTrainWhere(const QString& strWhere);    // 20261031 ZJH 写训练在哪
    // 20261109 ZJH CPK 统计 P3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「班次」）：班次表（stats/shifts，JSON 字符串，缺省空 = 没设过）。
    // 机台级（这台机器上产线怎么排班），不进方案 / 配方；本对只管存取原值，解析、校验与缺省两班在 CpkShifts（cpkShiftsFromJson）。每次用都现读，改了就生效
    static QString shiftsJson();
    static void setShiftsJson(const QString& strJson);   // 20261109 ZJH 写班次表（调用方先校验过）
    static void setSettingsScope(const QString& strOrg, const QString& strApp);   // 测试用，同 Theme::setSettingsScope
private:
    static QString s_strOrg, s_strApp;                     // 20261031 ZJH 当前的组织名与应用名，缺省都是 Quartz
};
}
