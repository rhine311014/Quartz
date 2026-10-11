# Q2e 新建装配工位 4 步向导 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans（本计划按任务粒度写：接口、文件、用例名与验收写全，代码在执行时按测试先行写——
> 设计是权威，计划是它的论证；偏离一律在台账记 Ruling）。

**Goal:** 调机态里新建一个装配工位的四步页面（选模板与平台 → 生成主干 → 标定 → 一键调优与试跑），走完工位出现在工作台；主干的闭环段与复检段可以不生成；建错了能在向导里删掉。

**Architecture:** 数据与规则在 `src/01视觉内核/装配/`（`AssemblyDef` 加可选工段开关、`AsmTrunk` 按开关过滤规格表、`actionAvailable`；新文件 `AsmCreate`：新建 / 删除事务、缺省工位名、选项目录）；运行时在触发中枢拒不可用的动作；组合根那一跳在 `src/10应用/AssemblyAssembler.cpp`（忙时拒 → 方案里改 → 全量重装 → 重铺）；界面在 `src/09界面/装配/`（新 `AsmWizardModel` 纯逻辑、`AsmWizardPage` 页面、`AsmWizardHooks`），运行画面多一页调机子页、左栏多一个入口。

**Tech Stack:** C++20、Qt 6.10（Widgets）、doctest。

**Spec:** `docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md`

