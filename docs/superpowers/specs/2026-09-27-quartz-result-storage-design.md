# ① 结果落库与按条件存图 —— 设计稿 v1（09-27 晚，本机）

> 2026-09-28 收尾：本稿原在 `docs/handoff-wip/`（交接用的临时目录，已删）。文中提到的评审原文、摸底 JSON、逐步账本查 `git show ab3c71d:docs/handoff-wip/<文件名>`；取舍记录（Ruling）汇总见 `2026-09-28-quartz-ui-track-rulings.md`。

> 依据：`owl_survey.json` 的 storage 摸底 + 核查（VERDICT：7 条说法订正、12 条漏项、8 条设计疑虑）。
> 用户原话范围：SQLite 落库；按「全部 / OK / NG / 抽样」存图；日期分目录；磁盘配额 + 自动清理。
> 用户 09-27 裁定「全在本机做」；总体方案已确认，阶段间不再逐个问；推送 / 合并每次问。

## 0. 一句话

在**工位发布这条链**上挂一个由组合根注入的落盘出口（`IRunPersist`）：工位线程只做「判定要不要存 + 两次入队」（微秒级），
写图（`ImageWriter`）、写库（`RecordStore`，Qt6::Sql + QSQLITE）、清盘（`DiskJanitor`）各自一条线程。
存图条件放**机器级配置**（`config/storage.json`，可按工位名覆盖），不进配方、不进流程指纹。

## 1. 挂点与数据流

```
StationRunner::publish(rec)            （工位线程）
  └─ SolutionAssembler 装的包装：先 IRunPersist::onRecord(rec)（try/catch 包住），再原发布回调（界面桥 / 主从）
        PersistService::onRecord
          ├─ 取配置快照（shared_ptr，锁内拷一次）
          ├─ 该工位可落盘？（本地工位；来源 = 相机，或「模拟也落盘」打开）
          ├─ 写库行：RunRow（O(1) 拷 items / nodes 的隐式共享向量）→ RecordStore::submit(Insert)
          └─ 存图：decideImage(策略, bOk, bHasFrame, 计数器) → 闸门开？→ 本相机在途 < K？
                 → ImageWriter::submit(job{FramePtr, 路径, 格式, 在途令牌, 完成回调})
                    被拒 → RecordStore::submit(ImageState{路径, 被拒})
  写图线程：write_image → 完成回调：成功 → DiskJanitor::noteWritten(桶, 字节)；失败 → RecordStore::submit(ImageState{路径, 失败})
  清盘线程：保留天数 / 容量 / 最低剩余 → 按桶删 → RecordStore::submit(Purge{日, 工位, OK/NG})；闸门开关
  写库线程：攒批事务；队列一空就提交（AsyncSink 空闲钩子）；跨日时分片删过期行
```

- **为什么行先入队、图后入队**：写图失败的回报（ImageState）必须排在该行 Insert 之后才能 UPDATE 到。
  行在图入队之前入队 ⇒ 写图线程无论多快，它的回报在写库队列里都排在 Insert 后面（同一条 FIFO）。
- 试跑（LocalFlowRunner）与图集批跑（BatchRunner）不走工位发布，**天然不落盘**——与 ③ 不耦合（HANDOFF 里记的那条疑虑就此消解）。
- 宿主 DLL（HostCore）不注入出口 ⇒ 不落盘（第一期；客户 C# 侧自己存）。装配器只认纯虚接口，`quartz_host.dll` 不背 Qt6Sql。

## 2. 组件与归属

