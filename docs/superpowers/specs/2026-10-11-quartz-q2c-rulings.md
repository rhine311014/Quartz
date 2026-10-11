# Q2c 取舍记录（Ruling）：模板制作页、训练统一入口、模板版本与回测、对位模板、方案保护（2026-10-11）

> 代码注释里的「Q2c-Tn」「Q2c 评审 …」在这里查。每条的格式：**做了什么 — 为什么 — 如果错了代价是什么**。
> 原文照抄自执行台账 `.superpowers/sdd/2026-10-11-q2c-template-page/progress.md`（git 忽略，Q2c 收尾时删）。
> 设计 `docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md`，计划 `docs/superpowers/plans/2026-10-11-q2c-template-page.md`，ADR 0009。

## 1. 任务完成记录（提交区间与闸门）

- Task 1: complete (commits d0ba4a5..2ca19cd, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/build/Debug/quartz_tests.exe → [doctest] Status: SUCCESS!)
- Task 2: complete (commits 2ca19cd..fa465c9, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/build/Debug/quartz_tests.exe → [doctest] Status: SUCCESS!)
- Task 3: complete (commits fa465c9..3e160e6, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/build/Debug/quartz_tests.exe → [doctest] Status: SUCCESS!)
- Task 4: complete (commits 3e160e6..daf3cfe, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!)
- Task 5: complete (commits daf3cfe..617f473, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 5 6 7)
- Task 6: complete (commits 617f473..506c936, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 5 6 7)
- Task 7: complete (commits 506c936..0169e64, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 5 6 7)
- Task 8: complete (commits 0169e64..7db2f05, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 8)
- Task 9: complete (commits 7db2f05..f02c30d, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 9)
- Task 10: complete (commits f02c30d..1dd5483, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 10)
- Task 11: complete (commits 1dd5483..033153c, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 11)
- Task 12: complete (commits 033153c..98775b7, tests: E:/DevelopmentTools/Quartz/.claude/worktrees/q2c-template-page/.tmp_test/q2c/suite/quartz_tests.exe → [doctest] Status: SUCCESS!; 一次全量覆盖 12)

## 2. 裁定（任务中与终审）

- T7 ← T5：计划写 TemplateBacktestJob::start(…, CandidateImage train, …)，CandidateImage 在 09界面（T5），07适配层不能依赖 09——**Ruling: 作业改收 `HalconCpp::HImage hoTrain` + `QString strTrainLabel`，CandidateImage 只留在 09 — 分层规矩（07 不认识 09）— 代价：控制器多拆一次结构体**。
- T8 ← T7：控制器既要回测，也要「换图就用线上版本跑一遍」——**Ruling: TemplateBacktestJob 另给 `startEval(EvalTarget, HImage)` / `evalFinished(EvalOutcome)`，同一条作业线程串行跑，界面线程不跑评估 — 计划只写了回测入口，单张评估同样不能在界面线程跑 — 代价：作业多一个入口**。
- 流程 Ruling: 全量改在构建目录的副本（.tmp_test/q2c/suite，去掉 pdb）上跑，T5–T7 三个连续提交共用一次全量、台账按各自提交区间各记一行 — 全量一次约 8 分钟、跑时占着 quartz_tests.exe 不能构建，副本让编码与验证并行；证据仍是「提交后的同一份二进制全量通过」 — 代价：副本若漏拷运行时文件会假红（真红照样拦住提交，不会假绿）
- Task 8: Ruling: 多模板「新增」改成写进清单但停用（训练通过时连启用一起写），不做只在界面里的草稿条目 — 停用的模板产线不训、不受影响，清单 / 选中 / 训练 / 撤回走同一条路；单份节点本来没训练时收编进来的第一份也停用（启用一份没参考图的会让整个节点训练失败） — 代价：清单里会出现未训练的停用模板，要删得点「删除模板」
- Task 8: Ruling: 作业正在评估当前图时，训练 / 撤回排在它后面（评估回来就开跑），用户可见的忙只看在途训练 / 撤回 — 不排队的话，训练刚生效时自动重评的那一下会把紧接着的撤回、删模板、改参数全拒掉（用例当场照出） — 代价：排着时点「停止」要等评估那一张跑完
- Task 8: Ruling: BV 参考点（modelPointMode / modelPointX 列 / modelPointY 行）进能力表的查找期键，模板页「原点」对 BV 单击直接改、不进候选 — BvRoughLocateTool::digestOf 不含参考点（查找后才用），与设计「BV 的模型点是查找期键」一致；评估覆盖、多模板增删放进条目读写层（TemplateAccess），它最懂三种存法 — 代价：BV 右栏参数多三行
- Task 9: Ruling: 界面子进程场景放进 TestAsmUi 的 --asm-ui-child 台架（场景 tplpage），不另开 TestTemplatePageUi.cpp — 复用整套运行画面 + 真编辑器 + 调机态网格检查，另开文件要再抄一份台架 — 代价：日后拆文件挪一个场景
- Task 9: Ruling: 装配主干一律带 def.nProduct（规格 §10 写「不分品种仍 −1」）— 端口只给声明了 product 的定位节点下发，BvRoughLocateTool 只在有品种模板时按品种取（平的用顶层，与 −1 等效），按品种但缺这个品种时报「品种 N 没有模板」点名；与 BV 对位引擎 AlignEngineSnap 同口径，主干不必去读节点的品种表 — 代价：将来某种定位节点声明了 product 却把 ≥0 当别的意思才会错
- Task 9: Ruling: 生产态「模板设置」键与老节点设置窗口留到 Q3（规格 §8 生产态 A 面就地改）；调机态有模板制作页时「工作台 | 模板制作」两段取代它 — 代价：两个入口并存一段时间
- Task 9: Ruling: 中栏加「图：…」标签（计划写「换当前帧 → 状态行变」，但状态行说的是线上版本，不随图变）；版本说明随之改成「调机重训 · 图：…」（原「训练图 = 训练图」读着别扭） — 代价：中栏多一行高
- Task 9: Ruling: 子页跨生产态保持（回调机态还是上次那页，像页签一样记住） — 代价：以为回来该是工作台的人多点一下
- Task 9: Ruling: 顶栏两段与「模板设置」切换改成先藏后露 — 先露的话三颗同时可见那一下把窗口最小宽撑过 1600、窗口长到 1624 且不缩回（无边框全屏会出屏）；用例 tplpage 加「各步中央最小宽与窗口实宽 ≤ 1600」钉住，先红后绿 — 代价：无
- Task 10: Ruling: 模板制作页加第四个工具「负区域」（只有形状匹配有；草稿、候选带标签新名、清空置空、多模板写那一份） — 规格 §8 把「编辑负区域」也收进模板页，而计划的页面只有模型框 / 掩模 / 原点三个工具，不补就等于把负区域编辑删了 — 代价：中栏多一颗按钮（窗口最小宽仍 ≤1600，tplpage 用例量着）
- Task 10: Ruling: 开了取图变换（旋转 / 镜像 / Bayer / 形态学 / Gamma）的 BV 模板不转模板页、模板页对它只读（训练 / 撤回 / 单击参考点都拒，状态行说去工作台「BV 模板」条） — 训练图要存变换后的图，而评估 / 回测把训练图再过一遍节点会被二次变换，「训练图上找得到自己」永远不过；完整支持要分原图与变换图、还牵涉模板级 Gamma，留后续；这类节点原先的工作台路径（R-119）照旧可用 — 代价：这类 BV 模板暂时没有版本与回测
- Task 10: Ruling: 差分比对的「训练」没有属性面板按钮（四个计数器是专家档整数参数），统一入口落在卡片双击：没训练（完成计数 0 且没有模型文件）的差分比对双击转到模板页的训练集条目；计数器参数格照旧可改（专家后门） — 代价：训练过的差分比对双击不转，要从顶栏「模板制作」进
- Task 10: Ruling: 工作台「BV 模板」条（按品种选槽再训练 / 画掩模）留在工作台不转 — 它是开了取图变换的 BV 节点唯一正确的路，也是按品种逐槽编辑的工具；属性面板的训练 / 编辑掩模对没开变换的 BV 节点照样转（模板页选当前品种的模板 0） — 代价：BV 节点有两个入口
- Task 10: Ruling: 路由判定做成能力表里的三个纯函数（按钮 / 卡片 / 框选条），TplTool 从页面控制器挪进能力表 — 判定可单测、编辑器只管调用；计划写「扩 TestTemplatePageUi.cpp」改成 TestAsmUi 的 tplentry 场景（同 T9 的台架裁定） — 代价：无
- Task 10: Ruling: 训练过的模板卡片双击不转（照旧在工作台选中、顶栏说去「模板制作」页）——规格只说「没建模卡片的双击」 — 代价：想重训的人多点一下
- Task 11: Ruling: 换型时只留新方案那把锁（同一流程的配方 = 同一把锁、同一个口令，刚输过的人不必再输），别的锁作废；换人全清 — 规格写「换型、换人清掉」，但全清会让工程师在配方管理里「另存为 → 切过去」就被踢回生产态再输一遍口令；锁号按盐认，换到另一把锁照样要口令 — 代价：同一流程内换型不再问口令
- Task 11: Ruling: protectionPasswordProblem 收两个参数（口令、再输一次），计划的接口只收一个 — 唯一使用者（保护三件事）要同时核「两次一致」与「至少 4 位」，同 PasswordPolicy::newPasswordProblem 的口径 — 代价：无
- Task 11: Ruling: 顶栏「（已保护）」做成方案名后面单独一枚会让路的小标签，不往方案名里加后缀 — TopBar::setSolutionName 用方案名去下拉里找同名项，带后缀就找不到；编辑器顶栏的方案名直接带后缀（并补上换型后刷新，原先只在构造时填一次） — 代价：无
- Task 11: Ruling: 保护三件事存盘失败时把改动退回（保护段与置脏都还原）——规格说「改动置脏并立刻存盘」，没说存不上怎么办；留一个只在内存里的锁 / 解锁会在下次随便哪次存盘时悄悄生效 — 代价：磁盘有问题时要修好再做一遍
- Task 11: Ruling: 运行画面四道闸与兜底先写了实现、后写界面子进程场景 protect，「先红」的证据改用 7 处变异补（每处都让场景变红、红在预期的检查上：顶栏闸、换人清锁、兜底认锁、生产态模板设置闸、接闸即核、「已保护」标签、换型留锁） — 纯逻辑层（SolutionLock、界面闸、三件事、换型语义）都是先写用例看红 — 代价：无
- Task 11: Ruling: 保护段坏了（不是对象 / 缺字段）照样算受保护、且任何口令都解不开——宁可要口令也不能当没上锁；现场只能删掉保护段自救（ADR 0009 写明） — 代价：手改坏了文件的现场要删段
- Final: Ruling: 整分支评审按区域切两位新上下文评审（模板流水线逻辑 / 界面接线与方案保护），各读自己那一包差异（各约 75k token） — 9000 行源码一个评审上下文装不下，模板要求的「一位评审分多遍看」会在后半段失真；两位都被告知另一半存在、可按需读文件 — 代价：跨两包的问题可能各只看到一半
- Final: Ruling: A-I8 界面线程读大图（选中 / 换来源读图、当前帧候选编 PNG、撤回读训练图、查记录库）这一轮不改，留给 Q3（生产态 A 面就地改模板要复用这个控制器，届时一并改成后台读图）— 改成异步要动控制器对外的同步语义（选中即有图），连带 T8–T10 一批用例；只影响界面，20 MP 下选条目卡 0.2–0.5 s、用当前帧训练卡 1–2 s，产线线程不受影响 — 代价：调机时偶有短暂卡顿
- Final: Ruling: BV「精定位预览」（规格 §7 中栏）这一轮不做，留给精定位调参那一段 — 评估跑到 BV 节点时叠加里已有精定位结果，单独的预览开关要先理清精定位工具类型与显示口径；工作台「BV 模板」条照旧能看 — 代价：BV 精定位只能在工作台看

