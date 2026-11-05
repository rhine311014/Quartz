#pragma once
#include <QColor>
#include <QMetaType>
#include <QString>

namespace quartz::ui {

enum class ThemeKind { Dark, Light };  // 20261031 ZJH 两套主题：深色与浅色

// 20261028 ZJH P3-a 字号角色：控件要放大缩小时报角色、不报磅数（Theme::fontFor / applyFontRole 换成令牌里的字号）
enum class FontRole { Caption, Body, Subtitle, Title, BigNumber };

// 20260906 ZJH 主题令牌（U1 设计 §4）：所有界面颜色与尺寸只从这里取，QSS 由它生成，自绘控件订阅它。
// 两套主题只换值不换字段，所以任何控件写一次就同时支持深浅
struct ThemeTokens {
    ThemeKind kind = ThemeKind::Dark;  // 20261031 ZJH 这一套属于深色还是浅色
    QColor colorBg, colorPanel, colorBorder, colorText, colorTextDim;  // 20261031 ZJH 底色、面板色、边框色、正文字色、次要字色
    QColor colorPrimary, colorAccent;  // 20261031 ZJH 主色与强调色
    QColor colorOk, colorNg, colorMissing, colorSelected;              // 20261031 ZJH 合格、不合格、缺值、选中四种填充色
    // 20260907 ZJH U1-b Task 2（U1-a 终审建议 2）：彩底（主色/OK/NG 等饱和色块）之上的文字色，两套主题都是纯白——
    // colorText 是"在 colorBg/colorPanel 这类中性背景上保证可读"设计的，压在饱和彩色块上对比度不够。
    // 收拢原来 Theme.cpp/VerdictBlock.cpp/RailBar.cpp 三处各自写的 Qt::white / "color: white" 字面量，改统一引用本字段
    QColor colorOnAccent;
    QColor colorNodeAcquire, colorNodeLocate, colorNodeMeasure, colorNodeCode, colorNodeJudge, colorNodeOther;  // 20261031 ZJH 流程节点按类别着色：采集、定位、测量、读码、判定、其它
    // 20261004 ZJH 用户 10-04「要变浅」：浅色主题下图像区也是浅底（原来「图像区永远是暗的」，浅色主题取深灰 #2A2F3A）。
    // 深色主题值不变。HalconView（开窗时 + 切主题时）与 GlImageView（每帧）都从这里取
    QColor colorImageBg;          // 图像视图底色（深色近黑、浅色浅灰）
    // 20260925 ZJH A5a（阿丘对照时的自查项）：**状态色分成两套**。上面的 colorOk / colorNg / colorMissing 是
    // 给「白字压在上面」设计的**填充色**，却被二十多处拿去当面板上的**文字色与细线色**——实算深色主题下
    // NG #A11F2B 压在面板 #1C2230 上只有 2.08:1，OK 2.93:1（WCAG 正文要 4.5:1，非文字元素也要 3:1）。
    // 下面三个专门用于面板/底色上的文字、1~2px 细线、小圆点与状态灯；填充用法（判定块、彩底白字胶囊、
    // 淡化行底、图像叠加）仍用上面那三个。两套都由 TestThemeContrast 按 WCAG 公式钉住，改配色测试立刻变红。
    // **追加在末尾**：Theme.cpp 按字段名赋值，不依赖顺序，但照老规矩不插在中间
    QColor colorOkText, colorNgText, colorWarnText;
    // 20260925 ZJH B4：琥珀实心按钮（预览停检这类「现在不是在正常检测」的异常态）与压在它上面的深色字。
    // 填充与字色成对给，对比度由 TestThemeContrast 钉住（≥ 4.5）
    QColor colorWarnFill, colorOnWarn;
    // 20261004 ZJH 用户 10-04「主题是白色的时候画布也要变成白色」：流程画布原来借 colorImageBg 当底色——图像区按设计永远是暗的，
    // 画布跟着在浅色主题下也是黑的。画布单独两个令牌：底色、网点与节点卡片描边（浅色画布上白卡片靠它分清边界）。
    // 深色主题取原值（视觉不变）；可见度由 TestThemeContrast 钉住
    QColor colorCanvasBg, colorCanvasLine;
    // 20261004 ZJH 用户 10-04「要变浅」配套两个令牌（追加在末尾，同上老规矩）：
    // colorImageEdge  图像外沿 1 px 描边。浅底上白图 / 背光图与留白带只差 1.3:1，看不出图到哪为止，靠它勾出边界；
    //                 深色主题取全透明 = 不画（深底与亮图天然分得开，视觉不变）。两个视图看 alpha()>0 才画
    // colorPortStroke 流程画布端口圆点的描边。原来借 colorImageBg（「深色描边把圆点从卡片上分离出来」），
    //                 图像区变浅后不能再借；单独一个令牌，两套取原来借到的值，画布上的端口视觉不变
    QColor colorImageEdge, colorPortStroke;
    // 20261024 ZJH P2-a5（原型 v13 小标）：参数存在哪一层的描边小标——方案（所有配方共用，灰）/ 配方（每个尺寸一份，紫）。
    // 字与 1 px 描边同色，压在面板上，可读性由 TestThemeContrast 钉住（≥ 4.5）
    QColor colorScopeSolution, colorScopeRecipe;
    // 20261028 ZJH P3-a 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §1，用户选原型 A）：
    // 底色从两层拉成四层——页面（colorBg，最深，只露在区块之间的缝里）/ 面板（colorPanel）/ 凸起（按钮、表头、区块标题条）/
    // 凹陷（输入框、下拉、数值框）。原来按钮、输入框、chip 全是「面板底 + 淡边」，长得一个样（审核 V4）
    QColor colorRaised, colorSunken;
    // 20261028 ZJH 禁用字 / 占位字：比次要字再暗一档（原来禁用与次要说明同色，禁用键和旁边的说明一样亮）
    QColor colorTextFaint;
    // 20261028 ZJH 横幅三档的淡底（同色约 14% 叠在面板上算出的实色）；色条与图标直接用 colorAccent / colorWarnText / colorNgText
    QColor colorBannerInfoBg, colorBannerWarnBg, colorBannerErrorBg;
    // 20261028 ZJH 图像叠加专用（审核 V3）：图是灰度、与界面深浅无关，两套同值。结果图元亮饱和色 + 黑衬边两遍画；
    // 编辑图形（ROI、掩模、示教）单独一种亮蓝，不再借 HALCON 的 magenta / green / cyan / yellow
    QColor colorOverlayOk, colorOverlayNg, colorOverlayInfo, colorOverlayWarn, colorOverlayEdit, colorOverlayHalo;
    // 20261028 ZJH 表格 / 列表的隔行底色：原来借 colorBg，页面加深后隔行条纹太重（深色 1.20），单独一个只比面板差一点的令牌
    QColor colorRowAlt;
    int    nRadiusPx = 6;         // 20261031 ZJH 中档圆角，按钮与区块用
    int    nSpacingPx = 8;        // 20261031 ZJH 老的通用间距，与 nSpace2 同值
    int    nFontPt = 10;          // 正文
    int    nTitleFontPt = 14;     // 面板标题（20261028 ZJH P3-a：12 → 14，字号五档里的「标题」）
    int    nVerdictFontPt = 72;   // 判定块，架构 §10 下限
    QString strFontFamily = QStringLiteral("Microsoft YaHei UI");  // 20261031 ZJH 界面字族
    // 20261028 ZJH P3-a 刻度（审核 V10：圆角出现 2 / 3 / 4 / 6 / 8 五种、边距 25 种组合）：
    // 圆角三档（小 4：输入框 / 小胶囊；中 nRadiusPx 6：按钮 / 区块；大 10：浮层卡片）、间距五档、区块缝与标题条高
    int    nRadiusSm = 4;         // 20261028 ZJH 小：输入框 / 小胶囊
    int    nRadiusLg = 10;        // 20261028 ZJH 大：浮层卡片
    int    nSpace1 = 4, nSpace2 = 8, nSpace3 = 12, nSpace4 = 16, nSpace5 = 24;   // 20261028 ZJH 间距五档 4 / 8 / 12 / 16 / 24
    int    nRegionGapPx = 8;      // 20261028 ZJH 区块之间的缝（= nSpace2）
    int    nRegionHeaderPx = 28;  // 20261028 ZJH 区块标题条高（原型 A）
    // 20261028 ZJH 字号五档：辅助 9 / 正文 nFontPt 10 / 小标题 11（粗）/ 标题 nTitleFontPt 14 / 大数 28
    int    nCaptionPt = 9;        // 20261028 ZJH 辅助：说明、单位、时间戳
    int    nSubtitlePt = 11;      // 20261028 ZJH 小标题（粗）：分组名、区块标题条
    int    nBigNumberPt = 28;     // 20261028 ZJH 大数：数值面板、节拍
};

// 20261031 ZJH 深色主题的整套令牌
ThemeTokens darkTokens();
ThemeTokens lightTokens();  // 20261031 ZJH 浅色主题的整套令牌
const char* themeKindName(ThemeKind kind);              // "dark" / "light"
bool themeKindFromName(const QString& strName, ThemeKind* pOut);  // 20261031 ZJH 从设置里存的名字认回主题种类，认不出返回假

}

// 20260906 ZJH 放命名空间外（Qt 元类型注册宏本身要求全局作用域可见的完整类型名）：changed 信号带
// ThemeTokens 值语义参数，QueuedConnection（跨线程/事件循环排队投递）场景要求参数类型已注册元类型，
// 现在信号连接都在主线程直连用不到，但注册一次成本为零、以后要用不必回头补
Q_DECLARE_METATYPE(quartz::ui::ThemeTokens)
