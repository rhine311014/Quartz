# Q13a 产线运行时：统一启停、产线状态、PLC 产线控制块与接管（设计，2026-10-15）

> 路线 Q13「运行时与流程集成」第一段。摸底：台账 `survey-q13-code.md`（子代理原文，Q13 收尾时删，要点抄进本文 §0 与取舍记录）。
> 对标：MERLIC 26.03 中文手册（本机安装包解出，按页核过，不凭印象）——《MERLIC 状态机》《获取和释放 Frontend 中的写入权限》《MERLIC 配方文件》
> 《命令和信号（数字 I/O）》《插件与 PLC 之间的通讯》《用于与 PLC 通讯的字段》《错误处理》《结果模式》、OPC UA 插件《可用方法》《准备配方》《启动和停止执行》《监视事件和当前状态》。
> 遗留来由：Q2b「MVApp 参数和结果」页签 → Q13；Q2d 跨机触发 → Q13；Q2e 触发来源「数字 I/O」灰写 Q13；Q3 写入权限 / 执行状态小组件 → Q13 / Q14；
> Q6 B-Q2「PLC 远程换型必须先投回界面线程」；Q10c 配方引用采集序列；摸底查实的缺陷：换型的启动回调漏起装配工位。

## 0. 现状与 MERLIC 的事实

### 0.1 现状（摸底要点）

- **没有统一的运行时状态机**：整线运行态只有 `SolutionAssembler::started()` 一个布尔；顶栏「运行中 / 已停止」。出错后没有「出错态」，开机装配或启动失败弹框后**退出码 4 退出**。
- **启停路有九条，各写一份**：开机（`assembleAndStart` / `assembleOnly`）、顶栏启停（`setRunControl` 三个回调）、换型（`RecipeManager` 三个回调）、
  应用拓扑（保持原运行态）、标定保存后（**无条件起线**）、设备窗口重建（按传入）、BV 导入（按传入）、改位置表 / 卡槽 / 新建装配工位（`AsmTableApplyHooks`）、从机收推送（无条件起线）。
- **已核实的缺陷**：换型的启动回调（`main.cpp` 里 `RecipeManager` 构造的第 4 个回调）只起链路、工位、对位，**没起装配工位**（`s_pAsmAsm->start()`），
  也没有空容器检查；顶栏启动与开机 `assembleAndStart` 都有。后果：换型（及换型失败的回滚）之后装配工位的 PLC 命令字轮询与机器人请求监听都不起来，要人按「停止 → 启动」才恢复。
  根因就是启动路各写一份。
- **换型一律重新起线**，不看换型前在不在跑（停着时换型会把产线拉起来）。
- **PLC 不能启停整线、不能换型、不能复位**；没有状态字、心跳；主从 `Control`（Start / Stop / SwitchProduct）只有协议定义，主机不发、从机不接。
- **没有写入权限**：界面与通讯设备之间没有控制权互斥；启停没有能力闸（架构设计 §11 列过 `RunFlow`，没落地）。
- **审计**：顶栏启停记「工位启停」；开机、换型里的停与起、重装、从机重装都不记。

### 0.2 MERLIC 26.03 的事实（手册原文核过）

- **状态机**（基于 OPC UA Machine Vision Part 1）：Preoperational（启动后立刻进入）、Halted（全部停止、资源已释放、可安全断电）、Error（无效配方 ID、设备配置错、配方输入值个数与 MVApp 参数个数不符、
  相机连接中断、软触发帧在处理前被丢弃）、OperationalAutomaticMode（含 Initialized「已初始化、未加载配方」/ Ready「配方已加载、可运行；数字 I/O 与 Hilscher 也可在这里换配方」/
  SingleExecution / ContinuousExecution「一串单次执行，之间不回 Ready」）、OperationalFrontendAccessMode（Frontend 用户取得控制，通讯设备不许触发任何命令）。
- **转换**（状态图，命令标签 + 橙色自动转换）：Preoperational →SelectModeAutomatic→ OperationalAutomaticMode（另有自动转换）；Initialized →PrepareRecipe→ Ready（启动时默认配方自动准备）；
  Ready →PrepareRecipe→ Ready（换配方）；Ready →UnprepareRecipe→ Initialized；Ready →StartSingleJob→ SingleExecution →（自动 / Stop / Abort）→ Ready；
  Ready →StartContinuous→ ContinuousExecution →Stop / Abort→ Ready；OperationalAutomaticMode / Error →Halt→ Halted（Halted 可自转 Halt）；
  Error / Halted / OperationalAutomaticMode →Reset→ Preoperational（Preoperational 可自转 Reset）；Preoperational ↔ OperationalFrontendAccessMode 自动转换（获取 / 释放写入权限）。
