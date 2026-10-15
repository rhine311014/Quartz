# HANDOFF - 会话遗留工作

> 保存时间: 2026-10-15 09:06
> 触发原因（最新）: 里程碑——Q13a 产线运行时与产线控制块（生命周期收口、PLC 远程启停复位停机、接管）全部完成（T1–T6 + 整分支评审修正 + 收尾补上线补推），收尾提交即本节所在提交，叠在 Q12c 之上、未合 main；下一步 Q13b 配方编号与远程换型（同一工作树）。见第 0000000000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q12c 界面线程卸载（模板状态后台读 + 清单缓存、版本清单按路径加锁、训练写候选与存图后台写；选条目读图量完不做）全部完成（T1–T6 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q12b 之上、未合 main；Q12 三段全部完成，下一步 Q13 运行时与流程集成（新工作树）。见第 000000000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q12b 流程内两支并行（先量收益上限：只因门槛 1 不过，引擎保持串行；现成路是相机扇出）全部完成（T1–T4 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q12a 之上、未合 main；下一步 Q12c（同一工作树）。见第 00000000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q12a 采集尾巴与触发延迟（延迟探针、采集线程门铃改内核事件、起程序就退出节能调度、锁页内存 / 零拷贝 / 绑核按数据不做）全部完成（T1–T5 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q11b 分支上、未合 main；下一步 Q12b（同一工作树）。见第 0000000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q11b 运动插件（按轴的 C 边界、运动设备、运动输出「运动插件」、设备窗口运动页）全部完成（T1–T6 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q11a 分支上、未合 main；下一步 Q12 性能 PoC。见第 000000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q11a 运动输出适配器（契约、构型守卫、周期交换）全部完成（T1–T5 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q10c 分支上、未合 main；下一步 Q11b 运动插件。见第 00000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q10c 采集序列全部完成（T1–T5 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q10b 分支上、未合 main；下一步 Q11 运动输出适配器。见第 0000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q10b 随动安装与眼在手上全部完成（T1–T7 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q10a 分支上、未合 main；下一步 Q10c 采集序列。见第 000000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q10a 多相机同步采集与节拍全部完成（T1–T7 + 整分支评审修正，收尾提交即本节所在提交），叠在 Q9c 分支上、未合 main；下一步 Q10b（随动安装与眼在手上）。见第 00000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q10a 多相机同步采集与节拍开工（工作树 q10a-sync-capture，从 Q9c 收尾 b711bb5 开）。见第 00000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q9c 拾取 / 贴装引导全部完成（T1–T7 + 整分支评审修正两批 a8da5f5 / 收尾提交），叠在 Q9b 分支上、未合 main；下一步 Q10a（同步采集与节拍）。见第 0000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q9c 评审修正第 1 批（内核：A 线全部 + B-S2 内核侧）完成并提交，全量 3383 / 3383；第 2 批（界面）补丁已写好待打。见第 0000000000000000000000000000 节「进度」「下一步」。
> 触发原因（最新）: 用户 10-13 08:04「暂停所有计划保存进度」「暂停所有 agent」——Q9c 停在 T6b（补丁在工作区未提交、变异 34/38 全红、N3–N6 没跑），后台变异已停、无残留进程、源码已还原。见第 0000000000000000000000000000 节「进度」「下一步」。
> 触发原因（最新）: 里程碑——Q9c 拾取 / 贴装开工（工作树 q9c-pick-place，从 Q9b 收尾 2d13f89 开）。见第 0000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q9b 全部完成（T1–T7 + 整分支评审修正两批：B 线 1 严重、A / B 线 7 重要、12 次要修掉），叠在 Q9a 分支上、未合 main；下一步 Q9c 拾取 / 贴装。见第 000000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q9a 机械手作为运控平台全部完成（T1–T5 + 整分支评审修正三批 b6a0a2f / 71cfe23 / 收尾：A 线 8 重要 + B 线 1 严重 3 重要修掉，全量两遍 3255 / 3255），叠在 Q8 分支上、未合 main；下一步 Q9b（眼在手外标定完善、体检手眼反向验证、运动输出增量口径）。见第 00000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q8 机台示意全部完成（T1–T6 + 整分支评审修正三批：A 线 3 重要（仿真图幅、外形按内容命名、machine 段宽读）、B 线 4 重要（被拒回读与报错位置、滚轮误改、内半径 / 外半径、用例走真控件）全部修掉），叠在 Q7 分支上、还没合进 main；下一步 Q9 机械手（拆成 Q9a / Q9b）。见第 0000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q7 贴后复检闭环（EWMA 偏置）全部完成（T1–T6 + 整分支评审修正三批：A 线 3 重要（全流程的复检在贴合之前 → 瞄准令牌；施加时截总量；标定指纹）、B 线 4 重要（散点量程、检查器说明、术语「残差」符号、清零两步确认）全部修掉），叠在 Q6 分支上、还没合进 main；下一步 Q8 机台示意。见第 000000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q6 精度体检全部完成（T1–T8 + 整分支评审修正三批 54f3f4c / aa15fb4 / ea63495 + 收尾）：B 线 2 严重（目标位置走位三步假通过 / 假超差、走平台绕过防撞限位）与重要 A 4 / B 5 全部修掉，收尾闸门全绿（全目标干净重建 0 警告 0 错误、全量两遍 3083/3083 ×2、i18n 6958/0/0、节点健康 8 PASS）；叠在 Q5 分支之上、还没合进 main（桌面会话写不了主检出）；下一步 Q7 复检与 EWMA。见第 00000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q5 easyTouch 取样与一键调优全部完成（T1–T8 + 整分支评审修正 e21261d / cabcf25 / 477d121（三批：算法、编辑器、向导与预览条宽度 B-11）），叠在 Q4 分支之上、还没合进 main（桌面会话写不了主检出）；下一步 Q6 精度体检。见第 0000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q4 平台运动学全部完成（T1–T8 + 整分支评审修正 1284747：合并后重要 6 + 次要 / 存疑 14 处修掉，全量两遍 2986/2986），叠在 Q3 分支之上、还没合进 main（桌面会话写不了主检出）；下一步 Q5 easyTouch。见第 000000000000000000000 节。
> 触发原因（最新）: 里程碑——Q3 全部完成（T1–T7 + 整分支评审修正 e962a7c：1 严重 + 3 重要修掉，全量三遍 2933/2933）。VSCode 会话额度用尽后由桌面会话接手收尾；**本次没有合进 main**（桌面会话在自己的工作树里，写不了主检出），Q3 与之后的 Q 先叠在分支上，合并 main 等用户在主检出里点头再做。下一步 Q4（平台运动学）。见第 00000000000000000000 节。
> 触发原因（最新）: 会话额度用尽、压缩失败过一次（20:21），留底——Q3（生产 A 面）T1–T7 已提交在 `worktree-q3-a-face`（从 main e23f4cd），评审前闸门全绿（干净重建 0 警告、全量 2932/2932、i18n 6461/0/0、节点健康 8 PASS）；整分支评审两位在跑。见第 00000000000000000000 节。
> 触发原因（最新）: 里程碑——Q2e 全部完成（T1–T8 + 整分支评审修正 e88b27a：2 严重 + 8 重要修掉，全量两遍 2914/2914），本地 --no-ff 合进 main（不推送），下一步 Q3（A 面）。见第 0000000000000000000 节。
> 触发原因（最新）: 里程碑——Q2d 全部完成（T1–T12 + 整分支评审修正两批 48c5f7e / 702a456：2 严重 + 7 重要 + 3 条由次要升重要修掉，全量两遍 2876/2876），本地 --no-ff 合进 main（不推送），下一步 Q2e（新建装配工位 4 步向导）。见第 000000000000000000 节。
> 触发原因（最新）: 里程碑——Q2c 全部完成（T1–T12 + 整分支评审修正三批 7da74b2 / 6c828f2 / 98775b7：2 严重 + 23 重要修掉，全量两遍 2818/2818），本地 --no-ff 合进 main（不推送），下一步 Q2d（条件「否则」路、跨工位触发、群组、新建装配工位 4 步向导）。见第 00000000000000000 节。
> 触发原因（最新）: 里程碑——Q2b 全部完成（T1–T7 + 整分支评审修正 d094a3c：3 严重 + 8 重要修掉，全量两遍 2739/2739），本地 --no-ff 合进 main（不推送），下一步 Q2c（模板制作页 + 训练统一入口 + 版本 / 回测 + 方案加密）。见第 0000000000000000 节。
> 触发原因（最新）: 里程碑——Q2b（检测工位照 MERLIC 两栏：工具流程 + 工具库 + 工具工作区）T1–T7 完成并提交在 `worktree-q2b-inspection-editor`（从 main 23c1321），整分支评审在跑；之后修正轮 → 本地合进 main → Q2c。见第 0000000000000000 节。
> 触发原因（最新）: 里程碑——Q2a 全部完成（T1–T12 + 整分支评审修正 c0a5235：1 严重 + 7 重要修掉，全量两遍 2712/2712），本地 --no-ff 合进 main（不推送），下一步 Q2b（检测工位 MERLIC 式两栏）。见第 000000000000000 节。
> 触发原因（最新）: 里程碑——Q2a（对位节点库、标定、检查器与阶段卡槽）T1–T11 完成并提交在 `worktree-q2-align-bface`，T12 收尾（译文、术语、ADR 0008、闸门、整分支评审、合并）在做。见第 000000000000000 节。
> 触发原因（最新）: 用户 10-11 00:07 / 00:10「继续向后开发才Q1你就停了…」「直接从Q2开始开发到Q16不是Q10」→ 新任务：路线 Q2–Q16 连续开发、中途不停不问，Q16 结束才叫用户测。见第 00000000000000 节。
> 触发原因（最新）: 里程碑——Q1 装配工艺引擎底座（P1–P6 + 整分支评审修正）已按用户 10-11 选择「1. 在本地合并回 main」合入 main（85dd8b1，--no-ff，合并后源码树与跑过三遍全量的分支逐字节相同），**未推送**（main 领先 origin/main 23 个提交）；用户正在用工作树里的 Debug 版验证演示，工作树与分支 `worktree-q1-assembly-engine` 暂留，关掉那个程序后再删。见第 0000000000000 节。
> 触发原因（最新）: 里程碑——《机器视觉探索》方案定稿（对标凌云光 + MERLIC，路线 Q1–Q16，D1–D15 全部已定；D1 当天按用户改成检测工位也免连线），效果原型第 7 版发布；遗留三处修复已随 PR #21 合进 main（5e8db5d）。见第 000000000000 节。本轮仓库代码未动。
> 触发原因（最新）: 用户 10-07 14:5x「推送、开 PR 并合并」+「拒装不弹提示、面板标红就够」→ bv-p2（P2 全部）随 PR 合进 main，本交接随 PR 一起合入。
> P2 进度：P2-1 数学增强 ✅ b2774ed（评审修正 4cf44a4）→ P2-2a 引擎接线与对位族 ✅ dc16351（评审修正 de2cb17）→ P2-2b 其余指令 / 尺寸复核 / 手动选点引擎侧 / R-066 ✅ 6afdfb6（评审修正 71e03c7）→ P2-2c 单字模式 ✅ 03b34a3 → 全量 2345 两遍、零警告 → P2-3 虚拟 ✅ cfb3d65（全量 2375 两遍、零警告；只读评审在跑，修正待做；D-149 主会话裁定：照 BV 锁存、修正开关 bApplyVirtualParamsNow 缺省关，P2-5 做成配置项；ShowVirtualObjectTemplate 强关虚拟对象留 P2-5）→ P2-3 评审修正 ✅ ccbf19c（reloadToolParams 原子旗、品种页 setProductValue 写成功即请求重载；N≠8 位置虚拟按没开；D-173…D-177 / R-115；全量 2393 两遍、零警告；D-175 ShowVirtualObjectTemplate 门控留 P2-5 定）→ P2-4a 卡尺精定位工具 102–105 / 302 + aux0–3 ✅ 6b3d271（扩展 BV 粗定位节点，每模板 toolType + fine）→ P2-4a 评审修正 ✅ 952862b（辅助点能力只算实际会试的模板 alignCandidateTryMask、剔点 / 掩模 / 输出模式判别力用例 17 处变异、A5 照 BV：Model1.* 缺失整份模板不可用；D-178…D-182 / R-116；全量 2406 两遍、零警告；n=10 局外点 105 角点 0.11 px 待 QF-07）→ P2-4b 取图变换 ✅ a28c2bf（R-117 源码裁定顺序 Gamma → Bayer → 旋转镜像 → 形态学，规格已订正；做在 BV 粗定位节点；D-183…D-187 / R-117…R-119；全量 2417 两遍、零警告）→ P2-4b 评审修正 ✅ 4b35aa1（变换前失败也报变换后图幅；D-183 改【兼】+ 导入选项 bOwnPosTransfer；BvImageTransferModel.h 分层；20 MP 管线 18.8–32.1 ms；D-195 / R-126…R-129；全量 2443 两遍、零警告）→ P2-5a 按品种编辑模板 + B7 ✅ b07e091（属性面板「BV 模板」条、就地框选训练、精定位表格 + 卡尺预览、对位面板 / 窗口「改模板」入口；D-188…D-194 / R-120…R-125；全量 2433 两遍、零警告）→ P2-5a 评审：**2 Critical**（C1 写回目标随当前品种漂移会覆盖别的品种模板；C2 精定位表勾布尔格释放后使用）+ 6 Major（M1 每键在产线线程重训、M2 训练图原地覆盖、M3 模板设置窗口绕过变换与闸、M4 新建使其余品种未训练、M5 审计膨胀、M6 训练未用槽 Gamma），全部修 ✅ d8e3e5d（writeTarget 只认记账、精定位表排队发出、顶层槽懒训练 + Solution/StationRunner::setParams 批量写、内容命名、窗口只读锁、转按品种全品种拷贝、审计摘要；D-196…D-200 / R-130…R-136；全量 2460 两遍、零警告；TestBvTemplateUi 子进程界面用例）→ 聚焦复审：C1/C2/M1–M6 确认修好，新 Major M-A（推迟写回单槽丢改动）+ Minor，第二轮修正 ✅ f383ff9（按（工位, 节点）欠账、引擎忙拒结构性操作、runBvProductOp、MoveFileExW 原子替换、工位下拉定宽；D-209 / D-210 / R-142…R-146；全量 2498 两遍、零警告）→ P2-5b ✅ 3d43f6f（手动选点运行画面就地点选 + 排队倒计时、虚拟对象示教页、FCPI 只显示第 k 工位、FPEP/FPCP/FPRN 接线、μm 显示、D-149 专家勾选、D-175 导入按 0、导入勾选 bOwnPosTransfer；D-201…D-208 / R-137…R-141；全量 2485 两遍、零警告；实机 5 张截图核过）→ P2-5b 评审（无 Critical；M1 手动选点冻住旧帧、M2 示教等待中切工位认错完成 + m1–m9；m7 FCPI 上限以 QZ-20 为准）修正 ✅ 5ec729e（失败帧穿透冻结 + 确认按帧时刻核对、示教按工位与请求号收场、会话级已搜标志、FPEP 写未训练占位照 BV；D-211 / D-212 / R-147 / R-148；全量 2506 两遍、零警告）→ 全分支收口评审 ✅（无 Critical；4 Major：虚拟对象节点未登记待命、FPEP/FPCP 先回成功后异步改模板且无头不同步、改 toolType 致整体拒装、取图变换节点级不一致）→ 收口修正 ✅ 9641295（虚拟对象节点登记待命、品种动作回执 5 s + 应用探针 + 无头同步、BV 节点辅助点不足降为装配告警且只拒单工位、取图变换同位置同步 + 装配核一致、BvProductTable.h 统一品种模板读写；D-213…D-216 / R-149…R-153；P2-收尾.md 定稿 B1–B27；全量 2516 两遍、零警告）→ **P2 全部完成，随 PR 合入 main**。偶发红：TestNodeSetupController「坏文件原子替换」全量时红过 1 次（MD5 不等），之后单跑 40 遍 + 全量 3 遍（2516 例）全过、写盘代码核过无误，未复现、原因未明（再现时抓日志）；大文件拆分已另开任务建议（合入后做） → P2 收尾（P2-收尾.md 三件套）。全部本地提交在 bv-p2，未推送。
> 触发原因（最新）: PR #19 合入 main（0122b58）、主仓库 Debug 已重编（备份 main_debug_backup_1006，default.json 哈希不变）；用户 13:2x 选「P2 全部，P2-1…P2-5 连续做」→ 新分支 bv-p2（从 0122b58），计划 docs/superpowers/plans/2026-10-06-bv-align-p2.md（86fa102），P2-1 数学增强在做。
> 触发原因（最新）: 用户 10-06「推送、开 PR 并合并」（按品种切模板做完后）→ bv-replica（P1 全部 + P1-7）随 PR #19 合进 main，本交接随 PR 一起合入。
> 触发原因（最新）: 里程碑——BetterVision 全量精读完成并入库（e88889b）；用户 10-05 05:5x 确认 P1 方案（C++ 对位引擎 + 位置工位做定位，分 6 段连续做）、缺陷按八条原则、PLC 基恩士 + 三菱双字、文档入库。P1 计划 `docs/superpowers/plans/2026-10-05-bv-align-p1.md`；P1-1 数学库工作流在跑。
> 触发原因（最新）: 里程碑——PR #18 已合进 main（52cff60）；BetterVision 复刻：用户 10-05 定四条（全量精读后复刻 / 视觉下发目标轴位 / P1 XYD / PLC 协议兼容 BetterVision），全量精读工作流在跑，工作树已切到新分支 `bv-replica`（从 origin/main 52cff60）。
> 触发原因（最新）: 用户 10-04 23:01「要变浅，改完后推送、开 PR 并合并」→ 浅色主题图像区变浅做完，与上一提交（相机页即时生效 / 浅色画布 / 工位页自动应用）一起随 PR 合进 main，本交接随 PR 一起合入。
> 另：用户 23:40 新题「读取 BetterVision，把对位、拾取等工艺拆出来用我们的流程实现」——调研工作流在跑，方案出来先给用户确认（第 00000000000 节第 5 小节）。
> 触发原因（最新）: 里程碑——用户 22:2x「相机界面改了不实时生效，主题是白色的时候画布也要变成白色」，方案「先做A然后做B」，**相机参数改了就生效 + 浅色画布 + 工位页自动应用**做完，在本地分支 `ui-device-live`（从 origin/main `c7cf26b`），推送 / 开 PR 待问（第 00000000000 节）。
> 上一版（21:43）是 PR #17（相机加入即绑定）合进 main 时写的，见第 0000000000 节。
> 触发原因（最新）: 用户 21:41「推送、开 PR 并合并」→ `ui-camera-bind`（`5cb56a8`）随 PR 合进 main，本交接随 PR 一起合入。
> 触发原因（最新）: 里程碑——用户 20:14「相机加入方案显示未装配」，方案 A 确认，**加入即绑定工位**做完，在本地分支 `ui-camera-bind`（从 origin/main `87fb091`），推送 / 开 PR 待问（第 0000000000 节）。
> 上一版（20:01）是 PR #16（删除应用到运行）合进 main 时写的，见第 000000000 节。
> 触发原因（最新）: 用户 19:59「推送、开 PR 并合并」→ `ui-apply-live`（AL1 `c1994fa` + AL2 `ab837a0`）随 PR 合进 main，本交接随 PR 一起合入。
> 触发原因（最新）: 里程碑——用户 10-04「删除应用到运行按钮，拖到节点图后直接可以编辑」，方案 A 确认，**改了就生效**做完，在本地分支 `ui-apply-live`（从 origin/main `50f122c` 新开），推送 / 开 PR 待问（第 000000000 节）。
> 上一版（09-30 23:28）是 PR #15 合进 main 时写的，见第 00000000 节。
> 触发原因（最新）: 用户 23:26「推送、开 PR 并合并」→ `ui-inline-train`（H1 `06f249e` + H2 `32dadff`）随 PR 合进 main，本交接随 PR 一起合入。
> 触发原因（最新）: 里程碑——用户 22:38「点训练有弹出面板了，不用弹出了，后面都用这种模式」，方案 A 22:52 确认，**训练 / 掩模 / 负区域 / 双击卡片在主界面就地做 + 多模板同步**做完，在本地分支 `ui-inline-train`（从 origin/main `53ee057` 新开），推送 / 开 PR 待问（第 00000000 节）。
> 上一版（21:19）是 PR #14 合进 main 时写的，见第 0000000 节。
> 触发原因（最新）: 用户 21:06 选「推送、开 PR 并合并」→ **PR #14 合进 main**（https://github.com/rhine311014/Quartz/pull/14，`ui-roi-inline`：F1 + F2 + 方案 G），本交接随 PR 一起合入。
> 更新：用户 20:15「之前说的位置还是没有，你直接搜索猫头鹰视觉软件」→ 查官网教程视频，方案 G（像猫头鹰那样框选，松手就生效）用户选 A，已做完。
> 触发原因: 里程碑——用户 09-30 18:44 截图报三件事（「在图上编辑」别弹窗、像猫头鹰一样框选、运行时图像变小 + 界面晃），
>   方案 A 确认，F1 + F2 做完，在本地分支 `ui-roi-inline`（从 origin/main `e394221` 新开），推送 / 开 PR 待问（第 0000000 节）。
> 上一版（17:52）是 PR #13（调机界面改版）合进 main 时写的，见第 000000 节。
> 上一版（13:00）是 PR #12 合进 main 时写的：相机块 C2–C6 + P5–P8 + 同步 main。
> 上一版（12:00）是同步 main 做完、推送待问时写的。
> 再上一版（09:56）是 P8 结项时写的：P8a `ff0ad3e`、P8b `de41509`、P8d `956ccc4`、脚本节点定为不做 `3a0e299`。
> 上一版（08:17）是 P7 结项时写的：P7a `9159e75`、闸门修复 `d983361`、P7b `54b1a2d`、P7c `95057b1`、P7d `ba5a06f`、P7e `90123be`（分支 `p7-dl-infer`，从 `p5-expr-calc` 的 `d2828e7` 起）。
> 再上一版（06:05）是 P6 结项时写的：P6i `c18111f`、P6h `d9f800f`、P6g `53835ec`、P6a–P6f `7364c62` … `2c3f0bf`，在 `p5-expr-calc`。
>   任务仍是用户 09-29「都做，海康相机我已经接好了」：总体计划剩下的全部做（第 00000 节）。相机块仍只剩 C0 / C1 / C7（等网口与 GenICamTL）。
> 上一版（09-29 23:50）是 P5 做完时写的；再上一版（19:15）是相机块 C6 做完时写的。
> 上一版（11:39）是 PR #9 合进 main 时写的，见第 0000 节。
> 界面线；**当前分支 `ui-layout-v2`**（下面这句是 13:00 那一版的原话，`p7-dl-infer` 已随 PR #12 合进 main）：当前分支 **`p7-dl-infer`**（叠在 `p5-expr-calc` 之上，后者叠在相机块分支 `worktree-ui-template-wizard` 之上；同一个 worktree `.claude/worktrees/ui-template-wizard`）。
> 下面「第 000000 节」是最新状态，「第 00000 节」是总体计划那条线（相机块剩 C0 / C1 / C7）；第 0000 节起是更早的历史（已合进 main 的那一批），留作查因。
> **历史节里的 `docs/handoff-wip/...` 路径已失效**：原文一律 `git show ab3c71d:docs/handoff-wip/<文件>`。

## 0000000000000000000000000000000000000. Q13a 产线运行时与产线控制块——**全部完成（T1–T6 + 整分支评审修正），叠在 Q12c 之上、还没合进 main；下一步 Q13b**

- 工作树 `.claude/worktrees/q13-runtime`、分支 `worktree-q13-runtime`（从 Q12c 收尾 `06a89a0` 开）；
  设计 `docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md`（R1–R5 + §10 实现时改定 + §11 评审之后改定）、计划 `docs/superpowers/plans/2026-10-15-q13a-line-runtime.md`（T1–T6）、
  取舍记录 `docs/superpowers/specs/2026-10-15-quartz-q13a-rulings.md`（§3 评审逐条、变异与闸门）、参考文档 `docs/reference/line-control-block.md`（给写 PLC 程序的人）、ADR 0027、
  CONTEXT「产线运行时 / 产线状态 / 产线控制块 / 欠装 / 接管」。
- 做了什么：
  - 新静态库 `quartz_runtime`（`src/01视觉内核/运行时/`）：产线状态六种（状态码照 MERLIC 按位编码）、命令（MERLIC 码 0–11，状态不允许一律拒、忙时拒）、`LineRuntime`（生命周期唯一入口；
    优雅停止定时器查不阻塞界面线程；开机失败不退出进出错态；重装三种策略；换型保持原运行态；写入权限接管 / 交还；欠装；审计；出错报警）、`LineControlBlock`（PLC 字块握手、遗留命令、错误队列与确认、心跳、写入节流）。
  - `src/10应用/LineSteps`：九条启停路收成一份步骤（main 与回归用例共用）——修掉换型漏起装配工位（换型 / 回滚后 PLC 命令字轮询与机器人请求监听不起来）；`LineControlService`（机器级 `config/line_control.json`、自建通道）。
  - 界面：顶栏运行态 chip（ElidedChip，后缀 PLC / 接管 / PLC 未连接 / 控制配置有误）+ 菜单（接管 / 交还 / 复位 / 停机）+ 按钮三态；进调机四个入口受控时问接管；新能力「接管产线」。
  - 收尾补（Q13b 摸底发现的 Q13a 回归）：主机换型后不再当场推流程（停着换型时链路没起，必失败还弹模态框）——登记欠推、链路上线那一拍推，失败进报警台账；开机 B+18 报 0 修掉。
  - 评审修正（A：严重 2、重要 5；B：严重 1、重要 11）：回显写失败照常执行、欠装与忙完补做、从机推送保持原运行态且指纹等真装上才改、纯主机算有工位、重装不急停对位、调机态不给交还、
    没接管时界面重装不做、停机态只有复位能回来、运行态转变时收拾面板、受控开机不自动运行等，逐条见取舍记录 §3。
- 收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3726 / 3726；i18n 已译 8028 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；脚手架演练只列文件；变异 50 处全红（第一轮 4 处存活 = 缺用例，补后重跑红）。
- 已知代价：控制块配置改了要重启；受控时 PLC 掉线且没有工程师在场，操作员不能在本机启线（照 MERLIC）；界面菜单只核了「交还 PLC」一项（其余菜单项、另外三个进调机入口、换型门的界面用例没补）；
  对位「重装不急停」的那一半（lineStopForRebuild 不调 AlignAssembler::stop）没有带对位引擎的用例。
- 下一步：**Q13b 配方编号与远程换型**——同一工作树接着做。设计初稿 `docs/superpowers/specs/2026-10-15-quartz-q13b-recipes-design.md`（R1–R7：只认配方且号写死、PLC 准备 / 卸载配方、缺省与上次配方、先读后停、配方引用采集序列、换型审计改正、从机拒 2 / 3）、计划 `docs/superpowers/plans/2026-10-15-q13b-recipes.md`（T1–T5）；代码摸底原文在台账 `survey-q13b-code.md`（git 忽略）。
  MERLIC 手册已解在会话 scratchpad `merlic/zh`（新会话要重解：`E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`），配方相关页先核再写设计。

