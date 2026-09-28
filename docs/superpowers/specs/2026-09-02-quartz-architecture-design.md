# Quartz 架构设计

> 日期：2026-09-02
> 状态：S0-a、S0-b1 已按本文实施；2026-09-02 S0-b1 终审后回写 §3、§4.4、§4.5、§9、§10（进程唯一件经 abi 导出、每线程 terminate 处理器、停机顺序与单例泄漏、Terminated 出口）
> 作者：ZJH（与 Claude 协作）
> 蓝本：公众号「先瞳编码」《工业视觉45课时高阶教程》的三阶段分层与第一阶段 10 个基础件

---

## 0. 一句话

Quartz 是一款从零设计的工业机器视觉检测软件：HALCON 为核、OpenCV 辅助，按「工程底座 → 视觉内核与经典算法 → AI 推理」三层搭建，内核是 DAG，界面是工位工具链列表加属性表，支持主从多机，检测优先，对位后期扩展。

---

## 1. 背景与目标

### 1.1 为什么重来

已有软件的功能很厚，但四处结构性的债与博主课程里讲的四个基础件正好一一对应：

| 债 | 对应课时 |
|---|---|
| 流程跑在 GUI 线程上 | 课时 5 四线程分离 |
| 相机只有深度 1 的最新帧槽，没有有界缓冲与帧龄 | 课时 4、6 环形队列与生产者消费者 |
| 算子没有静态参数声明，现场可调参数撞 vtable 墙 | 课时 9 参数热更新 |
| 插件 ABI 每加一个虚函数升一次号 | 课时 10 极简骨架 |

这些债在旧代码里修等于重写内核。用户决定重新设计，**不参考现有软件搬运代码**。现有软件里由用户本人拍板过的现场规则（判据唯一、开工程即进运行画面、不做脚本等）只作为需求输入，不引用任何实现。

### 1.2 目标

1. 第一切片交付一条能跑的测量流程：模拟相机 → 形状匹配 → 卡尺 → 找圆 → 判定，运行画面能看、属性表能改、改了立即生效。
2. 内核可无头运行，界面是第二个交付物。
3. 底座件（帧池、队列、线程宿主、日志、容错、热更新）一次做对，后续切片只加工具与设备。
4. 主从多机从架构第一天就是一等公民，单机是主从的特例。
5. 对位、画布、ONNX、3D 只留接口，不在 v1 实现。
6. 相机与检测工具都是运行时加载的动态库：改一个算子只编译它自己的 DLL，主程序与其它算子不重编，重启即生效。

### 1.3 已定决策

| 编号 | 决策 | 日期 |
|---|---|---|
| D1 | 检测优先，对位后期扩展 | 2026-09-02 |
| D2 | HALCON 为核，OpenCV 辅助 | 2026-09-02 |
| D3 | 内核 DAG，v1 界面用工位工具链列表加属性表，画布后期作为高级视图 | 2026-09-02 |
| D4 | HALCON DL 为默认推理引擎，接口预留 ONNX Runtime | 2026-09-02 |
| D5 | 首个切片是尺寸测量与定位：形状匹配、卡尺、找圆 | 2026-09-02 |
| D6 | 按博主三阶段架构设计，增加主从架构 | 2026-09-02 |
| D7 | 不参考现有软件搬运代码；目录秩序沿用编号中文目录 | 2026-09-02 |
| D8 | 项目名 Quartz，路径 E:\DevelopmentTools\Quartz | 2026-09-02 |
| D9 | 相机与检测工具都做成动态库，每个算子一个 DLL，运行时加载 | 2026-09-02 |

---

## 2. 设计原则

1. **运行时不依赖界面**。`quartz_ui` 整包不加载也能跑完整方案。
2. **采集绝不被处理拖住**。每工位一条有界帧队列，满了丢最旧，帧有年龄上限，推入、取出、丢弃、过期、峰值、帧龄六个数在界面可见。
3. **判据只有一份**。判定由判定算子发布，清单、看板、统计、主机汇总只搬运，绝不再判一次。
4. **参数只有一处可改，算子静态声明参数**。界面按 `ParamSpec` 渲染，没有手写的算子对话框。
5. **不做脚本**。方案是可读 JSON；模板、标定、模型走独立文件；数据库只装生产数据。
6. **现场优先**。开工程即进运行画面；换型只在运行画面；工程师改参数时才登录。
7. **异常不穿线程**。算子返回状态码；`HException` 在算子内转成状态；worker 顶层兜底并记录。
8. **先交付能用的切片**。底座件只做当前切片需要的部分，不提前造闸门。
9. **对位是后期扩展**。预留坐标系表、工位标定文件、运控输出契约，不实现。
10. **单机是主从的特例**。单机路径里没有一行网络代码。

---

## 3. 分层与依赖

```
主机 Master                                    从机 Slave，0 到 N 台
┌────────────────────────────────┐            ┌───────────────────────────┐
│ ui  运行画面 工位页 设备 标定 系统│            │ ui  本地诊断页，可不加载    │
│ adapter  信号桥 记录持帧→HWindow │            │ adapter                    │
│ vision                          │            │ vision                     │
│   Solution 全量方案，唯一真值     │◄─ 主从链路 ─►│   本机工位 Flow 缓存        │
│   LocalExecutor ×N 本机工位      │  TCP 定长帧 │   LocalExecutor ×N         │
│   RemoteExecutor ×M 代理从机     │──────────►│   SlaveAgent 收方案发结果   │
│   PLC CommChannel 全线唯一出口   │            │   本机相机采集              │
│   HalconEngine  IInferenceEngine│            │   HalconEngine  推理引擎    │
│ foundation                      │            │ foundation                 │
└────────────────────────────────┘            └───────────────────────────┘
```

依赖只许向下：`ui → adapter → vision → foundation`。

| 包 | 库 | 允许依赖 | 禁止 |
|---|---|---|---|
| foundation 值语义件 | `quartz_foundation` 静态库：队列、池、Clock、Paths | C++20 标准库、QtCore | HALCON、OpenCV、QtGui、QtWidgets |
| foundation 进程唯一件 | `Logger`、`Watchdog`、`CrashGuard` 三个单例：代码在 foundation，**实例访问器由 `quartz_abi.dll` 导出** | 同上 | 插件直接链接静态库里的单例（每个 DLL 会各来一份） |
| abi | `quartz_abi.dll` 共享库 | foundation、QtCore、HALCON | QtGui、QtWidgets、vision 的任何内部件 |
| vision | `quartz_vision` 静态库 | abi、foundation、QtCore、QtNetwork、HALCON、OpenCV | QtGui、QtWidgets |
| tool 插件 | `quartz_tool_<名字>.dll` 每算子一个 | abi、foundation（仅值语义件）、QtCore、HALCON、OpenCV | vision 内部件、QtWidgets、foundation 的单例（经 abi 取） |
| camera 插件 | `quartz_cam_<品牌>.dll` 每品牌一个 | 厂商 SDK、C 运行时 | Qt、HALCON（C-ABI，不认识主程序类型） |
| adapter + ui | `quartz_ui` 静态库 | vision、abi、QtGui、QtWidgets | 直接调 HALCON 绘图算子 |
| app | `quartz.exe` | 全部 | — |