| 组件 | 位置 | 说明 |
|---|---|---|
| `AsyncSink` 加三个可选钩子 | 00工程底座 | `fnThreadStart` / `fnIdle`（队列排空且本轮写过 ≥1 条时）/ `fnThreadExit`，都在工作线程上调。不设钩子行为逐字不变 |
| `ImageWriter` 修缺陷 | 01视觉内核 | ① 扩展名：tiff→`.tif`、jpeg→`.jpg`（HALCON 实际落盘名），调用方给 `.tiff/.jpeg` 也认；② JPEG 质量：HALCON 语法 `'jpeg 90'`；③ 拆掉内建配额（移交 DiskJanitor），用例同步迁走；④ 每条 job 带完成回调 `fnDone(bOk, nBytes, strErr)` 与在途令牌 `pToken`（shared_ptr<void>，析构即还在途额度——写完、写失败、排空放弃、被拒丢弃都覆盖）；⑤ 注释「只建直接父目录」改成实情（mkpath 递归） |
| `StorageConfig` | 01视觉内核 | 机器级配置的纯数据 + JSON 读写 + 钳位；`policyFor(工位)` 合并覆盖 |
| `PersistPolicy` | 01视觉内核 | 纯函数：`decideImage`、目录与文件名、文件名正则、日期串；无 HALCON、无线程 |
| `IRunPersist` | 10应用（仅头文件） | 装配器看得见；宿主与用例都能编；不带 Qt6Sql |
| `RecordStore` | 10应用/存储 | Qt6::Sql；一条 AsyncSink<RecordOp> 线程；连接在线程上建、线程上关 |
| `DiskJanitor` | 10应用/存储 | 一条普通优先级线程（HC5 基线：不做线程优先级）；可注入剩余空间函数 |
| `PersistService` | 10应用/存储 | 实现 IRunPersist；持有上面三个；`status()` 给界面 / 报警轮询；`applyConfig()` 现改现生效（数据根目录除外） |
| 存储设置对话框 | 09界面/系统页 | 系统设置里一颗「存储与存图…」按钮（组合根注入，与「用户管理…」同款） |

`10应用/存储/*.cpp` 编进 quartz 与 quartz_tests（与 SolutionAssembler.cpp / 评测/ 同一做法），宿主不编。

## 3. 存图条件（机器级，可按工位覆盖）

`config/storage.json`（缺文件 = 缺省值；坏文件 = 日志报错 + 用缺省，不拒启动）：

```json
{ "version": 1, "enabled": true, "dataRoot": "", "records": true, "recordDays": 90,
  "includeSimulated": false, "inFlightPerCamera": 4,
  "images": { "mode": "ng", "sampleEvery": 10, "sampleKeepNg": true,
              "formatNg": "bmp", "formatOk": "jpeg", "jpegQuality": 90 },
  "stations": { "工位1": { "mode": "all", "formatOk": "jpeg" } },
  "disk": { "maxGB": 50, "minFreeGB": 20, "okDays": 7, "ngDays": 30, "whenFull": "roll" } }
```

- 模式：`off` 不存 / `all` 全存 / `ng` 只存 NG / `ok` 只存 OK / `sample` 抽样（每 N 件存 1 件；`sampleKeepNg` 为真时 NG 照样全存）。
- NG = 工位结果 `rec.bOk == false`（含中止）；超时记录（无帧）只写库不存图。
- 覆盖只覆盖 `images` 段里写了的键，其余跟随缺省。
- 格式按判定分开：NG 缺省无损（bmp 或 png，按 P0 实测定），OK 缺省 JPEG 90。**不硬性限制「全部」只能配 JPEG**：
  写不过来就按 RejectNewest 拒收并计数、报警；对话框里按实测给一句「约 N MB/张、每秒上限」的提示。
- 数据根目录：空 = `<exe>/data`；不许是盘根（`QDir::isRoot`，报「请建一个子目录」）。**改根要重启生效**，其余现改现生效。

## 4. 目录、文件名与图集兼容

```
<数据根>/images/<yyyy-MM-dd>/<工位>/<OK|NG>/<HHmmss>_<zzz>_P<件号>_S<序号>.<bmp|png|tif|jpg>
<数据根>/db/records.sqlite
```

- 工位名里 `\/:*?"<>|` 换成 `_`；日期与时刻取入队那一刻的**本地墙钟**。
- **命名固定，不做模板**：清盘只删「日期目录 / 工位 / OK|NG / 符合上面正则」的文件——固定命名是「绝不误删」的前提。
- 图集（ImageSet 扫本层 + 一层子目录，按 OK/NG 目录名认判定）：打开 `<日期>/<工位>` 这一级即可当图集用（订正摸底里「打开日期目录」的说法）。
  件号不进图集（ImageSet 只从 index.json 认件号）——不写 index.json，件号在文件名与库里。

## 5. 帧账：按相机限在途

