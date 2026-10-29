# A2-kernel-runtime 审核报告

> 范围：工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`（分支 p3-visual-system，提交 d533c496）下
> `src/01视觉内核` 根目录文件、`src/01视觉内核/abi`、`src/01视觉内核/运行时`、`src/02引擎`。
> 全程只读：没改源码、没构建、没跑用例。
>
> 做法：主审自己读引擎 / 数据模型 / abi / 插件宿主 / HALCON 引擎；另分四片并行审（运行时、工位线程、方案配方装载、标定与节点引用），
> 主审对各片的「严重」条目逐条回到源码复核过（下文标「主审复核」）。共 18 条：**严重 3、重要 5、次要 10**。

---

## 严重

### 1. 软触发类单相机工位认领「上膛之前就躺在队列里的旧帧」，之后每件都用上一件的图判，而且一直错下去
- 严重度：严重（合格判错：图与件号错位）
- 把握：确定（主审复核）
- 位置：
  - `src/01视觉内核/StationRunner.cpp:596-622`：`claimFrame` 的陈帧判定只在 `if (m_optArmed)` 里，只对 requestRun 生效。普通 `softTrigger` / IO / HwSync 上膛不核帧时刻
  - `src/01视觉内核/StationRunner.cpp:531-537`：没在等帧时工作线程不弹队列，晚到的帧一直留在队里
  - `src/01视觉内核/StationRunner.cpp:287-306`：`armImpl` 已经写了 `m_nArmTsUs`，但不清队列，也只有多相机凑组用这个时刻
  - `src/00工程底座/BoundedQueue.h:81-95`：`pop` 不调 `expireLocked()`，帧龄上限只在下一次 push 时生效
- 触发：
  1. IO / 软触发工位第 N 件相机慢了，超过 `timeoutMs`（缺省 500 ms），记一条无帧超时 NG。帧 N 随后到达，工位没在等帧，帧 N 留在队里。
  2. 第 N+1 件触发：上膛叫醒工作线程，`pop` 立刻拿到帧 N。`claimFrame` 不核时刻，直接认领。第 N+1 件就按第 N 件的图判，按第 N+1 件的件号发布。
  3. 随后帧 N+1 到达，又留在队里，第 N+2 件拿到它。从此队里总有一帧，永远慢一帧，也再不会超时，没有任何机制能掰回来。
  - 另两条同样会走到这里的路径：
    - 两个软触发工位共用一台相机、各自被触发（`SolutionAssembler.cpp:809` 把帧扇给两个队列）；
    - 单次运行时同一台相机被戳两次。`LineSteps.cpp:364` 的注释说多出的那帧「丢掉」，实际会留到下一单。
- 依据：
  ```cpp
  // StationRunner.cpp:598-602
  if (bSoftware) {
      if (!m_bWaitingFrame.load()) return false;
      if (m_optArmed) {   // 只有按请求运行才判陈帧
          ... if (nEarliestUs > 0 && nEarliestUs < m_optArmed->nArmTsUs) { ...; return false; }
  ```
  - Q2d 裁定（`docs/superpowers/specs/2026-10-11-quartz-q2d-rulings.md:128-133`，A-I2）已经点名过这条路径，写明根治办法是把陈帧判定扩到普通软触发，当时留作「另开」，至今没做。
  - 用例：`TestStationRunner` / `TestStationTrigger` 没有「单相机普通软触发 + 队里有旧帧」的用例；`TestStationMultiCam` 的丢陈帧只覆盖多相机凑组。
- 建议修法：`claimFrame` 的软触发分支在没有请求时，也按 `m_nArmTsUs` 判陈帧（帧时刻大于 0 且早于上膛时刻，就丢掉、计 `nStaleDropped`、接着等）。另建议 `BoundedQueue::pop` 先 `expireLocked()`。

### 2. 换型后 `clearDirty()` 抹掉了装载器置的「脏」：老配方沿用的连线不会写进流程，从 .bak 载入的主文件也不会被修好
- 严重度：严重。代码自己的注释把这个后果定为「评审第二轮严重 1」：判定规则左字段空、判得偏松、没有告警。
- 把握：确定（主审复核）
- 位置：
  - 抹掉脏标记：`src/01视觉内核/RecipeManager.cpp:574-576`
  - 被抹掉的置脏：
    - `src/01视觉内核/RecipeDoc.cpp:263`：沿用老配方连线后置脏
    - `src/01视觉内核/RecipeDoc.cpp:359`：流程从 .bak 载入后置脏
    - `src/01视觉内核/RecipeDoc.cpp:394`：方案或配方从 .bak 载入后置脏
  - 受影响的判断：`src/01视觉内核/RecipeManager.cpp:291`
- 触发：
  1. 换型（界面下拉或 PLC 准备配方都走 `switchToPath`）切到一份老程序存的配方（version < 3）。`composeSolution` 沿用配方里的连线，并 `markDirty()`。
  2. `switchToPath` 先调 `m_solution.replaceContent(std::move(loaded))`，这一步会把脏标记原样带过来（`Solution.cpp:1164`）。紧接着又调 `m_solution.clearDirty()`，脏标记就没了。
  3. 不做别的改动，直接「新建配方（照抄当前）/ 另存为」。流程文件已存在、方案又不脏，于是不写流程（`RecipeManager.cpp:291`）。新配方拿到的是流程里重置出来的缺省连线。
  - 同一行还让 HC13 设计 R1-3「从 .bak 载入要置脏」在换型这条路上失效。
- 依据：
  ```cpp
  m_solution.replaceContent(std::move(loaded));   // 已带上 loaded 的脏标记
  m_strCurrentPath = strPath;
  m_solution.clearDirty();   // 20260914 ZJH 刚从盘上读进来的，没有未存改动
  ```
  - 这行写于 09-14，早于装载器开始用「脏」表示「需要存盘」（HC13 在 10-21，P2-a5 在 10-24）。
  - 用例：`TestRecipeConnections.cpp:447-470` 与 `TestHc13AtomicSave.cpp` 只测了直接调 `loadSolutionFile` 的开机路径，换型之后的脏标记没有用例覆盖。
- 建议修法：删掉第 576 行。`loaded` 只有在装载器明确要求存盘时才是脏的。

### 3. 停机时队列里没跑的帧，下次 start 后不论多旧都会被跑并发布：「超龄帧由 maxAgeMs 兜底清掉」不成立
- 严重度：严重。按项目自己的口径（HC13 B-S1）：新一段运行开头冒出旧件号的结果，会让 IO 结果脉冲 / 按序剔除错位。
- 把握：确定（主审复核）
- 位置：
  - `src/01视觉内核/StationRunner.cpp:156-159`：`start()` 只调 `restart()`，注释称超龄帧由 maxAgeMs 兜底
  - `src/01视觉内核/StationRunner.cpp:518-524`：喊停后工作线程不再弹队列
  - `src/00工程底座/BoundedQueue.h:81-95`：`pop` 不判帧龄
- 触发：
  1. 硬触发 / 连续工位的队列里压着 1–4 帧时停线：`stopAll` 先停相机，再 `requestStop` 全部工位。工作线程看到 `m_bStop` 就只睡不取，这些帧原样留着。
  2. 过一段时间 `startAll`，复用同一批运行器（`SolutionAssembler.cpp:831-833`）。
  3. 工作线程第一件事就是 `pop` 到这些旧帧，逐个跑完并发布，抢在相机第一帧之前。
- 依据：
  - 同文件 `:218-219` 写明了同类后果：「留到下次启动才发就成了『新作业开头冒出一条旧件号的 NG』（IO 脉冲剔除错一位）」。因此漏检记录在 `stop()` 里补发、在 `start()` 里清掉，残留帧却没有对应处理。
  - M7 注释写的兜底（「超龄的由队列的 maxAgeMs（默认 500 ms）自动清掉」）在代码里不存在：`pop` 不清过期帧，清过期只发生在 push 里。
  - 用例：没有「停机留帧 → 重启」的用例。
- 建议修法（二选一）：
  - `start()` 里调 `m_pQueue->clear()`；
  - 或在 `stop()` 收场时把残留帧当漏检发出去（与 HC13 口径一致）。
  - 也可以让 `pop` 先 `expireLocked()`，使注释里的兜底真正成立。

---

## 重要

### 4. 软触发挂的件号在「等帧位已放掉」之后才取，紧接着来的下一次触发会把它改写
- 严重度：重要（偶发，后果是件号错位：这一轮记成下一件的号，下一件记成 0）
- 把握：确定（窗口窄）
- 位置：
  - 正常路径：`src/01视觉内核/StationRunner.cpp:621` 在请求锁里放掉等帧位，到 `:792` 的 `runOne` 才 `m_nPendingPartNo.exchange(0)`
  - 超时路径：`:578` 放位，`:898` 才取件号
  - 多帧采集：`:1008` 放位，`:1010` / `:792` 才取件号
- 触发：
  1. 从机 `LocalExecutor::trigger` 调 `softTrigger(42)`。帧到达后 `claimFrame` 把等帧位置假、放锁。
  2. 工作线程进入 `runOne` 之前被抢占，或者先在 `:553` 跑 `publishMissed`。
  3. 这时下一件 `softTrigger(43)` 判忙通过，写 `m_nPendingPartNo = 43`。
  4. 工作线程 `exchange(0)` 拿到 43，帧 42 的记录记成 43；下一轮 exchange 只得到 0。
- 依据：
  - 头文件 `StationRunner.h:315-317` 的约定是：「在置等帧位之前写：工作线程只有看到 waiting=true 才会去读它」。实际的读发生在等帧位放掉之后。
  - Q2d A-C1 只修了「输家改写赢家的件号」。用例 `TestStationTrigger` 不覆盖这个窗口。
- 建议修法：在 `claimFrame` 与判超时的请求锁里就 `exchange` 出件号，随帧 / 随超时一路传到 `runOne` / `publishTimeout`。`runCaptureSequence` 放位也挪进请求锁。

### 5. 单次运行期间收到「装完就起」的重装，会记成欠装；这一单做完补装时直接起了连续运行
- 严重度：重要（没人按启动，产线就进了连续运行：相机取流、出结果、往 PLC / IO 结果区写）
- 把握：代码路径确定；能不能撞上取决于单次运行的时长（作业超时缺省 10 s，最长 600 s）
- 位置：
  - `src/01视觉内核/运行时/LineRuntime.cpp:1029-1033`：单次运行中的重装记成欠装，策略原样留下
  - `:1107-1129`：补装时带着原策略
  - `:1053`：`bRun` 对 Run 策略不看当时在不在跑
  - 调用方：`src/10应用/main.cpp:1892-1897` 用 `assembler.started()` 判「在跑」；`src/10应用/AlignWiring.cpp:205` 同样
- 触发：
  1. 本机控制（或已接管）时点「运行一次」，参与工位在等外部触发。
  2. 这期间在设备页绑相机 / 点「应用」，或做一次 BV 导入。单次运行已经 `startAll` 过装配器，`assembler.started()` 为真，于是传进来 `ReassemblePolicy::Run`。
  3. `reassemble` 看到 `m_bSingle`，调 `owe(..., Run, bAuto=true)`。
  4. 这一单做完，`finishSingle → settleAssembled → stateChanged → maybeFlushOwed`，下一拍调 `reassemble(Run)`，`fnStart` 起连续运行，状态进 136。
- 依据：
  - `LineRuntime.h:142-143` 只承诺 KeepState 在补做那一刻按当时的运行态重判，Run 没有这层保护。
  - 换型那一路修过同一个坑（`:1228`：`m_bSwitchWasRunning = started() && !bWasSingle`），重装这一路没有。
  - 用例 `TestLineRuntime.cpp` 里的 Run 策略都不在单次运行中。
- 建议修法：`m_bSingle` 分支里把 Run 降成 KeepState 再记欠装；或者把调用方判「在跑」的口径改成 `lineRt.state() == Running`。

### 6. 老的整份方案「另存为配方」时，盘上已有同名流程文件就直接沿用（可能是旧拓扑或别的方案的）；方案脏时又反过来覆盖它
- 严重度：重要（新配方少一步检测，告警只进日志）
- 把握：确定（满足前提就一定触发）
- 位置：`src/01视觉内核/RecipeManager.cpp:277-298`
- 触发：
  - 情形一：
    1. 打开老格式的 S.json，另存为 R1，在「切过去吗」那一步选否。
    2. 在 S 上加检测节点 N 并存盘，只写了 S.json。
    3. 再从 S 另存为 R2。S 不脏、流程文件已在，于是沿用旧流程。
    4. N 在合成时被当成「流程里已不存在」丢弃，R2 跑起来就少了这一步检测。
  - 情形二：两份老方案的 name 相同（资源管理器里拷一份就是这样）。第二份在脏的时候另存为，会覆盖第一份写出的流程，挂在那条流程上的配方全部换成第二份的拓扑。
- 依据：
  - 判断只有 `if (!QFileInfo::exists(strFlowPath) || m_solution.isDirty())`，没有核对盘上那份流程是不是自己的、是不是最新的。
  - 新建方案那条路（`NewSolution.cpp:190-192`）遇到同名流程会直接拒绝。
- 建议修法：当前方案不是合成产物、而盘上已有同名流程时，先比一下两边的结构；不一致就拒绝，或者让用户改名。

### 7. 流程名不做文件名校验：自带的 `recipes/t1_demo.json` 一旦另存为配方，流程文件就会落进 6 层子目录
- 严重度：重要
- 把握：嵌套目录这一步确定；后面的后果链「可能」
- 位置：
  - `src/01视觉内核/RecipeDoc.cpp:33-35`：`flowFileName` 直接拼字符串
  - `src/01视觉内核/RecipeManager.cpp:277,284`
  - `src/01视觉内核/RecipeDoc.cpp:454,466`
- 触发：
  1. `t1_demo.json` 的顶层 name 含 6 个 ASCII「/」（已核实）。
  2. 另存为配方时，mkpath 会建出嵌套目录，文件名变成 `OCR）.flow.json`。装载拼的是同一个路径，照样能跑。
  3. 但 `StationRename.cpp:292-305` 的 `otherFlowsHaveStation` 只扫 flows 顶层，看不见这份流程。
  4. `StationEdit.cpp:150` 据此决定给同名工位改名时「搬」资产 / 标定目录而不是「拷」，挂在嵌套流程上的配方就丢了模板或标定。
  - 名字里如果有「:」，Windows 上会写成 NTFS 备用数据流。
- 依据：`NewSolution.cpp:34-49` 已有 `flowNameProblem`，但另存为配方与 `saveSolutionFile` 这两个出口都没调它。
- 建议修法：两个出口写流程前都过一遍 `flowNameProblem`；或者让 `flowFileName` 把名字映射成安全文件名。

### 8. 改了「模型区域」后，穴位「按旧模型示教」的过期提醒永远不出：指纹里 modelRoi 那一段恒为空串
- 严重度：重要（体检漏判：穴位按旧落点归位，现场没有任何提示）
- 把握：确定（主审复核）
- 位置：
  - `src/01视觉内核/InstanceRegions.cpp:219-227`（`cavityModelFingerprint`）
  - `src/01视觉内核/NodeRefs.cpp:212-224`（`effectiveRefValue` 一律 `.toString()`）
- 触发：
  1. 三个匹配之一示教了穴位（存了 `cavityFp`）。之后只在属性表里拖动「模型区域」。
  2. 算子当场按新区域重训（`ShapeMatchTool.cpp:1212-1227`），`trainRequest` 不变。
  3. 模型原点跟着区域走，件的落点整体偏移，穴位却还是旧坐标。
  4. 指纹前后相同，体检（`NodeRefCheck.cpp:800`）与穴位页（`NodeSetupWindow.cpp:1504`）都不报。
- 依据：
  - `modelRoi` 的规格是 `P::Roi`，值是 QVariantMap（`ShapeMatchParams.cpp:43`；方案 JSON 里也是对象，`recipes/default.json:21`）。
  - Qt 6 里 `QVariant(QVariantMap).toString()` 得空串，所以指纹里这一段永远是 `modelRoi=`。
  - `InstanceRegions.h:109` 与 `NodeRefCheck.cpp:798` 的注释都写明指纹要包含模型区域。
  - 用例 `TestCavityAssign.cpp:166-181` 与 `TestNodeRefCheck.cpp:1169` 都没有改 modelRoi 的情形。
- 建议修法：指纹取值不走 `effectiveRefValue`，Map / List 类参数先序列化成紧凑 JSON 再拼。补一条「只改 modelRoi，指纹要变」的用例。上线时提醒用户：已存的老指纹会一次性全部判成过期。

---

## 次要

### 9. 方案 JSON 的 `trigger.timeoutMs` 不校验：0 或负数照收，软触发每件约 50 ms 就判超时
- 严重度：次要
- 把握：确定
- 位置：`src/01视觉内核/Station.cpp:69`
- 触发：手改或导入时写成 `"timeoutMs": 0`（或负数），截止就是当下或已过，`loopOnce` 一次 `pop(50)` 落空就判超时。每件都是无帧 NG，晚到的帧又会喂给第 1 条。
- 依据：
  - 同一函数对 `delayUs` / `ioLine` / `heartbeatMs` / `budgetMs` 都是「非法值拒绝、不钳位」（`:70-71`、`:161-173`），唯独这个键直接 `toInt(500)`。
  - 界面入口 `Solution::setStationTrigger` 拒绝 `< 1`（`Solution.cpp:648`），两个入口口径不一。
- 建议修法：`fromJson` 里 `< 1` 就拒绝并点名，与 `setStationTrigger` 同口径。

### 10. 受控来源全撤时，接管被静默清掉，不记「交还控制」审计
- 严重度：次要
- 把握：确定
- 位置：`src/01视觉内核/运行时/LineRuntime.cpp:212-216`
- 触发：界面接管时最后一份受控来源被撤（`CommPluginHost.cpp:1056` 停掉最后一个 control 级插件，或 `main.cpp:1064` 换型撤掉主从那一份），`m_bTakenOver` 直接置假，不写审计也不写日志。审计里只剩一条孤立的「接管产线」。
- 依据：`release()`（`:263-274`）会记审计并写明原因。用例 `TestLineRuntime.cpp:1922/1932` 不核审计。
- 建议修法：补一条「交还控制」审计；或者复用 `release()`，加一个原因值。

### 11. IO 控制线：接管期间下的启停如果「已在目标状态」，按做成处理，不锁存 Error，与 line-io.md §5 不一致
- 严重度：次要
- 把握：可能。文档 §3 与 §5 自己有矛盾，代码选了 §3。
- 位置：`src/01视觉内核/运行时/LineIoControl.cpp:298-305`
- 触发：界面接管、产线停着时，PLC 在 stop 线上给上升沿。运行时回 0x2403，但 `collectDone` 只看 `Stop && !bRunning`，按做成清锁存，Error 不置 1。
- 依据：
  - `docs/reference/line-io.md` §5：接管期间沿触发的启停「算没做成，Error 锁存为 1」。
  - 同文档 §3：已在目标状态的「算做成，不置 Error」。
  - 用例 `TestLineIoService.cpp:396` 只核了复位。
- 建议修法：`bAlready` 只在 `res.nError` 是「不可执行」时才认；或者改文档 §5，写明例外。

### 12. 给当前正在跑的老格式方案「重命名」，下次存盘名字会被改回去
- 严重度：次要
- 把握：确定
- 位置：`src/01视觉内核/RecipeManager.cpp:461-496`
- 触发：`renameRecipe` 只改了文件里的 name，内存里的 `m_solution.strName` 还是旧名，而且没拦着当前那份。之后 `Solution::save` 按 `strName` 整份写出（`Solution.cpp:205`），名字就回到旧的。配方格式那一支有保护（`RecipeDoc.cpp:481`），老格式这一支没有。
- 建议修法：重命名的就是当前那份时，同步改 `m_solution.strName`。

### 13. `saveSolutionFile` 的配方分支先写流程、再写配方，两步之间没有事务
- 严重度：次要
- 把握：可能
- 位置：`src/01视觉内核/RecipeDoc.cpp:464-491`
- 触发：
  1. 改了节点名后存盘：流程写成功，配方写失败（磁盘满、文件被占用）。方案仍是脏的，会重试。
  2. 重试之前进程崩溃或断电。
  3. 结果：流程是新节点名、配方还是旧键。旧键被当孤儿忽略，节点按缺省跑，并标上「本配方尚未设定」。
- 建议修法：两个文件都先写临时名再依次换名；或者配方写失败时把流程退回 .bak。

### 14. 删配方会留下 .bak 与 assets/<名>，之后用同名另存为会静默用上旧东西
- 严重度：次要
- 把握：可能
- 位置：
  - 删除：`src/01视觉内核/RecipeManager.cpp:432-459`
  - 另存为前的存在检查：`:268`
  - `relocate`：`:319-335`
- 触发：
  1. 删配方 B，`B.recipe.json.bak` 和 `assets/B` 都还在。
  2. 再另存一份叫「B」的配方。源资产没训练过（文件不存在）时，`relocate` 直接返回 `assets/B/…`，指到旧 B 的模板，新配方静默用上旧产品的模型。
  3. 另外，新文件第一次写盘不刷新 .bak，这期间主文件一坏，就会退到被删配方的备份（会报警）。
- 建议修法：删配方时一并删 .bak。`relocate` 遇到「源不在、目标已在」时，把目标当残留清掉。

### 15. 流程群组只认 name / members 两个键，整份重写时会丢掉群组项里的其它键
- 严重度：次要
- 把握：确定
- 位置：`src/01视觉内核/FlowGroups.cpp:72-95`、`:149-197`
- 触发：
  1. 新版本在群组项里加了显示用的键（按 ADR 0010 不升格式版本）。
  2. 本程序打开编辑器时 `sanitizeGroups` 会重写群组（`FlowEditController.cpp:2353`）；节点改名或删节点时 `FlowCanvasModel.cpp:315/374` 也会重写。
  3. 这些键随之被抹掉。
- 依据：开放项那边已经用 `objRaw` 保留原文（`SolutionInterface.cpp:109-165`），群组没有照做。
- 建议修法：`FlowGroup` 加 `objRaw`，写回时以原文为底，再盖上 name / members。

### 16. 五处提示文字写成 `%1%%`，界面上显示两个百分号
- 严重度：次要
- 把握：确定
- 位置：
  - `src/01视觉内核/CalibQuality.cpp:385`、`:391`、`:474`、`:480`
  - `src/01视觉内核/CalibPointSession.cpp:265`
- 触发：标定质量报告、九点覆盖度不足时，显示成「覆盖 35.0%%」。
- 依据：`QString::arg` 与 `translate` 都不处理 `%%`。仓库在 `src/10应用/SoakVerdict.cpp:63-65` 记过同一个坑。
- 建议修法：改成单个 `%`。

### 17. 编码板码文带 MM 单位时，坐标先按整毫米取整，小数毫米格距会错认格位
- 严重度：次要
- 把握：可能（现有实测板是 1 mm 格距、整数坐标，碰不到）
- 位置：`src/01视觉内核/CalibCodedBoard.cpp:56-57`（`nCellX = lround(dX)`）、`:221-222`
- 触发：0.5 mm 格距的板，码文 `"2.5,5 V1 P2 MM"`：`lround(2.5)` 得 3，除以格距得 6 格，真值是 5 格。只解出 2–3 个码时，偏差进入起步映射，可能整片错一格，或全被滤掉、检测失败。
- 依据：`CalibBoardCode::nCellX` 是 int，小数在解析时就丢了。用例 `TestCalibCodedBoard.cpp:223-225` 里带 MM 的码全是整数毫米。
- 建议修法：码坐标存 double，除完格距再取整。

### 18. `HalconEngine::setThreadNum` 设完不读回：各线程预算之和超过逻辑处理器数时，后设的线程静默没设上，函数照样返回成功
- 严重度：次要（性能隔离失效：试跑 / 回测线程或后起的工位吃全局 thread_num，与产线抢核，节拍抖动。不影响读数）
- 把握：「不读回」确定；「HALCON 静默落空」取自 10-15 Q12b 基准的实测记录：预算和超过 16 后，后设线程的 `tsp_thread_num` 读回 −1，`SetSystem` 不抛
- 位置：
  - `src/02引擎/HalconEngine.cpp:288-297`
  - 预算来源：
    - `src/10应用/SolutionAssembler.cpp:139-143`：工位按「逻辑处理器数 ÷ 工位数」分满
    - `src/07适配层/LocalFlowRunner.cpp:169`、`src/07适配层/TemplateEval.cpp:40`：各再设 2
- 触发：
  1. 产线在跑，各工位预算之和等于逻辑处理器数。
  2. 工程师打开编辑器 / 节点设置窗口：`FlowEditController.cpp:710` / `NodeSetupWindow.cpp:401` 新建 `LocalFlowRunner`，工作线程设 2，总和超限。
  3. 这次设置静默不生效，试跑线程按全局 16 线程跑，正是 `docs/跨线协调-HALCON线程预算.md` 方案 B 要堵的「与产线抢核」。
  4. 两个工位时，后起的那个工位自己也可能落空。
- 依据：
  ```cpp
  HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_thread_num"), HalconCpp::HTuple(static_cast<Hlong>(nThreads < 1 ? 1 : nThreads)));
  return true;   // 不读回核对
  ```
  - `docs/跨线协调-HALCON线程预算.md:149-150` 写「预算之和略超核数不会出错，只是回到抢核」，与实测不符。
- 建议修法：
  - 设完立刻 `GetSystem("tsp_thread_num")` 读回，不等就返回 false 并带上读回值，让调用方的 Warn 真能报出来。
  - 工位预算按「逻辑处理器数 − 非工位线程预留」再分。
  - 同步订正跨线协调文档里那句话。

---

## 违反模块规定

| # | 规定原文（出处） | 违反位置 | 对应条目 |
|---|---|---|---|
| a | 用户决策 D-S2-2：「策略 1（沿用上一帧）……明确不实现：会让同一个工件被判两次」（`StationRunner.h:29-39`） | `StationRunner.cpp:596-622`：普通软触发事实上会用上一件的帧判当前件 | 第 1 条 |
| b | HwSync 定义：「工位侧同软触发（等上膛、带超时等**上膛之后的第一帧**）」（`Station.h:14-15`） | `StationRunner.cpp:598-622`：普通上膛不核帧时刻 | 第 1 条 |
| c | 终审 M7 注释：「超龄的由队列的 maxAgeMs（默认 500 ms）自动清掉兜底」（`StationRunner.cpp:156-158`） | `BoundedQueue::pop` 不清过期帧，兜底不存在 | 第 3 条 |
| d | `m_nPendingPartNo` 约定：「在置等帧位之前写：工作线程只有看到 waiting=true 才会去读它」（`StationRunner.h:315-317`） | `StationRunner.cpp:621→792`、`:578→898`、`:1008` | 第 4 条 |
| e | Station.cpp 自立的「非法值拒绝、不钳位」（`Station.cpp:70-71`、`:161-163`） | `Station.cpp:69` 的 `timeoutMs` | 第 9 条 |
| f | HC13 设计 R1-3 / R1-4：「bak 读成功……并把方案**置脏**（下次存盘就把主文件修好）」（`docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md:34-38`） | `RecipeManager.cpp:576` 的 `clearDirty()` | 第 2 条 |
| g | 方案「未知键原样保留（前向兼容）」（`Solution.h:16` 引 spec §5.6） | `FlowGroups.cpp:89-95` | 第 15 条 |
| h | `docs/reference/line-io.md` §5：接管期间沿触发的启停「算没做成，Error 锁存为 1」 | `LineIoControl.cpp:298-305`（文档 §3 与 §5 自相矛盾） | 第 11 条 |
| i | ADR 0027 把「接管产线 / 交还控制」列为成对审计的事件 | `LineRuntime.cpp:212-216` 静默清接管 | 第 10 条 |
| j | `docs/跨线协调-HALCON线程预算.md:149-150` 的说法与实测不符（文档错，不算代码违规） | `HalconEngine.cpp:288-297` 未读回 | 第 18 条 |

核过、**没有违反**的明文规定：
- **README「两半都是 QtCore 加 HALCON，禁止 QtGui 与 QtWidgets」**：
  - 链接：`abi/CMakeLists.txt:77` 只链 `Qt6::Core`，`CMakeLists.txt:233` 与 `运行时/CMakeLists.txt:31` 同样；
  - 头文件：用到的 `QPointF`、`QSize`、`QDate`、`QCryptographicHash` 都属于 QtCore。
- **README「PluginHost……绝不卸载」**：`PluginHost.cpp:105` 一加载成功就进常驻表，指纹不符也不 FreeLibrary。
- **README「Frame.h：`pKeepAlive` 必须声明在 `hoImage` 之前」**：
  - `Frame.h` 本身照做；
  - 凑组主帧拷贝（`StationRunner.cpp:666`）、`displayFrameFor`（`DisplayPack.cpp:86`）、`ImageWriteJob`（`ImageWriter.h:31-34`）的成员顺序都对。
- **`ITool.h`「任何改动都必须升 kAbiVersion」**：当前 v5 覆盖了 Frame 末尾追加的 `vecPeers`。
- **`ToolPluginAbi.h` 定长名字数组按 `sizeof` 有界读**：`PluginHost.cpp:125-126` 用了 `qstrnlen`。

---

## 主审自己读过、核过没报的点（免得重复查）

**`FlowEngine.cpp` / `Flow.cpp`**
- 拓扑序：Kahn、同层字典序、成环报环上节点。
- 每次运行新建结果表（`StationRunner.cpp:765`），没有上一轮残留。
- 停用 > 不适用 > 没有可测 > 停止 > 截止 > 条件源没跑成，这几道出口的先后都对。
- 默认支 / 普通边的取活判据，以及停用门的处理（关门、默认支照走），与头文件说明一致。
- 输出节点支配点按「拆门图」计算。
- 首前驱改成「第一个活的前驱」，用于图转发与基准继承。
- J1 / J3 / 落空的「此前没别的 NG」判据。
- 逐个检测区：`TableSwap` RAII 换表、隔离表浅拷贝、截止快路、中止收尾。门（Condition）登记为 Consumer，不会进区，所以门的开关状态不会在逐个之间串。
- `tools.at()` 被 `catch(...)` 接住。

**`abi/`**
- `ParamSet::validate` 先在副本上校验，拒绝时什么都不动。
- `Expr`：
  - 除以 0、非有限结果、下标越界都有防护；
  - `&&` / `||` 短路；
  - 求值器无全局状态，可并发。
- `CheckItem::inRange` 遇 NaN 判不合格。
- `ColorClasses` 退化协方差有守卫。
- `BvProductTable` 键规范化。
- `DlCropMath` 两端颠倒照认、宽高至少 1。

**插件宿主**
- `PluginHost`：SEH 加载、指纹先比结构大小、注册异常回滚已登记的类型。
- `ToolRegistry`：锁外构造算子、缓存同一把锁。
- `unregisterTool` 不清 `m_mapFieldCache`、`clear()` 不清缓存：生产路径没有调用方（只在启动注册失败回滚与用例里），不报。

**`HalconEngine`**
- `init` 用最小算子自检授权。
- 临时内存缓存策略从 HALCON 读回。
- 授权到期日解析：「已过期」与「永久」都返回 −1，头文件已写明调用方要先看 `strExpiry`。授权真过期时 `init` 的自检算子会先抛，所以不会出现「过期却不告警」。
- `optimizeRftAndSave` 换名前先删旧文件、不留 .bak：这是可重新生成的性能缓存，不是配置，不报。

**各分片核过不报的点**
- 运行时：
  - 控制块握手、结果出队先看不摘（写成了才摘、失败放回队头）；
  - 跨线程交接箱按序号认；
  - 单次运行收尾防重入；
  - 优雅停止不阻塞界面；
  - 开机失败进出错态不退出；
  - 汇集器锁序单向；
  - 时间全用 qint64 有符号相减。
- 工位线程：
  - 生命周期锁、请求锁与 `m_mutex` 从不嵌套；
  - 等上膛的条件变量先复查再 `wait(5ms)`，没有丢失唤醒；
  - `stop()` 强杀时只 tryLock 一次。
- 方案配方：
  - `fromJson` 失败的半成品不污染正在跑的方案（都先装进临时对象）；
  - 开放项数值先在 double 上钳位再取整，NaN / Inf 都处理了；
  - setParam 系列只在界面线程调用。
- 标定：
  - 米 / 毫米换算，Scale 传 0.001；
  - 行列与 XY 的口径；
  - 除零与 NaN 守卫；
  - 失败时整体回滚；
  - HALCON 默认构造句柄；
  - CalibTable 用 QSaveFile 原子写（HC13 设计明确不要 .bak）。

---

## 覆盖范围

**主审逐行读完**
- `src/01视觉内核/FlowEngine.h/.cpp`（全 1302 行）
- `src/01视觉内核/Flow.h/.cpp`
- `src/01视觉内核/PluginHost.h/.cpp`
- `src/01视觉内核/ToolRegistry.h/.cpp`
- `src/02引擎/HalconEngine.h/.cpp`、`src/02引擎/README.md`、`src/01视觉内核/README.md`
- `abi/` 下：
  - `ToolPluginAbi.h/.cpp`、`AbiExport.h`、`ITool.h`、`IToolRegistry.h`
  - `ToolContext.h`、`RunContext.h`、`Frame.h`、`FramePick.h`
  - `ResultTable.h/.cpp`、`ParamSet.h/.cpp`、`Expr.h/.cpp`（全 876 行）、`CalcRules.h/.cpp`
  - `ParamSignature.h`、`PathExpand.h`、`DlCropMath.h`、`BaseTransform.h`
  - `CheckItem.h`、`Overlay.h`、`ColorClasses.h`、`BvProductTable.h`
  - `ICommAccess.h`、`IInferenceEngine.h`、`ICalibView.h`、`ToolStatus.h`、`FieldDesc.h`

**分片 1（运行时）逐行读完**：`运行时/` 下全部文件（LineRuntime、LineTypes、LineControlBlock、LineControlLayout、LineResults、LineIoControl、LineVerdict）与其 CMakeLists。

**分片 2（工位线程）逐行读完**
- StationRunner.h/.cpp、Station.h/.cpp、StationFrameSource、FrameClock、FramePoolPlan.cpp、AcqSequence
- ImageWriter、InstanceRun、TriggerStationTool、RuntimeStats.h、RunRecord.h、DisplayPack
- LogThrottle.h、SkipReason.h、ExceptionText、BuiltinTools

**分片 3（方案配方）逐行读完**
- Solution.h/.cpp（全 1451 行）、SolutionInterface、RecipeManager、RecipeDoc、RecipeCatalog
- StorageConfig、PersistPolicy、PersistStatus.h、FileFormat、FlowDiff、FlowGroups、ExposeTypes.h

**分片 4（标定与节点引用）逐行读完**：CalibSolver、CalibTable、CalibQuality、CalibCodedBoard、CalibPointSession、NodeRefCheck、NodeRefs、InstanceRegions（均含 .h/.cpp）。

**为核调用方读过的范围外片段**
- `00工程底座`：`BoundedQueue.h`、`WorkerHost`、`AsyncSink.h`
- `03相机`：`FrameQueue.h`
- `10应用`：
  - `SolutionAssembler.cpp`（139-143、770-881、1070-1076）
  - `main.cpp`（若干段）、`LineSteps.cpp`、`LineControlService.cpp`
  - `AlignWiring.cpp`、`NewSolution.cpp`、`StationRename.cpp`、`SoakVerdict.cpp`
- `07适配层`：`LocalFlowRunner.cpp`（150-175）、`TemplateEval.cpp`
- `09界面`：`RunWindow.cpp`、`DeviceWindow.cpp`（片段）
- `05主从`：`LocalExecutor.cpp`
- `06检测工具`：`ShapeMatchTool.cpp`（重训段）、`ShapeMatchParams.cpp`
- `docs`：
  - ADR 0010 / 0027 / 0028
  - `docs/reference/line-io.md`、`docs/reference/line-control-block.md`
  - `docs/跨线协调-HALCON线程预算.md`
  - Q2d 裁定、HC13 加固设计
- `src/tests`：grep 过 TestStationRunner / TestStationTrigger / TestStationMultiCam / TestLineRuntime / TestLineIoService / TestRecipeConnections / TestHc13AtomicSave / TestCavityAssign / TestNodeRefCheck / TestCalibCodedBoard 的相关段落，没有逐个精读

**没读 / 只扫过**
- `FramePoolPlan.h`。
- `abi/ParamSpec.h`、`abi/ToolText.h`：只扫了结构定义。
- `src/01视觉内核` 的子目录 `体检/`、`取样/`、`对位/`、`模板版本/`、`装配/`：不在本区域范围。
- 分片 3 没读 `Station.cpp` 的 `StationDef::fromJson`（由分片 2 读过）。
- 各分片在模块外的调用方只读到核实所需的片段，「调用方有没有守卫」的结论仅限于所引的那几处。