**为什么要有 `quartz_abi.dll`**：算子 DLL 与主程序之间来回传的是 `ITool`、`ResultTable`、`Frame`、`ParamSpec` 这些 C++ 对象。凡是跨 DLL 边界的类型，其代码必须只存在一份，否则两边各带一份 `ResultTable` 的实现，静态成员与内存分配器就会分裂。所以把「契约」单独做成共享库，主程序、全部算子 DLL、测试都链接同一个 `quartz_abi.dll`。`quartz_vision` 只装主程序自己用的东西（引擎、流程、工位、方案、设备宿主、主从），算子看不见它。

**进程唯一件也走 abi**（2026-09-02 S0-b1 终审回写）：`Logger`、`Watchdog`、`CrashGuard` 是进程唯一的单例，而 `quartz_foundation` 是静态库。插件 DLL 若直接链接它，每个 DLL 里都会构造出自己的一份 Logger（第二条写线程、第二个滚动文件 sink 互相给同一个 `quartz.log` 改名）、自己的一份 Watchdog（插件登记的 worker 界面永远看不见）。规则：这三个类的 `instance()` 访问器与 `CrashGuard::installForCurrentThread()` 由 `quartz_abi.dll` 用 `QUARTZ_ABI_API` 导出，foundation 里的单例定义只被 abi 链接一次；主程序与全部插件都经 abi 的导出符号取到同一实例；`QZ_LOG*` 宏展开到 abi 导出的访问器。S0-b2 落地，插件模板与指纹校验按此写。

算子不再靠静态注册对象自注册，而是由 DLL 导出注册函数（见 §5.7），所以除 abi 外各库都用普通静态库即可。

---

## 4. 工程底座 foundation（对应课时 1 到 10）

| 课时 | 博主的件 | Quartz 里的件 | 用在哪 |
|---|---|---|---|
| 1 | MatPtr | `FramePtr = std::shared_ptr<const Frame>` | 所有跨线程传图 |
| 2 | 固定块内存池 | `ByteBlockPool` | 相机 SDK 回调拷像素 |
| 3 | 对象池 | `ObjectPool<T>` | 推理会话、预处理临时对象 |
| 4 | 无锁环形队列 | `SpscRingQueue<T>` | SDK 回调线程到采集线程 |
| 5 | 四线程分离 | `WorkerHost` | 采集、工位、推理、UI |
| 6 | 生产者消费者 | `BoundedQueue<T>` | 工位帧队列 |
| 7 | shared_ptr 加 move | `FramePtr` 只搬指针 | 队列与信号 |
| 8 | 日志与容错 | `Logger` `CrashGuard` `Watchdog` | 全局 |
| 9 | 参数热更新 | `ParamSpec` `ParamSet` `Solution::setParam` | 属性表到算子 |
| 10 | 极简骨架 | `quartz_foundation` + `quartz_abi.dll` + `quartz_vision` | 无头可跑，算子以 DLL 挂上来 |

### 4.1 BoundedQueue\<T\>

```cpp
enum class DropPolicy { DropOldest, DropNewest, Block };

struct QueueStats {
    quint64 nPushed = 0;    // 累计推入
    quint64 nPopped = 0;    // 累计取出
    quint64 nDropped = 0;   // 满队列按策略丢弃
    quint64 nExpired = 0;   // 超过帧龄上限被清除
    int     nPeak = 0;      // 历史最大深度
    qint64  nLastAgeUs = 0; // 最近一次取出时该项的年龄
};

template <typename T>
class BoundedQueue {
public:
    using AgeFn = std::function<qint64(const T&)>;   // 返回该项的年龄，微秒
    BoundedQueue(int nCapacity, DropPolicy policy, qint64 nMaxAgeUs, AgeFn ageOf);
    bool push(T item);                 // 先清过期项，再按策略处理满队列，最后唤醒消费者
    bool pop(T& out, int nTimeoutMs);  // 空则阻塞，超时或 stop 返回 false
    void stop();                       // 关闭：唤醒所有等待者，此后 push 一律返回 false，pop 取完剩余项后返回 false
    void restart();
    int  size() const;
    QueueStats stats() const;
};
```

实现：`QMutex` 加 `QWaitCondition`。`emit`/回调一律在锁外。`DropPolicy::Block` 只用于离线批处理，产线默认 `DropOldest`。

### 4.2 SpscRingQueue\<T\>

单生产者单消费者无锁队列。容量向上取整为 2 的幂，`index & mask` 代替取模；读写索引各自 `alignas(64)` 独占缓存行；`push` 用 `memory_order_release` 发布，`pop` 用 `acquire` 读取；满则返回 `false` 并计数，绝不阻塞生产者。只在 SDK 回调线程到采集线程这一跳使用，因为该跳要求回调在微秒级返回。

### 4.3 ObjectPool\<T\> 与 ByteBlockPool

`ObjectPool<T>`：工厂函数、`acquire()`、`release(T*)`、`preheat(n)`、后进先出栈（缓存友好）、`reset` 钩子在归还时调用、`QMutex` 保护、原子计数统计峰值。不自动扩容，池空返回空指针，由调用方决定丢弃。

`ByteBlockPool`：`init(nBlockBytes, nBlocks)`、`acquire()` 返回 `Block*`、`release(Block*)`。像素从 SDK 回调拷入块，`HImage` 用 `GenImage1Extern` 引用块内存，清理回调把块归池。块数估算：`每相机 (采集队列容量 + 工位队列容量 + 2)`，配置期校验。

### 4.4 WorkerHost

Worker 对象加 `moveToThread` 的固定套路封装为一个类：`start()` 起线程并在线程内调 `onStarted()`；`stop()` 走标志位、排队投递 `onStopping()` 与 `quit()`、`wait(3000)`、超时 `terminate()` 并记 Fatal 日志。跨线程调用一律 `QMetaObject::invokeMethod` 队列投递；worker 内创建的 `QTimer` 必须在 `onStarted()` 里创建。每个 worker 循环内调用 `Watchdog::beat(strName)`。

2026-09-02 S0-b1 终审回写：工作线程入口自动装每线程 terminate 处理器（`CrashGuard::installForCurrentThread()`，见 §4.5），线程 `run()` 顶层捕获逃逸异常：记 Fatal、flush，再 rethrow 让崩溃守卫写 dump（异常不穿线程，但也不吞）。`stop()` 返回 `Terminated` 之后进程视为已死：被终止线程持有的锁与资源不会释放，worker 对象故意弃置不释放；应用层必须写遗言、通知外部守护并退出进程，不得若无其事继续跑。宿主一次性：`stop()` 之后 `start()` 返回 false；`invoke()`/`worker()` 任意线程可调，`stop()` 开始后分别返回 false / nullptr，worker 不得自行退出线程。

