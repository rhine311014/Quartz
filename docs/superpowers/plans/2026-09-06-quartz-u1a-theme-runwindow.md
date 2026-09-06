# U1-a 主题与运行画面 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 给 Quartz 一套令牌驱动的深/浅主题引擎，并把运行画面重组成「顶栏 · 左栏 · 图像 · 右栏（判定块 + 判定/统计/参数页签）· 底栏」的固定布局，替换掉 S1-b 的浮层式界面。

**Architecture:** `Theme` 单例从 `ThemeTokens` 生成整段 QSS 与 `QPalette` 应用到 `qApp`，自绘控件订阅 `Theme::changed` 换色；`ToolCatalog` 是 UI 侧静态表（类型名 → 中文名/类别/色）；`PropertyDrawer` 的编辑器逻辑抽成可只读的 `PropertyPanel`；`CheckItemTable` 的行生成抽成纯函数 `checkItemRows()` 便于测试；`MainWindow` 改名 `RunWindow` 并按五区重组，所有回调注入方式不变（`setRunControl` / `setStatsProvider` / `onFlushed` / `AlarmBridge` 槽）。

**Tech Stack:** C++20 / MSVC 14.52 / Qt 6.10.1 Widgets / HALCON 26.05（`HalconView` 原生 HWindow 不动）/ CMake preset `vs2026` + build preset `debug` / doctest

**Spec:** `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（本计划覆盖 §4、§5、§8、§6.4 的共享部分、§9 的 Theme/ToolCatalog/CheckItemTable/PropertyPanel 用例；§6 其余与 §7 归 U1-b）

## Global Constraints

- 回答与文档简体中文；标识符英文；注释中文、`20260906 ZJH` 开头、讲为什么；行尾注释与代码间至少两个空格；多行注释用 `//`。
- 零警告（`/W4 /permissive- /utf-8`）。基线用例 **180 跑 + 1 skip**（含另一工作流用例，以实测为准），只许增不许减。
- 构建 `cmake --build --preset debug`；测试 `build/Debug/quartz_tests.exe`；无头 `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20`。
- **分层不破**：`quartz_ui` 不链 `10应用`；窗口只经 `std::function` 与信号槽拿能力（S1-b/S2-b 先例）。
- **测试进程只有 `QCoreApplication`，QWidget 不能离屏构造**（S1-b 裁定 4）：界面类无自动化用例，闸门 = 零警告 + 全量绿 + 12 秒界面冒烟（日志无 ERROR、`logs/crash/` 无新目录）+ 人工验收清单。凡能抽成纯函数/纯数据的逻辑必须抽出来并加用例（QSS 生成、令牌表、工具目录、检查项行生成）。
- 全部界面文案中文，字符串写成 `tr("...")` 或 `QStringLiteral`（现有代码风格），不引入翻译文件。
- 颜色值以设计 §4 与 09-06 样稿为准：深色 底 `#151922` 面板 `#1C2230` 边框 `#2A3140` 文字 `#D6DBE6`/次 `#8FA4BF` 主色 `#2B5FA8` 强调 `#4DA3FF` OK `#0F7A3A` NG `#A11F2B` 缺值 `#B8860B` 选中 `#FFB84D`；浅色 底 `#F4F6FA` 面板 `#FFFFFF` 边框 `#D9DFE8` 文字 `#1C2230`/次 `#5B6B80` 主色 `#2B5FA8` 强调 `#1F7FE0` OK `#1A9B4B` NG `#C62839` 缺值 `#D9A300` 选中 `#E69A1A`；节点类别色（两套同值）采集 `#2B5FA8` 定位 `#6B46C1` 测量 `#0E8A8A` 读码 `#3B7A57` 判定 `#C46A12` 其它 `#5B6B80`。
- 判定块字号 ≥ 72pt（架构 §10）；检查项五列固定顺序：序号 / 检查项 / 实测 / 合格范围 / 判定。
- DEVLOG：每次修改后在 `## [2026-09-06]`（跨零点后新开当日段）顶部加条目，改前重读、最小 Edit，时间用 `date "+%H:%M"`。
- 一次性文件放 `.tmp_test/u1a-<task>/`，结束删自己的子目录。
- git：只在 `main` 上按任务提交，**只 add 具体路径**，不 push；提交末尾 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；含中文路径用 `git -c core.quotepath=false`。
- 动既有类前必须先 Read 头文件（CLAUDE.md 陷阱 7）。

## File Structure

