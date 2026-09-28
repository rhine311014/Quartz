# Quartz 宿主接口 SDK

> 让上位机把 Quartz 当**视觉引擎**用：加载方案、换型、触发、取结果、取图、在线改参，
> 而不必知道 Qt、HALCON 或任何 Quartz 内部类型。
>
> 交付件：`quartz_host.dll` + `quartz_host.h`（纯 C 头）+ `QuartzHost.cs`（C# 包装）
> + `quartz_host_probe.exe`（C++ 示例，源码即 `src/11宿主/probe/main.cpp`）。

---

## 0. 先看这三条硬约束

不满足其中任何一条，接口都不工作，而且**失败的样子不好看**——所以先说清楚。

| 约束 | 不满足会怎样 |
|---|---|
| 上位机必须是 **x64 进程** | .NET 里报 `BadImageFormatException`，C++ 里 `LoadLibrary` 失败；两个错都看不出病因是位数 |
| 目标机必须装 **HALCON 运行时与许可** | `qz_create` 返回空指针，`err` 里是 HALCON 的原文 |
| 本 DLL 与 Quartz 的**图形界面是两个独立实例** | 两者各自装配各自的方案，**不能共用同一台相机**（相机是独占资源）。同一进程里已有 Qt 应用实例时 `qz_create` 明确拒绝，返回空指针并在 `err` 里说明 |

最后一条再展开一句：**如果你的上位机自己就是 Qt 程序**，没法在同一进程内加载本 DLL
（一个进程只能有一个 Qt 应用实例）。这不是可以绕过去的限制，硬闯会崩在 Qt 深处、
栈完全没有指向性。那种情况请把 Quartz 放进独立进程，用你自己的进程间通道对接。

---

## 1. 三条贯穿全接口的约定

**① 返回值：负数一律是错误码，非负数是结果本身。**
只有成败之分的动作返回 `QZ_OK`（0）。

| 码 | 值 | 含义 | 该怎么办 |
|---|---|---|---|
| `QZ_OK` | 0 | 成功 | — |
| `QZ_ERR_ARG` | -1 | 参数非法（空指针、容量为负） | 改代码 |
| `QZ_ERR_STATE` | -2 | 状态不对（未 start 就 trigger） | 补上前置调用 |
| `QZ_ERR_QT_EXISTS` | -3 | 本进程已有 Qt 应用实例 | 改用独立进程形态，重试没用 |
| `QZ_ERR_NOT_FOUND` | -4 | run_id / 工位 / 节点 / 参数键不存在 | **名字写错了，重试没用**；错误文案里列了可用项 |
| `QZ_ERR_FAILED` | -5 | 操作失败，原因见 `err` | 看原因，多半换个值/换个文件能过 |
| `QZ_ERR_INTERNAL` | -6 | 内部异常 | 这是缺陷，请报给我们并附日志 |

**② 字符串一律 UTF-8。输出字符串类函数恒返回所需字节数（含结尾 0）。**
缓冲不够时**一个字节都不写**，仍返回该数；`cap = 0` 可以只探长度。标准用法：

```c
int need = qz_station_names(h, NULL, 0);      /* 先探长度 */
char* buf = malloc(need);
qz_station_names(h, buf, need);               /* 再按长度取 */
```

有意**不用负数表示缓冲不足**——那会与错误码撞车（需要 5 字节返回 -5，正好是缓冲错误码，
两种含义分不开）。

**③ 图像一律拷进你给的缓冲，接口绝不交出内部指针。**
帧池是定长的，交出去的指针漏放一次就会饿死采集侧；且日后包成服务进程时跨进程根本没法交指针。

---

## 2. 动词表

| 函数 | 干什么 | 备注 |
|---|---|---|
| `qz_version` | 版本串 | 不吃句柄，`qz_create` 之前就能问 |
| `qz_create` | 建实例（内部起一条自己的线程） | `root` 传 NULL 用 DLL 所在目录 |
| `qz_destroy` | 销毁 | **同步等**内部线程退出才返回 |
| `qz_open_recipe` | 开方案 / 换型 | 再调一次就是换型，不必重建实例 |
| `qz_recipe_path` | 当前方案路径 | 换型后确认「现在跑的是哪一份」 |
| `qz_station_names` | 工位名，**换行分隔** | 按 `'\n'` 切开填下拉框 |
| `qz_start` / `qz_stop` | 启动 / 停止 | stop 之后还能再 start |
| `qz_running` | 方案在不在跑（1/0） | 不是「DLL 活没活」 |
| `qz_trigger` | 软触发一个工位 | 只对 `trigger.mode = Software` 的工位有效 |
| `qz_poll_result` | 拉一条结果 | 1 = 取到、0 = 超时内没有、负数 = 错 |
| `qz_item` | 取第 i 条检查项 | `index` 从 0 到 `item_count - 1`；**别按（节点, 名字）去重**——将来一图多件逐个判时，同一节点会有多条同名检查项（2026-09-28 约定） |
| `qz_release_result` | **放掉一条结果** | 见下面一节，这条最要紧 |
| `qz_image_info` / `qz_image_copy` | 取图 | 两档，见 §4 |
| `qz_param_get` / `qz_param_set` | 在线改参 | 不停机改公差 |

