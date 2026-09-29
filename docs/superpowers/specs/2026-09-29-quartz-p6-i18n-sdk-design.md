# P6 国际化（英文界面）与插件 SDK 设计

> 依据：总体计划 `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` M8-T4（:243，国际化 O-16 + 版本上屏 U-08）与 M8-T5 的 SDK 部分（:244，O-13）；
> 用户 09-29「都做」的整体方案确认「P6 M8（先做英文 + SDK 脚手架；**这一轮不做许可**）」，各段连续执行，推送 / 开 PR 每次先问。
> 分支：`p5-expr-calc`（P5–P6 一个 PR）。

## 0. 现状（09-29 勘察）
1. 全仓**没有翻译**：没有 QTranslator / .ts / .qm / LinguistTools，`tr(` 用法为 0；界面文字一律 `QStringLiteral("中文")`。
   量级（带中文的 QStringLiteral）：界面 / 应用 / 适配层 / 权限约 **2825** 处（142 个文件：运行画面 587、节点设置 482、编辑器 387、主题 295、10应用 357、设备页 137、系统页 129、标定页 100、主从 69、登录 44 …）；
   检测工具插件、内核、通信、主从、相机另约 **2279** 处；插件的参数名多是 `spec("key", "中文", …)` / `field("name", "中文", …)` 这种裸字面量（约 438 + 159 行）。
2. Qt 安装（`E:/DevelopmentTools/QT/6.10.1/msvc2022_64`）带 lupdate / lrelease / lconvert 与 Qt6LinguistTools 的 CMake 包。
3. 没有语言设置；应用级设置在 `07适配层/AppSettings`（注册表 HKCU\Software\Quartz\Quartz），主题另存 `ui/theme`；main.cpp 在建 QApplication 之后、第一个窗口之前套主题。
4. 「关于」窗口与顶栏版本胶囊已有（U-08，`AboutInfo` / `AboutDialog` / `TopBar`）：版本号来自 `foundation::versionString()`（0.1）。
5. 用例只起 QCoreApplication、不装翻译器——界面文字包进翻译调用而源文字仍是中文时，1700+ 处断言中文的用例照样过；调试夹具 `QUARTZ_DEV_CLICK` 按中文按钮字找控件，中文模式下照旧。
6. 插件给界面的显示串：`ParamSpec`（strLabel / strGroup / strTip / lstEnumText / strSuffix）、`FieldDesc::strDisplay`、`CheckItem::strName / strNote`、`ToolCatalog`（strDisplay / strHint；
   **strDisplay 同时是新建节点的缺省名**，存进方案、是结果键「节点.字段」的一半）、`ctx.strError`（约 169 行，带参数）。检查项名是 SPC / 改限 / 记录的键。
7. 连线即数据：画布连线时把下游的 imageFrom 绑到上游（ImageBinding），新建节点不靠缺省名「图像源」找输入图。
8. SDK：`docs/SDK.md` 讲的是上位机接口（quartz_host.dll）；插件侧只有 `06检测工具/00模板`（照抄改名的骨架）、`cmake/QuartzToolPlugin.cmake` / `QuartzCameraPlugin.cmake`、假相机 / 假 IO 例子；
   **没有**脚手架脚本，新算子要改 8 处登记（P5 设计 §0 第 7 条）。

## 1. 子阶段
- **P6a 基础设施**：
  - CMake：`find_package(Qt6 COMPONENTS LinguistTools)`；`resources/i18n/quartz_en.ts`（lupdate 管，界面 / 应用自己的文字）与 `resources/i18n/tools_en.ts`（脚本管，插件的显示串）进库；
    构建时 lrelease 成 .qm，嵌进 quartz.exe 的资源（`:/i18n/`）；测试程序同样嵌一份（`TestI18n` 要装）。
  - `AppSettings::language()`（`ui/language` = `zh` / `en`，缺省 `zh`）；`I18n::install(lang)`（main 在建第一个窗口之前调；中文不装任何译文——保持今天的样子）；
    设置对话框加「界面语言」（中文 / English，**重启生效**）。
  - `trTool(str)`：插件显示串的翻译入口（上下文 "Tools"，没有译文原样返回）。
  - 脚本：`scripts/i18n.py`——`update`（lupdate 扫界面源码更新 quartz_en.ts；从插件源码抽显示串更新 tools_en.ts）、`todo`（把没译的列成 JSON 模板）、`fill <json>`（把译文写回 .ts）、
    `check <路径…>`（源码里不在翻译调用里的中文字面量——注释、日志、审计、数据键按规则排除；.ts 里没译完的条目）。
  - 用例 `TestI18n`：装上英文译文后抽查、没译完的条目为 0、语言设置往返。
- **P6b–P6f 界面逐块迁**（每块：包翻译调用 → 英文译文 → `check` 在这一块为 0 → 全量 → 英文模式冒烟截图）：
  P6b 运行画面 → P6c 节点设置 → P6d 编辑器 → P6e 主题 / 工具目录 / 图集 / 布局 / 设置导航 / 统计 / 图像视图 → P6f 应用 / 设备页 / 系统页 / 标定页 / 主从 / 登录 / 适配层 / 权限。
