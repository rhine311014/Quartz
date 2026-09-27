# 进度账本 — 09-25 AQVision 对照改进「按顺序全做」

用户 09-25 17:04「按顺序全做」。规格：scratchpad/aq_specs.json（kept[] 带 proposal/revisions/notes）。
每项：读规格 → 读代码 → 实现（缺陷先写失败用例）→ 构建 0/0 → 全量用例 → 节点健康闸门 → GUI 截图 → DEVLOG → 单独提交。
提交尾注：Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
**写 Python 补丁一律用 Write 建文件再 python 跑，不要 heredoc**（09-25 又被反斜杠折叠坑了两次）

## P1 五个已核实缺陷 —— 全部完成
- [x] A1 换型防误触（规格 #19）— 049ce8d
- [x] A2 注销退调机态 — 843f1ba（取舍：操作员开机退回生产态+提示；Debug 加 QUARTZ_DEV_LOGIN 给夹具）
- [x] A4 Ctrl+S / 清单双击 / 右键标快捷键 — 7caebd9
- [x] A5 — f48d7b8(A5b 停用不报失败) 5d7d0e6(A5c 卡片失败/NG) beb8961(A5a 对比度)
- [x] A7 改限预填陷阱 + 近 N 件依据 — 9b0d3ec

## P1 复查修正（workflow wf_d51192f8-52d：12 确认 / 1 一票 / 6 驳回）—— 全部完成
- [x] R1 cdec61a 生产态换型后编辑区不重载（decideFlowSync 记账-兑现）
- [x] R2 c50dcf7 AlreadyForked 丢流程层改动 + 配方存盘不清脏 + 回滚清脏
- [x] R3 ae01849 取消/降权回滚写串节点（ParamSnapshots 逐节点）+ 换配方作废 + 审计记错人（ScopedAuditActor）
      另挖出并修：稀疏参数取消退不回（两边按规格补齐再比）、取消后恢复 recipeUnset 标记
- [x] R4 ed58209 F5/F6 不先提交输入框（PendingEdit.h::commitPendingEdit，探针实测）
- [x] R5 688ae10 换型后停用快照重取 / briefNames 名单封顶 + 底栏提示换 ElidedChip / flowRowResultTone / 停用卡片不画红
- [x] R6 34c2003 改限 touched 加 textEdited（探针实测「预填 5 敲 5」valueChanged=0）/ nInvalid 口径

## P2 A 档
- [x] A3a e2a3c01 单跑节点丢基准
- [x] A3b 4968234 粘贴串线（NodeRefs）
- [x] A3c 17d19d0 配方缺省参数可见
- [x] A6 d66019c 节点设置窗口「本节点」胶囊 + 清单底部合计（规格 kept[2]）
      夹具 c6fdef9：QUARTZ_DEV_OPEN_NODE / QUARTZ_DEV_TRIAL（Debug）+ shot_setup -Window + **配方守卫**
      **事故 19:38**：夹具打开轮廓匹配触发多模板缺陷，关窗把改坏的模板清单存进用户 default.json；
        已按 audit.log 改前值逐字还原（verify_restore.py 核过、无头 PASS），坏的那份在 scratchpad/default.json.corrupted-by-fixture-20260925-1938
      缺陷修复 201e355：flatOwnerIndex + switchTarget 重定 m_nCurTpl（同场景复测：参数写入 0、配方未动）
      **要告诉用户**：动过他的配方（已还原）+ 这个 09-20 起就有的缺陷
- [x] A8 全部完成：ElidedChip sizeHint 9e89ccf（R5 回归 + 潜伏缺陷）· 底栏 fc1f160 · P95 7cea0d5 · 相机 chip 53fdb46 ·
      改参即跑 323da53 · 搜索 981f298 · 提示 b2bf310 · 系统设置 d22c69c · 图标 1600f9d
      未截图验证：A8d（改参这一步夹具驱动不了）、A8g（对话框要点击）、A8b（统计树工位段在折叠线下）

## P2 完成（20:25）

## P3 B 档（取舍按保守可撤回定，写进 DEVLOG）
- [x] B1 944cc1a 像素读数（夹具 QUARTZ_DEV_HOVER；投递 WM_MOUSEMOVE 不通已撤）
- [x] B2 06a4110 改名同步引用 + flowForApply 找回改名节点参数 + 点名其它配方 · 30cac38「选…」字段选择（夹具 QUARTZ_DEV_CLICK）· 4de7758 右栏「参数｜结果」
      注意：另一会话记下「画布绑定的 imageFrom 应用时被 flowForApply 覆盖」已作任务芯片交用户——同一函数，本分支 B2 改过