- 每台相机一个在途计数（按 `Frame::strCamera`；文件来源的显示帧也拷了相机帧的元数据与 pKeepAlive，同一口径）。
  入队前 `++`，到上限 K（缺省 4）就拒收（计「在途满被拒」）；令牌析构 `--`。
- 写图队列容量 = Σ各相机 K + 4，正常情况下队列本身永不先满。
- 装配：`configure()` 在建相机之前调，返回「相机 → K」（该相机的消费工位里**没有一个会存图**时 K=0）。
  `poolBlocksFor(nBase, nQueueCap, nConsumers, nPersistInFlight = 0)` 末尾 `+ nPersistInFlight`（缺省 0 ⇒ 出货方案逐字不变）；
  `FramePoolInputs::nPersistCapacity` 改名 `nPersistInFlight`，清单一行「落盘出口在途（本相机上限）K」硬需求（原「队列 + 正在写 1」两行合并，
  因为在途计数本身含正在写的那一条）。三个入口显式设 `setGuiHolders`（界面 true / 无头 false）。
- 20 MP × K=4 ≈ 80 MiB / 相机，计入内存闸门。

## 6. 写库（RecordStore）

- 表 `runs`（一行一次运行）：`id, ts_ms（UTC 毫秒）, day（本地 yyyy-MM-dd）, station, recipe, run_seq, frame_id, part_no, ok, aborted,
  has_frame, origin（camera/sim/file）, trig, total_us, image（相对数据根）, image_state, items（JSON）, fails（JSON）`。
  `image_state`：0 不存 / 1 已交写 / 2 被拒（队列或在途满）/ 3 写失败 / 4 已清理 / 5 停存（磁盘闸门关）。
- 检查项与失败节点存成行内 JSON（`[{"n":节点,"i":名,"v":值,"lo":下限,"hi":上限,"u":单位,"ok":1}]`，NaN 与 ±1e9 写 null）。
  **不拆 items 表**：50 fps × 多工位下拆表行数 ×10；SQLite 自带 `json_each` 可查。
- 表 `meta(key, value)` 记 schema 版本；以后加列走 `ALTER TABLE ADD COLUMN`。
- 索引：`day`、`(station, ts_ms)`、`part_no`、`image`（部分索引，只含非空）。
- PRAGMA：新库先 `auto_vacuum=INCREMENTAL` 再建表；`journal_mode=WAL`、`synchronous=NORMAL`、连接参数 `QSQLITE_BUSY_TIMEOUT=2000`。
- 事务：写函数遇到没开事务就 `BEGIN`；满 500 条或开了 200 ms 就提交；**空闲钩子必提交**（停线几小时崩溃也不丢最后一批）；
  `COMMIT` 失败 → 回滚、这一批计「提交丢失」并报警。
- 打不开库（盘不在、权限）→ 这条失败计数；10 s 内不重试打开（节流），之后再试。
- 保留：`recordDays`（缺省 90）；跨日或启动时标记「待修剪」，**只在空闲钩子里**每次删 5000 行 + `incremental_vacuum`——大删除不堵队列。
- 连接名唯一（`quartz_records_<地址>`），线程退出钩子里 `close()` + `removeDatabase()`，避免 Qt 线程亲和报警。
- 行不带流程指纹：参数热改不重新装配，装配时算的指纹会过期、反而误导；带方案名（`Solution::strName`），参数改动的时刻在 audit.log。

## 7. 清盘（DiskJanitor）

- 启动时扫一遍 `images/`，建「日 × 工位 × OK/NG」桶的字节数与文件数；之后写图线程 `noteWritten` 增量更新；
  每 64 张或超容量时唤醒；平时 10 s 一轮。
- 一轮做三件事，顺序固定：
  1. **保留天数**（两种模式都做，是用户明确要的「留多久」）：早于 okDays 的 OK 桶、早于 ngDays 的 NG 桶删掉。
  2. **容量 / 最低剩余**：滚动模式下，从**最旧的一天**起，先删它的 OK 桶、再删它的 NG 桶，再下一天；**今天的桶绝不因容量被删**。
     删完仍超 ⇒ 闸门关（原因「配额满」/「剩余不足」），报警；停存模式下不删，直接关闸门。
  3. 闸门：条件解除（删够了 / 有人腾了空间 / 改大了配额）自动重开，并记一行日志。