- **状态码**（MELSEC 插件 `gMV_CurrentState`，按位）：Preoperational 1、Halted 2、Error 4、OperationalAutomaticMode 8（Initialized 24、Ready 40、SingleExecution 72、ContinuousExecution 136）、
  OperationalFrontendAccessMode 264。OPC UA `SystemInfo.CurrentState` 另一套编号（1 / 2 / 3 / 5 / 6 / 7 / 8 / FrontendAccess 100）。
- **命令码**（MELSEC `gMV_ReqCommandCode` / `gMV_AckCommandCode`，INT）：NoCommand 0、SelectModeAutomatic 1、PrepareRecipe 2、UnprepareRecipe 3、StartSingleJob 4、StartContinuous 5、
  Halt 6、Reset 7、Stop 8、Abort 9、DequeueResult 10、AcknowledgeError 11。配方 ID 另两个字段：`gMV_CommandRecipeIdInUse`（BOOL）+ `gMV_CommandRecipeId`（DINT）。
- **握手**：开始两字都是 0；PLC 写命令码 → 插件把同一个码写进 Ack 并开始执行 → PLC 看到镜像后把 Req 清 0 → 插件**命令执行完且看到 Req 已清 0** 才把 Ack 清 0（命令完成得比 PLC 清 Req 还快时，
  插件等 Req 清 0 再清 Ack，期间不会重复执行）。StartSingleJob / StartContinuous 在「实际工作已启动、状态已变」时就算执行完。
- **错误**：`gMV_ErrorCode`（DINT）插件启动时置 1 =「没有错误」，0 = 没起；出错时写错误码与 `gMV_ErrorCause`（引起错误的命令码，自发错误为 0）；PLC 用 AcknowledgeError 确认；
  前一个错误没确认时新错误排队、不覆盖。错误码高 4 位严重程度（1 关键 / 2 错误 / 4 警告）、次 4 位受影响组件（1 视觉系统 / 2 MVApp·配方 / 4 插件主机 / 8 本插件）、低 8 位性质。
  只处理本插件实例触发的命令引起的错误与自发错误。`gMV_Heartbeat`（WORD）插件运行时按周期递增、到上限回 1，0 = 没连。
- **写入权限**：RTE 模式下控制权缺省在通讯设备，连到 RTE 的 Frontend 只能看；MVApp 里放了「写入权限」小组件才能临时取得（状态变 OperationalFrontendAccessMode，
  通讯设备的执行与加载配方命令一律不许）；必须显式释放（小组件 / 菜单 / F2 / 关 Frontend 窗口），释放后经 Preoperational、OperationalAutomaticMode 回到 Ready，**释放不重新加载配方**；
  建议只给选定用户组。数字 I/O：FrontendAccess 期间 Ready 信号为 0、之前置位的结果信号清零。写入权限「仅供临时使用，不适用于连续使用」。
- **配方**（Q13b 细做，这里只记与运行时相关的）：只有准备好的配方能执行；同时只能准备一个；准备配方的方法返回只表示「已排队」，要另查 IsPrepared / RecipePrepared 事件；
  换成引用同一 MVApp 的配方不重载 MVApp（计数器等状态不清）；Halted 时配方页不可用。

## 1. Q13 拆段（三段，各自独立可验）

| 段 | 内容 | 交付 |
|---|---|---|
| **Q13a**（本文） | 产线运行时：状态机、九条启停路收成一个入口（顺带修换型漏起装配工位）、开机失败不退出、出错态与复位 / 停机、PLC 产线控制块（MERLIC 命令码与握手、状态字、心跳、错误码）、写入权限（接管 / 交还）、执行状态显示（顶栏、两个绑定控件）、启停审计 | 设计 / 计划 / ADR 0027 / 参考文档《产线控制块》 |
| **Q13b** | 配方编号与远程换型：PrepareRecipe / UnprepareRecipe（控制块 + 运行时）、配方编号稳定化与配方列表字段（NumberOfRecipes、PreparedRecipeId）、预备配方（停线窗口外先读好、合成好）、默认配方、配方引用采集序列（准备时激活）、换型审计改正（成功之后才记、回滚留痕） | 同上 |
| **Q13c** | 开放参数与结果：编辑器「配方参数和结果」页签（MVApp 参数 / 结果）、StartSingleJob 与作业号、结果记录（ResultId / RecipeId / JobId / ResultState + 按类型的结果字、自由运行 / 出队两种结果模式、DroppedResultCount）、迭代参数；数字 I/O 控制线（StartSingleJob / PrepareRecipe + RecipeIdBit0–3 → Ready / Error / ResultState / Result0..n）与装配工位 IO 触发 | 同上 |