- [x] B3 5db6cbd 通信 chip + 10 秒报警（trackCommLinks）+ 新增报警落日志；夹具 -Solution；探针方案 .tmp_test/comm_probe 实测
      没做：统计面板「通信」分组（要改 RuntimeStats，留架构线）
- [x] B4 6ea8f0d 禁用态可辨且压过主色 / 预览琥珀 / 对话框缺省键主色 / setButtonTone；夹具 QUARTZ_DEV_CLICK 顺序点
      截图存 scratchpad/shots（给用户过目）；预览要真相机，琥珀态没截到
- [x] B5 0726c68 预览「底图 | 输入 | 输出」（执行器带回全部图、HalconView 显示替身、NodeImageViews 纯函数）
      截图 shots/b5_output.png、b5_input.png（输入确为预处理输出）；编辑器预览条未接
- [x] B6 1f01a7b 闲置退回操作员（缺省关、15 分钟、30 秒预警、模态框先 reject 下次再降）+ 弱口令「现在修改 / 稍后」
      截图 shots/b6_settings.png；弱口令弹框与闲置到点未截图（夹具敲不了口令、等不了 15 分钟），纯函数用例覆盖
- [x] B7 558796d 配方管理「与正在跑的对比 / 看没存盘的改动」（只读；Solution 对 Solution；资产按内容 SHA-1）
      截图 shots/b7_diff.png（用户 default.json 对 aa_corner：14 项）；推参数到其它配方未做（Ruling B7）
- [x] B8 e43893f 调机「④ 判定」上下限总表（setParam 不落盘、全部按图集、撤回本页、从机只读）+ ②④ 右栏摆本步面板（原先根本看不到）
      2854ceb 顺带修：预览摘要 QLabel 把主窗口撑到 2282 px（改 ElidedChip）
      截图 shots/b8_sheet2.png、b8_step2.png；夹具 QUARTZ_DEV_STEP
## P3 完成（22:50）

## P3 复查（workflow wf_1df2c38e-be6：4 找 + 4 唱反调；确认 23 条 = 1 high / 9 medium / 13 low，驳回 2 条）—— 全部修（23:38）
- [x] R7 b094a42 编辑器：改名映射被新节点覆盖（high，RED 8 条）· 面板按方案名找节点 · 「选…」候选改用方案流程 · 参与节点空=全部 · 改名守卫查引用 · 换工位刷结果页
- [x] R8 7c8476c 总表/对比：换型作废撤回与图集统计 · 确认后按此刻的表重算 · 别处改限延后重建（实测沿用快照）· 钳位照实说 · recomputeSeen · 对比兜底说对
- [x] R9 3b49261 底栏/权限：停线写「通信 已停」不报警 · 弱口令框被关不算稍后 · showHint(0) 真常驻 + clearHintIf · 改口令回车一次 · 通信格 ElidedChip · 单调时钟
- [x] R10 ccdae20 预览：单跑不收下游旧图（RED）· 输出按键记 · 读数尾沿 · 换图即重读
- 驳回：节点设置标题行撑宽（算不出溢出）；「闲置降权」审计记在被降权的工程师名下（审计上下文本该是他）
- Ruling R7: 「选…」候选改用方案现行流程 — 面板写的是方案，候选必须同一命名空间 — 代价：刚连还没应用的线不算上游
- Ruling R9: showHint(…, 0) 改真常驻 — 三处调用本意都是常驻 — 代价：「换型中」要在换型结束时按前缀收（已加）

## 09-26 续（用户「继续」）
- [x] B5 后半：编辑器预览条接「底图 | 输入 | 输出」（只在本地结果态开放；夹具 QUARTZ_DEV_SELECT）——截图 shots/b5b_editor.png
- [x] R7–R10 修复提交的对抗复查（wf_03c95c61-9c5）：确认 6 条（1 medium / 5 low）、驳回 0 → R11 全修
      medium = 删节点不清改名映射（R7 引入）；其余：选…值列换名、在途批次作废、读数尾沿、弱口令 Esc、通信格压缩
