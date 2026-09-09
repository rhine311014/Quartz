# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-10 02:07:48
> 触发原因: **T2 算子优化 P1 切片进行中（Task 1–4 已结项，Task 5 斑点实施中）**——阶段性保存，防压缩丢位。U1-d/U1-e 已结项（验收记录 `docs/验收记录-U1d.md`）。

## 1. 当前任务主题

用户 09-09 给出 MVTec 公众号文章要求「读取所有文章对现有算子进行优化」→ 研究后提出 P1/P2/P3 方案，用户「可以」→ **P1 切片执行中**（P2 随后作为第二切片）。
- 规格：`docs/superpowers/specs/2026-09-09-quartz-t2-operator-optimization-p1-design.md`（D1–D9；4/8 邻域不做见 §7）
- 计划：`docs/superpowers/plans/2026-09-09-quartz-t2-operator-optimization-p1.md`（九任务）
- 台账（恢复地图，压缩后以它和 `git log` 为准）：`.superpowers/sdd/2026-09-09-quartz-t2-operator-optimization-p1/progress.md`；各任务简报/报告/评审包同目录。

## 2. 已完成的关键步骤

- [x] Task 1 坐标系口径：`abi/BaseTransform.h`（`transformBasePoint`/`rotationOfBase`，affine_trans_pixel 像素口径）+ 八算子换用 `c7877b2`；配方再标定 `662dde8`（default.json 找圆 measureLength1 20→10，Ruling 4）、`3e7649a`（grid_demo/t1_demo 同款，Ruling 5）；修复轮 `655126b`、`9757999`、`e4a8d37`。评审 Approved。
- [x] Task 2 引擎基准沿首前驱链继承：`31a3818` + 修复轮 `cb0d3b0`（SpyTool baseTx 可参数化）。复审全部 ADDRESSED。
- [x] Task 3 卡尺（mode pairs/pos、interpolation、*_strongest、count/distances、sigma 校验）：`c16e979` + 修复轮 `406eb58`（实测 *_strongest 语义=同极性串内取最强）+ `9757999`。
- [x] Task 4 找圆/拟合直线 sigma/distanceThreshold/randSeed：`be7e9cd` + `6bc76dd`（randSeed=0 提示）。measure_sigma 走位置参数（GenParam 表里没有它）。
- [x] DEVLOG 条目全部由控制端用「只暂存自己的 hunk」方式单独提交（1f35bb0、fd7c28b、a4eef0f、91f8066、9d0f364、0d42963、9aef795）——因对端会话 quartz-a9 在工作树里有未提交的 DEVLOG 条目。
- 闸门（Task 4 后）：零警告、**275 passed / 1 skipped**、无头 `default.json --frames 20 --fps 20` `pass=20`。

## 3. 未完成的工作 (重要!)

- [ ] Task 5 斑点（segMode fixed/auto/dyn/var、polarity、maskSize、dynOffset、varStdDev、varAbsThreshold、openRadius、closeRadius、circularityMin、anisometryMax、rectangularityMin）——实施者 opus 进行中（BASE `6bc76dd`）。
- [ ] Task 6 一维码（elementSizeMax、orientation/Tol、measThresh、stopAfterResultNum、codeTypes、types 输出）
- [ ] Task 7 二维码（stopAfterResultNum、moduleSize/symbolSize、contrastMin、contrastTolerance、deformationTolerance；取值表抄 26.05 文档）
- [ ] Task 8 OCR 字体表加 SEMI/HandWritten
- [ ] Task 9 收尾：`src/06检测工具/README.md` 回填、`docs/验收记录-T2.md`、计划执行后记、HANDOFF/DEVLOG；整切片 opus 终审 + 一波修复；删除 `.superpowers/sdd/...` 工作区。
- [ ] P2 切片（用户已批）：形状匹配 contour_pruning 样本集训练进设置窗口；metrology/measure 对象复用；条码/二维码 train 与 ISO 15415；OCR find_text。P3：Deep OCR、预处理节点、灰度直方图。
- [ ] 推送：本地领先 origin/main（a4308c1）很多提交，**只在用户要求时推送**。

