# ③ 试跑只预览 + 试跑真发开关 —— 设计稿 v1

> 2026-09-28 收尾：本稿原在 `docs/handoff-wip/`（交接用的临时目录，已删）。文中提到的评审原文、摸底 JSON、逐步账本查 `git show ab3c71d:docs/handoff-wip/<文件名>`；取舍记录（Ruling）汇总见 `2026-09-28-quartz-ui-track-rulings.md`。

用户原话：「试跑时输出默认只预览，外加一个开关：约 2–3 人日」。摸底修订估算 3–4 人日。
摸底报告：scratchpad/owl_full_trialpreview.txt（含核查者的 8 条补充）。

## 0. 现状（摸底已核实）
- 本地试跑只有一个执行口 LocalFlowRunner（编辑器、节点设置窗口、图集批跑三处各持一个实例）。
- LocalFlowRunner.cpp:213-224 从不给 rc.pComm / rc.pCalib 赋值 → SendResult / PlcWrite / PlcRead 判空返回 Failed，
  报「本方案未配置通信（comm 段为空）」——方案明明配了通信也这么报，整条试跑判 NG，批跑每张记 NG，报文看不到。
  像素转物理同理必报「本工位没有标定」。
- ABI：RunContext 改字段必须升 kAbiVersion（2→3，约 40 个插件重建）；ICommAccess 只许尾部追加。
- 通道层 ICommChannel 三个方法允许任意线程调用；MasterChannel::submit 与 stop 之间**没有锁**（stop 重置 m_pHost），
  所以任何通道池都不能在有人用它的时候 stop。
- 主站通道 stop 之后不能再 start（产线缺陷，已开票 task_44875ed9，本项不修）。

## 1. 目标 / 非目标
目标
1. 所有本地试跑遇到通信算子：写、发一律**拦下**，按产线同口径校验（通道不存在、从站不发字节、映像越界、协议编不出报文
   都照产线的原文报错），载荷带回界面展示；节点照常跑完、状态 Ok。
2. 编辑器工具栏一个**会话级**「试跑真发」开关，缺省关。打开后，用户手点的试跑把写 / 发 / 读走真通道；每次真发记审计。
3. 相邻缺口：试跑注入本工位标定（pCalib），与产线同口径。

非目标
- 不拦截不走 ICommAccess 的副作用：形状匹配训练写资产（试跑今天就会写）、将来的存图节点（第 ① 项另立存图出口约定）。
  「只预览」的定义写进文档：拦的是**经通信出口的对外输出**。
- 零 ABI 改动（RunContext / ICommAccess 不动），算子零改动。
- 不修主站通道重启缺陷；不做试跑日志与产线日志的区分（记入账本停车场）。

## 2. 裁定
- ③-a 实现层：通信层替身。LocalFlowRunner 每次 run 在栈上构造 TrialCommAccess（07适配层，实现 abi::ICommAccess），
  注入 rc.pComm；FlowEngine::run 增加一个非 ABI 的「节点开始」回调，用来给每条通信调用标节点名。
- ③-b 预览保真：04通信 新增 CommDryRun（按通道类型走**真实代码**做只校验不发）：
  - 从站通道：直接持一个**不启动**的 SlaveChannel（构造只建映像，不起线程不开端口）——writeWords / readWords / sendBytes
    走的就是产线那几行代码，报错原文一字不差（映像越界、「从站通道 X 不发字节」）。读返回的是这个试跑映像的内容
    （本轮先写后读能读回，与产线同形；没写过为 0）。
  - 主站通道：持 makeProtocol 出来的协议对象 + addrPrefix；写 = encodeWriteWords(prefix+addr, words)，空报文即失败；
    读 = encodeReadWords 同理 + 「读取数量必须为正」；发 = wrapPayload(data) 得到**真正会上线的字节**。
    报错文案从 MasterChannel 抽成两个静态函数，通道与 CommDryRun 共用（不复制文案）。
  - 通道名查找失败的文案从 CommPool::lookup 抽成自由函数共用。
  - comm 段本身解析失败：CommDryRun 记下错误，之后每次调用都返回 false 带「方案 comm 段有误：…」。
  07 定义接口 ICommPreview；10应用 一个小适配器把 CommDryRun 包成它（07 不认识 04，04 不认识 07，组合根接线）。
- ③-c 只预览下的读：主站通道 = 校验通过后返回**全 0**（按请求字数），状态 Ok，记「模拟读」；从站通道 = 读试跑映像。
  界面尾句点出「模拟读 M 次」。代价若错：改成 Failed + 明确文案是一行改动。