### 4.5 Logger、CrashGuard、Watchdog

- `Logger`：级别 Trace/Debug/Info/Warn/Error/Fatal；每条带模块名与线程名；三个 sink：滚动文件（10 MB × 20）、界面环形缓冲（2000 行）、审计文件（只记「谁在何时把什么从 A 改成 B」）。日志写入走独立线程的队列，调用方不阻塞。
- `CrashGuard`：`SetUnhandledExceptionFilter`（进程级）加 `std::set_terminate`。**MSVC 上 `set_terminate` 是每线程的**：只在调用它的线程生效，别的线程里逃逸的异常走 `__fastfail`（0xC0000409），连 UEF 都不触发，既无 dump 也无遗言。所以 `install()` 只管主线程，每条线程必须调 `installForCurrentThread()`：foundation 自己起的线程（日志写线程、看门狗巡检线程、WorkerHost 工作线程）在入口自动装，应用另起的线程自己装。钩子清单 S1 再补 `_set_purecall_handler` 与 `_set_invalid_parameter_handler`；Windows 8 起堆损坏直接 `__fastfail`，任何用户态钩子拦不住，只能靠外部守护进程加 WER LocalDumps 兜底。崩溃时写 minidump、最后 200 行日志、当前方案名与版本、各线程最近一次心跳时间到 `logs/crash/`，遗言原因附上 `std::current_exception()` 的 `what()`；崩溃线程读日志环形缓冲与看门狗快照只用限时 `tryLock`（200 ms），拿不到写占位，绝不在崩溃线程上等锁。不做进程内自动重启，交给外部守护。
- `Watchdog`：每个 worker 登记期望周期；监视线程每 500 毫秒巡检，超过 3 倍周期记 Warn，超过 10 倍升报警并通知界面。

---

## 5. 视觉内核 vision

### 5.1 Frame

```cpp
enum class TriggerSource { Continuous, Hardware, Software, Comm };

struct Frame {
    quint64 nFrameId = 0;          // 相机内递增
    qint64  nTsUs = 0;             // 采集时刻，单调时钟微秒
    quint64 nPartNo = 0;           // 件号，0 表示未知
    QString strCamera;             // 相机名
    TriggerSource source = TriggerSource::Continuous;
    HalconCpp::HImage hoImage;     // 引用池块或 HALCON 自有内存
};
using FramePtr = std::shared_ptr<const Frame>;
```

不可变。跨线程只传 `FramePtr`；实时显示由界面线程把 `HImage` 交给 HALCON `HWindow`，不转 `QImage`，帧由运行记录持有（S1 用户决策，2026-09-03）；存图/缩略图若需转换，只在适配层且显式拷贝一次。

### 5.2 ITool 与 ParamSpec

```cpp
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout };

class ITool {
public:
    virtual ~ITool() = default;
    virtual QString typeName() const = 0;      // 稳定的类型名，进方案文件
    virtual QString displayName() const = 0;   // 界面显示
    virtual QString category() const = 0;      // 采集 / 定位 / 测量 / 判定 / 通信 / 输出
    virtual const QVector<ParamSpec>& paramSpecs() const = 0;  // 静态声明，不跑也能问
    virtual QVector<FieldDesc> outputFields() const = 0;       // 自描述输出
    virtual bool applyParams(const ParamSet& params, QString* pErr) = 0;  // 校验后的值集
    virtual ToolStatus run(ToolContext& ctx) = 0;              // 绝不抛异常
    virtual void save(QJsonObject& o) const = 0;
    virtual void load(const QJsonObject& o) = 0;
    // 新虚函数只准追加在末尾
};
```

约定：每个算子类有 `static QString staticTypeName()`；算子住在自己的 DLL 里，由 DLL 导出的 `quartzRegisterTools` 向主程序登记工厂（见 §5.7）；`load(save())` 恒等；`run()` 内所有 HALCON 调用包在 `try/catch (HalconCpp::HException&)` 里转成 `Failed` 并写 `ctx.strError`。

```cpp
enum class ParamTier { Field, Judge, Expert, Display };   // 现场 / 判定 / 专家 / 显示
enum class ParamType { Bool, Int, Double, Text, Enum, Button, Roi };

struct ParamSpec {
    QString      strKey;        // 唯一键，进方案文件
    QString      strLabel;      // 显示名
    ParamTier    tier = ParamTier::Field;
    QString      strGroup;      // 分组
    ParamType    type = ParamType::Double;
    QVariant     varDefault, varMin, varMax;
    int          nDecimals = 2;
    QStringList  lstEnumText;   // 枚举显示
    QVariantList lstEnumValue;  // 枚举值
    QString      strSuffix;     // 单位
    QString      strTip;
    QString      strDependKey;  // 显示条件：依赖的键
    QVariantList lstShowWhen;   // 依赖键取这些值时才显示
    bool         bOddOnly = false;   // 奇数约束，偶数自动加一
};
```

层级与分组是必填，写不出没有分层的界面。属性表打开默认只展开 Field 层。`Roi` 类型由界面层的在图编辑器处理，值以 JSON 存。

### 5.3 FieldDesc 与 ResultTable

```cpp
struct FieldDesc {
    QString strName;      // 字段名
    QString strDisplay;   // 显示名
    int     nType;        // QMetaType::Type
    QString strUnit;
    bool    bMultiRow = false;  // 一次可输出 N 行（= nType 是 QVariantList）
    int     nElemType = 0;      // 20260928 ⑤a（abi v3）：列表字段的元素类型；标量恒 0
    QString strAxis;            // 20260928 ⑤a（abi v3）：平行列表的轴名；空 = 独立列表
};
```

`ResultTable`：键固定为 `节点名.字段名`；标量表的值一律 `QVariantList`（单值即 N=1）；坐标系表存 `HHomMat2D`；图像表存 `HImage`；点云表只留槽位。每次运行新建一张表，由工位线程独占写，运行结束后整表冻结进 `RunRecord`，因此表本身不加锁。

**多值约定（2026-09-28 ⑤a，一图多件铺路；设计稿 docs/superpowers/specs/2026-09-28-quartz-multi-value-design.md 修订 v2）**：

1. **列表字段自描述**：值是列表的字段 `nType = QVariantList`、`bMultiRow = true`，并声明元素类型 `nElemType`
   （Double / QString / QVariantMap（检查项、叠加）/ QVariantList（位姿六元组））。标量字段 `nElemType = 0`、`strAxis` 空。
2. **平行列表**：同一节点里 `strAxis` 相同的列表**同序，要么等长、要么为空**（空 = 这一轮没产出），同一下标是同一个目标。
   轴按字段给：三个匹配的逐实例列表 `instance`；一维码 / 二维码 `code`；卡尺阵列 `caliper`；划痕 `scratch`；卡尺边对 `pair`；PLC 读 `reading`。
   载荷数组（剖面、边候选、直方图、单应矩阵、最差码的分项）无轴。
