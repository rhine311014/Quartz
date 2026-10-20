# Q16a 多目标与测量：实施计划（2026-10-21）

> 设计 `docs/superpowers/specs/2026-10-21-quartz-q16a-multi-target-design.md`，取舍 `2026-10-21-quartz-q16a-rulings.md`。竖切四段，每段独立可验证，连续做完（不逐段停）。

## P1 斑点逐斑列表与排序（`src/06检测工具/10斑点/`）

1. `BlobParams`：`sortBy`（specs / fromSet / toJson / fromJson 三处 + 往返用例）。
2. `BlobTool`：每轮开头 rows / cols / areas 写空列表；算完按 sortBy 排、截 5000；outputFields 加三个 `blob` 轴列表。
3. `TestBlob` 补用例；README 表与 `src/06检测工具/README.md` 输出说明。

## P2 卡尺行间距（`src/06检测工具/03卡尺/`）

1. `CaliperParams`：`pairSelect` 加 `all`；`pitchLow / pitchHigh`。
2. `CaliperTool`：`all` 走 HALCON `all`、value 取均值；≥ 2 对时算 gaps（InterDistance）/ pitches（中点距）/ 统计；两条检查项追加。
3. `TestCaliper` 补用例（合成一排等距条）。

## P3 点集拟合（新工具 FitPoints，`new_tool.ps1 -Name FitPoints -Display 点集拟合 -Category Measure -PerInstance Eligible`）

1. 脚手架 + 六处登记；README 表、`NodeRefs.cpp`（pointsFrom = BareName）、i18n。
2. `FitPointsParams` / `FitPointsTool`：读列表、排序、拟合圆 / 线、残差、判定、叠加。
3. `TestFitPoints`：纯合成点（经结果表喂 rows / cols）+ 接斑点的端到端。

## P4 数据历史（新工具 DataHistory，`-Name DataHistory -Display 数据历史 -Category Judge -PerInstance Consumer`）

1. 脚手架 + 六处登记；NodeRefs（valueFrom = FieldRef）、i18n。
2. `DataHistoryParams` / `DataHistoryTool`：环形缓冲、统计、良率、重置计数器、判定。
3. `TestDataHistory`。

## 收尾

两份整分支评审 → 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康）→ DEVLOG / HANDOFF → 本地提交。

## 实际差异

- P2：节距两条检查项改成「设了节距范围才追加」（原计划无条件追加）——不然所有老配方的卡尺检查清单多两行（取舍 A-c 随之改写）。
- P3：输出名改成与找圆 / 拟合直线一致（`rms` 代替「平均残差」、`phi` 用度、加 `diameter / length`），不出起止角；参数拆成 `circleMethod / lineMethod` 两个枚举（按形状显示）。
  端到端用例的容差放到 0.5 px：`gen_circle` 画的离散孔让斑点中心整体偏约 0.25 px（像素量化），拟合精度由合成点用例（< 0.05 px）钉住。
- P4：「清空」做成整数计数参数 `resetRequest`（改成别的数清空一次），不用 Button——通用 Button 键界面不认（只认形状匹配那几个），计数参数还能开放给 PLC。
- 脚手架两次各一遍（FitPoints Eligible、DataHistory Consumer），六处登记由脚本写；NodeRefs、README、i18n（工具显示串 68 条、报错与目录 15 条）手补。
- 评审修正（A：重要 5 / 次要 9；B：严重 1 / 重要 9 / 次要 10）：判定键全部改成「来源字段 + Min / Max」（`pitchMinMin / pitchMaxMax`、`rmsMax`、`stddevMax`）并补改限断言；
  点集拟合 rms 改成找圆口径、判直径、缺省 2 点、退化 = 业务 NG、读逐个检测的源不入区；数据历史清空只增才清、不截缓冲、同帧去重、最新在前封顶 5000；斑点分带改单链；
  卡尺用例改成不等宽 + 旋转框；必填登记。评审 B-I3 提议删掉「圆绕质心排序」，实测不排几何·Tukey 报 HALCON #3263，保留并写进 A-h（用例钉住）。
- 变异 45 处：43 红、1 超时（照出）、1 存活（rms 不去均值）→ 补「代数拟合、半径交替」用例后变红（取舍 §1）。