## 3. 整分支评审：定级与修正

- Final: 定级（两份报告合并去重，按对使用者的影响重定）：
- Final: 定级 F1 严重（A-C1 = B-C2）回测 / 撤回进行中换型，结果写进新配方——加方案代号，换型（含 BV 导入后）作废在途结果、删候选；reset 后页面清掉旧图与会话（B-m10 一并）
- Final: 定级 F2 严重（B-C1）右栏编辑器在自己的信号里被同步删掉（按回车 / 选下拉即释放后访问，进程崩）——值变原地刷、结构变才推迟重建；没变不写（B-m1 一并）
- Final: 定级 F3 重要（A-I1 = B-I3）排队时点停止被吞、撤回期间停止无效——停止先作废排着的；撤回在途时停止让回来的结果作废
- Final: 定级 F4 重要（A-I2）多模板撤回不清原点——快照里没有 origin 键 = 没有原点（写入与评估覆盖同口径）
- Final: 定级 F5 重要（A-I3）作业线程无异常兜底（插件训练抛异常会带走整个进程）——作业里 catch 一切、照样发结果；线程装 CrashGuard
- Final: 定级 F6 重要（A-I4）灰度 / 形变匹配离线评估改写产线与旧版本的模型文件；模型文件进了版本指纹——非形状匹配评估时模型文件指到临时目录；指纹只记源文件
- Final: 定级 F7 重要（A-I5）拷给其他品种不先登记目的品种原有那份——拷前逐槽登记；登记失败不拷
- Final: 定级 F8 重要（A-I6）按品种分开丢掉顶层候补、不查钩子——候补一起拷、钩子没接拒绝
- Final: 定级 F9 重要（A-I7）只给模型文件的形状匹配节点被当成未训练；对它新增模板会让产线一个启用模板都没有——已训练 = 有参考图或模型文件可读；指定了模型文件的节点拒绝新增模板
- Final: 定级 F10 重要（A-m4 升级）「未登记」时重训不登记当时那份（不可逆丢配置）——已训练且线上版本 0 就先登记
- Final: 定级 F11 重要（A-m6 升级）弹权限框期间持有条目指针（回测回来重列清单即悬空，进程崩）——弹框前拷一份条目
- Final: 定级 F12 重要（A-m8 升级）BV 找不到时分数是 NaN，失败原因里显示 nan——评估里 NaN 归零
- Final: 定级 F13 重要（A-m9 升级，计划 Review Focus 2 点名）记录库没开 / 打不开、样本里有回放图时没话说——钩子带回原因与回放张数，回测说明里写出来
- Final: 定级 F14 重要（A-m2 = B-m13 升级）版本与审计记的是回测结束时的登录人——点「训练」时记下
- Final: 定级 F15 重要（A-m3 升级）审计串走了翻译，违背项目裁定 P6-g（审计照旧中文），英文界面下审计按关键字查会漏——审计串改回中文常量、标 i18n skip
- Final: 定级 F16 重要（B-I1）停在模板制作页时从对位入口「改模板」，BV 模板条开在藏着的工作台上——先切回工作台
- Final: 定级 F17 重要（B-I2）模板页写了参数不通知别的参数视图；BV 改了写回目标，工作台再改模板级参数会写到别的品种 / 槽——控制器发「写了参数」，组合根接到编辑器 / 运行画面 / 设置窗口，BV 条按编辑器记账重摆
- Final: 定级 F18 重要（B-m2 升级）pageMessage 没人接：页面藏着时「已生效 vN」没人看得见——接到底栏
- Final: 定级 F19 重要（B-m4 升级）编辑器顶栏方案名加「（已保护）」是普通标签，可能把无边框全屏窗口撑出屏——改会让路的标签，用例量宽
- Final: 定级 F20 重要（B-m5 升级）配方对比的闸核的是正在跑的方案（必然已解锁），被选中的另一流程受保护配方不问口令就能看参数——按被比的那份核锁
- Final: 定级 F21 重要（B-m8 升级）模板页列不出的节点也转过去（工作台已藏掉模型区），用户卡住——只转模板页列得出的节点，否则照旧就地做
- Final: 定级 F22 重要（B-m11 升级）「删除模板」一下就删线上模板（影响产线），与项目其它就地破坏性动作「再点一次确认」不一致——加二次确认
- Final: 定级 F23 重要（B-m12 升级，规格 §7 漏做未记裁定）清单「回测未过」、键值「保存在」、建模参数只读摘要（灰度匹配角度进草稿）——补上；BV「精定位预览」另记裁定延后
- Final: 定级 F24 重要（B-m14）RunWindow 换型重新上锁没有自动化覆盖——换型处理抽成公有入口，protect 场景补换型一步；台账 T11「七处变异都让场景变红」更正：换型留锁那处是单元用例照出的
- Final: 定级 F25 重要（B-m15）ADR 0009 写「换型清掉解锁」与实现（只留新方案那把锁）不一致——改 ADR
- Final: fixed F1 换型作废在途结果 — 「Q2c 评审 F1 回测算完、结果还没派发时换型」「… 撤回的评估算完、还没派发时换型」RED（结果真写进了新配方、撤回照写）→ GREEN；BV 导入后的钩子也调 reset（7da74b2）
- Final: fixed F3 排队时停止 / 撤回在途停止 — 「Q2c 评审 F3 训练排在评估后面时点停止」「… 撤回进行中点停止」RED（停止被吞、照样生效 / 照样撤回）→ GREEN（7da74b2）
- Final: fixed F5 作业线程异常兜底 — 「Q2c 评审 F5 评估器抛异常」RED（SIGABRT，整个进程被 terminate）→ GREEN；线程装 CrashGuard（7da74b2）
- Final: fixed F10 未登记时重训先登记 — 「Q2c 评审 F10 有版本后又被属性面板改成未登记」RED（只有 3 版、撤不回属性面板那份）→ GREEN（7da74b2）
- Final: fixed F11 弹框前拷条目 — 「Q2c 评审 F11 权限框开着时清单被重列」RED（Debug 下访问悬空指针、进程卡在断言框）→ GREEN；十处 permit 调用全改成框前拷一份、框后核还在（7da74b2）
- Final: fixed F12 NaN 分数 — 「Q2c 评审 F12 分数是 NaN」RED（原因里写 nan）→ GREEN（7da74b2）
- Final: fixed F14 记训练人 — 「Q2c 评审 F14 版本与审计记的是点训练的人」RED（记成回测期间换上来的人）→ GREEN；审计经 ScopedAuditActor 记在训练人头上（7da74b2）
- Final: fixed F4 多模板撤回清原点 — 「Q2c 评审 F4 多模板撤回到没原点的一版」RED（原点还在、线上认不出）→ GREEN（6c828f2）
- Final: fixed F6 离线评估不碰产线模型文件、指纹只记源文件 — 「Q2c 评审 F6 灰度匹配离线评估」RED（评估覆盖指向 assets/ 下的产线 .ncm、指纹里有 .ncm）→ GREEN（6c828f2）
- Final: fixed F7 拷给其他品种先登记原有 — 「Q2c 评审 F7 拷给其他品种」RED（目的品种只有一版拷贝、原来那套撤不回）→ GREEN（6c828f2）
- Final: fixed F8 按品种分开带候补、查钩子 — 「Q2c 评审 F8 按品种分开」RED（候补丢了、钩子没接照样分）→ GREEN（6c828f2）
- Final: fixed F9 复用模型文件的节点 — 「Q2c 评审 F9 只给模型文件的形状匹配」RED（报未训练、照样新增模板）→ GREEN（6c828f2）
- Final: fixed F13 样本来历说清楚 — 「Q2c 评审 F13 样本没取到 / 有回放图」RED（说明里没有原因、没提回放）→ GREEN；钩子改成带来历的 RecentSamples（6c828f2）
- Final: fixed F15 审计与版本说明照旧中文 — 「Q2c 评审 F15 英文界面下审计与版本说明照旧中文」RED（装英文译文后审计与版本说明变英文）→ GREEN（6c828f2）
- Final: fixed F2 右栏编辑器自删 — tplpage 场景（对 minScore 编辑器发回车）RED（子进程崩，rc -103）→ GREEN；值变原地刷（跳过有焦点的、QSignalBlocker）、结构变推迟一拍重建、旧内容 takeWidget + deleteLater、没变不写（98775b7）
- Final: fixed F16 BV 入口先切回工作台 — tplentry「BV template entry switches back to the workbench」RED → GREEN；变异 f16-no-switch 红（98775b7）
- Final: fixed F17 模板页写了参数要喊 — 「Q2c 评审 F17 …」RED（桩不发）→ GREEN；补撤回一路的断言，变异 f17-revert-no-emit 红；增删模板 / 原点 / 拷给品种 / 按品种分开 / 计数各路发同一信号，没有逐路设用例（98775b7）
- Final: fixed F18 页面提示进底栏 — tplpage「page message reaches the footer」：RED 阶段被 F2 的崩溃挡在前面没单独照红，改用变异 f18-footer-off 照红 → GREEN（98775b7）
- Final: fixed F19 编辑器顶栏方案名会让路 — protect 场景量宽 RED（min 1683, window 1683）→ GREEN（98775b7）
- Final: fixed F20 配方对比按被比那份核锁 — 「Q2c 评审 F20 …」RED（桩放行）→ GREEN；RunWindow 配方对比那一处调用没有界面用例（要驱动配方管理模态框），只有闸的单元用例（98775b7）
- Final: fixed F21 模板页接不住的节点照旧就地做 — 控制器 canFocus RED → GREEN；tplentry「an unlisted node stays on the workbench」RED → GREEN；变异 f21-router-ignored 红（98775b7）
- Final: fixed F22 删模板点两次 — tplentry 两次点击 RED → GREEN（98775b7）
- Final: fixed F23 回测未过 / 保存在 / 建模参数 — 控制器 F23（灰度角度窗进草稿、训练生效才写）RED → GREEN；T8 状态字改「回测未过」RED → GREEN，两条记标记的路径变异都红；「保存在」行 RED 阶段被 F2 挡住，用变异 f23-saved-in-off 照红（98775b7）
- Final: fixed F24 换型重新核锁 — protect「a different lock after the switch forces run mode」RED → GREEN；变异 f24-no-enforce 红。更正 T11 台账：换型留锁那处（retainCurrent）只有 TestSolutionLock 的单元用例照得出，界面场景照不出（98775b7）
- Final: fixed F25 ADR 0009 改正换型口径（文档，无用例）（98775b7）

