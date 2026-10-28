# A1 工具库「AI」类 + 深度 OCR——小设计（2026-10-27）

上游：计划 `docs/superpowers/plans/2026-10-23-p2-zero-commission-plan.md` §2 A1（D-m 的推理部分）；P7 推理设计 `2026-09-30-quartz-p7-dl-inference-design.md`（P7-h 写明深度 OCR 推迟到这里）；
原型 `docs/prototypes/从零调试主线/index.html`（四个工具归「AI」、「AI 工具自带判定（阈值在工具里）」）。用户 10-25 18:42「后面的开发计划直接一口气全部完成我只做终审」——裁定自己定、写在这里留给终审。
摸底在会话 scratchpad `a1-survey.md`（Explore 子代理 10-27）。

## 0. 现状（先核的结论）

- 工具箱左栏按 `ToolCatalog` 分组（枚举 `ToolCategory`，新值只能追加在末尾；树上一级项按目录表里首次出现的顺序）。
  44 / 45 / 46（DlClassify / DlAnomaly / DlSegment）在「测量」、16 OCR 在「读码识别」；插件自己的 `ITool::category()` 是另一份中文串（生产代码不读，只进 tools_en.ts）。
- 装配卡槽的工具下拉只收 测量 / 读码识别 / 匹配；卡槽缺省模式按「读码识别 → 影响回复，其余只记录」。
- OCR：传统字体（.omc / .occ），手动 / 自动分割，判定档 字符数 / 置信度（最小值）/ 比对文本 / 正则（整串锚定）/ 字模比对；
  `text` = 各行直接串接（字符之间没有空格）、`lines` = 逐行；头注早就预留「加一个 engine 参数即可平滑升级」。
- HALCON 26.05 自带深度 OCR：`pretrained_deep_ocr_detection(_compact).hdl` + `pretrained_deep_ocr_recognition(_compact).hdl`，
  `create_deep_ocr` / `apply_deep_ocr`（`HDlModelOcr`），`detection_model` / `recognition_model` 取 'default' / 'compact'；结果 `words`（word / char_candidates / row / col / phi / length1 / length2 / line_index）；输入 byte、1 / 3 通道；方向 'auto'。
- 判定工具对 44 / 45 / 46 没有特殊分支：它们自己写的 `ok` 照样参与汇总（已一致）；但上下限总表把它们的 置信度 / 异常分数 / 各类面积 列成可改的上下限。

## 1. 切三块

| 块 | 内容 | 先红 |
|---|---|---|
| **a1a「AI」类** | `ToolCategory::Ai` 追加在末尾（名「AI」、颜色沿用测量色）；DlClassify / DlAnomaly / DlSegment / Ocr 归进去，三个 DL 显示名改「AI 分类 / AI 缺陷检测 / AI 缺陷分割」（OCR 照叫 OCR），插件 `category()` 串改「AI」；装配卡槽下拉收 AI 类、OCR 缺省照旧「影响回复」 | 目录里四个都在 AI 类、其余不变；卡槽下拉有它们；OCR 卡槽缺省仍影响回复 |
| **a1b 深度 OCR** | `OcrTool` 加 `engine`（classic 缺省 / deep）、`deepModel`（模型档）、`device`（自动 / CPU / GPU）；深度：按基准摆正裁出识别区域 → apply_deep_ocr → 结果填进同名字段 → 原来的判定（字符数 / 置信度 / 比对 / 正则） | 旧方案没有 engine 键 = 传统；HALCON 例图 chip_01 读出两行「D4053G / 9738EM」（CPU）；正则不合格判 NG；竖排「GERMANY」也读得出 |
| **a1c 自带判定** | 上下限总表里 AI 类节点不列它们的阈值行，改成一行「自带判定（阈值在工具里）」（不可改） | 建表纯函数：AI 节点一行说明、没有置信度 / 分数 / 面积的限值行；别的节点照旧 |

## 2. 裁定

- **A1-1 枚举追加、不重排**：`Ai` 追加在 `ToolCategory` 末尾（存过数值的地方不错位）；树上位置按目录表首次出现——OCR 那一行在读码之后，「AI」组就出现在「读码识别」与「判定」之间。
  颜色沿用测量色（同「匹配」沿用定位色的理由：不为一个类别加主题令牌）。
