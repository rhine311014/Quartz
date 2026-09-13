# Quartz 宿主接口设计：把流程做成接口供上位机接入

> 日期：2026-09-13　基线：`main` @ `5ce550d`（M4 通信切片结项）
> 角色：底层控制与超低延迟通讯线（Driver & Protocol Engineer）
> 缘起：用户 09-13「这个应该是纯视觉软件吧带着运控太大了，可以将流程做成接口直接让上位机那边接入显示图像这些」

**Goal:** 让上位机（C# WinForms / WPF）能把 Quartz 当成一个视觉引擎用——加载方案、换型、触发、取结果、取图像、在线改参——而不必知道 Qt、HALCON 或 Quartz 的任何内部类型。

**Non-Goal:** 不做运动控制。不做上位机推送整条流程（方案仍在 Quartz 里编辑）。本切片不做独立服务进程（但接口按「可包装成进程」设计）。不做界面嵌入。

---

## 0. 定位裁定：Quartz 是纯视觉软件

用户 09-13 明确：**不把运动控制纳入 Quartz**。本文件把这条记为产品裁定，后续所有规划以它为准。

理由（本线补充，供日后回看）：

1. **责任边界。** 运控牵扯驱动整定、安全回路、急停链路。视觉软件一旦自己动轴，出事时的责任归属就变了，还会拖进功能安全的认证要求。
2. **竞品都是这么分的。** 基恩士、康耐视、海康、奥普特都是纯视觉；运动交给机台的 PLC 与运控卡，视觉只负责「告诉它偏了多少」。
3. **M4 已经把出口那一半做完了。** PLC 读写、发送结果、四种协议、Modbus 从站映像——「结果送出去」这条路是通的。缺的正是反过来那一半：**上位机怎么驱动 Quartz、怎么拿到图**。本设计补的就是它。

**受影响的既有规划：**