- ③-d 真发开关：编辑器工具栏会话级，缺省关，不落盘。打开要：本进程不是从机、产线整体停着（assembler.started()==false）、
  方案里至少一条主站通道、PermGuard::require(EditFlow)、二次确认（缺省「否」）。打开时组合根新建**试跑自有**
  CommPool（只建主站通道）并 startAll（等首连，界面给等待光标）。不复用 ManageRecipe 之外的新能力枚举（③-j）。
- ③-e 真发只在：开关开 + 编辑器里用户手点（试跑一帧 / 运行到此 / 只跑本节点）+ 发起那一刻产线停着。
  改参自动重跑、节点设置窗口（全部入口，含保存掩模 / 参考图后的自动运行）、图集批跑**永远只预览**。
  「这次用哪种模式」抽成纯函数 decideTrialComm(开关, 手点, 产线在跑, 是从机) 单测。
- ③-f 从站通道在试跑里**一律只预览**（开关开也不开监听）：试跑自有池若开从站监听会与产线抢端口，且 PLC 读的是产线进程的映像。
  记录注明「从站通道：试跑不开监听」。
- ③-g 复位（开关弹起 + 编辑器丢掉池引用 + 审计写原因）：产线启动（运行画面启动、换型启动两个 start 回调里，排在
  assembler.startAll 之前）、换型成功、用户变化（注销 / 闲置降权 / 换人）、退出调机态、编辑器切工位、编辑器关闭。
  在途的真发试跑持有请求里那份 shared_ptr，跑完请求副本析构时池才析构（在试跑工作线程上；WorkerHost::stop 允许跨线程调）；
  **绝不在它被用着的时候 stop**。已知残留：复位那一刻若恰有真发试跑在途，产线启动后会与它短暂各连一条到 PLC（≤ 一次试跑），
  串口通道产线首连失败会按退避重连——可接受，文档写明。
- ③-h 审计：开 / 关（含自动复位与原因）各一条；每次含真发的试跑一条（工位、每条：节点 通道 地址/字数或字节数 成败，超长截断）。
  **排在世代作废判断之前**——结果被作废也照记，因为字已经发出去了。
- ③-i pCalib：LocalRunRequest 带 strCalibration（StationDef::strCalibration，与 StationRunner 同一个字符串）；工作线程按
  「路径 + 文件修改时间」缓存 CalibTable；加载失败 rc.pCalib 留空（节点照产线口径报 ConfigError），记一条 warn。
- ③-j 权限复用 EditFlow，不追加能力枚举。

## 3. 数据结构（07适配层/TrialComm.h，只依赖 QtCore + abi）
```cpp
struct TrialOutput {
    enum class Kind { WriteWords, SendBytes, ReadWords };
    Kind             kind = Kind::WriteWords;
    QString          strNode;      // 哪个节点调的（节点开始回调给）
    QString          strChannel;
    int              nAddress = 0; // 写 / 读
    int              nCount = 0;   // 读：请求字数
    QVector<quint16> words;        // 写：要写的字；读：返回给算子的字
    QByteArray       bytes;        // 发：会上线的字节（预览 = 协议套壳后的；真发 = 算子给的载荷）
    bool             bLive = false;  // 走了真通道
    bool             bOk = true;     // 预览 = 校验通过；真发 = 通道返回成功
    QString          strNote;        // 「从站通道：试跑不开监听」之类
    QString          strError;
};
class ICommPreview {   // 只校验不发，线程：只在试跑工作线程上用
public:
    virtual ~ICommPreview() = default;
    virtual bool isSlave(const QString& strChannel) const = 0;
    virtual bool checkWrite(const QString& ch, int nAddr, const QVector<quint16>& words, QString* pErr) = 0;
    virtual bool checkSend(const QString& ch, const QByteArray& data, QByteArray* pWire, QString* pErr) = 0;
    virtual bool checkRead(const QString& ch, int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
};
struct TrialCommPlan {
    std::shared_ptr<ICommPreview>      pPreview;  // 空 = 方案没有 comm 段 → rc.pComm 留空，与产线同口径报「未配置通信」
    std::shared_ptr<abi::ICommAccess>  pLive;     // 非空 = 本次真发（主站通道走它，从站通道仍走预览）
};
class TrialCommAccess final : public abi::ICommAccess { setNode(); records(); 三个 override };
enum class TrialCommMode { Preview, Live };
TrialCommMode decideTrialComm(bool bToggleOn, bool bUserClicked, bool bProductionRunning, bool bSlaveProcess);
```
预览对象非 const（从站映像会被写），**每次请求新建一份**（构建代价：几个协议对象 + 512 字映像），不跨请求共享。