跨机统一命令（主机 Start / Stop 带从机、跨机触发）放 Q13c 末尾按工作量定；做不进就写重开条件交 Q15（通讯插件）。宿主 DLL（`qz_start` / `qz_stop` / `qz_open_recipe`）与无头不走产线运行时，Q13 不动（§6）。

## 2. 产线状态（R1）

`quartz::vision::LineState`（新目录 `src/01视觉内核/运行时/`；01 层，界面层可直接认）：

| 状态 | 含义（Quartz） | 对 PLC 的状态码（MERLIC） |
|---|---|---|
| Preoperational 启动中 | 开机还没装配完；复位途中 | 1 |
| Initialized 未装配 | 装配了但没有可运行的工位（空方案）；Q13b 起「卸载配方」之后 | 24 |
| Ready 就绪 | 装配好、停着 | 40 |
| SingleExecution 单次运行 | Q13c | 72 |
| Running 运行中 | 连续运行（相机取流、工位处理每一次触发、装配工位接命令） | 136 |
| Error 出错 | 上一个生命周期动作失败（开机装配 / 启动 / 复位 / 换型后没能恢复运行），等复位 | 4 |
| Halted 停机 | 停了且资源已释放（工位拆掉、相机与通道关掉），等复位 | 2 |

正交的两项：
- **忙**（`busy()` + `busyWhat()`：启动中 / 停止中 / 复位中 / 停机中 / 换型中 / 重装中）——生命周期动作进行中，界面灰、新命令拒「忙」；PLC 看到的是 Ack 保持 + 状态位「忙」。
- **控制方**（§5）：本机 / PLC / 界面接管。接管时对 PLC 报 264（照 MERLIC：FrontendAccess 取代自动模式下的子状态），另有状态位单独告诉 PLC 此刻在不在跑（§4.3）。

MERLIC 有、这里**不照搬**的：Preoperational 在 Quartz 只是开机 / 复位的过渡（不停在这里等 SelectModeAutomatic，Quartz 只有「自动」一种）；
相机连接中断**不进出错态**（Quartz 的监视器自动重连，已有报警；进出错态等于要人复位，与自动重连冲突）——写进取舍。

## 3. 产线运行时 LineRuntime（R2）

### 3.1 职责与形状

`quartz::vision::LineRuntime`（QObject，界面线程上用；01 层，**不认识装配器**——同 `RecipeManager` 的做法：生命周期的每一步由组合根注入，用例用假步骤完整单测回滚与出错）：

```
struct LineSteps {                                  // 组合根注入
    std::function<bool(QString*)> fnAssemble;       // 按方案当前内容装配、不启动（原 assembleOnly：准备装配工位 → 装配器 build → 主从 → 对位 → 装配工位 → 推送出口）
    std::function<bool(bool bStartAlign, QString*)> fnStart;  // 起：空容器拒 → 装配工位重接 → 链路 → 工位与相机 → 装配工位轮询 / 监听 → 对位（可选）；任一步失败自己回滚到「停着」
    std::function<void()>          fnStop;          // 停：对位 → 链路 → 装配器（拆工位钩子：装配工位不接新命令 → 中止 → 等收尾）；恒成功
    std::function<void()>          fnRelease;       // 停机：在停的基础上把装配容器整个拆掉（相机、IO、运动设备、通道关掉）
    std::function<bool()>          fnStarted;       // 装配器此刻在不在跑（唯一事实来源，状态由它推出）
    std::function<bool()>          fnHasStations;   // 装配容器里有没有工位
    std::function<QString()>       fnBusyAction;    // 正在做动作的装配工位（优雅停止等它；没有 = 空）
    std::function<void()>          fnQuiesce;       // 装配工位不接新命令（优雅停止的第一步）
    std::function<bool(QString*)>  fnBeforeStart;   // 启动命令之前（编辑器欠的重装先做）；可空
    std::function<void()>          fnAfterAssemble; // 装配成功之后（编辑器「欠的重装」作废）；可空
};
```

