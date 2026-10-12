# Q9c 计划：拾取 / 贴装引导

> 设计：`docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md`（R1–R10）。摸底：`docs/superpowers/research/2026-10-13-q9c-code-survey.md`。
> 每个 Task：先写用例跑红 → 实现跑绿 → 变异（每处要红；存活的补用例或说明不可达）→ 全量 → 本地提交（只列本 Task 的路径）。
> 收尾：译文 0/0/0（含插件显示串）、全目标干净重建 0 警告、全量两遍、节点健康、整分支两人评审、修正、取舍记录、DEVLOG / HANDOFF。

## Task 1 拾取数学（纯函数）
- 新文件 `src/01视觉内核/装配/AsmPick.h/.cpp`：
  - `struct AsmPickFrame { Vec2 vOrigin; double dDeg; double dSpanMm; int nMarks; }`
  - `align::Vec2 asmPartAbs(const align::CoordPos& p, const align::Axis3& a, const align::AxisSign& s)` = P + s⊙a。
  - `AsmErr asmPickFrame(const QVector<align::CoordPos>& vecAbs(按 Mark 序号), AsmPickFrame*, QString*)`：1 个 = 原点 + Mark 角度；2 个 = 中点 + 连线角；间距 < 1 µm 报 ComputeFailed。
  - `int asmPickSlot(double dDeg, bool bSlots)`：关 = 0；开 = floor(norm360(θ + 45)/90)。
  - `struct AsmPickTeach { bool bValid; Vec2 vOrigin; double dDeg; double dSpanMm; int nMarks; Axis3 axisGrip; qint64 nTsMs; }`
  - `struct AsmPickLimits { double dMaxShiftMm = 0; double dMaxTurnDeg = 0; double dSpanTolMm = 0.5; }`
  - `AsmErr asmPickSolve(const AsmPickTeach&, const AsmPickFrame&, const align::AxisSign&, const AsmPickLimits&, AsmPickSolved* pOut, QString*)`：
    K_t = M' + R(Δθ)(s⊙K_xy − M_b)，a_xy = s⊙K_t，a_d = K_d + s_D·Δθ；dev = (M' − M_b, Δθ)；判定三项（超限 8 点名）；Mark 个数与示教不同 → Config。
- 用例 `src/tests/TestAsmPick.cpp`（numpy 复算的数作真值）：
  1. 一个 / 两个 Mark 的坐标系、重合拒；
  2. 刚体性质：世界模型（旋转中心 rc0 = 0 的绝对坐标）里吸嘴偏心 0 / 5 / (3,4) mm、料转 10° / −23° / 178°，吸嘴落点差 < 1e-9；
  3. 分槽边界（44.9 / 45.1 / 134.9 / 135.1 / 224.9 / 225.1 / 314.9 / 315.1 / −180）；
  4. Δθ 取 [−180, 180)：示教 −179°、实时 179° → Δθ = −2°（不是 358°）；
  5. 判定三项各一（刚好等于门限放行、超一点 NG、原因点名）；0 = 不查；
  6. 轴向 s = (+1, −1, −1) 与 (−1, +1, +1) 各一组。
- 变异要点：norm180 边界、s 乘法漏一项、R(Δθ) 用 θ' 而不是 Δθ、中点改成 P0、门限 < 与 ≤。

## Task 2 定义：用途「料」、模板三种、拾取段开关
- `AsmTypes.h/.cpp`：`AsmRole::Part = 3`、roleText「料」；`AsmAction::PickTeach = 7 / Pick = 8`、actionText、actionFromInt 认 1–8；`AsmShot::Pick = 4`、shotText。
- `AssemblyDef.h/.cpp`：strTemplate 认 guidePlace / place / pick（`kAsmTemplatePlace` 等常量）；`AsmSections::bPick`（JSON `sections.pick` 只在开着时写；pick 模板恒在）；
  validate：料 1–2 行、点号 1 / 2 不重、只能在有拾取段时有、有拾取段必须有料；pick 模板不许有目标 / 对象；place 模板 bLoop 不看；料只能固定安装。
- `asmTemplateText(def)`：「引导对位」「贴装」「拾取」+「 + 拾取」「 + 复检」。
- 标定：`asmCalibRoleOf(料)` 同标定点规则；`asmCalibSaveRoles` 料算目标侧；`asmCalibTargets` 只拍料的相机必须有标定点（原因文字）。
- 审计 tableText：料行「名(相机,料,Mark%1)」。
- 【二值】落点（摸底第二份 §1）：AssemblyDef.cpp 读写用途 / 点号规则 / bProd / 配对 / points()；AsmCalibCore 来源与存（R19）；AsmCalibStore keyOf（料 → target，已对）；AsmTrunk tableText；AsmAutoTune；AsmMachine（R16 跳过料）；
  AsmCreate asmPairPoint（料返回下一个空的 Mark 序号）；PrecisionWiring（R17）；main.cpp:1969 照旧。
- 用例：TestAsmDef（读写往返、老方案逐字节、validate 各条、断言报错文字里的用途清单）、TestAsmTypes、TestAsmCalib（只拍料的相机）、TestAsmCreate（asmPairPoint 料）。