- 缺口存档 **O-13**「二开 SDK 包」里本来就有「C++/**C# 宿主 API**」一项，但总体计划 M8-T5 只展开了算子脚手架与文档，宿主 API 从未细化。本设计就是它的细化。
- 之前本线提过的「运动同步与低延迟」立项**作废**。

---

## 1. 已定的四项决策（用户 09-13）

| # | 决策 | 取值 |
|---|---|---|
| D1 | 进程模型 | **先 DLL，后续用同一套接口包一层服务进程**。接口从第一天就做成进程无关 |
| D2 | 接口范围 | **运行 + 换型 + 在线改参**。不含推送整条流程 |
| D3 | 图像形态 | **两种都给**：原图裸像素，与烧好叠加的显示图 |
| D4 | 上位机技术栈 | **C#（WinForms / WPF）**。除 C 接口外还要交 C# 包装与示例 |

实现路线取 **A：DLL 内部起一条 Qt 线程，C 接口同步派入**。内核一行不改。
（备选 B「把内核去 Qt 化」等于重写调度层且会动到架构线地盘；备选 C「直接做进程」与 D1 的「先 DLL」相悖。）

---

## 2. 架构

```
上位机 C#（WinForms / WPF）
   │  P/Invoke
   ▼
QuartzHost.cs            句柄 → 类，输出缓冲 → Bitmap，错误码 → 异常
   │
   ▼
quartz_host.dll          C ABI：只有基本类型与不透明句柄
   │  编组到内部 Qt 线程并同步等待
   ▼
HostCore                 活在 Qt 线程上：QGuiApplication、ToolRegistry、
   │                     PluginHost、Solution、SolutionAssembler
   ▼
SolutionAssembler / StationRunner / CommPool / 算子      ← 一行不改
```

### 2.1 新增文件（`src/11宿主/`）

| 文件 | 职责 |
|---|---|
| `quartz_host.h` | **交付给客户的那份 C 头**。纯 C，绝不含 Qt / HALCON / C++ |
| `HostApi.cpp` | 导出函数实现：参数校验 + 编组到 Qt 线程 + 等结果 |
| `HostCore.h/.cpp` | Qt 线程上的那一半：持应用实例与装配器，实现全部动词 |
| `HostResultQueue.h/.cpp` | 定长结果队列，`qz_poll_result` 的数据源 |
| `OverlayPainter.h/.cpp` | 把 `DisplayPack` 的叠加图元用 QPainter 烧进 RGB 缓冲 |
| `HostImage.h/.cpp` | HALCON `HImage` → 裸像素描述（宽高、通道、行间距、字节） |
| `csharp/QuartzHost.cs` | C# 包装 |
| `csharp/Sample/` | 最小可跑示例（打开方案 → 启动 → 触发 → 显示图 + 结果表） |

`OverlayPainter` 与界面线 `GlImageView.cpp` 里那段绘制逻辑功能重复。**有意不合并**：那边是 `QOpenGLWidget`、需要 GL 上下文，搬不过来；而本线不动界面线的代码。记为遗留，日后若要抽公共件由界面线决定放在哪。

### 2.2 依赖与约束

- `quartz_host` 链 `quartz_vision`、`quartz_comm`、`Qt6::Core`、`Qt6::Gui`（QPainter 要它）、HALCON。
- **强制 x64。** 上位机必须是 x64 进程。
- HALCON 运行时与许可必须在上位机所在机器上。
- **DLL 与 Quartz 图形界面是两个独立实例**：各自装配各自的方案，**不能共用同一台相机**（相机是独占资源）。工程师用界面调方案并存盘，产线上位机加载那份方案跑。这条要写进 `docs/SDK.md` 的第一页。

---

## 3. C 接口形状

### 3.1 四条贯穿始终的约定

1. **句柄 + 基本类型。** 不出现结构体数组、不出现函数指针回调。P/Invoke 直接可用，日后包成进程时同一套语义照搬。
2. **字符串一律 UTF-8**，输出由调用方给缓冲与容量。这类函数**恒返回所需字节数（含结尾 0）**：
   够则填好并返回该数，不够则**一个字节都不写**并仍返回该数，调用方比 `返回值 > cap` 即知要重来，
   也可以先用 `cap = 0` 探长度。**不用「负的所需长度」表示缓冲不足**——那会与错误码撞车
   （需要 5 字节时返回 -5，正好是缓冲错误码，两种含义分不开）。这是 Win32 的既有惯例，C# 那边也顺手。
3. **返回值：负数一律是错误码，非负数是结果本身。**
   - 只有成败之分的动作（`qz_open_recipe`、`qz_start`、`qz_trigger`、`qz_param_set`…）：`0` 成功。
   - 有返回值的查询（`qz_poll_result` 的 1 有 / 0 无、`qz_item_count` 的条数、写字符串类函数的字节数）：直接返回那个非负数。
   这条统一之后，上位机只需判 `< 0` 就知道出错了，不必逐个函数记约定。
   凡可能失败的函数额外收一个 `char* err, int errcap` 写人读的中文原因：错误码用于分支，文案用于显示。
4. **`run_id` 是结果的句柄。** 不交出任何裸指针给上位机。

### 3.2 动词

```c
/* 生命周期 */
int          qz_version(char* buf, int cap);
QzInstance*  qz_create(const char* root_utf8, char* err, int errcap);
void         qz_destroy(QzInstance* h);

/* 方案与换型 */
int qz_open_recipe (QzInstance*, const char* path_utf8, char* err, int errcap);
int qz_recipe_path (QzInstance*, char* buf, int cap);
int qz_station_names(QzInstance*, char* buf, int cap);      /* 换行分隔 */

/* 运行 */
int qz_start   (QzInstance*, char* err, int errcap);
int qz_stop    (QzInstance*);
int qz_running (QzInstance*);
int qz_trigger (QzInstance*, const char* station_utf8, char* err, int errcap);

/* 结果：拉模式 */
int  qz_poll_result   (QzInstance*, QzResult* out, int timeout_ms);   /* 1 有 / 0 无 */
int  qz_item_count    (QzInstance*, long long run_id);
int  qz_item          (QzInstance*, long long run_id, int index, QzItem* out);
void qz_release_result(QzInstance*, long long run_id);