- [x] 09c6308 + 73ad650 的复查（wf_0ac2726a-075）：编辑器 2 条（换选节点预览不跟 medium / 替身在时重跑重置缩放 low）→ R12 f13f669 修；临时根 0 条（1 驳回）
## 09-26 完成（08:34）：全量 1192 通过、0 warning、节点健康 PASS、回归截图 shots/r12_editor.png

## 09-26 下午（用户再次「继续」）
- [x] B7 后半 c9d9404：对比表勾选列 +「把勾选的 A 值写入其它配方…」（RecipePush 纯函数 + RecipePushDialog；目标 = 同一流程的其它 .recipe.json，不含正在跑的；先备份再原子存、逐键审计）——截图 shots/b7b_diff.png（推参数窗本身没截：要在用户 recipes 目录放 .recipe.json）
- Ruling B7 后半: 目标配方没设定过的节点整节点跳过、不凭空造稀疏参数；只写那一个键不补全量；老格式整份方案不参与 — 代价：用户现场的 default.json 要先「另存为新配方」才有目标
- [x] R11/R12 的复查（wf_3d17545b-0f7）：确认 4 条（3 medium / 1 low）、驳回 1 → R13 修完 `807135b`（截图 shots/r13_editor.png：锐化输出视图 640×512 照旧）
- [x] c9d9404 + 807135b 的复查（wf_e04cd422-680，中途额度用尽、换 Opus 5.5 续跑）：16 条候选去重后确认 7 条（1 high / 3 medium / 3 low）、驳回 3 → R14 修完 `48d2b95`（high = R13 把 selectNode 挪进 runLocal 后改参自动重跑拽回选中；全量 1197、节点健康 PASS、截图 shots/r14_editor.png 与 R13 一致；无改动用例做了变异验证）
- [x] R14 的复查（wf_93d58ba7-f7e）：3 条候选全确认（反驳者一致定 low）→ R15 修完 `e3067b5`（预览只按此刻选中写；跑的途中改名作废在途结果并提示；「无改动」用例改成字节必变，变异验证「不备份但总是重存」会红）
- Ruling R15: 跑的途中改名 → 作废在途结果而不是逐处改写结果里的节点名 — 结果里按名的有标量表、图表、画布摘要、叠加，改写面太大；删掉再拖入同名也会错配是 09-09 世代设计的既有局限，不在范围 — 代价：跑几十秒的算子途中改名要重跑一次
- [x] R15 的复查（wf_906a86bd-7d3）：确认 1（low：改名作废过宽）、驳回 2（R15 之前就有：作废后 sticky 运行提示挂着、重载后画布与控制器选中脱节——根因清楚，一并修）→ R16 `7131cf3`
- [x] R16 的复查（wf_c9079aa4-318）：0 条确认、1 条驳回（「运行到此」截断点后的节点也在名单里 = 有意的保守超集）→ 只订正注释 `e9c08c1`；**复查收敛**
## 09-26 完成（15:28）：HANDOFF `bcb6312`；全量 1197 通过、0 warning、节点健康 PASS；.tmp_test 已删
## 09-26 18:5x 用户「先把分支合并推PR」：落后 main 0（无可合入）；全新目录 configure + 从零构建 0 warning + 全量 1197 通过 + 节点健康 PASS 后推送；PR #1 https://github.com/rhine311014/Quartz/pull/1 （65 提交，MERGEABLE/CLEAN，无 CI）；HANDOFF f2fbcc0；**PR 未合并，等用户确认**
## 09-26 21:24 用户确认后 PR #1 合进 main：合并提交 5cfb43c（与 f2fbcc0 零差异），本分支快进后 HANDOFF b8b1a19 已推；gh pr merge 放行规则被自动模式按「改自身设置」拦下，交用户自己加

## 取舍记录（Ruling）