## Task 3 主干：拾取段与动作 7 / 8
- `AsmTrunk.h/.cpp`：`AsmSection::Pick = 6`、节点名 门·拾取 / 拍照定位·料 / 拾取求解、类型 `AsmPick`；规格表加拾取段；sectionPresent / sectionRuns / sectionField(doPick) / actionAvailable（7 / 8 要拾取段；pick 模板下 1–5 不可用）；
  模板 → 段（place 不生成闭环；pick 只有拾取 + 标定）；trunkMatches / upgradeAssemblyTrunks 照表。
- 头节点 `AsmToolsAction`：动作枚举加 7 / 8、段布尔加 doPick。
- 拍照工步：captureRole(Part) 写 mapParts（不再「非目标即对象」）；拍照阶段 Pick；卡槽阶段门 incoming 含 Pick。
- 引擎变量 `AsmVarsData`：mapParts（JSON parts，空不写）。
- 中枢 / PLC / 机器人请求：认 7 / 8（解析、未知命令、动作文字）。
- 上限一处定（R20）：kAsmMaxAction / kAsmMaxShot；AsmToolsAction 参数枚举 0–8、kSections 七段；AsmToolsSteps 拍照用途枚举 {0,1,3}、阶段【二值】；AsmToolsSlot 阶段枚举 0–4、incoming 含 Pick（R12）；
  AsmStepCore:42 写 mapParts；computeInputOf 不数料。
- 会失败的老用例（摸底第二份 §2）：TestAsmDef:397-408、TestAsmTrigger:182-190（7 不再是未知命令，改用 9）、TestAsmEngine:123-182、TestAsmTrunk:207-247 / 514-543、TestAsmUi:430-502——逐个改成新口径并说明。
- 用例：TestAsmTrunk（三种模板的节点清单与连线、老方案不变）、TestAsmTrigger（7 / 8 可发不可发）、TestAsmEngine（头节点参数认 7 / 8）、TestAsmSlots（料挂卡槽、拾取拍照开来料门）。

## Task 4 拾取求解工步、记抓取位、回复
- `AsmToolsPick.h/.cpp`（或并进 AsmToolsCompute）：工具 `AsmPick`：读本轮动作（头节点 action）分示教 / 拾取；参数 按朝向分槽 / 抓取位来源 / 最大偏移 / 最大转角 / 间距容差；
  输入 = 引擎变量 mapParts + 各料位置的标定（asmCalibRoleOf）→ 绝对坐标 → 坐标系；示教写槽、落盘；拾取求解 → 输出 axisX/Y/D、实轴（stage 换算同运动输出）、dX/dY/dD、slot。
- 引擎变量 `pick` 段：4 槽示教、记下的抓取位（时刻）、最近一次拾取位姿；JSON 缺省不写。
- 记抓取位：运行时 / 中枢 API（读运动输出当前位姿，写 pick.grip）；组合根钩子（同 Q9b 读当前位姿）。
- 中枢：动作 8 取拾取求解输出（缺轴位不回 OK、UVW 要实轴）；7 只回 OK；PLC 结果块、机器人 OK 的 {x}{y}{rz}{dx}{dy}{dd}。
- 重放：拾取求解用上次输入重放（只算）。注册表、检查器说明。
- 用例：步进夹具「示教 → 拾取」（模组与机械手各一）、分槽没示教 NG、抓取位来源两种、记抓取位用掉就清、PLC 7 / 8 结果块、机器人 REQ 8 回复、重放。

## Task 5 仿真：料盘零件与抓取
- 步进场景 AsmVirtualScene：料（世界位姿 + 局部 Mark）、grasp(a) → 放偏量；Bind 加料。
- 图像级 AsmSceneRenderer：JSON `parts`、料相机画料 Mark、graspAt / resetParts；参考图（料 Mark 模板）。
- 端到端（步进）：示教 → 换料 → 拾取 → grasp → 上看拍对象 → 拍目标 → 计算 → 放 → 复检残差 < 5 µm（机械手；XYθ 模组吸嘴偏心 5 mm 一组）。
- 端到端（图像级）：拾取示教 + 拾取，料换 3 个位姿，抓取位姿对真值 < 10 µm。

## Task 6 界面
- 向导第 1 步模板芯片与规则（AsmCreate choices / applyAssemblySettings / sameAssemblySettings、AsmWizardModel、AsmWizardPage）；位置表「料」（向导与阶段板两处）；
  第 2 步说明按模板；第 3 步料相机标定说明；第 4 步试跑按模板（拾取：记抓取位 → 示教 → 拾取）。
- 阶段板：动作键 7 / 8 与「记抓取位」，灰键原因；固定文案按模板名。
- 检查器：拾取求解的示教槽表 + 清一槽（审计）。
- 看板：单次触发下拉按模板列。
- 界面场景：wizardpick（芯片规则、料行、试跑三发）、boardpick（动作键与记抓取位）、inspectorpick（槽表与清槽）。

## Task 7 译文、术语、ADR 0018、截图
- CONTEXT.md：料、拾取段、拾取示教、拾取、记抓取位、贴装、只拾取、朝向分槽。
- ADR 0018：模板 = 核心三选一 + 拾取段叠加；拾取口径（以旋转中心为原点的平台坐标、刚体等价、分槽不回落）。
- 截图：向导第 1 步（拾取 + 贴装）、第 4 步示教。
- 闸门：全目标干净重建、全量两遍、i18n、节点健康。