## 4. 改动清单
P1 内核（无界面）
- FlowEngine.h/.cpp：run 末尾追加参数 `const std::function<void(const QString&)>& fnNodeStart = {}`，真跑节点前调用。
- 新增 07适配层/TrialComm.h/.cpp（上面那些 + decideTrialComm）。登记 09界面/CMakeLists.txt。
- LocalFlowRunner.h/.cpp：LocalRunRequest 加 `TrialCommPlan comm; QString strCalibration;`，LocalRunResult 加
  `QVector<TrialOutput> outputs;`；runImpl 注入 rc.pComm / rc.pCalib，run 后收 records。
- 测试：TestTrialComm（假预览 / 假真通道：拦下、模拟读、从站走预览、校验失败原样返回 false、节点归属）；
  TestLocalFlowRunner 增补（含 PlcWrite + SendResult + PlcRead 的文件来源流程：只预览下全 Ok、outputs 内容；
  没有 plan.pPreview 时仍是「未配置通信」；pCalib 注入）。
P2 通信侧 + 组合根
- 04通信：新增 CommDryRun.h/.cpp；MasterChannel 抽 writeEncodeError / readEncodeError 静态函数；CommPool 抽 lookupError 自由函数。
- 10应用：新增 TrialCommAdapter.h/.cpp：makeCommPreview(const QJsonObject& comm) → shared_ptr<ICommPreview>；
  openTrialLivePool(const QJsonObject& comm, QString* pErr) → shared_ptr<abi::ICommAccess>（只建主站通道，startAll）。
  测试编进 quartz_tests（照 SolutionAssembler.cpp 的做法）。
- 测试：TestCommDryRun（报错原文与真通道逐字一致：从站真 CommPool 对照；主站编码失败文案对照静态函数；wrapPayload 字节；
  comm 段坏）；真发池对 FakePlc 写入落地。
P3 界面 + 接线
- LocalRunHint / RunSummary：尾句「拦下 N 条输出（未发送）」「模拟读 M 次」「真发 K 条」。
- FlowEditController：结果页按节点追加拦截行；请求带 plan（自动重跑强制预览）；真发开关的开 / 关 / 复位 / 审计；
  每次真发审计排在世代判断之前；loadStation 与关闭时复位。
- EditorToolBar：可勾选「试跑真发」，开着时红色 + 提示区常驻一句。
- NodeSetupWindow、BatchRunner：注入只预览的 plan 提供者。
- main.cpp：三个提供者 + 复位钩子（两个 start 回调、recipeChanged、userChanged、AppMode 退出调机）。
- DEVLOG、07适配层 README。

## 5. 风险
- R1 真发池与产线池并存：开关打开要求产线停着；产线启动前复位。在途真发残留见 ③-g。
- R2 池在用时析构：只经 shared_ptr 最后一个引用释放，析构在工作线程；复位不直接 stop。
- R3 预览与产线文案漂移：文案抽成共用函数；测试逐字对照真通道。
- R4 自动路径误真发：decideTrialComm 单测 + 节点设置窗口 / 批跑根本拿不到真通道（它们的提供者只给预览）。
- R5 模拟读的 0 误导判定：尾句与结果页醒目标注「模拟读」。
- R6 从机：开关打开时拒绝（不给池），自动重跑等照常预览。

---
# 修订 v2（评审 wf_2b755377-5c0：29 条，3 阻断，全文 critique_trial_rest.md + 工作流输出）

## 推翻 / 改写的裁定
- ③-c → **拦截模式下一切读都失败**（主站、从站都一样），文案「试跑不读 PLC：通道 X 地址 A 数量 N 没有读（打开「试跑真发」才真读）」，
  先过通道校验（通道名写错照产线原文报）。真发模式：主站真读；从站读失败「试跑不开从站监听，读不到 PLC 写进产线映像的值」。
  理由：评审阻断 #1/#2 与批跑统计污染（按图集定限围着 0 走）——任何「占位读」都会在单跑复用旧表、批跑统计、真发写出里变成真数。
  代价：含 PLC 读的流程拦截模式下仍判 NG，但原因写对了；要看真值就开真发。
- ③-e 手点判据：runLocal 加显式参数 TrialOrigin{Auto, User}，缺省 Auto；只有 onTrialRunClicked / onRunToNode / onRunOnlyNode 传 User。
  纯函数 decideTrialComm(origin, 开关, 产线在跑, 是从机) 真值表单测（Auto 任何组合都拦截）。