P3 各项的「要你定」按保守可撤回裁定（20:27）：
- Ruling B1: 读数先挂 PreviewStrip（调机预览 + 节点设置两处），生产网格不加；读数注明「底图」（真实输入图要等 B5） — 代价：生产格没读数，要时再加
- Ruling B2: 改名**不迁移**其它配方文件；改名前若其它配方里有这个节点的参数，弹窗点名「N 份配方会按缺省跑」由用户决定 — 代价：用户确认后那些配方回到缺省（切过去有 A3c 提示）
- Ruling B3: 只读轮询通道 state()/retryCount()，断开时刻由界面首次观察到的时间记（不动 04通信）；报警走 AlarmCenter、恢复不自动撤销 — 代价：时刻精度≈1 s
- Ruling B4: 按钮外观改动留在本分支，两套主题截图随交付；单帧不改琥珀（不停产），预览改琥珀（停检） — 代价：合并前用户要过目
- Ruling B5: 输入/输出切换用两段式小开关而非页签（页签撑宽预览条）；几何校正下游坐标系问题不在本条 — 代价：无
- Ruling B5 修订（22:09）: 改三段「底图 | 输入 | 输出」——审查意见：「输入 = 底图」会误导（输入取 imageFrom）；多张输出加下拉；试跑失败画面不动；编辑器预览条不接（实况/冻结两态要与 StepGate 协调）— 代价：编辑器里还看不到输出图
- Ruling B6 补（22:21）: 到点时模态框开着 → 先 reject、下次检查再降（不在嵌套事件循环里降权；只等不关=没降）；新口令至少 4 位 — 代价：人走开时框里没确定的输入丢掉
- Ruling B6: 闲置降权缺省**关**、开了缺省 15 分钟；弱口令（口令=用户名）登录后弹「现在修改 / 稍后」，稍后则每次登录底栏提醒 — 代价：缺省账户风险仍在直到用户改
- Ruling B7: 只做**只读**配方对比；「推参数到其它配方文件」暂不做，留给用户定 — 代价：少一半功能
- Ruling B8 补（22:49）: 放进调机「④ 判定」这一步（窗口收敛），不另开窗；②④ 两步右栏摆本步面板、其余步摆属性面板 — 代价：②④ 步时属性面板让位
- Ruling B8: 判定总表写回走 setParam（热更新 + 置脏），不单独落盘，与节点设置窗口「确定不存盘」全局口径一致；从机工位只读

- Ruling: 规格#14「底栏停用 N 计数」挪到 A8 与底栏改造一起做——底栏有不省略标签，撑屏风险（R5 已把提示换成 ElidedChip，A8 再加 chip 时同样要会让路）
- Ruling: R3 换配方时节点设置窗口直接关、不回滚——快照属于旧配方，退回去就是把旧值写进新配方；换型前的改动已随「先存」进了旧配方 — 代价：工程师要重开窗口
- Ruling: R3 审计用临时换用户名（ScopedAuditActor）而非给 setParam 加参数——主线程几毫秒窗口里别的线程远程改参会被记成「系统」，可接受 — 代价：极小概率误记一条
- Ruling: R4 commitPendingEdit 只放用户触发的入口，不放 runLocal——自动试跑也走 runLocal，会在用户打字时抢焦点
- 已查（22:54）: 浅色 / 深色生产态今天都显示出厂布局的「统计」（出厂表 ScreenLayout.cpp:110/114：统计可见、SPC 同格缺省不上屏），与主题无关；A5 那张深色图显示 SPC 的来源复现不出来（没有 .layout.json、注册表无 ui/screenLayout、审计无布局改动），不改代码。对比图 shots/spc_compare.png
- 已修（09-26）: 测试污染 audit.log——TestHostApi 的探针 root = exe 目录；改临时根 + 拷两个插件，全量跑完行数不变