## Global Constraints
- 注释 `// 20261011 ZJH …` 中文逐行；成员 `m_` + 类型前缀；文件名全仓唯一；日志 / 审计串标 `// i18n: skip`，界面串 tr()（字面量直接写在 tr( 里）。
- 没关可选工段的装配工位：方案读写字节、主干结构、`trunkMatches`、动作行为与改前逐条相同（老用例全绿是硬门槛）。
- 新建 / 删除 / 改定义失败时方案一个字节不动；成功记审计；任何装配工位有动作在跑时拒。
- 向导不弹窗（页内确认条）；后续段的选项灰掉并写明哪一段提供。
- 界面子进程用例：设置作用域 + IniFormat 临时目录 + Paths::setRoot 临时根；`std::_Exit` 收尾；量窗口实宽（不撑出屏幕）。
- 全目标构建 0 警告；全量两遍；i18n check 0；节点健康 PASS。

## Review Focus
1. 可选工段关掉之后：主干没有那一段的节点与连线、`trunkMatches` 认它、升级不把它「修」回来；没有闭环时「全流程」从手动、PLC、阶段板三处都发不出去，且回的是明确的原因而不是卡在中枢里。
2. 新建事务：撞名（含位置工位名、记录工位名）、相机不在、定义不合法、挂卡槽失败时方案逐字节不变；新建之后整份重装能起来、左栏出现、阶段板按新定义排。
3. 删除只删自己拥有的位置 / 记录工位（别的装配工位的、普通工位不碰）；正在跑的动作挡住删除。
4. 向导「改了就生效」：建过之后回第 1 步改位置表 / 平台 / 运动 / 触发，方案跟着变、重装；连点几次只合成一次重装。
5. 标定与试跑：产线没启动 / 没装配上 / 正忙时按钮灰并说原因；试跑只发「计算」（不下发运动），汇总与中枢的完成记录对得上。

---

### Task 1: 可选工段——数据、主干、动作可用
**Files:** Modify `src/01视觉内核/装配/AssemblyDef.h/.cpp`（`AsmSections{bLoop, bRecheck}`、JSON `sections` 只在关掉时写、`validate` 不变）、`src/01视觉内核/装配/AsmTrunk.h/.cpp`（规格表按开关过滤；`guidePlaceEdges` / `trunkSteps` / `generateTrunk` / `trunkMatches` 用过滤后的表；新 `bool actionAvailable(const AssemblyDef&, AsmAction, QString* pWhy)`；`sectionPresent(def, section)`）；Test `TestAsmTrunk.cpp`、`TestAsmDef.cpp`（补）。
**Produces:** `struct AsmSections { bool bLoop = true; bool bRecheck = true; }`、`AssemblyDef::sections`；`bool sectionPresent(const AssemblyDef&, AsmSection)`；`bool actionAvailable(const AssemblyDef&, AsmAction, QString* pWhy)`。
**Tests:** 缺省（两段都在）主干与改前逐节点逐边相同；关闭环：没有「门·闭环」「闭环对位」、复检门的前驱改接计算段最后一步、`trunkMatches` 真；关复检同理；两段都关；`actionAvailable`：没闭环 → 全流程假且原因提「计算」，没复检 → 复检假，其余动作真；JSON：缺省不写 `sections`（老方案往返逐字节）、关掉时只写关掉的键、读回来一致；`upgradeAssemblyTrunks` 不把关掉的段补回来。

### Task 2: 可选工段——运行时与阶段板
**Files:** Modify `src/01视觉内核/装配/AsmTypes.h`（`AsmErr::SectionAbsent = 16` 追加在末尾）、`AsmTriggerHub.cpp`（`fire` 在未知动作之后、抢忙之前查 `actionAvailable`）、PLC 命令字触发那一路（回码随 `AsmErr`）、`src/09界面/装配/AsmStageBoard.cpp`（不可用的动作按钮灰、悬停说原因；工步卡片只排生成了的段）；Test `TestAsmTrigger.cpp`（或现有中枢用例文件）、`TestAsmUi.cpp`（补一段）。
**Tests:** 关了闭环的装配工位：中枢收到全流程回 `SectionAbsent` + 原因、不占忙；PLC 命令 5 回同样的码；阶段板「全流程」灰、提示里有原因；复检同理；缺省工位行为不变。

### Task 3: 新建 / 删除事务与选项目录（纯函数）
**Files:** Create `src/01视觉内核/装配/AsmCreate.h/.cpp`；Modify `src/01视觉内核/CMakeLists.txt`；Test `src/tests/TestAsmCreate.cpp`（新）+ `src/tests/CMakeLists.txt`。
**Produces:** `QString nextAssemblyName(const vision::Solution&)`；`bool createAssemblyStation(vision::Solution*, const QString& strName, const AssemblyDef&, AsmTableChange*, QString* pErr)`；`bool removeAssemblyStation(vision::Solution*, const QString& strName, QStringList* pRemoved, QString* pErr)`；选项目录 `struct AsmChoice { QString strId; QString strLabel; bool bAvailable; QString strWhyNot; }`、`QVector<AsmChoice> asmTemplateChoices()` / `asmPlatformChoices()` / `asmMountChoices()` / `asmTriggerChoices(const vision::Solution&)` / `asmMotionChoices(const vision::Solution&)`；`AssemblyDef defaultAssemblyDef(const vision::Solution&)`。
**Tests:** 新建：装配工位 + 位置工位 + 主干 + 卡槽都在、装配工位软触发不带相机、审计一条；撞名（装配工位名、位置工位名）、空名、相机不在、定义不合法（点号配不成对）、挂卡槽失败——方案逐字节不变；删除：只删自己与自己拥有的位置 / 记录工位、别的装配工位的不碰、不是装配工位拒、审计一条；缺省名跳过已有；缺省定义按第一台相机两行、方案没相机时位置表空；目录：可用项与不可用项的「哪一段提供」。

### Task 4: 组合根那一跳
**Files:** Modify `src/10应用/AssemblyAssembler.h/.cpp`（`createAssembly` / `removeAssembly` / `applyAssemblyDef`：任何中枢忙则拒 → 方案里改 → 全量重装 → 收尾；`AsmTableApplyHooks` 复用）；Test `TestAsmAssembler.cpp`（补）。
**Tests:** 忙时三者都拒、方案不动；成功后 `fnReassemble` 与 `fnAfter` 各调一次；重装失败时方案已改、告警交出；`applyAssemblyDef` 改平台 / 运动 / 触发 / 可选工段一起写、位置表变了走改表那条路。

### Task 5: 向导模型（纯逻辑）
**Files:** Create `src/09界面/装配/AsmWizardModel.h/.cpp`、`src/09界面/装配/AsmWizardHooks.h`；Test `src/tests/TestAsmWizardModel.cpp`（新）。
**Produces:** `AsmWizardModel`：步骤（1–4）、草稿定义、已建工位名、每步 `canAdvance(int nStep, QString* pWhy)`、缺省（`defaultAssemblyDef`）、位置行增删到 1–16（保留已填的）、工步预览行（按阶段，标出可选）、标定行（从位置表与标定状态出：相机 / 用途、状态、残差、能不能这样标）、试跑汇总（次数、通过、平均用时、最大偏差、不过的原因）。`AsmWizardHooks` 见设计 §5。
**Tests:** 没相机时第 1 步不能往下走（原因提「设备」）；位置数 1–16 夹住、增减保留已填行；工位名撞名 / 空名；工步预览：关闭环少那两行、复检随勾选；标定行：只拍目标的相机标「要标定板（Q9 / Q10）」；试跑汇总的算术；机械手 / UVW / 随动 / 一键调优这些选项不可用且带出处。

### Task 6: 向导页与入口（界面）
**Files:** Create `src/09界面/装配/AsmWizardPage.h/.cpp`；Modify `src/09界面/运行画面/RunWindow.h/.cpp`（调机子页 2、`setAsmWizardPage`、`showAsmWizard()`）、`src/09界面/运行画面/RailBar.h/.cpp`（调机态「＋ 新建装配工位」）、`src/09界面/运行画面/TopBar.cpp`（子页 2 时两段都不按下）、`src/09界面/CMakeLists.txt`；Test `TestAsmUi.cpp`（新场景 `wizard`）。
**Tests（子进程）：** 左栏入口只在调机态露、点了进向导页；第 1 步填好 → 生成 → 左栏出现新工位、方案里有主干与位置工位、阶段板按它排；第 2 步关闭环 → 方案里没闭环段、阶段板「全流程」灰；第 3 步产线没启动时「全部开始」灰并说原因；第 4 步「去训练 Mark」跳模板制作页并选中这一条；删除（页内确认）→ 工位与位置工位都没了；窗口实宽不超过屏幕；截图 `docs/superpowers/screenshots/2026-10-11-q2e-wizard-step{1,2}.png`。

### Task 7: 组合根接线
**Files:** Modify `src/10应用/main.cpp`（`AsmWizardHooks`：新建 / 删除 / 改定义复用一份重装 lambda；相机与通道名；标定行读 `recipes/assembly/<工位>/calib.json`；跳模板页）；`src/tests/TestAsmUi.cpp` 台架照组合根接。
**Tests：** 场景 `wizard` 走真后端；装配起来的新工位能发动作（计算回完成记录）。

### Task 8: 收尾
**Files:** `resources/i18n/quartz_en.ts`、`CONTEXT.md`（可选工段、新建装配工位向导）、`DEVLOG.md`、`HANDOFF.md`、`docs/superpowers/specs/2026-10-11-quartz-q2e-rulings.md`（台账导出）。
**Steps:** 译文与术语；闸门（全目标 0 警告、全量两遍、i18n 0、节点健康）；整分支评审（最强模型、新上下文，按区域切两位：数据与运行时 / 界面）；修正轮（严重 / 重要逐条 RED→GREEN）；裁定文档；本地合并 main（--no-ff，不推送）；删工作树与分支；接着做 Q3。