/* 图像 */
int qz_image_info(QzInstance*, long long run_id, int kind, QzImage* out);
int qz_image_copy(QzInstance*, long long run_id, int kind, unsigned char* buf, int cap);
/* kind: 0 = 原图裸像素   1 = 烧好叠加的显示图（RGB888） */

/* 在线改参 */
int qz_param_get(QzInstance*, const char* station, const char* node, const char* key,
                 char* buf, int cap);
int qz_param_set(QzInstance*, const char* station, const char* node, const char* key,
                 const char* value_utf8, char* err, int errcap);
```

三个 POD 结构（`QzResult` / `QzItem` / `QzImage`）只含定长字段与定长字符数组，不含指针，便于 P/Invoke 的 `[StructLayout(Sequential)]` 直接映射。

### 3.3 四个关键判断

**① 图像一律拷进调用方给的缓冲，绝不交出内部指针。**
零拷贝听着诱人，但帧池是**定长**的（架构线 HC1 刚把池块公式改成按消费工位数展开）。上位机漏掉一次释放就会饿死采集侧，现场表现是「跑一阵子就不出图了」——极难查。更要紧的是 D1 要求接口能包成进程，而**跨进程根本没法交指针**。拷贝一次让两种形态共用同一套语义。

**② 结果用拉不用推。**
回调要求上位机的线程模型配合；C# 尤其危险——回调发生在 Qt 线程上，上位机直接碰界面控件就崩，而这类崩溃的栈毫无指向性。拉模式也天然适配日后的进程形态。

**③ 参数值一律走字符串。**
内核的 `ParamSet` 是 `QVariant`，跨 ABI 传 variant 是灾难。字符串进来后由 `Solution::setParam` 按 `ParamSpec` 校验并转换——这条链已经有回显修正与拒绝原因，白捡。

**④ 结果队列定长、满了丢最旧，缺省 4 条。**
队列里每条结果持一个 `FramePtr`，**等于钉住一块帧池块**。上位机不调 `qz_release_result` 时，丢最旧保证采集侧不被饿死，代价是丢结果。容量必须计入装配期的池块预算（HC1-T4 的 `poolBlocksFor` 是唯一口径），宿主队列是一个新的消费方。这条写进 `docs/SDK.md`：**上位机应当尽快 release**。

---

## 4. 数据流

```
qz_trigger
   └─▶ StationRunner 跑一轮（既有路径，不改）
          └─▶ RecordPublisher 回调（既有）
                 └─▶ HostResultQueue 入队：
                        · 检查项与节点摘要 —— 值拷贝
                        · FramePtr        —— 持引用（钉住池块）
                        · DisplayPack     —— 持 shared_ptr
                        （**入队时不烧叠加图、不拷像素**）