- 只删：`images/` 下日期名目录 → 工位目录 → `OK|NG` 目录 → **符合文件名正则**的文件；删完空目录逐级收掉；不跟随符号链接 / 联接点。
  别的文件（用户手放的、index.json）原样不动，桶的字节数只算我们的文件。
- 每删一个桶：一行日志（日、工位、OK/NG、文件数、字节）；删的是 NG 桶且因为容量（不是保留天数）→ 报警「按容量删了 NG 图」。
  同时 `RecordStore::submit(Purge{日, 工位, ok})` 把对应行 `image_state` 1→4。
- 时钟回拨：目录名晚于今天的按「最新」处理，不会被当成最旧先删。

## 8. 组合根接线与起停顺序

- main.cpp / HeadlessRunner：`PersistService` 声明在装配器**之前**（后析构），`assembler.setPersist(&persist)` 一次；
  配置从 `config/storage.json` 读；`persist.start()` 在第一次装配之前。
- 退出：`assembler.stopAll()`（工位停，不会再有 onRecord）→ `persist.stop()`（写图排空、写库排空提交、清盘线程退出）→ 底座关日志。
- 换型 / 应用到运行：出口不停，`build()` 里重新 `configure()`；在途计数随令牌自然归零。
- 界面进程：1 s 定时器拉 `persist.status()`，比上次多了就报警（AlarmCenter 去重，文案不带计数）：
  存图被拒 / 写图失败 / 写库失败或提交丢失 / 闸门关（配额满、剩余不足、根目录不可用）/ 按容量删了 NG 图。
- 从机进程：同样按本机 storage.json 落本机工位（主推从只推 flow，工位级设置本来就到不了从机——机器级配置正好对上）。
  主机库**不记**远程工位与全线判定（第一期；要记得接 LinkAssembler 的记录出口与判定扇出，+1–1.5 天）。

## 9. 界面

- 系统设置 → 「存储与存图…」→ `StorageSettingsDialog`：总开关、数据根目录（浏览）、写库 + 保留天数、存图缺省（模式 / N / NG 必存 / 两种格式 / JPEG 质量）、
  按工位覆盖表（当前方案的工位 + 配置里已有的工位；「跟随缺省」）、磁盘（容量、最低剩余、OK 天数、NG 天数、满了：滚动删 / 停止存图）、
  「模拟 / 文件来源也落盘」、状态区（数据根、已用 / 剩余、今日行数与存图数、被拒 / 失败、闸门状态）。
- 确定：校验 → 写 JSON → 审计（`Audit::record("存储设置", 旧摘要, 新摘要)`）→ `persist.applyConfig()`；改了根目录提示「重启后生效」。
- 权限：`Capability::SystemSettings`（与系统设置同一道门）。

## 10. 不做（第一期）与代价

| 不做 | 理由 | 代价 / 以后怎么补 |
|---|---|---|
| ImageSave 节点 | 升 abi、插件失效、进指纹、从机也得装 | 存不了中间处理图；以后加节点，入队委托给出口 |
| 条码 / SN 进文件名与库（captureFields） | ResultTable 在 runOne 末尾销毁，要改 StationRunner + NodeRefs 登记 | 追溯只能按件号 + 时间；0.5–1 天 |
| CSV 导出、历史面板从库回灌、SPC 限值落盘 | 用户原话不含 | 库结构已为此留好；各 0.5–1 天 |
| 主机库记远程工位 / 全线判定 | 要动 LinkAssembler 两个出口 | 主机库只有本机工位；1–1.5 天 |
| 叠加图元烧进图 | OverlayPainter 在宿主 DLL；存 JPEG 还缺 imageformats 插件 | 存的是原图 |
| 宿主 DLL 落盘 | 客户 C# 进程、sqldrivers 路径在客户 exe 旁 | 客户自己存 |

## 11. 阶段（每段独立可编译、可测、单独提交）