## 4. 延后的次要项（没修，留给后面的 Q 或现场）

- Final: minor (deferred): A-m1 作业忙时延后的评估不带请求号，在途那次（上一张图）回来会先画到新图上，直到新评估回来
- Final: minor (deferred): A-m5 BV 参考点单击写三个键（按品种时约 9 次写入与审计），中间可能有一帧用新模式配旧坐标
- Final: minor (deferred): A-m7 生效时整份草稿清掉（回测期间页面工具已灰，草稿改不了，实际影响小）
- Final: minor (deferred): A-m10 版本清单坏了仍整轮回测、到生效才失败；载入时不核对 entry 字段（两个名字净化后相同会共用历史）
- Final: minor (deferred): A-m11 多模板按下标写不核名字；删掉的模板名被新模板复用会复活旧历史
- Final: minor (deferred): A-m12 多模板回测停用其他各份，全节点一致性约束（textureMode=auto 平滑尺寸）测不到
- Final: minor (deferred): A-m13 撤回只看跑没跑成、不看找没找到
- Final: minor (deferred): A-m14 BV 按品种生效在 mirror 失败时缓冲指向随后删掉的候选参考图
- Final: minor (deferred): A-m15 退出要等在途评估跑完；LocalTemplateEvaluator 里的 LocalFlowRunner 多起一条不用的线程
- Final: minor (deferred): B-m3 页面提示的 level 属性没有样式规则（成功 / 警告 / 错误看起来一样）
- Final: minor (deferred): B-m6 保护段坏了时提示「口令不对」，看不出是文件坏了
- Final: minor (deferred): B-m7 流程文件写成、配方文件没写成时，盘上保护已改而界面说没改
- Final: minor (deferred): B-m9 按品种的 BV 点「训练」转过去时选当前品种模板 0，不带 BV 条上选的品种 / 槽（页面标题写着选的是哪条）
- Final: minor (deferred): B-m15 setTemplatePage 的 connect 没加 UniqueConnection；TemplatePage.cpp 引了没用的 QHideEvent
- Final: minor (deferred): 回测期间改选了别的条目，那条失败后的「回测未过」要等再选回它或清单重列才出来（期间显示「已改未训练」）