- 这一份 `LineSteps` 由 **`src/10应用/LineSteps.{h,cpp}`** 按装配器们造出来（`makeLineSteps(LineStepDeps)`，把 `main.cpp` 里的 `assembleOnly` / `assembleAndStart` 与顶栏、换型两份启动回调**收成一份**）；
  `main.cpp` 与组合根用例**用同一个函数**造——这样「换型后装配工位起来了」这条回归用例测的就是 main 真用的那一份，不是用例自己拼的。
- **状态由事实推出**，不靠各处手动置：每个动作做完调 `settle()`：`fnStarted()` → Running；否则 有工位 → Ready、没工位 → Initialized；动作失败且期望在跑 → Error。

### 3.2 命令与入口

命令沿用 MERLIC 的码（`LineCommand`，0–11）；来源 `LineSource`（界面 / PLC / IO / 开机 / 换型 / 重装 / 主从）；调用者 `LineCaller{来源, 用户名}`。
统一入口 `submit(cmd, caller, args, done)`：界面线程上执行，完成时调 `done(LineResult{bOk, 错误码, 原因})`（同步命令当场调，优雅停止等完再调）。

| 命令 | 允许的状态 | 做什么 | Q13a |
|---|---|---|---|
| SelectModeAutomatic 1 | 除接管外 | Quartz 只有自动一种：成功、不动 | ✔ |
| PrepareRecipe 2 / UnprepareRecipe 3 | Ready / Initialized | 换型 / 卸载 | Q13b（本段回「本版不支持」） |
| StartSingleJob 4 | Ready | 单次 | Q13c（同上） |
| StartContinuous 5 | Ready | `fnBeforeStart` → `fnStart` → Running；失败 → Error | ✔ |
| Halt 6 | Initialized / Ready / Running / Error / Halted | 停 → 拆 → Halted | ✔ |
| Reset 7 | Initialized / Ready / Running / Error / Halted | 停 → 重新装配 → Ready（失败 → Error） | ✔ |
| Stop 8 | Running | **优雅**：装配工位不接新命令 → 等在跑的动作做完（定时器查、界面不卡，最多 10 s，超时按中止并记警告）→ 停 → Ready | ✔ |
| Abort 9 | Running | 立即：停（在跑的动作中止）→ Ready | ✔ |
| DequeueResult 10 | — | 结果出队 | Q13c |
| AcknowledgeError 11 | — | 控制块自己处理（§4.4），不进运行时 | ✔ |

- **不在允许的状态里一律拒**（照 MERLIC 的 BadNotExecutable）：运行中再收 StartContinuous、就绪时收 Stop 都是错误码「状态不允许」，不当成功（写进取舍：PLC 程序应先看状态字）。
- **忙时一律拒「忙」**：生命周期动作不重入（任何嵌套事件循环里排进来的命令也拒）。PLC 由握手保证同一来源不会叠命令；界面与 PLC 同时来，后到的拒。
- 重装（应用拓扑、标定保存后、设备窗口重建、BV 导入、改表 / 卡槽 / 新建装配工位、从机收推送）走 `reassemble(caller, policy, bStartAlign)`：停 → 装配 →
  按策略起（**保持原运行态**；设备窗口、BV 导入照传入；从机收推送强制起，从机没有本机启停入口）。**标定保存后改成保持原运行态**（原来无条件起线：停着标定完线被拉起来）。

### 3.3 换型接入

`RecipeManager` 不动编排（脏则存 → 快照 → 停 → 读 → 装 → 起 → 失败回滚），三个回调改由运行时给：
- 停 = `fnStop`；装 = `fnAssemble` + `fnAfterAssemble`；起 = **按换型前的运行态**：换型前在跑才 `fnStart`，停着的换完仍停着（新行为，写进取舍：原来停着换型会被拉起来）。
- 运行时接 `RecipeManager::switching(true / false)`：开始时记下「换型前在不在跑」、置忙「换型中」；结束时 `settle()`；**换型前在跑、结束时没在跑 → Error**（换型失败且回滚也没起来）。
- 修掉的缺陷：起回调就是 `fnStart`，与顶栏、开机同一份——装配工位的 PLC 命令字轮询与机器人请求监听换型后照常起来；回滚同。
- 界面换型照旧由 RunWindow 调 `RecipeManager::switchTo`（权限、了断草稿、确认窗都在那里）；**受控时先过写入权限**（§5）。