### 为什么是拉模式，不是回调

有意不做回调。回调会发生在 Quartz 自己的线程上，在那里直接碰 WinForms/WPF 控件就崩，
而崩的栈完全没有指向性。拉模式下你在自己的线程里按自己的节奏取，界面更新是你自己的事。

---

## 3. `qz_release_result` 请尽快调

**每条 poll 出来的结果都钉着一块帧池块**（结果里带着那一帧的原始像素，取图靠的就是它）。
帧池是定长的，由方案装配时按相机数与工位数算好。

结果队列做了**两段定长、满了丢最旧**的保护：待取的一段与已取未放的一段**各限 4 条**，
所以最坏钉住 8 块。这是为了堵死一条绝不能有的耦合——
**视觉软件不该因为上位机不读结果而停产**。

代价是：你拉得慢，就会丢结果（丢的是最旧的那几条）。所以

```c
QzResult r;
if (qz_poll_result(h, &r, 100) == 1) {
    /* ... 用 r，取检查项，取图 ... */
    qz_release_result(h, r.run_id);   /* 用完立刻放 */
}
```

放掉之后再拿这个 `run_id` 去 `qz_item` / `qz_image_*`，会明确返回 `QZ_ERR_NOT_FOUND`，
不会崩、也不会给你已经还回去的内存。

---

## 4. 两种图，**色序不同**

这一节请务必看完，用错了整幅图会红蓝颠倒。

| 档 | 通道 | 色序 | 用途 |
|---|---|---|---|
| `QZ_IMAGE_RAW` | 与相机一致（1 或 3） | 3 通道时是**相机原序 RGB** | 要拿去**算**的 |
| `QZ_IMAGE_DISPLAY` | 恒 3 | **BGR** | 要拿去**显示**的 |

- `RAW` 要的是**保真**，所以保持相机/HALCON 的原始通道序。
- `DISPLAY` 是已经把叠加（ROI 框、找到的圆、量测线、文字）烧上去的那一张，
  唯一用途就是贴出来，所以直接给 **BGR**——正好对上 GDI+ 的 `Format24bppRgb`
  与 OpenCV 的 `CV_8UC3`（这两个在内存里都是 BGR），你一个字节都不用换。

> 工业相机多数是单色的，那种情况下 `RAW` 是单通道，不涉及色序。

**显示图是按需生成的**：第一次对某个 `run_id` 问 `DISPLAY` 档时才现烧，之后复用缓存。
不取就不烧，不会白费 CPU。

标准用法（两档一样）：

```c
QzImage info;
if (qz_image_info(h, run_id, QZ_IMAGE_DISPLAY, &info) == QZ_OK) {
    unsigned char* buf = malloc(info.bytes);
    if (qz_image_copy(h, run_id, QZ_IMAGE_DISPLAY, buf, info.bytes) == info.bytes) {
        /* buf 是 info.height 行，每行 info.stride 字节，紧凑排列无填充 */
    }
    free(buf);
}
```

---

## 5. 在线改参

```c
char err[512];
int rc = qz_param_set(h, "工位1", "卡尺", "max", "50.5", err, sizeof(err));
```

值一律以**字符串**传入，由 Quartz 内核按该参数的规格做类型转换与钳制
（超范围会被钳到边界，这是正常行为，不算失败）。下一轮运行生效，**不需要停机**。

三档返回值分得很清楚，因为处置完全不同：

- `QZ_OK` — 改成了；
- `QZ_ERR_NOT_FOUND` — 工位、节点或参数键**不存在**，是名字写错了，重试没用。
  错误文案里会把可用的工位/节点/参数**列出来**；
- `QZ_ERR_FAILED` — 名字都对但值不合法（比如枚举值不在表内），换个值再来。

`qz_param_get` 读回当前值——上位机的参数界面开机时用它填初值。

---

## 6. 部署清单

把下列文件放在**同一个目录**（下称 `<bin>`），并让上位机在第一次调用前把这个目录
加进 DLL 搜索路径（C# 见 `QuartzHost.SetNativeSearchPath`）。

```
<bin>/
  quartz_host.dll          ← 本接口
  quartz_abi.dll           ← Quartz 底座
  Qt6Core.dll  Qt6Gui.dll  ← Qt 运行时
  platforms/
    qoffscreen.dll         ← ★ 必须有，见下
  plugins/tools/*.dll      ← 检测算子
  plugins/cameras/*.dll    ← 相机品牌插件（用真机时）
  （HALCON 运行时按 MVTec 的方式安装，通常在系统 PATH 上）
```

**`quartz_host.dll`、`quartz_abi.dll` 与 `plugins/tools/*.dll` 必须是同一次构建的**：算子插件带 ABI 指纹，版本对不上的插件
在加载时被点名拒绝（日志里写「nAbiVersion 3 != 2」这类原因），工位上用到它的节点装不上。只换 `quartz_host.dll`、插件目录留旧的，
就会撞上这一条（2026-09-28 起 abi v3）。