## 4. 关键文件路径

- `src/01视觉内核/abi/BaseTransform.h`：基准系点变换助手（像素口径）；`src/tests/TestBaseTransform.cpp`：两条判据（轮廓变换一致；通用形状模型 180° 质心地面真值）。
- `src/01视觉内核/FlowEngine.cpp`：`mapEffBase` 沿首前驱链继承。
- `src/06检测工具/{03卡尺,04找圆,12拟合直线}/*Params.cpp`：P1 新参数与跨键校验（卡尺 mode/edgeSelect/interpolation；sigma ≤ 0.5×半长）。
- `recipes/default.json`、`grid_demo.json`、`t1_demo.json`：找圆 measureLength1=10（再标定，原因见台账 Ruling 4/5）。

## 5. 下次会话应该做什么 (关键!)

1. 读台账 `progress.md`：找最后一个 `Task N: complete`，从下一个任务继续；若最后一行是某任务的 dispatch/修复轮，用 `git log --oneline -15` 对照实施者是否已提交，再决定是复审还是重派。
2. 每任务流程：`scripts/task-brief` 已为 Task 2–9 生成简报（同目录 `task-N-brief.md`）→ 派实施者（sonnet/opus）→ `scripts/review-package PLAN BASE HEAD` → 派评审 → 修复轮 → 定向复审 → 台账写 complete → DEVLOG 用「只暂存自己 hunk」方式提交（见台账做法：`git show HEAD:DEVLOG.md` 生成补丁 `git apply --cached` 后 `git diff --cached --name-only` 确认只有 DEVLOG 再 commit）。
3. Task 9 前跑整切片终审（opus，范围 `ec2792f..HEAD`）+ 一波修复；验收记录 §6 必须写：形状匹配自身 row/col 与叠加/base 1 px 不一致（对端领地未改）、grid_demo/t1_demo 无自动化覆盖、grid_demo 工位2/4 diameterMin/Max=100/200 恒 NG（既有设定）、4/8 邻域不做。

## 6. 需要用户确认的决策

- 示例配方 `default.json`/`grid_demo.json`/`t1_demo.json` 的找圆 `measureLength1` 20→10 是控制端裁定（Ruling 4/5）的再标定：口径修正后 bike_08/bike_11 直径 383.6/383.1 破 diameterMin=385（旧口径本就只余 0.368 px），改后直径 [395.2, 409.6]、新旧口径均 20/20。若用户不接受，可回退 `662dde8`/`3e7649a`，但无头闸门会回到 pass=17。
- 卡尺 `min/max` 标签「宽度下/上限」→「量测值下/上限」（单边模式下旧文案错），检查项名「宽度」/「边位置」不变。
- 推送时机。

## T1 工具库补齐（另一会话，2026-09-04 22:29 → 2026-09-06 01:07）——已完成

> 与 S2-a/S2-b 在同一 `main` 上并行，零文件重叠（T1 只碰 `src/06检测工具/`、`src/tests/Test{Blob,Gray,FitLine,GeoCalc,BarCode,DataCode,Ocr,ParamSpecInvariants}.cpp`、三个共享 CMakeLists 各自的行、`recipes/t1_demo.json`、README、`docs/验收记录-T1.md`、计划/设计文档）。

### 做了什么
- 七个检测算子 DLL：斑点 `Blob`、浓淡检测 `Gray`、拟合直线 `FitLine`、几何运算 `GeoCalc`、一维码 `BarCode`、二维码 `DataCode`、OCR `Ocr`（经典 OCR，按字体扩展名分派 MLP/CNN；Deep OCR 留 S6）。来源：基恩士 VS 系列 B 站 152 条视频对标，见 `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md` §1。
- 示例方案 `recipes/t1_demo.json`：七算子串在刹车盘回放图上，无头 `--frames 10` → `ok=10 pass=10`，七新节点 `notOk=0`（读码/OCR 节点按演示口径 `countMin=0`，Ruling 31）。
- 新增 `src/tests/TestParamSpecInvariants.cpp`：加载全部 12 个算子，断言每个参数 `varDefault∈[varMin,varMax]`、哨兵默认值边界等于哨兵、Enum 默认值在列表——防 Ruling 18 那类两级 `validate` 钳制错位复发。
- 全量用例 **180/180**（2425 断言）@ `9e1fbc0`，零警告。