## 附：整分支评审报告原文（模板流水线逻辑）

#### 评审报告：Q2c 模板管线逻辑（评审 A，222d3c3..5fd6402）

下文的「文件名:行号」都指以下绝对路径（本仓文件名唯一）：
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2c-template-page\src\09界面\模板制作\TemplatePageController.cpp`
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2c-template-page\src\09界面\模板制作\TemplateAccess.cpp`
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2c-template-page\src\09界面\模板制作\TemplateCandidate.cpp`
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2c-template-page\src\07适配层\TemplateEval.cpp`
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2c-template-page\src\10应用\main.cpp`
- 参照文件：`...\src\01视觉内核\RecipeManager.cpp`、`...\src\07适配层\LocalFlowRunner.cpp`、`...\src\06检测工具\33灰度匹配\NccMatchTool.cpp`、`...\src\06检测工具\34形变匹配\DeformableMatchTool.cpp`、`...\src\09界面\对位页\BvTemplateEdit.cpp`、`...\src\06检测工具\02形状匹配\ShapeMatchTool.cpp`

##### 优点
- **分层清楚，可测**：判据是纯函数（BacktestJudge），版本库放在内核层，控制器不是部件、外部服务全部经钩子注入。用例因此能真驱动，不靠截图。
- **版本库设计稳**：
  - 「线上版本」= 快照与当前值相同的最新一版，不存指针，程序崩在中途也不会两边对不上；
  - 比较时 805 与 805.0 算相同，对象不看键序；
  - 清单坏了不当成空表，拒绝追加，历史不会被冲掉；
  - 用 QSaveFile 原子写。
- **候选文件不会覆盖已有文件**：带标签的新名，写前核存在；丢弃时连同 `<主干>.<标签>.*` 派生模型一起删；BV 按内容命名，已存在就沿用、不算新写。
- **T1 改动很小、闸门对**：「来源 + 建模输入同时变」才读盘，并且摘要和参考图路径都要对得上。我核过 `buildInputsJson` 不含 minScore 和角度，离线压低的门限不会让产线判摘要失配。三条用例分别钉住读盘、失配重训、老路三面。
- **多模板平键不变式守得仔细**：写之前先认平键属于哪一份，一批写完；两种分支都有用例。
- **BV 按品种走编辑器**：经 `selectTarget` → `mirror`，editSlot 记账不绕过。
- **判据贴合真实样本**：只存 NG 的库也能过；候选在旧版本找得到的图上跑出错算退步；跳过的样本如实说。
- **评估流程拷贝的处理对**：图像源改成相机来源、启用目标节点。我核过评估时 `rc.pComm` 为空，PLC 写和发送结果节点不会真发。
- **作业线程收尾正确**：析构先停、再 quit + wait、再删；结果用 QPointer 投回界面线程；评估有请求号，回来的不是最新那次就丢（大部分路径）。
- **最近生产图查询**：独立只读连接，句柄出作用域后才 removeDatabase；文件不在就跳过、不占名额；LIMIT 有上界，能用上 `runs_station_ts` 索引。
- 中文逐行注释符合项目规范。

##### 问题

###### 严重（必须修）

**C1. 回测或撤回进行中换型，结果会写进新配方**
- **位置**：
  - TemplatePageController.cpp:123-141：`reset()` 只给在途回测发 stop，只清「排着的」撤回；
  - TemplatePageController.cpp:557-602：`onBacktestFinished` 只看 `m_pending.bActive`，没有任何「还是不是那份方案」的判断；`store()` 在结果回来时才算；
  - TemplatePageController.cpp:691-707：`finishRevert` 同样直接写当前方案；
  - main.cpp:2237：只有换型时才调 `reset()`；
  - RecipeManager.cpp:439 / 480：`m_solution` 原地换成新配方，`recipeChanged` 在换型末尾同步发出；
  - TemplateEval.cpp 回测循环：停止标志只在每张样本开跑前查，最后一张跑完不再查。
- **问题**：
  1. 换型时界面线程被「停机 → 读 → 装配 → 启动」堵住数秒，回测线程照跑。
  2. 如果回测在这段时间跑完（或 `reset()` 时正在跑最后一张），结果事件要到 `reset()` 之后才派发，此时 `bStopped=false`，判据通过。
  3. 于是旧配方的候选被写进新配方的同名工位 / 节点，参考图还在旧配方的资产前缀下。
  4. `store()` 此时已指向新配方：旧配方的线上参数被登记成新配方的 v1「原有」，再追加 v2，审计写「生效 v2」。
  5. 在途撤回完全不受 `reset()` 影响，回来照样写进新配方。
  6. BV 导入路径（main.cpp:1614 起的 `setAfterImportFn`）整批换工位，却根本不调 `reset()`。
- **场景**：工程师在配方 A 上重训 Mark（20 张 20 MP 样本），等待时从顶栏换到同流程的配方 B。换完后 B 的产线用的是 A 的模板，B 的版本表里还多了一条假的 v1，之后「撤回到 v1」会把 A 的模板再写一遍进 B。
- **背景**：计划 Review Focus 5 点名了这个场景；本仓同类事故已修过两次（节点设置窗口复查 R3、对位窗口 `refreshForNewSolution`）。
- **修法**：
  - 控制器加「代」计数：`reset()` 时加一，BV 导入后的钩子也要调 `reset()`；
  - Pending / PendingRevert 记下发起时的代和 `store()`（资产前缀）；
  - 结果回来时代不同：只删候选文件，不写参数、不写清单（lastBacktest 若要记，记到当时那个 store），提示「换型了，这次训练 / 撤回作废」；
  - `reset()` 同时把在途撤回标作废。
- **补用例**：假评估器加睡眠，`train()` 后等作业线程发出结果但先不派发事件，调 `reset()` 再派发；断言参数和清单都没动、候选文件已删。

###### 重要（合并前应修）

**I1. 排队时点「停止」不起作用**
- **位置**：TemplatePageController.cpp:552-554（`stop()` 只置作业的标志）、:314-336（`startQueued` 开排着的回测 / 撤回）；TemplateEval.cpp:131、154（`startEval` / `startBacktest` 一开头就把停止标志清回 false）。
- **场景**：作业正在评估当前图（首次实例化或 20 MP 可能好几秒）时点「训练」，训练排队，状态行已显示「训练中…」和停止按钮。此时点停止，评估回来后 `startBacktest` 把标志清掉，回测照跑，通过就生效。排着的撤回同理。
- 台账裁定说代价是「要等评估那一张跑完」，实际是停止被吞掉。
- **修法**：控制器 `stop()` 先处理排着的——
  - 排着的回测当场作废：删候选，记 lastBacktest「已停止」，发 `trainFinished(false)`；
  - 排着的撤回丢掉，发 `revertFinished(false)`；
  - 只有在途的才转给作业。

**I2. 多模板撤回不清原点**
- **位置**：TemplateAccess.cpp:66（没设原点时快照里就没有 origin 键）、:153（写入只在键存在时改原点）、:231（`evalOverrides` 同样）；TemplatePageController.cpp:699-700（撤回原样写 vK 快照）。
- **场景**：v1 没原点，v2 在本页点了原点。撤回到 v1 后，那一份仍保留 v2 的原点：
  1. 离线撤回评估按「v1 图 / 框 + v2 原点」新训一份，写在 v1 参考图主干下（覆盖 v1 的派生模型）；
  2. 产线随后用的也是这组从没回测过的组合，输出坐标偏移；
  3. 页面提示「已撤回到 v1」，线上却识别成「未登记」（快照键集不同）。
- 直接违背 Review Focus 3「撤回后线上识别正确」。
- **修法**：撤回写入和评估覆盖时，快照缺 origin 就补 `origin = {}`（写入侧已把空表当「撤掉原点」）。
- **补用例**：v2 带原点 → 撤回到 v1 → `bHasOrigin` 为假且 `onlineVersion()==1`。

**I3. 作业线程没有异常兜底**
- **位置**：TemplateEval.cpp:51（`runSync` 没有 try/catch）；作业 lambda 在 :137、:187、:215，跑在线程事件循环里。
- **对照**：LocalFlowRunner.cpp:449-466 与 LocalFlowRunner.h:104-108 明写：`runSync` 不吞异常，`instantiate` / `applyParams`（插件训练）可能抛出，异步路径必须 `catch(...)`，否则 MSVC 下 `std::terminate` 会带走整个进程。
- **后果**：候选参数和新图正是最可能让插件训练抛出的输入。一旦抛出，整个进程（含产线）退出；就算没退，结果永远不发，`m_bBusy` 一直为真，页面卡在「训练中」只能重启。这条线程也没装 CrashGuard（LocalFlowRunner.cpp:148 那条规范），出事没有 dump。
- **修法**：`evaluate` 内 `try/catch(...)`，把异常转成 `strError = describeCurrentException()`；作业 lambda 保证无论如何都发出结果；线程 started 时 `installForCurrentThread`。

**I4. 灰度 / 形变匹配的离线评估会重写线上和旧版本的模型文件**
- **位置**：
  - TemplateAccess.cpp:213 起：`evalOverrides` 对线上和撤回目标原样带 modelFile；
  - NccMatchTool.cpp:157-162 加 75-108：建模输入一变就 `train()`，并对 `<modelFile 主干>.ncm/.model.json` 先删后改名；DeformableMatchTool.cpp:187-191 同样；
  - TemplateEval.cpp:187-215：同一个离线实例在「候选 → 线上 → 候选」之间切换；
  - TemplatePageController.cpp:988-996：modelFile 进了版本指纹。
- **后果**：
  - 候选改了框或角度时，回测的「线上那一批」会在离线实例里按线上参数重训，并写回产线正在用的 .ncm；撤回评估则重写 vK 的 .ncm。
  - 这违背 Review Focus 1「候选离线训练只写候选主干、不碰产线资产」。
  - 派生的模型文件进了指纹，重写后字节一旦不同（例如 HALCON 升级后），以后撤回会被误判「被改过」而拒绝。
  - 进程内有 assetLock，读写不会撕裂，所以眼下主要是违约、指纹漂移风险，外加每次切换都多训一次。
- **修法**：非形状匹配的模板类，评估覆盖里把 modelFile 指向临时目录（按裁定产线本来就就地重训，不损失什么）；版本指纹只记源文件（refImage / mask / clutter）。

**I5.「拷给其他品种」不登记目的品种原有那份**
- **位置**：TemplatePageController.cpp:777-799（`copyProduct` 整套覆盖之后才给目的槽追加「拷贝」版；:798 追加失败也不管）；BvTemplateEdit.cpp:989-992。
- **后果**：目的品种的模板如果是此前在工作台「BV 模板」条上训的（本页上线前的常态），没有任何版本记录。点一次就把所有其他品种（含候补）整套覆盖，原来那套参数在版本表里没有一版可以撤回。
- 设计 §5 的规则是条目第一次经本页生效前先登记原有那份，拷贝正是对目的条目的生效。误点一次就是全品种不可撤的数据丢失。
- **修法**：拷之前对每个目的槽，如果已训练且线上版本为 0，先追加一条「原有」版本；追加失败要报出来。

**I6.「按品种分开」丢掉顶层候补**
- **位置**：TemplatePageController.cpp:825-828 用 `flatTemplate` 给每个品种建模板 0。BvRoughModel.h:451-493 的模板键里没有 candidates，`bvSetSlotTemplate` 只保留该品种原有的候补，而新建的品种没有候补。
- **对照**：BvTemplateEdit.cpp:876-885 编辑器自己的转换明确带上顶层候补（「评审 M4：转换后不变成未训练」）。
- **后果**：不分品种的 Mark 如果配了候补 1..4（比如第二种外观），分开后所有品种只剩模板 0，靠候补才找得到的件开始失败。注释承诺的「现有品种用的仍是同一套」不成立。
- 另外没查 `hooksReady()`：钩子没接时 `flatTemplate` 为空，每个品种都会得到空模板。
- **修法**：照编辑器的转换口径把顶层 candidates 一起拷进每个品种（或直接走编辑器的转换路径），写前过 `checkTemplate`。

**I7. 只给 modelFile 的复用型形状匹配节点被当成「未训练」**
- **位置**：TemplatePageController.cpp:975（`isTrained` = refImage 非空）、:480 和 :507（是否登记原有那份、是否核对线上版本都由它决定）；TemplateAccess.cpp:317（新增模板时把没有参考图的第一份停用）；ShapeMatchTool.cpp:1005-1006（多模板不用节点级 modelFile）。
- ShapeMatchTool 明确支持「只给 modelFile、复用别处模型」的节点。本页对这类节点：
  1. 清单显示「未训练」；
  2. 训练时不跑线上那一批、不做退步核对，原配置也不登记；生效后 modelFile 被置空，节点从此不再复用共享模型，而且撤不回；
  3. 点「新增模板」会把收编进来的第一份停用，产线 `trainAll` 一个启用的模板都没有，节点每帧报 ConfigError，等于一点就停线。
- 附带：单模板但带显式 modelFile 的节点转成多模板后，模型主干改按参考图推，产线线程上会当场重训一次。
- **修法**：
  - 「已训练」改成 refImage 非空，或 modelFile 指向可读的模型；
  - 这类节点拒绝「新增模板」并说明原因；
  - 登记原有那份和线上判定都按这个口径。
- 这一条同时说明台账 T8「新增写进清单但停用」的前提（没参考图 = 没训练）不成立。

**I8. 界面线程读写大图**
- **位置**：
  - TemplatePageController.cpp:242、263：每次选中或换图像来源都在界面线程读图；
  - :653：撤回在界面线程读训练图；
  - :486 → TemplateCandidate.cpp:37：「当前帧」候选在界面线程上把 20 MP 图编码成 PNG；
  - :512 与 main.cpp:753-761：界面线程查 SQLite，再逐个判断文件在不在。
- **后果**：违反计划 Global Constraint「界面线程不读大图、不训练」。20 MP 下每点一条约卡 0.2–0.5 秒，点「训练」（当前帧）约卡 1–2 秒。只影响界面，不影响产线和数据。
- **修法**：把读图、编码、查样本挪到作业线程，结果经信号回来。

###### 次要
- **M1 旧叠加画到新图上**：作业忙时延后的评估不加请求号（:282-284），在途那次（属于上一张图或上一条目）回来仍被当成「最新」（:306），叠加画到新图上，直到新评估回来。
- **M2 版本和审计记错人**：版本里的「谁」在结果回来时才取（:586），审计用的也是落盘那一刻的登录人。回测期间换了人，就记成后来的人。应在点「训练」时记下。
- **M3 审计串被翻译**：审计文字走了 `translate`（:574-575、:601、:701，TemplateAccess.cpp 新增 / 删除模板的审计），与计划约定的「审计串不翻译（`// i18n: skip`）」不符；英文界面下审计会中英混杂。
- **M4「未登记」状态下重训会丢历史**：原有那份只在清单为空时登记（:480）。有版本后又被属性面板改成「未登记」，这时重训，当时在跑的那份就没了。建议「已训练且线上版本为 0」时一律先登记。
- **M5 BV 参考点分三次写**：单击原点写三个键（:396-398），按品种节点会变成约 9 次写入和审计；中间可能有一帧在用「自定义」模式配旧的 X/Y。应一批写。
- **M6 跨权限对话框持有条目指针**：`setLive` / `onOriginClicked` / `counterAction` 在 `permit()`（可能弹登录框，开嵌套事件循环）前后一直拿着 `const TemplateEntry* pE`，又不查是否忙。如果弹框期间回测回来触发 `refresh()`，指针就悬空了。先拷一份条目再弹框。
- **M7 生效时整份草稿被清掉**：:617 生效后清掉整份草稿，用户在回测期间接着改的内容也被吞掉。只在草稿自点训练以来没变过时才清。
- **M8 BV 分数是 NaN**：BV 找不到时分数是 NaN（BvRoughLocateTool.cpp:875），提示会显示「新版本最高只有 nan」「训练图上分数 nan」。在 `evaluate()` 里把 NaN 归零。
- **M9 记录库原因和回放图都没说**：main.cpp:757-761 的钩子丢掉了 `listRecentImages` 的错误原因和图的来源，「库没开 / 打不开」和「只有回放图」都只显示「没有可回测的生产图」或不提。Focus 2 要求的是「都有话说」。
- **M10 清单问题发现得晚**：清单坏了仍会整轮回测，到生效登记时才失败，应在 `train()` 时就拒；载入时也不核对清单里的 entry 字段，两个名字净化后相同就会共用一份历史。
- **M11 多模板按下标写、名字复用旧历史**：多模板写入只认下标，不核对 `vec[i].strName == e.strTemplate`（TemplateAccess.cpp:148），外部在回测期间重排就会写错那一份；删掉的模板名被新模板复用时，会复活旧的版本历史。
- **M12 回测覆盖不到全节点约束**：多模板回测时停用了其他各份（TemplateAccess.cpp:224），textureMode=auto 下「平滑尺寸全节点一致」（ShapeMatchTool.cpp:1046-1055）这类约束测不到，回测通过的候选可能在产线 `applyParams` 失败。
- **M13 撤回不看找不找得到**：`finishRevert` 只看跑没跑成（:694），不看 `bFound`。那一版在自己的训练图上都找不到时，至少给一句警告。
- **M14 BV 写回失败留下坏缓冲**：BV 按品种生效如果在 `mirror` 那一步失败（TemplateAccess.cpp:184-187），缓冲已经指向随后被删掉的候选参考图；之后任何一次 `mirrorIfRecorded` 都会把它写进那一槽。概率低，失败时应先重载那一槽再删文件。
- **M15 退出等待与闲置线程**：退出时要等在途那一次评估跑完（20 MP 训练可达 4–26 秒）；`LocalTemplateEvaluator` 内的 `LocalFlowRunner` 还会多起一条从不使用的线程。