## 000000000000000000000000000000000000. Q12c 界面线程卸载——**全部完成（T1–T6 + 整分支评审修正），叠在 Q12b 之上、还没合进 main；Q12 三段到此全部完成**

- 同一工作树 `.claude/worktrees/q12-perf-poc`、同一分支 `worktree-q12-perf-poc`（从 Q12b 收尾 `4aea91a` 接着做）；
  设计 `docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md`（R1–R4 + §2 / §4「实现时改定」）、计划 `docs/superpowers/plans/2026-10-15-q12c-ui-thread-io.md`（T1–T6）、
  取舍记录 `docs/superpowers/specs/2026-10-15-quartz-q12c-rulings.md`（评审逐条、变异与闸门）、报告 `docs/reference/q12c-ui-thread-io-bench.md`、ADR 0026、CONTEXT「模板状态」。
- 做了什么：
  - 模板状态挪到后台读：界面线程只拍快照、不碰盘；`TemplateStatusService`（同时至多一次在读、在读时只欠一次、同一拍的请求并成一次，只有作废——换型 / 重铺 / 看板换品种——才丢在途结果）
    + `BackgroundIo`（std::thread、取消标志、经 qApp 排队回界面线程、宿主析构先关信箱、限时 1.5 s 等不到就放手）。
    清单缓存按「在不在 + 大小 + 修改时间 + 本进程写序号」认没变：太新（3 s 内）不信、读失败不信、连续命中 12 次强制重读；一次读超过 15 s，两块面板写明「版本库读了 N 秒还没回来」。
  - 版本清单按规范化路径加进程级锁（读挪后台后 Windows 上 QSaveFile 提交会撞并发读：不加锁时 220 次写失败 191 次）。
  - 模板制作页训练写候选（20 MP 编 PNG 0.4–0.6 s）与 MD5 挪到控制器自己的 IO 线程，候选文件由「后到的一方」删（`CandidateWrite`）；
    存图先写训练文件夹下 `.saving/` 再改名进去，没落盘时计数器拒、按钮灰，审计在写成那一刻按点按钮的人记（新 `Audit::recordAs`）。
  - T4（选条目后台读图）量完不做：20 MP 读 62–89 ms，低于 100 ms 感知线；重开条件见取舍记录 R5。
  - 放手线程碰得到的函数内静态（清单登记表、路径正则）改成只建不毁。
- 收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3656 / 3656；i18n 已译 7922 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；脚手架演练 rc=0；
  变异 51 处 49 红、2 处预期存活（C12 模型框只进失败原因文字、C15 开写前检查纯省事）；装配看板模板段截图 `docs/superpowers/screenshots/2026-10-15-q12c-dashtpl.png`。
- 已知代价：「不冻」只对两块模板面板与训练写盘成立（模板页当前帧、节点设置训练与撤回仍同步）；面板晚一拍；进程退出时还在写的文件会被强杀留半截（写在不会被误用的名字 / 子目录里）；
  别的机器写的清单最多晚一个 SMB 属性缓存周期。
- 下一步：**Q13 运行时与流程集成**——从本分支尖 `git worktree add` 新工作树（惯例同 Q4 起）。已做的准备：
  - 台账 `.superpowers/sdd/2026-10-15-q13-runtime-recipe/`（`progress.md`、代码摸底 `survey-q13-code.md`；git 忽略，在本工作树 `q12-perf-poc` 里，新工作树开好后拷过去）。
  - **已核实的缺陷（Q13 第一刀）**：`src/10应用/main.cpp` 里 `RecipeManager` 构造的第 4 个回调（换型的启动回调）只起链路、工位、对位引擎，
    没起装配工位的 PLC 命令字轮询与机器人请求监听（`s_pAsmAsm->start()`），也没有 `rewireForStart` / 空容器检查；顶栏启动与开机 `assembleAndStart` 都有。
    后果：换型（及回滚）之后装配工位不接 PLC / 机器人命令，要人按「停止 → 启动」才恢复。修法 = 抽一个启停编排函数三处共用，用例钉「换型后 PLC 命令照样被接」。
  - MERLIC 手册：`E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`（4.9 GB，内层 `MERLIC_Basic_Fileset.tar.gz` 等）解到会话 scratchpad 的新空目录、`python -I` 读，
    先核状态机与配方的事实（我凭印象写错过 Reset 去向与写入权限）再写设计。
  - 拆段初稿：Q13a 运行时状态机（统一开始 / 停止、远程命令、状态输出、写入权限、执行状态控件）；Q13b 配方编号、远程换型、预备 / 预载配方；Q13c 公开参数与结果页、装配 IO 触发。

## 00000000000000000000000000000000000. Q12b 流程内两支并行——**全部完成（T1–T4 + 整分支评审修正）：实测不做，叠在 Q12a 之上、还没合进 main**

- 同一工作树 `.claude/worktrees/q12-perf-poc`、同一分支 `worktree-q12-perf-poc`（从 Q12a 收尾 `7549a99` 接着做）；
  设计 `docs/superpowers/specs/2026-10-15-quartz-q12b-branch-parallel-design.md`（R1–R3、§3 判定口径与结果）、计划 `docs/superpowers/plans/2026-10-15-q12b-branch-parallel.md`（T1–T4）、
  取舍记录 `docs/superpowers/specs/2026-10-15-quartz-q12b-rulings.md`、报告 `docs/reference/q12b-branch-parallel-bench.md`、ADR 0025、CONTEXT「相机扇出」。
- 口径：基准件 `src/tests/BranchParallelRig.h`（常驻助手线程：序号交接、异常带回、重入当场报错、预算失败原因；`runRound` 串行 / 交给助手；方式解析与每条线程的预算；
  合成图 + shape / blob / measure，两支各一套句柄、参数提成常量）；常规正确性用例 5 条与跳过型基准 `Q12b branch parallel bench`（`src/tests/TestBranchParallelBench.cpp`，Release 下 `--no-skip`）。
  **结论：引擎保持串行、不做流程内分支并行——只因门槛 1 不过**（口径在补跑之前写定）：1 个工位 5 MP 两支重活两支并行（预算减半）5 遍 × 200 轮合并只快 25%（shape+blob）/ 9%（shape+shape），
  不减半更慢；门槛 2（4 个及以上工位总吞吐）与门槛 3（示例方案按产线取图的理论上限：aa_corner 1.39、t1_demo 1.70）照字面都过。交接约 1 µs（真唤醒约 24 µs），不是瓶颈。
  **现成并行路**：一台相机扇给几个工位，只适合从取图起就互不相干的几支（共用上游各跑一遍、汇合的支拆不开）。重开条件（可实测）见 ADR 0025。
  **顺带发现**：各线程 HALCON 专属预算之和超过逻辑处理器数时，后设的线程静默落空（读回 −1、不报错）——生产影响（试跑线程的预算可能落空）已起任务卡片，没在本段改。
- 收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3624 / 3624；i18n 已译 7915 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；脚手架演练 rc=0；变异 24 处全红。
- 已知代价：扇出两个工位时结果分两处出，要合判定得 PLC / 下游汇总；基准件只在用例里，重开时直接复跑；高斯核、噪声幅度这两个负载参数没有用例钉住（常量是唯一出处、报告照抄）。
- 下一步：Q12c 界面线程卸载——同一工作树接着做。设计草稿已写 `docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md`（R1–R4，先量再改；**没进 Q12b 的提交**，随 Q12c 一起提交），
  摸底子代理原文在台账 `survey-C-ui-thread-io.md`：
  模板状态服务（界面线程拍快照、IO 线程读清单、合并请求、代号丢过期、修改时间缓存、两块面板共用）+ 版本清单按路径加锁（读挪后台后 Windows 上 QSaveFile 提交会撞并发读）+
  模板页盘上的图后台读、训练写候选后台写（当前帧仍同步）；节点设置训练与撤回量完再定。

## 0000000000000000000000000000000000. Q12a 采集尾巴与触发延迟——**全部完成（T1–T5 + 整分支评审修正），叠在 Q11b 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q12-perf-poc`，分支 `worktree-q12-perf-poc`（从 `worktree-q11b-motion-plugins` 的 `f9bdfa2` 开）；
  摸底 `docs/superpowers/research/2026-10-14-q12-code-survey.md`（Q12 三段共用：A 尾巴 / B 两支并行 / C 界面线程读盘 / D 拆分）；
  设计 `docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md`（R1–R10）、计划 `docs/superpowers/plans/2026-10-14-q12a-latency.md`（T1–T5）、
  取舍记录 `docs/superpowers/specs/2026-10-14-quartz-q12a-rulings.md`、报告 `docs/reference/q12a-latency-bench.md`、ADR 0024。
- 口径：延迟探针 `foundation::LatencyProbe`（abi DLL 里，恒关；链路 9 个点 + 端口 2 个点，记时刻与逻辑处理器号；关着每次打点约 1.6 ns）；
  跳过型基准 `Q12a latency bench` / `memcpy bench` / `probe-off cost bench`（`src/tests/TestLatencyBench.cpp`，Release 下 `--no-skip`）；
  假相机 `SimWaitMode`（spin 缺省 / timer）与 `SimFailStartGrab`。
  **采纳**：采集线程门铃改内核事件（R9：自动复位事件 + 采集线程在自己的事件循环里跑「等事件（最多一片 50 ms）→ 排空」；停取流 / 起取流失败先摘门铃、等在途敲门走完、叫醒循环）——
  同一程序对照 16 台 5 MP 尾巴 1.06 → 0.21 ms（−80%），定稿程序两遍 0.21–0.23 ms、不随台数涨；
  起程序就退出 Windows 节能调度（R10：GUI / 无头在日志之后，评估 / FFT 优化在进无头之前，AsmBench 与测试入口也调；环境变量 `QUARTZ_POWER_THROTTLING` off / system / on）。
  **实测不做**：端口凑齐才醒、只用大核、锁页内存、零拷贝、绑核（报告「三项结项」写了重开条件）。AsmBench 删 msleep(5) 参考行、加节点数扫描（每节点 6–8 µs、线性，不动引擎）。
- 收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3619 / 3619；i18n 已译 7915 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；脚手架演练 rc=0；变异 46 处全红。
- 已知代价（取舍记录 §3）：本机跑基准时有周期性外部干扰（报告两遍都列、标「受干扰」）；等门铃失败那条防御路径没有用例；评审 B 清单外变异 5 / 6 / 8 / 10 / 11 / 13 / 14 写明不补的原因。
- 下一步：Q12b 流程内两支并行——**同一工作树、同一分支接着做**（分支名就是整段 Q12；台账 `.superpowers/sdd/2026-10-14-q12-perf-poc/` 留着摸底 B 给 Q12b / Q12c）。
  按摸底 §B：另起跳过型基准量收益上限（串行 tsp=N 对两支各 tsp=N/2，1 / 4 / 16 工位负载，查找 / 滤波 + 斑点 / 测量几种负载），按数据裁定改不改引擎；
  已有的现成路是「一台相机扇给两个工位」（各工位一条线程、帧零拷贝共用）。之后 Q12c 界面线程卸载（模板状态轮询、模板页读写大图）。

## 000000000000000000000000000000000. Q11b 运动插件——**全部完成（T1–T6 + 整分支评审修正），叠在 Q11a 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q11b-motion-plugins`，分支 `worktree-q11b-motion-plugins`（从 `worktree-q11-motion-adapters` 的 `93b1da2` 开）；
  设计 `docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md`（R1–R11）、计划 `docs/superpowers/plans/2026-10-14-q11b-motion-plugins.md`（T1–T6）、
  取舍记录 `docs/superpowers/specs/2026-10-14-quartz-q11b-rulings.md`、ADR 0023、摸底 `docs/superpowers/research/2026-10-14-q11-code-survey.md`（与 Q11a 共用）。
- 口径：运动插件 C 边界按轴（`src/03相机/MotionAbi.h`：主版本相等、次版本不高于宿主、表大小先核；moveAbs 不阻塞、几根轴全收或全拒、返回非 0 = 一根都没送到；
  每个调用有时限、宿主保证同一句柄不重叠调用；close 只中止本句柄下发过、还在走的轴）。宿主 `MotionPluginHost` 加载时核必需函数、缺了点名不登记、永不卸载；
  设备包装 `MotionDevice`：在途调用守卫，关闭先挡后等（≤ 3 s），等不到就中毒（不再调插件、不 close / destroy、要重启程序）；读位置预填 NaN；插件写回的串按缓冲上界取；
  宿主侧锁存（设备窗口「停止」锁住，装配工位、精度体检、点动的下发一律拒，「解除停止」才放开，跨重装保留，R10）。
  方案顶层 `motion.devices`（装配器开机打开；一台控制器只配一项、设备名首尾不许空白，R11）；运动输出「运动插件」（`motion.kind = "plugin"`、`motion.device`、
  `motion.axisMap`，轴映射只在 JSON 改，R8；`device` / `axisMap` 非空就写、不看种类）；驱动下发前读状态（故障 / 没就绪拒）、被拒补发一次中止，
  途中故障 / 掉就绪 / 读不出 / 被停 / 被锁 / 超时都中止这几根轴、结果如实说。向导「运动插件（厂商驱动）」；设备窗口「运动」页：各轴一行状态、
  点动异步（界面线程定时器 20 ms 推进，途中照样能按停止，一次一笔，只借用到这根轴的工位）、停止顺带中止用到这台设备的工位动作与精度体检（R9）、
  解除停止、复位只复位报故障的轴。假运动插件 `quartz_motion_fake`（sim / sim8，用例设备 broken）+ 核验变体 nohalt / noreset / short；脚手架 `new_camera.ps1 -Kind Motion`。
- 进度：T1–T6 与整分支评审修正一并在收尾提交（评审 A：3 严重 6 重要 9 次要；B：1 严重 5 重要 13 次要，全部修或写成已知代价，取舍记录 §3）。
  收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3600 / 3600；i18n 已译 7915 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；变异 123 处全红；
  截图 `docs/superpowers/screenshots/2026-10-14-q11b-wizard-plugin.png`、`2026-10-14-q11b-device-motion.png`。
- 已知代价（取舍记录 §2 / §3、ADR 0023）：轴映射只在 JSON 改（换平台构型时向导第 1 步会拒，先改 JSON）；设备窗口只在调机态给有权限的人开，页面上的停止不另加闸；
  中毒的设备要重启程序；「复位只复位报故障的轴」用假插件照不出（对没故障的轴复位是空操作）；IO / 相机插件包装写回的串仍按 C 串读（A-M5，同形问题另议）。
- 下一步：Q12 性能 PoC——从本分支尖 `git worktree add -b worktree-q12-perf-poc <绝对路径>/.claude/worktrees/q12-perf-poc <Q11b 收尾提交>`，
  EnterWorktree(path) 进去，`cmake --preset vs2026` + 全目标构建 + 全量基线。已知输入：16 台 5 MP 帧同时到的约 2.9 ms 建图与调度尾巴
  （锁页内存 / 零拷贝 / 绑核，ADR 0019、`docs/reference/q10a-capture-bench.md`）；「一条流程里两支并行跑」先测收益再定（Q1 设计 §8）；
  模板状态每 5 s 在界面线程读全方案版本文件、方案在网络盘时再议（Q3 取舍记录 §3）。先摸底、出设计与计划，再按 T 段做。

## 00000000000000000000000000000000. Q11a 运动输出适配器——**全部完成（T1–T5 + 整分支评审修正），叠在 Q10c 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q11-motion-adapters`，分支 `worktree-q11-motion-adapters`（从 `worktree-q10c-acq-sequence` 的 `8a08ead` 开）；
  设计 `docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md`（R1–R8）、计划 `docs/superpowers/plans/2026-10-14-q11a-motion-adapters.md`（T1–T6）、
  取舍记录 `docs/superpowers/specs/2026-10-14-quartz-q11a-rulings.md`、ADR 0022、摸底 `docs/superpowers/research/2026-10-14-q11-code-survey.md`。
  桌面《机器视觉探索.md》10-14 已不在桌面：Q11 范围按仓库里摘录的原文 + CONTEXT「运动输出适配器」+ Q4 A-7 定，拆 Q11a（本段）/ Q11b（运动插件）。
- 口径：驱动自述 `driveInfo()`（种类、停止旗停不停得住）；仿真 / PLC 驱动记住构型、非 XYθ 拒虚拟接口；`asmMotionOf` 是唯一装配口（轴数核对、XYθ 直通、物理平台包换算）；
  新运动输出「周期交换」（`motion.kind = "cyclic"`）：输出块 O（控制字 bit0 停止、序号、目标）+ 输入块 I（状态字、回显、故障码、实际位置），32 位浮点或 × 1000、字序可选，
  主站 / 从站通道都能跑。下发：读输入块与输出块头 → 一笔写「序号 = 回显」与目标 → 停止位置着先单独清、等就绪 → 一笔 {0, 新序号}（避开悬着的）→ 轮询「回显 = 序号且到位」；
  故障 / 读失败 / 被停 / 超时 / 新指令写失败都置停止位、结果如实说；执行机构侧约定（序号 0 不算、上电回显取当前序号、停止 = 中止、同一拍更新回显与到位）写在
  AsmCyclicMap.h、ADR 0022、CONTEXT。从站映像装配时预置 {停止, 0}；装配期核从站映像、单笔字数、同通道映射区重叠（本工位 + 跨工位）。
  `motion.pollMs`（1–1000，缺省 10）、PLC 截止改单调时钟、等待按片睡；标定走位被停的说法按 `bStopHalts`；PLC 被停 / 撤请求失败 / 超时的说法如实。
- 进度：T1–T5 与整分支评审修正一并在收尾提交（评审 A：1 严重 5 重要 7 次要；B：1 严重 4 重要 8 次要，全部修或写成已知代价，取舍记录 §3）。
  收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3556 / 3556；i18n 已译 7791 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS；变异 82 处全红（1 处变异写错改写、1 处存活改用例）；截图 docs/superpowers/screenshots/2026-10-14-q11a-wizard-cyclic.png。
- 已知代价（取舍记录 §2 / §3、ADR 0022）：PLC / 网关程序要照 Quartz 的周期交换约定写；超时也置停止位（慢的执行机构停在半路要调大时限：闭环与标定走位调节点参数
  「到位超时」，精度体检调 `motion.timeoutMs`）；到位后不再核 |实际 − 目标|；输入映像冻结在非零值时读回仍是旧值（没有存活计数）；
  PLC 通用映射跨工位同址不核（向导给每个工位缺省同一个基址 100，拒了会让现有方案起不来，另议）。
- 下一步：Q11b 运动插件——从本分支尖 `git worktree add -b worktree-q11b-motion-plugins <绝对路径>/.claude/worktrees/q11b-motion-plugins <Q11a 收尾提交>`，
  EnterWorktree(path) 进去，`cmake --preset vs2026` + 全目标构建 + 全量基线。范围（设计 §0 已划）：运动插件 C ABI（照相机 / IO 插件）、插件宿主、假运动插件、
  插件驱动（`IAsmAxisDrive`，驱动自述来自插件）、向导选插件、设备窗口运动页。先出设计与计划，再按 T 段做。

## 0000000000000000000000000000000. Q10c 采集序列——**全部完成（T1–T5 + 整分支评审修正），叠在 Q10b 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q10c-acq-sequence`，分支 `worktree-q10c-acq-sequence`（从 `worktree-q10b-follow-mount` 的 `6de865d` 开）；
  设计 `docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md`（R1–R12）、计划 `docs/superpowers/plans/2026-10-14-q10c-acq-sequence.md`（T1–T5）、
  取舍记录 `docs/superpowers/specs/2026-10-14-quartz-q10c-rulings.md`、ADR 0021、摸底 `docs/superpowers/research/2026-10-14-q10c-code-survey.md`。
- 口径：序列存方案 `acquisition.sequences`，格式照 MERLIC v2（可导入 .seq / .json），Quartz 扩展 Io 通道与 SetLight；参数集挂在相机 `paramSets`（界面只读，改要改方案 JSON）；
  装配按拍照阶段选序列（`acqSequences`：target / object / recheck / calib / pick），图像名 = 位置名；只用于并行软触发；
  执行器每条通道一个任务、全部通道收手后逆序回滚（总预算 2 s，没回成的下一次执行前补写、设备还停在序列写的值才补）；
  端口每张图戳之前只给取这张图的组上膛，同一台相机下一张之前等前一张上膛的组认领；装配期核序列可用、相机是本工位的、光源通道不超 IO 卡路数（只核现有拍照阶段）。
- 进度：T1 77353be、T2 bb7ce8b、T3 0293206、T4 0578cfb、T5a bbce870；T5 评审修正（收尾提交）：A 线 0 严重 3 重要 9 次要、B 线 1 严重 8 重要 11 次要，
  全部修或写成已知代价（取舍记录 §3）；修正轮自查又抓到「试导入在方案副本上记审计」；评审修正变异 43 处全红（3 处起初存活，补 / 改用例后转红）。
  收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3506 / 3506；i18n 已译 7709 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS（桌面图包 21.rar 解到临时目录、去掉一张 CRC 坏图、复制方案改路径）；台账与 .tmp_test/q10c 收尾删。
- 已知代价（取舍记录 §2、ADR 0021）：回滚失败只进错误日志 + 下次补写（不进报警台账）；两个装配工位共用一台相机同时拍会互相污染（A-M9 存疑未改）；
  执行期间在设备窗口在线改同一参数会被收尾回滚盖掉；没权限提示与向导候选跟着刷没有用例。
- 下一步：Q11 运动输出适配器——从本分支尖 `git worktree add -b worktree-q11-motion-adapters <绝对路径>/.claude/worktrees/q11-motion-adapters <Q10c 收尾提交>`，
  EnterWorktree(path) 进去，`cmake --preset vs2026` + 全目标构建 + 全量基线。摸底已做并入库 `docs/superpowers/research/2026-10-14-q11-code-survey.md`
  （子代理，A–H + 落点 15 条：没有注册表、契约不全、Q4 A-7 未修、三处超时口径、没有周期寄存器 / 现场总线式适配器、没有运动插件 ABI、通道与运动设备都没有界面）。
  **桌面《机器视觉探索.md》10-14 已不在桌面**（桌面、文档、下载、E:\DevelopmentTools 按名字都没找到）：Q11 范围按仓库里摘录的原文
  （Q9 摸底 §1 引 §0 L30「运动输出做成适配器（PLC 寄存器、机器人控制器、现场总线，Q11）」、原稿 L367「机器人法兰浮点偏移的 Profinet 周期写入」）+ CONTEXT「运动输出适配器」+ Q4 A-7 定。

## 000000000000000000000000000000. Q10b 随动安装与眼在手上——**全部完成（T1–T7 + 整分支评审修正），叠在 Q10a 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q10b-follow-mount`，分支 `worktree-q10b-follow-mount`（从 `worktree-q10a-sync-capture` 的 `4257991` 开）；
  设计 `docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md`（R1–R11）、计划 `docs/superpowers/plans/2026-10-14-q10b-follow-mount.md`（T1–T7）、
  取舍记录 `docs/superpowers/specs/2026-10-14-quartz-q10b-rulings.md`、ADR 0020、摸底 `docs/superpowers/research/2026-10-14-q10b-code-survey.md`。
- 口径：安装方式三种（固定 / 随动＝只随 XY / 眼在手上＝随 XY 也随转角，JSON `followRot`），挂在每个拍照位置、一台相机一种、随动要 D 直驱；随 XY 只用于 XYθ 且要有对象位置。
  换算：随 XY P = B + H(u − m)；眼在手上 P = R(θc)(B + H(u − m))、角度加 θc，θc = s_D(a_d − Q_d)。标定把读回运动换成「等效固定相机」的走位，交给读回九点拟合；
  随动看世界里固定的 Mark（标定点 > 目标 > 料），随 XY 的 D± 另拍对象；随动不求精。标定记录带 mount（对不上 = 没标）。
- 进度：T1/T2 f3c30a3、T3 0e2ec02、T4 32a7a63、T5 be1f8bb、T6 c6a24ca；T7 与评审修正（收尾提交）：A 线 0 严重 4 重要、B 线 1 严重 8 重要，全部修或写成已知代价（取舍记录 §3）；
  评审修正变异 18 处全红。收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3449 / 3449（第一遍闸门撞见 Q2e 向导场景红——第 3 步判门一度改成「全部能标才放行」，退回「有一台能标就放行」后重跑两遍全绿）；i18n 已译 7576 / 未译 0 / 漏包 0（插件显示串未动）；节点健康 nodes=8 PASS（桌面图包 21.rar 解到临时目录、去掉一张 CRC 坏图、复制方案改路径）。台账与 `.tmp_test/q10b` 收尾已删。合 main 顺序 Q3 → … → Q10a → Q10b。
- 下一步：Q10c 采集序列（MERLIC 式：基本 / 托管 / 自定义序列，按图像源分 Lane 并行、Lane 内 AcquireImage / SetParameter / Delay / Barrier）——
  从本分支尖 `git worktree add -b worktree-q10c-acq-sequence <绝对路径>/.claude/worktrees/q10c-acq-sequence <Q10b 收尾提交>`，EnterWorktree(path) 进去，
  `cmake --preset vs2026` + 全目标构建 + 全量基线；事实底稿 `docs/superpowers/research/2026-10-13-q10-code-survey.md` §F（MERLIC 手册包 `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`，要先解压读 Acquisition_sequences 那 9 页）。

## 00000000000000000000000000000. Q10a 多相机同步采集与节拍——**全部完成（T1–T7 + 整分支评审修正），叠在 Q9c 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q10a-sync-capture`，分支 `worktree-q10a-sync-capture`（从 `worktree-q9c-pick-place` 的 `b711bb5` 开；git worktree add 写绝对路径）；
  设计 `docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md`（R1–R14）、计划 `docs/superpowers/plans/2026-10-13-q10a-sync-capture.md`（T1–T7、T5b）、
  取舍记录 `docs/superpowers/specs/2026-10-13-quartz-q10a-rulings.md`、ADR 0019、基准报告 `docs/reference/q10a-capture-bench.md`、
  摸底 `docs/superpowers/research/2026-10-13-q10-code-survey.md`（Q10 三段共用，A–I）。
- 台账 `.superpowers/sdd/2026-10-13-q10a-sync-capture/progress.md`（git 忽略）；辅助脚本在 `.tmp_test/q10a/`（从会话草稿 helpers 装进来；build.py / build_clean.py 已改成以构建 rc 退出，变异用 mut_runner_multi.py）。
- 口径：Q10 拆三段 a 同步采集与节拍 → b 随动安装与眼在手上 → c 采集序列。Q10a：控制锁拿一次、装配器的专用触发线程池同时戳（并行软触发）；新触发模式 HwSync（工位侧等上膛、相机侧硬触发、视觉 IO 输出打脉冲）；
  逐位置「触发 → 出帧」时延、一拍偏差与整拍耗时（运行期统计，不落盘）；假相机加 SimTriggerCallUs / SimFrameDelayUs；16 台假相机满载基准走真取帧链路。
- 进度：T1/T2（788a169 假相机时间模型、并行软触发）、T3（9099bdc 端口并行戳与拍照节拍）、T4（348d35e 硬触发同步）、T5 + T5b（满载基准 + 取帧与上膛的唤醒，裁定 R9）已提交。
  T5 的 Release 基准撞见 16 台时 8–13 ms 尾巴：Qt 精确定时器在 Windows 上每进程只有 16 个名额（采集线程 1 ms 轮询超额退化）+ 工位空闲 msleep(5)；改成门铃 + 条件变量，报告 `docs/reference/q10a-capture-bench.md`。