### 提交
31 个 `(tools)` 提交：`84b1e88`（spec）… `9e1fbc0`（终审修复波）。完整清单与逐任务评审链见 `docs/验收记录-T1.md`。

### 裁定与延后项（唯一仓库内记录）
- `docs/验收记录-T1.md` §5：40 条控制方裁定（含 6 条自我纠错 14/15/18/23/26/36，原样保留）；§6 延后项 ①–⑭ + 7b 及终审 triage 结果；§8 HALCON C++ 绑定偏差表 9 项（对任何后续 HALCON 工作都有用：`SetXxxParam` 家族不接 Hlong、读 OCR 字体是构造函数、`FindBarCode` 返回 `HRegion`、`MinMaxGray` 是 void+三出参……）。

### 留给下一步（建议单独立项 `refactor(tools)`）
- 抽 `src/06检测工具/00公共/ToolHelpers.h`（header-only、无导出、不是 ABI）：`rotationOf`/`rectOverlay`/`centerOutsideImage`/`placeRoi`/`roiRegion`/`field`/`spec` 目前在 7 份 DLL 里逐字拷贝（终审剥注释比对零漂移——现在是抽取的最佳时机），并把 S1 五个算子收进来。
- 顺手清理 `src/06检测工具/03卡尺/CaliperTool.cpp:34-42` 的恒假四角包围盒分支（Ruling 7b）。
- `GeoCalc.value` 的显示名按 `measure` 动态（intersect 时是「交点个数」）；`maxOverlay` 截断与零长度线各补一条用例。
- UI 层纵深防御：`HalconView::drawOverlays` 对非有限坐标过滤（终审实测 `DispCircle(NaN)` 抛 #3510 会让该帧不上屏；T1 已在几何运算侧守住，UI 侧未动）。
- `PropertyDrawer` 的 `QDoubleSpinBox` 对哨兵默认值的显示钳制（同 Ruling 18 根因的 UI 表现）。

### 流程教训（写进后续任务的派发）
- 两条线共用 main 时，评审包**必须按提交 SHA + 路径限定**构建，不能用区间 diff（会卷入对方提交）；`git add` 只列具体路径。
- 「已核实」类裁定必须附证据行（头文件行号 / 命令输出）——本轮两次自我纠错都源于"声称已验证"却只看了 `head -8`。
- HALCON C++ 签名先读头文件再写：本批抓到 9 处绑定偏差。

---

## SM 形状匹配升级（另一会话，2026-09-07 19:06 → 2026-09-08 22:42）——已结项；用户 20:57「全做」的四件**已全部执行完毕**，只剩「推送」待控制端做

> 保存时间: 2026-09-08 22:42　触发原因: 12 任务 + 整链 opus 终审 + 终审修复波 + 定向复审 Approved + 收尾微轮 C1–C6 + **后续波 W1/W2/W3/W4 全部完成**，里程碑；台账工作区按流程删除，本节是唯一的仓库内摘要（细节在 `docs/验收记录-SM.md`）

