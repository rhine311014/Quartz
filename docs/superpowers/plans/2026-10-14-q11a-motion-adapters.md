# Q11a 运动输出适配器：契约、构型守卫与周期交换——计划（2026-10-14）

> 设计 `docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md`（R1–R8），摸底 `docs/superpowers/research/2026-10-14-q11-code-survey.md`。
> 每段：用例先红 → 实现 → 相关用例 → 变异 → 开发记录 → 本地提交（不推送）；全量在 T3、T6 跑。用例名一律英文（Windows 上 doctest 中文过滤匹配 0 例）。

## T1 契约与构型守卫（R1、R2）
- `AsmMotion.h`：`AsmDriveInfo`；`IAsmAxisDrive::driveInfo()` 纯虚、`IAsmMotion::driveInfo()` 带缺省；接口注释补线程 / 失败三类 / 不重发。
- `AsmSimStage` / `AsmPlcMotion`：构造带构型（缺省 XYθ；评审 A-M2 / B-m2 后：任意轴数构造构型必填，三轴 XYθ 另有构造）、非 XYθ 拒虚拟接口；`driveInfo`（仿真停得住、PLC 停不住）。`AsmRobotDrive::driveInfo`（停不住）。
- `AsmStageMotion`：构造核轴数、不符每次都拒；`driveInfo` 转交驱动。新 `asmMotionOf`。
- 组合根三处、`AsmStepRig` 改走 `asmMotionOf`。
- 用例：UVW / θXY / 机械手构型的仿真与 PLC 驱动直接当虚拟轴用被拒（原来照收）；`asmMotionOf` 轴数不符拒、XYθ 交回驱动本身、物理平台包换算；
  `AsmStageMotion` 轴数不符拒；驱动报的能力。

## T2 时限、时钟与停止说法（R6、R7、R8）
- `AsmPlcMotion` 截止改单调时钟；被停的原话改「已撤回运动请求（PLC 是否停轴由 PLC 程序定）」。
- `AsmMotionDef::nPollMs`（JSON `pollMs`，1–1000，缺省 10，只在不是 10 时写）；组合根用它。
- 组合根：从站通道时 PLC 映射区要在映像里，否则拒。
- 标定走位被停的说法按 `driveInfo().bStopHalts`。Q9a 设计 §1.4 的时限说法改对。
- 用例：pollMs 往返与范围；从站映像放不下拒；被停说法（停得住 / 停不住两种假运动）；PLC 被停原话。

## T3 周期交换驱动（R3–R5）
- `AsmPlcCodec`：32 位浮点编解码、字序（低字在前 / 高字在前）。
- 新 `AsmCyclicMotion`（`IAsmAxisDrive` over `IBvWordIo`）：设计 §3 的下发 / 读当前 / 停止位。
- 用例（内存寄存器 + 脚本执行机构线程）：正常下发（i32k / f32 × 两种字序）、迟到的回显与到位不算、故障（下发前 / 走的途中）点名故障码、没就绪拒、
  停止旗置停止位、超时置停止位、读当前解码、四轴布局、序号回绕跳过 0、新序号 ≠ 回显、下一次下发清停止位。全量一遍。

## T4 定义与装配（R3、R8）
- `AsmMotionKind::Cyclic = 4`（末尾追加）；`AsmCyclicDef`（out / in / format / wordOrder）；JSON 读写（只在种类为 cyclic 时写）、校验（设计 §3）。
- 组合根：周期交换接线（字读写通道、输入块一次读得完、从站映像放得下、物理平台包换算）。
- 用例：JSON 往返与校验各条；TestAsmDef「认不得的种类」锚点翻新；组合根经假 PLC（Modbus TCP，写入钩子当执行机构）跑通闭环一步；从站映像放不下拒。
  （实施时只直调了 `moveAbsolute`；整分支评审 A-M7 / B-m6 后补「经周期交换跑全流程收敛」的用例：执行机构到位后照新轴位重画虚拟场景。）

## T5 向导与看板（无裁定编号）
- `asmMotionChoices` 加 cyclic；向导模型 `setMotion("cyclic")` / `setCyclic`、通道记忆；向导页设置框；`AsmCreate` 合并 / 比较 / 审计；看板脚注。
- 用例：目录、模型、合并 / 比较 / 审计、脚注；界面场景（选周期交换露设置框、汇总、截图）。

## T6 收尾
- 译文、术语（周期交换）、ADR 0022（周期交换约定 + 构型守卫）、截图、整分支评审两人、修正、取舍记录、闸门（干净重建、全量两遍、i18n、节点健康）、
  收尾（删 .tmp_test/q11 与台账）、交接、记忆。
