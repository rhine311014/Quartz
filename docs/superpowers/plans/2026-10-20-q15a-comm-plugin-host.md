# Q15a 计划：通讯插件底座

设计：`docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md`（R1–R12）。工作树 `.claude/worktrees/q15-comm`（分支 `worktree-q15-comm`，从 Q14g `319600b` 开）。
用例名英文、含 `Q15a`；纯判据放无部件的函数（QCoreApplication 用例），真 DLL 用测试插件。

## T1 运行时与汇集器补字段

- `LineSource::Plugin`（`lineActorOf`、`remoteBitOf` 0x08、`accessAllows`、`LineControlService` 自发错误过滤）；`LineArgs::strMeasId / strPartId`；`LineResultRecord::strMeasId / strPartId / nExecStartMs`；运行时交给 `beginSingle` / `beginContinuous`。
- 用例：TestLineRuntime（插件来源的受控 / 接管）、TestLineResults（meas / part / 起始墙钟随结果）。

## T2 ABI 与纯逻辑

- 新 `src/12通讯插件/CommAbi.h`（纯 C）；新 `src/10应用/CommPluginModel.h/.cpp`（纯逻辑）：配置读写与修复、参数声明解析与收拾、动作 JSON 解析、事件 JSON（状态 / 结果 / 动作完成 / 错误）、状态快照 JSON、配方 JSON。
- 用例：新 TestCommPluginModel。

## T3 宿主

- 新 `src/10应用/CommPluginHost.h/.cpp`：发现加载（SEH）、实例（create / start / stop / destroy、Shutdown 事件；不设超时——取舍 T1-h）、事件队列（有界、丢弃数）、动作排队 → 界面线程 `submit`（来源 Plugin、ActionDone）、受控位、快照（状态 / 配方 / 结果仓库）、实例日志；`Paths::pluginsComm()`。
- 测试插件 `src/tests/plugins/假通讯/`（quartz_comm_fake + major2 / dup / crash 变体）。
- 用例：新 TestCommPluginHost（真 DLL + 内存运行时步骤）。

## T4 组合根与文档

- main.cpp：构造、加载、读配置、启动启用的实例、接配方信号、退出顺序；源码规则用例。
- 文档：CONTEXT（通讯插件、插件实例、事件、动作、访问等级）、README 一段、`src/12通讯插件/README.md`、`docs/SDK-插件.md` 通讯插件一节、取舍、ADR 0039、译文。

## 实际差异

- T1：作业标签做成 `LineJobTag{strMeasId, strPartId}` 交 `beginSingle` / `beginContinuous`（缺省参数），汇集器同时记作业开始的墙钟；连续启动的标签在「起来了」之后、进运行中之前才挂上（起不来的天然不残留），进运行中用过就清。
  汇集器另给 `runningJobTag()`（宿主发 JobStarted 用）。控制块服务的自发错误过滤加 Plugin。
- T2：动作名区分大小写；`recipeId` 要 qint32 范围的整数；测量号 / 零件号要字符串、≤ 256 字符；实例名重名在读盘时加「 #编号」、在增改时拒。状态名照 MERLIC（运行中 = `ContinuousExecution`）；时间戳用 `QTimeZone(QTimeZone::UTC)`（`QTimeZone::utc()` 会写成 `+00:00`）。
  模型另加 `commSourceName`（Error 事件的来源）。
- T3：句柄随起停建毁（取舍 T1-i）；事件发给全部运行着的实例（T1-j）；ActionDone 只回发的实例、排着时实例停了就丢（T1-k）；崩溃拉黑（T1-l）；锁序（T1-m）。
  跨线程共享的状态（事件扇出、快照、结果仓库、日志尾巴）放在 `Shared` 里，汇集器收件箱与插件线程经它，宿主析构先停全部实例再断开排队。假插件落 `testroot/plugins/comm`（不进主程序的真目录），变体 major2 / minor9 / dup / crash。
- T4：组合根在 IO 控制线之后建宿主、开机前起启用的实例；配方表接换型管理器（扫描、换型后刷新）；退出在运行时 shutdown 之后、IO 控制线之前停全部实例（源码规则用例）。
- 评审修正（台账 `review-q15a-A.md` 重要 2 / 次要 11、`review-q15a-B.md` 重要 9 / 次要 12，严重都是 0；逐条裁定见取舍 T1-n 起）：
  坟场（拉黑实例的上下文永不释放）、改实例时受控位只在最后算一次、开机后补配方号与 RecipePrepared、接管 / 交还发 StateChanged（带 takenOver）、
  ActionDone 带作业号、Ready 带刚结束的作业号、JobStarted 只在进了运行态之后发、事件晚于快照、`execStart` 改名 `jobStart`（每件计时留给 Q15f）、
  校验结果过大 / 两次不一致当错、paramSpecs 崩了拉黑、SEH 补全（函数表拷副本、字符串有界拷、栈溢出复位）、在途动作上限 64、日志信号与实例变化通知排队合并、
  宿主自己的日志行也按实例级别过滤、队列关闭后 waitEvent 不阻塞、没有运行着的实例时结果不序列化、读坏过的配置存盘前备份 `.bad`、编号溢出、`quartzCommPutStr` 放不下写空串；
  假插件加上膛崩溃、暂停读、停后留事件、事件当场快照，变体加表太短 / 没名字 / 不导出。