| 文件 | 责任 |
|---|---|
| `src/09界面/主题/ThemeTokens.h` | 令牌结构体 + `darkTokens()` / `lightTokens()`（纯数据，可测） |
| `src/09界面/主题/Theme.h/.cpp` | 单例：`apply/toggle/current/tokens`、`buildStyleSheet()`（静态纯函数，可测）、`buildPalette()`、`QSettings` 持久化、信号 `changed` |
| `src/09界面/主题/ToolCatalog.h/.cpp` | 类型名 → {中文名, 类别, 类别色键}；未知回退（纯数据，可测） |
| `src/09界面/运行画面/CheckItemRows.h/.cpp` | `checkItemRows(items, nodeFilter)` → 五列文本 + 行状态（纯函数，可测） |
| `src/09界面/运行画面/CheckItemTable.h/.cpp` | `QTableWidget` 五列，NG 红底 / 缺值黄底，用 `checkItemRows` |
| `src/09界面/运行画面/VerdictBlock.h/.cpp` | OK / NG / -- 大字块 + 件号与耗时小字，自绘，订阅主题 |
| `src/09界面/运行画面/PropertyPanel.h/.cpp` | 从 `PropertyDrawer` 抽出：编辑器创建、提交、修正回显；`setReadOnly(bool)` |
| `src/09界面/运行画面/TopBar.h/.cpp` | 产品名 · 方案名 · 工位/触发 · 运行态 · 相机链路 · 按钮（启动/停止、冻结、编辑流程、主题） |
| `src/09界面/运行画面/StatusFooter.h/.cpp` | 件号 · OK/NG 计数 · 节拍 · 丢帧 · 提示（sticky 自清） |
| `src/09界面/运行画面/RunWindow.h/.cpp` | 原 `MainWindow` 改名并按五区重组；右栏 `QTabWidget`（判定 / 统计 / 参数） |
| `src/09界面/运行画面/RailBar.*`、`HalconView.*`、`ViewGeometry.*`、`StatsPanel.*` | 颜色改从令牌取；`StatsPanel` 内嵌为页签 |
| 删除 | `PropertyDrawer.h/.cpp`、`CheckItemPanel.h/.cpp` |
| `src/10应用/main.cpp` | 启动时 `Theme::instance().applyFromSettings()`；`MainWindow` → `RunWindow` |
| `src/tests/TestTheme.cpp`、`TestToolCatalog.cpp`、`TestCheckItemRows.cpp` | 见各任务 |

---

### Task 1: 主题引擎

**Files:**
- Create: `src/09界面/主题/ThemeTokens.h`, `src/09界面/主题/Theme.h`, `src/09界面/主题/Theme.cpp`
- Create: `src/tests/TestTheme.cpp`
- Modify: `src/09界面/CMakeLists.txt`（源文件组加 `主题/*`；测试目标已链 `quartz_ui`）, `src/tests/CMakeLists.txt`

**Interfaces:**
- Produces：

```cpp
// src/09界面/主题/ThemeTokens.h
#pragma once
#include <QColor>
#include <QString>

namespace quartz::ui {

enum class ThemeKind { Dark, Light };

// 20260906 ZJH 主题令牌（U1 设计 §4）：所有界面颜色与尺寸只从这里取，QSS 由它生成，自绘控件订阅它。
// 两套主题只换值不换字段，所以任何控件写一次就同时支持深浅
struct ThemeTokens {
    ThemeKind kind = ThemeKind::Dark;
    QColor colorBg, colorPanel, colorBorder, colorText, colorTextDim;
    QColor colorPrimary, colorAccent;
    QColor colorOk, colorNg, colorMissing, colorSelected;
    QColor colorNodeAcquire, colorNodeLocate, colorNodeMeasure, colorNodeCode, colorNodeJudge, colorNodeOther;
    QColor colorImageBg;          // 图像视图底色（深色纯黑、浅色深灰，图像区永远是暗的）
    int    nRadiusPx = 6;
    int    nSpacingPx = 8;
    int    nFontPt = 10;          // 正文
    int    nTitleFontPt = 12;     // 面板标题
    int    nVerdictFontPt = 72;   // 判定块，架构 §10 下限
    QString strFontFamily = QStringLiteral("Microsoft YaHei UI");
};

ThemeTokens darkTokens();
ThemeTokens lightTokens();
const char* themeKindName(ThemeKind kind);              // "dark" / "light"
bool themeKindFromName(const QString& strName, ThemeKind* pOut);

}
```

```cpp
// src/09界面/主题/Theme.h
#pragma once
#include "ThemeTokens.h"
#include <QObject>

namespace quartz::ui {

// 20260906 ZJH 主题单例：apply 生成 QSS + QPalette 应用到 qApp，发 changed；QSettings("Quartz","Quartz") 键 ui/theme 记住。
// 只在主线程用（QSS/QPalette 的应用本来就只能在主线程）
class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();
    void apply(ThemeKind kind);                 // 生成并应用；kind 相同也重新应用（控件可能新建）
    void applyFromSettings();                   // 读 QSettings，缺省 Dark
    void toggle();                              // Dark ↔ Light 并记住
    ThemeKind current() const { return m_tokens.kind; }
    const ThemeTokens& tokens() const { return m_tokens; }
    static QString buildStyleSheet(const ThemeTokens& t);   // 20260906 ZJH 纯函数，测试直接调
    static void setSettingsScope(const QString& strOrg, const QString& strApp);   // 20260906 ZJH 测试用：换到临时作用域，不污染用户设置
signals:
    void changed(const quartz::ui::ThemeTokens& tokens);
private:
    Theme() = default;
    ThemeTokens m_tokens = darkTokens();
    static QString s_strOrg, s_strApp;
};

}
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestTheme.cpp`：