- 设计 `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`（终审修复波已勘误 §7.2 键名与 §4.3 maxClutter 显示条件）；计划 `docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`。验收记录 **`docs/验收记录-SM.md`**：§2 任务/提交表、§3 全部裁定（计划期 R1–R10、执行期 20 条 + 修复波 F-1/F-2）、§4 Task 1 钉住的 HALCON 行为、§5 评测结果（汇总表 + 跑间噪声 §5.3.1 + **§5.5 已采用的门槛，W4-1 按同源重推**）、**§6 人工验收 19 条已全部有判定**（W3 实测，依据在 §6.1、环境坑在 §6.2）、§7 遗留（终审 FIX-LATER 清单 + W3 暴露的 **D1–D3**）、§8 HALCON C++ 绑定偏差表。
- 提交（全部在 main，未推送）：T1 `20eb226`+`92a8e44`；T2 `f8351e5`+`b420042`+`1758ab0`；T3 `d4e6d88`+`821844d`+`b2fcbee`；T4 `479844f`+`6516fec`；T5 `59778a8`；T6 `1b1bc25`+`6e1cb2c`；T7 `02ef955`；T8 `25f3b8e`+`7a9fbf1`+`07d9909`；T9 `b121677`；T10 `0044837`；T11 `09cb8b5`+`a79ac86`；T12 `e68fe60`+`5735f81`+`a03cc4e`；终审修复波 `83b39a9`+`2b0eb43`+`95870bc`；docs `387c23b`（卷入了 U1-c 修复波 11 个文件，见事故 E2）/`705ca80`/本次。
- 收尾微轮代码提交 `ca8fd49`（`fix(app)`：评测 `seed_rand` 播种、经典引擎钳制与 polarity 校验、算子 catch 清 `.tmp` 与措辞订正、`maxClutter` tip、`TestEvalRunner` 补用例）+ 本次文档提交。
- 全量用例 **230/230 failed=0**（3331 断言）——**排除 `TestImageSource`**：另一会话正在改那个文件，其当前版本会挂死（`-sf=*TestImageSource*` 3 分钟无输出；他们 19:17:30 启动的 `quartz_tests` 进程 CPU 仅 0.03 s 卡住至今，还占着 `quartz_tool_imagesource.dll` 写句柄，导致 `cmake --build` 反复 `LNK1168`）。与 SM 无关：同一个可执行文件排除该文件后全过。
- `quartz.exe --eval evals/shapematch/halcon_sets.json` **播种后**连跑两次（137 s / 145 s），退出码都是 **2**：两条「通用不劣于经典」未过——printer_chip 通用检出率 44.44% vs 经典 51.11%（45 个正样本，净差 3 个 = 6.67 pp；真实差距，两引擎参数已对等）、metal-parts 通用位置 3σ **0.340** vs **0.063** px（配置只给通用 `maxDeformation=4`，参数不对等所致）。其余持平；crosses 两引擎都 100%。**可复现性**：两次跑的 `summary.md` / `summary.json` / 18 份 CSV **去掉墙钟耗时列后逐字节相同**（耗时列按定义不可能相同）。
- **收尾微轮（C1–C6）已修，见提交 `ca8fd49` 与 `docs/验收记录-SM.md` §3.5**：
  1. ✅ 评测 `set_system('seed_rand')` 播种（裁定 C-1）；§5.3.1 整节重写，跑间噪声归因由「HALCON 内核复算抖动」订正为「`AddNoiseWhite` 用未播种的 HALCON 随机源（drand48）」；§5 全部数字按播种后重跑替换；§5.3 标题与 §7.1 里被撤销的「2–7.6 倍」措辞已改；spec §4.3 的 `strTip` 已落到 `ShapeMatchParams.cpp`。
  2. ✅ **`EditorWindow.cpp` `beginInspect` 读完 `.model.json` 立刻 `close()`——已单独提交 `fae902e`**（控制端用 `git diff -U0` 只摘出这 7 行做成补丁 `git apply --cached` 后提交；另一会话在同一文件里未完成的「图像源浏览…」改动原样留在工作区，未被卷入）。
  3. ✅ 算子 `train()` catch 分支清理三份 `.tmp`；`tmpPathOf`/`commitTmpFile` 的「原子」措辞已订正；三份资产非事务提交显式列为已知限制（§7.1 保留）。
  4. ✅ 经典评测引擎补与通用侧 `validate` 对等的钳制（minScore/greediness/maxOverlap/numMatches）与 polarity 枚举校验；「HALCON 按分数降序返回」措辞已改。
  5. 终审 FIX-LATER（**去掉本波修掉的三条**，其余仍在 §7.1）：T3-3 显式 `.shm` 的 modelFile 永不收敛；clip_region 无 RAII 守卫；`license_cti.dat` 字样；`regionVertexCount` 注释；stem 规则第三份拷贝；EditorWindow.h 经 RegionEditSession.h 把 HalconCpp.h 带进 main.cpp；「完成」触发两次重训；paramDigest 无人读 + maskFile 缺一致性兜底；M8 四条小疵；出错 find 与真未命中不可区分（耗时记 0）；**三份资产非事务提交**；训练失败丢弃已完成用例；clutter 路径与无条件门槛分支无用例覆盖；门槛按用例下放。