qz_poll_result  ──▶ 取队首的 run_id 与摘要
qz_image_info   ──▶ 按 kind 算出尺寸（display 档此时才烧图并缓存）
qz_image_copy   ──▶ memcpy 进上位机缓冲
qz_release_result ─▶ 放掉 FramePtr 与缓存
```

**为什么烧图推迟到 `qz_image_info`**：上位机很可能只在界面可见时才取图，每帧都烧是白烧 CPU。烧过一次就缓存在该 `run_id` 上，重复取不重烧。

---

## 5. 错误处理

| 情形 | 处置 |
|---|---|
| 进程里已有 Qt 应用实例（上位机自己是 Qt 程序） | `qz_create` 返回专门的错误码并说明「本进程已存在 Qt 应用实例，无法在同一进程内加载」。**绝不硬闯**——那会崩在 Qt 深处，栈完全没有指向性 |
| 方案文件坏 / comm 段配错 | `qz_open_recipe` 失败，原因原样透出（内核已经给出带通道名与键名的具体文案） |
| 未 `qz_start` 就 `qz_trigger` | 返回错误，不静默排队 |
| `run_id` 已被 release 或已被挤出队列 | 返回专门的错误码，与「参数错」区分开——上位机据此知道是自己取慢了 |
| 输出缓冲不足 | 返回**所需字节数（正数）**且**一个字节都不写**；绝不截断、绝不越界。见 §3.1 第 2 条 |
| 内核抛出异常 | `HostApi` 每个导出函数外层 `catch(...)`，转成错误码。**异常绝不越过 C ABI 边界**——那是未定义行为 |

---

## 6. 风险

| # | 风险 | 对策 |
|---|---|---|
| R1 | **一个进程只能有一个 Qt 应用实例** | `qz_create` 检测 `QCoreApplication::instance()`，非空即拒绝并说明。见 §5 第一行 |
| R2 | **烧叠加图的文字要字体，Qt 要平台插件** | `qoffscreen.dll` 必须随 DLL 部署。**这条踩过**：缺它时进程在构造应用实例处**静默挂死**，无错误、无日志（已记进 memory）。CMake 里 POST_BUILD 拷贝 + 启动时显式设 `QT_QPA_PLATFORM=offscreen` |
| R3 | HALCON 运行时与许可 | `docs/SDK.md` 列明依赖清单；`qz_create` 失败时把 HALCON 的原始错误透出 |
| R4 | 上位机是 x86 | 加载即失败，文案要明确说「需要 x64」 |
| R5 | Qt 线程与上位机主线程的生存期 | `qz_destroy` 必须**同步**等 Qt 线程退出。不等的话上位机卸载 DLL 时线程还在跑，必崩 |

---

## 7. 无硬件验证方式

全部用文件夹回放方案，不需要相机、不需要 PLC。

| # | 判据 | 层次 |
|---|---|---|
| 1 | 用例进程 `LoadLibrary` 自己的 DLL 调 C 接口（照 `CameraPluginHost` 的既有做法），跑文件夹回放方案，触发→取结果→取图三条通 | C 接口 |
| 2 | 输出缓冲不足时返回**正的所需长度**且**一个字节都不写**；`cap = 0` 可探长度 | C 接口 |
| 3 | `run_id` 被 release 之后再取图，返回专门的错误码而不是崩 | C 接口 |
| 4 | 队列满时丢最旧：容量 4 的队列**连续触发 8 次只 poll 一次**，断言拿到的是第 5 次那一条（最旧的四条已被挤掉），且**帧池没有被耗尽**（连续再跑 20 帧仍出图） | C 接口 |
| 5 | `OverlayPainter`：给定底图与一个圆形叠加，断言圆周上的像素颜色变了、远离圆周的像素**逐字节未变** | 单元 |
| 6 | `qz_param_set` 改判定上下限后下一轮结果的 ok 随之变化（走完整的 setParam 热更新链） | C 接口 |
| 7 | 已存在 Qt 应用实例时 `qz_create` 明确拒绝（用例本身就有 `QCoreApplication`，天然覆盖） | C 接口 |
| 8 | C# 示例能打开方案、显示图、显示结果表 | 人工 |

判据 5 的「远离圆周逐字节未变」是有意的：只断言「画了东西」照不出画错位置。

---

## 8. 不在本切片

- 推送整条流程 / 增删节点（D2 之外）
- 独立服务进程与共享内存（接口按可包装设计，实现留后续切片）
- 界面嵌入（OCX / HWND 寄生）
- 相机的直接控制（上位机要控相机应当走 Quartz 的方案配置，不另开接口）
- 多实例（一个进程一个 `QzInstance`，`qz_create` 第二次返回错误）

---

## 9. 与其他会话的边界

| 文件 | 归属 | 处置 |
|---|---|---|
| `src/11宿主/**` | 本线新建 | 独占 |
| 根 `CMakeLists.txt` | 共享 | 加一行 `add_subdirectory`，插在两条**已提交**的行之间 |
| `src/tests/CMakeLists.txt` | 共享 | 加用例文件行 |
| `src/09界面/**` | 界面线 | **只读**。`OverlayPainter` 另写一份，不动 `GlImageView` |
| `src/01视觉内核/**` | 架构线 | **只读**。本设计不需要改内核 |

提交纪律照 memory 里的 `shared-worktree-commit-discipline`：优先把改动挪出共享行；共享文件逐行复核 `git diff --staged`；**切片结项前在干净工作树里从 HEAD 完整构建并跑全量**。
