# Q15e 取舍记录（Ruling）：REST 插件（2026-10-20）

> 代码注释里的「Q15e-Pn」「Q15e 评审 …」在这里查。每条的格式：**做了什么 — 为什么 — 如果错了代价是什么**。
> 设计 `docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md`（R1–R12），计划 `docs/superpowers/plans/2026-10-20-q15e-rest.md`。

## 1. 任务完成记录（提交区间与闸门）

- 开工：Q15d 本地提交之后，同一工作树 `.claude/worktrees/q15-comm`。
- 收尾闸门（10-20 18:28–19:06）：干净重建（全目标）0 警告 0 错误；全量两遍各 4212 / 4213——两遍挂的都是 `TestDisplayOutletGain`「显示出口收益」（按耗时比的断言：B 交给出口的 submit 合计 9.3 / 92 ms，判据要比 A 小 10 倍）。
  证据范围：单独连跑 3 遍都过（A ≈ 25 ms、B ≈ 0.18 ms，差 140 倍）；19:07 机器空闲时把全量里排在它前面的 A–D 开头的用例文件（2053 例，含它）按同样顺序再跑一遍全过。
  判为那半小时机器被别的进程占着（本机有周期性干扰的前科，工作树与别的会话共用机器），与本段的改动无关（本段新增的 REST 用例按文件名都排在它后面；排在它前面、本段改过的只有 TestCommPluginHost 加的一条卸载核对，A–D 那一遍也跑了它）；不改代码，Q15f 的闸门再看一次。
  i18n 漏包 0、未译 0；节点健康 8 节点 PASS；工具脚手架演练正常。收尾提交即本节所在提交。

## 2. 取舍（Ruling）

- E-a Winsock 自写最小 HTTP/1.1 服务端（不用 Qt6::HttpServer）— 插件不链 Qt（Q15c C-a）；要的只是 GET / POST、Content-Length、keep-alive，规则清楚 —
  代价：要自己做拆包、上限与慢连接防护；用例按字节钉住。总体 Q15-R8 的「部署 HttpServer DLL」随之取消。
- E-b 路径、字段名（snake_case）、分页、错误体、`x-event-session-id` 全照 MERLIC 的 OpenAPI（v1.2.0）— 对接方照 MERLIC 的文档与示例客户端写的程序能直接用 — 代价：Quartz 自己的说法（配方号、测量号）要翻成 MERLIC 的名字。
- E-c `GET /state_machine` 查询时现取宿主快照，不按事件建模 — 宿主就有一致的快照（Q15a），MERLIC 按事件建模是因为插件进程拿不到快照；现取不会有「事件还没处理完」的滞后 —
  代价：状态与作业 / 结果库之间可能差一个事件（作业库按事件建）。
- E-d 事件的 `cause` 一律 `{action_id: null, origin: {kind: "VisionSystem", origin_id: null}}` — 宿主事件不带「哪个动作 / 哪个来源引起的」；MERLIC 规格写 action_id 必填整数，这里给 null —
  代价：按规格严格校验 Event 的客户端要放宽这一处；要知道动作结论看动作的 status 端点。
- E-e 开始作业的 POST（StartSingleJob / StartContinuous）等 ActionDone 最多 3 s 再回，带上作业号；等不到回 `job_id: null`（动作照样在队里，status 端点查结论；作业号看 `/state_machine` 的 running_job 或 `/jobs?limit=1`，评审 B-M5）；等多久是参数 `startWaitSec`（E-n）；别的动作立即回 —
  MERLIC 的应答在开始作业时带 job_id；宿主的作业号要到界面线程执行时才分 — 代价：开始作业的 POST 慢一点（通常几十毫秒）；插件线程不阻塞（这个连接挂起，别的请求照常处理）。
- E-f 结果的 `content`：无效的开放结果**不写这个键**、多值写数组 — MERLIC 规格只允许标量，它自己的 web 应用遇到 null / 数组 / 对象直接报解析错误；不写键比写 null 少一个让客户端整条结果解析失败的点；
  多值没有标量写法，写数组是唯一不丢数据的办法 — 代价：多值项与 MERLIC 规格不符（文档写明）；无效项要看「这个名字不在 content 里」判断。
- E-g 图像端点（`/results/{id}/data/{i}.png|.jpg`）回 404 `NotFound`「不支持图像结果」，`data_components` 恒为 `{}` — 同 Q15d D-g：宿主没有取图入口、编码在宿主侧 — 代价：要图的现场先用存图节点落盘。
- E-h 内置网页自写（单页 HTML、原生 JS、中文）、不仿 MERLIC 的 React 应用；API 文档给 Quartz 自己写的 OpenAPI（只列实现了的；评审后改成生成的 JSON，见 E-m）— MERLIC 的网页与规格是它的版权；
  一页够用（看状态、点动作、看结果与错误），不引外部库就不用部署 — 代价：没有状态机图、没有交互式文档（JSON 可以丢进任何 OpenAPI 查看器）。

### Q15e 评审（两份评审 `review-q15e-A.md` / `-B.md`：A 严重 0、重要 4、次要 12；B 严重 0、重要 6、次要 14，全部处理）

- E-i **挡浏览器发起的请求**（评审 A-I1、A-M7）：POST 必须 `Content-Type: application/json`（不分大小写、忽略参数），否则 415；HTTP/1.1 缺 Host 回 400，Host 不是 IPv4 字面量或 localhost（端口可带）回 421；
  浏览器标了 `Sec-Fetch-Site: cross-site` 的 403；网页应答带 `X-Frame-Options: DENY` 与 `frame-ancestors 'none'`，所有应答带 `nosniff` —
  「没有认证，同 MERLIC」防的是网段里的客户端，挡不住「工控机上的浏览器开了个恶意网页」（表单 enctype=text/plain 就能发出合法 JSON 停机；DNS 重绑定能读写）—
  代价：`curl -d` 要加 `-H 'Content-Type: application/json'`；用主机名访问的客户端要改用 IP / localhost，或经反向代理（nginx 缺省把 Host 改成上游地址，照样通过）。