- ~~**需要用户决定**：① `gates` 取值…④ 是否再开一波做 §7.1/§7.2 里的后续项~~ —— **用户 20:57 批「全做」，①④ 已按此执行**（裁定见 `docs/验收记录-SM.md` §3.6）：
  - **① `gates` 取值**：取 §5.5 两套提案里**较宽**的那套——逐用例 gates 用（b）表的推出值写进 `cases[].gates`，全局 gates 用（a）那套「各用例最宽」的值兜底；另加 `synthetic.seedRounds: 3`（合成样本 280 → 840）与 `metal-parts` 的 `compareToClassic: false`。**这批数值由控制端按「全做」的授权定值，不是用户逐条点过的，事后改只需动 `evals/shapematch/halcon_sets.json`，不涉及代码。**
  - **④ 后续项**：开了 W1（代码四项）+ W2（W2-0 收 W1 评审的 1I+4M、W2-1 定门槛、W2-2 重跑、W2-3 记录）两波，见下面「后续波」一节。
  - **② P2 人工验收 19 条**：由并行的 W3 会话跑完，结果已由 W4 并入 `docs/验收记录-SM.md` §6/§6.1，9 张截图已入库（`docs/images/sm-accept-01..09-*.png`）。**计数 ✅ 16 / ❌ 1 / 需真人 2**。
  - **③ 是否推送**：**仍未做**——这是「全做」四件里唯一还没执行的，由控制端在复审通过后按用户要求执行。
- **后续波 W1/W2（2026-09-08 21:0x–22:xx）——已完成**：
  - 代码提交 `c4c9641`（门槛下放逐用例 + `compareToClassic` + `seedRounds` + 出错 `find` 耗时剔除，CSV 22 列）、`aead740`（三份资产事务提交）、**`28543ef`**（W2-0：「不劣于经典」抽成 `EvalReport::compareToClassic` 纯函数 + 5 组边界用例；每轮 reseed 改用本用例 `seed`；算子注释与「无法删除 json」文案订正 + `Q_ASSERT`）；配置与文档提交见本次。
  - **全量用例 237 passed / 0 failed（3530 断言，1 skipped），不排除任何文件**（`TestImageSource` 已不再挂死）。
  - **3 轮种子重跑两次**：161.4 s / 157.2 s，**退出码都是 2**，两条未过**逐字相同**：`board: 检出率 46.56% 低于门槛 54.00%`（配置门槛第一次生效，红在「门槛按 1 轮定、跑的是 3 轮」的口径断层上——两条引擎检出率相同，经典基线一样红）、`printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`（真差距，净差 3 个样本，样本量翻 2.8 倍后既没扩大也没抹平）。**未调参凑绿、也未调门槛凑绿。** 可复现性：`summary.json` / `summary.md` / 抽比的 2 份 CSV 去掉墙钟耗时列后逐字节相同。
  - **`metal-parts` 那条 3σ 本波不再报**——不是差距消失（仍 0.182 vs 0.070），是按 Ruling W1-1 用 `compareToClassic: false` 退出比较（`maxDeformation` 经典 API 原理上没有）。
