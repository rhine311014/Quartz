# S1-a 验收记录：内核与算子——五个算子 DLL、文件夹回放、记录持帧与显示包、缺省方案端到端

> 记录时间：2026-09-04 00:09
> 对应计划：docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md
> 设计：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md
> 自动化基线：scripts/run_tests.ps1 → RESULT total=114 passed=114 failed=0；干净重编零警告
> 提交：T1 6bb6bbf、T2 8992ef1、T3 bbab3df、T4 b4674ce、T5 4c9243e、T6 8c993e5、T7 6cf4820、T8 cec736a、T9 586ad86 + 269143e

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | abi 助手：CheckItem/OverlayItem 往返、${ENV} 展开与相对 recipes 路径；kAbiVersion 仍为 2 | 通过 | TestResultTable、TestAbi |
| 2 | 节拍预算 budgetMs → Timeout；非 Ok 节点日志节流与恢复 | 通过 | TestStationRunner、TestFlowEngine |
| 3 | SimCamera 文件夹回放：自然序、件号、尺寸不符跳过、循环/停流、软触发逐张 | 通过 | TestSimCamera |
| 4 | 记录持帧与显示包：pFrame、节点状态、检查项、叠加、工位结果；pass 统计 | 通过 | TestStationRunner、TestHeadless |
| 5 | 桥传整条记录；节流器每工位留最新一条、旧帧释放；工位行判定口径 | 通过 | TestSignalBridge、TestDisplayThrottle |
| 6 | 图像源、判定（四槽规则、缺字段不通过） | 通过 | TestImageSource、TestJudge |
| 7 | 形状匹配：训练、位姿与 base、.shm 持久化、无模型 ConfigError | 通过 | TestShapeMatch |
| 8 | 卡尺与找圆：宽度/直径、限值、随基准系、量不到 NaN | 通过 | TestCaliper、TestFindCircle |
| 9 | 缺省方案 brake_disk 五算子链无头 20 条全通过 | 通过 | TestHeadless（HALCONEXAMPLES 存在时）；实测：11 张 `brake_disk_bike_*`（640×512；同目录另有 9 张 `brake_disk_part_*` 1280×1024 属另一零件，回放时按图幅跳过），循环产出 20 条记录全部通过 |
| 10 | 只重编卡尺 DLL 后重启即生效（spec §14 验收句） | 部分 | 人工：改 CaliperParams 一个缺省值，`cmake --build --preset debug --target quartz_tool_caliper`，重启 quartz.exe 看属性表/无头输出变化 |
| 11 | 运行画面显示帧/叠加/检查项、属性表、ROI 编辑器 | 不适用 | S1-b |

## 遗留 Minor（本切片评审记录）

- Task 3: ①`<QFileInfo>` 未用 ②HALCON ReadImage/WriteImage 路径用 toStdString() UTF-8，非 ASCII 现场路径需核对 HALCON filename_encoding（既有惯例，S1-b/S2 在 HalconEngine::init 里 set_system('filename_encoding','utf8') 并加用例）③StartIndex 在 open 前只拒负数，open 时再钳 ④Folder 特征无直接用例 ⑤报告「唯一改动」措辞低估注释改动
- Task 5: ①refreshRow 尾注「节流留给 S1」已过时 ②m_strStatusBase 注释顺手改 onFlushed（有益）③onFlushed 对不在方案里的工位名也计入总数（与旧 onRecord 同，不崩）
- Task 7: train() 建目录只认正斜杠，Windows 反斜杠绝对路径不会自动建目录（失败路径优雅，报错清楚）
- Task 8: ①卡尺 rotationOf/rect 几何只在单位阵与平移下测过（旋转基准系无用例，代数上四角永远垂直、符号与 T7 约定一致）②找圆图幅变化分支未独立触发③Ruling 9 那条已定，找圆无同类问题（每轮无条件写 NaN）

## 控制端裁定（执行期）

- Ruling 10: 事实澄清——SimCamera 的图幅守卫本就是为混杂目录设计的；但设计文档 §1 决策 1 与 §7.2 人工验收 2 里「20 张 brake_disk」的措辞失实，已随收尾把 spec 与验收记录改成「11 张 `brake_disk_bike_*`，循环产出 20 条记录全部通过，另 9 张 part_* 因图幅不同跳过」

## 无头实测数据（269143e）

```
station 工位1 runs=20 ok=20 pass=20 notOk=0 aborted=0 timeouts=0 avgUs≈5855
node 工位1/判定 avgUs=115 notOk=0
node 工位1/卡尺 avgUs=150 notOk=0
node 工位1/图像源 avgUs=75 notOk=0
node 工位1/形状匹配 avgUs=3507 notOk=0
node 工位1/找圆 avgUs=1941 notOk=0
```

## 待 S1-b

- HalconView（HWindow 承载、叠加图元、ROI drawing object）、RailBar、PropertyDrawer、CheckItemPanel、训练按钮链路、关窗自动存
- 人工验收 1–4（设计 §7.2）
