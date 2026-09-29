<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en" sourcelanguage="zh_CN">
    <context>
        <name>quartz::app::DeviceIoHooks</name>
        <message>
            <source>装配层里没有这台设备（方案改了还没重建，或设备打不开）</source>
            <translation>This device is not in the assembly (the recipe changed but was not rebuilt, or the device cannot be opened)</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::DiskJanitor</name>
        <message>
            <source>保留天数</source>
            <translation>retention days</translation>
        </message>
        <message>
            <source>配额</source>
            <translation>quota</translation>
        </message>
        <message>
            <source>剩余空间</source>
            <translation>free space</translation>
        </message>
        <message>
            <source>剩余不足</source>
            <translation>low free space</translation>
        </message>
        <message>
            <source>配额满</source>
            <translation>quota full</translation>
        </message>
        <message>
            <source>系统日期 %1 比上次见到的 %2 晚 %3 天（停机超过 %4 天，或者时钟被改过）</source>
            <translation>The system date %1 is %3 days later than the last seen %2 (stopped for more than %4 days, or the clock was changed)</translation>
        </message>
        <message>
            <source>运行中系统时间往前跳了约 %1 天</source>
            <translation>The system time jumped forward by about %1 days while running</translation>
        </message>
        <message>
            <source>%1：删 %2 的 %3 张（%4 MB）</source>
            <translation>%1: deleted %3 images from %2 (%4 MB)</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::LinkAssembler</name>
        <message>
            <source>工位 %1 标为本机执行，但装配器没有它的运行实例</source>
            <translation>Station %1 is marked to run on this machine, but the assembler has no running instance of it</translation>
        </message>
        <message>
            <source>link.holdOutput 需要 link.partSource：停线信号在件号源那条线程上写给 PLC（一次往返最长 2 s，不能挂链路线程或界面线程）</source>
            <translation>link.holdOutput needs link.partSource: the line-stop signal is written to the PLC on the part-number source thread (a round trip takes up to 2 s and must not block the link thread or the UI thread)</translation>
        </message>
        <message>
            <source>工位 %1 的执行器「%2」不认识（只认 local 或 slave:&lt;名字&gt;）</source>
            <translation>The executor "%2" of station %1 is not recognized (only local or slave:&lt;name&gt;)</translation>
        </message>
        <message>
            <source>工位 %1 派给从机「%2」，但 link.slaves 里没有这一台</source>
            <translation>Station %1 is assigned to slave "%2", but link.slaves has no such slave</translation>
        </message>
        <message>
            <source>%1（这一站没有可用的链路）</source>
            <translation>%1 (no usable link for this station)</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>不能放行，原因还没清：%1</source>
            <translation>Cannot release: the reasons are not cleared yet: %1</translation>
        </message>
        <message>
            <source>从机报第 %1 件，主机在第 %2 件%3</source>
            <translation>The slave reports part %1, the master is at part %2%3</translation>
        </message>
        <message>
            <source>（从机跑在前面，相机多打了一下）</source>
            <translation> (the slave is ahead: the camera fired an extra time)</translation>
        </message>
        <message>
            <source>（从机落后太多，相机漏打或卡住）</source>
            <translation> (the slave is too far behind: the camera missed a trigger or is stuck)</translation>
        </message>
        <message>
            <source>链路 %1 启动失败</source>
            <translation>Link %1 failed to start</translation>
        </message>
        <message>
            <source>件号源线程启动失败</source>
            <translation>The part-number source thread failed to start</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::PersistService</name>
        <message>
            <source>不存图</source>
            <translation>No images</translation>
        </message>
        <message>
            <source>全部存</source>
            <translation>Save all</translation>
        </message>
        <message>
            <source>只存 NG</source>
            <translation>NG only</translation>
        </message>
        <message>
            <source>只存 OK</source>
            <translation>OK only</translation>
        </message>
        <message>
            <source>抽样</source>
            <translation>Sample</translation>
        </message>
        <message>
            <source>数据根目录建不出来：%1</source>
            <translation>Cannot create the data root folder: %1</translation>
        </message>
        <message>
            <source>数据根目录 %1 已被另一个进程占用（%2，PID %3）——同一台机上开了两个程序时要各配各的数据根</source>
            <translation>The data root folder %1 is in use by another process (%2, PID %3) — when two programs run on one machine, each needs its own data root</translation>
        </message>
        <message>
            <source>出口没有起来，估不了</source>
            <translation>the persistence service is not running; cannot estimate</translation>
        </message>
        <message>
            <source>按现在的占用，不会多删</source>
            <translation>delete nothing more at current usage</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>%1 至 %2 共 %3 天</source>
            <translation>%1 to %2, %3 days</translation>
        </message>
        <message>
            <source>删 %1 张图（约 %2 MB），其中 NG %3 张；涉及 %4</source>
            <translation>delete %1 images (about %2 MB), %3 of them NG; covering %4</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::RecordExport</name>
        <message>
            <source>还没有记录库：%1</source>
            <translation>No record database yet: %1</translation>
        </message>
        <message>
            <source>日期范围不对</source>
            <translation>The date range is not valid</translation>
        </message>
        <message>
            <source>打不开记录库：%1</source>
            <translation>Cannot open the record database: %1</translation>
        </message>
        <message>
            <source>查询失败：%1</source>
            <translation>Query failed: %1</translation>
        </message>
        <message>
            <source>写不了 %1：%2</source>
            <translation>Cannot write %1: %2</translation>
        </message>
        <message>
            <source>写 %1 失败：%2</source>
            <translation>Failed to write %1: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::RecordStore</name>
        <message>
            <source>库没打开（%1 ms 内不重试）：%2</source>
            <translation>Database not open (no retry within %1 ms): %2</translation>
        </message>
        <message>
            <source>建不出库目录：%1</source>
            <translation>Cannot create the database folder: %1</translation>
        </message>
        <message>
            <source>QSQLITE 驱动没加载（程序目录下缺 sqldrivers/qsqlite.dll？已加载的驱动：%1）</source>
            <translation>The QSQLITE driver is not loaded (is sqldrivers/qsqlite.dll missing under the program folder? loaded drivers: %1)</translation>
        </message>
        <message>
            <source>打不开库 %1：%2</source>
            <translation>Cannot open database %1: %2</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>初始化库失败：%1</source>
            <translation>Failed to initialize the database: %1</translation>
        </message>
        <message>
            <source>库 %1 进不了 WAL 模式（网络盘？只读？）</source>
            <translation>Database %1 cannot enter WAL mode (network drive? read-only?)</translation>
        </message>
        <message>
            <source>建表失败：%1</source>
            <translation>Failed to create tables: %1</translation>
        </message>
        <message>
            <source>库 %1 是新版本写的（schema %2 &gt; %3），本版本不写</source>
            <translation>Database %1 was written by a newer version (schema %2 &gt; %3); this version does not write to it</translation>
        </message>
        <message>
            <source>读表结构失败：%1</source>
            <translation>Failed to read the table structure: %1</translation>
        </message>
        <message>
            <source>补列失败：%1</source>
            <translation>Failed to add columns: %1</translation>
        </message>
        <message>
            <source>预编译语句失败：%1</source>
            <translation>Failed to prepare statements: %1</translation>
        </message>
        <message>
            <source>开事务失败：%1</source>
            <translation>Failed to begin a transaction: %1</translation>
        </message>
        <message>
            <source>插行失败（%1 / 序号 %2）：%3</source>
            <translation>Failed to insert a row (%1 / seq %2): %3</translation>
        </message>
        <message>
            <source>更新图状态失败（%1）：%2</source>
            <translation>Failed to update the image state (%1): %2</translation>
        </message>
        <message>
            <source>提交失败：%1</source>
            <translation>Commit failed: %1</translation>
        </message>
        <message>
            <source>修剪过期行失败：%1</source>
            <translation>Failed to prune expired rows: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::SolutionAssembler</name>
        <message>
            <source>相机 %1 不存在</source>
            <translation>Camera %1 does not exist</translation>
        </message>
        <message>
            <source>方案 comm 段有误：%1</source>
            <translation>The recipe's comm section is wrong: %1</translation>
        </message>
        <message>
            <source>通信通道建立失败：%1</source>
            <translation>Failed to set up communication channels: %1</translation>
        </message>
        <message>
            <source>工位 %1：Comm 触发要通信触发器（M4-T4），本切片只做到通道与读写算子</source>
            <translation>Station %1: Comm trigger needs the communication trigger (M4-T4); this slice only covers channels and read/write tools</translation>
        </message>
        <message>
            <source>工位 %1：IO 触发指的 IO 设备 %2 没装配（方案 io.devices 里没有）</source>
            <translation>Station %1: the IO device %2 for the IO trigger is not assembled (not in the recipe's io.devices)</translation>
        </message>
        <message>
            <source>工位 %1：IO 输入线 %2 超出 IO 设备 %3 的输入路数 %4</source>
            <translation>Station %1: IO input line %2 exceeds the %4 inputs of IO device %3</translation>
        </message>
        <message>
            <source>工位 %1：结果信号指的 IO 设备 %2 没装配（方案 io.devices 里没有）</source>
            <translation>Station %1: the IO device %2 for result signals is not assembled (not in the recipe's io.devices)</translation>
        </message>
        <message>
            <source>工位 %1：结果信号输出 %2 超出 IO 设备 %3 的输出路数 %4</source>
            <translation>Station %1: result signal output %2 exceeds the %4 outputs of IO device %3</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集只能用在软触发 / IO 触发工位（一次触发拍一组）</source>
            <translation>Station %1: multi-frame capture only works on software-trigger / IO-trigger stations (one trigger takes a group)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集要相机来源（文件 / 文件夹来源没有相机可逐帧改参）</source>
            <translation>Station %1: multi-frame capture needs a camera source (a file / folder source has no camera to adjust per frame)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集的光源设备 %2 没装配（方案 io.devices 里没有）</source>
            <translation>Station %1: the light device %2 for multi-frame capture is not assembled (not in the recipe's io.devices)</translation>
        </message>
        <message>
            <source>工位 %1：多帧采集的光源通道 %2 超出设备 %3 的通道数 %4</source>
            <translation>Station %1: light channel %2 for multi-frame capture exceeds the %4 channels of device %3</translation>
        </message>
        <message>
            <source>工位 %1：图像源为文件/文件夹时不支持硬触发，请改连续或软触发</source>
            <translation>Station %1: a file / folder image source does not support hardware trigger; use continuous or software trigger</translation>
        </message>
        <message>
            <source>相机 %1 解析失败：%2</source>
            <translation>Failed to parse camera %1: %2</translation>
        </message>
        <message>
            <source>相机 %1 打不开：%2</source>
            <translation>Cannot open camera %1: %2</translation>
        </message>
        <message>
            <source>相机 %1（品牌 %2）需要相机插件，但未加载相机插件宿主</source>
            <translation>Camera %1 (brand %2) needs a camera plugin, but the camera plugin host is not loaded</translation>
        </message>
        <message>
            <source>找不到品牌 %1 的相机插件，已加载的品牌：%2</source>
            <translation>No camera plugin for brand %1; loaded brands: %2</translation>
        </message>
        <message>
            <source>相机 %1 的像素池越过内存闸门：本台 %2 MB（%3 块 × %4 字节），累计 %5 MB，闸门 %6 MB。调小该相机的 poolBlocks 或工位的队列容量，或提高闸门（环境变量 QUARTZ_MEM_BUDGET_MB）</source>
            <translation>The pixel pool of camera %1 exceeds the memory gate: this camera %2 MB (%3 blocks × %4 bytes), total %5 MB, gate %6 MB. Reduce the camera's poolBlocks or the stations' queue capacity, or raise the gate (environment variable QUARTZ_MEM_BUDGET_MB)</translation>
        </message>
        <message>
            <source>相机 %1 的池块不够分给所有持帧方：%2。调大该相机的 poolBlocks，或调小工位队列容量 / 出口队列容量</source>
            <translation>The pool blocks of camera %1 are not enough for all frame holders: %2. Increase the camera's poolBlocks, or reduce the station queue / persistence queue capacity</translation>
        </message>
        <message>
            <source>相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5），v1 不支持</source>
            <translation>Camera %1 is shared by stations with different trigger modes (station %2 is %3, station %4 is %5); not supported in v1</translation>
        </message>
        <message>
            <source>相机 %1 被多帧采集的工位 %2 用着，不能再给别的工位（逐帧改参会搅乱它们）</source>
            <translation>Camera %1 is used by multi-frame capture station %2 and cannot be given to other stations (per-frame parameter changes would disturb them)</translation>
        </message>
        <message>
            <source>相机 %1 下发触发特征 %2 失败：%3</source>
            <translation>Camera %1 failed to apply trigger feature %2: %3</translation>
        </message>
        <message>
            <source>工位 %1 有节拍器却没有运行实例</source>
            <translation>Station %1 has a pacer but no running instance</translation>
        </message>
        <message>
            <source>IO 设备 %1（品牌 %2）需要 IO 插件，但未加载 IO 插件宿主</source>
            <translation>IO device %1 (brand %2) needs an IO plugin, but the IO plugin host is not loaded</translation>
        </message>
        <message>
            <source>找不到品牌 %1 的 IO 插件（IO 设备 %2），已加载的品牌：%3</source>
            <translation>No IO plugin for brand %1 (IO device %2); loaded brands: %3</translation>
        </message>
        <message>
            <source>方案 io.tower 有误：%1</source>
            <translation>The recipe's io.tower is wrong: %1</translation>
        </message>
        <message>
            <source>塔灯指的 IO 设备 %1 没装配（方案 io.devices 里没有）</source>
            <translation>The IO device %1 for the tower light is not assembled (not in the recipe's io.devices)</translation>
        </message>
        <message>
            <source>塔灯输出 %1 超出 IO 设备 %2 的输出路数 %3</source>
            <translation>Tower light output %1 exceeds the %3 outputs of IO device %2</translation>
        </message>
        <message>
            <source>「%1」是触发参数，归工位的触发配置管（设备窗口「工位」页），这里不直写</source>
            <translation>"%1" is a trigger parameter, managed by the station's trigger settings (the "Station" page of the device window); not written directly here</translation>
        </message>
        <message>
            <source>「%1」是结构参数（改负载大小或成像区域），要保存到方案后重建相机才能生效</source>
            <translation>"%1" is a structural parameter (changes payload size or image area); it takes effect after saving to the recipe and rebuilding the camera</translation>
        </message>
        <message>
            <source>相机 %1 写 %2=%3 失败：%4</source>
            <translation>Camera %1 failed to write %2=%3: %4</translation>
        </message>
        <message>
            <source>相机 %1 关不掉触发：%2</source>
            <translation>Camera %1 cannot turn off the trigger: %2</translation>
        </message>
        <message>
            <source>预览回调为空</source>
            <translation>The preview callback is empty</translation>
        </message>
        <message>
            <source>相机 %1 已在预览中（运行画面或设备窗口里开着），先在那边停掉</source>
            <translation>Camera %1 is already previewing (open in the run view or the device window); stop it there first</translation>
        </message>
    </context>
    <context>
        <name>quartz::app::TrialCommAdapter</name>
        <message>
            <source>方案 comm 段有误：%1</source>
            <translation>The recipe's comm section is wrong: %1</translation>
        </message>
        <message>
            <source>本方案没有能主动去连的主站通道（从站与监听型主站在试跑里只拦截，不真发）</source>
            <translation>This recipe has no master channel that connects out (slaves and listening masters only intercept in trial runs, never really send)</translation>
        </message>
        <message>
            <source>主站 %1 条 / 已连 %2 条</source>
            <translation>%1 master channels / %2 connected</translation>
        </message>
        <message>
            <source>（未连：%1）</source>
            <translation> (not connected: %1)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
    </context>
    <context>
        <name>quartz::app::main</name>
        <message>
            <source>方案装配失败：%1</source>
            <translation>Recipe assembly failed: %1</translation>
        </message>
        <message>
            <source>主从装配失败：%1</source>
            <translation>Master/slave assembly failed: %1</translation>
        </message>
        <message>
            <source>主从链路启动失败：%1</source>
            <translation>Master/slave link failed to start: %1</translation>
        </message>
        <message>
            <source>工位或相机启动失败：%1</source>
            <translation>Stations or cameras failed to start: %1</translation>
        </message>
        <message>
            <source>参数错误：%1</source>
            <translation>Invalid arguments: %1</translation>
        </message>
        <message>
            <source>HALCON 自检失败：%1</source>
            <translation>HALCON self-check failed: %1</translation>
        </message>
        <message>
            <source>方案加载失败：%1</source>
            <translation>Failed to load the recipe: %1</translation>
        </message>
        <message>
            <source>产线启动</source>
            <translation>line start</translation>
        </message>
        <message>
            <source>方案未装配：上一次「应用到运行」的重建失败，请在编辑器里修好原因后重新应用</source>
            <translation>Recipe not assembled: the rebuild of the last "Apply to Run" failed; fix the cause in the editor and apply again</translation>
        </message>
        <message>
            <source>落盘出口没有起来：%1</source>
            <translation>The persistence service did not start: %1</translation>
        </message>
        <message>
            <source>存储与存图</source>
            <translation>Storage and Image Saving</translation>
        </message>
        <message>
            <source>保存失败：%1</source>
            <translation>Save failed: %1</translation>
        </message>
        <message>
            <source>数据根目录重启后生效</source>
            <translation>The data root takes effect after restart</translation>
        </message>
        <message>
            <source>每相机在写张数要「应用到运行」或重启后生效</source>
            <translation>The per-camera images-being-written setting takes effect after "Apply to Run" or a restart</translation>
        </message>
        <message>
            <source>存储设置已生效</source>
            <translation>Storage settings applied</translation>
        </message>
        <message>
            <source>存储设置已保存；%1</source>
            <translation>Storage settings saved; %1</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户管理里改</source>
            <translation>The password of account "%1" is still the same as the user name, which anyone can guess — change it under System Settings › Manage Users</translation>
        </message>
        <message>
            <source>口令太弱</source>
            <translation>Weak password</translation>
        </message>
        <message>
            <source>账户「%1」的口令与用户名相同。这是出厂缺省口令，谁都猜得到——走开时别人可以用它改产线参数。</source>
            <translation>The password of account "%1" is the same as the user name. This is the factory default password that anyone can guess — while you are away, someone could use it to change line parameters.</translation>
        </message>
        <message>
            <source>现在改一个？选「稍后」则以后每次登录只在底栏提醒。</source>
            <translation>Change it now? Choosing "Later" only reminds you on the bottom bar at each login.</translation>
        </message>
        <message>
            <source>现在修改</source>
            <translation>Change Now</translation>
        </message>
        <message>
            <source>稍后</source>
            <translation>Later</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>修改口令</source>
            <translation>Change Password</translation>
        </message>
        <message>
            <source>口令没有存下来：%1</source>
            <translation>The password was not saved: %1</translation>
        </message>
        <message>
            <source>口令已修改</source>
            <translation>Password changed</translation>
        </message>
        <message>
            <source>需要「%1」权限，请用工程师或管理员账号登录</source>
            <translation>Needs the "%1" permission; log in with an engineer or administrator account</translation>
        </message>
        <message>
            <source>换人：%1 登录</source>
            <translation>user change: %1 logged in</translation>
        </message>
        <message>
            <source>退出调机</source>
            <translation>left setup</translation>
        </message>
        <message>
            <source>程序退出</source>
            <translation>program exit</translation>
        </message>
        <message>
            <source>产线正在运行：先停线</source>
            <translation>The line is running: stop it first</translation>
        </message>
        <message>
            <source>工位「%1」没有配相机</source>
            <translation>Station "%1" has no camera configured</translation>
        </message>
        <message>
            <source>相机「%1」尚未装配</source>
            <translation>Camera "%1" is not assembled yet</translation>
        </message>
        <message>
            <source>相机「%1」进预览失败：%2</source>
            <translation>Camera "%1" could not enter preview: %2</translation>
        </message>
        <message>
            <source>相机「%1」恢复检测失败：%2</source>
            <translation>Camera "%1" failed to resume inspection: %2</translation>
        </message>
        <message>
            <source>换型</source>
            <translation>changeover</translation>
        </message>
        <message>
            <source>这些工位没能换配方，仍在按旧配方跑：%1</source>
            <translation>These stations could not switch recipes and still run the old recipe: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>换型未完全生效</source>
            <translation>Changeover Not Fully Applied</translation>
        </message>
        <message>
            <source>日志没有启动（%1）：本次运行不留日志与审计。</source>
            <translation>Logging did not start (%1): this run keeps no log and no audit.</translation>
        </message>
        <message>
            <source>审计文件 %1 写不进去（目录不可写、磁盘满或被别的程序占用）：本次操作可能不留审计。</source>
            <translation>The audit file %1 cannot be written (folder not writable, disk full, or held by another program): this operation may not be audited.</translation>
        </message>
        <message>
            <source>

审计恢复之前「试跑真发」打不开。</source>
            <translation>

"Trial Live Send" cannot be turned on until the audit recovers.</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AboutDialog</name>
        <message>
            <source>关于 Quartz</source>
            <translation>About Quartz</translation>
        </message>
        <message>
            <source>复制</source>
            <translation>Copy</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>已复制</source>
            <translation>Copied</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AboutInfo</name>
        <message>
            <source>（未取到）</source>
            <translation>(unavailable)</translation>
        </message>
        <message>
            <source>未启用（开发版，许可模块见 M8-T5）</source>
            <translation>Not enabled (development build; licensing is planned in M8-T5)</translation>
        </message>
        <message>
            <source>Quartz 工业视觉  v%1</source>
            <translation>Quartz Machine Vision  v%1</translation>
        </message>
        <message>
            <source>构建：%1 · %2</source>
            <translation>Build: %1 · %2</translation>
        </message>
        <message>
            <source>Qt：%1</source>
            <translation>Qt: %1</translation>
        </message>
        <message>
            <source>HALCON：%1</source>
            <translation>HALCON: %1</translation>
        </message>
        <message>
            <source>许可：%1</source>
            <translation>License: %1</translation>
        </message>
        <message>
            <source>根目录：%1</source>
            <translation>Root folder: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlarmCenter</name>
        <message>
            <source>工位 %1</source>
            <translation>Station %1</translation>
        </message>
        <message>
            <source>连续 NG %1 件</source>
            <translation>%1 NG parts in a row</translation>
        </message>
        <message>
            <source>最近 %1 件良率 %2%（低于 %3%）</source>
            <translation>Yield of the last %1 parts %2% (below %3%)</translation>
        </message>
        <message>
            <source>相机 %1</source>
            <translation>Camera %1</translation>
        </message>
        <message>
            <source>链路断开（第 %1 次重连）</source>
            <translation>Link down (reconnect attempt %1)</translation>
        </message>
        <message>
            <source>链路断开：%1（第 %2 次重连）</source>
            <translation>Link down: %1 (reconnect attempt %2)</translation>
        </message>
        <message>
            <source>看门狗 %1</source>
            <translation>Watchdog %1</translation>
        </message>
        <message>
            <source>线程 %1 ms 无心跳</source>
            <translation>No heartbeat from the thread for %1 ms</translation>
        </message>
        <message>
            <source>触发规则 %1</source>
            <translation>Rule %1 triggered</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::AlarmPanel</name>
        <message>
            <source>全部确认</source>
            <translation>Acknowledge All</translation>
        </message>
        <message>
            <source>时间</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>级别</source>
            <translation>Level</translation>
        </message>
        <message>
            <source>来源</source>
            <translation>Source</translation>
        </message>
        <message>
            <source>内容</source>
            <translation>Message</translation>
        </message>
        <message>
            <source>未确认 %1 条（共 %2 条）</source>
            <translation>%1 unacknowledged (%2 total)</translation>
        </message>
        <message>
            <source>没有报警</source>
            <translation>No alarms</translation>
        </message>
        <message>
            <source>全部已确认（共 %1 条）</source>
            <translation>All acknowledged (%1 total)</translation>
        </message>
        <message>
            <source>错误</source>
            <translation>Error</translation>
        </message>
        <message>
            <source>警告</source>
            <translation>Warning</translation>
        </message>
        <message>
            <source>（×%1，最近件号 %2）</source>
            <translation> (×%1, latest part %2)</translation>
        </message>
        <message>
            <source>（×%1）</source>
            <translation> (×%1)</translation>
        </message>
        <message>
            <source>（件号 %1）</source>
            <translation> (part %1)</translation>
        </message>
        <message>
            <source>已确认 %1</source>
            <translation>Acknowledged %1</translation>
        </message>
        <message>
            <source>确认</source>
            <translation>Acknowledge</translation>
        </message>
        <message>
            <source>点一下确认这条报警</source>
            <translation>Click to acknowledge this alarm</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::BatchRunner</name>
        <message>
            <source>读图失败：%1</source>
            <translation>Failed to read the image: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::BoundLookup</name>
        <message>
            <source>%1/%2 个</source>
            <translation>%1/%2</translation>
        </message>
        <message>
            <source> · 最差 %1</source>
            <translation> · worst %1</translation>
        </message>
        <message>
            <source>启动 / 停止</source>
            <translation>Start / Stop</translation>
        </message>
        <message>
            <source>下一帧</source>
            <translation>Next Frame</translation>
        </message>
        <message>
            <source>确认全部报警</source>
            <translation>Acknowledge All Alarms</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ButtonPanel</name>
        <message>
            <source>（未绑定动作）</source>
            <translation>(no action bound)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CalcRulesTable</name>
        <message>
            <source>规则原文不是合法的 JSON：%1（第 %2 个字符附近）</source>
            <translation>The rules text is not valid JSON: %1 (near character %2)</translation>
        </message>
        <message>
            <source>规则原文要写成 JSON 数组：[ {"name": …, "expr": …}, … ]</source>
            <translation>The rules text must be a JSON array: [ {"name": …, "expr": …}, … ]</translation>
        </message>
        <message>
            <source>第 %1 条规则</source>
            <translation>Rule %1</translation>
        </message>
        <message>
            <source>不是 { … } 对象，表格装不下：在原文里改</source>
            <translation> is not a { … } object and does not fit the table: edit it in the text</translation>
        </message>
        <message>
            <source>的 %1 不是文字，表格装不下：在原文里改</source>
            <translation>'s %1 is not text and does not fit the table: edit it in the text</translation>
        </message>
        <message>
            <source>的级别「%1」只认 NG / Warn：在原文里改</source>
            <translation>'s level "%1" must be NG or Warn: edit it in the text</translation>
        </message>
        <message>
            <source>规则表转不成规则（内部错误）</source>
            <translation>The rules table cannot be turned into rules (internal error)</translation>
        </message>
        <message>
            <source>不适用</source>
            <translation>N/A</translation>
        </message>
        <message>
            <source>提示</source>
            <translation>Warn</translation>
        </message>
        <message>
            <source>规则里没有「%1」这一条</source>
            <translation>No rule named "%1"</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CalibWizard</name>
        <message>
            <source>选模式</source>
            <translation>Choose Mode</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>计算</source>
            <translation>Calculate</translation>
        </message>
        <message>
            <source>校验</source>
            <translation>Verify</translation>
        </message>
        <message>
            <source>保存</source>
            <translation>Save</translation>
        </message>
        <message>
            <source>已知长度 → mm/px</source>
            <translation>Known length → mm/px</translation>
        </message>
        <message>
            <source>像素点 ↔ 机械坐标</source>
            <translation>Pixel points ↔ machine coordinates</translation>
        </message>
        <message>
            <source>多姿态板图 → 内参+畸变</source>
            <translation>Plate images in several poses → intrinsics + distortion</translation>
        </message>
        <message>
            <source>标定向导 · %1</source>
            <translation>Calibration Wizard · %1</translation>
        </message>
        <message>
            <source>上一步</source>
            <translation>Back</translation>
        </message>
        <message>
            <source>下一步</source>
            <translation>Next</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>先点「开始计算」，算成了才能往下走</source>
            <translation>Click "Start Calculation" first; you can go on once it succeeds</translation>
        </message>
        <message>
            <source>比例标定</source>
            <translation>Scale Calibration</translation>
        </message>
        <message>
            <source>最快：量一段已知长度占多少像素。适合镜头正对、畸变可忽略的场合。</source>
            <translation>Fastest: measure how many pixels a known length spans. Suits a lens facing straight on with negligible distortion.</translation>
        </message>
        <message>
            <source>九点标定</source>
            <translation>Nine-Point Calibration</translation>
        </message>
        <message>
            <source>像素点与机械坐标一一对应（至少 3 对，投影模式 4 对）。适合机械手抓取、有视角倾斜的场合。</source>
            <translation>Pixel points matched one to one with machine coordinates (at least 3 pairs, 4 in projective mode). Suits robot picking and tilted views.</translation>
        </message>
        <message>
            <source>标定板标定</source>
            <translation>Calibration Plate</translation>
        </message>
        <message>
            <source>多张不同姿态的标定板图 → 内参与畸变。唯一能纠正镜头畸变与像面倾斜的一条路，精密测量选它。</source>
            <translation>Several calibration plate images in different poses → intrinsics and distortion. The only way to correct lens distortion and image-plane tilt; choose it for precision measurement.</translation>
        </message>
        <message>
            <source>这个工位已有标定：%1（做完本向导会覆盖）</source>
            <translation>This station already has a calibration: %1 (finishing this wizard overwrites it)</translation>
        </message>
        <message>
            <source>在图上点两点</source>
            <translation>Click two points on the image</translation>
        </message>
        <message>
            <source>还没点</source>
            <translation>Not clicked yet</translation>
        </message>
        <message>
            <source>在右图上点已知长度的起点</source>
            <translation>Click the start of the known length on the right image</translation>
        </message>
        <message>
            <source>已知长度</source>
            <translation>Known length</translation>
        </message>
        <message>
            <source>像素长度</source>
            <translation>Pixel length</translation>
        </message>
        <message>
            <source>像素行</source>
            <translation>Pixel row</translation>
        </message>
        <message>
            <source>像素列</source>
            <translation>Pixel col</translation>
        </message>
        <message>
            <source>加一行</source>
            <translation>Add Row</translation>
        </message>
        <message>
            <source>删所选</source>
            <translation>Delete Selected</translation>
        </message>
        <message>
            <source>在图上点：填所选行的像素</source>
            <translation>Click on the image: fill the selected row's pixel</translation>
        </message>
        <message>
            <source>投影模式（视角倾斜时选，≥4 对）</source>
            <translation>Projective mode (for tilted views, ≥4 pairs)</translation>
        </message>
        <message>
            <source>先在表里选一行</source>
            <translation>Select a row in the table first</translation>
        </message>
        <message>
            <source>在右图上点第 %1 行对应的那个点</source>
            <translation>Click the point for row %1 on the right image</translation>
        </message>
        <message>
            <source>选目录…</source>
            <translation>Choose Folder…</translation>
        </message>
        <message>
            <source>0 张</source>
            <translation>0 images</translation>
        </message>
        <message>
            <source>选标定板图集目录</source>
            <translation>Choose Plate Image Folder</translation>
        </message>
        <message>
            <source>%1 张</source>
            <translation>%1 images</translation>
        </message>
        <message>
            <source>多姿态板图</source>
            <translation>Plate images (several poses)</translation>
        </message>
        <message>
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
        <message>
            <source>选板描述文件</source>
            <translation>Choose Plate Description File</translation>
        </message>
        <message>
            <source>标定板 (*.descr *.cpd);;所有文件 (*)</source>
            <translation>Calibration plate (*.descr *.cpd);;All files (*)</translation>
        </message>
        <message>
            <source>板描述文件</source>
            <translation>Plate description file</translation>
        </message>
        <message>
            <source>镜头型号</source>
            <translation>Lens model</translation>
        </message>
        <message>
            <source>焦距（投影型号）</source>
            <translation>Focal length (projective models)</translation>
        </message>
        <message>
            <source>放大倍率（远心型号）</source>
            <translation>Magnification (telecentric models)</translation>
        </message>
        <message>
            <source>像元尺寸</source>
            <translation>Pixel size</translation>
        </message>
        <message>
            <source>哪一张当工件平面（第几张）</source>
            <translation>Which image is the work plane (index)</translation>
        </message>
        <message>
            <source>世界原点相对板原点 X</source>
            <translation>World origin relative to plate origin X</translation>
        </message>
        <message>
            <source>世界原点相对板原点 Y</source>
            <translation>World origin relative to plate origin Y</translation>
        </message>
        <message>
            <source>开始计算</source>
            <translation>Start Calculation</translation>
        </message>
        <message>
            <source>留出法校验（标定板：拿没参与解算的图去量）</source>
            <translation>Hold-out verification (plate: measure with images not used in the solve)</translation>
        </message>
        <message>
            <source>实物校验：在图上点一段已知长度的两端</source>
            <translation>Physical verification: click both ends of a known length on the image</translation>
        </message>
        <message>
            <source>标称长度</source>
            <translation>Nominal length</translation>
        </message>
        <message>
            <source>将写入 recipes/%1，并写进方案里工位「%2」的标定字段。
保存后重装工位使之生效（标定不是热更新对象）。

%3</source>
            <translation>Will write recipes/%1 and the calibration field of station "%2" in the recipe.
Reload the station after saving for it to take effect (calibration is not hot-updated).

%3</translation>
        </message>
        <message>
            <source>第 %1 步 / %2：%3</source>
            <translation>Step %1 / %2: %3</translation>
        </message>
        <message>
            <source>保存并应用</source>
            <translation>Save and Apply</translation>
        </message>
        <message>
            <source>这个工位现在没有画面，像素点只能手填（先让工位出一帧再开向导可在图上点）</source>
            <translation>This station has no image right now, so pixel points can only be typed in (let the station produce a frame before opening the wizard to click on the image)</translation>
        </message>
        <message>
            <source>像素长度还是 0：在图上点两点，或直接填</source>
            <translation>The pixel length is still 0: click two points on the image, or type it in</translation>
        </message>
        <message>
            <source>第 %1 行有不是数字的格子</source>
            <translation>Row %1 has a cell that is not a number</translation>
        </message>
        <message>
            <source>标定板至少要 3 张图（现在 %1 张）</source>
            <translation>A calibration plate needs at least 3 images (now %1)</translation>
        </message>
        <message>
            <source>「哪一张当工件平面」超出了图的张数</source>
            <translation>"Which image is the work plane" is beyond the number of images</translation>
        </message>
        <message>
            <source>第 %1 行像素已填 (%2, %3)；选下一行再点</source>
            <translation>Pixel of row %1 filled (%2, %3); select the next row and click again</translation>
        </message>
        <message>
            <source>再点终点</source>
            <translation>Now click the end point</translation>
        </message>
        <message>
            <source>正在计算…</source>
            <translation>Calculating…</translation>
        </message>
        <message>
            <source>失败：%1</source>
            <translation>Failed: %1</translation>
        </message>
        <message>
            <source>算成了，下一步可以校验，或直接去保存</source>
            <translation>Done; next you can verify, or go straight to saving</translation>
        </message>
        <message>
            <source>留出法只对标定板模式有意义</source>
            <translation>Hold-out verification only makes sense in plate mode</translation>
        </message>
        <message>
            <source>留出法至少要 4 张图（3 张解、1 张量）</source>
            <translation>Hold-out verification needs at least 4 images (3 to solve, 1 to measure)</translation>
        </message>
        <message>
            <source>读图失败：%1</source>
            <translation>Failed to read the image: %1</translation>
        </message>
        <message>
            <source>留出法失败：%1</source>
            <translation>Hold-out verification failed: %1</translation>
        </message>
        <message>
            <source>留出法：%1 张解、%2 张量（%3 点）——拟合残差 RMS %4 px；留出集 RMS %5 px / 最大 %6 px，RMS %7 mm / 最大 %8 mm。留出集那个数才是精度；两者差得越远过拟合越重</source>
            <translation>Hold-out: %1 images to solve, %2 to measure (%3 points) — fit residual RMS %4 px; hold-out RMS %5 px / max %6 px, RMS %7 mm / max %8 mm. The hold-out number is the real accuracy; the further apart the two are, the stronger the overfitting</translation>
        </message>
        <message>
            <source>先在第 ③ 步算出标定</source>
            <translation>Calculate the calibration in step ③ first</translation>
        </message>
        <message>
            <source>实物校验失败：%1</source>
            <translation>Physical verification failed: %1</translation>
        </message>
        <message>
            <source>实物校验：标称 %1 mm，实测 %2 mm，偏差 %3 mm（%4%）</source>
            <translation>Physical verification: nominal %1 mm, measured %2 mm, deviation %3 mm (%4%)</translation>
        </message>
        <message>
            <source>还没算出标定，回第 ③ 步</source>
            <translation>No calibration calculated yet; go back to step ③</translation>
        </message>
        <message>
            <source>写文件失败：%1</source>
            <translation>Failed to write file: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CalibWizardLogic</name>
        <message>
            <source>模式：%1</source>
            <translation>Mode: %1</translation>
        </message>
        <message>
            <source>比例：%1 mm/px（%2 µm/px）%3</source>
            <translation>Scale: %1 mm/px (%2 µm/px)%3</translation>
        </message>
        <message>
            <source>，含畸变校正</source>
            <translation>, with distortion correction</translation>
        </message>
        <message>
            <source>残差（%1 点）：RMS %2 px / 最大 %3 px；RMS %4 mm / 最大 %5 mm</source>
            <translation>Residual (%1 points): RMS %2 px / max %3 px; RMS %4 mm / max %5 mm</translation>
        </message>
        <message>
            <source>残差：无（比例标定只有一个数，没有可比对的点）</source>
            <translation>Residual: none (scale calibration has a single number, no points to compare)</translation>
        </message>
        <message>
            <source>检出标定板：%1 张；HALCON 重投影误差 %2 px（经验值：离 0.1 px 越远越不可信）</source>
            <translation>Plates detected: %1 images; HALCON reprojection error %2 px (rule of thumb: the further from 0.1 px, the less trustworthy)</translation>
        </message>
        <message>
            <source>没检出标定板的图（第几张）：%1</source>
            <translation>Images without a detected plate (index): %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>质量：%1%2</source>
            <translation>Quality: %1%2</translation>
        </message>
        <message>
            <source>可用。</source>
            <translation>usable. </translation>
        </message>
        <message>
            <source>不建议使用。</source>
            <translation>not recommended. </translation>
        </message>
        <message>
            <source>  建议：%1</source>
            <translation>  Advice: %1</translation>
        </message>
        <message>
            <source>没有输出表</source>
            <translation>No output table</translation>
        </message>
        <message>
            <source>已知长度要大于 0 mm</source>
            <translation>The known length must be greater than 0 mm</translation>
        </message>
        <message>
            <source>像素长度要大于 0（在图上点两点，或直接填）</source>
            <translation>The pixel length must be greater than 0 (click two points on the image, or type it in)</translation>
        </message>
        <message>
            <source>%1至少要 %2 对点（现在 %3 对）</source>
            <translation>%1 needs at least %2 point pairs (now %3)</translation>
        </message>
        <message>
            <source>投影模式</source>
            <translation>Projective mode</translation>
        </message>
        <message>
            <source>仿射模式</source>
            <translation>Affine mode</translation>
        </message>
        <message>
            <source>标定板至少要 3 张不同姿态的图（现在 %1 张）</source>
            <translation>A calibration plate needs at least 3 images in different poses (now %1)</translation>
        </message>
        <message>
            <source>没选板描述文件（.descr / .cpd）</source>
            <translation>No plate description file chosen (.descr / .cpd)</translation>
        </message>
        <message>
            <source>板描述文件不存在：%1</source>
            <translation>Plate description file not found: %1</translation>
        </message>
        <message>
            <source>读图失败：%1（%2）</source>
            <translation>Failed to read the image: %1 (%2)</translation>
        </message>
        <message>
            <source>标定板求解失败</source>
            <translation>Calibration plate solve failed</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::Capability</name>
        <message>
            <source>切换方案</source>
            <translation>Switch Recipe</translation>
        </message>
        <message>
            <source>增删配方</source>
            <translation>Manage Recipes</translation>
        </message>
        <message>
            <source>确认报警</source>
            <translation>Acknowledge Alarms</translation>
        </message>
        <message>
            <source>进入调机</source>
            <translation>Enter Setup</translation>
        </message>
        <message>
            <source>编辑流程</source>
            <translation>Edit Flow</translation>
        </message>
        <message>
            <source>修改参数</source>
            <translation>Change Parameters</translation>
        </message>
        <message>
            <source>修改界面布局</source>
            <translation>Edit Layout</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>Calibrate</translation>
        </message>
        <message>
            <source>系统设置</source>
            <translation>System Settings</translation>
        </message>
        <message>
            <source>用户管理</source>
            <translation>Manage Users</translation>
        </message>
        <message>
            <source>设备设置</source>
            <translation>Device Settings</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CavityPage</name>
        <message>
            <source>先行后列</source>
            <translation>Row first</translation>
        </message>
        <message>
            <source>先列后行</source>
            <translation>Column first</translation>
        </message>
        <message>
            <source>左上起</source>
            <translation>From top left</translation>
        </message>
        <message>
            <source>右上起</source>
            <translation>From top right</translation>
        </message>
        <message>
            <source>左下起</source>
            <translation>From bottom left</translation>
        </message>
        <message>
            <source>右下起</source>
            <translation>From bottom right</translation>
        </message>
        <message>
            <source>用上次建模的那张参考图，把整盘的件都找出来当穴位（参考图就是参考系，不用反投影）。参考图不是整盘的图时（合成模型 / 装模板来的）会找不到几个——改用当前工作图</source>
            <translation>Use the reference image from the last model build and find every part on the tray as a cavity (the reference image is the reference frame; no back-projection). If the reference image is not a full-tray image (synthetic model / loaded template), few parts will be found — use the current working image instead</translation>
        </message>
        <message>
            <source>这个节点还没建过模（没有参考图）：先到「建模」页建模，或在当前工作图上示教</source>
            <translation>This node has no model yet (no reference image): build one on the "Model" page first, or teach on the current working image</translation>
        </message>
        <message>
            <source>穴位坐标相对本节点的输入基准：上游接了定位时穴位随料盘一起走，没接时固定在图上。示教后查找个数自动设为穴位数 + 1（多放的件才查得出）</source>
            <translation>Cavity coordinates are relative to this node's input base: with an upstream locator the cavities move with the tray; without one they stay fixed on the image. After teaching, the find count is set to cavities + 1 (so an extra part can be caught)</translation>
        </message>
        <message>
            <source>在参考图上示教</source>
            <translation>Teach on Reference Image</translation>
        </message>
        <message>
            <source>在当前工作图上示教</source>
            <translation>Teach on Current Image</translation>
        </message>
        <message>
            <source>把流程跑到本节点、找出当前工作图上的全部件当穴位；有上游定位时按这一刻的输入基准换回参考系</source>
            <translation>Run the flow to this node and take every part found on the current working image as a cavity; with an upstream locator, positions are mapped back to the reference frame using the current input base</translation>
        </message>
        <message>
            <source>模型改过，穴位是按旧模型示教的——核对一下，或按新模型重新归位</source>
            <translation>The model has changed and the cavities were taught with the old model — check them, or realign them with the new model</translation>
        </message>
        <message>
            <source>按新模型重新归位</source>
            <translation>Realign with New Model</translation>
        </message>
        <message>
            <source>在当前工作图上用新模型找全部件，每个穴换成离它最近的件（容差内）；编号不动，附近没找到件的穴留在原处</source>
            <translation>Find all parts on the current working image with the new model and move each cavity to the nearest part (within tolerance); numbers stay the same, and cavities with no part nearby stay where they are</translation>
        </message>
        <message>
            <source>编号</source>
            <translation>Numbering</translation>
        </message>
        <message>
            <source>重新编号</source>
            <translation>Renumber</translation>
        </message>
        <message>
            <source>按左边选的方式给现有穴位重新排号（行差小于半个间距的算同一行）。穴位号进 SPC 与记录，产线跑过之后慎改</source>
            <translation>Renumber the existing cavities in the order chosen on the left (positions less than half a spacing apart count as the same row). Cavity numbers go into SPC and records; change them with care once the line has run</translation>
        </message>
        <message>
            <source>号</source>
            <translation>No.</translation>
        </message>
        <message>
            <source>行</source>
            <translation>Row</translation>
        </message>
        <message>
            <source>列</source>
            <translation>Col</translation>
        </message>
        <message>
            <source>删除选中</source>
            <translation>Delete Selected</translation>
        </message>
        <message>
            <source>删掉表里选中的穴；后面的号往前补</source>
            <translation>Delete the cavities selected in the table; later numbers move up</translation>
        </message>
        <message>
            <source>清空穴位</source>
            <translation>Clear Cavities</translation>
        </message>
        <message>
            <source>回到按找到的个数判（不分穴位）；查找个数不动</source>
            <translation>Go back to judging by the number found (no cavities); the find count is left alone</translation>
        </message>
        <message>
            <source>补上这次找到的新件</source>
            <translation>Add Newly Found Parts</translation>
        </message>
        <message>
            <source>在当前工作图上找全部件，不在任何已有穴上的补成新穴，号接在最后（已有的号不动）</source>
            <translation>Find all parts on the current working image; parts not on any existing cavity become new cavities numbered after the last (existing numbers stay)</translation>
        </message>
        <message>
            <source>加一个穴</source>
            <translation>Add a Cavity</translation>
        </message>
        <message>
            <source>按参考系坐标加一个穴，号接在最后；离已有的穴比容差还近时拒绝（两个穴会抢同一个件）</source>
            <translation>Add a cavity at reference-frame coordinates, numbered after the last; refused if it is closer than the tolerance to an existing cavity (the two would compete for the same part)</translation>
        </message>
        <message>
            <source>容差</source>
            <translation>Tolerance</translation>
        </message>
        <message>
            <source>自动</source>
            <translation>Auto</translation>
        </message>
        <message>
            <source>件离穴位多远还算在这个穴上（参考系像素）。0 = 自动 = 相邻穴最小间距的一半</source>
            <translation>How far a part can be from a cavity and still count for it (reference-frame pixels). 0 = auto = half the smallest spacing between neighbouring cavities</translation>
        </message>
        <message>
            <source>核对</source>
            <translation>Verify</translation>
        </message>
        <message>
            <source>在当前工作图上运行到本节点：几个穴有料、几个穴位外</source>
            <translation>Run to this node on the current working image: how many cavities are occupied and how many parts are outside cavities</translation>
        </message>
        <message>
            <source>还没示教穴位：本节点按找到的个数判</source>
            <translation>No cavities taught: this node judges by the number found</translation>
        </message>
        <message>
            <source>%1 个穴——点「核对」在当前工作图上跑一次</source>
            <translation>%1 cavities — click "Verify" to run once on the current working image</translation>
        </message>
        <message>
            <source>「%1」不是数——%2 号穴没改</source>
            <translation>"%1" is not a number — cavity %2 not changed</translation>
        </message>
        <message>
            <source>改了 %1 号穴的位置</source>
            <translation>Moved cavity %1</translation>
        </message>
        <message>
            <source>先在表里选中要删的穴</source>
            <translation>Select the cavities to delete in the table first</translation>
        </message>
        <message>
            <source>删了 %1 号穴（后面的号往前补）</source>
            <translation>Deleted cavity %1 (later numbers moved up)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>清空 %1 个穴位后，本节点回到按找到的个数判（不分穴位、不判空穴）。确定？</source>
            <translation>After clearing %1 cavities, this node goes back to judging by the number found (no cavities, no empty-cavity check). Continue?</translation>
        </message>
        <message>
            <source>清空了穴位：回到按找到的个数判</source>
            <translation>Cavities cleared: judging by the number found</translation>
        </message>
        <message>
            <source>(%1, %2) 离已有的穴不到 %3 px——两个穴会抢同一个件，没加</source>
            <translation>(%1, %2) is less than %3 px from an existing cavity — the two would compete for the same part; not added</translation>
        </message>
        <message>
            <source>加了 %1 号穴</source>
            <translation>Added cavity %1</translation>
        </message>
        <message>
            <source>按「%1 · %2」重新编号</source>
            <translation>Renumbered by "%1 · %2"</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CavityTeach</name>
        <message>
            <source>%1 个穴 %2 个有料，%3 个穴位外</source>
            <translation>%1 cavities: %2 occupied, %3 outside cavities</translation>
        </message>
        <message>
            <source>（空：%1 号）</source>
            <translation> (empty: %1)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>自动：相邻穴最小间距的一半 = %1 px</source>
            <translation>Auto: half the smallest spacing between neighbouring cavities = %1 px</translation>
        </message>
        <message>
            <source>自动：示教后按相邻穴最小间距的一半算</source>
            <translation>Auto: after teaching, half the smallest spacing between neighbouring cavities</translation>
        </message>
        <message>
            <source>自动：只有一个穴时按模型区短边的一半</source>
            <translation>Auto: with only one cavity, half the short side of the model region</translation>
        </message>
        <message>
            <source>容差 %1 px 大于相邻穴间距的一半（%2），会按 %2 算——再大邻穴的件就会被吸进来</source>
            <translation>Tolerance %1 px is more than half the spacing between neighbouring cavities (%2) and will be used as %2 — any larger and parts of the neighbouring cavity would be pulled in</translation>
        </message>
        <message>
            <source>容差 %1 px（自动会是 %2）</source>
            <translation>Tolerance %1 px (auto would be %2)</translation>
        </message>
        <message>
            <source>容差 %1 px</source>
            <translation>Tolerance %1 px</translation>
        </message>
        <message>
            <source>参考图上没找到件——参考图不是整盘的图：改用当前工作图示教</source>
            <translation>No parts found on the reference image — it is not a full-tray image: teach on the current working image instead</translation>
        </message>
        <message>
            <source>当前工作图上没找到件——先把整盘的图换进来（换图… / 抓当前帧）再示教</source>
            <translation>No parts found on the current working image — first bring in a full-tray image (Change Image… / Grab Current Frame), then teach</translation>
        </message>
        <message>
            <source>参考图上只找到 %1 个——参考图不是整盘的图（合成模型 / 装模板来的），示教不了穴位：改用当前工作图示教</source>
            <translation>Only %1 found on the reference image — it is not a full-tray image (synthetic model / loaded template) and cannot be used to teach cavities: teach on the current working image instead</translation>
        </message>
        <message>
            <source>示教了 %1 个穴</source>
            <translation>Taught %1 cavities</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ChangePasswordDialog</name>
        <message>
            <source>修改口令</source>
            <translation>Change Password</translation>
        </message>
        <message>
            <source>账户：%1</source>
            <translation>Account: %1</translation>
        </message>
        <message>
            <source>新口令</source>
            <translation>New password</translation>
        </message>
        <message>
            <source>再输一次</source>
            <translation>Enter again</translation>
        </message>
        <message>
            <source>至少 %1 位，不能与用户名相同</source>
            <translation>At least %1 characters, not the same as the user name</translation>
        </message>
        <message>
            <source>修改</source>
            <translation>Change</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CheckItemRows</name>
        <message>
            <source>提示</source>
            <translation>Warn</translation>
        </message>
        <message>
            <source>%1（%2 个全部合格）</source>
            <translation>%1 (all %2 OK)</translation>
        </message>
        <message>
            <source>%1（其余 %2 个合格）</source>
            <translation>%1 (other %2 OK)</translation>
        </message>
        <message>
            <source>%1（%2 个）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>%1%2 OK，%3 个提示</source>
            <translation>%1 %2 OK, %3 warn</translation>
        </message>
        <message>
            <source>%1%2 个提示</source>
            <translation>%1 %2 warn</translation>
        </message>
        <message>
            <source>%1最差 %2 %3 NG</source>
            <translation>%1 worst %2 %3 NG</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>没量出来：%1</source>
            <translation>Not measured: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>同一原因收进本行：%1</source>
            <translation>Same cause, merged into this row: %1</translation>
        </message>
        <message>
            <source>说明</source>
            <translation>Note</translation>
        </message>
        <message>
            <source>：</source>
            <translation>: </translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>未判</source>
            <translation>Not judged</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::CheckItemTable</name>
        <message>
            <source>序号</source>
            <translation>No.</translation>
        </message>
        <message>
            <source>检查项</source>
            <translation>Check item</translation>
        </message>
        <message>
            <source>实测</source>
            <translation>Measured</translation>
        </message>
        <message>
            <source>合格范围</source>
            <translation>Range</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Verdict</translation>
        </message>
        <message>
            <source>：</source>
            <translation>: </translation>
        </message>
        <message>
            <source>双击改这一项的上下限（需工程师权限）</source>
            <translation>Double-click to edit this item's limits (engineer permission required)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::DeviceFeatureModel</name>
        <message>
            <source>曝光时间（µs）</source>
            <translation>Exposure time (µs)</translation>
        </message>
        <message>
            <source>增益</source>
            <translation>Gain</translation>
        </message>
        <message>
            <source>采集帧率</source>
            <translation>Frame rate</translation>
        </message>
        <message>
            <source>像素格式</source>
            <translation>Pixel format</translation>
        </message>
        <message>
            <source>宽</source>
            <translation>Width</translation>
        </message>
        <message>
            <source>高</source>
            <translation>Height</translation>
        </message>
        <message>
            <source>水平偏移</source>
            <translation>Offset X</translation>
        </message>
        <message>
            <source>垂直偏移</source>
            <translation>Offset Y</translation>
        </message>
        <message>
            <source>网络包大小</source>
            <translation>Packet size</translation>
        </message>
        <message>
            <source>「%1」不是数</source>
            <translation>"%1" is not a number</translation>
        </message>
        <message>
            <source>按相机允许的范围 / 步长改成 %1</source>
            <translation>Adjusted to %1 to fit the camera's allowed range / step</translation>
        </message>
        <message>
            <source>只能选：%1</source>
            <translation>Must be one of: %1</translation>
        </message>
        <message>
            <source>只能是 true / false</source>
            <translation>Must be true / false</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::DeviceWindow</name>
        <message>
            <source>已连接</source>
            <translation>Connected</translation>
        </message>
        <message>
            <source>重连中</source>
            <translation>Reconnecting</translation>
        </message>
        <message>
            <source>离线</source>
            <translation>Offline</translation>
        </message>
        <message>
            <source>未装配</source>
            <translation>Not assembled</translation>
        </message>
        <message>
            <source>写进方案的值</source>
            <translation>Value written to the recipe</translation>
        </message>
        <message>
            <source>，步长 %1</source>
            <translation>, step %1</translation>
        </message>
        <message>
            <source>相机说只读</source>
            <translation>Read-only on the camera</translation>
        </message>
        <message>
            <source>相机没打开或不提供描述：只改方案，下次打开相机生效</source>
            <translation>Camera not open or gives no description: only the recipe is changed; takes effect next time the camera opens</translation>
        </message>
        <message>
            <source>结构参数：改了要重建相机</source>
            <translation>Structural parameter: the camera must be rebuilt after a change</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>连续</source>
            <translation>Continuous</translation>
        </message>
        <message>
            <source>软触发</source>
            <translation>Software trigger</translation>
        </message>
        <message>
            <source>硬触发</source>
            <translation>Hardware trigger</translation>
        </message>
        <message>
            <source>通信（未接上）</source>
            <translation>Comm (not connected yet)</translation>
        </message>
        <message>
            <source>IO 触发</source>
            <translation>IO trigger</translation>
        </message>
        <message>
            <source>（方案里没有）</source>
            <translation> (not in the recipe)</translation>
        </message>
        <message>
            <source>不接</source>
            <translation>Not wired</translation>
        </message>
        <message>
            <source>设备</source>
            <translation>Devices</translation>
        </message>
        <message>
            <source>相机</source>
            <translation>Camera</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>方案里的相机</source>
            <translation>Cameras in the Recipe</translation>
        </message>
        <message>
            <source>发现的相机（插件枚举）</source>
            <translation>Found Cameras (plugin enumeration)</translation>
        </message>
        <message>
            <source>刷新</source>
            <translation>Refresh</translation>
        </message>
        <message>
            <source>加入方案</source>
            <translation>Add to Recipe</translation>
        </message>
        <message>
            <source>开始预览</source>
            <translation>Start Preview</translation>
        </message>
        <message>
            <source>相机脱离触发自由出图，看对焦、看曝光；预览期间这台相机的检测暂停</source>
            <translation>The camera runs free of triggers so you can check focus and exposure; inspection on this camera pauses during the preview</translation>
        </message>
        <message>
            <source>参数</source>
            <translation>Parameters</translation>
        </message>
        <message>
            <source>方案值</source>
            <translation>Recipe value</translation>
        </message>
        <message>
            <source>相机当前</source>
            <translation>Camera now</translation>
        </message>
        <message>
            <source>新值</source>
            <translation>New value</translation>
        </message>
        <message>
            <source>说明</source>
            <translation>Note</translation>
        </message>
        <message>
            <source>读取相机</source>
            <translation>Read Camera</translation>
        </message>
        <message>
            <source>应用</source>
            <translation>Apply</translation>
        </message>
        <message>
            <source>模拟（缺省）</source>
            <translation>Simulated (default)</translation>
        </message>
        <message>
            <source>模拟</source>
            <translation>Simulated</translation>
        </message>
        <message>
            <source>（这里不能枚举相机）</source>
            <translation>(cameras cannot be enumerated here)</translation>
        </message>
        <message>
            <source>（已在方案：%1）</source>
            <translation> (already in the recipe: %1)</translation>
        </message>
        <message>
            <source>（没发现相机：看网线、网口地址与相机是否被别的程序占着）</source>
            <translation>(no camera found: check the cable, the network port address, and whether another program is holding the camera)</translation>
        </message>
        <message>
            <source>先在左栏选一台相机</source>
            <translation>Select a camera in the left column first</translation>
        </message>
        <message>
            <source>只读：改参要「设备设置」权限</source>
            <translation>Read-only: changing parameters needs the "Device Settings" permission</translation>
        </message>
        <message>
            <source>需要「设备设置」权限</source>
            <translation>Needs the "Device Settings" permission</translation>
        </message>
        <message>
            <source>相机 %1 没写进方案（是缺省模拟相机）：先从「发现的相机」加入方案，再改参数</source>
            <translation>Camera %1 is not written into the recipe (it is the default simulated camera): first add one from "Found Cameras" to the recipe, then change parameters</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>没有改动</source>
            <translation>No changes</translation>
        </message>
        <message>
            <source>已应用 %1 项（写进方案，关窗 / 换型时存盘）</source>
            <translation>Applied %1 items (written to the recipe; saved on window close / changeover)</translation>
        </message>
        <message>
            <source>没写进去：%1</source>
            <translation>Not written: %1</translation>
        </message>
        <message>
            <source>改了结构参数（%1）：要重建相机才能生效。</source>
            <translation>Structural parameters changed (%1): the camera must be rebuilt for them to take effect.</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>已重建</source>
            <translation>Rebuilt</translation>
        </message>
        <message>
            <source>结构参数下次重建（重启、换型或在这里再点应用）时生效</source>
            <translation>Structural parameters take effect at the next rebuild (restart, changeover, or clicking Apply here again)</translation>
        </message>
        <message>
            <source>先在「发现的相机」里选一台还没在方案里的</source>
            <translation>First select a camera in "Found Cameras" that is not in the recipe yet</translation>
        </message>
        <message>
            <source>已加入方案，名为 %1：到「工位」页把它绑到工位、应用并重建后生效</source>
            <translation>Added to the recipe as %1: bind it to a station on the "Station" page, apply and rebuild for it to take effect</translation>
        </message>
        <message>
            <source>进预览失败：%1</source>
            <translation>Could not enter preview: %1</translation>
        </message>
        <message>
            <source>这里不能预览</source>
            <translation>Preview is not available here</translation>
        </message>
        <message>
            <source>停止预览</source>
            <translation>Stop Preview</translation>
        </message>
        <message>
            <source>预览中：相机脱离触发自由出图，这台相机的检测暂停</source>
            <translation>Previewing: the camera runs free of triggers and inspection on this camera is paused</translation>
        </message>
        <message>
            <source>预览中 · %1 × %2</source>
            <translation>Previewing · %1 × %2</translation>
        </message>
        <message>
            <source>退预览时恢复检测失败：%1</source>
            <translation>Failed to resume inspection when leaving preview: %1</translation>
        </message>
        <message>
            <source>预览已停</source>
            <translation>Preview stopped</translation>
        </message>
        <message>
            <source>预览已结束（方案重装配或停机了）</source>
            <translation>Preview ended (the recipe was reassembled or the line stopped)</translation>
        </message>
        <message>
            <source>每个工位用哪台相机、怎么触发。一台相机被几个工位共用时，它们的触发必须一致（相机只有一份触发设置）。应用前先检查能不能装配，过了才写进方案；要重建工位才生效。IO 触发：选 IO 设备、输入线与沿；结果输出：每条记录按 OK / NG 在对应线上打一个脉冲（不接 = 不打）。</source>
            <translation>Which camera each station uses and how it is triggered. When several stations share one camera their triggers must match (the camera has only one trigger setting). Before applying, the assembly is checked first and only then written to the recipe; stations must be rebuilt for it to take effect. IO trigger: choose the IO device, input line and edge; result output: each record pulses the OK / NG line (not wired = no pulse).</translation>
        </message>
        <message>
            <source>触发</source>
            <translation>Trigger</translation>
        </message>
        <message>
            <source>触发线</source>
            <translation>Trigger line</translation>
        </message>
        <message>
            <source>边沿</source>
            <translation>Edge</translation>
        </message>
        <message>
            <source>延时 µs</source>
            <translation>Delay µs</translation>
        </message>
        <message>
            <source>超时 ms</source>
            <translation>Timeout ms</translation>
        </message>
        <message>
            <source>IO 设备</source>
            <translation>IO device</translation>
        </message>
        <message>
            <source>输入线</source>
            <translation>Input line</translation>
        </message>
        <message>
            <source>输入沿</source>
            <translation>Input edge</translation>
        </message>
        <message>
            <source>结果输出</source>
            <translation>Result output</translation>
        </message>
        <message>
            <source>OK 线</source>
            <translation>OK line</translation>
        </message>
        <message>
            <source>NG 线</source>
            <translation>NG line</translation>
        </message>
        <message>
            <source>脉冲 ms</source>
            <translation>Pulse ms</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>上升沿</source>
            <translation>Rising edge</translation>
        </message>
        <message>
            <source>下降沿</source>
            <translation>Falling edge</translation>
        </message>
        <message>
            <source>（不出）</source>
            <translation>(no output)</translation>
        </message>
        <message>
            <source>从机工位：本机不装配，只读</source>
            <translation>Slave station: not assembled on this machine; read-only</translation>
        </message>
        <message>
            <source>图像来源是文件 / 文件夹：不开相机，不能硬触发</source>
            <translation>The image source is a file / folder: no camera is opened, so no hardware trigger</translation>
        </message>
        <message>
            <source>多帧采集 %1 步（步骤在方案 capture 段里配）</source>
            <translation>Multi-frame capture, %1 steps (steps are set in the recipe's capture section)</translation>
        </message>
        <message>
            <source>只读：改工位的相机与触发要「设备设置」权限</source>
            <translation>Read-only: changing a station's camera and trigger needs the "Device Settings" permission</translation>
        </message>
        <message>
            <source>没应用（方案没动）：%1</source>
            <translation>Not applied (recipe unchanged): %1</translation>
        </message>
        <message>
            <source>改了 %1 项工位设置：要重建工位才能生效。</source>
            <translation>Changed %1 station settings: stations must be rebuilt for them to take effect.</translation>
        </message>
        <message>
            <source>已应用 %1 项并重建</source>
            <translation>Applied %1 items and rebuilt</translation>
        </message>
        <message>
            <source>已应用 %1 项（写进方案）；下次重建（重启、换型或在这里再点应用）时生效</source>
            <translation>Applied %1 items (written to the recipe); they take effect at the next rebuild (restart, changeover, or clicking Apply here again)</translation>
        </message>
        <message>
            <source>方案里的 IO 设备</source>
            <translation>IO Devices in the Recipe</translation>
        </message>
        <message>
            <source>IO 设备在方案的 io 段里配。这里看各路输入、点按钮开关输出、调光源亮度。手动输出和产线的结果信号 / 塔灯用的是同一路，产线在跑时慎用；手动写入都记审计。</source>
            <translation>IO devices are set in the recipe's io section. Here you can watch the inputs, toggle outputs with the buttons and adjust light brightness. Manual outputs use the same lines as the line's result signals / tower light, so take care while the line runs; every manual write is audited.</translation>
        </message>
        <message>
            <source>？</source>
            <translation>?</translation>
        </message>
        <message>
            <source>方案里没有 IO 设备（在方案的 io.devices 里配）</source>
            <translation>No IO devices in the recipe (set them in the recipe's io.devices)</translation>
        </message>
        <message>
            <source>%1 读不到：%2</source>
            <translation>%1 cannot be read: %2</translation>
        </message>
        <message>
            <source>没接 IO 钩子</source>
            <translation>IO hook not connected</translation>
        </message>
        <message>
            <source>输入（%1 路）</source>
            <translation>Inputs (%1)</translation>
        </message>
        <message>
            <source>输出（%1 路；点一下开 / 关）</source>
            <translation>Outputs (%1; click to turn on / off)</translation>
        </message>
        <message>
            <source>光源（%1 路；亮度 0–1000）</source>
            <translation>Lights (%1; brightness 0–1000)</translation>
        </message>
        <message>
            <source>通道 %1</source>
            <translation>Channel %1</translation>
        </message>
        <message>
            <source>设</source>
            <translation>Set</translation>
        </message>
        <message>
            <source>只读：开关输出、调光源要「设备设置」权限</source>
            <translation>Read-only: toggling outputs and adjusting lights needs the "Device Settings" permission</translation>
        </message>
        <message>
            <source>%1 · %2 · 已连接</source>
            <translation>%1 · %2 · connected</translation>
        </message>
        <message>
            <source>%1 · %2 · 断开了</source>
            <translation>%1 · %2 · disconnected</translation>
        </message>
        <message>
            <source>输出 %1 没写进：%2</source>
            <translation>Output %1 not written: %2</translation>
        </message>
        <message>
            <source>输出 %1 已开</source>
            <translation>Output %1 turned on</translation>
        </message>
        <message>
            <source>输出 %1 已关</source>
            <translation>Output %1 turned off</translation>
        </message>
        <message>
            <source>光源通道 %1 没设上：%2</source>
            <translation>Light channel %1 not set: %2</translation>
        </message>
        <message>
            <source>光源通道 %1 设为 %2</source>
            <translation>Light channel %1 set to %2</translation>
        </message>
        <message>
            <source>重建</source>
            <translation>Rebuild</translation>
        </message>
        <message>
            <source>
现在重建？（产线会停一下）</source>
            <translation>
Rebuild now? (the line will pause briefly)</translation>
        </message>
        <message>
            <source>重建失败</source>
            <translation>Rebuild failed</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::DiagBundle</name>
        <message>
            <source>建不了目录 %1</source>
            <translation>Cannot create folder %1</translation>
        </message>
        <message>
            <source>写不了 %1</source>
            <translation>Cannot write %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::DisabledNodes</name>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>%1 等 %2 个</source>
            <translation>%1 … (%2 in total)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::EditorKeys</name>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>重命名</source>
            <translation>Rename</translation>
        </message>
        <message>
            <source>运行到此</source>
            <translation>Run to Here</translation>
        </message>
        <message>
            <source>只运行本节点</source>
            <translation>Run This Node Only</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>复制节点</source>
            <translation>Copy Nodes</translation>
        </message>
        <message>
            <source>粘贴节点</source>
            <translation>Paste Nodes</translation>
        </message>
        <message>
            <source>撤销</source>
            <translation>Undo</translation>
        </message>
        <message>
            <source>重做</source>
            <translation>Redo</translation>
        </message>
        <message>
            <source>重做（另一键）</source>
            <translation>Redo (alternate key)</translation>
        </message>
        <message>
            <source>全选</source>
            <translation>Select All</translation>
        </message>
        <message>
            <source>试跑一帧</source>
            <translation>Trial Run</translation>
        </message>
        <message>
            <source>保存</source>
            <translation>Save</translation>
        </message>
        <message>
            <source>试跑</source>
            <translation>Trial Run</translation>
        </message>
        <message>
            <source>下一帧</source>
            <translation>Next Frame</translation>
        </message>
        <message>
            <source>下一帧（另一键）</source>
            <translation>Next Frame (alternate key)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::EditorToolBar</name>
        <message>
            <source>缺省只拦截：试跑时写 PLC、发报文都不真发，只按产线口径校验并显示内容。
打开后，手点的试跑（试跑一帧 / 运行到此 / 只运行本节点）会真的发出去；打开时要再验一次身份</source>
            <translation>By default sends are only intercepted: during trial runs, PLC writes and messages are not really sent; they are only validated the way the line would and shown.
When on, trial runs you start by hand (Trial Run / Run to Here / Run This Node Only) really send; turning it on asks for your identity again</translation>
        </message>
        <message>
            <source>Quartz 编辑器</source>
            <translation>Quartz Editor</translation>
        </message>
        <message>
            <source>方案 —</source>
            <translation>Recipe —</translation>
        </message>
        <message>
            <source>添加工具…</source>
            <translation>Add Tool…</translation>
        </message>
        <message>
            <source>按「想做什么」选工具（有没有 / 在哪里 / 多大…），不必知道算子叫什么名</source>
            <translation>Choose a tool by what you want to do (presence / position / size…) without knowing the tool's name</translation>
        </message>
        <message>
            <source>试跑一帧</source>
            <translation>Trial Run</translation>
        </message>
        <message>
            <source>用当前草稿在本地跑一遍（任何触发模式）</source>
            <translation>Run the current draft locally once (any trigger mode)</translation>
        </message>
        <message>
            <source>试跑真发</source>
            <translation>Trial Live Send</translation>
        </message>
        <message>
            <source>应用到运行</source>
            <translation>Apply to Run</translation>
        </message>
        <message>
            <source>保存</source>
            <translation>Save</translation>
        </message>
        <message>
            <source>把当前方案写回它自己的文件</source>
            <translation>Write the current recipe back to its own file</translation>
        </message>
        <message>
            <source>方案 %1</source>
            <translation>Recipe %1</translation>
        </message>
        <message>
            <source>未命名</source>
            <translation>Untitled</translation>
        </message>
        <message>
            <source>试跑一帧（真发）</source>
            <translation>Trial Run (live send)</translation>
        </message>
        <message>
            <source>真发已开 · %1</source>
            <translation>Live send on · %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FieldPicker</name>
        <message>
            <source>（这一个的）</source>
            <translation> (this one's)</translation>
        </message>
        <message>
            <source>（只是排第 1 的）</source>
            <translation> (only the first one)</translation>
        </message>
        <message>
            <source>另有 %1 个多值字段（如「%2」）：先把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大，再来选</source>
            <translation>There are %1 more multi-value fields (such as "%2"): first set this rule's "multi-value mode" to all within limits / take min / take max, then pick</translation>
        </message>
        <message>
            <source>小数</source>
            <translation>Decimal</translation>
        </message>
        <message>
            <source>整数</source>
            <translation>Integer</translation>
        </message>
        <message>
            <source>是否</source>
            <translation>Yes/No</translation>
        </message>
        <message>
            <source>文字</source>
            <translation>Text</translation>
        </message>
        <message>
            <source>检查项</source>
            <translation>Check item</translation>
        </message>
        <message>
            <source>叠加</source>
            <translation>Overlay</translation>
        </message>
        <message>
            <source>多值·位姿</source>
            <translation>Multi · pose</translation>
        </message>
        <message>
            <source>多值</source>
            <translation>Multi</translation>
        </message>
        <message>
            <source>多值·%1</source>
            <translation>Multi · %1</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>没量到</source>
            <translation>Not measured</translation>
        </message>
        <message>
            <source>…等 %1 个</source>
            <translation>…%1 in total</translation>
        </message>
        <message>
            <source>「%1」</source>
            <translation>"%1"</translation>
        </message>
        <message>
            <source>与%1同序：第 i 个是同一个目标（找到几个就几个，没产出时为空）</source>
            <translation>Same order as %1: item i is the same target (as many as were found; empty when nothing is produced)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>（共 %1 个）</source>
            <translation> (%1 in total)</translation>
        </message>
        <message>
            <source>%1%2（共 %3 个）</source>
            <translation>%1%2 (%3 in total)</translation>
        </message>
        <message>
            <source>逐个结果不对外发：本节点在「%1」的逐个检测区里，对外只发工位总结论（每一个的结果在界面、记录库里看）</source>
            <translation>Per-instance results are not sent out: this node is inside the per-instance inspection area of "%1", so only the station's overall verdict is sent (see each instance's result in the UI and the record database)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FieldPickerDialog</name>
        <message>
            <source>选择：%1</source>
            <translation>Select: %1</translation>
        </message>
        <message>
            <source>选一个上游节点</source>
            <translation>Pick an upstream node</translation>
        </message>
        <message>
            <source>勾选要参与的上游节点（可多选）。全勾且原来没指定 = 缺省「全部上游」，以后新连的也算</source>
            <translation>Check the upstream nodes to include (multiple allowed). All checked with nothing specified before = the default "all upstream", which also covers nodes connected later</translation>
        </message>
        <message>
            <source>选一个上游节点的数值输出</source>
            <translation>Pick a numeric output of an upstream node</translation>
        </message>
        <message>
            <source>选一个上游节点的输出，插到模板末尾</source>
            <translation>Pick an output of an upstream node to append to the template</translation>
        </message>
        <message>
            <source>搜节点名 / 字段名</source>
            <translation>Search node / field name</translation>
        </message>
        <message>
            <source>节点</source>
            <translation>Node</translation>
        </message>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>类型</source>
            <translation>Type</translation>
        </message>
        <message>
            <source>试跑值</source>
            <translation>Trial value</translation>
        </message>
        <message>
            <source>上游没有可选的节点：先把这个节点连到要读的节点后面，再来选</source>
            <translation>No upstream node to pick: first connect this node after the node you want to read, then pick</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FirstRunGuide</name>
        <message>
            <source>① 选图像来源</source>
            <translation>① Choose the image source</translation>
        </message>
        <message>
            <source>顶栏点「调机」，左栏第 ② 步「取图」告诉你图从哪来：真相机由方案里的相机段决定；没接相机时可以用一个图片文件夹回放。
想批量看一批图：「系统设置」里指定图集目录，调机态的图集面板能逐张翻、整批跑。</source>
            <translation>Click "Setup" on the top bar; step ② "Image" in the left column tells you where images come from: a real camera is set by the recipe's camera section; without a camera you can replay a folder of images.
To look through a batch of images: set the image set folder in "System Settings"; the image set panel in setup mode pages through them one by one or runs the whole batch.</translation>
        </message>
        <message>
            <source>② 选目的，加工具</source>
            <translation>② Choose a purpose, add tools</translation>
        </message>
        <message>
            <source>顶栏「编辑流程」打开流程编辑器，「添加工具…」按目的选：有没有 / 在哪里 / 多大 / 有没有缺陷 / 读码 / 读字…
不知道该加什么：在目的那一栏点「按这个目的生成骨架」，一键搭出「图像源 → 位置修正 → … → 判定」这条链，再逐个调参。</source>
            <translation>"Edit Flow" on the top bar opens the flow editor; "Add Tool…" picks by purpose: presence / position / size / defects / read codes / read text…
Not sure what to add: in the purpose column click "Build a Skeleton for This Purpose" to build the chain "Image Source → Position Correction → … → Judge" in one go, then tune each node.</translation>
        </message>
        <message>
            <source>③ 试跑，看结果</source>
            <translation>③ Run a trial, see the result</translation>
        </message>
        <message>
            <source>顶栏「启动」让产线跑起来，右栏判定块与检查项表随件刷新；SPC 图看趋势。
调参时开「模板设置」：改一个参数停手半秒就自动「运行到此」，图上立刻看到效果；生产态里工程师还能双击检查项直接改上下限。</source>
            <translation>"Start" on the top bar gets the line running; the verdict block and check item table on the right refresh with each part; the SPC chart shows the trend.
When tuning, open "Template Setup": pause for half a second after changing a parameter and it automatically runs "Run to Here", so you see the effect on the image right away; in run mode engineers can also double-click a check item to change its limits directly.</translation>
        </message>
        <message>
            <source>欢迎使用 Quartz</source>
            <translation>Welcome to Quartz</translation>
        </message>
        <message>
            <source>下次启动不再显示</source>
            <translation>Don't show at next start</translation>
        </message>
        <message>
            <source>上一步</source>
            <translation>Back</translation>
        </message>
        <message>
            <source>下一步</source>
            <translation>Next</translation>
        </message>
        <message>
            <source>跳过</source>
            <translation>Skip</translation>
        </message>
        <message>
            <source>第 %1 / %2 步</source>
            <translation>Step %1 / %2</translation>
        </message>
        <message>
            <source>完成</source>
            <translation>Done</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowCanvas</name>
        <message>
            <source>正在编辑 ROI，已锁定，无法切换选中</source>
            <translation>Editing an ROI; locked, selection cannot change</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定当前节点</source>
            <translation>Editing an ROI; the current node is locked</translation>
        </message>
        <message>
            <source>「%1」要多张输入图，连线不代替配置——请在参数「输入图键」里点「选择…」按顺序指定</source>
            <translation>"%1" needs several input images; a wire does not replace the setting — in the "Input image keys" parameter click "Choose…" and specify them in order</translation>
        </message>
        <message>
            <source>「%1」的输入图已接到 %2</source>
            <translation>Input image of "%1" connected to %2</translation>
        </message>
        <message>
            <source>删除「%1」</source>
            <translation>Delete "%1"</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法删除</source>
            <translation>Editing an ROI; locked, cannot delete</translation>
        </message>
        <message>
            <source>删除 %1 项</source>
            <translation>Delete %1 items</translation>
        </message>
        <message>
            <source>删掉「%1」后，「%2」里引用它的地方悬空了——看卡片右下角的红标，Ctrl+Z 可撤销</source>
            <translation>After deleting "%1", the references to it in "%2" are dangling — see the red badge at the lower right of the card; Ctrl+Z undoes</translation>
        </message>
        <message>
            <source>」「</source>
            <translation>", "</translation>
        </message>
        <message>
            <source>断开 %1 → %2</source>
            <translation>Disconnect %1 → %2</translation>
        </message>
        <message>
            <source>「%1」的输入图改接到 %2</source>
            <translation>Input image of "%1" reconnected to %2</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法重命名</source>
            <translation>Editing an ROI; locked, cannot rename</translation>
        </message>
        <message>
            <source>重命名节点</source>
            <translation>Rename Node</translation>
        </message>
        <message>
            <source>新名字：</source>
            <translation>New name:</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法粘贴参数</source>
            <translation>Editing an ROI; locked, cannot paste parameters</translation>
        </message>
        <message>
            <source>移动 %1 个节点</source>
            <translation>Move %1 nodes</translation>
        </message>
        <message>
            <source>连接 %1 → %2</source>
            <translation>Connect %1 → %2</translation>
        </message>
        <message>
            <source>只运行本节点</source>
            <translation>Run This Node Only</translation>
        </message>
        <message>
            <source>运行到此（含上游）</source>
            <translation>Run to Here (with upstream)</translation>
        </message>
        <message>
            <source>停用本节点</source>
            <translation>Disable This Node</translation>
        </message>
        <message>
            <source>启用本节点</source>
            <translation>Enable This Node</translation>
        </message>
        <message>
            <source>重命名</source>
            <translation>Rename</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>复制参数</source>
            <translation>Copy Parameters</translation>
        </message>
        <message>
            <source>粘贴参数</source>
            <translation>Paste Parameters</translation>
        </message>
        <message>
            <source>复制 %1 个节点</source>
            <translation>Copy %1 Nodes</translation>
        </message>
        <message>
            <source>复制节点</source>
            <translation>Copy Nodes</translation>
        </message>
        <message>
            <source>粘贴节点</source>
            <translation>Paste Nodes</translation>
        </message>
        <message>
            <source>对齐 %1 个节点</source>
            <translation>Align %1 nodes</translation>
        </message>
        <message>
            <source>删除连线</source>
            <translation>Delete Wire</translation>
        </message>
        <message>
            <source>适配全图</source>
            <translation>Fit to View</translation>
        </message>
        <message>
            <source>自动布局</source>
            <translation>Auto Layout</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法自动布局</source>
            <translation>Editing an ROI; locked, cannot auto-layout</translation>
        </message>
        <message>
            <source>先选中要复制的节点</source>
            <translation>Select the nodes to copy first</translation>
        </message>
        <message>
            <source>已复制 %1 个节点（含参数），Ctrl+V 粘贴，跨工位也行</source>
            <translation>Copied %1 nodes (with parameters); Ctrl+V pastes, even into another station</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法粘贴</source>
            <translation>Editing an ROI; locked, cannot paste</translation>
        </message>
        <message>
            <source>剪贴板里没有节点</source>
            <translation>No nodes on the clipboard</translation>
        </message>
        <message>
            <source>剪贴板里的节点数据坏了，没有粘贴</source>
            <translation>The node data on the clipboard is damaged; nothing pasted</translation>
        </message>
        <message>
            <source>已粘贴 %1 个节点：%2</source>
            <translation>Pasted %1 nodes: %2</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法对齐</source>
            <translation>Editing an ROI; locked, cannot align</translation>
        </message>
        <message>
            <source>已经是%1了</source>
            <translation>Nothing to change for "%1"</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法停用/启用节点</source>
            <translation>Editing an ROI; locked, cannot disable / enable nodes</translation>
        </message>
        <message>
            <source>已停用判定「%1」：停用判定时工位每件判不合格——要临时不判某一项，改判定的参与项</source>
            <translation>Disabled judge "%1": with a judge disabled the station judges every part NG — to skip one item temporarily, change the judge's included items</translation>
        </message>
        <message>
            <source>已停用条件「%1」：它后面那一支每件都不跑（记「不适用」）</source>
            <translation>Disabled condition "%1": the branch after it does not run for any part (recorded as "N/A")</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法调整顺序</source>
            <translation>Editing an ROI; locked, cannot reorder</translation>
        </message>
        <message>
            <source>上移「%1」</source>
            <translation>Move "%1" Up</translation>
        </message>
        <message>
            <source>下移「%1」</source>
            <translation>Move "%1" Down</translation>
        </message>
        <message>
            <source>「%1」已移到「%2」之前</source>
            <translation>"%1" moved before "%2"</translation>
        </message>
        <message>
            <source>「%1」已移到「%2」之后</source>
            <translation>"%1" moved after "%2"</translation>
        </message>
        <message>
            <source>，%1 个节点的输入图跟着换了</source>
            <translation>; the input image of %1 nodes changed with it</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowCanvasModel</name>
        <message>
            <source>节点名不能为空</source>
            <translation>The node name cannot be empty</translation>
        </message>
        <message>
            <source>节点 %1 不存在</source>
            <translation>Node %1 does not exist</translation>
        </message>
        <message>
            <source>节点名 %1 已存在</source>
            <translation>Node name %1 already exists</translation>
        </message>
        <message>
            <source>节点 %1 自环</source>
            <translation>Node %1 connects to itself</translation>
        </message>
        <message>
            <source>已有这条连线</source>
            <translation>This wire already exists</translation>
        </message>
        <message>
            <source>连线会成环</source>
            <translation>The wire would create a loop</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowClipboard</name>
        <message>
            <source>剪贴板内容不是节点数据：%1</source>
            <translation>The clipboard does not contain node data: %1</translation>
        </message>
        <message>
            <source>节点缺 name/type</source>
            <translation>A node is missing name/type</translation>
        </message>
        <message>
            <source>边缺 from/to</source>
            <translation>A wire is missing from/to</translation>
        </message>
        <message>
            <source>粘贴 %1 个节点</source>
            <translation>Paste %1 nodes</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowCommands</name>
        <message>
            <source>添加「%1」</source>
            <translation>Add "%1"</translation>
        </message>
        <message>
            <source>删除「%1」</source>
            <translation>Delete "%1"</translation>
        </message>
        <message>
            <source>移动「%1」</source>
            <translation>Move "%1"</translation>
        </message>
        <message>
            <source>连线 %1 → %2</source>
            <translation>Connect %1 → %2</translation>
        </message>
        <message>
            <source>断开 %1 → %2</source>
            <translation>Disconnect %1 → %2</translation>
        </message>
        <message>
            <source>%1 → %2 换成 %3 → %4</source>
            <translation>Replace %1 → %2 with %3 → %4</translation>
        </message>
        <message>
            <source>重命名「%1」→「%2」</source>
            <translation>Rename "%1" → "%2"</translation>
        </message>
        <message>
            <source>粘贴参数到「%1」</source>
            <translation>Paste parameters into "%1"</translation>
        </message>
        <message>
            <source>「%1」读图改为 %2</source>
            <translation>"%1" reads image from %2</translation>
        </message>
        <message>
            <source>启用「%1」</source>
            <translation>Enable "%1"</translation>
        </message>
        <message>
            <source>停用「%1」</source>
            <translation>Disable "%1"</translation>
        </message>
        <message>
            <source>自动布局</source>
            <translation>Auto layout</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowEditController</name>
        <message>
            <source>参数</source>
            <translation>Parameters</translation>
        </message>
        <message>
            <source>结果</source>
            <translation>Results</translation>
        </message>
        <message>
            <source>已添加「%1」，把它连进流程再试跑</source>
            <translation>Added "%1"; connect it into the flow, then run a trial</translation>
        </message>
        <message>
            <source>这台机器装的算子不够搭「%1」的骨架</source>
            <translation>The tools installed on this machine are not enough to build the "%1" skeleton</translation>
        </message>
        <message>
            <source>已按「%1」搭好骨架：%2——逐个点开调参，再「应用到运行」</source>
            <translation>Built the "%1" skeleton: %2 — open each node to tune its parameters, then "Apply to Run"</translation>
        </message>
        <message>
            <source>「%1」还没应用到运行，方案里同名的是另一个节点——先点「应用到运行」再打开设置</source>
            <translation>"%1" is not applied to the run yet, and the node with that name in the recipe is a different one — click "Apply to Run" first, then open the settings</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source> 等 %1 份</source>
            <translation> etc. (%1 in total)</translation>
        </message>
        <message>
            <source>重命名节点</source>
            <translation>Rename Node</translation>
        </message>
        <message>
            <source>还有 %1 份配方存着「%2」的参数、或其中别的节点引用了它：%3。

配方里的参数与引用都按节点名对号，改成「%4」之后它们对不上：切到那些配方时，这个节点按缺省参数跑（界面会提示「本配方尚未设定」），引用它的判定 / 下游找不到它，会判 NG。当前这份配方不受影响。

仍然改名？</source>
            <translation>%1 other recipes store parameters of "%2", or have other nodes referring to it: %3.

Parameters and references in recipes are matched by node name; after renaming to "%4" they will not match: when switching to those recipes, this node runs with default parameters (the UI shows "not set in this recipe"), and judges / downstream nodes referring to it cannot find it and judge NG. The current recipe is not affected.

Rename anyway?</translation>
        </message>
        <message>
            <source>正在编辑 ROI，已锁定，无法撤销/重做</source>
            <translation>Editing an ROI; locked, cannot undo / redo</translation>
        </message>
        <message>
            <source>没有可撤销的操作</source>
            <translation>Nothing to undo</translation>
        </message>
        <message>
            <source>没有可重做的操作</source>
            <translation>Nothing to redo</translation>
        </message>
        <message>
            <source>没有重做「%1」：%2，一项都没写</source>
            <translation>Did not redo "%1": %2; nothing was written</translation>
        </message>
        <message>
            <source>已撤销：%1</source>
            <translation>Undone: %1</translation>
        </message>
        <message>
            <source>已重做：%1</source>
            <translation>Redone: %1</translation>
        </message>
        <message>
            <source>先选中一个节点</source>
            <translation>Select a node first</translation>
        </message>
        <message>
            <source>超时撤防：10 分钟没有真发</source>
            <translation>disarmed after timeout: no live send for 10 minutes</translation>
        </message>
        <message>
            <source>这台机器没有接通试跑真发</source>
            <translation>Trial live send is not connected on this machine</translation>
        </message>
        <message>
            <source>当前身份不能改参数，粘贴没有写入</source>
            <translation>The current user cannot change parameters; the paste was not written</translation>
        </message>
        <message>
            <source>「%1」读的上游与复制来源不同（%2）——整份粘过去会拼出对不上的参数，没有粘贴；要换上游请连线或用「选…」</source>
            <translation>"%1" reads a different upstream than the copy source (%2) — pasting everything would produce parameters that do not fit, so nothing was pasted; to change the upstream, connect a wire or use "Pick…"</translation>
        </message>
        <message>
            <source>没有可粘的参数（文件 / 区域 / 模板类不在节点间搬，节点引用随连线定）</source>
            <translation>No parameters to paste (file / region / template parameters are not moved between nodes; node references follow the wires)</translation>
        </message>
        <message>
            <source>节点不在方案里</source>
            <translation>The node is not in the recipe</translation>
        </message>
        <message>
            <source>当前身份不能改参数</source>
            <translation>The current user cannot change parameters</translation>
        </message>
        <message>
            <source>「%1」已不在方案里</source>
            <translation>"%1" is no longer in the recipe</translation>
        </message>
        <message>
            <source>「%1」读的上游已与复制来源不同（%2）</source>
            <translation>"%1" now reads a different upstream than the copy source (%2)</translation>
        </message>
        <message>
            <source>「%1」的参数本来就是这些值，没有写入</source>
            <translation>"%1" already has these parameter values; nothing written</translation>
        </message>
        <message>
            <source>已把 %1 项参数写进「%2」（立即生效，Ctrl+Z 可撤）</source>
            <translation>Wrote %1 parameters into "%2" (effective immediately; Ctrl+Z undoes)</translation>
        </message>
        <message>
            <source>；文件 / 区域 / 模板类不粘：%1</source>
            <translation>; file / region / template parameters not pasted: %1</translation>
        </message>
        <message>
            <source>；被拒：%1</source>
            <translation>; rejected: %1</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>工位 %1 不在本机执行，无法编辑</source>
            <translation>Station %1 does not run on this machine and cannot be edited</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>通信</source>
            <translation>Comm</translation>
        </message>
        <message>
            <source>发报文</source>
            <translation>Send message</translation>
        </message>
        <message>
            <source>写 PLC</source>
            <translation>Write PLC</translation>
        </message>
        <message>
            <source>读 PLC</source>
            <translation>Read PLC</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>真发</source>
            <translation>Live send</translation>
        </message>
        <message>
            <source>拦下</source>
            <translation>Intercepted</translation>
        </message>
        <message>
            <source>切工位</source>
            <translation>station switch</translation>
        </message>
        <message>
            <source>正在图上编辑 ROI：请先点「确定」或「取消」，再切换工位</source>
            <translation>Editing an ROI on the image: click "OK" or "Cancel" first, then switch stations</translation>
        </message>
        <message>
            <source>工位「%1」有未应用的拓扑改动。</source>
            <translation>Station "%1" has topology changes that are not applied.</translation>
        </message>
        <message>
            <source>应用 = 提交到运行；丢弃 = 退回已应用的那一份；取消 = 留在这里继续改。</source>
            <translation>Apply = commit to the run; Discard = go back to the applied version; Cancel = stay here and keep editing.</translation>
        </message>
        <message>
            <source>应用</source>
            <translation>Apply</translation>
        </message>
        <message>
            <source>丢弃</source>
            <translation>Discard</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>该节点尚未应用到运行，先点「应用到运行」再改参数</source>
            <translation>This node is not applied to the run yet; click "Apply to Run" first, then change parameters</translation>
        </message>
        <message>
            <source>已取消应用：有引用问题没改（看卡片右下角的红标）</source>
            <translation>Apply cancelled: reference problems are not fixed (see the red badge at the lower right of the card)</translation>
        </message>
        <message>
            <source>还没应用的节点（应用后才能在属性面板里改）：</source>
            <translation>Nodes not applied yet (they can be changed in the property panel after applying):</translation>
        </message>
        <message>
            <source>…另有 %1 条</source>
            <translation>…and %1 more</translation>
        </message>
        <message>
            <source>这次改动会让运行中的方案读不到下面这些引用（应用后立即生效）：

%1

仍要应用吗？</source>
            <translation>This change will leave the running recipe unable to read the references below (effective as soon as it is applied):

%1

Apply anyway?</translation>
        </message>
        <message>
            <source>运行尚未按新方案重建，方案会照常保存；下次打开编辑器可再点「应用到运行」。</source>
            <translation>The run has not been rebuilt with the new recipe; the recipe is saved as usual; next time you open the editor you can click "Apply to Run" again.</translation>
        </message>
        <message>
            <source>正在应用…</source>
            <translation>Applying…</translation>
        </message>
        <message>
            <source>运行重建仍未成功：%1</source>
            <translation>Rebuilding the run still failed: %1</translation>
        </message>
        <message>
            <source>已应用并重建</source>
            <translation>Applied and rebuilt</translation>
        </message>
        <message>
            <source>编辑器此刻在「%1」，无法替「%2」应用草稿——请先在编辑器切到那个工位</source>
            <translation>The editor is on "%1" now and cannot apply the draft for "%2" — switch the editor to that station first</translation>
        </message>
        <message>
            <source>应用到运行没成功，具体原因看编辑区顶栏的提示行</source>
            <translation>Apply to Run did not succeed; see the hint line on the editor top bar for the reason</translation>
        </message>
        <message>
            <source>当前身份不能应用流程改动，请重新登录工程师账号（草稿保留）</source>
            <translation>The current user cannot apply flow changes; log in again as an engineer (the draft is kept)</translation>
        </message>
        <message>
            <source>应用失败：%1</source>
            <translation>Apply failed: %1</translation>
        </message>
        <message>
            <source>方案已更新，运行重建失败：%1</source>
            <translation>Recipe updated, but rebuilding the run failed: %1</translation>
        </message>
        <message>
            <source>已应用</source>
            <translation>Applied</translation>
        </message>
        <message>
            <source>已应用（仅版面）</source>
            <translation>Applied (layout only)</translation>
        </message>
        <message>
            <source>%1，但引入了 %2 处引用错误（看卡片右下角的红标 / 日志「引用体检」）</source>
            <translation>%1, but %2 reference errors were introduced (see the red badge at the lower right of the card / log "引用体检")</translation>
        </message>
        <message>
            <source>试跑进行中</source>
            <translation>A trial run is in progress</translation>
        </message>
        <message>
            <source>画布上没有节点，无可试跑</source>
            <translation>No nodes on the canvas; nothing to run</translation>
        </message>
        <message>
            <source>只运行「%1」…</source>
            <translation>Running only "%1"…</translation>
        </message>
        <message>
            <source>试跑中…</source>
            <translation>Trial run…</translation>
        </message>
        <message>
            <source>运行到「%1」…</source>
            <translation>Running to "%1"…</translation>
        </message>
        <message>
            <source>（真发）</source>
            <translation> (live send)</translation>
        </message>
        <message>
            <source>上一次试跑的结果已作废，但期间%1（见审计）</source>
            <translation>The last trial run result was discarded, but meanwhile %1 (see the audit)</translation>
        </message>
        <message>
            <source>运行期间改了节点名：这次按旧名跑的结果已作废，请再运行一次</source>
            <translation>A node was renamed during the run: this result, run with the old name, was discarded; run again</translation>
        </message>
        <message>
            <source>上一次试跑的结果已作废（期间换了工位或流程），需要的话再运行一次</source>
            <translation>The last trial run result was discarded (the station or flow changed meanwhile); run again if needed</translation>
        </message>
        <message>
            <source>试跑完成，但没有可显示的结果</source>
            <translation>Trial run finished, but there is no result to show</translation>
        </message>
        <message>
            <source>（只跑了这一个，上游用上一次的结果）</source>
            <translation> (only this node ran; upstream nodes used their last results)</translation>
        </message>
        <message>
            <source>（编辑期预览不刷新，画布已上色）</source>
            <translation> (the preview is not refreshed while editing; the canvas is colored)</translation>
        </message>
        <message>
            <source>方案保存失败：%1</source>
            <translation>Failed to save the recipe: %1</translation>
        </message>
        <message>
            <source>已保存 %1</source>
            <translation>Saved %1</translation>
        </message>
        <message>
            <source>从机不做试跑真发：它的流程由主机推送</source>
            <translation>A slave does not do trial live sends: its flow is pushed by the master</translation>
        </message>
        <message>
            <source>手动关闭</source>
            <translation>manually closed</translation>
        </message>
        <message>
            <source>试跑进行中，等它跑完再打开试跑真发</source>
            <translation>A trial run is in progress; wait for it to finish before turning on trial live send</translation>
        </message>
        <message>
            <source>产线正在运行：先停线再打开试跑真发（试跑与产线会对同一台 PLC 各连一条）</source>
            <translation>The line is running: stop it before turning on trial live send (the trial and the line would each open a connection to the same PLC)</translation>
        </message>
        <message>
            <source>审计写不进去（logs 目录不可写、磁盘满或 audit.log 被占用）：试跑真发没有打开</source>
            <translation>The audit cannot be written (logs folder not writable, disk full, or audit.log in use): trial live send was not turned on</translation>
        </message>
        <message>
            <source>没有确认身份，试跑真发没有打开</source>
            <translation>Identity not confirmed; trial live send was not turned on</translation>
        </message>
        <message>
            <source>打开「试跑真发」后，你手点的试跑（试跑一帧 / 运行到此 / 只运行本节点）会真的写 PLC、发报文，每一条都记审计。

· 改参后自动重跑、节点设置窗口、图集批跑仍然只拦截，不发送；
· 只走能主动去连的主站通道，从站与监听型主站不开监听；
· 「运行到此」只真发所点节点及其上游，「只运行本节点」只真发这一个；同一轮顺带跑到的并行支路照跑、只拦截；
· 发送结果里的 {seq} 是试跑自己的序号、{partNo} 一律为 0，都不是产线值；
· 产线启动、换型、换人、退出调机、切工位，或 10 分钟没有真发，都会自动关闭。

确定打开吗？</source>
            <translation>With "Trial Live Send" on, trial runs you start by hand (Trial Run / Run to Here / Run This Node Only) really write to the PLC and send messages, and each one is audited.

· Automatic re-runs after parameter changes, the node setup window and image-set batch runs still only intercept and do not send;
· Only master channels that connect out are used; slaves and listening masters do not start listening;
· "Run to Here" really sends only for the clicked node and its upstream, "Run This Node Only" only for that node; parallel branches run in the same pass still run but only intercept;
· In the sent results, {seq} is the trial run's own sequence number and {partNo} is always 0 — neither is a line value;
· It turns off automatically on line start, changeover, user change, leaving setup mode, station switch, or after 10 minutes without a live send.

Turn it on?</translation>
        </message>
        <message>
            <source>试跑真发没有打开</source>
            <translation>Trial live send was not turned on</translation>
        </message>
        <message>
            <source>试跑真发没有打开：%1</source>
            <translation>Trial live send was not turned on: %1</translation>
        </message>
        <message>
            <source>试跑真发已打开：%1</source>
            <translation>Trial live send is on: %1</translation>
        </message>
        <message>
            <source>试跑真发已关闭（%1）；正在跑的那一次，剩下的通信改为拦截</source>
            <translation>Trial live send turned off (%1); for the run in progress, the remaining communication is intercepted</translation>
        </message>
        <message>
            <source>试跑真发已关闭（%1）；试跑仍在进行…</source>
            <translation>Trial live send turned off (%1); the trial run is still in progress…</translation>
        </message>
        <message>
            <source>试跑真发已关闭（%1）</source>
            <translation>Trial live send turned off (%1)</translation>
        </message>
        <message>
            <source>程序退出</source>
            <translation>program exit</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowListRows</name>
        <message>
            <source>%1 个 · %2</source>
            <translation>%1 items · %2</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>逐个 ×%1</source>
            <translation>Per-instance ×%1</translation>
        </message>
        <message>
            <source>逐个</source>
            <translation>Per-instance</translation>
        </message>
        <message>
            <source>找全部</source>
            <translation>find all</translation>
        </message>
        <message>
            <source>最多 %1 个</source>
            <translation>at most %1</translation>
        </message>
        <message>
            <source>逐个检测：%1（%2）</source>
            <translation>Per-instance inspection: %1 (%2)</translation>
        </message>
        <message>
            <source>——没生效，见节点体检</source>
            <translation> — not in effect; see the node check</translation>
        </message>
        <message>
            <source>落空</source>
            <translation>None passed</translation>
        </message>
        <message>
            <source>放行</source>
            <translation>Pass</translation>
        </message>
        <message>
            <source>不放行</source>
            <translation>Block</translation>
        </message>
        <message>
            <source>已停用</source>
            <translation>Disabled</translation>
        </message>
        <message>
            <source>沿用上次</source>
            <translation>Kept last</translation>
        </message>
        <message>
            <source>不适用</source>
            <translation>N/A</translation>
        </message>
        <message>
            <source>没有可测</source>
            <translation>Nothing to measure</translation>
        </message>
        <message>
            <source>未找到</source>
            <translation>Not found</translation>
        </message>
        <message>
            <source>输入错</source>
            <translation>Bad input</translation>
        </message>
        <message>
            <source>配置错</source>
            <translation>Config error</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>超时</source>
            <translation>Timeout</translation>
        </message>
        <message>
            <source>已停止</source>
            <translation>Stopped</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowListView</name>
        <message>
            <source>流程</source>
            <translation>Flow</translation>
        </message>
        <message>
            <source>序</source>
            <translation>#</translation>
        </message>
        <message>
            <source>节点</source>
            <translation>Node</translation>
        </message>
        <message>
            <source>结果</source>
            <translation>Result</translation>
        </message>
        <message>
            <source>耗时</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>按执行顺序列出流程里的节点；点一行 = 画布上选中它；双击 = 只运行本节点；右键：只运行本节点 / 运行到此 / 停用启用 / 上移下移 / 重命名 / 删除</source>
            <translation>Lists the flow's nodes in execution order; click a row = select it on the canvas; double-click = run this node only; right-click: run this node only / run to here / disable-enable / move up-down / rename / delete</translation>
        </message>
        <message>
            <source>（已停用）</source>
            <translation> (disabled)</translation>
        </message>
        <message>
            <source>只运行本节点</source>
            <translation>Run This Node Only</translation>
        </message>
        <message>
            <source>运行到此</source>
            <translation>Run to Here</translation>
        </message>
        <message>
            <source>停用本节点</source>
            <translation>Disable This Node</translation>
        </message>
        <message>
            <source>启用本节点</source>
            <translation>Enable This Node</translation>
        </message>
        <message>
            <source>上移</source>
            <translation>Move Up</translation>
        </message>
        <message>
            <source>下移</source>
            <translation>Move Down</translation>
        </message>
        <message>
            <source>与前一个节点换位（只在直线流程里有唯一含义）</source>
            <translation>Swap with the previous node (only unambiguous in a straight flow)</translation>
        </message>
        <message>
            <source>与后一个节点换位（只在直线流程里有唯一含义）</source>
            <translation>Swap with the next node (only unambiguous in a straight flow)</translation>
        </message>
        <message>
            <source>重命名</source>
            <translation>Rename</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>还没有节点：从上面的工具箱拖一个进画布</source>
            <translation>No nodes yet: drag one from the toolbox above onto the canvas</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FlowReorder</name>
        <message>
            <source>节点「%1」不在流程里</source>
            <translation>Node "%1" is not in the flow</translation>
        </message>
        <message>
            <source>「%1」已经是第一个</source>
            <translation>"%1" is already first</translation>
        </message>
        <message>
            <source>「%1」有 %2 个前驱（汇合处），上移没有唯一含义</source>
            <translation>"%1" has %2 predecessors (a join), so moving it up is ambiguous</translation>
        </message>
        <message>
            <source>「%1」已经是最后一个</source>
            <translation>"%1" is already last</translation>
        </message>
        <message>
            <source>「%1」有 %2 个后继（分叉处），下移没有唯一含义</source>
            <translation>"%1" has %2 successors (a fork), so moving it down is ambiguous</translation>
        </message>
        <message>
            <source>「%1」是条件节点：换位会改变哪些节点归它管——请到画布上改连线</source>
            <translation>"%1" is a condition node: swapping would change which nodes it governs — change the wires on the canvas instead</translation>
        </message>
        <message>
            <source>前驱「%1」有 %2 个后继（分叉处），不能越过它</source>
            <translation>Predecessor "%1" has %2 successors (a fork); cannot move past it</translation>
        </message>
        <message>
            <source>后继「%1」有 %2 个前驱（汇合处），不能越过它</source>
            <translation>Successor "%1" has %2 predecessors (a join); cannot move past it</translation>
        </message>
        <message>
            <source>「%1」→「%2」有两根重复的连线，先删掉多余的一根再调顺序</source>
            <translation>"%1" → "%2" has two duplicate wires; delete the extra one first, then reorder</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::FooterText</name>
        <message>
            <source>已运行 %1秒</source>
            <translation>Up %1 s</translation>
        </message>
        <message>
            <source>已运行 %1分</source>
            <translation>Up %1 min</translation>
        </message>
        <message>
            <source>已运行 %1时%2分</source>
            <translation>Up %1 h %2 min</translation>
        </message>
        <message>
            <source>已运行 %1天%2时</source>
            <translation>Up %1 d %2 h</translation>
        </message>
        <message>
            <source>内存 —</source>
            <translation>Memory —</translation>
        </message>
        <message>
            <source>内存 %1 MB</source>
            <translation>Memory %1 MB</translation>
        </message>
        <message>
            <source>内存 %1 GB</source>
            <translation>Memory %1 GB</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source> 等</source>
            <translation> etc.</translation>
        </message>
        <message>
            <source>%1 台相机离线：%2</source>
            <translation>%1 camera(s) offline: %2</translation>
        </message>
        <message>
            <source>通信 已停</source>
            <translation>Comm stopped</translation>
        </message>
        <message>
            <source>工位没在跑，通信通道没开：%1
启动后这里显示各路连接状态</source>
            <translation>Stations are not running; communication channels are closed: %1
Connection status appears here after starting</translation>
        </message>
        <message>
            <source>已连接</source>
            <translation>Connected</translation>
        </message>
        <message>
            <source>连接中</source>
            <translation>Connecting</translation>
        </message>
        <message>
            <source>离线</source>
            <translation>Offline</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>，已断 %1</source>
            <translation>, down %1</translation>
        </message>
        <message>
            <source>，重连第 %1 次</source>
            <translation>, reconnect attempt %1</translation>
        </message>
        <message>
            <source>通信 %1/%1</source>
            <translation>Comm %1/%1</translation>
        </message>
        <message>
            <source>%1 断开 %2</source>
            <translation>%1 disconnected %2</translation>
        </message>
        <message>
            <source>%1 断开</source>
            <translation>%1 disconnected</translation>
        </message>
        <message>
            <source>%1 路通信断开：%2</source>
            <translation>%1 comm link(s) down: %2</translation>
        </message>
        <message>
            <source>停用 %1</source>
            <translation>Disabled %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::HalconView</name>
        <message>
            <source>底图</source>
            <translation>Base image</translation>
        </message>
        <message>
            <source>HALCON 窗口创建失败：%1</source>
            <translation>Failed to create HALCON window: %1</translation>
        </message>
        <message>
            <source>HALCON 窗口创建失败：未知异常</source>
            <translation>Failed to create HALCON window: unknown exception</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::HistoryPanel</name>
        <message>
            <source>已停止</source>
            <translation>Stopped</translation>
        </message>
        <message>
            <source>序 %1</source>
            <translation>Seq %1</translation>
        </message>
        <message>
            <source>只看 NG</source>
            <translation>NG only</translation>
        </message>
        <message>
            <source>件号</source>
            <translation>Part #</translation>
        </message>
        <message>
            <source>时间</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>结果</source>
            <translation>Result</translation>
        </message>
        <message>
            <source>时延</source>
            <translation>Latency</translation>
        </message>
        <message>
            <source>最近</source>
            <translation>Recent</translation>
        </message>
        <message>
            <source>NG 墙</source>
            <translation>NG Wall</translation>
        </message>
        <message>
            <source>点一件回看</source>
            <translation>Click a part to review</translation>
        </message>
        <message>
            <source>工位 %1 · 运行序号 %2</source>
            <translation>Station %1 · run #%2</translation>
        </message>
        <message>
            <source>最近 %1 件</source>
            <translation>Last %1 parts</translation>
        </message>
        <message>
            <source>NG 墙 %1</source>
            <translation>NG Wall %1</translation>
        </message>
        <message>
            <source>这一件已经不在最近的台账里</source>
            <translation>This part is no longer in the recent history</translation>
        </message>
        <message>
            <source>这一件没留图（OK 件按节流留图，NG 件都留）</source>
            <translation>No image kept for this part (OK parts are kept by throttling; NG parts are always kept)</translation>
        </message>
        <message>
            <source>件号 %1 · %2 · %3 · 时延 %4 ms</source>
            <translation>Part %1 · %2 · %3 · latency %4 ms</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::I18n</name>
        <message>
            <source>%1（逐个）</source>
            <translation>%1 (per instance)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ImageSet</name>
        <message>
            <source>目录不存在：%1</source>
            <translation>Folder not found: %1</translation>
        </message>
        <message>
            <source>index.json 打不开</source>
            <translation>Cannot open index.json</translation>
        </message>
        <message>
            <source>index.json 不是合法 JSON：%1</source>
            <translation>index.json is not valid JSON: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ImageSetPanel</name>
        <message>
            <source>图集目录（png/bmp/jpg/tif；子目录 OK/NG 或文件名前缀 OK_/NG_ 当原判定）</source>
            <translation>Image set folder (png/bmp/jpg/tif; subfolders OK/NG or file name prefixes OK_/NG_ give the original verdict)</translation>
        </message>
        <message>
            <source>选目录…</source>
            <translation>Choose Folder…</translation>
        </message>
        <message>
            <source>模拟运行</source>
            <translation>Simulate</translation>
        </message>
        <message>
            <source>文件</source>
            <translation>File</translation>
        </message>
        <message>
            <source>原判定</source>
            <translation>Original</translation>
        </message>
        <message>
            <source>现判定</source>
            <translation>Now</translation>
        </message>
        <message>
            <source>耗时</source>
            <translation>Time</translation>
        </message>
        <message>
            <source>变化</source>
            <translation>Change</translation>
        </message>
        <message>
            <source>双击一行：拿这张图打开节点设置窗口（工具调整导航）</source>
            <translation>Double-click a row: open the node setup window with that image (tool tuning)</translation>
        </message>
        <message>
            <source>选一个图集目录，再点「模拟运行」</source>
            <translation>Choose an image set folder, then click "Simulate"</translation>
        </message>
        <message>
            <source>这个目录里没有图片</source>
            <translation>No images in this folder</translation>
        </message>
        <message>
            <source>%1 张图，其中 %2 张带原判定；点「模拟运行」对比</source>
            <translation>%1 images, %2 with an original verdict; click "Simulate" to compare</translation>
        </message>
        <message>
            <source>选择图集目录</source>
            <translation>Choose Image Set Folder</translation>
        </message>
        <message>
            <source>正在停…</source>
            <translation>Stopping…</translation>
        </message>
        <message>
            <source>当前工位没有流程，先去编辑流程</source>
            <translation>The current station has no flow; edit the flow first</translation>
        </message>
        <message>
            <source>执行器正忙，稍后再试</source>
            <translation>The executor is busy; try again later</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>一致</source>
            <translation>Same</translation>
        </message>
        <message>
            <source>误判 %1→%2</source>
            <translation>Misjudged %1→%2</translation>
        </message>
        <message>
            <source>%1跑了 %2 / %3 张：OK %4，NG %5</source>
            <translation>%1Ran %2 / %3 images: OK %4, NG %5</translation>
        </message>
        <message>
            <source>已停止。</source>
            <translation>Stopped. </translation>
        </message>
        <message>
            <source>，读图/执行失败 %1</source>
            <translation>, read / run failed %1</translation>
        </message>
        <message>
            <source>；带原判定 %1 张，误判 %2 张</source>
            <translation>; %1 with an original verdict, %2 misjudged</translation>
        </message>
        <message>
            <source>。改一个参数再跑一遍，看误判数变不变；双击一行去设置窗口调那一张</source>
            <translation>. Change a parameter and run again to see whether the misjudgments change; double-click a row to tune that image in the setup window</translation>
        </message>
        <message>
            <source>停止</source>
            <translation>Stop</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::JudgeMath</name>
        <message>
            <source>这一项没有可改的上下限参数</source>
            <translation>This item has no editable limit parameters</translation>
        </message>
        <message>
            <source>下限不是一个数</source>
            <translation>The lower limit is not a number</translation>
        </message>
        <message>
            <source>上限不是一个数</source>
            <translation>The upper limit is not a number</translation>
        </message>
        <message>
            <source>下限 %1 大于上限 %2——写反了每一件都会判 NG</source>
            <translation>Lower limit %1 is greater than upper limit %2 — reversed limits make every part NG</translation>
        </message>
        <message>
            <source>还没有这一项的实测记录（改限或换型后会从零开始攒），没法预估影响</source>
            <translation>No measurements for this item yet (they start again from zero after a limit change or changeover), so the impact cannot be estimated</translation>
        </message>
        <message>
            <source>多 %1 %2</source>
            <translation>%1 more %2</translation>
        </message>
        <message>
            <source>少 %1 %2</source>
            <translation>%1 fewer %2</translation>
        </message>
        <message>
            <source>不变</source>
            <translation>no change</translation>
        </message>
        <message>
            <source>，涉及 %1 件</source>
            <translation>, affecting %1 parts</translation>
        </message>
        <message>
            <source>%1 件</source>
            <translation>%1 parts</translation>
        </message>
        <message>
            <source>%1 个穴位合计</source>
            <translation>%1 cavities combined</translation>
        </message>
        <message>
            <source>自 %1 起</source>
            <translation>since %1</translation>
        </message>
        <message>
            <source>最近 %1 %9%2：最小 %3 / 最大 %4 / 均值 %5；现限值 NG %6 %9 → 新限值 NG %7 %9（%8）</source>
            <translation>Last %1 %9%2: min %3 / max %4 / mean %5; NG with current limits %6 %9 → with new limits %7 %9 (%8)</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>，</source>
            <translation>, </translation>
        </message>
        <message>
            <source>；从开始记录算起另有 %1 %2没量到</source>
            <translation>; another %1 %2 not measured since recording began</translation>
        </message>
        <message>
            <source>（样本太少，仅供参考）</source>
            <translation> (too few samples; for reference only)</translation>
        </message>
        <message>
            <source>%1（%2 个）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>%1 个：都没量到</source>
            <translation>%1 values: none measured</translation>
        </message>
        <message>
            <source>%1 个：%2%3</source>
            <translation>%1 values: %2%3</translation>
        </message>
        <message>
            <source>%1 个：%2 ~ %3%4</source>
            <translation>%1 values: %2 ~ %3%4</translation>
        </message>
        <message>
            <source>本件 %1 个的中位数</source>
            <translation>median of this part's %1 values</translation>
        </message>
        <message>
            <source>件</source>
            <translation>parts</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::JudgePage</name>
        <message>
            <source>检查项</source>
            <translation>Check item</translation>
        </message>
        <message>
            <source>当前值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Verdict</translation>
        </message>
        <message>
            <source>公差</source>
            <translation>Tol.</translation>
        </message>
        <message>
            <source>图集</source>
            <translation>Img set</translation>
        </message>
        <message>
            <source>按「±」按当前值定公差；上下限也可在「设定」页手填</source>
            <translation>Click "±" to set the tolerance around the current value; limits can also be typed on the "Settings" page</translation>
        </message>
        <message>
            <source>提示</source>
            <translation>Warn</translation>
        </message>
        <message>
            <source>按当前值 ± 公差生成上下限</source>
            <translation>Set limits to current value ± tolerance</translation>
        </message>
        <message>
            <source>这一项没有可改的判定限参数</source>
            <translation>This item has no editable judge limit parameters</translation>
        </message>
        <message>
            <source>%1 张 %2 次</source>
            <translation>%1 images, %2 measurements</translation>
        </message>
        <message>
            <source>均值 %1，σ %2</source>
            <translation>mean %1, σ %2</translation>
        </message>
        <message>
            <source>按图集</source>
            <translation>From Image Set</translation>
        </message>
        <message>
            <source>按图集里这一项的极值 ± 边距 生成上下限</source>
            <translation>Set limits to this item's image-set extremes ± margin</translation>
        </message>
        <message>
            <source>先在调机态第 ② 步对图集「模拟运行」，才有统计可用</source>
            <translation>First run "Simulate" on the image set in step ② of setup mode to get statistics</translation>
        </message>
        <message>
            <source>按图集定限：%1</source>
            <translation>Limits from image set: %1</translation>
        </message>
        <message>
            <source>图集 %1 张 · 测量 %2 次</source>
            <translation>Image set %1 images · %2 measurements</translation>
        </message>
        <message>
            <source>图集 %1 张</source>
            <translation>Image set %1 images</translation>
        </message>
        <message>
            <source>%1：最小 %2，最大 %3，均值 %4，σ %5</source>
            <translation>%1: min %2, max %3, mean %4, σ %5</translation>
        </message>
        <message>
            <source>边距 </source>
            <translation>Margin </translation>
        </message>
        <message>
            <source> %（按极差）</source>
            <translation> % (of range)</translation>
        </message>
        <message>
            <source>写入</source>
            <translation>Apply</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>上下限没写进去：%1</source>
            <translation>Limits not written: %1</translation>
        </message>
        <message>
            <source>上下限</source>
            <translation>Limits</translation>
        </message>
        <message>
            <source>%1没写进去：%2</source>
            <translation>%1 not written: %2</translation>
        </message>
        <message>
            <source>「%1」已写入 %2</source>
            <translation>"%1" set to %2</translation>
        </message>
        <message>
            <source>定公差：%1</source>
            <translation>Tolerance: %1</translation>
        </message>
        <message>
            <source>当前值 %1</source>
            <translation>Current value %1</translation>
        </message>
        <message>
            <source>当前值 %1（%2）</source>
            <translation>Current value %1 (%2)</translation>
        </message>
        <message>
            <source>绝对值（%1）</source>
            <translation>Absolute (%1)</translation>
        </message>
        <message>
            <source>同当前值单位</source>
            <translation>same unit as the current value</translation>
        </message>
        <message>
            <source>百分比（%）</source>
            <translation>Percent (%)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LayoutEditor</name>
        <message>
            <source>界面编辑</source>
            <translation>Layout Editing</translation>
        </message>
        <message>
            <source>正在编辑</source>
            <translation>Editing</translation>
        </message>
        <message>
            <source>操作员画面：没人登录时的屏；工程师画面：工程师/管理员登入后自动换成这一套</source>
            <translation>Operator screen: shown when nobody is logged in; Engineer screen: switched to automatically when an engineer / administrator logs in</translation>
        </message>
        <message>
            <source>从另一套复制</source>
            <translation>Copy from the Other</translation>
        </message>
        <message>
            <source>把另一套画面的摆法整份复制到当前这套（当前这套原来的摆法被覆盖）</source>
            <translation>Copy the whole arrangement of the other screen into this one (this screen's arrangement is overwritten)</translation>
        </message>
        <message>
            <source>已把「%1」的摆法复制到「%2」</source>
            <translation>Copied the arrangement of "%1" to "%2"</translation>
        </message>
        <message>
            <source>显示哪些面板</source>
            <translation>Panels to show</translation>
        </message>
        <message>
            <source>恢复出厂布局</source>
            <translation>Restore Factory Layout</translation>
        </message>
        <message>
            <source>已恢复出厂布局</source>
            <translation>Factory layout restored</translation>
        </message>
        <message>
            <source>添加控件…</source>
            <translation>Add Widget…</translation>
        </message>
        <message>
            <source>删除控件</source>
            <translation>Delete Widget</translation>
        </message>
        <message>
            <source>加不进去：%1</source>
            <translation>Cannot add: %1</translation>
        </message>
        <message>
            <source>已添加「%1」，拖它调整位置与大小</source>
            <translation>Added "%1"; drag it to adjust position and size</translation>
        </message>
        <message>
            <source>已删除控件</source>
            <translation>Widget deleted</translation>
        </message>
        <message>
            <source>拖动方块摆位置，拖右下角改大小；落点会吸到格子上</source>
            <translation>Drag a block to move it, drag its lower-right corner to resize; it snaps to the grid</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>放不下：%1</source>
            <translation>Does not fit: %1</translation>
        </message>
        <message>
            <source>「%1」勾不出来：%2</source>
            <translation>"%1" cannot be shown: %2</translation>
        </message>
        <message>
            <source>「%1」原来的位置被占了，已摆到空处——拖它调整大小与位置</source>
            <translation>The old place of "%1" is taken, so it was put in free space — drag it to adjust size and position</translation>
        </message>
        <message>
            <source>正在编辑「%1」</source>
            <translation>Editing "%1"</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LayoutSet</name>
        <message>
            <source>操作员画面</source>
            <translation>Operator Screen</translation>
        </message>
        <message>
            <source>工程师画面</source>
            <translation>Engineer Screen</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LimitEditDialog</name>
        <message>
            <source>改上下限：%1（%2 个共用）</source>
            <translation>Edit Limits: %1 (shared by %2)</translation>
        </message>
        <message>
            <source>改上下限：%1</source>
            <translation>Edit Limits: %1</translation>
        </message>
        <message>
            <source>都没量到</source>
            <translation>none measured</translation>
        </message>
        <message>
            <source>（%1；本件 %2 个 %3）</source>
            <translation> (%1; this part: %2 values %3)</translation>
        </message>
        <message>
            <source>当前实测</source>
            <translation>Current measurement</translation>
        </message>
        <message>
            <source>现在的范围</source>
            <translation>Current range</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>这一项只有上限（单边限），下限栏不可改</source>
            <translation>This item has only an upper limit (one-sided); the lower-limit field cannot be edited</translation>
        </message>
        <message>
            <source>这一项只有下限（单边限），上限栏不可改</source>
            <translation>This item has only a lower limit (one-sided); the upper-limit field cannot be edited</translation>
        </message>
        <message>
            <source>下限原来不限：不动它就保持不限，框里预填的实测值只作参照</source>
            <translation>The lower limit was unlimited: leave it untouched to keep it unlimited; the pre-filled measured value is for reference only</translation>
        </message>
        <message>
            <source>上限原来不限：不动它就保持不限，框里预填的实测值只作参照</source>
            <translation>The upper limit was unlimited: leave it untouched to keep it unlimited; the pre-filled measured value is for reference only</translation>
        </message>
        <message>
            <source>写入后下一件起生效，并记入审计；这一项的 SPC 会从零重新积累</source>
            <translation>Takes effect from the next part and is recorded in the audit log; SPC for this item starts again from zero</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>写入</source>
            <translation>Apply</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>次</source>
            <translation>measurements</translation>
        </message>
        <message>
            <source>件</source>
            <translation>parts</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LimitSheet</name>
        <message>
            <source>不限</source>
            <translation>Unlimited</translation>
        </message>
        <message>
            <source>次</source>
            <translation>measurements</translation>
        </message>
        <message>
            <source>件</source>
            <translation>parts</translation>
        </message>
        <message>
            <source>%1 · 图集 %2 张 · 测量 %3 次%4</source>
            <translation>%1 · image set %2 images · %3 measurements%4</translation>
        </message>
        <message>
            <source>，越限</source>
            <translation>, out of limits</translation>
        </message>
        <message>
            <source>%1 · 图集 %2 张%3</source>
            <translation>%1 · image set %2 images%3</translation>
        </message>
        <message>
            <source>%1 件</source>
            <translation>%1 parts</translation>
        </message>
        <message>
            <source>%1 个穴位合计</source>
            <translation>%1 cavities combined</translation>
        </message>
        <message>
            <source>，%1 %2超限</source>
            <translation>, %1 %2 out of limits</translation>
        </message>
        <message>
            <source>（涉及 %1 件）</source>
            <translation> (%1 parts affected)</translation>
        </message>
        <message>
            <source>%1 · 产线近 %2 %3%4%5</source>
            <translation>%1 · line, last %2 %3%4%5</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>未运行</source>
            <translation>Not run</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LimitSheetPanel</name>
        <message>
            <source>检查项</source>
            <translation>Check item</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>实测</source>
            <translation>Measured</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>全部按图集</source>
            <translation>All from Image Set</translation>
        </message>
        <message>
            <source>有图集统计的项，按图集里的极值 ± 边距（按极差）定上下限——新尺寸一次设完。先在第 ② 步对图集「模拟运行」</source>
            <translation>For items with image-set statistics, set limits to the image-set extremes ± margin (by range) — a new size is set up in one go. First run "Simulate" on the image set in step ②</translation>
        </message>
        <message>
            <source>边距 </source>
            <translation>Margin </translation>
        </message>
        <message>
            <source>双击下限 / 上限直接改，改完立即生效（下一件起）；清空或写「不限」= 放开这一边。不单独存盘：用「保存」或 Ctrl+S。改限之后，生产 SPC 这一项会重新计数。</source>
            <translation>Double-click Min / Max to edit; changes take effect immediately (from the next part). Clear the cell or type "Unlimited" to open that side. Not saved separately: use "Save" or Ctrl+S. After a limit change, production SPC for this item restarts counting.</translation>
        </message>
        <message>
            <source>工位「%1」还没有可改的判定项——先在第 ② 步对图集「模拟运行」，或让流程跑一轮</source>
            <translation>Station "%1" has no editable judge items yet — run "Simulate" on the image set in step ②, or let the flow run once</translation>
        </message>
        <message>
            <source>工位「%1」 · %2 项判定限，%3 项有图集统计</source>
            <translation>Station "%1" · %2 judge limits, %3 with image-set statistics</translation>
        </message>
        <message>
            <source>
只读：%1</source>
            <translation>
Read-only: %1</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>%1
下限键：%2
上限键：%3</source>
            <translation>%1
Lower-limit key: %2
Upper-limit key: %3</translation>
        </message>
        <message>
            <source>%1 %2 个样本
最小 %3  最大 %4  均值 %5%6</source>
            <translation>%1 %2 samples
Min %3  Max %4  Mean %5%6</translation>
        </message>
        <message>
            <source>图集</source>
            <translation>Image set</translation>
        </message>
        <message>
            <source>产线近期</source>
            <translation>Line, recent</translation>
        </message>
        <message>
            <source>「%1」不是数——写数，或清空 / 写「不限」放开这一边</source>
            <translation>"%1" is not a number — type a number, or clear the cell / type "Unlimited" to open that side</translation>
        </message>
        <message>
            <source>「%1」%2没改：%3</source>
            <translation>"%1" %2 not changed: %3</translation>
        </message>
        <message>
            <source>「%1」%2超出这个参数的范围，已按规格写成 %3（下一件起生效，未存盘）</source>
            <translation>"%1" %2 is outside the range of this parameter; written as %3 per the spec (effective from the next part, not saved)</translation>
        </message>
        <message>
            <source>「%1」%2已改为 %3，下一件起生效（未存盘）</source>
            <translation>"%1" %2 changed to %3, effective from the next part (not saved)</translation>
        </message>
        <message>
            <source>这一项没有这一边的限值参数</source>
            <translation>This item has no limit parameter on this side</translation>
        </message>
        <message>
            <source>按图集定限</source>
            <translation>Limits from Image Set</translation>
        </message>
        <message>
            <source>按图集极值 ± %1%（按极差）给 %2 项定上下限，改完立即生效。</source>
            <translation>Set limits for %2 items to the image-set extremes ± %1% (by range); takes effect immediately.</translation>
        </message>
        <message>
            <source>只写有键的那一边（单边限的另一边不动）。写反或出错的项跳过并在底栏说明；「撤回本页改动」可以退回。</source>
            <translation>Only sides with a key are written (the other side of a one-sided limit is left alone). Reversed or failing items are skipped and reported on the bottom bar; "Revert Changes on This Page" undoes them.</translation>
        </message>
        <message>
            <source>写入</source>
            <translation>Apply</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>已按图集给 %1 项定限，下一件起生效（未存盘）</source>
            <translation>Limits set from the image set for %1 items, effective from the next part (not saved)</translation>
        </message>
        <message>
            <source>按图集定限：%1 项写入，%2 项没写：%3</source>
            <translation>Limits from image set: %1 written, %2 not written: %3</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>%1.%2：%3</source>
            <translation>%1.%2: %3</translation>
        </message>
        <message>
            <source>已撤回 %1 项限值改动</source>
            <translation>Reverted %1 limit changes</translation>
        </message>
        <message>
            <source>撤回 %1 项，%2 项没退回：%3</source>
            <translation>Reverted %1, %2 not reverted: %3</translation>
        </message>
        <message>
            <source>撤回本页改动</source>
            <translation>Revert Changes on This Page</translation>
        </message>
        <message>
            <source>撤回本页改动（%1）</source>
            <translation>Revert Changes on This Page (%1)</translation>
        </message>
        <message>
            <source>把这一页改过的限值退回到第一次改之前（逐键写回，审计照记）</source>
            <translation>Restore the limits changed on this page to their values before the first change (written back key by key and audited)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LinkStatusStrip</name>
        <message>
            <source>主从</source>
            <translation>Master/Slave</translation>
        </message>
        <message>
            <source>复位对齐</source>
            <translation>Reset Alignment</translation>
        </message>
        <message>
            <source>让错位工位的件号从「当前件 + 1」重新开始。
之前那一段的数据仍然可疑，请按件号回溯</source>
            <translation>Restart the part numbers of the misaligned stations from "current part + 1".
Data from the earlier stretch is still suspect; trace back by part number</translation>
        </message>
        <message>
            <source>【%1 个工位件号错位】</source>
            <translation>[%1 stations with misaligned part numbers]</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LinkStatusText</name>
        <message>
            <source>已上线</source>
            <translation>Online</translation>
        </message>
        <message>
            <source>握手通过，正常收发</source>
            <translation>Handshake passed; sending and receiving normally</translation>
        </message>
        <message>
            <source>握手中</source>
            <translation>Handshaking</translation>
        </message>
        <message>
            <source>已连上，正在握手；此阶段还不收发业务消息</source>
            <translation>Connected and handshaking; no business messages are exchanged at this stage</translation>
        </message>
        <message>
            <source>重试中</source>
            <translation>Retrying</translation>
        </message>
        <message>
            <source>暂时连不上，正在自动重连（间隔逐次翻倍，最长 5 秒）。
这不是故障，通常不需要人工处理</source>
            <translation>Cannot connect for now; reconnecting automatically (the interval doubles each time, up to 5 seconds).
This is not a fault and usually needs no action</translation>
        </message>
        <message>
            <source>离线</source>
            <translation>Offline</translation>
        </message>
        <message>
            <source>未连接，且没有在重连（尚未启动或已停止）</source>
            <translation>Not connected and not reconnecting (not started yet or stopped)</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>工位「%1」件号错位</source>
            <translation>Station "%1" part numbers misaligned</translation>
        </message>
        <message>
            <source>：%1</source>
            <translation>: %1</translation>
        </message>
        <message>
            <source>。该工位的结果从此不可信，请点「复位对齐」</source>
            <translation>. Results from this station can no longer be trusted; click "Reset Alignment"</translation>
        </message>
        <message>
            <source>漏件 %1（这些件本线一次都没检）</source>
            <translation>Missed parts %1 (the line never inspected these parts)</translation>
        </message>
        <message>
            <source>全线 %1 · 件 %2%3</source>
            <translation>Line %1 · part %2%3</translation>
        </message>
        <message>
            <source>（超时）</source>
            <translation> (timeout)</translation>
        </message>
        <message>
            <source>到了 %1 / 该到 %2 个工位</source>
            <translation>%1 of %2 stations arrived</translation>
        </message>
        <message>
            <source>未到：%1</source>
            <translation>Missing: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>不合格：%1</source>
            <translation>Failed: %1</translation>
        </message>
        <message>
            <source>这一件是等不到才按缺席判的，不是全部到齐后判 NG</source>
            <translation>This part was judged absent after waiting timed out, not judged NG after all results arrived</translation>
        </message>
        <message>
            <source>从第一条到出判定 %1 ms</source>
            <translation>%1 ms from the first result to the verdict</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LocalFlowRunner</name>
        <message>
            <source>本地执行器忙：上一次请求还没跑完，不能在此期间调用 runSync</source>
            <translation>The local executor is busy: the previous request has not finished, so runSync cannot be called now</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LocalFlowRunnerWorker</name>
        <message>
            <source>节点「%1」是相机来源，需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹</source>
            <translation>Node "%1" is a camera source and needs a frame: let the line run first, or change the image source to a single image / image folder</translation>
        </message>
        <message>
            <source>节点 %1 参数应用失败：%2</source>
            <translation>Failed to apply the parameters of node %1: %2</translation>
        </message>
        <message>
            <source>本地试跑异常：%1</source>
            <translation>Local trial run exception: %1</translation>
        </message>
        <message>
            <source>本地试跑异常：未知异常类型</source>
            <translation>Local trial run exception: unknown exception type</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LocalRunHint</name>
        <message>
            <source>判定不通过</source>
            <translation>judged NG</translation>
        </message>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>；%1</source>
            <translation>; %1</translation>
        </message>
        <message>
            <source>已跑到「%1」：%2 个节点，全部正常，%3</source>
            <translation>Ran to "%1": %2 nodes, all normal, %3</translation>
        </message>
        <message>
            <source>已跑到「%1」：%2 个节点，有 %3 个节点异常，%4</source>
            <translation>Ran to "%1": %2 nodes, %3 abnormal, %4</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>试跑完成：%1，%2 个节点，%3</source>
            <translation>Trial run done: %1, %2 nodes, %3</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LogFilter</name>
        <message>
            <source>全部</source>
            <translation>All</translation>
        </message>
        <message>
            <source>警告及以上</source>
            <translation>Warning and above</translation>
        </message>
        <message>
            <source>只看错误</source>
            <translation>Errors only</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LogPanel</name>
        <message>
            <source>关键字（模块名、相机名、件号…）</source>
            <translation>Keyword (module, camera, part #…)</translation>
        </message>
        <message>
            <source>刷新</source>
            <translation>Refresh</translation>
        </message>
        <message>
            <source>%1 / %2 行</source>
            <translation>%1 / %2 lines</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LogViewerDialog</name>
        <message>
            <source>日志</source>
            <translation>Log</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::LoginDialog</name>
        <message>
            <source>登录</source>
            <translation>Log In</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>用户</source>
            <translation>User</translation>
        </message>
        <message>
            <source>口令</source>
            <translation>Password</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>用户名或口令不对</source>
            <translation>Wrong user name or password</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ModelHealth</name>
        <message>
            <source>还没有工作图，量不了</source>
            <translation>No working image yet; nothing to measure</translation>
        </message>
        <message>
            <source>还没框模型区</source>
            <translation>No model region drawn yet</translation>
        </message>
        <message>
            <source>图太小，量不了</source>
            <translation>Image too small to measure</translation>
        </message>
        <message>
            <source>框太小了，量不出东西</source>
            <translation>The region is too small to measure anything</translation>
        </message>
        <message>
            <source>框是空的，量不出东西</source>
            <translation>The region is empty; nothing to measure</translation>
        </message>
        <message>
            <source>框里 %1% 的像素都是边缘——多半框进了纹理或噪点。这样训出来的模型点会非常多、找得慢还不准，换一块轮廓干净的地方，或在专家档把「纹理模板」打开</source>
            <translation>%1% of the pixels in the region are edges — it probably contains texture or noise. A model trained on it has very many points and finds slowly and inaccurately; pick an area with a clean outline, or turn on "Textured template" at the expert tier</translation>
        </message>
        <message>
            <source>这块既没什么边缘（%1%），跟周围也几乎一样亮（差 %2 灰阶）——做不出稳的模型。换一块有明显轮廓的地方，或者调光</source>
            <translation>This area has few edges (%1%) and almost the same brightness as its surroundings (%2 gray levels apart) — it cannot make a stable model. Pick an area with a clear outline, or adjust the lighting</translation>
        </message>
        <message>
            <source>框里边缘太少（%1%）：形状匹配匹的是轮廓，把要找的那个特征的轮廓边框进来</source>
            <translation>Too few edges in the region (%1%): shape matching matches outlines — include the outline of the feature you want to find</translation>
        </message>
        <message>
            <source>边缘够（%1%），但这块跟周围只差 %2 灰阶——模型能建，整幅找时容易匹到别处，建议缩一下搜索范围</source>
            <translation>Enough edges (%1%), but the area differs from its surroundings by only %2 gray levels — the model can be built, but a full-image search may match elsewhere; consider narrowing the search range</translation>
        </message>
        <message>
            <source>这块可以：边缘 %1%、与周围差 %2 灰阶</source>
            <translation>This area is fine: %1% edges, %2 gray levels from its surroundings</translation>
        </message>
        <message>
            <source>量不了：%1</source>
            <translation>Cannot measure: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ModelPage</name>
        <message>
            <source>按这五步做一个模板</source>
            <translation>Make a template in these five steps</translation>
        </message>
        <message>
            <source>模板清单（一个节点可以挂多份）</source>
            <translation>Templates (one node can hold several)</translation>
        </message>
        <message>
            <source>新增</source>
            <translation>New</translation>
        </message>
        <message>
            <source>重命名</source>
            <translation>Rename</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>去做</source>
            <translation>Go</translation>
        </message>
        <message>
            <source>自动建议模型区</source>
            <translation>Suggest Model Region</translation>
        </message>
        <message>
            <source>让软件先猜一个框（按图上最显著的那一块）。猜完可以直接拖着改；猜不出来会明说，不会给一个凑合的框</source>
            <translation>Let the software guess a region first (the most distinctive area of the image). You can drag to adjust the guess; if it cannot guess it says so rather than giving a poor region</translation>
        </message>
        <message>
            <source>用标准形状建模（Mark 点）</source>
            <translation>Model from Standard Shape (Mark)</translation>
        </message>
        <message>
            <source>手边还没样品时用：按圆/方/十字/圆环合成一张图直接建模。只适合基准标记这类标准件——真实零件请用实拍图</source>
            <translation>For when no sample is at hand: synthesize a circle / square / cross / ring image and build the model from it. Only suitable for fiducial marks and similar standard features — use a real image for real parts</translation>
        </message>
        <message>
            <source>存模板…</source>
            <translation>Save Template…</translation>
        </message>
        <message>
            <source>把这个节点的模板（参考图 + 模型区 + 掩模 + 建模参数）存成一个文件夹，换节点换方案能直接装上</source>
            <translation>Save this node's template (reference image + model region + mask + model parameters) as a folder that can be loaded into another node or recipe</translation>
        </message>
        <message>
            <source>装模板…</source>
            <translation>Load Template…</translation>
        </message>
        <message>
            <source>从一个模板文件夹装到这个节点。查找参数与判定上下限不会被覆盖——那是这个工位自己的事</source>
            <translation>Load a template folder into this node. Find parameters and judge limits are not overwritten — those belong to this station</translation>
        </message>
        <message>
            <source>完成建模</source>
            <translation>Build Model</translation>
        </message>
        <message>
            <source>把当前工作图存成参考图、按模型区建模，并立刻跑一遍看效果</source>
            <translation>Save the current working image as the reference image, build the model from the model region, and run once right away to see the result</translation>
        </message>
        <message>
            <source>重做</source>
            <translation>Redo</translation>
        </message>
        <message>
            <source>用当前图重新建模</source>
            <translation>Rebuild Model from Current Image</translation>
        </message>
        <message>
            <source>上面还有没做完的步骤（带高亮圆点的那几行）</source>
            <translation>Some steps above are not done yet (the rows with a highlighted dot)</translation>
        </message>
        <message>
            <source>把这个节点的模板（参考图 + 模型区 + 掩模 + 建模参数）存成一个文件夹</source>
            <translation>Save this node's template (reference image + model region + mask + model parameters) as a folder</translation>
        </message>
        <message>
            <source>还没建过模，没有可存的模板</source>
            <translation>No model built yet; there is no template to save</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ModelSetup</name>
        <message>
            <source>① 取一张工作图</source>
            <translation>① Get a working image</translation>
        </message>
        <message>
            <source>已有工作图</source>
            <translation>Working image ready</translation>
        </message>
        <message>
            <source>点顶栏「抓当前帧」或「换图…」</source>
            <translation>Click "Grab Current Frame" or "Change Image…" on the top bar</translation>
        </message>
        <message>
            <source>② 框出模型区</source>
            <translation>② Draw the model region</translation>
        </message>
        <message>
            <source>在图上把要找的那个特征框起来。只框特征本身，别把背景圈进去</source>
            <translation>Draw a box around the feature you want to find on the image. Box only the feature itself; leave the background out</translation>
        </message>
        <message>
            <source>已框 %1×%2 px</source>
            <translation>Drawn %1×%2 px</translation>
        </message>
        <message>
            <source>③ 定搜索范围</source>
            <translation>③ Set the search range</translation>
        </message>
        <message>
            <source>本算子整幅图找，没有这一步</source>
            <translation>This tool searches the whole image; no step here</translation>
        </message>
        <message>
            <source>整幅图找。件的位置固定时改成「只在框里找」能快不少</source>
            <translation>Searches the whole image. When the part position is fixed, switching to "Search only in region" is much faster</translation>
        </message>
        <message>
            <source>已选「只在框里找」，但框还没画——先把范围框出来</source>
            <translation>"Search only in region" is selected but the region is not drawn yet — draw the range first</translation>
        </message>
        <message>
            <source>只在框里找</source>
            <translation>Search only in region</translation>
        </message>
        <message>
            <source>④ 挡掉不要的地方（可选）</source>
            <translation>④ Mask out unwanted areas (optional)</translation>
        </message>
        <message>
            <source>已设掩模与负区域</source>
            <translation>Mask and clutter region set</translation>
        </message>
        <message>
            <source>已设掩模</source>
            <translation>Mask set</translation>
        </message>
        <message>
            <source>已设负区域</source>
            <translation>Clutter region set</translation>
        </message>
        <message>
            <source>模型区里有会变的地方（喷码、反光）就用掩模挡掉</source>
            <translation>Use a mask to cover parts of the model region that change (print codes, glare)</translation>
        </message>
        <message>
            <source>⑤ 模型</source>
            <translation>⑤ Model</translation>
        </message>
        <message>
            <source>框完模型区按「确定」，模型就建好了——不用再找训练按钮</source>
            <translation>After drawing the model region, click "OK" and the model is built — no separate train button to look for</translation>
        </message>
        <message>
            <source>参考图不在了：%1。重新框一次模型区即可</source>
            <translation>The reference image is missing: %1. Just draw the model region again</translation>
        </message>
        <message>
            <source>已建好，参考图 %1</source>
            <translation>Built; reference image %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ModelSuggest</name>
        <message>
            <source>还没有工作图</source>
            <translation>No working image yet</translation>
        </message>
        <message>
            <source>图太小（%1×%2），没法猜</source>
            <translation>Image too small (%1×%2) to guess</translation>
        </message>
        <message>
            <source>这张图上分不出一个明显的目标——可能整幅都差不多亮，或者目标太小。手动框一下</source>
            <translation>No distinct target can be told apart on this image — the whole image may be about equally bright, or the target is too small. Draw the region by hand</translation>
        </message>
        <message>
            <source>按%1的那一块猜的，框住约 %2%。不对就直接拖动改</source>
            <translation>Guessed from the %1 area, covering about %2%. Drag to adjust if it is wrong</translation>
        </message>
        <message>
            <source>较亮</source>
            <translation>brighter</translation>
        </message>
        <message>
            <source>较暗</source>
            <translation>darker</translation>
        </message>
        <message>
            <source>猜不出来：%1。手动框一下</source>
            <translation>Cannot guess: %1. Draw the region by hand</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeAlign</name>
        <message>
            <source>左对齐</source>
            <translation>Align Left</translation>
        </message>
        <message>
            <source>水平居中</source>
            <translation>Center Horizontally</translation>
        </message>
        <message>
            <source>右对齐</source>
            <translation>Align Right</translation>
        </message>
        <message>
            <source>上对齐</source>
            <translation>Align Top</translation>
        </message>
        <message>
            <source>垂直居中</source>
            <translation>Center Vertically</translation>
        </message>
        <message>
            <source>下对齐</source>
            <translation>Align Bottom</translation>
        </message>
        <message>
            <source>水平等距分布</source>
            <translation>Distribute Horizontally</translation>
        </message>
        <message>
            <source>垂直等距分布</source>
            <translation>Distribute Vertically</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeItem</name>
        <message>
            <source>输出：按住拖到下一个节点连线</source>
            <translation>Output: hold and drag to the next node to connect</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>未跑</source>
            <translation>Not run</translation>
        </message>
        <message>
            <source>已停用</source>
            <translation>Disabled</translation>
        </message>
        <message>
            <source>超时</source>
            <translation>Timeout</translation>
        </message>
        <message>
            <source>读到 %1</source>
            <translation>Read %1</translation>
        </message>
        <message>
            <source>
已停用：本节点不参与运行（点标题左侧的勾选框恢复）</source>
            <translation>
Disabled: this node does not take part in runs (check the box left of the title to restore)</translation>
        </message>
        <message>
            <source>
失败原因：%1</source>
            <translation>
Failure reason: %1</translation>
        </message>
        <message>
            <source>
本配方从没设定过这个节点：参数是出厂缺省。改它的任一参数即确认</source>
            <translation>
This recipe never set this node: the parameters are factory defaults. Changing any of them confirms them</translation>
        </message>
        <message>
            <source>
引用错误：%1</source>
            <translation>
Reference error: %1</translation>
        </message>
        <message>
            <source>
引用提醒：%1</source>
            <translation>
Reference warning: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeRail</name>
        <message>
            <source>本工位节点</source>
            <translation>Nodes in This Station</translation>
        </message>
        <message>
            <source>正在图上编辑区域：请先「确定」或「取消」，再切换节点</source>
            <translation>Editing a region on the image: click "OK" or "Cancel" first, then switch nodes</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeResultView</name>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>类型</source>
            <translation>Type</translation>
        </message>
        <message>
            <source>试跑值</source>
            <translation>Trial value</translation>
        </message>
        <message>
            <source>单位</source>
            <translation>Unit</translation>
        </message>
        <message>
            <source>选中一个节点，这里列出它的全部输出和上一次试跑的值</source>
            <translation>Select a node; all its outputs and their values from the last trial run are listed here</translation>
        </message>
        <message>
            <source>「%1」没有声明输出字段</source>
            <translation>"%1" declares no output fields</translation>
        </message>
        <message>
            <source>「%1」的输出 · 值取自上一次本地试跑；引用时写「%1.字段名」</source>
            <translation>Outputs of "%1" · values from the last local trial run; refer to them as "%1.field"</translation>
        </message>
        <message>
            <source>「%1」的输出 · 点「试跑一帧」或「运行到此」后显示值</source>
            <translation>Outputs of "%1" · values appear after "Trial Run" or "Run to Here"</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeSetupBar</name>
        <message>
            <source>节点设置</source>
            <translation>Node Setup</translation>
        </message>
        <message>
            <source>工作图来源：</source>
            <translation>Working image from:</translation>
        </message>
        <message>
            <source>无工作图</source>
            <translation>No working image</translation>
        </message>
        <message>
            <source>换图…</source>
            <translation>Change Image…</translation>
        </message>
        <message>
            <source>从磁盘选一张图片当工作图（参考图/试跑都用它）</source>
            <translation>Pick an image from disk as the working image (used for the reference image and trial runs)</translation>
        </message>
        <message>
            <source>抓当前帧</source>
            <translation>Grab Current Frame</translation>
        </message>
        <message>
            <source>把这个工位产线上最近一帧取过来当工作图</source>
            <translation>Take the latest frame of this station from the line as the working image</translation>
        </message>
        <message>
            <source>逐个检测：看第几个。改参后只重跑这一个；「试跑一帧」「运行到此」照旧全跑</source>
            <translation>Per-instance inspection: which one to view. After a parameter change only this one is re-run; "Trial Run" and "Run to Here" still run everything</translation>
        </message>
        <message>
            <source>试跑一帧</source>
            <translation>Trial Run</translation>
        </message>
        <message>
            <source>用工作图在本地把这个工位的流程整条跑一遍</source>
            <translation>Run this station's whole flow locally on the working image</translation>
        </message>
        <message>
            <source>运行到此</source>
            <translation>Run to Here</translation>
        </message>
        <message>
            <source>只跑到这个节点（含）为止，后面的节点不跑</source>
            <translation>Run only up to this node (inclusive); later nodes are not run</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>保留这次改的全部参数并关窗</source>
            <translation>Keep all parameters changed this time and close the window</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>把参数退回打开这个窗口时的样子并关窗（已经训练出来的模型会按旧参数重训回去）</source>
            <translation>Restore the parameters to what they were when this window opened and close it (models already trained are retrained with the old parameters)</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>　·　已停用（试跑会跳过它）</source>
            <translation>  ·  Disabled (trial runs skip it)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeSetupController</name>
        <message>
            <source>已提交训练请求 %1/%2，下一轮生效</source>
            <translation>Training request %1/%2 submitted; takes effect on the next cycle</translation>
        </message>
        <message>
            <source>当前没有可用的图，先让工位跑一帧或取消冻结</source>
            <translation>No image available now; let the station run a frame or unfreeze first</translation>
        </message>
        <message>
            <source>创建参考图目录失败：%1</source>
            <translation>Failed to create the reference image folder: %1</translation>
        </message>
        <message>
            <source>写参考图失败：%1</source>
            <translation>Failed to write the reference image: %1</translation>
        </message>
        <message>
            <source>写参考图失败：未知异常</source>
            <translation>Failed to write the reference image: unknown exception</translation>
        </message>
        <message>
            <source>提交参考图路径失败：%1</source>
            <translation>Failed to submit the reference image path: %1</translation>
        </message>
        <message>
            <source>提交训练计数失败（建模未执行）：%1</source>
            <translation>Failed to submit the training count (model not built): %1</translation>
        </message>
        <message>
            <source>请先完成或取消当前的区域编辑</source>
            <translation>Finish or cancel the current region edit first</translation>
        </message>
        <message>
            <source>图形无效：%1</source>
            <translation>Invalid shape: %1</translation>
        </message>
        <message>
            <source>已%1 %2 笔</source>
            <translation>%1 %2 strokes in total</translation>
        </message>
        <message>
            <source>擦除，共</source>
            <translation>Erasing ·</translation>
        </message>
        <message>
            <source>加入，共</source>
            <translation>Adding ·</translation>
        </message>
        <message>
            <source>%1，已把当前工作图存成参考图</source>
            <translation>%1; the current working image was saved as the reference image</translation>
        </message>
        <message>
            <source>%1，存参考图失败：%2</source>
            <translation>%1; saving the reference image failed: %2</translation>
        </message>
        <message>
            <source>请先点「训练」保存参考图（%1）</source>
            <translation>First click "Train" to save the reference image (%1)</translation>
        </message>
        <message>
            <source>已载入现有区域，可继续追加</source>
            <translation>Existing region loaded; you can keep adding</translation>
        </message>
        <message>
            <source>选形状 → 新图形 → 拖好 → 加入</source>
            <translation>Pick a shape → New Shape → drag it into place → Add</translation>
        </message>
        <message>
            <source>按住左键在图上刷；松手即落下。当前是「%1」，点「加入」或「擦除」可换</source>
            <translation>Hold the left button and brush on the image; the stroke lands when you release. Now in "%1" mode; click "Add" or "Erase" to switch</translation>
        </message>
        <message>
            <source>擦除</source>
            <translation>Erase</translation>
        </message>
        <message>
            <source>加入</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>画不出图形（看日志）</source>
            <translation>Could not draw the shape (see the log)</translation>
        </message>
        <message>
            <source>画笔已切到「加入」——按住左键在图上刷，松手即落下</source>
            <translation>Brush switched to "Add" — hold the left button and brush on the image; the stroke lands when you release</translation>
        </message>
        <message>
            <source>先点「新图形」在图上画一笔</source>
            <translation>First click "New Shape" and draw a stroke on the image</translation>
        </message>
        <message>
            <source>这一笔没能加入（看日志）</source>
            <translation>This stroke could not be added (see the log)</translation>
        </message>
        <message>
            <source>画笔已切到「擦除」——按住左键在图上刷，松手即落下</source>
            <translation>Brush switched to "Erase" — hold the left button and brush on the image; the stroke lands when you release</translation>
        </message>
        <message>
            <source>先点「新图形」在图上画一笔要擦掉的范围</source>
            <translation>First click "New Shape" and draw the area to erase on the image</translation>
        </message>
        <message>
            <source>这一笔没能擦除（看日志）</source>
            <translation>This stroke could not be erased (see the log)</translation>
        </message>
        <message>
            <source>已还原成刚打开时的样子</source>
            <translation>Restored to how it was when opened</translation>
        </message>
        <message>
            <source>没有可撤销的图形</source>
            <translation>No shape to undo</translation>
        </message>
        <message>
            <source>负区域</source>
            <translation>clutter region</translation>
        </message>
        <message>
            <source>掩模</source>
            <translation>mask</translation>
        </message>
        <message>
            <source>写区域文件失败：%1</source>
            <translation>Failed to write the region file: %1</translation>
        </message>
        <message>
            <source>已保存%1，但提交重训失败：%2</source>
            <translation>Saved the %1, but submitting retraining failed: %2</translation>
        </message>
        <message>
            <source>已保存%1并提交重训 %2/%3</source>
            <translation>Saved the %1 and submitted retraining %2/%3</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::NodeSetupWindow</name>
        <message>
            <source>Quartz 节点设置</source>
            <translation>Quartz Node Setup</translation>
        </message>
        <message>
            <source>参数已改；</source>
            <translation>Parameters changed; </translation>
        </message>
        <message>
            <source>阈值没写进去：%1</source>
            <translation>Threshold not written: %1</translation>
        </message>
        <message>
            <source>建模</source>
            <translation>Model</translation>
        </message>
        <message>
            <source>设定</source>
            <translation>Settings</translation>
        </message>
        <message>
            <source>区域</source>
            <translation>Regions</translation>
        </message>
        <message>
            <source>容差没写进去：%1</source>
            <translation>Tolerance not written: %1</translation>
        </message>
        <message>
            <source>穴位</source>
            <translation>Cavities</translation>
        </message>
        <message>
            <source>插入字段</source>
            <translation>Insert Field</translation>
        </message>
        <message>
            <source>规则</source>
            <translation>Rules</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Judge</translation>
        </message>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>已退回打开这个窗口时的参数（%1 项）；装过的模板包与已存的参考图不会退回</source>
            <translation>Parameters restored to when this window opened (%1 items); loaded template packages and saved reference images are not restored</translation>
        </message>
        <message>
            <source>已保存%1并提交重训；</source>
            <translation>Saved the %1 and submitted retraining; </translation>
        </message>
        <message>
            <source>Quartz 节点设置 · %1 · %2</source>
            <translation>Quartz Node Setup · %1 · %2</translation>
        </message>
        <message>
            <source>请先完成或取消当前的区域编辑，再切换节点</source>
            <translation>Finish or cancel the current region edit first, then switch nodes</translation>
        </message>
        <message>
            <source>已切到节点「%1」——工作图没动，改完参数即可看结果</source>
            <translation>Switched to node "%1" — the working image is unchanged; change parameters to see the result</translation>
        </message>
        <message>
            <source>该节点尚未应用到运行，先在编辑器点『应用到运行』</source>
            <translation>This node is not applied to the run yet; first click "Apply to Run" in the editor</translation>
        </message>
        <message>
            <source>节点「%1」还没应用到运行，现在应用并继续？

（会把编辑器里这个工位的整份草稿一起生效，并重建一次运行）</source>
            <translation>Node "%1" is not applied to the run yet. Apply now and continue?

(This makes the editor's whole draft for this station take effect and rebuilds the run once)</translation>
        </message>
        <message>
            <source>已应用到运行，但方案里仍然没有节点「%1」——它可能刚被改名或删掉了</source>
            <translation>Applied to the run, but node "%1" is still not in the recipe — it may have just been renamed or deleted</translation>
        </message>
        <message>
            <source>当前帧</source>
            <translation>Current frame</translation>
        </message>
        <message>
            <source>工作图已就绪（当前帧）；改完参数点「运行到此」看效果</source>
            <translation>Working image ready (current frame); after changing parameters click "Run to Here" to see the result</translation>
        </message>
        <message>
            <source>无工作图：换图…或抓当前帧</source>
            <translation>No working image: Change Image… or Grab Current Frame</translation>
        </message>
        <message>
            <source>没有指定要编辑的 ROI 参数</source>
            <translation>No ROI parameter specified for editing</translation>
        </message>
        <message>
            <source>参数「%1」不是可在图上编辑的 ROI</source>
            <translation>Parameter "%1" is not an ROI that can be edited on the image</translation>
        </message>
        <message>
            <source>已保存参考图 %1；</source>
            <translation>Saved reference image %1; </translation>
        </message>
        <message>
            <source>请先完成或取消当前的区域编辑</source>
            <translation>Finish or cancel the current region edit first</translation>
        </message>
        <message>
            <source>请先点「确定」或「取消」结束 ROI 编辑</source>
            <translation>Click "OK" or "Cancel" to finish the ROI edit first</translation>
        </message>
        <message>
            <source>参考图（上次建模用的）</source>
            <translation>Reference image (from the last model build)</translation>
        </message>
        <message>
            <source>没有实况帧，已载入上次建模用的参考图；要用新图请点「抓当前帧」或「换图…」</source>
            <translation>No live frame, so the reference image from the last model build was loaded; to use a new image click "Grab Current Frame" or "Change Image…"</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>选择工作图</source>
            <translation>Choose Working Image</translation>
        </message>
        <message>
            <source>图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)</source>
            <translation>Image files (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;All files (*)</translation>
        </message>
        <message>
            <source>文件：%1</source>
            <translation>File: %1</translation>
        </message>
        <message>
            <source>工作图已换成 %1</source>
            <translation>Working image changed to %1</translation>
        </message>
        <message>
            <source>读图失败：%1（%2）</source>
            <translation>Failed to read the image: %1 (%2)</translation>
        </message>
        <message>
            <source>还没收到这个工位的实时帧（产线没在跑？），可以先用「换图…」</source>
            <translation>No live frame received for this station yet (is the line running?); you can use "Change Image…" for now</translation>
        </message>
        <message>
            <source>抓帧</source>
            <translation>Grabbed frame</translation>
        </message>
        <message>
            <source>已抓取当前帧当工作图</source>
            <translation>Grabbed the current frame as the working image</translation>
        </message>
        <message>
            <source>抓帧失败：%1</source>
            <translation>Failed to grab a frame: %1</translation>
        </message>
        <message>
            <source>试跑进行中，本次未自动验证；稍后点「运行到此」查看效果</source>
            <translation>A trial run is in progress, so this change was not verified automatically; click "Run to Here" later to see the result</translation>
        </message>
        <message>
            <source>方案里已经没有工位「%1」了</source>
            <translation>Station "%1" is no longer in the recipe</translation>
        </message>
        <message>
            <source>节点「%1」已不在方案里，关闭本窗口重新打开</source>
            <translation>Node "%1" is no longer in the recipe; close this window and open it again</translation>
        </message>
        <message>
            <source>这个工位的流程是空的，无可试跑</source>
            <translation>This station's flow is empty; nothing to run</translation>
        </message>
        <message>
            <source>试跑中…</source>
            <translation>Trial run…</translation>
        </message>
        <message>
            <source>运行到「%1」…</source>
            <translation>Running to "%1"…</translation>
        </message>
        <message>
            <source>看 #%1；</source>
            <translation>viewing #%1; </translation>
        </message>
        <message>
            <source>试跑完成，但没有可显示的结果</source>
            <translation>Trial run finished, but there is no result to show</translation>
        </message>
        <message>
            <source>试跑回填</source>
            <translation>Trial run result</translation>
        </message>
        <message>
            <source>节点「%1」已停用，试跑时被整个跳过，所以没有幅值曲线——到流程里把它勾上</source>
            <translation>Node "%1" is disabled and skipped entirely in trial runs, so there is no amplitude profile — enable it in the flow</translation>
        </message>
        <message>
            <source>要看幅值曲线，先在「设定 → 专家 → 输出」里勾上「输出幅值曲线」</source>
            <translation>To see the amplitude profile, first check "Output amplitude profile" under "Settings → Expert → Output"</translation>
        </message>
        <message>
            <source>（编辑期画面不刷新）</source>
            <translation> (view not refreshed while editing)</translation>
        </message>
        <message>
            <source>节点「%1」已不在新流程里，设置窗口已关闭</source>
            <translation>Node "%1" is not in the new flow; the setup window was closed</translation>
        </message>
        <message>
            <source>试跑进行中，等它跑完再点</source>
            <translation>A trial run is in progress; wait for it to finish, then click again</translation>
        </message>
        <message>
            <source>本节点在「%1」的逐个检测区里（每个件各跑一遍）：穴位只在区外的匹配上示教</source>
            <translation>This node is inside the per-instance inspection area of "%1" (run once per part): cavities can only be taught on a match outside that area</translation>
        </message>
        <message>
            <source>读不出参考图（%1）——改用当前工作图示教</source>
            <translation>Cannot read the reference image (%1) — teaching on the current working image instead</translation>
        </message>
        <message>
            <source>参考图打不成帧——改用当前工作图示教</source>
            <translation>The reference image cannot be made into a frame — teaching on the current working image instead</translation>
        </message>
        <message>
            <source>在参考图上找全部件…</source>
            <translation>Finding all parts on the reference image…</translation>
        </message>
        <message>
            <source>在当前工作图上找全部件…</source>
            <translation>Finding all parts on the current working image…</translation>
        </message>
        <message>
            <source>在当前工作图上找新件…</source>
            <translation>Finding new parts on the current working image…</translation>
        </message>
        <message>
            <source>用新模型在当前工作图上找件…</source>
            <translation>Finding parts on the current working image with the new model…</translation>
        </message>
        <message>
            <source>没跑成：%1</source>
            <translation>Did not run: %1</translation>
        </message>
        <message>
            <source>本节点这一轮没出位置——先「运行到此」看哪里不对</source>
            <translation>This node produced no position this round — first use "Run to Here" to see what is wrong</translation>
        </message>
        <message>
            <source>本节点这一轮没出位置（%1）——先「运行到此」看哪里不对</source>
            <translation>This node produced no position this round (%1) — first use "Run to Here" to see what is wrong</translation>
        </message>
        <message>
            <source>（替换了原来的 %1 个）</source>
            <translation> (replaced the previous %1)</translation>
        </message>
        <message>
            <source>只有一个穴、这次也只找到一个件，定不出间距——直接重新示教，或先把容差填上</source>
            <translation>Only one cavity, and only one part found this time, so no spacing can be determined — teach again, or fill in the tolerance first</translation>
        </message>
        <message>
            <source>这次找到的 %1 个件都在已有的穴上，没有新件可补</source>
            <translation>All %1 parts found this time are on existing cavities; no new parts to add</translation>
        </message>
        <message>
            <source>补了 %1 个新穴（%2–%3 号，已有的号不动）</source>
            <translation>Added %1 new cavities (%2–%3; existing numbers unchanged)</translation>
        </message>
        <message>
            <source>当前工作图上没找到件——换一张整盘的图再归位</source>
            <translation>No parts found on the current working image — use a full-tray image and realign again</translation>
        </message>
        <message>
            <source>找到的 %1 个件离哪个穴都超过容差——模型改动太大，重新示教吧</source>
            <translation>All %1 parts found are farther than the tolerance from every cavity — the model changed too much; teach again</translation>
        </message>
        <message>
            <source>按新模型重新归位：%1 个穴里 %2 个找到了对应的件</source>
            <translation>Realigned with the new model: %2 of %1 cavities found a matching part</translation>
        </message>
        <message>
            <source>，其余 %1 个附近没找到、位置没动——核对一下</source>
            <translation>; the other %1 had no part nearby and did not move — check them</translation>
        </message>
        <message>
            <source>没写进去（%1）：%2</source>
            <translation>Not written (%1): %2</translation>
        </message>
        <message>
            <source>当前编辑：模板「%1」</source>
            <translation>Editing: template "%1"</translation>
        </message>
        <message>
            <source>模板「%1」已%2</source>
            <translation>Template "%1" %2</translation>
        </message>
        <message>
            <source>启用</source>
            <translation>enabled</translation>
        </message>
        <message>
            <source>停用</source>
            <translation>disabled</translation>
        </message>
        <message>
            <source>已新增模板「%1」——在图上框出它的模型区就完成了</source>
            <translation>Added template "%1" — draw its model region on the image to finish</translation>
        </message>
        <message>
            <source>删除模板「%1」？
（清单里的这一条会去掉；盘上已经训好的模型文件不动）</source>
            <translation>Delete template "%1"?
(This entry is removed from the list; model files already trained on disk are left alone)</translation>
        </message>
        <message>
            <source>模板清单已清空——这个节点回到单模板模式</source>
            <translation>Template list cleared — this node is back to single-template mode</translation>
        </message>
        <message>
            <source>已删除模板「%1」</source>
            <translation>Deleted template "%1"</translation>
        </message>
        <message>
            <source>重命名模板</source>
            <translation>Rename Template</translation>
        </message>
        <message>
            <source>新名字（查找结果里就报这个名字）：</source>
            <translation>New name (reported in the find results):</translation>
        </message>
        <message>
            <source>已重命名为「%1」</source>
            <translation>Renamed to "%1"</translation>
        </message>
        <message>
            <source>先取一张工作图：点顶栏「抓当前帧」或「换图…」</source>
            <translation>First get a working image: click "Grab Current Frame" or "Change Image…" on the top bar</translation>
        </message>
        <message>
            <source>工作图读不出图幅，换一张试试</source>
            <translation>Cannot read the size of the working image; try another one</translation>
        </message>
        <message>
            <source>已替你摆好模型框（%1）。拖到位后点「确定」就建好模型</source>
            <translation>A model region was placed for you (%1). Drag it into place and click "OK" to build the model</translation>
        </message>
        <message>
            <source>没猜出明显的目标，先给了一个图正中的框。拖到要找的特征上，点「确定」就建好模型</source>
            <translation>No distinct target found, so a region in the center of the image was given. Drag it onto the feature you want to find and click "OK" to build the model</translation>
        </message>
        <message>
            <source>存模板到文件夹</source>
            <translation>Save Template to Folder</translation>
        </message>
        <message>
            <source>模板已存到 %1</source>
            <translation>Template saved to %1</translation>
        </message>
        <message>
            <source>选一个模板文件夹</source>
            <translation>Choose a Template Folder</translation>
        </message>
        <message>
            <source>模板已装载并重新建模</source>
            <translation>Template loaded and model rebuilt</translation>
        </message>
        <message>
            <source>用标准形状建模</source>
            <translation>Model from Standard Shape</translation>
        </message>
        <message>
            <source>内径比例</source>
            <translation>Inner diameter ratio</translation>
        </message>
        <message>
            <source>亮图形 / 暗底</source>
            <translation>Bright shape / dark background</translation>
        </message>
        <message>
            <source>暗图形 / 亮底</source>
            <translation>Dark shape / bright background</translation>
        </message>
        <message>
            <source>形状</source>
            <translation>Shape</translation>
        </message>
        <message>
            <source>尺寸（外接）</source>
            <translation>Size (bounding)</translation>
        </message>
        <message>
            <source>极性</source>
            <translation>Polarity</translation>
        </message>
        <message>
            <source>臂宽比例</source>
            <translation>Arm width ratio</translation>
        </message>
        <message>
            <source>标准形状：%1 %2 px</source>
            <translation>Standard shape: %1 %2 px</translation>
        </message>
        <message>
            <source>已按标准形状（%1 %2 px）建模</source>
            <translation>Model built from a standard shape (%1 %2 px)</translation>
        </message>
        <message>
            <source>本节点 --</source>
            <translation>This node --</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::OutputPage</name>
        <message>
            <source>勾选要送给上位机/PLC 的字段，随方案保存。（当前版本发送算子仍发全部结果，勾选在输出分配接通后生效）</source>
            <translation>Check the fields to send to the host / PLC; saved with the recipe. (The send tools still send all results in this version; the checks take effect once output assignment is connected)</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>  [多值]</source>
            <translation>  [multi-value]</translation>
        </message>
        <message>
            <source>这个节点没有可输出的字段</source>
            <translation>This node has no fields to output</translation>
        </message>
        <message>
            <source>没存进方案：%1</source>
            <translation>Not saved to the recipe: %1</translation>
        </message>
        <message>
            <source>已保存 %1 个输出字段（输出分配接通后生效）</source>
            <translation>Saved %1 output fields (effective once output assignment is connected)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PanelConfigDialog</name>
        <message>
            <source>添加控件</source>
            <translation>Add Widget</translation>
        </message>
        <message>
            <source>种类</source>
            <translation>Kind</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>结果键</source>
            <translation>Result key</translation>
        </message>
        <message>
            <source>动作</source>
            <translation>Action</translation>
        </message>
        <message>
            <source>留空按「工位 · 结果键」/ 动作名</source>
            <translation>Leave empty to use "station · result key" / the action name</translation>
        </message>
        <message>
            <source>标题</source>
            <translation>Title</translation>
        </message>
        <message>
            <source>添加</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>（整个工位的判定）</source>
            <translation>(verdict of the whole station)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PasswordPolicy</name>
        <message>
            <source>两次输入的口令不一致</source>
            <translation>The two passwords do not match</translation>
        </message>
        <message>
            <source>口令至少 %1 位</source>
            <translation>The password needs at least %1 characters</translation>
        </message>
        <message>
            <source>口令不能与用户名相同</source>
            <translation>The password cannot be the same as the user name</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PersistFooter</name>
        <message>
            <source>存图 关</source>
            <translation>Image saving off</translation>
        </message>
        <message>
            <source>落盘总开关关着：不写库、不存图（系统设置 → 存储与存图）</source>
            <translation>Persistence master switch is off: no database records, no images (System Settings → Storage and Image Saving)</translation>
        </message>
        <message>
            <source>不落盘</source>
            <translation>Not persisting</translation>
        </message>
        <message>
            <source>落盘出口没有起来</source>
            <translation>Persistence service did not start</translation>
        </message>
        <message>
            <source>数据根：%1</source>
            <translation>Data root: %1</translation>
        </message>
        <message>
            <source>存图：%1</source>
            <translation>Image saving: %1</translation>
        </message>
        <message>
            <source>图占用 %1%2（其中回放 %3）；数据盘剩余 %4</source>
            <translation>Images use %1%2 (replay %3); data disk free %4</translation>
        </message>
        <message>
            <source> / 上限 %1</source>
            <translation> / limit %1</translation>
        </message>
        <message>
            <source>今天（%1）：%2 行记录、%3 张图</source>
            <translation>Today (%1): %2 records, %3 images</translation>
        </message>
        <message>
            <source>没存成：被拒 %1 张（写图跟不上或在途满）、停存 %2 张（闸门关着）</source>
            <translation>Not saved: %1 rejected (writer behind or queue full), %2 held back (gate closed)</translation>
        </message>
        <message>
            <source>写失败 %1 张：%2</source>
            <translation>%1 failed to write: %2</translation>
        </message>
        <message>
            <source>记录库 %1%2</source>
            <translation>Record database %1%2</translation>
        </message>
        <message>
            <source>（没打开）</source>
            <translation> (not open)</translation>
        </message>
        <message>
            <source>没落库：失败 %1 行、提交丢失 %2 行、被拒 %3 行：%4</source>
            <translation>Not recorded: %1 failed, %2 lost on commit, %3 rejected: %4</translation>
        </message>
        <message>
            <source>写库关着</source>
            <translation>Database writing off</translation>
        </message>
        <message>
            <source>闸门：OK %1 / NG %2（%3）</source>
            <translation>Gate: OK %1 / NG %2 (%3)</translation>
        </message>
        <message>
            <source>开</source>
            <translation>on</translation>
        </message>
        <message>
            <source>关</source>
            <translation>off</translation>
        </message>
        <message>
            <source>最近清理：%1</source>
            <translation>Last cleanup: %1</translation>
        </message>
        <message>
            <source>按容量删掉过 %1 张 NG 图（配额不够）</source>
            <translation>Deleted %1 NG images for space (quota too small)</translation>
        </message>
        <message>
            <source>清理时 %1 个文件删不掉（被占用？）</source>
            <translation>%1 files could not be deleted during cleanup (in use?)</translation>
        </message>
        <message>
            <source>按天清理已暂停：%1（系统设置 → 存储与存图里确认日期后恢复）</source>
            <translation>Daily cleanup paused: %1 (confirm the date in System Settings → Storage and Image Saving to resume)</translation>
        </message>
        <message>
            <source>存储配置有误：清理只关闸、不删（见日志）</source>
            <translation>Storage configuration invalid: cleanup only closes the gate and deletes nothing (see log)</translation>
        </message>
        <message>
            <source>数据根目录已改，重启后生效</source>
            <translation>Data root changed; takes effect after restart</translation>
        </message>
        <message>
            <source>写库失败</source>
            <translation>Database write failed</translation>
        </message>
        <message>
            <source>存图已停：%1</source>
            <translation>Image saving stopped: %1</translation>
        </message>
        <message>
            <source>OK 图已停：%1</source>
            <translation>OK images stopped: %1</translation>
        </message>
        <message>
            <source>清理已暂停</source>
            <translation>Cleanup paused</translation>
        </message>
        <message>
            <source>存图被拒 %1</source>
            <translation>Images rejected %1</translation>
        </message>
        <message>
            <source>存图失败 %1</source>
            <translation>Image save failed %1</translation>
        </message>
        <message>
            <source>写库丢过 %1 行</source>
            <translation>Database lost %1 rows</translation>
        </message>
        <message>
            <source>存图 %1</source>
            <translation>Images %1</translation>
        </message>
        <message>
            <source> · 余 %1</source>
            <translation> · %1 free</translation>
        </message>
        <message>
            <source>存图</source>
            <translation>Images</translation>
        </message>
        <message>
            <source>本机不落盘：%1</source>
            <translation>This machine does not persist: %1</translation>
        </message>
        <message>
            <source>存图已停（%1）：NG 图也不再存</source>
            <translation>Image saving stopped (%1): NG images are no longer saved either</translation>
        </message>
        <message>
            <source>OK 图已停存（%1），NG 图还在存</source>
            <translation>OK images stopped (%1); NG images are still saved</translation>
        </message>
        <message>
            <source>清盘</source>
            <translation>Cleanup</translation>
        </message>
        <message>
            <source>按天清理已暂停：系统日期可疑，确认无误后在存储设置里恢复</source>
            <translation>Daily cleanup paused: the system date looks wrong; resume in storage settings once confirmed</translation>
        </message>
        <message>
            <source>写库</source>
            <translation>Database</translation>
        </message>
        <message>
            <source>记录库打不开：本班的检测记录没有落库</source>
            <translation>Record database cannot be opened: inspection records of this shift are not stored</translation>
        </message>
        <message>
            <source>有图没存成：写图跟不上、在途满或闸门关着（张数见底栏「存图」格）</source>
            <translation>Some images were not saved: writer behind, queue full or gate closed (counts in the "Images" cell of the bottom bar)</translation>
        </message>
        <message>
            <source>有图写盘失败（原因见底栏「存图」格的提示与日志）</source>
            <translation>Some images failed to write (see the tooltip of the "Images" cell and the log)</translation>
        </message>
        <message>
            <source>有检测记录没落库（原因见底栏「存图」格的提示与日志）</source>
            <translation>Some inspection records were not stored (see the tooltip of the "Images" cell and the log)</translation>
        </message>
        <message>
            <source>配额不够，按容量删了 NG 图：调大配额或把数据根换到大盘</source>
            <translation>Quota too small; NG images were deleted for space: raise the quota or move the data root to a larger disk</translation>
        </message>
        <message>
            <source>清理时有图删不掉（被看图软件或杀毒占用？），稍后自动再试</source>
            <translation>Some images could not be deleted during cleanup (held by an image viewer or antivirus?); will retry automatically</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PixelReadout</name>
        <message>
            <source> · 灰度 </source>
            <translation> · gray </translation>
        </message>
        <message>
            <source>底图</source>
            <translation>Base image</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PreviewStrip</name>
        <message>
            <source>底图</source>
            <translation>Base image</translation>
        </message>
        <message>
            <source>工作图——训练、画 ROI 用的就是这张。带本节点的叠加</source>
            <translation>Working image — the one used for training and drawing ROIs. With this node's overlay</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>本节点真正读的那张图（参数 imageFrom 指的，比如上游预处理的输出）。带本节点的叠加——算子的叠加坐标就在这张图上</source>
            <translation>The image this node actually reads (the one parameter imageFrom points to, e.g. the output of an upstream preprocessing step). With this node's overlay — the tool's overlay coordinates are on this image</translation>
        </message>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>本节点这一轮写出的图。不画叠加：叠加的坐标在输入图上，镜像、旋转、摆正之后图幅可能不变、坐标却变了，画上去会偏</source>
            <translation>The image this node wrote this round. No overlay: overlay coordinates are on the input image; after mirroring, rotating or deskewing the size may stay the same while coordinates change, so drawing it would be offset</translation>
        </message>
        <message>
            <source>这个节点写出了不止一张图，选看哪一张</source>
            <translation>This node wrote more than one image; choose which one to view</translation>
        </message>
        <message>
            <source>底图 5472×3648 · x 5471 y 3647 · 灰度 255</source>
            <translation>Base image 5472×3648 · x 5471 y 3647 · gray 255</translation>
        </message>
        <message>
            <source>鼠标所在像素。读的是画面上这张底图——节点设置窗口里它是源图，不一定是这个节点实际读的那张（例如经过预处理之后的）</source>
            <translation>The pixel under the mouse. It reads the base image shown — in the node setup window that is the source image, not necessarily the one this node actually reads (e.g. after preprocessing)</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>矩形</source>
            <translation>Rectangle</translation>
        </message>
        <message>
            <source>旋转矩形</source>
            <translation>Rotated rectangle</translation>
        </message>
        <message>
            <source>圆</source>
            <translation>Circle</translation>
        </message>
        <message>
            <source>多边形</source>
            <translation>Polygon</translation>
        </message>
        <message>
            <source>自由路径</source>
            <translation>Freehand</translation>
        </message>
        <message>
            <source>全图填充</source>
            <translation>Fill whole image</translation>
        </message>
        <message>
            <source>顶点 </source>
            <translation>Vertices </translation>
        </message>
        <message>
            <source>画笔 </source>
            <translation>Brush </translation>
        </message>
        <message>
            <source>新图形</source>
            <translation>New Shape</translation>
        </message>
        <message>
            <source>加入</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>擦除</source>
            <translation>Erase</translation>
        </message>
        <message>
            <source>先点「新图形」画一个，再点这里把它从区域里减掉</source>
            <translation>First click "New Shape" and draw one, then click here to subtract it from the region</translation>
        </message>
        <message>
            <source>撤销</source>
            <translation>Undo</translation>
        </message>
        <message>
            <source>还原</source>
            <translation>Restore</translation>
        </message>
        <message>
            <source>丢掉这一轮画的全部笔，回到刚打开时的样子（盘上原有的那份留着）</source>
            <translation>Discard every stroke drawn this time and go back to how it was when opened (the copy on disk is kept)</translation>
        </message>
        <message>
            <source>清空</source>
            <translation>Clear</translation>
        </message>
        <message>
            <source>清成空白——连盘上原有的那份一起清掉</source>
            <translation>Clear to blank — including the copy on disk</translation>
        </message>
        <message>
            <source>完成</source>
            <translation>Done</translation>
        </message>
        <message>
            <source>预览</source>
            <translation>Preview</translation>
        </message>
        <message>
            <source>预览 · %1</source>
            <translation>Preview · %1</translation>
        </message>
        <message>
            <source> · 输入：%1</source>
            <translation> · input: %1</translation>
        </message>
        <message>
            <source> · 输出：%1（不画叠加）</source>
            <translation> · output: %1 (no overlay)</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ProfileChart</name>
        <message>
            <source>运行到此后这里显示灰度剖面与边候选</source>
            <translation>After "Run to Here" the gray profile and edge candidates are shown here</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ProfileMath</name>
        <message>
            <source>阈值 %1 · %2 / %3 个候选过阈值 · 拖红线改阈值</source>
            <translation>Threshold %1 · %2 / %3 candidates above threshold · drag the red line to change the threshold</translation>
        </message>
        <message>
            <source>幅值曲线 · %1 · %2</source>
            <translation>Amplitude profile · %1 · %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PropertyModel</name>
        <message>
            <source>键名 %1</source>
            <translation>Key %1</translation>
        </message>
        <message>
            <source>范围 %1 ~ %2%3</source>
            <translation>Range %1 ~ %2%3</translation>
        </message>
        <message>
            <source>缺省 %1%2</source>
            <translation>Default %1%2</translation>
        </message>
        <message>
            <source>只能取奇数</source>
            <translation>Odd values only</translation>
        </message>
        <message>
            <source>可选 %1</source>
            <translation>Options %1</translation>
        </message>
        <message>
            <source>缺省 %1</source>
            <translation>Default %1</translation>
        </message>
        <message>
            <source>是</source>
            <translation>Yes</translation>
        </message>
        <message>
            <source>否</source>
            <translation>No</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>（未指定）</source>
            <translation>(not set)</translation>
        </message>
        <message>
            <source>%1（当前值，已不在流程里）</source>
            <translation>%1 (current value, no longer in the flow)</translation>
        </message>
        <message>
            <source>当前身份不能改参数，请重新登录工程师账号</source>
            <translation>The current user cannot change parameters; log in again as an engineer</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::PropertyPanel</name>
        <message>
            <source>选择%1</source>
            <translation>Select %1</translation>
        </message>
        <message>
            <source>勾选要用的图，&lt;b&gt;从上到下的顺序就是层序&lt;/b&gt;；用「上移 / 下移」调整。</source>
            <translation>Check the images to use; &lt;b&gt;the top-to-bottom order is the layer order&lt;/b&gt;. Use "Move Up / Move Down" to adjust.</translation>
        </message>
        <message>
            <source>上移</source>
            <translation>Move Up</translation>
        </message>
        <message>
            <source>下移</source>
            <translation>Move Down</translation>
        </message>
        <message>
            <source>…另有 %1 条</source>
            <translation>…and %1 more</translation>
        </message>
        <message>
            <source>未选中节点</source>
            <translation>No node selected</translation>
        </message>
        <message>
            <source>参数</source>
            <translation>Parameter</translation>
        </message>
        <message>
            <source>值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>仍然写入</source>
            <translation>Write Anyway</translation>
        </message>
        <message>
            <source>现场</source>
            <translation>Field</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Judge</translation>
        </message>
        <message>
            <source>专家</source>
            <translation>Expert</translation>
        </message>
        <message>
            <source>显示</source>
            <translation>Display</translation>
        </message>
        <message>
            <source>是</source>
            <translation>Yes</translation>
        </message>
        <message>
            <source>否</source>
            <translation>No</translation>
        </message>
        <message>
            <source>选择…</source>
            <translation>Choose…</translation>
        </message>
        <message>
            <source>选…</source>
            <translation>Pick…</translation>
        </message>
        <message>
            <source>从上游节点与它们的输出里选</source>
            <translation>Pick from upstream nodes and their outputs</translation>
        </message>
        <message>
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
        <message>
            <source>所有文件 (*)</source>
            <translation>All files (*)</translation>
        </message>
        <message>
            <source>在图上编辑</source>
            <translation>Edit on Image</translation>
        </message>
        <message>
            <source>没有写入——这样填会让运行中的方案读不到：
%1
确认无误可点「仍然写入」</source>
            <translation>Not written — with this value the running recipe cannot read it:
%1
If you are sure, click "Write Anyway"</translation>
        </message>
        <message>
            <source>（编辑器里有这个名字，还没应用到运行——先点「应用到运行」，或填运行中的名字）</source>
            <translation> (this name exists in the editor but is not applied to the run yet — click "Apply to Run" first, or enter the running name)</translation>
        </message>
        <message>
            <source>（编辑器里有这个名字，还没应用到运行）</source>
            <translation> (this name exists in the editor but is not applied to the run yet)</translation>
        </message>
        <message>
            <source>引用问题（运行中的方案）：
%1</source>
            <translation>Reference problems (running recipe):
%1</translation>
        </message>
        <message>
            <source>拒绝：%1</source>
            <translation>Rejected: %1</translation>
        </message>
        <message>
            <source>已修正：%1</source>
            <translation>Corrected: %1</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RailBar</name>
        <message>
            <source>%1  未跑</source>
            <translation>%1  not run</translation>
        </message>
        <message>
            <source>未运行</source>
            <translation>Not run</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>节点</source>
            <translation>Node</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RecipeDiff</name>
        <message>
            <source>开</source>
            <translation>on</translation>
        </message>
        <message>
            <source>关</source>
            <translation>off</translation>
        </message>
        <message>
            <source>（文件不在）</source>
            <translation>(file missing)</translation>
        </message>
        <message>
            <source>清单 %1 项</source>
            <translation>list of %1 items</translation>
        </message>
        <message>
            <source>{…} %1 个键</source>
            <translation>{…} %1 keys</translation>
        </message>
        <message>
            <source>（文件内容不同）</source>
            <translation>(file contents differ)</translation>
        </message>
        <message>
            <source>（清单内容不同）</source>
            <translation>(list contents differ)</translation>
        </message>
        <message>
            <source>节点只在一边的流程里</source>
            <translation>Node exists in only one of the flows</translation>
        </message>
        <message>
            <source>算子类型不同</source>
            <translation>Tool types differ</translation>
        </message>
        <message>
            <source>节点启用</source>
            <translation>Node enabled</translation>
        </message>
        <message>
            <source>启用</source>
            <translation>Enabled</translation>
        </message>
        <message>
            <source>停用</source>
            <translation>Disabled</translation>
        </message>
        <message>
            <source>这份配方没设定过这个节点（按缺省跑）</source>
            <translation>This recipe never set this node (runs with defaults)</translation>
        </message>
        <message>
            <source>未设定</source>
            <translation>Not set</translation>
        </message>
        <message>
            <source>已设定</source>
            <translation>Set</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RecipeDiffDialog</name>
        <message>
            <source>节点</source>
            <translation>Node</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Judge</translation>
        </message>
        <message>
            <source>现场</source>
            <translation>Field</translation>
        </message>
        <message>
            <source>专家</source>
            <translation>Expert</translation>
        </message>
        <message>
            <source>隐藏</source>
            <translation>Hidden</translation>
        </message>
        <message>
            <source>配方对比</source>
            <translation>Recipe Comparison</translation>
        </message>
        <message>
            <source>A：%1</source>
            <translation>A: %1</translation>
        </message>
        <message>
            <source>B：%1</source>
            <translation>B: %1</translation>
        </message>
        <message>
            <source>两份挂的流程不同（A：%1 / B：%2），只按同名节点逐键比较</source>
            <translation>The two use different flows (A: %1 / B: %2); only nodes with the same name are compared key by key</translation>
        </message>
        <message>
            <source>两份的参数完全相同</source>
            <translation>The two have identical parameters</translation>
        </message>
        <message>
            <source>相差 %1 项（其中判定参数 %2 项）</source>
            <translation>%1 differences (%2 of them judge parameters)</translation>
        </message>
        <message>
            <source>显示相同的参数</source>
            <translation>Show identical parameters</translation>
        </message>
        <message>
            <source>写</source>
            <translation>Write</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>参数</source>
            <translation>Parameter</translation>
        </message>
        <message>
            <source>档</source>
            <translation>Tier</translation>
        </message>
        <message>
            <source>模板、参考图、掩模这类文件按**内容**比：另存为改了路径前缀不算差异，同名文件被重训过才算。没设定过的节点按缺省跑，只标一行、不逐项比。显示档与按钮不参与比较。</source>
            <translation>Files such as templates, reference images and masks are compared by **content**: a path prefix changed by Save As is not a difference; only a retrained file with the same name is. Nodes never set run with defaults and get one row, not an item-by-item comparison. Display-tier parameters and buttons are not compared.</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>把勾选的 A 值写入其它配方…</source>
            <translation>Write Checked A Values to Other Recipes…</translation>
        </message>
        <message>
            <source>把表里勾上的行、按 A（正在跑那份）的现值，写进同一流程的其它配方文件。不动正在跑的这份；目标配方下次换型时生效；写之前先备份</source>
            <translation>Write the checked rows, with the current values of A (the running recipe), into the other recipe files of the same flow. The running recipe is not changed; the target recipes take effect at their next changeover; each file is backed up before writing</translation>
        </message>
        <message>
            <source>写入其它配方</source>
            <translation>Write to Other Recipes</translation>
        </message>
        <message>
            <source>表里一行都没勾。勾上要推的参数（第一列）再点</source>
            <translation>No rows are checked. Check the parameters to push (first column), then click again</translation>
        </message>
        <message>
            <source>判定档或从机工位：缺省不勾，要推就勾上</source>
            <translation>Judge tier or slave station: unchecked by default; check it to push</translation>
        </message>
        <message>
            <source>整节点的差异，没有可推的值</source>
            <translation>Whole-node difference; no value to push</translation>
        </message>
        <message>
            <source>文件 / 区域 / 模板类参数不推：模板用模板包搬，区域随尺寸各配各的</source>
            <translation>File / region / template parameters are not pushed: move templates with a template package; regions are set per size</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RecipePush</name>
        <message>
            <source>（未写，按缺省）</source>
            <translation>(not written, default)</translation>
        </message>
        <message>
            <source>%1/%2：这份配方没设定过这个节点（按缺省跑），整节点跳过</source>
            <translation>%1/%2: this recipe never set this node (runs with defaults); whole node skipped</translation>
        </message>
        <message>
            <source>%1/%2.%3：算子「%4」未注册，无法按规格校验</source>
            <translation>%1/%2.%3: tool "%4" is not registered; cannot validate against its spec</translation>
        </message>
        <message>
            <source>%1/%2.%3：%4</source>
            <translation>%1/%2.%3: %4</translation>
        </message>
        <message>
            <source>超出这个参数的范围，按规格写成 %1</source>
            <translation>outside the range of this parameter; written as %1 per the spec</translation>
        </message>
        <message>
            <source>「%1」：写 %2 项%3</source>
            <translation>"%1": write %2 items%3</translation>
        </message>
        <message>
            <source>，跳过 %1 项</source>
            <translation>, skip %1</translation>
        </message>
        <message>
            <source>    %1/%2.%3：%4 → %5</source>
            <translation>    %1/%2.%3: %4 → %5</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>    跳过：%1</source>
            <translation>    Skipped: %1</translation>
        </message>
        <message>
            <source>    （值都一样，不用写）</source>
            <translation>    (values identical, nothing to write)</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>备份 %1 失败，未写入</source>
            <translation>Backup of %1 failed; not written</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RecipePushDialog</name>
        <message>
            <source>写入其它配方</source>
            <translation>Write to Other Recipes</translation>
        </message>
        <message>
            <source>把勾选的 %1 项参数（正在跑那份的现值）写进下面勾选的配方文件。只改文件，不动正在跑的这份（要改它去属性面板）；目标配方下次换型时生效。写之前会先备份原文件（.bak-时间）。</source>
            <translation>Write the %1 checked parameters (current values of the running recipe) into the recipe files checked below. Only the files change; the running recipe is untouched (change it in the property panel); the target recipes take effect at their next changeover. Each original file is backed up first (.bak-time).</translation>
        </message>
        <message>
            <source>会写什么（按目标文件此刻的内容算）：</source>
            <translation>What will be written (based on the target files as they are now):</translation>
        </message>
        <message>
            <source>写入</source>
            <translation>Write</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>读不了这份配方：%1</source>
            <translation>Cannot read this recipe: %1</translation>
        </message>
        <message>
            <source>（没有勾选目标配方）</source>
            <translation>(no target recipe checked)</translation>
        </message>
        <message>
            <source>「%1」：读不了，没写（%2）</source>
            <translation>"%1": cannot read, not written (%2)</translation>
        </message>
        <message>
            <source>「%1」：值都一样，没写</source>
            <translation>"%1": values identical, not written</translation>
        </message>
        <message>
            <source>「%1」：没写成（%2）</source>
            <translation>"%1": write failed (%2)</translation>
        </message>
        <message>
            <source>「%1」：已写 %2 项，原文件已备份</source>
            <translation>"%1": %2 items written; original backed up</translation>
        </message>
        <message>
            <source>

有配方没写成，详见日志</source>
            <translation>

Some recipes were not written; see the log</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RegionEditSession</name>
        <message>
            <source>负区域编辑</source>
            <translation>Clutter region editing</translation>
        </message>
        <message>
            <source>掩模编辑</source>
            <translation>Mask editing</translation>
        </message>
        <message>
            <source>未知图形：%1</source>
            <translation>Unknown shape: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RegionPage</name>
        <message>
            <source>形状</source>
            <translation>Shape</translation>
        </message>
        <message>
            <source>换形状后，下面列出的就是那种形状的区域；各形状的区域各自保存，切回去还在</source>
            <translation>After changing the shape, the regions listed below are for that shape; each shape keeps its own regions, which are still there when you switch back</translation>
        </message>
        <message>
            <source>在图上编辑</source>
            <translation>Edit on Image</translation>
        </message>
        <message>
            <source>在工作图上拖手柄改这个区域；确定后写回方案</source>
            <translation>Drag the handles on the working image to change this region; it is written to the recipe on OK</translation>
        </message>
        <message>
            <source>这个工具没有可编辑的区域</source>
            <translation>This tool has no editable regions</translation>
        </message>
        <message>
            <source>当前形状没有对应的区域参数——换一种形状，或检查方案文件</source>
            <translation>The current shape has no matching region parameter — pick another shape, or check the recipe file</translation>
        </message>
        <message>
            <source>区域坐标相对基准坐标系：节点接了位置修正时，区域随零件走</source>
            <translation>Region coordinates are relative to the base coordinate system: when the node has position correction, the region moves with the part</translation>
        </message>
        <message>
            <source>改形状失败：%1</source>
            <translation>Failed to change the shape: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::Role</name>
        <message>
            <source>操作员</source>
            <translation>Operator</translation>
        </message>
        <message>
            <source>工程师</source>
            <translation>Engineer</translation>
        </message>
        <message>
            <source>管理员</source>
            <translation>Administrator</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RulesPage</name>
        <message>
            <source>名称</source>
            <translation>Name</translation>
        </message>
        <message>
            <source>表达式</source>
            <translation>Expression</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>级别</source>
            <translation>Level</translation>
        </message>
        <message>
            <source>单位</source>
            <translation>Unit</translation>
        </message>
        <message>
            <source>试算值</source>
            <translation>Trial value</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Verdict</translation>
        </message>
        <message>
            <source>每条规则算一个值：结果是数按上下限判（空 = 不限），是真假按真判。引用上游写 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总。级别「提示」越限只提示、不判 NG。整张表写对了才写进方案；运行到此之后试算栏给出每条的值与判定。</source>
            <translation>Each rule computes one value: a number is judged against the limits (empty = unlimited), a true/false value passes when true. Refer to upstream results as {node.field}; for multiple values use [k] to take one, or min / max / sum / avg / count to combine them. Level "Warn" only warns when out of range and does not judge NG. The table is written to the recipe only when every row is correct; after "Run to Here" the trial columns show each rule's value and verdict.</translation>
        </message>
        <message>
            <source>原文…</source>
            <translation>Text…</translation>
        </message>
        <message>
            <source>直接看 / 改规则的 JSON 原文</source>
            <translation>View / edit the JSON text of the rules directly</translation>
        </message>
        <message>
            <source>添加</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>上移</source>
            <translation>Move Up</translation>
        </message>
        <message>
            <source>下移</source>
            <translation>Move Down</translation>
        </message>
        <message>
            <source>选中一行，在这里写表达式，如 abs({卡尺1.x} - {卡尺2.x})</source>
            <translation>Select a row and write its expression here, e.g. abs({Caliper1.x} - {Caliper2.x})</translation>
        </message>
        <message>
            <source>插入字段…</source>
            <translation>Insert Field…</translation>
        </message>
        <message>
            <source>从上游节点的输出里选一个，插到光标处</source>
            <translation>Pick one of the upstream nodes' outputs and insert it at the cursor</translation>
        </message>
        <message>
            <source>写回原文</source>
            <translation>Write Back Text</translation>
        </message>
        <message>
            <source>原文拆得开、每条都写对了才写进方案</source>
            <translation>Written to the recipe only if the text can be split into rules and every rule is correct</translation>
        </message>
        <message>
            <source>表格</source>
            <translation>Table</translation>
        </message>
        <message>
            <source>%1。先在原文里改好（写回原文），表格才打得开</source>
            <translation>%1. Fix it in the text first (Write Back Text) before the table can open</translation>
        </message>
        <message>
            <source>提示</source>
            <translation>Warn</translation>
        </message>
        <message>
            <source>NG：越限判不合格；提示：越限只提示、不判 NG</source>
            <translation>NG: out of range judges NG; Warn: out of range only warns, not NG</translation>
        </message>
        <message>
            <source>没接上写回（内部错误）</source>
            <translation>Write-back not connected (internal error)</translation>
        </message>
        <message>
            <source>没写进方案：%1</source>
            <translation>Not written to the recipe: %1</translation>
        </message>
        <message>
            <source>已写进方案（%1 条规则）；运行到此之后试算栏更新</source>
            <translation>Written to the recipe (%1 rules); the trial columns update after "Run to Here"</translation>
        </message>
        <message>
            <source>有 %1 条规则没写对，改好了才写进方案（产线仍用上一份）：%2</source>
            <translation>%1 rules are not correct; they are written to the recipe once fixed (the line keeps using the previous version): %2</translation>
        </message>
        <message>
            <source>原文模式：改完点「写回原文」；切回表格前原文要拆得开</source>
            <translation>Text mode: after editing click "Write Back Text"; the text must split into rules before switching back to the table</translation>
        </message>
        <message>
            <source>%1，还不能切回表格</source>
            <translation>%1; cannot switch back to the table yet</translation>
        </message>
        <message>
            <source>%1，没写回</source>
            <translation>%1; not written back</translation>
        </message>
        <message>
            <source>没写回：%1</source>
            <translation>Not written back: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RunSummary</name>
        <message>
            <source>（只跑了 %1）</source>
            <translation> (only %1 ran)</translation>
        </message>
        <message>
            <source>（区内上游按个重跑）</source>
            <translation> (upstream inside the area re-run per instance)</translation>
        </message>
        <message>
            <source>（上游沿用上轮）</source>
            <translation> (upstream kept from the last round)</translation>
        </message>
        <message>
            <source>本节点 出错</source>
            <translation>This node: error</translation>
        </message>
        <message>
            <source>本节点 已停用</source>
            <translation>This node: disabled</translation>
        </message>
        <message>
            <source>已停用：试跑时整个跳过——到流程里把它勾上才会跑</source>
            <translation>Disabled: skipped entirely in trial runs — check it in the flow to run it</translation>
        </message>
        <message>
            <source>本节点 未运行</source>
            <translation>This node: not run</translation>
        </message>
        <message>
            <source>本节点 </source>
            <translation>This node: </translation>
        </message>
        <message>
            <source> ｜ 到此 </source>
            <translation> | to here </translation>
        </message>
        <message>
            <source> ｜ 整条 </source>
            <translation> | whole flow </translation>
        </message>
        <message>
            <source>
原因：</source>
            <translation>
Reason: </translation>
        </message>
        <message>
            <source>看 </source>
            <translation>View </translation>
        </message>
        <message>
            <source> · 空</source>
            <translation> · empty</translation>
        </message>
        <message>
            <source>本地只跑了「%1」的 %2 · %3</source>
            <translation>Ran only "%1" locally: %2 · %3</translation>
        </message>
        <message>
            <source>本地只跑了「%1」· %2%3</source>
            <translation>Ran only "%1" locally · %2%3</translation>
        </message>
        <message>
            <source>本地试跑到「%1」· %2 个节点 · %3</source>
            <translation>Local trial run to "%1" · %2 nodes · %3</translation>
        </message>
        <message>
            <source>本地试跑 %1 · %2 个节点 · %3</source>
            <translation>Local trial run %1 · %2 nodes · %3</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::RunWindow</name>
        <message>
            <source>Quartz 运行画面</source>
            <translation>Quartz Run View</translation>
        </message>
        <message>
            <source>SPC 控制图</source>
            <translation>SPC Control Chart</translation>
        </message>
        <message>
            <source>SPC：%1 %2（件号 %3）</source>
            <translation>SPC: %1 %2 (part %3)</translation>
        </message>
        <message>
            <source>改界面</source>
            <translation>edit the layout</translation>
        </message>
        <message>
            <source>进调机需要工程师或管理员登录</source>
            <translation>Entering setup requires an engineer or administrator login</translation>
        </message>
        <message>
            <source>退出 Quartz</source>
            <translation>Exit Quartz</translation>
        </message>
        <message>
            <source>确定退出？运行中的工位会停下来。</source>
            <translation>Exit now? Running stations will stop.</translation>
        </message>
        <message>
            <source>退出</source>
            <translation>Exit</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>编辑流程</source>
            <translation>edit the flow</translation>
        </message>
        <message>
            <source>做标定</source>
            <translation>calibrate</translation>
        </message>
        <message>
            <source>先在编辑区顶栏选一个工位，再点「标定」</source>
            <translation>First select a station on the editor top bar, then click "Calibrate"</translation>
        </message>
        <message>
            <source>先在左栏点一个工位，再点「标定」</source>
            <translation>First click a station in the left bar, then click "Calibrate"</translation>
        </message>
        <message>
            <source>改设备设置</source>
            <translation>change device settings</translation>
        </message>
        <message>
            <source>改节点设置</source>
            <translation>change node settings</translation>
        </message>
        <message>
            <source>先在画布上点一个节点，再点「模板设置」</source>
            <translation>First click a node on the canvas, then click "Template Setup"</translation>
        </message>
        <message>
            <source>先在左栏点一个节点，再点「模板设置」</source>
            <translation>First click a node in the left bar, then click "Template Setup"</translation>
        </message>
        <message>
            <source>插件 已加载 %1 跳过 %2</source>
            <translation>Plugins: %1 loaded, %2 skipped</translation>
        </message>
        <message>
            <source>切换配方</source>
            <translation>Switch Recipe</translation>
        </message>
        <message>
            <source>切换</source>
            <translation>Switch</translation>
        </message>
        <message>
            <source>换型中：%1</source>
            <translation>Changing over: %1</translation>
        </message>
        <message>
            <source>换型中：</source>
            <translation>Changing over:</translation>
        </message>
        <message>
            <source>已切到 %1 号方案「%2」</source>
            <translation>Switched to recipe #%1 "%2"</translation>
        </message>
        <message>
            <source>；有节点在用缺省参数（本配方从没设定过）：%1——改它的任一参数即确认</source>
            <translation>; some nodes use default parameters (never set in this recipe): %1 — changing any of their parameters confirms them</translation>
        </message>
        <message>
            <source>管理配方</source>
            <translation>Manage Recipes</translation>
        </message>
        <message>
            <source>配方管理</source>
            <translation>Recipe Management</translation>
        </message>
        <message>
            <source>另存为新配方…</source>
            <translation>Save as New Recipe…</translation>
        </message>
        <message>
            <source>重命名…</source>
            <translation>Rename…</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>与正在跑的对比</source>
            <translation>Compare with Running</translation>
        </message>
        <message>
            <source>列出选中配方与正在跑的这份差在哪些参数（只读，不改任何一份）</source>
            <translation>List the parameters where the selected recipe differs from the running one (read-only; nothing is changed)</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>    〔流程 %1〕</source>
            <translation>    [flow %1]</translation>
        </message>
        <message>
            <source>    ← 正在跑</source>
            <translation>    ← running</translation>
        </message>
        <message>
            <source>    ⚠ 编号冲突，已自动改号</source>
            <translation>    ⚠ number conflict, renumbered automatically</translation>
        </message>
        <message>
            <source>当前在跑：%1。正在跑的配方不能删——先切到别的配方再回来删它。</source>
            <translation>Currently running: %1. The running recipe cannot be deleted — switch to another recipe first, then delete it.</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>看没存盘的改动</source>
            <translation>Show Unsaved Changes</translation>
        </message>
        <message>
            <source>另存为新配方</source>
            <translation>Save as New Recipe</translation>
        </message>
        <message>
            <source>新配方的名字：</source>
            <translation>Name of the new recipe:</translation>
        </message>
        <message>
            <source>另存为失败</source>
            <translation>Save As Failed</translation>
        </message>
        <message>
            <source>已另存为新配方「%1」。

当前跑的仍然是「%2」——**现在调参数会落在它身上，不是新配方上**。
要现在就切到「%1」吗？（「%2」的文件保持原样）</source>
            <translation>Saved as new recipe "%1".

The running recipe is still "%2" — **parameter changes now go to it, not to the new recipe**.
Switch to "%1" now? (The file of "%2" stays as it is.)</translation>
        </message>
        <message>
            <source>原配方</source>
            <translation>Stay on Original</translation>
        </message>
        <message>
            <source>另存为完成</source>
            <translation>Saved As</translation>
        </message>
        <message>
            <source>已另存为新配方「%1」</source>
            <translation>Saved as new recipe "%1"</translation>
        </message>
        <message>
            <source>重命名配方</source>
            <translation>Rename Recipe</translation>
        </message>
        <message>
            <source>新名字：</source>
            <translation>New name:</translation>
        </message>
        <message>
            <source>改名失败</source>
            <translation>Rename Failed</translation>
        </message>
        <message>
            <source>确定删除配方「%1」？

· 这个动作不可逆，删掉之后那个型号要重新调机才能再生产
· 为了让 PLC 的型号表不受影响，其余配方**当前的编号会被写进各自文件固化下来**（也就是说这一步会改写其它配方文件，只动编号那一个键）
· 模板、参考图、掩模等资产**不会**被删除——多份配方可能共用同一批文件</source>
            <translation>Delete recipe "%1"?

· This cannot be undone; that model must be set up again before it can be produced
· To keep the PLC model table unaffected, the **current numbers of the other recipes are written into their files** (this step rewrites the other recipe files, only the number key)
· Assets such as templates, reference images and masks are **not** deleted — several recipes may share them</translation>
        </message>
        <message>
            <source>删除配方</source>
            <translation>Delete Recipe</translation>
        </message>
        <message>
            <source>删除失败</source>
            <translation>Delete Failed</translation>
        </message>
        <message>
            <source>已删除配方 %1</source>
            <translation>Deleted recipe %1</translation>
        </message>
        <message>
            <source>配方对比</source>
            <translation>Recipe Comparison</translation>
        </message>
        <message>
            <source>读不了这份配方：%1</source>
            <translation>Cannot read this recipe: %1</translation>
        </message>
        <message>
            <source>正在跑的 %1（内存里的值，含没点「确定」、没存盘的改动）</source>
            <translation>Running %1 (in-memory values, including changes not confirmed with "OK" and not saved)</translation>
        </message>
        <message>
            <source>盘上的同一份 %1</source>
            <translation>Same recipe on disk %1</translation>
        </message>
        <message>
            <source>写入其它配方</source>
            <translation>Write to Other Recipes</translation>
        </message>
        <message>
            <source>正在跑的是老格式的整份方案（没有流程名），不存在「同一流程的其它配方」。先「另存为新配方」把它变成配方格式，再推</source>
            <translation>The running recipe is an old-format whole solution (no flow name), so there are no "other recipes of the same flow". First use "Save as New Recipe" to convert it to the recipe format, then push</translation>
        </message>
        <message>
            <source>方案库里没有别的配方引用流程「%1」，没有可写的目标</source>
            <translation>No other recipe in the library uses flow "%1"; there is no target to write</translation>
        </message>
        <message>
            <source>已写入 %1 份配方文件、共 %2 处参数（下次换到它们时生效）</source>
            <translation>Wrote %1 recipe files, %2 parameters in total (effective at their next changeover)</translation>
        </message>
        <message>
            <source>切换失败</source>
            <translation>Switch Failed</translation>
        </message>
        <message>
            <source>报警：%1 — %2</source>
            <translation>Alarm: %1 — %2</translation>
        </message>
        <message>
            <source>编辑区里那份未应用的草稿属于换型前的配方，已作废，画布已按当前配方重读</source>
            <translation>The unapplied draft in the editor belonged to the recipe before the changeover; it was discarded and the canvas was reloaded from the current recipe</translation>
        </message>
        <message>
            <source>件号已复位对齐</source>
            <translation>Part numbers reset and aligned</translation>
        </message>
        <message>
            <source>已发出复位对齐，等待从机确认…</source>
            <translation>Reset/align sent, waiting for slaves to confirm…</translation>
        </message>
        <message>
            <source>已确认 %1 条报警</source>
            <translation>Acknowledged %1 alarms</translation>
        </message>
        <message>
            <source>（编号冲突，已自动改号）</source>
            <translation> (number conflict, renumbered automatically)</translation>
        </message>
        <message>
            <source>方案库有 %1 份读不了：%2</source>
            <translation>%1 recipes in the library cannot be read: %2</translation>
        </message>
        <message>
            <source>本次调机新停用：%1（生产中不检查）</source>
            <translation>Newly disabled in this setup session: %1 (not inspected in production)</translation>
        </message>
        <message>
            <source>运行态不能%1；先切到「设置」</source>
            <translation>Cannot %1 in run mode; switch to "Setup" first</translation>
        </message>
        <message>
            <source>已退回生产态：当前身份没有调机权限。要继续调机，点「调机」登录</source>
            <translation>Returned to run mode: the current user has no setup permission. To continue setting up, click "Setup" and log in</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>%1

%2

（这一步的面板在后续切片中接入）</source>
            <translation>%1

%2

(The panel for this step will be connected in a later slice)</translation>
        </message>
        <message>
            <source>方案里没有这个工位</source>
            <translation>This station is not in the recipe</translation>
        </message>
        <message>
            <source>这个工位在从机上跑，这里改的限值不会下发到从机——请到从机上改</source>
            <translation>This station runs on a slave; limits changed here are not sent to the slave — change them on the slave</translation>
        </message>
        <message>
            <source>当前身份没有「改参数」权限</source>
            <translation>The current user has no "change parameters" permission</translation>
        </message>
        <message>
            <source>无人操作，约 %1 秒后退回操作员——动一下键盘或鼠标即取消</source>
            <translation>No activity: returning to Operator in about %1 s — move the mouse or press a key to cancel</translation>
        </message>
        <message>
            <source>闲置 %1 分钟，已退回操作员</source>
            <translation>Idle for %1 min; returned to Operator</translation>
        </message>
        <message>
            <source>私有提交 %1 GB（判泄漏看它）· 工作集 %2 GB · 峰值工作集 %3 GB · 本机可用 %4 GB</source>
            <translation>Private commit %1 GB (watch this for leaks) · working set %2 GB · peak working set %3 GB · available %4 GB</translation>
        </message>
        <message>
            <source>取不到进程内存</source>
            <translation>Process memory unavailable</translation>
        </message>
        <message>
            <source>通信 %1</source>
            <translation>Comm %1</translation>
        </message>
        <message>
            <source>链路断开超过 10 秒：对方收不到结果，屏上的 OK 不等于已经送到</source>
            <translation>Link down for over 10 s: results are not reaching the other side; OK on screen does not mean it was delivered</translation>
        </message>
        <message>
            <source>相机 %1 已恢复（第 %2 次重连）</source>
            <translation>Camera %1 recovered (reconnect %2)</translation>
        </message>
        <message>
            <source>相机 %1 已恢复</source>
            <translation>Camera %1 recovered</translation>
        </message>
        <message>
            <source>相机 %1 离线（重连中，第 %2 次）</source>
            <translation>Camera %1 offline (reconnecting, attempt %2)</translation>
        </message>
        <message>
            <source>看门狗告警：%1 已静默 %2 ms</source>
            <translation>Watchdog alarm: %1 silent for %2 ms</translation>
        </message>
        <message>
            <source>工位 %1 流程已更新</source>
            <translation>Station %1 flow updated</translation>
        </message>
        <message>
            <source>「%1」在从机上跑，这里改的上下限不会下发到从机——请到从机上改</source>
            <translation>"%1" runs on a slave; limits changed here are not sent to the slave — change them on the slave</translation>
        </message>
        <message>
            <source>找不到节点「%1」，这一项改不了</source>
            <translation>Node "%1" not found; this item cannot be changed</translation>
        </message>
        <message>
            <source>「%1」的上下限不是这个算子的判定参数，只能在流程里改</source>
            <translation>The limits of "%1" are not judge parameters of this tool; change them in the flow</translation>
        </message>
        <message>
            <source>「%1」的上下限没有改动</source>
            <translation>The limits of "%1" did not change</translation>
        </message>
        <message>
            <source>上下限没写进去：%1</source>
            <translation>Limits not written: %1</translation>
        </message>
        <message>
            <source>上下限</source>
            <translation>Limits</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>%1没写进去：%2</source>
            <translation>%1 not written: %2</translation>
        </message>
        <message>
            <source>「%1」上下限已改为 %2，下一件起生效</source>
            <translation>Limits of "%1" changed to %2, effective from the next part</translation>
        </message>
        <message>
            <source>工位 %1 软触发超时（累计 %2）</source>
            <translation>Station %1 software trigger timeout (total %2)</translation>
        </message>
        <message>
            <source>文件回放（不开相机）</source>
            <translation>File replay (camera not opened)</translation>
        </message>
        <message>
            <source>停止</source>
            <translation>stop</translation>
        </message>
        <message>
            <source>启动</source>
            <translation>start</translation>
        </message>
        <message>
            <source>工位%1失败：%2</source>
            <translation>Failed to %1 the stations: %2</translation>
        </message>
        <message>
            <source>未知原因</source>
            <translation>unknown reason</translation>
        </message>
        <message>
            <source>相机 %1 离线（监视器未运行）</source>
            <translation>Camera %1 offline (monitor not running)</translation>
        </message>
        <message>
            <source>退出预览失败：%1</source>
            <translation>Failed to exit preview: %1</translation>
        </message>
        <message>
            <source>进不了预览：%1</source>
            <translation>Cannot enter preview: %1</translation>
        </message>
        <message>
            <source>本程序未接入相机预览能力</source>
            <translation>Camera preview is not available in this program</translation>
        </message>
        <message>
            <source>先选一个工位</source>
            <translation>Select a station first</translation>
        </message>
        <message>
            <source>工位无新帧，显示最近一帧</source>
            <translation>No new frame for the station; showing the latest one</translation>
        </message>
        <message>
            <source>工位无可显示的帧</source>
            <translation>No frame to show for the station</translation>
        </message>
        <message>
            <source>工位画面第 %1 / %2 页</source>
            <translation>Station views page %1 / %2</translation>
        </message>
        <message>
            <source>方案保存失败：%1</source>
            <translation>Failed to save the recipe: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ScreenLayout</name>
        <message>
            <source>工位画面</source>
            <translation>Station Views</translation>
        </message>
        <message>
            <source>判定块</source>
            <translation>Verdict</translation>
        </message>
        <message>
            <source>检查项</source>
            <translation>Check Items</translation>
        </message>
        <message>
            <source>统计</source>
            <translation>Statistics</translation>
        </message>
        <message>
            <source>SPC 图</source>
            <translation>SPC Chart</translation>
        </message>
        <message>
            <source>参数</source>
            <translation>Parameters</translation>
        </message>
        <message>
            <source>工位节点栏</source>
            <translation>Station Nodes</translation>
        </message>
        <message>
            <source>报警</source>
            <translation>Alarms</translation>
        </message>
        <message>
            <source>日志</source>
            <translation>Log</translation>
        </message>
        <message>
            <source>历史</source>
            <translation>History</translation>
        </message>
        <message>
            <source>数值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>指示灯</source>
            <translation>Indicator</translation>
        </message>
        <message>
            <source>按钮</source>
            <translation>Button</translation>
        </message>
        <message>
            <source>单工位画面</source>
            <translation>Single Station View</translation>
        </message>
        <message>
            <source>面板至少要占 1 × 1 格</source>
            <translation>A panel must take at least 1 × 1 cell</translation>
        </message>
        <message>
            <source>超出屏幕范围（%1 × %2 格）</source>
            <translation>Outside the screen (%1 × %2 cells)</translation>
        </message>
        <message>
            <source>与「%1」重叠了</source>
            <translation>Overlaps "%1"</translation>
        </message>
        <message>
            <source>没有「%1」这块面板</source>
            <translation>No panel "%1"</translation>
        </message>
        <message>
            <source>屏幕上一格空地都没有了，先把别的面板缩小或隐藏</source>
            <translation>No free cell left on the screen; shrink or hide other panels first</translation>
        </message>
        <message>
            <source>没有「%1」这种控件</source>
            <translation>No widget kind "%1"</translation>
        </message>
        <message>
            <source>「%1」是内建面板，只能隐藏不能删</source>
            <translation>"%1" is a built-in panel; it can only be hidden, not deleted</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SettingsDialog</name>
        <message>
            <source>系统设置</source>
            <translation>System Settings</translation>
        </message>
        <message>
            <source>启动后自动运行工位</source>
            <translation>Run stations automatically on startup</translation>
        </message>
        <message>
            <source>勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，由顶栏「启动」手动开始（调试期用）。下次启动生效，本次运行不受影响。</source>
            <translation>Checked: all stations are assembled and started as soon as Quartz starts (for unattended lines). Unchecked: stations stay "Stopped" after startup and are started with "Start" on the top bar (for debugging). Takes effect on the next startup; the current run is not affected.</translation>
        </message>
        <message>
            <source>改参数后自动重跑这个节点</source>
            <translation>Re-run the node automatically after a parameter change</translation>
        </message>
        <message>
            <source>勾选：节点设置窗口里、以及主窗口试跑之后，改一个参数停手 0.3 秒就自动重跑这个节点，图上立刻看到效果；不勾选：改完手动点运行（大图或慢算子时用）。立即生效。</source>
            <translation>Checked: in the node setup window, and after a trial run in the main window, the node re-runs 0.3 s after you stop editing a parameter, so the image shows the effect at once. Unchecked: run it manually after editing (for large images or slow tools). Takes effect immediately.</translation>
        </message>
        <message>
            <source>无人操作时自动退回操作员，闲置</source>
            <translation>Return to Operator automatically when idle for</translation>
        </message>
        <message>
            <source> 分钟</source>
            <translation> min</translation>
        </message>
        <message>
            <source>勾选：工程师或管理员登录后，整台电脑超过这么久没有键盘鼠标输入，就退回操作员——离开调机态，节点设置窗口里没点「确定」的改动按「取消」退回。到点前 30 秒底栏先提示，动一下即取消。盯着实时画面调机、长时间不碰键鼠的现场别勾，或把时间放长。立即生效。</source>
            <translation>Checked: after an engineer or administrator logs in, if the computer gets no keyboard or mouse input for this long, the session returns to Operator: setup mode is left, and changes not confirmed with "OK" in the node setup window are reverted as with "Cancel". The bottom bar warns 30 s before; any input cancels it. Leave this off, or use a longer time, where engineers watch the live view for long periods without touching the keyboard or mouse. Takes effect immediately.</translation>
        </message>
        <message>
            <source>界面语言</source>
            <translation>Language</translation>
        </message>
        <message>
            <source>界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。</source>
            <translation>Language of the user interface. Takes effect after restarting Quartz; the current run is unchanged. Logs, audit records and exports do not change with the language.</translation>
        </message>
        <message>
            <source>存储与存图…</source>
            <translation>Storage and Image Saving…</translation>
        </message>
        <message>
            <source>检测记录写库、按全部 / OK / NG / 抽样存图、按日期分目录、磁盘配额与自动清理、导出 CSV</source>
            <translation>Inspection records to the database; save all / OK / NG / sampled images in date folders; disk quota and automatic cleanup; CSV export</translation>
        </message>
        <message>
            <source>用户管理…</source>
            <translation>User Management…</translation>
        </message>
        <message>
            <source>查看日志…</source>
            <translation>View Logs…</translation>
        </message>
        <message>
            <source>导出诊断包…</source>
            <translation>Export Diagnostic Package…</translation>
        </message>
        <message>
            <source>把最近的日志、审计、崩溃转储、当前方案与环境信息打成一包（logs 旁的 diag 目录），报障时发给我们</source>
            <translation>Pack recent logs, audit records, crash dumps, the current recipe and environment info into one package (the diag folder next to logs); send it to us when reporting a problem</translation>
        </message>
        <message>
            <source>导出失败：%1</source>
            <translation>Export failed: %1</translation>
        </message>
        <message>
            <source>已导出：%1</source>
            <translation>Exported: %1</translation>
        </message>
        <message>
            <source>打开文件夹</source>
            <translation>Open Folder</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SetupSteps</name>
        <message>
            <source>① 方案</source>
            <translation>① Recipe</translation>
        </message>
        <message>
            <source>② 取图</source>
            <translation>② Image</translation>
        </message>
        <message>
            <source>③ 流程</source>
            <translation>③ Flow</translation>
        </message>
        <message>
            <source>④ 判定</source>
            <translation>④ Judge</translation>
        </message>
        <message>
            <source>⑤ 输出</source>
            <translation>⑤ Output</translation>
        </message>
        <message>
            <source>当前方案已载入</source>
            <translation>Current recipe loaded</translation>
        </message>
        <message>
            <source>先新建或打开一份方案</source>
            <translation>Create or open a recipe first</translation>
        </message>
        <message>
            <source>先在第 ① 步选好方案</source>
            <translation>Choose a recipe in step ① first</translation>
        </message>
        <message>
            <source>图像来源已就绪</source>
            <translation>Image source ready</translation>
        </message>
        <message>
            <source>选相机或文件夹作为图像来源</source>
            <translation>Choose a camera or folder as the image source</translation>
        </message>
        <message>
            <source>先在第 ② 步把图配出来</source>
            <translation>Set up the image in step ② first</translation>
        </message>
        <message>
            <source>已有 %1 个工具</source>
            <translation>%1 tools so far</translation>
        </message>
        <message>
            <source>按目的添加第一个工具</source>
            <translation>Add the first tool by purpose</translation>
        </message>
        <message>
            <source>先让流程跑一轮，才有实测值可判</source>
            <translation>Let the flow run once first so there are measured values to judge</translation>
        </message>
        <message>
            <source>先在第 ③ 步添加工具</source>
            <translation>Add tools in step ③ first</translation>
        </message>
        <message>
            <source>%1 条检查项都已设公差</source>
            <translation>All %1 check items have tolerances</translation>
        </message>
        <message>
            <source>还有 %1 条检查项没设上下限</source>
            <translation>%1 check items have no limits yet</translation>
        </message>
        <message>
            <source>先让流程跑一轮，才有字段可选</source>
            <translation>Let the flow run once first so there are fields to pick</translation>
        </message>
        <message>
            <source>已勾选 %1 个输出字段</source>
            <translation>%1 output fields checked</translation>
        </message>
        <message>
            <source>勾选要送给上位机的字段（可以不勾）</source>
            <translation>Check the fields to send to the host (optional)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SpcChart</name>
        <message>
            <source>暂无数据</source>
            <translation>No data yet</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SpcGroups</name>
        <message>
            <source>（%1 穴）</source>
            <translation> (%1 cavities)</translation>
        </message>
        <message>
            <source>不分穴</source>
            <translation>Not by cavity</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SpcMath</name>
        <message>
            <source>超出控制限（3σ）</source>
            <translation>Beyond the control limits (3σ)</translation>
        </message>
        <message>
            <source>连续 9 点在中心线同侧</source>
            <translation>9 points in a row on the same side of the center line</translation>
        </message>
        <message>
            <source>连续 6 点单调</source>
            <translation>6 points in a row steadily rising or falling</translation>
        </message>
        <message>
            <source>连续 14 点上下交替</source>
            <translation>14 points in a row alternating up and down</translation>
        </message>
        <message>
            <source>3 点中 2 点超同侧 2σ</source>
            <translation>2 of 3 points beyond 2σ on the same side</translation>
        </message>
        <message>
            <source>5 点中 4 点超同侧 1σ</source>
            <translation>4 of 5 points beyond 1σ on the same side</translation>
        </message>
        <message>
            <source>连续 15 点全在 1σ 内</source>
            <translation>15 points in a row within 1σ</translation>
        </message>
        <message>
            <source>连续 8 点全在 1σ 外</source>
            <translation>8 points in a row beyond 1σ</translation>
        </message>
        <message>
            <source>未知规则</source>
            <translation>Unknown rule</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::SpcPanel</name>
        <message>
            <source>穴位</source>
            <translation>Cavity</translation>
        </message>
        <message>
            <source>均值</source>
            <translation>Mean</translation>
        </message>
        <message>
            <source>判异</source>
            <translation>Signals</translation>
        </message>
        <message>
            <source>重算基线</source>
            <translation>Recompute Baseline</translation>
        </message>
        <message>
            <source>用最近的点重新算控制限。换型、换批、改过判定上下限之后用</source>
            <translation>Recompute the control limits from the latest points. Use after a changeover, a new batch, or a change of judge limits</translation>
        </message>
        <message>
            <source>弹出</source>
            <translation>Pop Out</translation>
        </message>
        <message>
            <source>固定穴位：每个穴单独一条序列（各穴的工艺不一样，并在一起看不出是哪个穴在漂）</source>
            <translation>Fixed cavities: one series per cavity (each cavity's process differs; combined, you cannot tell which cavity is drifting)</translation>
        </message>
        <message>
            <source>各穴对比：Cpk 最低的那一穴标红；判异列是眼下成立的规则。点一行看那一穴的控制图</source>
            <translation>Cavity comparison: the cavity with the lowest Cpk is marked red; the Signals column shows the rules currently triggered. Click a row to see that cavity's control chart</translation>
        </message>
        <message>
            <source>暂无检查项数据</source>
            <translation>No check item data yet</translation>
        </message>
        <message>
            <source>均值 %1 %2　中心 %3　σ %4　Cp %5　Cpk %6　Pp %7　Ppk %8</source>
            <translation>Mean %1 %2  Center %3  σ %4  Cp %5  Cpk %6  Pp %7  Ppk %8</translation>
        </message>
        <message>
            <source>n %1　基线 %2 点（已冻结）</source>
            <translation>n %1  Baseline %2 points (frozen)</translation>
        </message>
        <message>
            <source>基线中 %1/%2</source>
            <translation>Building baseline %1/%2</translation>
        </message>
        <message>
            <source>　规格单边</source>
            <translation>  One-sided spec</translation>
        </message>
        <message>
            <source>　无效点 %1</source>
            <translation>  Invalid points %1</translation>
        </message>
        <message>
            <source>　已停更 %1 s</source>
            <translation>  No updates for %1 s</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StandardShape</name>
        <message>
            <source>方</source>
            <translation>Square</translation>
        </message>
        <message>
            <source>十字</source>
            <translation>Cross</translation>
        </message>
        <message>
            <source>圆环</source>
            <translation>Ring</translation>
        </message>
        <message>
            <source>圆</source>
            <translation>Circle</translation>
        </message>
        <message>
            <source>内部错误：输出指针为空</source>
            <translation>Internal error: output pointer is null</translation>
        </message>
        <message>
            <source>尺寸太小（%1 px）：小于 8 px 的图形建不出可用的模型</source>
            <translation>Size too small (%1 px): shapes smaller than 8 px cannot make a usable model</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationBindingModel</name>
        <message>
            <source>方案为空</source>
            <translation>The recipe is empty</translation>
        </message>
        <message>
            <source>工位不存在：%1</source>
            <translation>Station not found: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationGrid</name>
        <message>
            <source>◀ 上一页</source>
            <translation>◀ Previous</translation>
        </message>
        <message>
            <source>下一页 ▶</source>
            <translation>Next ▶</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationPager</name>
        <message>
            <source>第 %1 / %2 页</source>
            <translation>Page %1 / %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationPopOut</name>
        <message>
            <source>%1 · 独立窗口</source>
            <translation>%1 · separate window</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StationTile</name>
        <message>
            <source>右键：弹出到独立窗口</source>
            <translation>Right-click: pop out to a separate window</translation>
        </message>
        <message>
            <source>弹出到独立窗口</source>
            <translation>Pop Out to Separate Window</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StatsPanel</name>
        <message>
            <source>项</source>
            <translation>Item</translation>
        </message>
        <message>
            <source>值</source>
            <translation>Value</translation>
        </message>
        <message>
            <source>未接统计源</source>
            <translation>No statistics source</translation>
        </message>
        <message>
            <source>相机</source>
            <translation>Camera</translation>
        </message>
        <message>
            <source>队列</source>
            <translation>Queue</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>看门狗</source>
            <translation>Watchdog</translation>
        </message>
        <message>
            <source>离线（监视器未运行）</source>
            <translation>Offline (monitor not running)</translation>
        </message>
        <message>
            <source>离线（重连中，第 %1 次）</source>
            <translation>Offline (reconnecting, attempt %1)</translation>
        </message>
        <message>
            <source>状态</source>
            <translation>Status</translation>
        </message>
        <message>
            <source>型号</source>
            <translation>Model</translation>
        </message>
        <message>
            <source>序列号</source>
            <translation>Serial number</translation>
        </message>
        <message>
            <source>帧数</source>
            <translation>Frames</translation>
        </message>
        <message>
            <source>丢包</source>
            <translation>Packets lost</translation>
        </message>
        <message>
            <source>池饿</source>
            <translation>Pool starved</translation>
        </message>
        <message>
            <source>SPSC 丢</source>
            <translation>SPSC dropped</translation>
        </message>
        <message>
            <source>重连次数</source>
            <translation>Reconnects</translation>
        </message>
        <message>
            <source>池 总</source>
            <translation>Pool total</translation>
        </message>
        <message>
            <source>在用</source>
            <translation>In use</translation>
        </message>
        <message>
            <source>峰值</source>
            <translation>Peak</translation>
        </message>
        <message>
            <source>借不到</source>
            <translation>Borrow failures</translation>
        </message>
        <message>
            <source>块字节</source>
            <translation>Block bytes</translation>
        </message>
        <message>
            <source>推入</source>
            <translation>Pushed</translation>
        </message>
        <message>
            <source>取出</source>
            <translation>Popped</translation>
        </message>
        <message>
            <source>丢弃</source>
            <translation>Dropped</translation>
        </message>
        <message>
            <source>过期</source>
            <translation>Expired</translation>
        </message>
        <message>
            <source>最近帧龄 ms</source>
            <translation>Latest frame age ms</translation>
        </message>
        <message>
            <source>平均 ms</source>
            <translation>Mean ms</translation>
        </message>
        <message>
            <source>最大 ms</source>
            <translation>Max ms</translation>
        </message>
        <message>
            <source>周期</source>
            <translation>Period</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StatusFooter</name>
        <message>
            <source>本工位累计 OK %1 / NG %2</source>
            <translation>This station total OK %1 / NG %2</translation>
        </message>
        <message>
            <source>丢帧 %1</source>
            <translation>Dropped frames %1</translation>
        </message>
        <message>
            <source>件号 —</source>
            <translation>Part —</translation>
        </message>
        <message>
            <source>件号 %1</source>
            <translation>Part %1</translation>
        </message>
        <message>
            <source>节拍 %1 ms</source>
            <translation>Cycle %1 ms</translation>
        </message>
        <message>
            <source>这些节点已停用，生产中不检查：
%1</source>
            <translation>These nodes are disabled and not inspected in production:
%1</translation>
        </message>
        <message>
            <source>
（点这里打开存储与存图设置）</source>
            <translation>
(click here to open the storage and image saving settings)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::StorageSettingsDialog</name>
        <message>
            <source>BMP（无损、最快：20 MP 约 41 ms / 19 MB）</source>
            <translation>BMP (lossless, fastest: 20 MP about 41 ms / 19 MB)</translation>
        </message>
        <message>
            <source>TIFF LZW（无损压缩：约 132 ms / 4.5 MB）</source>
            <translation>TIFF LZW (lossless compression: about 132 ms / 4.5 MB)</translation>
        </message>
        <message>
            <source>TIFF（不压缩：约 44 ms / 19 MB）</source>
            <translation>TIFF (uncompressed: about 44 ms / 19 MB)</translation>
        </message>
        <message>
            <source>PNG（无损、慢：约 425 ms / 5 MB）</source>
            <translation>PNG (lossless, slow: about 425 ms / 5 MB)</translation>
        </message>
        <message>
            <source>JPEG（有损、小：约 40 ms / 3.8 MB）</source>
            <translation>JPEG (lossy, small: about 40 ms / 3.8 MB)</translation>
        </message>
        <message>
            <source>不存图</source>
            <translation>No images</translation>
        </message>
        <message>
            <source>全部存</source>
            <translation>Save all</translation>
        </message>
        <message>
            <source>只存 NG</source>
            <translation>NG only</translation>
        </message>
        <message>
            <source>只存 OK</source>
            <translation>OK only</translation>
        </message>
        <message>
            <source>抽样</source>
            <translation>Sample</translation>
        </message>
        <message>
            <source>存储与存图</source>
            <translation>Storage and Image Saving</translation>
        </message>
        <message>
            <source>落盘：检测记录写进记录库，按下面的条件存图</source>
            <translation>Persist: inspection records go into the record database; images are saved by the conditions below</translation>
        </message>
        <message>
            <source>数据根目录</source>
            <translation>Data root folder</translation>
        </message>
        <message>
            <source>空 = 程序目录下的 data</source>
            <translation>Empty = the data folder under the program folder</translation>
        </message>
        <message>
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
        <message>
            <source>选数据根目录（建议独立的数据盘）</source>
            <translation>Choose the data root folder (a separate data disk is recommended)</translation>
        </message>
        <message>
            <source>图放在 &lt;数据根&gt;/images/日期/工位/OK|NG，记录库是 &lt;数据根&gt;/db/records.sqlite。建议放独立的数据盘：与系统盘、文件夹回放读盘同盘会抢带宽。不能是盘根、不能是网络路径。改数据根重启后生效。</source>
            <translation>Images go to &lt;data root&gt;/images/date/station/OK|NG and the record database is &lt;data root&gt;/db/records.sqlite. A separate data disk is recommended: sharing the system disk or the disk read by folder replay competes for bandwidth. It cannot be a drive root or a network path. A new data root takes effect after restart.</translation>
        </message>
        <message>
            <source>存图条件</source>
            <translation>Image saving conditions</translation>
        </message>
        <message>
            <source>每 </source>
            <translation>Save 1 of every </translation>
        </message>
        <message>
            <source> 件存 1 件</source>
            <translation> parts</translation>
        </message>
        <message>
            <source>NG 仍然全存</source>
            <translation>NG still all saved</translation>
        </message>
        <message>
            <source>NG 图格式</source>
            <translation>NG image format</translation>
        </message>
        <message>
            <source>OK 图格式</source>
            <translation>OK image format</translation>
        </message>
        <message>
            <source>JPEG 质量</source>
            <translation>JPEG quality</translation>
        </message>
        <message>
            <source>NG = 工位判不合格（停线 / 换型打断的那一轮只写记录不存图）。一条写图线程每秒约写 25 张 20 MP 的 BMP 或 JPEG——高节拍下「全部存」写不过来的会被拒，底栏「存图」格里有张数。立即生效。</source>
            <translation>NG = the station judged the part NG (a round interrupted by stopping or changeover only writes the record, no image). One image writer thread writes about 25 BMP or JPEG images of 20 MP per second — at high rates, what "Save all" cannot keep up with is rejected, and the count shows in the "Images" cell of the bottom bar. Takes effect immediately.</translation>
        </message>
        <message>
            <source>按工位覆盖（按工位名，对所有方案里同名的工位都生效）</source>
            <translation>Per-station overrides (by station name; applies to stations with that name in every recipe)</translation>
        </message>
        <message>
            <source>工位</source>
            <translation>Station</translation>
        </message>
        <message>
            <source>NG 格式</source>
            <translation>NG format</translation>
        </message>
        <message>
            <source>OK 格式</source>
            <translation>OK format</translation>
        </message>
        <message>
            <source>不在当前方案里（别的方案有这个工位名）</source>
            <translation>Not in the current recipe (another recipe has this station name)</translation>
        </message>
        <message>
            <source>跟随缺省</source>
            <translation>Follow default</translation>
        </message>
        <message>
            <source>存图</source>
            <translation>Image Saving</translation>
        </message>
        <message>
            <source>不限</source>
            <translation>Unlimited</translation>
        </message>
        <message>
            <source>图占用上限</source>
            <translation>Image space limit</translation>
        </message>
        <message>
            <source>不查</source>
            <translation>No check</translation>
        </message>
        <message>
            <source>数据盘至少留</source>
            <translation>Keep free on the data disk at least</translation>
        </message>
        <message>
            <source> 天</source>
            <translation> days</translation>
        </message>
        <message>
            <source>不按天删</source>
            <translation>No deletion by age</translation>
        </message>
        <message>
            <source>OK 图留</source>
            <translation>Keep OK images</translation>
        </message>
        <message>
            <source>NG 图留</source>
            <translation>Keep NG images</translation>
        </message>
        <message>
            <source>不保底</source>
            <translation>No minimum</translation>
        </message>
        <message>
            <source>NG 至少留（按容量删也不越过）</source>
            <translation>Keep NG at least (deletion by size never goes below this)</translation>
        </message>
        <message>
            <source>滚动删最旧的（先删回放与 OK，再删够老的 NG）</source>
            <translation>Delete the oldest on a rolling basis (replay and OK first, then old enough NG)</translation>
        </message>
        <message>
            <source>停止存图并报警</source>
            <translation>Stop saving images and raise an alarm</translation>
        </message>
        <message>
            <source>到上限或剩余不足时</source>
            <translation>At the limit or when free space runs low</translation>
        </message>
        <message>
            <source>模拟相机 / 文件夹回放 / 文件来源的工位也落盘（图进 images_replay，容量不够时最先删）</source>
            <translation>Stations fed by the simulated camera / folder replay / files also persist (images go to images_replay and are deleted first when space runs low)</translation>
        </message>
        <message>
            <source>每台相机最多同时在写</source>
            <translation>Max images being written per camera at once</translation>
        </message>
        <message>
            <source> 张</source>
            <translation> images</translation>
        </message>
        <message>
            <source>按天删：「留 N 天」= 今天与之前的 N-1 天。剩余不足时绝不删 NG——剩余可能是别的程序占的，不拿证据去换；删完仍不够就停止存图并报警。系统日期可疑（比上次见到的晚很多天）时按天清理自动暂停，到「状态」页确认后恢复。每台相机在写的张数会从相机的像素池里扣块，改了要「应用到运行」或重启才生效；其余立即生效。</source>
            <translation>Deletion by age: "keep N days" = today and the N-1 days before. NG is never deleted when free space runs low — the space may be taken by other programs, and evidence is not traded for it; if still not enough after deleting, image saving stops and an alarm is raised. When the system date looks wrong (many days later than last seen), cleanup by age pauses automatically and resumes after you confirm on the "Status" page. The number of images being written per camera is taken out of the camera's pixel pool; changing it takes effect after "Apply to Run" or a restart; everything else takes effect immediately.</translation>
        </message>
        <message>
            <source>磁盘与清理</source>
            <translation>Disk and Cleanup</translation>
        </message>
        <message>
            <source>写记录库，保留</source>
            <translation>Write the record database, keep</translation>
        </message>
        <message>
            <source>一直留</source>
            <translation>Keep forever</translation>
        </message>
        <message>
            <source>每次检测一行：时刻、工位、方案、件号、判定、耗时、图路径与图的去向（已存 / 被拒 / 写失败 / 已清理 / 停存）、全部检查项与没通过的节点及原因。每行约 1 KB，10 件/秒一天约 0.9 GB（不算进图的上限）。立即生效。</source>
            <translation>One row per inspection: time, station, recipe, part number, verdict, duration, image path and what happened to the image (saved / rejected / write failed / cleaned up / saving stopped), all check items, and the nodes that did not pass with reasons. About 1 KB per row; at 10 parts/second about 0.9 GB a day (not counted in the image limit). Takes effect immediately.</translation>
        </message>
        <message>
            <source>全部工位</source>
            <translation>All stations</translation>
        </message>
        <message>
            <source>导出 CSV…</source>
            <translation>Export CSV…</translation>
        </message>
        <message>
            <source>从</source>
            <translation>From</translation>
        </message>
        <message>
            <source>到</source>
            <translation>To</translation>
        </message>
        <message>
            <source>起始日期晚于结束日期</source>
            <translation>The start date is later than the end date</translation>
        </message>
        <message>
            <source>导出检测记录</source>
            <translation>Export Inspection Records</translation>
        </message>
        <message>
            <source>已导出 %1 行：%2</source>
            <translation>Exported %1 rows: %2</translation>
        </message>
        <message>
            <source>导出失败：%1</source>
            <translation>Export failed: %1</translation>
        </message>
        <message>
            <source>记录与导出</source>
            <translation>Records and Export</translation>
        </message>
        <message>
            <source>（出口没有接上）</source>
            <translation>(the persistence service is not connected)</translation>
        </message>
        <message>
            <source>打开存图目录</source>
            <translation>Open Image Folder</translation>
        </message>
        <message>
            <source>确认日期无误，恢复按天清理</source>
            <translation>Confirm the date is correct and resume cleanup by age</translation>
        </message>
        <message>
            <source>恢复按天清理</source>
            <translation>Resume Cleanup by Age</translation>
        </message>
        <message>
            <source>按天清理是因为系统日期可疑才暂停的。确认电脑的日期时间正确吗？
恢复后，早于保留天数的图与记录会在下一轮被删掉。</source>
            <translation>Cleanup by age paused because the system date looked wrong. Is the computer's date and time correct?
After resuming, images and records older than the retention days are deleted in the next round.</translation>
        </message>
        <message>
            <source>状态</source>
            <translation>Status</translation>
        </message>
        <message>
            <source>确定</source>
            <translation>OK</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>这些改动会让清理删得更多：
· %1</source>
            <translation>These changes make cleanup delete more:
· %1</translation>
        </message>
        <message>
            <source>

按新设置，下一轮清理预计：%1</source>
            <translation>

With the new settings, the next cleanup is expected to: %1</translation>
        </message>
        <message>
            <source>

删掉的图找不回来。确定要改吗？</source>
            <translation>

Deleted images cannot be recovered. Change anyway?</translation>
        </message>
        <message>
            <source>确认清理设置</source>
            <translation>Confirm Cleanup Settings</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TemplateArtifacts</name>
        <message>
            <source>参考图不存在：%1</source>
            <translation>Reference image not found: %1</translation>
        </message>
        <message>
            <source>(refImage 为空)</source>
            <translation>(refImage is empty)</translation>
        </message>
        <message>
            <source>读参考图失败：未知异常</source>
            <translation>Failed to read the reference image: unknown exception</translation>
        </message>
        <message>
            <source>没有模型</source>
            <translation>No model</translation>
        </message>
        <message>
            <source>没有模型文件：%1</source>
            <translation>No model file: %1</translation>
        </message>
        <message>
            <source>尚未训练（%1）</source>
            <translation>Not trained yet (%1)</translation>
        </message>
        <message>
            <source>尚未训练或模型为旧版，请先训练（缺 %1）</source>
            <translation>Not trained yet, or the model is an old version; train first (missing %1)</translation>
        </message>
        <message>
            <source>训练摘要不完整（可能正在重训），请稍后再试：%1</source>
            <translation>The training summary is incomplete (retraining may be in progress); try again later: %1</translation>
        </message>
        <message>
            <source>读模型资产失败：%1</source>
            <translation>Failed to read the model assets: %1</translation>
        </message>
        <message>
            <source>读模型资产失败：未知异常</source>
            <translation>Failed to read the model assets: unknown exception</translation>
        </message>
        <message>
            <source> · 平滑 %1</source>
            <translation> · smoothing %1</translation>
        </message>
        <message>
            <source> · 纹理模板</source>
            <translation> · textured template</translation>
        </message>
        <message>
            <source>对比度 低/高/最小 = %1/%2/%3 · 层数 %4%5 · 训练于 %6</source>
            <translation>Contrast low/high/min = %1/%2/%3 · levels %4%5 · trained %6</translation>
        </message>
        <message>
            <source>模型区 %1×%2 px · 参考点 (%3, %4)%5</source>
            <translation>Model region %1×%2 px · reference point (%3, %4)%5</translation>
        </message>
        <message>
            <source> · 模式 %1</source>
            <translation> · mode %1</translation>
        </message>
        <message>
            <source>参考图未设</source>
            <translation>Reference image not set</translation>
        </message>
        <message>
            <source>参考图文件不存在：%1</source>
            <translation>Reference image file not found: %1</translation>
        </message>
        <message>
            <source>参考图读不出来：%1（%2）</source>
            <translation>Cannot read the reference image: %1 (%2)</translation>
        </message>
        <message>
            <source>参考图 %1×%2 与当前工作图 %3×%4 图幅不同</source>
            <translation>Reference image %1×%2 differs in size from the current working image %3×%4</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TemplateBundle</name>
        <message>
            <source>文件不在：%1</source>
            <translation>File not found: %1</translation>
        </message>
        <message>
            <source>旧文件删不掉（可能被占用）：%1</source>
            <translation>Cannot delete the old file (it may be in use): %1</translation>
        </message>
        <message>
            <source>拷贝失败：%1 → %2</source>
            <translation>Copy failed: %1 → %2</translation>
        </message>
        <message>
            <source>节点不在方案里</source>
            <translation>The node is not in the recipe</translation>
        </message>
        <message>
            <source>这个算子没有模板可存</source>
            <translation>This tool has no template to save</translation>
        </message>
        <message>
            <source>还没建过模，没有可存的模板</source>
            <translation>No model built yet; there is no template to save</translation>
        </message>
        <message>
            <source>这个节点用的是多模板清单，参考图在清单的每一条里，而模板包只存节点级的那一份——暂不支持多模板</source>
            <translation>This node uses a multi-template list, where each entry has its own reference image, but a template package only holds the node-level one — multiple templates are not supported yet</translation>
        </message>
        <message>
            <source>建不了目录：%1</source>
            <translation>Cannot create folder: %1</translation>
        </message>
        <message>
            <source>写不了 %1</source>
            <translation>Cannot write %1</translation>
        </message>
        <message>
            <source>这个目录里没有 %1，不像是一个模板包</source>
            <translation>This folder has no %1; it does not look like a template package</translation>
        </message>
        <message>
            <source>模板包版本是 %1，本软件认的是 %2</source>
            <translation>The template package version is %1; this software reads %2</translation>
        </message>
        <message>
            <source>这份模板是给「%1」用的，当前节点是「%2」</source>
            <translation>This template is for "%1"; the current node is "%2"</translation>
        </message>
        <message>
            <source>模板包里没有参考图（%1）</source>
            <translation>The template package has no reference image (%1)</translation>
        </message>
        <message>
            <source>建不了资产目录：%1</source>
            <translation>Cannot create the asset folder: %1</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>参考图指不过去：%1</source>
            <translation>The reference image cannot be pointed to: %1</translation>
        </message>
        <message>
            <source>已装载，但这几个参数被拒：%1</source>
            <translation>Loaded, but these parameters were rejected: %1</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TemplateList</name>
        <message>
            <source>模板列表不是合法的 JSON（%1，位置 %2）</source>
            <translation>The template list is not valid JSON (%1, at position %2)</translation>
        </message>
        <message>
            <source>模板列表必须是一个 JSON 数组（形如 [{...},{...}]）</source>
            <translation>The template list must be a JSON array (like [{...},{...}])</translation>
        </message>
        <message>
            <source>有一份模板没有名字：名字是查找结果里区分「这个实例是哪个模板匹到的」的唯一凭据，不能留空</source>
            <translation>A template has no name: the name is the only way the find results tell which template matched an instance, so it cannot be empty</translation>
        </message>
        <message>
            <source>模板名「%1」是 HALCON 的保留词（all / best 用来选择匹配结果），请换一个名字</source>
            <translation>Template name "%1" is reserved by HALCON (all / best select match results); choose another name</translation>
        </message>
        <message>
            <source>模板名「%1」重复了：一起查找的几份模板，名字必须两两不同（否则 HALCON 会当场报错）</source>
            <translation>Template name "%1" is duplicated: templates searched together must all have different names (otherwise HALCON reports an error right away)</translation>
        </message>
        <message>
            <source>模板「%1」与前面某一份用了同一张参考图（%2）：两者的模型/轮廓/摘要三份资产会互相覆盖，请各自用一张单独的参考图</source>
            <translation>Template "%1" uses the same reference image as an earlier one (%2): their model / contour / summary assets would overwrite each other; give each its own reference image</translation>
        </message>
        <message>
            <source>模板</source>
            <translation>Template</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TemplatePane</name>
        <message>
            <source>模板</source>
            <translation>Template</translation>
        </message>
        <message>
            <source>金字塔层次：全部</source>
            <translation>Pyramid level: all</translation>
        </message>
        <message>
            <source>拖它看模型在每一层金字塔上长什么样。顶层只剩零星几个点，说明层数建多了——找得快但容易丢件</source>
            <translation>Drag it to see what the model looks like at each pyramid level. If only a few scattered points are left at the top level, too many levels were built — fast to find but easy to miss parts</translation>
        </message>
        <message>
            <source>金字塔层次：全部（共 %1 层）</source>
            <translation>Pyramid level: all (%1 levels)</translation>
        </message>
        <message>
            <source>第 %1 层：%2 点</source>
            <translation>Level %1: %2 points</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ToolBox</name>
        <message>
            <source>搜索工具…</source>
            <translation>Search tools…</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ToolCatalog</name>
        <message>
            <source>图像源</source>
            <translation>Image Source</translation>
        </message>
        <message>
            <source>从相机或文件取一张图，是每条流程的第一步</source>
            <translation>Takes an image from a camera or a file; the first step of every flow</translation>
        </message>
        <message>
            <source>取图</source>
            <translation>grab image</translation>
        </message>
        <message>
            <source>相机</source>
            <translation>camera</translation>
        </message>
        <message>
            <source>图像</source>
            <translation>image</translation>
        </message>
        <message>
            <source>预处理</source>
            <translation>Preprocess</translation>
        </message>
        <message>
            <source>先把图滤一滤：去噪、增强对比、帧平均</source>
            <translation>Filter the image first: denoise, enhance contrast, average frames</translation>
        </message>
        <message>
            <source>滤波</source>
            <translation>filter</translation>
        </message>
        <message>
            <source>去噪</source>
            <translation>denoise</translation>
        </message>
        <message>
            <source>增强</source>
            <translation>enhance</translation>
        </message>
        <message>
            <source>几何校正</source>
            <translation>Rectify</translation>
        </message>
        <message>
            <source>把镜头畸变或斜拍的图拉直，量尺寸前先做</source>
            <translation>Straighten images with lens distortion or taken at an angle; do it before measuring dimensions</translation>
        </message>
        <message>
            <source>畸变</source>
            <translation>distortion</translation>
        </message>
        <message>
            <source>拉直</source>
            <translation>straighten</translation>
        </message>
        <message>
            <source>校正</source>
            <translation>correction</translation>
        </message>
        <message>
            <source>表面纹理</source>
            <translation>Surface Texture</translation>
        </message>
        <message>
            <source>压掉周期纹理/渐变照明让缺陷凸出来，顺带量表面花不花</source>
            <translation>Suppress periodic texture / uneven lighting so defects stand out, and measure how busy the surface is</translation>
        </message>
        <message>
            <source>纹理</source>
            <translation>texture</translation>
        </message>
        <message>
            <source>傅里叶</source>
            <translation>Fourier</translation>
        </message>
        <message>
            <source>带通</source>
            <translation>band-pass</translation>
        </message>
        <message>
            <source>顶帽</source>
            <translation>top-hat</translation>
        </message>
        <message>
            <source>共生矩阵</source>
            <translation>co-occurrence matrix</translation>
        </message>
        <message>
            <source>网纹</source>
            <translation>knurl</translation>
        </message>
        <message>
            <source>二值化</source>
            <translation>Binarize</translation>
        </message>
        <message>
            <source>按阈值把图分成黑白两块，顺带给出前景占多少</source>
            <translation>Split the image into black and white by a threshold, and report how much is foreground</translation>
        </message>
        <message>
            <source>阈值</source>
            <translation>threshold</translation>
        </message>
        <message>
            <source>分割</source>
            <translation>segmentation</translation>
        </message>
        <message>
            <source>大津</source>
            <translation>Otsu</translation>
        </message>
        <message>
            <source>黑白</source>
            <translation>black and white</translation>
        </message>
        <message>
            <source>覆盖率</source>
            <translation>coverage</translation>
        </message>
        <message>
            <source>图像运算</source>
            <translation>Image Math</translation>
        </message>
        <message>
            <source>两张图相减/相加/相乘：有无检测、异物比对、按掩模只留一块</source>
            <translation>Subtract / add / multiply two images: presence check, foreign-object comparison, keep one area with a mask</translation>
        </message>
        <message>
            <source>相减</source>
            <translation>subtract</translation>
        </message>
        <message>
            <source>差分</source>
            <translation>difference</translation>
        </message>
        <message>
            <source>掩模</source>
            <translation>mask</translation>
        </message>
        <message>
            <source>有无</source>
            <translation>presence</translation>
        </message>
        <message>
            <source>两张图</source>
            <translation>two images</translation>
        </message>
        <message>
            <source>图像变换</source>
            <translation>Image Transform</translation>
        </message>
        <message>
            <source>相机装歪了转回来、装反了镜像回来、整幅缩小提速、梯形拉成矩形</source>
            <translation>Rotate back a tilted camera, mirror back a flipped one, shrink the whole image for speed, pull a trapezoid into a rectangle</translation>
        </message>
        <message>
            <source>旋转</source>
            <translation>rotate</translation>
        </message>
        <message>
            <source>镜像</source>
            <translation>mirror</translation>
        </message>
        <message>
            <source>翻转</source>
            <translation>flip</translation>
        </message>
        <message>
            <source>缩放</source>
            <translation>scale</translation>
        </message>
        <message>
            <source>透视</source>
            <translation>perspective</translation>
        </message>
        <message>
            <source>拉正</source>
            <translation>deskew</translation>
        </message>
        <message>
            <source>边缘图</source>
            <translation>Edge Image</translation>
        </message>
        <message>
            <source>把图变成边缘图给下游用，边缘占比还能直接判表面花没花</source>
            <translation>Turn the image into an edge image for downstream tools; the edge ratio can also judge directly whether the surface is marred</translation>
        </message>
        <message>
            <source>边缘</source>
            <translation>edge</translation>
        </message>
        <message>
            <source>梯度</source>
            <translation>gradient</translation>
        </message>
        <message>
            <source>轮廓</source>
            <translation>contour</translation>
        </message>
        <message>
            <source>颜色提取</source>
            <translation>Color Extract</translation>
        </message>
        <message>
            <source>彩色图专用：取一个通道，或按参考色挑出某个颜色的区域</source>
            <translation>For color images: take one channel, or pick out areas of a given color by a reference color</translation>
        </message>
        <message>
            <source>颜色</source>
            <translation>color</translation>
        </message>
        <message>
            <source>彩色</source>
            <translation>colour</translation>
        </message>
        <message>
            <source>色差</source>
            <translation>color difference</translation>
        </message>
        <message>
            <source>饱和度</source>
            <translation>saturation</translation>
        </message>
        <message>
            <source>线序</source>
            <translation>wire order</translation>
        </message>
        <message>
            <source>混料</source>
            <translation>mixed parts</translation>
        </message>
        <message>
            <source>光度立体</source>
            <translation>Photometric Stereo</translation>
        </message>
        <message>
            <source>换几个方向的光各拍一张，算出表面法线；反照率图把高低差造成的明暗整片抹平，只剩材质与缺陷</source>
            <translation>Take one image per light direction and compute surface normals; the albedo image flattens the shading caused by height differences, leaving only material and defects</translation>
        </message>
        <message>
            <source>光度</source>
            <translation>photometric</translation>
        </message>
        <message>
            <source>立体</source>
            <translation>stereo</translation>
        </message>
        <message>
            <source>法线</source>
            <translation>normal</translation>
        </message>
        <message>
            <source>反照率</source>
            <translation>albedo</translation>
        </message>
        <message>
            <source>高低差</source>
            <translation>height difference</translation>
        </message>
        <message>
            <source>压痕</source>
            <translation>dent</translation>
        </message>
        <message>
            <source>凹凸</source>
            <translation>bump</translation>
        </message>
        <message>
            <source>多光源</source>
            <translation>multi-light</translation>
        </message>
        <message>
            <source>景深融合</source>
            <translation>Focus Stacking</translation>
        </message>
        <message>
            <source>不同对焦距离各拍一张，逐像素挑最清晰的那层拼成处处清晰的图，顺带给一张深度图</source>
            <translation>Take one image per focus distance and pick the sharpest layer pixel by pixel to build an image sharp everywhere, plus a depth map</translation>
        </message>
        <message>
            <source>景深</source>
            <translation>depth of field</translation>
        </message>
        <message>
            <source>融合</source>
            <translation>fusion</translation>
        </message>
        <message>
            <source>对焦</source>
            <translation>focus</translation>
        </message>
        <message>
            <source>清晰</source>
            <translation>sharp</translation>
        </message>
        <message>
            <source>Z扫描</source>
            <translation>Z scan</translation>
        </message>
        <message>
            <source>深度</source>
            <translation>depth</translation>
        </message>
        <message>
            <source>去模糊</source>
            <translation>Deblur</translation>
        </message>
        <message>
            <source>单张图上锐化或反卷积：能救整张有点发软的图；救不了「这块清楚那块糊」，那要景深融合</source>
            <translation>Sharpen or deconvolve a single image: it can rescue an image that is slightly soft overall, but not "this part sharp, that part blurred" — that needs focus stacking</translation>
        </message>
        <message>
            <source>锐化</source>
            <translation>sharpen</translation>
        </message>
        <message>
            <source>反卷积</source>
            <translation>deconvolution</translation>
        </message>
        <message>
            <source>维纳</source>
            <translation>Wiener</translation>
        </message>
        <message>
            <source>发软</source>
            <translation>soft</translation>
        </message>
        <message>
            <source>运动模糊</source>
            <translation>motion blur</translation>
        </message>
        <message>
            <source>拖影</source>
            <translation>smear</translation>
        </message>
        <message>
            <source>散焦</source>
            <translation>defocus</translation>
        </message>
        <message>
            <source>轮廓匹配</source>
            <translation>Shape Match</translation>
        </message>
        <message>
            <source>三个匹配里的首选：按边缘轮廓找，抗光照变化、能缩放、件被挡住一部分也找得到</source>
            <translation>First choice of the three matchers: finds by edge contours; robust to lighting changes, handles scaling, and still finds parts that are partly covered</translation>
        </message>
        <message>
            <source>形状</source>
            <translation>shape</translation>
        </message>
        <message>
            <source>模板</source>
            <translation>Template</translation>
        </message>
        <message>
            <source>匹配</source>
            <translation>Match</translation>
        </message>
        <message>
            <source>定位</source>
            <translation>Locate</translation>
        </message>
        <message>
            <source>角度</source>
            <translation>angle</translation>
        </message>
        <message>
            <source>灰度匹配</source>
            <translation>Gray Match</translation>
        </message>
        <message>
            <source>图失焦发糊、或表面是纹理没有清晰边缘时改用它；代价是不抗遮挡、不抗大幅缩放</source>
            <translation>Use it when the image is out of focus, or the surface is textured without clear edges; the cost is no tolerance of occlusion or large scaling</translation>
        </message>
        <message>
            <source>相关</source>
            <translation>correlation</translation>
        </message>
        <message>
            <source>灰度</source>
            <translation>gray</translation>
        </message>
        <message>
            <source>失焦</source>
            <translation>out of focus</translation>
        </message>
        <message>
            <source>模糊</source>
            <translation>blur</translation>
        </message>
        <message>
            <source>形变匹配</source>
            <translation>Deformable Match</translation>
        </message>
        <message>
            <source>件本身会弯会胀（软包、皮革、薄膜），或相机斜着看平面时才用它；比前两个慢不少</source>
            <translation>Only when the part itself bends or swells (soft packs, leather, film), or the camera views a plane at an angle; much slower than the other two</translation>
        </message>
        <message>
            <source>形变</source>
            <translation>deformation</translation>
        </message>
        <message>
            <source>描述符</source>
            <translation>descriptor</translation>
        </message>
        <message>
            <source>单应</source>
            <translation>homography</translation>
        </message>
        <message>
            <source>弯曲</source>
            <translation>bend</translation>
        </message>
        <message>
            <source>软包</source>
            <translation>soft pack</translation>
        </message>
        <message>
            <source>皮革</source>
            <translation>leather</translation>
        </message>
        <message>
            <source>拟合直线</source>
            <translation>Fit Line</translation>
        </message>
        <message>
            <source>沿边缘找一条直线（多卡尺 + 拟合），得到位置、角度与直线度</source>
            <translation>Find a straight line along an edge (multiple calipers + fitting): position, angle and straightness</translation>
        </message>
        <message>
            <source>直线</source>
            <translation>line</translation>
        </message>
        <message>
            <source>找线</source>
            <translation>find line</translation>
        </message>
        <message>
            <source>找直线</source>
            <translation>find straight line</translation>
        </message>
        <message>
            <source>边</source>
            <translation>edge line</translation>
        </message>
        <message>
            <source>直线度</source>
            <translation>straightness</translation>
        </message>
        <message>
            <source>位置修正</source>
            <translation>Position Correction</translation>
        </message>
        <message>
            <source>零件偏了就把后面所有测量框一起挪过去</source>
            <translation>When the part is offset, move all the measurement regions after it along with it</translation>
        </message>
        <message>
            <source>修正</source>
            <translation>correction</translation>
        </message>
        <message>
            <source>跟随</source>
            <translation>follow</translation>
        </message>
        <message>
            <source>基准</source>
            <translation>reference</translation>
        </message>
        <message>
            <source>卡尺</source>
            <translation>Caliper</translation>
        </message>
        <message>
            <source>量两条边之间的距离：宽度、间距、台阶</source>
            <translation>Measure the distance between two edges: width, spacing, step</translation>
        </message>
        <message>
            <source>宽度</source>
            <translation>width</translation>
        </message>
        <message>
            <source>间距</source>
            <translation>spacing</translation>
        </message>
        <message>
            <source>距离</source>
            <translation>distance</translation>
        </message>
        <message>
            <source>边距</source>
            <translation>edge distance</translation>
        </message>
        <message>
            <source>卡尺阵列</source>
            <translation>Caliper Array</translation>
        </message>
        <message>
            <source>沿一圈或一段量很多处壁厚/间距，看均不均匀</source>
            <translation>Measure wall thickness / spacing at many places around a ring or along a segment to check uniformity</translation>
        </message>
        <message>
            <source>壁厚</source>
            <translation>wall thickness</translation>
        </message>
        <message>
            <source>均匀</source>
            <translation>uniform</translation>
        </message>
        <message>
            <source>阵列</source>
            <translation>array</translation>
        </message>
        <message>
            <source>找圆</source>
            <translation>Find Circle</translation>
        </message>
        <message>
            <source>量圆的直径与圆心，也能判圆度</source>
            <translation>Measure a circle's diameter and center; can also judge roundness</translation>
        </message>
        <message>
            <source>直径</source>
            <translation>diameter</translation>
        </message>
        <message>
            <source>圆心</source>
            <translation>center</translation>
        </message>
        <message>
            <source>圆度</source>
            <translation>roundness</translation>
        </message>
        <message>
            <source>半径</source>
            <translation>radius</translation>
        </message>
        <message>
            <source>圆</source>
            <translation>circle</translation>
        </message>
        <message>
            <source>找椭圆</source>
            <translation>Find Ellipse</translation>
        </message>
        <message>
            <source>量椭圆的长短轴与中心</source>
            <translation>Measure an ellipse's major and minor axes and center</translation>
        </message>
        <message>
            <source>椭圆</source>
            <translation>ellipse</translation>
        </message>
        <message>
            <source>长轴</source>
            <translation>major axis</translation>
        </message>
        <message>
            <source>短轴</source>
            <translation>minor axis</translation>
        </message>
        <message>
            <source>找矩形</source>
            <translation>Find Rectangle</translation>
        </message>
        <message>
            <source>量矩形的长宽与中心、角度</source>
            <translation>Measure a rectangle's length, width, center and angle</translation>
        </message>
        <message>
            <source>矩形</source>
            <translation>rectangle</translation>
        </message>
        <message>
            <source>长宽</source>
            <translation>length and width</translation>
        </message>
        <message>
            <source>方</source>
            <translation>square</translation>
        </message>
        <message>
            <source>找顶点</source>
            <translation>Find Corner</translation>
        </message>
        <message>
            <source>两条边求交点，定一个角的位置与夹角</source>
            <translation>Intersect two edges to locate a corner and its angle</translation>
        </message>
        <message>
            <source>顶点</source>
            <translation>vertex</translation>
        </message>
        <message>
            <source>角点</source>
            <translation>corner</translation>
        </message>
        <message>
            <source>交点</source>
            <translation>intersection</translation>
        </message>
        <message>
            <source>夹角</source>
            <translation>included angle</translation>
        </message>
        <message>
            <source>斑点</source>
            <translation>Blob</translation>
        </message>
        <message>
            <source>数亮斑/暗斑：有几个、多大、在哪</source>
            <translation>Count bright / dark spots: how many, how big, where</translation>
        </message>
        <message>
            <source>连通域</source>
            <translation>connected region</translation>
        </message>
        <message>
            <source>面积</source>
            <translation>area</translation>
        </message>
        <message>
            <source>个数</source>
            <translation>count</translation>
        </message>
        <message>
            <source>污点</source>
            <translation>stain</translation>
        </message>
        <message>
            <source>浓淡检测</source>
            <translation>Intensity Check</translation>
        </message>
        <message>
            <source>看一块区域的平均亮度，判有没有、够不够亮</source>
            <translation>Check the average brightness of an area: whether something is there, whether it is bright enough</translation>
        </message>
        <message>
            <source>亮度</source>
            <translation>brightness</translation>
        </message>
        <message>
            <source>浓淡</source>
            <translation>intensity</translation>
        </message>
        <message>
            <source>均值</source>
            <translation>mean</translation>
        </message>
        <message>
            <source>轮廓缺陷</source>
            <translation>Contour Defect</translation>
        </message>
        <message>
            <source>实测轮廓与理想线/圆/椭圆的偏差：崩边、毛刺、缺口各在哪、多深</source>
            <translation>Deviation of the measured contour from an ideal line / circle / ellipse: where chipped edges, burrs and notches are, and how deep</translation>
        </message>
        <message>
            <source>崩边</source>
            <translation>chipped edge</translation>
        </message>
        <message>
            <source>毛刺</source>
            <translation>burr</translation>
        </message>
        <message>
            <source>缺口</source>
            <translation>notch</translation>
        </message>
        <message>
            <source>缺陷</source>
            <translation>defect</translation>
        </message>
        <message>
            <source>差分比对</source>
            <translation>Variation Compare</translation>
        </message>
        <message>
            <source>教几张好图建方差模型，逐像素比出印刷/图案上哪里不一样</source>
            <translation>Teach a few good images to build a variation model and compare pixel by pixel where print / pattern differs</translation>
        </message>
        <message>
            <source>比对</source>
            <translation>compare</translation>
        </message>
        <message>
            <source>印刷</source>
            <translation>print</translation>
        </message>
        <message>
            <source>图案</source>
            <translation>pattern</translation>
        </message>
        <message>
            <source>示教</source>
            <translation>teach</translation>
        </message>
        <message>
            <source>划痕</source>
            <translation>Scratch</translation>
        </message>
        <message>
            <source>找细长的划痕/裂纹/拉丝：几条、多长、多宽</source>
            <translation>Find thin, long scratches / cracks / brushing marks: how many, how long, how wide</translation>
        </message>
        <message>
            <source>裂纹</source>
            <translation>crack</translation>
        </message>
        <message>
            <source>拉丝</source>
            <translation>brushing</translation>
        </message>
        <message>
            <source>线状</source>
            <translation>linear</translation>
        </message>
        <message>
            <source>跳线</source>
            <translation>skipped stitch</translation>
        </message>
        <message>
            <source>成像质量</source>
            <translation>Image Quality</translation>
        </message>
        <message>
            <source>这一帧拍得能不能用：过曝削顶、欠曝压黑、离焦、对比度</source>
            <translation>Is this frame usable: overexposed clipping, underexposed black crush, defocus, contrast</translation>
        </message>
        <message>
            <source>成像</source>
            <translation>imaging</translation>
        </message>
        <message>
            <source>曝光</source>
            <translation>exposure</translation>
        </message>
        <message>
            <source>过曝</source>
            <translation>overexposure</translation>
        </message>
        <message>
            <source>离焦</source>
            <translation>defocus</translation>
        </message>
        <message>
            <source>清晰度</source>
            <translation>sharpness</translation>
        </message>
        <message>
            <source>对比度</source>
            <translation>contrast</translation>
        </message>
        <message>
            <source>几何运算</source>
            <translation>Geometry Calc</translation>
        </message>
        <message>
            <source>拿前面测出的点线圆再算：距离、角度、平行度</source>
            <translation>Compute further from points, lines and circles measured earlier: distance, angle, parallelism</translation>
        </message>
        <message>
            <source>几何</source>
            <translation>geometry</translation>
        </message>
        <message>
            <source>平行</source>
            <translation>parallel</translation>
        </message>
        <message>
            <source>垂直</source>
            <translation>perpendicular</translation>
        </message>
        <message>
            <source>中点</source>
            <translation>midpoint</translation>
        </message>
        <message>
            <source>像素转物理</source>
            <translation>Pixel to Physical</translation>
        </message>
        <message>
            <source>把像素读数换成毫米，按物理单位判上下限</source>
            <translation>Convert pixel readings to millimeters and judge limits in physical units</translation>
        </message>
        <message>
            <source>毫米</source>
            <translation>millimeter</translation>
        </message>
        <message>
            <source>单位</source>
            <translation>unit</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>calibration</translation>
        </message>
        <message>
            <source>物理</source>
            <translation>physical</translation>
        </message>
        <message>
            <source>一维码</source>
            <translation>Barcode</translation>
        </message>
        <message>
            <source>读一维条码</source>
            <translation>Read 1D barcodes</translation>
        </message>
        <message>
            <source>条码</source>
            <translation>barcode</translation>
        </message>
        <message>
            <source>条形码</source>
            <translation>bar code</translation>
        </message>
        <message>
            <source>二维码</source>
            <translation>2D Code</translation>
        </message>
        <message>
            <source>读二维码（QR / DataMatrix）</source>
            <translation>Read 2D codes (QR / DataMatrix)</translation>
        </message>
        <message>
            <source>识别印刷字符</source>
            <translation>Recognize printed characters</translation>
        </message>
        <message>
            <source>字符</source>
            <translation>character</translation>
        </message>
        <message>
            <source>文字</source>
            <translation>text</translation>
        </message>
        <message>
            <source>识别</source>
            <translation>recognition</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Judge</translation>
        </message>
        <message>
            <source>把前面各项结果合成一个总判定 OK/NG</source>
            <translation>Combine the results before it into one overall verdict OK/NG</translation>
        </message>
        <message>
            <source>合格</source>
            <translation>pass</translation>
        </message>
        <message>
            <source>总判</source>
            <translation>overall verdict</translation>
        </message>
        <message>
            <source>条件</source>
            <translation>Condition</translation>
        </message>
        <message>
            <source>按上游结果决定后面那一支跑不跑：连在它后面的都归它管，不放行时整支记「不适用」，不算 NG</source>
            <translation>Decide from upstream results whether the branch after it runs: everything wired after it is governed by it; when it blocks, the whole branch is recorded as "N/A", not NG</translation>
        </message>
        <message>
            <source>分支</source>
            <translation>branch</translation>
        </message>
        <message>
            <source>跳过</source>
            <translation>skip</translation>
        </message>
        <message>
            <source>如果</source>
            <translation>if</translation>
        </message>
        <message>
            <source>正反面</source>
            <translation>front / back</translation>
        </message>
        <message>
            <source>型号</source>
            <translation>model</translation>
        </message>
        <message>
            <source>计算</source>
            <translation>Calculate</translation>
        </message>
        <message>
            <source>按表达式算上游的值并判上下限：两点间距、比值、多项合判……引用写成 {节点.字段}</source>
            <translation>Compute upstream values with expressions and judge limits: distance between two points, ratios, combined judgments… refer to them as {node.field}</translation>
        </message>
        <message>
            <source>表达式</source>
            <translation>expression</translation>
        </message>
        <message>
            <source>公式</source>
            <translation>formula</translation>
        </message>
        <message>
            <source>规则</source>
            <translation>rule</translation>
        </message>
        <message>
            <source>比值</source>
            <translation>ratio</translation>
        </message>
        <message>
            <source>PLC读</source>
            <translation>PLC Read</translation>
        </message>
        <message>
            <source>从 PLC 寄存器读一个值进来</source>
            <translation>Read a value in from a PLC register</translation>
        </message>
        <message>
            <source>寄存器</source>
            <translation>register</translation>
        </message>
        <message>
            <source>读取</source>
            <translation>read</translation>
        </message>
        <message>
            <source>PLC写</source>
            <translation>PLC Write</translation>
        </message>
        <message>
            <source>把结果写到 PLC 寄存器</source>
            <translation>Write the result to a PLC register</translation>
        </message>
        <message>
            <source>写入</source>
            <translation>write</translation>
        </message>
        <message>
            <source>发送结果</source>
            <translation>Send Result</translation>
        </message>
        <message>
            <source>把结果按协议发给上位机</source>
            <translation>Send the result to the host by protocol</translation>
        </message>
        <message>
            <source>上位机</source>
            <translation>host</translation>
        </message>
        <message>
            <source>发送</source>
            <translation>send</translation>
        </message>
        <message>
            <source>通信</source>
            <translation>Communication</translation>
        </message>
        <message>
            <source>内部用的示例算子，一般不用</source>
            <translation>An internal sample tool; normally not used</translation>
        </message>
        <message>
            <source>示例</source>
            <translation>sample</translation>
        </message>
        <message>
            <source>采集</source>
            <translation>Acquire</translation>
        </message>
        <message>
            <source>测量</source>
            <translation>Measure</translation>
        </message>
        <message>
            <source>读码识别</source>
            <translation>Codes &amp; Text</translation>
        </message>
        <message>
            <source>其它</source>
            <translation>Other</translation>
        </message>
        <message>
            <source>逻辑</source>
            <translation>Logic</translation>
        </message>
        <message>
            <source>有没有</source>
            <translation>Presence</translation>
        </message>
        <message>
            <source>在哪里</source>
            <translation>Position</translation>
        </message>
        <message>
            <source>多大</source>
            <translation>Size</translation>
        </message>
        <message>
            <source>有没有缺陷</source>
            <translation>Defects</translation>
        </message>
        <message>
            <source>读码</source>
            <translation>Read Codes</translation>
        </message>
        <message>
            <source>读字</source>
            <translation>Read Text</translation>
        </message>
        <message>
            <source>亮度/颜色</source>
            <translation>Brightness / Color</translation>
        </message>
        <message>
            <source>算一算/判一判</source>
            <translation>Calculate / Judge</translation>
        </message>
        <message>
            <source>送出去</source>
            <translation>Send Out</translation>
        </message>
        <message>
            <source>零件在不在、有几个</source>
            <translation>Is the part there, how many</translation>
        </message>
        <message>
            <source>位置、角度、偏了多少</source>
            <translation>Position, angle, how far off</translation>
        </message>
        <message>
            <source>长宽高、直径、间距</source>
            <translation>Length, width, height, diameter, spacing</translation>
        </message>
        <message>
            <source>划痕、脏污、缺角、气泡</source>
            <translation>Scratches, stains, chipped corners, bubbles</translation>
        </message>
        <message>
            <source>一维码、二维码</source>
            <translation>1D codes, 2D codes</translation>
        </message>
        <message>
            <source>印刷字符、批号</source>
            <translation>Printed characters, lot numbers</translation>
        </message>
        <message>
            <source>够不够亮、颜色对不对</source>
            <translation>Bright enough, right color</translation>
        </message>
        <message>
            <source>拿测出来的数再算、合成总判定</source>
            <translation>Compute from measured values, combine into an overall verdict</translation>
        </message>
        <message>
            <source>写 PLC、发给上位机</source>
            <translation>Write PLC, send to the host</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ToolPicker</name>
        <message>
            <source>添加工具</source>
            <translation>Add Tool</translation>
        </message>
        <message>
            <source>想做什么？例如：直径、有没有、二维码、PLC…</source>
            <translation>What do you want to do? e.g. diameter, presence, 2D code, PLC…</translation>
        </message>
        <message>
            <source>添加</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>按这个目的生成骨架</source>
            <translation>Build a Skeleton for This Purpose</translation>
        </message>
        <message>
            <source>一键搭出这个目的的节点链（图像源 → … → 判定），再逐个调参</source>
            <translation>Build the node chain for this purpose in one go (Image Source → … → Judge), then tune each node</translation>
        </message>
        <message>
            <source>%1（%2）
%3</source>
            <translation>%1 (%2)
%3</translation>
        </message>
        <message>
            <source>没有叫「%1」的工具。试试换个说法，或在左边按目的翻</source>
            <translation>No tool called "%1". Try other words, or browse by purpose on the left</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TopBar</name>
        <message>
            <source>关于 Quartz：版本、构建、Qt / HALCON、许可</source>
            <translation>About Quartz: version, build, Qt / HALCON, license</translation>
        </message>
        <message>
            <source>换型：选一份方案切过去</source>
            <translation>Changeover: pick a recipe to switch to</translation>
        </message>
        <message>
            <source>配方…</source>
            <translation>Recipes…</translation>
        </message>
        <message>
            <source>配方管理：另存为新配方、重命名、删除</source>
            <translation>Recipe management: save as new, rename, delete</translation>
        </message>
        <message>
            <source>生产</source>
            <translation>Run</translation>
        </message>
        <message>
            <source>生产态：只看不改，所有改参入口都不出现</source>
            <translation>Run mode: view only; no parameter editing is offered</translation>
        </message>
        <message>
            <source>调机</source>
            <translation>Setup</translation>
        </message>
        <message>
            <source>调机态：左侧五步导航，可改方案与参数</source>
            <translation>Setup mode: five-step navigation on the left; recipes and parameters can be changed</translation>
        </message>
        <message>
            <source>启动</source>
            <translation>Start</translation>
        </message>
        <message>
            <source>下一帧</source>
            <translation>Next Frame</translation>
        </message>
        <message>
            <source>编辑流程</source>
            <translation>Edit Flow</translation>
        </message>
        <message>
            <source>界面</source>
            <translation>Layout</translation>
        </message>
        <message>
            <source>界面编辑：拖拽调整各面板的位置与大小，按产品存成不同布局</source>
            <translation>Layout editing: drag to arrange panel positions and sizes; save different layouts per product</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>Calibrate</translation>
        </message>
        <message>
            <source>为当前工位做标定：比例 / 九点 / 标定板，五步向导</source>
            <translation>Calibrate the current station: scale / nine-point / calibration plate, five-step wizard</translation>
        </message>
        <message>
            <source>设备</source>
            <translation>Devices</translation>
        </message>
        <message>
            <source>相机：实时画面、曝光 / 增益 / 图幅；工位：每个工位用哪台相机、怎么触发</source>
            <translation>Cameras: live view, exposure / gain / image size; stations: which camera each station uses and how it is triggered</translation>
        </message>
        <message>
            <source>模板设置</source>
            <translation>Template Setup</translation>
        </message>
        <message>
            <source>操作员</source>
            <translation>Operator</translation>
        </message>
        <message>
            <source>当前用户与角色。操作员只能切方案、看结果、确认报警；进调机要工程师或管理员登录</source>
            <translation>Current user and role. Operators can only switch recipes, view results and acknowledge alarms; setup requires an engineer or administrator login</translation>
        </message>
        <message>
            <source>登录</source>
            <translation>Log In</translation>
        </message>
        <message>
            <source>系统设置</source>
            <translation>System Settings</translation>
        </message>
        <message>
            <source>系统设置：自动运行、存储与存图（记录库 / 存图条件 / 磁盘清理 / 导出）、用户、日志与诊断包</source>
            <translation>System settings: auto-run, storage and image saving (record database / save conditions / disk cleanup / export), users, logs and diagnostic package</translation>
        </message>
        <message>
            <source>退出</source>
            <translation>Exit</translation>
        </message>
        <message>
            <source>退出 Quartz（会先确认；方案改动按关窗规则自动保存）</source>
            <translation>Exit Quartz (asks first; recipe changes are saved by the close rules)</translation>
        </message>
        <message>
            <source>注销</source>
            <translation>Log Out</translation>
        </message>
        <message>
            <source>实时</source>
            <translation>Live</translation>
        </message>
        <message>
            <source>单帧</source>
            <translation>Single</translation>
        </message>
        <message>
            <source>预览</source>
            <translation>Preview</translation>
        </message>
        <message>
            <source>实时：每检测一次就刷新画面
点一下 → 单帧（停在当前这一帧）</source>
            <translation>Live: the view refreshes on every inspection
Click → Single (freeze on the current frame)</translation>
        </message>
        <message>
            <source>单帧：停在当前这一帧，按「下一帧」前进一条
点一下 → 预览（相机自由出图，期间不检测）</source>
            <translation>Single: frozen on the current frame; "Next Frame" advances one
Click → Preview (the camera free-runs; no inspection meanwhile)</translation>
        </message>
        <message>
            <source>预览：相机脱离触发自由出图，期间不做检测、产线不出结果
点一下 → 回到实时</source>
            <translation>Preview: the camera free-runs without triggers; no inspection and no line results meanwhile
Click → back to Live</translation>
        </message>
        <message>
            <source>运行中</source>
            <translation>Running</translation>
        </message>
        <message>
            <source>已停止</source>
            <translation>Stopped</translation>
        </message>
        <message>
            <source>停止</source>
            <translation>Stop</translation>
        </message>
        <message>
            <source>相机 —</source>
            <translation>Camera —</translation>
        </message>
        <message>
            <source>换型：选一份方案切过去
%1</source>
            <translation>Changeover: pick a recipe to switch to
%1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TrialComm</name>
        <message>
            <source>…（共 %1 个）</source>
            <translation>… (%1 in total)</translation>
        </message>
        <message>
            <source>…（共 %1 字节）</source>
            <translation>… (%1 bytes in total)</translation>
        </message>
        <message>
            <source>通道 %1 写地址 %2 共 %3 字：%4</source>
            <translation>Channel %1 write address %2, %3 words: %4</translation>
        </message>
        <message>
            <source>通道 %1 发 %2 字节：%3</source>
            <translation>Channel %1 send %2 bytes: %3</translation>
        </message>
        <message>
            <source>通道 %1 读地址 %2 共 %3 字</source>
            <translation>Channel %1 read address %2, %3 words</translation>
        </message>
        <message>
            <source>：%1</source>
            <translation>: %1</translation>
        </message>
        <message>
            <source>未确认：%1</source>
            <translation>unconfirmed: %1</translation>
        </message>
        <message>
            <source>失败：%1</source>
            <translation>Failed: %1</translation>
        </message>
        <message>
            <source>已读</source>
            <translation>read</translation>
        </message>
        <message>
            <source>已发出</source>
            <translation>sent</translation>
        </message>
        <message>
            <source>拦下，未发送</source>
            <translation>intercepted, not sent</translation>
        </message>
        <message>
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
        <message>
            <source>拦下 %1 条输出（未发送）</source>
            <translation>Intercepted %1 outputs (not sent)</translation>
        </message>
        <message>
            <source>已发出 %1 条（真发）</source>
            <translation>Sent %1 (live)</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>已真发 %1 条</source>
            <translation>Live-sent %1</translation>
        </message>
        <message>
            <source>真发尝试 %1 条（成功 %2 条，其余未确认）</source>
            <translation>Live send attempted %1 (%2 succeeded, the rest unconfirmed)</translation>
        </message>
        <message>
            <source>真发已关闭（开关已弹起），本条未发送</source>
            <translation>Live send is off (the switch popped up); this one was not sent</translation>
        </message>
        <message>
            <source>「%1」不在这次点的范围里（只真发所点节点及其上游），本条只拦截</source>
            <translation>"%1" is outside the range clicked this time (only the clicked node and its upstream really send); this one is only intercepted</translation>
        </message>
        <message>
            <source>试跑没有通信校验件（内部错误）</source>
            <translation>The trial run has no communication validator (internal error)</translation>
        </message>
        <message>
            <source>试跑不读 PLC：通道 %1 地址 %2 共 %3 个字没有读——要读真值请打开「试跑真发」</source>
            <translation>Trial runs do not read the PLC: channel %1 address %2, %3 words not read — to read real values turn on "Trial Live Send"</translation>
        </message>
        <message>
            <source>试跑没有读通道 %1：%2</source>
            <translation>The trial run did not read channel %1: %2</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::TriggerModeText</name>
        <message>
            <source>连续</source>
            <translation>Continuous</translation>
        </message>
        <message>
            <source>硬触发</source>
            <translation>Hardware trigger</translation>
        </message>
        <message>
            <source>软触发</source>
            <translation>Software trigger</translation>
        </message>
        <message>
            <source>通信</source>
            <translation>Comm</translation>
        </message>
        <message>
            <source>IO 触发</source>
            <translation>IO trigger</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::UserManagerDialog</name>
        <message>
            <source>添加用户</source>
            <translation>Add User</translation>
        </message>
        <message>
            <source>用户名</source>
            <translation>User name</translation>
        </message>
        <message>
            <source>角色</source>
            <translation>Role</translation>
        </message>
        <message>
            <source>口令</source>
            <translation>Password</translation>
        </message>
        <message>
            <source>添加</source>
            <translation>Add</translation>
        </message>
        <message>
            <source>取消</source>
            <translation>Cancel</translation>
        </message>
        <message>
            <source>用户管理</source>
            <translation>Manage Users</translation>
        </message>
        <message>
            <source>用户</source>
            <translation>User</translation>
        </message>
        <message>
            <source>添加…</source>
            <translation>Add…</translation>
        </message>
        <message>
            <source>删除</source>
            <translation>Delete</translation>
        </message>
        <message>
            <source>改角色…</source>
            <translation>Change Role…</translation>
        </message>
        <message>
            <source>重置口令…</source>
            <translation>Reset Password…</translation>
        </message>
        <message>
            <source>缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置</source>
            <translation>The default accounts admin / engineer / operator have passwords equal to their user names; reset them before going live</translation>
        </message>
        <message>
            <source>关闭</source>
            <translation>Close</translation>
        </message>
        <message>
            <source>写用户表失败：%1</source>
            <translation>Failed to write the user table: %1</translation>
        </message>
        <message>
            <source>已添加 %1</source>
            <translation>Added %1</translation>
        </message>
        <message>
            <source>先选一个用户</source>
            <translation>Select a user first</translation>
        </message>
        <message>
            <source>已删除 %1</source>
            <translation>Deleted %1</translation>
        </message>
        <message>
            <source>改角色</source>
            <translation>Change Role</translation>
        </message>
        <message>
            <source>%1 的新角色：</source>
            <translation>New role for %1:</translation>
        </message>
        <message>
            <source>%1 现在是%2</source>
            <translation>%1 is now %2</translation>
        </message>
        <message>
            <source>重置口令</source>
            <translation>Reset Password</translation>
        </message>
        <message>
            <source>%1 的新口令：</source>
            <translation>New password for %1:</translation>
        </message>
        <message>
            <source>%1 的口令已重置</source>
            <translation>Password of %1 reset</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::UserStore</name>
        <message>
            <source>用户名不能为空</source>
            <translation>The user name cannot be empty</translation>
        </message>
        <message>
            <source>已有这个用户：%1</source>
            <translation>User already exists: %1</translation>
        </message>
        <message>
            <source>口令不能为空</source>
            <translation>The password cannot be empty</translation>
        </message>
        <message>
            <source>不能删最后一个管理员</source>
            <translation>Cannot delete the last administrator</translation>
        </message>
        <message>
            <source>没有这个用户：%1</source>
            <translation>No such user: %1</translation>
        </message>
        <message>
            <source>不能把最后一个管理员降级</source>
            <translation>Cannot demote the last administrator</translation>
        </message>
        <message>
            <source>用户表写不了：%1</source>
            <translation>Cannot write the user table: %1</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::VerdictBlock</name>
        <message>
            <source>已停止</source>
            <translation>Stopped</translation>
        </message>
        <message>
            <source>件号 — · 耗时 %1 ms</source>
            <translation>Part — · %1 ms</translation>
        </message>
        <message>
            <source>件号 %1 · 耗时 %2 ms</source>
            <translation>Part %1 · %2 ms</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ViewGeometry</name>
        <message>
            <source>ROI 缺键 %1（形状 %2）</source>
            <translation>ROI is missing key %1 (shape %2)</translation>
        </message>
        <message>
            <source>未知 ROI 形状：%1</source>
            <translation>Unknown ROI shape: %1</translation>
        </message>
        <message>
            <source>%1 个顶点</source>
            <translation>%1 vertices</translation>
        </message>
        <message>
            <source>多边形至少 3 个顶点，收到 %1 个</source>
            <translation>A polygon needs at least 3 vertices; got %1</translation>
        </message>
        <message>
            <source>多边形 rows/cols 数量不一致（%1/%2）</source>
            <translation>Polygon rows/cols counts differ (%1/%2)</translation>
        </message>
    </context>
    <context>
        <name>quartz::ui::ViewToolBar</name>
        <message>
            <source>适配</source>
            <translation>Fit</translation>
        </message>
        <message>
            <source>整幅图落进视图（双击图像也可以）</source>
            <translation>Fit the whole image into the view (double-clicking the image also works)</translation>
        </message>
        <message>
            <source>一个图像像素对一个屏幕物理像素</source>
            <translation>One image pixel per physical screen pixel</translation>
        </message>
        <message>
            <source>十字线</source>
            <translation>Crosshair</translation>
        </message>
        <message>
            <source>十字线跟随鼠标</source>
            <translation>Crosshair follows the mouse</translation>
        </message>
        <message>
            <source>测距</source>
            <translation>Measure</translation>
        </message>
        <message>
            <source>左键点两点量距离，右键清除；中键拖动平移</source>
            <translation>Left-click two points to measure the distance, right-click to clear; drag with the middle button to pan</translation>
        </message>
        <message>
            <source>截图</source>
            <translation>Screenshot</translation>
        </message>
        <message>
            <source>把当前画面（含叠加）存到 captures/</source>
            <translation>Save the current view (with overlays) to captures/</translation>
        </message>
        <message>
            <source>行 %1  列 %2  值 %3</source>
            <translation>Row %1  Col %2  Value %3</translation>
        </message>
        <message>
            <source>缩放 %1×</source>
            <translation>Zoom %1×</translation>
        </message>
        <message>
            <source>距离 %1 px</source>
            <translation>Distance %1 px</translation>
        </message>
        <message>
            <source>建不出目录 %1</source>
            <translation>Cannot create folder %1</translation>
        </message>
        <message>
            <source>写文件失败：%1</source>
            <translation>Failed to write file: %1</translation>
        </message>
    </context>
</TS>