- **后续波 W3（人工验收，2026-09-08 21:20–21:50）——已完成，零提交**：用一次性驱动程序 `.w3accept/`（跑完整目录删除，根 `CMakeLists.txt` 的临时行已 `git checkout --` 回退并重新 configure 复核）起真编辑器，只走公开口子、不合成鼠标事件，把 §6 的 19 条跑了一遍：**✅ 16（1,2,3,4,5,6,7,8,9,11,12,12b,15,16,17,18）· ❌ 1（10）· 需真人 2（13,14）**，另加 T8-1 重入闸 ✅。产出 9 张截图 + **三条产品缺陷 D1/D2/D3**。`src/` 一个文件未改。
- **后续波 W4（收口，2026-09-08 22:40–22:50）——已完成，提交 `de39b8f`**（配置 + 记录 + README + HANDOFF + DEVLOG + 9 张截图，共 14 个文件；**未推送**）：
  - **W4-1 门槛同源重推**：裁定「**门槛必须由它要评判的那一次跑自己推出来**」（§3.7 Ruling W4-1）。公式沿用 §5.5 三条，只把误检率明确成「实测 + 0.01（上限 1）」、三个 max 键统一「向上取 3 位有效数字」（min 门槛向下取）。**用例参数一个字节没改**，只改 `gates`。逐键结果：`detectRateMin` 1 紧 2 松 6 不变、两个 3σ 键 9 紧 1 松、`falsePosRateMax` 9 条由零余量放宽到 0.01/0.122。`board` 的假红随之消失（**消掉的是口径断层，board 的实测一个数没动**）。
  - **W4-2 `printer_chip` 对比度诊断**（在 `.tmp_test/` 的独立配置里跑，主配置未改）：取通用引擎自己估的 `contrastLow=24 / contrastHigh=31 / minContrast=3` 跑三变体——对照 46.40%/44.00%（逐位复现主配置）、`pin_hyst` 37.60%/44.00%、**真正参数对等的 `pin_flat`（低阈=高阈=31）37.60%/33.60%，差距从 3 个样本扩到 5 个**。⇒ **不是自动对比度估计的锅，是真差距**，红线保留、退出码 2 保留、**那组值一个都没写进主配置**。（关键细节：`ClassicEngine::readParams` **不读 `contrastLow`**，所以 `pin_hyst` 不是对等比较。）
  - **W4-3 W3 结果入档**：19 条判定进 §6 表、逐条依据进新增的 §6.1、环境坑进 §6.2、9 张截图入库；**验收项的预期文案原样不改**（裁定 W4-3），D1–D3 记为 §7.1 的 FIX-LATER 并各带一句方案。
  - **最终重跑**（`cmake --build --preset debug --target quartz` 后）：**退出码 2**，`summary.md` 门槛行只剩一条 —— `printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`。18 行的数值列与 W2 两次跑**逐位相同**（第三次独立复现）。
- **仍需用户定的**：① **是否推送 main**（「全做」四件里唯一未执行的）；② `printer_chip` 那 3 个样本的差距**是接受还是继续深挖**——W4-2 已排除对比度估计这一种解释，下一步查 `optimization` / 金字塔层数 / 角度与尺度步长的自动值（§7.2 第 7 条）；③ `crosses` 生产上是否强制配 `timeoutMs`（P95 13.2–13.7 s，两条引擎都是）；④ **D1/D2/D3 三条产品缺陷立不立项**（不立的话 §6-2/§6-10/§6-14 的「文案含 X」三个半条判据永远不可执行）；⑤ `board` 那 46.56% 的绝对值要不要查（W4-1 之后**不再有红灯提醒**，已显式记在 §7.2 第 8 条）。
- **下次会话**：先看 `docs/验收记录-SM.md` §3.7（W4 三条裁定）、§5.5（同源重推的公式、逐键统计与**两条警示**）、§5.4 printer_chip（三变体诊断表）、§6/§6.1（人工验收结果与依据）、§7.1 的 D1–D3 与 §7.2 第 6/7/8 条。W2-0 与 W4 的复审由控制端派发。若再开修复波，按 §7.1/§7.2 逐条派单（评审包按路径限定；提交一律 `git commit -- <路径>`；同一文件里有对方未提交改动时用 `git diff -U0` 摘 hunk + `git apply --cached` 的办法只提交自己的部分）。