##### 不予评判
1. 页面部件、三栏版面、预览条、按钮路由、方案保护闸：属评审 B。
2. 判据选「不退步」而不是「全部过线」，以及它固有的盲区（旧版本在 NG 图上误匹配会拦住正确的新模板、门限附近的抖动）：规格 §6.3 已裁定。
3. 灰度 / 形变匹配生效后产线就地重训、BV 生效后产线下一帧懒训练：规格 §6.4 已裁定。
4. 训练图存的是原始帧而不是节点的输入图（上游有几何预处理时两者口径不同）：与既有工作台「训练」路径（`NodeSetupController::saveWorkingImageAsReference`）语义相同，不是本分支引入的。
5. 版本文件永不自动删、磁盘会增长：规格 §5 已裁定。
6. BV 105 工具的 fine / check 配置进了插件摘要却不在版本快照里：规格 §1 把精定位参数排除在本段之外。
7. 「另存为新配方不带版本历史」：本 diff 没有改动这条路径。
8. 多个装配工位时品种表只取第一个装配的：规格写方案里通常只有一个。
9. PLC 远程换型：代码里尚未接上（RunWindow.cpp:628 注释）；C1 用手动换型路径已能说明问题。
10. 裁定「装配主干一律带 `def.nProduct`」：与 BvRoughLocateTool 的按品种判据一致，我同意，不另评。
11. 界面子进程用例并进 TestAsmUi 台架、「精定位预览」：属界面，评审 B。
12. 结构体类型的成员 / 局部变量没有类型前缀（如 `m_onlineModel`、`Pending::entry`）：前缀表没覆盖这些类型，既有代码也是同样写法。
13. `refresh()` 每次读全部清单、`pillOf` 每行重新解析：没有规模问题的证据。