- 构建：用户开着 `build\Debug\quartz.exe`（主构建目录链接会撞 LNK1168），本段一律用备用构建目录 `.tmp_test/q10a/bld`（脚本认 `QZ_BUILD_DIR`；Release 用 build_rel.py、run_tests.py 认 `QZ_CONFIG=Release`）。
- T6（30417c3 界面）、T7 与整分支评审修正（收尾提交）完成：评审 A 线 1 严重 6 重要、B 线 1 严重 10 重要全修（同步线复位 R10、上膛前等在途帧 R11、硬触发同步进控制锁 R12、
  文件来源照收 R13、设备窗口只读 R14 等），变异 22 处全红；Release 基准重跑核数字（硬触发同步一根线的节拍下限 = 脉宽 + 1 ms）。
  收尾闸门：备用目录全目标干净重建 0 警告 0 错误；全量两遍 3422 / 3422；i18n 已译 7562 / 未译 0 / 漏包 0（插件显示串 1847 / 0）；节点健康 nodes=8 PASS。
  台账与 `.tmp_test/q10a`（含备用构建目录）收尾已删。合 main 顺序 Q3 → … → Q9c → Q10a。
- 下一步：Q10b 随动安装与眼在手上——从本分支尖 `git worktree add -b worktree-q10b-follow-mount <绝对路径>/.claude/worktrees/q10b-follow-mount <Q10a 收尾提交>`，
  EnterWorktree(path) 进去，`cmake --preset vs2026` + 全目标构建 + 全量基线；摸底见 `docs/superpowers/research/2026-10-13-q10-code-survey.md`（AsmMount::Follow 已有、validate 拒）。

## 0000000000000000000000000000. Q9c 拾取 / 贴装引导——**全部完成（T1–T7 + 整分支评审修正两批），叠在 Q9b 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q9c-pick-place`，分支 `worktree-q9c-pick-place`（从 `worktree-q9b-handeye` 的 `2d13f89` 开；**git worktree add 要写绝对路径**，相对路径会建到当前工作树里面）；
  设计 `docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md`（R1–R20）、计划 `docs/superpowers/plans/2026-10-13-q9c-pick-place.md`（T1–T7）、
  摸底 `docs/superpowers/research/2026-10-13-q9c-code-survey.md`（两份调研 + 附录 A 拾取口径复算）。
- 台账 `.superpowers/sdd/2026-10-13-q9c-pick-place/progress.md`（git 忽略）；辅助脚本在 `.tmp_test/q9c/`（build.py / run_tests.py / mut_runner*.py / gate_all.py …，从会话草稿 helpers 装进来）。
- 口径：模板 = 核心三选一（引导对位 guidePlace / 贴装 place（不生成闭环）/ 只拾取 pick）+ 拾取段叠加（sections.pick）；新用途「料」（AsmRole::Part = 3，世界里固定，点号 = 料 Mark 序号 1–2）；
  动作 7 拾取示教、8 拾取；拾取口径照 BV S-PK-01，在「以旋转中心为原点」的平台坐标里就是刚体运动（吸嘴偏心不带误差，复算见摸底附录 A）；朝向分槽可选、没示教的槽不回落。
- 进度：T1–T7 + 整分支评审修正两批全部提交（第 1 批内核 a8da5f5；第 2 批界面与收尾 = 本节所在提交）；取舍记录 `docs/superpowers/specs/2026-10-13-quartz-q9c-rulings.md`（R21 a_d 不折叠、R22 A 面一颗按钮，评审处理逐条）。收尾闸门：全目标干净重建 0 警告 0 错误；全量两遍 3387 / 3387；i18n 7512 / 0 / 0（插件 1844 / 0）；节点健康 nodes=8 PASS。工具教训：.tmp_test 的 build.py 原来不以 rc 退出，编译失败的变异会拿上一条程序跑（已修，会话草稿 helpers 同步；记忆 mutation-survivor-patterns）
- 下一步：Q10（多相机与随动）拆三段：Q10a 同步采集与节拍 → Q10b 随动安装与眼在手上 → Q10c 采集序列。Q10a 从本分支尖 `git worktree add` 新工作树（绝对路径），先 `cmake --preset vs2026` + 全目标构建 + 全量；摸底报告（只读子代理，A–I）先存在会话草稿 q10-survey-1.md，开工后入库 docs/superpowers/research/。演示的「换料 / 抓起」按钮（裁定 Q9c-R8）留到 Q16 人工验证时说明。

## 000000000000000000000000000. Q9b 眼在手外标定完善（标定点、标定基准位分组走位、读回轴位拟合）+ 体检第 6 步手眼反向验证 + MOVE 增量占位——**全部完成（T1–T7 + 整分支评审修正两批），叠在 Q9a 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q9b-handeye`，分支 `worktree-q9b-handeye`（从 `worktree-q9a-robot-stage` 的 `a897976` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md`（R1–R12）、
  计划 `docs/superpowers/plans/2026-10-12-q9b-handeye.md`、摸底 `docs/superpowers/research/2026-10-12-q9b-code-survey.md`；ADR `docs/adr/0017-calib-point-role-and-measured-fit.md`；
  **全部裁定（R1–R15）、评审要点与处理入库 `docs/superpowers/specs/2026-10-12-quartz-q9b-rulings.md`**（台账与评审原文在 git 忽略的 `.superpowers/` 下，收尾已删）；截图 `docs/superpowers/screenshots/2026-10-13-q9b-wizard-calib-point.png`、`-calib-base.png`。
- 提交：T1 `c2b1965` 读回轴位拟合 → T2 `06611af` 标定点用途与标定基准位 → T3 `8c2d7f7` 界面 → T4 `f90fdbf` 按基准位分组走位 → T5 `2aad5d4` 体检第 6 步手眼反向验证 →
  T6 `2e89c83` MOVE 增量占位 → T7 `b1ad33c` 译文、术语、ADR、截图 → 评审修正第 1 批 `6b91e08`（内核）→ 第 2 批与收尾（本交接所在提交）。
- 口径：位置表第三种用途「标定点」（平台 / 机械手带进视野的 Mark，只在标定走位时拍、不配对，点号 0）；一台相机有标定点就先用它标定；标定按相机的生产用途存（不引入 calib 键）。
  标定基准位挂在标定用的位置上：没设的相机共用走位前的当前位姿，设了的分组一组一组走、走完回起始位姿（动之前全部核够得着，含回起点）；单独基准位组的 Q 取第 0 步读回。
  「标定求解」拟合口径：自动 = 机械手平台用读回轴位（九宫格读回位移、D± 读回转角并扣平移残量、各点转角迭代补，收敛判据 1e-7 mm、最多 200 遍）。
  体检第 6 步：装配位置能走位时九宫格真走（Mark 在平台坐标里应不动，阈值 10 µm，步长按视野 1/4 再按标定走位步长 × 3 封顶），检测工位 / 目标位置照旧读残差。
  机械手 MOVE 模板认增量占位 {dx} {dy} {drz}（下发前读一次当前位姿；读不到 / 被停 / 剩余时限不够都不发）。
- 闸门（收尾提交上）：全目标干净重建 0 警告 0 错误；全量两遍 3312 / 3312；i18n 已译 7348 / 未译 0 / 漏包 0（插件显示串 1813 / 0）；节点健康 nodes=8 PASS
- 人工验证要点（Q16 时）：装配向导第 1 步把一行用途选「标定点」（名字跟着变）、第 3 步给它所在相机勾「单独基准位」并「读当前」→「全部开始」看两组走位、走完回起点；
  机械手平台在「标定求解」节点看拟合口径是「读回轴位」；精度体检第 6 步在对象位置上走九宫格、在目标位置上读残差。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`、`worktree-q6-precision-check`、`worktree-q7-recheck-ewma`、
  `worktree-q8-machine-schematic`、`worktree-q9a-robot-stage`、`worktree-q9b-handeye`，合完删这些工作树与分支。
- 下一步：Q9c 拾取 / 贴装（拾取示教与求解 BV S-PK-01/02、拾取模板主干与动作、料盘仿真；调研报告已做，开工时入 research）→ Q10（1–16 相机与随动、眼在手上）。

## 00000000000000000000000000. Q9a 机械手作为运控平台（平面机械手当一台 XYθ、通用 TCP 文本协议运动输出、机器人请求触发）——**全部完成（T1–T5 + 整分支评审修正三批），叠在 Q8 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q9a-robot-stage`，分支 `worktree-q9a-robot-stage`（从 `worktree-q8-machine-schematic` 的 `19a1121` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md`、
  计划 `docs/superpowers/plans/2026-10-12-q9a-robot-stage.md`、摸底 `docs/superpowers/research/2026-10-12-q9-code-survey.md`（Q9a / Q9b 共用）；ADR `docs/adr/0016-robot-as-stage-and-text-channel-no-resend.md`；
  **全部裁定（R1–R29）、评审要点与处理入库 `docs/superpowers/specs/2026-10-12-quartz-q9a-rulings.md`**（台账与评审原文在 git 忽略的 `.superpowers/` 下，收尾已删）；截图 `docs/superpowers/screenshots/2026-10-12-q9a-wizard-robot-motion.png`、`-request.png`。
- 提交：T1 `1de2115` 机械手构型 → T2 `09f653c` 文本协议核心 → T3 `a236b2e` 文本通道接进装配器 → T4 `d98d27e` 机器人请求 → T5 `2fb0efe` 译文、术语、ADR →
  评审修正第 1 批 `b6a0a2f`（迟到行、断线读余量、偏差轴向、跨工位通道独占、启动前重接装配工位等）→ 第 2 批 `71cfe23`（滚轮守卫、正在输入不回填、审计带协议、只合并向导管的字段等）→ 第 3 批与收尾（本节所在提交）。
- 口径：机械手平台 = 运控平台构型 `StageKind::Robot`（控制器 X / Y / Rz = 轴向 ⊙ 平台位姿，逻辑轴向 +1），下发目标核工作范围（读数与仿真起点不核）；运动输出 `motion.kind = "robot"` 走文本通道（04 `TextChannel`），
  MOVE → 应答 → 等到位行（之后读位姿核对）或轮询到位，**运动命令从不重发**，停止旗只停「等」；机器人请求 `robotReq` 走另一条文本通道，回 OK（实轴目标、与它同一坐标系的偏差、闭环次数）或 NG（错误码同 PLC）；
  一条文本通道一个用处（跨工位也是），一个工位一种外部触发；顶栏「停止 → 启动」会按方案重接装配工位（Q1 起的既有缺陷一并修了）。
- 闸门（收尾提交上）：全目标干净重建 0 警告 0 错误（夹具修正后增量构建 0 警告）；全量两遍 3255 / 3255；i18n 已译 7267 / 未译 0 / 漏包 0（插件显示串 1805 / 0）；节点健康 nodes=8 PASS。收尾闸门第一遍撞出的两处夹具缺陷（假机械手先重画再回 OK → 偶发应答超时；夹具析构先放场景后停假机械手 → SIGSEGV）已修，见取舍记录 §1。
- 人工验证要点（Q16 时）：方案通信段加一条 `protocol.type = "text"` 的通道连机械手控制器（或用 `scripts/` 下的机器人仿真器，Q16 时备）→ 装配向导第 1 步运控平台选「机械手」，填基座、内外半径、轴向 →
  运动输出选「机械手（文本协议）」、选通道、改 MOVE 模板 / 到位方式 / 恒定 Z Rx Ry → 触发来源可选「机器人请求」（要另一条文本通道）→ 生成；阶段板「机器人」按钮悬停看两条链路与最近一次请求；
  机器人程序要求：先回应答再走、走到才发到位行、能回读位姿、运动通道上不主动发别的行、开两个 socket。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`、`worktree-q6-precision-check`、`worktree-q7-recheck-ewma`、`worktree-q8-machine-schematic`、`worktree-q9a-robot-stage`，合完删这些工作树与分支。
- 下一步：Q9b 眼在手外标定完善（位置表第三种用途「标定点」：机械手带 Mark 进只拍目标的相机；每个标定位置可设标定基准位、按基准位分组走位；「标定求解」可用读回轴位拟合，机械手平台缺省用读回）+ 体检第 6 步改成真走位的手眼反向验证 + 机械手 MOVE 模板增量占位 {dx} {dy} {drz}；工具坐标不做（裁定 Q9b-R3）；拾取 / 贴装 → Q9c；眼在手上并进 Q10；三维手眼按现场。
  从 `worktree-q9a-robot-stage` 分支尖新开工作树 `q9b-handeye`（分支 `worktree-q9b-handeye`）。

## 0000000000000000000000000. Q8 机台示意（2D：相机视野、Mark、基线、旋转中心、运控平台的轴、机械手范围、DXF 工件外形；阶段板「机台」页）——**全部完成（T1–T6 + 整分支评审修正三批），叠在 Q7 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q8-machine-schematic`，分支 `worktree-q8-machine-schematic`（从 `worktree-q7-recheck-ewma` 的 `250b696` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md`、
  计划 `docs/superpowers/plans/2026-10-12-q8-machine-schematic.md`、摸底 `docs/superpowers/research/2026-10-12-q8-code-survey.md`；ADR `docs/adr/0015-machine-frame-zero-rotation-center-and-read-only-schematic.md`；
  **全部裁定、评审要点与处理入库 `docs/superpowers/specs/2026-10-12-quartz-q8-rulings.md`**（台账与评审原文在 git 忽略的 `.superpowers/` 下，收尾已删）；截图 `docs/superpowers/screenshots/2026-10-12-q8-machine.png`。
- 提交：T1 `42ccede` 机台系几何与图幅入标定 → T2 `245dc9d` 运控平台、机械手范围与机台设置 → T3 `1e1ae90` DXF → T4 `df96793` 组合根接线 → T5 `4d37419` 阶段板机台页与示意视图 → T6 `d44c44c` 译文、术语、ADR →
  评审修正第 1 批 `012d57d`（图幅、外形按内容命名、machine 段宽读、DXF 警告与缓存）→ 第 2 批 `18d6890`（设置栏逐项生效、被拒回读、滚轮守卫、内半径 / 外半径、视图手抖与缩放、真控件用例）→ 第 3 批与收尾（本节所在提交）（译文、文档、取舍记录）。
- 口径：机台系 = 零位旋转中心为原点的平台坐标（像点按 axisCur = 0 换算，与拍照轴位无关）；视野四角 = 像素外沿；目标沿用对象只画一个框；图幅存进标定附带信息（calib.json 可选键 size，老标定重标一次才有框，仿真组合根开机即补）；
  机台设置（工件外形摆放、机械手范围）进方案 `machine` 段，越界拒收不钳位、类型不对按缺省画并说明（不让工位装不上）；DXF 只认 R12，导入时按内容命名拷进工位数据目录 `workpiece-<SHA-1 前 12 位>.dxf`；
  示意只读标定与引擎变量，不拍照、不读实时轴位；θXY 不画「最近拍照时的旋转中心」（虚拟中心不代表机构）。
- 闸门（收尾提交上）：全目标干净重建 0 警告 0 错误；全量两遍 3170/3170 ×2；i18n 已译 7113 / 未译 0 / 漏包 0（插件显示串 1805 / 0）；节点健康 nodes=8 PASS（图源用 Q3 工作树解好的 .tmp_test/q3/nh）
- 人工验证要点（Q16 时）：调机态选装配工位 → 阶段板提示行右端点「机台」→ 先拍目标、拍对象（或全流程）→ 看两台相机视野框、目标环 / 对象点、基线长度、旋转中心与轴向箭头；
  滚轮以光标为中心缩放、左键拖动平移（单击手抖不算拖）、双击回适配，摘要行右侧显示机台坐标；设置栏「导入 DXF…」选一个 R12 DXF（AutoCAD 另存为「AutoCAD R12/LT2 DXF」）→ 外形跟着目标质心；
  取消「跟随」后 X / Y 先填上此刻的质心（外形不跳），改 X / Y / 转角（回车生效、只改那一项）；勾「机械手工作范围 → 显示」填基座与内、外半径（样本上的 Φ 要除以 2）；
  填错（内半径 ≥ 外半径）设置栏顶上与阶段板提示行标红、框回到原值；滚设置栏时指针经过数值框不会改值；老标定没有图幅时「说明」里点名，重新标定一次后出视野框。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`、`worktree-q6-precision-check`、`worktree-q7-recheck-ewma`、`worktree-q8-machine-schematic`，合完删这些工作树与分支。
- 下一步：Q9 机械手（《机器视觉探索》§6.2 路线表 Q9 行：手眼标定（先眼在手外，再眼在手上）、工具坐标与法兰偏置、拾取 / 贴装引导；接机器人控制器（先通用 TCP 文本协议）【D12】；验收：仿真用例 + 实机演示（实机部分留到 Q16 交用户测））。
  从 `worktree-q8-machine-schematic` 分支尖 `git worktree add` 新工作树。

## 000000000000000000000000. Q7 贴后复检闭环（EWMA 偏置：复检学系统偏差、计算扣掉、一次瞄准只进一次、清零与切份、检查器与看板上屏）——**全部完成（T1–T6 + 整分支评审修正三批），叠在 Q6 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q7-recheck-ewma`，分支 `worktree-q7-recheck-ewma`（从 `worktree-q6-precision-check` 的 `6472907` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md`、
  计划 `docs/superpowers/plans/2026-10-12-q7-recheck-ewma.md`、摸底 `docs/superpowers/research/2026-10-12-q7-code-survey.md`；
  ADR `docs/adr/0014-ewma-bias-incremental-and-recheck-excludes-bias.md`；**全部裁定、评审要点与处理入库 `docs/superpowers/specs/2026-10-12-quartz-q7-rulings.md`**（台账与评审原文在 git 忽略的 `.superpowers/` 下，收尾已删）。
- 提交：T1 `ddbe2b8` 滤波核心与引擎变量 → T2/T3 `f4f3073` 计算扣 B、复检学 B → T4 `8d565fa` 清零与切份 → T5 `fd345b8` 检查器与看板 → T6 `34e9565` 译文、ADR、术语 →
  评审修正第 1 批 `04298e5`（瞄准令牌、施加时截总量、标定指纹、次要项）→ 第 2、3 批与收尾（本节所在提交）（界面、文档、译文、取舍记录）。
- 口径：E = 实际 − 理想 = −P_raw；B_k = B_{k−1} + λE_k；复检在不扣 B 的理想位置上算；「计算」与闭环对位时目标整体扣 B（绕目标质心转、再平移）；
  一次成功瞄准（计算成了 / 闭环收敛）只给贴合之后的一次复检进滤波，全流程里的复检在贴合之前缺省不进（专家参数「全流程的复检也学」）；缺省关；B 按工位 × 品种存（`<品种>.vars.json` 的 `ewma` 键）；
  标定或拍照位置换了（标定指纹对不上）读入时作废。
- 闸门（收尾提交上）：收尾闸门全绿（全目标干净重建 0 警告 0 错误、全量两遍 3118/3118 ×2、i18n 7016/0/0（插件显示串 1805/0）、节点健康 8 PASS）
- 人工验证要点（Q16 时）：调机态装配工位 → 选「补偿」节点 →「参数」页「EWMA 偏置」一组打开 → 跑「计算」（或全流程），贴合之后单独发「复检」——每件进一次；
  检查器补偿页「EWMA 偏置（当前品种）」一行看 B（µm）与件数、最近更新；「清零」要点两下（第一下变「再点一次清零」，3 秒内再点）；工步追踪里复检下的「EWMA 偏置」子步看每件 E 与 B 前 → 后（没进写原因）；
  A 面看板残差散点上的「不扣 B」十字（出了量程钉在边上）与下面一行；重新标定后 B 归零（审计「系统（重新标定）」）；切到别的品种时若标定或拍照位置换过会归零（日志 + 审计）。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`、`worktree-q6-precision-check`、`worktree-q7-recheck-ewma`，合完删这些工作树与分支。
- 下一步：Q8 机台示意（《机器视觉探索》§6.2 路线表 Q8 行：2D 机台示意——相机视野、Mark、基线、旋转中心、UVW 连接点、机械手工作范围；DXF 导入工件外形；验收截图）。从 `worktree-q7-recheck-ewma` 分支尖 `git worktree add` 新工作树。

## 00000000000000000000000. Q6 精度体检（九步精度排查、金样与金标巡检、诊断运行与中枢借用、调机态第四页、报告导出）——**全部完成（T1–T8 + 整分支评审修正三批），叠在 Q5 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q6-precision-check`，分支 `worktree-q6-precision-check`（从 `worktree-q5-easytouch` 的 `f650ebe` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md`、
  计划 `docs/superpowers/plans/2026-10-12-q6-precision-check.md`、摸底 `docs/superpowers/research/2026-10-12-q6-code-survey.md`；
  ADR `docs/adr/0013-precision-check-diagnostic-runs-and-hub-borrow.md`；**全部裁定、评审要点与处理入库 `docs/superpowers/specs/2026-10-12-quartz-q6-rulings.md`**（台账与评审原文在 git 忽略的 `.superpowers/` 下，收尾已删）。
- 提交：T1/T2 `b09aeb2` 体检核心 → T3/T4 `46165c7` 诊断运行、只取帧与中枢借用 → T5 `84dedb8` 拟合 rms 与单图重投影 → T6 `dc2c73f` 体检作业 →
  T7 `144c664` 体检页、A 面巡检与跳转、组合根接线 → T8 `6ea664b` 译文 → 评审修正第 1 批 `54f3f4c`（兜异常、第 3 步经位置端口、适用性三判据、报告口径）→
  第 2 批 a 段 `aa15fb4`（走位前预检、读方案钩子只在界面线程、诊断不留帧）→ 第 2 批 b 段 `ea63495`（巡检阈值、设金样借中枢、离开调机态中止、审计改前改后、看板占用与中止巡检）→
  第 2 批 c 段与收尾（本节所在提交）（注释前缀与成员名、译文、文档）。
- 评审：A 线 0 严重；B 线 2 严重（目标位置走位三步假通过 / 假超差、走平台绕过防撞限位）全部修掉；重要 A 4 + B 5 全部修掉；次要与用例缺口逐条处理（见裁定文档 §3）。
- 闸门（收尾提交上）：收尾闸门全绿（全目标干净重建 0 警告 0 错误、全量两遍 3083/3083 ×2、i18n 6958/0/0、节点健康 8 PASS）
- 人工验证要点（Q16 时）：调机态编辑器顶栏「精度体检」→ 第四页：选装配工位、对象（拍照位置）→ 第 1 步「设为金样」（状态正常时；装配位置会借工位一下）→「一键测纯视觉项」→ 看各步测值与说明 →
  第 4 / 7 / 8 步要走平台（只对「对象位置、相机固定」适用；会借装配工位，期间 PLC 动作回忙、看板写「精度体检占用」；动之前按防撞限位与平台转得到预检，走不了一步不走；做完回起始轴位）——
  第 7 步转角缺省 3°，现场 Mark 模板没开角度搜索时多半报「测不准」，按提示加大转角；第 9 步先填跳变再「录入」；「导出报告」写到 <根目录>/reports/precision/（每行带时刻与测量人）。
  A 面装配看板「金标巡检」就地出结论（先设好各位置金样；按被巡检工位自己的阈值；巡检时按钮变「中止巡检」），「精度体检」跳第四页。离开调机态时页面发起的体检自动中止。
  IO / 软触发的检测工位体检要停线（页面有提醒）。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`、`worktree-q6-precision-check`，合完删这四个工作树与分支。
- 下一步：Q7（照《机器视觉探索》§6.2 路线表 Q7 行）。从 `worktree-q6-precision-check` 分支尖 `git worktree add` 新工作树。

## 0000000000000000000000. Q5 easyTouch 取样与一键调优（卡尺 / 找圆 / 拟合直线悬停取样、单击写参、Ctrl 追加、调过的参数高亮、向导第 4 步一键调优）——**全部完成（T1–T8 + 评审修正），叠在 Q4 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q5-easytouch`，分支 `worktree-q5-easytouch`（从 `worktree-q4-platform-kin` 的 `9a43d8b` 开）；设计 `docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md`、
  计划 `docs/superpowers/plans/2026-10-12-q5-easytouch.md`、摸底 `docs/superpowers/research/2026-10-12-q5-code-survey.md`；台账 `.superpowers/sdd/2026-10-12-q5-easytouch/progress.md`（git 忽略）；
  ADR `docs/adr/0012-touch-sample-writes-tool-keys.md`；**全部裁定、评审修正与延后项入库 `docs/superpowers/specs/2026-10-12-quartz-q5-rulings.md`**。
- 提交：T1 `6817ed3` 取样模块与卡尺 → T2/T3 `12a5ab0` 找圆、拟合直线与一键调优 → T4 `3fd46ba` 视图取样模式与预览条按钮 → T5 `b95f71f` 编辑器取样会话 →
  T6 `209472e` 调过的参数高亮 → T7 `6126a18` 向导第 4 步一键调优 → T8 `25f2ffb` 译文、术语、ADR 0012 → 评审修正 e21261d / cabcf25 / 477d121（三批：算法、编辑器、向导与预览条宽度 B-11） → 收尾（本节所在提交）。
- 闸门：全目标干净重建 0 警告 0 错误；全量两遍 3031/3031；i18n 已译 6647 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS
- 人工验证要点（Q16 时）：编辑器里选中卡尺 / 找圆 / 拟合直线 → 预览条「取样」→ 鼠标停在边上看浅蓝预览、顶栏摘要 → 单击写进（转绿）、Ctrl+Z 一步撤回 → Ctrl 单击加一个同类工具
  （明暗相反时顶栏点明；撤销两步）→ 调过的参数在工作区页签与属性面板蓝 3 秒；「调优」按当前框调阈值 / 极性；装配向导第 4 步「一键调优」（先让各工位拍过一帧；
  按下后各工位在后台试跑一轮再调，等几秒，期间试跑 / 标定灰着）。**评审后的新规矩**：接在位置修正 / 定位后面的工具、读预处理输出的工具，开取样前先「试跑一帧」
  （框按这一帧的基准换回参考系写；画面换成工具真读的那张）。鼠标→悬停的 60 ms 停手、单击 < 3 px 与拖动平移的区分、取样中单击后按 Esc 能不能退（评审 B-12）只能人工看。
- 合并 main：用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、`worktree-q4-platform-kin`、`worktree-q5-easytouch`，合完删这三个工作树与分支。
- 下一步：Q6 精度体检（《机器视觉探索》第 3 节九步精度排查与 9.6 节适用范围；B 面「精度体检」页、纯视觉项一键测、要走位的项经运动输出、报告导出；
  A 面金标巡检与第 1 步「对金样」共用比对逻辑）。从 `worktree-q5-easytouch` 分支尖 `git worktree add` 新工作树。

## 000000000000000000000. Q4 平台运动学（UVW 三构型 × 两种滑块、θXY 的严格正逆解；逻辑 XYD + 运动输出层换算）——**全部完成（T1–T8 + 评审修正），叠在 Q3 分支上、还没合进 main**

- 工作树 `.claude/worktrees/q4-platform-kin`，分支 `worktree-q4-platform-kin`（从 `worktree-q3-a-face` 的 `f729756` 开）；设计 `docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md`、
  计划 `docs/superpowers/plans/2026-10-11-q4-platform-kin.md`、摸底 `docs/superpowers/research/2026-10-11-q4-code-survey.md`；台账 `.superpowers/sdd/2026-10-11-q4-platform-kin/progress.md`（git 忽略）；
  ADR `docs/adr/0011-logical-xyd-stage-conversion-at-motion-output.md`。