3. **标量字段 = 排序后第 1 个**：三个匹配按 sortBy 排序后的第 1 个（取代形状匹配 spec §5.5「实例 1」的写法，口径不变）；
   一维码 / 二维码按解码顺序的第 1 个。`count` / `found` 是全部的汇总。
   （2026-09-28 ⑤b P5b 固定穴位：示教了穴位的匹配，标量与 `base` 取**第一个有料的穴 k0**；一个都没有按「没找到」处理。
   `count` = 找到的全部 = `filled`（有料穴数）+ `outside`（穴位外）。）
4. **节点 `ok` 与保留字段（ok / branch / skipped / sourceText）永远是单值**。
5. **列表不接单值输入**：判定规则（单值取法）、PLC 写、发送模板、像素转物理的取值字段、位置修正的角度字段接到列表——
   编辑期是错误，运行期出声失败，绝不取第一个。判定可以选「多值取法」（每个都在限内 / 取最小 / 取最大）；条件节点有「第几个值」。
6. **变长对齐**：实例列表长度 = 这一帧找到的个数，缺件时下标整体平移，不占位。
   **固定穴位**（2026-09-28 ⑤b P5b，设计稿 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R9）：
   示教了穴位（`cavities` 非空）的匹配，instance 轴列表**按穴对齐**，长度 = 穴位数，空穴写无效 QVariant；另出 `cavityFilled`
   （instance 轴 Bool，只在穴位模式写，变长模式为空）、`filled`、`outside`。归位：找到的个按分数从高到低各认最近的穴，
   容差内且空才归，被占记重复、超差都算穴位外。逐个检测区内节点写回的占位：数值 NaN、其余无效 QVariant、`oks` 该位无效（空穴不补项、不标号）。
7. 检查项目前每节点少量汇总；将来逐实例展开后同一节点会有多条同名检查项，宿主接口不要按（节点, 名字）去重（SDK.md）。
8. **逐实例位姿 `bases`**（⑤a P5）：三个匹配各发一个 `bases`（instance 轴，元素是位姿六元组 = `HHomMat2D::ConvertToTuple()` 的 6 个数，
   互转用 `abi::homToTuple` / `homFromTuple`），与 `base` 同一口径——`bases[0]` 与 `base` 相同（固定穴位：`base` 与 `bases[k0]` 相同），
   `bases[i]` 把参考图坐标映到第 i 个实例。形变匹配局部档是纯平移；透视 / 描述符档是每个实例各自的四角仿射逼近，逼近失败写六个 NaN（与 `rows[i]` 为 NaN 同位）。
   消费方（2026-09-28 ⑤b P2 起）：逐个检测的引擎给区内节点的第 i 个换成 `bases[i]` 的位姿；结果页、输出页不列。

### 5.4 Flow 与 FlowEngine

`Flow` 是 DAG：`Node{strName, strType, params, pos 可选}`、`Edge{strFrom, strTo}`。连线只定执行顺序，数据一律走结果表。`validate()` 检查无环、名字唯一、类型已注册。v1 界面把拓扑序渲染成工具链列表，画布后期读同一模型。

`FlowEngine` 全静态无成员，可重入：

```cpp
struct NodeReport { QString strName; ToolStatus status; qint64 nUs; QString strErr; };
struct RunReport  { bool bOk; qint64 nTotalUs; QVector<NodeReport> nodes; };

struct RunContext {            // 一次运行共享的东西，由 StationRunner 准备
    FramePtr frame;
    ResultTable* pTable = nullptr;
    std::atomic_bool* pStop = nullptr;
    CommPool* pComm = nullptr;
    const CalibTable* pCalib = nullptr;
    IInferenceEngine* pInfer = nullptr;
};

class FlowEngine {
public:
    static RunReport run(Flow& flow, RunContext& rc);      // v1 串行，逐节点计时
    static bool validate(const Flow& flow, QString* pErr);
    static QStringList topoOrder(const Flow& flow, QString* pErr);
};
```

引擎按拓扑序为每个节点构造 `ToolContext`：`RunContext` 的全部内容，加节点名、由上游解算出的基准坐标系 `HHomMat2D`、错误文本。算子里不许出现「有没有基准坐标系」的分支，没有就是单位阵。

### 5.5 Station 与 StationRunner

`Station`：名字、`executor`（`local` 或 `slave:<名字>`）、相机列表、触发模式、Flow、标定引用、通信绑定。

`StationRunner`（继承 `WorkerHost`）：拥有一条线程和一条 `BoundedQueue<FramePtr>`；循环为「等触发 → 取帧 → 跑 FlowEngine → 打包 RunRecord → 发布」。四种触发共用一条通路：

| 触发 | 帧从哪来 | 谁发起 |
|---|---|---|
| Continuous | 队列有帧就跑 | 相机 |
| Hardware | 帧到达即触发 | 相机 Line0 |
| Software | 发软触发后带超时等帧 | 界面按钮或主机消息 |
| Comm | PLC 寄存器边沿轮询后发软触发 | `CommTrigger` |

`RunRecord`：工位、件号、帧号、时间戳、总判定、检查项列表（名、实测、下限、上限、三值判定）、叠加图元、每节点耗时、队列统计快照、缩略图（可选）。发布走 `std::function<void(const RunRecord&)>`，适配层转成 Qt 信号；从机则由 `SlaveAgent` 编码上送。

### 5.6 Solution 与热更新

Solution JSON 草案：

```json
{
  "version": 1,
  "name": "示例线",
  "stations": [
    {
      "name": "工位1",
      "executor": "local",
      "cameras": ["Cam1"],
      "trigger": { "mode": "Hardware", "timeoutMs": 500 },
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 },
      "calibration": "calib/工位1.json",
      "flow": {
        "nodes": [
          { "name": "图像源", "type": "ImageSource", "params": {} },
          { "name": "形状匹配", "type": "ShapeMatch", "params": { "minScore": 0.7 } },
          { "name": "卡尺", "type": "Caliper", "params": { "threshold": 30 } },
          { "name": "找圆", "type": "FindCircle", "params": {} },
          { "name": "判定", "type": "Judge", "params": { "rules": [] } }
        ],
        "edges": [
          { "from": "图像源", "to": "形状匹配" },
          { "from": "形状匹配", "to": "卡尺" },
          { "from": "卡尺", "to": "找圆" },
          { "from": "找圆", "to": "判定" }
        ]
      }
    }
  ],
  "comm": { "channels": [] },
  "assets": { "models": [], "templates": [] }
}
```

规则：未知键原样保留（前向兼容）；模板 `.shm`、标定、模型只存相对路径；`load(save())` 恒等有单测钉住。示例里的 `capacity` 与 `maxAgeMs` 只是示意，默认值由 §16 第 2 条决定。

热更新语义：属性表改值 → `Solution::setParam(工位, 节点, 键, 值)` 按 `ParamSpec` 校验（范围、枚举、奇数）→ 能自动修正的修正并回显，不能的拒绝并给原因 → 发 `paramChanged` → `StationRunner` 在两轮之间调 `applyParams`，本轮用开跑时的快照 → 记审计 → 置脏 → 关窗自动存。

