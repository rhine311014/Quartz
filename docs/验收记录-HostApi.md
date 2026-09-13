# 验收记录 — 宿主接口（把流程做成接口供上位机接入）

> 切片：`worktree-host-api`（工作树 `.claude/worktrees/host-api`），基于 `origin/main` 分叉。
> 设计 `docs/superpowers/specs/2026-09-13-quartz-host-api-design.md`，
> 计划 `docs/superpowers/plans/2026-09-13-quartz-host-api.md`（8 任务 / 40 步）。
> 交付文档 `docs/SDK.md`。
>
> **产品定位**：用户 2026-09-13 裁定 Quartz 是**纯视觉软件**，运动控制不在范围内。
> 本切片就是那条裁定的落地——把整条流程做成接口，让上位机接进来触发、取结果、取图像。

---

## 1. 结果一览

### 1.1 闸门实测

| 闸门 | 结果 |
|---|---|
| 全目标构建（`cmake --build --preset debug`） | 退出码 0，**0 条警告** |
| 全量用例 | **552 passed / 0 failed**（本线开工基线 538，新增 16 条） |
| 无头 `--solution recipes/default.json --frames 20 --fps 20` | `records=20 target=20`、`pass=20`、`result=ok`；插件 `loaded=24`、相机插件 `loaded=2` |
| GUI 12 s 冒烟 | `ExitCode=0`，日志 **0 条 `[ERROR]`** |
| **干净工作树复验** | 从 HEAD 新建工作树（`.claude/worktrees/host-api-verify`，游离头），**从零 configure + 全目标构建：退出码 0、0 警告 0 错误**（构建日志 497 行）。上一个切片就是省了这一步才推坏过一次 main |

新增的 16 条用例：`TestHostApi.cpp` 12 条（子进程驱动探针 10 条 + 同进程 2 条）、
`TestOverlayPainter.cpp` 4 条（纯逻辑）。

### 1.2 提交

十一个切片提交 + 两个合并提交，都在本地，**未推送**：

| 提交 | 内容 |
|---|---|
| `a2671ec` | 设计文档 |
| `d8c72b3` | 实施计划（8 任务 / 40 步） |
| `790ec8c` | 骨架——C 头、Qt 线程与生命周期 |
| `573c36e` | 探针程序与方案启停 |
| `a5bba03` | 结果队列与拉模式取结果 |
| `7cb2410` | 取原图裸像素 |
| `b34e34a` | 烧好叠加的显示图 |
| `68da6f7` | 在线改参 |
| `db19742` | C# 包装与示例 |
| `6fb9935` | SDK 文档、验收记录与开发记录 |
| `bca243d` | HANDOFF |
| `c0473af` | 合并 `origin/main`（HC4-T2 / HC5 / HC6-T1~T3 等六个提交），**无冲突** |
| （下一条） | 合并本地 `main`（对端会话未推送的 `8d5a0bb`），**零内容变更**，只为让 `main` 能快进 |

**合并后复验**：全目标构建退出码 0、**0 警告**；全量见下。
唯一与主干重叠的文件是 `src/tests/CMakeLists.txt`，两边各自往用例表末尾追加，
合并后双方条目都在（`TestHostApi` / `TestOverlayPainter` / `TestLinkMessage` /
`TestPartAggregator` / `TestHalconMemCache` 五个新条目齐全）。

**关于本地 `main` 的 `8d5a0bb`**：那是对端会话基于旧基点对 `StationRunner.cpp` 做的
一次重复修复。`origin/main` 上那个文件本来就是好的（我这条线的 `fe39957` 已修过同一处），
所以把它并进来是**零内容变更**——`git merge-tree` 算出的树与合并前逐位相同。
并它只为一件事：保住对端那个提交不丢，同时让 `main` 变成可快进。

### 1.3 新增文件

```
src/11宿主/
  quartz_host.h            交付给客户的 C 头（纯 C，不 include Qt/HALCON）
  HostApi.cpp              导出层：校验参数 → 编组 → catch(...) 兜底
  HostCore.h/.cpp          Qt 线程那一半：应用实例、底座、内核、全部动词
  HostResultQueue.h/.cpp   两段定长结果队列，满时丢最旧
  HostImage.h/.cpp         HALCON 图 → 裸像素（行间距、平面转交错）
  OverlayPainter.h/.cpp    叠加烧进 RGB888（不依赖 HALCON，可脱开 DLL 单测）
  probe/main.cpp           探针 = C++ 示例 = 子进程用例的被测对象
  csharp/QuartzHost.cs     C# 包装（单文件，零 NuGet 依赖）
  csharp/Sample/           C# 示例（net8.0 x64，存 BMP 不引 System.Drawing）
src/tests/TestHostApi.cpp        12 条
src/tests/TestOverlayPainter.cpp  4 条
docs/SDK.md                      交付文档
```