### 3.4 开机

`boot(bAutoStart)`：Preoperational → `fnAssemble` → 自动运行时 `fnStart` → `settle()`。
**界面模式开机失败不再退出**（原来弹框后退出码 4）：进 Error、窗口照常起来，报警台账记一条「产线」错误（原因原文），顶栏写「出错」、按钮变「复位」；
用户可以复位重试、换型到别的配方、开设备窗口查相机。无头模式不走运行时，退出码表不变；README 的界面模式那一行改写。

### 3.5 审计与报警

- 每个生命周期命令记一条审计：「产线启动 / 产线停止 / 产线中止 / 产线复位 / 产线停机」，从 = 之前的状态名，到 = 之后的状态名；
  界面来的记在当前用户头上（`Audit::record`），PLC / IO / 开机 / 重装 / 换型来的记在「PLC」/「IO」/「系统」头上、主从推送来的记在「主机」头上（`Audit::recordAs`；Q13a 评审 B-M1 对齐实现）。失败也记（到 = 「出错：原因」）。
  顶栏原来那条「工位启停」删掉（不重复记）。重装走的停与起不逐条记（应用拓扑、改表等各自已有审计），只在**失败进出错态**时记一条。
- 进出错态时发 `errorRaised(原因)`，组合根转给报警台账（来源「产线」、级别错误）。

### 3.6 线程与退出

- 运行时只在界面线程用；控制块线程来的命令经 `QMetaObject::invokeMethod(运行时, …, Queued)` 投进来，结果经回调交回控制块（锁内存一份）。
- 优雅停止的等待用界面线程上的定时器轮询 `fnBusyAction()`，不阻塞界面线程；等待期间来的命令拒「忙」。
- 退出：主窗口关闭时运行时 `shutdown()`——优雅停止在途就当场按中止收尾；控制块先停（写「停机」状态、心跳停），之后照原样拆装配器。

## 4. 产线控制块（R3）

### 4.1 机器级配置

控制块是**本机的**，不随配方走（照 MERLIC：通讯插件在 RTE Setup 里配，不在 MVApp 里）——它要在停线时、换型过程中一直在线，PLC 才能下「启动」「换型」；
方案里的通道在停线时随装配器一起停（`SolutionAssembler::stopAll` 最后停通道池），接不了这个活。

`config/line_control.json`（不存在 = 不启用，今天的行为不变）：
```json
{
  "enabled": true,
  "channel": { "name": "产线控制", "kind": "master",
               "transport": { "type": "tcpClient", "host": "192.168.0.10", "port": 502 },
               "protocol":  { "type": "modbusTcp", "unitId": 1 }, "requestTimeoutMs": 500 },
  "base": 1000,
  "pollMs": 20,
  "heartbeatMs": 500
}
```
- `channel` 与方案 comm 段的通道同一个格式（`comm::ChannelConfig`，主站 / 从站、TCP / 串口 / UDP、Modbus / MC / 上位链路都行；文本协议不行）。控制服务自己持一个通道池（只有这一条）。
- 与方案里的通道连同一台 PLC 是两条连接（TCP 一般没问题）；**串口不能与方案通道共用同一个口**（装配期报冲突）——写进已知代价。
- 配置坏了不拦开机：日志 + 顶栏控制方显示「产线控制配置有误」+ tooltip 原因；改配置要重启程序（本段不做热加载与设置界面，Q15 通讯插件统一做通道编辑界面）。

### 4.2 字地址表（相对基址 B，16 位字；32 位值低字在前，同 `plcmap`）