### 5.7 工具插件：每个算子一个 DLL

**目的**：改一个算子只编译它自己的 DLL，主程序与其它算子不重编；替换 DLL 后重启即生效。v1 不做运行中热替换：Windows 会锁住已加载的 DLL，而且 HALCON 与 Qt 对象仍活在里面时卸载等于崩溃。

**边界上走的是 C++ 对象，不是纯 C**。前提是同一台机器、同一工具链、同一版本的 Qt 与 HALCON、同一构建配置。这些前提由指纹校验强制，校验不过的插件跳过并在系统页写清原因，程序照常启动。

```cpp
// quartz_abi.dll 里的接口，主程序实现，递给插件
class IToolRegistry {
public:
    using Factory = std::function<std::unique_ptr<ITool>()>;
    virtual ~IToolRegistry() = default;
    virtual bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) = 0;  // 重名一律拒绝
};

// 插件指纹，只准尾部增长，全部字段 trivially copyable
struct ToolPluginAbi {
    quint32 nStructSize;     // sizeof(ToolPluginAbi)
    quint32 nAbiVersion;     // ITool 或 ResultTable 等契约任一改动即 +1，主程序要求严格相等
    quint32 nMsvcVersion;    // _MSC_VER
    quint32 nQtVersion;      // QT_VERSION
    quint32 nHalconMajor, nHalconMinor;
    quint32 nDebugBuild;     // Debug 与 Release 绝不混装
    char    szPluginName[32];
    char    szPluginVersion[16];
};

// 每个算子 DLL 必须导出且签名永不变更的两个函数
extern "C" __declspec(dllexport) const ToolPluginAbi* quartzToolAbi();
extern "C" __declspec(dllexport) void quartzRegisterTools(IToolRegistry& registry);
```

**加载流程**（`PluginHost`，在 `quartz_vision`）：
1. 扫描 `plugins/tools/*.dll`，按文件名排序，保证加载顺序稳定。
2. `LoadLibrary` 包在 SEH 保护里，失败只记日志。
3. 取 `quartzToolAbi()`，逐字段比对主程序自己的指纹，任一不等即跳过，面板写明是哪个字段。
4. 调 `quartzRegisterTools(registry)`，插件把类型名与工厂登记进去。
5. 已加载的 DLL 进程内常驻，**绝不 FreeLibrary**。

**注册反转**：插件不链接主程序的注册表符号，主程序把自己的注册表递进去。这样注册表单例只存在于主程序，结构上不可能分裂。

**虚表规则**：`ITool` 与 `quartz_abi.dll` 里任何被插件继承或使用的类，新虚函数只准追加在末尾，改签名或插在中间必须升 `nAbiVersion`。

**算子拿不到的东西**：算子只认 `quartz_abi.dll` 里的类型。它通过 `ToolContext` 里的接口指针访问通信、标定、推理，看不到 `CommChannel`、`StationRunner` 这些实现类。

**主从**：从机加载自己目录下的插件；握手时上报「类型名加插件版本」清单，主机推方案前比对，从机缺哪个算子就拒绝推送并报错，绝不让一个工位在从机上静默变成空流程。

**内建的例外**：`SimCamera` 与测试用的假算子内建在主程序与测试里，不走 DLL。

**开发体感**：每个算子子目录是一个独立 CMake target，`cmake --build --preset debug --target quartz_tool_caliper` 只编卡尺；产物直接落到 `build/<配置>/plugins/tools/`，重启 `quartz.exe` 即生效。

---

## 6. 引擎（对应第三阶段）

### 6.1 HalconEngine 与 OpenCvBridge

`HalconEngine`：进程内一次初始化；按并行预算设置每工位线程的 `thread_num`；集中放 `HC_LARGE_IMAGES` 的 ODR 哨兵与 `sizeof(Hlong)==8` 断言。`OpenCvBridge`：`HImage` 与 `cv::Mat` 互转，只在需要 OpenCV 算子的工具内部使用，转换即拷贝，不跨线程传 `cv::Mat`。

### 6.2 IInferenceEngine

```cpp
struct ModelDesc { QString strId; QString strPath; QString strKind; int nVersion; };  // kind: classify / anomaly / segment / detect
struct InferRequest { FramePtr frame; HalconCpp::HRegion roi; QString strModelId; int nTimeoutMs; };
struct InferResult  { bool bOk; QString strError; QVariantMap values; HalconCpp::HRegion region; qint64 nUs; };

class IInferenceEngine {
public:
    virtual ~IInferenceEngine() = default;
    virtual bool loadModel(const ModelDesc& desc, QString* pErr) = 0;
    virtual void unloadModel(const QString& strId) = 0;
    virtual std::future<InferResult> submit(const InferRequest& req) = 0;   // 不阻塞工位线程
    virtual QStringList loadedModels() const = 0;
};
```

`HalconDlEngine` 是 v1 唯一实现：每个已加载模型一条 `InferenceWorker` 线程，模型常驻，请求进队列，结果经 `future` 返回。`OnnxEngine` 只留头文件与工厂占位。

### 6.3 AI 层的四条规则

1. **投票防抖**：判定算子可配置「连续 N 帧一致才改判定」。
2. **降级**：推理超时或失败时结果为缺值；判定算子按用户配置决定缺值算不算 NG，或退回经典规则。
3. **混合流水线**：经典算子先出候选区域进结果表，AI 算子只对候选区域推理；用 Flow 的普通连线表达，不引入新机制。
4. **模型版本与数据入口**：模型带版本号，热切换在两轮之间；NG 与不确定样本自动落盘带元数据，作为再训练的数据入口，训练不在软件里做。

---

## 7. 设备

### 7.1 相机

```cpp
struct RawFrame {              // SDK 回调线程交出的原始帧，像素已拷入池块
    Block*  pBlock = nullptr;  // 来自 ByteBlockPool，HImage 释放时归池
    int     nWidth = 0, nHeight = 0, nChannels = 1;
    quint64 nFrameId = 0;
    qint64  nTsUs = 0;
};

class ICamera {
public:
    using FrameHandler = std::function<void(const RawFrame&)>;   // 回调线程调用
    virtual ~ICamera() = default;
    virtual QString brand() const = 0;
    virtual QVector<CameraInfo> enumerate() = 0;
    virtual bool open(const QString& strSerial, QString* pErr) = 0;
    virtual void close() = 0;
    virtual bool setFeature(const QString& strName, const QVariant& v, QString* pErr) = 0;  // ExposureTime / Gain / TriggerMode / TriggerSource
    virtual bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) = 0;
    virtual bool startGrab(FrameHandler handler, QString* pErr) = 0;
    virtual void stopGrab() = 0;
    virtual bool softTrigger() = 0;
};
```