- **P0** AsyncSink 钩子 + ImageWriter 修缺陷（扩展名 / 质量 / 完成回调 / 在途令牌 / 拆配额）+ 20 MP 写盘基准（skip 用例，`--no-skip` 手跑）→ 按实测定 NG 缺省格式
- **P1** StorageConfig + PersistPolicy 纯逻辑与用例
- **P2** RecordStore（Qt6::Sql 链接与 sqldrivers 部署）与用例
- **P3** DiskJanitor 与用例
- **P4** PersistService + IRunPersist + 装配器（configure / 在途上限进池块 / 包装发布）+ main / 无头接线与起停顺序 + 用例
- **P5** 界面：存储设置对话框 + 报警轮询 + 审计；截图核对
- **P6** 集成：无头 soak（临时 root、模拟也落盘、20 MP）对比不落盘的工位 P99；全目标构建、全量用例、节点健康；DEVLOG / HANDOFF

## 12. 验证要点（每段）

- 所有用例 `QTemporaryDir` + `Paths::setRoot`，绝不往 build/Debug 写图写库；子进程类用例同理。
- 变异：每段挑 3–8 条关键判据做变异（mut_run.py），必须全红。
- P4 起跑一次 GUI 截图夹具前先看用户在不在用（audit.log / quartz 进程）。

---

## 修订 v2（09-27 20:15，三路评审后：线程 / 数据安全 / 产品，全部经代码核实）

**缺省与来源**
- R1 模拟 / 回放来源缺省**照样落盘**，但图写进独立子树 `images_replay/`（行里 origin = sim / file）；`includeSimulated` 缺省改真（关掉 = 这类工位一行不写）。
  判来源：相机品牌 Sim / Fake → sim；工位图像源为文件 / 文件夹 → file（FrameClock 帧的 strCamera 恒为「文件回放」、无池块）。——本机方案全是回放，缺省不落盘等于功能看不见
- R2 中止（停线 / 换型打断的那一轮）只写行、不存图——全界面都不把中止当 NG（NG 墙、历史、报警）。
- R3 `recordDays` 缺省 30（每行约 1 KB，10 件/秒一天约 0.9 GB）；状态里显示库大小；库不进图的配额。
- R4 文件名带判定、件号未知时省掉：`NG_142305_017_P42_S1234.bmp` / `OK_142305_017_S1235.jpg`——拷出去也知道判定，ImageSet 认前缀。
- R5 RunRecord 加 `nWallMs`（工位线程盖一次墙钟），文件名与库行共用。

**帧账（线程评审 1/3/4/8/9）**
- R6 只要装了出口，**每台本地相机一律预留 K**（缺省 K=2，不看模式与开关）——模式 / 开关现改现生效才不会撞「在途满」或抢池；`inFlightPerCamera` 改了要重新装配（对话框写明）。
  有效上限 = min(装配时的 K, 当前配置的 K)。OK 图最多占 K−1 格，给 NG 留 1 格。
- R7 在途计数按键：相机帧用 `strCamera`；文件来源用 `station:<工位名>`（不占池块，但照样限 K，防内存堆积）。计数格是 shared_ptr<atomic>，令牌删除器捕获它；装配时只增不删。
- R8 `ImageWriteJob` 成员顺序：pToken → pKeepAlive → hoImage（析构：图先死、池后死、额度最后还）。[已改]
- R9 装配器 `build()` 开头调出口 `quiesce(5 s)`：工位已停，等写图队列清空，旧相机的池 arena 才能随相机一起放掉（队列里一帧就钉住整块 arena）。超时照常装配并警告。
- R10 装配器只调 `inFlightReserve()` 与 `noteCamera(名, 是否模拟)` / `noteStation(名, 是否文件来源)`，不复制消费工位的判据。

**图状态（线程 2、数据 7）**
- R11 工位线程先定图的命运（决定 / 闸门 / 取令牌），**再插行（带最终状态 0/1/2/5）**，再交写；只有交写被拒才补一条 ImageState(2)。
- R12 AsyncSink 加 `submitReserved`（额外预留格，只给 ImageState / Purge 这类回报用），回报不因「满了拒最新」丢掉。
- R13 排空超时放弃的回报 fnDone(false)（AsyncSink 加 fnAbandon，锁外逐条回报再析构）。[已改]
- R14 Purge 带**实际删掉的相对路径清单**（一桶一条），库里逐条 `UPDATE … WHERE image=? AND image_state=1`（走 image 部分索引）；删不掉的文件不标。
- R15 起停顺序：起 = 写库 → 清盘 → 写图；停 = 写图 → 清盘 → 写库（回报的生产者先停、消费者后停）。所有提前退出路径先停出口再关日志。