| 偏移 | 方向 | 字段 | 说明 |
|---|---|---|---|
| B+0 | PLC 写 | ReqCommandCode | 命令码 0–11 |
| B+1 | PLC 写 | CommandRecipeIdInUse | 1 = 用 B+2..3 的配方号（Q13b） |
| B+2..3 | PLC 写 | CommandRecipeId | 配方号（Q13b） |
| B+4..9 | PLC 写 | 保留 | Q13c 迭代参数等 |
| B+10 | 视觉写 | AckCommandCode | 握手回显 |
| B+11 | 视觉写 | CurrentState | MERLIC 状态码（§2） |
| B+12 | 视觉写 | StatusBits | bit0 就绪可启动、bit1 运行中、bit2 出错、bit3 界面接管、bit4 忙、bit5 停机、bit6 未装配、bit7 启动中 |
| B+13 | 视觉写 | ErrorCause | 引起错误的命令码（自发 = 0） |
| B+14..15 | 视觉写 | ErrorCode | 0 = 控制块没起；1 = 没有错误；其余见 §4.4 |
| B+16 | 视觉写 | Heartbeat | 1..65535 循环，按 heartbeatMs 递增 |
| B+17 | 视觉写 | BlockVersion | 地址表版本，本段 = 1 |
| B+18..19 | 视觉写 | CurrentRecipeNo | 当前配方的编号（0 = 不在方案库里 / 不知道） |
| B+20..21 | 视觉写 | NumberOfRecipes | 方案库里的配方数（Q13b 填；本段 0） |
| B+22..29 | 视觉写 | 保留 | Q13c 作业号、最近结果号、丢弃数 |

占 30 个字；每拍读 B+0..3（4 个字）、状态有变或心跳到点时写 B+10..21（12 个字）——通道单帧字数不够时装配期拒并点名（同装配工位命令字的做法）。
**与 MERLIC 的差异**（写进参考文档）：字段名与命令码、状态码、错误码结构照 MERLIC；地址按 Quartz 的「基址 + 偏移」排（MERLIC 导出全局标签 CSV、地址由插件配置定）；
PreparedRecipeIds 的 32 位布尔数组换成一个配方号（Quartz 同时只有一份在跑，PLC 读一个数更简单）；多一个状态位字（PLC 不用解位编码就能判运行 / 出错 / 接管）。

### 4.3 握手（视觉侧，每拍）

- **起控制块第一拍**：Req 已经非 0（开机前就留在那里的命令）→ **不执行**，Ack 回同一个码、错误码「遗留命令」，等 PLC 清 0（同 Q1 评审 I1 对装配命令字的处理：遗留命令重放是现场最怕的那种）。
- 空闲：Req 由 0 变非 0 → 写 Ack = Req（随状态块一起写）→ 投给运行时执行 → 在忙。
- 在忙：等运行时回结果；期间照常刷新状态字与心跳。完成 → 失败的写错误码与原因命令码 → 已完成。
- 已完成：等 Req 回 0 → 写 Ack = 0 → 空闲。命令完成得比 PLC 清 Req 还快，照 MERLIC 等 Req 清 0 再清 Ack，期间不重复执行。
- 在忙 / 已完成时 Req 变成另一个非 0 码（PLC 违反握手）：不理，等 Req 回 0（日志记一次）。
- 通道读写失败：本拍作废、下拍重来，日志按分类限频；连续失败期间控制方显示「PLC 未连接」。

### 4.4 错误码与确认

结构照 MERLIC（0xSCNN：S 严重程度 1 关键 / 2 错误 / 4 警告；C 组件 1 产线 / 2 方案·配方 / 4 控制服务 / 8 通道；NN 性质，Quartz 自定）：

| 码 | 意思 |
|---|---|
| 0x2401 | 命令码不认识 |
| 0x2402 | 当前状态不能执行这条命令 |
| 0x2403 | 界面已接管，PLC 命令不执行 |
| 0x2404 | 忙（另一个生命周期动作在进行） |
| 0x2405 | 本版不支持（Q13a：2 / 3 / 4 / 10） |
| 0x2406 | 遗留命令（控制块起来之前就在），没执行 |
| 0x2110 | 启动失败 |
| 0x2111 | 装配失败（开机 / 复位） |
| 0x4112 | 优雅停止等不到在跑的动作，已按中止收尾（警告：线已停） |
| 0x2120 | 换型后没能恢复运行（Q13b 起会细分配方错误 0x22xx） |

- 控制块起来时错误码置 1。错误进一个先进先出队列（上限 16，满了丢最旧并记日志）；显示的是最旧那条未确认的；AcknowledgeError（11）走正常握手，执行时弹出队头、显示下一条，空了置 1。
- 只报本控制块下的命令引起的错误与自发错误（开机 / 复位失败、换型后没恢复运行）；界面下的命令失败只体现在状态字（照 MERLIC「别的插件实例的命令引起的错误忽略」）。
- 关程序：写状态 2（停机）、状态位 0、Ack 0，心跳停。