相机插件走 **C-ABI DLL 加 C++ 薄封装**，只有一个 `uint32_t` 版本号，主版本不同拒绝加载。三条硬约束：厂商 DLL 加载后**绝不 FreeLibrary**（海康的设备发现线程会在卸载后异步访问违例）；加载前把厂商运行时目录置入 DLL 搜索路径；参数名统一走字符串。

采集路径：SDK 回调线程只做「从池取块、memcpy、推 `SpscRingQueue`」三件事；采集线程取块、构造 `HImage`（外部内存）、组装 `Frame`、推工位 `BoundedQueue`。`SimCamera` 是内建实现，从文件夹按帧率产帧，供自动化测试与 S1。

相机插件与工具插件的区别：相机插件是 C-ABI，不认识 Qt 与 HALCON，主版本号相同就加载，因为现场换一个相机驱动不该要求整套软件同版本；工具插件是 C++ 对象边界，指纹必须严格相等。相机插件落在 `plugins/cameras/`，工具插件落在 `plugins/tools/`。

### 7.2 通信

两根正交的轴：`ITransport` 管字节怎么送，`IProtocol` 管字节长什么样，`CommChannel` 组合一个传输与一个协议，对外只有同步的 `readWords` 与 `writeWords`。

```cpp
class ITransport {  // TcpClientTransport / TcpServerTransport；串口后置
public:
    virtual bool open(QString* pErr) = 0;   virtual void close() = 0;   virtual bool isOpen() const = 0;
    virtual bool writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) = 0;
    virtual bool readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) = 0;
};

class IProtocol {   // MitsubishiMc3e / KeyencePcLink
public:
    struct Pending { enum class Kind { Read, Write } kind; int nWordCount; };
    virtual int  frameLength(const QByteArray& buf, const Pending& req) const = 0;  // 返回 -1 表示还不够
    virtual QByteArray encodeReadWords(const QString& strAddr, int nCount) const = 0;
    virtual bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const = 0;
    virtual QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const = 0;
    virtual bool decodeWriteAck(const QByteArray& frame, QString* pErr) const = 0;
    virtual int maxWordsPerRequest() const = 0;
};
```

`frameLength` 是设计支点：三菱 MC 3E 靠长度前缀分帧，基恩士 PC-Link 靠行尾分帧，分帧规则由协议回答，不写死在 socket 层。通道独占一条线程，socket 活在通道线程，算子同步调用阻塞派入；超时的唯一处置是关连接加退避重连，不重发。服务端模式只保留一个活动连接，新连接踢旧连接并记日志。`CommTrigger` 按边沿轮询（默认 20 毫秒），漏触发计数必须在屏上可见。`CommPool` 挂在 `Solution` 上，不是全局单例。

---

## 8. 主从架构

### 8.1 为什么要主从

一台 PC 带不动多相机的带宽和算力，或者工位物理分散。从机把计算放在相机旁边，主机只管方案、操作、PLC 与汇总。

### 8.2 职责

| 事项 | 主机 | 从机 |
|---|---|---|
| 方案文件 | 唯一真值，持久化 | 缓存本机工位那一份，带版本戳 |
| 相机与跑流程 | 本机工位 | 本机工位 |
| PLC | 全线唯一出口 | 不碰 PLC |
| 运行画面与换型 | 有 | 无，只有诊断页 |
| 权限与审计 | 有 | 无 |
| 结果汇总与历史 | 有 | 只上报 |

### 8.3 执行器抽象

```cpp
class IStationExecutor {
public:
    virtual ~IStationExecutor() = default;
    virtual bool pushFlow(const QString& strStation, const QJsonObject& flowJson, quint32 nVersion, QString* pErr) = 0;
    virtual bool setParam(const QString& strStation, const QString& strPath, const QVariant& v, QString* pErr) = 0;
    virtual bool trigger(const QString& strStation, quint64 nPartNo) = 0;
    virtual void setRecordSink(std::function<void(const RunRecord&)> sink) = 0;
    virtual ExecutorStatus status() const = 0;   // 在线 / 离线 / 版本 / 队列统计
};
```

`LocalExecutor` 直接驱动 `StationRunner`；`RemoteExecutor` 把同样四个动作编成消息发给从机。上层只认执行器，单机部署就是只有 `LocalExecutor` 的主机。

### 8.4 链路

- TCP，主机主动连从机，端口可配（默认 7300）。
- 帧格式：`magic "QZLK"(4) | ver u16 | type u16 | seq u32 | len u32 | payload | crc32`。控制消息 payload 为 UTF-8 JSON，图像分片 payload 为二进制。
- 握手交换协议版本、软件版本、HALCON 版本，任一不同拒绝并记日志；从机同时回报工具插件清单，主机推方案前逐节点比对，缺算子即拒绝推送。
- 心跳 500 毫秒，连续 3 次未收到判失联。断线退避重连 100 毫秒起，翻倍到 5 秒封顶。
- 时间同步：四时间戳往返法估偏移，每 10 秒一次，从机上报的时间戳按偏移校正。
- 安全：仅限现场局域网；握手带共享口令；不做加密（v1 明确不做）。

### 8.5 消息集

| 方向 | 消息 | 内容 |
|---|---|---|
| 主到从 | Hello | 协议版本、软件版本、HALCON 版本、口令 |
| 从到主 | HelloAck | 同上，外加本机工具插件清单：类型名、插件版本 |
| 主到从 | PushFlow | 工位名、Flow JSON、版本戳 |
| 主到从 | SetParam | 工位、节点路径、键、值 |
| 主到从 | Trigger | 工位、件号、主机时间戳 |
| 主到从 | Control | Start / Stop / SwitchProduct |
| 主到从 | RequestImage | 工位、帧号、压缩质量 |
| 主到从 | TimeSync | t1 |
| 从到主 | Heartbeat | 队列六统计、帧率、相机在线、CPU、当前方案版本、触发计数 |
| 从到主 | RunRecord | 见 5.5，缩略图可选 |
| 从到主 | Alarm | 级别、模块、文本 |
| 从到主 | ImageChunk | 帧号、分片序号、总片数、字节 |
| 从到主 | TimeSyncAck | t2、t3 |
| 双向 | Ack | seq、结果、错误文本 |

### 8.6 触发与件号

- 从机相机硬触发：从机自触发、自上报，主机只汇总，延迟最小。
- 主机软触发：PLC 到主机到从机，多一跳局域网延迟，适合慢线。
- 每个触发周期一个件号，来源是 PLC 件号寄存器或主机计数器。硬触发从机用触发计数对齐件号，心跳里回报计数，偏差超过 1 立即报警并要求复位。

`PartAggregator`（主机）：按件号收各工位 `RunRecord`，全到齐或超时即出全线判定写 PLC；缺席工位按缺值处理，缺值算不算 NG 由判定规则决定；汇总窗口超时可配（默认 2 秒）。

### 8.7 失联

从机失联后继续自治采集与检测，结果进有界缓冲（默认 1000 条），重连后按序补发；主机侧该工位显示离线并按缺值规则判；方案版本戳保证重连后不用旧方案；从机死机不自动改派相机。