```cpp
#include "Theme.h"
#include <doctest/doctest.h>
#include <QSettings>
#include <QTemporaryDir>

using namespace quartz::ui;

TEST_CASE("两套令牌完整且互不相同") {
    const ThemeTokens d = darkTokens();
    const ThemeTokens l = lightTokens();
    CHECK(d.kind == ThemeKind::Dark);
    CHECK(l.kind == ThemeKind::Light);
    for (const ThemeTokens* t : {&d, &l}) {
        CHECK(t->colorBg.isValid()); CHECK(t->colorPanel.isValid()); CHECK(t->colorBorder.isValid());
        CHECK(t->colorText.isValid()); CHECK(t->colorTextDim.isValid());
        CHECK(t->colorPrimary.isValid()); CHECK(t->colorAccent.isValid());
        CHECK(t->colorOk.isValid()); CHECK(t->colorNg.isValid()); CHECK(t->colorMissing.isValid()); CHECK(t->colorSelected.isValid());
        CHECK(t->colorNodeAcquire.isValid()); CHECK(t->colorNodeLocate.isValid()); CHECK(t->colorNodeMeasure.isValid());
        CHECK(t->colorNodeCode.isValid()); CHECK(t->colorNodeJudge.isValid()); CHECK(t->colorNodeOther.isValid());
        CHECK(t->nVerdictFontPt >= 72);   // 架构 §10：判定块字号下限
    }
    CHECK(d.colorBg != l.colorBg);
    CHECK(d.colorText != l.colorText);
    CHECK(d.colorPrimary == l.colorPrimary);   // 主色两套同值（设计 §4）
    // 20260906 ZJH 深色底必须真的暗、浅色底必须真的亮：靠亮度而不是靠名字
    CHECK(d.colorBg.lightness() < 80);
    CHECK(l.colorBg.lightness() > 200);
}

TEST_CASE("QSS 生成包含全部关键颜色且深浅不同") {
    const QString strDark = Theme::buildStyleSheet(darkTokens());
    const QString strLight = Theme::buildStyleSheet(lightTokens());
    CHECK(strDark.size() > 500);
    CHECK(strDark != strLight);
    for (const QColor& c : {darkTokens().colorBg, darkTokens().colorPanel, darkTokens().colorPrimary, darkTokens().colorAccent, darkTokens().colorText})
        CHECK(strDark.contains(c.name(), Qt::CaseInsensitive));
    CHECK(strDark.contains(QStringLiteral("QTabWidget")));
    CHECK(strDark.contains(QStringLiteral("QPushButton")));
    CHECK(strDark.contains(QStringLiteral("QTableWidget")));
    CHECK(strDark.contains(QStringLiteral("QTreeWidget")));
}

TEST_CASE("主题名往返与非法名") {
    ThemeKind k = ThemeKind::Dark;
    CHECK(themeKindFromName(QStringLiteral("light"), &k)); CHECK(k == ThemeKind::Light);
    CHECK(themeKindFromName(QStringLiteral("DARK"), &k));  CHECK(k == ThemeKind::Dark);
    CHECK_FALSE(themeKindFromName(QStringLiteral("blue"), &k));
    CHECK(QString::fromLatin1(themeKindName(ThemeKind::Light)) == QStringLiteral("light"));
}

TEST_CASE("apply 与 toggle 记进设置，applyFromSettings 读回") {
    // 20260906 ZJH 换到临时作用域：测试绝不能改用户的 Quartz/Quartz 设置
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
    Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("ThemeTest"));
    Theme& theme = Theme::instance();
    theme.apply(ThemeKind::Light);
    CHECK(theme.current() == ThemeKind::Light);
    theme.toggle();
    CHECK(theme.current() == ThemeKind::Dark);
    theme.apply(ThemeKind::Light);
    theme.applyFromSettings();                 // 上一次 apply 记的是 light
    CHECK(theme.current() == ThemeKind::Light);
    theme.apply(ThemeKind::Dark);              // 收尾恢复缺省，别影响同进程后续用例
}
```

Run: `cmake --build --preset debug --target quartz_tests`
Expected: FAIL（`Theme.h` 不存在）。注意测试进程是 `QCoreApplication`：`Theme::apply` 里对 `qApp` 的 QSS/QPalette 应用要判 `qobject_cast<QApplication*>(QCoreApplication::instance())` 非空才做（无头/测试进程只更新令牌并发信号）。

- [ ] **Step 2：实现**

1. `ThemeTokens.h` 按上文；`darkTokens()/lightTokens()` 填 Global Constraints 里的颜色值；`colorImageBg` 深色 `#0B0D12`、浅色 `#2A2F3A`。
2. `Theme::buildStyleSheet(t)`：一个 `QString` 模板，用 `%1…%n` 或逐段 `arg` 拼出：`QWidget`（底色、文字、字体族/字号）、`QMainWindow::separator`、`QPushButton`（面板色、边框、圆角、`:hover` 用强调色描边、`:pressed` 主色、`:checked` 主色、`:disabled` 次文字色）、`QToolButton`、`QLineEdit/QSpinBox/QDoubleSpinBox/QComboBox`（面板底、边框、圆角、`:focus` 强调描边）、`QComboBox QAbstractItemView`、`QTabWidget::pane`/`QTabBar::tab`（未选中面板色、选中主色底白字、圆角上沿）、`QTableWidget/QTreeWidget/QListWidget`（面板底、网格线边框色、`::item:selected` 主色、表头 `QHeaderView::section` 面板色加粗）、`QScrollBar`（细窄、把手边框色、无箭头）、`QToolTip`（面板底、边框）、`QSplitter::handle`（边框色）、`QStatusBar`、`QMenu`。每段颜色都从 `t` 取，不写死。
3. `Theme::apply`：`m_tokens = kind == Dark ? darkTokens() : lightTokens()`；若 `qobject_cast<QApplication*>` 非空：`setStyleSheet(buildStyleSheet)`、`setPalette(buildPalette)`（`QPalette` 至少设 Window/WindowText/Base/Text/Button/ButtonText/Highlight/HighlightedText/ToolTipBase/ToolTipText/PlaceholderText）；写 `QSettings(s_strOrg, s_strApp).setValue("ui/theme", themeKindName(kind))`；`emit changed(m_tokens)`。`applyFromSettings` 读同键，非法或缺失 → Dark。`toggle` 调 `apply(相反)`。`setSettingsScope` 改两个静态串（缺省 `"Quartz"/"Quartz"`）。
4. `Q_DECLARE_METATYPE(quartz::ui::ThemeTokens)` 放在 `ThemeTokens.h` 末尾（信号跨线程投递用不到，但 `QueuedConnection` 场景安全）。
5. `src/09界面/CMakeLists.txt` 源文件组加 `主题/ThemeTokens.h 主题/Theme.h 主题/Theme.cpp`，`target_include_directories` 加 `主题` 目录（先 Read 该文件看现有 include 目录写法）。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +4；零警告；无头 `pass=20`（主题在无头进程里只更新令牌）。