## 5. 写入权限：接管与交还（R4）

- **受控**：控制块启用（配置有效）时产线受 PLC 控制。此时界面上的**启停、复位、停机、换型、进调机态**都要先「接管」；生产态里改判定限、确认报警等不受影响（不改生命周期、不换方案）。
  没启用控制块时界面照今天一样直接控制（不受控，无接管这回事）。
- **接管**：顶栏运行态 chip 点开的菜单「接管产线」（要新能力 `TakeOverLine`，工程师与管理员有，操作员没有；照 MERLIC 建议只给选定用户组）。
  忙时拒。接管不停线（与 MERLIC 不同：MERLIC 经 Preoperational 退出自动模式；Quartz 的热改参不需要停线）。接管期间 PLC 的生命周期命令一律回 0x2403、状态码报 264、状态位 bit3。
- **交还**：菜单「交还 PLC」；**降回操作员（登出 / 闲置自动登出）时自动交还**——接管「仅供临时使用」，人走了控制权必须回到 PLC，否则产线停着没人能启；关程序时自动交还（写状态之前）。
  交还不改运行态、不重载配方（照 MERLIC）。
- **进调机态**：受控且没接管时点「调机」→ 问「进调机要先接管产线（期间 PLC 不能启停与换型），接管吗？」→ 是 = 接管并进调机（要 `TakeOverLine`）；
  这样进来的接管在回到生产态时自动交还；先在菜单里接管再进调机的，回生产态不自动交还。
- 审计：「接管产线」「交还控制」（原因：手动 / 登出自动交还 / 回生产态自动交还 / 退出）。

## 6. 界面（R5）

- **顶栏运行态 chip**：显示产线状态（运行中 / 就绪 / 出错 / 停机 / 未装配 / 启动中 / 停止中 / 换型中 / 复位中），受控时后缀「PLC」或「接管」；
  改成 `ElidedChip`（最宽不超过现在「● 已停止」的宽度 + 受控后缀，量真运行画面窗口实宽不变——顶栏已满，见记忆）。tooltip 写全：状态、控制方、控制块通道、最近一次错误。
  点 chip 弹菜单：接管产线 / 交还 PLC（受控时）、复位、停机（各按状态与能力可用）。
- **启停按钮**：运行中「停止」、就绪「启动」、出错 / 停机 / 未装配「复位」；忙时灰并写在做什么；受控且没接管时灰（tooltip「产线由 PLC 控制：接管后才能在本机启停」）。
- ~~**装配看板运行段**状态 chip 改用产线状态（「产线停着」等措辞对齐）。~~（实现时不改，见 §10）
- ~~**绑定控件**（布局编辑器「添加控件」）：新种类「执行状态」（大字显示产线状态，颜色随状态；MERLIC 执行状态小组件）；按钮动作加「复位」「接管 / 交还」（MERLIC 写入权限小组件）。~~（挪 Q14，见 §10）
- 不做：MERLIC 执行控制小组件的「运行一次」（Q13c 有单次运行后再加）；写入权限释放时的「保存对话框 / 自动保存」（Quartz 改了就生效、换型前脏则存，已覆盖）。

## 7. 测试

- **运行时单测**（假步骤，同 `TestRecipeManager`）：每条命令在每个状态下准 / 拒（表驱动）、状态推导、启动失败进出错态并发报警、复位恢复、停机后只能复位、优雅停止等动作（假忙）与超时转中止、
  忙时拒、嵌套事件循环里排进来的命令拒忙、换型保持原运行态（在跑 → 起、停着 → 不起）、换型前在跑而结束时没在跑 → 出错、写入权限的准拒矩阵、自动交还、审计条数与执行者、开机失败进出错态。
- **组合根回归**（真装配器，`AsmImageRig` + FakePlc）：用 `makeLineSteps` 造步骤 + `RecipeManager` 换型：换型之后装配工位的 PLC 命令字轮询起来了（起第一拍把状态字里的旧值清 0、
  命令字照常回完成）；回滚之后同样；顶栏启动、复位后同样。**先红**：步骤按原 main 的换型启动回调写（不起装配工位）时这条红。
- **控制块**：内存字读写（`AsmMemoryIo` 同款）+ 假执行器：握手全过程、完成比清 Req 快、遗留命令、违反握手、错误队列与确认、心跳回绕、状态写入节流、通道失败重来；
  FakePlc（Modbus TCP 真通道）端到端一轮：PLC 写 5 → Ack 5 → 状态 136 → 清 Req → Ack 0；写 8 → 停 → 40。