---

## 9. 线程模型与并行预算

| 线程 | 主机 | 从机 | 只做 |
|---|---|---|---|
| 采集 | 每相机 1 | 每相机 1 | 取块、构 HImage、入队、计数 |
| 工位 | 每本机工位 1 | 每工位 1 | 触发、跑流程、发布 |
| 推理 | 每模型 1 | 每模型 1 | 模型常驻、收请求、回 future |
| PLC 通信 | 每通道 1 | 无 | socket 亲和、同步调用派入 |
| 主从链路 | 每从机 1 | 1 | 收发帧、心跳、重连 |
| 日志 | 1 | 1 | 写 sink |
| UI | 1 | 0 或 1 | 只显示，按定时器降频 |

HALCON 自动并行线程数按预算分配：`工位数 × 每工位线程数 ≈ 物理核数`，`HalconEngine` 在每条工位线程起始时设置。worker 内禁止任何 HALCON 绘图算子，由构建期脚本扫描源码兜底。停止协议固定为标志位、排队投递 `onStopping` 与 `quit`（`quit` 必须作为第二个排队任务投给 worker：直接在调用线程 `quit()` 会让事件循环先查中断标志退出，`onStopping` 必丢）、`wait(3000)`、最后 `terminate` 并记 Fatal。进程停机顺序固定（2026-09-02 终审回写）：应用先停全部 WorkerHost，再 `shutdownFoundation()`（Watchdog → Logger，日志最后停以便停机日志落盘），CrashGuard 不停；`Logger`、`Watchdog` 单例与崩溃配置故意泄漏、永不析构，进程退出不依赖静态析构顺序，因为崩溃处理器与巡检线程可能在静态析构期还在用它们。

---

## 10. 容错三层

| 层 | 机制 |
|---|---|
| 算子级 | 返回 `ToolStatus`，`HException` 在算子内转状态；判定三值 OK / NG / 缺值 |
| 工位级 | 连续失败计数、NG 连击报警、相机超时策略、AI 缺值降级开关、队列过期清除 |
| 进程级 | `CrashGuard` 转储（每线程 terminate 处理器，§4.5）、`Watchdog` 心跳、审计日志独立、启动自检（HALCON 授权、相机运行时目录、端口占用）、固定停机顺序与单例泄漏（§9）、`Terminated` 之后退出进程（§4.4）；用户态拦不住的堆损坏 `__fastfail` 由外部守护进程加 WER LocalDumps 兜底 |

---

## 11. 现场层与权限

- 启动即全屏运行画面；判定块字号不小于 72pt，颜色是主信号；右栏检查项清单五列：序号、检查项、实测、合格范围、判定；NG 整行红底，缺值整行黄底。
- 行末「改」按钮改公差：走能力闸，立即生效，存方案，留审计。
- 人工复判：NG 后弹黄底大字面板，只有 OK 与 NG 两键，阻塞等操作员，结果回写记录。
- 换型只在运行画面；退出运行画面需要工程师能力。
- 工程师页：工位页（工具链列表加属性表加带叠加层的图像视图）、设备页（相机与 PLC 卡片带真实状态）、标定页、系统页（账号、审计、诊断包）。
- 四步向导：图从哪来、加检查项、判定、发给设备；向导只是一层壳，不存任何东西。
- 角色 Operator / Engineer / Admin 三个，中间隔一层能力表；代码只问能力不问角色；操作员无需登录；点「运行」自动降回操作员。
- 能力全集：`RunFlow SwitchProduct EditToolParam EditJudgeLimit AdjustImaging EditFlow ManageSolution ManageCalib ManageDevice ManageSystem ManageUser ViewAudit QuitApp`。

---

## 12. 目录与库

```
E:\DevelopmentTools\Quartz\
├── CMakeLists.txt  CMakePresets.json  README.md  DEVLOG.md  HANDOFF.md  .gitignore
├── docs/superpowers/{specs,plans}/   docs/验收记录-S*.md
├── config/  recipes/  model/  resources/  scripts/  build/
└── src/
    ├── 00工程底座/    BoundedQueue SpscRingQueue ObjectPool ByteBlockPool WorkerHost Logger CrashGuard Watchdog Clock Paths
    ├── 01视觉内核/
    │   ├── abi/       进 quartz_abi.dll：Frame ITool ParamSpec ParamSet FieldDesc ResultTable ToolContext RunContext ToolStatus IToolRegistry ToolPluginAbi
    │   └──            进 quartz_vision：ToolRegistry PluginHost Flow FlowEngine Station StationRunner RunRecord Solution CalibTable
    ├── 02引擎/        HalconEngine OpenCvBridge IInferenceEngine(abi) HalconDlEngine InferenceWorker OnnxEngine(占位)
    ├── 03相机/        ICamera CameraAbi CameraPluginHost CameraPool SimCamera  插件/海康/ → plugins/cameras/quartz_cam_hik.dll
    ├── 04通信/        ITransport IProtocol CommChannel CommPool CommTrigger TcpClientTransport TcpServerTransport  协议/MitsubishiMc3e 协议/KeyencePcLink
    ├── 05主从/        LinkFrame LinkMessage LinkSession IStationExecutor LocalExecutor RemoteExecutor SlaveAgent PartAggregator TimeSync
    ├── 06检测工具/    每个子目录一个 SHARED target → plugins/tools/quartz_tool_<名字>.dll
    │                  01图像源 02形状匹配 03卡尺 04找圆 05像素转物理 06判定 07PLC读 08PLC写 09存图
    ├── 07适配层/      SignalBridge DisplayThrottle（ImageConvert 留给存图）
    ├── 08权限/        Role Capability PermGuard AuditLog
    ├── 09界面/        运行画面 工位页 设备页 标定页 系统页 向导 登录
    ├── 10应用/        main 组合根 无头模式 命令行
    └── tests/         Test*.cpp Fake*.h
```

| 库 | 目录 | 类型 | 产物位置 |
|---|---|---|---|
| `quartz_foundation` | 00 | 静态库 | — |
| `quartz_abi.dll` | 01/abi | 共享库 | `build/<配置>/` |
| `quartz_vision` | 01 其余、02、03、04、05 | 静态库 | — |
| `quartz_tool_<名字>.dll` | 06/每个子目录 | 共享库，每算子一个 | `build/<配置>/plugins/tools/` |
| `quartz_cam_<品牌>.dll` | 03/插件/每个品牌 | 共享库，C-ABI | `build/<配置>/plugins/cameras/` |
| `quartz_ui` | 07 到 09 | 静态库 | — |
| `quartz.exe` | 10 | 可执行 | `build/<配置>/` |
| `quartz_tests.exe` | tests | 可执行 | `build/<配置>/` |

