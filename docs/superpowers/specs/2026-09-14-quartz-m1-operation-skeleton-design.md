# M1 操作骨架设计（学基恩士）

> 2026-09-14 ZJH（界面 / HMI 线）
> 对应总体计划 `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` §3 M1（7 切片）
> 缺口存档 `docs/竞品对比与缺口存档-2026-09-09.md`

## 0. 这一阶段到底在解什么

今天的 Quartz 有**三个平级的顶层窗口**：运行画面、流程编辑器、节点设置。它们各自 `show()`、
各自订阅同一份节流器信号、彼此用信号互刷。对开发者这很清爽；对操作员这是三张互不隶属的脸，
他随时可能：

- 不知道自己现在在哪一个窗口，也不知道另外两个是开着还是关着；
- 在运行画面找不到改参数的地方（对，是故意的），却也没人告诉他该去哪找；
- 关掉了"主"窗口，程序却没退（`WA_QuitOnClose` 那一摊）。

基恩士那类产品的做法是**一个窗口、两个态**：生产时是「运行」，调机时是「设置」，
顶栏一个开关来回切，左侧固定一条"你在第几步"的导航。用户永远知道自己在哪、下一步该点哪。
M1 就是把这套骨架搬过来——**它不是七个独立功能，是后面每个新算子都要长在上面的地基**。

## 1. 决策（D1–D4：用户未回复，按总体计划 §8 的建议裁定）

| # | 裁定 | 理由与代价 |
|---|---|---|
| D1 | **收敛为一主窗口**，Run / Setup 两态；节点设置保留为第二窗口 | 「永远知道在哪」的前提。节点设置留作独立窗口是有理由的：它要同时显示一张**静态工作图**和主窗口的实时画面，塞进同一窗口就得二选一。代价：主窗口构造复杂度上升，`main.cpp` 的接线要重排 |
| D2 | 向导视图（列表）与工程师视图（画布）**并存、同模型** | 两者都读写同一个 `FlowCanvasModel`，不复制状态。代价：两套视图要各自同步选中态 |
| D3 | 改参 300 ms 去抖后自动运行到此，**缺省开**，设置页可关 | 训练类按钮（形状匹配）仍手动——一次训练几十秒，自动触发会让界面看起来卡死 |
| D4 | 采用 `recipeNo`，缺省按文件名序 | PLC 换型号要与方案一一对应 |

### D1a（本设计新增的裁定，与总体计划的措辞有出入，特此标明）

总体计划 M1-T2 写的是「切换期间 `AppMode` 进 `Switching` **子态**」。本设计**不这么做**，
改为 `Mode{Run, Setup}` 两值 + 一个正交的 `busy` 标志。

理由：换型是一件**正交**的事——你可能在 Run 态换型（产线换型号），也可能在 Setup 态换型
（调机时试另一个方案），换完要回到**原来那个态**。若把 Switching 做成第三个枚举值，
① 每一个 `switch (mode())` 的消费者都得多写一支；② 还是得在别处记住"换型前是哪个态"，
那个状态并没有因为进了枚举而消失，只是被藏到了别处。两值 + 一个布尔，消费者要么关心态、
要么关心忙，互不牵连。

代价：`AppMode` 多一个信号（`busyChanged`）。这比让每个消费者多一支 `case` 便宜。

## 2. 分层与新增文件

沿用全项目既有的三层做法（纯逻辑 → 数据/QObject → 部件），M1 的新增件按层落位：

```
纯逻辑（可无界面单测，不碰 QWidget / HALCON）
  src/09界面/应用态/AppMode.h/.cpp          # Run/Setup + busy，QObject 但无部件
  src/01视觉内核/RecipeManager.h/.cpp        # 方案库扫描/编号/切换，不含 Qt Widgets
  src/09界面/工具目录/ToolPurpose.h          # 目的枚举 + purpose→算子 映射（纯表）
  src/09界面/节点设置/ToleranceMath.h/.cpp   # ±公差 → 上下限（M1-T5 的纯函数）

部件
  src/09界面/设置导航/SetupNavigator.h/.cpp  # 五步 chip 条
  src/09界面/设置导航/SetupPanels.h/.cpp     # 五步各自的右侧面板容器
  src/09界面/工具目录/ToolPicker.h/.cpp      # 按目的选工具对话框
  src/09界面/方案/RecipeDialog.h/.cpp        # 新建/打开/另存/最近
  src/09界面/节点设置/SetupTabs.h/.cpp       # 区域|设定|判定|输出
  src/09界面/编辑器/FlowListView.h/.cpp      # 向导视图
  src/09界面/编辑器/FlowCommands.h/.cpp      # QUndoCommand 集合
```

**`AppMode` 为什么放 `09界面/` 而不是 `07适配层/`**：它是纯界面概念（"界面现在摆成哪一套"），
内核与算子对它一无所知也不该知道。放适配层会诱使将来有人从内核去读它。

## 3. M1-T1 两态与导航（本切片先落）