```bash
git add "src/09界面/主题/ThemeTokens.h" "src/09界面/主题/Theme.h" "src/09界面/主题/Theme.cpp" "src/09界面/CMakeLists.txt" src/tests/TestTheme.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 主题引擎——令牌表、QSS 生成、深浅切换与持久化"
```

---

### Task 2: 工具目录与检查项行生成

**Files:**
- Create: `src/09界面/主题/ToolCatalog.h`, `src/09界面/主题/ToolCatalog.cpp`
- Create: `src/09界面/运行画面/CheckItemRows.h`, `src/09界面/运行画面/CheckItemRows.cpp`
- Create: `src/tests/TestToolCatalog.cpp`, `src/tests/TestCheckItemRows.cpp`
- Modify: `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`

**Interfaces:**
- Produces：

```cpp
// src/09界面/主题/ToolCatalog.h
#pragma once
#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include "ThemeTokens.h"

namespace quartz::ui {

enum class ToolCategory { Acquire, Locate, Measure, Code, Judge, Template, Other };

struct ToolInfo {
    QString      strType;         // 注册名，如 "ShapeMatch"
    QString      strDisplay;      // 中文名，如 "形状匹配"
    ToolCategory category = ToolCategory::Other;
    bool         bHiddenByDefault = false;   // Template 缺省隐藏
};

// 20260906 ZJH UI 侧静态目录（U1 设计 §8）：类型名以插件 staticTypeName() 为准，13 个已核对。未知类型回退为「其它 + 类型名」
class ToolCatalog {
public:
    static ToolInfo         info(const QString& strType);
    static QVector<ToolInfo> all();                                   // 目录顺序 = 工具箱顺序
    static QString          categoryName(ToolCategory c);            // 采集 / 定位 / 测量 / 读码识别 / 判定 / 模板 / 其它
    static QColor           categoryColor(ToolCategory c, const ThemeTokens& t);
};

}
```

```cpp
// src/09界面/运行画面/CheckItemRows.h
#pragma once
#include "CheckItem.h"
#include <QString>
#include <QVector>

namespace quartz::ui {

enum class CheckRowState { Ok, Ng, Missing };

// 20260906 ZJH 检查项表的一行（U1 设计 §5）：五列文本 + 行状态，纯数据，表格控件只负责上色
struct CheckItemRow {
    QString strIndex, strName, strValue, strRange, strVerdict;
    CheckRowState state = CheckRowState::Ok;
};

// nodeFilter 空 = 全部；序号从 1 起；值 NaN → strValue "—" 且 Missing；±1e9 视为不限：范围显示「≥min」「≤max」「—」
QVector<CheckItemRow> checkItemRows(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);
QString formatRange(double dMin, double dMax, const QString& strUnit);   // 20260906 ZJH 单独暴露便于测试与复用

}
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestToolCatalog.cpp`：

```cpp
#include "ToolCatalog.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>

using namespace quartz;
using namespace quartz::ui;

TEST_CASE("目录覆盖全部已加载算子且中文名非空") {
    vision::ToolRegistry registry;
    vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QStringList lstTypes = registry.typeNames();
    REQUIRE(lstTypes.size() >= 12);
    for (const QString& strType : lstTypes) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category != ToolCategory::Other, strType.toStdString());   // 每个已登记类型都要归类
        CHECK_FALSE(ti.strDisplay.isEmpty());
        CHECK(ti.strDisplay != strType);                                              // 中文名不是回退值
    }
}

TEST_CASE("未知类型回退为其它加类型名") {
    const ToolInfo ti = ToolCatalog::info(QStringLiteral("NoSuchTool"));
    CHECK(ti.category == ToolCategory::Other);
    CHECK(ti.strDisplay == QStringLiteral("NoSuchTool"));
    CHECK(ti.strType == QStringLiteral("NoSuchTool"));
}

TEST_CASE("类别名与类别色") {
    CHECK(ToolCatalog::categoryName(ToolCategory::Locate) == QStringLiteral("定位"));
    CHECK(ToolCatalog::categoryColor(ToolCategory::Judge, darkTokens()) == darkTokens().colorNodeJudge);
    CHECK(ToolCatalog::info(QStringLiteral("Template")).bHiddenByDefault);
    CHECK_FALSE(ToolCatalog::info(QStringLiteral("Judge")).bHiddenByDefault);
}
```

`src/tests/TestCheckItemRows.cpp`：