- 提交：`142c4ec` 设计与计划 → T1 `cc65efa` 数学（UVW 三构型 × 两种滑块、θXY；增根剔除、唯一性校验、四轴一致性）→ T2 `d6032b8` 工位定义收 UVW / θXY →
  T3 `1f5aff3` 运动输出两层（实轴驱动 + 平台换算 AsmStageMotion；PLC 第 4 轴扩展字 B+48..53）→ T4 `de26249` 计算输出与 PLC 回复带实轴 → T5 `44341bf` 组合根与端到端 →
  T6 `fa346cc` 向导第 1 步选 UVW / θXY → T7 `a812950` 看板按实轴列 → T8 `293e0d0` 译文、术语、ADR 0011 → 评审修正 `1284747` → 收尾（本节所在提交）。
- 收尾：整分支评审两位新上下文（数学与引擎 / 接线与界面）。数学库复算无误（BV 10 组向量独立复算最大误差 4.9e-7；Python 移植随机 16626 组几何往返 6.3e-12）；
  问题在失败之后的边缘行为：「计算」转不到不写引擎变量（看板列上一单的数）、UVW 的 NG 回复把虚拟位姿写进实轴字、看板控件只摆 3 行、审计不记连接点与 σ、
  向导读回清掉 XYθ 轴向记忆（换回 XYθ 时 Y 轴向静默反号）等。修正一批 20 处全部先红后绿（用例 `Q4R-*`），12 处变异各自报红；翻 4 处旧锚点。
- 闸门：评审前全目标干净重建 0 警告 0 错误、全量两遍 2966/2966；修正后全目标干净重建 0 警告 0 错误、全量两遍 2986/2986；i18n 6525 / 0 / 0；节点健康 nodes=8 PASS
  （图源用 Q3 工作树里解好的 `.tmp_test/q3/nh` 副本）。
- **全部裁定、评审修正与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q4-rulings.md`**——Q16 交用户测时一并汇报。延后的：实轴驱动当虚拟轴用时不拒（Q9 / Q11 做）、
  实轴行程不受限（Q8 或现场需要）、持久的「标定过期」标记（Q6）、几处覆盖缺口。
- 人工验证要点（Q16 时）：新建装配工位向导第 1 步点「UVW 模组」——构型 / 滑块 / 允许转角 / 各轴连接点与方向；改连接点要回车或离焦才生效；生成后看板运动输出按实轴列（X1 / X2 / Y …，
  四轴四行），转角超出允许时一行写「转不到」；回第 1 步换平台会提示「到第 3 步重标」。
- 合并 main：同 Q3 一节——用户在主检出里按顺序 `git merge --no-ff worktree-q3-a-face`、再 `git merge --no-ff worktree-q4-platform-kin`，合完删这两个工作树与分支。
- 下一步：Q5 easyTouch（《机器视觉探索》5.4 节：卡尺、找圆、拟合直线的悬停取样与单击确认、Ctrl 追加、调过的参数短暂高亮；一键调优：自动阈值、对比度估计；装配向导第 4 步的占位按钮改成可用）。
  MERLIC 中文手册已从 `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip` 解到会话 scratchpad（会被清，要再解：Basic_Fileset.tar.gz 里 `help/manual/zh-cn/`），
  easyTouch 视频 `Content/Resources/Multimedia/zh_CN/using_easyTouch.mp4`（悬停浅蓝、确认变绿、调过的参数蓝字几秒）。

## 00000000000000000000. Q3 生产 A 面（装配看板、现场改模板、模板状态、出厂布局按方案换、网格只摆有图的格）——**全部完成（T1–T7 + 评审修正），在分支上、还没合进 main**

- 工作树 `.claude/worktrees/q3-a-face`，分支 `worktree-q3-a-face`（从 main `e23f4cd`，Q2e 合并之后）；设计 `docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md`、
  计划 `docs/superpowers/plans/2026-10-11-q3-a-face.md`、摸底 `docs/superpowers/research/2026-10-11-q3-code-survey.md`；台账 `.superpowers/sdd/2026-10-11-q3-a-face/progress.md`（git 忽略）。
- 提交：`21a2fc2` 设计与计划 → T1 `9100837` 中枢残差环 → T2 `35e5420` 模板状态纯函数（isModelTrained 提到 TemplateAccess）→ T3 `32ffb73` 两套出厂布局与 adaptLayoutSetToSolution →
  T4 `c363ee7` 看板行纯函数 → T5 `40fb50d` 看板与模板状态两块面板接进运行画面、网格只摆有图的格、跳 B 面 → T6 `05b2e20` 现场改模板 → T7a `718ce13` 译文与术语 →
  评审修正 `e962a7c`。
- 收尾：整分支评审两位新上下文（数据与布局 / 界面）+ 自查，按对使用者的效果重定级：严重 1（X-1 操作员提权登录那一下「改模板」入口带的字符串引用悬空，Debug 必崩）、
  重要 3（R-1 流程编辑后新模板节点永不变红；B-1 精简态盖住手动选点、请求静默超时；M-3 由次要升重要：升级前的旧出厂布局不认）；修正一批全部先红后绿；次要 9 条延后。
- 闸门：评审前全目标干净重建 0 警告 0 错误；修正后各次增量编译 0 警告；全量三遍 2933/2933（两遍在修正版、一遍在补译文后重编的版本）；i18n 6463 / 0 / 0；
  节点健康 nodes=8 PASS（图源用 21.rar 解到 `.tmp_test/q3/nh` 的副本方案）。
- **全部裁定、评审修正与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q3-rulings.md`**——Q16 交用户测时一并汇报。
- 人工验证要点（Q16 时）：有装配工位的方案，生产态右栏自动换成装配看板（布局没被人改过才换）；单次触发后引导量 / 运动输出 / 残差散点 / 最近触发跟上；
  双击最近触发跳到调机态那一轮；位置工位格标题条「改模板」→ 精简态盖住左边、右栏照常、「用当前帧重训」、「收起」；纯检测方案右下是模板状态，连续 3 件没找到整行标红。
- **交接方式变了（10-11 22:0x）**：VSCode 会话额度用尽，桌面会话接手。桌面会话开在自己的工作树（`.claude/worktrees/vscode-local-progress-78b603`），
  有钩子不许写别的工作树与主检出，所以**这次没有把 Q3 合进 main**；之后的 Q 从 Q3 分支尖上开新工作树接着叠。
  合并 main 的做法（用户在主检出里，或同意把会话移到主检出后）：按顺序 `git merge --no-ff worktree-q3-a-face`、再合后面各 Q 的分支；合完删这些工作树与分支。
- 下一步：Q4 平台运动学（UVW 两种滑块的正逆解、轴增量、奇点防护、标定走位；XYθ 等其它构型；桌面《机器视觉探索》2.2 节测试向量）。

## 0000000000000000000. Q2e 新建装配工位 4 步向导、可选工段——**全部完成（T1–T8 + 评审修正），本地合进 main，未推送**

- 工作树 `.claude/worktrees/q2e-asm-wizard`，分支 `worktree-q2e-asm-wizard`（从 main `5f23d95`，Q2d 合并之后）；
  设计 `docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md`、计划 `docs/superpowers/plans/2026-10-11-q2e-asm-wizard.md`。
- 提交：`ca8f24d` 设计与计划 → T1 `4108573` 可选工段（闭环 / 复检段可不生成，主干、连线、trunkMatches、升级一张表）→ T2 `868655d` 中枢与阶段板拒没生成的段的动作（错误码 16）→
  T3 `1c3a73e` 新建 / 删除装配工位的方案层事务与选项目录 → T4 `668112d` 组合根那一跳（任一装配工位忙时拒、整份重装）→ T5 `f60c6ac` 向导模型与钩子 →
  T6 `fa22d36` 调机态第三页向导（截图 `docs/superpowers/screenshots/2026-10-11-q2e-wizard-step1.png` / `-step2.png`）→ T7 `a6b96d4` 组合根接线 → T8 `96f2127` 译文与术语。
- 入口：调机态**编辑器顶栏工位下拉旁**「＋ 新建装配工位」（有进行中的向导时写「装配向导：<名>」接着做）——计划写左栏，但调机态左栏工位清单让位；顶栏再加一颗按钮实测把窗口撑到 1648（见裁定）。
- 收尾：整分支评审两位新上下文（数据与运行时 / 界面），按对使用者的效果重定级：严重 2（有闭环没复检的全流程必回 NG；试跑只发「计算」不拍照）、重要 8（含「没变也整份重装」由次要升重要），
  修正一批 `e88b27a` 全部先红后绿；次要 11 条延后。
- 闸门：全目标干净重建 rc=0、0 警告 0 错误；全量两遍 2914/2914 ×2；i18n 已译 6382 / 未译 0 / 漏包 0；节点健康 nodes=8 PASS（e88b27a 之上，2026-10-11 18:16）。
- **全部裁定、评审修正与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q2e-rulings.md`**（含 PLC 新错误码 16 的说明）——Q16 交用户测时一并汇报。
- 人工验证要点（Q16 时）：调机态 → 编辑器顶栏「＋ 新建装配工位」→ 第 1 步建工位 → 第 2 步关闭环 / 挂卡槽 → 启动产线后第 3 步「全部开始」→ 第 4 步去训练 Mark、试跑 N 次 → 完成；
  main.cpp 里「标定键读盘」「通道只列能字读写的」只有编译与人工验证。
- 下一步：Q3 A 面（操作员那一面）；之后 Q4 … Q16 连续做，Q16 结束一次起软件给用户测。

## 000000000000000000. Q2d MERLIC 式编辑——条件的「默认」支、触发工位、群组——**全部完成（T1–T12 + 评审修正两批），本地合进 main，未推送**

- 工作树 `.claude/worktrees/q2d-merlic-edit`，分支 `worktree-q2d-merlic-edit`（从 main `023159f`，Q2c 合并之后）；
  设计 `docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md`、计划 `docs/superpowers/plans/2026-10-11-q2d-merlic-edit.md`、ADR 0010（文件格式版本按需写）。
- 提交：`698c736` 设计与计划 → T1 `b15a4ed` 默认支的数据与格式版本 → T2 `d3a2e10` 引擎 → T3 `56ca704` 体检 → T4 `c6ae7bd` 边结构的全部副本 →
  T5 `d1bbcf5` 编辑器两支 → T6 `da8e473` 工具流程画两支、工作区两个分支页签（截图 `docs/superpowers/screenshots/2026-10-11-q2d-else-branch.png`）→
  T7 `d2059cc` 内置工具「触发工位」→ T8 `3ace907` 触发工位的界面 → T9 `39d099f` 群组的数据与草稿编辑 →
  T10 `613ad5f` 群组在工具流程里（Ctrl+G / Ctrl+U，截图 `…-q2d-group.png`）→ T11 `d817c06` 群组在工作区里（截图 `…-q2d-group-ws.png`）→
  T12 `e725a03` 译文、术语、ADR 0010。
- 收尾：整分支评审切两位新上下文评审（引擎 / 数据 / 触发工位；界面），按对使用者的效果重定级：严重 2（目标忙时第二次软触发改写它正在等的件号与截止；
  上移 / 下移把默认支静默变成条件支）、重要 7、由次要升重要 3、次要延后十几条；修正两批全部先红后绿（`48c5f7e` 引擎与数据；`702a456` 界面）。
  顺带修掉 Q2b 两个工作区隐患（重建后同名旧页签被找到、露着时重建各排量矮），群组截图照出来的。
- 闸门：全目标干净重建 0 警告 0 错误（955 个编译单元）、全量两遍 2876/2876、i18n 6207 已译 / 0 未译 / 漏包 0、节点健康 PASS（8 个节点）。
- **全部裁定与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q2d-rulings.md`**（台账已随工作树删）——Q16 交用户测时一并汇报。
- Q2e 代码摸底已入库 `docs/superpowers/research/2026-10-11-q2e-code-survey.md`（新建工位没有入口、工艺模板只有引导贴装、平台只认 XYD、
  手眼标定与一键调优没有、试跑要开线、调机态只有两页）。
- 下一步：Q2e——新建装配工位 4 步向导（调机态里一页，不弹窗）；之后 Q3 … Q16 连续做，Q16 结束一次起软件给用户测。

## 00000000000000000. Q2c 模板制作页、训练统一入口、模板版本 / 回测、方案保护——**全部完成（T1–T12 + 评审修正三批），本地合进 main，未推送**

- 工作树 `.claude/worktrees/q2c-template-page`，分支 `worktree-q2c-template-page`（从 main `222d3c3`，Q2b 合并之后）；
  设计 `docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md`、计划 `docs/superpowers/plans/2026-10-11-q2c-template-page.md`。
- 提交：`d0ba4a5` 设计与计划 → T1 `2ca19cd` 参考图与建模输入同变先读盘 → T2 `fa465c9` 训练能力表与模板清单 → T3 `3e160e6` 条目读写 →
  T4 `daf3cfe` 模板版本库 → T5 `617f473` 模板候选 → T6 `506c936` 记录库里最近的生产图 → T7 `0169e64` 离线评估与回测作业 →
  T8 `7db2f05` 模板制作页控制器 → T9 `f02c30d` 模板制作页接入调机态（截图 `docs/superpowers/screenshots/2026-10-11-q2c-template-page.png`）→
  T10 `1dd5483` 训练统一入口（编辑器三颗按钮与卡片双击转模板页、负区域）→ T11 `033153c` 方案保护（口令锁，ADR 0009）→ T12 `5fd6402` 译文、术语。
- 收尾：整分支评审切两位新上下文评审（模板流水线逻辑 / 界面接线与方案保护），合并去重后按对使用者的效果重定级：严重 2（回测 / 撤回进行中换型把结果写进新配方；
  右栏编辑器在自己的信号里被同步删掉）、重要 23、次要 14 延后；修正轮三批全部先红后绿（`7da74b2` 换型作废在途结果、停止、异常兜底、未登记先登记、记训练人；
  `6c828f2` 模板数据正确性；`98775b7` 界面层与方案锁），界面层的几条另用变异补证（8/8 红）。
- 闸门：全目标干净重建 0 警告（947 个 .cpp）、全量两遍 2818/2818、i18n 6112 已译 / 0 未译 / 0 漏包、节点健康 PASS（8 个节点）。
- **全部裁定与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q2c-rulings.md`**（台账已随工作树删）——Q16 交用户测时一并汇报。
  延到后面的两项：界面线程读大图（选中 / 换来源读图、候选编 PNG、撤回读训练图、查记录库）→ Q3（生产态就地改模板要复用这个控制器）；BV「精定位预览」→ 精定位调参那一段。
- Q2d 代码摸底已入库 `docs/superpowers/research/2026-10-11-q2d-code-survey.md`（条件门的引擎规则与出口顺序、边结构的全部副本、跨工位触发的现有入口、工具流程排布与画法、
  群组能放的位置、新建装配工位的可复用件与五步导航、子进程界面台架怎么加场景）。
- 下一步：Q2d——条件「否则」路（照 MERLIC 条件 / 默认两路触发）、跨工位触发（「触发工位」节点）、群组（工具流程收成一摞）、新建装配工位 4 步向导；之后 Q3 … Q16 连续做，Q16 结束一次起软件给用户测。

## 0000000000000000. Q2b 检测工位 MERLIC 两栏编辑——**全部完成（T1–T7 + 评审修正 d094a3c），本地合进 main，未推送**

- 收尾：整分支评审（Opus）「修完再合」：严重 3（搜索拽回选中、记录流半截提交输入、卡片撑宽窗口）、重要 8、次要 11；修正轮 `d094a3c` 全部先红后绿；
  闸门：全目标 0 警告、全量两遍 2739/2739、i18n 0、节点健康 PASS。
- **全部裁定与延后的次要项入库 `docs/superpowers/specs/2026-10-11-quartz-q2b-rulings.md`**（台账已随工作树删）——Q16 交用户测时一并汇报。
- Q2c 代码摸底已入库 `docs/superpowers/research/2026-10-11-q2c-code-survey.md`（模板与训练现状、方案加密落点、条件「否则」路的两种做法、跨工位触发、群组、新建装配工位入口）。
- Q2c 定范围（下一节写）：模板制作页 + 训练统一入口 + 版本 / 回测 + 方案加密；群组、条件「否则」、跨工位触发、新建装配工位 4 步向导放 Q2d。

以下是评审前的原文（留作查因）：

- 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\q2b-inspection-editor`，分支 `worktree-q2b-inspection-editor`（从 main `23c1321`，Q2a 合并之后）。
  设计 `docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md`、计划 `docs/superpowers/plans/2026-10-11-q2b-inspection-editor.md`；
  台账 `.superpowers/sdd/2026-10-11-q2b-inspection-editor/progress.md`（git 忽略；有「Task N: complete」的不要重做，裁定都在里面）。
- 提交：T1 `979a4d5` 排布 / 直角连线 / 连线分类（纯函数）→ T2 `5b9d665` 插入计划与连接候选 → T3 `7d68df6` 编辑器写入口（插入 / 连接 / 断开 / 触发，一步撤销）→
  T4 `11015a8` 工具流程视图 + 工具库双击插入 → T5 `464099d` / `78ac4c3` 工具工作区（模型 + 部件）→ T6 `082ec38` 调机态按工位切版面（截图 `docs/superpowers/screenshots/2026-10-11-q2b-inspection-setup.png`）→
  `f1361a3` 修 PLC 握手用例的回复竞态（Q1 的用例偶发红 1/10）→ T7 `f695f3d` 译文 86 条、术语。
- 闸门（评审前）：全目标 0 警告；全量 2736 例；各段先红后绿或变异补证（T3–T6 实现先于界面用例，每段 5–6 处变异全红）。
- 挪出 Q2b 的（台账有裁定）：群组、条件「默认」路、跨工位触发、训练模式统一入口、方案加密、模板制作页、4 步向导 → Q2c；「MVApp 参数和结果」页签 → Q13。
- 下一步：评审报告存台账目录 → 修正轮（每条先红后绿）→ 全量两遍 + 节点健康 → 裁定入库 `docs/superpowers/specs/2026-10-11-quartz-q2b-rulings.md` → 退出工作树、本地 --no-ff 合进 main（不推送）→ 删工作树与分支 → Q2c。

## 000000000000000. Q2a 对位节点库、标定、检查器与阶段卡槽——**全部完成（T1–T12 + 评审修正 c0a5235），本地合进 main，未推送**

- 收尾（05:02）：T12 `b0bb41b`；整分支评审（Opus）结论「修完再合」：严重 1、重要 5、次要 11，按效果重新定级后次要 9 / 10 升重要；修正轮 `c0a5235` 把 1 严重 + 7 重要全部先红后绿修掉
  （位置改名 / 互换名字卡槽与记录工位跟着位置工位走、改挂法搬参数、检查器补偿节点页改补偿量、卡槽 NG 回 PLC 3 / 15、贴后质检不许挂目标位置、只记录卡槽按阶段上膛、位置表等忙时不重摆、往锁定卡槽拉线被拒）。
  闸门：全目标 0 警告、全量两遍 2712/2712、i18n 0、节点健康 27 节点 PASS。
- **全部裁定（62 条）与延后的次要项（8 条：7 闭环不取设置快照、8 主干升级不搬 precX/Y/D、11 记录工位定位参数能改、12 卡槽 NG 位置显示「没找到」、13 丢帧遍上膛、
  14 asmSafeDirName 保留名、15 第 0 相超时文案、17 检查器隐藏时也刷新）入库在 `docs/superpowers/specs/2026-10-11-quartz-q2a-rulings.md`**（台账目录已删）——Q16 交用户测时一并汇报。
- 合并后：工作树 `q2-align-bface` 与分支删掉；`.tmp_test/q2/` 删掉。下一步 Q2b：检测工位 MERLIC 式两栏（探索 4.4 节；调研 `docs/superpowers/research/2026-10-11-q2-survey-merlic-ui.md`、
  `…-q2-survey-inspection-editor.md`、`…-q2b-editor-code-map.md`；MERLIC 手册 zip `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`），新工作树从合并后的 main 开。

以下是 T12 进行中时的原文（留作查因）：

- 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface`，分支 `worktree-q2-align-bface`（从 main `50e0ad3`）。设计 `docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md`、
  计划 `docs/superpowers/plans/2026-10-11-q2a-align-node-library.md`；台账 `.superpowers/sdd/2026-10-11-q2a-align-node-library/progress.md`（git 忽略；有「Task N: complete」的不要重做，裁定都在里面）。
- 提交：T1 `5ddd784` 计算链纯函数 → T2 `a540e82` 补偿变体 → T3 `11dbe40` 五个计算工步 + 参数镜像 → T4 `cdf8e3d` 标定存储 v2（相机 × 用途）→ T5 `d23fbde` / `cada184` φ 与标定三节点 + 动作 6 →
  T6 `ae154e0` 握手第 0 相等加固 → T7 `95c462f` 胶囊与重放 → T8 `42bda50` / `ac47e63` 检查器 → T9 `76fe619` 拍照阶段 + 影响回复卡槽（错误码 15）→ T10 `19b324f` 只记录卡槽与记录工位 →
  T11 `d07c341` 阶段板卡槽区、节点结构锁、位置表两处（Q1 M10）。P2 闸门全量 2681/2681。
- T12 进行中：M6 内置工步显示串进 tools_en.ts（导出用例已加装配内置工具）、quartz_en.ts 新串（共 330 条，子代理在译）、CONTEXT.md 术语、ADR 0008、节点健康（演示方案 27 节点 PASS）；
  之后全量两遍 → 整分支评审（报告当场存台账目录）→ 一轮修正 → 退出工作树、本地 --no-ff 合进 main（不推送）→ 删工作树与分支 → 开 Q2b（检测工位 MERLIC 式两栏，探索 4.4 节）。
- 一次性文件在 `.tmp_test/q2/`（构建 / 跑用例脚本 build.py、run_tests.py），Q2a 收尾时删。

## 00000000000000. 当前任务：路线 Q2–Q16 连续开发（用户 10-11「直接从Q2开始开发到Q16不是Q10」）——**进行中：Q2 开工**

- 授权：用户 10-11 00:07「才Q1你就停了让我测一直开发到Q10再叫我测试」、00:10「直接从Q2开始开发到Q16不是Q10」。Q2–Q16 连续做，中间不停、不问、不叫用户测；
  只有破坏性 / 不可逆操作、推送远端、方案之外的重大方向改变才停。Q16 结束时一次起软件交用户测（记忆 feedback-develop-through-q16-before-testing）。
- 路线以桌面《机器视觉探索.md》第 6.2 节表格 + 第 9 节为准（Q2 对位节点库与 B 面 / Q3 A 面 / Q4 平台运动学 / Q5 easyTouch / Q6 精度体检 / Q7 复检与 EWMA /
  Q8 机台示意 / Q9 机械手 / Q10 多相机与随动 / Q11 运动输出适配器 / Q12 性能 PoC / Q13 运行时与流程集成 / Q14 操作员界面设计器 / Q15 通讯插件 / Q16 工具库对照补齐）；决策 D1–D15 已定（第 8 节）。
- 做法（照 Q1）：每个 Q 一个工作树（EnterWorktree，从当时的 main 开）→ 设计 `docs/superpowers/specs/` + 计划 `docs/superpowers/plans/` → 测试先行逐项做（台账在工作树 `.superpowers/sdd/<计划>/progress.md`）→
  闸门（全目标 0 警告、全量两遍、节点健康）→ 整分支评审（子代理，报告当场存进台账目录）→ 一轮修正 → DEVLOG / HANDOFF → 退出工作树、本地 --no-ff 合进 main（同 Q1 用户的选择，不推送）→ 删工作树与分支 → 下一个 Q。
- Q1 旧工作树已注销、分支已删（`.claude/worktrees/q1-assembly-engine` 下只剩一个被编辑器占着的空目录，之后再删）。
- 下一步：开 Q2 工作树，读 Q1 遗留（台账裁定在 DEVLOG 10-10 23:31 与上一节；延后的 Minor：M1 运动握手第 0 相、M4 标定按位置名存等，Q2 / Q4 / Q10 相关的顺手处理）。

## 0000000000000. 当前任务：Q1 装配工艺引擎底座（用户 10-10「直接调用 skill 按照顺序全做……我只手动验证最终版本」）——**P1–P6 + 评审修正全部完成，等用户手动验证**

- 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\q1-assembly-engine`，分支 `worktree-q1-assembly-engine`（从 main `f794b73`）。
- 设计 `docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md`；计划 `docs/superpowers/plans/2026-10-10-q1-assembly-engine.md`（15 个任务、P1–P6）；
  台账 `.superpowers/sdd/2026-10-10-q1-assembly-engine/progress.md`（git 忽略；有「Task N: complete」行的任务已完成，不要重做）。术语 `CONTEXT.md`，取舍 `docs/adr/0001`–`0007`。