`<root>/`（`qz_create` 的第一个参数，可以就是 `<bin>`）下还要有：

```
<root>/
  plugins/tools/   plugins/cameras/
  recipes/         ← 方案文件
  logs/            ← 自动建
```

### ★ `platforms/qoffscreen.dll` 千万别漏

本 DLL 不建窗口，但**烧叠加图上的文字要字体数据库，而字体数据库要平台插件**。
缺这个文件时，进程会在构造 Qt 应用实例处**静默挂死**——没有错误、没有日志、没有栈，
看上去就是 `qz_create` 永远不返回。我们在 30 秒后放弃并给出这句提示，
但排查成本仍然很高，所以：**部署脚本里把它列成必检项。**

（CMake 构建已经自动拷它；手工打包时最容易漏的就是这一个。）

---

## 7. 最小示例

### C++

完整可编译的版本就是 `src/11宿主/probe/main.cpp`（即 `quartz_host_probe.exe` 的源码，
它同时是自动化用例的被测对象，所以**不会过时**）。骨架：

```c
#include "quartz_host.h"

char err[1024] = {0};
QzInstance* h = qz_create("D:/Quartz/bin", err, sizeof(err));
if (!h) { printf("建实例失败：%s\n", err); return 1; }

if (qz_open_recipe(h, "D:/Quartz/recipes/default.json", err, sizeof(err)) != QZ_OK) { /* ... */ }
if (qz_start(h, err, sizeof(err)) != QZ_OK) { /* ... */ }

qz_trigger(h, "工位1", err, sizeof(err));
QzResult r;
if (qz_poll_result(h, &r, 5000) == 1) {
    printf("ok=%d 检查项 %d 条\n", r.ok, r.item_count);
    for (int i = 0; i < r.item_count; ++i) {
        QzItem it;
        if (qz_item(h, r.run_id, i, &it) == QZ_OK)
            printf("  %s.%s = %.4f ok=%d\n", it.node, it.name, it.value, it.ok);
    }
    qz_release_result(h, r.run_id);
}

qz_stop(h);
qz_destroy(h);
```

### C#

包装是**单个文件** `src/11宿主/csharp/QuartzHost.cs`，直接拷进你的工程即可，
不依赖我们发的程序集、也不引任何 NuGet 包。完整示例见 `src/11宿主/csharp/Sample/`。

```csharp
QuartzHost.SetNativeSearchPath(@"D:\Quartz\bin");   // 必须在第一次调用之前

using var host = new QuartzHost(@"D:\Quartz\bin");
host.OpenRecipe(@"D:\Quartz\recipes\default.json");
host.Start();

host.Trigger(host.StationNames()[0]);
var r = host.PollResult(5000);
if (r != null)
{
    try
    {
        Console.WriteLine($"ok={r.Ok} items={r.ItemCount}");
        for (int i = 0; i < r.ItemCount; ++i)
        {
            var it = host.Item(r.RunId, i);
            if (it != null) Console.WriteLine($"  {it.Node}.{it.Name} = {it.Value:F4} ok={it.Ok}");
        }
        // 显示图是 BGR888，正好是 GDI+ 的 Format24bppRgb
        if (host.GetDisplayImage(r.RunId, out int w, out int hgt, out int stride, out byte[] bgr))
        {
            var gc  = GCHandle.Alloc(bgr, GCHandleType.Pinned);
            var bmp = new Bitmap(w, hgt, stride, PixelFormat.Format24bppRgb, gc.AddrOfPinnedObject());
            pictureBox1.Image = bmp;     // gc 要留到 bmp 用完再 Free
        }
    }
    finally { host.ReleaseResult(r.RunId); }
}
```

工程必须是 **x64**（`<PlatformTarget>x64</PlatformTarget>`）。

---

## 8. 检查项里的「不限」

`QzItem.min` / `max` 用 **±1e9 作为「不限」的哨兵**（`Double` 参数没有「空」这个值）。
界面上应当显示成空或 `-`，不要显示成 `1000000000`：

```csharp
static bool Unlimited(double d) => d <= -1e9 || d >= 1e9;
```

`QuartzHost.cs` 里已经提供了 `QzItemInfo.Unlimited`。

---

## 9. 线程模型

- DLL 内部起**一条自己的线程**跑 Qt 事件循环与整套内核。你不需要知道它的存在。
- 所有 `qz_*` 都可以从**你的任意线程**调用，接口自己做编组；
  但**同一个实例不要并发调用**（比如一边 `qz_stop` 一边 `qz_trigger`）。
  常规用法是从一条线程驱动，那是最省心的。
- `qz_poll_result` 会按你给的超时**阻塞你的线程**，所以别在界面线程上用长超时。
- `qz_destroy` **同步等**内部线程退出才返回。在它返回之前别卸载 DLL——那必崩。