每个算子一个子目录，两对文件：`XxxTool.h/.cpp` 与 `XxxParams.h/.cpp`，外加一个 `Plugin.cpp` 放两个导出函数。命名空间 `quartz::abi`、`quartz::foundation`、`quartz::vision`、`quartz::link`、`quartz::ui`。源文件在 `CMakeLists.txt` 里显式列举，不用 GLOB。

---

## 13. 测试与验收

- 底座与内核用 doctest 单头文件，不依赖 Qt 事件循环；界面用 QtTest。
- 每个切片一份 `docs/验收记录-S*.md`，判定分「通过 / 部分 / 不适用」三档。
- 假件：`FakeTools`（可注入失败、超时、缺值）、`FakeTransport`、`FakeCamera`、`FakeLink`（双端内存链路，测主从不用两台机）、`FakePlugin`（两个测试用 DLL：一个正常的空算子插件，一个指纹故意不符的插件，钉住加载、跳过与面板提示）。
- 队列单测钉住：DropOldest 丢的是最旧、过期清除、峰值、帧龄、stop 唤醒。
- 方案单测钉住：`load(save())` 恒等、未知键保留、`setParam` 校验与奇数修正。
- 主从单测钉住：握手版本不符拒绝、心跳超时判离线、断线补发按序、件号偏差报警、时间同步偏移。
- 压测：S1 起每个切片 72 小时无头压测，判据是私有内存增长小于每小时 5 MB 且零崩溃；测试通过的判据是**条数**不是退出码。

---

## 14. 交付切片

| 切片 | 交付物 | 验收 |
|---|---|---|
| S0 | CMake 骨架、`quartz_abi.dll`、插件宿主与指纹校验、一个空算子插件模板、SimCamera、空运行画面能起、无头模式 | 无头跑空方案；指纹不符的插件被跳过且面板写明原因 |
| S1 | 五个算子 DLL：图像源、形状匹配、卡尺、找圆、判定；运行画面清单；属性表热更新 | 用户实机走一遍；只重编卡尺 DLL 后重启即生效 |
| S2 | 真海康相机、四种触发、池与队列统计、日志与崩溃守卫、看门狗 | 连跑 1 小时看丢帧与帧龄 |
| S3 | MC 3E 与 PC-Link、PLC 读写算子、通信触发、换型 | 模拟器加真 PLC |
| S4 | 主从：链路、执行器、方案分发、件号汇总、失联缓冲、时间同步 | 两台机一条线 |
| S5 | 权限、向导、审计、标定页、像素转物理 | 操作员全程无登录 |
| S6 | HALCON DL 引擎、异常检测工具、投票与降级、样本落盘 | 真实缺陷样本集 |
| S7 | 对位、画布、ONNX，按需单独立项 | 各自验收 |

切片按「能用的界面」切，不按层切。每个切片结束前先 grep 自己留的「⚠ 未完成」注释，清零后才进下一切片。

---

## 15. 明确不做与后期预留

**v1 不做**：脚本、Web 界面、云、软件内训练、画布、3D、对位、插件运行中热替换、加密方案文件、自由拖拽布局器、进程内自动重启。

**只留接口不实现**：对位（坐标系表、工位标定文件、`IStageDriver`、输出契约 `DeltaX DeltaY DeltaTheta Axis1..AxisN`）、画布（读同一份 Flow）、ONNX（同一 `IInferenceEngine`）、3D（结果表点云槽位）。

---

## 16. 留给用户写的四处决策

每处 5 到 10 行，位置在实施计划里标出：

1. 相机超时：停线报警、沿用上一帧、还是重发触发。
   - 20260905 ZJH 已决：见 2026-09-04 S2 设计 §1 D-S2-2（产 NG 记录并报警），落点 `StationRunner.h` 的
     `kSoftTriggerTimeoutPolicy` 决策块。
2. 帧队列默认容量与帧龄上限。
   - 20260905 ZJH 已决：见 2026-09-04 S2 设计 §1 D-S2-4（池 8 块 / 队列容量 4 / 帧龄 500 ms），落点
     `FrameQueue.h` 的默认值决策块。
3. AI 缺值时判定算子如何降级。
4. 从机失联时全线判定：等、缺值算 NG、还是缺值不算。
   - 20260913 ZJH 已决：**缺值算 NG**（用户当面确认）。见 2026-09-13 HC6 设计 §2.1，落点
     `05主从/PartAggregator.h` 的 `MissingPolicy` 决策块，缺省 `MissingIsNg`。
     理由：一个工件某个工位**没有给出结论**，就不能说它是好的——放行等于让一个在该道工序
     未经检测的件流到下一道。原文三个选项里「等」不成立：它等价于无限超时，产线会卡住，
     所以真正的选择只有后两个。另一档 `MissingIsIgnored` 保留为**配置项**（某工位临时停用
     但不想改方案），不是缺省。判定里带 `lstMissing` 点名是哪个工位没到，
     好让现场分得清「没检」与「检出不合格」——这两件事绝不能混成同一个红灯。

---

## 17. 技术栈与构建约束

- C++20；Qt 6.10.1 msvc2022_64（Core、Network、Widgets、Test）；HALCON 26.05 Progress XL；OpenCV 4.x 仅辅助；doctest 单头文件。
- 生成器 Visual Studio 18 2026，CMake 3.25 以上，`CMakePresets.json` 写死 `CMAKE_PREFIX_PATH` 与 `HALCON_ROOT`，`HALCON_ROOT` 写错在配置期就报错。
- 全部 target 统一 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`，少一个 target 就是 ODR 违例；算子 DLL 也在内，指纹里的 HALCON 版本挡不住这个宏，靠顶层 CMake 统一下发。
- 主程序与全部算子 DLL 必须同一工具链、同一 Qt 与 HALCON、同一 Debug/Release 配置；`quartz_abi.dll` 导出类用 `QUARTZ_ABI_API` 宏，编译期 `_MSC_VER` 与 `QT_VERSION` 写进指纹。
- 插件产物目录 `plugins/tools/` 与 `plugins/cameras/` 由 CMake 的 `RUNTIME_OUTPUT_DIRECTORY` 统一指定，主程序按相对路径扫描，不依赖 PATH。
- 编码规范：变量 camelCase，成员 `m_` 加类型前缀，文件 PascalCase，注释以 `YYYYMMDD ZJH` 开头，逐行写「为什么」。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除。

---

## 18. 术语表

| 术语 | 含义 |
|---|---|
| 工位 Station | 一组相机加一条流程加一个触发源，是调度与汇总的最小单位 |
| 件号 PartNo | 一个触发周期的全线唯一编号，用于跨工位汇总 |
| 帧龄 | 帧从采集到被取出处理经过的时间 |
| 三值判定 | OK、NG、缺值；缺值表示没测到，与超差是两件事 |
| 执行器 Executor | 工位在哪台机器上跑的抽象，本机或某台从机 |
| 方案 Solution | 一条线的全部工位、通信与资产的 JSON 文件 |
| 插件指纹 | 算子 DLL 导出的一组数：契约版本、编译器、Qt、HALCON、Debug 或 Release，主程序要求逐字段相等 |