### 3.1 `AppMode`

```cpp
class AppMode : public QObject {
    Q_OBJECT
public:
    enum class Mode { Run, Setup };
    static AppMode& instance();
    Mode mode() const;
    void setMode(Mode);              // 变了才发 modeChanged
    bool busy() const;               // 换型/应用拓扑等"别动"的时段
    void setBusy(bool, const QString& strWhat = QString());
    static Mode loadStartupMode();   // 见 §3.2
signals:
    void modeChanged(Mode);
    void busyChanged(bool bBusy, const QString& strWhat);
};
```

持久化键 `app/mode`，走 `AppSettings` 的**四参 `QSettings`**（M0 刚把 `Theme` 的两参构造
修成四参，新代码不许再引入两参的——两参在 Qt 6 写死 NativeFormat，测试隔离不了）。

### 3.2 启动态：持久化，但 `autoStart` 开着时强制 Run

记住上次的态是对的（调机的人第二天接着调）。但 `AppSettings::autoStart()` 缺省为真，
它存在的**全部理由**是"无人值守产线断电重启能自恢复"。若昨晚有人停在 Setup 态就下班了，
今早断电恢复后机器带着一整排工程师面板起来、判定区还是小的——恰好砸在 autoStart 要守的
那个场景上。

**裁定**：`loadStartupMode()` 在 `autoStart()` 为真时**恒返回 Run**，忽略存的值（存的值不擦，
用户手动关掉 autoStart 后仍然回到他上次的态）。

### 3.3 主窗口两态的差别（只列真正变的）

| | Run | Setup |
|---|---|---|
| 左侧 | `RailBar`（工位/节点链，只读） | `SetupNavigator` 五步 |
| 中央 | `StationGrid`（同一个实例，不重建） | 同左 |
| 右侧 | 判定块**放大** + {判定 / 统计 / SPC} | 判定块常规 + `SetupPanels`（含参数、工程师视图） |
| 顶栏 | 模式开关、方案下拉、启停、主题、设置 | 同左 + 编辑类入口 |
| 底栏 | 计数 chip + **良率 %** | 计数 chip |
| 改参入口 | **一个都没有** | 全部 |

「Run 态一个改参入口都没有」是**硬约束**，不是默认值：这是产线上防误触的那道闸。
实现上不靠"把按钮 setEnabled(false)"（还看得见、还能被程序化点到），而是
`setVisible(false)` + 入口函数自身再判一次 `AppMode::mode()`——两道，因为按钮不是唯一的入口
（快捷键、右键菜单、以及将来某人新加的第三条路）。这一条要有专门的用例。

### 3.4 中央图像区不重建

切态时 `StationGrid` **同一个实例原地留着**，只换它两侧的东西。理由：格子里存着每个工位
当前那张图与冻结态，重建一次全没了，切回来是一片黑——而操作员切态的动机往往正是
"我看到画面上有问题，去设置里看看"，把他要看的那张图切没了是最糟的反馈。

代价：两态的布局不能各自 `new` 一套容器，得共用一个中央件、两侧用 `QStackedWidget` 换。

### 3.5 与既有三窗口的过渡

`FlowEditController` 的**画布**并进 Setup 第 ③ 步作为「工程师视图」，但 `FlowEditController` 这个类
本切片**不删**：它今天还持有本地试跑、应用拓扑、脏标记等一整套逻辑，一次搬完风险过大。
本切片只做到"主窗口 Setup 态能显示同一个 `FlowCanvasModel` 的画布"，`FlowEditController`
降级为仍可独立打开的旧入口，M1-T7 完成后再摘。

这是有意的**两步走**，不是遗漏。一次性删窗口会让本切片无法单独验证。

## 4. 测试策略

| 层 | 怎么测 |
|---|---|
| `AppMode` | 纯 QObject，测试进程只有 `QCoreApplication` 也能构造。覆盖：持久化往返、`autoStart` 压制、变了才发信号、busy 正交于 mode |
| `RecipeManager` | 不含 Widgets，临时目录放两个方案 JSON，覆盖编号缺省、切换失败回滚 |
| `ToleranceMath` | 纯函数，±绝对/±百分比 → 上下限 |
| 两态布局 | 需要 `QGuiApplication`，走一次性驱动程序 + 截图（同 H1/H2 的既有做法），不进单测进程 |
| 「Run 态无改参入口」 | 两道闸各测一道：可见性由驱动程序截图看，入口函数的 `AppMode` 判断由单测覆盖（把函数抽成可测形状） |

## 5. 本设计**没有**解决、留给后续切片的

- `WA_QuitOnClose` 那一摊：三窗口收敛成两窗口能缓解，真正根治要等 `FlowEditController` 摘掉（M1-T7 后）。
- 良率 % 的统计口径（滑动窗口还是自开机累计）：M1-T1 先按"自开机累计"，M3 数据闭环时按数据库口径重定。
- Setup 五步各自的面板内容：本切片只落导航与容器，内容是 T3–T6。