- **A1-2 改名只改显示**：typeName 不动（旧方案照读）；已建节点的名字是数据，不改；新建节点缺省名用新显示名。
- **A1-3 卡槽**：卡槽工具下拉加 AI 类；缺省模式规则改成「读码识别 + OCR → 影响回复」（OCR 搬家后行为不变；DL 三个照旧只记录）。
- **A1-4 深度 OCR 的参数**：`engine` classic / deep（缺省 classic，旧方案逐字不变）；`deepModel` compact / default（缺省见实做记录：按 chip_01 实测选）；`device` 同 DL 三个工具。
  传统专用的（字体、分割方式、极性、阈值、字宽高、闭运算、拒识、字模比对）在 deep 下藏起来（`strDependKey = engine`）；判定档（字符数、置信度下限、比对文本、正则）两种引擎共用。
  deep 下开着「字模比对」= 配置错（不悄悄不比：它是一条判定）。
- **A1-5 结果口径同传统**：`text` = 各行串接、词与词之间**不加空格**（传统的字符串里也没有空格，正则 / 比对文本两种引擎一个写法）；`lines` = 逐行（同一行的词直接拼）；
  `charCount` = 字数；`confidence` = 各字首选置信度的**最小值**（同传统：一个字识错就该拉低整体）；`rejectCount` = 0（深度 OCR 没有拒识类）；`lineCount` = 行数（line_index 去重）。
- **A1-6 输入**：识别区域跟基准摆正裁出来（同 P7 的 DlCrop）再识别——与传统「区域跟基准转」同一个意思；非 byte 图拉到 0–255（同 A2）；2 通道取第 1 通道。
  方向交给模型（'auto'）。单帧上限 `timeoutMs` 套 apply_deep_ocr（超时同 find_text 超时：读数「没量到」、字符数项写明原因）；推理前看停止 / 截止。
- **A1-7 模型**：每个节点实例一个 `HDlModelOcr`，键 = 模型档 + 设备，首次运行时建、不变不重建；自动遇到用不了的 GPU 退回 CPU（同 A2）。不进交付包体系（HALCON 装机自带，不用训练）。
- **A1-8 自带判定**：只改上下限总表（判定工具汇总本来就一致）；节点设置窗口的判定页 P2-h 退役，不改；生产态检查项双击改限照旧能改（那是就地调阈值的快路，删了反而退化）。

## 3. 实做记录

### a1a「AI」类
- `ToolCategory::Ai` 追加在末尾；`categoryName` →「AI」（译文表原有）、`categoryColor` → 测量色；Ocr / DlClassify / DlAnomaly / DlSegment 归 Ai，三个 DL 显示名改「AI 分类 / AI 缺陷检测 / AI 缺陷分割」，
  插件 `category()` 串改「AI」、`displayName()` 同步；OCR 说明与别名加「深度 OCR / AI / 深度 / Deep OCR」（评审次要：搜「AI」找得到它）。
- 卡槽：判据收进纯函数 `asmSlotToolOffered(ToolInfo)`（AsmBoardRows，阶段板下拉调它），加 AI 类；`asmSlotDefaultMode` 改成「读码识别 + Ocr → 影响回复」（按类型点名：再来一个读字类 AI 工具要记得加——取舍）。
- 脚手架 `scripts/new_tool.ps1` 的 `-Category` 加 `Ai`。节点色：OCR 从读码色变成测量色（AI 组同色）。插入工具菜单按枚举值排，AI 在最后（工具箱树按目录表首次出现，AI 组在「读码识别」之后）。

### a1b 深度 OCR
- 新文件 `16OCR/OcrDeep.h/.cpp`：`DeepOcrEngine`——**先定设备**（定不了不读模型）、`create_deep_ocr('mode','empty')` 再装两个组件（`detection_model` / `recognition_model` = compact / default，
  比 'auto' 先读缺省两档再换少读一轮：精简首帧 719 → 675 ms）、显式 `detection_sort_by_line = true`、再设设备（自动遇到用不了的 GPU 退 CPU）；
  同一组「模型档|设备」失败过就直接交回原因、不每帧重读（评审重要 3）；结果字典逐键先判 `key_exists`，没找到词 = 0 个字（评审重要 4：不当识别失败）；
  字数按逐字候选的个数（与置信度同口径）；非 byte 图按本帧最小 / 最大拉到 0–255（取舍：一帧里有高亮会把字压扁、帧间不稳——深位相机现场再看要不要按位深定）。