```cpp
#include "CheckItemRows.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace quartz;
using namespace quartz::ui;

static abi::CheckItem item(const char* szNode, const char* szName, double dValue, double dMin, double dMax, bool bOk, const char* szUnit = "") {
    abi::CheckItem ci;
    ci.strNode = QString::fromUtf8(szNode); ci.strName = QString::fromUtf8(szName);
    ci.dValue = dValue; ci.dMin = dMin; ci.dMax = dMax; ci.bOk = bOk; ci.strUnit = QString::fromUtf8(szUnit);
    return ci;
}

TEST_CASE("五列文本与序号") {
    const auto rows = checkItemRows({item("找圆", "外径", 402.1, 385, 420, true, "mm"), item("卡尺", "边距", 7.9, 8.0, 9.0, false)}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    CHECK(rows[0].strName == QStringLiteral("外径"));
    CHECK(rows[0].strValue == QStringLiteral("402.1 mm"));
    CHECK(rows[0].strRange == QStringLiteral("385 ~ 420 mm"));
    CHECK(rows[0].strVerdict == QStringLiteral("OK"));
    CHECK(rows[0].state == CheckRowState::Ok);
    CHECK(rows[1].strVerdict == QStringLiteral("NG"));
    CHECK(rows[1].state == CheckRowState::Ng);
}

TEST_CASE("NaN 是缺值：值显示破折号、状态 Missing、判定 NG") {
    const auto rows = checkItemRows({item("找圆", "孔径", std::nan(""), 10, 12, false)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
}

TEST_CASE("无限范围的显示") {
    CHECK(formatRange(-1e9, 1e9, QString()) == QStringLiteral("—"));
    CHECK(formatRange(8.0, 1e9, QString()) == QStringLiteral("≥ 8"));
    CHECK(formatRange(-1e9, 0.2, QStringLiteral("mm")) == QStringLiteral("≤ 0.2 mm"));
}

TEST_CASE("按节点过滤") {
    const auto rows = checkItemRows({item("找圆", "外径", 1, 0, 2, true), item("卡尺", "边距", 1, 0, 2, true)}, QStringLiteral("卡尺"));
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("边距"));
    CHECK(rows[0].strIndex == QStringLiteral("1"));   // 过滤后序号重排
}
```

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 2：实现**

`ToolCatalog` 静态表（设计 §8 的 13 个：ImageSource 图像源/采集；ShapeMatch 形状匹配、FitLine 拟合直线/定位；Caliper 卡尺、FindCircle 找圆、Blob 斑点、Gray 浓淡检测、GeoCalc 几何运算/测量；BarCode 一维码、DataCode 二维码、Ocr OCR/读码识别；Judge 判定/判定；Template 模板/模板，`bHiddenByDefault=true`）。`checkItemRows`：数值格式 `QString::number(d, 'g', 6)` + 空格 + 单位（单位空则不加空格）；范围按 `formatRange`；`CheckItem::unlimited` 判无限；`std::isnan` → Missing；`strVerdict` = `bOk && !Missing ? "OK" : "NG"`。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +7；零警告。

```bash
git add "src/09界面/主题/ToolCatalog.h" "src/09界面/主题/ToolCatalog.cpp" "src/09界面/运行画面/CheckItemRows.h" "src/09界面/运行画面/CheckItemRows.cpp" "src/09界面/CMakeLists.txt" src/tests/TestToolCatalog.cpp src/tests/TestCheckItemRows.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 工具目录与检查项行生成（纯数据，可测）"
```

---

### Task 3: 共享控件——PropertyPanel 抽取、VerdictBlock、CheckItemTable、TopBar、StatusFooter

**Files:**
- Create: `src/09界面/运行画面/PropertyPanel.h/.cpp`（从 `PropertyDrawer` 迁移）
- Create: `src/09界面/运行画面/VerdictBlock.h/.cpp`, `CheckItemTable.h/.cpp`, `TopBar.h/.cpp`, `StatusFooter.h/.cpp`
- Delete: `src/09界面/运行画面/PropertyDrawer.h/.cpp`, `CheckItemPanel.h/.cpp`（本任务先建新的，Task 4 接线后再删——**本任务保留旧文件**，避免中间状态编不过）
- Modify: `src/09界面/CMakeLists.txt`

**Interfaces（Task 4 与 U1-b 按此接线）：**