- **P6g 插件显示串**：`scripts/i18n.py update` 从 06检测工具抽 `spec / field / listField` 的显示名、`strTip / strGroup / lstEnumText / strSuffix`、`ToolCatalog` 的名字与说明、检查项名（`item.strName = …`）进 tools_en.ts；
  界面显示处套 `trTool()`（属性面板、字段选择窗、结果页 / 输出页、工具箱、检查项表 / 判定页 / SPC 的项名…）。插件源码不改。
- **P6h 报错原因**：插件的 `ctx.strError`、内核 / 通信 / 主从 / 相机给界面看的原因改成 `QCoreApplication::translate("Tools" / "<模块>", "…").arg(…)`（lupdate 管）。
- **P6i 插件 SDK**：`scripts/new_tool.ps1`（按名字生成 XxxTool / XxxParams / Plugin.cpp / TestXxx.cpp 并登记 8 处）、相机插件模板、`docs/SDK-插件.md`（ABI 契约、参数规范、结果表约定、构建与调试）。

## 2. 裁定（P6-a …）
- **P6-a** 源文字中文、目标英文，Qt Linguist（.ts 进库、.qm 构建生成并嵌进程序）— 没装译文就是中文原样：现有用例一处不改；中文是本产品的主语言 — 代价：英文译文要随界面新加的字跑一遍脚本
- **P6-b** 切换语言**重启生效** — 2800+ 处文字都在构造时设好，运行时重译要给每个窗口补 retranslate，工作量翻倍、漏一处就是中英混排；现场切语言很少 — 代价：切换要重启一次
- **P6-c** 上下文：QObject 子类用 `tr()`（上下文 = 类名）；自由 / 静态函数用 `QCoreApplication::translate("<所在类或文件名>", …)`；插件显示串统一上下文 "Tools" — lupdate 原生认得，不引宏 — 代价：同一句中文在不同上下文各一条（脚本按原文复用译文）
- **P6-d** 插件给的显示串在**界面显示处**翻译（`trTool`），由脚本从插件源码抽进单独的 tools_en.ts；**插件源码与结构体里的串都不变** — 检查项名是 SPC / 改限 / 记录的键、
  字段显示名与参数名跟着插件走，改 600+ 行插件源码只为给 lupdate 打标记不值；用户自己起的名字（计算规则名、节点名）没有译文、原样显示 — 代价：显示处要记得套一层（`check` 盯显示点）
- **P6-e** 报错原因在**产生处**翻译（带参数的句子事后译不了）；记录库存的是当时的语言 — 代价：两种语言都用过的现场，记录里两种都有
- **P6-f** 新建节点的缺省名按当前界面语言起；建好之后不随语言变（节点名是方案数据）— 连线即绑输入图，不靠缺省名 — 代价：同一份方案在两种语言下建的节点名风格不一
- **P6-g** 日志、审计、导出（CSV）不随界面语言变——日志与审计给维护看、导出给下游程序解析，表头与判定词要稳定 — 代价：英文现场导出的表头是中文（另立导出语言选项时再议）
- **P6-h** 中文模式不装任何译文（连 Qt 自带的 qtbase 也不装）— 保持今天的样子；标准对话框按钮今天是英文、界面各处都已自己写了中文按钮字 — 代价：无
- **P6-i** 验收 = `check` 在已迁范围内 0 处漏包 + 两份 .ts 没有未译条目 + 英文模式冒烟截图（运行画面 / 编辑器 / 节点设置各一张）

## 3. 进度与迁移中查出的数据面
- **P6a**（09-30，`7364c62`）基础设施 + 系统设置对话框。
- **P6b 运行画面**（09-30）：`src/09界面/运行画面` 36 个文件，552 条英文（lupdate 按上下文去重后）；`check` 的缺省范围加上这一块。
  英文冒烟（离屏，1706×1066，开发机 150% 缩放下的逻辑尺寸）：可见文字里还带中文的只剩方案名 / 工位名 / 节点名（用户数据，P6-d）；
  最小宽英文 730、中文 771（英文没把窗口撑大）。迁的时候查出来、已处理的数据面：
  1. `LimitSheet` 格子里的「不限」既是显示也是输入：解析两种写法都认（中文原文照认 + 当前语言的译文，英文不分大小写）。
  2. 审计的执行人（`ScopedAuditActor actor(tr("系统"))`）与「闲置降权」审计的旧值被包进了 `tr` → 改回中文（P6-g）；
     脚本加 `SKIP_LINE_WORDS`，含 `ScopedAuditActor` 的行整行跳过（编辑器、应用里还各有一处，P6d / P6f 迁时自动避开），自检加一例。
  3. 启停失败的日志原来复用界面上的动词（`tr("停止")` / `tr("启动")`）→ 日志改用中文原词。
  4. **留给 P6f**：`roleName()`（`08权限/Role.h`）既上屏也进审计（闲置降权那条的旧值）——迁它时审计那一处要留中文版本。