**内核一行未改。** 本切片只新增 `src/11宿主/`，加上根 `CMakeLists.txt` 一行、
`src/tests/CMakeLists.txt` 三处（源文件、链接、依赖）。

---

## 2. 裁定（执行期偏离计划之处）

按发现顺序，每条都写了为什么。

**① `root` 缺省改用「本 DLL 所在目录」，不是 `applicationDirPath()`。**
计划照搬了 `Paths` 的默认。但在 DLL 场景下 `applicationDirPath()` 指向**宿主 EXE**
的目录，而上位机的 exe 通常不在 Quartz 安装目录里——照计划写会去宿主 exe 旁边找
`plugins/` 和 `recipes/`，一个都找不到。顺带把 `QT_QPA_PLATFORM_PLUGIN_PATH`
也指到 DLL 旁边，否则 `qoffscreen.dll` 同样找不着。

**② 错误串按 UTF-8 边界截断。**
计划的 `toUtf8().left(errcap - 1)` 会把一个汉字从中间劈开，上位机拿到乱码尾巴。

**③ 结果队列**两段**都限长**，不只是待取那一段。
只限前一段的话，上位机一直 `poll` 却从不 `release`，照样能把帧池吃光——等于没限。
两段各 4 条，最坏钉住 8 块帧池块（这个数要记进帧池预算，见 §5 遗留）。

**④ 灌满用例的断言改写。**
计划原写死「排空后首条是第 5 条」，那要求 8 次触发**全部**产出记录；而上游的工位帧队列
本身也是定长丢最旧的，一次丢帧就会让那个数变成 4 或 6，用例变成假红。
改判三件对「丢最旧」本身成立的事：排空恰好 4 条、首条 `run_id` > 1、末 − 首 = 3。

**⑤ 绘制层不吃 HALCON。**
计划让 `bakeOverlay` 收 `RawImageView`（里面存着保命的 `HImage`）。改成收一个平铺的
`BaseImage`，于是 `OverlayPainter.cpp` 能直接编进测试目标跑纯逻辑。
`HostImage` 管「从 HALCON 弄成紧凑排列」，`OverlayPainter` 管「在紧凑像素上画」——
分开之后，画的这一半才测得动。

**⑥ 烧图放在队列锁之外。**
入队是工位线程干的，用的是同一把锁。在锁内烧一张 12 MP 的图会把工位线程挡住几十毫秒，
而产线节拍就是被它决定的。改成：持锁取 `shared_ptr`（廉价）→ 放锁、烧 → 回写缓存。

**⑦ 提前做掉计划留给 Task 7 的返工，并且做法不同。**
计划本打算 Task 5 出 RGB888、Task 7 接 C# 时发现 GDI+ 的 `Format24bppRgb` 其实是 BGR
再回头改。既然在 Task 5 就已经知道，就一次定死：
**`QZ_IMAGE_RAW` 保持相机原序（要保真），`QZ_IMAGE_DISPLAY` 恒 BGR（要能直接贴）**。
两档色序不同是有意的，已在 `quartz_host.h` 与 `docs/SDK.md` 各写了一段。
色序转换只在 `qz_image_copy` 一处做，绘制层仍用自然 RGB（好读好测）。
计划文档里那一段已就地更正，不留误导。

**⑧ 部署 `qoffscreen.dll` 从 Task 8 提到 Task 2。**
不提前就跑不起来——本切片第一次跑探针时原样撞上了 CLAUDE.md 陷阱 #8（见 §3）。

**⑨ 结项前自审又改了三处**（都在 `db19742` 之后、随文档一起提交）：

- `qz_image_copy` 的返回值语义在头文件里**说得不够死**。它与字符串出参是同一套约定
  （恒返回所需字节数，不够时一个字节都不写），但原来的注释没写明「判断成败要拿返回值
  跟你自己传的 `cap` 比」。常规用法先 `qz_image_info` 再按 `bytes` 开缓冲时两者恒相等，
  看不出问题；但凭经验拍一个缓冲大小的客户会把「缓冲不足」读成「成功」。补了三行说明。