- 参数：`engine`（Field）、`deepModel` / `device`（Expert，只在 deep 下露）；传统专用的键挂 `engine = classic`（已经跟着别的键显隐的不动）；
  **「字模比对」不藏**（评审重要 1：深度下开着它是配置错，得看得见才关得掉）；深度 + 字模比对 → 配置错，点了的示教作废。
- `OcrTool::run`：判定四项收进 `fnJudge`（两种引擎共用，传统路径逐字等价——评审核过）；深度分支：看停止 / 截止 → `dl::cropRect1` 按基准摆正裁 → 识别 → 拼字段 → 判定 → 词框（rect2 四角过裁剪矩阵画回原图）。
  超时同 find_text 口径（读数 NaN、字符数项写明）；提示不再叫人「调大单帧上限」（`timeoutMs` 是不上属性表的键——评审重要 5，同传统那条既有提示的问题，没改它）。
- **验收记录**（CPU，HALCON 例图）：chip_01 上面那颗芯片两行 12 字读成「D4053G / 9738EM」，最小置信度 0.86；精简首帧约 0.7 s（含读模型）、之后约 0.1 s；标准首帧约 1.2 s；
  竖排 industrial_text_01「GERMANY」读对；整图平移 + 基准跟着平移照样读对、词框跟着走（< 2 px）；12 位图（×16）读对；平的灰图 0 个字（缺省 NG、下限 0 合格）。
  识别区域右缘放到 710 时多读出一个「.」（芯片边上的斑点）——区域别框到边上的杂点；只认字母数字用正则约束（README 写了）。
- 用例（`TestOcr.cpp` 末尾三条 `A1-a1b …`）。本机 HALCON 认得到可用的 GPU，「选 GPU 但没有」那条分支在这台机器上没跑到（MESSAGE 写明）。

### a1c 自带判定
- `LimitSheetRow::bSelfJudged`（尾部追加）；`buildLimitSheet`：深度学习三个、以及 **engine = deep 的 OCR**（评审重要 2：传统 OCR 的字符数 / 置信度照旧能改、能按图集定限）——
  节点第一次出现处一行「自带判定（阈值在工具里）」，没有键（不可改）、不配实测（实测格「—」）；只在图集统计里出现的 AI 节点也出这一行。
  面板：表头「N 项判定限」不算说明行；说明行的悬停写「阈值在工具自己的参数里改」。说明行的字在建表时就译（其它行存原文、显示时译——切语言时表是重建的，取舍）。
- 生产态检查项双击改限照旧能改 AI 工具的阈值（裁定 A1-8）。

### 变异
- 插件（OCR，全目标构建）22 处 17 红；存活 5 处写成取舍：置信度取最小两处（逐字 / 逐词——用例拿不到各字的置信度，只能核在 0.5–1 之间）、
  模型档（精简 / 标准对 chip_01 都读对）、结果逐键判在不在（这一版 HALCON 没字时键照样在，判键是保险）、失败缓存（本机有 GPU，「选 GPU 但没有」走不到）。
- 界面库 14 处 13 红；存活 1 处：目录别名「Deep OCR」（搜索按词拆，「OCR」本身就命中）。

### 取舍（留给终审）
- 取样（`TouchReaders::proposeOcr` / `TouchSample`）仍按传统分割取样、写传统的键——深度下取样不帮忙调（深度本来免调）。
- OCR 新加三个键：主从两端要一起升级（`ParamSignature` 签键与类型）。
- 置信度下限缺省 0.3 对深度 OCR 偏松（softmax 置信度未校准），现场按实测调。
- `DeepOcrEngine` 的建模次数（`loadCount`）只留了接口，用例摸不到插件内部，「同参数不重建」靠首帧 / 次帧耗时差看。