**清盘（数据 1–6、产品 3）**
- R16 容量删的顺序：① 回放子树（除今天外，旧→新）② 生产 OK（除今天外，旧→新），再修剪今天的 OK（最旧的文件先删，60 s 内新写的不碰）
  ③ 生产 NG（旧→新），但**不越过 NG 最少保留天数**（新键 `ngKeepMinDays`，缺省 7）。仍超 → OK 闸门在 100% 关、NG 闸门在 105% 关。
- R17 剩余不足触发的删除**只删回放与 OK**，绝不为剩余空间删 NG；仍不足 → 两个闸门都关、报警。停存模式下两种都不删、只关闸。闸门有回差（OK ≤95% 重开、剩余 ≥ 阈值 +5%）。
- R18 **时钟前跳**：清盘记住「上次见到的日期」（`<数据根>/db/janitor_state.json`）；启动时今天比它晚 2 天以上、或运行中墙钟前进远超单调时钟 → **暂停按天清理**（图与库行都停）并报警，
  对话框里点「确认日期无误，恢复按天清理」才恢复。容量 / 剩余清理不受影响（它们按日期名排序，今天的桶本来就不整桶删）。
- R19 配置读坏或有警告 → 清盘只关闸、不删（「配置有误，清盘暂停」）。对话框里缩短天数 / 调小配额时先预估「会删几天、多少 GB、其中 NG 几张」再二次确认。
  `minFreeGB` 钳到卷容量的一半以内。
- R20 遍历：固定四层（树 / 日期 / 工位 / OK|NG）逐层非递归 `entryInfoList`，每层跳过 `isSymbolicLink() || isJunction()`；禁用 `removeRecursively` 与递归迭代器；
  只对命中正则的文件 `QFile::remove`，不改属性。用例带一个联接点。
- R21 账：按文件实删字节扣；删不掉的留在桶里退避重试、同一桶只报一次；容量删除开始前若距上次全量扫描超过 10 分钟先重扫；启动扫描期间被写过的桶扫完后重扫一次（去重）。
- R22 数据根独占：`QLockFile(<数据根>/.quartz_data.lock)`，拿不到 → 本进程不落盘并报警（同机主从 / 开了两个程序要各配各的根）。网络路径（UNC、DRIVE_REMOTE）拒绝（WAL 不支持网络盘）。
- R23 数据根从 `Paths::root()` 派生（用例改根即隔离），组合根解析一次、按值传给出口。

**写库（数据 8、线程 11）**
- R24 新库第一句 `PRAGMA auto_vacuum=INCREMENTAL`（在 WAL 之前），读回确认 = 2；`synchronous=FULL`（攒批提交，每批一次 fsync，断电不丢已提交的）；不改 busy 超时（Qt 缺省 5000 ms）。
  分片删用 `DELETE FROM runs WHERE rowid IN (SELECT rowid … LIMIT n)`（自带 SQLite 没开 DELETE … LIMIT）。连接与预编译语句放在工作线程独占的结构里，`removeDatabase` 前销毁；连接名用原子计数，不用地址。
  排空时（空闲钩子参数）跳过修剪。

**界面（产品 4/7/8/9）**
- R25 运行画面底栏加「存图」格（照通信格：ElidedChip、三档色、挂每秒刷新）：常态「存图 只存 NG · 余 612 GB」，琥珀「存图被拒 37」，红「存图已停：配额满」；
  报警按「段」只报一次（学 trackCommLinks），张数在格子里；点格子开存储设置（过权限门）。
- R26 存储设置对话框加「导出 CSV（日期范围 / 工位）」与「打开存图目录」（M3-T2 本来就有 CSV 导出）；顶栏「系统设置」的提示改掉；覆盖表注明「按工位名，对所有方案生效」。

**仍然不做**（v1 §10 不变）：ImageSave 节点、条码 / SN、历史回灌、主机记远程、叠加图、宿主落盘；另加：网络盘数据根、库的启动对账。