##### 建议
- **修复顺序**：C1 → I3、I1 → I2、I5、I6、I7 → I4、I8。
- **补用例**（计划 T8 写了「停止：同不过但话不同」，控制器用例里没有；计划 T4 写的「原子写」也没有用例）：
  - 排队时停止不生效；
  - 回测完成后、结果派发前换型（`reset()`）不写任何东西；
  - 在途撤回遇上 `reset()`；
  - 多模板跨原点撤回；
  - 拷贝前登记原有那份；
  - 分品种保留候补；
  - 复用型节点拒绝新增模板；
  - 评估器抛异常后作业仍然发出结果；
  - 灰度匹配回测后产线 .ncm 的指纹不变。
- **对台账裁定的意见**：
  - T7 / T8 预检的两条（作业收图像而不收结构体、单张评估复用作业线程）：同意。
  - T8「训练 / 撤回排在评估后面」：设计同意，但实现与裁定写的代价不符（I1）。
  - T8「BV 参考点改成查找期参数」：同意，应一批写（M5）。
  - T8「新增模板直接写进清单但停用」：大体可以，但「没参考图 = 没训练」的前提对复用型节点不成立（I7）。
  - T10「加负区域第四个工具」：同意；候选、快照、写入、删除四处口径一致。
  - T10「开了取图变换的 BV 模板只读」：同意，理由站得住。