```cpp
// PropertyPanel.h —— 与 PropertyDrawer 同一套公开接口 + 只读
class PropertyPanel : public QWidget {
    Q_OBJECT
public:
    PropertyPanel(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    void showNode(const QString& strStation, const QString& strNode);   // 空节点名 = 清空
    void refresh();
    void setReadOnly(bool bReadOnly);        // 20260906 ZJH 只读：不建编辑器，值以文字显示；运行画面的「参数」页签用
    bool readOnly() const;
    void applyRoi(const QString& strKey, const QVariantMap& roi);
signals:
    void roiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    void buttonPressed(const QString& strKey);
    void paramCommitted(const QString& strKey);
};

// VerdictBlock.h
class VerdictBlock : public QWidget {
    Q_OBJECT
public:
    enum class Verdict { None, Ok, Ng };
    explicit VerdictBlock(QWidget* pParent = nullptr);
    void setVerdict(Verdict v, quint64 nPartNo, qint64 nCycleUs);   // None 显示「--」灰底
    void setIdle();                                                 // 已停止：灰底「--」
protected:
    void paintEvent(QPaintEvent*) override;   // 20260906 ZJH 自绘：字号 tokens().nVerdictFontPt，底色跟结果，订阅 Theme::changed
};

// CheckItemTable.h
class CheckItemTable : public QWidget {
    Q_OBJECT
public:
    explicit CheckItemTable(QWidget* pParent = nullptr);
    void setItems(const QVector<abi::CheckItem>& vecItems);
    void setNodeFilter(const QString& strNode);
    void rebuild();   // 用 checkItemRows()，NG 行底色 tokens.colorNg 淡化、缺值行 colorMissing 淡化，文字对比色
};

// TopBar.h
class TopBar : public QWidget {
    Q_OBJECT
public:
    explicit TopBar(QWidget* pParent = nullptr);
    void setSolutionName(const QString&); void setStation(const QString& strStation, const QString& strTriggerMode);
    void setRunning(bool bRunning); void setCameraLink(const QString& strText, bool bOk); void setRunControlAvailable(bool);
signals:
    void runToggleClicked(); void freezeToggled(bool bFrozen); void editFlowClicked(); void themeToggleClicked();
};

// StatusFooter.h
class StatusFooter : public QWidget {
    Q_OBJECT
public:
    explicit StatusFooter(QWidget* pParent = nullptr);
    void setCounters(quint64 nPartNo, quint64 nOk, quint64 nNg, qint64 nCycleUs, quint64 nDropped);
    void showHint(const QString& strText, int nMs);   // 20260906 ZJH sticky 提示自清（从 MainWindow::showStickyHint 迁入）
};
```

- [ ] **Step 1：实现（无自动化用例；闸门 = 零警告 + 全量仍绿）**

1. `PropertyPanel`：把 `PropertyDrawer.cpp` 的 `showNode/refresh/applyRoi/rebuild/makeEditor/commitFromEditor/showCorrections` 整体迁入，类名替换；`setReadOnly(true)` 时 `rebuild` 在第二列放 `QLabel`（值文本，Roi 显示摘要）而不是编辑器；去掉抽屉特有的浮层背景（`QPalette` 那三行），改成普通面板（QSS 会着色）。
2. `VerdictBlock`：`paintEvent` 画圆角底（Ok `colorOk` / Ng `colorNg` / None `colorPanel`），居中大字（`nVerdictFontPt`，`QFont::Black`），下方一行小字「件号 N · 耗时 M ms」（`colorText` 半透明）；构造时 `connect(&Theme::instance(), &Theme::changed, this, [this]{ update(); })`。
3. `CheckItemTable`：`QTableWidget` 五列固定表头，行高 28，`setItems/setNodeFilter/rebuild`，NG 行 `setBackground(colorNg.lighter/darker 按主题)`、缺值行 `colorMissing`，表头加粗，最后一列居中。主题变化时重建。
4. `TopBar`：`QHBoxLayout`：产品名（加粗，`colorAccent`）· 方案名 chip · 工位/触发 chip · 弹簧 · 运行态 chip（运行中绿点/已停止灰点）· 相机 chip · 按钮 启动/停止（`QPushButton`，checkable 风格由 QSS）· 冻结（checkable）· 编辑流程 · 主题（`☾/☀` 文字）。chip 用 `QLabel` + 对象名 `chip` 让 QSS 着色（Task 1 的 QSS 补 `QLabel#chip` 段）。
5. `StatusFooter`：五个 `QLabel` + 提示 `QLabel` + `QTimer` 自清。

- [ ] **Step 2：构建、全量、提交**

Expected: 零警告；用例数不变。

```bash
git add "src/09界面/运行画面/PropertyPanel.h" "src/09界面/运行画面/PropertyPanel.cpp" "src/09界面/运行画面/VerdictBlock.h" "src/09界面/运行画面/VerdictBlock.cpp" "src/09界面/运行画面/CheckItemTable.h" "src/09界面/运行画面/CheckItemTable.cpp" "src/09界面/运行画面/TopBar.h" "src/09界面/运行画面/TopBar.cpp" "src/09界面/运行画面/StatusFooter.h" "src/09界面/运行画面/StatusFooter.cpp" "src/09界面/主题/Theme.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 运行画面共享控件——属性面板抽取、判定块、检查项表、顶栏、底栏"
```

---

### Task 4: RunWindow 重组与主题接线

**Files:**
- Rename: `src/09界面/运行画面/MainWindow.h/.cpp` → `RunWindow.h/.cpp`（`git mv`），类名 `MainWindow` → `RunWindow`
- Modify: `RunWindow.*`（五区布局）, `RailBar.cpp`（颜色取令牌）, `HalconView.cpp`（背景取 `colorImageBg`）, `ViewGeometry.h/.cpp`（`overlayColorName` 改取令牌）, `StatsPanel.*`（内嵌页签：去掉浮层定位、保留 show/hide 计时器）, `src/10应用/main.cpp`
- Delete: `PropertyDrawer.h/.cpp`, `CheckItemPanel.h/.cpp`（`git rm`）
- Modify: `src/09界面/CMakeLists.txt`, `src/09界面/README.md`

**布局（QMainWindow 中央部件）：**

```
QVBoxLayout
├─ TopBar（固定高 44）
├─ QSplitter(Horizontal)
│    ├─ RailBar（最小宽 140，初始 180）
│    ├─ HalconView（拉伸）
│    └─ 右栏 QWidget（初始 360）: QVBoxLayout { VerdictBlock（固定高 160）; QTabWidget { 判定: CheckItemTable | 统计: StatsPanel | 参数: PropertyPanel(readOnly) } }
└─ StatusFooter（固定高 32）
```

- [ ] **Step 1：重组**