- ③-g 复位收口：SolutionAssembler 加 setBeforeStartHook，startAll 第一句调它——开机、运行画面启动、换型启动、应用到运行、
  标定重装、从机推流程全经它；grep 不再需要。另：RunWindow closing 槽里 requestClose 之前复位（原因「程序退出」）；
  用户变化复位包 ScopedAuditActor("系统（真发复位：换人）")，原因带前一位用户名；切工位只在名字真变时复位；
  **撤销令牌** TrialLiveGate{atomic bRevoked; atomic nInFlight}：复位先置 bRevoked 再丢池引用，TrialCommAccess 每次真调用前查，
  已撤销改走拦截并注明「真发已关闭，本条未发送」；app.exec 返回后、shutdownFoundation 前等 nInFlight 归零（上限 3 s）。
  打开开关的前提加「试跑执行器空闲」。
- ③-h 审计：派工时抄 Audit::user() 进 plan.strActor；TrialCommAccess 每次真调用返回后当场在工作线程上 Logger::audit(strActor, …)；
  界面不再承担审计，只显示。
- ③-d 打开：PermGuard 新增 reconfirm(cap)——不管当前角色，强制再输一次口令；10 分钟没有真发自动撤防（原因「超时撤防」）。
  试跑池每条通道 connectTimeout 钳到 ≤2000（与请求超时同一个理由：WorkerHost::stop 缺省 3000，超了会 terminate），
  同步 startAll + 等待光标（最坏 通道数 × 2.5 s，文档写明）。
- ③-f 残留说明补 tcpServer 主站（监听端口）：试跑池一律只建 **tcpClient / serial 主站**；tcpServer 主站与从站一样在试跑里只拦截。
- 空 comm 段：也建一个零通道 CommDryRun，查找失败走共用 lookupError，与产线（SolutionAssembler 永远注入池）同文；
  plan.pDryRun 为空只留给没注入提供者的单测 / 旧路径。顺手改 StationRunner.cpp:237-240 过时注释。
- 真发模式下的路由：先经 dry-run 查通道（不存在 → 产线原文，列全部通道）→ 存在且是可真发的主站才交 pLive；
  真发记录的 bytes 用 dry-run 的协议 wrapPayload 算上线字节。
- 空写 / 空发：照 MasterChannel 顺序——lookup → 空即 true 且不记录 → 编码 / 套壳。
- 04通信 抽共用：makeProtocol、slaveOptionsOf（自由函数，CommPool.h 声明）、lookupError、MasterChannel 两个编码失败文案。
- 命名避开「预览」「模拟」：TrialCommMode{Intercept, Live}、ICommDryRun、plan.pDryRun；界面「拦下 N 条（未发送）」「已发出 K 条」。
- 界面标识：工具栏试跑按钮旁专用红色 ElidedChip「真发已开 · 主站 N 条 / 已连 M 条」（每秒读一次状态提供者），开着时按钮字
  「试跑一帧（真发）」；提示区与 hintSticky 语义不动。清单底部合计与节点胶囊常驻「拦下 N / 已发出 K」；节点设置窗口写明
  「本窗口试跑不发送」。结果作废但含真发 → 错误色提示「结果已作废，但期间已发出 K 条」；复位时在途是真发 → 提示后续改拦截。
- ③-P0 新增：修「主站通道停后不能再启」（原 task_44875ed9，卡片已不在队列）：MasterChannel 增加工厂构造，stop 后 start 用工厂重建
  传输与协议；CommPool::build 走工厂。TestCommInjection 补主站（FakePlc）起停再起。
- ③-i pCalib：缓存键 = abi::resolveRecipePath 后的绝对路径 + 修改时间 + 大小；失败同键缓存、只 warn 一次；编辑器、节点设置窗口
  填 pDef->strCalibration；BatchRunner 经注入的「工位 → 标定路径」函数取。放在最后一段（P4）。

## 阶段
- P0 主站通道可重启（04通信 + 测试）
- P1 内核：FlowEngine 节点开始回调；07 TrialComm（TrialOutput / ICommDryRun / TrialLiveGate / TrialCommPlan / TrialCommAccess /
  decideTrialComm）；LocalFlowRunner 注入与收集；测试
- P2 通信侧 + 组合根：04 CommDryRun + 共用函数抽取；10应用 TrialCommAdapter（makeCommDryRun / openTrialLivePool / 状态）；
  SolutionAssembler before-start hook；测试（FakePlc 端到端）
- P3 界面与接线：TrialOrigin；提示 / 合计 / 结果页 / 胶囊；工具栏开关 + 芯片；PermGuard::reconfirm；撤防计时；审计；
  节点设置窗口与批跑注入拦截计划；main.cpp 接线（钩子、closing、userChanged、退出等待）
- P4 pCalib