##### 结论
**能合并吗？** 修完再合（With fixes）。
**理由**：架构和大部分不变式做得扎实，并有真用例——候选文件不覆盖、线上版本不存指针、多模板平键同步、BV 经 editSlot、T1 先读盘。但还有几处必须先修：
- C1 会在计划点名的「回测进行中换型」场景下，把旧配方的模板和假版本写进新配方；
- I1、I2、I5、I6、I7 各有一条会改坏产线行为或丢掉可撤回历史的路径；
- I3 有整个进程退出的风险。

这些修复都集中在控制器和条目读写层，范围局部；修完并补上对应用例即可合并。I4、I8 应修，或在台账里明确裁定接受。

## 附：整分支评审报告原文（界面接线与方案保护）

#### 评审结论（Q2c 界面 / 接线 / 方案保护部分，222d3c3..5fd6402）

##### 优点
- **版面状态机做得干净。** 切页只用 `removeWidget` / `hide`。`placeSetupCenter`、`placeSetupRightColumn` 在第 1 页一律早退，`activate()` 用 `QPointer` 推迟到下一轮执行。tplpage 用例钉住了网格坐标、预览条始终在工作区里、各步窗口宽度 ≤1600，「部件不丢不叠、预览条不换父」有实据。
- **顶栏「先藏后露」的理由成立。** Qt 6.10 的 `QWidgetPrivate::setVisible(true)` 会同步激活各级祖先布局，所以显隐顺序确实决定最小宽。
- **保护的分层清楚。** 纯逻辑（SolutionLock）、界面闸（SolutionGate）、配方管理的三件事各自分开。常量时间比较在长度不同时也不提前返回；迭代次数设了上下限；保护段坏了按「锁着」处理；存盘失败会退回；审计里不出现口令，用例也核了审计内容。
- **闸的位置对。** BV 入口在切调机态之前就拦；兜底挂在 `recipeChanged` 上，所以下拉、PLC、另存为切过去三条路都覆盖。校验口令时现读方案，口令框开着的时候换了型，也不会解错锁。闲置降权遇到模态框会先关框（原有逻辑），所以不存在先查权限、后被降权的时间差。
- **统一入口的判定做成纯函数。** 转页前会先收掉掩模会话和正在框的 ROI；工具流程的双击与画布双击走同一条路。

##### 问题

###### Critical（必须修）

**C1. 右栏参数编辑器在自己的信号里被同步删掉，释放后又被 Qt 使用，会闪退**
- 位置：`TemplatePage.cpp:462 / 468 / 481` → `setLive` → `emit changed()` → `rebuildSide()` → `:562` 的 `QScrollArea::setWidget`（qscrollarea.cpp:238 当场 `delete` 旧的右栏）。
- 签名里含 `liveParams()`，值一改就一定重建。我对照了 Qt 6.10.1 源码：
  - 数值框按回车时，`qabstractspinbox.cpp:1065-1067` 在 `emit editingFinished()` 之后还会执行 `emit returnPressed(); emit d->edit->returnPressed();`，这时数值框已被删。
  - 下拉框在 `qcombobox.cpp:1437-1438` 发完 `activated` 后还会对已删对象发 `textActivated`。
- 现场情形：调机时把「最低分数」从 0.50 改成 0.60 再按回车 → 已释放内存被访问。Debug 版（0xDD 填充）必崩，Release 是未定义行为。产线在同一进程里，崩了就停线。BV 的枚举类查找期参数（如 modelPointMode）在下拉里选一项也会崩。
- 修法：
  - 只是值变了就原地写回控件，学 `PropertyPanel::writeBack`，不重建；
  - 结构真变了才重建，且用 `takeWidget()` + `deleteLater()`，或排队合并后再重建；
  - tplpage 补一步：用真按键在数值框里按回车、在下拉里选一项。

**C2. 换型时在途的回测 / 撤回结果会写进新配方**（Review Focus 5）
- 位置：`TemplatePageController.cpp:123-141`（`reset()`）、`:302-305` 和 `:691-713`（撤回）、`:556-625`（回测）、`TemplateEval.cpp:189-230`；接线在 `main.cpp:2237`。
- 撤回是必然发生：`reset()` 只清「排着的」撤回，正在跑的那次评估回来后，`finishRevert` 照样执行 `writeEntryModel(&m_solution…)`。
- 回测是竞态：停止标志只在两张图之间检查。`switchToPath` 停线、装配、起线全程占着界面线程，作业若在这段时间跑完，结果事件排在 `recipeChanged → reset()` 之后才送到，此时 `bStopped == false`，判过就生效。
- 后果：同一流程的配方节点同名，新品种的节点会被写进旧品种的模板路径（旧的 assetDir）；新配方的版本库多出一个 vN，审计记「生效」，产线下一件就用错模板。顺带，被停掉的那次回测会把 lastBacktest 写进新配方的版本库。
- 修法：控制器加一个「方案代号」，`reset()`（以及任何整份换方案的路径）时递增；回测、撤回、评估回来时代号不对就丢弃（删候选文件，不碰新配方的参数和版本库），`reset()` 同时清掉 `m_revert`。
- 说明：这几处代码在另一位评审的控制器文件里，但属于 Review Focus 5 和 main.cpp 的接线。

###### Important（应修）

**I1. BV「改模板」入口落到模板制作页，BV 模板条在被藏起的工作台上打开**
- 位置：`RunWindow.cpp:1011-1041`，与 Ruling 29（子页跨生产态保持）叠加。
- 情形：上次停在「模板制作」，之后从对位面板或对位窗口点「改模板」→ 进调机态 → 屏上是模板制作页（选中的还是别的条目）；`openBvTemplate` 配置的是看不见的 BV 模板条。在调机态第 1 页时点这个入口也一样。
- 修法：调 `openBvTemplate` 之前先 `setSetupPage(0)`（Ruling 35 定了 BV 模板条留在工作台）；或者对没开取图变换的节点改走 `showTemplatePage(工位, 节点, …)`。

**I2. 模板页写了参数，没有通知其它参数视图；按品种的 BV 会因此写错品种 / 槽**
- 现状：main.cpp 对其它每个写方的接线都在（约 879-930 行，以及 1571 / 1635 / 1835 行），唯独 tplCtl 一条都没有。训练、撤回、改查找期参数、按品种分开 / 拷贝、增删模板之后，工作台属性面板、BV 模板条、运行画面参数页签、节点设置窗口都显示旧值。
- 更严重的情形：`writeEntryLive` / `writeEntryModel` 会 `pBv->selectTarget(…)`，把节点记账的写回目标改成模板页那一槽。工程师回到工作台时，BV 条仍显示自己选的「品种 3 · 候补 1」；这时改一个模板级参数，`bvMirrorAfterEdit` 按记账的目标写回，实际改掉的是另一个品种的模板，产线当场热更新。
- 修法：控制器每次写完发一个「写了参数（工位, 节点）」的信号；main.cpp 把它接到 `editor.onExternalParamCommitted(工位, 节点, QString())`、`window.refreshParams()`、`setup.refreshParams()`；切回工作台时重摆一次 BV 条。