- **启动失败时没停底座**。启动序列在 HALCON 那一步失败时日志已经起来了，
  而 `start()` 失败后只 join 线程就返回，没调 `shutdownFoundation()`。
  上位机很可能会重试 `qz_create`（等加密狗、等许可服务），所以补上。
- `invokeSync` 里**锁必须一直持到阻塞调用结束**这件事加了注释。
  `pCtx` 指的是 Qt 线程栈上那个 `QObject`，随 `exec()` 返回而消失；
  谁把它「优化」成先取指针再放锁，正好赶上 `stop()` 的那一次就是对已析构对象发信号。
  代价是所有动词彼此串行，这是有意接受的（每次调用只是一次微秒级的跨线程往返）。

---

## 3. 用例暴露并修掉的问题（都是先跑出红再改）

| 现象 | 根因与处置 |
|---|---|
| 探针 `CREATE=fail 启动超时（30 秒）` | **CLAUDE.md 陷阱 #8 原样命中**：`platforms/qoffscreen.dll` 没部署，进程在 `QGuiApplication` 构造处静默挂死。有意思的是抓住它的正是我自己写在超时文案里的那句诊断——那句话是照着陷阱清单写的。CMake 里补了拷贝，并写成「找不到导入目标就配置期 `FATAL_ERROR`」：宁可配置期报死，也不留一个跑起来才吊住的坑 |
| `warning C4005: QUARTZ_HOST_BUILDING 宏重定义` | CMake 与源码各定义一次。去掉源码那份，让 CMake 独家掌握——编进本 DLL 的每个源文件都要看到同一份定义 |
| 全量 51 条失败，全指向 `plugins/cameras` 为空 | **不是本切片引入的**：`run_tests.ps1` 只构建 `quartz_tests` 目标，而相机插件是另外的目标。全新工作树从没做过全目标构建，所以那个目录是空的。补跑 `cmake --build --preset debug` 后恢复。**教训**：新工作树的第一道闸门必须是全目标构建，不能直接跑测试 |

另外记一条**没有出问题但值得留档**的：本工作树里 `StationRunner.cpp` 的
`setCommAccess` 位置是对的（我这条线的 `fe39957` 早已修过）。
主干上另有一个 `8d5a0bb` 修同一处，是另一条会话在**本地 `main`** 上做的；
本地 `main` 是个过期引用，与 `origin/main` 已分叉。以 `origin/main` 为准。

---

## 4. 人工验收清单（请用户复测）

1. **三条硬约束的第三条**：同时开着 Quartz 图形界面和一个用本 DLL 的上位机，
   让两边各自装配**同一台真相机**，确认后启动的一方报错而不是静默抢占。
2. **换型**：跑着的时候 `qz_open_recipe` 换成另一份方案，确认工位名、检查项都跟着变，
   且旧结果拉不出来了。
3. **换型失败的两段语义**（§2 的裁定③相邻项，代码里写了但没有自动用例）：
   传一个不存在的路径 → 旧方案应当**原封不动**、还能继续跑；
   传一个语法对但装配不了的方案（比如引用了不存在的相机品牌）→ 旧方案**已经没了**，
   `qz_recipe_path` 交空串，此时 `qz_start` 应当报「尚未打开方案」。
4. **真相机 + 彩色图**：本切片的自动用例只跑过仿真相机与灰度图。
   接一台彩色相机，确认 `QZ_IMAGE_RAW` 是 RGB、`QZ_IMAGE_DISPLAY` 是 BGR，
   两张图在上位机里颜色都正常（红蓝没颠倒）。
5. **大图**：用 12 MP 图跑一轮，确认取图与烧图的耗时可接受，
   且连续跑不涨内存（每条结果都 `release`）。
6. **文字叠加**：本切片的自动用例覆盖不到文字（纯逻辑测试进程没有字体数据库）。
   跑一个会画文字的节点，确认显示图上文字正常、不是方块。
7. **部署到一台没装开发环境的机器**：按 `docs/SDK.md` §6 的清单拷文件，
   确认 C# 示例能跑起来。这一条是整份 SDK 文档的真正验收。
8. **`.NET` 以外的宿主**：如果实际上位机是 C++/MFC 或 LabVIEW，
   请用 `quartz_host_probe.exe` 的源码试一遍加载方式。

---

## 5. 遗留

### 5.1 有意不做

- **回调/推模式**。有意只做拉模式：回调会发生在 Quartz 自己的线程上，
  上位机在那里碰界面控件就崩，且栈毫无指向性。理由已写进 `quartz_host.h` 与 SDK 文档。