- 用户 10-10 对 Q1 方案的答复：随动安装放 Q10；四条建议照做；性能闸门进 Q1 验收（同一组输入经旧 AlignEngine 那串函数与经节点各跑 1000 次，正式版每次触发多出 ≤ 1 ms 或节拍 2%）。
- 进度：**P1 模型 ✅**——Task 1 `d634dbc` 装配工位定义 / Task 2 `f7c0b07` 主干生成与位置工位增删 / Task 3 `59bd8c4` 引擎变量与标定存取；
  P1 闸门：全目标构建 0 错误 0 警告、全量两遍各 2549 例 0 失败（4 例按环境跳过）、翻译补 81 条（未译 0）。
  **P2 引擎 ✅**——Task 4 `7fa56d0` 运行器两个钩子 + 装配工位节拍帧源 Tick / Task 5 `de7d06a` 运行时、工步追踪、动作门控（真条件插件）；
  P2 闸门：全目标 0 警告、全量两遍各 2564 例 0 失败、翻译补 5 条。裁定记在台账「## Rulings」。
  **P3 触发与运动 ✅**——Task 6 `c9dd6ae` 运动输出适配器（仿真平台 / PLC 四相握手 / 编解码）/ Task 7 `682f0e4` 触发中枢 + PLC 命令字握手；
  P3 闸门：全目标 0 警告、全量两遍各 2578 例 0 失败、翻译补 16 条。
  **P4 主干工步 ✅**——Task 8 `72942fb` 计算核心（按 FACO 顺序；N = 1 用角度、2–5 solveAlign、6–8 刚体）/ Task 9 `bfe93a4` 拍照 / 计算 / 闭环（复合节点）/ 复检四个内置工步 + 注册；
  像素级全流程 N = 1 / 2 / 4 带噪声三轮内收敛、复检残差 < 0.005 mm。P4 闸门：全目标 0 警告、全量两遍各 2595 例 0 失败、翻译补 21 条。
  **P5 比对、组合根与性能 ✅**——Task 10 + 11 `5879db6`（与 AlignEngine FACO 逐位比对 N = 2 / 4 四个量全 ==；AssemblyAssembler 组合根 + 虚拟场景 AsmSceneRenderer；
  图像级端到端 N = 1 / 2 / 4：真实残差 0.00008 / 0.0013 / 0.0006 mm，N = 1 角度 0.022°（单点只有模板角，裁定放到 0.1°）；FakePlc Modbus 一轮）/
  Task 12 `5bad47d`（`quartz_asm_bench`，Release：框架开销 55 μs ≤ 1000 μs 通过；发现运行器软触发空闲 msleep(5) 让随机触发平均多等 2.9 ms，老行为、Q1 不改，报告 `docs/reference/q1-assembly-bench.md`）。
  P5 闸门：全目标 0 警告、全量两遍各 2600 例 0 失败、翻译补 17 条。
  **P6 界面与演示 ✅**——Task 13 `b463b57`（阶段板 + 动作条 + 工步追踪，调机态装配工位换掉编辑器的图像格 / 画布格；编辑器装配主干结构锁；main 接装配钩子）/
  Task 14 `f9e4014`（拍照位置表：增删 1–16、随动灰（Q10）、停手 0.8 s 生效经组合根改表 + 全量重装；改表记审计）/
  Task 15 `f1c5d64`（演示方案 `recipes/demo_assembly.json`，生成器用例写出、逐字比对；演示一轮全流程闭环 2 次、真实残差 0.0014 mm；动作条加「产线停着」）。
  实机截图两张核过（`.tmp_test/q1/shot_board*.png`，收尾时随 .tmp_test/q1 删）；节点健康（演示方案无头 20 帧）19 节点全过。
  **整分支评审 ✅**（Opus 只读子代理，f794b73..f1c5d64）→ With fixes：2 Critical、4 Important、11 Minor。一轮修正 `19f8145`（18 处先红后绿）：
  C1 编辑区试跑 / 单跑 / 自动重跑 / 模板设置窗口会拿生产运行时让平台真动 → 两个入口拦下 + 工步核生产轮次（线程标记按运行时实例编号）；
  C2 门被改 / 头节点被停用时中枢照回 OK + 零轴位 → 中枢核该跑的工步与轴位、门与拍照用途锁定（节点 extra「lockedParams」）、主干一律启用；
  I1 PLC 握手（停机不回 4 / 12、遗留命令字重放）→ 起轮询第一拍清状态块或回 4 / 12、拆工位「不接新命令 → 中止 → 等收尾 → 停轮询」；
  I2 换品种被改表写回旧值 / PLC 换的不进方案 → 改表只交位置行、换品种走中枢 + 品种出口写回方案并记审计；I3 改表后跳回第一个工位 → 留在装配工位、编排进 applyAssemblyTable；
  I4 对位与装配同方案共存用例 → 裁定不补（现场混用同一相机前先补，记入 Q2 前置）。11 条 Minor 记台账「Final: minor (deferred)」（M1 运动握手第 0 相、M4 标定按位置名存等）。
  闸门：全目标 0 警告、全量两遍各 2626 例 0 失败（4 跳过）、节点健康 19 节点 PASS、译文补 14 条（未译 0）。
- **10-11 00:0x 用户选「1. 在本地合并回 main」→ 已合入 main `85dd8b1`（--no-ff；合并后源码树哈希 4f14eb4 与分支一致，即跑过三遍全量的那棵树），未推送。**
  台账里 53 条裁定、11 条延后的 Minor 已在 10-10 23:5x 的最终报告里逐条列给用户（台账目录按流程已删；要点见 DEVLOG 23:31 条与本节）。
- 下一步：① 等用户验证反馈（演示在工作树 Debug 版里跑，进程是用户自己在用的，别关）；有问题直接在 main 上修。
  ② 用户关掉验证程序后：删工作树 `.claude/worktrees/q1-assembly-engine`（含几 GB 构建）与分支 `worktree-q1-assembly-engine`（已合并，`git branch -d` 即可；工作树被 git 锁着，先 `git worktree unlock`）。
  ③ 主工作区的 `build/` 还是合并前编的：用户平时那份程序要重编一次才带 Q1（全目标 `cmake --build build --config Debug --parallel`，编之前确认用户没在跑主工作区的 quartz.exe）。
  ④ 推送 origin/main 要用户点头再做。
  评审之后的已知遗留：N = 1 单点角度只到 0.022°（裁定放到 0.1°，要等 Q2 精定位）；运行器空闲 msleep(5) 让随机触发平均多等 2.9 ms（Q1 不改）。
- 演示怎么看：`build\Debug\quartz.exe --solution <仓库>\recipes\demo_assembly.json`（或开机后换型到「装配演示」）→ 顶栏「调机」→ 顶栏「启动」→ 阶段板上点「全流程」。
  场景图 / 参考图在配方根 `demo_assembly/scene/`，引擎变量与标定在 `assembly/演示装配/`，都是打开时画、跑时写的。
- 虚拟场景的约定（Task 9–11 共用）：目标 Mark 固定在世界、对象 Mark 随平台走，对好时两者重合（套环式 Mark：目标是环、对象是环心的点），所以全流程里「拍目标」每轮都能拍。
- 约束：回复一律简体中文；不碰用户 `build/Debug/recipes`；一次性文件放 `.tmp_test/q1/`；DEVLOG 时间先取 `date` 再写（19:33 / 19:45 两条曾估错时间，已按提交时间改正）。

## 000000000000. 当前任务：《机器视觉探索》改造方案定稿 + 效果原型第 7 版（用户 10-10「按你的想法来然后做成url给我看」）——**方案定稿、原型已发布；代码未动，下一步 Q1**

### 1. 任务与授权
- 对标凌云光 VisionAssembly Pro（装配闭环）与 MERLIC 26.03（交互、运行时、界面）改造 Quartz。用户 10-10 先后纠正「探索改造不要拘于已有的东西」「还有merlic你没写进去」，之后说「按你的想法来」，待定决策全部按推荐定。
- 遗留三处修复（WorkerHost 停机投递闸、DisplayWorker 说明、相机插件用例临时目录）：用户选「移到最新 main 的新分支」+「推送、开 PR 并合并」→ PR #21 已合（5e8db5d）；工作树已清理，只剩主工作树。

### 2. 已完成
- 桌面《机器视觉探索.md》：路线 Q1–Q16 + 并行「BV 兼容模式」；BV 只当兼容模式与可复用资产；决策 D1–D15 全部已定（停点在 Q1、Q2、Q9、Q13 结束时）。
- MERLIC 状态机与写入权限按本机 26.03 中文手册订正（文档 1.2 节、Q13、Q14、9.8 节，修订要点第 21 条）。
- 效果原型第 7 版：<https://claude.ai/artifact/SnVLGzxtpdY91NtfuX3akA>（锚点 #overview #runtime #wizard #designer #robot #inspection-canvas 等）。
- 用户 10-10「这个也要改成merlic那种免连线的」→ 选「照 MERLIC 两栏」：检测工位改成工具流程（自动排布、系统画箭头）+ 工具工作区（连接器上「连接至…」选连接）；D1 改为全部免连线（文档 4.4 节、5.3 节第 7 条）。用户又说第 6 版「跟merlic的教学视频界面不一样」→ 第 7 版按 MERLIC 手册截图与教程视频帧重做（左栏工具流程 + 工具库，右边工具工作区）。
- 用户 10-10 16:05 看了第 7 版：「可以就按这个方式走」——检测工位照 MERLIC 真实界面这个方向已认可。

### 3. 未完成 / 要用户知道
- Q1 装配工艺引擎底座（Stage & Slots）还没出实施方案。
- 节点健康闸门要的桌面图包 21.rar 需重新解压（缺图时 check_node_health.ps1 报 FAIL，与代码无关）。
- 主检出的 Debug 构建是旧的，要重编才看得到 P2 与 PR #21 的修复。
- 10-10 16:05 用户同意后已清理：%TEMP% 下旧 `quartz_tests-*` 目录 2693 个全删（约 123 MB，0 失败）；已合并的本地分支 26 个全删（名单与提交号记在 DEVLOG，可按提交号恢复）。未合并的 `claude/zen-kowalevski-feae77`（09-07 整数缩放吸附）保留。
- 本交接与 DEVLOG 提交在本地分支 `handoff-1010`（main 只走 PR 合并，所以没直接提交到 main；主检出仍在 main，这两个文件在工作区显示为已修改），推送、开 PR、合并待用户答复。
- TestNodeSetupController「坏文件原子替换」10-07 全量偶发红过 1 次（MD5 不等），之后未复现；再现时抓日志。

### 4. 关键文件
- `C:\Users\XL\Desktop\机器视觉探索.md`：方案主文档。第 9 节为准；6.2 节路线；第 8 节决策；9.1 节新引擎；9.8 节 MERLIC 对标。
- `C:\Users\XL\Desktop\机器视觉探索.原稿.md`：Gemini 原稿，只读参考。
- 原型源文件在会话 scratchpad，可能被清；要改先用 Artifact read 读链接，再按 url 发布。

### 5. 下次会话
1. 读桌面文档第 9 节（尤其 9.1）、6.2 节 Q1 行、第 5 节架构；
2. 按 plan-first 出 Q1 实施方案：模块划分、主干节点清单草图（先给草图，用户确认后才写代码）、执行黑板与触发源接口、闸门（全目标构建 0 告警、全量 0 失败、节点健康）；
3. 从最新 main 建分支，第一条命令 `cmake --preset vs2026`，全目标构建 `cmake --build --preset debug`（不带 --target）。

## 00000000000. 当前任务：设备窗口改了就生效 + 浅色画布（用户 10-04「相机界面改了不实时生效，主题是白色的时候画布也要变成白色」）——**做完，随 PR 合进 main（含浅色图像区）**

### 1. 任务与授权
- 用户截图：相机页增益新值 5、相机当前 2.01（要点「应用」才写）；浅色主题下节点画布仍是深色。方案 A（相机页即时生效 + 画布跟主题）+ B（工位页也自动应用），用户「先做A然后做B」。

### 2. 已完成（本地提交，未推送）
- [x] `DeviceFeatureModel::planFeatureEdit`：没变 / 即时 / 只写方案（相机没开）/ 结构 / 非法，纯逻辑 + 用例。
- [x] 相机页删「应用」：即时参数停手 0.3 s 或回车写相机并回读；结构参数停手 1.5 s 合并重装、恢复预览；非法退回标红；关窗 / 换相机先落盘；「读取相机」保留。
- [x] 工位页删「应用」：任一格改动停手 1.5 s → 校验 → 写方案 → 重装。
- [x] 画布令牌 `colorCanvasBg / colorCanvasLine`（深 #0B0D12 / #2A3140，浅 #EDF0F4 / #BAC3CF），卡片 1 px 描边；对比度用例。
- [x] 夹具 `QUARTZ_DEV_SETCELL=<行首文字>|<值>[@ms]`（表格行第一个数值框 setValue + editingFinished）。
- [x] 全量 1770 通过、0 警告；实机三项都截图验证（海康 DA4634385 已能打开——现场网络已通，上节「0x80000206」那条不再挡）。

### 3. 未完成 / 要用户知道
- [x] 浅色主题图像区变浅（用户 23:01「要变浅」）：`colorImageBg` 浅色 #DAE0E6；`colorImageEdge` 图边描边、`colorPortStroke` 端口描边；HalconView 切主题实时换底色（set_window_param）、图边 XLD、编辑区域按图裁、预览黑衬边；GL 图边按像素角约定、底衬 alpha 230。评审 5 条全修。
- [x] 用户 23:01 已授权「改完后推送、开 PR 并合并」→ 两个提交一起推 `ui-device-live`、开 PR、合进 main。合并后用户 pull，我重编主仓库 Debug（备份 + 核 default.json 哈希）。
- [ ] 已知遗留（不在本次范围）：PhotometricTool.cpp:89-101 只判 IsInitialized，「没要的输出」是 0 对象图却照样写进结果表（评审发现，另开）。

### 4. 关键文件
- `src/09界面/设备页/DeviceFeatureModel.cpp`（planFeatureEdit）
- `src/09界面/设备页/DeviceWindow.cpp`（onFeatureEdited / flushFeatureEdits / flushStructural / m_pStationTimer）
- `src/09界面/主题/Theme.cpp`、`src/09界面/编辑器/FlowCanvas.cpp`、`src/09界面/编辑器/NodeItem.cpp`
- `src/09界面/运行画面/HalconView.cpp`（applyThemeBackground / redraw 图边与衬边）、`src/09界面/运行画面/ViewGeometry.cpp`（overlayLabelBacking）、`src/09界面/图像视图/GlImageView.cpp`

### 5. 新题：BetterVision 工艺拆解（用户 10-04 23:40）
- 原话：「读取 E:\DevelopmentTools\参考软件\BetterVision 将其中的对位，拾取，等工艺拆分出来用我们的项目流程来实现」。
- BetterVision 是第三方 MFC 视觉对位系统（VisionASM10 约 19 MB 源码：XYD/UVW 等平台对位、拾取、点胶、折弯检测、焊接、标定、PLC 命令协议）。
- [x] 抽样调研（7 路 + 汇总）做完，设计输入发给用户（scratchpad「BetterVision工艺拆解_设计输入.md」，13 种工艺 / 13 个共性积木 / 方案 A·B·C / 分期 / 12 个待定问题）。
- [x] 用户 10-05 四条裁定（memory: bettervision-replica-decisions）：①「详细读完所有代码了解他的工作原理复刻」；②**视觉下发目标轴位**（FAAL / FCLB 式，改写 09-13 纯视觉裁定，仍由 PLC 执行运动）；③ P1 平台 XYD；④ PLC 协议兼容 BetterVision。
- [x] **全量精读完成**（e88889b）：10 章规格 + 77 份笔记在 `docs/reference/bettervision/`，有逻辑函数覆盖 8218/8218；notes/_tmp 的 BV 源码副本 .gitignore 不入库。
- [x] 用户 10-05 05:5x 四条（memory: bettervision-replica-decisions 第 5–8 条）：P1 按「C++ 对位引擎 + 位置工位做定位」分 P1-1…P1-6 连续做完；缺陷按 10 章 §4.1 八条原则；PLC 基恩士 65/62 + 三菱 34/36/64 双字分体 + 合帧；文档入库。
- [ ] **P1 进行中**（计划 `docs/superpowers/plans/2026-10-05-bv-align-p1.md`，落点依据是 5 份 Quartz 集成调研，在 scratchpad qz_survey_*.md）：P1-1 数学库 ✅ `496e473`（67 例）→ P1-2 协议 ✅ `b6a5306`（golden G1–G6 逐字节、全量 1953）→ P1-3 配置导入 ✅ `0b1c483`（真实 BV 样例整套导入通过、全量 2005）→ P1-4 引擎 ✅ `b300abd`（L3 闭环满载 10 轮 0 偶发、全量 2109）→ P1-5a BV 粗定位节点 ✅（隔离工作树分支 bv-p1-5a `1edd589`，合并 `08779c6`）→ P1-6a 对位界面（不依赖引擎）✅（分支 bv-p1-6a `da35889`，合并 `12014ca`）→ 夹具换行修复 `c0e21ef`（合并后全量 2150）→ P1-5b 位置接入 ✅ `0f25672` → P1-6b 界面接线 ✅ `37145d8` → 评审 3 Major + 12 Minor 全修 ✅ `242a51f`（全量 2173 两遍）→ 实机截图核对（导入本机 BV 样例、对位窗口五页）✅ → **P1 收尾文档** `docs/reference/bettervision/P1-收尾.md`（交付表、潜在 Bug 清单 B1–B13、Error & Rescue Map、401 个新用例、上现场缺的材料）。
- [x] 用户 10-06 四条：推送 / 开 PR / 合并（先做按品种切模板）；运行数据保持全局；对位随产线起停；按品种切模板现在做 → P1-7 `74ebee7` + 评审 `00ee18b`（核 BV 源码：拍照族本来就照 BV 照常拍，缓存上限缺省 8）+ FCLB 照 BV 先走位后失败 `f4985c8`（全量 2185 两遍）→ 推送并开 PR #19（https://github.com/rhine311014/Quartz/pull/19）合并。
- [ ] 仍待用户：QU-15 界面改补偿值不切补偿号（现按不切）、R-001 H 拟合验收线 5e-4 mm；品种模板目前只能经 BV 导入写入，没有界面编辑某个品种的模板（P2 候选）
- [ ] 合并后：用户 pull，主仓库重编 Debug（备份 recipes / config / data / logs + 核 default.json 哈希；新插件 quartz_tool_bvroughlocate 要随全目标构建产出） → P1-4 引擎 → P1-5 BV101 节点 → P1-6 界面。每段：实现 → 三视角评审 → 修 → 全目标构建 + 全量测试闸门 → 本地提交（显式路径）。推送 / PR 等全部做完再问用户。
- [ ] ~~全量精读工作流在跑~~（已完成，见上）（run wf_da63000c-db8）：76 个分片（manifest 在 scratchpad bv_manifest2.json：全部 .cpp/.h + CBBInclude + Include sv* 头 + Bin/x64 运行配置样例与日志；7 个未编译的 .cpp 标 dead），每片笔记写 `docs/reference/bettervision/notes/<id>.md`；覆盖率机检 → 缺口补读 → 8 章规格（02–09）→ 01 总览 + 10 复刻规格与缺陷清单 + README，都在 `docs/reference/bettervision/`。
- [ ] 精读完成后：给用户看规格摘要 + 基于规格的落地方案（之前的 A/B/C 要按规格重评），**方案确认前不写代码**；docs 是否提交进仓库也要问。
- [ ] 主仓库重编 Debug 待用户 pull PR #18（`git -C E:/DevelopmentTools/Quartz pull --ff-only`），我负责备份 + 核 default.json 哈希。

## 0000000000. 当前任务：相机加入方案即绑定工位（用户 10-04 20:14「相机加入方案显示未装配」）——**做完，已随 PR 合进 main**

### 1. 任务与授权
- 根因：装配器按工位建相机，没绑到本机相机来源工位的相机不打开；用户方案 aa_corner.json 的工位1 是文件夹来源。方案 A 20:17 确认。

### 2. 已完成（本地提交，未推送）
- [x] 纯逻辑 + TDD（TestDeviceModels 五条）；设备窗口加入即绑定、失败自动退回、不再问「现在重建？」；未装配原因；海康打不开提示按错误码；`solutionEdited` 接上参数刷新。
- [x] 实机：打不开那条路（0x80000206）验证了退回与恢复。

### 3. 未完成 / 要用户知道
- [x] 用户 21:41「推送、开 PR 并合并」→ 推 `ui-camera-bind`、开 PR、合进 main（合并前远端 main 仍是 `87fb091`、落后 0；仓库没有 CI）。合并后用户 pull，我重编主仓库 Debug（备份 + 核 default.json 哈希）。
- [ ] **现场网络**：本机打开 DA4634385 报 0x80000206（MV_E_NETER），相机 IP 与网卡不在一个网段——这就是相机块 C0/C1/C7 一直在等的网卡 192.168.99.250/24。网络配好之前这台相机绑哪个工位都打不开（现在会自动退回、说清原因）。
- [ ] 相机能打开的那条路没在实机走过（逻辑有用例，重装走的是工位页「应用」同一个钩子）。

### 4. 关键文件
- `src/09界面/设备页/StationBindingModel.cpp`（bindChoicesOf / bindCameraToStation / undoBindCamera / cameraIdleReason）
- `src/09界面/设备页/DeviceWindow.cpp`（onAddFoundCamera / rebuildWith / refreshCameraList）
- `src/10应用/main.cpp`（devHooks.fnRebuild / fnRunning / solutionEdited 接线）

## 000000000. 当前任务：删除「应用到运行」，改了就生效（用户 10-04 19:12）——**做完，已随 PR 合进 main**

### 1. 任务与授权
- 用户原话：「添加节点后要应用到运行才能改参数，改成拖到节点图后直接可以编辑，其他家都是这么做的，删除应用到运行按钮」。
- 方案 A 用户 19:27 确认：画布改了就写进方案；运行跟上——产线停着等「启动」、在跑时停手 1.5 s 自动重装、切回生产当场。
  记忆已加 feedback-no-apply-button-edit-live。

### 2. 已完成（分支 `ui-apply-live`，本地提交，未推送）
- [x] 原工作树 `.claude/worktrees/ui-template-wizard` 目录被清空（合并后自动清理），19:27 在原位置 `git worktree add -b ui-apply-live origin/main` 重建，`cmake --preset vs2026` 全量编过。
- [x] AL1 `c1994fa`：syncKind / replaceLayout / 删节点拍有效参数（TDD 三条先红后绿）。
- [x] AL2：编辑器自动同步 + 运行跟上 + 删按钮 / 确认框 / 弹框 + main.cpp 三处接线 + 文字 + 英文 18 条 + 夹具 `QUARTZ_DEV_ADD_NODE` + README / DEVLOG。
- [x] 实机四个场景都过（见 DEVLOG 10-04 19:55）。

### 3. 未完成
- [x] 用户 19:59「推送、开 PR 并合并」→ 推 `ui-apply-live`、开 PR、合进 main（合并前远端 main 仍是 `50f122c`、落后 0；仓库没有 CI）。
- [ ] 合进 main 后：用户主仓库 `git -C E:/DevelopmentTools/Quartz pull --ff-only`，我重编主仓库 Debug（先备份 recipes / config / data / logs，核 default.json 哈希）。
- [ ] 没在实机走过：写不进方案的那条路（校验不过 / 降权）出现三选一「再试一次」；产线在跑时自动重装失败的弹框。
- [ ] 遗留（本轮没改）：标定保存后重装（main.cpp 标定那段）仍无条件 assembleAndStart——停着的产线会被拉起来，与这次修掉的「应用」同一个毛病。

### 4. 关键文件
- `src/09界面/编辑器/FlowEditController.cpp`：「改了就生效」一节（`scheduleSync` / `applyTopology` / `rebuildRuntime` / `flushRuntimeBeforeStart` / `settleRuntimeOnLeave`）。
- `src/10应用/main.cpp`：`editor.setApplyTopology`（保持运行态）、`window.setRunControl` 启动回调（先 `flushRuntimeBeforeStart`）、切生产态（`settleRuntimeOnLeave`）、换型装配（`markRuntimeRebuilt`）、夹具 `QUARTZ_DEV_ADD_NODE`。

### 5. 下次会话
先确认用户主仓库已 pull 到这次的合并提交，再重编主仓库 Debug 让他看（拖一个节点进画布，右栏当场有参数，顶栏没有「应用到运行」）。

## 00000000. 当前任务：训练 / 掩模在主界面就地做（用户 09-30 22:38）——**做完，已随 PR 合进 main**

### 1. 任务与授权
- 用户原话：「点训练有弹出面板了，不用弹出了，后面都用这种模式」（截图：主界面框选好用；点属性面板「训练」仍弹节点设置窗口）。
- 方案 A 用户 22:52 确认：训练 / 编辑掩模 / 编辑负区域 / 双击画布卡片都在主界面就地做；「模板设置」按钮保留为唯一开窗口的入口（多模板清单、判定规则、换图在那里）；
  顺带补多模板同步（主界面改的是平键，算子多模板时只读清单）。记忆已更新（template-setup-separate-window 第 4 条）。

### 2. 已完成（分支 `ui-inline-train`，本地提交，未推送）
- [x] 纯逻辑 TDD：`TemplateList::inlineTemplateTarget` / `mirrorFlatJson`（两条用例先红后绿）；`NodeSetupController::templateFilePart`，掩模 / 负区域文件名带模板名（先红后绿，修老缺陷：两份模板的掩模原来写进同一个文件）。
- [x] 编辑器：`trainInline` / `beginInlineRegion` / `onRegionSessionFinished` / `onNodeCardActivated` / `imageBusy` / `resolveInlineTemplate` / `syncTemplateList`；
  预览条 `setRoiToolsLocked`；`runLocal` 加结论前缀参数；`nodeSetupRequested` 信号与 main.cpp ① 那条接线删除。
- [x] Debug 夹具 `QUARTZ_DEV_ACTIVATE_CARD=<节点>`（9 s 双击画布卡片）。
- [x] 全目标 Debug 0 警告；全量 1760 例 0 失败；英文 15 条补齐（未译 0）；README / DEVLOG。
- [x] 实机截图（工作树 build/Debug/recipes/default.json 的多模板节点「轮廓匹配」，夹具跑完配方已还原）：训练无弹窗、参考图 `轮廓匹配.模板2.ref.png`、trainRequest 21→22；
  掩模「新图形 → 加入 → 完成」存 `轮廓匹配.模板2.mask.hobj`、清单只有「模板2」多了 maskFile、随后自动重跑；无参考图点编辑掩模顶栏红字；双击未建模卡片进拖框态。

### 3. 未完成
- [x] 用户 23:26「推送、开 PR 并合并」→ 推 `ui-inline-train`、开 PR、合进 main（合并前远端 main 仍是 `53ee057`、落后 0；仓库没有 CI）。
- [ ] 合进 main 后：用户在主仓库 `git -C E:/DevelopmentTools/Quartz pull --ff-only`，我重编主仓库 Debug（先备份 recipes / config / data / logs，核 default.json 哈希不变）。
- [ ] 没在实机上走过：训练失败那一支（顶栏红字）、多模板「认不出是哪一份」的拒绝提示（有单元用例）、生产态（生产态没有属性面板，入口仍是「模板设置」窗口）。
- [ ] 遗留（本轮未改）：属性面板直接改多模板节点的模型区 / 掩模路径，主界面不镜像回清单，要等下次开「模板设置」窗口按参考图认出来再同步——之前就这样。

### 4. 关键文件
- `src/09界面/编辑器/FlowEditController.cpp`：「训练 / 编辑掩模 / 编辑负区域 / 双击卡片在主界面就地做」一节（`onRoiCancelClicked` 之后）。
- `src/09界面/节点设置/TemplateList.h/.cpp`：主界面改模板的两个纯函数；`src/tests/TestTemplateList.cpp` 末尾两条用例。
- `src/09界面/节点设置/NodeSetupController.cpp`：`templateFilePart()`、`onRegionFinish` 文件名；`src/tests/TestNodeSetupController.cpp` 末尾一条用例。

### 5. 下次会话
先确认用户主仓库已 pull 到这次的合并提交，再重编主仓库 Debug 让他看（训练在属性面板「模型」组；掩模 / 负区域在「专家」档）。

## 0000000. 当前任务：大图框选 ROI + 图像变小 + 版面晃（用户 09-30 18:44）——**F1 + F2 + 方案 G 做完，已随 PR #14 合进 main**

### 1. 任务与授权
- 用户原话：「在图上编辑不再弹出这个框，在我红色标注的地方像猫头鹰一样增加框选功能；还有现在运行图像 UI 界面会变化，按理说不应该变化，一直运行图像会变小」。
  方案 A（F1 修两个显示问题 → F2 大图框选，复用 NodeSetupController 的 ROI 链）用户 19:04 确认。猫头鹰程序文件已不在本机（只剩日志），工具条没对照。

### 2. 已完成
- [x] **F1 `bf4f373`**：图像变小是 resize **棘轮**（resizeRect 逻辑像素不 +1 → snapRect 物理像素重新定档，差百万分之几就 ceil 进位掉一档，变宽回不去）；
  新纯函数 `ViewGeometry::resizeSnapped`（按旧物理宽读回档位、以视图正中那列像素为锚点平移整数屏幕像素），TDD 先红后绿。
  版面晃：编辑区顶栏提示 / 预览标题改 ElidedChip，提示顶替弹簧住在工位下拉与按钮之间。夹具 `QUARTZ_DEV_RUNONLY`。