## 09-26 晚（用户「继续」）：D1 画布侧参数改动被 flowForApply 覆盖（节点化评估挂着的那条）
- 静态坐实：已有节点上的三个画布写入口（连线绑定 / 删除回绑 / 粘贴参数）应用或试跑即丢；复制参数 / 复制节点 / imageInputOf / imageKeyForUpstream 读的是装载时的旧值
- 设计 v1（值快照「后写者胜」）→ 评审 wf_4a1f8a1d-b99：26 条候选 25 条成立，判不可行（setParam 补齐/钳位让值比较失效；撤销重新快照压过面板；删除宏里映射时序）
- [x] P1+P2 `4fe74af`（未推）：flowForApply 对已有节点 extra 取方案（high：recipeUnset 复活、outputs 丢）；liveTargetOf（双击设置窗口用草稿名改错节点、同名换类型面板绑旧节点）；全量 1199、节点健康 PASS
- [ ] P3 设计 v2（pending + 事件式取消 + 同世代原样撤销 + 跨世代守卫 + 旧值宏外传入）→ 评审 wf_54e99ae8-afb 进行中；文档 scratchpad/design_draft_param_v2.md
- [ ] P4 骨架向导 / 清单上移下移补输入图绑定（评审 #24）
- 待用户定（记入 HANDOFF）：属性面板显示「画布待应用」；节点设置窗口看不到画布 pending；停用判定算通过与指纹（架构线）
- [!] P3 设计 v2 → 评审 wf_54e99ae8-afb：30 条候选 29 条成立，也判不可行（方案写入口大量不发 paramCommitted；训练空键误伤；设置窗口取消回滚不可逆；逐键合并拼出 min>max）。两轮共 118 个 agent。**停下问用户**：A 按语义拆（imageFrom 绑定暂存 + 粘贴参数直写方案、撤销带守卫）/ B 全暂存 + 组合根扇出 setParam 回调（动装配，架构线）/ C 已应用节点禁止粘贴参数 + 只暂存 imageFrom
- 用户 09-26 23:xx 选定方案 A（按语义拆开）
- Ruling D1-A: 输入图绑定随拓扑暂存（只登记 imageFrom，面板/设置窗口/运行画面明确改了该键才撤）；粘贴参数到已应用节点直写方案（LiveParamsCommand，撤销只还原仍是粘贴值的键，文件/区域/模板类键不搬）— 代价：画布上连线后、应用前，属性面板仍显示方案里的旧输入图键
- [x] D1 `3d3fdda`（未推）：A1 + A2；D1-A1 8 条 / D1-A2 2 条用例，两处变异验证；全量 1209、0 warning、节点健康 PASS、回归截图一致
- [ ] D1 实现复查 wf_4fb9da8c-d2f 进行中
- [x] D1 实现复查 wf_4fb9da8c-d2f：23 候选确认 20（high 1：粘贴直写方案带进草稿名空间的引用）→ D1-R1 `453179f`（未推）：planParamTransplant 不搬引用、缺省当前值、值没变不写、EditParams 闸、撤销计数按方案名、跨应用撤销改名不冲登记、删线改绑、角标刷新；三处变异验证；全量 1214
- Ruling D1-R1: 跨应用撤销时 SetImageInputCommand 旧有效值只在构造时取（删除宏里重算会换到方案名空间）；设置窗口「取消」回滚不恢复被撤的画布登记 — 均 low，记账不修
- [ ] D1-R1 复查 wf_de1f20fb-4c7 进行中；之后 P4（骨架向导 / 清单上移下移补绑定；reorder 的 vecRemove 仍直接 DisconnectCommand）
- [x] D1-R1 复查 wf_de1f20fb-4c7：4 候选全确认 → D1-R2 `f8209a7`（未推）：粘贴改回整份克隆 + toLiveNames 换方案名、引用没应用的节点整次拒绝、撤销粘贴放回登记；改名重做重拍快照；rebindKeyAfterDisconnect 纯函数（还有谁供着就不动）；同批删线不算剩下前驱；三处变异；全量 1217
- Ruling D1-R2: 粘贴到已应用节点 = 整份克隆（与粘到新节点一致），不单挡引用 — 拆开搬会拼出自相矛盾的参数组；代价：引用了没应用节点的剪贴内容要先应用才能粘
- [ ] D1-R2 复查 wf_0bceb176-c1a 进行中
- [x] D1-R2 复查 wf_0bceb176-c1a：7 候选确认 6（粘贴写引用：跨应用撤销/重做写回悬空旧名、与画布登记互踩、自引用；删线用例空断言）→ D1-R3 `7e2e386`（未推）
- Ruling D1-R3: 粘贴到已应用节点不写任何节点引用，剪贴引用须与目标有效引用相同，否则整次不粘 — 切掉「引用 × 撤销 × 世代 × 登记」整类问题；代价：引用不同的两个节点之间不能互粘数值（如两个读不同图的卡尺互抄阈值）
- [x] D1-R3 复查 wf_0adfc582-763：6 候选确认 3（引用比较不补缺省：剪贴缺键跳过=漏拒、目标缺键当空串=误拒；字面比误拒写法差异）→ D1-R4 `c047055`（未推）：每个引用槽都比、两边按 varDefault 补齐、canonRefValue 按格式归一
- Ruling D1-R4a: 复制时不按规格补全剪贴内容 — 会让草稿粘贴路径用缺省 imageFrom 盖掉连线绑定（悄悄读错图）；代价：源靠缺省跑的数值键粘过去不改目标（两条路径都有的既有行为）
- Ruling D1-R4b: 引用归一只抹写法差异，列表保留顺序、模板原样 — 多键输入图顺序即通道顺序；模板常量就是发出去的内容；代价：模板/判定右值常数不同照样拒（安全方向）
- [x] D1-R4 复查 wf_ed086dee-95c：4 候选确认 1（low，两视角独立报：LiveParamsCommand 重做不核引用）→ D1-R5 `c9417dc`（未推）：setGuard 每次 redo 先核，拦下不写、快捷键说原因
- Ruling D1-R5: 重做核、撤销不核 — 重做 = 再粘一次要过粘贴规则；撤销只还原本命令写过的键（后写者胜）；不用 setObsolete（第一次 push 被作废会让调用方读已删命令）；代价：画布改名后剪贴引用名旧了，重做会被误拒（安全方向）
- [x] P4 `c24a507`（未推）：rebindAfterReorder + reorderInChain 宏内改绑；connectWithBind 给骨架向导；effectiveImageFrom（删线 / 换位按规格缺省）。画布接线无部件级用例，靠同形 + 复查；回归截图 .tmp_test/p4_editor.png 一致
- [x] R5+P4 复查 wf_f98c4cab-110：10 候选确认 9（去重 4 类全在 P4：换位不级联、多前驱按首前驱判错、删线 / 换位旧有效值空串 / invalid），R5 那条 0/3 → P4-R1 `51f0105`（未推）
- Ruling P4-R1: 换位按拓扑序走每个节点，「跟线」= 读的正是某个前驱链的图；连线「本来就对」仍按原始值（没写的节点连线后写显式键，上游改名才改得到） — 代价：换位也会改到被移节点之外、经继承读 B 链的更下游（这正是要的）
- [x] P4-R1 复查 wf_c5be58b4-32b：确认 3（去重 2 类：多前驱分支误套汇合节点 S、先删后追加改首前驱）→ P4-R2 `983e52e`（未推）
- Ruling P4-R2: 换位逐对原位换边（ReplaceEdgeCommand），不改各节点前驱先后；跟的线换掉时跟「换位后有、换位前没有」的新前驱 — 首前驱还决定运行时位姿基准，原位替换顺带修掉；代价：多一种命令类型
- [x] P4-R2 复查 wf_e7331865-ffc：确认 1（low 2/3：配方重复边时第二对作废留旧边）→ P4-R3 `904c1bd`（只删不换）
- [x] P4-R3 复查 wf_ed763bf1-4c7：确认 1（low 3/3：只删不换的子命令留在宏里，重做作废后宏撤销拿 -1 追加旧边）→ P4-R4 `039acf4`
- Ruling P4-R4: 换位牵扯重复连线就拒绝并点名（不在换位里硬撑重复边）；ReplaceEdgeCommand 作废那次 undo 不动 — 重复边只来自手写配方，撤销回不全是根；代价：带重复边的配方要先手删一根才能调顺序
- [x] P4-R4 复查 wf_d01bafb7-bc1：1 候选 0/3，**0 确认，已收敛**；驳回那条指出的既有缺陷（DisconnectCommand 遇重复边撤销 / 重做两根都丢）另立任务 task_bf6fea3c
- [x] HANDOFF `14c13c5`；记忆 qt-undo-macro-obsolete-child；.tmp_test 已删
- [x] 推送并经 PR #2（0760c9d）、PR #3（d174ebf）合进 main