1. `git mv` 两个文件；类名、`#include`、`main.cpp` 的 `MainWindow` 全部改 `RunWindow`；`m_pDrawer/m_pStats/m_pBtn*` 浮层成员与 `layoutOverlayWidgets()`、`resizeEvent` 的浮层摆位全部删除；ROI 编辑相关（`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi`、两个 ROI 按钮、`trainCurrentNode`）**整体删除**——ROI 编辑与训练链迁到 U1-b 编辑器（本任务在 `RunWindow.h` 顶注释写明去向，`HalconView` 的 `beginRoiEdit/endRoiEdit` 保留不动）。
2. `onFlushed`：更新 `RailBar`（不变）、`VerdictBlock::setVerdict(latest.bOk ? Ok : Ng, nPartNo, latest.nTotalUs)`（`bHasFrame=false` 的超时记录 → Ng + 底栏提示「软触发超时」）、`CheckItemTable::setItems(latest.pDisplay->items)`（选中节点时 `setNodeFilter`）、`HalconView::showRecord`、`StatusFooter::setCounters`。
3. `onStationSelected/onNodeSelected`：保留；节点选中 → `CheckItemTable/HalconView` 过滤 + 参数页签 `PropertyPanel::showNode`。
4. `TopBar` 信号：`runToggleClicked → onToggleRun`（原逻辑）、`freezeToggled → HalconView::setFrozen`、`themeToggleClicked → Theme::instance().toggle()`、`editFlowClicked → emit editFlowRequested()`（新公开信号，U1-b 接编辑器；本切片 `main.cpp` 暂连一个「编辑器将在下一切片提供」的底栏提示）。
5. `setRunControl/setStatsProvider/onCameraLinkChanged/onWatchdogAlarm` 保留：运行态同步到 `TopBar::setRunning`，相机链路到 `TopBar::setCameraLink`，看门狗与超时提示走 `StatusFooter::showHint`。
6. `RailBar.cpp`：把写死的绿/红/灰/琥珀改成 `Theme::instance().tokens()` 对应色，并 `connect(changed)` 重画；`HalconView.cpp` 构造与 `Theme::changed` 里 `pal.setColor(Window, tokens.colorImageBg)` + `ClearWindow` 底色；`ViewGeometry::overlayColorName(...)` 改为按令牌返回 HALCON 颜色名/RGB 串（`QColor::name()` 形式 `#RRGGBB`，HALCON `SetColor` 接受）。
7. `StatsPanel`：删掉固定宽高与 `raise()` 逻辑，作为页签子部件；`showEvent/hideEvent` 计时器逻辑保留（页签切换即触发）。
8. `main.cpp`：`QApplication app` 之后、任何窗口之前 `quartz::ui::Theme::instance().applyFromSettings()`；`RunWindow window(...)`；其余接线不变。
9. `closeEvent` 关窗自动存保留。

- [ ] **Step 2：冒烟（三条都跑并贴进报告）**

1. `build/Debug/quartz.exe`（缺省回放方案）12 s 后 `CloseMainWindow`：日志无 ERROR、`logs/crash/` 无新目录；
2. 同上但启动前把 `QSettings` 的 `ui/theme` 设成 `light`（`reg add HKCU\Software\Quartz\Quartz /v ui/theme /d light`，或用 PowerShell 写注册表；跑完改回 `dark`）：进程正常；
3. 无头 `pass=20` 不回归。
用 PowerShell 截图两张（深/浅）附在报告里：`Add-Type -AssemblyName System.Drawing` + `Graphics.CopyFromScreen`，存 `.tmp_test/u1a-t4/`，报告里只写路径与观察，任务结束前把两张图拷到 `docs/images/u1a-run-dark.png`、`u1a-run-light.png`（进仓库，供验收记录引用）。

- [ ] **Step 3：全量、提交**

Expected: 零警告；用例数不变；`pass=20`。

```bash
git add "src/09界面/运行画面/RunWindow.h" "src/09界面/运行画面/RunWindow.cpp" "src/09界面/运行画面/RailBar.cpp" "src/09界面/运行画面/HalconView.cpp" "src/09界面/运行画面/ViewGeometry.h" "src/09界面/运行画面/ViewGeometry.cpp" "src/09界面/运行画面/StatsPanel.h" "src/09界面/运行画面/StatsPanel.cpp" "src/09界面/CMakeLists.txt" "src/09界面/README.md" src/10应用/main.cpp docs/images/u1a-run-dark.png docs/images/u1a-run-light.png DEVLOG.md
git rm -q "src/09界面/运行画面/PropertyDrawer.h" "src/09界面/运行画面/PropertyDrawer.cpp" "src/09界面/运行画面/CheckItemPanel.h" "src/09界面/运行画面/CheckItemPanel.cpp"
git commit -m "feat(ui): 运行画面重组为五区固定布局，主题接线，去浮层"
```

---

### Task 5: 收尾——验收记录、README、HANDOFF

**Files:**
- Create: `docs/验收记录-U1a.md`
- Modify: `src/09界面/README.md`（若 Task 4 未完整）、`HANDOFF.md`、`DEVLOG.md`

- [ ] **Step 1：写验收记录**

结构照 `docs/验收记录-S2b.md`：结果一览（用例数实测、冒烟结论、两张截图链接）、裁定表（从台账抄）、评审链、人工验收清单（对照 09-06 样稿 A + 左栏：顶栏五项、左栏圆点、判定块 ≥72pt 用尺子量截图、五列检查项、NG 红底/缺值黄底（用 `recipes/default.json` 跑出 NG 帧或临时把某检查项范围改窄）、统计页签、参数页签只读、深浅切换即时、重启记住、冻结、启停）、遗留、环境备注。

