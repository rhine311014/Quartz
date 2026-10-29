# A1-kernel-align 审核报告：对位 / 体检 / 取样 / 模板版本

> 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`，分支 p3-visual-system，提交 d533c496。只读审核。
> 本区域约 3.2 万行。为覆盖完整，我把「协议 + 导入 + 配置」「引擎（除 Align / Check）」「取样 + 模板版本 + 体检」分给三个只读子审核员，其余由我自己审。
> 子审核员报回的每一条，我都回到源码逐行核过（读了触发点、上游守卫与调用方），下面只收核实过的。

## 结论

- **严重 1 条，重要 2 条，次要 3 条。**
- 对位数学库（标定、像素↔平台、UVW 正逆解、求解、迭代判定、输出整数化）逐式推导核对过，**没有发现正确性 bug**。核过的内容：
  - 九点 H 拟合；旋转中心 (R−I)⁻¹ 与求精公式 g = (−d_y, d_x)/(2|sinθ|)；
  - 随动 / 眼在手上的等效走位与换算三式；
  - UVW 两种滑块的正逆解与增根剔除；
  - 退化输入：共线、点数不足、奇异、NaN、零尺度都有显式拒绝；
  - 精度判定 `≤` 含等号；
  - 整数化先在 double 上判 int32 范围再转，没有「先 llround 再判范围」。
- 问题集中在引擎的状态与线程衔接，以及取样的一处越界下标。

---

### 1. 成对同步候补的起点越过全部已启用模板时一次没搜；开着手动选点时被当成「全部选成」，用旧结果回 OK 甚至驱动平台

- **严重度**：严重（设备误动作：闭环里拿旧像点配新轴位算偏差后下发 MMVA）
- **把握**：确定（路径逐行核过；需要特定配置）
- **位置**：
  - `src/01视觉内核/对位/引擎/AlignEngineSnap.cpp:540-561`：同步循环
  - `src/01视觉内核/对位/引擎/AlignEngineSnap.cpp:673-680`：手动选点
  - `src/01视觉内核/对位/引擎/AlignEngineCheck.cpp:604-611, 683-686`：manualPickFailed
  - `src/01视觉内核/对位/引擎/AlignEngineSnap.cpp:613-628`：轴位槽在搜索之前已写
- **触发**：
  - **前提**：品种该侧开了候补与成对同步，启用表只开到模板 0..2。PLC 发 FOBC / FTGC / FGTW / FGTP，或闭环 FAAC / FXYA，起始候补 P2 = 4 或 5（解码后起点 3 / 4）。用「上次成功模板号」（P2 = 10）时，若上次成功的是 3、之后把候补 3 关了，也会触发。
  - **搜索被整段跳过**：同步循环 `if (j > 0 && !ts.arrCandidateValid[j]) continue;` 把每个 j 都跳过，`searchOnce` 一次没调，结果是：
    - `bSearched = false`、`results` 为空；
    - `bSnapOk = true`、`bSearchOk = false`；
    - 重试同样什么也不做。
  - **开着手动选点**（`bManualAfObj/TarSearchFail`；SnapSpec 的 `bManualPick` 缺省为真，见 `AlignEngine.h:171`）：
    - `manualPickFailed` 只遍历 `pOut->results`，空表时 `bAllPicked` 保持真并返回真，于是 `out.bSearchOk = true`；
    - snapCommand 照常 `setSideSucceed(true)`，回 OK（`AlignEngineSnap.cpp:820-833`），而结果槽里是上一次的像点；
    - 闭环里 `captureAndSearch` 第④步已把本轮新轴位写进 `m_vecObjectAxisAlign[p]`（:622），于是旧对象像点配上新轴位，`runAlignment` 算出偏差后下发 MMVA；
    - FGTW 会把槽里的旧目标平台坐标写进 T 区。
  - **没开手动选点**：只回失败，但全程没记任何错误码。`m_eLastError` 在指令开头被清为 Ok（`AlignEngine.cpp:477`），现场看不出原因。
- **依据**：
  ```cpp
  for (int j = nStart; j < kPosCandidateSlots; ++j) {
      if (j > 0 && !ts.arrCandidateValid[static_cast<std::size_t>(j)]) { continue; }
      ... searchOnce(...) ...
  }
  return true;   // 一个模板都没启用时 bSearched 为假、bSearchOk 为假
  ```
  ```cpp
  bool bAllPicked = true;
  for (qsizetype i = 0; i < pOut->results.size(); ++i) { ... }   // results 为空：一次不进
  ...
  return bAllPicked;   // 真
  ```
  - 起点只由 `bvDecodeCandidateStart` 钳到 [0, 5)，`resolveStart` 也只钳范围，都不核对启用表。上游没有守卫。
  - 唯一显式查 `out.results.isEmpty()` 的调用方是 FGAP / FGTC 的 `imageCenterSnap`（P2b.cpp:444）。其余调用方（snapCommand、snapObjectsInternal、FGTW / FGTP）都没查。
  - 用例：`TestAlignEngineCore.cpp:603`「成对同步」的起点 j = 0 恒参与，覆盖不到这条路径。
- **建议修法**：
  - `searchWithRule` 在同步分支结束时若 `!pOut->bSearched`，记码（2032 / 5000，点名起点与启用表），并让 captureAndSearch 不进手动选点；
  - 同时让 `manualPickFailed` 在 results 为空时返回假。

### 2. 找圆 / 拟合直线一键调优：指定了极性而某个量测框里只有反极性的边时，读 `vec[-1]` 越界

- **严重度**：重要（Debug 断言崩溃；Release 读到越界内存，阈值随机偏）
- **把握**：确定
- **位置**：
  - `src/01视觉内核/取样/TouchSample.cpp:480-491`：sampleBoxes
  - `src/01视觉内核/取样/TouchSample.cpp:981-984`：调用处传 `nForce ≠ 0`
- **触发**：
  - **条件**：FindCircle / FitLine 的 transition 设为 positive 或 negative 后，做一键调优（编辑器调优，或向导第 4 步批量调优）。某个量测框用 measure_pos 量到了边，但全是反极性的。例如极性设反、或细条另一侧的边。
  - **越界**：该框 `nBest` 停在 −1。噪声循环里 `i != nBest` 恒为真，于是求值 `vec[static_cast<std::size_t>(-1)]`，即 `vec[SIZE_MAX]`。
  - **Debug 版**：MSVC 报 "vector subscript out of range" 断言后终止。
  - **Release 版**：读首元素之前的内存（未定义行为），可能把整框候选都算进或算出噪声。噪声 90 分位因此不可复现地偏移，阈值偏高或误报「边太弱」。
  - **本该走的出口**：:984「框里没有「%1」的边（极性不改）」就是为这种情况写的，Debug 下走不到。
- **依据**：
  ```cpp
  int nBest = -1;
  for (...) { if (nForceSign != 0 && (dA > 0.0 ? 1 : -1) != nForceSign) continue; ... nBest = i; }
  s.vecStrong.push_back(nBest >= 0 ? vec[nBest].dAmp : 0.0);      // 这里守了
  for (int i = 0; i < (int)vec.size(); ++i) {
      if (i != nBest && std::fabs(vec[i].dAmp) < kNoiseFrac * std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) {  // 这里没守
  ```
  - `nForce == 0` 时只要 vec 非空，nBest 必 ≥ 0，所以只有指定极性才触发。
  - 卡尺的 tuneCaliper 在 nBest < 0 时提前返回（:871-874），没有这个问题。
  - 用例：TestTouchSample 的 Q5R-A3 拟合直线一例，框内正负边都有；Q5-T3 的 transition 都是 all。没有「metrology + 指定极性 + 框里只有反号边」的用例。
- **建议修法**：
  - `nBest < 0` 时跳过噪声循环直接 `continue`；
  - 补一条用例：亮盘配 transition = negative，期望 bOk 为假，原因里含极性。

### 3. 引擎 tick 在读指令块（会清 B+0）之后才置 `m_bInCommand`，重装前的「等在途指令回完」会漏掉这条，PLC 收不到回复

- **严重度**：重要（偶发；PLC 只能干等自己的超时，正是 holdCommands / waitIdle 要防的情形）
- **把握**：确定（时序窗口存在；命中概率取决于重装时 PLC 恰好发令）
- **位置**：
  - `src/01视觉内核/对位/引擎/AlignEngine.cpp:428-463`：tick
  - `src/01视觉内核/对位/引擎/AlignEngine.cpp:598-611`：replyAllowed
  - 并发方 `src/10应用/AlignAssembler.cpp:890-920`：beforeTeardown
- **触发**：
  1. 引擎线程已过 `if (m_bHoldCommands.load())`（:428），正在 `m_pLink->pollCommand()`。这一步读指令块，读到触发后写 B+0 = 0，每笔最长约 1 s。
  2. 同时主线程执行 beforeTeardown（编辑器停手 1.5 s 自动重装、或重装方案）：
     - `holdCommands(true)`；
     - `m_port.close()`；
     - 循环看 `inCommand()`，此时为假，判定「都闲了」并 break；
     - `stopEngines(false)` 置停止标志。
  3. pollCommand 返回 Command，引擎这时才 `m_bInCommand.store(true)` 并执行。`replyAllowed()` 看到停止标志，按「停机中不回复」处理。
  4. 结果：PLC 的触发已被清掉，却收不到任何回复。
- **依据**：
  ```cpp
  if (m_bHoldCommands.load()) { return m_opts.nPollIdleMs; }
  const BvPollStatus ePoll = m_pLink->pollCommand(&cmd, &repPoll);   // 读 + 清 B+0
  switch (ePoll) { ... case BvPollStatus::Command: m_bInCommand.store(true); ...
  ```
  - `waitIdle` 与 AlignAssembler 的共同截止循环都只看 `m_bInCommand`；
  - 内部指令那条路（:396）同样是出队之后才置位，但内部指令本来就不回 PLC，不受影响；
  - 没找到覆盖这个窗口的用例。
- **建议修法**：
  - 在 pollCommand 之前就置 `m_bInCommand = true`（或另设「轮询中」原子量，让 inCommand / waitIdle 一起看）；
  - 轮询结果不是 Command 时立即清掉；
  - hold 判断与置位之间的先后关系要写清。

### 4. 大小品种模式下，ChdJob 映射缺一条会让整份 BV 导入被拒，报错误导；缺的是中间一条时 LastChdIndex 静默错位

- **严重度**：次要
- **把握**：确定
- **位置**：
  - `src/01视觉内核/对位/导入/BvImportJobs.cpp:787-808`：跳过缺失的 ChdJob，nLastChild 按原序号存
  - `src/01视觉内核/对位/配置/AlignProduct.cpp:708-709`：readFamily 把 lastChild 限在 [0, size−1]
- **触发**：`EnableProductFaChd = 1`。某个 FaJob 的 `ChdJobNum = 3`、`LastChdIndex = 2`，但 `ChdJob3` 缺失。
  - **整份导入被拒**：导入按假缺省跳过这一条，只记一笔报告，`vecChildren` 只剩 2 项，nLastChild 却仍是 2。回读自检时 `readFamily` 判越界，整份导入被拒，报「品种表自检失败（BV 配置值越界）」，而不是本意的「告警后继续」。
  - **静默错位**：缺的是中间一条（如缺 ChdJob2、LastChdIndex = 1）时不报错，但 nLastChild 静默指向下一个小品种。
- **依据**：
  - `continue` 跳过时不调整 `f.nLastChild = nLast`。
  - 目前引擎不读 nLastChild，运行期无影响。
  - 用例 `TestBvConfigImporter.cpp:524-542` 只测了单层模式删 ChdJob1，单层模式不写 families。
- **建议修法**：跳过映射时同步修正 LastChdIndex：
  - 指向被跳过的那一条或越界时，钳到有效范围并告警；
  - 指向后面的条目时，序号按跳过数前移。

### 5. 品种表写后重算指纹若读不到文件，指纹被置空，本实例之后所有写都被拒，直到重新 load

- **严重度**：次要
- **把握**：可能（需要写完的瞬间文件被独占，例如杀毒软件短暂持有）
- **位置**：
  - `src/01视觉内核/对位/配置/AlignDataStore.cpp:322`：写后更新指纹
  - `src/01视觉内核/对位/配置/AlignDataStore.cpp:212`：checkWritable 比对指纹
  - `src/01视觉内核/对位/配置/AlignDataFile.cpp:205-209`：打不开时返回空
- **触发**：
  - `writeProducts` 已原子提交，紧接着 `alignFileFingerprint` 打开失败，`m_baProductsPrint` 被置为空 QByteArray。
  - 之后盘上指纹都不为空，和空值比不上，于以下写操作全部报「在本程序之外被改过…请先重新加载」：
    - FOFS 改补偿；
    - FSPC 切品种；
    - 尺寸复核落盘；
    - 拍照后存 SearchData。
  - 实际上盘上与内存都是本实例刚写的那份。
- **依据**：
  - 写入本身有 3 次重试（AlignDataFile.cpp:121-128）；
  - 重算指纹这一步无重试，也不看返回值；
  - 没有覆盖这条路径的用例。
- **建议修法**：指纹取不到时重试几次；仍失败就保留旧指纹并告警，不要把指纹置空。也可以改为用刚写入的字节加提交后的 mtime 直接算指纹。

### 6. 版本清单文件名经 safeSegment 净化后会撞名，读清单时不核对 `entry` 键

- **严重度**：次要
- **把握**：可能
- **位置**：
  - `src/01视觉内核/模板版本/TemplateVersions.cpp:141-145`：manifestPath
  - `src/01视觉内核/模板版本/TemplateVersions.cpp:155-179`：loadUnlocked 只读 versions / lastBacktest
  - `src/01视觉内核/模板版本/TemplateVersions.cpp:185`：save 每次覆写 entry
- **触发**：safeSegment 与 `TemplateEntry::fileKey` 都把空白和 `\/:*?"<>|` 换成 `_`，而 Windows 文件名不分大小写。以下组合会落到同一份清单：
  - 同一工位的「形状匹配 2」与「形状匹配_2」两个模板节点；
  - 「工位 1」与「工位_1」两个工位。

  撞名后：
  - 两个节点的版本号交错，列表里出现另一节点的版本；
  - 撤回时可能把另一节点那一版的建模参数（refImage / modelRoi）写进本节点。
- **依据**：清单写了 `"entry"`，load 却从不比对。节点改名只拦空名（FlowCanvasModel.cpp:321）。
- **建议修法**：load / append 时带上期望的 entry 键，与 root.entry 不一致就报错并拒绝追加；或者在文件名后附加原名的短哈希。

---

## 违反模块规定

**未发现。** 依据如下：

- `src/01视觉内核/README.md` 规定「两半都是 QtCore 加 HALCON，**禁止 QtGui 与 QtWidgets**」。我在 `src/01视觉内核` 下 grep 了：
  - QtGui / QtWidgets 头文件；
  - QImage / QColor / QPolygonF / QTransform / QPainterPath 等类名；
  - `对位/CMakeLists.txt` 里的 Gui / Widgets 链接。

  只命中 `abi/Frame.h:13` 的一句注释，不是代码依赖。
- 对照的 ADR：
  - ADR 0014（EWMA 增量写法）：核对的是 `装配/AsmEwma.cpp`，见下节；
  - ADR 0015（平台坐标原点 = 此刻旋转中心、只随 XY 平移）：`shiftedBench` 的 B′ = B − s⊙(a − Q) 与之一致；
  - ADR 0011 / 0017 / 0020（随动三式、读回拟合、等效走位）：实现与 ADR 一致。

## 补充说明：EWMA 与本区域的边界

本区域（对位 / 体检 / 取样 / 模板版本）**没有** EWMA 偏置代码，EWMA 在 `src/01视觉内核/装配/AsmEwma.cpp`，属装配区（A3）。因为指令点名了它，我只读了该文件 156 行：

- 更新式是 `B_k = clamp(B_{k−1} + clamp(λ·E_k, 单次限幅), 总量限幅)`，与 ADR 0014 一致；
- λ ∈ (0, 1]；合理范围外不进；非有限数不进。

「复检残差剔 B」的调用侧（AsmStepCore / AsmToolsSteps）不在本区域，**没有核**。

## 覆盖范围

### 我本人全读（逐式推导）

- `对位/数学/`：
  - AlignTypes.h
  - AlignCalib.cpp：九点、读回九点、随动等效走位、旋转中心、求精、槽拷贝、评价与诊断
  - AlignHomography.cpp
  - AlignPixelToPlatform.cpp
  - AlignRigid.cpp
  - AlignIterate.cpp
  - AlignStage.h / .cpp：UVW 两种滑块正逆解、θXY、机械手
  - AlignAngle.cpp
  - AlignSolve.cpp
  - AlignOutput.cpp
  - BvNumeric.cpp
  - AlignSizeCheck.cpp
  - AlignAffineRect.cpp
  - AlignCustomPoint.cpp
- `对位/引擎/`：
  - AlignEngineAlign.cpp（全文）
  - AlignEngineCheck.cpp（全文）
  - AlignEngine.cpp 的 tick / waitIdle / replyAllowed 段（核实第 3 条）
  - AlignEngineSnap.cpp 的 searchOnce / searchWithRule / captureAndSearch / snapCommand 段（核实第 1 条）
- `体检/PrecisionMath.cpp`（全文）
- 范围外，只为核实读过：
  - `装配/AsmEwma.cpp`
  - `src/10应用/AlignAssembler.cpp:875-928`
- 文档：
  - `src/01视觉内核/README.md`
  - ADR 0011 / 0012 / 0013 / 0014 / 0015 / 0017 / 0020

### 我本人部分读

- `对位/数学/AlignOffset.cpp`、`AlignVirtual.cpp`：只按 grep 看了角度、除法与下标处，没有逐行推导补偿坐标系各分支。

### 子审核员读（结论由我抽核；第 1–6 条均回源码核过）

- **协议 / 导入 / 配置**：
  - 全读：
    - BvLink、BvParamDecode、BvRegisterMap.cpp、BvCommandTable.cpp、IBvWordIo.h
    - 导入目录全部 .cpp 与 BvXmlTree
    - AlignJsonUtil.cpp、AlignDataFile、AlignDataStore
  - 部分读：AlignConfig.cpp、AlignProduct.cpp、AlignCalibRecord.cpp、AlignSearchData.cpp
  - 其结论：
    - 整数化与字拆拼正确，int16 单字模式越界会拒；
    - BvLink 单线程，不用 QObject 也不用捕获 this 的 lambda；
    - 落盘用 QSaveFile 加重试，没有 .bak，这是 AlignDataFile.h 写明的设计，docs 也不要求；
    - XML 有 64 MB / 64 层上限。
- **引擎（除 Align / Check）**：
  - 全读：AlignEngine.h / .cpp、AlignEngineTypes、AlignEngineManage、AlignEngineCalib、AlignEngineSnap、AlignEngineVirtual、AlignEngineP2、AlignEngineP2b、IPositionPort.h、IManualPickPort.h
  - 其结论：
    - 运行状态只在引擎线程读写；
    - 所有等待都分片看停止标志；
    - FCLB 中途失败不回基准位，与 BV 一致，规格也无要求；
    - 跨 PC 块下标不越界。
- **取样 / 模板版本 / 体检**：
  - 全读：
    - 取样：全部文件
    - 模板版本：TemplateVersions.h / .cpp
    - 体检：PrecisionMath、PrecisionCheck、GoldenSample
    - 插件 ParamSpec：CaliperParams、FindCircleParams、FitLineParams
  - 部分读：Blob / OCR / 码类的 Params
  - 其结论：
    - 写参的键名、类型、范围、枚举与插件 ParamSpec 一致；
    - 斑点 blockOffset 可能写 0，插件下限是 1，但 validate 会钳到 1，不出错；
    - 跨键约束都有预检；
    - sigma3 取 n − 1，样本不足 2 个返回 NaN，judge 判超差；
    - 金样与阈值文件都用 QSaveFile。

### 没读

- `对位/数学/AlignSpecialOffset.cpp`
- `对位/数学/` 除 AlignTypes.h、AlignStage.h 外的各 .h（接口说明）
- `对位/配置/` 各 .h，以及 AlignProduct.cpp / AlignCalibRecord.cpp 中检查组、尺寸、八字、分区等段的读写对称性
- `对位/协议/BvCommandTable.h`、`导入/BvImportReport.h`
- 体检的 PrecisionCheckJob（在 10应用）只读了 190–289 行
- 位置端口与手动选点端口的实现（10应用）
- 随动相机的「复检残差剔 B」调用侧（装配区）