- E-j **慢连接与资源**（评审 A-I2、A-I3、A-I4、A-M1、A-M10）：一个请求从第一个字节起 10 s 收不全回 408；有积压却 30 s 发不出一个字节断开；满员先踢最久没动的空闲连接，踢不出来才 503；
  正在关的连接最多 64 个（再多直接 RST）、每轮每个最多读 32 KiB（对端一直灌也出得来——TCP 文本插件的同款一起改）；满员拒绝的日志 10 s 汇总一条；
  应答积压超 1 MiB 先不处理后面的请求（背压，不再「超 4 MiB 判死」——合法的大页会被 RST、永远取不到）；一页列表约 2 MiB 封顶（至少一条，客户端按 after / before 翻）；
  每个连接每轮最多处理 32 个请求；accept 资源耗尽歇 100 ms — 代价：大页分几次取；10 s / 30 s 固定（不做成参数）。
- E-k **错误**（评审 A-M3、B-I6、B-M7、A-M12b）：component 按码 0xSCNN 的 C 位（8 通道 → Communicator，别的 → VisionSystem），severity 按 S 位（1 → Critical、4 → Warning、别的 → Error）——
  原来按宿主事件的 source（谁发的命令）映射，同一种错误跟着发命令的一方变；插件发的动作让产线出错时宿主先发 Error、再发 ActionDone 失败：紧跟着的同码同原因的 ActionDone 认领那条 Error（补 cause / action_id），不再记两条；
  做成了但带警告码（> 1，如停止超时 0x4112）也进 errors（status 仍是 Succeeded）；动作被回收了失败照记错误 — 代价：认领靠「紧跟着、同码同原因、source = Plugin」，并发的两个插件动作同码同原因时可能认错（只影响 cause / action_id 归属）。
- E-l **0 号配方与 Ready**（评审 B-I1、B-I2）：就绪 / 运行中、准备着的号是 0（方案不在方案库、没接换型管理器）时 `prepared_recipes` 报 `[0]`、`/recipes` 补一行 0 号（「当前方案（不在方案库）」）——
  原来报 `[]`，内置网页与照 MERLIC 写的客户端都开不了跑；Ready 事件只在作业结束时记（job_id 是规格要求的整数）— 代价：0 号不是方案库里真有的号（文档写明）。
- E-m **OpenAPI 改成生成的 JSON**（评审 B-I3）：原来手写的 YAML 不合法（流式映射里的逗号切断 summary、应答缺必填的 description）；改由 `.tmp_test` 脚本从字典生成紧凑 JSON 嵌进插件，
  `/api/v1/openapi.json` 与 `openapi.yaml` 发同一份（JSON 也是合法 YAML 1.2），用例整份解析：路径集合 = 路由表、Operation 只有合法键、每个应答有 description — 代价：改规格要改生成脚本再贴回（脚本随 Q15 收尾删掉：以后直接改 JSON 文字）。
- E-n **兼容与杂项**（评审 A-M2、A-M4、A-M5、A-M6、A-M8、A-M9、A-M11、A-M12、B-I5、B-M8–M13）：POST 不带 Content-Length 回 411；`Expect: 100-continue` 先回一行；absolute-form 目标去掉方案与主机；
  解出来的路径要是 UTF-8（错误消息回显路径），日志里的目标只留可见 ASCII；有效但值为 null（NaN / 空）的不写进 content；起实例按宿主快照对齐模型（状态、在跑的作业）；
  逐个请求 / 事件接异常（请求回 500 并关这个连接）；isIpv4 拒前导零；线程自己退了再 start 先 join；`parameters: null` 照收（同不给，文档改成一致）；
  开始作业等结论与空闲断开做成参数（`startWaitSec` 3 s、`idleTimeoutSec` 60 s：用例要调短，现场也可能要）；内置网页整页 1 s 重取（设计 R9 原写「按 after 增量」，一页 50 条本机够用，改设计）、会话变了停掉动作轮询、状态一变配方按钮跟着刷新；
  宿主核卸载配方号同步到 ABI 注释与 SDK — 代价：无。
- E-o 没做的（评审建议、裁定不做）：按对端 IP 限连接数；请求 10 s / 发送 30 s 时限的端到端（固定常量、等不起）；1 MiB 未处理上限的端到端；`dropped` 告警的用例；
  事件的真实 cause（同 E-d）；成功动作的警告码只在 ActionDone 里有，宿主别处不发警告（severity 的 Warning 主要来自它）。
- E-p 变异（`mutgen_e.py`，74 处：HTTP 19、库 9、端点 32、插件主体 13、宿主 1）：65 红、1 崩溃（百分号越界读）、1 超时（第三个同名死循环）都算抓到；1 处编译不过（比较器签名）改写成「after 减一」再变红；6 处存活——H07（两个空格）：目标为空与第三个空格的检查都会拒，那条判断是重复的 → 删掉；S07（limit 必填）：删了也被「不是 1–1000」拒 → 用例改核原因文字；M02 / M03（挂起时后面的先回、挂起的算空闲）：用例一次发出两个请求、挂起时收件缓冲不空，恰好绕开 → 拆成「只发开始作业、等得比空闲上限长」与「开始作业后 200 ms 再发查询」；M08（起实例不对齐快照）：补「产线在跑时起实例」的端到端；这 4 处补完再变都红。M07（事件 JSON 读不出就停服务）：宿主从不发非对象的事件，端到端触发不到，记为防御性代码。