- [x] **F2 `2e92b6f`**：预览条**框选条**（标题行下、常驻）+ 属性面板「在图上编辑」都改在主界面大图上框，不弹窗；审计 ROI 值记 JSON（`auditValueText`）。
- [x] **方案 G（本提交）**：用户 20:15 拿主仓库旧程序没看到（分支没合，**这件事汇报时要先说**，见记忆 feedback-say-where-change-is-visible）；
  查猫头鹰官网教程视频后照它改：工具并进预览标题行「数值框 ｜ − % + 适应 ｜ ◇ ROI ▾ ｜ 完成 取消」，按下 ROI **在图上拖出新框**，
  **松手就生效**（用户选 A）：每次松手 / 改数字写入，「取消」退回开始前，被打断只收起不退回。纯函数 `roiFromDrag / roiFields / roiFromFields` 有用例。

### 3. 未完成
- [x] 用户 21:06「推送、开 PR 并合并」→ 推 `ui-roi-inline`、开 PR #14、合进 main。用户要在主仓库 `git -C E:/DevelopmentTools/Quartz pull --ff-only` 后我再重编 Debug。
- [ ] 用户实机试框选（主仓库要 pull + 重编才看得到）。夹具已验证：拖出新框写入 + 审计 JSON、「取消」退回；**数值框改数**与**斑点切形状**两路没在实机上走过。
- [ ] 相机块 C0 / C1 / C7 仍等网口与 GenICamTL（第 00000 节）。

### 4. 关键文件
- `src/09界面/运行画面/ViewGeometry.cpp`：`resizeSnapped`；`HalconView.cpp` resizeEvent 改用它
- `src/09界面/编辑器/PreviewStrip.cpp`：框选条（`setRoiBarEnabled / setRoiTools / setRoiToolEditing`，确定 / 取消改由框选条出）
- `src/09界面/编辑器/FlowEditController.cpp`：`refreshRoiTools / onRoiToolClicked / beginInlineRoiEdit / cancelImageEdits / showPanelNode`，控制器钩子在构造函数里
- `src/01视觉内核/Solution.cpp`：`auditValueText`

### 5. 下次会话
先确认用户主仓库已 pull 到 PR #14 的合并提交并重编；问实机框选好不好用（数值框改数、斑点切形状两路要他试）。截图夹具：`QUARTZ_DEV_SELECT=卡尺`（要配 `QUARTZ_DEV_TRIAL=1` 才生效）+ `QUARTZ_DEV_CLICK=启动,◇ 量测矩形,确定`，
方案 `build/Debug/recipes/grid_demo.json`（模拟相机：不先「启动」就没帧、图是黑的）。

## 000000. 当前任务：调机界面改版（用户 09-30 效果图）——**P1 + P2 做完，已随 PR #13 合进 main**

### 1. 任务与授权
- 用户 09-30 15:2x 发两张图（现状 + 效果图）：「改成我说的这样旧的看你要不要保留，后期在运行生产界面要能直接改模板」。
  效果图：左栏 判定块（-- / 件号 / 耗时）+ 五步 ①–⑤ 在上、工具页在下；中间 图像显示在上、节点画布在下；右栏属性页通高。
- 方案页（私有）https://claude.ai/artifact/G6CMvPancD4MeiMdC6nJkj ；用户 16:20「可以」= P1a → P1b → P2 连续做，本地提交含在内，**推送 / 开 PR / 合并另问**。

### 2. 已完成
- [x] **P1 `a1b65d0`**：版面按效果图（`RunWindow::applyPanels` 调机分支，行数常量 kVerdictRows=2 / kNavRows=3 / kImageRows=4 + static_assert）；
  底带拆掉——流程清单进右栏页签第三页「流程」（`FlowEditController::setPanelsDetached` 自己装，`flowListWidget()` 删除），预览条挪成中央大图（只换格子）；
  五步导航改最小宽撑满左栏。P1b 修原有缺陷：编辑区顶栏换工位不回写左栏（判定块 / 五步 / 顶栏工位认旧工位）→ `stationSwitched` + `onEditorStationSwitched`，
  RED/GREEN 实机截图验证。顺带修 `shot_setup.ps1` 的 `New-Item -Force`（会抹掉用户注册表设置）。全量 1753 例 0 失败、0 警告。
- [x] **P2（本提交）**：「模板设置」两态都在（移出 `setEditEntriesVisible`），入口统一 `RunWindow::requestNodeSetup`（顶栏按钮 + 生产态左栏节点行双击 `RailBar::nodeActivated`），
  不过调机闸、只过「改参数」权限门，生产态开窗记审计；换态重算按钮可用性；首次运行引导两句文案订正；Debug 夹具 `QUARTZ_DEV_ACTIVATE_NODE`。
  实机：工程师开出「节点设置 · 工位1 · 形状匹配」+ 审计一条；操作员只弹登录框、不开窗、不记审计。

### 3. 未完成
- [x] 用户 09-30 17:47「推送并开 PR」→ 已推 `ui-layout-v2`（upstream 已改成 origin/ui-layout-v2），开 **PR #13**，MERGEABLE / CLEAN，仓库无 CI。
- [x] 用户 09-30 17:51「合并」→ PR #13 合进 main（本交接随 PR 一起合入）。主仓库那份检出要自己 `git pull --ff-only` 再重编才看得到新界面。
- [ ] 用户看实机后可能要调比例：只改 `RunWindow::applyPanels` 里那几个行数常量（左栏 2/3/3、图像 4 行 / 画布 3 行）。
- [ ] 相机块 C0 / C1 / C7 仍等网口 `192.168.99.250/24` 与 GenICamTL（第 00000 节）。

### 4. 关键文件
- `src/09界面/运行画面/RunWindow.cpp`：`applyPanels`（调机版面）、`placeSetupRightColumn`（右栏通高）、`onEditorStationSwitched`（P1b）、`requestNodeSetup`（P2）
- `src/09界面/编辑器/FlowEditController.cpp`：`setPanelsDetached`（流程清单进页签）、`onStationChanged` 末尾发 `stationSwitched`
- `src/09界面/运行画面/TopBar.cpp` / `RailBar.cpp`：按钮两态可见 / 节点行激活信号
- `src/10应用/main.cpp`：Debug 夹具 `QUARTZ_DEV_ACTIVATE_NODE`；`scripts/shot_setup.ps1`：`Ensure-RegKey`

### 5. 下次会话应该做什么
先问用户：看过实机没有、比例要不要调（改就从新的 main 另起分支）。实机截图：
`$env:QUARTZ_DEV_CLICK="启动,流程"; .\scripts\shot_setup.ps1 -Solution .\build\Debug\recipes\grid_demo.json`（PowerShell 工具、关沙箱；
中文环境变量用 `-join [char[]](…)` 拼）。这台屏现在截出来是 2880×1620、内容画在左上 1920×1080，裁一下再看。

## 00000. 当前任务：总体计划剩下的全部做（用户 09-29 12:12「都做，海康相机我已经接好了」）——**相机块只剩 C0 / C1 / C7（等网口）；相机块 C2–C6 与 P5–P8 已随 PR #12 合进 main（脚本节点定为不做）**

### 1. 任务主题与授权
整体方案（09-29 12:2x 的消息 + 四问 = 整体确认）：P1 真机验证 → P2 海康做全 + 设备页 → P3 通用 GenICam（⑥）+ 彩色 → P4 IO 与光源 + 多帧采集
（以上四段 = 相机块，细化成 C0–C7，设计见 `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`）→ P5 表达式判定（M2-T2，自研解析器）
→ P6 M8 收尾（国际化先做英文 + SDK 脚手架；**许可这一轮不做**）→ P7 深度学习推理（M7，接姊妹项目 `.hdl` 交付包，ONNX 留 M10）→ P8 M6e 剩余（趋势边缘、OCV、脚本节点）。
四问答复：① 硬件只有这台海康黑白相机（MV-CU120-10GM / DA4634385 / 192.168.99.253），IO、光源、彩色用假设备；② 通用 GenICam 走 HALCON 采集接口（**用户要加装 GenICamTL 接口**）；
③ 这一轮不做许可；④ 拔线、遮镜头等动手步骤攒到相机块最后（C7）一次做。各段连续执行；**推送 / 开 PR / 合并每次都问**；建议三个 PR：相机块、P5–P6、P7–P8。

### 2. 等用户的两件事（12:48 时都还没好；18:00 复查仍没好）
- **网口地址**：「以太网」被手动设成 `169.254.5.111/16`，与相机不在一个网段（能发现、打不开）；已请用户**添加** `192.168.99.250/24`（改系统设置，我不能代做）。好了才能做 C0 / C1。
  复核：`Get-NetIPAddress -InterfaceAlias "以太网"` 有 192.168.99.250、`Test-Connection 192.168.99.253` 通；只读发现脚本思路：ctypes 调 `MvCameraControl.dll` 的 `MV_CC_EnumDevices`，GigE 信息从偏移 32 读（输出要先 flush 再 `os._exit`）。
- **GenICamTL 采集接口**：`%HALCONROOT%\bin\x64-win64` 目前只有 `hAcqFile`；装好后应有 `hAcqGenICamTL.dll`。没装时 C5 只做文件接口全链用例。

### 3. 进度
- [x] 相机块设计与裁定 M9-a … M9-m（设计文档 §2；C5 细化在 §1 表后）
- [ ] C0 连通与清单 / C1 真机基线（等网口；15:00 复查仍是 169.254.5.111/16，GenICamTL 仍未装）
- [x] C2 帧龄用主机时刻 `83172fb`
- [x] C3 接口 1.1 与像素格式 `3846641`
- [x] C4 在线改参、设备窗口：C4a-1 `2ee5052`、C4a-2 `32041d7`、C4b-1 `8e9d6bf`、C4b-2（设备窗口接进主程序，本节同一提交）
- [x] C5 通用 GenICam：C5a `986e443`（相机本体、运行计数上提、文件接口全链）→ C5b `41af6bd`（装配层接入、设备窗口枚举并入）；GenICamTL 装好后要核的四处见设计 §1「C5 细化」
- [x] C6a IO 与光源设备插件 `d5a3895`
- [x] C6b IO 触发、结果信号、塔灯：C6b-1 配置与判据 `988038f` → C6b-2 装配层接 IO + 塔灯 `46c06dd`
- [x] C6c 多帧采集：C6c-1 配置 / 帧组 / 帧序号 / 帧账 `7aaa79a` → C6c-2 工位编排 / 装配整链 / 假相机亮度随曝光 `a385fa7`
- [x] C6d 设备窗口接 IO：C6d-1 绑定模型 + 两个写回接口 + 预检 JSON 往返 `c4fb772` → C6d-2 工位表七列 + 第三页「IO」+ 钩子抽成 installIoHooks（本节同一提交）
- 另开任务（芯片已给用户）：全量里「链路线程 ④」（TestLinkWorker.cpp:146）偶发 SIGSEGV 一次，单跑 40 遍复现不了，与相机块无关
- [ ] C7 动手步骤与验收（真机：设备窗口改曝光即时生效、ROI 改了能重建、重连不回退、曝光阶梯 3 帧亮度递增）
- [x] **P5 表达式判定**（分支 `p5-expr-calc`，叠在相机块分支之上；设计 `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`，裁定 P5-a … P5-t）：
  P5a 自研表达式引擎 `ab707ef` → P5b「计算」节点 `77fde52` → P5c 引用登记 `17d8392` + 体检 `b35fdd8` →
  P5d 提示级：检查项标志 / 计算节点 / 写库导出 `171bb65`、检查项表 `a0b9eea`、判定页与绑定控件 `8965431` →
  P5e 规则解析进公共目录 `553bae0`、规则表纯逻辑 `393743d`、节点设置窗口「规则」页 `25abc04`、判定页 / 运行画面改限改规则 `09a31a1`。
  每段：先红后绿、变异全红、全目标构建 0 错误 0 警告、全量 0 失败（最后一次 1649 例 / 36387 断言）、节点健康 PASS。
  另开任务（芯片已给用户）：全量里「无头 brake_disk 20 条全部通过」偶发一次（停机时多一轮在途，pass=21），单跑 6 遍全绿，与 P5 无关。
- [x] **P6 国际化（英文）+ 插件 SDK**（同分支；设计 `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`，裁定 P6-a … P6-n，§3 记每块的进度与查出的数据面；验收 `docs/验收记录-P6.md`）：
  P6a 基础设施 `7364c62` → P6b 运行画面 `79329ee` → P6c 节点设置 `dc08bf3` → P6d 编辑器 `e27eb71` → P6e 主题 / 工具目录 / 图集 / 布局 / 设置导航 / 统计 / 图像视图 `c6c18ec`
  → P6f 应用 / 设备 / 系统 / 标定 / 主从 / 登录 / 适配层 / 权限 `2c3f0bf`（全部界面 0 处漏包；角色名、试跑真发原因 / 池状态 / 报文后缀、存图方式拆成审计中文 + 上屏译文两份）。
  `.ts` 共 2363 条、未译 0；`scripts/i18n.py check` 缺省范围 = 已迁的块，0 处漏包。每块：子代理先查「是数据的中文」→ 标 skip / 改结构 → `wrap` → `update` → 逐批译（`.tmp_test/<前缀>_en_N.py`，
  `merge_en.py` 查占位符 / 换行 / 首尾空白）→ `fill` → 离屏英文冒烟截图 → TestI18n 加例 + 变异 → 全量 → 节点健康 → 提交。最后一次全量 1656 例 / 36447 断言 0 失败。
  - [x] P6g 插件显示串（`53835ec`；单位乱码先修 `acd5ea9`）：用例 `P6g_dump_tool_strings`（平时跳过）运行时导出 41 个插件的显示串 + 脚本从插件源码补检查项名 →
    `scripts/i18n.py tools-update` 生成 `resources/i18n/tools_en.ts`（上下文 Tools，1304 条，五路子代理按术语表译完）；`i18n::install` 另装 tools_*.qm；`trTool / trToolField` 在显示点译，
    检查项名当键的地方（分组、取限值键、SPC、改限写回）一律原文。顺带：属性表档名表去掉函数内 static、参数名列按最长标签定宽（150 ~ 视口一半）。
  - [x] P6h 报错原因在产生处译（本节同一提交；裁定 P6-k … P6-n）：内核 / 相机 / 通信 / 主从 / 检测工具 984 条新译文，`.ts` 共 3397 条未译 0；
    `scripts/i18n.py` 的 `error_class` / `wrap-errors`（报错目录只包流向报错的字面量）；逐个检测运行期原因不再按中文截字（`InstanceIssue::strRuntimeText`）；
    「未找到」一句一个出处（`cavity::notFoundText`）；穴位写法导出留中文（`instanceTagText(…, bForExport)`）；报错里的参数名走 `abi::toolText`；宿主接口与相机 / IO 插件不迁。
  - [x] P6i 插件 SDK（`c18111f`）：`scripts/new_tool.ps1`（从模板算子生成并登记六处）、`scripts/new_camera.ps1`（从假相机 / 假 IO 生成 C 边界插件并登记）、`docs/SDK-插件.md`；
    两个脚本各真跑一次验证后撤掉；`TestIoDevice` 不再要求 plugins/io 里只有假插件
  - [x] **P6 结项**（本节同一提交）：`docs/验收记录-P6.md` + 三张英文截图（`docs/images/p6-*-en.png`）；判定页名字列按内容定宽。
    **已随 PR #12 合进 main**（09-30；P5–P6 原在 `p5-expr-calc`，合并只做在最上面的 `p7-dl-infer`）。
- [x] **P7 深度学习推理**（分支 `p7-dl-infer`；设计 `docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`，裁定 P7-a … P7-i，§3 记每段查出的事；验收 `docs/验收记录-P7.md`）：
  P7a 交付包底座 `00公共/DlPackage.*` `9159e75` → 闸门修复（节点健康在 GBK 控制台下漏行照报 PASS）`d983361` → P7b 分类 `DlClassify` + 共用骨架 `00公共/DlNode.h` `54b1a2d`
  → P7c 异常检测 `DlAnomaly` `95057b1` → P7d 分割 `DlSegment` `ba5a06f` → P7e 收尾（TensorRT 包改用 AI² 的 TensorRT 设备、SDK 文档 §8、README、验收记录，本节同一提交）。
  三个节点都用 `new_tool.ps1` 起步；节点自己持模型、首次运行时载；检测框画在标准件坐标里、按基准连旋转一起摆正后裁，跟随基准登记为「检测区域 = 矩形」条件跟随；
  判定参数键按「来源字段 + Min/Max」起名（改限找得到）。用例用 HALCON 自带预训练模型现场拼包跑 CPU；变异 76 条全红。
  真包验收：分类 fp32 GPU 与姊妹项目评估记录逐位一致（big 次品 0.525889）；异常分数与清单标定统计逐位一致；TensorRT 包稳态 6 ms（分类）/ 19–40 ms（分割）；int8 在临界件上改判（记在验收记录）。
  **已随 PR #12 合进 main**（09-30）。
- [x] **P8 M6e 剩余**（同分支 `p7-dl-infer`；设计 `docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`，裁定 P8-a … P8-f，§3 记查出的事；验收 `docs/验收记录-P8.md`）：
  P8a 趋势边缘 `TrendEdge`（`47`）`ff0ad3e`——卡尺阵列的路径与量测抽成 `00公共/CaliperPath.h` 两边共用，走势分析纯函数 `00公共/TrendAnalysis.h`；
  P8b OCR 字模比对（`ocvMode`，`16OCR/OcvTemplates.*`）`de41509`——按字的**重心**对位（外接框中心会被连着字的小点带偏）、容差图不膨胀（细笔画的缺笔才查得出）；
  P8d 收尾（验收记录、设计 §3、README 路线表、SDK 文档加「示教计数器」与公共件两段，本节同一提交）。变异 41 条全红；最后一次全量 1688 例 / 42963 断言 0 失败。
  真图验收：HALCON 例图 fin1..3 三处毛刺都只报在毛刺那一段；pen-01..30 只拿 pen-01 示教，好件 15 / 15 合格、缺陷 12 / 14 查出（漏的是斜杠上的缺陷与字边细差）。
  - [x] **P8c 脚本节点（A-40）不做**：用户 09-30 答复「不做，维持原则」——与架构原则 5「不做脚本」冲突，「计算」节点已覆盖「读几个节点的值、算、判」；总体计划 A-40 已划掉。

界面类没有单测时的冒烟做法（C4b-2 用过，驱动已随 .tmp_test 删除）：`.tmp_test/<名>/` 一次性驱动链 quartz_ui，根 CMakeLists 临时 `add_subdirectory`、跑完撤掉；
`QT_QPA_PLATFORM=offscreen` + `QT_QPA_FONTDIR=C:/Windows/Fonts`（不设中文全是方框）；pump 里要 `sendPostedEvents(nullptr, QEvent::DeferredDelete)`；
模态问话用 30 ms 定时器查 `activeModalWidget()` 代答；驱动级变异与单测变异不能并行（共用依赖目标）。

### 4. 下次会话第一步
1. 读设计文档 §0–§2；`git log --oneline -10` 看做到哪一段（提交标题带 C 段号）。
2. 查网口与 GenICamTL 接口是否已好（上面两条）；好了就插入 C0 / C1。
3. 真机步骤前查相机占用（`Get-Process MVS*`、本机其他会话），1 h 长跑期间不动相机。
4. 相机块剩下的 C0 / C1 / C7 都等网口或用户动手；相机块 C2–C6 与 P5–P8 已随 PR #12 合进 main——接着做时**从新的 main 另起分支**（推送 / 开 PR / 合并每次先问用户）。
5. **main 已同步（09-30，用户点头）**：合并提交 `2ea2aff` 把 `origin/main` `e512ff5`（PR #8 / #10 / #11）合进 `p7-dl-infer`，20 个文件冲突按两边意图合并；
   main 新代码 109 处漏包中文补翻译（只进日志的留中文标 skip）、本线 9 处收窄告警改掉、Frame 尺寸变了 kAbiVersion 升 4；紧跟修复 `805186e` 把 `Expr.*` / `CalcRules.*`
   从 `06检测工具/00公共` 搬进 `01视觉内核/abi`（main 的 `TestSourceRules` 不许内核 / 界面包含检测工具目录）。用户 09-30 点头推送、开 **PR #12**（一个 PR：
   相机块 C2–C6 + P5–P8 + 同步 main），12:58「提交推送合并然后重新编译DEBUG」→ 合进 main。`p5-expr-calc` / `worktree-ui-template-wizard` 两条下层分支的内容都已在 main 里。
   相机块剩下的 C0 / C1 / C7 等网口与 GenICamTL 好了从 main 另起分支、另开 PR。
6. P8 已结项（验收记录 `docs/验收记录-P8.md`）。P7 已结项（验收记录 `docs/验收记录-P7.md`）。P7 要点备查：交付包 = 目录（model.hdl + manifest.json），
   预处理照抄姊妹项目；TensorRT 包要 AI² 的 TensorRT 设备（普通 GPU 报 #7742）；DL 用例用 `src/tests/DlTestSupport.h` 现场拼包；闸门脚本思路见 DEVLOG（重配置 → 全目标 → 全量 → 节点健康 → i18n check）。
7. P6 已结项（验收记录 `docs/验收记录-P6.md`），已随 PR #12 合进 main。P6 要点备查：源文字中文、译文英文（Qt Linguist，.ts 进库），
   **切换语言重启生效**；插件显示串在界面显示处翻译（tools_en.ts，上下文 Tools，插件源码不改）、检查项名 / 节点名这类数据不随语言变；报错原因在产生处翻译；
   日志 / 审计 / 导出不随语言变。量级：界面 / 应用 / 适配层 / 权限约 2825 处中文字面量，插件 / 内核 / 通信另约 2279 处；分 P6a 基础设施 → P6b–f 界面逐块 → P6g 插件显示串 → P6h 报错原因 → P6i 插件 SDK。
   Qt 的 lupdate / lrelease 在 `E:/DevelopmentTools/QT/6.10.1/msvc2022_64/bin`；测试程序不装翻译器，包了 tr() 源文字仍是中文时现有中文断言不动。

---


## 0000. 当前任务：改进项「一个根因一行红」（用户 09-29「第二点我已删除1按建议做」）——**三段完成，已合进 main（PR #9）**

### 1. 任务主题
⑤b 验收记录 §6 / §7 留下的改进项：空盘时检查项表恰 1 行红；跑成了的节点带的原因不再另起红底「失败」行。两处取舍按建议：
节点合格只带提示 → 中性「说明」行；真失败 → 一行「失败」并收进它没量出来的缺值项。**只改显示**：记录库 / 判定 / SPC / PLC / 主从结论不动。
授权：P1 → P2 → P3 连续执行；**推送 / 开 PR / 合并每次都要问**。回复用户一律中文。

### 2. 已完成（全部已合进 main，PR #9；都在 `f13ab33` 之上）
- `37b4d6f` P1 显示层：`checkTableRows`（检查项表与历史回看的唯一出行入口）；`nodeErrorsOf` 带节点状态与结论；表格悬停提示每次都写；变异 15 条全红
- `20e432c` P2 三个匹配：穴位模式「分数」缺值写说明（`cavity::notFoundText` / `scoreNote`，「未找到」一句一处出）；变异 13 条全红
- `5e86456` P3：端到端用例（`TestLocalFlowRunner`「一个根因一行红 LocalFlowRunner」：满盘 0 行红 / 缺一穴 1 行 / 空盘恰好 1 行，判定照旧）；
  验收记录 §6 / §7 标已做、新增 §8；裁定 ⑤b-ap … ⑤b-ar；变异 3 条全红
- P3 结项闸门：全目标构建 0 错误 0 警告；全量 1537 例 / 33992 断言全过（2 例按环境跳过）；节点健康 PASS
- `56e18b8` 验收记录 §8 一格补准（纯文档）：灰度 / 形变匹配个数下限 0 时没找到出「说明」，形状匹配守「未找到 = 不通过」旧契约仍是 NG
- 从零构建验证于 `5e86456`：全新目录 1239 个文件 → 全目标 0 error / 0 warning（40 个算子插件）→ 全量 1537 例 0 失败（断言 33992）→ 节点健康 PASS；验证完删掉全新目录
- 推送 `51b8fd1..56e18b8`（快进），开 **PR #9** https://github.com/rhine311014/Quartz/pull/9（4 个提交）；仓库无 CI，PR 栏读到 0 个检查
- 用户 09-29 已删 HALCON 例图目录里 ⑤a 残留的三份模型文件；`build/Debug/data` 已清（516 MB / 1081 个文件）

### 3. 未完成 / 另立
- ~~合并 PR #9~~——**09-29 11:39 用户「合并」，已合进 main**（合并前 `git fetch`：main 自 `f13ab33` 没动、PR #8 仍开着，无冲突；两个交接提交随 PR 一起推，合并提交见 main 的 git log）
- **PR #8 仍开着**（另一会话的 GL 视图 16 位显示，分支 `claude/hopeful-dhawan-ed0e6f`）：与本线只在 `DEVLOG.md` / `HANDOFF.md` 重叠、源码不交叉。
  PR #9 先合了，所以 **PR #8 合并前要先同步 main**，这两份文件手工拼（DEVLOG 按时间倒序穿插；HANDOFF 两条线各留各的节）
  （20260929 ZJH GL 16 位会话补注：已照此同步 PR #9、PR #10 进 PR #8 并从零验证，19:44 用户「合并」，PR #8 已合进 main）
- 表格控件（CheckItemTable 的上色、悬停）测试进程建不了 QWidget，没有用例，只有行数据由用例守；要画面可补拍（夹具会往 `build/Debug/data` 写记录，拍完要清）
- 仍会多于一行（如实写在验收记录 §8）：找到了但全在穴位外时，分数 / 有料穴数 / 穴位外是三件不同的事，各自成行
- GL 视图 16 位显示：即上面的 PR #8（task_8a99eb95 开出的另一会话，11:39 时仍开着、未合），不在本工作树

### 4. 关键文件
- `src/09界面/运行画面/CheckItemRows.cpp`：`checkTableRows` 出行规则（函数头注释有完整分类：A 不合格实测 / B 另有说明的缺值 / C 无说明缺值 / F 同因缺值）
- `src/09界面/运行画面/NodeErrors.h`：显示包 → 带原因的节点表（带状态、结论）
- `src/06检测工具/00公共/CavityAssign.h`：`notFoundText` / `scoreNote`
- `src/tests/TestCheckItemRows.cpp`（规则）、`src/tests/TestLocalFlowRunner.cpp`（端到端）
- `docs/验收记录-5b.md` §8；`docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md` ⑤b-ap … ⑤b-ar

### 5. 下次会话第一步
1. `git fetch`，`git status`：本分支应与 origin/main 一致（或只差 main 后来的提交，如 PR #8）；工作区干净。
2. 问用户下一步做什么。
3. 工作树守卫会拒复合命令（heredoc 里带 git、`$(…)`、管道接 git）——拆成单条命令，文件改动用 Edit / Write。

---

## 000. 当前任务：按顺序全部做 ⑤b → ③ 复查修复 → 16 位图（用户 09-28 12:10）——**三件全部完成，已合进 main（PR #7）**

### 1. 任务主题
用户 09-28「按顺序全部做」：⑤b（一图多件，每个分别测量、分别出结论）→ ③ 试跑复查发现的问题修复 → 16 位图任务卡。
四条裁定（AskUserQuestion，= 整体方案确认）：空穴判 NG；对外只要工位总结论（PLC 写 / 主从报文 / 宿主接口不改）；穴位在参考图上示教；
16 位图在 BMP / JPG 不支持时改存 PNG。各阶段连续自动执行；**推送 / 合并每次都要问**。回复用户一律中文。