- **界面**：子进程场景（同 Q3 / Q12c 的 AsmUi 夹具）：受控时启停按钮灰、接管后可用、降回操作员自动交还；出错态按钮「复位」；顶栏窗口实宽不变（量）；「执行状态」控件上屏随状态变。
- 变异、全量两遍、节点健康、i18n、脚手架照惯例。

## 8. 风险与已知代价

- 九条启停路一次收口，改动面大：每条路的新旧行为差别列表进取舍（标定后与换型后保持原运行态、开机失败不退出、启动审计改名）；组合根回归覆盖换型 / 回滚 / 顶栏 / 复位四条。
- 受控时界面被锁：PLC 掉线且没有工程师在场时，操作员不能在本机启线（照 MERLIC；要么修通讯、要么工程师接管）。
- 控制块是机器级配置、改了要重启；没有设置界面（Q15）。串口不能与方案通道共用。
- 优雅停止最多等 10 s；等的期间装配工位对新命令回「中止」。
- 宿主 DLL 与无头不走运行时（它们没有这些启停路；无头的退出码语义不变）。

## 9. 计划要点（T1–T6，详见计划文档）

T1 运行时核心与单测 → T2 `makeLineSteps` + 组合根回归（先红：换型漏起装配工位）→ T3 main 九条路收口、开机失败不退出、标定后保持运行态、审计 →
T4 控制块（内存版 + FakePlc）与控制服务（机器级配置）→ T5 写入权限与界面（chip、菜单、按钮、调机门、绑定控件、看板）→ T6 文档（ADR 0027、参考文档、CONTEXT、取舍记录）、整分支评审、变异、闸门、提交。

## 10. 实现时改定（T1–T5）

- **绑定控件挪 Q14**：§6 原定的「执行状态」控件与「复位」「接管 / 交还」按钮动作不在本段做——Q14 操作员界面设计器统一做控件库，现在往旧布局编辑器加两种控件到那时要重做。
- **装配看板运行段不改**：它的状态 chip 说的是这个装配工位（忙 / 空闲 / 产线停着），产线级状态在顶栏 chip。
- **进调机的接管门在四个入口都有**：顶栏「调机」、BV 模板编辑、精度体检、工步追踪（这三个也会把界面切进调机态）。
- ~~**从机收推送遇到运行时忙**：每 0.5 s 重试、最多 20 次~~ → 评审 A-C2 改：保持原运行态、运行时记欠装忙完补做（`reassembleWhenIdle`），从机指纹等真装上才改。
- **运行时出错信号带错误码与来源**（`errorRaised(原因, 码, 来源)`）：控制服务据此只把自发错误报给 PLC。
- **每次装配成功都作废编辑器欠的重装**（`fnAfterAssemble`）：原来只有换型与改表这么做。
- **换型确认框按运行态说话**：`recipeSwitchPrompt` 加「此刻在不在跑」，停着时说「切完仍停着」。

## 11. 整分支评审之后改定（详见取舍记录 §3）

- **控制块状态机只由读推动**：回显写失败照常执行 / 转态（主站写超时不等于没送到）；队列只在起控制块时清；读写断开恢复后第一拍的非 0 命令按遗留处理。
- **欠装**：受控没接管时界面那边的重装不做、记欠装（启动前补）；忙时的主从推送记欠装、忙完补；任何一次装配成功都算还了。§3.2「重装：忙时拒」对主从推送不成立。
- **停机之后只有复位能回来**：停机态的重装、换型只改方案（§2 状态表里「出错 / 停机 → 重装可回就绪」那条对停机不成立）。界面停机态不给换型。
- **重装 / 复位不急停对位**（`fnStopForRebuild`）；停止、中止、停机、换型仍急停。
- **纯主机算有工位**（本机零工位、工位全派给从机）。
- **§6 运行态 chip 改 ElidedChip**（整段按色调上色）；后缀多「PLC 未连接」「控制配置有误」两种；调机态里菜单不给交还；菜单停机要「接管产线」能力。
- **§4.4 C=4 是「命令入口」**（准拒，不论哪层判）；自发错误 = 开机、重装、换型失败（PLC 的复位失败随命令报，界面命令失败不报）。
- **受控时开机不自动运行**（等 PLC 的 5）。