## 09-27 猫头鹰对照 6 条（用户贴清单；摸底 wf_e560372e-c14，全文 scratchpad/owl_survey.json）
用户 08:5x 裁定（AskUserQuestion）：
- 范围：本会话按序做 ② → ③ → ① → ④ → ⑤a；⑤b、⑥ 另立项（⑥ 等相机接回，本轮不碰 03相机/）
- ④ 判定口径：用户手动停用的判定判 NG；随分支没走的判定不参与；工位至少一个活着的判定；不做「读码失败→OCR」回退分支
- ⑤ 场景：一图多件、变长对齐 → 5a 安全网按将来展开铺路；变长对齐下不承诺占位与按实例分 SPC（SPC 合并）
- 未单独问的按推荐（逐条 Ruling 记在下面）
- 另立任务卡片：task_bf6fea3c（重复连线撤销/重做两根都丢）、task_44875ed9（主站通道停止后不能再启动）
- 待办小项：HANDOFF 其它线的节从历史版本恢复到共用文档（0.25 天，本轮顺带做）

### ② 编辑期校验引用 + 方案版本检查
- [x] V1 文件格式版本 `0185a79`（6 变异）
- [x] 设计 + 评审 wf_ea9bf06e-390（24 条，基本全采纳，修订节在 scratchpad/design_refcheck.md）
- [x] 纯逻辑 NodeRefCheck + 按有效值改写 `63eb1f8`（16 变异）；编辑器接线 `e03c50b`（5 变异）；界面 + 日志 `ff6d509`（截图核过角标与面板常驻行）
- Ruling ②-a: 属性面板提交闸不弹模态、非模态「仍然写入」 — 失焦嵌套循环；代价：用户可能没注意到红字（编辑器已回旧值，不会静默写错）
- Ruling ②-b: 应用前确认只在「应用到运行」按钮 — 其余应用路径已问过三选一；代价：关窗「应用」会带着引用错误上线（角标与常驻行已摆明）
- Ruling ②-c: 删节点点名用红字 5 秒提示不占 sticky — sticky 留给「运行中」（R16）；角标常驻
- Ruling ②-d: RecipeDiff canonRefValue 不收拢、valueField/angleField 不登记（⑤a 做）、imageFrom 下拉按种类出候选不做 — 范围控制
- [x] ② 复查 wf_2f18796a-8d8：16 条确认（review2_confirmed.md），拒 4 条
- [ ] ② 修复轮 R1：代码全写完未提交（备份 r1_wip.diff）；全量 1 例失败＝用例写错（TestNodeRefCheck.cpp:417，另有一条 FieldMissing 也被正确算成新引入）
- Ruling ②-R1a: C3/C10 用「比脏前摘掉显式缺省引用键」而不是改写时删键 — 改写不知道基线；代价：显式写缺省值的用户改动不再算脏（运行语义本就相同）
- Ruling ②-R1b: C15 守卫收进 Solution::save / RecipeDoc::save 本身，文案去掉「或另存为别的文件」 — 所有写出口一次守住；代价：任何往更新版本文件上写都被拒（本就该拒）
- Ruling ②-R1c: C9/C16 其它应用路径不弹框，只写日志 + 错误色提示 — 保持 ②-b；代价：同 ②-b