### 2. 已完成（全部已合进 main，PR #7）
- ⑤b（P0–P8，20 个提交，最后 `2df7595`）：见 git log 与 `docs/验收记录-5b.md`；裁定 ⑤b-a … ⑤b-ao 在 `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- ③ 复查修复（13 条全做，每段先红后绿、变异全红）：
  - `8bf2a0f` TRIAL-LIVE-01/02：真发只发所点节点及其上游（TrialCommPlan::setLiveNodes，执行器按请求算，退化后多跑的只拦截）
  - `bca6c5f` P4-1：像素转物理近似档锚点不再依赖本轮帧（row/col → 两端点 → 两条边 → 图像源图幅 → 本轮图）；valueField 缺省 width → value
  - `3c9fc68` P4-2 / P4-3：重新标定作废在途批跑与该工位图集统计；单跑表身份 = 拓扑 + 工位 + 标定键 + 输入帧（设置窗口帧号 = 第几张工作图）
  - `31c2403` PA-4 真发失败记「未确认」、PA-3 作废提示分尝试与成功、SEND-PARTNO 真发时 {partNo} 清零、LC-1 在途复位 sticky、LC-2 等待光标
  - `db7bf68` P0-1 连接超时上限 2000 + 通道强杀后置毒拒启；P0-2 通道宿主指针小锁 + 三处启动失败先停链路
  - `8e72216` PA-2 审计每条冲刷、打不开计丢失标不健康、自己重开、不健康拒开真发、组合根非模态提示；顺带核实：非从机回放件号不再被清零（HC9 回归）
- 16 位图（每段先红后绿、变异全红）：
  - `16f0139` 存图：`ImageWriter::storableFormat`（bmp / jpeg 装不下 16 位改 png，保留 16 位）；落盘出口先定格式再算路径（库里路径 = 盘上文件）；其余装不下的组合说清改 tiff
  - `1fa32ce` 浓淡：统计量照 16 位的数；熵与直方图按「最小..最大拉到 0..255」的 8 位副本（entropy_gray 只收 byte，原来 #9001）
  - `d2e9a10` 守护：新用例 `TestUint2Guard`——30 个吃图算子 × 缺省 + 逐个枚举选项 / 开关反值（281 组），8 位 / 16 位对照；扫出并修了读码（find_data_code_2d 只收 byte）与表面纹理（cooc 只收 byte、顶帽结构元要与图同型）
- 同步 main（PR #6）`0e659d2`：冲突四处（NodeRefs 跟随基准登记表两边的行全留、TestNccMatch / TestLocalFlowRunner 两边追加的用例拼回各自完整、DEVLOG 按时间倒序穿插）
- 从零构建验证于 `0e659d2`：全新目录 1239 个文件 → 全目标 0 error / 0 warning → 全量 1524 例 0 失败（断言 33858）→ 节点健康 PASS；之后只追加 HANDOFF / DEVLOG
- PR #7 https://github.com/rhine311014/Quartz/pull/7 已合进 main（合并提交见 main 的 git log），交接提交随 PR 一起合入

### 3. 另立 / 进行中（不在本任务）
- GL 显示引擎（`src/09界面/图像视图/ImagePyramid.cpp`）只认 8 位像素，16 位帧在 GL 视图下清成底色——用户 09-29 已把芯片 task_8a99eb95 开成**另一个本地会话**在做，不在本工作树
  （20260929 ZJH 那个会话补注：已做完并开 **PR #8**，19:44 用户「合并」已合进 main；见文末「GL 引擎显示 16 位图」一节）

### 4. 下次会话第一步
1. `git fetch`，`git status`：本分支应与 origin/main 一致（或只差 main 后来的提交）；工作区干净。
2. 问用户下一步做什么（下面三条待决策可一并提）。
3. 工作树守卫会拒复合命令（heredoc、`$(…)`、带 git 的长链）——拆成单条命令，文件改动用 Edit / Write。

### 5. 需要用户确认的决策
- ~~改进项「一个根因一行红」（验收记录 §6 / §7）~~——**09-29 用户确认按建议做，已完成（第 0000 节）**
- ~~HALCON 安装目录 `examples/images/smd/` 下三份 ⑤a 验收写进去的模型文件~~——**09-29 用户已删**（复核：该目录只剩例图原件）
- ~~工作树构建 `build/Debug/data` 里界面验收写的记录与图~~——**09-29 09:48 已清**（整目录连库、清盘账本带图一起删，516 MB / 1081 个文件）

---

## 00. 当前任务：猫头鹰对照改进 6 条（09-27 用户贴清单）——② ③ ① ④ ⑤a 全部完成，已合进 main（PR #5）

### 1. 任务主题
用户 09-27 贴了 6 条对照猫头鹰（Owl Vision）的改进，裁定：**按序做 ② → ③ → ① → ④ → ⑤a**；⑤b、⑥（通用 GenICam 相机）另立项，
⑥ 等相机接回再做、本轮不碰 `03相机/`。④ 口径：手动停用的判定判 NG、随分支没走的判定不参与、工位至少一个活着的判定、不做回退分支。
⑤ 口径：一图多件、变长对齐 → 5a 安全网按将来展开铺路；变长对齐下不承诺占位与按实例分 SPC（SPC 合并）。
总体方案用户已确认 → 各阶段连续自动执行；**推送 / 合并每次都要用户点头**。

### 2. 已完成（本分支）
- [x] **②** 编辑期引用体检 + 文件格式版本：`0185a79` `63eb1f8` `e03c50b` `ff6d509`；复查 R1（`e08af4c` + 云端 `e9c6c00`）、R2（云端 `61c6c3f`）、R3（`98449c5`）
- [x] **③** 试跑只拦截 + 试跑真发开关：`ea7f06c` `c33ce90` `a01a589` `0a47343` `3988d92`
- [x] **①** 结果落库与按条件存图：`905fca4`（P0–P3 底座）、`8f8d5cd`（P4–P5 接进产线与界面）
- [x] **④** 条件跳过：`791fbc8` `07f3b91` `88082b8` `b35c727`；终审修复 `b44157d`（停用门不进落空分组、关着的门不算活前驱、分组键仍是源、
  「跳过但判 NG」统一判据 skippedButNg；变异 c4r1 + c4r1b 全红）
- [x] **⑤a** 多值安全网（一图多件铺路），设计稿修订 v2 R1–R9，Ruling ⑤-a..m：
  - P0 `19313d4`：列表字段自描述——`FieldDesc` 追加元素类型 `nElemType` 与平行轴 `strAxis`（**abi v3**），40 个算子逐个声明，PLC 读加单值 `value`
  - P1 `7fa87eb`：多值不再静默取首——体检升错误、字段名参数入检、提交闸整份比；运行期判定 / PLC 写 / 发送结果接到列表出声失败
  - P2 `0dce751`：「基准只量第一个」的两头提醒（跟随表带条件 + 源码扫描对账、实例源判据 numMatches ≠ 1、拾取器标「只是排第 1 的」）
  - P3 `f7a5892`：三个匹配的「分数」项查找个数 ≠ 1 时取全部实例最低分、逐实例着色与序号
  - P4 `45dda0b`：判定每条规则加「多值取法」`rule{K}Agg`（只收单值 / 每个都在限内 / 取最小 / 取最大），空与 NaN 判不合格并点名第几个，右字段可空
  - P5 `a9ddec9`：三个匹配发逐实例位姿 `bases`（位姿六元组，与 base 同口径，表示暂定），结果页 / 输出页不列
  - P6 `ab3c71d`：无头验收（HALCON 例图 smd_capacitors，8 位图 + find_aniso_shape_model 的合成模型）：个数 6/6/5/6、第 3 张 NG；
    取最小 / 取最大分得开；原因「5 个里第 5 个 0.977011，低于下限 0.978」；载入时 BaseFirstOnly 两头提醒
  - 收尾 `c0ffade`：`docs/handoff-wip/` 不整删——设计稿挪正式目录、Ruling 汇总、11 处注释改指新址（Ruling ⑤-m）
  - 闸门：每段变异全红（⑤a 共 P0 15、P1 18、P2 14、P3 11、P4 16、P5 14 条）；全目标构建 0 警告；全量 **1383 例 0 失败**（断言 30417）
- **已推送**（09-28 用户点头）：`origin/worktree-ui-template-wizard` = `7d8c4fd`；**PR #5** https://github.com/rhine311014/Quartz/pull/5
  （24 个提交、233 个文件，MERGEABLE / CLEAN，仓库无 CI）。推前验证：`git archive HEAD` 导出到全新目录 → `cmake --preset vs2026` → 全目标构建 0 error / 0 warning →
  全量 1383 例 0 失败（断言 30417）→ 节点健康 PASS；main 比分支多的只有 PR #4 的合并提交 `db6e760`，合并树与 `7d8c4fd` 的树逐字相同。
  之后只追加了两个交接提交（只动 HANDOFF / DEVLOG），随 PR #5 一起合入；合并提交用 `git log --merges -1 origin/main` 查

### 3. 未完成（重要）
- [x] **PR #5 已合并**（用户 09-28 10:50 确认，交接随 PR 一起合入）。本机分支合并后快进到合并提交。
- [ ] ③ **没跑多代理对抗复查**（Workflow 当时未获授权）：界面接线只靠逐行自审。建议推到远端后在云端跑一轮只读复查。
- [ ] **⑤b**（另立项）：逐实例展开——固定穴位占位、按实例分 SPC、按实例隔离结果表、`bases` 的消费方（表示届时可改）；**⑥** 通用 GenICam 等相机接回。
- [ ] ⑤a 本期明确不做（取舍记录里有代价）：判定「N 个里至少 K 个合格」（⑤-c）；读码多码的期望码文只比第 1 个（⑤-e）；
  PLC 读 values 手敲 count=1 仍报错（⑤-f）；宿主接口逐实例检查项（qz_item2）；发送模板里的列表拼接；灰度匹配「第 i 个实例用错角度下标」没有用例（⑤-k）；
  形变匹配透视档逼近失败写 NaN 的分支没进变异（⑤-l）。
- [ ] 另立的任务卡：**16 位图**（`task_08f0d73b`「Handle 16-bit images in image saving and grey check」：例图 16 位时浓淡 #9001、NG 图写 BMP 全失败）；
  09-27 的 `task_bf6fea3c`（重复连线撤销 / 重做两根都丢）、`task_44875ed9`（主站通道停止后不能再启动——③-P0 已顺带修了，卡片可能已过时）。
- [ ] ④ 第一期不做的（Ruling ④-a / ④-i / ④-j 等）：抽样「每 N 件」、生产态「条件连续 N 件没放行」告警、主从心跳带指纹算法版本、
  条件值的「选…」与模板名核对、补线时改绑输入图先问。
- [ ] ① 可选小项：PersistService 按工位缓存 policyFor（每条记录解析一次覆盖 JSON，微秒级，不急）。
- [ ] 小项：HANDOFF 其它线的节在 6a21c41 之后被整份覆盖丢了，从历史版本恢复到共用文档（0.25 天）。

### 4. 关键文件
- 设计稿（收尾时从 `docs/handoff-wip/` 挪到正式目录 `docs/superpowers/specs/`）：
  `2026-09-27-quartz-refcheck-design.md`（②）、`2026-09-27-quartz-trial-preview-design.md`（③）、`2026-09-27-quartz-result-storage-design.md`（①）、
  `2026-09-27-quartz-conditional-skip-design.md`（④）、`2026-09-28-quartz-multi-value-design.md`（⑤a，v1 + 修订 v2）
- **取舍记录** `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`：代码注释里的「Ruling ④-h」「Ruling ⑤-d」这类编号在这查（93 条，含用户口径）
- 原账本 / 评审原文 / 摸底 JSON / 变异脚本（`mut_run.py` 与各轮清单）：`git show ab3c71d:docs/handoff-wip/<文件>`（脚本在 `scripts/` 下）
- 多值约定成文：架构 spec `2026-09-02-quartz-architecture-design.md` §5.3「多值约定」1–8 条
- ⑤a 的代码：`src/01视觉内核/abi/FieldDesc.h`、`ToolPluginAbi.h`（kAbiVersion 3）、`ToolHelpers.h`（listField / readUpstreamNumber）、
  `BaseTransform.h`（homToTuple / homFromTuple）；`NodeRefCheck.*`（RefNeed / fieldFits / checkBaseChannel）、`NodeRefs.*`（baseFollowerSpecs / isMultiInstanceSource）；
  `src/09界面/编辑器/FieldPicker.*`（fieldCandidates / multiValueHint / listedOnResultPages）；`src/06检测工具/06判定/JudgeTool.cpp`（aggregateRule）；三个匹配算子
- ④ 的代码：`src/06检测工具/43条件/`、`src/01视觉内核/FlowEngine.cpp`（搜「④」）、`FlowDiff.*` / `SkipReason.h` / `NodeRefCheck.cpp`（checkGates）
- ① 的代码：`src/10应用/存储/`、`src/10应用/IRunPersist.h`、`src/01视觉内核/StorageConfig.*` / `PersistPolicy.*`

### 5. 环境与纪律（本机记忆云端没有，挑要紧的抄在这里）
- **构建环境是 Windows**：预设 `vs2026`、Qt 6.10.1 msvc2022_64、HALCON 26.05（不走 vcpkg）。Linux 云沙箱多半配不起来——只能改代码 + 静态核对，别说「全量通过」。
- 构建必须是**全目标**（`cmake --build build --config Debug`，不加 `--target`）。**abi v3 起**：quartz / quartz_host 与插件必须同一次构建，旧插件被点名拒绝。
- **主从两端要同版本升级**：④ 改了含停用节点的方案指纹，⑤a P4 给判定加了 `rule{K}Agg` 键（参数签名变了）。
- doctest 中文用例名用 `-sf="*TestXxx*"`（带通配符）；比较 `shared_ptr` 用 `.get()`；Qt 容器先判长度再取值（REQUIRE）；doctest 的 CHECK 里写不了 `||`，先存成 bool。
- 测试进程起的是 QCoreApplication：QWidget 建不了，判据要提成纯函数才守得住（⑤-j）。
- 子进程类用例一律用临时 root；本 worktree 的 `build/Debug` 是本会话自己的，无头跑的记录库在 `build/Debug/data/db/records.sqlite`。
- HALCON 例图 `smd/smd_capacitors_*` 是 **16 位**（10 位数据）；拿它做验收要先转 8 位，模型照 `find_aniso_shape_model.hdev` 用合成模型。
- 提交：只 `git add` 具体路径，提交前 `git diff --staged --stat` 复核；尾注 `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`；注释中文、以 `20260928 ZJH` 开头；每次改完更新 `DEVLOG.md`。

### 6. 下次会话第一步
1. `git log --oneline -6`：最上面应是 PR #5 的合并提交（`merge: …（PR #5，worktree-ui-template-wizard）`），其下是本交接提交、`f9c31e8`、`7d8c4fd`、收尾 `c0ffade`。
2. `gh pr view 5 --json state` 应是 MERGED；本分支若还停在交接提交，快进到 `origin/main`（桌面端用 sync_with_base_branch）。
3. 之后的方向问用户：⑤b / ③ 云端复查 / 16 位图任务卡。

### 7. 需要用户确认的
- 推送 / 合并每次都问（PR #5 已按用户 09-28 10:50 的确认合并，交接提交一并推进去了）。
- ④ 改了架构线的 `src/05主从/LinkConfig.cpp`（流程指纹纳入停用，只在停用时写键，全启用方案逐位不变）；③-P0 动了通讯线的 `MasterChannel` / `CommPool`——汇报时点名。
- ⑤a 升了 ABI（v3）：若现场有本仓库之外编的算子插件，要重编。
- 收尾没整删 `docs/handoff-wip/`，而是把设计稿与取舍记录挪进 `docs/superpowers/specs/`（Ruling ⑤-m）——不想要可以再删。
---

> 以下为 09-27 04:46 的原记录（已完成的历史）：
> **09-27 更新（里程碑）**：D1 与 P4 修完，对抗复查收敛到 0 条确认；12 个提交已推并经 **PR #2** https://github.com/rhine311014/Quartz/pull/2 合进 main（09-27 08:18，合并提交 `0760c9d`，
> 与验证过的分支头零差异；本分支已快进到它）。见下方第 0 节。
> 以下为 09-26 的原记录：
> 触发原因: 里程碑——用户 09-25「按顺序全做」的 AQVision 对照改进 P1 / P2 / P3 全部完成；09-26 用户两次「继续」后补完 B5 编辑器那一半、
> 修掉测试污染现场审计日志、做了 B7 后半（推参数到其它配方），并对修复提交本身连做五轮对抗复查（R11–R16），**第五轮 0 条确认、已收敛**。
> 全量 **1197 用例通过**、1 个跳过；构建 0 error 0 warning；节点健康 PASS。
> **09-26 18:50 用户「先把分支合并推PR」**：分支落后 main 0 个提交（无可合入）；全新目录 configure + 从零构建 + 全量用例通过后推送，
> 开了 **PR #1** https://github.com/rhine311014/Quartz/pull/1 （MERGEABLE / CLEAN，仓库无 CI）。
> **09-26 21:24 用户确认后已合进 main**：合并提交 `5cfb43c`（保留 65 条逐条记录），与验证过的分支头零差异；本分支已快进到它。
> **要告诉用户的事故**：09-25 19:38 夹具运行把用户 default.json 的轮廓匹配模板清单改坏了（09-20 以来的多模板缺陷，
> 开窗即改写），已按 audit.log 改前值逐字还原并无头 PASS；缺陷已修（201e355），夹具加了配方守卫（c6fdef9）。

## 0. 09-26 晚–09-27：D1「画布改已有节点的参数，一应用就丢」与 P4「换位 / 骨架向导补输入图绑定」——已修完，已合进 main（PR #2，`0760c9d`）

用户 09-26 晚「继续」后挑的是节点化评估挂着的 D1。两版设计被对抗评审驳回后问了用户，**用户选「A 按语义拆开」**：
- 画布连线 / 删线 / 删节点 / 换位引起的**输入图绑定（imageFrom）随拓扑暂存**，应用时带进方案（FlowCanvasModel 的待应用登记
  `m_setImagePending`，只被之后对这个键的显式写入撤销）；
- 画布「粘贴参数」到**方案里已有**的节点**直写方案**（`LiveParamsCommand`，跨应用撤销有守卫，重做先按同一规则再核），新节点照旧写草稿；
- 文件 / 目录 / 区域 / 按钮 / 模板类键不搬（`paramPushable`）。

**提交（倒序，均在本分支 `worktree-ui-template-wizard`，09-27 08:18 经 PR #2 合进 main，合并提交 `0760c9d`）**：
P4-R4 `039acf4` · P4-R3 `904c1bd` · P4-R2 `983e52e` · P4-R1 `51f0105` · P4 `c24a507` · R5 `c9417dc` · R4 `c047055` · R3 `7e2e386` ·
R2 `f8209a7` · R1 `453179f` · A1+A2 `3d3fdda` · P1+P2 `4fe74af`。
每个修复提交都做了对抗复查（3 票反驳），确认条数：D1 线 20 → 4 → 6 → 3 → 1；P4 线 9 → 3 → 1 → 1 → **0（已收敛，wf_d01bafb7-bc1）**。后两条都是手写配方带重复连线的边角，最后定为「换位牵扯重复连线就拒绝并点名」。

**裁定（账本 D1 节有全文）**：
- D1-R3：粘贴到已应用节点**不写任何节点引用**；剪贴内容的每个引用槽（两边按规格缺省补齐、按格式归一）必须与目标此刻的
  有效引用相同，否则整次不粘并点名。代价：引用不同的两个节点之间不能互粘数值（如两个读不同图的卡尺互抄阈值）。
- D1-R4：复制时**不**按规格补全剪贴内容（会让草稿粘贴用缺省 imageFrom 盖掉连线绑定）。代价：源节点靠缺省跑的数值键
  粘过去不改目标——草稿 / 方案两条路径都有的既有行为。
- D1-R5：重做核、撤销不核（撤销只还原本命令写过的键，后写者胜）。
- P4-R1/R2：换位按拓扑序走每个节点改绑「跟着线走的」（读的正是某个前驱链的图），跟的线被换掉就跟替它的新线；
  换位逐对**原位**换边（`ReplaceEdgeCommand`），不改各节点前驱先后——首前驱还决定运行时位姿基准。
- P4-R4：换位牵扯重复连线（只来自手写 / 外部导入配方）就拒绝并点名，让用户先删多余那根；`ReplaceEdgeCommand` 作废那次 undo 不动。
- 已记账不修：SetImageInputCommand 的旧有效值只在构造时取；设置窗口「取消」回滚不恢复被撤的登记；属性面板不显示待应用的绑定；
  连线 / 删线 / 删节点的改绑只改直接下游、不级联（只有换位级联）。

**闸门**：全量 **1224 通过** / 1 跳过；构建 0 error 0 warning；节点健康 PASS（R4 时跑）；编辑器回归截图（临时探针方案 图像源→预处理→锐化，
已随 `.tmp_test` 删除；试跑 3 节点 OK、锐化输出 640×512）每轮一致。画布 / 向导接线（reorderInChain、connectWithBind、四处旧有效值）**没有部件级用例**
（测试进程只有 QCoreApplication），靠纯函数用例 + 同形 + 复查；每轮修复都做了变异（R4 起共 19 个），各有用例变红。

**另立的任务**（复查顺带发现、与 D1/P4 无关的既有缺陷，已发成后台任务卡片）：配方带重复连线时，删掉其中一根再撤销 / 重做会两根都丢
（`DisconnectCommand` + `restoreEdge` 拒收重复；根治是装载时去重）。

**下一步**：D1 / P4 已结项并合进 main。09-27 用户贴了 6 条对照猫头鹰的改进项（落库存图、编辑期校验引用与方案版本、
试跑只预览、按条件跳过、逐实例处理、通用 GenICam），已在摸底、未动代码，方案等用户拍板。

## 0b. 09-25/26：阿丘 AQVision 对照改进——已全部完成