**I3. 「停止」在两种情况下无效，但按钮照样显示**
- 位置：`TemplatePageController::stop`（`:552-554`）只设作业的停止标志；排队的回测由 `startQueued` 启动，`startBacktest` 会在 `TemplateEval.cpp:154` 把 `m_pStop` 清掉。
- 情形 1：点「训练」后马上点「停止」（此时回测正排在当前图评估后面）→ 停止被吞，回测照常跑完，判过就生效。Ruling 22 写的「代价：要等评估那一张跑完」低估了问题。
- 情形 2：撤回期间 Stop 按钮也露面，但单张评估根本不看停止标志，点了无效。
- 修法：`stop()` 直接作废排着的回测 / 撤回（删候选、记「已停止」）；撤回期间要么藏掉 Stop，要么让它真的生效。

###### Minor（可修）
1. **焦点经过也写参数。** 右栏数值框只要失焦或按回车就 `setLive`，值没变也照写 → 置脏、记一条审计、清掉「本配方尚未设定」标记、触发重评。`PropertyPanel` 有 `sameAsRowValue` 挡这件事，这里没有；应先比值再写。
2. **`pageMessage` 没人接。** 头文件写着「宿主转到底栏」，实际没连。页面藏着时回测结束（生效或没过）的话没人看得见。
3. **`level` 属性没有任何样式规则。** 主题里找不到 `[level=…]`（`TemplatePage.cpp:67 / 501 / 516`），成功、警告、错误、「线上」看起来一样；运行中改属性还需要重新 polish。
4. **编辑器顶栏方案名会撑宽。** `RunWindow.cpp:1152` 给编辑器顶栏方案名加「（已保护）」，但它是普通 QLabel（`EditorToolBar.cpp:256`），工作台最小宽会变大；protect 用例没量宽度。应改用 ElidedChip，或像顶栏那样单独挂一枚会让路的标签。
5. **配方对比的闸实际不起作用。** `RunWindow.cpp:904` 核的是正在跑的方案；配方管理只在调机态开得出来，这把锁必然已经解开。真正可能受保护的是被选中的另一流程配方，它不问口令就能比，看得到参数。
6. **保护段损坏时提示误导。** 每次都提示「方案口令不对」，配方管理的保护菜单也说「口令不对」，现场看不出是文件坏了（Ruling 44 的自救办法是删段）。提示应写明「保护段损坏」。
7. **部分存盘失败时盘上与内存不一致。** 保护存在流程文件里，流程文件先写、配方文件后写。后一步失败时内存已退回，但盘上的保护已经改了，而界面说「保护没有改」。
8. **统一入口可能悄悄走不通。** 转页前没确认模板页列得出这个节点（例如装配位置工位里既不是 Mark 也不是卡槽的模板节点）；`showTemplatePage` 不看 `focusEntry` 的返回值，工作台又已经藏掉了模型区。找不到时应留在工作台并说一句。
9. **Ruling 35：转过去时丢了 BV 条上的选择。** 按品种的 BV 点「训练」时，模板页选「当前品种模板 0」，而不是工程师刚在 BV 条上选的品种 / 槽；应把条上的目标一起带过去。
10. **换型后模板页画面陈旧。** 停在第 1 页时换型，`reset()` 之后页面仍显示旧图、旧手柄、掩模会话和静态底图，标题行却写「图：（没有）」。
11. **「删除模板」一下就删。** 对线上模板一次点击即生效（`TemplatePage.cpp:243`），而本项目其它就地的破坏性动作都用「再点一次确认」。
12. **规格 §7 有几项没做，台账也没记裁定：** BV 的「精定位预览」与精定位工具类型、「保存在」、建模参数只读摘要以及 NCC 角度进草稿（`setDraftModelParam` 没有界面入口）、清单状态「回测未过」。
13. **版本记在谁头上不对。** `TemplatePageController.cpp:586` 在回测结束时才取 `fnUser()`，回测期间换了人就记成后来那个人；应在 `train()` 时取。
14. **测试缺口：**
    - 没有任何用例用真按键驱动右栏编辑器（本来能照出 C1）；
    - RunWindow 的「换型 → retainCurrent → 强制回生产态」没有自动化覆盖（AsmUiRig 里没有 RecipeManager）。台账 Ruling 43 说「换型留锁」那处变异让 protect 场景变红，但这个场景里根本没有换型，这处变异只可能被 TestSolutionLock 的单元用例照出来；
    - BV 入口的闸、配方对比 / 推送的闸都没覆盖；
    - 第 1 页上换型、换工位都没有用例。
15. **ADR 0009 与实现不一致。** ADR 写「换型清掉」解锁，Ruling 39 实际保留新方案那把锁，ADR 需要改。另有两个小处：`setTemplatePage` 的 connect 没加 `UniqueConnection`；`<QHideEvent>` 引了没用。

##### 放下没评的部分
- **配方管理里改名 / 删除别的受保护流程的配方：** 规格列的闸里没有这两项；ADR 把文件层面的改动排除在外，配方库管理由 ManageRecipe 权限管。
- **生产态双击检查项改上下限不问方案口令：** 规格 §9 没列，与 MERLIC 运行环境开放参数的做法一致。
- **换人后草稿还在：** 规格只说换方案时清空。
- **口令强度和解锁按盐认：** 4 位、PBKDF2 1 万次、不限尝试次数、只按盐认锁，都在 ADR 0009 的威胁模型之内（能改文件的人直接删保护段即可）。
- **Debug 夹具 `QUARTZ_DEV_LOGIN` 恢复调机态时不经闸：** Release 不编译这段。
- **生产态「模板设置」窗口仍是不留版本的训练路：** Ruling 27 与规格 §1 已推到 Q3。
- **Ruling 26（装配主干带 nProduct）：** AsmStepCore 不在我的文件范围内，理由（与 AlignEngineSnap 同口径）看上去说得通。
- **控制器内部，属另一位评审，这里只点出位置：**
  - `loadImage` / `revertTo` 在界面线程读大图，违反全局约束「界面线程不读大图」；
  - 控制器的审计文字走了翻译，与裁定 P6-g「审计照旧中文」不符；
  - 回测判据与版本语义。
- **模板页写 BV 时作废工作台推迟写回的那几笔：** 涉及更深的 BV 编辑器语义，留给另一位评审和 BV 负责人。

##### 建议
1. 右栏改为「值变了原地刷、结构变了才推迟重建」，补真按键用例。
2. 控制器的所有异步回调统一核「方案代号」。
3. 补上「写了参数」信号和 main.cpp 的三条接线。
4. 补用例：用假评估器加一个闸门，在回测 / 撤回进行中换型；第 1 页时点 BV「改模板」；RunWindow 换型重新上锁（发 `recipeChanged` 或在台架里接 RecipeManager）。

##### 结论
**Ready to merge?** With fixes。

**理由：** 版面状态机和保护闸的主体都可靠，有测试支撑。但 C1 是一次普通的「改分数按回车」就会让产线进程崩溃，C2 会把一个品种的模板写进另一个品种的配方并当场生效。I1–I3 会让用户的明确操作（改模板入口、BV 条的选择、停止）失效或落到错的品种上。按计划的修正轮，Critical 和 Important 逐条先红后绿修完，再合并。