### ③ 试跑只预览 + 试跑真发开关
- [x] 设计 v1 scratchpad/design_trialpreview.md（通信层替身 C + 编辑器会话级开关 + 试跑自有主站池 + CommDryRun 走真代码校验 + pCalib）
- [x] 设计评审 wf_2b755377-5c0：29 条 3 阻断，基本全采纳 → 设计稿「修订 v2」节（阶段 P0–P4）
- Ruling ③-c': 拦截模式下一切 PLC 读都失败（先过通道校验）；真发下主站真读、从站读失败 — 任何占位读都会经单跑旧表 / 批跑定限 / 真发写出变成真数；代价：含 PLC 读的流程拦截下仍 NG（原因写对）
- Ruling ③-g': 复位收口到 SolutionAssembler::startAll 前置钩子 + 撤销令牌 + 工作线程当场审计（派工时抄操作人）— 逐回调挂钩漏了应用 / 标定两条启动路径；代价：多一个钩子 API
- Ruling ③-P0: 主站通道停后可再启（原 task_44875ed9 卡片已不在队列，main 上未修）并入 ③ 前置 — 开关要求先停线，停后起不来功能就没法用；代价：动通讯线的 MasterChannel（工厂构造，旧构造保持一次性）
- [x] ③-P0 `ea7f06c` 主站通道停线后能再启动（TestCommInjection RED→GREEN，通信 38 例绿）
- Ruling ③-d': 打开真发强制再输口令（PermGuard::reconfirm）+ 10 分钟无真发撤防；试跑池只建 tcpClient / serial 主站，连接超时钳 ≤2000，同步起池 — 权限闸对工程师形同虚设；代价：最坏 通道数 × 2.5 s 等待光标