**进度账本**（以它为准）：
`C:\Users\XL\AppData\Local\Temp\claude\E--DevelopmentTools-Quartz\617cdb0d-5314-4607-95a8-964b3e7a366f\scratchpad\ledger.md`
（临时目录，可能被清；本节已摘要全部提交）。截图给用户过目：同目录 `shots\`（33 张）。
- **P1 五个缺陷**：A1 `049ce8d` · A2 `843f1ba` · A4 `7caebd9` · A5 `f48d7b8`/`5d7d0e6`/`beb8961` · A7 `9b0d3ec`
- **P1 复查修正**（12 条）：R1 `cdec61a` · R2 `c50dcf7` · R3 `ae01849` · R4 `ed58209` · R5 `688ae10` · R6 `34c2003`
- **P2 A 档**：A3a `e2a3c01` · A3b `4968234` · A3c `17d19d0` · A6 `d66019c` · A8 九个提交（`9e89ccf`…`1600f9d`）；多模板开窗改写 `201e355`
- **P3 B 档**：B1 像素读数 `944cc1a` · B2 改名同步引用/「选…」/结果页 `06a4110` `30cac38` `4de7758` · B3 底栏通信 `5db6cbd` ·
  B4 按钮语义 `6ea8f0d` · B5 预览「底图|输入|输出」`0726c68`（节点设置窗口）+ `09c6308`（编辑器预览条，09-26）·
  B6 闲置退回操作员 + 弱口令提示 `1f01a7b` · B7 配方对比（只读）`558796d` · B8 调机「④ 判定」上下限总表 `e43893f` ·
  预览摘要撑宽主窗口 `2854ceb`
- **P3 复查修正**（23 条，1 high）：R7 `b094a42`（改名映射被新节点覆盖 high）· R8 `7c8476c` · R9 `3b49261` · R10 `ccdae20`
- **修复提交的复查**（09-26）：R11 `6e63de6`（6 条：删节点不清改名映射 medium、选…值列换名、换型在途图集批次作废、
  读数尾沿、弱口令 Esc/× 不算稍后、通信格压缩）· R12 `f13f669`（编辑器换选节点预览标题/过滤跟着走 medium、替身在时重跑不重置缩放）·
  R13 `807135b`（撤销删除不回放过期映射、改名后试跑表换前缀、预览摘要与选中同源）·
  R14 `48d2b95`（7 条，1 high：R13 让改参自动重跑把选中拽回被改的节点；对比勾选随重铺丢；推参数报实写数、带文件名；改名钩子整词换键）·
  R15 `e3067b5`（预览只按此刻选中写；跑的途中改名作废在途结果）· R16 `7131cf3`（改名只在碰到在跑节点时作废；作废后不留 sticky 运行提示；
  重载后控制器跟上画布选中）· R16 复查 0 条确认，注释订正 `e9c08c1`，**收敛**
- **B7 后半**（09-26 用户「继续」）`c9d9404`：配方对比表勾选列 +「把勾选的 A 值写入其它配方…」——目标 = 同一流程的其它 .recipe.json
  （不含正在跑的这份）；目标配方没设定过的节点整节点跳过；先 `.bak-时间` 备份再原子存、逐键审计「配方「名（文件名）」参数 …」。
  **用户现场的 `default.json` 是老格式整份方案，按钮点下去只会提示「先另存为新配方」**；推参数窗本身没截图（要在用户 recipes 目录放文件，没动）
- **测试污染现场审计日志** `73ad650`：TestHostApi 探针 root 指到 exe 目录，每跑一次全量就往用户 audit.log 塞一条假审计——改临时根
- 夹具（Debug）：`QUARTZ_DEV_LOGIN=engineer` · `QUARTZ_DEV_OPEN_NODE=工位/节点` · `QUARTZ_DEV_TRIAL=1` · `QUARTZ_DEV_SELECT=节点` ·
  `QUARTZ_DEV_HOVER=1` · `QUARTZ_DEV_CLICK=按钮,按钮` · `QUARTZ_DEV_STEP=1..5`；`scripts/shot_setup.ps1 -Window -Solution -AsOperator -Production -Theme`，
  退出后自动还原被改的配方（打 `RECIPE RESTORED`）

**下次会话该做什么**：先问用户——① 看 `shots\` 里的截图（B4 按钮外观 Ruling B4 要他过目）；② ~~PR #1 要不要合进 main~~——已合（`5cfb43c`）；
③ 下面「需要用户定」里的几条。后续改动照旧在本分支做，完成后另开新 PR；没有新指示前不要自己合并。
（用户 09-26 想给 `gh pr merge` 加 Bash 放行规则，自动模式按「改自身设置」拦了我，要用户自己在 settings.json 加，见当日对话）

**需要用户定（我按保守可撤回做了，全写在 DEVLOG 与账本 Ruling 里）**：
- ~~B7 只做了只读对比~~ —— 09-26 后半已做（`c9d9404`，见上）；要看效果得先把现场方案「另存为新配方」，再建第二份同流程配方
- 跑的途中改名会作废那次在途结果（Ruling R15/R16）：只在改名碰到这次派工的节点名时作废；「运行到此」时截断点之后的节点也算在内（保守超集），
  改它们的名要多重跑一次——精确收窄要在界面复刻引擎拓扑序，没做
- B6 闲置退回缺省**关**（开了 15 分钟）；弱口令只提示不强制
- B3 统计面板「通信」分组没做（要动 RuntimeStats，架构线）
- 另一会话的任务芯片「画布 imageFrom 应用时被 flowForApply 覆盖」与 B2/R7/R11 改的是同一个函数（FlowCanvasModel），做它时要一起看
- 只靠用例 / 走读、没截到图的：弱口令弹框、闲置到点降权、总表撤回 / 钳位 / 别处改限刷新、改限小窗（A8g）、编辑器换选节点后的预览同步（R12）、
  推参数窗与对比表勾选保持（R14）、改参自动重跑不拽选中 / 途中改名作废 / 重载后选中同步（R14–R16）——测试进程是 QCoreApplication，部件级用例写不了；
  编辑器回归截图（锐化输出视图 640×512）R13–R16 每轮都跑过、一致
- 浅色主题生产态右下角「统计 vs SPC」已查：两种主题今天都显示出厂布局的「统计」，与主题无关；早先那张深色图复现不出

### 研读结论（原文保留）

用户 09-25：「界面可以进一步改进，我装了 AQVision，你读取看看」。只读了它的中文手册（29 页、369 张截图）、
示例截图、配置与目录；**没启动它、没反编译 DLL、没解析 .aqproj**。

**结论**：它的界面整体不比我们先进。值得学的只有两件——跨模块引用靠「选」不靠手敲；
该看的状态常驻一处（模块对话框底栏「执行·OK/NG·耗时」、状态栏运行时长/内存、设备连接胶囊）。

**对照中挖出的 Quartz 真缺陷，我已亲手核代码坐实（均未修）**：
- **A1 滚轮划过顶栏就换型停线**：`TopBar.cpp:58` 订 `QComboBox::activated`，注释以为它"只由用户选择触发"——
  但 Qt 的 wheelEvent（下拉未展开时）与方向键**都会发 activated**；直通 `RunWindow.cpp:427` → `switchTo`。
  另：换型会静默丢掉生产态双击改的上下限（内存里、关窗才落盘）。
- **A2 注销不退调机态**：`RunWindow.cpp:104` userChanged 只 `applyRoleLayout()`；启动又按上次模式恢复（`:377`）
  → 可出现「操作员 + 调机态」。
- **A4 Ctrl+S 永不触发**：挂在 `FlowEditController`（`FlowEditController.cpp:250`，WindowShortcut），
  窗口收敛后该控件**从不 show**（`surfaceSelf` 早返回）。另：流程清单双击「只跑本节点」没接线。
- **A5b 停用节点在生产检查项表显示红底「失败」**：`FlowEngine.cpp:110` 给 Skipped 写 strErr →
  `NodeErrors.h:17` 只看非空 → `CheckItemRows.cpp:75` 画成 Ng。用户方案停着 7 个节点 = 每帧 7 行红。
  （与 09-23 修的 HeadlessRunner Skipped 算 notOk 是**同一个病的第三处**）
- **A7 改限小窗预填陷阱**：不限那边预填当前实测（`LimitEditDialog.cpp:43`），写回只比「≠原值」（`RunWindow.cpp:1300`）
  → 只想改上限、直接点写入，**下限被写成当前实测值**，约一半件在这项判 NG。

报告另列 A3（单跑节点丢基准 / 粘贴参数串线 / 配方缺省参数不可见）、A6（节点设置窗口常驻本节点结果+耗时胶囊）、
A8（底栏运行时长内存、P95、搜索、程序图标等小项）；B 档 8 项需用户定（像素读数、引用改成选+改名同步、
通信状态常驻、按钮语义、预览切输入/输出图、闲置降权、配方对比、判定总表）；C 档不建议照搬（停靠面板、
设备各开对话框、UI 设计器另画操作员画面——与窗口收敛相反）。
全文在工作流输出里（临时目录，可能被清）：`…\tasks\wpdtwtii4.output` 的 result.report。

## 1. 当前任务主题

界面线（worktree `ui-template-wizard`，分支 `worktree-ui-template-wizard`）。
09-23 白天→傍晚：窗口收敛收尾 → 工具目录整理 → 一条「假设」被验伪 → 新增去模糊节点。

## 2. 本轮提交（倒序，**均在 worktree 分支，尚未推 origin/main**）

| 提交 | 内容 |
|---|---|
| `9822d9f` | **新增「去模糊」节点**（单图变清楚：锐化 / 去散焦 / 去运动模糊） |
| `a042cfd` | 算子 README 补齐订正 + 写下「新增算子检查清单」（九步） |
| `71661e5` | 工具目录新增「匹配」分类，三个匹配算子并排 |
| `54ebf41` | 拟合直线：把注释里写着「这是假设」的那条**验掉，结果它是错的** |
| `efbb1d5` | 「模板设置」「标定」还在读被藏起来的左栏——按钮与提示都在说假话 |
| `e862242` | `EditorWindow` 改名 `FlowEditController`（上一版 HANDOFF 里"需要你拍板"的第 1 条，已做） |

闸门每次跑齐五道：全量构建 0 error **且 0 warning**（`CMAKE_EXIT` 单独取）、
全量用例（现 **1088 passed / 0 failed / 1 skipped**，25065 断言）、
无头 `aa_corner` 20 帧 `ok=20 pass=20`、GUI 干净退出 + 当日 `[ERROR]` 0 条、
**调机态实机截图复查**（`scripts/shot_setup.ps1`）。

## 3. 「去模糊」怎么用（现场接法）

放在 **工具目录 → 采集 → 去模糊**（挨着光度立体、景深融合）。

| 方式 | 在干什么 | 什么时候选 |
|---|---|---|
| **锐化** | 只把已有边缘对比度拉高，**不恢复信息** | 图只是"有点发软"。最快最稳，绝不出鬼影 |
| **去散焦** | 真维纳反卷积，给**模糊半径** | 对焦没对准 |
| **去运动模糊** | 同上，再给一个**方向角** | 飞拍没停稳 / 传送带上抓拍 |

- 关键参数只有一个：**模糊半径**。从小往大调，**看到边缘旁出现一圈鬼影就退回去一点**。
- 输入图键缺省 `图像源.image`；下游指到 `<本节点名>.image`。
- **限制（重要）**：整张图用**同一个** PSF。现场「工件有高低差」造成的模糊各处不一样，
  这一档救不了——那是景深融合的活。两者不是替代关系。

## 4. 需要你拍板 / 我没动的

> **09-23 23:45 更新**：下面第 1、2 条**都已做完并提交**（`cfb9ede` 多键界面缺口、
> `9fd910a` 节点健康闸门），用户方案也已按他的授权修好并用新闸门验收通过。
> 两条保留在这里是因为它们记录了「为什么这么改」，下一会话读一眼即可，不必再做。

1. ~~**⚠ 用户方案 `default.json` 现在起不来**~~（09-23 22:2x 实证，退出码 4）。**已修**：
   补键到 3 个 + 停用，`NODEHEALTH … verdict=PASS`。原始诊断保留如下——
   用户 21:16 说「不换保留着」，我照办**没动他的文件**；随后查证 + 实机实证发现：
   末位节点「景深融合」`enabled=true`、`imageFrom` 只有一个键 `图像源.image`，
   而它硬要求 ≥2 层（`EdofParams.cpp:84`）。这个校验发生在 **applyParams**，
   而 `FlowEngine::instantiate`（`FlowEngine.cpp:58`）任一节点 applyParams 失败就整份
   `return false` —— **工位起不来，一帧不采，试跑/单节点运行也全挡住**。
   拿副本实测三种做法（原文件只读）：
   - 只勾「停用」→ **仍 exit=4**。`instantiate` 的循环**不看 `bEnabled`**，救不了。
   - 只把图键补到 3 个 → 起得来，但 `ok=0 pass=0 **notOk=5**`，每件判 NG。
   - **补键 + 停用 → `ok=5 pass=5 notOk=0`，干净。这是正解。**
   日志是 `[WARN ]` 带 5 秒节流，**不是 `[ERROR]`**——我们那道「当日 [ERROR] 0 条」的
   闸门**发现不了一个长期失败的节点**，闸门该补。不停线（单机，停线闸根本没建）。
   **等用户拍板才改他的文件。**
2. ~~**⚠ 多键算子在界面上配不出合法状态**~~ —— **已修**（`cfb9ede`）：算子加 `bMultiKey` 声明，
   面板渲染成「文本框 + 选择…」有序选择器，连线不再碰多键值。原始诊断保留如下——
   `PropertyModel.cpp:113` 把 `imageFrom` 强制渲染成**单选下拉**（候选恒为 `<节点名>.image`），
   敲不进逗号分隔；`FlowCanvasModel::setImageInput`（`FlowCanvasModel.cpp:233`）
   在连线时**无条件覆盖**成单键，还给一句成功语气的提示。
   景深融合（≥2 键）、光度立体（≥3 键）因此只能手改 json。**这个要修。**
3. **`imageToWidget` 与 `set_part` 的一个像素口径不一致**——**需要实机核**，本机看不出来。
4. **第二批参数精简**还没做（第一批已做）。
5. **各向异性缩放**留着 / 删掉 / 藏起来，三选一没定。
6. **两个 3D 算子属 HALCON 3D Metrology 模块**。本机跑得通，
   **现场那台机器的授权仍需确认**——没授权时节点报一句可读的话而不是崩溃。
7. **本分支尚未推 origin/main**，也未合入。要不要推，等你说。

## 5. 今天踩出来、已写进 DEVLOG 的纪律

- **注释里写「这是假设」不是免责声明，是一张欠条。** 拟合直线那条假设验下去就是错的
  （量测区中心差一个切向半宽 = measureWidth）。
- **判据宽到能容下缺陷，就不是判据了。**（昨天的，今天又救了一次）
- **参数建立在错误模型上时，正确做法是删掉它，不是调它。** 去模糊原有个「核尺寸」，
  实测 PSF 必须与图同尺寸（`#3117`），那个参数连同它的跨键校验整个删除。
- **清晰度不能用梯度均值**——模糊后它反而变大。要用平方（Tenengrad）。
- **新增算子照 `src/06检测工具/README.md` 末尾的九步清单走**，
  `scripts/check_tool_table.py` 会核对目录与表是否一致（现 39/39）。

## 6. 现场规矩（务必保留）

- `git add` 只列具体路径，**绝不 `-A`**；暂存与提交同一条命令并核对 `--staged --name-only`。
- 每次改动后写 DEVLOG，**时间取真实系统时钟**（曾漂过一次，返工九条）。
- 动桌面前先看 `audit.log` / `quartz.log` 和 `Get-Process quartz`——用户可能正在用。
- 一次性文件一律进 `.tmp_test/`，做完删掉。
- **不碰用户的 `build/Debug/recipes/default.json`**，除非他明确同意。

---

## HALCON 优化线（2026-09-28，分支 `claude/halcon-optimization-worktree-a27b8a`）——署名追加，不改上面界面线的交接

> 保存时间: 2026-09-28 17:26
> 触发原因: 用户 09-28 确认「推送、开 PR、合并、清理」——已推送并开 **PR #6**，本节随 PR 一起合入 main

1. **任务主题**：按公众号「机器视觉世界」文章思路做 HALCON 优化（用户 09-28 选方案 A；微信风控下裁定「先出方案、按需补读」，读全文 3 篇 + 41 篇目录）。
2. **已完成**：P1 `82de9c5`（NCC 彩色图 TDD、搜索区 + 超时、试跑线程预算）/ P2 `8932af3`（表面纹理滤波器缓存、成像质量先限域）/
   P3 `dc3086b`（差分比对：异常不作废 TDD、改阈值即时生效 TDD、亮暗分开、检测区）/ P4 `aa30462`（文档、NCC 登记跟随基准）。
   闸门：`cmake --preset vs2026` + 全目标构建 0 error / 0 warning；全量 **1390 例 0 失败**（断言 30652）；节点体检 PASS。详见 DEVLOG 与 `src/06检测工具/README.md` 末节。
3. **已合进 main（PR #6）**：https://github.com/rhine311014/Quartz/pull/6 ；合并后删远端 / 本地分支、移除本工作树（用户要求）。本线无未完成项。
4. **不在本次范围的遗留**：① 约 20 个节点的算子只收单通道图却不转灰度（已开任务卡）；② UI 线程上模板训练的线程预算（归界面线）；
   ③ NCC 可上 GPU（26.05 文档标了 compute devices），未启用；④ 其余 37 篇文章按需补读（每 1～2 篇要用户过一次拖动验证）。
5. **下次会话**：本线无遗留；第 4 条各项已有去处（任务卡 / 界面线 / 另立项 / 按需补读）。
6. **需知悉**：差分比对阈值改为跟随配方（事后改过阈值的已训练配方，结果会变）；NCC / 差分比对参数表加键 ⇒ 参数签名变化，主从同版本升级；
   与界面线 ⑤b 分支预演合并只有 DEVLOG 顶部冲突。

---

## HALCON 讲义精读线（2026-09-29，分支 `worktree-halcon-course-hardening`）——署名追加，不改上面各线的交接

> 保存时间: 2026-09-29 14:55
> 触发原因: 用户 09-29 确认「合 main 后推送、开 PR、合并、清理」——同步 main 后推送并开 **PR #10**，**本交接随 PR 一起合入 main**

1. **任务主题**：用户 09-29「读取 E:\DevelopmentTools\halcon\实战说明参考」→「全部精读」（29 门讲义）→ 批准「A：P1～P5 全做」。
   讲义本身不可当 API 参考（可信度 1～3 分），只采用对 26.05 文档 / hrun 实测核过的项。结论与落地见
   [`docs/HALCON讲义精读汇总-2026-09-29.md`](docs/HALCON讲义精读汇总-2026-09-29.md) 第六节。
2. **已完成（基于 `f13ab33`，随 PR #10 合进 main）**：
   - P1 `cd54668` 标定：远心位姿 #1307（TDD）、板厚 / 工件高补偿（**编码板 z 轴朝相机，方向按位姿判**）、官方采图门槛（只出建议）、84xx 中文原因 + 放宽重试、向导编码棋盘格模式；
   - P2 `0a614a8` 节点：OCR 亮字（TDD）、形状匹配彩色图（TDD）、二维码 aborted / 等级 -1（TDD）、16/27/32 单帧上限（ScopedOperatorTimeout）、参数提示改正；
   - P3 `2b33802` 引擎：库与授权上日志和关于框、授权错按码判、30 个算子错误带算子名；
   - P4 `f635bad` 性能：超时开销与 int_zooming 实测维持缺省；实数 FFT 优化数据持久化 `--optimize-fft`；
   - P5 `0bd0e0e` 文档：部署红线、讲义汇总入库、README；**更正 P2 的 B5 误判**（框外的码要剔除，TDD）与 **P3 授权码漏了 23xx 段**
     （用例双向逐条核 HErrorDef.h；这项是先改后补用例，事后补了 2 条变异、各自变红）。
   - 同步 main（PR #9）`bb9273f`：只有 DEVLOG 顶部冲突（按时间倒序拼）；三个匹配节点与本文件自动合并，逐个核过落位。
   - 推送并开 **PR #10** https://github.com/rhine311014/Quartz/pull/10（MERGEABLE / CLEAN，仓库无 CI）；用户确认合并，合并提交用 `git log --merges -1 origin/main` 查。
   闸门：每段都是全目标构建 0 error / 0 warning + 全量用例 0 失败；合并后的树全量 1567 例 / 36509 断言 0 失败、节点健康 8 节点 PASS。
3. **未完成 / 另立**：
   - 合并后删远端 / 本地分支、移除本工作树（用户已确认「清理」）。
   - `C:\qb2`（P4 基准程序的构建目录）沙箱保护 C 盘根目录不让删，要用户手动删。
   - **OCR 对 16 位图**（范围外、未实测）：分割阈值写死 0–255、节点里没有 16 位转换，12 / 16 位相机的图会分错却不报 Failed，
     `TestUint2Guard` 只判「不比 8 位更糟」照不出——已开成独立任务芯片「修 OCR 节点对 16 位图的分割」（先写复现用例确认再修）。
4. **已定的决策**：用户 09-29 选「合 main 后推送、开 PR、合并、清理」；标定向导的界面改动（第四张模式卡片、按模式藏行、板厚 / 工件高两栏）
   只有逻辑用例覆盖、没在运行中的界面上目测过——用户选「合并后我自己看」。
5. **下次会话**：讲义精读线已结项。没做的项（A5 / A6 / A8 / 22 按标定校正要动 ICalibView 的 ABI；B7 停机中断属架构线；C4 / C5）
   见汇总第六节末尾，要做先问用户点题。
6. **需知悉**：
   - **参数签名变化**：16 / 27 / 32 新增 `timeoutMs` 键，10 / 35 的 `dynOffset` 下限由 0 / 1 提到 2（旧配方里的 0 / 1 会被钳到 2 并落 WARN）——主从机须同批升级；
   - 二维码：**码中心不在读码区域内的码现在会被剔除**（原来会被计数），个数项写明「框外还读到 N 个码」；
   - 关于框正文由六行变八行（新增「HALCON 授权」「HALCON 库」）；
   - 部署：加密狗机器必须装 CodeMeter Runtime，任何 HALCON 线程不许实时优先级（见 `docs/部署红线-HALCON.md`）。

---

## GL 引擎显示 16 位图（2026-09-29，分支 `claude/hopeful-dhawan-ed0e6f`）——署名追加，不改上面各线的交接

> 保存时间: 2026-09-29 19:45
> 触发原因: 用户 09-29 19:44「合并」——**PR #8 合进 main**，本节随 PR 一起合入（合并前 `git fetch`：main 自 PR #10 的 `beb80ee` 没动，PR MERGEABLE / CLEAN）。
> 上一版（16:00）：工位格读数提交 `e2c8f2f`，同步 main（PR #10，合并 `260853b`）后从零验证通过，推送到 PR #8

1. **任务主题**：GL 视图（`src/09界面/图像视图/`）显示 16 位及其它非 byte 图。16 位图主任务（存图 PNG、浓淡 / 读码 / 表面纹理、TestUint2Guard）
   已随 PR #7 合进 main；本分支起于 main `338de79`，提交 `5c32ab4` 后同步 main（合并 `8bde2b5`，源码无交叠，只 DEVLOG 顶部冲突）。
2. **已完成**（用户 09-29 确认方案 A 后连续执行）：`ImagePyramid` 按像素类型备 8 位显示层（byte 零拷贝 / 数值类型 scale_image_max / int1 先转 int2 / 语义类型拒绝并点名），
   原图另存供读数（`GetGrayval`，出参 double）；`GlImageView` 读数信号第三参 `nGray` → `bOnImage`、值写法共用 `pixelValueText`；`ViewToolBar` 接线。
   口径实测：HalconView（disp_obj）画面与 scale_image_max 逐像素相同、常数图都 128；20 MP uint2 转换中位 7.0 ms。
   闸门：全目标构建 0 / 0；全量 **1397 例 0 失败**（断言 30745）；变异 6 条全红。细节见设计稿 `2026-09-13-quartz-h1-gl-image-view-design.md` §13 与 DEVLOG 09-29。
   **实机冒烟**（用户同意）：本工作树构建 + 探针方案（图像源读 smd_capacitors_01..04 → 判定），`view/engine` 分别 gl / halcon 各跑约 20 s 截图、都干净退出；
   两个引擎画面一致（灰度分位数相差 1～2 级；HalconView 1:1 吸附、GL 铺满格子是既有差异）；日志「底图无法显示」0 条、[ERROR] 0 条；注册表只动 run/autoStart 与 view/engine、跑完还原，前后导出逐字一致。
   **从零验证**（`8bde2b5`，`git archive` 1239 个文件）：全目标构建 0 / 0 → 全量 **1531 例 0 失败**（断言 33951）→ 节点健康 PASS。
   **PR #8** https://github.com/rhine311014/Quartz/pull/8 （MERGEABLE / CLEAN，仓库无 CI）。
   **工位格读数（09-29 午，追加到本分支）**：先同步 main（PR #9，合并 `7c95c74`，只 DEVLOG 冲突）；`ImagePyramid::readoutText` 纯函数（与 HalconView 同一写法，TDD）、
   `GlImageView::cursorReadout`（离开只报尺寸 / 换帧重读 / 去重）、窄接口第八件 `ImageViewPort::setReadoutSink`、`StationTile` 状态条读数胶囊（ElidedChip，进图显示、离开收起，QPointer 守）。
   闸门：全目标构建 0 / 0；全量 **1545 例 0 失败**（断言 34103）；变异 5 条全红；新构建 gl 引擎跑 5 分钟、halcon 引擎跑 20 秒都干净退出、日志无错。设计稿 §13.1（D-19）。
   **补测试（09-29 下午，用户「OK，你补测试」）**：桌面控制申请两次都返回拒绝（对话框挂约 5 分钟、随程序关闭失效），改用离屏驱动程序验证真正的 StationTile / 弹出窗口：
   照出窄格截尾把灰度值截掉 → `ElidedChip::setElideMode` + 工位格读数设 `Qt::ElideLeft`（缺省不变）；修后 24 项全过（243 宽仍显示「…39 · 灰度 197」）。
   **推送前从零验证**（`260853b`，`git archive` 1241 个文件）：全目标构建 0 / 0 → 全量 **1575 例 0 失败**（断言 36620）→ 节点健康 PASS。
3. **未完成**：~~合并 PR #8~~——**09-29 19:44 用户「合并」，已合进 main**（合并提交见 main 的 git log）；可选：离屏驱动程序做成常驻的 QApplication 界面用例（现在是一次性的，已删）。
4. **不在本次范围**：150 MP 级 16 位实况（约 50 ms/帧，要接 HC2 DisplayWorker）；real 含 NaN 未特判；宿主接口 `src/11宿主/HostImage.cpp` 仍只认 8 位（给上位机的原像素出口，转 8 位会丢数据）；
   两个引擎在像素边界上可能差一格（半像素口径差，09-23 记下，未动）；GL 读数条 `ViewToolBar`（按钮 + 读数）仍未接入界面——工位格读数走的是 setReadoutSink，不经它。
5. **过程发现**：`scripts/shot_setup.ps1` 用 `New-Item -Force` 建已存在的注册表键——实测会清空键下全部值与子键，夹具每跑一次都可能抹掉用户同键下的其它设置；
   任务卡开出的另一会话已修（分支 `claude/friendly-jang-f5e7d2` 提交 `76d66d6`，推没推、合没合以仓库为准：`git branch -a --contains 76d66d6`）。
   另：工具默认沙箱里起的 GUI 无窗口、不落日志，实机验证要关沙箱（先征得用户同意）；桌面控制申请没人应答时会随目标程序关闭返回「拒绝」，别反复弹，改用离屏驱动程序。
6. **下次会话**：本线无遗留（PR #8 已合）；第 3 条可选项、第 4 条各项要做先问用户。

---

## 规范审查整改线（2026-09-29，分支 `worktree-code-standard-remediation`）——署名追加，不改上面各线的交接

> 保存时间: 2026-09-29 23:02
> 触发原因: 里程碑（P0 / P1 / P2-a / P3 全部完成并本地提交；**未推送**，等用户决定推送 / PR / 合并）

1. **任务主题**：用户 09-29 给《高质量C++/C编程指南及编码规范》（E:\BaiduNetdiskDownload，2003 年，250 页）要求「审核项目架构是否规范」。
   七个维度审查（origin/main `beb80ee` 只读快照）后用户选「新开工作树全做」，并裁定：用户表读坏回退备份、两份都坏只剩操作员；
   分层以设计文档为准（07 适配层不是唯一通道）；**P2-b 高冲突重构等设备线（M9）合进 main 后再做**；
   CLAUDE.md 的命名 / 注释冲突**用户自己改**，本线不碰。基点 `8ddea32`。
2. **已完成（四个本地提交）**：
   - P0 `e5e07b8`：八个真实缺陷，逐项先红后绿（用户表 / 宿主启动超时 / 均值冻结 / 提边阈值截断 / 界面槽无兜底 / HException 丢码 / 三处隐患 / 异常屏障）。
   - P1 `1111947`：`QT_CC_WARNINGS` 打开后 104 条收窄清零（**顺带查出 PLC 写值把有限超大值写成 0 的真缺陷**：MSVC 的 llround 超范围返回 0）；
     `/w44062` 漏枚举告警（零条）；新增 TestSourceRules（分层 / 插件互依 / 界面直调绘图 / 注释行号）；64 个文件 110 处注释行号改符号名。
   - P2-a `75511f8`：FlowEngine::run 拆成 FlowRun 类；PLC 编解码、资产锁、dbl() 收进 06/00公共（资产锁顺带给三个算子补上键规范化）；
     kUnlimited 常量；README 对齐现状（02引擎 / 10应用 / 11宿主 / 顶层目录表）。
   - P3 `c0f977b`：`.clang-format`（只用于改动行，`git clang-format`）与 `.editorconfig`；run_tests.ps1 补 BOM；README 编码约定补四条。
3. **未完成 / 留给 P2-b（设备线合进 main 之后）**：组合根抽库（11 宿主依赖 10 应用）、拆 main()（1258 行）、SolutionAssembler / LinkAssembler / RunWindow
   等上帝类、相机回调异常屏障、全仓约 450 处 ±1e9 换 kUnlimited、**LogThrottle 从 01 下沉到 00**（要改 03相机两个头文件的成员声明，
   与设备线冲突，TestSourceRules 里两条例外保留并注明）。
4. **需知悉（跨线影响，合并时要告诉各线）**：
   - **顶层开了 `QT_CC_WARNINGS` 与 `/w44062`**：别的线合进来时，它们新写的代码里的收窄（qsizetype→int、double→Hlong 等）与漏枚举会冒成告警，
     按零告警纪律当场修（修法见 P1 提交说明：局部变量改 qsizetype，接口是 int 的在边界显式转换并写明理由）。
   - **TestSourceRules 会拦新违例**：新写的注释不要写「某文件.cpp:行号」（写函数 / 成员名）；界面层新文件不要直接包含 02引擎 / 05主从 的头；
     插件之间不要互相包含或互编源文件。例外清单只许删不许加。
   - `src/tests/TestAbi.cpp` 的跨 DLL 结构尺寸快照：**设备线改了 `abi/Frame.h`**，合并时这条会红——确认后在同一个提交里 kAbiVersion + 1 并更新快照。
   - P1 改了 `03相机` 三个文件（AcquisitionWorker.cpp / CameraSpec.cpp / PluginCamera.h）与 `abi/Frame.h` 的**注释**（行号引用改符号名），
     设备线也在改这几个文件，合并时可能有纯注释冲突，按「保留两边内容、行号引用写成符号名」解。
   - 用户表：只有 `users.json` 与 `users.json.bak` 都不存在才建缺省账户；两份都坏时谁也登不上（产线照常以操作员运行），恢复步骤见 `src/08权限/README.md`。
   - 宿主 DLL 不再改上位机进程的环境变量；启动上限可由 `QZ_HOST_START_TIMEOUT_MS` 设。`NodeItem::setEnabled` 已改名 `setNodeEnabled`。
   - TestHeadless「缺省方案 20 条全部通过」在机器被别的会话压满时偶发多跑一轮（pass=21）；已抛独立待办，断言应改成不依赖停机延迟。
5. **下次会话**：推送 / 开 PR / 合并照例先问用户；合并前先同步 main（跨线提醒见上）。`C:\qb2` 是沙箱删不掉的旧临时构建目录，请用户手动删。