- **多实例**。一个进程一个 `QzInstance`（Qt 应用实例是进程唯一的）。
  要多个方案同时跑，起多个进程。
- **主从/远程**。设计文档 §2 记了「日后包成服务进程」的可能，本切片不做。
  接口形状（句柄 + 拷贝语义 + 拉模式）是照着那一天能平移设计的。

### 5.2 发现但未修的

1. **语义色取值是重复的**。`OverlayPainter.cpp` 里的三个颜色抄自
   `src/09界面/主题/Theme.cpp` 的浅色令牌（`#1A9B4B` / `#C62839` / `#1F7FE0`）。
   抄而不是复用，因为 `Theme` 长在 `quartz_ui` 里而本 DLL 不能依赖界面层。
   **改主题色时两处要一起改**。根治要把颜色表下沉到 `abi`，那是跨线改动，
   得界面线点头——已在两处代码里注明。
2. **结果队列最坏钉住 8 块帧池块**（两段各 4），这个数**尚未记进 `poolBlocksFor` 的账**。
   架构线 HC4-T1 的帧持有者账是唯一口径，上位机接入时应当把这一份也登记进去，
   否则多相机高分辨率场景下池会被悄悄吃掉一块。**需要与架构线确认。**
3. **`qz_poll_result` 不区分工位**。多工位方案里结果是混着来的，
   上位机按 `QzResult.station` 自己分流。够用，但如果实际用法是「每个工位一条线程各拉各的」，
   需要加一个按工位过滤的重载。等真实用法明确了再加。
4. **显示图缓存没有上限之外的淘汰**。缓存挂在结果条目上，随 `release` 一起消失，
   所以不会泄漏；但同一条结果反复取显示图只烧一次，若上位机在两次取图之间改了参数，
   拿到的仍是旧图。这是「结果是一次运行的快照」的正确语义，记在这里以免日后被当成缺陷。
5. **C# 工程不进 CMake 构建**（CI 里没有 .NET），只作为交付物随源码走。
   本机装了 .NET SDK 10.0.400，所以这一轮是**真跑过**的（见 §6），
   但它不在闸门里，将来改了 C ABI 而没同步 `QuartzHost.cs` 不会被自动抓住。

### 5.3 跨线协调项

- **架构线**：§5.2 第 2 条（帧池账要加上宿主结果队列的份额）。
- **界面线**：§5.2 第 1 条（语义色表是否下沉到 `abi`）。
- **合并**：本分支与 `origin/main` 只有 `src/tests/CMakeLists.txt` 一个文件重叠
  （两边各自往用例表末尾追加），合并时手工看一眼即可。

---

## 6. C# 侧的实测（本机已跑通，不是纸面结论）

`dotnet build -c Release` 零警告零错误；示例端到端跑通：

```
VERSION=Quartz Host API 0.1
CREATE=ok
OPEN=ok RECIPE=...\probe.json
STATIONS=工位1
START=ok RUNNING=1
RESULT=1 station=工位1 ok=1 items=1 frame=1
  ITEM 浓淡.统计值 = 49.2794 [-, -] ok=1
  IMAGE 640x480 -> ...\quartz_1.bmp
STOP=ok RUNNING=0
```

两处值得记的实测：

- **中文原样穿过 C ABI**：工位名「工位1」、节点名「浓淡」、检查项名「统计值」都正确，
  说明 UTF-8 编组那三条约定成立。
- **±1e9 的「不限」哨兵**在界面上显示成 `-` 而不是 `1000000000`。
- **色序做了独立复核**：把生成的 BMP 用 GDI+ 读回来，ROI 边框像素 `R=31 G=79 B=127`，
  该处背景灰是 32（仿真图的行渐变），按 50% 抗锯齿反推恰好是语义色 Info `#1F7FE0`
  （`R=31 G=127 B=224`）。GDI+ 按 `Format24bppRgb` 读到的 R 是 31 而不是 224——
  说明我们写出的 BGR 字节序与它期望的一致。写成 RGB 的话红蓝会颠倒。

---

## 7. 环境

- Windows 11 Pro 22631，Visual Studio 2026（MSVC 14.51），CMake 生成器 `Visual Studio 18 2026`
- Qt 6.10.1 msvc2022_64，HALCON 26.05 Progress XL
- .NET SDK 10.0.400（C# 示例用；不进 CMake 构建）
- doctest 2.4.12