- [ ] **Step 2：HANDOFF 与提交**

HANDOFF：U1-a 完成，下一步 U1-b 编辑器（`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md` 待写）；真机验证仍待相机接回。

```bash
git add "docs/验收记录-U1a.md" "src/09界面/README.md" HANDOFF.md DEVLOG.md
git commit -m "docs(ui): U1-a 验收记录与收尾"
```

## 执行后记（2026-09-07，控制端回写；整链终审修复波落地后补最后两行）

| 任务 | 提交 | 评审结论 | 用例数 |
|---|---|---|---|
| T1 主题引擎 | `e876b0c` | 通过（0 C / 0 I / 3 M） | 184 + 1 skip |
| T2 工具目录与检查项行 | `6de399d` | 通过（0 C / 0 I / 2 M） | 191 + 1 skip |
| T3 共享控件 | `5cf490b` | 通过（0 C / 0 I / 3 M） | 191 + 1 skip |
| T4 RunWindow 重组与主题接线 | `18decf4` + `c8697ea`（修复轮 1） | 首轮 opus Needs fixes（I1–I4 + M1–M9）→ 修复轮 1 全部处理（M8 defer）→ sonnet 复审 Approved | 191 + 1 skip |
| T5 收尾 | `1ad3a04` | 纯文档任务，未派单独评审；后被整链终审的文档抽查发现 3 处文字问题 | 191 + 1 skip |
| **整链终审修复波** | `6dd7f14`（代码+用例+截图）+ 本次文档提交（`docs(ui): U1-a 终审节、执行后记与 HANDOFF 收尾`，见 git log 紧邻其后一条） | opus Ready with fixes（0 C / 6 I / 12 M，简报枚举到 11 项）+ 控制端自查 2 项 + T5 文档评审 3 项，合并一波，全部 fix now 或明确 defer/drop | **193 + 1 skip**，2561 断言 |

**与计划的偏差**：
1. Task 5 计划步骤 1 只写"两张截图"（深浅各一），实际因 T4 首轮 opus 评审发现初版截图未做 DPI 感知（150% 缩放下物理/逻辑像素混淆，图像只填 2/3 区域），改用 `SetProcessDPIAware`+`GetWindowRect`+`CopyFromScreen` 的物理像素截图法重截；T5 自行加了第三张 NG 截图；本次终审修复波又加了第四张（浅色 NG）并把前三张全部按 Ruling 9 修复后的界面重截——最终四张（深色/浅色 × OK/NG）而非计划设想的两张。DPI 感知截图脚本三次独立编写（T4 修复轮 1、T5、本波），均按"一次性文件放 `.tmp_test/`、结束删除"的约定清理，仓库里不留脚本原文，只在验收记录里存档技术要点。
2. 判定块「耗时」字段：`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md` §5 原始定义就是 `RunRecord.bOk`、`nPartNo`、`nDoneTsUs - nFrameTsUs`（端到端时延），但 T3/T4 实施时误用了 `RecordView.nTotalUs`（节流器/引擎内部合帧耗时，与底栏「节拍」是同一个数），两处逐任务评审都未抓出这个语义偏差，直到整链终审才发现——本波补齐 `RecordView.nLatencyUs` 字段改正，回归 spec 原文的公式（超时记录额外加了防御性归零，见验收记录 §4 m3 行的偏离说明）。
3. Task 1 计划未预见到的注册表细节：`QSettings("Quartz","Quartz").setValue("ui/theme", ...)` 在 Windows 原生后端下，值名里的 `/` 被当层级分隔符，实际落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下的 `theme` 值，不是键下字面量 `"ui/theme"`；T4 修复轮 1 首次按误解的路径截的"浅色"截图实际仍是深色，发现后改用正确路径，这条订正一直延续到本波。
4. Task 4 计划未预见到的界面缺陷类别：运行态 chip 缺独立心跳（装配器自行停机后 UI 无法自纠）、冻结语义只挡图像不挡右栏三件、`RailBar` 圆点是文字前缀而非图标（选中态盖色）、检查项表/属性面板只读表未禁选中——这些都是本切片交付后、通过 T4 opus 首轮评审 + 整链终审两轮独立评审才逐步暴露的，说明"界面控件类无自动化用例"（Ruling 3）这条 S1-b 沿用的裁定，把发现界面语义缺陷的责任几乎全部压在了人工评审这一侧，评审轮次因此比 T1/T2 这类有用例保护的任务更多。
5. Global Constraints 里"U1-b 编辑器必须恢复 ROI 编辑与训练链"这条本次整链终审进一步坐实并补充了具体清单（恢复参数编辑入口 / 恢复 ROI 在图编辑 / 恢复形状匹配训练链，外加 `PropertyPanel::refresh()` 接线要求），计划原文只有一句话，未展开到这个颗粒度。

**闸门数字**：`cmake --build --preset debug` 全程零警告零错误；`quartz_tests.exe` 最终 193 passed + 1 skipped，2561 断言全过；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 全程 `pass=20`；GUI 冒烟四次（深色 OK 满 12 秒 + 其余三次各 6 秒），`logs/quartz.log` 新增内容全程无 `[ERROR]`，`logs/crash/` 无新目录。
